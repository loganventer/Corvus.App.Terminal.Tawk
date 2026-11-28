#ifndef APP_ENGINES_WINDOW_COUNTER_H
#define APP_ENGINES_WINDOW_COUNTER_H

#include <stdint.h>

#define WINDOW_COUNTER_MAX_SECONDS 86400
#define WINDOW_COUNTER_MAX_BUCKETS (WINDOW_COUNTER_MAX_SECONDS / 60 + 1)

/* Counts events in a sliding window of up to a day, in one-minute buckets, so
 * a day needs 1441 counters and no list of events. An event is counted until
 * its minute has left the window, so it counts for between the window and the
 * window plus one minute: the count is never lower than the truth. */
typedef struct WindowCounter {
    int     counts[WINDOW_COUNTER_MAX_BUCKETS];
    int     buckets;        /* ring size: the window in minutes, plus one */
    int64_t newest;         /* the newest minute seen, as minutes since the epoch; 0 before the first event */
    int     started;
} WindowCounter;

/* `window_seconds` is clamped to 60..WINDOW_COUNTER_MAX_SECONDS. */
void window_counter_init(WindowCounter *w, int window_seconds);
/* Takes one when fewer than `limit` are counted in the window and returns 1;
 * else returns 0 and sets *retry_after_s to the seconds until the oldest
 * counted minute lapses (when given). A clock that goes backwards is treated
 * as standing still: nothing already counted is forgotten. */
int  window_counter_take(WindowCounter *w, int limit, int64_t now_ms, int *retry_after_s);
/* Events counted in the window at `now_ms`. */
int  window_counter_count(WindowCounter *w, int64_t now_ms);
/* Records an earlier event, from a log, without a limit; one older than the window is ignored. */
void window_counter_seed(WindowCounter *w, int64_t at_ms, int64_t now_ms);
/* Gives back one taken at `now_ms` (used when a later window refuses the same take). */
void window_counter_give_back(WindowCounter *w, int64_t now_ms);

#endif
