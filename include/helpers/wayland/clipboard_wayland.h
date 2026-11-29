#ifndef HELPERS_WAYLAND_CLIPBOARD_H
#define HELPERS_WAYLAND_CLIPBOARD_H

#include <stdbool.h>
#include <stddef.h>

int wayland_clipboard_set_text(const char *text);
int wayland_clipboard_set_image(const unsigned char *png, size_t len);
int wayland_clipboard_set_file(const char *path);
char *wayland_clipboard_get_text(void);
int wayland_clipboard_get_image(unsigned char **out_bytes, size_t *out_len,
                                char **out_mime);
void wayland_clipboard_shutdown(void);

#endif
