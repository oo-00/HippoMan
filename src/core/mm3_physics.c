/* mm3_physics.c -- Mega Man 3's movement and terrain library.  See
 * mm3_physics.h; labels are MM3's addresses (tools/mm3_dis.py). */
#include "core/mm3_physics.h"

#include "core/mm3_objects.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define O_FLAGS   0x0300u
#define O_ID      0x0320u
#define O_XSUB    0x0340u
#define O_X       0x0360u
#define O_XSCR    0x0380u
#define O_YSUB    0x03A0u
#define O_Y       0x03C0u
#define O_YSCR    0x03E0u
#define O_VXSUB   0x0400u
#define O_VX      0x0420u
#define O_VYSUB   0x0440u
#define O_VY      0x0460u
#define O_HIT     0x0480u
#define O_DIR     0x04A0u
#define O_SPRITE  0x0580u
#define O_FRAME   0x05A0u
#define O_ANIM    0x05C0u
#define O_TIMER   0x05E0u

#define ZSTAGE    0x22u
#define ZBLOCK    0x28u
#define ZSAVED_F5 0x2Fu
#define ZPROBE_I  0x40u          /* the probe table's index */
#define ZPROBE_HI 0x41u          /* the highest class met */
#define ZPROBES   0x42u          /* the classes, one a probe */

#define T_VPROBE_START 0xEBE2u
#define T_VPROBE_N     0xEC10u
#define T_VPROBE_DY    0xEC11u
#define T_VPROBE_DX    0xEC12u
#define T_HPROBE_START 0xECE1u
#define T_HPROBE_N     0xED07u
#define T_HPROBE_DX    0xED08u
#define T_HPROBE_DY    0xED09u
#define T_BREAK_MASK   0xEB82u
#define T_REMOVE_START 0xEBC6u
#define T_REMOVE_LIST  0xEBCEu
#define T_BOX_H        0xFB3Bu   /* a platform object's half height, by hitbox */
#define T_BOX_W        0xFB5Bu   /* ... half width */

/* The flags a 16-bit compare leaves ($FAA2, $FAD6): the callers branch on
 * them. */
typedef struct { int z, c; } Flags;

/* ---- the terrain ------------------------------------------------------------- */

/* LEB0C: the probe's start -- $10/$41 cleared, the stage's bank mapped (the
 * one before kept in $2F). */
static void probe_begin(Mm3Machine *m)
{
    R(0x10u) = 0u;
    R(ZPROBE_HI) = 0u;
    R(ZSAVED_F5) = R(zbank_data_2_undo);
    R(zbank_data_2_undo) = R(ZSTAGE);
    mm3_bankswitch(m);
}

/* LEB24: the bank put back. */
static void probe_end(Mm3Machine *m)
{
    R(zbank_data_2_undo) = R(ZSAVED_F5);
    mm3_bankswitch(m);
}

/* LEB30: a class-7 block already broken (Gemini Man's stages) reads as air.
 * On that path Y is left the bit row ($EB53 TAY): LEB8A, next, keeps it in
 * $07 (*y). */
static uint8_t broken(Mm3Machine *m, uint8_t a, uint8_t x, uint8_t *y)
{
    R(0x06u) = a;
    R(0x05u) = x;
    if (a == 0x70u && (R(ZSTAGE) == 0x02u || R(ZSTAGE) == 0x09u)) {
        uint8_t row, bit;
        R(0x07u) = (uint8_t)((R(0x13u) & 1u) << 5);
        row = (uint8_t)((R(ZBLOCK) >> 1) | R(0x07u));
        *y = row;
        bit = (uint8_t)(((R(ZBLOCK) << 2) & 4u) | R(0x03u));
        if (R(0x0110u + row) & RD(T_BREAK_MASK + bit)) { R(0x06u) = 0u; }
    }
    return R(0x06u);
}

/* LEB8A: a block the stage has taken away ($68) reads as air. */
static uint8_t removed(Mm3Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    uint8_t i;
    R(0x05u) = a;
    R(0x06u) = x;
    R(0x07u) = y;
    if (R(0x68u) == 0u) { return a; }
    i = RD(T_REMOVE_START + R(ZSTAGE));
    if ((i & 0x80u) || RD(T_REMOVE_LIST + i) != R(0xF9u)) {
        R(0x68u) = 0u;
        return a;
    }
    R(0x08u) = RD(T_REMOVE_LIST + 1u + i);
    do {
        if (R(ZBLOCK) == RD(T_REMOVE_LIST + 2u + i)) { return 0u; }
        ++i;
    } while ((int8_t)--R(0x08u) >= 0);
    return a;
}

/* One probe point's class, from the block at $00/$01 (tile $03). */
static uint8_t probe_class(Mm3Machine *m, uint8_t x)
{
    unsigned p = (unsigned)R(z00) | ((unsigned)R(z01) << 8);
    uint8_t t = RD(p + R(0x03u)), a, y = t;
    a = (uint8_t)(RD(0xBF00u + t) & 0xF0u);
    a = broken(m, a, x, &y);
    a = removed(m, a, x, y);
    R(ZPROBES + R(z02)) = a;
    if (a >= R(ZPROBE_HI)) { R(ZPROBE_HI) = a; }
    R(0x10u) |= a;
    return a;
}

/* Mega Man on spikes or in a death tile: the state to go to ($3D). */
static void harm_check(Mm3Machine *m, uint8_t x, int vertical)
{
    if (x != 0u || R(0x39u) != 0u || R(0x3Du) != 0u || R(0x30u) == 0x06u || R(0x30u) == 0x0Eu) { return; }
    if (vertical && R(ZPROBE_HI) == 0x30u) { R(0x3Du) = 0x06u; return; }
    if (R(ZPROBE_HI) == 0x50u) { R(0x3Du) = 0x0Eu; }
}

void mm3_probe_vertical(Mm3Machine *m, uint8_t x, uint8_t y)
{
    uint8_t off;
    unsigned s;
    R(ZPROBE_I) = RD(T_VPROBE_START + y);
    probe_begin(m);
    y = R(ZPROBE_I);
    R(z02) = RD(T_VPROBE_N + y);
    R(0x03u) = R(O_YSCR + x);
    off = RD(T_VPROBE_DY + y);
    s = (unsigned)off + R(O_Y + x);
    R(0x11u) = (uint8_t)s;
    if (((off & 0x80u) ? (s <= 0xFFu) : (s > 0xFFu || R(0x11u) >= 0xF0u)) || R(0x03u) != 0u) {
        int i;
        for (i = R(z02); i >= 0; --i) { R(ZPROBES + (unsigned)i) = 0u; }   /* off the screen */
        probe_end(m);
        return;
    }
    R(ZBLOCK) = (uint8_t)((R(0x11u) >> 2) & 0x38u);
    R(0x03u) = (uint8_t)((R(0x11u) >> 3) & 0x02u);
    R(0x04u) = 0u;
    off = RD(T_VPROBE_DX + y);
    if (off & 0x80u) { R(0x04u) = 0xFFu; }
    s = (unsigned)off + R(O_X + x);
    R(0x12u) = (uint8_t)s;
    R(0x13u) = (uint8_t)(R(O_XSCR + x) + R(0x04u) + (s >> 8));
    R(0x03u) |= (uint8_t)((R(0x12u) >> 4) & 1u);
    R(ZBLOCK) |= (uint8_t)(R(0x12u) >> 5);
    for (;;) {                                        /* @E94D: a screen */
        R(0x04u) = x;
        R(zbank_data_2_undo) = R(ZSTAGE);
        mm3_bankswitch(m);
        mm3_screen_block(m, R(0x13u));
        for (;;) {                                    /* @E95D: a 32x32 block */
            mm3_block_32(m);
            for (;;) {                                /* @E960: a probe */
                uint8_t half;
                probe_class(m, x);
                if ((int8_t)--R(z02) < 0) {
                    harm_check(m, x, 1);
                    probe_end(m);
                    return;
                }
                y = ++R(ZPROBE_I);
                half = (uint8_t)(R(0x12u) & 0x10u);
                R(0x04u) = half;
                R(0x12u) = (uint8_t)(R(0x12u) + RD(T_VPROBE_DX + y));
                if ((R(0x12u) & 0x10u) == half) { continue; }
                R(0x03u) ^= 1u;
                if (R(0x03u) & 1u) { continue; }
                break;
            }
            ++R(ZBLOCK);
            if ((R(ZBLOCK) & 7u) != 0u) { continue; }
            break;
        }
        ++R(0x13u);
        --R(ZBLOCK);
        R(ZBLOCK) &= 0x38u;
    }
}

void mm3_probe_horizontal(Mm3Machine *m, uint8_t x, uint8_t y)
{
    uint8_t off;
    unsigned s;
    R(ZPROBE_I) = RD(T_HPROBE_START + y);
    probe_begin(m);
    y = R(ZPROBE_I);
    R(z02) = RD(T_HPROBE_N + y);
    R(0x04u) = 0u;
    off = RD(T_HPROBE_DX + y);
    if (off & 0x80u) { R(0x04u) = 0xFFu; }
    s = (unsigned)off + R(O_X + x);
    R(0x12u) = (uint8_t)s;
    R(0x13u) = (uint8_t)(R(O_XSCR + x) + R(0x04u) + (s >> 8));
    R(0x03u) = (uint8_t)((R(0x12u) >> 4) & 1u);
    R(ZBLOCK) = (uint8_t)(R(0x12u) >> 5);
    if (R(O_YSCR + x) & 0x80u) {
        R(0x11u) = 0u;                                /* above the screen */
    } else if (R(O_YSCR + x) != 0u) {
        R(0x11u) = 0xEFu;                             /* below it */
    } else {
        off = RD(T_HPROBE_DY + y);
        s = (unsigned)R(O_Y + x) + off;
        R(0x11u) = (uint8_t)s;
        if (off & 0x80u) {
            if (s <= 0xFFu) { R(0x11u) = 0u; }
            else if (R(0x11u) >= 0xF0u) { R(0x11u) = 0xEFu; }
        } else if (s > 0xFFu || R(0x11u) >= 0xF0u) {
            R(0x11u) = 0xEFu;
        }
    }
    R(ZBLOCK) |= (uint8_t)((R(0x11u) >> 2) & 0x38u);
    R(0x03u) |= (uint8_t)((R(0x11u) >> 3) & 0x02u);
    R(0x04u) = x;
    R(zbank_data_2_undo) = R(ZSTAGE);
    mm3_bankswitch(m);
    mm3_screen_block(m, R(0x13u));
    mm3_block_32(m);                                  /* @EA8F */
    for (;;) {                                        /* @EA92 */
        uint8_t half;
        probe_class(m, x);
        if ((int8_t)--R(z02) < 0) { break; }
        y = ++R(ZPROBE_I);
        half = (uint8_t)(R(0x11u) & 0x10u);
        R(0x04u) = half;
        R(0x11u) = (uint8_t)(R(0x11u) + RD(T_HPROBE_DY + y));
        if ((R(0x11u) & 0x10u) == half) { continue; }
        R(0x03u) ^= 2u;
        if (R(0x03u) & 2u) { continue; }
        if ((uint8_t)(R(ZBLOCK) + 8u) < 0x40u) {      /* the next row of blocks down */
            R(ZBLOCK) = (uint8_t)(R(ZBLOCK) + 8u);
            mm3_block_32(m);
        }
    }
    harm_check(m, x, 0);                              /* @EAE9 */
    probe_end(m);
}

/* ---- pushed out of a tile ------------------------------------------------------ */

static void snap_left(Mm3Machine *m, uint8_t x)   /* LEDCB */
{
    unsigned s;
    R(0x12u) &= 0x0Fu;
    s = (unsigned)R(O_X + x) - R(0x12u);
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) - ((s >> 8) & 1u));
}

static void snap_right(Mm3Machine *m, uint8_t x)  /* LEDE3 */
{
    unsigned s = (unsigned)((R(0x12u) & 0x0Fu) ^ 0x0Fu) + R(O_X + x) + 1u;
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + (s >> 8));
}

static void snap_down(Mm3Machine *m, uint8_t x)   /* LEDF9 */
{
    uint8_t a = (uint8_t)(((R(0x11u) & 0x0Fu) ^ 0x0Fu) + R(O_Y + x) + 1u);
    R(O_Y + x) = a;
    if (a >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(a + 0x10u);
        ++R(O_YSCR + x);
    }
}

void mm3_snap_up(Mm3Machine *m, uint8_t x)        /* LEE13 */
{
    uint8_t keep = R(0x11u);
    unsigned s;
    R(0x11u) &= 0x0Fu;
    s = (unsigned)R(O_Y + x) - R(0x11u);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);
        --R(O_YSCR + x);
    }
    R(0x11u) = keep;
}

/* LF700: standing on a conveyor ($60) marks the sprite. */
static void surface(Mm3Machine *m, uint8_t x)
{
    if (R(0x10u) & 0x10u) { return; }
    R(O_SPRITE + x) &= 0xDFu;
    if (R(ZPROBE_HI) == 0x60u) { R(O_SPRITE + x) |= 0x20u; }
}

/* ---- speed -------------------------------------------------------------------------- */

void mm3_add_vx(Mm3Machine *m, uint8_t x)          /* LF71D */
{
    unsigned s = (unsigned)R(O_XSUB + x) + R(O_VXSUB + x);
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) + R(O_VX + x) + (s >> 8);
    R(O_X + x) = (uint8_t)s;
    if (s > 0xFFu) { ++R(O_XSCR + x); }
}

void mm3_sub_vx(Mm3Machine *m, uint8_t x)          /* LF73B */
{
    unsigned s = (unsigned)R(O_XSUB + x) - R(O_VXSUB + x);
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) - R(O_VX + x) - ((s >> 8) & 1u);
    R(O_X + x) = (uint8_t)s;
    if (s > 0xFFu) { --R(O_XSCR + x); }
}

void mm3_add_vy(Mm3Machine *m, uint8_t x)           /* LF759 */
{
    unsigned s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    uint8_t a;
    R(O_YSUB + x) = (uint8_t)s;
    a = (uint8_t)(R(O_Y + x) + R(O_VY + x) + (s >> 8));
    R(O_Y + x) = a;
    if (a >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(a + 0x10u);
        ++R(O_YSCR + x);
    }
}

void mm3_sub_vy(Mm3Machine *m, uint8_t x)           /* LF779 */
{
    unsigned s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) - R(O_VY + x) - ((s >> 8) & 1u);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);
        --R(O_YSCR + x);
    }
}

void mm3_fall_speed(Mm3Machine *m, uint8_t x)      /* LF81B */
{
    R(O_VYSUB + x) = (uint8_t)(x == 0u ? 0xC0u : 0xABu);
    R(O_VY + x) = 0xFFu;
}

/* ---- platform objects (Mega Man only) ------------------------------------------------- */

/* LFA53 / LFA6C: the distance to object y, x in $10, y in $11; the carry
 * set if Mega Man is right of / below it. */
static int dist_x(Mm3Machine *m, uint8_t y)
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + y);
    unsigned hi = (unsigned)R(O_XSCR) - R(O_XSCR + y) - ((lo >> 8) & 1u);
    uint8_t a = (uint8_t)lo;
    int c = hi <= 0xFFu;
    if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(0x10u) = mm3_wide_dist(m, a, ((long)R(O_XSCR) * 256L + R(O_X)) -
                                   ((long)R(O_XSCR + y) * 256L + R(O_X + y)));   /* (WIDE SPAWN: capped) */
    return c;
}

static int dist_y(Mm3Machine *m, uint8_t y)
{
    unsigned d = (unsigned)R(O_Y) - R(O_Y + y);
    uint8_t a = (uint8_t)d;
    int c = d <= 0xFFu;
    if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(0x11u) = a;
    return c;
}

/* LF97E: Mega Man (x) landing on a platform object: carry, $11 the depth. */
static int on_platform(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (!(R(O_SPRITE + x) & 0x80u)) { return 0; }
    R(z00) = y;
    R(z01) = 0x1Fu;
    for (y = 0x1Fu; y != 0u; y = --R(z01)) {
        uint8_t box;
        unsigned d;
        if (!(R(O_FLAGS + y) & 0x80u) || !(R(O_SPRITE + y) & 0x80u)) { continue; }
        if (R(O_SPRITE + y) & 0x04u) { continue; }
        if ((R(O_SPRITE + y) & 0x03u) == 0u) { continue; }
        if ((R(O_SPRITE + y) & 0x01u) && !(R(O_VY + x) & 0x80u)) { continue; }
        (void)dist_x(m, y);
        if (dist_y(m, y) && (R(O_SPRITE + y) & 0x01u)) { continue; }
        box = (uint8_t)(R(O_HIT + y) & 0x1Fu);
        if (R(0x10u) >= RD(T_BOX_W + box)) { continue; }
        d = (unsigned)RD(T_BOX_H + box) - R(0x11u);
        if (d > 0xFFu) { continue; }
        R(0x11u) = (uint8_t)d;
        if (R(0x11u) >= 8u) { R(0x11u) = 8u; }
        y = R(z01);
        if (R(O_ID + y) == 0x14u) {                   /* a moving platform carries him */
            R(0x36u) = R(O_DIR + y);
            R(0x37u) = R(O_VXSUB + y);
            R(0x38u) = R(O_VX + y);
        }
        R(0x5Du) = y;
        return 1;
    }
    return 0;
}

/* LFA00: Mega Man walking into a platform object's side: carry, $10 the depth. */
static int into_platform(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (!(R(O_SPRITE + x) & 0x80u)) { return 0; }
    R(z00) = y;
    R(z01) = 0x1Fu;
    for (y = 0x1Fu; y != 0u; y = --R(z01)) {
        uint8_t box;
        unsigned d;
        if (!(R(O_FLAGS + y) & 0x80u)) { continue; }
        if (R(O_SPRITE + y) & 0x04u) { continue; }
        if (!(R(O_SPRITE + y) & 0x02u)) { continue; }
        (void)dist_x(m, y);
        (void)dist_y(m, y);
        box = (uint8_t)(R(O_HIT + y) & 0x1Fu);
        if (R(0x11u) >= RD(T_BOX_H + box)) { continue; }
        d = (unsigned)RD(T_BOX_W + box) - R(0x10u);
        if (d > 0xFFu) { continue; }
        R(0x10u) = (uint8_t)d;
        if (R(0x10u) >= 8u) { R(0x10u) = 8u; }
        R(0x5Du) = box;                               /* STY $5D: the hitbox, as the ROM leaves it */
        return 1;
    }
    return 0;
}

/* $FAA2 / $FAD6: where the push left him against where he was ($02/$03). */
static Flags since_x(Mm3Machine *m, uint8_t x)
{
    Flags f;
    unsigned lo = (unsigned)R(z02) - R(O_X + x);
    unsigned hi = (unsigned)R(0x03u) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    f.z = (hi & 0xFFu) == 0u;
    f.c = hi <= 0xFFu;
    return f;
}

static Flags since_y(Mm3Machine *m, uint8_t x)
{
    Flags f;
    unsigned lo = (unsigned)R(z02) - R(O_Y + x);
    unsigned hi = (unsigned)R(0x03u) - R(O_YSCR + x) - ((lo >> 8) & 1u);
    f.z = (hi & 0xFFu) == 0u;
    f.c = hi <= 0xFFu;
    return f;
}

static Flags push_left(Mm3Machine *m, uint8_t x)   /* LFA7D */
{
    unsigned s = (unsigned)R(O_X + x) - R(0x10u);
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) - ((s >> 8) & 1u));
    return since_x(m, x);
}

static Flags push_right(Mm3Machine *m, uint8_t x)  /* LFA91 */
{
    unsigned s = (unsigned)R(O_X + x) + R(0x10u);
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + (s >> 8));
    return since_x(m, x);
}

static Flags push_up(Mm3Machine *m, uint8_t x)     /* LFAAE */
{
    unsigned s = (unsigned)R(O_Y + x) - R(0x11u);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) { --R(O_YSCR + x); }
    return since_y(m, x);
}

static Flags push_down(Mm3Machine *m, uint8_t x)   /* LFABF */
{
    unsigned s = (unsigned)R(O_Y + x) + R(0x11u);
    R(O_Y + x) = (uint8_t)s;
    if (s > 0xFFu) {
        ++R(O_YSCR + x);
    } else if (R(O_Y + x) >= 0xF0u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);
        ++R(O_YSCR + x);
    }
    return since_y(m, x);
}

/* ---- the moves ------------------------------------------------------------------------ */

/* The probe after a horizontal move: $F5B2 (snap back left) / $F5F4 (right). */
static int after_right(Mm3Machine *m, uint8_t x, uint8_t y)
{
    mm3_probe_horizontal(m, x, y);
    surface(m, x);
    if (R(0x10u) & 0x10u) { snap_left(m, x); return 1; }
    return 0;
}

static int after_left(Mm3Machine *m, uint8_t x, uint8_t y)
{
    mm3_probe_horizontal(m, x, y);
    surface(m, x);
    if (R(0x10u) & 0x10u) { snap_right(m, x); return 1; }
    return 0;
}

static int after_down(Mm3Machine *m, uint8_t x, uint8_t y)   /* $F630 */
{
    mm3_probe_vertical(m, x, y);
    surface(m, x);
    if (R(0x10u) & 0x10u) { mm3_snap_up(m, x); return 1; }
    return 0;
}

static int after_up(Mm3Machine *m, uint8_t x, uint8_t y)     /* $F66A */
{
    mm3_probe_vertical(m, x, y);
    surface(m, x);
    if (R(0x10u) & 0x10u) { snap_down(m, x); return 1; }
    return 0;
}

int mm3_move_right(Mm3Machine *m, uint8_t x, uint8_t y)
{
    R(O_SPRITE + x) |= 0x40u;
    if (x == 0u) { R(z02) = R(O_X); R(0x03u) = R(O_XSCR); }
    mm3_add_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_left(m, x);                    /* LF5AA */
        if (f.z || !f.c) { (void)after_right(m, x, y); }
        else             { (void)after_left(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return after_right(m, x, y);
}

/* LF588 / LF5CC: the same, the sprite's facing left as it is. */
int mm3_move_right_keep(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(z02) = R(O_X); R(0x03u) = R(O_XSCR); }
    mm3_add_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_left(m, x);
        if (f.z || !f.c) { (void)after_right(m, x, y); }
        else             { (void)after_left(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return after_right(m, x, y);
}

int mm3_move_left_keep(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(z02) = R(O_X); R(0x03u) = R(O_XSCR); }
    mm3_sub_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_right(m, x);
        if (f.c) { (void)after_left(m, x, y); }
        else     { (void)after_right(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return after_left(m, x, y);
}

int mm3_move_left(Mm3Machine *m, uint8_t x, uint8_t y)
{
    R(O_SPRITE + x) &= 0xBFu;
    if (x == 0u) { R(z02) = R(O_X); R(0x03u) = R(O_XSCR); }
    mm3_sub_vx(m, x);
    if (x == 0u && into_platform(m, x, y)) {
        Flags f = push_right(m, x);                   /* LF5EE */
        if (f.c) { (void)after_left(m, x, y); }
        else     { (void)after_right(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return after_left(m, x, y);
}

int mm3_move_down(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(z02) = R(O_Y); R(0x03u) = R(O_XSCR); }   /* sic: the x screen */
    mm3_add_vy(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_up(m, x);                      /* LF628 */
        if (f.z || !f.c) { (void)after_down(m, x, y); }
        else             { (void)after_up(m, x, (uint8_t)(y + 1u)); }
        return 1;
    }
    return after_down(m, x, y);
}

int mm3_move_up(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(z02) = R(O_Y); R(0x03u) = R(O_XSCR); }
    mm3_sub_vy(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_down(m, x);                    /* LF664 */
        if (f.c) { (void)after_up(m, x, y); }
        else     { (void)after_down(m, x, (uint8_t)(y - 1u)); }
        return 1;
    }
    return after_up(m, x, y);
}

/* The falling half ($F6AC): gravity, the floor; carry if landed. */
static int fall_probe(Mm3Machine *m, uint8_t x, uint8_t y)
{
    mm3_gravity(m, x);
    mm3_probe_vertical(m, x, y);
    surface(m, x);
    if ((x == 0u && R(ZPROBE_HI) == 0x40u) || (R(0x10u) & 0x10u)) {   /* $40: a ladder top */
        mm3_snap_up(m, x);
        mm3_fall_speed(m, x);
        return 1;
    }
    return 0;
}

/* The rising half ($F6E9): gravity, the ceiling; never carry. */
static void rise_probe(Mm3Machine *m, uint8_t x, uint8_t y)
{
    mm3_gravity(m, x);
    mm3_probe_vertical(m, x, y);
    surface(m, x);
    if (R(0x10u) & 0x10u) {
        snap_down(m, x);
        mm3_fall_speed(m, x);
    }
}

int mm3_move_vertical(Mm3Machine *m, uint8_t x, uint8_t y)
{
    if (x == 0u) { R(z02) = R(O_Y); R(0x03u) = R(O_XSCR); }
    if (R(O_VY + x) & 0x80u) {                        /* falling */
        mm3_move_y_down(m, x);
        if (x == 0u && on_platform(m, x, y)) {
            Flags f = push_up(m, x);                  /* LF6A4, then @F6C8 */
            if (f.z || !f.c) { (void)fall_probe(m, x, y); }
            else             { (void)after_up(m, x, (uint8_t)(y + 1u)); }
            mm3_fall_speed(m, x);
            return 1;
        }
        return fall_probe(m, x, y);
    }
    ++y;                                              /* rising: the head's probes */
    mm3_move_y_up(m, x);
    if (x == 0u && on_platform(m, x, y)) {
        Flags f = push_down(m, x);                    /* LF6E3, then @F6FB */
        if (f.c) { rise_probe(m, x, y); }
        else     { (void)after_down(m, x, (uint8_t)(y - 1u)); }
        mm3_fall_speed(m, x);
        return 0;
    }
    rise_probe(m, x, y);
    return 0;
}

/* ---- slots ------------------------------------------------------------------------------ */

void mm3_set_anim(Mm3Machine *m, uint8_t x, uint8_t anim)
{
    R(O_ANIM + x) = anim;
    R(O_FRAME + x) = 0u;
    R(O_TIMER + x) &= 0x80u;
}

void mm3_spawn_child(Mm3Machine *m, uint8_t x, uint8_t y, uint8_t anim)
{
    R(O_ANIM + y) = anim;
    R(O_FRAME + y) = 0u;
    R(O_YSCR + y) = 0u;
    R(O_SPRITE + y) = (uint8_t)((R(O_SPRITE + x) & 0x40u) | 0x90u);
    R(O_FLAGS + y) = 0x80u;
    R(O_TIMER + y) &= 0x80u;
}

int mm3_free_slot_x(Mm3Machine *m, uint8_t *x)
{
    uint8_t i;
    for (i = 0x1Fu; i != 0x0Fu; --i) {
        if (!(R(O_FLAGS + i) & 0x80u)) { *x = i; return 0; }
    }
    *x = 0x0Fu;
    return 1;
}

int mm3_free_slot_y(Mm3Machine *m, uint8_t *y)
{
    return mm3_free_slot_x(m, y);
}

int mm3_break_mark(Mm3Machine *m, uint8_t x)
{
    unsigned v;
    if ((R(zdraw_vertical_flag) | R(zscreen_update_flag)) != 0u) { return 1; }
    v = ((unsigned)0x08u << 8 | (R(O_Y + x) & 0xF0u)) << 2;
    R(0x0780u) = (uint8_t)(v >> 8);
    R(0x0781u) = (uint8_t)((uint8_t)v | ((R(O_X + x) & 0xF0u) >> 3));
    R(0x0786u) = (uint8_t)(R(0x0781u) | 0x20u);
    R(0x0782u) = 1u;
    R(0x0787u) = 1u;
    R(0x0785u) = R(0x0780u);
    R(0x0783u) = 0u;
    R(0x0784u) = 0u;
    R(0x0788u) = 0u;
    R(0x0789u) = 0u;
    R(0x078Au) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
    return 0;
}

/* ---- facing, distances, touches ---------------------------------------------------- */

void mm3_face(Mm3Machine *m, uint8_t x)                        /* LF869 */
{
    unsigned lo = (unsigned)R(O_X + x) - R(O_X);
    unsigned hi = (unsigned)R(O_XSCR + x) - R(O_XSCR) - ((lo >> 8) & 1u);
    R(O_DIR + x) = (hi > 0xFFu) ? 1u : 2u;            /* right of him: face left */
}

int mm3_face_sprite(Mm3Machine *m, uint8_t x)                  /* LF883 */
{
    uint8_t d = R(O_DIR + x);
    R(z00) = (uint8_t)((d & 1u) << 6);                /* ROR x3: bit 0 to bit 6 */
    R(O_SPRITE + x) = (uint8_t)((R(O_SPRITE + x) & 0xBFu) | R(z00));
    return (d >> 2) & 1;                              /* ... and bit 2 to the carry */
}

uint8_t mm3_dist_y(Mm3Machine *m, uint8_t x, int *c)          /* LF8B3 */
{
    unsigned d = (unsigned)R(O_Y) - R(O_Y + x);
    *c = d <= 0xFFu;                                  /* he is below (or level) */
    return *c ? (uint8_t)d : (uint8_t)(((uint8_t)d ^ 0xFFu) + 1u);
}

uint8_t mm3_dist_x(Mm3Machine *m, uint8_t x, int *c)          /* LF8C2 */
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + x);
    unsigned hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    *c = hi <= 0xFFu;                                 /* he is to the right */
    return mm3_wide_dist(m, *c ? (uint8_t)lo : (uint8_t)(((uint8_t)lo ^ 0xFFu) + 1u),
                         ((long)R(O_XSCR) * 256L + R(O_X)) -
                         ((long)R(O_XSCR + x) * 256L + R(O_X + x)));   /* (WIDE SPAWN: capped) */
}

#define T_TOUCH_H  0xFB3Bu       /* the hitboxes' half heights and widths against Mega Man */
#define T_TOUCH_W  0xFB5Bu
#define T_SHOT_H   0xFC03u       /* ... against his shots */
#define T_SHOT_W   0xFC23u

int mm3_player_touch(Mm3Machine *m, uint8_t x)                 /* LFAE2 */
{
    uint8_t y, a;
    unsigned lo, hi;
    if (R(0x30u) == 0x0Eu || R(0x30u) == 0x04u) { return 1; }
    if (!(R(O_SPRITE + x) & 0x80u) || (R(O_SPRITE + x) & 0x04u)) { return 1; }
    y = (uint8_t)(R(O_HIT + x) & 0x1Fu);
    R(z00) = RD(T_TOUCH_H + y);
    if (R(O_ANIM) == 0x10u) { R(z00) = (uint8_t)(R(z00) - 8u); }   /* sliding: lower */
    lo = (unsigned)R(O_X) - R(O_X + x);
    hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    a = mm3_wide_dist(m, a, ((long)R(O_XSCR) * 256L + R(O_X)) -
                            ((long)R(O_XSCR + x) * 256L + R(O_X + x)));   /* (WIDE SPAWN: capped) */
    if (a >= RD(T_TOUCH_W + y)) { return 1; }
    lo = (unsigned)R(O_Y) - R(O_Y + x);
    a = (uint8_t)lo;
    if (lo > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a >= R(z00);
}

static int shot_box(Mm3Machine *m, uint8_t x)                  /* LFBD2 */
{
    uint8_t y = (uint8_t)(R(O_HIT + x) & 0x1Fu), a;
    unsigned lo = (unsigned)R(z00) - R(O_X + x);
    unsigned hi = (unsigned)R(z01) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    a = mm3_wide_dist(m, a, ((long)R(z01) * 256L + R(z00)) -
                            ((long)R(O_XSCR + x) * 256L + R(O_X + x)));   /* (WIDE SPAWN: capped) */
    if (a >= RD(T_SHOT_W + y)) { return 1; }
    lo = (unsigned)R(z02) - R(O_Y + x);
    a = (uint8_t)lo;
    if (lo > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a >= RD(T_SHOT_H + y);
}

int mm3_shot_hit(Mm3Machine *m, uint8_t x)                     /* LFB7B */
{
    if (R(0x30u) == 0x0Eu || R(0x30u) == 0x04u) { return 1; }
    R(0x10u) = 3u;
    do {
        uint8_t y = R(0x10u), a;
        if ((R(O_FLAGS + y) & 0x80u) && (R(O_SPRITE + y) & 0x80u) && R(O_ID + y) != 0x0Fu) {
            a = R(O_ANIM + y);
            if (a != 0x13u && a != 0xD7u && a != 0xD8u && a != 0xD9u &&
                (R(O_SPRITE + x) & 0x80u) && !(R(O_SPRITE + x) & 0x04u)) {
                R(z00) = R(O_X + y);
                R(z01) = R(O_XSCR + y);
                R(z02) = R(O_Y + y);
                if (!shot_box(m, x)) { return 0; }
            }
        }
    } while (--R(0x10u) != 0u);
    return 1;
}

void mm3_divide(Mm3Machine *m)                                 /* LFCEB: $00 / $01 -> $02, rest $03 */
{
    int n;
    R(z02) = 0u;
    R(0x03u) = 0u;
    if ((R(z00) | R(z01)) == 0u) { return; }
    for (n = 0; n < 8; ++n) {
        unsigned c = R(z02) >> 7, c2;
        R(z02) = (uint8_t)(R(z02) << 1);
        c2 = R(z00) >> 7;
        R(z00) = (uint8_t)((R(z00) << 1) | c);
        R(0x03u) = (uint8_t)((R(0x03u) << 1) | c2);
        if (R(0x03u) >= R(z01)) {
            R(0x03u) = (uint8_t)(R(0x03u) - R(z01));
            ++R(z02);
        }
    }
}

/* LFD11: $00:$01 (the fraction, the whole) / $02:$03 -> $04:$05, a
 * speed. */
void mm3_divide16(Mm3Machine *m, uint8_t x)
{
    int n;
    R(0x06u) = 0u;
    R(0x07u) = 0u;
    if ((R(z00) | R(z01) | R(z02) | R(0x03u)) == 0u) {
        R(0x04u) = 0u;
        R(0x05u) = 0u;
        return;
    }
    R(0x09u) = x;
    for (n = 0; n < 16; ++n) {
        unsigned c = R(0x06u) >> 7, c2, c3, lo, hi;
        R(0x06u) = (uint8_t)(R(0x06u) << 1);
        c2 = R(z00) >> 7;
        R(z00) = (uint8_t)((R(z00) << 1) | c);
        c3 = R(z01) >> 7;
        R(z01) = (uint8_t)((R(z01) << 1) | c2);
        R(0x07u) = (uint8_t)((R(0x07u) << 1) | c3);
        lo = (unsigned)R(z01) - R(z02);
        hi = (unsigned)R(0x07u) - R(0x03u) - ((lo >> 8) & 1u);
        if (hi <= 0xFFu) {
            R(z01) = (uint8_t)lo;
            R(0x07u) = (uint8_t)hi;
            ++R(0x06u);
        }
    }
    R(0x04u) = R(0x06u);
    R(0x05u) = R(z00);
}

void mm3_aim(Mm3Machine *m, uint8_t x)                         /* LFC63 */
{
    int c;
    R(0x0Au) = mm3_dist_x(m, x, &c);
    R(0x0Cu) = c ? 1u : 2u;
    R(0x0Bu) = mm3_dist_y(m, x, &c);
    R(0x0Cu) |= c ? 4u : 8u;
    if (R(0x0Bu) < R(0x0Au)) {                        /* flatter than steep: x at the speed */
        R(O_VXSUB + x) = R(z02);
        R(O_VX + x) = R(0x03u);
        R(z01) = R(0x0Au);
        R(z00) = 0u;
        mm3_divide16(m, x);
        R(z02) = R(0x04u);
        R(0x03u) = R(0x05u);
        R(z01) = R(0x0Bu);
        R(z00) = 0u;
        mm3_divide16(m, x);
        R(O_VYSUB + x) = R(0x04u);
        R(O_VY + x) = R(0x05u);
    } else {
        R(O_VYSUB + x) = R(z02);
        R(O_VY + x) = R(0x03u);
        R(z01) = R(0x0Bu);
        R(z00) = 0u;
        mm3_divide16(m, x);
        R(z02) = R(0x04u);
        R(0x03u) = R(0x05u);
        R(z01) = R(0x0Au);
        R(z00) = 0u;
        mm3_divide16(m, x);
        R(O_VXSUB + x) = R(0x04u);
        R(O_VX + x) = R(0x05u);
    }
}
