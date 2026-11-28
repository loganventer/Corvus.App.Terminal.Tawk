/* The [integration] settings: off and capped by default, clamped, and kept through the INI file. */
#include "core/settings.h"
#include "core/settings_schema.h"
#include "resource_access/ini_settings_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failures++; } } while (0)

static const SettingField *field(const char *key) { return settings_schema_find(SETTING_CATEGORY_INTEGRATION, key); }

static void write_file(const char *path, const char *text, mode_t mode) {
    FILE *f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
    chmod(path, mode);
}

int main(void) {
    char dir[] = "/tmp/tawk_integration_settingsXXXXXX";
    if (!mkdtemp(dir)) return 2;
    char path[300];
    snprintf(path, sizeof(path), "%s/config.ini", dir);

    CHECK(field("integration_enabled") && field("integration_account") && field("integration_per_minute") &&
          field("integration_per_hour") && field("integration_per_day"), "all five integration keys exist in their own section");
    CHECK(strcmp(setting_category_section(SETTING_CATEGORY_INTEGRATION), "integration") == 0, "the section is called integration");

    Settings s;
    settings_set_defaults(&s);
    CHECK(!s.integration_enabled && s.integration_account[0] == '\0' && s.integration_per_minute == 10 && s.integration_per_hour == 120 && s.integration_per_day == 800,
          "the defaults are off, no account, 10 a minute, 120 an hour, 800 a day");

    write_file(path, "[chats]\nenter_sends = true\n", 0600);
    ISettingsStore *store = ini_settings_store_create_read_only(path);
    Settings loaded;
    settings_set_defaults(&loaded);
    CHECK(store->load(store, &loaded) == 0, "a file with no integration section loads");
    CHECK(!loaded.integration_enabled && loaded.integration_per_minute == 10 && loaded.integration_per_hour == 120 && loaded.integration_per_day == 800,
          "an absent [integration] section loads disabled with the default caps");
    store->destroy(store);

    write_file(path, "[integration]\nintegration_per_minute = 9999\nintegration_per_hour = 0\nintegration_per_day = 99999999\n", 0600);
    store = ini_settings_store_create_read_only(path);
    settings_set_defaults(&loaded);
    store->load(store, &loaded);
    CHECK(loaded.integration_per_minute <= 60 && loaded.integration_per_hour >= 1 && loaded.integration_per_hour <= 240 && loaded.integration_per_day <= 5000,
          "out-of-range caps are held within 1..60, 1..240 and 1..5000");
    setting_set_int(&loaded, field("integration_per_minute"), 500);
    setting_set_int(&loaded, field("integration_per_hour"), -4);
    setting_set_int(&loaded, field("integration_per_day"), 100000);
    CHECK(loaded.integration_per_minute == 60 && loaded.integration_per_hour == 1 && loaded.integration_per_day == 5000, "setting a cap clamps it to its bounds");
    store->destroy(store);

    settings_set_defaults(&s);
    s.integration_enabled = 1;
    snprintf(s.integration_account, sizeof(s.integration_account), "studio");
    s.integration_per_minute = 7; s.integration_per_hour = 77; s.integration_per_day = 777;
    store = ini_settings_store_create(path);
    CHECK(store->save(store, &s) == 0, "the integration section saves");
    store->destroy(store);
    store = ini_settings_store_create_read_only(path);
    settings_set_defaults(&loaded);
    store->load(store, &loaded);
    CHECK(loaded.integration_enabled == 1 && strcmp(loaded.integration_account, "studio") == 0 && loaded.integration_per_minute == 7 &&
          loaded.integration_per_hour == 77 && loaded.integration_per_day == 777, "it round-trips through the INI file");
    store->destroy(store);

    /* A file anyone else can write must not switch the integration on. */
    chmod(path, 0666);
    store = ini_settings_store_create_read_only(path);
    settings_set_defaults(&loaded);
    store->load(store, &loaded);
    CHECK(!loaded.integration_enabled && loaded.integration_account[0] == '\0', "a config others can write cannot enable or aim the integration");
    store->destroy(store);

    unlink(path);
    rmdir(dir);
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("integration settings: all passed\n");
    return 0;
}
