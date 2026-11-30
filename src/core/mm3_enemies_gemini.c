/* mm3_enemies_gemini.c -- Gemini Man's stage's enemies, its Proto Man and
 * Gemini Man (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D, 7
 * and 5.  Labels are MM3's addresses (tools/mm3_dis.py); `c` carries the
 * 6502's carry into an ADC where the ROM hands it one. */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* A child's x: the parent's plus the table's pair by its way (bit 1);
 * the carry out of the high byte. */
static int child_x(Mm3Machine *m, uint8_t x, uint8_t y, uint16_t table)
{
    uint8_t o = (uint8_t)(R(O_DIR + x) & 2u);
    unsigned s = (unsigned)R(O_X + x) + RD(table + o);
    unsigned h = (unsigned)R(O_XSCR + x) + RD((uint16_t)(table + 1u + o)) + (s >> 8);
    R(z00) = y;
    R(O_XSCR + y) = (uint8_t)h;
    R(O_X + y) = (uint8_t)s;
    return (int)(h >> 8);
}

/* L1D_A82E: a random pick from $A83B ($E5 stirred). */
static uint8_t pick_a83b(Mm3Machine *m, int c)
{
    R(0xE5u) = (uint8_t)(R(0xE4u) + R(0xE5u) + (unsigned)c);
    return RD(0xA83Bu + (R(0xE5u) & 3u));
}

/* ---- routine $25 (L1D_A498): flies a path, dropping eggs ($26) ------------------------- */

static void routine_25(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    unsigned s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        if (mm3_dist_x(m, x, &c) < 0x40u) { ++R(O_FLAGS + x); }
        return;
    }
    if (R(O_FLAGS + x) & 2u) {                        /* @A561: up and away */
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 3u;
        mm3_sub_vy(m, x);
        return;
    }
    if (R(O_T0 + x) == 0u) {
        y = (uint8_t)(RD(0xA56Eu + R(O_T1 + x)) << 1);
        R(O_VYSUB + x) = RD(0xA57Cu + y);
        R(O_VY + x) = RD(0xA57Du + y);
        R(O_VXSUB + x) = RD(0xA59Cu + y);
        R(O_VX + x) = RD(0xA59Du + y);
        if (R(O_VX + x) & 0x80u) {
            s = (unsigned)(uint8_t)(R(O_VXSUB + x) ^ 0xFFu) + 1u;
            R(O_VXSUB + x) = (uint8_t)s;
            R(O_VX + x) = (uint8_t)((R(O_VX + x) ^ 0xFFu) + (s >> 8));
        }
        if (++R(O_T1 + x) == 6u) {
            ++R(O_FLAGS + x);
            R(O_T3 + x) = 0x1Au;
        }
        R(O_T0 + x) = 0x0Du;
    }
    --R(O_T0 + x);
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(O_VY + x) + (s >> 8));
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
    if (R(O_T3 + x) != 0u) { --R(O_T3 + x); return; }
    if (!mm3_free_slot_y(m, &y)) {                    /* L1D_A5BC: an egg */
        (void)child_x(m, x, y, 0xA731u);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x10u);
        R(O_HP + y) = 0u;
        mm3_spawn_child(m, x, y, 0x81u);
        R(O_ID + y) = 0x26u;
        R(O_HIT + y) = 0x93u;
    }
    R(O_T3 + x) = (++R(O_T2 + x) == 2u) ? 0x10u : 0x1Au;
}

/* ---- routine $26 (L1D_A5FE): an egg falls and cracks; $27 (L1D_A63A) hatches, chases -- */

static void routine_26(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_fall_speed(m, x);
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (!mm3_move_vertical(m, x, 0x12u)) { return; }
        mm3_set_anim(m, x, 0x71u);
        (void)mm3_sfx_queue(m, 0x24u, x);
        ++R(O_FLAGS + x);
        return;
    }
    if (R(O_ANIM + x) == 0x71u && R(O_FRAME + x) == 4u) { mm3_set_anim(m, x, 0x80u); }
}

static void chase(Mm3Machine *m, uint8_t x)          /* L1D_ABEA: a step toward him, both ways */
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + x);
    unsigned hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    if (mm3_wide_dist(m, (uint8_t)lo, ((long)R(O_XSCR) * 256L + R(O_X)) -
                                      ((long)R(O_XSCR + x) * 256L + R(O_X + x))) != 0u) {   /* (WIDE SPAWN) */
        if (hi <= 0xFFu) {
            mm3_add_vx(m, x);
            R(O_SPRITE + x) |= 0x40u;
        } else {
            mm3_sub_vx(m, x);
            R(O_SPRITE + x) &= 0xBFu;
        }
    }
    lo = (unsigned)R(O_Y) - R(O_Y + x);
    if ((uint8_t)lo == 0u) { return; }
    if (lo > 0xFFu) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
}

static void routine_27(Mm3Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) != 0x71u) { chase(m, x); return; }
    if (R(O_FRAME + x) != 4u) { return; }
    mm3_set_anim(m, x, 0x92u);
    R(O_VXSUB + x) = 0x40u;
    R(O_VYSUB + x) = 0x40u;
    R(O_VX + x) = 0u;
    R(O_VY + x) = 0u;
    R(O_HIT + x) = 0xC0u;
    R(O_HP + x) = 1u;
}

/* ---- routines $1E/$28 (L1D_A66B): creeps along; near him, fires up ($29/$45) ------------ */

static void routine_28(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VY + x) = 0u;
        R(O_VYSUB + x) = 0x80u;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x14u); } else { c = mm3_move_left(m, x, 0x15u); }
        if (c) { ++R(O_T2 + x); mm3_add_vy(m, x); return; }
        if (R(O_T2 + x) != 0u) { mm3_add_vy(m, x); return; }
        if (R(O_T1 + x) != 0u) { return; }
        if (mm3_dist_x(m, x, &c) >= 8u) { return; }
        ++R(O_FLAGS + x);
        ++R(O_T1 + x);
        mm3_set_anim(m, x, 0x33u);
        return;
    }
    if (R(O_ANIM + x) != 0x33u || (R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
    mm3_set_anim(m, x, 0x32u);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 4u;
    --R(O_FLAGS + x);
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    (void)child_x(m, x, y, 0xA731u);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x10u);
    R(O_HP + y) = 0u;
    mm3_spawn_child(m, x, y, 0x34u);
    R(O_ID + y) = (R(O_ID + x) == 0x28u) ? 0x29u : 0x45u;
    R(O_HIT + y) = 0xC0u;
}

static void routine_29(Mm3Machine *m, uint8_t x)     /* L1D_A735: up to the ceiling, a trail */
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0u;
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 2u;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_FLAGS + x) & 2u) && mm3_move_up(m, x, 0x17u)) {
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x71u);
        R(O_T0 + x) = 0u;
        R(O_ID + x) = 0x56u;
        return;
    }
    if (R(O_T0 + x) != 0u) { return; }
    if (R(O_Y + x) >= (R(O_ID + x) == 0x29u ? 0xB4u : 0x62u)) { return; }
    ++R(O_T0 + x);
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    (void)child_x(m, x, y, 0xA731u);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) - 4u);
    R(O_ID + y) = 0u;
    R(O_HIT + y) = 0u;
    R(O_HP + y) = 0u;
    mm3_spawn_child(m, x, y, 0x68u);
}

/* ---- routine $2B (L1D_A7CB): a mid-boss, the stage's colours; fires $46 ---------------- */

static int spawn_46(Mm3Machine *m, uint8_t x)        /* L1D_A8EC: the carry it leaves */
{
    uint8_t y;
    unsigned s;
    if (mm3_free_slot_y(m, &y)) { return 1; }
    R(O_DIR + y) = R(O_DIR + x);
    (void)child_x(m, x, y, 0xA93Bu);
    s = (unsigned)R(O_Y + x) + 0x1Cu;
    R(O_Y + y) = (uint8_t)s;
    R(O_VXSUB + y) = 0x80u;
    R(O_VX + y) = 2u;
    mm3_spawn_child(m, x, y, 0x93u);
    R(O_ID + y) = 0x46u;
    R(O_HIT + y) = 0xC0u;
    R(O_HP + y) = 1u;
    return (int)(s >> 8);
}

static void routine_2b(Mm3Machine *m, uint8_t x, int c)
{
    uint8_t keep_y, keep_anim;
    int i;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        for (i = 2; i >= 0; --i) {
            R(0x060Du + (unsigned)i) = RD(0xA8BDu + (unsigned)i);
            R(0x062Du + (unsigned)i) = RD(0xA8BDu + (unsigned)i);
        }
        R(zpalette_update_flag) = 0xFFu;
        ++R(O_FLAGS + x);
        R(O_T0 + x) = pick_a83b(m, c);
    }
    keep_y = R(O_Y + x);
    R(O_Y + x) = (uint8_t)(keep_y - 0x10u);
    R(O_HIT + x) = 0u;
    keep_anim = R(O_ANIM + x);
    (void)mm3_weapon_hit_body(m, x);
    R(O_ANIM + x) = keep_anim;
    R(O_Y + x) = keep_y;
    if (R(O_HP + x) == 0u) {
        R(O_T1 + x) = 0u;
        R(O_T2 + x) = 0u;
        R(O_ID + x) = 0x63u;
        return;
    }
    R(O_HIT + x) = 0x98u;
    if (--R(O_T0 + x) != 0u) { return; }
    R(O_T0 + x) = pick_a83b(m, spawn_46(m, x));
}

static void routine_46(Mm3Machine *m, uint8_t x)     /* L1D_A93F */
{
    int c;
    /* (right: the Y the dispatch left, its id) */
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x46u); } else { c = mm3_move_left(m, x, 9u); }
    if (!c) { return; }
    mm3_set_anim(m, x, 0x71u);
    R(O_ID + x) = 0u;
}

/* ---- routine $4C (L1D_AA0A): hops, stops to throw $1D ------------------------------------ */

static int spawn_1d(Mm3Machine *m, uint8_t x)        /* L1D_AA9A: the carry it leaves */
{
    uint8_t y;
    int c;
    if (mm3_free_slot_y(m, &y)) { return 1; }
    R(O_DIR + y) = R(O_DIR + x);
    c = child_x(m, x, y, 0xAADCu);
    R(O_Y + y) = R(O_Y + x);
    R(O_HP + y) = 1u;
    mm3_spawn_child(m, x, y, 0x3Eu);
    R(O_ID + y) = 0x1Du;
    R(O_HIT + y) = 0xC0u;
    return c;
}

static void routine_4c(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0x44u;
        R(O_VY + x) = 3u;
        R(O_T0 + x) = 0x1Eu;
        R(O_T1 + x) = pick_a83b(m, mm3_face_sprite(m, x));
        ++R(O_FLAGS + x);
    }
    if (--R(O_T1 + x) == 0u) { R(O_T1 + x) = pick_a83b(m, spawn_1d(m, x)); }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x0Au); } else { (void)mm3_move_left(m, x, 0x0Bu); }
        if (mm3_move_vertical(m, x, 0x20u)) {
            R(O_VYSUB + x) = 0x44u;
            R(O_VY + x) = 3u;
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 0x3Du);
        } else {
            mm3_set_anim(m, x, 0x3Cu);
        }
        return;
    }
    if (R(O_ANIM + x) != 0x3Bu) {
        if ((R(O_TIMER + x) | R(O_FRAME + x)) != 0u) { return; }
        mm3_set_anim(m, x, 0x3Bu);
    }
    if (--R(O_T0 + x) != 0u) { return; }
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
    --R(O_FLAGS + x);
    R(O_T0 + x) = 0x3Cu;
}

static void routine_1d(Mm3Machine *m, uint8_t x)     /* L1D_AAE0: bounces three, then bursts */
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T0 + x) = 0u;
        R(O_T1 + x) = 0x1Eu;
        ++R(O_FLAGS + x);
    }
    if (R(O_FLAGS + x) & 2u) {
        R(O_T1 + x) = 0u;                             /* (the ROM counts it down in a loop) */
        mm3_set_anim(m, x, 0x71u);
        R(O_T0 + x) = 0u;
        R(O_ID + x) = 0x39u;
        return;
    }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (!mm3_move_vertical(m, x, 8u)) { return; }
    y = R(O_T0 + x);
    R(O_VYSUB + x) = RD(0xAB4Fu + y);
    R(O_VY + x) = RD(0xAB52u + y);
    R(O_VXSUB + x) = RD(0xAB55u + y);
    R(O_VX + x) = RD(0xAB58u + y);
    if (++R(O_T0 + x) >= 3u) { ++R(O_FLAGS + x); }
}

/* ---- routine $71 (L1D_A1E2): Proto Man, Gemini's -- whistles, then away ------------------ */

static void routine_71(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    mm3e_proto_whistle(m, x);
    if (R(O_T3 + x) == 0u) { return; }
    R(0x30u) = 0x0Fu;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_object_move_y(m, x);
        if (0x9Cu >= R(O_Y + x)) { R(O_TIMER + x) = 0u; return; }
        R(O_Y + x) = 0x9Cu;
        if (R(O_FRAME + x) != 4u) { return; }
        mm3_set_anim(m, x, 0x88u);
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0xFFu;
    }
    if (R(O_T0 + x) != 0u) {
        if (--R(O_T0 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
        R(O_ANIM + x) = 0x99u;
        ++R(O_FRAME + x);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
    }
    mm3e_proto_rise(m, x);
    if (R(0x68u) == 0u) { return; }
    R(0x30u) = 0u;
    for (y = 0x10u; y < 0x20u; ++y) { R(O_FLAGS + y) = 0u; }
    R(O_TIMER + x) = 0u;
}

/* ---- Gemini Man (routines $D6/$D7, bank 7 L07_A6B2) and his laser ($B9, bank 5) --------- */

static int gem_step(Mm3Machine *m, uint8_t x)        /* L07_A745 */
{
    if (R(O_DIR + x) & 2u) { return mm3_move_left(m, x, 1u); }
    return mm3_move_right(m, x, 0u);
}

static void gem_turn(Mm3Machine *m, uint8_t x)       /* L07_A3D6 */
{
    R(O_DIR + x) ^= 3u;
    R(O_SPRITE + x) ^= 0x40u;
}

static void gem_face(Mm3Machine *m, uint8_t x, int wait)   /* face him; A787 after */
{
    int c;
    mm3_face(m, x);
    c = mm3_face_sprite(m, x);
    if (wait) { R(O_T0 + x) = RD(0xA96Cu + ((R(0xE6u) + R(0xE7u) + (unsigned)c) & 1u)); }
}

static void gem_shot_place(Mm3Machine *m, uint8_t x, uint8_t y)  /* L07_A8EE */
{
    uint8_t o;
    unsigned s;
    R(O_HIT + y) = 0x8Bu;
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_YSCR + y) = R(O_YSCR + x);
    R(O_DIR + y) = R(O_DIR + x);
    o = (uint8_t)(R(O_DIR + x) & 2u);
    s = (unsigned)R(O_X + y) + RD(0xA96Eu + o);
    R(O_X + y) = (uint8_t)s;
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + y) + RD(0xA96Fu + o) + (s >> 8));
}

static void gem_jump(Mm3Machine *m, uint8_t x)       /* @A774: off, a leap at him */
{
    R(O_VXSUB + x) = 0x4Cu;
    R(O_VX + x) = 1u;
    ++R(O_FLAGS + x);
    gem_face(m, x, 1);
}

static void gem_run(Mm3Machine *m, uint8_t x)        /* @A795: anim $35 */
{
    if (R(zjoy1_pressed_bits) & 0x40u) {
        gem_face(m, x, 0);
        mm3_set_anim(m, x, 0x34u);
        return;
    }
    (void)gem_step(m, x);
    if (0xD8u >= R(O_X + x)) { return; }
    R(O_X + x) = 0xD8u;
    if (R(O_T0 + x) & 0x80u) { gem_jump(m, x); return; }
    --R(O_FLAGS + x);
    gem_turn(m, x);
    mm3_set_anim(m, x, 0x33u);
}

static void gem_air(Mm3Machine *m, uint8_t x)        /* @A7F1: state 2 */
{
    uint8_t y;
    if (!mm3_move_vertical(m, x, 0u)) {
        R(O_TIMER + x) = 0u;
        (void)gem_step(m, x);
        return;
    }
    if (R(O_ANIM + x) == 0x34u) {                     /* @A854 */
        if (R(O_TIMER + x) == 0u && R(O_FRAME + x) == 1u) {   /* @A92A: the laser, three */
            R(z00) = x;
            for (y = 0x10u; y < 0x13u && !(R(O_FLAGS + y) & 0x80u); ++y) {
                R(O_ID + y) = 0xB9u;
                R(O_VXSUB + y) = 0u;
                R(O_VYSUB + y) = 0u;
                R(O_VX + y) = 3u;
                R(O_VY + y) = 3u;
                R(O_T0 + y) = 0xB4u;
                R(O_T1 + y) = 0x96u;
                mm3_spawn_child(m, x, y, 0x4Au);
                gem_shot_place(m, x, y);
                R(O_X + y) &= 0xFCu;
            }
            return;
        }
        if (R(O_TIMER + x) != 4u || R(O_FRAME + x) != 2u) { return; }
        gem_face(m, x, 1);
        mm3_set_anim(m, x, 0x35u);
        return;
    }
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
    } else if (!(R(0x0310u) & 0x80u)) {
        gem_face(m, x, 0);
        mm3_set_anim(m, x, 0x34u);
        return;
    }
    if (R(O_ANIM + x) != 0x35u) {                     /* @A81F */
        if (R(O_FRAME + x) == 0u || R(O_TIMER + x) != 4u) { return; }
        mm3_set_anim(m, x, 0x35u);
    }
    if (gem_step(m, x)) { gem_turn(m, x); }
    if (!(R(zjoy1_pressed_bits) & 0x40u)) { return; }
    R(O_VYSUB + x) = 0xABu;
    R(O_VY + x) = 5u;
    mm3_set_anim(m, x, 0x33u);
}

static void gemini_man(Mm3Machine *m, uint8_t x)
{
    uint8_t f = (uint8_t)(R(O_FLAGS + x) & 0x0Fu), y;
    if (f == 2u) { gem_air(m, x); return; }
    if (f != 1u) {
        R(O_VYSUB + x) = 0x3Du;
        R(O_VY + x) = 9u;
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x33u);
        if (R(O_T0 + x) == 0u) {
            R(z00) = x;                               /* L07_A880: his double */
            if (!mm3_free_slot_y(m, &y)) {
                R(O_T1 + x) = y;
                R(O_T1 + y) = x;
                R(O_T0 + y) = 0u;
                mm3_spawn_child(m, x, y, 0x33u);
                R(O_FRAME + y) = 1u;
                R(O_HP + y) = 0x1Cu;
                R(O_FLAGS + y) = 0xC0u;
                R(O_HIT + y) = 0x8Au;
                R(O_X + y) = R(O_X + x);
                R(O_XSCR + y) = R(O_XSCR + x);
                R(O_Y + y) = R(O_Y + x);
                R(O_YSCR + y) = R(O_YSCR + x);
                R(O_ID + y) = 0xD7u;
                R(O_DIR + y) = R(O_DIR + x);
            }
            R(O_T0 + x) = 1u;
        }
    }
    if (!(R(O_T0 + x) & 0x80u)) {                     /* @A6E1: two -- one shot, one left */
        y = R(O_T1 + x);
        if ((R(O_FLAGS + y) & 0x80u) && !mm3_weapon_hit_body(m, x)) {
            y = R(O_T1 + x);
            R(O_HP + y) = (uint8_t)(R(O_HP + x) & 0x1Fu);
            if (R(O_HP + y) < 0x0Fu) {
                R(O_HIT + y) |= 0x40u;
                R(O_FLAGS + x) = 0u;
                R(O_T0 + y) = 0x80u;
                return;
            }
        }
    }
    if (R(O_ANIM + x) == 0x35u) { gem_run(m, x); return; }
    if (R(O_ANIM + x) == 0x34u) {                     /* @A7C7: the shot */
        if (R(O_TIMER + x) == 0u && R(O_FRAME + x) == 1u) {
            R(z00) = x;                               /* @A8D3 */
            if (mm3_free_slot_y(m, &y)) { return; }
            R(O_ID + y) = 0x40u;
            R(O_VXSUB + y) = 0u;
            R(O_VX + y) = 4u;
            mm3_spawn_child(m, x, y, 0x50u);
            gem_shot_place(m, x, y);
            return;
        }
        if (R(O_TIMER + x) != 4u || R(O_FRAME + x) != 2u) { return; }
        R(O_DIR + x) = 1u;
        (void)mm3_face_sprite(m, x);
        mm3_set_anim(m, x, 0x35u);
        return;
    }
    if (!(R(O_T0 + x) & 0x80u) && R(O_ANIM + R(O_T1 + x)) == 0x34u) {
        R(O_TIMER + x) = 0u;
        return;
    }
    if (!mm3_move_vertical(m, x, 0u)) {               /* dropping in */
        R(O_TIMER + x) = 0u;
        (void)gem_step(m, x);
        return;
    }
    if (R(O_FRAME + x) == 0u || R(O_TIMER + x) != 4u) { return; }
    mm3_set_anim(m, x, 0x35u);                        /* landed: runs */
    gem_turn(m, x);
    R(O_X + x) = 0x28u;
    if (R(O_T0 + x) & 0x80u) { gem_jump(m, x); return; }
    gem_run(m, x);
}

static void gemini_double(Mm3Machine *m, uint8_t x)  /* L07_A972: waits for him to pass */
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_T0 + x) == 0u && R(O_X + R(O_T1 + x)) >= 0x30u) {
            R(O_TIMER + x) = 0u;
            return;
        }
        R(O_VXSUB + x) = 0x2Du;
        R(O_VX + x) = 3u;
        R(O_T0 + x) = 3u;
    }
    gemini_man(m, x);
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_gemini(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    switch (id) {
    case 0x1D: routine_1d(m, x); return 1;
    case 0x1E: case 0x28: routine_28(m, x); return 1;
    case 0x25: routine_25(m, x); return 1;
    case 0x26: routine_26(m, x); return 1;
    case 0x27: routine_27(m, x); return 1;
    case 0x29: case 0x45: routine_29(m, x); return 1;
    case 0x2B: routine_2b(m, x, c); return 1;
    case 0x46: routine_46(m, x); return 1;
    case 0x4C: routine_4c(m, x); return 1;
    case 0x71: routine_71(m, x); return 1;
    case 0xB9: mm3e_laser(m, x, 0xA86Au, 0x4Bu, 0x4Cu); return 1;   /* L05_A7BE */
    case 0xD6: gemini_man(m, x); return 1;
    case 0xD7: gemini_double(m, x); return 1;
    default: return 0;
    }
}
