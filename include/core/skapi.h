#ifndef SKAPI_H
#define SKAPI_H

#include <stdbool.h>
#include <stddef.h>
#include "core/types.h"
#include "core/window_manager.h"
#include "platform/widget.h"
#include "core/widget_registry.h"
#include "core/types/prompt.h"
#include "core/types/skapi_types.h"
#include "core/checkbox.h"
#include "core/slider.h"
#include "core/settings_registry.h"
#include "helpers/helpers_text.h"
#include "helpers/helpers_ui.h"
#include "core/skapi_input.h"
#include "core/clipboard_history.h"
#include "core/cc_registry.h"
#include "core/search_index.h"
#include "deps/sqlite3.h"

typedef StringList SkStringList;
typedef HotkeyKey SkKey;
typedef WindowHandle SkWindowHandle;
typedef struct PlatformWidget PlatformWidget;
typedef ImageBuffer SkImage;
typedef RgbColor SkColor;
typedef Metrics SkMetrics;
typedef Event SkEvent;
typedef Widget SkWidget;
typedef WidgetSpec SkWidgetSpec;
typedef WidgetKey SkWidgetKey;
typedef WidgetState SkWidgetState;
typedef WidgetRenderFn SkWidgetRenderFn;
typedef ConfigHotkeyRegister SkConfigHotkeyRegister;
typedef DrawRect SkRect;
typedef DrawTriangle SkTriangle;
typedef Line SkLine;
typedef Circle SkCircle;
typedef Pos SkPos;
typedef List SkList;
typedef WindowList SkWindowList;
typedef Checkbox SkCheckbox;
typedef Slider SkSlider;
typedef SettingsEntrySpec SkSettingsEntrySpec;
typedef PlaceState SkPlaceState;
typedef ClipboardEntry SkClipboardEntry;
typedef SearchKind SkSearchKind;
typedef SearchHit SkSearchHit;
typedef SearchIndex SkSearchIndex;
typedef SearchRenderFn SkSearchRenderFn;
typedef SearchActivateFn SkSearchActivateFn;
typedef ClipboardHistory SkClipboardHistory;
typedef PromptSpec SkPromptSpec;
typedef void *SkLibrary;
typedef void *SkThread;
typedef void *SkMutex;
typedef ListOfFiles SkListOfFiles;
typedef CcEntrySpec SkCcEntrySpec;
typedef SettingsEntry SkSettingsEntry;
typedef SettingsCheckbox SkSettingsCheckbox;
typedef SettingsButton SkSettingsButton;
typedef SettingsSlider SkSettingsSlider;
typedef SettingsDropdown SkSettingsDropdown;
typedef SettingsEditboxChangeFn SkSettingsEditboxChangeFn;
typedef SettingsEditboxType SkSettingsEditboxType;
typedef SettingsEditboxField SkSettingsEditboxField;
typedef SettingsEditbox SkSettingsEditbox;
typedef SettingsEditboxGroup SkSettingsEditboxGroup;

typedef struct {
  int w;
  int h;
} SkSize;

typedef struct {
  int ascent;
  int descent;
  int leading;
  int line_height;
} SkTextMetrics;

typedef void (*SkHttpCallback)(const char *body, bool ok, void *userdata);

typedef struct {
  const char *name;
  void (*callback)(void);
  const char *icon;
} SkFeature;

typedef struct {
  SkFeature *items;
  size_t count;
} SkFeatureList;

typedef struct {
  int index;
  char name[128];
  int x, y, w, h;
  bool is_primary;
} SkMonitorInfo;

typedef struct {
  SkWidget **widgets;
  size_t count;
} SkWidgetList;

typedef struct SkAudio SkAudio;

typedef struct {
  const char *dir_path;
  char **allowed_extensions;
  char **names_to_ignore;
  bool strip_extension;
  int max_depth;
} SkDirScanSpec;

typedef struct {
  ListBox *lb;
  const char *filter;
  const char **items;
  int count;
  bool (*filter_match)(const char *item, const char *filter);
  int (*item_rank)(int item_index);
  bool (*item_selectable)(int item_index);
} SkPopulateListbox;

typedef struct {
  const char *initial_text;
  int x;
  int y;
  int w;
  int h;
  ListBox *lb;
  int *out_index;
} SkEditPopupSpec;

typedef struct {
  const char *message;
  MessageSlot slot;
  int x;
  int y;
  int w;
  int h;
  int mw;
  int mh;
  double timeout;
  int prompt_gap;
  ColorRef color_text;
  const char *hover_key;
  void (*render)(void *ud);
  void *render_data;
  int fps;
  bool no_bg;
  ColorRef color_bg;
  const char *name;
  bool close_on_keypress;
  bool rounded;
  int radius;
} SkMessageSpec;

typedef struct {
  void (*render)(void *ud);
  void *render_data;
  int w;
  int h;
  unsigned long frame;
  SkTimer created_at;
  int pad;
} SkHoverPopupCtx;

typedef struct {
  const char *text;
  int x;
  int y;
  unsigned long color;
  FontHandle font;
  int font_size;
  const char *align;
  int pad;
  bool no_hscroll;
  float angle;
} SkTextSpec;

typedef struct {
  int x;
  int y;
  int w;
  int h;
  const char *text;
  unsigned long color;
  FontHandle font;
  int font_size;
} SkTextCenteredSpec;

typedef int (*SkWrapMeasureFn)(void *ctx, const char *text, int len);

typedef struct {
  int x;
  int y;
  int max_width;
  int line_height;
  const char *text;
  int font_size;
  SkPos *out_positions;
} SkMeasureSpec;

typedef struct {
  int x;
  int y;
  const char *text;
  int font_size;
  const char *align;
  int pad;
} SkTextBoundsSpec;

typedef struct {
  const char *path;
  SkImage image;
  int x;
  int y;
  int w;
  int h;
  float rotation;
  float scale;
  ColorRef tint;
  bool flip_x;
  bool flip_y;
} SkImageSpec;

typedef struct {
  const char *text;
  ColorRef color;
} SkTextSegment;

typedef struct {
  const SkTextSegment *segments;
  int count;
  int x;
  int y;
  unsigned long color;
  FontHandle font;
  int font_size;
  const char *align;
  int pad;
  bool no_hscroll;
  float angle;
} SkTextSegmentsSpec;

typedef struct {
  const char *text;
  const SkTextSegment *segments;
  int count;
  int x;
  int y;
  int w;
  int h;
  int max_width;
  int line_height;
  unsigned long color;
  FontHandle font;
  int font_size;
  const char *align;
  int pad;
  bool no_hscroll;
  float angle;
  bool measure_only;
} SkTextWrappedSpec;

typedef enum {
  SK_FOCUS_NONE = 0,
  SK_FOCUS_BUTTON,
  SK_FOCUS_CHECKBOX,
  SK_FOCUS_SLIDER,
  SK_FOCUS_LISTBOX,
  SK_FOCUS_EDITBOX,
  SK_FOCUS_CUSTOM
} SkFocusKind;

typedef enum {
  SK_FOCUS_LEFT = 0,
  SK_FOCUS_RIGHT,
  SK_FOCUS_UP,
  SK_FOCUS_DOWN
} SkFocusDir;

typedef struct {
  const char *name;
  int x, y, w, h;
  int content_w, content_h;
  int *off_x;
  int *off_y;
  int wheel_px;
} SkScrollSpec;

typedef struct {
  const char *name;
  int x, y, w, h;
  int *off_y;
  const char *text;
  unsigned long color;
  FontHandle font;
  int font_size;
  int line_height;
  int pad;
  int wheel_px;
  const char *align;
} SkScrollTextSpec;

typedef void *(*SkThreadFunc)(void *arg);

typedef struct {
  char *key;
  long value;
} SkHashMap;

typedef struct {
  int vk;
  int scancode;
  int mods;
  bool down;
  bool repeat;
  unsigned long long t_us;
} SkKeyEvent;

typedef struct {
  int button;
  int x;
  int y;
  int mods;
  bool down;
  bool repeat;
  unsigned long long t_us;
} SkMouseEvent;

typedef struct {
  int x;
  int y;
  int dx;
  int dy;
  int mods;
  unsigned long long t_us;
} SkScrollEvent;

typedef void (*SkConfigFn)(void *ud);

typedef struct {
  const char *name;
  const char *hotkey;
  SkConfigFn cb;
  void *ud;
} SkConfigHotkeySpec;

typedef struct {
  const char *hotkey;
  void (*cb)(void);
  void (*cb_ud)(void *);
  bool (*should_swallow)(void);
  const char *whitelist[16];
  const char *blacklist[16];
  bool swallow;
  void *ud;
} SkHotkeySpec;

typedef struct {
  const char *src;
  const char *dst;
  const char *whitelist[16];
  const char *blacklist[16];
} SkRemappingSpec;

typedef struct {
  const char *trigger;
  const char *text;
  void (*fn)(void);
  const char *whitelist[16];
  const char *blacklist[16];
} SkSnippetSpec;

typedef struct {
  SkSearchIndex *idx;
  const char *text;
  SkSearchKind kind;
  const char *widget_name;
  const char *value;
} SkSearchAddTextSpec;

typedef struct {
  const char *text;
  SkPos pos;
  int max_width;
  int line_height;
  SkWrapMeasureFn measure;
  void *ctx;
  SkPos *out;
  int maxout;
} SkTextWrapLayout;

typedef bool (*SkKeyInterceptorFn)(const PopupKeyEvent *key);

#define SK_POS(px, py) ((SkPos){.x = (px), .y = (py)})
#define SK_RECT(px, py, pw, ph)                                                \
  ((SkRect){.x = (px), .y = (py), .w = (pw), .h = (ph)})
#define SK_COLOR(cr, cg, cb) ((SkColor){.r = (cr), .g = (cg), .b = (cb)})
#define SK_SEARCH_TEXT SEARCH_KIND_TEXT
#define SK_SEARCH_BUTTON SEARCH_KIND_BUTTON
#define SK_SEARCH_CHECKBOX SEARCH_KIND_CHECKBOX
#define SK_SEARCH_SLIDER SEARCH_KIND_SLIDER
#define SK_SEARCH_EDITBOX SEARCH_KIND_EDITBOX
#define SK_SEARCH_DROPDOWN SEARCH_KIND_DROPDOWN
#define SK_SEARCH_CUSTOM SEARCH_KIND_CUSTOM
#define SK_DIR_WALK_UNLIMITED 0
#define sk_dir_scan(...) ski_dir_scan(&(SkDirScanSpec){__VA_ARGS__})
#define SK_STORE_NAME() ski_store_feature_name(__FILE__)
#define sk_store_set(value)                                                    \
  ski_store_set(SK_STORE_NAME(), SK_STORE_NAME(), (value))
#define sk_store_append(value)                                                 \
  ski_store_append(SK_STORE_NAME(), SK_STORE_NAME(), (value))
#define sk_store_get_all() ski_store_get_all(SK_STORE_NAME(), SK_STORE_NAME())
#define sk_store_get_last() ski_store_get_last(SK_STORE_NAME(), SK_STORE_NAME())
#define sk_store_replace_all(values, count)                                    \
  ski_store_replace_all(SK_STORE_NAME(), SK_STORE_NAME(), (values), (count))
#define sk_store_clear() ski_store_clear(SK_STORE_NAME(), SK_STORE_NAME())
#define sk_window_set_geometry(window, ...)                                    \
  ski_window_set_geometry(window, &(SkRect){__VA_ARGS__})
#define sk_listbox_populate(...)                                               \
  ski_listbox_populate(&(SkPopulateListbox){__VA_ARGS__})
#define sk_editbox_popup(...) ski_editbox_popup(&(SkEditPopupSpec){__VA_ARGS__})
#define sk_popup(...) ski_popup(&(PopupSpec){__VA_ARGS__})
#define sk_message(...) ski_message(&(SkMessageSpec){__VA_ARGS__})
#define sk_overlay(...) sk_message(__VA_ARGS__, .timeout = 10000000.0)
#define sk_overlay_dismiss(...) sk_message_dismiss(__VA_ARGS__)
#define sk_overlay_active(...) sk_message_active(__VA_ARGS__)
#define sk_prompt_sub(...) sk_prompt(__VA_ARGS__, .subwindow = true)
#define sk_prompt(...) ski_prompt(&(SkPromptSpec){__VA_ARGS__})
#define sk_text_measure_wrapped(...)                                           \
  ski_text_measure_wrapped(&(SkMeasureSpec){__VA_ARGS__})
#define sk_text_bounds(...) ski_text_bounds(&(SkTextBoundsSpec){__VA_ARGS__})
#define sk_text_draw_segments(...)                                             \
  ski_text_draw_segments(&(SkTextSegmentsSpec){__VA_ARGS__})
#define sk_text_draw_wrapped(...)                                              \
  ski_text_draw_wrapped(&(SkTextWrappedSpec){__VA_ARGS__})
#define sk_image_size(path) ski_image_size((path), NULL, NULL)
#define sk_button_place(...)                                                   \
  ski_checkbox_place(&(SkCheckbox){.border = true,                            \
                                   .rounded = true, __VA_ARGS__, .button = true})
#define sk_checkbox_place(...)                                                 \
  ski_checkbox_place(&(SkCheckbox){.border = true, .rounded = true,           \
                                   __VA_ARGS__, .checkbox = true})
#define sk_slider_place(...)                                                   \
  ski_slider_place(&(SkSlider){                                                \
      .border = true, __VA_ARGS__, .orientation = SLIDER_HORIZONTAL})
#define sk_vslider_place(...)                                                  \
  ski_slider_place(&(SkSlider){                                                \
      .border = true, __VA_ARGS__, .orientation = SLIDER_VERTICAL})
#define sk_text_draw(...)                                                      \
  ski_text_draw(&(SkTextSpec){.color = COLOR_AUTO, __VA_ARGS__})
#define sk_text_draw_centered(...)                                             \
  ski_text_draw_centered(&(SkTextCenteredSpec){__VA_ARGS__})
#define sk_image_draw(...) ski_image_draw(&(SkImageSpec){__VA_ARGS__})
#define sk_editbox_place(...) ski_editbox_place(&(SkEditSpec){__VA_ARGS__})
#define sk_editbox_place_wrapped(...)                                          \
  ski_editbox_place(&(SkEditSpec){.wrapped = true, __VA_ARGS__})
#define sk_listbox_place(...) ski_listbox_place(&(SkList){__VA_ARGS__})
#define sk_listbox_begin(...) ski_listbox_begin(&(SkList){__VA_ARGS__})
#define sk_widget(...) sk_widget_create(&(SkWidgetSpec){__VA_ARGS__})
#define sk_rect_draw(...)                                                      \
  ski_rect_draw(                                                               \
      &(DrawRect){.color = COLOR_AUTO, .border = EnableBorders, __VA_ARGS__})
#define sk_triangle_draw(...)                                                  \
  ski_triangle_draw(&(SkTriangle){                                             \
      .color = COLOR_AUTO, .border = EnableBorders, __VA_ARGS__})
#define sk_line_draw(...)                                                      \
  ski_line_draw(&(SkLine){.color = COLOR_AUTO, __VA_ARGS__})
#define sk_circle_draw(...)                                                    \
  ski_circle_draw(&(SkCircle){.color = COLOR_AUTO, __VA_ARGS__})
#define sk_scroll_area_begin(...)                                              \
  ski_scroll_area_begin(&(SkScrollSpec){__VA_ARGS__})
#define sk_text_draw_scrolled(...)                                             \
  ski_text_draw_scrolled(&(SkScrollTextSpec){__VA_ARGS__})
#define sk_cc_entry_add(...) ski_cc_entry_add(&(SkCcEntrySpec){__VA_ARGS__})
#define sk_feature_add(...) sk_cc_entry_add(.type = "Feature", __VA_ARGS__)
#define sk_settings_entry_add_spec(...)                                        \
  sk_settings_entry_add(&(SkSettingsEntrySpec){__VA_ARGS__})
#define SK_SETTINGS_EDITBOX_X_OFFSET_DEFAULT SETTINGS_EDITBOX_X_OFFSET_DEFAULT
#define SK_SETTINGS_EDITBOX_INVALID ((SkSettingsEditboxGroup){-1, -1})
#define SK_SETTINGS_EDITBOX_STRING SETTINGS_EDITBOX_STRING
#define SK_SETTINGS_EDITBOX_INT SETTINGS_EDITBOX_INT
#define SK_SETTINGS_EDITBOX_FLOAT SETTINGS_EDITBOX_FLOAT
#define sk_settings_entry_add_checkbox(entry, ...)                             \
  ski_settings_entry_add_checkbox(entry, &(SkSettingsCheckbox){__VA_ARGS__})
#define sk_settings_entry_add_button(entry, ...)                               \
  ski_settings_entry_add_button(entry, &(SkSettingsButton){__VA_ARGS__})
#define sk_settings_entry_add_slider(entry, ...)                               \
  ski_settings_entry_add_slider(entry, &(SkSettingsSlider){__VA_ARGS__})
#define sk_settings_entry_add_dropdown(entry, ...)                             \
  ski_settings_entry_add_dropdown(entry, &(SkSettingsDropdown){__VA_ARGS__})
#define sk_settings_entry_add_editbox(entry, ...)                              \
  ski_settings_entry_add_editbox(                                              \
      entry,                                                                   \
      &(SkSettingsEditbox){.x_offset = SK_SETTINGS_EDITBOX_X_OFFSET_DEFAULT,   \
                           __VA_ARGS__})
#define sk_config_hotkey_set(...)                                              \
  ski_config_hotkey_set(&(SkConfigHotkeySpec){__VA_ARGS__})
#define sk_dep_add(...) ski_feature_add_dep(__VA_ARGS__, __FILE__)
#define sk_hotkey_register(...)                                                \
  ski_hotkey_register(&(SkHotkeySpec){__VA_ARGS__})
#define sk_config_hotkey_register(...)                                         \
  ski_config_hotkey_register(&(SkConfigHotkeyRegister){__VA_ARGS__})
#define sk_remap_register(...)                                                 \
  ski_remap_register(&(SkRemappingSpec){__VA_ARGS__})
#define sk_snippet_register(...)                                               \
  ski_snippet_register(&(SkSnippetSpec){__VA_ARGS__})
#if defined(_WIN32)
#define SKALD_FEATURE_EXPORT __declspec(dllexport)
#else
#define SKALD_FEATURE_EXPORT __attribute__((visibility("default")))
#endif
#define SKALD_FEATURE_INIT                                                     \
  SKALD_FEATURE_EXPORT CONSTRUCTOR void skald_feature_init(void)
#define SKALD_FEATURE_SHUTDOWN                                                 \
  SKALD_FEATURE_EXPORT void skald_feature_shutdown(void)
#define sk_cap_register(key, fn) ski_cap_register((key), (void *)(fn))
#define SK_CAP_ABI_V1 1u
#define sk_cap_bind_abi(var, key, type, abi)                                   \
  static type var##_fn;                                                        \
  static unsigned var##_gen;                                                   \
  type var = NULL;                                                             \
  if (var##_gen != sk_cap_generation()) {                                      \
    sk_cap_bind_declare_abi((key), (abi), (void *)&var##_fn);                  \
    var##_fn = (type)sk_cap_resolve_abi((key), (abi));                         \
    var##_gen = sk_cap_generation();                                           \
  }                                                                            \
  var = var##_fn
#define sk_cap_bind(var, key, type)                                            \
  sk_cap_bind_abi(var, key, type, SK_CAP_ABI_V1)
#define SK_WHITE RGB(255, 255, 255)
#define SK_BLACK RGB(0, 0, 0)
#define SK_RED RGB(255, 0, 0)
#define SK_DARK_RED RGB(128, 0, 0)
#define SK_GREEN RGB(0, 255, 0)
#define SK_DARK_GREEN RGB(0, 128, 0)
#define SK_BLUE RGB(0, 0, 255)
#define SK_YELLOW RGB(255, 255, 0)
#define SK_CYAN RGB(0, 255, 255)
#define SK_MAGENTA RGB(255, 0, 255)
#define SK_ORANGE RGB(255, 165, 0)
#define SK_PURPLE RGB(128, 0, 128)
#define SK_PINK RGB(255, 192, 203)
#define SK_BROWN RGB(139, 69, 19)
#define SK_LIME RGB(50, 205, 50)
#define SK_TEAL RGB(0, 128, 128)
#define SK_NAVY RGB(0, 0, 128)
#define SK_MAROON RGB(128, 0, 0)
#define SK_OLIVE RGB(128, 128, 0)
#define SK_SILVER RGB(192, 192, 192)
#define SK_GOLD RGB(255, 215, 0)
#define SK_INDIGO RGB(75, 0, 130)
#define SK_VIOLET RGB(238, 130, 238)
#define SK_TURQUOISE RGB(64, 224, 208)
#define SK_SALMON RGB(250, 128, 114)
#define SK_CORAL RGB(255, 127, 80)
#define SK_CRIMSON RGB(220, 20, 60)
#define SK_CHOCOLATE RGB(210, 105, 30)
#define SK_GRAY RGB(50, 50, 50)
#define SK_LIGHT_GRAY RGB(211, 211, 211)
#define SK_DARK_GRAY RGB(14, 14, 14)
#define SK_EVENT_PROMPT_OPEN EVENT_PROMPT_OPEN
#define SK_EVENT_PROMPT_CLOSE EVENT_PROMPT_CLOSE
#define sk_prompt_resize(...) ski_prompt_resize(&(SkRect){__VA_ARGS__})
#define sk_search_add_text(...)                                                \
  ski_search_add_text(&(SkSearchAddTextSpec){__VA_ARGS__})

ColorRef sk_rgb(unsigned r, unsigned g, unsigned b);

ColorRef sk_hex(unsigned long h);

SkSearchIndex *sk_search_create(void);

void sk_search_destroy(SkSearchIndex *idx);

void sk_search_push_context(SkSearchIndex *idx, int source_id,
                            const char *context);

void sk_search_pop_context(SkSearchIndex *idx);

void ski_search_add_text(const SkSearchAddTextSpec *spec);

void sk_search_set_activate(SkSearchIndex *idx, SkSearchActivateFn activate,
                            void *ud);

void sk_search_reindex(SkSearchIndex *idx, SkSearchRenderFn render, void *ud);

int sk_search_query(SkSearchIndex *idx, const char *filter);

int sk_search_hit_count(const SkSearchIndex *idx);

const SkSearchHit *sk_search_hit_at(const SkSearchIndex *idx, int i);

void sk_search_activate(SkSearchIndex *idx, int hit_i);

bool sk_clipboard_copy(const char *text);

bool sk_clipboard_copy_file_path(const char *path);

bool sk_clipboard_paste(void);

bool sk_text_paste(const char *content);

char *sk_clipboard_last_text(void);

char *sk_clipboard_last_image(void);

bool sk_clipboard_sample(void);

size_t sk_clipboard_history_count(void);

const SkClipboardEntry *sk_clipboard_history_get(size_t index);

SkClipboardHistory sk_clipboard_history_get_all(void);

const SkClipboardEntry *sk_clipboard_entry_by_prefix(const char *prefix);

void sk_clipboard_history_clear(void);

SkNetStatus sk_net_status(void);

unsigned long long sk_net_rx_bytes(void);

unsigned long long sk_net_rx_bytes_over(double seconds);

ListOfFiles ski_dir_scan(const SkDirScanSpec *spec);

SkStringList sk_file_read_lines(const char *filepath);

void *sk_array_grow(void *arr, size_t elem_size, size_t add, size_t min_cap);

size_t sk_array_len(const void *arr);

void *sk_array_set_len(void *arr, size_t elem_size, size_t len);

void *sk_array_push(void *arr, size_t elem_size, const void *item);

void sk_array_free(void *arr);

char *sk_file_read_feature(const char *filepath);

char *sk_file_read_with_len(const char *path, size_t *out_len);

char *sk_file_read(const char *full_path);

bool sk_file_write(const char *path, const char *content);

bool sk_file_exists(const char *path);

bool sk_file_append_unique_line(const char *path, const char *line);

bool sk_file_remove_line(const char *path, const char *line);

bool sk_file_remove_line_containing(const char *path, const char *substr);

char *sk_desktop_file_parse(const char *path, bool *out_nodisplay);

char *sk_icon_path(const char *path);

bool sk_image_prewarm(const char *path);

bool sk_file_append_line(const char *filepath, const char *line);

bool sk_file_write_lines(const char *filepath, const char *lines[], int count);

bool sk_file_copy(const char *src, const char *dst);
bool sk_file_move(const char *src, const char *dst);
bool sk_file_rename(const char *src, const char *dst);
bool sk_file_remove(const char *path);
long long sk_file_size(const char *path);
long long sk_file_mtime(const char *path);
bool sk_file_has_extension(const char *path, const char *ext);
bool sk_file_is_hidden(const char *path);

const char *sk_platform(void);

const char *ski_store_feature_name(const char *source_file);

bool ski_store_set(const char *feature, const char *key, const char *value);

bool ski_store_append(const char *feature, const char *key, const char *value);

SkStringList ski_store_get_all(const char *feature, const char *key);

char *ski_store_get_last(const char *feature, const char *key);

bool ski_store_replace_all(const char *feature, const char *key,
                           const char *const *values, int count);

bool ski_store_clear(const char *feature, const char *key);

char *sk_file_write_temp(const char *name, const void *data, size_t len);

int sk_icon_size(const char *icon_path);

void sk_string_list_free(SkStringList *list);

void sk_file_list_free(ListOfFiles *list);

SkAudio *sk_audio_load(const char *path);
void sk_audio_unload(SkAudio *audio);
bool sk_audio_play(SkAudio *audio);
bool sk_audio_stop(SkAudio *audio);
bool sk_audio_pause(SkAudio *audio);
bool sk_audio_resume(SkAudio *audio);
bool sk_audio_toggle(SkAudio *audio);
bool sk_audio_is_playing(SkAudio *audio);
bool sk_audio_at_end(SkAudio *audio);
bool sk_audio_seek(SkAudio *audio, double seconds);
double sk_audio_cursor(SkAudio *audio);
double sk_audio_length(SkAudio *audio);
bool sk_audio_set_volume(SkAudio *audio, float volume);
float sk_audio_get_volume(SkAudio *audio);
bool sk_audio_set_pitch(SkAudio *audio, float pitch);
float sk_audio_get_pitch(SkAudio *audio);
bool sk_audio_set_pan(SkAudio *audio, float pan);
float sk_audio_get_pan(SkAudio *audio);
bool sk_audio_set_looping(SkAudio *audio, bool looping);
bool sk_audio_is_looping(SkAudio *audio);
bool sk_audio_play_file(const char *path);
bool sk_audio_set_master_volume(float volume);
float sk_audio_get_master_volume(void);
void sk_audio_shutdown(void);

bool sk_list_free(const char *list[], int count);

bool sk_window_list_free(SkWindowList *list);

char *sk_string_format_bytes(unsigned long long bytes);

char *sk_string_format(const char *fmt, ...);
#define SK_FORMAT(...) sk_string_format(__VA_ARGS__)

bool sk_process_launch(const char *path, const char *args);

bool sk_process_launch_as_admin(const char *path, const char *args);

bool sk_terminal_launch_at(const char *path, const char *args);

char *sk_terminal_run(const char *command);

char *sk_terminal_run_blocking(const char *command);

char *sk_terminal_run_and_open(const char *command);

char *sk_process_run_argv(const char *const argv[], const char *stdin_data,
                          int *out_status);

char *sk_which(const char *command);

bool sk_process_launch_detached(const char *command);

bool sk_process_terminate_by_name(const char *exe_name);

bool sk_process_running(const char *name);

SkFeatureList sk_feature_list(void);

void sk_feature_list_free(SkFeatureList *list);

SkStringList sk_feature_names(void);

bool sk_feature_registered(const char *name);

void sk_hotkeys_init(void);

void sk_hotkey_send(const char *hotkey_string);

char *sk_hotkey_to_string(SkKey key);

SkKey sk_hotkey_from_string(const char *str);

bool sk_hotkey_down(SkKey key);

bool sk_browser_open(const char *url);

bool sk_browser_search(const char *query);

bool sk_window_focus_by_title(const char *title);

SkWindowHandle sk_window_find_by_title(const char *title);

SkWindowHandle sk_window_find_by_root_atom(const char *atom);

SkWindowHandle sk_window_find_by_id(const char *id);

SkWindowHandle sk_window_held(void);

bool sk_window_move(SkWindowHandle window, SkPos pos);

bool sk_window_set_size(SkWindowHandle window, int w, int h);

bool sk_window_set_opacity(SkWindowHandle window, int percent);

SkRect sk_window_geometry(SkWindowHandle window);

bool ski_window_set_geometry(SkWindowHandle window, const SkRect *rect);

bool sk_window_set_string_property(SkWindowHandle window, const char *atom,
                                   const char *value);

bool sk_window_set_long_property(SkWindowHandle window, const char *atom,
                                 long value);

bool sk_window_send_message(SkWindowHandle window, const char *atom, long data);

bool sk_active_close(void);

bool sk_message_dismiss(const char *name);

bool sk_message_active(const char *name);

bool sk_active_toggle_fullscreen(void);

bool sk_active_move_to_monitor(bool right);

bool sk_active_move_left(void);

bool sk_active_move_up(void);

bool sk_active_move_down(void);

bool sk_active_move_right(void);

bool sk_window_focus_left(void);

bool sk_window_focus_up(void);

bool sk_window_focus_down(void);

bool sk_window_focus_right(void);

bool sk_active_toggle_minimized(void);

bool sk_active_toggle_maximized(void);

bool sk_active_toggle_always_on_top(void);

bool sk_active_raise(void);

bool sk_active_lower(void);

bool sk_active_center(void);

bool sk_active_snap(SnapPreset preset);

long sk_active_pid(void);

bool sk_workspace_switch(int index);

bool sk_active_move_to_workspace(int index);

bool sk_active_set_opacity(int percent);

bool sk_window_close_all_by_title(const char *needle);

bool sk_window_close_all_by_id(const char *needle);

bool sk_config_reload(void);

bool sk_config_save(void);

void sk_refresh(void);

void sk_refresh_request(void);

bool sk_config_commit(void);

bool sk_theme_set(const char *name);

const char *sk_theme_get(void);

int sk_theme_count(void);

const char *sk_theme_name_at(int index);

int sk_screen_width(void);

int sk_screen_height(void);

SkRect sk_monitor_geometry(void);

char *sk_string_cut_at(const char *str, char delim);

char *sk_string_cut_before(const char *str, char delim);

char *sk_string_cut_after(const char *str, char delim);

char *sk_string_between(const char *str, char open, char close);

char *sk_string_inside(const char *str, char delim);

char *sk_string_trim(const char *str);

char *sk_string_to_lower(const char *str);

char *sk_string_to_upper(const char *str);

bool sk_string_starts_with(const char *str, const char *prefix);

bool sk_string_starts_with_ci(const char *str, const char *prefix);

bool sk_string_ends_with(const char *str, const char *suffix);

bool sk_string_equals_ci(const char *str, const char *other);

char *sk_string_replace(const char *str, const char *from, const char *to);

char *sk_string_slice(const char *str, int start, int end);

SkStringList sk_string_split(const char *str, const char *delimiter);

void ski_listbox_populate(const SkPopulateListbox *spec);

bool sk_listbox_has_selection(ListBox *lb);

void sk_editbox_main_set_text(const char *text);

void sk_editbox_main_set_cursor(int position);

int sk_editbox_main_cursor(void);

char *sk_editbox_main_text(void);

char *ski_editbox_popup(const SkEditPopupSpec *spec);

bool sk_file_replace_line(const char *filepath, int line_index,
                          const char *new_text);

char *ski_popup(const PopupSpec *spec);

void ski_message(const SkMessageSpec *spec);

void ski_prompt(const SkPromptSpec *spec);

int ski_text_wrap_layout(SkTextWrapLayout *argspec);

int ski_text_measure_wrapped(const SkMeasureSpec *spec);

SkRect ski_text_bounds(const SkTextBoundsSpec *spec);

SkImage sk_image_from_window_title(const char *title);

SkImage sk_image_from_window_id(const char *id);

SkImage sk_image_from_path(const char *path);

void sk_image_free(SkImage image);

bool sk_image_save(SkImage image, const char *path);
unsigned char *sk_image_encode(SkImage image, const char *format, int *out_len);
SkImage sk_image_copy(SkImage image);
SkImage sk_image_crop(SkImage image, SkRect rect);
SkImage sk_image_resize(SkImage image, int w, int h);
SkImage sk_image_flip(SkImage image, bool horizontal, bool vertical);
SkImage sk_image_rotate(SkImage image, int degrees);
SkImage sk_image_grayscale(SkImage image);
SkImage sk_image_invert(SkImage image);
SkImage sk_image_tint(SkImage image, ColorRef color);
SkImage sk_image_brightness(SkImage image, int amount);
SkImage sk_image_contrast(SkImage image, float amount);
SkImage sk_image_blur(SkImage image, int radius);
SkColor sk_image_pixel(SkImage image, SkPos pos);
SkColor *sk_image_pixels(SkImage image, int *out_count);
void sk_image_pixels_free(SkColor *pixels);
SkRect sk_image_alpha_border(SkImage image, float threshold);
SkImage sk_image_alpha_crop(SkImage image, float threshold);
SkImage sk_image_gen_color(int w, int h, ColorRef color);
SkImage sk_image_gen_gradient(int w, int h, ColorRef top, ColorRef bottom);
bool sk_image_draw_into(SkImage dst, SkImage src, SkRect dst_rect);
void sk_image_cache_drop(const char *path);
void sk_image_cache_clear(void);

bool ski_text_draw(const SkTextSpec *spec);

bool ski_text_draw_centered(const SkTextCenteredSpec *spec);

bool ski_text_draw_segments(const SkTextSegmentsSpec *spec);

int ski_text_draw_wrapped(const SkTextWrappedSpec *spec);

bool ski_image_draw(const SkImageSpec *spec);

SkSize ski_image_size(const char *path, int *w, int *h);

bool ski_editbox_place(const SkEditSpec *spec);

const char *sk_editbox_text(const char *name);

bool sk_editbox_set_text(const char *name, const char *text);

const char *sk_editbox_active(void);

void sk_editbox_set_active(const char *name);

bool ski_listbox_place(const SkList *spec);

bool ski_checkbox_place(const SkCheckbox *spec);

bool ski_slider_place(const SkSlider *spec);

bool sk_checkbox_checked(const char *name);

bool sk_checkbox_hovered(const char *name);

bool sk_checkbox_clicked(const char *name);

bool sk_checkbox_set_clicked(const char *name, bool clicked);

bool sk_checkbox_set_hovered(const char *name, bool hovered);

SkCheckbox sk_checkbox_by_name(const char *name);

bool sk_button_checked(const char *name);

bool sk_button_hovered(const char *name);

bool sk_button_clicked(const char *name);

bool sk_button_set_clicked(const char *name, bool clicked);

bool sk_button_set_hovered(const char *name, bool hovered);

SkCheckbox sk_button_by_name(const char *name);

bool sk_slider_hovered(const char *name);

bool sk_slider_clicked(const char *name);

bool sk_slider_dragging(const char *name);

float sk_slider_value(const char *name);

float sk_slider_fraction(const char *name);

int sk_slider_percent(const char *name);

bool sk_slider_set_value(const char *name, float value);

SkFocusKind sk_focus_kind(void);

bool sk_focus_is(const char *name);

bool sk_focus_has_entries(void);

const char *sk_focus_name(void);

bool sk_focus_move_next(void);

bool sk_focus_move_prev(void);

bool sk_focus_move_dir(SkFocusDir dir);

bool sk_focus_activate(void);

bool sk_focus_adjust(int dir);

bool sk_focus_set(SkFocusKind kind);

void sk_focus_clear(void);

bool ski_listbox_begin(const SkList *spec);

bool sk_listbox_next(SkListItemCtx *out);

void sk_listbox_end(void);

SkWidget *sk_widget_create(const SkWidgetSpec *spec);

SkWidgetList sk_widget_list(void);

int sk_monitor_count(void);

bool sk_monitor_at(int index, SkMonitorInfo *out);
int sk_monitor_current(void);
const char *sk_monitor_name(int index);
float sk_screen_dpi_scale(void);

bool sk_widget_valid(SkWidget *widget);

bool sk_widget_poll_key(SkWidget *widget, SkWidgetKey *out);

SkPos sk_widget_pos(const char *name);

void sk_widget_show(SkWidget *widget);

void sk_widget_hide(SkWidget *widget);

void sk_widget_destroy(SkWidget *widget);

bool ski_rect_draw(const SkRect *spec);

bool ski_triangle_draw(const SkTriangle *spec);

bool ski_line_draw(const SkLine *spec);

bool ski_circle_draw(const SkCircle *spec);
bool sk_pixel_draw(SkPos pos, ColorRef color);

int sk_random_between(int min, int max);

int sk_text_width(const char *text, int font_size);

int sk_text_height(int font_size);
SkSize sk_text_size(const char *text, int font_size);
SkTextMetrics sk_text_metrics(int font_size);

ColorRef sk_color_lerp(ColorRef a, ColorRef b, float t);
ColorRef sk_color_from_hsv(float h, float s, float v);
void sk_color_to_hsv(ColorRef color, float *out_h, float *out_s, float *out_v);
ColorRef sk_color_brightness(ColorRef color, float factor);
ColorRef sk_color_contrast(ColorRef color, float contrast);
ColorRef sk_color_tint(ColorRef color, ColorRef tint);
ColorRef sk_color_blend(ColorRef dst, ColorRef src, float alpha);
bool sk_color_equal(ColorRef a, ColorRef b);
unsigned long sk_color_to_hex(ColorRef color);

void sk_draw_offset_set(SkPos pos);

SkPos sk_draw_offset_get(void);
bool sk_rect_contains(SkRect rect, SkPos point);
bool sk_rect_overlaps(SkRect a, SkRect b);
SkRect sk_rect_intersection(SkRect a, SkRect b);
bool sk_circle_contains(SkPos center, int radius, SkPos point);
bool sk_triangle_contains(SkPos a, SkPos b, SkPos c, SkPos point);
bool sk_polygon_contains(const SkPos *points, int count, SkPos point);
SkPos sk_pos_add(SkPos a, SkPos b);
SkPos sk_pos_sub(SkPos a, SkPos b);
SkPos sk_pos_scale(SkPos v, float scale);
float sk_pos_distance(SkPos a, SkPos b);
SkPos sk_pos_lerp(SkPos a, SkPos b, float t);
float sk_clamp(float value, float min, float max);
float sk_lerp(float a, float b, float t);
float sk_remap(float value, float in_min, float in_max, float out_min,
               float out_max);

bool ski_scroll_area_begin(const SkScrollSpec *spec);

bool ski_text_draw_scrolled(const SkScrollTextSpec *spec);

void sk_scroll_area_end(void);

char *sk_http_get(const char *url);

char *sk_http_get_limited(const char *url, size_t max_bytes, size_t *out_len);

bool sk_http_download(const char *url, const char *save_path);

char *sk_http_post(const char *url, const char *content_type, const char *body);

void sk_http_get_async(const char *url, SkHttpCallback cb, void *userdata);

SkTimer sk_timer_start(void);

double sk_timer_elapsed(SkTimer t);
double sk_time(void);

void sk_timer_after(double seconds, void (*callback)(void));

bool sk_string_contains(const char *haystack, const char *needle);

bool sk_string_contains_ci(const char *haystack, const char *needle);

SkStringList sk_string_lines(const char *text);
char *sk_string_join(const char *const items[], int count, const char *sep);
int sk_string_find(const char *haystack, const char *needle);
char *sk_string_insert(const char *text, int index, const char *insert);
char *sk_string_remove_spaces(const char *text);
char *sk_string_to_snake(const char *text);
char *sk_string_to_pascal(const char *text);
char *sk_string_to_camel(const char *text);
int sk_utf8_count(const char *text);
unsigned int sk_utf8_decode(const char *text, int *out_advance);
unsigned int sk_utf8_prev(const char *text, int index);
int sk_utf8_encode(unsigned int codepoint, char out[5]);
unsigned int *sk_utf8_to_codepoints(const char *text, int *out_count);
char *sk_codepoints_to_utf8(const unsigned int *codepoints, int count);

char *sk_path_working_dir(void);

char *sk_path_data(const char *name);

char *sk_path_feature(const char *name);

const char *sk_path_user(void);

bool sk_dir_create(const char *path);
bool sk_dir_exists(const char *path);
bool sk_dir_remove(const char *path);
int sk_dir_count(const char *path);
bool sk_path_is_file(const char *path);
bool sk_path_is_dir(const char *path);
bool sk_path_is_absolute(const char *path);
bool sk_path_name_valid(const char *name);
char *sk_path_basename(const char *path);
char *sk_path_stem(const char *path);
char *sk_path_extension(const char *path);
char *sk_path_dirname(const char *path);
char *sk_path_parent(const char *path);
char *sk_path_join(const char *a, const char *b);
char *sk_path_exe_dir(void);
char *sk_hash_sha256(const void *data, size_t len);
uint32_t sk_hash_crc32(const void *data, size_t len);
char *sk_base64_encode(const void *data, size_t len);
unsigned char *sk_base64_decode(const char *text, size_t *out_len);

const char *sk_user_name(void);

bool sk_user_elevated(void);

void sk_timer_every(double seconds, void (*callback)(void));

SkLibrary sk_library_open(const char *path);

void sk_library_register(const char *name, SkLibrary handle);

SkLibrary sk_library_get(const char *name);

void *sk_library_symbol(SkLibrary lib, const char *name);

void sk_library_close(SkLibrary lib);

const char *sk_library_error(void);

SkThread sk_thread_create(SkThreadFunc fn, void *arg);

void sk_thread_join(SkThread thread);

bool sk_thread_stop_requested(void);

SkMutex sk_mutex_create(void);

void sk_mutex_destroy(SkMutex mutex);

void sk_mutex_lock(SkMutex mutex);

void sk_mutex_unlock(SkMutex mutex);

void sk_hashmap_init(SkHashMap **map);

void sk_hashmap_free(SkHashMap **map);

void sk_hashmap_put(SkHashMap **map, const char *key, long value);

void sk_hashmap_add(SkHashMap **map, const char *key, long delta);

long sk_hashmap_get(SkHashMap *map, const char *key, long def);

bool sk_hashmap_has(SkHashMap *map, const char *key);

bool sk_hashmap_del(SkHashMap **map, const char *key);

size_t sk_hashmap_len(SkHashMap *map);

const SkHashMap *sk_hashmap_at(SkHashMap *map, size_t index);

SkWindowList sk_window_list_titles(void);

SkWindowList sk_window_list_ids(void);

char *sk_active_title(void);

char *sk_active_id(void);

bool sk_window_exists(const char *title);

bool sk_prompt_exists(const char *title);

SkColor sk_screen_pixel(SkPos pos);

bool sk_screen_pixel_matches(SkPos pos, SkColor color, int tolerance);

bool sk_screen_wait_pixel(SkPos pos, SkColor color, int tolerance,
                          double timeout);

bool sk_mouse_move_to(SkPos pos);

bool sk_mouse_click_at(SkPos pos);

bool sk_mouse_left_click(void);

bool sk_mouse_right_click(void);

bool sk_mouse_emit_button(int button, bool down);

bool sk_mouse_emit_button_at(SkPos pos, int button, bool down);

bool sk_mouse_click_button_at(SkPos pos, int button);

bool sk_mouse_scroll(int notches);

void sk_key_emit(int vk, bool down);

bool sk_mouse_move_to_rel(SkPos pos);

bool sk_mouse_click_at_rel(SkPos pos);

bool sk_mouse_emit_button_at_rel(SkPos pos, int button, bool down);

bool sk_mouse_click_button_at_rel(SkPos pos, int button);

bool sk_key_type_text(const char *s);

void sk_sleep(double seconds);

bool sk_key_down(int vk);

bool sk_key_pressed(int vk);

bool sk_key_released(int vk);
bool sk_key_up(int vk);

bool sk_key_ctrl_down(void);

bool sk_key_shift_down(void);

bool sk_key_alt_down(void);

bool sk_key_super_down(void);

void sk_key_on_event(void (*cb)(SkKeyEvent ev));

int sk_key_last_pressed(void);

char sk_key_last_char(void);

char *sk_key_name(int vk);

bool sk_mouse_poll(SkMouseEvent *out);

bool sk_mouse_wheel_poll(SkScrollEvent *out);

int sk_mouse_wheel_queue_len(void);

void sk_mouse_wheel_queue_clear(void);

int sk_mouse_queue_len(void);

unsigned long sk_mouse_queue_dropped(void);

void sk_mouse_queue_clear(void);

SkPos sk_mouse_pos(void);

SkPos sk_mouse_pos_rel(void);

bool sk_mouse_down(int button);

bool sk_mouse_pressed(int button);

bool sk_mouse_released(int button);
bool sk_mouse_up(int button);

bool sk_mouse_held(int button);

bool sk_key_poll(SkKeyEvent *out);

int sk_key_queue_len(void);

unsigned long sk_key_queue_dropped(void);

void sk_key_queue_clear(void);

SkSettingsEntry *sk_settings_entry_add(const SkSettingsEntrySpec *spec);

bool sk_config_setting_set(const char *key, const char *value);

bool sk_config_setting_set_int(const char *key, int value);

bool sk_config_setting_set_float(const char *key, float value);

char *sk_config_setting_get(const char *key);

bool sk_config_setting_get_bool(const char *key);

int sk_config_setting_get_int(const char *key);

float sk_config_setting_get_float(const char *key);

bool sk_string_parse_int(const char *text, int *out);

bool sk_string_parse_float(const char *text, float *out);

bool sk_config_setting_has(const char *key);

int sk_config_setting_count(void);

const char *sk_config_setting_name_at(int index);

const char *sk_config_setting_value_at(int index);

SkStringList sk_config_keys_for_feature(const char *feature);

int ski_settings_entry_add_checkbox(SkSettingsEntry *entry,
                                    const SkSettingsCheckbox *spec);

int ski_settings_entry_add_button(SkSettingsEntry *entry,
                                  const SkSettingsButton *spec);

int ski_settings_entry_add_slider(SkSettingsEntry *entry,
                                  const SkSettingsSlider *spec);

int ski_settings_entry_add_dropdown(SkSettingsEntry *entry,
                                    const SkSettingsDropdown *spec);

SkSettingsEditboxGroup
ski_settings_entry_add_editbox(SkSettingsEntry *entry,
                               const SkSettingsEditbox *spec);

const char *sk_settings_editbox_get(SkSettingsEditboxGroup group,
                                    const char *name);

bool sk_settings_editbox_set(SkSettingsEditboxGroup group, const char *name,
                             const char *value);

int sk_settings_editbox_right_offset(int pane_w, int width);

bool ski_cc_entry_add(const SkCcEntrySpec *spec);

bool sk_alias_register(const char *alias, const char *target);

bool sk_alias_unregister(const char *alias);

const char *sk_alias_for(const char *target);

void sk_config_init(void);

bool ski_config_hotkey_set(const SkConfigHotkeySpec *spec);

bool sk_config_alias_set(const char *target, const char *alias);

char *sk_config_hotkey_get(const char *name);

bool sk_config_hotkey_clear(const char *name);

bool sk_config_hotkey_bind(const char *name, SkConfigFn cb, void *ud);

int sk_config_hotkey_count(void);

char *sk_config_hotkey_name_at(int index);

char *sk_config_hotkey_display_name_at(int index);

char *sk_config_hotkey_value_at(int index);

char *sk_config_alias_get(const char *target);

bool sk_config_alias_clear(const char *target);

int sk_config_alias_count(void);

char *sk_config_alias_target_at(int index);

char *sk_config_alias_value_at(int index);

int sk_config_quicklink_count(void);

char *sk_config_quicklink_name_at(int index);

char *sk_config_quicklink_value_at(int index);

bool sk_config_quicklink_set(const char *name, const char *target);

int sk_config_feature_shortcut_count(void);

char *sk_config_feature_shortcut_name_at(int index);

char *sk_config_feature_shortcut_value_at(int index);

bool sk_config_feature_shortcut_set(const char *name, const char *target);

bool sk_feature_shortcut_run(const char *name);

int sk_cc_entry_count(void);

const CcEntrySpec *sk_cc_entry_at(int index);

int sk_settings_entry_count(void);

void sk_settings_scroll_to_block(const char *entry_name, int block_index);

const SettingsEntrySpec *sk_settings_entry_at(int index);

bool ski_feature_add_dep(const char *dep_name, const char *owner_file);

bool ski_hotkey_register(const SkHotkeySpec *spec);

bool sk_hotkey_unregister(const char *hotkey);

bool ski_config_hotkey_register(const SkConfigHotkeyRegister *spec);

void sk_hotkeys_disable(void);

void sk_hotkeys_enable(void);

void sk_hotkey_capture_begin(void);

char *sk_hotkey_capture_poll(void);

const char *sk_hotkey_capture_preview(void);

const char *sk_hotkey_capture_last(void);

bool sk_hotkey_capture_active(void);

void sk_hotkey_capture_end(void);

int sk_hotkey_count(void);

char *sk_hotkey_string_at(int index);

bool sk_hotkey_taken(const char *hotkey);

char *sk_hotkey_for_callback(void (*cb)(void));

char *sk_hotkey_for_ud(void *ud);

void sk_deferred_init(void (*cb)(void));

bool ski_remap_register(const SkRemappingSpec *spec);

bool sk_hotkey_replay(SkKey key);

bool sk_hotkey_execute(SkKey key);

bool ski_snippet_register(const SkSnippetSpec *spec);

bool sk_snippet_unregister(const char *trigger);

void sk_feature_reload(const char *name);

int sk_feature_reload_all(void);

int sk_feature_reload_failures(void);

int sk_process_pid(void);

void sk_cap_register_abi(const char *key, unsigned abi, void *fn);

void *sk_cap_resolve_abi(const char *key, unsigned abi);

void ski_cap_register(const char *key, void *fn);

void *sk_cap_resolve(const char *key);

unsigned sk_cap_generation(void);

void sk_cap_bind_declare(const char *key, void *consumer);

void sk_cap_bind_declare_abi(const char *key, unsigned abi, void *consumer);

SkMetrics *sk_metrics(void);

void *sk_prompt_current(void);

const char *sk_prompt_last_title(void);

void sk_event_register(SkEvent event, void (*cb)(void));

void sk_event_unregister(SkEvent event, void (*cb)(void));

void sk_key_register_interceptor(SkKeyInterceptorFn fn);
void sk_key_interceptor_set_enabled(bool enabled);

void sk_prompt_close(void);

bool ski_prompt_resize(const SkRect *rect);

bool ski_prompt_resize_animated(const SkRect *rect, int duration_ms);

SkRect sk_prompt_bounds(void);

const char *sk_sqlite3_libversion(void);
int sk_sqlite3_libversion_number(void);
const char *sk_sqlite3_sourceid(void);

int sk_sqlite3_open(const char *filename, sqlite3 **ppDb);
int sk_sqlite3_open_v2(const char *filename, sqlite3 **ppDb, int flags,
                       const char *zVfs);
int sk_sqlite3_close(sqlite3 *db);
int sk_sqlite3_close_v2(sqlite3 *db);

int sk_sqlite3_exec(sqlite3 *db, const char *sql,
                    int (*callback)(void *, int, char **, char **), void *arg,
                    char **errmsg);

int sk_sqlite3_prepare(sqlite3 *db, const char *zSql, int nByte,
                       sqlite3_stmt **ppStmt, const char **pzTail);
int sk_sqlite3_prepare_v2(sqlite3 *db, const char *zSql, int nByte,
                          sqlite3_stmt **ppStmt, const char **pzTail);

int sk_sqlite3_step(sqlite3_stmt *pStmt);
int sk_sqlite3_finalize(sqlite3_stmt *pStmt);
int sk_sqlite3_reset(sqlite3_stmt *pStmt);
int sk_sqlite3_clear_bindings(sqlite3_stmt *pStmt);

int sk_sqlite3_bind_parameter_count(sqlite3_stmt *pStmt);
int sk_sqlite3_bind_parameter_index(sqlite3_stmt *pStmt, const char *zName);
int sk_sqlite3_bind_int(sqlite3_stmt *pStmt, int i, int iValue);
int sk_sqlite3_bind_int64(sqlite3_stmt *pStmt, int i, sqlite3_int64 iValue);
int sk_sqlite3_bind_double(sqlite3_stmt *pStmt, int i, double rValue);
int sk_sqlite3_bind_text(sqlite3_stmt *pStmt, int i, const char *zData,
                         int nData, void (*xDel)(void *));
int sk_sqlite3_bind_blob(sqlite3_stmt *pStmt, int i, const void *zData,
                         int nData, void (*xDel)(void *));
int sk_sqlite3_bind_null(sqlite3_stmt *pStmt, int i);
int sk_sqlite3_bind_zeroblob(sqlite3_stmt *pStmt, int i, int n);

int sk_sqlite3_column_count(sqlite3_stmt *pStmt);
const char *sk_sqlite3_column_name(sqlite3_stmt *pStmt, int N);
const char *sk_sqlite3_column_decltype(sqlite3_stmt *pStmt, int N);
int sk_sqlite3_column_type(sqlite3_stmt *pStmt, int iCol);
int sk_sqlite3_column_int(sqlite3_stmt *pStmt, int iCol);
sqlite3_int64 sk_sqlite3_column_int64(sqlite3_stmt *pStmt, int iCol);
double sk_sqlite3_column_double(sqlite3_stmt *pStmt, int iCol);
const unsigned char *sk_sqlite3_column_text(sqlite3_stmt *pStmt, int iCol);
const void *sk_sqlite3_column_blob(sqlite3_stmt *pStmt, int iCol);
int sk_sqlite3_column_bytes(sqlite3_stmt *pStmt, int iCol);

const char *sk_sqlite3_errmsg(sqlite3 *db);
int sk_sqlite3_errcode(sqlite3 *db);
int sk_sqlite3_extended_errcode(sqlite3 *db);

sqlite3_int64 sk_sqlite3_last_insert_rowid(sqlite3 *db);
int sk_sqlite3_changes(sqlite3 *db);
int sk_sqlite3_total_changes(sqlite3 *db);

void *sk_sqlite3_malloc(int n);
void sk_sqlite3_free(void *p);

#endif
