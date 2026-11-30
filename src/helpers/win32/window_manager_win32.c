#include "core/types/window.h"
#include "core/types/color.h"
#include "core/window_manager.h"
#include "core/hotkey_manager.h"
#include "core/context.h"
#include "core/listbox_hover.h"
#include "platform/widget.h"
#include "helpers/helpers_input_state.h"
#include "helpers/helpers_render_thread.h"
#include "platform/platform.h"
#include <windows.h>
#include "core/feature_loader.h"
#include "core/widget_registry.h"
#include "helpers/win32/raw_input_core_win32.h"

int pending_hotkey_vk = 0;
int pending_hotkey_mod = 0;
long pending_hotkey_timeMs = 0;

int WindowManager_Run(WindowManager *wm) {
  if (!wm)
    return -1;
  WindowManager_SetRunning(wm, true);

  MSG msg;
  while (WindowManager_IsRunning(wm)) {
    feature_loader_service_builds();
    feature_loader_drain_retired_unloads();
    bool got = false;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
      got = true;
      if (msg.message == WM_QUIT) {
        WindowManager_SetRunning(wm, false);
        break;
      }
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
    Platform_Widget_DrainClicks();
    widget_hover_service();
    win32_poll_global_keys();
    hotkey_drain_pending();
    if (!got)
      Sleep(10);
  }
  render_thread_stop();
  return 0;
}

void WindowManager_ProcessEvents(WindowManager *wm) {
  if (!wm) {
    return;
  }

  feature_loader_service_builds();
  feature_loader_drain_retired_unloads();
  MSG msg;
  bool got = false;
  while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
    got = true;
    TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  if (!got)
    MsgWaitForMultipleObjects(0, NULL, FALSE, 16, QS_ALLINPUT);
  win32_poll_global_keys();
  widget_hover_service();
  hotkey_drain_pending();
  {
    int mx = 0, my = 0;
    if (Platform_GetMousePos(&mx, &my))
      listbox_publish_mouse_pos(mx, my);
  }
  WindowManager_DrainSelectionComplete(wm);
}

void WindowManager_Quit(WindowManager *wm) {
  if (wm)
    WindowManager_SetRunning(wm, false);
  PostQuitMessage(0);
}
