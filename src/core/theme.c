#include "core/theme.h"

#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include <stdatomic.h>

#include "deps/log.h"
#include "platform/platform.h"
#include "helpers/helpers_misc.h"
#include "config.h"
#include "config_values.h"
#include "core/types/color.h"
#include "core/config_toml.h"
#include "deps/stb_ds.h"

static const struct {
  const char *name;
  size_t off;
} theme_slots[] = {
    {"COLOR_BG", offsetof(ThemeEntry, bg)},
    {"COLOR_TEXT", offsetof(ThemeEntry, text)},
    {"COLOR_SELECTION_HIGHLIGHT", offsetof(ThemeEntry, selected_text)},
    {"COLOR_CURSOR", offsetof(ThemeEntry, cursor)},
    {"COLOR_BORDER", offsetof(ThemeEntry, border)},
};

static _Atomic(ColorRef) *theme_targets[] = {
    &COLOR_BG,     &COLOR_TEXT,   &COLOR_SELECTION_HIGHLIGHT,
    &COLOR_CURSOR, &COLOR_BORDER,
};

#define THEME_SLOT_COUNT (sizeof(theme_slots) / sizeof(theme_slots[0]))

typedef struct {
  char name[64];
  ColorRef value;
} PinnedColor;

static PinnedColor *theme_pinned;
static void *pinned_mutex;

static void pinned_lock(void) {
  void *mutex = lazy_mutex_get(&pinned_mutex);
  if (mutex)
    Platform_MutexLock(mutex);
}

static void pinned_unlock(void) {
  if (pinned_mutex)
    Platform_MutexUnlock(pinned_mutex);
}

static bool slot_offset(const char *name, size_t *off) {
  for (size_t i = 0; i < THEME_SLOT_COUNT; i++) {
    if (strcmp(theme_slots[i].name, name) == 0) {
      if (off)
        *off = theme_slots[i].off;
      return true;
    }
  }
  return false;
}

static bool matches_any_theme(size_t off, ColorRef value) {
  size_t n = theme_count();
  for (size_t i = 0; i < n; i++) {
    const ThemeEntry *e = theme_entry_at(i);
    if (e && *(const ColorRef *)((const char *)e + off) == value)
      return true;
  }
  return false;
}

static void pin_add(PinnedColor **arr, const char *name, ColorRef value) {
  for (size_t i = 0; i < arrlenu(*arr); i++) {
    if (strcmp((*arr)[i].name, name) == 0)
      return;
  }
  PinnedColor *p = arraddnptr(*arr, 1);
  snprintf(p->name, sizeof(p->name), "%s", name);
  p->value = value;
}

static bool pin_lookup(const char *name, ColorRef *out) {
  pinned_lock();
  size_t n = arrlenu(theme_pinned);
  bool found = false;
  for (size_t i = 0; i < n; i++) {
    if (strcmp(theme_pinned[i].name, name) == 0) {
      if (out)
        *out = theme_pinned[i].value;
      found = true;
      break;
    }
  }
  pinned_unlock();
  return found;
}

static bool theme_pin_visit(const ConfigTomlEntry *e, void *user) {
  PinnedColor **arr = (PinnedColor **)user;
  if (strcmp(e->section, "color") != 0)
    return true;
  bool known = false;
  for (size_t i = 0; i < THEME_SLOT_COUNT; i++)
    if (strcmp(config_color_short(theme_slots[i].name), e->key) == 0) {
      known = true;
      break;
    }
  if (!known)
    return true;
  char body[1024];
  if (!config_toml_decode_string(e->raw, body, sizeof(body)))
    return true;
  ColorRef v;
  if (!config_toml_color_ref(body, &v))
    return true;
  char name[64];
  const int prefix_len = (int)(sizeof(CONFIG_COLOR_PREFIX) - 1);
  const int key_cap = (int)sizeof(name) - prefix_len - 1;
  int written =
      snprintf(name, sizeof(name), CONFIG_COLOR_PREFIX "%.*s", key_cap, e->key);
  if (written < 0)
    return true;
  pin_add(arr, name, v);
  return true;
}

bool theme_pin_scan_file(const char *path) {
  PinnedColor *scanned = NULL;
  bool ok = false;
  if (path && path[0]) {
    ConfigTomlStatus st = config_toml_parse(path, theme_pin_visit, &scanned);
    ok = st == CONFIG_TOML_OK;
  }
  pinned_lock();
  arrfree(theme_pinned);
  theme_pinned = ok ? scanned : NULL;
  pinned_unlock();
  if (!ok)
    arrfree(scanned);
  return ok;
}

void theme_reset_pinned(void) {
  pinned_lock();
  arrfree(theme_pinned);
  theme_pinned = NULL;
  pinned_unlock();
}

bool theme_color_pinned(const char *name) {
  if (!name || !name[0])
    return false;
  size_t off;
  ColorRef value;
  if (!slot_offset(name, &off) || !pin_lookup(name, &value))
    return false;
  return !matches_any_theme(off, value);
}

void theme_apply(void) {
  const char *theme_name = atomic_load_explicit(&Theme, memory_order_acquire);
  if (!theme_name || !theme_name[0])
    return;
  const ThemeEntry *found = theme_find(theme_name);
  if (!found) {
    log_warn("unknown Theme \"%s\", keeping current colors", theme_name);
    return;
  }
  if (!theme_pin_scan_file(CONFIG_SRC))
    log_warn("could not read theme pins from %s", CONFIG_SRC);
  for (size_t i = 0; i < THEME_SLOT_COUNT; i++) {
    ColorRef theme_color =
        *(ColorRef *)((const char *)found + theme_slots[i].off);
    ColorRef pinned;
    bool user_override = false;
    if (pin_lookup(theme_slots[i].name, &pinned) &&
        !matches_any_theme(theme_slots[i].off, pinned))
      user_override = true;
    atomic_store_explicit(theme_targets[i],
                          user_override ? pinned : theme_color,
                          memory_order_release);
  }
}
