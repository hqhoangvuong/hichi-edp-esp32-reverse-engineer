// Host tests for the button decision.

#include <stdio.h>

#include "check.h"
#include "station_button.h"

int check_failures;

static void test_decide(void)
{
    const uint32_t times[] = {0, 1, 2999, 3000, 60000};
    for (int i = 0; i < 5; ++i) {
        CHECK_EQ_INT(station_button_decide(false, times[i]), STATION_BUTTON_NONE);
    }
    CHECK_EQ_INT(station_button_decide(true, 0), STATION_BUTTON_SHORT);
    CHECK_EQ_INT(station_button_decide(true, 2999), STATION_BUTTON_SHORT);
    CHECK_EQ_INT(station_button_decide(true, 3000), STATION_BUTTON_LONG);
    CHECK_EQ_INT(station_button_decide(true, 60000), STATION_BUTTON_LONG);
    CHECK_EQ_INT(STATION_LONG_PRESS_MS, 3000);
}

int main(void)
{
    test_decide();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_button: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_button: all checks passed\n");
    return 0;
}
