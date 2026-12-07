#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/widget_registry.h"
#include "deps/log.h"
#include "platform/platform.h"
#include "platform/wm_platform.h"
#include "helpers/helpers_monitor.h"
#include "platform/widget.h"
#include "helpers/helpers_owner.h"
#include "core/hover_widget.h"
#include "helpers/helpers_render_thread.h"
#include "helpers/helpers_ui.h"
#include "helpers/helpers_input_state.h"
#include "config_values.h"
#include "core/types/window.h"
#include "core/types/keys.h"
#include "deps/stb_ds.h"
#include "helpers/helpers_misc.h"
#include "core/owner_purge.h"
#include "core/checkbox.h"
#include "core/slider.h"

static Widget **widgets;
#define widget_count arrlenu(widgets)
static int widget_seq = 0;
static unsigned widget_gen = 1;

static Widget *key_capture_target = NULL;
static bool key_capture_pinned = false;
static bool key_capture_blocked = false;
static long long key_capture_swallow_until = 0;
static void *key_capture_mutex = NULL;

static void key_capture_lock_init(void) { lazy_mutex_get(&key_capture_mutex); }

#define KC_LOCK()                                                              \
  do {                                                                         \
    key_capture_lock_init();                                                   \
    Platform_MutexLock(key_capture_mutex);                                     \
  } while (0)
#define KC_UNLOCK() Platform_MutexUnlock(key_capture_mutex)

static void widget_destroy_internal(Widget *widget);

bool widget_key_capture_active(void) {
  KC_LOCK();
  bool active = key_capture_target != NULL ||
                Platform_GetWallClockMs() < key_capture_swallow_until;
  KC_UNLOCK();
  return active;
}

bool widget_key_capture_push(int vk, int mods, bool down, bool repeat) {
  KC_LOCK();
  Widget *widget = key_capture_target;
  if (!widget) {
    KC_UNLOCK();
    return false;
  }
  if (vk == VK_ESCAPE && down && widget->capture_keys) {
    key_capture_target = NULL;
    key_capture_pinned = false;
    key_capture_swallow_until = Platform_GetWallClockMs() + 150;
    KC_UNLOCK();
    widget_destroy_internal(widget);
    return true;
  }
  WidgetKey key = {.vk = vk, .mods = mods, .down = down, .repeat = repeat};
  int next = (widget->key_tail + 1) % WIDGET_KEY_QUEUE_MAX;
  if (next == widget->key_head) {
    widget->key_dropped++;
  } else {
    widget->key_queue[widget->key_tail] = key;
    widget->key_tail = next;
  }
  KC_UNLOCK();
  return true;
}

void widget_key_capture_clear(Widget *widget) {
  KC_LOCK();
  if (key_capture_target == widget) {
    key_capture_target = NULL;
    key_capture_pinned = false;
  }
  KC_UNLOCK();
}

void widget_key_capture_release_pin(void) {
  KC_LOCK();
  key_capture_pinned = false;
  key_capture_blocked = true;
  key_capture_target = NULL;
  KC_UNLOCK();
}

bool widget_poll_key(Widget *widget, WidgetKey *out) {
  if (!widget || !out)
    return false;
  KC_LOCK();
  bool got = false;
  if (widget->key_head != widget->key_tail) {
    *out = widget->key_queue[widget->key_head];
    widget->key_head = (widget->key_head + 1) % WIDGET_KEY_QUEUE_MAX;
    got = true;
  }
  KC_UNLOCK();
  return got;
}

static void *widget_mutex = NULL;

static void widget_mutex_init(void) { lazy_mutex_get(&widget_mutex); }

#define W_LOCK()                                                               \
  do {                                                                         \
    widget_mutex_init();                                                       \
    Platform_MutexLock(widget_mutex);                                          \
  } while (0)
#define W_UNLOCK() Platform_MutexUnlock(widget_mutex)

static void widget_monitor_geometry(int monitor, int *x, int *y, int *w,
                                    int *h) {
  int count = monitor_count();
  int idx = (monitor > 0 && monitor <= count) ? monitor : 0;
  if (monitor_geometry_at(
          &(MonitorGeometryAt){.index = idx, .x = x, .y = y, .w = w, .h = h}))
    return;
  Platform_GetMonitorGeometry(x, y, w, h);
}

unsigned widget_bump_generation(void) { return ++widget_gen; }

unsigned widget_current_generation(void) { return widget_gen; }

static Widget *widget_find_by_name_locked(const char *name) {
  if (!name || !name[0])
    return NULL;
  for (size_t i = 0; i < widget_count; i++) {
    if (widgets[i] && strcmp(widgets[i]->name, name) == 0)
      return widgets[i];
  }
  return NULL;
}

WidgetList widget_list_snapshot(void) {
  WidgetList out = {0};
  W_LOCK();
  if (widget_count > 0) {
    out.items = (Widget **)malloc(sizeof(Widget *) * widget_count);
    if (out.items) {
      for (size_t i = 0; i < widget_count; i++)
        out.items[i] = widgets[i];
      out.count = widget_count;
    }
  }
  W_UNLOCK();
  return out;
}

static void widget_relayout(void);

static Pos hover_pos = {0, 0};
static Timer hover_at_timer = {0};
static bool hover_valid = false;

static void widget_hover_poll(void) {
  Timer now = Platform_StartTimer();
  if (hover_valid && Platform_EndTimer(hover_at_timer) < 400.0) {
    return;
  }
  int mx, my;
  Platform_GetMousePos(&mx, &my);
  hover_pos = (Pos){mx, my};
  hover_at_timer = now;
  hover_valid = true;
}

typedef struct HoverJob {
  Widget *w;
  int epoch;
  struct HoverJob *next;
} HoverJob;

static HoverJob *hover_head;
static HoverJob *hover_tail;
static void *hover_mutex;

static void hover_queue_init(void) {
  hover_mutex = lazy_mutex_get(&hover_mutex);
}

static void hover_queue_push(HoverJob *job) {
  hover_queue_init();
  if (!hover_mutex) {
    free(job);
    return;
  }
  Platform_MutexLock(hover_mutex);
  if (hover_tail)
    hover_tail->next = job;
  else
    hover_head = job;
  hover_tail = job;
  Platform_MutexUnlock(hover_mutex);
}

void widget_hover_service(void) {
  hover_queue_init();
  if (!hover_mutex)
    return;
  Platform_MutexLock(hover_mutex);
  HoverJob *job = hover_head;
  hover_head = NULL;
  hover_tail = NULL;
  Platform_MutexUnlock(hover_mutex);
  while (job) {
    HoverJob *next = job->next;
    Widget *w = job->w;
    if (w && widget_valid(w) && w->on_hover)
      w->on_hover();
    if (w) {
      W_LOCK();
      if (w->hover_epoch == job->epoch)
        w->hover_running = false;
      W_UNLOCK();
    }
    free(job);
    job = next;
  }
}

void widget_hover_clear(void) {
  hover_queue_init();
  if (!hover_mutex)
    return;
  Platform_MutexLock(hover_mutex);
  HoverJob *job = hover_head;
  hover_head = NULL;
  hover_tail = NULL;
  Platform_MutexUnlock(hover_mutex);
  while (job) {
    HoverJob *next = job->next;
    free(job);
    job = next;
  }
}

static void widget_render_frame(void *ud) {
  Widget *widget = (Widget *)ud;
  if (!widget)
    return;
  W_LOCK();
  bool dead = widget->dead;
  WidgetRenderFn render = dead ? NULL : widget->render;
  int x = widget->x, y = widget->y, w = widget->w, h = widget->h;
  int pad = widget->pad;
  bool auto_w = widget->auto_w, auto_h = widget->auto_h;
  void (*on_hover)(void) = widget->on_hover;
  bool hover_running = widget->hover_running;
  bool capture_keys = widget->capture_keys;
  bool prev_click_down = widget->prev_click_down;
  bool hovered = widget->hovered;
  unsigned long frame = widget->frame;
  int origin_x = widget->origin_x, origin_y = widget->origin_y;
  Timer created_at = widget->created_at;
  bool auto_size = auto_w || auto_h;
  W_UNLOCK();
  if (dead || !render)
    return;
  W_LOCK();
  widget->frame++;
  W_UNLOCK();
  frame++;
  bool hoverable = (on_hover != NULL);
  if (hoverable || capture_keys) {
    widget_hover_poll();
    bool inside = (x >= 0x7fffffff)
                      ? false
                      : (hover_pos.x >= x && hover_pos.x < x + w &&
                         hover_pos.y >= y && hover_pos.y < y + h);
    if (capture_keys) {
      bool click_down = input_mouse_state_down(MOUSE_BTN_LEFT);
      bool click_edge = click_down && !prev_click_down;
      KC_LOCK();
      if (!inside) {
        if (click_edge) {
          key_capture_pinned = false;
          key_capture_blocked = true;
          key_capture_target = NULL;
        } else {
          key_capture_blocked = false;
          if (key_capture_target == widget && !key_capture_pinned)
            key_capture_target = NULL;
        }
      } else if (click_edge) {
        key_capture_blocked = false;
        key_capture_target = widget;
        key_capture_pinned = true;
      } else if (!key_capture_blocked && !key_capture_pinned &&
                 key_capture_target != widget) {
        key_capture_target = widget;
      }
      KC_UNLOCK();
      W_LOCK();
      widget->key_hovered = inside;
      widget->prev_click_down = click_down;
      W_UNLOCK();
    }
    if (hoverable && inside && !hovered && on_hover && !hover_running) {
      HoverJob *job = (HoverJob *)calloc(1, sizeof(*job));
      if (job) {
        W_LOCK();
        widget->hover_epoch++;
        job->w = widget;
        job->epoch = widget->hover_epoch;
        widget->hover_running = true;
        W_UNLOCK();
        hover_queue_push(job);
      }
    }
    W_LOCK();
    widget->hovered = inside;
    W_UNLOCK();
    if (!inside) {
      Platform_HoverMessageRelease(widget->name);
      hover_widget_hide(widget->name);
    }
  }
  WidgetState st;
  st.width = w;
  st.height = h;
  st.frame = frame;
  st.elapsed = Platform_EndTimer(created_at);
  st.hovered = hovered;
  st.widget = widget;

  set_draw_offset(auto_size ? -origin_x : 0, 0);
  DrawCanvas *ds = draw_state_get();
  int prev_win_origin_x = ds->win_origin_x;
  int prev_win_origin_y = ds->win_origin_y;
  bool prev_win_origin_valid = ds->win_origin_valid;
  ds->win_origin_valid =
      x > -100000 && x < 100000 && y > -100000 && y < 100000;
  ds->win_origin_x = x;
  ds->win_origin_y = y;
  checkbox_frame_begin();
  slider_frame_begin();
  begin_measure();
  render(&st);
  ds->win_origin_x = prev_win_origin_x;
  ds->win_origin_y = prev_win_origin_y;
  ds->win_origin_valid = prev_win_origin_valid;
  int mw = 0, mh = 0, mx = 0, my = 0;
  end_measure(&mw, &mh);
  get_last_measure_origin(&mx, &my);
  mx += auto_size ? origin_x : 0;

  if (auto_size && (origin_x != mx || origin_y != my)) {
    W_LOCK();
    widget->origin_x = mx;
    widget->origin_y = my;
    W_UNLOCK();
    widget_invalidate(widget->win);
  }

  if (auto_w || auto_h) {
    int nw = (auto_w && mw > 0) ? mw + pad : w;
    int nh = (auto_h && mh > 0) ? mh + pad : h;

    if (nw != w || nh != h) {
      W_LOCK();
      widget->w = nw;
      widget->h = nh;
      W_UNLOCK();
      if (widget_is_valid(widget->win)) {
        Platform_Widget_Resize(widget->win, nw, nh);
      }
      widget_relayout();
    }
  }
}

static void widget_destroy_window(void *ud) {
  Widget *widget = (Widget *)ud;
  if (!widget)
    return;
  W_LOCK();
  widget->hovered = false;
  void *hover_thread = widget->hover_thread;
  if (hover_thread) {
    widget->hover_thread = NULL;
    widget->hover_running = false;
  }
  W_UNLOCK();
  Platform_HoverMessageRelease(widget->name);
  hover_widget_hide(widget->name);
  if (hover_thread)
    Platform_ThreadJoin(hover_thread);
  if (widget_is_valid(widget->win)) {
    Platform_Widget_Destroy(widget->win);
    Platform_Widget_FlushDestruction();
  }
  widget->win = NULL;
}

static void widget_reap(void *ud) {
  Widget *w = (Widget *)ud;
  if (!w)
    return;
  widget_key_capture_clear(w);
  owner_tag_clear(&w->tag);
  W_LOCK();
  for (size_t i = 0; i < widget_count;) {
    if (widgets[i] == w) {
      arrdel(widgets, i);
      continue;
    }
    i++;
  }
  W_UNLOCK();
  free(w);
}

static Widget **sync_destroy_widgets;

static void widget_destroy_and_reap(void *ud) {
  widget_destroy_window(ud);
  widget_reap(ud);
}

static void widget_purge_destroy(void *ud) {
  Widget *w = (Widget *)ud;
  if (!w)
    return;
  w->dead = true;
  widget_key_capture_clear(w);
  hover_widget_hide(w->name);
  render_thread_remove_frame_callback(widget_render_frame, w);
  if (!render_thread_post(widget_destroy_and_reap, w))
    arrput(sync_destroy_widgets, w);
}

static void widget_destroy_internal(Widget *widget) {
  if (!widget)
    return;
  W_LOCK();
  if (widget->dead) {
    W_UNLOCK();
    return;
  }
  widget->dead = true;
  W_UNLOCK();
  Platform_HoverMessageRelease(widget->name);
  hover_widget_hide(widget->name);
  render_thread_remove_frame_callback(widget_render_frame, widget);

  bool posted = render_thread_post(widget_destroy_and_reap, widget);
  if (!posted && render_thread_is_current_thread()) {
    widget_destroy_and_reap(widget);
    posted = true;
  }
  if (!posted) {
    W_LOCK();
    for (size_t i = 0; i < widget_count;) {
      if (widgets[i] == widget) {
        owner_tag_clear(&widget->tag);
        arrdel(widgets, i);
        continue;
      }
      i++;
    }
    W_UNLOCK();
    widget_key_capture_clear(widget);
    free(widget);
  }
  if (widget_count > 0)
    widget_relayout();
  Platform_Widget_FlushDestruction();
}

void widget_destroy(Widget *widget) { widget_destroy_internal(widget); }

void widget_purge_owner(const char *path_a, const char *path_b,
                        unsigned generation) {
  if (owner_purge_inactive(path_a, path_b))
    return;
  char *a = owner_strdup(path_a);
  char *b = owner_strdup(path_b);
  W_LOCK();
  size_t removed =
      OWNER_PURGE_PTRS(widgets, Widget, a, b, generation, widget_purge_destroy);
  W_UNLOCK();

  if (removed == 0) {
    owner_strfree(&a);
    owner_strfree(&b);
    return;
  }

  Widget **sync_destroy = sync_destroy_widgets;
  sync_destroy_widgets = NULL;
  for (size_t i = 0; i < arrlenu(sync_destroy); i++)
    widget_destroy_and_reap(sync_destroy[i]);
  arrfree(sync_destroy);

  render_thread_sync();

  W_LOCK();
  bool matched = false;
  for (size_t i = 0; i < widget_count; i++) {
    Widget *w = widgets[i];
    if (!w)
      continue;
    if (owner_tag_matches(&w->tag, a, b) && w->tag.gen <= generation) {
      matched = true;
      break;
    }
  }
  bool has_widgets = widget_count > 0;
  W_UNLOCK();

  if (has_widgets && (matched || removed > 0))
    widget_relayout();
  Platform_Widget_FlushDestruction();
  owner_strfree(&a);
  owner_strfree(&b);
}

bool widget_owner_active(const char *path) {
  if (!path || !path[0])
    return false;
  W_LOCK();
  bool active = OWNER_PTRS_HAVE_ACTIVE(widgets, Widget, widget_count, path);
  W_UNLOCK();
  return active;
}

static void widget_noop_click(void) {}

static void widget_attach_window(void *ud) {
  Widget *widget = (Widget *)ud;
  if (!widget)
    return;
  W_LOCK();
  if (widget->dead) {
    W_UNLOCK();
    return;
  }
  PlatformWidget *win = widget->win;
  bool has_bg = widget->has_bg;
  ColorRef bg_color = widget->bg_color;
  void (*click_cb)(void) = widget->on_click;
  bool capture_keys = widget->capture_keys;
  int x = widget->x, y = widget->y, w = widget->w, h = widget->h;
  int fps = widget->fps;
  bool no_bg = widget->no_bg;
  char name[WIDGET_NAME_MAX];
  snprintf(name, sizeof(name), "%s", widget->name);
  W_UNLOCK();
  if (!click_cb && capture_keys)
    click_cb = widget_noop_click;

  bool created = false;
  if (!widget_is_valid(win)) {
    set_draw_bg_color(has_bg ? bg_color : 0);
    win = Platform_Widget_Create(&(PlatformWidgetCreate){.x = x,
                                                         .y = y,
                                                         .w = w,
                                                         .h = h,
                                                         .fps = fps,
                                                         .no_bg = no_bg,
                                                         .on_click = click_cb,
                                                         .name = name});
    set_draw_bg_color(0);
    created = (win != NULL);
    W_LOCK();
    widget->win = win;
    if (created)
      widget->mapped = true;
    W_UNLOCK();
  } else {
    Platform_Widget_Move(win, x, y);
  }
  if (win) {
    Platform_Widget_SetBgColor(win, has_bg ? bg_color : 0);
    Platform_Widget_SetNoBg(win, no_bg);
    widget_set_fps(win, fps);
    if (created)
      widget_set_frame_callback(win, widget_render_frame, widget);
  }
}

static void widget_apply_geometry(Widget *widget, int x, int y) {
  W_LOCK();
  widget->x = x;
  widget->y = y;
  W_UNLOCK();
  if (render_thread_is_current_thread()) {
    widget_attach_window(widget);
    return;
  }
  if (!render_thread_ensure_started(widget->fps))
    return;
  if (!render_thread_post(widget_attach_window, widget))
    return;
}

static void widget_relayout(void) {
  typedef struct {
    Widget *widget;
    int w, h;
    int slot;
    int monitor;
    int gap;
    int key;
  } LayoutItem;

  LayoutItem *items = NULL;
  W_LOCK();
  for (size_t i = 0; i < widget_count; i++) {
    Widget *w = widgets[i];
    if (w && !w->free_pos) {
      LayoutItem *it = arraddnptr(items, 1);
      it->widget = w;
      it->w = w->w;
      it->h = w->h;
      it->slot = w->slot;
      it->monitor = w->monitor;
      it->gap = w->gap_override;
      it->key = w->order_set ? w->order : w->seq;
    }
  }
  W_UNLOCK();
  int n = (int)arrlenu(items);
  for (int i = 1; i < n; i++) {
    LayoutItem key = items[i];
    int k = i - 1;
    while (k >= 0 && items[k].key > key.key) {
      items[k + 1] = items[k];
      k--;
    }
    items[k + 1] = key;
  }

  typedef struct {
    int x, y, w, h;
    int cursor;
    bool known;
  } MonSlot;

  MonSlot ms[WIDGET_SLOT_COUNT][WIDGET_MAX_MONITORS] = {{{0}}};

  for (int i = 0; i < n; i++) {
    LayoutItem *it = &items[i];
    if (it->slot < 0 || it->slot >= WIDGET_SLOT_COUNT)
      continue;
    bool from_right = (it->slot == WIDGET_SLOT_TOP_RIGHT ||
                       it->slot == WIDGET_SLOT_BOTTOM_RIGHT);
    bool from_top =
        (it->slot == WIDGET_SLOT_TOP_LEFT || it->slot == WIDGET_SLOT_TOP_RIGHT);
    int m = (it->monitor > 0 && it->monitor < WIDGET_MAX_MONITORS) ? it->monitor
                                                                   : 0;
    MonSlot *st = &ms[it->slot][m];
    if (!st->known) {
      if (!monitor_geometry_at(&(MonitorGeometryAt){
              .index = m, .x = &st->x, .y = &st->y, .w = &st->w, .h = &st->h}))
        Platform_GetMonitorGeometry(&st->x, &st->y, &st->w, &st->h);
      st->cursor = from_right ? st->x + st->w : st->x;
      st->known = true;
    }
    int g = it->gap > 0 ? it->gap : WidgetGap;
    int px = from_right ? st->cursor - it->w : st->cursor;
    int py = from_top ? st->y : st->y + st->h - it->h;
    widget_apply_geometry(it->widget, px, py);
    st->cursor = from_right ? px - g : px + it->w + g;
  }
  arrfree(items);
}

Widget *widget_create(const WidgetSpec *spec, void *owner_fn) {
  if (!spec || !spec->name || !spec->name[0]) {
    log_warn("widget_create: name is required");
    return NULL;
  }
  W_LOCK();
  Widget *widget = widget_find_by_name_locked(spec->name);
  bool fresh = (widget == NULL);
  if (fresh) {
    widget = (Widget *)calloc(1, sizeof(*widget));
    if (widget) {
      snprintf(widget->name, WIDGET_NAME_MAX, "%s", spec->name);
      widget->seq = widget_seq++;
      arrput(widgets, widget);
    }
  }
  if (!widget) {
    W_UNLOCK();
    return NULL;
  }

  owner_tag_set_for_func(&widget->tag, owner_fn, widget_gen);

  widget->has_bg = spec->color != 0;
  widget->bg_color = widget->has_bg ? spec->color : 0;
  widget->no_bg = spec->no_bg;
  widget->auto_w = spec->w <= 0;
  widget->auto_h = spec->h <= 0;
  widget->pad = spec->pad > 0 ? spec->pad : WIDGET_DEFAULT_PAD;
  if (fresh || !widget->auto_w)
    widget->w = widget->auto_w ? WIDGET_PROVISIONAL_W : spec->w;
  if (fresh || !widget->auto_h)
    widget->h = widget->auto_h ? WIDGET_PROVISIONAL_H : spec->h;
  widget->gap_override = spec->gap > 0 ? spec->gap : 0;
  widget->fps = spec->fps ? spec->fps : 1;
  widget->slot = (spec->slot >= WIDGET_SLOT_TOP_LEFT &&
                  spec->slot <= WIDGET_SLOT_BOTTOM_RIGHT)
                     ? spec->slot
                     : WIDGET_SLOT_BOTTOM_LEFT;
  widget->monitor = spec->monitor > 0 ? spec->monitor : 0;
  widget->order = spec->order;
  widget->order_set = spec->order > 0;
  widget->render = spec->render;
  widget->on_click = spec->on_click;
  widget->on_hover = spec->on_hover;
  widget->capture_keys = spec->capture_keys;
  widget->free_pos = (spec->slot == WIDGET_FREE);
  widget->frame = 0;
  widget->created_at = Platform_StartTimer();
  W_UNLOCK();
  if (!widget->capture_keys)
    widget_key_capture_clear(widget);

  if (widget->free_pos) {
    int x = spec->x;
    int y = spec->y;
    if (x < 0 && y < 0) {
      int mx = 0, my = 0, mw = 1920, mh = 1080;
      widget_monitor_geometry(widget->monitor, &mx, &my, &mw, &mh);
      x = mx + (mw - widget->w) / 2;
      y = my + (mh - widget->h) / 2;
    }
    widget_apply_geometry(widget, x, y);
  } else {
    widget_relayout();
  }
  PlatformWidget *win = NULL;
  W_LOCK();
  win = widget->win;
  W_UNLOCK();
  widget_set_frame_callback(win, widget_render_frame, widget);
  return widget;
}

bool widget_valid(const Widget *widget) { return widget != NULL; }

Pos widget_get_pos(const char *name) {
  Pos r = {0, 0};
  W_LOCK();
  const Widget *w = widget_find_by_name_locked(name);
  if (w && w->x < 0x7fffffff) {
    r.x = w->x + w->w / 2;
    r.y = w->y + w->h / 2;
  }
  W_UNLOCK();
  return r;
}

static void widget_apply_show(void *ud) {
  Widget *widget = (Widget *)ud;
  if (widget) {
    Platform_Widget_Show(widget->win);
    widget_invalidate(widget->win);
  }
}

static void widget_apply_hide(void *ud) {
  Widget *widget = (Widget *)ud;
  if (widget)
    Platform_Widget_Hide(widget->win);
}

void widget_show(Widget *widget) {
  if (!widget_valid(widget))
    return;
  W_LOCK();
  if (widget->mapped) {
    W_UNLOCK();
    return;
  }
  widget->mapped = true;
  W_UNLOCK();
  render_thread_post(widget_apply_show, widget);
}

void widget_hide(Widget *widget) {
  if (!widget_valid(widget))
    return;
  W_LOCK();
  if (!widget->mapped) {
    W_UNLOCK();
    return;
  }
  widget->mapped = false;
  W_UNLOCK();
  render_thread_post(widget_apply_hide, widget);
}

static bool widget_apply_fps(PlatformWidget *widget, int fps) {
  PlatformWidgetBase *base = (PlatformWidgetBase *)widget;
  if (!widget || base->dead)
    return false;
  if (base->fps == fps)
    return false;
  base->fps = fps;
  base->last_draw_ms = 0;
  base->dirty = true;
  return true;
}

void widget_set_fps(PlatformWidget *window, int fps) {
  if (fps <= 0)
    fps = 1;
  if (!widget_apply_fps(window, fps))
    return;
  render_thread_ensure_started(fps);
  render_thread_wake();
}

bool widget_is_valid(const PlatformWidget *widget) {
  const PlatformWidgetBase *base = (const PlatformWidgetBase *)widget;
  return widget && !base->dead;
}

void widget_set_frame_callback(PlatformWidget *widget, RenderFrameFn fn,
                               void *ud) {
  PlatformWidgetBase *base = (PlatformWidgetBase *)widget;
  if (!widget || base->dead) {
    return;
  }
  Platform_RenderThreadLock();
  base->fn = fn;
  base->ud = ud;
  Platform_RenderThreadUnlock();
}

void widget_invalidate(PlatformWidget *widget) {
  PlatformWidgetBase *base = (PlatformWidgetBase *)widget;
  if (!widget || base->dead) {
    return;
  }
  base->dirty = true;
  render_thread_wake();
}

void widget_init_base(WidgetInitBase *argspec) {
  if (!argspec->base)
    return;
  argspec->base->x = argspec->x;
  argspec->base->y = argspec->y;
  argspec->base->w = argspec->w;
  argspec->base->h = argspec->h;
  argspec->base->fps = argspec->fps;
  argspec->base->no_bg = argspec->no_bg;
  argspec->base->on_click = argspec->on_click;
  snprintf(argspec->base->name, sizeof(argspec->base->name), "%s",
           argspec->name ? argspec->name : "?");
  argspec->base->dirty = true;
  argspec->base->last_draw_ms = 0;
}

bool widget_base_ready(const PlatformWidgetBase *base, bool mapped) {
  return base && !base->dead && base->mapped == mapped;
}

bool widget_base_move(PlatformWidgetBase *base, int x, int y) {
  if (!base || base->dead)
    return false;
  if (base->x == x && base->y == y)
    return false;
  base->x = x;
  base->y = y;
  return true;
}

bool widget_base_resize(PlatformWidgetBase *base, int w, int h) {
  if (!base || base->dead)
    return false;
  if (w <= 0 || h <= 0)
    return false;
  if (base->w == w && base->h == h)
    return false;
  base->w = w;
  base->h = h;
  return true;
}

bool widget_base_set_no_bg(PlatformWidgetBase *base, bool no_bg) {
  if (!base || base->dead)
    return false;
  base->no_bg = no_bg;
  return true;
}

bool widget_base_set_bg_color(PlatformWidgetBase *base, ColorRef bg_color) {
  if (!base || base->dead)
    return false;
  base->has_bg = bg_color != 0;
  base->bg_color = bg_color;
  return true;
}
