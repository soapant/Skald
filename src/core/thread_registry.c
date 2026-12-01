#include "core/thread_registry.h"

#include <stdint.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "core/types/window.h"
#include "core/owner_registry.h"
#include "core/owner_purge.h"
#include "platform/platform.h"
#include "deps/log.h"
#include "helpers/helpers_misc.h"

typedef struct {
  void *ctx;
  atomic_bool *stop;
  OwnerTag tag;
} ThreadEntry;

static ThreadEntry *threads = NULL;
static int thread_count = 0;
static int thread_cap = 0;
static void *thread_mtx = NULL;
static bool thread_mtx_failed = false;

static bool thread_reg_lock(void) {
  if (!thread_mtx && !thread_mtx_failed) {
    thread_mtx = lazy_mutex_get(&thread_mtx);
    if (!thread_mtx) {
      thread_mtx_failed = true;
      log_error("thread_registry: mutex creation failed; refusing operation");
    }
  }
  if (!thread_mtx)
    return false;
  Platform_MutexLock(thread_mtx);
  return true;
}

static void thread_reg_unlock(void) {
  if (thread_mtx)
    Platform_MutexUnlock(thread_mtx);
}

bool thread_registry_add(void *ctx, const char *owner_path) {
  return thread_registry_add_ex(ctx, owner_path, NULL);
}

bool thread_registry_add_ex(void *ctx, const char *owner_path,
                            atomic_bool *stop) {
  if (!ctx)
    return false;
  if (!thread_reg_lock())
    return false;
  if (thread_count >= thread_cap) {
    int cap = thread_cap > 0 ? thread_cap * 2 : 16;
    ThreadEntry *grown = realloc(threads, (size_t)cap * sizeof(*threads));
    if (!grown) {
      thread_reg_unlock();
      log_error("thread_registry: cannot track thread, refusing to start it");
      return false;
    }
    threads = grown;
    thread_cap = cap;
  }
  memset(&threads[thread_count], 0, sizeof(threads[thread_count]));
  threads[thread_count].ctx = ctx;
  threads[thread_count].stop = stop;
  owner_tag_set(&threads[thread_count].tag, owner_path, 0);
  thread_count++;
  thread_reg_unlock();
  return true;
}

void thread_registry_finish(const void *ctx) {
  if (!ctx)
    return;
  if (!thread_reg_lock())
    return;
  for (int i = 0; i < thread_count; i++) {
    if (threads[i].ctx == ctx) {
      owner_tag_clear(&threads[i].tag);
      if (i != thread_count - 1) {
        threads[i] = threads[thread_count - 1];
        threads[thread_count - 1].tag.owner = NULL;
      }
      thread_count--;
      thread_reg_unlock();
      return;
    }
  }
  thread_reg_unlock();
}

bool thread_registry_owner_active(const char *owner_path) {
  if (!owner_path || !owner_path[0])
    return false;
  if (!thread_reg_lock())
    return false;
  bool active = false;
  for (int i = 0; i < thread_count; i++) {
    if (owner_tag_active(&threads[i].tag, owner_path)) {
      active = true;
      break;
    }
  }
  thread_reg_unlock();
  return active;
}

typedef struct {
  ThreadFn fn;
  void *arg;
  atomic_bool stop;
  OwnerTag tag;
} ThreadCtx;

static _Thread_local ThreadCtx *thread_current;

bool thread_stop_requested(void) {
  return thread_current &&
         atomic_load_explicit(&thread_current->stop, memory_order_acquire);
}

static void *thread_trampoline(void *p) {
  ThreadCtx *ctx = (ThreadCtx *)p;
  ThreadFn fn = ctx->fn;
  void *arg = ctx->arg;
  thread_current = ctx;
  void *ret = fn ? fn(arg) : NULL;
  thread_current = NULL;
  thread_registry_finish(ctx);
  owner_tag_clear(&ctx->tag);
  free(ctx);
  return ret;
}

void *thread_create_ex(ThreadFn fn, void *arg, void *owner_src) {
  if (!fn)
    return NULL;
  ThreadCtx *ctx = malloc(sizeof(*ctx));
  if (!ctx)
    return NULL;
  ctx->fn = fn;
  ctx->arg = arg;
  atomic_init(&ctx->stop, false);
  memset(&ctx->tag, 0, sizeof(ctx->tag));
  owner_tag_set_for_func(&ctx->tag,
                         owner_src ? owner_src : (void *)(uintptr_t)fn, 0);
  if (!thread_registry_add_ex(ctx, ctx->tag.owner ? ctx->tag.owner : "",
                              &ctx->stop)) {
    owner_tag_clear(&ctx->tag);
    free(ctx);
    return NULL;
  }
  void *thread = Platform_ThreadCreate(thread_trampoline, ctx);
  if (!thread) {
    thread_registry_finish(ctx);
    owner_tag_clear(&ctx->tag);
    free(ctx);
    return NULL;
  }
  return thread;
}

typedef struct {
  double seconds;
  void (*callback)(void);
  atomic_int stop;
  void *mutex;
  PlatformCond *cond;
} RunEveryArgs;

typedef struct RunEveryEntry {
  RunEveryArgs *args;
  void *thread;
  OwnerTag tag;
  struct RunEveryEntry *next;
} RunEveryEntry;

static RunEveryEntry *run_every_head = NULL;
static void *run_every_mtx = NULL;

static bool run_every_lock(void) {
  if (!lazy_mutex_get(&run_every_mtx)) {
    log_error("thread_registry: timer mutex unavailable; refusing operation");
    return false;
  }
  Platform_MutexLock(run_every_mtx);
  return true;
}

static void run_every_unlock(void) {
  if (run_every_mtx)
    Platform_MutexUnlock(run_every_mtx);
}

static void *run_every_thread(void *arg) {
  RunEveryArgs *args = (RunEveryArgs *)arg;
  for (;;) {
    if (atomic_load_explicit(&args->stop, memory_order_acquire))
      return NULL;
    long long us = (long long)(args->seconds * 1000000.0);
    if (us < 1000)
      us = 1000;
    Platform_MutexLock(args->mutex);
    if (!atomic_load_explicit(&args->stop, memory_order_acquire))
      Platform_CondWaitTimed(args->cond, args->mutex, us);
    bool stopped = atomic_load_explicit(&args->stop, memory_order_acquire);
    Platform_MutexUnlock(args->mutex);
    if (stopped)
      return NULL;
    args->callback();
  }
}

void run_every_start(double seconds, void (*callback)(void)) {
  if (!callback)
    return;
  if (!(seconds > 0.0))
    seconds = 0.01;
  RunEveryArgs *args = malloc(sizeof(RunEveryArgs));
  if (!args) {
    log_error("sk_timer_every: malloc failed");
    return;
  }
  args->seconds = seconds;
  args->callback = callback;
  atomic_store_explicit(&args->stop, 0, memory_order_release);
  args->mutex = Platform_MutexCreate();
  args->cond = Platform_CondCreate();
  if (!args->mutex || !args->cond) {
    log_error("sk_timer_every: synchronization allocation failed");
    if (args->mutex)
      Platform_MutexDestroy(args->mutex);
    if (args->cond)
      Platform_CondDestroy(args->cond);
    free(args);
    return;
  }
  RunEveryEntry *entry = malloc(sizeof(RunEveryEntry));
  if (!entry) {
    log_error("sk_timer_every: malloc failed");
    Platform_CondDestroy(args->cond);
    Platform_MutexDestroy(args->mutex);
    free(args);
    return;
  }
  entry->args = args;
  memset(&entry->tag, 0, sizeof(entry->tag));
  owner_tag_set_for_func(&entry->tag, (void *)(uintptr_t)callback, 0);
  entry->thread =
      thread_create_ex(run_every_thread, args, (void *)(uintptr_t)callback);
  if (!entry->thread) {
    log_error("sk_timer_every: thread creation failed");
    owner_tag_clear(&entry->tag);
    Platform_CondDestroy(args->cond);
    Platform_MutexDestroy(args->mutex);
    free(entry);
    free(args);
    return;
  }
  if (!run_every_lock()) {
    atomic_store_explicit(&args->stop, 1, memory_order_release);
    Platform_MutexLock(args->mutex);
    Platform_CondSignal(args->cond);
    Platform_MutexUnlock(args->mutex);
    Platform_ThreadJoin(entry->thread);
    owner_tag_clear(&entry->tag);
    Platform_CondDestroy(args->cond);
    Platform_MutexDestroy(args->mutex);
    free(entry);
    free(args);
    return;
  }
  entry->next = run_every_head;
  run_every_head = entry;
  run_every_unlock();
}

OWNER_PURGE_REGISTER2(run_every_purge_owner)

void run_every_purge_owner(const char *path_a, const char *path_b) {
  RunEveryEntry *mine = NULL;
  if (!run_every_lock())
    return;
  RunEveryEntry **pp = &run_every_head;
  while (*pp) {
    RunEveryEntry *e = *pp;
    if (owner_tag_matches(&e->tag, path_a, path_b)) {
      *pp = e->next;
      e->next = mine;
      mine = e;
    } else {
      pp = &e->next;
    }
  }
  run_every_unlock();
  while (mine) {
    RunEveryEntry *e = mine;
    mine = e->next;
    atomic_store_explicit(&e->args->stop, 1, memory_order_release);
    Platform_MutexLock(e->args->mutex);
    Platform_CondSignal(e->args->cond);
    Platform_MutexUnlock(e->args->mutex);
    if (e->thread)
      Platform_ThreadJoin(e->thread);
    owner_tag_clear(&e->tag);
    Platform_CondDestroy(e->args->cond);
    Platform_MutexDestroy(e->args->mutex);
    free(e->args);
    free(e);
  }
}

void thread_registry_stop_all(void) {
  if (thread_reg_lock()) {
    for (int i = 0; i < thread_count; i++) {
      if (threads[i].stop)
        atomic_store_explicit(threads[i].stop, true, memory_order_release);
    }
    thread_reg_unlock();
  }
  if (run_every_lock()) {
    RunEveryEntry *mine = run_every_head;
    run_every_head = NULL;
    run_every_unlock();
    while (mine) {
      RunEveryEntry *e = mine;
      mine = e->next;
      atomic_store_explicit(&e->args->stop, 1, memory_order_release);
      Platform_MutexLock(e->args->mutex);
      Platform_CondSignal(e->args->cond);
      Platform_MutexUnlock(e->args->mutex);
      if (e->thread)
        Platform_ThreadJoin(e->thread);
      owner_tag_clear(&e->tag);
      Platform_CondDestroy(e->args->cond);
      Platform_MutexDestroy(e->args->mutex);
      free(e->args);
      free(e);
    }
  }
}

OWNER_PURGE_REGISTER2(thread_registry_purge_owner)

void thread_registry_purge_owner(const char *path_a, const char *path_b) {
  if (!thread_reg_lock())
    return;
  for (int i = 0; i < thread_count; i++) {
    if (threads[i].stop && owner_tag_matches(&threads[i].tag, path_a, path_b))
      atomic_store_explicit(threads[i].stop, true, memory_order_release);
  }
  thread_reg_unlock();
}
