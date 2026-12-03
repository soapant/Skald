#ifndef RAW_PLATFORM_X11_H
#define RAW_PLATFORM_X11_H

#include <stdbool.h>
#include <pthread.h>
#include <X11/Xatom.h>
#include "core/types/window.h"
#include <X11/extensions/Xrandr.h>
#include <sys/wait.h>
#include <poll.h>
#include <glob.h>
#include <sys/file.h>
#include <curl/curl.h>
#include "helpers/x11/raw_misc_x11.h"
#include "helpers/x11/env_helpers_x11.h"
#include "wm/wm.h"
#include "helpers/x11/clipboard_x11.h"

extern pthread_mutex_t g_font_cache_mtx;

bool x11_font_is_cached(Display *dpy, XftFont *xft);
bool x11_font_was_retired(Display *dpy, XftFont *xft);
void x11_font_cache_free_all(void);
void x11_cleanup_per_feature_edit_map(void);
int x11_button(int button);
unsigned char x11_mask_extract(unsigned long pixel, unsigned long mask);

#endif
