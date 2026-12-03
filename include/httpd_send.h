#pragma once
// Output hooks used by the clasptree-generated content (httpd_content.h and
// portal_content.h). resp_arg is a WiFiClient*. Implemented in src/httpd_send.cpp.
#include <stddef.h>

// sends raw bytes; data may be in flash (PROGMEM) or RAM
void httpd_send_block(const char* data, size_t len, void* arg);
// sends a string as one HTTP chunk, as is (for <%= %> in .clasp pages)
void httpd_send_expr(const char* expr, void* arg);
// sends a string as HTTP chunks with &, <, >, " and ' escaped. Use this for
// anything that came from outside, like SSIDs
void httpd_send_html(const char* text, void* arg);
