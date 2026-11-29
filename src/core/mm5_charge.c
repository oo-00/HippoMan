/* mm5_charge.c -- the routines of Charge Man's stage's enemies, its
 * scrolling background, and Charge Man (docs/MM456_PORT_PLAN.md, Q5):
 * bank $1C $8xxx, bank $1D, banks $05 and $0A, and bank $06, transcribed.
 * Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* $1DA56C: slot x a burst of puffs (type $2F). */
static void burst_puffs(Mm5Machine *m, uint8_t x)
{
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 0x2Fu;
    mm5_anim_set(m, x, 0x42u);
}

/* ---- type $19 ($1C8FA0): flies over him dropping bombs ($1A) --------------- */

/* $1C900D: along. */
static void t19_go(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
}

/* $1C8FBD: its drops at frames 4, 8 and $0C; at $0D off again. */
static void t19_drop(Mm5Machine *m, uint8_t x)
{
    uint8_t y, f;
    if (O(MM5_O_TIMER, x) == 4u) {
        f = O(MM5_O_FRAME, x);
        if (f == 4u || f == 8u || f == 0x0Cu) {
            y = mm5_free_y(m);
            if (m->carry) { return; }
            O(MM5_O_TYPE, y) = 0x1Au;
            HIT(y) = 0xCAu;
            O(MM5_O_LIFE, y) = 1u;
            mm5_spawn_at(m, x, y, 0x33u);
            O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, x) + 0x14u);
            mm5_hop_y(m, y);
        } else if (f == 0x0Du) {
            mm5_handler(m, x, 0x900Du);
            mm5_anim_set(m, x, 0x34u);
        }
    }
    mm5_move_dir_x(m, x);
}

static void t19(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    mm5_move_dir_x(m, x);
    a = mm5_angle_to_player(m, x);
    if (a != 6u && a != 0x0Au) { return; }
    mm5_handler(m, x, 0x8FBDu);
    mm5_anim_set(m, x, 0x32u);
    t19_drop(m, x);
}

/* $1C9011 (type $1A): its bomb falls; landed, a burst. */
static void t1a(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 6u;
    if (!mm5_fall(m, x, &y)) { return; }
    mm5_burst(m, x);
}

/* ---- type $1D ($1DA832): walks; near him it charges, firing four ways ------- */

static void t1d(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (O(MM5_O_VARB, x) != 0u) {
        if (--O(MM5_O_VARB, x) == 0u) { burst_puffs(m, x); return; }
    }
    if (O(MM5_O_ANIM, x) == 0x36u) {                   /* turning at a wall */
        uint8_t a;
        if (O(MM5_O_TIMER, x) != 6u) { return; }
        if (O(MM5_O_FRAME, x) == 0u) { mm5_turn(m, x); return; }
        a = O(MM5_O_VARA, x);
        mm5_anim_set(m, x, a);
        HIT(x) = RD(0xA908u + (a & 1u));
    }
    if (O(MM5_O_VARC, x) != 0u) {                      /* $1DA866 */
        if (--O(MM5_O_VARC, x) != 0u) { return; }
    }
    y = 0x0Du;
    if (mm5_fall(m, x, &y) && mm5_move_dir_x_probe(m, x, 0x10u)) {
        O(MM5_O_VARA, x) = O(MM5_O_ANIM, x);
        HIT(x) = 0x91u;
        mm5_anim_set(m, x, 0x36u);
        return;
    }
    if (O(MM5_O_ANIM, x) != 0x26u) { return; }         /* $1DA88E */
    if (mm5_distance_to_player(m, x, &c) >= 0x50u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x28u) { return; }
    --O(MM5_O_ANIM, x);
    HIT(x) = 0xC9u;
    O(MM5_O_VARB, x) = 0xF0u;
    O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_XSPEED, x) = 2u;
    mm5_sfx(m, 0x3Du, x);
    R(0x0F) = x;
    R(0x0E) = 2u;
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x87u;
        O(MM5_O_TYPE, y) = 0x55u;
        mm5_spawn_at(m, x, y, 0x9Du);
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 4u);
        R(0x0D) = y;
        mm5_speed_dir(m, y, (uint8_t)(((O(MM5_O_DIR, x) & 2u) << 2) + R(0x0E)), 0x40u);
        x = R(0x0F);
        R(0x0E) = (uint8_t)(R(0x0E) + 2u);
    } while (R(0x0E) != 8u);
    O(MM5_O_VARC, x) = 0x3Cu;
}

/* ---- type $41 (bank $05 $A414): the background's scroll ($78/$79) ---------- */

/* $05A414: at his X; the split set once ($9B $40, $99 4); the far
 * background's scroll ($78 by 3.00, $79 by 5.00 a frame, less or more his
 * speed as Left/Right is held: $16). */
static void scenery(Mm5Machine *m, uint8_t x)
{
    unsigned s;
    O(MM5_O_XLO, x) = R(0x0330);
    O(MM5_O_XHI, x) = R(0x0348);
    if (R(0x99) == 0u) {
        R(0x78) = 0u;
        R(0x79) = 0u;
        R(0x7A) = 0x0Fu;
        R(0x9B) = 0x40u;
        R(0x99) = 4u;
    }
    R(0x00) = 0u;
    R(0x01) = 3u;
    R(0x02) = 0u;
    R(0x03) = 5u;
    if (R(0x16) & 3u) {
        uint8_t fr = R(0x03A8), sp = R(0x03C0);
        if (!(R(0x16) & 1u)) {
            unsigned b = R(0x00) < fr;
            R(0x00) = (uint8_t)(R(0x00) - fr);
            R(0x01) = (uint8_t)(R(0x01) - sp - b);
            b = R(0x02) < fr;
            R(0x02) = (uint8_t)(R(0x02) - fr);
            R(0x03) = (uint8_t)(R(0x03) - sp - b);
        } else {
            s = (unsigned)R(0x00) + fr;
            R(0x00) = (uint8_t)s;
            R(0x01) = (uint8_t)(R(0x01) + sp + (s >> 8));
            s = (unsigned)R(0x02) + fr;
            R(0x02) = (uint8_t)s;
            R(0x03) = (uint8_t)(R(0x03) + sp + (s >> 8));
        }
    }
    s = (unsigned)O(MM5_O_VARA, x) + R(0x00);
    O(MM5_O_VARA, x) = (uint8_t)s;
    R(0x78) = (uint8_t)(R(0x78) + R(0x01) + (s >> 8));
    s = (unsigned)O(MM5_O_VARB, x) + R(0x02);
    O(MM5_O_VARB, x) = (uint8_t)s;
    R(0x79) = (uint8_t)(R(0x79) + R(0x03) + (s >> 8));
}

/* ---- type $04 (bank $0A $A676): the ride he drops onto (state 9) ------------ */

static void ride(Mm5Machine *m, uint8_t x)
{
    if (mm5_touch(m, x)) { return; }
    if (O(MM5_O_YLO, x) < R(0x0378)) { return; }
    R(0x30) = 9u;
    R(0x0330) = O(MM5_O_XLO, x);
    R(0x0378) = O(MM5_O_YLO, x);
    R(0x0528) = (uint8_t)(R(0x0528) | 0x10u);
    mm5_slot_delete(m, x);
}

/* ---- Charge Man (type $6B, bank $06 $A1F8), his coal $6C, his smoke $6D ----- */

static void charge_walk(Mm5Machine *m, uint8_t x);

/* $06A383: the coal thrown; all fallen (frame $0B), at $0E back to the
 * start. */
static void charge_throw2(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_FRAME, x) < 0x0Bu) {
        O(MM5_O_TIMER, x) = 0u;
        for (y = 0x17u; y >= 7u; --y) {
            if (O(MM5_O_TYPE, y) == 0x6Cu) { return; }
        }
        O(MM5_O_FRAME, x) = 0x0Bu;
    }
    if (O(MM5_O_FRAME, x) != 0x0Eu || O(MM5_O_TIMER, x) != 2u) { return; }
    mm5_handler(m, x, 0xA1F8u);
    mm5_anim_set(m, x, 0x19u);
    HIT(x) = 0xC0u;
}

/* $06A33F: the throw: at frame $0A his coal up ($6C). */
static void charge_throw(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_FRAME, x) != 0x0Au) { return; }
    mm5_handler(m, x, 0xA383u);
    mm5_sfx(m, 0x42u, x);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x6Cu;
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x3Au);
    mm5_spawn_offset(m, x, y, 0x1Eu);
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_YSPEED, y) = 8u;
    charge_throw2(m, x);
}

static void charge_rush(Mm5Machine *m, uint8_t x);

/* $06A300: walking at him ($78 frames, turned to him every $2D); then
 * (at random, $E6 less $E4 and the carry) the rush or the throw. */
static void charge_walking(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARC, x) == 0u) {
        uint8_t a = (uint8_t)(R(0xE6) - R(0xE4) - (m->carry ? 0u : 1u));
        if ((a & 3u) == 0u) { charge_rush(m, x); return; }
        mm5_handler(m, x, 0xA33Fu);
        mm5_anim_set(m, x, 0x1Du);
        HIT(x) = 0x80u;
        return;
    }
    if (--O(MM5_O_VARD, x) == 0u) {
        O(MM5_O_VARD, x) = 0x2Du;
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
    }
    if (!mm5_move_dir_x_probe(m, x, 0x1Eu)) { return; }
    mm5_turn(m, x);
}

/* $06A2D3: the rest ($0480), then walking. */
static void charge_walk(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARB, x) != 0u) {
        if (--O(MM5_O_VARB, x) != 0u) { return; }
    }
    O(MM5_O_XSFRAC, x) = 0x33u;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_VARC, x) = 0x78u;
    O(MM5_O_VARD, x) = 0x2Du;
    mm5_anim_set(m, x, 0x1Au);
    mm5_handler(m, x, 0xA300u);
    charge_walking(m, x);
}

/* $06A22B: the rush: its wind-up (timer 6), then at 3.00 for a third of
 * the distance ($FF207), smoke puffs ($6D) as he goes; over, a rest. */
static void charge_rushing(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (O(MM5_O_ANIM, x) == 0x1Bu) {
        if (O(MM5_O_TIMER, x) != 6u) { return; }
        mm5_anim_set(m, x, 0x1Cu);
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
        O(MM5_O_XSFRAC, x) = 0u;
        O(MM5_O_XSPEED, x) = 3u;
        HIT(x) = 0x80u;
        R(0x00) = mm5_distance_to_player(m, x, &c);
        R(0x01) = 3u;
        mm5_divide8(m);
        O(MM5_O_VARB, x) = R(0x02);
        if (O(MM5_O_VARB, x) == 0u) { ++O(MM5_O_VARB, x); }
    }
    if (mm5_move_dir_x_probe(m, x, 0x1Eu)) { mm5_turn(m, x); }   /* $06A272 */
    if (--O(MM5_O_VARB, x) == 0u) {
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);       /* $06A2AB */
        mm5_anim_set(m, x, 0x19u);
        O(MM5_O_VARB, x) = 0x1Cu;
        mm5_handler(m, x, 0xA2D3u);
        HIT(x) = 0xC0u;
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        m->carry = 0;                                  /* (after $FEC30) */
        charge_walk(m, x);
        return;
    }
    if ((O(MM5_O_FRAME, x) | O(MM5_O_TIMER, x)) != 0u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0u;
    O(MM5_O_LIFE, y) = 0u;
    O(MM5_O_TYPE, y) = 0x6Du;
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x3Au);
    mm5_spawn_offset(m, x, y, 0x21u);
}

/* $06A21C */
static void charge_rush(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0xA22Bu);
    mm5_anim_set(m, x, 0x1Bu);
    charge_rushing(m, x);
}

/* $06A1F8: near him ($3D), walking; else a wait ($0468), then the rush. */
static void charge_man(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (mm5_distance_to_player(m, x, &c) < 0x3Du) {
        m->carry = 0;                                  /* (its CMP #$3D) */
        charge_walk(m, x);
        return;
    }
    if (O(MM5_O_VARA, x) == 0u) {
        mm5_anim_set(m, x, 0x19u);
        O(MM5_O_VARA, x) = 0x1Eu;
    }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    charge_rush(m, x);
}

/* $06A43A: a piece of coal falling. */
static void coal_fall(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
}

/* $06A3C5 (type $6C): his coal up off the screen; after $1C frames three
 * pieces fall from the top ($A43D the Xs, by $E4). */
static void coal(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (O(MM5_O_VARA, x) == 0u) {
        mm5_move_up_alt(m, x);
        if (O(MM5_O_YLO, x) >= 8u) { return; }
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 4u);
        O(MM5_O_VARA, x) = 0x1Cu;
    }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    a = (uint8_t)(R(0xE7) - R(0xE4) - (m->carry ? 0u : 1u));
    R(0xE4) = a;
    R(0x0E) = (uint8_t)(a & 7u);
    R(0x0E) = (uint8_t)((R(0x0E) << 1) + R(0x0E));
    R(0x0F) = x;
    R(0x0D) = 2u;
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x80u;
        O(MM5_O_LIFE, y) = 0u;
        O(MM5_O_TYPE, y) = 0x6Cu;
        mm5_spawn_at(m, x, y, 0x22u);
        mm5_hop_y(m, y);
        O(MM5_O_YLO, y) = 8u;
        O(MM5_O_XLO, y) = RD(0xA43Du + R(0x0E));
        mm5_handler(m, y, 0xA43Au);
        ++R(0x0E);
    } while (!(--R(0x0D) & 0x80u));
    mm5_slot_delete(m, x);
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_charge[] = {
    { 0x1Cu, 0x8FA0u, t19 },
    { 0x1Cu, 0x8FBDu, t19_drop },
    { 0x1Cu, 0x900Du, t19_go },
    { 0x1Cu, 0x9011u, t1a },
    { 0x1Du, 0xA832u, t1d },
    { 0x05u, 0xA414u, scenery },
    { 0x0Au, 0xA676u, ride },
    { 0x06u, 0xA1F8u, charge_man },
    { 0x06u, 0xA21Cu, charge_rush },
    { 0x06u, 0xA22Bu, charge_rushing },
    { 0x06u, 0xA2D3u, charge_walk },
    { 0x06u, 0xA300u, charge_walking },
    { 0x06u, 0xA33Fu, charge_throw },
    { 0x06u, 0xA383u, charge_throw2 },
    { 0x06u, 0xA3C5u, coal },
    { 0x06u, 0xA43Au, coal_fall },
};

int mm5_charge_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_charge, sizeof k_charge / sizeof k_charge[0], m, x, bank, h);
}
