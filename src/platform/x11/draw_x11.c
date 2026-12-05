#include "helpers/x11/bg_image_x11.h"
#include "helpers/x11/raw_draw_x11.h"
#include "helpers/x11/window_factory_x11.h"
#include "helpers/x11/drawing_x11.h"
#include "helpers/helpers_ui.h"
#include <limits.h>
#include <math.h>
#include <pthread.h>
#define RAW_LINE_CAP 4096

bool Platform_SetWindowRounded(WindowHandle win, bool rounded, int radius) {
  Display *dpy = x11_get_display();
  if (!dpy)
    return false;
  Window w = (Window)WH_TO_XID(win);
  if (w == None)
    return false;
  XWindowAttributes attrs;
  if (!XGetWindowAttributes(dpy, w, &attrs))
    return false;
  x11_apply_shape(&(X11ApplyShape){.dpy = dpy,
                                   .win = w,
                                   .w = attrs.width,
                                   .h = attrs.height,
                                   .rounded = rounded,
                                   .radius = radius});
  XFlush(dpy);
  return true;
}

bool Platform_WindowToRoot(WindowHandle h, int *out_x, int *out_y) {
  Display *dpy = x11_get_display();
  if (!dpy)
    return false;
  Window w = (Window)WH_TO_XID(h);
  if (w == None)
    return false;
  Window child = None;
  int ax = 0, ay = 0;
  if (!XTranslateCoordinates(dpy, w, DefaultRootWindow(dpy), 0, 0, &ax, &ay,
                             &child))
    return false;
  if (out_x)
    *out_x = ax;
  if (out_y)
    *out_y = ay;
  return true;
}

#define RAW_LINE_CAP 4096

void Platform_FlushDraw(void) { x11_raw_line_flush(); }

bool Platform_DrawImageAt(PlatformDrawImageAt *argspec) {
  if (!argspec->path || !argspec->path[0] || !g_draw_dpy || !g_draw_xd)
    return false;
  int _offx = draw_state_get()->off_x;
  int _offy = draw_state_get()->off_y;
  argspec->x += _offx;
  argspec->y += _offy;
  if (argspec->w <= 0)
    argspec->w = IconSize;
  if (argspec->h <= 0)
    argspec->h = IconSize;
  draw_measure_track(argspec->x, argspec->y, argspec->w, argspec->h);
  return x11_draw_image_scaled(&(X11DrawImageScaled){.dpy = g_draw_dpy,
                                                     .xd = g_draw_xd,
                                                     .vis = g_draw_vis,
                                                     .path = argspec->path,
                                                     .x = argspec->x,
                                                     .y = argspec->y,
                                                     .tw = argspec->w,
                                                     .th = argspec->h});
}

bool Platform_GetImageSize(const char *path, int *w, int *h) {
  return x11_get_image_size(path, w, h);
}

static bool x11_draw_text_raw_inner(DrawTextRaw spec) {
  if (!spec.text || !g_draw_dpy || !g_draw_xd)
    return false;
  if (spec.angle != 0.0f)
    return x11_raw_draw_text_rotated(&spec);
  int _ox = draw_state_get()->off_x;
  int _oy = draw_state_get()->off_y;
  int x = spec.x + _ox;
  int y = spec.y + _oy;
  FontHandle fh = spec.font;
  bool needDestroy = false;
  if (!FH_TO_XFT(fh)) {
    if (spec.font_size) {
      fh = x11_create_font_on_display(g_draw_dpy, spec.font_size, UsedFont);
    } else {
      fh = x11_create_font_on_display(g_draw_dpy, FontSize, UsedFont);
    }
    needDestroy = true;
  }
  unsigned long color =
      spec.color == COLOR_AUTO ? rgb_to_hex(COLOR_TEXT) : spec.color;
  const char *a = spec.align ? spec.align : "CENTER";
  if (draw_state_get()->measuring) {
    XftFont *mf = FH_TO_XFT(fh);
    int tw = 0;
    if (mf) {
      tw = x11_measure_utf8_fallback(&(X11MeasureUtf8Fallback){
          .dpy = g_draw_dpy,
          .xf = mf,
          .s = spec.text,
          .n = (int)strlen(spec.text),
          .px = spec.font_size > 0 ? spec.font_size : FontSize});
    }
    int th = mf ? (mf->ascent + mf->descent)
                : (spec.font_size > 0 ? spec.font_size : FontSize);
    int bx = x;
    if (string_contains_ci(a, "CENTER"))
      bx = x - tw / 2;
    else if (string_contains_ci(a, "RIGHT"))
      bx = x - tw;
    draw_measure_track(bx, y, tw, th);
  }
  XftColor col;
  x11_xft_color_cached(&(X11XftColorCached){.dpy = g_draw_dpy,
                                            .vis = g_draw_vis,
                                            .cmap = g_draw_cmap,
                                            .hex = color,
                                            .alpha = 0xFFFF,
                                            .out = &col});
  if (string_contains_ci(a, "CENTER") || string_contains_ci(a, "LEFT") ||
      string_contains_ci(a, "RIGHT")) {
    int box = 0;
    if (spec.pad == 0 && !string_contains_ci(a, "LEFT"))
      box = x;
    x11_draw_wrapped_text(
        &(X11DrawWrappedText){.dpy = g_draw_dpy,
                              .xd = g_draw_xd,
                              .color = &col,
                              .font = fh,
                              .text = spec.text,
                              .start_y = y,
                              .centered_to = (char *)a,
                              .x_offset = spec.pad ? spec.pad : x,
                              .box_width = box});
  } else {
    XftFont *xf = FH_TO_XFT(fh);
    int len = (int)strlen(spec.text);
    if (len == 1 && xf &&
        x11_raw_line_push(&(X11RawLinePush){.x = x,
                                            .y = y,
                                            .ch = spec.text[0],
                                            .color = color,
                                            .fh = fh,
                                            .owned = needDestroy,
                                            .font_size = spec.font_size})) {
      needDestroy = false;
    } else {
      x11_raw_line_flush();
      if (xf)
        x11_draw_utf8_fallback(&(X11DrawUtf8Fallback){
            .dpy = g_draw_dpy,
            .xd = g_draw_xd,
            .color = &col,
            .x = x,
            .y = y + (xf->ascent),
            .xf = xf,
            .s = spec.text,
            .n = len,
            .px = spec.font_size > 0 ? spec.font_size : FontSize});
    }
  }
  if (needDestroy)
    Platform_DestroyFont(fh);
  return true;
}

bool Platform_DrawTextRaw(DrawTextRaw spec) {
  const DrawCanvas *ds = draw_state_get();
  bool clip_x = ds->clip_x1 > ds->clip_x0;
  bool clip_y = ds->clip_y1 > ds->clip_y0;
  if ((!clip_x && !clip_y) || !g_draw_xd)
    return x11_draw_text_raw_inner(spec);
  XRectangle clip = {0, 0, USHRT_MAX, USHRT_MAX};
  if (clip_x) {
    int x0 = ds->clip_x0;
    int w = ds->clip_x1 - ds->clip_x0;
    if (x0 < SHRT_MIN)
      x0 = SHRT_MIN;
    if (x0 > SHRT_MAX)
      x0 = SHRT_MAX;
    if (w > USHRT_MAX)
      w = USHRT_MAX;
    clip.x = (short)x0;
    clip.width = (unsigned short)w;
  }
  if (clip_y) {
    int y0 = ds->clip_y0;
    int h = ds->clip_y1 - ds->clip_y0;
    if (y0 < SHRT_MIN)
      y0 = SHRT_MIN;
    if (y0 > SHRT_MAX)
      y0 = SHRT_MAX;
    if (h > USHRT_MAX)
      h = USHRT_MAX;
    clip.y = (short)y0;
    clip.height = (unsigned short)h;
  }
  XftDrawSetClipRectangles(g_draw_xd, 0, 0, &clip, 1);
  bool ok = x11_draw_text_raw_inner(spec);
  XftDrawSetClip(g_draw_xd, None);
  return ok;
}

void Platform_DrawTextCentered(DrawTextCentered spec) {
  if (!spec.text || !g_draw_dpy || !g_draw_xd)
    return;
  FontHandle fh = spec.font;
  bool need_destroy = false;
  if (!FH_TO_XFT(fh)) {
    int px = spec.font_size > 0 ? spec.font_size : FontSize;
    fh = x11_create_font_on_display(g_draw_dpy, px, UsedFont);
    if (!FH_TO_XFT(fh))
      return;
    need_destroy = true;
    spec.font = fh;
  }
  XftFont *xf = FH_TO_XFT(fh);
  int ascent = xf ? xf->ascent : (spec.font_size * 3 / 4);
  int descent = xf ? xf->descent : (spec.font_size / 4);
  int line_height = ascent + descent;
  draw_text_centered_impl(&spec, line_height);
  if (need_destroy)
    Platform_DestroyFont(fh);
}

int Platform_MeasureTextWidth(MeasureTextWidth spec) {
  if (!spec.text || spec.len <= 0)
    return 0;
  if (!g_draw_dpy)
    return spec.len * (spec.font_size > 0 ? spec.font_size : FontSize) / 2;
  XftFont *xf = x11_line_font(g_draw_dpy, spec.font_size);
  if (!xf)
    return spec.len * (spec.font_size > 0 ? spec.font_size : FontSize) / 2;
  return x11_measure_utf8_fallback(&(X11MeasureUtf8Fallback){
      .dpy = g_draw_dpy,
      .xf = xf,
      .s = spec.text,
      .n = spec.len,
      .px = spec.font_size > 0 ? spec.font_size : FontSize});
}

bool Platform_DrawTextLine(DrawTextLine spec) {
  if (!spec.text || spec.len <= 0 || !g_draw_dpy || !g_draw_xd)
    return false;
  int x = spec.x + draw_state_get()->off_x;
  int y = spec.y + draw_state_get()->off_y;
  XftFont *xf = x11_line_font(g_draw_dpy, spec.font_size);
  if (!xf)
    return false;
  unsigned long color =
      spec.color == COLOR_AUTO ? rgb_to_hex(COLOR_TEXT) : spec.color;
  XftColor col;
  x11_xft_color_cached(&(X11XftColorCached){.dpy = g_draw_dpy,
                                            .vis = g_draw_vis,
                                            .cmap = g_draw_cmap,
                                            .hex = color,
                                            .alpha = 0xFFFF,
                                            .out = &col});
  x11_draw_utf8_fallback(&(X11DrawUtf8Fallback){
      .dpy = g_draw_dpy,
      .xd = g_draw_xd,
      .color = &col,
      .x = x,
      .y = y + xf->ascent,
      .xf = xf,
      .s = spec.text,
      .n = spec.len,
      .px = spec.font_size > 0 ? spec.font_size : FontSize});
  return true;
}

void x11_draw_list_item(X11DrawListItem *argspec) {
  XftColor pcolor;
  x11_xft_color_cached(&(X11XftColorCached){.dpy = argspec->dpy,
                                            .vis = argspec->vis,
                                            .cmap = argspec->cmap,
                                            .hex = rgb_to_hex(COLOR_TEXT),
                                            .alpha = 0xFFFF,
                                            .out = &pcolor});
  x11_draw_listbox_item_text(
      &(X11DrawListboxItemText){.dpy = argspec->dpy,
                                .xd = argspec->xd,
                                .vis = argspec->vis,
                                .cmap = argspec->cmap,
                                .font = argspec->font,
                                .plain_color = &pcolor,
                                .lb = argspec->lb,
                                .icon_path = (char *)argspec->icon_path,
                                .idx = argspec->idx,
                                .y = argspec->y});
}

void x11_draw_edit_background(X11DrawEditBackground *argspec) {
  x11_set_draw_context(argspec->dpy, argspec->xd, argspec->vis, argspec->cmap);
  if (WindowTitleText)
    Platform_DrawTextRaw(
        (DrawTextRaw){.x = PROMPT_FOOTER_X,
                      .y = argspec->state->height - PROMPT_FOOTER_Y_FROM_BOTTOM,
                      .text = argspec->state->window_title,
                      .color = rgb_to_hex(COLOR_TEXT),
                      .font = argspec->font,
                      .align = "LEFT",
                      .pad = PROMPT_FOOTER_PAD,
                      .font_size = FontSize});
}

static void draw_editbox_part(PromptState *state, Display *dpy, XftDraw *xd,
                              Visual *vis, Colormap cmap, FontHandle font,
                              int part) {
  x11_set_draw_context(dpy, xd, vis, cmap);
  EditboxX11Metrics metrics = {dpy, FH_TO_XFT(font)};
  EditboxSpec eb;
  EditboxLayout lay;
  x11_prompt_editbox_spec(state, font, &eb, &metrics);
  editbox_layout(&eb, &lay);
  if (part == EDITBOX_PART_TEXT)
    state->eb->scroll_offset = eb.scroll;
  editbox_draw(&eb, &lay, part);
}

void x11_draw_edit_text(X11DrawEditText *argspec) {
  if (!argspec->state)
    return;
  draw_editbox_part(argspec->state, argspec->dpy, argspec->xd, argspec->vis,
                    argspec->cmap, argspec->font, EDITBOX_PART_TEXT);
}

void x11_draw_edit_tint(X11DrawEditTint *argspec) {
  draw_editbox_part(argspec->state, argspec->dpy, argspec->xd, argspec->vis,
                    argspec->cmap, argspec->font, EDITBOX_PART_TINT);
}

void x11_draw_edit_cursor(X11DrawEditCursor *argspec) {
  draw_editbox_part(argspec->state, argspec->dpy, argspec->xd, argspec->vis,
                    argspec->cmap, argspec->font, EDITBOX_PART_CARET);
}

static bool blit_argb_buf(unsigned char *buf, int w, int h, int bx, int by,
                          bool owned, bool use_clip) {
  if (!buf || w <= 0 || h <= 0)
    return false;
  Pixmap pm = 0;
  Picture pic = 0;
  bool ok = x11_upload_argb(&(X11UploadArgb){.dpy = g_draw_dpy,
                                             .ref = 0,
                                             .argb = buf,
                                             .w = w,
                                             .h = h,
                                             .out_pm = &pm,
                                             .out_pic = &pic});
  if (owned)
    free(buf);
  if (!ok)
    return false;
  XRenderPictFormat *dfmt = XRenderFindVisualFormat(g_draw_dpy, g_draw_vis);
  Picture dst =
      dfmt ? XRenderCreatePicture(g_draw_dpy, XftDrawDrawable(g_draw_xd), dfmt,
                                  0, NULL)
           : 0;
  bool result = false;
  if (dst) {
    const DrawCanvas *ds = draw_state_get();
    if (use_clip && ds->clip_y1 > ds->clip_y0) {
      XRectangle clip = {0, (short)ds->clip_y0, 65535,
                         (unsigned short)(ds->clip_y1 - ds->clip_y0)};
      XRenderSetPictureClipRectangles(g_draw_dpy, dst, 0, 0, &clip, 1);
    }
    XRenderComposite(g_draw_dpy, PictOpOver, pic, None, dst, 0, 0, 0, 0, bx, by,
                     (unsigned int)w, (unsigned int)h);
    result = true;
    XRenderFreePicture(g_draw_dpy, dst);
  }
  XRenderFreePicture(g_draw_dpy, pic);
  XFreePixmap(g_draw_dpy, pm);
  return result;
}

static bool blit_argb_buf_scaled(const unsigned char *buf, int w, int h, int bx,
                                 int by, int dw, int dh) {
  if (!buf || w <= 0 || h <= 0 || dw <= 0 || dh <= 0 || !g_draw_dpy ||
      !g_draw_xd)
    return false;
  Pixmap pm = 0;
  Picture pic = 0;
  if (!x11_upload_argb(&(X11UploadArgb){.dpy = g_draw_dpy,
                                        .ref = 0,
                                        .argb = (unsigned char *)buf,
                                        .w = w,
                                        .h = h,
                                        .out_pm = &pm,
                                        .out_pic = &pic}))
    return false;
  XRenderPictFormat *dfmt = XRenderFindVisualFormat(g_draw_dpy, g_draw_vis);
  Picture dst =
      dfmt ? XRenderCreatePicture(g_draw_dpy, XftDrawDrawable(g_draw_xd), dfmt,
                                  0, NULL)
           : 0;
  bool result = false;
  if (dst) {
    const DrawCanvas *ds = draw_state_get();
    if (ds->clip_y1 > ds->clip_y0) {
      XRectangle clip = {0, (short)ds->clip_y0, 65535,
                         (unsigned short)(ds->clip_y1 - ds->clip_y0)};
      XRenderSetPictureClipRectangles(g_draw_dpy, dst, 0, 0, &clip, 1);
    }
    if (w != dw || h != dh) {
      XTransform transform = {{
          {XDoubleToFixed((double)w / (double)dw), 0, 0},
          {0, XDoubleToFixed((double)h / (double)dh), 0},
          {0, 0, XDoubleToFixed(1)},
      }};
      XRenderSetPictureTransform(g_draw_dpy, pic, &transform);
      XRenderSetPictureFilter(g_draw_dpy, pic, FilterGood, NULL, 0);
    }
    XRenderComposite(g_draw_dpy, PictOpOver, pic, None, dst, 0, 0, 0, 0, bx, by,
                     (unsigned int)dw, (unsigned int)dh);
    result = true;
    XRenderFreePicture(g_draw_dpy, dst);
  }
  XRenderFreePicture(g_draw_dpy, pic);
  XFreePixmap(g_draw_dpy, pm);
  return result;
}

bool Platform_DrawImageBuffer(PlatformDrawImageBuffer *argspec) {
  if (!argspec->image || !argspec->image->pixels || argspec->image->w <= 0 ||
      argspec->image->h <= 0)
    return false;
  if (!g_draw_dpy || !g_draw_xd)
    return false;
  argspec->x += draw_state_get()->off_x;
  argspec->y += draw_state_get()->off_y;
  int dw = argspec->w > 0 ? argspec->w : argspec->image->w;
  int dh = argspec->h > 0 ? argspec->h : argspec->image->h;
  draw_measure_track(argspec->x, argspec->y, dw, dh);
  const unsigned char *pixels = argspec->image->pixels;
  unsigned char *tmp = NULL;
  if (argspec->tint || argspec->flip_x || argspec->flip_y) {
    tmp = image_transform_tint_flip_argb(&(ImageTransformTintFlipArgb){
        .src = argspec->image->pixels,
        .w = argspec->image->w,
        .h = argspec->image->h,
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
      int sw = argspec->image->w, sh = argspec->image->h;
      int rw = (deg == 90 || deg == 270) ? sh : sw,
          rh = (deg == 90 || deg == 270) ? sw : sh;
      unsigned char *rot = (unsigned char *)malloc((size_t)rw * rh * 4);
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
        bool ok = blit_argb_buf_scaled(rot, rw, rh, argspec->x, argspec->y,
                                       (deg == 90 || deg == 270) ? dh : dw,
                                       (deg == 90 || deg == 270) ? dw : dh);
        free(rot);
        free(tmp);
        return ok;
      }
    }
  }
  bool ok = blit_argb_buf_scaled(pixels, argspec->image->w, argspec->image->h,
                                 argspec->x, argspec->y, dw, dh);
  free(tmp);
  return ok;
}

static unsigned char *make_rect_border_argb(int rect_w, int rect_h,
                                            float radius, float thickness,
                                            unsigned long color, float alpha,
                                            int *out_w, int *out_h) {
  int pad = (int)thickness / 2 + 2;
  int w = rect_w + 2 * pad, h = rect_h + 2 * pad;
  if (radius > (float)rect_w * 0.5f)
    radius = (float)rect_w * 0.5f;
  if (radius > (float)rect_h * 0.5f)
    radius = (float)rect_h * 0.5f;
  unsigned char *buf = calloc((size_t)w * (size_t)h * 4, 1);
  if (!buf)
    return NULL;
  float cr = (float)((color >> 16) & 0xFF);
  float cg = (float)((color >> 8) & 0xFF);
  float cb = (float)(color & 0xFF);
  float rx = (float)rect_w * 0.5f - radius;
  float ry = (float)rect_h * 0.5f - radius;
  for (int py = 0; py < h; py++) {
    float pyc = (float)py + 0.5f - (float)h * 0.5f;
    for (int px = 0; px < w; px++) {
      float pxc = (float)px + 0.5f - (float)w * 0.5f;
      float ax = fabsf(pxc) - rx;
      float ay = fabsf(pyc) - ry;
      float qx = fmaxf(ax, 0.0f), qy = fmaxf(ay, 0.0f);
      float sd = sqrtf(qx * qx + qy * qy) + fminf(fmaxf(ax, ay), 0.0f) - radius;
      if (sd > 0.0f)
        continue;
      float cov = thickness + sd;
      if (cov <= 0.0f)
        continue;
      if (cov > 1.0f)
        cov = 1.0f;
      float a8 = alpha * cov;
      unsigned char A = (unsigned char)(a8 * 255.0f + 0.5f);
      if (A == 0)
        continue;
      size_t o = ((size_t)py * (size_t)w + (size_t)px) * 4;
      buf[o + 0] = (unsigned char)(cb * a8 + 0.5f);
      buf[o + 1] = (unsigned char)(cg * a8 + 0.5f);
      buf[o + 2] = (unsigned char)(cr * a8 + 0.5f);
      buf[o + 3] = A;
    }
  }
  if (out_w)
    *out_w = w;
  if (out_h)
    *out_h = h;
  return buf;
}

static unsigned char *
make_rect_border_corner_argb(int corner, int rect_w, int rect_h, float radius,
                             float thickness, unsigned long color, float alpha,
                             int *out_w, int *out_h) {
  int pad = (int)thickness / 2 + 2;
  int full_w = rect_w + 2 * pad;
  int full_h = rect_h + 2 * pad;
  int cw = pad + (int)ceilf(radius) + 1;
  int ch = pad + (int)ceilf(radius) + 1;
  if (cw > full_w)
    cw = full_w;
  if (ch > full_h)
    ch = full_h;
  int ox = (corner & 1) ? (full_w - cw) : 0;
  int oy = (corner & 2) ? (full_h - ch) : 0;
  unsigned char *buf = calloc((size_t)cw * (size_t)ch * 4, 1);
  if (!buf)
    return NULL;
  float cr = (float)((color >> 16) & 0xFF);
  float cg = (float)((color >> 8) & 0xFF);
  float cb = (float)(color & 0xFF);
  float rx = (float)rect_w * 0.5f - radius;
  float ry = (float)rect_h * 0.5f - radius;
  for (int py = 0; py < ch; py++) {
    float pyc = (float)(py + oy) + 0.5f - (float)full_h * 0.5f;
    for (int px = 0; px < cw; px++) {
      float pxc = (float)(px + ox) + 0.5f - (float)full_w * 0.5f;
      float ax = fabsf(pxc) - rx;
      float ay = fabsf(pyc) - ry;
      float qx = fmaxf(ax, 0.0f), qy = fmaxf(ay, 0.0f);
      float sd = sqrtf(qx * qx + qy * qy) + fminf(fmaxf(ax, ay), 0.0f) - radius;
      if (sd > 0.0f)
        continue;
      float cov = thickness + 0.4f + sd;
      if (cov <= 0.0f)
        continue;
      if (cov > 1.0f)
        cov = 1.0f;
      float a8 = alpha * cov;
      unsigned char A = (unsigned char)(a8 * 255.0f + 0.5f);
      if (A == 0)
        continue;
      size_t o = ((size_t)py * (size_t)cw + (size_t)px) * 4;
      buf[o + 0] = (unsigned char)(cb * a8 + 0.5f);
      buf[o + 1] = (unsigned char)(cg * a8 + 0.5f);
      buf[o + 2] = (unsigned char)(cr * a8 + 0.5f);
      buf[o + 3] = A;
    }
  }
  if (out_w)
    *out_w = cw;
  if (out_h)
    *out_h = ch;
  return buf;
}

#define RECT_BORDER_CACHE_CAP 128

typedef struct {
  int w, h;
  int bw, bh;
  float radius, thickness, alpha;
  unsigned long color;
  unsigned char *buf;
  unsigned long used;
} RectBorderCacheEntry;

static RectBorderCacheEntry g_rect_border_cache[RECT_BORDER_CACHE_CAP];
static unsigned long g_rect_border_cache_tick = 0;
static pthread_mutex_t g_rect_border_cache_lock = PTHREAD_MUTEX_INITIALIZER;

static bool rect_border_cache_key_eq(const RectBorderCacheEntry *e, int w,
                                     int h, float radius, float thickness,
                                     unsigned long color, float alpha) {
  return e->w == w && e->h == h && e->radius == radius &&
         e->thickness == thickness && e->color == color && e->alpha == alpha;
}

static unsigned char *rect_border_argb(int rect_w, int rect_h, float radius,
                                       float thickness, unsigned long color,
                                       float alpha, int *out_w, int *out_h,
                                       bool *out_owned) {
  if (radius > (float)rect_w * 0.5f)
    radius = (float)rect_w * 0.5f;
  if (radius > (float)rect_h * 0.5f)
    radius = (float)rect_h * 0.5f;

  int pad = (int)thickness / 2 + 2;
  int w = rect_w + 2 * pad, h = rect_h + 2 * pad;
  bool cacheable = w > 0 && h > 0 && w <= 1024 && h <= 1024;
  if (!cacheable) {
    *out_owned = true;
    return make_rect_border_argb(rect_w, rect_h, radius, thickness, color,
                                 alpha, out_w, out_h);
  }

  pthread_mutex_lock(&g_rect_border_cache_lock);
  unsigned long stamp = ++g_rect_border_cache_tick;
  for (int i = 0; i < RECT_BORDER_CACHE_CAP; i++) {
    RectBorderCacheEntry *e = &g_rect_border_cache[i];
    if (e->buf &&
        rect_border_cache_key_eq(e, w, h, radius, thickness, color, alpha)) {
      e->used = stamp;
      if (out_w)
        *out_w = e->bw;
      if (out_h)
        *out_h = e->bh;
      *out_owned = false;
      pthread_mutex_unlock(&g_rect_border_cache_lock);
      return e->buf;
    }
  }

  int victim = 0;
  for (int i = 1; i < RECT_BORDER_CACHE_CAP; i++) {
    RectBorderCacheEntry *a = &g_rect_border_cache[i];
    RectBorderCacheEntry *b = &g_rect_border_cache[victim];
    if (!a->buf || (!b->buf || a->used < b->used))
      victim = i;
    if (!a->buf)
      break;
  }

  unsigned char *buf = make_rect_border_argb(rect_w, rect_h, radius, thickness,
                                             color, alpha, out_w, out_h);
  if (!buf) {
    pthread_mutex_unlock(&g_rect_border_cache_lock);
    return NULL;
  }

  RectBorderCacheEntry *dst = &g_rect_border_cache[victim];
  free(dst->buf);
  dst->w = w;
  dst->h = h;
  dst->bw = out_w ? *out_w : w;
  dst->bh = out_h ? *out_h : h;
  dst->radius = radius;
  dst->thickness = thickness;
  dst->color = color;
  dst->alpha = alpha;
  dst->buf = buf;
  dst->used = stamp;
  *out_owned = false;
  pthread_mutex_unlock(&g_rect_border_cache_lock);
  return buf;
}

bool Platform_DrawRectRaw(DrawRectRawSpec spec) {
  RECT_RAW_UNPACK(spec);

  if (!x11_raw_can_draw()) {
    return false;
  }

  if (w <= 0 || h <= 0) {
    return false;
  }

  if (angle != 0.0f)
    return x11_raw_draw_rect_rotated(&spec);

  x += draw_state_get()->off_x;
  y += draw_state_get()->off_y;

  int t = draw_thickness_px(thickness);
  if (t <= 0)
    t = 1;

  bool want_round = rounded && radius > 0;
  int r = 0;
  if (want_round) {
    r = radius;
    if (r * 2 > w)
      r = w / 2;
    if (r * 2 > h)
      r = h / 2;
    if (r < 0)
      r = 0;
  }

  if (filled) {
    draw_measure_track(x, y, w, h);
  } else {
    draw_measure_track(x - t, y - t, w + 2 * t, h + 2 * t);
  }
  unsigned short target_alpha = opaque ? 0xFFFFu : opacity_alpha16();

  if (filled) {
    if (want_round && r > 0) {
      x11_fill_rounded_rect(&(X11FillRoundedRect){.dpy = g_draw_dpy,
                                                  .xd = g_draw_xd,
                                                  .vis = g_draw_vis,
                                                  .cmap = g_draw_cmap,
                                                  .hex = color,
                                                  .alpha16 = target_alpha,
                                                  .x = x,
                                                  .y = y,
                                                  .w = w,
                                                  .h = h,
                                                  .radius = r});
    } else {
      XftColor col;
      x11_xft_color_cached(&(X11XftColorCached){.dpy = g_draw_dpy,
                                                .vis = g_draw_vis,
                                                .cmap = g_draw_cmap,
                                                .hex = color,
                                                .alpha = target_alpha,
                                                .out = &col});
      const DrawCanvas *ds = draw_state_get();
      bool clipped = ds->clip_y1 > ds->clip_y0;
      if (clipped) {
        int clip_h = ds->clip_y1 - ds->clip_y0;
        XRectangle clip = {0, (short)ds->clip_y0, 65535,
                           (unsigned short)(clip_h > 65535 ? 65535 : clip_h)};
        XftDrawSetClipRectangles(g_draw_xd, 0, 0, &clip, 1);
      }
      XftDrawRect(g_draw_xd, &col, x, y, w, h);
      if (clipped)
        XftDrawSetClip(g_draw_xd, None);
    }
    return true;
  }

  if (!want_round && t * 2 <= w && t * 2 <= h) {
    XftColor col;
    x11_xft_color_cached(&(X11XftColorCached){.dpy = g_draw_dpy,
                                              .vis = g_draw_vis,
                                              .cmap = g_draw_cmap,
                                              .hex = color,
                                              .alpha = target_alpha,
                                              .out = &col});
    const DrawCanvas *ds = draw_state_get();
    bool clipped = ds->clip_y1 > ds->clip_y0;
    if (clipped) {
      int clip_h = ds->clip_y1 - ds->clip_y0;
      XRectangle clip = {0, (short)ds->clip_y0, 65535,
                         (unsigned short)(clip_h > 65535 ? 65535 : clip_h)};
      XftDrawSetClipRectangles(g_draw_xd, 0, 0, &clip, 1);
    }
    XftDrawRect(g_draw_xd, &col, x - t, y - t, w + 2 * t, t);
    XftDrawRect(g_draw_xd, &col, x - t, y + h, w + 2 * t, t);
    XftDrawRect(g_draw_xd, &col, x - t, y, t, h);
    XftDrawRect(g_draw_xd, &col, x + w, y, t, h);
    if (clipped)
      XftDrawSetClip(g_draw_xd, None);
    return true;
  }

  if (want_round && r > 0) {
    XftColor col;
    x11_xft_color_cached(&(X11XftColorCached){.dpy = g_draw_dpy,
                                              .vis = g_draw_vis,
                                              .cmap = g_draw_cmap,
                                              .hex = color,
                                              .alpha = target_alpha,
                                              .out = &col});
    const DrawCanvas *ds = draw_state_get();
    bool clipped = ds->clip_y1 > ds->clip_y0;
    if (clipped) {
      int clip_h = ds->clip_y1 - ds->clip_y0;
      XRectangle clip = {0, (short)ds->clip_y0, 65535,
                         (unsigned short)(clip_h > 65535 ? 65535 : clip_h)};
      XftDrawSetClipRectangles(g_draw_xd, 0, 0, &clip, 1);
    }
    int bottom_y = y + h - r;
    int mid_y = y + r + 1;
    int mid_h = bottom_y - mid_y - 1;
    int hw = w - 2 * r - 2;
    if (hw > 0) {
      XftDrawRect(g_draw_xd, &col, x + r + 1, y - t, hw, t);
      XftDrawRect(g_draw_xd, &col, x + r + 1, y + h, hw, t);
    }
    if (mid_h > 0) {
      XftDrawRect(g_draw_xd, &col, x - t, mid_y, t, mid_h);
      XftDrawRect(g_draw_xd, &col, x + w, mid_y, t, mid_h);
    }
    if (clipped)
      XftDrawSetClip(g_draw_xd, None);

    float alpha = (float)target_alpha / 65535.0f;
    int pad = t / 2 + 2;
    int full_w = w + 2 * pad;
    int full_h = h + 2 * pad;
    int cw = pad + r + 1;
    int ch = pad + r + 1;
    if (cw > full_w)
      cw = full_w;
    if (ch > full_h)
      ch = full_h;
    int bx = x - (full_w - w) / 2;
    int by = y - (full_h - h) / 2;
    for (int corner = 0; corner < 4; corner++) {
      int ow = 0, oh = 0;
      unsigned char *buf = make_rect_border_corner_argb(
          corner, w, h, (float)r, (float)t, color, alpha, &ow, &oh);
      if (!buf)
        return false;
      int ox = (corner & 1) ? (full_w - cw) : 0;
      int oy = (corner & 2) ? (full_h - ch) : 0;
      if (!blit_argb_buf(buf, ow, oh, bx + ox, by + oy, true, true))
        return false;
    }
    return true;
  }

  {
    float r2 = (float)r;
    float alpha = (float)target_alpha / 65535.0f;
    int bw = 0, bh = 0;
    bool owned = false;
    unsigned char *buf =
        rect_border_argb(w, h, r2, (float)t, color, alpha, &bw, &bh, &owned);
    if (!buf)
      return false;
    return blit_argb_buf(buf, bw, bh, (int)x - (bw - (int)w) / 2,
                         (int)y - (bh - (int)h) / 2, owned, true);
  }
}

bool Platform_DrawTriangleRaw(DrawTriangleRawSpec spec) {
  if (!x11_raw_can_draw())
    return false;

  const DrawCanvas *ds = draw_state_get();
  float src[3][2] = {{spec.x1 + ds->off_x, spec.y1 + ds->off_y},
                     {spec.x2 + ds->off_x, spec.y2 + ds->off_y},
                     {spec.x3 + ds->off_x, spec.y3 + ds->off_y}};
  float cx = (src[0][0] + src[1][0] + src[2][0]) / 3.0f;
  float cy = (src[0][1] + src[1][1] + src[2][1]) / 3.0f;
  float rad = spec.angle * (float)(M_PI / 180.0);
  float ca = cosf(rad), sa = sinf(rad);
  float pts[3][2];
  for (int i = 0; i < 3; i++) {
    float dx = src[i][0] - cx, dy = src[i][1] - cy;
    pts[i][0] = cx + ca * dx - sa * dy;
    pts[i][1] = cy + sa * dx + ca * dy;
  }

  int t = draw_thickness_px(spec.thickness);
  if (t <= 0)
    t = 1;
  int pad = t / 2 + 2;
  int min_x = (int)floorf(pts[0][0]), max_x = (int)ceilf(pts[0][0]);
  int min_y = (int)floorf(pts[0][1]), max_y = (int)ceilf(pts[0][1]);
  for (int i = 1; i < 3; i++) {
    int ix = (int)floorf(pts[i][0]), ax = (int)ceilf(pts[i][0]);
    int iy = (int)floorf(pts[i][1]), ay = (int)ceilf(pts[i][1]);
    if (ix < min_x)
      min_x = ix;
    if (ax > max_x)
      max_x = ax;
    if (iy < min_y)
      min_y = iy;
    if (ay > max_y)
      max_y = ay;
  }
  int bx = min_x - pad, by = min_y - pad;
  int w = max_x - min_x + 2 * pad + 1;
  int h = max_y - min_y + 2 * pad + 1;
  if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
    return false;

  unsigned char *buf = calloc((size_t)w * (size_t)h * 4, 1);
  if (!buf)
    return false;
  float lx[3], ly[3];
  for (int i = 0; i < 3; i++) {
    lx[i] = pts[i][0] - (float)bx + 0.5f;
    ly[i] = pts[i][1] - (float)by + 0.5f;
  }
  float area =
      (lx[1] - lx[0]) * (ly[2] - ly[0]) - (ly[1] - ly[0]) * (lx[2] - lx[0]);
  if (fabsf(area) < 1e-6f) {
    free(buf);
    return false;
  }
  float sign = area > 0.0f ? 1.0f : -1.0f;
  float cr = (float)((spec.color >> 16) & 0xFF);
  float cg = (float)((spec.color >> 8) & 0xFF);
  float cb = (float)(spec.color & 0xFF);
  float alpha_base = spec.opaque ? 1.0f : (float)opacity_alpha16() / 65535.0f;

  for (int py = 0; py < h; py++) {
    for (int px = 0; px < w; px++) {
      float qx = (float)px, qy = (float)py;
      float cov;
      if (spec.filled) {
        cov = 1.0f;
        for (int e = 0; e < 3; e++) {
          int n = (e + 1) % 3;
          float ex = lx[n] - lx[e], ey = ly[n] - ly[e];
          float len = sqrtf(ex * ex + ey * ey);
          if (len < 1e-6f)
            continue;
          float d = ((qy - ly[e]) * ex - (qx - lx[e]) * ey) / len * sign;
          if (d < cov)
            cov = d;
        }
        cov += 0.5f;
      } else {
        cov = 1.0f;
        for (int e = 0; e < 3 && cov > 0.0f; e++) {
          int n = (e + 1) % 3;
          float ax = lx[e], ay = ly[e];
          float ex = lx[n] - ax, ey = ly[n] - ay;
          float denom = ex * ex + ey * ey;
          float u = 0.0f;
          if (denom > 1e-6f) {
            u = ((qx - ax) * ex + (qy - ay) * ey) / denom;
            if (u < 0.0f)
              u = 0.0f;
            if (u > 1.0f)
              u = 1.0f;
          }
          float dx = qx - (ax + u * ex), dy = qy - (ay + u * ey);
          float d = sqrtf(dx * dx + dy * dy);
          float edge_cov = (float)t * 0.5f - d + 0.5f;
          if (edge_cov < cov)
            cov = edge_cov;
        }
      }
      if (cov <= 0.0f)
        continue;
      if (cov > 1.0f)
        cov = 1.0f;
      float a8 = alpha_base * cov;
      unsigned char A = (unsigned char)(a8 * 255.0f + 0.5f);
      if (A == 0)
        continue;
      size_t o = ((size_t)py * (size_t)w + (size_t)px) * 4;
      buf[o + 0] = (unsigned char)(cb * a8 + 0.5f);
      buf[o + 1] = (unsigned char)(cg * a8 + 0.5f);
      buf[o + 2] = (unsigned char)(cr * a8 + 0.5f);
      buf[o + 3] = A;
    }
  }
  draw_measure_track(bx, by, w, h);
  return blit_argb_buf(buf, w, h, bx, by, true, true);
}

static unsigned char *line_argb_buffer(const int x1, const int y1, const int x2,
                                       const int y2, const int w, const int h,
                                       const unsigned long color,
                                       const float thickness,
                                       const float alpha) {
  if (x1 == x2 || y1 == y2) {
    unsigned char *buf = calloc((size_t)w * (size_t)h * 4, 1);
    if (!buf)
      return NULL;
    float cr = (float)((color >> 16) & 0xFF);
    float cg = (float)((color >> 8) & 0xFF);
    float cb = (float)(color & 0xFF);
    for (int py = 0; py < h; py++) {
      for (int px = 0; px < w; px++) {
        if (x1 == x2) {
          int d = px - x1;
          int ad = d < 0 ? -d : d;
          int half = (int)thickness / 2;
          if (ad > half)
            continue;
        } else {
          int d = py - y1;
          int ad = d < 0 ? -d : d;
          int half = (int)thickness / 2;
          if (ad > half)
            continue;
        }
        float a8 = alpha;
        size_t o = ((size_t)py * (size_t)w + (size_t)px) * 4;
        buf[o + 0] = (unsigned char)(cb * a8 + 0.5f);
        buf[o + 1] = (unsigned char)(cg * a8 + 0.5f);
        buf[o + 2] = (unsigned char)(cr * a8 + 0.5f);
        buf[o + 3] = (unsigned char)(a8 * 255.0f + 0.5f);
      }
    }
    return buf;
  }
  unsigned char *buf = calloc((size_t)w * (size_t)h * 4, 1);
  if (!buf)
    return NULL;
  float fx1 = (float)x1, fy1 = (float)y1;
  float fx2 = (float)x2, fy2 = (float)y2;
  float dx = fx2 - fx1, dy = fy2 - fy1;
  float len2 = dx * dx + dy * dy;
  float cr = (float)((color >> 16) & 0xFF);
  float cg = (float)((color >> 8) & 0xFF);
  float cb = (float)(color & 0xFF);
  float radius = thickness * 0.5f;
  for (int py = 0; py < h; py++) {
    for (int px = 0; px < w; px++) {
      float pxc = (float)px + 0.5f - fx1;
      float pyc = (float)py + 0.5f - fy1;
      float d;
      if (len2 < 1e-6f) {
        d = sqrtf(pxc * pxc + pyc * pyc);
      } else {
        float tt = (pxc * dx + pyc * dy) / len2;
        if (tt < 0.0f)
          tt = 0.0f;
        else if (tt > 1.0f)
          tt = 1.0f;
        float qx = pxc - tt * dx, qy = pyc - tt * dy;
        d = sqrtf(qx * qx + qy * qy);
      }
      float cov = radius - d + 0.5f;
      if (cov <= 0.0f)
        continue;
      if (cov > 1.0f)
        cov = 1.0f;
      float a8 = alpha * cov;
      unsigned char A = (unsigned char)(a8 * 255.0f + 0.5f);
      if (A == 0)
        continue;
      size_t o = ((size_t)py * (size_t)w + (size_t)px) * 4;
      buf[o + 0] = (unsigned char)(cb * a8 + 0.5f);
      buf[o + 1] = (unsigned char)(cg * a8 + 0.5f);
      buf[o + 2] = (unsigned char)(cr * a8 + 0.5f);
      buf[o + 3] = A;
    }
  }
  return buf;
}

bool Platform_DrawLineRaw(DrawLineRaw spec) {
  if (!x11_raw_can_draw())
    return false;
  int x1, y1, x2, y2;
  int t = draw_line_prep(&(DrawLinePrep){.spec = &spec,
                                         .off_x = draw_state_get()->off_x,
                                         .off_y = draw_state_get()->off_y,
                                         .x1 = &x1,
                                         .y1 = &y1,
                                         .x2 = &x2,
                                         .y2 = &y2});
  int thickness = t > 0 ? t : 1;
  int pad = (int)((float)thickness * 0.5f) + 2;
  int bx = (x1 < x2 ? x1 : x2) - pad;
  int by = (y1 < y2 ? y1 : y2) - pad;
  int w = abs(x2 - x1) + thickness + 2 * pad;
  int h = abs(y2 - y1) + thickness + 2 * pad;
  float alpha = 1.0f;
  unsigned char *buf = line_argb_buffer(x1 - bx, y1 - by, x2 - bx, y2 - by, w,
                                        h, spec.color, (float)thickness, alpha);
  return blit_argb_buf(buf, w, h, bx, by, true, false);
}

bool Platform_DrawCircleRaw(DrawCircleRaw spec) {
  if (!x11_raw_can_draw() || spec.radius <= 0)
    return false;
  int cx, cy;
  int t = draw_circle_prep(&(DrawCirclePrep){.spec = &spec,
                                             .off_x = draw_state_get()->off_x,
                                             .off_y = draw_state_get()->off_y,
                                             .cx = &cx,
                                             .cy = &cy});
  GC gc = x11_raw_prepare(spec.color, t);
  if (!gc)
    return false;
  Drawable d = XftDrawDrawable(g_draw_xd);
  unsigned dd = (unsigned)(spec.radius * 2);
  if (spec.filled)
    XFillArc(g_draw_dpy, d, gc, cx - spec.radius, cy - spec.radius, dd, dd, 0,
             360 * 64);
  else
    XDrawArc(g_draw_dpy, d, gc, cx - spec.radius, cy - spec.radius, dd, dd, 0,
             360 * 64);
  (void)t;
  return true;
}

void Platform_GetTextLayoutMetrics(int *line_h, int *row_h, int *list_top) {
  Display *dpy = x11_get_display();
  FontHandle font = x11_create_font_on_display(dpy, FontSize, UsedFont);
  int lh = FontSize;
  int rh = prompt_row_height();
  int lt = prompt_list_top();
  Platform_DestroyFont(font);
  if (line_h)
    *line_h = lh;
  if (row_h)
    *row_h = rh;
  if (list_top)
    *list_top = lt;
}
