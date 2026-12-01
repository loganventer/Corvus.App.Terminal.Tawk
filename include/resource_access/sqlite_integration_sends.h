#ifndef APP_RESOURCE_ACCESS_SQLITE_INTEGRATION_SENDS_H
#define APP_RESOURCE_ACCESS_SQLITE_INTEGRATION_SENDS_H

#include <sqlite3.h>

#include "contracts/i_integration_sends.h"

/* The integration_sends table (migration 29). Borrows the connection. */
IIntegrationSends *sqlite_integration_sends_create(sqlite3 *db);

#endif
