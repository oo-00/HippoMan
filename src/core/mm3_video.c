/* mm3_video.c -- Mega Man 3's picture, scanline by scanline.  See mm3_video.h. */
#include "core/mm3_video.h"

#include <stdio.h>
#include <string.h>

#include "core/mm2_ppu.h"

static void inc_y(uint16_t *v);
static void inc_x(uint16_t *v);

void mm3_video_write(Mm3VideoRegs *r, uint16_t addr, uint8_t val)
{
    if (addr >= 0x8000u) {
        mm3_mmc3_write(&r->mapper, addr, val);
        return;
    }
    switch (addr) {
    case 0x2000u:
        r->ctrl = val;
        r->t = (uint16_t)((r->t & ~0x0C00u) | ((unsigned)(val & 3u) << 10));
        break;
    case 0x2001u:
        r->mask = val;
        break;
    case 0x2005u:
        if (r->w == 0u) {
            r->t = (uint16_t)((r->t & ~0x001Fu) | (val >> 3));
            r->fine_x = (uint8_t)(val & 7u);
        } else {
            r->t = (uint16_t)((r->t & ~0x73E0u) | ((unsigned)(val & 7u) << 12) | ((unsigned)(val & 0xF8u) << 2));
        }
        r->w ^= 1u;
        break;
    case 0x2006u:
        if (r->w == 0u) {
            r->t = (uint16_t)((r->t & 0x00FFu) | ((unsigned)(val & 0x3Fu) << 8));
        } else {
            r->t = (uint16_t)((r->t & 0xFF00u) | val);
            r->v = r->t;
        }
        r->w ^= 1u;
        break;
    case 0x2008u:                                      /* (not a register: a $2007 read, the MM1 lift's record) */
        if (val != 0u && (r->mask & 0x18u) != 0u) {    /* mid-picture, rendering: fceux's newppu steps the */
            inc_x(&r->v);                              /* fetch counters -- coarse X and Y */
            inc_y(&r->v);
        } else {
            r->v = (uint16_t)((r->v + ((r->ctrl & 0x04u) ? 32u : 1u)) & 0x7FFFu);
        }
        break;
    default:
        break;
    }
}

static void inc_y(uint16_t *v)
{
    if ((*v & 0x7000u) != 0x7000u) {
        *v = (uint16_t)(*v + 0x1000u);
    } else {
        unsigned y = (*v & 0x03E0u) >> 5;
        *v &= (uint16_t)~0x7000u;
        if (y == 29u)      { y = 0u; *v ^= 0x0800u; }
        else if (y == 31u) { y = 0u; }
        else               { ++y; }
        *v = (uint16_t)((*v & ~0x03E0u) | (y << 5));
    }
}

/* Does this write change what the line being fetched shows right away?
 * (PRG bank switches, which the game makes all frame long, do not.) */
static int immediate(const Mm3VideoRegs *r, uint16_t addr, uint8_t val)
{
    if (addr >= 0x8000u) {
        switch (addr & 0xE001u) {
        case 0x8000u: return ((val ^ r->mapper.bank_select) & 0x80u) != 0u;
        case 0x8001u: return (r->mapper.bank_select & 7u) < 6u && val != r->mapper.r[r->mapper.bank_select & 7u];
        case 0xA000u: return (val & 1u) != r->mapper.mirroring;
        default:      return 0;
        }
    }
    return addr == 0x2000u || addr == 0x2001u || (addr == 0x2005u && r->w == 0u) ||
           (addr == 0x2006u && r->w == 1u) || addr == 0x2008u;
}

#define POS(l, d) ((long)(l) * 341L + (long)(d))

/* Applies the writes before position `until`; notes whether one that shows
 * at once landed at or after `mid_from` (inside a visible line's fetches). */
static unsigned apply_until(Mm3VideoRegs *r, const Mm3VideoWrite *w, unsigned n, unsigned i,
                            long until, long mid_from, int *mid)
{
    while (i < n && POS(w[i].line, w[i].dot) < until) {
        if (POS(w[i].line, w[i].dot) >= mid_from && immediate(r, w[i].addr, w[i].val)) { *mid = 1; }
        mm3_video_write(r, w[i].addr, w[i].val);
        ++i;
    }
    return i;
}

static void copy_x(Mm3VideoRegs *r) { r->v = (uint16_t)((r->v & ~0x041Fu) | (r->t & 0x041Fu)); }
static void copy_y(Mm3VideoRegs *r) { r->v = (uint16_t)((r->v & ~0x7BE0u) | (r->t & 0x7BE0u)); }
static int  rendering(const Mm3VideoRegs *r) { return (r->mask & 0x18u) != 0u; }

void mm3_video_frame(Mm3VideoRegs *r, const Mm3VideoWrite *w, unsigned n, Mm3VideoLine lines[240])
{
    unsigned i = 0u;
    int line, mid = 0;
    const long never = POS(1000, 0);

    r->w = 0u;
    /* Vblank and the pre-render line: X copied at dot 257, Y over 280-304. */
    i = apply_until(r, w, n, i, POS(-1, 257), never, &mid);
    if (rendering(r)) { copy_x(r); }
    i = apply_until(r, w, n, i, POS(-1, 280), never, &mid);
    if (rendering(r)) { copy_y(r); }
    i = apply_until(r, w, n, i, POS(-1, 304), never, &mid);
    if (rendering(r)) { copy_y(r); }
    i = apply_until(r, w, n, i, POS(-1, 321), never, &mid);

    for (line = 0; line < 240; ++line) {
        Mm3VideoLine *l = &lines[line];
        unsigned first = i;
        l->v = r->v;
        l->t = r->t;
        l->fine_x = r->fine_x;
        l->w = r->w;
        l->ctrl = r->ctrl;
        l->mask = r->mask;
        l->mapper = r->mapper;
        /* This line's fetches began at dot 321 of the line before. */
        mid = 0;
        i = apply_until(r, w, n, i, POS(line, 256), POS(line - 1, 321), &mid);
        l->midline = (uint8_t)mid;
        l->mid_w = w + first;
        l->mid_n = (uint16_t)(i - first);
        if (rendering(r)) { inc_y(&r->v); }
        i = apply_until(r, w, n, i, POS(line, 257), never, &mid);
        if (rendering(r)) { copy_x(r); }
        i = apply_until(r, w, n, i, POS(line, 321), never, &mid);
        /* Writes from dot 321 on meet the next line's first fetches: they
         * are counted as that line's. */
    }
    while (i < n) { mm3_video_write(r, w[i].addr, w[i].val); ++i; }
}

static unsigned ciram_index(const Mm3Mmc3 *m, unsigned nt_addr)
{
    unsigned table = (nt_addr >> 10) & 3u;          /* $2000, $2400, $2800, $2C00 */
    unsigned phys = m->mirroring ? (table >> 1) : (table & 1u);
    return phys * 0x400u + (nt_addr & 0x3FFu);
}

static uint8_t chr_byte(const Mm3Rom *rom, const Mm3Mmc3 *m, unsigned addr)
{
    return rom->chr[(size_t)mm3_mmc3_chr_bank(m, (addr >> 10) & 7u) * 0x400u + (addr & 0x3FFu)];
}

static void put(uint8_t *out, unsigned x, unsigned y, uint8_t color, uint8_t mask)
{
    const uint8_t *rgb = mm2_ppu_sys_rgb((uint8_t)((mask & 1u) ? (color & 0x30u) : color));
    uint8_t *p = out + ((size_t)y * 256u + x) * 4u;
    p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2]; p[3] = 0xFFu;
}

static void inc_x(uint16_t *v)
{
    if ((*v & 0x1Fu) == 31u) { *v = (uint16_t)((*v & ~0x1Fu) ^ 0x0400u); }
    else                     { ++*v; }
}

/* A midline line's background (see mm3_video.h): bg[x] as the fast path
 * makes it, and each pixel's mask in mask_at[x]. */
/* A write takes effect for fetches from 1 dot after its stamp: measured,
 * the best fit to fceux over the capture gate's 119 frames.  Exact mid-line
 * pixels would need the CPU/PPU phase (up to 2 dots, frame by frame) and
 * the IRQ latency of the instruction interrupted (a few cycles): neither the
 * capture nor the port has them, so midline lines are reported apart. */
#define WRITE_DELAY 1L

static void midline_bg(const Mm3VideoLine *l, int y, const uint8_t ciram[0x800], const Mm3Rom *rom,
                       uint8_t bg[256], uint8_t mask_at[256])
{
    Mm3VideoRegs r;
    uint8_t lo[34], hi[34], at[34];
    uint8_t fx_at[256];
    unsigned i = 0u, k, x;
    long p;
    memset(&r, 0, sizeof r);
    r.v = l->v; r.t = l->t; r.fine_x = l->fine_x; r.w = l->w;
    r.ctrl = l->ctrl; r.mask = l->mask; r.mapper = l->mapper;
    /* The fetches: tiles 0-1 at dots 321 and 329 of the line before, tile
     * k >= 2 at dot 8(k-2)+1 of this one; coarse X steps 7 dots later. */
    for (k = 0u; k < 34u; ++k) {
        long f = (k < 2u) ? (long)(y - 1) * 341L + 321L + 8L * (long)k
                          : (long)y * 341L + 8L * (long)(k - 2u) + 1L;
        while (i < l->mid_n && POS(l->mid_w[i].line, l->mid_w[i].dot) + WRITE_DELAY <= f) {
            mm3_video_write(&r, l->mid_w[i].addr, l->mid_w[i].val);
            ++i;
        }
        if (rendering(&r)) {
            unsigned v = r.v, cx = v & 31u, cy = (v >> 5) & 31u, nt = 0x2000u | (v & 0x0C00u);
            unsigned tile = ciram[ciram_index(&r.mapper, nt | (cy << 5) | cx)];
            unsigned a = ciram[ciram_index(&r.mapper, nt | 0x3C0u | ((cy >> 2) << 3) | (cx >> 2))];
            unsigned base = ((r.ctrl & 0x10u) ? 0x1000u : 0u) + tile * 16u + ((v >> 12) & 7u);
            at[k] = (uint8_t)((a >> (((cy & 2u) ? 4u : 0u) | ((cx & 2u) ? 2u : 0u))) & 3u);
            lo[k] = chr_byte(rom, &r.mapper, base);
            hi[k] = chr_byte(rom, &r.mapper, base + 8u);
        } else {
            lo[k] = hi[k] = at[k] = 0u;
        }
        while (i < l->mid_n && POS(l->mid_w[i].line, l->mid_w[i].dot) + WRITE_DELAY <= f + 7L) {
            mm3_video_write(&r, l->mid_w[i].addr, l->mid_w[i].val);
            ++i;
        }
        if (rendering(&r)) { inc_x(&r.v); }
    }
    /* The fine X and the mask at each pixel's dot (x + 1). */
    memset(&r, 0, sizeof r);
    r.fine_x = l->fine_x; r.w = l->w; r.mask = l->mask; r.t = l->t; r.v = l->v;
    i = 0u;
    for (x = 0u; x < 256u; ++x) {
        p = (long)y * 341L + (long)x + 1L;
        while (i < l->mid_n && POS(l->mid_w[i].line, l->mid_w[i].dot) <= p) {
            mm3_video_write(&r, l->mid_w[i].addr, l->mid_w[i].val);
            ++i;
        }
        fx_at[x] = r.fine_x;
        mask_at[x] = r.mask;
    }
    for (x = 0u; x < 256u; ++x) {
        unsigned pos = x + fx_at[x], t = pos >> 3, bit = 7u - (pos & 7u), pix;
        pix = ((lo[t] >> bit) & 1u) | (((hi[t] >> bit) & 1u) << 1);
        if (!(mask_at[x] & 0x08u) || (x < 8u && !(mask_at[x] & 0x02u))) { pix = 0u; }
        bg[x] = (uint8_t)(pix ? (pix | (at[t] << 2)) : 0u);
    }
}

int mm3_video_nolimit;
Mm3VideoStats mm3_video_stats;
const Mm3VideoLine *mm3_video_last_lines;

void mm3_video_render(const uint8_t ciram[0x800], const uint8_t pal[32], const Mm3Rom *rom,
                      const Mm3VideoLine lines[240], const uint8_t oam[256], uint8_t *out_rgba)
{
    mm3_video_render_ex(ciram, pal, rom, lines, oam, NULL, 0u, 0, out_rgba);
}

void mm3_video_render_ex(const uint8_t ciram[0x800], const uint8_t pal[32], const Mm3Rom *rom,
                         const Mm3VideoLine lines[240], const uint8_t oam[256],
                         const uint8_t *extra, unsigned nextra, int nolimit, uint8_t *out_rgba)
{
    unsigned y;
    unsigned nspr = 64u + (nolimit ? nextra : 0u);
    memset(&mm3_video_stats, 0, sizeof mm3_video_stats);
    mm3_video_last_lines = lines;
    for (y = 0u; y < 240u; ++y) {
        const Mm3VideoLine *l = &lines[y];
        uint8_t bg[256];                              /* 2-bit pixel | palette << 2, 0 = transparent */
        uint8_t spr[256], spr_behind[256], spr_set[256];
        unsigned x, s, found = 0u;
        unsigned h = (l->ctrl & 0x20u) ? 16u : 8u;

        uint8_t mask_at[256];
        memset(bg, 0, sizeof bg);
        memset(mask_at, l->mask, sizeof mask_at);
        if (l->midline) {
            midline_bg(l, (int)y, ciram, rom, bg, mask_at);
        } else if (l->mask & 0x08u) {
            unsigned v = l->v;
            unsigned cy = (v >> 5) & 31u, fy = (v >> 12) & 7u, nty = (v >> 11) & 1u;
            unsigned base = (l->ctrl & 0x10u) ? 0x1000u : 0u;
            for (x = 0u; x < 256u; ++x) {
                unsigned px = l->fine_x + x;
                unsigned cx = (v & 31u) + (px >> 3);
                unsigned ntx = ((v >> 10) & 1u) ^ ((cx >> 5) & 1u);
                unsigned nt = 0x2000u | (nty << 11) | (ntx << 10);
                unsigned tile, at, sh, pix;
                uint8_t lo, hi;
                cx &= 31u;
                tile = ciram[ciram_index(&l->mapper, nt | (cy << 5) | cx)];
                at = ciram[ciram_index(&l->mapper, nt | 0x3C0u | ((cy >> 2) << 3) | (cx >> 2))];
                sh = ((cy & 2u) ? 4u : 0u) | ((cx & 2u) ? 2u : 0u);
                lo = chr_byte(rom, &l->mapper, base + tile * 16u + fy);
                hi = chr_byte(rom, &l->mapper, base + tile * 16u + fy + 8u);
                pix = (((unsigned)lo >> (7u - (px & 7u))) & 1u) | ((((unsigned)hi >> (7u - (px & 7u))) & 1u) << 1);
                if (x < 8u && (l->mask & 0x02u) == 0u) { pix = 0u; }
                bg[x] = (uint8_t)(pix ? (pix | (((at >> sh) & 3u) << 2)) : 0u);
            }
        }

        memset(spr_set, 0, sizeof spr_set);
        if ((l->mask | mask_at[0] | mask_at[255]) & 0x10u) {
            unsigned in_range = 0u;
            for (s = 0u; s < nspr; ++s) {
                const uint8_t *o = (s < 64u) ? oam + s * 4u : extra + (s - 64u) * 4u;
                unsigned row = y - ((unsigned)o[0] + 1u);
                unsigned addr, col;
                uint8_t lo, hi;
                if (y < (unsigned)o[0] + 1u || row >= h) { continue; }
                ++in_range;
                /* The hardware's 8 per line; with the sprite limit off
                 * (nolimit), every one in range, the extras (the game's
                 * own past its 64: the spill) behind the 64. */
                if (found >= 8u && !nolimit) { continue; }
                ++found;
                ++mm3_video_stats.drawn;
                if (s >= 64u) { ++mm3_video_stats.extra; }
                if (o[2] & 0x80u) { row = h - 1u - row; }
                if (h == 16u) {
                    addr = ((o[1] & 1u) ? 0x1000u : 0u) + (unsigned)(o[1] & 0xFEu) * 16u
                         + (row >= 8u ? 16u : 0u) + (row & 7u);
                } else {
                    addr = ((l->ctrl & 0x08u) ? 0x1000u : 0u) + (unsigned)o[1] * 16u + row;
                }
                lo = chr_byte(rom, &l->mapper, addr);
                hi = chr_byte(rom, &l->mapper, addr + 8u);
                for (col = 0u; col < 8u; ++col) {
                    unsigned sx = (unsigned)o[3] + col, bit, pix;
                    if (sx >= 256u) { break; }
                    if (spr_set[sx]) { continue; }             /* a lower OAM index is in front */
                    bit = (o[2] & 0x40u) ? col : 7u - col;
                    pix = (((unsigned)lo >> bit) & 1u) | ((((unsigned)hi >> bit) & 1u) << 1);
                    if (pix == 0u || !(mask_at[sx] & 0x10u) || (sx < 8u && (mask_at[sx] & 0x04u) == 0u)) { continue; }
                    spr_set[sx] = 1u;
                    spr[sx] = (uint8_t)(pix | ((o[2] & 3u) << 2));
                    spr_behind[sx] = (uint8_t)((o[2] & 0x20u) != 0u);
                }
            }
            if (in_range > 8u) { ++mm3_video_stats.lines_over8; }
        }

        for (x = 0u; x < 256u; ++x) {
            uint8_t color;
            if (spr_set[x] && !(spr_behind[x] && bg[x])) {
                color = pal[0x10u + spr[x]];
            } else if (bg[x]) {
                color = pal[bg[x]];
            } else {
                color = pal[0];
            }
            put(out_rgba, x, y, color, mask_at[x]);
        }
    }
}

void mm3_spill_reset(Mm3Spill *s)
{
    s->fresh = 1u;
    s->wrapped = 0u;
}

void mm3_spill_add(Mm3Spill *s, const uint8_t *page2, uint8_t y, uint8_t tile, uint8_t attr, uint8_t x)
{
    if (!mm3_video_nolimit) { return; }
    if (s->fresh) { s->n = 0u; s->fresh = 0u; }
    if (s->n >= MM3_SPILL_MAX) { return; }
    s->buf[s->n * 4u] = y;
    s->buf[s->n * 4u + 1u] = tile;
    s->buf[s->n * 4u + 2u] = attr;
    s->buf[s->n * 4u + 3u] = x;
    ++s->n;
    memcpy(s->page, page2, sizeof s->page);
}

void mm3_spill_latch(Mm3Spill *s, const uint8_t *page2)
{
    s->shown_n = 0u;
    if (!mm3_video_nolimit || s->n == 0u || memcmp(s->page, page2, sizeof s->page) != 0) { return; }
    memcpy(s->shown, s->buf, (size_t)s->n * 4u);
    s->shown_n = s->n;
}

/* ---- Widescreen: see mm3_video.h ------------------------------------------ */

/* The camera the picture was really drawn with: the most common horizontal
 * scroll (low byte) of the lines the background shows on, placed at the
 * screen nearest the engine's estimate (its RAM can be a frame ahead of the
 * picture, whose scroll the NMI latched a frame before).  -1 if no line
 * shows the background as a plain line. */
static long wide_cam(const Mm3VideoLine lines[240], long guess)
{
    unsigned hist[256], y, best = 0u, bi = 0u;
    long     c;
    memset(hist, 0, sizeof hist);
    for (y = 0u; y < 240u; ++y) {
        const Mm3VideoLine *l = &lines[y];
        if (l->midline || !(l->mask & 0x08u)) { continue; }
        ++hist[(((unsigned)l->v & 31u) * 8u + l->fine_x) & 0xFFu];
    }
    for (y = 0u; y < 256u; ++y) { if (hist[y] > best) { best = hist[y]; bi = y; } }
    if (best == 0u) { return -1L; }
    c = (guess & ~0xFFL) | (long)bi;                   /* the same screen, or a neighbour's */
    if (c - guess > 128L) { c -= 256L; } else if (guess - c > 128L) { c += 256L; }
    return c;
}


/* A line's vertical scroll, as the line of the 480-px column it shows minus
 * its screen line; and the picture's most common one.  A line that does not
 * follow from it (a late $2006, a split) is not the room's: no wings. */
static unsigned wide_dy(const Mm3VideoLine *l, unsigned y)
{
    unsigned yy = (((unsigned)l->v >> 11) & 1u) * 240u + (((unsigned)l->v >> 5) & 31u) * 8u
                + (((unsigned)l->v >> 12) & 7u);
    return (yy + 480u - y % 480u) % 480u;
}

static unsigned wide_main_dy(const Mm3VideoLine lines[240])
{
    unsigned hist[480], y, best = 0u, bi = 0u;
    memset(hist, 0, sizeof hist);
    for (y = 0u; y < 240u; ++y) {
        const Mm3VideoLine *l = &lines[y];
        if (l->midline || !(l->mask & 0x08u) || (((unsigned)l->v >> 5) & 31u) > 29u) { continue; }
        ++hist[wide_dy(l, y)];
    }
    for (y = 0u; y < 480u; ++y) { if (hist[y] > best) { best = hist[y]; bi = y; } }
    return bi;
}

static void put_view(uint8_t *out, unsigned x, unsigned y, uint8_t color, uint8_t mask)
{
    const uint8_t *rgb = mm2_ppu_sys_rgb((uint8_t)((mask & 1u) ? (color & 0x30u) : color));
    uint8_t *p = out + ((size_t)y * MM3_WIDE_VIEW_W + x) * 4u;
    p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2]; p[3] = 0xFFu;
}

void mm3_video_wide(const uint8_t pal[32], const Mm3Rom *rom, const Mm3VideoLine lines[240],
                    long cam_x, Mm3WideBg bg, const void *user,
                    const Mm3WideSprite *spr, unsigned nspr,
                    const uint8_t *centre, uint8_t *out)
{
    const unsigned W = MM3_WIDE_VIEW_W, WING = MM3_WIDE_WING_W;
    unsigned y;
    long     c = (bg != NULL) ? wide_cam(lines, cam_x) : -1L;
    unsigned dy = wide_main_dy(lines);

    if (c < 0L) { bg = NULL; } else { cam_x = c; }
    for (y = 0u; y < 240u; ++y) {
        const Mm3VideoLine *l = &lines[y];
        uint8_t *row = out + (size_t)y * W * 4u;
        uint8_t  opaque[MM3_WIDE_VIEW_W];
        int      ok = bg != NULL && !l->midline && (l->mask & 0x08u) != 0u;
        unsigned cy = ((unsigned)l->v >> 5) & 31u, fy = ((unsigned)l->v >> 12) & 7u;
        unsigned base = (l->ctrl & 0x10u) ? 0x1000u : 0u, sx, k;
        unsigned h = (l->ctrl & 0x20u) ? 16u : 8u;

        memcpy(row + (size_t)WING * 4u, centre + (size_t)y * 256u * 4u, 256u * 4u);
        memset(row, 0, (size_t)WING * 4u);
        memset(row + (size_t)(WING + 256u) * 4u, 0, (size_t)WING * 4u);
        memset(opaque, 0, sizeof opaque);
        if (ok) {                                     /* this line scrolled as the camera is? */
            unsigned lsx = ((unsigned)l->v & 31u) * 8u + l->fine_x;
            if (((lsx - (unsigned long)cam_x) & 0xFFu) != 0u || cy > 29u || wide_dy(l, y) != dy) { ok = 0; }
        }
        if (!ok) { continue; }

        for (sx = 0u; sx < W; ++sx) {
            long    wx;
            uint8_t tile, p2;
            unsigned bit, pix;
            uint8_t lo, hi;
            /* the centre's first 8 columns too when the game hides them
             * (PPUMASK bit 1): next to a wing they would be a black seam;
             * and the rest of the tile column they cut, which a game that
             * streams into the wrapped column can show half of (MM6) */
            if (sx == WING + ((l->mask & 0x02u) ? 0u : 8u + ((8u - l->fine_x) & 7u))) { sx = WING + 256u; }
            wx = cam_x + (long)sx - (long)WING;
            if (!bg(user, wx, cy, &tile, &p2)) { continue; }   /* black */
            lo  = chr_byte(rom, &l->mapper, base + (unsigned)tile * 16u + fy);
            hi  = chr_byte(rom, &l->mapper, base + (unsigned)tile * 16u + fy + 8u);
            bit = 7u - (unsigned)(wx & 7L);
            pix = (((unsigned)lo >> bit) & 1u) | ((((unsigned)hi >> bit) & 1u) << 1);
            opaque[sx] = (uint8_t)(pix != 0u);
            put_view(out, sx, y, pix ? pal[(p2 & 3u) * 4u + pix] : pal[0], l->mask);
        }

        if (spr == NULL || !(l->mask & 0x10u)) { continue; }
        for (k = nspr; k-- > 0u; ) {                  /* the first listed is drawn last (on top) */
            const Mm3WideSprite *s = &spr[k];
            unsigned r, addr, col;
            uint8_t  lo, hi;
            if (y < (unsigned)s->y + 1u || y - ((unsigned)s->y + 1u) >= h) { continue; }
            r = y - ((unsigned)s->y + 1u);
            if (s->attr & 0x80u) { r = h - 1u - r; }
            if (h == 16u) {
                addr = ((s->tile & 1u) ? 0x1000u : 0u) + (unsigned)(s->tile & 0xFEu) * 16u
                     + (r >= 8u ? 16u : 0u) + (r & 7u);
            } else {
                addr = ((l->ctrl & 0x08u) ? 0x1000u : 0u) + (unsigned)s->tile * 16u + r;
            }
            lo = chr_byte(rom, &l->mapper, addr);
            hi = chr_byte(rom, &l->mapper, addr + 8u);
            for (col = 0u; col < 8u; ++col) {
                long     vx = (long)s->x + (long)WING + (long)col;
                unsigned bit = (s->attr & 0x40u) ? col : 7u - col, pix, i;
                int      in_centre = vx >= (long)WING + ((l->mask & 0x04u) ? 0L : 8L) && vx < (long)(WING + 256u);
                uint8_t *p;
                const uint8_t *rgb;
                if (vx < 0L || vx >= (long)W) { continue; }
                if (in_centre && s->alpha == 0u) { continue; }   /* the centre is the game's */
                pix = (((unsigned)lo >> bit) & 1u) | ((((unsigned)hi >> bit) & 1u) << 1);
                if (pix == 0u) { continue; }
                if ((s->attr & 0x20u) && !in_centre && opaque[vx]) { continue; }
                rgb = mm2_ppu_sys_rgb((uint8_t)(((l->mask & 1u) ? 0x30u : 0x3Fu) &
                                                pal[0x10u + (s->attr & 3u) * 4u + pix]));
                p = row + (size_t)vx * 4u;
                if (s->alpha == 0u) {
                    p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2];
                } else {
                    for (i = 0u; i < 3u; ++i) {
                        p[i] = (uint8_t)((p[i] * (255u - s->alpha) + rgb[i] * s->alpha) / 255u);
                    }
                }
            }
        }
    }
}

void *mm3_video_wide_diag;

int mm3_video_wide_check(const uint8_t ciram[0x800], const Mm3VideoLine lines[240], long cam_x,
                         Mm3WideBg bg, const void *user, unsigned *ntiles)
{
    unsigned y, n = 0u, dy = wide_main_dy(lines);
    int      bad = 0;
    if (ntiles != NULL) { *ntiles = 0u; }
    if (bg == NULL || (cam_x = wide_cam(lines, cam_x)) < 0L) { return -1; }
    for (y = 0u; y < 240u; ++y) {
        const Mm3VideoLine *l = &lines[y];
        unsigned cy = ((unsigned)l->v >> 5) & 31u, lsx, x;
        if (l->midline || !(l->mask & 0x08u) || cy > 29u || (((unsigned)l->v >> 12) & 7u) != 0u) { continue; }
        lsx = ((unsigned)l->v & 31u) * 8u + l->fine_x;
        if (((lsx - (unsigned long)cam_x) & 0xFFu) != 0u || wide_dy(l, y) != dy) { continue; }
        for (x = (l->mask & 0x02u) ? 0u : 16u; x < 256u; x += 8u) {  /* (a hidden first column: the stream's) */
            long     wx = cam_x + (long)x;
            unsigned px = lsx + x + (((unsigned)l->v >> 10) & 1u) * 256u;
            unsigned cx = (px >> 3) & 31u, ntx = (px >> 8) & 1u;
            unsigned nt = 0x2000u | ((((unsigned)l->v >> 11) & 1u) << 11) | (ntx << 10);
            uint8_t  tile, p2, at;
            unsigned sh;
            if (!bg(user, wx, cy, &tile, &p2)) { continue; }   /* past the room: not drawn */
            ++n;
            at = ciram[ciram_index(&l->mapper, nt | 0x3C0u | ((cy >> 2) << 3) | (cx >> 2))];
            sh = ((cy & 2u) ? 4u : 0u) | ((cx & 2u) ? 2u : 0u);
            if (ciram[ciram_index(&l->mapper, nt | (cy << 5) | cx)] != tile || ((at >> sh) & 3u) != (p2 & 3u)) {
                ++bad;
                if (mm3_video_wide_diag != NULL) {
                    fprintf((FILE *)mm3_video_wide_diag, "  cam %lx x %u row %u: nt %02x/%u map %02x/%u\n", cam_x, x, cy,
                            ciram[ciram_index(&l->mapper, nt | (cy << 5) | cx)], (at >> sh) & 3u, tile, p2 & 3u);
                }
            }
        }
    }
    if (ntiles != NULL) { *ntiles = n; }
    return n == 0u ? -1 : bad;
}
