/* The sliding window counter, with a clock the test moves. */
#include "engines/window_counter.h"

#include <stdio.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

#define MIN 60000LL
#define HOUR (60 * MIN)
#define DAY (24 * HOUR)

int main(void) {
    int retry = 0;
    int64_t t0 = 1700000000000LL;
    WindowCounter w;

    /* fill and refuse: a day of 800 */
    window_counter_init(&w, 86400);
    int ok = 0;
    for (int i = 0; i < 800; i++) ok += window_counter_take(&w, 800, t0 + (int64_t)i * 1000, &retry);
    CHECK(ok == 800, "the first 800 takes in a day succeed");
    CHECK(window_counter_take(&w, 800, t0 + 800 * 1000, &retry) == 0 && retry > 0, "the 801st is refused with a retry_after");
    CHECK(retry <= 86400 + 60, "and the retry_after is within a day and a minute");
    CHECK(window_counter_count(&w, t0 + 800 * 1000) == 800, "a refusal takes nothing");

    /* full lapse: after a day and a minute everything has gone */
    CHECK(window_counter_take(&w, 800, t0 + DAY + 2 * MIN + 800 * 1000, &retry) == 1, "a take after the oldest bucket lapses succeeds");
    CHECK(window_counter_count(&w, t0 + DAY + 2 * MIN + 800 * 1000) == 1, "and the lapsed ones are gone");

    /* partial lapse: events spread over two minutes, the first minute lapses first */
    window_counter_init(&w, 3600);
    int64_t base = (t0 / MIN) * MIN;
    for (int i = 0; i < 3; i++) window_counter_take(&w, 5, base + i * 1000, &retry);
    for (int i = 0; i < 2; i++) window_counter_take(&w, 5, base + MIN + i * 1000, &retry);
    CHECK(window_counter_take(&w, 5, base + MIN + 5000, &retry) == 0 && retry > 3000 && retry <= 3700, "five in the hour: the sixth is refused with about an hour to wait");
    int64_t later = base + HOUR + MIN + 1000;   /* the first minute has left the window; the second has not */
    CHECK(window_counter_count(&w, later) == 2, "after the first minute lapses only two are left (partial lapse)");
    CHECK(window_counter_take(&w, 5, later, &retry) == 1, "so a take succeeds");

    /* full lapse of a short window */
    window_counter_init(&w, 60);
    window_counter_take(&w, 1, base, &retry);
    CHECK(window_counter_take(&w, 1, base + 10000, &retry) == 0 && retry >= 1 && retry <= 120, "one a minute: a second take at once is refused");
    CHECK(window_counter_take(&w, 1, base + 3 * MIN, &retry) == 1, "and succeeds once the minute has lapsed");

    /* the clock going backwards forgets nothing */
    window_counter_init(&w, 3600);
    for (int i = 0; i < 5; i++) window_counter_take(&w, 5, base + 10 * MIN, &retry);
    CHECK(window_counter_take(&w, 5, base + 10 * MIN, &retry) == 0, "full at minute ten");
    CHECK(window_counter_take(&w, 5, base, &retry) == 0, "a clock set back an hour does not free anything");
    CHECK(window_counter_take(&w, 5, 0, &retry) == 0, "nor a clock at zero");
    CHECK(window_counter_count(&w, base + 11 * MIN) == 5, "and the five are still counted afterwards");

    /* seeding from earlier events, and give back */
    window_counter_init(&w, 3600);
    window_counter_seed(&w, base - 30 * MIN, base);
    window_counter_seed(&w, base - 2 * HOUR, base);
    window_counter_seed(&w, base + 5 * MIN, base);
    CHECK(window_counter_count(&w, base) == 2, "seeding counts events inside the window, ignores older ones, counts a future one as now");
    window_counter_take(&w, 5, base, &retry);
    window_counter_give_back(&w, base);
    CHECK(window_counter_count(&w, base) == 2, "a take given back leaves the count as it was");

    /* bad limits */
    window_counter_init(&w, 0);
    CHECK(window_counter_take(&w, 0, base, &retry) == 0 && window_counter_take(&w, -3, base, &retry) == 0, "a limit below one refuses");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("window counter: all passed\n");
    return 0;
}
