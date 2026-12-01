#ifndef APP_CORE_CONTROL_ORIGIN_H
#define APP_CORE_CONTROL_ORIGIN_H

/* Who a control socket client says it acts for: a program working for a
 * language model, a person's own shell command, or the one declared
 * integration (see docs/adr/0001-integration-accounts.md). The integration is
 * never treated as a shell command: code that branches on the origin handles
 * it by name. */
typedef enum ControlOrigin {
    CONTROL_ORIGIN_MCP = 0,
    CONTROL_ORIGIN_CLI,
    CONTROL_ORIGIN_INTEGRATION
} ControlOrigin;

/* "mcp", "cli" or "integration"; returns -1 for anything else. */
int         control_origin_parse(const char *name, ControlOrigin *out);
const char *control_origin_name(ControlOrigin origin);
/* What to call it where you read it: "acting for a model", "your shell" or "the studio integration". */
const char *control_origin_phrase(ControlOrigin origin);

#endif
