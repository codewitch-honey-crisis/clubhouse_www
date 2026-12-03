#pragma once
// Wi-Fi plumbing for the station and the configuration portal.
// src/net.cpp has the ESP8266 implementation and a PC stand-in for the host builds.
#include <stddef.h>
#include <stdint.h>

#define NET_SSID_MAX 32  // 802.11 limit, not counting the terminator
#define NET_PASS_MAX 64  // WPA2: 8..63 characters, or 64 hex digits

// Credentials saved by the portal. On the ESP8266 these live in the SDK's own
// Wi-Fi config sectors in flash. ssid needs NET_SSID_MAX+1 bytes, pass NET_PASS_MAX+1.
bool net_load_saved_creds(char* ssid, char* pass);
bool net_save_creds(const char* ssid, const char* pass);

// Connects as a station without writing anything to flash. Gives up after
// timeout_ms, or early if the password is rejected.
bool net_connect(const char* ssid, const char* pass, uint32_t timeout_ms);

// Scans for nearby networks. Fills out[] with up to max unique SSIDs, strongest first.
size_t net_scan(char (*out)[NET_SSID_MAX + 1], size_t max);
// Starts the soft AP and the catch-all DNS server. pass may be "" for an open AP.
bool net_ap_begin(const char* ssid, const char* pass);
// The portal's root URL, e.g. "http://192.168.4.1/"
void net_ap_url(char* out, size_t size);
// Number of phones/PCs currently joined to the soft AP
int net_ap_station_count();
// Answers pending DNS queries. Call from loop() while the portal runs.
void net_ap_update();

uint32_t net_random();
uint32_t net_chip_id();
void net_restart();
