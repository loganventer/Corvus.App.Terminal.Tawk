/* Only a number that has written to the account is answered unattended. */
#include "engines/integration_first_contact_rule.h"

#include <stdio.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

static IntegrationContactVerdict verdict(int exists, int received, int fresh) {
    IntegrationContactFacts f = { exists, received, fresh };
    return integration_first_contact_check(&f);
}

int main(void) {
    CHECK(verdict(1, 1, 0) == INTEGRATION_CONTACT_UNATTENDED, "a chat with one received message is unattended");
    CHECK(verdict(1, 40, 0) == INTEGRATION_CONTACT_UNATTENDED, "and with many");
    CHECK(verdict(0, 0, 1) == INTEGRATION_CONTACT_MUST_ASK, "a never-written number with no chat must ask");
    CHECK(verdict(1, 0, 0) == INTEGRATION_CONTACT_MUST_ASK, "a chat where nothing was ever received (only our own messages) must ask");
    CHECK(verdict(0, 5, 0) == INTEGRATION_CONTACT_MUST_ASK, "no chat must ask, whatever the count says");
    CHECK(verdict(1, 3, 1) == INTEGRATION_CONTACT_MUST_ASK, "a chat the resolver made up must ask");
    CHECK(verdict(1, -1, 0) == INTEGRATION_CONTACT_MUST_ASK, "an unknown count must ask");
    CHECK(integration_first_contact_check(NULL) == INTEGRATION_CONTACT_MUST_ASK, "no facts must ask");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration first contact: all passed\n");
    return 0;
}
