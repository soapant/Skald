#ifndef SETTINGS_REGISTRY_H
#define SETTINGS_REGISTRY_H

#include <stdbool.h>
#include <stddef.h>
#include "core/types/skapi_public_types.h"

SettingsEntry *settings_entry_add(const SettingsEntrySpec *spec);
int settings_entry_add_checkbox(SettingsEntry *entry,
                                const SettingsCheckbox *spec);
int settings_entry_add_button(SettingsEntry *entry, const SettingsButton *spec);
int settings_entry_add_slider(SettingsEntry *entry, const SettingsSlider *spec);
int settings_entry_add_dropdown(SettingsEntry *entry,
                                const SettingsDropdown *spec);
SettingsEditboxGroup settings_entry_add_editbox(SettingsEntry *entry,
                                                const SettingsEditbox *spec);
const char *settings_editbox_get(SettingsEditboxGroup group, const char *name);
bool settings_editbox_set(SettingsEditboxGroup group, const char *name,
                          const char *value);
int settings_editbox_right_offset(int pane_w, int width);
int settings_entry_count(void);
void settings_scroll_to_block(const char *entry_name, int block_index);
const SettingsEntrySpec *settings_entry_at(int index);

void settings_config_sync(const char *key, const char *value);
void settings_config_set_notify(void (*notify)(const char *key,
                                               const char *value));
void settings_registry_purge_owner(const char *path_a, const char *path_b);
bool settings_focus_ctx_has(const char *name);
void settings_dispatch_widget_click(void);
void settings_dispatch_slider_change(float value);
void settings_dispatch_focus_click(void);
void settings_dispatch_focus_change(float value);

#endif
