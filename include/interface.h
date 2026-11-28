#pragma once
#include <stdint.h>

typedef struct {
    uint32_t uptime_seconds;
    uint32_t free_bytes;
} web_status_t;