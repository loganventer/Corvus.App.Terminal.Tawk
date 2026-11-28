/* The integration token: written when it is switched on, new on each start, gone when it is switched off,
 * never written while off, and the manager accepts only the current one. */
#include "core/settings.h"
#include "managers/automation_manager.h"
#include "resource_access/file_admin_token_store.h"
#include "utilities/str_util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

typedef struct Fake { char token[100]; int saves, removes; } Fake;

static int fake_save(IAdminTokenStore *self, const char *token) { Fake *f = self->ctx; str_copy(f->token, sizeof(f->token), token); f->saves++; return 0; }
static void fake_remove(IAdminTokenStore *self) { Fake *f = self->ctx; f->token[0] = '\0'; f->removes++; }
static void fake_destroy(IAdminTokenStore *self) { (void)self; }

static IAdminTokenStore make_fake(Fake *f) {
    IAdminTokenStore s = { f, fake_save, fake_remove, fake_destroy };
    return s;
}

static AutomationManager *make(Settings *s, IAdminTokenStore *store) {
    AutomationManagerDeps deps = { NULL, s, NULL, NULL, store, NULL };
    return automation_manager_create(&deps);
}

int main(void) {
    Settings s;
    settings_set_defaults(&s);
    Fake f;
    memset(&f, 0, sizeof(f));
    IAdminTokenStore store = make_fake(&f);

    AutomationManager *m = make(&s, &store);
    automation_manager_tick(m);
    automation_manager_tick(m);
    CHECK(f.saves == 0 && f.token[0] == '\0', "no token is written while the integration is off");
    CHECK(!automation_manager_integration_token_ok(m, "anything") && !automation_manager_integration_token_ok(m, NULL), "and none is accepted");

    s.integration_enabled = 1;
    automation_manager_tick(m);
    CHECK(f.saves == 0, "switched on with no account set, nothing is written either");
    snprintf(s.integration_account, sizeof(s.integration_account), "studio");
    automation_manager_tick(m);
    CHECK(f.saves == 1 && strlen(f.token) == 64, "switched on, a 64-character token is written");
    automation_manager_tick(m);
    CHECK(f.saves == 1, "and not written again on the next tick");
    char first[100];
    str_copy(first, sizeof(first), f.token);
    CHECK(automation_manager_integration_enabled(m) && strcmp(automation_manager_integration_account(m), "studio") == 0, "the manager reports it on, with its account");
    CHECK(automation_manager_integration_token_ok(m, first), "the current token is accepted");
    CHECK(!automation_manager_integration_token_ok(m, "wrong") && !automation_manager_integration_token_ok(m, "") && !automation_manager_integration_token_ok(m, NULL), "a wrong, empty or missing one is not");
    char off_by_one[100];
    str_copy(off_by_one, sizeof(off_by_one), first);
    off_by_one[63] = off_by_one[63] == 'a' ? 'b' : 'a';
    CHECK(!automation_manager_integration_token_ok(m, off_by_one), "one character wrong is not");

    s.integration_enabled = 0;
    CHECK(!automation_manager_integration_token_ok(m, first), "switched off, even the right token is refused at once");
    automation_manager_tick(m);
    CHECK(f.token[0] == '\0', "and the token file is removed");
    s.integration_enabled = 1;
    automation_manager_tick(m);
    CHECK(f.saves == 2 && strcmp(f.token, first) != 0, "switched on again, a different token is written");
    CHECK(!automation_manager_integration_token_ok(m, first), "the old one no longer works");

    automation_manager_destroy(m);
    CHECK(f.token[0] == '\0', "quitting removes the token file");

    m = make(&s, &store);
    automation_manager_tick(m);
    char second[100];
    str_copy(second, sizeof(second), f.token);
    automation_manager_destroy(m);
    m = make(&s, &store);
    automation_manager_tick(m);
    CHECK(second[0] && f.token[0] && strcmp(second, f.token) != 0, "a restart while on writes a new token");
    automation_manager_destroy(m);

    /* the real file store: owner only */
    char dir[] = "/tmp/tawk_integration_tokenXXXXXX";
    if (mkdtemp(dir)) {
        char path[300];
        snprintf(path, sizeof(path), "%s/integration.token", dir);
        IAdminTokenStore *real = file_admin_token_store_create(path);
        m = make(&s, real);
        automation_manager_tick(m);
        struct stat st;
        CHECK(stat(path, &st) == 0 && (st.st_mode & 0777) == 0600, "the real integration.token has mode 0600");
        s.integration_enabled = 0;
        automation_manager_tick(m);
        CHECK(stat(path, &st) != 0, "and is gone when it is switched off");
        automation_manager_destroy(m);
        real->destroy(real);
        rmdir(dir);
    }
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration token: all passed\n");
    return 0;
}
