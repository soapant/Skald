#include "helpers/win32/raw_draw_win32.h"
#include "helpers/win32/common_ui_win32.h"
#include "helpers/helpers_misc.h"
#include <limits.h>
#include <math.h>

static int win32_rotate_begin(HDC hdc, float angle, float cx, float cy);
static void win32_rotate_end(HDC hdc, int saved);

bool Platform_SetWindowRounded(WindowHandle win, bool rounded, int radius) {
  HWND hwnd = WH_TO_HWND(win);
  if (!hwnd || !IsWindow(hwnd))
    return false;
  RECT rc;
  GetWindowRect(hwnd, &rc);
  int w = rc.right - rc.left;
  int h = rc.bottom - rc.top;
  if (w <= 0 || h <= 0)
    return false;
  win32_apply_rounded(&(Win32ApplyRounded){
      .hwnd = hwnd, .w = w, .h = h, .rounded = rounded, .radius = radius});
  return true;
}

bool Platform_PrewarmImage(char *path) {
  if (!path || !path[0])
    return false;
  HDC screen = win32_screen_dc();
  if (!screen)
    return false;
  void *bmp = win32_img_cache_get(&(Win32ImgCacheGet){.path = path,
                                                      .screen = screen,
                                                      .w = FontSize,
                                                      .h = FontSize,
                                                      .out_dc = NULL,
                                                      .out_opaque = NULL});
  if (bmp == WIN32_IMG_FAILED)
    return false;
  if (!bmp) {
    HBITMAP dib = NULL;
    HDC dc = NULL;
    bool opaque = false;
    bmp = win32_load_scaled_bitmap(
        &(Win32LoadScaledBitmap){.path = path,
                                 .w = FontSize,
                                 .h = FontSize,
                                 .out_dib = &dib,
                                 .out_dc = &dc,
                                 .out_opaque = &opaque});
    win32_img_cache_put(&(Win32ImgCachePut){.path = path,
                                            .screen = screen,
                                            .w = FontSize,
                                            .h = FontSize,
                                            .img = bmp,
                                            .dib = dib,
                                            .dc = dc,
                                            .opaque = opaque});
  }
  return bmp != NULL;
}

static void win32_draw_text_prep(int sx, int sy, unsigned long c, int *x_out,
                                 int *y_out, unsigned long *color_out) {
  *x_out = sx;
  *y_out = sy;
  draw_state_offset(x_out, y_out);
  *color_out = c != COLOR_AUTO ? rgb_to_hex(c) : COLOR_TEXT;
}

bool Platform_WindowToRoot(WindowHandle h, int *out_x, int *out_y) {
  HWND w = WH_TO_HWND(h);
  if (!w || !IsWindow(w))
    return false;
  POINT pt;
  pt.x = 0;
  pt.y = 0;
  if (!ClientToScreen(w, &pt))
    return false;
  if (out_x)
    *out_x = (int)pt.x;
  if (out_y)
    *out_y = (int)pt.y;
  return true;
}

static bool win32_draw_text_raw_inner(DrawTextRaw spec) {
  if (!spec.text || !g_draw_hdc)
    return false;
  int x = 0, y = 0;
  unsigned long color = 0;
  win32_draw_text_prep(spec.x, spec.y, spec.color, &x, &y, &color);
  const char *a = spec.align ? spec.align : "CENTER";
  HFONT old = NULL;
  int tlen = (int)strlen(spec.text);
  int wlen = 0;
  wchar_t *wide = win32_widen(spec.text, tlen, &wlen);
  if (!wide)
    return false;
  int dy = 0;
  HFONT hfont =
      spec.font.hfont
          ? spec.font.hfont
          : win32_font_for_text(&(Win32FontForText){.wide = wide,
                                                    .len = wlen,
                                                    .font_size = spec.font_size,
                                                    .out_old = &old,
                                                    .out_dy = &dy});
  if (!hfont)
    hfont = win32_sized_font(spec.font_size);
  if (!old && hfont)
    old = (HFONT)SelectObject(g_draw_hdc, hfont);

  int y_draw = y + dy;
  if (draw_state_get()->win32_widget_surface) {
    TEXTMETRICW tm = {0};
    if (GetTextMetricsW(g_draw_hdc, &tm))
      y_draw -= (int)tm.tmInternalLeading - 1;
  }
  SetBkMode(g_draw_hdc, TRANSPARENT);
  SetTextColor(g_draw_hdc, color);
  bool centered = string_contains_ci(a, "CENTER");
  bool right = !centered && string_contains_ci(a, "RIGHT");
  bool measuring = draw_state_get()->measuring;
  bool rotated = spec.angle != 0.0f;
  SIZE msz;
  msz.cx = 0;
  msz.cy = 0;
  if (measuring || centered || right || rotated) {
    if (dy != 0) {
      HFONT nf = win32_sized_font(spec.font_size);
      if (!nf)
        nf = win32_sized_font(spec.font_size);
      if (nf) {
        HFONT t2 = (HFONT)SelectObject(g_draw_hdc, nf);
        GetTextExtentPoint32W(g_draw_hdc, wide, wlen, &msz);
        SelectObject(g_draw_hdc, t2);
      } else {
        GetTextExtentPoint32W(g_draw_hdc, wide, wlen, &msz);
      }
    } else {
      GetTextExtentPoint32W(g_draw_hdc, wide, wlen, &msz);
    }
  }
  if (measuring) {
    int bx = x;
    if (centered)
      bx = x - msz.cx / 2;
    else if (right)
      bx = x - msz.cx;
    draw_measure_track(bx, y, msz.cx, msz.cy);
  }
  if (!centered && !right) {
    int x0 = spec.pad ? spec.pad : x;
    if (measuring)
      draw_measure_track(x0, y, msz.cx, msz.cy);
    if (rotated) {
      int saved = win32_rotate_begin(g_draw_hdc, spec.angle, x0 + msz.cx / 2.0f,
                                     y_draw + msz.cy / 2.0f);
      TextOutW(g_draw_hdc, x0, y_draw, wide, wlen);
      win32_rotate_end(g_draw_hdc, saved);
    } else {
      TextOutW(g_draw_hdc, x0, y_draw, wide, wlen);
    }
    free(wide);
    if (old)
      SelectObject(g_draw_hdc, old);
    return true;
  }
  int box = (spec.pad == 0) ? x : 0;
  int x0;
  if (centered) {
    x0 = box > 0 ? (box - msz.cx) / 2
                 : spec.pad + (PROMPT_WRAP_BOX_CENTER - msz.cx) / 2;
  } else {
    x0 = box > 0 ? box - msz.cx : PROMPT_WRAP_BOX_RIGHT - msz.cx - spec.pad;
  }
  if (rotated) {
    int saved = win32_rotate_begin(g_draw_hdc, spec.angle, x0 + msz.cx / 2.0f,
                                   y_draw + msz.cy / 2.0f);
    TextOutW(g_draw_hdc, x0, y_draw, wide, wlen);
    win32_rotate_end(g_draw_hdc, saved);
  } else {
    TextOutW(g_draw_hdc, x0, y_draw, wide, wlen);
  }
  free(wide);
  if (old)
    SelectObject(g_draw_hdc, old);
  return true;
}

bool Platform_DrawTextRaw(DrawTextRaw spec) {
  const DrawCanvas *ds = draw_state_get();
  bool clip_x = ds->clip_x1 > ds->clip_x0;
  bool clip_y = ds->clip_y1 > ds->clip_y0;
  if ((!clip_x && !clip_y) || !g_draw_hdc)
    return win32_draw_text_raw_inner(spec);
  int x0 = clip_x ? ds->clip_x0 : INT_MIN / 2;
  int y0 = clip_y ? ds->clip_y0 : INT_MIN / 2;
  int x1 = clip_x ? ds->clip_x1 : INT_MAX / 2;
  int y1 = clip_y ? ds->clip_y1 : INT_MAX / 2;
  int saved = SaveDC(g_draw_hdc);
  IntersectClipRect(g_draw_hdc, x0, y0, x1, y1);
  bool ok = win32_draw_text_raw_inner(spec);
  RestoreDC(g_draw_hdc, saved);
  return ok;
}

void Platform_DrawTextCentered(DrawTextCentered spec) {
  if (!spec.text || !g_draw_hdc) {
    return;
  }
  HFONT hfont =
      spec.font.hfont ? spec.font.hfont : win32_sized_font(spec.font_size);
  HFONT old = hfont ? (HFONT)SelectObject(g_draw_hdc, hfont) : NULL;
  TEXTMETRICW tm = {0};
  GetTextMetricsW(g_draw_hdc, &tm);
  int ascent = tm.tmAscent;
  int descent = tm.tmDescent;
  int line_height = ascent + descent;
  draw_text_centered_impl(&spec, line_height);
  if (old)
    SelectObject(g_draw_hdc, old);
}

int Platform_MeasureTextWidth(MeasureTextWidth spec) {
  if (!spec.text || spec.len <= 0)
    return 0;
  if (!g_draw_hdc)
    return spec.len * (spec.font_size > 0 ? spec.font_size : 16) / 2;
  int wlen = 0;
  wchar_t *wide = win32_widen(spec.text, spec.len, &wlen);
  if (!wide)
    return 0;
  HFONT old = NULL;
  HFONT hfont =
      win32_font_for_text(&(Win32FontForText){.wide = wide,
                                              .len = wlen,
                                              .font_size = spec.font_size,
                                              .out_old = &old,
                                              .out_dy = NULL});
  if (!hfont)
    hfont = win32_sized_font(spec.font_size);
  SIZE sz;
  sz.cx = 0;
  GetTextExtentPoint32W(g_draw_hdc, wide, wlen, &sz);
  if (old)
    SelectObject(g_draw_hdc, old);
  free(wide);
  return sz.cx;
}

bool Platform_DrawTextLine(DrawTextLine spec) {
  if (!spec.text || spec.len <= 0 || !g_draw_hdc)
    return false;
  int x = 0, y = 0;
  unsigned long color = 0;
  win32_draw_text_prep(spec.x, spec.y, spec.color, &x, &y, &color);
  int wlen = 0;
  wchar_t *wide = win32_widen(spec.text, spec.len, &wlen);
  if (!wide)
    return false;
  HFONT hfont = win32_sized_font(spec.font_size);
  HFONT old = hfont ? (HFONT)SelectObject(g_draw_hdc, hfont) : NULL;
  SetBkMode(g_draw_hdc, TRANSPARENT);
  SetTextColor(g_draw_hdc, color);
  TextOutW(g_draw_hdc, x, y, wide, wlen);
  if (old)
    SelectObject(g_draw_hdc, old);
  free(wide);
  return true;
}

static bool draw_rect_raw_body(DrawRectRawSpec spec);

static bool win32_draw_rounded_rect(int x, int y, int w, int h, int radius,
                                    unsigned long color, bool opaque,
                                    bool filled, int thickness) {
  if (radius <= 0 || w <= 0 || h <= 0 || !g_draw_hdc)
    return false;
  win32_gdip_ensure();
  if (g_gdip_token == 0)
    return false;
  GpGraphics *g = NULL;
  if (GdipCreateFromHDC(g_draw_hdc, &g) != Ok || !g)
    return false;
  GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
  COLORREF cr = win32_resolve_color(color, opaque);
  ARGB argb = 0xFF000000u | ((ARGB)GetRValue(cr) << 16) |
              ((ARGB)GetGValue(cr) << 8) | (ARGB)GetBValue(cr);
  int r = radius;
  if (r * 2 > w)
    r = w / 2;
  if (r * 2 > h)
    r = h / 2;
  float d = (float)(r * 2);
  float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
  bool ok = false;
  GpPath *path = NULL;
  if (GdipCreatePath(FillModeAlternate, &path) == Ok && path) {
    GdipAddPathArc(path, fx, fy, d, d, 180.0f, 90.0f);
    GdipAddPathArc(path, fx + fw - d, fy, d, d, 270.0f, 90.0f);
    GdipAddPathArc(path, fx + fw - d, fy + fh - d, d, d, 0.0f, 90.0f);
    GdipAddPathArc(path, fx, fy + fh - d, d, d, 90.0f, 90.0f);
    GdipClosePathFigure(path);
    if (filled) {
      GpSolidFill *brush = NULL;
      if (GdipCreateSolidFill(argb, &brush) == Ok && brush) {
        ok = GdipFillPath(g, brush, path) == Ok;
        GdipDeleteBrush(brush);
      }
    } else {
      GpPen *pen = NULL;
      if (GdipCreatePen1(argb, (REAL)(thickness > 0 ? thickness : 1),
                         UnitPixel, &pen) == Ok &&
          pen) {
        ok = GdipDrawPath(g, pen, path) == Ok;
        GdipDeletePen(pen);
      }
    }
    GdipDeletePath(path);
  }
  GdipDeleteGraphics(g);
  return ok;
}

static float win32_norm_angle(float angle) {
  float a = fmodf(angle, 360.0f);
  if (a < 0.0f)
    a += 360.0f;
  if (a >= 360.0f)
    a -= 360.0f;
  return a;
}

static int win32_rotate_begin(HDC hdc, float angle, float cx, float cy) {
  float a = win32_norm_angle(angle) * (float)(M_PI / 180.0);
  float c = cosf(a), s = sinf(a);
  int saved = SaveDC(hdc);
  if (saved <= 0)
    return 0;
  SetGraphicsMode(hdc, GM_ADVANCED);
  XFORM xf;
  xf.eM11 = c;
  xf.eM12 = s;
  xf.eM21 = -s;
  xf.eM22 = c;
  xf.eDx = cx - c * cx + s * cy;
  xf.eDy = cy - s * cx - c * cy;
  if (!SetWorldTransform(hdc, &xf)) {
    RestoreDC(hdc, saved);
    SetGraphicsMode(hdc, GM_COMPATIBLE);
    return 0;
  }
  return saved;
}

static void win32_rotate_end(HDC hdc, int saved) {
  if (saved > 0)
    RestoreDC(hdc, saved);
  SetGraphicsMode(hdc, GM_COMPATIBLE);
}

bool Platform_DrawRectRaw(DrawRectRawSpec spec) {
  int w = spec.w, h = spec.h;
  float angle = spec.angle;

  if (!g_draw_hdc || w <= 0 || h <= 0) {
    return false;
  }

  const DrawCanvas *ds = draw_state_get();
  int saved_clip = 0;
  if (ds->clip_y1 > ds->clip_y0) {
    saved_clip = SaveDC(g_draw_hdc);
    if (saved_clip)
      IntersectClipRect(g_draw_hdc, 0, ds->clip_y0, 65535, ds->clip_y1);
  }

  bool ok;
  if (angle != 0.0f) {
    int saved =
        win32_rotate_begin(g_draw_hdc, angle, spec.x + ds->off_x + w / 2.0f,
                           spec.y + ds->off_y + h / 2.0f);
    ok = draw_rect_raw_body(spec);
    win32_rotate_end(g_draw_hdc, saved);
  } else {
    ok = draw_rect_raw_body(spec);
  }

  if (saved_clip)
    RestoreDC(g_draw_hdc, saved_clip);
  return ok;
}

static bool draw_rect_raw_body(DrawRectRawSpec spec) {
  RECT_RAW_UNPACK(spec);
  (void)angle;

  if (!g_draw_hdc || w <= 0 || h <= 0) {
    return false;
  }

  x += draw_state_get()->off_x;
  y += draw_state_get()->off_y;

  int corner_w = 0;
  int corner_h = 0;
  if (rounded && radius > 0) {
    int r = radius;
    if (r * 2 > w)
      r = w / 2;
    if (r * 2 > h)
      r = h / 2;

    corner_w = r * 2;
    corner_h = r * 2;
  }

  if (filled || thickness <= 0.0f) {
    int fill_t = filled ? 0 : 1;
    if (filled)
      draw_measure_track(x, y, w, h);
    else
      draw_measure_track(x - fill_t, y - fill_t, w + 2 * fill_t,
                         h + 2 * fill_t);
    if (angle == 0.0f && rounded && radius > 0 &&
        win32_draw_rounded_rect(x, y, w, h, radius, color, opaque, true, 1))
      return true;
    HBRUSH brush = CreateSolidBrush(win32_resolve_color(color, opaque));
    HGDIOBJ old_brush = SelectObject(g_draw_hdc, brush);
    HGDIOBJ old_pen = SelectObject(g_draw_hdc, GetStockObject(NULL_PEN));

    if (corner_w > 0 && corner_h > 0) {
      RoundRect(g_draw_hdc, x, y, x + w, y + h, corner_w, corner_h);
    } else {
      RECT rc;
      rc.left = x;
      rc.top = y;
      rc.right = x + w;
      rc.bottom = y + h;
      FillRect(g_draw_hdc, &rc, brush);
    }

    SelectObject(g_draw_hdc, old_pen);
    SelectObject(g_draw_hdc, old_brush);
    DeleteObject(brush);
    return true;
  }

  int t = draw_thickness_px(thickness);

  draw_measure_track(x - t, y - t, w + 2 * t, h + 2 * t);

  if (angle == 0.0f && rounded && radius > 0 &&
      win32_draw_rounded_rect(x, y, w, h, radius, color, opaque, false, t))
    return true;

  HPEN pen = CreatePen(PS_SOLID, t, win32_resolve_color(color, opaque));
  HGDIOBJ old_pen = SelectObject(g_draw_hdc, pen);
  HGDIOBJ old_br = SelectObject(g_draw_hdc, GetStockObject(NULL_BRUSH));

  RoundRect(g_draw_hdc, x, y, x + w, y + h, corner_w, corner_h);

  SelectObject(g_draw_hdc, old_br);
  SelectObject(g_draw_hdc, old_pen);
  DeleteObject(pen);
  return true;
}

bool Platform_DrawTriangleRaw(DrawTriangleRawSpec spec) {
  if (!g_draw_hdc)
    return false;

  const DrawCanvas *ds = draw_state_get();
  int saved_clip = 0;
  if (ds->clip_y1 > ds->clip_y0) {
    saved_clip = SaveDC(g_draw_hdc);
    if (saved_clip)
      IntersectClipRect(g_draw_hdc, 0, ds->clip_y0, 65535, ds->clip_y1);
  }

  POINT pts[3] = {{spec.x1, spec.y1}, {spec.x2, spec.y2}, {spec.x3, spec.y3}};
  for (int i = 0; i < 3; i++) {
    pts[i].x += ds->off_x;
    pts[i].y += ds->off_y;
  }
  int min_x = pts[0].x, max_x = pts[0].x;
  int min_y = pts[0].y, max_y = pts[0].y;
  for (int i = 1; i < 3; i++) {
    if (pts[i].x < min_x)
      min_x = pts[i].x;
    if (pts[i].x > max_x)
      max_x = pts[i].x;
    if (pts[i].y < min_y)
      min_y = pts[i].y;
    if (pts[i].y > max_y)
      max_y = pts[i].y;
  }
  int t = draw_thickness_px(spec.thickness);
  if (t <= 0)
    t = 1;
  if (spec.filled)
    draw_measure_track(min_x, min_y, max_x - min_x, max_y - min_y);
  else
    draw_measure_track(min_x - t, min_y - t, max_x - min_x + 2 * t,
                       max_y - min_y + 2 * t);

  int saved = 0;
  if (spec.angle != 0.0f) {
    float cx = (float)(spec.x1 + spec.x2 + spec.x3) / 3.0f + (float)ds->off_x;
    float cy = (float)(spec.y1 + spec.y2 + spec.y3) / 3.0f + (float)ds->off_y;
    saved = win32_rotate_begin(g_draw_hdc, spec.angle, cx, cy);
  }

  COLORREF col = win32_resolve_color(spec.color, spec.opaque);
  if (spec.filled) {
    HBRUSH brush = CreateSolidBrush(col);
    HGDIOBJ old_br = SelectObject(g_draw_hdc, brush);
    HGDIOBJ old_pen = SelectObject(g_draw_hdc, GetStockObject(NULL_PEN));
    Polygon(g_draw_hdc, pts, 3);
    SelectObject(g_draw_hdc, old_pen);
    SelectObject(g_draw_hdc, old_br);
    DeleteObject(brush);
  } else {
    HPEN pen = CreatePen(PS_SOLID, t, col);
    HGDIOBJ old_pen = SelectObject(g_draw_hdc, pen);
    HGDIOBJ old_br = SelectObject(g_draw_hdc, GetStockObject(NULL_BRUSH));
    Polygon(g_draw_hdc, pts, 3);
    SelectObject(g_draw_hdc, old_br);
    SelectObject(g_draw_hdc, old_pen);
    DeleteObject(pen);
  }

  if (saved)
    win32_rotate_end(g_draw_hdc, saved);
  if (saved_clip)
    RestoreDC(g_draw_hdc, saved_clip);
  return true;
}

int Platform_GetTextLineHeight(int font_size) {
  if (font_size <= 0)
    font_size = FontSize;
  if (!g_draw_hdc)
    return font_size;
  FontHandle font = Platform_CreateFont(font_size, UsedFont);
  HFONT old = font.hfont ? (HFONT)SelectObject(g_draw_hdc, font.hfont) : NULL;
  TEXTMETRICW tm = {0};
  GetTextMetricsW(g_draw_hdc, &tm);
  if (old)
    SelectObject(g_draw_hdc, old);
  Platform_DestroyFont(font);
  return tm.tmHeight > 0 ? (int)tm.tmHeight : font_size;
}

bool Platform_DrawLineRaw(DrawLineRaw spec) {
  int x1, y1, x2, y2;
  int t = draw_line_prep(&(DrawLinePrep){.spec = &spec,
                                         .off_x = draw_state_get()->off_x,
                                         .off_y = draw_state_get()->off_y,
                                         .x1 = &x1,
                                         .y1 = &y1,
                                         .x2 = &x2,
                                         .y2 = &y2});
  HPEN pen = CreatePen(PS_SOLID, t, win32_colorref(spec.color));
  HGDIOBJ old = SelectObject(g_draw_hdc, pen);
  MoveToEx(g_draw_hdc, x1, y1, NULL);
  LineTo(g_draw_hdc, x2, y2);
  SelectObject(g_draw_hdc, old);
  DeleteObject(pen);
  return true;
}

bool Platform_DrawCircleRaw(DrawCircleRaw spec) {
  if (spec.radius <= 0)
    return false;
  int cx, cy;
  int t = draw_circle_prep(&(DrawCirclePrep){.spec = &spec,
                                             .off_x = draw_state_get()->off_x,
                                             .off_y = draw_state_get()->off_y,
                                             .cx = &cx,
                                             .cy = &cy});
  int left = cx - spec.radius, top = cy - spec.radius;
  int right = cx + spec.radius, bottom = cy + spec.radius;
  if (spec.filled) {
    HBRUSH br = CreateSolidBrush(win32_colorref(spec.color));
    HGDIOBJ old = SelectObject(g_draw_hdc, br);
    HGDIOBJ old_pen = SelectObject(g_draw_hdc, GetStockObject(NULL_PEN));
    Ellipse(g_draw_hdc, left, top, right, bottom);
    SelectObject(g_draw_hdc, old_pen);
    SelectObject(g_draw_hdc, old);
    DeleteObject(br);
  } else {
    HPEN pen = CreatePen(PS_SOLID, t > 0 ? t : 1, win32_colorref(spec.color));
    HGDIOBJ old = SelectObject(g_draw_hdc, pen);
    HGDIOBJ old_br = SelectObject(g_draw_hdc, GetStockObject(NULL_BRUSH));
    Ellipse(g_draw_hdc, left, top, right, bottom);
    SelectObject(g_draw_hdc, old_br);
    SelectObject(g_draw_hdc, old);
    DeleteObject(pen);
  }
  return true;
}

bool Platform_DrawImageBuffer(PlatformDrawImageBuffer *argspec) {
  if (!argspec->image || !argspec->image->pixels || argspec->image->w <= 0 ||
      argspec->image->h <= 0)
    return false;
  if (!g_draw_hdc)
    return false;
  argspec->x += draw_state_get()->off_x;
  argspec->y += draw_state_get()->off_y;
  if (draw_state_get()->listbox_rows && draw_state_get()->win32_listbox_surface)
    argspec->y -= 2;
  int dw = argspec->w > 0 ? argspec->w : argspec->image->w;
  int dh = argspec->h > 0 ? argspec->h : argspec->image->h;
  argspec->w = dw;
  argspec->h = dh;
  draw_measure_track(argspec->x, argspec->y, argspec->w, argspec->h);

  const unsigned char *pixels = argspec->image->pixels;
  int sw = argspec->image->w, sh = argspec->image->h;
  unsigned char *tmp = NULL;
  unsigned char *rot = NULL;
  if (argspec->tint || argspec->flip_x || argspec->flip_y) {
    tmp = image_transform_tint_flip_argb(&(ImageTransformTintFlipArgb){
        .src = argspec->image->pixels,
        .w = sw,
        .h = sh,
        .tr = (unsigned char)(argspec->tint & 0xFF),
        .tg = (unsigned char)((argspec->tint >> 8) & 0xFF),
        .tb = (unsigned char)((argspec->tint >> 16) & 0xFF),
        .tint = argspec->tint != 0,
        .flip_x = argspec->flip_x,
        .flip_y = argspec->flip_y});
    if (tmp)
      pixels = tmp;
  }
  if (argspec->rotation != 0.0f) {
    int deg =
        ((int)(argspec->rotation + (argspec->rotation >= 0 ? 0.5f : -0.5f)) %
             360 +
         360) %
        360;
    if (deg == 90 || deg == 180 || deg == 270) {
      int rw = (deg == 90 || deg == 270) ? sh : sw,
          rh = (deg == 90 || deg == 270) ? sw : sh;
      rot = (unsigned char *)malloc((size_t)rw * rh * 4);
      if (rot) {
        for (int y = 0; y < sh; y++)
          for (int x = 0; x < sw; x++) {
            const unsigned char *p = pixels + ((size_t)y * sw + x) * 4;
            int dx = x, dy = y;
            if (deg == 90) {
              dx = sh - 1 - y;
              dy = x;
            } else if (deg == 180) {
              dx = sw - 1 - x;
              dy = sh - 1 - y;
            } else {
              dx = y;
              dy = sw - 1 - x;
            }
            memcpy(rot + ((size_t)dy * rw + dx) * 4, p, 4);
          }
        pixels = rot;
        sw = rw;
        sh = rh;
      }
    }
  }

  win32_gdip_ensure();
  if (g_gdip_token == 0) {
    free(rot);
    free(tmp);
    return false;
  }
  if (s_cached_hdc != g_draw_hdc || !s_cached_g) {
    if (s_cached_g) {
      GdipDeleteGraphics(s_cached_g);
      s_cached_g = NULL;
    }
    s_cached_hdc = g_draw_hdc;
    if (GdipCreateFromHDC(g_draw_hdc, &s_cached_g) != Ok || !s_cached_g) {
      s_cached_hdc = NULL;
      free(rot);
      free(tmp);
      return false;
    }
    GdipSetInterpolationMode(s_cached_g, InterpolationModeNearestNeighbor);
    GdipSetPixelOffsetMode(s_cached_g, PixelOffsetModeNone);
  }
  GpBitmap *bmp = NULL;
  if (GdipCreateBitmapFromScan0(sw, sh, sw * 4, PixelFormat32bppARGB,
                                (unsigned char *)pixels, &bmp) != Ok ||
      !bmp) {
    free(rot);
    free(tmp);
    return false;
  }
  bool scaled = argspec->w != sw || argspec->h != sh;
  if (scaled) {
    GdipSetInterpolationMode(s_cached_g, InterpolationModeHighQualityBicubic);
    GdipSetPixelOffsetMode(s_cached_g, PixelOffsetModeHighQuality);
  }
  const DrawCanvas *ds = draw_state_get();
  bool clipped = ds->clip_y1 > ds->clip_y0;
  if (clipped)
    GdipSetClipRect(s_cached_g, 0, ds->clip_y0, 65535,
                    ds->clip_y1 - ds->clip_y0, CombineModeReplace);
  GpStatus status = GdipDrawImageRectI(s_cached_g, bmp, argspec->x, argspec->y,
                                       argspec->w, argspec->h);
  if (clipped)
    GdipResetClip(s_cached_g);
  if (scaled) {
    GdipSetInterpolationMode(s_cached_g, InterpolationModeNearestNeighbor);
    GdipSetPixelOffsetMode(s_cached_g, PixelOffsetModeNone);
  }
  GdipDisposeImage((GpImage *)bmp);
  free(rot);
  free(tmp);
  return status == Ok;
}

bool Platform_DrawImageAt(PlatformDrawImageAt *argspec) {
  if (!argspec->path || !argspec->path[0])
    return false;
  int _offx = draw_state_get()->off_x;
  int _offy = draw_state_get()->off_y;
  argspec->x += _offx;
  argspec->y += _offy;
  if (draw_state_get()->listbox_rows && draw_state_get()->win32_listbox_surface)
    argspec->y -= 2;
  if (argspec->w <= 0)
    argspec->w = (IconSize > 0) ? IconSize : 16;
  if (argspec->h <= 0)
    argspec->h = (IconSize > 0) ? IconSize : 16;
  draw_measure_track(argspec->x, argspec->y, argspec->w, argspec->h);

  if (!g_draw_hdc) {
    log_error("img: no draw context (g_draw_hdc NULL)");
    return false;
  }

  HDC screen = win32_screen_dc();
  if (!screen) {
    log_error("img: GetDC(NULL) failed");
    return false;
  }

  HDC img_dc = NULL;
  bool opaque = false;
  void *bmp = win32_img_cache_get(&(Win32ImgCacheGet){.path = argspec->path,
                                                      .screen = screen,
                                                      .w = argspec->w,
                                                      .h = argspec->h,
                                                      .out_dc = &img_dc,
                                                      .out_opaque = &opaque});
  if (bmp == WIN32_IMG_FAILED)
    return false;
  if (!bmp) {
    HBITMAP dib = NULL;
    bmp = win32_load_scaled_bitmap(
        &(Win32LoadScaledBitmap){.path = argspec->path,
                                 .w = argspec->w,
                                 .h = argspec->h,
                                 .out_dib = &dib,
                                 .out_dc = &img_dc,
                                 .out_opaque = &opaque});
    win32_img_cache_put(&(Win32ImgCachePut){.path = argspec->path,
                                            .screen = screen,
                                            .w = argspec->w,
                                            .h = argspec->h,
                                            .img = bmp,
                                            .dib = dib,
                                            .dc = img_dc,
                                            .opaque = opaque});
  }
  if (!bmp)
    return false;

  if (img_dc && opaque) {
    const DrawCanvas *ds = draw_state_get();
    if (ds->clip_y1 > ds->clip_y0) {
      int saved = SaveDC(g_draw_hdc);
      IntersectClipRect(g_draw_hdc, 0, ds->clip_y0, 65535, ds->clip_y1);
      BitBlt(g_draw_hdc, argspec->x, argspec->y, argspec->w, argspec->h, img_dc,
             0, 0, SRCCOPY);
      RestoreDC(g_draw_hdc, saved);
    } else {
      BitBlt(g_draw_hdc, argspec->x, argspec->y, argspec->w, argspec->h, img_dc,
             0, 0, SRCCOPY);
    }
    return true;
  }

  win32_gdip_ensure();
  if (g_gdip_token == 0) {
    log_error("img: Gdiplus unavailable");
    return false;
  }

  if (s_cached_hdc != g_draw_hdc || !s_cached_g) {
    if (s_cached_g) {
      GdipDeleteGraphics(s_cached_g);
      s_cached_g = NULL;
    }
    s_cached_hdc = g_draw_hdc;
    if (GdipCreateFromHDC(g_draw_hdc, &s_cached_g) != Ok || !s_cached_g) {
      log_error("img: GdipCreateFromHDC failed for hdc=%p", (void *)g_draw_hdc);
      s_cached_hdc = NULL;
      s_cached_g = NULL;
      return false;
    }
    GdipSetInterpolationMode(s_cached_g, InterpolationModeNearestNeighbor);
    GdipSetPixelOffsetMode(s_cached_g, PixelOffsetModeNone);
    GdipSetCompositingQuality(s_cached_g, CompositingQualityHighSpeed);
    GdipSetSmoothingMode(s_cached_g, SmoothingModeHighSpeed);
  }
  GdipSetCompositingMode(s_cached_g, opaque ? CompositingModeSourceCopy
                                            : CompositingModeSourceOver);

  const DrawCanvas *ds = draw_state_get();
  bool clipped = ds->clip_y1 > ds->clip_y0;
  if (clipped)
    GdipSetClipRect(s_cached_g, 0, ds->clip_y0, 65535,
                    ds->clip_y1 - ds->clip_y0, CombineModeReplace);
  GpStatus status = GdipDrawImageRectI(s_cached_g, (GpBitmap *)bmp, argspec->x,
                                       argspec->y, argspec->w, argspec->h);
  if (clipped)
    GdipResetClip(s_cached_g);
  if (status != Ok) {
    log_error("img: GdipDrawImageRectI failed st=%d at %d,%d %dx%d",
              (int)status, argspec->x, argspec->y, argspec->w, argspec->h);
  }
  return (status == Ok);
}

static void win32_draw_prompt_editbox(PromptState *state, int part_mask,
                                      bool persist_scroll) {
  if (!state || !g_draw_hdc) {
    return;
  }
  bool prev_lb = draw_state_get()->win32_listbox_surface;
  draw_state_get()->win32_listbox_surface = false;
  FontHandle font = Platform_CreateFont(FontSize, UsedFont);
  EditboxSpec eb;
  EditboxLayout lay;
  win32_prompt_editbox_spec(state, font, &eb);
  editbox_layout(&eb, &lay);
  if (persist_scroll)
    state->eb->scroll_offset = eb.scroll;
  editbox_draw(&eb, &lay, part_mask);
  Platform_DestroyFont(font);
  draw_state_get()->win32_listbox_surface = prev_lb;
}

void Platform_DrawPromptEditText(PromptState *state) {
  win32_draw_prompt_editbox(state, EDITBOX_PART_TINT | EDITBOX_PART_TEXT, true);
}

void Platform_DrawPromptEditbox(PromptState *state) {
  win32_draw_prompt_editbox(state, EDITBOX_PART_ALL, true);
}

void Platform_DrawPromptEditCursor(PromptState *state) {
  win32_draw_prompt_editbox(state, EDITBOX_PART_CARET, false);
}

bool Platform_GetImageSize(const char *path, int *w, int *h) {
  if (!w || !h)
    return false;
  *w = 0;
  *h = 0;
  if (!path || !path[0])
    return false;
  if (svg_file_size(path, w, h))
    return true;
  win32_gdip_ensure();
  if (!g_gdip_token)
    return false;
  wchar_t wpath[MAX_PATH * 2];
  win32_utf8_to_wide(path, wpath, (int)(sizeof(wpath) / sizeof(wpath[0])));
  GpBitmap *bmp = NULL;
  if (GdipCreateBitmapFromFile(wpath, &bmp) != Ok || !bmp)
    return false;
  UINT gw = 0, gh = 0;
  bool ok = GdipGetImageWidth((GpImage *)bmp, &gw) == Ok &&
            GdipGetImageHeight((GpImage *)bmp, &gh) == Ok;
  GdipDisposeImage((GpImage *)bmp);
  if (!ok)
    return false;
  *w = (int)gw;
  *h = (int)gh;
  return true;
}
