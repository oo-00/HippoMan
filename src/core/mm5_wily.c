/* mm5_wily.c -- the routines of Dr. Wily's castle's stages ($26 = $0C-$0F)
 * and their bosses (docs/MM456_PORT_PLAN.md, Q6): bank $1C $8xxx, bank
 * $1D and banks $02-$05, $0A and $0D, transcribed.  Dispatched by handler
 * from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"
#include "core/mm5_game.h"

/* $1C8420: a boss's colours from ($00) coming up ($0468 less, $10 a step
 * every 4 frames: $0604-$060F and $0618-$061F); done ($0468 negative),
 * the others' shown ($0528 bit 2 cleared) and the bar ($1C8477); 0 (the
 * carry clear) when the bar is full. */
static int colours_up(Mm5Machine *m, uint8_t x)
{
    int y;
    if (!(O(MM5_O_VARA, x) & 0x80u)) {
        uint16_t p = (uint16_t)(R(0x00) | (R(0x01) << 8));
        unsigned v;
        if (R(0x9D) & 3u) { return 1; }
        for (y = 0x13; y >= 0; --y) {
            uint8_t a = RD((uint16_t)(p + (unsigned)y));
            a = a < O(MM5_O_VARA, x) ? 0x0Fu : (uint8_t)(a - O(MM5_O_VARA, x));
            if (y >= 0x0C) { R(0x060Cu + (unsigned)y) = R(0x062Cu + (unsigned)y) = a; }
            else { R(0x0604u + (unsigned)y) = R(0x0624u + (unsigned)y) = a; }
        }
        R(0x18) = 0xFFu;
        v = (unsigned)O(MM5_O_VARA, x) - 0x10u;
        O(MM5_O_VARA, x) = (uint8_t)v;
        if (v <= 0xFFu) { return 1; }
        for (y = 0x17; y != 7; --y) { R(0x0528u + (unsigned)y) = (uint8_t)(R(0x0528u + (unsigned)y) & 0xFBu); }
    }
    return mm5_boss_bar(m, x);
}

/* ---- Big Pets (type $4F, bank $02 $A000): Wily 1's boss --------------------- */

/* $02A067: every $D2 frames one or two of its pieces ($7B, anim $BE)
 * sent out ($A283 by the random number, never the same twice); its look
 * by the floor's halves ($78/$79 home: $C3, else $C2), the frame's box
 * ($A28B). */
static void bp_main(Mm5Machine *m, uint8_t x)
{
    uint8_t a, y;
    if (O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0xD2u;
        a = (uint8_t)(R(0xE4) + R(0xE7) + (m->carry ? 1u : 0u));
        a = (a & 3u) ? 1u : 0u;
        R(0x11) = R(0x12) = a;
        for (;;) {
            uint8_t k;
            y = mm5_free_y(m);
            if (m->carry) { break; }
            mm5_spawn_at(m, x, y, 0xBEu);
            O(MM5_O_TYPE, y) = 0x7Bu;
            O(MM5_O_YLO, y) = 0x34u;
            O(MM5_O_XLO, y) = 0xD8u;
            O(MM5_O_YSFRAC, y) = 0u;
            O(MM5_O_YSPEED, y) = 2u;
            R(0xE4) = (uint8_t)(R(0xE4) + R(0xE5));     /* (the carry clear: $FF16F's) */
            k = (uint8_t)(R(0xE4) & 7u);
            a = RD(0xA283u + k);
            if (a == R(0x12)) {
                k = (uint8_t)((k + 1u) & 7u);
                a = RD(0xA283u + k);
            }
            O(MM5_O_VARA, y) = a;
            R(0x12) = a;
            HIT(y) = 0xC0u;
            O(MM5_O_LIFE, y) = 1u;
            x = R(0xA6);
            if ((int8_t)--R(0x11) < 0) { break; }
        }
    }
    --O(MM5_O_VARA, x);
    a = 0xC2u;
    if ((R(0x78) == 0u || R(0x78) == 0xFFu) && (R(0x79) == 0u || R(0x79) == 0xFFu)) { a = 0xC3u; }
    if (a != O(MM5_O_ANIM, x)) { mm5_anim_set(m, x, a); }
    if (O(MM5_O_FRAME, x) == 2u) { O(MM5_O_TIMER, x) = 0u; }
    y = (uint8_t)((O(MM5_O_ANIM, x) == 0xC3u ? 3u : 0u) + O(MM5_O_FRAME, x));
    HIT(x) = (uint8_t)((HIT(x) & 0xBFu) | RD(0xA28Bu + y));
}

/* $02A040: its colours up ($A26F), then the bar. */
static void bp_colours(Mm5Machine *m, uint8_t x)
{
    R(0x00) = 0x6Fu;
    R(0x01) = 0xA2u;
    if (colours_up(m, x)) { return; }
    mm5_handler(m, x, 0xA067u);
    O(MM5_O_VARA, x) = 0xD2u;
    O(MM5_O_FRAME, x) = 2u;
    O(MM5_O_TIMER, x) = 0u;
}

/* $02A017: its room drawn ($1E); the split ($9B, $99 = 7) and its CHR. */
static void bp_room(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    R(0x9D) = R(0x78) = R(0x79) = 0u;
    R(0x9B) = 0x80u;
    R(0x99) = 7u;
    R(0xFD) = 2u;
    R(0xEB) = 0xE8u;
    mm5_handler(m, x, 0xA040u);
    O(MM5_O_VARA, x) = 0x30u;
    bp_colours(m, x);
}

static void t4f(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_start(m, x)) { return; }
    R(0x1E) = 0x80u;
    R(0x23) = 0x1Du;
    mm5_handler(m, x, 0xA017u);
    bp_room(m, x);
}

/* $02A1F6: a floor half's move; Mega Man on it (a pixel up) carried ($39-$3B). */
static void half_move(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
    --O(MM5_O_YLO, x);
    if (mm5_touch(m, x) == 0) {
        ++O(MM5_O_YLO, x);
        R(0x39) = O(MM5_O_DIR, x);
        R(0x3A) = O(MM5_O_XSFRAC, x);
        R(0x3B) = O(MM5_O_XSPEED, x);
        return;
    }
    ++O(MM5_O_YLO, x);
}

/* $02A1CE: the half's scroll ($78 for the one at $90, else $79: $D8 - X);
 * its touch (as $B2) hurts him. */
static void half_tail(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_YLO, x) == 0x90u ? 0u : 1u, f;
    int c;
    R(0x78u + y) = (uint8_t)(0xD8u - O(MM5_O_XLO, x));
    f = HIT(x);
    HIT(x) = 0xB2u;
    c = mm5_touch(m, x);
    HIT(x) = f;
    if (c) { return; }
    mm5_touch_hurt(m, x);
}

/* $02A1AC: home, a shake (6 frames), then waiting again. */
static void half_settle(Mm5Machine *m, uint8_t x)
{
    uint8_t a = --O(MM5_O_VARA, x);
    O(MM5_O_XLO, x) = (uint8_t)((O(MM5_O_XLO, x) & 0xF8u) | (a & 1u));
    if (a == 0u) { mm5_handler(m, x, 0xA116u); }
    half_tail(m, x);
}

/* $02A193: back right (2 a frame) to $D8. */
static void half_back(Mm5Machine *m, uint8_t x)
{
    half_move(m, x);
    if (O(MM5_O_XLO, x) != 0xD8u) { half_tail(m, x); return; }
    mm5_handler(m, x, 0xA1ACu);
    O(MM5_O_VARA, x) = 6u;
    half_settle(m, x);
}

/* $02A165: at the left, a shake ($1E frames), then back. */
static void half_wait(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) >= 0x14u) {
        O(MM5_O_XLO, x) = (uint8_t)((O(MM5_O_XLO, x) & 0xF0u) | (O(MM5_O_VARA, x) & 1u));
    }
    if (--O(MM5_O_VARA, x) != 0u) { half_tail(m, x); return; }
    O(MM5_O_DIR, x) = 1u;
    O(MM5_O_XSPEED, x) = 2u;
    mm5_handler(m, x, 0xA193u);
    half_back(m, x);
}

/* $02A14C: shot, sliding left (4 a frame) to $20. */
static void half_slide(Mm5Machine *m, uint8_t x)
{
    half_move(m, x);
    if (O(MM5_O_XLO, x) != 0x20u) { half_tail(m, x); return; }
    O(MM5_O_VARA, x) = 0x1Eu;
    mm5_handler(m, x, 0xA165u);
    half_wait(m, x);
}

/* $02A116: a floor half (type $7A): with the bar on and Mega Man free, not
 * the Super Arrow ($32 = 7): a shot on it sends it sliding. */
static void t7a(Mm5Machine *m, uint8_t x)
{
    if (!(R(0x2F) & 0x80u)) { return; }
    if (R(0x30) >= 8u) { return; }
    if (R(0x32) == 7u) { return; }
    if (mm5_shot_hits(m, x)) { half_tail(m, x); return; }
    mm5_shot_delete(m, R(0x10));
    O(MM5_O_DIR, x) = 2u;
    O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_XSPEED, x) = 4u;
    mm5_handler(m, x, 0xA14Cu);
    half_slide(m, x);
}

/* $02A24E: a piece's zigzag down ($16 frames a way), $0528 kept. */
static void piece_zig(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    O(MM5_O_FLAGS, x) = f;
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 0x16u;
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
}

/* $02A214: a piece (type $7B) flies up off the screen, then comes down at
 * X $0468 zigzagging. */
static void t7b(Mm5Machine *m, uint8_t x)
{
    mm5_move_up_alt(m, x);
    if (O(MM5_O_YHI, x) == 0u) { return; }
    O(MM5_O_YHI, x) = 0u;
    O(MM5_O_YLO, x) = 0u;
    O(MM5_O_XLO, x) = O(MM5_O_VARA, x);
    O(MM5_O_XSFRAC, x) = O(MM5_O_YSFRAC, x) = 0x6Au;
    O(MM5_O_XSPEED, x) = O(MM5_O_YSPEED, x) = 1u;
    O(MM5_O_DIR, x) = 6u;
    O(MM5_O_VARA, x) = 0x16u;
    mm5_handler(m, x, 0xA24Eu);
    piece_zig(m, x);
}

/* ---- Circring Q9 (type $7C, bank $02 $A291): Wily 2's boss -------------- */

/* $1C84D5 (A = 0): the room's split and animations reset ($7A = $23,
 * $9B = $BF, $99 = 5). */
static void split_reset(Mm5Machine *m)
{
    R(0x9D) = R(0x78) = R(0x79) = 0u;
    R(0x05F3) = R(0x05D1) = R(0x05D2) = R(0x05D0) = 0u;
    R(0x7A) = 0x23u;
    R(0x7B) = 0u;
    R(0x9B) = 0xBFu;
    R(0x99) = 5u;
    R(0xFD) = 2u;
}

/* $02A4E4: a ring platform ($7D, anim $BD) at the floor. */
static uint8_t cq_ring(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m);
    mm5_spawn_at(m, x, y, 0xBDu);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 1u);
    O(MM5_O_TYPE, y) = 0x7Du;
    HIT(y) = 0x22u;
    O(MM5_O_YLO, y) = 0xBCu;
    O(MM5_O_XSFRAC, y) = O(MM5_O_YSFRAC, y) = 0x66u;
    O(MM5_O_XSPEED, y) = O(MM5_O_YSPEED, y) = 0u;
    return y;
}

/* $02A515: a part carried with it ($B1, anim $62: $0468 its master, $0480 its Y). */
static uint8_t cq_part(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m);
    mm5_spawn_at(m, x, y, 0x62u);
    O(MM5_O_TYPE, y) = 0xB1u;
    HIT(y) = 0xEAu;
    O(MM5_O_XLO, y) = O(MM5_O_XLO, x);
    O(MM5_O_VARA, y) = x;
    return y;
}

/* $02A469: a bomb ($7E, anim $BB) dropped from $44 above, thrown at him
 * ($A5F0: X speed by the distance). */
static void cq_bomb(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m), a, k;
    int c;
    unsigned v;
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0xBBu);
    O(MM5_O_TYPE, y) = 0x7Eu;
    HIT(y) = 0x80u;
    v = (unsigned)O(MM5_O_YLO, x) - 0x44u;
    O(MM5_O_YLO, y) = (uint8_t)v;
    O(MM5_O_YHI, y) = (uint8_t)(O(MM5_O_YHI, x) - (v > 0xFFu));
    O(MM5_O_YSFRAC, y) = 0x7Au;
    O(MM5_O_YSPEED, y) = 3u;
    mm5_face_player(m, y);
    a = mm5_distance_to_player(m, y, &c);
    for (k = 4u; k != 0u; --k) {
        if (a >= RD(0xA5F0u + k)) { break; }
    }
    O(MM5_O_XSFRAC, y) = RD(0xA5F5u + k);
    O(MM5_O_XSPEED, y) = RD(0xA5FAu + k);
}

/* $02A4B9: a shot ($7F, anim $BC) at him, $14 below it. */
static void cq_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0xBCu);
    O(MM5_O_TYPE, y) = 0x7Fu;
    HIT(y) = 0x85u;
    O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, x) + 0x14u);
    mm5_speed_dir(m, y, mm5_angle_to_player(m, y), 0x28u);
}

/* $02A421: its eye (frame 0: shut, $A9; open $F3 for $04F8 frames by
 * the random number, $A5FF); the room drawn at it ($FA, $78). */
static void cq_tail(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) >= 0x13u) {
        HIT(x) = 0xA9u;
    } else if (O(MM5_O_FRAME, x) == 0u) {
        O(MM5_O_TIMER, x) = 0u;
        HIT(x) = 0xA9u;
        if (--O(MM5_O_VARF, x) == 0u) {
            R(0xE5) = (uint8_t)(R(0xE4) + R(0xE5));    /* (the carry clear: its CMP #$13) */
            O(MM5_O_VARF, x) = RD(0xA5FFu + (R(0xE5) & 3u));
            ++O(MM5_O_FRAME, x);
            HIT(x) = 0xF3u;
        }
    }
    R(0xFA) = (uint8_t)(0x98u - O(MM5_O_YLO, x));
    R(0x78) = (uint8_t)(0x80u - O(MM5_O_XLO, x));
}

static void cq_bounce(Mm5Machine *m, uint8_t x);

/* $02A368: its move; a bomb every $3C frames; the circle done ($0480 = $3F
 * with $0468 = 2), the bounces. */
static void cq_moved(Mm5Machine *m, uint8_t x)
{
    --O(MM5_O_VARA, x);
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARC, x) == 0u) {
        O(MM5_O_VARC, x) = 0x3Cu;
        cq_bomb(m, x);
    }
    if (O(MM5_O_VARB, x) != 0x3Fu || O(MM5_O_VARA, x) != 2u) { cq_tail(m, x); return; }
    mm5_handler(m, x, 0xA3D0u);
    O(MM5_O_XSFRAC, x) = 0x33u;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_YSFRAC, x) = 0xD9u;
    O(MM5_O_YSPEED, x) = 0u;
    mm5_face_player(m, x);
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) | 4u);
    O(MM5_O_VARC, x) = O(MM5_O_VARE, x) = 0x42u;
    O(MM5_O_VARD, x) = 3u;
    O(MM5_O_FRAME, x) = RD(0xA603u + O(MM5_O_FRAME, x));
    HIT(x) = 0xF3u;
    cq_bounce(m, x);                                   /* $02A3D0 on */
}

/* $02A358: steered round its circle ($A5B8 by $0480), 8. */
static void cq_steer(Mm5Machine *m, uint8_t x, uint8_t a)
{
    if (a >= 0x20u) { a = (uint8_t)(a - 0x10u); }
    mm5_speed_dir(m, x, RD(0xA5B8u + a), 8u);
    cq_moved(m, x);
}

/* $02A33E: round its circle, a step every 4 frames. */
static void cq_circle(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARE, x) != 0u) { --O(MM5_O_VARE, x); cq_tail(m, x); return; }
    if (O(MM5_O_VARA, x) != 0u) { cq_moved(m, x); return; }
    O(MM5_O_VARA, x) = 4u;
    O(MM5_O_VARB, x) = (uint8_t)((O(MM5_O_VARB, x) + 1u) & 0x3Fu);
    cq_steer(m, x, O(MM5_O_VARB, x));
}

/* $02A307: back at the middle; the eye's time; the circle again. */
static void cq_centre(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_XLO, x) = 0x80u;
    O(MM5_O_YLO, x) = 0x58u;
    O(MM5_O_VARF, x) = RD(0xA5FFu + (R(0xE4) & 3u));
    mm5_handler(m, x, 0xA33Eu);
    O(MM5_O_VARA, x) = 2u;
    O(MM5_O_VARC, x) = 0x3Cu;
    O(MM5_O_VARB, x) = 0x3Fu;
    cq_steer(m, x, 0x3Fu);
}

/* $02A3D0: three bounces off the walls ($A5E8/$A5EC), shots at him on
 * the odd ones; then back to the middle. */
static void cq_bounce(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_FRAME, x) == 0x10u) { O(MM5_O_TIMER, x) = 0u; }
    if (O(MM5_O_VARE, x) != 0u) { --O(MM5_O_VARE, x); cq_tail(m, x); return; }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARC, x) != 0u) { cq_tail(m, x); return; }
    O(MM5_O_VARC, x) = 0x42u;
    y = O(MM5_O_VARD, x);
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu ^ RD(0xA5E8u + y));
    O(MM5_O_VARE, x) = RD(0xA5ECu + y);
    if (O(MM5_O_VARD, x) & 1u) { cq_shot(m, x); }
    if ((int8_t)--O(MM5_O_VARD, x) >= 0) { cq_tail(m, x); return; }
    mm5_handler(m, x, 0xA307u);
    --O(MM5_O_VARE, x);
    cq_tail(m, x);
}

/* $02A2C6: its colours up ($A5A4); the rings and its parts; the circle. */
static void cq_colours(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x00) = 0xA4u;
    R(0x01) = 0xA5u;
    if (colours_up(m, x)) { return; }
    y = cq_ring(m, x);
    O(MM5_O_DIR, y) = 0x0Au;
    O(MM5_O_XLO, y) = 0x34u;
    y = cq_ring(m, x);
    O(MM5_O_DIR, y) = 9u;
    O(MM5_O_XLO, y) = 0xC4u;
    y = cq_part(m, x);
    O(MM5_O_YLO, y) = 0x3Cu;
    O(MM5_O_VARB, y) = 0xE4u;
    y = cq_part(m, x);
    O(MM5_O_YLO, y) = 0x74u;
    O(MM5_O_VARB, y) = 0x1Cu;
    cq_centre(m, x);
}

/* $02A2A8: its room drawn; the split. */
static void cq_room(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    split_reset(m);
    R(0xEA) = 0xEAu;
    mm5_handler(m, x, 0xA2C6u);
    O(MM5_O_VARA, x) = 0x30u;
    R(0xFA) = 0x40u;
    cq_colours(m, x);
}

static void t7c(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_start(m, x)) { return; }
    R(0x1E) = 0x80u;
    R(0x23) = 0x19u;
    mm5_handler(m, x, 0xA2A8u);
    cq_room(m, x);
}

/* $02A533: a bomb's fall. */
static void t7e(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    mm5_move_dir_x(m, x);
}

/* $02A553: a ring carrying him ($39-$3B; not near its middle: $39 = 0);
 * $82 frames a way; down under the floor, waiting again. */
static void ring_ride(Mm5Machine *m, uint8_t x)
{
    int c;
    --O(MM5_O_YLO, x);
    c = mm5_touch(m, x);
    ++O(MM5_O_YLO, x);
    if (!c) {
        R(0x39) = O(MM5_O_DIR, x);
        R(0x3A) = O(MM5_O_XSFRAC, x);
        R(0x3B) = O(MM5_O_XSPEED, x);
        if (mm5_distance_to_player(m, x, &c) >= 0x12u) { R(0x39) = 0u; }
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 0x82u;
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Fu);
    if (!(O(MM5_O_DIR, x) & 8u)) { return; }
    O(MM5_O_YLO, x) = 0xBCu;
    mm5_handler(m, x, 0xA539u);
}

/* $02A539: a ring waiting at the floor for him to stand on it. */
static void t7d(Mm5Machine *m, uint8_t x)
{
    int c;
    --O(MM5_O_YLO, x);
    c = mm5_touch(m, x);
    ++O(MM5_O_YLO, x);
    if (c) { return; }
    O(MM5_O_VARA, x) = 0x82u;
    mm5_handler(m, x, 0xA553u);
    ring_ride(m, x);
}

/* $1DBB3B: a part kept at its master ($0468) plus $0480 down. */
static void tb1(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, y) + O(MM5_O_VARB, x));
    O(MM5_O_XLO, x) = O(MM5_O_XLO, y);
}

/* ---- the Wily Press (type $A0, bank $02 $A61A): Wily 3's boss ---------- */

/* $02A781: the room drawn at it ($FA, $78; the split $9B, $79); its box
 * by its animation ($A77C). */
static void wp_tail(Mm5Machine *m, uint8_t x)
{
    R(0xFA) = (uint8_t)(0xC8u - O(MM5_O_YLO, x));
    R(0x78) = (uint8_t)(0x80u - O(MM5_O_XLO, x));
    R(0x9B) = (uint8_t)(0xD7u - O(MM5_O_YLO, x));
    R(0x79) = (uint8_t)(0xBFu - R(0x9B));
    HIT(x) = RD(0xA77Cu + O(MM5_O_ANIM, x));
}

/* $02A675: its walk's length by the random number ($A7D5/$A7D9), 2 down. */
static void wp_rnd(Mm5Machine *m, uint8_t x, int c)
{
    uint8_t k;
    R(0xE6) = (uint8_t)(R(0xE4) + R(0xE6) + (c ? 1u : 0u));
    k = (uint8_t)(R(0xE6) & 3u);
    O(MM5_O_VARA, x) = RD(0xA7D5u + k);
    O(MM5_O_VARB, x) = RD(0xA7D9u + k);
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 2u;
    mm5_handler(m, x, 0xA69Fu);
}

static void wp_again(Mm5Machine *m, uint8_t x) { wp_rnd(m, x, m->carry); }

/* $02A719: the press: down and up ($32 frames' pause, $20 a way); at the
 * bottom a spark ($6D, anim $5A); at the top the walk again. */
static void wp_press(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_ANIM, x) != 0x57u && O(MM5_O_FRAME, x) == 2u) { mm5_anim_set(m, x, 0x57u); }
    if (O(MM5_O_VARC, x) != 0u) {
        if (--O(MM5_O_VARC, x) == 0u) {
            O(MM5_O_VARA, x) = 0x20u;
            O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
        }
        wp_tail(m, x);
        return;
    }
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { wp_tail(m, x); return; }
    O(MM5_O_VARC, x) = 0x14u;
    if (O(MM5_O_DIR, x) & 8u) {
        mm5_handler(m, x, 0xA675u);
        mm5_anim_set(m, x, 0x56u);
        wp_tail(m, x);
        return;
    }
    y = mm5_free_y(m);
    if (!m->carry) {
        mm5_spawn_at(m, x, y, 0x5Au);
        O(MM5_O_YLO, y) = 0x80u;
        O(MM5_O_TYPE, y) = 0x6Du;
        HIT(y) = 0u;
    }
    wp_tail(m, x);
}

/* $02A69F: walking to and fro ($39-$C8, turned to him every $14 frames)
 * for $0480:$0468 frames; then the press. */
static void wp_walk(Mm5Machine *m, uint8_t x)
{
    unsigned v;
    if (O(MM5_O_ANIM, x) != 0x55u && O(MM5_O_FRAME, x) == 2u) { mm5_anim_set(m, x, 0x55u); }
    if (O(MM5_O_VARC, x) == 0u) {
        O(MM5_O_VARC, x) = 0x14u;
        mm5_face_player(m, x);
    }
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    if (O(MM5_O_DIR, x) & 1u ? O(MM5_O_XLO, x) >= 0xC8u : O(MM5_O_XLO, x) < 0x39u) {
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    }
    --O(MM5_O_VARC, x);
    v = (unsigned)O(MM5_O_VARA, x) - 1u;
    O(MM5_O_VARA, x) = (uint8_t)v;
    O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) - (v > 0xFFu));
    if ((O(MM5_O_VARB, x) | O(MM5_O_VARA, x)) != 0u) { wp_tail(m, x); return; }
    O(MM5_O_DIR, x) = 8u;
    O(MM5_O_VARC, x) = 0x32u;
    mm5_handler(m, x, 0xA719u);
    mm5_anim_set(m, x, 0x56u);
    wp_press(m, x);
}

/* $02A64D: its colours up ($A7BD); its part ($A1, anim $62) above it. */
static void wp_colours(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x00) = 0xBDu;
    R(0x01) = 0xA7u;
    if (colours_up(m, x)) { return; }
    y = mm5_free_y(m);
    mm5_spawn_at(m, x, y, 0x62u);
    O(MM5_O_TYPE, y) = 0xA1u;
    O(MM5_O_YLO, y) = 0x38u;
    HIT(y) = 0xDDu;
    O(MM5_O_VARA, y) = x;
    wp_rnd(m, x, m->carry);                            /* (the carry $FF16F's) */
}

/* $02A631: its room drawn; the split. */
static void wp_room(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    split_reset(m);
    ++R(0x46);
    mm5_handler(m, x, 0xA64Du);
    O(MM5_O_VARA, x) = 0x30u;
    R(0xFA) = 0xB0u;
    wp_colours(m, x);
}

static void ta0(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_start(m, x)) { return; }
    R(0x1E) = 0x80u;
    R(0x23) = 7u;
    mm5_handler(m, x, 0xA631u);
    wp_room(m, x);
}

/* $02A7AA: its part kept $20 below its master. */
static void ta1(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, y) + 0x20u);
    O(MM5_O_XLO, x) = O(MM5_O_XLO, y);
}

/* ---- Wily 3's teleporters (type $AF, bank $03 $A41D) and the way back
 * ($B0, $A4A3) ------------------------------------------------------------ */

/* $03A41D: Mega Man in it: beamed (state $15) to the room of this one
 * ($A47B: X screen, X, Y: $6A), itself gone. */
static void taf(Mm5Machine *m, uint8_t x)
{
    int y;
    if (m->ga.on) { mm5_ga_exit(m, x); }               /* the gauntlet's exit: held at the beam (mm5_game.c) */
    if (R(0x30) != 0u) { return; }
    if (mm5_touch(m, x)) { return; }
    R(0x34) = R(0x33) = 0u;
    mm5_anim_set(m, 0u, 0x13u);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    O(MM5_O_FRAME, 0u) = 4u;
    O(MM5_O_XLO, 0u) = O(MM5_O_XLO, x);
    O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, x) | 4u);
    R(0x30) = 0x15u;
    mm5_sfx(m, 0xF1u, x);
    for (y = 0x24; y >= 0; y -= 4) {
        if (O(MM5_O_XHI, x) == RD(0xA47Bu + (unsigned)y) && O(MM5_O_XLO, x) == RD(0xA47Cu + (unsigned)y) &&
            O(MM5_O_YLO, x) == RD(0xA47Du + (unsigned)y)) {
            R(0x6A) = (uint8_t)y;
            mm5_slot_delete(m, x);
            return;
        }
    }
}

/* $03A4A3: the way back, fallen to the floor; touched: that master beaten
 * ($6B), his energy to fill ($0A units), state $17. */
static void tb0(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x23u;
    if (!mm5_fall(m, x, &y)) { return; }
    if (R(0x30) >= 3u) { return; }
    if (mm5_touch(m, x)) { return; }
    R(0x6B) = (uint8_t)(R(0x6B) | RD(0xF2B2u + (O(MM5_O_XHI, x) & 7u)));
    O(MM5_O_VARA, 0u) = 0x0Au;
    R(0x30) = 0x17u;
    mm5_slot_delete(m, x);
}

/* ---- the Wily Machine (type $A5, bank $04 $A000) and what it sends ----- */

/* $02A14B / $04A14B: the room drawn at it ($78); its hits taken as $AB
 * ($1C809D with $00 = $40). */
static void wm_tail(Mm5Machine *m, uint8_t x)
{
    int c;
    R(0x78) = (uint8_t)(0x98u - O(MM5_O_XLO, x));
    HIT(x) = 0u;
    c = mm5_shot_hits(m, x);
    HIT(x) = 0xABu;
    if (c) { return; }
    R(0x00) = 0x40u;
    mm5_shot_hit(m, x);
}

/* $04A076: shot, it lurches ($A5A2/$A5A4 by $0468's parity and $0480:
 * $4E frames each way); its sendings every $A5AA frames ($A5AE-$A5CE by
 * the random number: $A6, $A7, $A8). */
static void wm_lurch(Mm5Machine *m, uint8_t x)
{
    uint8_t y, k;
    if (O(MM5_O_VARA, x) != 0u) {                      /* $04A08F */
        y = (uint8_t)((O(MM5_O_VARA, x) & 1u) | O(MM5_O_VARB, x));
        O(MM5_O_XSPEED, x) = RD(0xA5A2u + y);
        O(MM5_O_DIR, x) = RD(0xA5A4u + y);
        mm5_move_dir_x(m, x);
        O(MM5_O_FLAGS, x) = 0x80u;
        if (--O(MM5_O_VARA, x) == 0u) {
            O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) ^ 4u);
            if (O(MM5_O_VARB, x) != 0u) { O(MM5_O_VARA, x) = 0x4Eu; }
            else { mm5_handler(m, x, 0xA076u); }
        }
    }
    if (O(MM5_O_VARC, x) == 0u) {                      /* $04A0D1 */
        y = mm5_free_y(m);
        if (m->carry) { wm_tail(m, x); return; }
        mm5_spawn_at(m, x, y, 0u);
        O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 8u);
        R(0xE5) = (uint8_t)(R(0xE4) + R(0xE5));
        k = (uint8_t)(R(0xE5) & 3u);
        O(MM5_O_ANIM, y) = RD(0xA5AEu + k);
        O(MM5_O_FRAME, y) = O(MM5_O_TIMER, y) = 0u;
        O(MM5_O_TYPE, y) = RD(0xA5B2u + k);
        HIT(y) = RD(0xA5B6u + k);
        O(MM5_O_XSFRAC, y) = RD(0xA5BAu + k);
        O(MM5_O_XSPEED, y) = RD(0xA5BEu + k);
        O(MM5_O_VARA, y) = RD(0xA5C2u + k);
        O(MM5_O_VARB, y) = RD(0xA5C6u + k);
        mm5_hop_y(m, y);
        O(MM5_O_YLO, y) = RD(0xA5CAu + k);
        O(MM5_O_XLO, y) = (uint8_t)(O(MM5_O_XLO, y) + RD(0xA5CEu + k));
        O(MM5_O_VARC, y) = R(0xA6);
        O(MM5_O_VARD, y) = 0x0Cu;
        O(MM5_O_VARE, y) = 3u;
        O(MM5_O_VARC, x) = RD(0xA5AAu + k);
    }
    --O(MM5_O_VARC, x);
    wm_tail(m, x);
}

static void wm_main(Mm5Machine *m, uint8_t x)
{
    HIT(x) = 0u;
    if (!mm5_shot_hits(m, x)) {
        mm5_handler(m, x, 0xA08Fu);
        O(MM5_O_VARA, x) = 0x4Eu;
    }
    wm_lurch(m, x);
}

/* $04A059: its colours up ($A58E), then the bar. */
static void wm_colours(Mm5Machine *m, uint8_t x)
{
    R(0x00) = 0x8Eu;
    R(0x01) = 0xA5u;
    if (colours_up(m, x)) { return; }
    O(MM5_O_VARA, x) = 0u;
    mm5_handler(m, x, 0xA076u);
}

/* $04A01A: its room drawn; the split, CHR; its part ($B2, anim $62) at $C0. */
static void wm_room(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x1E) != 0u) { return; }
    split_reset(m);
    R(0xEA) = 0xECu;
    R(0xEB) = 0xEEu;
    R(0x05D0) = 0x86u;
    mm5_handler(m, x, 0xA059u);
    O(MM5_O_VARA, x) = 0x30u;
    y = mm5_free_y(m);
    if (!m->carry) {
        mm5_spawn_at(m, x, y, 0x62u);
        O(MM5_O_TYPE, y) = 0xB2u;
        HIT(y) = 0xECu;
        O(MM5_O_XLO, y) = O(MM5_O_VARA, y) = 0xC0u;
    }
    wm_colours(m, x);
}

static void ta5(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_start(m, x)) { return; }
    R(0x1E) = R(0x55) = 0x80u;
    R(0x23) = 0x0Cu;
    mm5_handler(m, x, 0xA01Au);
}

/* $04A16A: its push (type $A6): Mega Man left of it carried right ($39-$3B;
 * in the air faster); kept $0C left of its master; $B4 frames. */
static void ta6(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_XLO, 0u) < O(MM5_O_XLO, x)) {
        R(0x3A) = 0xCCu;
        R(0x3B) = 0u;
        if (R(0x30) < 6u) {
            if (R(0x30) == 1u) { R(0x3A) = 0x4Cu; R(0x3B) = 2u; }
            R(0x39) = 1u;
        }
    }
    y = O(MM5_O_VARC, x);
    O(MM5_O_XLO, x) = (uint8_t)(O(MM5_O_XLO, y) - 0x0Cu);
    if (++O(MM5_O_VARA, x) == 0xB4u) { mm5_slot_delete(m, x); }
}

/* $04A1CD: gone: its master's next in $28 frames. */
static void wm_sent_gone(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARC, x);
    O(MM5_O_VARC, y) = 0x28u;
    mm5_slot_delete(m, x);
}

/* $04A1AA: a bouncing ball ($A7): off the screen, gone. */
static void ta7(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    if (0xB8u < O(MM5_O_YLO, x)) {
        O(MM5_O_YLO, x) = 0xB8u;
        O(MM5_O_YSFRAC, x) = O(MM5_O_VARA, x);
        O(MM5_O_YSPEED, x) = O(MM5_O_VARB, x);
    }
    mm5_move_left(m, x);
    if (O(MM5_O_XHI, x) != R(0xF9)) { wm_sent_gone(m, x); }
}

/* $04A1D9: a homing one ($A8): off the screen, back at its master (three
 * times); every $14 frames turned at Mega Man ($A5D2-$A5DD). */
static void ta8(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0xF9) != O(MM5_O_XHI, x)) {
        if (--O(MM5_O_VARE, x) == 0u) { wm_sent_gone(m, x); return; }
        O(MM5_O_XHI, x) = R(0xF9);
        O(MM5_O_YLO, x) = 0xA8u;
        y = O(MM5_O_VARC, x);
        O(MM5_O_XLO, x) = (uint8_t)(O(MM5_O_XLO, y) + 8u);
        O(MM5_O_VARA, x) = 0u;
        O(MM5_O_VARD, x) = 0x0Cu;
    }
    if (O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x14u;
        y = mm5_home_turn(m, x);
        O(MM5_O_VARD, x) = RD(0xA5D2u + y);
        y = O(MM5_O_VARD, x);
        mm5_anim_set(m, x, RD(0xA5D8u + y));
        O(MM5_O_FLAGS, x) = RD(0xA5DDu + y);
        mm5_speed_dir(m, x, y, 0x10u);
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    --O(MM5_O_VARA, x);
    y = O(MM5_O_VARC, x);
    O(MM5_O_VARC, y) = 0xFFu;
}

/* $04A305: $78 frames, then the capsule ($AA, anim $62): the split off. */
static void wm_wait_capsule(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0x62u);
    O(MM5_O_TYPE, x) = 0xAAu;
    HIT(x) = 0u;
    R(0xFD) = R(0xFA) = R(0x78) = R(0x2F) = 0u;
}

/* $04A26B: every 8 frames an explosion ($2F, anim $42) along it ($A5EC),
 * it rising to $10; the colours down every 8 frames (4 times). */
static void wm_blow(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARC, x) == 0u) {
        uint8_t k;
        y = mm5_free_y(m);
        if (m->carry) { return; }
        mm5_spawn_at(m, x, y, 0x42u);
        O(MM5_O_XLO, y) = O(MM5_O_VARA, x);
        O(MM5_O_YLO, y) = O(MM5_O_VARB, x);
        O(MM5_O_TYPE, y) = 0x2Fu;
        k = O(MM5_O_VARD, x);
        O(MM5_O_XLO, y) = (uint8_t)(O(MM5_O_XLO, y) + RD(0xA5ECu + k));
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + RD(0xA5EDu + k));
        O(MM5_O_VARC, x) = 8u;
        O(MM5_O_VARD, x) = (uint8_t)(O(MM5_O_VARD, x) + 2u);
        if (O(MM5_O_VARD, x) == 0x12u) {
            O(MM5_O_VARA, x) = 0x78u;
            mm5_handler(m, x, 0xA305u);
            wm_wait_capsule(m, x);
            return;
        }
        if (O(MM5_O_VARD, x) == 2u) { O(MM5_O_DIR, x) = 8u; }
    }
    --O(MM5_O_VARC, x);
    mm5_move_dir_y(m, x);
    if (0x10u < O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = 0x10u;
    if (R(0x9D) & 7u) { return; }
    if (O(MM5_O_VARE, x) == 0u) { return; }
    for (y = 0x0Cu; y-- != 0u; ) {
        uint8_t a = R(0x0624u + y);
        a = a < 0x10u ? 0x0Fu : (uint8_t)(a - 0x10u);
        R(0x0604u + y) = R(0x0624u + y) = a;
    }
    R(0x18) = 0xFFu;
    --O(MM5_O_VARE, x);
}

/* $04A23A: the machine beaten (type $A9): the music off, the others gone
 * ($1C84BF); it goes up in explosions. */
static void ta9(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_music(m, 0xF0u, x);
    R(0x00) = x;
    for (y = 0x17u; y != 7u; --y) {
        if (y != R(0x00)) { mm5_slot_delete(m, y); }
    }
    O(MM5_O_VARA, x) = O(MM5_O_XLO, x);
    O(MM5_O_VARB, x) = O(MM5_O_YLO, x);
    mm5_handler(m, x, 0xA26Bu);
    O(MM5_O_DIR, x) = O(MM5_O_YSFRAC, x) = O(MM5_O_VARC, x) = 0u;
    R(0x05D0) = 0u;
    O(MM5_O_YSPEED, x) = 4u;
    O(MM5_O_VARE, x) = 4u;
    wm_blow(m, x);
}

/* $04A584: its part ($B2) kept with the room ($78). */
static void tb2(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_XLO, x) = (uint8_t)(O(MM5_O_VARA, x) - R(0x78));
}

/* ---- the Wily Capsule (type $AA, bank $04 $A325) ----------------------- */

/* $04A553: $0468 down to 0; nonzero after (the Z flag's BNE): 1. */
static int cap_tick(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) == 0u) { return 0; }
    return --O(MM5_O_VARA, x) != 0u;
}

/* $04A55C: its colours ($A5FE) less $0480, $0480 + $10 every 4 frames. */
static void cap_fade(Mm5Machine *m, uint8_t x)
{
    int y;
    if (R(0x9D) & 3u) { return; }
    for (y = 0x0B; y >= 0; --y) {
        uint8_t a = RD(0xA5FEu + (unsigned)y);
        a = a < O(MM5_O_VARB, x) ? 0x0Fu : (uint8_t)(a - O(MM5_O_VARB, x));
        R(0x0604u + (unsigned)y) = R(0x0624u + (unsigned)y) = a;
    }
    R(0x18) = 0xFFu;
    O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) + R(0x10));
}

/* $04A4E9: the room drawn at it ($FA, $78). */
static void cap_tail(Mm5Machine *m, uint8_t x)
{
    R(0xFA) = (uint8_t)(0xA8u - O(MM5_O_YLO, x));
    R(0x78) = (uint8_t)(0x80u - O(MM5_O_XLO, x));
}

/* $04A485: there ($78 frames), fading in; shown: three bombs ($47, anim
 * $9D) and the wait ($A3A5). */
static void cap_appear(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (cap_tick(m, x)) { cap_tail(m, x); return; }
    O(MM5_O_FLASH, x) = 0u;
    R(0x10) = 0xF0u;
    cap_fade(m, x);
    if (!(O(MM5_O_VARB, x) & 0x80u)) { cap_tail(m, x); return; }
    O(MM5_O_VARA, x) = 0x3Cu;
    mm5_handler(m, x, 0xA3A5u);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    R(0x12) = 2u;
    do {
        y = mm5_free_y(m);
        if (m->carry) { break; }
        mm5_spawn_at(m, x, y, 0x9Du);
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + 0x18u);
        O(MM5_O_TYPE, y) = 0x47u;
        HIT(y) = 0x80u;
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 3u;
        O(MM5_O_DIR, y) = R(0x12);
        mm5_hop_y(m, y);
    } while (--R(0x12) != 0u);
    cap_tail(m, x);
}

/* $04A43B: its shots gone ($AB): to a new place by the random number
 * ($A612 Y, $A61A X by the modulus $A622), faded out. */
static void cap_move(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    for (y = 0x17u; y != 8u; --y) {
        if (O(MM5_O_TYPE, y) == 0xABu) { cap_tail(m, x); return; }
    }
    mm5_handler(m, x, 0xA485u);
    O(MM5_O_VARA, x) = 0x78u;
    O(MM5_O_VARB, x) = 0x30u;
    R(0xE6) = (uint8_t)(R(0xE4) + R(0xE5) + 1u);       /* (the carry its CPY's) */
    a = RD(0xA612u + (R(0xE6) & 7u));
    O(MM5_O_YLO, x) = a;
    R(0x00) = RD(0xA61Fu + (a >> 4));
    R(0xE5) = (uint8_t)(R(0xE4) + R(0xE6) + ((a >> 3) & 1u));   /* (the carry its LSRs') */
    O(MM5_O_XLO, x) = RD(0xA61Au + (R(0xE5) & R(0x00)));
    cap_appear(m, x);
}

/* $04A413: $1E frames; then fading out ($10 a step, to $50), its box off. */
static void cap_fire_wait(Mm5Machine *m, uint8_t x)
{
    if (cap_tick(m, x)) { cap_tail(m, x); return; }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 4u);
    R(0x10) = 0x10u;
    cap_fade(m, x);
    if (O(MM5_O_VARB, x) != 0x50u) { cap_tail(m, x); return; }
    mm5_handler(m, x, 0xA43Bu);
    cap_move(m, x);
}

/* $04A3A5: $3C frames; four shots ($AB, anim $9D: $A629/$A62D, curling
 * $A631 by its side), then the wait. */
static void cap_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (cap_tick(m, x)) { cap_tail(m, x); return; }
    R(0x12) = 3u;
    mm5_face_player(m, x);
    R(0x13) = (O(MM5_O_DIR, x) & 1u) ? 4u : 0u;
    do {
        y = mm5_free_y(m);
        if (!m->carry) {
            uint8_t k = R(0x12);
            mm5_spawn_at(m, x, y, 0x9Du);
            O(MM5_O_TYPE, y) = 0xABu;
            HIT(y) = 0x80u;
            O(MM5_O_XLO, y) = (uint8_t)(O(MM5_O_XLO, y) + RD(0xA629u + k));
            O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + RD(0xA62Du + k));
            O(MM5_O_VARC, y) = R(0x13);
            O(MM5_O_VARB, y) = RD(0xA631u + (uint8_t)(R(0x13) | k));
            O(MM5_O_VARD, y) = 0x2Bu;
        }
    } while ((int8_t)--R(0x12) >= 0);
    mm5_handler(m, x, 0xA413u);
    O(MM5_O_VARA, x) = 0x1Eu;
    O(MM5_O_VARB, x) = 0u;
    cap_fire_wait(m, x);
}

/* $04A369: its colours up ($A5FE; $0618-$061F from $A60A); the wait. */
static void cap_colours(Mm5Machine *m, uint8_t x)
{
    int y;
    R(0x00) = 0xFEu;
    R(0x01) = 0xA5u;
    if (colours_up(m, x)) { return; }
    for (y = 7; y >= 0; --y) { R(0x0618u + (unsigned)y) = R(0x0638u + (unsigned)y) = RD(0xA60Au + (unsigned)y); }
    R(0x18) = 0xFFu;
    mm5_handler(m, x, 0xA413u);
    O(MM5_O_VARA, x) = 0x1Eu;
    O(MM5_O_VARB, x) = 0u;
    HIT(x) = 0xEDu;
}

/* $04A344: its room drawn. */
static void cap_room(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    mm5_handler(m, x, 0xA369u);
    O(MM5_O_VARA, x) = 0x30u;
    R(0xFA) = 0x40u;
    O(MM5_O_YLO, x) = 0x68u;
    O(MM5_O_XLO, x) = 0x80u;
    R(0xFD) = 2u;
    cap_colours(m, x);
}

static void taa(Mm5Machine *m, uint8_t x)
{
    if (mm5_boss_start(m, x)) { return; }
    R(0xEA) = 0xBCu;
    R(0xEB) = 0xBEu;
    R(0x1E) = 0x80u;
    R(0x23) = 0x0Du;
    mm5_handler(m, x, 0xA344u);
    cap_room(m, x);
}

/* $04A4FA: a capsule shot ($AB): legs of $A639 frames, curling ($0498). */
static void tab(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) == 0u) {
        uint8_t y;
        mm5_speed_dir(m, x, O(MM5_O_VARB, x), 0x10u);
        y = O(MM5_O_VARD, x);
        if ((int8_t)--O(MM5_O_VARD, x) < 0) { mm5_slot_delete(m, x); return; }
        O(MM5_O_VARA, x) = RD(0xA639u + y);
        if (O(MM5_O_VARC, x) != 0u) { ++O(MM5_O_VARB, x); } else { --O(MM5_O_VARB, x); }
        O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) & 0x0Fu);
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    --O(MM5_O_VARA, x);
}

/* $04A538: a bomb ($47): landed at $B8, it rolls. */
static void t47_roll(Mm5Machine *m, uint8_t x) { mm5_move_dir_x(m, x); }

static void t47(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    if (0xB8u >= O(MM5_O_YLO, x)) { return; }
    O(MM5_O_YLO, x) = 0xB8u;
    mm5_handler(m, x, 0xA54Fu);
    mm5_move_dir_x(m, x);
}

/* ---- type $0F (bank $05 $A37C): Wily 1's rising and falling floor ------- */

/* $05A38E: kept at the screen's middle; the split on ($99: $78 = $40, $79 =
 * $23, $9B = $CF); its height ($0498, 1 a frame, $30 frames a way, a
 * pause $1E at the top) the split's scroll ($FA, $FD). */
static void floor_move(Mm5Machine *m, uint8_t x)
{
    unsigned v;
    if (R(0x1E) != 0u) { return; }
    v = (unsigned)R(0xFC) + 0x80u;
    O(MM5_O_XLO, x) = (uint8_t)v;
    O(MM5_O_XHI, x) = (uint8_t)(R(0xF9) + (v > 0xFFu));
    if (O(MM5_O_VARB, x) != 0u) { --O(MM5_O_VARB, x); return; }
    if (R(0x99) == 0u) {
        R(0x78) = 0x40u;
        R(0x79) = 0x23u;
        R(0x9B) = 0xCFu;
        ++R(0x99);
        ++R(0x46);
        O(MM5_O_VARA, x) = 0x30u;
        O(MM5_O_DIR, x) = 8u;
        O(MM5_O_YSFRAC, x) = 0u;
        O(MM5_O_YSPEED, x) = 1u;
    }
    O(MM5_O_YLO, x) = O(MM5_O_VARC, x);
    mm5_move_dir_y(m, x);
    O(MM5_O_VARC, x) = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = 0xD8u;
    O(MM5_O_YHI, x) = 0u;
    if (--O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x30u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
        if (O(MM5_O_DIR, x) & 8u) { O(MM5_O_VARB, x) = 0x1Eu; }
    }
    R(0xFD) = 2u;
    R(0xFA) = O(MM5_O_VARC, x);
    if (O(MM5_O_VARC, x) == 0u) { R(0xFD) = 0u; }
}

static void t0f(Mm5Machine *m, uint8_t x)
{
    R(0x1E) = 0x80u;
    R(0x23) = 0x1Cu;
    mm5_handler(m, x, 0xA38Eu);
    floor_move(m, x);
}

/* ---- the underwater Met (type $9E, bank $1C $99FE), its shots ($9F)
 * and bubbles ($BF) ------------------------------------------------------ */

/* $1C9BA5: its bubbles: every $9BF1 frames (by $0480's parity) one ($BF,
 * anim $8C) rising from it. */
static void met_bubble(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARC, x) != 0u) { --O(MM5_O_VARC, x); return; }
    O(MM5_O_VARC, x) = RD(0x9BF1u + (O(MM5_O_VARB, x) & 1u));
    ++O(MM5_O_VARB, x);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    O(MM5_O_TYPE, y) = 0xBFu;
    HIT(y) = 0u;
    O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x46u);
    mm5_spawn_offset(m, x, y, 0x8Cu);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) & 0xBFu);
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_YSPEED, y) = 1u;
}

/* $1C9B17: its fall in the water ($A1 = $15 meanwhile); landed ($10 not
 * $80) and not rising: its speed reset.  Returns the carry (landed). */
static int met_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x23u;
    int c;
    R(0xA1) = 0x15u;
    c = mm5_fall(m, x, &y);
    if (!(O(MM5_O_YSPEED, x) & 0x80u) && R(0x10) != 0x80u) { mm5_speed_y_reset(m, x); }
    R(0xA1) = 0x40u;
    return c;
}

/* $1C9B35: three shots ($9F, anim $9C) spread ahead ($18). */
static void met_shots(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x0F) = x;
    R(0x0E) = 2u;
    R(0x0D) = (uint8_t)((O(MM5_O_DIR, x) & 2u) << 2);
    for (;;) {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x86u;
        O(MM5_O_TYPE, y) = 0x9Fu;
        mm5_spawn_at(m, x, y, 0x9Cu);
        R(0x0D) = (uint8_t)(R(0x0D) + 2u);
        if (R(0x0E) == 1u) { O(MM5_O_VARF, y) = y; }
        mm5_speed_dir(m, y, R(0x0D), 0x18u);
        x = R(0x0F);
        if ((int8_t)--R(0x0E) < 0) { return; }
    }
}

/* $1C9B86: a jump up at him ($02.95, anim $9A). */
static void met_jump(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0x95u;
    O(MM5_O_YSPEED, x) = 2u;
    mm5_handler(m, x, 0x9A30u);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    mm5_anim_set(m, x, 0x9Au);
}

/* $1C9ABC: on the floor: hidden ($98: $0498 frames, then up $99), or
 * up (every $0468 frames by the random number a jump); fallen off: its
 * fall. */
static void met_floor(Mm5Machine *m, uint8_t x)
{
    met_bubble(m, x);
    if (O(MM5_O_ANIM, x) == 0x98u) {
        if (O(MM5_O_VARD, x) != 0u) {
            O(MM5_O_TIMER, x) = 0u;
            if (--O(MM5_O_VARD, x) != 0u) { return; }
            mm5_handler(m, x, 0x99FEu);
            O(MM5_O_VARE, x) = 0u;
            mm5_anim_set(m, x, 0x99u);
            return;
        }
        if (O(MM5_O_FRAME, x) != 3u) { return; }
        O(MM5_O_VARD, x) = 0x40u;
        HIT(x) = 0x91u;
        return;
    }
    O(MM5_O_TIMER, x) = 0u;
    if (!(O(MM5_O_VARE, x) & 0x80u) && --O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x20u;                      /* $1C9B76 */
        R(0xE7) = (uint8_t)(R(0xE6) + R(0xE7) + (m->carry ? 1u : 0u));
        if (R(0xE7) & 1u) { return; }
        met_jump(m, x);
        return;
    }
    if (!met_fall(m, x)) { return; }
    mm5_anim_set(m, x, 0x98u);
}

/* $1C9A9E: coming down (frame 3 held); landed, on the floor. */
static void met_land(Mm5Machine *m, uint8_t x)
{
    met_bubble(m, x);
    if (O(MM5_O_FRAME, x) == 3u) { O(MM5_O_TIMER, x) = 0u; }
    if (!met_fall(m, x)) { return; }
    mm5_handler(m, x, 0x9ABCu);
    met_floor(m, x);
}

/* $1C9A30: in the air: opening ($99 to frame 3, then $9A); at the top of
 * its jump ($0468) three shots unless out; falling: landed on a floor
 * ($10 bit 4) hidden, else coming down. */
static void met_air(Mm5Machine *m, uint8_t x)
{
    met_bubble(m, x);
    if (O(MM5_O_ANIM, x) == 0x99u) {
        if (O(MM5_O_FRAME, x) != 3u) { return; }
        mm5_anim_set(m, x, 0x9Au);
        return;
    }
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) == 0u) {
        uint8_t y = O(MM5_O_VARF, x);
        R(0x00) = 0u;
        if (O(MM5_O_TYPE, y) != 0x9Fu) { met_shots(m, x); }
    }
    (void)met_fall(m, x);
    if (!(O(MM5_O_YSPEED, x) & 0x80u)) { return; }
    if (!(R(0x10) & 0x10u)) {
        mm5_handler(m, x, 0x9ABCu);
        O(MM5_O_TIMER, x) = O(MM5_O_FRAME, x) = 0u;
        O(MM5_O_VARA, x) = 0x0Cu;
        return;
    }
    mm5_handler(m, x, 0x9A9Eu);
    O(MM5_O_XSFRAC, x) = O(MM5_O_XSPEED, x) = 0u;
    mm5_anim_set(m, x, 0x98u);
}

/* $1C99FE: hidden; he near ($40): up (frame 1, $C1); at frame 3 the jump. */
static void t9e(Mm5Machine *m, uint8_t x)
{
    int c;
    met_bubble(m, x);
    if (O(MM5_O_FRAME, x) == 0u) {
        O(MM5_O_TIMER, x) = 0u;
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        if (mm5_distance_to_player(m, x, &c) >= 0x40u) { return; }
        O(MM5_O_FRAME, x) = 1u;
        HIT(x) = 0xC1u;
        return;
    }
    if (O(MM5_O_FRAME, x) != 3u) { return; }
    O(MM5_O_VARA, x) = 0x0Cu;
    met_jump(m, x);
}

/* $1C9BF3: a bubble rising; at the water's top ($10 = $80 no more) or a
 * ceiling, gone. */
static void tbf(Mm5Machine *m, uint8_t x)
{
    if (mm5_move_up_probe(m, x, 6u) || R(0x10) != 0x80u || O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* ---- the escape after the capsule: Wily (type $B9, bank $0D $A000) and
 * Proto Man ($BA, $A09C), the blocks put back ($C1) ---------------------- */

/* $0DA079: $20 frames. */
static void esc_turn_wait(Mm5Machine *m, uint8_t x) { O(MM5_O_VARA, x) = 0x20u; }

/* $0DA093: carried along with Mega Man, to the right. */
static void wily_carried(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    (void)mm5_fall(m, x, &y);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
    mm5_move_right(m, x);
}

/* $0DA03A: Wily pacing ($67, 1/2 a frame, $20 frames a way); on his knees
 * ($66) as the ceiling comes ($20, until Mega Man's $C4); at $22 carried
 * off. */
static void wily_pace(Mm5Machine *m, uint8_t x)
{
    if (R(0x30) == 0x22u) {
        mm5_handler(m, x, 0xA093u);
        O(MM5_O_XSFRAC, x) = 0x4Cu;
        O(MM5_O_XSPEED, x) = 1u;
        wily_carried(m, x);
        return;
    }
    if (R(0x30) == 0x20u && O(MM5_O_ANIM, 0u) != 0xC4u) {
        if (O(MM5_O_ANIM, x) == 0x66u) { return; }
        mm5_anim_set(m, x, 0x66u);
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
        return;
    }
    if (O(MM5_O_ANIM, x) != 0x67u) { mm5_anim_set(m, x, 0x67u); }
    mm5_move_dir_x(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    esc_turn_wait(m, x);
}

/* $0DA019: $78 frames, then pacing. */
static void wily_wait(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_XSFRAC, x) = 0x80u;
    O(MM5_O_XSPEED, x) = 0u;
    O(MM5_O_DIR, x) = 2u;
    mm5_handler(m, x, 0xA03Au);
    esc_turn_wait(m, x);
}

/* $0DA000: Wily (his slot in Mega Man's $0510); with the explosions ($1F)
 * his wait. */
static void tb9(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_SPAWN, 0u) = x;
    if (R(0x30) != 0x1Fu) { return; }
    O(MM5_O_VARA, x) = 0x78u;
    mm5_handler(m, x, 0xA019u);
    wily_wait(m, x);
}

/* $0DA254 / $0DA240 / $0DA227: Proto Man off to the right (screen $0B),
 * $78 frames, his whistle ($30), then gone. */
static void pm_gone(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_slot_delete(m, x);
}

static void pm_whistle2(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_sfx(m, 0x30u, x);
    mm5_handler(m, x, 0xA254u);
    pm_gone(m, x);
}

static void pm_off(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
    mm5_move_right(m, x);
    if (O(MM5_O_XHI, x) != 0x0Bu) { return; }
    O(MM5_O_VARA, x) = 0x78u;
    mm5_handler(m, x, 0xA240u);
    pm_whistle2(m, x);
}

/* $0DA1FE: walking right to $CC (frame 0), then off faster ($6D). */
static void pm_walk(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    mm5_move_right(m, x);
    if (O(MM5_O_XLO, x) < 0xCCu) { return; }
    ++O(MM5_O_XSPEED, x);
    mm5_handler(m, x, 0xA227u);
    mm5_anim_set(m, x, 0x6Du);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 8u);
    pm_off(m, x);
}

/* $0DA1E3: the ceiling stopped (Mega Man's $C4): $3C frames, then he
 * walks ($6F). */
static void pm_hold(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_ANIM, 0u) != 0xC4u) { return; }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x6Fu);
    mm5_handler(m, x, 0xA1FEu);
    pm_walk(m, x);
}

/* $0DA191: pacing ($30 frames a way); as the ceiling comes ($20), facing
 * right: holding it up ($6E, $3C frames). */
static void pm_pace(Mm5Machine *m, uint8_t x)
{
    if (R(0x30) == 0x20u && O(MM5_O_VARA, x) == 0x30u && (O(MM5_O_DIR, x) & 1u)) {
        mm5_anim_set(m, x, 0x6Eu);
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
        O(MM5_O_VARA, x) = 0x3Cu;
        O(MM5_O_XSFRAC, x) = 0x80u;
        O(MM5_O_XSPEED, x) = 0u;
        mm5_handler(m, x, 0xA1E3u);
        pm_hold(m, x);
        return;
    }
    mm5_move_dir_x(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    O(MM5_O_VARA, x) = 0x30u;
}

/* $0DA16C: $78 frames, then pacing right ($6E, 1 a frame). */
static void pm_wait2(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x6Eu);
    O(MM5_O_XSFRAC, x) = 0u;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_DIR, x) = 1u;
    mm5_handler(m, x, 0xA191u);
    O(MM5_O_VARA, x) = 0x30u;
}

/* $0DA157: with the explosions ($1F), $78 frames. */
static void pm_blasts(Mm5Machine *m, uint8_t x)
{
    if (R(0x30) != 0x1Fu) { return; }
    O(MM5_O_VARA, x) = 0x78u;
    mm5_handler(m, x, 0xA16Cu);
    pm_wait2(m, x);
}

/* $0DA140: Mega Man past $80: Proto Man's look $70. */
static void pm_look(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_XLO, 0u) < 0x80u) { return; }
    mm5_anim_set(m, x, 0x70u);
    mm5_handler(m, x, 0xA157u);
}

/* $0DA11D: jumped down to the floor. */
static void pm_drop(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    int c = mm5_fall(m, x, &y);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
    mm5_move_right(m, x);
    if (!c) { return; }
    mm5_anim_set(m, x, 0x6Eu);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    mm5_handler(m, x, 0xA140u);
    pm_look(m, x);
}

/* $0DA0F5: running right ($6D) to screen $0A's $80, then the jump down. */
static void pm_run(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x20u);
    mm5_move_right(m, x);
    if (O(MM5_O_XHI, x) != 0x0Au) { return; }
    if (0x80u >= O(MM5_O_XLO, x)) { return; }
    O(MM5_O_XLO, x) = 0x80u;
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 4u;
    mm5_handler(m, x, 0xA11Du);
    pm_drop(m, x);
}

/* $0DA0D9: Mega Man walking out ($1D) past $80: off after him. */
static void pm_ready(Mm5Machine *m, uint8_t x)
{
    if (R(0x30) != 0x1Du) { return; }
    if (O(MM5_O_XLO, 0u) < 0x80u) { return; }
    mm5_anim_set(m, x, 0x6Du);
    mm5_handler(m, x, 0xA0F5u);
    pm_run(m, x);
}

/* $0DA09C: Proto Man ($BA) dropping in to the right ($D4). */
static void tba(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    int c = mm5_fall(m, x, &y);
    mm5_move_right(m, x);
    if (0xD4u < O(MM5_O_XLO, x)) { O(MM5_O_XLO, x) = 0xD4u; }
    if (!c) { return; }
    mm5_anim_set(m, x, 0x6Eu);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    O(MM5_O_XLO, x) = 0xD4u;
    mm5_handler(m, x, 0xA0D9u);
    O(MM5_O_XSFRAC, x) = 0x4Cu;
    O(MM5_O_XSPEED, x) = 1u;
}

/* $0DA25D: a block put back ($C1): a spark (type 1, anim $42) at $B2. */
static void tc1(Mm5Machine *m, uint8_t x)
{
    mm5_slot_delete(m, x);
    O(MM5_O_YLO, x) = 0xB2u;
    O(MM5_O_TYPE, x) = 1u;
    mm5_anim_set(m, x, 0x42u);
}

static const Mm5RoutineAt k_wily[] = {
    { 0x02u, 0xA000u, t4f },
    { 0x02u, 0xA017u, bp_room },
    { 0x02u, 0xA040u, bp_colours },
    { 0x02u, 0xA067u, bp_main },
    { 0x02u, 0xA116u, t7a },
    { 0x02u, 0xA14Cu, half_slide },
    { 0x02u, 0xA165u, half_wait },
    { 0x02u, 0xA193u, half_back },
    { 0x02u, 0xA1ACu, half_settle },
    { 0x02u, 0xA214u, t7b },
    { 0x02u, 0xA24Eu, piece_zig },
    { 0x02u, 0xA291u, t7c },
    { 0x02u, 0xA2A8u, cq_room },
    { 0x02u, 0xA2C6u, cq_colours },
    { 0x02u, 0xA307u, cq_centre },
    { 0x02u, 0xA33Eu, cq_circle },
    { 0x02u, 0xA3D0u, cq_bounce },
    { 0x02u, 0xA533u, t7e },
    { 0x02u, 0xA539u, t7d },
    { 0x02u, 0xA553u, ring_ride },
    { 0x1Du, 0xBB3Bu, tb1 },
    { 0x02u, 0xA61Au, ta0 },
    { 0x02u, 0xA631u, wp_room },
    { 0x02u, 0xA64Du, wp_colours },
    { 0x02u, 0xA675u, wp_again },
    { 0x02u, 0xA69Fu, wp_walk },
    { 0x02u, 0xA719u, wp_press },
    { 0x02u, 0xA7AAu, ta1 },
    { 0x03u, 0xA41Du, taf },
    { 0x05u, 0xA37Cu, t0f },
    { 0x1Cu, 0x99FEu, t9e },
    { 0x1Cu, 0x9A30u, met_air },
    { 0x1Cu, 0x9A9Eu, met_land },
    { 0x1Cu, 0x9ABCu, met_floor },
    { 0x1Cu, 0x9BF3u, tbf },
    { 0x05u, 0xA38Eu, floor_move },
    { 0x0Du, 0xA000u, tb9 },
    { 0x0Du, 0xA019u, wily_wait },
    { 0x0Du, 0xA03Au, wily_pace },
    { 0x0Du, 0xA093u, wily_carried },
    { 0x0Du, 0xA09Cu, tba },
    { 0x0Du, 0xA0D9u, pm_ready },
    { 0x0Du, 0xA0F5u, pm_run },
    { 0x0Du, 0xA11Du, pm_drop },
    { 0x0Du, 0xA140u, pm_look },
    { 0x0Du, 0xA157u, pm_blasts },
    { 0x0Du, 0xA16Cu, pm_wait2 },
    { 0x0Du, 0xA191u, pm_pace },
    { 0x0Du, 0xA1E3u, pm_hold },
    { 0x0Du, 0xA1FEu, pm_walk },
    { 0x0Du, 0xA227u, pm_off },
    { 0x0Du, 0xA240u, pm_whistle2 },
    { 0x0Du, 0xA254u, pm_gone },
    { 0x0Du, 0xA25Du, tc1 },
    { 0x04u, 0xA000u, ta5 },
    { 0x04u, 0xA01Au, wm_room },
    { 0x04u, 0xA059u, wm_colours },
    { 0x04u, 0xA076u, wm_main },
    { 0x04u, 0xA08Fu, wm_lurch },
    { 0x04u, 0xA16Au, ta6 },
    { 0x04u, 0xA1AAu, ta7 },
    { 0x04u, 0xA1D9u, ta8 },
    { 0x04u, 0xA23Au, ta9 },
    { 0x04u, 0xA26Bu, wm_blow },
    { 0x04u, 0xA305u, wm_wait_capsule },
    { 0x04u, 0xA325u, taa },
    { 0x04u, 0xA344u, cap_room },
    { 0x04u, 0xA369u, cap_colours },
    { 0x04u, 0xA3A5u, cap_fire },
    { 0x04u, 0xA413u, cap_fire_wait },
    { 0x04u, 0xA43Bu, cap_move },
    { 0x04u, 0xA485u, cap_appear },
    { 0x04u, 0xA4FAu, tab },
    { 0x04u, 0xA538u, t47 },
    { 0x04u, 0xA54Fu, t47_roll },
    { 0x04u, 0xA584u, tb2 },
    { 0x03u, 0xA4A3u, tb0 },
};

int mm5_wily_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_wily, sizeof k_wily / sizeof k_wily[0], m, x, bank, h);
}
