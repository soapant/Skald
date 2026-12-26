#ifndef CHECKBOX_H
#define CHECKBOX_H

#include <stdbool.h>
#include "core/types/skapi_public_types.h"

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
