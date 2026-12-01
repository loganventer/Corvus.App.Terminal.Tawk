#include "engines/integration_caps.h"

#include <string.h>

#define MINUTE_MS 60000
#define HOUR_MS   (60 * MINUTE_MS)
#define DAY_SECONDS 86400

static int limits_valid(const IntegrationLimits *l) {
    return l && l->per_minute >= 1 && l->per_minute <= 60 && l->per_hour >= 1 && l->per_hour <= HOURLY_QUOTA_MAX &&
           l->per_day >= 1 && l->per_day <= 5000;
}

void integration_caps_init(IntegrationCaps *caps) {
    rate_limiter_init(&caps->minute);
    hourly_quota_init(&caps->hour);
    window_counter_init(&caps->day, DAY_SECONDS);
}

int integration_caps_take(IntegrationCaps *caps, const IntegrationLimits *limits, int64_t now_ms,
                          IntegrationCapScope *scope, int *retry_after_s) {
    if (scope) *scope = INTEGRATION_CAP_NONE;
    if (retry_after_s) *retry_after_s = 0;
    if (!limits_valid(limits)) {
        if (scope) *scope = INTEGRATION_CAP_INVALID;
        if (retry_after_s) *retry_after_s = 60;
        return 0;
    }
    /* Try each window on a copy, so a refusal by a later one consumes nothing from the earlier ones. */
    RateLimiter   minute = caps->minute;
    HourlyQuota   hour = caps->hour;
    WindowCounter day = caps->day;
    int wait_minute = 0, wait_hour = 0, wait_day = 0;
    int ok_minute = rate_limiter_take(&minute, limits->per_minute, now_ms, &wait_minute);
    int ok_hour = hourly_quota_take(&hour, limits->per_hour, now_ms, &wait_hour);
    int ok_day = window_counter_take(&day, limits->per_day, now_ms, &wait_day);
    if (ok_minute && ok_hour && ok_day) {
        caps->minute = minute;
        caps->hour = hour;
        caps->day = day;
        return 1;
    }
    /* Report the widest window that refused: it is the one that decides when sending can resume. */
    IntegrationCapScope refused = !ok_day ? INTEGRATION_CAP_DAY : !ok_hour ? INTEGRATION_CAP_HOUR : INTEGRATION_CAP_MINUTE;
    int wait = 0;
    if (!ok_minute && wait_minute > wait) wait = wait_minute;
    if (!ok_hour && wait_hour > wait) wait = wait_hour;
    if (!ok_day && wait_day > wait) wait = wait_day;
    if (scope) *scope = refused;
    if (retry_after_s) *retry_after_s = wait;
    return 0;
}

void integration_caps_seed(IntegrationCaps *caps, const IntegrationLimits *limits, int64_t at_ms, int64_t now_ms) {
    if (at_ms > now_ms) at_ms = now_ms;
    window_counter_seed(&caps->day, at_ms, now_ms);
    if (now_ms - at_ms < HOUR_MS && caps->hour.count < HOURLY_QUOTA_MAX) caps->hour.taken_ms[caps->hour.count++] = at_ms;
    if (now_ms - at_ms < MINUTE_MS && limits_valid(limits)) {
        int ignore = 0;
        rate_limiter_take(&caps->minute, limits->per_minute, now_ms, &ignore);
    }
}

const char *integration_cap_scope_name(IntegrationCapScope scope) {
    switch (scope) {
    case INTEGRATION_CAP_MINUTE: return "minute";
    case INTEGRATION_CAP_HOUR: return "hour";
    case INTEGRATION_CAP_DAY: return "day";
    case INTEGRATION_CAP_INVALID: return "invalid";
    case INTEGRATION_CAP_NONE: break;
    }
    return "none";
}
