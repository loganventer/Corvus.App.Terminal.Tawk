/* What the automation rules say for the integration origin: it is never taken for a shell command. */
#include "core/settings.h"
#include "engines/automation_policy.h"
#include "managers/automation_manager.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    Settings s;
    settings_set_defaults(&s);
    const ControlOrigin I = CONTROL_ORIGIN_INTEGRATION;

    CHECK(automation_policy_pushes(&s, I, 0) == 1, "a message others send is pushed to the integration");
    CHECK(automation_policy_pushes(&s, I, 1) == 0, "its own sends are not");
    s.automation_push_received = 0;
    s.automation_push_sent = 1;
    CHECK(automation_policy_pushes(&s, I, 0) == 1 && automation_policy_pushes(&s, I, 1) == 0, "whatever the agent push settings say");
    CHECK(automation_policy_pushes(&s, CONTROL_ORIGIN_MCP, 0) == 0 && automation_policy_pushes(&s, CONTROL_ORIGIN_CLI, 1) == 1, "and the other origins are unchanged");

    CHECK(automation_policy_pushes_event(&s, I, LIVE_KIND_READ) && automation_policy_pushes_event(&s, I, LIVE_KIND_EDIT) &&
          automation_policy_pushes_event(&s, I, LIVE_KIND_DELETE) && automation_policy_pushes_event(&s, I, LIVE_KIND_MEDIA_READY) &&
          automation_policy_pushes_event(&s, I, LIVE_KIND_SECURITY_CHANGE), "read, edit, delete, media_ready and security_change are pushed");
    CHECK(!automation_policy_pushes_event(&s, I, LIVE_KIND_PRESENCE) && !automation_policy_pushes_event(&s, I, LIVE_KIND_REACTION) &&
          !automation_policy_pushes_event(&s, I, LIVE_KIND_PLAYED) && !automation_policy_pushes_event(&s, I, LIVE_KIND_SCHEDULED_SENT),
          "presence, reactions, played and scheduled are not");
    CHECK(!automation_policy_pushes_event(&s, CONTROL_ORIGIN_MCP, LIVE_KIND_SECURITY_CHANGE) && !automation_policy_pushes_event(&s, CONTROL_ORIGIN_CLI, LIVE_KIND_READ),
          "other origins do not get a security change, and a shell still gets no read");

    s.automation_presence_lookup = 1;
    CHECK(!automation_policy_presence_lookup(&s, I), "presence lookup is refused for the integration, even with it switched on");
    CHECK(automation_policy_presence_lookup(&s, CONTROL_ORIGIN_CLI) && automation_policy_presence_lookup(&s, CONTROL_ORIGIN_MCP), "and unchanged for the others");

    s.automation_disclaimer = 1;
    CHECK(automation_policy_disclaimer(&s, I, "send_message") == NULL, "the AI disclaimer is never added for the integration");
    CHECK(automation_policy_disclaimer(&s, CONTROL_ORIGIN_MCP, "send_message") != NULL, "though it still is for a model");

    str_copy(s.automation_access, sizeof(s.automation_access), "admin");
    s.automation_confirm_cli = 0;
    CHECK(automation_policy_write(&s, I, WRITE_KIND_SEND) == AUTOMATION_VERDICT_ASK && automation_policy_write(&s, I, WRITE_KIND_MANAGE) == AUTOMATION_VERDICT_ASK &&
          automation_policy_write(&s, I, WRITE_KIND_DESTRUCTIVE) == AUTOMATION_VERDICT_ASK, "the shell's allow never reaches the integration: it asks for every kind, whatever the access");
    CHECK(automation_policy_write(&s, CONTROL_ORIGIN_CLI, WRITE_KIND_SEND) == AUTOMATION_VERDICT_ALLOW, "while your own shell is still let through");
    const WriteKind KINDS[] = { WRITE_KIND_SEND, WRITE_KIND_MANAGE, WRITE_KIND_DESTRUCTIVE };
    const char *const LEVELS[] = { "read", "send", "manage", "admin" };
    int same = 1;
    for (int l = 0; l < 4; l++) {
        str_copy(s.automation_access, sizeof(s.automation_access), LEVELS[l]);
        for (int c = 0; c < 2; c++) {
            s.automation_confirm_cli = c;
            for (int k = 0; k < 3; k++) {
                if (automation_policy_write(&s, I, KINDS[k]) != automation_policy_write(&s, CONTROL_ORIGIN_MCP, KINDS[k])) same = 0;
            }
        }
    }
    CHECK(same, "for every access level, every kind and both confirm_cli settings the integration gets exactly the verdict a model gets");
    str_copy(s.automation_access, sizeof(s.automation_access), "read");
    CHECK(automation_policy_write(&s, I, WRITE_KIND_SEND) == AUTOMATION_VERDICT_REFUSE, "so with read access a send is refused, as for a model");

    AutomationManagerDeps deps = { NULL, &s, NULL, NULL, NULL, NULL };
    AutomationManager *m = automation_manager_create(&deps);
    s.automation_mask_codes = 1;
    CHECK(automation_manager_masks(m, I) && automation_manager_masks(m, CONTROL_ORIGIN_MCP) && !automation_manager_masks(m, CONTROL_ORIGIN_CLI), "codes and card numbers are masked for the integration as for a model");
    s.automation_mask_codes = 0;
    CHECK(!automation_manager_masks(m, I), "and not once masking is off");
    automation_manager_destroy(m);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration automation policy: all passed\n");
    return 0;
}
