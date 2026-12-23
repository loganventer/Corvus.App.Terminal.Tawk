#include "engines/mute_policy.h"

int mute_policy_silences(const Chat *chat, int mentioned) {
    return chat && chat->is_muted && !mentioned;
}
