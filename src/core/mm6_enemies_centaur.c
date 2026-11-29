/* mm6_enemies_centaur.c -- Centaur Man's stage ($51 = 7; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $72 (bank $29 $91D8): the splash -- spawned (not from the
 * list: $03FC negative) its sound $3C, $1C frames; else gone at once ------------ */
static int splash(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x91D8:
            J(mm6_l_init(m, r, 0x91D8u));
            r->a = R(O_LIST + x);
            if (!(r->a & 0x80u)) { DELETE(); }
            R(0xDC) = 0x3Cu;
            R(O_T0 + x) = 0x1Cu;
            /* fall through */
        case 0x91E9:
            YH(0x91E9u, mm6_y_ea6a(m, r));
        case 0x91EC:
            if (--R(O_T0 + x) != 0u) { pc = 0x91E9u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $AB (bank $29 $91FA): the thrower -- walks ($E61A table 4)
 * with its crate ($AC at offset 3) till Mega Man is within $30; winds up
 * $0C frames, throws an $AD (offset $39; four out at most: $05B1), walks
 * on $12 frames, then $1E frames more --------------------------------------------- */
static int thrower(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x91FA:
            J(mm6_l_init(m, r, 0x91FAu));
            R(O_T0 + x) = 0u;
            J(mm6_l_face(m, r));
            r->y = 0xACu;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            /* fall through */
        case 0x9219:
            YH(0x9219u, mm6_y_e9d3(m, r));
        case 0x921C:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            R(0x00) = 0x30u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x9219u; continue; }
            if (R(O_T0 + x) == 4u) { pc = 0x9260u; continue; }
            r->y = 0x4Du;
            J(mm6_l_anim(m, r));
            R(O_T1 + x) = 0x0Cu;
            /* fall through */
        case 0x9241:
            YH(0x9241u, mm6_y_e9d3(m, r));
        case 0x9244:
            if (--R(O_T1 + x) != 0u) { pc = 0x9241u; continue; }
            r->y = 0xADu;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x9272u; continue; }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 0x39u;
            J(mm6_l_place(m, r, 0));
            r->x = x = R(0x8F);
            ++R(O_T0 + x);
            /* fall through */
        case 0x9260:
            R(O_T1 + x) = 0x12u;
            /* fall through */
        case 0x9265:
            YH(0x9265u, mm6_y_e9d3(m, r));
        case 0x9268:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T1 + x) != 0u) { pc = 0x9265u; continue; }
            /* fall through */
        case 0x9272:                                  /* (not a resume point) */
            r->x = x = R(0x8F);
            r->y = 0x4Cu;
            J(mm6_l_anim(m, r));
            R(O_T1 + x) = 0x1Eu;
            /* fall through */
        case 0x927E:
            YH(0x927Eu, mm6_y_e9d3(m, r));
        case 0x9281:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T1 + x) != 0u) { pc = 0x927Eu; continue; }
            pc = 0x9219u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $AC (bank $29 $9296): the thrower's crate -- at its offset 3,
 * its flips; gone with it ------------------------------------------------------ */
static int crate(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9296:
            J(mm6_l_init(m, r, 0x9296u));
            r->y = R(O_T0 + x);
            R(O_FLAGS + x) = R(O_FLAGS + r->y);
            /* fall through */
        case 0x92A2:
            YH(0x92A2u, mm6_y_ea6a(m, r));
        case 0x92A5:
            r->y = R(O_T0 + x);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->a = R(O_HP + r->y);
            if (!(r->a & 0x80u)) { pc = 0x92A2u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $AD (bank $29 $92BB): the thrown one -- falls ($93F6's
 * probes), then hops about ($93CE by the random number: $93D6/$93DE its
 * leap, $93E6/$93EE the speeds) $2C x its count frames; the explosion ($17)
 * when its energy runs out, a splash ($72) in the water (class 8), gone
 * with its thrower ------------------------------------------------------------- */

/* $299EDA: off the screen deleted; the hit's damage (0 at least, no
 * death); the yield. */
static int hop_end(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    if (mm6_l_offscreen(m, r)) { DELETE(); }
    r->a = R(O_HIT + x);
    if (r->a != 0u) {
        R(0x00) = (uint8_t)(r->a & 0x0Fu);
        R(0xDC) = 0x35u;
        R(O_HIT + x) = 0u;
        r->a = (uint8_t)(R(O_HP + x) - R(0x00));
        R(O_HP + x) = r->a;
        if (r->a & 0x80u) { R(O_HP + x) = 0u; }
    }
    R(O_HIT + x) = 0u;
    r->a = 0u;
    return MM6_OBJ_YIELD;
}

static int hopper_ad(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x92BB:
            J(mm6_l_init(m, r, 0x92BBu));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) != 0u) { pc = 0x939Eu; continue; }
            /* fall through */
        case 0x92D0:                                  /* (not a resume point) */
            R(O_T5 + x) = 1u;
            R(O_T4 + x) = 0x2Cu;
            /* fall through */
        case 0x92DA:
            YH(0x92DAu, hop_end(m, r));
        case 0x92DD:
            r->y = R(O_T0 + x);                       /* $299390 */
            if (R(O_HP + r->y) & 0x80u) { pc = 0x9373u; continue; }
            if (R(O_HP + x) == 0u) { pc = 0x936Cu; continue; }
            R(0x08) = 0xF6u;
            R(0x09) = 0x93u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x11) == 8u) { pc = 0x937Eu; continue; }
            if (!(R(0x11) & 1u)) { pc = 0x92DAu; continue; }
            r->y = 0x4Fu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9308:                                  /* (not a resume point) */
            R(0x08) = 0xCEu;
            R(0x09) = 0x93u;
            J(mm6_l_pick(m, r));
            R(O_T3 + x) = RD(0x93D6u + r->y);
            R(O_T2 + x) = RD(0x93DEu + r->y);
            r->a = r->y;
            R(O_T1 + x) = r->a;
            /* fall through */
        case 0x9323:
            YH(0x9323u, hop_end(m, r));
        case 0x9326:
            r->y = R(O_T0 + x);
            if (R(O_HP + r->y) & 0x80u) { pc = 0x9373u; continue; }
            if (R(O_HP + x) == 0u) { pc = 0x936Cu; continue; }
            r->y = R(O_T1 + x);
            R(0xEB) = RD(0x93EEu + r->y);
            R(0xED) = RD(0x93E6u + r->y);
            R(0x08) = 0xF6u;
            R(0x09) = 0x93u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x11) == 8u) { pc = 0x937Eu; continue; }
            if ((R(0x11) & 1u) && !(R(O_T2 + x) & 1u)) { pc = 0x9308u; continue; }
            /* fall through */
        case 0x9357:
            YH(0x9357u, hop_end(m, r));
        case 0x935A:
            r->y = R(O_T0 + x);
            if (R(O_HP + r->y) & 0x80u) { pc = 0x9373u; continue; }
            if (R(O_HP + x) == 0u) { pc = 0x936Cu; continue; }
            if (--R(O_T4 + x) != 0u) { pc = 0x9323u; continue; }
            if (--R(O_T5 + x) != 0u) { pc = 0x9323u; continue; }
            /* fall through */
        case 0x936C:                                  /* (not a resume point) its thrower's count down */
            r->a = R(O_T0 + x);
            r->x = r->a;
            --R(O_T0 + r->x);
            /* fall through */
        case 0x9373:                                  /* (not a resume point) */
            r->x = x = R(0x8F);
            r->y = 0x17u;
            J(mm6_far(m, 0x9377u, r));
            DONE(r->a);
        case 0x937E:                                  /* (not a resume point) the splash */
            r->a = R(O_T0 + x);
            r->x = r->a;
            --R(O_T0 + r->x);
            r->x = x = R(0x8F);
            r->y = 0x72u;
            J(mm6_far(m, 0x9389u, r));
            DONE(r->a);
        case 0x939E:                                  /* (not a resume point) in the ground: up out of it */
            R(O_ANGLE + x) = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x93AB:
            YH(0x93ABu, hop_end(m, r));
        case 0x93AE:
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->y = 4u;
            J(mm6_l_decel_y(m, r));
            J(mm6_l_move(m, r));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) != 0u) { pc = 0x93ABu; continue; }
            pc = 0x92D0u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A9 (bank $29 $9514): the diving bird -- hidden till Mega Man
 * is within $3C; dives ($E61A table 7) to the water (a splash $72: class 8)
 * or the ground (the explosion); out of the water it rises $10 frames, goes
 * $10 each way, sits $1E/$20/$20 frames (animations $47, $48, $4A), then
 * three $AA out ($9624/$9627) and the explosion ------------------------------ */
static int bird(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9514:
            J(mm6_l_init(m, r, 0x9514u));
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x951C:
            YH(0x951Cu, mm6_y_ea6a(m, r));
        case 0x951F:
            R(0x00) = 0x3Cu;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x951Cu; continue; }
            R(O_FLAGS + x) = 0u;
            R(O_DMG + x) = 0x14u;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x953D:
            YH(0x953Du, mm6_y_e9d3(m, r));
        case 0x9540:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) == 8u) {
                r->y = 0x72u;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
                r->x = x = R(0x8F);
                R(O_T0 + x) = 0x10u;
                pc = 0x9572u;
                continue;
            }
            if (!(R(0x11) & 1u)) { pc = 0x953Du; continue; }
            pc = 0x9614u;
            continue;
        case 0x9572:
            YH(0x9572u, mm6_y_e9d3(m, r));
        case 0x9575:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x9572u; continue; }
            r->y = 0x46u;
            J(mm6_l_anim(m, r));
            R(O_ANGLE + x) = 0u;
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x958E:
            YH(0x958Eu, mm6_y_e9d3(m, r));
        case 0x9591:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x958Eu; continue; }
            R(O_T0 + x) = 0x10u;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x95A5:
            YH(0x95A5u, mm6_y_e9d3(m, r));
        case 0x95A8:
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x95A5u; continue; }
            r->y = 0x47u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x95BC:
            YH(0x95BCu, mm6_y_e9d3(m, r));
        case 0x95BF:
            if (--R(O_T0 + x) != 0u) { pc = 0x95BCu; continue; }
            r->y = 0x48u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x95CE:
            YH(0x95CEu, mm6_y_e9d3(m, r));
        case 0x95D1:
            if (--R(O_T0 + x) != 0u) { pc = 0x95CEu; continue; }
            r->y = 0x4Au;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x95E0:
            YH(0x95E0u, mm6_y_e9d3(m, r));
        case 0x95E3:
            if (--R(O_T0 + x) != 0u) { pc = 0x95E0u; continue; }
            R(O_T0 + x) = 2u;
            do {
                r->y = 0xAAu;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = R(0x8F);
                    r->y = R(O_T0 + r->y);
                    R(O_ANGLE + r->x) = RD(0x9624u + r->y);
                    R(O_FLAGS + r->x) = RD(0x9627u + r->y);
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
                r->x = x = R(0x8F);
            } while (!(--R(O_T0 + x) & 0x80u));
            /* fall through */
        case 0x9614:                                  /* (not a resume point: the JSR $E468 here) */
            YIELD(0x9614u);
        case 0x9617:
            R(0xDC) = 0x35u;
            r->y = 0x17u;
            J(mm6_far(m, 0x961Du, r));
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $AA (bank $29 $9630): the bird's shot -- straight on ($E61A
 * table 0) ----------------------------------------------------------------------- */
static int bird_shot(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x9630:
            J(mm6_l_init(m, r, 0x9630u));
            /* fall through */
        case 0x9633:
            YH(0x9633u, mm6_y_ea6a(m, r));
        case 0x9636:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x9633u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $C1 (bank $29 $9644): the pacer -- walks ($E61A table 6) at
 * Mega Man, turning about at a wall ($9685 ahead) or every $3C frames --------- */
static int pacer(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9644:
            J(mm6_l_init(m, r, 0x9644u));
            J(mm6_l_face(m, r));
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x964F:
            YH(0x964Fu, mm6_y_e9d3(m, r));
        case 0x9652:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(0x00) = RD(0x9685u + r->y);
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) {
                if (--R(O_T0 + x) != 0u) { pc = 0x964Fu; continue; }
            }
            YH(0x9677u, mm6_y_e9d3(m, r));
        case 0x967A:
            R(O_T0 + x) = 0x3Cu;
            J(mm6_l_about(m, r));
            pc = 0x964Fu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $40 (bank $3B $9647): the bubble -- from Mega Man's place,
 * up a pixel a frame while in the water (class 8) ------------------------------ */
static int bubble(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9647:
            J(mm6_l_init(m, r, 0x9647u));
            R(O_XHI + x) = R(0x046F);
            R(O_X + x) = R(0x0486);
            R(O_Y + x) = R(0x04CB);
            /* fall through */
        case 0x965C:
            YIELD(0x965Cu);
        case 0x965F:
            --R(O_Y + x);
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a == 8u) { pc = 0x965Cu; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $3B85A7: in the water ($D9CD 16 above its feet meets $08): a splash
 * ($72, $03B7 $80) at offset 3 once ($05C8), $060D = 3; out of it $060D
 * and $05C8 0.  X = $8F after. */
static void c4_water(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = R(0x8F);
    int c;
    R(0x11) = 0u;
    R(0x00) = 0u;
    R(0x01) = 0xF0u;
    J(mm6_l_probe(m, r));
    if (R(0x11) == 8u) {
        if (R(O_T1 + x) == 0u) {
            ++R(O_T1 + x);
            r->y = 0x72u;
            J(c = mm6_l_new(m, r));
            if (c) {
                r->x = x;
                R(O_T1 + x) = 0u;
                r->a = 0u;
                return;
            }
            r->y = R(0x8F);
            R(O_FLAGS + r->x) = 0x80u;
            R(0x060Du + r->y) = 3u;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
        }
        r->x = x;
        return;
    }
    R(0x060Du + x) = 0u;
    r->x = x;
    R(O_T1 + x) = 0u;
    r->a = 0u;
}

/* ---- type $C4 (bank $3B $855C): the diver -- CHR set $52; its rider
 * ($CC, a slot below it: $3B86E8) at offset 3; $1E frames facing Mega Man,
 * then three times ($05DF) $1C frames ($58) and, facing him with a line at
 * him ($F8AE), a shot ($14, speeds 6: offset $3C); $28 frames ($57); then
 * $78 frames; the rider hit: a leap ($59: $FC.$BC up, falling $2A or held
 * in the water by $060D), $10 frames landed ($5A); splashes in the water
 * ($3B85A7) --------------------------------------------------------------------- */
static int diver(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x855C:
            J(mm6_l_init(m, r, 0x855Cu));
            J(mm6_chr(m, 0x52u, r->x));
            r->y = 0xCCu;
            r->x = (uint8_t)(x - 1u);                 /* $3B86E8: DEX, $E59D */
            c = 1;
            do {
                r->a = R(O_TYPE + r->x);
                if (r->a == 0u) { c = 0; break; }
            } while (--r->x >= 8u);
            if (c) { DELETE(); }
            mm6_l_spawn_far(m, r, 0x86EEu);
            r->y = R(0x8F);
            r->a = r->x;
            R(0x0624u + r->y) = r->a;
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            R(O_T1 + x) = 0u;
            R(0x060Du + x) = 0u;
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x858B:
            YH(0x858Bu, mm6_y_e9d3(m, r));
        case 0x858E:
            J(mm6_l_face(m, r));
            J(c4_water(m, r));
            r->y = R(0x0624u + x);
            if (R(O_HIT + r->y) != 0u) { pc = 0x85E8u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x858Bu; continue; }
            R(O_T2 + x) = 3u;                         /* $3B8667 */
            pc = 0x866Cu;
            continue;
        case 0x85E8:                                  /* (not a resume point) the leap */
            r->y = 0x59u;
            J(mm6_l_anim(m, r));
            R(O_T3 + x) = 0xFCu;
            R(O_T2 + x) = 0xBCu;
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x85FA:
            YH(0x85FAu, mm6_y_e9d3(m, r));
        case 0x85FD:
            J(c4_water(m, r));
            if (R(0x11) != 8u || R(0x060Du + x) == 0u) {
                if (R(0x11) == 8u) { R(0x060Du + x) = 3u; }
                R(0x00) = 0x2Au;
                J(mm6_l_fall(m, r));
            }
            r->y = 4u;
            J(mm6_l_speeds(m, r));
            R(0xEC) = R(O_T2 + x);
            R(0xEE) = R(O_T3 + x);
            R(0x08) = 0xF4u;
            R(0x09) = 0x86u;
            J(mm6_l_move_terrain(m, r));
            --R(0x060Du + x);
            if (R(O_YHI + x) & 0x80u) {
                R(O_Y + x) = 0u;
                R(O_YHI + x) = 0u;
                R(O_T3 + x) = 0u;
            }
            if (!(R(0x11) & 1u)) { pc = 0x85FAu; continue; }
            r->y = 0x5Au;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x8654:
            YH(0x8654u, mm6_y_e9d3(m, r));
        case 0x8657:
            r->y = R(0x0624u + x);
            if (R(O_HIT + r->y) != 0u) { pc = 0x85E8u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x8654u; continue; }
            pc = 0x86DBu;
            continue;
        case 0x866C:                                  /* (not a resume point) */
            r->y = 0x58u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x1Cu;
            /* fall through */
        case 0x8676:
            YH(0x8676u, mm6_y_e9d3(m, r));
        case 0x8679:
            J(c4_water(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8676u; continue; }
            r->y = 0u;                                /* JSR $E5B6 */
            J(mm6_l_side(m, r));
            if (R(0x11) == R(O_ANGLE + x)) {
                r->y = 0u;
                J(mm6_l_aim(m, r));
                if ((R(0x11) & 7u) != 0u) {
                    R(0x060Du + x) = R(0x11);
                    r->y = 0x14u;
                    J(c = mm6_l_new(m, r));
                    if (!c) {
                        R(O_T1 + r->x) = 6u;
                        r->y = R(0x8F);
                        r->a = 0x3Cu;
                        J(mm6_l_place(m, r, 0));
                        R(O_ANGLE + r->x) = R(0x060Du + r->y);
                    }
                }
            }
            r->x = R(0x8F);
            r->y = 0x57u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x28u;
            /* fall through */
        case 0x86C0:
            YH(0x86C0u, mm6_y_e9d3(m, r));
        case 0x86C3:
            J(c4_water(m, r));
            r->y = R(0x0624u + x);
            if (R(O_HIT + r->y) != 0u) { pc = 0x86DBu; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x86C0u; continue; }
            J(mm6_l_face(m, r));
            if (--R(O_T2 + x) != 0u) { pc = 0x866Cu; continue; }
            /* fall through */
        case 0x86DB:                                  /* (not a resume point) */
            r->y = 0x57u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x78u;
            pc = 0x858Bu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A5 (bank $29 $8E42): the flier -- with its hat ($A6) flies at
 * Mega Man ($20 frames a leg, the legs' Y speeds $8F98/$8F94 in turn) till
 * it meets a wall, the floor or him, or is hit to 2; then it drops ($3D,
 * energy 2) into the water: a splash ($72), $44 frames ($3E), a new hat;
 * it swims ($3F: $28 frames a turn at him, speeds 4 while the probe ahead,
 * $8F9C, is clear), every $5A frames (then $3C) a spout ($71: offset $3D) -- */
static int flier(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8E42:
            J(mm6_l_init(m, r, 0x8E42u));
            r->y = 0xA6u;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->y = R(0x8F);
            r->a = r->x;
            R(0x0624u + r->y) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->x = R(0x8F);
            R(O_T0 + x) = 0u;
            /* fall through */
        case 0x8E62:                                  /* (not a resume point) */
            R(O_T1 + x) = 0x20u;
            /* fall through */
        case 0x8E67:
            YH(0x8E67u, mm6_y_e9d3(m, r));
        case 0x8E6A:
            if (R(O_HP + x) < 3u) { pc = 0x8EC2u; continue; }
            J(mm6_l_face(m, r));
            r->y = 1u;
            J(mm6_l_speeds(m, r));
            r->y = R(O_T0 + x);
            R(0xEC) = RD(0x8F98u + r->y);
            R(0xEE) = RD(0x8F94u + r->y);
            R(0x08) = 0x9Eu;
            R(0x09) = 0x8Fu;
            J(mm6_l_move_terrain(m, r));
            if ((R(0x11) & 1u) || (R(0x12) & 1u)) { pc = 0x8EC2u; continue; }
            R(0x00) = 0x10u;
            R(0x01) = 0u;
            r->y = 0u;                                /* JSR $EDA8 */
            J(mm6_l_near(m, r));
            if (R(0x11) != 0u) { pc = 0x8EC2u; continue; }
            if (--R(O_T1 + x) != 0u) { pc = 0x8E67u; continue; }
            R(O_T0 + x) = (uint8_t)((R(O_T0 + x) + 1u) & 3u);
            pc = 0x8E62u;
            continue;
        case 0x8EC2:                                  /* (not a resume point) the drop */
            r->y = R(0x0624u + x);
            R(O_TYPE + r->y) = 0u;
            R(O_HP + x) = 2u;
            r->y = 0x3Du;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8ED4:
            YH(0x8ED4u, mm6_y_e9d3(m, r));
        case 0x8ED7:
            R(0x00) = 0x2Au;
            J(mm6_l_fall(m, r));
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) != 8u) { pc = 0x8ED4u; continue; }
            /* fall through */
        case 0x8EFA:
            YH(0x8EFAu, mm6_y_e9d3(m, r));
        case 0x8EFD:
            r->y = 0x72u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x8EFAu; continue; }
            r->y = R(0x8F);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            R(O_T0 + x) = 0x44u;
            r->y = 0x3Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8F17:
            YH(0x8F17u, mm6_y_e9d3(m, r));
        case 0x8F1A:
            if (--R(O_T0 + x) != 0u) { pc = 0x8F17u; continue; }
            r->y = 0xA6u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->a = r->y;
                R(O_T0 + r->x) = r->a;
            }
            r->x = R(0x8F);
            r->y = 0x3Fu;
            J(mm6_l_anim(m, r));
            R(O_T1 + x) = 0x5Au;
            /* fall through */
        case 0x8F3D:                                  /* (not a resume point) */
            R(O_T0 + x) = 0x28u;
            J(mm6_l_face(m, r));
            R(0x060Du + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
            /* fall through */
        case 0x8F4E:
            YH(0x8F4Eu, mm6_y_e9d3(m, r));
        case 0x8F51:
            r->y = R(0x060Du + x);
            R(0x00) = RD(0x8F9Cu + r->y);
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) {
                R(0xEE) = 0u;
                R(0xEC) = 0u;
                r->y = 4u;
                J(mm6_l_speed_move(m, r));
            }
            if (--R(O_T0 + x) == 0u) { pc = 0x8F3Du; continue; }
            if (--R(O_T1 + x) != 0u) { pc = 0x8F4Eu; continue; }
            r->y = 0x71u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x8F4Eu; continue; }
            r->y = R(0x8F);
            r->a = 0x3Du;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            R(O_T1 + x) = 0x3Cu;
            pc = 0x8F4Eu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A6 (bank $29 $8FB4): the flier's hat -- at offset 3 of it, its
 * angle; gone with it --------------------------------------------------------------- */
static int flier_hat(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8FB4:
            J(mm6_l_init(m, r, 0x8FB4u));
            /* fall through */
        case 0x8FB7:
            YH(0x8FB7u, mm6_y_ea6a(m, r));
        case 0x8FBA:
            r->y = R(O_T0 + x);
            R(O_ANGLE + x) = R(O_ANGLE + r->y);
            J(mm6_l_flip(m, r));
            r->y = R(O_T0 + x);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->y = R(O_T0 + x);
            if (!(R(O_HP + r->y) & 0x80u)) { pc = 0x8FB7u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $71 (bank $29 $8FDF): the flier's spout -- up ($FC.$BC,
 * slowed by 3), sideways at Mega Man by his distance ($14, $28: $904E's
 * lists by his side) --------------------------------------------------------------- */
static int spout(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8FDF:
            J(mm6_l_init(m, r, 0x8FDFu));
            R(O_ANGLE + x) = 8u;
            R(O_T1 + x) = 0u;
            R(O_T0 + x) = 0u;
            R(0x00) = 0x14u;
            R(0x01) = 0u;
            r->y = 0u;                                /* JSR $EDA8 */
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) {
                ++R(O_T0 + x);
                R(0x00) = 0x28u;
                R(0x01) = 0u;
                r->y = 0u;
                J(mm6_l_near(m, r));
                if (R(0x11) == 0u) { ++R(O_T0 + x); }
            }
            r->y = 0u;                                /* JSR $E5B6 */
            J(mm6_l_side(m, r));
            R(O_T1 + x) = (uint8_t)(R(0x11) >> 3);
            R(0x060Du + x) = 0xBCu;
            R(0x0624u + x) = 0xFCu;
            /* fall through */
        case 0x9028:
            YH(0x9028u, mm6_y_ea6a(m, r));
        case 0x902B: {
            unsigned p;
            r->y = R(O_T0 + x);
            R(0x00) = RD(0x904Eu + r->y);
            R(0x01) = RD(0x9051u + r->y);
            r->y = R(O_T1 + x);
            p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
            R(0xED) = RD(p + r->y);
            R(0xEB) = 0u;
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            pc = 0x9028u;
            continue;
        }
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Centaur Man (type $9B: bank $31 $8D76; slot 8) ============================= */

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

/* JSR $31997D at `site`: his hits; knocked back: $319B24 (on at $318D83). */
#define BH(site) do { int k_; J(k_ = mm6_boss_hit(m, r)); \
        if (k_ == MM6_BOSS_KNOCK) { return go_code(m, x, co, 0x319B24u); } \
        if (k_ != MM6_OBJ_YIELD) { m->obj_a = 0xFFu; return k_; } YIELD(site); } while (0)

/* $318F74: time held ($062D): Mega Man kept at $388E98 (his hits, no
 * move: his code's resume point each frame), his animation's timer held
 * ($0555), $A6 + 1; over when he is hit ($A2), dead, or Centaur Man dead
 * (Mega Man's code back from $05BA/$05D1). */
void mm6_centaur_hold(Mm6Machine *m)
{
    if (R(0x062D) == 0u) { return; }
    if (R(0xA2) != 0u || (R(0x03E5) & 0x80u)) {
        R(0x062D) = 0u;
        return;
    }
    R(0x042A) = 0x98u;
    R(0x0413) = 0x8Eu;
    if (!(R(0x0510) & 0x80u)) { ++R(0x0555); }
    ++R(0xA6);
    if (!(R(0x03ED) & 0x80u)) { return; }
    --R(0x0555);
    R(0x042A) = R(0x05BA);
    R(0x0413) = R(0x05D1);
    R(0x062D) = 0u;
}

/* Centaur Man: by the pick of $9D4B the charge ($8DB5: at Mega Man till a
 * wall, speeds 0, sound $5E, $64; a hit on the way: no time stop after) or
 * the vanish ($8EE4: $14 frames of blinking, gone $5A frames, back at Mega
 * Man's X as it was $1E frames in); then $14 frames stood, and unless hit
 * ($05D0), one time in the pick of $8FC5 (not while held): the time stop
 * ($40, 5 frames, the flash $3EDEC9, Mega Man held: $318F74); the shot
 * ($77 from offset $40, $0F frames in), $78 frames stood, the hold over. */
static int centaur_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8D76:
            J(mm6_l_init(m, r, 0x8D76u));
            J(mm6_chr(m, 1u, r->x));
            R(0x062D) = 0u;
            /* fall through */
        case 0x8D83:                                  /* (not a resume point) the next move */
            r->y = 0x3Eu;
            J(mm6_l_anim(m, r));
            R(0x058B) = 0xF4u;
            R(0x05B9) = 0u;
            R(0x05D0) = 0u;
            J(mm6_l_face(m, r));
            J(mm6_centaur_hold(m));
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            R(0x00) = RD(0x8FC7u + r->y);
            R(0x01) = RD(0x8FC9u + r->y);
            pc = (uint16_t)(R(0x00) | (R(0x01) << 8));   /* JMP ($0000) */
            if (pc != 0x8DB5u && pc != 0x8EE4u) { mm6_fault(m, 0x310000u | pc); DELETE(); }
            continue;
        case 0x8DB5:                                  /* (not a resume point) the charge */
            R(0x063E) = 5u;
            r->y = 0x3Fu;
            J(mm6_l_anim(m, r));
            R(0xDC) = 0x5Eu;
            /* fall through */
        case 0x8DC3:
            BH(0x8DC3u);
        case 0x8DC6:
            J(mm6_centaur_hold(m));
            if (R(0x0574) != 0u) { R(0x05D0) = 1u; }
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x12u;
            R(0x09) = 0x9Cu;
            J(mm6_l_move_terrain(m, r));
            if (!(R(0x12) & 1u)) { pc = 0x8DC3u; continue; }
            R(0xDC) = 0x64u;
            /* fall through */
        case 0x8DED:                                  /* (not a resume point) stood $14 frames */
            R(0x062C) = 0x14u;
            r->y = 0x3Eu;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x8DFA:
            BH(0x8DFAu);
        case 0x8DFD:
            if (R(O_HIT + x) != 0u) { ++R(0x05D0); }
            if (--R(0x062C) != 0u) { pc = 0x8DFAu; continue; }
            J(mm6_l_face(m, r));
            if (R(0x05D0) != 0u) { pc = 0x8E6Au; continue; }
            BH(0x8E12u);
        case 0x8E15:
            J(mm6_centaur_hold(m));
            R(0x08) = 0xC5u;
            R(0x09) = 0x8Fu;
            J(mm6_l_pick(m, r));
            if (r->y != 0u || R(0x062D) != 0u || (R(0x03E5) & 0x80u)) { pc = 0x8E6Au; continue; }
            r->y = 0x40u;
            J(mm6_l_anim(m, r));
            R(0x062C) = 5u;
            /* fall through */
        case 0x8E3B:
            BH(0x8E3Bu);
        case 0x8E3E:
            J(mm6_centaur_hold(m));
            if (--R(0x062C) != 0u) { pc = 0x8E3Bu; continue; }
            R(0x03C0) |= 1u;
            J(mm6_flash(m, r));
            r->x = R(0x8F);
            R(0x0616) = R(0x03E5);
            R(0x05BA) = R(0x042A);
            R(0x05D1) = R(0x0413);
            R(0x062D) = 1u;
            /* fall through */
        case 0x8E6A:                                  /* (not a resume point) the shot */
            R(0x063E) = 5u;
            r->y = 0x42u;
            J(mm6_l_anim(m, r));
            R(0x058B) = 0xF4u;
            R(0x062C) = 0x0Fu;
            /* fall through */
        case 0x8E7E:
            BH(0x8E7Eu);
        case 0x8E81:
            J(mm6_centaur_hold(m));
            if (--R(0x062C) != 0u) { pc = 0x8E7Eu; continue; }
            r->y = 0x77u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                R(0x03D6) >>= 3;
                r->a = 0x40u;
                J(mm6_l_place(m, r, 1));
            }
            BH(0x8EA6u);
        case 0x8EA9:
            J(mm6_centaur_hold(m));
            R(0x062C) = 0x78u;
            r->y = 0x3Eu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8EB6:
            BH(0x8EB6u);
        case 0x8EB9:
            J(mm6_centaur_hold(m));
            if (--R(0x062C) != 0u) { pc = 0x8EB6u; continue; }
            if (R(0x062D) != 0u && !(R(0x03E5) & 0x80u)) {
                R(0x062D) = 0u;
                R(0x042A) = R(0x05BA);
                R(0x0413) = R(0x05D1);
            }
            R(0x05D0) = 0u;
            pc = 0x8D83u;
            continue;
        case 0x8EE4:                                  /* (not a resume point) the vanish */
            R(0x058B) = 0u;
            R(0xDC) = 0x5Cu;
            R(0x062C) = 0x14u;
            /* fall through */
        case 0x8EF2:
            YIELD(0x8EF2u);
        case 0x8EF5:
            J(mm6_centaur_hold(m));
            R(0x03BF) ^= 1u;
            if (--R(0x062C) != 0u) { pc = 0x8EF2u; continue; }
            R(0x03BF) |= 1u;
            R(0x03C0) |= 1u;
            R(0x0640) = 0u;
            R(0x062C) = 0x5Au;
            R(0x0615) = 0x1Eu;
            /* fall through */
        case 0x8F24:
            YIELD(0x8F24u);
        case 0x8F27:
            J(mm6_centaur_hold(m));
            if (--R(0x0615) == 0u) { R(0x05E7) = R(0x0486); }
            if (--R(0x062C) != 0u) { pc = 0x8F24u; continue; }
            R(0x048E) = R(0x05E7);
            J(mm6_l_face(m, r));
            R(0xDC) = 0x5Du;
            R(0x062C) = 0x0Au;
            /* fall through */
        case 0x8F4C:
            YIELD(0x8F4Cu);
        case 0x8F4F:
            J(mm6_centaur_hold(m));
            R(0x03BF) ^= 1u;
            if (--R(0x062C) != 0u) { pc = 0x8F4Cu; continue; }
            R(0x03BF) &= 0xFEu;
            R(0x058B) = 0xF4u;
            R(0x0574) = 0u;
            pc = 0x8DEDu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $77 (bank $31 $8FD1): his shot -- flies at its angle (speeds 0)
 * to the screen's side ($10/$F0), then bursts into seven shots ($14, speeds
 * 0) at the angles of $903C or $9043 by its side; gone with him ------------------ */
static int cm_shot(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8FD1:
            J(mm6_l_init(m, r, 0x8FD1u));
            r->y = (uint8_t)(R(O_ANGLE + x) >> 3);
            R(0x0624u + x) = RD(0x9038u + r->y);
            R(0x060Du + x) = RD(0x903Au + r->y);
            /* fall through */
        case 0x8FE7:
            YH(0x8FE7u, mm6_y_ea6a(m, r));
        case 0x8FEA:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            r->a = R(O_X + x);
            if (r->a >= 0x10u && r->a < 0xF0u) { pc = 0x8FE7u; continue; }
            R(O_T0 + x) = 6u;
            do {
                r->y = 0x14u;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    unsigned p;
                    r->y = R(0x8F);
                    R(0x00) = R(0x060Du + r->y);
                    R(0x01) = R(0x0624u + r->y);
                    r->y = R(O_T0 + r->y);
                    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
                    R(O_ANGLE + r->x) = RD(p + r->y);
                    R(O_T1 + r->x) = 0u;
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
                r->x = R(0x8F);
            } while (!(--R(O_T0 + x) & 0x80u));
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_centaur_code[] = {
    { 0x31, 0x8D76, 0x8F71, centaur_man },
    { 0x3B, 0x855C, 0x86E5, diver },
    { 0x29, 0x8E42, 0x8F92, flier },
    { 0x29, 0x8FB4, 0x8FD6, flier_hat },
    { 0x29, 0x8FDF, 0x904B, spout },
    { 0x31, 0x8FD1, 0x9035, cm_shot },
    { 0x3B, 0x9647, 0x9675, bubble },
    { 0x29, 0x91D8, 0x91F3, splash },
    { 0x29, 0x91FA, 0x928F, thrower },
    { 0x29, 0x9296, 0x92B4, crate },
    { 0x29, 0x92BB, 0x93CD, hopper_ad },
    { 0x29, 0x9514, 0x9623, bird },
    { 0x29, 0x9630, 0x963D, bird_shot },
    { 0x29, 0x9644, 0x9684, pacer },
};
const unsigned mm6_centaur_ncode = sizeof mm6_centaur_code / sizeof mm6_centaur_code[0];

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

/* JMP/JSR $C5C7 with X = entry: the thread, its registers as it leaves. */
static void thread(Mm6Machine *m, Mm6Regs *r, uint8_t e)
{
    r->x = e;
    mm6_thread_create(m, e);
    r->y = RD(0xC632u + e);
    r->a = RD(0xC683u + e);
}

int mm6_centaur_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x8A60:                                      /* $398A60: $0358 = 0, the CHR thread ($C5C7 entry $0F) */
        R(0x0358) = 0u;
        J(thread(m, r, 0x0Fu));
        return 0;
    case 0x8A70:                                      /* $398A70: the waterfall's split set up (once, $F4), */
        if (R(0xF4) != 0u) { r->a = R(0xF4); return 0; }   /* the CHR thread (entry $10), the checkpoint at $0A */
        R(0x069C) = 3u;
        R(0x0672) = 0x6Du;
        R(0x0677) = 0x14u;
        R(0xF4) = 1u;
        R(0xFB) = 1u;
        R(0x05C8u + r->x) = 1u;
        J(thread(m, r, 0x10u));
        checkpoint(m, r, 0x0Au);
        return 0;
    case 0x8A47:                                      /* $398A47: the palette thread ($C5C7 entry $0E) (unverified) */
        J(thread(m, r, 0x0Eu));
        return 0;
    case 0x8A05:                                      /* $398A05: at the screen's left edge ($56 = 0) with $71: */
        r->a = R(0x56);                               /* palette $A8, $71 = 0; the colours down four times, */
        if (r->a != 0u) { return 0; }                 /* every 8th frame ($398A1B); then $0358 = 7, the split */
        r->a = R(0x71);                               /* off ($F4, $0672) */
        if (r->a == 0u) { return 0; }
        J(mm6_palette(m, 0xA8u, r->x, r->y));
        R(0x71) = 0u;
        R(0x05C7) = 4u;
        *next = 0x8A1Eu;                              /* JSR $E468 at $398A1B */
        return 1;
    case 0x8AA9:                                      /* $398AA9: thread 2 stopped ($C5F0), palette $AA */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        J(mm6_palette(m, 0xAAu, r->x, r->y));
        return 0;
    case 0x8AC1:                                      /* $398AC1: palette $B9 ($069E $B8), CHR sets $60 and $B2 ($064F) */
        R(0x069E) = 0xB8u;
        J(mm6_palette(m, 0xB9u, r->x, r->y));
        J(mm6_chr(m, 0x60u, r->x));
        R(0x064F) = 0xB2u;
        J(mm6_chr(m, 0xB2u, r->x));
        return 0;
    case 0x8ADE:                                      /* $398ADE: thread 2 stopped, CHR set $69, palette $D0 ($069E) */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        J(mm6_chr(m, 0x69u, r->x));
        R(0x069E) = 0xD0u;
        J(mm6_palette(m, 0xD0u, r->x, r->y));
        return 0;
    case 0x8AF3:                                      /* $398AF3 / $398AFA: CHR set $B4 / $B1 ($064F) into */
    case 0x8AFA:                                      /* thread 3's ring ($CAAA); the object gone ($E456) */
        R(0x064F) = a == 0x8AF3u ? 0xB4u : 0xB1u;
        J(mm6_chr_queue(m, R(0x064F)));
        return 2;
    case 0x8B0B:                                      /* $398B0B: palette $B9, CHR set $63, thread $12 */
        J(mm6_palette(m, 0xB9u, r->x, r->y));
        J(mm6_chr(m, 0x63u, r->x));
        J(thread(m, r, 0x12u));
        return 0;
    case 0x8A55:                                      /* $398A55: thread 2 stopped ($C5F0) (unverified) */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = 0u;
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_centaur_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    (void)x;
    switch (pc) {
    case 0x8A1E:                                      /* $398A1E: every 8th frame palette $0B-3..$0B down $10 ($CA59) */
        if ((R(0xF3) & 7u) != 0u) { *next = 0x8A1Eu; return 1; }
        J(mm6_fade_sub(m, 0x0Bu));
        if (--R(0x05C7) != 0u) { *next = 0x8A1Eu; return 1; }
        R(0x0358) = 7u;
        R(0xF4) = 0u;
        R(0x0672) = 0u;
        *next = 0x827Eu;                              /* JMP $39827C */
        return 0;
    default:
        return -1;
    }
}
