#ifndef APP_ENGINES_INTEGRATION_CAPS_H
#define APP_ENGINES_INTEGRATION_CAPS_H

#include <stdint.h>

#include "engines/hourly_quota.h"
#include "engines/rate_limiter.h"
#include "engines/window_counter.h"

typedef struct IntegrationLimits {
    int per_minute;
    int per_hour;
    int per_day;
} IntegrationLimits;

typedef enum IntegrationCapScope {
    INTEGRATION_CAP_NONE = 0,   /* nothing refused */
    INTEGRATION_CAP_MINUTE,
    INTEGRATION_CAP_HOUR,
    INTEGRATION_CAP_DAY,
    INTEGRATION_CAP_INVALID     /* a limit outside what the counters can hold: refused */
} IntegrationCapScope;

/* The three windows the integration's unattended sends are counted in. */
typedef struct IntegrationCaps {
    RateLimiter   minute;
    HourlyQuota   hour;
    WindowCounter day;
} IntegrationCaps;

void integration_caps_init(IntegrationCaps *caps);
/* Takes one from all three windows or from none. On refusal returns 0, names
 * the window in *scope and the seconds to wait in *retry_after_s (the longest
 * of the windows that would refuse); either may be NULL. */
int  integration_caps_take(IntegrationCaps *caps, const IntegrationLimits *limits, int64_t now_ms,
                           IntegrationCapScope *scope, int *retry_after_s);
/* Counts a send made earlier, found in the automation log. Call oldest first, before the first take. */
void integration_caps_seed(IntegrationCaps *caps, const IntegrationLimits *limits, int64_t at_ms, int64_t now_ms);
const char *integration_cap_scope_name(IntegrationCapScope scope);

#endif
