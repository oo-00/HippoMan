/* mm6_enemies_blizzard.c -- Blizzard Man's stage ($51 = 0; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $4D (bank $30 $9C4C): the snow cannon -- faces Mega Man; when
 * he is within $10 rows it fires a shot ($4E) and rests $56 frames --------- */
static int cannon(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9C4C:
            J(mm6_l_init(m, r, 0x9C4Cu));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x9C52:
            r->y = 0xC4u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x9C5C:
            r->a = 1u;
            YH(0x9C5Eu, mm6_y_eab3(m, r));
        case 0x9C61:
            if (--R(O_T0 + x) != 0u) { pc = 0x9C5Cu; continue; }
            /* fall through */
        case 0x9C66:
            J(mm6_l_face(m, r));
            R(0x00) = 0u;
            R(0x01) = 0x10u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) {
                r->a = 1u;
                YH(0x9C7Au, mm6_y_eab3(m, r));
            }
            /* fall through */
        case 0x9C80:
            r->a = 1u;
            YH(0x9C82u, mm6_y_eab3(m, r));
        case 0x9C7D:
            pc = 0x9C66u;
            continue;
        case 0x9C85:
            r->y = 0xC5u;
            J(mm6_l_anim(m, r));
            r->y = 0x4Eu;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x9C80u; continue; }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T5 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 1));
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            J(mm6_l_flip(m, r));
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x56u;
            /* fall through */
        case 0x9CAC:
            r->a = 1u;
            YH(0x9CAEu, mm6_y_eab3(m, r));
        case 0x9CB1:
            if (--R(O_T0 + x) != 0u) { pc = 0x9CACu; continue; }
            pc = 0x9C52u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $4E (bank $30 $9CBF): the cannon's snowball -- $3A frames in the
 * barrel, $0E out of it, then flies at Mega Man; gone with its cannon ------ */
static int snowball(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned s;
    for (;;) {
        switch (pc) {
        case 0x9CBF:
            J(mm6_l_init(m, r, 0x9CBFu));
            R(O_T0 + x) = 0x3Au;
            /* fall through */
        case 0x9CC7:
            YH(0x9CC7u, mm6_y_ea6a(m, r));
        case 0x9CCA:
            r->y = R(O_T5 + x);
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9CC7u; continue; }
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            s = (unsigned)RD(0x9D29u + r->y) + R(O_X + x);
            R(O_X + x) = (uint8_t)s;
            R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + RD(0x9D2Bu + r->y) + (s >> 8));
            R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x1Cu);
            r->y = 0xC7u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Eu;
            /* fall through */
        case 0x9D04:
            YH(0x9D04u, mm6_y_ea6a(m, r));
        case 0x9D07:
            r->y = R(O_T5 + x);
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9D04u; continue; }
            r->y = 0u;
            J(mm6_l_turn(m, r));
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x9D1B:
            YH(0x9D1Bu, mm6_y_ea6a(m, r));
        case 0x9D1E:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            pc = 0x9D1Bu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $19, $21 and kin (bank $30 $8705-$8747): a breakable block -- waits for the hit
 * that breaks it (by its $03CE: weapon 2 from above/below, weapon 4 from a
 * side), crumbles and becomes a blast ($25) ---------------------------------- */
static int block(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0x8705:                                  /* type $21: weapon 4, him on its left */
        case 0x871B:                                  /* weapon 4, him on its right */
        case 0x8731:                                  /* weapon 2, him below it */
        case 0x8747:                                  /* type $19: weapon 2, him above it */
            J(mm6_l_init(m, r, pc));
            R(O_ANGLE + x) = pc == 0x8705u ? 2u : pc == 0x871Bu ? 3u : pc == 0x8731u ? 1u : 0u;
            R(O_HIT + x) = 0u;
            /* fall through */
        case 0x8752:
            YH(0x8752u, mm6_y_ea6a(m, r));
        case 0x8755:
            if (R(O_HIT + x) == 0u) { pc = 0x8752u; continue; }
            R(0xA7) = 1u;
            r->y = R(O_ANGLE + x);
            a = R(O_HIT + x);
            switch (RD(0x876Fu + r->y) | (RD(0x8773u + r->y) << 8)) {
            case 0x8777:
                if (a == 0x20u && R(0x04CB) < R(O_Y + x)) { pc = 0x878Eu; continue; }
                break;
            case 0x87B2:
                if (a == 0x20u && R(0x04CB) >= R(O_Y + x)) { pc = 0x878Eu; continue; }
                break;
            case 0x87C9:
                if (a == 0x40u) {
                    r->y = 0u;
                    J(mm6_l_side(m, r));
                    if (R(0x11) == 0x0Cu) { pc = 0x878Eu; continue; }
                }
                break;
            case 0x87E1:
                if (a == 0x40u) {
                    r->y = 0u;
                    J(mm6_l_side(m, r));
                    if (R(0x11) == 4u) { pc = 0x878Eu; continue; }
                }
                break;
            default:
                mm6_fault(m, 0x30876Cu);
                return MM6_OBJ_NONE;
            }
            R(O_HIT + x) = 0u;
            pc = 0x8752u;
            continue;
        case 0x878E:
            YH(0x878Eu, mm6_y_ea6a(m, r));
        case 0x8791:
            r->y = RD(0x8843u + R(O_ANGLE + x));
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 8u;
            ++R(0x04CB);
            ++R(0x04CB);
            /* fall through */
        case 0x87A7:
            YH(0x87A7u, mm6_y_ea6a(m, r));
        case 0x87AA:
            if (--R(O_T0 + x) != 0u) { pc = 0x87A7u; continue; }
            R(0xDC) = 0x4Eu;
            r->y = RD(0x883Fu + R(O_ANGLE + x));
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x38u;
            /* fall through */
        case 0x880D:
            YH(0x880Du, mm6_y_ea6a(m, r));
        case 0x8810:
            if (--R(O_T0 + x) != 0u) { pc = 0x880Du; continue; }
            r->y = RD(0x8847u + R(O_ANGLE + x));
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x8825:
            YH(0x8825u, mm6_y_ea6a(m, r));
        case 0x8828:
            if (--R(O_T0 + x) != 0u) { pc = 0x8825u; continue; }
            R(0xDC) = 0x35u;
            r->y = 0x25u;
            mm6_far(m, 0x8833u, r);
            r->a = 0x44u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $13 (bank $30 $8234): the walker that shoots -- paces the floor,
 * turning at walls and ledges; with Mega Man within $40 columns it stops,
 * fires a shot ($14) and waits while he stays near ---------------------------- */
static int gunner(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8234:
            J(mm6_l_init(m, r, 0x8234u));
            if (R(0x51) != 0u) { J(mm6_palette(m, 0xD4u, r->x, r->y)); }
            R(O_T5 + x) = 0x28u;
            /* fall through */
        case 0x8245:
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x8248:
            YH(0x8248u, mm6_y_e9d3(m, r));
        case 0x824B:
            R(0x00) = 0x40u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) != 0u) { pc = 0x82ACu; continue; }
            YH(0x825Au, mm6_y_e9d3(m, r));
        case 0x825D:
            if ((R(0xF3) & 0x1Fu) == 0u) { R(0xDC) = 0x46u; }
            r->y = 1u;
            J(mm6_l_speeds(m, r));
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            r->a = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(O_T5 + x) = r->a;
            r->y = r->a;
            R(0x00) = RD(0x830Au + r->y);
            R(0x01) = 0xEBu;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) & 1u) {
                r->y = R(O_T5 + x);
                R(0x00) = RD(0x830Au + r->y);
                R(0x01) = 0u;
                R(0x11) = 0u;
                J(mm6_l_probe(m, r));
                if (!(R(0x11) & 1u)) { pc = 0x8248u; continue; }
            }
            J(mm6_l_about(m, r));
            pc = 0x8248u;
            continue;
        case 0x82AC:
            YH(0x82ACu, mm6_y_e9d3(m, r));
        case 0x82AF:
            r->y = 0x50u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x19u;
            /* fall through */
        case 0x82B9:
            YH(0x82B9u, mm6_y_e9d3(m, r));
        case 0x82BC:
            if (--R(O_T0 + x) != 0u) { pc = 0x82B9u; continue; }
            r->y = 0x14u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = 8u;
                R(O_T1 + r->x) = 7u;
                r->a = 0u;
                J(mm6_l_place(m, r, 2));
            }
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x14u;
            r->y = 0x4Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x82E5:
            YH(0x82E5u, mm6_y_e9d3(m, r));
        case 0x82E8:
            R(0x00) = 0x40u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) {
                r->y = 0x4Fu;
                J(mm6_l_anim(m, r));
                pc = 0x8245u;
                continue;
            }
            if (--R(O_T0 + x) != 0u) { pc = 0x82E5u; continue; }
            pc = 0x82ACu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $1E (bank $30 $8A17): the ice block -- slides back and forth
 * over the floor, turning at walls; a charged shot ($14) sends it flying the
 * other way, breaking on whatever it meets (hurting it, $13) ------------------ */

/* $308A50: the slide ($05C8.$05B1 up by 4, on the ground only) over the
 * terrain ($8B0D); a wall met: turned about. */
static void ice_slide(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    unsigned s;
    R(0xEB) = 0u;
    R(0xED) = 0u;
    if (R(O_T3 + x) == 0u) {
        s = (unsigned)R(O_T0 + x) + 4u;
        R(O_T0 + x) = (uint8_t)s;
        R(O_T1 + x) = (uint8_t)(R(O_T1 + x) + (s >> 8));
        if (R(O_T1 + x) != 0u && (R(O_T0 + x) & 0x80u)) { R(O_T0 + x) = 0x80u; }
        if (R(O_ANGLE + x) == 4u) {
            R(0xEB) = R(O_T0 + x);
            R(0xED) = R(O_T1 + x);
        } else {
            R(0xEB) = (uint8_t)(R(O_T0 + x) ^ 0xFFu);
            R(0xED) = (uint8_t)(R(O_T1 + x) ^ 0xFFu);
            if (++R(0xEB) == 0u) { ++R(0xEB); }          /* (sic: $EB twice) */
        }
    }
    R(0x08) = 0x0Du;
    R(0x09) = 0x8Bu;
    J(mm6_l_fall_terrain(m, r, 0x2Au));
    if (R(0x12) != 0u) {
        R(0xDC) = 0x47u;
        R(O_ANGLE + r->x) = R(O_ANGLE + r->x) == 4u ? 0x0Cu : 4u;
    }
}

static int ice_block(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8A17:
            J(mm6_l_init(m, r, 0x8A17u));
            J(mm6_l_face(m, r));
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x8A25:
            r->a = 1u;
            YH(0x8A27u, mm6_y_eab3(m, r));
        case 0x8A2A:
            J(ice_slide(m, r));
            if (R(O_HIT + x) != 0x14u) { pc = 0x8A25u; continue; }
            R(O_DMG + x) = 0u;
            J(mm6_l_face(m, r));
            R(O_ANGLE + x) ^= 8u;
            R(0xDC) = 0x35u;
            R(O_HIT + x) = 0u;
            /* fall through */
        case 0x8AC6:
            YH(0x8AC6u, mm6_y_ea6a(m, r));
        case 0x8AC9:
            R(0x02) = R(O_Y + x);
            J(c = mm6_touch(m, r, 0));
            while (c) {
                R(0x0A) = r->y;
                if (r->x != r->y && R(O_DMG + r->y) != 0x70u) {
                    R(O_HIT + r->y) = 0x13u;
                    goto broken;
                }
                J(c = mm6_touch(m, r, 1));
            }
            r->y = 8u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x0Du;
            R(0x09) = 0x8Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) == 0u) { pc = 0x8AC6u; continue; }
        broken:                                       /* $8AE0 */
            R(O_HIT + x) = 0u;
            R(0xDC) = 0x35u;
            r->y = 0x17u;
            mm6_far(m, 0x8AEBu, r);
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- $308B1D: kept until off the screen (not above it), then gone -------- */
static int linger(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    switch (pc) {
    case 0x8B1D:
    case 0x8B27:
        r->x = R(0x8F);
        if (mm6_l_offscreen(m, r) && R(O_YHI + r->x) == 0u) { DELETE(); }
        YIELD(0x8B24u);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- types $20 / $1F (bank $30 $8B38 / $8B4E): the wall turret, facing
 * right / left -- with Mega Man near ($80 by $2E) in front of it, it fires a
 * shot ($14); behind it, it turns about ---------------------------------------- */

/* $308C08: held against the terrain ($8C20), a pixel down. */
static void turret_hold(Mm6Machine *m, Mm6Regs *r)
{
    R(0xED) = 0u;
    R(0xEB) = 0u;
    R(0xEC) = 0u;
    R(0xEE) = 1u;
    R(0x08) = 0x20u;
    R(0x09) = 0x8Cu;
    J(mm6_l_move_terrain(m, r));
}

static int turret(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8B38:
            J(mm6_l_init(m, r, 0x8B38u));
            R(O_FLAGS + x) = 0x40u;
            R(O_ANGLE + x) = 4u;
            pc = 0x8B5Bu;
            continue;
        case 0x8B4E:
            J(mm6_l_init(m, r, 0x8B4Eu));
            R(O_T0 + x) = 1u;
            R(O_ANGLE + x) = 0x0Cu;
            /* fall through */
        case 0x8B5B:
            R(O_T0 + x) = 0x3Cu;
            R(O_Y + x) = (uint8_t)(R(0x067B) + R(O_Y + x));
            /* fall through */
        case 0x8B6A:
            YH(0x8B6Au, mm6_y_e9d3(m, r));
        case 0x8B6D:
            J(turret_hold(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8B6Au; continue; }
            R(O_T4 + x) = R(O_Y + x);
            R(O_Y + x) = (uint8_t)(R(O_T4 + x) - 0x10u);
            R(0x00) = 0x80u;
            R(0x01) = 0x2Eu;
            r->y = 0u;
            J(mm6_l_near(m, r));
            R(O_Y + x) = R(O_T4 + x);
            if (R(0x11) == 0u) { pc = 0x8BA2u; continue; }
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != R(O_ANGLE + x)) {
                r->y = 0x8Eu;
                J(mm6_l_anim(m, r));
                R(O_T0 + x) = 8u;
                pc = 0x8BEDu;
                continue;
            }
            r->y = 0x8Du;
            J(mm6_l_anim(m, r));
            r->y = 0x14u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                R(O_T1 + r->x) = 0u;
                r->a = 0x10u;
                J(mm6_l_place(m, r, 0));
                R(O_T0 + r->y) = 3u;
            }
            r->x = R(0x8F);
            /* fall through */
        case 0x8BD0:
            YH(0x8BD0u, mm6_y_e9d3(m, r));
        case 0x8BD3:
            J(turret_hold(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8BD0u; continue; }
            r->y = 0x8Cu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8BA2:
            r->x = R(0x8F);
            R(O_T0 + x) = 0x3Cu;
            pc = 0x8B6Au;
            continue;
        case 0x8BED:
            YH(0x8BEDu, mm6_y_e9d3(m, r));
        case 0x8BF0:
            J(turret_hold(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8BEDu; continue; }
            r->y = 0x8Cu;
            J(mm6_l_anim(m, r));
            J(mm6_l_about(m, r));
            R(O_T0 + x) = 0x1Eu;
            pc = 0x8B6Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $12 (bank $3B $870A): the pacer -- walks $40 frames (or to a
 * wall), stops $14 frames, turns about --------------------------------------- */
static int pacer(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x870A:
            J(mm6_l_init(m, r, 0x870Au));
            if (R(0x51) == 0u || R(0x51) == 0x0Du) { J(mm6_palette(m, 0xD3u, r->x, r->y)); }
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x871D:
            R(O_T0 + x) = 0x40u;
            /* fall through */
        case 0x8722:
            YH(0x8722u, mm6_y_e9d3(m, r));
        case 0x8725:
            R(0x08) = 0x5Eu;
            R(0x09) = 0x87u;
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            J(mm6_l_move_terrain(m, r));
            if (R(0x12) == 0u && --R(O_T0 + x) != 0u) { pc = 0x8722u; continue; }
            /* fall through */
        case 0x873E:
            YH(0x873Eu, mm6_y_e9d3(m, r));
        case 0x8741:
            r->y = 0x4Du;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x874B:
            YH(0x874Bu, mm6_y_e9d3(m, r));
        case 0x874E:
            if (--R(O_T0 + x) != 0u) { pc = 0x874Bu; continue; }
            r->y = 0x4Cu;
            J(mm6_l_anim(m, r));
            J(mm6_l_about(m, r));
            pc = 0x871Du;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $10 (bank $30 $8006): the launcher -- every $3C frames a
 * bouncer ($16); every $3C*$3C, with fewer than two out, a homing bomb ($11)
 * ------------------------------------------------------------------------------ */

/* JMP $81C7: the slot becomes the explosion (type $17's code). */
static int explode(Mm6Machine *m, uint8_t x, Mm6Co *co)
{
    uint16_t nx = 0u;
    uint8_t a = 0u;
    int k = mm6_enemy_code(m, x, 0x3081C7u, &nx, &a);
    co->next = nx;
    m->obj_a = a;
    return k;
}

/* JSR $80A6 at `site` (A frames): the return address kept in $060D/$0624,
 * waited out by $EA1C, then RTS to it. */
#define LWAIT(site, n) { R(O_T3 + r->x) = (n); \
        R(O_T4 + r->x) = (uint8_t)((site) + 2u); R(O_T5 + r->x) = (uint8_t)(((site) + 2u) >> 8); \
        pc = 0x80B1u; continue; }                    /* (no do-while: the continue is the loop's) */

static int launcher(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8006:
            J(mm6_l_init(m, r, 0x8006u));
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(O_ANGLE + x) = R(0x11);
            J(mm6_l_flip(m, r));
            r->x = x;
            R(O_T2 + x) = 0x3Cu;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x801E:
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x8023:
            YH(0x8023u, mm6_y_ea1c(m, r));
        case 0x8026:
            if (--R(O_T2 + x) == 0u) {
                r->x = R(0x8F);
                r->y = 0x45u;
                J(mm6_l_anim(m, r));
                LWAIT(0x8034u, 0x18u);
            }
            if (--R(O_T0 + x) != 0u) { pc = 0x8023u; continue; }
            if (R(O_T1 + x) >= 2u) { pc = 0x801Eu; continue; }
            r->x = R(0x8F);
            r->y = 0x46u;
            J(mm6_l_anim(m, r));
            LWAIT(0x806Eu, 0x10u);
        case 0x8037:
            r->y = 0x44u;
            J(mm6_l_anim(m, r));
            r->y = 0x16u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 2u;
                J(mm6_l_place(m, r, 0));
                r->x = R(0x8F);
            }
            R(O_T2 + r->x) = 0x3Cu;                   /* (slot 7's when none was free) */
            pc = 0x8023u;
            continue;
        case 0x8071:
            r->y = 0x11u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 1u;
                J(mm6_l_place(m, r, 0));
                R(O_T1 + r->x) = r->y;
                r->x = r->y;
                ++R(O_T1 + r->x);
                LWAIT(0x808Fu, 0x20u);
            }
            /* fall through */
        case 0x8092:
            r->x = R(0x8F);
            r->y = 0x47u;
            J(mm6_l_anim(m, r));
            LWAIT(0x809Bu, 8u);
        case 0x809E:
            r->y = 0x44u;
            J(mm6_l_anim(m, r));
            pc = 0x801Eu;
            continue;
        case 0x80B1:                                  /* $80A6's wait */
            YH(0x80B1u, mm6_y_ea1c(m, r));
        case 0x80B4:
            if (--R(O_T3 + x) != 0u) { pc = 0x80B1u; continue; }
            pc = (uint16_t)((R(O_T4 + x) | (R(O_T5 + x) << 8)) + 1u);
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $11 (bank $30 $80C8): the launcher's homing bomb -- out straight
 * $2D frames, then turning at Mega Man every eighth frame for $B4, then on
 * straight; gone off the screen (or blown up) with its launcher's count
 * down ------------------------------------------------------------------------ */

#define BOMB_EXPLODE 100

/* $30817B (a yield like $EA1C's, its launcher's slot in $05C8). */
static int bomb_frame(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(0x03) = R(O_T1 + x);
    if (mm6_l_offscreen(m, r)) {
        r->x = R(0x03);
        --R(O_T1 + r->x);
        m->obj_a = 0xFFu;
        return MM6_OBJ_DELETE;
    }
    if (R(O_HIT + x) != 0u) {
        R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
        R(0xDC) = 0x35u;
        R(O_HIT + x) = 0u;
        r->a = (uint8_t)(R(O_HP + x) - R(0x00));
        R(O_HP + x) = r->a;
        if (r->a & 0x80u) {
            r->x = R(0x03);
            --R(O_T1 + r->x);
            r->x = R(0x8F);
            return BOMB_EXPLODE;
        }
    }
    r->y = R(0x03);
    if (R(O_TYPE + r->y) == 0u) { return BOMB_EXPLODE; }
    return MM6_OBJ_YIELD;
}

#define BOMB_YIELD(site) do { int k_; J(k_ = bomb_frame(m, r)); \
        if (k_ == BOMB_EXPLODE) { return explode(m, x, co); } \
        if (k_ != MM6_OBJ_YIELD) { return k_; } YIELD(site); } while (0)

static int bomb(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x80C8:
            J(mm6_l_init(m, r, 0x80C8u));
            R(O_ANGLE + x) = R(O_ANGLE + x) == 4u ? 2u : 0x0Eu;
            J(mm6_l_flip(m, r));
            r->a = 0u;
            J(mm6_l_anim_dir(m, r));
            R(O_T0 + x) = 0x2Du;
            /* fall through */
        case 0x80E7:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            BOMB_YIELD(0x80ECu);
        case 0x80EF:
            if (--R(O_T0 + x) != 0u) { pc = 0x80E7u; continue; }
            R(O_T0 + x) = 0xB4u;
            /* fall through */
        case 0x80F9:
            if (--R(O_T0 + x) == 0u) { pc = 0x811Au; continue; }
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            BOMB_YIELD(0x8103u);
        case 0x8106:
            if ((R(0xF3) & 7u) == 0u) {
                r->y = 0u;
                J(mm6_l_turn(m, r));
                J(mm6_l_flip(m, r));
                r->a = 0u;
                J(mm6_l_anim_dir(m, r));
            }
            pc = 0x80F9u;
            continue;
        case 0x811A:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            BOMB_YIELD(0x811Fu);
        case 0x8122:
            pc = 0x811Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $16 (bank $30 $812B): the launcher's bouncer -- rolls out its
 * way over the terrain ($821E); blows up on meeting a wall on the ground --- */
static int bouncer(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x812B:
            J(mm6_l_init(m, r, 0x812Bu));
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0xFFu;
            if (R(O_ANGLE + x) == 4u) {
                R(O_T0 + x) = 0u;
                R(O_T1 + x) = 1u;
            }
            /* fall through */
        case 0x8149:
            R(0x063B) = R(O_X + x);
            R(0x063C) = R(O_Y + x);
            R(0xEB) = R(O_T0 + x);
            R(0xED) = R(O_T1 + x);
            R(0x08) = 0x1Eu;
            R(0x09) = 0x82u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x11) != 0u && R(0x12) != 0u) { return explode(m, x, co); }
            YH(0x8175u, mm6_y_e9d3(m, r));
        case 0x8178:
            pc = 0x8149u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Blizzard Man (type $90: bank $31 $8006) ================================= */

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

/* $318137: straight down over the floor ($9BA2). */
static void bm_fall(Mm6Machine *m, Mm6Regs *r)
{
    R(0x08) = 0xA2u;
    R(0x09) = 0x9Bu;
    R(0xED) = 0u;
    R(0xEB) = 0u;
    J(mm6_l_fall_terrain(m, r, 0x2Au));
}

static int blizzard_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    unsigned s;
    for (;;) {
        switch (pc) {
        case 0x8006:
            J(mm6_l_init(m, r, 0x8006u));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x800C:
            BH(0x800Cu);
        case 0x800F:                                  /* the next move: $8241 by the random number, */
            R(0x08) = 0x41u;                          /* a third time the same one moves on */
            R(0x09) = 0x82u;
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
            pc = (uint16_t)(RD(0x8244u + r->y) | (RD(0x8247u + r->y) << 8));
            continue;
        case 0x804A:
            if (R(0x05B9) == 0u) { pc = 0x80B8u; continue; }
            /* fall through */
        case 0x804F:
            R(0x058B) = 0xF3u;
            R(O_BOX + x) = 0x2Bu;
            R(0x063E) = 8u;
            r->y = 0u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x0Au;
            /* fall through */
        case 0x8068:
            BH(0x8068u);
        case 0x806B:
            J(mm6_l_face(m, r));
            if (--R(0x062C) != 0u) { pc = 0x8068u; continue; }
            pc = 0x800Cu;
            continue;
        case 0x8075:                                  /* four flakes ($91) of a pattern ($824A) */
            R(0x063E) = 8u;
            r->y = 2u;
            J(mm6_l_anim(m, r));
            R(0x08) = 0x4Au;
            R(0x09) = 0x82u;
            J(mm6_l_pick(m, r));
            R(0x0615) = r->y;
            R(0x062C) = 3u;
            do {
                r->y = 0x91u;
                J(c = mm6_l_new(m, r));
                if (c) { pc = 0x80C2u; break; }
                R(O_XHI + r->x) = R(0x0477);
                R(O_T0 + r->x) = R(0x0615);
                R(O_T1 + r->x) = R(0x062C);
                pc = 0x80B8u;
            } while ((int8_t)--R(0x062C) >= 0);
            if (pc == 0x80C2u) { continue; }
            r->x = x = R(0x8F);
            R(0x0615) = 0u;
            /* fall through */
        case 0x80B8:                                  /* until they are gone */
            BH(0x80B8u);
        case 0x80BB:
            if (R(0x0615) != 4u) { pc = 0x80B8u; continue; }
            /* fall through */
        case 0x80C2:
            r->x = x = R(0x8F);
            pc = 0x804Fu;
            continue;
        case 0x80C7:                                  /* the slide at Mega Man */
            BH(0x80C7u);
        case 0x80CA:
            R(0x063E) = 8u;
            J(mm6_l_face(m, r));
            s = (unsigned)R(0x0486) - R(0x048E);      /* $319C2B */
            R(0x062C) = s > 0xFFu ? (uint8_t)(((uint8_t)s ^ 0xFFu) + 1u) : (uint8_t)s;
            BH(0x80D5u);
        case 0x80D8:
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            R(0x00) = 0u;
            if (r->y == 1u) {
                R(0x01) = R(0x062C);
                R(0x00) = (uint8_t)((R(0x00) >> 1) | ((R(0x01) & 1u) << 7));   /* $319C3C */
                R(0x01) >>= 1;
                R(0x03) = 1u;
                R(0x02) = 0x80u;
                J(divide(m, r));
                R(0x062C) = R(0x05);
            } else {
                uint8_t a = R(0x062C);
                R(0x00) = (uint8_t)((R(0x00) >> 1) | ((a & 1u) << 7));
                a >>= 1;
                R(0x00) = (uint8_t)((R(0x00) >> 1) | ((a & 1u) << 7));
                a >>= 1;
                R(0x062C) = a;
                R(0x01) = a;
                R(0x02) = R(0x00);
                s = (unsigned)R(0x02) + R(0x00);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x062C) + R(0x01) + (s >> 8));
                s = (unsigned)R(0x02) + R(0x00);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x062C) + R(0x01) + (s >> 8));
                r->a = R(0x01);
            }
            /* $81F1 */
            r->y = 1u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x0Au;
            /* fall through */
        case 0x81FB:
            BH(0x81FBu);
        case 0x81FE:
            if (--R(0x0615) != 0u) { pc = 0x81FBu; continue; }
            /* fall through */
        case 0x8203:                                  /* the slide: a sparkle ($92) every $1E frames */
            r->y = 0x92u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->x = x = R(0x8F);
                R(0x0615) = 0x1Eu;
            }
            /* fall through */
        case 0x8218:
            BH(0x8218u);
        case 0x821B:
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xA2u;
            R(0x09) = 0x9Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) != 0u) { J(mm6_l_about(m, r)); }
            if (--R(0x062C) == 0u) { pc = 0x804Au; continue; }
            if (--R(0x0615) == 0u) { pc = 0x8203u; continue; }
            pc = 0x8218u;
            continue;
        case 0x8149:                                  /* the jump: up, across, down */
            R(0x063E) = 0u;
            R(O_BOX + x) = 0x54u;
            r->y = 6u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x0Cu;
            /* fall through */
        case 0x815D:
            BH(0x815Du);
        case 0x8160:
            if (--R(0x0615) != 0u) { pc = 0x815Du; continue; }
            r->y = 3u;
            J(mm6_l_anim(m, r));
            R(0x058B) = 0x63u;
            R(0x05E7) = 0x2Bu;
            R(0x05FE) = 0xFDu;
            /* fall through */
        case 0x8179:
            BH(0x8179u);
        case 0x817C:
            J(bm_fall(m, r));
            if (!(R(0x11) & 1u)) { pc = 0x8179u; continue; }
            R(0xDC) = 0x5Au;
            /* fall through */
        case 0x8189:
            BH(0x8189u);
        case 0x818C:
            r->y = 8u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xA2u;
            R(0x09) = 0x9Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x12) & 1u)) { pc = 0x8189u; continue; }
            R(0x05E7) = 0xBBu;
            R(0x05FE) = 0xFCu;
            J(mm6_l_about(m, r));
            R(0xDC) = 0x5Bu;
            /* fall through */
        case 0x81B3:
            BH(0x81B3u);
        case 0x81B6:
            R(0x08) = 0xA2u;
            R(0x09) = 0x9Bu;
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(0xED) = RD(0x825Eu + r->y);
            R(0xEB) = RD(0x8260u + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u)) { pc = 0x81B3u; continue; }
            R(0x05E7) = 0x2Bu;
            R(0x05FE) = 0xFDu;
            /* fall through */
        case 0x81E2:
            BH(0x81E2u);
        case 0x81E5:
            J(bm_fall(m, r));
            if (!(R(0x11) & 1u)) { pc = 0x81E2u; continue; }
            pc = 0x804Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $91 (bank $31 $8288): his snowflake -- set at a place of pattern
 * $05B1 ($824E/$8256 by $05C8), $1C frames, then at Mega Man; gone off the
 * screen (or with him), one more in $0615 ------------------------------------- */
static int flake(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned p;
    for (;;) {
        switch (pc) {
        case 0x8288:
            J(mm6_l_init(m, r, 0x8288u));
            R(0xDC) = 0x59u;
            r->y = R(O_T0 + x);
            R(0x08) = RD(0x824Eu + r->y);
            R(0x09) = RD(0x8252u + r->y);
            R(0x0A) = RD(0x8256u + r->y);
            R(0x0B) = RD(0x825Au + r->y);
            r->y = R(O_T1 + x);
            p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
            R(O_X + x) = RD(p + r->y);
            p = (unsigned)R(0x0A) | ((unsigned)R(0x0B) << 8);
            R(O_Y + x) = RD(p + r->y);
            R(O_XHI + x) = R(0x0477);
            R(O_YHI + x) = 0u;
            R(O_T0 + x) = 0x1Cu;
            /* fall through */
        case 0x82C3:
            YH(0x82C3u, mm6_y_ea6a(m, r));
        case 0x82C6:
            if (--R(O_T0 + x) != 0u) { pc = 0x82C3u; continue; }
            r->y = 5u;
            J(mm6_l_anim(m, r));
            r->y = 0u;
            J(mm6_l_aim(m, r));
            R(O_ANGLE + x) = R(0x11);
            /* fall through */
        case 0x82DA:                                  /* JSR $82E5: a yield of its own */
            if (mm6_l_offscreen(m, r) || (R(0x03ED) & 0x80u)) {
                ++R(0x0615);
                DELETE();
            }
            YIELD(0x82DAu);
        case 0x82DD:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x82DAu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $92 (bank $31 $82FE): a sparkle behind his slide, $18 frames ---- */
static int sparkle(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x82FE:
        J(mm6_l_init(m, r, 0x82FEu));
        R(O_T0 + x) = 0x18u;
        r->y = 8u;
        r->a = 3u;
        J(mm6_l_place(m, r, 2));
        R(O_FLAGS + x) = R(0x03BF);
        YIELD(0x8313u);
    case 0x8316:
        if (--R(O_T0 + x) != 0u) { YIELD(0x8313u); }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

const Mm6CodeAt mm6_blizzard_code[] = {
    { 0x31, 0x8006, 0x823E, blizzard_man },
    { 0x31, 0x8288, 0x82F7, flake },
    { 0x31, 0x82FE, 0x831D, sparkle },
    { 0x30, 0x8006, 0x80C1, launcher },
    { 0x30, 0x80C8, 0x8124, bomb },
    { 0x30, 0x812B, 0x817A, bouncer },
    { 0x3B, 0x870A, 0x875D, pacer },
    { 0x30, 0x8A17, 0x8B0C, ice_block },
    { 0x30, 0x8B1D, 0x8B31, linger },
    { 0x30, 0x8B38, 0x8C1F, turret },
    { 0x30, 0x8234, 0x8311, gunner },
    { 0x30, 0x8705, 0x8842, block },
    { 0x30, 0x9C4C, 0x9CB8, cannon },
    { 0x30, 0x9CBF, 0x9D28, snowball },
};
const unsigned mm6_blizzard_ncode = sizeof mm6_blizzard_code / sizeof mm6_blizzard_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
int mm6_blizzard_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x8411:                                      /* $398416: the checkpoint at screen $0D */
        r->a = 0x0Du;
        if (R(0x57) == 0x0Du) {
            R(0x0684) = 0x0Du;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    case 0x8434:                                      /* an exit taken on screen $0E: thread 3 started */
        if (!m->screen_c) { return 0; }
        r->a = R(0x57);
        if (r->a != 0x0Eu) { return 0; }
        r->x = 3u;
        J(mm6_thread_create(m, 3u));
        r->y = RD(0xC632u + 3u);
        r->a = RD(0xC683u + 3u);
        return 0;
    case 0x8449:                                      /* the rising floor's end: its split off, thread 2 stopped */
        r->a = R(0x71);
        if (r->a == 0u) { return 0; }
        r->a = R(0x56);
        if (r->a != 0u) { return 0; }
        R(0x71) = 0u;
        R(0x067B) = 0u;
        R(0x067A) = 0u;
        R(0xF4) = 0u;
        R(0x069E) = 0x1Cu;
        r->x = R(0x8F);                               /* (as $3982BE left them) */
        r->y = (uint8_t)(R(0x0624u + r->x) + 1u);
        J(mm6_palette(m, 0x1Cu, r->x, r->y));
        r->y = 2u;
        mm6_thread_kill(m, 2u);                       /* $C5F0 */
        r->a = 0u;
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_blizzard_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    (void)m; (void)x; (void)pc; (void)next;
    return -1;
}

/* ---- $3ED4BB (thread 2 by $C5C7 entry 3, from $398434): the rising and
 * sinking floor -- $0673 swings 9-$3C by $0678 every second frame, $067B its
 * offset ($0673 - $0A); Mega Man carried on it ($064B 6, or odd) ------------ */
int mm6_blizzard_thread(Mm6Machine *m, uint8_t t, uint16_t pc)
{
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0xD4BB:
            R(0x0672) = 0x2Fu;
            R(0x0677) = 1u;
            R(0x0673) = 9u;
            R(0x0674) = 0x7Fu;
            R(0xDC) = 0x41u;
            R(0x0678) = 1u;
            ++R(0xF4);
            /* fall through */
        case 0xD4DA:
            R(0x067A) = 0u;
            if (!(R(0x03E5) & 0x80u) && !(R(0xF3) & 1u) && (R(0x8F) & 0x80u)) {
                R(0x067A) = R(0x0678);
                a = R(0x064B);
                if (a == 6u || (a & 1u)) { R(0x04CB) = (uint8_t)(R(0x067A) + R(0x04CB)); }
                a = (uint8_t)(R(0x0673) + R(0x0678));
                R(0x0673) = a;
                if (a >= 0x3Cu) {
                    R(0x0678) = 0xFFu;
                    R(0xDC) = 0x40u;
                }
                if (a < 9u) {
                    R(0x0678) = 1u;
                    R(0xDC) = 0x41u;
                }
                R(0x067B) = (uint8_t)(R(0x0673) - 0x0Au);
            }
            MM6_JSR(m, mm6_yield(m, 1u));             /* JSR $C62B at $D536 */
            m->tpc[t] = 0xD539u;
            return 1;
        case 0xD539:
            pc = 0xD4DAu;
            continue;
        default:
            return 0;
        }
    }
}
