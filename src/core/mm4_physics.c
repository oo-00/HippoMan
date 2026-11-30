/* mm4_physics.c -- Mega Man 4's movement and terrain library, transcribed
 * from the fixed bank ($D2FC-$DA04, $F000-$F6E5, $F7D8-$F9B3,
 * $FB5C-$FB8B, $FD75).  See mm4_physics.h. */
#include "core/mm4_physics.h"

#include "core/mm4_objects.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_XSUB    0x0318u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_YSUB    0x0360u
#define O_Y       0x0378u
#define O_YHI     0x0390u
#define O_VXSUB   0x03A8u
#define O_VX      0x03C0u
#define O_VYSUB   0x03D8u
#define O_VY      0x03F0u
#define O_BOX     0x0408u
#define O_DIR     0x0420u
#define O_FLAGS   0x0528u
#define O_ANIM    0x0558u

/* A 6502 compare or subtract's carry and zero, for the callers that test both. */
typedef struct { int c, z; } Flags;

/* ---- the terrain probes ($D2FC, $D428) -------------------------------------------- */

/* $D53A: $10/$41 cleared, the stage's bank at $A000 ($F6 kept in $EC), the
 * slot's Y kept in $42. */
static void probe_begin(Mm4Machine *m, uint8_t x)
{
    R(0x10) = 0u;
    R(0x41) = 0u;
    R(0xEC) = R(0xF6);
    R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
    R(0x42) = R(O_Y + x);
    mm4_bankswitch(m);
}

/* $D566: in a $F0 = 4 stage (the sinking floor), the slot's Y lifted by
 * $013E while it probes (above $B5, $B7 sliding). */
static void probe_d566(Mm4Machine *m, uint8_t x)
{
    if (R(0xF0) != 4u) { return; }
    if (R(0x30) == 2u) {
        if (R(O_Y + x) >= 0xB7u) { return; }
    } else if (R(O_Y + x) >= 0xB5u) {
        return;
    }
    R(O_Y + x) = (uint8_t)(R(O_Y + x) - R(0x013E));
}

/* $D552: ... and always, but on screen $0C or with $013F bit 2. */
static void probe_d552(Mm4Machine *m, uint8_t x)
{
    if (R(0xF0) != 4u) { return; }
    if (!(R(0x013F) & 4u) && R(O_XHI + x) != 0x0Cu) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - R(0x013E));
        return;
    }
    probe_d566(m, x);
}

/* $D58D: the slot's Y and the bank back. */
static void probe_end(Mm4Machine *m, uint8_t x)
{
    R(O_Y + x) = R(0x42);
    R(0xF6) = R(0xEC);
    mm4_bankswitch(m);
}

/* $D2A2: $00/$01 = the 32x32 block $29's four tiles, $A500 + 4 x id. */
static void block_ptr(Mm4Machine *m)
{
    unsigned id;
    R(0x01) = 0u;
    id = RD(((unsigned)R(0x20) | ((unsigned)R(0x21) << 8)) + R(0x29));
    R(0x00) = (uint8_t)(id << 2);
    R(0x01) = (uint8_t)((id >> 6) + 0xA5u);
}

/* $D5A7: a breakable block's bit ($0680, by the tile's place): 0 once
 * broken, else solid ($10).  $07 = the bit. */
static uint8_t broken_bit(Mm4Machine *m)
{
    uint8_t a, y;
    int c = 0;
    R(0x07) = (uint8_t)(R(0x12) >> 4);
    a = (uint8_t)((R(0x11) & 0xF0u) | R(0x07));
    R(0x07) = RD(0xFCBFu + (a & 7u));
    if ((R(0x2B) & 0xC0u) == 0u) { c = R(0x13) & 1u; }
    y = (uint8_t)(((a >> 1) | (c << 7)) >> 2);
    if (R(0x0680u + y) & R(0x07)) { return 0u; }
    return 0x10u;
}

/* $D599 (tile y), $D5DA, $D5E6, $D624, $D661: the stages' special classes. */
static uint8_t class_d599(Mm4Machine *m, uint8_t a, uint8_t tile)
{
    if (tile != 0x09u && tile != 0x8Cu) { return a; }
    if (R(0x22) != 4u) { return a; }
    return broken_bit(m);
}

static uint8_t class_d5da(Mm4Machine *m, uint8_t a)
{
    if (R(0x22) != 8u) { return a; }
    if (a == 0x10u) { return broken_bit(m); }
    return a;
}

static uint8_t class_d5e6(Mm4Machine *m, uint8_t a)
{
    int y;
    if (R(0xF0) == 5u) {                              /* $D61A */
        if (R(0x11) < R(0x013E)) { return 0u; }
        return a;
    }
    if (R(0x22) == 2u) {                              /* $D60E */
        if (a != 0x70u) { return a; }
        return (uint8_t)(R(0x0670u + R(0x13)) & 0xF0u);
    }
    if (R(0x22) != 4u || R(0x3E) == 0u) { return a; }
    R(0x07) = a;
    for (y = 4; y >= 0; --y) {
        if (R(0x29) == RD(0xD691u + (unsigned)y)) { return 0u; }
    }
    return R(0x07);
}

static uint8_t class_d624(Mm4Machine *m, uint8_t a)
{
    uint8_t y, v;
    if (R(0xF0) != 4u || a != 0x90u) { return a; }
    y = RD(0xE566u + R(0x13));
    for (;;) {
        v = RD(0xE577u + y);
        if (v & 0x80u) { return 0x90u; }
        if (v == R(0x29)) { break; }
        y = (uint8_t)(y + 2u);
    }
    v = (uint8_t)(RD(0xE578u + y) | R(0x03));
    R(0x07) = RD(0xFCBFu + (v & 7u));
    if (R(0x0680u + (v >> 3)) & R(0x07)) { return 0u; }
    return 0x90u;
}

static uint8_t class_d661(Mm4Machine *m, uint8_t a)
{
    int y;
    if (R(0x22) != 0x0Eu || R(0x13) != 9u || R(0xAC) != 0xFFu || a != 0u) { return a; }
    for (y = 6; y >= 0; y -= 2) {
        if (RD(0xD696u + (unsigned)y) == R(0x29) && RD(0xD697u + (unsigned)y) == R(0x03)) { return 0x10u; }
    }
    return 0u;
}

/* The class of tile $03 of the block at $00/$01, through the specials;
 * `ladder_top` ($D428): class $40 reads as $20. */
static uint8_t tile_class(Mm4Machine *m, uint8_t x, int ladder_top)
{
    uint8_t tile = RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + R(0x03));
    uint8_t a = (uint8_t)(RD(0xA400u + tile) & 0xF0u);
    if (ladder_top && a == 0x40u) { a = 0x20u; }
    a = class_d599(m, a, tile);
    a = class_d5da(m, a);
    a = class_d5e6(m, a);
    a = class_d624(m, a);
    a = class_d661(m, a);
    if (x == 0u && a == 0x30u) { R(0x3D) = a; }       /* spikes under Mega Man */
    R(0x0045u + R(0x02)) = a;
    if (a >= R(0x41)) { R(0x41) = a; }
    R(0x10) = (uint8_t)(R(0x10) | a);
    return a;
}

/* $D2FC: probe set Y along a row: its points ($D69E/$D6DE: count-1, dy,
 * dx, then the steps) from the slot's place. */
void mm4_probe_row(Mm4Machine *m, uint8_t x, uint8_t y)
{
    unsigned p, s;
    uint8_t a;
    probe_begin(m, x);
    probe_d552(m, x);
    R(0x5A) = RD(0xD69Eu + y);
    R(0x5B) = RD(0xD6DEu + y);
    p = (unsigned)R(0x5A) | ((unsigned)R(0x5B) << 8);
    R(0x40) = 0u;
    R(0x06) = RD(p);
    R(0x02) = 0u;
    R(0x03) = R(O_YHI + x);
    a = RD(p + 1u);
    s = (unsigned)a + R(O_Y + x);
    R(0x11) = (uint8_t)s;
    if (((a & 0x80u) ? s <= 0xFFu : (s > 0xFFu || R(0x11) >= 0xF0u)) || R(0x03) != 0u) {   /* (P5: the YHI test for both; it was the else's only) */
        int i;                                        /* $D337: off the screen: nothing */
        for (i = R(0x06); i >= 0; --i) { R(0x0045u + (unsigned)i) = 0u; }
        probe_end(m, x);
        return;
    }
    R(0x29) = (uint8_t)((R(0x11) >> 2) & 0x38u);
    R(0x03) = (uint8_t)((R(0x11) >> 3) & 0x02u);
    R(0x04) = 0u;
    R(0x40) = 2u;
    a = RD(p + 2u);
    if (a & 0x80u) { R(0x04) = 0xFFu; }
    s = (unsigned)a + R(O_X + x);
    R(0x12) = (uint8_t)s;
    R(0x13) = (uint8_t)(R(O_XHI + x) + R(0x04) + (s >> 8));
    R(0x03) = (uint8_t)(((R(0x12) >> 4) & 1u) | R(0x03));
    R(0x29) = (uint8_t)((R(0x12) >> 5) | R(0x29));
    for (;;) {                                        /* $D385: a screen */
        mm4_screen_ptr(m, R(0x13), 0);
        for (;;) {                                    /* $D38A: a block */
            block_ptr(m);
            for (;;) {                                /* $D38D: a tile */
                (void)tile_class(m, x, 0);
                if (R(0x02) == R(0x06)) { goto done; }
                ++R(0x02);
                ++R(0x40);
                R(0x04) = (uint8_t)(R(0x12) & 0x10u);
                R(0x12) = (uint8_t)(R(0x12) + RD(p + R(0x40)));
                if ((R(0x12) & 0x10u) == R(0x04)) { continue; }
                R(0x03) ^= 1u;
                if (R(0x03) & 1u) { continue; }
                break;
            }
            ++R(0x29);
            if (R(0x29) & 7u) { continue; }
            break;
        }
        ++R(0x13);
        --R(0x29);
        R(0x29) &= 0x38u;
    }
done:
    if (R(0xF0) == 4u && !(R(0x013F) & 4u) && R(O_XHI + x) != 0x0Cu && R(0x10) == 0u) {   /* $D3FD */
        a = (uint8_t)(R(0x11) + R(0x013E));
        if (a >= 0xC0u) {
            R(0x11) = a;
            R(0x10) = 0x10u;
        }
    }
    probe_end(m, x);
}

/* $D428: probe set Y down a column ($D808/$D848: count-1, dx, dy, steps);
 * off the screen's top or bottom it reads the edge row ($05). */
void mm4_probe_col(Mm4Machine *m, uint8_t x, uint8_t y)
{
    unsigned p, s;
    uint8_t a;
    probe_begin(m, x);
    probe_d566(m, x);
    R(0x5A) = RD(0xD808u + y);
    R(0x5B) = RD(0xD848u + y);
    p = (unsigned)R(0x5A) | ((unsigned)R(0x5B) << 8);
    R(0x06) = RD(p);
    R(0x02) = 0u;
    R(0x04) = 0u;
    R(0x05) = 0u;
    a = RD(p + 1u);
    if (a & 0x80u) { R(0x04) = 0xFFu; }
    s = (unsigned)a + R(O_X + x);
    R(0x12) = (uint8_t)s;
    R(0x13) = (uint8_t)(R(O_XHI + x) + R(0x04) + (s >> 8));
    R(0x03) = (uint8_t)((R(0x12) >> 4) & 1u);
    R(0x29) = (uint8_t)(R(0x12) >> 5);
    R(0x40) = 2u;
    {
        int top = 0, bottom = 0;
        if (R(O_YHI + x) & 0x80u) {
            top = 1;
        } else if (R(O_YHI + x) != 0u) {
            bottom = 1;
        } else {
            a = RD(p + 2u);
            s = (unsigned)R(O_Y + x) + a;
            R(0x11) = (uint8_t)s;
            if (a & 0x80u) {
                if (s <= 0xFFu) { top = 1; }
            } else if (s > 0xFFu) {
                bottom = 1;
            }
            if (!top && !bottom && R(0x11) >= 0xF0u) { bottom = 1; }
        }
        if (bottom) { R(0x11) = 0xEFu; ++R(0x05); }  /* $D48F */
        if (top) { R(0x11) = 0u; ++R(0x05); }        /* $D497 */
    }
    a = (uint8_t)(R(0x11) >> 2);                      /* $D49D */
    R(0x29) = (uint8_t)((a & 0x38u) | R(0x29));
    R(0x03) = (uint8_t)(((a >> 1) & 0x02u) | R(0x03));
    mm4_screen_ptr(m, R(0x13), 0);
    for (;;) {                                        /* $D4B5: a block */
        block_ptr(m);
        for (;;) {                                    /* $D4B8: a tile */
            (void)tile_class(m, x, 1);
            if (R(0x02) == R(0x06)) { probe_end(m, x); return; }
            ++R(0x02);
            ++R(0x40);
            if (R(0x05) != 0u) { continue; }
            R(0x04) = (uint8_t)(R(0x11) & 0x10u);
            R(0x11) = (uint8_t)(R(0x11) + RD(p + R(0x40)));
            if ((R(0x11) & 0x10u) == R(0x04)) { continue; }
            R(0x03) ^= 2u;
            if (R(0x03) & 2u) { continue; }
            a = R(0x29);
            R(0x29) = (uint8_t)(a + 8u);
            if (R(0x29) < 0x40u) { break; }
            R(0x29) = a;                              /* the screen's bottom: the last row again */
            R(0x03) ^= 2u;
            ++R(0x05);
        }
    }
}

/* $D99F / $D9B7: pushed left / right out of the wall at $12. */
void mm4_snap_d99f(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    R(0x12) &= 0x0Fu;
    s = (unsigned)R(O_X + x) - R(0x12);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) - ((s >> 8) & 1u));
}

void mm4_snap_d9b7(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)((R(0x12) & 0x0Fu) ^ 0x0Fu) + 1u + R(O_X + x);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + (s >> 8));
}

/* $D9CD / $D9E7: pushed down out of the ceiling / up out of the floor at $11. */
void mm4_snap_d9cd(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)((R(0x11) & 0x0Fu) ^ 0x0Fu) + 1u + R(O_Y + x);
    R(O_Y + x) = (uint8_t)s;
    if (R(O_Y + x) >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);   /* ADC #$0F, the CMP's carry in */
        ++R(O_YHI + x);
    }
}

void mm4_snap_d9e7(Mm4Machine *m, uint8_t x)
{
    uint8_t keep = R(0x11);
    unsigned s;
    R(0x11) &= 0x0Fu;
    s = (unsigned)R(O_Y + x) - R(0x11);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);   /* SBC #$0F, the borrow in */
        --R(O_YHI + x);
    }
    R(0x11) = keep;
}

/* ---- speeds -------------------------------------------------------------------------- */

void mm4_add_vx(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(O_XSUB + x) + R(O_VXSUB + x);
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) + R(O_VX + x) + (s >> 8);
    R(O_X + x) = (uint8_t)s;
    if (s > 0xFFu) { ++R(O_XHI + x); }
}

void mm4_sub_vx(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(O_XSUB + x) - R(O_VXSUB + x);
    unsigned b = (s >> 8) & 1u;
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) - R(O_VX + x) - b;
    R(O_X + x) = (uint8_t)s;
    if (s > 0xFFu) { --R(O_XHI + x); }
}

void mm4_add_vy(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) + R(O_VY + x) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    if (R(O_Y + x) >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);
        ++R(O_YHI + x);
    }
}

int mm4_sub_vy(Mm4Machine *m, uint8_t x)              /* $F289 (= $F2D8) */
{
    unsigned s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
    unsigned b = (s >> 8) & 1u;
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) - R(O_VY + x) - b;
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        int c = R(O_Y + x) >= 0x10u;                  /* SBC #$0F, the borrow in */
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);
        --R(O_YHI + x);
        return c;
    }
    return 1;
}

/* $F2B8: y -= speed, the speed negative (down): past $F0 the next screen.
 * The carry: past it. */
static int sub_vy_down(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
    unsigned b = (s >> 8) & 1u;
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) - R(O_VY + x) - b;
    R(O_Y + x) = (uint8_t)s;
    if (R(O_Y + x) >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);
        ++R(O_YHI + x);
        return 1;
    }
    return 0;
}

/* $F2F6: gravity ($99) on the Y speed, to at most -7; Mega Man's $43
 * frames of none first. */
static int gravity(Mm4Machine *m, uint8_t x, int c)  /* c: the carry it is given (kept when it waits) */
{
    unsigned s;
    if (R(0x43) != 0u && x == 0u) {
        if (--R(0x43) != 0u) { return c; }
    }
    s = (unsigned)R(O_VYSUB + x) - R(0x99);
    R(O_VYSUB + x) = (uint8_t)s;
    c = R(O_VY + x) >= ((s >> 8) & 1u);
    R(O_VY + x) = (uint8_t)(R(O_VY + x) - ((s >> 8) & 1u));
    if (R(O_VY + x) & 0x80u) {
        c = R(O_VY + x) >= 0xF9u;
        if (!c) {
            R(O_VY + x) = 0xF9u;
            R(O_VYSUB + x) = 0u;
        }
    }
    return c;
}

int mm4_move_y_free(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_VY + x) & 0x80u) { c = sub_vy_down(m, x); }
    else                     { c = mm4_sub_vy(m, x); }
    return gravity(m, x, c);
}

void mm4_fall_speed(Mm4Machine *m, uint8_t x)
{
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0xFFu;
}

/* ---- platforms: other objects Mega Man stands on or walks into ------------------------ */

/* $F89A: $10 = |his x - slot y's|; the result's bit 0 of the screen
 * difference (0: the same or adjacent...) as Z. */
static uint8_t plat_dx(Mm4Machine *m, uint8_t y)
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + y);
    unsigned hi = (unsigned)R(O_XHI) - R(O_XHI + y) - ((lo >> 8) & 1u);
    R(0x10) = (uint8_t)lo;
    if (hi > 0xFFu) {
        unsigned n = (unsigned)(uint8_t)(R(0x10) ^ 0xFFu) + 1u;
        R(0x10) = (uint8_t)n;
        hi = (unsigned)(uint8_t)(hi ^ 0xFFu) + (n >> 8);
    }
    return (uint8_t)(hi & 1u);
}

/* $F8BD: $12 = slot y's half height ($F9B4), less for his slide; $11 =
 * |dy|; carry: he is below it (or level). */
static int plat_dy(Mm4Machine *m, uint8_t y)
{
    int c;
    unsigned s;
    R(0x12) = RD(0xF9B4u + (R(O_BOX + y) & 0x3Fu));
    if (R(O_ANIM) == 0x10u) { R(0x12) = (uint8_t)(R(0x12) - 2u); }
    s = (unsigned)R(O_Y) - R(O_Y + y);
    c = s <= 0xFFu;
    R(0x11) = c ? (uint8_t)s : (uint8_t)(((uint8_t)s ^ 0xFFu) + 1u);
    if (c && R(O_ANIM) == 0x10u) { R(0x12) = (uint8_t)(R(0x12) - 4u); }
    return c;
}

/* $F7D8: standing on (or under) a platform object; carry, $01 the slot,
 * $11 the overlap (at most 8). */
static int on_platform(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t s;
    if (!(R(O_FLAGS + x) & 0x80u)) { return 0; }
    R(0x00) = y;
    R(0x01) = 0x17u;
    for (s = 0x17u; s != 0u; s = R(0x01)) {
        uint8_t f = R(O_FLAGS + s);
        if (R(O_TYPE + s) != 0u && R(O_YHI + s) == 0u && !(f & 4u) && (f & 3u) != 0u &&
            (!(f & 1u) || (R(O_VY + x) & 0x80u)) && plat_dx(m, s) == 0u &&
            !(plat_dy(m, s) && (R(O_FLAGS + s) & 1u))) {
            uint8_t t = (uint8_t)(R(O_BOX + s) & 0x3Fu);
            if (R(0x10) < RD(0xF9F4u + t)) {
                unsigned d = (unsigned)R(0x12) - R(0x11);
                if (d <= 0xFFu) {
                    R(0x11) = (uint8_t)d;
                    if (R(0x11) >= 8u) { R(0x11) = 8u; }
                    return 1;
                }
            }
        }
        --R(0x01);
    }
    return 0;
}

/* $F843: walking into a platform object's side; carry, $10 the overlap. */
static int into_platform(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t s;
    if (!(R(O_FLAGS + x) & 0x80u)) { return 0; }
    R(0x00) = y;
    R(0x01) = 0x17u;
    for (s = 0x17u; s != 0u; s = R(0x01)) {
        uint8_t f = R(O_FLAGS + s);
        if (R(O_TYPE + s) != 0u && R(O_YHI + s) == 0u && !(f & 4u) && (f & 2u) && plat_dx(m, s) == 0u) {
            uint8_t t;
            (void)plat_dy(m, s);
            t = (uint8_t)(R(O_BOX + s) & 0x3Fu);
            if (R(0x11) < R(0x12)) {
                unsigned d = (unsigned)RD(0xF9F4u + t) - R(0x10);
                if (d <= 0xFFu) {
                    R(0x10) = (uint8_t)d;
                    if (R(0x10) >= 8u) { R(0x10) = 8u; }
                    return 1;
                }
            }
        }
        --R(0x01);
    }
    return 0;
}

/* $F91E / $F956: where the push left him against where he was ($02/$03). */
static Flags since_x(Mm4Machine *m, uint8_t x)
{
    Flags f;
    unsigned lo = (unsigned)R(0x02) - R(O_X + x);
    unsigned hi = (unsigned)R(0x03) - R(O_XHI + x) - ((lo >> 8) & 1u);
    R(0x02) = (uint8_t)lo;
    f.z = (uint8_t)(hi | R(0x02)) == 0u;
    f.c = hi <= 0xFFu;
    return f;
}

static Flags since_y(Mm4Machine *m, uint8_t x)
{
    Flags f;
    unsigned d = (unsigned)R(0x02) - R(O_Y + x);
    f.z = (uint8_t)d == 0u;
    f.c = d <= 0xFFu;
    return f;
}

static Flags push_left(Mm4Machine *m, uint8_t x)      /* $F8F9 */
{
    unsigned s = (unsigned)R(O_X + x) - R(0x10);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) - ((s >> 8) & 1u));
    return since_x(m, x);
}

static Flags push_right(Mm4Machine *m, uint8_t x)     /* $F90D */
{
    unsigned s = (unsigned)R(O_X + x) + R(0x10);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + (s >> 8));
    return since_x(m, x);
}

static Flags push_up(Mm4Machine *m, uint8_t x)        /* $F92E */
{
    unsigned s = (unsigned)R(O_Y + x) - R(0x11);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) { --R(O_YHI + x); }
    return since_y(m, x);
}

static Flags push_down(Mm4Machine *m, uint8_t x)      /* $F93F */
{
    unsigned s = (unsigned)R(O_Y + x) + R(0x11);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        ++R(O_YHI + x);
    } else if (R(O_Y + x) >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);
        ++R(O_YHI + x);
    }
    return since_y(m, x);
}

/* ---- the moves ---------------------------------------------------------------------- */

/* $F032 / $F079 / $F0B2 / $F0E9: the probe after a move, pushed out
 * of what it hit (carry). */
static int after_right(Mm4Machine *m, uint8_t x, uint8_t y)   /* $F032 */
{
    mm4_probe_col(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    if (x == 0u) { R(0x3F) = R(0x45); }
    mm4_snap_d99f(m, x);
    return 1;
}

static int after_left(Mm4Machine *m, uint8_t x, uint8_t y)    /* $F079 */
{
    mm4_probe_col(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm4_snap_d9b7(m, x);
    return 1;
}

static int after_down(Mm4Machine *m, uint8_t x, uint8_t y)    /* $F0B2 */
{
    mm4_probe_row(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm4_snap_d9e7(m, x);
    return 1;
}

static int after_up(Mm4Machine *m, uint8_t x, uint8_t y)      /* $F0E9 */
{
    mm4_probe_row(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm4_snap_d9cd(m, x);
    return 1;
}

int mm4_move_right(Mm4Machine *m, uint8_t x, uint8_t y)
{
    R(O_FLAGS + x) |= 0x40u;
    if (x == 0u) { R(0x02) = R(O_X); R(0x03) = R(O_XHI); }
    mm4_add_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_left(m, x);                    /* $F02A */
        if (!f.c || f.z) { (void)after_right(m, x, y); }
        else             { (void)after_left(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return after_right(m, x, y);
}

int mm4_move_left(Mm4Machine *m, uint8_t x, uint8_t y)
{
    R(O_FLAGS + x) &= 0xBFu;
    if (x == 0u) { R(0x02) = R(O_X); R(0x03) = R(O_XHI); }
    mm4_sub_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_right(m, x);                   /* $F073 */
        if (f.c) { (void)after_left(m, x, y); }
        else     { (void)after_right(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return after_left(m, x, y);
}

int mm4_move_down(Mm4Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(0x02) = R(O_Y); R(0x03) = R(O_XHI); }   /* sic: the x screen */
    mm4_add_vy(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_up(m, x);                      /* $F0AA */
        if (!f.c || f.z) { (void)after_down(m, x, y); }
        else             { (void)after_up(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return after_down(m, x, y);
}

int mm4_move_up(Mm4Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(0x02) = R(O_Y); R(0x03) = R(O_XHI); }
    (void)mm4_sub_vy(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_down(m, x);                    /* $F0E3 */
        if (f.c) { (void)after_up(m, x, y); }
        else     { (void)after_down(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return after_up(m, x, y);
}

/* $F1B0: the falling half's gravity and floor (a ladder's top holds him
 * in its top 8 lines); carry if landed. */
static int fall_probe(Mm4Machine *m, uint8_t x, uint8_t y)
{
    (void)gravity(m, x, 0);
    mm4_probe_row(m, x, y);
    if ((R(0x41) == 0x40u && (R(0x11) & 0x0Fu) < 8u) || (R(0x10) & 0x10u)) {
        mm4_snap_d9e7(m, x);                          /* $F1F5 */
        mm4_fall_speed(m, x);
        return 1;
    }
    if (x == 0u && R(0x22) == 3u && R(0x41) == 0xC0u) {   /* Pharaoh's sand: sinking */
        unsigned s = (unsigned)R(0x37) - 0x80u;
        R(O_VXSUB) = (uint8_t)s;
        R(O_VX) = (uint8_t)(R(0x38) - ((s >> 8) & 1u));
        R(O_VYSUB) = 0xDEu;
        R(O_VY) = 0xFFu;
        return 1;
    }
    return 0;
}

/* $F219: the rising half's gravity and ceiling. */
static void rise_probe(Mm4Machine *m, uint8_t x, uint8_t y)
{
    (void)gravity(m, x, 0);
    mm4_probe_row(m, x, y);
    if (R(0x10) & 0x10u) {
        mm4_snap_d9cd(m, x);
        mm4_fall_speed(m, x);
    }
}

/* $F0F8: by the Y speed, gravity; carry if he landed.  For Mega Man, the
 * water's surface ($60) crossed first: a splash, $43 frames of floating. */
int mm4_move_vertical(Mm4Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) {
        uint8_t keep = y, a;
        int splash = 0;
        R(0x04B0) = x;
        mm4_probe_row(m, x, 2u);
        a = R(0x41);
        if (a != R(0x44)) {
            if (a == 0x60u) { splash = R(0x44) == 0u; }
            else            { splash = R(0x44) == 0x60u && R(0x41) == 0u; }
            if (splash && R(0x0305) != 0u) { splash = 0; }
        }
        if (splash) {                                 /* $F120 */
            mm4_sfx_x(m, 0x1Eu, 0u);
            mm4_spawn_at(m, 0u, 5u, 0x2Eu);
            if (R(0x41) != 0x60u) { R(0x037D) = (uint8_t)(R(0x037D) + 0x10u); }
            R(0x037D) &= 0xF0u;
            R(0x013E) = R(0x037D);
            R(0x0305) = 0x6Fu;
        } else {                                      /* $F152 */
            R(0x44) = R(0x41);
            if (R(0x41) == 0x60u) {
                if (R(0x43) == 0u) { R(0x43) = 3u; }
            } else {
                R(0x43) = 0u;
            }
        }
        y = keep;
        R(0x02) = R(O_Y);
        R(0x03) = R(O_XHI);
    }
    if (R(O_VY + x) & 0x80u) {                        /* $F17C: falling */
        (void)sub_vy_down(m, x);
        if (x == 0u && on_platform(m, x, y)) {
            Flags f;
            if (R(O_ANIM + R(0x01)) == 0x24u) { ++R(0x04B0); }
            y = R(0x00);
            f = push_up(m, x);                        /* $F1A8 */
            if (!f.c || f.z) { (void)fall_probe(m, x, y); }
            else             { (void)after_up(m, x, (uint8_t)(y + 1u)); }
            R(O_VYSUB + x) = 0u;
            R(O_VY + x) = 0xFEu;
            return 1;
        }
        return fall_probe(m, x, y);
    }
    ++y;                                              /* $F1FD: rising, the head's probes */
    (void)mm4_sub_vy(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_down(m, x);                    /* $F213 */
        if (f.c) { rise_probe(m, x, y); }
        else     { (void)after_down(m, x, (uint8_t)(y - 1u)); }
        mm4_fall_speed(m, x);                         /* $F228 */
        return 0;
    }
    rise_probe(m, x, y);
    return 0;
}

/* $F3ED / $F400: by the direction's bits, with the terrain; carry clear
 * when it has none. */
int mm4_move_dir_x(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 3u);
    if (d == 0u) { return 0; }
    if (d & 1u) { return mm4_move_right(m, x, y); }
    return mm4_move_left(m, x, (uint8_t)(y + 1u));
}

int mm4_move_dir_y(Mm4Machine *m, uint8_t x, uint8_t y)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 0x0Cu);
    if (d == 0u) { return 0; }
    if (d & 4u) { return mm4_move_down(m, x, y); }
    return mm4_move_up(m, x, (uint8_t)(y + 1u));
}

/* $F413 / $F434: the same without the terrain. */
void mm4_move_dir_x_free(Mm4Machine *m, uint8_t x)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 3u);
    if (d == 0u) { return; }
    if (d & 1u) {
        R(O_FLAGS + x) |= 0x40u;
        mm4_add_vx(m, x);
    } else {
        R(O_FLAGS + x) &= 0xBFu;
        mm4_sub_vx(m, x);
    }
}

void mm4_move_dir_y_free(Mm4Machine *m, uint8_t x)
{
    uint8_t d = (uint8_t)(R(O_DIR + x) & 0x0Cu);
    if (d == 0u) { return; }
    if (d & 4u) { mm4_add_vy(m, x); }
    else        { mm4_sub_vy(m, x); }
}

/* $FC3A: $01:$00 / $03:$02 -> $05:$04 (the remainder in $07:$01); X kept in $09. */
void mm4_divide16(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x06) = 0u;
    R(0x07) = 0u;
    if ((R(0x00) | R(0x01) | R(0x02) | R(0x03)) == 0u) {
        R(0x04) = 0u;
        R(0x05) = 0u;
        return;
    }
    R(0x09) = x;
    for (y = 0x10u; y != 0u; --y) {
        unsigned c, lo, hi;
        c = R(0x06) >> 7; R(0x06) = (uint8_t)(R(0x06) << 1);
        lo = R(0x00); R(0x00) = (uint8_t)((lo << 1) | c); c = lo >> 7;
        lo = R(0x01); R(0x01) = (uint8_t)((lo << 1) | c); c = lo >> 7;
        lo = R(0x07); R(0x07) = (uint8_t)((lo << 1) | c);
        lo = (unsigned)R(0x01) - R(0x02);
        hi = (unsigned)R(0x07) - R(0x03) - ((lo >> 8) & 1u);
        if (hi <= 0xFFu) {
            R(0x01) = (uint8_t)lo;
            R(0x07) = (uint8_t)hi;
            ++R(0x06);
        }
    }
    R(0x04) = R(0x06);
    R(0x05) = R(0x00);
}

/* ---- carried: Mega Man on a moving object ------------------------------------------------ */

void mm4_carry_player(Mm4Machine *m, uint8_t x)
{
    if (R(0x30) == 5u || R(O_DIR + x) == 0u) { return; }
    if ((R(O_VXSUB + x) | R(O_VX + x)) == 0u) { return; }
    if (R(O_TYPE + x) != 0x52u) {
        int c;
        R(0x00) = mm4_dist_x(m, x, &c);
        if ((uint8_t)(RD(0xF9F4u + (R(O_BOX + x) & 0x3Fu)) - R(0x00)) < 4u) { return; }
        if (R(O_DIR + x) & 1u) { R(0x0318) = (uint8_t)(R(0x0318u + x) - R(O_VXSUB + x)); }
        else                   { R(0x0318) = (uint8_t)(R(0x0318u + x) + R(O_VXSUB + x)); }
    }
    mm4_carry_player_f37c(m, x);
}

void mm4_carry_player_f37c(Mm4Machine *m, uint8_t x)
{
    uint8_t keep_flags, keep_dir, f5, f6, y;
    R(0x0F) = x;                                       /* $F37C */
    keep_flags = R(O_FLAGS);
    keep_dir = R(O_DIR);
    R(O_VXSUB) = R(O_VXSUB + x);
    R(O_VX) = R(O_VX + x);
    R(O_DIR) = R(O_DIR + x);
    y = R(0x30) == 2u ? 4u : 0u;
    f5 = R(0xF5);
    f6 = R(0xF6);
    (void)mm4_move_dir_x(m, 0u, y);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
    R(O_DIR) = keep_dir;
    R(O_FLAGS) = keep_flags;
}

void mm4_carry_player_y(Mm4Machine *m, uint8_t x)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    R(0x0F) = x;
    mm4_probe_row(m, 0u, R(0x30) == 2u ? 4u : 0u);
    if (R(0x10) & 0x10u) { mm4_snap_d9e7(m, 0u); }
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
}

/* ---- slots ----------------------------------------------------------------------------- */

void mm4_spawn_offset(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    unsigned s;
    uint8_t k = R(0x10);
    R(0x00) = x;
    R(0x01) = RD(0xF50Bu + k);
    R(0x02) = RD(0xF573u + k);
    R(0x03) = RD(0xF5DBu + k);
    R(0x04) = RD(0xF643u + k);
    s = (unsigned)R(O_X + x) + R(0x01);
    R(O_X + y) = (uint8_t)s;
    R(O_XHI + y) = (uint8_t)(R(O_XHI + x) + R(0x02) + (s >> 8));
    s = (unsigned)R(O_Y + x) + R(0x03);
    R(O_Y + y) = (uint8_t)s;
    R(O_YHI + y) = (uint8_t)(R(O_YHI + x) + R(0x04) + (s >> 8));
    mm4_spawn_here(m, x, y, anim);
}

void mm4_face_player(Mm4Machine *m, uint8_t x)
{
    unsigned lo = (unsigned)R(O_X + x) - R(O_X);
    unsigned hi = (unsigned)R(O_XHI + x) - R(O_XHI) - ((lo >> 8) & 1u);
    R(O_DIR + x) = 1u;
    if (hi <= 0xFFu) { R(O_DIR + x) = 2u; }
}

void mm4_face_dir(Mm4Machine *m, uint8_t x)
{
    R(0x00) = (uint8_t)((R(O_DIR + x) & 1u) << 6);
    R(O_FLAGS + x) = (uint8_t)((R(O_FLAGS + x) & 0xBFu) | R(0x00));
}

void mm4_turn(Mm4Machine *m, uint8_t x)
{
    R(O_DIR + x) ^= 3u;
    R(O_FLAGS + x) ^= 0x40u;
}

uint8_t mm4_dist_y(Mm4Machine *m, uint8_t x, int *c)
{
    unsigned d = (unsigned)R(O_Y) - R(O_Y + x);
    *c = d <= 0xFFu;
    return *c ? (uint8_t)d : (uint8_t)(((uint8_t)d ^ 0xFFu) + 1u);
}

uint8_t mm4_dist_x(Mm4Machine *m, uint8_t x, int *c)
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + x);
    unsigned hi = (unsigned)R(O_XHI) - R(O_XHI + x) - ((lo >> 8) & 1u);
    *c = hi <= 0xFFu;
    return mm4_wide_cap(m, lo, hi, *c ? (uint8_t)lo : (uint8_t)(((uint8_t)lo ^ 0xFFu) + 1u));
}

int mm4_player_touch(Mm4Machine *m, uint8_t x)
{
    uint8_t t, a;
    int c;
    if (R(O_YHI) != 0u || R(O_YHI + x) != 0u || !(R(O_FLAGS + x) & 0x80u) || (R(O_FLAGS + x) & 4u)) { return 1; }
    t = (uint8_t)(R(O_BOX + x) & 0x3Fu);
    R(0x00) = RD(0xF9B4u + t);
    if (R(O_ANIM) == 0x10u) { R(0x00) = (uint8_t)(R(0x00) - 8u); }
    a = mm4_dist_x(m, x, &c);
    if (a >= RD(0xF9F4u + t)) { return 1; }
    a = mm4_dist_y(m, x, &c);
    return a >= R(0x00);
}

int mm4_free_slot_x(Mm4Machine *m, uint8_t *x)
{
    uint8_t s;
    for (s = 0x17u; s != 7u; --s) {
        if (R(O_TYPE + s) == 0u) { *x = s; return 0; }
    }
    *x = 7u;
    return 1;
}

int mm4_free_slot_y(Mm4Machine *m, uint8_t *y)
{
    return mm4_free_slot_x(m, y);
}

int mm4_free_slot_y4(Mm4Machine *m, uint8_t *y)
{
    uint8_t s;
    for (s = 0x17u; s != 4u; --s) {
        if (R(O_TYPE + s) == 0u) { *y = s; return 0; }
    }
    *y = 4u;
    return 1;
}

void mm4_weapon_use(Mm4Machine *m)
{
    uint8_t y = R(0xA0), a = (uint8_t)(R(0x00B0u + y) & 0x7Fu), c = RD(0xFD8Eu + y);
    a = a >= c ? (uint8_t)(a - c) : 0u;
    R(0x00B0u + y) = (uint8_t)(a | 0x80u);
}

/* $F71E: the way from slot x to the point $00 (y) / $02:$01 (x), one of 16
 * ($F776): the larger distance in $01, the smaller in $00, $02 the slope's
 * step (0-2). */
static uint8_t aim_at(Mm4Machine *m, uint8_t x)
{
    uint8_t y = 0u, a;
    unsigned lo, hi;
    if (R(0x00) >= R(O_Y + x)) { a = (uint8_t)(R(0x00) - R(O_Y + x)); }
    else { a = (uint8_t)((uint8_t)((R(0x00) - R(O_Y + x)) ^ 0xFFu) + 1u); y = 4u; }
    R(0x00) = a;
    lo = (unsigned)R(0x01) - R(O_X + x);
    hi = (unsigned)R(0x02) - R(O_XHI + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); y = (uint8_t)(y + 2u); }
    a = mm4_wide_cap(m, lo, hi, a);                    /* WIDE SPAWN */
    R(0x01) = a;
    if (a < R(0x00)) {
        R(0x01) = R(0x00);
        R(0x00) = a;
        ++y;
    }
    R(0x02) = 0u;
    a = (uint8_t)(R(0x01) >> 2);
    if (a < R(0x00)) {
        ++R(0x02);
        a = (uint8_t)(a << 1);
        if (a < R(0x00)) { ++R(0x02); }
    }
    return RD(0xF776u + (uint8_t)((y << 2) + R(0x02)));
}

uint8_t mm4_aim_player(Mm4Machine *m, uint8_t x)
{
    R(0x00) = R(O_Y);
    R(0x01) = R(O_X);
    R(0x02) = R(O_XHI);
    return aim_at(m, x);
}

uint8_t mm4_aim_slot(Mm4Machine *m, uint8_t x, uint8_t y)
{
    R(0x00) = R(O_Y + y);
    R(0x01) = R(O_X + y);
    R(0x02) = R(O_XHI + y);
    return aim_at(m, x);
}

uint8_t mm4_steer_player(Mm4Machine *m, uint8_t x, int *c)
{
    uint8_t a;
    int cc;
    R(0x00) = mm4_aim_player(m, x);
    a = (uint8_t)((((R(0x04B0u + x) + 8u) & 0x0Fu) - R(0x00)) & 0x0Fu);
    cc = a >= 8u;                                      /* the SBC #$08's carry */
    if (c != NULL) { *c = cc; }
    if (a == 8u) { return R(0x00); }
    if (cc) { --R(0x04B0u + x); }
    else { ++R(0x04B0u + x); }
    R(0x04B0u + x) &= 0x0Fu;
    R(O_DIR + x) = RD(0xF796u + R(0x04B0u + x));
    return R(0x04B0u + x);
}

void mm4_aim_speed(Mm4Machine *m, uint8_t x)
{
    int c;
    R(0x0A) = mm4_dist_x(m, x, &c);
    R(0x0C) = c ? 1u : 2u;
    R(0x0B) = mm4_dist_y(m, x, &c);
    R(0x0C) |= c ? 4u : 8u;
    if (R(0x0B) < R(0x0A)) {
        R(0x03A8u + x) = R(0x02);
        R(0x03C0u + x) = R(0x03);
        R(0x01) = R(0x0A);
        R(0x00) = 0u;
        mm4_divide16(m, x);
        R(0x02) = R(0x04);
        R(0x03) = R(0x05);
        R(0x01) = R(0x0B);
        R(0x00) = 0u;
        mm4_divide16(m, x);
        R(0x03D8u + x) = R(0x04);
        R(0x03F0u + x) = R(0x05);
        return;
    }
    R(0x03D8u + x) = R(0x02);
    R(0x03F0u + x) = R(0x03);
    R(0x01) = R(0x0B);
    R(0x00) = 0u;
    mm4_divide16(m, x);
    R(0x02) = R(0x04);
    R(0x03) = R(0x05);
    R(0x01) = R(0x0A);
    R(0x00) = 0u;
    mm4_divide16(m, x);
    R(0x03A8u + x) = R(0x04);
    R(0x03C0u + x) = R(0x05);
}

void mm4_way_speed(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t a)
{
    R(0x00) = y;
    R(0x01) = a;
    R(O_DIR + x) = RD(0xF796u + y);
    y = (uint8_t)((R(0x00) & 7u) | R(0x01));
    R(O_VXSUB + x) = RD(0xFD45u + y);
    R(O_VX + x) = RD(0xFD5Du + y);
    y ^= 4u;
    R(O_VYSUB + x) = RD(0xFD45u + y);
    R(O_VY + x) = RD(0xFD5Du + y);
}
