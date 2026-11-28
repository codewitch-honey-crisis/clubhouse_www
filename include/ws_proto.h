// Minimal RFC 6455 WebSocket helpers for a server. Pure C, no allocations,
// no platform dependencies except ws_sha1(), which the platform supplies
// (main.cpp implements it with the ESP8266 core's BearSSL).
#ifndef WS_PROTO_H
#define WS_PROTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WS_OP_CONT   0x0
#define WS_OP_TEXT   0x1
#define WS_OP_BINARY 0x2
#define WS_OP_CLOSE  0x8
#define WS_OP_PING   0x9
#define WS_OP_PONG   0xA

/// @brief Length of a Sec-WebSocket-Accept value (base64 of a SHA-1 digest)
#define WS_ACCEPT_LEN 28
/// @brief Largest header ws_frame_header() can produce
#define WS_MAX_HEADER_LEN 10
/// @brief Control frame payloads are at most 125 bytes (RFC 6455 5.5)
#define WS_MAX_CONTROL_PAYLOAD 125

/// @brief Platform supplied SHA-1
void ws_sha1(const uint8_t* data, size_t len, uint8_t out_digest[20]);

/// @brief Computes the Sec-WebSocket-Accept value for a client key
/// @param key The Sec-WebSocket-Key header value (leading/trailing spaces are ignored)
/// @param key_len The length of key
/// @param out Receives WS_ACCEPT_LEN characters plus a NUL terminator
/// @return 0 on success, -1 on error
int ws_compute_accept(const char* key, size_t key_len, char out[WS_ACCEPT_LEN + 1]);

/// @brief Writes an unmasked, final (FIN) server-to-client frame header
/// @return The number of header bytes written to out
size_t ws_frame_header(uint8_t opcode, size_t payload_len, uint8_t out[WS_MAX_HEADER_LEN]);

/// @brief Incremental client frame parser. Feed it bytes as they arrive.
typedef struct {
    uint8_t state;
    uint8_t opcode;
    uint8_t fin;
    uint8_t mask[4];
    uint8_t len_bytes;
    uint64_t payload_len;
    uint64_t received;
    size_t stored;
    uint8_t truncated;
    uint8_t payload[WS_MAX_CONTROL_PAYLOAD];
} ws_parser_t;

typedef enum {
    WS_PARSE_NEED_MORE = 0,  ///< keep feeding
    WS_PARSE_FRAME = 1,      ///< a whole frame arrived: opcode/payload/stored are valid
    WS_PARSE_ERROR = -1      ///< protocol violation: close the connection
} ws_parse_result_t;

void ws_parser_init(ws_parser_t* p);
/// @brief Feeds one byte. Payloads larger than the internal buffer are
/// unmasked and counted but only the first WS_MAX_CONTROL_PAYLOAD bytes are
/// kept (truncated is set). Unmasked client frames, oversized or fragmented
/// control frames are errors. After WS_PARSE_FRAME the parser resets itself
/// on the next byte.
ws_parse_result_t ws_parser_feed(ws_parser_t* p, uint8_t byte);

#ifdef __cplusplus
}
#endif

#endif  // WS_PROTO_H
