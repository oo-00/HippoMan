/* sdl_rom_loader.h -- LOAD ROMS: the player gives the port its games' ROM
 * files from inside the game, SDL and web alike.
 *
 * The screen (port_rom_loader.h's models, drawn in the port's own 3x5 font,
 * sdl_ui_font.h, so it needs no ROM) lists MM1 to MM6, loaded or missing,
 * and offers:
 *   SDL  a file browser (folders and .nes files, keys or pad, the last
 *        folder remembered), "scan a folder" (every ROM in it at once), and
 *        files dropped on the window at any time;
 *   web  the browser's own file picker (several files at once) and files
 *        dropped on the page; the page keeps them in IndexedDB.
 * Every file is identified by its content (port_rom_id.h), never its name;
 * an unknown one is refused with the reason.  A game loaded at the boot game
 * select is selectable at once; one loaded mid-game is bound when the boot
 * select next shows.  SDL remembers each file's path in the settings file
 * (MM2Settings.rom_path) for the next launch.
 *
 * The host (sdl_main.c) owns the games' ROM images and binds a file through
 * SdlRomHost.bind; nothing here knows a game's internals.
 */
#ifndef SDL_ROM_LOADER_H
#define SDL_ROM_LOADER_H

#include <SDL2/SDL.h>
#include <stddef.h>
#include <stdint.h>

#include "mm2_settings.h"

enum { SDL_ROM_FAILED = -1, SDL_ROM_BOUND = 0, SDL_ROM_PENDING = 1 };

typedef struct SdlRomHost {
    void *user;
    /* 1 if game (1-6) is loaded now. */
    int  (*have)(void *user, int game);
    /* Load the identified ROM of `game` at `path` now (SDL_ROM_BOUND), or
     * remember it for the boot select (SDL_ROM_PENDING), or fail with a
     * reason in msg (SDL_ROM_FAILED). */
    int  (*bind)(void *user, int game, const char *path, char *msg, size_t msg_len);
    MM2Settings  *settings;        /* rom_path / rom_dir kept here */
    int           save;            /* 0: never write the settings (a tape run) */
    int           boot;            /* the start-up screen: no game can run yet */
    SDL_Renderer *renderer;        /* NULL: headless (no screen; files still taken) */
    SDL_Texture  *texture;         /* 256x240 RGBA32, streaming */
    int           view_x;          /* where the 256 picture sits in the renderer's
                                    * logical width: 0, or the widescreen wing */
} SdlRomHost;

/* The screen, until BACK (or QUIT).  bg: the 256x240 RGBA picture to dim
 * behind it (NULL: black).  focus: a game (1-6) to put the cursor on, e.g.
 * the greyed one picked on the boot select, else 0.  Files already queued
 * (dropped) are taken first.  Returns 1 if the player asked to quit. */
int  sdl_rom_loader_run(SdlRomHost *h, const uint8_t *bg, int focus);

/* A file dropped on the window (SDL_DROPFILE) or chosen in the page's picker,
 * for the loader to take; and whether any are waiting (the web page's are
 * collected here too). */
void sdl_rom_queue(const char *path);
int  sdl_rom_queue_waiting(void);

/* Take one file: identify it, load or remember it, keep its path.  Returns
 * its game (1-6), or 0 with the reason in the screen's log. */
int  sdl_rom_take_file(SdlRomHost *h, const char *path);

/* Every recognised ROM in a folder (by content; files up to 1 MB), the best
 * dump of each game.  Returns how many games it loaded or remembered. */
int  sdl_rom_scan_dir(SdlRomHost *h, const char *dir);

/* Bumped whenever a game becomes loaded: the boot select redraws. */
unsigned sdl_rom_generation(void);

/* The ROMs taken mid-game (SDL_ROM_PENDING), bound now: the boot select
 * calls it as it shows. */
void sdl_rom_bind_pending(SdlRomHost *h);

/* Where to look for a game's ROM at start-up: `explicit_path` (the command
 * line, or its MM2_MMn_ROM) when given -- missing or not, it wins; else
 * `def` (e.g. "mm3.nes") when it is in the working directory; else the path
 * the settings file remembers when that file is still there (not in a tape
 * run: a replay is a measurement); else `def`. */
const char *sdl_rom_startup_path(int game, const char *explicit_path, const char *def);

/* No ROM of any game to start with: a window of its own with the LOAD ROMS
 * screen (drop files on it, or browse), until the player gives some and
 * goes BACK.  Headless (SDL_VIDEODRIVER=dummy, MM2_HEADLESS):
 * MM2_LOADER_SCAN=<dir> scans that folder instead, else a message.
 * Returns how many games were given (0: quit, or none; the reason is on
 * stderr); sdl_rom_bootstrap_path says where each one is. */
int         sdl_rom_bootstrap(void);
const char *sdl_rom_bootstrap_path(int game);        /* NULL: not given */

/* MM2_LOADER_SCAN=<dir>: the loader's SCAN A FOLDER, run once without a
 * screen (a test's).  No-op when unset or already run. */
void sdl_rom_env_scan(SdlRomHost *h);

#endif /* SDL_ROM_LOADER_H */
