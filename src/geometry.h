#ifndef MONHOP_GEOMETRY_H
#define MONHOP_GEOMETRY_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int x, y, width, height;
} Rect;

typedef struct {
    int64_t x, y;
} Point;

typedef struct {
    Rect bounds;
    char **names;
    size_t name_count;
} Monitor;

// The array is in Xinerama order. Call with at least one monitor.
size_t monitor_for_window(const Monitor *monitors, size_t count, Rect window);
// Returns count if the selector is missing or ambiguous.
size_t monitor_target(const Monitor *monitors, size_t count, size_t source,
                      const char *selector);
Point relocate_window(Rect window, Rect source, Rect target);

#endif
