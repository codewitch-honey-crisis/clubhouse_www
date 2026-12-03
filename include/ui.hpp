#pragma once
#include "interface.h"
void ui_init();
// true if a display was found. Without one the device runs headless.
bool ui_present();
// true if the display is big enough to show a QR code a phone can scan (128x64).
// A 128x32 panel shows the setup portal as text instead.
bool ui_can_show_qr();
void ui_update(const web_status_t& status, const char* host_str);
// setup portal: a QR code to join the soft AP, with the SSID and password beside it
// (on 128x32: the SSID, password and portal address as text). pass may be "" for an open AP.
void ui_show_portal_join(const char* qr_text, const char* ssid, const char* pass, const char* url);
// setup portal, once a phone has joined: a QR code for the portal's URL
void ui_show_portal_open(const char* qr_text, const char* url);
// two centered lines, e.g. "Saved" / "Restarting..."
void ui_show_message(const char* line1, const char* line2);
