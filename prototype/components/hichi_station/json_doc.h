#pragma once

// JSON helpers on top of jsmn, private to the component. json_doc.c holds
// jsmn's code; this header only declares its types.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define JSMN_HEADER
#define JSMN_STRICT
#include "jsmn.h"  // third_party/jsmn, v1.1.0, MIT

typedef struct {
    const char *json;
    const jsmntok_t *tok;
    int count;
} json_doc_t;

// Parses json into tokens (at most max); false when there is no token at all.
bool json_doc_parse(json_doc_t *d, jsmntok_t *tokens, unsigned max, const char *json, size_t len);
bool json_token_is(const json_doc_t *d, int i, const char *text);
// Value token of key in the object at index obj, or -1.
int json_member(const json_doc_t *d, int obj, const char *key);
// Token of element index in the array at arr, or -1.
int json_element(const json_doc_t *d, int arr, int index);
bool json_is_null(const json_doc_t *d, int i);
// A number token (not a string, true, false or null).
bool json_number(const json_doc_t *d, int i, double *value);
int json_round(double v);  // half away from zero
// A number from -60 to 60, rounded.
bool json_temperature(const json_doc_t *d, int i, int8_t *out);
