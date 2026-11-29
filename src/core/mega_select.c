/* mega_select.c -- the Mega Game stage select (M9); see the header.  The
 * layout, rules and words are the port's own; every tile, palette and
 * sprite comes from the games' own stage-select pictures. */
#include "mega_select.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Cells, row-major (two rows of five): each game's Robot Masters in
 * release order, Dr. Wily bottom right.  MM2's are its zones: 0 Heat,
 * 1 Air, 2 Wood, 3 Bubble, 4 Quick, 5 Flash, 6 Metal, 7 Crash.  MM3's are
 * its $61 bits (0 Needle, 1 Magnet, 2 Gemini, 3 Hard, 4 Top, 5 Snake,
 * 6 Spark, 7 Shadow), then the Doc Robots.  MM4's and MM5's are their
 * beaten bits (release order), then the castle cell; MM6's its beaten bits
 * (mm6_mega.h: $51's order) in release order, then the castle cell. */
static const int16_t k_layout[MEGA_GAMES][MEGA_CELLS] = {
    { 0, 1, 2, 3, 4,   5, -1, -1, -1, MEGA_WILY },          /* Cut Ice Bomb Fire Elec / Guts */
    { 6, 1, 3, 4, 7,   5,  0,  2, -1, MEGA_WILY },          /* Metal Air Bubble Quick Crash / Flash Heat Wood */
    { 0, 1, 2, 3, 4,   5,  6,  7, MEGA_DOC, MEGA_WILY },    /* Needle Magnet Gemini Hard Top / Snake Spark Shadow Doc */
    { 0, 1, 2, 3, 4,   5,  6,  7, -1, MEGA_WILY },          /* Bright Toad Drill Pharaoh Ring / Dust Dive Skull ($A9 bits) */
    { 0, 1, 2, 3, 4,   5,  6,  7, -1, MEGA_WILY },          /* Gravity Wave Stone Gyro Star / Charge Napalm Crystal ($6E bits) */
    { 0, 7, 3, 6, 2,   5,  1,  4, -1, MEGA_WILY }           /* Blizzard Centaur Flame Knight Plant / Tomahawk Wind Yamato ($51) */
};
static const uint8_t k_rm_count[MEGA_GAMES] = { 6u, 8u, 8u, 8u, 8u, 8u };
static const char *const k_game_label[MEGA_GAMES] = { "MEGA MAN", "MEGA MAN II", "MEGA MAN III", "MEGA MAN IV", "MEGA MAN V",
                                                      "MEGA MAN VI" };

/* A band's rows in its own PPU: MM1's, MM3's, MM4's, MM5's and MM6's at the top
 * of theirs, MM2's at the bottom (its picture's frames sit low); on the
 * bands, 15 each. */
#define LOCAL_LOW(g)   ((g) == 1u)
#define BAND_TOP(g)    (LOCAL_LOW(g) ? 15u : 0u)
#define LABEL_ROW(g)   (LOCAL_LOW(g) ? 15u : 1u)
#define FRAME_ROW(g, c) ((LOCAL_LOW(g) ? 17u : 3u) + 6u * ((c) / 5u))
#define FRAME_COL(c)   (1u + 6u * ((c) % 5u))
#define SRC_NT         0x2000u
#define DST_NT         0x2400u

int mega_cell_stage(uint8_t game, uint8_t cell)
{
    if (game >= MEGA_GAMES || cell >= MEGA_CELLS) { return -1; }
    return (int)k_layout[game][cell];
}

static uint8_t rm_all(uint8_t game)
{
    return (uint8_t)((1u << k_rm_count[game]) - 1u);
}

int mega_beaten(const MegaProgress *p, uint8_t game, int stage)
{
    if (p == NULL || game >= MEGA_GAMES || stage < 0) { return 0; }
    if (stage == (int)MEGA_WILY) { return p->wily[game] != 0u; }
    if (stage == (int)MEGA_DOC) { return (p->mm3_doc & MEGA_MM3_DOC_ALL) == MEGA_MM3_DOC_ALL; }
    return (p->beaten[game] >> stage) & 1;
}

int mega_open_set(const MegaProgress *p, uint8_t loaded, uint8_t game, int stage)
{
    int prev;
    if (p == NULL || game >= MEGA_GAMES || stage < 0) { return 0; }
    if (stage != (int)MEGA_WILY && stage != (int)MEGA_DOC) { return 1; }
    if ((p->beaten[game] & rm_all(game)) != rm_all(game)) { return 0; }
    if (stage == (int)MEGA_DOC) { return 1; }
    if (game == 2u && !mega_beaten(p, game, (int)MEGA_DOC)) { return 0; }
    for (prev = (int)game - 1; prev >= 0 && !((loaded >> prev) & 1u); --prev) { }
    return prev < 0 || p->wily[prev] != 0u;           /* the previous loaded game's Wily */
}

int mega_open(const MegaProgress *p, uint8_t game, int stage)
{
    return mega_open_set(p, (uint8_t)((1u << MEGA_GAMES) - 1u), game, stage);
}

int mega_all_clear_set(const MegaProgress *p, uint8_t loaded)
{
    unsigned g;
    if (p == NULL || loaded == 0u) { return 0; }
    for (g = 0u; g < MEGA_GAMES; ++g) { if (((loaded >> g) & 1u) && p->wily[g] == 0u) { return 0; } }
    return 1;
}

int mega_all_clear(const MegaProgress *p, unsigned games)
{
    if (games > MEGA_GAMES) { games = MEGA_GAMES; }
    return mega_all_clear_set(p, (uint8_t)((1u << games) - 1u));
}

void mega_band_rows(uint8_t game, uint8_t *top, uint8_t *bottom)
{
    if (top != NULL)    { *top = (uint8_t)BAND_TOP(game); }
    if (bottom != NULL) { *bottom = (uint8_t)(BAND_TOP(game) + 15u); }
}

int mega_band_of(const MegaSelect *ms, uint8_t game)
{
    unsigned b;
    if (ms == NULL) { return -1; }
    for (b = 0u; b < ms->games && b < MEGA_GAMES; ++b) { if (ms->band[b] == game) { return (int)b; } }
    return -1;
}

unsigned mega_band_screen_row(const MegaSelect *ms, uint8_t game)
{
    int b = mega_band_of(ms, game);
    return 15u * (unsigned)(b < 0 ? 0 : b);
}

void mega_cell_rect(const MegaSelect *ms, uint8_t game, uint8_t cell, int *x, int *y)
{
    if (x != NULL) { *x = (int)FRAME_COL(cell) * 8; }
    if (y != NULL) {
        *y = ((int)FRAME_ROW(game, cell) - (int)BAND_TOP(game) + (int)mega_band_screen_row(ms, game)) * 8;
    }
}

/* Where the screen should be: the cursor's band in full (the top two
 * bands, or the bottom two). */
static uint16_t view_target(const MegaSelect *ms)
{
    unsigned rows = 15u * ms->games;
    unsigned top = mega_band_screen_row(ms, ms->game), max;
    if (rows <= MEGA_ROWS_SHOWN) { return 0u; }
    max = (rows - MEGA_ROWS_SHOWN) * 8u;
    if (top * 8u < ms->view_y) { return (uint16_t)(top * 8u); }
    if ((top + 15u) * 8u > ms->view_y + MEGA_ROWS_SHOWN * 8u) {
        unsigned y = (top + 15u) * 8u - MEGA_ROWS_SHOWN * 8u;
        return (uint16_t)(y > max ? max : y);
    }
    return ms->view_y;
}

void mega_init_set(MegaSelect *ms, const MegaProgress *p, uint8_t loaded)
{
    unsigned g;
    if (ms == NULL) { return; }
    memset(ms, 0, sizeof *ms);
    if (p != NULL) { ms->p = *p; }
    loaded = (uint8_t)(loaded & ((1u << MEGA_GAMES) - 1u));
    if (loaded == 0u) { loaded = 0x03u; }
    ms->loaded = loaded;
    for (g = 0u; g < MEGA_GAMES; ++g) {
        if ((loaded >> g) & 1u) { ms->band[ms->games++] = (uint8_t)g; }
    }
    ms->game = ms->band[0];             /* the cursor: the top band's first cell */
    ms->prev_pad = 0xFFu;               /* a button held on entry is not a press */
}

void mega_init(MegaSelect *ms, const MegaProgress *p, unsigned games)
{
    if (games < 2u || games > MEGA_GAMES) { games = 2u; }
    mega_init_set(ms, p, (uint8_t)((1u << games) - 1u));
}

/* The nearest filled cell of global row r (0 to 2 x bands - 1) to column col. */
static void mega_land(MegaSelect *ms, unsigned r, unsigned col)
{
    unsigned d;
    uint8_t g = ms->band[(r / 2u) % MEGA_GAMES], base = (uint8_t)((r % 2u) * 5u);
    for (d = 0u; d < 5u; ++d) {
        if (col >= d && mega_cell_stage(g, (uint8_t)(base + col - d)) >= 0) {
            ms->game = g;  ms->cell = (uint8_t)(base + col - d);  return;
        }
        if (col + d < 5u && mega_cell_stage(g, (uint8_t)(base + col + d)) >= 0) {
            ms->game = g;  ms->cell = (uint8_t)(base + col + d);  return;
        }
    }
}

int mega_step(MegaSelect *ms, uint8_t pad)
{
    uint8_t press;
    if (ms == NULL) { return -1; }
    press = (uint8_t)(pad & (uint8_t)~ms->prev_pad);
    ms->prev_pad = pad;
    ms->frame++;
    {                                                        /* the scroll, 8 a frame */
        uint16_t t = view_target(ms);
        if (ms->view_y < t) { ms->view_y = (uint16_t)(ms->view_y + 8u > t ? t : ms->view_y + 8u); }
        else if (ms->view_y > t) { ms->view_y = (uint16_t)(ms->view_y < t + 8u ? t : ms->view_y - 8u); }
    }
    if (press & 0x09u) {                                     /* Start, A */
        int st = mega_cell_stage(ms->game, ms->cell);
        if (st >= 0 && mega_open_set(&ms->p, ms->loaded, ms->game, st)) { return (ms->game << 8) | st; }
        return -1;
    }
    if (press & 0xC0u) {                                     /* Left, Right */
        unsigned base = (ms->cell / 5u) * 5u, col = ms->cell % 5u, n;
        for (n = 0u; n < 5u; ++n) {
            col = (press & 0x80u) ? (col + 1u) % 5u : (col + 4u) % 5u;
            if (mega_cell_stage(ms->game, (uint8_t)(base + col)) >= 0) {
                ms->cell = (uint8_t)(base + col);
                break;
            }
        }
        ms->frame = 0u;
    } else if (press & 0x30u) {                              /* Up, Down */
        int b = mega_band_of(ms, ms->game);
        unsigned rows = ms->games * 2u, r = (unsigned)(b < 0 ? 0 : b) * 2u + ms->cell / 5u;
        r = (press & 0x20u) ? (r + 1u) % rows : (r + rows - 1u) % rows;
        mega_land(ms, r, ms->cell % 5u);
        ms->frame = 0u;
    }
    return -1;
}

/* ── Building a band ───────────────────────────────────────────────────── */

static uint8_t nt_get(const uint8_t *vram, uint16_t base, unsigned col, unsigned row)
{
    return vram[base + row * 32u + col];
}

static void nt_put(uint8_t *vram, uint16_t base, unsigned col, unsigned row, uint8_t t)
{
    vram[base + row * 32u + col] = t;
}

/* The palette of the 16x16 quadrant (qx, qy) of the nametable at base. */
static uint8_t quad_get(const uint8_t *vram, uint16_t base, unsigned qx, unsigned qy)
{
    uint8_t a = vram[base + 0x3C0u + (qy / 2u) * 8u + qx / 2u];
    return (uint8_t)((a >> (((qy & 1u) ? 4u : 0u) + ((qx & 1u) ? 2u : 0u))) & 3u);
}

static void quad_put(uint8_t *vram, uint16_t base, unsigned qx, unsigned qy, uint8_t p)
{
    unsigned i = base + 0x3C0u + (qy / 2u) * 8u + qx / 2u;
    unsigned sh = ((qy & 1u) ? 4u : 0u) + ((qx & 1u) ? 2u : 0u);
    vram[i] = (uint8_t)((vram[i] & ~(3u << sh)) | ((unsigned)p << sh));
}

/* The game's select font (MM1's and MM2's: A-Z at $01-$1A, space $20;
 * MM3's: A at $0A, space $25). */
static uint8_t font_tile(const MegaGameSrc *src, char c)
{
    return (c >= 'A' && c <= 'Z') ? (uint8_t)(c - 'A' + src->font_a) : src->font_space;
}

static void put_text(uint8_t *vram, const MegaGameSrc *src, unsigned col, unsigned row, const char *s)
{
    for (; *s != '\0' && col < 32u; ++s, ++col) { nt_put(vram, DST_NT, col, row, font_tile(src, *s)); }
}

/* A cell's index in the source's arrays: the Robot Masters, then MM3's Doc
 * Robot, then Wily. */
static unsigned src_index(uint8_t game, int st)
{
    if (st == (int)MEGA_DOC) { return k_rm_count[game]; }
    if (st == (int)MEGA_WILY) { return (unsigned)k_rm_count[game] + (game == 2u ? 1u : 0u); }
    return (unsigned)st;
}

/* The stage's name as its picture letters it: up to 16 tiles, blanks
 * trimmed, the two lines of MM2's joined by a space. */
static unsigned stage_name(const uint8_t *vram, const MegaGameSrc *src, unsigned k, uint8_t out[16])
{
    unsigned n = 0u, line, i, width = (src->name_rows == 1u) ? 7u : 6u;
    if (src->name[k] != NULL) {                              /* named by the port */
        for (i = 0u; src->name[k][i] != '\0' && n < 16u; ++i) { out[n++] = font_tile(src, src->name[k][i]); }
        return n;
    }
    for (line = 0u; line < src->name_rows; ++line) {
        uint8_t buf[8];
        unsigned a = 0u, b = width;
        for (i = 0u; i < width; ++i) {
            buf[i] = nt_get(vram, SRC_NT, (unsigned)src->col[k] + i, (unsigned)src->row[k] + 6u + line);
        }
        while (a < b && buf[a] == src->font_space) { ++a; }
        while (b > a && buf[b - 1u] == src->font_space) { --b; }
        if (a == b) { continue; }
        if (n != 0u && n < 16u) { out[n++] = src->font_space; }
        for (i = a; i < b && n < 16u; ++i) { out[n++] = buf[i]; }
    }
    return n;
}

void mega_build_band(const MegaSelect *ms, uint8_t game, uint8_t *vram,
                     const uint8_t *src_oam, const MegaGameSrc *src, uint8_t oam_out[256])
{
    unsigned r, c, cell, o = 0u;
    uint8_t top = (uint8_t)BAND_TOP(game), bottom = (uint8_t)(BAND_TOP(game) + 15u);
    if (ms == NULL || vram == NULL || src == NULL || oam_out == NULL) { return; }
    memset(oam_out, 0xF8, 256u);
    /* the background: each row as the picture's own at its left edge */
    for (r = top; r < bottom && r < 30u; ++r) {
        uint8_t t = nt_get(vram, SRC_NT, 0u, r), p = quad_get(vram, SRC_NT, 0u, r / 2u);
        for (c = 0u; c < 32u; ++c) {
            nt_put(vram, DST_NT, c, r, t);
            quad_put(vram, DST_NT, c / 2u, r / 2u, p);
        }
    }
    /* the frames, their palettes and faces */
    for (cell = 0u; cell < MEGA_CELLS; ++cell) {
        int st = mega_cell_stage(game, (uint8_t)cell);
        unsigned k, dc = FRAME_COL(cell), dr = FRAME_ROW(game, cell), i, j, e;
        if (st < 0) { continue; }
        k = src_index(game, st);
        for (j = 0u; j < 6u; ++j) {
            for (i = 0u; i < 6u; ++i) {
                nt_put(vram, DST_NT, dc + i, dr + j,
                       nt_get(vram, SRC_NT, (unsigned)src->col[k] + i, (unsigned)src->row[k] + j));
            }
        }
        for (j = 0u; j < 4u; ++j) {           /* (both at odd tiles: the same quadrant phase) */
            for (i = 0u; i < 4u; ++i) {
                quad_put(vram, DST_NT, (dc - 1u) / 2u + i, (dr - 1u) / 2u + j,
                         quad_get(vram, SRC_NT, ((unsigned)src->col[k] - 1u) / 2u + i,
                                  ((unsigned)src->row[k] - 1u) / 2u + j));
            }
        }
        for (e = src->face_first[k]; e < (unsigned)src->face_first[k] + src->face_count[k] && o < 256u; ++e) {
            int sy = (int)src_oam[e * 4u] + 1, sx = (int)src_oam[e * 4u + 3u];
            int fy = (int)src->row[k] * 8, fx = (int)src->col[k] * 8;
            /* only the face: sprites of the set outside its frame (MM1 has
             * some parked off the picture) are left out */
            if (src_oam[e * 4u] >= 0xEFu || sy < fy - 8 || sy >= fy + 56 || sx < fx - 8 || sx >= fx + 56) {
                continue;
            }
            oam_out[o]      = (uint8_t)(src_oam[e * 4u] + (int)(dr - src->row[k]) * 8);
            oam_out[o + 1u] = src_oam[e * 4u + 1u];
            oam_out[o + 2u] = src_oam[e * 4u + 2u];
            oam_out[o + 3u] = (uint8_t)(src_oam[e * 4u + 3u] + (int)(dc - src->col[k]) * 8);
            o += 4u;
        }
    }
    /* the header: the game, and what the cursor is on */
    put_text(vram, src, 1u, LABEL_ROW(game), k_game_label[game]);
    if (ms->p.wily[game]) {                  /* its Wily stages cleared */
        put_text(vram, src, 2u + (unsigned)strlen(k_game_label[game]), LABEL_ROW(game), "CLEAR");
    }
    if (ms->game == game) {
        int st = mega_cell_stage(game, ms->cell);
        uint8_t name[16];
        unsigned n = 0u, i;
        if (st >= 0 && !mega_open_set(&ms->p, ms->loaded, game, st)) {
            static const char k_locked[] = "LOCKED";
            for (n = 0u; k_locked[n] != '\0'; ++n) { name[n] = font_tile(src, k_locked[n]); }
        } else if (st >= 0) {
            n = stage_name(vram, src, src_index(game, st), name);
        }
        for (i = 0u; i < n; ++i) { nt_put(vram, DST_NT, 31u - n + i, LABEL_ROW(game), name[i]); }
    }
}

/* ── The save ──────────────────────────────────────────────────────────── */

size_t mega_save_text(const MegaProgress *p, char *out, size_t out_len)
{
    int n;
    if (p == NULL || out == NULL) { return 0u; }
    n = snprintf(out, out_len,
                 "# mm2port Mega Game save\n"
                 "mm1_beaten=%u\nmm1_wily=%u\nmm2_beaten=%u\nmm2_wily=%u\n"
                 "mm3_beaten=%u\nmm3_doc=%u\nmm3_wily=%u\n"
                 "mm4_beaten=%u\nmm4_castle=%u\nmm4_wily=%u\n"
                 "mm5_beaten=%u\nmm5_castle=%u\nmm5_wily=%u\n"
                 "mm6_beaten=%u\nmm6_castle=%u\nmm6_wily=%u\n"
                 "mm1_weapons=%u\nmm2_items=%u\nmm3_weapons=%u\nmm4_weapons=%lu\nmm5_weapons=%lu\nmm6_marks=%lu\n"
                 "complete=%u\nbosses=%u\ndeaths=%u\nframes=%lu\ncomplete_games=%u\n",
                 p->beaten[0], p->wily[0], p->beaten[1], p->wily[1],
                 p->beaten[2], p->mm3_doc, p->wily[2],
                 p->beaten[3], p->mm4_castle, p->wily[3],
                 p->beaten[4], p->mm5_castle, p->wily[4],
                 p->beaten[5], p->mm6_castle, p->wily[5],
                 p->mm1_weapons, p->mm2_weapons_hi, p->mm3_weapons,
                 (unsigned long)p->mm4_weapons, (unsigned long)p->mm5_weapons, (unsigned long)p->mm6_marks,
                 p->complete, p->bosses, p->deaths, (unsigned long)p->frames, p->complete_set);
    return (n > 0) ? (size_t)n : 0u;
}

int mega_load_text(MegaProgress *p, const char *text)
{
    int got = 0, set_seen = 0;
    unsigned g;
    if (p == NULL || text == NULL) { return 0; }
    while (*text != '\0') {
        char key[32];
        unsigned long v;
        if (sscanf(text, "%31[a-z0-9_]=%lu", key, &v) == 2) {
            if (strcmp(key, "mm1_beaten") == 0)       { p->beaten[0] = (uint8_t)(v & 0x3Fu); got = 1; }
            else if (strcmp(key, "mm1_wily") == 0)    { p->wily[0] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm2_beaten") == 0)  { p->beaten[1] = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm2_wily") == 0)    { p->wily[1] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm3_beaten") == 0)  { p->beaten[2] = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm3_doc") == 0)     { p->mm3_doc = (uint8_t)(v & MEGA_MM3_DOC_ALL); got = 1; }
            else if (strcmp(key, "mm3_wily") == 0)    { p->wily[2] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm3_weapons") == 0) { p->mm3_weapons = (uint16_t)(v & 0x7FFu); got = 1; }
            else if (strcmp(key, "mm4_beaten") == 0)  { p->beaten[3] = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm4_wily") == 0)    { p->wily[3] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm4_castle") == 0)  { p->mm4_castle = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm4_weapons") == 0) { p->mm4_weapons = (uint32_t)v; got = 1; }
            else if (strcmp(key, "mm5_beaten") == 0)  { p->beaten[4] = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm5_wily") == 0)    { p->wily[4] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm5_castle") == 0)  { p->mm5_castle = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm5_weapons") == 0) { p->mm5_weapons = (uint32_t)v; got = 1; }
            else if (strcmp(key, "mm6_beaten") == 0)  { p->beaten[5] = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm6_wily") == 0)    { p->wily[5] = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "mm6_castle") == 0)  { p->mm6_castle = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm6_marks") == 0)   { p->mm6_marks = (uint32_t)v; got = 1; }
            else if (strcmp(key, "mm1_weapons") == 0) { p->mm1_weapons = (uint8_t)v; got = 1; }
            else if (strcmp(key, "mm2_items") == 0)   { p->mm2_weapons_hi = (uint8_t)v; got = 1; }
            else if (strcmp(key, "complete") == 0)    { p->complete = (uint8_t)(v != 0u); got = 1; }
            else if (strcmp(key, "bosses") == 0)      { p->bosses = (uint16_t)v; got = 1; }
            else if (strcmp(key, "deaths") == 0)      { p->deaths = (uint16_t)v; got = 1; }
            else if (strcmp(key, "frames") == 0)      { p->frames = (uint32_t)v; got = 1; }
            else if (strcmp(key, "complete_games") == 0) { p->complete_set = (uint8_t)(v & 0x3Fu); set_seen = 1; got = 1; }
        }
        while (*text != '\0' && *text != '\n') { ++text; }
        if (*text == '\n') { ++text; }
    }
    if (p->complete && !set_seen) {                  /* an old save: the games it was clear with */
        for (g = 0u; g < MEGA_GAMES; ++g) { if (p->wily[g]) { p->complete_set = (uint8_t)(p->complete_set | (1u << g)); } }
    }
    return got;
}
