#pragma once
#include <stdint.h>

typedef struct {
    uint32_t uptime_seconds;
    uint32_t free_bytes;
    uint8_t ws_clients;  // open WebSocket connections (browser tabs)
} web_status_t;