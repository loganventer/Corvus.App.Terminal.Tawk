#ifndef APP_ENGINES_INTEGRATION_OP_ALLOWLIST_H
#define APP_ENGINES_INTEGRATION_OP_ALLOWLIST_H

/* The control operations the declared integration may call (ADR 0001). Anything
 * else is refused, so a new operation is closed to the integration until it is
 * added here on purpose. Returns 1 when `op` is on the list, else 0 (also for
 * NULL and the empty name). */
int integration_op_allowed(const char *op);

#endif
