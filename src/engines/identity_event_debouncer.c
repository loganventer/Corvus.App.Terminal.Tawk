#include "engines/identity_event_debouncer.h"
#include "utilities/str_util.h"

#include <string.h>

void identity_event_debouncer_init(IdentityEventDebouncer *d) { memset(d, 0, sizeof(*d)); }

int identity_event_debouncer_accept(IdentityEventDebouncer *d, const char *jid, int kind, int64_t now_ms) {
    if (!jid) jid = "";
    int found = -1;
    for (int i = 0; i < d->count; i++) {
        if (d->slots[i].kind == kind && strcmp(d->slots[i].jid, jid) == 0) { found = i; break; }
    }
    if (found >= 0) {
        int64_t since = now_ms - d->slots[found].last_ms;
        if (since >= 0 && since < IDENTITY_DEBOUNCE_MS) return 0;
        d->slots[found].last_ms = now_ms;
        return 1;
    }
    int slot = d->count;
    if (d->count == IDENTITY_DEBOUNCE_SLOTS) {          /* full: replace the one passed on longest ago */
        slot = 0;
        for (int i = 1; i < d->count; i++) if (d->slots[i].last_ms < d->slots[slot].last_ms) slot = i;
    } else {
        d->count++;
    }
    str_copy(d->slots[slot].jid, sizeof(d->slots[slot].jid), jid);
    d->slots[slot].kind = kind;
    d->slots[slot].last_ms = now_ms;
    return 1;
}
