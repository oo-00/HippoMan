/* mm6_enemies_yamato.c -- Yamato Man's stage ($51 = 4; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"

/* ---- type $C2 (bank $29 $968D): the gun emplacement -- faces Mega Man,
 * and while none of its shells ($C3) is out, 25 frames on fires one ($3A
 * off it), then waits 120 frames ---------------------------------------------- */
static int gun_c2(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x968D:
            J(mm6_l_init(m, r, 0x968Du));
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x9695:
            YH(0x9695u, mm6_y_e9d3(m, r));
        case 0x9698:
            J(mm6_l_face(m, r));
            if (R(O_T5 + x) != 0u) { pc = 0x9695u; continue; }
            R(O_T0 + x) = 0x19u;
            r->y = 0x5Du;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x96AA:
            YH(0x96AAu, mm6_y_e9d3(m, r));
        case 0x96AD:
            if (--R(O_T0 + x) != 0u) { pc = 0x96AAu; continue; }
            /* fall through */
        case 0x96B2:
            YH(0x96B2u, mm6_y_e9d3(m, r));
        case 0x96B5:
            r->y = 0xC3u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x96B2u; continue; }
            R(O_T0 + r->x) = R(0x8F);
            r->y = R(0x8F);
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->a = 0x3Au;
            J(mm6_l_place(m, r, 0));
            r->x = x = R(0x8F);
            ++R(O_T5 + x);
            R(O_T0 + x) = 0x0Du;
            /* fall through */
        case 0x96D8:
            YH(0x96D8u, mm6_y_e9d3(m, r));
        case 0x96DB:
            if (--R(O_T0 + x) != 0u) { pc = 0x96D8u; continue; }
            r->y = 0x5Eu;
            J(mm6_l_anim(m, r));
            R(O_T2 + x) = 0x78u;
            /* fall through */
        case 0x96EA:
            YH(0x96EAu, mm6_y_e9d3(m, r));
        case 0x96ED:
            if (--R(O_T2 + x) != 0u) { pc = 0x96EAu; continue; }
            R(O_T5 + x) = 0u;
            pc = 0x9695u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $2997B6: the shell's frame end -- gone with its gun (dead, or its count
 * 0): the explosion $17 (far $41); off the screen: deleted; hit: the
 * damage, below 0 the explosion; else the yield.  The gun's count ($0624)
 * down as it goes (not when the gun went first). */
static int shell_end(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x, y;
    r->x = x = R(0x8F);
    r->y = y = R(O_T0 + x);
    if ((R(O_HP + y) & 0x80u) || R(O_T5 + y) == 0u) { goto boom; }
    if (mm6_l_offscreen(m, r)) {
        --R(O_T5 + R(O_T0 + x));
        r->x = R(0x8F);
        m->obj_a = 0xFFu;
        return MM6_OBJ_DELETE;
    }
    if (R(O_HIT + x) == 0u) { return MM6_OBJ_YIELD; }
    R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { return MM6_OBJ_YIELD; }
    --R(O_T5 + R(O_T0 + x));
    r->x = R(0x8F);
boom:
    r->y = 0x17u;
    mm6_far(m, 0x97F5u, r);
    m->obj_a = r->a;
    return MM6_OBJ_DONE;
}

/* $29972F: $0624.$060D negated. */
static void shell_neg(Mm6Machine *m, uint8_t x)
{
    R(O_T4 + x) ^= 0xFFu;
    R(O_T5 + x) ^= 0xFFu;
    if (++R(O_T4 + x) == 0u) { ++R(O_T5 + x); }
}

/* ---- type $C3 (bank $29 $9700): the gun's shell -- one of two arcs ($979C
 * by the random number), bouncing off the walls ------------------------------- */
static int shell_c3(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9700:
            J(mm6_l_init(m, r, 0x9700u));
            R(0x08) = 0x9Cu;
            R(0x09) = 0x97u;
            J(mm6_l_pick(m, r));
            R(O_T1 + x) = r->y;
            R(O_T5 + x) = RD(0x97A2u + r->y);
            R(O_T4 + x) = RD(0x97A4u + r->y);
            YH(0x971Eu, shell_end(m, r));
        case 0x9721:
            R(O_ANGLE + x) >>= 3;
            if (R(O_ANGLE + x) != 0u) { shell_neg(m, x); }
            /* fall through */
        case 0x9747:
            r->y = R(O_T1 + x);
            R(O_T3 + x) = RD(0x979Eu + r->y);
            R(O_T2 + x) = RD(0x97A0u + r->y);
            /* fall through */
        case 0x9756:
            YH(0x9756u, shell_end(m, r));
        case 0x9759:
            R(0x08) = 0xA6u;
            R(0x09) = 0x97u;
            R(0xED) = R(O_T5 + x);
            R(0xEB) = R(O_T4 + x);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if ((R(0x11) & 1u) && !(R(O_T2 + x) & 1u)) { pc = 0x9747u; continue; }
            if (R(0x12) & 1u) { shell_neg(m, x); }
            pc = 0x9756u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $CC (bank $29 $9811): a piece riding its parent (slot $05B1)
 * while that lives ------------------------------------------------------------- */
static int rider_cc(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9811:
            J(mm6_l_init(m, r, 0x9811u));
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x9819:
            R(O_HIT + x) = 0u;
            YH(0x981Eu, mm6_y_ea6a(m, r));
        case 0x9821:
            r->y = R(O_T0 + x);
            R(O_X + x) = R(O_X + r->y);
            R(O_XHI + x) = R(O_XHI + r->y);
            R(O_Y + x) = R(O_Y + r->y);
            if (!(R(O_HP + r->y) & 0x80u)) { pc = 0x9819u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $2998F9: turned about ($03CE ^ 8, $0624 ^ 1). */
static void c5_about(Mm6Machine *m, uint8_t x)
{
    R(O_ANGLE + x) ^= 8u;
    R(O_T5 + x) ^= 1u;
}

/* $2998B1: when Mega Man is on the side it first faced and not straight
 * across, a shot ($14) his way, $46 off it. */
static void c5_shoot(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    uint8_t x = r->x;
    r->y = 0u;
    J(mm6_l_side(m, r));
    if (R(0x11) == R(O_T1 + x)) {
        r->y = 0u;
        J(mm6_l_aim(m, r));
        if (R(0x11) & 7u) {
            R(O_T4 + x) = R(0x11);
            R(O_T2 + x) = R(O_ANGLE + x);
            R(O_ANGLE + x) = R(O_T1 + x);
            r->y = 0x14u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_T1 + r->x) = 6u;
                r->y = R(0x8F);
                r->a = 0x46u;
                J(mm6_l_place(m, r, 0));
                R(O_ANGLE + r->x) = R(O_T4 + r->y);
                R(O_ANGLE + r->y) = R(O_T2 + r->y);
            }
        }
    }
    r->x = R(0x8F);
}

/* ---- type $C5 (bank $29 $9844): the pacing gunner -- walks 30 frames
 * (turning at walls and edges), then a shot at Mega Man ----------------------- */
static int gunner_c5(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9844:
            J(mm6_l_init(m, r, 0x9844u));
            J(mm6_l_face(m, r));
            R(O_T1 + x) = R(O_ANGLE + x);
            R(O_T0 + x) = 0x1Eu;
            r->y = 0x5Cu;
            J(mm6_l_anim(m, r));
            R(O_T5 + x) = (uint8_t)(R(O_ANGLE + x) >> 3);
            /* fall through */
        case 0x9863:
            YH(0x9863u, mm6_y_ea1c(m, r));
        case 0x9866:
            R(0x08) = 0x12u;
            R(0x09) = 0x99u;
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) { c5_about(m, x); }
            YH(0x987Fu, mm6_y_ea1c(m, r));
        case 0x9882:
            R(0x11) = 0u;
            r->y = R(O_T5 + x);
            R(0x00) = RD(0x9910u + r->y);
            R(0x01) = 0x20u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) { c5_about(m, x); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9863u; continue; }
            YH(0x98A3u, mm6_y_ea1c(m, r));
        case 0x98A6:
            J(c5_shoot(m, r));
            R(O_T0 + x) = 0x1Eu;
            pc = 0x9863u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $299AF8 / $299B11: turned about ($03CE ^ 1, the flip, $05C8 ^ 8). */
static void c6_about(Mm6Machine *m, uint8_t x)
{
    R(O_ANGLE + x) ^= 1u;
    R(O_FLAGS + x) ^= 0x40u;
    R(O_T1 + x) ^= 8u;
}

/* ---- type $C6 (bank $29 $9928): the shielded walker -- paces behind its
 * shield ($C8) until a hit takes it away, then, with its fuse ($C7) lit,
 * runs at Mega Man, leaping at him or up the ledges --------------------------- */
static int walker_c6(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    uint8_t a, cy;
    for (;;) {
        switch (pc) {
        case 0x9928:
            J(mm6_l_init(m, r, 0x9928u));
            R(O_T5 + x) = 0u;
            r->y = 0xC8u;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->y = R(0x8F);
            R(O_T0 + r->x) = r->y;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            J(mm6_l_face(m, r));
            R(O_ANGLE + x) >>= 3;
            /* fall through */
        case 0x9953:
            a = R(O_HIT + x);
            if (a != 0u) {
                a &= 0xF0u;
                if (a == 0x70u) {                            /* $99A8 */
                    R(0xDC) = 0x35u;
                    R(O_HP + x) = 0xFFu;
                    r->y = 0x17u;
                    mm6_far(m, 0x99B3u, r);
                    DONE(r->a);
                }
                if (a != 0x30u) { pc = 0x99BAu; continue; }
            }
            YH(0x9962u, mm6_y_ea6a(m, r));
        case 0x9965:
            R(0x08) = 0xD7u;
            R(0x09) = 0x9Bu;
            r->y = R(O_ANGLE + x);
            R(0xED) = RD(0x9BD1u + r->y);
            R(0xEB) = RD(0x9BD3u + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) { c6_about(m, x); }
            R(0x11) = 0u;
            r->y = R(O_ANGLE + x);
            R(0x00) = RD(0x9BD5u + r->y);
            R(0x01) = 0x14u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) { c6_about(m, x); }
            pc = 0x9953u;
            continue;
        case 0x99BA:                                     /* (X: the failed search's, after $99DC) */
            R(O_HIT + r->x) = 0u;
            R(O_HP + r->x) = 0u;
            YH(0x99C2u, mm6_y_e9d3(m, r));
        case 0x99C5:
            J(mm6_l_face(m, r));
            R(O_T1 + x) = R(O_ANGLE + x);
            R(O_ANGLE + x) >>= 3;
            r->y = 0xC7u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x99BAu; continue; }
            r->y = R(0x8F);
            R(O_T0 + r->x) = r->y;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            ++R(O_T5 + x);
            r->y = 0x61u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x99F3:
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x99F8:
            YH(0x99F8u, mm6_y_e9d3(m, r));
        case 0x99FB:
            R(0x08) = 0xD7u;
            R(0x09) = 0x9Bu;
            r->y = R(O_ANGLE + x);
            R(0xED) = RD(0x9BCDu + r->y);
            R(0xEB) = RD(0x9BCFu + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            R(0x11) = 0u;
            r->y = R(O_ANGLE + x);
            R(0x00) = RD(0x9BD5u + r->y);
            R(0x01) = 0x18u;
            J(mm6_l_probe(m, r));
            if (!(R(0x11) & 1u)) { pc = 0x9A5Du; continue; }
            R(0x11) = 0u;
            r->y = R(O_ANGLE + x);
            R(0x00) = RD(0x9BD5u + r->y);
            R(0x01) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) & 1u) { pc = 0x9B2Fu; continue; }
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) == R(O_T1 + x)) { pc = 0x99F8u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x99F8u; continue; }
            pc = 0x9B11u;
            continue;
        case 0x9A5D:
            YH(0x9A5Du, mm6_y_e9d3(m, r));
        case 0x9A60:
            r->y = 0u;
            J(mm6_l_side(m, r));
            if ((uint8_t)(R(0x11) >> 3) != R(O_ANGLE + x)) { pc = 0x9B11u; continue; }
            R(O_T3 + x) = 0xFBu;
            R(O_T2 + x) = 0x80u;
            R(O_T4 + x) = 0u;
            cy = R(0x0486) >= R(O_X + x);
            a = (uint8_t)(R(0x0486) - R(O_X + x));
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + cy); }
            if (mm6_l_wide_dx(m, x, a) != a) { a = 0xF7u; }   /* (wide spawn: no 8-bit wrap, nor in the + 8) */
            a = (uint8_t)(a + 8u);
            R(O_T5 + x) = a;
            {
                unsigned v = ((unsigned)R(O_T4 + x) << 8 | R(O_T5 + x)) << 2;
                R(O_T5 + x) = (uint8_t)v;
                R(O_T4 + x) = (uint8_t)(v >> 8);
            }
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != 4u) {
                R(O_T4 + x) ^= 0xFFu;
                R(O_T5 + x) ^= 0xFFu;
                if (++R(O_T5 + x) == 0u) { ++R(O_T4 + x); }
            }
            /* fall through */
        case 0x9ABF:
            YH(0x9ABFu, mm6_y_e9d3(m, r));
        case 0x9AC2:
            R(0xED) = R(O_T4 + x);
            R(0xEB) = R(O_T5 + x);
            R(0x08) = 0xD7u;
            R(0x09) = 0x9Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(O_YHI + x) & 0x80u) {
                R(O_T2 + x) = 0u;
                R(O_T3 + x) = 0u;
                R(O_YHI + x) = 0u;
                R(O_Y + x) = 0u;
            }
            if (R(0x11) == 0u || (R(O_T2 + x) & 1u)) { pc = 0x9ABFu; continue; }
            pc = 0x99F3u;
            continue;
        case 0x9B11:
            c6_about(m, x);
            pc = 0x99F3u;
            continue;
        case 0x9B2F:
            r->y = 0u;
            J(mm6_l_side(m, r));
            if ((uint8_t)(R(0x11) >> 3) != R(O_ANGLE + x)) { pc = 0x9B11u; continue; }
            YH(0x9B3Cu, mm6_y_e9d3(m, r));
        case 0x9B3F:
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            for (;;) {                                           /* $9B47 */
                ++R(O_T5 + x);
                r->y = R(O_ANGLE + x);
                R(0x00) = RD(0x9BCBu + r->y);
                R(O_T4 + x) = (uint8_t)(R(O_T4 + x) - 0x10u);
                R(0x01) = R(O_T4 + x);
                if (R(O_T4 + x) < R(O_Y + x)) { break; }
                R(0x11) = 0u;
                J(mm6_l_probe(m, r));
                if (!(R(0x11) & 1u)) { break; }
            }
            if (R(O_T4 + x) < R(O_Y + x)) { pc = 0x9B11u; continue; }
            YH(0x9B74u, mm6_y_e9d3(m, r));
        case 0x9B77:
            r->y = R(O_T5 + x);
            R(O_T3 + x) = RD(0x9BAFu + r->y);
            R(O_T2 + r->y) = RD(0x9BBDu + r->y);          /* (STA $05DF,y) */
            /* fall through */
        case 0x9B86:
            YH(0x9B86u, mm6_y_e9d3(m, r));
        case 0x9B89:
            R(0x08) = 0xD7u;
            R(0x09) = 0x9Bu;
            r->y = R(O_ANGLE + x);
            R(0xED) = RD(0x9BD1u + r->y);
            R(0xEB) = RD(0x9BD3u + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x11) == 0u || (R(O_T2 + x) & 1u)) { pc = 0x9B86u; continue; }
            pc = 0x99F3u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $C7 (bank $29 $9BED): the walker's fuse -- rides it; after
 * $04B0 frames ends it (its type 0) and becomes the explosion $25 ------------- */
static int fuse_c7(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9BED:
            J(mm6_l_init(m, r, 0x9BEDu));
            R(O_T5 + x) = 4u;
            R(O_T4 + x) = 0xB0u;
            /* fall through */
        case 0x9BFA:
            YH(0x9BFAu, mm6_y_ea6a(m, r));
        case 0x9BFD:
            r->y = R(O_T0 + x);
            R(O_XHI + x) = R(O_XHI + r->y);
            R(O_X + x) = R(O_X + r->y);
            R(O_Y + x) = R(O_Y + r->y);
            R(O_FLAGS + x) = R(O_FLAGS + r->y);
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            if (--R(O_T4 + x) != 0u) { pc = 0x9BFAu; continue; }
            if (--R(O_T5 + x) != 0u) { pc = 0x9BFAu; continue; }
            R(O_TYPE + r->y) = 0u;
            R(O_HP + x) = 0xFFu;
            R(0xDC) = 0x35u;
            r->y = 0x25u;
            mm6_far(m, 0x9C37u, r);
            r->a = 0x44u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $C8 (bank $29 $9C4C): the walker's shield -- held before it
 * until the walker's fuse is lit, then falls away ------------------------------ */
static int shield_c8(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9C4C:
            J(mm6_l_init(m, r, 0x9C4Cu));
            /* fall through */
        case 0x9C4F:
            YH(0x9C4Fu, mm6_y_ea6a(m, r));
        case 0x9C52:
            r->y = R(O_T0 + x);
            R(O_FLAGS + x) = R(O_FLAGS + r->y);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            ++R(O_Y + x);
            ++R(O_Y + x);
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            if (R(O_T5 + r->y) == 0u) { pc = 0x9C4Fu; continue; }
            R(O_T0 + x) = (uint8_t)(R(O_ANGLE + r->y) ^ 1u);
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0xFDu;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x9C87:
            YH(0x9C87u, mm6_y_ea6a(m, r));
        case 0x9C8A:
            r->y = R(O_T0 + x);
            R(0xED) = RD(0x9BD1u + r->y);
            R(0xEB) = RD(0x9BD3u + r->y);
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);
            mm6_l_move(m, r);
            pc = 0x9C87u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $69 (bank $29 $8814): the bomber -- flies at Mega Man with its
 * bomb carrier ($6B) under it (Tomahawk Man's stage: its palette $D7), and
 * once over him, on the faster ------------------------------------------------- */
static int bomber_69(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8814:
            J(mm6_l_init(m, r, 0x8814u));
            if (R(0x51) == 5u) { J(mm6_palette(m, 0xD7u, r->x, r->y)); r->a = 0xD7u; }
            R(O_T1 + x) = 0u;
            J(mm6_l_face(m, r));
            r->y = 0x6Bu;
            J(c = mm6_l_new(m, r));
            if (c) { DELETE(); }
            r->y = R(0x8F);
            R(O_T0 + r->x) = r->y;
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            /* fall through */
        case 0x8842:
            YH(0x8842u, mm6_y_e9d3(m, r));
        case 0x8845:
            r->y = 6u;
            J(mm6_l_speed_move(m, r));
            R(0x00) = 0x18u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x8842u; continue; }
            ++R(O_T1 + x);
            /* fall through */
        case 0x885C:
            YH(0x885Cu, mm6_y_e9d3(m, r));
        case 0x885F:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x885Cu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $6A (bank $29 $8870): the bomb -- falls to the ground (or a
 * hit of weapon 3) and becomes the explosion $25 ------------------------------- */
static int bomb_6a(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8870:
            J(mm6_l_init(m, r, 0x8870u));
            R(0xDC) = 0x4Au;
            /* fall through */
        case 0x8877:
            YH(0x8877u, mm6_y_e9d3(m, r));
        case 0x887A:
            if (R(O_HIT + x) != 0x30u) {
                R(0x08) = 0xACu;
                R(0x09) = 0x88u;
                R(0xED) = 0u;
                R(0xEB) = 0u;
                J(mm6_l_fall_terrain(m, r, 0x2Au));
                if (!(R(0x11) & 1u) && !(R(0x12) & 1u)) { pc = 0x8877u; continue; }
            }
            r->y = 0x25u;
            mm6_far(m, 0x88A0u, r);
            r->a = 0x44u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $6B (bank $29 $88C2): the bomber's carrier -- under it until
 * over Mega Man (or the bomber hit), then drops the bomb ($6A, $24 off) ------- */
static int carrier_6b(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x88C2:
            J(mm6_l_init(m, r, 0x88C2u));
            J(mm6_l_flip(m, r));
            /* fall through */
        case 0x88C8:
            YH(0x88C8u, mm6_y_ea6a(m, r));
        case 0x88CB:
            r->y = R(O_T0 + x);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            if (R(O_TYPE + r->y) == 0u) { DELETE(); }
            if (!(R(O_HP + r->y) & 0x80u) && R(O_T1 + r->y) == 0u) { pc = 0x88C8u; continue; }
            R(O_T1 + x) = 0x10u;
            r->y = 0x2Au;
            J(mm6_l_anim(m, r));
            r->y = 0x6Au;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 0x24u;
                J(mm6_l_place(m, r, 2));
            }
            /* fall through */
        case 0x88FA:
            YH(0x88FAu, mm6_y_ea6a(m, r));
        case 0x88FD:
            r->y = R(O_T0 + x);
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            if (R(O_TYPE + r->y) == 0u) { DELETE(); }
            if (!(R(O_HP + r->y) & 0x80u)) { pc = 0x88FAu; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A2 (bank $29 $8DBB): the shield gunner -- turns to Mega Man
 * (30 frames), then opens: a shot ($A3, $27 off), 90 frames open (its
 * touch $14), 90 shut ($34) ---------------------------------------------------- */
static int gunner_a2(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8DBB:
            J(mm6_l_init(m, r, 0x8DBBu));
            R(O_ANGLE + x) = 0u;
            /* fall through */
        case 0x8DC3:
            r->y = 0x33u;
            J(mm6_l_anim(m, r));
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != R(O_ANGLE + x)) {
                R(O_ANGLE + x) = R(0x11);
                J(mm6_l_flip(m, r));
                R(O_T0 + x) = 0x1Eu;
                pc = 0x8DDDu;
                continue;
            }
            R(O_DMG + x) = 0x14u;
            YH(0x8DECu, mm6_y_ea1c(m, r));
        case 0x8DEF:
            r->y = 0xA3u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 0x27u;
                J(mm6_l_place(m, r, 0));
                r->x = x = R(0x8F);
                r->y = 0x34u;
                J(mm6_l_anim(m, r));
                R(O_T0 + x) = 0x5Au;
            }
            /* fall through */
        case 0x8E0F:
            YH(0x8E0Fu, mm6_y_ea1c(m, r));
        case 0x8E12:
            if (--R(O_T0 + x) != 0u) { pc = 0x8E0Fu; continue; }
            R(O_DMG + x) = 0x34u;
            r->y = 0x33u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x5Au;
            /* fall through */
        case 0x8DDD:
            YH(0x8DDDu, mm6_y_ea1c(m, r));
        case 0x8DE0:
            if (--R(O_T0 + x) != 0u) { pc = 0x8DDDu; continue; }
            pc = 0x8DC3u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A3 (bank $29 $8E2E): its shot, straight on ----------------------- */
static int shot_a3(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x8E2E:
            J(mm6_l_init(m, r, 0x8E2Eu));
            /* fall through */
        case 0x8E31:
            YH(0x8E31u, mm6_y_ea95(m, r));
        case 0x8E34:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x8E31u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $299EDA: the jumper's frame end -- off the screen deleted; a hit's
 * damage off its energy (0 at least); the yield. */
static int jumper_end(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    if (mm6_l_offscreen(m, r)) { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; }
    if (R(O_HIT + x) != 0u) {
        R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
        R(0xDC) = 0x35u;
        R(O_HIT + x) = 0u;
        r->a = (uint8_t)(R(O_HP + x) - R(0x00));
        R(O_HP + x) = r->a;
        if (r->a & 0x80u) { R(O_HP + x) = 0u; }
    }
    R(O_HIT + x) = 0u;
    return MM6_OBJ_YIELD;
}

/* ---- type $A7 (bank $29 $9060): the jumper -- crouches, faces Mega Man,
 * leaps; at energy 0 throws its bomb ($A8, $38 off) and bursts ($17)
 * (Knight Man's stage: its palette $66) ---------------------------------------- */
static int jumper_a7(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9060:
            J(mm6_l_init(m, r, 0x9060u));
            if (R(0x51) == 8u) { J(mm6_palette(m, 0x66u, r->x, r->y)); r->a = 0x66u; }
            R(O_T0 + x) = 1u;
            /* fall through */
        case 0x9073:
            YH(0x9073u, jumper_end(m, r));
        case 0x9076:
            if (R(O_HP + x) == 0u) { pc = 0x90F2u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x9073u; continue; }
            r->y = 0x42u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x908A:
            YH(0x908Au, jumper_end(m, r));
        case 0x908D:
            if (R(O_HP + x) == 0u) { pc = 0x90F2u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x908Au; continue; }
            J(mm6_l_face(m, r));
            r->y = 0x41u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x0Eu;
            /* fall through */
        case 0x90A4:
            YH(0x90A4u, jumper_end(m, r));
        case 0x90A7:
            if (R(O_HP + x) == 0u) { pc = 0x90F2u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x90A4u; continue; }
            r->y = 0x42u;
            J(mm6_l_anim(m, r));
            R(O_T2 + x) = 0x2Bu;
            R(O_T3 + x) = 0xFDu;
            /* fall through */
        case 0x90C0:
            YH(0x90C0u, jumper_end(m, r));
        case 0x90C3:
            if (R(O_HP + x) == 0u) { pc = 0x90F2u; continue; }
            r->y = 6u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x13u;
            R(0x09) = 0x91u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u) || (R(O_T2 + x) & 1u)) { pc = 0x90C0u; continue; }
            r->y = 0x43u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 8u;
            pc = 0x9073u;
            continue;
        case 0x90F2:
            YH(0x90F2u, mm6_y_ea6a(m, r));
        case 0x90F5:
            r->y = 0xA8u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x90F2u; continue; }
            r->y = R(0x8F);
            r->a = 0x38u;
            J(mm6_l_place(m, r, 2));
            r->x = R(0x8F);
            r->y = 0x17u;
            mm6_far(m, 0x9107u, r);
            r->a = 0x43u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A8 (bank $29 $9129): the jumper's bomb -- lobbed at Mega Man
 * (by the distance), the explosion $25 where it lands -------------------------- */
static int bomb_a8(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t a, cy;
    for (;;) {
        switch (pc) {
        case 0x9129:
            J(mm6_l_init(m, r, 0x9129u));
            R(0xDC) = 0x4Au;
            R(O_T3 + x) = 0xFBu;
            R(O_T2 + x) = 0x80u;
            R(O_T0 + x) = 0u;
            cy = R(0x0486) >= R(O_X + x);
            a = (uint8_t)(R(0x0486) - R(O_X + x));
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + cy); }
            a = mm6_l_wide_dx(m, x, a);               /* (wide spawn: no 8-bit wrap) */
            {
                unsigned v = (unsigned)a << 2;
                R(O_T1 + x) = (uint8_t)v;
                R(O_T0 + x) = (uint8_t)(v >> 8);
            }
            J(mm6_l_face(m, r));
            if (R(O_ANGLE + x) != 4u) {
                R(O_T0 + x) ^= 0xFFu;
                R(O_T1 + x) ^= 0xFFu;
                if (++R(O_T1 + x) == 0u) { ++R(O_T0 + x); }
            }
            /* fall through */
        case 0x917D:
            YH(0x917Du, mm6_y_e9d3(m, r));
        case 0x9180:
            R(0xED) = R(O_T0 + x);
            R(0xEB) = R(O_T1 + x);
            R(0x08) = 0xC2u;
            R(0x09) = 0x91u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(O_YHI + x) & 0x80u) {
                R(O_T2 + x) = 0u;
                R(O_T3 + x) = 0u;
                R(O_Y + x) = 0u;
                R(O_YHI + x) = 0u;
            }
            if (!(R(0x11) & 1u) && !(R(0x12) & 1u)) { pc = 0x917Du; continue; }
            r->y = 0x25u;
            mm6_far(m, 0x91B6u, r);
            r->a = 0x43u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $5E (bank $30 $9F69): 8 frames, then gone --------------------------- */
static int brief_5e(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9F69:
            J(mm6_l_init(m, r, 0x9F69u));
            R(O_T0 + x) = 8u;
            /* fall through */
        case 0x9F71:
            YH(0x9F71u, mm6_y_ea6a(m, r));
        case 0x9F74:
            if (--R(O_T0 + x) != 0u) { pc = 0x9F71u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Yamato Man (type $98: bank $31 $870E) -- UNVERIFIED (no boss tape
 * yet) ========================================================================== */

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

/* SEC LDA $0486 SBC $048E BPL / EOR #$FF ADC #$01: his distance from Mega
 * Man (the ADC with the SBC's carry). */
static uint8_t ym_dist(Mm6Machine *m)
{
    uint8_t c = R(0x0486) >= R(0x048E);
    uint8_t a = (uint8_t)(R(0x0486) - R(0x048E));
    if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + c); }
    return a;
}

/* $31898E: a new object of type Y at him ($03 off), its angle $03D6; its
 * slot in $062C and $0615. */
static void ym_new(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    J(c = mm6_l_new(m, r));
    if (!c) {
        r->a = r->x;
        R(0x062C) = r->a;
        R(0x0615) = r->a;
        R(O_ANGLE + r->x) = R(0x03D6);
        r->y = R(0x8F);
        r->a = 3u;
        J(mm6_l_place(m, r, 0));
    }
    r->x = R(0x8F);
}

/* $31883D: turned about, $05D1.$05BA negated. */
static void ym_about(Mm6Machine *m)
{
    R(0x03BF) ^= 0x40u;
    R(0x05BA) ^= 0xFFu;
    R(0x05D1) ^= 0xFFu;
    if (++R(0x05BA) == 0u) { ++R(0x05D1); }
}

/* $3FEC0A over $9BE2 by $05D1.$05BA, then $319AC5: the left wall. */
static void ym_leap(Mm6Machine *m, Mm6Regs *r)
{
    R(0xEB) = R(0x05BA);
    R(0xED) = R(0x05D1);
    R(0x08) = 0xE2u;
    R(0x09) = 0x9Bu;
    J(mm6_l_fall_terrain(m, r, 0x2Au));
    if (R(0x048E) < 0x20u) {
        R(0x12) = 1u;
        R(0x048E) = 0x20u;
    }
}

static int yamato_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned s;
    for (;;) {
        switch (pc) {
        case 0x870E:
            J(mm6_l_init(m, r, 0x870Eu));
            /* fall through */
        case 0x8711:                                  /* the next move: $9D4B by the random number */
            J(mm6_l_face(m, r));
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            if (r->y == R(0x05B9)) {
                if (R(O_T1 + x) < 2u) { goto next; }
                r->y ^= 1u;
            }
            R(0x05D0) = 0u;
        next:
            R(0x05B9) = r->y;
            ++R(0x05D0);
            R(0x08) = RD(0x89AAu + r->y);
            R(0x09) = RD(0x89ACu + r->y);
            pc = (uint16_t)(R(0x08) | (R(0x09) << 8));
            continue;
        case 0x8748:                                  /* standing */
            BH(0x8748u);
        case 0x874B:
            R(0x063E) = 8u;
            r->y = 0x12u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8755:
            BH(0x8755u);
        case 0x8758:
            if (--R(0x062C) != 0u) { pc = 0x8755u; continue; }
            if (R(0x05B9) == 0u || R(0x0615) == 0u) { pc = 0x8711u; continue; }
            r->y = R(0x0615);
            if (R(O_TYPE + r->y) == 0u) { pc = 0x8711u; continue; }
            pc = 0x8935u;
            continue;
        case 0x8772:                                  /* the leap, three spearheads ($B4) at the top */
            ++R(0x0641);
            r->y = 0x13u;
            J(mm6_l_anim(m, r));
            R(O_T5 + x) = 8u;
            /* fall through */
        case 0x877F:
            BH(0x877Fu);
        case 0x8782:
            if (--R(O_T5 + x) != 0u) { pc = 0x877Fu; continue; }
            r->y = 0x14u;
            J(mm6_l_anim(m, r));
            R(0x063E) = 1u;
            R(0x062C) = ym_dist(m);
            R(0x08) = 0xAEu;
            R(0x09) = 0x89u;
            J(mm6_l_pick(m, r));
            R(0x00) = 0u;
            R(0x01) = R(0x062C);
            if (r->y == 0u) {
                R(0x00) = (uint8_t)((R(0x01) & 1u) << 7);
                R(0x01) >>= 1;
            } else if (r->y == 1u) {
                R(0x03) = 3u;
                R(0x02) = 0u;
                J(divide(m, r));
                s = (unsigned)R(0x04) + R(0x04);
                R(0x00) = (uint8_t)s;
                R(0x01) = (uint8_t)(R(0x05) + R(0x05) + (s >> 8));
            }
            R(0x02) = 0xF2u;                          /* $87DD */
            R(0x03) = 0x37u;
            J(divide(m, r));
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != 4u) {
                R(0x04) ^= 0xFFu;
                R(0x05) ^= 0xFFu;
                if (++R(0x04) == 0u) { ++R(0x05); }
            }
            R(0x05BA) = R(0x04);
            R(0x05D1) = R(0x05);
            R(0x05E7) = 0xADu;
            R(0x05FE) = 0xF9u;
            /* fall through */
        case 0x8817:
            BH(0x8817u);
        case 0x881A:
            if (R(O_HIT + x) == 0x14u) {
                ym_about(m);
            } else {
                J(ym_leap(m, r));
                if (R(0x12) != 0u) { ym_about(m); }
            }
            if ((R(0x05FE) & 0x80u) || R(0x05FE) == 0u) { pc = 0x8817u; continue; }
            r->y = 0u;
            J(mm6_l_aim(m, r));
            R(0x03D6) = R(0x11);
            R(0x0615) = 0u;
            r->y = 0xB4u;
            J(ym_new(m, r));
            ++R(0x03D6);
            r->y = 0xB4u;
            J(ym_new(m, r));
            --R(0x03D6);
            --R(0x03D6);
            r->y = 0xB4u;
            J(ym_new(m, r));
            R(0x0615) = 0u;
            /* fall through */
        case 0x8890:
            BH(0x8890u);
        case 0x8893:
            J(ym_leap(m, r));
            if (R(0x12) != 0u) { ym_about(m); }
            if (R(0x11) == 0u) { pc = 0x8890u; continue; }
            R(0xDC) = 0x4Cu;
            r->y = 0x12u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x88DC:
            BH(0x88DCu);
        case 0x88DF:
            if (R(0x0615) != 3u) { pc = 0x88DCu; continue; }
            R(0x0641) = 0u;
            R(0x062C) = 0x1Eu;
            pc = 0x8748u;
            continue;
        case 0x88F3:                                  /* the spear ($97) thrown; */
            r->y = 0x14u;                             /* the chain pulls him after it */
            J(mm6_l_anim(m, r));
            R(0x063E) = 8u;
            R(0x062C) = ym_dist(m);
            R(0x01) = R(0x062C);
            R(0x00) = 0u;
            J(mm6_l_face(m, r));
            R(O_T4 + x) = 0u;
            r->y = 0x97u;
            J(ym_new(m, r));
            if (R(0x0615) == 0u) { pc = 0x8981u; continue; }
            R(0x05FE) = 0x28u;
            /* fall through */
        case 0x892D:
            BH(0x892Du);
        case 0x8930:
            if (--R(O_T3 + x) != 0u) { pc = 0x892Du; continue; }
            /* fall through */
        case 0x8935:
            R(0x063E) = 5u;
            r->y = 0x16u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x893F:
            R(0x05BA) = R(0x0486);                   /* (Mega Man's place kept: the swap undone) */
            R(0x05D1) = R(0x04CB);
            BH(0x8966u);
        case 0x8969:
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0xE2u;
            R(0x09) = 0x9Bu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            r->y = R(0x0615);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x893Fu; continue; }
            /* fall through */
        case 0x8981:
            R(0x0615) = 0u;
            R(0x062C) = 0x1Eu;
            pc = 0x8748u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $97 (bank $31 $89B7): his spear -- flies (its $8A37 picture by
 * the angle) to a wall or a hit of weapon 3, then drops and waits for him ---- */
static int spear_97(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x89B7:
            J(mm6_l_init(m, r, 0x89B7u));
            r->y = RD(0x8A37u + R(O_ANGLE + x));
            J(mm6_l_anim(m, r));
            J(mm6_l_flip(m, r));
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x89CB:
            YH(0x89CBu, mm6_y_ea6a(m, r));
        case 0x89CE:
            if (R(0x03ED) & 0x80u) { DELETE(); }      /* $319C22: he is gone */
            r->y = 8u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x47u;
            R(0x09) = 0x8Au;
            J(mm6_l_move_terrain(m, r));
            if (R(O_HIT + x) != 0x30u && !(R(0x11) & 1u) && !(R(0x12) & 1u)) { pc = 0x89CBu; continue; }
            r->y = 0x17u;
            J(mm6_l_anim(m, r));
            R(O_FLAGS + x) = 0x80u;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x8A03:
            YH(0x8A03u, mm6_y_ea6a(m, r));
        case 0x8A06:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            r->y = 0u;
            J(mm6_l_speeds(m, r));
            R(0x08) = 0x47u;
            R(0x09) = 0x8Au;
            J(mm6_l_move_terrain(m, r));
            if (R(0x11) == 0u) { pc = 0x8A03u; continue; }
            /* fall through */
        case 0x8A1D:
            YH(0x8A1Du, mm6_y_ea6a(m, r));
        case 0x8A20:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            R(0x00) = 0x10u;
            R(0x01) = 0x10u;
            r->y = 8u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { pc = 0x8A1Du; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $B4 (bank $31 $8A5D): a spearhead -- straight on until off the
 * screen, a hit of weapon 3 or he is gone; $0615 counts them out ------------- */
static int head_b4(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8A5D:
            J(mm6_l_init(m, r, 0x8A5Du));
            r->y = RD(0x8A37u + R(O_ANGLE + x));
            J(mm6_l_anim(m, r));
            J(mm6_l_flip(m, r));
            R(0xDC) = 0x42u;
            /* fall through */
        case 0x8A71:                                  /* JSR $8A7C: the yield (or gone) */
            if (mm6_l_offscreen(m, r) || R(O_HIT + x) == 0x30u || (R(0x03ED) & 0x80u)) {
                ++R(0x0615);
                DELETE();
            }
            YIELD(0x8A71u);
        case 0x8A74:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            pc = 0x8A71u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_yamato_code[] = {
    { 0x29, 0x968D, 0x96F7, gun_c2 },
    { 0x29, 0x9700, 0x9799, shell_c3 },
    { 0x29, 0x9811, 0x983B, rider_cc },
    { 0x29, 0x9844, 0x98AE, gunner_c5 },
    { 0x29, 0x9928, 0x9BAC, walker_c6 },
    { 0x29, 0x9BED, 0x9C40, fuse_c7 },
    { 0x29, 0x9C4C, 0x9CA2, shield_c8 },
    { 0x29, 0x8814, 0x8867, bomber_69 },
    { 0x29, 0x8870, 0x88A9, bomb_6a },
    { 0x29, 0x88C2, 0x890F, carrier_6b },
    { 0x29, 0x8DBB, 0x8E26, gunner_a2 },
    { 0x29, 0x8E2E, 0x8E39, shot_a3 },
    { 0x29, 0x9060, 0x9110, jumper_a7 },
    { 0x29, 0x9129, 0x91BF, bomb_a8 },
    { 0x30, 0x9F69, 0x9F79, brief_5e },
    { 0x31, 0x870E, 0x8981, yamato_man },           /* (unverified) */
    { 0x31, 0x89B7, 0x8A20, spear_97 },
    { 0x31, 0x8A5D, 0x8A74, head_b4 },
};
const unsigned mm6_yamato_ncode = sizeof mm6_yamato_code / sizeof mm6_yamato_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
int mm6_yamato_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x86FA:                                      /* $3986FA: the checkpoint at screen $0A ($398416) */
        r->a = 0x0Au;
        if (R(0x57) == 0x0Au) {
            R(0x0684) = 0x0Au;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    case 0x8733:                                      /* $398733: palette $5D ($069E); thread 7 unless thread 2 */
        R(0x069E) = 0x5Du;                            /* runs ($3987A6: $23) */
        J(mm6_palette(m, 0x5Du, r->x, r->y));
        goto a6;                                      /* JMP $3987A6 */
    case 0x87A6:                                      /* $3987A6: thread 7 unless thread 2 runs ($23); the
                                                         other way's screen $1A */
    a6:
        r->a = R(0x23);
        if (r->a != 0u) { return 0; }
        r->x = 7u;
        J(mm6_thread_create(m, 7u));
        r->y = RD(0xC632u + 7u);
        r->a = RD(0xC683u + 7u);
        return 0;
    case 0x87E8:                                      /* $3987E8: on screen 3, thread 2 stopped, palette $6C */
        r->a = R(0x57);
        if (r->a != 3u) { return 0; }
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        R(0x069E) = 0x6Cu;
        J(mm6_palette(m, 0x6Cu, r->x, r->y));
        return 0;
    case 0x880A:                                      /* $39880A: on screen $12, thread $0A */
        r->a = R(0x57);
        if (r->a != 0x12u) { return 0; }
        r->x = 0x0Au;
        J(mm6_thread_create(m, 0x0Au));
        r->y = RD(0xC632u + 0x0Au);
        r->a = RD(0xC683u + 0x0Au);
        return 0;
    case 0x8820:                                      /* $398820: the checkpoint at screen $0E, as it is ($39841A) */
        R(0x0684) = 0x0Eu;
        R(0x0685) = R(0x064F);
        R(0x0686) = R(0x069E);
        r->a = R(0x069E);
        return 0;
    case 0x8755:                                      /* $398755 (unverified): the big one ($D0) into slot 8 (far $41); */
        r->x = 8u;                                    /* then as Tomahawk's $39861B: waited for, the */
        r->y = 0xD0u;                                 /* platform ($7F: $D0, $90) and the texts */
        mm6_l_spawn_far(m, r, 0x8759u);
        R(0x05C7) = 1u;
        *next = 0x8765u;                              /* JSR $E468 at $398762 */
        return 1;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_yamato_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    Mm6Regs r;
    int c;
    r.x = x;
    r.a = 0u;
    r.y = (uint8_t)(R(0x0441u + x) + 1u);             /* (Y as the object resumed: its bank + 1) */
    switch (pc) {
    case 0x8765:                                      /* $398765: till the big one is gone ($05C7) */
        if (R(0x05C7) != 0u) { *next = 0x8765u; return 1; }
        /* fall through */
    case 0x8774:                                      /* $39876A: the platform ($7F) when a slot is free */
        r.y = 0x7Fu;
        J(c = mm6_l_new(m, &r));
        if (c) { *next = 0x8774u; return 1; }        /* (JSR $E468 at $398771) */
        x = r.x;
        R(O_T0 + x) = 3u;
        R(O_T1 + x) = 0x9Du;
        R(0x05F5) = 0x9Du;
        R(O_X + x) = 0xD0u;
        R(O_Y + x) = 0x90u;
        R(0x05C7) = x;
        *next = 0x8651u;                              /* JMP $39864E: JSR $E468 there (Tomahawk's resume on) */
        return 1;
    default:
        return -1;
    }
}

/* ---- thread 7 ($3987B0, by $C5C7 from $3987A6): CHR sets $9A, $9B, $9C
 * into thread 3's ring ($CAAA), 4 frames each ($3987D4), while the camera
 * is on screen $1A, $1B, $13 or $14; then done ($C5E6) ---------------------------- */
int mm6_yamato_thread(Mm6Machine *m, uint8_t t, uint16_t pc)
{
    uint8_t a;
    if (pc == 0x87B5u || pc == 0x87BAu || pc == 0x87BFu) {
        m->sp = (uint8_t)(m->sp + 2u);                /* back from $C5F6 inside $3987D4: its RTS */
    }
    for (;;) {
        switch (pc) {
        case 0x87B0: a = 0x9Au; break;
        case 0x87B5: a = 0x9Bu; break;
        case 0x87BA: a = 0x9Cu; break;
        case 0x87BF:
            a = R(0x57);
            if (a == 0x1Au || a == 0x1Bu || a == 0x13u || a == 0x14u) { pc = 0x87B0u; continue; }
            R(0x21u + R(0x33)) = 0u;                  /* JMP $C5E6 */
            return 1;
        default:
            return 0;
        }
        m->sp = (uint8_t)(m->sp - 2u);                /* JSR $3987D4 */
        J(mm6_chr_queue(m, a));
        J(mm6_yield(m, 4u));                          /* JSR $C5F6 at $3987D9 */
        m->tpc[t] = (uint16_t)(pc + 5u);
        return 1;
    }
}
