/* mm6_objects.c -- Mega Man 6's object slots and sprite renderer,
 * transcribed from the fixed bank ($E1DD-$E645, $EBD1) and bank $3A's
 * object table ($8032, $81F0).  See mm6_objects.h. */
#include "core/mm6_objects.h"

#include "core/mm6_castle.h"

#include "core/mm6_game.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* ---- the sprite renderer ----------------------------------------------------- */

/* ---- the "no flicker" spill (mm3_video.h) ------------------------------------
 * With mm3_video_nolimit on, what the ROM's draw drops at a full OAM ($8C
 * wrapped to 0: the rest of that frame, and every slot after it, which the
 * ROM's loop leaves) goes to m->spill instead: the same emit over locals
 * and a copy of the mapper (the slot's bank pair), so nothing in RAM, the
 * mapper or the frame's register log moves -- and the slots the ROM did not
 * reach are drawn as they stand, their animation timers not stepped (as
 * MM2's spill peeks its shapes). */

typedef struct {
    Mm6Machine   *m;
    Mm3Mmc3       mp;                                 /* the mapper as the emit reads through it */
} Mm6Peek;

static uint8_t peek(const Mm6Peek *k, unsigned addr)
{
    addr &= 0xFFFFu;
    if (addr < 0x2000u) { return k->m->ram[addr & 0x7FFu]; }
    if (addr >= 0x8000u) { return mm3_mmc3_read(&k->mp, &k->m->rom, (uint16_t)addr); }
    return 0u;
}

/* $E31C..'s loop from part y, c ($02) parts after it; x0/y0 as $00/$01
 * (already less 8 where the flip takes it), f8d as $8D. */
static void spill_frame(const Mm6Peek *k, uint16_t h, uint8_t x0, uint8_t y0, uint8_t f8d,
                        unsigned tl, unsigned of, uint8_t y, uint8_t c)
{
    for (;;) {
        int skip;
        unsigned s;
        uint8_t a, cc, d, tile, yy, xx = 0u;
        tile = peek(k, tl + y);
        d = peek(k, of + y);
        if (h == 0xE31Cu || h == 0xE353u) {
            s = (unsigned)d + y0;
            yy = (uint8_t)s;
            a = (uint8_t)((yy >> 1) | ((s >> 8) << 7));
            a ^= d;
            ++y;
            skip = (h == 0xE31Cu) ? (a & 0x80u) != 0u : (y & 0x80u) != 0u;
        } else {
            s = (unsigned)y0 - d;
            yy = (uint8_t)s;
            cc = s < 0x100u;
            a = (uint8_t)((yy >> 1) | (cc << 7));
            a ^= d;
            ++y;
            skip = !(a & 0x80u);
        }
        if (!skip) {
            d = peek(k, of + y);
            if (h == 0xE31Cu || h == 0xE391u) {
                s = (unsigned)d + x0;
                xx = (uint8_t)s;
                a = (uint8_t)((xx >> 1) | ((s >> 8) << 7));
                a ^= d;
                skip = (a & 0x80u) != 0u;
            } else {
                s = (unsigned)x0 - d;
                xx = (uint8_t)s;
                cc = s < 0x100u;
                a = (uint8_t)((xx >> 1) | (cc << 7));
                a ^= d;
                skip = !(a & 0x80u);
            }
        }
        if (!skip) {
            a = peek(k, tl + y);
            mm3_spill_add(&k->m->spill, &k->m->ram[0x200], yy, tile,
                          (h == 0xE31Cu) ? (uint8_t)(a | f8d) : (uint8_t)(a ^ f8d), xx);
        }
        ++y;
        if ((int8_t)--c < 0) { return; }
    }
}

/* $E2A9 for slot x (its X on screen a), through its bank pair. */
static void spill_slot(Mm6Machine *m, uint8_t x, uint8_t a)
{
    Mm6Peek k;
    unsigned p, tl, of;
    uint8_t y, c, f8d, x0, y0, n, pick;
    uint16_t h;
    k.m = m;
    k.mp = m->regs.mapper;
    k.mp.r[6] = R(0x0458u + x);                       /* $CB9F's pair */
    k.mp.r[7] = (uint8_t)(R(0x0458u + x) + 1u);
    x0 = a;
    y0 = (uint8_t)((R(0x03A0u + x) == 0x72u ? mm6_splash_y(m, x) : R(0x04CBu + x)) - R(0xF9));
    f8d = (uint8_t)((x == 6u ? mm6_flip_3bd(m) : R(0x03B7u + x)) & 0xE0u);
    y = (uint8_t)(f8d >> 6);
    h = (uint16_t)(peek(&k, 0xE29Eu + y) | (peek(&k, 0xE2A2u + y) << 8));
    p = (unsigned)R(0x053Eu + x) | ((unsigned)R(0x0527u + x) << 8);
    c = (uint8_t)(peek(&k, p) >> 7);
    pick = peek(&k, p + (uint8_t)(R(0x0510u + x) + 1u));
    if (c) { p = (unsigned)peek(&k, 0x8100u + pick) | ((unsigned)peek(&k, 0x8300u + pick) << 8); }
    else   { p = (unsigned)peek(&k, 0x8000u + pick) | ((unsigned)peek(&k, 0x8200u + pick) << 8); }
    n = peek(&k, p);
    y = peek(&k, p + 1u);
    of = (unsigned)peek(&k, 0x8400u + y) | ((unsigned)peek(&k, 0x8500u + y) << 8);
    tl = (p + 2u) & 0xFFFFu;
    if (h == 0xE353u || h == 0xE3D0u) {
        if (x0 < 8u) { return; }
        x0 = (uint8_t)(x0 - 8u);
    }
    if (h == 0xE391u || h == 0xE3D0u) {
        if (y0 < 8u) { return; }
        y0 = (uint8_t)(y0 - 8u);
    }
    spill_frame(&k, h, x0, y0, f8d, tl, of, 0u, n);
}

/* Wide spawn: slot x is in a wing (16-bit screen X from $57:$F7 in
 * [-160, 0) or [256, 416), as mm6_wide.c's sprites() draws it): the wings
 * draw it, not the centre at its 8-bit X.  0 with the mode off. */
static int wide_hidden(const Mm6Machine *m, uint8_t x)
{
    int sx;
    if (m->wide_spawn == 0u || x == 0u) { return 0; }
    sx = (int16_t)(uint16_t)((((unsigned)R(0x046Fu + x) << 8) | R(0x0486u + x)) -
                             (((unsigned)R(0x57) << 8) | R(0xF7)));
    return (sx >= -160 && sx < 0) || (sx >= 256 && sx < 256 + 160);
}

/* $E1DD's loop on from order index i (the slots the ROM's left undrawn). */
static void spill_slots(Mm6Machine *m, int i)
{
    if (!mm3_video_nolimit) { return; }
    for (; i >= 0; --i) {
        uint8_t x = R(0x07D9u + (unsigned)i), a;
        if (R(0x03A0u + x) == 0u || (R(0x03B7u + x) & 2u)) { continue; }
        if ((R(0x03B7u + x) & 1u) || R(0x04B4u + x) != 0u) { continue; }
        a = (uint8_t)(R(0x0486u + x) - R(0xF7));
        if (a >= 4u && !wide_hidden(m, x)) { spill_slot(m, x, a); }
    }
}

/* $E31C/$E353/$E391/$E3D0: the frame's sprites at $00 (X), $01 (Y), from
 * ($0C) tile/attribute pairs and ($0E) dy/dx pairs, $02 + 1 of them; by
 * the flip ($8D bits 7/6).  Returns Y. */
static uint8_t draw_frame(Mm6Machine *m, uint16_t h)
{
    uint8_t x = R(0x8C), y = 0u;
    unsigned tl = (unsigned)R(0x0C) | ((unsigned)R(0x0D) << 8);
    unsigned of = (unsigned)R(0x0E) | ((unsigned)R(0x0F) << 8);
    unsigned s;
    uint8_t a, c, d;
    if (h == 0xE353u || h == 0xE3D0u) {                /* SEC SBC #8: BCC out */
        c = R(0x00) >= 8u;
        R(0x00) = (uint8_t)(R(0x00) - 8u);
        if (!c) { return y; }
    }
    if (h == 0xE391u || h == 0xE3D0u) {
        c = R(0x01) >= 8u;
        R(0x01) = (uint8_t)(R(0x01) - 8u);
        if (!c) { return y; }
    }
    for (;;) {
        int skip = 0;
        R(0x0201u + x) = RD(tl + y);
        d = RD(of + y);
        if (h == 0xE31Cu || h == 0xE353u) {            /* Y = $01 + dy */
            s = (unsigned)d + R(0x01);
            a = (uint8_t)s;
            R(0x0200u + x) = a;
            a = (uint8_t)((a >> 1) | ((s >> 8) << 7));   /* ROR */
            a ^= d;
            ++y;
            if (h == 0xE31Cu) { skip = (a & 0x80u) != 0u; }
            else              { skip = (y & 0x80u) != 0u; }  /* (the INY's N: the test is lost) */
        } else {                                       /* Y = $01 - dy */
            s = (unsigned)R(0x01) - d;
            a = (uint8_t)s;
            R(0x0200u + x) = a;
            c = s < 0x100u;                            /* no borrow */
            a = (uint8_t)((a >> 1) | (c << 7));
            a ^= d;
            ++y;
            skip = !(a & 0x80u);                       /* ASL: BCC */
        }
        if (!skip) {
            d = RD(of + y);
            if (h == 0xE31Cu || h == 0xE391u) {        /* X = $00 + dx */
                s = (unsigned)d + R(0x00);
                a = (uint8_t)s;
                R(0x0203u + x) = a;
                a = (uint8_t)((a >> 1) | ((s >> 8) << 7));
                a ^= d;
                skip = (a & 0x80u) != 0u;              /* BMI */
            } else {                                   /* X = $00 - dx */
                s = (unsigned)R(0x00) - d;
                a = (uint8_t)s;
                R(0x0203u + x) = a;
                c = s < 0x100u;
                a = (uint8_t)((a >> 1) | (c << 7));
                a ^= d;
                skip = !(a & 0x80u);                   /* BPL */
            }
        }
        if (!skip) {
            a = RD(tl + y);
            R(0x0202u + x) = (h == 0xE31Cu) ? (uint8_t)(a | R(0x8D)) : (uint8_t)(a ^ R(0x8D));
            x = (uint8_t)(x + 4u);
            if (x == 0u) {
                R(0x8C) = x;
                m->spill.wrapped = 1u;
                if (mm3_video_nolimit && (int8_t)(R(0x02) - 1u) >= 0) {   /* (host-only: the frame's rest) */
                    Mm6Peek k;
                    k.m = m;
                    k.mp = m->regs.mapper;
                    spill_frame(&k, h, R(0x00), R(0x01), R(0x8D), tl, of, (uint8_t)(y + 1u), (uint8_t)(R(0x02) - 1u));
                }
                return y;
            }
        }
        ++y;
        if ((int8_t)--R(0x02) < 0) { break; }
    }
    R(0x8C) = x;
    return y;
}

/* $E2A9: slot X's frame at $00 (X on screen): $01 its Y, $8D its flips,
 * the frame's pointers ($0A animation, $0C sprites, $0E offsets). */
static uint8_t draw_slot(Mm6Machine *m, uint8_t x)
{
    unsigned p;
    uint8_t y, c;
    R(0x01) = (uint8_t)((R(0x03A0u + x) == 0x72u ? mm6_splash_y(m, x) : R(0x04CBu + x)) - R(0xF9));   /* (R5: a splash's as the ROM drew it) */
    R(0x8D) = (uint8_t)((x == 6u ? mm6_flip_3bd(m) : R(0x03B7u + x)) & 0xE0u);   /* (R8: slot 6's as the ROM drew it, a vNN place) */
    y = (uint8_t)(R(0x8D) >> 6);
    R(0x08) = RD(0xE29Eu + y);
    R(0x09) = RD(0xE2A2u + y);
    R(0x0A) = R(0x053Eu + x);
    R(0x0B) = R(0x0527u + x);
    p = (unsigned)R(0x0A) | ((unsigned)R(0x0B) << 8);
    c = (uint8_t)(RD(p) >> 7);                        /* ASL: the table */
    y = (uint8_t)(R(0x0510u + x) + 1u);
    y = RD(p + y);
    if (c) {
        R(0x0C) = RD(0x8100u + y);
        R(0x0D) = RD(0x8300u + y);
    } else {
        R(0x0C) = RD(0x8000u + y);
        R(0x0D) = RD(0x8200u + y);
    }
    p = (unsigned)R(0x0C) | ((unsigned)R(0x0D) << 8);
    R(0x02) = RD(p);
    y = RD(p + 1u);
    R(0x0E) = RD(0x8400u + y);
    R(0x0F) = RD(0x8500u + y);
    p += 2u;
    R(0x0C) = (uint8_t)p;
    R(0x0D) = (uint8_t)(p >> 8);
    return draw_frame(m, (uint16_t)(R(0x08) | (R(0x09) << 8)));
}

void mm6_draw_sprites(Mm6Machine *m, Mm6Regs *r)
{
    R(0x8C) = 0u;
    mm6_draw_sprites_from(m, r);
}

void mm6_draw_sprites_from(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x, y = r->y, keep[4];
    int k;
    m->sp = (uint8_t)(m->sp - 1u);                    /* TXA PHA */
    for (k = 0; k < 4; ++k) { keep[k] = R(0x04u + (unsigned)k); }
    R(0x15) = 0xE6u;                                  /* $CC20: $04-$07 kept on the stack, $15/$16 its return + 1 */
    R(0x16) = 0xE1u;
    m->sp = (uint8_t)(m->sp - 4u);
    if (R(0xF3) & 1u) {
        for (k = 0x16; k >= 0; --k) { R(0x07D9u + (unsigned)k) = (uint8_t)k; }
    } else {
        y = 0u;
        for (k = 0x16; k >= 0; --k) { R(0x07D9u + (unsigned)k) = y++; }
    }
    mm3_spill_reset(&m->spill);                       /* (host-only) */
    mm6_bank_push(m, 0x3Eu, 0xFFu);
    if (R(0x06) > 0x16u) { mm6_lag_at(m, 'd', R(0x06)); }   /* (R5: a lag before the loop, $06 still stale) */
    y = 0x16u;
    R(0x06) = y;
    for (;;) {
        y = R(0x06);
        mm6_lag_at(m, 'd', y);                        /* a lag with rendering on, placed by the ROM's */
        x = R(0x07D9u + y);
        if (R(0x03A0u + x) != 0u && !(R(0x03B7u + x) & 2u)) {
            uint8_t a;
            y = R(0x0458u + x);
            mm6_bank_pair(m, y);
            y = (uint8_t)(y + 1u);
            if (--R(0x0555u + x) == 0u) {
                unsigned p;
                R(0x0510u + x) = (uint8_t)(R(0x0510u + x) + 2u);
                if (R(0x0510u + x) >= R(0x04F9u + x)) { R(0x0510u + x) = 0u; }
                y = (uint8_t)(R(0x0510u + x) + 2u);
                R(0x08) = R(0x053Eu + x);
                R(0x09) = R(0x0527u + x);
                p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
                R(0x0555u + x) = RD(p + y);
            }
            if (!(R(0x03B7u + x) & 1u) && R(0x04B4u + x) == 0u) {
                a = (uint8_t)(R(0x0486u + x) - R(0xF7));
                if (a >= 4u && !wide_hidden(m, x)) {      /* (wide spawn: a wing's not at its 8-bit X) */
                    R(0x00) = a;
                    y = draw_slot(m, x);
                    if (R(0x8C) == 0u) {              /* $E283: OAM full */
                        if (m->spill.wrapped) { spill_slots(m, (int)R(0x06) - 1); }   /* (host-only; a full OAM, not an empty first slot) */
                        mm6_lag_at(m, 'd', 0xFFu);    /* (a lag in its way out: dFF) */
                        (void)mm6_bank_pop(m, 0u, 0u);
                        R(0x15) = 0x89u;              /* $CC3A: $04-$07 back */
                        R(0x16) = 0xE2u;
                        for (k = 0; k < 4; ++k) { R(0x04u + (unsigned)k) = keep[k]; }
                        m->sp = (uint8_t)(m->sp + 4u);
                        ++R(0x8C);
                        m->sp = (uint8_t)(m->sp + 1u);
                        r->a = r->x;
                        r->y = y;
                        return;
                    }
                }
            }
        }
        if ((int8_t)--R(0x06) < 0) { break; }
    }
    mm6_lag_at(m, 'd', 0xFFu);                        /* (the rest hidden) */
    x = R(0x8C);
    do {
        R(0x0200u + x) = 0xF0u;
        x = (uint8_t)(x + 4u);
    } while (x != 0u);
    (void)mm6_bank_pop(m, 0xF0u, 0u);
    R(0x15) = 0x80u;                                  /* $CC3A: $04-$07 back */
    R(0x16) = 0xE2u;
    for (k = 0; k < 4; ++k) { R(0x04u + (unsigned)k) = keep[k]; }
    m->sp = (uint8_t)(m->sp + 4u);
    m->sp = (uint8_t)(m->sp + 1u);
    r->a = r->x;
    r->y = y;
}

/* ---- slots ------------------------------------------------------------------- */

void mm6_anim_set(Mm6Machine *m, uint8_t x, uint8_t y)
{
    unsigned p;
    R(0x0510u + x) = 0xFEu;
    mm6_bank_push(m, R(0x0458u + x), x);
    mm6_bank_r7(m, (uint8_t)(R(0x0458u + x) + 1u));
    R(0x053Eu + x) = R(0x08) = RD(0x8600u + y);
    R(0x0527u + x) = R(0x09) = RD(0x8700u + y);
    p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    R(0x03B7u + x) &= 0xFEu;
    R(0x04F9u + x) = (uint8_t)(RD(p) & 0x7Fu);
    R(0x0555u + x) = 1u;
    (void)mm6_bank_pop(m, 1u, x);
}

/* $E55D: slot X's animation Y, its frame kept (the timer restarted when
 * the new one is no longer). */
void mm6_anim_change(Mm6Machine *m, uint8_t x, uint8_t y)
{
    unsigned p;
    uint8_t a, old;
    mm6_bank_push(m, R(0x0458u + x), x);
    mm6_bank_r7(m, (uint8_t)(R(0x0458u + x) + 1u));
    R(0x053Eu + x) = R(0x08) = RD(0x8600u + y);
    R(0x0527u + x) = R(0x09) = RD(0x8700u + y);
    p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
    a = (uint8_t)(RD(p) & 0x7Fu);
    old = R(0x04F9u + x);
    R(0x04F9u + x) = a;
    if (a < old) { R(0x0555u + x) = 1u; a = 1u; }
    (void)mm6_bank_pop(m, a, x);
}

/* $E927: entry A of the offsets ($E943: dx, dy) into $01/$02, $03/$04. */
static void offset(Mm6Machine *m, uint8_t a)
{
    uint8_t y = (uint8_t)(a << 1);
    R(0x02) = 0u;
    R(0x04) = 0u;
    R(0x01) = RD(0xE943u + y);
    if (R(0x01) & 0x80u) { --R(0x02); }
    ++y;
    R(0x03) = RD(0xE943u + y);
    if (R(0x03) & 0x80u) { --R(0x04); }
}

/* $E8CC (facing: slot Y's $03CE; 1 mirrors dx) / $E8FD: slot X placed at
 * slot Y + offset A. */
void mm6_place_rel(Mm6Machine *m, uint8_t x, uint8_t y, uint8_t a, int facing)
{
    unsigned s;
    R(0x00) = y;
    MM6_JSR(m, offset(m, a));
    y = R(0x00);
    s = (unsigned)R(0x03) + R(0x04CBu + y);
    R(0x04CBu + x) = (uint8_t)s;
    R(0x04B4u + x) = (uint8_t)(R(0x04) + R(0x04B4u + y) + (s >> 8));
    if (facing && R(0x03CEu + y) == 1u) {
        s = (unsigned)R(0x0486u + y) - R(0x01);
        R(0x0486u + x) = (uint8_t)s;
        R(0x046Fu + x) = (uint8_t)(R(0x046Fu + y) - R(0x02) - (s > 0xFFu));
    } else {
        s = (unsigned)R(0x0486u + y) + R(0x01);
        R(0x0486u + x) = (uint8_t)s;
        R(0x046Fu + x) = (uint8_t)(R(0x046Fu + y) + R(0x02) + (s >> 8));
    }
}

void mm6_wide_window(const Mm6Machine *m, int *lo, int *hi)
{
    int w = m->wide_spawn, rlo, rhi;
    rlo = (R(0x71) & 2u) ? -0x10000 : -(int)R(0x56);                     /* the room's ends from the camera */
    rhi = (R(0x71) & 1u) ? 0x10000 : (R(0x56) == 0u ? 256 : 512 - (int)R(0x56));
    *lo = rlo > -w ? rlo : -w;
    if (*lo >= 0) { *lo = 4; }                        /* (closed at the camera: $E485's) */
    *hi = rhi < 256 + w ? rhi : 256 + w;
}

int mm6_wide_off(const Mm6Machine *m, uint8_t x)
{
    int lo, hi, sx;
    if (m->wide_spawn == 0u || x == 0u || x > 0x15u) { return -1; }   /* (not Mega Man, not the screen object) */
    mm6_wide_window(m, &lo, &hi);
    sx = (int16_t)(uint16_t)((((unsigned)R(0x046Fu + x) << 8) | R(0x0486u + x)) -
                             (((unsigned)R(0x57) << 8) | R(0x56)));
    return sx < lo || sx >= hi;
}

int mm6_offscreen(Mm6Machine *m, uint8_t x, uint8_t *a)
{
    unsigned s;
    int w;
    *a = R(0x04CBu + x);
    if (*a >= 0xF8u) { return 1; }
    *a = R(0x04B4u + x);
    if (*a != 0u) { return 1; }
    s = (unsigned)R(0x0486u + x) - R(0x56);
    *a = (uint8_t)(R(0x046Fu + x) - R(0x57) - (s > 0xFFu));
    if ((w = mm6_wide_off(m, x)) >= 0) { return w; }  /* (wide spawn; A as the ROM's) */
    if (*a != 0u) { return 1; }
    return (uint8_t)s < 4u;
}

void mm6_place(Mm6Machine *m, uint8_t x, uint8_t y)
{
    R(0x04B4u + x) = 0u;
    R(0x0486u + x) = RD(0xE4B9u + y);
    R(0x04CBu + x) = RD(0xE4C2u + y);
}

void mm6_spawn(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y;
    R(0x03A0u + x) = y;
    R(0x042Au + x) = RD(0x82C9u + y);
    R(0x0413u + x) = RD(0x83C9u + y);
    R(0x0441u + x) = RD(0x84C9u + y);
    y = (uint8_t)(y >> 4);
    R(0x0458u + x) = RD(0x85C9u + y);
    R(0x03B7u + x) = 1u;
    R(0x05DFu + x) = 0u;
    R(0x05F6u + x) = 0u;
    R(0x060Du + x) = 0u;
    R(0x0624u + x) = 0u;
    R(0x0583u + x) = 0u;
    R(0x056Cu + x) = 0u;
    R(0x04B4u + x) = 0u;
    r->a = 0u;
    r->y = y;
}

static void ptr_add(Mm6Machine *m, uint8_t n)          /* $80A3 (1) / $80B1 ($00) */
{
    unsigned v = (unsigned)R(0x08) + n;
    R(0x08) = (uint8_t)v;
    R(0x09) = (uint8_t)(R(0x09) + (v >> 8));
}

void mm6_objects_reset(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = r->y;
    int x;
    R(0x00) = RD(0x80DFu + y);
    R(0x76) = R(0x08) = RD(0x80BFu + y);
    R(0x77) = R(0x09) = RD(0x80CFu + y);
    ptr_add(m, 1u);
    R(0x74) = R(0x08);
    R(0x75) = R(0x09);
    ptr_add(m, R(0x00));
    R(0x7A) = R(0x08);
    R(0x7B) = R(0x09);
    ptr_add(m, 1u);
    R(0x78) = R(0x08);
    R(0x79) = R(0x09);
    ptr_add(m, R(0x00));
    ptr_add(m, 1u);
    R(0x7C) = R(0x08);
    R(0x7D) = R(0x09);
    ptr_add(m, R(0x00));
    ptr_add(m, 1u);
    R(0x7E) = R(0x08);
    R(0x7F) = R(0x09);
    for (x = 0x16; x >= 0; --x) {
        R(0x03FCu + (unsigned)x) = 0xFFu;
        R(0x03A0u + (unsigned)x) = 0u;
        R(0x03B7u + (unsigned)x) = 0u;
        R(0x04B4u + (unsigned)x) = 0u;
        R(0x046Fu + (unsigned)x) = 0u;
    }
    R(0x0649) = 0u;
    R(0x064A) = 0u;
    m->wide_spawn = m->wide_spawn_req;                /* (wide spawn: latched, nothing live) */
    r->a = 0u;
    r->x = 0xFFu;
}

/* ---- the objects' code ------------------------------------------------------- */

/* $E4D3: slot X moved by $ED.$EB (X) and $EE.$EC (Y), signed. */
void mm6_move(Mm6Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(0xEB) + R(0x049Du + x);
    R(0x049Du + x) = (uint8_t)s;
    if (R(0xED) & 0x80u) { --R(0x046Fu + x); }
    s = (unsigned)R(0xED) + R(0x0486u + x) + (s >> 8);
    R(0x0486u + x) = (uint8_t)s;
    R(0x046Fu + x) = (uint8_t)(R(0x046Fu + x) + (s >> 8));
    s = (unsigned)R(0xEC) + R(0x04E2u + x);
    R(0x04E2u + x) = (uint8_t)s;
    if (R(0xEE) & 0x80u) { --R(0x04B4u + x); }
    s = (unsigned)R(0xEE) + R(0x04CBu + x) + (s >> 8);
    R(0x04CBu + x) = (uint8_t)s;
    R(0x04B4u + x) = (uint8_t)(R(0x04B4u + x) + (s >> 8));
}

/* $E61A: the speeds from table Y ($E646/$E655) at the slot's angle $03CE. */
void mm6_speeds(Mm6Machine *m, uint8_t x, uint8_t y)
{
    unsigned p;
    R(0x01) = RD(0xE646u + y);
    R(0x02) = RD(0xE655u + y);
    p = (unsigned)R(0x01) | ((unsigned)R(0x02) << 8);
    y = R(0x03CEu + x);
    R(0xEE) = RD(p + y);
    y = (uint8_t)(y + 4u);
    R(0xED) = RD(p + y);
    y = (uint8_t)(y + 0x10u);
    R(0xEC) = RD(p + y);
    y = (uint8_t)(y + 4u);
    R(0xEB) = RD(p + y);
}

/* $FEBD1: an object's start from the six bytes before its JSR at `site`
 * ($0A/$0B = the JSR's return, a page back): $0583, $03E5, $059A, a
 * palette (0: none), its animation. */
void mm6_obj_init(Mm6Machine *m, uint8_t x, uint16_t site)
{
    uint16_t ret = (uint16_t)(site + 2u);
    unsigned p;
    uint8_t a;
    R(0x0A) = (uint8_t)ret;
    R(0x0B) = (uint8_t)((ret >> 8) - 1u);
    p = (unsigned)R(0x0A) | ((unsigned)R(0x0B) << 8);
    R(0x056Cu + x) = 0u;
    R(0x0583u + x) = RD(p + 0xFDu);
    R(0x03E5u + x) = RD(p + 0xFCu);
    R(0x059Au + x) = RD(p + 0xFBu);
    a = RD(p + 0xF9u);
    if (a != 0u) { MM6_JSR(m, mm6_palette(m, a, x, 0xF9u)); }
    a = RD(p + 0xF8u);
    MM6_JSR(m, mm6_anim_set(m, x, a));
}

/* The objects' code, from where each resumes.  Returns A as it leaves
 * (for $E41C's last $CBE9). */
static uint8_t obj_run(Mm6Machine *m, uint8_t x, uint32_t pc)
{
    uint16_t next;
    switch (pc) {
    case 0x299EBDu:                                   /* $CD: the CAPCOM logo's flash */
        MM6_JSR(m, mm6_obj_init(m, x, 0x9EBDu));
        R(0x0486u + x) = 0x80u;
        R(0x04CBu + x) = 0x6Fu;
        R(0x05B1u + x) = 0x10u;
        next = 0x9ED2u;
        break;
    case 0x299ED2u:
        if (--R(0x05B1u + x) != 0u) { next = 0x9ED2u; break; }
        goto del;
    case 0x309C38u:                                   /* $4C: a boss show's streak */
        MM6_JSR(m, mm6_obj_init(m, x, 0x9C38u));
        next = 0x9C3Eu;
        break;
    case 0x309C3Eu:
        MM6_JSR(m, mm6_speeds(m, x, 8u));
        mm6_move(m, x);
        next = 0x9C3Eu;
        break;
    default: {
        uint8_t a = 0u;
        int k = mm6_object_code(m, x, pc, &next, &a);
        if (k == MM6_OBJ_YIELD) { break; }
        if (k == MM6_OBJ_DONE) { return a; }
        goto del;
    }
    }
    /* $E468: resumes at next */
    R(0x042Au + x) = (uint8_t)next;
    R(0x0413u + x) = (uint8_t)(next >> 8);
    return (uint8_t)(next >> 8);
del:                                                  /* $E456 */
    R(0x03A0u + x) = 0u;
    R(0x03FCu + x) = 0xFFu;
    R(0x03E5u + x) = 0xFFu;
    return 0xFFu;
}

void mm6_run_objects(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, a = 0u;
    int active = 0;
    R(0x99) = RD(0xE418u + (R(0x40) & 3u));
    R(0x9A) = (uint8_t)(R(0x42) & 0x80u);
    mm6_bank_push(m, 0x3Eu, x);
    R(0x90) = m->sp;
    R(0x8F) = 0x16u;
    do {
        x = R(0x8F);
        a = R(0x03A0u + x);
        active = a != 0u;
        if (active) {
            mm6_lag_at(m, 'o', x);                    /* a lag with rendering on, placed by the ROM's */
            if (m->ending && x == 0x16u && R(0x03B6) == 0x80u) {
                /* (R6: MM6_CASTLE=9, the knob at $E450: the screen object's
                 * JSR $E482 made the Capsule's last JSR $CA3D, $399187 --
                 * fceux reads the opcode before its hook) */
                uint8_t bank = R(0x0441u + x);
                m->ending = 0u;
                mm6_bank_pair(m, bank);
                R(0x08) = R(0x042Au + x);
                R(0x09) = R(0x0413u + x);
                m->sp = R(0x90);
                mm6_ending(m, r);
                return;
            }
            if (x == 0u && m->full_hp && R(0x03E5) < 0x80u &&   /* (the knob: at $E450; not past the win flow's hurt) */
                !(m->ga.on && m->ga.hurt != 0u && m->ga.state >= GA_FLOW_BEATEN)) { R(0x03E5) = 0x1Bu; }
            if (x == 0u && m->invuln && R(0xA2) < 2u) { R(0xA2) = 2u; }              /* (R6: MM6_INVULN, there too) */
            uint32_t pc;
            uint8_t bank = R(0x0441u + x);
            mm6_bank_pair(m, bank);
            R(0x08) = R(0x042Au + x);
            R(0x09) = R(0x0413u + x);
            pc = (uint32_t)(R(0x08) | (R(0x09) << 8));
            pc |= (uint32_t)(pc < 0xA000u ? bank : (uint8_t)(bank + 1u)) << 16;
            m->sp = (uint8_t)(R(0x90) - 2u);         /* JSR $E482, JMP ($0008): the object's code */
            a = obj_run(m, x, pc);
            m->sp = R(0x90);
            x = R(0x90);
            if (m->faults) { return; }                /* (where the lift stops) */
        }
    } while ((int8_t)--R(0x8F) >= 0);
    r->x = mm6_bank_pop(m, a, x);
    r->a = a;
}
