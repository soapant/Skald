#include <stdatomic.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "helpers/helpers_ui.h"
#include "helpers/helpers_text.h"
#include "core/window_manager.h"
#include "core/draw_state.h"
#include "core/context.h"
#include "core/listbox_hover.h"
#include "core/prompt_keys.h"
#include "core/types.h"
#include "core/types/window.h"
#include <X11/Xlib.h>
#include "platform/platform.h"

static PromptState *ui_top_prompt(void) {
  WindowManager *wm = WindowManager_Get();
  if (!wm)
    return NULL;
  Popup *top = WindowManager_GetTopPopup(wm);
  if (!top || top->type != POPUP_PROMPT || !top->user_data)
    return NULL;
  return (PromptState *)top->user_data;
}

bool is_popup_active(WindowHandle hPopupWnd) {
  (void)hPopupWnd;
  const WindowManager *wm = WindowManager_Get();
  return wm && wm->popup_count > 0;
}

static atomic_bool ui_repaint_pending = false;
static bool ui_flushing_repaint = false;

void UI_RequestPopupRepaint(void) {
  atomic_store_explicit(&ui_repaint_pending, true, memory_order_relaxed);
}

void UI_FlushPopupRepaint(void) {
  DrawCanvas *ds = draw_state_get();
  if (!atomic_exchange_explicit(&ui_repaint_pending, false,
                                memory_order_relaxed))
    return;
  if (ds->rendering || ui_flushing_repaint) {
    atomic_store_explicit(&ui_repaint_pending, true, memory_order_relaxed);
    return;
  }
  WindowManager *wm = WindowManager_Get();
  if (!wm)
    return;
  Popup *top = WindowManager_GetTopPopup(wm);
  if (!top || !top->vtable || !top->vtable->on_render)
    return;
  ui_flushing_repaint = true;
  top->vtable->on_render(top);
  ui_flushing_repaint = false;
  Display *dpy = wm->display;
  if (dpy)
    XFlush(dpy);
}

void UI_LegacySyncRepaint(void) {}

void UI_GetCurrentTextEdit(char *buffer, size_t cap) {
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

void UI_SetText(const char *text) {
  if (!text)
    text = "";
  PromptState *prompt = ui_top_prompt();
  if (prompt) {
    safe_copy(prompt->eb->filter, sizeof(prompt->eb->filter), text);
    prompt->eb->cursor = (int)strlen(prompt->eb->filter);
  }
}

int UI_GetCursorPosition(void) {
  PromptState *prompt = ui_top_prompt();
  return prompt ? (int)prompt->eb->cursor : 0;
}

void UI_SetCursorPosition(int position) {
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

void UI_SyncFilterFromEdit(void) { ui_top_prompt(); }

void UI_ApplyFilterToEdit(void) {
  PromptState *prompt = ui_top_prompt();
  if (prompt)
    prompt->eb->filter[sizeof(prompt->eb->filter) - 1] = '\0';
}

ListBox *UI_GetPopupListBox(void) {
  const PromptState *prompt = ui_top_prompt();
  return prompt ? prompt->lb : NULL;
}

void UI_SyncEditCursor(int pos) {
  PromptState *prompt = ui_top_prompt();
  if (prompt) {
    int len = (int)strlen(prompt->eb->filter);
    if (pos < 0)
      pos = 0;
    if (pos > len)
      pos = len;
    prompt->eb->cursor = pos;
  }
  UI_SetCursorPosition(pos);
}

void UI_Edit_GetSel(uint32_t *start, uint32_t *end) {
  if (start)
    *start = 0;
  if (end)
    *end = 0;
}
