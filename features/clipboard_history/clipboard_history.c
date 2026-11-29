#include "core/skapi.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define CLIP_AREA_WIDTH 200

static SkStringList ch_items = {0};
static size_t ch_cap = 0;

static void ch_free_items(void) {
  sk_string_list_free(&ch_items);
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

static char *ch_preview(const char *src) {
  if (!src)
    return NULL;
  char *out = malloc(strlen(src) + 1);
  if (!out)
    return NULL;
  char *dst = out;
  for (const char *p = src; *p; p++)
    *dst++ = (*p == '\n' || *p == '\r' || *p == '\t') ? ' ' : *p;
  *dst = '\0';
  return out;
}

static void ch_remove_at(size_t index) {
  if (index >= ch_items.count)
    return;
  free(ch_items.items[index]);
  for (size_t k = index; k + 1 < ch_items.count; k++)
    ch_items.items[k] = ch_items.items[k + 1];
  ch_items.count--;
}

static void ch_remember_locked(const char *text) {
  char *trimmed = ch_trim(text);
  if (!trimmed)
    return;
  for (size_t i = 0; i < ch_items.count; i++) {
    if (strcmp(ch_items.items[i], trimmed) == 0) {
      ch_remove_at(i);
      break;
    }
  }
  if (ch_items.count == ch_cap) {
    size_t ncap = ch_cap ? ch_cap * 2 : 64;
    char **grown = realloc(ch_items.items, ncap * sizeof(char *));
    if (!grown) {
      free(trimmed);
      return;
    }
    ch_items.items = grown;
    ch_cap = ncap;
  }
  ch_items.items[ch_items.count++] = trimmed;
}

static void ch_save(void) {
  const char **lines = NULL;
  int count = 0;
  for (size_t i = 0; i < ch_items.count && count < INT_MAX; i++) {
    char *line = ch_escape(ch_items.items[i]);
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
  if (count > 0)
    sk_store_replace_all(lines, count);
  sk_list_free(lines, count);
  sk_array_free(lines);
}

static void ch_load(void) {
  SkStringList lines = sk_store_get_all();
  for (size_t i = 0; i < lines.count; i++) {
    char *text = ch_unescape(lines.items[i]);
    if (text) {
      ch_remember_locked(text);
      free(text);
    }
  }
  sk_string_list_free(&lines);
}

static bool ch_sample_once(void) {
  char *cur = sk_clipboard_last_text();
  bool changed = false;
  if (cur && (!ch_items.count ||
              strcmp(ch_items.items[ch_items.count - 1], cur) != 0)) {
    ch_remember_locked(cur);
    changed = true;
  }
  if (cur)
    free(cur);
  if (changed)
    ch_save();
  return changed;
}

static void ch_tick(void) { ch_sample_once(); }

static void clipboard_history_refresh(PromptState *state) {
  const char **items = NULL;
  int count = 0;
  for (size_t i = ch_items.count; i > 0 && count < INT_MAX; i--) {
    char *buffer = ch_preview(ch_items.items[i - 1]);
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
  if (!sk_listbox_has_selection(state->lb))
    return true;
  int sel = state->lb->selected_index;
  if (sel < 0 || sel >= state->lb->total_matches)
    return true;
  int idx = state->lb->matching_indices[sel];
  char *copy = NULL;
  if (idx >= 0 && (size_t)idx < ch_items.count) {
    size_t real = ch_items.count - 1 - (size_t)idx;
    copy = strdup(ch_items.items[real]);
    if (copy)
      ch_remember_locked(copy);
  }
  if (copy) {
    sk_clipboard_copy(copy);
    free(copy);
    ch_save();
  }
  return true;
}
static void clipboard_history_render(PromptState *state) {
  sk_editbox_place(.w=CLIP_AREA_WIDTH);
  if (!sk_listbox_begin(.lb = state->lb, .item_height = FontSize * 2,.w=CLIP_AREA_WIDTH,.h=state->height))
      return;
  SkListItemCtx ctx;
  while (sk_listbox_next(&ctx)) {
     sk_draw_text(.text=ctx.text,.x=ctx.x + 4,.y=ctx.y);
  }
  sk_listbox_end();
  sk_draw_line(.x1=CLIP_AREA_WIDTH,.y1=0,.x2=CLIP_AREA_WIDTH,.y2=state->height,.color=COLOR_BORDER);
  sk_draw_line(.x1=0,.y1=50,.x2=CLIP_AREA_WIDTH,.y2=50,.color=COLOR_BORDER);
}

static void trigger_clipboard_history(void) {
  sk_prompt(.title = "Clipboard History", .refresh = clipboard_history_refresh,
            .enter = clipboard_history_enter,.render=clipboard_history_render,.no_separators=true);
}

SKALD_FEATURE_SHUTDOWN {
  ch_save();
  ch_free_items();
}

SKALD_FEATURE_INIT {
  ch_load();
  sk_timer_every(2.0, ch_tick);
  sk_feature_add(.display_name = "Clipboard History",
                 .on_action = trigger_clipboard_history,
                 .icon = "/clipboard.png");
}
