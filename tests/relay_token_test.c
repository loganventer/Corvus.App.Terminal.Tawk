/* The human-relay token: made on request, kept in a file only you can read,
 * read afresh at every check, and replaced (the old one dead) by a new one. */
#include "engines/relay_token.h"
#include "resource_access/file_relay_token_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond, what) do { if (!(cond)) { fprintf(stderr, "FAIL: %s\n", what); failures++; } } while (0)

int main(void) {
    char dir[] = "/tmp/tawk-relay-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    char path[600];
    snprintf(path, sizeof(path), "%s/relay.token", dir);
    IRelayTokenStore *store = file_relay_token_store_create(path);
    CHECK(store != NULL, "the store is made");

    CHECK(!relay_token_matches(store, "") && !relay_token_matches(store, "anything"), "with no token nothing matches, not even nothing");
    char first[RELAY_TOKEN_SIZE], second[RELAY_TOKEN_SIZE];
    CHECK(relay_token_issue(store, first, sizeof(first)) == 0 && strlen(first) == 64, "a token is 64 hex digits");
    CHECK(relay_token_matches(store, first), "it matches");
    CHECK(!relay_token_matches(store, NULL) && !relay_token_matches(store, "") && !relay_token_matches(store, "0123"), "nothing else does");
    char longer[RELAY_TOKEN_SIZE + 8];
    snprintf(longer, sizeof(longer), "%sA", first);
    CHECK(!relay_token_matches(store, longer), "not even the token with something added");
    struct stat st;
    CHECK(stat(path, &st) == 0 && (st.st_mode & 077) == 0, "the file is for you alone");
    CHECK(relay_token_issue(store, second, sizeof(second)) == 0 && strcmp(first, second) != 0, "a new one is different");
    CHECK(!relay_token_matches(store, first) && relay_token_matches(store, second), "and the old one stops working at once");
    char small[8];
    CHECK(relay_token_issue(store, small, sizeof(small)) != 0, "a buffer too small is refused");

    store->destroy(store);
    unlink(path);
    rmdir(dir);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    printf("ok: the relay token is made on request, kept private, and replaced at once\n");
    return 0;
}
