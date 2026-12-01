#ifndef APP_ENGINES_INTEGRATION_FIRST_CONTACT_RULE_H
#define APP_ENGINES_INTEGRATION_FIRST_CONTACT_RULE_H

typedef struct IntegrationContactFacts {
    int chat_exists;          /* the account already has a chat with this number */
    int received_count;       /* messages that number has written to the account; negative when unknown */
    int resolved_as_new_chat; /* the recipient resolver had to make up a new chat from a bare number */
} IntegrationContactFacts;

typedef enum IntegrationContactVerdict {
    INTEGRATION_CONTACT_UNATTENDED = 0,   /* the number has written to the account: it may be answered */
    INTEGRATION_CONTACT_MUST_ASK          /* a first message to someone who never wrote: the owner decides */
} IntegrationContactVerdict;

/* Only a number that has written to the account may be answered unattended.
 * Anything doubtful (no chat, nothing received, a new chat, an unknown
 * count) must ask. */
IntegrationContactVerdict integration_first_contact_check(const IntegrationContactFacts *facts);

#endif
