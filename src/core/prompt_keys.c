#include "core/edit_state.h"
#include "core/prompt_keys.h"
#include "helpers/helpers_key.h"
#include "helpers/helpers_text.h"

#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "core/context.h"
#include "core/editbox.h"
#include "core/focus.h"
#include "core/types/prompt.h"
#include "core/types/window.h"
#include "core/window_manager.h"
#include "platform/wm_platform.h"
#include "deps/log.h"
#include "core/listbox_hover.h"
#include "config_values.h"
#include "platform/draw.h"
#include "core/prompt_geometry.h"
#include "helpers/helpers_edit_buffer.h"
#include "helpers/helpers_input_state.h"
#include "platform/platform.h"
#include "helpers/helpers_ui.h"
#include "core/types/keys.h"

void prompt_refresh(PromptState *state) {
  if (!state) {
    return;
  }
  SkaldContext *ctx = SkaldContext_Get();
  const PromptCallbacks *cb = state->callbacks
                                  ? state->callbacks
                                  : (ctx ? ctx->window.prompt_callbacks : NULL);
  if (cb && cb->refresh) {
    cb->refresh(state);
  }
}

static bool prompt_primary_editbox_active(PromptState *state) {
  if (!state || state->editbox_count == 0)
    return true;
  if (state->active_editbox < 0 ||
      state->active_editbox >= state->editbox_count)
    return false;
  return state->editboxes[state->active_editbox].primary;
}

static void prompt_refresh_typing(PromptState *state) {
  if (!prompt_primary_editbox_active(state))
    return;
  editbox_registry_sync(state);
  prompt_refresh(state);
}

static bool widget_focus(void) {
  FocusKind kind = focus_kind();
  return kind == FOCUS_KIND_BUTTON || kind == FOCUS_KIND_CHECKBOX ||
         kind == FOCUS_KIND_SLIDER || kind == FOCUS_KIND_CUSTOM;
}

static bool editbox_focused(const PromptState *state) {
  return focus_kind() == FOCUS_KIND_EDITBOX ||
         (state && state->editbox_count == 0);
}

static bool prompt_focus_step(PromptState *state, int dir,
                              FocusDirection spatial) {
  const char *before = focus_name();
  bool moved = focus_move_direction(spatial);
  if (!moved)
    moved = focus_move(dir);
  log_info("keys: focus step spatial=%d dir=%d '%s' -> '%s' (%d)", (int)spatial,
           dir, before ? before : "-", focus_name() ? focus_name() : "-",
           moved ? 1 : 0);
  if (moved)
    prompt_refresh(state);
  return moved;
}

static bool selection(const PromptState *state, int *out_ss, int *out_se) {
  int ss = 0, se = 0;
  if (!edit_state_get_selection(&ss, &se))
    return false;
  if (se < ss) {
    int t = ss;
    ss = se;
    se = t;
  }
  int len = (int)strlen(state->eb->filter);
  if (ss < 0)
    ss = 0;
  if (se > len)
    se = len;
  *out_ss = ss;
  *out_se = se;
  return true;
}

bool prompt_delete_selection(PromptState *state) {
  if (!state)
    return false;
  int ss = 0, se = 0;
  int len = (int)strlen(state->eb->filter);
  if (!selection(state, &ss, &se))
    return false;
  if (se > ss) {
    memmove(state->eb->filter + ss, state->eb->filter + se, len - se + 1);
    state->eb->cursor = ss;
    edit_state_end_selection();
    listbox_focus_by_mouse();
    return true;
  }
  edit_state_end_selection();
  listbox_focus_by_mouse();
  return false;
}

void prompt_insert_text(PromptState *state, const char *text, int len) {
  if (!state || !text || len <= 0) {
    return;
  }
  prompt_delete_selection(state);
  size_t fcur = (size_t)state->eb->cursor;
  edit_buffer_insert_text(
      &(EditBufferInsertText){.buf = state->eb->filter,
                              .cap = sizeof(state->eb->filter),
                              .cursor = &fcur,
                              .text = text,
                              .len = (size_t)len});
  state->eb->cursor = (int)fcur;
  listbox_focus_by_mouse();
  prompt_refresh_typing(state);
}

typedef bool (*PromptEnterFn)(PromptState *state);

static PromptEnterFn prompt_enter_callback_for(const PromptCallbacks *cb,
                                               bool ctrl, bool shift, bool alt,
                                               bool *out_combo) {
  *out_combo = true;
  if (ctrl && shift)
    return cb->ctrl_shift_enter ? cb->ctrl_shift_enter : cb->enter;
  if (ctrl && alt)
    return cb->ctrl_alt_enter ? cb->ctrl_alt_enter : cb->enter;
  if (shift && alt)
    return cb->shift_alt_enter ? cb->shift_alt_enter : cb->enter;
  if (shift)
    return cb->shift_enter ? cb->shift_enter : cb->enter;
  if (ctrl)
    return cb->ctrl_enter ? cb->ctrl_enter : cb->enter;
  *out_combo = false;
  return cb->enter;
}

void prompt_trigger_enter(PromptState *state, bool ctrl, bool shift, bool alt) {
  SkaldContext *ctx = SkaldContext_Get();
  if (!ctx)
    return;
  ctx->window.subwindow.in_enter = true;
  const char *sel = NULL;
  char filter_copy[sizeof(state->eb->filter)];
  if (state->lb && state->lb->selected_index != -1) {
    sel = listbox_info_row(state->lb, state->lb->selected_index);
  } else {
    safe_copy(filter_copy, sizeof(filter_copy), state->eb->filter);
    sel = filter_copy;
  }
  bool combo = false;
  const PromptCallbacks *cb =
      state->callbacks ? state->callbacks : ctx->window.prompt_callbacks;
  PromptEnterFn fn = prompt_enter_callback_for(cb, ctrl, shift, alt, &combo);
  bool should_close = !combo;
  if (fn)
    should_close = fn(state);
  if (should_close) {
    safe_copy(ctx->window.output_buffer, sizeof(ctx->window.output_buffer),
              sel);
  }
  ctx->window.selection_complete = should_close;
  ctx->window.subwindow.in_enter = false;
  prompt_process_pending_subwindow();
}

bool prompt_handle_list_click(PromptState *state, bool ctrl, bool shift,
                              bool alt) {

  if (!state || !state->lb)
    return false;
  int list_top = 0, item_height = 0, visible_count = 0;
  listbox_get_geometry(&list_top, &item_height, &visible_count);
  if (item_height <= 0 || visible_count <= 0)
    return false;
  ListBox *lb = state->lb;
  int mx = 0, my = 0;
  if (!listbox_client_mouse_pos(&mx, &my))
    return false;
  int idx = listbox_row_at_y(&(ListboxRowAtY){.lb = lb,
                                              .list_top = list_top,
                                              .item_height = item_height,
                                              .top_index = lb->view_offset,
                                              .visible_count = visible_count,
                                              .mouse_y = my});
  if (idx < 0)
    return false;
  ui_set_selection(lb, idx);
  prompt_trigger_enter(state, ctrl, shift, alt);
  return true;
}

bool prompt_handle_key(PromptState *state, const PopupKeyEvent *key) {
  if (!state || !key)
    return false;
  log_info("keys: enter vk=%d boxes=%d active=%d", key->vk,
           state->editbox_count, state->active_editbox);
  editbox_registry_tick(state);
  bool handled = false;
  int vk = key->vk;
  bool ctrl = key->ctrl;
  bool shift = key->shift;
  bool alt = key->alt;

  SkaldContext *ctx = SkaldContext_Get();
  if (!ctx) {
    handled = false;
    goto done;
  }

  if (ctx->window.editbox_placed && key_invoke_interceptor(key)) {
    Platform_InvalidatePrompt();
    handled = true;
    goto done;
  }

  if (ctrl && (vk == 'A' || vk == 'a')) {
    int len = (int)strlen(state->eb->filter);
    edit_state_begin_selection(0);
    edit_state_update_selection(len);
    state->eb->cursor = len;
    prompt_refresh_typing(state);
    handled = true;
    goto done;
  }
  if (ctrl && (vk == 'C' || vk == 'c')) {
    int ss = 0, se = 0;
    if (selection(state, &ss, &se)) {
      if (se > ss) {
        char buf[512];
        int n = se - ss;
        if (n >= (int)sizeof(buf))
          n = (int)sizeof(buf) - 1;
        memcpy(buf, state->eb->filter + ss, n);
        buf[n] = '\0';
        Platform_CopyToClipboard(buf);
      }
    }
    handled = true;
    goto done;
  }
  if (vk == VK_BACK) {
    if (prompt_delete_selection(state)) {
      prompt_refresh_typing(state);
      handled = true;
      goto done;
    }
    listbox_focus_by_mouse();
    if (ctrl) {
      state->eb->filter[0] = '\0';
      state->eb->cursor = 0;
    } else {
      size_t fcur = (size_t)state->eb->cursor;
      if (!edit_buffer_backspace_pair(state->eb->filter, &fcur))
        edit_buffer_backspace(state->eb->filter, &fcur);
      state->eb->cursor = (int)fcur;
    }
    listbox_focus_by_mouse();
    prompt_refresh_typing(state);
    handled = true;
    goto done;
  }
  if (vk == VK_ESCAPE) {
    input_state_swallow_escape();
    WindowManager *wm = window_manager_get();
    if (wm && wm->popup_count > 1) {
      window_manager_pop_popup(wm);
      handled = true;
      goto done;
    }
    ctx->window.selection_complete = true;
    handled = true;
    goto done;
  }
  if (vk == VK_RIGHT) {
    if (!editbox_focused(state)) {
      if (state->lb && state->lb->selected_index >= 0 &&
          focus_kind() == FOCUS_KIND_LISTBOX) {
        const char *text = listbox_info_row(state->lb, state->lb->selected_index);
        if (text && text[0]) {
          int tw = Platform_MeasureTextWidth((MeasureTextWidth){
              .text = text, .len = (int)strlen(text), .font_size = FontSize});
          int avail = state->width > 2 * PROMPT_ITEM_TEXT_X
                          ? state->width - 2 * PROMPT_ITEM_TEXT_X
                          : state->width;
          int max_scroll = tw > avail ? tw - avail : 0;
          if (state->lb->text_hscroll < max_scroll) {
            state->lb->text_hscroll += 24;
            if (state->lb->text_hscroll > max_scroll)
              state->lb->text_hscroll = max_scroll;
            prompt_refresh(state);
          }
        }
        handled = true;
        goto done;
      }
      log_info("keys: right -> focus ring");
      prompt_focus_step(state, 1, FOCUS_RIGHT);
      handled = true;
      goto done;
    }
    edit_state_end_selection();
    cursor_forward(&state->eb->cursor, strlen(state->eb->filter));
    handled = true;
    goto done;
  }
  if (vk == VK_LEFT) {
    if (!editbox_focused(state)) {
      if (focus_kind() == FOCUS_KIND_LISTBOX) {
        if (state->lb && state->lb->text_hscroll > 0) {
          state->lb->text_hscroll -= 24;
          if (state->lb->text_hscroll < 0)
            state->lb->text_hscroll = 0;
          prompt_refresh(state);
        }
        handled = true;
        goto done;
      }
      log_info("keys: left -> focus ring");
      prompt_focus_step(state, -1, FOCUS_LEFT);
      handled = true;
      goto done;
    }
    edit_state_end_selection();
    cursor_back(&state->eb->cursor);
    handled = true;
    goto done;
  }
  if (vk == VK_HOME) {
    edit_state_end_selection();
    state->eb->cursor = 0;
    handled = true;
    goto done;
  }
  if (vk == VK_END) {
    edit_state_end_selection();
    state->eb->cursor = (int)strlen(state->eb->filter);
    handled = true;
    goto done;
  }
  if (vk == VK_UP) {
    if (ctrl) {
      state->eb->cursor = 0;
      handled = true;
      goto done;
    }
    if (editbox_wrap_move_vertical(state, -1)) {
      handled = true;
      goto done;
    }
    log_info("keys: up focus='%s' kind=%d entries=%d lb_count=%d",
             focus_name() ? focus_name() : "-", (int)focus_kind(),
             focus_has_entries() ? 1 : 0,
             state->lb ? state->lb->item_count : -1);
    if (widget_focus()) {
      log_info("keys: up -> widget ring");
      prompt_focus_step(state, -1, FOCUS_UP);
      handled = true;
      goto done;
    }
    if (focus_has_entries() && focus_kind() != FOCUS_KIND_LISTBOX) {
      log_info("keys: up -> widget ring fallback");
      prompt_focus_step(state, -1, FOCUS_UP);
      handled = true;
      goto done;
    }
    if (state->lb) {
      int before = state->lb->selected_index;
      int before_offset = state->lb->view_offset;
      log_info("keys: up -> listbox");
      ui_navigate_up(state->lb);
      if (state->lb->selected_index == before &&
          state->lb->view_offset == before_offset && focus_has_entries()) {
        log_info("keys: up -> widget ring (listbox top)");
        if (focus_move(-1))
          prompt_refresh(state);
      }
    }
    handled = true;
    goto done;
  }
  if (vk == VK_DOWN) {
    if (ctrl) {
      state->eb->cursor = (int)strlen(state->eb->filter);
      handled = true;
      goto done;
    }
    if (editbox_wrap_move_vertical(state, 1)) {
      handled = true;
      goto done;
    }
    log_info("keys: down focus='%s' kind=%d entries=%d lb_count=%d",
             focus_name() ? focus_name() : "-", (int)focus_kind(),
             focus_has_entries() ? 1 : 0,
             state->lb ? state->lb->item_count : -1);
    if (widget_focus()) {
      log_info("keys: down -> widget ring");
      prompt_focus_step(state, 1, FOCUS_DOWN);
      handled = true;
      goto done;
    }
    if (focus_has_entries() && focus_kind() != FOCUS_KIND_LISTBOX) {
      log_info("keys: down -> widget ring fallback");
      prompt_focus_step(state, 1, FOCUS_DOWN);
      handled = true;
      goto done;
    }
    if (state->lb) {
      int before = state->lb->selected_index;
      int before_offset = state->lb->view_offset;
      log_info("keys: down -> listbox");
      ui_navigate_down(state->lb);
      if (state->lb->selected_index == before &&
          state->lb->view_offset == before_offset && focus_has_entries()) {
        log_info("keys: down -> widget ring (listbox bottom)");
        if (focus_move(1))
          prompt_refresh(state);
      }
    }
    handled = true;
    goto done;
  }
  if (vk == VK_DELETE) {
    if (prompt_delete_selection(state)) {
      prompt_refresh(state);
      handled = true;
      goto done;
    }
    listbox_focus_by_mouse();
    if (edit_buffer_delete_char(state->eb->filter, &state->eb->cursor)) {
      prompt_refresh(state);
    }
    handled = true;
    goto done;
  }
  if (vk == VK_TAB) {
    log_info("keys: tab shift=%d boxes=%d active=%d", shift ? 1 : 0,
             state->editbox_count, state->active_editbox);
    editbox_registry_cycle(state, shift ? -1 : 1);
    // Hardcoded to the main prompt editbox until prompt-state lookup is exposed
    if (state->lb->selected_index != -1 &&
        strcmp(focus_name(), "editbox:__prompt__") == 0) {
      snprintf(state->eb->filter, sizeof(state->eb->filter), "%s",
               state->lb->selected_text);
      state->eb->cursor = strlen(state->lb->selected_text);
    }
    prompt_refresh(state);
    handled = true;
    goto done;
  }
  if (vk == VK_RETURN) {
    if (widget_focus()) {
      log_info("keys: enter -> activate widget '%s'",
               focus_name() ? focus_name() : "-");
      if (!focus_activate())
        log_warn("keys: enter activation failed for '%s'",
                 focus_name() ? focus_name() : "-");
      prompt_refresh(state);
      handled = true;
      goto done;
    }
    log_info("keys: enter -> prompt callback");
    prompt_trigger_enter(state, ctrl, shift, alt);
    handled = true;
    goto done;
  }
  if ((ctrl) && vk == COPY_SELECTION_KEY) {
    Platform_CopyToClipboard(ctx->window.output_buffer);
    handled = true;
    goto done;
  }
  const PromptCallbacks *pcb =
      state->callbacks ? state->callbacks : ctx->window.prompt_callbacks;
  if (vk == HELP_SCREEN_KEY && ctrl) {
    if (pcb->help)
      pcb->help();
    handled = true;
    goto done;
  }
  if (vk == EDIT_TEXT_KEY && ctrl) {
    if (pcb->edit)
      pcb->edit(state);
    handled = true;
    goto done;
  }
  if (vk == 'V' && ctrl) {
    char *clip = Platform_GetClipboardEntry();
    if (!clip) {
      handled = true;
      goto done;
    }
    clip[strcspn(clip, "\r\n")] = '\0';
    if (clip[0] == '\0') {
      free(clip);
      handled = true;
      goto done;
    }
    prompt_delete_selection(state);
    size_t cur_len = strlen(state->eb->filter);
    size_t clip_len = strlen(clip);
    size_t avail = sizeof(state->eb->filter) - cur_len - 1;
    if (clip_len > avail)
      clip_len = avail;
    if (clip_len > 0) {
      memmove(state->eb->filter + state->eb->cursor + clip_len,
              state->eb->filter + state->eb->cursor,
              cur_len - state->eb->cursor + 1);
      memcpy(state->eb->filter + state->eb->cursor, clip, clip_len);
      state->eb->cursor += (int)clip_len;
    }
    free(clip);
    prompt_refresh_typing(state);
    handled = true;
    goto done;
  }
  if (ctrl) {
    if (vk == VK_OEM_MINUS) {
      FontSize -= 1;
      Platform_ResetUIScale();
      config_save();
      handled = true;
      goto done;
    }
    if (vk == VK_OEM_PLUS) {
      FontSize += 1;
      Platform_ResetUIScale();
      config_save();
      handled = true;
      goto done;
    }
  }
  handled = false;
  goto done;
done:
  editbox_registry_sync(state);
  return handled;
}
