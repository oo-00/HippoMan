/* port_rom_loader.h -- the LOAD ROMS screen's models: its list and its
 * file browser.
 *
 * NOT ROM content: the port's own screen, where a player gives it the games'
 * ROM files from inside the game (the boot select's LOAD ROMS row, a greyed
 * game picked there, the settings menu's LOAD ROMS, or a file dropped on the
 * window).  Pure: the lists, the cursor and what a press does.  The host
 * draws them (in the port's own 3x5 font: nothing here needs a ROM, so the
 * screen works before any is loaded), reads directories, and loads the files.
 *
 * The games are treated alike, MM1 to MM6 (port_rom_id.h): the list shows
 * each one loaded or missing, whatever subset the player owns.
 */
#ifndef PORT_ROM_LOADER_H
#define PORT_ROM_LOADER_H

#include <stddef.h>
#include <stdint.h>

#include "core/port_rom_id.h"

/* A game's state on the list. */
enum {
    PORT_RL_MISSING = 0,
    PORT_RL_LOADED,
    PORT_RL_PENDING            /* identified and remembered; bound when the boot
                                  game select next shows (loaded mid-game) */
};

/* Rows.  A game row's action loads a file for it; the others are actions. */
enum {
    PORT_RL_ROW_GAME = 0,
    PORT_RL_ROW_BROWSE,        /* SDL: the file browser */
    PORT_RL_ROW_SCAN,          /* SDL: the browser, to pick a folder to scan */
    PORT_RL_ROW_PICK,          /* web: the browser's own file picker */
    PORT_RL_ROW_FORGET,        /* forget the remembered ROMs (paths / stored files) */
    PORT_RL_ROW_BACK,          /* back (QUIT on the start-up screen) */
    PORT_RL_ROW_GAP            /* a blank line: the cursor skips it */
};

/* init flags */
#define PORT_RL_WEB   0x01u    /* the web build: CHOOSE FILES, no browser */
#define PORT_RL_BOOT  0x02u    /* the start-up screen (no game can run yet): BACK is QUIT */

/* What a press asks of the host. */
typedef enum {
    PORT_RL_ACT_NONE = 0,
    PORT_RL_ACT_LOAD,          /* a game row: pick a file (for *game) */
    PORT_RL_ACT_BROWSE,
    PORT_RL_ACT_SCAN,
    PORT_RL_ACT_PICK,
    PORT_RL_ACT_FORGET,
    PORT_RL_ACT_BACK
} PortRlAction;

/* The inputs the screens take (keys and pad, mapped by the host). */
typedef enum {
    PORT_RL_IN_UP = 0,
    PORT_RL_IN_DOWN,
    PORT_RL_IN_LEFT,
    PORT_RL_IN_RIGHT,
    PORT_RL_IN_OK,
    PORT_RL_IN_BACK,
    PORT_RL_IN_PAGE_UP,
    PORT_RL_IN_PAGE_DOWN
} PortRlInput;

#define PORT_RL_MAX_ROWS 16u

typedef struct {
    uint8_t kind;              /* PORT_RL_ROW_* */
    uint8_t game;              /* a game row's game (1-6) */
} PortRlRow;

typedef struct {
    uint8_t   state[PORT_ROM_GAMES + 1];   /* PORT_RL_* per game, [1..6] */
    uint8_t   flags;
    uint8_t   nrows;
    uint8_t   cursor;                      /* a row index; never a gap */
    PortRlRow rows[PORT_RL_MAX_ROWS];
} PortRomLoader;

/* The list: the six games, a gap, then the actions.  The cursor starts on
 * `focus` (a game, 1-6: the greyed one picked on the boot select) or, with
 * none, the first action (BROWSE / CHOOSE FILES). */
void port_rl_init(PortRomLoader *rl, const uint8_t state[PORT_ROM_GAMES + 1],
                  unsigned flags, int focus);

void port_rl_set_state(PortRomLoader *rl, int game, int state);

/* One input.  Returns what the host is to do; *game is the row's game for
 * PORT_RL_ACT_LOAD (else 0).  Up/Down move (wrapping, over the gaps). */
PortRlAction port_rl_input(PortRomLoader *rl, PortRlInput in, int *game);

/* 1 when the row under the cursor opens a file picker (a game row, BROWSE,
 * CHOOSE FILES): the web build arms the browser's picker for the key that
 * confirms (a picker opens only inside the key's own event). */
int port_rl_cursor_picks(const PortRomLoader *rl);

/* A row's label and value, uppercase ("MEGA MAN III", "LOADED"). */
void port_rl_row_text(const PortRomLoader *rl, unsigned row,
                      char *label, size_t label_len, char *value, size_t value_len);

/* ── The file browser (SDL) ─────────────────────────────────────────────── */

#define PORT_FB_NAME_MAX 256u

typedef struct {
    char    name[PORT_FB_NAME_MAX];
    uint8_t is_dir;
} PortFbEntry;

/* Rows: 0 is "load every ROM in this folder", then ".." (when the folder has
 * a parent), the folders, then the .nes files; each group by name, ignoring
 * case.  Files are listed by their extension (a ROM is still identified by
 * its content once picked). */
typedef struct {
    PortFbEntry *entries;       /* the caller's storage */
    unsigned     cap, n;
    unsigned     cursor;        /* 0 = the scan row; 1.. = entries[cursor - 1] */
    unsigned     top;           /* the first row shown */
    uint8_t      truncated;     /* the folder had more than cap entries */
} PortFileBrowser;

typedef enum {
    PORT_FB_NONE = 0,
    PORT_FB_SCAN,               /* the scan row: load every ROM in this folder */
    PORT_FB_OPEN_DIR,           /* entries[*index] is a folder ("..": up) */
    PORT_FB_OPEN_FILE,          /* entries[*index] is a file */
    PORT_FB_UP,                 /* to the parent folder */
    PORT_FB_CANCEL
} PortFbAction;

void port_fb_init(PortFileBrowser *fb, PortFbEntry *storage, unsigned cap);

/* Empty the list for a new folder; has_parent adds "..". */
void port_fb_begin(PortFileBrowser *fb, int has_parent);

/* One directory entry.  Kept when it is a folder (not "." or "..", nor a
 * hidden one) or a file ending ".nes" (any case).  Returns 1 if kept. */
int  port_fb_add(PortFileBrowser *fb, const char *name, int is_dir);

/* Sort, and put the cursor on `select` (a name; NULL or absent: row 0). */
void port_fb_end(PortFileBrowser *fb, const char *select);

/* 1 for a ".nes" name, any case. */
int  port_fb_is_rom_name(const char *name);

unsigned port_fb_rows(const PortFileBrowser *fb);

/* One input, `visible` rows on the screen (for paging and scrolling).
 * *index is the entry for OPEN_DIR / OPEN_FILE. */
PortFbAction port_fb_input(PortFileBrowser *fb, PortRlInput in, unsigned visible,
                           unsigned *index);

/* Row text: the scan row, "../", "NAME/", "name.nes". */
void port_fb_row_text(const PortFileBrowser *fb, unsigned row, char *out, size_t len);

#endif /* PORT_ROM_LOADER_H */
