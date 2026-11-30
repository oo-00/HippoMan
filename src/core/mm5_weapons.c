/* mm5_weapons.c -- Mega Man 5's weapons (docs/MM456_PORT_PLAN.md, Q5):
 * their routines as B is pressed (bank $1B, $9571/$9581 by the weapon $32)
 * and their shots in flight (bank $1D $B0F7-$B82F), Beat among them,
 * transcribed.  Rush (bank $02) is in mm5_rush.c. */
#include "core/mm5_enemy_lib.h"
#include "core/mm5_player.h"

#define P_B 0x40u

/* ---- the routines' helpers (bank $1B) ----------------------------------------- */

/* $9554: slot y's direction: Left/Right held, else the way he faces
 * ($0420 too); his facing drawn. */
static void aim(Mm5Machine *m, uint8_t y)
{
    uint8_t a = (uint8_t)(R(0x16) & 3u);
    if (a == 0u) {
        O(MM5_O_DIR, y) = 2u;
        if (O(MM5_O_FLAGS, 0u) & 0x20u) { a = 1u; }
    }
    if (a != 0u) {
        O(MM5_O_DIR, y) = a;
        O(MM5_O_DIR, 0u) = a;
    }
    mm5_face_dir(m, 0u);
}

/* $953D / $1DB5E8: the weapon's energy ($B0 + $32) less a, kept at 0. */
static void use_energy(Mm5Machine *m, uint8_t a)
{
    uint8_t y = R(0x32), v;
    R(0x00) = a;
    v = (uint8_t)(R(0x00B0u + y) & 0x7Fu);
    v = v < R(0x00) ? 0u : (uint8_t)(v - R(0x00));
    R(0x00B0u + y) = (uint8_t)(v | 0x80u);
}

/* $984F: the tiles beside him (probe y), $36 kept. */
static void tiles_beside(Mm5Machine *m, uint8_t y)
{
    uint8_t keep = R(0x36);
    (void)mm5_tiles_horizontal(m, 0u, y);
    R(0x36) = keep;
}

/* $951C: slot y made in a wall: at his X instead. */
static void out_of_wall(Mm5Machine *m, uint8_t y)
{
    R(0x0F) = y;
    tiles_beside(m, (uint8_t)((O(MM5_O_DIR, y) >> 1) | 0x22u));
    y = R(0x0F);
    if (!(R(0x10) & 0x10u)) { return; }
    O(MM5_O_XLO, y) = R(0x0330);
    O(MM5_O_XHI, y) = R(0x0348);
}

/* $929F: the shooting pose. */
static void pose(Mm5Machine *m)
{
    R(0x33) = 0x10u;
    if (R(0x34) != 0u) { return; }
    R(0x34) = 1u;
    ++O(MM5_O_ANIM, 0u);
}

/* The first empty slot of 3-1 (0: none). */
static uint8_t free_shot(Mm5Machine *m)
{
    uint8_t y;
    for (y = 3u; y != 0u; --y) {
        if (O(MM5_O_TYPE, y) == 0u) { return y; }
    }
    return 0u;
}

/* ---- the routines ------------------------------------------------------------ */

/* $92AF (weapon 1): on the floor, three waves along it (type $75). */
static void fire_waves(Mm5Machine *m)
{
    uint8_t y;
    if (!(R(0x14) & P_B)) { return; }
    if ((R(0x0301) | R(0x0302) | R(0x0303)) != 0u) { return; }
    aim(m, 1u);
    tiles_beside(m, (uint8_t)((R(0x0421) >> 1) | 0x20u));
    if (R(0x48) & 0x10u) { return; }
    if (!(R(0x49) & 0x10u)) {
        if (R(0x46) == 0u) { return; }
        if (RD(0x95E8u + R(0x26)) != R(0x0378)) { return; }
    }
    for (y = 3u; y != 0u; --y) {
        R(0x10) = (uint8_t)((R(0x0421) & 1u) | 0x3Eu);
        mm5_spawn_offset(m, 0u, y, 0xB2u);
        O(MM5_O_TYPE, y) = 0x75u;
        HIT(y) = 0u;
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 3u;
        O(MM5_O_VARA, y) = 0x13u;
        O(MM5_O_VARC, y) = RD(0x95E1u + y);
        O(MM5_O_FLAGS, y) = (uint8_t)((RD(0x95E4u + y) | O(MM5_O_FLAGS, y)) & 0xDFu);
        O(MM5_O_DIR, y) = R(0x0421);
        mm5_hop_y(m, y);
    }
    R(0x5B) = R(0x32);
    use_energy(m, 2u);
    mm5_sfx(m, 0x40u, 0u);
    pose(m);
}

/* $923B (weapons 2 and 3): one shot in slot 1 ($95A8 its type, $95AB its
 * animation, $95AE its speed, $95B1 its sound); weapon 3's out of a wall. */
static void fire_one(Mm5Machine *m)
{
    uint8_t y;
    if (!(R(0x14) & P_B)) { return; }
    if ((R(0x0301) | R(0x0302) | R(0x0303)) != 0u) { return; }
    aim(m, 1u);
    R(0x10) = 0x36u;
    if (O(MM5_O_FLAGS, 0u) & 0x20u) {
        ++R(0x10);
        R(0x0421) = 1u;
    }
    y = R(0x32);
    R(0x0301) = RD(0x95A8u + y);
    R(0x03A9) = 0u;
    R(0x03D9) = 0u;
    R(0x0409) = 0u;
    R(0x03C1) = RD(0x95AEu + y);
    R(0x03F1) = RD(0x95AEu + y);
    mm5_sfx(m, RD(0x95B1u + y), 0u);
    mm5_spawn_offset(m, 0u, 1u, RD(0x95ABu + y));
    use_energy(m, 1u);
    R(0x5B) = R(0x32);
    if (R(0x32) == 3u) { out_of_wall(m, 1u); }
    pose(m);
}

/* $933F (weapon 5): a shot ($76, rideable) from a free slot of 3-1. */
static void fire_ride(Mm5Machine *m)
{
    uint8_t y;
    if (!(R(0x14) & P_B)) { return; }
    y = free_shot(m);
    if (y == 0u) { return; }
    aim(m, y);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, y) & 1u) | 0x36u);
    mm5_spawn_offset(m, 0u, y, 0x20u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 1u);
    O(MM5_O_TYPE, y) = 0x76u;
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 0u;
    HIT(y) = 0x1Au;
    R(0x5B) = R(0x32);
    O(MM5_O_VARA, y) = 0x1Eu;
    out_of_wall(m, y);
    use_energy(m, 2u);
    mm5_sfx(m, 0x1Au, 0u);
    pose(m);
}

/* $9394 (weapon 4): a bouncing shot ($72) from a free slot of 3-1. */
static void fire_bounce(Mm5Machine *m)
{
    uint8_t y;
    if (!(R(0x14) & P_B)) { return; }
    y = free_shot(m);
    if (y == 0u) { return; }
    aim(m, y);
    R(0x10) = (uint8_t)((O(MM5_O_DIR, y) & 1u) | 0x36u);
    mm5_spawn_offset(m, 0u, y, 0xB1u);
    HIT(y) = 0u;
    O(MM5_O_TYPE, y) = 0x72u;
    mm5_hop_y(m, y);
    R(0x5B) = R(0x32);
    O(MM5_O_VARA, y) = 0x78u;
    O(MM5_O_XSFRAC, y) = 0u;
    O(MM5_O_XSPEED, y) = 1u;
    out_of_wall(m, y);
    use_energy(m, 1u);
    mm5_sfx(m, 0x1Au, 0u);
    pose(m);
}

/* $93E7 (weapon 9): the shield round him ($77, slot 1). */
static void fire_shield(Mm5Machine *m)
{
    if (!(R(0x14) & P_B)) { return; }
    if (R(0x0301) != 0u) { return; }
    mm5_spawn_at(m, 0u, 1u, 0xB3u);
    R(0x0529) = (uint8_t)(R(0x0529) & 0xDFu);
    R(0x0301) = 0x77u;
    R(0x0409) = 0u;
    R(0x03A9) = 0u;
    R(0x03C1) = 0u;
    R(0x5B) = R(0x32);
}

/* $9416 (weapon 6): three shots ($78) about him ($95B5-$95C1). */
static void fire_three(Mm5Machine *m)
{
    uint8_t y;
    unsigned s;
    if (!(R(0x14) & P_B)) { return; }
    if ((R(0x0301) | R(0x0302) | R(0x0303)) != 0u) { return; }
    mm5_sfx(m, 0x43u, 0u);
    for (y = 3u; y != 0u; --y) {
        mm5_spawn_at(m, 0u, y, 0xAFu);
        HIT(y) = 0u;
        s = (unsigned)O(MM5_O_XLO, y) + RD(0x95B5u + y);
        O(MM5_O_XLO, y) = (uint8_t)s;
        O(MM5_O_XHI, y) = (uint8_t)(O(MM5_O_XHI, y) + RD(0x95B8u + y) + (s >> 8));
        s = (unsigned)O(MM5_O_YLO, y) + RD(0x95BBu + y);
        O(MM5_O_YLO, y) = (uint8_t)s;
        O(MM5_O_YHI, y) = (uint8_t)(O(MM5_O_YHI, y) + RD(0x95BEu + y) + (s >> 8));
        O(MM5_O_VARA, y) = RD(0x95C1u + y);
        O(MM5_O_VARC, y) = 1u;
        O(MM5_O_TYPE, y) = 0x78u;
        R(0x5B) = R(0x32);
    }
    use_energy(m, 1u);
}

/* $947B (weapon 7): the whole screen ($C5, slot 1, $80 across), a flash. */
static void fire_screen(Mm5Machine *m)
{
    unsigned s;
    if (!(R(0x14) & P_B)) { return; }
    if (R(0x0301) != 0u) { return; }
    mm5_sfx(m, 0x44u, 0u);
    mm5_spawn_at(m, 0u, 1u, 0x62u);
    R(0x0529) = (uint8_t)(R(0x0529) | 0x80u);
    R(0x0301) = 0xC5u;
    R(0x0469) = 6u;
    R(0x0391) = 0u;
    R(0x0379) = 0x80u;
    s = (unsigned)R(0xFC) + 0x80u;
    R(0x0331) = (uint8_t)s;
    R(0x0349) = (uint8_t)(R(0xF9) + (s >> 8));
    R(0x0610) = 0x20u;
    R(0x18) = 0xFFu;
    R(0x5B) = R(0x32);
    use_energy(m, 4u);
}

/* $94D0 (weapon $0C): Beat called ($79, slot 1); no energy ($BC) or out
 * already, the buster. */
static void fire_beat(Mm5Machine *m)
{
    if (!(R(0x14) & P_B)) { return; }
    if (R(0xBC) == 0x80u || R(0x0301) != 0u) { mm5_buster(m); return; }
    mm5_sfx(m, 0x3Eu, 0u);
    mm5_spawn_at(m, 0u, 1u, 0x9Bu);
    R(0x0301) = 0x79u;
    R(0x5B) = R(0x32);
    R(0x0409) = 0u;
    R(0x0379) = 0u;
    R(0x03A9) = 0u;
    R(0x03C1) = 0u;
    R(0x03D9) = 0x80u;
    R(0x03F1) = 2u;
    R(0x04B1) = 8u;
    R(0x0421) = 4u;
}

/* $9087 (weapons $0A/$0B): Rush called (slot 4, $959C its type); out
 * already or no energy, the buster. */
static void fire_rush(Mm5Machine *m)
{
    uint8_t y;
    if (!(R(0x14) & P_B)) { return; }
    if (R(0x0304) != 0u || R(0x00B0u + R(0x32)) == 0x80u) { mm5_buster(m); return; }
    aim(m, 4u);
    R(0x10) = 0x36u;
    if (O(MM5_O_FLAGS, 0u) & 0x20u) {
        ++R(0x10);
        R(0x0424) = 1u;
    }
    mm5_spawn_offset(m, 0u, 4u, 0x4Eu);
    R(0xED) = 0x46u;
    O(MM5_O_FLAGS, 4u) = (uint8_t)(O(MM5_O_FLAGS, 4u) & 0xBFu);
    O(MM5_O_YSFRAC, 4u) = 0u;
    O(MM5_O_YSPEED, 4u) = 8u;
    R(0x037C) = 0u;
    y = R(0x32);
    R(0x0304) = RD(0x959Cu + y);
    R(0x040C) = RD(0x959Eu + y);
}

void mm5_weapon_fire(Mm5Machine *m)
{
    switch ((uint16_t)(R(0x00) | (R(0x01) << 8))) {
    case 0x92AFu: fire_waves(m); break;
    case 0x923Bu: fire_one(m); break;
    case 0x9394u: fire_bounce(m); break;
    case 0x933Fu: fire_ride(m); break;
    case 0x9416u: fire_three(m); break;
    case 0x947Bu: fire_screen(m); break;
    case 0x9553u: break;                               /* an RTS (the kick is the slide's) */
    case 0x93E7u: fire_shield(m); break;
    case 0x9087u: fire_rush(m); break;
    case 0x94D0u: fire_beat(m); break;
    case 0x90E3u: mm5_buster(m); break;
    default: mm5_fault(m, 0x1B0000u | ((uint32_t)R(0x01) << 8) | R(0x00)); break;
    }
}

/* ---- the shots (bank $1D) ------------------------------------------------------ */

/* $1DB0F7 (type $C5): the screen's flash, $0468 frames, at the view's middle. */
static void screen_shot(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(0xFC) + 0x80u;
    O(MM5_O_XLO, x) = (uint8_t)s;
    O(MM5_O_XHI, x) = (uint8_t)(R(0xF9) + (s >> 8));
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    R(0x0610) = R(0x0620);
    R(0x18) = 0xFFu;
    mm5_slot_delete(m, x);
}

/* $1DB35F (type $72): bouncing ($B3B0/$B3B2 by how hard it landed),
 * turned at walls; $0468 frames, then a burst ($C2). */
static void bounce_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x13u;
    O(MM5_O_VARB, x) = O(MM5_O_YSFRAC, x);
    O(MM5_O_VARC, x) = O(MM5_O_YSPEED, x);
    if (mm5_fall(m, x, &y)) {
        y = O(MM5_O_VARC, x) >= 0xFDu ? 0u : 1u;
        O(MM5_O_YSFRAC, x) = RD(0xB3B0u + y);
        O(MM5_O_YSPEED, x) = RD(0xB3B2u + y);
    }
    if (mm5_move_dir_x_probe(m, x, 0x1Au)) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u); }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_slot_delete(m, x);
    mm5_anim_set(m, x, 0x42u);
    O(MM5_O_TYPE, x) = 0xC2u;
}

/* $1DB40B: a piece, bouncing off walls, floors and ceilings, $78 frames. */
static void piece_shot(Mm5Machine *m, uint8_t x)
{
    if (mm5_move_dir_x_probe(m, x, 0x1Au)) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u); }
    if (mm5_move_dir_y_probe(m, x, 0x13u)) { O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu); }
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 1u;
    mm5_anim_set(m, x, 0x42u);
}

/* $1DB3B4 (type $73): along; at a wall three pieces (slots 3-1). */
static void rock_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (!mm5_move_dir_x_probe(m, x, 0x1Au)) { return; }
    R(0x5B) = 0x0Fu;
    for (y = 3u; y != 0u; --y) {
        mm5_spawn_at(m, x, y, 0xADu);
        O(MM5_O_TYPE, y) = 0x73u;
        HIT(y) = 0u;
        mm5_handler(m, y, 0xB40Bu);
        O(MM5_O_DIR, y) = (uint8_t)((O(MM5_O_DIR, x) ^ 3u) | RD(0xB43Bu + y));
        O(MM5_O_XSFRAC, y) = RD(0xB43Eu + y);
        O(MM5_O_XSPEED, y) = RD(0xB441u + y);
        O(MM5_O_YSFRAC, y) = RD(0xB444u + y);
        O(MM5_O_YSPEED, y) = RD(0xB447u + y);
        HIT(y) = 0u;
        O(MM5_O_VARA, y) = 0x78u;
    }
}

/* $1DB45E: steered; its sound every $24 frames; on ($B472). */
static void steered_go(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARC, x) == 0x24u) {
        O(MM5_O_VARC, x) = 0u;
        mm5_sfx(m, 0x41u, x);
    }
    ++O(MM5_O_VARC, x);
    mm5_move_dir_x(m, x);                              /* $1DB472 */
    mm5_move_dir_y(m, x);
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* $1DB44B (type $74): Up or Down held, turned that way for good. */
static void steered_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(0x16) & 0x0Cu);
    if (a != 0u) {
        O(MM5_O_DIR, x) = a;
        mm5_handler(m, x, 0xB45Eu);
    }
    steered_go(m, x);
}

/* $1DB481 (type $75): a wave along the floor ($B4D6 its rise, $B4DC its
 * probe, $B4E2 its size by frame); at a wall gone at frame 5. */
static void wave_shot(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) == 2u) {
        y = O(MM5_O_FRAME, x);
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + RD(0xB4D6u + y));
        O(MM5_O_VARA, x) = RD(0xB4DCu + y);
        R(0x5B) = RD(0xB4E2u + y);
        if (O(MM5_O_VARB, x) != 0u && y == 5u) { mm5_slot_delete(m, x); return; }
    }
    if (O(MM5_O_VARC, x) != 0u) {
        if (--O(MM5_O_VARC, x) != 0u) { return; }
        O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    }
    y = O(MM5_O_VARA, x);
    if (!mm5_fall(m, x, &y)) { return; }
    O(MM5_O_VARB, x) = 0u;
    if (mm5_move_dir_x_probe(m, x, 0x1Au)) { ++O(MM5_O_VARB, x); }
}

/* $1DB5A1: its height kept on the screen as the view moves ($0498; stage
 * $0E by $04C8); gone below $B5FE. */
static void ride_hold(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    O(MM5_O_TIMER, x) = 0u;
    if (R(0x0F) == 0u || R(0x46) == 0u) { return; }
    if (R(0x26) == 0x0Eu) {
        unsigned s = (unsigned)(uint8_t)(R(0xFA) - O(MM5_O_VARE, x)) + O(MM5_O_VARC, x);
        a = (uint8_t)s;
        O(MM5_O_YLO, x) = a;
        if (!(s >> 8)) {
            if (a < 0xF0u) { return; }
            a = (uint8_t)(a + 0x10u);
            O(MM5_O_YLO, x) = a;
            return;
        }
    } else {
        unsigned b = O(MM5_O_VARC, x) < R(0xFA);
        a = (uint8_t)(O(MM5_O_VARC, x) - R(0xFA));
        O(MM5_O_YLO, x) = a;
        if (b) {
            a = (uint8_t)(a - 0x10u);
            O(MM5_O_YLO, x) = a;
        }
    }
    if (a >= RD(0xB5FEu + R(0x26))) { mm5_slot_delete(m, x); }
}

/* $1DB560: stuck in a wall ($0468 frames), then a burst. */
static void ride_stuck(Mm5Machine *m, uint8_t x)
{
    R(0x0F) = 0xFFu;
    if (--O(MM5_O_VARA, x) != 0u) { ride_hold(m, x); return; }
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 1u;
    mm5_anim_set(m, x, 0x42u);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFCu);
}

/* $1DB501 / $1DB51B: flying, faster to 4; into a wall, stuck (its
 * height kept, $0498); ridden ($73), carrying him ($39-$3B) and every 5
 * frames a unit of energy. */
static void ride_fly(Mm5Machine *m, uint8_t x, int accel)
{
    if (accel) {
        unsigned s = (unsigned)O(MM5_O_XSFRAC, x) + 0x33u;
        O(MM5_O_XSFRAC, x) = (uint8_t)s;
        O(MM5_O_XSPEED, x) = (uint8_t)(O(MM5_O_XSPEED, x) + (s >> 8));
        if (O(MM5_O_XSPEED, x) == 4u) { O(MM5_O_XSFRAC, x) = 0u; }
    }
    R(0x0F) = 0u;
    if (mm5_move_dir_x_probe(m, x, 0x1Eu)) {
        ++O(MM5_O_FRAME, x);
        mm5_handler(m, x, 0xB560u);
        O(MM5_O_VARA, x) = 0x78u;
        if (R(0x26) == 0x0Eu) {
            O(MM5_O_VARC, x) = O(MM5_O_YLO, x);
            O(MM5_O_VARE, x) = R(0xFA);
        } else {
            unsigned s = (unsigned)O(MM5_O_YLO, x) + R(0xFA);
            O(MM5_O_VARC, x) = (uint8_t)s;
            if ((s >> 8) || (uint8_t)s >= 0xF0u) { O(MM5_O_VARC, x) = (uint8_t)(s + 0x10u); }
        }
        ride_stuck(m, x);
        return;
    }
    if (x == R(0x73)) {                                /* $1DB57F */
        if (--O(MM5_O_VARA, x) == 0u) {
            O(MM5_O_VARA, x) = 5u;
            use_energy(m, 1u);
        }
        R(0x39) = O(MM5_O_DIR, x);
        R(0x3A) = O(MM5_O_XSFRAC, x);
        R(0x3B) = O(MM5_O_XSPEED, x);
    }
    ride_hold(m, x);
}

static void ride_fly_b501(Mm5Machine *m, uint8_t x) { ride_fly(m, x, 1); }

/* $1DB4E8 (type $76): a wait ($0468), then flying. */
static void ride_shot(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u) {
        if (--O(MM5_O_VARA, x) != 0u) { ride_fly(m, x, 0); return; }
        O(MM5_O_VARA, x) = 5u;
        mm5_handler(m, x, 0xB501u);
    }
    ride_fly(m, x, 1);
}

/* $1DB66D: the shield thrown, along ($0528 kept). */
static void shield_fly(Mm5Machine *m, uint8_t x)
{
    uint8_t f = O(MM5_O_FLAGS, x);
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = f;
}

/* $1DB624 / $1DB654: formed, on him; B throws it (2 units). */
static void shield_held(Mm5Machine *m, uint8_t x)
{
    if (R(0x14) & P_B) {
        O(MM5_O_DIR, x) = (O(MM5_O_FLAGS, 0u) & 0x20u) ? 1u : 2u;
        O(MM5_O_XSFRAC, x) = 0u;
        O(MM5_O_XSPEED, x) = 3u;
        mm5_handler(m, x, 0xB66Du);
        use_energy(m, 2u);
    }
    O(MM5_O_XLO, x) = R(0x0330);
    O(MM5_O_XHI, x) = R(0x0348);
    O(MM5_O_YLO, x) = R(0x0378);
    O(MM5_O_YHI, x) = R(0x0390);
}

/* $1DB60E (type $77): forming round him (to frame 2). */
static void shield_shot(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) == 2u) {
        mm5_anim_set(m, x, 0xABu);
        mm5_handler(m, x, 0xB624u);
        shield_held(m, x);
        return;
    }
    O(MM5_O_XLO, x) = R(0x0330);
    O(MM5_O_XHI, x) = R(0x0348);
    O(MM5_O_YLO, x) = R(0x0378);
    O(MM5_O_YHI, x) = R(0x0390);
}

/* $1DB679 (type $78): spiralling out ($0468 its angle, turned every
 * $0480 frames, slower each quarter: $0498); off the screen past 8, gone. */
static void spiral_shot(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARB, x) == 0u) {
        mm5_speed_dir(m, x, O(MM5_O_VARA, x), 0x48u);
        O(MM5_O_VARA, x) = (uint8_t)((O(MM5_O_VARA, x) - 1u) & 0x0Fu);
        if ((O(MM5_O_VARA, x) & 3u) == 0u) { ++O(MM5_O_VARC, x); }
        O(MM5_O_VARB, x) = O(MM5_O_VARC, x);
        if (O(MM5_O_VARC, x) >= 8u && !(O(MM5_O_FLAGS, x) & 0x80u)) { mm5_slot_delete(m, x); return; }
    }
    if (O(MM5_O_FRAME, x) == 3u) { O(MM5_O_TIMER, x) = 0u; }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    --O(MM5_O_VARB, x);
}

/* ---- Beat (type $79, $1DB6C8) --------------------------------------------------- */

/* $FEC85 / $FECAB: |slot y's Y / X less slot x's|. */
static uint8_t vdist_to(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a = (uint8_t)(O(MM5_O_YLO, y) - O(MM5_O_YLO, x));
    if (O(MM5_O_YLO, y) < O(MM5_O_YLO, x)) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return a;
}

static uint8_t dist_to(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a = (uint8_t)(O(MM5_O_XLO, y) - O(MM5_O_XLO, x));
    unsigned b = O(MM5_O_XLO, y) < O(MM5_O_XLO, x);
    if ((unsigned)O(MM5_O_XHI, y) < (unsigned)O(MM5_O_XHI, x) + b) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    return mm5_wide_dist(m, a, ((long)O(MM5_O_XHI, y) * 256L + O(MM5_O_XLO, y)) -
                               ((long)O(MM5_O_XHI, x) * 256L + O(MM5_O_XLO, x)));   /* (WIDE SPAWN: capped) */
}

/* $1DB783: the nearest target (hittable, on the screen: the larger of its
 * distances the least): Beat at it ($0468 its slot, $0480 its type). */
static void beat_seek(Mm5Machine *m, uint8_t x)
{
    uint8_t y, a;
    R(0x01) = 0xFFu;
    R(0x02) = 0u;
    for (y = 0x17u; y != 7u; --y) {
        if (O(MM5_O_TYPE, y) == 0u || !(O(MM5_O_FLAGS, y) & 0x80u) || (O(MM5_O_FLAGS, y) & 4u) ||
            !(HIT(y) & 0x40u)) {
            continue;
        }
        R(0x00) = dist_to(m, x, y);
        a = vdist_to(m, x, y);
        if (a >= R(0x00)) { a = R(0x00); }              /* (the lesser) */
        if (a >= R(0x01)) { continue; }
        R(0x01) = a;
        R(0x02) = y;
    }
    if (R(0x02) == 0u) { return; }
    y = R(0x02);
    O(MM5_O_VARA, x) = y;
    O(MM5_O_VARB, x) = O(MM5_O_TYPE, y);
    O(MM5_O_VARC, x) = O(MM5_O_XLO, y);
    O(MM5_O_VARE, x) = O(MM5_O_YLO, y);
    mm5_handler(m, x, 0xB75Cu);
    a = mm5_angle_from(m, x, y);
    O(MM5_O_VARD, x) = a;
    mm5_speed_dir(m, x, a, 0x40u);
}

/* $1DB731: his energy out: he flies off ($46). */
static void beat_leave(Mm5Machine *m, uint8_t x)
{
    mm5_slot_delete(m, x);
    O(MM5_O_TYPE, x) = 0x46u;
    O(MM5_O_XSFRAC, x) = 0xC6u;
    O(MM5_O_YSFRAC, x) = 0xC6u;
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_YSPEED, x) = 1u;
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_XLO, x) - R(0xFC)) >= 0x80u ? 9u : 0x0Au;
}

/* $1DB6C8: by Mega Man (over his shoulder, $B82F/$B831), perched there
 * ($B7EE) or flying to it; every $0A frames perched, a target sought. */
static void beat(Mm5Machine *m, uint8_t x)
{
    uint8_t kx, kh, ky, y;
    int c;
    unsigned s;
    if (R(0xBC) == 0x80u) { beat_leave(m, x); return; }
    kx = R(0x0330);
    kh = R(0x0348);
    ky = R(0x0378);
    R(0x0378) = R(0x0378) < 0x18u ? 0u : (uint8_t)(R(0x0378) - 0x18u);
    y = (O(MM5_O_FLAGS, 0u) & 0x20u) ? 1u : 0u;
    s = (unsigned)R(0x0330) + RD(0xB82Fu + y);
    R(0x0330) = (uint8_t)s;
    R(0x0348) = (uint8_t)(R(0x0348) + RD(0xB831u + y) + (s >> 8));
    if (mm5_vdistance_to_player(m, x, &c) >= 4u || mm5_distance_to_player(m, x, &c) >= 4u) {   /* $1DB7EE */
        O(MM5_O_VARA, x) = 0x0Au;
        mm5_speed_dir(m, x, mm5_home_turn(m, x), 0x40u);
    } else {
        O(MM5_O_DIR, x) = 0u;
        O(MM5_O_XLO, x) = R(0x0330);
        O(MM5_O_XHI, x) = R(0x0348);
        O(MM5_O_YLO, x) = R(0x0378);
        if (O(MM5_O_ANIM, x) != 0x9Cu) { mm5_anim_set(m, x, 0x9Cu); }
        O(MM5_O_FLAGS, x) = (uint8_t)((R(0x0528) & 0x20u) | 0x80u);
    }
    R(0x0378) = ky;
    R(0x0348) = kh;
    R(0x0330) = kx;
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARA, x) = 0x0Au;
    beat_seek(m, x);
}

/* $1DB75C: at his target ($ED5D); it gone (or another in its slot), back
 * by Mega Man. */
static void beat_attack(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    mm5_speed_dir(m, x, mm5_home_turn_to(m, x, y), 0x40u);
    y = O(MM5_O_VARA, x);
    if (O(MM5_O_TYPE, y) != O(MM5_O_VARB, x)) {
        mm5_handler(m, x, 0xB6C8u);
        return;
    }
    mm5_move_dir_x(m, x);
    mm5_move_dir_y(m, x);
}

/* ---- Rush: the Coil (type $02, $1DB13F) and the Jet (type $45, $1DB239) ------ */

/* $FEA03: the Y speed up by $40 a frame, to $0F. */
static void ysp_accel(Mm5Machine *m, uint8_t x)
{
    unsigned s = (unsigned)O(MM5_O_YSFRAC, x) + 0x40u;
    O(MM5_O_YSFRAC, x) = (uint8_t)s;
    O(MM5_O_YSPEED, x) = (uint8_t)(O(MM5_O_YSPEED, x) + (s >> 8));
    if (O(MM5_O_YSPEED, x) == 0x0Fu) { O(MM5_O_YSFRAC, x) = 0u; }
}

/* $1DB222: gone up off the screen. */
static void rush_up(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 0u) { return; }
    ysp_accel(m, x);
    mm5_move_up_alt(m, x);
    O(MM5_O_TIMER, x) = O(MM5_O_YHI, x);
    if (O(MM5_O_YHI, x) != 0u) { mm5_slot_delete(m, x); }
}

/* $1DB1F8: warping out. */
static void rush_leave(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 0u;
    O(MM5_O_YSPEED, x) = 8u;
    mm5_handler(m, x, 0xB222u);
    mm5_anim_set(m, x, 0x4Eu);
    R(0xED) = 0x46u;
    O(MM5_O_FRAME, x) = 4u;
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFEu);
    rush_up(m, x);
}

/* $1DB1E7: the Coil sprung: falls, landed, off. */
static void coil_sprung(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x17u;
    if (O(MM5_O_ANIM, x) != 0x9Au) { mm5_anim_set(m, x, 0x9Au); }
    if (!mm5_fall(m, x, &y)) { return; }
    rush_leave(m, x);
}

/* $1DB1A2: the Coil waiting: him landing on it (from $0C above, within 7),
 * sprung (4 units). */
static void coil_wait(Mm5Machine *m, uint8_t x)
{
    int c;
    if (R(0x30) >= 2u) { return; }
    if (mm5_touch(m, x)) { return; }
    if (mm5_distance_to_player(m, x, &c) >= 7u) { return; }
    if (O(MM5_O_YLO, x) < R(0x0378)) { return; }
    if ((uint8_t)(O(MM5_O_YLO, x) - R(0x0378)) < 0x0Cu) { return; }
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 1u);
    O(MM5_O_YSFRAC, x) = 0xA9u;
    O(MM5_O_YSPEED, x) = 5u;
    HIT(x) = 0x11u;
    mm5_handler(m, x, 0xB1E7u);
    use_energy(m, 4u);
}

/* $1DB178: Rush dropping in to the floor; landed, at frame 4 the Coil. */
static void coil_land(Mm5Machine *m, uint8_t x)
{
    ysp_accel(m, x);
    if (!mm5_move_down_probe(m, x, 0x17u)) { O(MM5_O_TIMER, x) = 0u; return; }
    if (O(MM5_O_FRAME, x) != 4u) { return; }
    mm5_anim_set(m, x, 0x99u);
    R(0xED) = 5u;
    mm5_handler(m, x, 0xB1A2u);
    coil_wait(m, x);
}

/* $1DB13F (type $02): dropping in; within $28 below him and clear of the
 * tiles, landing. */
static void coil(Mm5Machine *m, uint8_t x)
{
    ysp_accel(m, x);
    mm5_move_down_alt(m, x);
    if ((R(0x46) | R(0xAF)) == 0u && !(R(0x0378) >= O(MM5_O_YLO, x) && (uint8_t)(R(0x0378) - O(MM5_O_YLO, x)) >= 0x28u)) {
        (void)mm5_tiles_vertical(m, x, 0x1Bu);
        if (!(R(0x10) & 0x10u)) {
            (void)mm5_tiles_vertical(m, x, 0x17u);
            if (!(R(0x10) & 0x10u)) {
                mm5_handler(m, x, 0xB178u);
                coil_land(m, x);
                return;
            }
        }
    }
    O(MM5_O_TIMER, x) = 0u;
}

/* $1DB2C1: the Jet ridden ($04C8): steered by the pad ($B34F-$B35B), a
 * unit every $32 frames; at a wall or out of energy, off. */
static void jet_fly(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    if (--O(MM5_O_VARA, x) == 0u) {
        O(MM5_O_VARA, x) = 0x32u;
        use_energy(m, 1u);
    }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) & 3u);
    if (R(0x04C8) != 0u) {
        R(0x39) = O(MM5_O_DIR, x);
        if ((R(0x16) & 3u) != 0u && (R(0x16) & 3u) != O(MM5_O_DIR, x)) { y = 2u; }
        if (R(0x16) & 0x0Cu) {
            O(MM5_O_DIR, x) = (uint8_t)((R(0x16) & 0x0Cu) | O(MM5_O_DIR, x));
            ++y;
        }
    }
    O(MM5_O_XSFRAC, x) = R(0x3A) = RD(0xB34Fu + y);
    O(MM5_O_XSPEED, x) = R(0x3B) = RD(0xB353u + y);
    O(MM5_O_YSFRAC, x) = RD(0xB357u + y);
    O(MM5_O_YSPEED, x) = RD(0xB35Bu + y);
    if (R(0xBB) == 0x80u || mm5_move_dir_x_probe(m, x, 0x1Cu)) {
        if (R(0x39) != 0u && (R(0x03F0) & 0x80u)) { mm5_hop_y(m, 0u); }
        rush_leave(m, x);
        return;
    }
    (void)mm5_move_dir_y_probe(m, x, 0x17u);
    if (O(MM5_O_YLO, x) > 0xE8u) { O(MM5_O_YLO, x) = 0xE8u; }
    else if (O(MM5_O_YLO, x) <= 0x1Cu) { O(MM5_O_YLO, x) = 0x1Cu; }
}

/* $1DB296: the Jet waiting to be ridden ($04C8: he is on it). */
static void jet_wait(Mm5Machine *m, uint8_t x)
{
    if (R(0x04C8) == 0u) { return; }
    mm5_handler(m, x, 0xB2C1u);
    R(0x0420) = O(MM5_O_DIR, x);
    R(0x00) = (uint8_t)(O(MM5_O_FLAGS, x) & 0x20u);
    R(0x0528) = (uint8_t)((R(0x0528) & 0xDFu) | R(0x00));
    O(MM5_O_VARA, x) = 0x32u;
    jet_fly(m, x);
}

/* $1DB274: landed: at frame 4 the Jet. */
static void jet_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 4u) { return; }
    mm5_anim_set(m, x, 0x98u);
    R(0xED) = 4u;
    mm5_handler(m, x, 0xB296u);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 1u);
    jet_wait(m, x);
}

/* $1DB239 (type $45): dropping in; within $10 below him, clear and above
 * $D0, it stops there. */
static void jet(Mm5Machine *m, uint8_t x)
{
    ysp_accel(m, x);
    mm5_move_down_alt(m, x);
    if ((R(0x46) | R(0xAF)) == 0u && !(R(0x0378) >= O(MM5_O_YLO, x) && (uint8_t)(R(0x0378) - O(MM5_O_YLO, x)) >= 0x10u)) {
        (void)mm5_tiles_vertical(m, x, 0x17u);
        if (!(R(0x10) & 0x10u) && O(MM5_O_YLO, x) < 0xD0u) { mm5_handler(m, x, 0xB274u); }
    }
    O(MM5_O_TIMER, x) = 0u;
}

/* ---- the dispatch ------------------------------------------------------------ */

static const Mm5RoutineAt k_weapons[] = {
    { 0x1Du, 0xB0F7u, screen_shot },
    { 0x1Du, 0xB35Fu, bounce_shot },
    { 0x1Du, 0xB3B4u, rock_shot },
    { 0x1Du, 0xB40Bu, piece_shot },
    { 0x1Du, 0xB44Bu, steered_shot },
    { 0x1Du, 0xB45Eu, steered_go },
    { 0x1Du, 0xB481u, wave_shot },
    { 0x1Du, 0xB4E8u, ride_shot },
    { 0x1Du, 0xB501u, ride_fly_b501 },
    { 0x1Du, 0xB560u, ride_stuck },
    { 0x1Du, 0xB60Eu, shield_shot },
    { 0x1Du, 0xB624u, shield_held },
    { 0x1Du, 0xB66Du, shield_fly },
    { 0x1Du, 0xB679u, spiral_shot },
    { 0x1Du, 0xB6C8u, beat },
    { 0x1Du, 0xB75Cu, beat_attack },
    { 0x1Du, 0xB13Fu, coil },
    { 0x1Du, 0xB178u, coil_land },
    { 0x1Du, 0xB1A2u, coil_wait },
    { 0x1Du, 0xB1E7u, coil_sprung },
    { 0x1Du, 0xB222u, rush_up },
    { 0x1Du, 0xB239u, jet },
    { 0x1Du, 0xB274u, jet_land },
    { 0x1Du, 0xB296u, jet_wait },
    { 0x1Du, 0xB2C1u, jet_fly },
};

int mm5_weapons_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    return mm5_routine_find(k_weapons, sizeof k_weapons / sizeof k_weapons[0], m, x, bank, h);
}
