#include "engines/owner_photo_rule.h"
#include "engines/self_chat_rule.h"

int owner_photo_rule_allows(const OwnerPhotoFacts *f) {
    if (!f || !f->enabled || !f->from_agent || !f->is_photo || f->new_chat) return 0;
    if (f->account != ACCOUNT_ID_FIRST) return 0;
    if (f->owner_account == ACCOUNT_ID_NONE || f->owner_account == f->account) return 0;
    return self_chat_rule_is(f->owner_jid, f->chat_jid);
}
