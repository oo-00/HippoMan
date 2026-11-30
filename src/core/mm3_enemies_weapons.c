/* mm3_enemies_weapons.c -- Mega Man's weapons in flight and Rush (ids
 * $80-$88; docs/MM3_PORT_PLAN.md, N5), transcribed from bank $1C.  Labels
 * are MM3's addresses (tools/mm3_dis.py).  The Needle Cannon's shots are the
 * buster's ($01), Top Spin is Mega Man himself (bank $1C @825E). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- Rush: $80 (L1C_86A4) drops in, $81 (L1C_871E) waits and leaves, $82 (L1C_8796) ------ */

static void rush_in(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        mm3_object_move_y(m, x);
        if ((uint8_t)(R(O_Y + x) + 0x10u) < R(O_Y)) { R(O_TIMER + x) = 0u; return; }
        ++R(O_FLAGS + x);
    }
    if (!mm3_move_vertical(m, x, 0u)) { R(O_TIMER + x) = 0u; return; }
    if (R(O_FRAME + x) != 4u) { return; }
    R(O_ID + x) = 0x81u;                              /* landed: the machine he is */
    R(O_FLAGS + x) = 0x80u;
    R(O_T0 + x) = 0u;
    mm3_probe_vertical(m, x, 3u);
    if ((R(0x10u) & 0x10u) || (R(0xA0u) == 0x09u && R(0x41u) != 0x80u)) {
        ++R(O_FLAGS + x);                             /* @86E4: no room -- away again */
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
        return;
    }
    R(O_SPRITE + x) |= 1u;
    mm3_set_anim(m, x, RD(0x8718u + (uint8_t)((uint8_t)(R(0xA0u) - 6u) >> 1)));
}

static void rush_wait(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (--R(O_T0 + x) != 0u) {
            if (R(O_ANIM + x) == 0xD8u) {
                R(O_TIMER + x) = 0u;
                if (R(O_FRAME + x) != 0u) { return; }
            }
            if (R(O_T0 + x) >= 0x88u) { return; }
            R(O_TIMER + x) |= 0x80u;                  /* the last of it: he blinks */
            return;
        }
        ++R(O_FLAGS + x);                             /* @874B: time -- he teleports */
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
        R(O_HIT + x) = 0u;
        R(O_SPRITE + x) &= 0xFCu;
        mm3_set_anim(m, x, 0x13u);
        R(O_FRAME + x) = 4u;
    }
    if (R(O_FRAME + x) != 2u) { return; }
    {
        unsigned s;
        R(O_TIMER + x) = 0u;
        s = (unsigned)R(O_VYSUB + x) + R(0x99u);
        R(O_VYSUB + x) = (uint8_t)s;
        R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
    }
    mm3_sub_vy(m, x);
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; }
}

static void rush_follow(Mm3Machine *m, uint8_t x)    /* the Jet: under him, at most 3 a frame */
{
    unsigned lo = (unsigned)R(O_X) - R(O_X + x);
    unsigned hi = (unsigned)R(O_XSCR) - R(O_XSCR + x) - ((lo >> 8) & 1u);
    uint8_t a = (uint8_t)lo;
    int right = hi <= 0xFFu;
    if (!right) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(O_VX + x) = (a >= 3u) ? 3u : a;
    R(O_VXSUB + x) = 0u;
    if (right) { (void)mm3_move_right(m, x, 8u); } else { (void)mm3_move_left(m, x, 9u); }
    R(z00) = (uint8_t)(R(O_SPRITE) & 0x40u);
    R(O_SPRITE + 1u) = (uint8_t)((R(O_SPRITE + 1u) & 0xBFu) | R(z00));
}

/* ---- $83 (L1C_87DD): Magnet Missile -- turns up or down over a target --------------------- */

static void magnet_missile(Mm3Machine *m, uint8_t x)
{
    uint8_t y, a;
    unsigned lo, hi;
    if (!(R(O_DIR + x) & 3u)) {                       /* @884B: homing, vertical */
        if (R(O_VY + x) != 6u) {
            unsigned s = (unsigned)R(O_VYSUB + x) + 0x20u;
            R(O_VYSUB + x) = (uint8_t)s;
            R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
        }
        if (R(O_DIR + x) & 8u) {
            R(O_ANIM + x) = 0x9Au;
            mm3_sub_vy(m, x);
        } else {
            mm3_add_vy(m, x);
            R(O_ANIM + x) = 0x9Bu;
        }
        if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; }
        return;
    }
    if (R(O_ANIM + x) != 0x97u) { R(O_ANIM + x) = 0x97u; }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if (!(R(O_FLAGS + y) & 0x80u) || !(R(O_HIT + y) & 0x40u)) { continue; }
        lo = (unsigned)R(O_X + x) - R(O_X + y);
        hi = (unsigned)R(O_XSCR + x) - R(O_XSCR + y) - ((lo >> 8) & 1u);
        a = (uint8_t)lo;
        if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
        a = mm3_wide_dist(m, a, ((long)R(O_XSCR + x) * 256L + R(O_X + x)) -
                                ((long)R(O_XSCR + y) * 256L + R(O_X + y)));   /* (WIDE SPAWN: capped) */
        if (a >= 8u) { continue; }
        R(O_VYSUB + x) = R(O_VXSUB + x);              /* over it: turn */
        R(O_VY + x) = R(O_VX + x);
        R(O_DIR + x) = 8u;
        if (R(O_Y + x) >= R(O_Y + y)) { return; }
        R(O_DIR + x) = 4u;
        return;
    }
}

/* ---- $85 (L1C_8947): Hard Knuckle -- speeds up, steered up and down ---------------------- */

static void hard_knuckle(Mm3Machine *m, uint8_t x)
{
    uint8_t a = R(O_ANIM + x);
    if (a == 0x71u) {
        if (R(O_FRAME + x) != 4u) { return; }
        mm3_set_anim(m, x, 0xAFu);
    } else if (a == 0xACu || a == 0xAEu) {
        if (R(O_TIMER + x) != 0u) { return; }
        R(O_ANIM + x) = 0x71u;
        return;
    }
    if (R(O_VX + x) != 3u) {
        unsigned s = (unsigned)R(O_VXSUB + x) + 0x20u;
        R(O_VXSUB + x) = (uint8_t)s;
        R(O_VX + x) = (uint8_t)(R(O_VX + x) + (s >> 8));
    }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    if (R(0x95u) & 1u) { ++R(O_Y + x); } else { --R(O_Y + x); }
    a = (uint8_t)(R(zjoy1_pressed) & 0x0Cu);
    if (a == 0u) { return; }
    if (a & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; }
}

/* ---- $86 (L1C_89C2): Search Snake -- lands, then crawls the walls ---------------------- */

static int snake_side(Mm3Machine *m, uint8_t x)      /* L1C_8A55 */
{
    int c;
    R(O_ANIM + x) = 0xA5u;
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 0x1Eu); } else { c = mm3_move_left(m, x, 0x1Fu); }
    if (c) { R(O_DIR + x) ^= 0x0Cu; }
    return c;
}

static void search_snake(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t d, a;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (!mm3_move_vertical(m, x, 0x12u)) {        /* thrown: along, falling */
            if (R(O_T0 + x) == 0u) { return; }
            --R(O_T0 + x);
            if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
            return;
        }
        R(O_VXSUB + x) = 0u;
        R(O_VYSUB + x) = 0u;
        R(O_VX + x) = 3u;
        R(O_VY + x) = 3u;
        R(O_DIR + x) |= 4u;
        ++R(O_FLAGS + x);
    }
    if (!(R(O_DIR + x) & 8u)) {
        c = mm3_move_down(m, x, 0x12u);
        R(O_ANIM + x) = 0xA6u;
    } else {
        c = mm3_move_up(m, x, 0x13u);
        R(O_ANIM + x) = 0xA7u;
    }
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; return; }
    if (c) {                                          /* @8A48 */
        if (R(O_DIR + x) & 8u) { R(O_FLAGS + x) = 0u; return; }
        (void)snake_side(m, x);
        return;
    }
    d = R(O_DIR + x);                                 /* off an edge: round it */
    if ((d & 0x0Cu) != 8u) { R(O_DIR + x) = (uint8_t)(d ^ 3u); }
    a = R(O_ANIM + x);
    c = snake_side(m, x);
    R(O_ANIM + x) = a;
    R(O_DIR + x) = d;
    if (!c) { R(O_DIR + x) ^= 0x0Cu; }
}

/* ---- $87 (L1C_8A79): Spark Shock -- flies; stuck on a foe, it holds it a while ----------- */

static void spark_shock(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        return;
    }
    if (--R(O_T0 + x) == 0u) { R(O_FLAGS + x) = 0u; }
}

/* ---- $88 (L1C_8A98): Shadow Blade -- out and back ------------------------------------------ */

static void shadow_blade(Mm3Machine *m, uint8_t x)
{
    if (R(O_DIR + x) & 3u) {
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
    }
    if (R(O_DIR + x) & 0x0Cu) {
        if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    }
    if (R(O_YSCR + x) != 0u) { R(O_FLAGS + x) = 0u; return; }
    if (--R(O_T0 + x) != 0u) { return; }
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) { R(O_FLAGS + x) = 0u; return; }
    ++R(O_FLAGS + x);                                 /* the turn back */
    R(O_T0 + x) = 0x14u;
    if (R(O_DIR + x) & 0x0Cu) {
        R(O_DIR + x) ^= 0x0Cu;
        if ((R(O_DIR + x) & 3u) == 0u) { return; }
    }
    R(O_DIR + x) ^= 3u;
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_weapon(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    (void)c;
    switch (id) {
    case 0x80: rush_in(m, x); return 1;
    case 0x81: rush_wait(m, x); return 1;
    case 0x82: rush_follow(m, x); return 1;
    case 0x83: magnet_missile(m, x); return 1;
    case 0x84: mm3e_laser(m, x, 0x8943u, 0xA0u, 0xA1u); return 1;   /* L1C_8888 */
    case 0x85: hard_knuckle(m, x); return 1;
    case 0x86: search_snake(m, x); return 1;
    case 0x87: spark_shock(m, x); return 1;
    case 0x88: shadow_blade(m, x); return 1;
    default: return 0;
    }
}
