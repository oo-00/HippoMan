/* mm1l_wide.c -- Mega Man 1's (the mm1l lift's) widescreen wings
 * (core/lift_wide.h, docs/WIDESCREEN_PLAN.md §3).  Pure reads of the ROM
 * and of the RAM copy the picture's pass left (LiftWideSrc); nothing of the
 * game's is written, none of the engine's routines is called.
 */
#include "core/lift_wide.h"
#include "core/mm1l_machine.h"

#define R(a) (s->ram[(a) & 0x7FFu])

/* PRG of 16 KB bank b at CPU address a (bank 7 is the fixed one at $C000) */
static uint8_t P(const LiftWideSrc *s, unsigned b, unsigned a)
{
    return s->rom->prg[(size_t)(b & 7u) * 0x4000u + (a & 0x3FFFu)];
}

static unsigned stage_bank(const LiftWideSrc *s)
{
    unsigned st = R(0x31u);
    return st >= 6u ? st - 6u : st;
}

static long cam(const LiftWideSrc *s)
{
    return (long)R(0x1Bu) * 256L + R(0x1Au);
}

/* Bank 6's tables (the sprites', the spawn list): $8000-$BFFF bank 6,
 * $C000 up the fixed bank */
static uint8_t B6(const LiftWideSrc *s, unsigned a)
{
    a &= 0xFFFFu;
    if (a >= 0xC000u) { return P(s, 7u, a); }
    if (a >= 0x8000u) { return P(s, 6u, a); }
    return 0u;
}

static unsigned B6W(const LiftWideSrc *s, unsigned a)
{
    return B6(s, a) | ((unsigned)B6(s, a + 1u) << 8);
}

/* The weapon menu (6:B0CB), as the OAM it left.  While the panel goes up
 * or down: every sprite from OAM $20 on hidden (7:D478 _init_sprites; the
 * one before may be the chosen weapon's blinking letter) -- the stage
 * loop's _sprites always leaves the score and Mega Man's bar there, 14
 * sprites, unless the stage is won.  While a weapon is picked: the lives'
 * six sprites from 6:B52F at OAM $E4 ($02E8).  And its place ($57/$58:
 * the camera + $80, the 32-px column's 4) where the camera is -- READY's
 * OAM is as bare. */
static int menu(const LiftWideSrc *s)
{
    unsigned i, all = 1u;
    long     at = (cam(s) + 0x80L) & ~0x1FL;
    if ((long)R(0x58u) * 256L + R(0x57u) != (at | 4L)) { return 0; }
    for (i = 0x24u; i < 0x100u; i += 4u) {
        if (R(0x0200u + i) != 0xF8u) { all = 0u; break; }
    }
    if (all) { return 1; }
    for (i = 0u; i < 0x18u; ++i) {
        if ((i & 3u) == 3u || i == 0x11u || i == 0x15u) { continue; }   /* the X, the lives' digits */
        if (R(0x02E8u + i) != B6(s, 0xB52Fu + i)) { return 0; }
    }
    return 1;
}

/* In a stage's room of more than one screen, scrolling as a room does:
 * not the title ($31 $0A) or the ending, not the select (no room: $27 =
 * $28 = 0), not a one-screen room (vertical shafts, boss rooms: nothing
 * past its ends to draw), not a segment switch or a door ($26, the
 * vertical slide's $1E), not the weapon menu. */
static int ok(const LiftWideSrc *s)
{
    if (R(0x31u) >= 0x0Au) { return 0; }
    if (R(0x26u) != 0u || R(0x1Eu) != 0u) { return 0; }
    if (R(0x27u) >= R(0x28u)) { return 0; }
    if (cam(s) < (long)R(0x27u) * 256L || cam(s) > (long)R(0x28u) * 256L) { return 0; }
    if (menu(s)) { return 0; }
    return 1;
}

/* 7:CD8A _special_blockset_collision, read only, for the background ($2F 0) */
static uint8_t special(const LiftWideSrc *s, unsigned scr, unsigned x, unsigned y)
{
    uint8_t i = 0u;
    if (R(0x68u) != 0u) { return 0u; }
    do {
        uint8_t a;
        if (R(0x0721u + i) != 0u) {
            a = R(0x0722u + i);
            if (a > scr) { return 0u; }
            if (a == scr) {
                uint8_t x1 = R(0x0723u + i), y1 = R(0x0724u + i), x2 = R(0x0725u + i), y2 = R(0x0726u + i);
                if (x1 <= x && (x2 == 0u || x < x2) && y1 <= y && (y2 == 0u || y < y2)) {
                    return (uint8_t)(R(0x0721u + i) | 0x80u);
                }
            }
        }
        i = (uint8_t)(i + 6u);
    } while (i != 0u);
    return 0u;
}

/* 7:CDE8 _update_stage_screen's block, then its tiles and attribute */
static int bg(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal)
{
    const LiftWideSrc *s = (const LiftWideSrc *)user;
    unsigned b = stage_bank(s), st = R(0x31u), scr, c, r, blk = 0u, t16, sh;
    if (row > 29u || wx < (long)R(0x27u) * 256L || wx > (long)R(0x28u) * 256L + 255L) { return 0; }
    scr = (unsigned)(wx >> 8);
    c   = (unsigned)(wx >> 5) & 7u;
    r   = row >> 2;
    if (special(s, scr, c * 32u, r * 32u) == 0x84u) {
        if (scr == P(s, 7u, 0xCE49u + st) && P(s, 7u, 0xCE31u + st) != 0u) {
            blk = P(s, 7u, 0xCE31u + st);
        } else {
            blk = P(s, 7u, 0xCE3Du + st);
        }
    }
    if (blk == 0u) {
        unsigned o = (uint8_t)(P(s, b, 0x8C00u + scr) << 1);
        unsigned p = P(s, b, 0x8C30u + o) | ((unsigned)P(s, b, 0x8C31u + o) << 8);
        p = (p + c * 8u + r) & 0xFFFFu;
        if (p < 0x8000u || p >= 0xC000u) { return 0; }
        blk = P(s, b, p);
    }
    t16   = P(s, b, 0x8000u + blk * 4u + ((unsigned)(wx >> 4) & 1u) * 2u + ((row >> 1) & 1u));
    *tile = (uint8_t)((uint8_t)(t16 << 2) + ((unsigned)(wx >> 3) & 1u) * 2u + (row & 1u));
    sh    = ((row >> 1) & 1u) * 4u + ((unsigned)(wx >> 4) & 1u) * 2u;
    *pal  = (uint8_t)((P(s, b, 0x8300u + blk) >> sh) & 3u);
    return 1;
}

/* One frame's sprite (count, layout, tile/attr pairs: 7:D208
 * @oam_sprites_common) at screen (sx, y), read only. */
static unsigned emit(const LiftWideSrc *s, unsigned p, long sx, unsigned y, uint8_t flip, uint8_t prio,
                     uint8_t alpha, Mm3WideSprite *out, unsigned n, unsigned max)
{
    unsigned cnt = B6(s, p), c = B6W(s, 0x82AAu + (uint8_t)(B6(s, p + 1u) << 1)), k;
    for (k = 0u; k < cnt && n < max; ++k) {
        uint8_t  yy = B6(s, c + k), dy = B6(s, 0x833Au + yy);
        uint8_t  dx = flip ? B6(s, 0x853Au + yy) : B6(s, 0x843Au + yy);
        unsigned ys = y + dy;
        long     px = sx + (long)(int8_t)dx;
        if ((dy & 0x80u) ? ys <= 0xFFu : ys > 0xFFu) { continue; }   /* off the top or bottom */
        if (px < -8L - 72L || px >= 256L + 72L) { continue; }
        out[n].x     = (int16_t)px;
        out[n].y     = (uint8_t)ys;
        out[n].tile  = B6(s, p + 2u + 2u * k);
        out[n].attr  = (uint8_t)((B6(s, p + 3u + 2u * k) ^ flip) | prio);
        out[n].alpha = alpha;
        ++n;
    }
    return n;
}

/* The frame _draw_object drew: it steps the slot's frame counter ($0440,
 * 7:D2F8) after reading it, and the RAM here is after the step.  Undone:
 * a low nibble (the frames shown) above 0 was just counted up, same frame;
 * at 0 the frame was just advanced from the one before (from the last,
 * the set header's high nibble, at 0).  Frozen slots are not stepped. */
static uint8_t drawn_frame(const LiftWideSrc *s, unsigned x, unsigned set)
{
    uint8_t fs = R(0x0440u + x), h = (uint8_t)(fs >> 4);
    if (R(0x06A0u + x) != 0u || (fs & 0x0Fu) != 0u) { return h; }
    return h != 0u ? (uint8_t)(h - 1u) : (uint8_t)(B6(s, set) >> 4);
}

/* An enemy's frame k: its set by id ($8770), the frame ($8650 / $8750). */
static unsigned enemy_frame(const LiftWideSrc *s, uint8_t id, int x, uint8_t k)
{
    unsigned p = B6W(s, 0x8770u + (uint8_t)(id << 1));
    uint8_t  f;
    if (x >= 0) { k = drawn_frame(s, (unsigned)x, p); }
    f = B6(s, p + k + 1u);
    return B6W(s, ((f & 0x80u) ? 0x8750u : 0x8650u) + (uint8_t)(f << 1));
}

/* 7:D16E _draw_object (spill_object's peek, mm1l_sprites.c) for every
 * live slot, at its 16-bit screen X; the counters it steps ($0640's timer,
 * the frame, the boss's blink $56) taken back to what it read. */
static unsigned sprites(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s);
    unsigned x, n = 0u, slots = R(0x54u);
    if (slots > 0x20u) { slots = 0x20u; }
    for (x = 0u; x < slots; ++x) {
        uint8_t  oy = R(0x0600u + x), fl = R(0x0420u + x), scr = R(0x0460u + x), prio = 0u;
        unsigned p;
        long     sx;
        if (oy == 0xF8u) { continue; }
        sx = (long)scr * 256L + R(0x0480u + x) - c;
        if (sx < -72L - 64L || sx >= 256L + 72L + 64L) { continue; }
        if (x == 0u && (R(0x55u) & 2u)) { continue; }            /* Mega Man blinking */
        if (R(0x0400u + x) != 0xFFu) {
            uint8_t t = R(0x0640u + x), sum, id, b;
            if (R(0x06A0u + x) == 0u && t != 0u) { ++t; }          /* (0 after: taken as 0 before) */
            sum = (uint8_t)((t >> 4) + R(0x0400u + x));
            p  = B6W(s, 0x8186u + (unsigned)sum * 2u);
            id = B6(s, p + drawn_frame(s, x, p) + 1u);
            b  = R(0x56u);
            if (x == 1u && b != 0u && ((b + 1u) & 2u)) { id = R(0x31u) == 5u ? 0x75u : 0x1Au; }
            p  = B6W(s, 0x8000u + (unsigned)id * 2u);
        } else {
            /* Guts Man's and Wily 4's lift platforms (id $2C) are hidden
             * off the camera's [$10, $F8), never deleted: the wings show them */
            if ((fl & 0x20u) && R(0x06E0u + x) != 0x2Cu) { continue; }
            p = enemy_frame(s, R(0x06E0u + x), (int)x, 0u);
        }
        if (R(0x31u) == 3u) {                                   /* 7:D328 _oam_priority_set */
            if (scr >= 8u && scr < 0x0Au && oy < 0x69u && oy >= 0x4Cu) { prio = 0x20u; }
        } else if (R(0x31u) == 7u) {
            if ((scr == 0x1Bu || scr == 0x1Cu || scr == 0x1Fu || scr == 0x20u) && oy >= 0xB9u) { prio = 0x20u; }
        }
        {
            unsigned n0 = n;
            n = emit(s, p, sx, oy, (uint8_t)(fl & 0x40u), prio, 0u, out, n, max);
            lift_wide_tag(out, n0, n, (R(0x0400u + x) == 0xFFu && R(0x06E0u + x) != 0x2Cu) ? x : 0xFFu);
        }
    }
    return n;
}

/* Standard spawn: the stage's list (bank 6's $A452 by stage, 4 bytes a
 * record: screen, x, y, id; 7:D896 _find_enemies) in the wings, records
 * the spawner has not reached -- from $8C rightward past the camera's right
 * edge, from $8B leftward before its left -- and not live (their index in
 * no slot's thread, $7B-$8A).  Their first frame, facing as their default
 * flags ($A380) say (an AI that turns to Mega Man on its first pass is not
 * modelled).  Not: CHR sets (id $FF), wake-ups (y $FE), timed groups and
 * lift platforms (y $FF), hidden ones ($A380's $20). */
static unsigned ghost(const LiftWideSrc *s, unsigned i, long c, Mm3WideSprite *out, unsigned n, unsigned max)
{
    unsigned base = B6W(s, 0xA452u + (unsigned)R(0x31u) * 2u), r = (base + i * 4u) & 0xFFFFu, k;
    uint8_t  y = B6(s, r + 2u), id = B6(s, r + 3u), fl;
    long     wx = (long)B6(s, r) * 256L + B6(s, r + 1u);
    if (id == 0xFFu || y >= 0xFEu) { return n; }
    if (wx < (long)R(0x27u) * 256L || wx > (long)R(0x28u) * 256L + 255L) { return n; }
    for (k = 0u; k < 16u; ++k) { if (R(0x7Bu + k) == i) { return n; } }
    fl = B6(s, 0xA380u + id);
    if (fl & 0x20u) { return n; }
    return emit(s, enemy_frame(s, id, -1, 0u), wx - c, y, (uint8_t)(fl & 0x40u), 0u,
                (uint8_t)MM3_WIDE_GHOST_ALPHA, out, n, max);
}

static unsigned ghosts(const LiftWideSrc *s, Mm3WideSprite *out, unsigned max)
{
    long     c = cam(s);
    unsigned base, n = 0u, i;
    if (R(0x3Eu) != 0u) { return 0u; }                      /* a boss: no spawns */
    if (s->m != NULL && ((const Mm1lMachine *)s->m)->wide_spawn) { return 0u; }   /* wide spawn: the wings' are live */
    base = B6W(s, 0xA452u + (unsigned)R(0x31u) * 2u);
    for (i = R(0x8Cu); i < 0x100u; ++i) {                   /* right */
        unsigned r = (base + i * 4u) & 0xFFFFu;
        long     wx = (long)B6(s, r) * 256L + B6(s, r + 1u);
        if (wx <= c + 255L) { continue; }
        if (wx > c + 255L + 72L + 16L) { break; }
        n = ghost(s, i, c, out, n, max);
    }
    if (R(0x8Bu) != 0xFFu) {                                 /* left */
        for (i = R(0x8Bu) + 1u; i-- > 0u; ) {
            unsigned r = (base + i * 4u) & 0xFFFFu;
            long     wx = (long)B6(s, r) * 256L + B6(s, r + 1u);
            if (wx >= c) { continue; }
            if (wx < c - 72L - 16L) { break; }
            n = ghost(s, i, c, out, n, max);
        }
    }
    return n;
}

const LiftWide mm1l_wide = { cam, ok, bg, sprites, ghosts };
