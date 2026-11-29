#include <windows.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <objidl.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "core/types.h"
#include "deps/log.h"
#include "helpers/win32/raw_platform_win32.h"
#include "platform/platform.h"

int Platform_CopyToClipboard(const char *text) {
  if (text == NULL)
    return 0;

  size_t len = strlen(text);
  if (len == 0)
    return 0;

  char *clean_text = (char *)malloc(len + 1);
  if (clean_text == NULL)
    return 0;

  size_t write_idx = 0;
  for (size_t i = 0; i < len; i++) {
    if (text[i] != '\r') {
      clean_text[write_idx++] = text[i];
    }
  }
  clean_text[write_idx] = '\0';

  len = write_idx;
  if (len == 0) {
    free(clean_text);
    return 0;
  }

  int wlen = MultiByteToWideChar(CP_UTF8, 0, clean_text, -1, NULL, 0);
  if (wlen <= 0) {
    free(clean_text);
    return 0;
  }
  size_t bytes = (size_t)wlen * sizeof(wchar_t);
  HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (hMem == NULL) {
    free(clean_text);
    return 0;
  }

  wchar_t *pMem = (wchar_t *)GlobalLock(hMem);
  if (pMem == NULL) {
    GlobalFree(hMem);
    free(clean_text);
    return 0;
  }

  if (MultiByteToWideChar(CP_UTF8, 0, clean_text, -1, pMem, wlen) != wlen) {
    GlobalUnlock(hMem);
    GlobalFree(hMem);
    free(clean_text);
    return 0;
  }
  GlobalUnlock(hMem);
  free(clean_text);

  if (!OpenClipboard(NULL)) {
    GlobalFree(hMem);
    return 0;
  }

  if (!EmptyClipboard()) {
    GlobalFree(hMem);
    CloseClipboard();
    return 0;
  }

  if (SetClipboardData(CF_UNICODETEXT, hMem) == NULL) {
    GlobalFree(hMem);
    CloseClipboard();
    return 0;
  }
  CloseClipboard();
  return 1;
}

int Platform_SetFileToClipboard(const char *path) {
  if (path == NULL || path[0] == 0)
    return 0;
  wchar_t wpath[MAX_PATH * 2];
  int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath,
                                 (int)(sizeof(wpath) / sizeof(wpath[0])));
  if (wlen <= 1) {
    wlen = MultiByteToWideChar(CP_ACP, 0, path, -1, wpath,
                               (int)(sizeof(wpath) / sizeof(wpath[0])));
    if (wlen <= 1)
      return 0;
  }
  size_t bytes = (size_t)(wlen - 1) * sizeof(wchar_t) + sizeof(wchar_t);
  HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DROPFILES) + bytes);
  if (hMem == NULL)
    return 0;
  DROPFILES *df = (DROPFILES *)GlobalLock(hMem);
  if (df == NULL) {
    GlobalFree(hMem);
    return 0;
  }
  memset(df, 0, sizeof(DROPFILES));
  df->pFiles = sizeof(DROPFILES);
  df->pt.x = 0;
  df->pt.y = 0;
  df->fNC = FALSE;
  df->fWide = TRUE;
  memcpy((char *)df + sizeof(DROPFILES), wpath, bytes);
  GlobalUnlock(hMem);
  if (!OpenClipboard(NULL)) {
    GlobalFree(hMem);
    return 0;
  }
  if (!EmptyClipboard()) {
    GlobalFree(hMem);
    CloseClipboard();
    return 0;
  }
  if (SetClipboardData(CF_HDROP, hMem) == NULL) {
    GlobalFree(hMem);
    CloseClipboard();
    return 0;
  }
  CloseClipboard();
  return 1;
}

int Platform_CopyImageToClipboard(const unsigned char *png, size_t len) {
  if (!png || len == 0)
    return 0;
  char tmp[MAX_PATH];
  DWORD n = GetTempPathA(MAX_PATH, tmp);
  if (n == 0 || n >= MAX_PATH) {
    log_error("Platform_CopyImageToClipboard: GetTempPathA failed err=%lu",
              GetLastError());
    return 0;
  }
  snprintf(tmp + strlen(tmp), MAX_PATH - strlen(tmp), "clip_up.png");
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return 0;
  size_t w = fwrite(png, 1, len, f);
  fclose(f);
  if (w != len) {
    remove(tmp);
    return 0;
  }
  wchar_t wtmp[512];
  MultiByteToWideChar(CP_ACP, 0, tmp, -1, wtmp, 512);
  GpBitmap *bmp = NULL;
  if (GdipCreateBitmapFromFile(wtmp, &bmp) != 0 || !bmp) {
    remove(tmp);
    return 0;
  }
  HBITMAP hbm = NULL;
  if (GdipCreateHBITMAPFromBitmap((GpImage *)bmp, &hbm, 0) != 0 || !hbm) {
    GdipDisposeImage((GpImage *)bmp);
    remove(tmp);
    return 0;
  }
  GdipDisposeImage((GpImage *)bmp);
  remove(tmp);
  BITMAP bm;
  memset(&bm, 0, sizeof(bm));
  if (GetObjectA(hbm, sizeof(bm), &bm) == 0) {
    DeleteObject(hbm);
    return 0;
  }
  int width = bm.bmWidth;
  int height = abs(bm.bmHeight);
  if (width <= 0 || height <= 0) {
    DeleteObject(hbm);
    return 0;
  }
  int stride = ((width * 32 + 31) / 32) * 4;
  size_t img = (size_t)stride * (size_t)height;
  HGLOBAL hDib = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + img);
  if (!hDib) {
    DeleteObject(hbm);
    return 0;
  }
  BITMAPINFOHEADER *hdr = (BITMAPINFOHEADER *)GlobalLock(hDib);
  if (!hdr) {
    GlobalFree(hDib);
    DeleteObject(hbm);
    return 0;
  }
  memset(hdr, 0, sizeof(*hdr));
  hdr->biSize = sizeof(*hdr);
  hdr->biWidth = width;
  hdr->biHeight = bm.bmHeight;
  hdr->biPlanes = 1;
  hdr->biBitCount = 32;
  hdr->biCompression = BI_RGB;
  hdr->biSizeImage = (DWORD)img;
  HDC hdc = GetDC(NULL);
  int lines = GetDIBits(hdc, hbm, 0, (UINT)height, (BYTE *)hdr + sizeof(*hdr),
                        (BITMAPINFO *)hdr, DIB_RGB_COLORS);
  ReleaseDC(NULL, hdc);
  GlobalUnlock(hDib);
  DeleteObject(hbm);
  if (lines == 0) {
    GlobalFree(hDib);
    return 0;
  }
  if (!OpenClipboard(NULL)) {
    GlobalFree(hDib);
    return 0;
  }
  EmptyClipboard();
  if (!SetClipboardData(CF_DIB, hDib)) {
    CloseClipboard();
    GlobalFree(hDib);
    return 0;
  }
  CloseClipboard();
  log_info("Platform_CopyImageToClipboard ok %dx%d", width, height);
  return 1;
}

int Platform_GetClipboardImage(unsigned char **out_bytes, size_t *out_len,
                               char **out_mime) {
  if (!out_bytes || !out_len || !out_mime)
    return 0;
  *out_bytes = NULL;
  *out_len = 0;
  *out_mime = NULL;

  bool clip_open = false;
  for (int i = 0; i < 8 && !clip_open; i++) {
    clip_open = OpenClipboard(NULL) != FALSE;
    if (!clip_open)
      Sleep(10);
  }
  if (!clip_open)
    return 0;

  HANDLE h = GetClipboardData(CF_DIBV5);
  if (!h)
    h = GetClipboardData(CF_DIB);
  if (!h)
    goto fail;

  BYTE *base = (BYTE *)GlobalLock(h);
  if (!base)
    goto fail;
  SIZE_T total = GlobalSize(h);
  BITMAPINFOHEADER *hdr = (BITMAPINFOHEADER *)base;
  if (total < sizeof(BITMAPINFOHEADER) || hdr->biWidth <= 0 ||
      hdr->biHeight == 0 || hdr->biPlanes != 1)
    goto unlock_fail;

  DWORD bpp = hdr->biBitCount;
  if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32)
    goto unlock_fail;
  if (hdr->biCompression != BI_RGB && hdr->biCompression != BI_BITFIELDS)
    goto unlock_fail;

  int height = hdr->biHeight < 0 ? -hdr->biHeight : hdr->biHeight;
  size_t bits_off = hdr->biSize;
  if (hdr->biCompression == BI_BITFIELDS &&
      hdr->biSize == sizeof(BITMAPINFOHEADER))
    bits_off += 12;
  if (bpp <= 8) {
    DWORD colors = hdr->biClrUsed ? hdr->biClrUsed : (1u << bpp);
    bits_off += (size_t)colors * sizeof(RGBQUAD);
  }
  size_t stride =
      (((size_t)hdr->biWidth * bpp + 31) / 32) * 4;
  if (stride == 0 || bits_off > total ||
      (size_t)height > (total - bits_off) / stride)
    goto unlock_fail;

  HBITMAP hbm = CreateDIBitmap(NULL, hdr, CBM_INIT, base + bits_off,
                               (BITMAPINFO *)base, DIB_RGB_COLORS);
  GlobalUnlock(h);
  CloseClipboard();
  clip_open = false;
  if (!hbm)
    return 0;

  win32_gdiplus_ready();
  GpBitmap *bmp = NULL;
  if (GdipCreateBitmapFromHBITMAP(hbm, NULL, &bmp) != 0 || !bmp) {
    DeleteObject(hbm);
    return 0;
  }

  static const GUID kPng = {0x557CF406, 0x1A04, 0x11D3, 0x9A,
                            0x73,       0x00,   0x00,  0xF8,
                            0x1E,       0xF3,   0x2E};
  IStream *stream = NULL;
  if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &stream)) || !stream) {
    GdipDisposeImage((GpImage *)bmp);
    DeleteObject(hbm);
    return 0;
  }
  if (GdipSaveImageToStream((GpImage *)bmp, stream, &kPng, NULL) != 0) {
    stream->lpVtbl->Release(stream);
    GdipDisposeImage((GpImage *)bmp);
    DeleteObject(hbm);
    return 0;
  }
  GdipDisposeImage((GpImage *)bmp);
  DeleteObject(hbm);

  HGLOBAL png_mem = NULL;
  if (FAILED(GetHGlobalFromStream(stream, &png_mem)) || !png_mem) {
    stream->lpVtbl->Release(stream);
    return 0;
  }
  SIZE_T png_len = GlobalSize(png_mem);
  void *png_data = png_len ? GlobalLock(png_mem) : NULL;
  if (png_data && png_len) {
    *out_bytes = (unsigned char *)malloc((size_t)png_len);
    if (*out_bytes) {
      memcpy(*out_bytes, png_data, (size_t)png_len);
      *out_len = (size_t)png_len;
      *out_mime = strdup("image/png");
      if (!*out_mime) {
        free(*out_bytes);
        *out_bytes = NULL;
        *out_len = 0;
      }
    }
  }
  if (png_data)
    GlobalUnlock(png_mem);
  stream->lpVtbl->Release(stream);
  return *out_bytes ? 1 : 0;

unlock_fail:
  GlobalUnlock(h);
fail:
  if (clip_open)
    CloseClipboard();
  return 0;
}
