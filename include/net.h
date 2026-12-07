#pragma once
// Wi-Fi plumbing for the station and the configuration portal.
// src/net.cpp has the ESP8266 implementation and a PC stand-in for the host builds.
#include <stddef.h>
#include <stdint.h>

#define NET_SSID_MAX 32  // 802.11 limit, not counting the terminator
#define NET_PASS_MAX 64  // WPA2: 8..63 characters, or 64 hex digits

// How many networks the portal remembers. The ESP8266 SDK's AP cache holds 5 at most.
#ifndef NET_SAVED_MAX
#define NET_SAVED_MAX 5
#endif
#if NET_SAVED_MAX < 1 || NET_SAVED_MAX > 5
#error NET_SAVED_MAX must be 1 to 5
#endif

typedef struct {
    char ssid[NET_SSID_MAX + 1];
    char pass[NET_PASS_MAX + 1];
} net_creds_t;

// Networks saved by the portal, newest first, one per SSID. On the ESP8266 these
// live in the SDK's own AP cache (wifi_station_ap_number_set/get_ap_info), in its
// Wi-Fi config sectors in flash. out needs room for NET_SAVED_MAX entries.
// Returns how many were filled in.
size_t net_load_saved(net_creds_t* out);
// Remembers a network as the newest. An older entry with the same SSID is
// replaced, and the oldest is dropped when the list is full.
bool net_save_creds(const char* ssid, const char* pass);

// Connects as a station without writing anything to flash. Gives up after
// timeout_ms, or early if the password is rejected.
bool net_connect(const char* ssid, const char* pass, uint32_t timeout_ms);

// Scans for nearby networks. Fills out[] with up to max unique SSIDs, strongest first.
size_t net_scan(char (*out)[NET_SSID_MAX + 1], size_t max);
// Starts the soft AP and the catch-all DNS server. pass may be "" for an open AP.
bool net_ap_begin(const char* ssid, const char* pass);
// The portal's root URL, e.g. "http://4.3.2.1/"
void net_ap_url(char* out, size_t size);
// Number of phones/PCs currently joined to the soft AP
int net_ap_station_count();
// Answers pending DNS queries. Call from loop() while the portal runs.
void net_ap_update();

uint32_t net_random();
uint32_t net_chip_id();
void net_restart();