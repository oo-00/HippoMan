/* mm3_wide.c -- Mega Man 3's widescreen wings (lift_wide.h,
 * docs/WIDESCREEN_PLAN.md §3).  Pure reads of the ROM and of the RAM copy
 * the picture's pass left (LiftWideSrc); nothing of the game's is written.
 *
 * The map, as mm3_draw_column reads it (mm3_stage.c): screen `scr`'s
 * layout id at $AA00+scr in the stage's bank ($22); the layout (64 block
 * ids, 8 x 8 32-px blocks, row-major) at $AF00+id*64, the 32-px block's
 * four 16-px metatiles (TL TR BL BR) at $B700+b*4, a metatile's four tiles
 * at $BB00/$BC00/$BD00/$BE00 (TL TR BL BR) and its class and palette at
 * $BF00 -- those in bank $C8B9[stage] (stages $0E and $10 borrow $0D's).
 */
#include "core/lift_wide.h"

#include "core/mm3_machine.h"

#define R(a) (s->ram[(a) & 0x7FFu])

static long cam(const LiftWideSrc *s)
{
    return (long)R(0xF9u) * 256L + R(0xFCu);
}

static int ok(const LiftWideSrc *s)
{
    const Mm3Machine *m = (const Mm3Machine *)s->m;
    uint8_t st = R(0x30u);
    if (!(R(0x2Au) & 0x20u)) { return 0; }            /* a vertical room (one screen) or none */
    if (m != NULL && m->vscroll) { return 0; }        /* sliding to the room above or below */
    if (R(0x50u) != 0u) { return 0; }                 /* the pause / weapon-get menu's split */
    if (R(0xF8u) == 0x07u || R(0xF8u) == 0x0Fu || R(0xF8u) == 0x10u) {
        return 0;                                     /* the menus' splits (game over, select), the ending's */
    }
    if (R(0x74u) != 0u) { return 0; }                 /* a scene pending */
    if (!(R(0x0300u) & 0x80u)) { return 0; }          /* Mega Man not out yet (READY) */
    if (!(R(0x0580u) & 0x10u)) { return 0; }          /* ... or not drawn: the Wily castle scene */
    if (R(0x2Cu) == 0u) { return 0; }                 /* a one-screen room: both wings past its ends */
    if (st == 0x10u || st == 0x11u || (st >= 0x13u && st <= 0x15u)) { return 0; }   /* teleports, Wily's ends */
    return 1;
}

static int bg(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal)
{
    const LiftWideSrc *s = (const LiftWideSrc *)user;
    unsigned stage = R(0x22u), bank_b, first, last, scr, id, col, blk, b, q, t, cls;
    if (wx < 0L || row > 29u) { return 0; }
    first = (uint8_t)(R(0xF9u) - R(0x2Du));
    last  = first + R(0x2Cu);
    scr   = (unsigned)(wx >> 8);
    if (!(R(0x2Au) & 0x20u)) { first = last = R(0xF9u); }
    if (scr < first || scr > last || scr > 0xFFu) { return 0; }
    bank_b = (R(0xF5u) == 0x13u) ? 0x13u : lift_prg(s->rom, 0x1Eu, 0xC8B9u + stage);
    id   = lift_prg(s->rom, stage, 0xAA00u + scr);
    col  = (unsigned)(wx >> 3) & 31u;
    blk  = (row >> 2) * 8u + (col >> 2);
    b    = lift_prg(s->rom, bank_b, 0xAF00u + id * 64u + blk);
    q    = ((row >> 1) & 1u) * 2u + ((col >> 1) & 1u);
    t    = lift_prg(s->rom, bank_b, 0xB700u + b * 4u + q);
    *tile = lift_prg(s->rom, bank_b, ((row & 1u) ? ((col & 1u) ? 0xBE00u : 0xBD00u)
                                                 : ((col & 1u) ? 0xBC00u : 0xBB00u)) + t);
    cls  = lift_prg(s->rom, bank_b, 0xBF00u + t);
    *pal = (uint8_t)(cls & 3u);
    if ((stage == 2u || stage == 9u) && (cls & 0xF0u) == 0x70u) {   /* Gemini's broken blocks (LE834) */
        unsigned r = (blk >> 1) | ((scr & 1u) << 5);
        if (R(0x0110u + r) & (0x80u >> (((blk & 1u) << 2) | q))) { *tile = 0u; }
    }
    return 1;
}

/* One frame's pieces, as draw_slot (mm3_objects.c) emits them, read only,
 * at the 16-bit screen X sx.  b6: the sprite bank; a: the frame id. */
static unsigned emit_frame(const LiftWideSrc *s, unsigned b6, uint8_t a, uint8_t sp, long sx, uint8_t y,
                           uint8_t z0, uint8_t alpha, Mm3WideSprite *out, unsigned n, unsigned max)
{
    const Mm3Rom *rom = s->rom;
    unsigned p2, p5, b7, idx;
    uint8_t  cnt, flip, k;
    if (a == 0u) { return n; }
    p2   = lift_prg(rom, b6, 0x8100u + a) | ((unsigned)lift_prg(rom, b6, 0x8200u + a) << 8);
    cnt  = lift_prg(rom, b6, p2);
    b7   = (cnt & 0x80u) ? 0x14u : 0x19u;
    cnt &= 0x7Fu;
    flip = (uint8_t)(sp & 0x40u);
    idx  = (uint8_t)(lift_prg(rom, b6, p2 + 1u) + (flip ? 1u : 0u));
    p5   = ((lift_prg(rom, b7, 0xBE00u + idx) | ((unsigned)lift_prg(rom, b7, 0xBF00u + idx) << 8)) - 2u) & 0xFFFFu;
    for (k = 0u; k <= cnt && n < max; ++k) {
        unsigned yo = 2u + 2u * k;
        uint8_t  dy = lift_prg(rom, b7, p5 + yo), dx = lift_prg(rom, b7, p5 + yo + 1u);
        unsigned ys = (unsigned)y + dy;
        int      hide = (dy & 0x80u) ? (ys <= 0xFFu) : (ys > 0xFFu);
        long     px = sx + (long)(int8_t)dx;
        if (hide || (uint8_t)ys >= z0) { continue; }
        if (px < -8L - 72L || px >= 256L + 72L) { continue; }
        out[n].x     = (int16_t)px;
        out[n].y     = (uint8_t)ys;
        out[n].tile  = lift_prg(rom, b6, p2 + yo);
        out[n].attr  = (uint8_t)((lift_prg(rom, b6, p2 + yo + 1u) ^ flip) | (sp & 0x20u));
        out[n].alpha = alpha;
        ++n;
    }
    return n;
}

/* The sprite bank and the first-frame table of animation anim for slot x. */
static unsigned anim_bank(const LiftWideSrc *s, unsigned x, uint8_t anim)
{
    return (x >= 0x10u && R(0x5Au) != 0u) ? 0x15u : ((anim & 0x80u) ? 0x1Bu : 0x1Au);
}

static uint8_t anim_frame(const LiftWideSrc *s, unsigned b6, uint8_t anim, uint8_t frame)
{
    unsigned p0 = lift_prg(s->rom, b6, 0x8000u + (anim & 0x7Fu)) |
                  ((unsigned)lift_prg(s->rom, b6, 0x8080u + (anim & 0x7Fu)) << 8);
    return lift_prg(s->rom, b6, p0 + 2u + (frame & 0x7Fu));
}

static uint8_t z0_of(const LiftWideSrc *s)
{
    return (R(0x22u) == 0x08u && (R(0xF9u) == 0x15u || R(0xF9u) == 0x1Au)) ? 0xB0u : 0xF0u;
}

/* draw_slot's (mm3_objects.c) emit, read only, at the 16-bit screen X. */
static unsigned sprites(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s);
    unsigned x, n = 0u;
    uint8_t  z0 = z0_of(s);

    for (x = 0u; x < 32u; ++x) {
        uint8_t  sp = R(0x0580u + x), anim = R(0x05C0u + x), a;
        unsigned b6, n0 = n;
        long     sx;
        if (!(R(0x0300u + x) & 0x80u) || !(sp & 0x10u) || (sp & 0x04u) || anim == 0u) { continue; }
        if (R(0x03E0u + x) != 0u) { continue; }
        sx = (long)R(0x0380u + x) * 256L + R(0x0360u + x) - c;
        if (sx < -160L || sx >= 256L + 160L) { continue; }
        if ((R(0x05E0u + x) & 0x80u) && (R(0x92u) & 0x04u)) { continue; }   /* blinking */
        b6 = anim_bank(s, x, anim);
        a  = anim_frame(s, b6, anim, R(0x05A0u + x));
        if (x >= 0x10u && (R(0x04E0u + x) & 0xE0u) != 0u) {                  /* hit flash */
            if (!(R(0x0300u + x) & 0x40u)) { continue; }
            if (R(0x04E0u + x) & 0x20u) { a = 0xAFu; }
        }
        n = emit_frame(s, b6, a, sp, sx, R(0x03C0u + x), z0, 0u, out, n, max);
        lift_wide_tag(out, n0, n, x >= 0x10u ? x : 0xFFu);     /* enemies 10-1F: can fade out */
    }
    return n;
}

/* Standard spawn: the stage list's entries (stage bank: $AB00 screen,
 * $AC00 x, $AD00 y, $AE00 type, from 1; mm3_spawn) in the wings that the
 * spawner has not reached -- from $9E rightward past the camera's right
 * edge, before $9F leftward of its left -- not out already (a slot 10-1F's
 * $04C0), not taken for good ($0150), in the room.  Each at its type's
 * first frame ($A000 sprite flags, $A300 animation, bank 0), facing Mega
 * Man (mm3_face: an AI turns its sprite so on its first pass). */
#define GHOST_REACH 88L
static int ghost_live(const LiftWideSrc *s, unsigned e)
{
    unsigned x;
    for (x = 0x10u; x < 0x20u; ++x) {
        if ((R(0x0300u + x) & 0x80u) && R(0x04C0u + x) == e) { return 1; }
    }
    return (R(0x0150u + (e >> 3)) & lift_prg(s->rom, 0x1Eu, 0xDEC2u + (e & 7u))) != 0u;
}

static unsigned ghost(const LiftWideSrc *s, unsigned e, long c, uint8_t z0, Mm3WideSprite *out, unsigned n,
                      unsigned max)
{
    unsigned st = R(0x22u), t, b6;
    long     wx = (long)lift_prg(s->rom, st, 0xAB00u + e) * 256L + lift_prg(s->rom, st, 0xAC00u + e);
    long     px = (long)R(0x0380u) * 256L + R(0x0360u);
    uint8_t  sp, anim;
    uint8_t  tile, pal;
    if (ghost_live(s, e) || !bg(s, wx, 0u, &tile, &pal)) { return n; }      /* (bg: in the room) */
    t    = lift_prg(s->rom, st, 0xAE00u + e);
    sp   = lift_prg(s->rom, 0u, 0xA000u + t);
    anim = lift_prg(s->rom, 0u, 0xA300u + t);
    if (!(sp & 0x10u) || (sp & 0x04u) || anim == 0u) { return n; }
    sp = (uint8_t)((sp & 0xBFu) | (wx > px ? 0x40u : 0u));
    b6 = anim_bank(s, 0x10u, anim);
    return emit_frame(s, b6, anim_frame(s, b6, anim, 0u), sp, wx - c, lift_prg(s->rom, st, 0xAD00u + e), z0,
                      MM3_WIDE_GHOST_ALPHA, out, n, max);
}

static unsigned ghosts(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s);
    unsigned e, st = R(0x22u), n = 0u;
    uint8_t  z0 = z0_of(s);
    if (s->m != NULL && ((const Mm3Machine *)s->m)->wide_spawn != 0u) { return 0u; }   /* (WIDE SPAWN: the wings' are out) */
    for (e = R(0x9Eu); e >= 1u && e <= 0xFFu; ++e) {
        long wx = (long)lift_prg(s->rom, st, 0xAB00u + e) * 256L + lift_prg(s->rom, st, 0xAC00u + e);
        if (lift_prg(s->rom, st, 0xAB00u + e) == 0xFFu || wx > c + 255L + GHOST_REACH) { break; }
        if (wx > c + 255L) { n = ghost(s, e, c, z0, out, n, max); }
    }
    for (e = R(0x9Fu); e-- > 1u; ) {
        long wx = (long)lift_prg(s->rom, st, 0xAB00u + e) * 256L + lift_prg(s->rom, st, 0xAC00u + e);
        if (wx < c - GHOST_REACH) { break; }
        if (wx < c) { n = ghost(s, e, c, z0, out, n, max); }
    }
    return n;
}

const LiftWide mm3_wide = { cam, ok, bg, sprites, ghosts };
