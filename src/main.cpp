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

#if 0 // from another codebase. This is code for negotiating a web socket
#include "sha1.h"
// https://github.com/codewitch-honey-crisis/htcw_base64
#include "base64.h"
#define WS_FIN      128

/**
 * @brief Frame FIN shift
 */
#define WS_FIN_SHIFT  7

typedef struct {
    size_t remaining;
    const uint8_t* input;
} ws_srv_array_cur_t;
static int ws_srv_array_read(void* state) {
    ws_srv_array_cur_t* cur = (ws_srv_array_cur_t*)state;
    if(cur->remaining<=0) {
        return -1;
    }
    uint8_t result = *cur->input;
    ++cur->input;
    --cur->remaining;
    return result;
}
int ws_srv_compute_sec(const char* ws_sec, size_t ws_sec_length, char* out_buffer, size_t out_buffer_length) {
    if(out_buffer_length < 28 || ws_sec==NULL||out_buffer==NULL) {
        return -1;
    }
    if(!ws_sec_length) {
        ws_sec_length = strlen(ws_sec);
    }
    SHA1_CTX sha;
    uint8_t results[20];
    SHA1Init(&sha);
    SHA1Update(&sha, (uint8_t*)ws_sec, ws_sec_length);
    SHA1Update(&sha, (uint8_t*)"258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
    SHA1Final(results, &sha);
    base64_context_t ctx;
    ws_srv_array_cur_t arr_cur;
    arr_cur.input = results;
    arr_cur.remaining=sizeof(results);
    base64_init(ws_srv_array_read, &arr_cur, &ctx);
    int result;
    size_t len = out_buffer_length;
    do {
        result = base64_encode(&ctx, out_buffer, &len);
        out_buffer+=len;
        len = out_buffer_length;
    } while (result > 0);
    if(out_buffer_length>28) {
        *out_buffer='\0';
    }
    return 0;
}
void httpd_get_context(httpd_sock_info_t* info, const char* buf, httpd_context_t* out_context) {
    sscanf(buf, "%s %s ", out_context->method, out_context->path_and_query);
    out_context->ws_key[0] = '\0';
    const char* hdcursor = strchr(buf, '\n') + 1;  // skip the status line
    while (*hdcursor && *hdcursor != '\r') {
        if (0 == my_strnicmp("Sec-WebSocket-Key:", hdcursor, 18)) {
            // parse the value
            const char* hdvalbegin = hdcursor + 18;
            while (*hdvalbegin == ' ') {
                ++hdvalbegin;
            }
            const char* hdvalend = strchr(hdvalbegin, '\r');
            ws_srv_compute_sec(hdvalbegin, hdvalend - hdvalbegin,
                               out_context->ws_key,
                               sizeof(out_context->ws_key));
            hdcursor = hdvalend + 2;  // next header
        } else {
            hdcursor = strchr(hdcursor, '\n') + 1;  // next header
        }
    }
    out_context->sinfo = info;
    out_context->error = 0;
}

void httpd_ws_handshake(httpd_context_t* context) {
    static const char* http_upg_response =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: ";
    static const size_t http_upg_response_len = 97;
    puts("Begin websocket handshake");
    httpd_handler_entry_t* he = ((httpd_sock_info_t*)context->sinfo)->handler;
    if (he != NULL) {
        httpd_send_block(http_upg_response, http_upg_response_len, context);
        httpd_send_block(context->ws_key, strlen(context->ws_key), context);
        httpd_send_block("\r\n\r\n", 4, context);
        if (he->on_ws_connect != NULL) {
            he->on_ws_connect(context->path_and_query, he->on_ws_connect_state);
        }
    } else {
        httpd_send_block((const char*)http_404_response_data, sizeof(http_404_response_data), context);
    }
    free(context);
    return;
}
#endif
void update_time_fmt() {
    uint32_t ms = millis()-start_ms;
    int hours = (ms/1000)/(60*60);
    ms -= (hours*(60*60*1000));
    int minutes = (ms/1000)/60;
    ms -= (minutes*(60*1000));
    int seconds = ms/1000;
    time_fmt[0]='\0';
    char tmp[64];
    if(hours>0) {
        if(hours==1) {
            snprintf(tmp,sizeof(tmp), "%d hour",hours);
        } else {
            snprintf(tmp,sizeof(tmp), "%d hours",hours);
        }
        strcat(time_fmt,tmp);
    }
    if(minutes>0) {
        if(time_fmt[0]!='\0') {
            if(seconds==0) {
                strcat(time_fmt," and ");
            } else {
                strcat(time_fmt,", ");
            }
        }
        if(minutes==1) {
            snprintf(tmp,sizeof(tmp), "%d minute",minutes);
        } else {
            snprintf(tmp,sizeof(tmp), "%d minutes",minutes);
        }
        strcat(time_fmt,tmp);
    }
    if(seconds>0) {
        if(time_fmt[0]!='\0') {
            strcat(time_fmt," and ");
        }
        if(seconds==1) {
            snprintf(tmp,sizeof(tmp), "%d second",seconds);
        } else {
            snprintf(tmp,sizeof(tmp), "%d seconds",seconds);
        }
        strcat(time_fmt,tmp);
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