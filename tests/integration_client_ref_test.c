/* The integration_sends store and the manager's view of it: a reference is found for 30 days, replaced when sent again,
 * and a store that is absent finds nothing. */
#include "core/settings.h"
#include "managers/automation_manager.h"
#include "resource_access/sqlite_automation_log.h"
#include "resource_access/sqlite_database.h"
#include "resource_access/sqlite_integration_sends.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    char dir[] = "/tmp/tawk_client_refXXXXXX";
    if (!mkdtemp(dir)) return 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/tawk.db", dir);
    sqlite3 *db = sqlite_database_open(path, NULL);
    if (!db) return 1;
    Settings s;
    settings_set_defaults(&s);
    IAutomationLog *log = sqlite_automation_log_create(db);
    IIntegrationSends *store = sqlite_integration_sends_create(db);
    AutomationManagerDeps deps = { log, &s, NULL, NULL, NULL, store };
    AutomationManager *m = automation_manager_create(&deps);
    int64_t now = (int64_t)time(NULL);
    char id[64];

    CHECK(automation_manager_integration_sent(m, "a", now, id, sizeof(id)) == 0, "an unknown reference finds nothing");
    automation_manager_integration_remember(m, "a", "MSG1", now);
    CHECK(automation_manager_integration_sent(m, "a", now, id, sizeof(id)) == 1 && !strcmp(id, "MSG1"), "a remembered reference returns its message id");
    CHECK(automation_manager_integration_sent(m, "b", now, id, sizeof(id)) == 0, "another reference is not found");
    CHECK(automation_manager_integration_sent(m, "a", now + 29 * 86400, id, sizeof(id)) == 1, "it is still found after 29 days");
    CHECK(automation_manager_integration_sent(m, "a", now + 31 * 86400, id, sizeof(id)) == 0, "and not after 31 days");
    automation_manager_integration_remember(m, "a", "MSG2", now + 40 * 86400);
    CHECK(automation_manager_integration_sent(m, "a", now + 40 * 86400, id, sizeof(id)) == 1 && !strcmp(id, "MSG2"), "an expired reference may be used again");
    CHECK(automation_manager_integration_sent(m, "", now, id, sizeof(id)) == 0, "an empty reference is never found");

    AutomationManagerDeps bare = { log, &s, NULL, NULL, NULL, NULL };
    AutomationManager *m2 = automation_manager_create(&bare);
    CHECK(automation_manager_integration_sent(m2, "a", now, id, sizeof(id)) == 0, "with no store nothing is found");
    automation_manager_destroy(m2);
    automation_manager_destroy(m);
    sqlite_database_close(db);
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    if (system(cmd) != 0) printf("could not remove %s\n", dir);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok: client_ref store\n");
    return 0;
}
