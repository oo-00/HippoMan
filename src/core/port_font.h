/* port_font.h -- the boot game select's lettering, from the player's ROMs
 * (docs/ANY_ROM_PLAN.md, phase 1).
 *
 * The select is drawn in a real Mega Man font and cursor: the LATEST game
 * loaded (MM6 > MM5 > MM4 > MM3 > MM2 > MM1) supplies them, each glyph it
 * lacks coming from the next-latest loaded game that has it, and finally
 * from the port's own 3x5 font (a caller's fallback).  Nothing of a game is
 * in this file: only WHERE each game keeps its font, as offsets into the
 * player's own PRG or CHR (after the iNES header), found by running each
 * game (its lift, headless) to a screen that shows the font and matching
 * the tiles it uploads back to the ROM:
 *
 *   MM1  PRG $3000 + tile*16: MM1's title font ($1000 table; A-Z $81,
 *        0-9 $D0, '.' $9C, ',' $9D; mm1_front.c's card font).  No cursor.
 *   MM2  PRG bank 9 ($24000): its boot font (CHR mode 2's BG table from
 *        $A000: letters at ASCII + $80, '.' $DC, ',' $DD) and its 0-9 set
 *        at $9F00; the title menu's triangle (sprite $A2, bank 0 $9A20).
 *   MM3  CHR-ROM $1F000 (banks 124-127, the stage select's): 0-9 $00,
 *        A-Z $0A; the title menu's triangle (sprite $ED, CHR $96D0).
 *   MM4  CHR-RAM, uploaded raw from PRG $27000 (the select's BG table):
 *        A-Z $80, 1-9 $F0, '.' $F9 (its '0' is its 'O'); the title menu's
 *        triangle (sprite $06, PRG $9260).
 *   MM5  CHR-ROM $32000: ASCII-shaped, 0-9 $30, A-Z $41, '.' $2E; the
 *        title menu's triangle (sprite $86, CHR $2060).
 *   MM6  CHR-RAM, uploaded raw from PRG $22000: 0-9 $20, '.' $2A, A-Z $2B;
 *        the title menu's triangle (sprite $1F, PRG $61F0).
 *
 * Each glyph is taken as a mask of its letter colour (colour 1 in every one
 * of them: the lifts' screens draw the shadow and the field in the others)
 * and drawn in colour 1 on colour 0, so one palette serves every font; the
 * cursor is every non-zero pixel of its tile.
 *
 * The layout the select draws with (port_game_select.c): BG table $1000,
 * a character c at tile c + $80 (letters, digits, '.', ','), tile $00
 * blank; the cursor at sprite tile PORT_FONT_CURSOR_TILE of table $0000.
 */
#ifndef PORT_FONT_H
#define PORT_FONT_H

#include <stddef.h>
#include <stdint.h>

#define PORT_FONT_GAMES        6            /* games 1..6 */
#define PORT_FONT_CHR_SIZE     0x2000u      /* both pattern tables */
#define PORT_FONT_BG           0x1000u      /* the BG table's base in it */
#define PORT_FONT_CURSOR_TILE  0xA2u        /* in the sprite table ($0000) */
#define PORT_FONT_OWN          0u           /* a glyph's source: the fallback */

/* The characters the select's words use. */
#define PORT_FONT_CHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,"

/* A loaded game's bytes (NULL / 0: that game is not loaded).  prg and chr
 * are the ROM's PRG and CHR-ROM, after the iNES header. */
typedef struct {
    const uint8_t *prg;
    size_t         prg_len;
    const uint8_t *chr;
    size_t         chr_len;
} PortFontRom;

/* The port's own glyph for c, as 8 rows of 8 pixels (MSB left); 0 if it
 * has none (the tile stays blank). */
typedef int (*PortFontFallback)(char c, uint8_t rows[8]);

/* What was built: per character, the game (1-6) whose glyph it is, or
 * PORT_FONT_OWN; the cursor's game (0: the port's own triangle); and the
 * font's game (the latest loaded, 0 with none). */
typedef struct {
    uint8_t glyph_game[128];
    uint8_t cursor_game;
    uint8_t font_game;
} PortFontInfo;

/* The tile a character draws with (0 for a space or one not in
 * PORT_FONT_CHARS). */
uint8_t port_font_tile(char c);

/* The latest loaded game (6 .. 1), or 0. */
int port_font_latest(const PortFontRom rom[PORT_FONT_GAMES + 1]);

/* 1 if game g's font has c (and the ROM is long enough to hold it); its
 * tile (16 bytes as the select draws it: the mask in plane 0) in out. */
int port_font_glyph(int g, const PortFontRom *rom, char c, uint8_t out[16]);

/* 1 if game g has a menu cursor; its tile (the non-zero pixels, plane 0). */
int port_font_cursor(int g, const PortFontRom *rom, uint8_t out[16]);

/* The select's CHR (PORT_FONT_CHR_SIZE: sprites at $0000, BG at $1000),
 * cleared, then every character of PORT_FONT_CHARS and the cursor from the
 * latest loaded game that has it, else fallback's (may be NULL) / the
 * port's triangle.  rom[0] is unused; rom[g] is game g.  info may be NULL. */
void port_font_build(const PortFontRom rom[PORT_FONT_GAMES + 1], PortFontFallback fallback,
                     uint8_t chr[PORT_FONT_CHR_SIZE], PortFontInfo *info);

#endif /* PORT_FONT_H */
