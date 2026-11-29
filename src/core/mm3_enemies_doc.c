/* mm3_enemies_doc.c -- the Doc Robot stages (docs/MM3_PORT_PLAN.md, N6):
 * the Doc Robots ($90-$97: the shell that arrives, becomes one of eight
 * bosses -- $A0-$A3 in bank 4, $B0-$B3 in bank 5, MM2's masters' ways --
 * and their shots), and the four stages' new enemies.  Labels are MM3's
 * addresses (tools/mm3_dis.py); `c` carries the 6502's carry into an ADC
 * where the ROM hands it one. */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- shared ----------------------------------------------------------------------------- */

static void by_dir1(Mm3Machine *m, uint8_t x)       /* L04_A197: x its way (bit 0) */
{
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

static void by_dir2(Mm3Machine *m, uint8_t x)       /* L05_A554: x its way (bit 1) */
{
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
}

static void aim4(Mm3Machine *m, uint8_t x)          /* L05_A518: at him, speed 4 */
{
    R(z02) = 0u;
    R(0x03u) = 4u;
    mm3_aim(m, x);
    R(O_DIR + x) = R(0x0Cu);
}

static void pose1(Mm3Machine *m, uint8_t x)         /* L04_A377 */
{
    R(O_FRAME + x) = 1u;
    R(O_TIMER + x) = 0u;
}

/* The shot's x: the parent's plus $A13A by bit 0 of its way (8 bits). */
static void shot_at(Mm3Machine *m, uint8_t x, uint8_t y)
{
    R(z00) = y;
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = (uint8_t)(R(O_X + x) + RD(0xA13Au + (R(O_DIR + x) & 1u)));
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 0u;
}

/* ---- the Doc Robot ($90-$97, L1D_B6E8) and the body that comes down ($61, L1D_B7C9) -------- */

static void doc_robot(Mm3Machine *m, uint8_t x)
{
    uint8_t y, k;
    int i;
    R(O_TIMER + x) = 0u;
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) {             /* the bar full: the boss he is */
        if (R(0xB0u) != 0x9Cu) { return; }
        R(O_FLAGS + x) |= 0x40u;
        R(z00) = x;
        k = (uint8_t)(R(O_ID + x) & 7u);
        R(O_ID + x) = RD(0xB7FBu + k);
        R(O_HIT + x) = 0xCAu;
        R(O_HP + x) = 0x1Cu;
        R(O_VXSUB + x) = RD(0xB843u + k);
        R(O_VX + x) = RD(0xB84Bu + k);
        mm3_fall_speed(m, x);
        R(zchr_bank_data + 5u) = RD(0xB81Bu + k);
        mm3_chr_bankswitch_update(m);
        R(O_FLAGS + x) = 0xC0u;
        for (i = 0; i < 4; ++i) {
            R(0x061Cu + (unsigned)i) = RD(0xB823u + (unsigned)(k * 4u + (unsigned)i));
            R(0x063Cu + (unsigned)i) = R(0x061Cu + (unsigned)i);
        }
        R(zpalette_update_flag) = 0xFFu;
        return;
    }
    R(0x30u) = 9u;                                    /* L1D_B7DF: Mega Man waits, the bar fills */
    R(0xB0u) = 0x80u;
    R(0x5Au) = 0x80u;
    R(0xB3u) = 0x8Eu;
    mm3_music_queue(m, 0x0Cu, x);
    ++R(O_FLAGS + x);
    (void)mm3_free_slot_y(m, &y);                     /* (no test) */
    R(O_ID + y) = 0x61u;
    R(O_T1 + y) = R(O_Y + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = 0x10u;
    R(O_VYSUB + y) = 0x80u;
    R(O_HIT + y) = 0x80u;
    R(O_VY + y) = 0u;
    R(z00) = x;
    k = (uint8_t)(R(O_ID + x) & 7u);
    mm3_spawn_child(m, x, y, RD(0xB7F3u + k));
    R(zchr_bank_data + 5u) = RD(0xB803u + k);
    R(0x061Cu) = 0x0Fu;
    R(0x061Du) = 0x0Fu;
    R(0x063Cu) = 0x0Fu;
    R(0x063Du) = 0x0Fu;
    R(0x061Eu) = RD(0xB80Bu + k * 2u);
    R(0x063Eu) = R(0x061Eu);
    R(0x061Fu) = RD(0xB80Cu + k * 2u);
    R(0x063Fu) = R(0x061Fu);
    R(zpalette_update_flag) = 0xFFu;
    mm3_chr_bankswitch_update(m);
}

static void doc_body(Mm3Machine *m, uint8_t x)
{
    mm3_add_vy(m, x);
    if (R(O_Y + x) != R(O_T1 + x)) { R(0xB0u) = 0x80u; return; }
    R(O_FLAGS + x) = 0u;
}

/* ---- $A0 (L04_A030): runs, jumps the walls; stops time (Mega Man's state 7) and fires ----- */

static void spawn_a4(Mm3Machine *m, uint8_t x)      /* L04_A0F5 */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    shot_at(m, x, y);
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 8u;
    mm3_spawn_child(m, x, y, 0x58u);
    R(O_HIT + y) = 0x8Bu;
    R(O_ID + y) = 0xA4u;
}

static void time_stop(Mm3Machine *m)                 /* L04_A1B4: the screen held */
{
    int y;
    for (y = 0x68; y >= 0; y -= 4) {
        unsigned i;
        for (i = 0u; i < 4u; ++i) { R(0x0200u + (unsigned)y + i) = RD(0xA1E4u + (unsigned)y + i); }
    }
    if (R(0x30u) == 0x0Eu) { return; }
    R(0x30u) = 7u;
    R(0x0500u) = 0x1Eu;
}

static void doc_a0(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x60u;
        R(O_T1 + x) = 8u;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        c = mm3_move_vertical(m, x, 0x1Eu);
        R(0x0Fu) = (uint8_t)(R(0x0Fu) << 1 | (unsigned)c);
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x20u); } else { (void)mm3_move_left(m, x, 0x21u); }
        if (!(R(0x0Fu) & 1u)) { return; }
        if (--R(O_T0 + x) == 0u) {
            mm3_set_anim(m, x, 6u);
            ++R(O_FLAGS + x);
            return;
        }
        if (R(0x10u) & 0x10u) {                       /* a wall: jump it */
            mm3_set_anim(m, x, 3u);
            R(O_VYSUB + x) = 0x9Eu;
            R(O_VY + x) = 4u;
            mm3_face(m, x);
            return;
        }
        if (R(O_ANIM + x) != 5u) { mm3_set_anim(m, x, 5u); }
        return;
    }
    if (R(O_ANIM + x) == 6u) {
        if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
        time_stop(m);
        mm3_set_anim(m, x, 2u);
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        return;
    }
    if (--R(O_T1 + x) != 0u) { return; }
    R(O_T1 + x) = 8u;
    spawn_a4(m, x);
    if (++R(O_T0 + x) < 6u) { return; }
    mm3_set_anim(m, x, 5u);
    R(O_T0 + x) = 0x60u;
    --R(O_FLAGS + x);
    if (R(0x30u) != 0x0Eu) { R(0x30u) = 0u; }
}

static void shot_a4(Mm3Machine *m, uint8_t x, int c) /* L04_A13C */
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T2 + x) = 0u;
        ++R(O_FLAGS + x);
        if (mm3_dist_x(m, x, &c) >= 0x18u) {          /* aimed near him, at random */
            R(O_T0 + x) = R(O_Y);
            R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);   /* the CMP's carry */
            R(O_Y) = (uint8_t)(R(O_Y + x) + RD(0xA1A4u + (R(0xE4u) & 0x0Fu)));
            R(z02) = 0u;
            R(0x03u) = 8u;
            mm3_aim(m, x);
            R(O_DIR + x) = R(0x0Cu);
            R(O_Y) = R(O_T0 + x);
            ++R(O_T2 + x);
        }
    }
    if (R(O_T2 + x) != 0u) {
        if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    }
    by_dir1(m, x);
}

/* ---- $A1 (L04_A250, six states by $0300): drops shots from above, then its own ------------ */

static void spawn_a9(Mm3Machine *m, uint8_t x)      /* L04_A382: a marker ($04C0 = $80) */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_ID + y) = 0xA9u;
    mm3_spawn_child(m, x, y, 0x1Bu);
    R(O_HIT + y) = 0xADu;
    R(O_SPAWN + y) = 0x80u;
    R(O_VX + y) = 4u;
}

static void spawn_a5(Mm3Machine *m, uint8_t x)      /* L04_A3C1 */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 0u;
    R(O_VYSUB + y) = 0u;
    mm3_spawn_child(m, x, y, 0x12u);
    R(O_HIT + y) = 0x8Bu;
    R(O_VY + y) = 4u;
    R(O_ID + y) = 0xA5u;
}

static void spawn_a6(Mm3Machine *m, uint8_t x)      /* L04_A3FB: four, from the top */
{
    uint8_t y;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(O_DIR + y) = 2u;
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = 0x20u;
        R(O_HP + y) = 0u;
        mm3_spawn_child(m, x, y, 0x12u);
        R(O_HIT + y) = 0x8Bu;
        R(O_VXSUB + y) = 0x62u;
        R(O_VYSUB + y) = 0x62u;
        R(O_VX + y) = 1u;
        R(O_VY + y) = 1u;
        R(O_ID + y) = 0xA6u;
        R(z01) = x;
        R(O_X + y) = RD(0xA449u + R(z00));
    } while (++R(z00) < 4u);
}

static void doc_a1(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* L04_A26F */
        R(O_VYSUB + x) = 0x9Eu;
        R(O_VY + x) = 4u;
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x12u;
        R(O_T3 + x) = 0x60u;
        spawn_a9(m, x);
        return;
    case 1:                                           /* L04_A292 */
        if (--R(O_T0 + x) == 0u) {
            R(O_T0 + x) = 0x12u;
            spawn_a5(m, x);
            if (++R(O_T1 + x) >= 4u) {
                R(O_T1 + x) = 0x2Eu;
                ++R(O_FLAGS + x);
            }
        }
        pose1(m, x);
        return;
    case 2:                                           /* L04_A2B5 */
        if (--R(O_T1 + x) != 0u) { pose1(m, x); return; }
        R(z00) = 0u;
        spawn_a6(m, x);
        ++R(O_FLAGS + x);
        R(O_T2 + x) = 0x24u;
        return;
    case 3:                                           /* L04_A2CA */
        pose1(m, x);
        if (--R(O_T2 + x) != 0u) { return; }
        R(O_T2 + x) = 0x0Fu;
        ++R(O_FLAGS + x);
        R(z00) = 0x80u;
        for (y = 0x1Fu; y != 0x0Fu; --y) {            /* the marker becomes a shot ($3C) */
            if ((R(O_FLAGS + y) & 0x80u) && R(O_SPAWN + y) == 0x80u) {
                R(O_ID + y) = 0x3Cu;
                R(O_HIT + y) = 0x8Du;
                return;
            }
        }
        return;
    case 4:                                           /* L04_A2FD */
        if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return; }
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x20u); } else { (void)mm3_move_left(m, x, 0x21u); }
        if (mm3_move_vertical(m, x, 0x1Eu)) {
            R(O_VYSUB + x) = 0x9Eu;
            R(O_VY + x) = 4u;
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 0x1Du);
            return;
        }
        if (R(O_ANIM + x) != 0x1Du || (R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
        mm3_set_anim(m, x, 3u);
        return;
    case 5:                                           /* L04_A346 */
        if (R(O_FRAME + x) == 1u) { R(O_FRAME + x) = 1u; R(O_TIMER + x) = 0u; }
        if (--R(O_T3 + x) != 0u) { return; }
        R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) - 4u);
        R(O_T3 + x) = 0x60u;
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        spawn_a9(m, x);
        return;
    default:
        (void)MM3_FAULT(m);                                  /* the table has six */
        return;
    }
}

static void shot_a5(Mm3Machine *m, uint8_t x)       /* L04_A44D: up and off */
{
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
    mm3_sub_vy(m, x);
    if (R(O_Y + x) < 4u) { R(O_FLAGS + x) = 0u; }
}

static void shot_a6(Mm3Machine *m, uint8_t x)       /* L04_A465: down, zigzag */
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0x0Fu;
        ++R(O_FLAGS + x);
    }
    by_dir1(m, x);
    mm3_add_vy(m, x);
    if (--R(O_T0 + x) != 0u) { return; }
    R(O_DIR + x) ^= 3u;
    R(O_T0 + x) = 0x0Fu;
}

/* ---- $A2 (L04_A49A): paces the room; B from Mega Man makes it jump, firing $A7 down ------- */

static void jump_a599(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t y;
    R(O_VYSUB + x) = 0x88u;
    R(O_VY + x) = 7u;
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    y = (uint8_t)(R(0xE5u) & 3u);
    R(O_VXSUB + x) = RD(0xA5B9u + y);
    R(O_VX + x) = RD(0xA5BDu + y);
}

static int turn_keep(Mm3Machine *m, uint8_t x)      /* face him, the way ($0540) kept; the sprite turned */
{
    uint8_t d;
    R(O_T2 + x) = R(O_DIR + x);
    d = R(O_DIR + x);
    mm3_face(m, x);
    if (d != R(O_DIR + x)) { R(O_SPRITE + x) ^= 0x40u; }
    return 0;
}

static void spawn_a7(Mm3Machine *m, uint8_t x)      /* L04_A5E3: one at a time */
{
    uint8_t y;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if (R(O_SPAWN + y) == 0x80u) { return; }
    }
    if (mm3_free_slot_y(m, &y)) { return; }
    shot_at(m, x, y);
    R(O_SPAWN + y) = 0x80u;
    mm3_spawn_child(m, x, y, 0x0Bu);
    R(O_HIT + y) = 0x80u;
    R(O_ID + y) = 0xA7u;
}

static void doc_a2(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_fall_speed(m, x);
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 5u);
        R(O_T1 + x) = 0x96u;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_DIR + x) & 1u) {
            (void)mm3_move_right(m, x, 0x20u);
            if (R(O_X + x) >= 0xCCu) { R(O_DIR + x) ^= 3u; }
        } else {
            (void)mm3_move_left(m, x, 0x21u);
            if (R(O_X + x) < 0x34u) { R(O_DIR + x) ^= 3u; }
        }
        c = mm3_move_vertical(m, x, 0x1Eu);
        if (R(O_T0 + x) == 0u) {
            if (!(R(zjoy1_pressed_bits) & 0x40u)) { return; }
            ++R(O_FLAGS + x);
            jump_a599(m, x, c);
            ++R(O_T0 + x);
            return;
        }
        if (--R(O_T1 + x) == 0u) {
            ++R(O_FLAGS + x);
            jump_a599(m, x, c);
            R(O_T1 + x) = 0x96u;
            return;
        }
        if (!(R(zjoy1_pressed_bits) & 0x40u)) { return; }
        ++R(O_FLAGS + x);
        jump_a599(m, x, c);
        return;
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x20u); } else { (void)mm3_move_left(m, x, 0x21u); }
    (void)turn_keep(m, x);                            /* L04_A5C1 */
    R(O_DIR + x) = R(O_T2 + x);
    if (mm3_move_vertical(m, x, 0x1Eu)) {             /* down: pacing again */
        --R(O_FLAGS + x);
        mm3_fall_speed(m, x);
        R(O_VXSUB + x) = 0x4Cu;
        R(O_VX + x) = 1u;
        R(O_T2 + x) = 0u;
        mm3_set_anim(m, x, 5u);
        return;
    }
    if (R(O_ANIM + x) == 4u) { return; }
    if (!(R(O_VY + x) & 0x80u)) { mm3_set_anim(m, x, 3u); return; }
    R(O_T2 + x) = R(O_DIR + x);                       /* falling: fires down at him */
    mm3_set_anim(m, x, 4u);
    {
        uint8_t d = R(O_DIR + x);
        mm3_face(m, x);
        if (d != R(O_DIR + x)) { R(O_SPRITE + x) ^= 0x40u; }
    }
    spawn_a7(m, x);
    R(O_DIR + x) = R(O_T2 + x);
}

static void shot_a7(Mm3Machine *m, uint8_t x)       /* L04_A633: aimed; it sticks, then goes off */
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0x1Eu;
        R(z02) = 0u;
        R(0x03u) = 4u;
        R(O_T1 + x) = R(O_X + x);
        R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xA6E3u + (R(O_DIR + x) & 1u)));
        mm3_aim(m, x);
        R(O_X + x) = R(O_T1 + x);
        R(O_DIR + x) = R(0x0Cu);
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_DIR + x) & 8u) { c = mm3_move_up(m, x, 0x13u); } else { c = mm3_move_down(m, x, 0x12u); }
        if (!c) {
            if (R(O_DIR + x) & 1u) {
                c = mm3_move_right(m, x, 0x1Eu);
                R(O_SPRITE + x) &= 0xBFu;
            } else {
                c = mm3_move_left(m, x, 0x1Fu);
                R(O_SPRITE + x) |= 0x40u;
            }
            if (!c) { return; }
        }
        mm3_set_anim(m, x, 0x0Cu);
        ++R(O_FLAGS + x);
        return;
    }
    if (R(O_ANIM + x) == 0x0Cu && (R(O_TIMER + x) | R(O_FRAME + x)) == 0u) { mm3_set_anim(m, x, 0x0Du); }
    if (--R(O_T0 + x) != 0u) { return; }
    mm3_set_anim(m, x, 0x59u);
    R(O_T0 + x) = 0u;
    R(O_ID + x) = 0x48u;
}

/* ---- $A3 (L04_A6E5): hops at him; near, the long jump; shots $A8 as it falls -------------- */

static void pick_a81f(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t y;
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    y = (uint8_t)(R(0xE5u) & 3u);
    R(O_VYSUB + x) = RD(0xA83Eu + y);
    R(O_VY + x) = RD(0xA842u + y);
    R(O_T1 + x) = RD(0xA846u + y);
    R(O_T2 + x) = R(O_T1 + x);
}

static void spawn_a8(Mm3Machine *m, uint8_t x)      /* L04_A84A */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    shot_at(m, x, y);
    mm3_spawn_child(m, x, y, 0x0Eu);
    R(O_HIT + y) = 0x80u;
    R(O_ID + y) = 0xA8u;
}

static void doc_a3(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t f;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0xB4u;
        R(O_T3 + x) = 7u;
        pick_a81f(m, x, c);
        ++R(O_FLAGS + x);
    }
    f = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);
    if (f == 2u) {                                    /* @A73C: hopping */
        if (R(O_ANIM + x) == 4u && --R(O_T3 + x) != 0u) { return; }
        if (mm3_move_vertical(m, x, 0x1Eu)) {
            pick_a81f(m, x, 1);
            mm3_set_anim(m, x, 0x1Du);
            --R(O_FLAGS + x);
            return;
        }
        mm3_set_anim(m, x, 3u);
        if (!(R(O_VY + x) & 0x80u)) { return; }
        if (--R(O_T1 + x) != 0u) { return; }
        R(O_T1 + x) = R(O_T2 + x);
        spawn_a8(m, x);
        mm3_set_anim(m, x, 4u);
        R(O_T3 + x) = 7u;
        return;
    }
    if (f == 3u) {                                    /* @A77E: the long jump */
        if ((R(O_TIMER + x) | R(O_FRAME + x)) == 0u) { mm3_set_anim(m, x, 3u); }
        by_dir1(m, x);
        if (mm3_move_vertical(m, x, 0x1Eu)) {
            R(O_VYSUB + x) = 0x2Au;
            R(O_VY + x) = 8u;
            mm3_set_anim(m, x, 0x1Du);
            if (R(O_DIR + x) & 1u) { R(O_SPRITE + x) &= 0xBFu; } else { R(O_SPRITE + x) |= 0x40u; }
            R(O_DIR + x) ^= 3u;
            R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) - 2u);
            pick_a81f(m, x, 1);
            R(O_T3 + x) = 7u;
            return;
        }
        if (!(R(O_VY + x) & 0x80u) || R(O_T2 + x) == 0u) { return; }
        R(0x0Fu) = R(O_DIR + x);
        if (R(O_DIR + x) & 1u) { R(O_SPRITE + x) &= 0xBFu; } else { R(O_SPRITE + x) |= 0x40u; }
        mm3_face(m, x);
        spawn_a8(m, x);
        mm3_set_anim(m, x, 4u);
        R(O_T2 + x) = 0u;
        R(O_DIR + x) = R(0x0Fu);
        return;
    }
    pose1(m, x);                                      /* standing */
    if (mm3_dist_x(m, x, &c) < 0x28u) {
        R(O_VYSUB + x) = 0x2Au;
        R(O_VY + x) = 8u;
        R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) + 2u);
        return;
    }
    if (--R(O_T0 + x) == 0u) {
        R(O_T0 + x) = 0xB4u;
        ++R(O_FLAGS + x);
        return;
    }
    if (R(zjoy1_pressed_bits) & 0x40u) { ++R(O_FLAGS + x); }
}

static void shot_a8(Mm3Machine *m, uint8_t x)       /* L04_A887: aimed once */
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        aim4(m, x);
    }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    by_dir1(m, x);
}

/* ---- $B0 (L05_A1DD): hovers; dives at him; fires by state ----------------------------------- */

static void spawn_b0(Mm3Machine *m, uint8_t x)      /* @A2DD: by state */
{
    uint8_t y, f;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(z00) = x;
    f = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);
    R(z01) = f;
    R(O_VYSUB + y) = RD(0xA34Cu + f);
    R(O_VY + y) = RD(0xA34Eu + f);
    R(O_VXSUB + y) = RD(0xA350u + f);
    R(O_VX + y) = RD(0xA352u + f);
    R(O_ID + y) = RD(0xA356u + f);
    mm3_spawn_child(m, x, y, RD(0xA358u + f));
    R(O_HIT + y) = 0x80u;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_DIR + y) = R(O_DIR + x);
    if (f != 0u) {
        uint8_t o = (uint8_t)(R(O_DIR + x) & 2u);
        unsigned s = (unsigned)R(O_X + y) + RD(0xA35Cu + o);
        R(O_X + y) = (uint8_t)s;
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR + y) + RD(0xA35Du + o) + (s >> 8));
    }
}

static void b0_common(Mm3Machine *m, uint8_t x)     /* L05_A252 */
{
    uint8_t y;
    int c;
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
    if (R(O_FRAME + x) == 0u) { R(O_TIMER + x) = 0u; }
    if (R(O_T1 + x) != 0u) { --R(O_T1 + x); return; }
    y = (uint8_t)(R(O_FLAGS + x) & 0x0Fu);
    if (R(O_T2 + x) != 0u) {
        if (--R(O_T2 + x) != 0u) {
            R(O_T1 + x) = RD(0xA354u + y);
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 1u;
            spawn_b0(m, x);
            return;
        }
        if (y != 0u) { return; }
        ++R(O_FLAGS + x);                             /* the dive: aimed at a point above him */
        {
            uint8_t keep = R(O_Y);
            R(O_Y) = 0x50u;
            R(z02) = 0x60u;
            R(0x03u) = 1u;
            mm3_aim(m, x);
            R(O_T3 + x) = R(O_DIR + x);
            R(O_Y) = keep;
        }
        mm3_set_anim(m, x, 0x1Cu);
        return;
    }
    if (mm3_dist_y(m, x, &c) >= RD(0xA35Au + y)) { return; }
    if (y != 0u) { R(O_T2 + x) = 5u; return; }
    R(0xE6u) = (uint8_t)(R(0xE6u) + R(0xE7u));        /* (the CMP's carry: clear) */
    R(z00) = R(0xE6u);
    R(z01) = 3u;
    mm3_divide(m);
    R(O_T2 + x) = (uint8_t)(R(0x03u) + 2u);
}

static void doc_b0(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_ANIM + x) != 1u) {
            if (R(O_FRAME + x) != 2u) { return; }
            mm3_set_anim(m, x, 1u);
        }
        b0_common(m, x);
        return;
    }
    b0_common(m, x);
    if ((R(O_T3 + x) & 0xF0u) == 0u) {
        if (R(O_Y + x) >= 0x50u) {                    /* @A23C: the dive's way */
            (void)mm3_move_up(m, x, 0x1Fu);
            if (!(R(O_T3 + x) & 1u)) { (void)mm3_move_left_keep(m, x, 0x21u); }
            else                     { (void)mm3_move_right_keep(m, x, 0x20u); }
            return;
        }
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 1u;
        R(O_T3 + x) |= 0x10u;
    }
    if (!mm3_move_down(m, x, 0x1Eu)) { return; }
    --R(O_FLAGS + x);
    R(O_T2 + x) = 0u;
    R(O_T3 + x) = 0u;
    mm3_set_anim(m, x, (uint8_t)((R(O_FRAME + x) & 1u) + 1u));
    ++R(O_FRAME + x);
}

/* ---- $B1 (L05_A022, two states): leaves its shield to be shot; charges ---------------------- */

static void spawn_b4(Mm3Machine *m, uint8_t x)      /* L05_A12C: three, spread */
{
    uint8_t y;
    int c;
    R(0x0Cu) = (uint8_t)(mm3_dist_x(m, x, &c) + 0x40u);
    R(0x0Eu) = x;
    for (R(0x0Fu) = 2u; ; --R(0x0Fu)) {
        uint8_t k, a;
        if (mm3_free_slot_y(m, &y)) { break; }
        k = R(0x0Fu);
        R(O_VYSUB + y) = RD(0xA1ABu + k);
        R(O_VY + y) = RD(0xA1AEu + k);
        R(0x03u) = RD(0xA1B1u + k);
        R(z02) = 0u;
        R(z00) = 0u;
        a = (R(0x0Cu) >= 0x20u) ? (uint8_t)(R(0x0Cu) - 0x20u) : 0u;
        R(z01) = a;
        R(0x0Cu) = a;
        R(0x0Du) = y;
        mm3_divide16(m, k);
        y = R(0x0Du);
        R(O_VXSUB + y) = R(0x04u);
        R(O_VX + y) = R(0x05u);
        x = R(0x0Eu);
        mm3_spawn_child(m, x, y, 0x0Au);
        R(O_HIT + y) = 0x80u;
        R(O_ID + y) = 0xB4u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_DIR + y) = R(O_DIR + x);
        if (R(0x0Fu) == 0u) { R(0x0Fu) = 0xFFu; break; }
    }
}

static void doc_b1(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* L05_A039 */
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        if (!mm3_weapon_hit_body(m, x)) {             /* hit: it turns to charge */
            if (R(O_HP + x) == 0u) { return; }
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 7u);
            R(O_HIT + x) = 0xAAu;
            R(0xE4u) = (uint8_t)(R(0xE5u) + R(0xE4u));
            R(z00) = R(0xE4u);
            R(z01) = 3u;
            mm3_divide(m);
            R(O_T0 + x) = RD(0xA1A6u + R(0x03u));
            return;
        }
        if (R(O_ANIM + x) == 2u) {
            if (R(O_TIMER + x) != 0u) { return; }
            if (R(O_FRAME + x) == 1u) { spawn_b4(m, x); }
            if (R(O_FRAME + x) != 3u) { return; }
            mm3_set_anim(m, x, 1u);
            return;
        }
        R(O_TIMER + x) = 0u;
        for (y = 0x1Fu; y != 0x0Fu; --y) {
            if ((R(O_FLAGS + y) & 0x80u) && R(O_ANIM + y) == 0x0Au) { return; }
        }
        mm3_set_anim(m, x, 2u);
        return;
    }
    if ((R(O_FLAGS + x) & 0x0Fu) != 1u) { (void)MM3_FAULT(m); return; }   /* the table has two */
    if (R(O_T0 + x) != 0u) {                          /* L05_A0AF */
        if (--R(O_T0 + x) != 0u) { return; }
        R(O_HIT + x) = 0x80u;
        mm3_set_anim(m, x, 8u);
        R(O_T2 + x) = 1u;
    }
    if (R(O_ANIM + x) != 9u) {
        if (R(O_TIMER + x) != 6u || R(O_FRAME + x) != R(O_T2 + x)) { return; }
        mm3_set_anim(m, x, RD(0xA1A9u + R(O_T2 + x)));
        if (R(O_T2 + x) == 0u) {
            --R(O_FLAGS + x);
            R(O_HIT + x) = 0xCAu;
            return;
        }
        R(O_T1 + x) = R(O_X);
        mm3_face(m, x);
    }
    if (R(O_DIR + x) & 2u) {
        mm3_sub_vx(m, x);
        if (R(O_X + x) >= R(O_T1 + x)) { return; }
    } else {
        mm3_add_vx(m, x);
        if (R(O_X + x) < R(O_T1 + x)) { return; }
    }
    mm3_set_anim(m, x, 8u);
    ++R(O_FRAME + x);
    R(O_T2 + x) = 0u;
}

static void shot_b5(Mm3Machine *m, uint8_t x)       /* L05_A360: bounces along, every other frame */
{
    int c;
    if (R(0x95u) & 1u) { return; }
    if (mm3_move_vertical(m, x, 8u)) {
        R(O_VYSUB + x) = 0xA8u;
        R(O_VY + x) = 5u;
    }
    if (R(O_DIR + x) & 2u) { c = mm3_move_left(m, x, 9u); } else { c = mm3_move_right(m, x, 8u); }
    if (c) { R(O_FLAGS + x) = 0u; }
}

static void shot_b4(Mm3Machine *m, uint8_t x)       /* L05_A1B4 */
{
    int c;
    if (mm3_move_vertical(m, x, 0x12u)) { return; }
    if (R(O_DIR + x) & 2u) { c = mm3_move_left(m, x, 0x1Fu); } else { c = mm3_move_right(m, x, 0x1Eu); }
    if (c) { R(O_FLAGS + x) = 0u; } else { R(O_TIMER + x) = 0u; }
}

/* ---- $B2 (L05_A393, three states): long hops aimed at him; three $B6 at the top ----------- */

static void spawn_b6(Mm3Machine *m, uint8_t x)      /* L05_A498 */
{
    uint8_t y, keep;
    R(0x0Eu) = x;
    for (R(0x0Fu) = 2u; ; --R(0x0Fu)) {
        if (mm3_free_slot_y(m, &y)) { break; }
        x = R(0x0Eu);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_T1 + y) = 0x25u;
        R(O_T0 + y) = 0u;
        mm3_spawn_child(m, x, y, 0x0Fu);
        R(O_HIT + y) = 0x80u;
        R(O_ID + y) = 0xB6u;
        keep = R(O_Y);
        R(O_Y) = (uint8_t)(R(O_Y) + RD(0xA50Bu + R(0x0Fu)));
        aim4(m, y);
        R(O_Y) = keep;
        if (R(0x0Fu) == 0u) { R(0x0Fu) = 0xFFu; break; }
    }
    x = R(0x0Eu);
    (void)x;
}

static void b2_move(Mm3Machine *m, uint8_t x)       /* L05_A451 */
{
    if (R(O_DIR + x) & 2u) { (void)mm3_move_left(m, x, 0x21u); } else { (void)mm3_move_right(m, x, 0x20u); }
}

static void doc_b2(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t y;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* L05_A3A6 */
        R(0xE6u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
        y = (uint8_t)(R(0xE6u) & 3u);
        R(O_T0 + x) = RD(0xA503u + y);
        R(O_T2 + x) = RD(0xA507u + y);
        ++R(O_FLAGS + x);
        /* fall through */
    case 1:                                           /* L05_A3BE */
        R(0x0Fu) = R(O_VY + x);
        if (!mm3_move_vertical(m, x, 0x1Eu)) {        /* @A43D */
            if (R(O_T0 + x) == R(O_T2 + x) && !(R(0x0Fu) & 0x80u) && (R(O_VY + x) & 0x80u)) {
                spawn_b6(m, x);
            }
            b2_move(m, x);
            return;
        }
        mm3_face(m, x);
        c = mm3_face_sprite(m, x);
        if ((int8_t)--R(O_T0 + x) < 0) {              /* @A422: the hops done */
            ++R(O_FLAGS + x);
            R(O_VXSUB + x) = 0u;
            R(O_VX + x) = 2u;
            R(O_T1 + x) = 0x3Cu;
            mm3_set_anim(m, x, 1u);
            ++R(O_FRAME + x);
            return;
        }
        {
            uint8_t d, s;
            int c2;
            R(0xE7u) = (uint8_t)(R(0xE4u) + R(0xE6u) + (unsigned)c);
            y = (uint8_t)(R(0xE7u) & 3u);
            R(O_VYSUB + x) = RD(0xA4F7u + y);
            R(O_VY + x) = RD(0xA4FBu + y);
            R(0x03u) = RD(0xA4FFu + y);
            R(z00) = 0u;
            R(z02) = 0u;
            d = mm3_dist_x(m, x, &c2);
            R(z01) = d;
            {
                unsigned t = (unsigned)d + RD(0xA4F3u + y);
                s = (uint8_t)t;
                R(0x04u) = s;
                if (RD(0xA4F3u + y) & 0x80u) {
                    if (t > 0xFFu) { R(z01) = s; }    /* (a short hop: still ahead) */
                } else if (t <= 0xFFu) {
                    R(z01) = s;
                }
            }
            mm3_divide16(m, x);
            R(O_VXSUB + x) = R(0x04u);
            R(O_VX + x) = R(0x05u);
        }
        return;
    case 2:                                           /* L05_A462 */
        if (R(O_T1 + x) != 0u) {
            --R(O_T1 + x);
            if (R(O_ANIM + x) == 5u) { b2_move(m, x); return; }
            if (R(O_FRAME + x) != 0u || R(O_TIMER + x) < 3u) { return; }
            mm3_set_anim(m, x, 5u);
            b2_move(m, x);
            return;
        }
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        R(O_FLAGS + x) &= 0xF0u;
        mm3_set_anim(m, x, 3u);
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

static void shot_b6(Mm3Machine *m, uint8_t x)       /* L05_A50E: hangs, aims, flies */
{
    if (R(O_T0 + x) != 0u) {
        if (--R(O_T0 + x) != 0u) { return; }
        aim4(m, x);
        return;
    }
    if (R(O_T1 + x) != 0u && --R(O_T1 + x) == 0u) {
        R(O_T0 + x) = 0x1Fu;
        return;
    }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (!(R(O_SPRITE + x) & 0x80u)) { R(O_FLAGS + x) = 0u; return; }
    by_dir2(m, x);
}

/* ---- $B3 (L05_A561): leaps the room; a fan of $B7 that blow Mega Man ($36-$38) ---------------- */

static void doc_b3(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) {             /* @A632: the leap */
        if (!mm3_move_vertical(m, x, 0x1Eu)) { by_dir2(m, x); return; }
        if (R(O_T1 + x) != 2u) {
            y = R(O_T1 + x);
            R(O_VYSUB + x) = RD(0xA6F3u + y);
            R(O_VY + x) = RD(0xA6F5u + y);
            R(O_VXSUB + x) = RD(0xA6F7u + y);
            R(O_VX + x) = RD(0xA6F9u + y);
            ++R(O_T1 + x);
            return;
        }
        --R(O_FLAGS + x);
        R(O_T1 + x) = 0u;
        R(O_SPRITE + x) ^= 0x40u;
        R(O_DIR + x) ^= 3u;
        R(O_X + x) = (R(O_DIR + x) & 2u) ? 0xC8u : 0x38u;
        mm3_set_anim(m, x, 1u);
        ++R(O_FRAME + x);
        return;
    }
    if (R(O_FRAME + x) != 0u) {
        if (R(O_TIMER + x) < 8u) { return; }
        c = 1;                                        /* the CMP's carry */
        R(O_FRAME + x) = 0u;
    }
    R(O_TIMER + x) = 0u;
    if (R(O_T2 + x) != 0u) {                          /* the fan's run */
        if (--R(O_T2 + x) == 0x1Eu) { R(0x36u) = 0u; }
        return;
    }
    if (R(O_T1 + x) != 0u) {
        if (--R(O_T1 + x) == 0u) {
            mm3_set_anim(m, x, 3u);
            ++R(O_FLAGS + x);
            return;
        }
    } else {
        R(O_T1 + x) = 3u;
    }
    R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE6u) + (unsigned)c);   /* @A5AB: the fan */
    R(z00) = R(0xE4u);
    R(z01) = 5u;
    mm3_divide(m);
    R(z00) = (uint8_t)(R(0x03u) * 6u);
    R(O_T2 + x) = 0x96u;
    ++R(O_FRAME + x);
    R(z01) = 5u;
    R(z02) = x;
    do {
        uint8_t k;
        if (mm3_free_slot_y(m, &y)) { break; }
        R(O_T1 + y) = RD(0xA6FBu + R(0x03u));
        k = R(z00);
        R(O_VYSUB + y) = RD(0xA700u + k);
        R(O_VY + y) = RD(0xA71Eu + k);
        R(O_VXSUB + y) = RD(0xA73Cu + k);
        R(O_VX + y) = RD(0xA75Au + k);
        R(O_T0 + y) = RD(0xA778u + k);
        x = R(z02);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_DIR + y) = R(O_DIR + x);
        mm3_spawn_child(m, x, y, 0x10u);
        R(O_HIT + y) = 0xA0u;
        R(O_ID + y) = 0xB7u;
        ++R(z00);
    } while ((int8_t)--R(z01) >= 0);
}

static void shot_b7(Mm3Machine *m, uint8_t x)       /* L05_A68E: out, then a wind on Mega Man */
{
    if (R(O_T0 + x) != 0u) {
        unsigned s;
        --R(O_T0 + x);
        --R(O_T1 + x);
        s = (unsigned)R(O_YSUB + x) - R(O_VYSUB + x);
        R(O_YSUB + x) = (uint8_t)s;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - R(O_VY + x) - ((s >> 8) & 1u));
        by_dir2(m, x);
        return;
    }
    if (R(O_T1 + x) != 0u) {
        if (--R(O_T1 + x) != 0u) { return; }
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
    }
    {
        unsigned s = (unsigned)R(O_VXSUB + x) + 0x10u;
        R(O_VXSUB + x) = (uint8_t)s;
        R(O_VX + x) = (uint8_t)(R(O_VX + x) + (s >> 8));
        if (R(O_VX + x) >= 4u) { R(O_VX + x) = 4u; R(O_VXSUB + x) = 0u; }
    }
    R(0x36u) = R(O_DIR + x);
    R(0x37u) = R(O_VXSUB + x);
    R(0x38u) = R(O_VX + x);
    by_dir2(m, x);
}

/* ---- the Doc stages' enemies ------------------------------------------------------------------ */

static void walker_17(Mm3Machine *m, uint8_t x)     /* L1C_90E2 ($17/$18): walks, takes ladders */
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_fall_speed(m, x);
        ++R(O_FLAGS + x);
    }
    if (R(O_ANIM + x) != 0x4Eu) {                     /* @912C: on a ladder, down */
        if (!mm3_move_down(m, x, 0x0Cu)) { return; }
        --R(O_FLAGS + x);
        mm3_face(m, x);
        mm3_fall_speed(m, x);
        mm3_set_anim(m, x, 0x4Eu);
        return;
    }
    c = mm3_move_vertical(m, x, 8u);
    R(z00) = (uint8_t)((R(z00) >> 1) | (c ? 0x80u : 0u));
    if (R(0x41u) != 0x40u && !(R(z00) & 0x80u)) { return; }
    if (R(0x42u + (R(O_DIR + x) & 1u)) == 0x40u) {    /* a ladder its way: onto it */
        mm3_set_anim(m, x, 0x4Fu);
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 1u;
        return;
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 8u); } else { (void)mm3_move_left(m, x, 9u); }
    if (R(0x10u) & 0x10u) { R(O_DIR + x) ^= 3u; }
}

static void routine_22(Mm3Machine *m, uint8_t x)    /* L1C_9096: lets out a walker ($18) every 240 frames */
{
    uint8_t y;
    if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
    if (!mm3_free_slot_y(m, &y)) {
        R(O_DIR + y) = R(O_DIR + x);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_HP + y) = 1u;
        R(O_ID + y) = 0x18u;
        mm3_spawn_child(m, x, y, 0x4Eu);
        R(O_HIT + y) = 0xC0u;
        R(O_VXSUB + y) = 0x80u;
        R(O_VX + y) = 1u;
    }
    R(O_T0 + x) = 0xF0u;
    mm3_face(m, x);
}

static void routine_4d(Mm3Machine *m, uint8_t x)    /* L1C_99C3: rises, crosses him, drops three $0F */
{
    int c;
    uint8_t y;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 1:                                           /* @9A1E: across, until past him */
        (void)mm3_dist_x(m, x, &c);
        if ((R(O_DIR + x) & 2u) ? c : !c) { goto drop; }
        mm3e_by_dir(m, x);
        return;
    case 2:                                           /* @9A32: down to his height */
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
        if (mm3_dist_y(m, x, &c) < 4u) { ++R(O_FLAGS + x); return; }
        mm3_add_vy(m, x);
        return;
    case 3:
        mm3e_by_dir(m, x);
        return;
    default:
        break;
    }
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
    if (R(O_ANIM + x) == 0x1Fu) {                     /* @9A0E: rising */
        if (mm3_dist_y(m, x, &c) >= 0x49u) { ++R(O_FLAGS + x); return; }
        mm3_sub_vy(m, x);
        return;
    }
    if (R(O_FRAME + x) == 0u) {
        if (mm3_dist_x(m, x, &c) >= 0x61u) { R(O_TIMER + x) = 0u; return; }
        R(O_HIT + x) = 0xC3u;
        ++R(O_FRAME + x);
    }
    if (R(O_FRAME + x) != 5u) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 2u;
    mm3_set_anim(m, x, 0x1Fu);
    return;
drop:                                                 /* @9A4F */
    R(z00) = x;
    for (R(z01) = 2u; ; --R(z01)) {
        uint8_t k;
        if (mm3_free_slot_y(m, &y)) { break; }
        k = R(z01);
        R(O_VXSUB + y) = RD(0x9AACu + k);
        R(O_VX + y) = RD(0x9AAFu + k);
        R(O_VYSUB + y) = RD(0x9AB2u + k);
        R(O_VY + y) = RD(0x9AB5u + k);
        R(O_DIR + y) = RD(0x9AB8u + k);
        mm3_spawn_child(m, k, y, 0x73u);             /* (X is the table's index here: slot 0-2's sprite bit) */
        R(O_HIT + y) = 0x8Bu;
        R(O_ID + y) = 0x0Fu;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        if (k == 0u) { R(z01) = 0xFFu; break; }
    }
    ++R(O_FLAGS + x);
    R(O_T0 + x) = 0x3Cu;
}

static void routine_6e(Mm3Machine *m, uint8_t x)    /* L1D_B8F8: a belt -- Mega Man carried */
{
    uint8_t keep = R(O_Y + x), o;
    unsigned s;
    --R(O_Y + x);
    if (mm3_player_touch(m, x)) { R(O_Y + x) = keep; return; }
    R(O_Y + x) = keep;
    o = (uint8_t)(R(O_ANIM + x) & 1u);
    s = (unsigned)R(0x0340u) + RD(0xB92Bu + o);
    R(0x0340u) = (uint8_t)s;
    s = (unsigned)R(O_X) + RD(0xB92Du + o) + (s >> 8);
    R(O_X) = (uint8_t)s;
    R(O_XSCR) = (uint8_t)(R(O_XSCR) + RD(0xB92Fu + o) + (s >> 8));
}

static void routine_70(Mm3Machine *m, uint8_t x)    /* L1D_B931: a block that gives way */
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        R(O_T1 + x) = 0u;
        if (mm3_dist_y(m, x, &c) >= 0x15u || R(0x30u) != 0u || R(O_Y + x) < R(O_Y)) { return; }
        if (mm3_dist_x(m, x, &c) >= 0x18u) { return; }
        R(O_T0 + x) = 0x0Cu;
        ++R(O_FLAGS + x);
        return;
    }
    if (R(O_T1 + x) == 0u) {
        if (--R(O_T0 + x) != 0u) { return; }
        ++R(O_T1 + x);
        R(O_SPRITE + x) &= 0x90u;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_FRAME + x) != 4u) { return; }
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x14u;
    }
    R(O_FRAME + x) = 4u;
    R(O_TIMER + x) = 0u;
    if (--R(O_T0 + x) != 0u) { return; }
    R(O_SPRITE + x) ^= 1u;
    R(O_FLAGS + x) = 0x80u;
}

static void routine_6d(Mm3Machine *m, uint8_t x)    /* L1C_9165: drops, then hops along */
{
    if (!mm3_move_vertical(m, x, 0u)) { return; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_VYSUB + x) = 0x44u;
        R(O_VY + x) = 3u;
        mm3_face(m, x);
        (void)mm3_face_sprite(m, x);
        return;
    }
    by_dir1(m, x);
}

/* $FC (bank $12 L12_B474): Doc Needle's stage's big face, the screen split under it ($F8 3) */
static void routine_fc(Mm3Machine *m, uint8_t x)
{
    uint8_t y, keep = R(O_HIT + x);
    int c, i;
    R(O_HIT + x) = 0u;
    c = mm3_weapon_hit_body(m, x);
    R(O_HIT + x) = keep;
    if (!c && R(O_HP + x) == 0u) {                    /* beaten: three puffs, the stage's colours */
        R(zirq_index_undo) = 0u;
        R(O_HIT + x) = 0u;
        R(z01) = 2u;
        R(z02) = R(O_X + x);
        R(0x03u) = R(O_Y + x);
        do {
            if (mm3_free_slot_y(m, &y)) { return; }
            mm3_spawn_child(m, x, y, 0x71u);
            R(O_T0 + y) = 0u;
            R(O_HIT + y) = 0u;
            R(O_ID + y) = 0x19u;
            R(O_XSCR + y) = R(O_XSCR + x);
            R(0x0Fu) = x;
            R(O_X + y) = (uint8_t)(R(z02) + RD(0xB64Eu + R(z01)));
            R(O_Y + y) = (uint8_t)(R(0x03u) + RD(0xB651u + R(z01)));
        } while ((int8_t)--R(z01) >= 0);
        for (i = 0x0F; i >= 0; --i) { R(acurrent_background_palette + (unsigned)i) = RD(0xB654u + (unsigned)i); }
        R(zpalette_update_flag) = 0xFFu;
        return;
    }
    if (R(zirq_index_undo) < 3u) { return; }
    if (R(O_T1 + x) != 0u) {
        if (--R(O_T1 + x) == 0u && R(O_T2 + x) != 0u && --R(O_T2 + x) != 0u) {
            R(O_T1 + x) = 0x1Eu;
            goto drop6d;                              /* (JMP: no split update) */
        }
        goto split;
    }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_VY + x) = 0u;
        R(O_VYSUB + x) = 0x80u;
        R(O_DIR + x) = 0x88u;
        R(O_T0 + x) = 0xF0u;
    }
    if (R(O_T0 + x) == 0u) {
        R(O_DIR + x) = (uint8_t)((R(O_DIR + x) ^ 0x0Cu) & 0x0Cu);
        R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);   /* the CMP #3's carry */
        R(O_T0 + x) = RD(0xB63Eu + (R(0xE5u) & 3u));
        R(zscreen_xcoord_undo) = 0u;
    }
    if (!(R(O_DIR + x) & 4u)) {
        mm3_sub_vy(m, x);
        c = 0x48u >= R(O_Y + x);
        if (c) { R(O_Y + x) = 0x48u; R(O_DIR + x) ^= 0x0Cu; }
    } else {
        mm3_add_vy(m, x);
        c = 0x80u >= R(O_Y + x);
        if (!c) { R(O_Y + x) = 0x80u; R(O_DIR + x) ^= 0x0Cu; }
    }
    if (--R(O_T0 + x) == 0u) {
        R(O_T1 + x) = 0x1Eu;
        R(0xE4u) = (uint8_t)(R(0xE4u) + R(0xE6u) + (unsigned)c);
        if (R(0xE4u) & 1u) {
            R(z01) = 2u;                              /* L12_B5A1: three $0F */
            do {
                if (mm3_free_slot_y(m, &y)) { break; }
                mm3_spawn_child(m, x, y, 0x6Fu);
                R(O_HIT + y) = 0x80u;
                R(O_HP + y) = 0u;
                R(O_ID + y) = 0x0Fu;
                R(O_X + y) = R(O_X + x);
                R(O_XSCR + y) = R(O_XSCR + x);
                R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x30u);
                R(O_DIR + y) = 2u;
                R(z00) = x;
                R(O_VXSUB + y) = RD(0xB642u + R(z01));
                R(O_VX + y) = RD(0xB645u + R(z01));
                R(O_VYSUB + y) = RD(0xB648u + R(z01));
                R(O_VY + y) = RD(0xB64Bu + R(z01));
            } while ((int8_t)--R(z01) >= 0);
        } else {
            R(O_T2 + x) = 3u;
            goto drop6d_split;
        }
    }
    goto split;
drop6d_split:
    if (!mm3_free_slot_y(m, &y)) {
        mm3_spawn_child(m, x, y, 0x1Du);
        R(O_HIT + y) = 0xC0u;
        R(O_ID + y) = 0x6Du;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x30u);
        R(O_VYSUB + y) = 0xABu;
        R(O_VY + y) = 0xFFu;
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 2u;
        R(O_HP + y) = 1u;
    }
split:                                                /* @B595: the split follows it */
    R(zscanline_undo) = (uint8_t)(R(O_Y + x) - 0xD0u + 0xAFu);
    return;
drop6d:                                               /* L12_B5FB */
    if (mm3_free_slot_y(m, &y)) { return; }
    mm3_spawn_child(m, x, y, 0x1Du);
    R(O_HIT + y) = 0xC0u;
    R(O_ID + y) = 0x6Du;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x30u);
    R(O_VYSUB + y) = 0xABu;
    R(O_VY + y) = 0xFFu;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 2u;
    R(O_HP + y) = 1u;
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_doc(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x17: case 0x18: walker_17(m, x); return 1;
    case 0x22: routine_22(m, x); return 1;
    case 0x4D: routine_4d(m, x); return 1;
    case 0x61: doc_body(m, x); return 1;
    case 0x6D: routine_6d(m, x); return 1;
    case 0x6E: routine_6e(m, x); return 1;
    case 0x70: routine_70(m, x); return 1;
    case 0x90: case 0x91: case 0x92: case 0x93:
    case 0x94: case 0x95: case 0x96: case 0x97: doc_robot(m, x); return 1;
    case 0xA0: doc_a0(m, x); return 1;
    case 0xA1: doc_a1(m, x); return 1;
    case 0xA2: doc_a2(m, x); return 1;
    case 0xA3: doc_a3(m, x, c); return 1;
    case 0xA4: shot_a4(m, x, c); return 1;
    case 0xA5: shot_a5(m, x); return 1;
    case 0xA6: shot_a6(m, x); return 1;
    case 0xA7: shot_a7(m, x); return 1;
    case 0xA8: shot_a8(m, x); return 1;
    case 0xA9: return 1;                              /* $A01E: RTS -- a marker */
    case 0xB0: doc_b0(m, x); return 1;
    case 0xB1: doc_b1(m, x); return 1;
    case 0xB2: doc_b2(m, x, c); return 1;
    case 0xB3: doc_b3(m, x, c); return 1;
    case 0xB4: shot_b4(m, x); return 1;
    case 0xB5: shot_b5(m, x); return 1;
    case 0xB6: shot_b6(m, x); return 1;
    case 0xB7: shot_b7(m, x); return 1;
    case 0xFC: routine_fc(m, x); return 1;
    default: return 0;
    }
}
