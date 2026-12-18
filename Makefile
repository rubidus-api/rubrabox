# rubrabox build
#
# Native (MSYS2 MinGW64 on Windows):
#     make               release build -> rubrabox.exe and monmon.exe
#     make monmon        the Monitor Monitoring Tool alone -> monmon.exe
#     make debug         unoptimised build with symbols
#     make test          build and run the console tests
#     make clean
#
# Cross build (Linux/macOS with a mingw-w64 toolchain):
#     make CROSS=x86_64-w64-mingw32-
#
# Useful variables:
#     OUT=build          where object files and the exe are written (default: .)
#
# build.bat offers the same builds through an interactive menu on Windows; both
# read the source list from here so the two cannot drift apart.

CROSS   ?=
CC      := $(CROSS)gcc
WINDRES := $(CROSS)windres
PYTHON  ?= python3

OUT ?= .
EXE := $(OUT)/rubrabox.exe
# The Monitor Monitoring Tool (R1.26): a program of its own, released beside
# rubrabox.exe with the same version. It shares only the pure geometry unit.
MONMON_EXE := $(OUT)/monmon.exe

# The version is semantic and lives in VER.txt (vMAJOR.MINOR.PATCH); bump it
# there when cutting a release. The build stamp is the moment this build was
# made, shown in the About window - the version says what, the stamp says when.
VERSION_STRING := $(strip $(shell cat VER.txt))
VER_CORE  := $(subst v,,$(VERSION_STRING))
VER_MAJOR := $(word 1,$(subst ., ,$(VER_CORE)))
VER_MINOR := $(word 2,$(subst ., ,$(VER_CORE)))
VER_PATCH := $(word 3,$(subst ., ,$(VER_CORE)))
# Overridable so a release can carry the exact stamp written into the README:
#   BUILD_STAMP="2026-08-05 15:33 KST" make release
BUILD_STAMP ?= $(shell date '+%Y-%m-%d %H:%M %Z')

# Strict by default: the build is expected to stay warning-clean.
WARNING_FLAGS := -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wdouble-promotion \
                 -Wconversion -Wlogical-op -Wno-unused-parameter -Wno-overlength-strings

RELEASE_FLAGS := -O3 -flto=auto -s -DNDEBUG
DEBUG_FLAGS   := -g -O0 -DDEBUG

WIN_FLAGS := -mwindows -municode -static
LIBS := -lgdi32 -luser32 -lcomctl32 -ldwmapi -ladvapi32 -lshell32 -lole32 -loleaut32 \
        -luuid -lpsapi -lpdh -luuid -loleaut32 -lpathcch -lshlwapi -lshcore -lpropsys -limm32 \
        -lcomdlg32 -lsetupapi -lcfgmgr32

SRC := \
	src/rubrabox.c \
	src/rbx_globals.c \
	src/rbx_utils.c \
	src/rbx_audio.c \
	src/rbx_display.c \
	src/rbx_wmi.c \
	src/rbx_hpkeys.c \
	src/rbx_recbak.c src/rbx_recdev.c \
	src/rbx_glyph.c \
	src/rbx_shell.c \
	src/rbx_sysinfo.c \
	src/rbx_config.c \
	src/rbx_calc.c \
	src/rbx_timefmt.c \
	src/monmon_calc.c \
	src/rbx_clock.c \
	src/rbx_command.c \
	src/rbx_values.c \
	src/rbx_options.c \
	src/rbx_keys.c \
	src/rbx_tabs.c \
	src/rbx_caphook.c \
	src/widgets/rbx_floater.c \
	src/widgets/rbx_taskbox.c \
	src/widgets/rbx_toolbar.c \
	src/widgets/rbx_taskbox_menus.c \
	src/widgets/rbx_window_list.c \
	src/widgets/rbx_monitor.c \
	src/widgets/rbx_commandbox.c \
	src/widgets/rbx_note.c \
	src/widgets/rbx_clip.c \
	src/widgets/rbx_settings.c \
	src/widgets/rbx_tabbox.c \
	src/widgets/rbx_avbox.c \
	src/widgets/rbx_hilite.c \
	src/widgets/rbx_about.c

RES := $(OUT)/rubrabox_res.o

MONMON_SRC := src/monmon.c src/monmon_calc.c
MONMON_RES := $(OUT)/monmon_res.o
MONMON_LIBS := -lgdi32 -luser32

# The tests live in the private sibling and test/ is a link to them, so a public
# checkout has none and these targets do nothing there. They include the sources
# as "src/...", from the checkout root (-I.), because a "../src" written in a
# file behind a link would be resolved from where the file really is.
TESTS := $(wildcard test/*.c)
# Units free of Win32 also run on the build host, so their behaviour is checked
# even when no Windows runtime (or wine) is available.
HOST_TESTS := $(basename $(notdir $(filter test/test_calc.c test/test_relocate.c test/test_timefmt.c test/test_monmon.c,$(TESTS))))

.PHONY: all release debug monmon test test-compile test-host about clean help

all: release

release: MODE_FLAGS := $(RELEASE_FLAGS)
release: $(EXE) $(MONMON_EXE)

debug: MODE_FLAGS := $(DEBUG_FLAGS)
debug: $(EXE) $(MONMON_EXE)

monmon: MODE_FLAGS := $(RELEASE_FLAGS)
monmon: $(MONMON_EXE)

# The About dialog renders src/help.md, so the generated header is refreshed on
# every build rather than edited by hand.
about:
	@$(PYTHON) scripts/gen_about.py . || echo "[Warning] About text not regenerated."

$(RES): src/rubrabox.rc | $(OUT)
	$(WINDRES) src/rubrabox.rc -O coff -o $@ \
		-DRBX_RC_VER_MAJOR=$(VER_MAJOR) \
		-DRBX_RC_VER_MINOR=$(VER_MINOR) \
		-DRBX_RC_VER_PATCH=$(VER_PATCH) \
		-DRBX_RC_VER_MINOR_STR=$(VER_MINOR) \
		-DRBX_RC_VER_PATCH_STR=$(VER_PATCH)

$(EXE): about $(SRC) $(RES) | $(OUT)
	$(CC) -o $@ $(SRC) $(RES) $(WARNING_FLAGS) $(MODE_FLAGS) $(WIN_FLAGS) \
		-DRBX_VERSION_W=L\"$(VERSION_STRING)\" \
		'-DRBX_BUILD_STAMP_W=L"$(BUILD_STAMP)"' $(LIBS)
	@echo "build: OK ($@ $(VERSION_STRING), built $(BUILD_STAMP))"

RC_VER_FLAGS = -DRBX_RC_VER_MAJOR=$(VER_MAJOR) -DRBX_RC_VER_MINOR=$(VER_MINOR) -DRBX_RC_VER_PATCH=$(VER_PATCH) \
	-DRBX_RC_VER_MINOR_STR=$(VER_MINOR) -DRBX_RC_VER_PATCH_STR=$(VER_PATCH)

$(MONMON_RES): src/monmon.rc src/monmon.manifest src/rubrabox.ico VER.txt | $(OUT)
	$(WINDRES) src/monmon.rc -O coff -o $@ $(RC_VER_FLAGS)

$(MONMON_EXE): $(MONMON_SRC) src/monmon_calc.h $(MONMON_RES) | $(OUT)
	$(CC) -o $@ $(MONMON_SRC) $(MONMON_RES) $(WARNING_FLAGS) $(MODE_FLAGS) $(WIN_FLAGS) $(MONMON_LIBS)
	@echo "build: OK ($@ $(VERSION_STRING))"

$(OUT):
	@mkdir -p $(OUT)

# Every test compiles for Windows with the same warning set; the Win32-free ones
# also build and run natively so failures surface without a Windows host.
test: test-compile test-host

test-compile: | $(OUT)
	@for t in $(TESTS); do \
		n=$$(basename $$t .c); \
		$(CC) -I. -o $(OUT)/$$n.exe $$t $(WARNING_FLAGS) || exit 1; \
		echo "test compile: OK $$n"; \
	done

test-host: | $(OUT)
	@for n in $(HOST_TESTS); do \
		gcc -I. -o $(OUT)/$${n}_host test/$$n.c $(WARNING_FLAGS) -Wno-logical-op 2>/dev/null \
			|| gcc -I. -o $(OUT)/$${n}_host test/$$n.c || exit 1; \
		$(OUT)/$${n}_host || exit 1; \
		echo "test run (host): OK $$n"; \
	done

clean:
	rm -f $(EXE) $(RES) $(MONMON_RES) $(OUT)/*.exe $(OUT)/*_host

help:
	@echo "make [release|debug|test|clean]   CROSS=x86_64-w64-mingw32-   OUT=build"
