// Host stand-in for ESP8266WiFi: WiFiClient/WiFiServer over Winsock2 or BSD sockets.
// The server listens on 127.0.0.1:8080 by default. Override with environment
// variables PORT and BIND (BIND=0.0.0.0 to allow other devices on your LAN).
#pragma once
#include "Arduino.h"
#include <memory>

// The socket is shared between copies, like the core's refcounted ClientContext.
struct HostSock {
    host_sock_t fd;
    explicit HostSock(host_sock_t f) : fd(f) {}
    HostSock(const HostSock&) = delete;
    HostSock& operator=(const HostSock&) = delete;
    ~HostSock() {
        if (fd != HOST_BAD_SOCK) host_close(fd);
    }
};

class WiFiClient : public Print {
    std::shared_ptr<HostSock> s_;
    unsigned long timeout_ = 1000;

    bool valid() const { return s_ && s_->fd != HOST_BAD_SOCK; }
    // waits for the socket to become readable/writable; false on timeout or error
    bool wait(short events, int timeout_ms) {
        struct pollfd p;
        p.fd = s_->fd;
        p.events = events;
        p.revents = 0;
        return host_poll(&p, 1, timeout_ms) > 0 && (p.revents & (events | POLLHUP | POLLERR));
    }

public:
    WiFiClient() {}
    explicit WiFiClient(host_sock_t fd) : s_(std::make_shared<HostSock>(fd)) {}
    explicit operator bool() const { return valid(); }

    bool connected() {
        if (!valid()) return false;
        struct pollfd p;
        p.fd = s_->fd;
        p.events = POLLIN;
        p.revents = 0;
        if (host_poll(&p, 1, 0) > 0) {
            if (p.revents & (POLLHUP | POLLERR | POLLNVAL)) return available() > 0;
            if (p.revents & POLLIN) {
                char c;
                int r = (int)recv(s_->fd, &c, 1, MSG_PEEK);
                if (r == 0) return false;               // orderly shutdown
                if (r < 0 && !host_would_block()) return false;  // reset
            }
        }
        return true;
    }
    int available() { return valid() ? host_available(s_->fd) : 0; }
    int read(uint8_t* b, size_t n) {
        if (!valid()) return -1;
        int r = (int)recv(s_->fd, (char*)b, (int)n, 0);
        if (r < 0) return host_would_block() ? 0 : -1;
        return r;
    }
    int availableForWrite() { return valid() ? 2920 : 0; }
    size_t write(const uint8_t* b, size_t n) override {
        if (!valid()) return 0;
        size_t done = 0;
        while (done < n) {
            int r = (int)send(s_->fd, (const char*)b + done, (int)(n - done), HOST_SEND_FLAGS);
            if (r > 0) {
                done += (size_t)r;
            } else if (r < 0 && host_would_block()) {
                if (!wait(POLLOUT, 2000)) break;
            } else {
                break;
            }
        }
        return done;
    }
    void setTimeout(unsigned long ms) { timeout_ = ms; }
    void setNoDelay(bool on) {
        if (!valid()) return;
        int v = on ? 1 : 0;
        setsockopt(s_->fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&v, sizeof(v));
    }
    size_t readBytesUntil(char term, char* buf, size_t len) {
        size_t i = 0;
        if (!valid()) return 0;
        while (i < len) {
            char c;
            int r = (int)recv(s_->fd, &c, 1, 0);
            if (r == 1) {
                if (c == term) break;
                buf[i++] = c;
                continue;
            }
            if (r < 0 && host_would_block()) {
                if (!wait(POLLIN, (int)timeout_)) break;
                continue;
            }
            break;  // closed or error
        }
        return i;
    }
    // reads exactly len bytes unless the timeout runs out first, like Stream::readBytes
    size_t readBytes(char* buf, size_t len) {
        size_t i = 0;
        while (valid() && i < len) {
            int r = (int)recv(s_->fd, buf + i, (int)(len - i), 0);
            if (r > 0) {
                i += (size_t)r;
            } else if (r < 0 && host_would_block()) {
                if (!wait(POLLIN, (int)timeout_)) break;
            } else {
                break;
            }
        }
        return i;
    }
    void flush() {}
    void stop() {
        if (valid()) {
            shutdown(s_->fd, HOST_SHUT_BOTH);
            host_close(s_->fd);
            s_->fd = HOST_BAD_SOCK;
        }
    }
};

class WiFiServer {
    int port_;
    host_sock_t fd_ = HOST_BAD_SOCK;

public:
    // the device port (80) is ignored on the PC: PORT or 8080 is used
    explicit WiFiServer(int) {
        const char* e = getenv("PORT");
        port_ = (e && *e) ? atoi(e) : 8080;
    }
    void begin() {
        const char* bind_addr = getenv("BIND");
        if (bind_addr == nullptr || *bind_addr == '\0') bind_addr = "127.0.0.1";
        fd_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd_ == HOST_BAD_SOCK) {
            fprintf(stderr, "socket() failed\n");
            exit(1);
        }
#ifndef _WIN32  // on Windows SO_REUSEADDR lets other processes steal the port
        int one = 1;
        setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof(one));
#endif
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_port = htons((unsigned short)port_);
        if (inet_pton(AF_INET, bind_addr, &a.sin_addr) != 1) {
            fprintf(stderr, "bad BIND address: %s\n", bind_addr);
            exit(1);
        }
        if (bind(fd_, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(fd_, 8) != 0) {
            fprintf(stderr, "can't listen on %s:%d (in use? try setting PORT)\n", bind_addr, port_);
            exit(1);
        }
        host_set_nonblocking(fd_);
        printf("host: listening on http://%s:%d/\n",
               strcmp(bind_addr, "0.0.0.0") == 0 ? "127.0.0.1" : bind_addr, port_);
        fflush(stdout);
    }
    WiFiClient accept() {
        host_sock_t c = ::accept(fd_, nullptr, nullptr);
        if (c == HOST_BAD_SOCK) {
            host_sleep_ms(1);  // nothing pending: don't spin a CPU core
            return WiFiClient();
        }
        host_set_nonblocking(c);
        return WiFiClient(c);
    }
};

#define WIFI_STA 1
#define WL_CONNECTED 3

struct IPAddress {
    uint8_t octets[4] = {127, 0, 0, 1};
    uint8_t operator[](int i) const { return octets[i & 3]; }
};

struct WiFiClass {
    void mode(int) {}
    inline bool hostname(const char*) { return true; }
    void begin(const char*, const char*) {}
    int status() { return WL_CONNECTED; }
    IPAddress localIP() { return IPAddress(); }
};
extern WiFiClass WiFi;
