#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "test_tmp.h"

#include "core/config_section.h"
#include "core/settings_registry.h"
#include "helpers/helpers_fs.h"

static char DISPATCH_TMP[512];
static int checkbox_clicks = 0;

static void checkbox_clicked(void) { checkbox_clicks++; }

static int dropdown_selects = 0;

static void dropdown_selected(const char *option, int index) {
  (void)option;
  (void)index;
  dropdown_selects++;
}

TEST(settings_dispatch_registers_blocks) {
  int before = settings_entry_count();
  SettingsEntry *entry = settings_entry_add(&(SettingsEntrySpec){
      .name = "__dispatch.entry",
      .icon = "",
      .desc = "",
      .owner = "__dispatch.owner",
  });
  ASSERT_TRUE(entry != NULL);
  ASSERT_EQ_INT(settings_entry_count(), before + 1);
  ASSERT_EQ_STR(settings_entry_at(before)->name, "__dispatch.entry");

  int checkbox = settings_entry_add_checkbox(
      entry, &(SettingsCheckbox){.key = "__dispatch.checkbox",
                                 .title = "Toggle",
                                 .initial = true,
                                 .on_click = checkbox_clicked});
  int slider = settings_entry_add_slider(
      entry, &(SettingsSlider){.key = "__dispatch.slider",
                               .title = "Scale",
                               .min_value = 0.0f,
                               .max_value = 10.0f,
                               .initial = 2.0f});
  int dropdown = settings_entry_add_dropdown(
      entry, &(SettingsDropdown){.key = "__dispatch.dropdown",
                                 .title = "Mode",
                                 .initial = 0,
                                 .on_select = dropdown_selected});
  int button = settings_entry_add_button(
      entry, &(SettingsButton){.key = "__dispatch.button", .title = "Action"});
  ASSERT_TRUE(checkbox >= 0);
  ASSERT_TRUE(slider > checkbox);
  ASSERT_TRUE(dropdown > slider);
  ASSERT_TRUE(button > dropdown);
}

TEST(settings_dispatch_editbox_persists_value) {
  SettingsEntry *entry =
      settings_entry_add(&(SettingsEntrySpec){.name = "__dispatch.edit",
                                              .icon = "",
                                              .desc = "",
                                              .owner = "__dispatch.owner"});
  ASSERT_TRUE(entry != NULL);

  static char buffer[32] = "old";
  SettingsEditboxField field = {.name = "value",
                                .label = "Value",
                                .buffer = buffer,
                                .buffer_size = sizeof(buffer),
                                .key = "__dispatch.editbox",
                                .default_value = "old"};
  SettingsEditboxGroup group = settings_entry_add_editbox(
      entry, &(SettingsEditbox){
                 .title = "Values", .fields = &field, .field_count = 1});
  ASSERT_TRUE(group.entry >= 0);
  ASSERT_EQ_STR(settings_editbox_get(group, "value"), "old");

  ASSERT_TRUE(settings_editbox_set(group, "value", "new"));
  ASSERT_EQ_STR(settings_editbox_get(group, "value"), "new");
  char *value = config_setting_get("__dispatch.editbox");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "new");
  free(value);
}

TEST(settings_dispatch_config_sync_updates_store) {
  settings_config_sync("__dispatch.sync", "42");
  char *value = config_setting_get("__dispatch.sync");
  ASSERT_TRUE(value != NULL);
  ASSERT_EQ_STR(value, "42");
  free(value);
}

TEST(settings_dispatch_purge_owner_removes_entries) {
  int before = settings_entry_count();
  settings_registry_purge_owner("__dispatch.owner", NULL);
  ASSERT_EQ_INT(settings_entry_count(), before - 2);
  ASSERT_TRUE(checkbox_clicks == 0);
  ASSERT_TRUE(dropdown_selects == 0);
}

static void dispatch_cleanup(void) {
  settings_registry_purge_owner("__dispatch.owner", NULL);
  test_tmp_remove_tree(DISPATCH_TMP);
  data_dir_set_override(NULL);
}

int main(void) {
  test_tmp_path(DISPATCH_TMP, sizeof(DISPATCH_TMP), "settings_dispatch");
  test_tmp_remove_tree(DISPATCH_TMP);
  test_tmp_make(DISPATCH_TMP);
  data_dir_set_override(DISPATCH_TMP);
  TEST_GLOBAL_TEARDOWN(dispatch_cleanup);
  RUN(settings_dispatch_registers_blocks);
  RUN(settings_dispatch_editbox_persists_value);
  RUN(settings_dispatch_config_sync_updates_store);
  RUN(settings_dispatch_purge_owner_removes_entries);
  return TEST_SUMMARY() != 0 ? 1 : 0;
}
