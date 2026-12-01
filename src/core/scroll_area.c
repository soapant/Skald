#include "core/scroll_area.h"

#include <stdio.h>
#include <string.h>

#include "core/context.h"
#include "core/window_manager.h"
#include "core/owner_registry.h"
#include "helpers/helpers_ui.h"
#include "platform/platform.h"
#include "helpers/helpers_misc.h"
#include "deps/log.h"
#include "deps/stb_ds.h"
#include "core/owner_purge.h"

#define SCROLL_STALE_LIMIT 256
#define SCROLL_DEFAULT_WHEEL_PX 48

typedef struct {
  bool used;
  char name[128];
  int *off_x;
  int *off_y;
  int local_off_x;
  int local_off_y;
  int root_x;
  int root_y;
  int w;
  int h;
  int content_w;
  int content_h;
  int wheel_px;
  OwnerTag tag;
  const Popup *popup;
  unsigned long seq;
} ScrollSlot;

typedef struct {
  int slot;
  int base_off_x;
  int base_off_y;
} ScrollDrawFrame;

static ScrollSlot **g_slots;
#define g_slot_count arrlenu(g_slots)
static ScrollDrawFrame *g_draw_stack;
#define g_draw_depth arrlenu(g_draw_stack)
static unsigned long g_seq = 0;
static void *g_scroll_mutex = NULL;

static void scroll_lock_init(void) { lazy_mutex_get(&g_scroll_mutex); }

#define SCROLL_LOCK()                                                          \
  do {                                                                         \
    scroll_lock_init();                                                        \
    Platform_MutexLock(g_scroll_mutex);                                        \
  } while (0)
#define SCROLL_UNLOCK() Platform_MutexUnlock(g_scroll_mutex)

static int clamp_scroll(int value, int content, int view) {
  int max = content - view;
  if (max < 0)
    max = 0;
  if (value < 0)
    return 0;
  if (value > max)
    return max;
  return value;
}

static void scroll_purge_stale(void) {
  unsigned long cutoff =
      g_seq > SCROLL_STALE_LIMIT ? g_seq - SCROLL_STALE_LIMIT : 0;
  for (size_t i = 0; i < g_slot_count; i++) {
    if (g_slots[i]->used && g_slots[i]->seq < cutoff) {
      owner_tag_clear(&g_slots[i]->tag);
      memset(g_slots[i], 0, sizeof(*g_slots[i]));
    }
  }
}

static int scroll_slot_find(const ScrollArea *spec) {
  for (size_t i = 0; i < g_slot_count; i++) {
    ScrollSlot *slot = g_slots[i];
    if (!slot->used)
      continue;
    if (spec->name && spec->name[0]) {
      if (strcmp(slot->name, spec->name) == 0)
        return i;
    } else if (slot->off_x == spec->off_x && slot->off_y == spec->off_y) {
      return i;
    }
  }
  return -1;
}

static int scroll_slot_alloc(void) {
  for (size_t i = 0; i < g_slot_count; i++) {
    if (!g_slots[i]->used)
      return (int)i;
  }
  if (g_slot_count == 0) {
    ScrollSlot *slot = (ScrollSlot *)calloc(1, sizeof(ScrollSlot));
    if (!slot) {
      log_error("scroll area: out of memory allocating slot");
      return -1;
    }
    arrput(g_slots, slot);
    return 0;
  }
  size_t oldest = 0;
  unsigned long oldest_seq = g_slots[0]->seq;
  for (size_t i = 1; i < g_slot_count; i++) {
    if (g_slots[i]->seq < oldest_seq) {
      oldest = i;
      oldest_seq = g_slots[i]->seq;
    }
  }
  return (int)oldest;
}

static void scroll_area_window_origin(int *out_x, int *out_y,
                                      const Popup **out_popup) {
  SkaldContext *ctx = SkaldContext_Get();
  WindowManager *wm = window_manager_get();
  const Popup *top = wm ? window_manager_get_top_popup(wm) : NULL;
  if (out_popup)
    *out_popup = top;
  if (ctx && Platform_WindowToRoot(ctx->window.hPopupWnd, out_x, out_y))
    return;
  if (top && Platform_WindowToRoot(top->handle, out_x, out_y))
    return;
  *out_x = 0;
  *out_y = 0;
}

bool scroll_area_begin(const ScrollArea *spec) {
  if (!spec || spec->w <= 0 || spec->h <= 0)
    return false;
  int base_off_x = 0, base_off_y = 0;
  get_draw_offset(&base_off_x, &base_off_y);
  int origin_x = 0, origin_y = 0;
  const Popup *popup = NULL;
  scroll_area_window_origin(&origin_x, &origin_y, &popup);

  int off_x = spec->off_x ? *spec->off_x : 0;
  int off_y = spec->off_y ? *spec->off_y : 0;
  off_x = clamp_scroll(off_x, spec->content_w, spec->w);
  off_y = clamp_scroll(off_y, spec->content_h, spec->h);
  if (spec->off_x)
    *spec->off_x = off_x;
  if (spec->off_y)
    *spec->off_y = off_y;

  SCROLL_LOCK();
  scroll_purge_stale();
  int index = scroll_slot_find(spec);
  if (index < 0)
    index = scroll_slot_alloc();
  if (index < 0) {
    SCROLL_UNLOCK();
    return false;
  }
  ScrollSlot *slot = g_slots[index];

  owner_tag_clear(&slot->tag);
  memset(slot, 0, sizeof(*slot));
  slot->used = true;
  if (spec->name && spec->name[0])
    snprintf(slot->name, sizeof(slot->name), "%s", spec->name);
  slot->local_off_x = off_x;
  slot->local_off_y = off_y;
  slot->off_x = spec->off_x ? spec->off_x : &slot->local_off_x;
  slot->off_y = spec->off_y ? spec->off_y : &slot->local_off_y;
  slot->root_x = spec->x + base_off_x + origin_x;
  slot->root_y = spec->y + base_off_y + origin_y;
  slot->w = spec->w;
  slot->h = spec->h;
  slot->content_w = spec->content_w;
  slot->content_h = spec->content_h;
  slot->wheel_px =
      spec->wheel_px > 0 ? spec->wheel_px : SCROLL_DEFAULT_WHEEL_PX;
  owner_tag_set(&slot->tag, spec->owner, 0);
  slot->popup = popup;
  slot->seq = ++g_seq;

  ScrollDrawFrame *frame = arraddnptr(g_draw_stack, 1);
  frame->slot = index;
  frame->base_off_x = base_off_x;
  frame->base_off_y = base_off_y;
  SCROLL_UNLOCK();

  set_draw_offset(base_off_x - off_x, base_off_y - off_y);
  return true;
}

void scroll_area_end(void) {
  int base_off_x = 0, base_off_y = 0;
  bool restore = false;
  SCROLL_LOCK();
  if (g_draw_depth > 0) {
    ScrollDrawFrame frame = arrlast(g_draw_stack);
    (void)arrpop(g_draw_stack);
    base_off_x = frame.base_off_x;
    base_off_y = frame.base_off_y;
    restore = true;
  }
  SCROLL_UNLOCK();
  if (restore)
    set_draw_offset(base_off_x, base_off_y);
}

bool scroll_area_dispatch_wheel(const ScrollWheelDispatch *spec) {
  if (!spec || (spec->dx == 0 && spec->dy == 0))
    return false;

  bool consumed = false;
  SCROLL_LOCK();
  int best = -1;
  unsigned long best_seq = 0;
  for (size_t i = 0; i < g_slot_count; i++) {
    ScrollSlot *slot = g_slots[i];
    if (!slot->used || slot->seq <= best_seq)
      continue;
    if (slot->popup != spec->top)
      continue;
    if (spec->root_x < slot->root_x || spec->root_y < slot->root_y)
      continue;
    if (spec->root_x >= slot->root_x + slot->w ||
        spec->root_y >= slot->root_y + slot->h)
      continue;
    best = (int)i;
    best_seq = slot->seq;
  }
  if (best >= 0) {
    ScrollSlot *slot = g_slots[best];
    int off_x = slot->off_x ? *slot->off_x : 0;
    int off_y = slot->off_y ? *slot->off_y : 0;
    off_x = clamp_scroll(off_x + spec->dx * slot->wheel_px, slot->content_w,
                         slot->w);
    off_y = clamp_scroll(off_y + spec->dy * slot->wheel_px, slot->content_h,
                         slot->h);
    if (slot->off_x)
      *slot->off_x = off_x;
    if (slot->off_y)
      *slot->off_y = off_y;
    consumed = true;
  }
  SCROLL_UNLOCK();
  return consumed;
}

static void scroll_slot_destroy(void *element) {
  ScrollSlot *slot = (ScrollSlot *)element;
  owner_tag_clear(&slot->tag);
  memset(slot, 0, sizeof(*slot));
}

OWNER_PURGE_REGISTER2(scroll_area_purge_owner)

void scroll_area_purge_owner(const char *path_a, const char *path_b) {
  SCROLL_LOCK();
  OWNER_PURGE_PTRS(g_slots, ScrollSlot, path_a, path_b, 0, scroll_slot_destroy);
  SCROLL_UNLOCK();
}
