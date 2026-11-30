/* mm3_enemies_hard.c -- Hard Man's stage's enemies, Proto Man, Hard Man
 * (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D and 7.  Labels
 * are MM3's addresses (tools/mm3_dis.py); `c` carries the 6502's carry into
 * an ADC where the ROM hands it one. */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- shared: turning toward him (LF954, LF8D9) ------------------------------------------ */

/* LF8D9: his direction from slot x, 0-15 by the table at $F934. */
uint8_t mm3e_heading(Mm3Machine *m, uint8_t x)
{
    uint8_t y = 0u, a;
    unsigned lo, hi;
    lo = (unsigned)R(O_Y) - R(O_Y + x);
    a = (uint8_t)lo;
    if (lo > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); y = 4u; }
    R(z00) = a;
    lo = (unsigned)R(O_X) - R(O_X + x);
    hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); y = (uint8_t)(y + 2u); }
    a = mm3_wide_dist(m, a, ((long)R(O_XSCR) * 256L + R(O_X)) -
                            ((long)R(O_XSCR + x) * 256L + R(O_X + x)));   /* (WIDE SPAWN: capped) */
    R(z01) = a;
    if (a < R(z00)) {                                 /* the larger to $01 */
        R(z01) = R(z00);
        R(z00) = a;
        ++y;
    }
    R(z02) = 0u;
    a = (uint8_t)(R(z01) >> 2);
    if (a < R(z00)) {
        ++R(z02);
        a = (uint8_t)(a << 1);
        if (a < R(z00)) { ++R(z02); }
    }
    return RD(0xF934u + (uint8_t)((y << 2) + R(z02)));
}

/* LF954: slot x's heading ($04A0, 0-15) a step toward him. */
static void turn_to(Mm3Machine *m, uint8_t x)
{
    uint8_t a;
    R(z00) = mm3e_heading(m, x);
    a = (uint8_t)(((uint8_t)((R(O_DIR + x) + 8u) & 0x0Fu) - R(z00)) & 0x0Fu);
    if (a == 8u) { return; }
    if (a > 8u) { --R(O_DIR + x); } else { ++R(O_DIR + x); }
    R(O_DIR + x) &= 0x0Fu;
}

/* The speeds applied, 16-bit signed in x and y (L1C_940E's move): gone off
 * the screen's height. */
static void drift(Mm3Machine *m, uint8_t x)
{
    unsigned s;
    uint8_t hi = (R(O_VX + x) & 0x80u) ? 0xFFu : 0u;
    s = (unsigned)R(O_XSUB + x) + R(O_VXSUB + x);
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) + R(O_VX + x) + (s >> 8);
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + hi + (s >> 8));
    hi = (R(O_VY + x) & 0x80u) ? 0xFFu : 0u;
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) + R(O_VY + x) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    R(z00) = hi;
    if ((uint8_t)(R(O_YSCR + x) + hi + (s >> 8)) != 0u) { R(O_FLAGS + x) = 0u; }
}

/* A child at slot x's side: y the free slot, the offsets at t (by its
 * facing), $00 = y (the ROM's scratch). */
static void beside(Mm3Machine *m, uint8_t x, uint8_t y, uint16_t t)
{
    uint8_t o = (uint8_t)(R(O_DIR + x) & 2u);
    unsigned s;
    R(O_DIR + y) = R(O_DIR + x);
    s = (unsigned)R(O_X + x) + RD(t + o);
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(t + 1u + o) + (s >> 8));
    R(O_X + y) = (uint8_t)s;
}

/* ---- routine $20 (L1C_9C56) ------------------------------------------------------------- */

static uint8_t pick_9d20(Mm3Machine *m, int c)       /* L1C_9D20 */
{
    uint8_t a = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    R(0xE4u) = a;
    return RD(0x9D2Du + (a & 3u));
}

static void routine_20(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t keep;
    int c2;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 4u;
        R(O_T0 + x) = pick_9d20(m, c);
        R(O_T1 + x) = 0x1Eu;
        ++R(O_FLAGS + x);
    }
    keep = R(O_Y + x);                                /* its body: 23 lines up */
    R(O_Y + x) = (uint8_t)(keep - 0x17u);
    R(O_HIT + x) = 0xC3u;
    c2 = mm3_weapon_hit_body(m, x);
    R(O_Y + x) = keep;
    if (R(O_HP + x) == 0u) { return; }
    R(O_HIT + x) = 0xACu;
    if (!(R(O_FLAGS + x) & 2u)) {
        int c3;
        if (--R(O_T0 + x) == 0u) { ++R(O_FLAGS + x); return; }
        (void)mm3_move_down(m, x, 0x2Au);
        if (R(O_DIR + x) & 1u) {
            if (!(R(0x42u) & 0x10u)) { goto turn; }
            c3 = mm3_move_right(m, x, 0x10u);
        } else {
            if (!(R(0x44u) & 0x10u)) { goto turn; }
            c3 = mm3_move_left(m, x, 0x11u);
        }
        if (!c3) { return; }
turn:
        R(O_DIR + x) ^= 3u;
        return;
    }
    if (--R(O_T1 + x) == 0u) {                        /* @9CD6 */
        R(O_T2 + x) = 2u;                             /* (A still flags & 2) */
        R(O_T3 + x) = 2u;
        R(O_T1 + x) = 0x1Eu;
        R(O_T0 + x) = pick_9d20(m, c2);
        --R(O_FLAGS + x);
        return;
    }
    if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return; }
    {
        uint8_t y = (uint8_t)((R(O_T3 + x) & 1u) << 1);
        unsigned s = (unsigned)R(O_X + x) + RD(0x9D1Cu + y);
        R(O_X + x) = (uint8_t)s;
        R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + RD(0x9D1Du + y) + (s >> 8));
    }
    R(O_T2 + x) = 2u;
    ++R(O_T3 + x);
}

/* ---- routine $2C (L1D_AEC3) ------------------------------------------------------------- */

static void routine_2c(Mm3Machine *m, uint8_t x)
{
    uint8_t s;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_VYSUB + x) = 0x3Cu;
        R(O_VY + x) = 0x09u;
        R(O_T0 + x) = 0x1Eu;
        (void)mm3_face_sprite(m, x);
    }
    s = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);
    if (s == 3u) {                                    /* @AFA5 */
        if (R(O_ANIM + x) != 0x44u) {
            mm3_set_anim(m, x, 0x45u);
            (void)mm3_move_vertical(m, x, 0x15u);
            if (!(R(0x10u) & 0x10u)) { return; }
            mm3_set_anim(m, x, 0x44u);
            R(O_T3 + x) = 0x5Au;
        }
        if (--R(O_T3 + x) != 0u) { return; }
        --R(O_FLAGS + x);
        mm3_fall_speed(m, x);
        mm3_set_anim(m, x, 0x45u);
        return;
    }
    if (s != 2u) {                                    /* @AEEF */
        if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
        if (R(O_ANIM + x) != 0x44u && R(O_T1 + x) == 0u) {
            mm3_set_anim(m, x, 0x45u);
            (void)mm3_move_vertical(m, x, 0x15u);
            if (R(0x10u) & 0x10u) { mm3_set_anim(m, x, 0x44u); }
            return;
        }
        if (R(O_ANIM + x) != 0x45u) {                 /* @AF1A */
            if (mm3_dist_x(m, x, &c) >= 0x28u) { return; }
            mm3_set_anim(m, x, 0x45u);
            ++R(O_T1 + x);
        }
        if (!mm3_move_vertical(m, x, 0x15u)) { return; }
        mm3_set_anim(m, x, 0x43u);
        ++R(O_FLAGS + x);
    }
    if (R(O_T2 + x) == 0u && R(O_HP + x) == 4u) {    /* @AF3F */
        ++R(O_FLAGS + x);
        R(O_VYSUB + x) = 0x3Cu;
        R(O_VY + x) = 0x09u;
        ++R(O_T2 + x);
        return;
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x16u); } else { (void)mm3_move_left(m, x, 0x17u); }
    if (R(O_ANIM + x) == 0x43u) {                     /* @AF9B */
        mm3_set_anim(m, x, 0x46u);
        return;
    }
    if (!mm3_move_vertical(m, x, 0x15u)) { return; }
    R(O_VYSUB + x) = 0xBBu;
    R(O_VY + x) = 0x06u;
    mm3_set_anim(m, x, 0x43u);
    R(O_FRAME + x) = 1u;
    R(O_TIMER + x) = 0u;
    mm3_face(m, x);
}

/* ---- routine $2E (L1D_AD09), its bomb $2F (L1D_AE28), the burst $3A (L1D_A960) and the
 * pieces $3B (L1C_92B6) -------------------------------------------------------------------- */

static void drop_bomb(Mm3Machine *m, uint8_t x)      /* @ADD9 */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z01) = y;
    beside(m, x, y, 0xA731u);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x18u);
    mm3_spawn_child(m, x, y, 0x35u);
    R(O_ID + y) = 0x2Fu;
    R(O_HIT + y) = 0xCFu;
    R(O_HP + y) = 0x01u;
    R(O_VYSUB + y) = 0x50u;
    R(O_VY + y) = 0x04u;
}

static void routine_2e(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        uint8_t o;
        unsigned s;
        if (mm3_dist_x(m, x, &c) >= 0x28u) { return; }
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x1Eu;
        R(O_T2 + x) = 0x30u;
        R(O_SPRITE + x) ^= 0x04u;
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0xADD5u + o);
        R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + RD(0xADD6u + o) + (s >> 8));
        R(O_X + x) = (uint8_t)s;
        mm3_face(m, x);
        return;
    }
    if (!(R(O_FLAGS + x) & 2u)) {                     /* flying across */
        (void)mm3_face_sprite(m, x);
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        if (R(O_T1 + x) != 0u) { return; }
        if (mm3_dist_x(m, x, &c) < 0x50u) { return; }
        ++R(O_FLAGS + x);
        ++R(O_T1 + x);
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0x00u;
        if (R(O_DIR + x) & 1u) { R(O_SPRITE + x) &= 0xBFu; } else { R(O_SPRITE + x) |= 0x40u; }
        return;
    }
    if (--R(O_T2 + x) == 0u) {                        /* @AD9A: turned back, a bomb */
        --R(O_FLAGS + x);
        R(O_DIR + x) ^= 3u;
        mm3_set_anim(m, x, 0x3Au);
        drop_bomb(m, x);
        return;
    }
    if (R(O_DIR + x) & 1u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (--R(O_T0 + x) != 0u) { return; }
    R(O_T0 + x) = 0x3Cu;
    R(O_DIR + x) ^= 3u;
}

static void routine_2f(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if (!mm3_move_down(m, x, 8u)) { return; }
    mm3_set_anim(m, x, 0x71u);
    R(O_T0 + x) = 0u;
    R(O_ID + x) = 0x3Au;
    R(z01) = 0u;
    do {
        uint8_t o;
        unsigned s;
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        o = (uint8_t)(R(z01) << 1);
        s = (unsigned)R(O_X + x) + RD(0xAEB4u + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0xAEB5u + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + RD(0xAEBEu + R(z01)));
        mm3_spawn_child(m, x, y, 0x41u);
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 0u;
        R(O_HIT + y) = 0xC0u;
        R(O_HP + y) = 0x01u;
        R(O_ID + y) = 0x3Bu;
        R(O_T0 + y) = 0x08u;
        R(O_T1 + y) = 0x08u;
        R(O_T2 + y) = 0x10u;
        R(O_VYSUB + y) = 0x33u;
        R(O_VY + y) = 0x01u;
        ++R(z01);
    } while (R(z01) < 5u);
}

void mm3e_burst(Mm3Machine *m, uint8_t x)            /* L1D_A960, routine $3A */
{
    uint8_t i, y;
    if (R(O_TIMER + x) != 2u || R(O_T0 + x) == 8u) { return; }
    R(z00) = x;
    R(z02) = R(O_X + x);
    R(0x03u) = R(O_XSCR + x);
    R(0x04u) = R(O_Y + x);
    R(0x10u) = R(O_ANIM + x);
    R(0x11u) = R(O_ID + x);
    i = R(O_T0 + x);
    for (;;) {
        uint8_t a;
        unsigned s;
        if (mm3_free_slot_y(m, &y)) { break; }
        mm3_spawn_child(m, i, y, R(0x10u));           /* (X is the piece's index here) */
        if (R(0x11u) == 0x56u || R(0x11u) == 0x48u) {
            R(O_HIT + y) = 0x80u;
            R(O_ID + y) = 0x54u;
        } else if (R(0x11u) == 0x39u) {
            R(O_HIT + y) = 0x80u;
            R(O_ID + y) = 0x55u;
        } else {
            R(O_HIT + y) = 0u;
            R(O_ID + y) = 0u;
        }
        R(z01) = 0u;
        a = RD(0xA9FAu + i);
        if (a & 0x80u) { R(z01) = 0xFFu; }
        s = (unsigned)a + R(z02);
        R(O_X + y) = (uint8_t)s;
        R(O_XSCR + y) = (uint8_t)(R(0x03u) + R(z01) + (s >> 8));
        R(O_Y + y) = (uint8_t)(R(0x04u) + RD(0xAA02u + i));
        x = R(z00);
        i = ++R(O_T0 + x);
        if (!(i & 1u)) { break; }
    }
}

static void routine_3b(Mm3Machine *m, uint8_t x)     /* L1C_92B6: a piece, homing */
{
    if (R(O_T0 + x) == 0u) {
        uint8_t y;
        turn_to(m, x);
        y = (uint8_t)(R(O_DIR + x) + R(O_T2 + x));
        R(O_VYSUB + x) = RD(0x9349u + y);
        R(O_VY + x) = RD(0x9369u + y);
        R(O_VXSUB + x) = RD(0x9389u + y);
        R(O_VX + x) = RD(0x93A9u + y);
        R(O_ANIM + x) = RD(0x93C9u + y);
        R(O_SPRITE + x) = (uint8_t)((R(O_SPRITE + x) & 0xBFu) | RD(0x93E9u + y));
        R(O_T0 + x) = R(O_T1 + x);
    }
    --R(O_T0 + x);
    drift(m, x);
}

/* ---- routine $32 (L1D_AFD7) ------------------------------------------------------------- */

static void routine_32(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 2u;
        if (mm3_dist_y(m, x, &c) >= 0x18u) { return; }
        if (mm3_dist_x(m, x, &c) >= 0x18u) { return; }
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x21u;
        R(O_T1 + x) = 0x06u;
        R(O_T2 + x) = R(O_Y + x);
        R(O_T3 + x) = 0x10u;
        return;
    }
    if (R(O_SPRITE + x) & 0x04u) {
        if (--R(O_T0 + x) != 0u) { return; }
        R(O_SPRITE + x) ^= 0x04u;
        R(O_HIT + x) = 0xA3u;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 3u);
        if (--R(O_T1 + x) != 0u) { return; }
        ++R(O_FLAGS + x);
        (void)mm3_sfx_queue(m, 0x22u, x);
        return;
    }
    R(O_FRAME + x) = 1u;
    R(O_TIMER + x) = 0u;
    mm3_add_vy(m, x);
    if (--R(O_T3 + x) != 0u) { return; }
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
    R(O_Y + x) = R(O_T2 + x);
    R(O_SPRITE + x) |= 0x94u;
    R(O_FLAGS + x) = 0x80u;
    R(O_HIT + x) = 0x83u;
}

/* ---- Proto Man (routines $52/$53: L1C_9FF7 over into bank $1D $A002) ---------------------- *
 * Two of his animation picks read their table by Y where the ROM did TYA over the index it
 * had just loaded: Y is then the dispatch's (his id), the landing's (id - $52), or the
 * movement library's (0). */

void mm3e_proto_whistle(Mm3Machine *m, uint8_t x)    /* L1D_A249 */
{
    if (R(O_T3 + x) != 0u) { return; }
    if (R(0x30u) == 0u) {
        if (R(0x05C0u) == 0x13u) { return; }
        R(0x30u) = 0x0Fu;
    }
    if (R(zmusic_queue) != 0x11u) {
        mm3_music_queue(m, 0x11u, x);
        R(O_T0 + x) = 0xB4u;
    }
    if (--R(O_T0 + x) != 0u) { return; }
    R(0x30u) = 0u;
    ++R(O_T3 + x);
    R(O_SPRITE + x) &= 0xFBu;
    mm3_music_queue(m, (R(O_ID + x) == 0x53u) ? 0x0Cu : (uint8_t)(R(0x22u) + 1u), x);
}

static void proto_shoot(Mm3Machine *m, uint8_t x)    /* L1D_A293: a shot, id $1B */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    beside(m, x, y, 0xA2E8u);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 4u;
    mm3_spawn_child(m, x, y, (R(O_ID + x) & 1u) ? 0x73u : 0x18u);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0x1Bu;
}

static int proto_edge(Mm3Machine *m, uint8_t x)      /* the screen's sides: turn */
{
    if (R(O_DIR + x) & 1u) { return R(O_X + x) >= 0xD6u; }
    return R(O_X + x) < 0x2Au;
}

/* L1D_A1A2: after the teleport's frames, up and off the screen: then gone
 * -- the stage's blocks cleared ($68) or, $53, Mega Man freed. */
void mm3e_proto_rise(Mm3Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 0u) { return; }
    {
        unsigned s;
        R(O_TIMER + x) = 0u;
        s = (unsigned)R(O_VYSUB + x) + R(0x99u);
        R(O_VYSUB + x) = (uint8_t)s;
        R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
        if (R(O_VY + x) == 0x0Cu) { R(O_VYSUB + x) = 0u; }
    }
    mm3_sub_vy(m, x);
    if (R(O_YSCR + x) == 0u) { return; }
    R(O_FLAGS + x) = 0u;
    if (R(O_ID + x) == 0x53u) { R(0x30u) = 0x13u; return; }
    R(0x68u) = 0x80u;
}

static void proto_leave(Mm3Machine *m, uint8_t x)    /* @A180: beaten, he teleports away */
{
    if (R(O_ANIM + x) != 0x99u) {
        R(O_HIT + x) = 0u;
        if (!mm3_move_vertical(m, x, 0u)) { return; }
        mm3_set_anim(m, x, 0x99u);
        ++R(O_FRAME + x);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
    }
    mm3e_proto_rise(m, x);
}

void mm3e_proto_man(Mm3Machine *m, uint8_t x)
{
    uint8_t y = R(O_ID + x);                          /* the dispatch's LDY $0320,X */
    int c;
    mm3e_proto_whistle(m, x);
    if (R(O_T3 + x) == 0u) { return; }
    if (R(O_HP + x) == 0u) { proto_leave(m, x); return; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* @A007: he drops in */
        R(O_TIMER + x) = 0u;
        if (R(O_Y + x) < 0x90u) { mm3_object_move_y(m, x); return; }
        if (!mm3_move_vertical(m, x, 0u)) { y = 0u; goto roam; }
        y = (uint8_t)(R(O_ID + x) - 0x52u);
        R(O_T0 + x) = RD(0xA176u + y);
        ++R(O_FLAGS + x);
    }
    if (R(O_ANIM + x) == 0x99u) {                     /* @A032: the landing's pose, done */
        if (R(O_FRAME + x) != 4u) { y = 0u; goto roam; }
        mm3_set_anim(m, x, RD(0xA178u + y));          /* (TYA) */
    }
    if (!(R(O_FLAGS + x) & 2u)) {                     /* @A04A */
        if (mm3_dist_x(m, x, &c) < 0x60u) { ++R(O_FLAGS + x); return; }
        y = 0u;
        goto roam;
    } else {
        if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return; }   /* @A0D3: in the fight */
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0u); } else { (void)mm3_move_left(m, x, 1u); }
        if (proto_edge(m, x)) { R(O_DIR + x) ^= 3u; }
        if (!mm3_move_vertical(m, x, 0u)) {
            if (R(O_VY + x) & 0x80u) {                /* @A13E */
                mm3_set_anim(m, x, RD(0xA17Au + R(O_T0 + x)));
                return;
            }
            {
                uint8_t a = RD(0xA17Eu);              /* (TYA: Y = 0) */
                if (a != R(O_ANIM + x)) { mm3_set_anim(m, x, a); }
            }
            if (R(O_FRAME + x) != 1u) { return; }
            proto_shoot(m, x);
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 0u;
            return;
        }
        R(O_T2 + x) = 4u;
        mm3_set_anim(m, x, RD(0xA17Cu + R(O_T0 + x)));
        R(O_VYSUB + x) = 0xA8u;
        R(O_VY + x) = 0x05u;
        if (mm3_dist_x(m, x, &c) >= 0x60u) {
            --R(O_FLAGS + x);
            mm3_fall_speed(m, x);
        }
        return;
    }
roam:                                                 /* @A05F: walking, a hop at a wall */
    (void)y;
    R(0x0Fu) = (uint8_t)((R(0x0Fu) << 1) | (unsigned)mm3_move_vertical(m, x, 0u));
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0u); } else { (void)mm3_move_left(m, x, 1u); }
    if (!(R(0x0Fu) & 1u)) { return; }
    if (proto_edge(m, x)) { R(O_DIR + x) ^= 3u; return; }
    if (R(0x10u) & 0x10u) {
        mm3_set_anim(m, x, RD(0xA17Au));              /* (TYA: Y = 0) */
        R(O_VYSUB + x) = 0xA8u;
        R(O_VY + x) = 0x05u;
        return;
    }
    {
        uint8_t a = RD(0xA17Cu + R(O_T0 + x));
        if (a != R(O_ANIM + x)) { mm3_set_anim(m, x, a); }
    }
}

/* ---- Hard Man (routine $D0, bank 7 L07_A019) and his fists ($D1, L07_A277) --------------- */

static void hard_aim(Mm3Machine *m, uint8_t x)       /* L07_A308 */
{
    R(z02) = 0x4Cu;
    R(0x03u) = 0x03u;
    mm3_aim(m, x);
    R(O_DIR + x) = R(0x0Cu);
}

static void hard_fist(Mm3Machine *m, uint8_t x)      /* L07_A22E */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    beside(m, x, y, 0xA273u);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 6u);
    R(O_HP + y) = 0u;
    mm3_spawn_child(m, x, y, 0x2Du);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0xD1u;
}

static void hard_jump_speed(Mm3Machine *m, uint8_t x)   /* L07_A1FF: farther, faster */
{
    int c;
    uint8_t d = mm3_dist_x(m, x, &c), y;
    for (y = 6u; y != 0u; --y) {
        if (d < RD(0xA219u + y)) { break; }
    }
    R(O_VXSUB + x) = RD(0xA220u + y);
    R(O_VX + x) = RD(0xA227u + y);
}

static void hard_landed(Mm3Machine *m, uint8_t x)    /* the slam: Mega Man stunned */
{
    mm3_set_anim(m, x, 0x30u);
    R(O_FRAME + x) = 4u;
    R(O_TIMER + x) = 0u;
    ++R(O_FLAGS + x);
    if (R(0x30u) != 0x0Eu && R(0x30u) != 0x0Fu) { R(0x30u) = 0x0Fu; }
}

static void hard_man(Mm3Machine *m, uint8_t x)
{
    int c;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* A036 */
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        R(O_T2 + x) = 0u;
        R(O_T3 + x) = 0x3Du;
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        return;
    case 1:                                           /* A052: the fists */
        (void)mm3e_face_turn(m, x);
        if (R(O_T0 + x) == 0u) {
            if (R(O_FRAME + x) != 5u) { goto thrown; }
            hard_fist(m, x);
            ++R(O_T0 + x);
        }
        if (R(O_T1 + x) == 0u && R(O_FRAME + x) == 8u) {
            hard_fist(m, x);
            ++R(O_T1 + x);
        }
thrown:
        if (R(O_FRAME + x) != 0x0Bu) { return; }
        mm3_set_anim(m, x, 0x2Fu);
        R(O_T0 + x) = 0u;
        hard_jump_speed(m, x);
        R(O_VYSUB + x) = 0x68u;
        R(O_VY + x) = 0x08u;
        ++R(O_FLAGS + x);
        R(O_T1 + x) = 0x1Eu;
        return;
    case 2:                                           /* A0B2: the jump at him */
        if (R(O_T1 + x) != 0u) {
            --R(O_T1 + x);
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 1u;
            return;
        }
        if (R(O_T0 + x) != 0u) {                      /* @A128: dropping */
            if (R(O_FRAME + x) != 3u) { return; }
            R(O_FRAME + x) = 3u;
            R(O_TIMER + x) = 0u;
            (void)mm3_sfx_queue(m, 0x30u, x);
            if (mm3_move_down(m, x, 0x26u)) { hard_landed(m, x); }
            return;
        }
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x22u); } else { (void)mm3_move_left(m, x, 0x23u); }
        if (mm3_move_vertical(m, x, 0x26u)) { hard_landed(m, x); return; }
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        if (mm3_dist_x(m, x, &c) >= 8u) { return; }
        mm3_set_anim(m, x, 0x30u);
        ++R(O_T0 + x);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 5u;
        return;
    case 3:                                           /* A166: the screen shakes */
        if (R(O_T3 + x) != 0u && --R(O_T3 + x) != 0u) {
            R(O_HIT + x) = 0xCAu;
            R(O_FRAME + x) = 4u;
            R(O_TIMER + x) = 0u;
            R(O_VYSUB + x) = 0x9Eu;
            R(O_VY + x) = 0x04u;
            if (R(O_T3 + x) & 1u) { R(zscreen_ycoord) = (uint8_t)(R(zscreen_ycoord) - 2u); }
            else { R(zscreen_ycoord) = (uint8_t)(R(zscreen_ycoord) + 2u); }
            return;
        }
        if (mm3_move_vertical(m, x, 0x26u)) {
            if (R(0x30u) != 0x0Eu) { R(0x30u) = 1u; }
            ++R(O_FLAGS + x);
            R(O_T2 + x) = 0x10u;
            return;
        }
        R(O_HIT + x) = 0xD0u;
        if (R(O_FRAME + x) == 4u) {
            R(O_TIMER + x) = 0u;
            ++R(O_FRAME + x);
        }
        return;
    case 4:                                           /* A1CF */
        if (--R(O_T2 + x) != 0u) {
            mm3_set_anim(m, x, 0x2Fu);
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 1u;
            return;
        }
        R(O_FLAGS + x) = 0xC1u;
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        R(O_T2 + x) = 0u;
        R(O_T3 + x) = 0x3Du;
        mm3_set_anim(m, x, 0x2Cu);
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

static void hard_fist_fly(Mm3Machine *m, uint8_t x)  /* L07_A277 */
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        R(O_T2 + x) = 0x0Cu;
        hard_aim(m, x);
        ++R(O_FLAGS + x);
    }
    if (R(O_FLAGS + x) & 2u) {                        /* @A2EE: turned, aimed again */
        if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
        mm3_set_anim(m, x, 0x2Du);
        hard_aim(m, x);
        --R(O_FLAGS + x);
        return;
    }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; return; }
    (void)mm3_face_sprite(m, x);
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (R(O_T0 + x) == 0u) {
        if (mm3_dist_x(m, x, &c) < 0x0Cu) { ++R(O_T0 + x); }
        return;
    }
    if (R(O_T1 + x) != 0u) { return; }
    if (--R(O_T2 + x) != 0u) { return; }
    R(O_T2 + x) = 0x0Cu;
    ++R(O_T1 + x);
    mm3_set_anim(m, x, 0x2Eu);
    ++R(O_FLAGS + x);
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_hard(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x20: routine_20(m, x, c); return 1;
    case 0x2C: routine_2c(m, x); return 1;
    case 0x2E: routine_2e(m, x); return 1;
    case 0x2F: routine_2f(m, x); return 1;
    case 0x32: routine_32(m, x); return 1;
    case 0x19: case 0x39: case 0x3A: case 0x48:
    case 0x56: mm3e_burst(m, x); return 1;    /* ($56: Gemini Man's rising bubble $29/$45 at a ceiling, L1D_A735) */
    case 0x3B: case 0x75: routine_3b(m, x); return 1;
    case 0x52: case 0x53: mm3e_proto_man(m, x); return 1;
    case 0xD0: hard_man(m, x); return 1;
    case 0xD1: hard_fist_fly(m, x); return 1;
    default: return 0;
    }
}
