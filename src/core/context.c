#include "core/context.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "core/window_manager.h"
#include "helpers/helpers_misc.h"
#include "platform/platform.h"

static const PromptCallbacks zero_callbacks = {0};

static SkaldContext ctx = {
    .window =
        {
            .hPopupWnd = {0},
            .selection_complete = false,
            .output_buffer = {0},
            .current_feature = NULL,
            .last_feature_opened = NULL,
            .title = NULL,
            .prompt_callbacks = &zero_callbacks,
            .last_popup_pop_ms = 0,
        },
};

SkaldContext *SkaldContext_Get(void) { return &ctx; }

static void *ctx_mutex;

#define CTX_LOCK()                                                             \
  do {                                                                         \
    ctx_mutex = lazy_mutex_get(&ctx_mutex);                                    \
    if (ctx_mutex)                                                             \
      Platform_MutexLock(ctx_mutex);                                           \
  } while (0)
#define CTX_UNLOCK()                                                           \
  do {                                                                         \
    if (ctx_mutex)                                                             \
      Platform_MutexUnlock(ctx_mutex);                                         \
  } while (0)

const char *ctx_current_feature(void) {
  CTX_LOCK();
  const char *name = ctx.window.current_feature;
  CTX_UNLOCK();
  return name;
}

WindowHandle ctx_popup_window(void) {
  CTX_LOCK();
  WindowHandle handle = ctx.window.hPopupWnd;
  CTX_UNLOCK();
  return handle;
}

void ctx_set_popup_window(WindowHandle handle) {
  CTX_LOCK();
  ctx.window.hPopupWnd = handle;
  CTX_UNLOCK();
}

bool ctx_selection_complete(void) {
  CTX_LOCK();
  bool value = ctx.window.selection_complete;
  CTX_UNLOCK();
  return value;
}

void ctx_set_selection_complete(bool value) {
  CTX_LOCK();
  ctx.window.selection_complete = value;
  CTX_UNLOCK();
}

const PromptCallbacks *ctx_prompt_callbacks(void) {
  PromptState *top = prompt_popup_get_top_prompt_state();
  if (top && top->callbacks)
    return top->callbacks;
  CTX_LOCK();
  const PromptCallbacks *callbacks = ctx.window.prompt_callbacks;
  CTX_UNLOCK();
  return callbacks;
}

bool ctx_listbox_placed(void) {
  CTX_LOCK();
  bool value = ctx.window.listbox_placed;
  CTX_UNLOCK();
  return value;
}

void ctx_set_listbox_placed(bool value) {
  CTX_LOCK();
  ctx.window.listbox_placed = value;
  CTX_UNLOCK();
}

bool ctx_editbox_placed(void) {
  CTX_LOCK();
  bool value = ctx.window.editbox_placed;
  CTX_UNLOCK();
  return value;
}

void ctx_set_editbox_placed(bool value) {
  CTX_LOCK();
  ctx.window.editbox_placed = value;
  CTX_UNLOCK();
}

void ctx_clear_output_buffer(void) {
  CTX_LOCK();
  ctx.window.output_buffer[0] = '\0';
  CTX_UNLOCK();
}

const char *ctx_title(void) {
  CTX_LOCK();
  const char *title = ctx.window.title;
  CTX_UNLOCK();
  return title;
}

long long ctx_last_popup_pop_ms(void) {
  CTX_LOCK();
  long long value = ctx.window.last_popup_pop_ms;
  CTX_UNLOCK();
  return value;
}

void ctx_set_last_popup_pop_ms(long long ms) {
  CTX_LOCK();
  ctx.window.last_popup_pop_ms = ms;
  CTX_UNLOCK();
}

void window_set_current_feature(const char *name) {
  if (!name) {
    CTX_LOCK();
    char *old_last = ctx.window.last_feature_opened;
    char *old_current =
        ctx.window.current_feature_owned ? ctx.window.current_feature : NULL;
    if (ctx.window.current_feature_owned && ctx.window.current_feature) {
      ctx.window.last_feature_opened = ctx.window.current_feature;
    }
    ctx.window.current_feature = NULL;
    ctx.window.current_feature_owned = false;
    CTX_UNLOCK();
    if (old_current)
      free(old_last);
    return;
  }

  size_t n = strlen(name);
  char *current_copy = (char *)malloc(n + 1);
  if (!current_copy)
    return;
  char *last_copy = (char *)malloc(n + 1);
  if (!last_copy) {
    free(current_copy);
    return;
  }
  memcpy(current_copy, name, n + 1);
  memcpy(last_copy, name, n + 1);
  CTX_LOCK();
  char *old_current =
      ctx.window.current_feature_owned ? ctx.window.current_feature : NULL;
  char *old_last = ctx.window.last_feature_opened;
  ctx.window.current_feature = current_copy;
  ctx.window.current_feature_owned = true;
  ctx.window.last_feature_opened = last_copy;
  CTX_UNLOCK();
  free(old_current);
  free(old_last);
}
