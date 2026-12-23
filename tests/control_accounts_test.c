/* The control client with several accounts, over a fake socket and the real
 * managers on a temporary database: an agent sees only the accounts that are
 * open to it, a request is served by the account it names or by the default
 * one, each account's own access level decides what may be done there, a
 * send goes out through the right account, and events say whose they are. */
#include <time.h>
#include "clients/control/control_server.h"
#include "../src/clients/control/control_server_state.h"
#include "utilities/clock_util.h"
#include "clients/tui/approval_queue.h"
#include "cJSON.h"
#include "managers/account_roster_manager.h"
#include "managers/automation_manager.h"
#include "managers/messaging_manager.h"
#include "managers/scheduling_manager.h"
#include "managers/settings_manager.h"
#include "resource_access/ini_settings_store.h"
#include "resource_access/json_theme_repository.h"
#include "resource_access/sqlite_account_store.h"
#include "resource_access/sqlite_automation_log.h"
#include "resource_access/sqlite_integration_sends.h"
#include "resource_access/sqlite_chat_prefs_store.h"
#include "resource_access/sqlite_transcript_store.h"
#include "resource_access/sqlite_chat_store.h"
#include "resource_access/sqlite_contact_store.h"
#include "resource_access/sqlite_database.h"
#include "resource_access/sqlite_jid_alias_store.h"
#include "resource_access/sqlite_message_store.h"
#include "resource_access/sqlite_reaction_store.h"
#include "resource_access/sqlite_receipt_store.h"
#include "resource_access/sqlite_scheduled_message_store.h"
#include "resource_access/sqlite_sent_id_log.h"
#include "managers/owner_chat_manager.h"
#include "resource_access/text_chat_exporter.h"
#include "utilities/event_queue.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", what); failures++; } } while (0)

#define MOM   "27820000001@s.whatsapp.net"
#define BOSS  "27820000005@s.whatsapp.net"
#define WORK_NUMBER "27830000001@s.whatsapp.net"   /* the work account's own number */
#define WORLD 3                       /* accounts in the test: main, work and one closed to agents */

/* ---- a socket that is only memory ----------------------------------------- */

#define MAX_LINES 256

static ControlInbound inbox[64];
static int inbox_count;
static char *outbox[MAX_LINES];
static int outbox_count;
static int outbox_conn[MAX_LINES];     /* who each line went to */

static int ft_listen(IControlTransport *self, const char *path, char *why, unsigned long size) { (void)self; (void)path; (void)why; (void)size; return 0; }
static void ft_stop(IControlTransport *self) { (void)self; }
static int ft_poll(IControlTransport *self, ControlInbound *out, int max) {
    (void)self;
    int n = inbox_count < max ? inbox_count : max;
    memcpy(out, inbox, (size_t)n * sizeof(*out));
    memmove(inbox, inbox + n, (size_t)(inbox_count - n) * sizeof(*inbox));
    inbox_count -= n;
    return n;
}
static int ft_send(IControlTransport *self, int conn, const char *line) {
    (void)self;
    if (outbox_count < MAX_LINES) { outbox_conn[outbox_count] = conn; outbox[outbox_count++] = str_dup(line); }
    return 0;
}
static void ft_close(IControlTransport *self, int conn) { (void)self; (void)conn; }

static void clear_outbox(void) {
    for (int i = 0; i < outbox_count; i++) free(outbox[i]);
    outbox_count = 0;
}

/* ---- one account: a gateway that counts what it sent, and the managers over it ---- */

typedef struct World {
    AccountId         id;
    IMessageGateway   gateway;
    int               texts;                 /* messages this account's gateway was asked to send */
    int               files;                 /* files it was asked to send */
    char              last_file[256];
    char              last_caption[256];
    char              last_text[256];
    EventQueue       *events;
    IMessageStore    *messages;
    IChatStore       *chats;
    IContactStore    *contacts;
    IJidAliasStore   *aliases;
    IReactionStore   *reactions;
    IReceiptStore    *receipts;
    IScheduledMessageStore *scheduled;
    MessagingManager *messaging;
    SchedulingManager *scheduling;
    ITranscriptStore  *transcript_store;
    TranscriptManager *transcripts;
    AccountServices   services;
} World;

static IChatPrefsStore *shared_prefs;       /* what you chose for each chat, the same for every account */

static World worlds[WORLD];

static int gw_ok(IMessageGateway *self) { (void)self; return 0; }
static int gw_text(IMessageGateway *self, const char *jid, const OutgoingText *t, const char *id) {
    (void)jid; (void)id;
    World *w = self->ctx;
    w->texts++;
    str_copy(w->last_text, sizeof(w->last_text), t->text);
    return 0;
}
static int gw_media(IMessageGateway *self, const char *jid, const OutgoingMedia *m, const char *id) {
    (void)jid; (void)id;
    World *w = self->ctx;
    w->files++;
    str_copy(w->last_file, sizeof(w->last_file), m->file_name ? m->file_name : "");
    str_copy(w->last_caption, sizeof(w->last_caption), m->caption ? m->caption : "");
    return 0;
}
static int gw_jid(IMessageGateway *self, const char *jid) { (void)self; (void)jid; return 0; }
static int gw_picture(IMessageGateway *self, const char *jid, int full) { (void)self; (void)jid; (void)full; return 0; }
static int gw_typing(IMessageGateway *self, const char *jid, const char *st) { (void)self; (void)jid; (void)st; return 0; }
static int gw_presence(IMessageGateway *self, int on) { (void)self; (void)on; return 0; }
static int gw_read(IMessageGateway *self, const ReadRequest *r) { (void)self; (void)r; return 0; }
static void fake_notify(INotifier *self, const Notification *n) { (void)self; (void)n; }
static INotifier notifier = { NULL, fake_notify, NULL };

static char admin_token[128];
static int at_save(IAdminTokenStore *self, const char *token) { (void)self; str_copy(admin_token, sizeof(admin_token), token); return 0; }
static void at_remove(IAdminTokenStore *self) { (void)self; admin_token[0] = '\0'; }
static void at_destroy(IAdminTokenStore *self) { (void)self; }
static IAdminTokenStore admin_tokens = { NULL, at_save, at_remove, at_destroy };
static char integration_token[128];
static int it_save(IAdminTokenStore *self, const char *token) { (void)self; str_copy(integration_token, sizeof(integration_token), token); return 0; }
static void it_remove(IAdminTokenStore *self) { (void)self; integration_token[0] = '\0'; }
static IAdminTokenStore integration_tokens = { NULL, it_save, it_remove, at_destroy };

/* ---- the directory the control client is handed ----------------------------- */

static int dir_count(IAccountDirectory *self) { (void)self; return WORLD; }
static const AccountServices *dir_at(IAccountDirectory *self, int i) { (void)self; return i >= 0 && i < WORLD ? &worlds[i].services : NULL; }
static const AccountServices *dir_find(IAccountDirectory *self, AccountId id) {
    (void)self;
    for (int i = 0; i < WORLD; i++) if (worlds[i].id == id) return &worlds[i].services;
    return NULL;
}
static const AccountServices *dir_start(IAccountDirectory *self, AccountId id) { return dir_find(self, id); }
static int dir_stop(IAccountDirectory *self, AccountId id) { (void)self; (void)id; return -1; }
static void dir_relabel(IAccountDirectory *self, AccountId id) { (void)self; (void)id; }
static IAccountDirectory directory = { NULL, dir_count, dir_at, dir_find, dir_start, dir_stop, dir_stop, dir_relabel };

/* ---- the world under test ---------------------------------------------------- */

static IControlTransport transport = { NULL, ft_listen, ft_stop, ft_poll, ft_send, ft_close, NULL };
static SettingsManager *settings_mgr;
static IAutomationLog *test_log;
static AccountRosterManager *roster;
static AutomationManager *automation;
static ApprovalQueue *queue;
static ControlServer *server;
static OwnerChatManager *owner;

static void tick(void) {
    for (int i = 0; i < WORLD; i++) {
        ManagerChanges ch;
        messaging_manager_tick(worlds[i].messaging, &ch);
    }
    control_server_tick(server);
}

static void make_world(World *w, sqlite3 *db, AccountId id, IChatExporter *exporter, const char *own_jid) {
    memset(w, 0, sizeof(*w));
    w->id = id;
    w->gateway.ctx = w;
    w->gateway.start = gw_ok;
    w->gateway.connect = gw_ok;
    w->gateway.send_text = gw_text;
    w->gateway.send_media = gw_media;
    w->gateway.subscribe = gw_jid;
    w->gateway.request_profile = gw_jid;
    w->gateway.request_picture = gw_picture;
    w->gateway.typing = gw_typing;
    w->gateway.presence = gw_presence;
    w->gateway.mark_read = gw_read;
    w->events = event_queue_create(64);
    w->messages = sqlite_message_store_create(db, id);
    w->chats = sqlite_chat_store_create(db, id);
    w->contacts = sqlite_contact_store_create(db, id);
    w->aliases = sqlite_jid_alias_store_create(db, id);
    w->reactions = sqlite_reaction_store_create(db, id);
    w->receipts = sqlite_receipt_store_create(db, id);
    w->scheduled = sqlite_scheduled_message_store_create(db, id);
    MessagingManagerDeps deps = { &w->gateway, w->messages, w->chats, w->contacts, w->aliases, w->reactions, w->receipts, &notifier,
                                  w->events, settings_manager_current(settings_mgr), NULL, exporter, NULL, NULL, id, NULL, NULL, NULL, NULL };
    w->messaging = messaging_manager_create(&deps);
    SchedulingManagerDeps sched = { w->scheduled };
    w->scheduling = scheduling_manager_create(&sched);
    w->transcript_store = sqlite_transcript_store_create(db, id);
    TranscriptManagerDeps spoken = { w->transcript_store, shared_prefs, sqlite_chat_prefs_store_transcripts(shared_prefs),
                                     settings_manager_current(settings_mgr) };
    w->transcripts = transcript_manager_create(&spoken);
    w->services = (AccountServices){ id, "", "test", w->messaging, NULL, NULL, NULL, NULL, NULL, w->scheduling, w->transcripts, NULL };
    messaging_manager_start(w->messaging);
    Event connected;
    event_init(&connected, EVENT_AUTH_CONNECTED);
    str_copy(connected.jid, sizeof(connected.jid), own_jid);
    str_copy(connected.name, sizeof(connected.name), "Logan");
    event_queue_push(w->events, &connected);
}

static void add_chat(World *w, const char *jid, const char *name) {
    Chat c;
    chat_init(&c, jid);
    str_copy(c.name, sizeof(c.name), name);
    c.is_locked = 0;
    c.is_archived = 0;
    c.last_ts = 1790000000;
    w->chats->upsert(w->chats, &c);
}

static void incoming(World *w, const char *id, const char *jid, const char *text) {
    Event e;
    event_init(&e, EVENT_MESSAGE_UPSERT);
    str_copy(e.message.id, sizeof(e.message.id), id);
    str_copy(e.message.chat_jid, sizeof(e.message.chat_jid), jid);
    str_copy(e.message.sender_jid, sizeof(e.message.sender_jid), jid);
    e.message.timestamp = 1790000500;
    message_set_text(&e.message, text);
    e.live = 1;
    event_queue_push(w->events, &e);
}

static int next_conn = 1;

static int open_client(void) {
    int conn = next_conn++;
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_OPENED, conn, NULL };
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_LINE, conn,
        str_dup("{\"id\":\"h\",\"op\":\"hello\",\"args\":{\"client\":\"test\",\"protocol\":1,\"origin\":\"mcp\"}}") };
    tick();
    return conn;
}

static void say(int conn, const char *line) {
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_LINE, conn, str_dup(line) };
    tick();
}

/* The answer to `id` among what was sent, parsed (the caller deletes it), or NULL. */
static cJSON *reply(const char *id) {
    for (int i = outbox_count - 1; i >= 0; i--) {
        cJSON *o = cJSON_Parse(outbox[i]);
        const cJSON *got = cJSON_GetObjectItemCaseSensitive(o, "id");
        if (cJSON_IsString(got) && !strcmp(got->valuestring, id) && !cJSON_GetObjectItemCaseSensitive(o, "evt")) return o;
        cJSON_Delete(o);
    }
    return NULL;
}

static const char *error_code(const cJSON *r) {
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "error"), "code");
    return cJSON_IsString(code) ? code->valuestring : "";
}

static const cJSON *result(const cJSON *r) { return cJSON_GetObjectItemCaseSensitive(r, "result"); }

static int ok(const cJSON *r) { return r && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "ok")); }

/* How many chats an answer to list_chats holds, or -1. */
static int chat_count(const cJSON *r) {
    const cJSON *list = cJSON_GetObjectItemCaseSensitive(result(r), "chats");
    return cJSON_IsArray(list) ? cJSON_GetArraySize(list) : -1;
}

/* The first event named `name` that was sent, parsed (the caller deletes it), or NULL. */
static cJSON *event(const char *name) {
    for (int i = 0; i < outbox_count; i++) {
        cJSON *o = cJSON_Parse(outbox[i]);
        const cJSON *evt = cJSON_GetObjectItemCaseSensitive(o, "evt");
        if (cJSON_IsString(evt) && !strcmp(evt->valuestring, name)) return o;
        cJSON_Delete(o);
    }
    return NULL;
}

static int account_id_of(const cJSON *object) {
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(object, "account"), "id");
    return cJSON_IsNumber(id) ? id->valueint : -1;
}

static void answer_first(int approved) {
    const ApprovalRequest *r = approval_queue_at(queue, 0);
    if (r) approval_queue_answer(queue, r->id, approved, NULL, 0);
    tick();
}

/* ---- the checks ------------------------------------------------------------- */

static void test_who_is_seen(AccountId work, AccountId closed) {
    int conn = open_client();
    cJSON *h = reply("h");
    const cJSON *r = result(h);
    const cJSON *accounts = cJSON_GetObjectItemCaseSensitive(r, "accounts");
    CHECK(ok(h) && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(r, "multi_account")), "hello says this tawk serves several accounts");
    CHECK(cJSON_IsArray(accounts) && cJSON_GetArraySize(accounts) == 2, "it lists the accounts open to agents, and not the one that is closed");
    const cJSON *def = cJSON_GetObjectItemCaseSensitive(r, "default_account");
    CHECK(cJSON_IsNumber(def) && def->valueint == ACCOUNT_ID_FIRST, "the primary account is the default");
    const cJSON *second = cJSON_GetArrayItem(accounts, 1);
    const cJSON *label = cJSON_GetObjectItemCaseSensitive(second, "label"), *access = cJSON_GetObjectItemCaseSensitive(second, "access");
    CHECK(cJSON_IsString(label) && !strcmp(label->valuestring, "work") && cJSON_IsString(access) && !strcmp(access->valuestring, "read"),
          "each account comes with its label and its own access level");
    cJSON_Delete(h);
    clear_outbox();

    say(conn, "{\"id\":\"l\",\"op\":\"list_accounts\"}");
    cJSON *l = reply("l");
    CHECK(ok(l) && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(result(l), "accounts")) == 2, "list_accounts gives the same two");
    cJSON_Delete(l);

    char line[160];
    snprintf(line, sizeof(line), "{\"id\":\"c\",\"op\":\"list_chats\",\"args\":{\"account\":%d}}", closed);
    say(conn, line);
    cJSON *c = reply("c");
    CHECK(c && !ok(c) && !strcmp(error_code(c), "not_found"), "naming an account closed to agents reads as naming one that does not exist");
    cJSON_Delete(c);
    say(conn, "{\"id\":\"n\",\"op\":\"list_chats\",\"args\":{\"account\":\"nobody\"}}");
    cJSON *n = reply("n");
    CHECK(n && !ok(n) && !strcmp(error_code(n), "not_found"), "and so does a label no account has");
    cJSON_Delete(n);
    (void)work;
    clear_outbox();
}

static void test_served_by_the_named_account(AccountId work) {
    int conn = open_client();
    clear_outbox();
    say(conn, "{\"id\":\"a\",\"op\":\"list_chats\"}");
    cJSON *a = reply("a");
    CHECK(ok(a) && chat_count(a) == 1, "a request that names no account is served by the default one");
    cJSON_Delete(a);

    char line[200];
    snprintf(line, sizeof(line), "{\"id\":\"b\",\"op\":\"list_chats\",\"args\":{\"account\":%d}}", work);
    say(conn, line);
    cJSON *b = reply("b");
    CHECK(ok(b) && chat_count(b) == 2, "one that names an account by id is served by it");
    cJSON_Delete(b);
    say(conn, "{\"id\":\"w\",\"op\":\"list_chats\",\"args\":{\"account\":\"Work\"}}");
    cJSON *w = reply("w");
    CHECK(ok(w) && chat_count(w) == 2, "or by its label, whatever its case");
    cJSON_Delete(w);

    /* The same contact is a chat of both accounts; a message is read from the one that is named. */
    say(conn, "{\"id\":\"r1\",\"op\":\"read_messages\",\"args\":{\"chat\":\"" MOM "\"}}");
    cJSON *r1 = reply("r1");
    CHECK(ok(r1) && strstr(outbox[outbox_count - 1], "from main") && !strstr(outbox[outbox_count - 1], "from work"),
          "the default account's chat with a contact holds its own messages");
    cJSON_Delete(r1);
    say(conn, "{\"id\":\"r2\",\"op\":\"read_messages\",\"args\":{\"chat\":\"" MOM "\",\"account\":\"work\"}}");
    cJSON *r2 = reply("r2");
    CHECK(ok(r2) && strstr(outbox[outbox_count - 1], "from work") && !strstr(outbox[outbox_count - 1], "from main"),
          "and the other account's chat with them holds the other's");
    cJSON_Delete(r2);
    clear_outbox();
}

static void test_each_access_level(void) {
    int conn = open_client();
    clear_outbox();
    World *main_world = &worlds[0], *work_world = &worlds[1];

    /* work is at read: nothing may be sent from it. */
    say(conn, "{\"id\":\"s1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"hi from work\",\"account\":\"work\"}}");
    cJSON *s1 = reply("s1");
    CHECK(s1 && !ok(s1) && !strcmp(error_code(s1), "not_allowed") && approval_queue_count(queue) == 0 && work_world->texts == 0,
          "an account at read refuses a send, and you are not asked");
    cJSON_Delete(s1);

    /* main follows the setting, which is send: the send waits for you and then goes out through main. */
    say(conn, "{\"id\":\"s2\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"hi from main\"}}");
    CHECK(approval_queue_count(queue) == 1, "an account at send asks you first");
    const ApprovalRequest *asked = approval_queue_at(queue, 0);
    CHECK(asked && asked->account == ACCOUNT_ID_FIRST && !strcmp(asked->account_label, "main") && !strcmp(asked->chat_name, "Mom"),
          "what you are asked says which account it is for");
    answer_first(1);
    cJSON *s2 = reply("s2");
    CHECK(ok(s2) && main_world->texts == 1 && work_world->texts == 0 && !strcmp(main_world->last_text, "hi from main"),
          "once approved it goes out through that account and no other");
    cJSON_Delete(s2);

    /* Raising work to send lets it send, through its own gateway. Another request is served in between. */
    account_roster_manager_set_agent_access(roster, work_world->id, ACCOUNT_AGENT_SEND);
    say(conn, "{\"id\":\"s3\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"hi from work\",\"account\":\"work\"}}");
    CHECK(approval_queue_count(queue) == 1, "with its level raised the same send waits for you");
    say(conn, "{\"id\":\"between\",\"op\":\"list_chats\"}");
    answer_first(1);
    cJSON *s3 = reply("s3");
    CHECK(ok(s3) && work_world->texts == 1 && main_world->texts == 1 && !strcmp(work_world->last_text, "hi from work"),
          "a send that waited goes out through the account it was asked of, whoever was served meanwhile");
    cJSON_Delete(s3);

    /* Closing an account while a send waits. */
    say(conn, "{\"id\":\"s4\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"too late\",\"account\":\"work\"}}");
    account_roster_manager_set_agent_access(roster, work_world->id, ACCOUNT_AGENT_OFF);
    answer_first(1);
    cJSON *s4 = reply("s4");
    CHECK(s4 && !ok(s4) && !strcmp(error_code(s4), "not_allowed") && work_world->texts == 1,
          "a send waiting on an account that is then closed to agents does not go out");
    cJSON_Delete(s4);
    account_roster_manager_set_agent_access(roster, work_world->id, ACCOUNT_AGENT_READ);
    clear_outbox();
}

/* A new message that names no account leaves from the number you chose for that contact. */
static void test_a_send_follows_the_contact(AccountId work, AccountId closed) {
    int conn = open_client();
    clear_outbox();
    World *main_world = &worlds[0], *work_world = &worlds[1], *closed_world = &worlds[2];
    int main_before = main_world->texts, work_before = work_world->texts;
    account_roster_manager_set_agent_access(roster, work, ACCOUNT_AGENT_SEND);

    account_roster_manager_set_send_account(roster, MOM, work);
    say(conn, "{\"id\":\"f1\",\"op\":\"send_message\",\"args\":{\"chat\":\"Mom\",\"text\":\"by her number\"}}");
    const ApprovalRequest *asked = approval_queue_at(queue, 0);
    CHECK(asked && asked->account == work && !strcmp(asked->account_label, "work"), "you are asked for the account the contact is sent to from");
    cJSON *waiting = event("approval");
    CHECK(waiting && account_id_of(waiting) == work, "and the client is told which one it waits on");
    cJSON_Delete(waiting);
    answer_first(1);
    cJSON *f1 = reply("f1");
    CHECK(ok(f1) && work_world->texts == work_before + 1 && main_world->texts == main_before && account_id_of(result(f1)) == work,
          "a send that names no account goes out through the contact's sending account, and says so");
    cJSON_Delete(f1);

    say(conn, "{\"id\":\"f2\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"named\",\"account\":\"main\"}}");
    answer_first(1);
    cJSON *f2 = reply("f2");
    CHECK(ok(f2) && main_world->texts == main_before + 1 && work_world->texts == work_before + 1, "naming an account still wins");
    cJSON_Delete(f2);

    /* Reading is not sending: the default account's chat is the one read. */
    say(conn, "{\"id\":\"f3\",\"op\":\"read_messages\",\"args\":{\"chat\":\"" MOM "\"}}");
    cJSON *f3 = reply("f3");
    CHECK(ok(f3) && strstr(outbox[outbox_count - 1], "from main"), "a read that names no account stays with the default one");
    cJSON_Delete(f3);

    /* The number chosen for her is closed to agents: nothing leaves from another one instead. */
    account_roster_manager_set_send_account(roster, MOM, closed);
    say(conn, "{\"id\":\"f4\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"wrong number\"}}");
    cJSON *f4 = reply("f4");
    CHECK(f4 && !ok(f4) && !strcmp(error_code(f4), "not_allowed") && approval_queue_count(queue) == 0 &&
          main_world->texts == main_before + 1 && work_world->texts == work_before + 1 && closed_world->texts == 0,
          "a contact sent to from a closed account is not sent to from another");
    cJSON_Delete(f4);
    say(conn, "{\"id\":\"f5\",\"op\":\"schedule_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"later\",\"when\":\"tomorrow 09:00\"}}");
    cJSON *f5 = reply("f5");
    CHECK(f5 && !ok(f5) && !strcmp(error_code(f5), "not_allowed") && approval_queue_count(queue) == 0, "nor is a message for later");
    cJSON_Delete(f5);

    /* A reply leaves from the account that holds the message it quotes, whatever was chosen for her. */
    account_roster_manager_set_send_account(roster, MOM, work);
    say(conn, "{\"id\":\"f7\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"answer\",\"reply_to\":\"M1\"}}");
    answer_first(1);
    cJSON *f7 = reply("f7");
    CHECK(ok(f7) && main_world->texts == main_before + 2 && work_world->texts == work_before + 1 && account_id_of(result(f7)) == ACCOUNT_ID_FIRST,
          "a reply goes out from the account the quoted message is in");
    cJSON_Delete(f7);
    account_roster_manager_set_send_account(roster, MOM, ACCOUNT_ID_NONE);
    main_before++;

    /* No number chosen, and only one account has the chat: that one sends. */
    say(conn, "{\"id\":\"f6\",\"op\":\"send_message\",\"args\":{\"chat\":\"" BOSS "\",\"text\":\"report\"}}");
    answer_first(1);
    cJSON *f6 = reply("f6");
    CHECK(ok(f6) && work_world->texts == work_before + 2 && main_world->texts == main_before + 1 && account_id_of(result(f6)) == work,
          "a contact only one account has a chat with is sent to from that account");
    cJSON_Delete(f6);

    account_roster_manager_set_agent_access(roster, work, ACCOUNT_AGENT_READ);
    clear_outbox();
}

/* A chat an agent may answer by itself in is switched on for one account, and stays off for the same person on another. */
static void test_self_approval_is_per_account(void) {
    World *main_world = &worlds[0], *work_world = &worlds[1];
    account_roster_manager_set_agent_access(roster, main_world->id, ACCOUNT_AGENT_ADMIN);
    account_roster_manager_set_agent_access(roster, work_world->id, ACCOUNT_AGENT_ADMIN);
    account_roster_manager_set_self_approval_chats(roster, work_world->id, "Mom");
    int conn = open_client();
    CHECK(strlen(admin_token) >= 64, "an account at admin is enough for the admin token to be written");
    char token[128], line[400];
    str_copy(token, sizeof(token), admin_token);
    clear_outbox();
    int main_sent = main_world->texts, work_sent = work_world->texts;

    say(conn, "{\"id\":\"m1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"by itself, from main\"}}");
    snprintf(line, sizeof(line), "{\"id\":\"am\",\"op\":\"approve\",\"args\":{\"id\":\"m1\",\"admin_token\":\"%s\"}}", token);
    say(conn, line);
    cJSON *am = reply("am");
    CHECK(am && !ok(am) && !strcmp(error_code(am), "not_allowed") && main_world->texts == main_sent && approval_queue_count(queue) == 1,
          "a chat switched on for another account is not one an agent may answer by itself in here, and the send waits for you");
    cJSON_Delete(am);
    answer_first(0);

    say(conn, "{\"id\":\"w1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"by itself, from work\",\"account\":\"work\"}}");
    /* The approval names no account: it is judged by the rules of the account the send was asked of. */
    snprintf(line, sizeof(line), "{\"id\":\"aw\",\"op\":\"approve\",\"args\":{\"id\":\"w1\",\"admin_token\":\"%s\"}}", token);
    say(conn, line);
    cJSON *aw = reply("aw"), *w1 = reply("w1");
    CHECK(ok(aw) && ok(w1) && work_world->texts == work_sent + 1 && main_world->texts == main_sent,
          "in the account it is switched on for, the agent's own answer sends it, through that account");
    cJSON_Delete(aw);
    cJSON_Delete(w1);
    AutomationEntry *log = NULL;
    int n = 0;
    automation_manager_recent(automation, 1, &log, &n);
    CHECK(n == 1 && log[0].outcome == AUTOMATION_OUTCOME_SELF_APPROVED && log[0].account == work_world->id, "and the log says which account it was");
    free(log);

    account_roster_manager_set_self_approval_chats(roster, work_world->id, "");
    account_roster_manager_set_agent_access(roster, main_world->id, ACCOUNT_AGENT_FOLLOW);
    account_roster_manager_set_agent_access(roster, work_world->id, ACCOUNT_AGENT_READ);
    tick();
    CHECK(!admin_token[0], "with no account at admin any more the token is taken away");
    char notice[256];
    while (automation_manager_take_notice(automation, notice, sizeof(notice))) { }
    clear_outbox();
}

static void test_events_say_whose(AccountId work, AccountId closed) {
    int conn = open_client();
    say(conn, "{\"id\":\"sub\",\"op\":\"subscribe\",\"args\":{\"chats\":\"all\"}}");
    clear_outbox();

    incoming(&worlds[1], "W9", BOSS, "meeting at 3");
    tick();
    cJSON *e = event("message");
    CHECK(e && account_id_of(e) == work, "a message that reaches an account is pushed marked with that account");
    cJSON_Delete(e);
    clear_outbox();

    /* Its unread count changed too, which is told once the counts are next looked at. */
    usleep(1100 * 1000);
    tick();
    e = event("chat");
    CHECK(e && account_id_of(e) == work, "an unread count that changes in another account than the default is told, marked with that account");
    cJSON_Delete(e);
    clear_outbox();

    incoming(&worlds[0], "M9", MOM, "supper?");
    tick();
    e = event("message");
    CHECK(e && account_id_of(e) == ACCOUNT_ID_FIRST, "and one for another account with that one");
    cJSON_Delete(e);
    clear_outbox();

    incoming(&worlds[2], "C9", MOM, "for no agent's eyes");
    tick();
    tick();
    e = event("message");
    CHECK(e == NULL, "a message to an account closed to agents is not pushed at all");
    cJSON_Delete(e);
    (void)closed;
    clear_outbox();
}

static void voice_note(World *w, const char *id, const char *jid) {
    Message m;
    message_init(&m);
    str_copy(m.id, sizeof(m.id), id);
    str_copy(m.chat_jid, sizeof(m.chat_jid), jid);
    str_copy(m.sender_jid, sizeof(m.sender_jid), jid);
    m.type = MESSAGE_TYPE_AUDIO;
    m.timestamp = 1790000600;
    w->messages->save(w->messages, &m);
    message_dispose(&m);
}

static int transcripts_in(const cJSON *r) {
    return cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(result(r), "transcripts"));
}

/* The same voice note reaches two accounts under one id (a shared group does
 * that). Its transcript is kept by the account the request names, and the
 * other account has none. Switching a chat off counts in every account. */
static void test_transcripts_are_per_account(AccountId work) {
    voice_note(&worlds[0], "VN", MOM);
    voice_note(&worlds[1], "VN", MOM);
    int conn = open_client();
    clear_outbox();
    say(conn, "{\"id\":\"s\",\"op\":\"set_transcript\",\"args\":{\"message_id\":\"VN\",\"language\":\"af\",\"text\":\"Hallo\"}}");
    cJSON *r = reply("s");
    CHECK(ok(r), "a transcript is kept by the default account");
    cJSON_Delete(r);
    char line[220];
    snprintf(line, sizeof(line), "{\"id\":\"g\",\"op\":\"get_transcript\",\"args\":{\"message_id\":\"VN\",\"account\":%d}}", work);
    say(conn, line);
    r = reply("g");
    CHECK(ok(r) && transcripts_in(r) == 0, "and is not seen from another account that has the same message");
    cJSON_Delete(r);
    say(conn, "{\"id\":\"d\",\"op\":\"get_transcript\",\"args\":{\"message_id\":\"VN\"}}");
    r = reply("d");
    CHECK(ok(r) && transcripts_in(r) == 1, "while its own account reads it back");
    cJSON_Delete(r);
    snprintf(line, sizeof(line), "{\"id\":\"w\",\"op\":\"set_transcript\",\"args\":{\"message_id\":\"VN\",\"text\":\"Hello\",\"account\":%d}}", work);
    say(conn, line);
    r = reply("w");
    CHECK(ok(r), "an account open to agents for reading may keep one too");
    cJSON_Delete(r);

    transcript_manager_set_transcribing(worlds[0].transcripts, MOM, 0);
    snprintf(line, sizeof(line), "{\"id\":\"o\",\"op\":\"set_transcript\",\"args\":{\"message_id\":\"VN\",\"language\":\"en\",\"text\":\"Hi\",\"account\":%d}}", work);
    say(conn, line);
    r = reply("o");
    CHECK(r && !strcmp(error_code(r), "transcripts_off"), "a chat switched off is switched off in every account");
    cJSON_Delete(r);
    transcript_manager_set_transcribing(worlds[0].transcripts, MOM, 1);
    clear_outbox();
}

static void set_integration(int enabled, const char *account) {
    Settings s = *settings_manager_current(settings_mgr);
    s.integration_enabled = enabled;
    str_copy(s.integration_account, sizeof(s.integration_account), account);
    settings_manager_apply(settings_mgr, &s);
    tick();
}

static int integration_client(void) {
    int conn = next_conn++;
    char line[400];
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_OPENED, conn, NULL };
    snprintf(line, sizeof(line), "{\"id\":\"h\",\"op\":\"hello\",\"args\":{\"client\":\"corvus-studio\",\"protocol\":1,\"origin\":\"integration\",\"token\":\"%s\"}}", integration_token);
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_LINE, conn, str_dup(line) };
    tick();
    return conn;
}

/* The integration is bound to one account ("private", a closed one here) and sees nothing else; no personal agent sees that one. */
static void test_integration_scope(AccountId work, AccountId closed) {
    set_integration(1, "private");
    CHECK(strlen(integration_token) >= 64, "the integration is switched on and has its token");
    /* even with agent access on for the bound account, a personal agent does not see it */
    account_roster_manager_set_agent_access(roster, closed, ACCOUNT_AGENT_ADMIN);

    int personal = open_client();
    cJSON *h = reply("h");
    const cJSON *accounts = cJSON_GetObjectItemCaseSensitive(result(h), "accounts");
    CHECK(ok(h) && cJSON_GetArraySize(accounts) == 2, "a personal agent still sees two accounts, not the integration's");
    for (int i = 0; i < cJSON_GetArraySize(accounts); i++) {
        const cJSON *label = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(accounts, i), "label");
        CHECK(cJSON_IsString(label) && strcmp(label->valuestring, "private") != 0, "the integration's account is not among them");
    }
    cJSON_Delete(h);
    clear_outbox();
    char line[300];
    snprintf(line, sizeof(line), "{\"id\":\"pa\",\"op\":\"list_chats\",\"args\":{\"account\":%d}}", closed);
    say(personal, line);
    cJSON *r = reply("pa");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "a personal agent naming the integration's account by id gets not_found");
    cJSON_Delete(r);
    say(personal, "{\"id\":\"pb\",\"op\":\"list_chats\",\"args\":{\"account\":\"private\"}}");
    r = reply("pb");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "and by label");
    cJSON_Delete(r);
    clear_outbox();

    int studio = integration_client();
    h = reply("h");
    accounts = cJSON_GetObjectItemCaseSensitive(result(h), "accounts");
    CHECK(ok(h) && cJSON_GetArraySize(accounts) == 1, "the integration's hello lists one account");
    const cJSON *label = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(accounts, 0), "label");
    const cJSON *def = cJSON_GetObjectItemCaseSensitive(result(h), "default_account");
    CHECK(cJSON_IsString(label) && !strcmp(label->valuestring, "private") && cJSON_IsNumber(def) && def->valueint == closed, "its own, which is also the default");
    cJSON_Delete(h);
    clear_outbox();

    say(studio, "{\"id\":\"la\",\"op\":\"list_accounts\"}");
    r = reply("la");
    CHECK(ok(r) && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(result(r), "accounts")) == 1, "list_accounts gives that one only");
    cJSON_Delete(r);
    say(studio, "{\"id\":\"lc\",\"op\":\"list_chats\"}");
    r = reply("lc");
    CHECK(ok(r) && chat_count(r) == 1, "list_chats with no account is the integration's account, with its one chat");
    cJSON_Delete(r);
    say(studio, "{\"id\":\"rm\",\"op\":\"read_messages\",\"args\":{\"chat\":\"Boss\"}}");
    r = reply("rm");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "a chat that exists only in another account is not found");
    cJSON_Delete(r);
    snprintf(line, sizeof(line), "{\"id\":\"rw\",\"op\":\"read_messages\",\"args\":{\"chat\":\"Boss\",\"account\":%d}}", work);
    say(studio, line);
    r = reply("rw");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "naming the work account for a read answers not_found");
    cJSON_Delete(r);
    snprintf(line, sizeof(line), "{\"id\":\"rf\",\"op\":\"list_chats\",\"args\":{\"account\":%d}}", ACCOUNT_ID_FIRST);
    say(studio, line);
    r = reply("rf");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "and the first account too, by id");
    cJSON_Delete(r);
    say(studio, "{\"id\":\"rl\",\"op\":\"list_chats\",\"args\":{\"account\":\"work\"}}");
    r = reply("rl");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found"), "and by label");
    cJSON_Delete(r);
    int before = worlds[1].texts;
    snprintf(line, sizeof(line), "{\"id\":\"sw\",\"op\":\"send_message\",\"args\":{\"chat\":\"Boss\",\"text\":\"hello\",\"account\":%d}}", work);
    say(studio, line);
    r = reply("sw");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_found") && worlds[1].texts == before, "a write on another account answers not_found and sends nothing");
    cJSON_Delete(r);
    clear_outbox();

    /* events: the integration hears of its own account only, and nobody else hears of it */
    say(studio, "{\"id\":\"sub\",\"op\":\"subscribe\",\"args\":{\"chats\":\"all\"}}");
    say(personal, "{\"id\":\"sub2\",\"op\":\"subscribe\",\"args\":{\"chats\":\"all\"}}");
    clear_outbox();
    incoming(&worlds[1], "W77", BOSS, "for work only");
    incoming(&worlds[0], "M77", MOM, "for main only");
    incoming(&worlds[2], "S77", MOM, "for the studio");
    tick();
    usleep(1100 * 1000);
    tick();
    int studio_got_own = 0, studio_got_other = 0, personal_got_studio = 0, personal_got_other = 0;
    for (int i = 0; i < outbox_count; i++) {
        cJSON *o = cJSON_Parse(outbox[i]);
        if (cJSON_GetObjectItemCaseSensitive(o, "evt") && account_id_of(o) != -1) {
            int account = account_id_of(o);
            if (outbox_conn[i] == studio) { if (account == closed) studio_got_own++; else studio_got_other++; }
            if (outbox_conn[i] == personal) { if (account == closed) personal_got_studio++; else personal_got_other++; }
        }
        cJSON_Delete(o);
    }
    CHECK(studio_got_own >= 1, "the integration is told of a message to its own account");
    CHECK(studio_got_other == 0, "and of nothing that happens in the work or the main account, messages and unread counts included");
    CHECK(personal_got_other >= 2, "a personal agent still hears of the work and main accounts");
    CHECK(personal_got_studio == 0, "and never of the integration's account");
    clear_outbox();

    set_integration(0, "");
    account_roster_manager_set_agent_access(roster, closed, ACCOUNT_AGENT_OFF);
}

/* The bound account is found by its label as the owner typed it: any case and stray spaces, never a prefix, never an empty label. */
static int personal_sees_accounts(void) {
    int personal = open_client();
    cJSON *h = reply("h");
    int n = ok(h) ? cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(result(h), "accounts")) : -1;
    cJSON_Delete(h);
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_CLOSED, personal, NULL };
    tick();
    clear_outbox();
    return n;
}

static void test_integration_binding(AccountId closed) {
    account_roster_manager_set_agent_access(roster, closed, ACCOUNT_AGENT_ADMIN);
    set_integration(1, "PRIVATE");
    CHECK(personal_sees_accounts() == 2, "a setting in another case still binds the account, so a personal agent does not see it");
    set_integration(1, "  private ");
    CHECK(personal_sees_accounts() == 2, "and so do spaces around it");
    CHECK(account_roster_manager_rename(roster, closed, "other") != 0, "the bound account cannot be renamed, so its label cannot drift out of the setting");
    CHECK(personal_sees_accounts() == 2, "and it stays out of a personal agent's sight");
    set_integration(1, "priv");
    CHECK(personal_sees_accounts() == 3, "a prefix of the label binds nothing");
    set_integration(1, "private2");
    CHECK(personal_sees_accounts() == 3, "nor does a longer label");
    set_integration(1, "");
    CHECK(personal_sees_accounts() == 3 && !automation_manager_integration_enabled(automation), "an empty label binds nothing and the integration stays off");
    set_integration(0, "");
    account_roster_manager_set_agent_access(roster, closed, ACCOUNT_AGENT_OFF);
}

/* Unattended sends: text and links to a number that has written go out with no approval; everything else asks. */
static void test_integration_send(AccountId closed) {
    set_integration(1, "private");
    World *w = &worlds[2];
    add_chat(w, "27820000077@s.whatsapp.net", "Quiet");       /* a chat nobody has written in */
    int studio = integration_client();
    clear_outbox();
    int before = w->texts;
    say(studio, "{\"id\":\"u1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"Thanks, we will reply tomorrow\"}}");
    cJSON *r = reply("u1");
    CHECK(ok(r) && w->texts == before + 1, "a text to a number that has written is sent at once");
    CHECK(approval_queue_count(queue) == 0, "with no approval request");
    cJSON_Delete(r);
    AutomationEntry *rows = NULL;
    int n = 0;
    automation_manager_recent(automation, 1, &rows, &n);
    CHECK(n == 1 && rows[0].origin == CONTROL_ORIGIN_INTEGRATION && rows[0].outcome == AUTOMATION_OUTCOME_DONE && !strcmp(rows[0].op, "send_message"), "and logged done, origin integration");
    free(rows);
    clear_outbox();

    say(studio, "{\"id\":\"u2\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"Your preview: https://example.com/p/1\"}}");
    r = reply("u2");
    CHECK(ok(r) && w->texts == before + 2 && approval_queue_count(queue) == 0, "a link goes out unattended too");
    cJSON_Delete(r);
    clear_outbox();

    say(studio, "{\"id\":\"u3\",\"op\":\"send_message\",\"args\":{\"chat\":\"Quiet\",\"text\":\"hello?\"}}");
    CHECK(approval_queue_count(queue) == 1 && w->texts == before + 2, "a chat that never wrote to the account waits for you");
    const ApprovalRequest *card = approval_queue_at(queue, 0);
    CHECK(card && card->origin == CONTROL_ORIGIN_INTEGRATION && !strcmp(card->client, "corvus-studio") && card->account == closed && !strcmp(card->account_label, "private"),
          "the approval card names the integration, its client and its account");
    cJSON *waiting = event("approval");
    CHECK(waiting != NULL, "and the integration is told it is waiting");
    cJSON_Delete(waiting);
    answer_first(0);
    r = reply("u3");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "declined") && w->texts == before + 2, "when you decline, the integration is told declined and nothing is sent");
    cJSON_Delete(r);
    clear_outbox();

    /* nobody answers: after the window the integration is told timed_out, the card is withdrawn and nothing is sent */
    say(studio, "{\"id\":\"u3t\",\"op\":\"send_message\",\"args\":{\"chat\":\"Quiet\",\"text\":\"anyone?\"}}");
    CHECK(approval_queue_count(queue) == 1, "a send that asks waits for you");
    clear_outbox();
    control_writes_tick(server, clock_now_ms() + 6 * 60 * 1000);
    r = reply("u3t");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "timed_out") && w->texts == before + 2 && approval_queue_count(queue) == 0,
          "when nobody answers in time, the integration is told timed_out and nothing is sent");
    cJSON_Delete(r);
    clear_outbox();

    say(studio, "{\"id\":\"u4\",\"op\":\"send_message\",\"args\":{\"chat\":\"27829999999\",\"text\":\"hi\"}}");
    CHECK(approval_queue_count(queue) == 1 && w->texts == before + 2, "a number with no chat at all waits for you");
    answer_first(0);
    clear_outbox();

    say(studio, "{\"id\":\"uf\",\"op\":\"send_file\",\"args\":{\"chat\":\"" MOM "\",\"path\":\"/etc/hosts\"}}");
    r = reply("uf");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_allowed") && approval_queue_count(queue) == 0 && w->texts == before + 2, "a file is refused outright: it is never sent, asked or unattended");
    cJSON_Delete(r);
    clear_outbox();

    add_chat(w, "27829999999@s.whatsapp.net", "27829999999");
    incoming(w, "N1", "27829999999@s.whatsapp.net", "hello, are you open?");
    tick();
    clear_outbox();
    say(studio, "{\"id\":\"un\",\"op\":\"send_message\",\"args\":{\"chat\":\"27829999999@s.whatsapp.net\",\"text\":\"Yes, we are\"}}");
    r = reply("un");
    CHECK(ok(r) && approval_queue_count(queue) == 0 && w->texts == before + 3, "the same number, once it has written to the account, is answered unattended");
    cJSON_Delete(r);
    clear_outbox();

    char big[5200];
    memset(big, 'a', sizeof(big));
    big[5000] = '\0';
    char line[5600];
    snprintf(line, sizeof(line), "{\"id\":\"u5\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"%s\"}}", big);
    say(studio, line);
    CHECK(approval_queue_count(queue) == 1 && w->texts == before + 3, "a 5000-byte text waits for you");
    answer_first(0);
    clear_outbox();

    /* the caps: a limit of two a minute */
    Settings s = *settings_manager_current(settings_mgr);
    s.integration_per_minute = 2;
    settings_manager_apply(settings_mgr, &s);
    int sent_before_cap = w->texts;
    int went = 0;
    cJSON *last = NULL;
    for (int k = 0; k < 4; k++) {
        char id[8];
        snprintf(id, sizeof(id), "c%d", k);
        snprintf(line, sizeof(line), "{\"id\":\"%s\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"again\"}}", id);
        say(studio, line);
        cJSON_Delete(last);
        last = reply(id);
        if (ok(last)) went++;
    }
    CHECK(went == 2 && w->texts == sent_before_cap + 2, "with two a minute allowed, only two more go out");
    CHECK(last && !ok(last) && !strcmp(error_code(last), "rate_limited") && cJSON_GetObjectItemCaseSensitive(
          cJSON_GetObjectItemCaseSensitive(last, "error"), "retry_after") != NULL, "the next is rate_limited with a retry_after");
    cJSON_Delete(last);
    clear_outbox();
    s.integration_per_minute = 10;
    settings_manager_apply(settings_mgr, &s);

    set_integration(0, "");
}

/* A send with a client_ref goes out once: a repeat gets the first id back, with duplicate:true, and sends nothing. */
static void test_integration_client_ref(AccountId closed) {
    (void)closed;
    set_integration(1, "private");
    World *w = &worlds[2];
    int studio = integration_client();
    clear_outbox();
    int before = w->texts;
    say(studio, "{\"id\":\"r1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"order 1 is ready\",\"client_ref\":\"out-1\"}}");
    cJSON *a = reply("r1");
    cJSON *ida = a ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(a, "result"), "id") : NULL;
    CHECK(ok(a) && w->texts == before + 1 && cJSON_IsString(ida), "a send with a client_ref goes out and returns its id");
    char first[128] = "";
    if (cJSON_IsString(ida)) str_copy(first, sizeof(first), ida->valuestring);
    cJSON_Delete(a);
    clear_outbox();
    say(studio, "{\"id\":\"r2\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"order 1 is ready\",\"client_ref\":\"out-1\"}}");
    cJSON *b = reply("r2");
    cJSON *res = b ? cJSON_GetObjectItemCaseSensitive(b, "result") : NULL;
    cJSON *idb = res ? cJSON_GetObjectItemCaseSensitive(res, "id") : NULL;
    cJSON *dup = res ? cJSON_GetObjectItemCaseSensitive(res, "duplicate") : NULL;
    CHECK(ok(b) && w->texts == before + 1, "the same client_ref sends nothing again");
    CHECK(cJSON_IsString(idb) && !strcmp(idb->valuestring, first) && first[0], "and returns the first message's id");
    CHECK(cJSON_IsTrue(dup), "marked duplicate:true");
    cJSON_Delete(b);
    clear_outbox();
    say(studio, "{\"id\":\"r3\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"order 2 is ready\",\"client_ref\":\"out-2\"}}");
    cJSON *c = reply("r3");
    CHECK(ok(c) && w->texts == before + 2, "a new client_ref is sent");
    cJSON_Delete(c);
    clear_outbox();
    char longref[100];
    memset(longref, 'x', 65);
    longref[65] = '\0';
    char line[400];
    snprintf(line, sizeof(line), "{\"id\":\"r4\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"hi\",\"client_ref\":\"%s\"}}", longref);
    say(studio, line);
    cJSON *d = reply("r4");
    CHECK(d && !ok(d) && !strcmp(error_code(d), "bad_request") && w->texts == before + 2, "a client_ref over 64 bytes is refused");
    cJSON_Delete(d);
    clear_outbox();
    say(studio, "{\"id\":\"r5\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"hi\",\"client_ref\":\"\"}}");
    d = reply("r5");
    CHECK(d && !ok(d) && !strcmp(error_code(d), "bad_request"), "and an empty one");
    cJSON_Delete(d);
    clear_outbox();
    inbox[inbox_count++] = (ControlInbound){ CONTROL_INBOUND_CLOSED, studio, NULL };
    tick();
    set_integration(0, "");
}

/* The kill switch: turning the integration off drops its session, declines what it had waiting and removes its token. */
static void test_integration_killswitch(void) {
    set_integration(1, "private");
    World *w = &worlds[2];
    add_chat(w, "27820000088@s.whatsapp.net", "Silent");
    tick();      /* nobody has written here: a send waits for you */
    int studio = integration_client();
    clear_outbox();
    int before = w->texts;
    say(studio, "{\"id\":\"k1\",\"op\":\"send_message\",\"args\":{\"chat\":\"27820000088@s.whatsapp.net\",\"text\":\"hello?\"}}");
    CHECK(approval_queue_count(queue) == 1 && automation_manager_status(automation)->integration_sessions == 1, "a send waits for you and the integration is connected");
    CHECK(strlen(integration_token) >= 64, "and its token exists");
    clear_outbox();
    set_integration(0, "");
    cJSON *r = reply("k1");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "declined"), "switching it off declines the waiting request");
    cJSON_Delete(r);
    CHECK(approval_queue_count(queue) == 0 && w->texts == before, "its card is withdrawn and nothing was sent");
    CHECK(automation_manager_status(automation)->integration_sessions == 0, "the session is dropped at once");
    CHECK(integration_token[0] == '\0', "and the token is gone");
    AutomationEntry *rows = NULL;
    int n = 0;
    automation_manager_recent(automation, 3, &rows, &n);
    int declined = 0;
    for (int i = 0; i < n; i++) if (rows[i].origin == CONTROL_ORIGIN_INTEGRATION && rows[i].outcome == AUTOMATION_OUTCOME_DECLINED) declined++;
    free(rows);
    CHECK(declined == 1, "the declined request is logged");
    clear_outbox();
}

/* One send from the integration: "ok", or the scope of the cap that refused it ("minute", "hour", "day"), or the error code. */
static const char *integration_send(int conn, const char *id, char *out, size_t size) {
    char line[300];
    snprintf(line, sizeof(line), "{\"id\":\"%s\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"cap test\"}}", id);
    say(conn, line);
    cJSON *r = reply(id);
    out[0] = '\0';
    if (ok(r)) str_copy(out, size, "ok");
    else if (r) {
        const cJSON *scope = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "error"), "scope");
        str_copy(out, size, cJSON_IsString(scope) ? scope->valuestring : error_code(r));
        const cJSON *retry = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "error"), "retry_after");
        if (!cJSON_IsNumber(retry) && !strcmp(error_code(r), "rate_limited")) str_copy(out, size, "no retry_after");
    }
    cJSON_Delete(r);
    clear_outbox();
    return out;
}

/* Each cap refuses with its own scope, and a refusal never turns into a question for you. */
static void test_integration_caps(void) {
    char got[32];
    set_integration(1, "private");
    int studio = integration_client();
    clear_outbox();
    Settings s = *settings_manager_current(settings_mgr);

    /* the minute: counted again from the log when switched on, so a limit of one is already used up */
    s.integration_per_minute = 1;
    settings_manager_apply(settings_mgr, &s);
    set_integration(0, "private");
    set_integration(1, "private");
    studio = integration_client();
    CHECK(!strcmp(integration_send(studio, "m1", got, sizeof(got)), "minute"), "a send past the minute cap answers rate_limited with scope minute");
    CHECK(approval_queue_count(queue) == 0, "and asks nobody");

    /* the hour */
    s.integration_per_minute = 60;
    s.integration_per_hour = 240;
    settings_manager_apply(settings_mgr, &s);
    set_integration(0, "private");
    set_integration(1, "private");
    studio = integration_client();
    int64_t *times = malloc(sizeof(int64_t) * 6000);
    int64_t now_s = (int64_t)time(NULL);
    int sent = 0;
    /* how many DONE sends the log holds in the last hour = what the caps start with */
    int in_log = times ? test_log->times_since(test_log, CONTROL_ORIGIN_INTEGRATION, "corvus-studio", "send_message", AUTOMATION_OUTCOME_DONE, now_s - 3600, times, 6000) : 0;
    free(times);
    s.integration_per_hour = in_log + 1;
    settings_manager_apply(settings_mgr, &s);
    set_integration(0, "private");
    set_integration(1, "private");
    studio = integration_client();
    CHECK(!strcmp(integration_send(studio, "h1", got, sizeof(got)), "ok"), "one more fits in the hour");
    sent++;
    CHECK(!strcmp(integration_send(studio, "h2", got, sizeof(got)), "hour") && approval_queue_count(queue) == 0, "the next answers scope hour, and asks nobody");

    /* the day */
    s.integration_per_hour = 240;
    s.integration_per_day = in_log + sent + 1;
    settings_manager_apply(settings_mgr, &s);
    set_integration(0, "private");
    set_integration(1, "private");
    studio = integration_client();
    CHECK(!strcmp(integration_send(studio, "d1", got, sizeof(got)), "ok"), "one more fits in the day");
    CHECK(!strcmp(integration_send(studio, "d2", got, sizeof(got)), "day") && approval_queue_count(queue) == 0, "the next answers scope day, and asks nobody");

    s.integration_per_minute = 10;
    s.integration_per_hour = 120;
    s.integration_per_day = 800;
    settings_manager_apply(settings_mgr, &s);
    set_integration(0, "");
}

/* Owner notices: with them on, an agent on main may send a plain message to the
 * owner's own number (work's, here) without asking, and nothing else changes. */
static void test_owner_notices(AccountId work) {
    int conn = open_client();
    incoming(&worlds[0], "L1", WORK_NUMBER, "hello from my own number");     /* main has a chat with you: not a first message */
    tick();
    Settings s = *settings_manager_current(settings_mgr);
    snprintf(s.owner_chat, sizeof(s.owner_chat), "%d", work);
    s.owner_notices = 0;
    settings_manager_apply(settings_mgr, &s);

    int before = worlds[0].texts;
    say(conn, "{\"id\":\"n1\",\"op\":\"send_message\",\"args\":{\"chat\":\"" WORK_NUMBER "\",\"text\":\"WhatsApp opened 30 times since 06:00.\"}}");
    CHECK(approval_queue_count(queue) == 1 && worlds[0].texts == before, "with owner notices off, main's message to your own number waits for you");
    answer_first(0);

    s.owner_notices = 1;
    settings_manager_apply(settings_mgr, &s);
    say(conn, "{\"id\":\"n2\",\"op\":\"send_message\",\"args\":{\"chat\":\"" WORK_NUMBER "\",\"text\":\"WhatsApp opened 31 times since 06:00.\"}}");
    cJSON *r = reply("n2");
    CHECK(ok(r) && approval_queue_count(queue) == 0 && worlds[0].texts == before + 1 && !strcmp(worlds[0].last_text, "WhatsApp opened 31 times since 06:00."),
          "on, it goes out from main at once, as written, with nothing waiting");
    cJSON_Delete(r);

    say(conn, "{\"id\":\"n3\",\"op\":\"send_message\",\"args\":{\"chat\":\"" MOM "\",\"text\":\"On my way\"}}");
    CHECK(approval_queue_count(queue) == 1 && worlds[0].texts == before + 1, "a message from main to anyone else still waits for you");
    answer_first(0);

    s.owner_notices = 0;
    s.owner_chat[0] = '\0';
    settings_manager_apply(settings_mgr, &s);
    clear_outbox();
}

static void put_file(const char *path, const char *body) {
    FILE *f = fopen(path, "w");
    if (f) { fputs(body, f); fclose(f); }
}

/* Owner photos: with the setting on (it ships on), a photo from main to the owner's own number goes out
 * unasked, with the disclaimer and a log line that says so; everything else still waits for you. */
static void test_owner_photos(AccountId work) {
    char dir[] = "/tmp/tawk-owner-photo-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(0, "a folder for the test files"); return; }
    char photo[600], doc[600], video[600], voice[600], line[1500];
    snprintf(photo, sizeof(photo), "%s/me.png", dir);
    snprintf(doc, sizeof(doc), "%s/report.pdf", dir);
    snprintf(video, sizeof(video), "%s/clip.mp4", dir);
    snprintf(voice, sizeof(voice), "%s/note.ogg", dir);
    put_file(photo, "not really a png");
    put_file(doc, "%PDF-1.4 hello");
    put_file(video, "not really a video");
    put_file(voice, "not really audio");
    char media[700];
    snprintf(media, sizeof(media), "%s/media", dir);

    Settings s = *settings_manager_current(settings_mgr);
    Settings saved = s;
    snprintf(s.owner_chat, sizeof(s.owner_chat), "%d", work);
    snprintf(s.media_dir, sizeof(s.media_dir), "%s", media);
    s.owner_notices = 0;
    CHECK(s.owner_photos == 1, "the photo setting ships on");
    s.automation_disclaimer = 1;
    str_copy(s.automation_disclaimer_text, sizeof(s.automation_disclaimer_text), "Sent by my AI assistant");
    settings_manager_apply(settings_mgr, &s);

    int conn = open_client();
    clear_outbox();
    int files = worlds[0].files;
    cJSON *r;

    snprintf(line, sizeof(line), "{\"id\":\"p1\",\"op\":\"send_file\",\"args\":{\"chat\":\"" WORK_NUMBER "\",\"file\":\"%s\",\"caption\":\"Here you go\"}}", photo);
    say(conn, line);
    r = reply("p1");
    CHECK(ok(r) && approval_queue_count(queue) == 0 && worlds[0].files == files + 1 && !strcmp(worlds[0].last_file, "me.png"),
          "a photo from main to your own number goes out at once, nothing waiting");
    CHECK(!strncmp(worlds[0].last_caption, "Here you go", 11) && strstr(worlds[0].last_caption, "Sent by my AI assistant"),
          "with its caption and the AI disclaimer under it");
    cJSON_Delete(r);
    AutomationEntry *log = NULL;
    int n = 0;
    automation_manager_recent(automation, 1, &log, &n);
    CHECK(n == 1 && log[0].outcome == AUTOMATION_OUTCOME_OWNER_PHOTO && !strcmp(log[0].op, "send_file"),
          "and the automation log says it was sent without asking");
    free(log);

    const char *paths[3] = { doc, video, voice };
    for (int i = 0; i < 3; i++) {
        snprintf(line, sizeof(line), "{\"id\":\"q%d\",\"op\":\"send_file\",\"args\":{\"chat\":\"" WORK_NUMBER "\",\"file\":\"%s\"}}", i, paths[i]);
        say(conn, line);
        CHECK(approval_queue_count(queue) == 1 && worlds[0].files == files + 1, "a document, a video and audio to your own number still wait for you");
        answer_first(0);
    }
    snprintf(line, sizeof(line), "{\"id\":\"p2\",\"op\":\"send_file\",\"args\":{\"chat\":\"" MOM "\",\"file\":\"%s\"}}", photo);
    say(conn, line);
    CHECK(approval_queue_count(queue) == 1 && worlds[0].files == files + 1, "a photo to anyone else waits for you");
    answer_first(0);
    snprintf(line, sizeof(line), "{\"id\":\"p3\",\"op\":\"send_file\",\"args\":{\"chat\":\"" MOM "\",\"file\":\"%s\",\"account\":\"work\"}}", photo);
    account_roster_manager_set_agent_access(roster, work, ACCOUNT_AGENT_SEND);
    say(conn, line);
    CHECK(approval_queue_count(queue) == 1 && worlds[1].files == 0, "and a photo from any other account waits for you");
    answer_first(0);
    account_roster_manager_set_agent_access(roster, work, ACCOUNT_AGENT_READ);

    s.owner_photos = 0;
    settings_manager_apply(settings_mgr, &s);
    snprintf(line, sizeof(line), "{\"id\":\"p4\",\"op\":\"send_file\",\"args\":{\"chat\":\"" WORK_NUMBER "\",\"file\":\"%s\"}}", photo);
    say(conn, line);
    CHECK(approval_queue_count(queue) == 1 && worlds[0].files == files + 1, "with the setting off, the photo waits for you");
    answer_first(0);
    s.owner_photos = 1;
    s.owner_chat[0] = '\0';
    settings_manager_apply(settings_mgr, &s);
    say(conn, line);
    CHECK(approval_queue_count(queue) == 1 && worlds[0].files == files + 1, "and while no account is named as yours, nothing goes unasked");
    answer_first(0);

    /* Nothing over the socket can switch it, off or on. */
    say(conn, "{\"id\":\"p5\",\"op\":\"set_setting\",\"args\":{\"section\":\"automation\",\"key\":\"owner_photos\",\"value\":\"off\"}}");
    r = reply("p5");
    CHECK(r && !ok(r) && !strcmp(error_code(r), "not_allowed") && approval_queue_count(queue) == 0 && settings_manager_current(settings_mgr)->owner_photos,
          "no control operation can change the photo setting");
    cJSON_Delete(r);

    settings_manager_apply(settings_mgr, &saved);
    char cmd[700];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    if (system(cmd) != 0) fprintf(stderr, "could not remove %s\n", dir);
    clear_outbox();
}

static void test_no_account_open(void) {
    Account all[ACCOUNT_MAX];
    int n = account_roster_manager_list(roster, all, ACCOUNT_MAX);
    for (int i = 0; i < n; i++) account_roster_manager_set_agent_access(roster, all[i].id, ACCOUNT_AGENT_OFF);
    int conn = open_client();
    cJSON *h = reply("h");
    const cJSON *r = result(h);
    const cJSON *jid = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(r, "account"), "jid");
    CHECK(ok(h) && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(r, "accounts")) == 0, "with every account closed an agent is greeted with an empty list");
    CHECK(cJSON_IsString(jid) && jid->valuestring[0] == '\0', "and is told nobody's number");
    cJSON_Delete(h);
    clear_outbox();
    say(conn, "{\"id\":\"x\",\"op\":\"list_chats\"}");
    cJSON *x = reply("x");
    CHECK(x && !ok(x) && !strcmp(error_code(x), "not_allowed"), "and nothing can be read");
    cJSON_Delete(x);
    clear_outbox();
}

int main(void) {
    char dir[] = "/tmp/tawk-accounts-ctl-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    char db_path[600], config[600];
    snprintf(db_path, sizeof(db_path), "%s/tawk.db", dir);
    snprintf(config, sizeof(config), "%s/config.ini", dir);
    sqlite3 *db = sqlite_database_open(db_path, NULL);
    if (!db) return 1;

    ISettingsStore *store = ini_settings_store_create(config);
    IThemeRepository *themes = json_theme_repository_create("themes", dir);
    settings_mgr = settings_manager_create(store, themes);
    settings_manager_load(settings_mgr);
    Settings s = *settings_manager_current(settings_mgr);
    s.control_socket = 1;
    s.automation_rate = 60;
    str_copy(s.automation_access, sizeof(s.automation_access), "send");      /* what the first account follows */
    settings_manager_apply(settings_mgr, &s);

    IAccountStore *account_store = sqlite_account_store_create(db);
    IChatPrefsStore *prefs = sqlite_chat_prefs_store_create(db);
    shared_prefs = prefs;
    AccountRosterManagerDeps roster_deps = { account_store, prefs, settings_manager_current(settings_mgr)->integration_account };
    roster = account_roster_manager_create(&roster_deps);
    AccountId work = ACCOUNT_ID_NONE, closed = ACCOUNT_ID_NONE;
    account_roster_manager_add(roster, "work", 1, &work);
    account_roster_manager_add(roster, "private", 1, &closed);
    account_roster_manager_set_agent_access(roster, work, ACCOUNT_AGENT_READ);      /* private stays off */

    IChatExporter *exporter = text_chat_exporter_create();
    make_world(&worlds[0], db, ACCOUNT_ID_FIRST, exporter, "27830000000@s.whatsapp.net");
    make_world(&worlds[1], db, work, exporter, "27830000001@s.whatsapp.net");
    make_world(&worlds[2], db, closed, exporter, "27830000002@s.whatsapp.net");
    add_chat(&worlds[0], MOM, "Mom");
    add_chat(&worlds[1], MOM, "Mom");
    add_chat(&worlds[1], BOSS, "Boss");
    add_chat(&worlds[2], MOM, "Mom");
    incoming(&worlds[0], "M1", MOM, "from main");
    incoming(&worlds[1], "W1", MOM, "from work");

    IAutomationLog *log = sqlite_automation_log_create(db);
    test_log = log;
    AutomationManagerDeps automation_deps = { log, settings_manager_current(settings_mgr), &admin_tokens, NULL, &integration_tokens, sqlite_integration_sends_create(db), NULL };
    automation = automation_manager_create(&automation_deps);
    queue = approval_queue_create();
    ISentIdLog *sent_ids = sqlite_sent_id_log_create(db);
    OwnerChatManagerDeps owner_deps = { sent_ids, settings_manager_current(settings_mgr) };
    owner = owner_chat_manager_create(&owner_deps);
    /* The server looks for its socket file now and then; an ordinary file stands in for it. */
    char socket_path[600];
    snprintf(socket_path, sizeof(socket_path), "%s/control.sock", dir);
    FILE *stand_in = fopen(socket_path, "w");
    if (stand_in) fclose(stand_in);
    ControlServerDeps control_deps = { &transport, approval_queue_prompt(queue), worlds[0].messaging, NULL, worlds[0].scheduling, NULL,
                                       automation, settings_mgr, NULL, NULL, NULL, "test", socket_path, &directory, roster,
                                       worlds[0].transcripts, NULL, NULL, NULL, owner, NULL };
    server = control_server_create(&control_deps);
    tick();
    tick();
    clear_outbox();

    test_who_is_seen(work, closed);
    test_served_by_the_named_account(work);
    test_each_access_level();
    test_a_send_follows_the_contact(work, closed);
    test_self_approval_is_per_account();
    test_events_say_whose(work, closed);
    test_transcripts_are_per_account(work);
    test_integration_scope(work, closed);
    test_integration_binding(closed);
    test_integration_send(closed);
    test_integration_client_ref(closed);
    test_integration_killswitch();
    test_integration_caps();
    test_owner_notices(work);
    test_owner_photos(work);
    test_no_account_open();

    control_server_destroy(server);
    owner_chat_manager_destroy(owner);
    sent_ids->destroy(sent_ids);
    approval_queue_destroy(queue);
    automation_manager_destroy(automation);
    for (int i = 0; i < WORLD; i++) {
        World *w = &worlds[i];
        messaging_manager_destroy(w->messaging);
        scheduling_manager_destroy(w->scheduling);
        transcript_manager_destroy(w->transcripts);
        w->transcript_store->destroy(w->transcript_store);
        event_queue_destroy(w->events);
        w->scheduled->destroy(w->scheduled);
        w->receipts->destroy(w->receipts);
        w->reactions->destroy(w->reactions);
        w->aliases->destroy(w->aliases);
        w->contacts->destroy(w->contacts);
        w->chats->destroy(w->chats);
        w->messages->destroy(w->messages);
    }
    clear_outbox();
    log->destroy(log);
    exporter->destroy(exporter);
    account_roster_manager_destroy(roster);
    prefs->destroy(prefs);
    account_store->destroy(account_store);
    sqlite_database_close(db);
    settings_manager_destroy(settings_mgr);
    themes->destroy(themes);
    store->destroy(store);
    char cmd[80];
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    if (system(cmd) != 0) fprintf(stderr, "could not remove %s\n", dir);
    if (failures == 0) printf("ok: agents see only the accounts open to them, each request is served by the account it names under that account's own access, and events say whose they are\n");
    return failures != 0;
}
