#include "engines/window_counter.h"

#include <string.h>

#define MINUTE_MS 60000

static int64_t minute_of(int64_t ms) { return ms < 0 ? 0 : ms / MINUTE_MS; }
static int slot_of(const WindowCounter *w, int64_t minute) { return (int)(minute % w->buckets); }

void window_counter_init(WindowCounter *w, int window_seconds) {
    memset(w, 0, sizeof(*w));
    if (window_seconds < 60) window_seconds = 60;
    if (window_seconds > WINDOW_COUNTER_MAX_SECONDS) window_seconds = WINDOW_COUNTER_MAX_SECONDS;
    w->buckets = (window_seconds + 59) / 60 + 1;
}

/* Moves the ring forward to `minute`, forgetting the minutes that fall out of it. */
static void advance(WindowCounter *w, int64_t minute) {
    if (!w->started) { w->started = 1; w->newest = minute; return; }
    if (minute <= w->newest) return;
    int64_t gap = minute - w->newest;
    if (gap >= w->buckets) memset(w->counts, 0, sizeof(w->counts[0]) * (size_t)w->buckets);
    else for (int64_t m = w->newest + 1; m <= minute; m++) w->counts[slot_of(w, m)] = 0;
    w->newest = minute;
}

int window_counter_count(WindowCounter *w, int64_t now_ms) {
    advance(w, minute_of(now_ms));
    int total = 0;
    for (int i = 0; i < w->buckets; i++) total += w->counts[i];
    return total;
}

int window_counter_take(WindowCounter *w, int limit, int64_t now_ms, int *retry_after_s) {
    int total = window_counter_count(w, now_ms);
    if (limit < 1 || total >= limit) {
        if (retry_after_s) {
            int64_t oldest = -1;
            for (int64_t m = w->newest - w->buckets + 1; m <= w->newest; m++) {
                if (m >= 0 && w->counts[slot_of(w, m)] > 0) { oldest = m; break; }
            }
            int64_t wait_ms = oldest < 0 ? (int64_t)(w->buckets - 1) * MINUTE_MS : (oldest + w->buckets) * MINUTE_MS - now_ms;
            if (wait_ms < 1000) wait_ms = 1000;
            *retry_after_s = (int)((wait_ms + 999) / 1000);
        }
        return 0;
    }
    w->counts[slot_of(w, w->newest)]++;
    return 1;
}

void window_counter_seed(WindowCounter *w, int64_t at_ms, int64_t now_ms) {
    advance(w, minute_of(now_ms));
    int64_t m = minute_of(at_ms);
    if (m > w->newest) m = w->newest;                 /* an event from the future counts as now */
    if (m <= w->newest - w->buckets) return;          /* older than the window */
    w->counts[slot_of(w, m)]++;
}

void window_counter_give_back(WindowCounter *w, int64_t now_ms) {
    advance(w, minute_of(now_ms));
    int *c = &w->counts[slot_of(w, w->newest)];
    if (*c > 0) (*c)--;
}
