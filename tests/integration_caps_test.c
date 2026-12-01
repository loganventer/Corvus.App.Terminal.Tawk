/* The three caps are taken together: all or nothing, and the refusing window is named. */
#include "engines/integration_caps.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

#define MIN 60000LL
#define HOUR (60 * MIN)

int main(void) {
    const IntegrationLimits lim = { 10, 120, 800 };
    int64_t t = 1700000000000LL;
    int retry = 0;
    IntegrationCapScope scope = INTEGRATION_CAP_NONE;
    IntegrationCaps c;

    /* minute: the eleventh in the same minute */
    integration_caps_init(&c);
    int ok = 0;
    for (int i = 0; i < 10; i++) ok += integration_caps_take(&c, &lim, t + i * 100, &scope, &retry);
    CHECK(ok == 10 && scope == INTEGRATION_CAP_NONE, "ten in a minute are taken");
    CHECK(integration_caps_take(&c, &lim, t + 2000, &scope, &retry) == 0 && scope == INTEGRATION_CAP_MINUTE && retry > 0, "the eleventh is refused by the minute window");
    CHECK(strcmp(integration_cap_scope_name(scope), "minute") == 0, "which is named minute");

    /* a refused take consumes nothing from the other windows */
    CHECK(window_counter_count(&c.day, t + 2000) == 10 && c.hour.count == 10, "the day and hour windows still hold ten");
    CHECK(integration_caps_take(&c, &lim, t + 2 * MIN, &scope, &retry) == 1, "a minute later it succeeds");
    CHECK(window_counter_count(&c.day, t + 2 * MIN) == 11 && c.hour.count == 11, "and counts once in each window");

    /* hour: 10 a minute for twelve minutes passes 120 */
    integration_caps_init(&c);
    int taken = 0;
    int refused_hour = 0;
    for (int m = 0; m < 14; m++) {
        for (int i = 0; i < 10; i++) {
            if (integration_caps_take(&c, &lim, t + m * MIN + i * 200, &scope, &retry)) taken++;
            else if (scope == INTEGRATION_CAP_HOUR) refused_hour++;
        }
    }
    CHECK(taken == 120 && refused_hour > 0, "the hour window stops at 120 and is named when it refuses");
    CHECK(window_counter_count(&c.day, t + 14 * MIN) == 120, "the refused ones took nothing from the day window");

    /* day: 800 over many hours, spaced so only the day window can refuse */
    integration_caps_init(&c);
    int day_taken = 0;
    IntegrationCapScope last = INTEGRATION_CAP_NONE;
    for (int i = 0; i < 900; i++) {
        int64_t at = t + (int64_t)i * 90000;       /* one every 90 seconds: 40 an hour, 0.67 a minute */
        if (integration_caps_take(&c, &lim, at, &scope, &retry)) day_taken++;
        else last = scope;
    }
    CHECK(day_taken == 800 && last == INTEGRATION_CAP_DAY, "the day window stops at 800 and is named");
    CHECK(retry > 0, "with a retry_after");

    /* seeding from earlier sends */
    integration_caps_init(&c);
    for (int i = 0; i < 9; i++) integration_caps_seed(&c, &lim, t - 30 * 1000 + i * 1000, t);
    CHECK(integration_caps_take(&c, &lim, t, &scope, &retry) == 1, "after nine seeded in the last minute one more fits");
    CHECK(integration_caps_take(&c, &lim, t + 100, &scope, &retry) == 0 && scope == INTEGRATION_CAP_MINUTE, "and then the minute is full");
    integration_caps_init(&c);
    for (int i = 0; i < 120; i++) integration_caps_seed(&c, &lim, t - 50 * MIN + i * 1000, t);
    CHECK(integration_caps_take(&c, &lim, t, &scope, &retry) == 0 && scope == INTEGRATION_CAP_HOUR, "120 seeded within the hour fill it");
    CHECK(integration_caps_take(&c, &lim, t + 61 * MIN, &scope, &retry) == 1, "and an hour later there is room again");

    /* limits outside what the counters hold are refused, not trusted */
    IntegrationLimits bad = { 10, 999, 800 };
    integration_caps_init(&c);
    CHECK(integration_caps_take(&c, &bad, t, &scope, &retry) == 0 && scope == INTEGRATION_CAP_INVALID, "an hour limit above 240 is refused");
    CHECK(integration_caps_take(&c, NULL, t, &scope, &retry) == 0 && scope == INTEGRATION_CAP_INVALID, "no limits are refused");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration caps: all passed\n");
    return 0;
}
