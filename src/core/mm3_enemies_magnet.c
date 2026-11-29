/* mm3_enemies_magnet.c -- Magnet Man's stage's enemies and Magnet Man
 * (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D and 6.  Labels
 * are MM3's addresses (tools/mm3_dis.py). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- routine $05 (L1C_9DB4): its shots $1B and its bomb $0C (L1C_9F12) -------------------- */

static void shots_05(Mm3Machine *m, uint8_t x)       /* L1C_9E46: two, back to back */
{
    uint8_t y;
    R(z01) = 0u;
    do {
        uint8_t o;
        unsigned s;
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0x9EA5u + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0x9EA6u + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 4u);
        R(O_VXSUB + y) = 0x80u;
        R(O_VX + y) = 0x01u;
        mm3_spawn_child(m, x, y, 0x73u);
        R(O_ID + y) = 0x1Bu;
        R(O_HIT + y) = 0x8Bu;
        R(O_HP + y) = 0u;
        R(O_DIR + x) ^= 3u;
        ++R(z01);
    } while (R(z01) < 2u);
}

static void bomb_05(Mm3Machine *m, uint8_t x)        /* L1C_9EA9: lobbed at him */
{
    int c;
    uint8_t y, i, d;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    mm3_spawn_child(m, x, y, 0x73u);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0x0Cu;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x10u);
    R(O_YSCR + y) = R(O_YSCR + x);
    R(O_DIR + y) = R(O_DIR + x);
    d = mm3_dist_x(m, x, &c);
    R(z00) = x;
    for (i = 3u; i != 0u; --i) {
        if (d < RD(0x9F06u + i)) { break; }
    }
    R(O_VXSUB + y) = RD(0x9F0Au + i);
    R(O_VX + y) = RD(0x9F0Eu + i);
}

static void routine_05(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0x1Eu;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (mm3_dist_x(m, x, &c) < 0x50u) {
            if (R(O_T2 + x) == 0u) {
                mm3_set_anim(m, x, 0x5Au);
                mm3_face(m, x);
                bomb_05(m, x);
                R(O_T2 + x) = 0x1Eu;
                return;
            }
            if (--R(O_T2 + x) == 0u && ++R(O_T3 + x) >= 2u) {
                R(O_T3 + x) = 0u;
                R(O_T2 + x) = 0x78u;
                ++R(O_FLAGS + x);
                return;
            }
        }
    } else if (--R(O_T2 + x) == 0u) {
        --R(O_FLAGS + x);
    }
    if (--R(O_T0 + x) == 0u) {                        /* @9E0C */
        shots_05(m, x);
        R(O_T0 + x) = 0x1Eu;
        if (++R(O_T1 + x) >= 3u) {
            R(O_T0 + x) = 0x5Au;
            R(O_T1 + x) = 0u;
        }
    }
    if (R(O_ANIM + x) == 0x5Au && (R(O_TIMER + x) | R(O_FRAME + x)) == 0u) { mm3_set_anim(m, x, 0x59u); }
}

void mm3e_bomb_0c(Mm3Machine *m, uint8_t x)          /* L1C_9F12 */
{
    uint8_t y;
    int c = mm3_move_vertical(m, x, 0x12u);
    if (!c) {
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x1Eu); } else { c = mm3_move_left(m, x, 0x1Fu); }
        if (!c) { return; }
    }
    if (R(O_ID + x) == 0x0Cu) {                       /* it bursts */
        R(O_ID + x) = 0u;
        mm3_set_anim(m, x, (R(0xB3u) & 0x80u) ? 0x59u : 0x71u);
        return;
    }
    R(O_FLAGS + x) = 0u;                              /* @9F6C: into four */
    R(z01) = 0u;
    R(O_SPAWN + x) = 0xFFu;
    do {
        uint8_t o, i;
        unsigned s;
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        o = (uint8_t)(R(O_DIR + x) & 2u);
        s = (unsigned)R(O_X + x) + RD(0xA731u + o);
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + x) + RD(0xA732u + o) + (s >> 8));
        R(O_X + y) = (uint8_t)s;
        R(O_Y + y) = R(O_Y + x);
        mm3_spawn_child(m, x, y, 0x5Bu);
        R(O_ID + y) = 0x0Cu;
        R(O_HIT + y) = 0x8Bu;
        R(O_HP + y) = 0u;
        R(z02) = x;
        i = R(z01);
        R(O_DIR + y) = RD(0x9FE3u + i);
        R(O_VYSUB + y) = RD(0x9FE7u + i);
        R(O_VY + y) = RD(0x9FEBu + i);
        R(O_VXSUB + y) = RD(0x9FEFu + i);
        R(O_VX + y) = RD(0x9FF3u + i);
        x = R(z02);
        ++R(z01);
    } while (R(z01) < 4u);
}

/* ---- routine $07 (L1D_B47C) ------------------------------------------------------------- */

static void routine_07(Mm3Machine *m, uint8_t x)
{
    int c;
    (void)mm3_move_vertical(m, x, 8u);
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x1Au); } else { c = mm3_move_left(m, x, 0x1Bu); }
    if (c) { R(O_DIR + x) ^= 3u; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (mm3_dist_x(m, x, &c) < 0x10u) { ++R(O_FLAGS + x); }
        return;
    }
    if (mm3_dist_x(m, x, &c) < 0x30u) { return; }
    R(O_DIR + x) ^= 3u;
    --R(O_FLAGS + x);
}

/* ---- routine $1A (L1C_9ABB): the magnet that lifts him (his state 5) ---------------------- */

static void routine_1a(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t d;
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    (void)mm3_dist_y(m, x, &c);
    if (c && (d = mm3_dist_x(m, x, &c)) < 0x10u) {    /* over him */
        if (R(0x30u) < 2u) {                          /* caught */
            R(0x30u) = 5u;
            R(0x34u) = x;
            R(0x05C0u) = 0x07u;
            R(0x05E0u) = 0u;
            R(0x05A0u) = 0u;
            R(0x32u) = 0u;
            R(O_T0 + x) = R(0x03C0u);
            if (R(0x0460u) & 0x80u) {
                R(0x0440u) = 0x55u;
                R(0x0460u) = 0u;
            }
            return;
        }
        if (R(0x30u) == 5u && x == R(0x34u) && (uint8_t)(R(O_T0 + x) - R(0x03C0u)) >= 0x20u) {
            R(0x0440u) = 0u;                          /* up far enough: held */
            R(0x0460u) = 0u;
            R(0x35u) = R(O_DIR + x);
        }
        return;
    }
    if (R(0x30u) == 5u && x == R(0x34u)) {            /* @9B2B: let go */
        R(0x0440u) = 0xABu;
        R(0x0460u) = 0xFFu;
        R(0x30u) = 0u;
    }
}

/* ---- routine $23 (L1C_9D84): a magnet pulling him along --------------------------------- */

static void routine_23(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t d;
    if (mm3_dist_y(m, x, &c) >= 0x1Cu) { return; }
    d = mm3_dist_x(m, x, &c);
    R(z00) = (uint8_t)((R(z00) >> 1) | (c ? 0x80u : 0u));   /* ROR: he is right of it */
    if (d >= 0x68u) { return; }
    if (!(R(O_SPRITE + x) & 0x40u)) {
        if (R(z00) & 0x80u) { return; }
        R(0x36u) = 1u;
    } else {
        if (!(R(z00) & 0x80u)) { return; }
        R(0x36u) = 2u;
    }
    R(0x37u) = 0u;
    R(0x38u) = 1u;
}

/* ---- routine $73 (L1C_9194): it sends homing pieces ($75) ------------------------------- */

static void routine_73(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    (void)mm3_move_vertical(m, x, 0x1Eu);
    if (R(O_ANIM + x) == 0xBCu) {
        if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
        R(z00) = 0u;                                  /* L1C_9286: its pieces out */
        R(z01) = 0x80u;
        for (y = 0x1Fu; y != 0x0Fu; --y) {
            if ((R(O_FLAGS + y) & 0x80u) && R(O_SPAWN + y) == R(z01)) { ++R(z00); }
        }
        R(O_T2 + x) = R(z00) ? 0xFFu : 0u;
        if (R(O_T2 + x) == 0u) {
            --R(O_ANIM + x);
            if (!mm3_free_slot_y(m, &y)) {
                R(O_X + y) = R(O_X + x);
                R(O_XSCR + y) = R(O_XSCR + x);
                R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x18u);   /* SBC #$17, the carry clear */
                mm3_spawn_child(m, x, y, 0xBDu);
                R(O_ID + y) = 0x75u;
                R(O_HIT + y) = 0xC0u;
                R(O_HP + y) = 1u;
                R(O_SPAWN + y) = 0x80u;
                R(O_DIR + y) = 0u;
                R(O_VXSUB + y) = 0u;
                R(O_VX + y) = 0u;
                R(O_VYSUB + y) = 0u;
                R(O_T2 + y) = 0u;
                R(O_VY + y) = 0xFEu;
                R(O_T0 + y) = 8u;
                R(O_T1 + y) = 8u;
            }
            R(O_T0 + x) = 0u;
            return;
        }
    }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* @9209 */
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x20u); } else { c = mm3_move_left(m, x, 0x21u); }
        if (c) { R(O_DIR + x) ^= 3u; }
        if (mm3_dist_x(m, x, &c) < 0x30u) {
            R(O_T1 + x) = 0x3Cu;
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 0xC2u);
            return;
        }
        R(O_HIT + x) = 0xCAu;
        if (++R(O_T0 + x) == 0x1Eu) { mm3_set_anim(m, x, 0xBCu); }
        return;
    }
    (void)mm3_dist_y(m, x, &c);                       /* @9256 */
    R(O_HIT + x) = c ? 0xCAu : 0xDBu;
    if (R(O_T1 + x) != 0u && --R(O_T1 + x) != 0u) { return; }
    if (mm3_dist_x(m, x, &c) < 0x30u) { return; }
    --R(O_FLAGS + x);
    mm3_set_anim(m, x, 0xBBu);
    mm3_face(m, x);
    R(O_T0 + x) = 0u;
}

/* ---- Magnet Man (routine $C1, bank 6 L06_A24E) and his missiles ($C4, L06_A472) ------------ */

static void mag_face(Mm3Machine *m, uint8_t x)       /* L06_A3FC */
{
    mm3_face(m, x);
    if (R(O_DIR + x) & 1u) { R(O_SPRITE + x) |= 0x40u; } else { R(O_SPRITE + x) &= 0xBFu; }
}

static void mag_missile(Mm3Machine *m, uint8_t x)    /* L06_A425 */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = (uint8_t)(R(O_X + x) + RD(0xA470u + (R(O_DIR + x) & 1u)));
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_YSCR + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VYSUB + x) = 0u;                              /* (his own: the ROM's STA $0440,X) */
    R(O_VX + y) = 4u;
    R(O_VY + y) = 4u;
    mm3_spawn_child(m, x, y, 0x4Du);
    R(O_HIT + y) = 0x80u;
    R(O_ID + y) = 0xC4u;
}

static void magnet_man(Mm3Machine *m, uint8_t x, int c)
{
    int cc;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* A26B: three hops */
        if (R(O_T1 + x) != 0u) { --R(O_T1 + x); return; }
        R(O_FLAGS + x) |= 0x40u;
        if (R(O_T3 + x) & 1u) {
            R(O_SPRITE + x) |= 0x40u;
            mm3_add_vx(m, x);
        } else {
            R(O_SPRITE + x) &= 0xBFu;
            mm3_sub_vx(m, x);
        }
        if (!mm3_move_vertical(m, x, 0x22u)) { mm3_set_anim(m, x, 0x20u); return; }
        {
            uint8_t y = R(O_T0 + x);
            R(O_VYSUB + x) = RD(0xA419u + y);
            R(O_VY + x) = RD(0xA41Cu + y);
            R(O_VXSUB + x) = RD(0xA41Fu + y);
            R(O_VX + x) = RD(0xA422u + y);
        }
        mm3_set_anim(m, x, 0x1Fu);
        R(O_T1 + x) = 4u;
        if (++R(O_T0 + x) >= 3u) {
            ++R(O_FLAGS + x);
            R(O_T0 + x) = 0u;
            R(O_VYSUB + x) = 0x3Cu;
            R(O_VY + x) = 0x09u;
        }
        return;
    case 1:                                           /* A2EB: which next */
        {
            uint8_t a = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
            R(0xE4u) = a;
            if (!(a & 1u)) { ++R(O_FLAGS + x); return; }
        }
        R(O_FLAGS + x) = 0xC4u;
        R(O_T2 + x) = 0xF0u;
        mm3_set_anim(m, x, 0x1Eu);
        mag_face(m, x);
        return;
    case 2:                                           /* A30C: up, three missiles */
        if (R(O_ANIM + x) != 0x21u) {
            mm3_set_anim(m, x, 0x20u);
            (void)mm3_move_vertical(m, x, 0x23u);
            if (R(0x10u) & 0x10u) {
                mm3_set_anim(m, x, 0x21u);
                R(O_T1 + x) = 0u;
                R(O_T0 + x) = 6u;
            }
            return;
        }
        mag_face(m, x);
        if (--R(O_T0 + x) != 0u) { return; }
        R(O_T0 + x) = 6u;
        if (R(O_FRAME + x) != 1u) { return; }
        mag_missile(m, x);
        (void)mm3_sfx_queue(m, 0x2Au, x);
        if (++R(O_T1 + x) < 3u) { return; }
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0u;
        R(O_T2 + x) = 0x1Eu;
        mm3_set_anim(m, x, 0x20u);
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0x06u;
        return;
    case 3:                                           /* A376: down */
        if (R(O_T0 + x) == 0u) {
            if (--R(O_T2 + x) != 0u) { return; }
            ++R(O_T0 + x);
        }
        if (!mm3_move_down(m, x, 0x1Eu)) { return; }
        mm3_set_anim(m, x, 0x1Fu);
        mm3_fall_speed(m, x);
        R(O_T3 + x) ^= 1u;
        R(O_FLAGS + x) = 0xC0u;
        R(O_T0 + x) = 0u;
        return;
    case 4:                                           /* A3A5: the pull */
        if (mm3_dist_x(m, x, &cc) >= 0x18u) {
            R(0x36u) = (R(O_SPRITE + x) & 0x40u) ? 2u : 1u;
            R(0x37u) = 0u;
            R(0x38u) = 1u;
            if (R(O_FRAME + x) == 4u && R(O_TIMER + x) != 0u) { ++R(O_FRAME + x); }
            if (R(O_FRAME + x) == 6u && R(O_TIMER + x) != 0u) { R(O_FRAME + x) = 5u; }
            if (--R(O_T2 + x) != 0u) { R(O_HIT + x) = 0xAAu; return; }
        }
        R(O_FLAGS + x) = 0xC3u;                       /* @A3E8 */
        R(O_HIT + x) = 0xCAu;
        R(O_T0 + x) = 0xCAu;
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

static void mag_missile_fly(Mm3Machine *m, uint8_t x)
{
    int c;
    if (R(O_ANIM + x) != 0x51u) {
        if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
            if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
            if (mm3_dist_x(m, x, &c) >= 6u) { return; }
            mm3_set_anim(m, x, 0x51u);
        }
    }
    if (R(O_ANIM + x) == 0x59u) { return; }           /* @A49C: down on him */
    if (!mm3_move_down(m, x, 0x12u)) { return; }
    mm3_set_anim(m, x, 0x59u);
    ++R(O_FLAGS + x);
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_magnet(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x05: routine_05(m, x); return 1;
    case 0x07: routine_07(m, x); return 1;
    case 0x0C: mm3e_bomb_0c(m, x); return 1;
    case 0x1A: routine_1a(m, x); return 1;
    case 0x23: routine_23(m, x); return 1;
    case 0x73: routine_73(m, x); return 1;
    case 0xC1: magnet_man(m, x, c); return 1;
    case 0xC4: mag_missile_fly(m, x); return 1;
    default: return 0;
    }
}
