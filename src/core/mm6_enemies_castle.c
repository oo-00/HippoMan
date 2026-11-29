/* mm6_enemies_castle.c -- Mega Man 6's castle stages ($51 = 8-$0F;
 * docs/MM456_PORT_PLAN.md, R6): the enemies the Robot Masters' stages do
 * not have, the castles' screen routines (bank $39) and their bosses, over
 * mm6_enemy_lib.h.  Each routine is its code's resume points. */
#include "core/mm6_enemy_lib.h"
#include "core/mm6_boss.h"
#include "core/mm6_castle.h"
#include "core/mm6_player.h"

/* ---- type $8B (bank $30 $9F9F): a weight that waits $18 frames, then
 * falls (angle 8, the speed down by table 3, $EE9A) ------------------------------ */
static int weight(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9F9F:
            J(mm6_l_init(m, r, 0x9F9Fu));
            R(O_T0 + x) = 0x18u;
            /* fall through */
        case 0x9FA7:
            YH(0x9FA7u, mm6_y_ea6a(m, r));
        case 0x9FAA:
            if (--R(O_T0 + x) != 0u) { pc = 0x9FA7u; continue; }
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            r->a = 8u;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x9FBC:
            YH(0x9FBCu, mm6_y_ea6a(m, r));
        case 0x9FBF:
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->a = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            pc = 0x9FBCu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $6F (bank $29 $8B59): a scale's pan -- two a pair ($0643 + the
 * pair's index, $04CB's top bits: how far one is down); stood on
 * ($056C = $20, Mega Man above it) it sinks by speed table 2, its partner
 * rising as much; left, it follows the pair's shared offset.  $05C8 bit 0:
 * the lower-starting (mirrored) pan ------------------------------------------ */
static int scale_pan(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8B59:
            J(mm6_l_init(m, r, 0x8B59u));
            R(O_ANGLE + x) = 8u;
            r->a = R(O_Y + x);
            R(O_T1 + x) = r->a;
            r->a = (uint8_t)((r->a & 0xE0u) >> 5);
            R(O_T0 + x) = r->a;
            R(O_T5 + x) = 0u;
            r->y = (uint8_t)(R(O_Y + x) & 0x1Fu);
            r->a = RD(0x8C61u + r->y);
            R(O_Y + x) = r->a;
            R(O_T4 + x) = r->a;
            r->a = (uint8_t)(R(O_T1 + x) & 1u);
            pc = r->a != 0u ? 0x8BF9u : 0x8B8Fu;
            continue;
        case 0x8B8F: {
            int down = 0;
            r->a = R(O_HIT + x);
            if (r->a == 0x20u) {
                r->a = R(O_Y + x);
                if (r->a >= R(0x04CB)) {
                    r->y = R(O_T0 + x);
                    r->a = R(0x0643u + r->y);
                    down = r->a < 0x30u;
                }
            }
            if (down) {
                if (R(O_T5 + x) == 0u) {
                    r->y = 0x92u;
                    J(mm6_l_anim(m, r));
                    R(O_T5 + x) = 1u;
                }
                r->a = 0u;
                R(O_T2 + x) = 0u;
                r->y = 2u;
                J(mm6_l_speed_move(m, r));
                r->a = (uint8_t)(R(O_Y + x) - R(O_T4 + x));
                r->y = R(O_T0 + x);
                R(0x0643u + r->y) = r->a;
                YH(0x8BCEu, mm6_y_ea6a(m, r));
            }
            r->a = R(O_T2 + x);
            if (r->a != 0u) {
                r->y = 0x93u;
                J(mm6_l_anim(m, r));
                r->a = 0u;
                R(O_T5 + x) = 0u;
            }
            ++R(O_T2 + x);
            r->y = R(O_T0 + x);
            r->a = (uint8_t)(R(0x0643u + r->y) + R(O_T4 + x));
            R(O_Y + x) = r->a;
            YH(0x8BF3u, mm6_y_ea6a(m, r));
        }
        case 0x8BD1:
        case 0x8BF6:
            pc = 0x8B8Fu;
            continue;
        case 0x8BF9: {
            int up = 0;
            r->a = R(O_HIT + x);
            if (r->a == 0x20u) {
                r->a = R(O_Y + x);
                if (r->a >= R(0x04CB)) {
                    r->y = R(O_T0 + x);
                    r->a = R(0x0643u + r->y);
                    up = r->a != 0u;
                }
            }
            if (up) {
                if (R(O_T5 + x) == 0u) {
                    r->y = 0x92u;
                    J(mm6_l_anim(m, r));
                    R(O_T5 + x) = 1u;
                }
                r->a = 0u;
                R(O_T2 + x) = 0u;
                r->y = 2u;
                J(mm6_l_speed_move(m, r));
                r->a = (uint8_t)(R(O_T4 + x) - R(O_Y + x));
                r->y = R(O_T0 + x);
                R(0x0643u + r->y) = r->a;
                YH(0x8C36u, mm6_y_ea6a(m, r));
            }
            r->a = R(O_T2 + x);
            if (r->a != 0u) {
                r->y = 0x93u;
                J(mm6_l_anim(m, r));
                r->a = 0u;
                R(O_T5 + x) = 0u;
            }
            ++R(O_T2 + x);
            r->y = R(O_T0 + x);
            r->a = (uint8_t)(R(O_T4 + x) - R(0x0643u + r->y));
            R(O_Y + x) = r->a;
            YH(0x8C5Bu, mm6_y_ea6a(m, r));
        }
        case 0x8C39:
        case 0x8C5E:
            pc = 0x8BF9u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A0 (bank $29 $8C7F): a platform that goes $20 frames by speed
 * table 0 (carrying Mega Man, $E4D3 with X = 0, while he stands on it:
 * $056C = $20), rests $14, and turns about (angle ^ 8) ----------------------- */
static int shuttle(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8C7F:
            J(mm6_l_init(m, r, 0x8C7Fu));
            r->a = 0u;
            R(O_ANGLE + x) = 0u;
            /* fall through */
        case 0x8C87:
            R(O_T0 + x) = 0x20u;
            /* fall through */
        case 0x8C8C:
            YH(0x8C8Cu, mm6_y_ea6a(m, r));
        case 0x8C8F:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            r->a = R(O_HIT + x);
            if (r->a == 0x20u) {
                r->x = 0u;
                J(mm6_l_move(m, r));
            }
            r->x = R(0x8F);
            if (--R(O_T0 + x) != 0u) { pc = 0x8C8Cu; continue; }
            R(O_T0 + x) = 0x14u;
            /* fall through */
        case 0x8CAC:
            YH(0x8CACu, mm6_y_ea6a(m, r));
        case 0x8CAF:
            if (--R(O_T0 + x) != 0u) { pc = 0x8CACu; continue; }
            r->a = (uint8_t)(R(O_ANGLE + x) ^ 8u);
            R(O_ANGLE + x) = r->a;
            pc = 0x8C87u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $46 / $47 (bank $30 $9B42 / $9B6E): the pieces of a $31,
 * falling (table 3 down, $EE9A) and drifting right / left ($ED.$EB =
 * 0.$80 / $FF.$80) --------------------------------------------------------------- */
static int piece(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint16_t at = pc >= 0x9B6Eu ? 0x9B6Eu : 0x9B42u;
    for (;;) {
        switch (pc - at) {
        case 0x00:
            J(mm6_l_init(m, r, at));
            r->a = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            r->a = 8u;
            R(O_ANGLE + x) = 8u;
            /* fall through */
        case 0x10:
            YH(at + 0x10u, mm6_y_ea6a(m, r));
        case 0x13:
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            R(0xED) = at == 0x9B42u ? 0u : 0xFFu;
            r->a = 0x80u;
            R(0xEB) = 0x80u;
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            pc = (uint16_t)(at + 0x10u);
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $30987C: the dropper's frame -- gone with its parent ($05C8: that one's
 * $0624 counted down), off the screen deleted, a hit taken off its energy
 * (sound $35); dead: the explosion ($17, far $41) and $E477; else $E468. */
static int dropper_frame(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    r->y = R(O_T1 + x);
    if (r->y != 0u) {
        r->a = R(O_TYPE + r->y);
        if (r->a == 0u) { goto dead; }
    }
    if (mm6_l_offscreen(m, r)) {
        r->a = R(O_T1 + x);
        if (r->a != 0u) { r->x = r->a; --R(O_T5 + r->x); }
        DELETE();
    }
    r->a = R(O_HIT + x);
    if (r->a == 0u) { return MM6_OBJ_YIELD; }
    R(0x00) = (uint8_t)(r->a & 0x0Fu);
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { return MM6_OBJ_YIELD; }
dead:
    r->y = 0x17u;
    J(mm6_l_spawn_far(m, r, 0x98ACu));
    r->a = R(O_T1 + r->x);
    if (r->a != 0u) { r->x = r->a; --R(O_T5 + r->x); }
    DONE(r->a);
}

/* ---- type $33 (bank $30 $9739): a dropper's nest -- gone at once where
 * the probe finds a wall; every $50 (then $78) frames a dropper ($31) under
 * it ($05C8), when the last is gone ($0624) --------------------------------------- */
static int nest(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9739:
            J(mm6_l_init(m, r, 0x9739u));
            r->a = 0u;
            R(O_T1 + x) = 0u;
            R(O_T2 + x) = 0u;
            r->a = (uint8_t)(R(O_FLAGS + x) | 1u);
            R(O_FLAGS + x) = r->a;
            r->a = 0u;
            R(O_T5 + x) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            r->a = (uint8_t)(R(0x11) & 1u);
            if (r->a != 0u) { DELETE(); }
            R(O_T0 + x) = 0x50u;
            /* fall through */
        case 0x976A:
            YH(0x976Au, mm6_y_ea6a(m, r));
        case 0x976D:
            r->a = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            R(0x11) = 0u;
            J(mm6_l_probe(m, r));
            r->a = (uint8_t)(R(0x11) & 1u);
            if (r->a != 0u) { DELETE(); }
            if (--R(O_T0 + x) != 0u) { pc = 0x976Au; continue; }
            /* fall through */
        case 0x9786:
            YH(0x9786u, mm6_y_ea6a(m, r));
        case 0x9789:
            r->y = 0x31u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = 0x9786u; continue; }
            r->y = R(0x8F);
            r->a = 1u;
            R(O_T5 + r->y) = 1u;
            r->a = r->y;
            R(O_T1 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            /* fall through */
        case 0x97A2:
            YH(0x97A2u, mm6_y_ea6a(m, r));
        case 0x97A5:
            r->a = R(O_T5 + x);
            if (r->a != 0u) { pc = 0x97A2u; continue; }
            r->a = 0x78u;
            R(O_T0 + x) = 0x78u;
            pc = 0x976Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $31 (bank $30 $97B7): a dropper -- down by table 4 to $18 above
 * Mega Man (or $20 from the top; or its energy 0), there it bursts into two
 * pieces ($46, $47) and turns $32 ($9827 / $982F: $14 frames aimed at
 * Mega Man, then off that way by table 8) ------------------------------------------ */
static int dropper(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x97B7:
            J(mm6_l_init(m, r, 0x97B7u));
            r->a = 0u;
            R(O_ANGLE + x) = 0u;
            r->a = R(O_Y + x);
            R(O_T5 + x) = r->a;
            r->a = (uint8_t)(R(0x04CB) - 0x18u);
            R(O_T0 + x) = r->a;
            /* fall through */
        case 0x97CE:
            YH(0x97CEu, dropper_frame(m, r));
        case 0x97D1:
            r->a = R(O_HP + x);
            if (r->a != 0u) {
                r->y = 4u;
                J(mm6_l_speed_move(m, r));
                r->a = R(O_Y + x);
                if (r->a >= 0x20u && r->a != R(O_T0 + x)) { pc = 0x97CEu; continue; }
            }
            r->y = 0xB4u;
            J(mm6_l_anim(m, r));
            r->y = 0x46u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = r->y;
                R(O_T1 + r->x) = r->a;
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->y = 0x47u;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = R(0x8F);
                    r->a = r->y;
                    R(O_T1 + r->x) = r->a;
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                }
            }
            r->x = x = R(0x8F);
            YH(0x9812u, dropper_frame(m, r));
        case 0x9815:
            ++R(O_TYPE + x);
            pc = 0x982Fu;
            continue;
        case 0x9827:                                  /* type $32 */
            J(mm6_l_init(m, r, 0x9827u));
            r->a = 0u;
            R(O_T1 + x) = 0u;
            /* fall through */
        case 0x982F:
            r->y = 0xB4u;
            J(mm6_l_anim(m, r));
            r->a = 0u;
            R(O_ANGLE + x) = 0u;
            r->a = 0x14u;
            R(O_T0 + x) = 0x14u;
            r->y = 0u;
            J(mm6_l_aim(m, r));
            r->a = R(0x11);
            R(O_ANGLE + x) = r->a;
            if (r->a & 7u) {
                r->y = R(O_ANGLE + x);
                r->a = RD(0x986Cu + r->y);
                R(O_FLAGS + x) = r->a;
            }
            /* fall through */
        case 0x9856:
            YH(0x9856u, dropper_frame(m, r));
        case 0x9859:
            if (--R(O_T0 + x) != 0u) { pc = 0x9856u; continue; }
            /* fall through */
        case 0x985E:
            YH(0x985Eu, dropper_frame(m, r));
        case 0x9861:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            --R(O_T0 + x);
            pc = 0x985Eu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $63 (bank $29 $8D95): a button's box, not drawn -- while its
 * parent ($05B1) can hurt (its $0583), a hit on it passed to the parent;
 * else gone ------------------------------------------------------------------------ */
static int button_box(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8D95:
            J(mm6_l_init(m, r, 0x8D95u));
            r->a = 1u;
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x8D9D:
            YH(0x8D9Du, mm6_y_ea6a(m, r));
        case 0x8DA0:
            r->y = R(O_T0 + x);
            r->a = R(O_DMG + r->y);
            if (r->a == 0u) { DELETE(); }
            r->a = R(O_HIT + x);
            if (r->a == 0u) { pc = 0x8D9Du; continue; }
            R(O_HIT + r->y) = r->a;
            pc = 0x8D9Du;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $A1 (bank $29 $8CC5): a button -- ($0583 = $20) with its box
 * ($63 at offset $3F, then $3E); shot or stood on ($056C $20 / $40) it
 * waits $1E frames, can't hurt, faces Mega Man ($E5B6: animation $8D8B /
 * $8D8D by the side) $0C frames, and flips ---------------------------------------- */
static int button(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c, half;
    for (;;) {
        half = pc >= 0x8D28u;
        switch (half ? pc - 0x60u : pc) {
        case 0x8CC5:
            J(mm6_l_init(m, r, 0x8CC5u));
            /* fall through */
        case 0x8CC8:
            r->x = x = R(0x8F);
            r->a = 0x20u;
            R(O_DMG + x) = 0x20u;
            YH(half ? 0x8D2Fu : 0x8CCFu, mm6_y_ea6a(m, r));
        case 0x8CD2:
            r->y = half ? 0x8Au : 0x8Bu;
            J(mm6_l_anim(m, r));
            r->y = 0x63u;
            J(c = mm6_l_new(m, r));
            if (c) { pc = half ? 0x8D28u : 0x8CC8u; continue; }
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = half ? 0x3Eu : 0x3Fu;
            J(mm6_l_place(m, r, 2));
            r->x = x = R(0x8F);
            /* fall through */
        case 0x8CEB:
            YH(half ? 0x8D4Bu : 0x8CEBu, mm6_y_ea6a(m, r));
        case 0x8CEE:
            r->a = R(O_HIT + x);
            if (r->a != 0x20u && r->a != 0x40u) { pc = half ? 0x8D4Bu : 0x8CEBu; continue; }
            r->a = 0x1Eu;
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x8CFE:
            YH(half ? 0x8D5Eu : 0x8CFEu, mm6_y_ea6a(m, r));
        case 0x8D01:
            if (--R(O_T0 + x) != 0u) { pc = half ? 0x8D5Eu : 0x8CFEu; continue; }
            r->a = 0u;
            R(O_DMG + x) = 0u;
            r->y = 0u;
            J(mm6_l_side(m, r));                      /* $E5B6 */
            r->a = (uint8_t)(R(0x11) >> 3);
            r->y = r->a;
            r->y = RD((half ? 0x8D8Du : 0x8D8Bu) + r->y);
            J(mm6_l_anim(m, r));
            r->a = 0x0Cu;
            R(O_T0 + x) = 0x0Cu;
            /* fall through */
        case 0x8D20:
            YH(half ? 0x8D80u : 0x8D20u, mm6_y_ea6a(m, r));
        case 0x8D23:
            if (--R(O_T0 + x) != 0u) { pc = half ? 0x8D80u : 0x8D20u; continue; }
            pc = half ? 0x8CC8u : 0x8D28u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $3FE144: the 32x32 block under slot X (the probe, $D9CD: its tile $13)
 * marked broken ($0340, $DB94) and drawn as the broken blocks' tiles
 * ($D92E, four 16x16s from $80 = $13 & $FC), the slot set on the block's
 * centre; then frames until the queue is out ($47 = 0). */
static void block_break(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    unsigned s;
    int k;
    r->a = 0u;
    R(0x11) = 0u;
    R(0x00) = 0u;
    R(0x01) = 0u;
    J(mm6_l_probe(m, r));
    x = r->x;
    R(0x80) = (uint8_t)(R(0x13) & 0xFCu);
    R(0x4D) = (uint8_t)(R(O_X + x) & 0xE0u);
    R(O_X + x) = (uint8_t)(R(0x4D) + 0x10u);
    R(0x4E) = (uint8_t)((uint8_t)(R(O_Y + x) - R(0x067B)) & 0xE0u);
    s = (unsigned)R(0x4E) + 0x10u;
    s = (s & 0xFFu) + R(0x067B) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    J(mm6_nt_addr(m));
    for (k = 0; k < 4; ++k) {
        if (k == 1 || k == 3) {
            R(0x6B) = (uint8_t)(R(0x6B) + 2u);
            R(0x5C) = (uint8_t)(R(0x5C) + 2u);
        } else if (k == 2) {
            --R(0x6B);
            R(0x5C) = (uint8_t)(R(0x5C) + 0x3Eu);
        }
        r->y = (uint8_t)(R(0x80) & 7u);               /* $DB94 */
        R(0x00) = RD(0xDFB1u + r->y);
        r->y = (uint8_t)(R(0x80) >> 3);
        R(0x0340u + r->y) = (uint8_t)(R(0x0340u + r->y) | R(0x00));
        J(mm6_door_block(m));
    }
    r->x = (uint8_t)(R(0x47) - 0x0Eu);                /* ($D92E's X) */
    do {
        J(mm6_wait1(m));
        r->a = R(0x47);
    } while (r->a != 0u);
}

/* ---- type $CB (bank $29 $9E12): a block Power Mega Man punches -- hit by
 * the punch ($056C = $14) from its left ($E5B6: $0C) it breaks loose
 * (class $50, drawn; its block cleared, $E144), slides right by $9E89's
 * probes ($E61A, $EC11) till it meets a wall, falls till it lands, and
 * sets there for good ($ED21, the block drawn again) -------------------------------- */
static int push_block(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9E12:
            J(mm6_l_init(m, r, 0x9E12u));
            J(mm6_chr(m, 0x6Eu, r->x));
            r->a = 4u;
            R(O_ANGLE + x) = 4u;
            r->a = 1u;
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x9E24:
            r->a = 0u;
            R(O_HIT + x) = 0u;
            YH(0x9E29u, mm6_y_ea6a(m, r));
        case 0x9E2C:
            r->a = R(O_HIT + x);
            if (r->a != 0x14u) { pc = 0x9E24u; continue; }
            r->y = 0u;
            J(mm6_l_side(m, r));
            r->a = R(0x11);
            if (r->a != 0x0Cu) { pc = 0x9E24u; continue; }
            R(O_DMG + x) = 0x50u;
            r->a = 0u;
            R(O_FLAGS + x) = 0u;
            J(block_break(m, r));
            /* fall through */
        case 0x9E49:
            YH(0x9E49u, mm6_y_ea6a(m, r));
        case 0x9E4C:
            R(0x08) = 0x89u;
            r->a = 0x9Eu;
            R(0x09) = 0x9Eu;
            r->y = 0u;
            J(mm6_speeds(m, r->x, 0u));
            r->a = 1u;
            R(0xEE) = 1u;
            J(mm6_l_move_terrain(m, r));
            r->a = (uint8_t)(R(0x11) & 1u);
            if (r->a != 0u) { pc = 0x9E49u; continue; }
            /* fall through */
        case 0x9E66:
            YH(0x9E66u, mm6_y_ea6a(m, r));
        case 0x9E69:
            r->a = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            R(0x08) = 0x89u;
            r->a = 0x9Eu;
            R(0x09) = 0x9Eu;
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            r->a = (uint8_t)(R(0x11) & 1u);
            if (r->a == 0u) { pc = 0x9E66u; continue; }
            J(mm6_l_taken(m, r));
            J(block_break(m, r));
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $CA (bank $3B $82DC): a conveyor's switch -- in turn ($0624)
 * $3C frames of $069B = $8346[n], $44 of $069B / $069A = $834A[n] /
 * $8348[n], $0E still, each with its animation ($834C/$834E/$8350);
 * hits taken ($EA1C) -------------------------------------------------------------- */
static int belt_switch(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x82DC:
            J(mm6_l_init(m, r, 0x82DCu));
            r->a = 0u;
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x82E4:
            r->y = R(O_T5 + x);
            r->y = RD(0x834Cu + r->y);
            J(mm6_l_anim(m, r));
            r->a = 0x3Cu;
            R(O_T0 + x) = 0x3Cu;
            /* fall through */
        case 0x82F3:
            YH(0x82F3u, mm6_y_ea1c(m, r));
        case 0x82F6:
            r->y = R(O_T5 + x);
            r->a = RD(0x8346u + r->y);
            R(0x069B) = r->a;
            if (--R(O_T0 + x) != 0u) { pc = 0x82F3u; continue; }
            r->y = RD(0x834Eu + r->y);
            J(mm6_l_anim(m, r));
            r->a = 0x44u;
            R(O_T0 + x) = 0x44u;
            /* fall through */
        case 0x8310:
            YH(0x8310u, mm6_y_ea1c(m, r));
        case 0x8313:
            r->y = R(O_T5 + x);
            R(0x069B) = RD(0x834Au + r->y);
            r->a = RD(0x8348u + r->y);
            R(0x069A) = r->a;
            if (--R(O_T0 + x) != 0u) { pc = 0x8310u; continue; }
            r->y = RD(0x8350u + r->y);
            J(mm6_l_anim(m, r));
            r->a = 0x0Eu;
            R(O_T0 + x) = 0x0Eu;
            /* fall through */
        case 0x8333:
            YH(0x8333u, mm6_y_ea1c(m, r));
        case 0x8336:
            if (--R(O_T0 + x) != 0u) { pc = 0x8333u; continue; }
            r->a = (uint8_t)(R(O_T5 + x) ^ 1u);
            R(O_T5 + x) = r->a;
            pc = 0x82E4u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $D5 (bank $3B $9A1A): a marker kept while it stands (on screen
 * 8, the probe $10 below it finding class $10), else gone --------------------------- */
static int marker(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    switch (pc) {
    case 0x9A1A:
        J(mm6_l_init(m, r, 0x9A1Au));
        r->a = R(0x57);
        if (r->a == 8u) {
            r->a = 0u;
            R(0x11) = 0u;
            R(0x00) = 0u;
            r->a = 0x10u;
            R(0x01) = 0x10u;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a != 0x10u) { DELETE(); }
        }
        /* fall through */
    case 0x9A36:
    case 0x9A39:
        YIELD(0x9A36u);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ==== Mr. X's fortress 1 ($51 = 8): its boss (type $B7, bank $3B $81D1)
 * -- two halves ($B6, slots 9 and 10) that run a loop of 16 points round
 * the room ($819B/$81AB), one each way ($05B9 the direction), each with
 * its box ($B8) and bombs ($B9); his energy the halves' less one ======== */

/* $3B8138: the halves turned about, their speeds reset, $58 x 2 frames
 * to the next turn. */
static void mx1_turn(Mm6Machine *m, Mm6Regs *r)
{
    r->a = (uint8_t)(R(0x05B9) ^ 1u);
    R(0x05B9) = r->a;
    R(0x05D1) = 1u;
    R(0x05D2) = 1u;
    R(0x05BA) = 0u;
    R(0x05BB) = 0u;
    R(0x0615) = 2u;
    r->a = 0x58u;
    R(0x062C) = 0x58u;
}

/* $3EEF29: the boss's bar filled a unit every 4 frames (sound $31). */
static void bar_fill(Mm6Machine *m, Mm6Regs *r)
{
    R(0x0642) = 1u;
    R(0x03ED) = 0xFFu;
    R(0xDC) = 0xF1u;
    do {
        J(mm6_draw_sprites(m, r));
        J(mm6_hud(m, r));
        J(mm6_wait(m, 4u));
        r->x = 8u;
        R(0xDC) = 0x31u;
        r->a = ++R(0x03ED);
    } while (r->a < 0x1Bu);
}

static int mx1_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int k;
    for (;;) {
        switch (pc) {
        case 0x81D1:
            J(mm6_palette(m, 0xDFu, r->x, r->y));
            r->a = 1u;
            R(O_FLAGS + x) = 1u;
            for (k = 0; k < 2; ++k) {
                r->x = (uint8_t)(9u + k);
                r->y = 0xB6u;
                J(mm6_l_spawn_far(m, r, k ? 0x81FDu : 0x81DFu));
                R(O_XHI + r->x) = 0x11u;
                R(O_X + r->x) = RD(0x8260u + k);
                R(O_Y + r->x) = RD(0x8262u + k);
                r->a = k ? 0u : 8u;
                R(O_T5 + r->x) = r->a;
            }
            r->a = 1u;
            R(0x05B9) = 1u;
            r->x = x = R(0x8F);
            R(0x0615) = RD(0x8264u);
            r->a = RD(0x8266u);
            R(0x062C) = r->a;
            J(bar_fill(m, r));
            r->a = 0u;
            R(0x05B9) = 0u;
            R(0x0615) = 2u;
            r->a = 0x58u;
            R(0x062C) = 0x58u;
            /* fall through */
        case 0x823C:
            YIELD(0x823Cu);
        case 0x823F:
            r->a = (uint8_t)(R(0x03EE) + R(0x03EF) + 1u);
            R(0x03ED) = r->a;
            if (r->a & 0x80u) { DELETE(); }
            if (--R(0x062C) != 0u) { pc = 0x823Cu; continue; }
            if (--R(0x0615) != 0u) { pc = 0x823Cu; continue; }
            J(mx1_turn(m, r));
            pc = 0x823Cu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $3B8270: a half's hits -- drawn again; a hit (not a class $C/$D one)
 * blinks it, the $14 turns them about ($8138), its damage off its energy
 * (sound $35); gone: the explosion ($25, far $41) and $E477; else $E468. */
static int mx1_half_hits(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->x = x = R(0x8F);
    R(O_FLAGS + x) &= 0xFEu;
    r->a = R(O_HIT + x);
    if (r->a == 0u) { return MM6_OBJ_YIELD; }
    r->a &= 0xF0u;
    if (r->a == 0xD0u || r->a == 0xC0u) { return MM6_OBJ_YIELD; }
    R(O_FLAGS + x) |= 1u;
    r->a = R(O_HIT + x);
    if (r->a == 0x14u) { J(mx1_turn(m, r)); }
    R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
    r->a = (uint8_t)(R(O_FLAGS + x) | 1u);
    R(O_FLAGS + x) = r->a;
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    r->a = (uint8_t)(R(O_HP + x) - R(0x00));
    R(O_HP + x) = r->a;
    if (!(r->a & 0x80u)) { return MM6_OBJ_YIELD; }
    R(O_HP + x) = 0xFFu;
    r->y = 0x25u;
    J(mm6_l_spawn_far(m, r, 0x82C9u));
    DONE(r->a);
}

static int mx1_half(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8006:
            J(mm6_l_init(m, r, 0x8006u));
            r->a = 0u;
            R(O_T2 + x) = 0u;
            R(O_T3 + x) = 0u;
            r->a = 0x5Au;
            R(O_T4 + x) = 0x5Au;
            r->y = 0xB8u;
            J(mm6_l_new(m, r));                       /* (the carry not looked at) */
            r->y = R(0x8F);
            r->a = r->y;
            R(O_T0 + r->x) = r->a;
            r->a = 3u;
            J(mm6_l_place(m, r, 2));
            /* fall through */
        case 0x8026:
            YH(0x8026u, mm6_y_ea6a(m, r));
        case 0x8029:
            r->a = R(0x05B9);
            if (r->a != 0u) { pc = 0x8026u; continue; }
            r->a = 1u;
            R(O_T1 + x) = 1u;
            r->a = 0u;
            R(O_T0 + x) = 0u;
            /* fall through */
        case 0x8038:
            r->y = R(O_T5 + x);
            r->a = RD(0x81BBu + r->y);
            R(O_ANGLE + x) = r->a;
            r->a = R(0x05B9);
            if (r->a != 0u) {
                r->a = (uint8_t)(R(O_ANGLE + x) ^ 8u);
                R(O_ANGLE + x) = r->a;
            }
            YH(0x804Eu, mx1_half_hits(m, r));
        case 0x8051:
            r->a = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            R(0xEE) = 0u;
            R(0xEC) = 0u;
            r->a = (uint8_t)(R(O_ANGLE + x) & 4u);
            if (r->a != 0u) {
                r->a = 2u;
                r->y = 1u;
                J(mm6_l_accel_x(m, r));
                r->x = R(0x8F);                       /* $E4D1 */
                J(mm6_l_move(m, r));
                /* $815B: a bomb every $5A frames, its animation $10 */
                if (R(O_T2 + x) == 0u) {
                    int c;
                    r->y = 0x4Cu;
                    J(mm6_l_anim(m, r));
                    r->y = 0xB9u;
                    J(c = mm6_l_new(m, r));
                    if (!c) {
                        r->y = R(0x8F);
                        r->a = r->y;
                        R(O_T0 + r->x) = r->a;
                        r->a = 0x41u;
                        J(mm6_l_place(m, r, 0));
                    }
                    r->x = R(0x8F);
                    r->a = 0x10u;
                    R(O_T3 + x) = 0x10u;
                    ++R(O_T2 + x);
                }
                if (--R(O_T3 + x) == 0u) {
                    r->y = 0x4Bu;
                    J(mm6_l_anim(m, r));
                }
                if (--R(O_T4 + x) == 0u) {
                    --R(O_T2 + x);
                    r->a = 0x5Au;
                    R(O_T4 + x) = 0x5Au;
                }
            } else {
                if (R(O_T1 + x) == 2u && (R(O_T0 + x) & 0x80u)) {
                    r->a = 2u;
                    R(O_T1 + x) = 2u;
                    r->a = 0x80u;
                    R(O_T0 + x) = 0x80u;
                    r->y = 0x0Au;
                    J(mm6_speeds(m, r->x, 0x0Au));
                } else {
                    unsigned c;                       /* $810B: down by 8 more a frame, signed by the way */
                    c = (unsigned)R(O_T0 + x) + 8u;
                    R(O_T0 + x) = (uint8_t)c;
                    R(0xEC) = (uint8_t)c;
                    r->a = (uint8_t)(R(O_T1 + x) + (c >> 8));
                    R(O_T1 + x) = r->a;
                    R(0xEE) = r->a;
                    r->a = R(O_ANGLE + x);
                    if (r->a == 0u) {
                        R(0xEC) ^= 0xFFu;
                        r->a = (uint8_t)(R(0xEE) ^ 0xFFu);
                        R(0xEE) = r->a;
                        if (++R(0xEC) == 0u) { ++R(0xEE); }
                    }
                }
                r->x = R(0x8F);                       /* $E4D1 */
                J(mm6_l_move(m, r));
            }
            /* $8093: at the loop's next point (Mega Man's place borrowed for $EDA8)? */
            {
                uint8_t y;
                R(0x02) = R(0x0486);
                R(0x03) = R(0x04CB);
                y = (uint8_t)((R(O_T5 + x) - R(0x05B9)) & 0x0Fu);
                R(0x04CB) = RD(0x819Bu + y);
                R(0x0486) = RD(0x81ABu + y);
                r->a = 2u;
                R(0x00) = 2u;
                R(0x01) = 2u;
                r->y = 0u;
                J(mm6_l_near(m, r));
                R(0x0486) = R(0x02);
                r->a = R(0x03);
                R(0x04CB) = r->a;
                r->a = R(0x11);
                if (r->a == 0u) { pc = 0x8038u; continue; }
                y = (uint8_t)((R(O_T5 + x) - R(0x05B9)) & 0x0Fu);
                r->y = y;
                R(O_Y + x) = RD(0x819Bu + y);
                r->a = RD(0x81ABu + y);
                R(O_X + x) = r->a;
                if (R(0x05B9) == 0u) { ++R(O_T5 + x); } else { --R(O_T5 + x); }
                r->a = (uint8_t)(R(O_T5 + x) & 0x0Fu);
                R(O_T5 + x) = r->a;
                r->a = (uint8_t)(R(O_ANGLE + x) & 4u);
                if (r->a == 0u) {
                    r->y = 0x4Bu;
                    J(mm6_l_anim(m, r));
                }
            }
            YH(0x8105u, mx1_half_hits(m, r));
        case 0x8108:
            pc = 0x8038u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $B8 (bank $31 $9D7D): a half's box, not drawn -- on it (offset
 * 3), the $14 passed on; gone with it ------------------------------------------- */
static int mx1_box(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9D7D:
            J(mm6_l_init(m, r, 0x9D7Du));
            r->a = 1u;
            R(O_FLAGS + x) = 1u;
            /* fall through */
        case 0x9D85:
            r->a = 0u;
            R(O_HIT + x) = 0u;
            YIELD(0x9D8Au - 0u);
        case 0x9D8D:
            r->y = R(O_T0 + x);
            r->a = R(O_HIT + x);
            if (r->a == 0x14u) { R(O_HIT + r->y) = 0x14u; }
            r->a = 3u;
            r->x = x;
            J(mm6_l_place(m, r, 2));
            r->a = R(O_HP + r->y);
            if (!(r->a & 0x80u)) { pc = 0x9D85u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $B9 (bank $31 $9D53): a half's bomb, falling (table 3) --------------- */
static int mx1_bomb(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9D53:
            J(mm6_l_init(m, r, 0x9D53u));
            r->a = 8u;
            R(O_ANGLE + x) = 8u;
            r->a = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x9D63:
            YH(0x9D63u, mm6_y_ea6a(m, r));
        case 0x9D66:
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->a = 0u;
            R(0xED) = 0u;
            R(0xEB) = 0u;
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            pc = 0x9D63u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* $CA71 with its registers: X down 4, Y $FF, A 1. */
static void w_fade_from(Mm6Machine *m, Mm6Regs *r, uint8_t x)
{
    J(mm6_fade_from(m, x));
    r->x = (uint8_t)(x - 4u);
    r->y = 0xFFu;
    r->a = 1u;
}

/* ---- type $8F (bank $31 $9F2A): a beam that comes and goes -- its Y from
 * the table ($9FB2/$9FB3 by bit 7, $04CB's low nibble), its first wait by
 * bits 4-6 ($9FA8 frames, $9FAD times); on ($0583 $50, sound $3B) $78
 * frames, off $B4, again ---------------------------------------------------------- */
static int beam(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9F2A: {
            unsigned p;
            J(mm6_l_init(m, r, 0x9F2Au));
            r->a = 1u;
            R(O_FLAGS + x) = 1u;
            r->y = (uint8_t)((R(O_Y + x) & 0x70u) >> 4);
            R(O_T0 + x) = RD(0x9FA8u + r->y);
            R(O_T1 + x) = RD(0x9FADu + r->y);
            r->y = (uint8_t)(R(O_Y + x) >> 7);
            R(0x00) = RD(0x9FB2u + r->y);
            R(0x01) = RD(0x9FB3u + r->y);
            r->y = (uint8_t)(R(O_Y + x) & 0x0Fu);
            p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
            r->a = RD(p + r->y);
            R(O_Y + x) = r->a;
        }
            /* fall through */
        case 0x9F65:
            YH(0x9F65u, mm6_y_ea6a(m, r));
        case 0x9F68:
            if (--R(O_T0 + x) != 0u) { pc = 0x9F65u; continue; }
            if (!((uint8_t)--R(O_T1 + x) & 0x80u)) { pc = 0x9F65u; continue; }
            R(O_DMG + x) = 0x50u;
            r->y = 0x86u;
            J(mm6_l_anim(m, r));
            r->a = 0u;
            R(O_FLAGS + x) = 0u;
            R(0xDC) = 0x3Bu;
            r->a = 0x78u;
            R(O_T0 + x) = 0x78u;
            /* fall through */
        case 0x9F8A:
            YH(0x9F8Au, mm6_y_ea6a(m, r));
        case 0x9F8D:
            if (--R(O_T0 + x) != 0u) { pc = 0x9F8Au; continue; }
            R(O_DMG + x) = 0u;
            R(O_FLAGS + x) = 1u;
            R(O_T1 + x) = 0u;
            r->a = 0xB4u;
            R(O_T0 + x) = 0xB4u;
            pc = 0x9F65u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== the castle bosses' shared code (bank $39 $8110-$8182, the fixed
 * bank's $EF5B/$EF60) ================================================= */

/* $39813F: slots X on from the list at ($0E): each entry's first byte a
 * type to make there (far $41 at $814A; bit 7) or not, then X, Y, $059A,
 * $0583 and the animation; the screen's X high $57; ends at a 0 byte, the
 * sprites drawn ($E1DD). */
static void boss_parts(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y = 0u, a;
    unsigned p = (unsigned)R(0x0E) | ((unsigned)R(0x0F) << 8);
    for (;;) {
        m->sp = (uint8_t)(m->sp - 1u);                /* TYA PHA */
        a = RD(p + y);
        r->a = a;
        if (a == 0u) { break; }
        if (a & 0x80u) {
            r->y = a;
            mm6_far(m, 0x814Au, r);
        }
        m->sp = (uint8_t)(m->sp + 1u);                /* PLA TAY */
        ++y;
        R(O_X + r->x) = RD(p + y);
        ++y;
        R(O_Y + r->x) = RD(p + y);
        R(O_XHI + r->x) = R(0x57);
        ++y;
        R(0x059Au + r->x) = RD(p + y);
        ++y;
        R(O_DMG + r->x) = RD(p + y);
        ++y;
        m->sp = (uint8_t)(m->sp - 1u);                /* TYA PHA */
        r->y = RD(p + y);
        J(mm6_l_anim(m, r));
        m->sp = (uint8_t)(m->sp + 1u);
        ++r->x;
        ++y;
        r->y = y;
    }
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA */
    r->a = y;
    J(mm6_draw_sprites(m, r));
    r->x = R(0x8F);
}

/* $398110 (Y 0) / $398114 (1) / $39810C (2): palette A ($062C kept), faded
 * up from $30 below in four steps of 5 frames ($E0E8 / $E0E3 / $E0DE:
 * palettes 7 and 3, $0B too, $1F too). */
static void boss_fade_in(Mm6Machine *m, Mm6Regs *r, uint8_t a, uint8_t y)
{
    int k;
    R(0x062C) = a;
    J(mm6_palette(m, a, r->x, y));
    J(mm6_palette_keep(m));
    r->x = 0xFFu;
    R(0x49) = 0x30u;
    R(0xF5) = RD(0x8139u + y);
    R(0xF6) = RD(0x813Cu + y);
    for (k = 0; k < 4; ++k) {
        if (k < 3) { m->sp = (uint8_t)(m->sp - 2u); } /* JSR $8136 thrice, then into it: JMP ($00F5) */
        if (y == 2u) { w_fade_from(m, r, 0x1Fu); }
        if (y >= 1u) { w_fade_from(m, r, 0x0Bu); }
        w_fade_from(m, r, 0x07u);
        w_fade_from(m, r, r->x);
        J(mm6_wait(m, 5u));
        r->a = (uint8_t)(R(0x49) - 0x10u);
        R(0x49) = r->a;
        if (k < 3) { m->sp = (uint8_t)(m->sp + 2u); }
    }
    r->x = 0xFFu;
}

/* $3FEF60 (slot 8, $EF5B: $062C = $5A first): a castle boss's hits -- a
 * weapon's damage by $EFE0 (by the stage, the weapon: the buster's, $1x,
 * as it is); not while he blinks ($05DF); his palette $BB for the blink
 * ($0624: his own); dead: his palette back, slots 1-21 freed ($D6F1),
 * $05C7 = 0 and gone ($E456); else $E468. */
static int boss_hits(Mm6Machine *m, Mm6Regs *r, int eb)
{
    uint8_t x = 8u;
    if (eb) { R(0x062C) = 0x5Au; }
    r->x = 8u;
    r->a = R(O_HIT + x);
    if (r->a != 0u) {
        r->y = R(0x51);
        if (r->y >= 8u && (r->a & 0xF0u) != 0x10u) {
            R(0x00) = (uint8_t)((r->a & 0xF0u) >> 1);
            r->y = (uint8_t)((R(0x51) - 8u) | R(0x00));
            r->a = RD(0xEFE0u + r->y);
        } else {
            r->a = R(O_HIT + x);
        }
        R(0x00) = (uint8_t)(r->a & 0x0Fu);
        R(O_HIT + x) = 0u;
        if (R(O_T2 + x) == 0u && R(0x00) != 0u) {
            R(0xDC) = 0x35u;
            r->a = (uint8_t)(R(O_HP + x) - R(0x00));
            R(O_HP + x) = r->a;
            if (r->a & 0x80u) {
                J(mm6_palette(m, R(O_T5 + x), r->x, r->y));
                J(mm6_free_slots(m));
                R(0x05C7) = 0u;
                DELETE();
            }
            J(mm6_palette(m, 0xBBu, r->x, r->y));
            R(O_T2 + x) = 0x20u;
        }
    }
    r->a = R(O_T2 + x);
    if (r->a != 0u) {
        if ((r->a & 7u) == 0u) {
            J(mm6_palette(m, 0xBBu, r->x, r->y));
        } else if ((r->a & 3u) == 0u) {
            J(mm6_palette(m, R(O_T5 + x), r->x, r->y));
        }
        --R(O_T2 + x);
    }
    return MM6_OBJ_YIELD;
}

/* ==== Mr. X's fortress 2 ($51 = 9): its boss (type $EB, bank $39
 * $978D), the big one in the background's split (split 7, $0672/$F9 its
 * wobble, $069C its height), his shots ($EC, a spray aimed at Mega Man)
 * and the drops from above ($ED, bursting in two, $EE) =================== */

/* $39983E: his height moved by $03D6, kept to $37-$77. */
static void mx2_height(Mm6Machine *m, Mm6Regs *r)
{
    r->a = (uint8_t)(R(0x03D6) + R(0x04D3));
    if (r->a < 0x37u) { r->a = 0x37u; }
    if (r->a >= 0x78u) { r->a = 0x77u; }
    R(0x04D3) = r->a;
}

/* $399832: $03D6 by the random number's bit 0 ($9859). */
static void mx2_way(Mm6Machine *m, Mm6Regs *r)
{
    r->y = (uint8_t)(R(0xDF) & 1u);
    r->a = RD(0x9859u + r->y);
    R(0x03D6) = r->a;
}

/* $3998C2: a shot ($EC) at slot $8F's offset 3: the carry (none). */
static int mx2_shot(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    r->y = 0xECu;
    J(c = mm6_l_new(m, r));
    if (c) { return 1; }
    r->y = R(0x8F);
    r->a = 3u;
    J(mm6_l_place(m, r, 2));
    return 0;
}

static int mx2_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x978D:
            J(mm6_l_init(m, r, 0x978Du));
            R(O_T4 + x) = 0x30u;
            R(0x0E) = 0xD2u;
            R(0x0F) = 0x98u;
            J(boss_parts(m, r));
            R(0x05DE) = 0x1Du;
            R(0xF1) = 8u;
            r->a = 0x8Eu;
            R(0x0682) = 0x8Eu;
            mm6_far(m, 0x97AEu, r);                   /* the background (the text writer, far $00) */
            R(0xFA) = 1u;
            R(0xF9) = 0xFEu;                          /* $399416: split 7 */
            R(0x0672) = 0xC1u;
            R(0x0677) = 7u;
            r->a = 1u;
            R(0xF4) = 1u;
            J(boss_fade_in(m, r, 0xBFu, 0u));
            J(bar_fill(m, r));
            r->a = 0xFFu;
            R(0x03D6) = 0xFFu;
            /* fall through */
        case 0x97C6:
            YH(0x97C6u, boss_hits(m, r, 0));
        case 0x97C9:
            J(mx2_height(m, r));
            r->a = (uint8_t)(R(0xF3) & 7u);
            if (r->a == 0u) {
                r->y = (uint8_t)(R(0xDF) & 3u);
                R(0xF9) = (uint8_t)(0u - RD(0x9855u + r->y));
                r->a = (uint8_t)(0xBFu + RD(0x9855u + r->y));
                R(0x0672) = r->a;
            } else if ((r->a & 3u) == 0u) {
                R(0xF9) = 0u;
                r->a = 0xBFu;
                R(0x0672) = 0xBFu;
            }
            r->a = (uint8_t)(0x77u - R(0x04D3));
            R(0x069C) = r->a;
            r->a = (uint8_t)(R(0xF3) & 0x3Fu);
            if (r->a == 0u) {
                int c;
                J(c = mx2_shot(m, r));
                if (!c) {
                    r->a = 0xFFu;
                    R(O_ANGLE + r->x) = 0xFFu;
                }
            }
            r->a = R(0x0615);
            if (r->a == 0x18u) { J(mx2_way(m, r)); }
            r->x = x;
            if (--R(O_T4 + x) == 0u) {
                J(mx2_way(m, r));
                r->a = 0x30u;
                R(O_T4 + x) = 0x30u;
                r->y = 0xEDu;
                J(mm6_l_new(m, r));
            }
            pc = 0x97C6u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $EC (bank $39 $9861): his shot -- made with angle $FF it aims
 * at Mega Man and makes one or two more a step either side ($98B0); then
 * off by table 7 -------------------------------------------------------------------- */
static void mx2_sides(Mm6Machine *m, Mm6Regs *r)      /* $3998B0 */
{
    r->a = (uint8_t)((R(O_ANGLE + r->x) + 1u) & 0x0Fu);
    R(0x05) = r->a;
    r->a = (uint8_t)((r->a - 2u) & 0x0Fu);
    R(0x06) = r->a;
}

static int mx2_spray(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9861:
            J(mm6_l_init(m, r, 0x9861u));
            r->a = R(O_ANGLE + x);
            if (r->a & 0x80u) {
                r->y = 0u;
                J(mm6_l_aim(m, r));
                r->a = R(0x11);
                R(O_ANGLE + x) = r->a;
                r->a = (uint8_t)(R(0xDF) & 1u);
                if (r->a != 0u) {
                    J(mx2_sides(m, r));
                    r->a = R(0x05);
                    R(O_ANGLE + r->x) = r->a;
                    J(c = mx2_shot(m, r));
                    if (!c) {
                        r->a = R(0x06);
                        R(O_ANGLE + r->x) = r->a;
                    }
                } else {
                    J(mx2_sides(m, r));
                    J(c = mx2_shot(m, r));
                    if (!c) {
                        r->a = R(0x05);
                        R(O_ANGLE + r->x) = r->a;
                        J(c = mx2_shot(m, r));
                        if (!c) {
                            r->a = R(0x06);
                            R(O_ANGLE + r->x) = r->a;
                        }
                    }
                }
            }
            /* fall through */
        case 0x98A5:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            YH(0x98AAu, mm6_y_ea6a(m, r));
        case 0x98AD:
            pc = 0x98A5u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $ED (bank $3B $8E85): a drop -- at one of four columns
 * ($8F05's odds, not the last one's, $05FE), down till it lands (probes
 * $8F7A) or is hit; then two halves ($EE) either way and the explosion -- */
static int mx2_drop(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8E85:
            J(mm6_l_init(m, r, 0x8E85u));
            R(0x08) = 0x05u;
            r->a = 0x8Fu;
            R(0x09) = 0x8Fu;
            J(mm6_l_pick(m, r));
            if (r->y == R(0x05FE)) { r->y = (uint8_t)((r->y + 1u) & 3u); r->a = r->y; }
            R(0x05FE) = r->y;
            R(O_X + x) = RD(0x8F0Au + r->y);
            r->a = 0u;
            R(O_Y + x) = 0u;
            r->a = R(0x57);
            R(O_XHI + x) = r->a;
            /* fall through */
        case 0x8EB0:
            YIELD(0x8EB0u);
        case 0x8EB3:
            r->a = R(O_HIT + x);
            if (r->a == 0u) {
                R(0x08) = 0x7Au;
                R(0x09) = 0x8Fu;
                r->a = 0u;
                R(0xED) = 0u;
                R(0xEB) = 0u;
                J(mm6_l_fall_terrain(m, r, 0x2Au));
                r->a = (uint8_t)(R(0x11) & 1u);
                if (r->a == 0u) { pc = 0x8EB0u; continue; }
            }
            r->y = 0xEEu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->a = 1u;
                R(O_T1 + r->x) = 1u;
                r->y = 0xEEu;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = R(0x8F);
                    r->a = 3u;
                    J(mm6_l_place(m, r, 2));
                    r->a = 0xFFu;
                    R(O_T1 + r->x) = 0xFFu;
                }
            }
            r->x = x = R(0x8F);
            r->y = 0x25u;
            J(mm6_l_spawn_far(m, r, 0x8EF9u));
            r->a = 0x42u;
            R(O_T2 + x) = 0x42u;
            DONE(0x42u);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $EE (bank $3B $8DAF): a drop's half -- off to its side
 * ($05C8: $ED) and falling (table 3) ------------------------------------------------ */
static int mx2_half(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8DAF:
            J(mm6_l_init(m, r, 0x8DAFu));
            r->a = R(O_T1 + x);
            if (!(r->a & 0x80u)) {
                r->y = 0x65u;
                J(mm6_l_anim(m, r));
            }
            r->a = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0xFEu;
            r->a = 0x0Cu;
            R(O_ANGLE + x) = 0x0Cu;
            /* fall through */
        case 0x8DCB:
            r->a = R(O_T1 + x);
            R(0xED) = r->a;
            r->a = 0u;
            R(0xEB) = 0u;
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            YH(0x8DDCu, mm6_y_ea6a(m, r));
        case 0x8DDF:
            pc = 0x8DCBu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Dr. Wily's castle 1 ($51 = $0C): its boss (type $E0, bank $39
 * $92B6) -- a machine of parts ($E1 x4 at $93F7, their faces; $E1 hit by
 * $1A passes $11 to him and bursts), every 32 frames by $9318 a pause, a
 * floating block ($E3, off $2F: it rides the path $93EE, a conveyor when
 * stood on, the $14 bursts it into a shot at Mega Man, $E4) or a drop
 * ($E2, off slot 9 + $30, aimed at Mega Man) ====================================== */

static int w1_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x92B6:
            J(mm6_l_init(m, r, 0x92B6u));
            R(0x05DE) = 0x2Eu;
            r->a = R(0xDF);
            R(O_T3 + x) = r->a;
            r->x = x = R(0x8F);
            R(0x0E) = 0xF7u;
            R(0x0F) = 0x93u;
            J(boss_parts(m, r));
            J(boss_fade_in(m, r, 0x7Fu, 0u));
            J(bar_fill(m, r));
            r->x = x = R(0x8F);
            r->a = R(0xDF);
            R(O_T4 + x) = r->a;
            /* fall through */
        case 0x92DF:
            YH(0x92DFu, boss_hits(m, r, 0));
        case 0x92E2:
            r->a = (uint8_t)(R(0xF3) & 0x1Fu);
            if (r->a != 0u) { pc = 0x92DFu; continue; }
            r->x = 9u;
            r->y = 0x58u;
            J(mm6_l_anim(m, r));
            r->x = 0x0Cu;
            r->y = 0x59u;
            J(mm6_l_anim(m, r));
            r->x = x = R(0x8F);
            r->a = R(O_T4 + x);
            ++R(O_T4 + x);
            r->y = RD(0x9318u + (r->a & 0x0Fu));
            R(0x08) = RD(0x9312u + r->y);
            R(0x09) = RD(0x9315u + r->y);
            r->a = R(0x09);
            switch (R(0x08) | (R(0x09) << 8)) {
            case 0x9328:
                r->a = 0x14u;
                R(O_T0 + x) = 0x14u;
                pc = 0x932Du;
                continue;
            case 0x9338:
                r->x = 0x0Cu;
                r->y = 0x52u;
                J(mm6_l_anim(m, r));
                r->y = 0xE2u;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = R(0x8F);
                    r->a = 0x2Fu;
                    J(mm6_l_place(m, r, 2));
                }
                pc = 0x92DFu;
                continue;
            case 0x9350:
                r->x = 9u;
                r->y = 0x4Fu;
                J(mm6_l_anim(m, r));
                r->y = 0xE3u;
                J(c = mm6_l_new(m, r));
                if (!c) {
                    r->y = 9u;
                    r->a = 0x30u;
                    J(mm6_l_place(m, r, 2));
                }
                pc = 0x92DFu;
                continue;
            default:
                mm6_fault(m, 0x390000u | R(0x08) | (R(0x09) << 8));
                DELETE();
            }
        case 0x932D:
            YH(0x932Du, boss_hits(m, r, 0));
        case 0x9330:
            if (--R(O_T0 + x) != 0u) { pc = 0x932Du; continue; }
            pc = 0x92DFu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $E1 (bank $39 $9288): a part of him -- hit by $1A, $11 to him
 * ($0574) and a burst ($25) in slot 6 ---------------------------------------------- */
static int w1_part(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9288:
            YIELD(0x9288u);
        case 0x928B:
            r->a = R(O_HIT + x);
            if (r->a == 0u) { pc = 0x9288u; continue; }
            if (r->a == 0x1Au) {
                r->a = 0x11u;
                R(0x0574) = 0x11u;
                r->x = 6u;
                r->y = 0x25u;
                J(mm6_l_spawn_far(m, r, 0x929Du));
                r->a = 0x40u;
                R(O_T2 + r->x) = 0x40u;
            }
            r->x = x = R(0x8F);
            r->a = 0u;
            R(O_HIT + x) = 0u;
            pc = 0x9288u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $E3 (bank $39 $936E): a floating block -- legs of the path
 * $93EE (angle, frames; $FF: it bursts, $25), by speed table 0; stood on
 * ($20) it carries Mega Man ($069A/$069B), the $14 bursts it into a shot
 * at him ($E4 in slot 6) ------------------------------------------------------------ */
static int w1_block(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x936E:
            J(mm6_l_init(m, r, 0x936Eu));
            r->a = 0u;
            R(O_T0 + x) = 0u;
            r->a = 0x0Cu;
            R(O_ANGLE + x) = 0x0Cu;
            /* fall through */
        case 0x937B:
            r->y = R(O_T0 + x);
            R(O_T0 + x) = (uint8_t)(R(O_T0 + x) + 2u);
            r->a = RD(0x93EEu + r->y);
            if (r->a & 0x80u) {
                r->y = 0x25u;
                J(mm6_l_spawn_far(m, r, 0x938Cu));
                r->a = 0u;
                R(O_T2 + r->x) = 0u;
                DONE(0u);
            }
            R(O_ANGLE + x) = r->a;
            ++r->y;
            r->a = RD(0x93EEu + r->y);
            R(O_T1 + x) = r->a;
            ++r->y;
            /* fall through */
        case 0x93A3:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            YH(0x93A8u, mm6_y_e9d3(m, r));
        case 0x93AB:
            r->a = R(O_HIT + x);
            if (r->a == 0x14u) {
                r->x = 6u;
                r->y = 0xE4u;
                J(mm6_l_spawn_far(m, r, 0x93B8u));
                r->a = 3u;
                r->y = R(0x8F);
                J(mm6_l_place(m, r, 2));
                DELETE();
            }
            r->a = R(O_HIT + x);
            if (r->a != 0u) {
                if (r->a == 0x20u) {
                    r->y = 0u;
                    J(mm6_speeds(m, r->x, 0u));
                    R(0x069A) = R(0xEB);
                    r->a = R(0xED);
                    R(0x069B) = r->a;
                }
                r->a = 0u;
                R(O_HIT + x) = 0u;
            }
            if (--R(O_T1 + x) != 0u) { pc = 0x93A3u; continue; }
            pc = 0x937Bu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $E2 (bank $3B $8F15): a drop -- at Mega Man (off by $8F77's
 * odds unless he flies the Jet), by table 8 over the terrain ($8F7A);
 * landed on its top ($04CB below $80: no) it stays $27 frames ($55) ------------ */
static int w1_drop(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8F15:
            J(mm6_l_init(m, r, 0x8F15u));
            r->y = 0u;
            J(mm6_l_aim(m, r));
            r->a = R(0x11);
            R(O_ANGLE + x) = r->a;
            r->a = R(0x9B);
            if (r->a != 1u) {
                R(0x08) = 0x74u;
                R(0x09) = 0x8Fu;
                J(mm6_l_pick(m, r));
                r->a = (uint8_t)((RD(0x8F77u + r->y) + R(O_ANGLE + x)) & 0x0Fu);
                R(O_ANGLE + x) = r->a;
            }
            /* fall through */
        case 0x8F3F:
            R(0x08) = 0x7Au;
            R(0x09) = 0x8Fu;
            r->y = 8u;
            J(mm6_l_speed_move_terrain(m, r));
            r->a = R(0x11);
            if (r->a != 0u) {
                r->a = R(O_Y + x);
                if (!(r->a & 0x80u)) { DELETE(); }
                r->y = 0x55u;
                J(mm6_l_anim(m, r));
                r->a = 0x27u;
                R(O_T0 + x) = 0x27u;
                pc = 0x8F69u;
                continue;
            }
            r->a = R(0x12);
            if (r->a != 0u) { DELETE(); }
            YH(0x8F54u, mm6_y_e9d3(m, r));
        case 0x8F57:
            pc = 0x8F3Fu;
            continue;
        case 0x8F69:
            YH(0x8F69u, mm6_y_e9d3(m, r));
        case 0x8F6C:
            if (--R(O_T0 + x) != 0u) { pc = 0x8F69u; continue; }
            DELETE();
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Dr. Wily's castle 2 ($51 = $0D): its boss (type $E5, bank $39
 * $942F) -- a machine that rolls (its parts $E6 in slots 9-11 with it,
 * $94FD: angle $0C or 4, their X high kept), in till it is on screen,
 * then after Mega Man; its gun (slot 9) answers his B with a shot ($2E)
 * and every $62 frames drops a bomb ($E7) when he is under it; hit by
 * the weapons that stop it ($0574-$0576), it backs off ============================ */

static void w2_anim(Mm6Machine *m, Mm6Regs *r, uint8_t a, uint8_t b)   /* $9530 / $953D */
{
    r->x = 0x0Au;
    r->y = a;
    J(mm6_l_anim(m, r));
    ++r->x;
    r->y = b;
    J(mm6_l_anim(m, r));
}

static void w2_roll(Mm6Machine *m, Mm6Regs *r, uint8_t a)                /* $3994FD */
{
    R(0x03D6) = a;
    r->a = R(0x05BA);
    if (r->a == 0u) { return; }
    for (r->x = 0x0Bu; r->x != 7u; --r->x) {
        r->a = R(0x03D6);
        R(O_ANGLE + r->x) = r->a;
        r->y = r->a == 4u ? 4u : 1u;
        J(mm6_l_speed_move(m, r));
        r->a = (uint8_t)(R(0x57) - R(O_XHI + r->x));
        R(O_YHI + r->x) = r->a;
    }
    r->a = (uint8_t)(0xB0u - R(0x048E));
    R(0x069D) = r->a;
}

static int w2_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int k;
    for (;;) {
        switch (pc) {
        case 0x942F:
            J(mm6_l_init(m, r, 0x942Fu));
            R(0x05DE) = 0x2Fu;
            r->x = x = R(0x8F);
            R(0x0E) = 0xCCu;
            R(0x0F) = 0x95u;
            J(boss_parts(m, r));
            R(0x05BA) = 0xB4u;
            r->a = 1u;
            R(0x05E8) = 1u;
            for (k = 3; k >= 0; --k) {
                --R(0x04BCu + (unsigned)k);
                ++R(0x0477u + (unsigned)k);
            }
            r->x = 0xFFu;
            r->a = 0u;
            R(0xFB) = 0u;
            R(0xF9) = 0xFEu;                          /* $399416: split 7 */
            R(0x0672) = 0xC1u;
            R(0x0677) = 7u;
            r->a = 1u;
            R(0xF4) = 1u;
            R(0xF8) = 1u;
            J(mm6_palette(m, 0xB8u, r->x, r->y));
            J(bar_fill(m, r));
            J(w2_anim(m, r, 0x5Fu, 0x60u));
            r->x = x = R(0x8F);
            r->a = 0xB8u;
            R(O_T5 + x) = 0xB8u;
            /* fall through */
        case 0x9474:
            J(w2_roll(m, r, 0x0Cu));
            r->a = R(0x069D);
            if (r->a == 0u) {
                r->a = 0u;
                R(0xF8) = 0u;
                pc = 0x9488u;
                continue;
            }
            YH(0x947Eu, boss_hits(m, r, 0));
        case 0x9481:
            pc = 0x9474u;
            continue;
        case 0x9488:
            J(w2_anim(m, r, 0x5Fu, 0x60u));
            /* fall through */
        case 0x948B:
            J(w2_roll(m, r, 0x0Cu));
            /* fall through */
        case 0x9490:
            r->a = (uint8_t)(R(0x0574) | R(0x0575) | R(0x0576));
            if (r->a != 0u) {
                r->a = 0u;
                R(0x0575) = 0u;
                R(0x0576) = 0u;
                r->a = 8u;
                R(0x05B9) = 8u;
                J(w2_anim(m, r, 0x5Fu, 0x60u));
                pc = 0x94C3u;
                continue;
            }
            YH(0x949Bu, boss_hits(m, r, 0));
        case 0x949E:
            r->a = R(0x0486);
            if (r->a >= R(0x048E)) {
                J(w2_anim(m, r, 0x5Fu, 0x60u));
                pc = 0x94E5u;
                continue;
            }
            r->a = R(0x048E);
            if (r->a >= 0x40u) { pc = 0x948Bu; continue; }
            J(w2_anim(m, r, 0x5Du, 0x5Eu));
            pc = 0x9490u;
            continue;
        case 0x94C3:
            YH(0x94C3u, boss_hits(m, r, 0));
        case 0x94C6:
            r->a = R(0x048E);
            if (r->a < 0xAFu) { J(w2_roll(m, r, 4u)); }
            if (--R(0x05B9) != 0u) { pc = 0x94C3u; continue; }
            pc = 0x9488u;
            continue;
        case 0x94E0:
            J(w2_roll(m, r, 4u));
            /* fall through */
        case 0x94E5:
            YH(0x94E5u, boss_hits(m, r, 0));
        case 0x94E8:
            r->a = R(0x0486);
            if (r->a < R(0x048E)) { pc = 0x9488u; continue; }
            r->a = R(0x048E);
            if (r->a < 0xAFu) { pc = 0x94E0u; continue; }
            J(w2_anim(m, r, 0x5Du, 0x5Eu));
            pc = 0x94E5u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $E6 (bank $39 $954A): its parts; the gun (slot 9) -------------------- */
static int w2_part(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x954A:
            if (x == 9u) { pc = 0x9554u; continue; }
            /* fall through */
        case 0x954E:
        case 0x9551:
            YIELD(0x954Eu);
        case 0x9554:
            r->a = R(0x04BC);
            if (r->a == 0u) {
                r->a = (uint8_t)(R(0x05E8) - 1u);
                R(0x05E8) = r->a;
                if (r->a & 0x80u) {
                    ++R(0x05E8);
                    r->a = (uint8_t)(R(0x40) & 0x40u);
                    if (r->a != 0u) {
                        r->a = 0x1Eu;
                        R(0x05E8) = 0x1Eu;
                        r->y = 0x2Eu;
                        J(c = mm6_l_new(m, r));
                        if (!c) {
                            r->a = 0x24u;
                            R(0x0458u + r->x) = 0x24u;
                            r->y = 8u;
                            r->a = 0x34u;
                            J(mm6_l_place(m, r, 2));
                        }
                        r->a = 0x62u;
                        R(O_T0 + r->x) = 0x62u;
                    }
                }
            }
            YIELD(0x9584u);
        case 0x9587:
            if (--R(O_T0 + x) != 0u) { pc = 0x9554u; continue; }
            r->a = (uint8_t)(R(0x0486) - R(0x048E));
            if (R(0x0486) >= R(0x048E)) { pc = 0x9554u; continue; }
            r->a = 0x0Au;
            R(O_T1 + x) = 0x0Au;
            r->y = 0xE7u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->y = 8u;
                r->a = 0x22u;
                J(mm6_l_place(m, r, 2));
            }
            J(w2_anim(m, r, 0x5Du, 0x5Eu));
            r->x = 8u;
            r->y = 0x5Bu;
            J(mm6_l_anim(m, r));
            /* fall through */
        case 0x95B2:
            YIELD(0x95B2u);
        case 0x95B5:
            if (--R(O_T1 + x) != 0u) { pc = 0x95B2u; continue; }
            r->a = 0xB4u;
            R(O_T0 + x) = 0xB4u;
            J(w2_anim(m, r, 0x5Fu, 0x60u));
            r->x = 8u;
            r->y = 0x5Au;
            J(mm6_l_anim(m, r));
            pc = 0x9554u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $E7 (bank $3B $8F90): its bomb -- up and back down (table 0
 * from $FE.80), bursting ($25) at the floor ($B8) ------------------------------------ */
static int w2_bomb(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8F90:
            J(mm6_l_init(m, r, 0x8F90u));
            r->a = 0x0Cu;
            R(O_ANGLE + x) = 0x0Cu;
            r->a = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            /* fall through */
        case 0x8FA0:
            YH(0x8FA0u, mm6_y_e9d3(m, r));
        case 0x8FA3:
            R(0xED) = 0xFEu;
            r->a = 0x80u;
            R(0xEB) = 0x80u;
            r->y = 0u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            r->a = R(O_Y + x);
            if (r->a < 0xB8u) { pc = 0x8FA0u; continue; }
            r->y = 0x25u;
            J(mm6_l_spawn_far(m, r, 0x8FBCu));
            r->a = 0x43u;
            R(O_T2 + r->x) = 0x43u;
            DONE(0x43u);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Dr. Wily's castle 3 ($51 = $0E): the teleporters' room ============ */

/* $3FE005: the sprites, the bars, a frame; X kept (A = X). */
static void e_show(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    m->sp = (uint8_t)(m->sp - 1u);                    /* TXA PHA */
    R(0x8C) = 0u;
    J(mm6_draw_sprites_from(m, r));
    J(mm6_hud(m, r));
    m->sp = (uint8_t)(m->sp + 1u);
    r->x = x;
    r->a = x;
    mm6_wait1(m);                                     /* (JMP $C62B) */
}

/* $3FE024: Mega Man shown, the pose (animation 6), 8 frames. */
static void e_pose(Mm6Machine *m, Mm6Regs *r)
{
    r->a = (uint8_t)(R(0x03B7) & 0xFEu);              /* $E012 */
    R(0x03B7) = r->a;
    r->x = 0u;
    r->y = 6u;
    J(mm6_anim_set(m, 0u, 6u));
    r->a = 1u;
    r->y = 0u;
    for (r->x = 8u; r->x != 0u; --r->x) { J(e_show(m, r)); }
}

/* $399AB6: CHR $2A, a frame, the pose, faded out. */
static void e_tele_out(Mm6Machine *m, Mm6Regs *r)
{
    int direct = R(0xFD) == 0u;
    J(mm6_chr(m, 0x2Au, r->x));
    r->a = 0x2Au;
    if (direct) { r->y = 0x10u; }
    J(mm6_wait1(m));
    J(e_pose(m, r));
    mm6_fade_out(m);                                  /* (JMP $CA3D) */
}

/* $399AC4: thread 1 stopped, $9E = 0, his CHR by the adaptor ($9AF2), his
 * palette $AE, the weapon's CHR ($F708). */
static void e_tele_chr(Mm6Machine *m, Mm6Regs *r)
{
    int direct;
    r->y = 1u;
    mm6_thread_kill(m, 1u);
    r->a = 0u;
    R(0x9E) = 0u;
    r->x = R(0x9B);
    direct = R(0xFD) == 0u;
    J(mm6_chr(m, RD(0x9AF2u + r->x), r->x));
    if (direct) { r->y = 0x10u; }
    J(mm6_palette(m, R(0xAE), r->x, r->y));
    r->a = R(0xAE);
    r->x = R(0x0699);
    if (r->x != 0u) {
        direct = R(0xFD) == 0u;
        J(mm6_chr(m, RD(0xF708u + r->x), r->x));
        r->a = RD(0xF708u + r->x);
        if (direct) { r->y = 0x10u; }
    }
}

/* $3989A5 (screen 0's routine): on the teleporter ($064B = $1F) he goes
 * to screen 8: out, the room redrawn there (CHR $A9, $D712, $DC66), in. */
static int w3_teleport(Mm6Machine *m, Mm6Regs *r)
{
    r->a = R(0x064B);
    if (r->a != 0x1Fu) { return 0; }
    R(0x0486) = (uint8_t)((R(0x0486) & 0xE0u) | 0x10u);
    J(e_tele_out(m, r));
    J(e_tele_chr(m, r));
    J(mm6_player_state(m, 0u, r));                    /* $E0FD */
    R(0x03B7) &= 0xDFu;
    R(0x0486) = 0x80u;
    r->a = 0x50u;
    R(0x04CB) = 0x50u;
    J(mm6_free_slots(m));
    J(mm6_draw_sprites(m, r));
    R(0x064F) = 0xA9u;
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $3989F5 */
    r->a = 8u;
    R(0x57) = 8u;
    R(0x046F) = 8u;
    r->y = 8u;
    R(0x0680) = 0xFFu;                                /* JMP $D712 */
    r->a = 0xFFu;
    mm6_far(m, 0xD717u, r);
    m->sp = (uint8_t)(m->sp + 2u);
    R(0xDC) = 0xF0u;
    J(mm6_wait1(m));
    R(0xDC) = 0x0Bu;
    J(mm6_screen_draw(m, r));
    J(mm6_fade_in(m));
    return 0;
}

/* $398E3B (screen 8's routine, the refights' room): Mega Man put at $7F
 * while he beams in; on a teleporter ($064B $1F, the probe under him
 * class $10) its tile ($13 & $3F >> 2) picks the Robot Master ($8ED2:
 * $063D) and the place ($8EC8: X, $06A9; $06AA his Y): out, and either
 * the ninth ($80: the stage won, $F0 = 1) or his room (screen $063D + 9,
 * palette $9A + it), in by the beam ($E037); the room's object gone. */
static int w3_refights(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a;
    if (R(0x03A0) == 3u) { R(0x0486) = 0x7Fu; }
    r->a = R(0x064B);
    if (r->a != 0x1Fu) { return 0; }
    r->x = 0u;
    R(0x11) = 0u;
    R(0x00) = 0u;
    R(0x01) = 0u;
    J(mm6_probe(m, r));                               /* $D9CF */
    r->a = R(0x11);
    if (r->a != 0x10u) { return 0; }
    r->a = R(0x13);
    R(0x80) = r->a;
    r->y = (uint8_t)((r->a & 0x3Fu) >> 2);
    R(0x063D) = RD(0x8ED2u + r->y);
    R(0x06AA) = R(0x04CB);
    a = RD(0x8EC8u + r->y);
    R(0x0486) = a;
    R(0x06A9) = a;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    J(e_tele_out(m, r));
    J(e_tele_chr(m, r));
    J(mm6_free_slots(m));
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA */
    r->a = a;
    if (a == 0x80u) {
        r->a = 1u;
        R(0xF0) = 1u;
        return 0;
    }
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $3989F5 */
    r->a = (uint8_t)(R(0x063D) + 9u);
    R(0x57) = r->a;
    R(0x046F) = r->a;
    r->y = r->a;
    R(0x0680) = 0xFFu;                                /* JMP $D712 */
    r->a = 0xFFu;
    mm6_far(m, 0xD717u, r);
    m->sp = (uint8_t)(m->sp + 2u);
    r->y = 2u;
    mm6_thread_kill(m, 2u);
    J(mm6_palette(m, (uint8_t)(R(0x063D) + 0x9Au), r->x, r->y));
    r->a = 0x40u;
    R(0x0486) = 0x40u;
    J(mm6_screen_draw(m, r));
    r->a = (uint8_t)(R(0x03B7) | 1u);                 /* $E01B */
    R(0x03B7) = r->a;
    J(mm6_draw_sprites(m, r));
    J(mm6_fade_in(m));
    r->a = 0x10u;
    R(0x04CB) = 0x10u;
    J(mm6_beam_fall(m, r->x, r));
    J(e_tele_chr(m, r));
    ++R(0x04CA);
    return 0;
}

/* $398EE7 (a refight's room's start, screens 9-$10): his arrival ($FA5F)
 * and fight (his own code, mm6_boss.c); beaten: an energy capsule ($39)
 * where he fell, taken; his bar off, the slots freed; Mega Man down to the
 * floor and out ($DFB9, faded); his teleporter's blocks broken ($8EDC,
 * $DB94), back at the teleporters' room (screen 8, palette $97, where he
 * stood; $034C = $FF when all four $0348 are), in ($9AE6), the room's
 * object gone.  1: yielded (*next), 2: gone. */
static int w3_refight_room(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    Mm6Regs r;
    int y;
    r.x = x;
    r.y = 0u;
    r.a = 0u;
    for (;;) {
        switch (pc) {
        case 0x8EE7:
            R(0xDC) = 0x0Cu;
            J(mm6_boss_arrival(m, &r));
            r.x = x = R(0x8F);
            /* fall through */
        case 0x8EF0:
            *next = 0x8EF3u;
            return 1;
        case 0x8EF3:
            if (R(0x03A8) != 0u) { pc = 0x8EF0u; continue; }
            r.y = 0x39u;
            J(mm6_l_new(m, &r));
            R(O_Y + r.x) = R(0x04D3);
            R(O_X + r.x) = R(0x048E);
            r.a = R(0x57);
            R(O_XHI + r.x) = r.a;
            R(0x063E) = r.x;
            /* fall through */
        case 0x8F11:
            *next = 0x8F14u;
            return 1;
        case 0x8F14:
            r.x = R(0x063E);
            R(O_T0 + r.x) = 0x10u;
            if (R(O_TYPE + r.x) != 0u) { pc = 0x8F11u; continue; }
            R(0x0642) = 0u;
            J(mm6_free_slots(m));
            /* fall through */
        case 0x8F29:
            R(0x99) = 0u;                             /* $D430 with 0 */
            R(0x40) = (uint8_t)(R(0x40) & 0x40u);
            R(0x42) = 0u;
            R(0x9A) = 0u;
            *next = 0x8F31u;
            return 1;
        case 0x8F31:
            if (R(0x04CB) < 0xB4u) { pc = 0x8F29u; continue; }
            J(mm6_beam_out(m, &r));
            J(mm6_fade_out(m));
            R(0xDC) = 0x0Bu;
            r.y = R(0x063D);
            R(0x80) = RD(0x8EDCu + r.y);
            for (y = 0; y < 4; ++y) {
                if (y) { ++R(0x80); }
                r.y = (uint8_t)(R(0x80) & 7u);        /* $DB94 */
                R(0x00) = RD(0xDFB1u + r.y);
                r.y = (uint8_t)(R(0x80) >> 3);
                r.a = (uint8_t)(R(0x0340u + r.y) | R(0x00));
                R(0x0340u + r.y) = r.a;
            }
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $3989F5 */
            r.a = 8u;
            R(0x57) = 8u;
            R(0x046F) = 8u;
            r.y = 8u;
            R(0x0680) = 0xFFu;                        /* JMP $D712 */
            r.a = 0xFFu;
            mm6_far(m, 0xD717u, &r);
            m->sp = (uint8_t)(m->sp + 2u);
            J(mm6_palette(m, 0x97u, r.x, r.y));
            R(0x0486) = R(0x06A9);
            R(0x04CB) = R(0x06AA);
            for (y = 3; y >= 0; --y) {
                if (R(0x0348u + (unsigned)y) != 0xFFu) { break; }
            }
            r.y = (uint8_t)y;
            if (y < 0) { R(0x034C) = 0xFFu; }
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $399AE6 */
            R(0x03B7) |= 1u;                          /* $E01B */
            J(mm6_screen_draw(m, &r));
            J(mm6_fade_in(m));
            mm6_beam_pose(m, &r);                     /* (JMP $E0BB) */
            m->sp = (uint8_t)(m->sp + 2u);
            J(e_tele_chr(m, &r));
            return 2;
        default:
            mm6_fault(m, 0x390000u | pc);
            return 2;
        }
    }
}

/* ==== Dr. Wily's castle 4 ($51 = $0F): the Wily Machine (type $EF, bank
 * $39 $9AFE) -- the machine in the background (text $8B, split $19), its
 * parts ($E9, slots 9-14 at $9DD6) carried along ($9D93), its hops
 * ($9C70: slot 9's speeds, slot 8 moved), a quake ($9C9B: the split's
 * wobble) and sprays of shots ($F0, $9D10).  Its routines save the main
 * loop's return ($9D65: $0623/$063A) since they yield ($9D93 -> $EF60),
 * and go back to it by $9D75 ==================================================== */

/* $399D93: the parts at the machine's place ($9DCA/$9DD0: 6, or 3 when
 * slot 8 is $F1), the split's scroll to it, then $EF60 (its hits, the
 * yield). */
static int wm_frame(Mm6Machine *m, Mm6Regs *r)
{
    int8_t x;
    R(0x069D) = (uint8_t)(0xBAu - R(0x048E));
    R(0x069C) = (uint8_t)(0x8Fu - R(0x04D3));
    x = R(0x03A8) == 0xF1u ? 2 : 5;
    for (; x >= 0; --x) {
        R(0x048Fu + (unsigned)x) = (uint8_t)(R(0x048E) + RD(0x9DCAu + (unsigned)x));
        R(0x04D4u + (unsigned)x) = (uint8_t)(R(0x04D3) + RD(0x9DD0u + (unsigned)x));
    }
    r->x = 0xFFu;
    return boss_hits(m, r, 0);                        /* (JMP $EF60) */
}

/* $399C70: a hop's frame: slot 9's angle 1, its speeds ($05DF/$05F6 X,
 * table 3's fall on its $060D/$0624) moving slot 8 ($E4D1); landed at
 * $8F (sound $60): 1. */
static int wm_hop(Mm6Machine *m, Mm6Regs *r)
{
    r->x = 9u;
    R(O_ANGLE + 9u) = 1u;
    R(0xEB) = R(O_T2 + 9u);
    R(0xED) = R(O_T3 + 9u);
    r->y = 3u;
    J(mm6_l_accel_y(m, r));
    r->x = R(0x8F);                                   /* $E4D1 */
    J(mm6_l_move(m, r));
    r->a = R(O_Y + r->x);
    if (r->a < 0x8Fu) { return 0; }
    R(0xDC) = 0x60u;
    r->a = 0x8Fu;
    R(O_Y + r->x) = 0x8Fu;
    return 1;
}

static void wm_hop_start(Mm6Machine *m, Mm6Regs *r)  /* $399C5B */
{
    r->x = 9u;
    R(O_T4 + 9u) = 0xD0u;
    R(O_T5 + 9u) = 0xFAu;
    r->a = 0u;
    R(O_XSUB + 9u) = 0u;
    R(O_YSUB + 9u) = 0u;
}

static void wm_hop_stop(Mm6Machine *m, Mm6Regs *r)  /* $399BED */
{
    r->a = 0u;
    R(0x05E8) = 0u;
    R(0x05FF) = 0u;
    R(0x0616) = 0u;
    R(0x062D) = 0u;
}

static void wm_save(Mm6Machine *m, Mm6Regs *r, uint16_t ret)   /* $399D65: the main loop's return kept */
{
    R(0x0623) = (uint8_t)(ret >> 8);
    R(0x063A) = (uint8_t)ret;
    r->a = (uint8_t)ret;
    r->x = 9u;
}

/* $399F4B: the Capsule's shots when none is out ($03AC-$03AF): by the
 * angle to Mega Man ($E1B6) four slots of 12-15 from it, the first a
 * homing one ($F3), the rest $F0, each at the Capsule + $36 + its slot,
 * its angle $E1A6. */
static void wm_fire(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x;
    r->a = (uint8_t)(R(0x03AC) | R(0x03AD) | R(0x03AE) | R(0x03AF));
    if (r->a != 0u) { return; }
    r->x = 8u;
    r->y = 0u;
    J(mm6_l_aim(m, r));
    r->y = R(0x11);
    x = RD(0xE1B6u + r->y);
    R(0x07) = 4u;
    r->y = 0xF3u;
    for (;;) {
        x = (uint8_t)((x & 3u) + 0x0Cu);
        r->x = x;
        mm6_far(m, 0x9F77u, r);
        R(0x00) = r->x;
        r->a = (uint8_t)(0x36u + r->x);
        r->y = 8u;
        J(mm6_l_place(m, r, 2));
        r->a = RD(0xE1A6u + r->x);
        R(O_ANGLE + r->x) = r->a;
        x = (uint8_t)(r->x + 1u);
        r->x = x;
        if (--R(0x07) == 0u) { break; }
        r->y = 0xF0u;
    }
}

static int wm_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x9AFE:
            J(mm6_l_init(m, r, 0x9AFEu));
            r->x = 0x14u;
            J(mm6_thread_create(m, 0x14u));
            R(0xF1) = 8u;
            r->a = 0x8Bu;
            R(0x0682) = 0x8Bu;
            mm6_far(m, 0x9B0Fu, r);                   /* the machine drawn (text $8B) */
            r->a = 0u;
            R(0x0678) = 0u;
            R(0x0679) = 0u;
            R(0x0677) = 0x19u;
            R(0x0672) = 0xC1u;
            R(0xF9) = 0xFEu;
            R(0xF4) = 1u;
            r->a = 1u;
            R(0xFA) = 1u;
            r->x = x = R(0x8F);
            R(0x0E) = 0xD6u;
            R(0x0F) = 0x9Du;
            J(boss_parts(m, r));
            J(boss_fade_in(m, r, 0xCCu, 1u));
            J(bar_fill(m, r));
            r->a = 1u;
            R(0x0679) = 1u;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9CCD with $18 (return $9B52) */
            R(0x05B9) = 0x18u;
            wm_save(m, r, 0x9B52u);
            pc = 0x9CD3u;
            continue;
        /* ---- the main loop ($9B53-$9B6F) ---- */
        case 0x9B53:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9BB3 */
            r->a = 0u;
            R(0x05E8) = 0u;
            r->a = 0xFEu;
            R(0x05FF) = 0xFEu;
            J(wm_hop_start(m, r));
            wm_save(m, r, 0x9B55u);
            pc = 0x9BC3u;
            continue;
        case 0x9B56:
        case 0x9B64:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9C9B */
            wm_save(m, r, (uint16_t)(pc + 2u));
            r->a = 0x40u;
            R(0x05B9) = 0x40u;
            pc = 0x9CA3u;
            continue;
        case 0x9B59:
        case 0x9B67:
            r->a = 0x18u;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9CCD */
            R(0x05B9) = 0x18u;
            wm_save(m, r, (uint16_t)(pc + 4u));
            pc = 0x9CD3u;
            continue;
        case 0x9B5E:
        case 0x9B6C:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9D10 */
            wm_save(m, r, (uint16_t)(pc + 2u));
            r->x = 8u;
            r->y = 0u;
            J(mm6_l_aim(m, r));
            r->y = (uint8_t)(R(0x11) - 2u);
            R(0x05BB) = r->y;
            r->a = 3u;
            R(0x05D2) = 3u;
            pc = 0x9D26u;
            continue;
        case 0x9B61:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9C21 */
            r->a = 0u;
            R(0x05E8) = 0u;
            r->a = 2u;
            R(0x05FF) = 2u;
            wm_save(m, r, 0x9B63u);
            J(wm_hop_start(m, r));
            pc = 0x9C31u;
            continue;
        case 0x9B6F:
            pc = 0x9B53u;
            continue;
        /* ---- the second form (type $F1, $399E1B) ---- */
        case 0x9E1B:
            J(mm6_l_init(m, r, 0x9E1Bu));
            r->x = x = R(0x8F);
            R(0x0E) = 0x6Au;
            R(0x0F) = 0x9Eu;
            J(boss_parts(m, r));
            R(0x048E) = (uint8_t)(0xBAu - R(0x069D));
            R(0x04D3) = (uint8_t)(0x8Fu - R(0x069C));
            r->a = 0xCCu;
            R(0x062C) = 0xCCu;
            YH(0x9E42u, wm_frame(m, r));
        case 0x9E45:
            J(bar_fill(m, r));
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9B9A */
            r->a = R(0x04D3);
            if (r->a >= 0x8Fu) {                      /* (on the floor: an RTS) */
                m->sp = (uint8_t)(m->sp + 2u);
                pc = 0x9E4Bu;
                continue;
            }
            r->a = 0u;
            R(0x05E8) = 0u;
            R(0x05FF) = 0u;
            R(0x0616) = 0u;
            R(0x062D) = 0u;
            wm_save(m, r, 0x9E4Au);                   /* (JMP $9BC0) */
            pc = 0x9BC3u;
            continue;
        case 0x9E4B:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9B72: a hop left, its speeds by $9B97's odds */
            r->a = 0xFFu;
            R(0x0679) = 0xFFu;
            R(0x08) = 0x97u;
            R(0x09) = 0x9Bu;
            J(mm6_l_pick(m, r));
            R(0x05E8) = RD(0x9B91u + r->y);
            r->a = RD(0x9B94u + r->y);
            R(0x05FF) = r->a;
            J(wm_hop_start(m, r));
            wm_save(m, r, 0x9E4Du);
            pc = 0x9BC3u;
            continue;
        case 0x9E4E:
        case 0x9E5C:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9C9B */
            wm_save(m, r, (uint16_t)(pc + 2u));
            r->a = 0x40u;
            R(0x05B9) = 0x40u;
            pc = 0x9CA3u;
            continue;
        case 0x9E51:
        case 0x9E5F:
            r->a = 0x18u;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9CCD */
            R(0x05B9) = 0x18u;
            wm_save(m, r, (uint16_t)(pc + 4u));
            pc = 0x9CD3u;
            continue;
        case 0x9E56:
        case 0x9E64: {                                /* JSR $9CEF: a shot at Mega Man, its end waited */
            int c2;
            m->sp = (uint8_t)(m->sp - 2u);
            wm_save(m, r, (uint16_t)(pc + 2u));
            r->y = 0xF0u;
            J(c2 = mm6_l_new(m, r));
            if (!c2) {
                r->y = 8u;
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
                r->y = 0u;
                J(mm6_l_aim(m, r));
                r->a = R(0x11);
                R(O_ANGLE + r->x) = r->a;
            }
            R(0x05E9) = r->x;
            pc = 0x9D57u;
            continue;
        }
        case 0x9E59:
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9BFC: a hop right, by $9B97's odds */
            r->a = 1u;
            R(0x0679) = 1u;
            R(0x08) = 0x97u;
            R(0x09) = 0x9Bu;
            J(mm6_l_pick(m, r));
            R(0x05E8) = RD(0x9C1Bu + r->y);
            r->a = RD(0x9C1Eu + r->y);
            R(0x05FF) = r->a;
            wm_save(m, r, 0x9E5Bu);                   /* (JMP $9C2B) */
            J(wm_hop_start(m, r));
            pc = 0x9C31u;
            continue;
        case 0x9E67:
            pc = 0x9E4Bu;
            continue;
        /* ---- the Wily Capsule (type $F2, $399E89): hidden (the split's
         * picture), it shows at one of 16 places ($9F2B/$9F3B, not the last),
         * flashes (thread $17), fires ($9F4B: a homing one, $F3, and three
         * $F0), and fades (thread $18) ---- */
        case 0x9E89:
            J(mm6_l_init(m, r, 0x9E89u));
            r->x = x = R(0x8F);
            R(0x0E) = 0xC6u;
            R(0x0F) = 0xE1u;
            J(boss_parts(m, r));
            r->a = 1u;
            R(0x03BF) = 1u;
            J(bar_fill(m, r));
            r->a = 0u;
            R(0xFA) = 0u;
            r->a = 0xFFu;
            R(0x0615) = 0xFFu;
            --R(0x0477);
            r->a = 0xCCu;
            R(0x062C) = 0xCCu;
            r->a = 0x5Au;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9CDE (return $9EB6) */
            R(0x05B9) = 0x5Au;
            wm_save(m, r, 0x9EB6u);
            pc = 0x9CE4u;
            continue;
        case 0x9EB7:
            J(mm6_palette(m, 0xF5u, r->x, r->y));
            /* fall through */
        case 0x9EBC:
            r->a = (uint8_t)(R(0xDF) & 0x0Fu);
            if (r->a == R(0x0615)) { r->a = (uint8_t)((r->a + 2u) & 0x0Fu); }   /* (ADC #1 with the CMP's carry) */
            r->y = r->a;
            R(0x0615) = r->a;
            r->a = 0u;
            R(0x03BF) = 0u;
            R(0x048E) = RD(0x9F2Bu + r->y);
            r->a = RD(0x9F3Bu + r->y);
            R(0x04D3) = r->a;
            r->a = 1u;
            R(0xFA) = 1u;
            r->x = 0x17u;
            J(mm6_thread_create(m, 0x17u));
            r->y = RD(0xC632u + 0x17u);
            r->a = 0x14u;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $9CDE */
            R(0x05B9) = 0x14u;
            wm_save(m, r, 0x9EEBu);
            pc = 0x9CE4u;
            continue;
        case 0x9EEC:
            J(mm6_palette(m, 0xF4u, r->x, r->y));
            J(mm6_palette(m, 0xCCu, r->x, r->y));
            r->a = R(0x57);
            R(0x0477) = r->a;
            r->a = 0x37u;
            m->sp = (uint8_t)(m->sp - 2u);
            R(0x05B9) = 0x37u;
            wm_save(m, r, 0x9EFFu);
            pc = 0x9CE4u;
            continue;
        case 0x9F00:
            J(wm_fire(m, r));
            r->a = 0x3Cu;
            m->sp = (uint8_t)(m->sp - 2u);
            R(0x05B9) = 0x3Cu;
            wm_save(m, r, 0x9F07u);
            pc = 0x9CE4u;
            continue;
        case 0x9F08:
            --R(0x0477);
            r->x = 0x18u;
            J(mm6_thread_create(m, 0x18u));
            r->y = RD(0xC632u + 0x18u);
            r->a = 0x0Fu;
            m->sp = (uint8_t)(m->sp - 2u);
            R(0x05B9) = 0x0Fu;
            wm_save(m, r, 0x9F14u);
            pc = 0x9CE4u;
            continue;
        case 0x9F15:
            r->a = 1u;
            R(0x03BF) = 1u;
            r->a = 0u;
            R(0xFA) = 0u;
            r->a = 0x97u;
            R(0x04D3) = 0x97u;
            r->a = 0x2Du;
            m->sp = (uint8_t)(m->sp - 2u);
            R(0x05B9) = 0x2Du;
            wm_save(m, r, 0x9F27u);
            pc = 0x9CE4u;
            continue;
        case 0x9F28:
            pc = 0x9EBCu;
            continue;
        /* ---- $9CDE: A frames of $9D7E (the Capsule's place to the split, $EF60) ---- */
        case 0x9CE4:
            R(0x069D) = (uint8_t)(0x80u - R(0x048E));
            r->a = (uint8_t)(0x97u - R(0x04D3));
            R(0x069C) = r->a;
            YH(0x9CE4u, boss_hits(m, r, 0));
        case 0x9CE7:
            if (--R(0x05B9) != 0u) { pc = 0x9CE4u; continue; }
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);
            continue;
        /* ---- $9CCD: A frames of $9D93 ---- */
        case 0x9CD3:
            YH(0x9CD3u, wm_frame(m, r));
        case 0x9CD6:
            if (--R(0x05B9) != 0u) { pc = 0x9CD3u; continue; }
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);   /* $9D75 */
            continue;
        /* ---- $9BB3: a hop left, to $3A ---- */
        case 0x9BC3:
            r->a = R(0x048E);
            if (r->a < 0x3Au) {
                R(0x048E) = 0x3Au;
                r->a = 0x0Au;
                R(0x05B9) = 0x0Au;
                pc = 0x9BDFu;
                continue;
            }
            YH(0x9BCAu, wm_frame(m, r));
        case 0x9BCD:
            J(c = wm_hop(m, r));
            if (!c) { pc = 0x9BC3u; continue; }
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);
            continue;
        case 0x9BDF:
            YH(0x9BDFu, wm_frame(m, r));
        case 0x9BE2:
            if (--R(0x05B9) != 0u) { pc = 0x9BDFu; continue; }
            J(wm_hop_stop(m, r));
            pc = 0x9BC3u;
            continue;
        /* ---- $9C21: a hop right, to $CA ---- */
        case 0x9C31:
            r->a = R(0x048E);
            if (r->a >= 0xCAu) {
                R(0x048E) = 0xC9u;
                r->a = 0x0Au;
                R(0x05B9) = 0x0Au;
                pc = 0x9C4Du;
                continue;
            }
            YH(0x9C38u, wm_frame(m, r));
        case 0x9C3B:
            J(c = wm_hop(m, r));
            if (!c) { pc = 0x9C31u; continue; }
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);
            continue;
        case 0x9C4D:
            YH(0x9C4Du, wm_frame(m, r));
        case 0x9C50:
            if (--R(0x05B9) != 0u) { pc = 0x9C4Du; continue; }
            J(wm_hop_stop(m, r));
            pc = 0x9C31u;
            continue;
        /* ---- $9C9B: the quake ---- */
        case 0x9CA3:
            YH(0x9CA3u, wm_frame(m, r));
        case 0x9CA6:
            r->a = (uint8_t)(R(0xF3) & 7u);
            if (r->a == 0u) {
                --R(0xF9);
                if (++R(0x0672) != 0u) { goto quake_on; }
            }
            if ((r->a & 3u) == 0u) {                  /* $9CB3 */
                ++R(0xF9);
                --R(0x0672);
            }
        quake_on:
            if (--R(0x05B9) != 0u) { pc = 0x9CA3u; continue; }
            r->a = 0xBFu;
            R(0x0672) = 0xBFu;
            r->a = 0u;
            R(0xF9) = 0u;
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);
            continue;
        /* ---- $9D10: three shots ($F0) at Mega Man's angle, 2 apart ---- */
        case 0x9D26:
            r->y = 0xF0u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->a = (uint8_t)(R(0x05BB) & 0x0Fu);
                R(O_ANGLE + r->x) = r->a;
                R(0x05BB) = (uint8_t)(R(0x05BB) + 2u);
                r->y = 8u;
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            R(0x05E9) = r->x;
            r->a = 0x18u;
            R(0x05B9) = 0x18u;
            /* fall through */
        case 0x9D4A:
            YH(0x9D4Au, wm_frame(m, r));
        case 0x9D4D:
            if (--R(0x05B9) != 0u) { pc = 0x9D4Au; continue; }
            if (--R(0x05D2) != 0u) { pc = 0x9D26u; continue; }
            /* fall through */
        case 0x9D57:
            YH(0x9D57u, wm_frame(m, r));
        case 0x9D5A:
            r->x = R(0x05E9);
            if (R(O_TYPE + r->x) != 0u) { pc = 0x9D57u; continue; }
            pc = (uint16_t)(((R(0x0623) << 8) | R(0x063A)) + 1u);
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $F0 (bank $39 $9E07): its shot, by table 8 ---------------------------- */
static int wm_shot(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)x;
    for (;;) {
        switch (pc) {
        case 0x9E07:
            J(mm6_l_init(m, r, 0x9E07u));
            /* fall through */
        case 0x9E0A:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            YH(0x9E0Fu, mm6_y_e9d3(m, r));
        case 0x9E12:
            pc = 0x9E0Au;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $F3 (bank $3B $9090): the Capsule's homing shot -- 4 times,
 * 6 frames by table 8, then a step towards Mega Man ($ECFC), its fellows
 * in slots 12-15 turned as much; then straight on ------------------------------- */
static int wm_homing(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x9090:
            J(mm6_l_init(m, r, 0x9090u));
            r->a = 4u;
            R(O_T1 + x) = 4u;
            /* fall through */
        case 0x9098:
            r->a = 6u;
            R(O_T0 + x) = 6u;
            /* fall through */
        case 0x909D:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            YH(0x90A2u, mm6_y_e9d3(m, r));
        case 0x90A5:
            if (--R(O_T0 + x) != 0u) { pc = 0x909Du; continue; }
            R(0x07) = R(O_ANGLE + x);
            r->y = 0u;
            J(mm6_l_turn(m, r));
            r->a = (uint8_t)(R(O_ANGLE + x) - R(0x07));
            R(0x07) = r->a;
            for (r->x = 0x0Cu; r->x != 0x10u; ++r->x) {
                r->a = R(O_ANGLE + r->x);
                if (r->x == R(0x8F)) { continue; }
                r->a = (uint8_t)((r->a + R(0x07)) & 0x0Fu);
                R(O_ANGLE + r->x) = r->a;
            }
            r->x = x = R(0x8F);
            if (--R(O_T1 + x) != 0u) { pc = 0x9098u; continue; }
            /* fall through */
        case 0x90D7:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            YH(0x90DCu, mm6_y_e9d3(m, r));
        case 0x90DF:
            pc = 0x90D7u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Mr. X's fortress 3 ($51 = $0A): its boss (type $E8, bank $39
 * $95EB) -- a machine in the background (split 7 on its way down, then
 * $1A), its guns ($E9 at $976C, parts carried by $974C); by $977F's
 * order ($05F6) it fires ($EA, 3 bursts, $1E frames apart) or rolls
 * ($972C: to the side away from the edges, $9722's odds for the rest) === */

/* $39972C: Y (and A) the way: 0 at the right edge ($BC), 1 at the left
 * ($60), else by $971E's odds ($9720). */
static void x3_way(Mm6Machine *m, Mm6Regs *r)
{
    r->a = R(0x048E);
    if (r->a >= 0xBCu) { r->y = 0u; return; }
    if (r->a < 0x60u) { r->y = 1u; return; }
    R(0x08) = 0x1Eu;
    R(0x09) = 0x97u;
    J(mm6_l_pick(m, r));
    r->a = RD(0x9720u + r->y);
}

/* $39974C: the parts (slots 10-8) by angle A and speed table $0615; the
 * split's scroll after it. */
static void x3_roll(Mm6Machine *m, Mm6Regs *r)
{
    R(0x03D6) = r->a;
    for (r->x = 0x0Au; r->x != 7u; --r->x) {
        r->a = R(0x03D6);
        R(O_ANGLE + r->x) = r->a;
        r->y = R(0x0615);
        J(mm6_l_speed_move(m, r));
    }
    r->a = (uint8_t)(0xC0u - R(0x048E));
    R(0x069D) = r->a;
}

static int x3_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x95EB:
            J(mm6_l_init(m, r, 0x95EBu));
            R(0xF9) = 0xFEu;                          /* $399416: split 7 */
            R(0x0672) = 0xC1u;
            R(0x0677) = 7u;
            r->a = 1u;
            R(0xF4) = 1u;
            R(0x05DE) = 0x1Cu;
            r->x = x = R(0x8F);
            R(0x0E) = 0x6Cu;
            R(0x0F) = 0x97u;
            J(boss_parts(m, r));
            r->a = 1u;
            R(0x03BF) = 1u;
            J(mm6_draw_sprites(m, r));
            J(boss_fade_in(m, r, 0xBCu, 1u));
            r->x = 0x11u;
            J(mm6_thread_create(m, 0x11u));
            r->x = x = R(0x8F);
            r->a = 0x20u;
            R(0x03BF) = 0x20u;
            r->a = R(0xDF);
            R(O_T3 + x) = r->a;
            r->a = 8u;
            R(0x03D6) = 8u;
            do {                                      /* $9626: down into the room */
                r->x = 8u;
                r->y = 4u;
                J(mm6_l_speed_move(m, r));
                J(mm6_draw_sprites(m, r));
                J(mm6_hud(m, r));
                J(mm6_wait1(m));
                r->a = R(0x04D3);
            } while (r->a < 0x7Fu);
            r->x = 8u;
            r->y = 0x68u;
            J(mm6_l_anim(m, r));
            J(bar_fill(m, r));
            r->a = 0u;
            R(0x0678) = 0u;
            R(0x0679) = 0xFFu;
            R(0x0672) = 0xC1u;
            R(0x0677) = 0x1Au;
            r->a = 1u;
            R(0xF4) = 1u;
            /* fall through */
        case 0x965F:
            YH(0x965Fu, boss_hits(m, r, 0));
        case 0x9662: {
            uint16_t to;
            r->a = (uint8_t)(R(O_T3 + x) & 7u);
            ++R(O_T3 + x);
            r->y = RD(0x977Fu + r->a);
            R(0x08) = RD(0x967Cu + r->y);
            R(0x09) = RD(0x967Eu + r->y);
            to = (uint16_t)(R(0x08) | (R(0x09) << 8));
            if (to == 0x9680u) {
                r->a = (uint8_t)(R(0xF3) & 1u);
                R(O_T4 + x) = r->a;
                r->a = (uint8_t)(R(O_X + x) - R(0x0486));
                if (r->a < 0x30u) { r->a = 1u; R(O_T4 + x) = 1u; }
                r->a = 3u;
                R(O_T0 + x) = 3u;
                pc = 0x969Cu;
                continue;
            }
            J(x3_way(m, r));                          /* $96D7 */
            r->a = RD(0x9720u + r->y);
            r->x = x = R(0x8F);
            R(O_ANGLE + x) = r->a;
            J(mm6_random(m));
            R(0x08) = 0x22u;
            R(0x09) = 0x97u;
            J(mm6_l_pick(m, r));
            R(O_T4 + x) = RD(0x9729u + r->y);
            r->a = RD(0x9725u + r->y);
            R(O_T0 + x) = r->a;
            pc = 0x96FCu;
            continue;
        }
        case 0x969C:
            r->y = 0xEAu;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->a = R(0x0615);
                R(O_ANGLE + r->x) = r->a;
                r->y = 8u;
                r->a = 0x35u;
                J(mm6_l_place(m, r, 2));
            }
            r->a = 0x1Eu;
            R(0x05D0) = 0x1Eu;
            /* fall through */
        case 0x96B5:
            YH(0x96B5u, boss_hits(m, r, 0));
        case 0x96B8:
            if (--R(O_T1 + x) != 0u) { pc = 0x96B5u; continue; }
            if (--R(O_T0 + x) != 0u) { pc = 0x969Cu; continue; }
            J(x3_way(m, r));
            R(O_ANGLE + x) = RD(0x9720u + r->y);
            R(O_T4 + x) = 1u;
            r->a = 0x5Au;
            R(O_T0 + x) = 0x5Au;
            /* fall through */
        case 0x96FC:
            r->y = R(0x048E);
            r->a = R(O_ANGLE + x);
            if (r->a == 0x0Cu ? r->y < 0x60u : r->y >= 0xBCu) { pc = 0x965Fu; continue; }
            J(x3_roll(m, r));
            YH(0x9713u, boss_hits(m, r, 0));
        case 0x9716:
            if (--R(O_T0 + x) != 0u) { pc = 0x96FCu; continue; }
            pc = 0x965Fu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $EA (bank $3B $901F): its shot -- angle 0: $0C and straight by
 * table 7; else thrown up-left in an arc (falling by table 3), bouncing
 * where it lands ($DB6D, up again at $FC) ---------------------------------------- */
static int x3_shot(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    unsigned c;
    for (;;) {
        switch (pc) {
        case 0x901F:
            J(mm6_l_init(m, r, 0x901Fu));
            r->a = R(O_ANGLE + x);
            if (r->a == 0u) {
                r->a = 0x0Cu;
                R(O_ANGLE + x) = 0x0Cu;
                pc = 0x902Cu;
                continue;
            }
            r->a = 0u;
            R(O_T4 + x) = 0u;
            R(O_T5 + x) = 0u;
            R(O_T2 + x) = 0u;
            r->a = 0xFFu;
            R(O_T3 + x) = 0xFFu;
            pc = 0x9049u;
            continue;
        case 0x902C:
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            YH(0x9031u, mm6_y_ea6a(m, r));
        case 0x9034:
            pc = 0x902Cu;
            continue;
        case 0x9049:
            r->a = R(O_T2 + x);
            R(0xEB) = r->a;
            c = (unsigned)r->a + 0xFEu;
            R(O_T2 + x) = (uint8_t)c;
            r->a = R(O_T3 + x);
            R(0xED) = r->a;
            R(O_T3 + x) = (uint8_t)(r->a + 0xFFu + (c >> 8));
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            J(mm6_l_move(m, r));
            YH(0x9066u, mm6_y_ea6a(m, r));
        case 0x9069:
            r->a = 0u;
            R(0x00) = 0u;
            R(0x11) = 0u;
            r->a = 8u;
            R(0x01) = 8u;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a == 0u) { pc = 0x9049u; continue; }
            J(mm6_snap_up(m));
            r->a = 0u;
            R(O_T4 + x) = 0u;
            r->a = 0xFCu;
            R(O_T5 + x) = 0xFCu;
            pc = 0x9049u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Mr. X's fortress 4 ($51 = $0B): its boss (type $D3, bank $39
 * $98DF) -- Mr. X's machine in the background (split $16), swinging on
 * $9A04/$9A46 by $05F6 ($060D the way, the $14 on it turns it), its eye
 * (slot 9, $99DD by his angle to Mega Man), the hit box ($D1: hits passed
 * to it), every $87 frames a drop ($D4) ================================= */

/* $3999A2: the parts (slots 8-10) at the machine's place; $060C, $0491,
 * $04D6 after it. */
static void x4_parts(Mm6Machine *m, Mm6Regs *r)
{
    int8_t x;
    for (x = 2; x >= 0; --x) {
        R(0x048Eu + (unsigned)x) = (uint8_t)(0x80u - R(0x069D));
        R(0x04D3u + (unsigned)x) = (uint8_t)(RD(0x99DAu + (unsigned)x) - R(0x069C));
    }
    r->x = R(0x8F);
    R(0x060C) = (uint8_t)(0x80u - R(0x069C));
    R(0x0491) = (uint8_t)((R(0x048E) >> 1) + 0x40u);
    r->a = (uint8_t)((uint8_t)(R(0x04D3) - 0x30u) >> 1);
    R(0x04D6) = r->a;
}

static int x4_boss(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x98DF:
            J(mm6_l_init(m, r, 0x98DFu));
            R(O_T1 + x) = 0x9Du;
            R(O_T3 + x) = 0x20u;
            r->a = 1u;
            R(O_T4 + x) = 1u;
            R(0x0E) = 0xE5u;
            R(0x0F) = 0x99u;
            J(boss_parts(m, r));
            R(0x0672) = 0xAEu;
            R(0x0677) = 0x16u;
            r->a = 1u;
            R(0xF4) = 1u;
            J(boss_fade_in(m, r, 0xC9u, 1u));
            J(bar_fill(m, r));
            /* fall through */
        case 0x9912:
            r->a = 0x87u;
            R(0x05BA) = 0x87u;
            /* fall through */
        case 0x9917:
            r->a = R(0x0574);
            if (r->a == 0x14u) {
                r->a = (uint8_t)((R(0x0615) ^ 0xFFu) + 1u);
                R(0x0615) = r->a;
            }
            YH(0x9929u, boss_hits(m, r, 0));
        case 0x992C: {
            uint8_t y = R(O_T3 + x);
            unsigned c2;
            r->y = y;
            R(0x069D) = (uint8_t)(RD(0x9A04u + y) - 0x80u);
            R(0x069C) = (uint8_t)(0x78u - RD(0x9A46u + y));
            c2 = (unsigned)R(O_T3 + x) + R(O_T4 + x);
            r->a = (uint8_t)c2;
            if (r->a & 0x80u) {
                R(O_T4 + x) = 1u;
                r->a = 0u;
            } else if (r->a == 0x42u) {
                R(O_T4 + x) = 0xFFu;
                r->a = 0x41u;
            }
            R(O_T3 + x) = r->a;
            J(x4_parts(m, r));
            r->y = 0u;
            J(mm6_l_aim(m, r));
            r->y = (uint8_t)(R(0x11) >> 1);
            r->a = RD(0x99DDu + r->y);
            if (r->a != R(O_T0 + x)) {
                r->y = r->a;
                r->x = 9u;
                J(mm6_l_anim(m, r));
            }
            if (--R(0x05BA) != 0u) { pc = 0x9917u; continue; }
            r->y = 0xD4u;                             /* $9988: a drop at +3 */
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->a = 8u;
                R(O_ANGLE + r->x) = 8u;
                r->y = 8u;
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            pc = 0x9912u;
            continue;
        }
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- types $D2 (bank $39 $8000: still) / $D1 ($8006: energy $7F, its
 * hits passed to slot 8, $0574) ------------------------------------------------ */
static int x4_part(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8000:
        case 0x8003:
            YIELD(0x8000u);
        case 0x8006:
            r->a = 0x7Fu;
            R(O_HP + x) = 0x7Fu;
            /* fall through */
        case 0x800B:
            YIELD(0x800Bu);
        case 0x800E:
            r->a = R(O_HIT + x);
            if (r->a != 0u) {
                R(0x0574) = r->a;
                r->a = 0u;
                R(O_HIT + x) = 0u;
            }
            pc = 0x800Bu;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ==== Yamato Man's stage's other way, screen $0E ($398755 puts it in
 * slot 8): the big one (type $D0, bank $39 $8024), with the castle bosses'
 * shared code -- its parts ($39813F: slot 8 and the $D1/$D2 of $3980ED),
 * the fade in ($398110, palette $5A), its hits ($3FEF5B); $1E frames, then
 * by the random number ($DF bit 0: $8061/$8063) a pair of bombs ($D9 into
 * slots $0F/$0E, their angles his to Mega Man +1/-1, waited out) or a shot
 * ($D8 into slot $0F, waited out) =========================================== */
static int big_d0(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8024:
            J(mm6_l_init(m, r, 0x8024u));
            r->x = x = R(0x8F);
            R(0x0E) = 0xEDu;
            R(0x0F) = 0x80u;
            J(boss_parts(m, r));
            J(boss_fade_in(m, r, 0x5Au, 0u));
            /* fall through */
        case 0x8039:
            r->x = x = R(0x8F);
            R(O_T0 + x) = 0x1Eu;
            /* fall through */
        case 0x8040:
            YH(0x8040u, boss_hits(m, r, 1));
        case 0x8043:
            r->x = x;
            if (--R(O_T0 + x) != 0u) { pc = 0x8040u; continue; }
            r->x = 9u;
            r->y = 0x7Au;
            J(mm6_l_anim(m, r));
            r->y = (uint8_t)(R(0xDF) & 1u);           /* JMP ($0008) by $8061/$8063 */
            R(0x08) = RD(0x8061u + r->y);
            R(0x09) = RD(0x8063u + r->y);
            r->a = R(0x09);
            pc = (uint16_t)(R(0x08) | (R(0x09) << 8));
            continue;
        case 0x8065:                                  /* the bombs */
            r->x = x = 8u;
            r->y = 0x79u;
            J(mm6_l_anim(m, r));
            R(O_T0 + x) = 0x12u;
            /* fall through */
        case 0x8071:
            YH(0x8071u, boss_hits(m, r, 1));
        case 0x8074:
            r->x = x;
            if (--R(O_T0 + x) != 0u) { pc = 0x8071u; continue; }
            R(O_T0 + x) = 0x18u;
            r->y = 0u;
            J(mm6_l_aim(m, r));
            R(O_ANGLE + x) = R(0x11);
            r->x = 0x0Fu;
            r->y = 0xD9u;
            mm6_l_spawn_far(m, r, 0x808Cu);
            r->a = 0x2Eu;
            r->y = R(0x8F);
            J(mm6_l_place(m, r, 2));
            r->y = (uint8_t)(R(0x03D6) + 1u);
            R(0x03DD) = r->y;
            r->x = 0x0Eu;
            r->y = 0xD9u;
            mm6_l_spawn_far(m, r, 0x80A2u);
            r->a = 0x2Eu;
            r->y = R(0x8F);
            J(mm6_l_place(m, r, 2));
            r->y = (uint8_t)(R(0x03D6) - 1u);
            R(0x03DC) = r->y;
            /* fall through */
        case 0x80B4:
            YH(0x80B4u, boss_hits(m, r, 1));
        case 0x80B7:
            r->x = x;
            if (--R(O_T0 + x) == 0u) {
                r->y = 0x78u;
                J(mm6_l_anim(m, r));
            }
            r->a = (uint8_t)(R(0x03AF) | R(0x03AF));  /* (LDA $03AF, ORA $03AF: slot $0F's) */
            if (r->a != 0u) { pc = 0x80B4u; continue; }
            pc = 0x8039u;
            continue;
        case 0x80CC:                                  /* the shot */
            r->y = 0x7Bu;
            r->x = 9u;
            J(mm6_l_anim(m, r));
            r->x = 0x0Fu;
            r->y = 0xD8u;
            mm6_l_spawn_far(m, r, 0x80D7u);
            r->a = 0x2Du;
            r->y = R(0x8F);
            J(mm6_l_place(m, r, 2));
            /* fall through */
        case 0x80E2:
            YH(0x80E2u, boss_hits(m, r, 1));
        case 0x80E5:
            r->a = R(0x03AF);
            if (r->a != 0u) { pc = 0x80E2u; continue; }
            pc = 0x8039u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $D8 (bank $39 $8189): the big one's shot -- on at angle $0C by
 * table 7 ($E60E), hit as any ($E9D3) -------------------------------------------- */
static int shot_d8(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x8189:
            J(mm6_l_init(m, r, 0x8189u));
            r->a = 0x0Cu;
            R(O_ANGLE + x) = 0x0Cu;
            /* fall through */
        case 0x8191:
            r->x = x;
            r->y = 7u;
            J(mm6_l_speed_move(m, r));
            YH(0x8196u, mm6_y_e9d3(m, r));
        case 0x8199:
            pc = 0x8191u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $D9 (bank $39 $81A2): the big one's bomb -- thrown up ($0624.$060D
 * = -$0480) and across to Mega Man's X ($0486: the difference negated, 4
 * times, halved from slot $0E, into $05B1.$05C8), down by table 3 ($EE9A)
 * till the probe meets ground: there the blast ($25, far $41) in its slot;
 * hit by $14 ($398224) a $DA in slot 6 at +3 and gone ------------------------------ */
static int bomb_d9(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x81A2: {
            uint8_t a, c, t0, t1;
            unsigned s;
            J(mm6_l_init(m, r, 0x81A2u));
            R(O_ANGLE + x) = 8u;
            R(O_T5 + x) = 0xFBu;
            R(O_T4 + x) = 0x80u;
            R(O_T0 + x) = 0u;
            c = (uint8_t)(R(0x0486) >= R(O_X + x));   /* SEC, SBC: the carry into the ADC */
            a = (uint8_t)((uint8_t)(R(0x0486) - R(O_X + x)) ^ 0xFFu);
            s = (unsigned)a + 1u + c;
            a = (uint8_t)s;
            r->y = R(0x8F);
            if (r->y == 0x0Eu) { a >>= 1; }           /* (CPY #$0E, LSR) */
            t1 = a;
            t0 = R(O_T0 + x);
            t0 = (uint8_t)((t0 << 1) | (t1 >> 7));    /* ASL $05C8, ROL $05B1, twice */
            t1 = (uint8_t)(t1 << 1);
            t0 = (uint8_t)((t0 << 1) | (t1 >> 7));
            t1 = (uint8_t)(t1 << 1);
            t0 ^= 0xFFu;
            t1 = (uint8_t)((t1 ^ 0xFFu) + 1u);
            if (t1 == 0u) { ++t0; }
            R(O_T0 + x) = t0;
            R(O_T1 + x) = t1;
            r->a = t1;
        }
            /* fall through */
        case 0x81F2:                                  /* JSR $398224 */
            r->x = x;
            r->a = R(O_HIT + x);
            if (r->a == 0u || r->a != 0x14u) { YIELD(0x81F2u); }   /* (its JMP $E468) */
            r->x = 6u;
            r->y = 0xDAu;
            mm6_l_spawn_far(m, r, 0x8231u);
            r->a = 3u;
            r->y = R(0x8F);
            J(mm6_l_place(m, r, 2));
            DELETE();
        case 0x81F5:
            r->x = x;
            R(0xED) = R(O_T0 + x);
            R(0xEB) = R(O_T1 + x);
            r->y = 3u;
            J(mm6_l_accel_y(m, r));
            r->x = R(0x8F);                           /* $E4D1 */
            mm6_l_move(m, r);
            R(0x11) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            J(mm6_l_probe(m, r));
            if (R(0x11) == 0u) { pc = 0x81F2u; continue; }
            r->y = 0x25u;
            mm6_l_spawn_far(m, r, 0x8218u);
            r->a = 0x42u;
            R(0x05DFu + r->x) = 0x42u;
            DONE(0x42u);                              /* JMP $E477 */
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- type $D4 (bank $3B $8FCE): its drop -- falling (angle 8) till the
 * probe $0A below finds ground, then a spark ($D4, angle 4, at +3) and on
 * sideways ($0C) till off the screen ------------------------------------------- */
static int x4_drop(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int c;
    for (;;) {
        switch (pc) {
        case 0x8FCE:
            J(mm6_l_init(m, r, 0x8FCEu));
            r->a = R(O_ANGLE + x);
            if (r->a != 8u) { pc = 0x9009u; continue; }
            /* fall through */
        case 0x8FD8:
            YIELD(0x8FD8u);
        case 0x8FDB:
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            r->a = 0u;
            R(0x11) = 0u;
            R(0x00) = 0u;
            r->a = 0x0Au;
            R(0x01) = 0x0Au;
            J(mm6_l_probe(m, r));
            r->a = R(0x11);
            if (r->a == 0u) { pc = 0x8FD8u; continue; }
            r->a = 0x0Cu;
            R(O_ANGLE + x) = 0x0Cu;
            r->y = 0xD4u;
            J(c = mm6_l_new(m, r));
            if (!c) {
                r->a = 4u;
                R(O_ANGLE + r->x) = 4u;
                r->y = R(0x8F);
                r->a = 3u;
                J(mm6_l_place(m, r, 2));
            }
            /* fall through */
        case 0x9009:
            YIELD(0x9009u);
        case 0x900C:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            if (mm6_l_offscreen(m, r)) { DELETE(); }
            pc = 0x9009u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

/* ---- the castles' boss rooms (their screen routines: JSR $3FFA03, the
 * room's start -- mm6_boss.c's -- then back here) ------------------------------- */

/* $399210: the remains ($7F: $0682 and its $05C8 = A) at the boss less
 * $10: X, $05C7. */
static void wm_remains(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    r->y = 0x7Fu;
    J(mm6_l_new(m, r));
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLA */
    r->a = a;
    R(0x0682) = a;
    R(O_T1 + r->x) = a;
    R(O_X + r->x) = (uint8_t)(R(0x048E) - 0x10u);
    R(O_Y + r->x) = R(0x04D3);
    R(0x05C7) = r->x;
}

/* $39919A: Mega Man's flags by A ($91A2: facing). */
static void x_face(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    r->y = a;
    r->a = RD(0x91A2u + a);
    R(0x03B7) = r->a;
}

/* $3991A5: thread 1 stopped, his palette ($AE), standing ($E0FD). */
static void x_stand(Mm6Machine *m, Mm6Regs *r)
{
    r->y = 1u;
    mm6_thread_kill(m, 1u);
    J(mm6_palette(m, R(0xAE), r->x, r->y));
    r->a = 0u;
    R(0x98) = 0u;
    mm6_player_state(m, 0u, r);                       /* (JMP $E0FD) */
}

/* $3991D8: Mega Man walked ($E0FD 2, $91B6 each frame) to X = A, then
 * standing ($91A5). */
static void x_walk(Mm6Machine *m, Mm6Regs *r, uint8_t a)
{
    int right;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    J(mm6_player_state(m, 2u, r));
    m->sp = (uint8_t)(m->sp + 1u);
    R(0x07) = a;
    right = a >= R(0x0486);
    R(0x03CE) = right ? 1u : 2u;
    do {
        uint8_t y = R(0x03CE);                        /* $3991B6 */
        m->sp = (uint8_t)(m->sp - 2u);
        R(0x03B7) = RD(0x91A2u + y);
        R(0xED) = RD(0x91D2u + y);
        R(0xEB) = RD(0x91D5u + y);
        r->x = 0u;
        R(0xEE) = 0u;
        R(0xEC) = 0u;
        mm6_move(m, 0u);                              /* (JMP $E4D3) */
        m->sp = (uint8_t)(m->sp + 2u);
        J(e_show(m, r));
    } while (right ? R(0x07) >= R(0x0486) : R(0x07) < R(0x0486));
    x_stand(m, r);                                    /* (JMP $3991A5) */
}

/* $398DEE: a second and a half, the text $6F typed out. */
static void x_text6f(Mm6Machine *m, Mm6Regs *r)
{
    J(mm6_wait(m, 0x5Au));
    r->a = 0u;
    R(0x069F) = 0u;
    r->a = 0x6Fu;
    mm6_far(m, 0x8DFAu, r);
    r->a = 1u;
    R(0x069F) = 1u;
}

int mm6_castle_boss_room(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.x = x;
    r.y = 0u;
    r.a = 0u;
    switch (pc) {
    case 0x8FE7:                                      /* Mr. X 1: the boss ($B7) into slot 8 */
        r.y = 0xB7u;
        r.x = 8u;
        mm6_far(m, 0x8FEBu, &r);
        return mm6_boss_room(m, x, 0xF95Au, next, aout);
    case 0x8FF8:                                      /* Wily 4: the Wily Machine ($EF) into slot 8 */
        r.x = 8u;
        r.y = 0xEFu;
        mm6_far(m, 0x8FFCu, &r);
        /* fall through */
    case 0x9000:
        *next = 0x9003u;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x9003:
        if (R(0x03A8) != 0u) { *next = 0x9003u; *aout = 0x90u; return MM6_OBJ_YIELD; }
        J(mm6_palette(m, 0xCCu, r.x, r.y));
        r.a = 0u;
        R(0x0679) = 0u;
        R(0x05E7) = 0u;
        R(0x03A8) = 0u;
        R(0x03AC) = 0u;
        R(0x03AD) = 0u;
        R(0x03AE) = 0u;
        J(wm_remains(m, &r, 0x8Bu));
        r.a = 0u;
        R(O_T0 + r.x) = 0u;
        /* fall through */
    case 0x902B:
        *next = 0x902Eu;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x902E:
        r.x = R(0x05C7);
        if (R(O_TYPE + r.x) != 0u) { *next = 0x902Eu; *aout = 0x90u; return MM6_OBJ_YIELD; }
        r.a = 0x8Cu;
        R(0x0682) = 0x8Cu;
        mm6_far(m, 0x903Bu, &r);                      /* its second form drawn (text $8C) */
        r.x = 8u;
        r.y = 0xF1u;
        mm6_far(m, 0x9043u, &r);
        /* fall through */
    case 0x9047:
        *next = 0x904Au;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x904A:
        if (R(0x03A8) != 0u) { *next = 0x904Au; *aout = 0x90u; return MM6_OBJ_YIELD; }
        r.a = 0u;
        R(0x0679) = 0u;
        R(0x05E7) = 0u;
        J(wm_remains(m, &r, 0x8Cu));
        r.a = 7u;
        R(O_T0 + r.x) = 7u;
        /* fall through */
    case 0x9061:
        *next = 0x9064u;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x9064:
        r.x = R(0x05C7);
        if (R(O_TYPE + r.x) != 0u) { *next = 0x9064u; *aout = 0x90u; return MM6_OBJ_YIELD; }
        r.a = 0x8Du;
        R(0x0682) = 0x8Du;
        mm6_far(m, 0x9071u, &r);                      /* the Capsule's room (text $8D) */
        r.x = 8u;
        r.y = 0xF2u;
        mm6_far(m, 0x9079u, &r);
        /* fall through */
    case 0x907D:
        *next = 0x9080u;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x9080:
        if (R(0x03A8) != 0u) { *next = 0x9080u; *aout = 0x90u; return MM6_OBJ_YIELD; }
        J(mm6_free_slots(m));                         /* the Capsule beaten: its wreck ($E9, $73) */
        r.y = 0xE9u;
        r.x = 8u;
        mm6_far(m, 0x908Cu, &r);
        r.y = 0x73u;
        J(mm6_anim_set(m, r.x, 0x73u));
        r.a = 0u;
        R(0x0679) = 0u;
        R(0x05E7) = 0u;
        R(0x049C) = R(0x048E);
        R(0x04E1) = R(0x04D3);
        J(wm_remains(m, &r, 0u));
        r.a = 0u;
        R(O_T0 + r.x) = 0u;
        /* fall through */
    case 0x90B3:
        R(0x99) = 0u;                                 /* $D430 with 0 */
        R(0x40) &= 0x40u;
        R(0x42) = 0u;
        R(0x9A) = 0u;
        *next = 0x90BBu;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x90BB:
        r.x = R(0x05C7);
        if (R(O_TYPE + r.x) != 0u || (R(0x03E5) & 0x80u)) { pc = 0x90B3u; return mm6_castle_boss_room(m, x, pc, next, aout); }
        J(mm6_palette(m, 0xD0u, r.x, r.y));
        {
            int direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0x72u, r.x));
            if (direct) { r.y = 0x10u; }
        }
        /* fall through */
    case 0x90D2:
        R(0x99) = 0u;
        R(0x40) &= 0x40u;
        R(0x42) = 0u;
        R(0x9A) = 0u;
        *next = 0x90DAu;
        *aout = 0x90u;
        return MM6_OBJ_YIELD;
    case 0x90DA: {
        uint8_t y;
        if (R(0x05B1) != 0u) { pc = 0x90D2u; return mm6_castle_boss_room(m, x, pc, next, aout); }
        m->sp = (uint8_t)(m->sp - 2u);                /* JSR $3991A5 */
        r.y = 1u;
        mm6_thread_kill(m, 1u);
        J(mm6_palette(m, R(0xAE), r.x, r.y));
        r.a = 0u;
        R(0x98) = 0u;
        mm6_player_state(m, 0u, &r);                  /* (JMP $E0FD) */
        m->sp = (uint8_t)(m->sp + 2u);
        J(mm6_free_slots(m));
        r.x = 8u;
        r.y = 0xD6u;
        mm6_far(m, 0x90E9u, &r);                      /* Dr. Wily (type $D6) into slot 8 */
        J(mm6_l_face(m, &r));
        r.a = (uint8_t)((R(O_FLAGS + r.x) & 0x40u) ^ 0x40u);
        R(0x03B7) = r.a;
        y = (uint8_t)(r.a != 0u);
        r.y = y;
        R(O_T3 + r.x) = RD(0x9198u + y);
        r.y = 0xBDu;
        J(mm6_anim_set(m, r.x, 0xBDu));
        r.a = 0u;
        R(O_T4 + r.x) = 0u;
        R(O_T5 + r.x) = 0xFCu;
        do {                                          /* $9115: he falls, hopping, to the floor */
            J(mm6_draw_sprites(m, &r));
            J(mm6_wait1(m));
            r.x = 8u;
            r.y = 3u;
            J(mm6_l_accel_y(m, &r));
            R(0xED) = R(O_T3 + 8u);
            R(0xEB) = 0u;
            mm6_move(m, 8u);
            r.a = R(0x048E);
            if (r.a < 0x20u) { r.a = 0x20u; }
            if (r.a >= 0xE0u) { r.a = 0xE0u; }
            R(0x048E) = r.a;
            r.a = R(0x04D3);
            if (r.a < 8u) { r.a = 8u; R(0x04D3) = 8u; }
        } while (r.a < 0xB4u);
        R(0xDC) = 0x17u;
        R(0x04D3) = 0xB4u;
        R(0x05B9) = 0x40u;
        r.y = 0xBEu;
        r.x = 8u;
        J(mm6_anim_set(m, 8u, 0xBEu));
        do {
            J(mm6_draw_sprites(m, &r));
            J(mm6_wait1(m));
        } while (--R(0x05B9) != 0u);
        r.y = 0xBFu;
        r.x = 8u;
        J(mm6_anim_set(m, 8u, 0xBFu));
        R(0x05B9) = 0xF0u;
        do {
            J(mm6_draw_sprites(m, &r));
            J(mm6_wait1(m));
        } while (--R(0x05B9) != 0u);
        mm6_ending(m, &r);                            /* $399187: faded out, $F4 = 0, JMP $D1F3 */
        return MM6_OBJ_DELETE;
    }
    case 0x8C1F:                                      /* Mr. X 4: his machine ($D3) into slot 8 */
        r.x = 8u;
        r.y = 0xD3u;
        mm6_far(m, 0x8C23u, &r);
        /* fall through */
    case 0x8C27:
        *next = 0x8C2Au;
        *aout = 0x8Cu;
        return MM6_OBJ_YIELD;
    case 0x8C2A:
        if (R(0x03A8) != 0u) { *next = 0x8C2Au; *aout = 0x8Cu; return MM6_OBJ_YIELD; }
        R(0x03AA) = 0xD2u;                            /* Mr. X (slot 10) */
        r.y = 0xA0u;
        r.x = 0x0Au;
        J(mm6_anim_set(m, 0x0Au, 0xA0u));
        r.y = 0x7Fu;
        J(mm6_l_new(m, &r));
        R(O_T0 + r.x) = 7u;
        R(O_T1 + r.x) = 0x1Eu;
        R(O_X + r.x) = (uint8_t)(R(0x048E) - 0x10u);
        R(O_Y + r.x) = R(0x060C);
        R(0x05C7) = r.x;
        /* fall through */
    case 0x8C5A:
        *next = 0x8C5Du;
        *aout = 0x8Cu;
        return MM6_OBJ_YIELD;
    case 0x8C5D:
        r.x = R(0x05C7);
        R(0x40) = 0u;
        R(0x99) = 0u;                                 /* $D430 with 0 */
        R(0x42) = 0u;
        R(0x9A) = 0u;
        if (R(O_TYPE + r.x) != 0u) { *next = 0x8C5Du; *aout = 0x8Cu; return MM6_OBJ_YIELD; }
        r.a = 0u;
        R(0x069D) = 0u;
        R(0x069C) = 0u;
        R(0x0682) = 0u;
        J(mm6_free_slots(m));
        R(0x03AA) = 0xD2u;
        {
            int direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0xD2u, r.x));
            if (direct) { r.y = 0x10u; }
        }
        J(mm6_palette(m, 0xE7u, r.x, r.y));
        /* fall through */
    case 0x8C89:                                      /* Mr. X flies to ($D4, $70) */
        R(0x08) = 0xD4u;
        R(0x09) = R(0x57);
        R(0x0A) = 0x70u;
        r.x = 0x0Au;
        J(mm6_l_aim_at(m, &r));
        R(O_ANGLE + 0x0Au) = R(0x11);
        r.y = 4u;
        J(mm6_l_speed_move(m, &r));
        /* fall through */
    case 0x8CA4:
        R(0x40) = 0u;
        R(0x99) = 0u;
        R(0x42) = 0u;
        R(0x9A) = 0u;
        *next = 0x8CAEu;
        *aout = 0x8Cu;
        return MM6_OBJ_YIELD;
    case 0x8CAE: {
        int k;
        if (R(0x0490) < 0xD0u) { pc = 0x8C89u; return mm6_castle_boss_room(m, x, pc, next, aout); }
        if (R(0x03E5) & 0x80u) { pc = 0x8CA4u; return mm6_castle_boss_room(m, x, pc, next, aout); }
        r.y = 0xA1u;                                  /* his talk: Mega Man to the middle, the texts */
        r.x = 0x0Au;
        J(mm6_anim_set(m, 0x0Au, 0xA1u));
        J(x_stand(m, &r));
        J(x_walk(m, &r, 0x80u));
        J(x_face(m, &r, 1u));
        J(e_show(m, &r));
        J(mm6_wait(m, 0x3Cu));
        R(0x069F) = 1u;
        r.a = 0x6Cu;
        mm6_far(m, 0x8CDBu, &r);
        J(x_text6f(m, &r));
        r.a = 0x6Du;
        mm6_far(m, 0x8CE4u, &r);
        J(x_text6f(m, &r));
        r.y = 0xA2u;
        r.x = 0x0Au;
        J(mm6_anim_set(m, 0x0Au, 0xA2u));
        for (r.x = 0x48u; r.x != 0u; --r.x) { J(e_show(m, &r)); }
        r.y = 0xA4u;
        r.x = 0x0Au;
        J(mm6_anim_set(m, 0x0Au, 0xA4u));
        J(mm6_player_state(m, 7u, &r));               /* ($E0FD 7) Mega Man hops back, three times */
        r.x = 0u;
        R(O_T3) = 3u;
        do {
            R(O_T4) = 0u;
            R(O_T5) = 0xFEu;
            R(O_ANGLE) = 0x0Cu;
            do {
                R(0xED) = 0xFEu;
                R(0xEB) = 0u;
                r.y = 5u;
                r.x = 0u;
                J(mm6_l_accel_y(m, &r));
                mm6_move(m, 0u);
                J(e_show(m, &r));
                r.x = 0u;
            } while (R(0x04CB) < 0xB4u);
        } while (--R(O_T3) != 0u);
        J(x_stand(m, &r));
        r.x = 0x0Au;
        R(O_ANGLE + 0x0Au) = 4u;
        do {                                          /* Mr. X off to the left */
            r.x = 0x0Au;
            r.y = 4u;
            J(mm6_l_speed_move(m, &r));
            J(e_show(m, &r));
        } while (R(0x0490) >= 4u);
        R(0x03C1) = 1u;
        J(x_walk(m, &r, 0x88u));
        R(0xDC) = 0x63u;
        J(mm6_palette(m, 0xBEu, r.x, r.y));
        r.y = 0xBCu;
        r.x = 0x0Au;
        J(mm6_anim_set(m, 0x0Au, 0xBCu));
        R(0x04D5) = 0x30u;
        r.a = 0u;
        R(0x0490) = 0u;
        R(0x05D2) = 0u;
        for (;;) {                                    /* $8D79: Dr. Wily's saucer along $8E04 */
            r.y = R(0x05D2);
            r.a = RD(0x8E04u + r.y);
            if (r.a == 0u) { break; }
            R(0x05E9) = r.a;
            ++r.y;
            R(0x03D8) = RD(0x8E04u + r.y);
            ++r.y;
            R(0x05D2) = r.y;
            do {
                r.x = 0x0Au;
                r.y = 0u;
                J(mm6_l_speed_move(m, &r));
                J(e_show(m, &r));
                k = R(0x0490) >= R(0x0486) ? 1 : 2;
                r.y = R(0x0490);
                J(x_face(m, &r, (uint8_t)k));
            } while (--R(0x05E9) != 0u);
        }
        R(0xDC) = 0xF0u;
        J(mm6_fade_out(m));
        mm6_far(m, 0x8DB6u, &r);                      /* the objects' lists (far $42) */
        J(mm6_palette(m, 0xE4u, r.x, r.y));
        J(mm6_palette(m, 0xE7u, r.x, r.y));
        r.a = 0u;
        R(0x03A0) = 0u;
        J(mm6_draw_sprites(m, &r));
        {
            Mm6Regs r2 = r;
            r2.a = R(0xFD);
            J(mm6_nt_clear(m));
            r = r2;
            r.x = 0u;
            r.y = 0u;
        }
        J(mm6_fade_in(m));
        r.a = 0x6Eu;
        mm6_far(m, 0x8DD4u, &r);
        J(mm6_wait(m, 0x5Au));
        r.a = 0u;
        R(0x069F) = 0u;
        r.a = 1u;
        R(0xF0) = 1u;
        *aout = 0xFFu;
        return MM6_OBJ_DELETE;                        /* (JMP $E456) */
    }
    case 0x8B27:                                      /* the boss ($E0) into slot 8; $7F at $90, 3 */
    case 0x8BC8:                                      /* ($E5) */
    case 0x8BD9:                                      /* ($E8; $7F with 7) */
        r.x = 8u;
        r.y = pc == 0x8B27u ? 0xE0u : pc == 0x8BC8u ? 0xE5u : 0xE8u;
        mm6_far(m, (uint16_t)(pc + 4u), &r);
        r.a = pc == 0x8BD9u ? 7u : 3u;
        R(0x05F5) = r.a;                              /* $8B31 */
        R(0x060C) = 0x90u;
        /* fall through */
    case 0x8B39:                                      /* his defeat waited for */
        *next = 0x8B3Cu;
        *aout = 0x8Bu;
        return MM6_OBJ_YIELD;
    case 0x8B3C:
        if (R(0x03A8) != 0u) { *next = 0x8B3Cu; *aout = 0x8Bu; return MM6_OBJ_YIELD; }
        r.y = 0x7Fu;
        J(mm6_l_new(m, &r));
        R(O_T0 + r.x) = R(0x05F5);
        R(O_T1 + r.x) = R(0x05DE);
        R(O_Y + r.x) = R(0x060C);
        goto b58;
    case 0x8BF1:                                      /* Mr. X 2: the boss ($EB) into slot 8 */
        r.x = 8u;
        r.y = 0xEBu;
        mm6_far(m, 0x8BF5u, &r);
        /* fall through */
    case 0x8BF9:
        *next = 0x8BFCu;
        *aout = 0x8Bu;
        return MM6_OBJ_YIELD;
    case 0x8BFC:
        if (R(0x03A8) != 0u) { *next = 0x8BFCu; *aout = 0x8Bu; return MM6_OBJ_YIELD; }
        r.y = 0x7Fu;
        J(mm6_l_new(m, &r));
        R(O_T0 + r.x) = 3u;
        R(O_T1 + r.x) = 0x8Eu;
        R(O_Y + r.x) = R(0x04D3);
    b58:                                              /* $8B58: at his X less $10; its end waited for */
        R(O_X + r.x) = (uint8_t)(R(0x048E) - 0x10u);
        R(0x05C7) = r.x;
        /* fall through */
    case 0x8B64:
        *next = 0x8B67u;
        *aout = 0x8Bu;
        return MM6_OBJ_YIELD;
    case 0x8B67:
        r.x = R(0x05C7);
        if (R(O_TYPE + r.x) != 0u) { *next = 0x8B67u; *aout = 0x8Bu; return MM6_OBJ_YIELD; }
        R(0x069D) = 0u;
        R(0x069C) = 0u;
        R(0xFA) = 0u;
        return mm6_boss_room(m, x, 0xF95Au, next, aout);
    default:
        mm6_fault(m, 0x390000u | pc);
        return MM6_OBJ_DELETE;
    }
}

/* A castle's boss room's screen routine at `a`: its JSR $FA03 (the return
 * kept in $05B1/$05C8), then the room's start (mm6_boss.c). */
static int boss_room_start(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    uint8_t x = R(0x8F), aout;
    int k;
    R(O_T0 + x) = (uint8_t)(a + 2u);
    R(O_T1 + x) = (uint8_t)((a + 2u) >> 8);
    k = mm6_boss_room(m, x, 0xFA0Bu, next, &aout);
    (void)r;
    return k == MM6_OBJ_YIELD ? 1 : k == MM6_OBJ_DELETE ? 2 : 0;
}

const Mm6CodeAt mm6_castle_code[] = {
    { 0x30, 0x9F9F, 0x9FCF, weight },
    { 0x29, 0x8B59, 0x8C60, scale_pan },
    { 0x29, 0x8C7F, 0x8CBE, shuttle },
    { 0x30, 0x9B42, 0x9B93, piece },
    { 0x30, 0x9739, 0x97B0, nest },
    { 0x30, 0x97B7, 0x9820, dropper },
    { 0x30, 0x9827, 0x986B, dropper },
    { 0x29, 0x8D95, 0x8DB4, button_box },
    { 0x29, 0x8CC5, 0x8D8A, button },
    { 0x29, 0x9E12, 0x9E88, push_block },
    { 0x3B, 0x82DC, 0x8345, belt_switch },
    { 0x3B, 0x9A1A, 0x9A3E, marker },
    { 0x31, 0x9F2A, 0x9FA7, beam },
    { 0x3B, 0x81D1, 0x825F, mx1_boss },
    { 0x3B, 0x8006, 0x81BA, mx1_half },
    { 0x31, 0x9D7D, 0x9DA9, mx1_box },
    { 0x31, 0x9D53, 0x9D76, mx1_bomb },
    { 0x39, 0x978D, 0x9831, mx2_boss },
    { 0x39, 0x9861, 0x98AF, mx2_spray },
    { 0x3B, 0x8E85, 0x8F04, mx2_drop },
    { 0x3B, 0x8DAF, 0x8DE1, mx2_half },
    { 0x39, 0x92B6, 0x9367, w1_boss },
    { 0x39, 0x9288, 0x92AF, w1_part },
    { 0x39, 0x936E, 0x93ED, w1_block },
    { 0x3B, 0x8F15, 0x8F73, w1_drop },
    { 0x39, 0x942F, 0x9529, w2_boss },
    { 0x39, 0x954A, 0x95CB, w2_part },
    { 0x3B, 0x8F90, 0x8FC7, w2_bomb },
    { 0x39, 0x9AFE, 0x9B71, wm_boss },
    { 0x39, 0x9BB3, 0x9BEC, wm_boss },
    { 0x39, 0x9C21, 0x9C5A, wm_boss },
    { 0x39, 0x9C9B, 0x9CDD, wm_boss },
    { 0x39, 0x9D10, 0x9D64, wm_boss },
    { 0x39, 0x9E07, 0x9E14, wm_shot },
    { 0x39, 0x9E1B, 0x9E69, wm_boss },
    { 0x39, 0x9E89, 0x9F2A, wm_boss },
    { 0x39, 0x9CDE, 0x9CEE, wm_boss },
    { 0x3B, 0x9090, 0x90E1, wm_homing },
    { 0x39, 0x95EB, 0x971D, x3_boss },
    { 0x3B, 0x901F, 0x9089, x3_shot },
    { 0x39, 0x98DF, 0x99A1, x4_boss },
    { 0x39, 0x8000, 0x801D, x4_part },
    { 0x39, 0x8024, 0x80EC, big_d0 },                 /* (Yamato Man's stage, screen $0E) */
    { 0x39, 0x8189, 0x8199, shot_d8 },
    { 0x39, 0x81A2, 0x8221, bomb_d9 },
    { 0x3B, 0x8FCE, 0x9018, x4_drop },
};
const unsigned mm6_castle_ncode = sizeof mm6_castle_code / sizeof mm6_castle_code[0];

/* The castles' screen routines (bank $39, by JSR $E482 from the screen
 * object): -1 none of theirs; else as mm6_stage_screen's contract. */
int mm6_castle_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next)
{
    switch (a) {
    case 0x8BB3:                                      /* $398BB3: thread 2 stopped ($C5F0) */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = 0u;
        return 0;
    case 0x8BB8:                                      /* $398BB8: on screen 9, thread $0A ($398810) */
        r->a = R(0x57);
        if (r->a != 9u) { return 0; }
        r->x = 0x0Au;
        J(mm6_thread_create(m, 0x0Au));
        r->y = RD(0xC632u + 0x0Au);
        r->a = RD(0xC683u + 0x0Au);
        return 0;
    case 0x88F1:                                      /* $3988F1: CHR $55, palette $B9, CHR $8B ($064F) */
        {
            int direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0x55u, r->x));
            if (direct) { r->y = 0x10u; }
            J(mm6_palette(m, 0xB9u, r->x, r->y));
            R(0x064F) = 0x8Bu;
            direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0x8Bu, r->x));
            r->a = 0x8Bu;
            if (direct) { r->y = 0x10u; }
        }
        return 0;
    case 0x89A5:                                      /* $3989A5: the teleporter to the refights' room */
        return w3_teleport(m, r);
    case 0x8E31:                                      /* $398E31: the checkpoint at 8, thread $13 */
        r->a = 8u;
        if (R(0x57) == 8u) {
            R(0x0684) = 8u;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        r->x = 0x13u;
        J(mm6_thread_create(m, 0x13u));
        r->y = RD(0xC632u + 0x13u);
        r->a = RD(0xC683u + 0x13u);
        return 0;
    case 0x8E3B:                                      /* $398E3B: the refights' teleporters */
        return w3_refights(m, r);
    case 0x8EE7:                                      /* a refight's room */
        return w3_refight_room(m, R(0x8F), 0x8EE7u, next);
    case 0x8F95:                                      /* $398F95: until he is off $77 (the beam in), then */
        *next = 0x8F98u;                              /*  at $30, $53 and on in the object's loop ($827C) */
        return 1;
    case 0x8FBC:                                      /* $398FBC: the platforms' ride ($39861B) with 3, $A1 */
        R(0x05DE) = 3u;
        r->a = 0xA1u;
        R(0x05F5) = 0xA1u;
        return mm6_tomahawk_screen(m, 0x861Bu, r, next);
    case 0x8FCF:                                      /* $398FCF: CHR $6A, palette $D0, CHR $BE ($064F) */
        {
            int direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0x6Au, r->x));
            if (direct) { r->y = 0x10u; }
            J(mm6_palette(m, 0xD0u, r->x, r->y));
            R(0x064F) = 0xBEu;
            direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0xBEu, r->x));
            r->a = 0xBEu;
            if (direct) { r->y = 0x10u; }
        }
        return 0;
    case 0x897F:                                      /* $39897F: thread $0D (the CHR cycle, $3B91A8) */
        r->x = 0x0Du;
        J(mm6_thread_create(m, 0x0Du));
        r->y = RD(0xC632u + 0x0Du);
        r->a = RD(0xC683u + 0x0Du);
        return 0;
    case 0x8999:                                      /* $398999: thread 2 stopped ($C5F0) */
        r->y = 2u;
        mm6_thread_kill(m, 2u);
        r->a = 0u;
        return 0;
    case 0x926F:                                      /* $39926F: the checkpoint here ($398416 with $57) */
        r->a = R(0x57);
        R(0x0684) = r->a;
        R(0x0685) = R(0x064F);
        R(0x0686) = R(0x069E);
        r->a = R(0x069E);
        return 0;
    case 0x8B8C:                                      /* $398B8C: RTS */
        return 0;
    case 0x8B93:                                      /* $398B93: CHR $6B, palette $D0, CHR $C3 ($064F 0) */
        J(mm6_chr(m, 0x6Bu, r->x));
        r->a = 0x6Bu;
        if (R(0xFD) == 0u) { r->y = 0x10u; }
        J(mm6_palette(m, 0xD0u, r->x, r->y));
        r->a = 0u;
        R(0x064F) = 0u;
        {
            int direct = R(0xFD) == 0u;
            J(mm6_chr(m, 0xC3u, r->x));
            r->a = 0xC3u;
            if (direct) { r->y = 0x10u; }
        }
        return 0;
    case 0x9236:                                      /* $399236: $0358-$035A cleared */
        r->a = 0u;
        R(0x0358) = 0u;
        R(0x0359) = 0u;
        R(0x035A) = 0u;
        return 0;
    case 0x9257:                                      /* $399257: the checkpoint at screen 8 ($398416) */
        r->a = 8u;
        if (R(0x57) == 8u) {
            R(0x0684) = 8u;
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            r->a = R(0x069E);
        }
        return 0;
    case 0x925C:                                      /* $39925C: Mega Man still type 3: his X $7F */
        r->a = R(0x03A0);
        if (r->a == 3u) {
            r->a = 0x7Fu;
            R(0x0486) = 0x7Fu;
        }
        return 0;
    case 0x8FE4:                                      /* the castles' boss rooms */
    case 0x8B24:
    case 0x8BC5:
    case 0x8BD6:
        return boss_room_start(m, a, r, next);
    case 0x8BE9:
        R(0x064F) = 0xB8u;
        return boss_room_start(m, (uint16_t)(a + 5u), r, next);
    case 0x8FF5:                                      /* Wily 4's */
    case 0x8C1C:                                      /* Mr. X 4's */
        return boss_room_start(m, a, r, next);
    default:
        return -1;
    }
}

/* A screen routine's yield resumed (the screen object at `pc`): -1 none of
 * theirs; else as mm6_stage_resume's contract. */
int mm6_castle_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next)
{
    uint8_t a;
    int k;
    switch (pc) {
    case 0x8F98:                                      /* $398F98 */
        if (R(0x04CB) == 0x77u) { *next = 0x8F98u; return 1; }
        R(0x0486) = 0x30u;
        R(0x04CB) = 0x53u;
        *next = 0x827Eu;                              /* (JMP $39827C: LDX $8F) */
        return 0;
    case 0x8EF3:                                      /* the refights' rooms' */
    case 0x8F14:
    case 0x8F31:
        return w3_refight_room(m, x, pc, next);
    case 0x8B3C:                                      /* the boss rooms' */
    case 0x8BFC:
    case 0x8B67:
    case 0x9003: case 0x902E: case 0x904A: case 0x9064: case 0x9080: case 0x90BB: case 0x90DA:
    case 0x8C2A: case 0x8C5D: case 0x8CAE:
        k = mm6_castle_boss_room(m, x, pc, next, &a);
        return k == MM6_OBJ_YIELD ? 1 : k == MM6_OBJ_DELETE ? 2 : -1;
    default:
        return -1;
    }
}
