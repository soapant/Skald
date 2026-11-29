#include "core/clipboard_history.h"
#include "helpers/helpers_fs.h"
#include "platform/platform.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CLIPBOARD_HISTORY_MAX 64

const unsigned char PNG_MAGIC[8] = {0x89, 0x50, 0x4E, 0x47,
                                    0x0D, 0x0A, 0x1A, 0x0A};

static ClipboardHistory clipboard_history = {0};

static void clipboard_entry_free(ClipboardEntry *e) {
  if (!e)
    return;
  free(e->text);
  e->text = NULL;
  free(e->image_path);
  e->image_path = NULL;
}

static bool clipboard_history_push(ClipboardEntry e) {
  ClipboardHistory *h = &clipboard_history;
  if (h->count >= CLIPBOARD_HISTORY_MAX) {
    clipboard_entry_free(&h->entries[0]);
    memmove(h->entries, h->entries + 1, (h->count - 1) * sizeof(h->entries[0]));
    h->count--;
  }
  if (h->count >= h->capacity) {
    size_t ncap = h->capacity ? h->capacity * 2 : 16;
    if (ncap > CLIPBOARD_HISTORY_MAX)
      ncap = CLIPBOARD_HISTORY_MAX;
    ClipboardEntry *n = realloc(h->entries, ncap * sizeof(*n));
    if (!n) {
      clipboard_entry_free(&e);
      return false;
    }
    h->entries = n;
    h->capacity = ncap;
  }
  h->entries[h->count++] = e;
  return true;
}

void clipboard_png_dims(const unsigned char *png, size_t len, uint32_t *out_w,
                        uint32_t *out_h) {
  if (out_w)
    *out_w = 0;
  if (out_h)
    *out_h = 0;
  if (!png || len < 24)
    return;
  if (memcmp(png, PNG_MAGIC, 8) != 0)
    return;
  if (memcmp(png + 12, "IHDR", 4) != 0)
    return;
  uint32_t w = ((uint32_t)png[16] << 24) | ((uint32_t)png[17] << 16) |
               ((uint32_t)png[18] << 8) | png[19];
  uint32_t h = ((uint32_t)png[20] << 24) | ((uint32_t)png[21] << 16) |
               ((uint32_t)png[22] << 8) | png[23];
  if (out_w)
    *out_w = w;
  if (out_h)
    *out_h = h;
}

ClipboardImageFormat clipboard_image_format(const unsigned char *buf,
                                            size_t len) {
  if (!buf)
    return CLIPBOARD_FMT_UNKNOWN;
  if (len >= 8 && memcmp(buf, PNG_MAGIC, 8) == 0)
    return CLIPBOARD_FMT_PNG;
  if (len >= 3 && buf[0] == 0xFF && buf[1] == 0xD8 && buf[2] == 0xFF)
    return CLIPBOARD_FMT_JPEG;
  if (len >= 6 && memcmp(buf, "GIF8", 4) == 0)
    return CLIPBOARD_FMT_GIF;
  if (len >= 2 && buf[0] == 0x42 && buf[1] == 0x4D)
    return CLIPBOARD_FMT_BMP;
  return CLIPBOARD_FMT_UNKNOWN;
}

const char *clipboard_image_mime(ClipboardImageFormat fmt) {
  switch (fmt) {
  case CLIPBOARD_FMT_PNG:
    return "image/png";
  case CLIPBOARD_FMT_JPEG:
    return "image/jpeg";
  case CLIPBOARD_FMT_GIF:
    return "image/gif";
  case CLIPBOARD_FMT_BMP:
    return "image/bmp";
  default:
    return NULL;
  }
}

static void clipboard_jpeg_dims(const unsigned char *buf, size_t len,
                                uint32_t *out_w, uint32_t *out_h) {
  size_t i = 2;
  while (i + 3 < len) {
    if (buf[i] != 0xFF) {
      i++;
      continue;
    }
    unsigned char marker = buf[i + 1];
    if (marker == 0xFF) {
      i++;
      continue;
    }
    if (marker == 0xD8 || marker == 0x01 ||
        (marker >= 0xD0 && marker <= 0xD7)) {
      i += 2;
      continue;
    }
    if (marker == 0xD9 || marker == 0xDA)
      return;
    size_t seg = ((size_t)buf[i + 2] << 8) | buf[i + 3];
    if (seg < 2)
      return;
    int is_sof = (marker >= 0xC0 && marker <= 0xC3) ||
                 (marker >= 0xC5 && marker <= 0xC7) ||
                 (marker >= 0xC9 && marker <= 0xCB) ||
                 (marker >= 0xCD && marker <= 0xCF);
    if (is_sof) {
      if (i + 9 > len)
        return;
      uint32_t h = ((uint32_t)buf[i + 5] << 8) | buf[i + 6];
      uint32_t w = ((uint32_t)buf[i + 7] << 8) | buf[i + 8];
      if (out_w)
        *out_w = w;
      if (out_h)
        *out_h = h;
      return;
    }
    i += 2 + seg;
  }
}

static void clipboard_gif_dims(const unsigned char *buf, size_t len,
                               uint32_t *out_w, uint32_t *out_h) {
  if (len < 10)
    return;
  uint32_t w = (uint32_t)buf[6] | ((uint32_t)buf[7] << 8);
  uint32_t h = (uint32_t)buf[8] | ((uint32_t)buf[9] << 8);
  if (out_w)
    *out_w = w;
  if (out_h)
    *out_h = h;
}

static void clipboard_bmp_dims(const unsigned char *buf, size_t len,
                               uint32_t *out_w, uint32_t *out_h) {
  if (len < 26)
    return;
  int32_t w = (int32_t)((uint32_t)buf[18] | ((uint32_t)buf[19] << 8) |
                        ((uint32_t)buf[20] << 16) | ((uint32_t)buf[21] << 24));
  int32_t h = (int32_t)((uint32_t)buf[22] | ((uint32_t)buf[23] << 8) |
                        ((uint32_t)buf[24] << 16) | ((uint32_t)buf[25] << 24));
  if (out_w)
    *out_w = (w > 0) ? (uint32_t)w : 0u;
  if (out_h)
    *out_h = (h < 0) ? (uint32_t)(-h) : (uint32_t)h;
}

void clipboard_image_dims(const unsigned char *buf, size_t len, uint32_t *out_w,
                          uint32_t *out_h) {
  if (out_w)
    *out_w = 0;
  if (out_h)
    *out_h = 0;
  if (!buf)
    return;
  switch (clipboard_image_format(buf, len)) {
  case CLIPBOARD_FMT_PNG:
    clipboard_png_dims(buf, len, out_w, out_h);
    break;
  case CLIPBOARD_FMT_JPEG:
    clipboard_jpeg_dims(buf, len, out_w, out_h);
    break;
  case CLIPBOARD_FMT_GIF:
    clipboard_gif_dims(buf, len, out_w, out_h);
    break;
  case CLIPBOARD_FMT_BMP:
    clipboard_bmp_dims(buf, len, out_w, out_h);
    break;
  default:
    break;
  }
}

char *clipboard_path_to_uri_list(const char *path) {
  if (!path || path[0] == 0)
    return NULL;
  static const char hex[] = "0123456789ABCDEF";
  size_t n = strlen(path);
  char *out = (char *)malloc(n * 3 + 16);
  if (!out)
    return NULL;
  size_t o = 0;
  memcpy(out, "file://", 7);
  o = 7;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)path[i];
    int unreserved = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                     (c >= '0' && c <= '9') || c == '-' || c == '.' ||
                     c == '_' || c == '~' || c == '/';
    if (unreserved) {
      out[o++] = (char)c;
    } else {
      out[o++] = '%';
      out[o++] = hex[c >> 4];
      out[o++] = hex[c & 0xF];
    }
  }
  out[o++] = '\r';
  out[o++] = '\n';
  out[o] = '\0';
  return out;
}

bool clipboard_history_push_text(const char *text) {
  ClipboardEntry e = {0};
  e.type = CLIPBOARD_TEXT;
  e.timestamp = (uint64_t)time(NULL);
  e.text = text ? strdup(text) : NULL;
  if (text && !e.text)
    return false;
  if (!clipboard_history_push(e))
    return false;
  return true;
}

bool clipboard_history_push_image(const char *path) {
  ClipboardEntry e = {0};
  e.type = CLIPBOARD_IMAGE;
  e.timestamp = (uint64_t)time(NULL);
  e.image_path = path ? strdup(path) : NULL;
  if (path && !e.image_path)
    return false;
  if (!clipboard_history_push(e))
    return false;
  return true;
}

#if defined(_WIN32)
#define CLIPBOARD_PATH_SEP '\\'
#else
#define CLIPBOARD_PATH_SEP '/'
#endif

static const char *clipboard_image_ext(ClipboardImageFormat fmt) {
  switch (fmt) {
  case CLIPBOARD_FMT_PNG:
    return "png";
  case CLIPBOARD_FMT_JPEG:
    return "jpg";
  case CLIPBOARD_FMT_GIF:
    return "gif";
  case CLIPBOARD_FMT_BMP:
    return "bmp";
  default:
    return NULL;
  }
}

static bool clipboard_file_matches_bytes(const char *path,
                                         const unsigned char *bytes,
                                         size_t len) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return false;
  }
  long n = ftell(f);
  if (n < 0 || (unsigned long)n != len) {
    fclose(f);
    return false;
  }
  rewind(f);
  unsigned char buf[65536];
  size_t off = 0;
  while (off < len) {
    size_t want = len - off;
    if (want > sizeof(buf))
      want = sizeof(buf);
    size_t got = fread(buf, 1, want, f);
    if (got != want || memcmp(buf, bytes + off, got) != 0) {
      fclose(f);
      return false;
    }
    off += got;
  }
  fclose(f);
  return true;
}

static bool clipboard_has_image_bytes(const unsigned char *bytes, size_t len) {
  for (size_t i = 0; i < clipboard_history.count; i++) {
    const ClipboardEntry *e = &clipboard_history.entries[i];
    if (e->type == CLIPBOARD_IMAGE && e->image_path &&
        clipboard_file_matches_bytes(e->image_path, bytes, len))
      return true;
  }
  return false;
}

static char *clipboard_save_image_bytes(const unsigned char *bytes, size_t len,
                                        const char *mime) {
  ClipboardImageFormat fmt = clipboard_image_format(bytes, len);
  const char *ext = clipboard_image_ext(fmt);
  if (!ext)
    return NULL;
  (void)mime;

  char base[1024];
  if (!data_dir(base, sizeof(base)))
    return NULL;
  char dir[1200];
  if (snprintf(dir, sizeof(dir), "%s%cclipboard", base,
               CLIPBOARD_PATH_SEP) >= (int)sizeof(dir))
    return NULL;
  if (!Platform_MkdirIfNotExists(dir))
    return NULL;

  static unsigned long long seq = 0;
  char path[1400];
  for (int attempt = 0; attempt < 1000; attempt++) {
    unsigned long long ms = Platform_GetWallClockMs();
    int n = snprintf(path, sizeof(path),
                     "%s%cclip_%llu_%llu_%04d.%s", dir, CLIPBOARD_PATH_SEP,
                     ms, seq++, attempt, ext);
    if (n < 0 || (size_t)n >= sizeof(path))
      return NULL;
    FILE *f = fopen(path, "wxb");
    if (!f) {
      if (errno == EEXIST)
        continue;
      return NULL;
    }
    bool ok = fwrite(bytes, 1, len, f) == len;
    if (fclose(f) != 0)
      ok = false;
    if (!ok) {
      remove(path);
      return NULL;
    }
    return strdup(path);
  }
  return NULL;
}

bool clipboard_history_push_image_bytes(const unsigned char *bytes, size_t len,
                                        const char *mime, bool *out_added) {
  if (out_added)
    *out_added = false;
  if (!bytes || !len || clipboard_image_format(bytes, len) == CLIPBOARD_FMT_UNKNOWN)
    return false;

  if (clipboard_has_image_bytes(bytes, len))
    return true;

  char *path = clipboard_save_image_bytes(bytes, len, mime);
  if (!path)
    return false;
  if (!clipboard_history_push_image(path)) {
    free(path);
    return false;
  }
  free(path);
  if (out_added)
    *out_added = true;
  return true;
}

size_t clipboard_history_count(void) { return clipboard_history.count; }

ClipboardHistory clipboard_history_get_all(void) { return clipboard_history; }

const ClipboardEntry *clipboard_history_get(size_t index) {
  if (index >= clipboard_history.count)
    return NULL;
  return &clipboard_history.entries[index];
}

void clipboard_clear_history(void) {
  for (size_t i = 0; i < clipboard_history.count; i++)
    clipboard_entry_free(&clipboard_history.entries[i]);
  free(clipboard_history.entries);
  clipboard_history.entries = NULL;
  clipboard_history.count = 0;
  clipboard_history.capacity = 0;
}

bool clipboard_set_path(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n <= 0) {
    fclose(f);
    return 0;
  }
  if (n > (32 * 1024 * 1024)) {
    fclose(f);
    return Platform_SetFileToClipboard(path);
  }
  unsigned char *buf = malloc((size_t)n);
  if (!buf) {
    fclose(f);
    return 0;
  }
  size_t got = fread(buf, 1, (size_t)n, f);
  fclose(f);
  if (got != (size_t)n) {
    free(buf);
    return 0;
  }
  if (clipboard_image_format(buf, (size_t)n) == CLIPBOARD_FMT_UNKNOWN) {
    free(buf);
    return Platform_SetFileToClipboard(path);
  }
  bool ok = Platform_CopyImageToClipboard(buf, (size_t)n);
  free(buf);
  if (ok)
    clipboard_history_push_image(path);
  return ok;
}
