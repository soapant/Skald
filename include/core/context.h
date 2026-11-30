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

WindowHandle ctx_popup_window(void);
void ctx_set_popup_window(WindowHandle handle);
bool ctx_selection_complete(void);
void ctx_set_selection_complete(bool value);
const PromptCallbacks *ctx_prompt_callbacks(void);
bool ctx_listbox_placed(void);
void ctx_set_listbox_placed(bool value);
bool ctx_editbox_placed(void);
void ctx_set_editbox_placed(bool value);
void ctx_clear_output_buffer(void);
const char *ctx_title(void);
long long ctx_last_popup_pop_ms(void);
void ctx_set_last_popup_pop_ms(long long ms);

void window_set_current_feature(const char *name);
const char *ctx_current_feature(void);

#endif
