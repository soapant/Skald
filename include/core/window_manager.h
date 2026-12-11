#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include <stdatomic.h>

#include "core/types.h"
#include "core/context.h"

typedef struct Popup Popup;
typedef struct WindowManager WindowManager;

typedef enum {
  EVENT_PROMPT_OPEN,
  EVENT_PROMPT_CLOSE,
  EVENT_COUNT,
} Event;

typedef struct {
  void (*on_show)(Popup *self);
  void (*on_hide)(Popup *self);
  void (*on_render)(Popup *self);
  bool (*on_key)(Popup *self, const PopupKeyEvent *key);
  void (*on_focus_lost)(Popup *self);
  void (*destroy)(Popup *self);
} PopupVTable;

typedef enum { POPUP_PROMPT, POPUP_MESSAGE } PopupType;

struct Popup {
  const PopupVTable *vtable;
  WindowHandle handle;
  WindowManager *manager;
  bool visible;
  void *user_data;
  PopupType type;
};

struct WindowManager {
  Popup **popups;
  int popup_count;
  int popup_capacity;
  atomic_bool running;
  SkaldContext *ctx;

#if defined(__linux__)
  Display *display;
#elif defined(_WIN32)
  void *display;
#endif
};

WindowManager *window_manager_create(void);
void window_manager_destroy(WindowManager *wm);
int window_manager_run(WindowManager *wm);
WindowManager *window_manager_get(void);
bool window_manager_is_running(const WindowManager *wm);
void window_manager_set_running(WindowManager *wm, bool running);
Popup *window_manager_push_popup(WindowManager *wm, Popup *popup);
void window_manager_pop_popup(WindowManager *wm);
void window_manager_raise_popup(WindowManager *wm, Popup *popup);
void window_manager_drain_selection_complete(WindowManager *wm);
Popup *window_manager_get_top_popup(const WindowManager *wm);
bool window_manager_is_feature_window_open(const WindowManager *wm,
                                           const char *title);
int window_manager_top_popup_fps(WindowManager *wm);
void window_manager_render_tick(WindowManager *wm);
void window_manager_get_main_monitor_geometry(int *x, int *y, int *w, int *h);
void window_manager_get_centered_pos(int win_w, int win_h, int *out_x,
                                     int *out_y);
void window_manager_get_default_prompt_position(int win_w, int win_h,
                                                int *out_x, int *out_y);
void window_manager_get_prompt_bounds(int *out_x, int *out_y, int *out_w,
                                      int *out_h);
void window_manager_quit(WindowManager *wm);
void window_manager_process_events(WindowManager *wm);
bool window_manager_is_point_in_top_popup(WindowManager *wm, int root_x,
                                          int root_y);

char *window_manager_show_prompt(WindowManager *wm, const PromptSpec *spec);

Popup *prompt_popup_create(WindowManager *wm, const PromptSpec *spec);

typedef struct {
  Popup *p;
  int *x;
  int *y;
  int *w;
  int *h;
} PromptPopupGetBounds;

int prompt_popup_get_bounds(PromptPopupGetBounds *argspec);
bool prompt_popup_resize_current(int x, int y, int w, int h);

typedef struct {
  int x;
  int y;
  int w;
  int h;
  int duration_ms;
} PromptPopupResizeCurrentAnimated;

bool prompt_popup_resize_current_animated(
    PromptPopupResizeCurrentAnimated *argspec);
bool prompt_popup_resize_animating(const Popup *p);
void prompt_popup_tick_resize_animation_popup(Popup *p);
void (*prompt_popup_take_on_close(Popup *p))(void);
PromptState *prompt_popup_find_state(const ListBox *lb);
Popup *prompt_popup_find_popup_by_handle(WindowHandle handle);
Popup *prompt_popup_at(WindowManager *wm, int root_x, int root_y);
PromptState *prompt_popup_get_top_prompt_state(void);
void prompt_popup_set_render_state(PromptState *state);
PromptState *prompt_popup_get_render_state(void);

void event_bus_register(Event event, void (*cb)(void));
void event_bus_unregister(Event event, void (*cb)(void));
void event_bus_purge_owner(const char *path_a, const char *path_b);
void event_bus_trigger(Event event);
void event_bus_trigger_async(Event event);

#endif
