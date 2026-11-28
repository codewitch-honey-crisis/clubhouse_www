#pragma once
#include "../../sha1.h"
typedef SHA1_CTX br_sha1_context;
static inline void br_sha1_init(br_sha1_context* c) { SHA1Init(c); }
static inline void br_sha1_update(br_sha1_context* c, const void* d, size_t n) { SHA1Update(c, (const unsigned char*)d, (uint32_t)n); }
static inline void br_sha1_out(const br_sha1_context* c, void* out) { SHA1_CTX t = *c; SHA1Final((unsigned char*)out, &t); }
