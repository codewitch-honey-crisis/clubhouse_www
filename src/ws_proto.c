#include "ws_proto.h"
#include <string.h>

static const char ws_guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

static void ws_base64_encode(const uint8_t* in, size_t len, char* out) {
    static const char tbl[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i = 0;
    while (i + 2 < len) {
        uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];
        *out++ = tbl[(v >> 18) & 63];
        *out++ = tbl[(v >> 12) & 63];
        *out++ = tbl[(v >> 6) & 63];
        *out++ = tbl[v & 63];
        i += 3;
    }
    if (i < len) {
        uint32_t v = (uint32_t)in[i] << 16;
        if (i + 1 < len) {
            v |= (uint32_t)in[i + 1] << 8;
        }
        *out++ = tbl[(v >> 18) & 63];
        *out++ = tbl[(v >> 12) & 63];
        *out++ = (i + 1 < len) ? tbl[(v >> 6) & 63] : '=';
        *out++ = '=';
    }
    *out = '\0';
}

int ws_compute_accept(const char* key, size_t key_len, char out[WS_ACCEPT_LEN + 1]) {
    if (key == NULL || out == NULL) {
        return -1;
    }
    while (key_len > 0 && (*key == ' ' || *key == '\t')) {
        ++key;
        --key_len;
    }
    while (key_len > 0 && (key[key_len - 1] == ' ' || key[key_len - 1] == '\t' ||
                           key[key_len - 1] == '\r' || key[key_len - 1] == '\n')) {
        --key_len;
    }
    // a valid key is 16 random bytes base64 encoded = 24 chars
    uint8_t buf[64 + sizeof(ws_guid)];
    if (key_len == 0 || key_len > 64) {
        return -1;
    }
    memcpy(buf, key, key_len);
    memcpy(buf + key_len, ws_guid, sizeof(ws_guid) - 1);
    uint8_t digest[20];
    ws_sha1(buf, key_len + sizeof(ws_guid) - 1, digest);
    ws_base64_encode(digest, sizeof(digest), out);
    return 0;
}

size_t ws_frame_header(uint8_t opcode, size_t payload_len, uint8_t out[WS_MAX_HEADER_LEN]) {
    out[0] = (uint8_t)(0x80 | (opcode & 0x0F));
    if (payload_len < 126) {
        out[1] = (uint8_t)payload_len;
        return 2;
    }
    if (payload_len <= 0xFFFF) {
        out[1] = 126;
        out[2] = (uint8_t)(payload_len >> 8);
        out[3] = (uint8_t)payload_len;
        return 4;
    }
    out[1] = 127;
    uint64_t l = (uint64_t)payload_len;
    for (int i = 0; i < 8; ++i) {
        out[2 + i] = (uint8_t)(l >> (8 * (7 - i)));
    }
    return 10;
}

enum {
    WSP_HDR0 = 0,
    WSP_HDR1,
    WSP_EXTLEN,
    WSP_MASK0,
    WSP_MASK1,
    WSP_MASK2,
    WSP_MASK3,
    WSP_PAYLOAD,
    WSP_DONE
};

void ws_parser_init(ws_parser_t* p) {
    memset(p, 0, sizeof(*p));
    p->state = WSP_HDR0;
}

static ws_parse_result_t ws_parser_after_header(ws_parser_t* p) {
    if (p->opcode & 0x8) {  // control frame
        if (!p->fin || p->payload_len > WS_MAX_CONTROL_PAYLOAD) {
            return WS_PARSE_ERROR;
        }
    }
    p->state = WSP_MASK0;
    return WS_PARSE_NEED_MORE;
}

ws_parse_result_t ws_parser_feed(ws_parser_t* p, uint8_t b) {
    switch (p->state) {
        case WSP_DONE:
            ws_parser_init(p);
            // fall through
        case WSP_HDR0:
            if (b & 0x70) {  // RSV bits: no extensions were negotiated
                return WS_PARSE_ERROR;
            }
            p->fin = (b & 0x80) ? 1 : 0;
            p->opcode = b & 0x0F;
            p->state = WSP_HDR1;
            return WS_PARSE_NEED_MORE;
        case WSP_HDR1:
            if (!(b & 0x80)) {  // client frames must be masked
                return WS_PARSE_ERROR;
            }
            b &= 0x7F;
            if (b < 126) {
                p->payload_len = b;
                return ws_parser_after_header(p);
            }
            p->len_bytes = (b == 126) ? 2 : 8;
            p->payload_len = 0;
            p->state = WSP_EXTLEN;
            return WS_PARSE_NEED_MORE;
        case WSP_EXTLEN:
            p->payload_len = (p->payload_len << 8) | b;
            if (--p->len_bytes == 0) {
                return ws_parser_after_header(p);
            }
            return WS_PARSE_NEED_MORE;
        case WSP_MASK0:
        case WSP_MASK1:
        case WSP_MASK2:
        case WSP_MASK3:
            p->mask[p->state - WSP_MASK0] = b;
            if (p->state == WSP_MASK3) {
                if (p->payload_len == 0) {
                    p->state = WSP_DONE;
                    return WS_PARSE_FRAME;
                }
                p->state = WSP_PAYLOAD;
            } else {
                ++p->state;
            }
            return WS_PARSE_NEED_MORE;
        case WSP_PAYLOAD:
            b ^= p->mask[p->received & 3];
            if (p->stored < sizeof(p->payload)) {
                p->payload[p->stored++] = b;
            } else {
                p->truncated = 1;
            }
            if (++p->received == p->payload_len) {
                p->state = WSP_DONE;
                return WS_PARSE_FRAME;
            }
            return WS_PARSE_NEED_MORE;
        default:
            return WS_PARSE_ERROR;
    }
}
