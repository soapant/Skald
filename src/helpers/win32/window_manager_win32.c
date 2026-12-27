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
#include "ipc/ipc_server.h"

int window_manager_run(WindowManager *wm) {
  if (!wm)
    return -1;
  window_manager_set_running(wm, true);

  MSG msg;
  while (window_manager_is_running(wm)) {
    feature_loader_service_builds();
    feature_loader_drain_retired_unloads();
    bool got = false;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
      got = true;
      if (msg.message == WM_QUIT) {
        window_manager_set_running(wm, false);
        break;
      }
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
    Platform_Widget_DrainClicks();
    ipc_server_drain();
    widget_hover_service();
    win32_poll_global_keys();
    hotkey_drain_pending();
    if (!got)
      MsgWaitForMultipleObjectsEx(0, NULL, 10, QS_ALLINPUT, 0);
  }
  render_thread_stop();
  return 0;
}

void window_manager_process_events(WindowManager *wm) {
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
  ipc_server_drain();
  {
    int mx = 0, my = 0;
    if (Platform_GetMousePos(&mx, &my))
      listbox_publish_mouse_pos(mx, my);
  }
  window_manager_drain_selection_complete(wm);
}

void window_manager_quit(WindowManager *wm) {
  if (wm)
    window_manager_set_running(wm, false);
  PostQuitMessage(0);
}
