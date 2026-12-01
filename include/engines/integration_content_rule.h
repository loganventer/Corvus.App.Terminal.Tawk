#ifndef APP_ENGINES_INTEGRATION_CONTENT_RULE_H
#define APP_ENGINES_INTEGRATION_CONTENT_RULE_H

#include <stddef.h>

#define INTEGRATION_TEXT_MAX_BYTES 4096

typedef enum IntegrationContentVerdict {
    INTEGRATION_CONTENT_UNATTENDED = 0,   /* plain text, links included: may go out without asking */
    INTEGRATION_CONTENT_ASK               /* anything else: the owner decides */
} IntegrationContentVerdict;

/* Whether a send_message from the integration may go out unattended: the
 * operation is send_message, the text is not empty, is valid UTF-8, is at most
 * INTEGRATION_TEXT_MAX_BYTES, and holds no control character other than
 * newline and tab. Web addresses are ordinary text and are allowed. On ASK,
 * *reason (when given) points to a short static phrase. */
IntegrationContentVerdict integration_content_check(const char *op, const char *text, const char **reason);

#endif
