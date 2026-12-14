PREFIX ?= $(HOME)/.local
BINDIR ?= $(PREFIX)/bin
BUILD_DIR ?= build
PKG_CONFIG ?= pkg-config
INSTALL ?= install

PACKAGES := x11 xinerama xrandr icu-uc
PKG_CFLAGS = $(shell $(PKG_CONFIG) --cflags $(PACKAGES))
PKG_LIBS = $(shell $(PKG_CONFIG) --libs $(PACKAGES))
CFLAGS ?= -O2 -g
MONHOP_CPPFLAGS := -D_POSIX_C_SOURCE=200809L -Isrc
MONHOP_CFLAGS := -std=c23 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes

PROGRAM := $(BUILD_DIR)/monhop
UNIT_TEST := $(BUILD_DIR)/test-monhop
OBJECTS := $(addprefix $(BUILD_DIR)/src/,main.o geometry.o title.o x11.o)
TEST_OBJECTS := $(BUILD_DIR)/tests/test-monhop.o $(BUILD_DIR)/src/geometry.o $(BUILD_DIR)/src/title.o

.PHONY: all check-deps check install uninstall clean
all: $(PROGRAM)

check-deps:
	$(PKG_CONFIG) --print-errors --exists $(PACKAGES) 'xrandr >= 1.5'

$(BUILD_DIR)/%.o: %.c | check-deps
	@mkdir -p "$(@D)"
	$(CC) $(MONHOP_CPPFLAGS) $(PKG_CFLAGS) $(CPPFLAGS) $(MONHOP_CFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

$(PROGRAM): $(OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o "$@" $^ $(PKG_LIBS) $(LDLIBS)

$(UNIT_TEST): $(TEST_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o "$@" $^ $(PKG_LIBS) $(LDLIBS)

check: $(PROGRAM) $(UNIT_TEST)
	"$(UNIT_TEST)"
	sh tests/cli.sh "$(PROGRAM)"

install: $(PROGRAM)
	$(INSTALL) -d "$(DESTDIR)$(BINDIR)"
	$(INSTALL) -m 0755 "$(PROGRAM)" "$(DESTDIR)$(BINDIR)/monhop"

uninstall:
	rm -f -- "$(DESTDIR)$(BINDIR)/monhop"

clean:
	rm -rf -- "$(BUILD_DIR)"

-include $(sort $(OBJECTS:.o=.d) $(TEST_OBJECTS:.o=.d))
