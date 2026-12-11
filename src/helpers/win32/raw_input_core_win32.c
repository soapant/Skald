#include "helpers/win32/raw_input_core_win32.h"
#include "helpers/helpers_input_state.h"
#include "helpers/helpers_ui.h"
#include "core/window_manager.h"
#include "core/prompt_keys.h"
#include "core/widget_registry.h"

static int win32_key_mods(void) {
  int mods = 0;
  if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
    mods |= HOTKEY_MOD_CTRL;
  if (GetAsyncKeyState(VK_MENU) & 0x8000 ||
      GetAsyncKeyState(VK_LMENU) & 0x8000 ||
      GetAsyncKeyState(VK_RMENU) & 0x8000)
    mods |= HOTKEY_MOD_ALT;
  if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
    mods |= HOTKEY_MOD_SHIFT;
  if (GetAsyncKeyState(VK_LWIN) & 0x8000 || GetAsyncKeyState(VK_RWIN) & 0x8000)
    mods |= HOTKEY_MOD_SUPER;
  return mods;
}

static bool win32_skald_foreground(void) {
  HWND fg = GetForegroundWindow();
  if (!fg)
    return false;
  DWORD pid = 0;
  GetWindowThreadProcessId(fg, &pid);
  return pid == GetCurrentProcessId();
}

static int win32_key_hint(int vk, int mods) {
  if (vk == 0x20)
    return ' ';
  if (vk >= '0' && vk <= '9') {
    if (mods & HOTKEY_MOD_SHIFT) {
      static const char sd[] = ")!@#$%^&*(";
      return sd[vk - '0'];
    }
    return vk;
  }
  if (vk >= 'A' && vk <= 'Z')
    return (mods & HOTKEY_MOD_SHIFT) ? vk : vk - 'A' + 'a';
  if (vk >= 0x60 && vk <= 0x69)
    return '0' + (vk - 0x60);
  if (vk == 0x6A)
    return '*';
  if (vk == 0x6B)
    return '+';
  if (vk == 0x6C)
    return ',';
  if (vk == 0x6D)
    return '-';
  if (vk == 0x6E)
    return '.';
  if (vk == 0x6F)
    return '/';
  return 0;
}

void win32_poll_global_keys(void) {
  static bool s_down[256];
  for (int vk = 0; vk < 256; vk++) {
    bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    if (down == s_down[vk])
      continue;
    s_down[vk] = down;
    int mods = win32_key_mods();
    KeyEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.vk = vk;
    ev.mods = mods;
    ev.down = down;
    ev.repeat = false;
    global_key_push(&ev);
    if (down) {
      Platform_DismissIndefiniteMessage();
      hotkey_process(vk, mods);
      WindowManager *wm = window_manager_get();
      if (!wm || !window_manager_get_top_popup(wm))
        snippet_feed_vk(vk, 1, true);
    } else {
      hotkey_key_up(vk);
    }
  }
}

static HANDLE s_input_thread = NULL;
static DWORD s_input_thread_id = 0;

static LRESULT CALLBACK win32_raw_input_proc(HWND hwnd, UINT msg, WPARAM wParam,
                                             LPARAM lParam) {
  if (msg == WM_INPUT) {
    win32_handle_raw_mouse_input(lParam);
    return 0;
  }
  return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static DWORD WINAPI win32_input_thread_main(LPVOID arg) {
  (void)arg;
  WNDCLASSA wc;
  memset(&wc, 0, sizeof(wc));
  wc.lpfnWndProc = win32_raw_input_proc;
  wc.hInstance = GetModuleHandle(NULL);
  wc.lpszClassName = "SkaldRawInput";
  RegisterClassA(&wc);
  HWND hwnd = CreateWindowExA(0, "SkaldRawInput", NULL, 0, 0, 0, 0, 0,
                             HWND_MESSAGE, NULL, wc.hInstance, NULL);
  if (!hwnd)
    return 0;
  RAWINPUTDEVICE rid;
  memset(&rid, 0, sizeof(rid));
  rid.usUsagePage = 0x01;
  rid.usUsage = 0x02;
  rid.dwFlags = RIDEV_INPUTSINK;
  rid.hwndTarget = hwnd;
  if (!RegisterRawInputDevices(&rid, 1, sizeof(rid)))
    log_warn("RegisterRawInputDevices failed err=%lu", GetLastError());
  MSG msg;
  while (GetMessageA(&msg, NULL, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }
  DestroyWindow(hwnd);
  return 0;
}

bool win32_register_raw_mouse(void) {
  if (s_input_thread)
    return true;
  s_input_thread = CreateThread(NULL, 0, win32_input_thread_main, NULL, 0,
                                &s_input_thread_id);
  if (!s_input_thread) {
    log_warn("raw input thread failed to start err=%lu", GetLastError());
    return false;
  }
  return true;
}

void win32_unregister_raw_mouse(void) {
  if (!s_input_thread)
    return;
  PostThreadMessageA(s_input_thread_id, WM_QUIT, 0, 0);
  WaitForSingleObject(s_input_thread, 2000);
  CloseHandle(s_input_thread);
  s_input_thread = NULL;
  s_input_thread_id = 0;
}

void win32_handle_raw_mouse_input(LPARAM lParam) {
  UINT size = 0;
  if (GetRawInputData((HRAWINPUT)lParam, RID_INPUT, NULL, &size,
                      sizeof(RAWINPUTHEADER)) != 0) {
    return;
  }
  if (size == 0 || size > 4096) {
    return;
  }
  BYTE *buf = (BYTE *)malloc(size);
  if (!buf) {
    return;
  }
  BOOL got = GetRawInputData((HRAWINPUT)lParam, RID_INPUT, buf, &size,
                             sizeof(RAWINPUTHEADER));
  RAWINPUT *raw = (RAWINPUT *)buf;
  if (!got || raw->header.dwType != RIM_TYPEMOUSE) {
    free(buf);
    return;
  }
  const RAWMOUSE *rm = &raw->data.mouse;
  POINT pt;
  if (!GetCursorPos(&pt)) {
    free(buf);
    return;
  }
  unsigned short flags = rm->usButtonFlags;
  int btn = 0;
  bool down = false;
  bool is_btn = true;
  if (flags & RI_MOUSE_LEFT_BUTTON_DOWN) {
    btn = MOUSE_BTN_LEFT;
    down = true;
  } else if (flags & RI_MOUSE_LEFT_BUTTON_UP) {
    btn = MOUSE_BTN_LEFT;
    down = false;
  } else if (flags & RI_MOUSE_RIGHT_BUTTON_DOWN) {
    btn = MOUSE_BTN_RIGHT;
    down = true;
  } else if (flags & RI_MOUSE_RIGHT_BUTTON_UP) {
    btn = MOUSE_BTN_RIGHT;
    down = false;
  } else if (flags & RI_MOUSE_MIDDLE_BUTTON_DOWN) {
    btn = MOUSE_BTN_MIDDLE;
    down = true;
  } else if (flags & RI_MOUSE_MIDDLE_BUTTON_UP) {
    btn = MOUSE_BTN_MIDDLE;
    down = false;
  } else
    is_btn = false;

  MouseEvent mev;
  memset(&mev, 0, sizeof(mev));
  mev.x = (int)pt.x;
  mev.y = (int)pt.y;
  mev.repeat = false;

  if (is_btn) {
    (void)btn;
    (void)down;
  } else {
    static int s_last_mx = -1;
    static int s_last_my = -1;
    if (mev.x != s_last_mx || mev.y != s_last_my) {
      s_last_mx = mev.x;
      s_last_my = mev.y;
      if (!global_mouse_full()) {
        mev.button = 0;
        mev.down = false;
        global_mouse_push(&mev);
      }
    }
  }
  free(buf);
}

LRESULT CALLBACK win32_handle_global_mouse(int nCode, WPARAM wParam,
                                          LPARAM lParam) {
  const MSLLHOOKSTRUCT *info = (const MSLLHOOKSTRUCT *)lParam;
  if (nCode != HC_ACTION || !info)
    return CallNextHookEx(NULL, nCode, wParam, lParam);

  bool is_btn_msg = false;
  int btn = 0;
  bool down = false;
  switch (wParam) {
  case WM_LBUTTONDOWN:
    btn = MOUSE_BTN_LEFT;
    down = true;
    is_btn_msg = true;
    break;
  case WM_LBUTTONUP:
    btn = MOUSE_BTN_LEFT;
    is_btn_msg = true;
    break;
  case WM_RBUTTONDOWN:
    btn = MOUSE_BTN_RIGHT;
    down = true;
    is_btn_msg = true;
    break;
  case WM_RBUTTONUP:
    btn = MOUSE_BTN_RIGHT;
    is_btn_msg = true;
    break;
  case WM_MBUTTONDOWN:
    btn = MOUSE_BTN_MIDDLE;
    down = true;
    is_btn_msg = true;
    break;
  case WM_MBUTTONUP:
    btn = MOUSE_BTN_MIDDLE;
    is_btn_msg = true;
    break;
  case WM_XBUTTONDOWN:
  case WM_XBUTTONUP:
    is_btn_msg = true;
    break;
  }

  if (info->flags & LLMHF_INJECTED)
    return CallNextHookEx(NULL, nCode, wParam, lParam);

  if (btn) {
    bool was_down = input_mouse_state_down(btn);
    if (down && was_down) {
      input_update_mouse_button(btn, false);
      MouseEvent rev;
      memset(&rev, 0, sizeof(rev));
      rev.button = btn;
      rev.x = (int)info->pt.x;
      rev.y = (int)info->pt.y;
      global_mouse_push(&rev);
    }
    input_update_mouse_button(btn, down);
    if (!down && btn > 0 && btn <= MOUSE_BTN_MAX)
      hotkey_key_up(MOUSE_VK(btn));
    MouseEvent mev;
    memset(&mev, 0, sizeof(mev));
    mev.x = (int)info->pt.x;
    mev.y = (int)info->pt.y;
    mev.button = btn;
    mev.down = down;
    mev.mods = win32_key_mods();
    global_mouse_push(&mev);
    if (down && btn <= MOUSE_BTN_MAX) {
      static unsigned long long s_last_fire[MOUSE_BTN_MAX + 1] = {0};
      unsigned long long now = GetTickCount64();
      bool rising = !was_down;
      bool stale = (now - s_last_fire[btn]) > 200;
      if (rising || stale) {
        s_last_fire[btn] = now;
        hotkey_process(MOUSE_VK(btn), mev.mods);
      }
    }
  }

  if (is_btn_msg && widget_key_capture_active())
    return 1;
  return CallNextHookEx(NULL, nCode, wParam, lParam);
}

LRESULT CALLBACK win32_handle_global_key(int nCode, WPARAM wParam,
                                         LPARAM lParam) {

  if (nCode < 0) {
    return CallNextHookEx(NULL, nCode, wParam, lParam);
  }

  if (nCode == HC_ACTION) {
    static bool s_key_is_down[256] = {0};
    bool _freshDown = false;
    const KBDLLHOOKSTRUCT *_rk = (KBDLLHOOKSTRUCT *)lParam;
    if (_rk->flags & LLKHF_INJECTED)
      return CallNextHookEx(NULL, nCode, wParam, lParam);
    {
      bool _isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
      bool _isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
      if (_isDown || _isUp) {
        int _vk = (int)_rk->vkCode;
        int _val = _isDown ? 1 : 0;
        KeyEvent _gev;
        _gev.vk = _vk;
        _gev.scancode = (int)_rk->scanCode;
        _gev.mods = win32_key_mods();
        if (_rk->flags & LLKHF_ALTDOWN)
          _gev.mods |= HOTKEY_MOD_ALT;
        if (_vk == VK_MENU || _vk == VK_LMENU || _vk == VK_RMENU) {
          if (_isDown)
            _gev.mods |= HOTKEY_MOD_ALT;
          else if (_isUp)
            _gev.mods &= ~HOTKEY_MOD_ALT;
        }
        _gev.down = _isDown;
        _gev.repeat = (_isDown && s_key_is_down[_vk & 0xFF]);
        if (_isDown)
          _freshDown = !s_key_is_down[_vk & 0xFF];
        static unsigned long long s_last_keydown_ms[256] = {0};
        unsigned long long now_ms = GetTickCount64();
        {
          int _hint = _isDown ? win32_key_hint(_vk, _gev.mods) : 0;
          bool _ui_key =
              widget_key_capture_active() ||
              (is_popup_active(WH_NULL) && win32_skald_foreground());
          if (_isDown) {
            if (widget_key_capture_active() || !s_key_is_down[_vk & 0xFF] ||
                (now_ms - s_last_keydown_ms[_vk & 0xFF]) >=
                    (unsigned long long)HotkeyRepeatDelayMs) {
              s_key_is_down[_vk & 0xFF] = true;
              s_last_keydown_ms[_vk & 0xFF] = now_ms;
              if (_ui_key)
                input_state_update(_vk, true, _gev.mods, _hint);
            }
          } else {
            s_key_is_down[_vk & 0xFF] = false;
            if (_ui_key || input_is_key_down(_vk))
              input_state_update(_vk, false, _gev.mods, 0);
          }
        }
        if (widget_key_capture_active()) {
          remap_update_phys(_vk, _isDown ? 1 : 0);
          if (_isUp) {
            input_state_release_key(_vk);
            global_key_push(&_gev);
            hotkey_key_up(_vk);
            return 0;
          }
          return 1;
        }
        if (_vk == VK_ESCAPE && win32_skald_foreground() &&
            input_key_is_window_escape(_vk)) {
          if (_isDown) {
            PromptState *ps = prompt_popup_get_top_prompt_state();
            if (ps) {
              PopupKeyEvent pkey;
              memset(&pkey, 0, sizeof(pkey));
              pkey.vk = _vk;
              pkey.ctrl = (_gev.mods & HOTKEY_MOD_CTRL) != 0;
              pkey.shift = (_gev.mods & HOTKEY_MOD_SHIFT) != 0;
              pkey.alt = (_gev.mods & HOTKEY_MOD_ALT) != 0;
              prompt_handle_key(ps, &pkey);
              window_manager_drain_selection_complete(window_manager_get());
              ui_request_popup_repaint();
            }
          } else if (_isUp) {
            hotkey_key_up(_vk);
          }
          return 1;
        }
        global_key_push(&_gev);
        if (_isUp)
          hotkey_key_up(_vk);
        if (remap_should_swallow_vk(_vk, _val)) {
          char *_t = Platform_GetActiveWindowTitle();
          log_info("hook swallow=remap vk=0x%X val=%d title='%s'", _vk, _val,
                   _t ? _t : "");
          return 1;
        }
      }
    }
    if (nCode == HC_ACTION &&
        (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
      Platform_DismissIndefiniteMessage();
      const KBDLLHOOKSTRUCT *pKeyInfo = (KBDLLHOOKSTRUCT *)lParam;

      bool alt_down = (pKeyInfo->flags & LLKHF_ALTDOWN) ||
                      (GetAsyncKeyState(VK_MENU) & 0x8000);
      bool ctrl_down = (GetAsyncKeyState(VK_CONTROL) & 0x8000);
      bool shift_down = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ||
                        (GetAsyncKeyState(VK_LSHIFT) & 0x8000) ||
                        (GetAsyncKeyState(VK_RSHIFT) & 0x8000);
      bool super_down = (GetAsyncKeyState(VK_LWIN) & 0x8000) ||
                        (GetAsyncKeyState(VK_RWIN) & 0x8000);

      int pressed_vk = (int)pKeyInfo->vkCode;
      int modifiers = HOTKEY_MOD_NONE;
      if (alt_down)
        modifiers |= HOTKEY_MOD_ALT;
      if (shift_down)
        modifiers |= HOTKEY_MOD_SHIFT;
      if (ctrl_down)
        modifiers |= HOTKEY_MOD_CTRL;
      if (super_down)
        modifiers |= HOTKEY_MOD_SUPER;

      if (_freshDown && hotkey_process(pressed_vk, modifiers)) {
        hotkey_pending_set(pressed_vk, modifiers, (long)GetTickCount());
        char *_t2 = Platform_GetActiveWindowTitle();
        log_info("hook swallow=hotkey vk=0x%X mods=%d title='%s'", pressed_vk,
                 modifiers, _t2 ? _t2 : "");
        return 1;
      }
    }
  }
  if (nCode == HC_ACTION && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)) {
    WindowManager *wmx = window_manager_get();
    if (!wmx || !window_manager_get_top_popup(wmx)) {
      KBDLLHOOKSTRUCT *rk = (KBDLLHOOKSTRUCT *)lParam;
      if (snippet_feed_vk((int)rk->vkCode, 1, true)) {
        log_info("hook swallow=snippet vk=0x%X", (int)rk->vkCode);
        return 1;
      }
    }
  }
  return CallNextHookEx(NULL, nCode, wParam, lParam);
}
