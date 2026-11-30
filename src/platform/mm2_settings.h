/*
 * mm2_settings.h — user-configurable input bindings and audio volume.
 *
 * The ROM's joypad byte has eight bits; the port adds two turbo actions that
 * pulse B/A on alternating frames.  Each action carries up to
 * MM2_BINDS_PER_ACTION bindings and fires when ANY of them is active, so a key
 * and a pad button can drive the same action without special-casing either.
 *
 * Pad bindings address the RAW SDL_Joystick (button/axis/hat index) rather than
 * SDL_GameController's abstract buttons: that way a pad SDL has no mapping for
 * is still fully bindable.  When SDL *does* recognise the pad, the defaults are
 * derived from its controller mapping (see mm2_settings_pad_defaults), so a
 * recognised pad works out of the box and an unrecognised one works after the
 * player binds it.
 *
 * Persistence is a small text file (see mm2_settings_path); the browser build
 * stores the same text in localStorage.
 */
#ifndef MM2_SETTINGS_H
#define MM2_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include <SDL2/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Joypad actions come first and are the only ones that reach the ROM's joypad
 * byte; the UI actions after them are edge-triggered host commands.  Keep
 * MM2_ACT_PAD_COUNT as the boundary. */
typedef enum {
    MM2_ACT_UP = 0,
    MM2_ACT_DOWN,
    MM2_ACT_LEFT,
    MM2_ACT_RIGHT,
    MM2_ACT_B,
    MM2_ACT_A,
    MM2_ACT_START,
    MM2_ACT_SELECT,
    MM2_ACT_TURBO_B,
    MM2_ACT_TURBO_A,
    MM2_ACT_PAD_COUNT,

    MM2_ACT_MENU = MM2_ACT_PAD_COUNT,
    MM2_ACT_MUTE,
    MM2_ACT_VOL_DOWN,
    MM2_ACT_VOL_UP,
    MM2_ACT_HIPPO,
    MM2_ACT_NOFLICKER,
    MM2_ACT_COUNT
} MM2Action;

/* Which pad inputs feed the four directions.  A stick and a d-pad are the one
 * case where two pad bindings on the same action are wanted at once, so they
 * live in separate slots and this chooses which are read. */
typedef enum {
    MM2_DIRS_DPAD = 0,
    MM2_DIRS_STICK,
    MM2_DIRS_BOTH
} MM2DirSource;

#define MM2_BINDS_PER_ACTION 4

typedef enum {
    MM2_BIND_NONE = 0,
    MM2_BIND_KEY,        /* code = SDL_Scancode                         */
    MM2_BIND_BUTTON,     /* code = joystick button index                */
    MM2_BIND_AXIS,       /* code = axis index, dir = -1 or +1           */
    MM2_BIND_HAT         /* code = hat index,  dir = SDL_HAT_* bit mask */
} MM2BindKind;

typedef struct {
    uint8_t kind;
    int16_t code;
    int16_t dir;
} MM2Bind;

#define MM2_WINDOW_SCALE_MAX 8

/* The widescreen picture (docs/WIDESCREEN_PLAN.md): 16:9 at the NES's 224
 * visible lines is 400 wide, the 256 picture centred with a 72-pixel wing on
 * each side. */
#define MM2_WIDE_W    400
#define MM2_WIDE_WING 72
enum {
    MM2_SCREEN_STANDARD = 0,   /* the NES's 256x224, as ever                */
    MM2_SCREEN_WIDE,           /* 400x224; spawns as the NES (display only) */
    MM2_SCREEN_WIDE_SPAWN,     /* 400x224; spawns at the wide edges         */
    MM2_SCREEN_COUNT
};

#define MM2_ROM_SLOTS    7        /* rom_path[1..6]: MM1..MM6 */
#define MM2_ROM_PATH_MAX 1024

typedef struct {
    MM2Bind binds[MM2_ACT_COUNT][MM2_BINDS_PER_ACTION];
    int     volume;      /* 0..100 master volume                        */
    int     muted;       /* nonzero = output silenced, volume retained  */
    int     pad_dirs;    /* MM2DirSource: which pad inputs steer         */
    int     no_sprite_limit; /* nonzero = draw past the NES's 64-sprite OAM
                              * instead of letting LCC77 drop sprites; kills
                              * the sprite flicker.  Display-only -- see
                              * MM2FrameState.spr_nolimit.  In the lifts (MM1,
                              * MM3-MM6) it also lifts the 8-per-line limit
                              * (mm3_video_nolimit, mm3_video.h).  DEFAULT ON;
                              * set it to 0 for hardware-accurate flicker. */
    int     last_game;   /* PortGame last picked on the boot game-select
                          * screen (port_game_select.h); MM2 by default */
    int     crt;         /* nonzero = the CRT filter (scanlines, glow, an
                          * aperture mask) over the picture; display-only,
                          * off by default */
    int     hippo;       /* nonzero = the hippo head over Mega Man's
                          * (hippoman_overlay.h); display-only, on by
                          * default */
    int     window_scale; /* the window: 0 = AUTO (the largest whole
                           * multiple of 256x224 that fits the screen), or
                           * 1..MM2_WINDOW_SCALE_MAX times; desktop only */
    int     fullscreen;  /* nonzero = fullscreen (the desktop's mode, the
                          * picture letterboxed); desktop only */
    int     widescreen;  /* MM2_SCREEN_*: the picture's width and where
                          * enemies spawn (docs/WIDESCREEN_PLAN.md);
                          * STANDARD by default */
    /* The games' ROM files as the player last loaded them from the LOAD ROMS
     * screen or a drop (sdl_rom_loader.h), [1..6] = MM1..MM6, and the folder
     * its browser was last in.  "" = none.  Absolute paths; the next launch
     * looks there when a ROM is not on the command line (or its MM2_MMn_ROM)
     * or in the working directory.  A path whose file has gone simply leaves
     * that game missing.  Unused by the web build (its ROMs live in the
     * browser's IndexedDB). */
    char    rom_path[MM2_ROM_SLOTS][MM2_ROM_PATH_MAX];
    char    rom_dir[MM2_ROM_PATH_MAX];
} MM2Settings;

/* Axis magnitude (0..32767) past which an axis binding counts as pressed.
 * Triggers rest at -32768 and travel to +32767, sticks rest near 0; a single
 * signed threshold handles both because the binding records a direction. */
#define MM2_AXIS_ON 12000

/* Keyboard-only defaults (the historical hardcoded layout). */
void mm2_settings_defaults(MM2Settings *s);

/* Fill in pad bindings for `pad` derived from its SDL_GameController mapping,
 * translated to raw joystick indices.  Only fills empty slots, so it never
 * discards a binding the player made.  No-op when pad is NULL. */
void mm2_settings_pad_defaults(MM2Settings *s, SDL_GameController *pad);

/* Absolute path of the settings file, or NULL when there is no filesystem to
 * write to (browser build).  Returns a pointer to a static buffer. */
const char *mm2_settings_path(void);

/* Load into *s (defaults first, then whatever the store overrides).  Returns 1
 * if a stored configuration was found, 0 if the defaults were used. */
int  mm2_settings_load(MM2Settings *s);
int  mm2_settings_save(const MM2Settings *s);

/* "UP", "TURBO B", ... — stable, uppercase, safe for the 3x5 menu font. */
const char *mm2_action_name(MM2Action a);

/* Human-readable binding, e.g. "X", "PAD 2", "AXIS 5+", "HAT 0 UP", "-". */
void mm2_bind_name(const MM2Bind *b, char *out, size_t out_len);

/* Every binding of `a`, joined with " / ", or "-" when unbound. */
void mm2_action_binds_name(const MM2Settings *s, MM2Action a,
                           char *out, size_t out_len);

/* Bind `b` to action `a`.
 *
 * A new binding REPLACES the action's existing binding of the same class rather
 * than joining it, so re-binding A to pad Y leaves A on Y alone -- not on both A
 * and Y -- while the keyboard binding survives untouched.  The classes are:
 * keyboard, digital pad (button/hat) and analog pad (axis).  For the four
 * directions those last two are kept separate so a d-pad and a stick can drive
 * the same direction at once (see MM2DirSource); for every other action any pad
 * input replaces any other.
 *
 * The binding is also removed from every OTHER action first, so one physical
 * input never drives two things. */
void mm2_settings_bind(MM2Settings *s, MM2Action a, const MM2Bind *b);

/* True when this binding should be read given the current pad-direction source
 * (always true for keyboard bindings and for non-direction actions). */
int  mm2_bind_enabled(const MM2Settings *s, MM2Action a, const MM2Bind *b);

/* The game window as the settings ask for it: the scale window_scale gives
 * (AUTO: the largest whole multiple of 256x224 that fits the display's
 * usable area, at least 1, at most 4 -- a big window on a big screen, never one
 * bigger than the screen), and the SDL_CreateWindow flags (resizable;
 * fullscreen-desktop when asked).  Needs SDL's video subsystem up.  The
 * browser build's canvas is the page's business: 3x, no flags. */
void mm2_window_geometry(const MM2Settings *s, int *w, int *h, Uint32 *flags);

/* The picture's width in NES pixels: 256, or MM2_WIDE_W in widescreen.  The
 * height is always the NES's visible 224. */
int  mm2_view_w(const MM2Settings *s);
/* The same applied to an open window (the settings menu's WINDOW SIZE and
 * FULLSCREEN), re-centred.  No-op in the browser build. */
void mm2_window_apply(SDL_Window *win, const MM2Settings *s);

/* "D-PAD", "STICK", "BOTH". */
const char *mm2_dir_source_name(int src);
void mm2_settings_clear(MM2Settings *s, MM2Action a);

#ifdef __cplusplus
}
#endif
#endif /* MM2_SETTINGS_H */
