#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "core/context.h"
#include "core/types/prompt.h"
#include "deps/log.h"
#include "core/window_manager.h"
#include "core/owner_registry.h"
#include "config_values.h"

#include "platform/platform.h"
#include "platform/wm_platform.h"
#include "helpers/helpers_input_state.h"
#include "helpers/helpers_text.h"
#include "helpers/helpers_misc.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wundef"
#include "deps/stb_ds.h"
#pragma GCC diagnostic pop
#include "helpers/helpers_owner.h"
#include "helpers/helpers_ui.h"
#include "core/feature_loader.h"
#include "core/widget_registry.h"
#include "core/owner_purge.h"

static WindowManager *window_manager = NULL;

WindowManager *window_manager_create(void) {
  WindowManager *wm = calloc(1, sizeof(WindowManager));
  if (!wm)
    return NULL;
  wm->popup_capacity = 8;
  wm->popups = calloc(wm->popup_capacity, sizeof(Popup *));
  if (!wm->popups) {
    free(wm);
    return NULL;
  }
  if (!Platform_InitDisplay(wm)) {
    free(wm->popups);
    free(wm);
    return NULL;
  }
  Platform_ApplyUIScale();
  wm->ctx = SkaldContext_Get();
  window_manager = wm;
  return wm;
}

void window_manager_destroy(WindowManager *wm) {
  if (!wm) {
    return;
  }
  for (int i = 0; i < wm->popup_count; i++) {
    if (wm->popups[i] && wm->popups[i]->vtable &&
        wm->popups[i]->vtable->destroy) {
      wm->popups[i]->vtable->destroy(wm->popups[i]);
    }
  }
  free(wm->popups);
  widget_hover_clear();
  window_set_current_feature(NULL);
  if (window_manager == wm)
    window_manager = NULL;
  free(wm);
  log_info("window_manager_destroy completed");
}

WindowManager *window_manager_get(void) { return window_manager; }

bool window_manager_is_running(const WindowManager *wm) {
  return wm && atomic_load_explicit(&wm->running, memory_order_relaxed);
}

void window_manager_set_running(WindowManager *wm, bool running) {
  if (wm)
    atomic_store_explicit(&wm->running, running, memory_order_relaxed);
}

static void *popup_mutex = NULL;

static void *popup_lock(void) {
  void *mutex = lazy_mutex_get(&popup_mutex);
  if (mutex)
    Platform_MutexLock(mutex);
  return mutex;
}

static void popup_unlock(void *mutex) {
  if (mutex)
    Platform_MutexUnlock(mutex);
}

static bool popup_push_in_progress = false;

Popup *window_manager_push_popup(WindowManager *wm, Popup *popup) {
  if (popup_push_in_progress) {
    log_info("PushPopup REENTRANT blocked");
    return NULL;
  }
  if (!wm || !popup)
    return NULL;
  input_state_inhibit_mods();
  void *lock = popup_lock();
  log_info("PushPopup wm=%p popup=%p count_before=%d", (void *)wm,
           (void *)popup, wm->popup_count);
  if (wm->popup_count >= wm->popup_capacity) {
    int new_cap = wm->popup_capacity * 2;
    Popup **new_popups = realloc(wm->popups, new_cap * sizeof(Popup *));
    if (!new_popups) {
      popup_unlock(lock);
      return NULL;
    }
    wm->popups = new_popups;
    wm->popup_capacity = new_cap;
  }
  popup->manager = wm;
  popup->visible = true;
  wm->popups[wm->popup_count++] = popup;
  popup_unlock(lock);
  popup_push_in_progress = true;
  if (popup->vtable && popup->vtable->on_show) {
    popup->vtable->on_show(popup);
  }
  popup_push_in_progress = false;
  Platform_InvalidatePrompt();
  return popup;
}

void window_manager_pop_popup(WindowManager *wm) {
  void *lock = popup_lock();
  if (!wm || wm->popup_count == 0) {
    popup_unlock(lock);
    return;
  }
  Popup *popup = wm->popups[--wm->popup_count];
  popup_unlock(lock);
  input_state_clear_transient();
  SkaldContext *ctx = SkaldContext_Get();
  if (ctx)
    ctx->window.last_popup_pop_ms = Platform_GetWallClockMs();
  log_info("PopPopup wm=%p popup=%p remaining=%d title='%s'", (void *)wm,
           (void *)popup, wm->popup_count,
           ctx && ctx->window.title ? ctx->window.title : "(null)");
  void (*on_close)(void) = prompt_popup_take_on_close(popup);
  if (popup->vtable && popup->vtable->on_hide) {
    popup->vtable->on_hide(popup);
  }
  popup->visible = false;
  popup->manager = NULL;
  if (popup->vtable && popup->vtable->destroy) {
    popup->vtable->destroy(popup);
  }
  if (popup->type == POPUP_PROMPT)
    event_bus_trigger_async(EVENT_PROMPT_CLOSE);
  if (wm->popup_count == 0) {
    Platform_OnPopEmpty();
  }
  if (on_close) {
    on_close();
  }
  feature_loader_sweep_retired();
}

void window_manager_raise_popup(WindowManager *wm, Popup *popup) {
  if (!wm || !popup)
    return;
  void *lock = popup_lock();
  int idx = -1;
  for (int i = 0; i < wm->popup_count; i++) {
    if (wm->popups[i] == popup) {
      idx = i;
      break;
    }
  }
  bool raised = idx >= 0 && idx != wm->popup_count - 1;
  if (raised) {
    for (int i = idx; i < wm->popup_count - 1; i++)
      wm->popups[i] = wm->popups[i + 1];
    wm->popups[wm->popup_count - 1] = popup;
  }
  popup_unlock(lock);
  if (raised)
    input_state_clear_transient();
}

Popup *window_manager_get_top_popup(const WindowManager *wm) {
  if (!wm)
    return NULL;
  void *lock = popup_lock();
  Popup *top = wm->popup_count > 0 ? wm->popups[wm->popup_count - 1] : NULL;
  popup_unlock(lock);
  return top;
}

bool window_manager_is_feature_window_open(const WindowManager *wm,
                                           const char *title) {
  if (!wm || !title || !title[0])
    return false;
  for (int i = 0; i < wm->popup_count; i++) {
    const Popup *p = wm->popups[i];
    if (!p || p->type != POPUP_PROMPT || !p->user_data)
      continue;
    const PromptState *state = (const PromptState *)p->user_data;
    if (state->window_title && string_equals_ci(state->window_title, title))
      return true;
  }
  return false;
}

void window_manager_drain_selection_complete(WindowManager *wm) {
  if (!wm || wm->popup_count == 0)
    return;
  SkaldContext *ctx = SkaldContext_Get();
  if (!ctx || !ctx->window.selection_complete)
    return;
  ctx->window.selection_complete = false;
  window_manager_pop_popup(wm);
  Popup *top_after = window_manager_get_top_popup(wm);
  if (top_after && top_after->vtable && top_after->vtable->on_render)
    top_after->vtable->on_render(top_after);
}

void window_manager_get_default_prompt_position(int win_w, int win_h,
                                                int *out_x, int *out_y) {
  int cx = 0, cy = 0;
  if (PromptX >= 0 && PromptY >= 0) {
    if (out_x)
      *out_x = PromptX;
    if (out_y)
      *out_y = PromptY;
    return;
  }
  window_manager_get_centered_pos(win_w, win_h, &cx, &cy);
  if (out_x)
    *out_x = PromptX >= 0 ? PromptX : cx;
  if (out_y)
    *out_y = PromptY >= 0 ? PromptY : cy;
}

void window_manager_get_main_monitor_geometry(int *ox, int *oy, int *ow,
                                              int *oh) {
  Platform_GetMonitorGeometry(ox, oy, ow, oh);
}

void window_manager_get_centered_pos(int win_w, int win_h, int *out_x,
                                     int *out_y) {
  int mox, moy, mow, moh;
  window_manager_get_main_monitor_geometry(&mox, &moy, &mow, &moh);
  if (out_x)
    *out_x = mox + (mow - win_w) / 2;
  if (out_y)
    *out_y = moy + (moh - win_h) / 2;
}

void window_manager_get_prompt_bounds(int *out_x, int *out_y, int *out_w,
                                      int *out_h) {
  int mox = 0, moy = 0, mow = 0, moh = 0;
  window_manager_get_main_monitor_geometry(&mox, &moy, &mow, &moh);
  Popup *top = window_manager_get_top_popup(window_manager_get());
  int pw = 0, ph = 0, px = -1, py = -1;
  if (top && top->type == POPUP_PROMPT)
    prompt_popup_get_bounds(&(PromptPopupGetBounds){
        .p = top, .x = &px, .y = &py, .w = &pw, .h = &ph});
  if (pw <= 0 || ph <= 0) {
    pw = (int)(PromptW * Platform_GetUIScale());
    ph = (int)(PromptH * Platform_GetUIScale());
    px = -1;
  }
  if (px < 0 || py < 0)
    window_manager_get_default_prompt_position(pw, ph, &px, &py);
  if (out_x)
    *out_x = px;
  if (out_y)
    *out_y = py;
  if (out_w)
    *out_w = pw;
  if (out_h)
    *out_h = ph;
}

char *window_manager_show_prompt(WindowManager *wm, const PromptSpec *spec) {
  if (!wm || !spec)
    return NULL;
  if (!spec->subwindow && wm->popup_count > 0 && !AllowMultiplePromptWindows)
    return NULL;
  SkaldContext *ctx = SkaldContext_Get();
  if (ctx) {
    ctx->window.editbox_placed = false;
    ctx->window.listbox_placed = false;
    ctx->window.band_active = false;
  }
  return prompt_user_run(wm, spec);
}

struct EventSlot {
  void (*cb)(void);
  OwnerTag tag;
};
static struct EventSlot *event_registry[EVENT_COUNT];
static void *event_mutex;
static void *event_async_mutex;

static bool event_bus_lock(void) {
  if (!lazy_mutex_get(&event_mutex)) {
    log_error("event bus: mutex unavailable, refusing operation");
    return false;
  }
  Platform_MutexLock(event_mutex);
  return true;
}

static void event_bus_unlock(void) {
  if (event_mutex)
    Platform_MutexUnlock(event_mutex);
}

void event_bus_register(Event event, void (*cb)(void)) {
  if (event < 0 || event >= EVENT_COUNT || !cb)
    return;
  if (!event_bus_lock())
    return;
  struct EventSlot *slot = NULL;
  for (size_t i = 0; i < arrlenu(event_registry[event]); ++i) {
    if (event_registry[event][i].cb == NULL) {
      slot = &event_registry[event][i];
      break;
    }
  }
  if (!slot) {
    slot = arraddnptr(event_registry[event], 1);
    if (!slot) {
      log_error("event_bus_register: out of memory");
      event_bus_unlock();
      return;
    }
    memset(slot, 0, sizeof(*slot));
  } else {
    owner_tag_clear(&slot->tag);
  }
  slot->cb = NULL;
  owner_tag_set_for_func(&slot->tag, cb, 0);
  if (!slot->tag.owner) {
    log_warn("event_bus_register: cannot resolve owner, dropping callback");
    event_bus_unlock();
    return;
  }
  slot->cb = cb;
  event_bus_unlock();
}

void event_bus_unregister(Event event, void (*cb)(void)) {
  if (event < 0 || event >= EVENT_COUNT)
    return;
  if (!event_bus_lock())
    return;
  for (size_t i = 0; i < arrlenu(event_registry[event]); ++i) {
    if (event_registry[event][i].cb == cb) {
      event_registry[event][i].cb = NULL;
      owner_tag_clear(&event_registry[event][i].tag);
      break;
    }
  }
  event_bus_unlock();
}

static void event_slot_destroy(void *element) {
  struct EventSlot *slot = (struct EventSlot *)element;
  slot->cb = NULL;
  owner_tag_clear(&slot->tag);
}

OWNER_PURGE_REGISTER2(event_bus_purge_owner)

void event_bus_purge_owner(const char *path_a, const char *path_b) {
  if (owner_purge_inactive(path_a, path_b))
    return;
  if (!event_bus_lock())
    return;
  for (int e = 0; e < EVENT_COUNT; ++e)
    OWNER_PURGE_STRUCT(event_registry[e], struct EventSlot, path_a, path_b, 0,
                       event_slot_destroy);
  event_bus_unlock();
}

typedef struct {
  Event event;
} AsyncEvent;

static AsyncEvent *event_async_q;
static void *event_async_mutex;
static PlatformCond *event_async_cond;
static void *event_async_worker;
static bool event_async_started;
static _Thread_local bool event_async_in_worker;

static void *event_async_worker_main(void *unused) {
  (void)unused;
  event_async_in_worker = true;
  void *m = lazy_mutex_get(&event_async_mutex);
  PlatformCond *c = event_async_cond;
  for (;;) {
    Event event = EVENT_COUNT;
    bool have = false;
    if (m)
      Platform_MutexLock(m);
    while (!have) {
      if (arrlenu(event_async_q) > 0) {
        event = event_async_q[0].event;
        arrdel(event_async_q, 0);
        have = true;
        break;
      }
      if (m && c) {
        (void)Platform_CondWaitTimed(c, m, 500000);
      } else {
        break;
      }
    }
    if (m)
      Platform_MutexUnlock(m);
    if (have)
      event_bus_trigger(event);
  }
  return NULL;
}

void event_bus_trigger_async(Event event) {
  if (event < 0 || event >= EVENT_COUNT)
    return;
  void *m = lazy_mutex_get(&event_async_mutex);
  bool locked = false;
  if (m) {
    Platform_MutexLock(m);
    locked = true;
  }
  if (!event_async_cond)
    event_async_cond = Platform_CondCreate();
  bool spawned = event_async_started;
  if (!event_async_started) {
    event_async_started = true;
    event_async_worker = Platform_ThreadCreate(event_async_worker_main, NULL);
    spawned = event_async_worker != NULL;
    if (!spawned)
      event_async_started = false;
  }
  AsyncEvent *slot = arraddnptr(event_async_q, 1);
  bool queued = slot != NULL;
  if (slot)
    slot->event = event;
  if (locked)
    Platform_MutexUnlock(m);
  if (event_async_cond)
    Platform_CondSignal(event_async_cond);
  if (!spawned && !event_async_in_worker) {
    if (queued) {
      if (m) {
        Platform_MutexLock(m);
        if (arrlenu(event_async_q) > 0)
          arrdel(event_async_q, arrlenu(event_async_q) - 1);
        Platform_MutexUnlock(m);
      }
    }
    event_bus_trigger(event);
  }
}

void event_bus_trigger(Event event) {
  if (event < 0 || event >= EVENT_COUNT)
    return;
  if (!event_bus_lock())
    return;
  size_t count = 0;
  for (size_t i = 0; i < arrlenu(event_registry[event]); ++i)
    if (event_registry[event][i].cb)
      count++;
  void (**snapshot)(void) = NULL;
  char **owners = NULL;
  if (count) {
    snapshot = malloc(count * sizeof(*snapshot));
    owners = calloc(count, sizeof(*owners));
    if (!snapshot || !owners) {
      log_error("event_bus_trigger: out of memory");
      free(snapshot);
      free(owners);
      event_bus_unlock();
      return;
    }
    size_t n = 0;
    for (size_t i = 0; i < arrlenu(event_registry[event]); ++i) {
      if (!event_registry[event][i].cb)
        continue;
      snapshot[n] = event_registry[event][i].cb;
      owners[n] = event_registry[event][i].tag.owner
                      ? owner_strdup(event_registry[event][i].tag.owner)
                      : NULL;
      n++;
    }
  }
  event_bus_unlock();
  const char *prev_owner = owner_current();
  for (size_t i = 0; i < count; ++i) {
    if (!snapshot[i])
      continue;
    owner_current_set(owners[i]);
    snapshot[i]();
  }
  owner_current_set(prev_owner);
  for (size_t i = 0; i < count; ++i)
    owner_strfree(&owners[i]);
  free(owners);
  free(snapshot);
}
