#ifndef HELPERS_X11_H
#define HELPERS_X11_H

#include <pthread.h>
#include <stdbool.h>
#include "deps/log.h"

void x11_img_cache_free_all(void);
void x11_border_cache_free_all(void);
void x11_fallback_font_cache_free_all(void);
bool x11_prewarm_image(Display *dpy, const char *path);

#endif
