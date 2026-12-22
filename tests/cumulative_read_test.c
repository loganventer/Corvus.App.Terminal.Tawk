/* Read is cumulative: when someone reads one of your messages they have read the ones before it, so a
 * receipt that skipped an older message, or went missing, still leaves it read. */
#include "core/event.h"
#include "core/settings.h"
#include "managers/messaging_manager.h"
#include "resource_access/sqlite_chat_store.h"
#include "resource_access/sqlite_contact_store.h"
#include "resource_access/sqlite_database.h"
#include "resource_access/sqlite_jid_alias_store.h"
#include "resource_access/sqlite_message_store.h"
#include "resource_access/sqlite_reaction_store.h"
#include "resource_access/sqlite_receipt_store.h"
#include "resource_access/text_chat_exporter.h"
#include "utilities/event_queue.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", what); failures++; } } while (0)

#define CHAT  "27820000001@s.whatsapp.net"
#define OTHER "27820000002@s.whatsapp.net"

static int fake_start(IMessageGateway *self) { (void)self; return 0; }
static int fake_connect(IMessageGateway *self) { (void)self; return 0; }
static int fake_reconnect(IMessageGateway *self) { (void)self; return 0; }
static int fake_presence(IMessageGateway *self, int available) { (void)self; (void)available; return 0; }
static int fake_subscribe(IMessageGateway *self, const char *jid) { (void)self; (void)jid; return 0; }
static void fake_notify(INotifier *self, const Notification *n) { (void)self; (void)n; }

static void store_message(IMessageStore *store, const char *chat, const char *id, int64_t ts, int from_me, MessageStatus status) {
    Message msg;
    message_init(&msg);
    str_copy(msg.id, sizeof(msg.id), id);
    str_copy(msg.chat_jid, sizeof(msg.chat_jid), chat);
    str_copy(msg.sender_jid, sizeof(msg.sender_jid), from_me ? "me@s.whatsapp.net" : chat);
    msg.type = MESSAGE_TYPE_TEXT;
    msg.from_me = from_me;
    msg.timestamp = ts;
    msg.status = status;
    message_set_text(&msg, "hello");
    store->save(store, &msg);
    message_dispose(&msg);
}

static int status_of(IMessageStore *store, const char *id) {
    Message msg;
    if (store->get(store, id, &msg) != 0) return -1;
    int status = (int)msg.status;
    message_dispose(&msg);
    return status;
}

static void push_status(EventQueue *q, const char *id, MessageStatus status) {
    Event e;
    event_init(&e, EVENT_MESSAGE_STATUS);
    str_copy(e.id, sizeof(e.id), id);
    e.status = status;
    event_queue_push(q, &e);
}

static void push_receipt(EventQueue *q, const char *id, ReceiptKind kind) {
    Event e;
    event_init(&e, EVENT_MESSAGE_RECEIPT);
    str_copy(e.id, sizeof(e.id), id);
    str_copy(e.jid, sizeof(e.jid), CHAT);
    e.receipt = kind;
    e.at = 1790001000;
    event_queue_push(q, &e);
}

static void seed(IMessageStore *s) {
    store_message(s, CHAT, "A1", 1790000000, 1, MESSAGE_STATUS_DELIVERED);   /* stuck: its receipt never came */
    store_message(s, CHAT, "A2", 1790000060, 0, MESSAGE_STATUS_DELIVERED);   /* theirs: never touched */
    store_message(s, CHAT, "A3", 1790000120, 1, MESSAGE_STATUS_SENT);        /* stuck at sent */
    store_message(s, CHAT, "A4", 1790000180, 1, MESSAGE_STATUS_FAILED);      /* failed stays failed */
    store_message(s, CHAT, "A5", 1790000240, 1, MESSAGE_STATUS_DELIVERED);   /* the one the receipt names */
    store_message(s, CHAT, "A6", 1790000300, 1, MESSAGE_STATUS_DELIVERED);   /* later: not read yet */
    store_message(s, OTHER, "B1", 1790000000, 1, MESSAGE_STATUS_DELIVERED);  /* another chat */
}

static void test_store(sqlite3 *db) {
    IMessageStore *s = sqlite_message_store_create(db, ACCOUNT_ID_FIRST);
    seed(s);
    s->mark_read_through(s, "A5");
    CHECK(status_of(s, "A1") == MESSAGE_STATUS_READ, "an earlier delivered message becomes read");
    CHECK(status_of(s, "A3") == MESSAGE_STATUS_READ, "an earlier sent message becomes read");
    CHECK(status_of(s, "A5") == MESSAGE_STATUS_READ, "the named message becomes read");
    CHECK(status_of(s, "A2") == MESSAGE_STATUS_DELIVERED, "a message from the contact is left alone");
    CHECK(status_of(s, "A4") == MESSAGE_STATUS_FAILED, "a failed message stays failed");
    CHECK(status_of(s, "A6") == MESSAGE_STATUS_DELIVERED, "a later message stays delivered");
    CHECK(status_of(s, "B1") == MESSAGE_STATUS_DELIVERED, "another chat is left alone");
    CHECK(s->mark_read_through(s, "nope") == 0, "an unknown id changes nothing and is not an error");
    s->destroy(s);
}

typedef struct Fixture {
    sqlite3           *db;
    EventQueue        *events;
    IMessageStore     *messages;
    IChatStore        *chats;
    IContactStore     *contacts;
    IJidAliasStore    *aliases;
    IReactionStore    *reactions;
    IReceiptStore     *receipts;
    IChatExporter     *exporter;
    Settings           settings;
    IMessageGateway    gateway;
    INotifier          notifier;
    MessagingManager  *manager;
} Fixture;

static void fixture_open(Fixture *f, const char *path) {
    f->db = sqlite_database_open(path, NULL);
    settings_set_defaults(&f->settings);
    memset(&f->gateway, 0, sizeof(f->gateway));
    f->gateway.start = fake_start;
    f->gateway.connect = fake_connect;
    f->gateway.reconnect = fake_reconnect;
    f->gateway.presence = fake_presence;
    f->gateway.subscribe = fake_subscribe;
    f->notifier = (INotifier){ NULL, fake_notify, NULL };
    f->events = event_queue_create(64);
    f->messages = sqlite_message_store_create(f->db, ACCOUNT_ID_FIRST);
    f->chats = sqlite_chat_store_create(f->db, ACCOUNT_ID_FIRST);
    f->contacts = sqlite_contact_store_create(f->db, ACCOUNT_ID_FIRST);
    f->aliases = sqlite_jid_alias_store_create(f->db, ACCOUNT_ID_FIRST);
    f->reactions = sqlite_reaction_store_create(f->db, ACCOUNT_ID_FIRST);
    f->receipts = sqlite_receipt_store_create(f->db, ACCOUNT_ID_FIRST);
    f->exporter = text_chat_exporter_create();
    MessagingManagerDeps deps = { &f->gateway, f->messages, f->chats, f->contacts, f->aliases, f->reactions, f->receipts,
                                  &f->notifier, f->events, &f->settings, NULL, f->exporter, NULL, NULL, ACCOUNT_ID_FIRST,
                                  NULL, NULL, NULL, NULL };
    f->manager = messaging_manager_create(&deps);
    messaging_manager_start(f->manager);
}

static void fixture_close(Fixture *f) {
    messaging_manager_destroy(f->manager);
    event_queue_close(f->events);
    event_queue_destroy(f->events);
    f->exporter->destroy(f->exporter);
    f->receipts->destroy(f->receipts);
    f->reactions->destroy(f->reactions);
    f->aliases->destroy(f->aliases);
    f->contacts->destroy(f->contacts);
    f->chats->destroy(f->chats);
    f->messages->destroy(f->messages);
    sqlite_database_close(f->db);
}

static void test_manager(const char *path) {
    Fixture f;
    fixture_open(&f, path);
    seed(f.messages);
    ManagerChanges ch;

    uint64_t before = messaging_manager_live_last(f.manager);
    push_status(f.events, "A5", MESSAGE_STATUS_READ);
    push_receipt(f.events, "A5", RECEIPT_READ);
    messaging_manager_tick(f.manager, &ch);
    CHECK(status_of(f.messages, "A1") == MESSAGE_STATUS_READ && status_of(f.messages, "A3") == MESSAGE_STATUS_READ,
          "a read event for a later message heals the stuck earlier ones");
    CHECK(status_of(f.messages, "A6") == MESSAGE_STATUS_DELIVERED, "a later message stays delivered");
    CHECK(messaging_manager_live_last(f.manager) == before + 1, "agents hear one read event, for the message named");

    push_receipt(f.events, "A6", RECEIPT_PLAYED);
    messaging_manager_tick(f.manager, &ch);
    CHECK(status_of(f.messages, "A6") == MESSAGE_STATUS_READ, "a played receipt makes the message read");

    fixture_close(&f);
}

int main(void) {
    char path[] = "/tmp/tawk-cumulative-read-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { perror("mkstemp"); return 1; }
    close(fd);
    unlink(path);
    sqlite3 *db = sqlite_database_open(path, NULL);
    CHECK(db != NULL, "the database opens");
    if (db) {
        test_store(db);
        sqlite_database_close(db);
    }
    unlink(path);
    test_manager(path);
    unlink(path);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("cumulative read: ok");
    return 0;
}
