#ifndef APP_ENGINES_RELAY_TOKEN_H
#define APP_ENGINES_RELAY_TOKEN_H

#include <stddef.h>

#include "contracts/i_relay_token_store.h"

/* Size of a relay token with its end: 64 random hex digits. */
#define RELAY_TOKEN_SIZE 72

/* Makes a new relay token, keeps it in `store` in place of any other, and
 * copies it to `out`. Returns 0 on success. */
int  relay_token_issue(IRelayTokenStore *store, char *out, size_t size);
/* Whether `shown` is the token in `store` now. Takes the same time whatever
 * differs, and nothing matches while there is no token. */
int  relay_token_matches(IRelayTokenStore *store, const char *shown);

#endif
