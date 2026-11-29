// Thin portability layer for the host shim: Win32 (Winsock2, MinGW-w64 GCC)
// and POSIX (Linux/macOS). Included first by Arduino.h.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

// compiler portability: MSVC has no __attribute__ and spells strncasecmp differently
#if defined(__GNUC__) || defined(__clang__)
#define HOST_PRINTF_FMT(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#define HOST_PRINTF_FMT(fmt_idx, arg_idx)
#endif
#ifdef _MSC_VER
#define strncasecmp _strnicmp
#define strcasecmp _stricmp
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// WSAPoll needs Vista or later
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0600
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

typedef SOCKET host_sock_t;
#define HOST_BAD_SOCK INVALID_SOCKET
#define HOST_SEND_FLAGS 0
#define HOST_SHUT_BOTH SD_BOTH

static inline int host_poll(struct pollfd* p, unsigned long n, int timeout_ms) { return WSAPoll(p, n, timeout_ms); }
static inline void host_close(host_sock_t s) { closesocket(s); }
static inline int host_available(host_sock_t s) {
    u_long n = 0;
    return ioctlsocket(s, FIONREAD, &n) == 0 ? (int)n : 0;
}
static inline void host_set_nonblocking(host_sock_t s) {
    u_long one = 1;
    ioctlsocket(s, FIONBIO, &one);
}
static inline bool host_would_block() {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINTR;
}
static inline void host_sleep_ms(unsigned ms) { Sleep(ms); }
static inline void host_net_init() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed\n");
        exit(1);
    }
}

#else  // POSIX

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <unistd.h>
#include <strings.h>

typedef int host_sock_t;
#define HOST_BAD_SOCK (-1)
#ifdef MSG_NOSIGNAL
#define HOST_SEND_FLAGS MSG_NOSIGNAL
#else
#define HOST_SEND_FLAGS 0  // macOS: SO_NOSIGPIPE is set per socket instead
#endif
#define HOST_SHUT_BOTH SHUT_RDWR

static inline int host_poll(struct pollfd* p, unsigned long n, int timeout_ms) { return poll(p, (nfds_t)n, timeout_ms); }
static inline void host_close(host_sock_t s) { close(s); }
static inline int host_available(host_sock_t s) {
    int n = 0;
    return ioctl(s, FIONREAD, &n) == 0 ? n : 0;
}
static inline void host_set_nonblocking(host_sock_t s) {
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
}
static inline bool host_would_block() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static inline void host_sleep_ms(unsigned ms) { usleep(ms * 1000); }
static inline void host_net_init() {}

#endif
