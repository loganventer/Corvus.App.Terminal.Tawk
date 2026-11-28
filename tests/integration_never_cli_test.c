/* The integration is never taken for your shell: the same answers as a model wherever the two are asked apart. */
#include "core/settings.h"
#include "engines/automation_policy.h"
#include "utilities/str_util.h"

#include <stdio.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    const WriteKind KINDS[] = { WRITE_KIND_SEND, WRITE_KIND_MANAGE, WRITE_KIND_DESTRUCTIVE };
    const char *const LEVELS[] = { "read", "send", "manage", "admin" };
    Settings s;
    settings_set_defaults(&s);
    int writes_same = 1, cli_differs = 0;
    for (int l = 0; l < 4; l++) {
        str_copy(s.automation_access, sizeof(s.automation_access), LEVELS[l]);
        for (int c = 0; c < 2; c++) {
            s.automation_confirm_cli = c;
            for (int k = 0; k < 3; k++) {
                AutomationVerdict mcp = automation_policy_write(&s, CONTROL_ORIGIN_MCP, KINDS[k]);
                if (automation_policy_write(&s, CONTROL_ORIGIN_INTEGRATION, KINDS[k]) != mcp) writes_same = 0;
                if (automation_policy_write(&s, CONTROL_ORIGIN_CLI, KINDS[k]) != mcp) cli_differs = 1;
            }
        }
    }
    CHECK(writes_same, "the integration gets the model's verdict for each write kind, access level and confirm_cli setting");
    CHECK(cli_differs, "and the shell still gets a different one, so the comparison means something");
    str_copy(s.automation_access, sizeof(s.automation_access), "admin");
    s.automation_confirm_cli = 0;
    CHECK(automation_policy_write(&s, CONTROL_ORIGIN_INTEGRATION, WRITE_KIND_SEND) != AUTOMATION_VERDICT_ALLOW, "it is never let through without asking");
    CHECK(!automation_policy_pushes_event(&s, CONTROL_ORIGIN_INTEGRATION, LIVE_KIND_PRESENCE) && automation_policy_pushes(&s, CONTROL_ORIGIN_INTEGRATION, 1) == 0,
          "and gets no shell-style full push");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration never cli: all passed\n");
    return 0;
}
