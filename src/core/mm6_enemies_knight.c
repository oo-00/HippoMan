/* mm6_enemies_knight.c -- Knight Man's stage ($51 = 6; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $3D (bank $29 $9CB4): the shield-bearer -- a guard ($3E) at
 * offset 3; bursts ($2E) out every $3C frames, turned to Mega Man; hit (not
 * by the $14) it swings: $3F, the blade, out $0C+$2D+$0C frames ---------------- */

/* $299D90 (the rest of it $299D96: dead, the explosion $17 by far $41). */
static int shield_dead(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(O_HP + x) = 0xFFu;
    r->y = 0x17u;
    J(mm6_far(m, 0x9D9Du, r));
    DONE(r->a);
}

static int shield(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9CB4:
            J(mm6_l_init(m, r, 0x9CB4u));
            r->y = 0x3Eu;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            pc = 0x9CEDu;
            continue;
        case 0x9CCC:
            r->x = x = R(0x8F);
            r->y = 0x59u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x9CD8:
            YH(0x9CD8u, mm6_y_ea6a(m, r));
        case 0x9CDB:
            r->a = R(O_HIT + x);
            if (r->a != 0u) { pc = 0x9D12u; continue; }
            r->y = 0u;
            J(mm6_l_turn(m, r));
            R(O_ANGLE + x) = R(0x11);
            if (--R(O_T0 + x) != 0u) { pc = 0x9CD8u; continue; }
            pc = 0x9CEDu;
            continue;
        case 0x9CED:
            YH(0x9CEDu, mm6_y_ea6a(m, r));
        case 0x9CF0:
            r->y = 0x2Eu;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x9CEDu; continue; }
            R(0x0458u + r->x) = 0x20u;
            R(O_T0 + r->x) = 0xC2u;
            r->a = 3u;
            r->y = R(0x8F);
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x3Cu;
            pc = 0x9CCCu;
            continue;
        case 0x9D12:                                  /* not a ROM resume: the hit's case */
            if (r->a == 0x14u) { return shield_dead(m, r); }
            /* fall through */
        case 0x9D19:
            R(O_HIT + r->x) = 0u;                     /* X 7 after a failed $E5AB */
            YH(0x9D1Eu, mm6_y_ea6a(m, r));
        case 0x9D21:
            if (R(O_HP + x) & 0x80u) { return shield_dead(m, r); }
            r->y = 0x3Fu;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x9D19u; continue; }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 0x36u;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            R(O_ANGLE + x) >>= 3;
            r->y = R(O_ANGLE + x);
            r->y = RD(0x9DA4u + r->y);
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Cu;
            /* fall through */
        case 0x9D50:
            YH(0x9D50u, mm6_y_ea6a(m, r));
        case 0x9D53:
            if (R(O_HP + x) & 0x80u) { return shield_dead(m, r); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9D50u; continue; }
            R(O_T0 + x) = 0x2Du;
            /* fall through */
        case 0x9D60:
            YH(0x9D60u, mm6_y_ea6a(m, r));
        case 0x9D63:
            if (R(O_HP + x) & 0x80u) { return shield_dead(m, r); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9D60u; continue; }
            r->y = R(O_ANGLE + x);
            r->y = RD(0x9DA6u + r->y);
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Cu;
            /* fall through */
        case 0x9D7A:
            YH(0x9D7Au, mm6_y_ea6a(m, r));
        case 0x9D7D:
            if (R(O_HP + x) & 0x80u) { return shield_dead(m, r); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9D7Au; continue; }
            R(O_T0 + x) = 0x3Cu;
            pc = 0x9CCCu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $3E (bank $29 $9DAE): the shield -- gone with its bearer
 * ($05B1); the $14 on it kills him ---------------------------------------------- */
static int shield_guard(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9DAE:
            J(mm6_l_init(m, r, 0x9DAEu));
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x9DB6:
            YH(0x9DB6u, mm6_y_ea6a(m, r));
        case 0x9DB9:
            r->y = R(O_T0 + x);
            r->a = R(O_HP + r->y);
            if (!(r->a & 0x80u)) {
                r->a = R(O_HIT + x);
                if (r->a != 0x14u) { pc = 0x9DB6u; continue; }
                R(O_HP + r->y) = 0xFFu;
            }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $3F (bank $29 $9DD6): the blade -- $39 frames; its hits go to
 * the bearer's energy ------------------------------------------------------------ */
static int blade(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9DD6:
            J(mm6_l_init(m, r, 0x9DD6u));
            R(O_FLAGS + x) = 1u;
            R(O_T1 + x) = 0x39u;
            /* fall through */
        case 0x9DE3:
            YH(0x9DE3u, mm6_y_ea6a(m, r));
        case 0x9DE6:
            r->y = R(O_T0 + x);
            r->a = R(O_HP + r->y);
            if (r->a & 0x80u) { DELETE(); }
            r->a = R(O_HIT + x);
            if (r->a != 0u) {
                R(0x00) = (uint8_t)(r->a & 0x0Fu);
                R(O_HP + r->y) = (uint8_t)(R(O_HP + r->y) - R(0x00));
                R(0xDC) = 0x35u;
                r->a = 0x35u;
            }
            if (--R(O_T1 + x) != 0u) { pc = 0x9DE3u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $6E (bank $29 $89D2): the roller -- falls to the floor, sits
 * $18 frames, then rolls at Mega Man ($E61A table 6) until it meets a wall
 * (the explosion $25) or falls off an edge (it lands, sits again); the $14
 * turns it back (table 7, harmless) till it meets a wall ------------------------ */

/* $298A97: the fall ($2A), moved; the wall probes ahead ($8B3E by the
 * angle, 7 and -7: a change snaps it back, $12), the floor and the ceiling
 * ($F6/$0A, $0F: behind the scenery on class 2; a floor stops the fall). */
static void roller_move(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(0x11) = 0u;
    R(0x00) = 0x2Au;
    J(mm6_l_fall(m, r));
    J(mm6_l_move(m, r));
    r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
    R(0x00) = RD(0x8B3Eu + r->y);
    R(0x01) = 7u;
    J(mm6_l_probe(m, r));
    R(0x12) = (uint8_t)(R(0x11) & 1u);
    r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
    R(0x00) = RD(0x8B3Eu + r->y);
    R(0x01) = 0xF9u;
    J(mm6_l_probe(m, r));
    r->a = (uint8_t)((R(0x11) & 1u) ^ R(0x12));
    if (r->a != 0u) {
        R(0x12) = r->a;
        J(mm6_snap_left(m));
        r->x = R(0x8F);
        J(mm6_l_move0(m, r));
    }
    R(0x11) = 0u;
    R(0x00) = 0xF6u;
    R(0x01) = 0x0Fu;
    J(mm6_l_probe(m, r));
    R(O_FLAGS + x) |= (uint8_t)((R(0x11) & 2u) << 4);
    R(0x07) = (uint8_t)(R(0x11) & 1u);
    R(0x11) = 0u;
    R(0x00) = 0x0Au;
    R(0x01) = 0x0Fu;
    J(mm6_l_probe(m, r));
    R(O_FLAGS + x) |= (uint8_t)((R(0x11) & 2u) << 4);
    r->a = (uint8_t)((R(0x11) & 1u) | R(0x07));
    if (r->a != 0u) {
        R(0x11) = r->a;
        R(O_T2 + x) = 0u;
        R(O_T3 + x) = 0u;
        J(mm6_snap_up(m));
        r->x = R(0x8F);
        J(mm6_l_move0(m, r));
    }
}

/* $298A5A: its frame end -- off the screen deleted; hit: the weapon's
 * effect ($EB72), the $14 on to $298A38 (-1), else the damage (below 0 the
 * explosion $25); the yield. */
static int roller_end(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    if (mm6_l_offscreen(m, r)) { DELETE(); }
    r->a = R(O_HIT + x);
    if (r->a == 0u) { return MM6_OBJ_YIELD; }
    { int e_; J(e_ = mm6_l_hit_effect(m, r)); if (e_ == 2) { return MM6_OBJ_YIELD; } }
    r->a = R(O_HIT + x);
    if (r->a == 0x14u) { return -1; }
    R(0x00) = (uint8_t)(r->a & 0x0Fu);
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { return MM6_OBJ_YIELD; }
    r->y = 0x25u;
    J(mm6_far(m, 0x8A8Au, r));
    DONE(r->a);
}

#define ROLLER_END(site) do { int k_; J(k_ = roller_end(m, r)); \
    if (k_ == -1) { pc = 0x8A38u; continue; } \
    if (k_ != MM6_OBJ_YIELD) { return k_; } YIELD(site); } while (0)

static int roller(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x89D2:
            J(mm6_l_init(m, r, 0x89D2u));
            R(0xDC) = 0x48u;
            R(O_T3 + x) = 1u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(roller_move(m, r));
            if (R(0x11) & 1u) { pc = 0x8A11u; continue; }
            /* fall through */
        case 0x89ED:
            ROLLER_END(0x89EDu);
        case 0x89F0:
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(roller_move(m, r));
            if (!(R(0x11) & 1u)) { pc = 0x89EDu; continue; }
            r->y = 0x30u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x18u;
            /* fall through */
        case 0x8A09:
            ROLLER_END(0x8A09u);
        case 0x8A0C:
            if (--R(O_T0 + x) != 0u) { pc = 0x8A09u; continue; }
            /* fall through */
        case 0x8A11:                                  /* (not a resume point) */
            r->y = 0x31u;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x8A19:
            ROLLER_END(0x8A19u);
        case 0x8A1C:
            r->y = 6u;
            J(mm6_speeds(m, x, 6u));
            J(roller_move(m, r));
            if (R(O_T3 + x) != 0u) { pc = 0x89EDu; continue; }
            if (!(R(0x12) & 1u)) { pc = 0x8A19u; continue; }
            /* fall through */
        case 0x8A2F:                                  /* (not a resume point) */
            r->y = 0x25u;
            J(mm6_far(m, 0x8A31u, r));
            DONE(r->a);
        case 0x8A38:                                  /* (not a resume point: the $14) */
            R(O_DMG + x) = 0u;
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(O_ANGLE + x) = (uint8_t)(R(0x11) ^ 8u);
            /* fall through */
        case 0x8A47:
            YH(0x8A47u, mm6_y_ea6a(m, r));
        case 0x8A4A:
            r->y = 7u;
            J(mm6_speeds(m, x, 7u));
            J(roller_move(m, r));
            if (R(0x12) & 1u) { pc = 0x8A2Fu; continue; }
            pc = 0x8A47u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $65 (bank $29 $85A3): the cannon -- sits a while ($8651 by the
 * random number), rises $20 frames, a shell ($2E) out, lowers, a ball ($68)
 * out at its angle, and again ---------------------------------------------------- */
static int cannon(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x85A3:
            J(mm6_l_init(m, r, 0x85A3u));
            J(mm6_chr(m, 0x38u, r->x));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x85AE:                                  /* (not a resume point) */
            r->y = 0x1Eu;
            J(mm6_l_anim(m, r));
            R(O_DMG + x) = 0x34u;
            R(0x08) = 0x4Eu;
            R(0x09) = 0x86u;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x8651u + r->y);
            /* fall through */
        case 0x85C9:
            YH(0x85C9u, mm6_y_e9d3(m, r));
        case 0x85CC:
            if (--R(O_T0 + x) != 0u) { pc = 0x85C9u; continue; }
            J(mm6_l_face(m, r));
            r->y = 0x1Fu;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x85DE:
            YH(0x85DEu, mm6_y_e9d3(m, r));
        case 0x85E1:
            if (--R(O_T0 + x) != 0u) { pc = 0x85DEu; continue; }
            R(O_T0 + x) = 0x18u;
            r->y = 0x2Eu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_T0 + r->x) = 0x20u;
                R(0x0458u + r->x) = 0x22u;
                r->y = R(0x8F);
                r->a = 0x23u;
                J(mm6_l_place(m, r, 0));
            }
            /* fall through */
        case 0x8603:
            YH(0x8603u, mm6_y_e9d3(m, r));
        case 0x8606:
            if (--R(O_T0 + x) != 0u) { pc = 0x8603u; continue; }
            R(O_DMG + x) = 0x14u;
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x8615:
            YH(0x8615u, mm6_y_e9d3(m, r));
        case 0x8618:
            if (--R(O_T0 + x) != 0u) { pc = 0x8615u; continue; }
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x8622:
            YH(0x8622u, mm6_y_e9d3(m, r));
        case 0x8625:
            if (--R(O_T0 + x) != 0u) { pc = 0x8622u; continue; }
            R(O_T0 + x) = 0x18u;
            r->y = 0x68u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 0x22u;
                J(mm6_l_place(m, r, 0));
            }
            /* fall through */
        case 0x8643:
            YH(0x8643u, mm6_y_e9d3(m, r));
        case 0x8646:
            if (--R(O_T0 + x) != 0u) { pc = 0x8643u; continue; }
            pc = 0x85AEu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $68 (bank $29 $865A): the cannon's ball -- table 0 at its
 * angle --------------------------------------------------------------------------- */
static int ball(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x865A:
            J(mm6_l_init(m, r, 0x865Au));
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x8661:
            YH(0x8661u, mm6_y_ea6a(m, r));
        case 0x8664:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x8661u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $67 (bank $29 $873B): the hopper -- crouches, walks at Mega
 * Man ($14 frames at a time) till a wall or no floor ahead ($880C), then
 * leaps ($FC.$71) and lands ------------------------------------------------------ */
static int hopper67(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x873B:
            J(mm6_l_init(m, r, 0x873Bu));
            /* fall through */
        case 0x873E:                                  /* (not a resume point) */
            r->y = 0x21u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 5u;
            /* fall through */
        case 0x8748:
            YH(0x8748u, mm6_y_e9d3(m, r));
        case 0x874B:
            if (--R(O_T0 + x) != 0u) { pc = 0x8748u; continue; }
            r->y = 0x25u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x18u;
            /* fall through */
        case 0x875A:
            YH(0x875Au, mm6_y_e9d3(m, r));
        case 0x875D:
            if (--R(O_T0 + x) != 0u) { pc = 0x875Au; continue; }
            r->y = 0x22u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8767:                                  /* (not a resume point) */
            J(mm6_l_face(m, r));
            R(O_T5 + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x8778:
            YH(0x8778u, mm6_y_e9d3(m, r));
        case 0x877B:
            R(0x08) = 0xFCu;
            R(0x09) = 0x87u;
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x12) & 1u)) {
                r->y = R(O_T5 + x);
                R(0x00) = RD(0x880Cu + r->y);
                R(0x01) = 0x19u;
                R(0x11) = 0u;
                J(mm6_l_probe(m, r));
                if (R(0x11) & 1u) {
                    if (--R(O_T0 + x) != 0u) { pc = 0x8778u; continue; }
                    pc = 0x8767u;
                    continue;
                }
            }
            r->y = 0x23u;
            J(mm6_l_anim(m, r));
            R(O_T2 + x) = 0x71u;
            R(O_T3 + x) = 0xFCu;
            /* fall through */
        case 0x87C3:
            YH(0x87C3u, mm6_y_e9d3(m, r));
        case 0x87C6:
            R(0x08) = 0xFCu;
            R(0x09) = 0x87u;
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u) || (R(O_T2 + x) & 1u)) { pc = 0x87C3u; continue; }
            R(0xDC) = 0x4Cu;
            r->y = 0x24u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x18u;
            /* fall through */
        case 0x87F1:
            YH(0x87F1u, mm6_y_e9d3(m, r));
        case 0x87F4:
            if (--R(O_T0 + x) != 0u) { pc = 0x87F1u; continue; }
            pc = 0x873Eu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $3C (bank $30 $9A57): the crawler -- along the ceiling (table 0,
 * behind the scenery) while there is ceiling ahead and Mega Man ahead, then
 * drops; walks at him (table 5, turned at walls) $A0 frames, $38 more, and
 * becomes the explosion $25 ------------------------------------------------------- */
static int crawler(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9A57:
            J(mm6_l_init(m, r, 0x9A57u));
            J(mm6_l_face(m, r));
            R(O_FLAGS + x) |= 0x80u;
            /* fall through */
        case 0x9A65:
            YIELD(0x9A65u);
        case 0x9A68:
            R(0x08) = 0x26u;
            R(0x09) = 0x9Bu;
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            R(0xEE) = 0xFFu;
            J(mm6_l_move_terrain(m, r));
            if (R(0x12) & 1u) { pc = 0x9AAAu; continue; }
            YH(0x9A82u, mm6_y_e9d3(m, r));
        case 0x9A85:
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(0x00) = RD(0x9B24u + r->y);
            R(0x01) = 0xF0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) != 0u) {
                r->y = 0u;
                J(mm6_l_side(m, r));
                if (R(0x11) == R(O_ANGLE + x)) { pc = 0x9A65u; continue; }
            }
            /* fall through */
        case 0x9AAA:                                  /* (not a resume point) */
            R(O_FLAGS + x) &= 0x7Fu;
            /* fall through */
        case 0x9AB2:
            YH(0x9AB2u, mm6_y_e9d3(m, r));
        case 0x9AB5:
            R(0x08) = 0x26u;
            R(0x09) = 0x9Bu;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u)) { pc = 0x9AB2u; continue; }
            R(O_T0 + x) = 0xA0u;
            /* fall through */
        case 0x9AD1:
            YH(0x9AD1u, mm6_y_e9d3(m, r));
        case 0x9AD4:
            R(O_T1 + x) = 0x1Eu;
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x9ADC:
            YH(0x9ADCu, mm6_y_e9d3(m, r));
        case 0x9ADF:
            R(0x08) = 0x26u;
            R(0x09) = 0x9Bu;
            r->y = 5u;
            J(mm6_l_speeds(m, r));
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) { J(mm6_l_about(m, r)); }
            if (--R(O_T0 + x) != 0u) {
                if (--R(O_T1 + x) == 0u) { pc = 0x9AD1u; continue; }
                pc = 0x9ADCu;
                continue;
            }
            R(O_T0 + x) = 0x38u;
            r->y = 0xAEu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9B0E:
            YH(0x9B0Eu, mm6_y_e9d3(m, r));
        case 0x9B11:
            if (--R(O_T0 + x) != 0u) { pc = 0x9B0Eu; continue; }
            r->y = 0x25u;
            J(mm6_far(m, 0x9B18u, r));
            r->a = 0x43u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $AE, $AF (bank $3B $9608, $9614): markers ($9623, as Plant's
 * types: their resumes theirs, mm6_enemies_plant.c) -- the floor's up and
 * down pushes (Mega Man's $388910/$388921) ------------------------------------------ */
static int marker(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    if (pc != 0x9608u && pc != 0x9614u) { return MM6_OBJ_NONE; }
    J(mm6_l_init(m, r, pc));
    R(O_T0 + x) = 0x18u;
    YIELD(0x9628u);
}

/* ==== Knight Man (bank $31 $8324; slot 8) ======================================= */

/* The slot's code from `pc` on (a JMP into another routine's). */
static int go_code(Mm6Machine *m, uint8_t x, Mm6Co *co, uint32_t pc)
{
    uint16_t nx = 0u;
    uint8_t a = 0u;
    int k = mm6_enemy_code(m, x, pc, &nx, &a);
    co->next = nx;
    m->obj_a = a;
    return k;
}

/* JSR $31997D at `site`: his hits; knocked back: $319B24 (on at $318363). */
#define BH(site) do { int k_; J(k_ = mm6_boss_hit(m, r)); \
        if (k_ == MM6_BOSS_KNOCK) { return go_code(m, x, co, 0x319B24u); } \
        if (k_ != MM6_OBJ_YIELD) { m->obj_a = 0xFFu; return k_; } YIELD(site); } while (0)

/* $31837B / $3184FD: |Mega Man's X - his| (SBC, then EOR/ADC #1 by N). */
static uint8_t km_dist(Mm6Machine *m)
{
    uint8_t a = (uint8_t)(R(0x0486) - R(0x048E));
    unsigned c = R(0x0486) >= R(0x048E);
    if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + c); }
    return a;
}

/* $319AC5: kept off the left wall ($20: $12 = 1). */
static void km_wall(Mm6Machine *m, Mm6Regs *r)
{
    r->a = R(0x048E);
    if (r->a >= 0x20u) { return; }
    R(0x12) = 1u;
    r->a = 0x20u;
    R(0x048E) = 0x20u;
}

/* $319C3C: $01:$00 halved. */
static void km_half(Mm6Machine *m)
{
    uint8_t c = (uint8_t)(R(0x01) & 1u);
    R(0x01) >>= 1;
    R(0x00) = (uint8_t)((R(0x00) >> 1) | (c << 7));
}

static int knight_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned s;
    int c;
    for (;;) {
        switch (pc) {
        case 0x8324:
            J(mm6_l_init(m, r, 0x8324u));
            R(0x05B9) = 0u;
            /* fall through */
        case 0x832C:                                  /* (not a resume point) the next move: $8596 */
            J(mm6_l_face(m, r));
            R(0x08) = 0x96u;
            R(0x09) = 0x85u;
            J(mm6_l_pick(m, r));
            R(0x08) = RD(0x8599u + r->y);
            R(0x09) = RD(0x859Cu + r->y);
            pc = (uint16_t)(R(0x08) | (R(0x09) << 8));   /* JMP ($0008) */
            continue;
        case 0x8347:                                  /* (not a resume point) stands $062C frames */
            R(0x063E) = 8u;
            r->y = 9u;
            J(mm6_l_anim(m, r));
            R(0x058B) = 0x34u;
            /* fall through */
        case 0x8356:
            BH(0x8356u);
        case 0x8359:
            J(mm6_l_face(m, r));
            if (--R(0x062C) != 0u) { pc = 0x8356u; continue; }
            pc = 0x832Cu;
            continue;
        case 0x8363:                                  /* knocked back ($319B6B): on */
            if (R(0x05B9) == 0u) { pc = 0x8347u; continue; }
            pc = 0x84C2u;
            continue;
        case 0x836B:                                  /* the leap: its height and run by $85A6, $859F */
            ++R(0x0641);
            BH(0x836Eu);
        case 0x8371:
            r->y = 0x0Fu;
            J(mm6_l_anim(m, r));
            R(0x063E) = 1u;
            R(0x062C) = km_dist(m);
            BH(0x838Bu);
        case 0x838E:
            R(0x08) = 0xA6u;
            R(0x09) = 0x85u;
            J(mm6_l_pick(m, r));
            R(0x02) = RD(0x85AEu + r->y);
            R(0x03) = RD(0x85B6u + r->y);
            R(0x05FE) = RD(0x85C6u + r->y);
            R(0x05E7) = RD(0x85BEu + r->y);
            R(0x08) = 0x9Fu;
            R(0x09) = 0x85u;
            J(mm6_l_pick(m, r));
            R(0x01) = R(0x062C);
            R(0x00) = 0u;
            if (r->y == 3u) {                         /* $319C41: 3/4 */
                J(km_half(m));
                R(0x05D1) = R(0x01);
                R(0x05BA) = R(0x00);
                J(km_half(m));
                s = (unsigned)R(0x00) + R(0x05BA);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x01) + R(0x05D1) + (s >> 8));
            } else if (r->y == 1u) {
                J(km_half(m));
            } else if (r->y == 2u) {                  /* $319C63: 2 * ($01:$00 / $0300) */
                R(0x05BA) = R(0x02);
                R(0x05D1) = R(0x03);
                R(0x02) = 0u;
                R(0x03) = 3u;
                J(mm6_l_divide(m, r));
                s = (unsigned)R(0x04) + R(0x04);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x05) + R(0x05) + (s >> 8));
                R(0x02) = R(0x05BA);
                R(0x03) = R(0x05D1);
            }
            J(mm6_l_divide(m, r));
            if (R(0x03D6) != 4u) {
                R(0x05) ^= 0xFFu;
                R(0x04) ^= 0xFFu;
                if (++R(0x04) == 0u) { ++R(0x05); }
            }
            R(0x062C) = R(0x05);
            R(0x0615) = R(0x04);
            /* fall through */
        case 0x8407:
            BH(0x8407u);
        case 0x840A:
            if (R(O_HIT + x) != 0x14u) {
                R(0xED) = R(0x062C);
                R(0xEB) = R(0x0615);
                R(0x08) = 0x02u;
                R(0x09) = 0x9Cu;
                J(mm6_l_fall_terrain(m, r, 0x2Au));
                J(km_wall(m, r));
                if (!(R(0x12) & 1u)) { goto landed; }
            }
            J(mm6_l_about(m, r));                     /* $31842F: turned, the run negated */
            R(0x062C) ^= 0xFFu;
            R(0x0615) ^= 0xFFu;
            if (++R(0x0615) == 0u) { ++R(0x062C); }
        landed:
            if (!(R(0x11) & 1u)) { pc = 0x8407u; continue; }
            R(0xDC) = 0x4Cu;
            R(0x062C) = 0x1Eu;
            R(0x0641) = 0u;
            pc = 0x8347u;
            continue;
        case 0x8461:                                  /* the mace ($96) out at Mega Man */
            BH(0x8461u);
        case 0x8464:
            R(0x063E) = 8u;
            R(0x0615) = (uint8_t)(R(0x0486) & 0xFEu);
            R(0x062C) = (uint8_t)(R(0x04CB) & 0xFEu);
            R(0x048E) &= 0xFEu;
            R(0x04D3) &= 0xFEu;
            r->y = 0x0Bu;
            J(mm6_l_anim(m, r));
            R(0x05FE) = 0x12u;
            /* fall through */
        case 0x8493:
            BH(0x8493u);
        case 0x8496:
            if (--R(0x05FE) != 0u) { pc = 0x8493u; continue; }
            R(0x058B) = 0xF4u;
            r->y = 0x96u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x84D4u; continue; }
            ++R(0x05B9);
            R(0x060Du + r->x) = R(0x0615);
            R(0x0624u + r->x) = R(0x062C);
            r->y = R(0x8F);
            r->a = 0x21u;
            J(mm6_l_place(m, r, 0));
            R(0x05FF) = 0u;
            /* fall through */
        case 0x84C2:                                  /* (the resume is $84CA) till it is back */
            R(0x063E) = 8u;
            BH(0x84C7u);
        case 0x84CA:
            if (R(0x05FF) == 0u) { pc = 0x84C2u; continue; }
            R(0x05B9) = 0u;
            /* fall through */
        case 0x84D4:                                  /* (not a resume point) */
            r->x = x = R(0x8F);
            r->y = 0x0Du;
            J(mm6_l_anim(m, r));
            R(O_T5 + x) = 0x14u;
            /* fall through */
        case 0x84E0:
            BH(0x84E0u);
        case 0x84E3:
            if (--R(O_T5 + x) != 0u) { pc = 0x84E0u; continue; }
            R(0x062C) = 0x3Cu;
            pc = 0x8347u;
            continue;
        case 0x84F0:                                  /* the run at Mega Man */
            BH(0x84F0u);
        case 0x84F3:
            r->y = 0x0Au;
            J(mm6_l_anim(m, r));
            R(0x063E) = 5u;
            R(0x062C) = km_dist(m);
            R(0x08) = 0xA3u;
            R(0x09) = 0x85u;
            J(mm6_l_pick(m, r));
            R(0x00) = 0u;
            R(0x02) = 0x80u;
            R(0x03) = 1u;                             /* (A 1: $318542, whatever the pick) */
            {
                uint8_t c1 = (uint8_t)(R(0x062C) & 1u);
                R(0x062C) >>= 1;
                R(0x00) = (uint8_t)((R(0x00) >> 1) | (c1 << 7));
                R(0x01) = R(0x062C);
                R(0x0615) = R(0x00);
                c1 = (uint8_t)(R(0x01) & 1u);
                R(0x01) >>= 1;
                R(0x0615) = (uint8_t)((R(0x0615) >> 1) | (c1 << 7));
                s = (unsigned)R(0x0615) + R(0x00);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x062C) + R(0x01) + (s >> 8));
            }
            J(mm6_l_divide(m, r));
            R(0x062C) = R(0x05);
            /* fall through */
        case 0x856D:
            BH(0x856Du);
        case 0x8570:
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x02u;
            R(0x09) = 0x9Cu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) { J(mm6_l_about(m, r)); }
            if (--R(0x062C) != 0u) { pc = 0x856Du; continue; }
            R(0x062C) = 0x1Eu;
            pc = 0x8347u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- his mace (type $96: bank $31 $85D4): out to where Mega Man stood
 * ($060D/$0624; speeds 4 on the longer axis), $14 frames there, back to his
 * hand ($8706 by his angle); $05FF + 1 when back (or he is dead) ------------------ */

/* $318646-$31867E / $3186CD-$3186FB: slot 0 at ($060D, $0624) for $EDA8. */
static void mace_near(Mm6Machine *m, Mm6Regs *r, uint8_t dx, uint8_t dy)
{
    uint8_t x = r->x;
    R(O_T0 + x) = R(0x0486);
    R(O_T1 + x) = R(0x04CB);
    R(0x0486) = R(0x060Du + x);
    R(0x04CB) = R(0x0624u + x);
    R(0x00) = dx;
    R(0x01) = dy;
    r->y = 0u;
    J(mm6_l_near(m, r));
    R(0x0486) = R(O_T0 + x);
    R(0x04CB) = R(O_T1 + x);
    r->a = R(0x11);
}

static int mace(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0x85D4:
            J(mm6_l_init(m, r, 0x85D4u));
            R(0x08) = R(0x060Du + x);
            R(0x09) = R(0x046F);
            R(0x0A) = R(0x0624u + x);
            J(mm6_l_aim_at(m, r));
            R(O_ANGLE + x) = R(0x11);
            a = (uint8_t)(R(0x060Du + x) - R(O_X + x));
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
            R(O_T0 + x) = a;
            a = (uint8_t)(R(0x0624u + x) - R(O_Y + x));
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
            R(O_T1 + x) = a;
            if (R(O_T0 + x) >= R(O_T1 + x)) { R(O_T2 + x) = 4u; }
            else { R(O_T3 + x) = 4u; }
            /* fall through */
        case 0x862A:
            YH(0x862Au, mm6_y_ea6a(m, r));
        case 0x862D:
            if (R(0x03ED) & 0x80u) { pc = 0x8700u; continue; }
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            J(km_wall(m, r));
            if (R(0x11) & 1u) { pc = 0x8695u; continue; }
            J(mace_near(m, r, R(O_T2 + x), R(O_T3 + x)));
            if (R(0x11) == 0u) { pc = 0x862Au; continue; }
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x8688:
            YH(0x8688u, mm6_y_ea6a(m, r));
        case 0x868B:
            if (R(0x03ED) & 0x80u) { pc = 0x8700u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x8688u; continue; }
            /* fall through */
        case 0x8695:
            YH(0x8695u, mm6_y_ea6a(m, r));
        case 0x8698:
            if (R(0x03ED) & 0x80u) { pc = 0x8700u; continue; }
            r->y = (uint8_t)(R(0x03D6) >> 3);
            a = (uint8_t)(R(0x048E) + RD(0x8706u + r->y));
            R(0x060Du + x) = a;
            R(0x08) = a;
            R(0x09) = R(0x0477);
            a = (uint8_t)(R(0x04D3) + 6u);
            R(0x0A) = a;
            R(0x0624u + x) = a;
            J(mm6_l_aim_at(m, r));
            R(O_ANGLE + x) = R(0x11);
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            J(mace_near(m, r, 8u, 8u));
            if (R(0x11) == 0u) { pc = 0x8695u; continue; }
            /* fall through */
        case 0x8700:                                  /* (not a resume point) */
            ++R(0x05FF);
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_knight_code[] = {
    { 0x31, 0x8324, 0x8595, knight_man },
    { 0x31, 0x85D4, 0x8705, mace },
    { 0x3B, 0x9608, 0x9614, marker },
    { 0x30, 0x9A57, 0x9B23, crawler },
    { 0x29, 0x873B, 0x87FB, hopper67 },
    { 0x29, 0x85A3, 0x864D, cannon },
    { 0x29, 0x865A, 0x866B, ball },
    { 0x29, 0x89D2, 0x8B3D, roller },
    { 0x29, 0x9CB4, 0x9DA3, shield },
    { 0x29, 0x9DAE, 0x9DCF, shield_guard },
    { 0x29, 0x9DD6, 0x9E0B, blade },
};
const unsigned mm6_knight_ncode = sizeof mm6_knight_code / sizeof mm6_knight_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
/* $398416: the checkpoint at screen A (when $57 is it). */
static void checkpoint(Mm6Machine *m, Mm6Regs *r, uint8_t scr)
{
    r->a = scr;
    if (R(0x57) == scr) {
        R(0x0684) = scr;
        R(0x0685) = R(0x064F);
        R(0x0686) = R(0x069E);
        r->a = R(0x069E);
    }
}

int mm6_knight_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x8833:                                      /* $398833: the first screen -- its palette thread ($C5C7 entry $0B), the split's first set up */
        R(0x060Du + r->x) = 0u;
        if (R(0xF4) == 0u) {
            R(0x069C) = 0u;
            R(0x05F5) = 0u;
            R(0x05C7) = 0u;
            R(0x05DE) = 4u;
            R(0x0677) = 0x11u;
            R(0x0672) = 0xB0u;
            R(0xF4) = 1u;
        }
        /* fall through */
    case 0x885C:                                      /* $39885C: its palette thread again */
        r->x = 0x0Bu;
        J(mm6_thread_create(m, 0x0Bu));
        r->y = RD(0xC632u + 0x0Bu);
        r->a = RD(0xC683u + 0x0Bu);
        return 0;
    case 0x888A:                                      /* $39888A: CHR sets $9F-$A1 in turn every 4th frame; */
        if ((R(0xF3) & 3u) == 0u) {                   /* on screen $0A the palette thread stopped, palette $78 */
            J(mm6_chr(m, (uint8_t)(R(0x060Du + r->x) + 0x9Fu), r->x));
            if (++R(0x060Du + r->x) == 3u) { R(0x060Du + r->x) = 0u; }
        }
        r->a = R(0x57);
        if (r->a == 0x0Au) {
            r->y = 2u;
            mm6_thread_kill(m, 2u);
            R(0x069E) = 0x78u;
            J(mm6_palette(m, 0x78u, r->x, r->y));
        }
        return 0;
    case 0x8964:                                      /* $398964: palette $78 kept; the checkpoint at screen $0B */
        R(0x069E) = 0x78u;
        checkpoint(m, r, 0x0Bu);
        return 0;
    case 0x88C2:                                      /* $3988C2: palette $7B, kept */
        R(0x069E) = 0x7Bu;
        J(mm6_palette(m, 0x7Bu, r->x, r->y));
        return 0;
    case 0x8879:                                      /* $398879: the checkpoint at screen $0E */
        checkpoint(m, r, 0x0Eu);
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_knight_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    (void)m; (void)x; (void)pc; (void)next;
    return -1;
}
