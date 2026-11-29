/* mm3_enemies_shadow.c -- Shadow Man's stage's enemies and Shadow Man
 * (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D and 6.  Labels
 * are MM3's addresses (tools/mm3_dis.py). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- routine $34 (L1D_B4C4): hops along; a shot turns it to a burst ($39) ----------------- */

static void routine_34(Mm3Machine *m, uint8_t x)
{
    R(0x0Fu) = (uint8_t)((R(0x0Fu) << 1) | (unsigned)mm3_move_vertical(m, x, 0x1Au));
    if (!mm3_shot_hit(m, x)) {
        (void)mm3_sfx_queue(m, 0x18u, x);
        R(O_FLAGS + R(0x10u)) = 0u;
        mm3_set_anim(m, x, 0x71u);
        R(O_T0 + x) = 0u;
        R(O_ID + x) = 0x39u;
        return;
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x1Cu); } else { (void)mm3_move_left(m, x, 0x1Du); }
    if (!(R(0x0Fu) & 1u)) { return; }
    if (R(0x10u) & 0x10u) {                           /* a wall: a hop, the fourth turns it */
        mm3_set_anim(m, x, 0x52u);
        if (++R(O_T0 + x) != 4u) {
            R(O_VYSUB + x) = 0x29u;
            R(O_VY + x) = 0x05u;
            return;
        }
        R(O_DIR + x) ^= 3u;
    }
    if (R(O_ANIM + x) != 0x51u) { mm3_set_anim(m, x, 0x51u); }
    R(O_T0 + x) = 0u;
}

/* ---- routines $4B, $4A (L1D_B540): the lamp -- near it the room dims ($1C) ---------------- */

static void lamp_off(Mm3Machine *m)                  /* @B54A */
{
    R(0x95u) = 0u;
    R(0x72u) = 0u;
    R(0x1Du) = 0x30u;
    R(0x1Eu) = 0xF0u;
    R(0x1Cu) = 0xFFu;
}

static void routine_4b(Mm3Machine *m, uint8_t x)
{
    int c;
    if (!(R(O_SPRITE + x) & 0x80u)) {
        R(O_FLAGS + x) = 0u;
        lamp_off(m);
        return;
    }
    R(O_SPRITE + x) |= 0x08u;
    (void)mm3_weapon_hit_body(m, x);
    if (R(O_HP + x) == 0u) { lamp_off(m); return; }
    if (R(O_FRAME + x) == 0u && R(O_TIMER + x) == 1u) { R(O_TIMER + x) = 0u; }
    if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) { return; }
    if (mm3_dist_x(m, x, &c) >= 0x61u) { return; }
    ++R(O_FLAGS + x);
    ++R(O_FRAME + x);
    R(O_T0 + x) = 0x3Cu;
    if (R(O_ID + x) & 1u) {
        R(O_VXSUB + x) = 0x40u;
        R(O_VX + x) = 0u;
    }
    R(0x1Cu) = 0xFFu;
    R(0x1Du) = 0x10u;
    R(0x1Eu) = 0x10u;
    R(0x95u) = 0u;
    --R(O_T0 + x);
}

/* ---- routine $49 (L1D_B5CC): drops, then loops by a table of speeds ----------------------- */

static void routine_49(Mm3Machine *m, uint8_t x)
{
    int c;
    unsigned s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        uint8_t a;
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 3u;
        if (mm3_dist_x(m, x, &c) >= 0x64u) { return; }
        a = (uint8_t)(R(0xE4u) + R(0xE5u));           /* (the CMP's carry: clear) */
        R(0xE5u) = a;
        R(O_T2 + x) = RD(0xB6E4u + (a & 3u));
        ++R(O_FLAGS + x);
        R(O_SPRITE + x) ^= 0x04u;
        return;
    }
    if (R(O_T3 + x) == 0u) {
        if (R(O_T2 + x) != 0u) {
            --R(O_T2 + x);
            mm3_add_vy(m, x);
            return;
        }
        mm3_set_anim(m, x, 0x4Du);
        ++R(O_T3 + x);
        R(O_T2 + x) = 0x10u;
        return;
    }
    if (R(O_FRAME + x) >= 2u) {
        R(O_FRAME + x) = 3u;
        R(O_TIMER + x) = 0u;
    }
    if (R(O_FLAGS + x) & 2u) {                        /* @B6BC */
        if (--R(O_T2 + x) == 0u) {
            --R(O_FLAGS + x);
            R(O_T2 + x) = 0x10u;
        }
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0u;
        mm3_add_vy(m, x);
        return;
    }
    if (R(O_T0 + x) == 0u) {
        uint8_t y = (uint8_t)(RD(0xB6D6u + R(O_T1 + x)) << 1);
        R(O_VYSUB + x) = RD(0x8F4Au + y);
        R(O_VY + x) = RD(0x8F4Bu + y);
        R(O_VXSUB + x) = RD(0x8F6Au + y);
        R(O_VX + x) = RD(0x8F6Bu + y);
        if (R(O_VX + x) & 0x80u) {                    /* the speed made positive */
            s = (unsigned)(R(O_VXSUB + x) ^ 0xFFu) + 1u;
            R(O_VXSUB + x) = (uint8_t)s;
            R(O_VX + x) = (uint8_t)((R(O_VX + x) ^ 0xFFu) + (s >> 8));
        }
        if (++R(O_T1 + x) == 7u) {
            R(O_DIR + x) ^= 3u;
            ++R(O_FLAGS + x);
            R(O_T1 + x) = 0u;
        }
        R(O_T0 + x) = 5u;
    }
    --R(O_T0 + x);
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(O_VY + x) + (s >> 8));
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
}

/* ---- Shadow Man (routines $C3/$C8, bank 6 L06_A698) and his blades ($C6, L06_A8E0) ---------- */

static void shadow_hop(Mm3Machine *m, uint8_t x)     /* L06_A84C (the carry: landed) */
{
    uint8_t a = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);
    R(0xE5u) = a;
    a &= 3u;
    R(O_VYSUB + x) = RD(0xA868u + a);
    R(O_VY + x) = RD(0xA86Cu + a);
    R(O_T2 + x) = RD(0xA870u + a);
}

static void shadow_blades(Mm3Machine *m, uint8_t x)  /* L06_A874 */
{
    uint8_t y, i;
    R(z01) = 0u;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x18u);
        R(O_HP + y) = 0u;
        mm3_spawn_child(m, x, y, 0x42u);
        R(O_HIT + y) = 0x80u;
        R(O_ID + y) = 0xC6u;
        R(0x03u) = x;
        i = (uint8_t)(R(z01) << 1);
        R(O_VYSUB + y) = RD(0xA8D8u + i);
        R(O_VY + y) = RD(0xA8D9u + i);
        R(O_VXSUB + y) = RD(0xA8DCu + i);
        R(O_VX + y) = RD(0xA8DDu + i);
        x = R(0x03u);
        ++R(z01);
    } while (R(z01) < 2u);
}

static void shadow_man(Mm3Machine *m, uint8_t x)
{
    int c;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* A6B5 */
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0u;
        R(O_T3 + x) = 0u;
        R(O_VXSUB + x) = 0x80u;
        R(O_VX + x) = 0u;
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        return;
    case 1:                                           /* A6D6: three hops */
        if (R(O_T1 + x) != 0u) {
            R(O_FRAME + x) = 1u;
            R(O_TIMER + x) = 0u;
            --R(O_T1 + x);
            return;
        }
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x24u); } else { (void)mm3_move_left(m, x, 0x25u); }
        mm3_set_anim(m, x, 0x40u);
        if (!mm3_move_vertical(m, x, 0x22u)) {
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 0u;
            return;
        }
        R(O_T1 + x) = 4u;
        shadow_hop(m, x);
        (void)mm3e_face_turn(m, x);
        if (++R(O_T0 + x) >= 3u) { ++R(O_FLAGS + x); }
        return;
    case 2:                                           /* A730: blades, or the slide */
        if (R(O_T2 + x) == 0u) {
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 0x41u);
            R(O_T1 + x) = 0u;
            return;
        }
        R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) + 2u);
        R(O_T0 + x) = 8u;
        R(O_T1 + x) = 0u;
        mm3_set_anim(m, x, 0x3Eu);
        R(O_ID + x) = 0xC8u;
        R(0x0370u) = R(O_X + x);                      /* slot $10: the slide's dust */
        R(0x0390u) = R(O_XSCR + x);
        R(0x03D0u) = R(O_Y + x);
        R(0x04F0u) = 0u;
        R(0x0490u) = 0u;
        R(0x0330u) = 0u;
        mm3_spawn_child(m, x, 0x10u, 0x5Au);
        R(O_HIT + x) = 0xC3u;
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 4u;
        mm3_face(m, x);
        return;
    case 3:                                           /* A793: the blades thrown */
        if (R(O_T1 + x) == 0u) {
            if (R(O_FRAME + x) != 0u) { return; }
            (void)mm3e_face_turn(m, x);
            shadow_blades(m, x);
            R(O_T0 + x) = 0x14u;
            R(O_T1 + x) = 0xFFu;
            return;
        }
        if (R(O_FRAME + x) == 0u) {
            if (--R(O_T0 + x) != 0u) {
                R(O_FRAME + x) = 0u;
                R(O_TIMER + x) = 0u;
                return;
            }
            (void)mm3_sfx_queue(m, 0x2Eu, x);
            R(O_FRAME + x) = 1u;
            R(O_TIMER + x) = 0u;
            return;
        }
        if (R(O_TIMER + x) & 8u) { ++R(O_FRAME + x); }
        if (R(O_FRAME + x) == 6u) { R(O_FLAGS + x) = 0xC0u; }
        return;
    case 4:                                           /* A7EE: the slide */
        if (R(O_T1 + x) != 0u && --R(O_T0 + x) == 0u) { goto stand; }
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x24u); } else { c = mm3_move_left(m, x, 0x25u); }
        if (c) { goto stand; }
        if (R(O_T1 + x) != 0u) { return; }
        if (mm3_dist_x(m, x, &c) >= 8u) { return; }
        ++R(O_T1 + x);
        return;
stand:
        mm3_set_anim(m, x, 0x3Du);
        R(O_FLAGS + x) = 0xC0u;
        R(O_HIT + x) = 0xCAu;
        (void)mm3e_face_turn(m, x);
        R(O_ID + x) = 0xC3u;
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

static void shadow_blade(Mm3Machine *m, uint8_t x)
{
    unsigned s;
    uint8_t hi;
    if (R(O_ANIM + x) == 0x42u) {
        if (R(O_FRAME + x) != 6u) { return; }
        mm3_set_anim(m, x, 0x43u);
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x0Eu);
    }
    hi = (R(O_VY + x) & 0x80u) ? 0xFFu : 0u;
    R(z02) = hi;
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) + R(O_VY + x) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    if ((uint8_t)(R(O_YSCR + x) + hi + (s >> 8)) != 0u) { R(O_FLAGS + x) = 0u; return; }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_shadow(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    (void)c;
    switch (id) {
    case 0x34: routine_34(m, x); return 1;
    case 0x49: routine_49(m, x); return 1;
    case 0x4A: case 0x4B: routine_4b(m, x); return 1;   /* ($4A: Wily 3's, the same lamp, L1D_B540) */
    case 0xC3: case 0xC8: shadow_man(m, x); return 1;
    case 0xC6: shadow_blade(m, x); return 1;
    default: return 0;
    }
}
