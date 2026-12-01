#include "resource_access/file_relay_token_store.h"
#include "utilities/secret_file.h"
#include "utilities/str_util.h"

#include <stdlib.h>

typedef struct FileRelayTokenStore {
    char path[600];
} FileRelayTokenStore;

static int token_save(IRelayTokenStore *self, const char *token) {
    FileRelayTokenStore *s = self->ctx;
    return secret_file_write(s->path, token);
}

static int token_load(IRelayTokenStore *self, char *out, size_t size) {
    FileRelayTokenStore *s = self->ctx;
    return secret_file_read(s->path, out, size);
}

static void token_destroy(IRelayTokenStore *self) {
    free(self->ctx);
    free(self);
}

IRelayTokenStore *file_relay_token_store_create(const char *path) {
    IRelayTokenStore *self = calloc(1, sizeof(*self));
    FileRelayTokenStore *s = calloc(1, sizeof(*s));
    if (!self || !s) { free(self); free(s); return NULL; }
    str_copy(s->path, sizeof(s->path), path);
    self->ctx = s;
    self->save = token_save;
    self->load = token_load;
    self->destroy = token_destroy;
    return self;
}
