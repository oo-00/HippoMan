/* mega_select.h -- the Mega Game stage select (M9, path 2).
 *
 * NOT ROM content: the port's own screen (docs/MM1_PORT_PLAN.md, M9).  One
 * band per loaded game, top to bottom in game order (MM1 ... MM6): its
 * Robot Masters, MM3's Doc Robot cell, and its Dr. Wily cell
 * (MM4's, MM5's and MM6's: the castles, Dr. Cossack's, Proto Man's or Mr.
 * X's then Dr. Wily's), five cells to a row.  Three bands or more are taller than the screen: it scrolls to the
 * cursor's band.  Each band is built from that game's
 * own stage-select picture, drawn by that game's own code into a scratch
 * PPU (mm1_front_draw_cells, mm2_stage_select_draw): its CHR, palettes,
 * frames and face sprites are the game's; this module only places them.
 * The platform renders each band with its own PPU and composites them by
 * scanline -- the per-region CHR/palette layer M9 decided on -- and draws
 * the cursor and the locked cells' shade over the result.
 *
 * Rules: every Robot Master is open; MM3's Doc Robot cell opens when its
 * eight are beaten; a game's Wily cell opens when all its Robot Masters
 * (and MM3's Doc Robots) are beaten and the previous game's Wily stages
 * are cleared -- the previous LOADED game's (docs/ANY_ROM_PLAN.md, phase 3):
 * the bands are exactly the games loaded, in game order, any subset (MM4
 * without MM3, no MM1 ...); with every game loaded, the six as before.
 */
#ifndef MEGA_SELECT_H
#define MEGA_SELECT_H

#include <stddef.h>
#include <stdint.h>

#define MEGA_GAMES      6u
#define MEGA_CELLS      10u        /* a band: 2 rows of 5 */
#define MEGA_WILY       0x80u      /* stage flag: a game's Wily cell */
#define MEGA_DOC        0x40u      /* stage flag: MM3's Doc Robot cell */
#define MEGA_MM3_DOC_ALL 0xC5u     /* MM3's four Doc Robots, as $61 bits (the rest being $3A) */
#define MEGA_ROWS_SHOWN 30u        /* the screen's tile rows */

typedef struct {
    uint8_t beaten[MEGA_GAMES];    /* MM1: bit n = stage n (0-5); MM2: bit z = zone z ($9A);
                                    * MM3: its $61 (bit n: Needle Magnet Gemini Hard Top Snake Spark Shadow);
                                    * MM4, MM5, MM6: their own beaten bits (mm4_mega.h, mm5_mega.h, mm6_mega.h) */
    uint8_t wily[MEGA_GAMES];      /* 1: that game's Wily stages cleared */
    uint8_t mm1_weapons;           /* the port's MM1 weapons owned (port_wpn_owned) */
    uint8_t mm2_weapons_hi;        /* MM2's items ($9B) */
    uint8_t mm3_doc;               /* MM3's Doc Robots beaten (MEGA_MM3_DOC_ALL's bits) */
    uint16_t mm3_weapons;          /* MM3's weapons and Rush owned: bit n = $A3+n */
    uint32_t mm4_weapons;          /* MM4's, MM5's weapons and items owned (mm4_mega.h, mm5_mega.h) */
    uint32_t mm5_weapons;
    uint32_t mm6_marks;            /* MM6's password bytes and the Energy Balancer (mm6_mega.h): its weapons follow */
    uint8_t mm4_castle;            /* MM4's, MM5's castle progress (a game over keeps it) */
    uint8_t mm5_castle;
    uint8_t mm6_castle;
    uint8_t complete;              /* every game's Wily stages cleared (the card shown) */
    uint8_t complete_set;          /* the games loaded when it was (bit g: game g): the card
                                    * shows again once a game not among them is cleared too.
                                    * An old save (complete=1, no complete_games=): the games
                                    * whose Wily is cleared */
    uint16_t bosses;               /* boss fights won */
    uint16_t deaths;               /* lives lost */
    uint32_t frames;               /* play time, 60 a second */
} MegaProgress;

/* 1 once every game's (of the first `games`) Wily stages are cleared;
 * _set: of the games in `loaded` (bit g: game g, 0 MM1 .. 5 MM6). */
int  mega_all_clear(const MegaProgress *p, unsigned games);
int  mega_all_clear_set(const MegaProgress *p, uint8_t loaded);

/* Where each stage's frame is in its game's own select picture, and its
 * face sprites in that picture's OAM (4-byte entries). */
typedef struct {
    uint8_t col[10], row[10];      /* the 6x6 frame's top-left tile: Robot Masters, then (MM3)
                                    * the Doc Robot's, then Wily's */
    uint8_t face_first[10], face_count[10];
    uint8_t name_rows;             /* 1 (MM1: 7 letters) or 2 (MM2, MM3: two 6-letter lines) */
    uint8_t font_a, font_space;    /* its font: 'A' (then B-Z), and a blank */
    const char *name[10];          /* a cell's name when its picture has none (else NULL) */
} MegaGameSrc;

typedef struct {
    MegaProgress p;
    uint8_t games;                 /* the bands: how many games are loaded (1-6) */
    uint8_t loaded;                /* which: bit g = game g (0 MM1 .. 5 MM6) */
    uint8_t band[MEGA_GAMES];      /* band b's game, top to bottom (game order) */
    uint8_t game, cell;            /* the cursor */
    uint8_t prev_pad;
    uint8_t frame;                 /* the cursor blinks */
    uint16_t view_y;               /* the screen's top on the bands, in pixels (it scrolls) */
} MegaSelect;

/* The stage in a cell (MM1 0-5, MM2 zone 0-7, MM3 $61 bit 0-7, MEGA_DOC or
 * MEGA_WILY), or -1. */
int  mega_cell_stage(uint8_t game, uint8_t cell);
/* Open: with every game loaded (mega_open), or with the games in `loaded`
 * (a Wily cell waits for the previous loaded game's Wily). */
int  mega_open(const MegaProgress *p, uint8_t game, int stage);
int  mega_open_set(const MegaProgress *p, uint8_t loaded, uint8_t game, int stage);
int  mega_beaten(const MegaProgress *p, uint8_t game, int stage);

/* The select over the first `games` games (MM1, MM2, ...), or over the
 * games in `loaded` (the cursor on the first). */
void mega_init(MegaSelect *ms, const MegaProgress *p, unsigned games);
void mega_init_set(MegaSelect *ms, const MegaProgress *p, uint8_t loaded);
/* Game's band (0 = the top), or -1 if it is not loaded. */
int  mega_band_of(const MegaSelect *ms, uint8_t game);

/* One frame of the pad (NES bits).  Returns (game << 8) | stage for an open
 * cell picked with Start or A, else -1.  The d-pad moves between cells
 * (Up/Down crossing the bands). */
int  mega_step(MegaSelect *ms, uint8_t pad);

/* Band `game`'s nametable ($2400 of its PPU: vram is the PPU's 16 KB, the
 * game's picture at $2000) and OAM, laid out from `src` (its rows as
 * mega_band_rows says; the screen shows them at mega_band_screen_row).  The header row
 * names the game and, when the cursor is in this band, the stage under it
 * (the game's own lettering from its picture) or LOCKED. */
void mega_build_band(const MegaSelect *ms, uint8_t game, uint8_t *vram,
                     const uint8_t *src_oam, const MegaGameSrc *src, uint8_t oam_out[256]);

/* The band's rows in its own PPU's nametable (tiles, top and one past the
 * bottom), and where its top row is on the bands (15 rows each, top to
 * bottom: the screen shows MEGA_ROWS_SHOWN of them from view_y). */
void mega_band_rows(uint8_t game, uint8_t *top, uint8_t *bottom);
unsigned mega_band_screen_row(const MegaSelect *ms, uint8_t game);

/* A cell's frame on the bands, in pixels (x, y; 48 x 48): less view_y on
 * the screen. */
void mega_cell_rect(const MegaSelect *ms, uint8_t game, uint8_t cell, int *x, int *y);

/* The save (text, key=value lines) and back; 0 if nothing was read.
 * Every game's progress is in it whichever games are loaded: a game whose
 * ROM is absent keeps its lines, shown again when the ROM returns. */
size_t mega_save_text(const MegaProgress *p, char *out, size_t out_len);
int    mega_load_text(MegaProgress *p, const char *text);

#endif /* MEGA_SELECT_H */
