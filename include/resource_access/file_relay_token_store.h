#ifndef APP_RESOURCE_ACCESS_FILE_RELAY_TOKEN_STORE_H
#define APP_RESOURCE_ACCESS_FILE_RELAY_TOKEN_STORE_H

#include "contracts/i_relay_token_store.h"

/* The relay token in a file at `path` (0600). */
IRelayTokenStore *file_relay_token_store_create(const char *path);

#endif
