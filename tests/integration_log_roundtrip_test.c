/* An automation log entry from the integration reads back as the integration, not as a model or a shell. */
#include "core/automation_entry.h"
#include "resource_access/sqlite_automation_log.h"
#include "resource_access/sqlite_database.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    char dir[] = "/tmp/tawk_integration_logXXXXXX";
    if (!mkdtemp(dir)) return 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/tawk.db", dir);
    sqlite3 *db = sqlite_database_open(path, NULL);
    CHECK(db != NULL, "the database opens");
    if (!db) return 1;
    IAutomationLog *log = sqlite_automation_log_create(db);

    AutomationEntry in;
    memset(&in, 0, sizeof(in));
    in.at = 1700000000;
    in.origin = CONTROL_ORIGIN_INTEGRATION;
    str_copy(in.client, sizeof(in.client), "corvus-studio");
    str_copy(in.op, sizeof(in.op), "send_message");
    str_copy(in.chat_jid, sizeof(in.chat_jid), "27820000001@s.whatsapp.net");
    str_copy(in.summary, sizeof(in.summary), "Thanks for your message");
    in.outcome = AUTOMATION_OUTCOME_DONE;
    in.account = ACCOUNT_ID_FIRST;
    CHECK(log->append(log, &in) == 0, "the entry is written");

    AutomationEntry mcp = in;
    mcp.origin = CONTROL_ORIGIN_MCP;
    str_copy(mcp.client, sizeof(mcp.client), "corvus-tawk-mcp");
    log->append(log, &mcp);

    AutomationEntry *out = NULL;
    int n = 0;
    CHECK(log->recent(log, 10, &out, &n) == 0 && n == 2, "both entries read back");
    if (n == 2) {
        const AutomationEntry *r = &out[1];   /* newest first */
        CHECK(r->origin == CONTROL_ORIGIN_INTEGRATION, "the integration entry keeps its origin");
        CHECK(strcmp(r->client, "corvus-studio") == 0 && strcmp(r->op, "send_message") == 0, "and its client name and operation");
        CHECK(strcmp(r->chat_jid, "27820000001@s.whatsapp.net") == 0 && strcmp(r->summary, "Thanks for your message") == 0 &&
              r->outcome == AUTOMATION_OUTCOME_DONE && r->at == 1700000000 && r->account == ACCOUNT_ID_FIRST, "and every other field unchanged");
        CHECK(out[0].origin == CONTROL_ORIGIN_MCP, "a model entry still reads back as a model");
    }
    free(out);
    log->destroy(log);
    sqlite3_close(db);
    char file[320];
    snprintf(file, sizeof(file), "%s/tawk.db", dir); unlink(file);
    snprintf(file, sizeof(file), "%s/tawk.db-wal", dir); unlink(file);
    snprintf(file, sizeof(file), "%s/tawk.db-shm", dir); unlink(file);
    rmdir(dir);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration log roundtrip: all passed\n");
    return 0;
}
