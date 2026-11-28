/* The integration policy: one table, every rule in its place. */
#include "engines/integration_policy.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

typedef struct Row {
    const char *name;
    int enabled;
    const char *account;
    const char *op;
    int account_matches;
    IntegrationContentVerdict content;
    IntegrationContactVerdict contact;
    int is_file;
    IntegrationVerdict want;
} Row;

#define OK INTEGRATION_CONTENT_UNATTENDED
#define TXT_ASK INTEGRATION_CONTENT_ASK
#define KNOWN INTEGRATION_CONTACT_UNATTENDED
#define NEW_NUMBER INTEGRATION_CONTACT_MUST_ASK

int main(void) {
    static const Row ROWS[] = {
        { "disabled", 0, "studio", "send_message", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "other account", 1, "studio", "send_message", 0, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "file", 1, "studio", "send_message", 1, OK, KNOWN, 1, INTEGRATION_VERDICT_ASK },
        { "new number", 1, "studio", "send_message", 1, OK, NEW_NUMBER, 0, INTEGRATION_VERDICT_ASK },
        { "plain text", 1, "studio", "send_message", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_UNATTENDED },
        { "send_file op", 1, "studio", "send_file", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_ASK },
        { "text the content rule refuses", 1, "studio", "send_message", 1, TXT_ASK, KNOWN, 0, INTEGRATION_VERDICT_ASK },
        { "no account set", 1, "", "send_message", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "an operation off the allowlist", 1, "studio", "set_setting", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "schedule_message", 1, "studio", "schedule_message", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "no operation", 1, "studio", NULL, 1, OK, KNOWN, 0, INTEGRATION_VERDICT_REFUSE },
        { "disabled beats a file", 0, "studio", "send_file", 1, OK, KNOWN, 1, INTEGRATION_VERDICT_REFUSE },
        { "other account beats a new number", 1, "studio", "send_message", 0, OK, NEW_NUMBER, 0, INTEGRATION_VERDICT_REFUSE },
        { "a read on the right account", 1, "studio", "read_messages", 1, OK, KNOWN, 0, INTEGRATION_VERDICT_UNATTENDED },
    };
    for (size_t i = 0; i < sizeof(ROWS) / sizeof(ROWS[0]); i++) {
        const Row *r = &ROWS[i];
        Settings s;
        settings_set_defaults(&s);
        s.integration_enabled = r->enabled;
        snprintf(s.integration_account, sizeof(s.integration_account), "%s", r->account);
        IntegrationDecision d = integration_policy_decide(&s, r->op, r->account_matches, r->content, r->contact, r->is_file);
        if (d.verdict != r->want || !d.reason || !*d.reason) { printf("FAIL: %s\n", r->name); failures++; }
    }
    CHECK(integration_policy_decide(NULL, "send_message", 1, OK, KNOWN, 0).verdict == INTEGRATION_VERDICT_REFUSE, "no settings refuse");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration policy: all passed\n");
    return 0;
}
