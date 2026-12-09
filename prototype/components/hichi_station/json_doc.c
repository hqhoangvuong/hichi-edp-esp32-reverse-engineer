#include <stdlib.h>
#include <string.h>

// jsmn's code, only here; json_doc.h then sees jsmn.h as already included.
#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"  // third_party/jsmn, v1.1.0, MIT

#include "json_doc.h"

bool json_doc_parse(json_doc_t *d, jsmntok_t *tokens, unsigned max, const char *json, size_t len)
{
    jsmn_parser parser;
    jsmn_init(&parser);
    const int count = jsmn_parse(&parser, json, len, tokens, max);
    *d = (json_doc_t){json, tokens, count < 0 ? 0 : count};
    return count >= 1;
}

// Index just past token i and everything inside it.
static int skip(const json_doc_t *d, int i)
{
    int next = i + 1;
    for (int child = 0; child < d->tok[i].size && next < d->count; ++child) {
        next = skip(d, next);
    }
    return next;
}

bool json_token_is(const json_doc_t *d, int i, const char *text)
{
    const jsmntok_t *t = &d->tok[i];
    const size_t n = (size_t)(t->end - t->start);
    return strlen(text) == n && memcmp(d->json + t->start, text, n) == 0;
}

int json_member(const json_doc_t *d, int obj, const char *key)
{
    if (obj < 0 || d->tok[obj].type != JSMN_OBJECT) {
        return -1;
    }
    int i = obj + 1;
    for (int k = 0; k < d->tok[obj].size && i + 1 < d->count; ++k) {
        if (d->tok[i].type == JSMN_STRING && json_token_is(d, i, key)) {
            return i + 1;
        }
        i = skip(d, i);
    }
    return -1;
}

int json_element(const json_doc_t *d, int arr, int index)
{
    if (arr < 0 || d->tok[arr].type != JSMN_ARRAY || index >= d->tok[arr].size) {
        return -1;
    }
    int i = arr + 1;
    for (int k = 0; k < index && i < d->count; ++k) {
        i = skip(d, i);
    }
    return i < d->count ? i : -1;
}

bool json_is_null(const json_doc_t *d, int i)
{
    return i >= 0 && d->tok[i].type == JSMN_PRIMITIVE && json_token_is(d, i, "null");
}

bool json_number(const json_doc_t *d, int i, double *value)
{
    if (i < 0 || d->tok[i].type != JSMN_PRIMITIVE) {
        return false;
    }
    char text[32];
    const int n = d->tok[i].end - d->tok[i].start;
    if (n <= 0 || n >= (int)sizeof(text)) {
        return false;
    }
    memcpy(text, d->json + d->tok[i].start, (size_t)n);
    text[n] = '\0';
    char *end;
    *value = strtod(text, &end);
    return end == text + n && (text[0] == '-' || (text[0] >= '0' && text[0] <= '9'));
}

int json_round(double v)
{
    return v >= 0 ? (int)(v + 0.5) : -(int)(-v + 0.5);
}

bool json_temperature(const json_doc_t *d, int i, int8_t *out)
{
    double v;
    if (!json_number(d, i, &v) || v < -60.0 || v > 60.0) {
        return false;
    }
    *out = (int8_t)json_round(v);
    return true;
}
