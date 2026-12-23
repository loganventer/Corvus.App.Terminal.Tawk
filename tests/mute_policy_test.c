/* The mute rule: a muted chat is silent for everything new, except a mention you asked to hear of. Unmuting
 * brings it back. The chat store derives is_muted from muted_until (-1 for always, a time still to come). */
#include "core/chat.h"
#include "core/message.h"
#include "core/notification_moment.h"
#include "core/settings.h"
#include "engines/mute_policy.h"
#include "engines/notification_policy.h"

#include <stdio.h>

static int failures = 0;

#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    Chat chat;
    chat_init(&chat, "mom@s.whatsapp.net");
    CHECK(!mute_policy_silences(&chat, 0), "an unmuted chat is not silenced");
    chat.is_muted = 1;
    CHECK(mute_policy_silences(&chat, 0), "a muted chat is silenced");
    CHECK(!mute_policy_silences(&chat, 1), "a mention gets through a muted chat");
    chat.is_muted = 0;
    CHECK(!mute_policy_silences(&chat, 0), "unmuting brings it back");
    CHECK(!mute_policy_silences(NULL, 0), "no chat, nothing to silence");

    /* The terminal alert follows the same rule. */
    Settings s;
    settings_set_defaults(&s);
    Message msg;
    message_init(&msg);
    NotificationMoment noon = { 1, 0, CHAT_ALERT_ALL, 3, 12 * 60 };
    CHECK(notification_policy_should_notify(&s, &chat, &msg, &noon), "an unmuted chat alerts");
    chat.is_muted = 1;
    CHECK(!notification_policy_should_notify(&s, &chat, &msg, &noon), "a muted chat does not");

    if (failures) return 1;
    puts("mute_policy_test: ok");
    return 0;
}
