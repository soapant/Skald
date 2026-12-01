#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "helpers/helpers_ui.h"
#include "core/listbox_hover.h"
#include "core/types.h"
#include "core/types/prompt.h"

static int ui_nav_next_selectable(const ListBox *lb, int index, int dir) {
  if (!lb || lb->item_count <= 0)
    return -1;
  if (index < 0)
    index = dir > 0 ? 0 : lb->item_count - 1;
  if (index >= lb->item_count)
    index = dir > 0 ? lb->item_count - 1 : 0;
  for (int i = 0; i < lb->item_count; i++) {
    int idx = index + i * dir;
    if (idx < 0 || idx >= lb->item_count)
      break;
    if (listbox_info_row_selectable(lb, idx))
      return idx;
  }
  return -1;
}

void ui_set_selection(ListBox *lb, int index) {
  if (!lb)
    return;
  if (index >= 0 && !listbox_info_row_selectable(lb, index)) {
    int n = ui_nav_next_selectable(lb, index, 1);
    if (n < 0)
      n = ui_nav_next_selectable(lb, index, -1);
    index = n;
  }
  if (lb->selected_index == index)
    return;
  lb->text_hscroll = 0;
  lb->selected_index = index;
  lb->selected_text = listbox_info_row(lb, index);
  ui_request_repaint();
}

typedef struct {
  int update_depth;
  int visible_count;
  bool repaint_pending;
} UiNavRegistry;

static UiNavRegistry g_ui_nav;

#define lb_update_depth g_ui_nav.update_depth
#define lb_visible_count g_ui_nav.visible_count
#define lb_repaint_pending g_ui_nav.repaint_pending

void ui_begin_update(void) { lb_update_depth++; }

void ui_end_update(void) {
  if (lb_update_depth > 0)
    lb_update_depth--;
  if (lb_update_depth == 0 && lb_repaint_pending) {
    lb_repaint_pending = false;
    ui_request_popup_repaint();
  }
}

void ui_request_repaint(void) {
  if (lb_update_depth > 0) {
    lb_repaint_pending = true;
    return;
  }
  ui_request_popup_repaint();
}

void ui_set_count(ListBox *lb, int count) {
  if (lb)
    lb->item_count = count;
  ui_request_repaint();
}

int ui_get_view_top(const ListBox *lb) { return lb ? lb->view_offset : 0; }

int ui_get_visible_count(void) { return lb_visible_count; }

void ui_set_visible_count(int count) { lb_visible_count = count; }

void ui_navigate_to(ListBox *lb, int index) {
  if (!lb)
    return;
  int count = lb->item_count;
  if (count <= 0) {
    lb->selected_index = -1;
    lb->text_hscroll = 0;
    ui_request_repaint();
    return;
  }
  if (index >= count)
    index = count - 1;
  if (index == -1) {
    lb->selected_index = -1;
    lb->text_hscroll = 0;
    ui_request_repaint();
    return;
  }
  if (!listbox_info_row_selectable(lb, index)) {
    int dir;
    if (index > lb->selected_index)
      dir = 1;
    else if (index < lb->selected_index)
      dir = -1;
    else {
      int up = ui_nav_next_selectable(lb, index, -1);
      int dn = ui_nav_next_selectable(lb, index, 1);
      if (up < 0 && dn < 0) {
        listbox_scroll_to_selection(lb);
        ui_request_repaint();
        return;
      }
      if (up < 0) {
        index = dn;
        goto nav_resolved;
      }
      if (dn < 0) {
        index = up;
        goto nav_resolved;
      }
      int du = index - up;
      int dd = dn - index;
      index = (dd <= du) ? dn : up;
      goto nav_resolved;
    }
    int n = ui_nav_next_selectable(lb, index, dir);
    if (n < 0)
      n = ui_nav_next_selectable(lb, index, -dir);
    if (n < 0) {
      listbox_scroll_to_selection(lb);
      ui_request_repaint();
      return;
    }
    index = n;
  }
nav_resolved:
  int old_sel = lb->selected_index;
  if (old_sel == index) {
    listbox_scroll_to_selection(lb);
    return;
  }
  lb->text_hscroll = 0;
  lb->selected_index = index;
  lb->selected_text = listbox_info_row(lb, index);
  listbox_scroll_to_selection(lb);
  ui_request_repaint();
}

void ui_navigate_up(ListBox *lb) {
  ui_begin_update();
  listbox_navigate_up(lb);
  ui_end_update();
}

void ui_navigate_down(ListBox *lb) {
  ui_begin_update();
  listbox_navigate_down(lb);
  ui_end_update();
}
