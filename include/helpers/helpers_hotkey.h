#ifndef HELPERS_HOTKEY_H
#define HELPERS_HOTKEY_H

#include <stdbool.h>
#include "core/types.h"
#include "core/owner_registry.h"

typedef void (*HotkeyCallbackUd)(void *);
typedef bool (*HotkeyCondition)(void);

typedef struct {
  int vk;
  int mods;
} KeyToken;

bool key_token_resolve(const char *token, KeyToken *out);
bool key_token_modifier_substring(const char *token, int *mods);

typedef struct {
  int vk;
  int modifiers;
  char **window_list;
  int window_count;
  bool whitelist;
  bool valid;
  void (*hotkey_callback)(void);
  HotkeyCallbackUd hotkey_callback_ud;
  bool (*should_swallow)(void);
  HotkeyCondition hotkey_condition;
  bool hold;
  void *user_ud;
  OwnerTag tag;
} HotkeyBinding;

#define HOTKEY_HOLD_MIN_INTERVAL_MS 10

typedef struct {
  char *hotkey_string;
  void (*on_hotkey_trigger)(void);
  bool (*optional_condition_for_hotkey)(void);
  const char *const *optional_blacklistedwindows;
  bool whitelist;
  void *user_ud;
} HotkeyConvertIntoBinding;

HotkeyBinding hotkey_convert_into_binding(HotkeyConvertIntoBinding *argspec);
void hotkey_purge_owner(const char *path_a, const char *path_b);
void hotkey_key_up(int vk);
int hotkey_vk_to_name(int vk, char *out, int out_size);

#endif
