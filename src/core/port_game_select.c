/* port_game_select.c -- the port's boot game-select screen (M9); see the
 * header.  The words and the layout are the port's own. */
#include "port_game_select.h"
#include "port_font.h"

#include <string.h>

#define GS_TITLE_ROW   3u
#define GS_FIRST_ROW   6u      /* entries on every other row: one attribute
                                  quadrant (16 px) each; nine entries and the
                                  blank line end at row 24, LOAD ROMS (in the
                                  accent colour) on row 26 */
#define GS_NAME_COL    9u
#define GS_TAG_COL    22u

/* Palettes: BG 0 the entry under the cursor, 1 the other selectable ones,
 * 2 the greyed ones, 3 the title, WIP tags and LOAD ROMS; sprite 0 the
 * cursor. */
#define GS_PAL_SELECTED  0u
#define GS_PAL_NORMAL    1u
#define GS_PAL_GREY      2u
#define GS_PAL_ACCENT    3u

/* Display order, top to bottom: Mega Game billed first, the Boss Gauntlet
 * and Time trial below it, a blank line, then the individual games. */
#define GS_MODES 3u            /* the entries above the blank line */
static const uint8_t k_gs_order[PORT_GAME_COUNT] = {
    PORT_GAME_MEGA_GAME, PORT_GAME_BOSS_GAUNTLET, PORT_GAME_TIME_TRIAL,
    PORT_GAME_MM1, PORT_GAME_MM2, PORT_GAME_MM3, PORT_GAME_MM4, PORT_GAME_MM5, PORT_GAME_MM6
};

/* Screen row of a game: two rows an entry, one blank entry after the
 * modes; LOAD ROMS last. */
static unsigned gs_row(uint8_t game)
{
    unsigned k;
    if (game == PORT_GS_LOAD_ROW) { return GS_FIRST_ROW + 2u * (PORT_GAME_COUNT + 1u); }
    for (k = 0u; k < PORT_GAME_COUNT; ++k) {
        if (k_gs_order[k] == game) { return GS_FIRST_ROW + 2u * (k + (k >= GS_MODES ? 1u : 0u)); }
    }
    return GS_FIRST_ROW;
}

static unsigned gs_pos(uint8_t game)
{
    unsigned k;
    if (game == PORT_GS_LOAD_ROW) { return PORT_GAME_COUNT; }
    for (k = 0u; k < PORT_GAME_COUNT; ++k) { if (k_gs_order[k] == game) { return k; } }
    return 0u;
}

/* The entry at display position k (the LOAD ROMS row last). */
static uint8_t gs_at(unsigned k)
{
    return (k < PORT_GAME_COUNT) ? k_gs_order[k] : PORT_GS_LOAD_ROW;
}

static const char *const k_gs_names[PORT_GAME_COUNT] = {
    "MEGA MAN", "MEGA MAN II", "MEGA MAN III", "MEGA MAN IV",
    "MEGA MAN V", "MEGA MAN VI", "MEGA GAME", "TIME TRIAL", "BOSS GAUNTLET"
};

/* The select's font (port_font.h): c at tile c + $80, a space blank. */
static uint8_t gs_tile(char c)
{
    return port_font_tile(c);
}

static void gs_text(uint8_t *nt, unsigned row, unsigned col, const char *s)
{
    while (*s != '\0' && col < 32u) { nt[row * 32u + col] = gs_tile(*s); ++s; ++col; }
}

/* Palette p for the 16x16 quadrant holding tile (row, col). */
static void gs_attr(uint8_t *nt, unsigned row, unsigned col, uint8_t p)
{
    unsigned i = 0x3C0u + (row / 4u) * 8u + (col / 4u);
    unsigned sh = ((row & 2u) ? 4u : 0u) + ((col & 2u) ? 2u : 0u);
    nt[i] = (uint8_t)((nt[i] & ~(3u << sh)) | ((unsigned)p << sh));
}

static void gs_attr_span(uint8_t *nt, unsigned row, unsigned c0, unsigned c1, uint8_t p)
{
    unsigned c;
    for (c = c0; c <= c1; c += 2u) { gs_attr(nt, row, c, p); }
}

int port_gs_selectable(const PortGameSelect *gs, uint8_t game)
{
    if (gs == NULL || game >= PORT_GAME_COUNT) { return 0; }
    return gs->status[game] == PORT_GS_READY || gs->status[game] == PORT_GS_WIP;
}

int port_gs_needs_rom(uint8_t status)
{
    switch (status) {
    case PORT_GS_NEEDS_MM1: return 1;
    case PORT_GS_NEEDS_MM2: return 2;
    case PORT_GS_NEEDS_MM3: return 3;
    case PORT_GS_NEEDS_MM4: return 4;
    case PORT_GS_NEEDS_MM5: return 5;
    case PORT_GS_NEEDS_MM6: return 6;
    default:                return 0;
    }
}

/* The cursor can rest here: a game to play or, with LOAD ROMS on, the row
 * and the greyed games whose ROM is absent. */
static int gs_can_take(const PortGameSelect *gs, uint8_t e)
{
    if (e == PORT_GS_LOAD_ROW) { return gs->load_row != 0u; }
    if (port_gs_selectable(gs, e)) { return 1; }
    return gs->load_row != 0u && e < PORT_GAME_COUNT && port_gs_needs_rom(gs->status[e]) != 0;
}

void port_gs_set_load_row(PortGameSelect *gs, int on)
{
    if (gs == NULL) { return; }
    gs->load_row = (uint8_t)(on != 0);
    if (!on && gs->cursor == PORT_GS_LOAD_ROW) { gs->cursor = PORT_GAME_MM2; }
}

void port_gs_set_status(PortGameSelect *gs, const uint8_t status[PORT_GAME_COUNT])
{
    uint8_t g;
    if (gs == NULL || status == NULL) { return; }
    for (g = 0u; g < PORT_GAME_COUNT; ++g) { gs->status[g] = status[g]; }
    if (!gs_can_take(gs, gs->cursor)) {
        for (g = 0u; g < PORT_GAME_COUNT; ++g) {             /* topmost selectable */
            if (port_gs_selectable(gs, k_gs_order[g])) { gs->cursor = k_gs_order[g]; break; }
        }
    }
}

void port_gs_init(PortGameSelect *gs, const uint8_t status[PORT_GAME_COUNT],
                  uint8_t initial)
{
    uint8_t g;
    if (gs == NULL) { return; }
    memset(gs, 0, sizeof *gs);
    for (g = 0u; g < PORT_GAME_COUNT; ++g) {
        gs->status[g] = (status != NULL) ? status[g] : (uint8_t)PORT_GS_SOON;
    }
    gs->cursor = PORT_GAME_MM2;
    if (port_gs_selectable(gs, initial)) { gs->cursor = initial; }
    else if (!port_gs_selectable(gs, gs->cursor)) {
        for (g = 0u; g < PORT_GAME_COUNT; ++g) {             /* topmost selectable */
            if (port_gs_selectable(gs, k_gs_order[g])) { gs->cursor = k_gs_order[g]; break; }
        }
    }
    gs->prev_pad = 0xFFu;      /* a button held at boot is not a press */
}

void port_gs_build(const PortGameSelect *gs, uint8_t nt[PORT_GS_NT_SIZE],
                   uint8_t pal[PORT_GS_PAL_SIZE])
{
    static const uint8_t k_pal[PORT_GS_PAL_SIZE] = {
        0x0Fu, 0x30u, 0x30u, 0x30u,   /* BG 0: under the cursor  */
        0x0Fu, 0x10u, 0x10u, 0x10u,   /* BG 1: selectable        */
        0x0Fu, 0x2Du, 0x2Du, 0x2Du,   /* BG 2: greyed            */
        0x0Fu, 0x21u, 0x21u, 0x21u,   /* BG 3: title, WIP        */
        0x0Fu, 0x30u, 0x30u, 0x30u,   /* sprite 0: the cursor    */
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu,
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu,
        0x0Fu, 0x0Fu, 0x0Fu, 0x0Fu
    };
    uint8_t g;
    if (nt != NULL) {
        memset(nt, 0, PORT_GS_NT_SIZE);
        gs_text(nt, GS_TITLE_ROW, 10u, "SELECT GAME");
        gs_attr_span(nt, GS_TITLE_ROW, 10u, 21u, GS_PAL_ACCENT);
        for (g = 0u; gs != NULL && g < PORT_GAME_COUNT; ++g) {
            unsigned row = gs_row(g);
            /* the tag a blank after a long name (BOSS GAUNTLET's) */
            unsigned tag_col = GS_NAME_COL + (unsigned)strlen(k_gs_names[g]) + 1u;
            uint8_t p = (g == gs->cursor) ? GS_PAL_SELECTED
                      : port_gs_selectable(gs, g) ? GS_PAL_NORMAL : GS_PAL_GREY;
            if (tag_col < GS_TAG_COL) { tag_col = GS_TAG_COL; }
            gs_text(nt, row, GS_NAME_COL, k_gs_names[g]);
            gs_attr_span(nt, row, GS_NAME_COL - 1u, GS_TAG_COL - 1u, p);
            switch (gs->status[g]) {
            case PORT_GS_WIP:
                gs_text(nt, row, tag_col, "WIP");
                gs_attr_span(nt, row, GS_TAG_COL, 29u, GS_PAL_ACCENT);
                break;
            case PORT_GS_SOON:
                gs_text(nt, row, tag_col, "SOON");
                gs_attr_span(nt, row, GS_TAG_COL, 29u, GS_PAL_GREY);
                break;
            case PORT_GS_NEEDS_MM1:
            case PORT_GS_NEEDS_MM2:
                gs_text(nt, row, tag_col, gs->status[g] == PORT_GS_NEEDS_MM1 ? "MM1.NES" : "MM2.NES");
                gs_attr_span(nt, row, GS_TAG_COL, 29u, GS_PAL_GREY);
                break;
            case PORT_GS_NEEDS_MM3:
            case PORT_GS_NEEDS_MM4:
            case PORT_GS_NEEDS_MM5:
            case PORT_GS_NEEDS_MM6: {
                static const char *const k_rom[4] = { "MM3.NES", "MM4.NES", "MM5.NES", "MM6.NES" };
                gs_text(nt, row, tag_col, k_rom[gs->status[g] - PORT_GS_NEEDS_MM3]);
                gs_attr_span(nt, row, GS_TAG_COL, 29u, GS_PAL_GREY);
                break;
            }
            default:
                break;
            }
        }
        if (gs != NULL && gs->load_row) {
            unsigned row = gs_row(PORT_GS_LOAD_ROW);
            gs_text(nt, row, GS_NAME_COL, "LOAD ROMS");
            gs_attr_span(nt, row, GS_NAME_COL - 1u, GS_TAG_COL - 1u,
                         (gs->cursor == PORT_GS_LOAD_ROW) ? GS_PAL_SELECTED : GS_PAL_ACCENT);
        }
    }
    if (pal != NULL) { memcpy(pal, k_pal, PORT_GS_PAL_SIZE); }
}

void port_gs_cursor_oam(const PortGameSelect *gs, uint8_t oam[4])
{
    unsigned row = gs_row((gs != NULL) ? gs->cursor : (uint8_t)PORT_GAME_MEGA_GAME);
    if (oam == NULL) { return; }
    oam[0] = (uint8_t)(row * 8u - 1u);      /* OAM y is the line above */
    oam[1] = PORT_FONT_CURSOR_TILE;          /* the latest game's menu cursor */
    oam[2] = 0x00u;
    oam[3] = (uint8_t)((GS_NAME_COL - 2u) * 8u);
}

int port_gs_step(PortGameSelect *gs, uint8_t pad)
{
    uint8_t press, g, n;
    if (gs == NULL) { return -1; }
    press = (uint8_t)(pad & (uint8_t)~gs->prev_pad);
    gs->prev_pad = pad;
    if ((press & 0x09u) != 0u) {                                         /* Start, A */
        if (port_gs_selectable(gs, gs->cursor)) { return (int)gs->cursor; }
        if (gs_can_take(gs, gs->cursor)) { return PORT_GS_LOAD_ROMS + (int)gs->cursor; }
    }
    if ((press & 0x34u) != 0u) {                                         /* Up, Down, Select */
        unsigned count = PORT_GAME_COUNT + (gs->load_row ? 1u : 0u);
        unsigned step = (press & 0x10u) ? count - 1u : 1u;
        unsigned k = gs_pos(gs->cursor);
        for (n = 0u; n < count; ++n) {                       /* in display order */
            k = (k + step) % count;
            g = gs_at(k);
            if (gs_can_take(gs, g)) { gs->cursor = g; break; }
        }
    }
    return -1;
}
