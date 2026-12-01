#include "core/remap_manager.h"

#include "core/types/keys.h"
#include "helpers/helpers_hotkey.h"
#include "helpers/helpers_text.h"

#include <ctype.h>
#include <string.h>

bool remap_parse_triggers(const char *str, int *out_mods, int *out_vks,
                          int *out_count) {
  *out_mods = 0;
  *out_count = 0;
  if (!str)
    return false;
  char buf[256];
  safe_copy(buf, sizeof(buf), str);
  char *save = NULL;
  char *token = strtok_r(buf, "+", &save);
  while (token) {
    while (*token == ' ' || *token == '\t')
      token++;
    char *end = token + strlen(token) - 1;
    while (end > token && (*end == ' ' || *end == '\t')) {
      *end = '\0';
      end--;
    }
    if (strcasecmp(token, "Ctrl") == 0 || strcasecmp(token, "Control") == 0) {
      *out_mods |= HOTKEY_MOD_CTRL;
    } else if (strcasecmp(token, "Shift") == 0) {
      *out_mods |= HOTKEY_MOD_SHIFT;
    } else if (strcasecmp(token, "Alt") == 0) {
      *out_mods |= HOTKEY_MOD_ALT;
    } else if (strcasecmp(token, "Win") == 0 ||
               strcasecmp(token, "Super") == 0 ||
               strcasecmp(token, "Meta") == 0) {
      *out_mods |= HOTKEY_MOD_SUPER;
    } else if (strcasecmp(token, "LeftCtrl") == 0 ||
               strcasecmp(token, "LCtrl") == 0 ||
               strcasecmp(token, "LControl") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_LCONTROL;
    } else if (strcasecmp(token, "RightCtrl") == 0 ||
               strcasecmp(token, "RCtrl") == 0 ||
               strcasecmp(token, "RControl") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_RCONTROL;
    } else if (strcasecmp(token, "LeftShift") == 0 ||
               strcasecmp(token, "LShift") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_LSHIFT;
    } else if (strcasecmp(token, "RightShift") == 0 ||
               strcasecmp(token, "RShift") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_RSHIFT;
    } else if (strcasecmp(token, "LeftAlt") == 0 ||
               strcasecmp(token, "LAlt") == 0 ||
               strcasecmp(token, "LMenu") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_LMENU;
    } else if (strcasecmp(token, "RightAlt") == 0 ||
               strcasecmp(token, "RAlt") == 0 ||
               strcasecmp(token, "RMenu") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_RMENU;
    } else if (strcasecmp(token, "LeftSuper") == 0 ||
               strcasecmp(token, "LWin") == 0 ||
               strcasecmp(token, "LSuper") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_LWIN;
    } else if (strcasecmp(token, "RightSuper") == 0 ||
               strcasecmp(token, "RWin") == 0 ||
               strcasecmp(token, "RSuper") == 0) {
      if (*out_count < REMAP_PARSE_MAX_VKS)
        out_vks[(*out_count)++] = VK_RWIN;
    } else {
      int vk = 0;
      bool need_shift = false;
      if (strlen(token) == 1) {
        char c = token[0];
        switch (c) {
        case '!':
          vk = '1';
          need_shift = true;
          break;
        case '@':
          vk = '2';
          need_shift = true;
          break;
        case '#':
          vk = '3';
          need_shift = true;
          break;
        case '$':
          vk = '4';
          need_shift = true;
          break;
        case '%':
          vk = '5';
          need_shift = true;
          break;
        case '^':
          vk = '6';
          need_shift = true;
          break;
        case '&':
          vk = '7';
          need_shift = true;
          break;
        case '*':
          vk = '8';
          need_shift = true;
          break;
        case '(':
          vk = '9';
          need_shift = true;
          break;
        case ')':
          vk = '0';
          need_shift = true;
          break;
        case '_':
          vk = VK_OEM_MINUS;
          need_shift = true;
          break;
        case '+':
          vk = VK_OEM_PLUS;
          need_shift = true;
          break;
        case '~':
          vk = VK_OEM_3;
          need_shift = true;
          break;
        case '`':
          vk = VK_OEM_3;
          need_shift = false;
          break;
        case '{':
          vk = VK_OEM_4;
          need_shift = true;
          break;
        case '}':
          vk = VK_OEM_6;
          need_shift = true;
          break;
        case ':':
          vk = VK_OEM_1;
          need_shift = true;
          break;
        case '"':
          vk = VK_OEM_7;
          need_shift = true;
          break;
        case '<':
          vk = VK_OEM_COMMA;
          need_shift = true;
          break;
        case '>':
          vk = VK_OEM_PERIOD;
          need_shift = true;
          break;
        case '?':
          vk = VK_OEM_2;
          need_shift = true;
          break;
        case '|':
          vk = 0xDC;
          need_shift = true;
          break;
        case '\\':
          vk = 0xDC;
          need_shift = false;
          break;
        default:
          vk = 0;
          break;
        }
      }
      if (vk) {
        if (need_shift)
          *out_mods |= HOTKEY_MOD_SHIFT;
        if (*out_count < REMAP_PARSE_MAX_VKS)
          out_vks[(*out_count)++] = vk;
      } else {
        KeyToken resolved = {0, 0};
        if (key_token_resolve(token, &resolved)) {
          if (resolved.mods)
            *out_mods |= resolved.mods;
          if (resolved.vk && *out_count < REMAP_PARSE_MAX_VKS)
            out_vks[(*out_count)++] = resolved.vk;
        }
      }
    }
    token = strtok_r(NULL, "+", &save);
  }
  return true;
}
