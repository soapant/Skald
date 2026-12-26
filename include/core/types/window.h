#ifndef WINDOW_H
#define WINDOW_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef struct ListBox ListBox;
#if defined(__linux__)
typedef struct _XDisplay Display;
typedef struct _XftFont XftFont;
#endif

typedef struct WindowHandle {
#if defined(_WIN32)
  void *hwnd;
#elif defined(__linux__)
  unsigned long xid;
#endif
  char id[256];
} WindowHandle;

typedef struct FontHandle {
#if defined(_WIN32)
  void *hfont;
#elif defined(__linux__)
  XftFont *xfont;
  Display *dpy;
#endif
} FontHandle;

#define WH_NULL ((WindowHandle){0})

static inline WindowHandle WH_FROM_ID(const char *s) {
  WindowHandle h = WH_NULL;
  if (s)
    snprintf(h.id, sizeof(h.id), "%s", s);
  return h;
}

#define WH_TO_ID(h) ((h).id)
#define WH_HAS_ID(h) ((h).id[0] != '\0')

#if defined(_WIN32)
#define WH_FROM_HWND(h) ((WindowHandle){.hwnd = (void *)(h)})
#define WH_TO_HWND(h) ((h).hwnd)
#define WH_EQUALS(a, b)                                                        \
  (WH_HAS_ID(a) || WH_HAS_ID(b)                                                \
       ? (WH_HAS_ID(a) && WH_HAS_ID(b) && !strcmp((a).id, (b).id))             \
       : (a).hwnd == (b).hwnd)
#elif defined(__linux__)
#define WH_FROM_XID(x) ((WindowHandle){.xid = (unsigned long)(x)})
#define WH_TO_XID(h) ((h).xid)
#define WH_EQUALS(a, b)                                                        \
  (WH_HAS_ID(a) || WH_HAS_ID(b)                                                \
       ? (WH_HAS_ID(a) && WH_HAS_ID(b) && !strcmp((a).id, (b).id))             \
       : (a).xid == (b).xid)
#endif

#define FH_NULL ((FontHandle){0})

#if defined(_WIN32)
#define FH_FROM_HFONT(h) ((FontHandle){.hfont = (void *)(h)})
#define FH_TO_HFONT(h) ((h).hfont)
#elif defined(__linux__)
#define FH_TO_XFT(h) ((h).xfont)
#define FH_TO_DPY(h) ((h).dpy)
#endif

typedef struct {
  int x, y, w, h;
  int item_height;
} WindowLayout;

typedef struct {
  WindowHandle hwnd;
  char title[256];
  char exe[256];
} WindowData;

typedef struct {
  size_t r, g, b;
} RgbColor;

typedef struct {
  int x, y, w, h;
  unsigned long color;
  float thickness;
  bool transparent;
  bool filled;
  int radius;
  bool rounded;
  float angle;
  bool border;
} DrawRect;

typedef struct {
  int x1, y1, x2, y2, x3, y3;
  unsigned long color;
  float thickness;
  bool transparent;
  bool filled;
  float angle;
  bool border;
} DrawTriangle;

typedef struct {
  int x1, y1, x2, y2;
  unsigned long color;
  float thickness;
} Line;

typedef struct {
  int x, y, radius;
  unsigned long color;
  float thickness;
  bool filled;
} Circle;

typedef struct {
  char **windows;
  int count;
} WindowList;

typedef struct {
  uint64_t ticks;
} Timer;

typedef struct {
  ListBox *lb;
  const char **items;
  int count;
  int x;
  int y;
  int w;
  int h;
  int item_height;
} List;

typedef enum {
  SNAP_LEFT,
  SNAP_RIGHT,
  SNAP_TOP,
  SNAP_BOTTOM,
  SNAP_TOP_LEFT,
  SNAP_TOP_RIGHT,
  SNAP_BOTTOM_LEFT,
  SNAP_BOTTOM_RIGHT,
} SnapPreset;

#endif
