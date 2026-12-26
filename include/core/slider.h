#ifndef SLIDER_H
#define SLIDER_H

#include <stdbool.h>
#include "core/types/skapi_public_types.h"

void slider_frame_begin(void);
bool slider_is_hovered(const char *name);
bool slider_is_clicked(const char *name);
bool slider_is_dragging(const char *name);
float slider_value(const char *name);
float slider_fraction(const char *name);
int slider_percent(const char *name);
bool slider_set_value(const char *name, float value);
void slider_draw(const Slider *spec);
bool slider_place(const Slider *spec);

#endif
