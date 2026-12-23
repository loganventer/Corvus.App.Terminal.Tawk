/* The rule that lets a photo from main reach the owner's own number without asking. */
#include "engines/owner_photo_rule.h"

#include <stdio.h>

#define MINE "27821234567:14@s.whatsapp.net"
#define ME   "27821234567@s.whatsapp.net"

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    OwnerPhotoFacts f = { 1, 1, ACCOUNT_ID_FIRST, 2, MINE, ME, 0, 1 };
    CHECK(owner_photo_rule_allows(&f), "a photo from the first account to the owner's own number goes");
    OwnerPhotoFacts g = f;
    g.enabled = 0;
    CHECK(!owner_photo_rule_allows(&g), "not with the setting off");
    g = f; g.from_agent = 0;
    CHECK(!owner_photo_rule_allows(&g), "not for a client that is not an agent");
    g = f; g.is_photo = 0;
    CHECK(!owner_photo_rule_allows(&g), "not a document, video, audio or voice note");
    g = f; g.new_chat = 1;
    CHECK(!owner_photo_rule_allows(&g), "not a first message");
    g = f; g.account = 3;
    CHECK(!owner_photo_rule_allows(&g), "not from any other account");
    g = f; g.account = 2;
    CHECK(!owner_photo_rule_allows(&g), "nor from the owner's own account");
    g = f; g.owner_account = ACCOUNT_ID_NONE;
    CHECK(!owner_photo_rule_allows(&g), "nothing while no account is named as the owner's");
    g = f; g.owner_jid = "";
    CHECK(!owner_photo_rule_allows(&g), "nothing while the owner's number is not known");
    g = f; g.chat_jid = "27829999999@s.whatsapp.net";
    CHECK(!owner_photo_rule_allows(&g), "not to any other number");
    g = f; g.chat_jid = "120363000000000000@g.us";
    CHECK(!owner_photo_rule_allows(&g), "not to a group");
    CHECK(!owner_photo_rule_allows(NULL), "no facts, no yes");
    if (failures == 0) printf("ok: a photo goes unasked only from main to the owner's own number\n");
    return failures != 0;
}
