#include "geometry.h"
#include "x11.h"

#include <errno.h>
#include <getopt.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char version[] = "0.2.1";

enum ListMode { LIST_NONE, LIST_MONITORS, LIST_TITLES, LIST_WINDOW_IDS };

typedef struct {
    const char *monitor;
    const char *title;
    uint32_t window_id;
    double delay;
    enum ListMode list;
    bool dry_run;
} Options;

enum ParseResult { PARSE_OK, PARSE_HELP, PARSE_VERSION, PARSE_ERROR };

static void print_help(void)
{
    puts("Usage: monhop [OPTIONS] [MONITOR]\n"
         "Move an existing X11/XWayland window via the window manager.\n\n"
         "MONITOR            Connector (e.g. DP-1), index from --list, or next (default)\n"
         "    --list         List monitor indices and available connector names\n"
         "    --titles       List managed X11/XWayland window IDs and titles\n"
         "    --window-ids   List only managed X11/XWayland window IDs\n"
         "    --title TEXT   Select by unique, case-insensitive title substring\n"
         "    --window-id ID Select a managed window by decimal or hex X11 ID\n"
         "    --wait SEC     Wait 0–60 seconds before selecting the window\n"
         "    --dry-run      Print the proposed move without sending a move request\n"
         "    --version      Show the program version\n"
         "-h, --help         Show this help\n\n"
         "If neither --title nor --window-id is given, use the active X11 window.");
}

static enum ParseResult usage_error(const char *message)
{
    fprintf(stderr, "monhop: %s See --help.\n", message);
    return PARSE_ERROR;
}

static bool parse_id(const char *text, uint32_t *id)
{
    const bool hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    const char *digits = text + (hex ? 2 : 0);
    const char *alphabet = hex ? "0123456789abcdefABCDEF" : "0123456789";
    if (*digits == '\0' || digits[strspn(digits, alphabet)] != '\0') {
        return false;
    }
    errno = 0;
    const unsigned long value = strtoul(digits, nullptr, hex ? 16 : 10);
    if (errno == ERANGE || value == 0 || value > UINT32_MAX) {
        return false;
    }
    *id = (uint32_t)value;
    return true;
}

static enum ParseResult parse_options(int argc, char **argv, Options *options)
{
    static const struct option long_options[] = {
        {"help", no_argument, nullptr, 'h'},
        {"version", no_argument, nullptr, 'V'},
        {"list", no_argument, nullptr, 'l'},
        {"titles", no_argument, nullptr, 'T'},
        {"window-ids", no_argument, nullptr, 'I'},
        {"title", required_argument, nullptr, 't'},
        {"window-id", required_argument, nullptr, 'i'},
        {"wait", required_argument, nullptr, 'w'},
        {"dry-run", no_argument, nullptr, 'd'},
        {0},
    };
    bool monitor_set = false;
    opterr = 0;
    int opt;
    // Leading '-' makes getopt return positional arguments in order (code 1).
    while ((opt = getopt_long(argc, argv, "-:h", long_options, nullptr)) != -1) {
        switch (opt) {
        case 'h':
            return PARSE_HELP;
        case 'V':
            return PARSE_VERSION;
        case 'l':
        case 'T':
        case 'I': {
            const enum ListMode mode = opt == 'l' ? LIST_MONITORS
                                     : opt == 'T' ? LIST_TITLES : LIST_WINDOW_IDS;
            if (options->list != LIST_NONE && options->list != mode) {
                return usage_error("--list, --titles and --window-ids are mutually exclusive.");
            }
            options->list = mode;
            break;
        }
        case 'd':
            options->dry_run = true;
            break;
        case 't':
            if (*optarg == '\0') {
                return usage_error("--title must not be empty.");
            }
            options->title = optarg;
            break;
        case 'i':
            if (!parse_id(optarg, &options->window_id)) {
                return usage_error("--window-id requires a nonzero 32-bit decimal or hexadecimal ID.");
            }
            break;
        case 'w': {
            char *end;
            const double delay = strtod(optarg, &end);
            if (end == optarg || *end != '\0' || !isfinite(delay) || delay < 0 || delay > 60) {
                return usage_error("--wait must be between 0 and 60 seconds.");
            }
            options->delay = delay;
            break;
        }
        case 1:
            if (monitor_set) {
                return usage_error("Expected at most one monitor argument.");
            }
            options->monitor = optarg;
            monitor_set = true;
            break;
        case ':':
            return usage_error("An option is missing its argument.");
        default:
            return usage_error("Unknown or ambiguous option.");
        }
    }
    if (optind < argc) { // Remaining positionals after '--'.
        if (monitor_set || argc - optind > 1) {
            return usage_error("Expected at most one monitor argument.");
        }
        options->monitor = argv[optind];
    }
    if (options->title && options->window_id != 0) {
        return usage_error("--title and --window-id are mutually exclusive.");
    }
    return PARSE_OK;
}

static bool sleep_for(struct timespec duration)
{
    struct timespec remaining;
    while (nanosleep(&duration, &remaining) != 0) {
        if (errno != EINTR) {
            perror("monhop: nanosleep");
            return false;
        }
        duration = remaining;
    }
    return true;
}

static void print_monitor(const Monitor *monitor, size_t index)
{
    printf("%zu: ", index);
    if (monitor->name_count == 0) {
        fputs("(no connector name)", stdout);
    } else {
        for (size_t j = 0; j < monitor->name_count; ++j) {
            printf("%s%s", j == 0 ? "" : ", ", monitor->names[j]);
        }
    }
    const Rect rect = monitor->bounds;
    printf(" %dx%d%+d%+d", rect.width, rect.height, rect.x, rect.y);
}

static bool move_window(const X11 *x11, const Options *options, const Monitor *monitors,
                        size_t count)
{
    Window window;
    Rect bounds;
    bool fullscreen;
    if (!x11_select_window(x11, options->title, options->window_id, &window)
        || !x11_window_bounds(x11, window, &bounds)
        || !x11_is_fullscreen(x11, window, &fullscreen)) {
        return false;
    }
    const size_t source = monitor_for_window(monitors, count, bounds);
    const size_t target = monitor_target(monitors, count, source, options->monitor);
    if (target == count) {
        fprintf(stderr, "monhop: Monitor '%s' could not be selected uniquely. See --list.\n",
                options->monitor);
        return false;
    }
    printf("Window %#lx (%s): ", window, fullscreen ? "fullscreen" : "windowed");
    print_monitor(&monitors[source], source);
    fputs(" -> ", stdout);
    print_monitor(&monitors[target], target);
    putchar('\n');
    if (options->dry_run || source == target) {
        return true;
    }
    fflush(stdout);

    const Point position = relocate_window(bounds, monitors[source].bounds, monitors[target].bounds);
    if (!x11_move(x11, window, fullscreen, target, position)) {
        return false;
    }
    // XSync only confirms server processing. Give the window manager time to act.
    for (int i = 0; i < 20; ++i) {
        if (!sleep_for((struct timespec){.tv_nsec = 100000000})
            || !x11_window_bounds(x11, window, &bounds)) {
            return false;
        }
        if (monitor_for_window(monitors, count, bounds) == target) {
            printf("Moved: %dx%d at %d,%d\n", bounds.width, bounds.height, bounds.x, bounds.y);
            return true;
        }
    }
    fputs("monhop: The window did not move to the target monitor. Try windowed mode\n"
          "(Alt+Enter in many games).\n", stderr);
    return false;
}

static bool run(const X11 *x11, const Options *options)
{
    if (options->list == LIST_TITLES || options->list == LIST_WINDOW_IDS) {
        return x11_list_windows(x11, options->list == LIST_TITLES);
    }

    Monitor *monitors;
    size_t count;
    if (!x11_monitors(x11, &monitors, &count)) {
        return false;
    }
    bool ok = true;
    if (options->list == LIST_MONITORS) {
        for (size_t i = 0; i < count; ++i) {
            print_monitor(&monitors[i], i);
            putchar('\n');
        }
    } else {
        ok = move_window(x11, options, monitors, count);
    }
    x11_free_monitors(monitors, count);
    return ok;
}

int main(int argc, char **argv)
{
    Options options = {.monitor = "next"};
    switch (parse_options(argc, argv, &options)) {
    case PARSE_HELP:
        print_help();
        return EXIT_SUCCESS;
    case PARSE_VERSION:
        printf("monhop %s\n", version);
        return EXIT_SUCCESS;
    case PARSE_ERROR:
        return 2;
    case PARSE_OK:
        break;
    }

    const char *display = getenv("DISPLAY");
    if (!display || *display == '\0') {
        fputs("monhop: No DISPLAY set. Native Wayland windows are not supported.\n", stderr);
        return EXIT_FAILURE;
    }
    if (options.list == LIST_NONE && options.delay > 0) {
        const time_t seconds = (time_t)options.delay;
        const long nanoseconds = (long)((options.delay - (double)seconds) * 1000000000.0);
        if (!sleep_for((struct timespec){.tv_sec = seconds, .tv_nsec = nanoseconds})) {
            return EXIT_FAILURE;
        }
    }

    X11 *x11 = x11_open();
    if (!x11) {
        return EXIT_FAILURE;
    }
    const bool ok = run(x11, &options);
    x11_close(x11);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
