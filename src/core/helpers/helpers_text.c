#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>

#include "core/types/window.h"
#include "platform/platform.h"
#include "platform/draw.h"
#include "core/hotkey_manager.h"
#include "core/search_index.h"
#include "helpers/helpers_hotkey.h"
#include "helpers/helpers_text.h"

#if defined(_WIN32)
#define TEXT_PATH_SEP '\\'
#else
#define TEXT_PATH_SEP '/'
#endif
#include "core/types/keys.h"
#include "core/types/file.h"
#include "deps/log.h"

bool safe_copy(char *dst, size_t cap, const char *src) {
  if (!dst || cap == 0)
    return false;
  if (!src)
    src = "";
  size_t len = strlen(src);
  bool truncated = len >= cap;
  size_t n = truncated ? cap - 1 : len;
  memcpy(dst, src, n);
  dst[n] = '\0';
  if (truncated)
    log_warn("safe_copy: truncated %zu-byte string into %zu-byte buffer", len,
             cap);
  return !truncated;
}

bool safe_cat(char *dst, size_t cap, const char *src) {
  if (!dst || cap == 0)
    return false;
  if (!src)
    src = "";
  size_t have = strlen(dst);
  size_t add = strlen(src);
  if (have + add >= cap) {
    size_t room = cap > have + 1 ? cap - have - 1 : 0;
    memcpy(dst + have, src, room);
    dst[have + room] = '\0';
    log_warn("safe_cat: truncated append into %zu-byte buffer", cap);
    return false;
  }
  memcpy(dst + have, src, add + 1);
  return true;
}

bool shell_quote_single(const char *in, char *out, size_t cap) {
  if (!out || cap == 0)
    return false;
  out[0] = '\0';
  if (!in)
    in = "";
  size_t o = 0;
  if (o + 1 >= cap)
    return false;
  out[o++] = '\'';
  for (const char *p = in; *p; p++) {
    if (*p == '\'') {
      if (o + 4 >= cap)
        return false;
      out[o++] = '\'';
      out[o++] = '\\';
      out[o++] = '\'';
      out[o++] = '\'';
    } else {
      if (o + 1 >= cap)
        return false;
      out[o++] = *p;
    }
  }
  if (o + 1 >= cap)
    return false;
  out[o++] = '\'';
  out[o] = '\0';
  return true;
}

static bool shell_split_is_space(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

char **shell_split(const char *s, size_t *out_count) {
  if (out_count)
    *out_count = 0;
  size_t argv_cap = 8;
  size_t argc = 0;
  char **argv = (char **)malloc(argv_cap * sizeof(char *));
  if (!argv)
    return NULL;
  const char *p = s ? s : "";
  while (*p) {
    while (*p && shell_split_is_space(*p))
      p++;
    if (!*p)
      break;
    size_t tok_cap = 16;
    size_t tok_len = 0;
    char *tok = (char *)malloc(tok_cap);
    if (!tok) {
      shell_split_free(argv);
      return NULL;
    }
    bool in_s = false;
    bool in_d = false;
    while (*p && (in_s || in_d || !shell_split_is_space(*p))) {
      char c = *p;
      if (!in_s && !in_d && shell_split_is_space(c))
        break;
      if (c == '\'' && !in_d) {
        in_s = !in_s;
        p++;
        continue;
      }
      if (c == '"' && !in_s) {
        in_d = !in_d;
        p++;
        continue;
      }
      if (c == '\\' && !in_s && *(p + 1)) {
        p++;
        c = *p;
      }
      if (tok_len + 1 >= tok_cap) {
        tok_cap *= 2;
        char *grown = (char *)realloc(tok, tok_cap);
        if (!grown) {
          free(tok);
          shell_split_free(argv);
          return NULL;
        }
        tok = grown;
      }
      tok[tok_len++] = c;
      p++;
    }
    tok[tok_len] = '\0';
    if (argc + 1 >= argv_cap) {
      argv_cap *= 2;
      char **grown = (char **)realloc(argv, argv_cap * sizeof(char *));
      if (!grown) {
        free(tok);
        shell_split_free(argv);
        return NULL;
      }
      argv = grown;
    }
    argv[argc++] = tok;
  }
  argv[argc] = NULL;
  if (out_count)
    *out_count = argc;
  return argv;
}

void shell_split_free(char **argv) {
  if (!argv)
    return;
  for (size_t i = 0; argv[i]; i++)
    free(argv[i]);
  free(argv);
}

HotkeyBinding hotkey_convert_into_binding(HotkeyConvertIntoBinding *argspec) {
  HotkeyBinding output = {0};
  HotkeyKey key = {0};

  output.valid = hotkey_string_parse(argspec->hotkey_string, &key);
  if (!output.valid)
    log_warn("hotkey_convert_into_binding: invalid hotkey string '%s'",
             argspec->hotkey_string ? argspec->hotkey_string : "(null)");

  output.vk = key.vk;
  output.modifiers = key.mods;
  output.hotkey_callback = argspec->on_hotkey_trigger;
  output.hotkey_condition = argspec->optional_condition_for_hotkey;
  output.whitelist = argspec->whitelist;
  output.user_ud = argspec->user_ud;

  if (argspec->optional_blacklistedwindows) {
    int cnt = 0;
    while (argspec->optional_blacklistedwindows[cnt] != NULL)
      cnt++;
    output.window_count = cnt;

    if (cnt > 0) {
      output.window_list = (char **)calloc((size_t)cnt, sizeof(char *));
      if (!output.window_list) {
        log_error("hotkey_convert_into_binding: blacklist alloc failed (%d)",
                  cnt);
        output.window_count = 0;
        return output;
      }
      for (int i = 0; i < cnt; i++) {
        output.window_list[i] = strdup(argspec->optional_blacklistedwindows[i]);
        if (!output.window_list[i]) {
          log_error("hotkey_convert_into_binding: strdup failed for entry %d",
                    i);
          for (int j = 0; j < i; j++)
            free(output.window_list[j]);
          free(output.window_list);
          output.window_list = NULL;
          output.window_count = 0;
          return output;
        }
      }
    } else {
      output.window_list = NULL;
    }
  } else {
    output.window_list = NULL;
    output.window_count = 0;
  }
  return output;
}

StringList String_Split(const char *string, const char *delimiter) {
  StringList result = {0};

  if (!string || !delimiter || delimiter[0] == '\0')
    return result;

  size_t delimiter_count = 0;
  const char *p = string;

  while ((p = strstr(p, delimiter)) != NULL) {
    delimiter_count++;
    p += strlen(delimiter);
  }

  result.count = delimiter_count + 1;
  result.items = malloc((result.count + 1) * sizeof(char *));

  if (!result.items) {
    result.count = 0;
    return result;
  }

  result.items[result.count] = NULL;

  size_t delimiter_len = strlen(delimiter);
  const char *start = string;

  for (size_t i = 0; i < result.count; i++) {
    const char *end = strstr(start, delimiter);

    size_t length;

    if (end)
      length = (size_t)(end - start);
    else
      length = strlen(start);

    result.items[i] = malloc(length + 1);

    if (!result.items[i]) {
      for (size_t j = 0; j < i; j++)
        free(result.items[j]);

      free(result.items);
      result.items = NULL;
      result.count = 0;
      return result;
    }

    memcpy(result.items[i], start, length);
    result.items[i][length] = '\0';

    if (!end)
      break;

    start = end + delimiter_len;
  }
  return result;
}

void string_list_free(StringList *list) {
  if (!list)
    return;

  for (size_t i = 0; i < list->count; i++)
    free(list->items[i]);

  free(list->items);

  list->items = NULL;
  list->count = 0;
}

static const char *resolve_home_path(const char *path, char *expanded,
                                     size_t cap) {
  if (!(path[0] == '~' &&
        (path[1] == '/' || path[1] == '\\' || path[1] == '\0')))
    return path;

  const char *home = Platform_GetRealHome();

  if (!home || !home[0])
    return NULL;

  size_t hn = strlen(home);

  if (hn >= cap)
    return NULL;

  memcpy(expanded, home, hn);
  size_t total = hn;

  const char *rest = path + 1;

  while (*rest && total < cap - 1)
    expanded[total++] = *rest++;

  expanded[total] = '\0';
  return expanded;
}

static char *read_all_dynamic(const char *path) {
  char expanded[4096];
  path = resolve_home_path(path, expanded, sizeof(expanded));
  if (!path)
    return NULL;

  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;

  size_t cap = 8192;
  size_t len = 0;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    fclose(f);
    return NULL;
  }

  for (;;) {
    if (len + 1 >= cap) {
      size_t ncap = cap * 2;
      char *grown = (char *)realloc(buf, ncap);
      if (!grown) {
        free(buf);
        fclose(f);
        return NULL;
      }
      buf = grown;
      cap = ncap;
    }
    size_t got = fread(buf + len, 1, cap - len - 1, f);
    if (got == 0)
      break;
    len += got;
  }

  fclose(f);
  buf[len] = '\0';
  return buf;
}

long file_read_all(const char *path, char *buffer, long buffer_size) {
  if (!path || !buffer || buffer_size <= 0)
    return -1;

  buffer[0] = '\0';

  char expanded[4096];
  path = resolve_home_path(path, expanded, sizeof(expanded));
  if (!path)
    return -1;

  FILE *f = fopen(path, "rb");
  if (!f)
    return -1;

  size_t total = 0;

  while (total < (size_t)buffer_size - 1) {
    size_t got = fread(buffer + total, 1, (size_t)buffer_size - 1 - total, f);

    if (got == 0)
      break;

    total += got;
  }

  fclose(f);

  buffer[total] = '\0';
  return (long)total;
}

static char string_matching_close(char open) {
  switch (open) {
  case '(':
    return ')';
  case '[':
    return ']';
  case '{':
    return '}';
  case '<':
    return '>';
  case '"':
    return '"';
  case '\'':
    return '\'';
  case '`':
    return '`';
  default:
    return open;
  }
}

char *string_cut_at(const char *str, char delim) {
  if (!str)
    return NULL;
  const char *p = strchr(str, delim);
  if (!p)
    return NULL;
  return strdup(p);
}

char *string_cut_before(const char *str, char delim) {
  if (!str)
    return NULL;
  const char *p = strchr(str, delim);
  if (!p)
    return strdup(str);
  size_t len = (size_t)(p - str);
  char *out = (char *)malloc(len + 1);
  if (!out)
    return NULL;
  memcpy(out, str, len);
  out[len] = '\0';
  return out;
}

char *string_cut_after(const char *str, char delim) {
  if (!str)
    return NULL;
  const char *p = strchr(str, delim);
  if (!p)
    return NULL;
  return strdup(p + 1);
}

char *string_between(const char *str, char open, char close) {
  if (!str)
    return NULL;
  const char *start = strchr(str, open);
  if (!start)
    return NULL;
  start++;
  if (open == close) {
    const char *end = strchr(start, close);
    if (!end)
      return NULL;
    size_t len = (size_t)(end - start);
    char *out = (char *)malloc(len + 1);
    if (!out)
      return NULL;
    memcpy(out, start, len);
    out[len] = '\0';
    return out;
  }
  int depth = 1;
  const char *cur = start;
  while (*cur) {
    if (*cur == open)
      depth++;
    else if (*cur == close) {
      depth--;
      if (depth == 0) {
        size_t len = (size_t)(cur - start);
        char *out = (char *)malloc(len + 1);
        if (!out)
          return NULL;
        memcpy(out, start, len);
        out[len] = '\0';
        return out;
      }
    }
    cur++;
  }
  return NULL;
}

char *string_inside(const char *str, char delim) {
  if (!str)
    return NULL;
  char close = string_matching_close(delim);
  if (delim == close) {
    const char *p = str;
    char *last = NULL;
    while ((p = strchr(p, delim)) != NULL) {
      const char *start = p + 1;
      const char *end = strchr(start, close);
      if (!end)
        break;
      size_t len = (size_t)(end - start);
      char *cur = (char *)malloc(len + 1);
      if (!cur) {
        free(last);
        return NULL;
      }
      memcpy(cur, start, len);
      cur[len] = '\0';
      free(last);
      last = cur;
      p = end + 1;
    }
    return last;
  } else {
    const char *p = str;
    char *last = NULL;
    while ((p = strchr(p, delim)) != NULL) {
      const char *start = p + 1;
      int depth = 1;
      const char *cur = start;
      while (*cur) {
        if (*cur == delim)
          depth++;
        else if (*cur == close) {
          depth--;
          if (depth == 0)
            break;
        }
        cur++;
      }
      if (*cur != close)
        break;
      size_t len = (size_t)(cur - start);
      char *cur_out = (char *)malloc(len + 1);
      if (!cur_out) {
        free(last);
        return NULL;
      }
      memcpy(cur_out, start, len);
      cur_out[len] = '\0';
      free(last);
      last = cur_out;
      p = cur + 1;
    }
    return last;
  }
}

char *string_trim(const char *str) {
  if (!str)
    return NULL;
  const char *s = str;
  while (*s && isspace((unsigned char)*s))
    s++;
  const char *e = str + strlen(str);
  while (e > s && isspace((unsigned char)*(e - 1)))
    e--;
  size_t len = (size_t)(e - s);
  char *out = (char *)malloc(len + 1);
  if (!out)
    return NULL;
  memcpy(out, s, len);
  out[len] = '\0';
  return out;
}

static char *dup_case_conv(const char *str, int (*conv)(int)) {
  if (!str)
    return NULL;
  char *out = strdup(str);
  if (!out)
    return NULL;
  for (char *p = out; *p; p++)
    *p = (char)conv((unsigned char)*p);
  return out;
}

char *string_to_lower(const char *str) {
  return dup_case_conv(str, (int (*)(int))tolower);
}

char *string_to_upper(const char *str) {
  return dup_case_conv(str, (int (*)(int))toupper);
}

bool string_starts_with(const char *str, const char *prefix) {
  if (!str || !prefix)
    return false;
  size_t n = strlen(prefix);
  return strncmp(str, prefix, n) == 0;
}

bool string_ends_with(const char *str, const char *suffix) {
  if (!str || !suffix)
    return false;
  size_t ls = strlen(str);
  size_t lx = strlen(suffix);
  if (lx > ls)
    return false;
  return strcmp(str + ls - lx, suffix) == 0;
}

char *string_replace(const char *str, const char *from, const char *to) {
  if (!str || !from || !to)
    return NULL;
  size_t lf = strlen(from);
  if (lf == 0)
    return strdup(str);
  size_t lt = strlen(to);
  size_t count = 0;
  const char *p = str;
  while ((p = strstr(p, from))) {
    count++;
    p += lf;
  }
  size_t ls = strlen(str);
  size_t lo = lt >= lf ? ls + count * (lt - lf) : ls - count * (lf - lt);
  char *out = (char *)malloc(lo + 1);
  if (!out)
    return NULL;
  char *dst = out;
  const char *src = str;
  while ((p = strstr(src, from))) {
    size_t n = (size_t)(p - src);
    memcpy(dst, src, n);
    dst += n;
    memcpy(dst, to, lt);
    dst += lt;
    src = p + lf;
  }
  size_t sl = strlen(src);
  memcpy(dst, src, sl + 1);
  return out;
}

char *string_slice(const char *str, int start, int end) {
  if (!str)
    return NULL;
  int len = (int)strlen(str);
  if (start < 0)
    start = len + start;
  if (end < 0)
    end = len + end;
  if (start < 0)
    start = 0;
  if (end > len)
    end = len;
  if (end < start)
    end = start;
  size_t n = (size_t)(end - start);
  char *out = (char *)malloc(n + 1);
  if (!out)
    return NULL;
  memcpy(out, str + start, n);
  out[n] = '\0';
  return out;
}

StringList File_ReadLines(const char *path) {
  StringList result = {NULL, 0};

  if (!path)
    return result;

  char *content = read_all_dynamic(path);

  if (!content)
    return result;

  StringList all = String_Split(content, "\n");

  free(content);

  if (!all.items)
    return result;

  size_t kept = 0;

  for (size_t i = 0; i < all.count; i++) {
    char *line = all.items[i];

    if (!line)
      continue;

    line[strcspn(line, "\r")] = '\0';

    if (line[0] == '\0') {
      free(line);
      continue;
    }

    all.items[kept++] = line;
  }

  if (kept == 0) {
    free(all.items);
    return result;
  }

  result.items = all.items;
  result.count = kept;
  result.items[kept] = NULL;
  return result;
}

static const char *file_walk_builtin_ignored_names[] = {".git",
                                                        ".hg",
                                                        ".wine",
                                                        ".svn",
                                                        ".bzr",
                                                        ".fossil",
                                                        ".idea",
                                                        ".vscode",
                                                        ".cache",
                                                        ".local",
                                                        ".next",
                                                        ".nuxt",
                                                        ".output",
                                                        ".wrangler",
                                                        ".DS_Store",
                                                        "node_modules",
                                                        "__pycache__",
                                                        ".venv",
                                                        "venv",
                                                        "env",
                                                        ".env",
                                                        ".tox",
                                                        "service",
                                                        "target",
                                                        "dist",
                                                        "dbus",
                                                        "obj",
                                                        "cmake-build-debug",
                                                        "cmake-build-release",
                                                        ".gradle",
                                                        ".mvn",
                                                        ".terraform",
                                                        ".stack-work",
                                                        ".cargo",
                                                        ".rustup",
                                                        "vendor",
                                                        NULL};

static bool file_walk_ignored_dir(const char *dir_name,
                                  char **names_to_ignore) {
  for (int i = 0; file_walk_builtin_ignored_names[i] != NULL; i++)
    if (string_equals_ci(dir_name, file_walk_builtin_ignored_names[i]))
      return true;
  if (names_to_ignore) {
    for (int i = 0; names_to_ignore[i] != NULL; i++)
      if (string_equals_ci(dir_name, names_to_ignore[i]))
        return true;
  }
  return false;
}

static bool file_walk_extension_allowed(const char *filename,
                                        char **allowed_extensions) {
  if (!allowed_extensions)
    return true;
  const char *ext = strrchr(filename, '.');
  if (!ext)
    return false;
  ext++;
  for (int i = 0; allowed_extensions[i] != NULL; i++) {
    const char *want = allowed_extensions[i];
    if (want && want[0] == '.')
      want++;
    if (string_equals_ci(ext, want))
      return true;
  }
  return false;
}

static bool file_walk_push(ListOfFiles *list_of_files, const char *full_path,
                           const char *entry_name, bool strip_extension) {
  if (list_of_files->count >= list_of_files->capacity) {
    size_t new_capacity =
        list_of_files->capacity == 0 ? 128 : list_of_files->capacity * 2;
    FileItem *new_items =
        realloc(list_of_files->files, new_capacity * sizeof(FileItem));
    if (!new_items)
      return false;
    list_of_files->files = new_items;
    list_of_files->capacity = new_capacity;
  }

  FileItem *item = &list_of_files->files[list_of_files->count];

  size_t plen = strlen(full_path);
  if (plen >= sizeof(item->path))
    plen = sizeof(item->path) - 1;
  memcpy(item->path, full_path, plen);
  item->path[plen] = '\0';

  size_t clen = strlen(entry_name);
  if (clen >= sizeof(item->name))
    clen = sizeof(item->name) - 1;
  memcpy(item->name, entry_name, clen);
  item->name[clen] = '\0';

  if (strip_extension) {
    char *dot = strrchr(item->name, '.');
    if (dot)
      *dot = '\0';
  }

  list_of_files->count++;
  return true;
}

static bool file_walk_dir(const char *dir_path,
                          char **list_of_allowed_extensions,
                          ListOfFiles *list_of_files,
                          char **list_of_names_to_ignore, bool strip_extension,
                          int max_depth) {
  DirIter *it = Platform_DirOpen(dir_path);
  if (!it) {
    log_warn("file walk cannot open directory name='%s'", dir_path);
    return false;
  }

  char entry_name[512];
  bool is_dir = false;
  size_t dl = strlen(dir_path);
  while (Platform_DirNext(it, entry_name, sizeof(entry_name), &is_dir)) {
    char full_path[MAX_PATH];
    size_t el = strlen(entry_name);
    if (dl + 1 + el + 1 > sizeof(full_path))
      continue;
    memcpy(full_path, dir_path, dl);
    full_path[dl] = TEXT_PATH_SEP;
    memcpy(full_path + dl + 1, entry_name, el + 1);

    if (is_dir) {
      if (!file_walk_ignored_dir(entry_name, list_of_names_to_ignore) &&
          (max_depth == 0 || max_depth > 1)) {
        file_walk_dir(full_path, list_of_allowed_extensions, list_of_files,
                      list_of_names_to_ignore, strip_extension,
                      max_depth > 0 ? max_depth - 1 : 0);
      }
      continue;
    }

    if (!file_walk_extension_allowed(entry_name, list_of_allowed_extensions))
      continue;

    if (!file_walk_push(list_of_files, full_path, entry_name,
                        strip_extension)) {
      Platform_DirClose(it);
      return false;
    }
  }

  Platform_DirClose(it);
  return true;
}

bool file_walk_all_files_from_dir(FileWalkAllFilesFromDir *argspec) {
  if (!argspec->dir_path || !argspec->list_of_files)
    return false;
  return file_walk_dir(argspec->dir_path, argspec->list_of_allowed_extensions,
                       argspec->list_of_files, argspec->list_of_names_to_ignore,
                       argspec->strip_extension, argspec->max_depth);
}

#include <sys/time.h>

bool hotkey_text_is_printable(const PopupKeyEvent *key) {
  if (!key || key->text_len <= 0)
    return false;
  for (int i = 0; i < key->text_len; i++) {
    unsigned char c = (unsigned char)key->text[i];
    if (c < 0x20 || c == 0x7F)
      return false;
  }
  return true;
}

bool hotkey_text_should_swallow(const PopupKeyEvent *key) {
  if (!key)
    return false;
  bool trigger_press = false;
  int pending_vk = 0;
  long pending_ms = 0;
  hotkey_pending_snapshot(&pending_vk, NULL, &pending_ms);
  if (pending_vk != 0 && key->text_len == 1) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long now = tv.tv_sec * 1000 + tv.tv_usec / 1000;
    if (now - pending_ms < 800) {
      unsigned char c = (unsigned char)key->text[0];
      int vkc = 0;
      if (c >= 'a' && c <= 'z')
        vkc = c - 'a' + 'A';
      else if (c >= 'A' && c <= 'Z')
        vkc = c;
      else if (c == ' ')
        vkc = VK_SPACE;
      else if (c == '[' || c == '{')
        vkc = VK_OEM_4;
      else if (c == ']' || c == '}')
        vkc = VK_OEM_6;
      else if (c == ';' || c == ':')
        vkc = VK_OEM_1;
      else if (c == '/' || c == '?')
        vkc = VK_OEM_2;
      if (vkc != 0 && vkc == pending_vk)
        trigger_press = true;
    }
    hotkey_pending_clear();
  }
  return !trigger_press && (key->ctrl);
}

bool string_contains(const char *haystack, const char *needle) {
  if (!haystack || !needle)
    return false;
  return strstr(haystack, needle) != NULL;
}

bool string_contains_ci(const char *haystack, const char *needle) {
  if (!haystack || !needle)
    return false;
  size_t nlen = strlen(needle);
  if (nlen == 0)
    return true;
  size_t hlen = strlen(haystack);
  for (size_t i = 0; i + nlen <= hlen; i++) {
    size_t k = 0;
    while (k < nlen && tolower((unsigned char)haystack[i + k]) ==
                           tolower((unsigned char)needle[k]))
      k++;
    if (k == nlen)
      return true;
  }
  return false;
}

bool string_starts_with_ci(const char *str, const char *prefix) {
  if (!str || !prefix)
    return false;
  size_t plen = strlen(prefix);
  size_t slen = strlen(str);
  if (plen > slen)
    return false;
  for (size_t i = 0; i < plen; i++) {
    if (tolower((unsigned char)str[i]) != tolower((unsigned char)prefix[i]))
      return false;
  }
  return true;
}

bool string_equals_ci(const char *a, const char *b) {
  if (!a || !b)
    return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
      return false;
    a++;
    b++;
  }
  return *a == *b;
}

void url_build_search_url(const char *engine, const char *query, char *out,
                          size_t cap) {
  if (!out || cap == 0)
    return;
  char encoded[2048];
  const char *src = query ? query : "";
  char *dst = encoded;
  char *end = encoded + sizeof(encoded) - 1;
  static const char hex[] = "0123456789ABCDEF";
  while (*src && dst < end) {
    unsigned char c = (unsigned char)*src;
    bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
                c == '~';
    if (keep) {
      *dst++ = (char)c;
    } else if (dst + 3 <= end) {
      *dst++ = '%';
      *dst++ = hex[(c >> 4) & 0xF];
      *dst++ = hex[c & 0xF];
    } else {
      break;
    }
    src++;
  }
  *dst = '\0';

  const char *templ = "https://duckduckgo.com/?q=%s";
  if (engine) {
    if (string_contains_ci(engine, "google"))
      templ = "https://www.google.com/search?q=%s";
    else if (string_contains_ci(engine, "duckduckgo"))
      templ = "https://duckduckgo.com/?q=%s";
    else if (string_contains_ci(engine, "bing"))
      templ = "https://www.bing.com/search?q=%s";
  }
  const char *pct = strstr(templ, "%s");
  if (pct) {
    int pre = (int)(pct - templ);
    snprintf(out, cap, "%.*s%s%s", pre, templ, encoded, pct + 2);
    return;
  }
  snprintf(out, cap, "%s", templ);
}

static void text_wrap_record(Pos *out, int maxout, int *count, int x, int y) {
  int i = (*count)++;
  if (out && i < maxout) {
    out[i].x = x;
    out[i].y = y;
  }
}

static int text_wrap_place_word(TextWrapMeasureFn measure, void *ctx,
                                const char *text, int ws, int we, int wx,
                                int rowtop, Pos *out, int maxout, int *count) {
  int i = ws;
  while (i < we) {
    int j = i + utf8_lead_len((unsigned char)text[i]);
    if (j > we)
      j = we;
    int px = wx + measure(ctx, text + ws, i - ws);
    for (int m = i; m < j; m++)
      text_wrap_record(out, maxout, count, px, rowtop);
    i = j;
  }
  return measure(ctx, text + ws, we - ws);
}

int text_wrap_layout(TextWrapLayout *argspec) {
  int count = 0;
  int len = (int)strlen(argspec->text);
  int avail = argspec->max_width < 40 ? 40 : argspec->max_width;
  int space_w = argspec->measure(argspec->ctx, " ", 1);
  int row = 0;
  int p = 0;
  int lw = 0;
  bool has = false;
  while (p < len) {
    if (argspec->text[p] == '\n') {
      text_wrap_record(argspec->out, argspec->maxout, &count, argspec->x0,
                       argspec->y0 + (row + 1) * argspec->line_height);
      row++;
      lw = 0;
      has = false;
      p++;
      continue;
    }
    int ws = p;
    while (ws < len && (argspec->text[ws] == ' ' || argspec->text[ws] == '\t'))
      ws++;
    for (int m = p; m < ws; m++)
      text_wrap_record(argspec->out, argspec->maxout, &count,
                       argspec->x0 + (has ? lw : 0),
                       argspec->y0 + row * argspec->line_height);
    if (ws >= len)
      break;
    if (argspec->text[ws] == '\n') {
      p = ws;
      continue;
    }
    int we = ws;
    while (we < len && argspec->text[we] != ' ' && argspec->text[we] != '\t' &&
           argspec->text[we] != '\n')
      we++;
    int ww = argspec->measure(argspec->ctx, argspec->text + ws, we - ws);
    int rowtop = argspec->y0 + row * argspec->line_height;
    if (ww > avail) {
      if (has) {
        row++;
        rowtop = argspec->y0 + row * argspec->line_height;
        lw = 0;
        has = false;
      }
      int c = ws;
      while (c < we) {
        int lo = 0, hi = we - c;
        while (lo < hi) {
          int mid = (lo + hi + 1) / 2;
          if (argspec->measure(argspec->ctx, argspec->text + c, mid) <= avail)
            lo = mid;
          else
            hi = mid - 1;
        }
        int n = lo;
        while (n > 0 && (((unsigned char)argspec->text[c + n] & 0xC0) == 0x80))
          n--;
        if (n <= 0) {
          n = utf8_lead_len((unsigned char)argspec->text[c]);
          if (n > we - c)
            n = we - c;
        }
        if (c + n >= we) {
          lw = text_wrap_place_word(argspec->measure, argspec->ctx,
                                    argspec->text, c, we, argspec->x0, rowtop,
                                    argspec->out, argspec->maxout, &count);
          has = true;
          c = we;
          break;
        }
        text_wrap_place_word(argspec->measure, argspec->ctx, argspec->text, c,
                             c + n, argspec->x0, rowtop, argspec->out,
                             argspec->maxout, &count);
        row++;
        rowtop = argspec->y0 + row * argspec->line_height;
        c += n;
      }
      p = we;
      continue;
    }
    int add = ww + (has ? space_w : 0);
    if (has && lw + add > avail) {
      row++;
      rowtop = argspec->y0 + row * argspec->line_height;
      lw = 0;
      has = false;
    }
    int wx = argspec->x0 + (has ? lw + space_w : 0);
    int pxw = text_wrap_place_word(argspec->measure, argspec->ctx,
                                   argspec->text, ws, we, wx, rowtop,
                                   argspec->out, argspec->maxout, &count);
    lw = has ? lw + space_w + pxw : pxw;
    has = true;
    p = we;
  }
  return count;
}

int utf8_lead_len(unsigned char c) {
  if (c < 0x80)
    return 1;
  if ((c & 0xE0) == 0xC0)
    return 2;
  if ((c & 0xF0) == 0xE0)
    return 3;
  if ((c & 0xF8) == 0xF0)
    return 4;
  return 1;
}

bool list_append(WindowList *list, const char *item) {
  if (!list || !item)
    return false;
  char *copy = strdup(item);
  if (!copy)
    return false;
  char **tmp =
      realloc(list->windows, (size_t)(list->count + 1) * sizeof(char *));
  if (!tmp) {
    free(copy);
    return false;
  }
  list->windows = tmp;
  list->windows[list->count++] = copy;
  return true;
}

bool window_list_allows(int window_count, bool whitelist, char *const *windows,
                        const char *title) {
  if (window_count == 0)
    return !whitelist;
  if (!whitelist) {
    for (int j = 0; j < window_count; j++) {
      if (windows[j] && windows[j][0] && string_contains_ci(title, windows[j]))
        return false;
    }
    return true;
  }
  if (!title)
    return false;
  for (int j = 0; j < window_count; j++) {
    if (windows[j] && windows[j][0] && string_contains_ci(title, windows[j]))
      return true;
  }
  return false;
}

const char *text_resolve(const char *text, char tmp[2]) {
  if (!text)
    return NULL;
  if ((uintptr_t)text < 256) {
    tmp[0] = (char)(uintptr_t)text;
    tmp[1] = '\0';
    return tmp;
  }
  return text;
}

bool capture_text(const char *text) {
  if (!search_index_current())
    return false;
  if (text[0])
    search_index_add_text(&(SearchIndexAddText){.idx = NULL,
                                                .text = text,
                                                .kind = SEARCH_KIND_TEXT,
                                                .widget_name = NULL,
                                                .value = NULL});
  return true;
}

int text_segment_width(const void *seg_ptr, int font_size) {
  const TextSegment *seg = (const TextSegment *)seg_ptr;
  if (!seg || !seg->text)
    return 0;
  return Platform_MeasureTextWidth(
      (MeasureTextWidth){.text = seg->text,
                         .len = (int)strlen(seg->text),
                         .font_size = font_size});
}

void wrapped_word_push(WrappedWordPush *argspec) {
  if (!argspec->len)
    return;
  if (*argspec->count >= *argspec->cap) {
    int nc = *argspec->cap ? *argspec->cap * 2 : 32;
    WrappedWord *grown =
        realloc(*argspec->words, (size_t)nc * sizeof(**argspec->words));
    if (!grown)
      return;
    *argspec->words = grown;
    *argspec->cap = nc;
  }
  WrappedWord *w = &(*argspec->words)[(*argspec->count)++];
  if (argspec->len >= sizeof(w->text))
    argspec->len = sizeof(w->text) - 1;
  memcpy(w->text, argspec->s, argspec->len);
  w->text[argspec->len] = '\0';
  w->color = argspec->color;
  w->width = Platform_MeasureTextWidth(
      (MeasureTextWidth){.text = w->text,
                         .len = (int)argspec->len,
                         .font_size = argspec->font_size});
  w->lead = argspec->lead;
  w->breaks = argspec->breaks;
  w->x = 0;
  w->line = 0;
}

int wrap_measure_thunk(void *ctx, const char *s, int n) {
  WrapCtx *c = (WrapCtx *)ctx;
  return Platform_MeasureTextWidth(
      (MeasureTextWidth){.text = s, .len = n, .font_size = c->font_size});
}

char *xstrdup_n(const char *s, size_t n) {
  char *out = (char *)malloc(n + 1);
  if (!out)
    return NULL;
  if (n)
    memcpy(out, s, n);
  out[n] = '\0';
  return out;
}

char *string_case_conv(const char *text, int mode) {
  if (!text)
    return NULL;
  size_t n = strlen(text);
  char *out = (char *)malloc(n * 2 + 1);
  if (!out)
    return NULL;
  size_t j = 0;
  bool new_word = true;
  bool first = true;
  for (size_t i = 0; i < n; i++) {
    char c = text[i];
    bool is_upper = (c >= 'A' && c <= 'Z');
    bool is_lower = (c >= 'a' && c <= 'z');
    bool is_digit = (c >= '0' && c <= '9');
    if (is_upper || is_lower || is_digit) {
      if (mode == 0) {
        if (is_upper && !new_word && j > 0 && out[j - 1] != '_')
          out[j++] = '_';
        out[j++] = is_upper ? (char)(c - 'A' + 'a') : c;
        new_word = false;
      } else {
        if (new_word) {
          if (mode == 2 && first)
            out[j++] = is_upper ? (char)(c - 'A' + 'a') : c;
          else
            out[j++] = is_lower ? (char)(c - 'a' + 'A') : c;
          first = false;
        } else {
          out[j++] = c;
        }
        new_word = false;
      }
    } else {
      if (mode == 0) {
        if (j > 0 && out[j - 1] != '_')
          out[j++] = '_';
      }
      new_word = true;
    }
  }
  if (mode == 0 && j > 0 && out[j - 1] == '_')
    j--;
  out[j] = '\0';
  return out;
}
