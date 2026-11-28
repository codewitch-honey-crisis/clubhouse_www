#pragma once
#include "Arduino.h"
#include <memory>
#include <string>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
// fd is shared between copies (like the core's refcounted ClientContext)
struct HostSock { int fd; explicit HostSock(int f) : fd(f) {} HostSock(const HostSock&) = delete; ~HostSock() { if (fd >= 0) close(fd); } };
class WiFiClient : public Print {
    std::shared_ptr<HostSock> s_;
    unsigned long timeout_ = 1000;
public:
    WiFiClient() {}
    explicit WiFiClient(int fd) : s_(std::make_shared<HostSock>(fd)) {}
    explicit operator bool() const { return s_ && s_->fd >= 0; }
    bool connected() {
        if (!s_ || s_->fd < 0) return false;
        pollfd p{s_->fd, POLLIN, 0};
        if (poll(&p, 1, 0) > 0) {
            if (p.revents & (POLLHUP | POLLERR)) return available() > 0;
            if (p.revents & POLLIN) { char c; ssize_t r = recv(s_->fd, &c, 1, MSG_PEEK | MSG_DONTWAIT); if (r == 0) return false; }
        }
        return true;
    }
    int available() { if (!s_ || s_->fd < 0) return 0; int n = 0; ioctl(s_->fd, FIONREAD, &n); return n; }
    int read(uint8_t* b, size_t n) { ssize_t r = recv(s_->fd, b, n, MSG_DONTWAIT); return r < 0 ? -1 : (int)r; }
    int availableForWrite() { return s_ && s_->fd >= 0 ? 2920 : 0; }
    size_t write(const uint8_t* b, size_t n) override {
        if (!s_ || s_->fd < 0) return 0;
        size_t done = 0;
        while (done < n) { ssize_t r = send(s_->fd, b + done, n - done, MSG_NOSIGNAL); if (r <= 0) break; done += (size_t)r; }
        return done;
    }
    void setTimeout(unsigned long ms) { timeout_ = ms; }
    void setNoDelay(bool on) { int v = on; setsockopt(s_->fd, IPPROTO_TCP, TCP_NODELAY, &v, sizeof(v)); }
    size_t readBytesUntil(char term, char* buf, size_t len) {
        size_t i = 0;
        while (i < len) {
            pollfd p{s_->fd, POLLIN, 0};
            if (poll(&p, 1, (int)timeout_) <= 0) break;
            char c; ssize_t r = recv(s_->fd, &c, 1, 0);
            if (r <= 0) break;
            if (c == term) break;
            buf[i++] = c;
        }
        return i;
    }
    void flush() {}
    void stop() { if (s_ && s_->fd >= 0) { shutdown(s_->fd, SHUT_RDWR); close(s_->fd); s_->fd = -1; } }
};
class WiFiServer {
    int port_, fd_ = -1;
public:
    explicit WiFiServer(int port) : port_(port) { const char* e = getenv("PORT"); if (e) port_ = atoi(e); }
    void begin() {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        int one = 1; setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port_); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(fd_, (sockaddr*)&a, sizeof(a)) || listen(fd_, 8)) { perror("bind"); exit(1); }
        fcntl(fd_, F_SETFL, O_NONBLOCK);
    }
    WiFiClient accept() { int c = ::accept(fd_, nullptr, nullptr); if (c < 0) { usleep(1000); return WiFiClient(); } return WiFiClient(c); }
};
#define WIFI_STA 1
#define WL_CONNECTED 3
struct IPAddress { std::string toString() const { return "127.0.0.1"; } };
struct WiFiClass { void mode(int) {} void begin(const char*, const char*) {} int status() { return WL_CONNECTED; } IPAddress localIP() { return {}; } };
extern WiFiClass WiFi;
