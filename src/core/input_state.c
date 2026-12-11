#include "helpers/helpers_input_state.h"
#include <stdint.h>
#include <limits.h>
#include <string.h>

#include "platform/platform.h"
#include "core/types/keys.h"
#include "core/timer.h"
#include "core/owner_registry.h"
#include "core/widget_registry.h"
#include "helpers/helpers_misc.h"
#include "helpers/helpers_ui.h"
#include "helpers/helpers_hotkey.h"
#include "core/owner_purge.h"

static bool down_map[256] = {0};
static bool pressed[256] = {0};
static bool released[256] = {0};
static bool suppressed[256] = {0};
static void (*key_cb)(KeyEvent ev) = NULL;
static OwnerTag cb_tag = {0};
static char char_queue[32] = {0};
static int char_head = 0, char_tail = 0;
static int last_mods = 0;
static long long escape_swallow_until = 0;

static unsigned long long input_now_us(void);

bool input_key_is_window_escape(int vk) {
  if (vk != VK_ESCAPE)
    return false;
  return is_popup_active(WH_NULL) ||
         Platform_GetWallClockMs() < escape_swallow_until;
}

bool input_escape_was_swallowed(void) {
  return Platform_GetWallClockMs() < escape_swallow_until;
}

void input_state_swallow_escape(void) {
  escape_swallow_until = Platform_GetWallClockMs() + 150;
}

#define INHIBIT_MOD_COUNT 11
static const int kInhibitMods[INHIBIT_MOD_COUNT] = {
    VK_SHIFT,  VK_CONTROL,  VK_MENU,     VK_LWIN,  VK_RWIN, VK_LSHIFT,
    VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU};

void input_state_inhibit_mods(void) {
  for (int i = 0; i < INHIBIT_MOD_COUNT; i++) {
    int nv = kInhibitMods[i];
    if (nv >= 0 && nv < 256)
      down_map[nv] = false;
  }
  memset(pressed, 0, sizeof(pressed));
  memset(released, 0, sizeof(released));
  input_state_clear_queue();
  last_mods = 0;
}

static int norm_vk(int vk) {
  if (vk >= 'a' && vk <= 'z')
    return vk - 'a' + 'A';
  return vk;
}

void input_state_release_key(int vk) {
  int nv = norm_vk(vk);
  if (nv < 0 || nv >= 256)
    return;
  bool was = down_map[nv];
  down_map[nv] = false;
  released[nv] = was;
}

void input_state_update(int vk, bool down, int mods, int char_hint) {
  int nv = norm_vk(vk);
  if (nv < 0 || nv >= 256)
    return;
  if (widget_key_capture_push(vk, mods, down, false)) {
    if (!down)
      input_state_release_key(vk);
    return;
  }
  if (suppressed[nv]) {
    down_map[nv] = down;
    pressed[nv] = false;
    released[nv] = false;
    if (!down)
      suppressed[nv] = false;
    return;
  }
  if (input_key_is_window_escape(vk))
    return;
  last_mods = mods;
  bool was = down_map[nv];
  if (down) {
    down_map[nv] = true;
    pressed[nv] = true;
    released[nv] = false;
    char ch = (char)char_hint;
    if (ch) {
      int nxt = (char_tail + 1) % 32;
      if (nxt != char_head) {
        char_queue[char_tail] = ch;
        char_tail = nxt;
      }
    }
  } else {
    if (was) {
      down_map[nv] = false;
      released[nv] = true;
    }
    if (!was)
      released[nv] = false;
  }
  if (key_cb) {
    KeyEvent ev = {.vk = nv,
                   .scancode = 0,
                   .mods = mods,
                   .down = down,
                   .repeat = false,
                   .t_us = input_now_us()};
    key_cb(ev);
  }
}

int input_last_mods(void) { return last_mods; }

bool input_is_key_down(int vk) {
  vk = norm_vk(vk);
  if (vk < 0 || vk >= 256)
    return false;
  return down_map[vk];
}

bool input_was_key_pressed(int vk) {
  vk = norm_vk(vk);
  if (vk < 0 || vk >= 256)
    return false;
  bool v = pressed[vk];
  pressed[vk] = false;
  return v;
}

bool input_was_key_released(int vk) {
  vk = norm_vk(vk);
  if (vk < 0 || vk >= 256)
    return false;
  bool v = released[vk];
  released[vk] = false;
  return v;
}

void input_set_key_callback(void (*cb)(KeyEvent ev), void *owner_fn) {
  key_cb = cb;
  owner_tag_clear(&cb_tag);
  if (key_cb)
    owner_tag_set_for_func(&cb_tag,
                           owner_fn ? owner_fn : (void *)(uintptr_t)key_cb, 0);
}

OWNER_PURGE_REGISTER2(key_callback_purge_owner)

void key_callback_purge_owner(const char *path_a, const char *path_b) {
  if (key_cb && owner_tag_matches(&cb_tag, path_a, path_b)) {
    key_cb = NULL;
    owner_tag_clear(&cb_tag);
  }
}

void input_state_clear(void) {
  for (int i = 0; i < 256; i++) {
    down_map[i] = false;
    pressed[i] = false;
    released[i] = false;
  }
  char_head = char_tail = 0;
  last_mods = 0;
}

void input_state_clear_queue(void) { char_head = char_tail = 0; }

int input_get_pressed_key(void) {
  for (int i = 0; i < 256; i++) {
    if (pressed[i]) {
      if (i >= 32 && i <= 126) {
        pressed[i] = false;
        continue;
      }
      pressed[i] = false;
      return i;
    }
  }
  return 0;
}

char input_get_pressed_char(void) {
  if (char_head != char_tail) {
    char c = char_queue[char_head];
    char_head = (char_head + 1) % 32;
    return c;
  }
  return 0;
}

bool input_vk_to_name(int vk, char *out, size_t cap) {
  if (!out || cap < 2)
    return false;
  if (cap > (size_t)INT_MAX)
    cap = (size_t)INT_MAX;
  return hotkey_vk_to_name(vk, out, (int)cap) > 0;
}

#define GLOBAL_KEY_RING 512

static KeyEvent gkeys[GLOBAL_KEY_RING];
static int gkey_head = 0, gkey_tail = 0;
static unsigned long gkey_dropped = 0;
static void *gkey_mutex = NULL;

static void gkey_lock_init(void) { lazy_mutex_get(&gkey_mutex); }

#define GKEY_LOCK()                                                            \
  do {                                                                         \
    gkey_lock_init();                                                          \
    Platform_MutexLock(gkey_mutex);                                            \
  } while (0)
#define GKEY_UNLOCK() Platform_MutexUnlock(gkey_mutex)

void global_key_clear(void) {
  GKEY_LOCK();
  gkey_head = gkey_tail = 0;
  gkey_dropped = 0;
  GKEY_UNLOCK();
}

void input_state_suppress_key(int vk) {
  int nv = norm_vk(vk);
  if (nv < 0 || nv >= 256)
    return;
  suppressed[nv] = true;
  pressed[nv] = false;
  released[nv] = false;
}

void input_state_clear_transient(void) {
  memset(pressed, 0, sizeof(pressed));
  memset(released, 0, sizeof(released));
  char_head = char_tail = 0;
  GKEY_LOCK();
  gkey_head = gkey_tail = 0;
  GKEY_UNLOCK();
}

static unsigned long long input_now_us(void) {
  int64_t ticks = timer_now_ticks();
  int64_t freq = timer_tick_frequency();
  if (freq <= 0)
    freq = 1;
  unsigned long long whole =
      (unsigned long long)ticks / (unsigned long long)freq;
  unsigned long long rem = (unsigned long long)ticks % (unsigned long long)freq;
  return whole * 1000000ULL + rem * 1000000ULL / (unsigned long long)freq;
}

void global_key_push(const KeyEvent *ev) {
  if (!ev)
    return;
  if (input_key_is_window_escape(ev->vk))
    return;
  KeyEvent stamped = *ev;
  stamped.t_us = input_now_us();
  GKEY_LOCK();
  int nxt = (gkey_tail + 1) % GLOBAL_KEY_RING;
  if (nxt == gkey_head) {
    gkey_dropped++;
    GKEY_UNLOCK();
    return;
  }
  gkeys[gkey_tail] = stamped;
  gkey_tail = nxt;
  GKEY_UNLOCK();
}

bool global_key_pop(KeyEvent *out) {
  if (!out)
    return false;
  bool got = false;
  GKEY_LOCK();
  if (gkey_head != gkey_tail) {
    *out = gkeys[gkey_head];
    gkey_head = (gkey_head + 1) % GLOBAL_KEY_RING;
    got = true;
  }
  GKEY_UNLOCK();
  return got;
}

int global_key_pending(void) {
  GKEY_LOCK();
  int n = gkey_tail - gkey_head;
  if (n < 0)
    n += GLOBAL_KEY_RING;
  GKEY_UNLOCK();
  return n;
}

unsigned long global_key_dropped(void) {
  GKEY_LOCK();
  unsigned long d = gkey_dropped;
  GKEY_UNLOCK();
  return d;
}

#define GLOBAL_MOUSE_RING 256

static MouseEvent gmice[GLOBAL_MOUSE_RING];
static int gmouse_head = 0, gmouse_tail = 0;
static unsigned long gmouse_dropped = 0;
static bool mbtn_down[MOUSE_BTN_MAX] = {0};
static bool mbtn_pressed[MOUSE_BTN_MAX] = {0};
static bool mbtn_released[MOUSE_BTN_MAX] = {0};
static void *gmouse_mutex = NULL;

static void gmouse_lock_init(void) { lazy_mutex_get(&gmouse_mutex); }

#define GMOUSE_LOCK()                                                          \
  do {                                                                         \
    gmouse_lock_init();                                                        \
    Platform_MutexLock(gmouse_mutex);                                          \
  } while (0)
#define GMOUSE_UNLOCK() Platform_MutexUnlock(gmouse_mutex)

int global_mouse_full(void) {
  int next = (gmouse_tail + 1) % GLOBAL_MOUSE_RING;
  return next == gmouse_head;
}

void global_mouse_push(const MouseEvent *ev) {
  if (!ev)
    return;
  if (global_mouse_full())
    return;
  MouseEvent stamped = *ev;
  stamped.t_us = input_now_us();
  GMOUSE_LOCK();
  int nxt = (gmouse_tail + 1) % GLOBAL_MOUSE_RING;
  if (nxt == gmouse_head) {
    gmouse_dropped++;
    GMOUSE_UNLOCK();
    return;
  }
  gmice[gmouse_tail] = stamped;
  gmouse_tail = nxt;
  GMOUSE_UNLOCK();
}

bool global_mouse_pop(MouseEvent *out) {
  if (!out)
    return false;
  bool got = false;
  GMOUSE_LOCK();
  if (gmouse_head != gmouse_tail) {
    *out = gmice[gmouse_head];
    gmouse_head = (gmouse_head + 1) % GLOBAL_MOUSE_RING;
    got = true;
  }
  GMOUSE_UNLOCK();
  return got;
}

void global_mouse_clear(void) {
  GMOUSE_LOCK();
  gmouse_head = gmouse_tail = 0;
  gmouse_dropped = 0;
  GMOUSE_UNLOCK();
}

int global_mouse_pending(void) {
  GMOUSE_LOCK();
  int n = gmouse_tail - gmouse_head;
  if (n < 0)
    n += GLOBAL_MOUSE_RING;
  GMOUSE_UNLOCK();
  return n;
}

unsigned long global_mouse_dropped(void) {
  GMOUSE_LOCK();
  unsigned long d = gmouse_dropped;
  GMOUSE_UNLOCK();
  return d;
}

void input_update_mouse_button(int button, bool down) {
  if (button < 0 || button >= (int)(sizeof(mbtn_down) / sizeof(mbtn_down[0])))
    return;
  GMOUSE_LOCK();
  bool was = mbtn_down[button];
  mbtn_down[button] = down;
  if (down && !was)
    mbtn_pressed[button] = true;
  if (!down && was)
    mbtn_released[button] = true;
  GMOUSE_UNLOCK();
}

bool input_mouse_state_down(int button) {
  if (button < 0 || button >= (int)(sizeof(mbtn_down) / sizeof(mbtn_down[0])))
    return false;
  GMOUSE_LOCK();
  bool d = mbtn_down[button];
  GMOUSE_UNLOCK();
  return d;
}

bool input_mouse_state_pressed(int button) {
  if (button < 0 ||
      button >= (int)(sizeof(mbtn_pressed) / sizeof(mbtn_pressed[0])))
    return false;
  GMOUSE_LOCK();
  bool v = mbtn_pressed[button];
  mbtn_pressed[button] = false;
  GMOUSE_UNLOCK();
  return v;
}

bool input_mouse_state_released(int button) {
  if (button < 0 ||
      button >= (int)(sizeof(mbtn_released) / sizeof(mbtn_released[0])))
    return false;
  GMOUSE_LOCK();
  bool v = mbtn_released[button];
  mbtn_released[button] = false;
  GMOUSE_UNLOCK();
  return v;
}

#define GLOBAL_SCROLL_RING 128

static ScrollEvent gscrolls[GLOBAL_SCROLL_RING];
static int gscroll_head = 0, gscroll_tail = 0;
static unsigned long gscroll_dropped = 0;
static void *gscroll_mutex = NULL;

static void gscroll_lock_init(void) { lazy_mutex_get(&gscroll_mutex); }

#define GSCROLL_LOCK()                                                         \
  do {                                                                         \
    gscroll_lock_init();                                                       \
    Platform_MutexLock(gscroll_mutex);                                         \
  } while (0)
#define GSCROLL_UNLOCK() Platform_MutexUnlock(gscroll_mutex)

void global_scroll_push(const ScrollEvent *ev) {
  if (!ev)
    return;
  ScrollEvent stamped = *ev;
  stamped.t_us = input_now_us();
  GSCROLL_LOCK();
  int nxt = (gscroll_tail + 1) % GLOBAL_SCROLL_RING;
  if (nxt == gscroll_head) {
    gscroll_dropped++;
    GSCROLL_UNLOCK();
    return;
  }
  gscrolls[gscroll_tail] = stamped;
  gscroll_tail = nxt;
  GSCROLL_UNLOCK();
}

bool global_scroll_pop(ScrollEvent *out) {
  if (!out)
    return false;
  bool got = false;
  GSCROLL_LOCK();
  if (gscroll_head != gscroll_tail) {
    *out = gscrolls[gscroll_head];
    gscroll_head = (gscroll_head + 1) % GLOBAL_SCROLL_RING;
    got = true;
  }
  GSCROLL_UNLOCK();
  return got;
}

void global_scroll_clear(void) {
  GSCROLL_LOCK();
  gscroll_head = gscroll_tail = 0;
  gscroll_dropped = 0;
  GSCROLL_UNLOCK();
}

int global_scroll_pending(void) {
  GSCROLL_LOCK();
  int n = gscroll_tail - gscroll_head;
  if (n < 0)
    n += GLOBAL_SCROLL_RING;
  GSCROLL_UNLOCK();
  return n;
}
