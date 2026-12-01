#include "resource_access/file_admin_token_store.h"
#include "utilities/secret_file.h"
#include "utilities/str_util.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct FileAdminTokenStore {
    char path[600];
} FileAdminTokenStore;

static int token_save(IAdminTokenStore *self, const char *token) {
    FileAdminTokenStore *s = self->ctx;
    return secret_file_write(s->path, token);
}

static void token_remove(IAdminTokenStore *self) {
    FileAdminTokenStore *s = self->ctx;
    unlink(s->path);
}

static void token_destroy(IAdminTokenStore *self) {
    free(self->ctx);
    free(self);
}

IAdminTokenStore *file_admin_token_store_create(const char *path) {
    IAdminTokenStore *self = calloc(1, sizeof(*self));
    FileAdminTokenStore *s = calloc(1, sizeof(*s));
    if (!self || !s) { free(self); free(s); return NULL; }
    str_copy(s->path, sizeof(s->path), path);
    self->ctx = s;
    self->save = token_save;
    self->remove = token_remove;
    self->destroy = token_destroy;
    return self;
}
