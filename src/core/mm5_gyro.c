/* mm5_gyro.c -- the routines of Gyro Man's stage's enemies, its rising
 * sections, and Gyro Man (docs/MM456_PORT_PLAN.md, Q5): bank $1C $8xxx,
 * bank $1D, banks $05 and $0A (the lifts that carry the view up) and bank
 * $06, transcribed.  Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"
#include "core/mm5_camera.h"

/* $1C8526 / $1C852F / $1C8538: facing left; direction turned about, or
 * up and down (returns it). */
static void face_left(Mm5Machine *m, uint8_t x) { O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu); }
static void turn_x(Mm5Machine *m, uint8_t x) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u); }
static uint8_t turn_y(Mm5Machine *m, uint8_t x) { return O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu); }

/* ---- type $12 ($1C901B): flies along; over or under him, it drops ---------- */

/* $1C905D: falling. */
static void t12_fall(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    mm5_gravity_process(m, x);
}

/* $1C9038: its drop's pose to frame 2. */
static void t12_pose(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 2u || O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_handler(m, x, 0x905Du);
    HIT(x) = 0xCCu;
    mm5_speed_y_reset(m, x);
    mm5_sfx(m, 0x3Bu, x);
    t12_fall(m, x);
}

static void t12(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    mm5_move_dir_x(m, x);
    a = mm5_angle_to_player(m, x);
    if (a != 7u && a != 9u) { return; }
    mm5_handler(m, x, 0x9038u);
    mm5_anim_set(m, x, 0x30u);
    t12_pose(m, x);
}

/* ---- type $3D ($1DA1E6): crawls round the blocks ----------------------------- */

static void t3d_side(Mm5Machine *m, uint8_t x);

/* $1DA2A6: turned about along, then along the side. */
static void t3d_turn(Mm5Machine *m, uint8_t x)
{
    turn_x(m, x);
    mm5_handler(m, x, 0xA228u);
}

/* $1DA273: along; at a corner round it (up and down turned). */
static void t3d_corner(Mm5Machine *m, uint8_t x)
{
    int c = mm5_move_dir_x_probe(m, x, 0x0Eu);
    O(MM5_O_FLAGS, x) = O(MM5_O_VARA, x);
    if (!c) { return; }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
    mm5_handler(m, x, 0xA228u);
}

/* $1DA266: on a ceiling: off its edge, round it. */
static void t3d_up(Mm5Machine *m, uint8_t x)
{
    int c;
    ++O(MM5_O_YSPEED, x);
    c = mm5_move_up_probe(m, x, 8u);
    --O(MM5_O_YSPEED, x);
    if (c) { t3d_corner(m, x); return; }
    t3d_turn(m, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 2u);
}

/* $1DA20F: on a floor: off its edge, round it. */
static void t3d_down(Mm5Machine *m, uint8_t x)
{
    int c;
    ++O(MM5_O_YSPEED, x);
    c = mm5_move_down_probe(m, x, 7u);
    --O(MM5_O_YSPEED, x);
    if (c) { t3d_corner(m, x); return; }
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 2u);
    t3d_turn(m, x);
    t3d_side(m, x);
}

/* $1DA228: on a wall: along it; off its end, round it. */
static void t3d_side(Mm5Machine *m, uint8_t x)
{
    int c;
    ++O(MM5_O_XSPEED, x);
    c = mm5_move_dir_x_probe(m, x, 0x0Eu);
    --O(MM5_O_XSPEED, x);
    O(MM5_O_FLAGS, x) = O(MM5_O_VARA, x);
    if (c) {
        if (!mm5_move_dir_y_probe(m, x, 7u)) { return; }
        turn_x(m, x);
    } else {
        if (turn_y(m, x) & 1u) {                       /* $1DA291 */
            O(MM5_O_XLO, x) = (uint8_t)(O(MM5_O_XLO, x) + 2u);
        } else {
            O(MM5_O_XLO, x) = (uint8_t)(O(MM5_O_XLO, x) - 2u);
        }
    }
    if (O(MM5_O_DIR, x) & 8u) {
        mm5_handler(m, x, 0xA266u);
        t3d_up(m, x);
        return;
    }
    mm5_handler(m, x, 0xA20Fu);
}

/* $1DA1E6: its speed both ways; down, the way it faces. */
static void t3d(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 1u;
    O(MM5_O_YSFRAC, x) = O(MM5_O_XSFRAC, x);
    O(MM5_O_YSPEED, x) = O(MM5_O_XSPEED, x);
    O(MM5_O_VARA, x) = O(MM5_O_FLAGS, x);
    if (!(O(MM5_O_FLAGS, x) & 0x20u)) { ++y; }
    O(MM5_O_DIR, x) = (uint8_t)(y | 4u);
    mm5_handler(m, x, 0xA20Fu);
    t3d_down(m, x);
}

/* ---- type $52 ($1DA64A): walks; at a wall it jumps it -------------------- */

/* $1DA66C: the jump; landed, turned at a wall. */
static void t52_jump(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    int c = mm5_fall(m, x, &y);
    R(0x0F) = (uint8_t)((c ? 0x80u : 0u) | (R(0x0F) >> 1));
    c = mm5_move_dir_x_probe(m, x, 0x1Cu);
    if (!(R(0x0F) & 0x80u)) { return; }
    if (c) { mm5_turn(m, x); }
    mm5_handler(m, x, 0xA64Au);
}

static void t52(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    if (!mm5_fall(m, x, &y)) { return; }
    if (!mm5_move_dir_x_probe(m, x, 0x1Cu)) { return; }
    O(MM5_O_YSFRAC, x) = 0x7Au;
    O(MM5_O_YSPEED, x) = 5u;
    mm5_handler(m, x, 0xA66Cu);
    t52_jump(m, x);
}

/* ---- type $54 ($1DA31F): paces; every $96 frames two shots ($55) ----------- */

/* $1DA089 / $1DA09D: the spread about the angle to him ($0F), the count
 * ($0E), X kept in $0D; the shot's type (its maker's + 1) and heading. */
static void spread_start(Mm5Machine *m, uint8_t x)
{
    R(0x0F) = (uint8_t)((mm5_angle_to_player(m, x) - 1u) & 0x0Fu);
    R(0x0E) = 1u;
    R(0x0D) = x;
}

static void t54_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_move_dir_x(m, x);
    face_left(m, x);
    if (--O(MM5_O_VARA, x) == 0u) {
        turn_x(m, x);
        O(MM5_O_VARA, x) = 0x40u;
    }
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    O(MM5_O_VARB, x) = 0x96u;
    spread_start(m, x);
    do {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x87u;
        mm5_spawn_at(m, x, y, 0x78u);
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 4u);
        O(MM5_O_TYPE, y) = (uint8_t)(O(MM5_O_TYPE, x) + 1u);
        mm5_speed_dir(m, y, (uint8_t)(((R(0x0E) << 1) + R(0x0F)) & 0x0Fu), 8u);
        x = R(0x0D);
    } while (!(--R(0x0E) & 0x80u));
}

static void t54(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARA, x) = 0x20u;
    O(MM5_O_VARB, x) = 0x2Du;
    mm5_handler(m, x, 0xA333u);
    t54_walk(m, x);
}

/* ---- type $5D ($1DA579): the pod that lets out walkers ($52) ----------------- */

/* $1DA620: shot where it opens ($0C above): hurt (the carry clear). */
static int t5d_hit(Mm5Machine *m, uint8_t x)
{
    int c;
    O(MM5_O_VARB, x) = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 0x0Cu);
    HIT(x) = 0xCDu;
    c = mm5_shot_hits(m, x);
    O(MM5_O_YLO, x) = O(MM5_O_VARB, x);
    HIT(x) = 0x97u;
    if (c) { return 1; }
    R(0x00) = 0x40u;
    mm5_shot_hit(m, x);
    return 0;
}

/* $1DA5BE: open: at timer 4 a walker; at 8 shut. */
static void t5d_open(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (!t5d_hit(m, x)) { return; }
    if (O(MM5_O_TYPE, x) != 0x5Du) { return; }
    if (O(MM5_O_TIMER, x) == 4u) {
        O(MM5_O_VARA, x) = 0x32u;
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0xD6u;
        O(MM5_O_LIFE, y) = 1u;
        O(MM5_O_TYPE, y) = 0x52u;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 2u);
        mm5_spawn_offset(m, x, y, 0x88u);
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 1u;
        mm5_hop_y(m, y);
        ++O(MM5_O_TIMER, x);
        return;
    }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_handler(m, x, 0xA579u);
    mm5_anim_set(m, x, 0xAEu);
}

/* $1DA579: shut, facing him; after $0468, every 8 frames with fewer than
 * three walkers out, it opens. */
static void t5d(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (!t5d_hit(m, x)) { return; }
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    if (R(0x9D) & 7u) { return; }
    R(0x00) = 0u;
    for (y = 0x17u; y >= 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0x52u) { ++R(0x00); }
    }
    if (R(0x00) >= 3u) { return; }
    mm5_anim_set(m, x, 0x87u);
    mm5_handler(m, x, 0xA5BEu);
}

/* ---- type $64 ($1DAC0F): the gunner behind its shield ---------------------- */

/* $1DAC7D: every $78 frames, its big shot not out, a small one ($9B). */
static void t64_small(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    ++O(MM5_O_VARA, x);
    if (O(MM5_O_VARA, x) < 0x78u) { return; }
    O(MM5_O_VARA, x) = 0u;
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) == 0x65u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x9Bu;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 2u);
    mm5_spawn_offset(m, x, y, 0x9Fu);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 2u;
}

/* $1DAC0F: a shot at its shield ($E6 box) makes it fire back ($97): at
 * frame 0 a big shot ($65), at 5 done. */
static void t64(Mm5Machine *m, uint8_t x)
{
    uint8_t y, h;
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_ANIM, x) != 0x97u) {
        h = HIT(x);
        HIT(x) = 0xE6u;
        c = mm5_shot_hits(m, x);
        HIT(x) = h;
        if (c) { t64_small(m, x); return; }
        mm5_anim_set(m, x, 0x97u);
    }
    if (O(MM5_O_TIMER, x) != 5u) { t64_small(m, x); return; }
    if (O(MM5_O_FRAME, x) != 0u) {
        if (O(MM5_O_FRAME, x) != 5u) { t64_small(m, x); return; }
        mm5_anim_set(m, x, 0x96u);
        return;
    }
    y = mm5_free_y(m);
    if (m->carry) { t64_small(m, x); return; }
    HIT(y) = 0xC7u;
    O(MM5_O_LIFE, y) = 1u;
    O(MM5_O_TYPE, y) = 0x65u;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x53u);
    mm5_spawn_offset(m, x, y, 0x9Eu);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 4u;
    O(MM5_O_VARB, x) = y;
}

/* ---- type $66 ($1DA965): bobs, then dives at him --------------------------- */

static void t66(Mm5Machine *m, uint8_t x);

/* $1DA9CF: diving, $20 frames; then bobbing again. */
static void t66_dive(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARC, x) == 0u) { t66(m, x); }
}

/* $1DA993: bobbing (turned every 8 frames), eight times; then at him. */
static void t66_bob(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 8u;
    (void)turn_y(m, x);
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 0x18u);
    O(MM5_O_VARC, x) = 0x20u;
    mm5_handler(m, x, 0xA9CFu);
    O(MM5_O_FRAME, x) = 1u;
    HIT(x) = 0xC0u;
    t66_dive(m, x);
}

static void t66(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0x80u;
    O(MM5_O_YSPEED, x) = 0u;
    O(MM5_O_DIR, x) = 8u;
    O(MM5_O_VARA, x) = 8u;
    O(MM5_O_VARB, x) = 8u;
    HIT(x) = 0xD1u;
    O(MM5_O_FRAME, x) = 0u;
    O(MM5_O_TIMER, x) = 0u;
    mm5_handler(m, x, 0xA993u);
    t66_bob(m, x);
}

/* ---- type $0B (bank $05 $A0E3): the lift at the bottom of a rise ------------- */

/* $05A141: the view carried up half a pixel a frame ($FA, $FB the
 * screens); at the top, the room above ($29 $2B, the screen $15). */
static void rise_up(Mm5Machine *m, uint8_t x)
{
    unsigned b = O(MM5_O_YFRAC, x) < 0x80u;
    uint8_t a;
    O(MM5_O_YFRAC, x) = (uint8_t)(O(MM5_O_YFRAC, x) - 0x80u);
    a = (uint8_t)(R(0xFA) - b);
    if (R(0xFA) < b) {
        ++R(0xFB);
        a = (uint8_t)(a - 0x10u);
    }
    R(0xFA) = a;
    R(0x76) = a;
    if (a != 0u || R(0x24) != 0x1Du) { return; }
    R(0x24) = 0x16u;
    R(0x2B) = 0u;
    R(0x2A) = 0u;
    R(0x25) = 0u;
    R(0xFB) = 0u;
    R(0x29) = 0x2Bu;
    R(0x28) = 1u;
    R(0xF9) = 0x15u;
    R(0x0348) = 0x15u;
    O(MM5_O_XHI, x) = 0x15u;
    mm5_mirroring(m, 1u);
    mm5_handler(m, x, 0xA18Fu);
}

/* $05A122: the rows drawn ($1E), the split set ($9B $BF, $99 2). */
static void rise_wait(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    R(0x9B) = 0xBFu;
    R(0x99) = 2u;
    R(0x25) = 0x1Du;
    R(0x24) = 0x14u;
    mm5_handler(m, x, 0xA141u);
}

static void rise(Mm5Machine *m, uint8_t x)
{
    R(0x74) = 0xFFu;
    R(0x46) = 0xFFu;
    R(0x75) = 0u;
    R(0x76) = 0u;
    if (mm5_touch(m, x)) { return; }
    R(0xFB) = 0u;
    O(MM5_O_YFRAC, x) = 0u;
    mm5_mirroring(m, 0u);
    R(0x1E) = 0x80u;
    R(0x23) = 0x1Du;
    HIT(x) = 3u;
    O(MM5_O_YLO, x) = 0xC8u;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 2u);
    mm5_handler(m, x, 0xA122u);
    rise_wait(m, x);
}

/* ---- type $0A (bank $0A $A408): the long rise ---------------------------------- */

/* $0AA4AA / $0AA4AF: the view up by its speed ($FA), and the split's
 * scroll ($75/$76) by twice it. */
static void climb_move(Mm5Machine *m, uint8_t x, int stop)
{
    unsigned b;
    uint8_t a;
    if (stop) { O(MM5_O_YSFRAC, x) = 0u; }
    b = O(MM5_O_YFRAC, x) < O(MM5_O_YSFRAC, x);
    O(MM5_O_YFRAC, x) = (uint8_t)(O(MM5_O_YFRAC, x) - O(MM5_O_YSFRAC, x));
    a = (uint8_t)(R(0xFA) - O(MM5_O_YSPEED, x) - b);
    if ((unsigned)R(0xFA) < (unsigned)O(MM5_O_YSPEED, x) + b) { a = (uint8_t)(a - 0x10u); }
    R(0xFA) = a;
    R(0x00) = (uint8_t)(O(MM5_O_YSFRAC, x) << 1);
    R(0x01) = (uint8_t)((O(MM5_O_YSPEED, x) << 1) | (O(MM5_O_YSFRAC, x) >> 7));
    b = R(0x75) < R(0x00);
    R(0x75) = (uint8_t)(R(0x75) - R(0x00));
    a = (uint8_t)(R(0x76) - R(0x01) - b);
    b = (unsigned)R(0x76) < (unsigned)R(0x01) + b;
    R(0x76) = a;
    if (b) { R(0x76) = (uint8_t)(a - 0x10u); }
}

/* $0AA484: slowing to 1; at the top ($FA 0) the lift gone. */
static void climb_slow(Mm5Machine *m, uint8_t x)
{
    unsigned b = O(MM5_O_YSFRAC, x) < 0x10u;
    O(MM5_O_YSFRAC, x) = (uint8_t)(O(MM5_O_YSFRAC, x) - 0x10u);
    O(MM5_O_YSPEED, x) = (uint8_t)(O(MM5_O_YSPEED, x) - b);
    if (O(MM5_O_YSPEED, x) != 0u) { climb_move(m, x, 0); return; }
    O(MM5_O_YSPEED, x) = 1u;
    if (R(0xFA) != 0u) { climb_move(m, x, 1); return; }
    R(0x55) = 0u;
    mm5_mirroring(m, 1u);
    mm5_slot_delete(m, x);
}

/* $0AA459: speeding up to 4, $68 frames at it, then slowing. */
static void climb_fast(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)O(MM5_O_YSFRAC, x) + 0x10u;
    O(MM5_O_YSFRAC, x) = (uint8_t)s;
    O(MM5_O_YSPEED, x) = (uint8_t)(O(MM5_O_YSPEED, x) + (s >> 8));
    if (O(MM5_O_YSPEED, x) != 4u) { climb_move(m, x, 0); return; }
    if (--O(MM5_O_VARA, x) != 0u) { climb_move(m, x, 1); return; }
    mm5_sfx(m, 0x32u, x);
    mm5_handler(m, x, 0xA484u);
    climb_move(m, x, 0);
}

/* $0AA42D: the rows drawn ($1E): the split, the rumble. */
static void climb_wait(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 0u;
    mm5_mirroring(m, 0u);
    R(0x9B) = 0xBFu;
    R(0x99) = 2u;
    ++R(0xFD);
    O(MM5_O_VARA, x) = 0x68u;
    mm5_sfx(m, 0x31u, x);
    mm5_handler(m, x, 0xA459u);
}

/* $0AA408: him right of $80: the rows above drawn ($1E, $23). */
static void climb(Mm5Machine *m, uint8_t x)
{
    R(0x74) = 0xFFu;
    R(0x75) = 0u;
    R(0x76) = 0u;
    if (R(0x0330) < 0x80u) { return; }
    R(0x1E) = 0x80u;
    R(0x55) = 0x80u;
    R(0x23) = 0x1Cu;
    mm5_handler(m, x, 0xA42Du);
    climb_wait(m, x);
}

/* ---- type $0C (bank $05 $A190): a block crumbling under him (mm5_player.c) -- */

/* $05A190: after $2A frames (not while a block is drawn, $1C) drawn gone
 * ($D7DB, tile 0) and falling; below the screen, hidden; $10 or more off
 * the view, its mark ($0680) cleared and gone. */
static void crumbling(Mm5Machine *m, uint8_t x)
{
    uint8_t a, y;
    unsigned b;
    int c;
    if (O(MM5_O_VARA, x) != 0u) {
        if (R(0x1C) != 0u) { goto edge; }
        if (--O(MM5_O_VARA, x) != 0u) { goto edge; }
        R(0x22) = O(MM5_O_VARB, x);
        R(0x10) = O(MM5_O_VARC, x);
        mm5_block_draw(m, x, 0u, 1);
        mm5_anim_set(m, x, 0x69u);
    }
    if (!(O(MM5_O_FLAGS, x) & 4u)) {
        mm5_gravity_process(m, x);
        if (O(MM5_O_YHI, x) != 0u) {
            O(MM5_O_YLO, x) = 0u;
            O(MM5_O_YHI, x) = 0u;
            O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 4u);
        }
    }
edge:
    b = O(MM5_O_XLO, x) < R(0xFC);
    R(0x00) = (uint8_t)(O(MM5_O_XLO, x) - R(0xFC));
    a = (uint8_t)(O(MM5_O_XHI, x) - R(0xF9) - b);
    c = (unsigned)O(MM5_O_XHI, x) >= (unsigned)R(0xF9) + b;
    if (a == 0u) { return; }
    a = R(0x00);
    if (!c) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    if (a < 0x10u) { return; }
    y = (uint8_t)(((O(MM5_O_VARB, x) & 1u) << 2) | O(MM5_O_VARC, x));
    R(0x00) = RD(0xF2BAu + y);
    y = (uint8_t)((O(MM5_O_VARB, x) >> 1) | RD(0xF2C2u + (O(MM5_O_XHI, x) & 1u)));
    R(0x0680u + y) = (uint8_t)(R(0x0680u + y) & R(0x00));
    mm5_slot_delete(m, x);
}

/* ---- Gyro Man (type $6E, bank $06 $A455): his gyros $6F, his flight $80 ----- */

static void gyro_fire(Mm5Machine *m, uint8_t x, uint8_t spd, uint8_t type);

/* $06A58A: standing again. */
static void gyro_stand(Mm5Machine *m, uint8_t x)
{
    mm5_handler(m, x, 0xA455u);
}

/* $06A579: down to the floor. */
static void gyro_land(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    if (!mm5_fall(m, x, &y)) { return; }
    mm5_anim_set(m, x, 0x12u);
    O(MM5_O_VARA, x) = 0x1Eu;
    gyro_stand(m, x);
}

/* $06A54D: his flight's gyro gone: over him ($20-$E0), down. */
static void gyro_over(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) == 0x80u) { return; }
    y = R(0x0330);
    if (y < 0x20u) { y = 0x20u; }
    else if (y >= 0xE0u) { y = 0xE0u; }
    O(MM5_O_XLO, x) = y;
    mm5_handler(m, x, 0xA579u);
    mm5_speed_y_reset(m, x);
    gyro_land(m, x);
}

/* $06A50A: flying up (a puff, type $6D, after 8); at the top a gyro that
 * flies to over him ($80). */
static void gyro_up(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) == 0u) {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0u;
        O(MM5_O_LIFE, y) = 0u;
        O(MM5_O_TYPE, y) = 0x6Du;
        mm5_spawn_at(m, x, y, 0x17u);
    }
    if (!mm5_move_up_probe(m, x, 0x1Du)) { return; }
    mm5_handler(m, x, 0xA54Du);
    gyro_fire(m, x, 4u, 0x80u);
}

/* $06A4CF: the flight's pose. */
static void gyro_rise(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_ANIM, x) != 0x15u) {
        if (O(MM5_O_TIMER, x) != 0x0Au) { return; }
        mm5_anim_set(m, x, 0x15u);
        O(MM5_O_VARA, x) = 0x14u;
    }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x16u);
    O(MM5_O_VARA, x) = 8u;
    mm5_handler(m, x, 0xA50Au);
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 3u;
    gyro_up(m, x);
}

/* $06A493: the throw: at frame 1 a gyro ($6F); his gyro gone, standing. */
static void gyro_throw(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_ANIM, x) == 0x12u) {
        y = O(MM5_O_VARB, x);
        if (O(MM5_O_TYPE, y) == 0x6Fu) { return; }
        gyro_stand(m, x);
        return;
    }
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) == 1u) { gyro_fire(m, x, 3u, 0x6Fu); return; }
    if (O(MM5_O_FRAME, x) != 6u) { return; }
    mm5_anim_set(m, x, 0x12u);
}

/* $06A595: a gyro ($0E its type, $0F its speed both ways), behind the
 * background's front. */
static void gyro_fire(Mm5Machine *m, uint8_t x, uint8_t spd, uint8_t type)
{
    uint8_t y;
    R(0x0F) = spd;
    R(0x0E) = type;
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x91u;
    O(MM5_O_TYPE, y) = R(0x0E);
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x51u);
    mm5_spawn_offset(m, x, y, 0x18u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 0x10u);
    O(MM5_O_YSPEED, y) = R(0x0F);
    O(MM5_O_XSPEED, y) = R(0x0F);
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_VARB, x) = y;
}

/* $06A455: standing ($0468), then at random ($E4) a throw or the flight. */
static void gyro_man(Mm5Machine *m, uint8_t x)
{
    unsigned b;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);                                /* (the carry clear) */
    if (O(MM5_O_VARA, x) != 0u) { --O(MM5_O_VARA, x); return; }
    b = 1u;                                            /* SBC with the carry clear */
    R(0xE4) = (uint8_t)(R(0xE7) - R(0xE4) - b);
    if (!(R(0xE4) & 1u)) {
        mm5_handler(m, x, 0xA493u);
        mm5_anim_set(m, x, 0x13u);
        gyro_throw(m, x);
        return;
    }
    mm5_handler(m, x, 0xA4CFu);
    mm5_anim_set(m, x, 0x14u);
    gyro_rise(m, x);
}

/* $06A613: waiting ($0468), then up or down at him. */
static void gyro_turned(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) { --O(MM5_O_VARA, x); return; }
    mm5_move_dir_y(m, x);
}

/* $06A5D3 (type $6F): his gyro along; past him, it turns up or down. */
static void gyro_gyro(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_move_dir_x(m, x);
    y = O(MM5_O_XLO, x);
    if (O(MM5_O_DIR, x) & 1u) {
        if (y < R(0x0330)) { return; }
    } else if (y >= R(0x0330)) {
        return;
    }
    y = 8u;
    if (O(MM5_O_YLO, x) < R(0x0378)) {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xEFu);
        y = 4u;
    }
    O(MM5_O_DIR, x) = y;
    mm5_handler(m, x, 0xA613u);
    O(MM5_O_VARA, x) = 0x14u;
    gyro_turned(m, x);
}

/* $06A63A: waiting, then at him along. */
static void gyro_across(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        mm5_face_player(m, x);
    }
    mm5_move_dir_x(m, x);
}

/* $06A620 (type $80): his flight's gyro, down to his height. */
static void gyro_drop(Mm5Machine *m, uint8_t x)
{
    mm5_move_down_alt(m, x);
    if (O(MM5_O_YLO, x) < R(0x0378)) { return; }
    O(MM5_O_VARA, x) = 0x14u;
    mm5_handler(m, x, 0xA63Au);
    gyro_across(m, x);
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_gyro[] = {
    { 0x1Cu, 0x901Bu, t12 },
    { 0x1Cu, 0x9038u, t12_pose },
    { 0x1Cu, 0x905Du, t12_fall },
    { 0x1Du, 0xA1E6u, t3d },
    { 0x1Du, 0xA20Fu, t3d_down },
    { 0x1Du, 0xA228u, t3d_side },
    { 0x1Du, 0xA266u, t3d_up },
    { 0x1Du, 0xA64Au, t52 },
    { 0x1Du, 0xA66Cu, t52_jump },
    { 0x1Du, 0xA31Fu, t54 },
    { 0x1Du, 0xA333u, t54_walk },
    { 0x1Du, 0xA579u, t5d },
    { 0x1Du, 0xA5BEu, t5d_open },
    { 0x1Du, 0xAC0Fu, t64 },
    { 0x1Du, 0xA965u, t66 },
    { 0x1Du, 0xA993u, t66_bob },
    { 0x1Du, 0xA9CFu, t66_dive },
    { 0x05u, 0xA190u, crumbling },
    { 0x05u, 0xA0E3u, rise },
    { 0x05u, 0xA122u, rise_wait },
    { 0x05u, 0xA141u, rise_up },
    { 0x05u, 0xA18Fu, NULL },
    { 0x0Au, 0xA408u, climb },
    { 0x0Au, 0xA42Du, climb_wait },
    { 0x0Au, 0xA459u, climb_fast },
    { 0x0Au, 0xA484u, climb_slow },
    { 0x06u, 0xA455u, gyro_man },
    { 0x06u, 0xA493u, gyro_throw },
    { 0x06u, 0xA4CFu, gyro_rise },
    { 0x06u, 0xA50Au, gyro_up },
    { 0x06u, 0xA54Du, gyro_over },
    { 0x06u, 0xA579u, gyro_land },
    { 0x06u, 0xA58Au, gyro_stand },
    { 0x06u, 0xA5D3u, gyro_gyro },
    { 0x06u, 0xA613u, gyro_turned },
    { 0x06u, 0xA620u, gyro_drop },
    { 0x06u, 0xA63Au, gyro_across },
};

int mm5_gyro_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_gyro, sizeof k_gyro / sizeof k_gyro[0], m, x, bank, h);
}
