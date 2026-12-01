#include "engines/relay_token.h"
#include "engines/confirmation_token.h"
#include "utilities/secure_zero.h"

#include <stdio.h>
#include <string.h>

int relay_token_issue(IRelayTokenStore *store, char *out, size_t size) {
    char a[33], b[33], token[RELAY_TOKEN_SIZE];
    if (!store || size < sizeof(token)) return -1;
    if (confirmation_token_generate(a, sizeof(a)) != 0 || confirmation_token_generate(b, sizeof(b)) != 0) return -1;
    snprintf(token, sizeof(token), "%s%s", a, b);
    int rc = store->save(store, token);
    if (rc == 0) memcpy(out, token, sizeof(token));
    secure_zero(token, sizeof(token));
    return rc;
}

int relay_token_matches(IRelayTokenStore *store, const char *shown) {
    char have[RELAY_TOKEN_SIZE];
    if (!store || store->load(store, have, sizeof(have)) != 0) return 0;
    size_t n = strlen(have), k = shown ? strlen(shown) : 0;
    unsigned char diff = (unsigned char)(n != k);
    for (size_t i = 0; i < n; i++) diff |= (unsigned char)(have[i] ^ (i < k ? shown[i] : 0));
    secure_zero(have, sizeof(have));
    return n > 0 && diff == 0;
}
