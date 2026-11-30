/* mm3_enemies_snake.c -- Snake Man's stage's enemies, the big snake and
 * Snake Man (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D, 7
 * and 5.  Labels are MM3's addresses (tools/mm3_dis.py); `c` carries the
 * 6502's carry into an ADC where the ROM hands it one. */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* Speeds its way, both axes: x by bit 0, y up by bit 3 (L1D_BB34, @8F1F). */
static void drift_xy(Mm3Machine *m, uint8_t x)
{
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
}

/* LFAF6: carry clear = Mega Man near it, by the boxes at $FB3B/$FB5B (its
 * $0480 kind); 8 lines less tall when he slides (anim $10). */
static int far_from(Mm3Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)(R(O_HIT + x) & 0x1Fu), a;
    unsigned lo, hi;
    R(z00) = RD(0xFB3Bu + y);
    if (R(O_ANIM) == 0x10u) { R(z00) = (uint8_t)(R(z00) - 8u); }
    lo = (unsigned)R(O_X) - R(O_X + x);
    hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    a = mm3_wide_dist(m, a, ((long)R(O_XSCR) * 256L + R(O_X)) -
                            ((long)R(O_XSCR + x) * 256L + R(O_X + x)));   /* (WIDE SPAWN: capped) */
    if (a >= RD(0xFB5Bu + y)) { return 1; }
    lo = (unsigned)R(O_Y) - R(O_Y + x);
    a = (uint8_t)lo;
    if (lo > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a >= R(z00);
}

/* A shot aimed from x at him: speed $02:$03 (child y, X swapped, $0E/$0F). */
static void aim_child(Mm3Machine *m, uint8_t x, uint8_t y, uint8_t lo, uint8_t hi)
{
    R(O_VXSUB + y) = lo;
    R(z02) = lo;
    R(O_VX + y) = hi;
    R(0x03u) = hi;
    R(0x0Fu) = y;
    R(0x0Eu) = x;
    mm3_aim(m, y);
    R(O_DIR + R(0x0Fu)) = R(0x0Cu);
}

/* ---- routine $02 (L1C_8AFB): hops along, his way every third ------------------------------ */

static void routine_02(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_T1 + x) = 3u;
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x0Au); } else { (void)mm3_move_left(m, x, 0x0Bu); }
    if (!mm3_move_vertical(m, x, 0x0Au)) { return; }
    y = R(O_T0 + x);
    R(O_VYSUB + x) = RD(0x8B52u + y);
    R(O_VY + x) = RD(0x8B55u + y);
    if (--R(O_T1 + x) == 0u) {
        mm3_face(m, x);
        R(O_T1 + x) = 3u;
    }
    if (++R(O_T0 + x) >= 3u) { R(O_T0 + x) = 0u; }
}

/* ---- routine $03 (L1C_8B58) and its drop $04 (L1C_8BDE) ------------------------------------- */

static void routine_03(Mm3Machine *m, uint8_t x)
{
    int c = 1;                                        /* anim $23: the CMP's carry turns it */
    uint8_t y;
    if (R(O_ANIM + x) != 0x23u) {
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 8u); } else { c = mm3_move_left(m, x, 9u); }
    }
    if (c) { R(O_DIR + x) ^= 3u; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (mm3_dist_x(m, x, &c) >= 4u) { return; }
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x23u);
        return;
    }
    if (R(O_ANIM + x) == 0x24u || R(O_FRAME + x) != 6u) { return; }
    if (!mm3_free_slot_y(m, &y)) {                    /* L1C_8BA9 */
        R(O_DIR + y) = R(O_DIR + x);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x11u);
        R(O_HP + y) = 1u;
        mm3_spawn_child(m, x, y, 0x25u);
        R(O_ID + y) = 4u;
        R(O_HIT + y) = 0xC0u;
    }
    mm3_set_anim(m, x, 0x24u);
}

static void routine_04(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_fall_speed(m, x);
        ++R(O_FLAGS + x);
    }
    if (!mm3_move_vertical(m, x, 8u)) { return; }
    mm3_set_anim(m, x, 0x71u);
    R(O_ID + x) = 0u;
}

/* ---- routine $08 (L1C_8CD3): walks, rears up, spits $09, and hops ------------------------- */

static void routine_08(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y, o;
    unsigned s;
    c = mm3_move_vertical(m, x, 0u);
    R(0x0Fu) = (uint8_t)(R(0x0Fu) << 1 | (unsigned)c);
    if (R(O_ANIM + x) == 0x6Au) {
        c = 1;                                        /* the CMP's carry: it turns */
    } else {
        if (R(O_T1 + x) != 0u && R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0u); } else { c = mm3_move_left(m, x, 1u); }
    }
    if (c) { R(O_DIR + x) ^= 3u; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u && mm3_dist_x(m, x, &c) < 0x40u) {
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x6Au);
    }
    if (R(O_ANIM + x) == 0x6Au && R(O_FRAME + x) == 2u) {
        mm3_set_anim(m, x, 0x6Bu);
        R(O_HIT + x) ^= 0x60u;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);
        R(O_VYSUB + x) = 0x4Du;
        R(O_VY + x) = 7u;
        if (!mm3_free_slot_y(m, &y)) {
            R(z00) = y;
            o = (uint8_t)(R(O_DIR + x) & 2u);
            s = (unsigned)R(O_X + x) + RD(0x8DC4u + o);
            R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0x8DC5u + o) + (s >> 8));
            R(O_X + y) = (uint8_t)s;
            R(O_Y + y) = R(O_Y + x);
            R(O_HP + y) = 1u;
            mm3_spawn_child(m, x, y, 0x6Cu);
            R(O_HIT + y) = 0xC2u;
            R(O_VYSUB + y) = 0x44u;
            R(O_VY + y) = 3u;
            R(O_ID + y) = 9u;
            return;
        }
    }
    if (R(O_ANIM + x) != 0x6Bu || !(R(0x0Fu) & 1u)) { return; }
    mm3_set_anim(m, x, 0x6Du);                        /* landed */
    mm3_face(m, x);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 2u;
    R(O_T0 + x) = 0x10u;
    ++R(O_T1 + x);
}

/* ---- routines $15/$16 (L1C_8DCB): up and down, the span by id ----------------------------- */

static void routine_15(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VY + x) = 0u;
        R(O_VYSUB + x) = 0xC0u;
        R(O_T0 + x) = RD(0x8E12u + (uint8_t)(R(O_ID + x) - 0x15u));
        R(O_T1 + x) = R(O_T0 + x);
        ++R(O_FLAGS + x);
    }
    if (R(O_DIR + x) & 1u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (--R(O_T0 + x) != 0u) { return; }
    R(O_DIR + x) ^= 3u;
    R(O_T0 + x) = (uint8_t)(R(O_T1 + x) << 1);
}

/* ---- routine $0A (L1C_8E14): bobs along a path; shot, it flies off ------------------------ */

static void routine_0a(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    unsigned s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        (void)mm3_face_sprite(m, x);
    }
    if (R(O_FLAGS + x) & 2u) {                        /* @8ED3 */
        if (R(O_ID + x) != 0x0Au) { drift_xy(m, x); return; }
        if (R(O_ANIM + x) != 0x49u) {
            if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
            mm3_set_anim(m, x, 0x49u);
            R(O_HIT + x) |= 0xC3u;
            return;
        }
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        return;
    }
    if (R(O_T0 + x) == 0u) {
        y = (uint8_t)(RD(0x8F3Cu + R(O_T1 + x)) << 1);
        R(O_VYSUB + x) = RD(0x8F4Au + y);
        R(O_VY + x) = RD(0x8F4Bu + y);
        R(O_VXSUB + x) = RD(0x8F6Au + y);
        R(O_VX + x) = RD(0x8F6Bu + y);
        if (R(O_VX + x) & 0x80u) {                    /* negated: a speed, its way apart */
            s = (unsigned)(uint8_t)(R(O_VXSUB + x) ^ 0xFFu) + 1u;
            R(O_VXSUB + x) = (uint8_t)s;
            R(O_VX + x) = (uint8_t)((R(O_VX + x) ^ 0xFFu) + (s >> 8));
        }
        if (++R(O_T1 + x) == 0x0Eu) { R(O_T1 + x) = 0u; }
        R(O_T0 + x) = 5u;
    }
    --R(O_T0 + x);
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(O_VY + x) + (s >> 8));
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
    if (R(O_ID + x) != 0x0Au) {                       /* @8F04 */
        if (mm3_dist_x(m, x, &c) >= 0x30u) { return; }
        R(z02) = 0u;
        R(0x03u) = 2u;
        mm3_aim(m, x);
        R(O_DIR + x) = R(0x0Cu);
        ++R(O_FLAGS + x);
        return;
    }
    if (mm3_shot_hit(m, x)) { return; }
    R(O_FLAGS + R(0x10u)) = 0u;
    ++R(O_FLAGS + x);
    R(O_VXSUB + x) = 0x80u;
    R(O_VX + x) = 2u;
    mm3_set_anim(m, x, 0x48u);
}

/* ---- routine $14 (L1C_8F8A): rises from below, zigzags, a new one after ------------------ */

static void spawn_14(Mm3Machine *m, uint8_t x)       /* L1C_9034 */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    mm3_spawn_child(m, x, y, 0x70u);
    R(O_ID + y) = 0x14u;
    R(O_FLAGS + y) = 0x81u;
    R(O_SPRITE + y) |= 0x21u;
    R(O_HIT + y) = 0x0Fu;
    R(O_X + y) = R(O_T3 + x);
    R(O_T3 + y) = R(O_T3 + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_T1 + y) = 0u;
    R(O_YSCR + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_VX + y) = 0u;
    R(O_VYSUB + y) = 0xCCu;
    R(O_VXSUB + y) = 0x80u;
    R(O_Y + y) = 0xE8u;
    R(O_DIR + y) = 2u;
    R(O_T0 + y) = 0x10u;
    R(O_T2 + y) = 0xB4u;
}

static void routine_14(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (far_from(m, x)) { return; }
        ++R(O_FLAGS + x);
        R(O_VYSUB + x) = 0xCCu;
        R(O_VY + x) = 0u;
        R(O_DIR + x) = 2u;
        R(O_T0 + x) = 0x10u;
        R(O_T2 + x) = 0xB4u;
        R(O_Y + x) = 0xE8u;
        R(O_T3 + x) = (uint8_t)((R(O_X + x) & 0xF0u) | 8u);
        R(O_XSUB + x) = 0u;
        R(O_SPRITE + x) &= 0xFBu;
    }
    mm3_sub_vy(m, x);
    if (R(O_SPRITE + x) & 0x20u) {                    /* still in the floor */
        mm3_probe_vertical(m, x, 6u);
        if (R(0x10u) & 0x10u) { goto timer; }
        R(O_SPRITE + x) &= 0xDFu;
    }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (--R(O_T0 + x) == 0u) {
        R(O_T1 + x) = (uint8_t)((R(O_T1 + x) + 1u) & 3u);
        y = R(O_T1 + x);
        R(O_DIR + x) = RD(0x9030u + y);
        R(O_T0 + x) = 0x0Eu;
    }
timer:
    if (R(O_T2 + x) != 0u) {
        if (--R(O_T2 + x) != 0u) { return; }
        spawn_14(m, x);
    }
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; }
}

/* ---- routine $4E (L1C_95E4): turns to aim, fires $8F when he is in its arc -------------- */

static void routine_4e(Mm3Machine *m, uint8_t x)
{
    uint8_t y, o;
    unsigned s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        (void)mm3_face_sprite(m, x);
        mm3_face(m, x);
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x24u;
    }
    if (R(O_T1 + x) != 0u) {
        if (--R(O_T1 + x) == 0u) { mm3_set_anim(m, x, R(O_ANIM + x) == 0xD2u ? 0xD1u : 0xD4u); }
        return;
    }
    if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
    if (R(O_DIR + x) & 2u) {
        if ((uint8_t)(mm3e_heading(m, x) - 9u) >= 7u) { goto wait; }
    } else {
        if ((uint8_t)(mm3e_heading(m, x) - 1u) >= 7u) { goto wait; }
    }
    mm3_set_anim(m, x, R(O_ANIM + x) == 0xD1u ? 0xD2u : 0xD5u);
    if (!mm3_free_slot_y(m, &y)) {                    /* L1C_9659 */
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0x96C1u + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0x96C2u + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_HP + y) = 0u;
        R(O_Y + y) = R(O_Y + x);
        R(O_YSCR + y) = R(O_YSCR + x);
        R(O_VXSUB + y) = 0x66u;
        aim_child(m, x, y, 0x66u, 3u);
        mm3_spawn_child(m, x, y, 0x73u);
        R(O_ID + y) = 0x8Fu;
        R(O_HIT + y) = 0x8Bu;
    }
    R(O_T1 + x) = 0x10u;
wait:
    R(O_T0 + x) = 0x78u;
}

/* ---- routine $89 (L1D_BA6C): the big snake's head -- volleys of $8F; beaten, the body goes */

static void routine_89(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t y, keep;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE6u) + (unsigned)c);
        R(O_T1 + x) = RD(0xBB51u + (R(0xE4u) & 3u));
        R(O_T0 + x) = 0x78u;
    } else if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
    } else {
        R(O_FRAME + x) |= 1u;
        if (R(O_T2 + x) != 0u) {
            --R(O_T2 + x);
        } else {
            (void)mm3_free_slot_y(m, &y);             /* (no test: none free -> slot $0F) */
            mm3_spawn_child(m, x, y, 0xBAu);
            R(O_X + y) = R(O_X + x);
            R(O_XSCR + y) = R(O_XSCR + x);
            R(O_Y + y) = R(O_Y + x);
            R(O_HIT + y) = 0x80u;
            R(O_ID + y) = 0x8Fu;
            aim_child(m, x, y, 0u, 4u);
            if (--R(O_T1 + x) != 0u) {
                R(O_T2 + x) = 0x12u;
            } else {
                R(O_FRAME + x) = 0u;
                --R(O_FLAGS + x);
            }
        }
    }
    keep = R(O_ANIM + x);                             /* @BB01 */
    (void)mm3_weapon_hit_body(m, x);
    R(O_ANIM + x) = keep;
    if (R(O_HP + x) == 0u) {                          /* beaten: its body, and the special's blocks */
        R(O_FLAGS + x) = 0u;
        for (y = 0x1Fu; y != 0x0Fu; --y) {
            if ((R(O_FLAGS + y) & 0x80u) && R(O_Y + y) < 0x80u) { R(O_FLAGS + y) = 0u; }
        }
        R(0x55u) = 0x80u;
    }
    R(O_TIMER + x) = 0u;
}

/* ---- routine $6A (L1D_BED2): a pod; shot, it opens on an item, by chance ----------------- */

static void routine_6a(Mm3Machine *m, uint8_t x)
{
    uint8_t y, s;
    if (R(O_ANIM + x) != 0x71u) {
        if (mm3_shot_hit(m, x)) { return; }
        s = R(O_SPAWN + x);
        R(0x0150u + (s >> 3)) |= RD(T_BEATEN_BITS + (s & 7u));
        R(O_FLAGS + R(0x10u)) = 0u;
        mm3_set_anim(m, x, 0x71u);
        return;
    }
    if (R(O_FRAME + x) != 4u) { return; }
    R(0xE5u) = (uint8_t)(R(0xE5u) + R(0xE6u) + 1u);   /* the CMP #4's carry */
    R(z00) = R(0xE5u);
    R(z01) = 0x64u;
    mm3_divide(m);
    for (y = 5u; y != 0u && R(0x03u) >= RD(0xBF3Fu + y); --y) {}
    mm3_set_anim(m, x, RD(0xBF45u + y));
    R(O_ID + x) = RD(0xBF4Bu + y);
    R(O_SPRITE + x) &= 0xFCu;
    R(O_T0 + x) = 0xF0u;
}

/* ---- Snake Man (routine $D4, bank 7 L07_A51B) and his snakes ($BA, bank 5 L05_A87D) ------- */

static int snake_step(Mm3Machine *m, uint8_t x)      /* L07_A745 */
{
    if (R(O_DIR + x) & 2u) { return mm3_move_left(m, x, 1u); }
    return mm3_move_right(m, x, 0u);
}

static void snake_jump(Mm3Machine *m, uint8_t x, uint8_t y)   /* @A5C2 */
{
    mm3_set_anim(m, x, RD(0xA6A8u + y));
    R(O_VYSUB + x) = RD(0xA6AAu + y);
    R(O_VY + x) = RD(0xA6ACu + y);
    ++R(O_FLAGS + x);
}

static void snake_man_air(Mm3Machine *m, uint8_t x)  /* @A5D8 */
{
    uint8_t y, d, o;
    unsigned s;
    if (mm3_move_vertical(m, x, 0u)) {                /* @A5F8: down */
        if (R(O_ANIM + x) == 0x24u) { R(O_T2 + x) = 0x1Au; }
        R(O_T1 + x) = 0u;
        --R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x23u);
        R(O_FRAME + x) = (uint8_t)(R(O_FRAME + x) + 2u);
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_ANIM + x) != 0x24u) { (void)snake_step(m, x); }
    if (!(R(O_VY + x) & 0x80u)) { R(O_TIMER + x) = 0u; return; }
    if (R(O_ANIM + x) != 0x24u) {
        mm3_set_anim(m, x, 0x23u);
        ++R(O_FRAME + x);
        return;
    }
    if (R(O_T1 + x) != 0u) {                          /* @A618: the throw's pose */
        --R(O_T1 + x);
        if (R(O_FRAME + x) != 2u) { R(O_TIMER + x) = 0u; return; }
        if (R(O_TIMER + x) != 8u) { return; }
        --R(O_FRAME + x);
        R(O_TIMER + x) = 0u;
        return;
    }
    R(O_FRAME + x) = 2u;                              /* @A633: a snake thrown */
    R(O_TIMER + x) = 0u;
    d = R(O_DIR + x);                                 /* L07_A35D */
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
    R(O_DIR + x) = d;
    R(O_T1 + x) = 0x14u;
    R(z00) = x;
    if (mm3_free_slot_y(m, &y)) { return; }
    mm3_spawn_child(m, x, y, 0x52u);
    R(O_HIT + y) = 0xCBu;
    R(O_ID + y) = 0xBAu;
    R(O_VYSUB + y) = 0x44u;
    R(O_VY + y) = 3u;
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 4u);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_X + y) = R(O_X + x);
    d = R(O_DIR + x);
    mm3_face(m, x);
    R(O_DIR + y) = R(O_DIR + x);
    o = (uint8_t)(R(O_DIR + x) & 2u);
    s = (unsigned)R(O_X + y) + RD(0xA6AEu + o);
    R(O_X + y) = (uint8_t)s;
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + y) + RD(0xA6AFu + o) + (s >> 8));
    R(O_DIR + x) = d;
}

static void snake_man(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) { snake_man_air(m, x); return; }
    if (!mm3_move_vertical(m, x, 0u)) {               /* @A52C: falling */
        mm3_set_anim(m, x, 0x23u);
        ++R(O_FRAME + x);
        return;
    }
    if (R(O_ANIM + x) == 0x23u) {                     /* landed: the crouch */
        if (R(O_FRAME + x) == 1u) { R(O_FRAME + x) = 2u; R(O_TIMER + x) = 0u; return; }
        if (R(O_T2 + x) != 0u) { --R(O_T2 + x); R(O_TIMER + x) = 0u; return; }
        if (R(O_TIMER + x) != 4u) { return; }
    }
    (void)mm3_face_sprite(m, x);                      /* @A561: runs */
    if (R(O_ANIM + x) != 0x25u) { mm3_set_anim(m, x, 0x25u); }
    if (snake_step(m, x)) { snake_jump(m, x, 0u); return; }
    y = R(O_T0 + x);
    if (R(O_DIR + x) & 2u) {
        if (RD(0xA6A4u + y) < R(O_X + x)) { return; }
        c = 1;
    } else {
        if (RD(0xA6A4u + y) >= R(O_X + x)) { return; }
        c = 0;
    }
    R(O_T0 + x) = (uint8_t)((R(O_T0 + x) + 1u) & 3u);   /* @A594: at his mark */
    if (!(R(O_T0 + x) & 1u)) {
        R(O_DIR + x) ^= 3u;                           /* L07_A3D6 */
        R(O_SPRITE + x) ^= 0x40u;
    }
    for (y = 0x0Fu; y != 0u; --y) {
        if (!(R(O_FLAGS + 0x10u + y) & 0x80u)) { continue; }
        c = R(O_ID + 0x10u + y) >= 0xBAu;
        if (R(O_ID + 0x10u + y) == 0xBAu) { snake_jump(m, x, 0u); return; }
    }
    snake_jump(m, x, (uint8_t)((R(0xE4u) + R(0xE6u) + (unsigned)c) & 1u));
}

static int snake_side(Mm3Machine *m, uint8_t x)      /* L05_A908: along; a wall turns it */
{
    int c;
    R(O_ANIM + x) = 0x52u;
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x1Eu); } else { c = mm3_move_left(m, x, 0x1Fu); }
    if (c) { R(O_DIR + x) ^= 0x0Cu; }
    return c;
}

static void snake(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t d, a;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* thrown: falls to the floor */
        if (!mm3_move_vertical(m, x, 0x12u)) { return; }
        R(O_VXSUB + x) = 0u;
        R(O_VYSUB + x) = 0u;
        R(O_VX + x) = 2u;
        R(O_VY + x) = 2u;
        mm3_face(m, x);
        R(O_DIR + x) |= 4u;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_DIR + x) & 8u)) {
        c = mm3_move_down(m, x, 0x12u);
        R(O_ANIM + x) = 0x53u;
    } else {
        c = mm3_move_up(m, x, 0x13u);
        R(O_ANIM + x) = 0x54u;
    }
    if (c) {                                          /* @A8F6: on a surface */
        if (R(O_DIR + x) & 8u) {
            mm3_set_anim(m, x, 0x59u);
            R(O_ID + x) = 0u;
            return;
        }
        (void)snake_side(m, x);
        return;
    }
    d = R(O_DIR + x);                                 /* off an edge: round the corner */
    if ((d & 0x0Cu) != 8u) { R(O_DIR + x) = (uint8_t)(d ^ 3u); }
    a = R(O_ANIM + x);
    c = snake_side(m, x);
    R(O_ANIM + x) = a;
    R(O_DIR + x) = d;
    if (!c) { R(O_DIR + x) ^= 0x0Cu; }
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_snake(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x02: routine_02(m, x); return 1;
    case 0x03: routine_03(m, x); return 1;
    case 0x04: routine_04(m, x); return 1;
    case 0x08: routine_08(m, x); return 1;
    case 0x09: mm3_object_move_y(m, x); return 1;       /* L1C_8DC8 */
    case 0x0A: case 0x3D: routine_0a(m, x); return 1;
    case 0x14: routine_14(m, x); return 1;
    case 0x15: case 0x16: routine_15(m, x); return 1;
    case 0x4E: routine_4e(m, x); return 1;
    case 0x6A: routine_6a(m, x); return 1;
    case 0x89: routine_89(m, x, c); return 1;
    case 0x8F: drift_xy(m, x); return 1;                /* L1D_BB34 */
    case 0xBA: snake(m, x); return 1;
    case 0xD4: snake_man(m, x); return 1;
    default: return 0;
    }
}
