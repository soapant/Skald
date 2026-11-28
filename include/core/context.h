#ifndef CONTEXT_H
#define CONTEXT_H

#include <stdbool.h>

#include "core/types.h"
#include "core/types/window.h"
#include "core/types/prompt.h"

typedef struct {
  bool in_enter;
  bool pending;
  bool created;
  PromptSpec pending_subwindow;
} SubwindowInfo;

typedef struct {
  bool active;
  bool capturing;
  bool spec_valid;
  PromptSpec spec;
  PromptState *state;
  char *filter;
} HeadlessDispatch;

typedef struct {
  WindowHandle hPopupWnd;
  bool selection_complete;
  bool auto_enter_pending;
  bool window_override_in_progress;
  const char *initial_text_pending;
  bool editbox_placed;
  bool listbox_placed;
  bool band_active;
  char output_buffer[1024];
  char *current_feature;
  bool current_feature_owned;
  char *last_feature_opened;
  const char *title;
  const PromptCallbacks *prompt_callbacks;
  HeadlessDispatch headless;
  SubwindowInfo subwindow;
  long long last_popup_pop_ms;
} WindowContext;

typedef struct {
  WindowContext window;
} SkaldContext;

SkaldContext *SkaldContext_Get(void);

void window_set_current_feature(const char *name);

#endif
