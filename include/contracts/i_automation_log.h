#ifndef APP_CONTRACTS_I_AUTOMATION_LOG_H
#define APP_CONTRACTS_I_AUTOMATION_LOG_H

#include "core/automation_entry.h"

/* The record of what control socket clients did, newest kept. */
typedef struct IAutomationLog {
    void *ctx;
    int  (*append)(struct IAutomationLog *self, const AutomationEntry *entry);
    /* Newest first, up to `limit`; the caller frees `*out`. */
    int  (*recent)(struct IAutomationLog *self, int limit, AutomationEntry **out, int *count);
    /* The times (epoch seconds, oldest first, at most `max`) of the entries of this origin and client for `op` that ended
     * with `outcome`, from `since` on. Returns how many were written to `times`, or -1. */
    int  (*times_since)(struct IAutomationLog *self, ControlOrigin origin, const char *client, const char *op,
                        AutomationOutcome outcome, int64_t since, int64_t *times, int max);
    void (*destroy)(struct IAutomationLog *self);
} IAutomationLog;

#endif
