/* mm6_enemies_wind.c -- Wind Man's stage ($51 = 1; docs/MM456_PORT_PLAN.md,
 * R5): its enemies, its screen routines (bank $39) and its boss, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"



/* ---- type $27 (bank $30 $8D0F): the mortar -- faces Mega Man; with him
 * within $34 rows (of its point $0C below) it lobs a shell ($28) and rests -- */
static int mortar(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8D0F:
            J(mm6_l_init(m, r, 0x8D0Fu));
            J(mm6_l_face(m, r));
            R(O_T0 + x) = 1u;
            /* fall through */
        case 0x8D1A:
            YH(0x8D1Au, mm6_y_e9d3(m, r));
        case 0x8D1D:
            R(O_T4 + x) = R(O_Y + x);
            R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x0Cu);
            R(0x00) = 0u;
            R(0x01) = 0x34u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            R(O_Y + x) = R(O_T4 + x);
            if (R(0x11) == 0u) { pc = 0x8D1Au; continue; }
            /* fall through */
        case 0x8D3E:
            YH(0x8D3Eu, mm6_y_e9d3(m, r));
        case 0x8D41:
            J(mm6_l_face(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8D3Eu; continue; }
            r->y = 0x28u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
                r->a = 0x0Bu;
                J(mm6_l_place(m, r, 0));
            }
            r->x = R(0x8F);
            r->y = 0xBDu;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x8D69:
            YH(0x8D69u, mm6_y_e9d3(m, r));
        case 0x8D6C:
            if (--R(O_T0 + x) != 0u) { pc = 0x8D69u; continue; }
            r->y = 0xBCu;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x1Eu;
            pc = 0x8D1Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $28 (bank $30 $8D83): the mortar's shell -- with Mega Man not
 * within $28 columns it becomes a $2E at once; else flies (speeds 7) ------- */
static int shell(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8D83:
            J(mm6_l_init(m, r, 0x8D83u));
            R(0x00) = 0x28u;
            R(0x01) = 0u;
            R(O_T0 + x) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) {
                r->y = 0x2Eu;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    R(O_T0 + r->x) = 0xBFu;
                    R(0x0458u + r->x) = 0x20u;
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
                DELETE();
            }
            R(0xDC) = 0x42u;
            r->y = 0xBEu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8DBE:
            YH(0x8DBEu, mm6_y_ea6a(m, r));
        case 0x8DC1:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            pc = 0x8DBEu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $29 (bank $30 $8DCF): the hopper that walks to Mega Man -- runs
 * his way over the terrain ($8EBE's probes), turns about at a wall or when
 * he passes it, and bobs after a landing ------------------------------------ */
static int walker29(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8DCF:
            J(mm6_l_init(m, r, 0x8DCFu));
            if (R(0x51) != 1u) {
                J(mm6_palette(m, R(0x51) == 6u ? 0x7Eu : 0xE1u, r->x, r->y));
            }
            J(mm6_l_face(m, r));
            R(O_T4 + x) = R(O_ANGLE + x);
            /* fall through */
        case 0x8DF2:
            R(O_T0 + x) = 0x80u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x8DFC:
            YH(0x8DFCu, mm6_y_e9d3(m, r));
        case 0x8DFF:
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != R(O_T4 + x)) {
                R(O_T4 + x) = R(0x11);
                R(O_T5 + x) = 0x1Eu;
                pc = 0x8E76u;
                continue;
            }
            r->y = 0u;
            r->a = 0u;
            J(mm6_l_accel_x(m, r));
            R(0x08) = 0xBEu;
            R(0x09) = 0x8Eu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) != 0u) { pc = 0x8E99u; continue; }
            /* fall through */
        case 0x8E22:
            if (R(O_T3 + x) == 0u) { pc = 0x8DFCu; continue; }
            /* fall through */
        case 0x8E27:
            YH(0x8E27u, mm6_y_e9d3(m, r));
        case 0x8E2A:
            R(0xED) = 0u;
            R(0xEB) = 0u;
            R(0x08) = 0xBEu;
            R(0x09) = 0x8Eu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(O_T3 + x) != 0u) { pc = 0x8E27u; continue; }
            R(O_T0 + x) = 0x0Cu;
            R(O_T1 + x) = 1u;
            /* fall through */
        case 0x8E4A:
            YH(0x8E4Au, mm6_y_e9d3(m, r));
        case 0x8E4D:
            if (--R(O_T1 + x) == 0u) {
                r->y = (uint8_t)(R(O_T0 + x) & 1u);
                R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0x8ECEu + r->y));
                R(O_T1 + x) = 3u;
            }
            if (--R(O_T0 + x) != 0u) { pc = 0x8E4Au; continue; }
            pc = 0x8DF2u;
            continue;
        case 0x8E76:
            YH(0x8E76u, mm6_y_e9d3(m, r));
        case 0x8E79:
            r->y = 0u;
            r->a = 0u;
            J(mm6_l_accel_x(m, r));
            R(0x08) = 0xBEu;
            R(0x09) = 0x8Eu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(O_T3 + x) != 0u) { pc = 0x8E27u; continue; }
            if (R(0x12) == 0u && --R(O_T5 + x) != 0u) { pc = 0x8E76u; continue; }
            /* fall through */
        case 0x8E99:
            R(O_ANGLE + x) ^= 8u;
            R(O_T5 + x) = 0x18u;
            r->y = 0x7Fu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8EAB:
            YH(0x8EABu, mm6_y_e9d3(m, r));
        case 0x8EAE:
            if (--R(O_T5 + x) != 0u) { pc = 0x8EABu; continue; }
            r->y = 0x7Eu;
            J(mm6_l_anim(m, r));
            J(mm6_l_flip(m, r));
            pc = 0x8E22u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $2E (bank $30 $9332): the shell's burst -- thrown up ($80 by
 * $FB) and across at 4 times Mega Man's distance, falling (speeds 3) ------ */
static int burst(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned d;
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0x9332:
            J(mm6_l_init(m, r, 0x9332u));
            R(0xDC) = 0x43u;
            r->y = R(O_T0 + x);
            J(mm6_l_anim(m, r));
            R(O_ANGLE + x) = 8u;
            R(O_T5 + x) = 0xFBu;
            R(O_T4 + x) = 0x80u;
            R(O_T0 + x) = 0u;
            d = (unsigned)R(0x0486) - R(O_X + x);
            a = (uint8_t)d;
            if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u + (d > 0xFFu ? 0u : 1u)); }
            a = mm6_l_wide_dx(m, x, a);               /* (wide spawn: no 8-bit wrap) */
            d = (unsigned)a << 2;
            R(O_T1 + x) = (uint8_t)d;
            R(O_T0 + x) = (uint8_t)(d >> 8);
            r->y = 0u;
            J(mm6_l_side(m, r));
            if (R(0x11) != 4u) {
                R(O_T0 + x) ^= 0xFFu;
                R(O_T1 + x) ^= 0xFFu;
                if (++R(O_T1 + x) == 0u) { ++R(O_T0 + x); }
            }
            /* fall through */
        case 0x9390:
            YH(0x9390u, mm6_y_ea7c(m, r));
        case 0x9393:
            R(0xED) = R(O_T0 + x);
            R(0xEB) = R(O_T1 + x);
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            pc = 0x9390u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $1B (bank $30 $8851): the flier on a square beat -- facing Mega
 * Man it drifts ($896B) and rises and sinks by its phase ($05C8), and every
 * $2D frames drops a bomb ($1C) ---------------------------------------------- */
static int square(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    uint8_t a;
    for (;;) {
        switch (pc) {
        case 0x8851:
            J(mm6_l_init(m, r, 0x8851u));
            R(O_T0 + x) = 0x2Du;
            R(O_T4 + x) = 0x10u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x8863:
            J(mm6_l_face(m, r));
            YH(0x8866u, mm6_y_e9d3(m, r));
        case 0x8869:
            if (--R(O_T0 + x) == 0u) { pc = 0x892Bu; continue; }
            /* fall through */
        case 0x8871:
            R(0xED) = 0u;
            R(0xEB) = 0u;
            R(0xEC) = 0u;
            a = (uint8_t)(R(O_T1 + x) & 3u);
            if (a == 1u) { pc = 0x88C5u; continue; }
            if (a == 2u) { pc = 0x88FAu; continue; }
            R(0xEE) = RD(0x896Bu + (R(O_T1 + x) >> 7));
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            if (--R(O_T4 + x) != 0u) { pc = 0x8863u; continue; }
            YH(0x88A0u, mm6_y_e9d3(m, r));
        case 0x88A3:
            R(O_T1 + x) = (uint8_t)((R(O_T1 + x) + 1u) & 0x83u);
            if (R(O_T1 + x) & 3u) {
                R(O_T4 + x) = 0u;
                R(O_T5 + x) = 1u;
            } else {
                R(O_T4 + x) = 0x10u;
            }
            pc = 0x8863u;
            continue;
        case 0x88C5:
            YH(0x88C5u, mm6_y_e9d3(m, r));
        case 0x88C8:
            R(O_ANGLE + x) = RD(0x8969u + (R(O_T1 + x) >> 7));
            r->y = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_decel_y(m, r));
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            if (R(O_T4 + x) == 0u) {
                R(O_T1 + x) = (uint8_t)((R(O_T1 + x) + 1u) ^ 0x80u);
                R(O_T5 + x) = 0u;
            }
            pc = 0x8863u;
            continue;
        case 0x88FA:
            YH(0x88FAu, mm6_y_e9d3(m, r));
        case 0x88FD:
            R(0x00) = (uint8_t)(R(O_T1 + x) >> 7);
            R(O_ANGLE + x) = RD(0x8969u + R(0x00));
            r->y = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            if (R(O_T4 + x) == 0u) {
                ++R(O_T1 + x);
                R(O_T4 + x) = 0x10u;
            }
            pc = 0x8863u;
            continue;
        case 0x892B:
            YH(0x892Bu, mm6_y_e9d3(m, r));
        case 0x892E:
            r->y = 0x64u;
            J(mm6_l_anim(m, r));
            r->y = 0x1Cu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = R(O_ANGLE + r->y);
                R(O_ANGLE + r->x) = r->a;
                R(O_ANGLE + r->y) = (uint8_t)(r->a >> 3);
                r->a = 0x0Eu;
                J(mm6_l_place(m, r, 1));
            }
            r->x = R(0x8F);
            R(O_T0 + x) = 3u;
            /* fall through */
        case 0x8954:
            YH(0x8954u, mm6_y_e9d3(m, r));
        case 0x8957:
            if (--R(O_T0 + x) != 0u) { pc = 0x8954u; continue; }
            r->y = 0x63u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x2Du;
            pc = 0x8871u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $1C (bank $30 $8983): the flier's bomb -- with Mega Man within
 * $40 columns it drops at once, else out $10 frames (speeds 7); bursts
 * ($25) on the terrain ------------------------------------------------------- */
static int drop(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8983:
            J(mm6_l_init(m, r, 0x8983u));
            R(0x00) = 0x40u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) != 0u) { pc = 0x89BBu; continue; }
            R(O_T0 + x) = 0x10u;
            /* fall through */
        case 0x899A:
            YH(0x899Au, mm6_y_e9d3(m, r));
        case 0x899D:
            r->y = 7u;
            R(0x08) = 0x01u;
            R(0x09) = 0x8Au;
            J(mm6_l_speed_move_terrain(m, r));
            if ((R(0x11) & 1u) || (R(0x12) & 1u)) { pc = 0x89EFu; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x899Au; continue; }
            /* fall through */
        case 0x89BB:
            R(O_T0 + x) = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            R(O_T1 + x) = 3u;
            /* fall through */
        case 0x89CB:
            YH(0x89CBu, mm6_y_e9d3(m, r));
        case 0x89CE:
            r->y = 1u;
            J(mm6_l_decel_x(m, r));
            r->y = 0u;
            J(mm6_l_accel_y(m, r));
            R(0x08) = 0x01u;
            R(0x09) = 0x8Au;
            J(mm6_l_move_terrain(m, r));
            if (!(R(0x12) & 1u) && !(R(0x11) & 1u)) { pc = 0x89CBu; continue; }
            /* fall through */
        case 0x89EF:
            R(0xDC) = 0x35u;
            r->y = 0x25u;
            mm6_far(m, 0x89F5u, r);
            r->a = 0x42u;
            R(O_T2 + r->x) = r->a;
            DONE(r->a);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $36 (bank $30 $9999) and kin ($9988: its flags $80): the fan --
 * its wind is Mega Man's side's; here the sound as he comes within $10
 * columns ------------------------------------------------------------------- */
static int fan(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9988:
            J(mm6_l_init(m, r, 0x9988u));
            R(O_FLAGS + x) = 0x80u;
            R(O_T0 + x) = 0u;
            pc = 0x99A1u;
            continue;
        case 0x9999:
            J(mm6_l_init(m, r, 0x9999u));
            R(O_T0 + x) = 0u;
            /* fall through */
        case 0x99A1:
            YH(0x99A1u, mm6_y_ea6a(m, r));
        case 0x99A4:
            R(0x00) = 0x10u;
            R(0x01) = 0u;
            r->y = 0u;
            J(mm6_l_near(m, r));
            if (R(0x11) == 0u) { R(O_T0 + x) = 0u; pc = 0x99A1u; continue; }
            if (R(O_T0 + x) != 0u) { pc = 0x99A1u; continue; }
            R(0xDC) = 0x4Fu;
            R(O_T0 + x) = 1u;
            pc = 0x99A1u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $34 (bank $30 $98D1): the floating platform's rider base -- sets
 * its platform ($35) and, once a shot of weapon 2 hits the platform with it
 * at or below Mega Man, drops it $14 frames later and turns about ---------- */
static int float_base(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x98D1:
            J(mm6_l_init(m, r, 0x98D1u));
            J(mm6_l_face(m, r));
            if (R(0x51) == 0x0Cu) {
                R(O_ANGLE + x) = 0x0Cu;
                J(mm6_l_flip(m, r));
            }
            /* fall through */
        case 0x98E5:
            YH(0x98E5u, mm6_y_ea6a(m, r));
        case 0x98E8:
            r->y = 0xA4u;
            J(mm6_l_anim(m, r));
            J(mm6_l_flip(m, r));
            r->y = 0x35u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x98E5u; continue; }
            r->y = R(0x8F);
            R(O_T0 + r->y) = r->x;
            R(O_T1 + r->x) = r->y;
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->a = 0x0Cu;
            J(mm6_l_place(m, r, 0));
            r->x = R(0x8F);
            /* fall through */
        case 0x990E:
            R(O_HIT + r->y) = 0u;
            YH(0x9913u, mm6_y_ea6a(m, r));
        case 0x9916:
            r->y = R(O_T0 + x);
            if (R(O_HIT + r->y) != 0x20u) { pc = 0x990Eu; continue; }
            if (R(O_Y + r->y) < R(0x04CB)) { pc = 0x990Eu; continue; }
            R(O_T1 + x) = 0x14u;
            /* fall through */
        case 0x9932:
            YH(0x9932u, mm6_y_ea6a(m, r));
        case 0x9935:
            if (--R(O_T1 + x) != 0u) { pc = 0x9932u; continue; }
            r->y = R(O_T0 + x);
            R(O_HIT + r->y) = 0u;
            R(O_TYPE + r->y) = 0u;
            R(O_T1 + x) = 0x0Bu;
            r->y = 0xA5u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x9950:
            YH(0x9950u, mm6_y_ea6a(m, r));
        case 0x9953:
            if (--R(O_T1 + x) != 0u) { pc = 0x9950u; continue; }
            R(O_ANGLE + x) ^= 8u;
            if (R(O_ANGLE + x) != 0u) { pc = 0x98E5u; continue; }
            mm6_fault(m, 0x309962u);                  /* on into the bytes after */
            return MM6_OBJ_NONE;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $35 (bank $30 $9968): the platform -- solid ($03B7 bit 0) while
 * its base's slot holds an object ---------------------------------------- */
static int float_top(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9968:
            J(mm6_l_init(m, r, 0x9968u));
            R(O_FLAGS + x) |= 1u;
            /* fall through */
        case 0x9973:
            YIELD(0x9973u);
        case 0x9976:
            r->y = R(O_T1 + x);
            if (R(O_TYPE + r->y) != 0u) { pc = 0x9973u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $2D (bank $30 $953B): the umbrella walker -- walks the floor
 * ($971B's probes; $972B/$972F ahead and below), turns at walls and ledges;
 * with Mega Man above it opens its umbrella ($3A) and walks under it; a hit
 * stuns it (weapon $13: $3C frames), a hit of $14 is taken ($E9D3) --------- */
static void w2d_ahead(Mm6Machine *m, Mm6Regs *r, uint16_t t)   /* $96CA / $96AF */
{
    uint8_t y = (uint8_t)((R(O_ANGLE + r->x) >> 2) & 2u);
    R(0x11) = 0u;
    R(0x00) = RD(t + y);
    R(0x01) = RD(t + y + 1u);
    r->y = (uint8_t)(y + 1u);
    J(mm6_l_probe(m, r));
}

static void w2d_above(Mm6Machine *m, Mm6Regs *r)                 /* $96E5 */
{
    uint8_t x = r->x;
    R(O_T4 + x) = R(O_Y + x);
    R(O_Y + x) = (uint8_t)(R(O_Y + x) - 3u);
    R(0x00) = 0u;
    R(0x01) = 4u;
    r->y = 0u;
    J(mm6_l_near(m, r));
    R(O_Y + x) = R(O_T4 + x);
}

/* JSR $970C at `site`: a hit of $14 taken ($E9D3, yielding) */
#define W2D_HIT(site) case (site): \
    if (R(O_HIT + x) == 0x14u) { YH((site), mm6_y_e9d3(m, r)); } /* fall through */ \
    case (site) + 3u:

static int umbrella(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x953B:
            J(mm6_l_init(m, r, 0x953Bu));
            if (R(0x51) == 6u) { J(mm6_palette(m, 0xEBu, r->x, r->y)); }
            /* fall through */
        case 0x9549:                                  /* (not a resume point: type $73's JMP, R5) */
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(O_ANGLE + x) = R(0x11);
            /* fall through */
        case 0x9551:
            r->a = 0u;
            YH(0x9553u, mm6_y_eab3(m, r));
        W2D_HIT(0x9556u)
            R(0x08) = 0x1Bu;
            R(0x09) = 0x97u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (!(R(0x11) & 1u)) { pc = 0x9551u; continue; }
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x9578:
            r->a = 0u;
            YH(0x957Au, mm6_y_eab3(m, r));
        W2D_HIT(0x957Du)
            if (R(O_HIT + x) != 0u) { pc = 0x9625u; continue; }
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            J(w2d_ahead(m, r, 0x972Bu));
            if (!(R(0x11) & 1u)) { R(O_ANGLE + x) ^= 8u; }
            r->a = 0u;
            YH(0x959Bu, mm6_y_eab3(m, r));
        W2D_HIT(0x959Eu)
            if (R(O_HIT + x) != 0u) { pc = 0x9625u; continue; }
            J(w2d_ahead(m, r, 0x972Fu));
            if (R(0x11) & 1u) { R(O_ANGLE + x) ^= 8u; }
            J(w2d_above(m, r));
            if (R(0x11) == 0u) { pc = 0x9578u; continue; }
            r->y = 0xB8u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x95BE:
            r->a = 0u;
            YH(0x95C0u, mm6_y_eab3(m, r));
        W2D_HIT(0x95C3u)
            r->y = 0x3Au;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x95BEu; continue; }
            r->y = R(0x8F);
            R(O_T2 + r->y) = r->x;
            R(O_T1 + r->x) = r->y;
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->x = R(0x8F);
            R(O_T1 + x) = 2u;
            R(O_T0 + x) = 0u;
            /* fall through */
        case 0x95E9:
            r->a = 0u;
            YH(0x95EBu, mm6_y_eab3(m, r));
        W2D_HIT(0x95EEu)
            J(w2d_above(m, r));
            if (R(0x11) == 0u) { pc = 0x965Fu; continue; }
            if (R(O_HIT + x) != 0u) {
                r->y = 0xB9u;
                J(mm6_l_anim(m, r));
                r->y = R(O_T2 + x);
                R(O_TYPE + r->y) = 0u;
                pc = 0x9625u;
                continue;
            }
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            J(w2d_ahead(m, r, 0x972Bu));
            if (!(R(0x11) & 1u)) { pc = 0x965Cu; continue; }
            J(w2d_ahead(m, r, 0x972Fu));
            if (R(0x11) & 1u) { pc = 0x965Cu; continue; }
            pc = 0x95E9u;
            continue;
        case 0x9625:
            R(O_T0 + x) = (R(O_HIT + x) == 0x13u && R(0x9B) == 0u) ? 0x3Cu : 4u;
            /* fall through */
        case 0x963C:
            r->a = 0u;
            YH(0x963Eu, mm6_y_eab3(m, r));
        W2D_HIT(0x9641u)
            if (--R(O_T0 + x) != 0u) { pc = 0x963Cu; continue; }
            R(O_HIT + x) = 0u;
            pc = 0x9578u;
            continue;
        case 0x9651:
            R(O_ANGLE + x) ^= 8u;
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x9578u;
            continue;
        case 0x965C:
            R(O_ANGLE + x) ^= 8u;
            /* fall through */
        case 0x965F:
            r->y = R(O_T2 + x);
            R(O_TYPE + r->y) = 0u;
            r->y = 0xB9u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x966D:
            r->a = 0u;
            YH(0x966Fu, mm6_y_eab3(m, r));
        W2D_HIT(0x9672u)
            if (R(O_HIT + x) != 0u) { pc = 0x9625u; continue; }
            if (R(O_T1 + x) == 0u) { pc = 0x9578u; continue; }
            r->y = 1u;
            J(mm6_l_decel_x(m, r));
            R(0xEE) = 0u;
            R(0xEC) = 0u;
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            r->a = 0u;
            YH(0x968Fu, mm6_y_eab3(m, r));
        W2D_HIT(0x9692u)
            if (R(O_HIT + x) != 0u) { pc = 0x9625u; continue; }
            J(w2d_ahead(m, r, 0x972Bu));
            if (!(R(0x11) & 1u)) { pc = 0x9651u; continue; }
            J(w2d_ahead(m, r, 0x972Fu));
            if (R(0x11) & 1u) { pc = 0x9651u; continue; }
            pc = 0x966Du;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $75 (bank $3B $8358): the umbrella walker's kin -- its flags
 * $80, first risen to the terrain ($853E's probes), then as $2D with $854E/
 * $8552 ahead and below (its stun by the hit that brought it there) ------- */
static int umbrella75(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    uint8_t hit = 0u;
    for (;;) {
        switch (pc) {
        case 0x8358:
            J(mm6_l_init(m, r, 0x8358u));
            R(O_FLAGS + x) = 0x80u;
            if (R(0x51) == 6u) { J(mm6_palette(m, 0xEBu, r->x, r->y)); }
            /* fall through */
        case 0x9549:                                  /* (not a resume point: type $73's JMP, R5) */
            r->y = 0u;
            J(mm6_l_side(m, r));
            R(O_ANGLE + x) = R(0x11);
            /* fall through */
        case 0x8373:
            r->a = 0u;
            YH(0x8375u, mm6_y_eab3(m, r));
        W2D_HIT(0x8378u)
            R(0x08) = 0x3Eu;
            R(0x09) = 0x85u;
            R(0xEE) = 0xFFu;
            R(0xEC) = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(mm6_l_move_terrain(m, r));
            if (R(0x11) == 0u) { pc = 0x8373u; continue; }
            R(O_T0 + x) = 0u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x839E:
            r->a = 0u;
            YH(0x83A0u, mm6_y_eab3(m, r));
        W2D_HIT(0x83A3u)
            if ((hit = R(O_HIT + x)) != 0u) { pc = 0x844Bu; continue; }
            r->y = 4u;
            J(mm6_l_speed_move(m, r));
            J(w2d_ahead(m, r, 0x854Eu));
            if (!(R(0x11) & 1u)) { R(O_ANGLE + x) ^= 8u; }
            r->a = 0u;
            YH(0x83C1u, mm6_y_eab3(m, r));
        W2D_HIT(0x83C4u)
            if ((hit = R(O_HIT + x)) != 0u) { pc = 0x844Bu; continue; }
            J(w2d_ahead(m, r, 0x8552u));
            if (R(0x11) & 1u) { R(O_ANGLE + x) ^= 8u; }
            J(w2d_above(m, r));
            if (R(0x11) == 0u) { pc = 0x839Eu; continue; }
            r->y = 0xB8u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x83E4:
            r->a = 0u;
            YH(0x83E6u, mm6_y_eab3(m, r));
        W2D_HIT(0x83E9u)
            r->y = 0x3Au;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x83E4u; continue; }
            r->y = R(0x8F);
            R(O_T2 + r->y) = r->x;
            R(O_T1 + r->x) = r->y;
            R(O_ANGLE + r->x) = R(O_ANGLE + r->y);
            r->x = R(0x8F);
            R(O_T1 + x) = 2u;
            R(O_T0 + x) = 0u;
            /* fall through */
        case 0x840F:
            r->a = 0u;
            YH(0x8411u, mm6_y_eab3(m, r));
        W2D_HIT(0x8414u)
            J(w2d_above(m, r));
            if (R(0x11) == 0u) { pc = 0x8482u; continue; }
            if (R(O_HIT + x) != 0u) {
                r->y = 0xB9u;
                J(mm6_l_anim(m, r));
                r->y = R(O_T2 + x);
                R(O_TYPE + r->y) = 0u;
                hit = 0u;
                pc = 0x844Bu;
                continue;
            }
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            J(w2d_ahead(m, r, 0x854Eu));
            if (!(R(0x11) & 1u)) { pc = 0x847Fu; continue; }
            J(w2d_ahead(m, r, 0x8552u));
            if (R(0x11) & 1u) { pc = 0x847Fu; continue; }
            pc = 0x840Fu;
            continue;
        case 0x844B:
            R(O_T0 + x) = (hit == 0x13u && R(0x9B) == 0u) ? 0x3Cu : 4u;
            /* fall through */
        case 0x845F:
            r->a = 0u;
            YH(0x8461u, mm6_y_eab3(m, r));
        W2D_HIT(0x8464u)
            if (--R(O_T0 + x) != 0u) { pc = 0x845Fu; continue; }
            R(O_HIT + x) = 0u;
            pc = 0x839Eu;
            continue;
        case 0x8474:
            R(O_ANGLE + x) ^= 8u;
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            pc = 0x839Eu;
            continue;
        case 0x847F:
            R(O_ANGLE + x) ^= 8u;
            /* fall through */
        case 0x8482:
            r->y = R(O_T2 + x);
            R(O_TYPE + r->y) = 0u;
            r->y = 0xB9u;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x8490:
            r->a = 0u;
            YH(0x8492u, mm6_y_eab3(m, r));
        W2D_HIT(0x8495u)
            if ((hit = R(O_HIT + x)) != 0u) { pc = 0x844Bu; continue; }
            if (R(O_T1 + x) == 0u) { pc = 0x839Eu; continue; }
            r->y = 1u;
            J(mm6_l_decel_x(m, r));
            R(0xEE) = 0u;
            R(0xEC) = 0u;
            r->x = R(0x8F);
            J(mm6_l_move(m, r));
            r->a = 0u;
            YH(0x84B2u, mm6_y_eab3(m, r));
        W2D_HIT(0x84B5u)
            if ((hit = R(O_HIT + x)) != 0u) { pc = 0x844Bu; continue; }
            J(w2d_ahead(m, r, 0x854Eu));
            if (!(R(0x11) & 1u)) { pc = 0x8474u; continue; }
            J(w2d_ahead(m, r, 0x8552u));
            if (R(0x11) & 1u) { pc = 0x8474u; continue; }
            pc = 0x8490u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $3A (bank $30 $99CE): the umbrella -- held over its walker
 * (offset 3), gone with it ------------------------------------------------ */
static int umbrella_top(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x99CE:
            J(mm6_l_init(m, r, 0x99CEu));
            R(0xDC) = 0x49u;
            J(mm6_l_flip(m, r));
            R(O_T0 + x) = 6u;
            goto held;
        case 0x99E3:
        case 0x99F3:
        held:
            r->x = x;
            r->y = R(O_T1 + x);                       /* JSR $99F9 */
            if (R(O_HP + r->y) & 0x80u) { DELETE(); }
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            R(O_ANGLE + x) = R(O_ANGLE + r->y);
            J(mm6_l_flip(m, r));
            if (pc == 0x99F3u) { YIELD(0x99F0u); }
            if (pc != 0x99CEu && --R(O_T0 + x) == 0u) {
                r->y = 0xBBu;
                J(mm6_l_anim(m, r));
                YIELD(0x99F0u);
            }
            YIELD(0x99E0u);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Wind Man (type $99: bank $31 $8A9C) ==================================== */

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

/* $319AC5: kept off the left wall ($12 = 1 there). */
static void wm_wall(Mm6Machine *m)
{
    if (R(0x048E) < 0x20u) {
        R(0x12) = 1u;
        R(0x048E) = 0x20u;
    }
}

/* Y's speeds ($E61A), moved over the floor ($9BB2's probes, $EC11). */
static void wm_move(Mm6Machine *m, Mm6Regs *r, uint8_t y)
{
    r->y = y;
    J(mm6_l_speeds(m, r));
    R(0x08) = 0xB2u;
    R(0x09) = 0x9Bu;
    J(mm6_l_move_terrain(m, r));
}

static int wind_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    unsigned s;
    for (;;) {
        switch (pc) {
        case 0x8A9C:
            J(mm6_l_init(m, r, 0x8A9Cu));
            /* fall through */
        case 0x8A9F:
            BH(0x8A9Fu);
        case 0x8AA2:                                  /* the next move: $8D1F by the random number, */
            R(0x08) = 0x1Fu;                          /* a third time the same one moves on */
            R(0x09) = 0x8Du;
            J(mm6_l_pick(m, r));
            r->a = r->y;
            if (r->y == R(0x05B9)) {
                if (R(O_T1 + x) < 2u) { goto next; }
                r->y = (uint8_t)(R(0x05B9) + 1u);
                if (r->y == 3u) { r->y = 0u; }
            }
            R(0x05D0) = 0u;
        next:
            R(0x05B9) = r->y;
            ++R(0x05D0);
            pc = (uint16_t)(RD(0x8D22u + r->y) | (RD(0x8D25u + r->y) << 8));
            continue;
        case 0x8ADD:
            R(0x063E) = 8u;
            r->y = 0x1Bu;
            J(mm6_l_anim(m, r));
            R(0x062C) = 0x0Au;
            /* fall through */
        case 0x8AEC:
            BH(0x8AECu);
        case 0x8AEF:
            J(mm6_l_face(m, r));
            if (--R(0x062C) != 0u) { pc = 0x8AECu; continue; }
            pc = 0x8A9Fu;
            continue;

        /* the wind: it blows Mega Man ($069B.$069A) while he is on its side */
        case 0x8AF9:
            BH(0x8AF9u);
        case 0x8AFC:
            if (R(0x05D0) != 1u) { pc = 0x8A9Fu; continue; }
            R(0x063E) = 3u;
            r->y = 0x1Eu;
            J(mm6_l_anim(m, r));
            R(0x0615) = 8u;
            /* fall through */
        case 0x8B12:
            BH(0x8B12u);
        case 0x8B15:
            if (--R(0x0615) != 0u) { pc = 0x8B12u; continue; }
            r->y = 0x1Fu;
            J(mm6_l_anim(m, r));
            R(0x08) = 0x28u;
            R(0x09) = 0x8Du;
            J(mm6_l_pick(m, r));
            R(0x0615) = RD(0x8D2Bu + r->y);
            J(mm6_l_face(m, r));
            R(0x03D6) = (uint8_t)(R(0x03D6) >> 3);
            r->y = R(0x03D6);
            R(0x05FE) = RD(0x8D2Eu + r->y);
            R(0x05E7) = RD(0x8D30u + r->y);
            /* fall through */
        case 0x8B49:
            BH(0x8B49u);
        case 0x8B4C:
            if (R(O_HIT + x) != 0u) {
                if (R(O_HIT + x) == 0x30u) { pc = 0x8B8Fu; continue; }
                r->y = R(0x03D6);
                s = (unsigned)R(0x05E7) + RD(0x8D3Eu + r->y);
                R(0x05E7) = (uint8_t)s;
                R(0x05FE) = (uint8_t)(R(0x05FE) + RD(0x8D3Cu + r->y) + (s >> 8));
            }
            r->y = 0u;
            J(mm6_l_side(m, r));
            if ((uint8_t)(R(0x11) >> 3) == R(0x03D6)) {
                r->y = R(0x03D6);
                R(0x069B) = R(0x05FE);
                R(0x069A) = R(0x05E7);
            }
            if (--R(0x0615) != 0u) { pc = 0x8B49u; continue; }
            pc = 0x8ADDu;
            continue;
        case 0x8B8F:
            J(mm6_l_face(m, r));
            R(0x03D6) ^= 8u;
            R(0x03BF) ^= 0x40u;
            r->y = 0x20u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x24u;
            /* fall through */
        case 0x8BAC:
            BH(0x8BACu);
        case 0x8BAF:
            if (--R(0x0615) != 0u) { pc = 0x8BACu; continue; }
            r->y = 0x21u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x18u;
            /* fall through */
        case 0x8BBE:
            BH(0x8BBEu);
        case 0x8BC1:
            J(wm_move(m, r, 0u));
            wm_wall(m);
            if (R(0x12) & 1u) { J(mm6_l_about(m, r)); }
            if (--R(0x0615) != 0u) { pc = 0x8BBEu; continue; }
            r->y = 0x1Cu;
            J(mm6_l_anim(m, r));
            R(0x0615) = 8u;
            /* fall through */
        case 0x8BEC:
            BH(0x8BECu);
        case 0x8BEF:
            if (--R(0x0615) != 0u) { pc = 0x8BECu; continue; }
            pc = 0x8ADDu;
            continue;

        /* the leap: up (speeds 8), across by his distance to Mega Man / 4 */
        case 0x8BF7:
            ++R(0x0641);
            R(0x063E) = 3u;
            BH(0x8BFFu);
        case 0x8C02:
            r->y = 0x20u;
            J(mm6_l_anim(m, r));
            R(0x0615) = 0x24u;
            /* fall through */
        case 0x8C0C:
            BH(0x8C0Cu);
        case 0x8C0F:
            J(mm6_l_face(m, r));
            if (--R(0x0615) != 0u) { pc = 0x8C0Cu; continue; }
            r->y = 0x21u;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            R(0x08) = 0x32u;
            R(0x09) = 0x8Du;
            J(mm6_l_pick(m, r));
            R(0x0615) = RD(0x8D35u + r->y);
            /* fall through */
        case 0x8C30:
            BH(0x8C30u);
        case 0x8C33:
            R(O_ANGLE + x) = 0u;
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            if (--R(0x0615) != 0u) { pc = 0x8C30u; continue; }
            s = (unsigned)R(0x0486) - R(0x048E);      /* $319C2B */
            R(0x062C) = s > 0xFFu ? (uint8_t)((s ^ 0xFFu) + 1u) : (uint8_t)s;
            R(0x062C) = (uint8_t)(R(0x062C) >> 2);
            J(mm6_l_face(m, r));
            /* fall through */
        case 0x8C4E:
            BH(0x8C4Eu);
        case 0x8C51:
            J(wm_move(m, r, 8u));
            wm_wall(m);
            if (!(R(0x12) & 1u) && --R(0x062C) != 0u) { pc = 0x8C4Eu; continue; }
            /* fall through */
        case 0x8C6F:
            BH(0x8C6Fu);
        case 0x8C72:
            R(0x03D6) = 8u;
            J(wm_move(m, r, 8u));
            if (!(R(0x11) & 1u)) { pc = 0x8C6Fu; continue; }
            R(0x0641) = 0u;
            r->y = 0x1Cu;
            J(mm6_l_anim(m, r));
            R(0x0615) = 8u;
            /* fall through */
        case 0x8C9C:
            BH(0x8C9Cu);
        case 0x8C9F:
            if (--R(0x0615) != 0u) { pc = 0x8C9Cu; continue; }
            pc = 0x8ADDu;
            continue;

        /* the two propellers ($9A), waited out */
        case 0x8CA7:
            R(0x063E) = 8u;
            R(0x0615) = 0x18u;
            r->y = 0x1Du;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            R(0x03D6) = (uint8_t)((R(0x03D6) >> 2) & 2u);
            /* fall through */
        case 0x8CC3:
            BH(0x8CC3u);
        case 0x8CC6:
            if (--R(0x0615) != 0u) { pc = 0x8CC3u; continue; }
            r->y = 0x1Bu;
            J(mm6_l_anim(m, r));
            r->y = 0x9Au;
            J(c = mm6_l_new(m, r));
            if (!c) {
                R(O_ANGLE + r->x) = RD(0x8D38u + R(0x03D6));
                R(0x0615) = r->x;
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                ++R(0x03D6);
                r->y = 0x9Au;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    R(O_ANGLE + r->x) = RD(0x8D38u + R(0x03D6));
                    R(0x062C) = r->x;
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
            }
            /* fall through */
        case 0x8D09:
            BH(0x8D09u);
        case 0x8D0C:
            if (R(O_TYPE + R(0x0615)) != 0u) { pc = 0x8D09u; continue; }
            if (R(O_TYPE + R(0x062C)) != 0u) { pc = 0x8D09u; continue; }
            pc = 0x8ADDu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $9A (bank $31 $8D46): his propeller -- flies (speeds 8) $14
 * frames a way, its angle then turned by 6; gone with him ------------------ */
static int propeller(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8D46:
            J(mm6_l_init(m, r, 0x8D46u));
            R(0xDC) = 0x42u;
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x8D52:
            YH(0x8D52u, mm6_y_ea6a(m, r));
        case 0x8D55:
            if (R(0x03ED) & 0x80u) { DELETE(); }      /* $319C22: he is gone */
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            if (--R(O_T0 + x) != 0u) { pc = 0x8D52u; continue; }
            R(0xDC) = 0x42u;
            R(O_ANGLE + x) ^= 6u;
            if (R(O_ANGLE + x) != 0u) { pc = 0x8D52u; continue; }
            mm6_fault(m, 0x318D70u);                  /* on into the bytes after */
            return MM6_OBJ_NONE;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_wind_code[] = {
    { 0x31, 0x8A9C, 0x8D1E, wind_man },
    { 0x31, 0x8D46, 0x8D6F, propeller },
    { 0x3B, 0x8358, 0x8539, umbrella75 },
    { 0x30, 0x953B, 0x9716, umbrella },
    { 0x30, 0x99CE, 0x9A13, umbrella_top },
    { 0x30, 0x9988, 0x99C7, fan },
    { 0x30, 0x98D1, 0x9961, float_base },
    { 0x30, 0x9968, 0x9981, float_top },
    { 0x30, 0x8851, 0x8968, square },
    { 0x30, 0x8983, 0x8A00, drop },
    { 0x30, 0x9332, 0x93A7, burst },
    { 0x30, 0x8D0F, 0x8D7C, mortar },
    { 0x30, 0x8D83, 0x8DC8, shell },
    { 0x30, 0x8DCF, 0x8EBD, walker29 },
};
const unsigned mm6_wind_ncode = sizeof mm6_wind_code / sizeof mm6_wind_code[0];

/* Its screen routines (bank $39, by JSR $E482 from the screen object):
 * -1 none of its; else as mm6_stage_screen's contract. */
int mm6_wind_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    (void)next;
    switch (a) {
    case 0x850E:                                      /* $398416: the checkpoint at screen 8 */
        r->a = 8u;
        if (R(0x57) == 8u) {
            R(0x0684) = 8u;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * its; else as mm6_stage_resume's contract. */
int mm6_wind_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    (void)m; (void)x; (void)pc; (void)next;
    return -1;
}
