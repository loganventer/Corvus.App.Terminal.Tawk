#include "engines/integration_op_allowlist.h"

#include <string.h>

int integration_op_allowed(const char *op) {
    static const char *const ALLOWED[] = {
        "hello", "list_chats", "chat_info", "read_messages", "subscribe", "unsubscribe",
        "send_message", "mark_read", "download_media", "app_status", "describe", "list_accounts",
        NULL
    };
    if (!op || !*op) return 0;
    for (int i = 0; ALLOWED[i]; i++) if (strcmp(op, ALLOWED[i]) == 0) return 1;
    return 0;
}
