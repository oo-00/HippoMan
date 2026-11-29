/* port_game_select.h -- the port's boot game-select screen (M9).
 *
 * NOT ROM content: the port's own first screen, shown before any game
 * (docs/MM1_PORT_PLAN.md, M9).  It lists the games of the Mega Man port and
 * lets the player pick one.  Drawn as an NES screen in a real Mega Man font
 * and menu cursor -- the latest loaded game's, read from the player's ROMs
 * (port_font.h: a character c at BG tile c + $80 of the table at $1000, the
 * cursor at sprite tile PORT_FONT_CURSOR_TILE) -- so it carries no art of
 * its own (docs/ANY_ROM_PLAN.md).
 *
 * The module is pure: it builds a nametable image and a palette, and steps a
 * cursor on the pad.  The platform draws and presents it.
 */
#ifndef PORT_GAME_SELECT_H
#define PORT_GAME_SELECT_H

#include <stdint.h>

typedef enum {
    PORT_GAME_MM1 = 0,
    PORT_GAME_MM2,
    PORT_GAME_MM3,
    PORT_GAME_MM4,
    PORT_GAME_MM5,
    PORT_GAME_MM6,
    PORT_GAME_MEGA_GAME,
    PORT_GAME_TIME_TRIAL,
    PORT_GAME_BOSS_GAUNTLET,       /* appended (8): saved last_game values stay valid */
    PORT_GAME_COUNT
} PortGame;

/* How an entry shows. */
typedef enum {
    PORT_GS_READY = 0,     /* selectable, no tag                          */
    PORT_GS_WIP,           /* selectable, tagged "WIP"                    */
    PORT_GS_SOON,          /* greyed, tagged "SOON"; the cursor skips it  */
    PORT_GS_NEEDS_MM1,     /* greyed, tagged "MM1.NES": the ROM is absent */
    PORT_GS_NEEDS_MM3,     /* greyed, tagged "MM3.NES": the ROM is absent */
    PORT_GS_NEEDS_MM4,     /* greyed, tagged "MM4.NES": the ROM is absent */
    PORT_GS_NEEDS_MM5,     /* greyed, tagged "MM5.NES": the ROM is absent */
    PORT_GS_NEEDS_MM6,     /* greyed, tagged "MM6.NES": the ROM is absent */
    PORT_GS_NEEDS_MM2      /* greyed, tagged "MM2.NES": it runs on MM2's
                              engine (MM2 itself, MM1, the Mega Game, the
                              Boss Gauntlet) and mm2.nes is absent */
} PortGameStatus;

#define PORT_GS_NT_SIZE   1024u    /* 32 x 30 tiles + 64 attribute bytes */

#define PORT_GS_PAL_SIZE  32u

typedef struct {
    uint8_t status[PORT_GAME_COUNT];   /* PortGameStatus per entry */
    uint8_t cursor;                    /* PortGame under the cursor, or PORT_GS_LOAD_ROW */
    uint8_t prev_pad;                  /* for edge detection */
    uint8_t load_row;                  /* 1: the LOAD ROMS row, and greyed games offer loading */
} PortGameSelect;

/* LOAD ROMS (the host's in-game ROM loading, sdl_rom_loader.h): a row below
 * the games, and the cursor's value on it. */
#define PORT_GS_LOAD_ROW   ((uint8_t)PORT_GAME_COUNT)
/* port_gs_step's answer when the player asks to load ROMs: this plus the
 * entry picked -- PORT_GS_LOAD_ROW, or a greyed game whose ROM is absent
 * (port_gs_needs_rom says which). */
#define PORT_GS_LOAD_ROMS  0x40

/* Sets the entries' status and puts the cursor on `initial` (or the first
 * selectable entry if `initial` is not selectable). */
void port_gs_init(PortGameSelect *gs, const uint8_t status[PORT_GAME_COUNT],
                  uint8_t initial);

/* 1 if the entry can be picked. */
int port_gs_selectable(const PortGameSelect *gs, uint8_t game);

/* The LOAD ROMS row on (the host can load ROMs): the row is drawn, and the
 * cursor also stops on a greyed game whose ROM is absent -- Start there asks
 * to load it.  Off (the default), the screen is as it always was. */
void port_gs_set_load_row(PortGameSelect *gs, int on);

/* New statuses (a ROM loaded while the screen shows), the cursor kept. */
void port_gs_set_status(PortGameSelect *gs, const uint8_t status[PORT_GAME_COUNT]);

/* The game (1-6: MM1 ... MM6) whose ROM a PORT_GS_NEEDS_* status wants,
 * else 0. */
int port_gs_needs_rom(uint8_t status);

/* The screen: nametable $2000 (tiles and attributes) and the 32-byte palette
 * ($3F00-$3F1F). */
void port_gs_build(const PortGameSelect *gs, uint8_t nt[PORT_GS_NT_SIZE],
                   uint8_t pal[PORT_GS_PAL_SIZE]);

/* The cursor sprite (4 OAM bytes: y, tile, attr, x). */
void port_gs_cursor_oam(const PortGameSelect *gs, uint8_t oam[4]);

/* One frame of input (the NES pad byte: A $01, B $02, Select $04, Start $08,
 * Up $10, Down $20).  Returns the chosen PortGame on Start or A, else -1;
 * with the LOAD ROMS row on, PORT_GS_LOAD_ROMS + the entry when that is the
 * row or a greyed game.  Up/Down (and Select) move between the entries the
 * cursor can take, wrapping. */
int port_gs_step(PortGameSelect *gs, uint8_t pad);

#endif /* PORT_GAME_SELECT_H */
