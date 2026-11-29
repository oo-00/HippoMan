/* mm6_weapons.c -- Mega Man 6's weapons' objects (docs/MM456_PORT_PLAN.md,
 * R5): types $81-$89 ($80 + the weapon, bank $38 $9AC1-$9FFF; $85/$8D, Plant
 * Barrier, is mm6_player.c's), each fired by the $38856A table
 * (mm6_player.c), their hits by $388FDF (mm6_shot_hits), over
 * mm6_enemy_lib.h.  Each is a coroutine: JSR $388FDF ends in the yield
 * ($E468), which resumes after it. */
#include "core/mm6_enemy_lib.h"
#include "core/mm6_player.h"

/* JSR $388FDF at `site`: the hits, then kept (the yield) or gone. */
#define HITS(site) do { int k_; J(k_ = mm6_shot_hits(m, x)); if (m->faults) { DELETE(); } \
                        if (!k_) { DELETE(); } YIELD(site); } while (0)
/* JSR $389E8E with A: the weapon's energy (none left: gone). */
#define ENERGY(a_) do { int k_; J(k_ = mm6_weapon_energy(m, x, (uint8_t)(a_))); if (k_) { DELETE(); } } while (0)

/* $E4D1 */
static void move(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    mm6_l_move(m, r);
}

/* ---- type $81 (weapon 1, $389AC1): a pair of shots, straight at 6 a
 * frame, the second's drift the other way ($0689's low bit) ---------------------- */

static int shot81(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t y;
    switch (pc) {
    case 0x9AC1:
        J(mm6_l_init(m, r, 0x9AC1u));
        ENERGY(0xFFu);
        J(mm6_shot_begin(m, x));
        r->x = x;
        y = (uint8_t)(R(0x0689) & 1u);
        O(O_Y, x) = (uint8_t)(RD(0x9B13u + y) + R(0x04CB));
        O(O_T2, x) = RD(0x9B15u + y);
        O(O_T3, x) = RD(0x9B17u + y);
        y = (uint8_t)((uint8_t)(O(O_T1, x) + 4u) >> 2);
        O(O_T1, x) = RD(0x9B19u + y);
        /* fall through */
    case 0x9B10:
        R(0xED) = O(O_T1, x);
        R(0xEE) = O(O_T2, x);
        R(0xEC) = O(O_T3, x);
        R(0xEB) = 0u;
        J(move(m, r));
        HITS(0x9B0Du);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $82 (weapon 2, $389B22: $0583 $62): the whirlwind along the
 * ground (the probes $9B7D; a wall ends it); what it catches ($389043: the
 * weak) it carries up and away ------------------------------------------------ */

static int shot82(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9B22:
        J(mm6_l_init(m, r, 0x9B22u));
        ENERGY(0xFFu);
        J(mm6_shot_begin(m, x));
        r->x = x;
        r->y = R(0x03CE);
        O(O_T1, x) = RD(0x9B7Au + r->y);
        /* fall through */
    case 0x9B37:
    again:
        R(0xED) = O(O_T1, x);
        R(0xEB) = 0u;
        R(0x08) = 0x7Du;
        R(0x09) = 0x9Bu;
        r->x = x;
        J(mm6_l_fall_terrain(m, r, 0x40u));
        if (R(0x12) & 1u) { DELETE(); }
        HITS(0x9B51u);
    case 0x9B54:
        r->a = O(O_HIT, x);
        if (r->a == 0u) { goto again; }
        if ((r->a & 0xF0u) == 0xF0u) { DELETE(); }
        O(O_DMG, x) = 0u;
        /* fall through */
    case 0x9B64:
    up:
        R(0xEE) = 0xFCu;
        R(0xED) = 0u;
        r->x = x;
        J(mm6_l_move0(m, r));
        YIELD(0x9B6Fu);
    case 0x9B72:
        r->x = x;
        if (!mm6_l_offscreen(m, r)) { goto up; }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $83 (weapon 3, $389B8D, slot 1): four flakes ($8E) into slots
 * 1-4 about him, spreading his way ($9BE9-$9BF9 from ($03CE - 1) * 4) --------- */

static void flake(Mm6Machine *m, Mm6Regs *r)          /* $389BB1 */
{
    uint8_t x = r->x, y;
    r->y = 0x8Eu;
    mm6_far(m, 0x9BB3u, r);
    x = r->x;
    O(O_FLAGS, x) = (uint8_t)((R(0x03B7) & 0xDEu) | 1u);
    r->y = 0u;
    r->a = 3u;
    J(mm6_l_place(m, r, 2));
    y = R(0x063B);
    ++R(0x063B);
    O(O_ANGLE, x) = RD(0x9BF9u + y);
    R(0xEB) = 0u;
    R(0xEC) = 0u;
    R(0xED) = RD(0x9BE9u + y);
    R(0xEE) = RD(0x9BF1u + y);
    r->x = x;
    J(mm6_l_move(m, r));
    r->y = y;
    r->x = (uint8_t)(x + 1u);
}

static int shot83(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    int k;
    (void)co;
    if (pc != 0x9B8Du) { return MM6_OBJ_NONE; }
    ENERGY(0xFDu);
    R(0xDC) = 0x23u;
    R(0x063B) = (uint8_t)((uint8_t)(R(0x03CE) - 1u) << 2);
    r->x = 1u;
    for (k = 0; k < 4; ++k) { J(flake(m, r)); }
    DONE(r->a);
}

/* ---- type $8E ($389C07): a flake, 10 frames still, then along its angle
 * (speeds 8) ------------------------------------------------------------------- */

static int shot8e(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9C07:
        J(mm6_l_init(m, r, 0x9C07u));
        O(O_T0, x) = 0x0Au;
        /* fall through */
    case 0x9C0F:
        HITS(0x9C0Fu);
    case 0x9C12:
        if (--O(O_T0, x) != 0u) { HITS(0x9C0Fu); }
        /* fall through */
    case 0x9C1F:
        r->x = x;
        r->y = 8u;
        J(mm6_l_speed_move(m, r));
        HITS(0x9C1Cu);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $84 (weapon 4, $389C28): the flame, 2 frames level, then
 * falling; on the ground ($389C90: a solid block below or ahead) it burns
 * there 30 frames; a burnable block ($0D) breaks ($388DB5) --------------------- */

/* $389C90: 0 on; else the pc it went on to (in the ROM from inside the JSR). */
static uint16_t flame_ground(Mm6Machine *m, uint8_t x, Mm6Regs *r)
{
    int side;
    if ((uint8_t)(O(O_X, x) - R(0x56)) < 8u) { return 0u; }
    R(0x00) = 0u;
    R(0x01) = 0u;
    R(0x11) = 0u;
    J(mm6_l_probe(m, r));
    r->a = R(0x11);
    if (r->a != 0u) {
        if (r->a == 0x0Du) { mm6_fault(m, 0x389CCBu); return 1u; }   /* $388DB5: the block broken */
        if (r->a & 1u) { side = 1; goto burn; }
    }
    R(0x00) = 0u;
    R(0x11) = 0u;
    R(0x01) = 8u;
    J(mm6_l_probe(m, r));
    r->a = R(0x11);
    if (r->a == 0u) { return 0u; }
    if (r->a == 0x0Du) { mm6_fault(m, 0x389CCBu); return 1u; }
    if (!(r->a & 1u)) { return 0u; }
    side = 0;
burn:
    r->x = x;
    if (side) {
        O(O_BOX, x) = 0x4Au;
        J(mm6_snap_left(m));
        r->y = 0x6Bu;
    } else {
        O(O_BOX, x) = 0x49u;
        J(mm6_snap_up(m));
        r->y = 0x68u;
    }
    J(mm6_l_anim(m, r));
    J(mm6_l_move0(m, r));
    O(O_T0, x) = 0x1Eu;
    return 0x9CF3u;
}

static int shot84(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint16_t d;
    switch (pc) {
    case 0x9C28:
        J(mm6_l_init(m, r, 0x9C28u));
        ENERGY(0xFFu);
        J(mm6_shot_begin(m, x));
        r->x = x;
        O(O_T0, x) = 2u;
        O(O_T2, x) = 0u;
        O(O_T3, x) = 0u;
        R(0x00) = 0u;
        R(0x01) = 0u;
        R(0x11) = 0u;
        J(mm6_l_probe(m, r));
        r->x = x;
        if (R(0x11) != 0u) {
            O(O_X, x) = R(0x0486);
            O(O_XHI, x) = R(0x046F);
        }
        /* fall through */
    case 0x9C59:
    level:
        R(0xED) = O(O_T1, x);
        R(0xEB) = 0u;
        R(0xEE) = 0u;
        R(0xEC) = 0u;
        J(move(m, r));
        J(d = flame_ground(m, x, r));
        if (m->faults) { DELETE(); }
        if (d) { goto burn; }
        HITS(0x9C6Cu);
    case 0x9C6F:
        if (--O(O_T0, x) != 0u) { goto level; }
        /* fall through */
    case 0x9C8D:
        R(0xED) = O(O_T1, x);
        R(0xEB) = 0u;
        R(0x00) = 0x40u;
        r->x = x;
        J(mm6_l_fall(m, r));
        J(move(m, r));
        J(d = flame_ground(m, x, r));
        if (m->faults) { DELETE(); }
        if (d) { goto burn; }
        HITS(0x9C8Au);
    case 0x9CF3:
    burn:
        O(O_Y, x) = (uint8_t)(R(0x067A) + O(O_Y, x));
        HITS(0x9CFDu);
    case 0x9D00:
        if (--O(O_T0, x) != 0u) { goto burn; }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $88 (weapon 8, $389E52): the flash -- the screen white six
 * times ($3EDEC9, the game held), every enemy of class 1, 3 or $F hit
 * ($056C $C4); 16 frames, gone -------------------------------------------------- */

/* $3EDEC9 */
void mm6_flash(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t pads = R(0x42), x;
    int k, y;
    m->sp = (uint8_t)(m->sp - 1u);                    /* PHA */
    for (x = 2u; x != 0u; --x) { R(0x21u + x) |= 0x80u; }   /* $DEBD */
    R(0xDC) = 0x58u;
    J(mm6_palette_keep(m));
    for (k = 0; k < 6; ++k) {                         /* $DEEE */
        m->sp = (uint8_t)(m->sp - 2u);
        for (y = 0x0F; y >= 0; --y) {
            if (R(0x0360u + (unsigned)y) != 0x0Fu) { R(0x0360u + (unsigned)y) = 0x30u; }
        }
        ++R(0x46);
        J(mm6_wait(m, 2u));
        for (y = 0x1F; y >= 0; --y) { R(0x0360u + (unsigned)y) = R(0x0380u + (unsigned)y); }   /* $DEAF */
        ++R(0x46);
        ++R(0x46);
        J(mm6_wait(m, 2u));
        m->sp = (uint8_t)(m->sp + 2u);
    }
    m->sp = (uint8_t)(m->sp + 1u);
    R(0x42) = pads;
    for (x = 3u; x != 0u; --x) { R(0x21u + x) &= 0x7Fu; }   /* $DF11 */
    r->x = 0u;
}

static int shot88(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t y, c;
    switch (pc) {
    case 0x9E52:
        ENERGY(0xFCu);
        J(mm6_flash(m, r));
        for (y = 0x15u; y != 7u; --y) {
            if (R(O_TYPE + y) == 0u) { continue; }
            c = (uint8_t)(R(O_DMG + y) & 0xF0u);
            if (c == 0x30u || c == 0xF0u || c == 0x10u) { R(O_HIT + y) = 0xC4u; }
        }
        x = R(0x8F);
        O(O_T0, x) = 0x10u;
        YIELD(0x9E83u);
    case 0x9E86:
        if (--O(O_T0, x) != 0u) { YIELD(0x9E83u); }
        DELETE();
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $87 (weapon 7, $389E26): the arc -- level at first, rising
 * ever faster ($EEC9, table 2) ------------------------------------------------ */

static int shot87(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    switch (pc) {
    case 0x9E26:
        J(mm6_l_init(m, r, 0x9E26u));
        ENERGY(0xFFu);
        J(mm6_shot_begin(m, x));
        O(O_T4, x) = 0u;
        O(O_T5, x) = 2u;
        /* fall through */
    case 0x9E4F:
        r->x = x;
        r->y = 2u;
        J(mm6_l_decel_y(m, r));
        R(0xED) = O(O_T1, x);
        R(0xEB) = 0u;
        J(move(m, r));
        HITS(0x9E4Cu);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- type $86 (weapon 6, $389DB1): the mace -- out 20 frames (his way,
 * or the way held as it was thrown: $E1CD-$E1D5), then back to him
 * (turned a step every other frame) until it meets him ($F712) ------------------ */

static int shot86(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r)
{
    uint8_t y, a;
    switch (pc) {
    case 0x9DB1:
        J(mm6_l_init(m, r, 0x9DB1u));
        ENERGY(0xFFu);
        J(mm6_shot_begin(m, x));
        O(O_T5, x) = 0x14u;
        y = R(0x03CE);
        O(O_ANGLE, x) = RD(0xE1CDu + y);
        a = (uint8_t)(O(O_T0, x) & 0x0Fu);
        if (a != 0u) {
            y = a;
            a = RD(0xE1CDu + y);
            if (a & 0x80u) {
                y = R(0x03CE);
                a = RD(0xE1D5u + y);
            } else if (a == 8u) {
                y = R(0x03CE);
                a = RD(0xE1D1u + y);
            }
            O(O_ANGLE, x) = a;
        }
        /* fall through */
    case 0x9DF4:
        if (pc == 0x9DF4u && --O(O_T5, x) == 0u) { goto back; }
        r->x = x;
        r->y = 8u;
        J(mm6_l_speed_move(m, r));
        HITS(0x9DF1u);
    case 0x9E04:
        if (!(R(0xF3) & 1u)) { goto back; }
        R(0x08) = O(O_BOX, x);
        R(0x0A) = R(0x059A);
        R(0x00) = O(O_X, x);
        R(0x01) = O(O_XHI, x);
        R(0x02) = O(O_Y, x);
        R(0x03) = O(O_YHI, x);
        r->x = x;
        r->y = 0u;
        J(mm6_l_box(m, r));
        if (R(0x11) != 0u) { DELETE(); }
        goto home;
    back:
        r->x = x;
        r->y = 0u;
        J(mm6_l_turn(m, r));
    home:
        r->x = x;
        r->y = 8u;
        J(mm6_l_speed_move(m, r));
        HITS(0x9E01u);
    default:
        return MM6_OBJ_NONE;
    }
}

const Mm6CodeAt mm6_weapons_code[] = {
    { 0x38, 0x9AC1, 0x9B10, shot81 },
    { 0x38, 0x9B22, 0x9B72, shot82 },
    { 0x38, 0x9B8D, 0x9B8D, shot83 },
    { 0x38, 0x9C07, 0x9C1F, shot8e },
    { 0x38, 0x9C28, 0x9D00, shot84 },
    { 0x38, 0x9E52, 0x9E86, shot88 },
    { 0x38, 0x9E26, 0x9E4F, shot87 },
    { 0x38, 0x9DB1, 0x9E04, shot86 },
};
const unsigned mm6_weapons_ncode = sizeof mm6_weapons_code / sizeof mm6_weapons_code[0];
