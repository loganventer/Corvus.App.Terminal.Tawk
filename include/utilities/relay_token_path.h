#ifndef APP_UTILITIES_RELAY_TOKEN_PATH_H
#define APP_UTILITIES_RELAY_TOKEN_PATH_H

#include <stddef.h>

/* Where the human-relay token is kept: relay.token beside the control
 * socket (see control_socket_path). */
void relay_token_path(char *out, size_t size);

#endif
