// Minimal host (Windows / Linux / macOS) stand-in for the bits of the
// Arduino/ESP8266 core that main.cpp uses, so the firmware can run on a PC.
#pragma once
#include "host_platform.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <chrono>

#define PROGMEM
#define PSTR(s) (s)
#define memcpy_P memcpy
// the clasptree routing tables read their state machine with these
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define pgm_read_word(p) (*(const uint16_t*)(p))

static inline uint64_t micros64() {
    using namespace std::chrono;
    static const steady_clock::time_point t0 = steady_clock::now();
    return (uint64_t)duration_cast<microseconds>(steady_clock::now() - t0).count();
}
static inline uint32_t millis() { return (uint32_t)(micros64() / 1000); }
static inline void delay(unsigned ms) { host_sleep_ms(ms); }

class Print {
public:
    virtual ~Print() {}
    virtual size_t write(const uint8_t* b, size_t n) = 0;
    size_t printf(const char* fmt, ...) HOST_PRINTF_FMT(2, 3) {
        va_list a;
        va_start(a, fmt);
        size_t n = vprint(fmt, a);
        va_end(a);
        return n;
    }
    // PSTR() strings are ordinary strings on the PC
    size_t printf_P(const char* fmt, ...) HOST_PRINTF_FMT(2, 3) {
        va_list a;
        va_start(a, fmt);
        size_t n = vprint(fmt, a);
        va_end(a);
        return n;
    }
    size_t vprint(const char* fmt, va_list a) {
        char buf[512];
        int n = vsnprintf(buf, sizeof(buf), fmt, a);
        if (n < 0) return 0;
        if ((size_t)n >= sizeof(buf)) n = sizeof(buf) - 1;
        return write((const uint8_t*)buf, (size_t)n);
    }
    size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
    size_t print(char c) { return write((const uint8_t*)&c, 1); }
    size_t println(const char* s = "") { size_t n = print(s); return n + print("\n"); }
};

class HardwareSerial : public Print {
public:
    void begin(unsigned long) {}
    size_t write(const uint8_t* b, size_t n) override {
        fwrite(b, 1, n, stdout);
        fflush(stdout);
        return n;
    }
};
extern HardwareSerial Serial;

// fixed fake value so tests can check it round-trips
struct EspClass { uint32_t getFreeHeap() { return 41234; } };
extern EspClass ESP;

void setup();
void loop();
