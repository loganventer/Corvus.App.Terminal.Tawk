/* Version 29: the integration_sends table appears, a v28 database keeps its data, and a copy of it is kept as it was. */
#include "resource_access/sqlite_database.h"

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

static int scalar(sqlite3 *db, const char *sql) {
    sqlite3_stmt *st = NULL;
    int v = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

static void run(sqlite3 *db, const char *sql, const char *what) {
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) { printf("FAIL: %s: %s\n", what, err ? err : "?"); failures++; }
    sqlite3_free(err);
}

int main(void) {
    char dir[] = "/tmp/tawk-integration-migration-XXXXXX";
    if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
    char path[600], copy[700];
    snprintf(path, sizeof(path), "%s/tawk.db", dir);
    snprintf(copy, sizeof(copy), "%s.pre-v29", path);

    sqlite3 *db = sqlite_database_open(path, NULL);
    if (!db) { printf("FAIL: a new database opens\n"); return 1; }
    run(db, "DROP TABLE integration_sends;"
            "INSERT INTO chats (account_id, jid, name) VALUES (1, 'a@s.whatsapp.net', 'Kept');"
            "PRAGMA user_version = 28;", "the v28 database");
    sqlite_database_close(db);

    db = sqlite_database_open(path, NULL);
    CHECK(db != NULL, "a v28 database opens");
    if (db) {
        CHECK(scalar(db, "PRAGMA user_version") == 29, "it is now version 29");
        CHECK(scalar(db, "SELECT count(*) FROM chats WHERE jid = 'a@s.whatsapp.net' AND name = 'Kept'") == 1, "its data is kept");
        CHECK(scalar(db, "SELECT count(*) FROM integration_sends") == 0, "the integration_sends table is there and empty");
        run(db, "INSERT INTO integration_sends (client_ref, message_id, at) VALUES ('r', 'M', 1)", "a row goes in");
        CHECK(sqlite3_exec(db, "INSERT INTO integration_sends (client_ref, message_id, at) VALUES ('r', 'N', 2)", NULL, NULL, NULL) != SQLITE_OK,
              "a client_ref is unique");
        sqlite_database_close(db);
    }
    sqlite3 *old = NULL;
    CHECK(access(copy, F_OK) == 0 && sqlite3_open_v2(copy, &old, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK &&
          scalar(old, "PRAGMA user_version") == 28 && scalar(old, "SELECT count(*) FROM pragma_table_info('integration_sends')") == 0,
          "a copy of the v28 database is kept as it was");
    sqlite3_close(old);

    char cmd[128];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    if (system(cmd) != 0) printf("could not remove %s\n", dir);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok: v29 adds integration_sends and keeps the data\n");
    return 0;
}
