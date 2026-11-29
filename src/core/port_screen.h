/* port_screen.h -- the port's own text screens in the port font, for the
 * modes that run with no MM2 (docs/ANY_ROM_PLAN.md, phases 2-3): the Boss
 * Gauntlet's GAUNTLET OVER and the Mega Game's closing card.
 *
 * Pure: a nametable image ($2000's 960 tiles and 64 attribute bytes) and a
 * palette, laid out on the boot select's CHR (port_font.h: a character c
 * at BG tile c + $80 of table $1000, the cursor at sprite tile
 * PORT_FONT_CURSOR_TILE of $0000).  The one character no game's font has
 * is ':' (the run's time): tile PORT_SCREEN_COLON, which the host draws
 * into that CHR itself (port_screen_colon_tile).
 */
#ifndef PORT_SCREEN_H
#define PORT_SCREEN_H

#include <stdint.h>

#define PORT_SCREEN_NT_SIZE   1024u
#define PORT_SCREEN_PAL_SIZE  32u
#define PORT_SCREEN_COLON     0xBAu      /* ':' + $80 */

/* GAUNTLET OVER's rows (MM2's version, mm2_title_menu.h, puts its
 * placeholder on 14-15 and MAIN MENU on 17, in a box) */
#define PORT_GA_OVER_TITLE_ROW 10u
#define PORT_GA_OVER_SCORE_ROW 12u
#define PORT_GA_OVER_TIME_ROW  13u
#define PORT_GA_OVER_MENU_ROW  19u
#define PORT_GA_OVER_COL       11u       /* SCORE, TIME: their labels' column */

/* The tile a character draws with on this screen (0 for a blank). */
uint8_t port_screen_tile(char c);

/* s at (row, col) / centred on row. */
void port_screen_text(uint8_t nt[PORT_SCREEN_NT_SIZE], unsigned row, unsigned col, const char *s);
void port_screen_centred(uint8_t nt[PORT_SCREEN_NT_SIZE], unsigned row, const char *s);

/* ':' as the select's CHR keeps a glyph (the mask in plane 0). */
void port_screen_colon_tile(uint8_t out[16]);

/* The run's time, frames at 60 a second: M:SS, or H:MM:SS from an hour. */
void port_screen_time(uint32_t frames, char out[16]);

/* GAUNTLET OVER: the run's wins and time, a LEADERBOARD / COMING SOON
 * placeholder and MAIN MENU, as MM2's screen shows them. */
void port_ga_over_build(unsigned wins, uint32_t frames, uint8_t nt[PORT_SCREEN_NT_SIZE],
                        uint8_t pal[PORT_SCREEN_PAL_SIZE]);
/* Its cursor (one OAM entry) on MAIN MENU. */
void port_ga_over_cursor(uint8_t oam[4]);

/* A card: n lines (at most 26), centred as a block, each line centred. */
void port_card_build(const char *const *lines, unsigned n, uint8_t nt[PORT_SCREEN_NT_SIZE],
                     uint8_t pal[PORT_SCREEN_PAL_SIZE]);

#endif /* PORT_SCREEN_H */
