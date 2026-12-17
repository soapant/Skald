#ifndef DRAW_H
#define DRAW_H

#include "core/types.h"
#include "core/types/window.h"

#define RECT_RAW_UNPACK(spec)                                                  \
  int x = (spec).x;                                                            \
  int y = (spec).y;                                                            \
  int w = (spec).w;                                                            \
  int h = (spec).h;                                                            \
  unsigned long color = (spec).color;                                          \
  int radius = (spec).radius;                                                  \
  bool rounded = (spec).rounded;                                               \
  bool opaque = (spec).opaque;                                                 \
  float thickness = (spec).thickness;                                          \
  bool filled = (spec).filled;                                                 \
  float angle = (spec).angle

void Platform_FlushDraw(void);

void Platform_DrawPromptEditbox(PromptState *state);
void Platform_DrawPromptEditText(PromptState *state);
void Platform_DrawPromptEditCursor(PromptState *state);
bool Platform_WindowToRoot(WindowHandle h, int *out_x, int *out_y);
bool Platform_SetWindowRounded(WindowHandle win, bool rounded, int radius);

typedef struct {
  const char *path;
  int x;
  int y;
  int w;
  int h;
} PlatformDrawImageAt;

bool Platform_DrawImageAt(PlatformDrawImageAt *argspec);
bool Platform_GetImageSize(const char *path, int *w, int *h);
ImageBuffer *Platform_CaptureWindowByTitle(const char *title);
ImageBuffer *Platform_CaptureWindowById(const char *id);
void Platform_FreeImage(ImageBuffer *image);

typedef struct {
  const ImageBuffer *image;
  int x;
  int y;
  int w;
  int h;
  float rotation;
  ColorRef tint;
  bool flip_x;
  bool flip_y;
} PlatformDrawImageBuffer;

bool Platform_DrawImageBuffer(PlatformDrawImageBuffer *argspec);

#define COLOR_AUTO (~0UL)

typedef struct {
  int x, y, w, h;
  unsigned long color;
  int radius;
  bool rounded;
  bool opaque;
  float thickness;
  bool filled;
  float angle;
} DrawRectRawSpec;

typedef struct {
  int x1, y1, x2, y2, x3, y3;
  unsigned long color;
  bool opaque;
  float thickness;
  bool filled;
  float angle;
} DrawTriangleRawSpec;

typedef struct {
  int x1, y1, x2, y2;
  unsigned long color;
  float thickness;
} DrawLineRaw;

typedef struct {
  int cx, cy;
  int radius;
  unsigned long color;
  float thickness;
  bool filled;
} DrawCircleRaw;

typedef struct {
  int x, y;
  const char *text;
  unsigned long color;
  FontHandle font;
  const char *align;
  int pad;
  int font_size;
  float angle;
} DrawTextRaw;

typedef struct {
  int x, y, w, h;
  const char *text;
  unsigned long color;
  FontHandle font;
  int font_size;
} DrawTextCentered;

typedef struct {
  int x, y;
  const char *text;
  int len;
  unsigned long color;
  int font_size;
} DrawTextLine;

typedef struct {
  int y, width;
} DrawPromptSeparator;

typedef struct {
  const char *text;
  int len;
  int font_size;
} MeasureTextWidth;

bool Platform_DrawRectRaw(DrawRectRawSpec spec);
bool Platform_DrawTriangleRaw(DrawTriangleRawSpec spec);
bool Platform_DrawLineRaw(DrawLineRaw spec);
bool Platform_DrawCircleRaw(DrawCircleRaw spec);
bool Platform_DrawTextRaw(DrawTextRaw spec);
void Platform_DrawTextCentered(DrawTextCentered spec);

int Platform_MeasureTextWidth(MeasureTextWidth spec);
bool Platform_DrawTextLine(DrawTextLine spec);

void Platform_GetTextLayoutMetrics(int *line_h, int *row_h, int *list_top);

typedef struct {
  int ascent;
  int descent;
  int leading;
  int line_height;
} FontMetrics;

FontMetrics Platform_GetFontMetrics(int font_size);
int Platform_GetTextLineHeight(int font_size);

static inline FontMetrics Platform_FontMetricsMake(int ascent, int descent,
                                                   int leading) {
  FontMetrics m;
  m.ascent = ascent > 0 ? ascent : 0;
  m.descent = descent > 0 ? descent : 0;
  m.leading = leading > 0 ? leading : 0;
  m.line_height = m.ascent + m.descent + m.leading;
  return m;
}

static inline FontMetrics Platform_FontMetricsFallback(int font_size) {
  int px = font_size > 0 ? font_size : 16;
  int ascent = (px * 4) / 5;
  return Platform_FontMetricsMake(ascent, px - ascent, 0);
}

#endif
