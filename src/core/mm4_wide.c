/* mm4_wide.c -- Mega Man 4's widescreen wings (lift_wide.h,
 * docs/WIDESCREEN_PLAN.md §3).  Pure reads of the ROM and of the RAM copy
 * the picture's pass left (LiftWideSrc); nothing of the game's is written.
 *
 * The map, as mm4_draw_column reads it (mm4_stage.c), all in the stage's
 * bank $20 | $22 (8 KB, at $A000): screen `scr`'s layout id at $B500+scr,
 * the layout (64 32-px block ids, 8 x 8, row-major) at $A900+id*64, a
 * block's four 16-px metatiles (TL TR BL BR) at $A500+b*4, a metatile's
 * four tiles at $A000/$A100/$A200/$A300 (TL TR BL BR) and its class and
 * palette at $A400.  Then tile_special (Drill's lights, Ring's blocks) and
 * tile_broken (the $F0 = 4 stage's broken blocks), from the RAM's bits.
 *
 * The objects as render_slot / draw_object / draw_sprites (mm4_objects.c)
 * draw them; the ghosts are the spawn list's entries (mm4_spawner,
 * mm4_enemies.c) the spawner has not reached, at their first frame.
 */
#include "core/lift_wide.h"

#define R(a) (s->ram[(a) & 0x7FFu])

#define O_TYPE  0x0300u
#define O_XLO   0x0330u
#define O_XHI   0x0348u
#define O_YLO   0x0378u
#define O_YHI   0x0390u
#define O_SPAWN 0x0438u
#define O_FLAGS 0x0528u
#define O_FRAME 0x0540u
#define O_ANIM  0x0558u
#define O_FLASH 0x05B8u

/* A CPU read with bank `b` at $A000 and b-1 at $8000 (as draw_object and
 * the stage's code map them), the fixed banks $3E/$3F above. */
static uint8_t rd(const Mm3Rom *rom, unsigned b, unsigned addr)
{
    addr &= 0xFFFFu;
    if (addr >= 0xE000u) { return lift_prg(rom, 0x3Fu, addr); }
    if (addr >= 0xC000u) { return lift_prg(rom, 0x3Eu, addr); }
    if (addr >= 0xA000u) { return lift_prg(rom, b, addr); }
    return lift_prg(rom, b - 1u, addr);
}

static long cam(const LiftWideSrc *s)
{
    return (long)R(0xF9u) * 256L + R(0xFCu);
}

/* Screen X x (from the camera) inside the current horizontal room. */
static int in_room(const LiftWideSrc *s, long x)
{
    long first = (long)(uint8_t)(R(0xF9u) - R(0x2Eu)) * 256L;
    x += cam(s);
    return x >= first && x < first + ((long)R(0x2Du) + 1L) * 256L;
}

static int ok(const LiftWideSrc *s)
{
    uint8_t st = R(0x30u);
    if (R(0x22u) >= 0x10u) { return 0; }              /* menu ($10), castle, after, ending */
    if (R(0x2Bu) & 0xC0u) { return 0; }               /* a vertical room */
    if (R(0xFAu) != 0u) { return 0; }                 /* sliding up or down */
    /* A one-screen shuttered room (the boss's, its corridor): nothing of it
     * reaches a wing, and its picture is the boss's -- shutters, machines,
     * arenas redrawn -- more than the map's. */
    if ((R(0x2Bu) & 0x10u) && R(0x2Du) == 0u) { return 0; }
    if (R(0xEAu) != 0u) { return 0; }                 /* rendering off */
    if (R(O_TYPE) != 1u) { return 0; }                /* no Mega Man: the stage's drawing, a scene */
    /* The frame loop leaves $27/$28 = Mega Man's X as it draws; the room
     * end's slide (and the vertical one) carry him without: a slide. */
    if (R(0x27u) != R(O_XLO) || R(0x28u) != R(O_XHI)) { return 0; }
    if (st >= 0x08u && st != 0x09u) { return 0; }     /* teleports out, READY, victory, the end */
    return 1;
}

static int bg(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal)
{
    const LiftWideSrc *s = (const LiftWideSrc *)user;
    const Mm3Rom *rom = s->rom;
    unsigned stage = R(0x22u), bank = 0x20u | stage, first, last, scr, id, col, blk, k, mt, cls;
    if (wx < 0L || row > 29u) { return 0; }
    if (R(0x2Bu) & 0xC0u) { return 0; }
    first = (uint8_t)(R(0xF9u) - R(0x2Eu));
    last  = first + R(0x2Du);
    scr   = (unsigned)(wx >> 8);
    if (scr < first || scr > last || scr > 0xFFu) { return 0; }
    id   = lift_prg(rom, bank, 0xB500u + scr);
    col  = (unsigned)(wx >> 3) & 31u;
    blk  = (row >> 2) * 8u + (col >> 2);                                  /* the block's place ($29) */
    {
        unsigned b = lift_prg(rom, bank, 0xA900u + id * 64u + blk);
        k   = ((row >> 1) & 1u) * 2u + ((col >> 1) & 1u);
        mt  = lift_prg(rom, bank, 0xA500u + b * 4u + k);
    }
    *tile = lift_prg(rom, bank, 0xA000u + ((row & 1u) * 2u + (col & 1u)) * 0x100u + mt);
    cls   = lift_prg(rom, bank, 0xA400u + mt);
    *pal  = (uint8_t)(cls & 3u);
    if (stage == 2u) {                                                    /* Drill's lights */
        if ((cls & 0xF0u) == 0x70u && (R(0x0670u + scr) & 0x0Fu) != 0u) { *pal = 1u; }
    } else if (stage == 4u && (mt == 0x09u || mt == 0x8Cu)) {             /* Ring's blocks */
        unsigned e6 = ((R(0x2Bu) & 0xC0u) == 0u) ? ((scr & 1u) << 5) : 0u;
        unsigned a  = blk >> 1;
        unsigned e7 = (a & 0xFCu) | ((a >> 1) & 1u) | (k & 2u) | e6;
        unsigned mk = rd(rom, bank, 0xFCBFu + ((((blk << 1) & 0xFFu) | (k & 1u)) & 7u));
        if (R(0x0680u + e7) & mk) { *tile = 0u; }
    }
    if (R(0xF0u) == 4u && scr >= 0x0Cu && scr < 0x11u) {                  /* broken blocks */
        unsigned x = rd(rom, bank, 0xE566u + scr), guard;
        for (guard = 0u; guard < 128u; ++guard) {
            uint8_t a = rd(rom, bank, 0xE577u + x);
            if (a & 0x80u) { break; }
            if (a == blk) {
                uint8_t v = (uint8_t)(rd(rom, bank, 0xE578u + x) | k);
                if (R(0x0680u + (v >> 3)) & rd(rom, bank, 0xFCBFu + (v & 7u))) { *tile = 0u; }
                break;
            }
            x = (uint8_t)(x + 2u);
        }
    }
    return 1;
}

/* draw_sprites' emit for frame `frame` (half: the anim's p[0] bit 7) at
 * screen (sx, y), read only. */
static unsigned emit(const LiftWideSrc *s, unsigned bank, uint8_t type, uint8_t flags, uint8_t clip0,
                     uint8_t frame, int half, long sx, uint8_t y, uint8_t alpha,
                     Mm3WideSprite *out, unsigned max)
{
    const Mm3Rom *rom = s->rom;
    unsigned p, off, n = 0u, k, cnt;
    uint8_t  h = (uint8_t)(flags & 0x40u), bgbit = (uint8_t)(flags & 0x20u), pos;
    if (half) {
        p = rd(rom, bank, 0xB900u + frame) | ((unsigned)rd(rom, bank, 0xBB00u + frame) << 8);
    } else {
        p = rd(rom, bank, 0xB800u + frame) | ((unsigned)rd(rom, bank, 0xBA00u + frame) << 8);
    }
    cnt = rd(rom, bank, p);
    pos = (uint8_t)(rd(rom, bank, p + 1u) + (h ? 1u : 0u));
    off = ((rd(rom, bank, 0xBC00u + pos) | ((unsigned)rd(rom, bank, 0xBD00u + pos) << 8)) - 2u) & 0xFFFFu;
    for (k = 0u; k <= cnt && n < max; ++k) {
        unsigned i = 2u + 2u * k;
        uint8_t  dy = rd(rom, bank, off + i), dx = rd(rom, bank, off + i + 1u), yy, at;
        unsigned ys = (unsigned)y + dy;
        int      hide;
        long     px;
        yy = (uint8_t)ys;
        if (clip0 != 0u) {
            hide = (ys > 0xFFu) ? (dy < 0xC0u) : (yy >= 0xF8u || yy >= clip0);
        } else {
            hide = (dy & 0x80u) ? (ys <= 0xFFu) : (ys > 0xFFu);
        }
        if (!hide && type == 0x88u && (uint8_t)(R(0x038Fu) + 3u) >= yy) { hide = 1; }
        if (hide) { continue; }
        if (R(0xEFu) != 0u && R(0xEFu) < yy) { bgbit = 0x20u; }        /* (kept for the rest, as $11) */
        at = (uint8_t)((rd(rom, bank, p + i + 1u) ^ h) | bgbit);
        px = sx + (long)(int8_t)dx;
        if (px < -8L - 72L || px >= 256L + 72L) { continue; }
        out[n].x     = (int16_t)px;
        out[n].y     = yy;
        out[n].tile  = rd(rom, bank, p + i);
        out[n].attr  = at;
        out[n].alpha = alpha;
        ++n;
    }
    return n;
}

static unsigned sprites(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    const Mm3Rom *rom = s->rom;
    long     c = cam(s);
    unsigned x, n = 0u;

    for (x = 0u; x < 24u && n < max; ++x) {
        uint8_t  type = R(O_TYPE + x), flags = R(O_FLAGS + x), anim = R(O_ANIM + x), fl, f;
        unsigned bank, p;
        long     sx;
        if (type == 0u || anim == 0u || !(flags & 0x10u) || (flags & 0x04u)) { continue; }
        if (R(O_YHI + x) != 0u) { continue; }
        sx = (long)R(O_XHI + x) * 256L + R(O_XLO + x) - c;
        if (!in_room(s, sx)) { continue; }                                /* past the room: black there */
        if (sx < -112L || sx >= 256L + 112L) { continue; }
        bank = rd(rom, 0x3Eu, 0xDFFAu + type);
        p    = rd(rom, bank, 0xBE00u + anim) | ((unsigned)rd(rom, bank, 0xBF00u + anim) << 8);
        f    = rd(rom, bank, p + (uint8_t)((R(O_FRAME + x) & 0x7Fu) + 2u));
        fl   = R(O_FLASH + x);
        if (x == R(0x0146u) && (R(0x0132u) & 0x80u)) {                    /* the boss */
            if (fl != 0u && !(fl & 0x80u) && ((fl >> 1) & 1u)) {
                uint8_t st = R(0x22u), w = rd(rom, bank, 0xDD5Eu + st);
                if (w != 0u && (st != 0x0Eu || R(0xF9u) != 0x0Bu)) { f = w; }
            }
        } else if (fl != 0u && !(fl & 0x80u) && type != 0x24u && type != 0x2Bu && type != 0x52u &&
                   ((fl >> 1) & 1u)) {
            continue;                                                     /* flashing: not drawn */
        }
        if (f == 0u) { continue; }
        {
            unsigned n0 = n;
            n += emit(s, bank, type, flags, type == 0x0Bu ? R(0x0468u + x) : 0u, f,
                      (rd(rom, bank, p) & 0x80u) != 0u, sx, R(O_YLO + x), 0u, out + n, max - n);
            lift_wide_tag(out, n0, n, x >= 8u ? x : 0xFFu);   /* enemies 8-23: can fade out */
        }
    }
    return n;
}

/* The spawn list's entries in the wings the spawner has not reached (the
 * right edge's cursor $9E on, the left's $9F back), not out, not taken
 * for good, objects (id < $C0): their first frame, faded. */
static unsigned ghost(const LiftWideSrc *s, unsigned en, long sx, Mm3WideSprite *out, unsigned max)
{
    const Mm3Rom *rom = s->rom;
    unsigned lb = 0x20u | R(0x22u), x, bank, p;
    uint8_t  id = lift_prg(rom, lb, 0xB280u + en), fl, type, anim, f;
    if (id >= 0xC0u) { return 0u; }                                      /* a palette change */
    for (x = 8u; x < 24u; ++x) {
        if (R(O_SPAWN + x) == en) { return 0u; }                         /* out already */
    }
    if (R(0x0100u + (en >> 3)) & rd(rom, 0x3Eu, 0xFCBFu + (en & 7u))) { return 0u; }   /* taken for good */
    fl   = lift_prg(rom, 0x38u, 0x817Fu + id);
    type = lift_prg(rom, 0x38u, 0x820Fu + id);
    anim = lift_prg(rom, 0x38u, 0x832Fu + id);
    if (type == 0u || anim == 0u || (fl & 0x04u)) { return 0u; }
    bank = rd(rom, 0x3Eu, 0xDFFAu + type);
    p    = rd(rom, bank, 0xBE00u + anim) | ((unsigned)rd(rom, bank, 0xBF00u + anim) << 8);
    f    = rd(rom, bank, p + 2u);
    if (f == 0u) { return 0u; }
    return emit(s, bank, type, fl, 0u, f, (rd(rom, bank, p) & 0x80u) != 0u, sx,
                lift_prg(rom, lb, 0xB200u + en), MM3_WIDE_GHOST_ALPHA, out, max);
}

static unsigned ghosts(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    const Mm3Rom *rom = s->rom;
    unsigned lb = 0x20u | R(0x22u), n = 0u, e;
    long     c = cam(s), sx;
    for (e = R(0x9Eu); e < 0x100u && n < max; ++e) {                    /* the right: $9E on */
        sx = (long)lift_prg(rom, lb, 0xB100u + e) * 256L + lift_prg(rom, lb, 0xB180u + e) - c;
        if (sx > 255L + 72L + 16L) { break; }
        if (sx > 255L && in_room(s, sx)) { n += ghost(s, e, sx, out + n, max - n); }
    }
    for (e = R(0x9Fu); e > 0u && n < max; --e) {                        /* the left: before $9F */
        sx = (long)lift_prg(rom, lb, 0xB100u + e - 1u) * 256L + lift_prg(rom, lb, 0xB180u + e - 1u) - c;
        if (sx < -72L - 16L) { break; }
        if (sx < 0L && in_room(s, sx)) { n += ghost(s, e - 1u, sx, out + n, max - n); }
    }
    return n;
}

const LiftWide mm4_wide = { cam, ok, bg, sprites, ghosts };
