# Hippo Man -- build from source.
#
#   make -j8          native desktop build        -> build/hippoman
#   make run          build and start it
#   make wasm         browser build (Emscripten)  -> build/web/
#   make serve        wasm, then serve it on http://localhost:8000
#   make windows      Windows .exe (MinGW-w64 cross-compile, see below)
#   make appimage     Linux AppImage (see packaging/appimage.sh)
#
# Needs a C99 compiler and SDL2 (development package):
#   Debian/Ubuntu/Mint:  sudo apt install build-essential libsdl2-dev
#   Fedora:              sudo dnf install gcc make SDL2-devel
#   Arch:                sudo pacman -S base-devel sdl2
#   macOS (Homebrew):    brew install sdl2
#   Windows (MSYS2 UCRT64 shell):
#                        pacman -S make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2
#
# No game data is in this tree or in anything it builds: the game reads your
# own ROM files when it runs.

CC      ?= cc
OUT     ?= build
OPT     ?= -O2
CFLAGS  ?= $(OPT)
CFLAGS  += -std=gnu99 -Iinclude -Isrc
LDLIBS  += -lm

SDL_CONFIG ?= sdl2-config
SDL_CFLAGS ?= $(shell $(SDL_CONFIG) --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS   ?= $(shell $(SDL_CONFIG) --libs   2>/dev/null || pkg-config --libs   sdl2 2>/dev/null)

SRCS := $(sort $(filter-out src/core/mm2_core.c,$(wildcard src/core/*.c))) \
        src/tools/mm2_asset_extract.c \
        src/platform/mm2_settings.c src/platform/sdl_rom_loader.c src/platform/sdl_main.c
HDRS := $(wildcard src/*/*.h src/*/*.inc include/*.h include/*/*.h)

.PHONY: all run clean
all: $(OUT)/hippoman

OBJS := $(SRCS:%.c=$(OUT)/obj/%.o)

$(OUT)/obj/%.o: %.c $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c $< -o $@

$(OUT)/hippoman: $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS) $(SDL_LIBS) $(LDLIBS)
	@echo "Built $@  -- run it, then load your ROMs from the menu (or drop them on the window)."

run: $(OUT)/hippoman
	$(OUT)/hippoman

# ── Windows ────────────────────────────────────────────────────────────────
# Cross-compiling from Linux needs mingw-w64 and SDL2's MinGW development
# package (https://github.com/libsdl-org/SDL/releases, SDL2-devel-2.x-mingw):
#   make windows SDL2_MINGW=/path/to/SDL2-2.x.y/x86_64-w64-mingw32
# From an MSYS2 shell on Windows, plain `make` works and gives build/hippoman.exe;
# `make windows WIN_CC=gcc SDL2_MINGW=/ucrt64` makes the same zip there.
WIN_CC      ?= x86_64-w64-mingw32-gcc
WIN_WINDRES ?= $(patsubst %gcc,%windres,$(WIN_CC))
SDL2_MINGW  ?= /usr/x86_64-w64-mingw32
WIN_OUT     := $(OUT)/windows
.PHONY: windows
windows:
	@test -f "$(SDL2_MINGW)/include/SDL2/SDL.h" || { \
	  echo "error: SDL2 for MinGW not found at SDL2_MINGW=$(SDL2_MINGW)"; \
	  echo "  get SDL2-devel-2.x-mingw from https://github.com/libsdl-org/SDL/releases"; \
	  echo "  and pass SDL2_MINGW=<it>/x86_64-w64-mingw32"; exit 1; }
	@mkdir -p $(WIN_OUT)/obj $(WIN_OUT)/HippoMan
	$(WIN_WINDRES) packaging/windows/hippoman.rc -O coff -o $(WIN_OUT)/obj/hippoman_res.o
	$(WIN_CC) $(OPT) -std=gnu99 -Iinclude -Isrc -I$(SDL2_MINGW)/include -I$(SDL2_MINGW)/include/SDL2 \
	    $(SRCS) $(WIN_OUT)/obj/hippoman_res.o \
	    -o $(WIN_OUT)/HippoMan/HippoMan.exe \
	    -L$(SDL2_MINGW)/lib -lmingw32 -lSDL2main -lSDL2 -lm -mwindows \
	    -static-libgcc
	cp $(SDL2_MINGW)/bin/SDL2.dll $(WIN_OUT)/HippoMan/
	cp packaging/README.txt $(WIN_OUT)/HippoMan/README.txt
	@echo "Built $(WIN_OUT)/HippoMan/  (HippoMan.exe + SDL2.dll)"

# ── Linux AppImage ─────────────────────────────────────────────────────────
.PHONY: appimage
appimage: $(OUT)/hippoman
	packaging/appimage.sh $(OUT)/hippoman $(OUT)

# ── Browser (WebAssembly) ──────────────────────────────────────────────────
# Needs Emscripten: https://emscripten.org/docs/getting_started/downloads.html
# (`source ~/emsdk/emsdk_env.sh` first, or pass EMCC=/path/to/emcc).
# The page is static: any web server works, nothing is uploaded anywhere.
EMSDK_DIR ?= $(HOME)/emsdk
EMCC ?= $(shell command -v emcc 2>/dev/null || \
                 ls $(EMSDK_DIR)/upstream/emscripten/emcc 2>/dev/null || echo emcc)
WASM_OUT := $(OUT)/web
.PHONY: wasm serve
wasm: $(WASM_OUT)/mm2.js
$(WASM_OUT)/mm2.js: $(SRCS) $(HDRS) web/index.html
	@command -v $(EMCC) >/dev/null 2>&1 || { \
	  echo "error: emcc not found -- install Emscripten and source emsdk_env.sh"; exit 1; }
	@mkdir -p $(WASM_OUT)
	$(EMCC) -std=gnu99 -O2 -Iinclude -Isrc $(SRCS) \
	    -sUSE_SDL=2 -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 \
	    -sSUPPORT_LONGJMP=emscripten \
	    -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=5MB \
	    -sINVOKE_RUN=0 -sEXIT_RUNTIME=0 -sFORCE_FILESYSTEM=1 \
	    -sEXPORTED_RUNTIME_METHODS=callMain,FS,ccall,cwrap \
	    -o $(WASM_OUT)/mm2.js
	cp web/index.html web/.htaccess $(WASM_OUT)/
	@echo "Built $(WASM_OUT)/  -- serve it with any static web server, e.g. make serve"

serve: wasm
	python3 -m http.server -d $(WASM_OUT) 8000

# ── HippoMan overlay art ───────────────────────────────────────────────────
# The overlay headers are committed; edit hippoman_images/*.png or
# hippoman_overlay_config.json and run this to regenerate them.
.PHONY: overlay
overlay:
	python3 tools/hippoman_profiles.py hippoman_overlay_config.json

clean:
	rm -rf $(OUT)
