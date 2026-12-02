#include "station_dns.h"

#include <string.h>

enum {
    HEADER_LEN = 12,
    FLAGS_RESPONSE = 0x80,
    FLAGS_OPCODE = 0x78,
    TYPE_A = 1,
    CLASS_IN = 1,
    MAX_LABEL = 63,
    MAX_NAME = 255,
    ANSWER_LEN = 16,
};

// Index just past the question's type and class, 0 when the packet is bad.
static size_t question_end(const uint8_t *q, size_t len)
{
    size_t pos = HEADER_LEN;
    for (;;) {
        if (pos >= len || pos - HEADER_LEN >= MAX_NAME) {
            return 0;
        }
        const size_t label = q[pos];
        ++pos;
        if (label == 0) {
            break;
        }
        // Over 63 is a compression pointer or reserved; not valid in a question.
        if (label > MAX_LABEL || label > len - pos) {
            return 0;
        }
        pos += label;
    }
    return len - pos < 4 ? 0 : pos + 4;
}

size_t station_dns_reply(const uint8_t *query, size_t len, const uint8_t address[4], uint8_t *out,
                         size_t size)
{
    if (len < HEADER_LEN || (query[2] & (FLAGS_RESPONSE | FLAGS_OPCODE)) != 0 || query[4] != 0 ||
        query[5] != 1) {
        return 0;
    }
    const size_t end = question_end(query, len);
    if (end == 0) {
        return 0;
    }
    const unsigned type = (unsigned)query[end - 4] << 8 | query[end - 3];
    const unsigned klass = (unsigned)query[end - 2] << 8 | query[end - 1];
    const int answers = type == TYPE_A && klass == CLASS_IN ? 1 : 0;
    const size_t total = end + (size_t)answers * ANSWER_LEN;
    if (total > size) {
        return 0;
    }
    memcpy(out, query, end);
    out[2] = (uint8_t)(FLAGS_RESPONSE | 0x04 | (query[2] & 0x01));  // authoritative, RD kept
    out[3] = 0;
    memset(out + 6, 0, 6);
    out[7] = (uint8_t)answers;
    if (answers == 1) {
        const uint8_t answer[ANSWER_LEN] = {0xc0, HEADER_LEN, 0,          TYPE_A,     0,
                                            CLASS_IN, 0,          0,      0,          0,
                                            0,        4,          address[0], address[1], address[2],
                                            address[3]};
        memcpy(out + end, answer, ANSWER_LEN);
    }
    return total;
}
