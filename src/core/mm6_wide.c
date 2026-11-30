/* mm6_wide.c -- Mega Man 6's widescreen wings (lift_wide.h,
 * docs/WIDESCREEN_PLAN.md §3).  Pure reads of the ROM and of the RAM copy
 * the picture's pass left (LiftWideSrc); nothing of the game's is written.
 *
 * The map, as mm6_column_build reads it (mm6_stage.c), R6 = $6E, R7 = $6F:
 * column (u8)($52 + screen*8 + px/32) of map row $53 + y/32 (a page of
 * 256 32-px blocks); the block's four 16-px metatiles at ($67:$66) +
 * block*4 (TL TR BL BR); a metatile's tile k (TL TR BL BR) at
 * ($63+k:$62) + mt and its attribute at ($63+4:$62) + mt -- or, broken
 * ($0340 bit mt), at $9B00+k*256+mt and $9F00+mt.
 *
 * The room: $71 (the screen objects'): bit 0 the camera may pass the right
 * end of its screen, bit 1 the left (mm6_camera_move's clamps).
 *
 * Known residue in the gate (the game's own picture, not the decoder): one
 * nametable wide (horizontal mirroring), the column streamed at the right
 * edge lands in the left edge's second column (x 8-15) at fine X 4-7, and
 * its attribute byte's other half there too; the boss doors' tiles; Plant's
 * big one drawn in the nametable.
 */
#include "core/lift_wide.h"

#define R(a) (s->ram[(a) & 0x7FFu])

/* A byte of the CPU's $8000-$FFFF with R6 = b6 and R7 = b7. */
static uint8_t prg(const LiftWideSrc *s, unsigned b6, unsigned b7, unsigned addr)
{
    addr &= 0xFFFFu;
    if (addr >= 0xE000u) { return lift_prg(s->rom, 0x3Fu, addr); }
    if (addr >= 0xC000u) { return lift_prg(s->rom, 0x3Eu, addr); }
    return lift_prg(s->rom, addr >= 0xA000u ? b7 : b6, addr);
}

static long cam(const LiftWideSrc *s)
{
    return (long)R(0x57u) * 256L + R(0x56u);
}

static int ok(const LiftWideSrc *s)
{
    if (R(0xF0u) != 0u) { return 0; }                 /* won, dead, game over */
    if (!(R(0xFDu) & 0x08u)) { return 0; }            /* the background off */
    if (R(0x03A0u) != 4u) { return 0; }               /* Mega Man not in play (3: the beam; READY) */
    if (R(0x29u) != 0x3Au) { return 0; }              /* thread 0's stack ($29, mm6_yield) not at the stage
                                                         loop's wait ($CD5C): a slide, door, menu, scene */
    if (R(0x03B7u) & 0x02u) { return 0; }             /* the weapon menu */
    if (R(0x58u) != 0u || R(0x59u) != 0u || R(0xF9u) != 0u) { return 0; }   /* a vertical slide */
    if (R(0x069Du) != 0u) { return 0; }               /* a boss drawn in the background, scrolled apart */
    if (R(0xF7u) != R(0x56u)) { return 0; }           /* a slide's last steps (scroll_left) */
    /* The raster splits ($F4, the first handler $0677 of the table at
     * $C116): only Tomahawk's far background ($0C, $C2D7: the band at half
     * the scroll, then $C2F0: the camera's again) -- its band's lines are
     * scrolled apart and black (but see bg).  The others ($07's fixed ground
     * at a scroll of 0, Tomahawk's shake, Blizzard's floor, Knight's press,
     * Centaur's water, the castles' machines) start lines at $2006
     * addresses, scroll 0: black wings. */
    if (R(0xF4u) != 0u && R(0x0677u) != 0x0Cu) { return 0; }
    return 1;
}

/* The room's ends from $71 (mm6_camera_move's clamps): [*lo, *hi) world X. */
static void room(const LiftWideSrc *s, long *lo, long *hi)
{
    long scr = R(0x57u);
    uint8_t f = R(0x71u);
    *lo = (f & 2u) ? -1L : scr * 256L;
    *hi = (f & 1u) ? 0x7FFFFFFFL : ((R(0x56u) == 0u ? scr : scr + 1L) + 1L) * 256L;
}

static int bg(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal)
{
    const LiftWideSrc *s = (const LiftWideSrc *)user;
    unsigned b6 = R(0x6Eu), b7 = R(0x6Fu), px, col, blk, bptr, mt, k, page, attr;
    long lo, hi;
    if (wx < 0L || wx > 0xFFFFL || row > 29u) { return 0; }
    if (R(0xF4u) != 0u && R(0x0677u) == 0x0Cu &&       /* the far band scrolled as the camera (at 0): */
        ((((unsigned)R(0x57u) << 8) | (uint8_t)(R(0xF7u) + R(0x069Du))) >> 1 & 0xFFu) == R(0x56u) &&
        row >= (unsigned)(R(0x0672u) >> 3) && row <= (unsigned)((R(0x0672u) + 0x31u) >> 3)) {
        return 0;                                     /* not the map (a strip of its own): black */
    }
    room(s, &lo, &hi);
    if (wx < lo || wx >= hi) { return 0; }
    px   = (unsigned)wx & 0xFFu;
    col  = (uint8_t)(R(0x52u) + ((unsigned)(wx >> 8) << 3) + (px >> 5));
    blk  = prg(s, b6, b7, ((unsigned)(uint8_t)(R(0x53u) + (row >> 2)) << 8) | col);
    bptr = ((((unsigned)R(0x67u) << 8) | R(0x66u)) + blk * 4u) & 0xFFFFu;
    bptr = (bptr & 0xFF00u) | ((bptr + ((px >> 4) & 1u) + ((row >> 1) & 1u) * 2u) & 0xFFu);
    mt   = prg(s, b6, b7, bptr);
    k    = ((px >> 3) & 1u) + (row & 1u) * 2u;
    if (R(0x0340u + (mt >> 3)) & (1u << (mt & 7u))) {          /* broken ($DFB1: 01 02 .. 80) */
        page = 0x9Bu + k;
        attr = prg(s, b6, b7, 0x9F00u + mt);
    } else {
        page = (uint8_t)(R(0x63u) + k);
        attr = prg(s, b6, b7, ((((unsigned)(uint8_t)(R(0x63u) + 4u)) << 8) | R(0x62u)) + mt);
    }
    *tile = prg(s, b6, b7, ((page << 8) | R(0x62u)) + mt);
    *pal  = (uint8_t)(attr & 3u);
    return 1;
}

/* draw_frame's emit (mm6_objects.c) for the frame at p (bank pair b6/b7)
 * at 16-bit screen X sx, screen Y y0, flips f ($8D: bits 7/6/5). */
static unsigned frame(const LiftWideSrc *s, unsigned b6, unsigned b7, unsigned p, long sx, int y0,
                      uint8_t f, uint8_t alpha, Mm3WideSprite *out, unsigned max)
{
    unsigned n = 0u, cnt, id, of, tl, i;
    int hf = (f & 0x40u) != 0u, vf = (f & 0x80u) != 0u;
    cnt = prg(s, b6, b7, p);
    id  = prg(s, b6, b7, p + 1u);
    of  = prg(s, b6, b7, 0x8400u + id) | ((unsigned)prg(s, b6, b7, 0x8500u + id) << 8);
    tl  = (p + 2u) & 0xFFFFu;
    if (hf) { sx -= 8L; }
    if (vf) { if (y0 < 8) { return 0u; } y0 -= 8; }
    for (i = 0u; i <= cnt && n < max; ++i) {
        uint8_t dy = prg(s, b6, b7, of + 2u * i), dx = prg(s, b6, b7, of + 2u * i + 1u);
        int     y  = vf ? y0 - (int8_t)dy : y0 + (int8_t)dy;
        long    x  = hf ? sx - (int8_t)dx : sx + (int8_t)dx;
        uint8_t a  = prg(s, b6, b7, tl + 2u * i + 1u);
        if (y < 0 || y > 255) {
            if (!hf || vf) { continue; }              /* ($E353's test is lost: its Y wraps) */
            y &= 0xFF;
        }
        if (x < -8L - 72L || x >= 256L + 72L) { continue; }
        out[n].x     = (int16_t)x;
        out[n].y     = (uint8_t)y;
        out[n].tile  = prg(s, b6, b7, tl + 2u * i);
        out[n].attr  = (uint8_t)((f & 0xC0u) ? (a ^ f) : (a | f));
        out[n].alpha = alpha;
        ++n;
    }
    return n;
}

/* The frame the animation at anim (its pair b6/b7) shows at index i. */
static unsigned frame_ptr(const LiftWideSrc *s, unsigned b6, unsigned b7, unsigned anim, unsigned i)
{
    uint8_t pick = prg(s, b6, b7, anim + (uint8_t)(i + 1u));
    if (prg(s, b6, b7, anim) & 0x80u) {
        return prg(s, b6, b7, 0x8100u + pick) | ((unsigned)prg(s, b6, b7, 0x8300u + pick) << 8);
    }
    return prg(s, b6, b7, 0x8000u + pick) | ((unsigned)prg(s, b6, b7, 0x8200u + pick) << 8);
}

/* draw_slot's (mm6_objects.c) emit, read only, at the 16-bit screen X. */
static unsigned sprites(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s);
    unsigned x, n = 0u;
    for (x = 0u; x < 23u && n < max; ++x) {
        uint8_t  fl = R(0x03B7u + x), f;
        unsigned b6, anim;
        long     sx;
        if (R(0x03A0u + x) == 0u || (fl & 3u) || R(0x04B4u + x) != 0u) { continue; }
        sx = (long)R(0x046Fu + x) * 256L + R(0x0486u + x) - c;
        if (sx < -160L || sx >= 256L + 160L) { continue; }
        f    = (uint8_t)((x == 6u ? R(0x03BDu) : fl) & 0xE0u);
        b6   = R(0x0458u + x);
        anim = (unsigned)R(0x053Eu + x) | ((unsigned)R(0x0527u + x) << 8);
        {
            unsigned n0 = n;
            n += frame(s, b6, b6 + 1u, frame_ptr(s, b6, b6 + 1u, anim, R(0x0510u + x)), sx,
                       (int)(uint8_t)(R(0x04CBu + x) - R(0xF9u)), f, 0u, out + n, max - n);
            lift_wide_tag(out, n0, n, (x >= 8u && x <= 21u) ? x : 0xFFu);   /* enemies: can fade out */
        }
    }
    return n;
}

/* Standard spawn: the list's entries in the wings the spawner has not
 * reached (spawner, mm6_game.c; the list in the $3A/$3B pair, its pointers
 * $74 screens, $78 X, $7C Y, $7E types), each at its first frame. */
static unsigned ghosts(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s), lo, hi, mx;
    unsigned i, n = 0u, ns, nx, ny, nt;
    room(s, &lo, &hi);
    ns = R(0x74u) | ((unsigned)R(0x75u) << 8);
    nx = R(0x78u) | ((unsigned)R(0x79u) << 8);
    ny = R(0x7Cu) | ((unsigned)R(0x7Du) << 8);
    nt = R(0x7Eu) | ((unsigned)R(0x7Fu) << 8);
    if (ns < 0x8000u || ns >= 0xC000u) { return 0u; }
    mx = (long)R(0x046Fu) * 256L + R(0x0486u);
    for (i = 0u; i < 256u && n < max; ++i) {
        uint8_t  scr = prg(s, 0x3Au, 0x3Bu, ns + i), type, k;
        long     wx;
        unsigned code, cb, b6, anim, id;
        int      live = 0;
        if (scr & 0x80u) { break; }                   /* the list's end */
        wx = (long)scr * 256L + prg(s, 0x3Au, 0x3Bu, nx + i);
        if (!((i >= R(0x0649u) && wx > c + 0xFEL && wx <= c + 256L + 72L + 16L) ||
              (i < R(0x064Au) && wx < c + 8L && wx >= c - 72L - 16L))) { continue; }
        if (wx < lo || wx >= hi) { continue; }
        type = prg(s, 0x3Au, 0x3Bu, nt + i);
        if (type == 0x80u) { continue; }              /* a screen object */
        if (R(0x0650u + (i >> 3)) & (1u << (i & 7u))) { continue; }   /* killed for good */
        for (k = 1u; k < 22u; ++k) {
            if (R(0x03A0u + k) != 0u && R(0x03FCu + k) == i) { live = 1; break; }
        }
        if (live) { continue; }
        code = prg(s, 0x3Au, 0x3Bu, 0x82C9u + type) | ((unsigned)prg(s, 0x3Au, 0x3Bu, 0x83C9u + type) << 8);
        cb   = prg(s, 0x3Au, 0x3Bu, 0x84C9u + type);
        id   = prg(s, cb, cb + 1u, code - 6u);
        b6   = prg(s, 0x3Au, 0x3Bu, 0x85C9u + (type >> 4));
        anim = prg(s, b6, b6 + 1u, 0x8600u + id) | ((unsigned)prg(s, b6, b6 + 1u, 0x8700u + id) << 8);
        n += frame(s, b6, b6 + 1u, frame_ptr(s, b6, b6 + 1u, anim, 0u), wx - c,
                   (int)prg(s, 0x3Au, 0x3Bu, ny + i), mx > wx ? 0x40u : 0u, MM3_WIDE_GHOST_ALPHA,
                   out + n, max - n);
    }
    return n;
}

const LiftWide mm6_wide = { cam, ok, bg, sprites, ghosts };
