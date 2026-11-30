#pragma once

#include <stdio.h>

extern int check_failures;

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
        ++check_failures; \
    } \
} while (0)

#define CHECK_EQ_INT(actual, expected) do { \
    const long long a_ = (long long)(actual); \
    const long long e_ = (long long)(expected); \
    if (a_ != e_) { \
        fprintf(stderr, "%s:%d: CHECK failed: %s == %lld, expected %lld\n", \
                __FILE__, __LINE__, #actual, a_, e_); \
        ++check_failures; \
    } \
} while (0)
