#ifndef THREAD_REGISTRY_H
#define THREAD_REGISTRY_H

#include <stdbool.h>
#include <stdatomic.h>

typedef void *(*ThreadFn)(void *arg);

void *thread_create_ex(ThreadFn fn, void *arg, void *owner_src);
void run_every_start(double seconds, void (*callback)(void));

bool thread_registry_add(void *ctx, const char *owner_path);
bool thread_registry_add_ex(void *ctx, const char *owner_path,
                            atomic_bool *stop);
void thread_registry_finish(const void *ctx);
bool thread_registry_owner_active(const char *owner_path);
void thread_registry_stop_all(void);
bool thread_stop_requested(void);
void thread_registry_purge_owner(const char *path_a, const char *path_b);

#endif
