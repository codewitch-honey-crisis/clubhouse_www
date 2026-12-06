#include "dns_reply.h"

// https://www.rfc-editor.org/rfc/rfc1035#section-4.1
#define DNS_HEADER_SIZE 12
#define DNS_TYPE_A 1
#define DNS_TYPE_ANY 255
#define DNS_CLASS_IN 1
#define DNS_CLASS_ANY 255
#define DNS_RCODE_FORMERR 1
#define DNS_RCODE_NOTIMP 4

static void put16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t* p) {
    return (uint16_t)((p[0] << 8) | p[1]);
}

// a reply that's just the header: an error code, no records
static size_t header_only(uint8_t* buf, uint8_t rcode) {
    buf[2] = (uint8_t)(0x80 | (buf[2] & 0x79));  // QR, keep opcode and RD
    buf[3] = rcode;
    put16(buf + 4, 0);  // QDCOUNT
    put16(buf + 6, 0);  // ANCOUNT
    put16(buf + 8, 0);  // NSCOUNT
    put16(buf + 10, 0); // ARCOUNT
    return DNS_HEADER_SIZE;
}

size_t dns_reply(uint8_t* buf, size_t len, size_t size, const uint8_t ip[4], uint32_t ttl) {
    if (buf == NULL || len < DNS_HEADER_SIZE || len > size) {
        return 0;
    }
    if (buf[2] & 0x80) {
        return 0;  // a response, not a query: never answer those
    }
    if ((buf[2] & 0x78) != 0) {
        return header_only(buf, DNS_RCODE_NOTIMP);  // not a standard query
    }
    if (get16(buf + 4) != 1) {
        return header_only(buf, DNS_RCODE_FORMERR);  // exactly one question, please
    }
    // the name: length-prefixed labels, ending with a zero length
    size_t pos = DNS_HEADER_SIZE;
    size_t name_len = 0;
    for (;;) {
        if (pos >= len) {
            return header_only(buf, DNS_RCODE_FORMERR);
        }
        const uint8_t label = buf[pos];
        if (label == 0) {
            ++pos;
            break;
        }
        if (label & 0xC0) {
            // a compression pointer, which a lone question never needs
            return header_only(buf, DNS_RCODE_FORMERR);
        }
        name_len += label + 1;
        if (name_len > 255) {
            return header_only(buf, DNS_RCODE_FORMERR);
        }
        pos += label + 1;
    }
    if (pos + 4 > len) {
        return header_only(buf, DNS_RCODE_FORMERR);
    }
    const uint16_t qtype = get16(buf + pos);
    const uint16_t qclass = get16(buf + pos + 2);
    const size_t end = pos + 4;  // anything after the question (EDNS0) is dropped
    const int answer = (qtype == DNS_TYPE_A || qtype == DNS_TYPE_ANY) &&
                       (qclass == DNS_CLASS_IN || qclass == DNS_CLASS_ANY);
    if (answer && end + DNS_ANSWER_SIZE > size) {
        return 0;
    }

    buf[2] = (uint8_t)(0x80 | 0x04 | (buf[2] & 0x01));  // QR, AA, keep RD
    buf[3] = 0x80;                                      // RA, no error
    put16(buf + 6, answer ? 1 : 0);                     // ANCOUNT
    put16(buf + 8, 0);                                  // NSCOUNT
    put16(buf + 10, 0);                                 // ARCOUNT
    if (!answer) {
        return end;  // "no error, no records" (NODATA)
    }
    uint8_t* a = buf + end;
    put16(a, 0xC000 | DNS_HEADER_SIZE);  // the name: points at the question's
    put16(a + 2, DNS_TYPE_A);
    put16(a + 4, DNS_CLASS_IN);
    put16(a + 6, (uint16_t)(ttl >> 16));
    put16(a + 8, (uint16_t)ttl);
    put16(a + 10, 4);
    a[12] = ip[0];
    a[13] = ip[1];
    a[14] = ip[2];
    a[15] = ip[3];
    return end + DNS_ANSWER_SIZE;
}
