#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#define HTTPD_CONTENT_IMPLEMENTATION
#include "httpd_content.h"

#ifndef MDNS_NAME
#define MDNS_NAME "esp01"
#endif


char time_fmt[256];
char free_fmt[128];
static uint32_t start_ms = 0;
void update_time_fmt() {
    uint32_t ms = millis()-start_ms;
    int hours = (ms/1000)/(60*60);
    ms -= (hours*(60*60*1000));
    int minutes = (ms/1000)/60;
    ms -= (minutes*(60*1000));
    int seconds = ms/1000;
    char hr_tmp[16];
    char min_tmp[16];
    char sec_tmp[16];
    if(hours==1) {
        strncpy(hr_tmp,"hour", sizeof(hr_tmp));
    } else {
        strncpy(hr_tmp,"hours", sizeof(hr_tmp));
    }
    if(minutes==1) {
        strncpy(min_tmp,"minute", sizeof(min_tmp));
    } else {
        strncpy(min_tmp,"minutes", sizeof(min_tmp));
    }
    if(seconds==1) {
        strncpy(sec_tmp,"second", sizeof(sec_tmp));
    } else {
        strncpy(sec_tmp,"seconds", sizeof(sec_tmp));
    }
    if(hours>0) {
        snprintf(time_fmt,sizeof(time_fmt),"%d %s, %d %s and %d %s",hours,hr_tmp,minutes,min_tmp,seconds,sec_tmp);
    } else if(minutes>0) {
        snprintf(time_fmt,sizeof(time_fmt),"%d %s and %d %s",minutes,min_tmp, seconds,sec_tmp);
    } else {
        snprintf(time_fmt,sizeof(time_fmt),"%d %s",seconds,sec_tmp);
    }
}
void update_free_fmt() {
    uint32_t bytes = ESP.getFreeHeap();
    if(bytes>1024) {
        snprintf(free_fmt,sizeof(free_fmt),"%0.2f KB",bytes/1024.f);
    } else {
        if(bytes==1) {
            snprintf(free_fmt,sizeof(free_fmt),"%d byte",bytes);
        } else {
            snprintf(free_fmt,sizeof(free_fmt),"%d bytes",bytes);
        }
    }
}

#ifndef WIFI_SSID
#error "Define WIFI_SSID and WIFI_PASS in platformio.ini build_flags"
#endif

static WiFiServer server(80);

// ---- clasp output hooks -------------------------------------------------
// resp_arg is a WiFiClient*. Data may live in flash (PROGMEM static content)
// or RAM (dynamic page literals). memcpy_P reads both safely on the ESP8266.
static void httpd_send_block(const char* data, size_t len, void* arg) {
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

// dynamic pages are sent chunked, so each <%= %> value goes out as one chunk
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
static void httpd_send_expr(const char* expr, void* arg) {
    if (expr != nullptr) {
        httpd_send_chunked(arg, expr, strlen(expr));
    }
}

// not using these presently
#if 0
static void httpd_send_expr(double expr, void* arg) {
    char buf[32];
    dtostrf(expr, 0, 2, buf);  // 2 decimal places
    httpd_send_expr((const char*)buf, arg);
}

static void httpd_send_expr(int expr, void* arg) {
    char buf[16];
    httpd_send_chunked(arg, buf, snprintf(buf, sizeof(buf), "%d", expr));
}
static void httpd_send_expr(unsigned int expr, void* arg) {
    char buf[16];
    httpd_send_chunked(arg, buf, snprintf(buf, sizeof(buf), "%u", expr));
}
static void httpd_send_expr(long expr, void* arg) {
    char buf[24];
    httpd_send_chunked(arg, buf, snprintf(buf, sizeof(buf), "%ld", expr));
}
static void httpd_send_expr(unsigned long expr, void* arg) {
    char buf[24];
    httpd_send_chunked(arg, buf, snprintf(buf, sizeof(buf), "%lu", expr));
}
static void httpd_send_expr(float expr, void* arg) {
    httpd_send_expr((double)expr, arg);
}
static void httpd_send_expr(bool expr, void* arg) {
    httpd_send_expr(expr ? "true" : "false", arg);
}
#endif

// ---- request handling ---------------------------------------------------
static size_t read_line(WiFiClient& client, char* buf, size_t size) {
    size_t n = client.readBytesUntil('\n', buf, size - 1);
    if (n > 0 && buf[n - 1] == '\r') {
        --n;
    }
    buf[n] = '\0';
    return n;
}

static void handle_client(WiFiClient& client) {
    client.setTimeout(2000);
    char line[256];
    if (read_line(client, line, sizeof(line)) == 0) {
        return;
    }
    // request line: METHOD SP PATH SP VERSION
    char* path = strchr(line, ' ');
    if (path == nullptr) {
        return;
    }
    *path++ = '\0';
    char* end = strchr(path, ' ');
    if (end != nullptr) {
        *end = '\0';
    }
    // copy the path out, then drain the headers so the socket closes
    // cleanly (unread input makes lwIP send a RST instead of a FIN)
    char uri[128];
    strncpy(uri, path, sizeof(uri) - 1);
    uri[sizeof(uri) - 1] = '\0';
    char hdr[256];
    while (client.connected() && read_line(client, hdr, sizeof(hdr)) > 0) {
    }

    Serial.printf("%s %s\n", line, uri);
    int hi = httpd_response_handler_match(uri);
    if (hi > -1) {
        httpd_response_handlers[hi].handler(&client);
    } else {
        httpd_content_404_clasp(&client);
    }
}

void setup() {
    Serial.begin(115200);
    Serial.println();
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    Serial.print("Connecting");
    while (WiFi.status() != WL_CONNECTED) {
        delay(250);
        Serial.print('.');
    }
    Serial.printf("\nhttp://%s/\n", WiFi.localIP().toString().c_str());
    if (MDNS.begin(MDNS_NAME)) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("http://%s.local/\n", MDNS_NAME);
    } else {
        Serial.println("mDNS failed to start");
    }
    server.begin();
    start_ms = millis();
}

void loop() {
    MDNS.update();
    WiFiClient client = server.accept();
    if (client) {
        handle_client(client);
        client.flush();  // wait for outgoing data to go out
        client.stop();
    }
}