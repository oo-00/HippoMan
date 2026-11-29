/* mm5_dark.c -- the routines of Proto Man's castle's stages ($26 = 8-$0B:
 * Dark Man's) and their bosses (docs/MM456_PORT_PLAN.md, Q6): bank $1C
 * $8xxx, bank $1D and the stages' banks, transcribed.  Dispatched by
 * handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"
#include "core/mm5_camera.h"

/* ---- type $4C (bank $1D $BA7D): the blocks that come and go ------------- */

/* $1DBA9D: every $3C frames the next group of blocks from the list at
 * $BAF6 (X, Y, then 1: more of the group, 0: the group's end, $FF: the
 * list again from its start $0498): type 1, animation $B9, sound $39. */
static void blocks(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x3Cu;
        for (;;) {
            y = mm5_free_y(m);
            if (!m->carry) {
                uint8_t k;
                mm5_sfx(m, 0x39u, x);
                mm5_spawn_at(m, x, y, 0xB9u);
                O(MM5_O_TYPE, y) = 1u;
                HIT(y) = 0u;
                O(MM5_O_FLAGS, y) = 2u;
                k = O(MM5_O_VARB, x);
                O(MM5_O_XLO, y) = RD(0xBAF6u + k);
                O(MM5_O_YLO, y) = RD(0xBAF7u + k);
                x = R(0xA6);
            }
            y = O(MM5_O_VARB, x);
            O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) + 3u);
            a = RD(0xBAF8u + y);
            if (a == 0u) { break; }
            if (a & 0x80u) { O(MM5_O_VARB, x) = O(MM5_O_VARC, x); break; }
        }
    }
    --O(MM5_O_VARA, x);
}

static void t4c(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (++O(MM5_O_VARA, x) != 0x3Cu) { return; }
    mm5_handler(m, x, 0xBA9Du);
    y = O(MM5_O_XHI, x);
    O(MM5_O_VARB, x) = O(MM5_O_VARC, x) = RD(0xBAE3u + y);
    blocks(m, x);
}

/* ---- type $5C (bank $1C $9C8A): the one that homes in and holds on ------ */

/* $1C9CB3 / $1C9D1C: the move; then (holding) his move since last frame
 * ($3E, $3C/$3D) added. */
static void follow(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    --O(MM5_O_VARB, x);
    a = (uint8_t)(O(MM5_O_YLO, 0u) - R(0x3E));
    if (a != 0u) { O(MM5_O_YLO, x) = (uint8_t)(a + O(MM5_O_YLO, x)); }
    {
        unsigned d = (unsigned)O(MM5_O_XLO, 0u) - R(0x3C);
        unsigned b = d > 0xFFu;
        R(0x00) = (uint8_t)d;
        R(0x01) = (uint8_t)(O(MM5_O_XHI, 0u) - R(0x3D) - b);
        if ((R(0x00) | R(0x01)) != 0u) {
            unsigned s = (unsigned)O(MM5_O_XLO, x) + R(0x00);
            O(MM5_O_XLO, x) = (uint8_t)s;
            O(MM5_O_XHI, x) = (uint8_t)(O(MM5_O_XHI, x) + R(0x01) + (s > 0xFFu));
        }
    }
}

/* $1C9CFF: direction a (its speed row 8). */
static void circle(Mm5Machine *m, uint8_t x, uint8_t a)
{
    mm5_speed_dir(m, x, a, 8u);
    if (a == 0x0Cu && --O(MM5_O_VARC, x) == 0u) {
        mm5_handler(m, x, 0x9CB3u);
        mm5_move_dir_x(m, x);
        mm5_move_dir_y(m, x);
        return;
    }
    follow(m, x);
}

/* $1C9CEA: holding on, round him. */
static void hold(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    if (O(MM5_O_VARB, x) != 0u) { follow(m, x); return; }
    O(MM5_O_VARB, x) = 6u;
    --O(MM5_O_VARA, x);
    a = (uint8_t)(O(MM5_O_VARA, x) & 0x0Fu);
    O(MM5_O_VARA, x) = a;
    circle(m, x, a);
}

/* $1C9CB3: on its way (after the hold). */
static void away(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
}

static void t5c(Mm5Machine *m, uint8_t x)
{
    uint8_t keep = O(MM5_O_YLO, 0u), a;
    int c;
    a = (uint8_t)(keep - 0x20u);
    if (keep < 0x20u) { a = 0u; }
    O(MM5_O_YLO, 0u) = a;
    if (mm5_distance_to_player(m, x, &c) >= 3u || mm5_vdistance_to_player(m, x, &c) >= 3u) {
        mm5_speed_dir(m, x, mm5_angle_to_player(m, x), 8u);
        O(MM5_O_YLO, 0u) = keep;
        away(m, x);
        return;
    }
    O(MM5_O_YLO, x) = O(MM5_O_YLO, 0u);
    O(MM5_O_XLO, x) = O(MM5_O_XLO, 0u);
    O(MM5_O_XHI, x) = O(MM5_O_XHI, 0u);
    O(MM5_O_YLO, 0u) = keep;
    mm5_handler(m, x, 0x9CEAu);
    O(MM5_O_VARB, x) = 3u;
    O(MM5_O_VARC, x) = 6u;
    O(MM5_O_VARA, x) = 0x0Cu;
    circle(m, x, 0x0Cu);
}

/* ---- Dark Man 1 (type $96, bank $09 $A2EB): walks at Mega Man, fires ---- */

static void dm1_walk(Mm5Machine *m, uint8_t x);

/* $09A3D1: his shot out; when none is left ($97), back to walking. */
static void dm1_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    for (y = 0x17u; y >= 8u; --y) {
        if (O(MM5_O_TYPE, y) == 0x97u) { return; }
    }
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    O(MM5_O_VARB, x) = 0x3Cu;
    mm5_handler(m, x, 0xA2FFu);
    mm5_anim_set(m, x, 0x53u);
    O(MM5_O_VARD, x) = O(MM5_O_LIFE, x);
}

/* $09A364: turned to Mega Man, the shot's pose ($54); at its 4th tick the
 * shot ($97, anim $51, 3 px a frame; aimed when $0498 is set). */
static void dm1_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_ANIM, x) != 0x54u) {
        mm5_anim_set(m, x, 0x54u);
        mm5_handler(m, x, 0xA364u);
    }
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    R(0x0F) = x;
    R(0x0E) = mm5_angle_to_player(m, x);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x97u;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x40u);
    mm5_spawn_offset(m, x, y, 0x51u);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 3u;
    if (O(MM5_O_VARC, x) != 0u) {
        mm5_speed_dir(m, y, R(0x0E), 0x10u);
        x = R(0x0F);
    }
    mm5_handler(m, x, 0xA3D1u);
    dm1_wait(m, x);
}

/* $09A2FF: a pause after a turn ($0468); walking at Mega Man ($0480 frames,
 * then a shot); hurt, faster below $12 and a shot aimed ($0498). */
static void dm1_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { O(MM5_O_VARD, x) = O(MM5_O_LIFE, x); return; }
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        mm5_anim_set(m, x, 0x53u);
    }
    if (--O(MM5_O_VARB, x) == 0u) {
        O(MM5_O_VARC, x) = 0u;
        dm1_fire(m, x);
        return;
    }
    a = O(MM5_O_LIFE, x);
    if (a != O(MM5_O_VARD, x)) {
        if (a < 0x12u) { O(MM5_O_XSPEED, x) = 1u; }   /* (below 8 too: its BNE falls through) */
        O(MM5_O_VARC, x) = 0xFFu;
        dm1_fire(m, x);
        return;
    }
    mm5_move_dir_x(m, x);
    a = O(MM5_O_DIR, x);
    mm5_face_player(m, x);
    if (a != O(MM5_O_DIR, x)) {
        O(MM5_O_VARA, x) = 0x1Eu;
        mm5_anim_set(m, x, 0x52u);
    }
    O(MM5_O_VARD, x) = O(MM5_O_LIFE, x);
}

static void t96(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARD, x) = 0x1Cu;
    O(MM5_O_VARB, x) = 0x3Cu;
    mm5_handler(m, x, 0xA2FFu);
    dm1_walk(m, x);
}

/* $09A2CE: a shot's flight. */
static void shot_fly(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
}

/* $09A65F: his shots' flight. */
static void move_x_plain(Mm5Machine *m, uint8_t x) { mm5_move_dir_x(m, x); }

/* $1C8541: slot x's X move, $0528 kept. */
static void move_x_keep(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = f;
}

/* ---- the boss of castle stage 2 (type $91, bank $09 $A05C) and its two
 * guards ($92) ---------------------------------------------------------- */

/* $09A000: two of type+1 either side ($0E = 1, 0: directions 2, 1; the
 * offset $10 = direction + $0D), anim $46, $40 frames a way, slot x's
 * ($0480); $91's at 0.5 a frame, others' 1. */
static void make_two(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x0E) = 1u;
    for (;;) {
        y = mm5_free_y(m);
        HIT(y) = 0xA0u;
        O(MM5_O_TYPE, y) = (uint8_t)(O(MM5_O_TYPE, x) + 1u);
        O(MM5_O_DIR, y) = (uint8_t)(R(0x0E) + 1u);
        R(0x10) = (uint8_t)(O(MM5_O_DIR, y) + R(0x0D));
        mm5_spawn_offset(m, x, y, 0x46u);
        O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 8u);
        O(MM5_O_YLO, y) = O(MM5_O_YLO, x);
        O(MM5_O_VARA, y) = 0x40u;
        O(MM5_O_VARB, y) = x;
        if (O(MM5_O_TYPE, x) == 0x91u) {
            O(MM5_O_XSFRAC, y) = 0x80u;
            O(MM5_O_XSPEED, y) = 0u;
        } else {
            O(MM5_O_XSFRAC, y) = 0u;
            O(MM5_O_XSPEED, y) = 1u;
        }
        if ((int8_t)--R(0x0E) < 0) { break; }
    }
}

/* $09A06D: its X kept ($0480, for the guards); a pause after a turn
 * ($0468, the anim back from $04B0); hurt below each of $A0E1's marks, a
 * new look ($A0E7), faster; walking at Mega Man. */
static void q9_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    O(MM5_O_VARB, x) = O(MM5_O_XLO, x);
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        mm5_anim_set(m, x, O(MM5_O_VARD, x));
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
    }
    y = O(MM5_O_VARC, x);
    a = RD(0xA0E1u + y);
    if (a != 0u && a >= O(MM5_O_LIFE, x)) {
        unsigned v;
        O(MM5_O_ANIM, x) = RD(0xA0E7u + y);
        O(MM5_O_FRAME, x) = (uint8_t)((O(MM5_O_FRAME, x) + 1u) & 3u);
        O(MM5_O_TIMER, x) = 0u;
        v = (unsigned)O(MM5_O_XSFRAC, x) + 0x40u;
        O(MM5_O_XSFRAC, x) = (uint8_t)v;
        O(MM5_O_XSPEED, x) = (uint8_t)(O(MM5_O_XSPEED, x) + (v > 0xFFu));
        ++O(MM5_O_VARC, x);
    }
    mm5_move_dir_x(m, x);
    a = O(MM5_O_DIR, x);
    mm5_face_player(m, x);
    if (a == O(MM5_O_DIR, x)) { return; }
    O(MM5_O_VARD, x) = O(MM5_O_ANIM, x);
    O(MM5_O_VARA, x) = 0x78u;
    mm5_anim_set(m, x, 0x41u);
}

static void t91(Mm5Machine *m, uint8_t x)
{
    R(0x0D) = 0x57u;
    make_two(m, x);
    mm5_handler(m, x, 0xA06Du);
    q9_walk(m, x);
}

/* $09A0ED: a guard: to and fro ($40 frames a way), carried by its
 * master's move (gone with it). */
static void guard(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    move_x_keep(m, x);
    if (--O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x40u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    }
    R(0x01) = 0u;
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x91u) { mm5_slot_delete(m, x); return; }
    R(0x00) = (uint8_t)(O(MM5_O_XLO, y) - O(MM5_O_VARB, y));
    if (R(0x00) == 0u) { return; }
    if (R(0x00) & 0x80u) { R(0x01) = 0xFFu; }
    {
        unsigned v = (unsigned)O(MM5_O_XLO, x) + R(0x00);
        O(MM5_O_XLO, x) = (uint8_t)v;
        O(MM5_O_XHI, x) = (uint8_t)(O(MM5_O_XHI, x) + R(0x01) + (v > 0xFFu));
    }
}

/* ---- Dark Man 3 (type $93, bank $09 $A12F) --------------------------------- */

static void dm3(Mm5Machine *m, uint8_t x);

/* $09A2C3: back to the start. */
static void dm3_again(Mm5Machine *m, uint8_t x) { mm5_handler(m, x, 0xA12Fu); }

/* $09A2B5: his spread out; when none is left ($95), again. */
static void dm3_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0x17u; y >= 8u; --y) {
        if (O(MM5_O_TYPE, y) == 0x95u) { return; }
    }
    dm3_again(m, x);
}

/* $09A255: close: turned to him, at frame 8 three rings ($95, anim $50,
 * angles a step either side of his); at 9 the wait. */
static void dm3_spread(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) == 9u) {
        mm5_anim_set(m, x, 0x4Bu);
        mm5_handler(m, x, 0xA2B5u);
        dm3_wait(m, x);
        return;
    }
    if (O(MM5_O_FRAME, x) != 8u) { return; }
    R(0x0F) = x;
    R(0x0E) = (uint8_t)(mm5_angle_to_player(m, x) - 1u);
    R(0x0D) = 2u;
    for (;;) {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 6u;
        O(MM5_O_TYPE, y) = 0x95u;
        mm5_spawn_at(m, x, y, 0x50u);
        R(0x0E) = (uint8_t)(R(0x0E) & 0x0Fu);
        mm5_speed_dir(m, y, R(0x0E), 8u);
        x = R(0x0F);
        ++R(0x0E);
        if ((int8_t)--R(0x0D) < 0) { return; }
    }
}

/* $09A238: walking ($0468 frames; turned at a wall), then a pause ($0498). */
static void dm3_walk(Mm5Machine *m, uint8_t x)
{
    if (mm5_move_dir_x_probe(m, x, 0x1Eu)) { mm5_turn(m, x); }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARC, x) = 0x10u;
    mm5_anim_set(m, x, 0x4Bu);
    dm3_again(m, x);
}

/* $09A211: coming down; landed, frame 2, then (8 ticks) again. */
static void dm3_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    if (O(MM5_O_FRAME, x) != 2u) {
        O(MM5_O_TIMER, x) = 0u;
        if (!mm5_fall(m, x, &y)) {
            (void)mm5_move_dir_x_probe(m, x, 0x1Eu);
            return;
        }
        O(MM5_O_FRAME, x) = 2u;
    }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    dm3_again(m, x);
}

/* $09A19C: the jump: rising (anim $4C), then at the top shots at him
 * ($4F: $94, every other frame to 9), then the fall. */
static void dm3_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_ANIM, x) != 0x4Fu) {
        if (O(MM5_O_FRAME, x) == 0u) { return; }
        if (!(O(MM5_O_YSPEED, x) & 0x80u)) { dm3_fall(m, x); return; }
        mm5_anim_set(m, x, 0x4Fu);
    }
    {                                                  /* $1C850B: turned to him, the direction kept */
        uint8_t d = O(MM5_O_DIR, x);
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        O(MM5_O_DIR, x) = d;
    }
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    if (O(MM5_O_FRAME, x) == 9u) {
        mm5_anim_set(m, x, 0x4Cu);
        ++O(MM5_O_FRAME, x);
        mm5_handler(m, x, 0xA211u);
        dm3_fall(m, x);
        return;
    }
    if (O(MM5_O_FRAME, x) & 1u) { return; }
    R(0x0E) = mm5_angle_to_player(m, x);
    R(0x0F) = x;
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x86u;
    O(MM5_O_TYPE, y) = 0x94u;
    R(0x00) = 0x13u;
    if (O(MM5_O_FLAGS, x) & 0x20u) { ++R(0x00); }
    R(0x10) = R(0x00);
    mm5_spawn_offset(m, x, y, 0x51u);
    mm5_speed_dir(m, y, R(0x0E), 0x10u);
}

/* $09A12F: a pause ($0498); then: held ($54), a jump at him; close, the
 * spread; else by the random number a walk (3 in 4) or the jump. */
static void dm3(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    int c;
    if (O(MM5_O_VARC, x) != 0u) { --O(MM5_O_VARC, x); return; }
    if (R(0x54) == 0u) {
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        a = mm5_distance_to_player(m, x, &c);
        if (a < 0x40u) {
            mm5_anim_set(m, x, 0x4Eu);
            mm5_handler(m, x, 0xA255u);
            dm3_spread(m, x);
            return;
        }
        a = (uint8_t)(a + R(0xE7) + 1u);              /* (the CMP's carry) */
        R(0xE6) = a;
        if ((a & 3u) != 0u) {
            O(MM5_O_XSFRAC, x) = 0u;
            O(MM5_O_XSPEED, x) = 1u;
            mm5_anim_set(m, x, 0x4Du);
            O(MM5_O_VARA, x) = 0x0Fu;
            mm5_handler(m, x, 0xA238u);
            dm3_walk(m, x);
            return;
        }
    }
    a = mm5_distance_to_player(m, x, &c);
    mm5_catapult(m, x, 1u, (uint8_t)(a >> 1));
    mm5_anim_set(m, x, 0x4Cu);
    mm5_handler(m, x, 0xA19Cu);
    dm3_air(m, x);
}

/* $09A2D4: his rings: touching him (not hurt, $30 < 6), the colours at
 * $0612/$0616 white and he is held ($54 = $FF). */
static void ring(Mm5Machine *m, uint8_t x)
{
    int y;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (mm5_touch(m, x)) { return; }
    if (R(0x30) >= 6u) { return; }
    for (y = 1; y >= 0; --y) { R(0x0612u + (unsigned)y) = R(0x0616u + (unsigned)y) = 0x20u; }
    R(0x18) = 0xFFu;
    R(0x54) = 0xFFu;
}

/* ---- the bosses' shared start (bank $1C) --------------------------------- */

/* $1C84A6: Mega Man held for the boss (state $19) and its music ($0A; $16
 * for type $AA); 0 (the carry clear) when started now. */
int mm5_boss_start(Mm5Machine *m, uint8_t x)
{
    if (R(0x30) != 0u) { return 1; }
    R(0x30) = 0x19u;
    mm5_music(m, O(MM5_O_TYPE, x) == 0xAAu ? 0x16u : 0x0Au, x);
    return 0;
}

/* $1C8477: the boss's bar on ($2F, $56) and filling a unit every 4 frames
 * (sound $26); full, Mega Man free: 0 (the carry clear). */
int mm5_boss_bar(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_TIMER, x) = 0u;
    if (R(0x2F) == 0u) {
        O(MM5_O_LIFE, x) = 0u;
        R(0x2F) = 0x80u;
        R(0x56) = x;
    }
    if (R(0x9D) & 3u) { return 1; }
    mm5_sfx(m, 0x26u, x);
    if (++O(MM5_O_LIFE, x) != 0x1Cu) { return 1; }
    R(0x30) = 0u;
    return 0;
}

/* ---- Dark Man 4 (type $98, bank $09 $A405) and his two guards ($99) ------ */

static void dm4_stand(Mm5Machine *m, uint8_t x);

/* $09A52B: back to standing ($20 frames). */
static void dm4_again(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARB, x) = 0u;
    mm5_handler(m, x, 0xA444u);
    O(MM5_O_VARA, x) = 0x20u;
    mm5_anim_set(m, x, 0x47u);
}

/* $09A4D7: landed; the guards back home ($99 with $0498 clear: none). */
static void dm4_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0x17u; y >= 8u; --y) {
        if (O(MM5_O_TYPE, y) == 0x99u && O(MM5_O_VARC, y) == 0u) { return; }
    }
    dm4_again(m, x);
}

/* $09A49F: the jump at Mega Man; landed (frame 2, 8 ticks), the wait. */
static void dm4_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x1Cu;
    if (O(MM5_O_FRAME, x) == 0u) { return; }
    if (O(MM5_O_FRAME, x) != 2u) {
        O(MM5_O_TIMER, x) = 0u;
        if (!mm5_fall(m, x, &y)) { (void)mm5_move_dir_x_probe(m, x, 0x1Eu); return; }
        O(MM5_O_FRAME, x) = 2u;
    }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_anim_set(m, x, 0x47u);
    mm5_handler(m, x, 0xA4D7u);
    ++O(MM5_O_VARB, x);
    dm4_wait(m, x);
}

/* $09A480: crouched ($04C8 frames); the jump. */
static void dm4_crouch(Mm5Machine *m, uint8_t x)
{
    int c;
    if (--O(MM5_O_VARE, x) != 0u) { return; }
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    mm5_catapult(m, x, 1u, mm5_distance_to_player(m, x, &c));
    mm5_handler(m, x, 0xA49Fu);
    mm5_anim_set(m, x, 0x48u);
    dm4_air(m, x);
}

/* $09A4ED: the shots ($9A, anim $4A, 4 a frame) at the odd frames' 8th
 * tick; at frame 7, standing again. */
static void dm4_shoot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_FRAME, x) == 7u) { dm4_again(m, x); return; }
    if (!(O(MM5_O_FRAME, x) & 1u)) { return; }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_TYPE, y) = 0x9Au;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x51u);
    mm5_spawn_offset(m, x, y, 0x4Au);
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 4u;
}

/* $09A444: standing, turned to him ($0468 frames); then by the random
 * number the shots ($0480 = 3) or the crouch and jump ($0480 = 1). */
static void dm4_stand(Mm5Machine *m, uint8_t x)
{
    mm5_face_player(m, x);
    mm5_face_dir(m, x);                                /* (the carry clear after) */
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    R(0xE5) = (uint8_t)(R(0xE5) + R(0xE6));
    if (R(0xE5) & 1u) {
        O(MM5_O_VARB, x) = 3u;
        mm5_anim_set(m, x, 0x49u);
        mm5_handler(m, x, 0xA4EDu);
        return;
    }
    ++O(MM5_O_VARB, x);
    mm5_handler(m, x, 0xA480u);
    O(MM5_O_VARE, x) = 0x14u;
    dm4_crouch(m, x);
}

/* $09A42E: the guards made; standing. */
static void dm4_begin(Mm5Machine *m, uint8_t x)
{
    R(0x0D) = 0x3Bu;
    make_two(m, x);
    mm5_handler(m, x, 0xA444u);
    O(MM5_O_VARA, x) = 0x20u;
    dm4_stand(m, x);
}

/* $09A424: his bar filling; full, he can be hurt ($CC). */
static void dm4_fill(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_bar(m, x)) { return; }
    HIT(x) = 0xCCu;
    dm4_begin(m, x);
}

/* $09A405: at full energy, begun (again); else Mega Man on the floor
 * ($B4 down, state 0): held, the bar. */
static void t98(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_LIFE, x) == 0x1Cu) { dm4_begin(m, x); return; }
    if (R(0x30) != 0u) { return; }
    if (O(MM5_O_YLO, 0u) < 0xB4u) { return; }
    (void)mm5_boss_start(m, x);
    mm5_handler(m, x, 0xA424u);
    dm4_fill(m, x);
}

/* $09A62C: a guard back to its pace (1 a frame, facing Mega Man from its
 * master's X). */
static void g4_home(Mm5Machine *m, uint8_t x)
{
    uint8_t y, keep;
    O(MM5_O_XSPEED, x) = 1u;
    mm5_handler(m, x, 0xA545u);
    O(MM5_O_VARC, x) = 0u;
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x98u) { mm5_slot_delete(m, x); return; }
    keep = O(MM5_O_XLO, 0u);
    O(MM5_O_XLO, 0u) = O(MM5_O_XLO, y);
    mm5_face_player(m, x);
    O(MM5_O_XLO, 0u) = keep;
}

/* $09A60A: while he jumps, to and fro ($20 frames a way). */
static void g4_pace(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x98u) { mm5_slot_delete(m, x); return; }
    if (O(MM5_O_VARB, y) == 0u) { g4_home(m, x); return; }
    move_x_keep(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 0x20u;
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
}

/* $09A5BF: coming back; close to him ($20) it stops ($0498). */
static void g4_back(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x), a;
    if (O(MM5_O_TYPE, y) != 0x98u) { mm5_slot_delete(m, x); return; }
    a = O(MM5_O_VARB, y);
    if (a == 0u) { g4_home(m, x); return; }
    if (a != 2u) { return; }
    if (O(MM5_O_VARC, x) != 0u) { return; }
    mm5_move_dir_x(m, x);
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x98u) { mm5_slot_delete(m, x); return; }
    {
        unsigned lo = (unsigned)O(MM5_O_XLO, y) - O(MM5_O_XLO, x);
        unsigned hi = (unsigned)O(MM5_O_XHI, y) - O(MM5_O_XHI, x) - (lo > 0xFFu);
        a = (uint8_t)lo;
        if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    }
    if (a < 0x20u) { O(MM5_O_VARC, x) = 0xFFu; }
}

/* $09A583: out along the floor (4 a frame); past the screen's edge ($10 /
 * $F0 on the next screen), turned back. */
static void g4_out(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    mm5_move_dir_x(m, x);
    if (O(MM5_O_XHI, x) == O(MM5_O_XHI, 0u)) { return; }
    if (O(MM5_O_DIR, x) & 1u) {
        a = 0x10u;
        if (a >= O(MM5_O_XLO, x)) { return; }
    } else {
        a = 0xF0u;
        if (a < O(MM5_O_XLO, x)) { return; }
    }
    O(MM5_O_XLO, x) = a;
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_XSPEED, x) = 4u;
    mm5_handler(m, x, 0xA5BFu);
    g4_back(m, x);
}

/* $09A545: a guard pacing with its master; as he shoots ($0480 = 1) out,
 * as he jumps (2 up) to and fro faster. */
static void g4(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    move_x_keep(m, x);
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x98u) { mm5_slot_delete(m, x); return; }
    a = O(MM5_O_VARB, y);
    if (a == 0u) { return; }
    if (a == 1u) {
        O(MM5_O_XSPEED, x) = 4u;
        mm5_handler(m, x, 0xA583u);
        g4_out(m, x);
        return;
    }
    ++O(MM5_O_XSPEED, x);
    mm5_handler(m, x, 0xA60Au);
    O(MM5_O_VARA, x) = 0x10u;
    g4_pace(m, x);
}

/* ---- types $4A / $4B (bank $05 $A53D / $A5FE): castle stage 3's path of
 * blocks laid ahead ($4A) and taken up behind ($4B) ---------------------- */

/* $05A6BC: tile y put at slot x's block ($1ED806, its attribute kept);
 * on the screen's columns the queue at $07D0 made one or two of them
 * ($A7CF / $A7D8), $1C up. */
static void path_tile(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t keep, a;
    unsigned d, b;
    R(0x00) = y;
    keep = R(0x0640u + R(0x22));
    mm5_block_draw(m, x, R(0x00), 0);
    R(0x03) = R(0x0640u + R(0x22));
    R(0x0640u + R(0x22)) = keep;
    R(0x00) = (uint8_t)(R(0xFC) >> 3);
    R(0x01) = (uint8_t)((O(MM5_O_XLO, x) & 0xF0u) >> 3);
    d = (unsigned)R(0x01) - R(0x00);
    R(0x02) = (uint8_t)(d & 0x1Fu);
    b = (unsigned)O(MM5_O_XHI, x) - R(0xF9) - (d > 0xFFu);
    a = (uint8_t)b;
    if (a == 0u) {                                     /* $05A710 */
        if (R(0x25) == R(0x01) && O(MM5_O_XHI, x) != R(0x24)) { goto two; }
        ++R(0x01);                                     /* $05A71D */
        if (R(0x25) != R(0x01)) { goto attr; }
        if (O(MM5_O_XHI, x) != R(0x24)) { return; }
        if (R(0x28) & 1u) { goto attr; }
        goto two;
    }
    if (b > 0xFFu) {                                   /* $05A6FF */
        ++R(0x01);
        if (R(0x25) != R(0x01)) { return; }
        if (O(MM5_O_XHI, x) != R(0x24)) { return; }
        goto two;
    }
    if (a != 1u) { return; }
    if (R(0x02) != 0u) { return; }
    for (y = 0u; y != 9u; ++y) { R(0x07D0u + y) = R(0x07D0u + RD(0xA7CFu + y)); }   /* $05A737 */
    R(0x07D2) = R(0x07D6) = 0u;
    R(0x1C) = 0xFFu;
    return;
two:                                                   /* $05A751 */
    for (y = 0u; y != 0x0Du; ++y) { R(0x07D0u + y) = R(0x07D0u + RD(0xA7D8u + y)); }
    ++R(0x07D1);
    ++R(0x07D5);
    R(0x07D2) = R(0x07D6) = 0u;
attr:                                                  /* $05A76F */
    R(0x0640u + R(0x22)) = R(0x03);
    R(0x1C) = 0xFFu;
}

/* $05A5E6: its look (frame 2: held, drawn); the count. */
static void layer_look(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 2u) {
        O(MM5_O_TIMER, x) = 0u;
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 2u);
    }
    --O(MM5_O_VARA, x);
}

/* $05A5BE: the path's next leg ($A77D from $0480: blocks, direction; 0:
 * the end). */
static void layer_leg(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    O(MM5_O_VARB, x) = (uint8_t)(y + 2u);
    O(MM5_O_VARC, x) = RD(0xA77Du + y);
    O(MM5_O_DIR, x) = RD(0xA77Eu + y);
    if (O(MM5_O_DIR, x) != 0u) { layer_look(m, x); return; }
    mm5_anim_set(m, x, 0u);
    mm5_handler(m, x, 0xA5FDu);
}

/* $05A576: every 16 frames a block ($9C) where it is, kept in the list
 * at $06C0 ($43: X screen, $22, $10, tile), a step on. */
static void layer(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARA, x) != 0u) { layer_look(m, x); return; }
    O(MM5_O_FRAME, x) = O(MM5_O_TIMER, x) = 0u;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFDu);
    O(MM5_O_VARA, x) = 0x10u;
    mm5_block_pos(m, x);
    path_tile(m, x, 0x9Cu);
    y = R(0x43);
    R(0x06C0u + y) = O(MM5_O_XHI, x);
    R(0x06C1u + y) = R(0x22);
    R(0x06C2u + y) = R(0x10);
    R(0x06C3u + y) = 0x9Cu;
    R(0x43) = (uint8_t)(y + 4u);
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARC, x) != 0u) { layer_look(m, x); return; }
    layer_leg(m, x);
}

static void t4a(Mm5Machine *m, uint8_t x)
{
    int y;
    R(0x43) = 0u;
    for (y = 0x3F; y >= 0; --y) { R(0x06C0u + (unsigned)y) = 0u; }
    O(MM5_O_YSFRAC, x) = O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = O(MM5_O_XSPEED, x) = 0x10u;
    mm5_handler(m, x, 0xA576u);
    O(MM5_O_VARA, x) = 0x10u;
    if (O(MM5_O_XHI, x) != 0x0Fu) { O(MM5_O_VARB, x) = 0x26u; }
    layer_leg(m, x);
}

/* $05A693: the taker's look; the count. */
static void taker_look(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 2u) { mm5_anim_set(m, x, 0u); }
    --O(MM5_O_VARA, x);
}

/* $05A66B: its next leg. */
static void taker_leg(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    O(MM5_O_VARB, x) = (uint8_t)(y + 2u);
    O(MM5_O_VARC, x) = RD(0xA77Du + y);
    O(MM5_O_DIR, x) = RD(0xA77Eu + y);
    if (O(MM5_O_DIR, x) != 0u) { taker_look(m, x); return; }
    mm5_anim_set(m, x, 0u);
    mm5_handler(m, x, 0xA6BBu);
}

/* $05A646: every 16 frames the list's first block taken up (tile 0) as
 * it goes (anim $B8). */
static void taker(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARA, x) != 0u) { taker_look(m, x); return; }
    if (R(0x43) != 0u) {                               /* $05A6A3 */
        for (y = 0u; y != R(0x43); ++y) { R(0x06C0u + y) = R(0x06C4u + y); }
        R(0x43) = (uint8_t)(R(0x43) - 4u);
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    mm5_anim_set(m, x, 0xB8u);
    O(MM5_O_VARA, x) = 0x10u;
    mm5_block_pos(m, x);
    path_tile(m, x, 0u);
    if (--O(MM5_O_VARC, x) != 0u) { taker_look(m, x); return; }
    taker_leg(m, x);
}

/* $05A5FE: $A0 frames behind the layer, then after it. */
static void t4b(Mm5Machine *m, uint8_t x)
{
    if (++O(MM5_O_VARA, x) != 0xA0u) { return; }
    O(MM5_O_VARA, x) = O(MM5_O_VARB, x) = 0u;
    O(MM5_O_YSFRAC, x) = O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = O(MM5_O_XSPEED, x) = 0x10u;
    mm5_handler(m, x, 0xA646u);
    if (O(MM5_O_XHI, x) != 0x0Fu) { O(MM5_O_VARB, x) = 0x26u; }
    taker_leg(m, x);
    O(MM5_O_VARA, x) = 0u;
    ++O(MM5_O_VARC, x);
    O(MM5_O_YLO, x) = 0xF8u;
    taker(m, x);
}

/* ---- castle stage 4's scene: "Proto Man" (type $A2, bank $03 $A000), his
 * shots ($A3) and the real one ($A4) ------------------------------------ */

/* $1FEAE9 with Y: slot y's animation a from its start. */
static void anim_y(Mm5Machine *m, uint8_t y, uint8_t a)
{
    O(MM5_O_ANIM, y) = a;
    O(MM5_O_FRAME, y) = 0u;
    O(MM5_O_TIMER, y) = 0u;
}

/* $03A120: $3C frames. */
static void pm_wait(Mm5Machine *m, uint8_t x) { O(MM5_O_VARA, x) = 0x3Cu; }

/* $03A216: the pose ($9E) at the end. */
static void pm_pose(Mm5Machine *m, uint8_t x)
{
    if ((O(MM5_O_TIMER, x) | O(MM5_O_FRAME, x)) != 0u) { return; }
    mm5_anim_set(m, x, 0x9Eu);
    mm5_handler(m, x, 0xA215u);
}

/* $03A1D9: $1E frames, then a shot ($A3, anim $A6) up and left. */
static void pm_shoot2(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m);
    if (m->carry) { return; }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_spawn_at(m, x, y, 0xA6u);
    O(MM5_O_TYPE, y) = 0xA3u;
    O(MM5_O_XLO, y) = 0xC4u;
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 4u;
    O(MM5_O_YSFRAC, y) = 0x86u;
    O(MM5_O_YSPEED, y) = 1u;
    O(MM5_O_DIR, y) = 0x0Au;
    mm5_handler(m, x, 0xA216u);
}

/* $03A1AB: walking right to $D4 (frame 0), then the shot's wait. */
static void pm_right(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    mm5_move_right(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    if (0xD4u >= O(MM5_O_XLO, x)) { return; }
    O(MM5_O_XLO, x) = 0xD4u;
    mm5_anim_set(m, x, 0xA0u);
    mm5_handler(m, x, 0xA1D9u);
    O(MM5_O_VARA, x) = 0x1Eu;
    pm_shoot2(m, x);
}

/* $03A192: the real one ($0480) landed ($A4): off to the right. */
static void pm_seen(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    if (O(MM5_O_ANIM, y) != 0xA4u) { return; }
    mm5_anim_set(m, x, 0xA1u);
    mm5_handler(m, x, 0xA1ABu);
    pm_right(m, x);
}

/* $03A157: $E1 frames; the real one ($A4, anim $A2) dropping in at $24. */
static void pm_whistle(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARA, x) != 0u) { --O(MM5_O_VARA, x); return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0xA2u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 0x20u);
    O(MM5_O_TYPE, y) = 0xA4u;
    O(MM5_O_YLO, y) = 0u;
    O(MM5_O_XLO, y) = 0x24u;
    O(MM5_O_VARA, y) = x;
    mm5_hop_y(m, y);
    O(MM5_O_VARB, x) = y;
    mm5_handler(m, x, 0xA192u);
    pm_seen(m, x);
}

/* $03A137: $3C frames; the whistle ($9F; Mega Man's look $1F). */
static void pm_listen(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) { --O(MM5_O_VARA, x); return; }
    mm5_anim_set(m, x, 0x9Fu);
    anim_y(m, 0u, 0x1Fu);
    mm5_handler(m, x, 0xA157u);
    O(MM5_O_VARA, x) = 0xE1u;
    pm_whistle(m, x);
}

/* $03A126: the sound $30. */
static void pm_sound(Mm5Machine *m, uint8_t x)
{
    mm5_sfx(m, 0x30u, x);
    mm5_handler(m, x, 0xA137u);
    pm_wait(m, x);
}

/* $03A0F0: $28 frames; left to $A4 (frame 0), then the sound. */
static void pm_left2(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) { --O(MM5_O_VARA, x); return; }
    if (O(MM5_O_ANIM, x) != 0xA1u) { mm5_anim_set(m, x, 0xA1u); }
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    mm5_move_left(m, x);
    if (0xA4u < O(MM5_O_XLO, x)) { return; }
    O(MM5_O_XLO, x) = 0xA4u;
    mm5_anim_set(m, x, 0xA0u);
    mm5_handler(m, x, 0xA126u);
    pm_wait(m, x);
}

/* $03A0B2: $1C frames; a shot ($A3, anim $A6) left at him. */
static void pm_shoot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_TIMER, x) = 0u;
        y = mm5_free_y(m);
        if (!m->carry) {
            mm5_spawn_at(m, x, y, 0xA6u);
            O(MM5_O_TYPE, y) = 0xA3u;
            O(MM5_O_XLO, y) = 0xA4u;
            O(MM5_O_XSFRAC, y) = 0u;
            O(MM5_O_XSPEED, y) = 4u;
            O(MM5_O_DIR, y) = 2u;
            O(MM5_O_VARA, x) = 0x28u;
            mm5_handler(m, x, 0xA0F0u);
        }
    }
    --O(MM5_O_VARA, x);
}

/* $03A08C: walking left to $AC (frame 0), then the shot. */
static void pm_left(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    mm5_move_left(m, x);
    if (0xACu < O(MM5_O_XLO, x)) { return; }
    O(MM5_O_XLO, x) = 0xACu;
    mm5_anim_set(m, x, 0xA0u);
    mm5_handler(m, x, 0xA0B2u);
    O(MM5_O_VARA, x) = 0x1Cu;
    pm_shoot(m, x);
}

/* $03A076: $3C frames; he walks ($A1; Mega Man's look $0D). */
static void pm_start(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
        mm5_anim_set(m, x, 0xA1u);
        anim_y(m, 0u, 0x0Du);
    }
    pm_left(m, x);
}

/* $03A05A: Mega Man walked in to $84. */
static void pm_arrived(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_XLO, 0u) != 0x84u) { return; }
    O(MM5_O_VARA, x) = 0x3Cu;
    mm5_handler(m, x, 0xA076u);
    mm5_anim_set(m, x, 0xA0u);
}

/* $03A22E: the real one's handler after the fake's shot is blocked: the
 * fake's pieces ($A260: anim, type, Y, four times), then Dark Man 4
 * ($98) himself. */
static void pm_unmask(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    y = O(MM5_O_VARB, x);
    mm5_anim_set(m, x, RD(0xA260u + y));
    O(MM5_O_TYPE, x) = RD(0xA264u + y);
    O(MM5_O_YLO, x) = RD(0xA268u + y);
    O(MM5_O_VARA, x) = 8u;
    if ((int8_t)--O(MM5_O_VARB, x) >= 0) { return; }
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 0x98u;
    HIT(x) = 0u;
}

/* $03A000: in the room (state 0): Mega Man held ($11, walking in; his
 * energy kept in $0468), the sound $2F.  Again after a death ($69 = 4):
 * the boss's arrival ($B3) instead. */
static void ta2(Mm5Machine *m, uint8_t x)
{
    if (R(0x69) == 4u) {
        uint8_t k = R(0x0438u + x);
        mm5_slot_delete(m, x);
        R(0x0438u + x) = k;
        mm5_anim_set(m, x, 0x47u);
        O(MM5_O_TYPE, x) = 0xB3u;
        return;
    }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    if (R(0x30) != 0u) { return; }
    R(0x33) = R(0x34) = 0u;
    R(0x69) = 4u;                                      /* (a death from here on: the room again, $D474) */
    anim_y(m, 0u, 1u);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    O(MM5_O_VARA, 0u) = R(0xB0);
    O(MM5_O_VARB, 0u) = 0xFFu;
    R(0x30) = 0x11u;
    mm5_handler(m, x, 0xA05Au);
    mm5_sfx(m, 0x2Fu, x);
}

/* $03A26C: a shot ($A3); the fake's (anim $A5) at $D0 on: the real one's
 * shield ($2F, anim $42), the fake unmasked ($A22E), Mega Man free;
 * the others hit him: his energy down to 1 ($81), his look $11. */
static void ta3(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (O(MM5_O_ANIM, x) != 0xA5u) {
        if (mm5_touch(m, x)) { return; }
        mm5_slot_delete(m, x);
        mm5_sfx(m, 0x1Cu, x);
        if (O(MM5_O_ANIM, 0u) == 0x11u) { return; }
        anim_y(m, 0u, 0x11u);
        R(0xB0) = 0x81u;
        return;
    }
    if (O(MM5_O_XLO, x) < 0xD0u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0x42u);
    O(MM5_O_TYPE, y) = 0x2Fu;
    HIT(y) = 0u;
    y = O(MM5_O_VARA, x);
    anim_y(m, y, 0u);
    mm5_handler(m, y, 0xA22Eu);
    O(MM5_O_VARA, y) = 0x14u;
    O(MM5_O_VARB, y) = 3u;
    mm5_slot_delete(m, x);
    anim_y(m, 0u, 1u);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xDFu);
}

/* $03A3EA: gone up (a pause, anim $A2); off the top: Mega Man falls ($13). */
static void pr_leave(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARB, x) != 0u) {
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        mm5_anim_set(m, x, 0xA2u);
    }
    mm5_gravity_up(m, x);
    mm5_move_up_alt(m, x);
    if (O(MM5_O_YHI, x) == 0u) { return; }
    mm5_slot_delete(m, x);
    anim_y(m, 0u, 7u);
    O(MM5_O_YSFRAC, 0u) = 0x7Eu;
    O(MM5_O_YSPEED, 0u) = 4u;
    R(0x30) = 0x13u;
}

/* $03A390: Dark Man 4 there ($98): he jumps right to $94, lands (a spark
 * $6D, anim $63: its slot in Mega Man's $0480), then leaves. */
static void pr_jump2(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    if (O(MM5_O_TYPE, y) != 0x98u) { return; }
    mm5_gravity_process(m, x);
    mm5_move_right(m, x);
    if (0x94u >= O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = 0x94u;
    y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_anim_set(m, x, 0xA4u);
    mm5_spawn_at(m, x, y, 0x63u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) & 0xDFu);
    O(MM5_O_TYPE, y) = 0x6Du;
    O(MM5_O_YLO, y) = 0x98u;
    O(MM5_O_VARB, 0u) = y;
    HIT(y) = 0u;
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 0u;
    mm5_handler(m, x, 0xA3EAu);
    O(MM5_O_VARB, x) = 0x1Eu;
}

/* $03A35F: landed at $84; the jump right. */
static void pr_jump(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    if (0x84u >= O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = 0x84u;
    mm5_handler(m, x, 0xA390u);
    mm5_anim_set(m, x, 0xA4u);
    O(MM5_O_XSFRAC, x) = 0x20u;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_YSFRAC, x) = 0xD4u;
    O(MM5_O_YSPEED, x) = 2u;
}

/* $03A300: the fake at $D4: $3C frames, then his shot ($A3, anim $A5)
 * blocked, and the jump. */
static void pr_watch(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    if (O(MM5_O_XLO, y) != 0xD4u) { return; }
    if (--O(MM5_O_VARB, x) != 0u) { return; }
    mm5_anim_set(m, x, 0xA3u);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0xA5u);
    O(MM5_O_VARA, y) = O(MM5_O_VARA, x);
    O(MM5_O_VARB, y) = x;
    O(MM5_O_TYPE, y) = 0xA3u;
    O(MM5_O_XLO, y) = 0x2Cu;
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 4u;
    O(MM5_O_YSFRAC, y) = 0x50u;
    O(MM5_O_YSPEED, y) = 1u;
    O(MM5_O_DIR, y) = 5u;
    O(MM5_O_YSFRAC, x) = 0x2Fu;
    O(MM5_O_YSPEED, x) = 5u;
    mm5_handler(m, x, 0xA35Fu);
    pr_jump(m, x);
}

/* $03A2DF: the real Proto Man drops in to $84 ($A4). */
static void ta4(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    if (0x84u >= O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = 0x84u;
    mm5_anim_set(m, x, 0xA4u);
    mm5_handler(m, x, 0xA300u);
    O(MM5_O_VARB, x) = 0x3Cu;
    pr_watch(m, x);
}

/* ---- type $49 (bank $1D $B876): castle stage 4's shaft, the room let
 * down as its blocks are broken ------------------------------------------ */

/* $1DB96E: the next stops ($B9C0 by $0468: the height $0480, the screen
 * $0498) whose block is broken ($05DC); at $2A the rows' marks cleared. */
static void shaft_next(Mm5Machine *m, uint8_t x)
{
    for (;;) {
        uint8_t a = O(MM5_O_VARA, x), y, v;
        R(0x00) = RD(0xF2B2u + (a & 7u));
        if ((R(0x05DCu + (a >> 3)) & R(0x00)) == 0u) { return; }
        y = (uint8_t)(a * 3u);
        ++O(MM5_O_VARA, x);
        v = RD(0xB9C0u + y);
        if ((v & 0xF0u) == R(0xFA)) { continue; }
        O(MM5_O_VARB, x) = (uint8_t)(v & 0xF0u);
        O(MM5_O_VARC, x) = (uint8_t)(v & 0x0Fu);
        if (y == 0x2Au) {
            int k;
            for (k = 0x1F; k >= 0; --k) { R(0x0680u + (unsigned)k) = 0u; }
        }
    }
}

/* $1DB943: the bottom ($25 below $18): on to the room below (screen 2). */
static void shaft_out(Mm5Machine *m, uint8_t x)
{
    if (R(0x25) >= 0x18u) { return; }
    R(0x24) = 3u;
    R(0x2B) = R(0x2A) = R(0x25) = R(0xFB) = 0u;
    R(0x29) = 0x22u;
    R(0x28) = 1u;
    R(0xF9) = 2u;
    O(MM5_O_XHI, 0u) = 2u;
    O(MM5_O_XHI, x) = 2u;
    mm5_mirroring(m, 1u);
}

/* $1DB8E4: a shake ($2D frames), then the scroll down ($FA, $FB) by its
 * speed (up, gravity) to the stop. */
static void shaft_fall(Mm5Machine *m, uint8_t x)
{
    unsigned d;
    uint8_t a;
    int c;
    if (O(MM5_O_VARE, x) != 0u) {
        a = O(MM5_O_VARE, x);
        --O(MM5_O_VARE, x);
        R(0xFC) = (uint8_t)(a & 2u);
        shaft_next(m, x);
        return;
    }
    d = (unsigned)O(MM5_O_VARD, x) - O(MM5_O_YSFRAC, x);
    O(MM5_O_VARD, x) = (uint8_t)d;
    d = (unsigned)R(0xFA) - O(MM5_O_YSPEED, x) - (d > 0xFFu);
    a = (uint8_t)d;
    if (d > 0xFFu) {
        a = (uint8_t)(a - 0x10u);
        ++R(0xFB);
    }
    R(0xFA) = a;
    mm5_gravity_up(m, x);
    if (R(0xFB) < O(MM5_O_VARC, x)) { return; }
    if (R(0xFB) == O(MM5_O_VARC, x)) {
        c = O(MM5_O_VARB, x) >= R(0xFA);
        if (!c) { return; }
    }
    R(0xFA) = O(MM5_O_VARB, x);
    R(0xFB) = O(MM5_O_VARC, x);
    mm5_handler(m, x, 0xB8BBu);
    if (O(MM5_O_VARA, x) == 0x1Du) { mm5_handler(m, x, 0xB943u); }
}

/* $1DB8BB: a new stop found: the fall ($40 up, the shake $2D). */
static void shaft_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t b = O(MM5_O_VARB, x);
    shaft_next(m, x);
    if (b == O(MM5_O_VARB, x)) { return; }
    O(MM5_O_VARD, x) = O(MM5_O_YSFRAC, x) = 0x40u;
    O(MM5_O_YSPEED, x) = 0u;
    mm5_handler(m, x, 0xB8E4u);
    O(MM5_O_VARE, x) = 0x2Du;
    shaft_fall(m, x);
}

/* $1DB898: the room drawn; the split ($9B = $BF, $99 = 2), the columns
 * from $1D. */
static void shaft_room(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    R(0x0360) = 0u;
    ++R(0x46);
    R(0x9B) = 0xBFu;
    R(0x99) = 2u;
    R(0x25) = 0x1Du;
    R(0x24) = 1u;
    mm5_handler(m, x, 0xB8BBu);
    shaft_wait(m, x);
}

static void t49(Mm5Machine *m, uint8_t x)
{
    R(0x1E) = R(0x29) = 0x80u;
    R(0x23) = 4u;
    R(0x05DC) = R(0x05DD) = R(0x05DE) = R(0x05DF) = 0u;
    mm5_handler(m, x, 0xB898u);
    shaft_room(m, x);
}

static const Mm5RoutineAt k_dark[] = {
    { 0x1Du, 0xBA7Du, t4c },
    { 0x1Du, 0xBA9Du, blocks },
    { 0x1Cu, 0x9C8Au, t5c },
    { 0x1Cu, 0x9CEAu, hold },
    { 0x1Cu, 0x9CB3u, away },
    { 0x09u, 0xA2EBu, t96 },
    { 0x09u, 0xA2FFu, dm1_walk },
    { 0x09u, 0xA364u, dm1_fire },
    { 0x09u, 0xA3D1u, dm1_wait },
    { 0x09u, 0xA2CEu, shot_fly },
    { 0x09u, 0xA05Cu, t91 },
    { 0x09u, 0xA06Du, q9_walk },
    { 0x09u, 0xA0EDu, guard },
    { 0x09u, 0xA12Fu, dm3 },
    { 0x09u, 0xA19Cu, dm3_air },
    { 0x09u, 0xA211u, dm3_fall },
    { 0x09u, 0xA238u, dm3_walk },
    { 0x09u, 0xA255u, dm3_spread },
    { 0x09u, 0xA2B5u, dm3_wait },
    { 0x09u, 0xA2D4u, ring },
    { 0x09u, 0xA405u, t98 },
    { 0x09u, 0xA424u, dm4_fill },
    { 0x09u, 0xA444u, dm4_stand },
    { 0x09u, 0xA480u, dm4_crouch },
    { 0x09u, 0xA49Fu, dm4_air },
    { 0x09u, 0xA4D7u, dm4_wait },
    { 0x09u, 0xA4EDu, dm4_shoot },
    { 0x09u, 0xA545u, g4 },
    { 0x09u, 0xA583u, g4_out },
    { 0x09u, 0xA5BFu, g4_back },
    { 0x09u, 0xA60Au, g4_pace },
    { 0x09u, 0xA65Fu, move_x_plain },
    { 0x1Du, 0xB876u, t49 },
    { 0x1Du, 0xB898u, shaft_room },
    { 0x1Du, 0xB8BBu, shaft_wait },
    { 0x1Du, 0xB8E4u, shaft_fall },
    { 0x1Du, 0xB943u, shaft_out },
    { 0x03u, 0xA000u, ta2 },
    { 0x03u, 0xA05Au, pm_arrived },
    { 0x03u, 0xA076u, pm_start },
    { 0x03u, 0xA0B2u, pm_shoot },
    { 0x03u, 0xA0F0u, pm_left2 },
    { 0x03u, 0xA126u, pm_sound },
    { 0x03u, 0xA137u, pm_listen },
    { 0x03u, 0xA157u, pm_whistle },
    { 0x03u, 0xA192u, pm_seen },
    { 0x03u, 0xA1ABu, pm_right },
    { 0x03u, 0xA1D9u, pm_shoot2 },
    { 0x03u, 0xA215u, NULL },
    { 0x03u, 0xA216u, pm_pose },
    { 0x03u, 0xA22Eu, pm_unmask },
    { 0x03u, 0xA26Cu, ta3 },
    { 0x03u, 0xA2DFu, ta4 },
    { 0x03u, 0xA300u, pr_watch },
    { 0x03u, 0xA35Fu, pr_jump },
    { 0x03u, 0xA390u, pr_jump2 },
    { 0x03u, 0xA3EAu, pr_leave },
    { 0x05u, 0xA53Du, t4a },
    { 0x05u, 0xA576u, layer },
    { 0x05u, 0xA5FDu, NULL },
    { 0x05u, 0xA5FEu, t4b },
    { 0x05u, 0xA646u, taker },
    { 0x05u, 0xA6BBu, NULL },
};

int mm5_dark_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_dark, sizeof k_dark / sizeof k_dark[0], m, x, bank, h);
}
