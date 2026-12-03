// Host-side unit tests for src/ws_proto.c and the generated web_status serializer.
// Build and run from the project root (after one firmware build or `python gen_content.py`):
//   gcc -Wall -Wextra -Iinclude -Itest/host test/host/ws_test.c src/ws_proto.c
//       src/interface_buffers.c src/buffers.c test/host/sha1.c -o test/host/ws_test
//   test/host/ws_test
#include <stdio.h>
#include <string.h>
#include "sha1.h"
#include "ws_proto.h"
#include "interface_buffers.h"

void ws_sha1(const uint8_t* data, size_t len, uint8_t out[20]) {
    SHA1_CTX c;
    SHA1Init(&c);
    SHA1Update(&c, data, (uint32_t)len);
    SHA1Final(out, &c);
}

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// builds a masked client frame
static size_t client_frame(uint8_t op, int fin, const uint8_t* payload, size_t len, uint8_t* out) {
    static const uint8_t mask[4] = {0x37, 0xfa, 0x21, 0x3d};
    size_t i = 0;
    out[i++] = (uint8_t)((fin ? 0x80 : 0) | op);
    if (len < 126) {
        out[i++] = (uint8_t)(0x80 | len);
    } else {
        out[i++] = 0x80 | 126;
        out[i++] = (uint8_t)(len >> 8);
        out[i++] = (uint8_t)len;
    }
    memcpy(out + i, mask, 4);
    i += 4;
    for (size_t j = 0; j < len; ++j) out[i++] = payload[j] ^ mask[j & 3];
    return i;
}

static ws_parse_result_t feed_all(ws_parser_t* p, const uint8_t* d, size_t n, size_t* frames) {
    ws_parse_result_t last = WS_PARSE_NEED_MORE;
    for (size_t i = 0; i < n; ++i) {
        last = ws_parser_feed(p, d[i]);
        if (last == WS_PARSE_ERROR) return last;
        if (last == WS_PARSE_FRAME && frames) ++*frames;
    }
    return last;
}

typedef struct { uint8_t* p; size_t left; } cur_t;
static int wr(uint8_t v, void* s) { cur_t* c = s; if (!c->left) return -2; *c->p++ = v; --c->left; return 1; }

int main(void) {
    // RFC 6455 section 1.3 example
    char acc[WS_ACCEPT_LEN + 1];
    const char* key = "  dGhlIHNhbXBsZSBub25jZQ==\r";
    CHECK(ws_compute_accept(key, strlen(key), acc) == 0);
    CHECK(strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") == 0);
    CHECK(ws_compute_accept("", 0, acc) == -1);

    uint8_t h[WS_MAX_HEADER_LEN];
    CHECK(ws_frame_header(WS_OP_BINARY, 8, h) == 2 && h[0] == 0x82 && h[1] == 8);
    CHECK(ws_frame_header(WS_OP_TEXT, 300, h) == 4 && h[1] == 126 && h[2] == 1 && h[3] == 44);
    CHECK(ws_frame_header(WS_OP_BINARY, 70000, h) == 10 && h[1] == 127 && h[7] == 0x01 && h[8] == 0x11 && h[9] == 0x70);

    ws_parser_t p;
    uint8_t buf[600], payload[400];
    size_t n, frames;

    // ping with payload, then close 1000, back to back
    ws_parser_init(&p);
    n = client_frame(WS_OP_PING, 1, (const uint8_t*)"hi", 2, buf);
    frames = 0;
    CHECK(feed_all(&p, buf, n, &frames) == WS_PARSE_FRAME && frames == 1);
    CHECK(p.opcode == WS_OP_PING && p.stored == 2 && memcmp(p.payload, "hi", 2) == 0);
    n = client_frame(WS_OP_CLOSE, 1, (const uint8_t*)"\x03\xe8", 2, buf);
    CHECK(feed_all(&p, buf, n, NULL) == WS_PARSE_FRAME && p.opcode == WS_OP_CLOSE && p.payload[0] == 3 && p.payload[1] == 0xe8);

    // empty payload frame
    n = client_frame(WS_OP_PONG, 1, NULL, 0, buf);
    CHECK(feed_all(&p, buf, n, NULL) == WS_PARSE_FRAME && p.opcode == WS_OP_PONG && p.stored == 0);

    // large text frame (16-bit length) is consumed and truncated, stream stays in sync
    for (int i = 0; i < 300; ++i) payload[i] = (uint8_t)('a' + i % 26);
    ws_parser_init(&p);
    n = client_frame(WS_OP_TEXT, 1, payload, 300, buf);
    n += client_frame(WS_OP_PING, 1, (const uint8_t*)"x", 1, buf + n);
    frames = 0;
    CHECK(feed_all(&p, buf, n, &frames) == WS_PARSE_FRAME && frames == 2);
    CHECK(p.opcode == WS_OP_PING && p.payload[0] == 'x');

    // errors: unmasked client frame, fragmented control frame, oversized control frame
    ws_parser_init(&p);
    uint8_t unmasked[] = {0x89, 0x00};
    CHECK(feed_all(&p, unmasked, 2, NULL) == WS_PARSE_ERROR);
    ws_parser_init(&p);
    n = client_frame(WS_OP_PING, 0, (const uint8_t*)"a", 1, buf);
    CHECK(feed_all(&p, buf, n, NULL) == WS_PARSE_ERROR);
    ws_parser_init(&p);
    n = client_frame(WS_OP_PING, 1, payload, 200, buf);
    CHECK(feed_all(&p, buf, n, NULL) == WS_PARSE_ERROR);

    // generated serializer: big-endian u32 uptime, u32 free bytes, u8 WebSocket clients
    web_status_t st = {0x01020304u, 0xA0B0C0D0u, 3};
    uint8_t out[WEB_STATUS_SIZE];
    cur_t c = {out, sizeof(out)};
    CHECK(WEB_STATUS_SIZE == 9);
    CHECK(web_status_write(&st, wr, &c) == 9);
    static const uint8_t expect[9] = {1, 2, 3, 4, 0xA0, 0xB0, 0xC0, 0xD0, 3};
    CHECK(memcmp(out, expect, 9) == 0);

    if (failures == 0) puts("all ws_proto tests passed");
    return failures != 0;
}
