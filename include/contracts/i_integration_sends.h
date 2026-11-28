#ifndef APP_CONTRACTS_I_INTEGRATION_SENDS_H
#define APP_CONTRACTS_I_INTEGRATION_SENDS_H

#include <stddef.h>
#include <stdint.h>

/* The sends the integration made with a client_ref, kept so that a second send with the same reference sends nothing
 * and gets the first message's id back. */
typedef struct IIntegrationSends {
    void *ctx;
    /* The message id of the send made with `client_ref` at `since` (epoch seconds) or later: 1 and the id in `id`,
     * 0 when there is none, -1 when the store cannot be read. */
    int  (*find)(struct IIntegrationSends *self, const char *client_ref, int64_t since, char *id, size_t size);
    /* Remembers the send; an older one with the same reference is replaced. Returns 0, or -1. */
    int  (*remember)(struct IIntegrationSends *self, const char *client_ref, const char *message_id, int64_t at);
    void (*destroy)(struct IIntegrationSends *self);
} IIntegrationSends;

#endif
