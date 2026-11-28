/* No origin can enable, aim or widen the integration through set_setting: every
 * integration key is out of reach of the settings an agent may change. The
 * socket-level cases for the model and shell origins are in control_protocol_test. */
#include "core/settings.h"
#include "core/settings_schema.h"
#include "engines/automation_policy.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    static const char *const KEYS[] = { "integration_enabled", "integration_account", "integration_per_minute", "integration_per_hour", "integration_per_day" };
    int found = 0;
    for (int k = 0; k < 5; k++) {
        const SettingField *f = settings_schema_find(SETTING_CATEGORY_INTEGRATION, KEYS[k]);
        CHECK(f != NULL, "the key exists");
        if (f) { found++; CHECK(!automation_policy_setting_changeable(f), "and is not changeable"); }
    }
    CHECK(found == 5, "all five integration keys were checked");
    int every = 1;
    for (int i = 0; i < settings_schema_count(); i++) {
        const SettingField *f = settings_schema_at(i);
        if (f->category == SETTING_CATEGORY_INTEGRATION && automation_policy_setting_changeable(f)) every = 0;
    }
    CHECK(every, "no field of the integration section is changeable, whatever its name");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration settings guard: all passed\n");
    return 0;
}
