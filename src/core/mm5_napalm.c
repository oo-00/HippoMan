/* mm5_napalm.c -- the routines of Napalm Man's stage's enemies and Napalm
 * Man (docs/MM456_PORT_PLAN.md, Q5): bank $1C $8xxx, bank $1D, bank $0A
 * (the tank) and bank $08, transcribed.  Dispatched by handler from
 * mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* ---- type $1B: the cannon that rises and fires ($1C8B61), its shell $1C ---- */

static void t1b_turn(Mm5Machine *m, uint8_t x);
static void t1b_fire(Mm5Machine *m, uint8_t x);

/* $1C8B61: down; after $0468 frames, him within $50 across and $20 high:
 * rising. */
static void t1b(Mm5Machine *m, uint8_t x);

/* $1C8C3E: its frames ($8CB0 the Y step, $8CB6 the box): at 3 a shell
 * (type $1C); at 5 down again. */
static void t1b_shoot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    y = O(MM5_O_FRAME, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + RD(0x8CB0u + y));
    HIT(x) = RD(0x8CB6u + y);
    if (y == 5u) {
        mm5_anim_set(m, x, 0x43u);
        mm5_handler(m, x, 0x8B61u);
        O(MM5_O_VARA, x) = 0x3Cu;
        return;
    }
    if (y != 3u) { return; }
    mm5_sfx(m, 0x3Cu, x);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    O(MM5_O_TYPE, y) = 0x1Cu;
    HIT(y) = 0xC1u;
    O(MM5_O_LIFE, y) = 1u;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 2u);
    mm5_spawn_offset(m, x, y, 0x46u);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 2u;
    O(MM5_O_VARB, x) = y;
}

/* $1C8C0D: he is in front: its firing pose; its last shell gone, the
 * shot. */
static void t1b_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_ANIM, x) != 0x45u) {
        mm5_anim_set(m, x, 0x45u);
        HIT(x) = 0xD5u;
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
    }
    O(MM5_O_TIMER, x) = 0u;
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) == 0x1Cu) { return; }
    mm5_handler(m, x, 0x8C3Eu);
    t1b_shoot(m, x);
}

/* $1C8BED: turning about (its frames 1-3). */
static void t1b_turning(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    if (O(MM5_O_FRAME, x) == 3u) { mm5_handler(m, x, 0x8BB7u); return; }
    if (O(MM5_O_FRAME, x) != 1u) { return; }
    mm5_turn(m, x);
}

/* $1C8BB7: up: he behind it, it turns; in front, it fires. */
static void t1b_turn(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x01) = O(MM5_O_DIR, x);
    mm5_face_player(m, x);
    y = O(MM5_O_DIR, x);
    O(MM5_O_DIR, x) = R(0x01);
    if (y == R(0x01)) { t1b_fire(m, x); return; }
    mm5_handler(m, x, 0x8BEDu);
    if (O(MM5_O_ANIM, x) != 0x44u) {
        mm5_anim_set(m, x, 0x44u);
        HIT(x) = 0x94u;
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
    }
    t1b_turning(m, x);
}

/* $1C8B8D: rising, 4 a step to its frame 2. */
static void t1b_rise(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    if (O(MM5_O_FRAME, x) != 2u) {
        ++HIT(x);
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
        return;
    }
    mm5_handler(m, x, 0x8BB7u);
    mm5_anim_set(m, x, 0x45u);
    t1b_turn(m, x);
}

static void t1b(Mm5Machine *m, uint8_t x)
{
    int c;
    O(MM5_O_TIMER, x) = 0u;
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    if (mm5_distance_to_player(m, x, &c) >= 0x50u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x20u) { return; }
    mm5_handler(m, x, 0x8B8Du);
    HIT(x) = 0xD3u;
    t1b_rise(m, x);
}

/* ---- type $21: the flier that fires eight ways ($1C933E), its shot $55 ------ */

/* $1C9417: every 8 frames its look turned to him ($0480 = the angle / 2,
 * $9447 the animation; facing by $ED4B). */
static void t21_look(Mm5Machine *m, uint8_t x)
{
    uint8_t a = O(MM5_O_VARD, x)++, y;
    if (a & 7u) { return; }
    y = mm5_angle_to_player(m, x);
    O(MM5_O_VARB, x) = (uint8_t)(y >> 1);
    R(0x0F) = O(MM5_O_DIR, x);
    O(MM5_O_DIR, x) = RD(0xED4Bu + y);
    mm5_face_dir(m, x);
    O(MM5_O_DIR, x) = R(0x0F);
    O(MM5_O_ANIM, x) = RD(0x9447u + O(MM5_O_VARB, x));
}

static void t21_fly(Mm5Machine *m, uint8_t x);

/* $1C9348: aimed at him, $28 frames of flight. */
static void t21_aim(Mm5Machine *m, uint8_t x)
{
    mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x18u);
    mm5_handler(m, x, 0x9360u);
    O(MM5_O_VARA, x) = 0x28u;
    t21_fly(m, x);
}

/* $1C93F5: back to its height ($40), then aimed again. */
static void t21_back(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    t21_look(m, x);
    mm5_move_dir_y(m, x);
    a = (uint8_t)(O(MM5_O_YLO, x) - 0x40u);
    if (O(MM5_O_YLO, x) < 0x40u) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    if (a >= 8u) { return; }
    mm5_handler(m, x, 0x9348u);
}

/* $1C9360: flying; every 8 frames a shot the way it looks ($944F-$9477);
 * its flight over, back to its height. */
static void t21_fly(Mm5Machine *m, uint8_t x)
{
    uint8_t y, k;
    mm5_move_keep(m, x);
    if (O(MM5_O_VARC, x) != 0u) { --O(MM5_O_VARC, x); return; }
    t21_look(m, x);
    y = O(MM5_O_VARF, x);
    if (O(MM5_O_TYPE, y) != 0x55u) {
        y = mm5_free_y(m);
        if (!m->carry) {
            R(0x0F) = x;
            HIT(y) = 0x86u;
            O(MM5_O_TYPE, y) = 0x55u;
            O(MM5_O_VARF, x) = y;
            k = O(MM5_O_VARB, x);
            O(MM5_O_YSFRAC, y) = RD(0x946Fu + k);
            O(MM5_O_YSPEED, y) = RD(0x9477u + k);
            O(MM5_O_XSFRAC, y) = RD(0x945Fu + k);
            O(MM5_O_XSPEED, y) = RD(0x9467u + k);
            O(MM5_O_DIR, y) = RD(0x9457u + k);
            R(0x10) = RD(0x944Fu + k);
            mm5_spawn_offset(m, x, y, (uint8_t)(O(MM5_O_ANIM, x) + 3u));
            O(MM5_O_VARC, x) = 8u;
            O(MM5_O_VARD, x) = 0u;
            return;
        }
    }
    if (--O(MM5_O_VARA, x) != 0u) { return; }          /* $1C93CB */
    mm5_handler(m, x, 0x93F5u);
    O(MM5_O_YSFRAC, x) = 0x66u;
    O(MM5_O_YSPEED, x) = 2u;
    O(MM5_O_DIR, x) = 8u;
    if (O(MM5_O_YLO, x) < 0x40u) { O(MM5_O_DIR, x) = 4u; }
    t21_back(m, x);
}

/* $1C933E: a second's wait ($04C8). */
static void t21(Mm5Machine *m, uint8_t x)
{
    ++O(MM5_O_VARE, x);
    if (O(MM5_O_VARE, x) != 0x3Cu) { return; }
    t21_aim(m, x);
}

/* ---- type $16: the one that jumps at him ($1C96D6) --------------------------- */

static void t16_air(Mm5Machine *m, uint8_t x);

/* $1C974E: a jump. */
static void t16_jump(Mm5Machine *m, uint8_t x)
{
    mm5_sfx(m, 0x45u, x);
    mm5_handler(m, x, 0x96FCu);
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 4u;
    mm5_anim_set(m, x, 0x37u);
    HIT(x) = 0xF1u;
    O(MM5_O_VARA, x) = 0u;
    O(MM5_O_VARC, x) = 0u;
    O(MM5_O_VARD, x) = 0u;
}

/* $1C96FC: in the air ($0468 set by touching him, $0498 by a wall); landed,
 * at frame 3 another jump, or a rest of $5A. */
static void t16_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Eu;
    if (!mm5_touch(m, x)) { O(MM5_O_VARA, x) = 0xFFu; }
    if (!mm5_fall(m, x, &y)) {
        if (!mm5_move_dir_x_probe(m, x, 0x24u)) { return; }
        ++O(MM5_O_VARC, x);
        mm5_turn(m, x);
        return;
    }
    if (O(MM5_O_ANIM, x) != 0x38u) {
        mm5_anim_set(m, x, 0x38u);
        HIT(x) = 0xCBu;
    }
    if (O(MM5_O_FRAME, x) != 3u) { return; }
    if (O(MM5_O_VARC, x) != 0u || O(MM5_O_VARA, x) == 0u) { t16_jump(m, x); return; }
    mm5_handler(m, x, 0x96D6u);
    O(MM5_O_VARB, x) = 0x5Au;
    mm5_anim_set(m, x, 0x49u);
}

/* $1C96D6: resting ($0480); him near (or B pressed), a jump. */
static void t16(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARB, x) != 0u) { --O(MM5_O_VARB, x); return; }
    if (!(R(0x14) & 0x40u)) {
        if (mm5_distance_to_player(m, x, &c) >= 0x5Au) { return; }
        if (mm5_vdistance_to_player(m, x, &c) >= 0x32u) { return; }
    }
    t16_jump(m, x);
    t16_air(m, x);
}

/* ---- type $24: the nest ($1C977D) and what rises from it, $25 --------------- */

static void t24(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    int c;
    if (O(MM5_O_TYPE, y) == 0x25u) { return; }
    if (mm5_distance_to_player(m, x, &c) >= 0x20u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0xD0u;
    O(MM5_O_LIFE, y) = 0x0Au;
    O(MM5_O_TYPE, y) = 0x25u;
    mm5_spawn_at(m, x, y, 0x4Fu);
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_YSPEED, y) = 5u;
    O(MM5_O_VARA, y) = 0x19u;
    O(MM5_O_VARB, x) = y;
}

/* $1C97F2: falling. */
static void t25_fall(Mm5Machine *m, uint8_t x)
{
    mm5_move_down_alt(m, x);
}

/* $1C97BB: rising $19 frames, opening; at frame 2 (timer $0A) falling. */
static void t25(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) {
        O(MM5_O_TIMER, x) = 0u;
        mm5_move_up_alt(m, x);
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        O(MM5_O_FRAME, x) = 1u;
        return;
    }
    if (O(MM5_O_FRAME, x) != 2u || O(MM5_O_TIMER, x) != 0x0Au) { return; }
    mm5_anim_set(m, x, 0x51u);
    O(MM5_O_YSPEED, x) = 1u;
    mm5_handler(m, x, 0x97F2u);
    mm5_move_down_alt(m, x);
}

/* ---- type $5A: the rolling bomb ($1DA498) and its pieces $5B ---------------- */

/* $1DA498: rolling; at a wall it bursts in three pieces about its angle to
 * him; shot (not by Gyro Attack), hurt, and killed four pieces ($A543). */
static void t5a(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (mm5_move_dir_x_probe(m, x, 0x0Eu)) {
        R(0x0F) = (uint8_t)((mm5_angle_to_player(m, x) - 1u) & 0x0Fu);   /* $1DA089 */
        R(0x0E) = 1u;
        R(0x0D) = x;
        ++R(0x0E);
        mm5_burst(m, x);
        mm5_sfx(m, 0x2Bu, x);
        do {
            y = mm5_free_y(m);
            if (m->carry) { return; }
            HIT(y) = 0x87u;
            O(MM5_O_TYPE, y) = 0x5Bu;
            mm5_spawn_at(m, x, y, (uint8_t)(0x82u - R(0x0E)));
            mm5_speed_dir(m, y, R(0x0F), 8u);
            x = R(0x0D);
            R(0x0F) = (uint8_t)((R(0x0F) + 1u) & 0x0Fu);
        } while (!(--R(0x0E) & 0x80u));
        return;
    }
    HIT(x) = 0xA2u;
    if (R(0x32) == 7u) { HIT(x) = 0xE2u; return; }
    if (mm5_shot_hits(m, x)) { return; }
    R(0x00) = 0x40u;
    mm5_shot_hit(m, x);
    if (O(MM5_O_TYPE, x) == 0x5Au) { return; }
    R(0x0D) = 0x0Eu;
    R(0x0E) = 3u;
    R(0x0F) = x;
    for (;;) {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x87u;
        O(MM5_O_TYPE, y) = 0x5Bu;
        a = (uint8_t)(R(0x0E) + ((O(MM5_O_FLAGS, x) & 0x20u) ? 3u : 0u));
        mm5_spawn_at(m, x, y, RD(0xA543u + a));
        mm5_speed_dir(m, y, R(0x0D), 8u);
        x = R(0x0F);
        --R(0x0E);
        R(0x0D) = (uint8_t)(R(0x0D) - 4u);
        if (R(0x0D) & 0x80u) { return; }
    }
}

/* $1DA54A (type $5B): a piece, straight. */
static void t5b(Mm5Machine *m, uint8_t x)
{
    mm5_move_keep(m, x);
}

/* ---- type $59: the shielded gunner ($1DA9E0) and its homing shots $62 ------- */

/* $1DA9E0: its shield ($AAB0 by weapon: shots count only from the one
 * that gets through), hit from $18 above; firing homing shots (two at
 * most). */
static void t59(Mm5Machine *m, uint8_t x)
{
    uint8_t py, ph, y;
    int c;
    HIT(x) = (uint8_t)((HIT(x) & 0xBFu) | RD(0xAAB0u + R(0x32)));
    py = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = (uint8_t)(py - 0x18u);
    ph = HIT(x);
    HIT(x) = 0xC1u;
    c = mm5_shot_hits(m, x);
    HIT(x) = ph;
    O(MM5_O_YLO, x) = py;
    if (!c) {
        R(0x00) = 0x40u;
        mm5_shot_hit(m, x);
        return;
    }
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_ANIM, x) == 0x62u) {
        if (O(MM5_O_TIMER, x) != 3u) { return; }
        if (O(MM5_O_FRAME, x) == 3u) {
            HIT(x) = (uint8_t)((HIT(x) & 0xC0u) | 0x24u);
            return;
        }
        if (O(MM5_O_FRAME, x) == 0x0Fu) {
            y = mm5_free_y(m);
            if (m->carry) { return; }
            HIT(y) = 0xC5u;
            O(MM5_O_LIFE, y) = 1u;
            O(MM5_O_TYPE, y) = 0x62u;
            O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
            R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x1Eu);
            O(MM5_O_XSFRAC, y) = 0u;
            O(MM5_O_XSPEED, y) = 1u;
            mm5_spawn_offset(m, x, y, 0x87u);
            O(MM5_O_VARA, y) = 0x0Au;
            O(MM5_O_VARB, y) = x;
            O(MM5_O_VARC, y) = O(MM5_O_XHI, x);
            return;
        }
        if (O(MM5_O_FRAME, x) != 0x13u) { return; }
        mm5_anim_set(m, x, 0x61u);
    }
    R(0x00) = 0u;                                      /* $1DAA3C */
    for (y = 0x17u; y >= 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0x62u) { ++R(0x00); }
    }
    if (R(0x00) >= 2u) { return; }
    HIT(x) = (uint8_t)((HIT(x) & 0xC0u) | 0x25u);
    mm5_anim_set(m, x, 0x62u);
}

/* $1DAABD (type $62): gone with its gunner or its screen; else a step
 * of its heading every $0A frames ($AAF3 flags, $AB03 animation). */
static void t62(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x59u || O(MM5_O_VARC, x) != O(MM5_O_XHI, y)) { mm5_burst(m, x); return; }
    mm5_move_keep(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 0x0Au;
    y = mm5_home_turn(m, x);
    O(MM5_O_FLAGS, x) = RD(0xAAF3u + y);
    O(MM5_O_ANIM, x) = RD(0xAB03u + y);
    mm5_speed_dir(m, x, y, 0x20u);
}

/* ---- type $40: the tank drawn in the background (bank $0A $A4E4) ------------ */

/* $0AA64B: its turret (the slot in $0498) at its X + $10. */
static void tank_turret(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARC, x);
    unsigned s = (unsigned)O(MM5_O_XLO, x) + 0x10u;
    O(MM5_O_XLO, y) = (uint8_t)s;
    O(MM5_O_XHI, y) = (uint8_t)(O(MM5_O_XHI, x) + (s >> 8));
    if (O(MM5_O_ANIM, x) == 0u) { return; }
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 2u);
    HIT(y) = 0x59u;
}

/* $0AA63C: kept at the screen's X + $E4. */
static void tank_hold(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(0xFC) + 0xE4u;
    O(MM5_O_XLO, x) = (uint8_t)s;
    O(MM5_O_XHI, x) = (uint8_t)(R(0xF9) + (s >> 8));
    tank_turret(m, x);
}

/* $0AA5F2: coming back in: its colours faded up every 4 frames ($A672
 * less $0480); then rolling again. */
static void tank_fade(Mm5Machine *m, uint8_t x)
{
    int y;
    if (R(0x9D) & 3u) { tank_hold(m, x); return; }
    for (y = 3; y >= 0; --y) {
        uint8_t a = RD(0xA672u + (unsigned)y);
        a = a < O(MM5_O_VARB, x) ? 0x0Fu : (uint8_t)(a - O(MM5_O_VARB, x));
        R(0x060Cu + (unsigned)y) = a;
        R(0x062Cu + (unsigned)y) = a;
    }
    R(0x18) = 0xFFu;
    {
        unsigned b = O(MM5_O_VARB, x) < 0x10u;
        O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) - 0x10u);
        if (!b) { tank_hold(m, x); return; }
    }
    mm5_anim_set(m, x, 0x83u);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    mm5_handler(m, x, 0xA51Au);
    O(MM5_O_LIFE, x) = 3u;
    HIT(x) = 0xA8u;
    tank_hold(m, x);
}

/* $0AA5D0: gone ($0468 frames), till he is left of $C0 on the screen. */
static void tank_gone(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { tank_hold(m, x); return; }
    }
    if ((uint8_t)(R(0x0330) - R(0xFC)) >= 0xC0u) { tank_hold(m, x); return; }
    mm5_handler(m, x, 0xA5F2u);
    R(0x78) = 0u;
    tank_fade(m, x);
}

/* $0AA51A: rolling left, its screen X the split's scroll ($78 = $E4 less
 * it); shot to nothing, it stays (type $40), its colours black, a burst,
 * and it comes again. */
static void tank_roll(Mm5Machine *m, uint8_t x)
{
    uint8_t a, k438, kc, y;
    unsigned b;
    int i;
    mm5_move_left(m, x);
    b = O(MM5_O_XLO, x) < R(0xFC);
    a = (uint8_t)(O(MM5_O_XHI, x) - R(0xF9) - b);
    if (a != 0u) {
        if ((unsigned)O(MM5_O_XHI, x) >= (unsigned)R(0xF9) + b) {
            if (--O(MM5_O_XHI, x) == 0u) { ++O(MM5_O_XHI, x); }
        } else {
            ++O(MM5_O_XHI, x);
        }
    }
    R(0x00) = (uint8_t)(O(MM5_O_XLO, x) - R(0xFC));
    R(0x78) = (uint8_t)(0xE4u - R(0x00));
    tank_turret(m, x);
    if (mm5_shot_hits(m, x)) { return; }
    R(0x00) = 0x40u;
    k438 = R(0x0438u + x);
    kc = O(MM5_O_VARC, x);
    mm5_shot_hit(m, x);
    O(MM5_O_VARC, x) = kc;
    R(0x0438u + x) = k438;
    if (O(MM5_O_TYPE, x) == 0x40u) { return; }
    O(MM5_O_TYPE, x) = 0x40u;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 4u);
    for (i = 3; i >= 0; --i) {
        R(0x060Cu + (unsigned)i) = 0x0Fu;
        R(0x062Cu + (unsigned)i) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    y = mm5_free_y(m);
    if (!m->carry) {
        unsigned s;
        mm5_spawn_at(m, x, y, 0x42u);
        O(MM5_O_TYPE, y) = 0x2Fu;
        HIT(y) = 0u;
        s = (unsigned)O(MM5_O_XLO, y) + 0x10u;
        O(MM5_O_XLO, y) = (uint8_t)s;
        O(MM5_O_XHI, y) = (uint8_t)(O(MM5_O_XHI, y) + (s >> 8));
    }
    y = O(MM5_O_VARC, x);                              /* $0AA5A8 */
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) & 0xFDu);
    HIT(y) = 0u;
    mm5_anim_set(m, x, 0u);
    O(MM5_O_VARA, x) = 0x78u;
    O(MM5_O_VARB, x) = 0x30u;
    mm5_handler(m, x, 0xA5D0u);
}

/* $0AA4E4: the split set ($9B $90, $99 3), its turret made. */
static void tank(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x78) = 0u;
    R(0x9B) = 0x90u;
    R(0x99) = 3u;
    mm5_handler(m, x, 0xA51Au);
    y = mm5_free_y(m);
    if (!m->carry) {
        mm5_spawn_at(m, x, y, 0x62u);
        O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 8u);
        O(MM5_O_TYPE, y) = 1u;
        HIT(y) = 0x59u;
        O(MM5_O_VARC, x) = y;
    }
    tank_roll(m, x);
}

/* ---- Napalm Man (type $89, bank $08 $A000), his bombs $8B and shots $8A ----- */

static void napalm_air(Mm5Machine *m, uint8_t x);

/* $08A152: no bomb of his out: a hop at him. */
static void napalm_hop(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    for (y = 0x17u; y >= 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0x8Bu) { return; }
    }
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    mm5_anim_set(m, x, 0x33u);
    O(MM5_O_VARA, x) = 1u;
    mm5_handler(m, x, 0xA0ACu);
    R(0x01) = mm5_distance_to_player(m, x, &c);
    mm5_jump_at(m, x, 0u);
}

/* $08A0E0: the bombs' pose: at frame 0 two bombs (type $8B, arced at him;
 * the second shorter within $20), at 2 the hop. */
static void napalm_bombs(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    if (O(MM5_O_FRAME, x) != 0u) {
        if (O(MM5_O_FRAME, x) != 2u) { return; }
        mm5_handler(m, x, 0xA152u);
        mm5_anim_set(m, x, 0x32u);
        return;
    }
    R(0x0F) = x;
    R(0x0E) = 1u;
    R(0x0D) = (uint8_t)((O(MM5_O_DIR, x) & 2u) + 0x48u);
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x85u;
        O(MM5_O_TYPE, y) = 0x8Bu;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x10) = (uint8_t)(R(0x0D) + R(0x0E));
        mm5_spawn_offset(m, x, y, 0x36u);
        a = mm5_distance_to_player(m, y, &c);
        if (a >= 0x20u && R(0x0E) == 0u) { a = (uint8_t)(a - 0x20u); }
        mm5_catapult(m, y, 0u, a);
        x = R(0x0F);
    } while (!(--R(0x0E) & 0x80u));
}

/* $08A0AC: in the air; landed (frame 2), standing again after 8. */
static void napalm_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    if (O(MM5_O_FRAME, x) != 2u) {
        O(MM5_O_TIMER, x) = 0u;
        if (!mm5_fall(m, x, &y)) {
            (void)mm5_move_dir_x_probe(m, x, 0x1Eu);
            return;
        }
        O(MM5_O_FRAME, x) = 2u;
    }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_handler(m, x, 0xA000u);
}

/* $08A05B: his shots: at frame 5 one (type $8A); at $0B, three rounds
 * done, a rest ($04B0). */
static void napalm_shots(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 2u) { return; }
    if (O(MM5_O_FRAME, x) == 5u) {
        R(0x0F) = x;
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0xA3u;
        O(MM5_O_TYPE, y) = 0x8Au;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x46u);
        mm5_spawn_offset(m, x, y, 0x39u);
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 3u;
        return;
    }
    if (O(MM5_O_FRAME, x) != 0x0Bu) { return; }
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    O(MM5_O_VARD, x) = 0x0Au;
    mm5_anim_set(m, x, 0x32u);
}

/* $08A02D: firing, facing him; after the rest ($04B0), a hop at him. */
static void napalm_fire(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARD, x) == 0u) { napalm_shots(m, x); return; }
    if (--O(MM5_O_VARD, x) != 0u) { return; }
    mm5_handler(m, x, 0xA0ACu);
    R(0x01) = (uint8_t)(mm5_distance_to_player(m, x, &c) >> 1);
    mm5_jump_at(m, x, 2u);
    mm5_anim_set(m, x, 0x33u);
    napalm_air(m, x);
}

/* $08A000: near him ($50), the bombs; else his shots. */
static void napalm_man(Mm5Machine *m, uint8_t x)
{
    int c;
    if (mm5_distance_to_player(m, x, &c) < 0x50u) {
        mm5_anim_set(m, x, 0x35u);
        mm5_handler(m, x, 0xA0E0u);
        napalm_bombs(m, x);
        return;
    }
    mm5_anim_set(m, x, 0x34u);                        /* $08A019 */
    mm5_handler(m, x, 0xA02Du);
    O(MM5_O_VARB, x) = 3u;
    napalm_fire(m, x);
}

/* $08A18D (type $8A): his shot, straight; touching him, a burst. */
static void napalm_shot(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (mm5_touch(m, x)) { return; }
    mm5_slot_delete(m, x);
    HIT(x) = 0x80u;
    O(MM5_O_TYPE, x) = 0x8Cu;
    mm5_anim_set(m, x, 0x42u);
}

/* $08A1AA (type $8B): his bomb, arcing; landed or touching him, it
 * explodes (type $BC). */
static void napalm_bomb(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x13u;
    if (!mm5_fall(m, x, &y)) {
        (void)mm5_move_dir_x_probe(m, x, 0x1Au);
        if (mm5_touch(m, x)) { return; }
    }
    mm5_slot_delete(m, x);
    HIT(x) = 0x8Bu;
    O(MM5_O_TYPE, x) = 0xBCu;
    mm5_anim_set(m, x, 0x42u);
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_napalm[] = {
    { 0x1Cu, 0x8B61u, t1b },
    { 0x1Cu, 0x8B8Du, t1b_rise },
    { 0x1Cu, 0x8BB7u, t1b_turn },
    { 0x1Cu, 0x8BEDu, t1b_turning },
    { 0x1Cu, 0x8C3Eu, t1b_shoot },
    { 0x1Cu, 0x933Eu, t21 },
    { 0x1Cu, 0x9348u, t21_aim },
    { 0x1Cu, 0x9360u, t21_fly },
    { 0x1Cu, 0x93F5u, t21_back },
    { 0x1Cu, 0x96D6u, t16 },
    { 0x1Cu, 0x96FCu, t16_air },
    { 0x1Cu, 0x977Du, t24 },
    { 0x1Cu, 0x97BBu, t25 },
    { 0x1Cu, 0x97F2u, t25_fall },
    { 0x1Du, 0xA498u, t5a },
    { 0x1Du, 0xA54Au, t5b },
    { 0x1Du, 0xA9E0u, t59 },
    { 0x1Du, 0xAABDu, t62 },
    { 0x0Au, 0xA4E4u, tank },
    { 0x0Au, 0xA51Au, tank_roll },
    { 0x0Au, 0xA5D0u, tank_gone },
    { 0x0Au, 0xA5F2u, tank_fade },
    { 0x08u, 0xA000u, napalm_man },
    { 0x08u, 0xA02Du, napalm_fire },
    { 0x08u, 0xA0ACu, napalm_air },
    { 0x08u, 0xA0E0u, napalm_bombs },
    { 0x08u, 0xA152u, napalm_hop },
    { 0x08u, 0xA18Du, napalm_shot },
    { 0x08u, 0xA1AAu, napalm_bomb },
};

int mm5_napalm_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_napalm, sizeof k_napalm / sizeof k_napalm[0], m, x, bank, h);
}
