#ifndef CAP_REGISTRY_H
#define CAP_REGISTRY_H

#include <stdbool.h>
#include <stdint.h>
#include "helpers/helpers_owner.h"

#define CAP_ABI_V1 1u

#define CAP_KEY_LEN 96

void cap_register_abi(const char *key, unsigned abi, void *fn);
void cap_register_abi_owner(const char *key, unsigned abi, void *fn,
                            OwnerToken owner);
void *cap_resolve_abi(const char *key, unsigned abi);

void cap_bind_declare(const char *key, void *consumer);
void cap_bind_declare_abi(const char *key, unsigned abi, void *consumer);
void cap_bind_declare_abi_owner(const char *key, unsigned abi,
                                OwnerToken owner);
void cap_purge_owner(const char *path_a, const char *path_b);

unsigned cap_generation(void);

#endif
