/* mm5_stone.c -- the routines of Stone Man's stage's enemies and Stone Man
 * (docs/MM456_PORT_PLAN.md, Q5): bank $1C $8xxx, bank $1D and bank $06,
 * transcribed.  Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* ---- the puffs' makers, types $8C and $2F ($1C9066) ------------------------ */

/* $1C9075: two puffs (type 1) every other frame, nine in all, placed by
 * $0480 ($EB62 offsets $10 on). */
static void t8c_run(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARB, x) == 9u) { return; }
    if (O(MM5_O_VARA, x) == 0u) {
        R(0x0E) = 0u;
    } else {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        R(0x0E) = 1u;
    }
    R(0x0F) = x;
    O(MM5_O_VARA, x) = 2u;
    do {
        y = mm5_free_y(m);
        if (!m->carry) {
            O(MM5_O_TYPE, y) = 1u;
            HIT(y) = 0u;
            O(MM5_O_LIFE, y) = 0u;
            R(0x10) = (uint8_t)(O(MM5_O_VARB, x) + 0x10u);
            mm5_spawn_offset(m, x, y, 0x42u);
        }
        ++O(MM5_O_VARB, x);
    } while (!(--R(0x0E) & 0x80u));
}

static void t8c(Mm5Machine *m, uint8_t x)
{
    mm5_sfx(m, 0x2Bu, x);
    mm5_handler(m, x, 0x9075u);
    t8c_run(m, x);
}

/* $1DA56C: slot x a burst of puffs (type $2F). */
static void burst_puffs(Mm5Machine *m, uint8_t x)
{
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 0x2Fu;
    mm5_anim_set(m, x, 0x42u);
}

/* ---- type $2B: the Met under its helmet ($1C9950) --------------------------- */

/* $1C99CB: its helmet: a shot from in front of it turned away ($0408 bit 6
 * off), but for Gyro Attack ($32 = 7). */
static void t2b_shield(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned b, c;
    if (R(0x32) == 7u) { return; }
    if (mm5_shot_hits(m, x)) { return; }
    y = R(0x10);
    b = O(MM5_O_XLO, x) < O(MM5_O_XLO, y);
    c = (unsigned)O(MM5_O_XHI, x) >= (unsigned)O(MM5_O_XHI, y) + b;
    if (c) {
        if (O(MM5_O_FLAGS, x) & 0x20u) { return; }
    } else if (!(O(MM5_O_FLAGS, x) & 0x20u)) {
        return;
    }
    HIT(x) = (uint8_t)(HIT(x) & 0xBFu);
}

/* $1C996E: up: at frame 3 a shot (type $2C, $EB62 offset $0E/$0F); at 6,
 * down again. */
static void t2b_up(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    HIT(x) = (uint8_t)(HIT(x) | 0x40u);
    if (O(MM5_O_FRAME, x) == 6u) {
        if (O(MM5_O_TIMER, x) != 8u) { t2b_shield(m, x); return; }
        mm5_handler(m, x, 0x9950u);
        O(MM5_O_VARB, x) = 0u;
        return;
    }
    if (O(MM5_O_FRAME, x) != 3u || O(MM5_O_TIMER, x) != 8u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { t2b_shield(m, x); return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x2Cu;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x0Eu);
    mm5_spawn_offset(m, x, y, 0x57u);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 2u;
}

/* $1C9950: hidden, $78 frames; then up. */
static void t2b(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    ++O(MM5_O_VARB, x);
    if (O(MM5_O_VARB, x) != 0x78u) { t2b_shield(m, x); return; }
    O(MM5_O_FRAME, x) = 1u;
    mm5_handler(m, x, 0x996Eu);
    t2b_up(m, x);
}

/* $1C8DE2 (type $2C, and others): straight along. */
static void move_x(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
}

/* $1C8CBC (types $51, $55, $9F): straight, X and Y. */
static void move_xy(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
}

/* ---- type $50: the big Met ($1DA0B8) and its three small ones $C4 ---------- */

static void t50(Mm5Machine *m, uint8_t x);

/* $1DA0FB: up: shot, it bursts into three small ones; else at frame 3 its
 * three shots ($51, $FF470 rows by facing), at 8 down again. */
static void t50_up(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (!mm5_shot_hits(m, x)) {
        mm5_shot_delete(m, R(0x10));
        mm5_burst(m, x);
        R(0x0E) = 2u;
        do {
            y = mm5_free_y(m);
            if (m->carry) { return; }
            O(MM5_O_TYPE, y) = 0xC4u;
            HIT(y) = 0xC6u;
            O(MM5_O_LIFE, y) = 1u;
            mm5_spawn_at(m, x, y, 0x73u);
            O(MM5_O_VARA, y) = 0xF0u;
            O(MM5_O_DIR, y) = R(0x0E);
            mm5_hop_y(m, y);
            O(MM5_O_XSFRAC, y) = 0u;
            O(MM5_O_XSPEED, y) = 0u;
        } while (!(--R(0x0E) & 0x80u));
        return;
    }
    if (O(MM5_O_TIMER, x) != 4u) { return; }           /* $1DA13D */
    if (O(MM5_O_FRAME, x) == 3u) {
        R(0x0F) = x;                                   /* $1DA16D */
        R(0x0E) = 2u;
        R(0x0D) = (uint8_t)((O(MM5_O_DIR, x) & 2u) << 2);
        do {
            uint8_t k;
            y = mm5_free_y(m);
            if (m->carry) { return; }
            HIT(y) = 0x86u;
            O(MM5_O_TYPE, y) = 0x51u;
            mm5_spawn_at(m, x, y, 0x85u);
            k = y;
            R(0x0D) = (uint8_t)(R(0x0D) + 2u);
            mm5_speed_dir(m, k, R(0x0D), 0x18u);
            x = R(0x0F);
        } while (!(--R(0x0E) & 0x80u));
        return;
    }
    if (O(MM5_O_FRAME, x) != 8u) { return; }
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 3u);
    HIT(x) = 0x81u;
    O(MM5_O_VARA, x) = 0x3Cu;
    mm5_handler(m, x, 0xA0B8u);
}

/* $1DA0B8: down, facing him; after $0468 frames, within $50 across and
 * $14 high of him, up. */
static void t50(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARA, x) != 0u) {
        O(MM5_O_TIMER, x) = 0u;
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    O(MM5_O_TIMER, x) = 0u;
    if (mm5_distance_to_player(m, x, &c) >= 0x50u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x14u) { return; }
    O(MM5_O_FRAME, x) = 1u;
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 3u);
    HIT(x) = 0xC1u;
    mm5_handler(m, x, 0xA0FBu);
    t50_up(m, x);
}

/* $1DA1A4 (type $C4): a small Met hopping about, $0468 frames; on landing
 * a random hop ($A1DE-$A1E4); turned at walls. */
static void tc4(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x13u;
    if (--O(MM5_O_VARA, x) == 0u) { mm5_burst(m, x); return; }
    if (mm5_fall(m, x, &y)) {
        unsigned s = (unsigned)R(0xE6) + R(0xE7) + 1u;   /* (the carry the landing set) */
        R(0xE6) = (uint8_t)s;
        y = (uint8_t)(s & 1u);
        O(MM5_O_XSFRAC, x) = RD(0xA1E4u + y);
        O(MM5_O_YSFRAC, x) = RD(0xA1E0u + y);
        O(MM5_O_YSPEED, x) = RD(0xA1E2u + y);
        return;
    }
    if ((O(MM5_O_DIR, x) & 3u) == 0u) { return; }
    if (!mm5_move_dir_x_probe(m, x, 0x1Au)) { return; }
    mm5_turn(m, x);
}

/* ---- type $56: the one that dives at him ($1DA37A) and its shot $55 -------- */

static void t56_fly(Mm5Machine *m, uint8_t x);

/* $1DA3AB: flying at him again. */
static void t56_go(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARB, x) = 0u;
    mm5_handler(m, x, 0xA3BDu);
    mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x38u);
    t56_fly(m, x);
}

/* $1DA3EF: moved; every $78 frames a shot at him (type $55). */
static void t56_fly(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    R(0x0D) = mm5_angle_to_player(m, x);
    O(MM5_O_VARA, x) = 0x78u;
    R(0x0F) = x;
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x55u;
    mm5_spawn_at(m, x, y, 0x7Bu);
    O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + 8u);
    R(0x0E) = y;
    mm5_speed_dir(m, y, R(0x0D), 8u);
}

/* $1DA431: touched him: up, $3C frames. */
static void t56_up(Mm5Machine *m, uint8_t x)
{
    mm5_move_up_alt(m, x);
    if (--O(MM5_O_VARD, x) != 0u) { return; }
    t56_go(m, x);
}

/* $1DA3BD: flying; touching him, it rises; every $20 frames aimed again. */
static void t56_chase(Mm5Machine *m, uint8_t x)
{
    if (!mm5_touch(m, x)) {
        O(MM5_O_YSFRAC, x) = 0u;
        O(MM5_O_YSPEED, x) = 1u;
        mm5_handler(m, x, 0xA431u);
        O(MM5_O_VARD, x) = 0x3Cu;
        return;
    }
    ++O(MM5_O_VARB, x);
    if ((O(MM5_O_VARB, x) & 0x1Fu) == 0u) {
        mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x38u);
    }
    t56_fly(m, x);
}

/* $1DA37A: waiting ($78 frames), then opening: at frame 5, out. */
static void t56(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) {
        O(MM5_O_TIMER, x) = 0u;
        ++O(MM5_O_VARA, x);
        if (O(MM5_O_VARA, x) < 0x78u) { return; }
        O(MM5_O_FRAME, x) = 1u;
        mm5_sfx(m, 0x37u, x);
        return;
    }
    if (O(MM5_O_FRAME, x) != 5u || O(MM5_O_TIMER, x) != 3u) { return; }
    mm5_anim_set(m, x, 0x7Au);
    HIT(x) = 0xC1u;
    t56_go(m, x);
}

/* ---- type $63: the one that rolls at him ($1DA90A) -------------------------- */

/* $1DA944: rolling: at a wall it bursts. */
static void t63_roll(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    if (!mm5_fall(m, x, &y)) { return; }
    if (!mm5_move_dir_x_probe(m, x, 0x1Cu)) { return; }
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0x42u);
    O(MM5_O_TYPE, x) = 0x8Cu;
    HIT(x) = 0x8Bu;
}

/* $1DA90A: within $30 of him it drops (its animation $1E); landed, it
 * rolls at him. */
static void t63(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    int c;
    if (O(MM5_O_ANIM, x) != 0x1Eu) {
        if (mm5_distance_to_player(m, x, &c) >= 0x30u) { return; }
        ++O(MM5_O_ANIM, x);
        mm5_sfx(m, 0x3Bu, x);
    }
    if (!mm5_fall(m, x, &y)) { return; }
    mm5_anim_set(m, x, 0x1Fu);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xBFu);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    mm5_handler(m, x, 0xA944u);
    t63_roll(m, x);
}

/* ---- type $68 ($1DAB25): flies at him, aimed every 16 frames ----------------- */

static void t68(Mm5Machine *m, uint8_t x)
{
    uint8_t a = O(MM5_O_VARA, x)++;
    if ((a & 0x0Fu) == 0u) {
        mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x38u);
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
}

/* ---- types $BD, $33, $3E: the throwers ($1C9DDB) and what they throw -------- */

/* $1C9EB2: in Star Man's stage ($26 = 4) it keeps its place on the screen
 * as the view moves up and down ($0480 its Y, less $FA). */
static void thrower_y(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    unsigned b;
    if (R(0x26) != 4u) { return; }
    b = O(MM5_O_VARB, x) < R(0xFA);
    a = (uint8_t)(O(MM5_O_VARB, x) - R(0xFA));
    if (b) { a = (uint8_t)(a - 0x10u); }
    O(MM5_O_YLO, x) = a;
}

/* $1C9E27: the throw ($0468 = type & 1: the timer and frames at $9EC6):
 * at the throwing frame its next type, arced at him ($854D). */
static void thrower_throw(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x), k;
    int c;
    if (O(MM5_O_TIMER, x) != RD(0x9EC6u + y)) { thrower_y(m, x); return; }
    if (O(MM5_O_FRAME, x) != RD(0x9EC8u + y)) {
        if (O(MM5_O_FRAME, x) == RD(0x9ECAu + y)) { mm5_handler(m, x, 0x9DF3u); }
        thrower_y(m, x);
        return;
    }
    R(0x0F) = x;                                       /* $1C9E4C */
    R(0x0D) = RD(0x9ECCu + O(MM5_O_VARA, x));
    y = mm5_free_y(m);
    if (m->carry) { thrower_y(m, x); return; }
    O(MM5_O_LIFE, y) = 1u;
    if (O(MM5_O_ANIM, x) == 0x90u) { O(MM5_O_LIFE, y) = 2u; }
    HIT(y) = RD(0x9ECEu + O(MM5_O_VARA, x));
    mm5_spawn_at(m, x, y, (uint8_t)(O(MM5_O_ANIM, x) + 1u));
    O(MM5_O_VARC, x) = y;
    O(MM5_O_TYPE, y) = (uint8_t)(O(MM5_O_TYPE, x) + 1u);
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, x) - R(0x0D));
    O(MM5_O_YSFRAC, y) = 0xA8u;
    O(MM5_O_YSPEED, y) = 5u;
    R(0x0E) = y;
    k = mm5_distance_to_player(m, y, &c);
    mm5_catapult(m, y, 0u, k);
    thrower_y(m, x);
}

/* $1C9DF3: facing him; its last throw landed ($0498's slot not its next
 * type), another. */
static void thrower_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    R(0x00) = (uint8_t)(O(MM5_O_TYPE, x) + 1u);
    y = O(MM5_O_VARC, x);
    if (O(MM5_O_TYPE, y) == R(0x00)) { thrower_y(m, x); return; }
    O(MM5_O_FRAME, x) = 1u;
    mm5_handler(m, x, 0x9E27u);
    O(MM5_O_VARA, x) = (uint8_t)(O(MM5_O_TYPE, x) & 1u);
    thrower_throw(m, x);
}

/* $1C9DDB: shown; its Y kept ($0480). */
static void thrower(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    O(MM5_O_VARB, x) = O(MM5_O_YLO, x);
    mm5_handler(m, x, 0x9DF3u);
    thrower_wait(m, x);
}

/* $1C9ED0 (types $BE, $34): the throw, falling; landed or at a wall: a
 * rock ($91) breaks into type $5E, else a burst of puffs. */
static void thrown(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 7u;
    if (!mm5_fall(m, x, &y)) {
        if (!mm5_move_dir_x_probe(m, x, 0x0Eu)) { return; }
    }
    if (O(MM5_O_ANIM, x) == 0x91u) {
        mm5_slot_delete(m, x);
        O(MM5_O_TYPE, x) = 0x5Eu;
        HIT(x) = 0x81u;
        mm5_sfx(m, 0x2Bu, x);
        mm5_anim_set(m, x, 0x92u);
        return;
    }
    burst_puffs(m, x);
    O(MM5_O_TYPE, x) = 0x8Cu;
    HIT(x) = 0x8Bu;
}

/* ---- Stone Man (type $69, bank $06 $A000) and his stones $6A ---------------- */

static void stone_hop(Mm5Machine *m, uint8_t x, uint8_t y);

/* $06A0FB: landed: standing again. */
static void stone_stand(Mm5Machine *m, uint8_t x)
{
    HIT(x) = 0xC9u;
    mm5_handler(m, x, 0xA000u);
    mm5_anim_set(m, x, 0x08u);
}

/* $06A0ED: the quake's end, at frame 4. */
static void stone_rise(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 4u || O(MM5_O_TIMER, x) != 2u) { return; }
    stone_stand(m, x);
}

/* $06A0D0: fallen apart: the screen shakes ($FA) to frame $0A. */
static void stone_shake(Mm5Machine *m, uint8_t x)
{
    R(0xFA) = (uint8_t)(O(MM5_O_TIMER, x) & 2u);
    if (O(MM5_O_FRAME, x) != 0x0Au) { return; }
    mm5_anim_set(m, x, 0x0Fu);
    mm5_handler(m, x, 0xA0EDu);
    stone_rise(m, x);
}

/* $06A0AF: the small hop's landing. */
static void stone_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    stone_stand(m, x);
}

/* $06A085: in the air; landed, the small hop's pose or the big one's fall
 * apart ($0498). */
static void stone_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x19u;
    O(MM5_O_TIMER, x) = 0u;
    if (!mm5_fall(m, x, &y)) {
        if (!mm5_move_dir_x_probe(m, x, 0x1Eu)) { return; }
        mm5_turn(m, x);
        return;
    }
    if (O(MM5_O_VARC, x) == 0u) {
        mm5_handler(m, x, 0xA0AFu);
        O(MM5_O_FRAME, x) = 1u;
        stone_land(m, x);
        return;
    }
    mm5_handler(m, x, 0xA0D0u);
    mm5_anim_set(m, x, 0x0Eu);
    HIT(x) = 0u;
    mm5_speed_y_reset(m, x);
    stone_shake(m, x);
}

/* $06A06F: a hop ($0498 = y: 0 small, 1 big) to him ($01 the distance). */
static void stone_hop(Mm5Machine *m, uint8_t x, uint8_t y)
{
    O(MM5_O_VARC, x) = y;
    mm5_jump_at(m, x, y);
    mm5_handler(m, x, 0xA085u);
    mm5_anim_set(m, x, 0x0Cu);
    stone_air(m, x);
}

/* $06A05E: the big hop, the whole distance. */
static void stone_big(Mm5Machine *m, uint8_t x)
{
    int c;
    R(0x01) = mm5_distance_to_player(m, x, &c);
    stone_hop(m, x, 1u);
}

/* $06A132: firing: at timer 5 two stones ($6A), at $0A down again (then
 * the big hop). */
static void stone_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_TIMER, x) == 5u) {
        R(0x0E) = 1u;
        do {
            y = mm5_free_y(m);
            if (m->carry) { return; }
            HIT(y) = 0x81u;
            O(MM5_O_TYPE, y) = 0x6Au;
            R(0x10) = (uint8_t)(R(0x0E) + 0x38u);
            mm5_spawn_offset(m, x, y, 0x11u);
            O(MM5_O_VARA, y) = (uint8_t)(R(0x0E) << 3);
        } while (!(--R(0x0E) & 0x80u));
        return;
    }
    if (O(MM5_O_TIMER, x) != 0x0Au) { return; }
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 8u);
    O(MM5_O_VARA, x) = 0x3Cu;
    HIT(x) = 0xC9u;
    mm5_handler(m, x, 0xA05Eu);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
}

/* $06A110: crouched ($0480 frames), then up to fire. */
static void stone_crouch(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x0Au);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 8u);
    HIT(x) = 0x99u;
    mm5_handler(m, x, 0xA132u);
    stone_fire(m, x);
}

/* $06A000: standing ($0468 frames), then by the distance and a random
 * number ($E4): a small or big hop at him, or crouched to fire. */
static void stone_man(Mm5Machine *m, uint8_t x)
{
    uint8_t d;
    unsigned s;
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);                                /* (the carry clear) */
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    s = (unsigned)R(0xE7) + R(0xE6);
    s = (s & 0xFFu) + R(0x9D) + (s >> 8);
    R(0xE4) = (uint8_t)s;
    d = mm5_distance_to_player(m, x, &c);
    if (d >= 0x71u) {
        if ((R(0xE4) & 3u) == 0u) { goto small; }
    } else if (d >= 0x50u) {
        if ((R(0xE4) & 1u) == 0u) { goto small; }
        if (R(0xE6) & 1u) { stone_big(m, x); return; }
    } else {
        if ((R(0xE4) & 7u) < 4u) { stone_big(m, x); return; }
        goto small;
    }
    mm5_handler(m, x, 0xA110u);                        /* $06A041 */
    mm5_anim_set(m, x, 0x09u);
    O(MM5_O_VARB, x) = 0x1Eu;
    HIT(x) = 0x89u;
    stone_crouch(m, x);
    return;
small:
    R(0x01) = (uint8_t)(mm5_distance_to_player(m, x, &c) >> 1);
    stone_hop(m, x, 0u);
}

/* $06A1B7: a stone circling out ($0468 its angle; a step every $0498
 * frames, slower each half turn). */
static void stone_orbit(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    if (O(MM5_O_FRAME, x) != 5u) { O(MM5_O_FRAME, x) = 5u; }
    mm5_move_keep(m, x);
    ++O(MM5_O_VARB, x);
    if (O(MM5_O_VARB, x) != O(MM5_O_VARC, x)) { return; }
    O(MM5_O_VARB, x) = 0u;
    O(MM5_O_VARA, x) = (uint8_t)((O(MM5_O_VARA, x) + 1u) & 0x0Fu);
    y = O(MM5_O_VARA, x);
    if ((y & 7u) == 0u) { ++O(MM5_O_VARC, x); }
    mm5_speed_dir(m, x, y, 0x10u);
}

/* $06A192 (type $6A): forming ($A1F2 its box by frame), then off. */
static void stone_stone(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_FRAME, x);
    HIT(x) = RD(0xA1F2u + y);
    if (y < 5u) { return; }
    mm5_handler(m, x, 0xA1B7u);
    O(MM5_O_VARC, x) = 3u;
    mm5_speed_dir(m, x, O(MM5_O_VARA, x), 0x10u);
    stone_orbit(m, x);
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_stone[] = {
    { 0x1Cu, 0x9066u, t8c },
    { 0x1Cu, 0x9075u, t8c_run },
    { 0x1Cu, 0x9950u, t2b },
    { 0x1Cu, 0x996Eu, t2b_up },
    { 0x1Cu, 0x8DE2u, move_x },
    { 0x1Cu, 0x8CBCu, move_xy },
    { 0x1Du, 0xA0B8u, t50 },
    { 0x1Du, 0xA0FBu, t50_up },
    { 0x1Du, 0xA1A4u, tc4 },
    { 0x1Du, 0xA37Au, t56 },
    { 0x1Du, 0xA3BDu, t56_chase },
    { 0x1Du, 0xA431u, t56_up },
    { 0x1Du, 0xA90Au, t63 },
    { 0x1Du, 0xA944u, t63_roll },
    { 0x1Du, 0xAB25u, t68 },
    { 0x1Cu, 0x9DDBu, thrower },
    { 0x1Cu, 0x9DF3u, thrower_wait },
    { 0x1Cu, 0x9E27u, thrower_throw },
    { 0x1Cu, 0x9ED0u, thrown },
    { 0x06u, 0xA000u, stone_man },
    { 0x06u, 0xA05Eu, stone_big },
    { 0x06u, 0xA085u, stone_air },
    { 0x06u, 0xA0AFu, stone_land },
    { 0x06u, 0xA0D0u, stone_shake },
    { 0x06u, 0xA0EDu, stone_rise },
    { 0x06u, 0xA110u, stone_crouch },
    { 0x06u, 0xA132u, stone_fire },
    { 0x06u, 0xA192u, stone_stone },
    { 0x06u, 0xA1B7u, stone_orbit },
};

int mm5_stone_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_stone, sizeof k_stone / sizeof k_stone[0], m, x, bank, h);
}
