/* The operations an integration session may call: twelve, and no others. */
#include "clients/control/control_server.h"
#include "engines/integration_op_allowlist.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    static const char *const ALLOWED[] = {
        "hello", "list_chats", "chat_info", "read_messages", "subscribe", "unsubscribe",
        "send_message", "mark_read", "download_media", "app_status", "describe", "list_accounts"
    };
    const int allowed_count = (int)(sizeof(ALLOWED) / sizeof(ALLOWED[0]));
    for (int i = 0; i < allowed_count; i++) CHECK(integration_op_allowed(ALLOWED[i]), ALLOWED[i]);

    int total = control_server_op_count();
    CHECK(total > 50, "the operation table is read");
    int passed = 0;
    for (int i = 0; i < total; i++) {
        const char *op = control_server_op_name(i);
        int expected = 0;
        for (int a = 0; a < allowed_count; a++) if (strcmp(op, ALLOWED[a]) == 0) expected = 1;
        if (integration_op_allowed(op) != expected) { printf("FAIL: %s\n", op); failures++; }
        passed += integration_op_allowed(op);
    }
    CHECK(passed == allowed_count - 1, "every allowed operation except hello is in the table, and nothing else passes");
    CHECK(!integration_op_allowed("set_setting") && !integration_op_allowed("approve") && !integration_op_allowed("post_status") &&
          !integration_op_allowed("schedule_message") && !integration_op_allowed("delete_message") && !integration_op_allowed("block") &&
          !integration_op_allowed("send_file") && !integration_op_allowed("confirm"), "the dangerous ones are refused by name");
    CHECK(!integration_op_allowed(NULL) && !integration_op_allowed("") && !integration_op_allowed("send_messag") && !integration_op_allowed("send_message2") &&
          !integration_op_allowed("SEND_MESSAGE") && !integration_op_allowed(" send_message"), "unknown, empty and near-miss names are refused");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration allowlist: all passed\n");
    return 0;
}
