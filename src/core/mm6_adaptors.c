/* mm6_adaptors.c -- Mega Man 6's Beat (docs/MM456_PORT_PLAN.md, R5), over
 * mm6_enemy_lib.h: type $0D (and $89) in slot 4, bank $38 $9EB8 -- called
 * by the whistle (weapon 9, $3885AE), he keeps above and behind Mega Man
 * and every 32 frames looks for an enemy of class 1 ($389F71) to fly at
 * until it is gone; his hits ($0583 $DF: $389088) cost his energy ($0691);
 * spent, he flies off.  (The Rush adaptors are Mega Man's own states:
 * mm6_player.c; their scenes the menu's: mm6_menu.c.) */
#include "core/mm6_enemy_lib.h"
#include "core/mm6_player.h"

#define HITS(site) do { int k_; J(k_ = mm6_shot_hits(m, x)); if (m->faults) { DELETE(); } \
                        if (!k_) { DELETE(); } YIELD(site); } while (0)

/* $389F8A: flown by his angle (speeds $0A), turned to it, hidden off the
 * screen.  1: spent ($0691 < 0) -- off he goes ($389FB8). */
static int fly(Mm6Machine *m, uint8_t x, Mm6Regs *r)
{
    uint8_t a;
    unsigned s;
    r->x = x;
    r->y = 0x0Au;
    J(mm6_l_speed_move(m, r));
    a = (uint8_t)(O(O_FLAGS, x) & 0xBEu);
    if (!(R(0xED) & 0x80u)) { a |= 0x40u; }
    O(O_FLAGS, x) = a;
    s = (unsigned)O(O_X, x) - R(0x56);
    if ((uint8_t)(O(O_XHI, x) - R(0x57) - (s > 0xFFu)) != 0u) { O(O_FLAGS, x) |= 1u; }
    r->a = R(0x0691);
    return (R(0x0691) & 0x80u) != 0u;
}

/* $389F71: the first object of class 1 in slots 22-8: Y (0: none). */
static int target(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    for (y = 0x16u; y != 7u; --y) {
        if (R(O_TYPE + y) != 0u && (R(O_DMG + y) & 0xF0u) == 0x10u) { r->y = y; return 1; }
    }
    r->y = y;
    return 0;
}

static int beat(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t y, a;
    unsigned s;
    switch (pc) {
    case 0x9EB8:
        J(mm6_l_init(m, r, 0x9EB8u));
        O(O_XHI, x) = R(0x57);
        O(O_X, x) = R(0x56);
        O(O_YHI, x) = R(0x59);
        O(O_Y, x) = R(0x58);
        O(O_ANGLE, x) = 6u;
        /* fall through */
    case 0x9ED4:
    home:
        O(O_FLAGS, x) = (uint8_t)(R(0x03B7) & 0x40u);
        y = R(0x03CE);
        a = (uint8_t)(R(0x04CB) + 0xE8u);
        if (a >= 0xF0u || a < 8u) { a = 8u; }
        R(0x0A) = a;
        a = (uint8_t)(R(0x0486) - R(0xF7));
        if (a >= 0xE8u || a < 0x19u) {
            R(0x08) = R(0x0486);
            R(0x09) = R(0x046F);
        } else {
            s = (unsigned)R(0x0486) + RD(0xF050u + y);
            R(0x08) = (uint8_t)s;
            R(0x09) = (uint8_t)(R(0x046F) + RD(0xF053u + y) + (s >> 8));
        }
        r->x = x;
        r->y = y;
        J(mm6_l_aim_at(m, r));
        J(mm6_l_turn_to(m, r));
        if ((uint8_t)(R(0x08) - O(O_X, x) + 3u) >= 7u || (uint8_t)(R(0x0A) - O(O_Y, x) + 3u) >= 6u) {
            int k;
            J(k = fly(m, x, r));
            if (k) { goto away; }
        }
        HITS(0x9F40u);
    case 0x9F43:
        if ((R(0xF3) & 0x1Fu) != 0u) { goto home; }
        {
            int k;
            J(k = target(m, r));
            if (!k) { goto home; }
        }
        O(O_T0, x) = r->y;
        /* fall through */
    case 0x9F52:
    chase:
        if (!(R(0xF3) & 1u)) {
            r->x = x;
            r->y = O(O_T0, x);
            J(mm6_l_turn(m, r));
        }
        {
            int k;
            J(k = fly(m, x, r));
            if (k) { goto away; }
        }
        HITS(0x9F62u);
    case 0x9F65:
        y = O(O_T0, x);
        r->y = y;
        if (!(R(O_HP + y) & 0x80u)) { goto chase; }
        goto home;
    case 0x9FC0:
        r->x = x;
        if (mm6_l_offscreen(m, r)) { DELETE(); }
    away:
        r->x = x;
        r->y = 0x0Au;
        J(mm6_l_speed_move(m, r));
        YIELD(0x9FBDu);
    default:
        return MM6_OBJ_NONE;
    }
}

const Mm6CodeAt mm6_adaptors_code[] = {
    { 0x38, 0x9EB8, 0x9FC0, beat },
};
const unsigned mm6_adaptors_ncode = sizeof mm6_adaptors_code / sizeof mm6_adaptors_code[0];
