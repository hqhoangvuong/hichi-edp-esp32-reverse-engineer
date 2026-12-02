// Host tests for the posted setup form.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_setup_form.h"

int check_failures;

#define CHECK_STR(actual, expected) CHECK(strcmp((actual), (expected)) == 0)

static const char BASE[] =
    "ssid=Home+2.4&password=correct+horse&city=2&place=&lat=&lon=&start=7&end=22&offset=-1.2"
    "&h0=1&h1=1&birthdays=14%2F12+Mom%0D%0A28%2F12%2F1990+An";

static station_settings_t current_settings(void)
{
    station_settings_t s;
    station_settings_default(&s);
    snprintf(s.ssid, sizeof(s.ssid), "Old net");
    snprintf(s.password, sizeof(s.password), "old password");
    return s;
}

static bool apply(const char *body, station_settings_t *out, char error[96])
{
    const station_settings_t current = current_settings();
    memset(out, 0xa5, sizeof(*out));
    error[0] = '\0';
    return station_setup_form_apply(body, strlen(body), &current, out, NULL, error, 96);
}

static void expect_error(const char *body, const char *expected, int line)
{
    station_settings_t out, untouched;
    char error[96];
    memset(&untouched, 0xa5, sizeof(untouched));
    if (apply(body, &out, error) || error[0] == '\0' ||
        (expected != NULL && strstr(error, expected) == NULL) ||
        memcmp(&out, &untouched, sizeof(out)) != 0) {
        fprintf(stderr, "line %d: accepted, no message, wrong message or out touched: \"%s\"\n", line,
                error);
        ++check_failures;
    }
}

static void test_full_form(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply(BASE, &s, error));
    CHECK_STR(s.ssid, "Home 2.4");
    CHECK_STR(s.password, "correct horse");
    CHECK_STR(s.place, "Da Nang");  // the city's name, because place is empty
    CHECK_STR(s.latitude, "16.0678");
    CHECK_STR(s.longitude, "108.2208");
    CHECK_EQ_INT(s.start_hour, 7);
    CHECK_EQ_INT(s.end_hour, 22);
    CHECK_EQ_INT(s.temp_offset_c10, -12);
    CHECK_EQ_INT(s.holiday_mask, 3);
    CHECK_EQ_INT(s.birthday_count, 2);
    CHECK_STR(s.birthdays[0].name, "Mom");
    CHECK_EQ_INT(s.birthdays[0].day, 14);
    CHECK_EQ_INT(s.birthdays[0].month, 12);
    CHECK_EQ_INT(s.birthdays[0].year, 0);
    CHECK_STR(s.birthdays[1].name, "An");
    CHECK_EQ_INT(s.birthdays[1].year, 1990);
}

static void test_decoding(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply("ssid=a%26b%3Dc&password=12345678&city=custom&place=%C4%90%C3%A0+N%E1%BA%B5ng"
                "&lat=16.1&lon=108.2&start=6&end=23&offset=0&birthdays=",
                &s, error));
    CHECK_STR(s.ssid, "a&b=c");
    CHECK_STR(s.place, "Đà Nẵng");
    CHECK_STR(s.latitude, "16.1");
    CHECK_EQ_INT(s.holiday_mask, 0);
    CHECK_EQ_INT(s.birthday_count, 0);
}

// A city chosen together with a typed place keeps the typed name.
static void test_city_with_place(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply("ssid=x&password=12345678&city=0&place=Home&lat=1&lon=2&start=6&end=23&offset=0"
                "&birthdays=",
                &s, error));
    CHECK_STR(s.place, "Home");
    CHECK_STR(s.latitude, "21.0245");
}

static void test_keeps_unchanged_fields(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply("ssid=Old+net&password=&city=0&start=6&end=23&offset=0&birthdays=", &s, error));
    CHECK_STR(s.password, "old password");
}

static void test_password_rules(void)
{
    const char *const tail = "&city=0&start=6&end=23&offset=0&birthdays=";
    char body[256];
    station_settings_t s;
    char error[96];
    snprintf(body, sizeof(body), "ssid=New&password=%s", tail);
    expect_error(body, "password", __LINE__);
    snprintf(body, sizeof(body), "ssid=New&password=&open=1%s", tail);
    CHECK(apply(body, &s, error));
    CHECK_STR(s.password, "");
    snprintf(body, sizeof(body), "ssid=Old+net&password=ignored1&open=1%s", tail);
    CHECK(apply(body, &s, error));
    CHECK_STR(s.password, "");
    snprintf(body, sizeof(body), "ssid=New&password=1234567%s", tail);
    expect_error(body, "Password", __LINE__);
    snprintf(body, sizeof(body), "ssid=New&password=%s%s",
             "1234567890123456789012345678901234567890123456789012345678901234", tail);
    expect_error(body, NULL, __LINE__);
    snprintf(body, sizeof(body), "ssid=New&password=%s%s",
             "123456789012345678901234567890123456789012345678901234567890123", tail);
    CHECK(apply(body, &s, error));
}

// Wi-Fi is required: the form is how the station is set up.
static void test_ssid_required(void)
{
    expect_error("ssid=&password=&city=0&start=6&end=23&offset=0&birthdays=", "network", __LINE__);
    expect_error("password=&city=0&start=6&end=23&offset=0&birthdays=", "network", __LINE__);
}

static void birthdays_body(char *body, size_t size, const char *encoded)
{
    snprintf(body, size, "ssid=x&password=12345678&city=0&start=6&end=23&offset=0&birthdays=%s",
             encoded);
}

static void test_birthdays(void)
{
    char body[4096];
    station_settings_t s;
    char error[96];
    birthdays_body(body, sizeof(body), "29%2F02+Leap%0D%0A%0D%0A1%2F1%2F2000+Two+Words%0A31%2F12+X");
    CHECK(apply(body, &s, error));
    CHECK_EQ_INT(s.birthday_count, 3);
    CHECK_EQ_INT(s.birthdays[0].month, 2);
    CHECK_EQ_INT(s.birthdays[0].day, 29);
    CHECK_STR(s.birthdays[1].name, "Two Words");
    CHECK_EQ_INT(s.birthdays[1].year, 2000);
    CHECK_STR(s.birthdays[2].name, "X");

    birthdays_body(body, sizeof(body), "14%2F12+Mom%0A31%2F04+X");
    expect_error(body, "line 2", __LINE__);
    birthdays_body(body, sizeof(body), "14%2F12");
    expect_error(body, "line 1", __LINE__);
    birthdays_body(body, sizeof(body), "14-12+Mom");
    expect_error(body, "line 1", __LINE__);
    birthdays_body(body, sizeof(body), "14%2F12%2F1899+Mom");
    expect_error(body, "line 1", __LINE__);
    birthdays_body(body, sizeof(body), "14%2F12+abcdefghijklmnop");  // 16 bytes
    expect_error(body, "line 1", __LINE__);
    birthdays_body(body, sizeof(body), "14%2F12+abcdefghijklmno");  // 15 bytes
    CHECK(apply(body, &s, error));

    char many[2048] = "";
    for (int i = 0; i < 30; ++i) {
        strcat(many, "1%2F1+A%0A");
    }
    birthdays_body(body, sizeof(body), many);
    CHECK(apply(body, &s, error));
    CHECK_EQ_INT(s.birthday_count, 30);
    strcat(many, "1%2F1+A%0A");
    birthdays_body(body, sizeof(body), many);
    expect_error(body, "30", __LINE__);
}

static void offset_is(const char *text, int expected_c10)
{
    char body[256];
    station_settings_t s;
    char error[96];
    snprintf(body, sizeof(body), "ssid=x&password=12345678&city=0&start=6&end=23&offset=%s&birthdays=",
             text);
    if (expected_c10 == 9999) {
        expect_error(body, "offset", __LINE__);
    } else {
        CHECK(apply(body, &s, error));
        CHECK_EQ_INT(s.temp_offset_c10, expected_c10);
    }
}

static void test_offset(void)
{
    offset_is("-1.2", -12);
    offset_is("0", 0);
    offset_is("", 0);
    offset_is("-0.5", -5);
    offset_is("%2B2", 20);
    offset_is("10", 100);
    offset_is("10.1", 9999);
    offset_is("1%2C5", 9999);
    offset_is("1.23", 9999);
    offset_is("11", 9999);
    offset_is(".5", 9999);
    offset_is("1.", 9999);
    offset_is("--1", 9999);
    offset_is("1x", 9999);
}

static void test_hours(void)
{
    const char *const head = "ssid=x&password=12345678&city=0&offset=0&birthdays=&";
    char body[256];
    snprintf(body, sizeof(body), "%sstart=9&end=9", head);
    expect_error(body, "Hours", __LINE__);
    snprintf(body, sizeof(body), "%sstart=6&end=24", head);
    expect_error(body, "Hours", __LINE__);
    snprintf(body, sizeof(body), "%sstart=x&end=22", head);
    expect_error(body, "Hours", __LINE__);
    snprintf(body, sizeof(body), "%sstart=-1&end=22", head);
    expect_error(body, "Hours", __LINE__);
    snprintf(body, sizeof(body), "%sstart=&end=22", head);
    expect_error(body, "Hours", __LINE__);
    snprintf(body, sizeof(body), "%sstart=300&end=22", head);
    expect_error(body, "Hours", __LINE__);
}

static void test_city(void)
{
    const char *const head = "ssid=x&password=12345678&start=6&end=23&offset=0&birthdays=&place=P&";
    char body[256];
    snprintf(body, sizeof(body), "%scity=18&lat=1&lon=2", head);
    expect_error(body, "City", __LINE__);
    snprintf(body, sizeof(body), "%scity=-1", head);
    expect_error(body, "City", __LINE__);
    snprintf(body, sizeof(body), "%scity=x", head);
    expect_error(body, "City", __LINE__);
    snprintf(body, sizeof(body), "%slat=1&lon=2", head);  // no city key
    expect_error(body, "City", __LINE__);
    snprintf(body, sizeof(body), "%scity=custom&lat=100&lon=2", head);
    expect_error(body, "Latitude", __LINE__);
    snprintf(body, sizeof(body), "ssid=x&password=12345678&start=6&end=23&offset=0&birthdays=&city=custom"
                                 "&place=&lat=1&lon=2");
    expect_error(body, "Place", __LINE__);
}

static void test_rejects(void)
{
    const char *const tail = "&password=12345678&city=0&start=6&end=23&offset=0&birthdays=";
    char body[1024];
    const char *const bad_ssid[] = {"%zz", "%0", "%", "a%", "%00", "a%00b", "a%01b", "%C3", "%FF%FE"};
    for (size_t i = 0; i < sizeof(bad_ssid) / sizeof(bad_ssid[0]); ++i) {
        snprintf(body, sizeof(body), "ssid=%s%s", bad_ssid[i], tail);
        expect_error(body, NULL, __LINE__);
    }
    char long_ssid[301];
    memset(long_ssid, 'a', 300);
    long_ssid[300] = '\0';
    snprintf(body, sizeof(body), "ssid=%s%s", long_ssid, tail);
    expect_error(body, NULL, __LINE__);
    expect_error("", NULL, __LINE__);
    expect_error("&&&&", NULL, __LINE__);
    expect_error("=x&ssid", NULL, __LINE__);
}

// After a mistake the page can show what was typed, so it is not typed again.
static void test_draft_keeps_entries(void)
{
    const station_settings_t current = current_settings();
    station_settings_t out, draft;
    char error[96] = "";
    const char *const body =
        "ssid=New+net&password=newpassword&city=3&place=Home&start=8&end=20&offset=1.5&h2=1"
        "&birthdays=14%2F12+Mom%0A31%2F04+X%0A1%2F1+Later";
    CHECK(!station_setup_form_apply(body, strlen(body), &current, &out, &draft, error, sizeof(error)));
    CHECK(strstr(error, "line 2") != NULL);
    CHECK_STR(draft.ssid, "New net");
    CHECK_STR(draft.place, "Home");
    CHECK_STR(draft.latitude, "20.8648");
    CHECK_EQ_INT(draft.start_hour, 8);
    CHECK_EQ_INT(draft.end_hour, 20);
    CHECK_EQ_INT(draft.temp_offset_c10, 15);
    CHECK_EQ_INT(draft.holiday_mask, 1u << 2);
    CHECK_EQ_INT(draft.birthday_count, 1);
    CHECK_STR(draft.birthdays[0].name, "Mom");

    // The first mistake is the one reported, later ones do not hide it.
    const char *const two = "ssid=New&password=&city=99&start=x&end=8&offset=x&birthdays=bad";
    CHECK(!station_setup_form_apply(two, strlen(two), &current, &out, &draft, error, sizeof(error)));
    CHECK(strstr(error, "password") != NULL);
    CHECK_STR(draft.ssid, "New");
    CHECK_EQ_INT(draft.start_hour, 6);  // a mistake leaves the field as it was
}

static void test_repeated_key(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply("ssid=First&ssid=Second&password=12345678&city=0&start=6&end=23&offset=0&birthdays=",
                &s, error));
    CHECK_STR(s.ssid, "First");
}

static void test_unknown_keys_ignored(void)
{
    station_settings_t s;
    char error[96];
    CHECK(apply("ssid=x&evil=%3Cscript%3E&password=12345678&city=0&start=6&end=23&offset=0&birthdays="
                "&h15=1&h99=1&h=1&hx=1&h0=0&h2=1",
                &s, error));
    CHECK_EQ_INT(s.holiday_mask, 1u << 2);
}

int main(void)
{
    test_full_form();
    test_decoding();
    test_city_with_place();
    test_keeps_unchanged_fields();
    test_password_rules();
    test_ssid_required();
    test_birthdays();
    test_offset();
    test_hours();
    test_city();
    test_rejects();
    test_draft_keeps_entries();
    test_repeated_key();
    test_unknown_keys_ignored();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_setup_form: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_setup_form: all checks passed\n");
    return 0;
}
