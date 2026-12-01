#include "helpers/helpers_text.h"
#include "helpers/helpers_hotkey.h"
#include "core/hotkey_manager.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "core/types/keys.h"
#include "platform/platform.h"
#include "helpers/helpers_input_state.h"

static int hotkey_mouse_token_to_button(const char *token) {
  if (!token || !token[0])
    return 0;

  static const struct {
    const char *name;
    int btn;
  } named[] = {
      {"MouseLeft", MOUSE_BTN_LEFT},
      {"LeftMouseButton", MOUSE_BTN_LEFT},
      {"MouseRight", MOUSE_BTN_RIGHT},
      {"RightMouseButton", MOUSE_BTN_RIGHT},
      {"MouseMiddle", MOUSE_BTN_MIDDLE},
      {"MiddleMouseButton", MOUSE_BTN_MIDDLE},
      {"MouseSide1", MOUSE_BTN_SIDE1},
      {"MouseSide2", MOUSE_BTN_SIDE2},
      {"MouseBack", MOUSE_BTN_BACK},
      {"MouseForward", MOUSE_BTN_FORWARD},
      {"MouseTask", MOUSE_BTN_TASK},
  };

  for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
    if (strcasecmp(token, named[i].name) == 0)
      return named[i].btn;
  }

  if (string_contains_ci(token, "Mouse")) {
    int n = 0;
    for (const char *p = token; *p; p++) {
      if (*p >= '0' && *p <= '9') {
        n = n * 10 + (*p - '0');
        if (n > MOUSE_BTN_MAX)
          return 0;
      }
    }
    if (n >= 1 && n <= MOUSE_BTN_MAX)
      return n;
  }
  return 0;
}

typedef struct {
  const char *name;
  int vk;
  int mods;
} KeyTokenEntry;

static const KeyTokenEntry key_token_entries[] = {
    {"Ctrl", 0, HOTKEY_MOD_CTRL},
    {"Control", 0, HOTKEY_MOD_CTRL},
    {"Shift", 0, HOTKEY_MOD_SHIFT},
    {"Alt", 0, HOTKEY_MOD_ALT},
    {"Win", 0, HOTKEY_MOD_SUPER},
    {"Super", 0, HOTKEY_MOD_SUPER},
    {"Meta", 0, HOTKEY_MOD_SUPER},
    {"LShift", VK_LSHIFT, 0},
    {"LeftShift", VK_LSHIFT, 0},
    {"RShift", VK_RSHIFT, 0},
    {"RightShift", VK_RSHIFT, 0},
    {"LCtrl", VK_LCONTROL, 0},
    {"LeftCtrl", VK_LCONTROL, 0},
    {"LControl", VK_LCONTROL, 0},
    {"LeftControl", VK_LCONTROL, 0},
    {"RCtrl", VK_RCONTROL, 0},
    {"RightCtrl", VK_RCONTROL, 0},
    {"RControl", VK_RCONTROL, 0},
    {"RightControl", VK_RCONTROL, 0},
    {"LAlt", VK_LMENU, 0},
    {"LeftAlt", VK_LMENU, 0},
    {"LMenu", VK_LMENU, 0},
    {"RAlt", VK_RMENU, 0},
    {"RightAlt", VK_RMENU, 0},
    {"RMenu", VK_RMENU, 0},
    {"LWin", VK_LWIN, 0},
    {"LeftWin", VK_LWIN, 0},
    {"LSuper", VK_LWIN, 0},
    {"LeftSuper", VK_LWIN, 0},
    {"LMeta", VK_LWIN, 0},
    {"RWin", VK_RWIN, 0},
    {"RightWin", VK_RWIN, 0},
    {"RSuper", VK_RWIN, 0},
    {"RightSuper", VK_RWIN, 0},
    {"RMeta", VK_RWIN, 0},
    {"Space", VK_SPACE, 0},
    {"Tab", VK_TAB, 0},
    {"Enter", VK_RETURN, 0},
    {"Return", VK_RETURN, 0},
    {"Escape", VK_ESCAPE, 0},
    {"Esc", VK_ESCAPE, 0},
    {"Backspace", VK_BACK, 0},
    {"Back", VK_BACK, 0},
    {"Delete", VK_DELETE, 0},
    {"Del", VK_DELETE, 0},
    {"Home", VK_HOME, 0},
    {"End", VK_END, 0},
    {"PageUp", VK_PRIOR, 0},
    {"Prior", VK_PRIOR, 0},
    {"PageDown", VK_NEXT, 0},
    {"Next", VK_NEXT, 0},
    {"Up", VK_UP, 0},
    {"ArrowUp", VK_UP, 0},
    {"Down", VK_DOWN, 0},
    {"ArrowDown", VK_DOWN, 0},
    {"Left", VK_LEFT, 0},
    {"ArrowLeft", VK_LEFT, 0},
    {"Right", VK_RIGHT, 0},
    {"ArrowRight", VK_RIGHT, 0},
    {"LeftBracket", VK_OEM_4, 0},
    {"RightBracket", VK_OEM_6, 0},
    {"Semicolon", VK_OEM_1, 0},
    {"Slash", VK_OEM_2, 0},
    {"Grave", VK_OEM_3, 0},
    {"Tilde", VK_OEM_3, 0},
    {"Backslash", VK_OEM_5, 0},
    {"Pipe", VK_OEM_5, 0},
    {"Quote", VK_OEM_7, 0},
    {"Comma", VK_OEM_COMMA, 0},
    {"Period", VK_OEM_PERIOD, 0},
    {"Minus", VK_OEM_MINUS, 0},
    {"Plus", VK_OEM_PLUS, 0},
    {"OEM_1", VK_OEM_1, 0},
    {"OEM_2", VK_OEM_2, 0},
    {"OEM_3", VK_OEM_3, 0},
    {"OEM_4", VK_OEM_4, 0},
    {"OEM_5", VK_OEM_5, 0},
    {"OEM_6", VK_OEM_6, 0},
    {"OEM_7", VK_OEM_7, 0},
    {"OEM_COMMA", VK_OEM_COMMA, 0},
    {"OEM_PERIOD", VK_OEM_PERIOD, 0},
    {"OEM_MINUS", VK_OEM_MINUS, 0},
    {"OEM_PLUS", VK_OEM_PLUS, 0},
};

bool key_token_resolve(const char *token, KeyToken *out) {
  KeyToken result = {0, 0};
  if (!token || !token[0])
    return false;

  for (size_t i = 0; i < sizeof(key_token_entries) / sizeof(key_token_entries[0]);
       i++) {
    if (strcasecmp(token, key_token_entries[i].name) == 0) {
      result.vk = key_token_entries[i].vk;
      result.mods = key_token_entries[i].mods;
      break;
    }
  }

  if (result.vk == 0 && result.mods == 0) {
    int btn = hotkey_mouse_token_to_button(token);
    if (btn > 0)
      result.vk = MOUSE_VK(btn);
  }

  if (result.vk == 0 && result.mods == 0 && token[1] == '\0') {
    switch (token[0]) {
    case '[':
    case '{':
      result.vk = VK_OEM_4;
      break;
    case ']':
    case '}':
      result.vk = VK_OEM_6;
      break;
    case ';':
      result.vk = VK_OEM_1;
      break;
    case '/':
      result.vk = VK_OEM_2;
      break;
    case '`':
    case '~':
      result.vk = VK_OEM_3;
      break;
    case '\\':
    case '|':
      result.vk = VK_OEM_5;
      break;
    case '\'':
    case '"':
      result.vk = VK_OEM_7;
      break;
    case ',':
      result.vk = VK_OEM_COMMA;
      break;
    case '.':
      result.vk = VK_OEM_PERIOD;
      break;
    case '-':
      result.vk = VK_OEM_MINUS;
      break;
    case '=':
      result.vk = VK_OEM_PLUS;
      break;
    default:
      if ((token[0] >= 'a' && token[0] <= 'z') ||
          (token[0] >= 'A' && token[0] <= 'Z'))
        result.vk = toupper((unsigned char)token[0]);
      else if (token[0] >= '0' && token[0] <= '9')
        result.vk = token[0];
      else if (token[0] == ' ')
        result.vk = VK_SPACE;
      break;
    }
  }

  if (result.vk == 0 && result.mods == 0 && toupper((unsigned char)token[0]) ==
                                                 'F' &&
      isdigit((unsigned char)token[1])) {
    int n = atoi(token + 1);
    if (n >= 1 && n <= 12)
      result.vk = VK_F1 + (n - 1);
  }

  if (result.vk == 0 && result.mods == 0) {
    static const struct {
      const char *name;
      int vk;
    } oem_names[] = {
        {"Oem4", VK_OEM_4},       {"Oem5", VK_OEM_5},
        {"Oem6", VK_OEM_6},       {"Oem1", VK_OEM_1},
        {"Oem2", VK_OEM_2},       {"Oem3", VK_OEM_3},
        {"Oem7", VK_OEM_7},       {"OemComma", VK_OEM_COMMA},
        {"OemPeriod", VK_OEM_PERIOD}, {"OemMinus", VK_OEM_MINUS},
        {"OemPlus", VK_OEM_PLUS},
    };
    for (size_t i = 0; i < sizeof(oem_names) / sizeof(oem_names[0]); i++) {
      if (string_contains_ci(token, oem_names[i].name)) {
        result.vk = oem_names[i].vk;
        break;
      }
    }
  }

  if (result.vk == 0 && result.mods == 0)
    return false;
  if (out)
    *out = result;
  return true;
}

bool key_token_modifier_substring(const char *token, int *mods) {
  if (!token || !token[0])
    return false;
  int found = 0;
  if (string_contains_ci(token, "Ctrl") || string_contains_ci(token, "Control"))
    found |= HOTKEY_MOD_CTRL;
  if (string_contains_ci(token, "Shift"))
    found |= HOTKEY_MOD_SHIFT;
  if (string_contains_ci(token, "Alt"))
    found |= HOTKEY_MOD_ALT;
  if (string_contains_ci(token, "Win") || string_contains_ci(token, "Super") ||
      string_contains_ci(token, "Meta"))
    found |= HOTKEY_MOD_SUPER;
  if (!found)
    return false;
  if (mods)
    *mods |= found;
  return true;
}

static int hotkey_token_to_vk(const char *token, int *out_mods) {
  if (!token || !token[0])
    return 0;

  KeyToken resolved = {0, 0};
  if (key_token_resolve(token, &resolved)) {
    if (out_mods)
      *out_mods |= resolved.mods;
    return resolved.vk;
  }

  int mod_bits = 0;
  if (key_token_modifier_substring(token, &mod_bits)) {
    if (out_mods)
      *out_mods |= mod_bits;
    return 0;
  }

  return toupper((unsigned char)token[0]);
}

bool hotkey_string_parse(const char *str, HotkeyKey *out) {
  if (out) {
    out->vk = 0;
    out->mods = 0;
  }
  if (!str || !str[0])
    return false;

  char buffer[256];
  safe_copy(buffer, sizeof(buffer), str);

  size_t len = strlen(buffer);
  bool ends_with_plus = false;
  if (len > 2 && buffer[len - 1] == '+' && buffer[len - 2] == '+') {
    ends_with_plus = true;
    buffer[len - 2] = '\0';
  }

  int out_key = 0;
  int mods = 0;

  char *save = NULL;
  const char *token = strtok_r(buffer, "+", &save);
  while (token != NULL) {
    int vk = hotkey_token_to_vk(token, &mods);
    if (vk != 0)
      out_key = vk;
    token = strtok_r(NULL, "+", &save);
  }

  if (ends_with_plus)
    out_key = VK_OEM_PLUS;

  if (out) {
    out->vk = out_key;
    out->mods = mods;
  }
  return out_key != 0;
}

int hotkey_vk_to_name(int vk, char *out, int out_size) {
  if (out_size <= 0)
    return 0;

  const char *name = NULL;
  char tmp[16];

  if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
    tmp[0] = (char)vk;
    tmp[1] = '\0';
    name = tmp;
  } else {
    switch (vk) {
    case VK_SPACE:
      name = "Space";
      break;
    case VK_TAB:
      name = "Tab";
      break;
    case VK_RETURN:
      name = "Enter";
      break;
    case VK_ESCAPE:
      name = "Escape";
      break;
    case VK_BACK:
      name = "Backspace";
      break;
    case VK_DELETE:
      name = "Delete";
      break;
    case VK_HOME:
      name = "Home";
      break;
    case VK_END:
      name = "End";
      break;
    case VK_PRIOR:
      name = "PageUp";
      break;
    case VK_NEXT:
      name = "PageDown";
      break;
    case VK_UP:
      name = "Up";
      break;
    case VK_DOWN:
      name = "Down";
      break;
    case VK_LEFT:
      name = "Left";
      break;
    case VK_RIGHT:
      name = "Right";
      break;
    case VK_LCONTROL:
      name = "LCtrl";
      break;
    case VK_RCONTROL:
      name = "RCtrl";
      break;
    case VK_LSHIFT:
      name = "LShift";
      break;
    case VK_RSHIFT:
      name = "RShift";
      break;
    case VK_LMENU:
      name = "LAlt";
      break;
    case VK_RMENU:
      name = "RAlt";
      break;
    case VK_LWIN:
      name = "LWin";
      break;
    case VK_RWIN:
      name = "RWin";
      break;
    case VK_OEM_1:
      name = ";";
      break;
    case VK_OEM_2:
      name = "/";
      break;
    case VK_OEM_3:
      name = "`";
      break;
    case VK_OEM_4:
      name = "[";
      break;
    case VK_OEM_5:
      name = "\\";
      break;
    case VK_OEM_6:
      name = "]";
      break;
    case VK_OEM_7:
      name = "'";
      break;
    case VK_OEM_COMMA:
      name = ",";
      break;
    case VK_OEM_PERIOD:
      name = ".";
      break;
    case VK_OEM_MINUS:
      name = "-";
      break;
    case VK_OEM_PLUS:
      name = "=";
      break;
    default:
      break;
    }
  }

  if (!name && vk >= VK_F1 && vk <= VK_F1 + 11) {
    snprintf(tmp, sizeof(tmp), "F%d", vk - VK_F1 + 1);
    name = tmp;
  }

  if (!name && vk >= VK_MOUSE_BASE && vk <= VK_MOUSE_BASE + MOUSE_BTN_MAX - 1) {
    snprintf(tmp, sizeof(tmp), "Mouse%d", vk - VK_MOUSE_BASE + 1);
    name = tmp;
  }

  if (!name) {
    snprintf(tmp, sizeof(tmp), "%d", vk);
    name = tmp;
  }

  int written = snprintf(out, (size_t)out_size, "%s", name);
  if (written < 0 || written >= out_size)
    return 0;
  return written;
}

bool hotkey_string_format(HotkeyKey key, char *out, int out_size) {
  if (!out || out_size <= 0)
    return false;
  out[0] = '\0';
  if (key.vk == 0)
    return false;

  int mods = key.mods;
  const char *modifier_name = NULL;
  switch (key.vk) {
  case VK_LCONTROL:
  case VK_RCONTROL:
  case VK_CONTROL:
    mods &= ~HOTKEY_MOD_CTRL;
    modifier_name = "Ctrl";
    break;
  case VK_LSHIFT:
  case VK_RSHIFT:
  case VK_SHIFT:
    mods &= ~HOTKEY_MOD_SHIFT;
    modifier_name = "Shift";
    break;
  case VK_LMENU:
  case VK_RMENU:
  case VK_MENU:
    mods &= ~HOTKEY_MOD_ALT;
    modifier_name = "Alt";
    break;
  case VK_LWIN:
  case VK_RWIN:
    mods &= ~HOTKEY_MOD_SUPER;
    modifier_name = "Super";
    break;
  default:
    break;
  }

  char key_name[32];
  if (hotkey_vk_to_name(key.vk, key_name, (int)sizeof(key_name)) == 0) {
    return false;
  }

  if (modifier_name)
    snprintf(key_name, sizeof(key_name), "%s", modifier_name);

  char mods_part[64];
  static const char *const mod_names[] = {"Ctrl+", "Shift+", "Alt+", "Super+"};
  static const unsigned mod_bits[] = {HOTKEY_MOD_CTRL, HOTKEY_MOD_SHIFT,
                                      HOTKEY_MOD_ALT, HOTKEY_MOD_SUPER};
  size_t mods_len = 0;
  for (size_t i = 0; i < sizeof(mod_names) / sizeof(mod_names[0]); i++) {
    if (!(mods & mod_bits[i]))
      continue;
    size_t n = strlen(mod_names[i]);
    if (mods_len + n >= sizeof(mods_part))
      break;
    memcpy(mods_part + mods_len, mod_names[i], n);
    mods_len += n;
  }
  mods_part[mods_len] = '\0';

  int written = snprintf(out, (size_t)out_size, "%s%s", mods_part, key_name);
  if (written < 0 || written >= out_size) {
    out[0] = '\0';
    return false;
  }
  return true;
}
