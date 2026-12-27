#include <limits.h>
#include <stdint.h>
#include <stdatomic.h>
#include "helpers/helpers_fs.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "core/context.h"
#include "core/checkbox.h"
#include "core/feature_store.h"
#include "core/editbox.h"
#include "core/focus.h"
#include "core/types/file.h"
#include "core/types/prompt.h"
#include "core/widget_registry.h"
#include "deps/log.h"
#include "deps/sqlite3.h"
#include "config.h"
#include "platform/platform.h"
#include "helpers/helpers_hotkey.h"
#include "helpers/helpers_ui.h"
#include "helpers/helpers_text.h"
#include "helpers/helpers_input_state.h"
#include "helpers/helpers_monitor.h"
#include "core/window_manager.h"
#include "core/prompt_keys.h"
#include "core/theme.h"
#include "core/thread_registry.h"
#include "core/http.h"
#include "core/scroll_area.h"

#include "platform/lib.h"
#include "core/clipboard_history.h"
#include "core/skapi.h"
#include "ipc/ipc.h"
#define STB_IMAGE_IMPLEMENTATION
#include "deps/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "deps/stb_image_write.h"

#include "core/config_section.h"
#include "core/listbox_hover.h"
#include "helpers/helpers_key.h"
#include "core/draw_state.h"
#include "core/feature_loader.h"
#include "core/audio.h"
#include "core/feature_path.h"
#include "core/reload_lib.h"
#include "core/cap_registry.h"
#include "helpers/helpers_owner.h"
#include "helpers/helpers_misc.h"

#include "core/hover_widget.h"
#include "platform/wm_platform.h"
#include "platform/draw.h"
#include "core/hotkey_manager.h"
#include "core/hotkey_capture.h"
#include "core/remap_manager.h"
#include "core/snippet_manager.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wundef"
#include "deps/stb_ds.h"
#pragma GCC diagnostic pop
#include "config_values.h"
#include "core/cc_registry.h"
#include "core/settings_registry.h"
#include "core/skapi_input.h"
#include "core/types/color.h"
#include "core/types/skapi_types.h"
#include "core/types/keys.h"
#include "core/types/window.h"

void *sk_array_grow(void *arr, size_t elem_size, size_t add, size_t min_cap) {
  return stbds_arrgrowf(arr, elem_size, add, min_cap);
}

size_t sk_array_len(const void *arr) {
  return arr ? stbds_header((char **)arr)->length : 0;
}

void *sk_array_set_len(void *arr, size_t elem_size, size_t len) {
  size_t old = sk_array_len(arr);
  if (len > old)
    arr = stbds_arrgrowf(arr, elem_size, len - old, 0);
  if (arr)
    stbds_header((char **)arr)->length = len;
  return arr;
}

void *sk_array_push(void *arr, size_t elem_size, const void *item) {
  size_t len = sk_array_len(arr);
  arr = stbds_arrgrowf(arr, elem_size, 1, 0);
  if (!arr)
    return NULL;
  stbds_header((char **)arr)->length = len + 1;
  char *slot = (char *)arr + len * elem_size;
  if (item)
    memcpy(slot, item, elem_size);
  else
    memset(slot, 0, elem_size);
  return arr;
}

void sk_array_free(void *arr) {
  if (arr)
    stbds_arrfreef(arr);
}

size_t sk_clipboard_history_count(void) { return clipboard_history_count(); }

const SkClipboardEntry *sk_clipboard_history_get(size_t index) {
  return clipboard_history_get(index);
}

SkClipboardHistory sk_clipboard_history_get_all(void) {
  return clipboard_history_get_all();
}

const SkClipboardEntry *sk_clipboard_entry_by_prefix(const char *prefix) {
  if (!prefix || !prefix[0])
    return NULL;
  size_t n = clipboard_history_count();
  for (size_t i = 0; i < n; i++) {
    const SkClipboardEntry *e = clipboard_history_get(i);
    if (e && e->type == CLIPBOARD_TEXT && e->text &&
        string_starts_with(e->text, prefix))
      return e;
  }
  return NULL;
}

void sk_clipboard_history_clear(void) { clipboard_clear_history(); }

bool sk_clipboard_copy(const char *text) {
  if (text == NULL)
    return 0;
  bool ok = Platform_CopyToClipboard(text);
  if (ok)
    clipboard_history_push_text(text);
  return ok;
}

bool sk_clipboard_copy_file_path(const char *path) {
  if (!path)
    return false;
  return clipboard_set_path(path);
}

ListOfFiles ski_dir_scan(const SkDirScanSpec *spec) {
  ListOfFiles out = {0};
  if (!spec || !spec->dir_path)
    return out;

  char expanded_dir[MAX_PATH];
  if (!expand_path(spec->dir_path, expanded_dir, sizeof(expanded_dir)))
    return out;
  const char *dir_path = expanded_dir;
  if (!file_walk_all_files_from_dir(&(FileWalkAllFilesFromDir){
          .dir_path = dir_path,
          .list_of_allowed_extensions = spec->allowed_extensions,
          .list_of_files = &out,
          .list_of_names_to_ignore = spec->names_to_ignore,
          .strip_extension = spec->strip_extension,
          .max_depth = spec->max_depth})) {
    free(out.files);
    out.files = NULL;
    out.count = 0;
    out.capacity = 0;
  }
  return out;
}

bool sk_process_launch(const char *path, const char *args) {
  if (!path) {
    return false;
  }
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded))) {
    return false;
  }
  return sk_process_launch_with_args_platform(expanded, args);
}

bool sk_process_launch_as_admin(const char *path, const char *args) {
  if (!path)
    return false;
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded)))
    return false;
  return sk_process_launch_with_args_as_admin_platform(expanded, args);
}

bool ski_feature_add_dep(const char *dep_name, const char *owner_file) {
  return cc_add_dep(dep_name, owner_file);
}

unsigned sk_cap_generation(void) { return cap_generation(); }

void ski_cap_register(const char *key, void *fn) {
  cap_register_abi(key, CAP_ABI_V1, fn);
}

void *sk_cap_resolve(const char *key) {
  return cap_resolve_abi(key, CAP_ABI_V1);
}

void sk_cap_register_abi(const char *key, unsigned abi, void *fn) {
  cap_register_abi(key, abi, (void *)fn);
}

void *sk_cap_resolve_abi(const char *key, unsigned abi) {
  return cap_resolve_abi(key, abi);
}

void sk_cap_bind_declare(const char *key, void *consumer) {
  cap_bind_declare(key, consumer);
}

void sk_cap_bind_declare_abi(const char *key, unsigned abi, void *consumer) {
  cap_bind_declare_abi(key, abi, consumer);
}

SkStringList sk_file_read_lines(const char *filepath) {
  return load_file_list_from(__builtin_return_address(0), filepath);
}

char *sk_file_read_feature(const char *filepath) {
  if (!filepath)
    return NULL;
  char full[MAX_PATH];
  if (!resolve_caller_path(
          &(ResolveCallerPath){.caller_ret = __builtin_return_address(0),
                               .name = filepath,
                               .full = full,
                               .cap = sizeof(full),
                               .func = "sk_file_read_feature"}))
    return NULL;
  return file_read_all_alloc(full);
}

bool sk_list_free(const char *list[], int count) {
  if (!list || count <= 0)
    return false;
  for (int i = 0; i < count; i++)
    free((void *)list[i]);
  return true;
}

void sk_string_list_free(SkStringList *list) {
  if (!list) {
    return;
  }
  if (list->items) {
    for (size_t i = 0; i < list->count; i++)
      free(list->items[i]);
    free(list->items);
    list->items = NULL;
  }
  list->count = 0;
}

void sk_file_list_free(ListOfFiles *list) {
  if (!list) {
    return;
  }
  free(list->files);
  list->files = NULL;
  list->count = 0;
  list->capacity = 0;
}

bool sk_window_list_free(SkWindowList *list) {
  if (!list)
    return false;
  if (list->windows) {
    for (int i = 0; i < list->count; i++)
      free(list->windows[i]);
    free(list->windows);
    list->windows = NULL;
    list->count = 0;
  }
  return true;
}

bool sk_file_append_line(const char *filepath, const char *line) {
  if (!filepath || !line)
    return false;
  char full[MAX_PATH];
  if (!resolve_caller_path_silent(__builtin_return_address(0), filepath, full,
                                  sizeof(full)))
    return false;
  filepath = full;
  FILE *f = fopen(filepath, "a");
  if (!f) {

    f = fopen(filepath, "w");
    if (!f)
      return false;
  }
  fclose(f);
  f = fopen(filepath, "r");
  bool need_newline = false;
  if (f) {
    if (fseek(f, 0, SEEK_END) == 0) {
      long sz = ftell(f);
      if (sz > 0) {
        if (fseek(f, -1, SEEK_END) == 0) {
          int c = fgetc(f);
          if (c != '\n' && c != '\r')
            need_newline = true;
        }
      }
    }
    fclose(f);
  }
  f = fopen(filepath, "a");
  if (!f)
    return false;
  if (need_newline)
    fputc('\n', f);
  fputs(line, f);
  fputc('\n', f);
  fclose(f);
  return true;
}

bool sk_file_write_lines(const char *filepath, const char *lines[], int count) {
  return write_lines_from(__builtin_return_address(0), filepath, lines, count);
}

ColorRef sk_rgb(unsigned r, unsigned g, unsigned b) { return RGB(r, g, b); }

ColorRef sk_hex(unsigned long h) { return HEX(h); }

const char *sk_platform(void) {
#if defined(_WIN32)
  return "win32";
#elif defined(__APPLE__)
  return "macos";
#elif defined(__ANDROID__)
  return "android";
#else
  return "linux";
#endif
}

const char *ski_store_feature_name(const char *source_file) {
  static _Thread_local char name[128];
  if (!feature_store_feature_name(source_file, name, sizeof(name)))
    name[0] = '\0';
  return name;
}

bool ski_store_set(const char *feature, const char *key, const char *value) {
  return feature_store_set(feature, key, value);
}

bool ski_store_append(const char *feature, const char *key, const char *value) {
  return feature_store_append(feature, key, value);
}

SkStringList ski_store_get_all(const char *feature, const char *key) {
  return feature_store_get_all(feature, key);
}

char *ski_store_get_last(const char *feature, const char *key) {
  return feature_store_get_last(feature, key);
}

bool ski_store_replace_all(const char *feature, const char *key,
                           const char *const *values, int count) {
  return feature_store_replace_all(feature, key, values, count);
}

bool ski_store_clear(const char *feature, const char *key) {
  return feature_store_clear(feature, key);
}

char *sk_file_write_temp(const char *name, const void *data, size_t len) {
  char path[2048];
  if (!temp_file_write(&(TempFileWrite){.name = name,
                                        .data = data,
                                        .len = len,
                                        .out_path = path,
                                        .out_len = sizeof(path)}))
    return NULL;
  return strdup(path);
}

char *sk_file_read_with_len(const char *path, size_t *out_len) {
  if (!path)
    return NULL;
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded)))
    safe_copy(expanded, sizeof(expanded), path);
  char *buf = file_read_all_alloc(expanded);
  if (!buf)
    return NULL;
  if (out_len)
    *out_len = strlen(buf);
  return buf;
}

char *sk_file_read(const char *full_path) {
  if (!full_path)
    return NULL;
  return file_read_all_alloc(full_path);
}

bool sk_file_write(const char *path, const char *content) {
  if (!path || !content)
    return false;
  char full[MAX_PATH];
  if (feature_path_resolve_data_path(__builtin_return_address(0), path, full,
                                     sizeof(full))) {
    path = full;
  } else {
    char expanded[MAX_PATH];
    if (!expand_path(path, expanded, sizeof(expanded)))
      safe_copy(expanded, sizeof(expanded), path);
    path = expanded;
  }
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  fputs(content, f);
  fclose(f);
  return true;
}

bool sk_file_exists(const char *path) {
  if (!path)
    return false;
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded)))
    safe_copy(expanded, sizeof(expanded), path);
  FILE *f = fopen(expanded, "rb");
  if (f) {
    fclose(f);
    return true;
  }
  return false;
}

bool sk_file_append_unique_line(const char *path, const char *line) {
  if (!path || !line)
    return false;
  SkStringList files = sk_file_read_lines(path);
  for (size_t i = 0; i < files.count; i++)
    if (files.items[i] && strcmp(files.items[i], line) == 0) {
      sk_string_list_free(&files);
      return true;
    }
  bool ok = sk_file_append_line(path, line);
  sk_string_list_free(&files);
  return ok;
}

bool sk_file_remove_line(const char *path, const char *line) {
  if (!path || !line)
    return false;
  return filter_lines_from(__builtin_return_address(0), path, line, false);
}

bool sk_file_remove_line_containing(const char *path, const char *substr) {
  if (!path || !substr)
    return false;
  return filter_lines_from(__builtin_return_address(0), path, substr, true);
}

bool sk_file_copy(const char *src, const char *dst) {
  if (!src || !dst)
    return false;
  char s[MAX_PATH], d[MAX_PATH];
  if (!expand_path(src, s, sizeof(s)))
    safe_copy(s, sizeof(s), src);
  if (!expand_path(dst, d, sizeof(d)))
    safe_copy(d, sizeof(d), dst);
  return file_copy_path(s, d);
}

bool sk_file_move(const char *src, const char *dst) {
  if (!src || !dst)
    return false;
  char s[MAX_PATH], d[MAX_PATH];
  if (!expand_path(src, s, sizeof(s)))
    safe_copy(s, sizeof(s), src);
  if (!expand_path(dst, d, sizeof(d)))
    safe_copy(d, sizeof(d), dst);
  if (rename(s, d) == 0)
    return true;
  if (!file_copy_path(s, d))
    return false;
  return file_remove_path(s);
}

bool sk_file_rename(const char *src, const char *dst) {
  if (!src || !dst)
    return false;
  char s[MAX_PATH], d[MAX_PATH];
  if (!expand_path(src, s, sizeof(s)))
    safe_copy(s, sizeof(s), src);
  if (!expand_path(dst, d, sizeof(d)))
    safe_copy(d, sizeof(d), dst);
  return rename(s, d) == 0;
}

bool sk_file_remove(const char *path) {
  if (!path)
    return false;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  return file_remove_path(p);
}

long long sk_file_size(const char *path) {
  if (!path)
    return -1;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  long long size = -1;
  if (!Platform_FileInfo(p, NULL, &size))
    return -1;
  return size;
}

long long sk_file_mtime(const char *path) {
  if (!path)
    return -1;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  long long mtime = -1;
  if (!Platform_FileInfo(p, &mtime, NULL))
    return -1;
  return mtime;
}

bool sk_file_has_extension(const char *path, const char *ext) {
  if (!path || !ext)
    return false;
  const char *dot = strrchr(path, '.');
  if (!dot)
    return false;
  if (ext[0] == '.')
    ext++;
  return string_equals_ci(dot + 1, ext);
}

bool sk_file_is_hidden(const char *path) {
  if (!path || !path[0])
    return false;
  const char *base = path;
  for (const char *p = path; *p; p++) {
    if (*p == '/' || *p == '\\')
      base = p + 1;
  }
  return base[0] == '.';
}

char *sk_desktop_file_parse(const char *path, bool *out_nodisplay) {

  if (!path)
    return NULL;
  char name_buf[512] = {0};
  char *out_name = name_buf;
  size_t n = sizeof(name_buf);
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded)))
    safe_copy(expanded, sizeof(expanded), path);
  FILE *f = fopen(expanded, "r");
  if (!f)
    return NULL;
  char line[1024];
  bool found = false;
  if (out_nodisplay)
    *out_nodisplay = false;
  while (fgets(line, sizeof(line), f)) {
    char *p = line;
    while (*p == ' ' || *p == '\t')
      p++;
    if (string_contains_ci(p, "NoDisplay=true") ||
        string_contains_ci(p, "Hidden=true")) {
      if (out_nodisplay)
        *out_nodisplay = true;
    }
    if (!found && string_starts_with_ci(p, "Name=")) {
      p += 5;
      while (*p == ' ' || *p == '\t')
        p++;
      p[strcspn(p, "\r\n")] = '\0';
      safe_copy(out_name, n, p);
      out_name[n - 1] = '\0';
      found = true;
    }
  }
  fclose(f);
  return found ? strdup(name_buf) : NULL;
}

bool ski_remap_register(const SkRemappingSpec *spec) {
  if (!spec || !spec->src || !spec->dst)
    return false;
  const char *const *wl = spec->whitelist;
  const char *const *bl = spec->blacklist;
  const char *const *windows;
  bool whitelist;
  resolve_window_list(wl, bl, &windows, &whitelist);
  return remap_register_internal(
      &(RemapRegisterInternal){.src = spec->src,
                               .dst = spec->dst,
                               .whitelist = whitelist,
                               .windows = windows,
                               .caller = (void *)__builtin_return_address(0)});
}

bool ski_snippet_register(const SkSnippetSpec *spec) {
  if (!spec || !spec->trigger || (!spec->text && !spec->fn))
    return false;
  snippet_set_fire_fn(snippet_fire);
  const char *const *wl = spec->whitelist;
  const char *const *bl = spec->blacklist;
  const char *const *windows;
  bool whitelist;
  resolve_window_list(wl, bl, &windows, &whitelist);
  return snippet_register_internal(&(SnippetRegisterInternal){
      .trigger = spec->trigger,
      .text = spec->text,
      .func = spec->fn,
      .whitelist = whitelist,
      .windows = windows,
      .caller = (void *)__builtin_return_address(0)});
}

bool sk_snippet_unregister(const char *trigger) {
  return snippet_unregister_internal(trigger);
}

SkFeatureList sk_feature_list(void) {
  SkFeatureList list = {NULL, 0};
  int count = feature_list_count();
  if (count <= 0)
    return list;
  SkFeature *items = (SkFeature *)malloc((size_t)count * sizeof(*items));
  if (!items)
    return list;
  for (int i = 0; i < count; i++) {
    feature_list_at(i, &items[i].name, &items[i].callback, &items[i].icon);
  }
  list.items = items;
  list.count = (size_t)count;
  return list;
}

bool ski_hotkey_register(const SkHotkeySpec *spec) {
  if (!spec || !spec->hotkey || (!spec->cb && !spec->cb_ud))
    return false;
  const char *const *wl = spec->whitelist;
  const char *const *bl = spec->blacklist;
  const char *const *bw;
  bool whitelist;
  resolve_window_list(wl, bl, &bw, &whitelist);
  HotkeyBinding binding = hotkey_convert_into_binding(
      &(HotkeyConvertIntoBinding){.hotkey_string = (char *)spec->hotkey,
                                  .on_hotkey_trigger = spec->cb,
                                  .optional_condition_for_hotkey = NULL,
                                  .optional_blacklistedwindows = bw,
                                  .whitelist = whitelist,
                                  .user_ud = spec->ud});
  if (!binding.valid)
    return false;
  binding.hotkey_callback_ud = spec->cb_ud;
  binding.hold = false;
  binding.should_swallow = spec->should_swallow;
  hotkey_register_internal(binding);
  return true;
}

bool sk_hotkey_unregister(const char *hotkey) {
  if (!hotkey)
    return false;
  HotkeyBinding binding = hotkey_convert_into_binding(
      &(HotkeyConvertIntoBinding){.hotkey_string = (char *)hotkey,
                                  .on_hotkey_trigger = NULL,
                                  .optional_condition_for_hotkey = NULL,
                                  .optional_blacklistedwindows = NULL,
                                  .whitelist = false,
                                  .user_ud = NULL});
  if (!binding.valid)
    return false;
  return hotkey_unregister_internal(binding.vk, binding.modifiers);
}

void sk_hotkeys_disable(void) { hotkey_set_suspended(true); }

void sk_hotkeys_enable(void) { hotkey_set_suspended(false); }

void sk_hotkey_capture_begin(void) { hotkey_capture_begin(); }

char *sk_hotkey_capture_poll(void) {
  char combo[64] = "";
  if (!hotkey_capture_poll(combo, sizeof(combo)))
    return NULL;
  return strdup(combo);
}

const char *sk_hotkey_capture_preview(void) { return hotkey_capture_preview(); }

const char *sk_hotkey_capture_last(void) { return hotkey_capture_last(); }

bool sk_hotkey_capture_active(void) { return hotkey_capture_active(); }

void sk_hotkey_capture_end(void) { hotkey_capture_end(); }

int sk_hotkey_count(void) { return hotkey_count(); }

char *sk_hotkey_string_at(int index) {
  HotkeyBinding *b = hotkey_get(index);
  char *result = hotkey_binding_format(b);
  free(b);
  return result;
}

char *sk_hotkey_for_ud(void *ud) {
  HotkeyBinding *b = hotkey_find_by_ud(ud);
  char *result = hotkey_binding_format(b);
  free(b);
  return result;
}

void sk_deferred_init(void (*cb)(void)) { deferred_init_register(cb); }

char *sk_hotkey_for_callback(void (*cb)(void)) {
  HotkeyBinding *b = hotkey_find_by_callback((void (*)(void))cb);
  char *result = hotkey_binding_format(b);
  free(b);
  return result;
}

bool sk_hotkey_taken(const char *hotkey) {
  if (!hotkey)
    return false;
  HotkeyKey key = {0};
  if (!hotkey_string_parse(hotkey, &key))
    return false;
  return hotkey_is_taken(key.vk, key.mods);
}

void sk_feature_list_free(SkFeatureList *list) {
  if (!list)
    return;
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

bool sk_feature_registered(const char *name) {
  if (!name || !name[0])
    return false;
  return feature_list_find(name, NULL) >= 0;
}

SkStringList sk_feature_names(void) {
  SkStringList out = {0};
  int count = feature_list_count();
  if (count <= 0)
    return out;
  char **items = (char **)calloc((size_t)count, sizeof(*items));
  if (!items)
    return out;
  for (int i = 0; i < count; i++) {
    const char *name = NULL;
    if (feature_list_at(i, &name, NULL, NULL) && name)
      items[i] = strdup(name);
  }
  out.items = items;
  out.count = (size_t)count;
  return out;
}

char *sk_icon_path(const char *path) {
  if (!path)
    return NULL;
  return Platform_GetIconPath((char *)path);
}

bool sk_image_prewarm(const char *path) {
  if (!path || !path[0])
    return false;
  return Platform_PrewarmImage((char *)path);
}

int sk_icon_size(const char *icon_path) {
  if (!icon_path)
    return 0;
  return Platform_GetIconSize((char *)icon_path);
}

char *sk_terminal_run(const char *command) {
  if (!command) {
    return NULL;
  }
  return Platform_RunTerminalCommand(command, false);
}

char *sk_process_run_argv(const char *const argv[], const char *stdin_data,
                          int *out_status) {

  if (!argv || !argv[0])
    return NULL;
  return Platform_RunArgvCapture(argv, stdin_data, out_status);
}

char *sk_which(const char *command) {

  if (!command || !command[0])
    return NULL;
  return Platform_FindExecutable(command);
}

char *sk_terminal_run_blocking(const char *command) {
  if (!command)
    return NULL;
  return Platform_RunCommandAndGetOutput(command);
}

char *sk_terminal_run_and_open(const char *command) {
  if (!command) {
    return NULL;
  }
  return Platform_RunTerminalCommand(command, true);
}

bool sk_process_launch_detached(const char *command) {
  if (!command) {
    return false;
  }
  return Platform_LaunchDetached(command);
}

bool sk_terminal_launch_at(const char *path, const char *args) {
  if (!path) {
    return false;
  }
  char expanded[MAX_PATH];
  if (!expand_path(path, expanded, sizeof(expanded))) {
    return false;
  }
  return Platform_LaunchTerminalAtPath(expanded, args);
}

bool sk_process_running(const char *name) {
  return Platform_ProcessRunning(name);
}

bool sk_process_terminate_by_name(const char *exe_name) {
  if (!exe_name)
    return false;
  return Platform_TerminateProcessByName(exe_name);
}

bool sk_string_contains(const char *haystack, const char *needle) {
  if (!needle || !haystack)
    return false;
  return string_contains(haystack, needle);
}

bool sk_string_contains_ci(const char *haystack, const char *needle) {
  if (!needle || !haystack)
    return false;
  return string_contains_ci(haystack, needle);
}

SkStringList sk_string_lines(const char *text) {
  SkStringList out = {0};
  if (!text)
    return out;
  const char *p = text;
  while (1) {
    const char *e = p;
    while (*e && *e != '\n' && *e != '\r')
      e++;
    char *line = xstrdup_n(p, (size_t)(e - p));
    if (!line) {
      sk_string_list_free(&out);
      out.items = NULL;
      out.count = 0;
      return out;
    }
    char **next = (char **)realloc(out.items, sizeof(char *) * (out.count + 1));
    if (!next) {
      free(line);
      sk_string_list_free(&out);
      out.items = NULL;
      out.count = 0;
      return out;
    }
    out.items = next;
    out.items[out.count++] = line;
    if (*e == '\0')
      break;
    if (*e == '\r')
      e++;
    if (*e == '\n')
      e++;
    p = e;
  }
  return out;
}

char *sk_string_join(const char *const items[], int count, const char *sep) {
  if (count < 0)
    count = 0;
  if (!sep)
    sep = "";
  size_t sep_len = strlen(sep);
  size_t total = 1;
  for (int i = 0; i < count; i++) {
    total += items && items[i] ? strlen(items[i]) : 0;
    if (i + 1 < count)
      total += sep_len;
  }
  char *out = (char *)malloc(total);
  if (!out)
    return NULL;
  out[0] = '\0';
  size_t off = 0;
  for (int i = 0; i < count; i++) {
    const char *it = (items && items[i]) ? items[i] : "";
    size_t n = strlen(it);
    memcpy(out + off, it, n);
    off += n;
    if (i + 1 < count && sep_len) {
      memcpy(out + off, sep, sep_len);
      off += sep_len;
    }
  }
  out[off] = '\0';
  return out;
}

int sk_string_find(const char *haystack, const char *needle) {
  if (!haystack || !needle || !needle[0])
    return -1;
  const char *p = strstr(haystack, needle);
  if (!p)
    return -1;
  return (int)(p - haystack);
}

char *sk_string_insert(const char *text, int index, const char *insert) {
  if (!text)
    text = "";
  if (!insert)
    insert = "";
  int len = (int)strlen(text);
  if (index < 0)
    index = 0;
  if (index > len)
    index = len;
  size_t ins = strlen(insert);
  char *out = (char *)malloc((size_t)len + ins + 1);
  if (!out)
    return NULL;
  memcpy(out, text, (size_t)index);
  memcpy(out + index, insert, ins);
  memcpy(out + index + ins, text + index, (size_t)len - (size_t)index + 1);
  return out;
}

char *sk_string_remove_spaces(const char *text) {
  if (!text)
    return NULL;
  size_t n = strlen(text);
  char *out = (char *)malloc(n + 1);
  if (!out)
    return NULL;
  size_t j = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)text[i];
    if (!isspace(c))
      out[j++] = text[i];
  }
  out[j] = '\0';
  return out;
}

char *sk_string_to_snake(const char *text) { return string_case_conv(text, 0); }

char *sk_string_to_pascal(const char *text) {
  return string_case_conv(text, 1);
}

char *sk_string_to_camel(const char *text) { return string_case_conv(text, 2); }

char *sk_string_cut_at(const char *str, char delim) {
  return string_cut_at(str, delim);
}

char *sk_string_cut_before(const char *str, char delim) {
  return string_cut_before(str, delim);
}

char *sk_string_cut_after(const char *str, char delim) {
  return string_cut_after(str, delim);
}

char *sk_string_between(const char *str, char open, char close) {
  return string_between(str, open, close);
}

char *sk_string_inside(const char *str, char delim) {
  return string_inside(str, delim);
}

char *sk_string_trim(const char *str) { return string_trim(str); }

char *sk_string_to_lower(const char *str) { return string_to_lower(str); }

char *sk_string_to_upper(const char *str) { return string_to_upper(str); }

bool sk_string_starts_with(const char *str, const char *prefix) {
  return string_starts_with(str, prefix);
}

bool sk_string_starts_with_ci(const char *str, const char *prefix) {
  return string_starts_with_ci(str, prefix);
}

bool sk_string_ends_with(const char *str, const char *suffix) {
  return string_ends_with(str, suffix);
}

bool sk_string_equals_ci(const char *str, const char *other) {
  return string_equals_ci(str, other);
}

char *sk_string_replace(const char *str, const char *from, const char *to) {
  return string_replace(str, from, to);
}

char *sk_string_slice(const char *str, int start, int end) {
  return string_slice(str, start, end);
}

StringList sk_string_split(const char *str, const char *delimiter) {
  return String_Split(str, delimiter);
}

void ski_listbox_populate(const SkPopulateListbox *spec) {
  if (!spec)
    return;
  if (search_index_current())
    return;
  populate_listbox_ranked(
      &(PopulateListboxRanked){.lb = spec->lb,
                               .filter = spec->filter,
                               .items = spec->items,
                               .item_count = spec->count,
                               .filter_match = spec->filter_match,
                               .item_rank = spec->item_rank,
                               .item_selectable = spec->item_selectable});
}

SkSearchIndex *sk_search_create(void) { return search_index_create(); }

void sk_search_destroy(SkSearchIndex *idx) { search_index_destroy(idx); }

void sk_search_push_context(SkSearchIndex *idx, int source_id,
                            const char *context) {
  search_index_push_context(idx, source_id, context);
}

void sk_search_pop_context(SkSearchIndex *idx) {
  search_index_pop_context(idx);
}

void ski_search_add_text(const SkSearchAddTextSpec *spec) {
  search_index_add_text(&(SearchIndexAddText){.idx = spec->idx,
                                              .text = spec->text,
                                              .kind = spec->kind,
                                              .widget_name = spec->widget_name,
                                              .value = spec->value});
}

void sk_search_set_activate(SkSearchIndex *idx, SkSearchActivateFn activate,
                            void *ud) {
  search_index_set_activate(idx, activate, ud);
}

void sk_search_reindex(SkSearchIndex *idx, SkSearchRenderFn render, void *ud) {
  search_index_reindex(idx, render, ud);
}

int sk_search_query(SkSearchIndex *idx, const char *filter) {
  return search_index_query(idx, filter);
}

int sk_search_hit_count(const SkSearchIndex *idx) {
  return search_index_hit_count(idx);
}

const SkSearchHit *sk_search_hit_at(const SkSearchIndex *idx, int i) {
  return search_index_hit_at(idx, i);
}

void sk_search_activate(SkSearchIndex *idx, int hit_i) {
  search_index_activate(idx, hit_i);
}

bool sk_listbox_has_selection(ListBox *lb) {
  if (!lb)
    return false;
  return lb->selected_index != -1;
}

void sk_editbox_main_set_text(const char *text) {
  PromptState *state = current_prompt_state();
  if (!state || !state->eb)
    return;
  safe_copy(state->eb->filter, sizeof(state->eb->filter), text);
  state->eb->cursor = (size_t)strlen(state->eb->filter);
}

void sk_editbox_main_set_cursor(int position) {
  PromptState *state = current_prompt_state();
  if (!state || !state->eb)
    return;
  size_t len = strlen(state->eb->filter);
  size_t cursor = position < 0 ? 0 : (size_t)position;
  state->eb->cursor = cursor > len ? len : cursor;
}

int sk_editbox_main_cursor(void) {
  PromptState *state = current_prompt_state();
  return state && state->eb ? (int)state->eb->cursor : 0;
}

char *sk_editbox_main_text(void) {
  PromptState *state = current_prompt_state();
  return state && state->eb ? strdup(state->eb->filter) : NULL;
}

void ski_message(const SkMessageSpec *spec) {
  SkaldContext *ctx = SkaldContext_Get();
  if ((ctx && ctx->window.headless.active) || !MessagesEnabled)
    return;
  if (!spec)
    return;
  if (spec->name && spec->name[0] && sk_message_active(spec->name) &&
      Platform_MessageSetText(spec->name, spec->message))
    return;
  int w = spec->w > 0 ? spec->w : 0;
  int h = spec->h > 0 ? spec->h : 0;
  int mw = spec->mw > 0 ? spec->mw : 0;
  int mh = spec->mh > 0 ? spec->mh : 0;
  double timeout =
      spec->timeout > 0 ? spec->timeout : (double)TimeOutForMessages;
  if (spec->close_on_keypress)
    timeout = MSG_TIMEOUT_INDEFINITE;
  ColorRef color = spec->color_text ? spec->color_text : COLOR_TEXT;
  if (spec->hover_key && spec->hover_key[0]) {
    if (spec->render) {
      HoverPopupCtx *popup = hover_popup_ctx_new(
          &(HoverPopupCreate){.render = spec->render,
                              .render_data = spec->render_data,
                              .w = spec->w,
                              .h = spec->h});
      if (popup) {
        hover_widget_show((HoverWidgetShow){
            .key = spec->hover_key,
            .render = hover_popup_frame,
            .ud = popup,
            .owner_src = (void *)spec->render,
            .x = spec->x,
            .y = spec->y,
            .w = popup->w,
            .h = popup->h,
            .fps = spec->fps > 0 ? spec->fps : 1,
            .no_bg = spec->no_bg,
            .bg_hex = spec->color_bg
                          ? rgb_to_hex(spec->color_bg)
                          : (spec->no_bg ? 0UL : rgb_to_hex(COLOR_BG)),
            .release = hover_popup_ctx_free,
            .release_ud = popup});
      }
      return;
    }
    Platform_HoverMessage((HoverMessage){.key = spec->hover_key,
                                         .message = spec->message,
                                         .x = spec->x,
                                         .y = spec->y,
                                         .w = w,
                                         .h = h,
                                         .max_width = mw,
                                         .max_height = mh,
                                         .color = color,
                                         .no_bg = spec->no_bg});
    return;
  }
  MessageSlot slot = spec->slot ? spec->slot : (spec->render ? FREE : AUTO);
  if (slot == AUTO) {
    slot = is_popup_active(WH_NULL) ? TOP_CENTER_RELATIVE : BOTTOM_CENTER;
  } else if (slot == FREE) {
    Platform_DisplayMessage(
        (DisplayMessage){.message = spec->message,
                         .x = spec->x,
                         .y = spec->y,
                         .no_bg = spec->no_bg,
                         .w = w,
                         .h = h,
                         .max_width = mw,
                         .max_height = mh,
                         .timeout = timeout,
                         .color = color,
                         .render = spec->render ? spec->render : NULL,
                         .name = spec->name,
                         .render_data = spec->render_data,
                         .rounded = spec->rounded,
                         .radius = spec->radius,
                         .fps = spec->fps});
    return;
  }
  display_message_slot(&(MessageSlotSpec){.message = spec->message,
                                          .slot = slot,
                                          .max_w = mw,
                                          .max_h = mh,
                                          .prompt_gap = spec->prompt_gap,
                                          .timeout = timeout,
                                          .color = color,
                                          .render = spec->render,
                                          .render_data = spec->render_data,
                                          .name = spec->name,
                                          .win_w = spec->w,
                                          .win_h = spec->h,
                                          .rounded = spec->rounded,
                                          .radius = spec->radius,
                                          .fps = spec->fps,
                                          .no_bg = spec->no_bg});
}

bool sk_browser_open(const char *url) {
  if (!url) {
    return false;
  }
  return Platform_LaunchBrowserAtUrl(url, false);
}

bool sk_browser_search(const char *query) {
  if (!query)
    return false;
  return Platform_QueryBrowser(query);
}

bool sk_clipboard_sample(void) {
  bool changed = false;
  char *text = Platform_GetClipboardEntry();
  if (text && text[0]) {
    size_t n = clipboard_history_count();
    const SkClipboardEntry *e = n ? clipboard_history_get(n - 1) : NULL;
    if (!e || e->type != CLIPBOARD_TEXT || !e->text ||
        strcmp(e->text, text) != 0)
      changed = clipboard_history_push_text(text);
  }
  free(text);

  unsigned char *bytes = NULL;
  size_t len = 0;
  char *mime = NULL;
  if (Platform_GetClipboardImage(&bytes, &len, &mime)) {
    bool added = false;
    if (clipboard_history_push_image_bytes(bytes, len, mime, &added))
      changed |= added;
    free(bytes);
    free(mime);
  }
  return changed;
}

char *sk_clipboard_last_text(void) {
  sk_clipboard_sample();
  for (size_t i = clipboard_history_count(); i > 0; i--) {
    const SkClipboardEntry *e = clipboard_history_get(i - 1);
    if (e->type == CLIPBOARD_TEXT && e->text)
      return strdup(e->text);
  }
  return NULL;
}

char *sk_clipboard_last_image(void) {
  sk_clipboard_sample();
  for (size_t i = clipboard_history_count(); i > 0; i--) {
    const SkClipboardEntry *e = clipboard_history_get(i - 1);
    if (e->type == CLIPBOARD_IMAGE && e->image_path)
      return strdup(e->image_path);
  }
  return NULL;
}

bool sk_clipboard_paste(void) {
  char *content = Platform_GetClipboardEntry();
  if (!content)
    return false;
  bool ok = Platform_PasteContent(content);
  free(content);
  return ok;
}

bool sk_text_paste(const char *content) {
  if (!content)
    return false;
  return Platform_PasteContent(content);
}

char *ski_editbox_popup(const SkEditPopupSpec *spec) {
  if (!spec)
    return NULL;
  const char *initial_text = spec->initial_text;
  int x = spec->x ? spec->x : 0;
  int y = spec->y ? spec->y : 0;
  int w = spec->w ? spec->w : 600;
  int h = spec->h ? spec->h : 40;
  ListBox *lb = spec ? spec->lb : NULL;
  int *out_index = spec ? spec->out_index : NULL;
  int idx = lb ? lb->selected_index : -1;
  int true_idx = (lb && idx >= 0 && idx < lb->item_count)
                     ? lb->matching_indices[idx]
                     : idx;
  if (out_index)
    *out_index = -1;
  WindowManager *wm = window_manager_get();
  if (!wm)
    return NULL;
  TextPromptRenderData *render_data = calloc(1, sizeof(*render_data));
  if (!render_data)
    return NULL;
  PromptSpec pspec =
      text_prompt_spec(&(TextPrompt){.render_data = render_data,
                                     .placeholder = NULL,
                                     .initial_text = initial_text,
                                     .x = x,
                                     .y = y,
                                     .w = w,
                                     .h = h});
  {
    SkaldContext *ctx = SkaldContext_Get();
    if (ctx) {
      ctx->window.editbox_placed = false;
      ctx->window.listbox_placed = false;
      ctx->window.band_active = false;
    }
  }
  bool saved_multi = atomic_load_explicit(&AllowMultiplePromptWindows,
                                          memory_order_acquire);
  atomic_store_explicit(&AllowMultiplePromptWindows, false,
                        memory_order_release);
  char *r = prompt_user_run(wm, &pspec);
  atomic_store_explicit(&AllowMultiplePromptWindows, saved_multi,
                        memory_order_release);
  free(render_data);
  if (r && out_index)
    *out_index = true_idx;
  if (lb && idx >= 0) {
    int keep_idx = idx < lb->item_count ? idx : lb->item_count - 1;
    if (keep_idx >= 0)
      lb->selected_index = keep_idx;
  }
  return r ? strdup(r) : NULL;
}

bool sk_file_replace_line(const char *filepath, int line_index,
                          const char *new_text) {
  if (!filepath || !new_text || line_index < 0)
    return false;
  SkStringList files = sk_file_read_lines(filepath);
  if ((size_t)line_index >= files.count) {

    sk_string_list_free(&files);
    return false;
  }
  free(files.items[line_index]);
  files.items[line_index] = NULL;
  files.items[line_index] = strdup(new_text);
  if (!files.items[line_index]) {

    sk_string_list_free(&files);
    return false;
  }
  bool ok =
      sk_file_write_lines(filepath, (const char **)files.items, files.count);
  sk_string_list_free(&files);
  return ok;
}

bool sk_window_focus_by_title(const char *title) {
  if (!title) {
    return false;
  }
  return Platform_FocusWindow(title);
}

SkWindowHandle sk_window_find_by_title(const char *title) {
  return Platform_GetWindowByTitle(title);
}

SkWindowHandle sk_window_find_by_root_atom(const char *atom) {
  return Platform_GetWindowByRootAtom(atom);
}

SkWindowHandle sk_window_find_by_id(const char *id) {
  return Platform_GetWindowById(id);
}

SkWindowHandle sk_window_held(void) { return Platform_GetHeldWindow(); }

bool sk_window_move(SkWindowHandle window, SkPos pos) {
  return Platform_MoveWindow(window, pos.x, pos.y);
}

bool sk_window_set_size(SkWindowHandle window, int w, int h) {
  return Platform_SetWindowSize(window, w, h);
}

bool sk_window_set_opacity(SkWindowHandle window, int percent) {
  return Platform_SetWindowOpacityFor(window, percent);
}

SkRect sk_window_geometry(SkWindowHandle window) {
  return Platform_GetWindowGeometry(window);
}

bool ski_window_set_geometry(SkWindowHandle window, const SkRect *rect) {
  if (!rect)
    return false;
  return Platform_SetWindowGeometry(window, *rect);
}

bool sk_window_set_string_property(SkWindowHandle window, const char *atom,
                                   const char *value) {
  return Platform_SetWindowStringProperty(window, atom, value);
}

bool sk_window_set_long_property(SkWindowHandle window, const char *atom,
                                 long value) {
  return Platform_SetWindowLongProperty(window, atom, value);
}

bool sk_window_send_message(SkWindowHandle window, const char *atom,
                            long data) {
  return Platform_SendWindowMessage(window, atom, data);
}

bool sk_active_close(void) { return Platform_CloseActiveWindow(); }

bool sk_message_dismiss(const char *name) {
  return sk_message_dismiss_platform(name);
}

bool sk_message_active(const char *name) {
  return Platform_MessageActive(name);
}

bool sk_active_toggle_fullscreen(void) {
  return Platform_ToggleFullscreenActive();
}

bool sk_active_move_to_monitor(bool right) {
  return Platform_MoveActiveWindowToMonitor(right);
}

bool sk_active_move_left(void) { return Platform_MoveActiveWindowLeft(); }

bool sk_active_move_right(void) { return Platform_MoveActiveWindowRight(); }

bool sk_window_focus_left(void) { return Platform_FocusWindowLeft(); }

bool sk_window_focus_right(void) { return Platform_FocusWindowRight(); }

bool sk_active_move_up(void) { return Platform_MoveActiveWindowUp(); }

bool sk_active_move_down(void) { return Platform_MoveActiveWindowDown(); }

bool sk_window_focus_up(void) { return Platform_FocusWindowUp(); }

bool sk_window_focus_down(void) { return Platform_FocusWindowDown(); }

bool sk_active_toggle_minimized(void) {
  return Platform_MinimizeActiveWindow();
}

bool sk_active_toggle_maximized(void) {
  return Platform_ToggleMaximizeActiveWindow();
}

bool sk_active_toggle_always_on_top(void) {
  return Platform_ToggleAlwaysOnTopActiveWindow();
}

bool sk_active_raise(void) { return Platform_RaiseActiveWindow(); }

bool sk_active_lower(void) { return Platform_LowerActiveWindow(); }

bool sk_active_center(void) { return Platform_CenterActiveWindow(); }

bool sk_active_snap(SnapPreset preset) {
  return Platform_SnapActiveWindow(preset);
}

long sk_active_pid(void) { return Platform_GetActiveWindowPid(); }

bool sk_workspace_switch(int index) {
  return Platform_SwitchToWorkspace(index);
}

bool sk_active_move_to_workspace(int index) {
  return Platform_MoveActiveWindowToWorkspace(index);
}

bool sk_active_set_opacity(int percent) {
  return Platform_SetActiveWindowOpacity(percent);
}

bool sk_window_close_all_by_title(const char *needle) {
  return Platform_CloseWindowsByTitle(needle);
}

bool sk_window_close_all_by_id(const char *needle) {
  return Platform_CloseWindowsById(needle);
}

bool sk_config_reload(void) { return config_reload(); }

bool sk_config_save(void) { return config_save(); }

void sk_refresh(void) {
  Platform_ResetUIScale();
  Platform_ApplyUIScale();
  Platform_PrewarmBackgroundPixmap();
  ui_request_popup_repaint();
}

void sk_refresh_request(void) {
  prompt_refresh(current_prompt_state());
  ui_request_popup_repaint();
}

bool sk_config_commit(void) {
  bool ok = sk_config_save();
  sk_refresh();
  return ok;
}

const char *sk_theme_get(void) {
  const char *theme = atomic_load_explicit(&Theme, memory_order_acquire);
  return (theme && theme[0]) ? theme : NULL;
}

int sk_theme_count(void) { return (int)theme_count(); }

const char *sk_theme_name_at(int index) {
  if (index < 0)
    return NULL;
  const ThemeEntry *e = theme_entry_at((size_t)index);
  return e ? e->name : NULL;
}

bool sk_theme_set(const char *name) {
  if (!name || !name[0])
    return false;
  const ThemeEntry *e = theme_find(name);
  if (!e)
    return false;
  atomic_store_explicit(&Theme, e->name, memory_order_release);
  theme_apply();
  if (!config_save())
    log_warn("could not save theme selection");
  ui_request_popup_repaint();
  return true;
}

char *ski_popup(const PopupSpec *spec) {
  if (!spec)
    return NULL;
  WindowManager *wm = window_manager_get();
  if (!wm)
    return NULL;
  const char *placeholder = spec->placeholder;
  if (spec->password_mode && (!placeholder || !placeholder[0]))
    placeholder = "Enter Password:";
  TextPromptRenderData *render_data = calloc(1, sizeof(*render_data));
  if (!render_data)
    return NULL;
  PromptSpec pspec =
      text_prompt_spec(&(TextPrompt){.render_data = render_data,
                                     .placeholder = placeholder,
                                     .initial_text = NULL,
                                     .x = spec->x,
                                     .y = spec->y,
                                     .w = spec->w ? spec->w : 600,
                                     .h = spec->h ? spec->h : 70});
  pspec.password_mode = spec->password_mode;
  bool saved_multi = atomic_load_explicit(&AllowMultiplePromptWindows,
                                          memory_order_acquire);
  atomic_store_explicit(&AllowMultiplePromptWindows, false,
                        memory_order_release);
  char *r = window_manager_show_prompt(wm, &pspec);
  atomic_store_explicit(&AllowMultiplePromptWindows, saved_multi,
                        memory_order_release);
  free(render_data);
  return r ? strdup(r) : NULL;
}

bool ski_text_draw(const SkTextSpec *spec) {
  if (!spec) {
    return false;
  }
  char tmp[2] = {0};
  const char *real_text = text_resolve(spec->text, tmp);
  if (!real_text)
    return false;
  if (capture_text(real_text))
    return true;
  ColorRef col = (spec->color == COLOR_AUTO || spec->color == 0) ? COLOR_TEXT
                                                                : spec->color;
  int draw_x = spec->x - (spec->no_hscroll ? 0 : listbox_get_row_h_scroll());
  int draw_y = spec->y;
  const char *align = spec->align && string_contains_ci(spec->align, "RIGHT")
                          ? "RIGHT"
                          : "LEFT";
  FontHandle fh = spec->font;
  return Platform_DrawTextRaw((DrawTextRaw){.x = draw_x,
                                            .y = draw_y,
                                            .text = real_text,
                                            .color = rgb_to_hex(col),
                                            .font = fh,
                                            .align = (char *)align,
                                            .pad = spec->pad,
                                            .font_size = spec->font_size,
                                            .angle = spec->angle});
}

bool ski_text_draw_segments(const SkTextSegmentsSpec *spec) {
  if (!spec || !spec->segments || spec->count <= 0)
    return false;
  int total = 0;
  for (int i = 0; i < spec->count; i++)
    total += text_segment_width(&spec->segments[i], spec->font_size);
  int start_x = spec->pad > 0 ? spec->pad : spec->x;
  const char *align = spec->align ? spec->align : "LEFT";
  if (string_contains_ci(align, "CENTER"))
    start_x -= total / 2;
  else if (string_contains_ci(align, "RIGHT"))
    start_x -= total;
  int cx = start_x;
  bool ok = true;
  for (int i = 0; i < spec->count; i++) {
    const SkTextSegment *seg = &spec->segments[i];
    if (!seg->text || !seg->text[0])
      continue;
    unsigned long color = seg->color;
    if (color == COLOR_AUTO)
      color = spec->color;
    if (!ski_text_draw(&(SkTextSpec){.text = seg->text,
                                     .x = cx,
                                     .y = spec->y,
                                     .color = color,
                                     .font = spec->font,
                                     .font_size = spec->font_size,
                                     .align = "LEFT",
                                     .no_hscroll = spec->no_hscroll,
                                     .angle = spec->angle}))
      ok = false;
    cx += text_segment_width(seg, spec->font_size);
  }
  return ok;
}

int ski_text_draw_wrapped(const SkTextWrappedSpec *spec) {
  if (!spec)
    return 0;
  int fs = spec->font_size > 0 ? spec->font_size : FontSize;
  int line_h = spec->line_height > 0 ? spec->line_height : fs + 4;
  int max_w =
      spec->w > 40 ? spec->w : (spec->max_width > 40 ? spec->max_width : 40);
  int max_lines =
      spec->h > 0 ? (spec->h + line_h - 1) / line_h : INT_MAX / line_h;
  if (max_lines < 1)
    max_lines = 1;
  if (search_index_current() && !spec->measure_only) {
    if (spec->segments && spec->count > 0) {
      for (int i = 0; i < spec->count; i++) {
        const char *text = spec->segments[i].text;
        if (text && text[0])
          search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                      .text = text,
                                                      .kind = SK_SEARCH_TEXT,
                                                      .widget_name = NULL,
                                                      .value = NULL});
      }
    } else if (spec->text && spec->text[0]) {
      search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                  .text = spec->text,
                                                  .kind = SK_SEARCH_TEXT,
                                                  .widget_name = NULL,
                                                  .value = NULL});
    }
    return spec->y;
  }
  bool use_segments = spec->segments && spec->count > 0;
  int nseg = use_segments ? spec->count : (spec->text ? 1 : 0);
  if (!nseg)
    return spec->y;
  WrappedWord *words = NULL;
  int count = 0, cap = 0;
  int space_w = sk_text_width(" ", fs);
  int pending_breaks = 0;
  int lead = 0;
  for (int si = 0; si < nseg; si++) {
    const char *text = use_segments ? spec->segments[si].text : spec->text;
    unsigned long color = use_segments ? spec->segments[si].color : spec->color;
    if (!text)
      continue;
    char word[256];
    size_t wn = 0;
    for (const char *p = text; *p; p++) {
      unsigned char ch = (unsigned char)*p;
      if (ch == '\n') {
        if (wn) {
          wrapped_word_push(&(WrappedWordPush){.words = &words,
                                               .count = &count,
                                               .cap = &cap,
                                               .s = word,
                                               .len = wn,
                                               .color = color,
                                               .lead = lead,
                                               .breaks = pending_breaks,
                                               .font_size = fs});
          wn = 0;
          pending_breaks = 0;
        }
        pending_breaks++;
        lead = 0;
        continue;
      }
      if (isspace(ch)) {
        if (wn) {
          wrapped_word_push(&(WrappedWordPush){.words = &words,
                                               .count = &count,
                                               .cap = &cap,
                                               .s = word,
                                               .len = wn,
                                               .color = color,
                                               .lead = lead,
                                               .breaks = pending_breaks,
                                               .font_size = fs});
          wn = 0;
          pending_breaks = 0;
          lead = 0;
        }
        lead++;
        continue;
      }
      if (wn < sizeof(word) - 1)
        word[wn++] = (char)ch;
    }
    if (wn)
      wrapped_word_push(&(WrappedWordPush){.words = &words,
                                           .count = &count,
                                           .cap = &cap,
                                           .s = word,
                                           .len = wn,
                                           .color = color,
                                           .lead = lead,
                                           .breaks = pending_breaks,
                                           .font_size = fs});
  }
  int line = 0, cx = 0, max_line = 0;
  for (int i = 0; i < count; i++) {
    WrappedWord *w = &words[i];
    if (w->breaks) {
      line += w->breaks;
      cx = 0;
    }
    cx += w->lead * space_w;
    if (cx > 0 && cx + w->width > max_w) {
      line++;
      cx = w->lead * space_w;
    }
    w->line = line;
    w->x = cx;
    cx += w->width;
    if (line > max_line)
      max_line = line;
  }
  max_line += pending_breaks;
  int *line_w = calloc((size_t)max_line + 1, sizeof(*line_w));
  if (!line_w) {
    free(words);
    return spec->y;
  }
  for (int i = 0; i < count; i++) {
    WrappedWord *w = &words[i];
    int end = w->x + w->width;
    if (line_w[w->line] < end)
      line_w[w->line] = end;
  }
  if (!spec->measure_only) {
    DrawCanvas *canvas = draw_state_get();
    int old_x0 = canvas->clip_x0;
    int old_x1 = canvas->clip_x1;
    int old_y0 = canvas->clip_y0;
    int old_y1 = canvas->clip_y1;
    bool clipped = spec->w > 0 || spec->h > 0;
    if (clipped)
      draw_state_set_clip_rect(spec->w > 0 ? spec->x : old_x0,
                               spec->w > 0 ? spec->x + spec->w : old_x1,
                               spec->h > 0 ? spec->y : old_y0,
                               spec->h > 0 ? spec->y + spec->h : old_y1);
    const char *align = spec->align ? spec->align : "LEFT";
    for (int i = 0; i < count; i++) {
      WrappedWord *w = &words[i];
      if (w->line >= max_lines)
        continue;
      int offset = 0;
      if (string_contains_ci(align, "CENTER"))
        offset = (max_w - line_w[w->line]) / 2;
      else if (string_contains_ci(align, "RIGHT"))
        offset = max_w - line_w[w->line];
      if (offset < 0)
        offset = 0;
      ski_text_draw(&(SkTextSpec){.text = w->text,
                                  .x = spec->x + offset + w->x,
                                  .y = spec->y + w->line * line_h,
                                  .color = w->color,
                                  .font = spec->font,
                                  .font_size = fs,
                                  .align = "LEFT",
                                  .no_hscroll = spec->no_hscroll,
                                  .angle = spec->angle});
    }
    if (clipped)
      draw_state_set_clip_rect(old_x0, old_x1, old_y0, old_y1);
  }
  free(line_w);
  free(words);
  int visible_lines = max_line + 1;
  if (visible_lines > max_lines)
    visible_lines = max_lines;
  return spec->y + visible_lines * line_h;
}

bool ski_text_draw_centered(const SkTextCenteredSpec *spec) {
  if (!spec)
    return false;
  char tmp[2] = {0};
  const char *real_text = text_resolve(spec->text, tmp);
  if (!real_text)
    return false;
  if (capture_text(real_text))
    return true;
  ColorRef col = spec->color == COLOR_AUTO ? COLOR_TEXT : spec->color;
  Platform_DrawTextCentered((DrawTextCentered){.x = spec->x,
                                               .y = spec->y,
                                               .w = spec->w,
                                               .h = spec->h,
                                               .text = real_text,
                                               .color = rgb_to_hex(col),
                                               .font = spec->font,
                                               .font_size = spec->font_size});
  return true;
}

int ski_text_wrap_layout(SkTextWrapLayout *argspec) {
  return text_wrap_layout(&(TextWrapLayout){.text = argspec->text,
                                            .x0 = argspec->pos.x,
                                            .y0 = argspec->pos.y,
                                            .max_width = argspec->max_width,
                                            .line_height = argspec->line_height,
                                            .measure = argspec->measure,
                                            .ctx = argspec->ctx,
                                            .out = argspec->out,
                                            .maxout = argspec->maxout});
}

int ski_text_measure_wrapped(const SkMeasureSpec *spec) {
  if (!spec || !spec->text) {
    return 0;
  }
  int font_size = spec->font_size;
  if (font_size <= 0)
    font_size = FontSize;
  int line_height = spec->line_height;
  if (line_height <= 0)
    line_height = font_size + 4;
  WrapCtx ctx;
  ctx.color = 0;
  ctx.font_size = font_size;
  int cap = (int)strlen(spec->text) + 1;
  return text_wrap_layout(&(TextWrapLayout){.text = spec->text,
                                            .x0 = spec->x,
                                            .y0 = spec->y,
                                            .max_width = spec->max_width,
                                            .line_height = line_height,
                                            .measure = wrap_measure_thunk,
                                            .ctx = &ctx,
                                            .out = spec->out_positions,
                                            .maxout = cap});
}

bool ski_editbox_place(const SkEditSpec *spec) {
  if (!spec)
    return false;
  EditSpec copy = {
      .name = spec->name,
      .buffer = spec->buffer,
      .buffer_size = spec->buffer_size,
      .x = spec->x,
      .y = spec->y,
      .w = spec->w,
      .h = spec->h,
      .placeholder = spec->placeholder,
      .initial_text = spec->initial_text,
      .color_bg = spec->color_bg,
      .color_text = spec->color_text,
      .font = spec->font,
      .font_size = spec->font_size,
      .caret_h = spec->caret_h,
      .caret_w = spec->caret_w,
      .caret_x = spec->caret_x,
      .caret_y = spec->caret_y,
      .caret_pos = spec->caret_pos,
      .text_y = spec->text_y,
      .auto_focus = spec->auto_focus,
      .hide_caret = spec->hide_caret,
      .primary = spec->primary,
      .no_tab = spec->no_tab,
      .wrapped = spec->wrapped,
  };
  return place_editbox(&copy);
}

const char *sk_editbox_text(const char *name) {
  EditBox *eb = editbox_registry_lookup(current_prompt_state(), name);
  return eb ? eb->filter : NULL;
}

bool sk_editbox_set_text(const char *name, const char *text) {
  if (!text)
    return false;
  PromptState *state = current_prompt_state();
  EditBox *eb = editbox_registry_lookup(state, name);
  if (!eb)
    return false;
  safe_copy(eb->filter, sizeof(eb->filter), text);
  eb->cursor = strlen(eb->filter);
  eb->sel_start = -1;
  eb->sel_end = -1;
  eb->scroll_offset = 0;
  editbox_registry_sync(state);
  return true;
}

const char *sk_editbox_active(void) {
  return editbox_registry_active_name(current_prompt_state());
}

void sk_editbox_set_active(const char *name) {
  editbox_registry_set_active(current_prompt_state(), name);
}

SkImage sk_image_from_window_title(const char *title) {
  return image_take(Platform_CaptureWindowByTitle(title));
}

SkImage sk_image_from_window_id(const char *id) {
  return image_take(Platform_CaptureWindowById(id));
}

SkImage sk_image_from_path(const char *path) {
  SkImage empty = {0};
  if (!path || !path[0])
    return empty;
  char asset[MAX_PATH];
  const char *resolved =
      feature_path_resolve_asset_or_path(__builtin_return_address(0), path,
                                         asset, sizeof(asset));
  int w = 0, h = 0;
  unsigned char *src = stbi_load(resolved, &w, &h, NULL, 4);
  if (!src || w <= 0 || h <= 0) {
    log_error("sk_image_from_path: cannot decode '%s': %s", resolved,
              stbi_failure_reason());
    free(src);
    return empty;
  }
  SkImage image = image_buf_alloc(w, h);
  if (!image_buf_valid(image)) {
    stbi_image_free(src);
    return empty;
  }
  for (int i = 0; i < w * h; i++) {
    unsigned char r = src[i * 4 + 0], g = src[i * 4 + 1], b = src[i * 4 + 2],
                  a = src[i * 4 + 3];
    uint32_t px = ((uint32_t)a << 24) |
                  ((uint32_t)((r * a) / 255) << 16) |
                  ((uint32_t)((g * a) / 255) << 8) |
                  (uint32_t)((b * a) / 255);
    memcpy(image.pixels + (size_t)i * 4, &px, 4);
  }
  stbi_image_free(src);
  return image;
}

void sk_image_free(SkImage image) { Platform_FreeImage(&image); }

SkImage sk_image_copy(SkImage image) {
  if (!image_buf_valid(image))
    return (SkImage){0};
  SkImage out = image_buf_alloc(image.w, image.h);
  if (!image_buf_valid(out))
    return out;
  memcpy(out.pixels, image.pixels, (size_t)image.w * (size_t)image.h * 4);
  return out;
}

SkImage sk_image_crop(SkImage image, SkRect rect) {
  if (!image_buf_valid(image))
    return (SkImage){0};
  int x = rect.x, y = rect.y, w = rect.w, h = rect.h;
  if (x < 0) {
    w += x;
    x = 0;
  }
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (x + w > image.w)
    w = image.w - x;
  if (y + h > image.h)
    h = image.h - y;
  if (w <= 0 || h <= 0)
    return (SkImage){0};
  SkImage out = image_buf_alloc(w, h);
  if (!image_buf_valid(out))
    return out;
  for (int row = 0; row < h; row++)
    memcpy(out.pixels + (size_t)row * w * 4,
           image.pixels + ((size_t)(y + row) * image.w + (size_t)x) * 4,
           (size_t)w * 4);
  return out;
}

SkImage sk_image_resize(SkImage image, int w, int h) {
  if (!image_buf_valid(image) || w <= 0 || h <= 0)
    return (SkImage){0};
  SkImage out = image_buf_alloc(w, h);
  if (!image_buf_valid(out))
    return out;
  for (int y = 0; y < h; y++) {
    int sy = (y * image.h) / h;
    for (int x = 0; x < w; x++) {
      int sx = (x * image.w) / w;
      image_buf_set(out, x, y, image_buf_px(image, sx, sy));
    }
  }
  return out;
}

SkImage sk_image_flip(SkImage image, bool horizontal, bool vertical) {
  if (!image_buf_valid(image))
    return (SkImage){0};
  SkImage out = image_buf_alloc(image.w, image.h);
  if (!image_buf_valid(out))
    return out;
  for (int y = 0; y < image.h; y++)
    for (int x = 0; x < image.w; x++) {
      int sx = horizontal ? (image.w - 1 - x) : x;
      int sy = vertical ? (image.h - 1 - y) : y;
      image_buf_set(out, x, y, image_buf_px(image, sx, sy));
    }
  return out;
}

SkImage sk_image_rotate(SkImage image, int degrees) {
  if (!image_buf_valid(image))
    return (SkImage){0};
  int d = ((degrees % 360) + 360) % 360;
  if (d == 0)
    return sk_image_copy(image);
  int out_w = (d == 90 || d == 270) ? image.h : image.w;
  int out_h = (d == 90 || d == 270) ? image.w : image.h;
  SkImage out = image_buf_alloc(out_w, out_h);
  if (!image_buf_valid(out))
    return out;
  for (int y = 0; y < image.h; y++)
    for (int x = 0; x < image.w; x++) {
      uint32_t px = image_buf_px(image, x, y);
      int dx = x, dy = y;
      if (d == 90) {
        dx = image.h - 1 - y;
        dy = x;
      } else if (d == 180) {
        dx = image.w - 1 - x;
        dy = image.h - 1 - y;
      } else if (d == 270) {
        dx = y;
        dy = image.w - 1 - x;
      } else {
        dx = x;
        dy = y;
      }
      image_buf_set(out, dx, dy, px);
    }
  return out;
}

SkImage sk_image_grayscale(SkImage image) {
  SkImage out = sk_image_copy(image);
  if (!image_buf_valid(out))
    return out;
  for (int i = 0; i < out.w * out.h; i++) {
    unsigned char *p = out.pixels + i * 4;
    unsigned char g =
        (unsigned char)((p[2] * 30 + p[1] * 59 + p[0] * 11) / 100);
    p[0] = g;
    p[1] = g;
    p[2] = g;
  }
  return out;
}

SkImage sk_image_invert(SkImage image) {
  SkImage out = sk_image_copy(image);
  if (!image_buf_valid(out))
    return out;
  for (int i = 0; i < out.w * out.h; i++) {
    unsigned char *p = out.pixels + i * 4;
    p[0] = 255 - p[0];
    p[1] = 255 - p[1];
    p[2] = 255 - p[2];
  }
  return out;
}

SkImage sk_image_tint(SkImage image, ColorRef color) {
  SkImage out = sk_image_copy(image);
  if (!image_buf_valid(out))
    return out;
  unsigned char tr = (unsigned char)(color & 0xFF),
                tg = (unsigned char)((color >> 8) & 0xFF),
                tb = (unsigned char)((color >> 16) & 0xFF);
  for (int i = 0; i < out.w * out.h; i++) {
    unsigned char *p = out.pixels + i * 4;
    p[2] = (unsigned char)((p[2] * tr) / 255);
    p[1] = (unsigned char)((p[1] * tg) / 255);
    p[0] = (unsigned char)((p[0] * tb) / 255);
  }
  return out;
}

SkImage sk_image_brightness(SkImage image, int amount) {
  SkImage out = sk_image_copy(image);
  if (!image_buf_valid(out))
    return out;
  for (int i = 0; i < out.w * out.h; i++) {
    unsigned char *p = out.pixels + i * 4;
    int r = p[2] + amount, g = p[1] + amount, b = p[0] + amount;
    p[2] = clamp_u8((float)r);
    p[1] = clamp_u8((float)g);
    p[0] = clamp_u8((float)b);
  }
  return out;
}

SkImage sk_image_contrast(SkImage image, float amount) {
  SkImage out = sk_image_copy(image);
  if (!image_buf_valid(out))
    return out;
  for (int i = 0; i < out.w * out.h; i++) {
    unsigned char *p = out.pixels + i * 4;
    p[2] = clamp_u8((p[2] - 128.0f) * amount + 128.0f);
    p[1] = clamp_u8((p[1] - 128.0f) * amount + 128.0f);
    p[0] = clamp_u8((p[0] - 128.0f) * amount + 128.0f);
  }
  return out;
}

SkImage sk_image_blur(SkImage image, int radius) {
  if (!image_buf_valid(image) || radius <= 0)
    return sk_image_copy(image);
  SkImage out = image_buf_alloc(image.w, image.h);
  if (!image_buf_valid(out))
    return out;
  for (int y = 0; y < image.h; y++)
    for (int x = 0; x < image.w; x++) {
      int sr = 0, sg = 0, sb = 0, sa = 0, c = 0;
      for (int dy = -radius; dy <= radius; dy++)
        for (int dx = -radius; dx <= radius; dx++) {
          int sx = x + dx, sy = y + dy;
          if (sx < 0 || sy < 0 || sx >= image.w || sy >= image.h)
            continue;
          uint32_t px = image_buf_px(image, sx, sy);
          sr += (px >> 16) & 0xFF;
          sg += (px >> 8) & 0xFF;
          sb += px & 0xFF;
          sa += (px >> 24) & 0xFF;
          c++;
        }
      if (!c)
        c = 1;
      image_buf_set(out, x, y,
                    ((uint32_t)(sa / c) << 24) | ((uint32_t)(sr / c) << 16) |
                        ((uint32_t)(sg / c) << 8) | (uint32_t)(sb / c));
    }
  return out;
}

SkColor sk_image_pixel(SkImage image, SkPos pos) {
  uint32_t px = image_buf_px(image, pos.x, pos.y);
  return SK_COLOR((px >> 16) & 0xFF, (px >> 8) & 0xFF, px & 0xFF);
}

SkColor *sk_image_pixels(SkImage image, int *out_count) {
  if (out_count)
    *out_count = 0;
  if (!image_buf_valid(image))
    return NULL;
  int n = image.w * image.h;
  SkColor *out = (SkColor *)malloc(sizeof(SkColor) * (size_t)n);
  if (!out)
    return NULL;
  for (int i = 0; i < n; i++) {
    uint32_t px = 0;
    memcpy(&px, image.pixels + i * 4, 4);
    out[i] = SK_COLOR((px >> 16) & 0xFF, (px >> 8) & 0xFF, px & 0xFF);
  }
  if (out_count)
    *out_count = n;
  return out;
}

void sk_image_pixels_free(SkColor *pixels) { free(pixels); }

SkRect sk_image_alpha_border(SkImage image, float threshold) {
  SkRect r = {0};
  if (!image_buf_valid(image))
    return r;
  int minx = image.w, miny = image.h, maxx = -1, maxy = -1;
  int thr = (int)(threshold * 255.0f);
  for (int y = 0; y < image.h; y++)
    for (int x = 0; x < image.w; x++) {
      uint32_t px = image_buf_px(image, x, y);
      int a = (px >> 24) & 0xFF;
      if (a > thr) {
        if (x < minx)
          minx = x;
        if (y < miny)
          miny = y;
        if (x > maxx)
          maxx = x;
        if (y > maxy)
          maxy = y;
      }
    }
  if (maxx >= minx && maxy >= miny) {
    r.x = minx;
    r.y = miny;
    r.w = maxx - minx + 1;
    r.h = maxy - miny + 1;
  }
  return r;
}

SkImage sk_image_alpha_crop(SkImage image, float threshold) {
  SkRect r = sk_image_alpha_border(image, threshold);
  if (r.w <= 0 || r.h <= 0)
    return (SkImage){0};
  return sk_image_crop(image, r);
}

SkImage sk_image_gen_color(int w, int h, ColorRef color) {
  SkImage out = image_buf_alloc(w, h);
  if (!image_buf_valid(out))
    return out;
  uint32_t px = (0xFFu << 24) | ((uint32_t)((color >> 16) & 0xFF) << 16) |
                ((uint32_t)((color >> 8) & 0xFF) << 8) |
                (uint32_t)(color & 0xFF);
  unsigned char r = (unsigned char)(color & 0xFF),
                g = (unsigned char)((color >> 8) & 0xFF),
                b = (unsigned char)((color >> 16) & 0xFF);
  px = (0xFFu << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  for (int i = 0; i < w * h; i++)
    memcpy(out.pixels + i * 4, &px, 4);
  return out;
}

SkImage sk_image_gen_gradient(int w, int h, ColorRef top, ColorRef bottom) {
  SkImage out = image_buf_alloc(w, h);
  if (!image_buf_valid(out))
    return out;
  for (int y = 0; y < h; y++) {
    float t = (h <= 1) ? 0.0f : (float)y / (float)(h - 1);
    ColorRef c = sk_color_blend(top, bottom, t);
    unsigned char r = (unsigned char)(c & 0xFF),
                  g = (unsigned char)((c >> 8) & 0xFF),
                  b = (unsigned char)((c >> 16) & 0xFF);
    uint32_t px =
        (0xFFu << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    for (int x = 0; x < w; x++)
      memcpy(out.pixels + ((size_t)y * w + x) * 4, &px, 4);
  }
  return out;
}

bool sk_image_draw_into(SkImage dst, SkImage src, SkRect dst_rect) {
  if (!image_buf_valid(dst) || !image_buf_valid(src))
    return false;
  int dw = dst_rect.w > 0 ? dst_rect.w : src.w;
  int dh = dst_rect.h > 0 ? dst_rect.h : src.h;
  for (int y = 0; y < dh; y++)
    for (int x = 0; x < dw; x++) {
      int sx = (x * src.w) / dw, sy = (y * src.h) / dh;
      int dx = dst_rect.x + x, dy = dst_rect.y + y;
      if (dx < 0 || dy < 0 || dx >= dst.w || dy >= dst.h)
        continue;
      image_buf_set(dst, dx, dy, image_buf_px(src, sx, sy));
    }
  return true;
}

bool sk_image_save(SkImage image, const char *path) {
  if (!image_buf_valid(image) || !path)
    return false;
  char *ext = lower_ext(path);
  if (!ext)
    return false;
  unsigned char *rgba = (unsigned char *)malloc((size_t)image.w * image.h * 4);
  if (!rgba) {
    free(ext);
    return false;
  }
  for (int i = 0; i < image.w * image.h; i++) {
    unsigned char *p = image.pixels + i * 4;
    rgba[i * 4] = p[2];
    rgba[i * 4 + 1] = p[1];
    rgba[i * 4 + 2] = p[0];
    rgba[i * 4 + 3] = p[3];
  }
  int ok = 0;
  if (strcmp(ext, "png") == 0)
    ok = stbi_write_png(path, image.w, image.h, 4, rgba, image.w * 4);
  else if (strcmp(ext, "jpg") == 0 || strcmp(ext, "jpeg") == 0)
    ok = stbi_write_jpg(path, image.w, image.h, 4, rgba, 90);
  else if (strcmp(ext, "bmp") == 0)
    ok = stbi_write_bmp(path, image.w, image.h, 4, rgba);
  else if (strcmp(ext, "tga") == 0)
    ok = stbi_write_tga(path, image.w, image.h, 4, rgba);
  else
    ok = stbi_write_png(path, image.w, image.h, 4, rgba, image.w * 4);
  free(rgba);
  free(ext);
  return ok != 0;
}

unsigned char *sk_image_encode(SkImage image, const char *format,
                               int *out_len) {
  if (out_len)
    *out_len = 0;
  if (!image_buf_valid(image))
    return NULL;
  unsigned char *rgba = (unsigned char *)malloc((size_t)image.w * image.h * 4);
  if (!rgba)
    return NULL;
  for (int i = 0; i < image.w * image.h; i++) {
    unsigned char *p = image.pixels + i * 4;
    rgba[i * 4] = p[2];
    rgba[i * 4 + 1] = p[1];
    rgba[i * 4 + 2] = p[0];
    rgba[i * 4 + 3] = p[3];
  }

  struct {
    unsigned char *buf;
    int len;
    int cap;
  } ctx = {0};

  const char *fmt = format ? format : "png";
  int ok = 0;
  if (strcmp(fmt, "jpg") == 0 || strcmp(fmt, "jpeg") == 0)
    ok = stbi_write_jpg_to_func(stbi_write_to_mem_cb, &ctx, image.w, image.h, 4,
                                rgba, 90);
  else if (strcmp(fmt, "bmp") == 0)
    ok = stbi_write_bmp_to_func(stbi_write_to_mem_cb, &ctx, image.w, image.h, 4,
                                rgba);
  else if (strcmp(fmt, "tga") == 0)
    ok = stbi_write_tga_to_func(stbi_write_to_mem_cb, &ctx, image.w, image.h, 4,
                                rgba);
  else
    ok = stbi_write_png_to_func(stbi_write_to_mem_cb, &ctx, image.w, image.h, 4,
                                rgba, image.w * 4);
  free(rgba);
  if (!ok || !ctx.buf) {
    free(ctx.buf);
    return NULL;
  }
  if (out_len)
    *out_len = ctx.len;
  return ctx.buf;
}

void sk_image_cache_drop(const char *path) { (void)path; }

void sk_image_cache_clear(void) {}

bool ski_image_draw(const SkImageSpec *spec) {
  if (!spec)
    return false;
  if (search_index_current())
    return true;
  int w =
      spec->w > 0
          ? spec->w
          : (spec->image.w > 0
                 ? (int)(spec->image.w * (spec->scale > 0 ? spec->scale : 1.0f))
                 : 0);
  int h =
      spec->h > 0
          ? spec->h
          : (spec->image.h > 0
                 ? (int)(spec->image.h * (spec->scale > 0 ? spec->scale : 1.0f))
                 : 0);
  if (spec->image.pixels && spec->image.w > 0 && spec->image.h > 0)
    return Platform_DrawImageBuffer(
        &(PlatformDrawImageBuffer){.image = &spec->image,
                                   .x = spec->x,
                                   .y = spec->y,
                                   .w = w,
                                   .h = h,
                                   .rotation = spec->rotation,
                                   .tint = spec->tint,
                                   .flip_x = spec->flip_x,
                                   .flip_y = spec->flip_y});
  if (!spec->path || !spec->path[0])
    return false;
  char asset[MAX_PATH];
  const char *path = feature_path_resolve_asset_or_path(
      __builtin_return_address(0), spec->path, asset, sizeof(asset));
  return Platform_DrawImageAt(&(PlatformDrawImageAt){
      .path = path, .x = spec->x, .y = spec->y, .w = w, .h = h});
}

SkSize ski_image_size(const char *path, int *w, int *h) {
  SkSize size = {0};
  if (w)
    *w = 0;
  if (h)
    *h = 0;
  if (!path || !path[0])
    return size;
  int pw = 0, ph = 0;
  size_t path_len = strlen(path);
  bool is_svg = path_len >= 4;
  if (is_svg) {
    const unsigned char *tail = (const unsigned char *)path + path_len - 4;
    is_svg = (tail[0] | 32) == '.' && (tail[1] | 32) == 's' &&
             (tail[2] | 32) == 'v' && (tail[3] | 32) == 'g';
  }
  if ((!is_svg || !svg_file_size(path, &pw, &ph)) &&
      !Platform_GetImageSize(path, &pw, &ph))
    return size;
  size.w = pw;
  size.h = ph;
  if (w)
    *w = pw;
  if (h)
    *h = ph;
  return size;
}

bool ski_rect_draw(const DrawRect *spec) {
  if (!spec)
    return false;
  if (search_index_current())
    return true;
  bool transparent = spec->transparent;
  bool ok = draw_rect_raw(&(DrawRectRaw){.spec = spec,
                                         .color = draw_color(spec->color),
                                         .thickness = spec->thickness,
                                         .filled = spec->filled,
                                         .transparent = transparent});
  if (!spec->border)
    return ok;
  draw_rect_raw(&(DrawRectRaw){
      .spec = spec,
      .color = rgb_to_hex(COLOR_BORDER),
      .thickness = spec->thickness > 0.0f ? spec->thickness : 1.0f,
      .filled = false,
      .transparent = transparent});
  return ok;
}

bool ski_triangle_draw(const DrawTriangle *spec) {
  if (!spec)
    return false;
  if (search_index_current())
    return true;
  bool transparent = spec->transparent;
  bool ok = Platform_DrawTriangleRaw(
      (DrawTriangleRawSpec){.x1 = spec->x1,
                            .y1 = spec->y1,
                            .x2 = spec->x2,
                            .y2 = spec->y2,
                            .x3 = spec->x3,
                            .y3 = spec->y3,
                            .color = draw_color(spec->color),
                            .opaque = !transparent,
                            .thickness = spec->thickness,
                            .filled = spec->filled,
                            .angle = spec->angle});
  if (!spec->border)
    return ok;
  Platform_DrawTriangleRaw((DrawTriangleRawSpec){
      .x1 = spec->x1,
      .y1 = spec->y1,
      .x2 = spec->x2,
      .y2 = spec->y2,
      .x3 = spec->x3,
      .y3 = spec->y3,
      .color = rgb_to_hex(COLOR_BORDER),
      .opaque = !transparent,
      .thickness = spec->thickness > 0.0f ? spec->thickness : 1.0f,
      .filled = false,
      .angle = spec->angle});
  return ok;
}

int sk_random_between(int min, int max) {
  if (max < min) {
    int t = min;
    min = max;
    max = t;
  }
  unsigned long span = (unsigned long)((long)max - (long)min) + 1UL;
  if (span == 0UL)
    return min;
  unsigned long limit = (unsigned long)RAND_MAX + 1UL;
  unsigned long r = (unsigned long)rand();
  if (span > limit) {
    r = (r << 31) | (unsigned long)rand();
  }
  return min + (int)(r % span);
}

SkRect ski_text_bounds(const SkTextBoundsSpec *spec) {
  SkRect r = {
      .x = 0, .y = 0, .w = 0, .h = 0, .color = 0, .border = EnableBorders};
  if (!spec || !spec->text || !spec->text[0])
    return r;
  int fs = spec->font_size > 0 ? spec->font_size : FontSize;
  const char *a = spec->align ? spec->align : "CENTER";
  int w = Platform_MeasureTextWidth((MeasureTextWidth){
      .text = spec->text, .len = (int)strlen(spec->text), .font_size = fs});
  int h = Platform_GetTextLineHeight(fs);
  int base = spec->pad > 0 ? spec->pad : spec->x;
  if (string_contains_ci(a, "LEFT"))
    r.x = base;
  else if (string_contains_ci(a, "RIGHT"))
    r.x = base - w;
  else
    r.x = base - w / 2;
  r.y = spec->y;
  r.w = w;
  r.h = h;
  return r;
}

int sk_text_width(const char *text, int font_size) {
  if (!text)
    return 0;
  return Platform_MeasureTextWidth((MeasureTextWidth){
      .text = text, .len = (int)strlen(text), .font_size = font_size});
}

int sk_text_height(int font_size) {
  return Platform_GetTextLineHeight(font_size);
}

SkSize sk_text_size(const char *text, int font_size) {
  SkSize s = {0, 0};
  if (!text)
    return s;
  s.w = sk_text_width(text, font_size);
  s.h = sk_text_height(font_size);
  return s;
}

SkTextMetrics sk_text_metrics(int font_size) {
  FontMetrics m = Platform_GetFontMetrics(font_size);
  SkTextMetrics out = {.ascent = m.ascent,
                       .descent = m.descent,
                       .leading = m.leading,
                       .line_height = m.line_height};
  return out;
}

ColorRef sk_color_lerp(ColorRef a, ColorRef b, float t) {
  return color_lerp_bgr(a, b, t);
}

ColorRef sk_color_from_hsv(float h, float s, float v) {
  while (h < 0)
    h += 360.0f;
  while (h >= 360.0f)
    h -= 360.0f;
  if (s < 0)
    s = 0;
  if (s > 1)
    s = 1;
  if (v < 0)
    v = 0;
  if (v > 1)
    v = 1;
  float c = v * s;
  float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
  float m = v - c;
  float r = 0, g = 0, b = 0;
  if (h < 60) {
    r = c;
    g = x;
  } else if (h < 120) {
    r = x;
    g = c;
  } else if (h < 180) {
    g = c;
    b = x;
  } else if (h < 240) {
    g = x;
    b = c;
  } else if (h < 300) {
    r = x;
    b = c;
  } else {
    r = c;
    b = x;
  }
  return (ColorRef)RGB(clamp_u8((r + m) * 255.0f), clamp_u8((g + m) * 255.0f),
                       clamp_u8((b + m) * 255.0f));
}

void sk_color_to_hsv(ColorRef color, float *out_h, float *out_s, float *out_v) {
  float r = (float)(color & 0xFF) / 255.0f;
  float g = (float)((color >> 8) & 0xFF) / 255.0f;
  float b = (float)((color >> 16) & 0xFF) / 255.0f;
  float max = r;
  if (g > max)
    max = g;
  if (b > max)
    max = b;
  float min = r;
  if (g < min)
    min = g;
  if (b < min)
    min = b;
  float d = max - min;
  float h = 0.0f;
  if (d != 0.0f) {
    if (max == r)
      h = 60.0f * fmodf((g - b) / d, 6.0f);
    else if (max == g)
      h = 60.0f * (((b - r) / d) + 2.0f);
    else
      h = 60.0f * (((r - g) / d) + 4.0f);
  }
  if (h < 0)
    h += 360.0f;
  if (out_h)
    *out_h = h;
  if (out_s)
    *out_s = max == 0 ? 0 : d / max;
  if (out_v)
    *out_v = max;
}

ColorRef sk_color_brightness(ColorRef color, float factor) {
  unsigned char r = (unsigned char)(color & 0xFF),
                g = (unsigned char)((color >> 8) & 0xFF),
                b = (unsigned char)((color >> 16) & 0xFF);
  return (ColorRef)RGB(clamp_u8(r * factor), clamp_u8(g * factor),
                       clamp_u8(b * factor));
}

ColorRef sk_color_contrast(ColorRef color, float contrast) {
  unsigned char r = (unsigned char)(color & 0xFF),
                g = (unsigned char)((color >> 8) & 0xFF),
                b = (unsigned char)((color >> 16) & 0xFF);
  return (ColorRef)RGB(clamp_u8((r - 128.0f) * contrast + 128.0f),
                       clamp_u8((g - 128.0f) * contrast + 128.0f),
                       clamp_u8((b - 128.0f) * contrast + 128.0f));
}

ColorRef sk_color_tint(ColorRef color, ColorRef tint) {
  unsigned char r = (unsigned char)(color & 0xFF),
                g = (unsigned char)((color >> 8) & 0xFF),
                b = (unsigned char)((color >> 16) & 0xFF);
  unsigned char tr = (unsigned char)(tint & 0xFF),
                tg = (unsigned char)((tint >> 8) & 0xFF),
                tb = (unsigned char)((tint >> 16) & 0xFF);
  return (ColorRef)RGB((unsigned char)((r * tr) / 255),
                       (unsigned char)((g * tg) / 255),
                       (unsigned char)((b * tb) / 255));
}

ColorRef sk_color_blend(ColorRef dst, ColorRef src, float alpha) {
  if (alpha < 0)
    alpha = 0;
  if (alpha > 1)
    alpha = 1;
  unsigned char dr = (unsigned char)(dst & 0xFF),
                dg = (unsigned char)((dst >> 8) & 0xFF),
                db = (unsigned char)((dst >> 16) & 0xFF);
  unsigned char sr = (unsigned char)(src & 0xFF),
                sg = (unsigned char)((src >> 8) & 0xFF),
                sb = (unsigned char)((src >> 16) & 0xFF);
  return (ColorRef)RGB(lerp_u8(dr, sr, alpha), lerp_u8(dg, sg, alpha),
                       lerp_u8(db, sb, alpha));
}

bool sk_color_equal(ColorRef a, ColorRef b) { return a == b; }

unsigned long sk_color_to_hex(ColorRef color) {
  unsigned long r = (unsigned long)(color & 0xFF);
  unsigned long g = (unsigned long)((color >> 8) & 0xFF);
  unsigned long b = (unsigned long)((color >> 16) & 0xFF);
  return (r << 16) | (g << 8) | b;
}

bool sk_rect_contains(SkRect rect, SkPos point) {
  return point.x >= rect.x && point.y >= rect.y && point.x < rect.x + rect.w &&
         point.y < rect.y + rect.h;
}

bool sk_rect_overlaps(SkRect a, SkRect b) {
  return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h &&
         a.y + a.h > b.y;
}

SkRect sk_rect_intersection(SkRect a, SkRect b) {
  int x = a.x > b.x ? a.x : b.x;
  int y = a.y > b.y ? a.y : b.y;
  int r = (a.x + a.w < b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
  int bot = (a.y + a.h < b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
  SkRect out = {0};
  if (r > x && bot > y) {
    out.x = x;
    out.y = y;
    out.w = r - x;
    out.h = bot - y;
  }
  return out;
}

bool sk_circle_contains(SkPos center, int radius, SkPos point) {
  int dx = point.x - center.x;
  int dy = point.y - center.y;
  return (dx * dx + dy * dy) <= radius * radius;
}

bool sk_triangle_contains(SkPos a, SkPos b, SkPos c, SkPos point) {
  float d1 = sign_area_pos(&(SignAreaPos){.ax = point.x,
                                          .ay = point.y,
                                          .bx = a.x,
                                          .by = a.y,
                                          .cx = b.x,
                                          .cy = b.y});
  float d2 = sign_area_pos(&(SignAreaPos){.ax = point.x,
                                          .ay = point.y,
                                          .bx = b.x,
                                          .by = b.y,
                                          .cx = c.x,
                                          .cy = c.y});
  float d3 = sign_area_pos(&(SignAreaPos){.ax = point.x,
                                          .ay = point.y,
                                          .bx = c.x,
                                          .by = c.y,
                                          .cx = a.x,
                                          .cy = a.y});
  bool has_neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
  bool has_pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
  return !(has_neg && has_pos);
}

bool sk_polygon_contains(const SkPos *points, int count, SkPos point) {
  bool inside = false;
  if (!points || count < 3)
    return false;
  for (int i = 0, j = count - 1; i < count; j = i++) {
    float xi = (float)points[i].x, yi = (float)points[i].y;
    float xj = (float)points[j].x, yj = (float)points[j].y;
    bool intersect =
        ((yi > (float)point.y) != (yj > (float)point.y)) &&
        ((float)point.x < (xj - xi) * ((float)point.y - yi) /
                                  ((yj - yi) != 0 ? (yj - yi) : 1e-9f) +
                              xi);
    if (intersect)
      inside = !inside;
  }
  return inside;
}

SkPos sk_pos_add(SkPos a, SkPos b) { return SK_POS(a.x + b.x, a.y + b.y); }

SkPos sk_pos_sub(SkPos a, SkPos b) { return SK_POS(a.x - b.x, a.y - b.y); }

SkPos sk_pos_scale(SkPos v, float scale) {
  return SK_POS((int)((float)v.x * scale + 0.5f),
                (int)((float)v.y * scale + 0.5f));
}

float sk_pos_distance(SkPos a, SkPos b) {
  float dx = (float)(a.x - b.x), dy = (float)(a.y - b.y);
  return sqrtf(dx * dx + dy * dy);
}

SkPos sk_pos_lerp(SkPos a, SkPos b, float t) {
  if (t < 0)
    t = 0;
  if (t > 1)
    t = 1;
  return SK_POS((int)(a.x + (b.x - a.x) * t + 0.5f),
                (int)(a.y + (b.y - a.y) * t + 0.5f));
}

float sk_clamp(float value, float min, float max) {
  if (value < min)
    return min;
  if (value > max)
    return max;
  return value;
}

float sk_lerp(float a, float b, float t) { return a + (b - a) * t; }

float sk_remap(float value, float in_min, float in_max, float out_min,
               float out_max) {
  if (in_max == in_min)
    return out_min;
  float t = (value - in_min) / (in_max - in_min);
  return out_min + (out_max - out_min) * t;
}

void sk_draw_offset_set(SkPos pos) { set_draw_offset(pos.x, pos.y); }

SkPos sk_draw_offset_get(void) {
  int x = 0, y = 0;
  get_draw_offset(&x, &y);
  return SK_POS(x, y);
}

bool ski_scroll_area_begin(const SkScrollSpec *spec) {
  if (!spec)
    return false;
  char *owner =
      owner_resolve_for_func_alloc((void *)__builtin_return_address(0));
  ScrollArea inner = {
      .name = spec->name,
      .x = spec->x,
      .y = spec->y,
      .w = spec->w,
      .h = spec->h,
      .content_w = spec->content_w,
      .content_h = spec->content_h,
      .off_x = spec->off_x,
      .off_y = spec->off_y,
      .wheel_px = spec->wheel_px,
      .owner = owner,
  };
  bool ok = scroll_area_begin(&inner);
  owner_strfree(&owner);
  return ok;
}

bool ski_text_draw_scrolled(const SkScrollTextSpec *spec) {
  if (!spec || !spec->text || spec->w <= 0 || spec->h <= 0)
    return false;
  int pad = spec->pad > 0 ? spec->pad : 8;
  int text_w = spec->w - pad * 2;
  if (text_w <= 0)
    return false;

  int content_h = ski_text_draw_wrapped(&(SkTextWrappedSpec){
      .text = spec->text,
      .x = 0,
      .y = 0,
      .w = text_w,
      .color = spec->color,
      .font = spec->font,
      .font_size = spec->font_size,
      .line_height = spec->line_height,
      .align = spec->align,
      .no_hscroll = true,
      .measure_only = true,
  });

  DrawCanvas *canvas = draw_state_get();
  int old_x0 = canvas->clip_x0;
  int old_x1 = canvas->clip_x1;
  int old_y0 = canvas->clip_y0;
  int old_y1 = canvas->clip_y1;
  draw_state_set_clip_rect(spec->x, spec->x + spec->w, spec->y,
                           spec->y + spec->h);

  char *owner =
      owner_resolve_for_func_alloc((void *)__builtin_return_address(0));
  ScrollArea scroll_spec = {
      .name = spec->name,
      .x = spec->x,
      .y = spec->y,
      .w = spec->w,
      .h = spec->h,
      .content_h = content_h,
      .off_y = spec->off_y,
      .wheel_px = spec->wheel_px,
      .owner = owner,
  };
  bool ok = scroll_area_begin(&scroll_spec);
  if (ok) {
    ski_text_draw_wrapped(&(SkTextWrappedSpec){
        .text = spec->text,
        .x = spec->x + pad,
        .y = spec->y + pad,
        .w = text_w,
        .color = spec->color,
        .font = spec->font,
        .font_size = spec->font_size,
        .line_height = spec->line_height,
        .align = spec->align,
        .no_hscroll = true,
    });
    scroll_area_end();
  }
  owner_strfree(&owner);
  draw_state_set_clip_rect(old_x0, old_x1, old_y0, old_y1);
  return ok;
}

void sk_scroll_area_end(void) { scroll_area_end(); }

char *sk_http_get(const char *url) { return http_get(url); }

char *sk_http_get_limited(const char *url, size_t max_bytes, size_t *out_len) {
  return http_get_limited(url, max_bytes, out_len);
}

bool sk_http_download(const char *url, const char *save_path) {
  return http_download(url, save_path);
}

char *sk_http_post(const char *url, const char *content_type,
                   const char *body) {
  return http_post(url, content_type, body);
}

void sk_http_get_async(const char *url, SkHttpCallback cb, void *userdata) {
  http_get_async(url, cb, userdata);
  return;
}

bool ski_line_draw(const Line *spec) {
  if (!spec) {
    return false;
  }
  if (search_index_current())
    return true;
  return Platform_DrawLineRaw((DrawLineRaw){.x1 = spec->x1,
                                            .y1 = spec->y1,
                                            .x2 = spec->x2,
                                            .y2 = spec->y2,
                                            .color = draw_color(spec->color),
                                            .thickness = spec->thickness});
}

bool ski_circle_draw(const Circle *spec) {
  if (!spec) {
    return false;
  }
  if (search_index_current())
    return true;
  float thickness = spec->thickness;
  if (!spec->filled && thickness <= 0)
    thickness = 1;
  return Platform_DrawCircleRaw(
      (DrawCircleRaw){.cx = spec->x,
                      .cy = spec->y,
                      .radius = spec->radius,
                      .color = draw_color(spec->color),
                      .thickness = thickness,
                      .filled = spec->filled});
}

bool sk_pixel_draw(SkPos pos, ColorRef color) {
  if (search_index_current())
    return true;
  return Platform_DrawRectRaw((DrawRectRawSpec){.x = pos.x,
                                                .y = pos.y,
                                                .w = 1,
                                                .h = 1,
                                                .color = draw_color(color),
                                                .thickness = 1,
                                                .filled = true});
}

void sk_listbox_end(void) { listbox_common_end(); }

bool ski_listbox_begin(const SkList *spec) {
  if (!spec)
    return false;
  if (search_index_current()) {
    for (int i = 0; i < spec->count && spec->items; i++)
      search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                  .text = spec->items[i],
                                                  .kind = SK_SEARCH_TEXT,
                                                  .widget_name = NULL,
                                                  .value = NULL});
    return false;
  }
  return listbox_begin_common(spec);
}

bool sk_listbox_next(SkListItemCtx *out) {
  if (!out)
    return false;
  return listbox_next_common((ListItemCtx *)out);
}

bool ski_listbox_place(const SkList *spec) {
  if (!spec) {
    return false;
  }
  if (!ski_listbox_begin(spec)) {
    return false;
  }
  int line_h = Platform_GetTextLineHeight(0);
  int pad_top = (listbox_common_item_height() - line_h) / 2;
  if (pad_top < 0)
    pad_top = 0;
  SkListItemCtx ctx;
  while (sk_listbox_next(&ctx)) {
    sk_text_draw(.x = ctx.x + 10, .y = ctx.y + pad_top, .text = ctx.text,
                 .align = "LEFT", .pad = ctx.x + 10);
  }
  sk_listbox_end();
  return true;
}

bool sk_checkbox_checked(const char *name) {
  return checkbox_is_checked(name, PLACE_CHECKBOX);
}

bool sk_checkbox_hovered(const char *name) {
  return checkbox_is_hovered(name, PLACE_CHECKBOX);
}

bool sk_checkbox_clicked(const char *name) {
  return checkbox_is_clicked(name, PLACE_CHECKBOX);
}

bool sk_checkbox_set_clicked(const char *name, bool clicked) {
  return checkbox_set_clicked(name, PLACE_CHECKBOX, clicked);
}

bool sk_checkbox_set_hovered(const char *name, bool hovered) {
  return checkbox_set_hovered(name, PLACE_CHECKBOX, hovered);
}

SkCheckbox sk_checkbox_by_name(const char *name) {
  return checkbox_by_name(name, PLACE_CHECKBOX);
}

bool sk_button_checked(const char *name) {
  return checkbox_is_checked(name, PLACE_BUTTON);
}

bool sk_button_hovered(const char *name) {
  return checkbox_is_hovered(name, PLACE_BUTTON);
}

bool sk_button_clicked(const char *name) {
  return checkbox_take_clicked(name, PLACE_BUTTON);
}

bool sk_button_set_clicked(const char *name, bool clicked) {
  return checkbox_set_clicked(name, PLACE_BUTTON, clicked);
}

bool sk_button_set_hovered(const char *name, bool hovered) {
  return checkbox_set_hovered(name, PLACE_BUTTON, hovered);
}

SkCheckbox sk_button_by_name(const char *name) {
  return checkbox_by_name(name, PLACE_BUTTON);
}

bool ski_checkbox_place(const SkCheckbox *spec) {
  if (!spec)
    return false;
  if (search_index_current()) {
    SkSearchKind kind = spec->button ? SK_SEARCH_BUTTON : SK_SEARCH_CHECKBOX;
    const char *text = (spec->text && spec->text[0]) ? spec->text : spec->name;
    search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                .text = text,
                                                .kind = kind,
                                                .widget_name = spec->name,
                                                .value = NULL});
    return true;
  }
  char asset[MAX_PATH];
  const char *image = spec->image;
  if (image && resolve_icon_path(__builtin_return_address(0), image, asset,
                                 sizeof(asset)))
    image = asset;
  if (spec->name && settings_focus_ctx_has(spec->name) &&
      spec->on_click == settings_dispatch_widget_click) {
    SkCheckbox copy = *spec;
    copy.image = image;
    copy.on_click = settings_dispatch_focus_click;
    return checkbox_place(&copy);
  }
  if (image != spec->image) {
    SkCheckbox copy = *spec;
    copy.image = image;
    return checkbox_place(&copy);
  }
  return checkbox_place(spec);
}

bool ski_slider_place(const SkSlider *spec) {
  if (!spec)
    return false;
  if (search_index_current()) {
    char value[32];
    snprintf(value, sizeof(value), "%g", spec->value);
    search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                .text = spec->name,
                                                .kind = SK_SEARCH_SLIDER,
                                                .widget_name = spec->name,
                                                .value = value});
    return true;
  }
  if (spec->name && settings_focus_ctx_has(spec->name) &&
      spec->on_change == settings_dispatch_slider_change) {
    SkSlider copy = *spec;
    copy.on_change = settings_dispatch_focus_change;
    return slider_place(&copy);
  }
  return slider_place(spec);
}

SkFocusKind sk_focus_kind(void) { return (SkFocusKind)focus_kind(); }

bool sk_focus_is(const char *name) { return focus_is(name); }

bool sk_focus_has_entries(void) { return focus_has_entries(); }

const char *sk_focus_name(void) { return focus_name(); }

bool sk_focus_move_next(void) { return focus_move(1); }

bool sk_focus_move_prev(void) { return focus_move(-1); }

bool sk_focus_move_dir(SkFocusDir dir) {
  return focus_move_direction((FocusDirection)dir);
}

bool sk_focus_activate(void) { return focus_activate(); }

bool sk_focus_adjust(int dir) { return focus_adjust(dir); }

bool sk_focus_set(SkFocusKind kind) { return focus_set_kind((FocusKind)kind); }

void sk_focus_clear(void) { focus_clear(); }

bool sk_slider_hovered(const char *name) { return slider_is_hovered(name); }

bool sk_slider_clicked(const char *name) { return slider_is_clicked(name); }

bool sk_slider_dragging(const char *name) { return slider_is_dragging(name); }

float sk_slider_value(const char *name) { return slider_value(name); }

float sk_slider_fraction(const char *name) { return slider_fraction(name); }

int sk_slider_percent(const char *name) { return slider_percent(name); }

bool sk_slider_set_value(const char *name, float value) {
  return slider_set_value(name, value);
}

SkWindowList sk_window_list_titles(void) { return Platform_GetWindowTitles(); }

SkWindowList sk_window_list_ids(void) { return Platform_GetWindowIds(); }

SkColor sk_screen_pixel(SkPos pos) {
  return Platform_GetPixelColor(pos.x, pos.y);
}

bool sk_mouse_move_to(SkPos pos) { return Platform_MoveToPos(pos.x, pos.y); }

bool sk_mouse_click_at(SkPos pos) {
  return sk_mouse_move_to(pos) && sk_mouse_left_click();
}

bool sk_mouse_left_click(void) { return Platform_ClickButton(1); }

bool sk_mouse_right_click(void) { return Platform_ClickButton(2); }

bool sk_mouse_emit_button(int button, bool down) {
  return Platform_MouseButtonDown(button, down);
}

bool sk_mouse_emit_button_at(SkPos pos, int button, bool down) {
  bool moved = sk_mouse_move_to(pos);
  return moved && Platform_MouseButtonDown(button, down);
}

bool sk_mouse_click_button_at(SkPos pos, int button) {
  bool moved = sk_mouse_move_to(pos);
  bool down = moved && Platform_MouseButtonDown(button, true);
  if (!down) {
    return false;
  }
  sk_sleep(0.02);
  return Platform_MouseButtonDown(button, false);
}

bool sk_mouse_scroll(int notches) { return Platform_MouseScroll(notches); }

bool sk_mouse_move_to_rel(SkPos pos) {
  SkPos abs;
  if (!rel_to_abs(pos, &abs)) {
    return false;
  }
  return sk_mouse_move_to(abs);
}

bool sk_mouse_click_at_rel(SkPos pos) {
  SkPos abs;
  if (!rel_to_abs(pos, &abs)) {
    return false;
  }
  return sk_mouse_click_at(abs);
}

bool sk_mouse_emit_button_at_rel(SkPos pos, int button, bool down) {
  SkPos abs;
  if (!rel_to_abs(pos, &abs)) {
    return false;
  }
  return sk_mouse_emit_button_at(abs, button, down);
}

bool sk_mouse_click_button_at_rel(SkPos pos, int button) {
  SkPos abs;
  if (!rel_to_abs(pos, &abs)) {
    return false;
  }
  return sk_mouse_click_button_at(abs, button);
}

void sk_key_emit(int vk, bool down) { Platform_EmitKey(vk, down ? 1 : 0); }

bool sk_hotkey_replay(SkKey key) {
  int mods = key.mods ? key.mods : 0;
  return hotkey_process(key.vk, mods);
}

bool sk_hotkey_execute(SkKey key) {
  bool handled = hotkey_execute(key.vk, key.mods);
  PromptState *state = current_prompt_state();
  if (!state)
    return handled;

  PopupKeyEvent ev = {0};
  ev.vk = key.vk;
  ev.ctrl = (key.mods & HOTKEY_MOD_CTRL) != 0;
  ev.shift = (key.mods & HOTKEY_MOD_SHIFT) != 0;
  ev.alt = (key.mods & HOTKEY_MOD_ALT) != 0;
  if (prompt_handle_key(state, &ev))
    return true;

  if (!ev.ctrl && !ev.alt && !(key.mods & HOTKEY_MOD_SUPER) && key.vk >= 32 &&
      key.vk < 127) {
    ev.text[0] = (char)key.vk;
    ev.text_len = 1;
    prompt_insert_text(state, ev.text, ev.text_len);
    return true;
  }
  return handled;
}

bool sk_key_type_text(const char *s) { return type_text_common(s); }

void sk_sleep(double seconds) { Platform_SleepSeconds(seconds); }

bool sk_screen_pixel_matches(SkPos pos, SkColor color, int tolerance) {
  SkColor c = sk_screen_pixel(pos);
  return pixel_color_matches_tol(c, color, tolerance);
}

bool sk_screen_wait_pixel(SkPos pos, SkColor color, int tolerance,
                          double timeout) {
  if (timeout <= 0.0)
    timeout = 10.0;
  int tol = tolerance > 0 ? tolerance : 0;
  int steps = (int)(timeout / 0.01);
  for (int i = 0;; i++) {
    SkColor c = sk_screen_pixel(pos);
    if (pixel_color_matches_tol(c, color, tol))
      return true;
    if (i >= steps)
      return false;
    sk_sleep(0.01);
  }
}

SkLibrary sk_library_open(const char *path) {
  SkLibrary lib = (SkLibrary)Platform_LoadLibrary(path);
  if (!lib)
    return NULL;
  char canon[MAX_PATH];
  if (canonical_path(path, canon, sizeof(canon)))
    library_track_add(lib, canon);
  return lib;
}

void *sk_library_symbol(SkLibrary lib, const char *name) {
  return Platform_GetSymbol((LibHandle)lib, name);
}

void sk_library_close(SkLibrary lib) {
  if (!lib)
    return;
  char *caller =
      owner_resolve_for_func_alloc((void *)__builtin_return_address(0));
  char canon_caller[MAX_PATH];
  bool have_caller =
      caller && canonical_path(caller, canon_caller, sizeof(canon_caller));
  LibraryTrackRemoveResult tracked =
      library_track_remove_checked(lib, have_caller ? canon_caller : NULL);
  if (tracked == LIB_TRACK_SELF_CALLER) {
    log_error("sk_library_close: refusing to unload the caller's own library");
    owner_strfree(&caller);
    return;
  }
  Platform_UnloadLibrary((LibHandle)lib);
  owner_strfree(&caller);
}

const char *sk_library_error(void) { return Platform_GetLoadError(); }

SkThread sk_thread_create(SkThreadFunc fn, void *arg) {
  return thread_create_ex(fn, arg, NULL);
}

bool sk_thread_stop_requested(void) { return thread_stop_requested(); }

void sk_thread_join(SkThread thread) {
  if (!thread) {
    return;
  }
  Platform_ThreadJoin((void *)thread);
}

SkMutex sk_mutex_create(void) { return (SkMutex)Platform_MutexCreate(); }

void sk_mutex_destroy(SkMutex mutex) {
  if (!mutex) {
    return;
  }
  Platform_MutexDestroy((void *)mutex);
}

void sk_mutex_lock(SkMutex mutex) {
  if (!mutex) {
    return;
  }
  Platform_MutexLock((void *)mutex);
}

void sk_mutex_unlock(SkMutex mutex) {
  if (!mutex) {
    return;
  }
  Platform_MutexUnlock((void *)mutex);
}

void sk_hotkey_send(const char *hotkey_string) {
  if (!hotkey_string) {
    return;
  }
  remap_send_combo(hotkey_string);
}

char *sk_hotkey_to_string(SkKey key) {
  char tmp[256];
  if (!hotkey_string_format(key, tmp, (int)sizeof(tmp)))
    return NULL;
  return strdup(tmp);
}

SkKey sk_hotkey_from_string(const char *str) {
  SkKey key = {0};
  hotkey_string_parse(str, &key);
  return key;
}

static bool sk_key_input_active(void) {
  PromptState *cur = prompt_popup_get_render_state();
  if (!cur)
    return true;
  PromptState *top = prompt_popup_get_top_prompt_state();
  return !top || cur == top;
}

bool sk_key_down(int vk) {
  return sk_key_input_active() && input_is_key_down(vk);
}

bool sk_key_pressed(int vk) {
  return sk_key_input_active() && input_was_key_pressed(vk);
}

bool sk_key_released(int vk) {
  return sk_key_input_active() && input_was_key_released(vk);
}

bool sk_key_up(int vk) {
  if (!sk_key_input_active())
    return false;
  return !input_is_key_down(vk);
}

bool sk_key_ctrl_down(void) {
  return sk_key_input_active() && key_is_ctrl_pressed();
}

bool sk_key_shift_down(void) {
  return sk_key_input_active() && key_is_shift_pressed();
}

bool sk_key_alt_down(void) { return sk_key_input_active() && key_is_alt_pressed(); }

bool sk_key_super_down(void) {
  return sk_key_input_active() && key_is_super_pressed();
}

static void (*g_key_event_cb)(SkKeyEvent ev) = NULL;

static void key_event_bridge(KeyEvent ev) {
  if (!g_key_event_cb)
    return;
  SkKeyEvent out = {0};
  out.vk = ev.vk;
  out.scancode = ev.scancode;
  out.mods = ev.mods;
  out.down = ev.down;
  out.repeat = ev.repeat;
  out.t_us = ev.t_us;
  g_key_event_cb(out);
}

void sk_key_on_event(void (*cb)(SkKeyEvent ev)) {
  g_key_event_cb = cb;
  input_set_key_callback(cb ? key_event_bridge : NULL, (void *)(uintptr_t)cb);
}

int sk_key_last_pressed(void) {
  return sk_key_input_active() ? input_get_pressed_key() : 0;
}

char sk_key_last_char(void) {
  return sk_key_input_active() ? input_get_pressed_char() : 0;
}

char *sk_key_name(int vk) {
  char tmp[64];
  if (!input_vk_to_name(vk, tmp, sizeof(tmp)))
    return NULL;
  return strdup(tmp);
}

bool sk_key_poll(SkKeyEvent *out) {
  if (!out || !sk_key_input_active())
    return false;
  KeyEvent ev;
  if (!global_key_pop(&ev))
    return false;
  out->vk = ev.vk;
  out->scancode = ev.scancode;
  out->mods = ev.mods;
  out->down = ev.down;
  out->repeat = ev.repeat;
  out->t_us = ev.t_us;
  return true;
}

bool sk_mouse_poll(SkMouseEvent *out) {
  if (!out)
    return false;
  MouseEvent ev;
  if (!global_mouse_pop(&ev))
    return false;
  out->button = ev.button;
  out->x = ev.x;
  out->y = ev.y;
  out->mods = ev.mods;
  out->down = ev.down;
  out->repeat = ev.repeat;
  out->t_us = ev.t_us;
  return true;
}

bool sk_mouse_wheel_poll(SkScrollEvent *out) {
  if (!out)
    return false;
  ScrollEvent ev;
  if (!global_scroll_pop(&ev))
    return false;
  out->x = ev.x;
  out->y = ev.y;
  out->dx = ev.dx;
  out->dy = ev.dy;
  out->mods = ev.mods;
  out->t_us = ev.t_us;
  return true;
}

int sk_mouse_wheel_queue_len(void) { return global_scroll_pending(); }

void sk_mouse_wheel_queue_clear(void) { global_scroll_clear(); }

int sk_mouse_queue_len(void) { return global_mouse_pending(); }

unsigned long sk_mouse_queue_dropped(void) { return global_mouse_dropped(); }

void sk_mouse_queue_clear(void) { global_mouse_clear(); }

SkPos sk_mouse_pos(void) {
  int x, y;
  Platform_GetMousePos(&x, &y);
  return SK_POS(x, y);
}

SkPos sk_mouse_pos_rel(void) {
  int x, y;
  if (!Platform_GetMousePos(&x, &y))
    return SK_POS(0, 0);
  MonitorEntry monitors[16];
  int count = monitor_fill(monitors, 16);
  for (int i = 0; i < count; i++) {
    const MonitorEntry *m = &monitors[i];
    if (x >= m->x && x < m->x + m->w && y >= m->y && y < m->y + m->h)
      return SK_POS(x - m->x, y - m->y);
  }
  return SK_POS(x, y);
}

bool sk_mouse_down(int button) { return input_mouse_state_down(button); }

bool sk_mouse_pressed(int button) { return input_mouse_state_pressed(button); }

bool sk_mouse_released(int button) {
  return input_mouse_state_released(button);
}

bool sk_mouse_up(int button) { return !input_mouse_state_down(button); }

bool sk_mouse_held(int button) { return input_mouse_state_down(button); }

int sk_key_queue_len(void) { return global_key_pending(); }

unsigned long sk_key_queue_dropped(void) { return global_key_dropped(); }

void sk_key_queue_clear(void) { global_key_clear(); }

void sk_timer_after(double seconds, void (*callback)(void)) {
  if (!callback || seconds < 0)
    return;
  SkRunAfterPayload *payload =
      (SkRunAfterPayload *)malloc(sizeof(SkRunAfterPayload));
  if (!payload)
    return;
  payload->seconds = seconds;
  payload->callback = callback;
  payload->owner = owner_resolve_for_func_alloc((void *)callback);
  if (!thread_registry_add(payload, payload->owner ? payload->owner : "")) {
    owner_strfree(&payload->owner);
    free(payload);
    return;
  }
  if (!sk_timer_after_arm_platform(payload)) {
    thread_registry_finish(payload);
    owner_strfree(&payload->owner);
    free(payload);
  }
}

SkTimer sk_timer_start(void) { return Platform_StartTimer(); }

double sk_timer_elapsed(SkTimer t) { return Platform_EndTimer(t); }

double sk_time(void) { return (double)Platform_GetWallClockMs() / 1000.0; }

char *sk_active_title(void) {
  return owner_strdup(Platform_GetActiveWindowTitle());
}

char *sk_active_id(void) { return owner_strdup(Platform_GetActiveWindowId()); }

bool sk_window_exists(const char *title) {
  SkWindowList l = Platform_GetWindowTitles();
  bool found = false;
  for (int i = 0; i < l.count; i++) {
    if (string_contains_ci(l.windows[i], title)) {
      found = true;
      break;
    }
  }
  sk_window_list_free(&l);
  return found;
}

char *sk_path_working_dir(void) { return Platform_GetWorkingDir(); }

char *sk_path_data(const char *name) {
  if (!name || !name[0])
    return NULL;
  char full[MAX_PATH];
  if (!resolve_caller_path_silent(__builtin_return_address(0), name, full,
                                  sizeof(full)))
    return NULL;
  return strdup(full);
}

char *sk_path_feature(const char *name) {
  char buf[340];
  int len = snprintf(buf, sizeof(buf), "%s/%s", FeaturePath, name);

  if (len < 0 || len >= (int)sizeof(buf)) {
    return NULL;
  }

  return strdup(buf);
}

const char *sk_path_user(void) { return Platform_GetRealHome(); }

bool sk_dir_create(const char *path) {
  if (!path)
    return false;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  return Platform_MkdirIfNotExists(p);
}

bool sk_dir_exists(const char *path) {
  if (!path)
    return false;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  return Platform_DirExists(p);
}

bool sk_dir_remove(const char *path) {
  if (!path)
    return false;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  if (!Platform_DirExists(p))
    return false;
  return dir_remove_recursive(p);
}

int sk_dir_count(const char *path) {
  if (!path)
    return 0;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  DirIter *it = Platform_DirOpen(p);
  if (!it)
    return 0;
  char name[512];
  bool is_dir = false;
  int count = 0;
  while (Platform_DirNext(it, name, sizeof(name), &is_dir)) {
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
      continue;
    count++;
  }
  Platform_DirClose(it);
  return count;
}

bool sk_path_is_file(const char *path) {
  if (!path)
    return false;
  char p[MAX_PATH];
  if (!expand_path(path, p, sizeof(p)))
    safe_copy(p, sizeof(p), path);
  long long size = 0;
  if (!Platform_FileInfo(p, NULL, &size))
    return false;
  return !Platform_DirExists(p);
}

bool sk_path_is_dir(const char *path) { return sk_dir_exists(path); }

bool sk_path_is_absolute(const char *path) {
  if (!path || !path[0])
    return false;
#if defined(_WIN32)
  return (path[0] == '\\' || path[0] == '/' ||
          (isalpha((unsigned char)path[0]) && path[1] == ':'));
#else
  return path[0] == '/';
#endif
}

bool sk_path_name_valid(const char *name) {
  if (!name || !name[0])
    return false;
  if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
    return false;
  for (const char *p = name; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c < 32 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
        c == '"' || c == '<' || c == '>' || c == '|')
      return false;
  }
  return true;
}

char *sk_path_basename(const char *path) {
  if (!path)
    return NULL;
  const char *base = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\')
      base = p + 1;
  return strdup(base);
}

char *sk_path_stem(const char *path) {
  char *base = sk_path_basename(path);
  if (!base)
    return NULL;
  char *dot = strrchr(base, '.');
  if (dot && dot != base)
    *dot = '\0';
  return base;
}

char *sk_path_extension(const char *path) {
  if (!path)
    return NULL;
  const char *base = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\')
      base = p + 1;
  const char *dot = strrchr(base, '.');
  if (!dot || dot == base)
    return strdup("");
  return strdup(dot + 1);
}

char *sk_path_dirname(const char *path) {
  if (!path)
    return NULL;
  size_t len = strlen(path);
  while (len > 0 && (path[len - 1] == '/' || path[len - 1] == '\\'))
    len--;
  if (len == 0)
    return strdup(path[0] ? "/" : ".");
  size_t i = len;
  while (i > 0 && path[i - 1] != '/' && path[i - 1] != '\\')
    i--;
  if (i == 0)
    return strdup(".");
  while (i > 1 && (path[i - 1] == '/' || path[i - 1] == '\\'))
    i--;
  return xstrdup_n(path, i);
}

char *sk_path_parent(const char *path) { return sk_path_dirname(path); }

char *sk_path_join(const char *a, const char *b) {
  if (!a || !a[0])
    return b ? strdup(b) : NULL;
  if (!b || !b[0])
    return strdup(a);
  if (sk_path_is_absolute(b))
    return strdup(b);
  size_t al = strlen(a);
  bool sep = (a[al - 1] == '/' || a[al - 1] == '\\');
  size_t bl = strlen(b);
  char *out = (char *)malloc(al + (sep ? 0 : 1) + bl + 1);
  if (!out)
    return NULL;
  memcpy(out, a, al);
  size_t off = al;
  if (!sep)
    out[off++] = '/';
  memcpy(out + off, b, bl);
  out[off + bl] = '\0';
  return out;
}

char *sk_path_exe_dir(void) {
  char buf[4096];
  if (!Platform_GetExecutableDir(buf, sizeof(buf)))
    return NULL;
  return strdup(buf);
}

void sk_hashmap_init(SkHashMap **map) {
  if (!map) {
    return;
  }
  sh_new_strdup(*map);
}

void sk_hashmap_free(SkHashMap **map) {
  if (!map) {
    return;
  }
  shfree(*map);
}

void sk_hashmap_put(SkHashMap **map, const char *key, long value) {
  if (!map || !key) {
    return;
  }
  shput(*map, (char *)key, value);
}

void sk_hashmap_add(SkHashMap **map, const char *key, long delta) {
  if (!map || !key) {
    return;
  }
  ptrdiff_t idx = shgeti(*map, (char *)key);
  if (idx >= 0)
    (*map)[idx].value += delta;
  else
    shput(*map, (char *)key, delta);
}

long sk_hashmap_get(SkHashMap *map, const char *key, long def) {
  if (!map || !key)
    return def;
  ptrdiff_t idx = shgeti(map, (char *)key);
  if (idx < 0)
    return def;
  return map[idx].value;
}

bool sk_hashmap_has(SkHashMap *map, const char *key) {
  if (!map || !key)
    return false;
  return shgeti(map, (char *)key) >= 0;
}

bool sk_hashmap_del(SkHashMap **map, const char *key) {
  if (!map || !*map || !key)
    return false;
  return shdel(*map, (char *)key) != 0;
}

size_t sk_hashmap_len(SkHashMap *map) {
  if (!map)
    return 0;
  return shlenu(map);
}

const SkHashMap *sk_hashmap_at(SkHashMap *map, size_t index) {

  if (!map || index >= shlenu(map))
    return NULL;
  return &map[index];
}

typedef struct {
  char name[64];
  SkLibrary handle;
} LibraryEntry;

static LibraryEntry *library_registry;
#define registry_count arrlenu(library_registry)

void sk_library_register(const char *name, SkLibrary handle) {
  if (!name || !handle)
    return;
  for (size_t i = 0; i < registry_count; ++i) {
    if (strcmp(library_registry[i].name, name) == 0) {
      library_registry[i].handle = handle;
      return;
    }
  }
  LibraryEntry *e = arraddnptr(library_registry, 1);
  safe_copy(e->name, sizeof(e->name), name);
  e->handle = handle;
}

SkLibrary sk_library_get(const char *name) {
  if (!name)
    return NULL;
  for (size_t i = 0; i < registry_count; ++i) {
    if (strcmp(library_registry[i].name, name) == 0)
      return library_registry[i].handle;
  }
  return NULL;
}

SkWidget *sk_widget_create(const SkWidgetSpec *spec) {
  if (!spec)
    return NULL;
  SkWidgetSpec copy = *spec;
  if (copy.monitor_name && copy.monitor_name[0]) {
    if (strcmp(copy.monitor_name, "auto") == 0) {
      int mx = 0, my = 0, mw = 0, mh = 0;
      Platform_GetMonitorGeometry(&mx, &my, &mw, &mh);
      int n = sk_monitor_count();
      int found = -1;
      for (int i = 0; i < n; i++) {
        SkMonitorInfo info;
        if (!sk_monitor_at(i, &info))
          continue;
        if (mx == info.x && my == info.y && mw == info.w && mh == info.h) {
          found = i;
          break;
        }
      }
      if (found >= 0)
        copy.monitor = found;
    } else {
      int n = sk_monitor_count();
      int found = -1;
      for (int i = 0; i < n; i++) {
        SkMonitorInfo info;
        if (!sk_monitor_at(i, &info))
          continue;
        if (strcmp(info.name, copy.monitor_name) == 0) {
          found = i;
          break;
        }
      }
      if (found >= 0)
        copy.monitor = found;
      else
        log_warn("sk_widget: monitor '%s' not found, using primary",
                 copy.monitor_name);
    }
  }
  return widget_create(&copy, __builtin_return_address(0));
}

SkWidgetList sk_widget_list(void) {
  WidgetList w = widget_list_snapshot();
  SkWidgetList out;
  out.widgets = (SkWidget **)w.items;
  out.count = w.count;
  return out;
}

bool sk_widget_valid(SkWidget *widget) { return widget_valid(widget); }

bool sk_widget_poll_key(SkWidget *widget, SkWidgetKey *out) {
  return widget_poll_key(widget, out);
}

SkPos sk_widget_pos(const char *name) { return widget_get_pos(name); }

void sk_widget_show(SkWidget *widget) { widget_show(widget); }

void sk_widget_hide(SkWidget *widget) { widget_hide(widget); }

void sk_widget_destroy(SkWidget *widget) { widget_destroy(widget); }

SkAudio *sk_audio_load(const char *path) { return (SkAudio *)audio_load(path); }

void sk_audio_unload(SkAudio *audio) { audio_unload((Audio *)audio); }

bool sk_audio_play(SkAudio *audio) { return audio_play((Audio *)audio); }

bool sk_audio_stop(SkAudio *audio) { return audio_stop((Audio *)audio); }

bool sk_audio_pause(SkAudio *audio) { return audio_pause((Audio *)audio); }

bool sk_audio_resume(SkAudio *audio) { return audio_resume((Audio *)audio); }

bool sk_audio_toggle(SkAudio *audio) { return audio_toggle((Audio *)audio); }

bool sk_audio_is_playing(SkAudio *audio) {
  return audio_is_playing((Audio *)audio);
}

bool sk_audio_at_end(SkAudio *audio) { return audio_at_end((Audio *)audio); }

bool sk_audio_seek(SkAudio *audio, double seconds) {
  return audio_seek((Audio *)audio, seconds);
}

double sk_audio_cursor(SkAudio *audio) { return audio_cursor((Audio *)audio); }

double sk_audio_length(SkAudio *audio) { return audio_length((Audio *)audio); }

bool sk_audio_set_volume(SkAudio *audio, float volume) {
  return audio_set_volume((Audio *)audio, volume);
}

float sk_audio_get_volume(SkAudio *audio) {
  return audio_get_volume((Audio *)audio);
}

bool sk_audio_set_pitch(SkAudio *audio, float pitch) {
  return audio_set_pitch((Audio *)audio, pitch);
}

float sk_audio_get_pitch(SkAudio *audio) {
  return audio_get_pitch((Audio *)audio);
}

bool sk_audio_set_pan(SkAudio *audio, float pan) {
  return audio_set_pan((Audio *)audio, pan);
}

float sk_audio_get_pan(SkAudio *audio) { return audio_get_pan((Audio *)audio); }

bool sk_audio_set_looping(SkAudio *audio, bool looping) {
  return audio_set_looping((Audio *)audio, looping);
}

bool sk_audio_is_looping(SkAudio *audio) {
  return audio_is_looping((Audio *)audio);
}

bool sk_audio_play_file(const char *path) { return audio_play_file(path); }

bool sk_audio_set_master_volume(float volume) {
  return audio_set_master_volume(volume);
}

float sk_audio_get_master_volume(void) { return audio_get_master_volume(); }

void sk_audio_shutdown(void) { audio_shutdown(); }

char *sk_string_format_bytes(unsigned long long bytes) {
  const char *units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
  const int count = sizeof(units) / sizeof(units[0]);

  double value = (double)bytes;
  int i = 0;

  while (value >= 1024.0 && i < count - 1) {
    value /= 1024.0;
    i++;
  }

  char buf[64];
  if (i == 0) {
    snprintf(buf, sizeof(buf), "%llu %s", bytes, units[i]);
  } else {
    snprintf(buf, sizeof(buf), "%.1f %s", value, units[i]);
  }
  return strdup(buf);
}

char *sk_string_format(const char *fmt, ...) {
  static _Thread_local char bufs[8][1024];
  static _Thread_local int idx;
  char *buf = bufs[idx++ & 7];
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf, sizeof(bufs[0]), fmt ? fmt : "", args);
  va_end(args);
  return buf;
}

SkNetStatus sk_net_status(void) { return sk_net_status_platform(); }

unsigned long long sk_net_rx_bytes(void) { return sk_net_rx_bytes_platform(); }

int sk_monitor_count(void) { return monitor_count(); }

int sk_monitor_current(void) {
  if (search_index_current())
    return 0;
  int mx = 0, my = 0, mw = 0, mh = 0;
  Platform_GetMonitorGeometry(&mx, &my, &mw, &mh);
  int n = monitor_count();
  for (int i = 0; i < n; i++) {
    SkMonitorInfo info;
    if (sk_monitor_at(i, &info) && info.x == mx && info.y == my &&
        info.w == mw && info.h == mh)
      return i;
  }
  return 0;
}

const char *sk_monitor_name(int index) {
  static _Thread_local char name[128];
  name[0] = '\0';
  if (search_index_current())
    return name;
  SkMonitorInfo info;
  if (!sk_monitor_at(index, &info))
    return name;
  snprintf(name, sizeof(name), "%s", info.name);
  return name;
}

float sk_screen_dpi_scale(void) { return 1.0f; }

bool sk_monitor_at(int index, SkMonitorInfo *out) {
  if (!out)
    return false;
  MonitorInfo info;
  if (!monitor_info(index, &info))
    return false;
  memset(out, 0, sizeof(*out));
  out->index = info.index;
  out->x = info.x;
  out->y = info.y;
  out->w = info.w;
  out->h = info.h;
  out->is_primary = info.is_primary;
  safe_copy(out->name, sizeof(out->name), info.name);
  return true;
}

unsigned long long sk_net_rx_bytes_over(double seconds) {
  if (seconds <= 0)
    return 0;

  unsigned long long before = sk_net_rx_bytes_platform();
  if (before == 0)
    return 0;

  sk_sleep(seconds);

  unsigned long long after = sk_net_rx_bytes_platform();
  if (after < before)
    return 0;
  return after - before;
}

SkRect sk_monitor_geometry(void) {
  int x, y, w, h;
  window_manager_get_main_monitor_geometry(&x, &y, &w, &h);
  return (DrawRect){.x = x, .y = y, .w = w, .h = h, .color = 0};
}

int sk_screen_width(void) {
  int x, y, w, h;
  window_manager_get_main_monitor_geometry(&x, &y, &w, &h);
  return w;
}

int sk_screen_height(void) {
  int x, y, w, h;
  window_manager_get_main_monitor_geometry(&x, &y, &w, &h);
  return h;
}

bool sk_string_parse_int(const char *text, int *out) {
  return setting_parse_int(text, out);
}

bool sk_string_parse_float(const char *text, float *out) {
  return setting_parse_float(text, out);
}

bool ski_cc_entry_add(const SkCcEntrySpec *spec) {
  return cc_add_from_spec(spec, __builtin_return_address(0));
}

SkSettingsEntry *sk_settings_entry_add(const SettingsEntrySpec *spec) {
  if (!spec)
    return NULL;
  settings_config_set_notify(settings_config_sync);
  SettingsEntrySpec copy = *spec;
  char *owner =
      owner_resolve_for_func_alloc((void *)__builtin_return_address(0));
  copy.owner = owner;
  char icon[MAX_PATH];
  if (resolve_icon_path(__builtin_return_address(0), spec->icon, icon,
                        sizeof(icon)))
    copy.icon = icon;
  SkSettingsEntry *result = settings_entry_add(&copy);
  owner_strfree(&owner);
  return result;
}

int ski_settings_entry_add_checkbox(SettingsEntry *entry,
                                    const SettingsCheckbox *spec) {
  return settings_entry_add_checkbox(entry, spec);
}

int ski_settings_entry_add_button(SettingsEntry *entry,
                                  const SettingsButton *spec) {
  return settings_entry_add_button(entry, spec);
}

int ski_settings_entry_add_slider(SettingsEntry *entry,
                                  const SettingsSlider *spec) {
  return settings_entry_add_slider(entry, spec);
}

int ski_settings_entry_add_dropdown(SettingsEntry *entry,
                                    const SettingsDropdown *spec) {
  return settings_entry_add_dropdown(entry, spec);
}

SettingsEditboxGroup
ski_settings_entry_add_editbox(SettingsEntry *entry,
                               const SettingsEditbox *spec) {
  return settings_entry_add_editbox(entry, spec);
}

const char *sk_settings_editbox_get(SettingsEditboxGroup group,
                                    const char *name) {
  return settings_editbox_get(group, name);
}

bool sk_settings_editbox_set(SettingsEditboxGroup group, const char *name,
                             const char *value) {
  return settings_editbox_set(group, name, value);
}

int sk_settings_editbox_right_offset(int pane_w, int width) {
  return settings_editbox_right_offset(pane_w, width);
}

int sk_settings_entry_count(void) { return settings_entry_count(); }

void sk_settings_scroll_to_block(const char *entry_name, int block_index) {
  settings_scroll_to_block(entry_name, block_index);
}

const SettingsEntrySpec *sk_settings_entry_at(int index) {
  return settings_entry_at(index);
}

int sk_cc_entry_count(void) { return cc_registry_count(); }

const SkCcEntrySpec *sk_cc_entry_at(int index) { return cc_registry_at(index); }

bool sk_alias_register(const char *alias, const char *target) {
  return alias_register(alias, target);
}

bool sk_alias_unregister(const char *alias) { return alias_remove(alias); }

const char *sk_alias_for(const char *target) { return alias_for(target); }

void ski_prompt(const SkPromptSpec *spec) {
  SkaldContext *ctx = SkaldContext_Get();
  if (ctx && ctx->window.headless.active) {
    if (ctx->window.headless.capturing && spec) {
      ctx->window.headless.spec = *spec;
      ctx->window.headless.spec_valid = true;
      ctx->window.headless.capturing = false;
    }
    return;
  }
  WindowManager *wm = window_manager_get();
  if (AllowWindowOverride && AllowMultiplePromptWindows) {
    static bool warned = false;
    if (!warned) {
      warned = true;
      log_error("AllowWindowOverride and AllowMultiplePromptWindows are both "
                "enabled; ignoring AllowWindowOverride");
    }
  } else if (AllowWindowOverride && wm && wm->popup_count > 0 && spec &&
             !spec->subwindow &&
             (!ctx || !ctx->window.window_override_in_progress)) {
    if (ctx)
      ctx->window.window_override_in_progress = true;
    while (wm->popup_count > 0)
      window_manager_pop_popup(wm);
    if (ctx)
      ctx->window.window_override_in_progress = false;
  }
  window_manager_show_prompt(wm, spec);
}

const char *sk_user_name(void) { return Platform_GetRealUser(); }

bool sk_user_elevated(void) { return Platform_IsRunningAsRoot(); }

void sk_feature_reload(const char *name) { feature_loader_reload(name); }

int sk_process_pid(void) { return sk_process_pid_platform(); }

int sk_feature_reload_all(void) {
  return feature_loader_build_stale_sources(true, true);
}

int sk_feature_reload_failures(void) {
  return feature_loader_reload_failure_count();
}

bool sk_hotkey_down(SkKey key) {
  if (!sk_key_down(key.vk))
    return false;
  if ((key.mods & SK_CTRL) && !sk_key_ctrl_down())
    return false;
  if ((key.mods & SK_SHIFT) && !sk_key_shift_down())
    return false;
  if ((key.mods & SK_ALT) && !sk_key_alt_down())
    return false;
  if ((key.mods & SK_SUPER) && !sk_key_super_down())
    return false;
  return true;
}

void sk_key_register_interceptor(SkKeyInterceptorFn fn) {
  key_register_interceptor((KeyInterceptorFn)fn);
}

void sk_key_interceptor_set_enabled(bool enabled) {
  key_interceptor_set_enabled(enabled);
}

void sk_timer_every(double seconds, void (*callback)(void)) {
  run_every_start(seconds, callback);
}

SkMetrics *sk_metrics(void) {
  PromptState *state = current_prompt_state();
  if (state && state->active_editbox >= 0 &&
      state->active_editbox < state->editbox_count)
    return &state->editboxes[state->active_editbox].metrics;
  return metrics_get();
}

void *sk_prompt_current(void) {
  WindowManager *wm = window_manager_get();
  Popup *top = window_manager_get_top_popup(wm);
  if (top && top->user_data && top->type == POPUP_PROMPT) {
    return top->user_data;
  }
  return NULL;
}

bool sk_prompt_exists(const char *title) {
  return window_manager_is_feature_window_open(window_manager_get(), title);
}

const char *sk_prompt_last_title(void) {
  static char empty_feature_name[] = "";
  SkaldContext *ctx = SkaldContext_Get();
  if (!ctx || !ctx->window.last_feature_opened)
    return empty_feature_name;
  return ctx->window.last_feature_opened;
}

void sk_event_register(SkEvent event, void (*cb)(void)) {
  event_bus_register(event, cb);
}

void sk_event_unregister(SkEvent event, void (*cb)(void)) {
  event_bus_unregister(event, cb);
}

void sk_prompt_close(void) {
  SkaldContext_Get()->window.selection_complete = true;
}

bool ski_prompt_resize(const SkRect *rect) {
  if (!rect)
    return false;
  return prompt_popup_resize_current(rect->x, rect->y, rect->w, rect->h);
}

bool ski_prompt_resize_animated(const SkRect *rect, int duration_ms) {
  if (!rect)
    return false;
  return prompt_popup_resize_current_animated(
      &(PromptPopupResizeCurrentAnimated){.x = rect->x,
                                          .y = rect->y,
                                          .w = rect->w,
                                          .h = rect->h,
                                          .duration_ms = duration_ms});
}

SkRect sk_prompt_bounds(void) {
  SkRect rect = {0};
  WindowManager *wm = window_manager_get();
  Popup *popup = wm ? window_manager_get_top_popup(wm) : NULL;
  if (!prompt_popup_get_bounds(&(PromptPopupGetBounds){
          .p = popup, .x = &rect.x, .y = &rect.y, .w = &rect.w, .h = &rect.h}))
    return (SkRect){0};
  return rect;
}

bool sk_feature_shortcut_run(const char *name) {
  if (!name || !name[0])
    return false;
  return feature_shortcut_run(name);
}

bool ski_config_hotkey_set(const SkConfigHotkeySpec *spec) {
  if (!spec)
    return false;
  return config_hotkey_set(spec->name, spec->hotkey, (void (*)(void *))spec->cb,
                           spec->ud);
}

char *sk_config_hotkey_get(const char *name) { return config_hotkey_get(name); }

bool sk_config_hotkey_clear(const char *name) {
  return config_hotkey_clear(name);
}

bool sk_config_hotkey_bind(const char *name, SkConfigFn cb, void *ud) {
  return config_hotkey_bind(name, (void (*)(void *))cb, ud);
}

int sk_config_hotkey_count(void) {
  return config_entry_count(CONFIG_ENTRY_HOTKEY);
}

char *sk_config_hotkey_name_at(int index) {
  return config_entry_dup_key_at(CONFIG_ENTRY_HOTKEY, index);
}

char *sk_config_hotkey_value_at(int index) {
  return config_entry_value_at(CONFIG_ENTRY_HOTKEY, index);
}

char *sk_config_hotkey_display_name_at(int index) {
  return config_hotkey_display_name_at(index);
}

bool ski_config_hotkey_register(const SkConfigHotkeyRegister *spec) {
  return config_hotkey_register(spec);
}

void sk_hotkeys_init(void) { config_hotkey_bind_all(); }

bool sk_config_alias_set(const char *target, const char *alias) {
  return config_alias_set(target, alias);
}

char *sk_config_alias_get(const char *target) {
  return config_alias_get(target);
}

bool sk_config_alias_clear(const char *target) {
  return config_alias_set(target, NULL);
}

int sk_config_alias_count(void) {
  return config_entry_count(CONFIG_ENTRY_ALIAS);
}

char *sk_config_alias_target_at(int index) {
  return config_entry_dup_key_at(CONFIG_ENTRY_ALIAS, index);
}

char *sk_config_alias_value_at(int index) {
  return config_entry_value_at(CONFIG_ENTRY_ALIAS, index);
}

int sk_config_quicklink_count(void) {
  return config_entry_count(CONFIG_ENTRY_QUICKLINK);
}

char *sk_config_quicklink_name_at(int index) {
  return config_entry_dup_key_at(CONFIG_ENTRY_QUICKLINK, index);
}

char *sk_config_quicklink_value_at(int index) {
  return config_entry_value_at(CONFIG_ENTRY_QUICKLINK, index);
}

int sk_config_feature_shortcut_count(void) {
  return config_entry_count(CONFIG_ENTRY_FEATURE_SHORTCUT);
}

char *sk_config_feature_shortcut_name_at(int index) {
  return config_entry_dup_key_at(CONFIG_ENTRY_FEATURE_SHORTCUT, index);
}

char *sk_config_feature_shortcut_value_at(int index) {
  return config_entry_value_at(CONFIG_ENTRY_FEATURE_SHORTCUT, index);
}

bool sk_config_setting_set(const char *key, const char *value) {
  return config_setting_set(key, value);
}

bool sk_config_setting_set_int(const char *key, int value) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%d", value);
  return sk_config_setting_set(key, buf);
}

bool sk_config_setting_set_float(const char *key, float value) {
  char buf[64];
  snprintf(buf, sizeof(buf), "%.6g", value);
  return sk_config_setting_set(key, buf);
}

char *sk_config_setting_get(const char *key) { return config_setting_get(key); }

bool sk_config_setting_get_bool(const char *key) {
  bool value = false;
  config_setting_get_value(key, config_parse_bool_value, &value);
  return value;
}

int sk_config_setting_get_int(const char *key) {
  int value = 0;
  config_setting_get_value(key, config_parse_int_value, &value);
  return value;
}

float sk_config_setting_get_float(const char *key) {
  float value = 0;
  config_setting_get_value(key, config_parse_float_value, &value);
  return value;
}

bool sk_config_setting_has(const char *key) { return config_setting_has(key); }

int sk_config_setting_count(void) {
  return config_entry_count(CONFIG_ENTRY_SETTING);
}

const char *sk_config_setting_name_at(int index) {
  return config_entry_key_at(CONFIG_ENTRY_SETTING, index);
}

const char *sk_config_setting_value_at(int index) {
  return config_entry_value_at(CONFIG_ENTRY_SETTING, index);
}

SkStringList sk_config_keys_for_feature(const char *feature) {
  SkStringList out = {0};
  if (!feature || !feature[0])
    return out;
  size_t feature_len = strlen(feature);
  size_t count = 0;
  size_t cap = 0;
  char **items = NULL;
  int total = sk_config_setting_count();
  for (int i = 0; i < total; i++) {
    const char *key = sk_config_setting_name_at(i);
    if (!key || !string_starts_with_ci(key, feature) || key[feature_len] != '.')
      continue;
    if (count == cap) {
      cap = cap ? cap * 2 : 8;
      char **grown = (char **)realloc(items, cap * sizeof(*grown));
      if (!grown)
        break;
      items = grown;
    }
    items[count++] = strdup(key);
  }
  out.items = items;
  out.count = count;
  return out;
}

bool sk_config_quicklink_set(const char *name, const char *target) {
  return config_quicklink_set(name, target);
}

bool sk_config_feature_shortcut_set(const char *name, const char *target) {
  return config_feature_shortcut_set(name, target);
}

const char *sk_sqlite3_libversion(void) { return sqlite3_libversion(); }

int sk_sqlite3_libversion_number(void) { return sqlite3_libversion_number(); }

const char *sk_sqlite3_sourceid(void) { return sqlite3_sourceid(); }

int sk_sqlite3_open(const char *filename, sqlite3 **ppDb) {
  return sqlite3_open(filename, ppDb);
}

int sk_sqlite3_open_v2(const char *filename, sqlite3 **ppDb, int flags,
                       const char *zVfs) {
  return sqlite3_open_v2(filename, ppDb, flags, zVfs);
}

int sk_sqlite3_close(sqlite3 *db) { return sqlite3_close(db); }

int sk_sqlite3_close_v2(sqlite3 *db) { return sqlite3_close_v2(db); }

int sk_sqlite3_exec(sqlite3 *db, const char *sql,
                    int (*callback)(void *, int, char **, char **), void *arg,
                    char **errmsg) {
  return sqlite3_exec(db, sql, callback, arg, errmsg);
}

int sk_sqlite3_prepare(sqlite3 *db, const char *zSql, int nByte,
                       sqlite3_stmt **ppStmt, const char **pzTail) {
  return sqlite3_prepare(db, zSql, nByte, ppStmt, pzTail);
}

int sk_sqlite3_prepare_v2(sqlite3 *db, const char *zSql, int nByte,
                          sqlite3_stmt **ppStmt, const char **pzTail) {
  return sqlite3_prepare_v2(db, zSql, nByte, ppStmt, pzTail);
}

int sk_sqlite3_step(sqlite3_stmt *pStmt) { return sqlite3_step(pStmt); }

int sk_sqlite3_finalize(sqlite3_stmt *pStmt) { return sqlite3_finalize(pStmt); }

int sk_sqlite3_reset(sqlite3_stmt *pStmt) { return sqlite3_reset(pStmt); }

int sk_sqlite3_clear_bindings(sqlite3_stmt *pStmt) {
  return sqlite3_clear_bindings(pStmt);
}

int sk_sqlite3_bind_parameter_count(sqlite3_stmt *pStmt) {
  return sqlite3_bind_parameter_count(pStmt);
}

int sk_sqlite3_bind_parameter_index(sqlite3_stmt *pStmt, const char *zName) {
  return sqlite3_bind_parameter_index(pStmt, zName);
}

int sk_sqlite3_bind_int(sqlite3_stmt *pStmt, int i, int iValue) {
  return sqlite3_bind_int(pStmt, i, iValue);
}

int sk_sqlite3_bind_int64(sqlite3_stmt *pStmt, int i, sqlite3_int64 iValue) {
  return sqlite3_bind_int64(pStmt, i, iValue);
}

int sk_sqlite3_bind_double(sqlite3_stmt *pStmt, int i, double rValue) {
  return sqlite3_bind_double(pStmt, i, rValue);
}

int sk_sqlite3_bind_text(sqlite3_stmt *pStmt, int i, const char *zData,
                         int nData, void (*xDel)(void *)) {
  return sqlite3_bind_text(pStmt, i, zData, nData, xDel);
}

int sk_sqlite3_bind_blob(sqlite3_stmt *pStmt, int i, const void *zData,
                         int nData, void (*xDel)(void *)) {
  return sqlite3_bind_blob(pStmt, i, zData, nData, xDel);
}

int sk_sqlite3_bind_null(sqlite3_stmt *pStmt, int i) {
  return sqlite3_bind_null(pStmt, i);
}

int sk_sqlite3_bind_zeroblob(sqlite3_stmt *pStmt, int i, int n) {
  return sqlite3_bind_zeroblob(pStmt, i, n);
}

int sk_sqlite3_column_count(sqlite3_stmt *pStmt) {
  return sqlite3_column_count(pStmt);
}

const char *sk_sqlite3_column_name(sqlite3_stmt *pStmt, int N) {
  return sqlite3_column_name(pStmt, N);
}

const char *sk_sqlite3_column_decltype(sqlite3_stmt *pStmt, int N) {
  return sqlite3_column_decltype(pStmt, N);
}

int sk_sqlite3_column_type(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_type(pStmt, iCol);
}

int sk_sqlite3_column_int(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_int(pStmt, iCol);
}

sqlite3_int64 sk_sqlite3_column_int64(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_int64(pStmt, iCol);
}

double sk_sqlite3_column_double(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_double(pStmt, iCol);
}

const unsigned char *sk_sqlite3_column_text(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_text(pStmt, iCol);
}

const void *sk_sqlite3_column_blob(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_blob(pStmt, iCol);
}

int sk_sqlite3_column_bytes(sqlite3_stmt *pStmt, int iCol) {
  return sqlite3_column_bytes(pStmt, iCol);
}

const char *sk_sqlite3_errmsg(sqlite3 *db) { return sqlite3_errmsg(db); }

int sk_sqlite3_errcode(sqlite3 *db) { return sqlite3_errcode(db); }

int sk_sqlite3_extended_errcode(sqlite3 *db) {
  return sqlite3_extended_errcode(db);
}

sqlite3_int64 sk_sqlite3_last_insert_rowid(sqlite3 *db) {
  return sqlite3_last_insert_rowid(db);
}

int sk_sqlite3_changes(sqlite3 *db) { return sqlite3_changes(db); }

int sk_sqlite3_total_changes(sqlite3 *db) { return sqlite3_total_changes(db); }

void *sk_sqlite3_malloc(int n) { return sqlite3_malloc(n); }

void sk_sqlite3_free(void *p) { sqlite3_free(p); }

int sk_utf8_count(const char *text) {
  if (!text)
    return 0;
  int n = 0;
  const unsigned char *p = (const unsigned char *)text;
  while (*p) {
    unsigned char c = *p;
    size_t adv = 1;
    if ((c & 0x80) == 0)
      adv = 1;
    else if ((c & 0xE0) == 0xC0)
      adv = 2;
    else if ((c & 0xF0) == 0xE0)
      adv = 3;
    else if ((c & 0xF8) == 0xF0)
      adv = 4;
    for (size_t i = 0; i < adv && p[i]; i++) {
    }
    p += adv;
    n++;
  }
  return n;
}

unsigned int sk_utf8_decode(const char *text, int *out_advance) {
  if (out_advance)
    *out_advance = 0;
  if (!text || !text[0])
    return 0;
  const unsigned char *s = (const unsigned char *)text;
  unsigned char c = s[0];
  unsigned int cp = 0;
  int adv = 1;
  if ((c & 0x80) == 0) {
    cp = c;
    adv = 1;
  } else if ((c & 0xE0) == 0xC0 && s[1]) {
    cp = ((unsigned int)(c & 0x1F) << 6) | (unsigned int)(s[1] & 0x3F);
    adv = 2;
  } else if ((c & 0xF0) == 0xE0 && s[1] && s[2]) {
    cp = ((unsigned int)(c & 0x0F) << 12) | ((unsigned int)(s[1] & 0x3F) << 6) |
         (unsigned int)(s[2] & 0x3F);
    adv = 3;
  } else if ((c & 0xF8) == 0xF0 && s[1] && s[2] && s[3]) {
    cp = ((unsigned int)(c & 0x07) << 18) |
         ((unsigned int)(s[1] & 0x3F) << 12) |
         ((unsigned int)(s[2] & 0x3F) << 6) | (unsigned int)(s[3] & 0x3F);
    adv = 4;
  } else {
    cp = c;
    adv = 1;
  }
  if (out_advance)
    *out_advance = adv;
  return cp;
}

unsigned int sk_utf8_prev(const char *text, int index) {
  if (!text || index <= 0)
    return 0;
  int i = index - 1;
  while (i > 0 && (((unsigned char)text[i] & 0xC0) == 0x80))
    i--;
  int adv = 0;
  return sk_utf8_decode(text + i, &adv);
}

int sk_utf8_encode(unsigned int codepoint, char out[5]) {
  if (!out)
    return 0;
  if (codepoint <= 0x7F) {
    out[0] = (char)codepoint;
    out[1] = '\0';
    return 1;
  }
  if (codepoint <= 0x7FF) {
    out[0] = (char)(0xC0 | (codepoint >> 6));
    out[1] = (char)(0x80 | (codepoint & 0x3F));
    out[2] = '\0';
    return 2;
  }
  if (codepoint <= 0xFFFF) {
    out[0] = (char)(0xE0 | (codepoint >> 12));
    out[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
    out[2] = (char)(0x80 | (codepoint & 0x3F));
    out[3] = '\0';
    return 3;
  }
  out[0] = (char)(0xF0 | (codepoint >> 18));
  out[1] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
  out[2] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
  out[3] = (char)(0x80 | (codepoint & 0x3F));
  out[4] = '\0';
  return 4;
}

unsigned int *sk_utf8_to_codepoints(const char *text, int *out_count) {
  if (out_count)
    *out_count = 0;
  if (!text)
    return NULL;
  int n = sk_utf8_count(text);
  unsigned int *out =
      (unsigned int *)malloc(sizeof(unsigned int) * (size_t)(n > 0 ? n : 1));
  if (!out)
    return NULL;
  const char *p = text;
  int i = 0;
  while (*p && i < n) {
    int adv = 0;
    out[i++] = sk_utf8_decode(p, &adv);
    p += adv > 0 ? adv : 1;
  }
  if (out_count)
    *out_count = i;
  return out;
}

char *sk_codepoints_to_utf8(const unsigned int *codepoints, int count) {
  if (!codepoints || count < 0)
    count = 0;
  size_t cap = (size_t)count * 4 + 1;
  char *out = (char *)malloc(cap);
  if (!out)
    return NULL;
  size_t off = 0;
  for (int i = 0; i < count; i++) {
    char tmp[5];
    int n = sk_utf8_encode(codepoints[i], tmp);
    memcpy(out + off, tmp, (size_t)n);
    off += (size_t)n;
  }
  out[off] = '\0';
  return out;
}

char *sk_hash_sha256(const void *data, size_t len) {
  unsigned char dig[32];
  sha256_bytes((const unsigned char *)(data ? data : (const void *)""),
               data ? len : 0, dig);
  char *out = (char *)malloc(65);
  if (!out)
    return NULL;
  static const char hex[] = "0123456789abcdef";
  for (int i = 0; i < 32; i++) {
    out[i * 2] = hex[(dig[i] >> 4) & 0xF];
    out[i * 2 + 1] = hex[dig[i] & 0xF];
  }
  out[64] = '\0';
  return out;
}

uint32_t sk_hash_crc32(const void *data, size_t len) {
  const unsigned char *p = (const unsigned char *)data;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; i++) {
    crc ^= p[i];
    for (int j = 0; j < 8; j++)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

char *sk_base64_encode(const void *data, size_t len) {
  const unsigned char *in = (const unsigned char *)data;
  if (!in && len > 0)
    return NULL;
  size_t out_len = ((len + 2) / 3) * 4;
  char *out = (char *)malloc(out_len + 1);
  if (!out)
    return NULL;
  size_t o = 0;
  for (size_t i = 0; i < len; i += 3) {
    unsigned int n = ((unsigned int)in[i] << 16) |
                     ((i + 1 < len ? (unsigned int)in[i + 1] : 0) << 8) |
                     (i + 2 < len ? (unsigned int)in[i + 2] : 0);
    out[o++] = b64_table[(n >> 18) & 63];
    out[o++] = b64_table[(n >> 12) & 63];
    out[o++] = (i + 1 < len) ? b64_table[(n >> 6) & 63] : '=';
    out[o++] = (i + 2 < len) ? b64_table[n & 63] : '=';
  }
  out[o] = '\0';
  return out;
}

unsigned char *sk_base64_decode(const char *text, size_t *out_len) {
  if (out_len)
    *out_len = 0;
  if (!text)
    return NULL;
  size_t n = strlen(text);
  unsigned char *out = (unsigned char *)malloc((n / 4) * 3 + 4);
  if (!out)
    return NULL;
  int val[4];
  int vcount = 0;
  size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)text[i];
    if (isspace(c))
      continue;
    if (c == '=') {
      val[vcount++] = -2;
    } else {
      int v = b64_val(c);
      if (v < 0) {
        free(out);
        return NULL;
      }
      val[vcount++] = v;
    }
    if (vcount == 4) {
      if (val[0] < 0 || val[1] < 0) {
        free(out);
        return NULL;
      }
      unsigned int n24 = ((unsigned int)val[0] << 18) |
                         ((unsigned int)val[1] << 12) |
                         ((unsigned int)(val[2] < 0 ? 0 : val[2]) << 6) |
                         (unsigned int)(val[3] < 0 ? 0 : val[3]);
      out[o++] = (unsigned char)((n24 >> 16) & 0xFF);
      if (val[2] != -2)
        out[o++] = (unsigned char)((n24 >> 8) & 0xFF);
      if (val[3] != -2)
        out[o++] = (unsigned char)(n24 & 0xFF);
      vcount = 0;
    }
  }
  if (vcount != 0) {
    free(out);
    return NULL;
  }
  if (out_len)
    *out_len = o;
  return out;
}

#include "gen/ipc_dispatch.inc"
