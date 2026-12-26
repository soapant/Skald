#ifndef SKAPI_PUBLIC_TYPES_H
#define SKAPI_PUBLIC_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "core/types/color.h"
#include "core/types/keys.h"
#include "core/types/file.h"
#include "core/types/window.h"

typedef struct PromptState PromptState;
typedef struct Widget Widget;
typedef struct SettingsEntry SettingsEntry;
typedef struct SearchIndex SearchIndex;

typedef struct {
  int w;
  int h;
  unsigned char *pixels;
  void *platform;
} ImageBuffer;

typedef struct {
  const char *name;
  const char *key;
  const char *default_hotkey;
  void (*cb)(void);
  void (*cb_ud)(void *);
  bool (*should_swallow)(void);
  const char *whitelist[16];
  const char *blacklist[16];
  void *ud;
} ConfigHotkeyRegister;

typedef struct {
  int x;
  int y;
} Pos;

typedef struct {
  int edit_cursor_width;
  int edit_cursor_height;
  int editbox_padding;
  int listbox_padding;
  int listbox_item_height;
} Metrics;

typedef void (*RenderCallback)(PromptState *state);
typedef void (*RefreshCallback)(PromptState *state);
typedef bool (*EnterCallback)(PromptState *state);
typedef bool (*CtrlEnterCallback)(PromptState *state);
typedef bool (*ShiftEnterCallback)(PromptState *state);
typedef bool (*CtrlShiftEnterCallback)(PromptState *state);
typedef bool (*CtrlAltEnterCallback)(PromptState *state);
typedef bool (*ShiftAltEnterCallback)(PromptState *state);
typedef void (*EditCallback)(PromptState *state);
typedef void (*FilterCallback)(const char *item, const char *filter);

typedef struct {
  const char *title;
  const char **items;
  RefreshCallback refresh;
  EnterCallback enter;
  CtrlEnterCallback ctrl_enter;
  ShiftEnterCallback shift_enter;
  CtrlShiftEnterCallback ctrl_shift_enter;
  CtrlAltEnterCallback ctrl_alt_enter;
  ShiftAltEnterCallback shift_alt_enter;
  RenderCallback render;
  EditCallback edit;
  FilterCallback filter;
  void (*help)(void);
  void (*on_close)(void);
  void *render_data;
  int fps;
  bool auto_scale;
  bool no_bg;
  bool password_mode;
  ColorRef bg_color;
  int w;
  int h;
  int x;
  int y;
  bool subwindow;
  bool no_separators;
  bool anchor_y_to_prompt_h;
  bool rounded;
  int radius;
} PromptSpec;

typedef struct {
  const char *initial_text;
  const char *placeholder;
  const char *title;
  bool password_mode;
  int x;
  int y;
  int w;
  int h;
} PopupSpec;

typedef enum {
  EVENT_PROMPT_OPEN,
  EVENT_PROMPT_CLOSE,
  EVENT_COUNT,
} Event;

typedef enum {
  AUTO = 0,
  TOP_LEFT,
  TOP_CENTER,
  TOP_RIGHT,
  LEFT,
  CENTER,
  RIGHT,
  BOTTOM_LEFT,
  BOTTOM_CENTER,
  BOTTOM_RIGHT,
  TOP_LEFT_RELATIVE,
  TOP_CENTER_RELATIVE,
  TOP_RIGHT_RELATIVE,
  LEFT_RELATIVE,
  CENTER_RELATIVE,
  RIGHT_RELATIVE,
  BOTTOM_LEFT_RELATIVE,
  BOTTOM_CENTER_RELATIVE,
  BOTTOM_RIGHT_RELATIVE,
  FREE
} MessageSlot;

#define MSG_PROMPT_GAP_DEFAULT 300
#define MSG_TIMEOUT_INDEFINITE 6969.0
#define MsgTimeoutIsIndefinite(t) ((t) == MSG_TIMEOUT_INDEFINITE || (t) <= 0.0)

typedef int (*TextWrapMeasureFn)(void *ctx, const char *text, int len);

typedef struct {
  const char *text;
  ColorRef color;
} TextSegment;

typedef struct {
  char **items;
  size_t count;
} StringList;

typedef enum {
  CLIPBOARD_TEXT,
  CLIPBOARD_IMAGE,
} ClipboardType;

typedef struct {
  ClipboardType type;
  uint64_t timestamp;
  char *text;
  char *image_path;
} ClipboardEntry;

typedef struct {
  ClipboardEntry *entries;
  size_t count;
  size_t capacity;
} ClipboardHistory;

typedef enum {
  SEARCH_KIND_TEXT = 0,
  SEARCH_KIND_BUTTON,
  SEARCH_KIND_CHECKBOX,
  SEARCH_KIND_SLIDER,
  SEARCH_KIND_EDITBOX,
  SEARCH_KIND_DROPDOWN,
  SEARCH_KIND_CUSTOM
} SearchKind;

typedef struct {
  int source_id;
  SearchKind kind;
  char text[256];
  char context[128];
  char widget_name[128];
  int score;
} SearchHit;

typedef void (*SearchRenderFn)(void *ud);
typedef void (*SearchActivateFn)(void *ud, int source_id, SearchKind kind,
                                 const char *widget_name);

typedef enum {
  WIDGET_SLOT_TOP_LEFT,
  WIDGET_SLOT_TOP_RIGHT,
  WIDGET_SLOT_BOTTOM_LEFT,
  WIDGET_SLOT_BOTTOM_RIGHT,
  WIDGET_SLOT_COUNT,
  WIDGET_FREE = 99,
  WIDGET_MAX_MONITORS = 16
} WidgetSlot;

typedef struct {
  int vk;
  int mods;
  bool down;
  bool repeat;
} WidgetKey;

typedef struct WidgetState WidgetState;
typedef void (*WidgetRenderFn)(WidgetState *state);

typedef struct {
  const char *name;
  int w;
  int h;
  int slot;
  int order;
  int gap;
  int pad;
  int fps;
  ColorRef color;
  bool no_bg;
  bool capture_keys;
  void (*on_click)(void);
  void (*on_hover)(void);
  WidgetRenderFn render;
  int x;
  int y;
  int monitor;
  const char *monitor_name;
} WidgetSpec;

typedef struct WidgetState {
  int width;
  int height;
  unsigned long frame;
  double elapsed;
  bool hovered;
  Widget *widget;
} WidgetState;

#define PLACE_CHECKBOX 0
#define PLACE_BUTTON 1

typedef struct {
  DrawRect rect;
  const char *name;
  int kind;
  bool hovered;
  bool checked;
  bool clicked;
  const char *image;
} PlaceState;

typedef struct {
  const char *name;
  char *text;
  int font_size;
  int x;
  int y;
  int w;
  int h;
  bool checked;
  bool button;
  bool checkbox;
  bool hovered;
  bool was_down;
  bool clicked;
  bool focused;
  int thickness;
  int radius;
  bool rounded;
  const char *image;
  ColorRef text_color;
  ColorRef hovered_color;
  ColorRef clicked_color;
  ColorRef bg_color;
  bool border;
  bool no_bg;
  void (*on_click)(void);
  void (*on_hover)(void);
  void (*render)(PlaceState state);
} Checkbox;

#define SLIDER_HORIZONTAL 0
#define SLIDER_VERTICAL 1

typedef struct {
  DrawRect rect;
  const char *name;
  int orientation;
  bool hovered;
  bool dragging;
  bool clicked;
  float value;
  float fraction;
} SliderState;

typedef struct {
  const char *name;
  int x;
  int y;
  int w;
  int h;
  int orientation;
  float min_value;
  float max_value;
  float step;
  float value;
  int thickness;
  ColorRef fill_color;
  ColorRef thumb_color;
  ColorRef bg_color;
  ColorRef hovered_color;
  ColorRef clicked_color;
  bool border;
  bool no_bg;
  bool hovered;
  bool dragging;
  bool clicked;
  bool was_down;
  bool focused;
  void (*on_input)(float value);
  void (*on_change)(float value);
  void (*on_hover)(void);
  void (*render)(SliderState state);
} Slider;

typedef struct {
  const char *display_name;
  const char *internal_name;
  bool (*on_enter)(void);
  bool (*on_ctrl_enter)(void);
  bool (*on_shift_enter)(void);
  bool (*on_ctrl_shift_enter)(void);
  bool (*on_ctrl_alt_enter)(void);
  bool (*on_shift_alt_enter)(void);
  bool (*on_tab)(void);
  void (*on_action)(void);
  const char *icon;
  const char *type;
} CcEntrySpec;

typedef struct {
  const char *name;
  const char *icon;
  const char *desc;
  const char *owner;
  void (*render)(SettingsEntry *entry, void *ud);
  void *ud;
} SettingsEntrySpec;

typedef void (*SettingsEditboxChangeFn)(const char *name, const char *value);

typedef enum {
  SETTINGS_EDITBOX_STRING = 0,
  SETTINGS_EDITBOX_INT,
  SETTINGS_EDITBOX_FLOAT
} SettingsEditboxType;

typedef struct {
  const char *name;
  const char *label;
  char *buffer;
  size_t buffer_size;
  int width;
  const char *key;
  const char *default_value;
  SettingsEditboxType type;
  float min_value;
  float max_value;
} SettingsEditboxField;

typedef struct {
  const char *title;
  const char *sub;
  const SettingsEditboxField *fields;
  int field_count;
  int x_offset;
  SettingsEditboxChangeFn on_change;
} SettingsEditbox;

typedef struct {
  int entry;
  int block;
} SettingsEditboxGroup;

#define SETTINGS_EDITBOX_INVALID ((SettingsEditboxGroup){-1, -1})
#define SETTINGS_EDITBOX_X_OFFSET_AUTO (-1)
#define SETTINGS_EDITBOX_X_OFFSET_DEFAULT SETTINGS_EDITBOX_X_OFFSET_AUTO

typedef int (*SettingsDropdownOptionsFn)(const char ***out_options);
typedef void (*SettingsDropdownSelectFn)(const char *option, int index);

typedef struct {
  const char *key;
  const char *title;
  const char *sub;
  SettingsDropdownOptionsFn refresh_options;
  int initial;
  SettingsDropdownSelectFn on_select;
  void (*on_hover)(void);
} SettingsDropdown;

typedef struct {
  const char *key;
  const char *title;
  const char *sub;
  bool initial;
  void (*on_click)(void);
  void (*on_hover)(void);
} SettingsCheckbox;

typedef struct {
  const char *key;
  const char *title;
  const char *sub;
  const char *label;
  void (*on_click)(void);
  void (*on_hover)(void);
} SettingsButton;

typedef struct {
  const char *key;
  const char *title;
  const char *sub;
  float min_value;
  float max_value;
  float initial;
  void (*on_change)(void);
  void (*on_hover)(void);
} SettingsSlider;

#endif
