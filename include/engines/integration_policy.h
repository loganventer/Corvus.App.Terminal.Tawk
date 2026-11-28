#ifndef APP_ENGINES_INTEGRATION_POLICY_H
#define APP_ENGINES_INTEGRATION_POLICY_H

#include "core/settings.h"
#include "engines/integration_content_rule.h"
#include "engines/integration_first_contact_rule.h"

typedef enum IntegrationVerdict {
    INTEGRATION_VERDICT_REFUSE = 0,   /* not allowed at all: answered with an error */
    INTEGRATION_VERDICT_ASK,          /* waits for the owner in the Agentic tab */
    INTEGRATION_VERDICT_UNATTENDED    /* goes out without asking, within the caps */
} IntegrationVerdict;

typedef struct IntegrationDecision {
    IntegrationVerdict verdict;
    const char        *reason;        /* a short static phrase saying why, never NULL */
} IntegrationDecision;

/* What the integration may do with one request (ADR 0001). The rules run in
 * this order and the first that applies wins:
 *   the integration is switched off, or has no account set ... refuse
 *   the request is for another account ....................... refuse
 *   the operation is not on the allowlist ..................... refuse
 *   a file ..................................................... ask
 *   the content rule says ask .................................. ask
 *   the first-contact rule says ask ............................ ask
 *   otherwise .................................................. unattended
 * A file always asks, even though the allowlist keeps send_file out of an
 * integration session; the rule is stated here too, so it holds whichever way
 * the layers around it change. */
IntegrationDecision integration_policy_decide(const Settings *settings, const char *op, int account_matches,
                                              IntegrationContentVerdict content, IntegrationContactVerdict first_contact,
                                              int is_file);

#endif
