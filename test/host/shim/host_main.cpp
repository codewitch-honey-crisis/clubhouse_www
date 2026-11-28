#include "Arduino.h"
#include "ESP8266WiFi.h"
#include "ESP8266mDNS.h"
HardwareSerial Serial; EspClass ESP; MDNSResponder MDNS; WiFiClass WiFi;
int main() { setup(); for (;;) loop(); }
