// Host tests for the setup page: rendered HTML, read back like a browser does.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "station_setup_form.h"
#include "station_setup_page.h"

int check_failures;

static char page[STATION_PAGE_MAX + 1];

static station_setup_values_t values;

static const char *render(const station_settings_t *s, const char *error)
{
    station_setup_values_from_settings(s, &values);
    memset(page, 0, sizeof(page));
    const size_t len = station_setup_page_render(&values, error, page, sizeof(page));
    CHECK(len > 0);
    CHECK_EQ_INT(strlen(page), len);
    return page;
}

static station_settings_t sample(void)
{
    station_settings_t s;
    station_settings_default(&s);
    snprintf(s.ssid, sizeof(s.ssid), "My \"net\" <1> & 'co'");
    snprintf(s.password, sizeof(s.password), "Tr0ub4dor&3");
    snprintf(s.place, sizeof(s.place), "Đà Nẵng <x>");
    snprintf(s.latitude, sizeof(s.latitude), "16.5");
    snprintf(s.longitude, sizeof(s.longitude), "108.25");
    snprintf(s.airport, sizeof(s.airport), "VVTS");
    s.start_hour = 7;
    s.end_hour = 22;
    s.temp_offset_c10 = -5;
    s.holiday_mask = STATION_HOLIDAYS_ALL & ~(1u << STATION_HOLIDAY_ARMY);
    s.birthday_count = 3;
    s.birthdays[0] = (station_birthday_t){"Mẹ & <b>", 12, 14, 0};
    s.birthdays[1] = (station_birthday_t){"O'An \"x\"", 2, 29, 1960};
    s.birthdays[2] = (station_birthday_t){"Z", 1, 1, 2100};
    return s;
}

// ---- a tiny browser ----

static void unescape_append(char *out, size_t size, const char *from, const char *end)
{
    size_t n = strlen(out);
    while (from < end && n + 1 < size) {
        static const struct { const char *entity; char c; } ENTITIES[] = {
            {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&#39;", '\''}};
        bool matched = false;
        for (size_t i = 0; i < 5; ++i) {
            const size_t len = strlen(ENTITIES[i].entity);
            if ((size_t)(end - from) >= len && strncmp(from, ENTITIES[i].entity, len) == 0) {
                out[n++] = ENTITIES[i].c;
                from += len;
                matched = true;
                break;
            }
        }
        if (!matched) {
            out[n++] = *from++;
        }
    }
    out[n] = '\0';
}

static void encode_append(char *body, size_t size, const char *key, const char *value)
{
    char pair[4096];
    size_t n = 0;
    n += (size_t)snprintf(pair + n, sizeof(pair) - n, "%s%s=", body[0] == '\0' ? "" : "&", key);
    for (const unsigned char *p = (const unsigned char *)value; *p != '\0' && n + 4 < sizeof(pair); ++p) {
        n += (size_t)snprintf(pair + n, sizeof(pair) - n, "%%%02X", *p);
    }
    strncat(body, pair, size - strlen(body) - 1);
}

// The value="" attribute of the element that holds name="key"; false when absent.
static bool attribute(const char *html, const char *key, char *out, size_t size)
{
    char needle[40];
    snprintf(needle, sizeof(needle), "name=\"%s\"", key);
    const char *const at = strstr(html, needle);
    if (at == NULL) {
        return false;
    }
    const char *const end = strchr(at, '>');
    const char *value = strstr(at, "value=\"");
    out[0] = '\0';
    if (value == NULL || value > end) {
        return true;
    }
    value += strlen("value=\"");
    const char *const quote = strchr(value, '"');
    unescape_append(out, size, value, quote);
    return true;
}

static void post_page(const char *html, char *body, size_t size)
{
    char value[2048];
    body[0] = '\0';
    for (const char *const *key = (const char *const[]){"ssid", "password", "place", "lat", "lon",
                                                        "airport", "start", "end", "offset",
                                                        NULL};
         *key != NULL; ++key) {
        CHECK(attribute(html, *key, value, sizeof(value)));
        encode_append(body, size, *key, value);
    }
    for (int i = 0; i < STATION_HOLIDAY_COUNT; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "h%d", i);
        char needle[64];
        snprintf(needle, sizeof(needle), "name=\"%s\" value=\"1\" checked", key);
        if (strstr(html, needle) != NULL) {
            encode_append(body, size, key, "1");
        }
    }
    // The selected city.
    const char *selected = strstr(html, " selected>");
    CHECK(selected != NULL);
    const char *option = selected;
    while (strncmp(option, "<option", 7) != 0) {
        --option;
    }
    char city[16] = "";
    const char *value_at = strstr(option, "value=\"") + strlen("value=\"");
    unescape_append(city, sizeof(city), value_at, strchr(value_at, '"'));
    encode_append(body, size, "city", city);
    // The text box.
    const char *box = strstr(html, "<textarea");
    CHECK(box != NULL);
    box = strchr(box, '>') + 1;
    value[0] = '\0';
    unescape_append(value, sizeof(value), box, strstr(box, "</textarea>"));
    encode_append(body, size, "birthdays", value);
}

static void expect_round_trip(const station_settings_t *s)
{
    char body[8192];
    post_page(render(s, NULL), body, sizeof(body));
    station_settings_t back;
    char error[96] = "";
    const bool ok = station_setup_form_apply(body, strlen(body), s, &back, error, sizeof(error));
    if (!ok) {
        fprintf(stderr, "form refused its own page: %s\n", error);
    }
    CHECK(ok);
    uint8_t a[STATION_SETTINGS_BLOB_MAX], b[STATION_SETTINGS_BLOB_MAX];
    const size_t la = station_settings_encode(s, a, sizeof(a));
    const size_t lb = station_settings_encode(&back, b, sizeof(b));
    CHECK_EQ_INT(la, lb);
    CHECK(la == lb && memcmp(a, b, la) == 0);
}

static void test_round_trip(void)
{
    station_settings_t s = sample();
    expect_round_trip(&s);
    s.airport[0] = '\0';
    expect_round_trip(&s);
    station_settings_default(&s);  // a listed city
    snprintf(s.ssid, sizeof(s.ssid), "x");
    expect_round_trip(&s);
    s.temp_offset_c10 = 100;
    expect_round_trip(&s);
    s.temp_offset_c10 = -100;
    expect_round_trip(&s);
    s.temp_offset_c10 = -3;
    expect_round_trip(&s);
}

static void test_no_password(void)
{
    const station_settings_t s = sample();
    render(&s, NULL);
    CHECK(strstr(page, "Tr0ub4dor") == NULL);
    char value[16];
    CHECK(attribute(page, "password", value, sizeof(value)));
    CHECK(value[0] == '\0');
    render(&s, "Password: 8 to 63 characters.");
    CHECK(strstr(page, "Tr0ub4dor") == NULL);
}

static void test_escapes(void)
{
    const station_settings_t s = sample();
    render(&s, "<script>alert(\"1\" & '2')</script>");
    CHECK(strstr(page, "<script>") == NULL);
    CHECK(strstr(page, "<b>") == NULL);
    CHECK(strstr(page, "<x>") == NULL);
    CHECK(strstr(page, "<1>") == NULL);
    CHECK(strstr(page, "&lt;script&gt;alert(&quot;1&quot; &amp; &#39;2&#39;)&lt;/script&gt;") != NULL);
    CHECK(strstr(page, "My &quot;net&quot; &lt;1&gt; &amp; &#39;co&#39;") != NULL);
}

static void test_error_shown(void)
{
    station_settings_t s = sample();
    render(&s, NULL);
    CHECK(strstr(page, "class=\"error\"") == NULL);
    render(&s, "Enter the network name.");
    CHECK(strstr(page, "class=\"error\"") != NULL);
    CHECK(strstr(page, "Enter the network name.") != NULL);
}

// A mistake: everything typed is on the page again, except the password.
static void test_error_page_keeps_typed(void)
{
    const char *const body =
        "ssid=New+%22net%22&password=S3cretTyped&city=3&place=P&start=8&end=20&offset=x&open=1&h2=1"
        "&birthdays=31%2F04+X%0A14%2F12+Mom%0A%3Cb%3E";
    station_setup_values_from_form(body, strlen(body), &values);
    memset(page, 0, sizeof(page));
    CHECK(station_setup_page_render(&values, "Birthdays, line 1", page, sizeof(page)) > 0);
    CHECK(strstr(page, "S3cretTyped") == NULL);
    CHECK(strstr(page, "type it again") != NULL);
    CHECK(strstr(page, "name=\"open\" value=\"1\" checked") != NULL);
    CHECK(strstr(page, "name=\"h2\" value=\"1\" checked") != NULL);
    CHECK(strstr(page, "name=\"h0\" value=\"1\" checked") == NULL);
    CHECK(strstr(page, "31/04 X\n14/12 Mom\n&lt;b&gt;") != NULL);
    CHECK(strstr(page, "value=\"x\"") != NULL);  // the bad offset, as typed
    CHECK(strstr(page, "New &quot;net&quot;") != NULL);
    station_settings_t s = sample();
    render(&s, NULL);
    CHECK(strstr(page, "type it again") == NULL);
}

static void test_page_is_self_contained(void)
{
    const station_settings_t s = sample();
    render(&s, NULL);
    CHECK(strstr(page, "<!doctype html>") == page);
    CHECK(strstr(page, "method=\"post\" action=\"/save\"") != NULL);
    CHECK(strstr(page, "http") == NULL);  // nothing is loaded from anywhere
    CHECK(strstr(page, "src=") == NULL);
    CHECK(strstr(page, "viewport") != NULL);
}

static void test_lists(void)
{
    const station_settings_t s = sample();
    render(&s, NULL);
    static char plain[STATION_PAGE_MAX];
    plain[0] = '\0';
    unescape_append(plain, sizeof(plain), page, page + strlen(page));
    for (int i = 0; i < STATION_HOLIDAY_COUNT; ++i) {
        CHECK(strstr(plain, station_holiday_full_name((station_holiday_t)i)) != NULL);
    }
    size_t count = 0;
    const station_city_t *cities = station_cities(&count);
    for (size_t i = 0; i < count; ++i) {
        CHECK(strstr(page, cities[i].name) != NULL);
    }
    CHECK(strstr(page, "Custom") != NULL);
    CHECK(strstr(page, "Airport code for current weather, e.g. VVTS (empty: off)") != NULL);
}

static void test_fits(void)
{
    station_settings_t s = sample();
    s.birthday_count = STATION_BIRTHDAYS_MAX;
    for (int i = 0; i < STATION_BIRTHDAYS_MAX; ++i) {
        s.birthdays[i] = (station_birthday_t){"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"", 12, 31, 2100};
    }
    for (size_t i = 0; i < 32; ++i) {
        s.ssid[i] = '"';
    }
    s.ssid[32] = '\0';
    memset(s.place, '"', 23);
    s.place[23] = '\0';
    CHECK(station_settings_check(&s) == NULL);
    station_setup_values_from_settings(&s, &values);
    const size_t len = station_setup_page_render(&values, "x", page, sizeof(page));
    CHECK(len > 0 && len < STATION_PAGE_MAX);
    char *small = malloc(len);
    CHECK(station_setup_page_render(&values, "x", small, len) == 0);
    free(small);
    CHECK(station_setup_page_render(&values, "x", page, 0) == 0);
    expect_round_trip(&s);
}

static void test_saved_page(void)
{
    char out[1024];
    const size_t len = station_setup_saved_render(out, sizeof(out));
    CHECK(len > 0 && strlen(out) == len);
    CHECK(strstr(out, "Saved. The station restarts.") != NULL);
    CHECK(station_setup_saved_render(out, 10) == 0);
}

int main(void)
{
    test_round_trip();
    test_no_password();
    test_escapes();
    test_error_shown();
    test_error_page_keeps_typed();
    test_page_is_self_contained();
    test_lists();
    test_fits();
    test_saved_page();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_setup_page: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_setup_page: all checks passed\n");
    return 0;
}
