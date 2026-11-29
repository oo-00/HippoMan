/* mm5_gravity.c -- the routines of Gravity Man's stage's enemies, its
 * arrows that turn the gravity over ($AF), and Gravity Man
 * (docs/MM456_PORT_PLAN.md, Q5): bank $1C $8xxx, bank $05 and bank $07,
 * transcribed.  Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* $1C850B: facing him drawn, the direction kept. */
static void look_at(Mm5Machine *m, uint8_t x)
{
    uint8_t d = O(MM5_O_DIR, x);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    O(MM5_O_DIR, x) = d;
}

/* $1FE7A8: the tiles above slot x (probe y): in a solid one, put below it
 * ($FEEDD); the carry. */
static int ceiling(Mm5Machine *m, uint8_t x, uint8_t y)
{
    (void)mm5_tiles_vertical(m, x, y);
    if (!(R(0x10) & 0x10u)) { return 0; }
    mm5_snap_down(m, x);
    return 1;
}

/* ---- types $06/$07 and $08 (bank $05 $A000/$A035): the gravity's arrows ---- */

/* $05A05E: $01 the gravity he gets: changed, the sound. */
static void arrow_set(Mm5Machine *m)
{
    if (R(0x01) == R(0x00)) { return; }
    R(0xAF) = R(0x01);
    mm5_sfx(m, 0x3Fu, R(0xA6));
}

/* $05A000: across ($A066/$A068 by type; turned when he is left of it). */
static void arrow_x(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (mm5_touch(m, x)) { return; }
    R(0x00) = R(0xAF);
    y = O(MM5_O_TYPE, x);
    R(0x0528) = (uint8_t)((R(0x0528) & 0xBFu) | RD(0xA066u + y));
    R(0x01) = RD(0xA068u + y);
    if (R(0x0330) < O(MM5_O_XLO, x)) {
        R(0x0528) = (uint8_t)(R(0x0528) ^ 0x40u);
        R(0x01) = (uint8_t)(R(0x01) ^ 1u);
    }
    arrow_set(m);
}

/* $05A035: up and down: over it, turned over. */
static void arrow_y(Mm5Machine *m, uint8_t x)
{
    if (mm5_touch(m, x)) { return; }
    R(0x00) = R(0xAF);
    R(0x0528) = (uint8_t)(R(0x0528) & 0xBFu);
    R(0x01) = 0u;
    if (R(0x0378) < O(MM5_O_YLO, x)) {
        R(0x0528) = (uint8_t)(R(0x0528) | 0x40u);
        R(0x01) = 1u;
    }
    arrow_set(m);
}

/* ---- type $36 ($1C8CC2): the gunner that follows his gravity; shots $58 ---- */

/* $1C8DCA: settled on the side his gravity pulls ($0468). */
static void t36_settle(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARA, x) = (uint8_t)(R(0x0528) & 0x40u);
    mm5_handler(m, x, 0x8CC5u);
    O(MM5_O_VARB, x) = 0x3Cu;
}

/* $1C8DC0: landed: its frame, then settled. */
static void t36_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    mm5_anim_set(m, x, 0x0Au);
    t36_settle(m, x);
}

/* $1C8D97: flying to the other side. */
static void t36_fly(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_YSPEED, x) & 0x80u) {
        y = 0x21u;
        if (!mm5_fall(m, x, &y)) { return; }
    } else {
        mm5_gravity_up(m, x);
        mm5_speed_y_apply_up(m, x);
        if (!ceiling(m, x, 0x22u)) { return; }
    }
    mm5_handler(m, x, 0x8DC0u);                        /* $1C8DB1 */
    mm5_anim_set(m, x, 0x0Bu);
    t36_land(m, x);
}

/* $1C8D71: the flip's start: at timer 8 turned over (frame 0) or off. */
static void t36_flip(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) == 8u) {
        if (O(MM5_O_FRAME, x) != 0u) {
            mm5_anim_set(m, x, 0x0Au);
            mm5_handler(m, x, 0x8D97u);
        } else {
            O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) ^ 0x40u);
        }
    }
    t36_fly(m, x);
}

/* $1C8D19: firing: at frame 0 two shots ($58) either way; then watching. */
static void t36_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) != 0u) {
        mm5_handler(m, x, 0x8CC5u);
        O(MM5_O_VARB, x) = 0x3Cu;
        mm5_anim_set(m, x, 0x0Au);
        return;
    }
    R(0x0E) = 1u;
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        O(MM5_O_TYPE, y) = 0x58u;
        HIT(y) = 0x87u;
        R(0x10) = (uint8_t)(R(0x0E) + 0x13u);
        mm5_spawn_offset(m, x, y, 0x0Eu);
        O(MM5_O_DIR, y) = (uint8_t)((R(0x0E) + 1u) ^ 3u);
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 2u;
    } while (!(--R(0x0E) & 0x80u));
}

/* $1C8CC5: watching: him near ($60 across, $20 high) every $3C frames it
 * fires; his gravity turned, it flips over. */
static void t36_watch(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (mm5_distance_to_player(m, x, &c) >= 0x60u || mm5_vdistance_to_player(m, x, &c) >= 0x20u) {
        O(MM5_O_VARB, x) = 0x3Cu;
    }
    if (--O(MM5_O_VARB, x) == 0u) {
        mm5_anim_set(m, x, 0x0Cu);
        mm5_handler(m, x, 0x8D19u);
        t36_fire(m, x);
        return;
    }
    if ((R(0x0528) & 0x40u) == O(MM5_O_VARA, x)) { return; }
    mm5_handler(m, x, 0x8D71u);
    mm5_anim_set(m, x, 0x0Du);
    if (O(MM5_O_FLAGS, x) & 0x40u) { mm5_speed_y_reset(m, x); }
    else                           { mm5_speed_y_one(m, x); }
}

static void t36(Mm5Machine *m, uint8_t x)
{
    t36_settle(m, x);
    t36_watch(m, x);
}

/* ---- types $28 ($1C9875) and $29: the dropper, on either side -------------- */

/* $1C98DF: turning over (at timer 8). */
static void t28_turn(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) ^ 0x40u);
    mm5_handler(m, x, 0x9875u);
}

/* $1C9875: on the side his gravity pulls: its drop ($29) out when none
 * is; else turned over. */
static void t28(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    R(0x00) = (uint8_t)(R(0x0528) & 0x40u);
    if ((O(MM5_O_FLAGS, x) & 0x40u) ^ R(0x00)) {
        mm5_handler(m, x, 0x98DFu);
        O(MM5_O_FRAME, x) = 1u;
        t28_turn(m, x);
        return;
    }
    y = O(MM5_O_VARA, x);
    if (y != 0u && O(MM5_O_TYPE, y) == 0x29u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0xC7u;
    O(MM5_O_LIFE, y) = 1u;
    O(MM5_O_TYPE, y) = 0x29u;
    R(0x0F) = 0x0Cu;
    if (O(MM5_O_FLAGS, x) & 0x40u) { ++R(0x0F); }
    R(0x10) = R(0x0F);
    mm5_spawn_offset(m, x, y, 0x54u);
    O(MM5_O_FLAGS, y) = (uint8_t)((O(MM5_O_FLAGS, x) & 0x40u) | O(MM5_O_FLAGS, y));
    O(MM5_O_VARA, x) = y;
}

/* $1C9919: off the screen, gone. */
static void t29_off(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_YHI, x) == 0u) { return; }
    mm5_slot_delete(m, x);
}

/* $1C9940: landed. */
static void t29_land(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0x98F8u);
    O(MM5_O_FRAME, x) = 1u;
}

/* $1C990D: falling down. */
static void t29_down(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x13u;
    O(MM5_O_TIMER, x) = 0u;
    if (mm5_fall(m, x, &y)) { t29_land(m, x); return; }
    t29_off(m, x);
}

/* $1C992E: falling up. */
static void t29_up(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    mm5_gravity_up(m, x);
    mm5_speed_y_apply_up(m, x);
    if (ceiling(m, x, 0x14u)) { t29_land(m, x); return; }
    t29_off(m, x);
}

/* $1C98F9 (type $29) */
static void t29(Mm5Machine *m, uint8_t x)
{
    if (!(O(MM5_O_FLAGS, x) & 0x40u)) {
        mm5_speed_y_reset(m, x);
        mm5_handler(m, x, 0x990Du);
        t29_down(m, x);
        return;
    }
    mm5_speed_y_one(m, x);
    mm5_handler(m, x, 0x992Eu);
    t29_up(m, x);
}

/* ---- type $3A ($1C97F6): walks; every $60 frames it rears up ($9865) ------- */

static void t3a_walk(Mm5Machine *m, uint8_t x);

/* $1C9826: rearing: odd frames its height ($9865) and box ($986D); at $10
 * down again, turned. */
static void t3a_rear(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    y = O(MM5_O_FRAME, x);
    if (y == 0x10u) {
        mm5_anim_set(m, x, 0x67u);
        mm5_handler(m, x, 0x9805u);
        HIT(x) = 0xC0u;
        mm5_turn(m, x);
        return;
    }
    if (!(y & 1u)) { return; }
    y = (uint8_t)(y >> 1);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + RD(0x9865u + y));
    HIT(x) = RD(0x986Du + y);
}

/* $1C9805 */
static void t3a_walk(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    if (O(MM5_O_VARA, x) == 0u) { O(MM5_O_VARA, x) = 0x60u; }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x68u);
    mm5_handler(m, x, 0x9826u);
    t3a_rear(m, x);
}

static void t3a(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0x9805u);
    O(MM5_O_VARA, x) = 0x30u;
    t3a_walk(m, x);
}

/* ---- Gravity Man (type $81, bank $07 $A000) ------------------------------------ */

static void grav_next(Mm5Machine *m, uint8_t x);

/* $07A1D0: facing him; his shooting ($05: at timer 8 a shot, $82, at him)
 * every so often ($A287 in turn). */
static void grav_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    look_at(m, x);
    if (O(MM5_O_ANIM, x) == 5u) {
        if (O(MM5_O_TIMER, x) == 8u) {
            R(0x0F) = x;
            y = mm5_free_y(m);
            if (m->carry) { return; }
            HIT(y) = 0x87u;
            O(MM5_O_TYPE, y) = 0x82u;
            R(0x10) = 0x40u;
            if (O(MM5_O_FLAGS, x) & 0x20u) { ++R(0x10); }
            mm5_spawn_offset(m, x, y, 7u);
            R(0x0E) = y;
            mm5_speed_dir(m, y, mm5_angle_to_player(m, y), 0x10u);
            return;
        }
        if (O(MM5_O_TIMER, x) != 0x10u) { return; }
        mm5_anim_set(m, x, 0x31u);
        return;
    }
    if (O(MM5_O_VARC, x) == 0u) {
        y = O(MM5_O_VARD, x);
        O(MM5_O_VARC, x) = RD(0xA287u + y);
        ++O(MM5_O_VARD, x);
        if (O(MM5_O_VARD, x) >= 3u) { O(MM5_O_VARD, x) = 0u; }
    }
    if (--O(MM5_O_VARC, x) != 0u) { return; }
    mm5_anim_set(m, x, 5u);
}

/* $07A1B6: the next move of his round ($0468, twelve). */
static void grav_next(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0xA000u);
    ++O(MM5_O_VARA, x);
    if (O(MM5_O_VARA, x) >= 0x0Cu) { O(MM5_O_VARA, x) = 0u; }
}

/* $07A0C7: landed on the other side. */
static void grav_landed(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    grav_next(m, x);
}

/* $07A0B8 */
static void grav_land(Mm5Machine *m, uint8_t x)
{
    mm5_anim_set(m, x, 4u);
    mm5_handler(m, x, 0xA0C7u);
    grav_landed(m, x);
}

/* $07A077: falling down. */
static void grav_down(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    grav_fire(m, x);
    if (mm5_fall(m, x, &y)) { grav_land(m, x); }
}

/* $07A05E: falling down; past $70 drawn upright. */
static void grav_down_turn(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_YLO, x) >= 0x70u) {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xBFu);
        mm5_handler(m, x, 0xA077u);
    }
    grav_down(m, x);
}

/* $07A0A8: falling up. */
static void grav_up(Mm5Machine *m, uint8_t x)
{
    grav_fire(m, x);
    mm5_gravity_up(m, x);
    mm5_speed_y_apply_up(m, x);
    if (ceiling(m, x, 0x1Du)) { grav_land(m, x); }
}

/* $07A08F: falling up; past $70 drawn upside down. */
static void grav_up_turn(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_YLO, x) < 0x70u) {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x40u);
        mm5_handler(m, x, 0xA0A8u);
    }
    grav_up(m, x);
}

/* $07A032: the gravity turned over ($AF, his $0528 too) at the pose's
 * frame 1: he falls to the other side. */
static void grav_flip(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    mm5_anim_set(m, x, 0x31u);
    R(0xAF) = (uint8_t)(R(0xAF) ^ 1u);
    R(0x0528) = (uint8_t)(R(0x0528) ^ 0x40u);
    if (O(MM5_O_FLAGS, x) & 0x40u) {
        mm5_handler(m, x, 0xA05Eu);
        mm5_speed_y_reset(m, x);
        grav_down_turn(m, x);
        return;
    }
    mm5_handler(m, x, 0xA08Fu);
    mm5_speed_y_one(m, x);
    grav_up_turn(m, x);
}

/* $07A0D0: running to his round's X ($A275). */
static void grav_run(Mm5Machine *m, uint8_t x)
{
    uint8_t t;
    if (O(MM5_O_ANIM, x) != 2u) { return; }
    mm5_move_dir_x(m, x);
    t = RD(0xA275u + O(MM5_O_VARA, x));
    if (!(O(MM5_O_DIR, x) & 1u)) {
        if (t <= O(MM5_O_XLO, x)) { return; }        /* (BNE on the CMP's Z: at it exactly, $A0F1's BCS) */
        O(MM5_O_XLO, x) = t;
        grav_next(m, x);
        return;
    }
    if (t >= O(MM5_O_XLO, x)) { return; }
    O(MM5_O_XLO, x) = t;
    grav_next(m, x);
}

/* $07A1A0: landed from his jump ($0480 frames). */
static void grav_jump_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_ANIM, x) != 1u) {
        if (O(MM5_O_FRAME, x) == 0u) { return; }
        mm5_anim_set(m, x, 1u);
    }
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    grav_next(m, x);
}

/* $07A180: at the floor or ceiling (a): placed at his round's X. */
static void grav_jump_end(Mm5Machine *m, uint8_t x, uint8_t a)
{
    O(MM5_O_YLO, x) = a;
    O(MM5_O_XLO, x) = RD(0xA275u + O(MM5_O_VARA, x));
    O(MM5_O_VARB, x) = 0x14u;
    mm5_handler(m, x, 0xA1A0u);
    mm5_anim_set(m, x, 4u);
    grav_jump_land(m, x);
}

/* $07A150: jumping (either gravity) to $B0 or $30. */
static void grav_jumping(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    grav_fire(m, x);
    if (!(O(MM5_O_FLAGS, x) & 0x40u)) {
        mm5_gravity_process(m, x);
        if (O(MM5_O_YLO, x) > 0xB0u) { grav_jump_end(m, x, 0xB0u); }
        return;
    }
    if (O(MM5_O_YSPEED, x) & 0x80u) {
        mm5_speed_y_apply_down(m, x);
        mm5_gravity_up(m, x);
        return;
    }
    mm5_speed_y_apply_up(m, x);
    mm5_gravity_up(m, x);
    if (O(MM5_O_YLO, x) > 0x30u) { return; }
    grav_jump_end(m, x, 0x30u);
}

/* $07A0FF: the jump: its crouch ($0480), then off ($0468 = 5: higher). */
static void grav_jump(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_ANIM, x) == 6u) { return; }
    if (O(MM5_O_ANIM, x) == 1u) {
        if (O(MM5_O_VARB, x) == 0u) { O(MM5_O_VARB, x) = 0x14u; }
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        mm5_anim_set(m, x, 4u);
    }
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    mm5_anim_set(m, x, 0x31u);
    mm5_handler(m, x, 0xA150u);
    O(MM5_O_YSFRAC, x) = 0x1Au;
    O(MM5_O_YSPEED, x) = 0xFBu;
    if (O(MM5_O_VARA, x) != 5u) {
        O(MM5_O_YSFRAC, x) = 0x79u;
        O(MM5_O_YSPEED, x) = 4u;
    }
    grav_jumping(m, x);
}

/* $07A000: his round's move $0468 ($A245-$A284): speed, direction,
 * animation, and its handler ($00/$01, JMP ($0000)). */
static void gravity_man(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x), a;
    O(MM5_O_XSFRAC, x) = RD(0xA25Du + y);
    O(MM5_O_XSPEED, x) = RD(0xA269u + y);
    O(MM5_O_DIR, x) = RD(0xA245u + y);
    a = RD(0xA251u + y);
    y = (uint8_t)(a >> 1);
    mm5_anim_set(m, x, a);
    R(0x00) = RD(0xA281u + y);
    R(0x0588u + x) = R(0x00);
    R(0x01) = RD(0xA284u + y);
    O(MM5_O_HANDLER, x) = R(0x01);
    switch ((uint16_t)(R(0x00) | (R(0x01) << 8))) {
    case 0xA0FFu: grav_jump(m, x); break;
    case 0xA0D0u: grav_run(m, x); break;
    case 0xA032u: grav_flip(m, x); break;
    default: mm5_fault(m, 0x070000u | (uint32_t)(R(0x00) | (R(0x01) << 8))); break;
    }
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_gravity[] = {
    { 0x05u, 0xA000u, arrow_x },
    { 0x05u, 0xA035u, arrow_y },
    { 0x1Cu, 0x8CC2u, t36 },
    { 0x1Cu, 0x8CC5u, t36_watch },
    { 0x1Cu, 0x8D19u, t36_fire },
    { 0x1Cu, 0x8D71u, t36_flip },
    { 0x1Cu, 0x8D97u, t36_fly },
    { 0x1Cu, 0x8DC0u, t36_land },
    { 0x1Cu, 0x9875u, t28 },
    { 0x1Cu, 0x98DFu, t28_turn },
    { 0x1Cu, 0x98F9u, t29 },
    { 0x1Cu, 0x990Du, t29_down },
    { 0x1Cu, 0x992Eu, t29_up },
    { 0x1Cu, 0x98F8u, NULL },
    { 0x1Cu, 0x97F6u, t3a },
    { 0x1Cu, 0x9805u, t3a_walk },
    { 0x1Cu, 0x9826u, t3a_rear },
    { 0x07u, 0xA000u, gravity_man },
    { 0x07u, 0xA032u, grav_flip },
    { 0x07u, 0xA05Eu, grav_down_turn },
    { 0x07u, 0xA077u, grav_down },
    { 0x07u, 0xA08Fu, grav_up_turn },
    { 0x07u, 0xA0A8u, grav_up },
    { 0x07u, 0xA0C7u, grav_landed },
    { 0x07u, 0xA0D0u, grav_run },
    { 0x07u, 0xA0FFu, grav_jump },
    { 0x07u, 0xA150u, grav_jumping },
    { 0x07u, 0xA1A0u, grav_jump_land },
};

int mm5_gravity_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_gravity, sizeof k_gravity / sizeof k_gravity[0], m, x, bank, h);
}
