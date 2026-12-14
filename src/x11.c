#include "x11.h"
#include "title.h"

#include <X11/Xatom.h>
#include <X11/extensions/Xinerama.h>
#include <X11/extensions/Xrandr.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct X11 {
    Display *display;
    Window root;
    Atom clients, active, name, state, fullscreen, supported, fullscreen_monitors, moveresize;
};

typedef struct {
    unsigned char *data;
    unsigned long count;
    int format;
} Property;

// Xlib reports protocol errors through a process-wide handler. This CLI owns
// one connection and issues requests on one thread. Windows can disappear at
// any point; handle failed replies rather than letting Xlib terminate the CLI.
static unsigned char protocol_error;

static int on_x_error(Display *display, XErrorEvent *event)
{
    (void)display;
    protocol_error = event->error_code;
    return 0;
}

X11 *x11_open(void)
{
    Display *display = XOpenDisplay(nullptr);
    if (!display) {
        fputs("monhop: Cannot open the X11/XWayland display. Run from the graphical session.\n",
              stderr);
        return nullptr;
    }
    XSetErrorHandler(on_x_error);

    enum { CLIENTS, ACTIVE, NAME, STATE, FULLSCREEN, SUPPORTED, FULLSCREEN_MONITORS, MOVE, N_ATOMS };
    char *names[N_ATOMS] = {
        [CLIENTS] = "_NET_CLIENT_LIST", [ACTIVE] = "_NET_ACTIVE_WINDOW",
        [NAME] = "_NET_WM_NAME", [STATE] = "_NET_WM_STATE",
        [FULLSCREEN] = "_NET_WM_STATE_FULLSCREEN", [SUPPORTED] = "_NET_SUPPORTED",
        [FULLSCREEN_MONITORS] = "_NET_WM_FULLSCREEN_MONITORS", [MOVE] = "_NET_MOVERESIZE_WINDOW",
    };
    Atom atoms[N_ATOMS];
    if (!XInternAtoms(display, names, N_ATOMS, False, atoms)) {
        fputs("monhop: Cannot look up EWMH atoms.\n", stderr);
        XCloseDisplay(display);
        return nullptr;
    }

    X11 *x11 = malloc(sizeof *x11);
    if (!x11) {
        fputs("monhop: Out of memory.\n", stderr);
        XCloseDisplay(display);
        return nullptr;
    }
    *x11 = (X11){.display = display, .root = DefaultRootWindow(display),
                 .clients = atoms[CLIENTS], .active = atoms[ACTIVE], .name = atoms[NAME],
                 .state = atoms[STATE], .fullscreen = atoms[FULLSCREEN], .supported = atoms[SUPPORTED],
                 .fullscreen_monitors = atoms[FULLSCREEN_MONITORS], .moveresize = atoms[MOVE]};
    return x11;
}

void x11_close(X11 *x11)
{
    XCloseDisplay(x11->display);
    free(x11);
}

static bool get_property(const X11 *x11, Window window, Atom name, Atom expected,
                         Property *prop)
{
    constexpr long limit = 16384; // 64 KiB of wire data, in 32-bit units.
    *prop = (Property){0};
    Atom type;
    unsigned long remaining;
    const int status = XGetWindowProperty(x11->display, window, name, 0, limit, False,
                                          expected, &type, &prop->format, &prop->count,
                                          &remaining, &prop->data);
    if (status != Success || remaining != 0
        || (type != None && expected != AnyPropertyType && type != expected)) {
        if (prop->data) {
            XFree(prop->data);
        }
        *prop = (Property){0};
        return false;
    }
    return true;
}

static void release_property(Property prop)
{
    if (prop.data) {
        XFree(prop.data);
    }
}

static bool contains_id(Property prop, unsigned long id)
{
    // Xlib expands protocol format-32 items to native longs (including on LP64).
    if (prop.format == 32) {
        const unsigned long *items = (const unsigned long *)(const void *)prop.data;
        for (unsigned long i = 0; i < prop.count; ++i) {
            if (items[i] == id) {
                return true;
            }
        }
    }
    return false;
}

void x11_free_monitors(Monitor *monitors, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = 0; j < monitors[i].name_count; ++j) {
            free(monitors[i].names[j]);
        }
        free(monitors[i].names);
    }
    free(monitors);
}

static bool add_name(Monitor *monitor, const char *name, size_t length)
{
    if (length == 0) {
        return true;
    }
    for (size_t i = 0; i < monitor->name_count; ++i) {
        const char *existing = monitor->names[i];
        if (strlen(existing) == length && memcmp(existing, name, length) == 0) {
            return true;
        }
    }
    size_t count, bytes;
    if (ckd_add(&count, monitor->name_count, 1) || ckd_mul(&bytes, count, sizeof(char *))) {
        return false;
    }
    char *copy = strndup(name, length);
    if (!copy) {
        return false;
    }
    char **names = realloc(monitor->names, bytes);
    if (!names) {
        free(copy);
        return false;
    }
    monitor->names = names;
    names[monitor->name_count++] = copy;
    return true;
}

static bool add_randr_names(const X11 *x11, Monitor *monitors, size_t count)
{
    int major, minor;
    if (!XRRQueryVersion(x11->display, &major, &minor)
        || major < 1 || (major == 1 && minor < 5)) {
        return true;
    }
    int nrandr = 0;
    XRRMonitorInfo *randr = XRRGetMonitors(x11->display, x11->root, True, &nrandr);
    if (!randr) {
        return true; // Connector names are optional; Xinerama indices still work.
    }
    XRRScreenResources *resources = XRRGetScreenResourcesCurrent(x11->display, x11->root);
    bool ok = true;
    for (int j = 0; ok && j < nrandr; ++j) {
        const XRRMonitorInfo *info = &randr[j];
        for (size_t i = 0; ok && i < count; ++i) {
            Monitor *monitor = &monitors[i];
            const Rect rect = monitor->bounds;
            // RandR monitor ordering need not match the Xinerama ordering.
            if (rect.x != info->x || rect.y != info->y
                || rect.width != info->width || rect.height != info->height) {
                continue;
            }
            char *label = info->name != None ? XGetAtomName(x11->display, info->name) : nullptr;
            if (label) {
                ok = add_name(monitor, label, strlen(label));
                XFree(label);
            }
            for (int k = 0; ok && resources && k < info->noutput; ++k) {
                XRROutputInfo *output = XRRGetOutputInfo(x11->display, resources, info->outputs[k]);
                if (output) {
                    if (output->name && output->nameLen > 0) {
                        ok = add_name(monitor, output->name, (size_t)output->nameLen);
                    }
                    XRRFreeOutputInfo(output);
                }
            }
        }
    }
    if (resources) {
        XRRFreeScreenResources(resources);
    }
    XRRFreeMonitors(randr);
    return ok;
}

bool x11_monitors(const X11 *x11, Monitor **monitors, size_t *count)
{
    int n = 0;
    XineramaScreenInfo *screens = XineramaQueryScreens(x11->display, &n);
    if (!screens || n <= 0) {
        if (screens) {
            XFree(screens);
        }
        fputs("monhop: Xinerama did not report any monitors.\n", stderr);
        return false;
    }

    const size_t size = (size_t)n;
    Monitor *result = calloc(size, sizeof *result);
    if (result) {
        for (size_t i = 0; i < size; ++i) {
            const XineramaScreenInfo *screen = &screens[i];
            result[i].bounds = (Rect){screen->x_org, screen->y_org, screen->width, screen->height};
        }
    }
    XFree(screens);
    if (!result || !add_randr_names(x11, result, size)) {
        if (result) {
            x11_free_monitors(result, size);
        }
        fputs("monhop: Out of memory reading the monitor list.\n", stderr);
        return false;
    }
    *monitors = result;
    *count = size;
    return true;
}

static bool get_clients(const X11 *x11, Property *clients)
{
    if (!get_property(x11, x11->root, x11->clients, XA_WINDOW, clients)
        || clients->format != 32) {
        release_property(*clients);
        fputs("monhop: Cannot read the window manager's X11 client list.\n", stderr);
        return false;
    }
    return true;
}

static size_t title_length(Property prop)
{
    if (prop.format != 8) {
        return 0;
    }
    size_t length = (size_t)prop.count;
    while (length > 0 && prop.data[length - 1] == '\0') {
        --length;
    }
    return length;
}

static size_t get_title(const X11 *x11, Window window, Property *title)
{
    get_property(x11, window, x11->name, AnyPropertyType, title);
    const size_t length = title_length(*title);
    if (length > 0) {
        return length;
    }
    release_property(*title);
    get_property(x11, window, XA_WM_NAME, AnyPropertyType, title);
    return title_length(*title);
}

bool x11_list_windows(const X11 *x11, bool show_titles)
{
    Property clients;
    if (!get_clients(x11, &clients)) {
        return false;
    }
    const Window *ids = (const Window *)(const void *)clients.data;
    for (unsigned long i = 0; i < clients.count; ++i) {
        printf("%#lx", ids[i]);
        if (show_titles) {
            Property title;
            const size_t length = get_title(x11, ids[i], &title);
            putchar('\t');
            title_print(stdout, title.data, length);
            release_property(title);
        }
        putchar('\n');
    }
    release_property(clients);
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fputs("monhop: Cannot write the window list.\n", stderr);
        return false;
    }
    return true;
}

static bool find_title(const X11 *x11, Property clients, const char *query, Window *window)
{
    FoldedTitle needle;
    if (!title_fold(query, strlen(query), &needle)) {
        fputs("monhop: Cannot case-fold the title selector.\n", stderr);
        return false;
    }
    const Window *ids = (const Window *)(const void *)clients.data;
    Window selected = None;
    size_t matches = 0;
    bool ok = true;
    for (unsigned long i = 0; i < clients.count; ++i) {
        Property title;
        const size_t length = get_title(x11, ids[i], &title);
        if (length == 0) {
            release_property(title);
            continue;
        }
        FoldedTitle folded;
        ok = title_fold((const char *)title.data, length, &folded);
        release_property(title);
        if (!ok) {
            break;
        }
        const bool match = title_contains(folded, needle);
        free(folded.text);
        if (match) {
            ++matches;
            if (matches == 1) {
                selected = ids[i];
            } else {
                if (matches == 2) {
                    fprintf(stderr, "monhop: Multiple X11 titles match; use --window-id: %#lx", selected);
                }
                fprintf(stderr, ", %#lx", ids[i]);
            }
        }
    }
    free(needle.text);
    if (matches > 1) {
        fputc('\n', stderr);
    }
    if (!ok) {
        fputs("monhop: Cannot case-fold a window title.\n", stderr);
    } else if (matches == 0) {
        fputs("monhop: No managed X11/XWayland window matches that title.\n", stderr);
    }
    if (!ok || matches != 1) {
        return false;
    }
    *window = selected;
    return true;
}

bool x11_select_window(const X11 *x11, const char *title, uint32_t id, Window *window)
{
    Property clients;
    if (!get_clients(x11, &clients)) {
        return false;
    }
    if (title) {
        const bool found = find_title(x11, clients, title, window);
        release_property(clients);
        return found;
    }

    Window selected = id;
    if (selected == None) {
        Property active;
        if (get_property(x11, x11->root, x11->active, XA_WINDOW, &active)
            && active.format == 32 && active.count > 0) {
            selected = *(const Window *)(const void *)active.data;
        }
        release_property(active);
    }
    const bool managed = selected != None && contains_id(clients, selected);
    release_property(clients);
    if (!managed) {
        fputs("monhop: No matching managed X11/XWayland window. Use --title or focus the game first.\n",
              stderr);
        return false;
    }
    *window = selected;
    return true;
}

bool x11_window_bounds(const X11 *x11, Window window, Rect *bounds)
{
    Window root, child;
    int x, y;
    unsigned int width, height, border, depth;
    if (!XGetGeometry(x11->display, window, &root, &x, &y, &width, &height, &border, &depth)
        || root != x11->root
        || !XTranslateCoordinates(x11->display, window, root, 0, 0, &x, &y, &child)) {
        fputs("monhop: Cannot locate the X11 window; it may have closed.\n", stderr);
        return false;
    }
    // The wire protocol represents width and height as 16-bit unsigned values.
    *bounds = (Rect){x, y, (int)width, (int)height};
    return true;
}

bool x11_is_fullscreen(const X11 *x11, Window window, bool *fullscreen)
{
    Property state;
    if (!get_property(x11, window, x11->state, XA_ATOM, &state)) {
        fputs("monhop: Cannot determine the window's fullscreen state.\n", stderr);
        return false;
    }
    *fullscreen = contains_id(state, x11->fullscreen);
    release_property(state);
    return true;
}

bool x11_move(const X11 *x11, Window window, bool fullscreen, size_t target, Point position)
{
    const Atom message = fullscreen ? x11->fullscreen_monitors : x11->moveresize;
    Property supported;
    const bool available = get_property(x11, x11->root, x11->supported, XA_ATOM, &supported)
                           && contains_id(supported, message);
    release_property(supported);
    if (!available) {
        fprintf(stderr, "monhop: The window manager does not advertise %s.\n",
                fullscreen ? "_NET_WM_FULLSCREEN_MONITORS" : "_NET_MOVERESIZE_WINDOW");
        return false;
    }

    XEvent event = {.xclient = {.type = ClientMessage, .display = x11->display, .window = window,
                                .message_type = message, .format = 32}};
    constexpr long source_pager = 2;
    if (fullscreen) {
        // Top, bottom, left, and right edges all belong to the same monitor.
        for (size_t edge = 0; edge < 4; ++edge) {
            event.xclient.data.l[edge] = (long)target;
        }
        event.xclient.data.l[4] = source_pager;
    } else {
        // EWMH flags: supply X and Y only, preserving the current size.
        constexpr long position_flags = (1L << 8) | (1L << 9);
        event.xclient.data.l[0] = StaticGravity | position_flags | (source_pager << 12);
        event.xclient.data.l[1] = (long)position.x;
        event.xclient.data.l[2] = (long)position.y;
    }
    protocol_error = 0;
    const Status sent = XSendEvent(x11->display, x11->root, False,
                                   SubstructureNotifyMask | SubstructureRedirectMask, &event);
    XSync(x11->display, False);
    if (!sent || protocol_error != 0) {
        fputs("monhop: Cannot send the move request to the window manager.\n", stderr);
        return false;
    }
    return true;
}
