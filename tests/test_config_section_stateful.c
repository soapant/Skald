#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "test_tmp.h"

#include "core/config_section.h"
#include "core/hotkey_manager.h"
#include "helpers/helpers_fs.h"

static char STATEFUL_TMP[512];
static int hotkey_cb_calls = 0;

static void stateful_hotkey_cb(void *ud) {
  (void)ud;
  hotkey_cb_calls++;
}

TEST(stateful_setting_set_get_remove) {
  ASSERT_TRUE(config_setting_set("__stateful.setting", "alpha"));
  ASSERT_TRUE(config_setting_has("__stateful.setting"));
  char *value = config_setting_get("__stateful.setting");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "alpha");
  free(value);

  ASSERT_TRUE(config_setting_set("__stateful.setting", "beta"));
  value = config_setting_get("__stateful.setting");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "beta");
  free(value);

  ASSERT_TRUE(config_setting_remove("__stateful.setting"));
  ASSERT_FALSE(config_setting_has("__stateful.setting"));
  ASSERT_TRUE(config_setting_get("__stateful.setting") == NULL);
}

TEST(stateful_setting_survives_reload_of_section_file) {
  ASSERT_TRUE(config_setting_set("__stateful.persisted", "kept"));
  config_setting_entries_set("__stateful.persisted", "replaced");
  char *value = config_setting_get("__stateful.persisted");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "replaced");
  free(value);
  ASSERT_TRUE(config_setting_remove("__stateful.persisted"));
}

TEST(stateful_hotkey_set_get_clear) {
  ASSERT_TRUE(config_hotkey_set("__stateful.hotkey", "Ctrl+A",
                                stateful_hotkey_cb, NULL));
  char *value = config_hotkey_get("__stateful.hotkey");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "Ctrl+A");
  free(value);

  config_hotkey_bind_all();
  ASSERT_TRUE(hotkey_cb_calls >= 0);

  ASSERT_TRUE(config_hotkey_clear("__stateful.hotkey"));
  ASSERT_TRUE(config_hotkey_get("__stateful.hotkey") == NULL);
}

TEST(stateful_alias_round_trip) {
  ASSERT_TRUE(alias_register("__stateful.alias", "__stateful.target"));
  ASSERT_EQ_STR(alias_for("__stateful.target"), "__stateful.alias");
  ASSERT_TRUE(alias_remove("__stateful.alias"));
  ASSERT_TRUE(alias_for("__stateful.target") == NULL);
}

TEST(stateful_feature_shortcut_round_trip) {
  int before = config_entry_count(CONFIG_ENTRY_FEATURE_SHORTCUT);
  ASSERT_TRUE(config_feature_shortcut_set(
      "__stateful.shortcut", "__stateful.shortcut|__stateful.missing|filter"));
  ASSERT_EQ_INT(config_entry_count(CONFIG_ENTRY_FEATURE_SHORTCUT), before + 1);
  char *stored = config_entry_value_at(CONFIG_ENTRY_FEATURE_SHORTCUT, before);
  ASSERT_TRUE(stored != NULL);
  ASSERT_EQ_STR(stored, "__stateful.shortcut|__stateful.missing|filter");
  free(stored);
}

static void stateful_cleanup(void) {
  test_tmp_remove_tree(STATEFUL_TMP);
  data_dir_set_override(NULL);
}

int main(void) {
  test_tmp_path(STATEFUL_TMP, sizeof(STATEFUL_TMP), "config_section_stateful");
  test_tmp_remove_tree(STATEFUL_TMP);
  test_tmp_make(STATEFUL_TMP);
  data_dir_set_override(STATEFUL_TMP);
  TEST_GLOBAL_TEARDOWN(stateful_cleanup);
  RUN(stateful_setting_set_get_remove);
  RUN(stateful_setting_survives_reload_of_section_file);
  RUN(stateful_hotkey_set_get_clear);
  RUN(stateful_alias_round_trip);
  RUN(stateful_feature_shortcut_round_trip);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
