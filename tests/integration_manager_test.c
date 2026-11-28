/* The integration state in the automation manager: its switch, its account, its token and its caps. */
#include "core/settings.h"
#include "managers/automation_manager.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

typedef struct Fake { char token[100]; } Fake;
static int fake_save(IAdminTokenStore *self, const char *token) { str_copy(((Fake *)self->ctx)->token, 100, token); return 0; }
static void fake_remove(IAdminTokenStore *self) { ((Fake *)self->ctx)->token[0] = '\0'; }
static void fake_destroy(IAdminTokenStore *self) { (void)self; }

int main(void) {
    Settings s;
    settings_set_defaults(&s);
    Fake f = { "" };
    IAdminTokenStore store = { &f, fake_save, fake_remove, fake_destroy };
    AutomationManagerDeps deps = { NULL, &s, NULL, NULL, &store, NULL };
    AutomationManager *m = automation_manager_create(&deps);

    CHECK(!automation_manager_integration_enabled(m), "off by default");
    CHECK(!automation_manager_integration_token_ok(m, "x"), "token_ok is false while it is off");
    s.integration_enabled = 1;
    CHECK(!automation_manager_integration_enabled(m), "switched on with no account it is still off");
    snprintf(s.integration_account, sizeof(s.integration_account), "studio");
    CHECK(automation_manager_integration_enabled(m) && strcmp(automation_manager_integration_account(m), "studio") == 0, "on with its account");
    CHECK(!automation_manager_integration_token_ok(m, f.token), "before the first tick there is no token, so none is accepted");
    automation_manager_tick(m);
    char current[100];
    str_copy(current, sizeof(current), f.token);
    CHECK(automation_manager_integration_token_ok(m, current), "token_ok is true for the current token");
    CHECK(!automation_manager_integration_token_ok(m, "not the token"), "and false for a wrong one");
    s.integration_enabled = 0;
    CHECK(!automation_manager_integration_token_ok(m, current), "and false for the right one the moment it is switched off");
    automation_manager_tick(m);
    s.integration_enabled = 1;
    automation_manager_tick(m);
    CHECK(automation_manager_integration_token_ok(m, f.token) && !automation_manager_integration_token_ok(m, current), "a rotated token replaces the old one");

    /* the caps, from the settings */
    s.integration_per_minute = 2;
    IntegrationCapScope scope = INTEGRATION_CAP_NONE;
    int retry = 0;
    int64_t t = 1700000000000LL;
    CHECK(automation_manager_integration_take(m, t, &scope, &retry) && automation_manager_integration_take(m, t + 10, &scope, &retry), "two are taken");
    CHECK(!automation_manager_integration_take(m, t + 20, &scope, &retry) && scope == INTEGRATION_CAP_MINUTE && retry > 0, "the third is refused by the minute window");
    automation_manager_destroy(m);

    m = automation_manager_create(&deps);
    s.integration_per_minute = 10;
    s.integration_per_hour = 3;
    for (int i = 0; i < 3; i++) automation_manager_integration_seed(m, t - (10 - i) * 60000LL, t);
    CHECK(!automation_manager_integration_take(m, t, &scope, &retry) && scope == INTEGRATION_CAP_HOUR, "sends seeded from the log count against a fresh manager");
    automation_manager_destroy(m);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration manager: all passed\n");
    return 0;
}
