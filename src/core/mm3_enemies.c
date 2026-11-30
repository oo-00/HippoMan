/* mm3_enemies.c -- Mega Man 3's enemies, items and the spawner.  See
 * mm3_enemies.h; labels are MM3's addresses (tools/mm3_dis.py).  Where a
 * routine hands the 6502's carry from one call to the next ADC, it is
 * carried here as `c`. */
#include "core/mm3_enemies.h"

#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"


/* ---- the spawner (bank $1A $9C00) ------------------------------------------------------ */

/* The stage's object list, bank = the stage, from $AB00 (index 1 on). */
#define T_SPAWN_SCR   0xAB00u
#define T_SPAWN_X     0xAC00u
#define T_SPAWN_Y     0xAD00u
#define T_SPAWN_TYPE  0xAE00u
/* The types, bank 0. */
#define T_TYPE_SPRITE 0xA000u
#define T_TYPE_ID     0xA100u
#define T_TYPE_HITS   0xA200u
#define T_TYPE_ANIM   0xA300u
#define T_TYPE_HP     0xA400u
#define T_TYPE_SPEED  0xA500u
#define T_SPEED_SUB   0xA600u
#define T_SPEED       0xA700u

/* L1A_9C80: entry y of the list into a free slot -- unless it is out
 * already, or was taken for good ($0150 bits). */
static void spawn_one(Mm3Machine *m, uint8_t y)
{
    uint8_t x, t;
    for (x = 0x1Fu; x != 0x0Fu; --x) {
        if (R(O_SPAWN + x) == y) { return; }
    }
    if (mm3_free_slot_x(m, &x)) { return; }
    R(O_SPAWN + x) = y;
    R(0x04u) = RD(T_BEATEN_BITS + (y & 7u));
    if (R(0x0150u + (y >> 3)) & R(0x04u)) { return; }
    R(O_XSCR + x) = RD(T_SPAWN_SCR + y);
    R(O_X + x) = RD(T_SPAWN_X + y);
    R(O_Y + x) = RD(T_SPAWN_Y + y);
    t = RD(T_SPAWN_TYPE + y);
    R(0x05u) = x;
    R(zbank_data_2_undo) = 0u;
    mm3_bankswitch(m);
    R(O_FLAGS + x) = 0x80u;
    R(O_SPRITE + x) = RD(T_TYPE_SPRITE + t);
    R(O_ID + x) = RD(T_TYPE_ID + t);
    R(O_HIT + x) = RD(T_TYPE_HITS + t);
    mm3_set_anim(m, x, RD(T_TYPE_ANIM + t));
    mm3_face(m, x);
    R(O_HP + x) = RD(T_TYPE_HP + t);
    t = RD(T_TYPE_SPEED + t);
    R(O_VXSUB + x) = RD(T_SPEED_SUB + t);
    R(O_VX + x) = RD(T_SPEED + t);
    mm3_fall_speed(m, x);
    R(O_YSCR + x) = 0u;
    R(O_XSUB + x) = 0u;
    R(O_YSUB + x) = 0u;
    R(O_T0 + x) = 0u;
    R(O_T1 + x) = 0u;
    R(O_T2 + x) = 0u;
    R(O_T3 + x) = 0u;
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
}

/* Is the list's entry y ($AB00/$AC00: screen, x) at or left of hi:lo? */
static int at_or_before(Mm3Machine *m, uint16_t base, uint8_t y, uint8_t hi, uint8_t lo)
{
    uint8_t s = RD(base + y);
    if (s != hi) { return s < hi; }
    return RD(base + 0x100u + y) <= lo;
}

void mm3_spawn(Mm3Machine *m)
{
    unsigned r = (unsigned)R(zscreen_xcoord_undo) + 0xFFu;
    uint8_t y;
    R(z00) = R(zscreen_xcoord_undo);
    R(z02) = (uint8_t)r;
    R(z01) = R(0xF9u);
    R(0x03u) = (uint8_t)(R(0xF9u) + (r >> 8));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: the view's edges (16-bit, the room's) */
        long cam = (long)R(0xF9u) * 256L + R(zscreen_xcoord_undo), lo, hi, l, rr;
        mm3_wide_window(m, &lo, &hi);
        l  = cam + lo;
        rr = cam + hi - 1L;
        if (l < 0L) { l = 0L; }
        if (rr > 0xFFFFL) { rr = 0xFFFFL; }
        R(z00) = (uint8_t)l;
        R(z01) = (uint8_t)(l >> 8);
        R(z02) = (uint8_t)rr;
        R(0x03u) = (uint8_t)(rr >> 8);
    }
    if (R(0x2Eu) & 1u) {                              /* @9C4F: moving right */
        while (at_or_before(m, T_SPAWN_SCR, R(0x9Eu), R(0x03u), R(z02))) {
            spawn_one(m, R(0x9Eu));
            if (++R(0x9Eu) == 0u) { break; }
        }
        y = R(0x9Fu);
        while (at_or_before(m, T_SPAWN_SCR, y, R(z01), R(z00))) {
            if (++y == 0u) { break; }
        }
        R(0x9Fu) = y;
        return;
    }
    while ((y = R(0x9Fu)) != 0u) {                    /* moving left: the left edge's entries */
        uint8_t s = RD(0xAAFFu + y);
        if (s < R(z01) || (s == R(z01) && RD(0xABFFu + y) < R(z00))) { break; }
        spawn_one(m, (uint8_t)(y - 1u));
        if (--R(0x9Fu) == 0u) { break; }
    }
    y = R(0x9Eu);
    while (y != 0u) {
        uint8_t s = RD(0xAAFFu + y);
        if (s < R(0x03u) || (s == R(0x03u) && RD(0xABFFu + y) < R(z02))) { break; }
        --y;
    }
    R(0x9Eu) = y;
}

/* ---- shared ------------------------------------------------------------------------------ */

/* L05_A7BE / L1C_8888: Gemini Man's laser, the player's: straight while
 * $0500 runs (its start held back by the table, by slot); then off the
 * walls and floors.  anim: going down, up. */
void mm3e_laser(Mm3Machine *m, uint8_t x, uint16_t table, uint8_t down, uint8_t up)
{
    int c;
    uint8_t d;
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
        if (R(O_T0 + x) >= RD(table + x)) { return; }
    }
    if (R(O_DIR + x) & 1u) {
        if (R(O_T0 + x) == 0u) { R(O_SPRITE + x) |= 0x40u; mm3_add_vx(m, x); goto vert; }
        c = mm3_move_right(m, x, 0x1Eu);
    } else {
        if (R(O_T0 + x) == 0u) { R(O_SPRITE + x) &= 0xBFu; mm3_sub_vx(m, x); goto vert; }
        c = mm3_move_left(m, x, 0x1Fu);
    }
    if (c) {                                          /* @A80C: a wall */
        R(O_VYSUB + x) = 0u;
        R(O_VXSUB + x) = 0u;
        R(O_VY + x) = 3u;
        R(O_VX + x) = 3u;
        R(O_DIR + x) ^= 3u;
        if (R(O_DIR + x) & 0x0Cu) { return; }
        R(O_DIR + x) |= 8u;
        return;
    }
vert:
    d = (uint8_t)(R(O_DIR + x) & 0x0Cu);
    if (d == 0u) { return; }
    if (d & 4u) {
        if (R(O_T0 + x) == 0u) { R(O_ANIM + x) = down; mm3_add_vy(m, x); return; }
        c = mm3_move_down(m, x, 0x12u);
        R(O_ANIM + x) = down;
    } else {
        if (R(O_T0 + x) == 0u) { R(O_ANIM + x) = up; mm3_sub_vy(m, x); return; }
        c = mm3_move_up(m, x, 0x13u);
        R(O_ANIM + x) = up;
    }
    if (c) { R(O_DIR + x) ^= 0x0Cu; }
}

void mm3e_by_dir(Mm3Machine *m, uint8_t x)            /* L1C_9776 */
{
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
}

/* L1C_9885 / routine $0F, $36: fly by the speeds, gone off the screen's
 * height. */
void mm3e_fly(Mm3Machine *m, uint8_t x)
{
    uint8_t hi = (R(O_VY + x) & 0x80u) ? 0xFFu : 0u;
    unsigned s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(z00) = hi;
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) + R(O_VY + x) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    if ((uint8_t)(R(O_YSCR + x) + hi + (s >> 8)) != 0u) {
        R(O_FLAGS + x) = 0u;
        return;
    }
    mm3e_by_dir(m, x);
}

/* ---- routine $06 (L1C_8BFD) --------------------------------------------------------------- */

static void shoot_06(Mm3Machine *m, uint8_t x)        /* L1C_8C80 */
{
    uint8_t y, o;
    unsigned s;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    o = (uint8_t)(R(O_DIR + x) & 2u);
    s = (unsigned)R(O_X + x) + RD(0x8CCFu + o);
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0x8CD0u + o) + (s >> 8));
    R(O_X + y) = (uint8_t)s;
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 6u);
    R(O_VXSUB + y) = 0x33u;
    R(O_VX + y) = 0x03u;
    mm3_spawn_child(m, x, y, 0x28u);
    R(O_ID + y) = 0x2Du;
    R(O_HIT + y) = 0xC0u;
    R(O_HP + y) = 0x01u;
}

static void routine_06(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T1 + x) = 0u;
        R(O_T0 + x) = 0x1Eu;
        (void)mm3_face_sprite(m, x);
        ++R(O_FLAGS + x);
    }
    if (R(O_T0 + x) == 0u) {
        if ((R(O_TIMER + x) | R(O_FRAME + x)) == 0u) {
            if (R(O_ANIM + x) != 0x27u) { R(O_ANIM + x) = 0x27u; return; }
            goto shooting;
        }
    } else {
        --R(O_T0 + x);
    }
    {
        uint8_t d = R(O_DIR + x);
        mm3_face(m, x);
        if (d != R(O_DIR + x)) { R(O_SPRITE + x) ^= 0x40u; }
    }
shooting:                                             /* @8C42 */
    if (R(O_ANIM + x) != 0x27u) { return; }
    if (R(O_T1 + x) == 0u) {
        R(O_HIT + x) ^= 0x60u;
        ++R(O_T1 + x);
    }
    if (R(O_FRAME + x) == 0x0Au && R(O_TIMER + x) == 0u) {
        shoot_06(m, x);
        return;
    }
    if ((R(O_TIMER + x) | R(O_FRAME + x)) == 0u) {
        --R(O_ANIM + x);
        --R(O_FLAGS + x);
        R(O_HIT + x) ^= 0x60u;
    }
}

/* ---- routine $0D (L1C_96C5) --------------------------------------------------------------- */

static void turn_0d(Mm3Machine *m, uint8_t x)         /* @9734 */
{
    R(O_T0 + x) = 0x14u;
    ++R(O_FLAGS + x);
    mm3_fall_speed(m, x);
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
}

static void routine_0d(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t a;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (mm3_dist_x(m, x, &c) >= 0x51u) { return; }
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        R(O_SPRITE + x) &= 0xFBu;
        ++R(O_FLAGS + x);
        return;
    }
    if (R(O_T0 + x) != 0u) {
        unsigned s;
        --R(O_T0 + x);
        if (R(O_FLAGS + x) & 1u) { return; }
        if (!(R(O_VY + x) & 0x80u) && R(O_VY + x) >= 2u) { return; }
        s = (unsigned)R(O_VYSUB + x) + 0x10u;
        R(O_VYSUB + x) = (uint8_t)s;
        R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
        if (R(O_VY + x) & 0x80u) { mm3_move_y_down(m, x); } else { mm3_move_y_up(m, x); }
        return;
    }
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 4:
        mm3e_by_dir(m, x);
        return;
    case 3:
        a = mm3_dist_y(m, x, &c);
        if (c && a >= 0x09u) { mm3_object_move_y(m, x); return; }
        turn_0d(m, x);
        return;
    case 2:
        a = mm3_dist_x(m, x, &c);
        if (R(O_DIR + x) & 2u) {
            if (c && a >= 0x29u) { turn_0d(m, x); return; }
            mm3_sub_vx(m, x);
        } else {
            if (!c && a >= 0x29u) { turn_0d(m, x); return; }
            mm3_add_vx(m, x);
        }
        return;
    default:
        a = mm3_dist_y(m, x, &c);
        if (c && a >= 0x4Du) { mm3_object_move_y(m, x); return; }
        turn_0d(m, x);
        return;
    }
}

/* ---- routine $0E (L1C_9783) --------------------------------------------------------------- */

static void shoot_0e(Mm3Machine *m, uint8_t x)        /* L1C_981D: three shots, id $0F */
{
    uint8_t y, i;
    R(z00) = x;
    R(z01) = 2u;
    for (;;) {
        if (mm3_free_slot_y(m, &y)) { break; }
        i = R(z01);
        R(O_VXSUB + y) = RD(0x9875u + i);
        R(O_VX + y) = RD(0x9878u + i);
        R(O_VYSUB + y) = RD(0x987Bu + i);
        R(O_VY + y) = RD(0x987Eu + i);
        mm3_spawn_child(m, i, y, 0x73u);              /* (X is the counter here: its slot's flip) */
        R(O_HIT + y) = 0x8Bu;
        x = R(z00);
        R(O_ID + y) = 0x0Fu;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + 4u);
        R(O_DIR + y) = R(O_DIR + x);
        if ((int8_t)--R(z01) < 0) { break; }
    }
}

static void routine_0e(Mm3Machine *m, uint8_t x)
{
    int c;
    if (R(O_T0 + x) != 0u && --R(O_T0 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        if (R(O_FRAME + x) == 0u && R(O_TIMER + x) == 1u) {
            if (mm3_dist_x(m, x, &c) >= 0x41u) { R(O_TIMER + x) = 0u; return; }
            R(O_HIT + x) = 0xC3u;
            return;
        }
        if (R(O_FRAME + x) == 2u) {
            shoot_0e(m, x);
            ++R(O_FLAGS + x);
            R(O_T1 + x) = 0x13u;
            R(O_T0 + x) = 0x3Cu;
        }
        return;
    }
    if (R(O_ANIM + x) != 0x1Du) { mm3_set_anim(m, x, 0x1Du); }
    if (!mm3_move_vertical(m, x, 0u)) { return; }
    if (R(O_T1 + x) != 0u) {
        --R(O_T1 + x);
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0u); } else { (void)mm3_move_left(m, x, 1u); }
        return;
    }
    mm3_set_anim(m, x, 0x1Cu);
    R(O_FLAGS + x) &= 0xF0u;
    R(O_HIT + x) = 0xA3u;
    {
        uint8_t a = (uint8_t)(R(0xE5u) + R(0xE6u) + 1u);      /* the carry: landed */
        R(0xE6u) = a;
        R(O_T0 + x) = RD(0x9881u + (a & 3u));
    }
}

/* ---- routine $12 (L1C_98B3) and its shot $13 (L1C_999B) ----------------------------------- */

static void routine_12(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y, i, d;
    unsigned s;
    if (R(O_T0 + x) != 0u && --R(O_T0 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
    if (R(O_FRAME + x) == 0u && R(O_TIMER + x) == 1u) {
        if (mm3_dist_x(m, x, &c) >= 0x51u) { R(O_TIMER + x) = 0u; return; }
        R(O_HIT + x) = 0xC9u;
    }
    mm3_face(m, x);
    c = mm3_face_sprite(m, x);
    if ((R(O_FRAME + x) | R(O_TIMER + x)) == 0u) {
        uint8_t a = (uint8_t)(R(0xE4u) + R(0xE7u) + (unsigned)c);
        R(0xE7u) = a;
        R(O_T0 + x) = RD(0x9995u + (a & 1u));
        R(O_HIT + x) = 0xA9u;
        return;
    }
    if (R(O_TIMER + x) != 0u) { return; }
    if (R(O_FRAME + x) != 0x09u && R(O_FRAME + x) != 0x12u) { return; }
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    mm3_spawn_child(m, x, y, 0x6Fu);
    (void)mm3_sfx_queue(m, 0x1Eu, x);
    R(O_HIT + y) = 0xC0u;
    R(O_ID + y) = 0x13u;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x0Cu);
    R(O_YSCR + y) = R(O_YSCR + x);
    d = R(O_DIR + x);
    R(O_DIR + y) = d;
    {
        uint8_t a = mm3_dist_x(m, x, &c);
        R(z00) = x;
        for (i = 3u; i != 0u; --i) {
            if (a < RD(0x9989u + i)) { break; }
        }
    }
    R(O_VXSUB + y) = RD(0x998Du + i);
    R(O_VX + y) = RD(0x9991u + i);
    i = (uint8_t)(d & 2u);
    s = (unsigned)R(O_X + y) + RD(0x9997u + i);
    R(O_X + y) = (uint8_t)s;
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + y) + RD(0x9998u + i) + (s >> 8));
}

static void routine_13(Mm3Machine *m, uint8_t x)
{
    int c = mm3_move_vertical(m, x, 8u);
    if (!c) {
        if (R(O_DIR + x) & 2u) { c = mm3_move_left(m, x, 7u); } else { c = mm3_move_right(m, x, 8u); }
        if (!c) { return; }
    }
    R(O_ID + x) = 0u;
    mm3_set_anim(m, x, 0x71u);
}

/* ---- routine $21 (L1C_9D31) --------------------------------------------------------------- */

static void routine_21(Mm3Machine *m, uint8_t x)
{
    (void)mm3_face_sprite(m, x);
    if (!mm3_move_vertical(m, x, 0x10u)) {
        R(O_TIMER + x) = 0u;
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x0Eu); } else { (void)mm3_move_left(m, x, 0x0Fu); }
        return;
    }
    if (R(O_FRAME + x) != 0x08u) { R(O_HIT + x) = 0xA5u; return; }
    if (R(O_TIMER + x) != 0u) {
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        (void)mm3_sfx_queue(m, 0x20u, x);
        return;
    }
    R(O_VYSUB + x) = 0xA8u;
    R(O_VY + x) = 0x05u;
    mm3_face(m, x);
    R(O_HIT + x) = 0xC5u;
}

/* ---- routine $2A (L1D_A2EC): Hari Harry, and his needles $36 ------------------------------ */

static void needles_2a(Mm3Machine *m, uint8_t x)      /* L1D_A41A */
{
    uint8_t y, i;
    R(z00) = x;
    R(z01) = 4u;
    for (;;) {
        if (mm3_free_slot_y(m, &y)) { break; }
        i = R(z01);
        R(O_VXSUB + y) = RD(0xA475u + i);
        R(O_VX + y) = RD(0xA47Au + i);
        R(O_VYSUB + y) = RD(0xA47Fu + i);
        R(O_VY + y) = RD(0xA484u + i);
        R(O_DIR + y) = RD(0xA489u + i);
        mm3_spawn_child(m, i, y, RD(0xA48Eu + i));    /* (X is the counter here) */
        R(O_SPRITE + y) = RD(0xA493u + i);
        x = R(z00);
        R(O_HIT + y) = 0xCBu;
        R(O_ID + y) = 0x36u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_HP + y) = 0x01u;
        if ((int8_t)--R(z01) < 0) { break; }
    }
}

static void routine_2a(Mm3Machine *m, uint8_t x)
{
    uint8_t s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        (void)mm3_face_sprite(m, x);
        R(O_T3 + x) = 0x3Cu;
        ++R(O_FLAGS + x);
    }
    s = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);
    if (s == 2u) {
        if (R(O_T0 + x) != 0u) {                      /* @A36B */
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 0u;
            if (--R(O_T1 + x) == 0u) {
                ++R(O_FLAGS + x);
                mm3_set_anim(m, x, 0x77u);
                mm3_face(m, x);
                R(O_T2 + x) = 0x5Au;
            }
            return;
        }
        if (R(O_FRAME + x) == 1u && R(O_TIMER + x) == 1u) { needles_2a(m, x); }
        if (R(O_FRAME + x) == 3u && R(O_TIMER + x) == 1u) { needles_2a(m, x); }
        if (R(O_FRAME + x) == 4u && R(O_TIMER + x) == 2u) {
            ++R(O_T0 + x);
            R(O_T1 + x) = 0x10u;
        }
        return;
    }
    if (s == 3u) {
        if (R(O_ANIM + x) == 0x76u) {                 /* @A3FA: curled, firing */
            if (R(O_FRAME + x) == 1u && R(O_TIMER + x) == 2u) {
                needles_2a(m, x);
                R(O_T1 + x) = 0x10u;
                --R(O_FLAGS + x);
            }
            return;
        }
        if (mm3_move_vertical(m, x, 0x0Eu)) {         /* rolling */
            int c;
            R(O_HIT + x) = 0xAAu;
            if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x1Cu); } else { c = mm3_move_left(m, x, 0x1Du); }
            if (c) { R(O_DIR + x) ^= 0x03u; }
        }
        if (R(O_T3 + x) == 0u) {
            if (--R(O_T2 + x) == 0u) {
                R(O_HIT + x) = 0xC6u;
                mm3_set_anim(m, x, 0x76u);
                R(O_T2 + x) = 0xFFu;
                ++R(O_T3 + x);
            }
            return;
        }
        if (--R(O_T2 + x) != 0u) { return; }
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        R(O_T2 + x) = 0u;
        R(O_T3 + x) = 0u;
        R(O_HIT + x) = 0xC6u;
        mm3_set_anim(m, x, 0x76u);
        R(O_FLAGS + x) = 0x82u;
        return;
    }
    if (--R(O_T3 + x) == 0u) {                        /* state 1: a wait */
        R(O_T3 + x) = 0u;
        ++R(O_FLAGS + x);
    }
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
}

/* ---- routine $33 (L1D_B2FE) --------------------------------------------------------------- */

static void routine_33(Mm3Machine *m, uint8_t x)
{
    int c;
    if (R(O_T0 + x) != 0u && --R(O_T0 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
    if (R(O_SPRITE + x) & 0x04u) {                    /* hidden until he is near */
        if (mm3_dist_x(m, x, &c) >= 0x61u) { R(O_TIMER + x) = 0u; return; }
        R(O_SPRITE + x) &= 0xFBu;
        return;
    }
    if (R(O_TIMER + x) != 0u) { return; }
    if (R(O_FRAME + x) == 0u) {
        R(O_HIT + x) = 0x80u;
        R(O_SPRITE + x) |= 0x04u;
    } else if (R(O_FRAME + x) == 2u) {
        R(O_HIT + x) = 0xAEu;
    } else {
        R(O_HIT + x) = 0xA4u;
        return;
    }
    R(O_T0 + x) = 0x1Eu;
    R(O_TIMER + x) = 0u;
}

/* ---- the explosion (routine $7A, L1D_BF51) and the items (L1D_BDF9) ------------------------- */

#define T_DROP_ODDS  0xBF97u     /* 0-99 below: the item, by rarity */
#define T_DROP_ANIM  0xBF9Cu
#define T_DROP_ID    0xBFA1u

static void routine_7a(Mm3Machine *m, uint8_t x)
{
    int y;
    if (R(O_FRAME + x) != 0x04u) { return; }
    if (!(R(0x5Au) & 0x80u)) {
        uint8_t a = (uint8_t)(R(0xE6u) + R(0xE7u) + 1u);      /* the carry: CMP #4 was equal */
        R(0xE7u) = a;
        R(z00) = a;
        R(z01) = 0x64u;
        mm3_divide(m);
        for (y = 4; y >= 0; --y) {
            if (R(0x03u) < RD(T_DROP_ODDS + (unsigned)y)) {
                mm3_set_anim(m, x, RD(T_DROP_ANIM + (unsigned)y));
                R(O_ID + x) = RD(T_DROP_ID + (unsigned)y);
                R(O_T0 + x) = 0xF0u;
                R(O_VYSUB + x) = 0u;
                R(O_VY + x) = 0u;
                return;
            }
        }
    }
    R(O_FLAGS + x) = 0u;
}

/* LBE6C: energy (y: 0 life, else the weapon) up by n, a unit every 4
 * frames with the game held ($58). */
static void refill(Mm3Machine *m, uint8_t n, uint8_t y, uint8_t x)
{
    ++R(0x58u);
    R(0x0Fu) = n;
    R(0x0Eu) = y;
    for (;;) {
        y = R(0x0Eu);
        if (R(0xA2u + y) == 0x9Cu) { break; }
        ++R(0xA2u + y);
        (void)mm3_sfx_queue(m, 0x1Cu, x);
        if (--R(0x0Fu) == 0u) { break; }
        do {                                          /* LFD6E: a frame, the banks kept */
            uint8_t f4 = R(zbank_data_1_undo), f5 = R(zbank_data_2_undo);
            R(0x97u) = 4u;
            mm3_objects_draw_wait(m);
            R(zbank_data_2_undo) = f5;
            R(zbank_data_1_undo) = f4;
            mm3_bankswitch(m);
            x = (R(0x95u) & 1u) ? 0xFFu : 0x20u;      /* X as LF034 leaves it */
        } while (R(0x95u) & 3u);
    }
    R(0x58u) = 0u;
}

static void routine_item(Mm3Machine *m, uint8_t x, uint8_t probe)
{
    uint8_t id;
    (void)mm3_move_vertical(m, x, probe);
    if (mm3_player_touch(m, x)) {                     /* @BE3A: not taken; it may time out */
        if (R(O_T0 + x) != 0u && --R(O_T0 + x) == 0u) { R(O_FLAGS + x) = 0u; }
        return;
    }
    if (R(O_T0 + x) == 0u) {                          /* a placed item: taken for good */
        uint8_t a = R(O_SPAWN + x);
        R(z00) = RD(T_BEATEN_BITS + (a & 7u));
        R(0x0150u + (a >> 3)) |= R(z00);
    }
    R(O_FLAGS + x) = 0u;
    id = R(O_ID + x);
    R(z00) = RD(0xBDE6u + id);
    R(z01) = RD(0xBDECu + id);
    switch (id) {
    case 0x64: refill(m, 0x0Au, 0u, x); break;        /* life, big */
    case 0x65: refill(m, 0x02u, 0u, x); break;        /* life, small */
    case 0x66: if (R(0xA0u) != 0u) { refill(m, 0x0Au, R(0xA0u), x); } else { R(0x58u) = 0u; } break;
    case 0x67: if (R(0xA0u) != 0u) { refill(m, 0x02u, R(0xA0u), x); } else { R(0x58u) = 0u; } break;
    case 0x68:                                        /* an E-tank */
        (void)mm3_sfx_queue(m, 0x14u, x);
        if (R(0xAFu) != 0x09u) { ++R(0xAFu); }
        break;
    case 0x69:                                        /* a 1-up: lives in BCD, to 99 */
        (void)mm3_sfx_queue(m, 0x14u, x);
        if (R(0xAEu) == 0x99u) { break; }
        ++R(0xAEu);
        if ((R(0xAEu) & 0x0Fu) == 0x0Au) {
            R(0xAEu) = (uint8_t)((R(0xAEu) & 0xF0u) + 0x10u);
            if (R(0xAEu) == 0xA0u) { R(0xAEu) = 0x99u; }
        }
        break;
    default: (void)MM3_FAULT(m); break;
    }
}

/* ---- a boss's arrival (routine $58, L1D_B853) ------------------------------------------------ */

/* The boss falls in, lands, strikes his pose; Mega Man waits (state 9)
 * while the bar fills ($B0); then the boss is himself (B8C7, by the type's
 * low bits). */
static void routine_58(Mm3Machine *m, uint8_t x)
{
    uint8_t t = (uint8_t)(R(O_ID + x) & 7u);
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(0x30u) = 0x09u;                             /* LB7DF */
        R(0xB0u) = 0x80u;
        R(0x5Au) = 0x80u;
        R(0xB3u) = 0x8Eu;
        mm3_music_queue(m, 0x0Cu, x);
    }
    if (R(O_Y + x) < 0x80u) {
        mm3_object_move_y(m, x);
    } else if (mm3_move_vertical(m, x, RD(0xB8EFu + t))) {
        if (RD(0xB8E7u + t) != R(O_FRAME + x)) { R(0xB0u) = 0x80u; return; }
        R(O_TIMER + x) = 0u;
        if (R(0xB0u) != 0x9Cu) { return; }
        R(O_FLAGS + x) = 0xC0u;
        R(O_HP + x) = 0x1Cu;
        R(O_ID + x) = RD(0xB8C7u + t);
        R(O_VXSUB + x) = RD(0xB8CFu + t);
        R(O_VX + x) = RD(0xB8D7u + t);
        mm3_set_anim(m, x, RD(0xB8DFu + t));
        return;
    }
    R(O_TIMER + x) = 0u;
    R(0xB0u) = 0x80u;
}

/* ---- Needle Man (routines $C0/$C7, bank 6 L06_A01C) ------------------------------------------ */

static void needle_hop(Mm3Machine *m, uint8_t x, int c)        /* L06_A188 */
{
    uint8_t a = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    R(0xE5u) = a;
    R(O_VYSUB + x) = RD(0xA19Eu + (a & 1u));
    R(O_VY + x) = RD(0xA1A0u + (a & 1u));
}

static void needle_jump(Mm3Machine *m, uint8_t x, int c)       /* L06_A1A2 */
{
    uint8_t a;
    R(O_VYSUB + x) = 0x88u;
    R(O_VY + x) = 0x06u;
    a = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    R(0xE5u) = a;
    a &= 7u;
    R(O_VXSUB + x) = RD(0xA1C8u + a);
    R(O_VX + x) = RD(0xA1D0u + a);
    R(O_T3 + x) = RD(0xA1D8u + a);
}

int mm3e_face_turn(Mm3Machine *m, uint8_t x)            /* L06_A836: the carry of CMP old, new */
{
    uint8_t d = R(O_DIR + x);
    mm3_face(m, x);
    if (d != R(O_DIR + x)) { R(O_SPRITE + x) ^= 0x40u; }
    return d >= R(O_DIR + x);
}

static void needle_throw(Mm3Machine *m, uint8_t x)            /* L06_A1E0: a needle, id $AF */
{
    uint8_t y, o;
    unsigned s;
    uint16_t t;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    o = (uint8_t)(R(O_DIR + x) & 2u);
    t = (R(O_FRAME + x) == 1u) ? 0xA246u : 0xA24Au;
    s = (unsigned)R(O_X + x) + RD(t + o);
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(t + 1u + o) + (s >> 8));
    R(O_X + y) = (uint8_t)s;
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 7u);
    R(O_HP + y) = 0u;
    mm3_spawn_child(m, x, y, 0x27u);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0xAFu;
}

static void needle_man(Mm3Machine *m, uint8_t x, int c)
{
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* A039 */
        R(O_T0 + x) = 0x78u;
        needle_hop(m, x, c);
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        return;
    case 1:                                           /* A04D: a wait, cut short by a shot */
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        if (--R(O_T0 + x) == 0u || (R(zjoy1_pressed_bits) & 0x40u)) { ++R(O_FLAGS + x); }
        return;
    case 2:                                           /* A068: in the air, throwing */
        if (R(O_ANIM + x) != 0x28u) {
            if (mm3_move_vertical(m, x, 0x1Eu)) {
                mm3_set_anim(m, x, 0x29u);
                R(O_FRAME + x) = 2u;
                R(O_TIMER + x) = 0u;
                R(O_T2 + x) = 8u;
                ++R(O_FLAGS + x);
                mm3_face(m, x);
                needle_jump(m, x, R(O_DIR + x) == 2u);   /* F869's compare: right of him */
                return;
            }
            if (!(R(O_VY + x) & 0x80u)) {
                R(O_FRAME + x) = 1u;
                R(O_TIMER + x) = 0u;
                return;
            }
            if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return; }
            mm3_set_anim(m, x, 0x28u);
        }
        (void)mm3e_face_turn(m, x);                        /* A0AD */
        if (R(O_T0 + x) == 0u) {
            if (R(O_FRAME + x) != 1u) { goto thrown; }
            needle_throw(m, x);
            ++R(O_T0 + x);
        }
        if (R(O_T1 + x) == 0u && R(O_FRAME + x) == 3u) {
            needle_throw(m, x);
            ++R(O_T1 + x);
        }
thrown:
        if (R(O_FRAME + x) == 3u) {
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0u;
            mm3_set_anim(m, x, 0x29u);
            R(O_T2 + x) = 0x10u;
        }
        return;
    case 3:                                           /* A0F4: hopping toward him */
        c = 1;
        if (R(O_FRAME + x) != 2u) {
            R(O_FRAME + x) = 1u;
            R(O_TIMER + x) = 0u;
            if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x20u); } else { (void)mm3_move_left(m, x, 0x21u); }
            if (!mm3_move_vertical(m, x, 0x1Eu)) { return; }
            R(O_FRAME + x) = 2u;
            R(O_TIMER + x) = 0u;
            c = mm3e_face_turn(m, x);
            R(O_T2 + x) = 8u;
        }
        if (--R(O_T2 + x) != 0u) { return; }
        if (R(O_T3 + x) == 0u) {
            R(O_FLAGS + x) = 0xC2u;
            needle_hop(m, x, c);
            return;
        }
        mm3_set_anim(m, x, 0x2Au);
        R(O_FLAGS + x) = 0xC4u;
        return;
    case 4:                                           /* A150: the head spike */
        if (R(O_FRAME + x) == 4u && (R(O_TIMER + x) & 8u)) {
            R(O_ID + x) = 0xC0u;
            mm3_set_anim(m, x, 0x29u);
            R(O_FLAGS + x) = 0xC3u;
            needle_jump(m, x, 1);
            R(O_HIT + x) = 0xCAu;
            return;
        }
        if (R(O_FRAME + x) != 2u) { R(O_HIT + x) = 0xCAu; return; }
        R(O_HIT + x) = 0xD2u;
        R(O_ID + x) = 0xC7u;
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

/* Routine $AF (bank 4 L04_A887): a needle, aimed at him when thrown. */
static void needle(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(z02) = 0u;
        R(0x03u) = 4u;
        mm3_aim(m, x);
        R(O_DIR + x) = R(0x0Cu);
    }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:
        routine_58(m, x); return 1;
    case 0xAF: needle(m, x); return 1;
    case 0xC0: case 0xC7: needle_man(m, x, c); return 1;
    case 0x06: routine_06(m, x); return 1;
    case 0x0D: routine_0d(m, x); return 1;
    case 0x0E: routine_0e(m, x); return 1;
    case 0x0F: case 0x36: mm3e_fly(m, x); return 1;
    case 0x12: routine_12(m, x); return 1;
    case 0x13: routine_13(m, x); return 1;
    case 0x21: routine_21(m, x); return 1;
    case 0x2A: routine_2a(m, x); return 1;
    case 0x33: routine_33(m, x); return 1;
    case 0x65: case 0x67: routine_item(m, x, 0x2Cu); return 1;
    case 0x64: case 0x66: case 0x68: case 0x69: routine_item(m, x, 0x2Du); return 1;
    case 0x7A: routine_7a(m, x); return 1;
    default: return mm3_enemy_hard(m, x, id, c) || mm3_enemy_top(m, x, id, c) ||
                     mm3_enemy_magnet(m, x, id, c) || mm3_enemy_spark(m, x, id, c) ||
                     mm3_enemy_shadow(m, x, id, c) || mm3_enemy_snake(m, x, id, c) ||
                     mm3_enemy_gemini(m, x, id, c) || mm3_enemy_weapon(m, x, id, c) ||
                     mm3_enemy_doc(m, x, id, c) || mm3_enemy_wily1(m, x, id, c) ||
                     mm3_enemy_wily2(m, x, id, c);
    }
}
