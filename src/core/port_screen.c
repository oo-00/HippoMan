/* port_screen.c -- the port's own text screens in the port font; see the
 * header. */
#include "port_screen.h"
#include "port_font.h"

#include <stdio.h>
#include <string.h>

#define PAL_TEXT    0u
#define PAL_ACCENT  3u

uint8_t port_screen_tile(char c)
{
    return (c == ':') ? (uint8_t)PORT_SCREEN_COLON : port_font_tile(c);
}

void port_screen_text(uint8_t nt[PORT_SCREEN_NT_SIZE], unsigned row, unsigned col, const char *s)
{
    if (nt == NULL || s == NULL || row >= 30u) { return; }
    for (; *s != '\0' && col < 32u; ++s, ++col) { nt[row * 32u + col] = port_screen_tile(*s); }
}

void port_screen_centred(uint8_t nt[PORT_SCREEN_NT_SIZE], unsigned row, const char *s)
{
    size_t n = (s != NULL) ? strlen(s) : 0u;
    port_screen_text(nt, row, (n >= 32u) ? 0u : (unsigned)((32u - n) / 2u), s);
}

/* Palette p for the 16x16 quadrant holding tile (row, col). */
static void attr_put(uint8_t *nt, unsigned row, unsigned col, uint8_t p)
{
    unsigned i = 0x3C0u + (row / 4u) * 8u + (col / 4u);
    unsigned sh = ((row & 2u) ? 4u : 0u) + ((col & 2u) ? 2u : 0u);
    nt[i] = (uint8_t)((nt[i] & ~(3u << sh)) | ((unsigned)p << sh));
}

static void attr_row(uint8_t *nt, unsigned row, uint8_t p)
{
    unsigned c;
    for (c = 0u; c < 32u; c += 2u) { attr_put(nt, row, c, p); }
}

void port_screen_colon_tile(uint8_t out[16])
{
    if (out == NULL) { return; }
    memset(out, 0, 16u);
    out[2] = 0x18u;  out[3] = 0x18u;             /* (the port font's digits: rows 1-7) */
    out[5] = 0x18u;  out[6] = 0x18u;
}

void port_screen_time(uint32_t frames, char out[16])
{
    unsigned long sec = (unsigned long)(frames / 60u);
    if (out == NULL) { return; }
    if (sec >= 3600ul) {
        snprintf(out, 16u, "%lu:%02lu:%02lu", sec / 3600ul, (sec / 60ul) % 60ul, sec % 60ul);
    } else {
        snprintf(out, 16u, "%lu:%02lu", sec / 60ul, sec % 60ul);
    }
}

static void palette(uint8_t pal[PORT_SCREEN_PAL_SIZE])
{
    static const uint8_t k_pal[PORT_SCREEN_PAL_SIZE] = {
        0x0Fu, 0x30u, 0x30u, 0x30u,   /* BG 0: the text          */
        0x0Fu, 0x10u, 0x10u, 0x10u,
        0x0Fu, 0x2Du, 0x2Du, 0x2Du,
        0x0Fu, 0x21u, 0x21u, 0x21u,   /* BG 3: the title         */
        0x0Fu, 0x30u, 0x30u, 0x30u,   /* sprite 0: the cursor    */
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu,
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu,
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu
    };
    if (pal != NULL) { memcpy(pal, k_pal, PORT_SCREEN_PAL_SIZE); }
}

void port_ga_over_build(unsigned wins, uint32_t frames, uint8_t nt[PORT_SCREEN_NT_SIZE],
                        uint8_t pal[PORT_SCREEN_PAL_SIZE])
{
    char line[32], t[16];
    if (nt != NULL) {
        memset(nt, 0, PORT_SCREEN_NT_SIZE);
        port_screen_centred(nt, PORT_GA_OVER_TITLE_ROW, "GAUNTLET OVER");
        attr_row(nt, PORT_GA_OVER_TITLE_ROW, PAL_ACCENT);
        snprintf(line, sizeof line, "SCORE  %u", wins);
        port_screen_text(nt, PORT_GA_OVER_SCORE_ROW, PORT_GA_OVER_COL, line);
        port_screen_time(frames, t);
        snprintf(line, sizeof line, "TIME   %s", t);
        port_screen_text(nt, PORT_GA_OVER_TIME_ROW, PORT_GA_OVER_COL, line);
        port_screen_centred(nt, 15u, "LEADERBOARD");
        port_screen_centred(nt, 16u, "COMING SOON");
        attr_row(nt, 15u, PAL_ACCENT);            /* (a quadrant is two rows: 14-15, 16-17) */
        attr_row(nt, 16u, PAL_ACCENT);
        port_screen_centred(nt, PORT_GA_OVER_MENU_ROW, "MAIN MENU");
        attr_row(nt, PORT_GA_OVER_MENU_ROW, PAL_TEXT);
    }
    palette(pal);
}

void port_ga_over_cursor(uint8_t oam[4])
{
    if (oam == NULL) { return; }
    oam[0] = (uint8_t)(PORT_GA_OVER_MENU_ROW * 8u - 1u);     /* OAM y is the line above */
    oam[1] = PORT_FONT_CURSOR_TILE;
    oam[2] = 0x00u;
    oam[3] = (uint8_t)((((32u - 9u) / 2u) - 2u) * 8u);      /* two columns left of MAIN MENU */
}

void port_card_build(const char *const *lines, unsigned n, uint8_t nt[PORT_SCREEN_NT_SIZE],
                     uint8_t pal[PORT_SCREEN_PAL_SIZE])
{
    unsigned i, top;
    if (n > 26u) { n = 26u; }
    top = (30u - n) / 2u;
    if (nt != NULL) {
        memset(nt, 0, PORT_SCREEN_NT_SIZE);
        for (i = 0u; i < n && lines != NULL; ++i) {
            if (lines[i] != NULL) { port_screen_centred(nt, top + i, lines[i]); }
        }
        if (n != 0u) { attr_row(nt, top, PAL_ACCENT); }   /* the first line: the title */
    }
    palette(pal);
}
