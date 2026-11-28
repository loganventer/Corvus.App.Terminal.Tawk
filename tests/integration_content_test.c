/* Only plain text and links go out unattended. */
#include "engines/integration_content_rule.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    const char *why = NULL;
    CHECK(integration_content_check("send_message", "Thanks, we will be in touch tomorrow.", &why) == INTEGRATION_CONTENT_UNATTENDED && !why, "plain text goes out unattended");
    CHECK(integration_content_check("send_message", "Your preview: https://example.com/a?b=1&c=2 see you\nline two\tindented", &why) == INTEGRATION_CONTENT_UNATTENDED,
          "text with a link, a newline and a tab goes out unattended");
    CHECK(integration_content_check("send_message", "Dankie vir jou boodskap \xC3\xA9 \xE2\x82\xAC \xF0\x9F\x99\x82", NULL) == INTEGRATION_CONTENT_UNATTENDED, "valid UTF-8 beyond ASCII is text too");

    char big[5001];
    memset(big, 'a', 5000);
    big[5000] = '\0';
    CHECK(integration_content_check("send_message", big, &why) == INTEGRATION_CONTENT_ASK && why, "5000 bytes is turned to ask, with a reason");
    big[4096] = '\0';
    CHECK(integration_content_check("send_message", big, NULL) == INTEGRATION_CONTENT_UNATTENDED, "exactly 4096 bytes is allowed");
    big[4096] = 'a';
    big[4097] = '\0';
    CHECK(integration_content_check("send_message", big, NULL) == INTEGRATION_CONTENT_ASK, "4097 bytes asks");

    CHECK(integration_content_check("send_message", "bell\x07 inside", &why) == INTEGRATION_CONTENT_ASK && why, "a control character asks");
    CHECK(integration_content_check("send_message", "carriage\rreturn", NULL) == INTEGRATION_CONTENT_ASK, "a carriage return asks");
    CHECK(integration_content_check("send_message", "escape \x1b[31m red", NULL) == INTEGRATION_CONTENT_ASK, "an escape sequence asks");
    CHECK(integration_content_check("send_message", "del\x7f", NULL) == INTEGRATION_CONTENT_ASK, "DEL asks");
    CHECK(integration_content_check("send_message", "c1 \xC2\x85 control", NULL) == INTEGRATION_CONTENT_ASK, "a C1 control character asks");
    CHECK(integration_content_check("send_message", "", &why) == INTEGRATION_CONTENT_ASK && why, "empty text asks");
    CHECK(integration_content_check("send_message", NULL, NULL) == INTEGRATION_CONTENT_ASK, "no text asks");

    CHECK(integration_content_check("send_message", "bad \xC3\x28", &why) == INTEGRATION_CONTENT_ASK, "a broken sequence asks");
    CHECK(integration_content_check("send_message", "overlong \xC0\xAF", NULL) == INTEGRATION_CONTENT_ASK, "an overlong form asks");
    CHECK(integration_content_check("send_message", "surrogate \xED\xA0\x80", NULL) == INTEGRATION_CONTENT_ASK, "a surrogate asks");
    CHECK(integration_content_check("send_message", "beyond \xF4\x90\x80\x80", NULL) == INTEGRATION_CONTENT_ASK, "beyond U+10FFFF asks");
    CHECK(integration_content_check("send_message", "cut \xE2\x82", NULL) == INTEGRATION_CONTENT_ASK, "a truncated sequence asks");
    CHECK(integration_content_check("send_message", "lone \x80", NULL) == INTEGRATION_CONTENT_ASK, "a stray continuation byte asks");

    CHECK(integration_content_check("send_file", "caption", &why) == INTEGRATION_CONTENT_ASK && why, "another operation asks");
    CHECK(integration_content_check(NULL, "hi", NULL) == INTEGRATION_CONTENT_ASK, "no operation asks");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration content: all passed\n");
    return 0;
}
