#include "engines/integration_policy.h"
#include "engines/integration_op_allowlist.h"

#include <string.h>

static IntegrationDecision decision(IntegrationVerdict verdict, const char *reason) {
    IntegrationDecision d = { verdict, reason };
    return d;
}

IntegrationDecision integration_policy_decide(const Settings *settings, const char *op, int account_matches,
                                              IntegrationContentVerdict content, IntegrationContactVerdict first_contact,
                                              int is_file) {
    if (!settings || !settings->integration_enabled) return decision(INTEGRATION_VERDICT_REFUSE, "the integration is switched off");
    if (!settings->integration_account[0]) return decision(INTEGRATION_VERDICT_REFUSE, "no account is set for the integration");
    if (!account_matches) return decision(INTEGRATION_VERDICT_REFUSE, "not the integration's account");
    if (!op || (!integration_op_allowed(op) && strcmp(op, "send_file") != 0)) return decision(INTEGRATION_VERDICT_REFUSE, "the integration may not do that");
    if (is_file || strcmp(op, "send_file") == 0) return decision(INTEGRATION_VERDICT_ASK, "a file always asks");
    if (content != INTEGRATION_CONTENT_UNATTENDED) return decision(INTEGRATION_VERDICT_ASK, "only plain text and links go out unattended");
    if (first_contact != INTEGRATION_CONTACT_UNATTENDED) return decision(INTEGRATION_VERDICT_ASK, "the first message to a number that has not written asks");
    return decision(INTEGRATION_VERDICT_UNATTENDED, "plain text to a number that has written");
}
