/* mm6_stage.c -- Mega Man 6's level engine, transcribed from the fixed
 * bank ($D1FB-$DDF8).  See mm6_stage.h. */
#include "core/mm6_stage.h"

#include "core/mm6_game.h"
#include "core/mm6_objects.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* (zp),y */
static uint8_t ind(Mm6Machine *m, uint8_t zp, uint8_t y)
{
    uint16_t p = (uint16_t)(R(zp) | (R((uint8_t)(zp + 1u)) << 8));
    return RD((uint16_t)(p + y));
}

static void ind_wr(Mm6Machine *m, uint8_t zp, uint8_t y, uint8_t v)
{
    uint16_t p = (uint16_t)(R(zp) | (R((uint8_t)(zp + 1u)) << 8));
    WR((uint16_t)(p + y), v);
}

/* ---- addresses ------------------------------------------------------------------ */

void mm6_nt_addr(Mm6Machine *m)
{
    uint8_t a, c;
    R(0x5D) = 0x08u;
    a = (uint8_t)(R(0x4E) & 0xF8u);
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x5D) = (uint8_t)((R(0x5D) << 1) | c);
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x5D) = (uint8_t)((R(0x5D) << 1) | c);
    R(0x5C) = a;
    a = (uint8_t)(R(0x4D) >> 3);
    R(0x5A) = a;
    R(0x5C) = (uint8_t)(a | R(0x5C));
    R(0x6B) = (R(0x5C) & 0x40u) ? 1u : 0u;            /* AND #$40, ASL, ASL, ROL */
    R(0x6B) = (uint8_t)((R(0x5C) & 2u) | R(0x6B));
    R(0x00) = R(0x5D);
    a = R(0x5C);
    c = (uint8_t)(R(0x00) & 1u);
    R(0x00) = (uint8_t)(R(0x00) >> 1);
    a = (uint8_t)((a >> 1) | (c << 7));
    c = (uint8_t)(R(0x00) & 1u);
    R(0x00) = (uint8_t)(R(0x00) >> 1);
    a = (uint8_t)((a >> 1) | (c << 7));
    a = (uint8_t)(a >> 2);
    R(0x6C) = (uint8_t)(a >> 1);                      /* STA $6C, LSR $6C */
    R(0x5E) = (uint8_t)(a & 0xF8u);
    a = (uint8_t)(((R(0x5C) & 0x1Fu) >> 2) | R(0x5E));
    R(0x6A) = a;
    R(0x5E) = (uint8_t)(a | 0xC0u);
    R(0x5F) = 0x23u;
}

void mm6_map_ptr(Mm6Machine *m)
{
    uint8_t a, c, i;
    R(0x54) = R(0x4D);
    a = (uint8_t)(R(0x4F) + R(0x50));
    for (i = 0u; i < 3u; ++i) {                        /* ASL $54, ROL */
        c = (uint8_t)(R(0x54) >> 7);
        R(0x54) = (uint8_t)(R(0x54) << 1);
        a = (uint8_t)((a << 1) | c);
    }
    R(0x54) = (uint8_t)(a + R(0x52));
    R(0x55) = 0u;
    a = (uint8_t)(R(0x4E) >> 3);                       /* LSR $55 (0): ROR twice, LSR */
    R(0x5B) = a;
    R(0x55) = (uint8_t)((a >> 2) + R(0x53));
}

/* ---- the row and the column ------------------------------------------------------- */

/* $D29B/$D3A5's tile of the block: $02 = the tile, $65 its CHR page ($8D:
 * a broken block's, $0340), A its attribute byte. */
static uint8_t tile_of(Mm6Machine *m, uint8_t *x)
{
    uint8_t y, a;
    R(0x65) = R(0x63);
    y = ind(m, 0x68, 0u);
    R(0x02) = y;
    *x = (uint8_t)(y & 7u);
    R(0x00) = RD(0xDFB1u + *x);
    *x = (uint8_t)(y >> 3);
    if (R(0x0340u + *x) & R(0x00)) {
        R(0x65) = R(0x8D);
        a = RD(0x9F00u + y);
    } else {
        a = ind(m, 0x08, y);
    }
    R(0x06) = a;
    return a;
}

/* $D284/$D38E: the block of ($54) into ($68). */
static void block_ptr(Mm6Machine *m, uint8_t zp)
{
    uint8_t a, c;
    R(0x69) = 0u;
    a = ind(m, zp, 0u);
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x69) = (uint8_t)((R(0x69) << 1) | c);
    c = (uint8_t)(a >> 7);
    a = (uint8_t)(a << 1);
    R(0x69) = (uint8_t)((R(0x69) << 1) | c);
    {
        unsigned s = (unsigned)a + R(0x66);
        R(0x68) = (uint8_t)s;
        R(0x69) = (uint8_t)(R(0x67) + R(0x69) + (s >> 8));
    }
}

void mm6_row_build(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, x, y, keep63;
    R(0xFB) = 0u;
    R(0x60) = 0x68u;
    mm6_bank_push(m, R(0x6E), r->x);
    mm6_bank_r7(m, R(0x6F));
    R(0x01) = (uint8_t)((R(0x5A) & 3u) | 0x20u);
    R(0x66) = (uint8_t)((R(0x5B) & 2u) | R(0x66));
    keep63 = R(0x63);
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    R(0x09) = (uint8_t)(R(0x63) + 4u);
    a = (uint8_t)((R(0x5B) & 1u) << 1);
    R(0x63) = (uint8_t)(a + R(0x63));
    R(0x8D) = (uint8_t)(a + 0x9Bu);
    R(0x64) = R(0x62);
    R(0x08) = R(0x62);
    R(0x5A) = (uint8_t)(R(0x5A) & 0x1Cu);
    R(0x61) = R(0x5A);
    R(0x6B) = (uint8_t)(R(0x6B) & 1u);
    R(0x00) = RD(0xDF1Du + R(0x6B));
    y = (uint8_t)(R(0x6A) & 0xF8u);
    R(0x0A) = y;
    R(0x04) = (uint8_t)(y | 0x40u);
    for (x = 8u; x != 0u; --x) {
        R(0x0300u + y) &= R(0x00);
        ++y;
    }
    R(0x03) = (uint8_t)(R(0x6A) & 7u);
    R(0x0B) = 3u;
    R(0x05) = 3u;
    R(0x0C) = (uint8_t)((R(0x6B) << 3) | 0x60u);
    R(0x0D) = 0xFFu;
    for (;;) {
        /* $D284 */
        block_ptr(m, 0x54);
        for (;;) {
            /* $D29B */
            a = tile_of(m, &x);
            y = (uint8_t)(a & 3u);
            if (R(0x01) < 0x21u) {
                uint8_t v = ind(m, 0x0C, y);
                y = R(0x03);
                ind_wr(m, 0x0A, y, (uint8_t)(v | ind(m, 0x0A, y)));
            }
            R(0x0C) ^= 4u;
            for (;;) {
                /* $D2DF */
                y = R(0x02);
                a = ind(m, 0x64, y);
                y = R(0x61);
                R(0x07B0u + y) = a;
                ++y;
                R(0x61) = (uint8_t)(y & 0x1Fu);
                if (--R(0x01) == 0u) { goto done; }
                if ((y & 3u) == 0u) {
                    R(0x03) = (uint8_t)((R(0x03) + 1u) & 7u);
                    ++R(0x54);
                    goto next_block;
                }
                if ((y & 1u) == 0u) {
                    ++R(0x68);
                    break;                            /* $D29B */
                }
                ++R(0x65);
            }
        }
next_block:;
    }
done:
    R(0x63) = keep63;                                 /* PLA */
    m->sp = (uint8_t)(m->sp + 1u);
    a = (uint8_t)(R(0x66) & 0xFCu);
    R(0x66) = a;
    r->x = mm6_bank_pop(m, a, x);
    r->a = a;
    r->y = y;
}

void mm6_column_build(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, x, y, keep63;
    R(0xFB) = 1u;
    mm6_bank_push(m, R(0x6E), r->x);
    mm6_bank_r7(m, R(0x6F));
    R(0x01) = (uint8_t)((R(0x5B) & 3u) + 0x20u);
    R(0x66) = (uint8_t)(((R(0x5A) & 2u) >> 1) | R(0x66));
    keep63 = R(0x63);
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    R(0x09) = (uint8_t)(R(0x63) + 4u);
    a = (uint8_t)(R(0x5A) & 1u);
    R(0x63) = (uint8_t)(a + R(0x63));
    R(0x8D) = (uint8_t)(a + 0x9Bu);
    R(0x64) = R(0x62);
    R(0x08) = R(0x62);
    R(0x61) = 0u;
    R(0x0C) = (uint8_t)(((R(0x6B) & 2u) << 1) | 0x60u);
    R(0x0D) = 0xFFu;
    R(0x6B) = (uint8_t)(R(0x6B) >> 1);
    R(0x00) = RD(0xDF1Fu + R(0x6B));
    y = R(0x6A);
    R(0x03) = y;
    for (x = 9u; x != 0u; --x) {
        R(0x0300u + y) &= R(0x00);
        y = (uint8_t)((y + 8u) & 0x3Fu);
    }
    x = 0u;
    for (;;) {
        /* $D38E */
        block_ptr(m, 0x54);
        for (;;) {
            /* $D3A5 */
            a = tile_of(m, &x);
            y = (uint8_t)(a & 3u);
            a = ind(m, 0x0C, y);
            x = R(0x03);
            R(0x0300u + x) = (uint8_t)(a | R(0x0300u + x));
            R(0x0C) ^= 8u;
            for (;;) {
                /* $D3E5 */
                y = R(0x02);
                a = ind(m, 0x64, y);
                y = R(0x61);
                R(0x07B0u + y) = a;
                ++y;
                R(0x61) = y;
                if (--R(0x01) == 0u) { goto done; }
                if ((y & 3u) == 0u) {
                    R(0x03) = (uint8_t)((R(0x03) + 8u) & 0x7Fu);
                    ++R(0x55);
                    goto next_block;
                }
                if ((y & 1u) == 0u) {
                    R(0x68) = (uint8_t)(R(0x68) + 2u);
                    break;                            /* $D3A5 */
                }
                R(0x65) = (uint8_t)(R(0x65) + 2u);
            }
        }
next_block:;
    }
done:
    R(0x60) = 0x76u;
    R(0x63) = keep63;
    m->sp = (uint8_t)(m->sp + 1u);
    a = (uint8_t)(R(0x66) & 0xFCu);
    R(0x66) = a;
    r->x = mm6_bank_pop(m, a, x);
    r->a = a;
    r->y = y;
}

/* ---- the probe ------------------------------------------------------------------ */

void mm6_probe(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, a, y, hi, c;
    unsigned s;
    int i;
    R(0x4F) = R(0x046Fu + x);
    if (R(0x00) & 0x80u) { --R(0x4F); }
    s = (unsigned)R(0x00) + R(0x0486u + x);
    R(0x4D) = (uint8_t)s;
    R(0x4F) = (uint8_t)(R(0x4F) + (s >> 8));
    R(0x50) = R(0x04B4u + x);
    if (R(0x01) & 0x80u) { --R(0x50); }
    s = (unsigned)R(0x01) + R(0x04CBu + x);
    R(0x4E) = (uint8_t)s;
    hi = (uint8_t)(R(0x50) + (s >> 8));
    if (hi == 0u) {
        if (R(0x4E) >= 0xF0u) { R(0x4E) = 0xE8u; }
    } else if (!(hi & 0x80u)) {
        R(0x4E) = 0xE8u;
    } else {
        R(0x4E) = 0u;
    }
    if (R(0xF4) != 0u) {
        uint8_t st = R(0x51);
        if (st == 0u) {                                /* $DA1C (R5): Blizzard's rising floor, $067B below the split at $40 */
            R(0x02) = (uint8_t)(0x40u + R(0x067B));
            a = R(0x4E);
            if (a >= 0x38u && a < 0xC0u) {
                if (a < R(0x02)) { r->a = a; return; }  /* (RTS: above it, nothing) */
                R(0x4E) = (uint8_t)(a - R(0x067B));
            }
            st = 0xFFu;
        } else {                                       /* $DA3C (R5): the splits of $51 = 6/7 at $0672, $069C below */
            a = st;
            if (st == 6u) {
                a = R(0x4E);
                if (a < 0xBFu) {
                    mm6_water_probe(m);               /* ($DA46: an xNN place) */
                    if (a >= R(0x0672)) { r->a = a; return; }
                    a = (uint8_t)(a + R(0x069C));
                    R(0x4E) = a;
                }
            }
            if (a == 7u) {                             /* (A as $DA52 finds it: $51, or $6's $4E) */
                a = R(0x4E);
                if (a < 0x7Fu) {
                    mm6_water_probe(m);               /* ($DA5C: an xNN place) */
                    if (a >= R(0x0672)) { r->a = a; return; }
                    R(0x4E) = (uint8_t)(a + R(0x069C));
                }
            }
        }
    }
    /* $DA68 */
    mm6_bank_push(m, R(0x6E), x);
    mm6_bank_r7(m, R(0x6F));
    R(0x03) = 0u;
    R(0x64) = 0u;
    a = R(0x4D);
    c = 0u;
    for (i = 0; i < 5; ++i) {                          /* LSR $4F, ROR */
        uint8_t c2 = (uint8_t)(R(0x4F) & 1u);
        R(0x4F) = (uint8_t)(R(0x4F) >> 1);
        c = (uint8_t)(a & 1u);
        a = (uint8_t)((a >> 1) | (c2 << 7));
    }
    if (c) { ++R(0x03); }
    y = a;
    a = R(0x4E);
    c = (uint8_t)((a >> 4) & 1u);
    a = (uint8_t)(a >> 5);
    if (c) { R(0x03) = (uint8_t)(R(0x03) + 2u); }
    R(0x55) = (uint8_t)(a + R(0x53));
    R(0x54) = R(0x52);
    R(0x68) = ind(m, 0x54, y);
    a = 0u;
    c = (uint8_t)(R(0x68) >> 7);
    R(0x68) = (uint8_t)(R(0x68) << 1);
    a = (uint8_t)((a << 1) | c);
    c = (uint8_t)(R(0x68) >> 7);
    R(0x68) = (uint8_t)(R(0x68) << 1);
    a = (uint8_t)((a << 1) | c);
    R(0x69) = (uint8_t)(a + R(0x67));
    a = ind(m, 0x68, R(0x03));
    R(0x65) = (uint8_t)(R(0x63) + 4u);
    R(0x02) = RD(0xDFB1u + (a & 7u));
    if (R(0x0340u + (a >> 3)) & R(0x02)) { R(0x65) = 0x9Fu; }
    y = a;
    a = (uint8_t)(ind(m, 0x64, y) >> 4);
    if (a >= R(0x11)) {
        R(0x13) = y;
        R(0x11) = a;
        y = (uint8_t)((RD(0xDAFFu + R(0x51)) << 4) | R(0x11));
        a = RD(0xDB0Fu + y);
        R(0x11) = a;
    }
    r->x = mm6_bank_pop(m, a, x);
    r->a = a;
    r->y = y;
}

void mm6_snap_left(Mm6Machine *m)
{
    R(0xEE) = 0u;
    R(0xED) = RD(0xDB7Cu + (R(0x4D) & 0x0Fu));
}

void mm6_snap_right(Mm6Machine *m)
{
    R(0xEE) = 0u;
    R(0xED) = RD(0xDB84u + (R(0x4D) & 0x0Fu));
}

void mm6_snap_up(Mm6Machine *m)
{
    R(0xED) = 0u;
    R(0xEE) = RD(0xDB7Cu + (R(0x4E) & 0x0Fu));
}

/* ---- the camera ------------------------------------------------------------------- */

/* $DD2A: the column at $4D/$4F drawn ($59/$58 its rows). */
static void column_at(Mm6Machine *m, Mm6Regs *r)
{
    R(0x50) = R(0x59);
    R(0x4E) = R(0x58);
    mm6_nt_addr(m);
    mm6_map_ptr(m);
    mm6_column_build(m, r);
}

/* $DDB3: the row at $58, the camera's columns. */
static void row_at(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s = (unsigned)R(0x56) + 7u;
    R(0x4D) = (uint8_t)(s & 0xF8u);
    R(0x4F) = (uint8_t)(R(0x57) + (s >> 8));
    mm6_nt_addr(m);
    mm6_map_ptr(m);
    mm6_row_build(m, r);
}

void mm6_camera_move(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    uint8_t x = r->x;
    unsigned s;
    r->a = a;
    if (a == 0u) { return; }
    R(0x08) = RD(0xDBCFu + 2u * (a - 1u));
    R(0x09) = RD(0xDBD0u + 2u * (a - 1u));
    R(0xEB) = R(0x6D);
    R(0xED) = R(0x6D);
    R(0xEC) = 0u;
    R(0xEE) = 0u;
    r->y = (uint8_t)(2u * a - 2u);
    m->sp = (uint8_t)(m->sp - 1u);                    /* TXA PHA */
    switch (a) {
    case 1:                                           /* $DCDE: right */
        R(0x00) = (uint8_t)((R(0x56) + 4u) & 8u);
        s = (unsigned)R(0x56) + R(0xEB);
        R(0x56) = (uint8_t)s;
        R(0x4D) = (uint8_t)s;
        R(0x57) = (uint8_t)(R(0x57) + R(0xEC) + (s >> 8));
        if (!(R(0x71) & 1u) && R(0x56) < 0x10u) {
            R(0x56) = 0u;
            R(0xF7) = 0u;
        } else {
            R(0x70) = 1u;
        }
        R(0xF7) = R(0x56);
        if (((R(0x56) + 4u) & 8u) != R(0x00)) {
            s = (unsigned)R(0x56) + 0xFCu;
            R(0x4D) = (uint8_t)s;
            R(0x4F) = (uint8_t)(R(0x57) + (s >> 8));
            column_at(m, r);
        }
        break;
    case 2:                                           /* $DD3E: left */
        R(0x00) = (uint8_t)((R(0x56) + 4u) & 8u);
        s = (unsigned)R(0x56) - R(0xEB);
        R(0x56) = (uint8_t)s;
        R(0x57) = (uint8_t)(R(0x57) - R(0xEC) - (s > 0xFFu));
        if (!(R(0x71) & 2u) && R(0x56) >= 0xF0u) {
            ++R(0x57);
            R(0x56) = 0u;
            R(0xF7) = 0u;
            break;
        }
        R(0x70) = 2u;
        R(0xF7) = R(0x56);
        if (((R(0x56) + 4u) & 8u) != R(0x00)) {
            s = (unsigned)R(0x56) + 0x0Cu;
            R(0x4D) = (uint8_t)s;
            R(0x4F) = (uint8_t)(R(0x57) + (s >> 8));
            column_at(m, r);
        }
        break;
    case 3:                                           /* $DD8E: down */
    case 4: {                                         /* $DDCE: up */
        uint8_t v;
        R(0x00) = (uint8_t)(R(0x58) & 8u);
        v = (uint8_t)(R(0x58) + R(0xED));
        if (v >= 0xF0u) {
            v = (a == 3u) ? (uint8_t)(v - 0xF0u) : (uint8_t)((v & 0x0Fu) | 0xE0u);
        }
        R(0x58) = v;
        R(0xF9) = v;
        R(0x4E) = v;
        if ((R(0x58) & 8u) != R(0x00)) {
            R(0x50) = R(0x59);
            row_at(m, r);
        }
        break;
    }
    default:
        mm6_fault(m, 0x3EDBADu);
        break;
    }
    m->sp = (uint8_t)(m->sp + 1u);
    r->x = x;                                         /* PLA TAX */
    r->a = x;
}

/* ---- screens ---------------------------------------------------------------------- */

void mm6_free_slots(Mm6Machine *m)
{
    uint8_t x;
    for (x = 0x15u; x != 0u; --x) {
        R(0x03A0u + x) = 0u;
        R(0x03FCu + x) = 0xFFu;
    }
}

/* $D704: the sprites, the HUD, a frame.  X kept. */
static void frame_show(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(0x8C) = 0u;                                     /* $E1DD */
    J(mm6_draw_sprites_from(m, r));
    m->sp = (uint8_t)(m->sp - 1u);                    /* TXA PHA */
    J(mm6_hud(m, r));
    m->sp = (uint8_t)(m->sp + 1u);
    r->x = x;
    r->a = x;
    J(mm6_wait1(m));
}

/* $D701: the camera moved A, then $D704. */
static void camera_frame(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    J(mm6_camera_move(m, a, r));
    frame_show(m, r);
}

/* $D712: the next screen's CHR ($0680 = $FF; far $46 from screen Y). */
static void screen_chr(Mm6Machine *m, uint8_t y, Mm6Regs *r)
{
    R(0x0680) = 0xFFu;
    r->a = 0xFFu;
    r->y = y;
    mm6_far(m, 0xD717u, r);
}

/* $E4D3 for slot 0 by ($ED.$EB, $EE.$EC). */
static void move0(Mm6Machine *m)
{
    unsigned s = (unsigned)R(0xEB) + R(0x049D);
    R(0x049D) = (uint8_t)s;
    if (R(0xED) & 0x80u) { --R(0x046F); }
    s = (unsigned)R(0xED) + R(0x0486) + (s >> 8);
    R(0x0486) = (uint8_t)s;
    R(0x046F) = (uint8_t)(R(0x046F) + (s >> 8));
    s = (unsigned)R(0xEC) + R(0x04E2);
    R(0x04E2) = (uint8_t)s;
    if (R(0xEE) & 0x80u) { --R(0x04B4); }
    s = (unsigned)R(0xEE) + R(0x04CB) + (s >> 8);
    R(0x04CB) = (uint8_t)s;
    R(0x04B4) = (uint8_t)(R(0x04B4) + (s >> 8));
}

/* $D71C: a screen to the right, 128 frames of 2 (Mega Man carried). */
static void scroll_right(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t keep70 = R(0x70);
    m->sp = (uint8_t)(m->sp - 1u);
    R(0x71) = 1u;
    J(mm6_free_slots(m));
    r->x = 0u;
    r->a = 0xFFu;
    R(0x8C) = 0u;
    J(mm6_draw_sprites_from(m, r));
    J(mm6_hud(m, r));
    J(mm6_wait1(m));
    R(0x6D) = 2u;
    J(screen_chr(m, (uint8_t)(R(0x57) + 1u), r));
    R(0x07) = 0x80u;
    r->y = 0x80u;
    do {
        J(camera_frame(m, 1u, r));
        R(0xEB) = 0x42u;
        R(0xED) = 0u;
        R(0xEE) = 0u;
        R(0xEC) = 0u;
        r->x = 0u;
        J(move0(m));
        r->a = R(0x04B4);
    } while (--R(0x07) != 0u);
    R(0x70) = keep70;
    r->a = keep70;
    m->sp = (uint8_t)(m->sp + 1u);
}

void mm6_scroll_right(Mm6Machine *m, Mm6Regs *r)
{
    scroll_right(m, r);
}

/* $D75B: a screen to the left. */
static void scroll_left(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t keep70 = R(0x70);
    m->sp = (uint8_t)(m->sp - 1u);
    R(0x71) = 2u;
    J(mm6_free_slots(m));
    r->x = 0u;
    R(0x6D) = 2u;
    --R(0x57);
    J(screen_chr(m, R(0x57), r));
    R(0x56) = 0xFEu;
    R(0xFB) = 1u;
    R(0x07) = 0x7Fu;
    r->y = 0x7Fu;
    do {
        if (R(0x56) >= 0xF5u) {
            R(0x56) = (uint8_t)(R(0x56) - 2u);
            R(0xF7) = (uint8_t)(R(0xF7) - 2u);
            J(frame_show(m, r));
        } else {
            J(camera_frame(m, 2u, r));
        }
        R(0xEB) = 0xB0u;
        R(0xED) = 0xFFu;
        R(0xEE) = 0xFFu;
        R(0xEC) = 0xFFu;
        r->x = 0u;
        J(move0(m));
        r->a = R(0x04B4);
    } while (--R(0x07) != 0u);
    R(0x70) = keep70;
    r->a = keep70;
    m->sp = (uint8_t)(m->sp + 1u);
}

/* $D7AF (the next screen, $57 + 1) / $D7EC ($57 - 1): 120 frames down, 2
 * lines each, Mega Man a line every 4; then $58 = $F9 = 0. */
static void scroll_down(Mm6Machine *m, int next, Mm6Regs *r)
{
    uint8_t x;
    J(mm6_free_slots(m));
    if (next) {
        ++R(0x57);
        ++R(0x046F);
        R(0x70) = 1u;
    } else {
        --R(0x57);
        --R(0x046F);
        R(0x70) = 2u;
    }
    J(screen_chr(m, R(0x57), r));
    R(0x58) = 0xEFu;
    x = 0x78u;
    R(0x6D) = 2u;
    do {
        r->x = x;
        J(camera_frame(m, 3u, r));
        if ((x & 3u) == 0u) { ++R(0x04CB); }
    } while (--x != 0u);
    R(0x04CB) = (uint8_t)(R(0x04CB) + 0x10u);
    R(0x58) = 0u;
    R(0xF9) = 0u;
    R(0xFB) = 1u;
    r->x = 0u;
    r->a = 1u;
}

/* $D829 ($57 + 1) / $D86E ($57 - 1): 120 frames up. */
static void scroll_up(Mm6Machine *m, int next, Mm6Regs *r)
{
    uint8_t x;
    J(mm6_free_slots(m));
    if (next) {
        ++R(0x57);
        R(0x03B7) &= 0xFEu;
        R(0x70) = 1u;
    } else {
        --R(0x57);
        R(0x70) = 2u;
    }
    J(screen_chr(m, R(0x57), r));
    R(0x58) = 0u;
    if (next) { ++R(0x046F); } else { --R(0x046F); }
    R(0x04CB) = (uint8_t)(R(0x04CB) - 0x10u);
    x = 0x78u;
    R(0x6D) = 0xFEu;
    do {
        r->x = x;
        J(camera_frame(m, 4u, r));
        if ((x & 3u) == 0u) { --R(0x04CB); }
    } while (--x != 0u);
    R(0x58) = 0u;
    R(0xF9) = 0u;
    R(0xFB) = 1u;
    r->x = 0u;
    r->a = 1u;
}

/* The new screen's palette ($72: into $069E) and CHR ($73: $064F). */
static void screen_palette(Mm6Machine *m, Mm6Regs *r)
{
    R(0x069E) = R(0x72);
    J(mm6_palette(m, R(0x72), r->x, r->y));
    r->a = R(0x72);
}

static void screen_chr_set(Mm6Machine *m, Mm6Regs *r)
{
    R(0x064F) = R(0x73);
    J(mm6_chr_queue(m, R(0x73)));
    r->x = R(0x00);                                   /* ($CAAA leaves X = $00) */
    r->a = R(0x73);
}

int mm6_exit(Mm6Machine *m, uint16_t h, Mm6Regs *r)
{
    int taken = 0;
    switch (h) {
    case 0xD53C:                                      /* down (to $0697 - 1... by $D7EC) */
    case 0xD583:                                      /* down: a pit to the screen below */
        if (R(0x04CB) < 0xE3u) { break; }
        R(0xF4) = 0u;
        R(0x067B) = 0u;
        if (h == 0xD53Cu) {
            if (R(0x73) != 0u) { screen_chr_set(m, r); }
            if (R(0x72) != 0u && (R(0x72) & 0x80u)) { screen_palette(m, r); }
        } else {
            J(mm6_wait1(m));
            if (R(0x72) != 0u && (R(0x72) & 0x80u)) { screen_palette(m, r); }
            if (R(0x73) != 0u) { screen_chr_set(m, r); }
        }
        R(0x57) = R(0x0697);
        R(0x046F) = R(0x0697);
        ++R(0x04CA);
        J(scroll_down(m, h == 0xD583u, r));
        if (R(0x72) != 0u) { screen_palette(m, r); }
        taken = 1;
        break;
    case 0xD5CD:                                      /* up a ladder (by $D86E) */
    case 0xD60E:                                      /* up a ladder: the screen above */
        if (R(0x94) != 4u || R(0x04CB) >= 0x0Bu) { break; }
        if (R(0x73) != 0u) { screen_chr_set(m, r); }
        if (R(0x72) != 0u) { screen_palette(m, r); }
        R(0xF4) = 0u;
        R(0x067B) = 0u;
        R(0x57) = R(0x0697);
        R(0x046F) = R(0x0697);
        ++R(0x04CA);
        J(scroll_up(m, h == 0xD60Eu, r));
        taken = 1;
        break;
    case 0xD64F: {                                    /* right */
        uint8_t y, a;
        if (R(0x0486) < 0xF0u) { break; }
        if (R(0x73) != 0u) {
            if (R(0x73) & 0x80u) { R(0x064F) = R(0x73); }
            J(mm6_chr_queue(m, R(0x73)));
            r->x = R(0x00);                           /* ($CAAA leaves X = $00) */
        }
        if (R(0x72) != 0u && !(R(0x72) & 0x80u)) { screen_palette(m, r); }
        R(0xF4) = 0u;
        R(0x067B) = 0u;
        R(0x069C) = 0u;
        J(mm6_wait1(m));
        R(0x069C) = 0u;
        R(0x0682) = 0u;
        a = R(0x0697);
        y = a >= R(0x57) ? 1u : 2u;
        R(0x70) = y;
        R(0x57) = a;
        R(0x046F) = a;
        J(scroll_right(m, r));
        if (R(0x72) != 0u && (R(0x72) & 0x80u)) { screen_palette(m, r); }
        taken = 1;
        break;
    }
    case 0xD6AF: {                                    /* left */
        uint8_t y, a;
        if (R(0x0486) >= 0x11u) { break; }
        if (R(0x73) != 0u) { screen_chr_set(m, r); }
        if (R(0x72) != 0u) { screen_palette(m, r); }
        R(0xF4) = 0u;
        R(0x067B) = 0u;
        a = R(0x0697);
        y = a < R(0x57) ? 2u : 1u;
        R(0x70) = y;
        R(0x57) = a;
        R(0x046F) = a;
        J(scroll_left(m, r));
        taken = 1;
        break;
    }
    default:
        mm6_fault(m, 0x3E0000u | h);
        return 1;
    }
    R(0x72) = 0u;
    R(0x73) = 0u;
    r->a = 0u;
    return taken;
}
