// Host tests for the captive-portal DNS reply.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "station_dns.h"

int check_failures;

static const uint8_t ADDRESS[4] = {192, 168, 4, 1};

// captive.apple.com, type and class as given.
static size_t make_query(uint8_t *out, uint16_t type)
{
    static const uint8_t HEAD[12] = {0x12, 0x34, 0x01, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
    static const uint8_t NAME[] = {7, 'c', 'a', 'p', 't', 'i', 'v', 'e', 5, 'a',
                                   'p', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0};
    memcpy(out, HEAD, sizeof(HEAD));
    memcpy(out + 12, NAME, sizeof(NAME));
    const uint8_t tail[4] = {(uint8_t)(type >> 8), (uint8_t)type, 0, 1};
    memcpy(out + 12 + sizeof(NAME), tail, 4);
    return 12 + sizeof(NAME) + 4;
}

enum { A = 1, AAAA = 28 };

static void test_a_query(void)
{
    uint8_t query[64], reply[128];
    const size_t len = make_query(query, A);
    const size_t n = station_dns_reply(query, len, ADDRESS, reply, sizeof(reply));
    CHECK_EQ_INT(n, len + 16);
    CHECK_EQ_INT(reply[0], 0x12);
    CHECK_EQ_INT(reply[1], 0x34);
    CHECK_EQ_INT(reply[2] & 0x80, 0x80);  // response
    CHECK_EQ_INT(reply[3] & 0x0f, 0);     // no error
    CHECK_EQ_INT(reply[5], 1);            // one question
    CHECK_EQ_INT(reply[7], 1);            // one answer
    CHECK(memcmp(reply + 12, query + 12, len - 12) == 0);
    const uint8_t answer[16] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 192, 168, 4, 1};
    CHECK(memcmp(reply + len, answer, sizeof(answer)) == 0);
    for (size_t size = 0; size < n; ++size) {
        CHECK_EQ_INT(station_dns_reply(query, len, ADDRESS, reply, size), 0);
    }
}

static void test_other_types(void)
{
    const uint16_t types[] = {AAAA, 65, 16, 255};
    for (int i = 0; i < 4; ++i) {
        uint8_t query[64], reply[128];
        const size_t len = make_query(query, types[i]);
        const size_t n = station_dns_reply(query, len, ADDRESS, reply, sizeof(reply));
        CHECK_EQ_INT(n, len);
        CHECK_EQ_INT(reply[3] & 0x0f, 0);
        CHECK_EQ_INT(reply[7], 0);
        CHECK(memcmp(reply + 12, query + 12, len - 12) == 0);
    }
}

static void expect_ignored(const uint8_t *query, size_t len, int line)
{
    // A heap copy of exactly len bytes, so that a read past the end is caught.
    uint8_t *copy = malloc(len > 0 ? len : 1);
    memcpy(copy, query, len);
    uint8_t reply[256];
    if (station_dns_reply(copy, len, ADDRESS, reply, sizeof(reply)) != 0) {
        fprintf(stderr, "line %d: malformed query answered\n", line);
        ++check_failures;
    }
    free(copy);
}

static void test_malformed(void)
{
    uint8_t query[64];
    const size_t len = make_query(query, A);
    for (size_t n = 0; n < len; ++n) {
        expect_ignored(query, n, __LINE__);
    }
    uint8_t bad[128];
    memcpy(bad, query, len);
    bad[2] |= 0x80;  // a response
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[2] |= 0x08;  // not a standard query (opcode)
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[5] = 2;  // two questions
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[5] = 0;
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[12] = 63;  // a label past the end
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[12] = 0xc0;  // a compression pointer in a question
    expect_ignored(bad, len, __LINE__);
    memcpy(bad, query, len);
    bad[12] = 64;  // a label over 63 bytes
    expect_ignored(bad, len, __LINE__);
    memset(bad, 1, sizeof(bad));
    memcpy(bad, query, 12);
    expect_ignored(bad, sizeof(bad), __LINE__);  // a name that never ends
}

// The root name (".") is a legal question.
static void test_root_name(void)
{
    const uint8_t query[17] = {0, 1, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1};
    uint8_t reply[64];
    CHECK_EQ_INT(station_dns_reply(query, sizeof(query), ADDRESS, reply, sizeof(reply)),
                 sizeof(query) + 16);
}

int main(void)
{
    test_a_query();
    test_other_types();
    test_malformed();
    test_root_name();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_dns: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_dns: all checks passed\n");
    return 0;
}
