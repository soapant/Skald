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

WindowManager *WindowManager_Create(void);
void WindowManager_Destroy(WindowManager *wm);
int WindowManager_Run(WindowManager *wm);
WindowManager *WindowManager_Get(void);
bool WindowManager_IsRunning(const WindowManager *wm);
void WindowManager_SetRunning(WindowManager *wm, bool running);
Popup *WindowManager_PushPopup(WindowManager *wm, Popup *popup);
void WindowManager_PopPopup(WindowManager *wm);
void WindowManager_DrainSelectionComplete(WindowManager *wm);
Popup *WindowManager_GetTopPopup(const WindowManager *wm);
bool WindowManager_IsFeatureWindowOpen(const WindowManager *wm,
                                       const char *title);
int WindowManager_TopPopupFps(WindowManager *wm);
void WindowManager_RenderTick(WindowManager *wm);
void WindowManager_GetMainMonitorGeometry(int *x, int *y, int *w, int *h);
void WindowManager_GetCenteredPos(int win_w, int win_h, int *out_x, int *out_y);
void WindowManager_GetDefaultPromptPosition(int win_w, int win_h, int *out_x,
                                            int *out_y);
void WindowManager_GetPromptBounds(int *out_x, int *out_y, int *out_w,
                                   int *out_h);
void WindowManager_Quit(WindowManager *wm);
void WindowManager_ProcessEvents(WindowManager *wm);
bool WindowManager_IsPointInTopPopup(WindowManager *wm, int root_x, int root_y);

char *WindowManager_ShowPrompt(WindowManager *wm, const PromptSpec *spec);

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
PromptState *prompt_popup_get_top_prompt_state(void);

void event_bus_register(Event event, void (*cb)(void));
void event_bus_unregister(Event event, void (*cb)(void));
void event_bus_purge_owner(const char *path_a, const char *path_b);
void event_bus_trigger(Event event);
void event_bus_trigger_async(Event event);

#endif
