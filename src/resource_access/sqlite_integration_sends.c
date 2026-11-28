#include "resource_access/sqlite_integration_sends.h"
#include "utilities/str_util.h"

#include <stdlib.h>

#define KEEP_SECONDS (30 * 86400)

static sqlite3 *db_of(IIntegrationSends *self) { return (sqlite3 *)self->ctx; }

static int sends_find(IIntegrationSends *self, const char *client_ref, int64_t since, char *id, size_t size) {
    if (!client_ref || !*client_ref) return 0;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db_of(self), "SELECT message_id FROM integration_sends WHERE client_ref = ? AND at >= ?", -1, &st, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_text(st, 1, client_ref, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 2, since);
    int rc = sqlite3_step(st);
    int found = 0;
    if (rc == SQLITE_ROW) {
        const char *v = (const char *)sqlite3_column_text(st, 0);
        if (id && size) str_copy(id, size, v ? v : "");
        found = 1;
    } else if (rc != SQLITE_DONE) {
        found = -1;
    }
    sqlite3_finalize(st);
    return found;
}

static int sends_remember(IIntegrationSends *self, const char *client_ref, const char *message_id, int64_t at) {
    if (!client_ref || !*client_ref || !message_id || !*message_id) return -1;
    sqlite3_stmt *st = NULL;
    if (sqlite3_prepare_v2(db_of(self), "INSERT OR REPLACE INTO integration_sends (client_ref, message_id, at) VALUES (?,?,?)", -1, &st, NULL) != SQLITE_OK) return -1;
    sqlite3_bind_text(st, 1, client_ref, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, message_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(st, 3, at);
    int rc = sqlite3_step(st) == SQLITE_DONE ? 0 : -1;
    sqlite3_finalize(st);
    if (rc == 0) {
        st = NULL;
        if (sqlite3_prepare_v2(db_of(self), "DELETE FROM integration_sends WHERE at < ?", -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_int64(st, 1, at - KEEP_SECONDS);
            sqlite3_step(st);
        }
        sqlite3_finalize(st);
    }
    return rc;
}

static void sends_destroy(IIntegrationSends *self) { free(self); }

IIntegrationSends *sqlite_integration_sends_create(sqlite3 *db) {
    IIntegrationSends *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->ctx = db;
    s->find = sends_find;
    s->remember = sends_remember;
    s->destroy = sends_destroy;
    return s;
}
