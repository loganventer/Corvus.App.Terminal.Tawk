#ifndef APP_ENGINES_IDENTITY_EVENT_DEBOUNCER_H
#define APP_ENGINES_IDENTITY_EVENT_DEBOUNCER_H

#include <stdint.h>

#define IDENTITY_DEBOUNCE_MS     60000
#define IDENTITY_DEBOUNCE_SLOTS  64

/* WhatsApp can send several identity notices for one change. This lets the
 * first of each (contact, kind) through and drops the ones that follow within
 * a minute of it. The error is always towards telling: a clock that runs
 * backwards, or more contacts than there are slots, lets an event through. */
typedef struct IdentityEventDebouncer {
    struct {
        char    jid[128];
        int     kind;
        int64_t last_ms;
    } slots[IDENTITY_DEBOUNCE_SLOTS];
    int count;
} IdentityEventDebouncer;

void identity_event_debouncer_init(IdentityEventDebouncer *d);
/* Returns 1 when this event should be passed on, 0 when it repeats one passed on less than a minute ago. */
int  identity_event_debouncer_accept(IdentityEventDebouncer *d, const char *jid, int kind, int64_t now_ms);

#endif
