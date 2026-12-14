#include "geometry.h"

#include <stdio.h>
#include <string.h>

static int64_t min(int64_t a, int64_t b)
{
    return a < b ? a : b;
}

static int64_t max(int64_t a, int64_t b)
{
    return a > b ? a : b;
}

static int64_t overlap(Rect a, Rect b)
{
    const int64_t w = min((int64_t)a.x + a.width, (int64_t)b.x + b.width)
                      - max(a.x, b.x);
    const int64_t h = min((int64_t)a.y + a.height, (int64_t)b.y + b.height)
                      - max(a.y, b.y);
    return max(0, w) * max(0, h);
}

size_t monitor_for_window(const Monitor *monitors, size_t count, Rect window)
{
    size_t best = 0;
    int64_t best_area = overlap(monitors[0].bounds, window);
    for (size_t i = 1; i < count; ++i) {
        const int64_t area = overlap(monitors[i].bounds, window);
        if (area > best_area) {
            best = i;
            best_area = area;
        }
    }
    return best;
}

size_t monitor_target(const Monitor *monitors, size_t count, size_t source,
                      const char *selector)
{
    if (strcmp(selector, "next") == 0) {
        return (source + 1) % count;
    }

    size_t selected = count;
    for (size_t i = 0; i < count; ++i) {
        char index[3 * sizeof i + 1]; // At most three decimal digits per byte on Linux.
        snprintf(index, sizeof index, "%zu", i);
        bool matches = strcmp(selector, index) == 0;
        for (size_t j = 0; !matches && j < monitors[i].name_count; ++j) {
            matches = strcmp(selector, monitors[i].names[j]) == 0;
        }
        if (matches) {
            if (selected != count) {
                return count;
            }
            selected = i;
        }
    }
    return selected;
}

Point relocate_window(Rect window, Rect source, Rect target)
{
    const int64_t dx = max(0, (int64_t)window.x - source.x);
    const int64_t dy = max(0, (int64_t)window.y - source.y);
    const int64_t room_x = max(0, (int64_t)target.width - window.width);
    const int64_t room_y = max(0, (int64_t)target.height - window.height);
    return (Point){.x = target.x + min(dx, room_x), .y = target.y + min(dy, room_y)};
}
