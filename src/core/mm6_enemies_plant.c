/* mm6_enemies_plant.c -- Plant Man's stage's enemies ($51 = 2;
 * docs/MM456_PORT_PLAN.md, R4), transcribed from banks $29/$2A and $30/$31
 * over mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $5B (bank $30 $9F16): a seed, drifting by $03CE (one of
 * $9F3E by the random number), a step every second frame ---------------------- */
static int seed(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9F16:
            J(mm6_l_init(m, r, 0x9F16u));
            R(0x08) = 0x38u;
            R(0x09) = 0x9Fu;
            J(mm6_l_pick(m, r));
            R(O_ANGLE + x) = RD(0x9F3Eu + r->y);
            /* fall through */
        case 0x9F2A:
            YH(0x9F2Au, mm6_y_ea6a(m, r));
        case 0x9F2D:
            YH(0x9F2Du, mm6_y_ea6a(m, r));
        case 0x9F30:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            pc = 0x9F2Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $61 (bank $29 $836A): the flower -- 30 frames hidden, four
 * seeds ($5B) out of it a volley, then it flies at Mega Man, turning a
 * step every ten frames -------------------------------------------------------- */

/* $29842E: the flips by the angle ($844A), its angle left in A (0, 8). */
static void flower_flip(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(0xDC) = 0x48u;
    r->a = R(O_ANGLE + x);
    if (r->a == 0u || r->a == 8u) { return; }
    r->y = r->a;
    r->a = RD(0x844Au + r->y);
    R(O_FLAGS + x) = r->a;
}

static int flower(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x836A:
            J(mm6_l_init(m, r, 0x836Au));
            R(O_FLAGS + x) = 1u;
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x8377:
            YH(0x8377u, mm6_y_ea6a(m, r));
        case 0x837A:
            if (--R(O_T0 + x) != 0u) { pc = 0x8377u; continue; }
            R(O_DMG + x) = 0x13u;
            R(O_T0 + x) = 4u;
            /* fall through */
        case 0x8389:
            YH(0x8389u, mm6_y_ea6a(m, r));
        case 0x838C:
            YH(0x838Cu, mm6_y_ea6a(m, r));
        case 0x838F:
            YH(0x838Fu, mm6_y_ea6a(m, r));
        case 0x8392:
            YH(0x8392u, mm6_y_ea6a(m, r));
        case 0x8395:
            r->y = 0x5Bu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = RD(0x8443u + R(O_T0 + r->y));
                r->y = R(0x8F);
                J(mm6_l_place(m, r, 2));
            }
            r->x = x = R(0x8F);
            if (--R(O_T0 + x) != 0u) { pc = 0x8389u; continue; }
            R(0xDC) = 0x53u;
            R(O_FLAGS + x) = 0u;
            J(mm6_l_face(m, r));
            R(O_ANGLE + x) = 8u;
            r->y = 0x1Bu;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x83CC:
            YH(0x83CCu, mm6_y_e9d3(m, r));
        case 0x83CF:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x83CCu; continue; }
            r->y = 0x1Cu;
            J(mm6_l_anim(m, r));
            R(0xDC) = 0x48u;
            r->y = 0u;
            J(mm6_l_aim(m, r));
            R(O_ANGLE + x) = R(0x11);
            J(flower_flip(m, r));
            R(O_T5 + x) = r->a;
            R(O_T0 + x) = 0x0Au;
            R(O_T4 + x) = 0u;
            /* fall through */
        case 0x83FC:
            YH(0x83FCu, mm6_y_e9d3(m, r));
        case 0x83FF:
            r->y = RD(0x8448u + R(O_T4 + x));
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x83FCu; continue; }
            YH(0x840Eu, mm6_y_e9d3(m, r));
        case 0x8411:
            R(O_T0 + x) = 0x0Au;
            R(O_T4 + x) = 0u;
            J(mm6_l_turn(m, (r->y = 0u, r)));
            J(flower_flip(m, r));
            if (R(O_ANGLE + x) != R(O_T5 + x)) { ++R(O_T4 + x); }
            pc = 0x83FCu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $60 (bank $29 $8286): the hopper -- sits a while ($8331 by the
 * random number), then leaps at Mega Man; lands, sits again ------------------ */

/* $298348: behind the scenery on the tile classes 6 and 7. */
static void behind(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    r->a = R(0x11);
    if (r->a == 6u || r->a == 7u) {
        R(O_FLAGS + x) |= 0x20u;
    } else {
        R(O_FLAGS + x) &= 0xDFu;
    }
    r->a = R(O_FLAGS + x);
}

static int hopper(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8286:
            J(mm6_l_init(m, r, 0x8286u));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x828C:
            r->y = 0x17u;
            J(mm6_l_anim(m, r));
            R(O_BOX + x) = 0x28u;
            R(0x08) = 0x2Eu;
            R(0x09) = 0x83u;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x8331u + r->y);
            /* fall through */
        case 0x82A7:
            YH(0x82A7u, mm6_y_e9d3(m, r));
        case 0x82AA:
            R(0x08) = 0x38u;
            R(0x09) = 0x83u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            J(behind(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x82A7u; continue; }
            J(mm6_l_face(m, r));
            R(O_T2 + x) = 0xBDu;
            R(O_T3 + x) = 0xFCu;
            r->y = 0x18u;
            J(mm6_l_anim(m, r));
            R(0xDC) = 0x54u;
            R(O_BOX + x) = 0x29u;
            /* fall through */
        case 0x82E9:
            YH(0x82E9u, mm6_y_e9d3(m, r));
        case 0x82EC:
            R(0x08) = 0x38u;
            R(0x09) = 0x83u;
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(0xEB) = RD(0x8334u + r->y);
            R(0xED) = RD(0x8336u + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            J(behind(m, r));
            if ((R(0x11) & 1u) && !(R(O_T2 + x) & 1u)) {
                R(0xDC) = 0x4Cu;
                pc = 0x828Cu;
                continue;
            }
            if (R(0x12) & 1u) { J(mm6_l_about(m, r)); }
            pc = 0x82E9u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $62 (bank $29 $8462): a flier going straight at speed $0A -------- */
static int flier(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    switch (pc) {
    case 0x8462:
        J(mm6_l_init(m, r, 0x8462u));
        J(mm6_l_face(m, r));
        YH(0x8468u, mm6_y_e9d3(m, r));
    case 0x846B:
        r->y = 0x0Au;
        J(mm6_l_speed_move(m, r));
        YH(0x8468u, mm6_y_e9d3(m, r));
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $70 (bank $29 $8479): the carrier -- walks until near Mega
 * Man, sets down an item ($8599 by the random number) and flies off up ----- */

/* $298577: its item gone (taken): its own entry taken for good. */
static void carried(Mm6Machine *m, Mm6Regs *r)
{
    r->y = R(O_T1 + r->x);
    r->a = R(O_TYPE + r->y);
    if (r->a != 0u) { return; }
    J(mm6_l_taken(m, r));
}

static int carrier(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8479:
            J(mm6_l_init(m, r, 0x8479u));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x847F:
            YH(0x847Fu, mm6_y_ea6a(m, r));
        case 0x8482:
            r->y = 4u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x85u;
            R(0x09) = 0x85u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u)) { pc = 0x847Fu; continue; }
            r->y = R(O_ANGLE + x);
            R(0x00) = RD(0x8583u + r->y);
            R(0x11) = 0u;
            R(0x01) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) & 1u) { R(O_T3 + x) = 0xFDu; }
            R(0x00) = 0x22u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x847Fu; continue; }
            r->y = 0x60u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x30u;
            /* fall through */
        case 0x84CD:
            YH(0x84CDu, mm6_y_ea6a(m, r));
        case 0x84D0:
            if (--R(O_T0 + x) != 0u) { pc = 0x84CDu; continue; }
            R(0x08) = 0x95u;
            R(0x09) = 0x85u;
            J(mm6_l_pick(m, r));
            r->y = RD(0x8599u + r->y);
            J((void)mm6_l_new(m, r));                 /* (the carry not tested) */
            R(O_T3 + r->x) = 0xFDu;
            r->y = R(0x8F);
            R(O_T1 + r->y) = r->x;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->y = 4u;
            J(mm6_l_speeds(m, r));
            R(O_T5 + r->x) = R(0xED);
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x850E:
            YH(0x850Eu, mm6_y_ea6a(m, r));
        case 0x8511:
            J(carried(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x850Eu; continue; }
            r->y = 0x62u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x84u;
            /* fall through */
        case 0x8523:
            YH(0x8523u, mm6_y_ea6a(m, r));
        case 0x8526:
            J(carried(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8523u; continue; }
            r->y = 0x61u;
            J(mm6_l_anim(m, r));
            R(O_ANGLE + x) = 0u;
            R(O_T0 + x) = 6u;
            /* fall through */
        case 0x853D:
            YH(0x853Du, mm6_y_ea6a(m, r));
        case 0x8540:
            J(carried(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x853Du; continue; }
            R(0xDC) = 0x37u;
            YIELD(0x854Cu);
        case 0x854F:
            J(carried(m, r));
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            if (R(O_YHI + x) == 0u) { YIELD(0x854Cu); }
            R(O_FLAGS + x) = 1u;
            YIELD(0x8561u);
        case 0x8564:
            r->y = R(O_T1 + x);
            R(O_T0 + r->y) = 0xFFu;
            if (R(O_TYPE + r->y) != 0u) { YIELD(0x8561u); }
            J(mm6_l_taken(m, r));
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $59 (bank $29 $8006): the walker that rises, fires $5D and
 * lands -------------------------------------------------------------------------- */

/* $2980D4: its move over the terrain (probes $80E9), rising 2 a frame. */
static void walker_move(Mm6Machine *m, Mm6Regs *r)
{
    R(0x08) = 0xE9u;
    R(0x09) = 0x80u;
    r->y = 0u;
    J(mm6_l_speeds(m, r));
    R(0xEE) = 0xFEu;
    J(mm6_l_move_terrain(m, r));
}

static int walker(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8006:
            J(mm6_l_init(m, r, 0x8006u));
            /* fall through */
        case 0x8009:
            r->y = 0x11u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x8013:
            YH(0x8013u, mm6_y_ea1c(m, r));
        case 0x8016:
            J(mm6_l_face(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8013u; continue; }
            r->y = 0x15u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Fu;
            /* fall through */
        case 0x8028:
            YH(0x8028u, mm6_y_ea1c(m, r));
        case 0x802B:
            if (--R(O_T0 + x) != 0u) { pc = 0x8028u; continue; }
            r->y = 0x12u;
            J(mm6_l_anim(m, r));
            R(0xDC) = 0x49u;
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x803E:
            YH(0x803Eu, mm6_y_ea1c(m, r));
        case 0x8041:
            J(walker_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x803Eu; continue; }
            /* fall through */
        case 0x8049:
            YH(0x8049u, mm6_y_ea1c(m, r));
        case 0x804C:
            J(walker_move(m, r));
            if (!(R(0x12) & 1u) && !(R(0x11) & 1u) && R(O_Y + x) >= 0x20u) {
                R(0x00) = 8u;
                R(0x01) = 0u;
                r->y = 0u;
                J(mm6_l_near(m, r));
                if (R(0x11) == 0u) { pc = 0x8049u; continue; }
            }
            R(O_T0 + x) = 0x0Au;
            r->y = 0x11u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x807B:
            YH(0x807Bu, mm6_y_ea1c(m, r));
        case 0x807E:
            if (--R(O_T0 + x) != 0u) { pc = 0x807Bu; continue; }
            R(0xDC) = 0x4Au;
            r->y = 0x5Du;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->x = R(0x8F);
            }
            /* fall through */
        case 0x809D:
            YH(0x809Du, mm6_y_ea1c(m, r));
        case 0x80A0:
            R(0x08) = 0xE9u;
            R(0x09) = 0x80u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            R(0xEE) = 6u;
            J(mm6_l_move_terrain(m, r));
            if (!(R(0x11) & 1u)) { pc = 0x809Du; continue; }
            r->y = 0x14u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x1Au;
            R(0xDC) = 0x4Bu;
            /* fall through */
        case 0x80C9:
            YH(0x80C9u, mm6_y_ea1c(m, r));
        case 0x80CC:
            if (--R(O_T0 + x) != 0u) { pc = 0x80C9u; continue; }
            pc = 0x8009u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $5A (bank $29 $80FF): a fish leaping out of the water ($5E
 * its splash), up and back down to where it started ---------------------------- */
static int fish(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x80FF:
            J(mm6_l_init(m, r, 0x80FFu));
            if (R(0x51) != 2u) { J(mm6_palette(m, 0xE2u, r->x, r->y)); }
            R(0xDC) = 0x3Cu;
            r->y = 0x5Eu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            r->x = x = R(0x8F);
            R(O_T0 + x) = R(O_Y + x);
            R(O_ANGLE + x) = 0u;
            R(0x00) = (uint8_t)(R(0x04CB) - 0x20u);
            r->y = (uint8_t)((uint8_t)(R(O_Y + x) - R(0x00)) >> 4);
            R(O_T4 + x) = RD(0x81A1u + r->y);
            R(O_T5 + x) = RD(0x81B1u + r->y);
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x8153:
            YH(0x8153u, mm6_y_e9d3(m, r));
        case 0x8156:
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            if (!(R(O_T5 + x) & 0x80u)) { R(O_FLAGS + x) = 0x80u; }
            if (R(O_T0 + x) >= R(O_Y + x)) { pc = 0x8153u; continue; }
            R(O_Y + x) = R(O_T0 + x);
            R(0xDC) = 0x3Cu;
            r->y = 0x5Eu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $5F (bank $29 $81C7): the fishes' spring -- when Mega Man is
 * within $1C, a fish ($5A) out of it, again 90 frames after it is gone -------- */
static int spring(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x81C7:
            J(mm6_l_init(m, r, 0x81C7u));
            R(O_FLAGS + x) = 1u;
            pc = 0x81DAu;
            continue;
        case 0x81D2:
            YH(0x81D2u, mm6_y_ea6a(m, r));
        case 0x81D5:
            if (--R(O_T0 + x) != 0u) { pc = 0x81D2u; continue; }
            /* fall through */
        case 0x81DA:
            YH(0x81DAu, mm6_y_ea6a(m, r));
        case 0x81DD:
            R(0x00) = 0x1Cu;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x81DAu; continue; }
            /* fall through */
        case 0x81EC:
            YH(0x81ECu, mm6_y_ea6a(m, r));
        case 0x81EF:
            r->y = 0x5Au;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x81ECu; continue; }
            r->y = R(0x8F);
            R(O_T5 + r->y) = r->x;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            /* fall through */
        case 0x8203:
            YH(0x8203u, mm6_y_ea6a(m, r));
        case 0x8206:
            r->y = R(O_T5 + x);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x8203u; continue; }
            R(O_T0 + x) = 0x5Au;
            pc = 0x81D2u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $5D, $5E (bank $30 $9F4A, $9F69): the walker's shot's trail,
 * the fish's splash ------------------------------------------------------------- */
static int bits30(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9F4A:
        J(mm6_l_init(m, r, 0x9F4Au));
        J(mm6_l_flip(m, r));
        R(O_T0 + x) = 6u;
        YH(0x9F55u, mm6_y_ea6a(m, r));
    case 0x9F58:
        ++R(O_Y + x);
        if (--R(O_T0 + x) != 0u) { YH(0x9F55u, mm6_y_ea6a(m, r)); }
        DELETE();
    case 0x9F69:
        J(mm6_l_init(m, r, 0x9F69u));
        R(O_T0 + x) = 8u;
        YH(0x9F71u, mm6_y_ea6a(m, r));
    case 0x9F74:
        if (--R(O_T0 + x) != 0u) { YH(0x9F71u, mm6_y_ea6a(m, r)); }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $24 (bank $30 $8C73): the shelled one -- shut 90 frames (shots
 * turned back: $63), open 40 (it can be hurt), then it goes at Mega Man
 * 35 frames; its shell ($26) sits on it ---------------------------------------- */
static int shelled(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8C73:
            J(mm6_l_init(m, r, 0x8C73u));
            if (R(0x51) != 2u) { J(mm6_palette(m, 0x36u, r->x, r->y)); }
            r->y = 0x26u;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            R(O_T1 + r->x) = R(0x8F);
            r->x = x = R(0x8F);
            /* fall through */
        case 0x8C8F:
            R(O_BOX + x) = 0x0Du;
            R(O_DMG + x) = 0x63u;
            r->y = 0x88u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x5Au;
            /* fall through */
        case 0x8CA3:
            YH(0x8CA3u, mm6_y_ea95(m, r));
        case 0x8CA6:
            if (--R(O_T0 + x) != 0u) { pc = 0x8CA3u; continue; }
            r->y = 0x87u;
            J(mm6_l_anim(m, r));
            R(O_BOX + x) = 0x0Eu;
            R(O_DMG + x) = 0x13u;
            R(O_T0 + x) = 0x28u;
            /* fall through */
        case 0x8CBF:
            YH(0x8CBFu, mm6_y_e9d3(m, r));
        case 0x8CC2:
            if (--R(O_T0 + x) != 0u) { pc = 0x8CBFu; continue; }
            r->y = 0u;
            J(mm6_l_aim(m, r));
            R(O_ANGLE + x) = R(0x11);
            R(O_T0 + x) = 0x23u;
            /* fall through */
        case 0x8CD6:
            YH(0x8CD6u, mm6_y_e9d3(m, r));
        case 0x8CD9:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8CD6u; continue; }
            pc = 0x8C8Fu;
            continue;
        case 0x8CEF:                                  /* type $26: the shell, on its owner ($05C8) */
            J(mm6_l_init(m, r, 0x8CEFu));
            /* fall through */
        case 0x8D03:
            r->y = R(O_T1 + x);
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            YH(0x8D00u, mm6_y_ea6a(m, r));
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $58 (bank $30 $9EA5): the bud -- a charged shot opens it into a
 * platform ($50: stood on); another hit shuts it a moment ($0583 0, then
 * $90) ---------------------------------------------------------------------------- */
static int bud(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9EA5:
            J(mm6_l_init(m, r, 0x9EA5u));
            /* fall through */
        case 0x9EA8:
            YH(0x9EA8u, mm6_y_ea6a(m, r));
        case 0x9EAB:
            if (R(O_HIT + x) & 0x10u) {
                r->y = 0x32u;
                J(mm6_l_anim(m, r));
                R(O_T0 + x) = 2u;
                pc = 0x9EC4u;
                continue;
            }
            if (R(O_HIT + x) != 0u) {
                R(0x056C) = 0u;
                YH(0x9EEBu, mm6_y_ea6a(m, r));
            }
            pc = 0x9EA8u;
            continue;
        case 0x9EC4:
            YH(0x9EC4u, mm6_y_ea6a(m, r));
        case 0x9EC7:
            if (--R(O_T0 + x) != 0u) { pc = 0x9EC4u; continue; }
            r->y = 0x0Du;
            J(mm6_l_anim(m, r));
            R(O_BOX + x) = 0x25u;
            /* fall through */
        case 0x9ED6:
            R(O_DMG + x) = 0x50u;
            R(O_HIT + x) = 0u;
            YH(0x9EE0u, mm6_y_ea6a(m, r));
        case 0x9EE3:
            pc = 0x9ED6u;
            continue;
        case 0x9EEE:
            R(0x056C) = 0u;
            YH(0x9EF3u, mm6_y_ea6a(m, r));
        case 0x9EF6:
            R(O_DMG + x) = 0u;
            R(O_T0 + x) = 8u;
            /* fall through */
        case 0x9F00:
            YH(0x9F00u, mm6_y_ea6a(m, r));
        case 0x9F03:
            if (--R(O_T0 + x) != 0u) { pc = 0x9F00u; continue; }
            R(O_DMG + x) = 0x90u;
            pc = 0x9EA8u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $54 (bank $30 $9D33): the frog -- hops (probes $9E77) at
 * random lengths ($9E75), on the water's surface ($11 = $11) it drops two
 * logs ($57); its tongue's shot ($55) out when grounded -------------------------- */

/* $309E61: the move over the terrain, falling. */
static void frog_move(Mm6Machine *m, Mm6Regs *r)
{
    R(0x08) = 0x77u;
    R(0x09) = 0x9Eu;
    R(0xED) = 0u;
    R(0xEB) = 0u;
    J(mm6_l_fall_terrain(m, r, 0x2Au));
}

/* $309DF7: landed: on the water ($11 = $11) a hop ($FB) and two of $57 at
 * its block; else stopped ($0624 = 1).  Then the landing pose, 8 frames. */
static void frog_land(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    if (R(0x11) != 0x11u) {
        R(O_T5 + r->x) = 1u;
    } else {
        R(O_T3 + r->x) = 0xFBu;
        R(O_T2 + r->x) = 0u;
        r->y = 0x57u;
        J(c = mm6_l_new(m, r));
        if (!c) {
            r->y = R(0x8F);
            R(O_X + r->x) = (uint8_t)(R(O_X + r->y) & 0xF0u);
            R(O_XHI + r->x) = R(O_XHI + r->y);
            R(O_Y + r->x) = (uint8_t)(R(O_Y + r->y) + 0x0Fu);
            r->y = 0x57u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_X + r->x) = (uint8_t)((R(O_X + r->y) & 0xF0u) + 0x10u);
                R(O_XHI + r->x) = R(O_XHI + r->y);
                R(O_Y + r->x) = (uint8_t)(R(O_Y + r->y) + 0x0Fu);
            }
        }
    }
    r->x = R(0x8F);
    r->y = 8u;
    J(mm6_l_anim(m, r));
    R(O_T1 + r->x) = 8u;
}

static int frog(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9D33:
            J(mm6_l_init(m, r, 0x9D33u));
            if (R(0x51) != 2u) { J(mm6_palette(m, 0x7Du, r->x, r->y)); }
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x9D46:
            J(mm6_l_face(m, r));
            R(0x08) = 0x73u;
            R(0x09) = 0x9Eu;
            J(mm6_l_pick(m, r));
            R(O_T0 + x) = RD(0x9E75u + r->y);
            /* fall through */
        case 0x9D5A:
            YH(0x9D5Au, mm6_y_e9d3(m, r));
        case 0x9D5D:
            J(frog_move(m, r));
            if (R(O_T5 + x) == 0u && (R(0x11) & 1u) && !(R(O_T3 + x) & 0x80u)) {
                J(frog_land(m, r));
                pc = 0x9D73u;
                continue;
            }
            pc = 0x9D85u;
            continue;
        case 0x9D73:
            YH(0x9D73u, mm6_y_e9d3(m, r));
        case 0x9D76:
            if (--R(O_T0 + x) == 0u) {
                r->y = 0x0Au;
                J(mm6_l_anim(m, r));
                pc = 0x9D97u;
                continue;
            }
            if (--R(O_T1 + x) != 0u) { pc = 0x9D73u; continue; }
            r->y = 7u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9D85:
            if (--R(O_T0 + x) != 0u) { pc = 0x9D5Au; continue; }
            r->y = 9u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9D97:
            YH(0x9D97u, mm6_y_e9d3(m, r));
        case 0x9D9A:
            r->y = 0x55u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 0x15u;
                J(mm6_l_place(m, r, 0));
                R(O_T0 + r->y) = r->x;
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->x = x = R(0x8F);
                R(O_T4 + x) = 5u;
                pc = 0x9DB9u;
                continue;
            }
            pc = 0x9DC6u;
            continue;
        case 0x9DB9:
            YH(0x9DB9u, mm6_y_e9d3(m, r));
        case 0x9DBC:
            if (R(O_T4 + x) == 0u) { pc = 0x9DCDu; continue; }
            if (--R(O_T4 + x) != 0u) { pc = 0x9DCDu; continue; }
            /* fall through */
        case 0x9DC6:
            r->x = x = R(0x8F);
            r->y = 7u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9DCD:
            J(frog_move(m, r));
            if (R(O_T5 + x) == 0u && (R(0x11) & 1u)) {
                J(frog_land(m, r));
                pc = 0x9DDEu;
                continue;
            }
            pc = 0x9DEBu;
            continue;
        case 0x9DDE:
            YH(0x9DDEu, mm6_y_e9d3(m, r));
        case 0x9DE1:
            if (--R(O_T1 + x) != 0u) { pc = 0x9DDEu; continue; }
            r->y = 7u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9DEB:
            r->y = R(O_T0 + x);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x9DB9u; continue; }
            pc = 0x9D46u;
            continue;
        case 0x9E8D:                                  /* type $55: its shot */
            J(mm6_l_init(m, r, 0x9E8Du));
            R(0xDC) = 0x42u;
            YH(0x9E94u, mm6_y_ea6a(m, r));
        case 0x9E97:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            YH(0x9E94u, mm6_y_ea6a(m, r));
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $56, $57 (bank $3B $967C, $9620): nothing; a marker kept 24
 * frames while on the screen ----------------------------------------------------- */
static int markers(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t a;
    switch (pc) {
    case 0x967C:
        DELETE();
    case 0x9620:
        J(mm6_l_init(m, r, 0x9620u));
        R(O_T0 + x) = 0x18u;
        YIELD(0x9628u);
    case 0x962B:
        a = (uint8_t)(R(O_X + x) - R(0xF7));
        if (a < 8u || a >= 0xF8u) { DELETE(); }
        if (--R(O_T0 + x) == 0u) { DELETE(); }
        YIELD(0x9628u);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- the big one of screens 8 and $0E (types $50-$53, bank $3B $9685-
 * $996E): drawn in the background, moved by its scroll $069D (the IRQ
 * split at line $C1: $0677 = 7), its parts slots 8 (the body: type $50),
 * 9 (the nose $51: pushed back by the buster), 10 (the mouth $52: its
 * energy) and 11 (the tongue $53: shots $14 fanned out, or a lunge) ------------- */

/* $3B979B: the parts' X by the scroll ($0491: not while lunging). */
static void big_place(Mm6Machine *m)
{
    R(0x048E) = (uint8_t)(0xACu - R(0x069D));
    R(0x048F) = (uint8_t)(0xC8u - R(0x069D));
    R(0x0490) = (uint8_t)(0xACu - R(0x069D));
    if (R(0x05BC) != 1u) { R(0x0491) = (uint8_t)(0xBFu - R(0x069D)); }
}

static int big_body(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned s;
    for (;;) {
        switch (pc) {
        case 0x9685:
            J(mm6_l_init(m, r, 0x9685u));
            R(0x0477) = R(0x57);
            R(0x0478) = R(0x57);
            R(0x0479) = R(0x57);
            R(0x047A) = R(0x57);
            R(O_X + x) = 0xACu;
            R(O_Y + x) = 0x8Au;
            ++r->x;
            r->y = 0x51u;
            mm6_far(m, 0x96A3u, r);
            R(O_Y + r->x) = 0xB5u;
            R(0x03C0) = 1u;
            ++r->x;
            r->y = 0x52u;
            mm6_far(m, 0x96B4u, r);
            R(O_Y + r->x) = 0x92u;
            ++r->x;
            r->y = 0x53u;
            mm6_far(m, 0x96C0u, r);
            R(O_Y + r->x) = 0x9Du;
            R(0x05BC) = 0u;
            J(big_place(m));
            /* fall through */
        case 0x96D1:
            R(0x99) = 0u;                             /* $D430 (A = 0): his pads off */
            R(0x40) &= 0x40u;
            R(0x42) = 0u;
            R(0x9A) = 0u;
            YIELD(0x96D6u);
        case 0x96D9:
            if (R(0x05B1) != 0u) { pc = 0x96D1u; continue; }
            r->y = R(0x57);
            R(O_T0 + x) = r->y == 8u ? 0x41u : 0x47u;
            R(O_T1 + x) = 0x44u;
            R(O_T4 + x) = 3u;
            do {                                      /* its colours up, 4 frames a step */
                J(mm6_wait(m, 4u));
                J(mm6_palette(m, R(O_T0 + x), x, r->y));
                J(mm6_palette(m, R(O_T1 + x), x, r->y));
                ++R(O_T0 + x);
                ++R(O_T1 + x);
            } while (--R(O_T4 + x) != 0u);
            /* fall through */
        case 0x9711:
            r->x = 9u;
            r->y = 0u;
            R(0x03C0) = 0u;
            J(mm6_anim_set(m, 9u, 0u));
            R(0x05B9) = 0x5Au;
            /* fall through */
        case 0x9720:
            if (R(0x048E) >= 0x40u) {
                s = (unsigned)R(0x05E7) + 0x40u;
                R(0x05E7) = (uint8_t)s;
                R(0x069D) = (uint8_t)(R(0x069D) + (s >> 8));
            }
            J(big_place(m));
            YIELD(0x973Bu);
        case 0x973E:
            if (--R(0x05B9) == 0u) { pc = 0x9783u; continue; }
            if (R(0x048E) >= R(0x0486)) { pc = 0x9720u; continue; }
            r->x = 9u;
            r->y = 1u;
            J(mm6_anim_set(m, 9u, 1u));
            R(0x03C0) = 0u;
            /* fall through */
        case 0x975A:
            if (R(0x048E) < 0xB0u) {
                s = (unsigned)R(0x05E7) + 0xC0u;
                R(0x05E7) = (uint8_t)s;
                R(0x069D) = (uint8_t)(R(0x069D) + 0xFFu + (s >> 8));
            }
            J(big_place(m));
            YIELD(0x9775u);
        case 0x9778:
            if (R(0x048E) < R(0x0486)) { pc = 0x975Au; continue; }
            pc = 0x9711u;
            continue;
        case 0x9783:
            R(0x05BC) = (uint8_t)((R(0xDF) & 1u) + 1u);
            /* fall through */
        case 0x978D:
            J(big_place(m));
            YIELD(0x9790u);
        case 0x9793:
            if (R(0x05BC) != 0u) { pc = 0x978Du; continue; }
            pc = 0x9711u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

static int big_nose(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t a;
    switch (pc) {
    case 0x97CD:
        J(mm6_l_init(m, r, 0x97CDu));
        R(O_FLAGS + x) = 1u;
        YIELD(0x97D5u);
    case 0x97D8:
        a = R(O_HIT + x);
        if (a == 0u) { YIELD(0x97D5u); }
        R(0x0575) = 0u;
        if ((a & 0xF0u) != 0x10u) { YIELD(0x97D5u); }
        if (R(0x048E) < R(0x0486)) {
            if (R(0x048E) >= 0x40u) { R(0x069D) = (uint8_t)(R(0x069D) + 4u); }
        } else if (R(0x048E) < 0xB0u) {
            R(0x069D) = (uint8_t)(R(0x069D) - 4u);
        }
        YIELD(0x97D5u);
    default:
        return MM6_OBJ_NONE;
    }
}

static int big_mouth(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9822:
        J(mm6_l_init(m, r, 0x9822u));
        R(O_T0 + x) = 0u;
        /* fall through */
    case 0x9863:
        if (R(O_HIT + x) != 0u) {
            R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
            R(O_HIT + x) = 0u;
            R(0xDC) = 0x35u;
            R(O_HP + x) = (uint8_t)(R(O_HP + x) - R(0x00));
            if (R(O_HP + x) & 0x80u) {
                R(0x03A8) = 0u;                       /* beaten: the other parts gone */
                R(0x03A9) = 0u;
                R(0x03AB) = 0u;
                R(0x058D) = 0u;
                R(0x03C1) = 1u;
                J(mm6_palette(m, 0x38u, x, r->y));
                r->y = 0x7Fu;
                r->x = R(0x8F);
                mm6_far(m, 0x9882u, r);
                R(O_T0 + r->x) = R(0x57) == 8u ? 5u : 3u;
                R(O_T1 + r->x) = 0x15u;
                DONE(0x15u);
            }
            R(O_T0 + x) = 4u;
            J(mm6_palette(m, 0x37u, x, r->y));
        }
        if (R(O_T0 + x) != 0u && --R(O_T0 + x) == 0u) {
            J(mm6_palette(m, 0x38u, x, r->y));
        }
        YIELD(0x9860u);
    default:
        return MM6_OBJ_NONE;
    }
}

static int big_tongue(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x98A1:
            J(mm6_l_init(m, r, 0x98A1u));
            /* fall through */
        case 0x98A4:
            r->x = x = R(0x8F);
            r->y = 2u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0u;
            YIELD(0x98B0u);
        case 0x98B3:
            if (R(O_T0 + x) == 0u) { YIELD(0x98B0u); }
            if (R(O_T0 + x) == 1u) { pc = 0x9909u; continue; }
            r->y = 6u;
            r->x = 0x0Au;
            J(mm6_l_anim(m, r));
            r->x = 0x0Au;
            R(0x063E) = 0x0Au;
            R(O_ANGLE + 0x0Au) = 0x0Au;
            /* fall through */
        case 0x98CD:
            r->y = 0x14u;
            J((void)mm6_l_new(m, r));                 /* (the carry not tested) */
            R(O_T1 + r->x) = 7u;
            r->y = R(0x063E);
            r->a = 3u;
            J(mm6_l_place(m, r, 1));
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            R(0x063C) = 8u;
            YIELD(0x98EAu);
        case 0x98ED:
            if (--R(0x063C) != 0u) { YIELD(0x98EAu); }
            r->x = R(0x063E);
            ++R(O_ANGLE + r->x);
            if (R(O_ANGLE + r->x) != 0x0Fu) { pc = 0x98CDu; continue; }
            r->y = 5u;
            r->x = 0x0Au;
            J(mm6_l_anim(m, r));
            pc = 0x98A4u;
            continue;
        case 0x9909:
            r->x = x = R(0x8F);
            r->y = 3u;
            J(mm6_l_anim(m, r));
            R(O_ANGLE + x) = 0x0Cu;
            if ((uint8_t)(R(0x048E) - R(0x0486)) < 0x80u) { --R(O_ANGLE + x); }
            R(O_T2 + x) = R(O_X + x);
            R(O_T3 + x) = R(O_Y + x);
            R(O_T1 + x) = R(0x0486);
            /* fall through */
        case 0x9935:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            YIELD(0x993Au);
        case 0x993D:
            if (R(O_X + x) >= R(O_T1 + x)) { pc = 0x9935u; continue; }
            R(O_ANGLE + x) = (uint8_t)((R(O_ANGLE + x) + 8u) & 0x0Fu);
            /* fall through */
        case 0x9950:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            YIELD(0x9955u);
        case 0x9958:
            if (R(O_X + x) < R(O_T2 + x)) { pc = 0x9950u; continue; }
            R(O_X + x) = R(O_T2 + x);
            R(O_Y + x) = R(O_T3 + x);
            pc = 0x98A4u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $7F (bank $3B $9539): the big one's end -- blasts ($25) around
 * it and its colours down, 17 frames apart ($3B9591 keeps its return
 * address in $060D/$0624 over its frames), then its text ($05C8: the
 * background behind it drawn again, far $00) ------------------------------------ */

/* The calls from $953E to $956E, in order (their targets). */
static const uint16_t g_big_end[] = {
    0x95E1, 0x95AF, 0x9591, 0x95AF, 0x9591, 0x95E1, 0x95AF, 0x9591, 0x95AF, 0x9591,
    0x95E1, 0x95AF, 0x9591, 0x95AF, 0x9591, 0x95E1, 0x9591,
};

static int big_end(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned i;
    int c;
    uint16_t site;
    switch (pc) {
    case 0x9539:
        R(O_T2 + x) = 5u;
        site = 0x953Eu;
        break;
    case 0x95A1:
        if ((int8_t)--R(O_T3 + x) >= 0) { YIELD(0x959Eu); }
        site = (uint16_t)(((R(O_T5 + x) << 8) | R(O_T4 + x)) + 1u);
        break;
    default:
        return MM6_OBJ_NONE;
    }
    for (;;) {
        i = (unsigned)(site - 0x953Eu) / 3u;
        if (site >= 0x9571u) { break; }
        switch (g_big_end[i]) {
        case 0x95E1: {                                /* the colours down by $05B1's bits */
            m->sp = (uint8_t)(m->sp - 2u);
            R(0x04) = R(O_T0 + x);
            R(0x05) = 3u;
            do {
                c = R(0x04) & 1u;
                R(0x04) >>= 1;
                if (c) {
                    r->y = R(0x05);
                    r->x = RD(0x95FEu + r->y);
                    J(mm6_fade_sub(m, r->x));
                }
            } while ((int8_t)--R(0x05) >= 0);
            r->x = R(0x8F);
            m->sp = (uint8_t)(m->sp + 2u);
            break;
        }
        case 0x95AF: {                                /* a blast ($25) about it */
            m->sp = (uint8_t)(m->sp - 2u);
            r->y = R(O_T2 + x);
            --R(O_T2 + x);
            R(0x04) = (uint8_t)(R(O_X + x) + RD(0x9527u + r->y));
            R(0x05) = (uint8_t)(R(O_Y + x) + RD(0x952Du + r->y));
            r->y = 0x25u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_XHI + r->x) = R(0x57);
                R(O_X + r->x) = R(0x04);
                R(O_Y + r->x) = R(0x05);
            }
            r->x = R(0x8F);
            m->sp = (uint8_t)(m->sp + 2u);
            break;
        }
        case 0x9591:                                  /* 17 frames */
            R(O_T4 + x) = (uint8_t)(site + 2u);
            R(O_T5 + x) = (uint8_t)((site + 2u) >> 8);
            R(O_T3 + x) = 0x10u;
            YIELD(0x959Eu);
        }
        site = (uint16_t)(site + 3u);
    }
    /* $9571 */
    r->a = R(O_T1 + x);
    if (r->a != 0u) {
        R(0x0682) = r->a;
        mm6_far(m, 0x9579u, r);
    }
    if (R(0x51) != 0x0Fu) { R(0x069D) = 0u; }
    DELETE();
}

/* ---- type $14 (bank $30 $8312): a shot on its angle at speed $05C8 --------- */
static int shot14(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x8312:
        J(mm6_l_init(m, r, 0x8312u));
        R(0xDC) = 0x42u;
        YH(0x8319u, mm6_y_e9d3(m, r));
    case 0x831C:
        r->y = R(O_T1 + x);
        J(mm6_l_speed_move(m, r));
        YH(0x8319u, mm6_y_e9d3(m, r));
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $25 (bank $30 $8C49): a small blast, 17 frames -------------------- */
static int blast(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x8C36:                                      /* (R6) type $7A: the same, silent (a broken block's) */
    case 0x8C49:
        R(0x0458u + x) = 0x24u;
        r->y = 0x85u;
        J(mm6_l_anim(m, r));
        if (pc == 0x8C49u) { R(0xDC) = 0x36u; }
        R(O_DMG + x) = R(O_T2 + x);
        R(O_T5 + x) = 0x11u;
        YH(0x8C62u, mm6_y_ea6a(m, r));
    case 0x8C65:
        if (--R(O_T5 + x) != 0u) { YH(0x8C62u, mm6_y_ea6a(m, r)); }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

const Mm6CodeAt mm6_plant_code[] = {
    { 0x30, 0x9F16, 0x9F37, seed },
    { 0x29, 0x836A, 0x8442, flower },
    { 0x29, 0x8286, 0x8363, hopper },
    { 0x29, 0x8462, 0x8472, flier },
    { 0x29, 0x8479, 0x8582, carrier },
    { 0x29, 0x8006, 0x80E8, walker },
    { 0x29, 0x80FF, 0x8190, fish },
    { 0x29, 0x81C7, 0x8214, spring },
    { 0x30, 0x9F4A, 0x9F7B, bits30 },
    { 0x30, 0x8C73, 0x8D08, shelled },
    { 0x30, 0x9EA5, 0x9F0F, bud },
    { 0x30, 0x9D33, 0x9E9E, frog },
    { 0x3B, 0x9620, 0x9640, markers },
    { 0x3B, 0x967C, 0x967C, markers },
    { 0x3B, 0x9685, 0x97C6, big_body },
    { 0x3B, 0x97CD, 0x981B, big_nose },
    { 0x3B, 0x9822, 0x989A, big_mouth },
    { 0x3B, 0x98A1, 0x996E, big_tongue },
    { 0x3B, 0x9539, 0x95FD, big_end },
    { 0x30, 0x8312, 0x8325, shot14 },
    { 0x30, 0x8C49, 0x8C6C, blast },
    { 0x30, 0x8C36, 0x8C36, blast },
};
const unsigned mm6_plant_ncode = sizeof mm6_plant_code / sizeof mm6_plant_code[0];
