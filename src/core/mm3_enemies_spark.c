/* mm3_enemies_spark.c -- Spark Man's stage's enemies and Spark Man
 * (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D, 7 and 5.
 * Labels are MM3's addresses (tools/mm3_dis.py). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- routines $78/$79 (L1C_945F): along the floor, touching at two heights -------------- */

static void routine_78(Mm3Machine *m, uint8_t x)
{
    uint8_t id = R(O_ID + x), keep;
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x3Cu;
    }
    R(O_HIT + x) &= 0xE0u;
    keep = R(O_Y + x);
    R(O_Y + x) = (uint8_t)(keep + RD(0x94AFu + id));
    mm3_touch(m, x);
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 8u); } else { c = mm3_move_left(m, x, 9u); }
    R(O_SPRITE + x) &= 0xBFu;
    if (c) {
        R(O_DIR + x) ^= 3u;
    } else {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0x94B1u + id));
        mm3_touch(m, x);
        (void)mm3_move_vertical(m, x, 8u);
        if (R(0x41u + R(O_DIR + x)) == 0u) { R(O_DIR + x) ^= 3u; }   /* no floor ahead */
    }
    if (R(O_T0 + x) != 0u) {                          /* @94D4 */
        if (--R(O_T0 + x) != 0u) { goto done; }
        ++R(O_ANIM + x);
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
    } else if ((R(O_FRAME + x) | R(O_TIMER + x)) == 0u) {
        if (R(O_ANIM + x) == RD(0x94B3u + id)) {
            R(O_ANIM + x) = (uint8_t)(R(O_ANIM + x) - 2u);
            R(O_T0 + x) = 0x3Cu;
        } else {
            ++R(O_ANIM + x);
        }
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
    }
done:
    R(O_Y + x) = keep;
    if (R(O_ANIM + x) == RD(0x94B3u + id)) {
        R(O_HIT + x) = (uint8_t)((R(O_HIT + x) & 0xE0u) | RD(0x94B5u + id));
        mm3_touch(m, x);
    }
}

/* ---- routine $6C (L1C_952F) and its drops $62 (L1C_9593) -------------------------------- */

static int stacked(Mm3Machine *m, uint8_t x)         /* L1C_95B9: one already at x, y $0500 */
{
    uint8_t y;
    R(z00) = x;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if (y == x) { continue; }
        if (!(R(O_FLAGS + y) & 0x80u) || (R(O_SPRITE + y) & 0x04u)) { continue; }
        if (R(O_X + x) == R(O_X + y) && R(O_Y + y) == R(O_T0 + x)) { return 1; }
    }
    return 0;
}

static void routine_6c(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (mm3_dist_x(m, x, &c) >= 0x3Cu) { return; }
        ++R(O_FLAGS + x);
    }
    if (R(O_T1 + x) == 0u) {
        R(O_T0 + x) = 0x70u;
        if (stacked(m, x)) { return; }
        if (mm3_free_slot_y(m, &y)) { return; }
        mm3_spawn_child(m, x, y, 0x94u);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_ID + y) = 0x62u;
        R(O_HIT + y) = R(O_HIT + x);
        R(O_SPRITE + y) = 0xB2u;
        R(O_T1 + x) = 0x5Bu;
        R(O_VYSUB + y) = 0xABu;
        R(O_VY + y) = 0xFFu;
        R(O_HP + y) = 8u;
    }
    --R(O_T1 + x);
}

static void routine_62(Mm3Machine *m, uint8_t x)
{
    if (!mm3_move_vertical(m, x, 0x1Eu) && R(O_Y + x) >= 0x70u) {
        R(O_T0 + x) = 0x90u;
        if (stacked(m, x)) { R(O_Y + x) = 0x70u; }
    }
    R(O_SPRITE + x) |= 0x20u;
}

/* ---- routine $35 (L1D_B352): drops in, bobs along, bursts into eight ($0F) ---------------- */

static void burst_35(Mm3Machine *m, uint8_t x)       /* @B3E7 */
{
    uint8_t y, i;
    (void)mm3_sfx_queue(m, 0x26u, x);
    mm3_set_anim(m, x, 0x56u);
    R(z00) = x;
    R(z01) = 7u;
    do {
        if (mm3_free_slot_y(m, &y)) { break; }
        i = R(z01);
        R(O_VXSUB + y) = RD(0xB454u + i);
        R(O_VX + y) = RD(0xB45Cu + i);
        R(O_VYSUB + y) = RD(0xB464u + i);
        R(O_VY + y) = RD(0xB46Cu + i);
        R(O_DIR + y) = RD(0xB474u + i);
        x = R(z00);
        mm3_spawn_child(m, x, y, 0x57u);
        R(O_HIT + y) = 0x80u;
        R(O_ID + y) = 0x0Fu;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x0Cu);
    } while ((int8_t)--R(z01) >= 0);
    x = R(z00);
    ++R(O_T2 + x);
}

static void routine_35(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    unsigned s;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_SPRITE + x) & 0x04u) {
            if (mm3_dist_x(m, x, &c) >= 0x61u) { return; }
            R(O_SPRITE + x) &= 0xFBu;
            (void)mm3_face_sprite(m, x);
            return;
        }
        mm3_object_move_y(m, x);
        if (R(O_Y + x) < 0x78u) { return; }
        R(O_T0 + x) = 0x11u;
        R(O_T1 + x) = 3u;
        ++R(O_FLAGS + x);
    }
    if (R(O_ANIM + x) == 0x56u) {
        if (R(O_TIMER + x) != 0u) { return; }
        mm3_set_anim(m, x, 0x55u);
    }
    if (--R(O_T0 + x) == 0u) {
        R(O_T0 + x) = 0x11u;
        ++R(O_T1 + x);
    }
    R(O_T1 + x) &= 3u;
    y = R(O_T1 + x);
    s = (unsigned)R(O_YSUB + x) + RD(0xB44Cu + y);
    R(O_YSUB + x) = (uint8_t)s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0xB450u + y) + (s >> 8));
    if (R(O_DIR + x) & 2u) {
        if (R(O_T2 + x) == 0u) {
            (void)mm3_dist_x(m, x, &c);
            if (c) { burst_35(m, x); return; }        /* he got past it */
        }
        mm3_sub_vx(m, x);
    } else {
        if (R(O_T2 + x) == 0u) {
            (void)mm3_dist_x(m, x, &c);
            if (!c) { burst_35(m, x); return; }
        }
        mm3_add_vx(m, x);
    }
}

/* ---- routine $3E (L1D_B9E5): a lift up, and down with him ------------------------------- */

static void routine_3e(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 1u;
        R(O_T3 + x) = R(O_Y + x);
        if (mm3_dist_y(m, x, &c) >= 0x15u) { return; }
        if (mm3_dist_x(m, x, &c) >= 0x0Au) { return; }
        ++R(O_FLAGS + x);
    }
    if (R(O_T0 + x) == 0u) {                          /* up */
        unsigned s;
        mm3_sub_vy(m, x);
        s = (unsigned)R(O_VYSUB + x) + 0x10u;
        R(O_VYSUB + x) = (uint8_t)s;
        R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
        if (R(O_VY + x) == 3u) { R(O_VYSUB + x) = 0u; }
        if (R(O_Y + x) >= 0x3Au) { return; }
        ++R(O_T0 + x);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 1u;
        return;
    }
    if (!(R(O_FLAGS + x) & 2u)) {                     /* down, him on it */
        mm3e_carry_down(m, x);
        if (R(O_Y + x) < R(O_T3 + x)) { return; }
        ++R(O_FLAGS + x);
    }
    if (mm3_dist_y(m, x, &c) >= 0x16u) { return; }    /* back at the bottom: on again? */
    if (mm3_dist_x(m, x, &c) >= 9u) { return; }
    --R(O_FLAGS + x);
    --R(O_T0 + x);
}

/* ---- Spark Man (routine $D2, bank 7 L07_A319), his sparks ($43) and his shot ($B8) --------- */

static void spark_face(Mm3Machine *m, uint8_t x)     /* L07_A35D: the sprite turned, the way kept */
{
    uint8_t d = R(O_DIR + x);
    mm3_face(m, x);
    (void)mm3_face_sprite(m, x);
    R(O_DIR + x) = d;
}

static void spark_sparks(Mm3Machine *m, uint8_t x)   /* @A42D: eight, all ways */
{
    uint8_t y, i;
    R(z00) = x;
    R(z01) = 7u;
    do {
        if (mm3_free_slot_y(m, &y)) { break; }
        i = R(z01);
        R(O_VXSUB + y) = RD(0xA4F3u + i);
        R(O_VX + y) = RD(0xA4FBu + i);
        R(O_VYSUB + y) = RD(0xA503u + i);
        R(O_VY + y) = RD(0xA50Bu + i);
        R(O_DIR + y) = RD(0xA513u + i);
        x = R(z00);
        mm3_spawn_child(m, x, y, 0x3Au);
        R(O_HIT + y) = 0x8Bu;
        R(O_ID + y) = 0x43u;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 8u);
    } while ((int8_t)--R(z01) >= 0);
}

static void spark_shot(Mm3Machine *m, uint8_t x)     /* @A485: one, aimed */
{
    uint8_t y, o;
    unsigned s;
    R(0x0Eu) = x;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 5u);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_X + y) = R(O_X + x);
    mm3_spawn_child(m, x, y, 0x3Cu);
    R(O_HIT + y) = 0x8Au;
    R(O_ID + y) = 0xB8u;
    R(0x0Fu) = y;
    R(z02) = 0u;
    R(0x03u) = 2u;
    mm3_aim(m, y);
    y = R(0x0Fu);
    R(O_DIR + y) = R(0x0Cu);
    o = (uint8_t)(R(0x0Cu) & 2u);
    s = (unsigned)R(O_X + y) + RD(0xA4EFu + o);
    R(O_X + y) = (uint8_t)s;
    R(O_XSCR + y) = (uint8_t)(R(O_XSCR + y) + RD(0xA4F0u + o) + (s >> 8));
}

static void spark_man(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) != 0u) {             /* @A3E7: the attack */
        spark_face(m, x);
        if ((R(O_FRAME + x) | R(O_TIMER + x)) == 0u) {
            if (R(O_ANIM + x) != 0x39u) { mm3_set_anim(m, x, 0x39u); return; }
            mm3_set_anim(m, x, 0x37u);
            ++R(O_FRAME + x);
            R(O_T0 + x) = 0x64u;
            --R(O_FLAGS + x);
            return;
        }
        if (R(O_TIMER + x) != 0u) { return; }
        if (R(O_ANIM + x) != 0x39u) {
            if (R(O_FRAME + x) == 3u) { spark_sparks(m, x); }
        } else if (R(O_FRAME + x) == 0x0Au) {
            spark_shot(m, x);
        }
        return;
    }
    if (R(O_T0 + x) != 0u) {                          /* the pose after */
        if (--R(O_T0 + x) == 0u) { --R(O_FRAME + x); }
        spark_face(m, x);
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_FRAME + x) != 0u) {                       /* hops on the spot */
        if (R(O_TIMER + x) != 8u) { return; }
        if (--R(O_T2 + x) == 0u) {
            mm3_set_anim(m, x, 0x38u);
            ++R(O_FLAGS + x);
            spark_face(m, x);
            return;
        }
        R(O_VYSUB + x) = 0x88u;
        R(O_VY + x) = 0x06u;
        return;
    }
    if (R(O_T2 + x) == 0u) {                          /* @A36C: how many hops */
        int c;
        uint8_t a;
        mm3_set_anim(m, x, 0x37u);
        c = mm3_face_sprite(m, x);
        R(O_VYSUB + x) = 0x88u;
        R(O_VY + x) = 0x06u;
        a = (uint8_t)(R(0xE4u) + R(0xE6u) + (unsigned)c);
        R(0xE7u) = a;
        R(O_T2 + x) = (uint8_t)((a & 3u) + 1u);
    }
    if (!mm3_move_vertical(m, x, 0x1Eu)) {            /* the hop across */
        R(O_TIMER + x) = 0u;
        y = (uint8_t)(R(O_T1 + x) & 3u);
        R(O_VXSUB + x) = RD(0xA4E7u + y);
        R(O_VX + x) = RD(0xA4EBu + y);
        if (R(O_DIR + x) & 2u) { (void)mm3_move_left(m, x, 0x21u); } else { (void)mm3_move_right(m, x, 0x20u); }
        return;
    }
    R(O_X + x) = RD(0xA4DFu + R(O_T1 + x));           /* landed: on his mark */
    ++R(O_FRAME + x);
    R(O_TIMER + x) = 0u;
    R(O_T1 + x) = (uint8_t)((R(O_T1 + x) + 1u) & 7u);
    if ((R(O_T1 + x) & 3u) == 0u) {
        R(O_DIR + x) ^= 3u;
        R(O_SPRITE + x) ^= 0x40u;
    }
}

static void spark_shot_fly(Mm3Machine *m, uint8_t x)  /* L05_A796 */
{
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (!(R(O_SPRITE + x) & 0x80u)) { R(O_FLAGS + x) = 0u; return; }
    if (R(O_DIR + x) & 2u) { mm3_sub_vx(m, x); } else { mm3_add_vx(m, x); }
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_spark(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    (void)c;
    switch (id) {
    case 0x35: routine_35(m, x); return 1;
    case 0x3E: routine_3e(m, x); return 1;
    case 0x43: mm3e_fly(m, x); return 1;
    case 0x62: routine_62(m, x); return 1;
    case 0x6C: routine_6c(m, x); return 1;
    case 0x78: case 0x79: routine_78(m, x); return 1;
    case 0xB8: spark_shot_fly(m, x); return 1;
    case 0xD2: spark_man(m, x); return 1;
    default: return 0;
    }
}
