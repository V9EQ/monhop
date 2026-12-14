#ifndef MONHOP_X11_H
#define MONHOP_X11_H

#include "geometry.h"
#include <X11/Xlib.h>
#include <stdint.h>

typedef struct X11 X11;

X11 *x11_open(void);
void x11_close(X11 *x11);
// On success, release the returned array with x11_free_monitors().
bool x11_monitors(const X11 *x11, Monitor **monitors, size_t *count);
void x11_free_monitors(Monitor *monitors, size_t count);
// Print the managed X11 window list to stdout, optionally including titles.
bool x11_list_windows(const X11 *x11, bool show_titles);
// With no title or nonzero ID, selects the active window.
bool x11_select_window(const X11 *x11, const char *title, uint32_t id, Window *window);
bool x11_window_bounds(const X11 *x11, Window window, Rect *bounds);
bool x11_is_fullscreen(const X11 *x11, Window window, bool *fullscreen);
bool x11_move(const X11 *x11, Window window, bool fullscreen, size_t target, Point position);

#endif
