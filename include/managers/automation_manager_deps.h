#ifndef APP_MANAGERS_AUTOMATION_MANAGER_DEPS_H
#define APP_MANAGERS_AUTOMATION_MANAGER_DEPS_H

#include "contracts/i_admin_token_store.h"
#include "contracts/i_automation_log.h"
#include "contracts/i_chat_agent_prefs.h"
#include "contracts/i_integration_sends.h"
#include "contracts/i_relay_token_store.h"
#include "core/settings.h"

/* What the automation manager depends on, injected by the composition root. */
typedef struct AutomationManagerDeps {
    IAutomationLog *log;
    const Settings *settings;
    IAdminTokenStore *admin_tokens;   /* may be NULL: then nothing answers its own requests */
    IChatAgentPrefs  *chat_rules;     /* may be NULL: then no chat has a rule of its own */
    IAdminTokenStore *integration_tokens; /* the integration's own token file; may be NULL: then the integration cannot connect */
    IIntegrationSends *integration_sends; /* sends made with a client_ref; may be NULL: then a repeat is not noticed */
    IRelayTokenStore *relay_tokens;   /* may be NULL: then nothing may decide for you from your phone */
} AutomationManagerDeps;

#endif
