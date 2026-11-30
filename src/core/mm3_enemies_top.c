/* mm3_enemies_top.c -- Top Man's stage's enemies and Top Man
 * (docs/MM3_PORT_PLAN.md, N5), transcribed from banks $1C/$1D and 6.  Labels
 * are MM3's addresses (tools/mm3_dis.py). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- routine $30 (L1D_AB5B) and its runner $31 (L1D_AC82) --------------------------------- */

/* L1D_AC27: may another come?  Returns 0 with *y a free slot at or below x;
 * 1 (and x gone, if out of place) otherwise. */
static int room_for(Mm3Machine *m, uint8_t x, uint8_t *yout)
{
    int c;
    uint8_t y, n = 0u;
    unsigned lo, hi;
    if (mm3_dist_x(m, x, &c) >= 0x44u) { return 1; }
    lo = (unsigned)R(O_X + x) - R(zscreen_xcoord_undo);
    R(z00) = (uint8_t)lo;
    hi = (unsigned)R(O_XSCR + x) - R(0xF9u) - ((lo >> 8) & 1u);
    if (hi > 0xFFu || R(z00) < 0x80u) { goto gone; }
    R(z01) = 0u;
    R(z00) = x;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if (y == x) { continue; }
        if ((R(O_FLAGS + y) & 0x80u) && (R(O_SPRITE + y) & 0x80u) && R(O_ID + y) == 0x30u) { ++n; }
    }
    R(z01) = n;
    if (n == 3u) { goto gone; }
    for (y = x; y != 0x0Fu; --y) {
        if (!(R(O_FLAGS + y) & 0x80u)) { *yout = y; return 0; }
    }
gone:
    R(O_FLAGS + x) = 0u;
    return 1;
}

static void routine_30(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_ANIM + x) == 0x2Fu) {                     /* @ABEA: after him */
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
        return;
    }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        unsigned s;
        if (room_for(m, x, &y)) { return; }
        R(O_SPRITE + x) &= 0xFBu;
        ++R(O_FLAGS + x);
        R(O_VYSUB + x) = 0x66u;
        R(O_VY + x) = 0u;
        mm3_spawn_child(m, x, y, 0x2Eu);
        R(O_ID + y) = 0x31u;
        R(O_Y + y) = R(O_Y + x);
        s = (unsigned)R(zscreen_xcoord_undo) + 4u;
        R(O_X + y) = (uint8_t)s;
        R(O_XSCR + y) = (uint8_t)(R(0xF9u) + (s >> 8));
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 4u;
        s = (unsigned)R(O_X + x) - 8u;
        R(O_T0 + y) = (uint8_t)s;
        R(O_T2 + y) = (uint8_t)(R(O_XSCR + x) - ((s >> 8) & 1u));
        R(O_T1 + y) = x;
        R(O_HIT + y) = 0u;
    }
    R(O_SPRITE + x) &= 0xFBu;                         /* @ABC9 */
    if (R(O_T0 + x) != 0u) { return; }
    R(O_TIMER + x) = 0u;
    if (R(znmi_frame) & 0x04u) { R(O_SPRITE + x) |= 0x04u; }
}

static void routine_31(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        unsigned lo, hi;
        R(O_T3 + x) = 0u;
        mm3_add_vx(m, x);
        lo = (unsigned)R(O_T0 + x) - R(O_X + x);
        hi = (unsigned)R(O_T2 + x) - R(O_XSCR + x) - ((lo >> 8) & 1u);
        if (hi > 0xFFu) {                             /* there */
            R(O_X + x) = R(O_T0 + x);
            R(O_XSCR + x) = R(O_T2 + x);
            ++R(O_FLAGS + x);
            y = R(O_T1 + x);
            R(O_T0 + y) = 8u;
            R(O_T0 + x) = 8u;
        }
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_T3 + x) == 0u) {
        (void)mm3_sfx_queue(m, 0x25u, x);
        ++R(O_T3 + x);
    }
    R(0x95u) = 1u;
    if (R(O_T0 + x) != 0u) {
        if (R(O_TIMER + x) != 0u) { return; }
        --R(O_T0 + x);
        ++R(O_X + x);
        return;
    }
    if (R(O_FRAME + x) != 0u) { return; }
    R(O_TIMER + x) = 0u;
    y = R(O_T1 + x);
    if (R(O_FRAME + y) != 0u) { return; }
    R(O_TIMER + y) = 0u;
    R(O_T0 + y) = 0u;
    R(O_FLAGS + x) = 0u;
    R(O_ANIM + y) = 0x2Fu;
    R(O_HIT + y) = 0xC0u;
    R(O_HP + y) = 1u;
}

/* ---- routine $37 (L1D_B1BD) --------------------------------------------------------------- */

static void routine_37(Mm3Machine *m, uint8_t x)
{
    uint8_t a;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x18u); } else { (void)mm3_move_left(m, x, 0x19u); }
        if (mm3_move_vertical(m, x, 0x18u)) {
            uint8_t r = (uint8_t)(R(0xE4u) + R(0xE5u) + 1u);   /* LB224: the carry, landed */
            R(0xE5u) = r;
            R(O_VYSUB + x) = RD(0xB23Au + (r & 1u));
            R(O_VY + x) = RD(0xB23Cu + (r & 1u));
            ++R(O_FLAGS + x);
            R(O_HIT + x) = 0xCBu;
            a = 0x2Bu;
        } else {
            R(O_HIT + x) = 0xC3u;
            a = 0x2Au;
        }
        mm3_set_anim(m, x, a);
        return;
    }
    if (R(O_ANIM + x) == 0x2Bu && R(O_FRAME + x) != 2u) { return; }
    mm3_set_anim(m, x, 0x29u);
    if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
    R(O_T0 + x) = 0x3Cu;
    --R(O_FLAGS + x);
    mm3_face(m, x);
}

/* ---- routine $38 (L1D_B23E): a block that rises and sinks, and carries him ------------------ */

static void routine_38(Mm3Machine *m, uint8_t x)
{
    int c;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 1u;
        ++R(O_FLAGS + x);
        if (R(O_Y + x) < 0x88u) { ++R(O_T1 + x); }
        R(O_T0 + x) = 0x10u;
        R(O_DIR + x) = 1u;
        return;
    }
    if (mm3_dist_x(m, x, &c) < 0x16u && mm3_dist_y(m, x, &c) < 0x15u) {   /* on it: carried */
        R(0x36u) = (R(O_DIR + x) & 2u) ? 2u : 1u;
        R(0x37u) = 0u;
        R(0x38u) = 1u;
        if (--R(O_T0 + x) == 0u) {
            R(O_T0 + x) = 0x10u;
            R(O_DIR + x) ^= 3u;
        }
    }
    if (R(O_T1 + x) == 0u) {
        mm3_sub_vy(m, x);
        if (R(O_YSCR + x) != 0u) { R(O_YSCR + x) = 0u; }
        return;
    }
    mm3e_carry_down(m, x);
}

/* L1D_B2AF: a lift going down, him on it carried (2 lines a frame, then
 * pushed out of the floor). */
void mm3e_carry_down(Mm3Machine *m, uint8_t x)
{
    int c;
    uint8_t keep = R(O_Y + x);
    --R(O_Y + x);
    c = mm3_player_touch(m, x);
    R(O_Y + x) = keep;
    if (!c) {
        if (R(O_Y) < R(O_Y + x)) {
            unsigned s = (unsigned)R(O_Y) + 2u;
            R(O_Y) = (uint8_t)s;
            if ((uint8_t)s >= 0xF0u) {
                R(O_Y) = (uint8_t)(s + 0x10u);
                ++R(O_YSCR);
            }
        }
        R(0x0Fu) = x;
        mm3_probe_vertical(m, 0u, 0u);
        if (R(0x10u) & 0x10u) { mm3_snap_up(m, 0u); }
        x = R(0x0Fu);
    }
    mm3_add_vy(m, x);
    if (R(O_YSCR + x) != 0u) { R(O_YSCR + x) = 0u; }
}

/* ---- routine $47 (L1D_B07F) and its shots $42 (L1D_B156) ---------------------------------- */

static void shoot_47(Mm3Machine *m, uint8_t x)       /* L1D_B11C */
{
    uint8_t y;
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 4u);
    mm3_spawn_child(m, x, y, 0xE2u);
    R(O_SPRITE + y) = 0x98u;
    R(O_HIT + y) = 0xC0u;
    R(O_ID + y) = 0x42u;
    R(O_HP + y) = 1u;
}

static void routine_47(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        (void)mm3_face_sprite(m, x);
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x36u;
        R(O_T1 + x) = 0x10u;
    }
    if (!(R(O_FLAGS + x) & 2u)) {
        if (R(O_ANIM + x) != 0xD6u) {
            if (R(O_T2 + x) >= 3u) {                  /* @B0ED: three out -- wait */
                uint8_t y;
                R(z00) = 0u;
                R(z01) = 0xE2u;
                for (y = 0x1Fu; y != 0x0Fu; --y) {
                    if ((R(O_FLAGS + y) & 0x80u) && R(O_ANIM + y) == R(z01)) { ++R(z00); }
                }
                if (R(z00) != 3u) { --R(O_T2 + x); }
                R(O_T0 + x) = 0x38u;
                return;
            }
            if (--R(O_T0 + x) != 0u) { goto closed; }
            mm3_set_anim(m, x, 0xD6u);
        }
        R(O_FRAME + x) = 0u;                          /* @B0B5 */
        R(O_TIMER + x) = 0u;
        shoot_47(m, x);
        ++R(O_T2 + x);
        R(O_T0 + x) = 0x36u;
        ++R(O_FLAGS + x);
    }
    R(O_FRAME + x) = 0u;                              /* @B0CB */
    R(O_TIMER + x) = 0u;
    if (--R(O_T1 + x) != 0u) { return; }
    R(O_T1 + x) = 0x10u;
    --R(O_FLAGS + x);
closed:
    if (R(O_ANIM + x) != 0xC6u) { mm3_set_anim(m, x, 0xC6u); }
}

static void routine_42(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_T1 + x) = 0u;
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 2u;
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0xF0u;
        mm3_fall_speed(m, x);
    }
    if (mm3_move_vertical(m, x, 8u)) {
        int c;
        if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 8u); } else { c = mm3_move_left(m, x, 9u); }
        if (c) { R(O_DIR + x) ^= 3u; }
    }
    if (--R(O_T0 + x) == 0u) {
        mm3_set_anim(m, x, 0x71u);
        R(O_ID + x) = 0u;
        return;
    }
    if (R(O_T1 + x) != 0u || R(O_T0 + x) != 0xB4u) { return; }
    R(O_T0 + x) = 0xF0u;
    ++R(O_T1 + x);
}

/* ---- routine $4F (L1D_BB55): the lift that lights the room -------------------------------- */

static void routine_4f(Mm3Machine *m, uint8_t x)
{
    uint8_t y, top;
    if (R(O_ANIM + x) == 0u) { return; }
    mm3_object_move_y(m, x);
    R(0x54u) = 0u;
    top = RD(0xBBBCu + (R(O_XSCR + x) == 0x0Bu ? 0u : 1u));
    if (top >= R(O_Y + x)) {
        R(O_TIMER + x) = 0u;
        return;
    }
    R(O_Y + x) = top;
    if (R(O_TIMER + x) != 2u || R(O_FRAME + x) != 2u) { return; }
    R(0x060Du) = 0x20u;
    R(0x062Du) = 0x20u;
    R(0x060Eu) = 0x37u;
    R(0x062Eu) = 0x37u;
    R(0x060Fu) = 0x17u;
    R(0x062Fu) = 0x17u;
    R(zpalette_update_flag) = 0x17u;
    R(O_ANIM + x) = 0u;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if (R(O_FLAGS + y) & 0x80u) { R(O_SPRITE + y) &= 0xFBu; }
    }
}

/* ---- the mid-boss: routines $8A (L1D_BBBE), $8C (L1D_BCA8), their $8D/$8E, the end $63 ------ */

static int pair_busy(Mm3Machine *m)                  /* either's shots ($CF/$D0) still out */
{
    uint8_t y;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        if ((R(O_FLAGS + y) & 0x80u) && (R(O_ANIM + y) == 0xCFu || R(O_ANIM + y) == 0xD0u)) { return 1; }
    }
    return 0;
}

static void routine_8a(Mm3Machine *m, uint8_t x)
{
    uint8_t anim, y;
    if (R(O_SPRITE + x) & 0x04u) { return; }
    anim = R(O_ANIM + x);
    (void)mm3_weapon_hit_body(m, x);
    R(O_ANIM + x) = anim;
    if (R(O_HP + x) == 0u) {                          /* beaten: the end, the rest cleared */
        int i;
        R(O_T1 + x) = 0u;
        R(O_HIT + x) = 0u;
        R(O_T2 + x) = 4u;
        R(O_ID + x) = 0x63u;
        for (i = 0x0F; i >= 0; --i) { R(0x0310u + (unsigned)i) = 0u; }
        R(O_FLAGS + x) = 0x80u;
        return;
    }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_TIMER + x) = 0u;
        if (pair_busy(m) || R(0x54u) != 0u) { return; }
        ++R(O_FLAGS + x);
        return;
    }
    if ((R(O_TIMER + x) | R(O_FRAME + x)) == 0u) {
        if (++R(O_T1 + x) == 2u) {
            --R(O_FLAGS + x);
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0u;
            ++R(0x54u);
            return;
        }
        R(O_T0 + x) = 0x3Cu;
        return;
    }
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_TIMER + x) != 0u || R(O_FRAME + x) != 2u) { return; }
    if (mm3_free_slot_y(m, &y)) { return; }
    mm3_spawn_child(m, x, y, 0xCFu);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HIT + y) = 0xC0u;
    R(O_HP + y) = 8u;
    R(O_ID + y) = 0x8Du;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 1u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    mm3_face(m, x);
    R(O_DIR + y) = R(O_DIR + x);
}

static void routine_8c(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_SPRITE + x) & 0x04u) { return; }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(O_TIMER + x) = 0u;
        if (pair_busy(m) || R(0x54u) == 0u) { return; }
        ++R(O_FLAGS + x);
        return;
    }
    if ((R(O_TIMER + x) | R(O_FRAME + x)) == 0u) { --R(O_FLAGS + x); }
    if (R(O_FRAME + x) != 2u || R(O_TIMER + x) != 0u) { return; }
    R(0x10u) = 2u;
    mm3_face(m, x);
    do {
        uint8_t i;
        if (mm3_free_slot_y(m, &y)) { return; }
        mm3_spawn_child(m, x, y, 0xD0u);
        R(O_FRAME + y) = 1u;
        R(O_HP + y) = 1u;
        R(O_HIT + y) = 0xCBu;
        R(O_ID + y) = 0x8Eu;
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = R(O_Y + x);
        R(O_DIR + y) = R(O_DIR + x);
        R(z00) = x;
        i = R(0x10u);
        R(O_VYSUB + y) = RD(0xBD59u + i);
        R(O_VY + y) = RD(0xBD5Cu + i);
        R(O_VXSUB + y) = RD(0xBD5Fu + i);
        R(O_VX + y) = RD(0xBD62u + i);
        R(O_T0 + y) = 0x1Eu;
        R(O_T1 + y) = 0x1Eu;
        x = R(z00);
    } while ((int8_t)--R(0x10u) >= 0);
    R(0x54u) = 0u;
}

static void routine_8d(Mm3Machine *m, uint8_t x)
{
    int c;
    if (mm3_move_vertical(m, x, 8u)) {
        R(O_VYSUB + x) = 0x44u;
        R(O_VY + x) = 0x03u;
    }
    if (R(O_DIR + x) & 1u) { c = mm3_move_right(m, x, 8u); } else { c = mm3_move_left(m, x, 9u); }
    if (c) { R(O_DIR + x) ^= 3u; }
}

static void routine_8e(Mm3Machine *m, uint8_t x)
{
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
        mm3_object_move_y(m, x);
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        return;
    }
    {
        int c = mm3_move_vertical(m, x, 0x12u);
        R(O_FRAME + x) = 1u;
        if (c) {
            R(O_FRAME + x) = 0u;
            if (--R(O_T1 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
            R(O_T1 + x) = 0x3Cu;
            R(O_VYSUB + x) = 0xA8u;
            R(O_VY + x) = 0x05u;
            R(O_VXSUB + x) = 0xF1u;
            R(O_VX + x) = 0x00u;
            mm3_face(m, x);
        }
    }
    if (R(O_DIR + x) & 1u) { (void)mm3_move_right(m, x, 0x1Eu); } else { (void)mm3_move_left(m, x, 0x1Fu); }
    R(O_TIMER + x) = 0u;
}

static void routine_63(Mm3Machine *m, uint8_t x)     /* L1D_A83F: the explosions, the colours */
{
    uint8_t y, i, j;
    if (R(O_T1 + x) != 0u) { --R(O_T1 + x); return; }
    R(O_T1 + x) = 0x0Au;
    if (mm3_free_slot_y(m, &y)) { return; }
    (void)mm3_sfx_queue(m, 0x27u, x);
    mm3_spawn_child(m, x, y, 0x71u);
    R(O_ID + y) = 0x19u;
    R(O_HIT + y) = 0u;
    R(O_T0 + y) = 0u;
    R(O_XSCR + y) = R(O_XSCR + x);
    R(z00) = x;
    R(z01) = R(O_Y + x);
    R(z02) = R(O_X + x);
    i = R(O_T2 + x);
    R(O_Y + y) = (uint8_t)(R(z01) + RD(0xA8DCu + i));
    R(O_X + y) = (uint8_t)(R(z02) + RD(0xA8E4u + i));
    i = (uint8_t)(i << 2);
    for (j = 0u; j != 4u; ++j) {
        R(0x060Cu + j) = RD(0xA8BCu + i + j);
        R(0x062Cu + j) = RD(0xA8BCu + i + j);
    }
    R(zpalette_update_flag) = 0xFFu;
    x = R(z00);
    ++R(O_T2 + x);
    if ((R(O_T2 + x) & 3u) != 0u) { return; }
    R(O_FLAGS + x) = 0u;
    --R(O_T1 + x);
}

/* ---- Top Man (routine $C2, bank 6 L06_A4B3) and his tops ($C5, L06_A62B) --------------------- */

static void top_tops(Mm3Machine *m, uint8_t x)       /* L06_A5BC: three, waiting in the air */
{
    uint8_t y;
    R(z01) = 0u;
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        R(z00) = y;
        R(O_DIR + y) = R(O_DIR + x);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(O_XSCR + x);
        R(O_Y + y) = (uint8_t)(R(O_Y + x) - 0x0Eu);
        R(O_HP + y) = 0u;
        R(O_ID + y) = 0u;
        R(O_VXSUB + y) = 0u;
        R(O_VYSUB + y) = 0u;
        R(O_VX + y) = 4u;
        R(O_VY + y) = 4u;
        mm3_spawn_child(m, x, y, 0x46u);
        R(O_HIT + y) = 0x8Bu;
        R(O_SPAWN + y) = 0x10u;
        R(O_T0 + y) = RD(0xA625u + R(z01));
        R(O_T1 + y) = RD(0xA628u + R(z01));
        ++R(z01);
    } while (R(z01) < 3u);
}

static void top_man(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0:                                           /* A4CE */
        R(O_T0 + x) = 0x3Cu;
        R(O_T1 + x) = 0x3Cu;
        R(O_FLAGS + x) |= 0x40u;
        ++R(O_FLAGS + x);
        return;
    case 1:                                           /* A4E2: the tops */
        R(O_HIT + x) = 0xCAu;
        if (R(O_FRAME + x) == 2u && R(O_T2 + x) == 0u) {
            top_tops(m, x);
            ++R(O_T2 + x);
        }
        if (R(O_FRAME + x) == 3u && (R(O_TIMER + x) & 8u)) {   /* they go: id $C5 */
            y = 0x1Fu;
            for (;;) {
                if (R(O_SPAWN + y) == 0x10u) {
                    R(O_ID + y) = 0xC5u;
                    --y;
                    continue;                         /* (no bound test on this way: the ROM's) */
                }
                if (--y == 0x0Fu) { break; }
            }
        }
        if (R(O_FRAME + x) == 5u && R(O_TIMER + x) != 0u) {
            ++R(O_FLAGS + x);
            mm3_set_anim(m, x, 0x44u);
        }
        return;
    case 2:                                           /* A53A: spinning */
        if (R(O_ANIM + x) != 0x47u) {
            if (R(O_T2 + x) == 0u) { goto count; }
            if (--R(O_T0 + x) != 0u) { return; }
            mm3_set_anim(m, x, 0x47u);
            R(O_HIT + x) = 0xAAu;
        }
        if (R(O_FRAME + x) == 2u) {
            mm3_set_anim(m, x, 0x48u);
            --R(O_T2 + x);
        }
count:
        if (--R(O_T1 + x) != 0u) { return; }
        ++R(O_FLAGS + x);
        R(O_T0 + x) = 0x78u;
        R(O_T1 + x) = 0x78u;
        return;
    case 3:                                           /* A575: across the room */
        if (R(O_T3 + x) & 1u) {
            mm3_add_vx(m, x);
            if (R(O_X + x) < 0xD0u) { return; }
        } else {
            mm3_sub_vx(m, x);
            if (R(O_X + x) >= 0x30u) { return; }
        }
        R(O_T3 + x) ^= 1u;
        R(O_DIR + x) ^= 3u;
        R(O_SPRITE + x) ^= 0x40u;
        mm3_set_anim(m, x, 0x49u);
        R(O_FLAGS + x) = (uint8_t)(R(O_FLAGS + x) - 2u);
        R(O_T2 + x) = 0u;
        return;
    default:
        (void)MM3_FAULT(m);
        return;
    }
}

static void top_c5(Mm3Machine *m, uint8_t x)
{
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* up and out */
        if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
        mm3_sub_vy(m, x);
        if (--R(O_T0 + x) == 0u) {
            R(O_T0 + x) = 0u;
            ++R(O_FLAGS + x);
        }
        return;
    }
    if (!(R(O_FLAGS + x) & 2u)) {                     /* a wait */
        if (--R(O_T1 + x) == 0u) { ++R(O_FLAGS + x); }
        return;
    }
    if (R(O_T0 + x) == 0u) {                          /* aimed at him */
        R(z02) = 0x33u;
        R(0x03u) = 0x05u;
        mm3_aim(m, x);
        R(O_DIR + x) = R(0x0Cu);
        ++R(O_T0 + x);
    }
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_top(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    (void)c;
    switch (id) {
    case 0x30: routine_30(m, x); return 1;
    case 0x31: routine_31(m, x); return 1;
    case 0x37: routine_37(m, x); return 1;
    case 0x38: routine_38(m, x); return 1;
    case 0x42: routine_42(m, x); return 1;
    case 0x47: routine_47(m, x); return 1;
    case 0x4F: routine_4f(m, x); return 1;
    case 0x63: routine_63(m, x); return 1;
    case 0x8A: routine_8a(m, x); return 1;
    case 0x8C: routine_8c(m, x); return 1;
    case 0x8D: routine_8d(m, x); return 1;
    case 0x8E: routine_8e(m, x); return 1;
    case 0xC2: top_man(m, x); return 1;
    case 0xC5: top_c5(m, x); return 1;
    default: return 0;
    }
}
