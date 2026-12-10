#include "core/skapi.h"
#include <stdio.h>
#include <string.h>

#define SETTINGS_SIDEBAR_W 170
#define SETTINGS_EB_X 0
#define SETTINGS_EB_Y 12
#define SETTINGS_EB_H 34
#define SETTINGS_SEP_Y (SETTINGS_EB_Y + SETTINGS_EB_H + 8)
#define SETTINGS_LIST_Y (SETTINGS_SEP_Y + 6)
#define SETTINGS_ROW_H 38
#define SETTINGS_MAX_NAMES 96

static const char *settings_names[SETTINGS_MAX_NAMES];
static int settings_name_count = 0;

static void settings_collect_names(void) {
  int n = sk_settings_entry_count();
  int c = 0;
  for (int i = 0; i < n && c < SETTINGS_MAX_NAMES; i++) {
    const SkSettingsEntrySpec *e = sk_settings_entry_at(i);
    if (e && e->name && e->name[0])
      settings_names[c++] = e->name;
  }
  settings_name_count = c;
}

static const SkSettingsEntrySpec *settings_entry_by_name(const char *name) {
  if (!name || !name[0])
    return NULL;
  int n = sk_settings_entry_count();
  for (int i = 0; i < n; i++) {
    const SkSettingsEntrySpec *e = sk_settings_entry_at(i);
    if (e && e->name && strcmp(e->name, name) == 0)
      return e;
  }
  return NULL;
}

static void settings_refresh(PromptState *state) {
  settings_collect_names();
  const char *filter =
      (state && state->default_eb) ? state->default_eb->filter : "";
  sk_listbox_populate(.lb = state->lb, .filter = filter,
                      .items = settings_names, .count = settings_name_count);
}

static bool settings_enter(PromptState *state) { return true; }

static bool settings_ctrl_enter(PromptState *state) { return false; }

static void settings_list(PromptState *state) {
  if (!sk_listbox_begin(.lb = state->lb, .x = SETTINGS_EB_X,
                        .y = SETTINGS_LIST_Y, .w = SETTINGS_SIDEBAR_W,
                        .h = state->height - SETTINGS_LIST_Y - 4))
    return;
  SkListItemCtx ctx;
  while (sk_listbox_next(&ctx)) {
    const SkSettingsEntrySpec *entry = settings_entry_by_name(ctx.text);
    int row_y = ctx.y;

    int text_x = ctx.x + 10;
    if (EnableIcons && entry && entry->icon && entry->icon[0]) {
      sk_image_draw(.path = entry->icon, .x = ctx.x + 10, .y = ctx.y + 6,
                    .w = 18, .h = 18);
      text_x = ctx.x + 36;
    }
    sk_text_draw(.text = ctx.text, .x = text_x, .y = row_y + 3, .align = "LEFT",
                 .color = COLOR_TEXT, .font_size = 15);
  }
  sk_listbox_end();
}

static void settings_render(PromptState *state) {
  sk_rect_draw(.w = SETTINGS_SIDEBAR_W, .h = state->height,
               .color = sk_color_lerp(COLOR_BG, SK_BLACK, 0.82f),
               .filled = true, .rounded = false);

  sk_editbox_place(.x = SETTINGS_EB_X, .y = SETTINGS_EB_Y,
                   .w = SETTINGS_SIDEBAR_W, .h = SETTINGS_EB_H, .font_size = 16,
                   .placeholder = "Search settings", .caret_h = 20);

  sk_line_draw(.x1 = SETTINGS_EB_X, .y1 = SETTINGS_SEP_Y,
               .x2 = SETTINGS_EB_X + SETTINGS_SIDEBAR_W - 2,
               .y2 = SETTINGS_SEP_Y, .color = COLOR_BORDER);

  sk_line_draw(.x1 = SETTINGS_SIDEBAR_W, .x2 = SETTINGS_SIDEBAR_W,
               .y2 = state->height, .color = COLOR_BORDER);

  settings_list(state);

  if (state->lb && state->lb->selected_index >= 0 &&
      state->lb->selected_index < state->lb->item_count) {
    const SkSettingsEntrySpec *entry =
        settings_entry_by_name(state->lb->selected_text);
    if (entry && entry->render) {
      SkPos saved = sk_draw_offset_get();
      sk_draw_offset_set(SK_POS(SETTINGS_SIDEBAR_W + 8, 8));
      entry->render((SkSettingsEntry *)entry, entry->ud);
      sk_draw_offset_set(saved);
    }
  }
}

static void trigger_settings(void) {
  sk_prompt(.title = "Settings", .refresh = settings_refresh,
            .enter = settings_enter, .ctrl_enter = settings_ctrl_enter,
            .render = settings_render, .no_separators = true, .w = 900,
            .h = 640);
}

static void cfg_commit(void) { sk_config_commit(); }

#define DEFINE_CFG_BOOL(cfg_name, cfg_desc)                                    \
  static void cfg_##cfg_name##_click(void) {                                   \
    char key[256];                                                             \
    snprintf(key, sizeof(key), "Config.%s", #cfg_name);                        \
    if (sk_config_setting_has(key)) {                                          \
      cfg_name = sk_config_setting_get_bool(key);                              \
      cfg_commit();                                                            \
    }                                                                          \
  }                                                                            \
  static void cfg_add_##cfg_name(SkSettingsEntry *entry) {                     \
    sk_settings_entry_add_checkbox(entry, .title = #cfg_name, .sub = cfg_desc, \
                                   .initial = cfg_name,                        \
                                   .on_click = cfg_##cfg_name##_click);        \
  }

#define DEFINE_CFG_INT(cfg_name, cfg_desc)                                     \
  static char cfg_buf_##cfg_name[64];                                          \
  static void cfg_##cfg_name##_change(const char *field, const char *value) {  \
    (void)field;                                                               \
    int parsed = cfg_name;                                                     \
    if (sk_string_parse_int(value, &parsed))                                   \
      cfg_name = parsed;                                                       \
    cfg_commit();                                                              \
  }                                                                            \
  static void cfg_add_##cfg_name(SkSettingsEntry *entry) {                     \
    snprintf(cfg_buf_##cfg_name, sizeof(cfg_buf_##cfg_name), "%d", cfg_name);  \
    SkSettingsEditboxField fields[] = {                                        \
        {.name = #cfg_name,                                                    \
         .label = "",                                                          \
         .buffer = cfg_buf_##cfg_name,                                         \
         .buffer_size = sizeof(cfg_buf_##cfg_name)}};                          \
    sk_settings_entry_add_editbox(entry, .title = #cfg_name, .sub = cfg_desc,  \
                                  .fields = fields, .field_count = 1,          \
                                  .on_change = cfg_##cfg_name##_change);       \
  }

#define DEFINE_CFG_FLOAT(cfg_name, cfg_desc)                                   \
  static char cfg_buf_##cfg_name[64];                                          \
  static void cfg_##cfg_name##_change(const char *field, const char *value) {  \
    (void)field;                                                               \
    float parsed = cfg_name;                                                   \
    if (sk_string_parse_float(value, &parsed))                                 \
      cfg_name = parsed;                                                       \
    cfg_commit();                                                              \
  }                                                                            \
  static void cfg_add_##cfg_name(SkSettingsEntry *entry) {                     \
    snprintf(cfg_buf_##cfg_name, sizeof(cfg_buf_##cfg_name), "%.0f",           \
             (double)cfg_name);                                                \
    SkSettingsEditboxField fields[] = {                                        \
        {.name = #cfg_name,                                                    \
         .label = "",                                                          \
         .buffer = cfg_buf_##cfg_name,                                         \
         .buffer_size = sizeof(cfg_buf_##cfg_name)}};                          \
    sk_settings_entry_add_editbox(entry, .title = #cfg_name, .sub = cfg_desc,  \
                                  .fields = fields, .field_count = 1,          \
                                  .on_change = cfg_##cfg_name##_change);       \
  }

#define DEFINE_CFG_STRING(cfg_name, cfg_desc)                                  \
  static char cfg_buf_##cfg_name[512];                                         \
  static void cfg_##cfg_name##_change(const char *field, const char *value) {  \
    (void)field;                                                               \
    cfg_name = cfg_buf_##cfg_name;                                             \
    cfg_commit();                                                              \
  }                                                                            \
  static void cfg_add_##cfg_name(SkSettingsEntry *entry) {                     \
    snprintf(cfg_buf_##cfg_name, sizeof(cfg_buf_##cfg_name), "%s",             \
             cfg_name ? cfg_name : "");                                        \
    SkSettingsEditboxField fields[] = {                                        \
        {.name = #cfg_name,                                                    \
         .label = "",                                                          \
         .buffer = cfg_buf_##cfg_name,                                         \
         .buffer_size = sizeof(cfg_buf_##cfg_name)}};                          \
    sk_settings_entry_add_editbox(entry, .title = #cfg_name, .sub = cfg_desc,  \
                                  .fields = fields, .field_count = 1,          \
                                  .on_change = cfg_##cfg_name##_change);       \
  }

DEFINE_CFG_BOOL(Tray, "Show the skald tray icon.")
DEFINE_CFG_BOOL(RememberLastIndex, "Remember the last selected item.")
DEFINE_CFG_BOOL(MessageAfterEachHotkey, "Show a message after each hotkey.")
DEFINE_CFG_INT(TimeOutForMessages,
               "How long messages stay visible, in seconds.")
DEFINE_CFG_INT(HotkeyRepeatDelayMs,
               "Delay before held hotkeys repeat, in milliseconds.")
DEFINE_CFG_BOOL(DebugMode, "Enable verbose debug output.")
DEFINE_CFG_BOOL(CompactMode, "Start the command center compact until you type.")
DEFINE_CFG_BOOL(RoundedCorners, "Use rounded prompt corners.")
DEFINE_CFG_INT(CornerRadius, "Radius used for rounded corners.")
DEFINE_CFG_INT(MessageScreenGap, "Gap between messages and the screen edge.")
DEFINE_CFG_FLOAT(WindowOpacity, "Prompt opacity from 0 to 255.")
DEFINE_CFG_STRING(UsedFont, "Font family used by the UI.")
DEFINE_CFG_INT(FontSize, "Base UI font size.")
DEFINE_CFG_INT(IconSize, "Base icon size.")
DEFINE_CFG_BOOL(EnableIcons, "Draw icons in lists.")
DEFINE_CFG_INT(WidgetGap, "Spacing between widgets.")
DEFINE_CFG_INT(PromptW, "Prompt width.")
DEFINE_CFG_INT(PromptH, "Prompt height.")
DEFINE_CFG_INT(PromptX, "Prompt X position; -1 centers.")
DEFINE_CFG_INT(PromptY, "Prompt Y position; -1 centers.")
DEFINE_CFG_STRING(UsedTerminal, "Terminal emulator used for commands.")
DEFINE_CFG_STRING(UsedShell, "Shell used for commands.")
DEFINE_CFG_STRING(UsedBrowser, "Preferred web browser.")
DEFINE_CFG_STRING(UsedSearchEngine, "Search engine used for web searches.")
DEFINE_CFG_STRING(FeaturePath, "Directory containing feature modules.")
DEFINE_CFG_STRING(IconPath, "Default icon asset path.")
DEFINE_CFG_STRING(ControlHotkey, "Hotkey that opens the main prompt.")
DEFINE_CFG_STRING(SettingsHotkey, "Hotkey that opens settings.")
DEFINE_CFG_STRING(ReloadFeaturesHotkey, "Hotkey that reloads features.")
DEFINE_CFG_STRING(ActionsHotkey, "Hotkey that opens actions.")
DEFINE_CFG_STRING(RegHotkey, "Hotkey for registering hotkeys.")
DEFINE_CFG_STRING(RegAliasHotkey, "Hotkey for registering aliases.")
DEFINE_CFG_STRING(BackgroundImage, "Background image path.")
DEFINE_CFG_BOOL(MessagesEnabled, "Enable popup messages.")
DEFINE_CFG_BOOL(EnableAutoPairing, "Automatically pair ' with ' ( with ) etc.")
DEFINE_CFG_BOOL(EnableBorders, "Draw prompt borders.")
DEFINE_CFG_BOOL(WindowTitleText, "Show prompt title text.")
DEFINE_CFG_BOOL(CloseOnLossOfFocus, "Close active prompt when focus is lost.")
DEFINE_CFG_BOOL(AllowWindowOverride, "Allows prompts to replace one another")
DEFINE_CFG_BOOL(AllowMultiplePromptWindows,
                "Allows multiple prompt windows to be open at once")

#define CFG_THEME_MAX 64

static int cfg_theme_options(const char ***out_options) {
  static const char *options[CFG_THEME_MAX];
  int count = sk_theme_count();
  if (count > CFG_THEME_MAX)
    count = CFG_THEME_MAX;
  for (int i = 0; i < count; i++) {
    const char *name = sk_theme_name_at(i);
    options[i] = name ? name : "";
  }
  *out_options = options;
  return count;
}

static void cfg_theme_select(const char *option, int index) {
  (void)index;
  if (option && sk_theme_set(option))
    sk_refresh();
}

static void cfg_add_Theme(SkSettingsEntry *entry) {
  int initial = 0;
  int count = sk_theme_count();
  for (int i = 0; i < count; i++) {
    const char *name = sk_theme_name_at(i);
    if (name && Theme && strcmp(name, Theme) == 0) {
      initial = i;
      break;
    }
  }
  sk_settings_entry_add_dropdown(
      entry, .title = "Theme", .sub = "Active UI theme.",
      .refresh_options = cfg_theme_options, .initial = initial,
      .on_select = cfg_theme_select);
}

static void cfg_add_all(void) {
  SkSettingsEntry *entry =
      sk_settings_entry_add_spec(.name = "Config", .icon = "/settings.png",
                                 .desc =
                                     "Values stored in config/config.toml.");
  cfg_add_Tray(entry);
  cfg_add_RememberLastIndex(entry);
  cfg_add_MessageAfterEachHotkey(entry);
  cfg_add_TimeOutForMessages(entry);
  cfg_add_HotkeyRepeatDelayMs(entry);
  cfg_add_DebugMode(entry);
  cfg_add_CompactMode(entry);
  cfg_add_RoundedCorners(entry);
  cfg_add_CornerRadius(entry);
  cfg_add_MessageScreenGap(entry);
  cfg_add_WindowOpacity(entry);
  cfg_add_UsedFont(entry);
  cfg_add_FontSize(entry);
  cfg_add_IconSize(entry);
  cfg_add_EnableIcons(entry);
  cfg_add_WidgetGap(entry);
  cfg_add_PromptW(entry);
  cfg_add_PromptH(entry);
  cfg_add_PromptX(entry);
  cfg_add_PromptY(entry);
  cfg_add_UsedTerminal(entry);
  cfg_add_UsedShell(entry);
  cfg_add_UsedBrowser(entry);
  cfg_add_UsedSearchEngine(entry);
  cfg_add_FeaturePath(entry);
  cfg_add_IconPath(entry);
  cfg_add_ControlHotkey(entry);
  cfg_add_SettingsHotkey(entry);
  cfg_add_ReloadFeaturesHotkey(entry);
  cfg_add_ActionsHotkey(entry);
  cfg_add_RegHotkey(entry);
  cfg_add_RegAliasHotkey(entry);
  cfg_add_Theme(entry);
  cfg_add_BackgroundImage(entry);
  cfg_add_MessagesEnabled(entry);
  cfg_add_EnableAutoPairing(entry);
  cfg_add_EnableBorders(entry);
  cfg_add_WindowTitleText(entry);
  cfg_add_CloseOnLossOfFocus(entry);
  cfg_add_AllowWindowOverride(entry);
  cfg_add_AllowMultiplePromptWindows(entry);
}

SKALD_FEATURE_INIT {
  sk_hotkey_register(.hotkey = (char *)SettingsHotkey, .cb = trigger_settings);

  sk_feature_add(.display_name = "Settings", .on_action = trigger_settings,
                 .icon = "/settings.png");
  cfg_add_all();

  static char ql_name[128];

  static char ql_url[512];
  SkSettingsEditboxField fields[] = {
      {.name = "quicklink_name",
       .label = "Name:",
       .buffer = ql_name,
       .buffer_size = sizeof(ql_name),
       .width = 100},
      {.name = "quicklink_url",
       .label = "Url:",
       .buffer = ql_url,
       .buffer_size = sizeof(ql_url),
       .width = 280},
  };

  SkSettingsEntry *ql =
      sk_settings_entry_add_spec(.name = "Quicklinks",
                                 .icon = "/quicklinks.png",
                                 .desc =
                                     "Add Quicklinks for your most commonly "
                                     "opened websites.");

  sk_settings_entry_add_editbox(ql, .title = "Add Quicklink",
                                .sub = "Add a quicklink to appear in cc",
                                .fields = fields, .field_count = 2);

  sk_settings_entry_add_spec(.name = "Snippets", .icon = "/snippets.png",

                             .desc = "Coming soon.");
  sk_settings_entry_add_spec(.name = "Hotkeys", .icon = "/hotkeys.png",
                             .desc = "Edit registered hotkeys.");
  sk_settings_entry_add_spec(.name = "Remaps", .icon = "/remaps.png",
                             .desc = "Coming soon.");
}
