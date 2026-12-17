#include "helpers/helpers_text.h"
#include "core/timer.h"
#include <ctype.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdatomic.h>

#include "core/context.h"
#include "core/types/prompt.h"
#include "deps/log.h"
#include "platform/platform.h"
#include "helpers/helpers_ui.h"
#include "core/listbox_hover.h"
#include "config_values.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wundef"
#pragma GCC diagnostic pop
#include "core/window_manager.h"
#include "core/prompt_geometry.h"
#include "core/draw_state.h"
#include "platform/draw.h"
#include "helpers/helpers_input_state.h"
#include "platform/wm_platform.h"

bool cover_scale(CoverScale *argspec) {
  double scale = (double)argspec->tw / (double)argspec->sw;
  double scale_y = (double)argspec->th / (double)argspec->sh;
  if (scale_y > scale)
    scale = scale_y;
  if (scale <= 0.0)
    return 0;
  int w = (int)((double)argspec->sw * scale + 0.5);
  int hgt = (int)((double)argspec->sh * scale + 0.5);
  if (w < 1)
    w = 1;
  if (hgt < 1)
    hgt = 1;
  if (argspec->dw)
    *argspec->dw = w;
  if (argspec->dh)
    *argspec->dh = hgt;
  return 1;
}

Metrics *metrics_get(void) {
  static Metrics m = {0};
  static atomic_int cached_font_size = -1;
  static char cached_font[128];
  int font_size = FontSize;
  const char *font_name = UsedFont ? UsedFont : "";
  if (atomic_load_explicit(&cached_font_size, memory_order_relaxed) !=
          font_size ||
      strcmp(cached_font, font_name) != 0) {
    m.edit_cursor_width = 0;
    m.edit_cursor_height = prompt_caret_height();
    m.editbox_padding = PROMPT_EDIT_INSET;
    m.listbox_padding = prompt_list_bottom_margin();
    m.listbox_item_height = prompt_row_height();
    snprintf(cached_font, sizeof(cached_font), "%s", font_name);
    atomic_store_explicit(&cached_font_size, font_size, memory_order_relaxed);
  }
  return &m;
}

void draw_prompt_separator(DrawPromptSeparator spec) {
  if (!EnableBorders || spec.width <= 0)
    return;
  if (draw_state_get()->suppress_separators)
    return;
  Platform_DrawRectRaw((DrawRectRawSpec){.x = 0,
                                         .y = spec.y,
                                         .w = spec.width,
                                         .h = PROMPT_SEP_W,
                                         .color = rgb_to_hex(COLOR_BORDER),
                                         .radius = 0,
                                         .rounded = false,
                                         .opaque = true,
                                         .thickness = 0,
                                         .filled = true});
}

bool prompt_band_take_placed(void) {
  SkaldContext *ctx = SkaldContext_Get();
  ctx->window.editbox_placed = false;
  ctx->window.listbox_placed = false;
  return ctx->window.band_active;
}

void prompt_band_commit_placed(void) {
  SkaldContext *ctx = SkaldContext_Get();
  ctx->window.band_active = ctx->window.editbox_placed;
}

static bool fuzzy_match(const char *text, const char *pattern) {
  if (!pattern || !pattern[0])
    return true;
  if (!text || !text[0])
    return false;
  while (*pattern && *text) {
    if (tolower((unsigned char)*pattern) == tolower((unsigned char)*text))
      pattern++;
    text++;
  }
  return *pattern == '\0';
}

static int levenshtein(const char *a, const char *b) {
  int la = (int)strlen(a), lb = (int)strlen(b);
  if (abs(la - lb) > 2)
    return 100;
  if (la > 255 || lb > 255)
    return 100;
  int dp[3][256];
  for (int j = 0; j <= lb && j < 256; j++)
    dp[0][j] = j;
  for (int i = 1; i <= la && i < 256; i++) {
    int cur = i % 3, prev = (i + 2) % 3, prev2 = (i + 1) % 3;
    dp[cur][0] = i;
    for (int j = 1; j <= lb && j < 256; j++) {
      int cost =
          tolower((unsigned char)a[i - 1]) == tolower((unsigned char)b[j - 1])
              ? 0
              : 1;
      int v = dp[prev][j] + 1;
      if (dp[cur][j - 1] + 1 < v)
        v = dp[cur][j - 1] + 1;
      if (dp[prev][j - 1] + cost < v)
        v = dp[prev][j - 1] + cost;
      if (i > 1 && j > 1 &&
          tolower((unsigned char)a[i - 1]) ==
              tolower((unsigned char)b[j - 2]) &&
          tolower((unsigned char)a[i - 2]) ==
              tolower((unsigned char)b[j - 1])) {
        if (dp[prev2][j - 2] + 1 < v)
          v = dp[prev2][j - 2] + 1;
      }
      dp[cur][j] = v;
    }
  }
  return dp[la % 3][lb];
}

static bool fuzzy_match_with_typo(const char *text, const char *pattern) {
  if (fuzzy_match(text, pattern))
    return true;
  if (!text || !pattern)
    return false;
  if (strlen(pattern) < 3)
    return false;
  int dist = levenshtein(text, pattern);
  if (dist <= 1)
    return true;
  if (strlen(pattern) >= 4 && dist == 2)
    return true;
  return false;
}

static int fuzzy_score(const char *text, const char *pattern) {
  if (!pattern || !pattern[0])
    return 0;
  if (!text || !text[0])
    return 1000000;
  int score = 0;
  int last = -1;
  int consecutive = 0;
  int pos = 0;
  int tlen = (int)strlen(text);
  for (int i = 0; pattern[i]; i++) {
    char pc = tolower((unsigned char)pattern[i]);
    bool found = false;
    for (int j = pos; text[j]; j++) {
      if (tolower((unsigned char)text[j]) == pc) {
        if (last >= 0) {
          int gap = j - last - 1;
          score += gap * 5;
          if (gap == 0)
            consecutive++;
        } else {
          score += j * 2;
        }
        if (j == 0 || text[j - 1] == ' ' || text[j - 1] == '/' ||
            text[j - 1] == '_' || text[j - 1] == '-' || text[j - 1] == '.')
          score -= 3;
        last = j;
        pos = j + 1;
        found = true;
        break;
      }
    }
    if (!found)
      return 1000000;
  }
  score -= consecutive * 4;
  score += tlen / 8;
  return score;
}

static void populate_capture_selection(ListBox *lb, char *out_text,
                                       size_t out_size, int *out_sel) {
  int current_sel = lb->selected_index;
  if (out_sel)
    *out_sel = current_sel;
  if (out_text && out_size > 0) {
    out_text[0] = '\0';
    const char *cur = listbox_info_row(lb, current_sel);
    if (cur && listbox_info_row_selectable(lb, current_sel)) {
      lb->selected_text = cur;
      safe_copy(out_text, out_size, cur);
    } else if (lb->selected_text && lb->selected_text[0]) {
      /* Keep previous selectable text for restoration when selection landed on
         a non-selectable row (e.g. header). */
      safe_copy(out_text, out_size, lb->selected_text);
    } else if (cur) {
      safe_copy(out_text, out_size, cur);
    }
  }
}

static void populate_clean_filter(const char *filter, char *clean_filter,
                                  size_t size) {
  clean_filter[0] = '\0';
  if (!filter)
    return;
  while (*filter && isspace((unsigned char)*filter))
    filter++;
  size_t j = 0;
  bool last_was_space = false;
  for (size_t i = 0; filter[i] && j + 1 < size; i++) {
    char c = filter[i];
    if (isspace((unsigned char)c)) {
      if (!last_was_space) {
        clean_filter[j++] = ' ';
        last_was_space = true;
      }
    } else {
      clean_filter[j++] = c;
      last_was_space = false;
    }
  }
  while (j > 0 && clean_filter[j - 1] == ' ')
    j--;
  clean_filter[j] = '\0';
}

static void normalize_for_match(const char *src, char *dst, size_t dst_size) {
  if (!src || !dst || dst_size == 0) {
    if (dst && dst_size)
      dst[0] = '\0';
    return;
  }
  while (*src && isspace((unsigned char)*src))
    src++;
  size_t j = 0;
  bool last_was_space = false;
  for (size_t i = 0; src[i] && j + 1 < dst_size; i++) {
    char c = src[i];
    if (isspace((unsigned char)c)) {
      if (!last_was_space) {
        dst[j++] = ' ';
        last_was_space = true;
      }
    } else {
      dst[j++] = c;
      last_was_space = false;
    }
  }
  while (j > 0 && dst[j - 1] == ' ')
    j--;
  dst[j] = '\0';
}

static bool
populate_item_matches(const char *search_text, const char *clean_filter,
                      bool (*filter_match)(const char *, const char *)) {
  if (filter_match)
    return filter_match(search_text, clean_filter);
  char norm_search[1024];
  normalize_for_match(search_text, norm_search, sizeof(norm_search));
  if (string_starts_with_ci(SkaldContext_Get()->window.current_feature,
                            "center")) {
    return fuzzy_match_with_typo(norm_search, clean_filter);
  }
  return string_contains_ci(norm_search, clean_filter);
}

static int populate_filter(ListBox *lb, const char **items, int item_count,
                           const char *clean_filter,
                           bool (*filter_match)(const char *, const char *),
                           bool (*item_selectable)(int item_index)) {
  int total_matches = 0;
  if (!listbox_info_ensure_matches(lb, item_count))
    return 0;
  bool empty_filter = (clean_filter[0] == '\0');
  for (int i = 0; i < item_count; i++) {
    if (!items[i])
      continue;
    bool selectable = !item_selectable || item_selectable(i);
    if (empty_filter) {
      lb->matching_indices[total_matches++] = i;
      continue;
    }
    if (!selectable)
      continue;
    if (populate_item_matches(items[i], clean_filter, filter_match)) {
      lb->matching_indices[total_matches++] = i;
    }
  }
  return total_matches;
}

static void populate_rank_matches(ListBox *lb, const char **items,
                                  const char *clean_filter, int total_matches,
                                  int (*item_rank)(int item_index),
                                  bool (*item_selectable)(int item_index)) {
  bool has_nonselectable = false;
  if (item_selectable) {
    for (int i = 0; i < total_matches; i++) {
      if (!item_selectable(lb->matching_indices[i])) {
        has_nonselectable = true;
        break;
      }
    }
  }
  if (clean_filter[0] == '\0' && !has_nonselectable && !item_rank)
    return;
  if (total_matches <= 1)
    return;
  int *scores = (int *)malloc((size_t)total_matches * sizeof(*scores));
  if (!scores)
    return;
  for (int i = 0; i < total_matches; i++) {
    int idx = lb->matching_indices[i];
    const char *txt = items[idx] ? items[idx] : "";
    if (clean_filter[0] == '\0')
      scores[i] = i;
    else if (fuzzy_match(txt, clean_filter))
      scores[i] = fuzzy_score(txt, clean_filter);
    else
      scores[i] = 500 + levenshtein(txt, clean_filter) * 20;
  }
  for (int i = 0; i < total_matches - 1; i++)
    for (int j = i + 1; j < total_matches; j++) {
      int ri = item_rank ? item_rank(lb->matching_indices[i]) : 0;
      int rj = item_rank ? item_rank(lb->matching_indices[j]) : 0;
      if (rj < ri || (rj == ri && scores[j] < scores[i])) {
        int tm = lb->matching_indices[i];
        lb->matching_indices[i] = lb->matching_indices[j];
        lb->matching_indices[j] = tm;
        int ts = scores[i];
        scores[i] = scores[j];
        scores[j] = ts;
      }
    }
  free(scores);
}

static void populate_ensure_matches(ListBox *lb, int item_count,
                                    const char *clean_filter,
                                    int *total_matches) {
  if (*total_matches == 0 && item_count > 0 && strlen(clean_filter) == 0) {
    int force_count = (item_count < 30) ? item_count : 30;
    if (!listbox_info_ensure_matches(lb, force_count))
      return;
    for (int i = 0; i < force_count; i++) {
      lb->matching_indices[*total_matches] = i;
      (*total_matches)++;
    }
  }
}

static void populate_build_cache(ListBox *lb, const char **items,
                                 int total_matches,
                                 bool (*item_selectable)(int item_index)) {
  lb->item_count = 0;
  if (total_matches <= 0)
    return;
  if (!listbox_info_ensure_rows(lb, total_matches)) {
    lb->item_count = 0;
    return;
  }
  for (int i = 0; i < total_matches; i++) {
    int raw_data_index = lb->matching_indices[i];
    if (!items[raw_data_index])
      continue;
    if (!listbox_info_set_row(lb, lb->item_count, items[raw_data_index]))
      continue;
    listbox_info_set_row_selectable(lb, lb->item_count,
                                    !item_selectable ||
                                        item_selectable(raw_data_index));
    lb->item_count++;
  }
}

static void populate_update_ui(ListBox *lb, int total_matches,
                               const char *filter, int prev_sel,
                               const char *prev_text) {
  ui_set_count(lb, total_matches);
  bool has_filter = filter && filter[0] != '\0';
  size_t flen = filter ? strlen(filter) : 0;
  size_t cmp =
      flen + 1 < sizeof(lb->last_filter) ? flen + 1 : sizeof(lb->last_filter);
  bool same_filter = has_filter && strncmp(lb->last_filter, filter, cmp) == 0;
  int first_sel = -1, last_sel = -1;
  for (int i = 0; i < total_matches; i++) {
    if (listbox_info_row_selectable(lb, i)) {
      if (first_sel < 0)
        first_sel = i;
      last_sel = i;
    }
  }
  if (total_matches != 0 && has_filter && !same_filter) {
    ui_set_selection(lb, first_sel);
  } else if (lb->selected_index >= 0) {
    int sel = lb->selected_index;
    if (sel >= total_matches)
      sel = last_sel;
    if (sel >= 0 && !listbox_info_row_selectable(lb, sel)) {
      int dir =
          (prev_sel >= 0 && prev_sel != sel) ? ((sel > prev_sel) ? 1 : -1) : 0;
      if (dir == 0 && prev_text && prev_text[0]) {
        for (int i = 0; i < total_matches; i++) {
          const char *txt = listbox_info_row(lb, i);
          if (txt && strcmp(txt, prev_text) == 0) {
            if (i > sel)
              dir = -1;
            else if (i < sel)
              dir = 1;
            break;
          }
        }
      }
      if (dir == 0) {
        int up = -1, dn = -1;
        for (int i = sel - 1; i >= 0; i--)
          if (listbox_info_row_selectable(lb, i)) {
            up = i;
            break;
          }
        for (int i = sel + 1; i < total_matches; i++)
          if (listbox_info_row_selectable(lb, i)) {
            dn = i;
            break;
          }
        if (up >= 0 && dn >= 0)
          sel = (dn - sel <= sel - up) ? dn : up;
        else
          sel = up >= 0 ? up : dn;
      } else {
        int n = -1;
        for (int i = sel + dir; i >= 0 && i < total_matches; i += dir)
          if (listbox_info_row_selectable(lb, i)) {
            n = i;
            break;
          }
        if (n < 0)
          for (int i = sel - dir; i >= 0 && i < total_matches; i -= dir)
            if (listbox_info_row_selectable(lb, i)) {
              n = i;
              break;
            }
        sel = n;
      }
    }
    if (sel >= 0)
      ui_navigate_to(lb, sel);
    else
      ui_set_selection(lb, first_sel);
  } else if (prev_text && prev_text[0]) {
    int found = -1;
    for (int i = 0; i < total_matches; i++) {
      const char *txt = listbox_info_row(lb, i);
      if (txt && strcmp(txt, prev_text) == 0 &&
          listbox_info_row_selectable(lb, i)) {
        found = i;
        break;
      }
    }
    ui_set_selection(lb, found >= 0 ? found : first_sel);
  } else {
    ui_set_selection(lb, -1);
  }
  lb->selected_text = listbox_info_row(lb, lb->selected_index);
  if (filter)
    safe_copy(lb->last_filter, sizeof(lb->last_filter), filter);
  else
    lb->last_filter[0] = '\0';
  listbox_scroll_to_selection(lb);
  if (total_matches == 0) {
    Platform_DismissDisplayMessage();
  }
}

void populate_listbox(PopulateListbox *argspec) {
  populate_listbox_ranked(
      &(PopulateListboxRanked){.lb = argspec->lb,
                               .filter = argspec->filter,
                               .items = argspec->items,
                               .item_count = argspec->item_count,
                               .filter_match = argspec->filter_match,
                               .item_rank = argspec->item_rank,
                               .item_selectable = argspec->item_selectable});
}

void populate_listbox_ranked(PopulateListboxRanked *argspec) {
  if (!argspec->lb)
    return;

  ui_begin_update();
  if (!argspec->filter)
    argspec->filter = "";
  int current_sel;
  char current_text[256];
  populate_capture_selection(argspec->lb, current_text, sizeof(current_text),
                             &current_sel);

  char clean_filter[256];
  populate_clean_filter(argspec->filter, clean_filter, sizeof(clean_filter));
  int total_matches = 0;

  total_matches = populate_filter(
      argspec->lb, argspec->items, argspec->item_count, clean_filter,
      argspec->filter_match, argspec->item_selectable);

  populate_rank_matches(argspec->lb, argspec->items, clean_filter,
                        total_matches, argspec->item_rank,
                        argspec->item_selectable);

  populate_ensure_matches(argspec->lb, argspec->item_count, clean_filter,
                          &total_matches);

  populate_build_cache(argspec->lb, argspec->items, total_matches,
                       argspec->item_selectable);

  populate_update_ui(argspec->lb, total_matches, argspec->filter, current_sel,
                     current_text);

  argspec->lb->total_matches = total_matches;

  log_info("populate_listbox completed for filter='%s'",
           argspec->filter ? argspec->filter : "");
  ui_end_update();
}

SlotRect message_slot_to_rect(MessageSlot slot, int prompt_gap) {
  SlotRect out;
  int h_slot = 1;
  int v_slot = 1;
  int gap = MessageScreenGap;
  int outward = 0;
  int x = 0, y = 0, w = 0, h = 0;
  int mox = 0, moy = 0, mow = 0, moh = 0;
  window_manager_get_main_monitor_geometry(&mox, &moy, &mow, &moh);
  if (mow <= 0)
    mow = 1920;
  if (moh <= 0)
    moh = 1080;
  if (slot >= TOP_LEFT_RELATIVE && slot <= BOTTOM_RIGHT_RELATIVE) {
    if (prompt_gap > 0)
      gap = prompt_gap;
    outward = 1;
    window_manager_get_prompt_bounds(&x, &y, &w, &h);
    if (w <= 0 || h <= 0) {
      x = mox;
      y = moy;
      w = mow;
      h = moh;
    }
    slot = (MessageSlot)(slot - TOP_LEFT_RELATIVE + TOP_LEFT);
  } else {
    x = mox;
    y = moy;
    w = mow;
    h = moh;
  }
  if (slot >= TOP_LEFT && slot <= BOTTOM_RIGHT) {
    int idx = slot - TOP_LEFT;
    h_slot = idx % 3;
    v_slot = idx / 3;
  }
  out.x = x;
  out.y = y;
  out.w = w;
  out.h = h;
  out.h_slot = h_slot;
  out.v_slot = v_slot;
  out.gap = gap;
  out.outward = outward;
  return out;
}

void display_message_slot(const MessageSlotSpec *spec) {
  if (!spec)
    return;
  const char *message = spec->message;
  void (*render)(void *ud) = spec->render;
  if (!message)
    message = "";
  if (!message[0] && !render)
    return;
  SlotRect r = message_slot_to_rect(spec->slot, spec->prompt_gap);
  Platform_DisplayMessageAnchored(
      (AnchoredMessage){.message = message,
                        .x = r.x,
                        .y = r.y,
                        .w = r.w,
                        .h = r.h,
                        .h_slot = r.h_slot,
                        .v_slot = r.v_slot,
                        .gap = r.gap,
                        .outward = r.outward,
                        .max_width = spec->max_w,
                        .max_height = spec->max_h,
                        .timeout = spec->timeout,
                        .color = spec->color,
                        .no_bg = spec->no_bg,
                        .render = render,
                        .render_data = spec->render_data,
                        .width = spec->win_w,
                        .height = spec->win_h,
                        .name = spec->name,
                        .rounded = spec->rounded,
                        .radius = spec->radius,
                        .fps = spec->fps});
}

void listbox_compute_layout(ListboxComputeLayout *argspec) {

  if (!argspec->out) {
    return;
  }
  memset(argspec->out, 0, sizeof(*argspec->out));
  if (!argspec->spec) {
    return;
  }

  argspec->out->y0 = argspec->spec->y ? argspec->spec->y : argspec->default_y0;
  argspec->out->item_h = argspec->item_h > 0 ? argspec->item_h : 1;
  argspec->out->list_h =
      argspec->spec->h
          ? argspec->spec->h
          : (argspec->popup_h > 0 ? (argspec->popup_h - argspec->out->y0 -
                                     prompt_list_bottom_margin())
                                  : PROMPT_CUSTOM_FALLBACK_LIST_H);
  if (!argspec->spec->x && !argspec->spec->w) {
    argspec->out->bx = PROMPT_SEL_X;
    argspec->out->bw =
        (argspec->popup_w > 0 ? argspec->popup_w : PROMPT_CUSTOM_FALLBACK_W) -
        PROMPT_SEL_W_SHRINK;
    argspec->out->fw = argspec->popup_w > 0 ? argspec->popup_w : PromptW;
    argspec->out->fh = argspec->popup_h > 0 ? argspec->popup_h : PromptH;
  } else {
    argspec->out->bx = argspec->spec->x + PROMPT_SEL_INSET;
    argspec->out->bw =
        (argspec->spec->w ? argspec->spec->w : PROMPT_CUSTOM_FALLBACK_LIST_W) -
        2;
    argspec->out->fw = argspec->spec->w ? argspec->spec->w : PromptW;
    argspec->out->fh = argspec->spec->h ? argspec->spec->h : PromptH;
  }
  int visible =
      (argspec->out->list_h + argspec->out->item_h - 1) / argspec->out->item_h;
  if (visible < 1)
    visible = 1;
  if (argspec->count > 0 && visible > argspec->count)
    visible = argspec->count;
  argspec->out->visible = visible;
}

bool terminal_guard(const char *working_dir, const char *extra_args) {
  if (!working_dir) {
    log_error("working_dir is NULL extra_args='%s'",
              extra_args ? extra_args : "null");
    return false;
  }
  if (!UsedTerminal || !UsedTerminal[0]) {
    log_error("UsedTerminal not configured working_dir='%s' extra_args='%s'",
              working_dir, extra_args ? extra_args : "null");
    return false;
  }
  return true;
}

void prompt_process_pending_subwindow(void) {
  SkaldContext *_c = SkaldContext_Get();
  if (!_c || !_c->window.subwindow.pending)
    return;
  _c->window.subwindow.pending = false;
  _c->window.subwindow.created = true;
  _c->window.selection_complete = false;
  WindowManager *wm = window_manager_get();
  if (wm && wm->popup_count > 1)
    window_manager_pop_popup(wm);
  Popup *p = prompt_popup_create(wm, &_c->window.subwindow.pending_subwindow);
  if (p && p->vtable && p->vtable->on_render)
    p->vtable->on_render(p);
  Platform_PromptFlushDisplay(wm);
}

static int prompt_run_depth;

char *prompt_user_run(WindowManager *wm, const PromptSpec *spec) {
  SkaldContext *_ctx = SkaldContext_Get();
  if (_ctx)
    _ctx->window.subwindow.created = false;
  if (!wm || !spec)
    return NULL;
  log_info("prompt_user_run started wm=%p spec=%p", wm, spec);
  if (spec->subwindow) {
    SkaldContext *_c = SkaldContext_Get();
    if (_c && _c->window.subwindow.in_enter) {
      _c->window.subwindow.pending = true;
      _c->window.subwindow.pending_subwindow = *spec;
      _c->window.subwindow.pending_subwindow.subwindow = false;
      _c->window.subwindow.created = false;
      return NULL;
    }
    if (wm->popup_count > 1) {
      return NULL;
    }
    PromptSpec heap_spec = *spec;
    heap_spec.subwindow = false;
    (void)prompt_popup_create(wm, &heap_spec);
    return NULL;
  }
  if (prompt_run_depth > 0 && AllowMultiplePromptWindows) {
    Popup *extra = prompt_popup_create(wm, spec);
    if (extra && extra->vtable && extra->vtable->on_render)
      extra->vtable->on_render(extra);
    Platform_PromptFlushDisplay(wm);
    return NULL;
  }
  const Popup *popup = prompt_popup_create(wm, spec);
  if (!popup)
    return NULL;
  prompt_run_depth++;
  long long last_tick = 0;
  int last_mx = 0, last_my = 0;
  int last_btn = -1;
  while (window_manager_is_running(wm)) {
    bool _still_open = false;
    for (int _i = 0; _i < wm->popup_count; _i++) {
      if (wm->popups[_i] == popup) {
        _still_open = true;
        break;
      }
    }
    if (!_still_open)
      break;
    window_manager_process_events(wm);
    bool mouse_changed = false;
    int mx = 0, my = 0;
    if (Platform_GetMousePos(&mx, &my)) {
      listbox_publish_mouse_pos(mx, my);
      int btn = input_mouse_state_down(MOUSE_BTN_LEFT) ? 1 : 0;
      if (mx != last_mx || my != last_my || btn != last_btn) {
        last_mx = mx;
        last_my = my;
        last_btn = btn;
        mouse_changed = true;
      }
    }
    Popup *mouse_top = window_manager_get_top_popup(wm);
    if (mouse_changed && mouse_top && mouse_top->vtable &&
        mouse_top->vtable->on_render) {
      mouse_top->vtable->on_render(mouse_top);
      Platform_PromptFlushDisplay(wm);
    }
    int fps = window_manager_top_popup_fps(wm);
    if (fps > 0) {
      long long now = Platform_GetWallClockMs();
      long long interval = 1000 / fps;
      if (interval < 1)
        interval = 1;
      if (now - last_tick >= interval) {
        last_tick = now;
        window_manager_render_tick(wm);
        Platform_PromptFlushDisplay(wm);
      }
    }
  }
  {
    bool _still_open = false;
    for (int _i = 0; _i < wm->popup_count; _i++) {
      if (wm->popups[_i] == popup) {
        _still_open = true;
        break;
      }
    }
    if (_still_open) {
      const SkaldContext *_ctx2 = SkaldContext_Get();
      if (!_ctx2 || !_ctx2->window.subwindow.created)
        window_manager_pop_popup(wm);
    }
  }
  prompt_run_depth--;
  Platform_PromptFlushDisplay(wm);
  SkaldContext *_c = SkaldContext_Get();
  return _c->window.output_buffer[0] ? _c->window.output_buffer : NULL;
}

int draw_thickness_px(float thickness) {
  if (thickness <= 0.0f)
    return 0;
  int px = (int)(thickness + 0.5f);
  if (px < 1)
    px = 1;
  if (px > 255)
    px = 255;
  return px;
}

void update_text_caret(void) {
  WindowManager *wm = window_manager_get();
  Popup *top = wm ? window_manager_get_top_popup(wm) : NULL;
  if (top && top->vtable && top->vtable->on_render) {
    top->vtable->on_render(top);
    Platform_PromptFlushDisplay(wm);
  }
}

void set_transparent_window(bool on) { draw_state_get()->transparent = on; }

bool get_transparent_window(void) { return draw_state_get()->transparent; }

void set_draw_bg_color(unsigned long hex) {
  draw_state_get()->bg_override = hex;
}

unsigned long get_draw_bg_color(void) { return draw_state_get()->bg_override; }

void begin_measure(void) { draw_state_begin_measure(); }

void end_measure(int *out_w, int *out_h) {
  draw_state_end_measure(out_w, out_h);
}

void get_last_measure_origin(int *out_x, int *out_y) {
  if (out_x)
    *out_x = draw_state_get()->meas_origin_x;
  if (out_y)
    *out_y = draw_state_get()->meas_origin_y;
}

void set_draw_offset(int dx, int dy) {
  draw_state_get()->off_x = dx;
  draw_state_get()->off_y = dy;
}

void get_draw_offset(int *out_x, int *out_y) {
  if (out_x)
    *out_x = draw_state_get()->off_x;
  if (out_y)
    *out_y = draw_state_get()->off_y;
}

int draw_line_prep(DrawLinePrep *argspec) {
  int t = draw_thickness_px(argspec->spec->thickness);
  if (t < 1)
    t = 1;
  *argspec->x1 = argspec->spec->x1 + argspec->off_x;
  *argspec->y1 = argspec->spec->y1 + argspec->off_y;
  *argspec->x2 = argspec->spec->x2 + argspec->off_x;
  *argspec->y2 = argspec->spec->y2 + argspec->off_y;
  int bx = *argspec->x1 < *argspec->x2 ? *argspec->x1 : *argspec->x2;
  int by = *argspec->y1 < *argspec->y2 ? *argspec->y1 : *argspec->y2;
  int bw = (*argspec->x1 > *argspec->x2 ? *argspec->x1 - *argspec->x2
                                        : *argspec->x2 - *argspec->x1) +
           t;
  int bh = (*argspec->y1 > *argspec->y2 ? *argspec->y1 - *argspec->y2
                                        : *argspec->y2 - *argspec->y1) +
           t;
  draw_measure_track(bx - t / 2, by - t / 2, bw, bh);
  return t;
}

int draw_circle_prep(DrawCirclePrep *argspec) {
  int t = draw_thickness_px(argspec->spec->thickness);
  *argspec->cx = argspec->spec->cx + argspec->off_x;
  *argspec->cy = argspec->spec->cy + argspec->off_y;
  draw_measure_track(*argspec->cx - argspec->spec->radius,
                     *argspec->cy - argspec->spec->radius,
                     argspec->spec->radius * 2, argspec->spec->radius * 2);
  return t;
}

int bg_tile_lru_pick(BgTileLruPick *argspec) {
  int i;
  for (i = 0; i < argspec->count; i++)
    if (argspec->is_empty((const char *)argspec->slots +
                          (size_t)i * argspec->stride))
      return i;

  int oldest = 0;
  for (i = 1; i < argspec->count; i++) {
    const void *cand =
        (const char *)argspec->slots + (size_t)i * argspec->stride;
    const void *best =
        (const char *)argspec->slots + (size_t)oldest * argspec->stride;
    if (argspec->stamp(cand) < argspec->stamp(best))
      oldest = i;
  }
  return oldest;
}

int text_centered_top(int y, int h, int line_h) { return y + (h - line_h) / 2; }

void draw_text_centered_impl(const DrawTextCentered *spec, int line_height) {
  int tw = Platform_MeasureTextWidth(
      (MeasureTextWidth){.text = spec->text,
                         .len = (int)strlen(spec->text),
                         .font_size = spec->font_size});
  int tx = spec->x + (spec->w - tw) / 2;
  int ty = text_centered_top(spec->y, spec->h, line_height);
  Platform_DrawTextRaw((DrawTextRaw){.x = tx,
                                     .y = ty,
                                     .text = spec->text,
                                     .color = spec->color,
                                     .font = spec->font,
                                     .align = "LEFT",
                                     .pad = 0,
                                     .font_size = spec->font_size});
}

int msg_anchor_center(const MsgAnchorCenter *argspec) {
  if (argspec->slot == 0)
    return argspec->outward
               ? argspec->rect - argspec->gap - argspec->win_size / 2
               : argspec->rect + argspec->gap + argspec->win_size / 2;
  if (argspec->slot == 2)
    return argspec->outward ? argspec->rect + argspec->rect_size +
                                  argspec->gap + argspec->win_size / 2
                            : argspec->rect + argspec->rect_size -
                                  argspec->gap - argspec->win_size / 2;
  return argspec->rect + argspec->rect_size / 2;
}

int msg_stack_dir(int v_slot, bool outward) {
  int dir = (v_slot == 2) ? -1 : 1;
  return outward ? -dir : dir;
}

int prompt_row_height(void) {
  FontMetrics m = Platform_GetFontMetrics(FontSize);
  return m.line_height + PROMPT_ROW_H_BONUS;
}

int prompt_list_top(void) {
  FontMetrics m = Platform_GetFontMetrics(FontSize);
  return m.line_height + PROMPT_LIST_TOP_BONUS;
}

int prompt_caret_height(void) {
  FontMetrics m = Platform_GetFontMetrics(FontSize);
  return m.ascent > 0 ? m.ascent : FontSize;
}

int prompt_custom_edit_height(void) {
  FontMetrics m = Platform_GetFontMetrics(FontSize);
  return m.line_height + PROMPT_CUSTOM_EDIT_H_BONUS;
}

int prompt_list_bottom_margin(void) { return 40; }

int64_t timer_now_ticks(void) { return Platform_TimerNowTicks(); }

int64_t timer_tick_frequency(void) { return Platform_TimerTickFrequency(); }
