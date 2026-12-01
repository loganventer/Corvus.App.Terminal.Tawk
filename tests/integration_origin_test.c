/* The integration control origin: parsed, named and kept apart from the others. */
#include "core/control_origin.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    ControlOrigin o = CONTROL_ORIGIN_MCP;
    CHECK(control_origin_parse("integration", &o) == 0 && o == CONTROL_ORIGIN_INTEGRATION, "integration parses to its own origin");
    CHECK(strcmp(control_origin_name(CONTROL_ORIGIN_INTEGRATION), "integration") == 0, "and is named integration");
    CHECK(control_origin_parse(control_origin_name(CONTROL_ORIGIN_INTEGRATION), &o) == 0 && o == CONTROL_ORIGIN_INTEGRATION, "its name round-trips");
    CHECK(control_origin_parse("mcp", &o) == 0 && o == CONTROL_ORIGIN_MCP && strcmp(control_origin_name(o), "mcp") == 0, "mcp is unchanged");
    CHECK(control_origin_parse("cli", &o) == 0 && o == CONTROL_ORIGIN_CLI && strcmp(control_origin_name(o), "cli") == 0, "cli is unchanged");
    o = CONTROL_ORIGIN_CLI;
    CHECK(control_origin_parse("Integration", &o) == -1 && control_origin_parse("", &o) == -1 && control_origin_parse("corvus-studio", &o) == -1 && control_origin_parse(NULL, &o) == -1,
          "anything else is rejected, case included");
    CHECK(o == CONTROL_ORIGIN_CLI, "a rejected name leaves the output alone");
    CHECK(CONTROL_ORIGIN_INTEGRATION != CONTROL_ORIGIN_CLI && CONTROL_ORIGIN_INTEGRATION != CONTROL_ORIGIN_MCP, "the three origins differ");
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration origin: all passed\n");
    return 0;
}
