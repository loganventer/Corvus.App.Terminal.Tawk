#ifndef APP_ENGINES_OWNER_PHOTO_RULE_H
#define APP_ENGINES_OWNER_PHOTO_RULE_H

#include "core/account_id.h"

/* What is known about a file an agent wants to send, when it is asked whether
 * the file may go without the owner's answer. */
typedef struct OwnerPhotoFacts {
    int         enabled;          /* the owner's photo setting */
    int         from_agent;       /* the client acts for a model */
    AccountId   account;          /* the account that would send it */
    AccountId   owner_account;    /* the account named as the owner's chat, or ACCOUNT_ID_NONE */
    const char *owner_jid;        /* that account's own JID, "" when not known */
    const char *chat_jid;         /* the chat it would go to */
    int         new_chat;         /* nobody has this chat yet */
    int         is_photo;         /* tawk's own type detection calls the file an image */
} OwnerPhotoFacts;

/* Whether a file goes out without asking the owner: only a photo, only from the
 * first account, only to the one-to-one chat with the own number of the owner's
 * account (never that account itself), never a first message, and only while the
 * owner has the setting on. Looks at nothing else; changes nothing. */
int owner_photo_rule_allows(const OwnerPhotoFacts *facts);

#endif
