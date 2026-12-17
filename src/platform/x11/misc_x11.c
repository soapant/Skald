#define _GNU_SOURCE
#include "platform/platform.h"
#include "helpers/x11/raw_misc_x11.h"
#include "helpers/x11/env_helpers_x11.h"
#include "deps/log.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "wm/wm.h"
#include "helpers/x11/clipboard_x11.h"
#include "helpers/x11/clipboard_backend_x11.h"
#include "helpers/helpers_text.h"
#include "helpers/helpers_misc.h"
#include "config_values.h"
#include "platform/draw.h"
#include "helpers/x11/window_factory_x11.h"
#include "helpers/x11/bg_image_x11.h"
#include "helpers/x11/drawing_x11.h"
#include "helpers/x11/display_x11.h"

const char *Platform_GetRealUser(void) {

  static char buf[256] = {0};
  static const char *const env_names[] = {"SUDO_USER", "USER", "LOGNAME", NULL};
  for (int i = 0; env_names[i]; i++) {
    const char *u = getenv(env_names[i]);
    if (u && u[0] && strcmp(u, "root") != 0) {
      safe_copy(buf, sizeof(buf), u);
      return buf;
    }
  }

  uid_t suid = x11_probe_session_uid();
  if (suid != (uid_t)-1) {
    struct passwd *spw = getpwuid(suid);
    if (spw && spw->pw_name) {
      safe_copy(buf, sizeof(buf), spw->pw_name);
      return buf;
    }
  }
  struct passwd *pw = getpwuid(getuid());
  if (pw && pw->pw_name && strcmp(pw->pw_name, "root") != 0) {
    safe_copy(buf, sizeof(buf), pw->pw_name);
    log_info("Platform_GetRealUser completed");
    return buf;
  }
  return NULL;
}

const char *Platform_GetRealHome(void) {

  static char buf[512] = {0};
  const char *u = Platform_GetRealUser();
  struct passwd *pw = u ? getpwnam(u) : NULL;
  if (pw && pw->pw_dir) {
    safe_copy(buf, sizeof(buf), pw->pw_dir);
    return buf;
  }
  pw = getpwuid(getuid());
  if (pw && pw->pw_dir) {
    safe_copy(buf, sizeof(buf), pw->pw_dir);
    return buf;
  }
  const char *h = x11_env_home_dir();
  if (h && h[0]) {
    safe_copy(buf, sizeof(buf), h);
    return buf;
  }
  snprintf(buf, sizeof(buf), "/home/%s", u);
  log_info("Platform_GetRealHome completed");
  return buf;
}

bool Platform_IsRunningAsRoot(void) {
  log_info("Platform_IsRunningAsRoot completed");
  return getuid() == 0;
}

bool Platform_RemoveDirectory(const char *path) {
  if (!path || !path[0])
    return false;
  return rmdir(path) == 0;
}

bool Platform_MkdirIfNotExists(const char *path) {
  if (!path)
    return false;
  if (mkdir(path, 0755) == 0)
    return true;
  return errno == EEXIST;
}

bool Platform_DirExists(const char *path) {
  struct stat st;
  return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

bool Platform_FileInfo(const char *path, long long *mtime_out,
                       long long *size_out) {
  struct stat st;
  if (!path || stat(path, &st) != 0)
    return false;
  if (mtime_out)
    *mtime_out = (long long)st.st_mtime;
  if (size_out)
    *size_out = (long long)st.st_size;
  return true;
}

bool Platform_TempDirPath(char *out, size_t out_len) {
  const char *dir = getenv("TMPDIR");
  if (!dir || !dir[0])
    dir = "/tmp";
  if (!out || out_len == 0)
    return false;
  size_t len = strlen(dir);
  while (len > 0 && (dir[len - 1] == '/' || dir[len - 1] == '\\'))
    len--;
  if (len + 1 > out_len)
    return false;
  memcpy(out, dir, len);
  out[len] = '\0';
  return true;
}

bool Platform_GetExecutableDir(char *out, size_t cap) {
  if (!out || cap == 0)
    return false;
  char buf[4096];
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0 || (size_t)n >= sizeof(buf))
    return false;
  buf[n] = '\0';
  char *slash = strrchr(buf, '/');
  if (!slash)
    return false;
  *slash = '\0';
  size_t len = strlen(buf);
  if (len + 1 > cap)
    return false;
  memcpy(out, buf, len + 1);
  return true;
}

long long Platform_GetWallClockMs(void) {
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (long long)ts.tv_sec * 1000LL + (long long)ts.tv_nsec / 1000000LL;
}

bool Platform_ProcessRunning(const char *name) {
  if (!name || !*name)
    return false;
  DIR *d = opendir("/proc");
  if (!d)
    return false;
  bool found = false;
  const struct dirent *e;
  while (!found && (e = readdir(d)) != NULL) {
    if (e->d_name[0] < '0' || e->d_name[0] > '9')
      continue;
    char path[512];
    snprintf(path, sizeof(path), "/proc/%s/comm", e->d_name);
    FILE *f = fopen(path, "r");
    if (!f)
      continue;
    char comm[256] = {0};
    if (fgets(comm, sizeof(comm), f)) {
      char *nl = strchr(comm, '\n');
      if (nl)
        *nl = '\0';
      if (strcasestr(comm, name))
        found = true;
    }
    fclose(f);
  }
  closedir(d);
  return found;
}

bool Platform_TerminateProcessByName(const char *exe_name) {
  if (!exe_name || !*exe_name)
    return false;
  char *name = strdup(exe_name);
  if (!name)
    return false;
  char *ext = strrchr(name, '.');
  if (ext && strcmp(ext, ".exe") == 0)
    *ext = '\0';
  bool has_alnum = false;
  for (const char *p = name; *p; p++)
    if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
        (*p >= '0' && *p <= '9')) {
      has_alnum = true;
      break;
    }
  if (!name[0] || !is_safe_process_name(name) || !has_alnum) {
    log_error("Platform_TerminateProcessByName: refusing unsafe name '%s'",
              exe_name);
    free(name);
    return false;
  }

  log_info("Platform_TerminateProcessByName exe_name='%s'", exe_name);
  char *const pkill9[] = {"pkill", "-9", name, NULL};
  char *const killall9[] = {"killall", "-9", name, NULL};
  (void)x11_run_status(pkill9, NULL, false);
  (void)x11_run_status(killall9, NULL, false);
  free(name);
  return true;
}

bool Platform_LaunchBrowserAtUrl(const char *url, bool new_window) {
  char full_url[2048];
  char browser_tok[512];
  size_t tok_len = UsedBrowser ? strcspn(UsedBrowser, " \t") : 0;
  if (tok_len >= sizeof(browser_tok))
    tok_len = sizeof(browser_tok) - 1;
  if (UsedBrowser)
    memcpy(browser_tok, UsedBrowser, tok_len);
  browser_tok[tok_len] = '\0';
  bool have_browser = tok_len > 0 && x11_cmd_exists(browser_tok);
  if (!have_browser)
    return false;
  if (string_starts_with_ci(url, "https://")) {
    snprintf(full_url, sizeof(full_url), "%s", url);
  } else {
    snprintf(full_url, sizeof(full_url), "https://%s", url);
  }
  return x11_launch_browser(UsedBrowser, full_url, new_window);
}

bool Platform_QueryBrowser(const char *query) {
  if (!query || !query[0])
    return false;

  char url[2048];
  url_build_search_url(UsedSearchEngine, query, url, sizeof(url));
  bool ok = x11_launch_browser(UsedBrowser, url, false);
  log_info("Platform_QueryBrowser query='%s'", query);
  return ok;
}

char *Platform_GetClipboardEntry(void) {
  static long long next_in_ms = 0;
  static int fail_streak = 0;
  static unsigned long last_owner = 0;
  static bool owner_seen = false;
  long long now = Platform_GetWallClockMs();
  x11_clipboard_backend_init();
  bool wayland = x11_clipboard_backend_is_wayland();
  unsigned long owner = wayland ? 1 : x11_clipboard_owner();
  if (!owner_seen || owner != last_owner) {
    owner_seen = true;
    last_owner = owner;
    fail_streak = 0;
    next_in_ms = 0;
  }
  if (owner == 0)
    return NULL;
  if (fail_streak > 0 && now < next_in_ms) {
    return NULL;
  }
  char *out = x11_clipboard_backend_get_text();
  if (!out) {
    fail_streak++;
    if (fail_streak > 4)
      fail_streak = 4;
    next_in_ms = now + (200LL << fail_streak);
  } else {
    fail_streak = 0;
    next_in_ms = 0;
  }
  return out;
}

int Platform_GetClipboardImage(unsigned char **out_bytes, size_t *out_len,
                               char **out_mime) {
  x11_clipboard_backend_init();
  return x11_clipboard_backend_get_image(out_bytes, out_len, out_mime);
}

bool Platform_PasteContent(const char *content) {
  log_info("Platform_PasteContent content length=%zu",
           content ? strlen(content) : 0);
  char *result = wm_paste(content);
  bool ok = result != NULL;
  free(result);
  return ok;
}

static bool x11_compiler_probe(const char *cc) {
  char src[4096], dll[4096];
  const char *tmp = getenv("TMPDIR");
  if (!tmp || !tmp[0])
    tmp = "/tmp";
  snprintf(src, sizeof(src), "%s/skald_cc_probe_%d.c", tmp, (int)getpid());
  snprintf(dll, sizeof(dll), "%s/skald_cc_probe_%d.so", tmp, (int)getpid());
  FILE *f = fopen(src, "wb");
  if (!f)
    return false;
  fputs("int skald_cc_probe(void) { return 42; }\n", f);
  fclose(f);
  const char *argv[] = {cc, "-shared", "-fPIC", "-o", dll, src, "-lm", NULL};
  int status = -1;
  char *out = Platform_RunArgvCapture(argv, NULL, &status);
  bool ok = out != NULL && status == 0 && access(dll, F_OK) == 0;
  free(out);
  remove(src);
  remove(dll);
  return ok;
}

static const char *x11_compiler_found(void) {
  static const char *cc = NULL;
  if (!cc) {
    const char *candidates[] = {"gcc", "clang", "cc", NULL};
    cc = compiler_find_usable(candidates, x11_compiler_probe);
  }
  return cc;
}

bool Platform_GetFeatureBuildArgv(const char *src, const char *out_tmp,
                                  const char *argv[], size_t argv_cap) {
  const char *cc = x11_compiler_found();
  if (!cc || argv_cap < 15)
    return false;
  size_t n = compiler_argv_base(cc, argv);
  argv[n++] = "-I/usr/include/freetype2";
  argv[n++] = "-I/usr/include/gio-unix-2.0";
  argv[n++] = "-I/usr/include/X11";
  argv[n++] = "-pipe";
  argv[n++] = "-fPIC";
  argv[n++] = "-shared";
  argv[n++] = "-o";
  argv[n++] = out_tmp;
  argv[n++] = src;
  argv[n] = NULL;
  return true;
}

bool Platform_AtomicRename(const char *old_path, const char *new_path) {
  return rename(old_path, new_path) == 0;
}

int64_t Platform_TimerNowTicks(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

int64_t Platform_TimerTickFrequency(void) { return 1000000000LL; }

struct DirIter {
  char dir[MAX_PATH];
  DIR *dh;
};

DirIter *Platform_DirOpen(const char *dir_path) {
  if (!dir_path)
    return NULL;
  DIR *dh = opendir(dir_path);
  if (!dh)
    return NULL;
  DirIter *it = calloc(1, sizeof(*it));
  if (!it) {
    closedir(dh);
    return NULL;
  }
  snprintf(it->dir, sizeof(it->dir), "%s", dir_path);
  it->dh = dh;
  return it;
}

bool Platform_DirNext(DirIter *it, char *name_out, size_t name_cap,
                      bool *is_dir_out) {
  if (!it || !name_out || name_cap == 0 || !is_dir_out)
    return false;
  const struct dirent *ent;
  while ((ent = readdir(it->dh)) != NULL) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
      continue;
    size_t el = strlen(ent->d_name);
    size_t copy_len = el;
    if (copy_len >= name_cap)
      copy_len = name_cap - 1;
    memcpy(name_out, ent->d_name, copy_len);
    name_out[copy_len] = '\0';
    if (ent->d_type == DT_DIR) {
      *is_dir_out = true;
    } else if (ent->d_type != DT_UNKNOWN && ent->d_type != DT_LNK) {
      *is_dir_out = false;
    } else {
      struct stat st;
      *is_dir_out = fstatat(dirfd(it->dh), ent->d_name, &st, 0) == 0 &&
                    S_ISDIR(st.st_mode);
    }
    return true;
  }
  return false;
}

void Platform_DirClose(DirIter *it) {
  if (!it)
    return;
  if (it->dh)
    closedir(it->dh);
  free(it);
}

FontMetrics Platform_GetFontMetrics(int font_size) {
  if (font_size <= 0)
    font_size = FontSize;
  Display *dpy = x11_get_display();
  if (!dpy)
    return Platform_FontMetricsFallback(font_size);
  FontHandle font = x11_create_font_on_display(dpy, font_size, UsedFont);
  const XftFont *xf = FH_TO_XFT(font);
  FontMetrics m =
      xf ? Platform_FontMetricsMake(xf->ascent, xf->descent,
                             xf->height - (xf->ascent + xf->descent))
         : Platform_FontMetricsFallback(font_size);
  Platform_DestroyFont(font);
  return m;
}

int Platform_GetTextLineHeight(int font_size) {
  return Platform_GetFontMetrics(font_size).line_height;
}

void Platform_PrewarmBackgroundPixmap(void) {
  Display *dpy = x11_get_display();
  if (!dpy) {
    return;
  }
  x11_bg_image_prewarm(dpy, PromptW, PromptH);
  Window _pw = x11_create_prompt_window(&(X11CreatePromptWindow){
      .dpy = dpy, .x = 0, .y = 0, .w = PromptW, .h = PromptH});
  if (_pw != None) {
    x11_get_cached_background(dpy, _pw, PromptW, PromptH);
    XDestroyWindow(dpy, _pw);
  }
}
