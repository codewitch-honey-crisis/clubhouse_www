#include "net.h"
#include <string.h>

// copies one line of text: stops at CR/LF, always terminates
static void copy_line(char* dst, size_t dst_size, const char* src, size_t src_len) {
    size_t n = 0;
    while (n < src_len && n + 1 < dst_size && src[n] != '\r' && src[n] != '\n' && src[n] != '\0') {
        dst[n] = src[n];
        ++n;
    }
    dst[n] = '\0';
}

#ifdef ESP8266
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include "dns_reply.h"
extern "C" {
#include <user_interface.h>
}

// The portal's catch-all DNS server (see dns_reply.h for why it isn't the
// core's DNSServer). Static buffer: no heap use per query.
#ifndef NET_DNS_TTL
#define NET_DNS_TTL 10  // seconds; short, so phones don't hold on to it
#endif
#ifndef NET_DNS_MAX_PER_UPDATE
#define NET_DNS_MAX_PER_UPDATE 16  // so a flood can't stall the web server
#endif
// The setup access point's own address, as four comma-separated numbers.
// It's deliberately NOT a private address (192.168.x.x, 10.x.x.x, 172.16-31.x.x):
// Samsung phones (and other Androids with the same option on) skip the captive
// portal check when the check's hostname resolves to a private address, so the
// sign-in page never pops up. 4.3.2.1 is a public address, but the setup network
// has no internet, so the only side effect is that the real 4.3.2.1 can't be
// reached from a phone joined to it during setup. Use e.g. -DNET_AP_IP=192,168,4,1
// to go back to a private address.
#ifndef NET_AP_IP
#define NET_AP_IP 4, 3, 2, 1
#endif
static const IPAddress ap_ip(NET_AP_IP);
static WiFiUDP dns_udp;
static uint8_t dns_buf[DNS_BUFFER_SIZE];
static bool dns_running = false;
#ifdef PORTAL_DEBUG
// prints a query and what we answered: "dns: AAAA captive.apple.com -> no records"
static void dns_log(const uint8_t* msg, size_t query_len, size_t reply_len) {
    if (reply_len == 0) {
        Serial.printf("dns: %u byte packet from %s ignored\n", (unsigned)query_len,
                      dns_udp.remoteIP().toString().c_str());
        return;
    }
    const uint8_t rcode = msg[3] & 0x0F;
    if (rcode != 0 || reply_len < 12 + 5) {
        Serial.printf("dns: query from %s -> error %u\n", dns_udp.remoteIP().toString().c_str(), rcode);
        return;
    }
    // the question is still intact in the reply
    char name[256];
    size_t n = 0, pos = 12;
    while (pos < reply_len && msg[pos] != 0) {
        const uint8_t label = msg[pos++];
        if (n > 0 && n + 1 < sizeof(name)) name[n++] = '.';
        for (uint8_t i = 0; i < label && pos < reply_len; ++i, ++pos) {
            const char c = (char)msg[pos];
            if (n + 1 < sizeof(name)) name[n++] = (c > 32 && c < 127) ? c : '?';
        }
    }
    name[n] = '\0';
    ++pos;
    const unsigned qtype = pos + 2 <= reply_len ? ((unsigned)msg[pos] << 8 | msg[pos + 1]) : 0;
    const char* type;
    char type_num[8];
    switch (qtype) {
        case 1: type = "A"; break;
        case 12: type = "PTR"; break;
        case 16: type = "TXT"; break;
        case 28: type = "AAAA"; break;
        case 33: type = "SRV"; break;
        case 64: type = "SVCB"; break;
        case 65: type = "HTTPS"; break;
        case 255: type = "ANY"; break;
        default: snprintf(type_num, sizeof(type_num), "%u", qtype); type = type_num; break;
    }
    const bool answered = msg[6] != 0 || msg[7] != 0;
    Serial.printf("dns: %s %s from %s -> %s\n", type, name, dns_udp.remoteIP().toString().c_str(),
                  answered ? ap_ip.toString().c_str() : "no records");
}
#endif

bool net_load_saved_creds(char* ssid, char* pass) {
    struct station_config conf;
    memset(&conf, 0, sizeof(conf));
    if (!wifi_station_get_config_default(&conf)) {  // what's in flash, not what's current
        return false;
    }
    // the SDK fields aren't terminated when they're full
    copy_line(ssid, NET_SSID_MAX + 1, (const char*)conf.ssid, sizeof(conf.ssid));
    copy_line(pass, NET_PASS_MAX + 1, (const char*)conf.password, sizeof(conf.password));
    return ssid[0] != '\0';
}

bool net_save_creds(const char* ssid, const char* pass) {
    struct station_config conf;
    memset(&conf, 0, sizeof(conf));
    strncpy((char*)conf.ssid, ssid, sizeof(conf.ssid));
    strncpy((char*)conf.password, pass, sizeof(conf.password));
    conf.bssid_set = 0;
    // wifi_station_set_config() needs the station interface on. persistent(false)
    // keeps this mode change out of flash; the config itself is always saved.
    WiFi.persistent(false);
    WiFi.enableSTA(true);
    return wifi_station_set_config(&conf);
}

bool net_connect(const char* ssid, const char* pass, uint32_t timeout_ms) {
    // store STA as the boot mode (written only when it changes), so the SDK
    // doesn't bring up its default AP at power on
    WiFi.persistent(true);
    WiFi.mode(WIFI_STA);
    // ...but don't let begin() overwrite the saved credentials
    WiFi.persistent(false);
    WiFi.begin(ssid, pass);
    uint32_t start = millis();
    while (millis() - start < timeout_ms) {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            return true;
        }
        if (st == WL_WRONG_PASSWORD) {
            Serial.println("net: wrong password");
            break;
        }
        delay(100);
    }
    WiFi.disconnect();
    return false;
}

size_t net_scan(char (*out)[NET_SSID_MAX + 1], size_t max) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();  // stop any reconnect attempts so the scan isn't disturbed
    int found = WiFi.scanNetworks();
    size_t count = 0;
    // results come back unsorted; pick the strongest remaining each pass
    // (tiny n, so this is fine) and skip duplicates from mesh/multi-AP networks
    bool* used = found > 0 ? (bool*)calloc((size_t)found, sizeof(bool)) : nullptr;
    while (used != nullptr && count < max) {
        int best = -1;
        for (int i = 0; i < found; ++i) {
            if (!used[i] && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        used[best] = true;
        String s = WiFi.SSID(best);
        if (s.length() == 0 || s.length() > NET_SSID_MAX) {
            continue;  // hidden network
        }
        bool dup = false;
        for (size_t j = 0; j < count; ++j) {
            if (0 == strcmp(out[j], s.c_str())) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            strcpy(out[count++], s.c_str());
        }
    }
    free(used);
    WiFi.scanDelete();
    return count;
}

bool net_ap_begin(const char* ssid, const char* pass) {
    WiFi.persistent(false);  // keep the AP and its settings out of flash
    WiFi.mode(WIFI_AP);
    WiFi.softAPConfig(ap_ip, ap_ip, IPAddress(255, 255, 255, 0));
    if (!WiFi.softAP(ssid, (pass != nullptr && pass[0]) ? pass : nullptr)) {
        return false;
    }
    // answer every name with our address, so phones detect a captive portal
    dns_running = dns_udp.begin(53) == 1;
    return true;
}

void net_ap_url(char* out, size_t size) {
    snprintf(out, size, "http://%d.%d.%d.%d/", ap_ip[0], ap_ip[1], ap_ip[2], ap_ip[3]);
}

int net_ap_station_count() {
    return WiFi.softAPgetStationNum();
}

void net_ap_update() {
    if (!dns_running) {
        return;
    }
    // a phone sends a burst of lookups right after it joins, so answer
    // everything that's waiting, not just one query per loop()
    const uint8_t ip[4] = {ap_ip[0], ap_ip[1], ap_ip[2], ap_ip[3]};
    for (int i = 0; i < NET_DNS_MAX_PER_UPDATE; ++i) {
        const int size = dns_udp.parsePacket();
        if (size <= 0) {
            break;
        }
        if (size > DNS_QUERY_MAX) {
            continue;  // not plain DNS; parsePacket() skips the rest
        }
        const int len = dns_udp.read(dns_buf, DNS_QUERY_MAX);
        if (len <= 0) {
            continue;
        }
        const size_t out = dns_reply(dns_buf, (size_t)len, sizeof(dns_buf), ip, NET_DNS_TTL);
#ifdef PORTAL_DEBUG
        dns_log(dns_buf, (size_t)len, out);
#endif
        if (out > 0) {
            dns_udp.beginPacket(dns_udp.remoteIP(), dns_udp.remotePort());
            dns_udp.write(dns_buf, out);
            dns_udp.endPacket();
        }
    }
}

uint32_t net_random() {
    return ESP.random();  // hardware RNG
}

uint32_t net_chip_id() {
    return ESP.getChipId();
}

void net_restart() {
    ESP.restart();
}

#else
// ---- PC stand-in ------------------------------------------------------------
// Behaves like a device with saved credentials ("host") that connects, so the
// main UI comes up as before. Set PORTAL=1 to make the connection "fail" and
// run the configuration portal instead. Saving prints the credentials, and a
// restart exits the program.
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "Arduino.h"

static char saved_ssid[NET_SSID_MAX + 1] = "host";
static char saved_pass[NET_PASS_MAX + 1] = "host";
static uint32_t ap_started_ms = 0;

static bool portal_forced() {
    const char* e = getenv("PORTAL");
    return e != nullptr && *e != '\0' && *e != '0';
}

bool net_load_saved_creds(char* ssid, char* pass) {
    strcpy(ssid, saved_ssid);
    strcpy(pass, saved_pass);
    return ssid[0] != '\0';
}

bool net_save_creds(const char* ssid, const char* pass) {
    copy_line(saved_ssid, sizeof(saved_ssid), ssid, strlen(ssid));
    copy_line(saved_pass, sizeof(saved_pass), pass, strlen(pass));
    printf("host: saved credentials ssid=\"%s\" pass=\"%s\"\n", saved_ssid, saved_pass);
    return true;
}

bool net_connect(const char* ssid, const char*, uint32_t) {
    printf("host: connecting to \"%s\" %s\n", ssid, portal_forced() ? "(PORTAL set: failing)" : "");
    return !portal_forced();
}

size_t net_scan(char (*out)[NET_SSID_MAX + 1], size_t max) {
    static const char* fake[] = {"HomeNetwork", "Neighbor 5G", "Coffee <Shop> & \"Co\""};
    size_t n = 0;
    for (; n < max && n < sizeof(fake) / sizeof(fake[0]); ++n) {
        strcpy(out[n], fake[n]);
    }
    return n;
}

bool net_ap_begin(const char* ssid, const char* pass) {
    printf("host: soft AP \"%s\" password \"%s\"\n", ssid, pass);
    ap_started_ms = millis();
    return true;
}

void net_ap_url(char* out, size_t size) {
    const char* port = getenv("PORT");
    snprintf(out, size, "http://127.0.0.1:%s/", (port && *port) ? port : "8080");
}

// pretend a phone joins 10 seconds after the AP starts, to exercise the QR switch
int net_ap_station_count() {
    return millis() - ap_started_ms > 10000 ? 1 : 0;
}

void net_ap_update() {}

uint32_t net_random() {
    static bool seeded = false;
    if (!seeded) {
        seeded = true;
        srand((unsigned)time(nullptr));
    }
    return ((uint32_t)rand() << 16) ^ (uint32_t)rand();
}

uint32_t net_chip_id() {
    return 0x00C0FFEE;
}

void net_restart() {
    printf("host: restart requested; exiting. Run again (without PORTAL) to continue.\n");
    fflush(stdout);
    exit(0);
}
#endif