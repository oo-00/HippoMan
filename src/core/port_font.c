/* port_font.c -- the boot game select's lettering from the player's ROMs;
 * see the header.  Only offsets live here: every glyph is read from the
 * ROM the player gave. */
#include "port_font.h"

#include <string.h>

enum { SRC_PRG = 0, SRC_CHR = 1 };

/* A run of consecutive characters stored as consecutive tiles. */
typedef struct {
    char     first;
    uint8_t  count;
    uint8_t  src;           /* SRC_PRG / SRC_CHR */
    uint32_t off;           /* the first tile's offset in it */
} FontRun;

typedef struct {
    FontRun  run[4];
    uint8_t  runs;
    uint8_t  ink;           /* the letters' colour (1-3) */
    uint8_t  has_cursor;
    uint8_t  cursor_src;
    uint32_t cursor_off;
} GameFont;

static const GameFont k_fonts[PORT_FONT_GAMES + 1] = {
    { { { 0 } }, 0u, 0u, 0u, 0u, 0u },
    {   /* MM1: title font, PRG $3000 + tile * 16 */
        { { 'A', 26u, SRC_PRG, 0x3000u + 0x81u * 16u }, { '0', 10u, SRC_PRG, 0x3000u + 0xD0u * 16u },
          { '.', 1u, SRC_PRG, 0x3000u + 0x9Cu * 16u }, { ',', 1u, SRC_PRG, 0x3000u + 0x9Du * 16u } },
        4u, 1u, 0u, 0u, 0u
    },
    {   /* MM2: bank 9 -- the boot font from $A000 (ASCII + $80), 0-9 at $9F00 */
        { { 'A', 26u, SRC_PRG, 0x26000u + 0xC1u * 16u }, { '0', 10u, SRC_PRG, 0x25F00u },
          { '.', 1u, SRC_PRG, 0x26000u + 0xDCu * 16u }, { ',', 1u, SRC_PRG, 0x26000u + 0xDDu * 16u } },
        4u, 1u, 1u, SRC_PRG, 0x1A20u
    },
    {   /* MM3: CHR-ROM banks 124-127 */
        { { '0', 10u, SRC_CHR, 0x1F000u }, { 'A', 26u, SRC_CHR, 0x1F000u + 0x0Au * 16u } },
        2u, 1u, 1u, SRC_CHR, 0x96D0u
    },
    {   /* MM4: PRG $27000, uploaded raw to CHR-RAM */
        { { 'A', 26u, SRC_PRG, 0x27000u + 0x80u * 16u }, { '1', 9u, SRC_PRG, 0x27000u + 0xF0u * 16u },
          { '.', 1u, SRC_PRG, 0x27000u + 0xF9u * 16u } },
        3u, 1u, 1u, SRC_PRG, 0x9260u
    },
    {   /* MM5: CHR-ROM $32000 */
        { { '0', 10u, SRC_CHR, 0x32000u + 0x30u * 16u }, { 'A', 26u, SRC_CHR, 0x32000u + 0x41u * 16u },
          { '.', 1u, SRC_CHR, 0x32000u + 0x2Eu * 16u } },
        3u, 1u, 1u, SRC_CHR, 0x2060u
    },
    {   /* MM6: PRG $22000, uploaded raw to CHR-RAM */
        { { '0', 10u, SRC_PRG, 0x22000u + 0x20u * 16u }, { '.', 1u, SRC_PRG, 0x22000u + 0x2Au * 16u },
          { 'A', 26u, SRC_PRG, 0x22000u + 0x2Bu * 16u } },
        3u, 1u, 1u, SRC_PRG, 0x61F0u
    }
};

static int rom_loaded(const PortFontRom *r)
{
    return r != NULL && (r->prg != NULL || r->chr != NULL);
}

static const uint8_t *src_tile(const PortFontRom *r, uint8_t src, uint32_t off)
{
    const uint8_t *b = (src == SRC_PRG) ? r->prg : r->chr;
    size_t len = (src == SRC_PRG) ? r->prg_len : r->chr_len;
    if (b == NULL || (size_t)off + 16u > len) { return NULL; }
    return b + off;
}

/* A tile's pixels of colour `ink` (ink 0: every non-zero one) into plane 0. */
static void mask_tile(const uint8_t *t, uint8_t ink, uint8_t out[16])
{
    unsigned y;
    for (y = 0u; y < 8u; ++y) {
        uint8_t p0 = t[y], p1 = t[8u + y], m;
        switch (ink) {
        case 1u:  m = (uint8_t)(p0 & (uint8_t)~p1); break;
        case 2u:  m = (uint8_t)(p1 & (uint8_t)~p0); break;
        case 3u:  m = (uint8_t)(p0 & p1); break;
        default:  m = (uint8_t)(p0 | p1); break;
        }
        out[y] = m;
        out[8u + y] = 0u;
    }
}

uint8_t port_font_tile(char c)
{
    if (c == '\0' || c == ' ' || strchr(PORT_FONT_CHARS, c) == NULL) { return 0u; }
    return (uint8_t)((uint8_t)c + 0x80u);
}

int port_font_latest(const PortFontRom rom[PORT_FONT_GAMES + 1])
{
    int g;
    if (rom == NULL) { return 0; }
    for (g = PORT_FONT_GAMES; g >= 1; --g) { if (rom_loaded(&rom[g])) { return g; } }
    return 0;
}

int port_font_glyph(int g, const PortFontRom *rom, char c, uint8_t out[16])
{
    unsigned k;
    if (g < 1 || g > PORT_FONT_GAMES || !rom_loaded(rom)) { return 0; }
    for (k = 0u; k < k_fonts[g].runs; ++k) {
        const FontRun *r = &k_fonts[g].run[k];
        if (c >= r->first && c < (char)(r->first + (char)r->count)) {
            const uint8_t *t = src_tile(rom, r->src, r->off + (uint32_t)(c - r->first) * 16u);
            if (t == NULL) { return 0; }
            mask_tile(t, k_fonts[g].ink, out);
            return 1;
        }
    }
    return 0;
}

int port_font_cursor(int g, const PortFontRom *rom, uint8_t out[16])
{
    const uint8_t *t;
    if (g < 1 || g > PORT_FONT_GAMES || !rom_loaded(rom) || !k_fonts[g].has_cursor) { return 0; }
    t = src_tile(rom, k_fonts[g].cursor_src, k_fonts[g].cursor_off);
    if (t == NULL) { return 0; }
    mask_tile(t, 0u, out);
    return 1;
}

void port_font_build(const PortFontRom rom[PORT_FONT_GAMES + 1], PortFontFallback fallback,
                     uint8_t chr[PORT_FONT_CHR_SIZE], PortFontInfo *info)
{
    /* The port's own cursor when no loaded game has one: a triangle. */
    static const uint8_t k_own_cursor[8] = { 0x80u, 0xC0u, 0xE0u, 0xF0u, 0xF0u, 0xE0u, 0xC0u, 0x80u };
    const char *p;
    uint8_t tile[16];
    int g;
    if (info != NULL) { memset(info, 0, sizeof *info); }
    if (chr == NULL) { return; }
    memset(chr, 0, PORT_FONT_CHR_SIZE);
    if (info != NULL && rom != NULL) { info->font_game = (uint8_t)port_font_latest(rom); }
    for (p = PORT_FONT_CHARS; *p != '\0'; ++p) {
        uint8_t *dst = &chr[PORT_FONT_BG + (unsigned)port_font_tile(*p) * 16u];
        int found = 0;
        for (g = PORT_FONT_GAMES; g >= 1 && rom != NULL; --g) {
            if (port_font_glyph(g, &rom[g], *p, tile)) {
                memcpy(dst, tile, 16u);
                if (info != NULL) { info->glyph_game[(unsigned char)*p] = (uint8_t)g; }
                found = 1;
                break;
            }
        }
        if (!found && fallback != NULL) {
            uint8_t rows[8];
            if (fallback(*p, rows)) { memcpy(dst, rows, 8u); }
        }
    }
    for (g = PORT_FONT_GAMES; g >= 1 && rom != NULL; --g) {
        if (port_font_cursor(g, &rom[g], tile)) { break; }
    }
    if (rom != NULL && g >= 1) {
        memcpy(&chr[PORT_FONT_CURSOR_TILE * 16u], tile, 16u);
        if (info != NULL) { info->cursor_game = (uint8_t)g; }
    } else {
        memcpy(&chr[PORT_FONT_CURSOR_TILE * 16u], k_own_cursor, 8u);
    }
}
