#ifndef APP_CONTRACTS_I_RELAY_TOKEN_STORE_H
#define APP_CONTRACTS_I_RELAY_TOKEN_STORE_H

#include <stddef.h>

/* Where the human-relay token is kept: the secret of the one program that
 * carries your answers from your phone (a person decides there, so it may
 * answer any waiting request). Unlike the admin token it lasts across runs
 * of tawk and is changed only when you ask for a new one. */
typedef struct IRelayTokenStore {
    void *ctx;
    /* Replaces whatever was there; readable by you alone. */
    int  (*save)(struct IRelayTokenStore *self, const char *token);
    /* The token now, read afresh each time so a new one takes effect at once; -1 when there is none. */
    int  (*load)(struct IRelayTokenStore *self, char *out, size_t size);
    void (*destroy)(struct IRelayTokenStore *self);
} IRelayTokenStore;

#endif
