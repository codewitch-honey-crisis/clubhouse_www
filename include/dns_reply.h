#pragma once
// The setup portal's catch-all DNS answers, kept free of any network code so
// the PC builds can test them. src/net.cpp feeds it the queries from UDP port 53.
//
// Every name resolves to the portal: an IPv4 lookup (A, or ANY) gets the given
// address. Every other lookup type (AAAA, HTTPS, SVCB...) gets "no error, but no
// records", never "no such name". Phones ask for several types of the same name
// at once, and a "no such name" on one of them can make the whole name look
// unresolvable, so the phone's captive portal check never runs and no sign-in
// page pops up.
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// largest query we take (plain DNS over UDP, no EDNS0 extensions)
#define DNS_QUERY_MAX 512
// what an answer adds to the query
#define DNS_ANSWER_SIZE 16
// a buffer this big always fits the reply
#define DNS_BUFFER_SIZE (DNS_QUERY_MAX + DNS_ANSWER_SIZE)

// Turns the query in buf[0..len) into its reply, in place. size is the size of
// buf (DNS_BUFFER_SIZE always fits). ip is the address to answer with, ttl its
// lifetime in seconds. Returns the length of the reply to send, or 0 to send
// nothing (not a query, or too short to answer).
size_t dns_reply(uint8_t* buf, size_t len, size_t size, const uint8_t ip[4], uint32_t ttl);

#ifdef __cplusplus
}
#endif
