/* Several identity notices for one change are one event. */
#include "engines/identity_event_debouncer.h"

#include <stdio.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    IdentityEventDebouncer d;
    identity_event_debouncer_init(&d);
    int64_t t = 1700000000000LL;
    const char *a = "27820000001@s.whatsapp.net", *b = "27820000002@s.whatsapp.net";

    CHECK(identity_event_debouncer_accept(&d, a, 1, t) == 1, "the first notice passes");
    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 1000) == 0 && identity_event_debouncer_accept(&d, a, 1, t + 30000) == 0,
          "two more within a minute are dropped: three notices make one event");
    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 59999) == 0, "one millisecond short of a minute is still dropped");
    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 60000) == 1, "at a minute the next one passes (the boundary)");
    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 61000) == 0, "and starts a new minute");
    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 200000) == 1, "a later one gives another event");

    CHECK(identity_event_debouncer_accept(&d, b, 1, t + 1000) == 1, "another contact is its own event");
    CHECK(identity_event_debouncer_accept(&d, a, 2, t + 200500) == 1, "another kind for the same contact is its own event");

    CHECK(identity_event_debouncer_accept(&d, a, 1, t + 100000) == 1, "a clock that went backwards lets the event through");

    identity_event_debouncer_init(&d);
    char jid[64];
    for (int i = 0; i < 100; i++) {
        snprintf(jid, sizeof(jid), "2782000%04d@s.whatsapp.net", i);
        identity_event_debouncer_accept(&d, jid, 1, t + i);
    }
    CHECK(d.count == IDENTITY_DEBOUNCE_SLOTS, "the table stays within its slots");
    CHECK(identity_event_debouncer_accept(&d, "27820000000@s.whatsapp.net", 1, t + 200) == 1, "a contact pushed out of the table is told about again");
    CHECK(identity_event_debouncer_accept(&d, NULL, 1, t) == 1, "a missing jid does not crash");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("identity debouncer: all passed\n");
    return 0;
}
