#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "test_tmp.h"

#include "core/skapi.h"
#include "helpers/helpers_fs.h"

TEST(settings_editbox_group_get_and_set) {
  static char first[16] = "one";
  static char second[16] = "two";
  SkSettingsEditboxField fields[] = {
      {.name = "first",
       .label = "First",
       .buffer = first,
       .buffer_size = sizeof(first)},
      {.name = "second",
       .label = "Second",
       .buffer = second,
       .buffer_size = sizeof(second)},
  };

  SkSettingsEntry *entry = sk_add_settings_entry(.name = "__test_editbox_group",
                                                 .icon = "", .desc = "");
  ASSERT_TRUE(entry != NULL);

  SkSettingsEditboxGroup group = sk_settings_entry_add_editbox(
      entry, .title = "Values", .sub = "Two boxes", .fields = fields,
      .field_count = 2);
  ASSERT_TRUE(group.entry >= 0);
  ASSERT_TRUE(group.block >= 0);
  ASSERT_EQ_STR(sk_settings_editbox_get(group, "first"), "one");
  ASSERT_EQ_STR(sk_settings_editbox_get(group, "second"), "two");
  ASSERT_TRUE(sk_settings_editbox_set(group, "first", "three"));
  ASSERT_EQ_STR(first, "three");
  ASSERT_EQ_STR(sk_settings_editbox_get(group, "first"), "three");
  ASSERT_FALSE(sk_settings_editbox_set(group, "missing", "x"));
  ASSERT_TRUE(sk_settings_editbox_get(group, "missing") == NULL);
}

TEST(settings_editbox_persists_missing_defaults) {
  const char *key = "__test_widgets_font_size";
  ASSERT_FALSE(sk_config_has_setting(key));

  SkSettingsEditboxField field = {
      .name = "font_size",
      .label = "Size:",
      .key = key,
      .default_value = "14",
      .type = SK_SETTINGS_EDITBOX_INT,
      .min_value = 6.0f,
  };
  SkSettingsEntry *entry =
      sk_add_settings_entry(.name = "__test_defaults", .icon = "", .desc = "");
  ASSERT_TRUE(entry != NULL);
  SkSettingsEditboxGroup group = sk_settings_entry_add_editbox(
      entry, .title = "Font Size", .fields = &field, .field_count = 1);
  ASSERT_TRUE(group.entry >= 0);
  ASSERT_TRUE(sk_config_has_setting(key));

  char *value = sk_config_get_setting(key);
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "14");
  free(value);
}

TEST(settings_parsers_report_failure_without_fallback) {
  int value_i = 7;
  float value_f = 7.5f;
  ASSERT_TRUE(sk_parse_int("42", &value_i));
  ASSERT_EQ_INT(value_i, 42);
  ASSERT_FALSE(sk_parse_int("bad", &value_i));
  ASSERT_EQ_INT(value_i, 42);

  ASSERT_TRUE(sk_parse_float("3.5", &value_f));
  ASSERT_TRUE(value_f > 3.49f && value_f < 3.51f);
  ASSERT_FALSE(sk_parse_float("bad", &value_f));
  ASSERT_TRUE(value_f > 3.49f && value_f < 3.51f);
}

TEST(settings_get_string_leaves_buffer_on_missing) {
  char buf[32] = "caller-fallback";
  ASSERT_FALSE(
      sk_config_get_setting_string("__missing_settings_key", buf, sizeof(buf)));
  ASSERT_EQ_STR(buf, "caller-fallback");
}

static char SETTINGS_TMP[512];

static void settings_cleanup(void) {
  test_tmp_remove_tree(SETTINGS_TMP);
  data_dir_set_override(NULL);
}

int main(void) {
  test_tmp_path(SETTINGS_TMP, sizeof(SETTINGS_TMP), "settings_editbox");
  test_tmp_make(SETTINGS_TMP);
  data_dir_set_override(SETTINGS_TMP);
  TEST_GLOBAL_TEARDOWN(settings_cleanup);
  RUN(settings_editbox_group_get_and_set);
  RUN(settings_editbox_persists_missing_defaults);
  RUN(settings_parsers_report_failure_without_fallback);
  RUN(settings_get_string_leaves_buffer_on_missing);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
