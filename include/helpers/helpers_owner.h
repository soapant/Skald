#ifndef HELPERS_OWNER_H
#define HELPERS_OWNER_H

#include <stdbool.h>
#include <stddef.h>

#define OWNER_PATH_MAX 512

typedef struct {
  const char *path;
} OwnerToken;

char *owner_strdup(const char *src);
void owner_strfree(char **src);

char *owner_module_basename_alloc(const char *path);
bool owner_module_matches(const char *owner, const char *path_a,
                          const char *path_b);
char *owner_resolve_for_func_alloc(void *fn);
void owner_resolve_for_func(void *fn, char *out, size_t n);
bool owner_purge_inactive(const char *path_a, const char *path_b);
const char *owner_current(void);
void owner_current_set(const char *owner);
void owner_current_clear(void);
OwnerToken owner_token_current(void);
OwnerToken owner_token_make(const char *path);
bool owner_token_valid(OwnerToken token);

#endif
