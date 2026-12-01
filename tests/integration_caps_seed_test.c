/* A restart does not reset the caps: the sends of the last day are counted again from the automation log. */
#include "core/settings.h"
#include "managers/automation_manager.h"
#include "resource_access/sqlite_automation_log.h"
#include "resource_access/sqlite_database.h"
#include "utilities/clock_util.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

static void put(IAutomationLog *log, int64_t at, ControlOrigin origin, const char *client, const char *op, AutomationOutcome outcome) {
    AutomationEntry e;
    memset(&e, 0, sizeof(e));
    e.at = at;
    e.origin = origin;
    str_copy(e.client, sizeof(e.client), client);
    str_copy(e.op, sizeof(e.op), op);
    e.outcome = outcome;
    e.account = ACCOUNT_ID_FIRST;
    log->append(log, &e);
}

static AutomationManager *start(IAutomationLog *log, Settings *s) {
    AutomationManagerDeps deps = { log, s, NULL, NULL, NULL, NULL };
    AutomationManager *m = automation_manager_create(&deps);
    automation_manager_tick(m);
    return m;
}

int main(void) {
    char dir[] = "/tmp/tawk_caps_seedXXXXXX";
    if (!mkdtemp(dir)) return 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/tawk.db", dir);
    sqlite3 *db = sqlite_database_open(path, NULL);
    if (!db) return 1;
    IAutomationLog *log = sqlite_automation_log_create(db);
    Settings s;
    settings_set_defaults(&s);
    s.integration_enabled = 1;
    snprintf(s.integration_account, sizeof(s.integration_account), "studio");
    int64_t now = (int64_t)time(NULL);

    /* 800 sends spread over the last 20 hours: only the day cap is full */
    for (int i = 0; i < 800; i++) put(log, now - 70000 + i * 80, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE);
    /* rows that must not count: refused, asked, another origin, another client, another op, older than a day */
    put(log, now - 100, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_REFUSED);
    put(log, now - 100, CONTROL_ORIGIN_MCP, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE);
    put(log, now - 100, CONTROL_ORIGIN_INTEGRATION, "someone", "send_message", AUTOMATION_OUTCOME_DONE);
    put(log, now - 100, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "mark_read", AUTOMATION_OUTCOME_DONE);
    put(log, now - 90000, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE);

    int64_t times[10];
    CHECK(log->times_since(log, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE, now - 86400, times, 10) == 10, "times_since is limited to max");

    AutomationManager *m = start(log, &s);
    IntegrationCapScope scope = INTEGRATION_CAP_NONE;
    int retry = 0;
    CHECK(!automation_manager_integration_take(m, now * 1000, &scope, &retry) && scope == INTEGRATION_CAP_DAY && retry > 0,
          "after a restart, 800 sends in the last day refuse the next one, by the day cap");
    automation_manager_destroy(m);

    /* a manager started later still counts them */
    m = start(log, &s);
    CHECK(!automation_manager_integration_take(m, now * 1000 + 5000, &scope, &retry) && scope == INTEGRATION_CAP_DAY, "and so does the next restart");
    automation_manager_destroy(m);

    /* with the integration off nothing is seeded, and switching it on seeds then */
    Settings off = s;
    off.integration_enabled = 0;
    m = start(log, &off);
    s.integration_enabled = 1;
    off.integration_enabled = 1;
    automation_manager_tick(m);
    CHECK(!automation_manager_integration_take(m, now * 1000, &scope, &retry) && scope == INTEGRATION_CAP_DAY, "switching it on counts the day again");
    automation_manager_destroy(m);

    /* an hour's worth: 120 in the last hour fills the hour cap but not the day cap */
    sqlite_database_close(db);
    unlink(path);
    db = sqlite_database_open(path, NULL);
    log->destroy(log);
    log = sqlite_automation_log_create(db);
    for (int i = 0; i < 120; i++) put(log, now - 3000 + i * 20, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE);
    m = start(log, &s);
    CHECK(!automation_manager_integration_take(m, now * 1000, &scope, &retry) && scope == INTEGRATION_CAP_HOUR, "120 sends in the last hour refuse by the hour cap");
    automation_manager_destroy(m);

    /* the log's trimming keeps the integration's sends of the last two days */
    for (int i = 0; i < 5200; i++) put(log, now - 10, CONTROL_ORIGIN_MCP, "corvus-tawk-mcp", "list_chats", AUTOMATION_OUTCOME_READ);
    int64_t *all = malloc(sizeof(int64_t) * 500);
    int n = all ? log->times_since(log, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE, now - 86400, all, 500) : -1;
    CHECK(n == 120, "5200 later reads trim the log but not the 120 sends of the last day");
    free(all);

    log->destroy(log);
    sqlite_database_close(db);
    char f[320];
    snprintf(f, sizeof(f), "%s/tawk.db", dir); unlink(f);
    snprintf(f, sizeof(f), "%s/tawk.db-wal", dir); unlink(f);
    snprintf(f, sizeof(f), "%s/tawk.db-shm", dir); unlink(f);
    rmdir(dir);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration caps seed: all passed\n");
    return 0;
}
