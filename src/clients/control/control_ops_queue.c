/* The human relay: the requests waiting for you, shown to a client that
 * carries them to your phone (queue_subscribe), and your decision made there
 * (decide). Both need the relay token, and a decision needs the relay token, a secret of its own that no
 * agent holds, and counts as you deciding in tawk: it is never a
 * self-approval, so the hourly allowance does not apply to it. */
#include "control_server_state.h"
#include "utilities/clock_util.h"
#include "utilities/log.h"
#include "utilities/str_util.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

/* A moment of the monotonic clock as seconds since the epoch. */
static double epoch_of(int64_t at_ms) {
    return (double)time(NULL) - (double)(clock_now_ms() - at_ms) / 1000.0;
}

/* Whether the client may see requests made of that account. */
static int account_usable(ControlServer *s, AccountId id) {
    if (id == ACCOUNT_ID_NONE) return 1;
    for (int i = 0; i < control_account_count(s); i++) if (control_account_at(s, i) == id) return 1;
    return 0;
}

static cJSON *item_json(ControlServer *s, const ControlPending *p) {
    ApprovalRisk risk = automation_manager_risk(s->deps.automation, p->op, p->kind);
    char name[128];
    control_chat_name(s, p->chat_jid, name, sizeof(name));
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", p->approval_id);
    cJSON_AddStringToObject(o, "risk", approval_risk_label(risk));
    cJSON_AddStringToObject(o, "op", p->op);
    cJSON_AddStringToObject(o, "chat", p->chat_jid);
    cJSON_AddStringToObject(o, "chat_name", name);
    cJSON_AddStringToObject(o, "text", p->text ? p->text : "");
    cJSON_AddStringToObject(o, "action", p->action);
    cJSON_AddStringToObject(o, "client", p->client);
    cJSON_AddBoolToObject(o, "editable", p->editable);
    cJSON_AddBoolToObject(o, "new_chat", p->new_chat);
    cJSON_AddNumberToObject(o, "created_at", (double)(int64_t)epoch_of(p->asked_ms));
    cJSON_AddNumberToObject(o, "expires_at", (double)(int64_t)epoch_of(p->expires_ms));
    if (control_account_count(s) > 1 && p->account != ACCOUNT_ID_NONE) cJSON_AddNumberToObject(o, "account", p->account);
    return o;
}

void control_op_queue_subscribe(ControlServer *s, ControlSession *session, const ControlRequest *req) {
    /* The queue holds your messages' words: only the relay may follow it, and without the token nothing is told. */
    if (!automation_manager_relay_token_ok(s->deps.automation, control_codec_string(req->args, "relay_token"))) {
        control_fail(s, session->conn, req->id, "bad_token", "Only the human relay may follow the queue, with its own token");
        return;
    }
    session->queue_subscribed = 1;
    AccountId served = s->account;
    cJSON *items = cJSON_CreateArray();
    for (int i = 0; i < s->pending_count; i++) {
        const ControlPending *p = &s->pending[i];
        if (!p->approval_id || !account_usable(s, p->account)) continue;
        if (p->account != ACCOUNT_ID_NONE) control_serve_account(s, p->account);   /* its chat names are that account's */
        cJSON_AddItemToArray(items, item_json(s, p));
    }
    if (served != ACCOUNT_ID_NONE) control_serve_account(s, served);
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "subscribed", 1);
    int count = cJSON_GetArraySize(items);
    cJSON_AddItemToObject(r, "items", items);
    control_reply(s, session->conn, control_codec_ok(req->id, r));
    LOG_INFO("relay: a client follows the queue, %d waiting", count);
}

static void tell_subscribers(ControlServer *s, const ControlPending *p, cJSON *evt) {
    for (int i = 0; i < s->session_count; i++) {
        const ControlSession *c = &s->sessions[i];
        if (!c->queue_subscribed || !account_usable(s, p->account)) continue;
        control_reply(s, c->conn, control_codec_event("queue", cJSON_Duplicate(evt, 1)));
    }
    cJSON_Delete(evt);
}

void control_queue_added(ControlServer *s, const ControlPending *p) {
    cJSON *evt = cJSON_CreateObject();
    cJSON_AddStringToObject(evt, "change", "added");
    cJSON_AddItemToObject(evt, "item", item_json(s, p));
    tell_subscribers(s, p, evt);
}

void control_queue_gone(ControlServer *s, const ControlPending *p, const char *change, const char *by, const char *action, const char *reason) {
    cJSON *evt = cJSON_CreateObject();
    cJSON_AddStringToObject(evt, "change", change);
    cJSON_AddNumberToObject(evt, "id", p->approval_id);
    if (by) cJSON_AddStringToObject(evt, "by", by);
    if (action) cJSON_AddStringToObject(evt, "action", action);
    if (reason) cJSON_AddStringToObject(evt, "reason", reason);
    tell_subscribers(s, p, evt);
}

/* The id of a waiting request, sent as a number or as its digits; -1 when it is neither. */
static int wanted_id(const cJSON *args) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(args, "id");
    if (cJSON_IsNumber(v) && v->valuedouble >= 1 && v->valuedouble < 1e9) return v->valueint;
    if (cJSON_IsString(v) && v->valuestring && *v->valuestring) {
        char *end = NULL;
        long n = strtol(v->valuestring, &end, 10);
        if (end && !*end && n >= 1 && n < 1000000000L) return (int)n;
    }
    return -1;
}

void control_op_decide(ControlServer *s, ControlSession *session, const ControlRequest *req) {
    /* The token first: whoever does not hold it learns nothing about what waits. */
    if (!automation_manager_relay_token_ok(s->deps.automation, control_codec_string(req->args, "relay_token"))) {
        control_fail(s, session->conn, req->id, "bad_token", "Only the human relay may decide, with its own token");
        return;
    }
    const char *action = control_codec_string(req->args, "action");
    int allow = action && strcmp(action, "allow") == 0, edit = action && strcmp(action, "edit_allow") == 0;
    int decline = action && strcmp(action, "decline") == 0;
    if (!allow && !edit && !decline) {
        control_fail(s, session->conn, req->id, "bad_request", "\"action\" is allow, edit_allow or decline");
        return;
    }
    int id = wanted_id(req->args);
    if (id < 0) {
        control_fail(s, session->conn, req->id, "bad_request", "\"id\" is the number of a waiting request");
        return;
    }
    const char *text = control_codec_string(req->args, "text");
    const char *reason = control_codec_string(req->args, "reason");
    ControlPending *p = control_writes_pending(s, id);
    if (!p) {
        control_fail(s, session->conn, req->id, "not_found", "No request with that id is waiting");
        return;
    }
    if (clock_now_ms() >= p->expires_ms) {              /* declined by itself, only not yet taken off the list */
        control_fail(s, session->conn, req->id, "timed_out", "That request ran out of time and was declined");
        return;
    }
    if (edit && (!text || !*text || strlen(text) > CONTROL_MAX_TEXT_BYTES)) {
        control_fail(s, session->conn, req->id, "bad_request", "\"text\" is the new words, up to 65536 bytes");
        return;
    }
    if (edit && !p->editable) {
        control_fail(s, session->conn, req->id, "not_allowed", "The words of this request cannot be changed");
        return;
    }
    if (p->account != ACCOUNT_ID_NONE && control_serve_account(s, p->account) != 0) {
        control_fail(s, session->conn, req->id, "not_allowed", "That account is no longer open to agents");
        return;
    }
    if (control_writes_relay_decide(s, id, !decline, edit ? text : NULL, reason) != 0) {
        control_fail(s, session->conn, req->id, "not_found", "No request with that id is waiting");
        return;
    }
    cJSON *r = cJSON_CreateObject();
    cJSON_AddBoolToObject(r, "decided", 1);
    cJSON_AddNumberToObject(r, "id", id);
    cJSON_AddStringToObject(r, "action", action);
    control_reply(s, session->conn, control_codec_ok(req->id, r));
}
