/* mm1_front.h -- MM1's own front end, run from mm1.nes (M9, path 1).
 *
 * MM1's title screen, game-over screen and stage select, transcribed from
 * MM1's code (home/title_game_over_screen.asm, engine/stage_select.asm,
 * home/nmi.asm and the routines they call) the way the object runtime is
 * (mm1_objects.inc): every table is read from the player's mm1.nes at run
 * time, nothing of MM1's is in the port (docs/COPYRIGHT_COMPLIANCE.md).
 *
 * The code keeps MM1's shape.  It runs on an image of MM1's own RAM (the
 * addresses below are MM1's), blocks like MM1 does, and calls MM1's
 * _nmi_wait between frames: that runs MM1's NMI (OAM, the tile/attribute
 * queue, palette flashes, the object tile upload, the sound queue) and then
 * hands the frame to the platform (Mm1FrontIO.frame), which draws and
 * presents it and reads the pad.
 */
#ifndef MM1_FRONT_H
#define MM1_FRONT_H

#include <stdint.h>

typedef struct Mm1FrontIO {
    void *user;
    const uint8_t *prg;                  /* mm1.nes PRG, 8 x 16 KB */
    void    (*ppu_addr)(void *user, uint8_t v);          /* $2006 */
    void    (*ppu_write)(void *user, uint8_t v);         /* $2007 */
    uint8_t (*ppu_read)(void *user);                     /* $2007, unbuffered */
    /* One frame: the picture MM1's NMI set up (PPUCTRL, PPUMASK, scroll, the
     * 256 bytes of OAM DMA'd from $0200).  Returns the pad (NES bit order:
     * A $01 ... Right $80) read after it. */
    uint8_t (*frame)(void *user, const uint8_t oam[256], uint8_t ppuctrl,
                     uint8_t ppumask, uint8_t scroll_x, uint8_t scroll_y);
    /* A sound id MM1's NMI hands its driver (music, sfx, $FE/$FF mutes). */
    void    (*sound)(void *user, uint8_t id);
    /* PPUCTRL bit 2 for the $2007 writes that follow: 1 = 32 down, 0 = 1
     * across (MM1's column draws). */
    void    (*ppu_inc32)(void *user, int down);
} Mm1FrontIO;

typedef struct Mm1Front {
    uint8_t ram[0x800];                  /* MM1's RAM */
    uint8_t bank;                        /* the $8000 bank MM1 has switched in */
    uint8_t read_buf;                    /* the PPU's $2007 read buffer */
} Mm1Front;

/* MM1 RAM addresses (ram/ram.asm) the front end and its callers use. */
#define M1R_CURRENT_STAGE   0x31u
#define M1R_GOT_WEAPON      0x5Du        /* zgot_weapon_flag: bit n = boss n beaten */
#define M1R_1UP             0xA6u        /* lives; bit 7 = game over */
#define M1R_STAGE_SELECT    0xBCu        /* zstage_select_flag */
#define M1R_SCORE           0x72u

/* Power-on (MM1's _init): RAM cleared, PPUCTRL/PPUMASK as MM1 sets them. */
void mm1_front_init(Mm1Front *fr);

/* _game_over from its top: stage 10's tiles and palette, then the title
 * (lives >= 0) or the game-over screen (lives bit 7), until Start.  Returns
 * MM1's zstage_select_flag: 1 = CONTINUE (the same stage again), 0 = the
 * stage select (and always 0 from the title).
 * On the game-over path it also resets the score and lives as MM1 does. */
int mm1_front_title(Mm1Front *fr, const Mm1FrontIO *io);

/* _back_to_stage_select: HP and weapon energy refilled, then the stage
 * select (portraits, cursor, the boss's show) unless zstage_select_flag
 * (a CONTINUE) keeps the current stage.  Returns the stage to start: 0-5,
 * or 6 for Dr. Wily's (after all six). */
int mm1_front_stage_select(Mm1Front *fr, const Mm1FrontIO *io);

/* MM1's ending (engine/ending.asm), from Wily 4's clear: stage 11's map,
 * the story text, Mega Man's walk home and the last lines, until Start.
 * Afterwards MM1 goes back to its stage select (zcurrent_stage 0). */
void mm1_front_ending(Mm1Front *fr, const Mm1FrontIO *io);

/* The Mega Game's closing card (M9): n lines of the port's own text (A-Z,
 * 0-9, space and . , ' !) centred on every other row from row 4 (up to 13;
 * 14 from row 2, 15 from row 1), on MM1's
 * title-screen tiles and palette, until Start (after 1.5 s). */
void mm1_front_card(Mm1Front *fr, const Mm1FrontIO *io, const char *const *lines, unsigned n);

/* For the Mega Game select (M9): stage `stage`'s show (0-5, 6 = Dr. Wily's
 * with his UFO), as MM1's select plays it after a pick, from a cleared
 * screen; it ends with the screen off. */
void mm1_front_boss_show(Mm1Front *fr, const Mm1FrontIO *io, uint8_t stage);

/* For the Mega Game select (M9): MM1's stage select picture drawn into the
 * caller's PPU with `got` as the clear flags -- CHR, $2000 with all seven
 * frames (0-5 the Robot Masters, 6 Dr. Wily's) and their names, attributes,
 * palettes -- and the six faces in MM1's OAM image (fr->ram[$200]); per
 * frame its faces (OAM entries first..first+count-1) and its top-left tile. */
void mm1_front_draw_cells(Mm1Front *fr, const Mm1FrontIO *io, uint8_t got,
                          uint8_t face_first[7], uint8_t face_count[7],
                          uint8_t col[7], uint8_t row[7]);

#endif /* MM1_FRONT_H */
