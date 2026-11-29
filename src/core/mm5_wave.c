/* mm5_wave.c -- the routines of Wave Man's stage's enemies, its lifts and
 * the water bike's start and end (docs/MM456_PORT_PLAN.md, Q5): bank $1C
 * $8xxx, bank $1D, banks $03, $05 and $0A, transcribed.  Dispatched by
 * handler from mm5_enemies.c. */
#include "core/mm5_enemy_lib.h"

/* ---- type $0E (bank $05 $A2EA): makes the rising bubbles ($0D) ------------- */

/* $05A301: every $51 frames a bubble ($A360-$A374 by $0480, five in turn:
 * its animation, X, box and handler). */
static void bubbles(Mm5Machine *m, uint8_t x)
{
    uint8_t y, k;
    if (O(MM5_O_VARA, x) == 0u) {
        y = mm5_free_y(m);
        if (!m->carry) {
            R(0x0F) = y;
            k = O(MM5_O_VARB, x);
            R(0x0E) = k;
            mm5_spawn_at(m, x, y, RD(0xA360u + k));
            O(MM5_O_TYPE, y) = 0x0Du;
            O(MM5_O_XLO, y) = RD(0xA365u + k);
            R(0x0588u + y) = RD(0xA36Fu + k);
            O(MM5_O_HANDLER, y) = RD(0xA374u + k);
            HIT(y) = RD(0xA36Au + k);
            if (HIT(y) == 0u && R(0xF9) != 8u) { O(MM5_O_FRAME, y) = 4u; }
            x = R(0xA6);
            if (++O(MM5_O_VARB, x) == 5u) { O(MM5_O_VARB, x) = 0u; }
        }
        O(MM5_O_VARA, x) = 0x51u;
    }
    --O(MM5_O_VARA, x);
}

static void t0e(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_VARB, x) = RD(0xA371u + R(0xF9));
    O(MM5_O_VARA, x) = 0x50u;
    mm5_handler(m, x, 0xA301u);
    bubbles(m, x);
}

/* ---- type $0D (bank $05 $A216 / $A284): the bubbles that carry him up ------- */

/* $05A276: popped at a ceiling. */
static void pop(Mm5Machine *m, uint8_t x)
{
    mm5_anim_set(m, x, 0x84u);
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 1u;
}

/* $05A242: rising; stood on ($10 above him and more), carrying him ($37). */
static void bubble_up(Mm5Machine *m, uint8_t x)
{
    int c;
    if (mm5_move_up_probe(m, x, 0x18u)) { pop(m, x); return; }
    R(0x10) = 0x64u;
    --O(MM5_O_YLO, x);
    c = mm5_touch(m, x);
    ++O(MM5_O_YLO, x);
    if (!c && O(MM5_O_YLO, x) >= R(0x0378) && (uint8_t)(O(MM5_O_YLO, x) - R(0x0378)) >= 0x10u) {
        R(0x37) = x;
        R(0x10) = 0x5Cu;
    }
    if (R(0x10) != O(MM5_O_ANIM, x)) { mm5_anim_set(m, x, R(0x10)); }
}

/* $05A216: grown (frame 4): rising. */
static void bubble(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 4u) { return; }
    mm5_anim_set(m, x, 0x64u);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 0x14u);
    O(MM5_O_YSFRAC, x) = 0x80u;
    O(MM5_O_YSPEED, x) = 0u;
    ++O(MM5_O_FLAGS, x);
    mm5_handler(m, x, 0xA242u);
    bubble_up(m, x);
}

/* $05A2AE: the small bubble rising; at a ceiling ($10 bit 4) or $1E
 * frames after he stood on it, it pops. */
static void bubble2_up(Mm5Machine *m, uint8_t x)
{
    (void)mm5_move_up_probe(m, x, 0x14u);
    if (!(R(0x10) & 0x10u)) {
        if (O(MM5_O_VARA, x) == 0u) {
            if (mm5_touch(m, x)) { return; }
            if (O(MM5_O_YLO, x) < R(0x0378)) { return; }
            if ((uint8_t)(O(MM5_O_YLO, x) - R(0x0378)) < 8u) { return; }
            R(0x37) = x;
            O(MM5_O_VARA, x) = 0x1Eu;
        }
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0x5Du);
    O(MM5_O_TYPE, x) = 1u;
}

/* $05A284 */
static void bubble2(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    mm5_anim_set(m, x, 0x66u);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 1u;
    ++O(MM5_O_FLAGS, x);
    mm5_handler(m, x, 0xA2AEu);
    bubble2_up(m, x);
}

/* ---- type $23 ($1C95A8): the spout that reaches out ($9635/$963F) ----------- */

static void t23(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    unsigned s;
    if (O(MM5_O_TIMER, x) == 8u && O(MM5_O_FRAME, x) == 9u) {
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) ^ 0x20u);
    }
    y = O(MM5_O_FRAME, x);
    if (y == 2u && O(MM5_O_TIMER, x) == 0u) { mm5_sfx(m, 0x38u, x); }
    R(0x0D) = O(MM5_O_YLO, x);
    a = 0u;
    if (!(O(MM5_O_FLAGS, x) & 0x40u)) { a = (uint8_t)(R(0x0D) + RD(0x9635u + y)); }
    if (a == 0u) { a = (uint8_t)(R(0x0D) - RD(0x9635u + y)); }
    O(MM5_O_YLO, x) = a;
    R(0x0E) = O(MM5_O_XLO, x);
    R(0x0F) = O(MM5_O_XHI, x);
    s = R(0x0E) < RD(0x963Fu + y);                    /* the borrow */
    if (!(O(MM5_O_FLAGS, x) & 0x20u) && R(0x0F) >= s) {
        O(MM5_O_XLO, x) = (uint8_t)(R(0x0E) - RD(0x963Fu + y));
        O(MM5_O_XHI, x) = (uint8_t)(R(0x0F) - s);
    } else {
        if (!(O(MM5_O_FLAGS, x) & 0x20u)) { O(MM5_O_XLO, x) = (uint8_t)(R(0x0E) - RD(0x963Fu + y)); }
        s = (unsigned)R(0x0E) + RD(0x963Fu + y);
        O(MM5_O_XLO, x) = (uint8_t)s;
        O(MM5_O_XHI, x) = (uint8_t)(R(0x0F) + (s >> 8));
    }
    if (!mm5_touch(m, x)) { mm5_touch_hurt(m, x); }
    O(MM5_O_YLO, x) = R(0x0D);
    O(MM5_O_XLO, x) = R(0x0E);
    O(MM5_O_XHI, x) = R(0x0F);
}

/* ---- type $27 ($1DAB3F): rises out of the water, spits, sinks --------------- */

static void t27(Mm5Machine *m, uint8_t x);

/* $1DABC8: sinking ($AC03 steps, $AC09 boxes); down (frame 5), a rest. */
static void t27_sink(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    y = O(MM5_O_FRAME, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - RD(0xAC03u + y));
    HIT(x) = RD(0xAC09u + y);
    if (y != 5u) { return; }
    mm5_handler(m, x, 0xAB3Fu);
    mm5_anim_set(m, x, 0x59u);
    O(MM5_O_VARC, x) = 0x3Cu;
}

/* $1DAB98: up: seven turns of its frame 3, then sinking. */
static void t27_up(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 2u || O(MM5_O_FRAME, x) != 3u) { return; }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_handler(m, x, 0xABC8u);
    mm5_anim_set(m, x, 0x91u);
    HIT(x) = 0xA0u;
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
    t27_sink(m, x);
}

/* $1DAB66: rising ($ABFB steps, $ABFF boxes) to frame 3. */
static void t27_rise(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 2u) { return; }
    y = O(MM5_O_FRAME, x);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - RD(0xABFBu + y));
    HIT(x) = RD(0xABFFu + y);
    if (y != 3u) { return; }
    mm5_handler(m, x, 0xAB98u);
    mm5_anim_set(m, x, 0x95u);
    O(MM5_O_VARA, x) = 7u;
    t27_up(m, x);
}

/* $1DAB3F: under; after $0498, him within $20 across and $18 high: up. */
static void t27(Mm5Machine *m, uint8_t x)
{
    int c;
    O(MM5_O_TIMER, x) = 0u;
    if (O(MM5_O_VARC, x) != 0u) {
        if (--O(MM5_O_VARC, x) != 0u) { return; }
    }
    if (mm5_distance_to_player(m, x, &c) >= 0x20u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x18u) { return; }
    mm5_handler(m, x, 0xAB66u);
    t27_rise(m, x);
}

/* ---- type $35 ($1C9D59): the torpedo launcher at the screen's edge ($37) ---- */

/* $1C9DCF: along, $0528 kept. */
static void t35_go(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = f;
}

/* $1C9D9E: every $3C frames a torpedo ($37, 8 px a frame, right). */
static void t35_fire(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (--O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x3Cu;
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x87u;
        O(MM5_O_TYPE, y) = 0x37u;
        R(0x10) = 0x57u;
        mm5_spawn_offset(m, x, y, 0x5Bu);
        O(MM5_O_DIR, y) = 1u;
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 8u;
    }
    t35_go(m, x);
}

static void t35(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_DIR, x) = (uint8_t)((O(MM5_O_SPAWN, x) & 1u) + 1u);
    mm5_face_dir(m, x);
    mm5_handler(m, x, 0x9DCFu);
    O(MM5_O_DIR, x) = 1u;
    if (O(MM5_O_SPAWN, x) & 1u) { t35_go(m, x); return; }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    O(MM5_O_XLO, x) = R(0xFC);
    O(MM5_O_XHI, x) = R(0xF9);
    mm5_handler(m, x, 0x9D9Eu);
    O(MM5_O_VARA, x) = 0x3Cu;
    t35_fire(m, x);
}

/* ---- type $5F ($1DA68C): the hopping shrimp -------------------------------- */

/* $1DA6C5: a hop. */
static void t5f_hop(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0xA8u;
    O(MM5_O_YSPEED, x) = 5u;
    mm5_handler(m, x, 0xA699u);
}

/* $1DA6B7: landed: at frame 2, another hop. */
static void t5f_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 4u || O(MM5_O_FRAME, x) != 2u) { return; }
    t5f_hop(m, x);
}

/* $1DA699: in the air. */
static void t5f_air(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    O(MM5_O_TIMER, x) = 0u;
    if (!mm5_fall(m, x, &y)) { mm5_move_dir_x(m, x); return; }
    O(MM5_O_FRAME, x) = 1u;
    mm5_handler(m, x, 0xA6B7u);
    t5f_land(m, x);
}

static void t5f(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_XSFRAC, x) = 0xB5u;
    O(MM5_O_XSPEED, x) = 0u;
    t5f_hop(m, x);
    t5f_air(m, x);
}

/* ---- type $44 (bank $03 $A4CF): the whale in the background ------------------ */

/* $03A60E: above $59, a shot at him from its mouth ($4E). */
static void whale_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_YLO, x) >= 0x59u) { return; }
    y = mm5_free_y(m);
    if (m->carry) { return; }
    mm5_spawn_at(m, x, y, 0xB5u);
    O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, x) + 0x28u);
    O(MM5_O_XLO, y) = (uint8_t)(O(MM5_O_XLO, y) - 0x38u);
    O(MM5_O_TYPE, y) = 0x4Eu;
    HIT(y) = 0x80u;
    mm5_speed_dir(m, y, mm5_angle_to_player(m, y), 0x28u);
}

/* $03A582: swimming (turned up and down every $50 frames, about every
 * $140); the split's scroll ($FA, $78) by its place; hit at its head. */
static void whale_swim(Mm5Machine *m, uint8_t x)
{
    uint8_t h, px, py;
    unsigned b;
    int c;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) == 0u) {
        whale_shot(m, x);
        x = R(0xA6);
        O(MM5_O_VARA, x) = 0x50u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);
    }
    b = O(MM5_O_VARB, x) < 1u;
    O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) - 1u);
    O(MM5_O_VARC, x) = (uint8_t)(O(MM5_O_VARC, x) - b);
    if ((O(MM5_O_VARC, x) | O(MM5_O_VARB, x)) == 0u) {
        whale_shot(m, x);
        x = R(0xA6);
        O(MM5_O_VARB, x) = 0x40u;
        O(MM5_O_VARC, x) = 1u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);
    }
    R(0xFA) = (uint8_t)(0xA0u - O(MM5_O_YLO, x));
    R(0x78) = (uint8_t)(0xC0u - O(MM5_O_XLO, x));
    h = HIT(x);
    px = O(MM5_O_XLO, x);
    O(MM5_O_XLO, x) = (uint8_t)(px - 0x20u);
    py = O(MM5_O_YLO, x);
    O(MM5_O_YLO, x) = (uint8_t)(py - 8u);
    HIT(x) = 0u;
    c = mm5_shot_hits(m, x);
    O(MM5_O_YLO, x) = py;
    O(MM5_O_XLO, x) = px;
    HIT(x) = h;
    if (c) { return; }
    R(0x00) = 0x40u;
    mm5_shot_hit(m, x);
}

/* $03A51F: its colours faded in ($A64A less $0480, every 8 frames); then
 * swimming. */
static void whale_fade(Mm5Machine *m, uint8_t x)
{
    int y;
    unsigned b;
    if (O(MM5_O_VARA, x) == 0u) {
        for (y = 0x0B; y >= 0; --y) {
            uint8_t a = RD(0xA64Au + (unsigned)y);
            a = a < O(MM5_O_VARB, x) ? 0x0Fu : (uint8_t)(a - O(MM5_O_VARB, x));
            R(0x0600u + (unsigned)y) = a;
            R(0x0620u + (unsigned)y) = a;
        }
        R(0x18) = 0xFFu;
        O(MM5_O_VARA, x) = 8u;
        b = O(MM5_O_VARB, x) < 0x10u;
        O(MM5_O_VARB, x) = (uint8_t)(O(MM5_O_VARB, x) - 0x10u);
        if (b) {
            O(MM5_O_YSFRAC, x) = 0u;
            O(MM5_O_YSPEED, x) = 1u;
            O(MM5_O_XSFRAC, x) = 0x40u;
            O(MM5_O_XSPEED, x) = 0u;
            O(MM5_O_DIR, x) = 0x0Au;
            O(MM5_O_VARA, x) = 0x50u;
            O(MM5_O_VARB, x) = 0x40u;
            O(MM5_O_VARC, x) = 1u;
            mm5_handler(m, x, 0xA582u);
            whale_swim(m, x);
            return;
        }
    }
    --O(MM5_O_VARA, x);
}

/* $03A4EE: the rows drawn ($1E): the split ($99 5, $9B $8F), its CHR. */
static void whale_wait(Mm5Machine *m, uint8_t x)
{
    if (R(0x1E) != 0u) { return; }
    R(0x78) = 0u;
    R(0x7A) = 0x22u;
    R(0x7B) = 0x40u;
    R(0x9B) = 0x8Fu;
    R(0x99) = 5u;
    R(0xFD) = 2u;
    R(0xEA) = 0x7Cu;
    R(0xEB) = 0x7Eu;
    O(MM5_O_VARB, x) = 0x30u;
    mm5_handler(m, x, 0xA51Fu);
    whale_fade(m, x);
}

/* $03A4CF: no palette animation running: its rows drawn ($1E, $23 $44). */
static void whale(Mm5Machine *m, uint8_t x)
{
    if ((R(0x05F0) | R(0x05F1) | R(0x05F2)) != 0u) { return; }
    R(0x1E) = 0x80u;
    R(0x55) = 0x80u;
    R(0x23) = 0x44u;
    mm5_handler(m, x, 0xA4EEu);
    whale_wait(m, x);
}

/* ---- type $05 (bank $0A $A69F): the water bike, mounted (state $0B) ---------- */

static void bike_start(Mm5Machine *m, uint8_t x)
{
    if (mm5_touch(m, x)) { return; }
    R(0x0330) = O(MM5_O_XLO, x);                       /* $0AA687 */
    R(0x0378) = O(MM5_O_YLO, x);
    R(0x0528) = (uint8_t)(R(0x0528) | 0x10u);
    mm5_slot_delete(m, x);
    R(0x30) = 0x0Bu;
    R(0x03A8) = 0u;
    R(0x03D8) = 0u;
    R(0x03C0) = 4u;
    R(0x03F0) = 4u;
    R(0x0420) = 1u;
    R(0x0468) = 0u;
    if (R(0x0378) != 0x90u) { R(0x0468) = 0x20u; }
}

/* ---- type $42 (bank $05 $A4AC): the bike's end (state $0D) ------------------- */

/* $05A4F3: his feet ($1D) where it stands, it gone. */
static void bike_end_touch(Mm5Machine *m, uint8_t x)
{
    if (mm5_touch(m, x)) { return; }
    R(0x0558) = 0x1Du;                                 /* $FEAE9, Y = 0 */
    R(0x0540) = 0u;
    R(0x0570) = 0u;
    R(0x0330) = O(MM5_O_XLO, x);
    R(0x0348) = O(MM5_O_XHI, x);
    R(0x0378) = O(MM5_O_YLO, x);
    R(0x0390) = O(MM5_O_YHI, x);
    mm5_slot_delete(m, x);
}

/* $05A4AC: state $0D, his shots cleared, the buster, the bike's colours. */
static void bike_end(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int i;
    if (R(0x30) != 0u) { return; }
    mm5_sfx(m, 0xF1u, x);
    R(0x30) = 0x0Du;
    for (y = 4u; y != 0u; --y) { mm5_slot_delete(m, y); }
    R(0x32) = 0u;
    R(0x50) = 0u;
    R(0x38) = 0u;
    R(0x2E) = 0u;
    R(0xED) = 6u;
    for (i = 3; i >= 0; --i) {
        R(0x0610u + (unsigned)i) = RD(0xA51Bu + (unsigned)i);
        R(0x0630u + (unsigned)i) = RD(0xA51Bu + (unsigned)i);
    }
    R(0x18) = 0xFFu;
    R(0x03A8) = 0x4Cu;
    R(0x03C0) = 1u;
    mm5_handler(m, x, 0xA4F3u);
    bike_end_touch(m, x);
}

/* ---- Wave Man (type $86, bank $07 $A45B), his harpoon $87, his geyser $88 --- */

/* $07A54F: his jump; landed (frame 2), after 8 standing again. */
static void wave_air(Mm5Machine *m, uint8_t x)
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
    mm5_handler(m, x, 0xA45Bu);
    mm5_anim_set(m, x, 0x2Au);
}

/* $07A4FC: the harpoon's throw (timer 4: type $87), then (8) a jump at
 * him ($854D: arc $E6 & 1). */
static void wave_throw(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_TIMER, x) == 4u) {
        y = mm5_free_y(m);
        if (m->carry) { return; }
        HIT(y) = 0x8Au;
        O(MM5_O_TYPE, y) = 0x87u;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x42u);
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 2u;
        mm5_spawn_offset(m, x, y, 0x2Fu);
        return;
    }
    if (O(MM5_O_TIMER, x) != 8u) { return; }
    mm5_handler(m, x, 0xA54Fu);
    mm5_catapult(m, x, (uint8_t)(R(0xE6) & 1u), mm5_distance_to_player(m, x, &c));
    mm5_anim_set(m, x, 0x29u);
}

/* $07A4DA: his geyser gone, the throw. */
static void wave_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    O(MM5_O_TIMER, x) = 0u;
    y = O(MM5_O_VARC, x);
    if (O(MM5_O_TYPE, y) != 0u) { return; }
    mm5_handler(m, x, 0xA4FCu);
    mm5_anim_set(m, x, 0x2Bu);
    wave_throw(m, x);
}

/* $07A45B: his pose: at its frame 0 (timer 2) Mega Man's X noted; at 3 a
 * geyser ($88) near it ($A585/$A58D by $E4, on this screen, $18-$E8). */
static void wave_man(Mm5Machine *m, uint8_t x)
{
    uint8_t y, k, a;
    unsigned s;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    if (O(MM5_O_FRAME, x) == 0u) {
        if (O(MM5_O_TIMER, x) == 2u) { O(MM5_O_VARB, x) = R(0x0330); }
        return;
    }
    if (O(MM5_O_FRAME, x) != 3u) { return; }
    R(0x0F) = x;
    mm5_handler(m, x, 0xA4DAu);
    y = mm5_free_y(m);
    if (m->carry) { return; }
    HIT(y) = 0x87u;
    O(MM5_O_VARC, x) = y;
    O(MM5_O_TYPE, y) = 0x88u;
    mm5_spawn_at(m, x, y, 0x2Cu);
    O(MM5_O_YLO, y) = 0xBCu;
    R(0x00) = O(MM5_O_VARB, x);
    a = (uint8_t)(R(0xE7) + R(0xE4));                 /* (the carry clear) */
    R(0xE4) = a;
    k = (uint8_t)(a & 7u);
    for (;;) {
        s = (unsigned)R(0x00) + RD(0xA585u + k);
        O(MM5_O_XLO, y) = (uint8_t)s;
        a = (uint8_t)(O(MM5_O_XHI, y) + RD(0xA58Du + k) + (s >> 8));
        if (a == R(0x0348) && O(MM5_O_XLO, y) >= 0x18u && O(MM5_O_XLO, y) < 0xE8u) { break; }
        k = (uint8_t)((k + 1u) & 7u);
    }
    O(MM5_O_VARA, y) = R(0x0E);
}

/* $07A595 (type $87): the harpoon, straight. */
static void wave_harpoon(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
}

/* $07A5EB: the geyser falling back ($A608 its box by frame). */
static void geyser_down(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 2u) { return; }
    HIT(x) = RD(0xA608u + O(MM5_O_FRAME, x));
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
}

/* $07A5C4: the geyser up, $3C frames. */
static void geyser_up(Mm5Machine *m, uint8_t x)
{
    ++O(MM5_O_VARC, x);
    if (O(MM5_O_VARC, x) != 0x3Cu) { return; }
    mm5_anim_set(m, x, 0x2Eu);
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
    HIT(x) = 0x9Bu;
    mm5_handler(m, x, 0xA5EBu);
    geyser_down(m, x);
}

/* $07A598 (type $88): the geyser rising ($A605 its box by frame) to frame 2. */
static void geyser(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 2u) { return; }
    O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) - 4u);
    y = O(MM5_O_FRAME, x);
    HIT(x) = RD(0xA605u + y);
    if (y != 2u) { return; }
    mm5_anim_set(m, x, 0x2Du);
    mm5_handler(m, x, 0xA5C4u);
    geyser_up(m, x);
}

/* ---- the whale's end: type $AE ($0AA0F4), then type $30 ($1C90BA) ----------- */

/* $0AA0F4: every other slot of 8-23 emptied ($1C84C4: $F2FE from $17 down),
 * the palette's first twelve of both halves black, slot x a type $30. */
static void tae(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x00) = x;
    for (y = 0x17u; y != 7u; --y) {
        if (y != R(0x00)) { mm5_slot_delete(m, y); }
    }
    for (y = 0u; y < 0x0Cu; ++y) {
        R(0x0600u + y) = 0x0Fu;
        R(0x0620u + y) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0u);
    O(MM5_O_TYPE, x) = 0x30u;
    HIT(x) = 0u;
    R(0xFD) = 0u;
    R(0xFA) = 0u;
    R(0x99) = 0u;
    R(0x55) = 0u;
    R(0xEA) = 0x84u;
    R(0xEB) = 0x7Au;
}

/* $1C90BA: every 16 frames a burst of puffs (type $2F at $0480 + $19 of
 * $EB62's offsets), five in all, then slot x emptied. */
static void t30(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    O(MM5_O_VARA, x) = 0x10u;
    R(0x0F) = x;
    y = mm5_free_y(m);
    if (!m->carry) {
        mm5_sfx(m, 0x2Cu, x);
        O(MM5_O_TYPE, y) = 0x2Fu;
        HIT(y) = 0u;
        R(0x10) = (uint8_t)(O(MM5_O_VARB, x) + 0x19u);
        mm5_spawn_offset(m, x, y, 0x42u);
    }
    if (++O(MM5_O_VARB, x) == 5u) { mm5_slot_delete(m, x); }
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_wave[] = {
    { 0x05u, 0xA2EAu, t0e },
    { 0x05u, 0xA301u, bubbles },
    { 0x05u, 0xA216u, bubble },
    { 0x05u, 0xA242u, bubble_up },
    { 0x05u, 0xA284u, bubble2 },
    { 0x05u, 0xA2AEu, bubble2_up },
    { 0x1Cu, 0x95A8u, t23 },
    { 0x1Cu, 0x90FAu, NULL },
    { 0x1Du, 0xAB3Fu, t27 },
    { 0x1Du, 0xAB66u, t27_rise },
    { 0x1Du, 0xAB98u, t27_up },
    { 0x1Du, 0xABC8u, t27_sink },
    { 0x1Cu, 0x9D59u, t35 },
    { 0x1Cu, 0x9D9Eu, t35_fire },
    { 0x1Cu, 0x9DCFu, t35_go },
    { 0x1Du, 0xA68Cu, t5f },
    { 0x1Du, 0xA699u, t5f_air },
    { 0x1Du, 0xA6B7u, t5f_land },
    { 0x0Au, 0xA0F4u, tae },
    { 0x1Cu, 0x90BAu, t30 },
    { 0x03u, 0xA4CFu, whale },
    { 0x03u, 0xA4EEu, whale_wait },
    { 0x03u, 0xA51Fu, whale_fade },
    { 0x03u, 0xA582u, whale_swim },
    { 0x0Au, 0xA69Fu, bike_start },
    { 0x05u, 0xA4ACu, bike_end },
    { 0x05u, 0xA4F3u, bike_end_touch },
    { 0x07u, 0xA45Bu, wave_man },
    { 0x07u, 0xA4DAu, wave_wait },
    { 0x07u, 0xA4FCu, wave_throw },
    { 0x07u, 0xA54Fu, wave_air },
    { 0x07u, 0xA595u, wave_harpoon },
    { 0x07u, 0xA598u, geyser },
    { 0x07u, 0xA5C4u, geyser_up },
    { 0x07u, 0xA5EBu, geyser_down },
};

int mm5_wave_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_wave, sizeof k_wave / sizeof k_wave[0], m, x, bank, h);
}
