#ifndef HTTPD_APPLICATION_H
#define HTTPD_APPLICATION_H
// Included by the generated httpd_content.h (implementation section).
// Put anything your .clasp pages need here: globals, helpers, etc.
// The React UI gets its live data over the /ws WebSocket instead, so the
// only .clasp page left is the 404 (www/public/.404.clasp).
#include <Arduino.h>

static void httpd_send_block(const char* data, size_t len, void* arg);
static void httpd_send_expr(const char* expr, void* arg);

#endif // HTTPD_APPLICATION_H
