#pragma once
// Wi-Fi configuration portal: a soft AP with a catch-all DNS server, serving the
// site in www_portal/ (embedded as portal_content.h). The display shows a QR code
// to join the AP, and once a phone has joined, a QR code for the portal's URL.
#include <stddef.h>

class WiFiClient;

// Scans for networks, then starts the AP and DNS server.
// had_creds: there were credentials that failed to connect. The portal then
// restarts the device after PORTAL_RETRY_MS with nobody joined, to try again
// (useful when the router was just down). Without credentials it runs until
// it's configured.
// device_host: what to tell the user to browse to afterwards, e.g. "esp01.local"
void portal_begin(bool had_creds, const char* device_host);
// call from loop() while the portal runs
void portal_update();
// handles one HTTP request. body is the request body (may be empty)
void portal_handle_request(WiFiClient& client, const char* method, const char* uri, const char* body);

// ---- used by the pages in www_portal --------------------------------------
size_t portal_network_count();
const char* portal_network(size_t index);
// the last validation error, or "" (cleared once the page has been sent)
const char* portal_error();
// the SSID from the last form post (to refill the form, and for the saved page)
const char* portal_form_ssid();
const char* portal_device_host();
