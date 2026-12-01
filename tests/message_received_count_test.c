/* A chat's received count ignores what you sent. */
#include "resource_access/sqlite_message_store.h"
#include "resource_access/caching_message_store.h"
#include "resource_access/sqlite_database.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

static void add(IMessageStore *s, const char *id, const char *jid, int from_me) {
    Message m;
    memset(&m, 0, sizeof(m));
    str_copy(m.id, sizeof(m.id), id);
    str_copy(m.chat_jid, sizeof(m.chat_jid), jid);
    m.from_me = from_me;
    m.timestamp = 1790000000;
    message_set_text(&m, "x");
    s->save(s, &m);
    message_dispose(&m);
}

int main(void) {
    char dir[] = "/tmp/tawk_received_countXXXXXX";
    if (!mkdtemp(dir)) return 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/tawk.db", dir);
    sqlite3 *db = sqlite_database_open(path, NULL);
    if (!db) return 1;
    IMessageStore *s = sqlite_message_store_create(db, ACCOUNT_ID_FIRST);
    add(s, "a1", "27820000001@s.whatsapp.net", 0);
    add(s, "a2", "27820000001@s.whatsapp.net", 0);
    add(s, "s1", "27820000001@s.whatsapp.net", 1);
    add(s, "s2", "27820000001@s.whatsapp.net", 1);
    add(s, "s3", "27820000001@s.whatsapp.net", 1);
    add(s, "o1", "27820000002@s.whatsapp.net", 1);
    add(s, "o2", "27820000003@s.whatsapp.net", 0);
    CHECK(s->received_count(s, "27820000001@s.whatsapp.net") == 2, "two received and three sent counts two");
    CHECK(s->received_count(s, "27820000002@s.whatsapp.net") == 0, "a chat where only you wrote counts none");
    CHECK(s->received_count(s, "27820000009@s.whatsapp.net") == 0, "a chat with no messages counts none");
    IMessageStore *cached = caching_message_store_create(s, 4);
    CHECK(cached->received_count(cached, "27820000001@s.whatsapp.net") == 2, "the caching store passes it through");
    add(cached, "a3", "27820000001@s.whatsapp.net", 0);
    CHECK(cached->received_count(cached, "27820000001@s.whatsapp.net") == 3, "and it follows a new message");
    cached->destroy(cached);
    sqlite_database_close(db);
    char f[320];
    snprintf(f, sizeof(f), "%s/tawk.db", dir); unlink(f);
    snprintf(f, sizeof(f), "%s/tawk.db-wal", dir); unlink(f);
    snprintf(f, sizeof(f), "%s/tawk.db-shm", dir); unlink(f);
    rmdir(dir);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("message received count: all passed\n");
    return 0;
}
