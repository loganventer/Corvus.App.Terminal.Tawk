#ifndef APP_ENGINES_MUTE_POLICY_H
#define APP_ENGINES_MUTE_POLICY_H

#include "core/chat.h"

/* The one rule for a muted chat, shared by every way the app tells someone something new: a muted chat stays
 * quiet, except for a message that mentions you when you asked to hear of those. Whether a chat is muted is
 * the chat store's answer (Chat.is_muted); this only says what mute silences. */
int mute_policy_silences(const Chat *chat, int mentioned);

#endif
