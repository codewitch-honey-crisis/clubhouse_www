// Entry point for the PC build of the firmware: env:native in platformio.ini
#include "Arduino.h"
#include "Wire.h"
#include "ESP8266WiFi.h"
#include "ESP8266mDNS.h"

HardwareSerial Serial;
EspClass ESP;
MDNSResponder MDNS;
WiFiClass WiFi;
TwoWire Wire;

int main() {
    host_net_init();
    setup();
    for (;;) {
        loop();
    }
}
