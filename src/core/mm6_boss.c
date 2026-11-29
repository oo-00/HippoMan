/* mm6_boss.c -- Mega Man 6's boss (docs/MM456_PORT_PLAN.md, R4): the boss
 * door ($3ED441: the shutters drawn a row every 8 frames, $D92E; the
 * camera a screen on), the boss room's screen object ($3FF946: the
 * checkpoint, Mega Man walked in, the room's colours down, the boss's
 * CHR, his arrival; his defeat waited for, the victory's music, the
 * weapon marked, Mega Man to the middle and away), the arrival (type $93,
 * bank $31 $98AA: he falls in, his bar filled, $3FEF29), his follower
 * (type $94), and Plant Man (type $B2, bank $31 $95D0; his leaf shield
 * $B5 and its four leaves $B3), his hits ($31997D). */
#include "core/mm6_boss.h"

#include "core/mm6_castle.h"
#include "core/mm6_enemy_lib.h"
#include "core/mm6_player.h"

/* ---- the door ($3ED441, $3ED92E) ------------------------------------------------ */

/* $3ED92E: a 16x16 block of the door (tiles $9B00-$9E00 + $80 of the
 * stage's bank, its attribute's pair from $9F00) into the PPU queue at
 * the point's addresses ($5C-$5F, $6A, $6B). */
void mm6_door_block(Mm6Machine *m)
{
    uint8_t x, y, a;
    unsigned p;
    mm6_bank_push(m, R(0x6E), 0u);
    R(0x65) = 0x9Bu;
    R(0x64) = 0u;
    x = R(0x47);
    R(0x0780u + x) = 2u;
    R(0x0785u + x) = 2u;
    R(0x0781u + x) = R(0x5D);
    R(0x0786u + x) = R(0x5D);
    R(0x0782u + x) = R(0x5C);
    R(0x0787u + x) = (uint8_t)(R(0x5C) + 0x20u);
    y = R(0x80);
    ++R(0x80);
    p = (unsigned)R(0x64) | ((unsigned)R(0x65) << 8);
    R(0x0783u + x) = RD(p + y);
    ++R(0x65);
    R(0x0784u + x) = RD(p + 0x100u + y);
    ++R(0x65);
    R(0x0788u + x) = RD(p + 0x200u + y);
    ++R(0x65);
    R(0x0789u + x) = RD(p + 0x300u + y);
    ++R(0x65);
    R(0x078Au + x) = 1u;
    R(0x078Bu + x) = R(0x5F);
    R(0x078Cu + x) = R(0x5E);
    a = (uint8_t)(((R(0x6B) << 2) | RD(p + 0x400u + y)) & 0x0Fu);
    x = a;
    y = R(0x6A);
    a = (uint8_t)((R(0x0300u + y) & RD(0xD9ADu + x)) | RD(0xD9BDu + x));
    R(0x0300u + y) = a;
    x = R(0x47);
    R(0x078Du + x) = a;
    R(0x47) = (uint8_t)(x + 0x0Eu);
    (void)mm6_bank_pop(m, a, x);
}

/* $3ED430 (A: his pads' direction, the rest off) / $3ED42A ($40 = 0 first). */
static void pads_set(Mm6Machine *m, uint8_t a)
{
    R(0x99) = a;
    R(0x40) = (uint8_t)((R(0x40) & 0x40u) | a);
    R(0x42) = 0u;
    R(0x9A) = 0u;
}

void mm6_boss_door(Mm6Machine *m, Mm6Regs *r)
{
    int shut;
    r->a = R(0x0486);
    if (r->a < 0xF0u) { return; }
    R(0xEF) = 0u;
    shut = R(0x80) & 1u;                              /* LSR $80: PHP, ASL $80 */
    R(0x80) &= 0xFEu;
    m->sp = (uint8_t)(m->sp - 1u);
    R(0xA8) = 0x19u;
    R(0x07) = 0x90u;
    R(0x06) = 4u;
    R(0xDC) = 0x30u;
    do {                                              /* open: 4 blocks up from $80 */
        R(0x4E) = R(0x07);
        R(0x07) = (uint8_t)(R(0x07) - 0x10u);
        R(0x4D) = 0xF0u;
        J(mm6_nt_addr(m));
        J(mm6_door_block(m));
        J(mm6_wait(m, 8u));
    } while (--R(0x06) != 0u);
    R(0x70) = 1u;
    J(mm6_scroll_right(m, r));
    m->sp = (uint8_t)(m->sp + 1u);                    /* PLP */
    if (!shut) {                                      /* shut behind him */
        R(0xEF) = 0x60u;
        R(0x07) = 0x60u;
        R(0x06) = 4u;
        R(0xDC) = 0x30u;
        do {
            R(0x80) = 0xFFu;
            R(0x4E) = R(0x07);
            R(0x07) = (uint8_t)(R(0x07) + 0x10u);
            R(0x4D) = 0u;
            J(mm6_nt_addr(m));
            J(mm6_door_block(m));
            J(mm6_wait(m, 8u));
        } while (--R(0x06) != 0u);
    }
    pads_set(m, 1u);
    r->a = 1u;
}

/* ---- the boss room ($3FF946) ------------------------------------------------------ */

/* $3FF523: Robot Master Y beaten ($0692 by $F6AF, the mask $F6BF on his
 * other screen $F514, else $F6B7): the carry. */
static int beaten(Mm6Machine *m, uint8_t y)
{
    R(0x00) = RD(0xF6BFu + y);
    if (R(0x57) != RD(0xF514u + y)) { R(0x00) = RD(0xF6B7u + y); }
    if (y >= 8u) { return 0; }
    return (R(0x0692u + RD(0xF6AFu + y)) & R(0x00)) != 0u;
}

/* $3FF4E7: stage $51's Robot Master marked beaten. */
static void mark_beaten(Mm6Machine *m)
{
    uint8_t y = R(0x51), x, a;
    if (y >= 8u) { return; }
    x = RD(0xF6AFu + y);
    if (R(0x57) == RD(0xF514u + y)) {
        R(0x06A5) = 4u;
        a = (uint8_t)(RD(0xF6BFu + y) | RD(0xF6B7u + y));
    } else {
        R(0x06A5) = 0u;
        a = RD(0xF6B7u + y);
    }
    R(0x0692u + x) |= a;
}

/* $3FFA5F: the room's colours down ($DE59), his CHR ($FA57), a second, his
 * arrival (type $93) into slot 8 at the screen's $C0, 0 (R6: the refights'
 * rooms' too). */
void mm6_boss_arrival(Mm6Machine *m, Mm6Regs *r)
{
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $DE59: the room's colours down */
    J(mm6_palette_keep(m));
    R(0x06AD) = 2u;
    do {
        J(mm6_fade_sub(m, 0x0Fu));
        J(mm6_fade_sub(m, 0x0Bu));
        J(mm6_fade_sub(m, 0x07u));
        J(mm6_fade_sub(m, 0x03u));
        J(mm6_wait(m, 8u));
    } while (--R(0x06AD) != 0u);
    m->sp = (uint8_t)(m->sp + 2u);
    J(mm6_chr(m, RD(0xFA57u + R(0x063D)), 0xFFu));   /* (X: $DE59's, $FF) */
    J(mm6_wait(m, 0x3Cu));
    r->x = 8u;
    r->y = 0x93u;
    mm6_far(m, 0xFA74u, r);                           /* his arrival into slot 8 */
    R(0x046Fu + r->x) = R(0x57);
    R(0x0486u + r->x) = 0xC0u;
    R(0x04CBu + r->x) = 0u;
}

int mm6_boss_room(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.x = x;
    r.y = 0u;
    r.a = 0u;
    for (;;) {
        switch (pc) {
        case 0xF946:
            R(0x06A5) = 0x80u;
            r.y = R(0x51);
            {
                int c;
                J(c = beaten(m, r.y));
                if (c) { pc = 0xF99Cu; continue; }
            }
            if (m->boss_adapt && R(0x51) < 8u) {     /* (the Boss Gauntlet's, $F952: the Rush adaptors, */
                m->boss_adapt = 0u;                   /*  Flame's and Plant's marks: past the test) */
                R(0x0694) |= 1u;
                R(0x0695) |= 1u;
            }
            x = R(0x8F);
            /* JSR $FA03: its return address kept in $05B1/$05C8 */
            R(0x05B1u + x) = 0x56u;
            R(0x05C8u + x) = 0xF9u;
            /* fall through */
        case 0xFA0B:                                  /* (R6: a castle's boss room, its JSR $FA03's return kept by the caller) */
            R(0xDC) = 0x0Cu;
            if (R(0x51) == 0x0Fu) { R(0xDC) = 0x18u; }
            J(mm6_wait1(m));
            R(0x0684) = (uint8_t)(R(0x57) - 1u);
            R(0x0685) = R(0x064F);
            R(0x0686) = R(0x069E);
            /* fall through */
        case 0xFA2E:
            pads_set(m, 1u);
            *next = 0xFA36u;
            *aout = 0xFAu;
            return MM6_OBJ_YIELD;
        case 0xFA36:
            if (R(0x0486) < 0x40u) { pc = 0xFA2Eu; continue; }
            mm6_free_slots(m);
            J(mm6_draw_sprites(m, &r));
            J(mm6_hud(m, &r));
            pads_set(m, 0u);
            *next = 0xFA4Eu;
            *aout = 0xFAu;
            return MM6_OBJ_YIELD;
        case 0xFA4E:                                  /* RTS to $F957: JSR $FA5F */
            if ((R(0x05B1u + x) | (R(0x05C8u + x) << 8)) != 0xF956u) {   /* (R6: a castle's, back in its routine) */
                return mm6_castle_boss_room(m, x, (uint16_t)((R(0x05B1u + x) | (R(0x05C8u + x) << 8)) + 1u), next, aout);
            }
            J(mm6_boss_arrival(m, &r));               /* JSR $FA5F */
            x = R(0x8F);
            /* fall through */
        case 0xF95A:                                  /* (R6: a castle's boss room's JMP) */
            x = R(0x8F);
            /* fall through */
        case 0xF95C:
            *next = 0xF95Fu;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF95F:
            if (R(0x03A8) != 0u) { pc = 0xF95Cu; continue; }
            R(0x05B1u + x) = R(0x51) >= 8u ? 0x3Cu : 0xF0u;
            *next = 0xF974u;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF974:
            mm6_ga_room(m, x);                        /* the Boss Gauntlet's win flow, there (off: nothing) */
            if (--R(0x05B1u + x) != 0u || (R(0x03E5) & 0x80u)) {
                *next = 0xF974u;
                *aout = 0xF9u;
                return MM6_OBJ_YIELD;
            }
            R(0xDC) = 0x13u;                          /* the victory */
            J(mm6_wait1(m));
            R(0x05B1u + x) = 0xF0u;
            /* fall through */
        case 0xF98A:
            R(0x40) = 0u;
            pads_set(m, 0u);
            *next = 0xF994u;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF994:
            if (--R(0x05B1u + x) != 0u) { pc = 0xF98Au; continue; }
            J(mark_beaten(m));
            /* fall through */
        case 0xF99C:
            if (R(0x51) & 8u) { pc = 0xF9B4u; continue; }
            /* JSR $F9C6: its return address kept in $05C7/$05DE */
            R(0x05C7) = 0xA4u;
            R(0x05DE) = 0xF9u;
            if (R(0x0486) >= 0x80u) { pc = 0xF9E6u; continue; }
            /* fall through */
        case 0xF9D5:
            R(0x40) = 0u;
            pads_set(m, 1u);
            *next = 0xF9DDu;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF9DD:
            if (R(0x0486) < 0x80u) { pc = 0xF9D5u; continue; }
            pc = 0xF9F5u;
            continue;
        case 0xF9E6:
            R(0x40) = 0u;
            pads_set(m, 2u);
            *next = 0xF9EEu;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF9EE:
            if (R(0x0486) >= 0x80u) { pc = 0xF9E6u; continue; }
            /* fall through */
        case 0xF9F5:
            R(0x0486) = 0x80u;
            /* (an RTS to $F9A5) */
            /* fall through */
        case 0xF9A5:
            R(0x40) = 0u;
            pads_set(m, 0u);
            *next = 0xF9ADu;
            *aout = 0xF9u;
            return MM6_OBJ_YIELD;
        case 0xF9AD:
            if (R(0x04CB) < 0xB4u) { pc = 0xF9A5u; continue; }
            /* fall through */
        case 0xF9B4:
            m->won_hp = (uint8_t)(R(0x03E5) + 1u);    /* (the Boss Gauntlet's: his energy as he leaves, mm6_gauntlet_hp) */
            R(0x042A) = 0x45u;                        /* Mega Man: away ($389145) */
            R(0x0413) = 0x91u;
            pads_set(m, 0u);
            *aout = 0xFFu;
            return MM6_OBJ_DELETE;
        default:
            mm6_fault(m, 0x3F0000u | pc);
            return MM6_OBJ_DELETE;
        }
    }
}

/* ---- the arrival (type $93: bank $31 $98AA) and his follower ($94) -------------- */

/* $319890 */
static void boss_vars(Mm6Machine *m)
{
    R(0x05B9) = 0xFFu;
    R(0x05D0) = 0u;
    R(0x0641) = 0u;
    R(0x063F) = 0u;
    R(0x0640) = 0u;
}

static int arrival(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    (void)co;
    if (pc != 0x98AAu) { return MM6_OBJ_NONE; }
    J(boss_vars(m));
    r->x = 9u;
    r->y = 0x94u;
    mm6_far(m, 0x98B1u, r);
    r->x = x = R(0x8F);
    r->y = RD(0xF1FCu + R(0x063D));
    J(mm6_l_anim(m, r));
    r->y = R(0x063D);
    J(mm6_palette(m, RD(0xF214u + r->y), r->x, r->y));
    for (;;) {                                        /* he falls in, the game held */
        if ((R(0xDF) & 0x0Fu) == 0u) {
            R(0x0370) = 0x30u;
            R(0x46) = 0x30u;
            R(0xDC) = 0x61u;
        }
        r->x = x = R(0x8F);
        R(O_ANGLE + x) = 8u;
        r->y = 6u;
        if (!(R(O_Y + x) & 0x80u)) {
            R(0x11) = 0u;
            J(mm6_l_speed_move(m, r));
        } else {
            J(mm6_l_speeds(m, r));
            r->y = R(0x063D);
            R(0x08) = RD(0x9B82u + r->y);
            R(0x09) = RD(0x9B8Au + r->y);
            J(mm6_l_move_terrain(m, r));
        }
        R(0x03ED) = 0xFFu;
        R(0x0642) = 0xFFu;
        J(mm6_draw_sprites(m, r));
        J(mm6_hud(m, r));
        J(mm6_wait1(m));
        if (R(0x0370) == 0x30u) {
            R(0x0370) = 0x0Fu;
            R(0x46) = 0x0Fu;
        }
        if (R(0x11) & 1u) { break; }
    }
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $DE7A: the room's colours back up */
    R(0x49) = 0x30u;
    R(0x06AD) = 4u;
    do {
        J(mm6_fade_from(m, 0x0Fu));
        J(mm6_fade_from(m, 0x0Bu));
        J(mm6_fade_from(m, 0x07u));
        J(mm6_fade_from(m, 0x03u));
        J(mm6_wait(m, 8u));
        R(0x49) = (uint8_t)(R(0x49) - 0x10u);
    } while (--R(0x06AD) != 0u);
    m->sp = (uint8_t)(m->sp + 2u);
    r->x = x = R(0x8F);
    r->y = RD(0xF204u + R(0x063D));
    J(mm6_l_anim(m, r));
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $EF29: his bar filled */
    R(0x0642) = 1u;
    R(0x03ED) = 0xFFu;
    R(0xDC) = 0xF1u;
    do {
        J(mm6_draw_sprites(m, r));
        J(mm6_hud(m, r));
        J(mm6_wait(m, 4u));
        r->x = 8u;
        R(0xDC) = 0x31u;
        ++R(0x03ED);
    } while (R(0x03ED) < 0x1Bu);
    m->sp = (uint8_t)(m->sp + 2u);
    r->y = RD(0x9D43u + R(0x063D));
    r->x = 8u;
    mm6_far(m, 0x9946u, r);                           /* the Robot Master himself */
    R(0x0477) = R(0x57);
    DONE(R(0x57));
}

static int follower(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9958:
        J(mm6_l_init(m, r, 0x9958u));
        R(O_FLAGS + x) = 1u;
        /* fall through */
    case 0x9975:
        if (pc == 0x9975u && R(0x03A8) == 0u) { DELETE(); }
        R(O_XHI + x) = R(0x0477);
        R(O_X + x) = R(0x048E);
        R(O_Y + x) = R(0x04D3);
        YH(0x9972u, mm6_y_ea6a(m, r));
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- his hits ($31997D) ------------------------------------------------------------ */

enum { BOSS_KNOCK = 10 };

/* $31997D: the blink after a hit ($0640 frames, $063F), a hit's damage
 * ($9A35 by the stage: by the weapon; a charged shot, $14, 2 when $063E);
 * dead: his pieces ($FED3E).  Returns the yield ($E468), the delete, or
 * BOSS_KNOCK (a charged shot while $063E and not $0641: knocked back,
 * $319B24). */
static int boss_hit(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x, a;
    unsigned p;
    r->x = x = R(0x8F);
    if (R(0x0640) != 0u) {
        if (--R(0x063F) == 0u) {
            R(0x063F) = 2u;
            R(0x03C0) = R(0x03BF);
            R(0x03BF) ^= 1u;
        }
        if (--R(0x0640) != 0u) { goto done; }
        R(0x03BF) &= 0xFEu;
        R(0x03C0) = 1u;
    }
    if ((R(0x058B) & 0xF0u) == 0xA0u) { goto done; }
    a = R(O_HIT + x);
    if (a == 0u || a == 0x30u) { goto done; }
    if (a == 0x14u) {                                 /* $319AD6: the charged shot */
        if (R(0x063E) == 0u) { goto done; }
        R(0x063F) = 2u;
        R(0x0640) = 0x3Cu;
        R(0xDC) = 0x35u;
        R(O_HIT + x) = 0u;
        R(O_HP + x) = (uint8_t)(R(O_HP + x) - 2u);
        if (R(O_HP + x) & 0x80u) { goto dead; }
        if (R(0x0641) != 0u) {
            R(0x03D6) ^= 8u;
            R(0x03BF) ^= 0x40u;
            return MM6_OBJ_YIELD;
        }
        return BOSS_KNOCK;
    }
    if ((R(0x058B) & 0xF0u) == 0x60u) { goto done; }
    if ((R(O_HIT + x) & 0xF0u) != 0x10u) {
        r->y = R(0x063D);
        R(0x08) = RD(0x9A35u + r->y);
        R(0x09) = RD(0x9A3Du + r->y);
        r->y = (uint8_t)(R(O_HIT + x) >> 4);
        p = (unsigned)R(0x08) | ((unsigned)R(0x09) << 8);
        a = RD(p + r->y);
        if (a == 0u) { goto done; }
        R(0x0574) = a;
    }
    R(0x00) = (uint8_t)(R(O_HIT + x) & 0x0Fu);
    R(0x063F) = 2u;
    R(0x0640) = 0x3Cu;
    R(0xDC) = 0x35u;
    R(O_HIT + x) = 0u;
    R(O_HP + x) = (uint8_t)(R(O_HP + x) - R(0x00));
    if (!(R(O_HP + x) & 0x80u)) { goto done; }
dead:
    if (R(0x063D) == 7u) { J(mm6_centaur_hold(m)); }   /* (R5: Centaur Man's time let go) */
    J(mm6_pieces(m, r));
    m->obj_a = 0xFFu;
    return MM6_OBJ_DELETE;
done:
    R(O_HIT + x) = 0u;
    return MM6_OBJ_YIELD;
}

/* JSR $31997D at `site`. */
#define BH(site) do { int k_; J(k_ = boss_hit(m, r)); \
    if (k_ == BOSS_KNOCK) { pc = 0x9B24u; goto again; } \
    if (k_ != MM6_OBJ_YIELD) { m->obj_a = 0xFFu; return k_; } YIELD(site); } while (0)

/* ---- Plant Man (type $B2: bank $31 $95D0) --------------------------------------- */

/* $31975E: his leaf shield ($B5) into slot 19, at him + 3. */
static void shield_up(Mm6Machine *m, Mm6Regs *r)
{
    r->y = 0xB5u;
    r->x = 0x13u;
    mm6_far(m, 0x9762u, r);                           /* (the carry clear after it) */
    r->y = R(0x8F);
    r->a = 3u;
    J(mm6_l_place(m, r, 2));
}

/* $319C2B: his distance to Mega Man in $062C. */
static void distance(Mm6Machine *m)
{
    unsigned s = (unsigned)R(0x0486) - R(0x048E);
    uint8_t a = (uint8_t)s;
    if (s > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(0x062C) = a;
}

/* $0615:$062C negated (his X speed). */
static void neg_speed(Mm6Machine *m)
{
    R(0x0615) ^= 0xFFu;
    R(0x062C) ^= 0xFFu;
    if (++R(0x0615) == 0u) { ++R(0x062C); }
}

static int plant_man(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
again:
    for (;;) {
        switch (pc) {
        case 0x95D0:
            J(mm6_l_init(m, r, 0x95D0u));
            R(0x05B9) = 0u;
            /* fall through */
        case 0x95D8:
            if (R(0x03B3) != 0u) { pc = 0x9619u; continue; }
            R(0x063E) = 8u;
            r->y = 0x3Bu;
            J(mm6_l_anim(m, r));
            R(0x05D0) = 8u;
            /* fall through */
        case 0x95EC:
            BH(0x95ECu);
        case 0x95EF:
            if (--R(0x05D0) != 0u) { pc = 0x95ECu; continue; }
            J(shield_up(m, r));
            R(0xDC) = 0x59u;
            r->x = x = R(0x8F);
            R(0x058B) = 0x64u;
            R(0x063E) = 0u;
            r->y = 0x36u;
            J(mm6_l_anim(m, r));
            R(0x05D0) = 8u;
            /* fall through */
        case 0x9611:
            BH(0x9611u);
        case 0x9614:
            if (--R(0x05D0) != 0u) { pc = 0x9611u; continue; }
            /* fall through */
        case 0x9619:
            R(0x063E) = 0u;
            r->y = 0x38u;
            J(mm6_l_anim(m, r));
            R(0x05D0) = 8u;
            /* fall through */
        case 0x9628:
            BH(0x9628u);
        case 0x962B:
            if (--R(0x05D0) != 0u) { pc = 0x9628u; continue; }
            R(0x063E) = 1u;                           /* the jump */
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            R(0x03D6) = RD(0x9770u + r->y);
            J(mm6_l_flip(m, r));
            r->y = 0x39u;
            J(mm6_l_anim(m, r));
            ++R(0x0641);
            R(0x08) = 0x4Bu;
            R(0x09) = 0x9Du;
            J(mm6_l_pick(m, r));
            R(0x05FE) = RD(0x9776u + r->y);
            R(0x05E7) = RD(0x9778u + r->y);
            R(0x0615) = RD(0x977Cu + r->y);
            R(0x062C) = RD(0x977Au + r->y);
            if (R(0x03D6) != 4u) { neg_speed(m); }
            /* fall through */
        case 0x9693:
            BH(0x9693u);
        case 0x9696:
            if (R(O_HIT + x) != 0x14u) {
                R(0x08) = 0xC2u;
                R(0x09) = 0x9Bu;
                R(0xEB) = R(0x0615);
                R(0xED) = R(0x062C);
                J(mm6_l_fall_terrain(m, r, 0x2Au));
                if (R(0x048E) < 0x20u) {              /* $319AC5: the left wall */
                    R(0x12) = 1u;
                    R(0x048E) = 0x20u;
                }
                if (R(0x12) == 0u) { goto landed; }
            }
            R(0x03BF) ^= 0x40u;
            neg_speed(m);
        landed:
            if (!(R(0x11) & 1u)) { pc = 0x9693u; continue; }
            R(0xDC) = 0x4Cu;
            R(0x063E) = 8u;
            R(0x0641) = 0u;
            R(0x058B) = 0xF4u;
            r->y = 0x3Cu;
            J(mm6_l_anim(m, r));
            J(mm6_l_face(m, r));
            R(0xDC) = 0x42u;
            ++R(0x05B9);                              /* the shield thrown */
            /* fall through */
        case 0x9701:
            BH(0x9701u);
        case 0x9704:
            R(0x05B9) = 0u;
            if (R(0x03B3) != 0u) { pc = 0x9701u; continue; }
            r->y = 0x37u;
            J(mm6_l_anim(m, r));
            J(distance(m));
            R(0x062C) >>= 1;
            J(mm6_l_face(m, r));
            R(0x03D6) >>= 3;
            /* fall through */
        case 0x9725:
            BH(0x9725u);
        case 0x9728:
            R(0x08) = 0xC2u;
            R(0x09) = 0x9Bu;
            r->y = R(0x03D6);
            R(0xEB) = RD(0x9784u + r->y);
            R(0xED) = RD(0x9782u + r->y);
            J(mm6_l_fall_terrain(m, r, 0x2Au));
            if (R(0x12) & 1u) {
                R(0x03D6) ^= 1u;
                R(0x03BF) ^= 0x40u;
            }
            if (--R(0x062C) != 0u) { pc = 0x9725u; continue; }
            pc = 0x95D8u;
            continue;
        case 0x9B24:                                  /* knocked back (PLA PLA: his JSR gone) */
            if (R(0x063E) == 0u) { pc = 0x9B6Bu; continue; }
            r->y = 0u;
            J(mm6_l_side(m, r));
            r->y = (uint8_t)(R(0x11) >> 3);
            R(0x062C) = RD(0x9B80u + r->y);
            /* fall through */
        case 0x9B3A:
            BH(0x9B3Au);
        case 0x9B3D:
            R(0xED) = R(0x062C);
            R(0xEC) = 0u;
            R(0xEB) = 0u;
            r->y = R(0x063D);
            R(0x08) = RD(0x9B82u + r->y);
            R(0x09) = RD(0x9B8Au + r->y);
            R(0xEE) = 2u;
            J(mm6_l_move_terrain(m, r));
            if (--R(0x063E) != 0u) { pc = 0x9B3Au; continue; }
            R(0x063E) = 1u;
            if (R(0x05FE) != 0u) { pc = 0x9B3Au; continue; }
            /* fall through */
        case 0x9B6B:
            R(0x062C) = 0x1Eu;
            r->y = R(0x063D);
            R(0x08) = RD(0x9B92u + r->y);
            R(0x09) = RD(0x9B9Au + r->y);
            pc = (uint16_t)(R(0x08) | (R(0x09) << 8));   /* JMP ($0008): his own again */
            if (pc != 0x95D8u) {                      /* R5: another Robot Master's own (mm6_enemies_<stage>.c) */
                uint16_t nx = 0u;
                uint8_t a_ = 0u;
                int k = mm6_enemy_code(m, x, 0x310000u | pc, &nx, &a_);
                if (k == MM6_OBJ_NONE) { mm6_fault(m, 0x310000u | pc); return MM6_OBJ_DELETE; }
                co->next = nx;
                m->obj_a = a_;
                return k;
            }
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
    goto again;
}

/* ---- his leaf shield ($B5: bank $31 $97E4) and its leaves ($B3: $978C) ------------ */

/* $31985C: four leaves ($B3) about the shield (slot X), their angles
 * $9772 and offsets $977E by $05C4. */
static void leaves(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    R(O_T0 + r->x) = 3u;
    for (;;) {
        r->y = 0xB3u;
        J(c = mm6_l_new(m, r));
        if (c) { break; }
        r->y = R(0x05C4);
        R(O_ANGLE + r->x) = RD(0x9772u + r->y);
        R(O_T2 + r->x) = R(0x0499);
        R(O_T3 + r->x) = R(0x04DE);
        r->a = RD(0x977Eu + r->y);
        r->y = R(0x8F);
        R(O_T1 + r->x) = r->a;
        J(mm6_l_place(m, r, 2));
        if ((int8_t)--R(0x05C4) < 0) { break; }
    }
    r->x = R(0x8F);
}

static int leaf_shield(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x97E4:
            J(mm6_l_init(m, r, 0x97E4u));
            R(O_FLAGS + x) = 1u;
            J(leaves(m, r));
            r->x = x = R(0x8F);
            YIELD(0x97F1u);
        case 0x97F4:
            if (R(O_HIT + x) == 0x14u) {
                R(0x03BF) ^= 0x40u;
                neg_speed(m);
            }
            R(O_HIT + x) = 0u;
            R(O_X + x) = R(0x048E);
            R(O_Y + x) = R(0x04D3);
            if (R(0x03ED) & 0x80u) { DELETE(); }
            if (R(0x05B9) == 0u) { YIELD(0x97F1u); }
            R(O_ANGLE + x) = R(0x03D6);
            R(O_BOX + x) = 0x3Cu;
            R(O_DMG + x) = 0x64u;
            /* fall through */
        case 0x9846:
            YH(0x9846u, mm6_y_ea6a(m, r));
        case 0x9849:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            r->y = 0u;
            J(mm6_l_speed_move(m, r));
            if (R(0x03ED) & 0x80u) { DELETE(); }
            pc = 0x9846u;
            continue;
        default:
            return MM6_OBJ_NONE;
        }
    }
}

static int leaf(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    for (;;) {
        switch (pc) {
        case 0x978C:
            J(mm6_l_init(m, r, 0x978Cu));
            YIELD(0x978Fu);
        case 0x9792:
            R(O_T0 + x) = 2u;
            /* fall through */
        case 0x9797:
            r->y = 8u;
            J(mm6_l_speed_move(m, r));
            R(0xED) = (uint8_t)(R(0x0499) - R(O_T2 + x));
            R(0xEE) = (uint8_t)(R(0x04DE) - R(O_T3 + x));
            J(mm6_l_move0(m, r));
            R(O_T2 + x) = R(0x0499);
            R(O_T3 + x) = R(0x04DE);
            YH(0x97BDu, mm6_y_ea6a(m, r));
        case 0x97C0:
            if (R(0x03ED) & 0x80u) { DELETE(); }
            if (R(0x03B3) == 0u) { DELETE(); }
            if (--R(O_T0 + x) != 0u) { pc = 0x9797u; continue; }
            R(O_ANGLE + x) = (uint8_t)((R(O_ANGLE + x) + 1u) & 0x0Fu);
            YIELD(0x978Fu);
        default:
            return MM6_OBJ_NONE;
        }
    }
}

const Mm6CodeAt mm6_boss_code[] = {
    { 0x31, 0x98AA, 0x98AA, arrival },
    { 0x31, 0x9958, 0x9975, follower },
    { 0x31, 0x95D0, 0x975D, plant_man },
    { 0x31, 0x9B24, 0x9B6B, plant_man },
    { 0x31, 0x97E4, 0x9859, leaf_shield },
    { 0x31, 0x978C, 0x97DB, leaf },
};
const unsigned mm6_boss_ncode = sizeof mm6_boss_code / sizeof mm6_boss_code[0];

/* R5: $31997D for the other Robot Masters (mm6_enemy_lib.h). */
int mm6_boss_hit(Mm6Machine *m, Mm6Regs *r)
{
    return boss_hit(m, r);
}
