// Minimal host (Linux/POSIX) stand-in for the bits of the Arduino/ESP8266 core
// that main.cpp uses, so the firmware can be run and tested on a PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#define PROGMEM
#define PSTR(s) (s)
#define memcpy_P memcpy
static inline uint64_t micros64() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000ULL + t.tv_nsec / 1000; }
static inline uint32_t millis() { return (uint32_t)(micros64() / 1000); }
static inline void delay(unsigned ms) { usleep(ms * 1000); }
class Print {
public:
    virtual ~Print() {}
    virtual size_t write(const uint8_t* b, size_t n) = 0;
    size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
        char buf[512]; va_list a; va_start(a, fmt); int n = vsnprintf(buf, sizeof(buf), fmt, a); va_end(a);
        return n > 0 ? write((const uint8_t*)buf, (size_t)n) : 0;
    }
    size_t print(const char* s) { return write((const uint8_t*)s, strlen(s)); }
    size_t print(char c) { return write((const uint8_t*)&c, 1); }
    size_t println(const char* s = "") { size_t n = print(s); return n + print("\n"); }
};
class HardwareSerial : public Print {
public:
    void begin(unsigned long) {}
    size_t write(const uint8_t* b, size_t n) override { fwrite(b, 1, n, stdout); fflush(stdout); return n; }
};
extern HardwareSerial Serial;
struct EspClass { uint32_t getFreeHeap() { return 41234; } };
extern EspClass ESP;
void setup();
void loop();
