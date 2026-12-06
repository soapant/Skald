#ifndef CHECKBOX_H
#define CHECKBOX_H

#include <stdbool.h>

#include "core/types.h"
#include "core/types/color.h"
#include "core/types/window.h"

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

void checkbox_frame_begin(void);
bool checkbox_is_checked(const char *name, int kind);
bool checkbox_is_hovered(const char *name, int kind);
bool checkbox_is_clicked(const char *name, int kind);
bool checkbox_take_clicked(const char *name, int kind);
bool checkbox_set_clicked(const char *name, int kind, bool value);
bool checkbox_set_hovered(const char *name, int kind, bool value);
Checkbox checkbox_by_name(const char *name, int kind);
bool checkbox_place(const Checkbox *spec);
void checkbox_draw(const Checkbox *spec);

#endif
