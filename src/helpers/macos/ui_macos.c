#include <stdbool.h>
#include <stddef.h>
#include "core/types.h"
#include "helpers/helpers_ui.h"

bool is_popup_active(WindowHandle hPopupWnd) {
  (void)hPopupWnd;
  return false;
}

void ui_request_popup_repaint(void) {}

void ui_flush_popup_repaint(void) {}

void ui_legacy_sync_repaint(void) {}

void ui_get_current_text_edit(char *buffer, size_t cap) {
  if (!buffer || cap == 0)
    return;
  buffer[0] = '\0';
}

void ui_set_text(const char *text) { (void)text; }

int ui_get_cursor_position(void) { return 0; }

void ui_set_cursor_position(int position) { (void)position; }
