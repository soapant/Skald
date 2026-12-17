#ifndef HELPERS_UI_H
#define HELPERS_UI_H

#include <stdbool.h>
#include <wchar.h>
#include "core/types.h"
#include "core/types/window.h"
#include "core/draw_state.h"
#include "platform/draw.h"
#include "platform/platform.h"

unsigned long rgb_to_hex(unsigned long win_color);
unsigned short opacity_alpha16(void);

unsigned int color_lerp(unsigned int a, unsigned int b, float t);
ColorRef color_lerp_bgr(ColorRef a, ColorRef b, float t);

typedef struct {
  int sw;
  int sh;
  int tw;
  int th;
  int *dw;
  int *dh;
} CoverScale;

bool cover_scale(CoverScale *argspec);

int draw_thickness_px(float thickness);
#define draw_measure_track(x, y, w, h)                                         \
  draw_state_track_measure((x), (y), (w), (h))

typedef struct {
  const DrawLineRaw *spec;
  int off_x;
  int off_y;
  int *x1;
  int *y1;
  int *x2;
  int *y2;
} DrawLinePrep;

int draw_line_prep(DrawLinePrep *argspec);

typedef struct {
  const DrawCircleRaw *spec;
  int off_x;
  int off_y;
  int *cx;
  int *cy;
} DrawCirclePrep;

int draw_circle_prep(DrawCirclePrep *argspec);

typedef struct {
  ListBox *lb;
  const char *filter;
  const char **items;
  int item_count;
  bool (*filter_match)(const char *item, const char *filter);
  int (*item_rank)(int item_index);
  bool (*item_selectable)(int item_index);
} PopulateListbox;

void populate_listbox(PopulateListbox *argspec);

typedef struct {
  ListBox *lb;
  const char *filter;
  const char **items;
  int item_count;
  bool (*filter_match)(const char *item, const char *filter);
  int (*item_rank)(int item_index);
  bool (*item_selectable)(int item_index);
} PopulateListboxRanked;

void populate_listbox_ranked(PopulateListboxRanked *argspec);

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

void update_text_caret(void);

#define MSG_PROMPT_GAP_DEFAULT 300
#define MSG_TIMEOUT_INDEFINITE 6969.0
#define MsgTimeoutIsIndefinite(t) ((t) == MSG_TIMEOUT_INDEFINITE || (t) <= 0.0)

typedef struct WindowManager WindowManager;

typedef struct {
  int bx;
  int bw;
  int fw;
  int fh;
  int y0;
  int item_h;
  int list_h;
  int visible;
} ListboxLayout;

char *prompt_user_run(WindowManager *wm, const PromptSpec *spec);
void prompt_process_pending_subwindow(void);
bool terminal_guard(const char *working_dir, const char *extra_args);
Metrics *metrics_get(void);
void draw_prompt_separator(DrawPromptSeparator spec);
bool prompt_band_take_placed(void);
void prompt_band_commit_placed(void);

typedef struct {
  const List *spec;
  int default_y0;
  int item_h;
  int popup_w;
  int popup_h;
  int count;
  ListboxLayout *out;
} ListboxComputeLayout;

void listbox_compute_layout(ListboxComputeLayout *argspec);

typedef struct {
  int x, y, w, h;
  int h_slot, v_slot, gap, outward;
} SlotRect;

SlotRect message_slot_to_rect(MessageSlot slot, int prompt_gap);

typedef struct {
  const char *message;
  MessageSlot slot;
  int max_w, max_h;
  int prompt_gap;
  double timeout;
  ColorRef color;
  void (*render)(void *ud);
  void *render_data;
  const char *name;
  int win_w, win_h;
  bool rounded;
  int radius;
  int fps;
  bool no_bg;
} MessageSlotSpec;

void display_message_slot(const MessageSlotSpec *spec);

void set_transparent_window(bool on);
bool get_transparent_window(void);
void set_draw_bg_color(unsigned long hex);
unsigned long get_draw_bg_color(void);
void begin_measure(void);
void end_measure(int *out_w, int *out_h);
void get_last_measure_origin(int *out_x, int *out_y);
void set_draw_offset(int dx, int dy);
void get_draw_offset(int *out_x, int *out_y);

ColorRef widget_accent(void);
ColorRef widget_neutral(void);

typedef struct {
  bool valid;
  int mx, my;
  bool down;
} WidgetMouseState;

void widget_mouse_poll(WidgetMouseState *state, int *out_x, int *out_y,
                       bool *out_down);

bool is_popup_active(WindowHandle hPopupWnd);
void ui_set_selection(ListBox *lb, int index);
void ui_set_count(ListBox *lb, int count);
void ui_begin_update(void);
void ui_end_update(void);
void ui_request_repaint(void);
void ui_request_popup_repaint(void);
void ui_flush_popup_repaint(void);
void ui_legacy_sync_repaint(void);
int ui_get_view_top(const ListBox *lb);
int ui_get_visible_count(void);
void ui_set_visible_count(int count);
void ui_navigate_to(ListBox *lb, int index);
void ui_navigate_up(ListBox *lb);
void ui_navigate_down(ListBox *lb);

void ui_edit_get_sel(uint32_t *start, uint32_t *end);
void ui_get_current_text_edit(char *buffer, size_t cap);
void ui_set_text(const char *text);
void ui_set_cursor_position(int position);
int ui_get_cursor_position(void);
int ui_insert_text(const char *utf8, int len);
void ui_delete_forward(void);
void ui_sync_filter_from_edit(void);
void ui_apply_filter_to_edit(void);
ListBox *ui_get_popup_list_box(void);
void ui_sync_edit_cursor(int pos);
int ui_insert_char(wchar_t wc);

#define UI_DEBOUNCE_MS 40
#define UI_DEBOUNCE_TIMER_ID 998
#define UI_TICK_TIMER_ID 997
#define UI_TICK_TIMER_MS 1000

typedef struct {
  const void *slots;
  int count;
  size_t stride;
  int (*is_empty)(const void *slot);
  unsigned long (*stamp)(const void *slot);
} BgTileLruPick;

int bg_tile_lru_pick(BgTileLruPick *argspec);

void draw_text_centered_impl(const DrawTextCentered *spec, int line_height);
int text_centered_top(int y, int h, int line_h);

typedef struct {
  int rect;
  int rect_size;
  int slot;
  int gap;
  int outward;
  int win_size;
} MsgAnchorCenter;

int msg_anchor_center(const MsgAnchorCenter *argspec);
int msg_stack_dir(int v_slot, bool outward);

#endif
