# monhop

Move an existing X11 or XWayland window to another monitor on Linux. `monhop` is
written in C23 and talks directly to the X server and window manager; it does
not require Python or launch `xrandr` or any other helper command.

## Motivation

`monhop` started as a workaround for a multi-monitor GNOME setup where some
game windows couldn't be dragged to another monitor. It asks the current
window manager to move the existing X11/XWayland window without restarting the
game or running it inside a separate compositor.

## Install a prebuilt release

Download the Linux x86-64 archive and its `SHA256SUMS` from
[Releases](https://github.com/V9EQ/monhop/releases/latest). The binary requires
glibc 2.38+, libstdc++ with `GLIBCXX_3.4.30`, and the X11, Xinerama, and RandR
runtime libraries. ICU is linked in, so there is no separate ICU package to
install. If your system doesn't meet those requirements, build from source.

Run `sha256sum -c SHA256SUMS` in the download directory, extract the archive,
then run `install -Dm755 monhop "$HOME/.local/bin/monhop"` from the extracted
folder.

## Build and install from source

You need a compiler with C23 support (GCC 15+ or Clang 19+), GNU Make,
`pkg-config`, and the development headers for Xlib, Xinerama, RandR 1.5+, and
ICU. On Arch Linux the packages are `base-devel libx11 libxinerama libxrandr icu`;
on Debian/Ubuntu the library packages are `libx11-dev libxinerama-dev
libxrandr-dev libicu-dev`. Use a recent enough compiler (`make CC=clang` to
select Clang).

```sh
make
make check
make install
```

`make install` puts `monhop` in `~/.local/bin` by default; make sure this directory
is on your `PATH`. Override `PREFIX`, `BINDIR`, or `DESTDIR` as needed. To run
without installing, use `./build/monhop`. `make uninstall` removes only the
installed `monhop` binary.

## Usage

```sh
monhop --version                            # Show the version; no display required
monhop --list                               # List monitor indices and names
monhop --titles                             # List window IDs and titles
monhop --window-ids                         # Print just the window IDs, one per line
monhop                                      # Move the active window to the next monitor
monhop DP-1 --wait 2                         # Give yourself time to focus the game
monhop 1 --title 'Counter-Strike' --dry-run  # Preview a move without sending it
monhop DP-1 --window-id 0x2a00003             # Select a specific managed X11 window
```

The monitor selector is an exact connector name or an index from `--list`.
`next` (the default) advances in Xinerama order and wraps around. If a window
spans multiple monitors, its source is the one with the largest overlap. Ties
go to the lowest index. A windowed move keeps the current size and attempts to
preserve the offset from the source monitor, clamped to the destination.

Without a window selector, `monhop` uses the active X11 window. `--titles` shows
managed X11/XWayland windows as a hexadecimal ID and a quoted title. Pick a
unique part of the title for `--title` (matching is case-insensitive), or copy its
ID into `--window-id` if the title is empty or shared by several windows. Native
Wayland windows are not listed. `--window-id` accepts decimal or hexadecimal
IDs. `--title` and `--window-id` cannot be used together. `--wait` accepts 0–60
seconds, including fractions. Use `monhop --help` for all options.

Exit status: `0` on success (including `--dry-run` and an already-on-target
window), `1` on a display, selection, or move error, and `2` on invalid arguments.

## Compatibility and troubleshooting

- Run inside the graphical session with `DISPLAY` set. Native Wayland windows
  are not supported; XWayland windows can work if the compositor exposes the
  relevant X11 window-manager properties and honors the move requests.
- An active Xinerama extension is required. RandR supplies connector names by
  matching monitor geometry. If names are unavailable or ambiguous, use indices
  from `--list`.
- The window manager must advertise and honor `_NET_MOVERESIZE_WINDOW` for
  windowed moves or `_NET_WM_FULLSCREEN_MONITORS` for fullscreen moves. The tool
  checks window geometry for up to about two seconds after sending the request.
  Some games or window managers ignore or undo a move; try windowed mode
  (`Alt+Enter` in many games) if fullscreen does not work.

## Development

`src/main.c` handles the CLI and move verification, `src/geometry.c` contains
monitor selection and positioning, `src/x11.c` handles Xlib and the EWMH
protocol, and `src/title.c` handles Unicode title matching. `make check` tests
geometry, Unicode, and CLI behavior without a display. To smoke-test your
session without moving a window, use `monhop --list` and `monhop --dry-run`.

```sh
make check CC=clang BUILD_DIR=build-sanitize \
  CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
```

Licensed under the [MIT License](LICENSE).
