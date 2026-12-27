#define NOB_IMPLEMENTATION
#define NOB_EXPERIMENTAL_DELETE_OLD
#include "nob.h"
#include "include/core/types/color.h"
#include "include/config_defs.h"

#define SRC_FOLDER "src"
#define BUILD_FOLDER "build"

#define CC_COMMON_FLAGS                                                        \
  "-std=gnu17", "-DCOBJMACROS", "-I", "include", "-I", "include/deps/lua",     \
      "-I", "build", "-MMD", "-MP", "-Wall", "-Wextra", "-Wshadow",            \
      "-Wmissing-prototypes", "-Wstrict-prototypes", "-Wformat=2", "-Wundef",  \
      "-Wvla", "-Wno-override-init"

#if defined(_WIN32)
#define CC_FLAGS CC_COMMON_FLAGS
#define LINK_FLAGS                                                             \
  "-lcomctl32", "-lgdiplus", "-lgdi32", "-lshlwapi", "-lshell32", "-lwinmm",   \
      "-lole32", "-luuid", "-lmsimg32", "-ldwmapi", "-lpsapi", "-lcrypt32",    \
      "-lcomdlg32", "-ladvapi32", "-ldxva2", "-luser32", "-lwinhttp",          \
      "-Lbuild/winlibs", "-liphlpapi"
#elif defined(__APPLE__)
#define CC_FLAGS CC_COMMON_FLAGS
#define APPLE_LINK_FLAGS                                                       \
  "-lm", "-ldl", "-Wl,-export_dynamic", "-framework", "Cocoa", "-framework",   \
      "CoreGraphics"
#define LINK_FLAGS APPLE_LINK_FLAGS, "-Wl,-undefined,dynamic_lookup"
#define PKG_CFLAGS_PKGS_STR "libcurl"
#define PKG_LIBS_PKGS_STR " libcurl"
#else
#define CC_FLAGS CC_COMMON_FLAGS, "-Wformat", "-Wno-error=format-security"
#define LINK_FLAGS "-lm", "-ldl", "-Wl,--export-dynamic"
#define PKG_CFLAGS_PKGS_STR                                                    \
  "libcurl x11 xft fontconfig freetype2 gio-unix-2.0 xext xrandr xrender "     \
  "xtst xi"
#define PKG_LIBS_PKGS_STR                                                      \
  " libcurl x11 xft fontconfig xext xrandr xrender xtst xi gio-2.0 "           \
  "gobject-2.0"
#endif

#define WIN_CC_FLAGS                                                           \
  "-std=gnu17", "-DCOBJMACROS", "-DWINVER=0x0601", "-D_WIN32_WINNT=0x0601",    \
      "-I", "include", "-I", "include/deps/lua", "-I", "build", "-MMD", "-MP", \
      "-Wall", "-Wextra", "-Wno-sign-compare", "-Wno-unused-parameter",        \
      "-Wno-override-init"

#define WIN_LINK_FLAGS                                                         \
  "-static", "-lcomctl32", "-lgdiplus", "-lgdi32", "-lshlwapi", "-lshell32",   \
      "-lwinmm", "-lole32", "-luuid", "-lmsimg32", "-ldwmapi", "-lpsapi",      \
      "-lcrypt32", "-lcomdlg32", "-ladvapi32", "-ldxva2", "-luser32",          \
      "-lwinhttp", "-Lbuild/winlibs", "-liphlpapi"

#define CROSS_CC "x86_64-w64-mingw32-gcc"

#define SDK_CC_FLAGS                                                           \
  "-std=gnu17", "-DCOBJMACROS", "-MMD", "-MP", "-Wall", "-Wextra",             \
      "-Wno-unused-parameter", "-Wno-override-init"
#define WIN_SDK_FLAGS                                                          \
  "-std=gnu17", "-DCOBJMACROS", "-DWINVER=0x0601", "-D_WIN32_WINNT=0x0601",    \
      "-I", "build", "-MMD", "-MP", "-Wall", "-Wextra", "-Wno-sign-compare",   \
      "-Wno-unused-parameter", "-Wno-override-init"

#define WIN_FEATURE_LINK_FLAGS                                                 \
  "-luser32", "-lgdi32", "-lgdiplus", "-lole32", "-ladvapi32", "-lshell32"

static const char *cross_sysroot = NULL;

static void discover_cross_sysroot(void) {
  if (cross_sysroot)
    return;

  const char *over = getenv("SKALD_MINGW_SYSROOT");
  if (over && over[0]) {
    cross_sysroot = strdup(over);
    return;
  }

  const char *probe_path = "build/mingw_sysroot.txt";
  Nob_Cmd cmd = {0};
  nob_cmd_append(&cmd, CROSS_CC, "-print-sysroot");
  if (nob_cmd_run(&cmd, .stdout_path = probe_path)) {
    Nob_String_Builder sb = {0};
    if (nob_read_entire_file(probe_path, &sb)) {
      size_t n = sb.count;
      while (n > 0 && (sb.items[n - 1] == '\n' || sb.items[n - 1] == '\r' ||
                       sb.items[n - 1] == ' ' || sb.items[n - 1] == '\t'))
        --n;
      if (n > 1 || (n == 1 && sb.items[0] != '/')) {
        char *root = (char *)malloc(n + 1);
        if (root) {
          memcpy(root, sb.items, n);
          root[n] = '\0';
          cross_sysroot = root;
        }
      }
      nob_sb_free(sb);
    }
  }
  remove(probe_path);

  if (!cross_sysroot)
    cross_sysroot = "";
  nob_log(NOB_INFO, "MinGW sysroot: %s",
          cross_sysroot[0] ? cross_sysroot : "(compiler default)");
}

static void append_cross_sysroot_include(Nob_Cmd *cmd) {
  discover_cross_sysroot();
  if (cross_sysroot[0])
    nob_cmd_append(cmd, "-I", nob_temp_sprintf("%s/include", cross_sysroot));
}

static bool sanitize = false;
static bool tsan = false;
static const char *sanitize_cc = NULL;
static const char *sanitize_bin = NULL;

static const char *find_in_path(const char *name) {
  const char *path = getenv("PATH");
  if (!path)
    return NULL;
#if defined(_WIN32)
  const char sep = ';';
#else
  const char sep = ':';
#endif
  static char candidate[2048];
  size_t name_len = strlen(name);
  for (const char *p = path;;) {
    const char *end = strchr(p, sep);
    size_t n = end ? (size_t)(end - p) : strlen(p);
    if (n > 0 && n + name_len + 2 <= sizeof(candidate)) {
      snprintf(candidate, sizeof(candidate), "%.*s/%s", (int)n, p, name);
      if (nob_file_exists(candidate))
        return candidate;
    }
    if (!end)
      break;
    p = end + 1;
  }
  return NULL;
}

static void pick_sanitize_cc(void) {
  const char *over = getenv("SKALD_SANITIZE_CC");
  if (over && over[0]) {
    sanitize_cc = over;
  } else {
#if defined(_WIN32)
    sanitize_cc = find_in_path("clang.exe");
    if (!sanitize_cc)
      sanitize_cc = find_in_path("clang");
    if (!sanitize_cc)
      sanitize_cc = "clang.exe";
#else
    sanitize_cc = find_in_path("clang");
    if (!sanitize_cc)
      sanitize_cc = "clang";
#endif
  }
  const char *slash = strrchr(sanitize_cc, '/');
  if (!slash)
    slash = strrchr(sanitize_cc, '\\');
  static char bin[2048];
  if (slash) {
    size_t n = (size_t)(slash - sanitize_cc);
    if (n >= sizeof(bin))
      n = sizeof(bin) - 1;
    memcpy(bin, sanitize_cc, n);
    bin[n] = '\0';
    sanitize_bin = bin;
  } else {
    sanitize_bin = ".";
  }
  nob_log(NOB_INFO, "sanitizer CC: %s (runtime dir %s)", sanitize_cc,
          sanitize_bin);
}

static void append_cc(Nob_Cmd *cmd) {
  if (sanitize)
    return (void)nob_cmd_append(cmd, sanitize_cc);
  nob_cc(cmd);
}

static void append_san_flags(Nob_Cmd *cmd) {
  if (!sanitize)
    return;
  nob_cmd_append(cmd, "-fno-omit-frame-pointer");
  if (tsan)
    nob_cmd_append(cmd, "-fsanitize=thread");
  else
    nob_cmd_append(cmd, "-fsanitize=address,undefined");
}

static bool target_win32 = false;
static bool want_wayland = false;
static const char *obj_dir = BUILD_FOLDER "/obj";
static bool release = false;
static bool werror = false;
static bool static_deps = true;
static const char *sdk_dir = BUILD_FOLDER "/sdk";
static const char *features_dir = BUILD_FOLDER "/features";
static const char *main_implib = BUILD_FOLDER "/main.lib.a";

static bool wayland_session_active(void) {
  if (target_win32)
    return false;
#if !defined(_WIN32)
  return want_wayland || getenv("WAYLAND_DISPLAY") != NULL;
#else
  return false;
#endif
}

static Nob_File_Paths sources = {0};
static Nob_File_Paths feature_sources = {0};
static Nob_File_Paths test_sources = {0};
static Nob_File_Paths gen_header_paths = {0};

static void write_gen_stamp(const char *path) {
  FILE *f = fopen(path, "wb");
  if (f) {
    fputc('\n', f);
    fclose(f);
  }
}

typedef struct {
  char key[384];
  char value[384];
} SettingDefault;

#define SETTING_DEFAULT_MAX 1024
static SettingDefault g_setting_defaults[SETTING_DEFAULT_MAX];
static size_t g_setting_default_count;

static bool setting_default_extract(const char *p, const char *marker,
                                    char *out, size_t cap) {
  const char *at = strstr(p, marker);
  if (!at)
    return false;
  at += strlen(marker);
  while (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r')
    at++;
  if (*at == '=') {
    at++;
    while (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r')
      at++;
  }
  if (*at != '"')
    return false;
  at++;
  size_t n = 0;
  while (*at && *at != '"') {
    if (*at == '\\' && at[1]) {
      at++;
      char c = 0;
      if (*at == 'n')
        c = '\n';
      else if (*at == 't')
        c = '\t';
      else if (*at == 'r')
        c = '\r';
      else if (*at == '"')
        c = '"';
      else if (*at == '\\')
        c = '\\';
      else
        c = *at;
      if (n + 1 >= cap)
        return false;
      out[n++] = c;
      at++;
      continue;
    }
    if (n + 1 >= cap)
      return false;
    out[n++] = *at;
    at++;
  }
  if (*at != '"')
    return false;
  out[n] = '\0';
  return n > 0;
}

static void setting_default_add(const char *key, const char *value) {
  for (size_t i = 0; i < g_setting_default_count; i++)
    if (strcmp(g_setting_defaults[i].key, key) == 0)
      return;
  if (g_setting_default_count >= SETTING_DEFAULT_MAX)
    return;
  SettingDefault *d = &g_setting_defaults[g_setting_default_count++];
  snprintf(d->key, sizeof(d->key), "%s", key);
  snprintf(d->value, sizeof(d->value), "%s", value);
}

static bool gen_defaults_walk(Nob_Walk_Entry entry) {
  if (entry.type != NOB_FILE_REGULAR)
    return true;
  Nob_String_View path = nob_sv_from_cstr(entry.path);
  if (!nob_sv_ends_with_cstr(path, ".c"))
    return true;
  char *data = NULL;
  FILE *f = fopen(entry.path, "rb");
  if (!f)
    return true;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return true;
  }
  long sz = ftell(f);
  if (sz < 0) {
    fclose(f);
    return true;
  }
  rewind(f);
  data = (char *)malloc((size_t)sz + 1);
  if (!data) {
    fclose(f);
    return true;
  }
  size_t rd = fread(data, 1, (size_t)sz, f);
  fclose(f);
  data[rd] = '\0';
  const char *p = data;
  while ((p = strstr(p, ".key")) != NULL) {
    char key[384] = {0};
    char value[384] = {0};
    if (!setting_default_extract(p, ".key", key, sizeof(key))) {
      p += 4;
      continue;
    }
    char window[2048];
    snprintf(window, sizeof(window), "%s", p);
    if (!setting_default_extract(window, ".default_value", value,
                                 sizeof(value))) {
      p += 4;
      continue;
    }
    setting_default_add(key, value);
    p += 4;
  }
  free(data);
  return true;
}

static void c_quote(const char *src, char *out, size_t cap) {
  size_t o = 0;
  if (!cap)
    return;
  out[o++] = '"';
  for (const char *p = src ? src : ""; *p && o + 2 < cap; p++) {
    if (*p == '"' || *p == '\\') {
      out[o++] = '\\';
      out[o++] = *p;
    } else if (*p == '\n') {
      out[o++] = '\\';
      out[o++] = 'n';
    } else if (*p == '\t') {
      out[o++] = '\\';
      out[o++] = 't';
    } else {
      out[o++] = *p;
    }
  }
  if (o + 1 < cap)
    out[o++] = '"';
  out[o] = '\0';
}

static bool generate_setting_defaults(void) {
  g_setting_default_count = 0;
  if (!nob_walk_dir("features", gen_defaults_walk))
    return false;
  const char *path = BUILD_FOLDER "/gen_setting_defaults.h";
  const char *tmp = BUILD_FOLDER "/gen_setting_defaults.h.tmp";
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return false;
  fprintf(f,
          "#ifndef GEN_SETTING_DEFAULTS_H\n#define GEN_SETTING_DEFAULTS_H\n\n");
  fprintf(f, "typedef struct { const char *key; const char *value; } "
             "SettingDefault;\n\n");
  fprintf(f, "static const SettingDefault SETTING_DEFAULTS[] = {\n");
  for (size_t i = 0; i < g_setting_default_count; i++) {
    char k[1024], v[1024];
    c_quote(g_setting_defaults[i].key, k, sizeof(k));
    c_quote(g_setting_defaults[i].value, v, sizeof(v));
    fprintf(f, "  {%s, %s},\n", k, v);
  }
  fprintf(f, "};\n#define SETTING_DEFAULT_COUNT %zu\n\n#endif\n",
          g_setting_default_count);
  if (fclose(f) != 0) {
    remove(tmp);
    return false;
  }
  bool same = false;
  FILE *a = fopen(path, "rb");
  FILE *b = fopen(tmp, "rb");
  if (a && b && fseek(a, 0, SEEK_END) == 0 && fseek(b, 0, SEEK_END) == 0) {
    long asz = ftell(a), bsz = ftell(b);
    if (asz == bsz) {
      rewind(a);
      rewind(b);
      char *ab = (char *)malloc((size_t)asz ? (size_t)asz : 1);
      char *bb = (char *)malloc((size_t)bsz ? (size_t)bsz : 1);
      if (ab && bb && fread(ab, 1, (size_t)asz, a) == (size_t)asz &&
          fread(bb, 1, (size_t)bsz, b) == (size_t)bsz)
        same = memcmp(ab, bb, (size_t)asz) == 0;
      free(ab);
      free(bb);
    }
  }
  if (a)
    fclose(a);
  if (b)
    fclose(b);
  if (same) {
    remove(tmp);
    return true;
  }
  if (rename(tmp, path) != 0) {
    remove(tmp);
    return false;
  }
  return true;
}

static bool collect_gen_header(Nob_Walk_Entry entry) {
  if (entry.type == NOB_FILE_REGULAR) {
    Nob_String_View path = nob_sv_from_cstr(entry.path);
    if (nob_sv_ends_with_cstr(path, ".h") &&
        !nob_sv_ends_with_cstr(path, "skapi_lua_generated.h"))
      nob_da_append(&gen_header_paths, strdup(entry.path));
  }
  return true;
}

static bool collect_source(Nob_Walk_Entry entry) {
  if (entry.type == NOB_FILE_REGULAR) {
    Nob_String_View path = nob_sv_from_cstr(entry.path);
    if (nob_sv_ends_with_cstr(path, ".c")) {
      if (nob_sv_starts_with(path, nob_sv_from_cstr("tests/")) ||
          nob_sv_starts_with(path, nob_sv_from_cstr("tests\\"))) {
        const char *base = nob_path_name(path.data);
        if (strncmp(base, "test_", 5) == 0)
          nob_da_append(&test_sources, strdup(path.data));
        return true;
      }
      if (target_win32) {
        if (nob_sv_ends_with_cstr(path, "_x11.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_macos.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_wayland.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "wm.c"))
          return true;
      } else {
#if defined(_WIN32)
        if (nob_sv_ends_with_cstr(path, "_x11.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "wm.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_macos.c"))
          return true;
#elif defined(__APPLE__)
        if (nob_sv_ends_with_cstr(path, "_win32.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_x11.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_wayland.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "wm.c"))
          return true;
#else
        if (nob_sv_ends_with_cstr(path, "_win32.c"))
          return true;
        if (nob_sv_ends_with_cstr(path, "_macos.c"))
          return true;
#endif
        if (!wayland_session_active())
          if (nob_sv_ends_with_cstr(path, "_wayland.c"))
            return true;
      }
      bool is_feature = false;
      if (nob_sv_starts_with(path, nob_sv_from_cstr("features/")) ||
          nob_sv_starts_with(path, nob_sv_from_cstr("features\\"))) {
        is_feature = true;
      }
      if (is_feature) {
        nob_da_append(&feature_sources, strdup(path.data));
      } else {
        nob_da_append(&sources, strdup(path.data));
      }
    }
  }
  return true;
}

static const char *feature_ext(void) {
  if (target_win32)
    return ".dll";
#if defined(_WIN32)
  return ".dll";
#elif defined(__APPLE__)
  return ".dylib";
#else
  return ".so";
#endif
}

static const char *feature_base(const char *src) {
  const char *base = nob_path_name(src);
  size_t len = strlen(base);
  char *no_ext = malloc(len + 1);
  strcpy(no_ext, base);
  char *dot = strrchr(no_ext, '.');
  if (dot)
    *dot = '\0';
  const char *result = nob_temp_sprintf("%s/%s", features_dir, no_ext);
  free(no_ext);
  return result;
}

static const char *feature_so_path(const char *src) {
  return nob_temp_sprintf("%s%s", feature_base(src), feature_ext());
}

static const char *feature_dep_path(const char *src) {
  char *flat = nob_temp_strdup(src);
  for (char *p = flat; *p; p++)
    if (*p == '/' || *p == '\\')
      *p = '_';
  const char *result = nob_temp_sprintf("%s/%s.d", obj_dir, flat);
  return result;
}

static const char *release_features[] = {
    "control_center", "settings", "clipboard_history", "window_management"};

static bool release_feature_wanted(const char *src) {
  const char *base = nob_path_name(src);
  for (size_t i = 0; i < sizeof(release_features) / sizeof(release_features[0]);
       i++) {
    size_t n = strlen(release_features[i]);
    if (strncmp(base, release_features[i], n) == 0 && base[n] == '.')
      return true;
  }
  return false;
}

static const char *obj_file_path(const char *src, const char *ext) {
  char *flat = nob_temp_strdup(src);
  for (char *p = flat; *p; p++)
    if (*p == '/' || *p == '\\')
      *p = '_';
  const char *suffix =
      target_win32 ? "" : (wayland_session_active() ? ".wl" : ".x11");
  return nob_temp_sprintf("%s/%s%s%s", obj_dir, flat, suffix, ext);
}

static const char *obj_path(const char *src) {
  return obj_file_path(src, ".o");
}

static const char *dep_path(const char *src) {
  return obj_file_path(src, ".d");
}

static const char *err_path(const char *src) {
  return obj_file_path(src, ".err");
}

#if !defined(_WIN32)
static Nob_File_Paths dep_cflags = {0};
static Nob_File_Paths dep_ldflags = {0};

static void append_ws_split(Nob_File_Paths *da, const char *s) {
  if (!s)
    return;
  char *buf = strdup(s);
  if (!buf)
    return;
  char *p = buf;
  while (*p) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
      p++;
    if (!*p)
      break;
    const char *start = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r')
      p++;
    if (*p)
      *p++ = '\0';
    nob_da_append(da, nob_temp_strdup(start));
  }
  free(buf);
}

static char *run_capture(const char *cmdline) {
  FILE *f = popen(cmdline, "r");
  if (!f)
    return NULL;
  static char *out = NULL;
  static size_t cap = 0;
  if (!out) {
    cap = 16384;
    out = malloc(cap);
    if (!out) {
      pclose(f);
      return NULL;
    }
  }
  size_t len = 0;
  for (;;) {
    if (len + 1 >= cap) {
      size_t ncap = cap * 2;
      char *nout = realloc(out, ncap);
      if (!nout) {
        pclose(f);
        return NULL;
      }
      out = nout;
      cap = ncap;
    }
    size_t n = fread(out + len, 1, cap - len - 1, f);
    len += n;
    if (n == 0)
      break;
  }
  out[len] = '\0';
  pclose(f);
  return out;
}

static void discover_dep_flags(void) {
#if defined(__APPLE__)
  return;
#else
  if (target_win32)
    return;
  char cmdline[512];
  snprintf(cmdline, sizeof(cmdline), "pkg-config --cflags %s 2>/dev/null",
           PKG_CFLAGS_PKGS_STR);
  const char *cflags = run_capture(cmdline);
  if (cflags && cflags[0]) {
    append_ws_split(&dep_cflags, cflags);
  } else {
    const char *fb[] = {
        "-I/usr/include/freetype2",
        "-I/usr/include/gio-unix-2.0",
        "-I/usr/include/X11",
    };
    for (size_t i = 0; i < sizeof(fb) / sizeof(fb[0]); i++)
      nob_da_append(&dep_cflags, nob_temp_strdup(fb[i]));
  }
  snprintf(cmdline, sizeof(cmdline), "pkg-config %s --libs %s 2>/dev/null",
           static_deps ? "--static" : "", PKG_LIBS_PKGS_STR);
  const char *ldflags = run_capture(cmdline);
  if (ldflags && ldflags[0]) {
    append_ws_split(&dep_ldflags, ldflags);
    for (size_t i = 0; i < dep_ldflags.count; ++i) {
      const char *it = dep_ldflags.items[i];
      if (strncmp(it, "-L", 2) == 0 && it[2]) {
        char rpath[512];
        snprintf(rpath, sizeof(rpath), "-Wl,-rpath,%s", it + 2);
        nob_da_append(&dep_ldflags, nob_temp_strdup(rpath));
      }
    }
  } else {
    const char *fb[] = {
        "-lX11",  "-lXft",  "-lfontconfig", "-lXrender",     "-lXrandr",
        "-lXext", "-lXtst", "-lgio-2.0",    "-lgobject-2.0",
    };
    for (size_t i = 0; i < sizeof(fb) / sizeof(fb[0]); i++)
      nob_da_append(&dep_ldflags, nob_temp_strdup(fb[i]));
  }
#endif
}

static void append_dep_cflags(Nob_Cmd *cmd) {
  for (size_t i = 0; i < dep_cflags.count; ++i)
    nob_cmd_append(cmd, dep_cflags.items[i]);
}

static void append_bundled_sqlite_ldflags(Nob_Cmd *cmd) {
#if defined(_WIN32)
  (void)cmd;
#elif defined(__APPLE__)
  nob_cmd_append(cmd, "-Llibs/macos", "-lsqlite3");
#else
  if (target_win32) {
    nob_cmd_append(cmd, "libs/win64/sqlite3.dll");
  } else {
    nob_cmd_append(cmd, "-Llibs/linux-x86_64",
                   "-Wl,-rpath,$ORIGIN/../libs/linux-x86_64", "-lsqlite3");
  }
#endif
}

static void append_dep_ldflags(Nob_Cmd *cmd) {
#if defined(__APPLE__)
  (void)cmd;
  return;
#endif
  if (static_deps)
    nob_cmd_append(cmd, "-Wl,-Bstatic");
  for (size_t i = 0; i < dep_ldflags.count; ++i) {
    if (strcmp(dep_ldflags.items[i], "-lm") == 0 ||
        strcmp(dep_ldflags.items[i], "-ldl") == 0 ||
        strcmp(dep_ldflags.items[i], "-lpthread") == 0 ||
        strcmp(dep_ldflags.items[i], "-lrt") == 0)
      continue;
    nob_cmd_append(cmd, dep_ldflags.items[i]);
  }
  if (static_deps)
    nob_cmd_append(cmd, "-Wl,-Bdynamic");
  append_bundled_sqlite_ldflags(cmd);
}
#else
static void append_dep_cflags(Nob_Cmd *cmd) { (void)cmd; }

static void append_dep_ldflags(Nob_Cmd *cmd) { (void)cmd; }
#endif


static const char *client_transport_src(void) {
#if defined(_WIN32)
  return "client/ipc_client_win32.c";
#elif defined(__APPLE__)
  return "client/ipc_client_macos.c";
#else
  return target_win32 ? "client/ipc_client_win32.c"
                      : "client/ipc_client_x11.c";
#endif
}

static bool build_client_lib(void) {
  const char *srcs[] = {"client/client.c",
                        "src/ipc/ipc_proto.c",
                        client_transport_src(),
                        "build/gen/ipc_client_generated.c"};
  const char *objs[] = {"build/obj/ipc_client_main.c.o",
                        "build/obj/ipc_client_proto.c.o",
                        "build/obj/ipc_client_transport.c.o",
                        "build/obj/ipc_client_generated.c.o"};
  if (!nob_mkdir_if_not_exists("build/obj"))
    return false;
  for (int i = 0; i < 4; i++) {
    Nob_Cmd cmd = {0};
    if (target_win32) {
      nob_cmd_append(&cmd, CROSS_CC, "-std=gnu17", "-DCOBJMACROS", "-I",
                     "include", "-I", "client", "-I", "build", "-I", sdk_dir,
                     "-c", srcs[i], "-o", objs[i], "-Os",
                     "-ffunction-sections", "-fdata-sections");
    } else {
      append_cc(&cmd);
      nob_cmd_append(&cmd, "-std=gnu17", "-DCOBJMACROS", "-I", "include",
                     "-I", "client", "-I", "build", "-I", sdk_dir, "-c",
                     srcs[i], "-o", objs[i], "-Os", "-ffunction-sections",
                     "-fdata-sections");
#if !defined(_WIN32)
      nob_cmd_append(&cmd, "-fPIC");
#endif
    }
    if (!nob_cmd_run(&cmd))
      return false;
  }
  if (nob_file_exists("build/libskald_client.a"))
    nob_delete_file("build/libskald_client.a");
  Nob_Cmd ar = {0};
  if (target_win32)
    nob_cmd_append(&ar, "x86_64-w64-mingw32-ar", "rcs",
                   "build/libskald_client.a", objs[0], objs[1], objs[2],
                   objs[3]);
  else
    nob_cmd_append(&ar, "ar", "rcs", "build/libskald_client.a", objs[0],
                   objs[1], objs[2], objs[3]);
  if (!nob_cmd_run(&ar))
    return false;
  const char *shared = nob_temp_sprintf("build/libskald_client%s", feature_ext());
  Nob_Cmd so = {0};
  if (target_win32) {
    nob_cmd_append(&so, CROSS_CC, "-shared", "-o", shared, objs[0], objs[1],
                   objs[2], objs[3]);
  } else {
    append_cc(&so);
#if defined(__APPLE__)
    nob_cmd_append(&so, "-dynamiclib", "-o", shared, objs[0], objs[1],
                   objs[2], objs[3]);
#else
    nob_cmd_append(&so, "-shared", "-o", shared, objs[0], objs[1], objs[2],
                   objs[3]);
#endif
  }
  if (!nob_cmd_run(&so))
    return false;
  return true;
}

static bool install_skald(const char *output) {
  const char *root = getenv("DESTDIR");
  const char *prefix = getenv("PREFIX");
  char bindir[512], incdir[512], libdir[512];
  snprintf(bindir, sizeof(bindir), "%s%s/bin", root ? root : "",
           prefix ? prefix : "/usr/local");
  snprintf(incdir, sizeof(incdir), "%s%s/include", root ? root : "",
           prefix ? prefix : "/usr/local");
  snprintf(libdir, sizeof(libdir), "%s%s/lib", root ? root : "",
           prefix ? prefix : "/usr/local");
  char pfxdir[512];
  snprintf(pfxdir, sizeof(pfxdir), "%s%s", root ? root : "",
           prefix ? prefix : "/usr/local");
  for (size_t i = 1; pfxdir[i]; i++) {
    if (pfxdir[i] != '/')
      continue;
    char partial[512];
    snprintf(partial, sizeof(partial), "%.*s", (int)i, pfxdir);
    if (!nob_mkdir_if_not_exists(partial))
      return false;
  }
  if (!nob_mkdir_if_not_exists(pfxdir))
    return false;
  if (!nob_mkdir_if_not_exists(bindir))
    return false;
  if (!nob_mkdir_if_not_exists(incdir))
    return false;
  if (!nob_mkdir_if_not_exists(libdir))
    return false;
  const char *exe_name = target_win32 ? "skald.exe" : "skald";
  if (!nob_file_exists(output) ||
      !nob_copy_file(output, nob_temp_sprintf("%s/%s", bindir, exe_name)))
    return false;
  const char *sdk_header = nob_temp_sprintf("%s/skald.h", sdk_dir);
  if (!nob_file_exists(sdk_header) ||
      !nob_copy_file(sdk_header, nob_temp_sprintf("%s/skald.h", incdir)))
    return false;
  if (!nob_copy_file("build/libskald_client.a",
                     nob_temp_sprintf("%s/libskald_client.a", libdir)))
    return false;
  const char *shared_ext = feature_ext();
  const char *shared_src =
      nob_temp_sprintf("build/libskald_client%s", shared_ext);
  if (nob_file_exists(shared_src) &&
      !nob_copy_file(shared_src,
                     nob_temp_sprintf("%s/libskald_client%s", libdir,
                                      shared_ext)))
    return false;
  if (strcmp(shared_ext, ".dll") == 0 &&
      nob_file_exists("build/libskald_client.dll.a") &&
      !nob_copy_file("build/libskald_client.dll.a",
                     nob_temp_sprintf("%s/libskald_client.dll.a", libdir)))
    return false;
  if (!root) {
    const char *pv = prefix ? prefix : "/usr/local";
    if (strcmp(pv, "/usr") == 0 || strcmp(pv, "/usr/local") == 0) {
      Nob_Cmd ld = {0};
      nob_cmd_append(&ld, "ldconfig");
      (void)nob_cmd_run(&ld);
    }
  }
  return true;
}

static void append_wayland_session_flags(Nob_Cmd *cmd) {
#if !defined(_WIN32)
  if (wayland_session_active())
    nob_cmd_append(cmd, "-DSKALD_WAYLAND_SESSION");
#else
  (void)cmd;
#endif
}

static void nob_write_json_string(FILE *f, const char *s);

static void write_compile_commands_entry(FILE *f, const char *cwd,
                                         const char *src, const char *output,
                                         Nob_Cmd *cmd, bool first) {
  if (!first)
    fprintf(f, ",\n");
  nob_cmd_append(cmd, "-o", output);

  fprintf(f, "  {\n");
  fprintf(f, "    \"directory\": ");
  nob_write_json_string(f, cwd);
  fprintf(f, ",\n    \"file\": ");
  nob_write_json_string(f, src);
  fprintf(f, ",\n    \"arguments\": [\n");
  for (size_t j = 0; j < cmd->count; ++j) {
    fprintf(f, "      ");
    nob_write_json_string(f, cmd->items[j]);
    fprintf(f, "%s\n", j + 1 < cmd->count ? "," : "");
  }
  fprintf(f, "    ],\n    \"output\": ");
  nob_write_json_string(f, output);
  fprintf(f, "\n  }");
}

static bool write_compile_commands(void) {
  if (target_win32)
    return true;

  const char *cwd = nob_get_current_dir_temp();
  if (!cwd)
    return false;

  FILE *f = fopen("compile_commands.json", "w");
  if (!f)
    return false;

  fprintf(f, "[\n");
  bool first = true;

  for (size_t i = 0; i < sources.count; ++i) {
    const char *src = sources.items[i];
    Nob_Cmd cmd = {0};
    append_cc(&cmd);
    append_wayland_session_flags(&cmd);
    nob_cmd_append(&cmd, CC_FLAGS, "-c", src);
    if (release)
      nob_cmd_append(&cmd, "-O3");
    else
      nob_cmd_append(&cmd, "-ggdb");
    append_dep_cflags(&cmd);
    append_san_flags(&cmd);
    write_compile_commands_entry(f, cwd, src, obj_path(src), &cmd, first);
    first = false;
    nob_cmd_free(cmd);
  }

  for (size_t i = 0; i < feature_sources.count; ++i) {
    const char *src = feature_sources.items[i];
    Nob_Cmd cmd = {0};
    append_cc(&cmd);
    append_san_flags(&cmd);
#if defined(_WIN32)
    nob_cmd_append(&cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-shared", src,
                   main_implib, "-MF", feature_dep_path(src),
                   WIN_FEATURE_LINK_FLAGS);
#else
#if defined(__APPLE__)
    nob_cmd_append(&cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-dynamiclib", src, "-MF",
                   feature_dep_path(src));
    append_dep_cflags(&cmd);
    nob_cmd_append(&cmd, "-Wl,-undefined,dynamic_lookup");
#else
    nob_cmd_append(&cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-fPIC", "-shared", src,
                   "-MF", feature_dep_path(src));
    append_dep_cflags(&cmd);
    nob_cmd_append(&cmd, "-lX11");
#endif
#endif
    if (release)
      nob_cmd_append(&cmd, "-O3");
    else
      nob_cmd_append(&cmd, "-ggdb");
    write_compile_commands_entry(f, cwd, src, feature_so_path(src), &cmd,
                                 first);
    first = false;
    nob_cmd_free(cmd);
  }

  const char *test_build_folder = "build/tests";
  for (size_t i = 0; i < test_sources.count; ++i) {
    const char *src = test_sources.items[i];
    const char *base = nob_path_name(src);
    char name[128];
    snprintf(name, sizeof(name), "%s", base);
    char *dot = strrchr(name, '.');
    if (dot)
      *dot = '\0';
    const char *test_obj = nob_temp_sprintf("%s/%s.o", test_build_folder, name);
    Nob_Cmd cmd = {0};
    append_cc(&cmd);
    nob_cmd_append(
        &cmd, "-I", "include", "-I", "tests", "-Wall", "-MMD", "-MP", "-MF",
        nob_temp_sprintf("%s/%s.d", test_build_folder, name), "-c", src,
        nob_temp_sprintf("-DTEST_BUILD_DIR=\"%s\"", test_build_folder));
    append_san_flags(&cmd);
    append_dep_cflags(&cmd);
    write_compile_commands_entry(f, cwd, src, test_obj, &cmd, first);
    first = false;
    nob_cmd_free(cmd);
  }

  if (nob_file_exists("tools/gen_skapi_lua.c")) {
    const char *src = "tools/gen_skapi_lua.c";
    const char *gen_bin = BUILD_FOLDER "/gen_skapi_lua";
    Nob_Cmd cmd = {0};
    append_cc(&cmd);
    nob_cmd_append(&cmd, CC_FLAGS, src);
    write_compile_commands_entry(f, cwd, src, gen_bin, &cmd, first);
    first = false;
    nob_cmd_free(cmd);
  }

  fprintf(f, "\n]\n");
  fclose(f);
  return true;
}

static bool is_space(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool stale_with_dep_file(const char *src, const char *obj,
                                const char *dep_file_path) {
  if (!nob_file_exists(obj))
    return true;
  if (nob_needs_rebuild1(obj, src) != 0)
    return true;

  Nob_String_Builder dep = {0};
  if (!nob_read_entire_file(dep_file_path, &dep))
    return true;

  Nob_String_View sv = nob_sv_from_parts(dep.items, dep.count);
  size_t i = 0;
  while (i < sv.count && sv.data[i] != ':')
    i++;
  if (i >= sv.count)
    return true;
  sv = nob_sv_from_parts(sv.data + i + 1, sv.count - i - 1);

  while (sv.count > 0) {
    size_t k = 0;
    while (k < sv.count && is_space(sv.data[k]))
      k++;
    sv = nob_sv_from_parts(sv.data + k, sv.count - k);
    if (sv.count == 0)
      break;

    size_t j = 0;
    while (j < sv.count && !is_space(sv.data[j]))
      j++;
    Nob_String_View tok = nob_sv_from_parts(sv.data, j);
    sv = nob_sv_from_parts(sv.data + j, sv.count - j);

    if (tok.count == 0)
      continue;
    if (tok.data[tok.count - 1] == '\\')
      continue;
    if (tok.data[tok.count - 1] == ':')
      continue;

    const char *dep_file = nob_temp_sprintf("%.*s", (int)tok.count, tok.data);
    if (nob_needs_rebuild1(obj, dep_file) != 0)
      return true;
  }
  return false;
}

static bool stale_with_dep(const char *src, const char *obj) {
  return stale_with_dep_file(src, obj, dep_path(src));
}

static bool stale(const char *src, const char *obj) {
  return stale_with_dep(src, obj);
}

static const char *sdk_gen_inputs[] = {
    "include/core/types/color.h",
    "include/core/types/keys.h",
    "include/core/types/file.h",
    "include/core/types/window.h",
    "include/core/types/skapi_public_types.h",
    "include/core/types/prompt.h",
    "include/core/skapi_input.h",
    "include/deps/sqlite3.h",
    "include/core/types/skapi_types.h",
    "include/config_defs.h",
    "include/config_values.h",
    "include/core/skapi.h",
};

static const char *sdk_generated_header = BUILD_FOLDER "/sdk_gen/skald.h";

static bool delete_sdk_walk(Nob_Walk_Entry entry) {
  if (entry.type == NOB_FILE_REGULAR) {
    const char *base = nob_path_name(entry.path);
    if (strcmp(base, "skapi.lua") == 0)
      return true;
    return nob_delete_file(entry.path);
  }
  return true;
}

static bool emit_sdk(const char *dst_sdk) {
  if (!nob_mkdir_if_not_exists(dst_sdk))
    return false;
  nob_walk_dir(dst_sdk, delete_sdk_walk);
  return nob_copy_file(sdk_generated_header,
                       nob_temp_sprintf("%s/skald.h", dst_sdk));
}

static void append_plugin_build_cmd(Nob_Cmd *cmd, const char *src,
                                    const char *out) {
  const char *so = out;
  if (target_win32) {
    nob_cmd_append(cmd, CROSS_CC, WIN_SDK_FLAGS);
    append_cross_sysroot_include(cmd);
    nob_cmd_append(cmd, "-I", sdk_dir, "-shared", "-o", so, src, main_implib,
                   WIN_FEATURE_LINK_FLAGS);
    if (release)
      nob_cmd_append(cmd, "-O3");
    else
      nob_cmd_append(cmd, "-ggdb");
  } else {
    append_cc(cmd);
    nob_cc_flags(cmd);
    append_san_flags(cmd);
#if defined(_WIN32)
    nob_cmd_append(cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-shared", "-o", so, src,
                   main_implib, "-MF", feature_dep_path(src),
                   WIN_FEATURE_LINK_FLAGS);
#else
#if defined(__APPLE__)
    nob_cmd_append(cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-dynamiclib", "-o", so,
                   src, "-MF", feature_dep_path(src));
    append_dep_cflags(cmd);
    nob_cmd_append(cmd, "-Wl,-undefined,dynamic_lookup");
#else
    nob_cmd_append(cmd, SDK_CC_FLAGS, "-I", sdk_dir, "-fPIC", "-shared", "-o",
                   so, src, "-MF", feature_dep_path(src));
    append_dep_cflags(cmd);
    nob_cmd_append(cmd, "-lX11");
#endif
#endif
    if (release)
      nob_cmd_append(cmd, "-O3");
    else
      nob_cmd_append(cmd, "-ggdb");
  }
}

static void append_feature_build_cmd(Nob_Cmd *cmd, const char *src) {
  append_plugin_build_cmd(cmd, src, feature_so_path(src));
}

static bool build_features(void) {
  size_t max_procs = (size_t)nob_nprocs();
  if (max_procs == 0)
    max_procs = 6;
  max_procs += 1;

  bool ok = true;
  Nob_Procs procs = {0};
  for (size_t i = 0; i < feature_sources.count; ++i) {
    const char *src = feature_sources.items[i];
    if (release && !release_feature_wanted(src))
      continue;
    const char *so = feature_so_path(src);
    bool need_rebuild = !nob_file_exists(so);
    if (!need_rebuild) {
      if (target_win32) {
        need_rebuild = nob_needs_rebuild1(so, src) != 0 ||
                       (nob_file_exists(main_implib) &&
                        nob_needs_rebuild1(so, main_implib) != 0) ||
                       (nob_file_exists(sdk_generated_header) &&
                        nob_needs_rebuild1(so, sdk_generated_header) != 0);
      } else {
        need_rebuild = stale_with_dep_file(src, so, feature_dep_path(src));
      }
    }
    if (!need_rebuild)
      continue;
    Nob_Cmd cmd = {0};
    append_feature_build_cmd(&cmd, src);
    if (!nob_cmd_run(&cmd, .async = &procs, .max_procs = max_procs))
      ok = false;
  }
  if (!nob_procs_wait_and_reset(&procs))
    ok = false;
  return ok;
}

static void emit_bool_toml(FILE *f, const char *name, bool v) {
  fprintf(f, "  %s = %s\n", name, v ? "true" : "false");
}

static void emit_int_toml(FILE *f, const char *name, int v) {
  fprintf(f, "  %s = %d\n", name, v);
}

static void emit_float_toml(FILE *f, const char *name, float v) {
  char tmp[64];
  snprintf(tmp, sizeof(tmp), "%g", (double)v);
  if (!strchr(tmp, '.') && !strchr(tmp, 'e') && !strchr(tmp, 'E') &&
      !strchr(tmp, 'n') && !strchr(tmp, 'N')) {
    size_t n = strlen(tmp);
    snprintf(tmp + n, sizeof(tmp) - n, ".0");
  }
  fprintf(f, "  %s = %s\n", name, tmp);
}

static void emit_str_toml(FILE *f, const char *name, const char *v) {
  fprintf(f, "  %s = \"%s\"\n", name, v ? v : "");
}

static void emit_skip_toml(FILE *f, const char *name, ...) {
  (void)f;
  (void)name;
}

static void emit_color_toml(FILE *f, const char *name, unsigned v) {
  unsigned r = v & 0xFFu, g = (v >> 8) & 0xFFu, b = (v >> 16) & 0xFFu;
  fprintf(f, "  %s = \"#%02X%02X%02X\"\n", name, r, g, b);
}

static bool emit_release_config(const char *dst_path) {
  FILE *outf = fopen(dst_path, "wb");
  if (!outf) {
    nob_log(NOB_ERROR, "release config: cannot open %s for writing", dst_path);
    return false;
  }
  fprintf(outf, "# <skald-config-generated>\n");
#define EMIT_ROOT(type, name, def)                                             \
  _Generic((type){0},                                                          \
      bool: emit_bool_toml,                                                    \
      int: emit_int_toml,                                                      \
      float: emit_float_toml,                                                  \
      const char *: emit_str_toml,                                             \
      ColorRef: emit_skip_toml)(outf, #name, def);
  CONFIG_VALUES(EMIT_ROOT)
#undef EMIT_ROOT
  fprintf(outf, "\n[color]\n");
#define EMIT_COLOR(type, name, def)                                            \
  _Generic((type){0},                                                          \
      bool: emit_skip_toml,                                                    \
      int: emit_skip_toml,                                                     \
      float: emit_skip_toml,                                                   \
      const char *: emit_skip_toml,                                            \
      ColorRef: emit_color_toml)(outf, #name + 6, def);
  CONFIG_VALUES(EMIT_COLOR)
#undef EMIT_COLOR
  fprintf(outf, "# </skald-config-generated>\n");
  if (fclose(outf) != 0) {
    nob_log(NOB_ERROR, "release config: write failed for %s", dst_path);
    return false;
  }
  nob_log(NOB_INFO, "release: generated %s from include/config_defs.h",
          dst_path);
  return true;
}

static void release_finalize(void) {
  if (!release)
    return;
  bool win_out = target_win32;
#if defined(_WIN32)
  win_out = true;
#endif
  if (win_out) {
    if (nob_file_exists(main_implib) &&
        !nob_copy_file(main_implib, "release/main.lib.a"))
      nob_log(NOB_WARNING, "release: could not copy %s to release/main.lib.a",
              main_implib);
  }
  nob_log(NOB_INFO,
          "Release bundle ready in release/ (run from that directory)");
}

static Nob_File_Paths to_build = {0};
static Nob_File_Paths err_paths = {0};

static bool compile_all(bool *any_compiled) {
  *any_compiled = to_build.count > 0;
  if (to_build.count == 0)
    return true;

  bool ok = true;
  Nob_Procs procs = {0};
  size_t _nprocs = (size_t)nob_nprocs();
  if (_nprocs == 0)
    _nprocs = 6;
  size_t max_procs = _nprocs + 1;

  for (size_t i = 0; i < to_build.count; ++i) {
    Nob_Cmd cmd = {0};
    if (target_win32) {
      nob_cmd_append(&cmd, CROSS_CC);
      nob_cmd_append(&cmd, WIN_CC_FLAGS);
      append_cross_sysroot_include(&cmd);
      nob_cmd_append(&cmd, "-c", to_build.items[i], "-o",
                     obj_path(to_build.items[i]));
      if (release)
        nob_cmd_append(&cmd, "-O3");
      else
        nob_cmd_append(&cmd, "-ggdb");
    } else {
      append_cc(&cmd);
      nob_cc_flags(&cmd);
      append_wayland_session_flags(&cmd);
      nob_cmd_append(&cmd, CC_FLAGS, "-c", to_build.items[i], "-o",
                     obj_path(to_build.items[i]));
      if (werror)
        nob_cmd_append(&cmd, "-Werror", "-Wno-error=unused-parameter",
                       "-Wno-error=undef", "-Wno-error=type-limits",
                       "-Wno-error=unused-value",
                       "-Wno-error=implicit-fallthrough");
      if (release)
        nob_cmd_append(&cmd, "-O3");
      else
        nob_cmd_append(&cmd, "-ggdb");
      append_dep_cflags(&cmd);
      append_san_flags(&cmd);
    }
    if (!nob_cmd_run(&cmd, .async = &procs, .max_procs = max_procs,
                     .stderr_path = err_paths.items[i])) {
      ok = false;
    }
  }

  if (!nob_procs_wait_and_reset(&procs))
    ok = false;
  if (!ok) {
    for (size_t i = 0; i < err_paths.count; i++) {
      Nob_String_Builder sb = {0};
      if (nob_read_entire_file(err_paths.items[i], &sb)) {
        nob_log(NOB_ERROR, "%s", sb.items);
        nob_sb_free(sb);
      }
    }
  }
  return ok;
}

static bool run_output(const char *output) {
  Nob_Cmd cmd = {0};
#if defined(_WIN32)
  if (sanitize) {
    char wrapper[2048];
    char out_win[2048];
    snprintf(out_win, sizeof(out_win), "%s", output);
    for (char *p = out_win; *p; p++)
      if (*p == '/')
        *p = '\\';
    snprintf(wrapper, sizeof(wrapper), "set PATH=%s;%%PATH%% && %s",
             sanitize_bin, out_win);
    nob_cmd_append(&cmd, "cmd.exe", "/c", wrapper);
    return nob_cmd_run(&cmd);
  }
#endif
  nob_cmd_append(&cmd, output);
  return nob_cmd_run_async_and_reset(&cmd) != NOB_INVALID_PROC;
}

static bool run_tests(void) {
#if !defined(_WIN32)
  if (sanitize)
    setenv("LSAN_OPTIONS", "suppressions=tests/lsan.supp", 0);
#endif
  const char *test_build_folder = tsan           ? "build/tsan_tests"
                                  : sanitize     ? "build/san_tests"
                                  : target_win32 ? "build/win_tests"
                                                 : "build/tests";
  if (!nob_mkdir_if_not_exists(test_build_folder))
    return false;
  if (test_sources.count == 0) {
    nob_log(NOB_INFO, "No tests found in tests/");
    return true;
  }
  const char *support_obj = NULL;
  if (nob_file_exists("tests/support.c")) {
    support_obj = nob_temp_sprintf("%s/support.o", test_build_folder);
    const char *support_dep =
        nob_temp_sprintf("%s/support.d", test_build_folder);
    if (stale_with_dep_file("tests/support.c", support_obj, support_dep)) {
      Nob_Cmd scmd = {0};
      if (target_win32) {
        nob_cmd_append(&scmd, CROSS_CC);
      } else {
        append_cc(&scmd);
      }
      append_san_flags(&scmd);
      nob_cmd_append(&scmd, "-I", "include", "-I", "tests", "-MMD", "-MP",
                     "-MF", support_dep, "-c", "tests/support.c", "-o",
                     support_obj);
      if (!nob_cmd_run(&scmd)) {
        nob_log(NOB_ERROR, "Failed to build test support");
        return false;
      }
    }
  }

  if (!target_win32) {
    char fixture_dir[512];
    snprintf(fixture_dir, sizeof(fixture_dir), "%s/fixture", test_build_folder);
    if (!nob_mkdir_if_not_exists(fixture_dir))
      return false;
#if defined(__APPLE__)
    const char *fixture_out =
        nob_temp_sprintf("%s/reload_probe.dylib", fixture_dir);
#elif defined(_WIN32)
    const char *fixture_out =
        nob_temp_sprintf("%s/reload_probe.dll", fixture_dir);
#else
    const char *fixture_out =
        nob_temp_sprintf("%s/reload_probe.so", fixture_dir);
#endif
    if (nob_needs_rebuild1(fixture_out, "tests/fixtures/reload_probe.c") != 0) {
      Nob_Cmd fcmd = {0};
      append_cc(&fcmd);
      nob_cc_flags(&fcmd);
      append_dep_cflags(&fcmd);
#if defined(__APPLE__)
      nob_cmd_append(&fcmd, "-dynamiclib", "-I", "include",
                     "tests/fixtures/reload_probe.c", "-o", fixture_out);
#elif defined(_WIN32)
      nob_cmd_append(&fcmd, "-shared", "-I", "include",
                     "tests/fixtures/reload_probe.c", "-o", fixture_out);
#else
      nob_cmd_append(&fcmd, "-shared", "-fPIC", "-I", "include",
                     "tests/fixtures/reload_probe.c", "-o", fixture_out);
#endif
      if (!nob_cmd_run(&fcmd)) {
        nob_log(NOB_ERROR, "Failed to build reload_probe fixture");
        return false;
      }
    }
  }

  Nob_File_Paths link_deps = {0};
  for (size_t i = 0; i < sources.count; ++i) {
    const char *src = sources.items[i];
    if (strcmp(src, "src/main.c") == 0 || strcmp(src, "src\\main.c") == 0)
      continue;
    nob_da_append(&link_deps, strdup(obj_path(src)));
  }
  if (support_obj)
    nob_da_append(&link_deps, strdup(support_obj));

  size_t failed = 0;
  size_t suite_count = test_sources.count;

  if (target_win32) {
    size_t built = 0;
    for (size_t t = 0; t < test_sources.count; ++t) {
      const char *src = test_sources.items[t];
      const char *base = nob_path_name(src);
      char name[128];
      snprintf(name, sizeof(name), "%s", base);
      char *dot = strrchr(name, '.');
      if (dot)
        *dot = '\0';
      const char *out = nob_temp_sprintf("build/win_tests/%s.exe", name);
      const char *test_obj =
          nob_temp_sprintf("%s/%s.o", test_build_folder, name);
      const char *test_dep =
          nob_temp_sprintf("%s/%s.d", test_build_folder, name);
      if (stale_with_dep_file(src, test_obj, test_dep)) {
        Nob_Cmd ccmd = {0};
        nob_cmd_append(&ccmd, CROSS_CC);
        nob_cmd_append(
            &ccmd, "-I", "include", "-I", "build", "-I", "tests", "-Wall",
            "-MMD", "-MP",
            "-MF", test_dep, "-c", src,
            nob_temp_sprintf("-DTEST_BUILD_DIR=\"%s\"", test_build_folder),
            "-o", test_obj);
        if (!nob_cmd_run(&ccmd)) {
          nob_log(NOB_ERROR, "Failed to compile test %s", src);
          failed++;
          continue;
        }
      }
      if (nob_needs_rebuild(out, (const char **)link_deps.items,
                            link_deps.count) != 0 ||
          nob_needs_rebuild1(out, test_obj) != 0) {
        Nob_Cmd cmd = {0};
        nob_cmd_append(&cmd, CROSS_CC, test_obj);
        for (size_t i = 0; i < link_deps.count; ++i)
          nob_cmd_append(&cmd, link_deps.items[i]);
        nob_cmd_append(&cmd, WIN_LINK_FLAGS, "libs/win64/sqlite3.dll", "-o",
                       out);
        nob_log(NOB_INFO, "Linking test %s", out);
        if (!nob_cmd_run(&cmd)) {
          nob_log(NOB_ERROR, "Failed to build test %s", src);
          failed++;
          continue;
        }
      }
      built++;
    }
    if (failed > 0) {
      nob_log(NOB_ERROR, "%zu test(s) failed to build", failed);
      return false;
    }
    nob_log(NOB_INFO, "Built %zu test(s), not running (cross build)", built);
    return true;
  }

  char (*suite_names)[128] =
      calloc(suite_count ? suite_count : 1, sizeof(char[128]));
  bool *suite_ok = calloc(suite_count ? suite_count : 1, sizeof(bool));
  Nob_Log_Level prev_level = nob_minimal_log_level;
  nob_minimal_log_level = NOB_ERROR;
  for (size_t t = 0; t < test_sources.count; ++t) {
    const char *src = test_sources.items[t];
    const char *base = nob_path_name(src);
    char name[128];
    snprintf(name, sizeof(name), "%s", base);
    char *dot = strrchr(name, '.');
    if (dot)
      *dot = '\0';
    const char *out = nob_temp_sprintf("%s/%s", test_build_folder, name);
#if defined(_WIN32)
    if (!nob_sv_ends_with_cstr(nob_sv_from_cstr(out), ".exe"))
      out = nob_temp_sprintf("%s.exe", out);
#endif
    const char *test_obj = nob_temp_sprintf("%s/%s.o", test_build_folder, name);
    const char *test_dep = nob_temp_sprintf("%s/%s.d", test_build_folder, name);
    bool build_failed = false;
    if (stale_with_dep_file(src, test_obj, test_dep)) {
      Nob_Cmd ccmd = {0};
      append_cc(&ccmd);
      nob_cmd_append(
          &ccmd, "-I", "include", "-I", "build", "-I", "tests", "-Wall",
          "-Wextra", "-Wshadow",
          "-Wmissing-prototypes", "-Wstrict-prototypes", "-Wformat=2",
          "-Wundef", "-Wvla", "-Wno-override-init", "-MMD", "-MP", "-MF",
          test_dep, "-c", src,
          nob_temp_sprintf("-DTEST_BUILD_DIR=\"%s\"", test_build_folder), "-o",
          test_obj);
      if (werror)
        nob_cmd_append(&ccmd, "-Werror", "-Wno-error=unused-parameter",
                       "-Wno-error=undef", "-Wno-error=type-limits",
                       "-Wno-error=unused-value",
                       "-Wno-error=implicit-fallthrough");
      append_san_flags(&ccmd);
      append_dep_cflags(&ccmd);
      if (!nob_cmd_run(&ccmd)) {
        build_failed = true;
      }
    }
    if (!build_failed && (nob_needs_rebuild(out, (const char **)link_deps.items,
                                            link_deps.count) != 0 ||
                          nob_needs_rebuild1(out, test_obj) != 0)) {
      Nob_Cmd cmd = {0};
      append_cc(&cmd);
      nob_cmd_append(&cmd, test_obj);
      for (size_t i = 0; i < link_deps.count; ++i)
        nob_cmd_append(&cmd, link_deps.items[i]);
#if defined(_WIN32)
      nob_cmd_append(&cmd, "-Wl,--export-all-symbols");
#endif
      append_dep_ldflags(&cmd);
      append_san_flags(&cmd);
      nob_cmd_append(&cmd, LINK_FLAGS, "-o", out);
      if (!nob_cmd_run(&cmd)) {
        build_failed = true;
      }
    }
    snprintf(suite_names[t], sizeof(suite_names[t]), "%s", name);
    if (build_failed) {
      snprintf(suite_names[t], sizeof(suite_names[t]), "%s (BUILD FAILED)",
               name);
      suite_ok[t] = false;
      failed++;
      continue;
    }
    Nob_Cmd run = {0};
#if defined(_WIN32)
    if (sanitize) {
      char wrapper[2048];
      char out_win[2048];
      snprintf(out_win, sizeof(out_win), "%s", out);
      for (char *p = out_win; *p; p++)
        if (*p == '/')
          *p = '\\';
      snprintf(wrapper, sizeof(wrapper), "set PATH=%s;%%PATH%% && %s",
               sanitize_bin, out_win);
      nob_cmd_append(&run, "cmd.exe", "/c", wrapper);
    } else
#endif
    {
      nob_cmd_append(&run, out);
    }
    suite_ok[t] = nob_cmd_run(&run);
    if (!suite_ok[t])
      failed++;
  }
  nob_minimal_log_level = prev_level;

  nob_log(NOB_INFO, "");
  nob_log(NOB_INFO, "==================== TEST SUMMARY ====================");
  for (size_t t = 0; t < suite_count; t++) {
    nob_log(suite_ok[t] ? NOB_INFO : NOB_ERROR, "  %-4s %s",
            suite_ok[t] ? "PASS" : "FAIL", suite_names[t]);
  }
  nob_log(NOB_INFO, "=======================================================");
  if (failed > 0) {
    nob_log(NOB_ERROR, "%zu of %zu test suite(s) failed", failed, suite_count);
    free(suite_names);
    free(suite_ok);
    nob_da_free(link_deps);
    return false;
  }
  nob_log(NOB_INFO, "All %zu test suite(s) passed", suite_count);
  free(suite_names);
  free(suite_ok);
  nob_da_free(link_deps);
  return true;
}

static void nob_write_json_string(FILE *f, const char *s) {
  fputc('"', f);
  for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
    unsigned char c = *p;
    switch (c) {
    case '"':
      fputs("\\\"", f);
      break;
    case '\\':
      if (target_win32) {
        fputc('/', f);
      } else {
#if defined(_WIN32)
        fputc('/', f);
#else
        fputs("\\\\", f);
#endif
      }
      break;
    case '\b':
      fputs("\\b", f);
      break;
    case '\f':
      fputs("\\f", f);
      break;
    case '\n':
      fputs("\\n", f);
      break;
    case '\r':
      fputs("\\r", f);
      break;
    case '\t':
      fputs("\\t", f);
      break;
    default:
      if (c < 0x20)
        fprintf(f, "\\u%04x", c);
      else
        fputc(c, f);
      break;
    }
  }
  fputc('"', f);
}

typedef struct {
  const char *path;
  int line;
} CheckLoc;

typedef struct {
  int files_scanned;
  int skapi_violations;
  int feature_include_violations;
  int fn_violations;
  int struct_violations;
  int spec_violations;
} CheckState;

static CheckState check_state;

static const char *const spec_legacy_ok[] = {""};

static char decl_buf[8192];
static size_t decl_len;
static bool decl_overflow;
static int decl_start_line;
static int brace_depth;

static char **g_declared = NULL;
static size_t g_declared_count = 0;
static size_t g_declared_cap = 0;

typedef struct {
  char path[1024];
  int line;
  char name[256];
  const char *prefix;
} PendingFn;

static PendingFn pending_fns[512];
static size_t pending_fn_count = 0;

static void decl_remember(const char *name) {
  for (size_t i = 0; i < g_declared_count; i++)
    if (strcmp(g_declared[i], name) == 0)
      return;
  if (g_declared_count >= g_declared_cap) {
    size_t ncap = g_declared_cap ? g_declared_cap * 2 : 256;
    char **grown = (char **)realloc(g_declared, ncap * sizeof(*grown));
    if (!grown)
      return;
    g_declared = grown;
    g_declared_cap = ncap;
  }
  size_t n = strlen(name) + 1;
  char *dup = (char *)malloc(n);
  if (!dup)
    return;
  memcpy(dup, name, n);
  g_declared[g_declared_count++] = dup;
}

static bool decl_known(const char *name) {
  for (size_t i = 0; i < g_declared_count; i++)
    if (strcmp(g_declared[i], name) == 0)
      return true;
  return false;
}

static void check_norm_path(const char *src, char *dst, size_t cap) {
  size_t i = 0;
  for (; src[i] && i + 1 < cap; i++)
    dst[i] = (src[i] == '\\') ? '/' : src[i];
  dst[i] = '\0';
}

static bool check_starts_with(const char *s, const char *prefix) {
  size_t i = 0;
  while (prefix[i] && s[i] == prefix[i])
    i++;
  return prefix[i] == '\0';
}

static bool check_ends_with(const char *s, const char *suffix) {
  size_t ns = strlen(s), nf = strlen(suffix);
  if (nf > ns)
    return false;
  return strcmp(s + ns - nf, suffix) == 0;
}

static const char *check_fn_prefix(const char *path_norm) {
  if (check_ends_with(path_norm, "skapi_x11.c") ||
      check_ends_with(path_norm, "skapi_win32.c") ||
      check_ends_with(path_norm, "skapi_macos.c"))
    return NULL;
  if (strstr(path_norm, "src/platform/"))
    return "Platform_";
  if (strstr(path_norm, "include/platform/"))
    return "Platform_";
  if (strstr(path_norm, "src/helpers/x11/") ||
      strstr(path_norm, "include/helpers/x11/"))
    return "x11_";
  if (strstr(path_norm, "src/helpers/win32/") ||
      strstr(path_norm, "include/helpers/win32/"))
    return "win32_";
  return NULL;
}

static void check_violation(const char *path, int line, const char *message) {
  fprintf(stderr, "%s:%d: %s\n", path, line, message);
}

typedef enum {
  CHK_IDENT,
  CHK_STAR,
  CHK_LPAREN,
  CHK_RPAREN,
  CHK_LBRACE,
  CHK_RBRACE,
  CHK_SEMI,
  CHK_EQUAL,
  CHK_COMMA,
  CHK_OTHER
} ChkTokKind;

typedef struct {
  size_t beg, end;
  ChkTokKind kind;
} ChkTok;

static ChkTok chk_toks[1024];
static size_t chk_tok_count;

static void chk_tok_add(size_t beg, size_t end, ChkTokKind kind) {
  if (chk_tok_count < sizeof(chk_toks) / sizeof(chk_toks[0])) {
    chk_toks[chk_tok_count].beg = beg;
    chk_toks[chk_tok_count].end = end;
    chk_toks[chk_tok_count].kind = kind;
    chk_tok_count++;
  }
}

static void chk_tokenize(const char *buf, size_t len) {
  chk_tok_count = 0;
  size_t j = 0;
  while (j < len) {
    char c = buf[j];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      j++;
      continue;
    }
    if (isalpha((unsigned char)c) || c == '_') {
      size_t beg = j;
      while (j < len && (isalpha((unsigned char)buf[j]) ||
                         isdigit((unsigned char)buf[j]) || buf[j] == '_'))
        j++;
      chk_tok_add(beg, j, CHK_IDENT);
      continue;
    }
    switch (c) {
    case '*':
      chk_tok_add(j, j + 1, CHK_STAR);
      break;
    case '(':
      chk_tok_add(j, j + 1, CHK_LPAREN);
      break;
    case ')':
      chk_tok_add(j, j + 1, CHK_RPAREN);
      break;
    case '{':
      chk_tok_add(j, j + 1, CHK_LBRACE);
      break;
    case '}':
      chk_tok_add(j, j + 1, CHK_RBRACE);
      break;
    case ';':
      chk_tok_add(j, j + 1, CHK_SEMI);
      break;
    case '=':
      chk_tok_add(j, j + 1, CHK_EQUAL);
      break;
    case ',':
      chk_tok_add(j, j + 1, CHK_COMMA);
      break;
    default:
      chk_tok_add(j, j + 1, CHK_OTHER);
      break;
    }
    j++;
  }
}

static bool chk_tok_is(size_t i, const char *buf, const char *name) {
  if (chk_toks[i].kind != CHK_IDENT)
    return false;
  size_t n = strlen(name);
  return chk_toks[i].end - chk_toks[i].beg == n &&
         memcmp(buf + chk_toks[i].beg, name, n) == 0;
}

static bool chk_layer_exempt(const char *path_norm) {
  const char *base = strrchr(path_norm, '/');
  base = base ? base + 1 : path_norm;
  size_t n = strlen(base);
  char low[6];
  if (n >= 5) {
    size_t k = 0;
    for (; k < 5; k++)
      low[k] = (char)tolower((unsigned char)base[k]);
    low[5] = '\0';
    if (strcmp(low, "skapi") == 0)
      return true;
  }
  if (strstr(path_norm, "src/platform/") ||
      strstr(path_norm, "include/platform/"))
    return true;
  if (check_ends_with(path_norm, "core/types/skapi_types.h"))
    return true;
  return false;
}

static bool chk_ci_platform_func(const char *buf, size_t beg, size_t end) {
  size_t n = end - beg;
  if (n <= 9)
    return false;
  return memcmp(buf + beg, "Platform_", 9) == 0;
}

static bool chk_ci_platform_layer(const char *path_norm) {
  return strstr(path_norm, "src/platform/") != NULL ||
         strstr(path_norm, "include/platform/") != NULL;
}

static bool chk_ci_sk_ident(const char *buf, size_t beg, size_t end) {
  size_t n = end - beg;
  if (n < 4)
    return false;
  if (isupper((unsigned char)buf[beg]) && buf[beg + 1] == 'k' &&
      isupper((unsigned char)buf[beg + 2]))
    return true;
  unsigned char a = (unsigned char)tolower((unsigned char)buf[beg]);
  unsigned char b = (unsigned char)tolower((unsigned char)buf[beg + 1]);
  return a == 's' && b == 'k' && buf[beg + 2] == '_' &&
         isalpha((unsigned char)buf[beg + 3]);
}

static bool chk_ci_is(const ChkTok *t, const char *buf, const char *name) {
  size_t n = strlen(name);
  if (t->end - t->beg != n)
    return false;
  for (size_t k = 0; k < n; k++)
    if (tolower((unsigned char)buf[t->beg + k]) !=
        tolower((unsigned char)name[k]))
      return false;
  return true;
}

static void chk_platform_func_scan(const char *path, int lineno,
                                   const char *buf, size_t len) {
  chk_tokenize(buf, len);
  if (chk_tok_count == 0)
    return;
  int bdepth = 0;
  int pdepth = 0;
  for (size_t i = 0; i < chk_tok_count; i++) {
    ChkTokKind k = chk_toks[i].kind;
    if (k == CHK_LBRACE) {
      bdepth++;
      continue;
    }
    if (k == CHK_RBRACE) {
      if (bdepth)
        bdepth--;
      continue;
    }
    if (bdepth != 0)
      continue;
    if (k == CHK_LPAREN) {
      pdepth++;
      continue;
    }
    if (k == CHK_RPAREN) {
      if (pdepth)
        pdepth--;
      continue;
    }
    if (pdepth != 0)
      continue;
    if (k != CHK_IDENT)
      continue;
    if (i + 1 >= chk_tok_count || chk_toks[i + 1].kind != CHK_LPAREN)
      continue;
    if (i + 3 < chk_tok_count && chk_toks[i + 2].kind == CHK_STAR &&
        chk_toks[i + 3].kind == CHK_IDENT)
      continue;
    if (chk_ci_is(&chk_toks[i], buf, "if") ||
        chk_ci_is(&chk_toks[i], buf, "while") ||
        chk_ci_is(&chk_toks[i], buf, "for") ||
        chk_ci_is(&chk_toks[i], buf, "switch") ||
        chk_ci_is(&chk_toks[i], buf, "sizeof") ||
        chk_ci_is(&chk_toks[i], buf, "return"))
      continue;
    if (!chk_ci_platform_func(buf, chk_toks[i].beg, chk_toks[i].end))
      continue;
    bool eq_before = false;
    for (size_t j = 0; j < i; j++)
      if (chk_toks[j].kind == CHK_EQUAL) {
        eq_before = true;
        break;
      }
    if (eq_before)
      continue;
    check_state.fn_violations++;
    char name[256];
    size_t nl = chk_toks[i].end - chk_toks[i].beg;
    memcpy(name, buf + chk_toks[i].beg, nl);
    name[nl] = '\0';
    char msg[512];
    snprintf(msg, sizeof(msg),
             "function '%s' belongs to the platform layer (src/platform/, "
             "include/platform/)",
             name);
    check_violation(path, lineno, msg);
  }
}

static void chk_sk_ident_scan(const char *path, int lineno, const char *buf,
                              size_t len, bool layer_exempt) {
  if (layer_exempt)
    return;
  if (!len)
    return;
  chk_tokenize(buf, len);
  if (chk_tok_count == 0)
    return;
  for (size_t i = 0; i < chk_tok_count; i++) {
    ChkTokKind k = chk_toks[i].kind;
    if (k != CHK_IDENT)
      continue;
    if (!chk_ci_sk_ident(buf, chk_toks[i].beg, chk_toks[i].end))
      continue;
    char name[256];
    size_t nl = chk_toks[i].end - chk_toks[i].beg;
    if (nl >= sizeof(name))
      nl = sizeof(name) - 1;
    memcpy(name, buf + chk_toks[i].beg, nl);
    name[nl] = '\0';
    check_state.struct_violations++;
    char msg[512];
    snprintf(msg, sizeof(msg),
             "identifier '%s' squats the Sk API namespace outside the skapi "
             "layer",
             name);
    check_violation(path, lineno, msg);
  }
}

static void chk_finish_decl(const char *path, int lineno, bool is_h) {
  const char *buf = decl_buf;
  size_t len = decl_len;
  if (chk_tok_count == 0)
    ;
  chk_tokenize(buf, len);
  if (chk_tok_count == 0)
    return;
  for (size_t i = 0; i < chk_tok_count; i++)
    if (chk_tok_is(i, buf, "typedef") || chk_tok_is(i, buf, "attribute") ||
        chk_tok_is(i, buf, "declspec") || chk_tok_is(i, buf, "asm"))
      return;
  int candidate = -1;
  size_t pdepth = 0;
  for (size_t i = 0; i + 1 < chk_tok_count; i++) {
    ChkTokKind k = chk_toks[i].kind;
    if (k == CHK_LPAREN) {
      pdepth++;
      continue;
    }
    if (k == CHK_RPAREN) {
      if (pdepth)
        pdepth--;
      continue;
    }
    if (pdepth != 0)
      continue;
    if (k != CHK_IDENT)
      continue;
    if (chk_toks[i + 1].kind != CHK_LPAREN)
      continue;
    if (i + 3 < chk_tok_count && chk_toks[i + 2].kind == CHK_STAR &&
        chk_toks[i + 3].kind == CHK_IDENT)
      continue;
    if (chk_tok_is(i, buf, "if") || chk_tok_is(i, buf, "while") ||
        chk_tok_is(i, buf, "for") || chk_tok_is(i, buf, "switch") ||
        chk_tok_is(i, buf, "sizeof") || chk_tok_is(i, buf, "return"))
      continue;
    candidate = (int)i;
  }
  if (candidate < 0)
    return;
  for (size_t i = 0; i < (size_t)candidate; i++)
    if (chk_toks[i].kind == CHK_EQUAL)
      return;
  if (!is_h) {
    for (size_t i = 0; i < (size_t)candidate; i++)
      if (chk_tok_is(i, buf, "static"))
        return;
  }
  size_t beg = chk_toks[candidate].beg, end = chk_toks[candidate].end;
  size_t name_len = end - beg;
  char name[256];
  if (name_len >= sizeof(name))
    name_len = sizeof(name) - 1;
  memcpy(name, buf + beg, name_len);
  name[name_len] = '\0';

  char norm[1024];
  check_norm_path(path, norm, sizeof(norm));

  size_t open = (size_t)candidate + 1;
  if (open < chk_tok_count && chk_toks[open].kind == CHK_LPAREN) {
    int depth = 0;
    int commas = 0;
    for (size_t i = open; i < chk_tok_count; i++) {
      if (chk_toks[i].kind == CHK_LPAREN) {
        depth++;
      } else if (chk_toks[i].kind == CHK_RPAREN) {
        if (--depth == 0)
          break;
      } else if (chk_toks[i].kind == CHK_COMMA && depth == 1) {
        commas++;
      }
    }
    bool no_params = open + 2 < chk_tok_count &&
                     chk_tok_is(open + 1, buf, "void") &&
                     chk_toks[open + 2].kind == CHK_RPAREN;
    int params = no_params ? 0 : commas + 1;
    bool vendored = strstr(norm, "include/deps/") || strstr(norm, "src/deps/");
    if (params >= 6 && !vendored) {
      check_state.spec_violations++;
      char msg[512];
      snprintf(msg, sizeof(msg),
               "function '%s' has %d arguments; use a spec struct instead of "
               "6+ positional arguments",
               name, params);
      check_violation(path, lineno, msg);
    }
  }

  const char *prefix = check_fn_prefix(norm);
  if (is_h)
    decl_remember(name);
  if (!prefix)
    return;
  if (strncmp(name, prefix, strlen(prefix)) == 0)
    return;
  if (!is_h &&
      pending_fn_count < sizeof(pending_fns) / sizeof(pending_fns[0])) {
    PendingFn *p = &pending_fns[pending_fn_count++];
    snprintf(p->path, sizeof(p->path), "%s", path);
    p->line = lineno;
    snprintf(p->name, sizeof(p->name), "%s", name);
    p->prefix = prefix;
    return;
  }
  check_state.fn_violations++;
  char msg[512];
  snprintf(msg, sizeof(msg),
           "function '%s' does not start with '%s' in this directory", name,
           prefix);
  check_violation(path, lineno, msg);
}

static bool check_parse_include(const char *line, char *out, size_t cap) {
  size_t j = 0;
  while (line[j] == ' ' || line[j] == '\t')
    j++;
  if (line[j] != '#')
    return false;
  j++;
  while (line[j] == ' ' || line[j] == '\t')
    j++;
  if (strncmp(line + j, "include", 7) != 0)
    return false;
  j += 7;
  if (line[j] && line[j] != ' ' && line[j] != '\t')
    return false;
  while (line[j] == ' ' || line[j] == '\t')
    j++;
  char open = line[j];
  char close = (open == '<') ? '>' : (open == '"' ? '"' : 0);
  if (!close)
    return false;
  j++;
  size_t beg = j;
  while (line[j] && line[j] != close)
    j++;
  if (line[j] != close)
    return false;
  size_t flen = (size_t)(j - beg);
  if (flen >= cap)
    flen = cap - 1;
  memcpy(out, line + beg, flen);
  out[flen] = '\0';
  return true;
}

static void chk_include_check(const char *path, char *line, int lineno,
                              bool exempt) {
  if (exempt)
    return;
  char file[1024];
  if (!check_parse_include(line, file, sizeof(file)))
    return;
  const char *slash = strrchr(file, '/');
  const char *base = slash ? slash + 1 : file;

  if (strcmp(base, "skapi.h") == 0 || strcmp(base, "skapi_types.h") == 0) {
    check_state.skapi_violations++;
    char msg[512];
    snprintf(msg, sizeof(msg),
             "'#include \"%s\"' is only allowed in features/ and tests/", base);
    check_violation(path, lineno, msg);
  }
}

static bool check_include_from_source_tree(const char *file) {
  const char *p = file;
  while (check_starts_with(p, "../"))
    p += 3;
  if (check_starts_with(p, "include/"))
    return true;
  char candidate[1200];
  snprintf(candidate, sizeof(candidate), "include/%s", p);
  return nob_file_exists(candidate);
}

static void chk_feature_include_check(const char *path, char *line,
                                      int lineno) {
  char file[1024];
  if (!check_parse_include(line, file, sizeof(file)))
    return;
  char norm[1024];
  check_norm_path(file, norm, sizeof(norm));
  if (strcmp(norm, "skald.h") == 0)
    return;
  if (!check_include_from_source_tree(norm))
    return;

  check_state.feature_include_violations++;
  char msg[512];
  snprintf(msg, sizeof(msg),
           "feature includes source header '%s'; features may only include "
           "<skald.h> from the SDK",
           file);
  check_violation(path, lineno, msg);
}

static bool check_walk(Nob_Walk_Entry entry) {
  if (entry.type != NOB_FILE_REGULAR)
    return true;
  const char *path = entry.path;
  brace_depth = 0;
  decl_len = 0;
  decl_overflow = false;
  decl_start_line = 0;
  char norm[1024];
  check_norm_path(path, norm, sizeof(norm));
  if (!check_ends_with(norm, ".c") && !check_ends_with(norm, ".h"))
    return true;
  bool exempt =
      check_starts_with(norm, "features/") || check_starts_with(norm, "tests/");
  bool sk_layer_exempt = chk_layer_exempt(norm);
  check_state.files_scanned++;

  Nob_String_Builder sb = {0};
  if (!nob_read_entire_file(path, &sb)) {
    fprintf(stderr, "%s: failed to read file\n", path);
    return false;
  }

  int lex = 0;
  int lineno = 1;
  size_t i = 0;
  while (i < sb.count) {
    size_t start = i;
    while (i < sb.count && sb.items[i] != '\n')
      i++;
    size_t len = i - start;
    if (i < sb.count)
      i++;

    char work[4096];
    char out[4096];
    size_t n = len < sizeof(work) ? len : sizeof(work);
    memcpy(work, sb.items + start, n);
    work[n] = '\0';

    size_t trimmed = 0;
    while (work[trimmed] == ' ' || work[trimmed] == '\t')
      trimmed++;
    bool preproc = lex != 1 && work[trimmed] == '#';

    size_t oi = 0, j = 0;
    while (work[j]) {
      unsigned char c = (unsigned char)work[j];
      if (lex == 1) {
        if (c == '*' && work[j + 1] == '/') {
          if (oi + 1 < sizeof(out)) {
            out[oi++] = ' ';
            out[oi++] = ' ';
          }
          lex = 0;
          j += 2;
          continue;
        }
        if (oi < sizeof(out) - 1)
          out[oi++] = ' ';
        j++;
        continue;
      }
      if (preproc) {
        if (c == '/' && work[j + 1] == '*') {
          lex = 1;
          if (oi + 1 < sizeof(out)) {
            out[oi++] = ' ';
            out[oi++] = ' ';
          }
          j += 2;
          continue;
        }
        if (oi < sizeof(out) - 1)
          out[oi++] = (char)c;
        j++;
        continue;
      }
      if (c == '"') {
        lex = 2;
        j++;
        while (work[j]) {
          unsigned char sc = (unsigned char)work[j];
          if (sc == '\\') {
            j += 2;
            continue;
          }
          j++;
          if (sc == '"') {
            lex = 0;
            break;
          }
        }
        if (oi < sizeof(out) - 1)
          out[oi++] = ' ';
        continue;
      }
      if (c == '\'') {
        lex = 3;
        j++;
        while (work[j]) {
          unsigned char sc = (unsigned char)work[j];
          if (sc == '\\') {
            j += 2;
            continue;
          }
          j++;
          if (sc == '\'') {
            lex = 0;
            break;
          }
        }
        if (oi < sizeof(out) - 1)
          out[oi++] = ' ';
        continue;
      }
      if (c == '/' && work[j + 1]) {
        char c2 = work[j + 1];
        if (c2 == '*') {
          lex = 1;
          if (oi + 1 < sizeof(out)) {
            out[oi++] = ' ';
            out[oi++] = ' ';
          }
          j += 2;
          continue;
        }
        if (c2 == '/') {
          while (work[j]) {
            if (oi < sizeof(out) - 1)
              out[oi++] = ' ';
            j++;
          }
          continue;
        }
      }
      if (oi < sizeof(out) - 1)
        out[oi++] = (char)c;
      j++;
    }
    out[oi] = '\0';

    const char *base = strrchr(norm, '/');
    base = base ? base + 1 : norm;
    bool skapi_impl = check_starts_with(base, "skapi");
    chk_include_check(path, out, lineno, exempt || skapi_impl);
    if (check_starts_with(norm, "features/"))
      chk_feature_include_check(path, out, lineno);

    if (!exempt && !sk_layer_exempt)
      chk_sk_ident_scan(path, lineno, out, strlen(out), sk_layer_exempt);

    if (preproc) {
      lineno++;
      continue;
    }

    if (!exempt) {
      size_t k = 0;
      while (out[k]) {
        char c = out[k];
        if (brace_depth == 0) {
          if (decl_len == 0 && c != ' ' && c != '\t' && c != '\0')
            decl_start_line = lineno;
          if (!decl_overflow) {
            if (decl_len + 2 < sizeof(decl_buf)) {
              decl_buf[decl_len] = c;
              decl_len++;
            } else {
              decl_overflow = true;
            }
          }
          if (c == '{') {
            decl_buf[decl_len] = '\0';
            chk_finish_decl(path, decl_start_line ? decl_start_line : lineno,
                            check_ends_with(norm, ".h"));
            if (!chk_ci_platform_layer(norm))
              chk_platform_func_scan(path,
                                     decl_start_line ? decl_start_line : lineno,
                                     decl_buf, decl_len);
            decl_len = 0;
            decl_overflow = false;
            decl_start_line = 0;
            brace_depth++;
          } else if (c == ';') {
            decl_buf[decl_len] = '\0';
            chk_finish_decl(path, decl_start_line ? decl_start_line : lineno,
                            check_ends_with(norm, ".h"));
            if (!chk_ci_platform_layer(norm))
              chk_platform_func_scan(path,
                                     decl_start_line ? decl_start_line : lineno,
                                     decl_buf, decl_len);
            decl_len = 0;
            decl_overflow = false;
            decl_start_line = 0;
          } else if (c == '}') {
            brace_depth--;
            decl_len = 0;
            decl_overflow = false;
            decl_start_line = 0;
          }
        } else {
          if (c == '{')
            brace_depth++;
          else if (c == '}')
            brace_depth--;
        }
        k++;
      }
      if (brace_depth == 0 && decl_len > 0 && decl_len + 1 < sizeof(decl_buf))
        decl_buf[decl_len++] = ' ';
    }
    lineno++;
  }
  nob_da_free(sb);
  return true;
}

static bool check_layering(void) {
  memset(&check_state, 0, sizeof(check_state));
  decl_len = 0;
  decl_overflow = false;
  decl_start_line = 0;
  pending_fn_count = 0;
  if (!nob_walk_dir(SRC_FOLDER, check_walk))
    return false;
  if (!nob_walk_dir("include", check_walk))
    return false;
  if (!nob_walk_dir("features", check_walk))
    return false;
  if (!nob_walk_dir("tests", check_walk))
    return false;
  for (size_t i = 0; i < pending_fn_count; i++) {
    const PendingFn *p = &pending_fns[i];
    if (decl_known(p->name))
      continue;
    check_state.fn_violations++;
    char msg[512];
    snprintf(msg, sizeof(msg),
             "function '%s' does not start with '%s' in this directory and is "
             "not declared in any header",
             p->name, p->prefix);
    check_violation(p->path, p->line, msg);
  }
  printf("check: scanned %d files, %d skapi violation(s), %d feature-include "
         "violation(s), %d function-name violation(s), %d struct-name "
         "violation(s), %d spec violation(s)\n",
         check_state.files_scanned, check_state.skapi_violations,
         check_state.feature_include_violations, check_state.fn_violations,
         check_state.struct_violations, check_state.spec_violations);
  return check_state.skapi_violations + check_state.feature_include_violations +
             check_state.fn_violations + check_state.struct_violations +
             check_state.spec_violations ==
         0;
}

int main(int argc, char **argv) {
  NOB_GO_REBUILD_URSELF_PLUS(argc, argv, "nob.h", "include/config_defs.h");

  int do_run = 0;
  int do_test = 0;
  int do_check = 0;
  int do_all = 0;
  int do_client = 0;
  int do_install = 0;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
      printf("Usage: %s [-a|--all] [-w|--win32] [-r|--run] [-R|--release] "
             "[-t|--test] [-A|--asan] [-T|--tsan] [-c|--check] [-W|--werror] "
             "[-D|--dynamic] [--wayland] [--client] [--install]\n",
             argv[0]);
      printf("  -a, --all      Run nob, nob -t, nob -w and nob -c\n");
      printf("  -w, --win32    Cross compile for Windows using MinGW\n");
      printf("  -D, --dynamic  Link external dependencies dynamically "
             "(static by default)\n");
      printf(
          "  -W, --werror   Build the app and tests with warnings as errors\n");
      printf("      --wayland  Include the Wayland clipboard backend in the "
             "build\n");
      printf("  -r, --run      Run skald after build\n");
      printf("  -R, --release  Build a self-contained release/ bundle: "
             "skald[.exe],\n"
             "                 sdk/, config/config.toml (defaults),\n"
             "                 features/ with\n"
             "                 control_center, settings etc,\n"
             "                 resources/ (png + ico); Windows also emits "
             "main.lib.a;\n"
             "                 no compiler objects\n");
      printf("  -t, --test     Run test suite\n");
      printf(
          "  -A, --asan     Build with clang -fsanitize=address,undefined\n");
      printf("  -T, --tsan     Build with clang -fsanitize=thread\n");
      printf(
          "  -c, --check    Check for skapi includes outside features/tests,\n"
          "                 feature includes from source headers (only "
          "<skald.h> allowed),\n"
          "                 function naming in platform/ and helpers/ (.c and "
          ".h;\n"
          "                 .c externs must match the directory prefix or be\n"
          "                 declared in a header; statics are exempt),\n"
          "                 sk_ / Sk namesquatting outside the skapi layer,\n"
          "                 and 6+ positional arguments (use a spec struct)\n"
          "                 (case insensitive)\n");
      printf("  -h, --help     Show this help\n");
      return 0;
    }
    if (strcmp(argv[i], "-w") == 0 || strcmp(argv[i], "--win32") == 0)
      target_win32 = true;
    if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--run") == 0)
      do_run = 1;
    if (strcmp(argv[i], "-R") == 0 || strcmp(argv[i], "--release") == 0)
      release = true;
    if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--test") == 0)
      do_test = 1;
    if (strcmp(argv[i], "-D") == 0 || strcmp(argv[i], "--dynamic") == 0)
      static_deps = false;
    if (strcmp(argv[i], "-W") == 0 || strcmp(argv[i], "--werror") == 0)
      werror = true;
    if (strcmp(argv[i], "-A") == 0 || strcmp(argv[i], "--asan") == 0)
      sanitize = true;
    if (strcmp(argv[i], "-T") == 0 || strcmp(argv[i], "--tsan") == 0) {
      sanitize = true;
      tsan = true;
    }
    if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--check") == 0)
      do_check = 1;
    if (strcmp(argv[i], "--wayland") == 0)
      want_wayland = true;
    if (strcmp(argv[i], "-a") == 0 || strcmp(argv[i], "--all") == 0)
      do_all = 1;
    if (strcmp(argv[i], "--client") == 0)
      do_client = 1;
    if (strcmp(argv[i], "--install") == 0 || strcmp(argv[i], "-i") == 0)
      do_install = 1;
  }

  if (do_all) {
    const char *steps[] = {NULL, "-t", "-w", "-c"};
    for (size_t st = 0; st < sizeof(steps) / sizeof(steps[0]); st++) {
      Nob_Cmd cmd = {0};
      if (steps[st])
        nob_cmd_append(&cmd, argv[0], steps[st]);
      else
        nob_cmd_append(&cmd, argv[0]);
      if (!nob_cmd_run(&cmd)) {
        nob_log(NOB_ERROR, "--all: step %s failed",
                steps[st] ? steps[st] : "(build)");
        return 1;
      }
    }
    return 0;
  }

  if (do_check) {
    if (!check_layering())
      return 1;
    return 0;
  }

  if (release) {
    obj_dir = BUILD_FOLDER "/release_obj";
    sdk_dir = "release/sdk";
    features_dir = "release/build/features";
    main_implib = "release/build/main.lib.a";
    if (!nob_mkdir_if_not_exists("release"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/build"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/build/features"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/config"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/features"))
      return 1;
    for (size_t i = 0;
         i < sizeof(release_features) / sizeof(release_features[0]); i++) {
      const char *src = nob_temp_sprintf("features/%s", release_features[i]);
      const char *dst =
          nob_temp_sprintf("release/features/%s", release_features[i]);
      if (!nob_copy_directory_recursively(src, dst))
        return 1;
    }
    if (!nob_copy_directory_recursively("resources", "release/resources"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/sdk"))
      return 1;
    if (!nob_mkdir_if_not_exists("release/sdk/core"))
      return 1;
    if (!nob_copy_file("src/skapi.lua", "release/sdk/core/skapi.lua")) {
      nob_log(NOB_ERROR, "release: failed to stage sdk/core/skapi.lua");
      return 1;
    }
    if (!emit_release_config("release/config/config.toml")) {
      nob_log(NOB_ERROR,
              "release: failed to generate release/config/config.toml");
      return 1;
    }
    nob_log(NOB_INFO,
            "release/: config, features, resources and sdk/core/skapi.lua "
            "staged (control_center, settings etc)");
  }

  if (sanitize) {
    pick_sanitize_cc();
    obj_dir = tsan ? BUILD_FOLDER "/tsan_obj" : BUILD_FOLDER "/san_obj";
  }

  if (target_win32) {
    obj_dir = BUILD_FOLDER "/win_obj";
    if (!release)
      main_implib = BUILD_FOLDER "/win_obj/main.lib.a";
    if (!nob_mkdir_if_not_exists(BUILD_FOLDER))
      return 1;
    if (!nob_mkdir_if_not_exists(obj_dir))
      return 1;
    if (!nob_mkdir_if_not_exists("build/winlibs"))
      return 1;
    discover_cross_sysroot();
    if (cross_sysroot[0]) {
      const char *mcfg =
          nob_temp_sprintf("%s/lib/libmcfgthread.a", cross_sysroot);
      if (nob_file_exists(mcfg)) {
        Nob_Cmd sh = {0};
        nob_cmd_append(&sh, "sh", "-c",
                       nob_temp_sprintf(
                           "ln -sf '%s' build/winlibs/libmcfgthread.a", mcfg));
        if (!nob_cmd_run(&sh))
          nob_log(NOB_ERROR, "Failed to stage libmcfgthread");
      }
    }
  } else {
    if (!nob_mkdir_if_not_exists(BUILD_FOLDER))
      return 1;
    if (!nob_mkdir_if_not_exists(obj_dir))
      return 1;
#if defined(_WIN32)
    if (!nob_mkdir_if_not_exists("build/debug"))
      return 1;
#endif
  }

  if (!nob_walk_dir("include", collect_gen_header)) {
    nob_log(NOB_ERROR, "Failed to walk include for generator headers");
    return 1;
  }

  if (!generate_setting_defaults()) {
    nob_log(NOB_ERROR, "Failed to generate setting defaults");
    return 1;
  }

  {
    const char *gen_bin = BUILD_FOLDER "/gen_skapi_lua";
    if (!nob_file_exists(gen_bin) ||
        nob_needs_rebuild1(gen_bin, "tools/gen_skapi_lua.c") != 0) {
      Nob_Cmd gen = {0};
      append_cc(&gen);
      nob_cmd_append(&gen, CC_FLAGS);
      nob_cmd_append(&gen, "-o", gen_bin, "tools/gen_skapi_lua.c");
      if (!nob_cmd_run(&gen)) {
        nob_log(NOB_ERROR, "Failed to build skapi.lua generator");
        return 1;
      }
    }
    const char *stamp = BUILD_FOLDER "/gen_skapi_lua.stamp";
    bool need_gen = !nob_file_exists("src/skapi.lua") ||
                    !nob_file_exists("include/core/skapi_lua_generated.h") ||
                    !nob_file_exists("build/gen/ipc_client_generated.c") ||
                    !nob_file_exists("build/gen/ipc_dispatch.inc") ||
                    !nob_file_exists(stamp);
    if (!need_gen) {
      Nob_File_Paths inputs = {0};
      nob_da_append(&inputs, strdup("tools/gen_skapi_lua.c"));
      for (size_t i = 0; i < gen_header_paths.count; i++)
        nob_da_append(&inputs, strdup(gen_header_paths.items[i]));
      need_gen = nob_needs_rebuild(stamp, (const char **)inputs.items,
                                   inputs.count) != 0;
      nob_da_free(inputs);
    }
    if (need_gen) {
      if (!nob_mkdir_if_not_exists("build/gen"))
        return 1;
      Nob_Cmd run = {0};
      nob_cmd_append(&run, gen_bin);
      if (!nob_cmd_run(&run)) {
        nob_log(NOB_ERROR, "Failed to generate src/skapi.lua");
        return 1;
      }
      write_gen_stamp(stamp);
    }
  }

  {
    const char *gen_bin = BUILD_FOLDER "/gen_skapi_sdk";
    if (!nob_file_exists(gen_bin) ||
        nob_needs_rebuild1(gen_bin, "tools/gen_skapi_sdk.c") != 0) {
      Nob_Cmd gen = {0};
      append_cc(&gen);
      nob_cmd_append(&gen, CC_FLAGS);
      nob_cmd_append(&gen, "-o", gen_bin, "tools/gen_skapi_sdk.c");
      if (!nob_cmd_run(&gen)) {
        nob_log(NOB_ERROR, "Failed to build skapi sdk generator");
        return 1;
      }
    }
    if (!nob_mkdir_if_not_exists(BUILD_FOLDER "/sdk_gen"))
      return 1;
    const char *stamp = BUILD_FOLDER "/gen_skapi_sdk.stamp";
    bool need_gen = !nob_file_exists(sdk_generated_header) ||
                    !nob_file_exists(stamp);
    if (!need_gen) {
      Nob_File_Paths inputs = {0};
      nob_da_append(&inputs, strdup("tools/gen_skapi_sdk.c"));
      for (size_t i = 0; i < sizeof(sdk_gen_inputs) / sizeof(sdk_gen_inputs[0]);
           i++)
        nob_da_append(&inputs, strdup(sdk_gen_inputs[i]));
      need_gen = nob_needs_rebuild(stamp, (const char **)inputs.items,
                                    inputs.count) != 0;
      nob_da_free(inputs);
    }
    if (need_gen) {
      Nob_Cmd run = {0};
      nob_cmd_append(&run, gen_bin);
      if (!nob_cmd_run(&run)) {
        nob_log(NOB_ERROR, "Failed to generate skald.h");
        return 1;
      }
      write_gen_stamp(stamp);
    }
  }

  if (!nob_walk_dir(SRC_FOLDER, collect_source)) {
    nob_log(NOB_ERROR, "Failed to walk " SRC_FOLDER);
    return 1;
  }
  if (!nob_walk_dir("features", collect_source)) {
    nob_log(NOB_ERROR, "Failed to walk features");
    return 1;
  }
  if (!nob_walk_dir("tests", collect_source)) {
    nob_log(NOB_ERROR, "Failed to walk tests");
    return 1;
  }

#if !defined(_WIN32)
  discover_dep_flags();
#endif

  write_compile_commands();

  for (size_t i = 0; i < sources.count; ++i) {
    const char *src = sources.items[i];
    if (stale(src, obj_path(src))) {
      nob_da_append(&to_build, src);
      nob_da_append(&err_paths, strdup(err_path(src)));
    }
  }

  if (!nob_mkdir_if_not_exists(features_dir))
    return 1;

  if (!emit_sdk(sdk_dir)) {
    nob_log(NOB_ERROR, "Failed to emit %s", sdk_dir);
    return 1;
  }
  if (release && !emit_sdk("release/build/sdk")) {
    nob_log(NOB_ERROR, "Failed to emit release/build/sdk");
    return 1;
  }
  if ((do_client || do_install) && !build_client_lib())
    return 1;
  if (do_client && !do_install && !do_run && !do_test && !release)
    return 0;
  bool any_compiled = false;
  if (!compile_all(&any_compiled))
    return 1;

  if (do_test)
    return run_tests() ? 0 : 1;

  const char *output = NULL;
  if (target_win32) {
    output = release ? "release/skald.exe" : BUILD_FOLDER "/skald_win.exe";
  } else {
#if defined(_WIN32)
    output = sanitize  ? "build/debug/skald_san.exe"
             : release ? "release/skald.exe"
                       : "build/debug/skald.exe";
#else
    output = release ? "release/skald" : BUILD_FOLDER "/skald";
#endif
  }

  Nob_File_Paths objs = {0};
  for (size_t i = 0; i < sources.count; ++i) {
    nob_da_append(&objs, strdup(obj_path(sources.items[i])));
  }

  bool needs_link = false;
  if (target_win32) {
    bool features_stale = false;
    for (size_t i = 0; i < feature_sources.count; ++i) {
      const char *src = feature_sources.items[i];
      const char *so = feature_so_path(src);
      if (!nob_file_exists(so) || nob_needs_rebuild1(so, src) != 0) {
        features_stale = true;
        break;
      }
    }
    needs_link =
        any_compiled || features_stale || !nob_file_exists(output) ||
        nob_needs_rebuild(output, (const char **)objs.items, objs.count) != 0;
    if (!needs_link) {
      nob_log(NOB_INFO, "No changes to core, skipping link");
    }
  } else {
    needs_link =
        any_compiled || !nob_file_exists(output) ||
        nob_needs_rebuild(output, (const char **)objs.items, objs.count) != 0;
#if defined(_WIN32)
    if (!release) {
      const char *other = "build/skald.exe";
      if (nob_file_exists(other) &&
          nob_needs_rebuild(other, (const char **)objs.items, objs.count) !=
              0) {
        needs_link = true;
      }
    }
#endif
  }

  if (!needs_link) {
    nob_log(NOB_INFO, "No changes, skipping link");
    nob_da_free(objs);
    if (!build_features())
      return 1;
    release_finalize();
    if (do_install && !install_skald(output))
      return 1;
    if (do_run && !run_output(output))
      return 1;
    return 0;
  }

  Nob_Cmd cmd = {0};
  if (target_win32) {
    nob_cmd_append(&cmd, CROSS_CC, "-o", output);
    if (release)
      nob_cmd_append(&cmd, "-mwindows");
    for (size_t i = 0; i < objs.count; ++i) {
      nob_cmd_append(&cmd, objs.items[i]);
    }
    nob_cmd_append(&cmd, "-Wl,--export-all-symbols",
                   nob_temp_sprintf("-Wl,--out-implib,%s", main_implib));
    nob_cmd_append(&cmd, WIN_LINK_FLAGS, "libs/win64/sqlite3.dll");
  } else {
    append_cc(&cmd);
    nob_cmd_append(&cmd, "-o", output);
    for (size_t i = 0; i < objs.count; ++i) {
      nob_cmd_append(&cmd, objs.items[i]);
    }
    if (release)
      nob_cmd_append(&cmd, "-O3");
#if defined(_WIN32)
    if (release)
      nob_cmd_append(&cmd, "-mwindows");
    nob_cmd_append(&cmd, "-Wl,--export-all-symbols",
                   nob_temp_sprintf("-Wl,--out-implib,%s", main_implib));
#endif
    append_dep_ldflags(&cmd);
    append_san_flags(&cmd);
#if defined(__APPLE__)
    nob_cmd_append(&cmd, APPLE_LINK_FLAGS);
#else
    nob_cmd_append(&cmd, LINK_FLAGS);
#endif
  }

  nob_log(NOB_INFO, "Linking %s", output);
  bool linked = nob_cmd_run(&cmd);
  nob_da_free(objs);
  if (!linked) {
    nob_log(NOB_ERROR, "Failed to link %s", output);
    return 1;
  }

  if (!build_features())
    return 1;

  if (!target_win32) {
#if !defined(_WIN32)
    Nob_Cmd chmod = {0};
    nob_cmd_append(&chmod, "chmod", "+x", output);
    nob_cmd_run(&chmod);
#endif
    release_finalize();
    if (do_run && !run_output(output))
      return 1;
    nob_log(NOB_INFO, "Built Successfully");
  } else {
    release_finalize();
    nob_log(NOB_INFO, "Done: %s (copy to a Windows machine and run)", output);
  }

  if (do_install && !install_skald(output))
    return 1;
  return 0;
}
