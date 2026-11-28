#include "engines/integration_first_contact_rule.h"

IntegrationContactVerdict integration_first_contact_check(const IntegrationContactFacts *facts) {
    if (!facts) return INTEGRATION_CONTACT_MUST_ASK;
    if (!facts->chat_exists || facts->resolved_as_new_chat) return INTEGRATION_CONTACT_MUST_ASK;
    if (facts->received_count < 1) return INTEGRATION_CONTACT_MUST_ASK;
    return INTEGRATION_CONTACT_UNATTENDED;
}
