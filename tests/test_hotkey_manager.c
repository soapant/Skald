#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test.h"

#include "core/hotkey_manager.h"
#include "core/skapi.h"
#include "core/types.h"
#include "helpers/helpers_hotkey.h"
#include "helpers/helpers_key.h"

#define TEST_VK_A 0xF0
#define TEST_VK_B 0xF1
#define TEST_VK_C 0xF2
#define TEST_VK_D 0xF3

static int ud_calls = 0;
static void *ud_seen = NULL;

static void ud_cb(void *ud) {
  ud_calls++;
  ud_seen = ud;
}

static int fn_calls = 0;

static void fn_cb(void) { fn_calls++; }

static HotkeyBinding make_binding(int vk, int mods, HotkeyCallbackUd cb_ud,
                                  void *ud, void (*cb)(void)) {
  HotkeyBinding b = {0};
  b.vk = vk;
  b.modifiers = mods;
  b.hotkey_callback = cb;
  b.hotkey_callback_ud = cb_ud;
  b.user_ud = ud;
  return b;
}

static void reset_counters(void) {
  ud_calls = 0;
  ud_seen = NULL;
  fn_calls = 0;
}

TEST(register_and_drain_ud_callback) {
  reset_counters();
  int marker = 0x1234;
  HotkeyBinding b = make_binding(TEST_VK_A, 0, ud_cb, &marker, NULL);
  hotkey_register_internal(b);
  ASSERT_TRUE(hotkey_process(TEST_VK_A, 0));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_EQ_INT(ud_seen == &marker, 1);
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
}

TEST(register_and_drain_legacy_callback) {
  reset_counters();
  HotkeyBinding b = make_binding(TEST_VK_B, 0, NULL, NULL, fn_cb);
  hotkey_register_internal(b);
  ASSERT_TRUE(hotkey_process(TEST_VK_B, 0));
  hotkey_drain_pending();
  ASSERT_EQ_INT(fn_calls, 1);
}

TEST(unregister_removes_binding) {
  reset_counters();
  HotkeyBinding b = make_binding(TEST_VK_C, 0, ud_cb, &reset_counters, NULL);
  hotkey_register_internal(b);
  ASSERT_TRUE(hotkey_is_taken(TEST_VK_C, 0));
  ASSERT_TRUE(hotkey_unregister_internal(TEST_VK_C, 0));
  ASSERT_FALSE(hotkey_is_taken(TEST_VK_C, 0));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 0);
}

TEST(purge_owner_removes_binding_and_pending) {
  reset_counters();
  int marker = 0xABCD;
  HotkeyBinding b = make_binding(TEST_VK_D, 0, ud_cb, &marker, NULL);
  hotkey_register_internal(b);
  int found = -1;
  for (int i = 0; i < hotkey_count(); i++) {
    HotkeyBinding *x = hotkey_get(i);
    if (x && x->vk == TEST_VK_D)
      found = i;
    free(x);
  }
  ASSERT_TRUE(found >= 0);
  ASSERT_TRUE(hotkey_process(TEST_VK_D, 0));
  HotkeyBinding *found_binding = hotkey_get(found);
  ASSERT_TRUE(found_binding);
  hotkey_purge_owner(found_binding->tag.owner, NULL);
  free(found_binding);
  ASSERT_FALSE(hotkey_is_taken(TEST_VK_D, 0));
  reset_counters();
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 0);
}

TEST(keyboard_binding_detection_ignores_mouse) {
  HotkeyBinding mouse_binding = make_binding(0xE3, 0, ud_cb, NULL, NULL);
  hotkey_register_internal(mouse_binding);
  ASSERT_FALSE(hotkey_has_keyboard_binding());
  HotkeyBinding kb_binding = make_binding('Z', 0, ud_cb, NULL, fn_cb);
  hotkey_register_internal(kb_binding);
  ASSERT_TRUE(hotkey_has_keyboard_binding());
  ASSERT_TRUE(hotkey_unregister_internal('Z', 0));
  ASSERT_TRUE(hotkey_unregister_internal(0xE3, 0));
  ASSERT_FALSE(hotkey_has_keyboard_binding());
}

TEST(modifier_mouse_binding_dispatches) {
  reset_counters();
  int marker = 0x2468;
  int mouse_vk = MOUSE_VK(1);
  HotkeyBinding b =
      make_binding(mouse_vk, HOTKEY_MOD_CTRL, ud_cb, &marker, NULL);
  hotkey_register_internal(b);
  ASSERT_TRUE(hotkey_process(mouse_vk, HOTKEY_MOD_CTRL));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_TRUE(hotkey_unregister_internal(mouse_vk, HOTKEY_MOD_CTRL));
}

TEST(suspended_hotkeys_do_not_dispatch) {
  reset_counters();
  hotkey_set_suspended(true);
  HotkeyBinding b = make_binding(0xF4, 0, ud_cb, &reset_counters, NULL);
  hotkey_register_internal(b);
  hotkey_process(0xF4, 0);
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 0);
  hotkey_set_suspended(false);
  hotkey_unregister_internal(0xF4, 0);
}

TEST(direct_execute_dispatches_callback) {
  reset_counters();
  int marker = 0x5678;
  HotkeyBinding b = make_binding(0xF5, HOTKEY_MOD_CTRL, ud_cb, &marker, NULL);
  hotkey_register_internal(b);
  ASSERT_TRUE(hotkey_execute(0xF5, HOTKEY_MOD_CTRL));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_EQ_INT(ud_seen == &marker, 1);
  ASSERT_TRUE(hotkey_unregister_internal(0xF5, HOTKEY_MOD_CTRL));
}

static bool blocked_condition(void) { return false; }

TEST(direct_execute_ignores_os_context_filters) {
  reset_counters();
  char **windows = malloc(sizeof(char *));
  windows[0] = strdup("some_window");
  HotkeyBinding b = make_binding(0xF6, 0, ud_cb, NULL, NULL);
  b.window_list = windows;
  b.window_count = 1;
  b.hotkey_condition = blocked_condition;
  hotkey_register_internal(b);
  hotkey_set_suspended(true);
  ASSERT_TRUE(hotkey_execute(0xF6, 0));
  hotkey_set_suspended(false);
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_TRUE(hotkey_unregister_internal(0xF6, 0));
}

TEST(sk_execute_hotkey_dispatches_callback) {
  reset_counters();
  int marker = 0x9ABC;
  HotkeyBinding b = make_binding(0xF7, HOTKEY_MOD_ALT, ud_cb, &marker, NULL);
  hotkey_register_internal(b);
  ASSERT_TRUE(sk_hotkey_execute((SkKey){.vk = 0xF7, .mods = HOTKEY_MOD_ALT}));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_EQ_INT(ud_seen == &marker, 1);
  ASSERT_TRUE(hotkey_unregister_internal(0xF7, HOTKEY_MOD_ALT));
}

TEST(query_accessors_return_independent_copies) {
  reset_counters();
  int marker = 0x99;
  HotkeyBinding b = make_binding(0xF8, 0, ud_cb, &marker, NULL);
  hotkey_register_internal(b);

  HotkeyBinding *found = hotkey_find_by_ud(&marker);
  ASSERT_TRUE(found != NULL);
  ASSERT_EQ_INT(found->vk, 0xF8);
  found->vk = 0xF9;
  found->user_ud = NULL;
  free(found);

  HotkeyBinding *again = hotkey_find_by_ud(&marker);
  ASSERT_TRUE(again != NULL);
  ASSERT_EQ_INT(again->vk, 0xF8);
  ASSERT_TRUE(again->user_ud == &marker);
  free(again);

  ASSERT_TRUE(hotkey_execute(0xF8, 0));
  hotkey_drain_pending();
  ASSERT_EQ_INT(ud_calls, 1);
  ASSERT_TRUE(hotkey_unregister_internal(0xF8, 0));
}

static bool key_interceptor_cb(const PopupKeyEvent *key) {
  (void)key;
  return true;
}

TEST(key_interceptor_set_enabled_is_safe_without_registration) {
  sk_key_register_interceptor(NULL);
  sk_key_interceptor_set_enabled(true);
  ASSERT_FALSE(key_invoke_interceptor(NULL));
  sk_key_interceptor_set_enabled(false);
  ASSERT_FALSE(key_invoke_interceptor(NULL));
  sk_key_interceptor_set_enabled(true);
  ASSERT_FALSE(key_invoke_interceptor(NULL));
}

TEST(key_interceptor_set_enabled_toggles_registered_callback) {
  sk_key_register_interceptor(key_interceptor_cb);
  ASSERT_TRUE(key_invoke_interceptor(NULL));
  sk_key_interceptor_set_enabled(false);
  ASSERT_FALSE(key_invoke_interceptor(NULL));
  sk_key_interceptor_set_enabled(true);
  ASSERT_TRUE(key_invoke_interceptor(NULL));
  sk_key_register_interceptor(NULL);
}

int main(void) {
  RUN(register_and_drain_ud_callback);
  RUN(register_and_drain_legacy_callback);
  RUN(unregister_removes_binding);
  RUN(purge_owner_removes_binding_and_pending);
  RUN(keyboard_binding_detection_ignores_mouse);
  RUN(modifier_mouse_binding_dispatches);
  RUN(suspended_hotkeys_do_not_dispatch);
  RUN(direct_execute_dispatches_callback);
  RUN(direct_execute_ignores_os_context_filters);
  RUN(sk_execute_hotkey_dispatches_callback);
  RUN(query_accessors_return_independent_copies);
  RUN(key_interceptor_set_enabled_is_safe_without_registration);
  RUN(key_interceptor_set_enabled_toggles_registered_callback);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
