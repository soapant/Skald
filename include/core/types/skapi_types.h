#ifndef SKAPI_TYPES_H
#define SKAPI_TYPES_H

#include <stdbool.h>
#include <stdint.h>
#include "core/types.h"
#include "helpers/helpers_owner.h"

typedef Timer SkTimer;

typedef enum {
  SK_NET_OFFLINE,
  SK_NET_ETHERNET,
  SK_NET_WIFI,
} SkNetStatus;

typedef struct {
  const char *name;
  char *buffer;
  size_t buffer_size;
  int x;
  int y;
  int w;
  int h;
  const char *placeholder;
  const char *initial_text;
  ColorRef color_bg;
  ColorRef color_text;
  FontHandle font;
  int font_size;
  int caret_h;
  int caret_w;
  int caret_x;
  int caret_y;
  int caret_pos;
  int text_y;
  bool auto_focus;
  bool hide_caret;
  bool primary;
  bool no_tab;
  bool wrapped;
} SkEditSpec;

typedef struct {
  int idx;
  bool selected;
  int x;
  int y;
  int w;
  int h;
  const char *text;
  bool selectable;
} SkListItemCtx;

typedef struct SkRunAfterPayload {
  double seconds;
  void (*callback)(void);
  char *owner;
} SkRunAfterPayload;

bool sk_timer_after_arm_platform(SkRunAfterPayload *payload);

char *sk_file_search_in_dir_platform(const char *directory,
                                     const char *search_string);
bool sk_process_launch_with_args_platform(const char *path, const char *args);
bool sk_process_launch_with_args_as_admin_platform(const char *path, const char *args);
SkNetStatus sk_net_status_platform(void);
int sk_net_interface_get_active_platform(char out[], size_t max_len);
unsigned long long sk_net_rx_bytes_platform(void);
bool sk_message_dismiss_platform(const char *name);
int sk_process_pid_platform(void);

#endif
