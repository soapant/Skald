#include "core/context.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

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

void window_set_current_feature(const char *name) {
  if (!name) {
    if (ctx.window.current_feature_owned && ctx.window.current_feature) {
      free(ctx.window.last_feature_opened);
      ctx.window.last_feature_opened = ctx.window.current_feature;
    }
    ctx.window.current_feature = NULL;
    ctx.window.current_feature_owned = false;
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
  if (ctx.window.current_feature_owned)
    free(ctx.window.current_feature);
  free(ctx.window.last_feature_opened);
  ctx.window.current_feature = current_copy;
  ctx.window.current_feature_owned = true;
  ctx.window.last_feature_opened = last_copy;
}
