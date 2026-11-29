/* mm5_star.c -- the routines of Star Man's stage's enemies and Star Man
 * (docs/MM456_PORT_PLAN.md, Q5): bank $1C $8xxx, bank $1D, bank $05 (the
 * view's float) and bank $08, transcribed.  Dispatched by handler from
 * mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* $1C850B: facing him drawn, the direction kept. */
static void look_at(Mm5Machine *m, uint8_t x)
{
    uint8_t d = O(MM5_O_DIR, x);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    O(MM5_O_DIR, x) = d;
}

/* $1C851A: $EA3F with $0528 kept: the carry. */
static int probe_keep(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    int c = mm5_move_dir_x_probe(m, x, y);
    O(MM5_O_FLAGS, x) = f;
    return c;
}

/* $1C8541: $EA65 with $0528 kept. */
static void move_x_keep(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = f;
}

/* ---- type $15 ($1C90FB): drifts at him ------------------------------------- */

/* $1C9174: at him at 1.0F both ways (up or down by his height). */
static void t15_aim(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 8u;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_YLO, x) < R(0x0378)) { y = 4u; }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) | y);
    O(MM5_O_XSFRAC, x) = 0x0Fu;
    O(MM5_O_YSFRAC, x) = 0x0Fu;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_YSPEED, x) = 1u;
}

/* $1C911A: a wait of $1E. */
static void t15_rest(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARA, x) = 0x1Eu;
    O(MM5_O_VARC, x) = 0x1Eu;
    mm5_handler(m, x, 0x90FEu);
}

/* $1C9110: drifting; touching him, a rest; near him ($32), aimed every
 * $1E frames, else every $1E away. */
static void t15_drift(Mm5Machine *m, uint8_t x)
{
    int c;
    if (!mm5_touch(m, x)) {
        O(MM5_O_VARB, x) = 0u;
        t15_rest(m, x);
        return;
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (mm5_distance_to_player(m, x, &c) < 0x32u && mm5_vdistance_to_player(m, x, &c) < 0x32u) {
        if (O(MM5_O_VARB, x) == 0u) { O(MM5_O_VARB, x) = 0x1Eu; }
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        O(MM5_O_VARB, x) = 0x1Eu;
        mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x20u);
        return;
    }
    if (O(MM5_O_VARB, x) != 0u) {                      /* $1C915E */
        O(MM5_O_VARB, x) = 0u;
    } else {
        if (--O(MM5_O_VARC, x) != 0u) { return; }
        O(MM5_O_VARC, x) = 0x1Eu;
    }
    t15_aim(m, x);
}

/* $1C90FE: resting; then off at him. */
static void t15_wait(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    t15_aim(m, x);
    mm5_handler(m, x, 0x9110u);
    t15_drift(m, x);
}

static void t15(Mm5Machine *m, uint8_t x)
{
    t15_rest(m, x);
    t15_wait(m, x);
}

/* ---- type $38 ($1C919E): the cloud that drops rocks ($39) ------------------ */

static void t38(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    unsigned s, b;
    if (R(0x0348) == 0u) { return; }
    if (R(0x0348) == 1u && R(0x0330) < 0x40u) { return; }
    b = R(0x0330) < 0x70u;
    O(MM5_O_XLO, x) = (uint8_t)(R(0x0330) - 0x70u);
    O(MM5_O_XHI, x) = (uint8_t)(R(0x0348) - b);
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    R(0x00) = 0u;
    for (y = 0x17u; y >= 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0x39u || O(MM5_O_TYPE, y) == 1u) { ++R(0x00); }
    }
    if (R(0x00) >= 3u) { return; }
    R(0x0F) = x;
    y = mm5_free_y(m);
    if (m->carry) { return; }
    O(MM5_O_TYPE, y) = 0x39u;
    HIT(y) = 0xC1u;
    O(MM5_O_LIFE, y) = 0u;
    mm5_spawn_at(m, x, y, 0x4Bu);
    a = (uint8_t)(R(0xE6) + R(0xE4));                 /* (the carry clear) */
    R(0xE6) = a;
    if (a >= 0xE0u) { a = (uint8_t)(a - 0xE0u); }
    R(0x0E) = a;
    s = (unsigned)O(MM5_O_XLO, x) + R(0x0E);
    O(MM5_O_XLO, y) = (uint8_t)s;
    s = (unsigned)O(MM5_O_XHI, x) + (s >> 8);
    O(MM5_O_XHI, y) = (uint8_t)s;
    R(0x0E) = y;
    a = (uint8_t)((R(0xE6) & 3u) + 7u + (s >> 8));
    if (a >= 0x0Au) { --a; }
    mm5_speed_dir(m, R(0x0E), a, 0x28u);
    x = R(0x0F);
    O(MM5_O_VARA, x) = 0x0Au;
}

/* $1C923F (type $39): its rock falls; at the floor or a wall, a puff. */
static void t39(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    if (!mm5_move_dir_y_probe(m, x, 0x17u)) {
        if (!probe_keep(m, x, 0x1Cu)) { return; }
    }
    O(MM5_O_FRAME, x) = 1u;
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 1u;
    mm5_sfx(m, 0x2Bu, x);
}

/* ---- type $3B (bank $1D $A000): hops; landed, two shots ($3C) --------------- */

/* $1DA01C: in the air (frame 0); landed, its crouch to the hop. */
static void t3b_hop(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_FRAME, x) != 0u) {
        if (O(MM5_O_TIMER, x) != 8u) { return; }
        O(MM5_O_YSFRAC, x) = 0x6Fu;
        O(MM5_O_YSPEED, x) = 9u;
        return;
    }
    O(MM5_O_TIMER, x) = 0u;                            /* $1DA033 */
    y = 0x21u;
    if (mm5_fall(m, x, &y)) {
        O(MM5_O_FRAME, x) = 1u;
        return;
    }
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) == 0x3Cu) { return; }
    O(MM5_O_VARA, x) = 0xB4u;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    R(0x0F) = (uint8_t)((mm5_angle_to_player(m, x) - 1u) & 0x0Fu);   /* $1DA089 */
    R(0x0E) = 1u;
    R(0x0D) = x;
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x87u;
        O(MM5_O_VARB, x) = y;
        mm5_spawn_at(m, x, y, 0x6Eu);
        O(MM5_O_TYPE, y) = (uint8_t)(O(MM5_O_TYPE, x) + 1u);    /* $1DA09D */
        mm5_speed_dir(m, y, (uint8_t)(((R(0x0E) << 1) + R(0x0F)) & 0x0Fu), 8u);
        x = R(0x0D);
    } while (!(--R(0x0E) & 0x80u));
}

/* $1DA000: him near ($50) or B pressed: the hop's animation. */
static void t3b(Mm5Machine *m, uint8_t x)
{
    int c;
    if (!(R(0x14) & 0x40u) && mm5_distance_to_player(m, x, &c) >= 0x50u) { return; }
    mm5_anim_set(m, x, 0x6Du);
    mm5_handler(m, x, 0xA01Cu);
    t3b_hop(m, x);
}

/* $1DA0B2 (type $3F): falls and flies along. */
static void fall_along(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    mm5_move_dir_x(m, x);
}

/* ---- type $60 ($1DA6DA): rises out of the ground and fires ($61) ------------ */

static void t60(Mm5Machine *m, uint8_t x);

/* $1DA776: going down again ($0468 the box step, $A7BA); then a rest of
 * $1E. */
static void t60_down(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARB, x) != 0u) {
        O(MM5_O_TIMER, x) = 0u;
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        mm5_handler(m, x, 0xA6DAu);
        return;
    }
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) == 0x13u) { O(MM5_O_VARB, x) = 0x1Eu; return; }
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
    y = O(MM5_O_VARA, x);
    HIT(x) = RD(0xA7BAu + y);
    --O(MM5_O_VARA, x);
}

/* $1DA729: up: at frame 9 a shot ($61); at $10 down. */
static void t60_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) == 0x10u) {
        mm5_handler(m, x, 0xA776u);
        O(MM5_O_VARA, x) = 2u;
        t60_down(m, x);
        return;
    }
    if (O(MM5_O_FRAME, x) != 9u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x61u;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x28u);
    mm5_spawn_offset(m, x, y, 0x8Au);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 2u;
}

/* $1DA6FC: rising, 4 a step ($A7BB its box by frame) to frame 2. */
static void t60_rise(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    y = O(MM5_O_FRAME, x);
    HIT(x) = RD(0xA7BBu + y);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
    if (y != 2u) { return; }
    mm5_handler(m, x, 0xA729u);
    t60_fire(m, x);
}

/* $1DA6DA: hidden; him within $40 across, $10 high: up. */
static void t60(Mm5Machine *m, uint8_t x)
{
    int c;
    O(MM5_O_TIMER, x) = 0u;
    if (mm5_distance_to_player(m, x, &c) >= 0x40u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x10u) { return; }
    mm5_handler(m, x, 0xA6FCu);
    O(MM5_O_TIMER, x) = 4u;
    t60_rise(m, x);
}

/* ---- type $9C ($1C947F): the walker that fires four ways ($9D) ------------- */

/* $1C9504: hit where it is open ($1C above); else every so often
 * ($959C) a shot ($95A0 its way by facing and $0480). */
static void t9c_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t py, y;
    int c;
    py = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = (uint8_t)(py - 0x1Cu);
    HIT(x) = 0xCEu;
    c = mm5_shot_hits(m, x);
    O(MM5_O_YLO, x) = py;
    HIT(x) = 0x8Fu;
    if (!c) {
        R(0x00) = 0x40u;
        mm5_shot_hit(m, x);
        return;
    }
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    y = O(MM5_O_VARB, x);
    O(MM5_O_VARA, x) = RD(0x959Cu + y);
    y = (uint8_t)(((O(MM5_O_FLAGS, x) & 0x20u) >> 3) | O(MM5_O_VARB, x));
    R(0x0E) = RD(0x95A0u + y);
    R(0x0F) = x;
    mm5_sfx(m, 0x48u, x);
    y = mm5_free_y(m);
    if (!m->carry) {
        HIT(y) = 0x87u;
        O(MM5_O_TYPE, y) = 0x9Du;
        R(0x0D) = 0x13u;
        if (O(MM5_O_FLAGS, x) & 0x20u) { ++R(0x0D); }
        R(0x10) = R(0x0D);
        mm5_spawn_offset(m, x, y, (uint8_t)(O(MM5_O_VARB, x) + 0x8Cu));
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 0x0Cu);
        mm5_speed_dir(m, y, R(0x0E), 0x28u);
    }
    x = R(0x0F);
    O(MM5_O_VARB, x) = (uint8_t)((O(MM5_O_VARB, x) + 1u) & 3u);
}

/* $1C949E: walking ($C4A1 the floor ahead): at its end or a wall (or the
 * screen's edge but in spawn $1F), turned; facing him changed, its
 * frames turned too. */
static void t9c_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t f;
    int turn = 0;
    if ((R(0x9D) & 0x0Fu) == 0u) { mm5_sfx(m, 0x47u, x); }
    (void)mm5_tiles_vertical(m, x, 0x19u);
    if (!(R(0x0048u + ((O(MM5_O_DIR, x) & 1u) << 1)) & 0x10u)) {
        turn = 1;
    } else if (probe_keep(m, x, 0x26u)) {
        turn = 1;
    } else if (O(MM5_O_SPAWN, x) != 0x1Fu && O(MM5_O_XLO, x) >= 0xF0u) {
        turn = 1;
    }
    if (turn) {
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
        O(MM5_O_ANIM, x) = (uint8_t)(O(MM5_O_ANIM, x) ^ 1u);
        O(MM5_O_TIMER, x) = 0u;
    }
    f = O(MM5_O_FLAGS, x);
    look_at(m, x);
    if (f != O(MM5_O_FLAGS, x)) {
        O(MM5_O_FRAME, x) = (uint8_t)(0x0Fu - O(MM5_O_FRAME, x));
        O(MM5_O_ANIM, x) = (uint8_t)(O(MM5_O_ANIM, x) ^ 1u);
        O(MM5_O_TIMER, x) = 0u;
    }
    t9c_fire(m, x);
}

/* $1C947F: him near ($5A) or B pressed: walking. */
static void t9c(Mm5Machine *m, uint8_t x)
{
    int c;
    if (mm5_distance_to_player(m, x, &c) >= 0x5Au && !(R(0x14) & 0x40u)) { t9c_fire(m, x); return; }
    mm5_handler(m, x, 0x949Eu);
    mm5_anim_set(m, x, 0x8Au);
    t9c_walk(m, x);
}

/* ---- type $09 (bank $05 $A070): the view's float, the split ---------------- */

/* $05A082: the rows drawn ($1E): at his X, bobbing $80 frames each way;
 * its Y the view's ($FA; $FD 2, or 0 at the top). */
static void float_run(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    O(MM5_O_XLO, x) = R(0x0330);
    O(MM5_O_XHI, x) = R(0x0348);
    if (R(0x99) == 0u) {
        O(MM5_O_YFRAC, x) = 0u;
        R(0x78) = 0x80u;
        R(0x79) = 0x22u;
        R(0x9B) = 0x9Fu;
        ++R(0x99);
        O(MM5_O_VARA, x) = 0x80u;
        O(MM5_O_DIR, x) = 8u;
        O(MM5_O_YSFRAC, x) = 0x80u;
        O(MM5_O_YSPEED, x) = 0u;
    }
    mm5_move_dir_y(m, x);
    O(MM5_O_YHI, x) = 0u;
    if (--O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x80u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
    }
    R(0xFD) = 2u;
    R(0xFA) = O(MM5_O_YLO, x);
    if (R(0xFA) == 0u) { R(0xFD) = 0u; }
}

static void float_start(Mm5Machine *m, uint8_t x)
{
    R(0x1E) = 0x80u;
    R(0x23) = 0x17u;
    mm5_handler(m, x, 0xA082u);
    float_run(m, x);
}

/* ---- type $48 (bank $05 $A51F): kept on the screen as the view floats ------- */

static void screen_fixed(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(O(MM5_O_VARA, x) - R(0xFA));
    if (O(MM5_O_VARA, x) < R(0xFA)) { a = (uint8_t)(a - 0x10u); }
    O(MM5_O_YLO, x) = a;
}

static void screen_fix(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARA, x) = O(MM5_O_YLO, x);
    mm5_handler(m, x, 0xA52Fu);
    screen_fixed(m, x);
}

/* ---- Star Man (type $8D, bank $08 $A1CE) and his shield $8E ------------------ */

static void star_stand(Mm5Machine *m, uint8_t x);
static void star_land2(Mm5Machine *m, uint8_t x);

/* $08A2F0: the shield gone: a new one. */
static void star_new(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0xA1CEu);
}

/* $08A350: falling to the floor; landed, a new shield. */
static void star_down(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    O(MM5_O_TIMER, x) = 0u;
    if (!mm5_fall(m, x, &y)) { return; }
    star_new(m, x);
}

/* $08A324: throwing the shield (its frame $0C held while it is there). */
static void star_throw2(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    look_at(m, x);
    y = O(MM5_O_VARA, x);
    if (O(MM5_O_TYPE, y) == 0x8Eu) {
        if (O(MM5_O_FRAME, x) != 0x0Cu) { return; }
        O(MM5_O_TIMER, x) = 0u;
        return;
    }
    mm5_handler(m, x, 0xA350u);
    mm5_anim_set(m, x, 0x3Cu);
    ++O(MM5_O_FRAME, x);
    star_down(m, x);
}

/* $08A310: the small hop: at its top, the throw. */
static void star_hop2(Mm5Machine *m, uint8_t x)
{
    if (!(O(MM5_O_YSPEED, x) & 0x80u)) { star_down(m, x); return; }
    mm5_anim_set(m, x, 0x3Du);
    mm5_handler(m, x, 0xA324u);
    star_throw2(m, x);
}

/* $08A305: standing again. */
static void star_restand(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0xA1EDu);
}

/* $08A2AD: landed: after 8, by $0498 standing, a new shield, or (at
 * random) the small hop and throw. */
static void star_landed(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    if (O(MM5_O_VARC, x) == 0u) {
        mm5_anim_set(m, x, 0x3Bu);
        O(MM5_O_VARB, x) = 0x14u;
        star_restand(m, x);
        return;
    }
    y = O(MM5_O_VARA, x);
    if (O(MM5_O_TYPE, y) != 0x8Eu) { star_new(m, x); return; }
    if ((((unsigned)R(0xE6) + R(0xE4) + 1u) & 3u) == 0u) { star_restand(m, x); return; }   /* (the carry set) */
    O(MM5_O_YSPEED, x) = 2u;
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_XSPEED, x) = 0u;
    mm5_anim_set(m, x, 0x3Cu);
    ++O(MM5_O_FRAME, x);
    mm5_handler(m, x, 0xA310u);
    star_hop2(m, x);
}

/* $08A28D: in the air; landed (frame 2). */
static void star_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    O(MM5_O_TIMER, x) = 0u;
    if (!mm5_fall(m, x, &y)) {
        (void)probe_keep(m, x, 0x1Eu);
        return;
    }
    O(MM5_O_FRAME, x) = 2u;
    mm5_handler(m, x, 0xA2ADu);
    star_landed(m, x);
}

/* $08A288: the long jump. */
static void star_long(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    star_air(m, x);
}

/* $08A275: back to the jump's frames. */
static void star_unthrow(Mm5Machine *m, uint8_t x)
{
    mm5_anim_set(m, x, 0x3Cu);
    ++O(MM5_O_FRAME, x);
    mm5_handler(m, x, 0xA28Du);
}

/* $08A25B: throwing the shield in the air. */
static void star_throw(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    look_at(m, x);
    y = O(MM5_O_VARA, x);
    if (O(MM5_O_TYPE, y) != 0x8Eu) { star_unthrow(m, x); return; }
    if (O(MM5_O_FRAME, x) != 0x0Cu) { return; }
    O(MM5_O_TIMER, x) = 0u;
}

/* $08A236: the short jump: at its top, at random ($E7), the throw. */
static void star_short(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    if (!(O(MM5_O_YSPEED, x) & 0x80u)) { star_air(m, x); return; }
    if (((unsigned)O(MM5_O_YSPEED, x) + R(0xE7) + (m->carry ? 1u : 0u)) & 1u) {
        mm5_anim_set(m, x, 0x3Du);
        mm5_handler(m, x, 0xA25Bu);
        star_throw(m, x);
        return;
    }
    star_unthrow(m, x);
    star_air(m, x);
}

/* $08A1ED: standing ($0480), then a jump at him: long from $50, else short. */
static void star_stand(Mm5Machine *m, uint8_t x)
{
    uint8_t d;
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARB, x) != 0u) {
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        mm5_anim_set(m, x, 0x3Cu);
    }
    d = mm5_distance_to_player(m, x, &c);
    R(0x01) = d;
    if (d >= 0x50u) {
        O(MM5_O_VARC, x) = 0u;
        m->carry = 1;                                  /* (its CMP #$50) */
        mm5_jump_at(m, x, 0u);
        mm5_handler(m, x, 0xA288u);
        star_long(m, x);
        return;
    }
    O(MM5_O_VARC, x) = 3u;
    m->carry = R(0x01) & 1u;                           /* LSR $01 */
    R(0x01) = (uint8_t)(R(0x01) >> 1);
    mm5_jump_at(m, x, 3u);
    mm5_handler(m, x, 0xA236u);
    star_short(m, x);
}

/* $08A1CE: his shield made (type $8E, following him: $0468 both ways). */
static void star_man(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m);
    if (m->carry) { return; }
    O(MM5_O_TYPE, y) = 0x8Eu;
    mm5_spawn_at(m, x, y, 0x40u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 8u);
    O(MM5_O_VARA, y) = x;
    O(MM5_O_VARA, x) = y;
    star_stand(m, x);
}

/* $08A3A7: the thrown shield. */
static void star_shield_fly(Mm5Machine *m, uint8_t x)
{
    move_x_keep(m, x);
    mm5_move_dir_y(m, x);
}

/* $08A35F (type $8E): on him; formed ($40 frame 2: $3F, hurting); thrown
 * with his throw's frame 2, at Mega Man. */
static void star_shield(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    O(MM5_O_XLO, x) = O(MM5_O_XLO, y);
    O(MM5_O_YLO, x) = O(MM5_O_YLO, y);
    if (O(MM5_O_ANIM, x) == 0x40u && O(MM5_O_FRAME, x) == 2u) {
        mm5_anim_set(m, x, 0x3Fu);
        HIT(x) = 0xE4u;
    }
    if (O(MM5_O_ANIM, y) != 0x3Du || O(MM5_O_FRAME, y) != 2u) { return; }
    mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 8u);
    mm5_handler(m, x, 0xA3A7u);
    star_shield_fly(m, x);
}

static void star_land2(Mm5Machine *m, uint8_t x) { star_down(m, x); }

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_star[] = {
    { 0x1Cu, 0x90FBu, t15 },
    { 0x1Cu, 0x90FEu, t15_wait },
    { 0x1Cu, 0x9110u, t15_drift },
    { 0x1Cu, 0x919Eu, t38 },
    { 0x1Cu, 0x923Fu, t39 },
    { 0x1Du, 0xA000u, t3b },
    { 0x1Du, 0xA01Cu, t3b_hop },
    { 0x1Du, 0xA0B2u, fall_along },
    { 0x1Du, 0xA6DAu, t60 },
    { 0x1Du, 0xA6FCu, t60_rise },
    { 0x1Du, 0xA729u, t60_fire },
    { 0x1Du, 0xA776u, t60_down },
    { 0x1Cu, 0x947Fu, t9c },
    { 0x1Cu, 0x949Eu, t9c_walk },
    { 0x05u, 0xA070u, float_start },
    { 0x05u, 0xA082u, float_run },
    { 0x05u, 0xA51Fu, screen_fix },
    { 0x05u, 0xA52Fu, screen_fixed },
    { 0x08u, 0xA1CEu, star_man },
    { 0x08u, 0xA1EDu, star_stand },
    { 0x08u, 0xA236u, star_short },
    { 0x08u, 0xA25Bu, star_throw },
    { 0x08u, 0xA288u, star_long },
    { 0x08u, 0xA28Du, star_air },
    { 0x08u, 0xA2ADu, star_landed },
    { 0x08u, 0xA310u, star_hop2 },
    { 0x08u, 0xA324u, star_throw2 },
    { 0x08u, 0xA350u, star_land2 },
    { 0x08u, 0xA35Fu, star_shield },
    { 0x08u, 0xA3A7u, star_shield_fly },
};

int mm5_star_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_star, sizeof k_star / sizeof k_star[0], m, x, bank, h);
}
