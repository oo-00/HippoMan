/* mm6_enemies_flame.c -- Flame Man's stage ($51 = 3; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

static int none(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)m; (void)x; (void)pc; (void)co; (void)r;
    return MM6_OBJ_NONE;
}

/* ---- type $44 (bank $3B $99FC): a marker -- 30 frames behind the scenery,
 * then gone --------------------------------------------------------------------- */
static int marker44(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x99FC:
            J(mm6_l_init(m, r, 0x99FCu));
            R(O_T0 + x) = 0x1Eu;
            R(O_FLAGS + x) = 0x60u;
            /* fall through */
        case 0x9A09:
            YIELD(0x9A09u);
        case 0x9A0C:
            if (--R(O_T0 + x) != 0u) { pc = 0x9A09u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $18 (bank $30 $8611): the turret -- waits for Mega Man within
 * $50, then opens, fires three shots ($14) and closes ------------------------ */

/* $308681: three shots ($14) at offset $060D, their angles from $86E5/7/9
 * by its angle / 8. */
static void turret_fire(Mm6Machine *m, Mm6Regs *r)
{
    static const uint16_t tab[3] = { 0x86E5u, 0x86E7u, 0x86E9u };
    uint8_t x = r->x, y;
    int i, c;
    R(O_ANGLE + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
    for (i = 0; i < 3; ++i) {
        r->y = 0x14u;
        J(c = mm6_l_new(m, r));
        if (c) { return; }
        x = r->x;
        R(O_T1 + x) = 6u;
        r->y = y = R(0x8F);
        r->a = R(O_T4 + y);
        J(mm6_l_place(m, r, 1));
        r->y = y = R(O_ANGLE + y);
        r->a = RD(tab[i] + y);
        R(O_ANGLE + x) = r->a;
    }
}

static int turret(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8611:
            J(mm6_l_init(m, r, 0x8611u));
            R(O_T4 + x) = 0x0Fu;
            /* fall through */
        case 0x8619:
            J(mm6_l_face(m, r));
            YH(0x861Cu, mm6_y_ea95(m, r));
        case 0x861F:
            R(0x00) = 0x50u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x8619u; continue; }
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x8633:
            YH(0x8633u, mm6_y_ea95(m, r));
        case 0x8636:
            if (--R(O_T0 + x) != 0u) { pc = 0x8633u; continue; }
            r->y = 0xA2u;
            J(mm6_l_anim(m, r));
            R(O_DMG + x) = 0x13u;
            R(O_T0 + x) = 0x0Eu;
            /* fall through */
        case 0x864A:
            YH(0x864Au, mm6_y_e9d3(m, r));
        case 0x864D:
            if (--R(O_T0 + x) != 0u) { pc = 0x864Au; continue; }
            YH(0x8652u, mm6_y_e9d3(m, r));
        case 0x8655:
            J(turret_fire(m, r));
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x865F:
            YH(0x865Fu, mm6_y_e9d3(m, r));
        case 0x8662:
            if (--R(O_T0 + x) != 0u) { pc = 0x865Fu; continue; }
            R(O_DMG + x) = 0x63u;
            r->y = 0xA3u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x50u;
            /* fall through */
        case 0x8676:
            YH(0x8676u, mm6_y_ea95(m, r));
        case 0x8679:
            if (--R(O_T0 + x) != 0u) { pc = 0x8676u; continue; }
            pc = 0x8619u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- $3EDDF8: the oil a drop landed in -- block $13 marked broken ($0340
 * by $DB94), its two tile rows drawn (at the camera + 4, the drop's row and
 * the row + 8; $D8AB, $D900, $D1FB, a frame each), the oil's palette cycle
 * (thread 2, $C5C7 entry 4) started again --------------------------------------- */
static void oil_block(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s;
    int k;
    R(0x80) = R(0x13);
    r->y = (uint8_t)(R(0x80) & 7u);                   /* $DB94 */
    R(0x00) = RD(0xDFB1u + r->y);
    r->y = (uint8_t)(R(0x80) >> 3);
    r->a = (uint8_t)(R(0x0340u + r->y) | R(0x00));
    R(0x0340u + r->y) = r->a;
    for (k = 0; k < 2; ++k) {
        s = (unsigned)R(0x56) + 4u;
        R(0x4D) = (uint8_t)s;
        R(0x4F) = (uint8_t)(R(0x57) + (s >> 8));
        if (k == 0) {
            R(0x4E) = (uint8_t)(R(O_Y + r->x) & 0xF0u);
        } else {
            r->x = R(0x8F);
            R(0x4E) = (uint8_t)((R(O_Y + r->x) & 0xF0u) | 8u);
        }
        R(0x50) = R(0x59);
        if (k == 0) {
            r->x = 4u;
            J(mm6_thread_create(m, 4u));
            r->y = RD(0xC632u + 4u);
            r->a = RD(0xC683u + 4u);
        }
        J(mm6_nt_addr(m));
        J(mm6_map_ptr(m));
        J(mm6_row_build(m, r));
        R(0xFB) = 1u;
        J(mm6_wait1(m));
    }
}

/* ---- type $2C (bank $30 $93AE): the dripper -- drifts ($2A frames a leg,
 * turned when hit), then by $9446's odds drips a drop ($30) or drifts on ---- */
static int dripper(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x93AE:
            J(mm6_l_init(m, r, 0x93AEu));
            J(mm6_chr(m, 0x16u, r->x));
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(O_ANGLE + x) = R(0x11);
            R(O_T2 + x) = 2u;
            R(O_T3 + x) = 0u;
            /* fall through */
        case 0x93C8:
            r->y = 0x8Au;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x2Au;
            /* fall through */
        case 0x93D2:
            r->a = 2u;
            YH(0x93D4u, mm6_y_eab3(m, r));
        case 0x93D7:
            if (R(O_HIT + x) != 0u) {
                r->y = 0u;
                J(mm6_l_turn(m, r));
            }
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x93D2u; continue; }
            R(0x08) = 0x46u;
            R(0x09) = 0x94u;
            J(mm6_l_pick(m, r));
            if (r->y == R(O_T2 + x)) {
                if (R(O_T3 + x) >= 2u) {
                    r->y = (uint8_t)((r->y + 1u) & 1u);
                    R(O_T2 + x) = r->y;
                    R(O_T3 + x) = 0u;
                }
            } else {
                R(O_T2 + x) = r->y;
                R(O_T3 + x) = 0u;
            }
            ++R(O_T3 + x);
            R(0x00) = RD(0x9448u + r->y);
            R(0x01) = RD(0x944Au + r->y);
            r->a = R(0x01);
            if (r->y != 0u) { pc = 0x93C8u; continue; }
            r->y = 0x8Bu;                             /* $941F */
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Cu;
            /* fall through */
        case 0x9429:
            r->a = 2u;
            YH(0x942Bu, mm6_y_eab3(m, r));
        case 0x942E:
            if (--R(O_T0 + x) != 0u) { pc = 0x9429u; continue; }
            r->y = 0x30u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 0u;
                J(mm6_l_place(m, r, 2));
            }
            r->x = x = R(0x8F);
            pc = 0x93C8u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $30 (bank $30 $9455): the drop -- (from the list: gone when
 * spawned in the oil) falls; into the oil ($11 = 2) it becomes the oil
 * ($DDF8); on the floor it splashes ($83, $84, $C3) and is gone ------------- */
static int drop30(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9455:
            J(mm6_l_init(m, r, 0x9455u));
            if (R(O_LIST + x) & 0x80u) {
                R(0x00) = 0u;
                R(0x11) = 0u;
                R(0x01) = 0u;
                J(mm6_l_probe(m, r));
                if (R(0x11) & 1u) { DELETE(); }
                R(0xDC) = 0x45u;
            }
            R(O_ANGLE + x) = 8u;
            R(O_T5 + x) = 0u;
            R(O_T4 + x) = 0u;
            /* fall through */
        case 0x9481:
            YH(0x9481u, mm6_y_e9d3(m, r));
        case 0x9484:
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            R(0x00) = 0u;
            R(0x11) = 0u;
            R(0x01) = 4u;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a == 2u) {
                R(O_Y + x) = (uint8_t)(R(O_Y + x) + 5u);
                r->x = x;
                J(oil_block(m, r));
                DELETE();
            }
            if (r->a == 0x0Fu) {
                R(O_FLAGS + x) |= 0x20u;
                r->a = R(O_FLAGS + x);
                pc = 0x9481u;
                continue;
            }
            if (!(r->a & 1u)) { pc = 0x9481u; continue; }
            R(0x08) = 0x19u;
            R(0x09) = 0x95u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            R(O_Y + x) = (uint8_t)(R(O_Y + x) - 4u);
            r->y = 0x83u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x94DB:
            YH(0x94DBu, mm6_y_e9d3(m, r));
        case 0x94DE:
            if (--R(O_T0 + x) != 0u) { pc = 0x94DBu; continue; }
            r->y = 0x84u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x94ED:
            YH(0x94EDu, mm6_y_e9d3(m, r));
        case 0x94F0:
            if (--R(O_T0 + x) != 0u) { pc = 0x94EDu; continue; }
            r->y = 0xC3u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x94FF:
            YH(0x94FFu, mm6_y_e9d3(m, r));
        case 0x9502:
            if (--R(O_T0 + x) != 0u) { pc = 0x94FFu; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $C9 / $C0 (bank $29 $940C / $941D): the wall cannon -- facing
 * right (angle $0C) or left (4, mirrored); its palette by the stage; it aims
 * at Mega Man a while ($94CC by the odds) when he is on its side, then fires
 * a shot ($14) at the angle -------------------------------------------------- */
static int cannon(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x940C:
            J(mm6_l_init(m, r, 0x940Cu));
            R(O_ANGLE + x) = 0x0Cu;
            pc = 0x942Au;
            continue;
        case 0x941D:
            J(mm6_l_init(m, r, 0x941Du));
            R(O_ANGLE + x) = 4u;
            R(O_FLAGS + x) = 0x40u;
            /* fall through */
        case 0x942A:
            r->a = R(0x51);
            if (r->a == 3u) {
                J(mm6_palette(m, 0x92u, r->x, r->y));
            } else if (r->a == 0x0Bu) {
                J(mm6_palette(m, 0x2Eu, r->x, r->y));
            }
            /* fall through */
        case 0x9441:
            YH(0x9441u, mm6_y_e9d3(m, r));
        case 0x9444:
            R(0x08) = 0xCAu;
            R(0x09) = 0x94u;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x94CCu + r->y);
            /* fall through */
        case 0x9455:
            YH(0x9455u, mm6_y_e9d3(m, r));
        case 0x9458:
            r->y = 0u;
            J(mm6_l_aim(m, r));
            if ((R(0x11) & 7u) == 0u) { pc = 0x9441u; continue; }
            r->y = R(0x11);
            R(O_T1 + x) = RD(0x94FEu + r->y);
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != R(O_ANGLE + x)) { pc = 0x9441u; continue; }
            r->y = RD(0x94CEu + R(O_T1 + x));
            J(mm6_l_anim(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x9455u; continue; }
            YH(0x9484u, mm6_y_e9d3(m, r));
        case 0x9487:
            r->y = RD(0x94DEu + R(O_T1 + x));
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Cu;
            /* fall through */
        case 0x9496:
            YH(0x9496u, mm6_y_e9d3(m, r));
        case 0x9499:
            if (--R(O_T0 + x) != 0u) { pc = 0x9496u; continue; }
            r->y = 0x14u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                uint8_t n = r->x;
                R(O_T1 + n) = 6u;
                r->y = R(0x8F);
                r->a = R(O_T1 + r->y);
                R(O_ANGLE + n) = r->a;
                r->y = r->a;
                r->a = RD(0x94EEu + r->y);
                r->y = R(0x8F);
                J(mm6_l_place(m, r, 0));
            }
            r->x = x = R(0x8F);
            r->y = RD(0x94CEu + R(O_T1 + x));
            J(mm6_l_anim(m, r));
            pc = 0x9441u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $48 (bank $30 $9BA2): a puff -- harmless, ten frames ----------- */
static int puff(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9BA2:
            R(O_DMG + x) = 0u;
            r->y = 9u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Au;
            /* fall through */
        case 0x9BB1:
            J(r->a = (uint8_t)mm6_l_offscreen(m, r));
            if (r->a) { DELETE(); }
            YIELD(0x9BB6u);
        case 0x9BB9:
            if (--R(O_T0 + x) != 0u) { pc = 0x9BB1u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $2A (bank $30 $8ED6): the oil thrower -- waits ($8F32 by the
 * odds) facing Mega Man, throws a blob ($2F), waits for it to be gone ------ */
static int thrower(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8ED6:
            J(mm6_l_init(m, r, 0x8ED6u));
            /* fall through */
        case 0x8ED9:
            r->a = 2u;
            YH(0x8EDBu, mm6_y_eab3(m, r));
        case 0x8EDE:
            r->y = 0x80u;
            J(mm6_l_anim(m, r));
            R(0x08) = 0x2Fu;
            R(0x09) = 0x8Fu;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x8F32u + r->y);
            /* fall through */
        case 0x8EF4:
            r->a = 2u;
            YH(0x8EF6u, mm6_y_eab3(m, r));
        case 0x8EF9:
            J(mm6_l_face(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8EF4u; continue; }
            r->y = 0x81u;
            J(mm6_l_anim(m, r));
            r->y = 0x2Fu;
            J(c = mm6_l_new(m, r));
            if (c) { r->x = x; pc = 0x8ED9u; continue; }
            r->y = R(0x8F);
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            R(O_T0 + r->y) = r->x;
            r->a = 0x0Du;
            J(mm6_l_place(m, r, 2));
            /* fall through */
        case 0x8F1E:
            r->a = 2u;
            YH(0x8F20u, mm6_y_eab3(m, r));
        case 0x8F23:
            r->y = R(O_T0 + x);
            r->a = R(O_TYPE + r->y);
            if (r->a != 0u) { pc = 0x8F1Eu; continue; }
            pc = 0x8ED9u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $2F (bank $30 $8F3B): the thrown blob -- arcs ($8FE5/$8FE7 by
 * the odds, mirrored unless its angle is 4); into the oil it becomes the oil
 * ($DDF8), on the floor a puff ($48) ------------------------------------------- */
static int blob(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8F3B:
            J(mm6_l_init(m, r, 0x8F3Bu));
            R(0xDC) = 0x45u;
            R(0x08) = 0xE3u;
            R(0x09) = 0x8Fu;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x8FE7u + r->y);
            R(O_T1 + x) = RD(0x8FE5u + r->y);
            R(O_T5 + x) = 0xFDu;
            R(O_T4 + x) = 0u;
            if (R(O_ANGLE + x) != 4u) {
                R(O_T1 + x) ^= 0xFFu;
                R(O_T0 + x) ^= 0xFFu;
                if (++R(O_T0 + x) == 0u) { ++R(O_T1 + x); }
            }
            /* fall through */
        case 0x8F82:
            R(O_ANGLE + x) = 8u;
            YH(0x8F87u, mm6_y_ea7c(m, r));
        case 0x8F8A:
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            R(0xEB) = R(O_T0 + x);
            R(0xED) = R(O_T1 + x);
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a == 2u) {
                r->x = R(0x8F);
                J(oil_block(m, r));
                DELETE();
            }
            if (r->a == 0x0Fu) {
                R(O_T2 + x) = 0x20u;
                pc = 0x8F82u;
                continue;
            }
            if (!(r->a & 1u)) { pc = 0x8F82u; continue; }
            R(0xDC) = 0x35u;
            r->y = 0x48u;
            mm6_far(m, 0x8FCCu, r);                   /* (JSR $CB28 at $308FCC: far $41) */
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $2B (bank $30 $8FEF): the Pooker -- blows a bubble ($2E) now and
 * then; shot (Mega Buster's $14, or $13 without an adaptor) it jumps; into
 * the oil it floats, a platform: stood on ($056C $20) it bobs him, and
 * carries him across the oil -------------------------------------------------- */

/* $3092E3 (a JSR'd yield): a shot's hit -- it hurts ($70), $05C8 up, its
 * angle 0 (Mega Man to its left) or 1; the hit cleared; off the screen gone,
 * else $E468. */
static int pk_yield(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    r->a = R(O_HIT + x);
    if (r->a != 0u && (r->a == 0x14u || (r->a == 0x13u && R(0x9B) == 0u))) {
        R(O_DMG + x) = 0x70u;
        R(O_HIT + x) = 0u;
        ++R(O_T1 + x);
        r->y = 0u;
        J(mm6_l_side(m, r));
        r->y = R(0x11);
        r->a = r->y == 0x0Cu ? 0u : 1u;
        R(O_ANGLE + x) = r->a;
    }
    R(O_HIT + x) = 0u;
    J(r->a = (uint8_t)mm6_l_offscreen(m, r));
    if (r->a) {
        R(O_HIT + x) = 0u;
        m->obj_a = 0xFFu;
        return MM6_OBJ_DELETE;
    }
    return MM6_OBJ_YIELD;
}

/* $309231 ($05DF 5 up: it and Mega Man a half pixel down) / $309265 (1-4:
 * up); its angle kept. */
static void pk_bob(Mm6Machine *m, Mm6Regs *r, int up_only)
{
    uint8_t x = r->x;
    R(0x03) = R(O_ANGLE + x);
    r->a = R(O_T2 + x);
    if (r->a != 0u) {
        int down = !up_only && r->a >= 5u;
        R(O_ANGLE + x) = down ? 8u : 0u;
        r->y = 1u;
        J(mm6_l_speed_move(m, r));
        --R(O_T2 + x);
        R(0xED) = 0u;
        R(0xEB) = 0u;
        R(0xEE) = down ? 0u : 0xFFu;
        R(0xEC) = 0x80u;
        r->x = 0u;
        J(mm6_l_move(m, r));
    }
    r->x = x = R(0x8F);
    r->a = R(0x03);
    R(O_ANGLE + x) = r->a;
}

/* $309297: stood on, Mega Man rocked with it ($0624 bit 0 by $060D, 16
 * frames a half; its box $1D or $17). */
static void pk_rock(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    unsigned s;
    if (R(O_T5 + x) & 1u) {
        if (R(O_T5 + x) & 0x80u) {
            s = (unsigned)R(0x04E2) + 0x80u;
            R(0x04E2) = (uint8_t)s;
            R(0x04CB) = (uint8_t)(R(0x04CB) + 1u + (s >> 8));
            R(O_T5 + x) = 0x81u;
        }
        R(O_BOX + x) = 0x1Du;
    } else {
        R(O_BOX + x) = 0x17u;
        R(O_T5 + x) = 0u;
        ++R(0x04CB);
    }
    if (--R(O_T4 + x) == 0u) {
        R(O_T5 + x) ^= 1u;
        R(O_T4 + x) = 0x10u;
    }
    r->a = R(O_T4 + x);
}

#define PK(site) YH(site, pk_yield(m, r))

/* In the oil: $ED.$EB, $EE.$EC = 0, -1 (up a pixel) from $E4D1. */
static void pk_up(Mm6Machine *m, Mm6Regs *r)
{
    R(0xED) = 0u;
    R(0xEB) = 0u;
    R(0xEC) = 0u;
    R(0xEE) = 0xFFu;
    r->x = R(0x8F);
    J(mm6_l_move(m, r));
}

static void pk_probe0(Mm6Machine *m, Mm6Regs *r)
{
    R(0x00) = 0u;
    R(0x01) = 0u;
    R(0x11) = 0u;
    J(mm6_l_probe(m, r));
}

static int pooker(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8FEF:
            J(mm6_l_init(m, r, 0x8FEFu));
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x8FF7:
            r->y = 0x90u;
            J(mm6_l_anim(m, r));
            R(0x08) = 0x28u;
            R(0x09) = 0x93u;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x932Au + r->y);
            /* fall through */
        case 0x900D:
            J(mm6_l_face(m, r));
            PK(0x9010u);
        case 0x9013:
            if (R(O_T1 + x) != 0u) { pc = 0x9051u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x900Du; continue; }
            r->y = 0x91u;
            J(mm6_l_anim(m, r));
            r->y = 0x2Eu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_T0 + r->x) = 0x97u;
                r->y = R(0x8F);
                r->a = 8u;
                J(mm6_l_place(m, r, 2));
                r->y = R(0x8F);
                R(O_T0 + r->y) = r->x;
                r->x = R(0x8F);
            }
            /* fall through */
        case 0x903D:
            PK(0x903Du);
        case 0x9040:
            if (R(O_T1 + x) != 0u) { pc = 0x9051u; continue; }
            r->y = R(O_T0 + x);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x903Du; continue; }
            pc = 0x8FF7u;
            continue;
        case 0x9051:
            r->y = 0x92u;
            J(mm6_l_anim(m, r));
            R(O_T2 + x) = 0x80u;
            R(O_T3 + x) = 0xFCu;
            R(O_BOX + x) = 0x1Eu;
            /* fall through */
        case 0x9065:
            PK(0x9065u);
        case 0x9068:
            r->y = R(O_ANGLE + x);
            R(0xED) = RD(0x922Du + r->y);
            R(0xEB) = RD(0x922Fu + r->y);
            R(0x08) = 0x1Bu;
            R(0x09) = 0x92u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x12) & 1u)) {
                r->a = R(0x11);
                if (r->a == 2u || r->a == 0x0Fu) {
                    r->y = 0x93u;                     /* $90A2: into the oil */
                    J(mm6_l_anim(m, r));
                    R(O_T0 + x) = 0x14u;
                    pc = 0x90ACu;
                    continue;
                }
                if (!(r->a & 1u)) { pc = 0x9065u; continue; }
            }
            R(0xDC) = 0x35u;                          /* $9095: burst */
            r->y = 0x25u;
            mm6_far(m, 0x909Bu, r);
            DONE(r->a);
        case 0x90AC:
            PK(0x90ACu);
        case 0x90AF:
            J(pk_probe0(m, r));
            if (R(0x11) == 2u) { J(pk_up(m, r)); }
            if (--R(O_T0 + x) != 0u) { pc = 0x90ACu; continue; }
            r->y = 0x94u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x90D9:
            PK(0x90D9u);
        case 0x90DC:
            if (R(O_HIT + x) != 0u) { pc = 0x90D9u; continue; }
            R(O_DMG + x) = 0x50u;
            R(O_T2 + x) = 0u;
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x90EE:
            PK(0x90EEu);
        case 0x90F1:
            J(pk_bob(m, r, 1));
            r->y = 0u;
            R(0x08) = 0u;
            if (R(O_T2 + x) != 0u) { pc = 0x90EEu; continue; }
            if (R(O_HIT + x) == 0x20u) {
                r->y = 0x95u;                         /* $9127: stood on */
                J(mm6_l_anim(m, r));
                r->y = (uint8_t)((R(0x03CE) & 3u) >> 1);
                R(O_ANGLE + x) = RD(0x9219u + r->y);
                R(O_T0 + x) = 0x80u;
                R(O_T1 + x) = 1u;
                R(O_T2 + x) = 0x0Cu;
                pc = 0x9148u;
                continue;
            }
            J(pk_probe0(m, r));
            if (R(0x11) != 2u) { pc = 0x90EEu; continue; }
            J(pk_up(m, r));
            pc = 0x90EEu;
            continue;
        case 0x9148:
            PK(0x9148u);
        case 0x914B:
            J(pk_bob(m, r, 0));
            r->y = 4u;
            J(mm6_l_decel_x(m, r));
            if (R(O_T1 + x) == 0u) {
                R(O_T0 + x) = 0x10u;                  /* $9187 */
                r->a = R(O_ANGLE + x);
                R(O_ANGLE + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
                pc = 0x9198u;
                continue;
            }
            R(0xEE) = 0u;
            R(0xEC) = 0u;
            R(0x08) = 0x1Bu;
            R(0x09) = 0x92u;
            J(mm6_l_move_terrain(m, r));
            if (R(0x12) & 1u) { pc = 0x9148u; continue; }
            r->a = R(O_HIT + x);
            if (r->a == 0x40u) { pc = 0x91DAu; continue; }
            if (r->a == 0x20u) {
                R(0x069B) = R(0xED);
                r->a = R(0x069A);
            }
            pc = 0x9148u;
            continue;
        case 0x9198:
            PK(0x9198u);
        case 0x919B:
            J(pk_bob(m, r, 0));
            R(0xEE) = 0u;
            R(0xEC) = 0u;
            R(0xEB) = 0u;
            r->y = R(O_ANGLE + x);
            R(0xED) = RD(0x922Bu + r->y);
            R(0x08) = 0x1Bu;
            R(0x09) = 0x92u;
            J(mm6_l_move_terrain(m, r));
            if (!(R(0x12) & 1u)) {
                r->a = R(O_HIT + x);
                if (r->a == 0x40u) { pc = 0x91DAu; continue; }
                if (r->a == 0x20u) {
                    R(0x069B) = R(0xED);
                    r->a = R(0x069A);
                }
            }
            if (--R(O_T0 + x) != 0u) { pc = 0x9198u; continue; }
            /* fall through */
        case 0x91DA:
            J(pk_bob(m, r, 0));
            r->y = 0x94u;
            J(mm6_l_anim(m, r));
            R(O_BOX + x) = 0x1Du;
            R(0x04CB) = (uint8_t)(R(0x04CB) - 4u);
            R(O_T2 + x) = 4u;
            R(O_T5 + x) = 0u;
            R(O_T4 + x) = 0x10u;
            /* fall through */
        case 0x91FF:
            R(O_HIT + x) = 0u;
            PK(0x9204u);
        case 0x9207:
            J(pk_rock(m, r));
            if (R(O_HIT + x) == 0x20u) { pc = 0x91FFu; continue; }
            R(O_BOX + x) = 0x1Eu;
            pc = 0x90EEu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $73 (bank $30 $952F): the umbrella's -- its code on at $9549
 * (the umbrella $953B's, mm6_enemies_wind.c) ----------------------------------- */
static int go_code(Mm6Machine *m, uint8_t x, Mm6Co *co, uint32_t pc)
{
    uint16_t nx = 0u;
    uint8_t a = 0u;
    int k = mm6_enemy_code(m, x, pc, &nx, &a);
    co->next = nx;
    m->obj_a = a;
    return k;
}

static int umbrella73(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    if (pc != 0x952Fu) { return MM6_OBJ_NONE; }
    J(mm6_l_init(m, r, 0x952Fu));
    return go_code(m, x, co, 0x309549u);              /* JMP $9549 */
}

/* ==== Flame Man (type $9C: bank $31 $9050) ===================================== */

/* JSR $31997D at `site`: his hits; knocked back: $319B24. */
#define BH(site) do { int k_; J(k_ = mm6_boss_hit(m, r)); \
        if (k_ == MM6_BOSS_KNOCK) { return go_code(m, x, co, 0x319B24u); } \
        if (k_ != MM6_OBJ_YIELD) { m->obj_a = 0xFFu; return k_; } YIELD(site); } while (0)

/* $3ECC70: $01:$00 / $03:$02 -- the quotient $04 (low), $05 ($00); X kept. */
static void divide(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t c, t;
    unsigned s;
    R(0x06) = 0u;
    R(0x07) = 0u;
    if ((R(0x00) | R(0x01) | R(0x02) | R(0x03)) == 0u) {
        R(0x04) = 0u;
        R(0x05) = 0u;
        r->a = 0u;
        return;
    }
    R(0x08) = r->x;
    for (r->y = 0x10u; r->y != 0u; --r->y) {
        c = (uint8_t)(R(0x06) >> 7);
        R(0x06) = (uint8_t)(R(0x06) << 1);
        t = (uint8_t)(R(0x00) >> 7);
        R(0x00) = (uint8_t)((R(0x00) << 1) | c);
        c = (uint8_t)(R(0x01) >> 7);
        R(0x01) = (uint8_t)((R(0x01) << 1) | t);
        R(0x07) = (uint8_t)((R(0x07) << 1) | c);
        s = (unsigned)R(0x01) - R(0x02);
        t = (uint8_t)s;
        s = (unsigned)R(0x07) - R(0x03) - (s > 0xFFu);
        if (s <= 0xFFu) {
            R(0x01) = t;
            R(0x07) = (uint8_t)s;
            ++R(0x06);
        }
    }
    R(0x04) = R(0x06);
    R(0x05) = R(0x00);
    r->a = R(0x00);
    r->x = R(0x08);
}

/* $319CB8 / $319CE3 / $319D12: the jump's run ($01:$00) out of the distance
 * $01 over $0500: *2, *4, or + $01 * 256 ($02/$03 kept by $05BA/$05D1). */
static void fm_run(Mm6Machine *m, Mm6Regs *r, int kind)
{
    unsigned s;
    if (kind == 2) { R(0x062C) = R(0x01); }
    R(0x05BA) = R(0x02);
    R(0x05D1) = R(0x03);
    R(0x02) = 0u;
    R(0x03) = 5u;
    J(divide(m, r));
    if (kind == 0) {                                  /* $9CB8 */
        s = (unsigned)R(0x04) << 1;
        R(0x00) = (uint8_t)s;
        R(0x05) = (uint8_t)((R(0x05) << 1) | (s >> 8));
        R(0x01) = R(0x05);
    } else if (kind == 1) {                           /* $9CE3 */
        s = (unsigned)R(0x04) << 1;
        R(0x04) = (uint8_t)s;
        R(0x05) = (uint8_t)((R(0x05) << 1) | (s >> 8));
        s = (unsigned)R(0x04) << 1;
        R(0x00) = (uint8_t)s;
        R(0x05) = (uint8_t)((R(0x05) << 1) | (s >> 8));
        R(0x01) = R(0x05);
    } else {                                          /* $9D12 */
        R(0x00) = R(0x04);
        R(0x01) = (uint8_t)(R(0x05) + R(0x062C));
    }
    R(0x02) = R(0x05BA);
    R(0x03) = R(0x05D1);
    r->a = R(0x03);
}

static int flame_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    unsigned s;
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0x9050:
            J(mm6_l_init(m, r, 0x9050u));
            /* fall through */
        case 0x9053:
            BH(0x9053u);
        case 0x9056:                                  /* the next move: $92D5 by the random number, */
            R(0x08) = 0xD5u;                          /* a third time the same one moves on */
            R(0x09) = 0x92u;
            J(mm6_l_pick(m, r));
            if (r->y == R(0x05B9)) {
                if (R(O_T1 + x) < 2u) { goto next; }
                r->y = (uint8_t)(R(0x05B9) + 1u);
                if (r->y == 3u) { r->y = 0u; }
            }
            R(0x05D0) = 0u;
        next:
            R(0x05B9) = r->y;
            ++R(0x05D0);
            R(0x08) = RD(0x92D8u + r->y);
            R(0x09) = RD(0x92DBu + r->y);
            pc = (uint16_t)(R(0x08) | (R(0x09) << 8));
            continue;
        case 0x9091:                                  /* standing, facing Mega Man, ten frames */
            R(0x063E) = 8u;
            r->y = 0x24u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x0Au;
            /* fall through */
        case 0x90A0:
            BH(0x90A0u);
        case 0x90A3:
            J(mm6_l_face(m, r));
            if (--R(0x062C) != 0u) { pc = 0x90A0u; continue; }
            pc = 0x9053u;
            continue;
        case 0x90AD:                                  /* the pillars of fire ($9E) along the floor */
            R(0x063E) = 8u;
            R(O_T2 + x) = 1u;
            J(mm6_l_face(m, r));
            r->y = 0x26u;
            J(mm6_l_anim(m, r));
            R(0x03D6) = (uint8_t)(R(0x03D6) >> 3);
            r->y = R(0x03D6);
            R(0x062C) = RD(0x92E0u + r->y);
            R(0x0615) = RD(0x92DEu + r->y);
            /* fall through */
        case 0x90D7:
            r->y = 0x9Eu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                uint8_t n = r->x;
                R(O_Y + n) = (uint8_t)(R(0x04D3) + 0x0Cu);
                s = (unsigned)R(0x0615) + R(0x048E);
                R(O_X + n) = (uint8_t)s;
                a = (uint8_t)(R(0x062C) + R(0x0477) + (s >> 8));
                R(O_XHI + n) = a;
                if (a != R(0x0477)) {
                    R(O_TYPE + n) = 0u;
                    pc = 0x9091u;                     /* (X: that slot) */
                    continue;
                }
                R(0x05FE) = R(0x05E7);
                do {
                    R(O_ANGLE + n) = R(0x03D6);
                    r->y = R(0x03D6);
                    s = (unsigned)R(0x0615) + RD(0x92DEu + r->y);
                    R(0x0615) = (uint8_t)s;
                    R(0x062C) = (uint8_t)(R(0x062C) + RD(0x92E0u + r->y) + (s >> 8));
                    r->y = (uint8_t)(R(0x05FE) - 1u);
                    R(0x05FE) = r->y;
                } while (!(r->y & 0x80u));
                if (++R(0x05E7) >= 4u) { R(0x05E7) = 2u; }
                r->a = R(0x05E7);
            }
            r->x = x = R(0x8F);
            R(0x05FE) = 0x0Au;
            /* fall through */
        case 0x9147:
            BH(0x9147u);
        case 0x914A:
            if (--R(0x05FE) != 0u) { pc = 0x9147u; continue; }
            pc = 0x90D7u;
            continue;
        case 0x9154:                                  /* the jump at Mega Man */
            ++R(0x0641);
            BH(0x9157u);
        case 0x915A:
            R(0x063E) = 1u;
            r->y = 0x27u;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            s = (unsigned)R(0x0486) - R(0x048E);
            a = (uint8_t)s;
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + (s <= 0xFFu ? 1u : 0u)); }
            R(0x062C) = a;
            R(0x08) = 0xE2u;
            R(0x09) = 0x92u;
            J(mm6_l_pick(m, r));
            R(0x00) = 0u;
            R(0x01) = R(0x062C);
            if (r->y == 0u) {
                J(fm_run(m, r, 2));
            } else if (r->y == 1u) {
                J(fm_run(m, r, 1));
            } else {
                J(fm_run(m, r, 0));
                R(0x03D6) ^= 8u;
                J(fm_run(m, r, 2));
            }
            R(0x062C) = R(0x01);                      /* $91AC */
            R(0x0615) = R(0x00);
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            R(0x05FE) = RD(0x92E5u + r->y);
            R(0x05E7) = RD(0x92E7u + r->y);
            R(0x03) = RD(0x92E9u + r->y);
            R(0x02) = RD(0x92EBu + r->y);
            R(0x01) = R(0x062C);
            R(0x00) = R(0x0615);
            J(divide(m, r));
            if (R(0x03D6) != 4u) {
                R(0x04) ^= 0xFFu;
                R(0x05) ^= 0xFFu;
                if (++R(0x04) == 0u) { ++R(0x05); }
            }
            R(0x05BA) = R(0x04);
            R(0x05D1) = R(0x05);
            /* fall through */
        case 0x9207:
            BH(0x9207u);
        case 0x920A:
            if (R(O_HIT + x) != 0x14u) {
                R(0xEB) = R(0x05BA);
                R(0xED) = R(0x05D1);
                R(0x08) = 0xD2u;
                R(0x09) = 0x9Bu;
                J(mm6_l_fall_terrain(m, r, 0x2Au));
                if (R(0x048E) < 0x20u) {              /* $319AC5: the left wall */
                    R(0x12) = 1u;
                    R(0x048E) = 0x20u;
                }
                if (R(0x12) == 0u) { goto landed; }
            }
            R(0x03BF) ^= 0x40u;                       /* $922D: turned about */
            R(0x05BA) ^= 0xFFu;
            R(0x05D1) ^= 0xFFu;
            if (++R(0x05BA) == 0u) { ++R(0x05D1); }
        landed:
            if (!(R(0x11) & 1u)) { pc = 0x9207u; continue; }
            R(0xDC) = 0x4Cu;
            r->y = 0x28u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x10u;
            /* fall through */
        case 0x9261:
            BH(0x9261u);
        case 0x9264:
            if (--R(0x0615) != 0u) { pc = 0x9261u; continue; }
            R(0x0641) = 0u;
            pc = 0x9091u;
            continue;
        case 0x9271:                                  /* three fire shots ($9D) at Mega Man */
            R(0x063E) = 8u;
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(0x03D6) = R(0x11);
            J(mm6_l_flip(m, r));
            R(0x0615) = 3u;
            /* fall through */
        case 0x9286:
            r->y = 0x25u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x10u;
            /* fall through */
        case 0x9290:
            BH(0x9290u);
        case 0x9293:
            if (--R(0x062C) != 0u) { pc = 0x9290u; continue; }
            r->y = 0x9Du;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_ANGLE + r->x) = R(0x03D6);
                r->y = 8u;
                r->a = 0x29u;
                J(mm6_l_place(m, r, 0));
            }
            R(0x062C) = 0x10u;
            /* fall through */
        case 0x92B1:
            BH(0x92B1u);
        case 0x92B4:
            if (--R(0x062C) != 0u) { pc = 0x92B1u; continue; }
            r->y = 0x24u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x10u;
            /* fall through */
        case 0x92C3:
            BH(0x92C3u);
        case 0x92C6:
            if (--R(0x062C) != 0u) { pc = 0x92C3u; continue; }
            if (--R(0x0615) != 0u) { pc = 0x9286u; continue; }
            r->x = x = R(0x8F);
            pc = 0x9091u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $9D (bank $31 $92F3): his fire shot, straight on (gone with him) */
static int fire_shot(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x92F3:
            J(mm6_l_init(m, r, 0x92F3u));
            R(0xDC) = 0x45u;
            J(mm6_l_flip(m, r));
            /* fall through */
        case 0x92FD:
            YH(0x92FDu, mm6_y_ea6a(m, r));
        case 0x9300:
            if (R(0x03ED) & 0x80u) { DELETE(); }      /* $319C22: he is gone */
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            pc = 0x92FDu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $9E (bank $31 $9311): a pillar of fire -- none in a wall; low,
 * then tall ($38, $2C), then low ($37, $2D); hurts $64 ($D4 on $0699 = 2) */
static int pillar(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9311:
            J(mm6_l_init(m, r, 0x9311u));
            R(0xDC) = 0x52u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) != 0u) { DELETE(); }
            R(0xDC) = 0x52u;
            R(O_T0 + x) = 0x0Au;
            /* fall through */
        case 0x9330:
        case 0x934A:
        case 0x9364:
            R(O_DMG + x) = R(0x0699) == 2u ? 0xD4u : 0x64u;   /* $9372 */
            r->a = R(O_DMG + x);
            YIELD(pc == 0x9311u ? 0x9330u : pc);
        case 0x9333:
        case 0x934D:
        case 0x9367:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            if (--R(O_T0 + x) != 0u) { pc = (uint16_t)(pc - 3u); continue; }
            if (pc == 0x9333u) {
                R(O_BOX + x) = 0x38u;
                r->y = 0x2Cu;
                J(mm6_l_anim(m, r));
                R(O_T0 + x) = 0x14u;
                pc = 0x934Au;
                continue;
            }
            if (pc == 0x934Du) {
                R(O_BOX + x) = 0x37u;
                r->y = 0x2Du;
                J(mm6_l_anim(m, r));
                R(O_T0 + x) = 0x0Au;
                pc = 0x9364u;
                continue;
            }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_flame_code[] = {
    { 0x00, 0x0000, 0x0000, none },
    { 0x3B, 0x99FC, 0x9A0C, marker44 },
    { 0x30, 0x8611, 0x8679, turret },
    { 0x30, 0x93AE, 0x942E, dripper },
    { 0x30, 0x9455, 0x9502, drop30 },
    { 0x29, 0x940C, 0x9499, cannon },
    { 0x30, 0x9BA2, 0x9BB9, puff },
    { 0x30, 0x8ED6, 0x8F23, thrower },
    { 0x30, 0x8F3B, 0x8F8A, blob },
    { 0x30, 0x8FEF, 0x9207, pooker },
    { 0x30, 0x952F, 0x952F, umbrella73 },
    { 0x31, 0x9050, 0x92C6, flame_man },
    { 0x31, 0x92F3, 0x9300, fire_shot },
    { 0x31, 0x9311, 0x9367, pillar },
};
const unsigned mm6_flame_ncode = sizeof mm6_flame_code / sizeof mm6_flame_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
int mm6_flame_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x849B:                                      /* $39849B: palette $1F; each frame then the pit below ($3984A3) */
        J(mm6_palette(m, 0x1Fu, r->x, r->y));
        *next = 0x84A3u;                              /* JSR $E468 at $3984A0 */
        return 1;
    case 0x84D3:                                      /* $3984D3 / $39850E: the checkpoint at screen $0E / 8 */
    case 0x850E:                                      /* ($398416) */
        r->a = a == 0x84D3u ? 0x0Eu : 8u;
        if (r->a == R(0x57)) {
            R(0x0684) = r->a;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    case 0x84FC:                                      /* $3984FC: CHR set $83 ($064F) into thread 3's ring; gone */
        R(0x064F) = 0x83u;
        J(mm6_chr_queue(m, 0x83u));
        return 2;
    case 0x852E:                                      /* thread 2 started: the palette cycle $3B90FC */
        r->x = 4u;
        J(mm6_thread_create(m, 4u));
        r->y = RD(0xC632u + 4u);
        r->a = RD(0xC683u + 4u);
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_flame_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    Mm6Regs r;
    uint8_t a;
    r.x = x;
    r.a = 0u;
    r.y = (uint8_t)(R(0x0441u + x) + 1u);             /* (Y as the object resumed: its bank + 1) */
    switch (pc) {
    case 0x84A3:                                      /* $3984A3: each frame the pit's exit down ($3ED583, */
        R(0x73) = 0x87u;                              /* CHR $87, this screen), till it is off the screen: */
        R(0x0697) = R(0x57);                          /* $71 = 3, palette $1E, gone */
        J(mm6_exit(m, 0xD583u, &r));
        if (m->faults) { return 2; }
        if (!mm6_offscreen(m, r.x, &a)) { *next = 0x84A3u; return 1; }   /* (X as $D583 left it: 0 after its scroll) */
        R(0x71) = 3u;
        J(mm6_palette(m, 0x1Eu, x, r.y));
        return 2;
    default:
        return -1;
    }
}
