#include <Arduino.h>
#include <ESP8266WiFi.h>
#include "httpd_send.h"

// resp_arg is a WiFiClient*. Data may live in flash (PROGMEM static content)
// or RAM (dynamic page literals). memcpy_P reads both safely on the ESP8266.
void httpd_send_block(const char* data, size_t len, void* arg) {
    if (data == nullptr || len == 0) {
        return;
    }
    WiFiClient* client = (WiFiClient*)arg;
    uint8_t buf[256];
    while (len > 0 && client->connected()) {
        size_t n = len > sizeof(buf) ? sizeof(buf) : len;
        memcpy_P(buf, data, n);
        client->write(buf, n);
        data += n;
        len -= n;
    }
}

// dynamic pages are sent chunked, so each value goes out as one chunk
static void httpd_send_chunked(void* arg, const char* buffer, size_t buffer_len) {
    if (buffer == nullptr || buffer_len == 0) {
        return;  // a zero-length chunk would end the response
    }
    char hdr[16];
    int n = snprintf(hdr, sizeof(hdr), "%X\r\n", (unsigned int)buffer_len);
    httpd_send_block(hdr, n, arg);
    httpd_send_block(buffer, buffer_len, arg);
    httpd_send_block("\r\n", 2, arg);
}

void httpd_send_expr(const char* expr, void* arg) {
    if (expr != nullptr) {
        httpd_send_chunked(arg, expr, strlen(expr));
    }
}

void httpd_send_html(const char* text, void* arg) {
    if (text == nullptr) {
        return;
    }
    char buf[96];
    size_t len = 0;
    for (; *text; ++text) {
        const char* rep = nullptr;
        switch (*text) {
            case '&': rep = "&amp;"; break;
            case '<': rep = "&lt;"; break;
            case '>': rep = "&gt;"; break;
            case '"': rep = "&quot;"; break;
            case '\'': rep = "&#39;"; break;
            default: break;
        }
        size_t rlen = rep ? strlen(rep) : 1;
        if (len + rlen > sizeof(buf)) {
            httpd_send_chunked(arg, buf, len);
            len = 0;
        }
        if (rep) {
            memcpy(buf + len, rep, rlen);
        } else {
            buf[len] = *text;
        }
        len += rlen;
    }
    httpd_send_chunked(arg, buf, len);
}
