#include <stdatomic.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "helpers/helpers_ui.h"
#include "helpers/helpers_text.h"
#include "core/window_manager.h"
#include "core/draw_state.h"
#include "core/types/window.h"
#include <X11/Xlib.h>

static PromptState *ui_top_prompt(void) {
  WindowManager *wm = window_manager_get();
  if (!wm)
    return NULL;
  Popup *top = window_manager_get_top_popup(wm);
  if (!top || top->type != POPUP_PROMPT || !top->user_data)
    return NULL;
  return (PromptState *)top->user_data;
}

bool is_popup_active(WindowHandle hPopupWnd) {
  (void)hPopupWnd;
  const WindowManager *wm = window_manager_get();
  return wm && wm->popup_count > 0;
}

static atomic_bool ui_repaint_pending = false;
static bool ui_flushing_repaint = false;

void ui_request_popup_repaint(void) {
  atomic_store_explicit(&ui_repaint_pending, true, memory_order_relaxed);
}

void ui_flush_popup_repaint(void) {
  DrawCanvas *ds = draw_state_get();
  if (!atomic_exchange_explicit(&ui_repaint_pending, false,
                                memory_order_relaxed))
    return;
  if (ds->rendering || ui_flushing_repaint) {
    atomic_store_explicit(&ui_repaint_pending, true, memory_order_relaxed);
    return;
  }
  WindowManager *wm = window_manager_get();
  if (!wm)
    return;
  Popup *top = window_manager_get_top_popup(wm);
  if (!top || !top->vtable || !top->vtable->on_render)
    return;
  ui_flushing_repaint = true;
  for (int i = 0; i < 4; i++) {
    top->vtable->on_render(top);
    if (!atomic_exchange_explicit(&ui_repaint_pending, false,
                                  memory_order_relaxed))
      break;
    top = window_manager_get_top_popup(wm);
    if (!top || !top->vtable || !top->vtable->on_render)
      break;
  }
  ui_flushing_repaint = false;
  Display *dpy = wm->display;
  if (dpy)
    XFlush(dpy);
}

void ui_legacy_sync_repaint(void) {}

void ui_get_current_text_edit(char *buffer, size_t cap) {
  if (!buffer || cap == 0) {
    return;
  }
  buffer[0] = '\0';
  const PromptState *prompt = ui_top_prompt();
  if (prompt) {
    snprintf(buffer, cap, "%s", prompt->eb->filter);
    buffer[cap - 1] = '\0';
  }
}

void ui_set_text(const char *text) {
  if (!text)
    text = "";
  PromptState *prompt = ui_top_prompt();
  if (prompt) {
    safe_copy(prompt->eb->filter, sizeof(prompt->eb->filter), text);
    prompt->eb->cursor = (int)strlen(prompt->eb->filter);
  }
}

int ui_get_cursor_position(void) {
  PromptState *prompt = ui_top_prompt();
  return prompt ? (int)prompt->eb->cursor : 0;
}

void ui_set_cursor_position(int position) {
  PromptState *prompt = ui_top_prompt();
  if (prompt) {
    int len = (int)strlen(prompt->eb->filter);
    if (position < 0)
      position = 0;
    if (position > len)
      position = len;
    prompt->eb->cursor = position;
  }
}

void ui_sync_filter_from_edit(void) { ui_top_prompt(); }

void ui_apply_filter_to_edit(void) {
  PromptState *prompt = ui_top_prompt();
  if (prompt)
    prompt->eb->filter[sizeof(prompt->eb->filter) - 1] = '\0';
}

ListBox *ui_get_popup_list_box(void) {
  const PromptState *prompt = ui_top_prompt();
  return prompt ? prompt->lb : NULL;
}

void ui_sync_edit_cursor(int pos) {
  PromptState *prompt = ui_top_prompt();
  if (prompt) {
    int len = (int)strlen(prompt->eb->filter);
    if (pos < 0)
      pos = 0;
    if (pos > len)
      pos = len;
    prompt->eb->cursor = pos;
  }
  ui_set_cursor_position(pos);
}

void ui_edit_get_sel(uint32_t *start, uint32_t *end) {
  if (start)
    *start = 0;
  if (end)
    *end = 0;
}
