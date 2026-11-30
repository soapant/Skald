#include "core/skapi.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLIP_AREA_WIDTH 200
#define CLIP_PREVIEW_X (CLIP_AREA_WIDTH + 60)
#define CLIP_PREVIEW_Y 30
#define CLIP_PREVIEW_W 600
#define CLIP_PREVIEW_H 400
#define CH_PREVIEW_MAX 200
#define CH_SUB_COLOR sk_color_lerp(COLOR_BG, SK_BLACK, 0.4f)

static int ch_scroll_y = 0;
static char ch_scroll_key[512] = {0};

typedef enum {
  CH_TEXT,
  CH_IMAGE,
} ChType;

typedef struct {
  ChType type;
  char *data;
} ChEntry;

static ChEntry *ch_items = NULL;
static size_t ch_count = 0;
static size_t ch_cap = 0;
static ChType ch_seen_type = CH_TEXT;
static char *ch_seen_data = NULL;

static void ch_free_items(void) {
  for (size_t i = 0; i < ch_count; i++)
    free(ch_items[i].data);
  free(ch_items);
  ch_items = NULL;
  ch_count = 0;
  ch_cap = 0;
}

static char *ch_trim(const char *src) {
  if (!src)
    return NULL;
  while (*src && isspace((unsigned char)*src))
    src++;
  const char *end = src + strlen(src);
  while (end > src && isspace((unsigned char)end[-1]))
    end--;
  size_t len = (size_t)(end - src);
  if (!len)
    return NULL;
  char *out = malloc(len + 1);
  if (!out)
    return NULL;
  memcpy(out, src, len);
  out[len] = '\0';
  return out;
}

static char *ch_escape(const char *src) {
  if (!src)
    return NULL;
  size_t len = strlen(src);
  char *out = malloc(len * 2 + 1);
  if (!out)
    return NULL;
  size_t o = 0;
  for (const char *p = src; *p; p++) {
    if (*p == '\\' || *p == '\n' || *p == '\r') {
      out[o++] = '\\';
      if (*p == '\n')
        out[o++] = 'n';
      else if (*p == '\r')
        out[o++] = 'r';
      else
        out[o++] = '\\';
    } else {
      out[o++] = *p;
    }
  }
  out[o] = '\0';
  return out;
}

static char *ch_unescape(const char *src) {
  if (!src)
    return NULL;
  char *out = malloc(strlen(src) + 1);
  if (!out)
    return NULL;
  size_t o = 0;
  for (const char *p = src; *p; p++) {
    if (*p == '\\' && p[1] == 'n') {
      out[o++] = '\n';
      p++;
    } else if (*p == '\\' && p[1] == 'r') {
      out[o++] = '\r';
      p++;
    } else if (*p == '\\' && p[1] == '\\') {
      out[o++] = '\\';
      p++;
    } else {
      out[o++] = *p;
    }
  }
  out[o] = '\0';
  return out;
}

static char *ch_preview(const ChEntry *entry) {
  if (!entry || !entry->data)
    return NULL;
  char *out = malloc(CH_PREVIEW_MAX + 1);
  if (!out)
    return NULL;
  size_t o = 0;
  bool truncated = false;
  for (const char *p = entry->data; *p; p++) {
    if (o >= CH_PREVIEW_MAX) {
      truncated = true;
      break;
    }
    unsigned char c = (unsigned char)*p;
    if (entry->type == CH_TEXT && (isspace(c) || c < 0x20))
      out[o++] = ' ';
    else
      out[o++] = (char)c;
  }
  if (truncated) {
    if (o > 3)
      o -= 3;
    out[o++] = '.';
    out[o++] = '.';
    out[o++] = '.';
  }
  out[o] = '\0';
  return out;
}

static void ch_remove_at(size_t index) {
  if (index >= ch_count)
    return;
  free(ch_items[index].data);
  for (size_t k = index; k + 1 < ch_count; k++)
    ch_items[k] = ch_items[k + 1];
  ch_count--;
}

static size_t ch_find_exact(ChType type, const char *data) {
  if (!data)
    return (size_t)-1;
  for (size_t i = 0; i < ch_count; i++) {
    if (ch_items[i].type == type && ch_items[i].data &&
        strcmp(ch_items[i].data, data) == 0)
      return i;
  }
  return (size_t)-1;
}

static const ChEntry *ch_last_entry(void) {
  if (!ch_count)
    return NULL;
  return &ch_items[ch_count - 1];
}

static bool ch_remember(ChType type, const char *data) {
  char *copy = type == CH_TEXT ? ch_trim(data) : (data ? strdup(data) : NULL);
  if (!copy || !copy[0]) {
    free(copy);
    return false;
  }
  const ChEntry *last = ch_last_entry();
  if (last && last->type == type && last->data &&
      strcmp(last->data, copy) == 0) {
    free(copy);
    return false;
  }
  size_t existing = ch_find_exact(type, copy);
  if (existing != (size_t)-1)
    ch_remove_at(existing);
  if (ch_count == ch_cap) {
    size_t ncap = ch_cap ? ch_cap * 2 : 64;
    ChEntry *grown = realloc(ch_items, ncap * sizeof(ChEntry));
    if (!grown) {
      free(copy);
      return false;
    }
    ch_items = grown;
    ch_cap = ncap;
  }
  ch_items[ch_count].type = type;
  ch_items[ch_count].data = copy;
  ch_count++;
  return true;
}

static char *ch_line_for(const ChEntry *entry) {
  char *payload = ch_escape(entry->data);
  if (!payload)
    return NULL;
  const char *prefix = entry->type == CH_IMAGE ? "Image:" : "Text:";
  size_t len = strlen(prefix) + strlen(payload) + 1;
  char *line = malloc(len);
  if (!line) {
    free(payload);
    return NULL;
  }
  snprintf(line, len, "%s%s", prefix, payload);
  free(payload);
  return line;
}

static void ch_save(void) {
  const char **lines = NULL;
  int count = 0;
  for (size_t i = 0; i < ch_count && count < INT_MAX; i++) {
    char *line = ch_line_for(&ch_items[i]);
    if (!line)
      break;
    void *arr = sk_array_push(lines, sizeof(char *), &line);
    if (!arr) {
      free(line);
      break;
    }
    lines = arr;
    count++;
  }
  sk_store_replace_all(lines, count);
  sk_list_free(lines, count);
  sk_array_free(lines);
}

static void ch_load(void) {
  SkStringList lines = sk_store_get_all();
  for (size_t i = 0; i < lines.count; i++) {
    ChType type = CH_TEXT;
    const char *payload = lines.items[i];
    if (sk_string_starts_with(payload, "Text:")) {
      type = CH_TEXT;
      payload += 5;
    } else if (sk_string_starts_with(payload, "Image:")) {
      type = CH_IMAGE;
      payload += 6;
    }
    char *data = ch_unescape(payload);
    if (data) {
      ch_remember(type, data);
      free(data);
    }
  }
  sk_string_list_free(&lines);
}

static const char *ch_core_entry_data(const SkClipboardEntry *entry) {
  if (!entry)
    return NULL;
  if (entry->type == CLIPBOARD_TEXT)
    return entry->text && entry->text[0] ? entry->text : NULL;
  if (entry->type == CLIPBOARD_IMAGE)
    return entry->image_path && entry->image_path[0] ? entry->image_path : NULL;
  return NULL;
}

static ChType ch_core_entry_type(const SkClipboardEntry *entry) {
  return entry->type == CLIPBOARD_IMAGE ? CH_IMAGE : CH_TEXT;
}

static bool ch_is_seen(const SkClipboardEntry *entry) {
  const char *data = ch_core_entry_data(entry);
  if (!ch_seen_data || !data)
    return false;
  return ch_core_entry_type(entry) == ch_seen_type &&
         strcmp(ch_seen_data, data) == 0;
}

static void ch_mark_seen(const SkClipboardEntry *entry) {
  const char *data = ch_core_entry_data(entry);
  if (!data)
    return;
  free(ch_seen_data);
  ch_seen_data = strdup(data);
  ch_seen_type = ch_core_entry_type(entry);
}

static bool ch_sample_once(void) {
  sk_clipboard_sample();
  SkClipboardHistory history = sk_clipboard_history_get_all();
  size_t start = 0;
  for (size_t i = 0; i < history.count; i++) {
    if (ch_is_seen(&history.entries[i])) {
      start = i + 1;
      break;
    }
  }
  bool added = false;
  for (size_t i = start; i < history.count; i++) {
    const SkClipboardEntry *entry = &history.entries[i];
    const char *data = ch_core_entry_data(entry);
    if (!data)
      continue;
    if (ch_remember(ch_core_entry_type(entry), data))
      added = true;
  }
  if (history.count)
    ch_mark_seen(&history.entries[history.count - 1]);
  if (added)
    ch_save();
  return added;
}

static void ch_tick(void) { ch_sample_once(); }

static bool ch_matches_prefix(const ChEntry *entry, const char *prefix) {
  if (!entry || !entry->data || !prefix || !prefix[0])
    return false;
  if (sk_string_starts_with(entry->data, prefix))
    return true;
  char *preview = ch_preview(entry);
  if (!preview)
    return false;
  bool matched = sk_string_starts_with(preview, prefix);
  free(preview);
  return matched;
}

static const ChEntry *ch_entry_by_prefix(const char *prefix) {
  for (size_t i = ch_count; i > 0; i--) {
    if (ch_matches_prefix(&ch_items[i - 1], prefix))
      return &ch_items[i - 1];
  }
  return NULL;
}

static const ChEntry *ch_selected_entry(PromptState *state) {
  if (!sk_listbox_has_selection(state->lb))
    return NULL;
  int sel = state->lb->selected_index;
  if (sel < 0 || sel >= state->lb->total_matches)
    return NULL;
  int idx = state->lb->matching_indices[sel];
  if (idx < 0 || (size_t)idx >= ch_count)
    return NULL;
  return &ch_items[ch_count - 1 - (size_t)idx];
}

static void clipboard_history_refresh(PromptState *state) {
  const char **items = NULL;
  int count = 0;
  for (size_t i = ch_count; i > 0 && count < INT_MAX; i--) {
    char *buffer = ch_preview(&ch_items[i - 1]);
    if (!buffer)
      break;
    void *arr = sk_array_push(items, sizeof(char *), &buffer);
    if (!arr) {
      free(buffer);
      break;
    }
    items = arr;
    count++;
  }
  sk_listbox_populate(.lb = state->lb, .filter = state->eb->filter,
                      .items = items, .count = count);
  sk_list_free(items, count);
  sk_array_free(items);
}

static bool clipboard_history_enter(PromptState *state) {
  const ChEntry *selected = ch_selected_entry(state);
  if (!selected || !selected->data)
    return true;
  ChType type = selected->type;
  char *copy = strdup(selected->data);
  if (!copy)
    return true;
  ch_remember(type, copy);
  if (type == CH_IMAGE)
    sk_clipboard_copy_file_path(copy);
  else
    sk_clipboard_copy(copy);
  free(copy);
  ch_save();
  return true;
}

static void clipboard_history_render_image(PromptState *state,
                                           const ChEntry *entry) {
  sk_image_draw(.x = CLIP_PREVIEW_X, .y = CLIP_PREVIEW_Y, .w = CLIP_PREVIEW_W,
               .h = CLIP_PREVIEW_H,
               .path=entry->data);
}

static void clipboard_history_render_text(PromptState *state,
                                          const ChEntry *entry) {
  sk_rect_draw(.x = CLIP_PREVIEW_X, .y = CLIP_PREVIEW_Y, .w = CLIP_PREVIEW_W,
               .h = CLIP_PREVIEW_H,
               .color = CH_SUB_COLOR, .radius = 4,
               .filled = true);

  sk_text_draw_scrolled(.name = "ch_text", .x = CLIP_PREVIEW_X,
                        .y = CLIP_PREVIEW_Y, .w = CLIP_PREVIEW_W,
                        .h = CLIP_PREVIEW_H, .off_y = &ch_scroll_y,
                        .text = entry->data, .color = COLOR_TEXT, .pad = 8,
                        .wheel_px = 48);
}

static void clipboard_history_render(PromptState *state) {
  sk_editbox_place(.w = CLIP_AREA_WIDTH);
  sk_rect_draw(.x = 0, .y = 50, .w = CLIP_AREA_WIDTH,
               .h = state->height,
               .color = CH_SUB_COLOR, .radius = 4,
               .filled = true);

  if (!sk_listbox_begin(.lb = state->lb, .item_height = FontSize * 2,
                        .w = CLIP_AREA_WIDTH, .h = state->height))
    return;
  SkListItemCtx ctx;
  while (sk_listbox_next(&ctx))
    sk_text_draw(.text = ctx.text, .x = ctx.x + 4, .y = ctx.y + 8,.font_size=15);
  sk_listbox_end();

  const char *key = state->lb->selected_text ? state->lb->selected_text : "";
  if (strcmp(ch_scroll_key, key) != 0) {
    snprintf(ch_scroll_key, sizeof(ch_scroll_key), "%s", key);
    ch_scroll_y = 0;
  }
  const ChEntry *selected = ch_entry_by_prefix(key);
  if (selected) {
    if (selected->type == CH_IMAGE)
      clipboard_history_render_image(state, selected);
    else
      clipboard_history_render_text(state, selected);

    sk_text_draw(.text="Press Enter To Copy",.x=CLIP_AREA_WIDTH * 1.1,.y=state->height - 50);
  }

  sk_line_draw(.x1 = CLIP_AREA_WIDTH, .y1 = 0, .x2 = CLIP_AREA_WIDTH,
               .y2 = state->height, .color = COLOR_BORDER);


  sk_line_draw(.x1 = 0, .y1 = 50, .x2 = CLIP_AREA_WIDTH - 3, .y2 = 50,
               .color = COLOR_BORDER);

}

static void trigger_clipboard_history(void) {
  sk_prompt(.title = "Clipboard History", .refresh = clipboard_history_refresh,
            .enter = clipboard_history_enter,
            .render = clipboard_history_render, .no_separators = true);
}

SKALD_FEATURE_SHUTDOWN {
  ch_save();
  ch_free_items();
  free(ch_seen_data);
  ch_seen_data = NULL;
}

SKALD_FEATURE_INIT {
  ch_load();
  sk_timer_every(2.0, ch_tick);
  sk_feature_add(.display_name = "Clipboard History",
                 .on_action = trigger_clipboard_history,
                 .icon = "/clipboard.png");
}
