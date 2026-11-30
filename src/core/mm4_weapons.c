/* mm4_weapons.c -- Mega Man 4's weapons and support items, transcribed
 * (docs/MM456_PORT_PLAN.md, P5).  See mm4_weapons.h.
 *
 * $A0, the weapon: 0 the Mega Buster, 1-3 Rush (Coil, Jet, Marine), 4
 * Rain Flush, 5 the Wire, 6 the Balloon, 7 Dive Missile, 8 Ring
 * Boomerang, 9 Drill Bomb, $0A Dust Crusher, $0B Pharaoh Shot, $0C Flash
 * Stopper, $0D Skull Barrier; its energy is $B0,$A0 (bit 7: owned).
 * B fires by the table $3C91EB (bank $3C, with Mega Man); the shots are
 * object types 4-$0F (bank $3A). */
#include "core/mm4_weapons.h"

#include "core/mm4_enemies.h"
#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_YSUB    0x0360u
#define O_Y       0x0378u
#define O_YHI     0x0390u
#define O_VXSUB   0x03A8u
#define O_VX      0x03C0u
#define O_VYSUB   0x03D8u
#define O_VY      0x03F0u
#define O_BOX     0x0408u
#define O_DIR     0x0420u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
#define O_V7      0x0510u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u
#define O_FLASH   0x05B8u

#define P_B       0x40u

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* Held left/right: Mega Man turned that way ($31, the sprite's facing). */
static void turn_by_pad(Mm4Machine *m)
{
    uint8_t a = (uint8_t)(R(0x16) & 3u);
    if (a == 0u) { return; }
    R(O_DIR) = a;
    R(0x31) = a;
    mm4_face_dir(m, 0u);
}

/* The shooting pose: $32 frames, $33 the animation's offset. */
static void shoot_pose(Mm4Machine *m, uint8_t add)
{
    R(0x32) = 0x10u;
    R(0x33) = add;
    mm4_anim_set(m, 0u, (uint8_t)(add + R(O_ANIM)));
}

/* ---- firing (bank $3C) -------------------------------------------------------------------------- */

/* $8DD5 (Rush): B, and he is not out: Rush (type 4, slot 4) from the top
 * above Mega Man's front; out already, the buster. */
static void fire_rush(Mm4Machine *m)
{
    uint8_t y = 4u;
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u) { return; }
    if (R(0x0304) != 0u) { mm4_buster(m); return; }
    R(O_DIR) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
    if (!(R(0x14) & P_B)) { mm4_buster(m); return; }
    turn_by_pad(m);
    R(0x0424) = R(O_DIR);
    R(0x10) = (uint8_t)((R(O_DIR) & 1u) + 0x2Bu);
    mm4_spawn_offset(m, 0u, y, 0x13u);
    R(O_FLAGS + y) &= 0xBFu;
    R(0x037C) = 0u;
    R(0x0394) = 0u;
    R(0x03DC) = 0u;
    R(0x03F4) = 0u;
    R(0x0304) = 4u;
}

/* $8E3B (Rain Flush): B, no rain falling and none out: the cloud (type 5,
 * slot 1) up from Mega Man. */
static void fire_rain(Mm4Machine *m)
{
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u || R(0x013A) != 0u) { return; }
    if (!(R(0x14) & P_B) || R(0x013A) != 0u || R(0x0301) != 0u) { return; }
    mm4_sfx_x(m, 0x21u, 0u);
    turn_by_pad(m);
    R(0x10) = 2u;
    mm4_spawn_offset(m, 0u, 1u, 0x36u);
    R(0x0301) = 5u;
    R(0x03D9) = 0u;
    R(0x03F1) = 2u;
    R(0x0409) = 0u;
    shoot_pose(m, 2u);
    mm4_weapon_use(m);
}

/* $8E9D (the Wire): Up and B, standing still: the hook (type $0B, slot 4)
 * up; Mega Man hangs (state 5). */
static void fire_wire(Mm4Machine *m)
{
    uint8_t y = 4u;
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u || R(0x0304) != 0u) { return; }
    if (!(R(0x14) & P_B) || !(R(0x16) & 0x08u) || R(O_ANIM) != 1u) { return; }
    turn_by_pad(m);
    mm4_anim_set(m, 0u, 0x39u);
    R(0x30) = 5u;
    R(0x10) = 0x3Fu;
    if (R(O_FLAGS) & 0x40u) { R(0x10) = 0x40u; }
    mm4_spawn_offset(m, 0u, y, 0x3Cu);
    R(0x052C) &= 0xBFu;
    R(0x0304) = 0x0Bu;
    R(0x03DC) = 0u;
    R(0x03F4) = 4u;
    R(0x0424) = 8u;
    R(0x046C) = (uint8_t)(R(0x037C) + 2u);
    R(0x040C) = 0u;
    mm4_weapon_use(m);
}

/* $8F17 (the Balloon): B, the pose over: a balloon (type 6, the first free
 * of slots 3-1) rising slowly, $C8 frames. */
static void fire_balloon(Mm4Machine *m)
{
    uint8_t y;
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u) { return; }
    if (!(R(0x14) & P_B) || R(0x32) != 0u) { return; }
    for (y = 3u; R(O_TYPE + y) != 0u; ) {
        if (--y == 0u) { return; }
    }
    mm4_sfx_x(m, 0x21u, 0u);
    turn_by_pad(m);
    R(0x10) = 0x2Bu;
    if (R(O_FLAGS) & 0x40u) { ++R(0x10); }
    mm4_spawn_offset(m, 0u, y, 0x3Eu);
    R(O_FLAGS + y) |= 1u;
    R(O_BOX + y) = 0x0Du;
    R(O_TYPE + y) = 6u;
    R(O_VYSUB + y) = 0x33u;
    R(O_VY + y) = 0u;
    R(O_DIR + y) = 8u;
    R(O_V0 + y) = 0xC8u;
    R(O_V1 + y) = 0u;
    shoot_pose(m, 2u);
    mm4_weapon_use(m);
}

/* $8F98 (Dive Missile, Ring Boomerang, Drill Bomb, Dust Crusher): B, slot
 * 1 free: the shot (type = the weapon) by the tables $9200-$9220. */
static void fire_shot(Mm4Machine *m)
{
    uint8_t w = R(0xA0);
    if ((R(0x00B0u + w) & 0x7Fu) == 0u || R(0x0301) != 0u) { return; }
    if (!(R(0x14) & P_B) || R(0x33) != 0u) { return; }
    turn_by_pad(m);
    R(0x0421) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
    R(0x10) = (uint8_t)(R(0x0421) & 1u);
    mm4_spawn_offset(m, 0u, 1u, RD(0x9200u + w));
    R(0x0301) = w;
    R(0x03A9) = RD(0x9204u + w);
    R(0x03C1) = RD(0x9208u + w);
    R(0x0469) = RD(0x920Cu + w);
    R(0x0409) = RD(0x921Cu + w);
    mm4_sfx_x(m, RD(0x9220u + w), 0u);
    mm4_weapon_use(m);
    R(0x0481) = (uint8_t)((R(0x0421) << 2) | 4u);
    R(0x0499) = 0x58u;
    R(0x04B1) = 2u;
    R(0x03D9) = 0u;
    R(0x03F1) = 0u;
    R(0x0409) = 0u;
    shoot_pose(m, 1u);
    if (R(0xA0) == 8u) { R(0x0529) |= 8u; }
}

/* $90C2: a Pharaoh Shot (type $0C, animation $11), up or down with the
 * pad ($9217-$9220), from slot y; charged ($49), a second unit used. */
static void pharaoh_shot(Mm4Machine *m, uint8_t y)
{
    uint8_t i, s;
    R(0x04C8) = 0u;
    turn_by_pad(m);
    R(0x32) = 0x10u;
    if (R(0x33) == 0u) {
        R(0x33) = 2u;
        mm4_anim_set(m, 0u, (uint8_t)(2u + R(O_ANIM)));
    }
    R(O_DIR + y) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
    R(0x10) = (uint8_t)(R(O_DIR + y) & 1u);
    mm4_spawn_offset(m, 0u, y, R(0x11));
    R(O_TYPE + y) = 0x0Cu;
    R(O_DIR + y) = (uint8_t)((R(0x16) & 0x0Cu) | R(O_DIR + y));
    i = (uint8_t)(R(O_DIR + y) >> 2);
    R(O_VXSUB + y) = RD(0x9217u + i);
    R(O_VX + y) = RD(0x921Au + i);
    R(O_VYSUB + y) = RD(0x921Du + i);
    R(O_VY + y) = RD(0x9220u + i);
    R(O_BOX + y) = 4u;
    mm4_weapon_use(m);
    s = 0x1Bu;
    if (R(O_ANIM + y) == 0x49u) {
        mm4_weapon_use(m);
        s = 0x3Eu;
    }
    mm4_sfx_x(m, s, s);
}

/* $9045 (Pharaoh Shot): B pressed, a shot; held, the charge over his head
 * (type $0D, $04C8 its slot; frame $0E: charged, $49); let go, the shot
 * (charged or not by its frame). */
static void fire_pharaoh(Mm4Machine *m)
{
    uint8_t y;
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u) { return; }
    if (R(0x14) & P_B) {                               /* $90AF */
        if (R(0x33) != 0u) { return; }
        R(0x11) = 0x47u;
        for (y = 3u; R(O_TYPE + y) != 0u; ) {
            if (--y == 0u) { return; }
        }
        pharaoh_shot(m, y);
        return;
    }
    if (R(0x16) & P_B) {                               /* held */
        y = R(0x04C8);
        if (y != 0u) {
            if (R(O_FRAME + y) != 0x0Eu) { return; }
            R(O_ANIM + y) = 0x49u;                     /* $F490 */
            R(O_FRAME + y) = 0u;
            R(O_TIMER + y) = 0u;
            return;
        }
        for (y = 3u; R(O_TYPE + y) != 0u; ) {
            if (--y == 0u) { return; }
        }
        R(0x04C8) = y;
        R(0x10) = 0x41u;
        mm4_spawn_offset(m, 0u, y, 0x4Fu);
        R(O_TYPE + y) = 0x0Du;
        R(O_BOX + y) = 5u;
        R(O_V0 + y) = 0u;
        return;
    }
    y = R(0x04C8);                                     /* $9092: let go */
    if (y == 0u) { return; }
    mm4_slot_clear(m, y);
    R(0x11) = 0x49u;
    if (R(O_ANIM + y) != 0x49u) {
        if (R(O_FRAME + y) < 0x0Bu) { return; }
        --R(0x11);
    }
    pharaoh_shot(m, y);
}

/* $914E (Flash Stopper): B: time stopped ($013C/$013D: $12C frames), the
 * screen flashing ($04E0: $12 frames of palette $0610); while it lasts, B
 * fires the buster. */
static void fire_flash(Mm4Machine *m)
{
    if ((R(0x013C) | R(0x013D)) == 0u) {
        if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u) { return; }
        if (!(R(0x14) & P_B)) { return; }
        mm4_weapon_use(m);
        mm4_sfx_x(m, 0x17u, 0u);
        R(0x013C) = 0x2Cu;
        R(0x013D) = 1u;
        R(0x04E0) = 0x12u;
    } else {
        unsigned s;
        if (R(0x14) & P_B) {
            turn_by_pad(m);
            mm4_buster(m);
        }
        s = (unsigned)R(0x013C) - 1u;                  /* $9195 */
        R(0x013C) = (uint8_t)s;
        R(0x013D) = (uint8_t)(R(0x013D) - ((s >> 8) & 1u));
    }
    {                                                  /* $91A6 */
        uint8_t a = R(0x04E0);
        if (a == 0u) { return; }
        --R(0x04E0);
        R(0x0610) = (a & 2u) ? 0x30u : R(0x0630);
        R(0x18) = 0xFFu;
    }
}

/* $91C2 (Skull Barrier): B, slot 1 free: the barrier (type $0F). */
static void fire_skull(Mm4Machine *m)
{
    if ((R(0x00B0u + R(0xA0)) & 0x7Fu) == 0u) { return; }
    if (!(R(0x14) & P_B) || R(0x0301) != 0u) { return; }
    mm4_spawn_at(m, 0u, 1u, 0x50u);
    R(0x0301) = 0x0Fu;
    R(0x0409) = 6u;
    mm4_weapon_use(m);
}

void mm4_weapon_fire(Mm4Machine *m)
{
    switch (R(0xA0)) {
    case 1u: case 2u: case 3u: fire_rush(m); return;
    case 4u: fire_rain(m); return;
    case 5u: fire_wire(m); return;
    case 6u: fire_balloon(m); return;
    case 7u: case 8u: case 9u: case 0x0Au: fire_shot(m); return;
    case 0x0Bu: fire_pharaoh(m); return;
    case 0x0Cu: fire_flash(m); return;
    case 0x0Du: fire_skull(m); return;
    default:
        mm4_fault(m, 0x3C0000u | (uint32_t)(RD(0x91EBu + R(0xA0)) | (RD(0x91F9u + R(0xA0)) << 8)));
        return;
    }
}

/* ---- the shots (bank $3A) ------------------------------------------------------------------------- */

void mm4_shot_blocks(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (R(0xF0) != 4u || R(0x0140) != 0u) { return; }
    mm4_probe_row(m, x, 2u);
    if (R(0x45) != 0x90u) { return; }
    a = (uint8_t)(R(O_X + x) - R(0xFC));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: a wing shot is off the window */
        long rel = ((long)R(O_XHI + x) * 256L + R(O_X + x)) - ((long)R(0xF9) * 256L + R(0xFC));
        if (rel < 0L || rel > 0xFFL) { return; }
    }
    if (a >= 0xF0u || a < 0x18u) { return; }
    R(0x0140) = R(O_XHI + x);
    R(0x0141) = R(0x29);
    R(0x0142) = R(0x03);
    if (!mm4_free_slot_y(m, &y)) {
        mm4_spawn_at(m, x, y, 0x62u);
        R(O_TYPE + y) = 0x80u;
        R(O_BOX + y) = 0u;
        R(O_X + y) = (uint8_t)((R(O_X + y) & 0xF0u) | 8u);
        R(O_Y + y) = (uint8_t)((R(O_Y + y) & 0xF0u) | 8u);
    }
    if (R(O_TYPE + x) == 8u || R(O_ANIM + x) == 0x20u || R(O_ANIM + x) == 0x23u) { return; }
    mm4_slot_gone(m, x);
}

/* ---- type 4: Rush ($3A88DE) -------------------------------------------------------------------------- */

/* $8973: he leaves (animation $32, up, $8A5D). */
static void rush_leave(Mm4Machine *m, uint8_t x)
{
    mm4_anim_set(m, x, 0x32u);
    set_routine(m, x, 0x8A5Du);
    R(O_BOX + x) = 0u;
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
    R(O_FLAGS + x) &= 0xFCu;
}

/* $8940: landed: his arrival's animation ($8996). */
static void rush_landed(Mm4Machine *m, uint8_t x)
{
    set_routine(m, x, 0x8996u);
}

/* $88F3 (the Coil): down through the air (no terrain while inside it or
 * $20 over Mega Man), then to the ground. */
static void rush_coil_in(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    mm4_probe_row(m, x, 0x15u);
    if ((R(0x10) & 0x10u) || (uint8_t)(R(0x0378) - 0x20u) >= R(O_Y + x)) {
        (void)mm4_move_y_free(m, x);
        return;
    }
    if (mm4_move_vertical(m, x, 0u)) { rush_landed(m, x); }
}

/* $891A (the Jet) / $894B (the Marine): down to Mega Man's height; in the
 * clear (the Jet: not in water -- there he leaves; the Marine: only in
 * water) he stops. */
static void rush_air_in(Mm4Machine *m, uint8_t x, int marine)
{
    uint8_t a;
    R(O_TIMER + x) = 0u;
    (void)mm4_move_y_free(m, x);
    if (R(0x0378) >= R(O_Y + x)) {
        a = (uint8_t)(R(0x0378) - R(O_Y + x));
        if (a >= 0x0Cu) { return; }
    }
    mm4_probe_row(m, x, 0x15u);
    if (R(0x10) & 0x10u) { return; }
    if (marine) {
        if (R(0x41) != 0x60u) { return; }
        rush_landed(m, x);
        return;
    }
    if (R(0x41) == 0x60u) { rush_leave(m, x); return; }
    rush_landed(m, x);
}

/* $88DE: by the weapon ($8B25/$8B28): the Coil, the Jet, the Marine. */
static void rush(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(0xA0);
    R(O_RLO + x) = RD(0x8B25u + y);
    R(O_RHI + x) = RD(0x8B28u + y);
    switch ((uint16_t)(R(O_RLO + x) | (R(O_RHI + x) << 8))) {
    case 0x88F3u: rush_coil_in(m, x); return;
    case 0x891Au: rush_air_in(m, x, 0); return;
    case 0x894Bu: rush_air_in(m, x, 1); return;
    default: mm4_fault(m, 0x3A0000u | (uint32_t)(R(O_RLO + x) | (R(O_RHI + x) << 8))); return;
    }
}

/* $8996: at the arrival's frame 4 he is himself ($8B1C-$8B22: animation,
 * box, flags), facing as Mega Man, $12C frames ($89E3). */
static void rush_appear(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    if (R(O_FRAME + x) != 4u) { return; }
    y = R(0xA0);
    mm4_anim_set(m, x, RD(0x8B1Cu + y));
    R(O_BOX + x) = RD(0x8B1Fu + y);
    R(O_FLAGS + x) |= RD(0x8B22u + y);
    set_routine(m, x, 0x89E3u);
    R(O_V0 + x) = 0x2Cu;
    R(O_V1 + x) = 1u;
    R(O_DIR + x) = 1u;
    a = (uint8_t)(R(O_FLAGS) & 0x40u);
    if (a == 0u) { ++R(O_DIR + x); }
    R(O_FLAGS + x) |= a;
    R(O_TIMER + x) = 0u;
}

/* $89E3: waiting to be used (the time up: he leaves): stood on (the Coil:
 * Mega Man bounces 6.EE, a unit used; the Jet and the Marine: ridden). */
static void rush_wait(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(0xA0);
    unsigned s = (unsigned)R(O_V0 + x) - 1u;
    int c;
    R(O_V0 + x) = (uint8_t)s;
    R(O_V1 + x) = (uint8_t)(R(O_V1 + x) - ((s >> 8) & 1u));
    if ((R(O_V1 + x) | R(O_V0 + x)) == 0u) { rush_leave(m, x); return; }
    R(O_TIMER + x) = 0u;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    if (c) { return; }
    y = R(0xA0);
    if (y != 3u && (R(O_FRAME + x) | R(0x30)) != 0u) { return; }
    if (RD(0x8B2Eu + y) != 0u) {
        R(O_RHI + x) = RD(0x8B2Eu + y);
        R(O_RLO + x) = RD(0x8B2Bu + y);
        R(O_V3 + x) = 0x3Cu;
        return;
    }
    R(O_V1 + x) = 0u;                                  /* $8A37: the Coil */
    R(O_V0 + x) = 0x1Eu;
    ++R(O_FRAME + x);
    R(0x03D8) = 0xEEu;
    R(0x03F0) = 6u;
    ++R(0x0498);
    mm4_weapon_use(m);
    R(O_FLAGS + x) &= 0xFEu;
}

/* $8A5D: leaving: at frame 4 up, faster, off the top. */
static void rush_away(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    if (R(O_FRAME + x) != 4u) { return; }
    R(O_TIMER + x) = 0u;
    s = (unsigned)R(O_VYSUB + x) + 0x40u;
    R(O_VYSUB + x) = (uint8_t)s;
    R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* $8A86: the Jet: steered by the pads (faster ahead, $8B32-$8B3E), up and
 * down only with Mega Man on (kept between $1C and $E8); a wall: he
 * leaves; a unit every 60 frames. */
static void rush_jet(Mm4Machine *m, uint8_t x)
{
    uint8_t y = 0u, a;
    int c;
    R(O_DIR + x) &= 3u;
    a = (uint8_t)(R(0x16) & 3u);
    if (a != 0u && a != R(O_DIR + x)) { y = 2u; }
    if (R(0x16) & 0x0Cu) {
        R(O_DIR + x) |= (uint8_t)(R(0x16) & 0x0Cu);
        ++y;
    }
    R(O_VXSUB + x) = RD(0x8B32u + y);
    R(O_VX + x) = RD(0x8B36u + y);
    R(O_VYSUB + x) = RD(0x8B3Au + y);
    R(O_VY + x) = RD(0x8B3Eu + y);
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    R(0x0F) = (uint8_t)((R(0x0F) >> 1) | (c ? 0x80u : 0u));
    if (!(R(0x0F) & 0x80u) && (R(O_DIR + x) & 0x0Cu)) {
        int go = 0;
        if (R(O_DIR + x) & 8u) {
            if (R(O_Y + x) >= 0x1Cu && R(O_Y + x) >= R(0x0378) &&
                (uint8_t)(R(O_Y + x) - R(0x0378)) >= 0x0Eu) { go = 1; }
        } else if (R(O_Y + x) < 0xE8u) {
            go = 1;
        }
        if (go) { (void)mm4_move_dir_y(m, x, 0x18u); }
    }
    if (mm4_move_dir_x(m, x, 0x24u)) { rush_leave(m, x); return; }
    if (--R(O_V3 + x) == 0u) {
        mm4_weapon_use(m);
        if ((R(0xB2) & 0x7Fu) == 0u) { rush_leave(m, x); return; }
        R(O_V3 + x) = 0x3Cu;
    }
    if (!(R(0x0F) & 0x80u)) { mm4_carry_player(m, x); }
}

/* $8B42: the Marine: Mega Man boards (state 4, animation $27, at Rush's
 * place; his CHR stream $16), Rush hidden ($8B95). */
static void rush_marine(Mm4Machine *m, uint8_t x)
{
    if (R(0x30) >= 2u) { return; }
    if (mm4_player_touch(m, x)) { return; }
    R(0x30) = 4u;
    R(0x0510) = 0x3Cu;
    R(0x32) = 0u;
    R(0x33) = 0u;
    R(O_ANIM) = 0x27u;                                 /* $F490 with Y = 0 */
    R(O_FRAME) = 0u;
    R(O_TIMER) = 0u;
    R(0x0378) = R(O_Y + x);
    R(0x0390) = R(O_YHI + x);
    R(0x0330) = R(O_X + x);
    R(0x27) = R(O_X + x);
    R(0x0348) = R(O_XHI + x);
    R(0x28) = R(O_XHI + x);
    R(O_FLAGS + x) |= 4u;
    set_routine(m, x, 0x8B95u);
    mm4_chr_stream_begin(m, 0x16u);
}

/* $8B95: the stream's steps ($FD05); Mega Man off (animation $29): gone. */
static void rush_marine_on(Mm4Machine *m, uint8_t x)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    mm4_chr_stream_step(m);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
    if (R(O_ANIM) == 0x29u) { mm4_slot_gone(m, x); }
}

/* ---- type 5: the Rain Flush's cloud ($3A8BA3) ------------------------------------------------------- */

/* Up off the screen (animation $36, at its frame 6 $37 and 8 px a frame),
 * hidden 11 frames, then the rain ($013A: 60 frames, $0145 its slot). */
static void rain(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x36u) {
        if (R(O_FRAME + x) == 5u) { return; }
        if (R(O_FRAME + x) == 6u) {
            mm4_anim_set(m, x, 0x37u);
            R(O_VY + x) = 8u;
        }
    }
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) == 0u) { return; }
    if (!(R(O_FLAGS + x) & 4u)) {
        R(O_YHI + x) = 0u;
        R(O_FLAGS + x) |= 4u;
        R(O_V0 + x) = 0x0Bu;
    }
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_slot_gone(m, x);
    if (R(0x013A) != 0u) { return; }
    R(0x013B) = 0u;
    R(0x013A) = 0x3Cu;
    R(0x0145) = x;
}

/* ---- type 6: the Balloon ($3A8BFB) ------------------------------------------------------------------ */

/* $8C02: popped (type 1, animation $35). */
static void balloon_pop(Mm4Machine *m, uint8_t x)
{
    mm4_slot_gone(m, x);
    R(O_TYPE + x) = 1u;
    mm4_anim_set(m, x, 0x35u);
}

/* Rising (probe $0C: a ceiling pops it), flashing its last 40 frames;
 * stood on ($3F: it sinks under him, 8 frames), then up again ($3E). */
static void balloon(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_move_dir_y(m, x, 0x0Cu)) { balloon_pop(m, x); return; }
    if (R(O_V1 + x) != 0u && --R(O_V1 + x) == 0u) {
        R(O_DIR + x) = 8u;
        R(O_VYSUB + x) = 0x33u;
        R(O_VY + x) = 0u;
    }
    if (R(O_V0 + x) < 0x28u) { R(O_FLASH + x) = R(O_V0 + x); }
    if (--R(O_V0 + x) == 0u) { balloon_pop(m, x); return; }
    if (R(O_ANIM + x) == 0x3Fu) {
        uint8_t box = R(O_BOX + x);
        R(O_BOX + x) = 0x0Du;
        c = mm4_player_touch(m, x);
        R(O_BOX + x) = box;
        if (!c) { return; }
        mm4_anim_set(m, x, 0x3Eu);
        R(O_BOX + x) = 0x0Du;
        R(O_VYSUB + x) = 0x33u;
        R(O_VY + x) = 0u;
        return;
    }
    if (mm4_player_touch(m, x)) { return; }            /* $8C65 */
    if (R(O_Y + x) < R(0x0378)) { return; }
    if ((uint8_t)(R(O_Y + x) - R(0x0378)) < 0x17u) { return; }
    if (!(R(0x03F0) & 0x80u)) { return; }
    R(0x0378) = (uint8_t)(R(0x0378) + 3u);
    R(O_V1 + x) = 8u;
    R(O_VYSUB + x) = 0x80u;
    R(O_VY + x) = 0u;
    R(O_DIR + x) = 4u;
    R(O_BOX + x) = 0x1Eu;
    mm4_anim_set(m, x, 0x3Fu);
}

/* ---- type 7: Dive Missile ($3A8CA4) ---------------------------------------------------------------- */

/* $8D7C: moving; blocks broken; off the screen: gone. */
static void shot_move(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    mm4_shot_blocks(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* For $58 frames, every other frame a turn toward the nearest enemy it
 * can hurt (by X; the weapon's table $B700), its animation $8D8E, speed
 * set 8 ($FD17). */
static void dive_missile(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_V2 + x) | R(O_V3 + x)) == 0u) { shot_move(m, x); return; }
    {
        unsigned s = (unsigned)R(O_V2 + x) - 1u;
        R(O_V2 + x) = (uint8_t)s;
        R(O_V3 + x) = (uint8_t)(R(O_V3 + x) - ((s >> 8) & 1u));
    }
    if (--R(O_V0 + x) != 0u) { shot_move(m, x); return; }
    R(0xF6) = (uint8_t)(R(0xA0) | 0x20u);
    mm4_bankswitch(m);
    R(O_V0 + x) = 2u;
    R(0x00) = 0u;
    R(0x01) = 0xFFu;
    R(0x02) = x;
    for (y = 0x17u; y != 7u; --y) {
        uint8_t t = R(O_TYPE + y), a;
        unsigned lo, hi;
        if (t == 0u || !(R(O_FLAGS + y) & 0x80u) || !(R(O_BOX + y) & 0x40u) || RD(0xB700u + t) == 0u) { continue; }
        lo = (unsigned)R(O_X + y) - R(O_X + x);
        hi = (unsigned)R(O_XHI + y) - R(O_XHI + x) - ((lo >> 8) & 1u);
        a = (uint8_t)lo;
        if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
        a = mm4_wide_cap(m, lo, hi, a);                /* WIDE SPAWN */
        if (a < R(0x01)) {
            R(0x01) = a;
            R(0x00) = y;
        }
    }
    x = R(0x02);
    y = R(0x00);
    if (y != 0u) {
        uint8_t a = mm4_aim_slot(m, x, y);
        if (a != R(O_V1 + x)) {
            R(0x01) = a;
            if ((R(O_V1 + x) & 3u) != 0u) {
                R(O_V1 + x) = (uint8_t)(R(O_V1 + x) + R(O_V4 + x));
            } else {
                a = (uint8_t)((((R(O_V1 + x) + 8u) & 0x0Fu) - R(0x01)) & 0x0Fu);
                if (a != 8u) {
                    if (a >= 8u) {
                        R(O_V4 + x) = 0xFFu;
                        --R(O_V1 + x);
                    } else {
                        R(O_V4 + x) = 1u;
                        ++R(O_V1 + x);
                    }
                }
            }
            R(O_V1 + x) &= 0x0Fu;                      /* $8D63 */
            y = R(O_V1 + x);
            if (RD(0x8D8Eu + y) != R(O_ANIM + x)) { mm4_anim_set(m, x, RD(0x8D8Eu + y)); }
            mm4_way_speed(m, x, y, 8u);
        }
    }
    shot_move(m, x);
}

/* ---- type 8: Ring Boomerang ($3A8D9E) -------------------------------------------------------------- */

/* $8DAC: 8 frames, then the turn ($8DBC). */
static void ring_soon(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 8u;
    set_routine(m, x, 0x8DBCu);
}

/* $8E17: moving; home to Mega Man: gone. */
static void ring_move(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    mm4_shot_blocks(m, x);
    if (--R(O_V0 + x) == 0u) { ring_soon(m, x); }
    if (mm4_player_touch(m, x)) { return; }
    mm4_slot_gone(m, x);
}

static void ring_out(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    mm4_shot_blocks(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    ring_soon(m, x);
}

/* $8DD7: homing at Mega Man, its way kept on a side it already goes. */
static void ring_home(Mm4Machine *m, uint8_t x)
{
    R(0x00) = mm4_aim_player(m, x);
    R(0x01) = (uint8_t)(R(O_V1 + x) & 3u);
    R(0x02) = (uint8_t)(R(O_V1 + x) & 0x0Cu);
    if (R(0x01) != 0u && (R(0x00) & 3u) != 0u) {
        if ((R(0x00) & 3u) != R(0x01)) { ring_move(m, x); return; }
        R(O_V1 + x) = (uint8_t)((R(0x00) & 3u) | R(0x02));
    }
    if (R(0x02) != 0u && (R(0x00) & 0x0Cu) != 0u) {
        if ((R(0x00) & 0x0Cu) != R(0x02)) { ring_move(m, x); return; }
        R(O_V1 + x) = (uint8_t)((R(0x00) & 0x0Cu) | R(0x01));
    }
    mm4_way_speed(m, x, R(0x00), 0x10u);
    ring_move(m, x);
}

/* $8DBC: the turn: at Mega Man, $16 frames ($8DD7 after). */
static void ring_turn(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V0 + x) != 0u) { return; }
    set_routine(m, x, 0x8DD7u);
    R(0x00) = mm4_aim_player(m, x);
    R(O_V0 + x) = 0x16u;
    mm4_way_speed(m, x, R(0x00), 0x10u);
    ring_move(m, x);
}

/* ---- type 9: Drill Bomb ($3A8E31) ------------------------------------------------------------------ */

/* Across (probe $0E; through breakable walls, $41 = $90), after its fuse
 * B bursts it (type $3B); a wall bursts it. */
static void drill_bomb(Mm4Machine *m, uint8_t x)
{
    int c = mm4_move_dir_x(m, x, 0x0Eu);
    R(0x0F) = (uint8_t)((R(0x0F) >> 1) | (c ? 0x80u : 0u));
    mm4_shot_blocks(m, x);
    if (!(R(0x0F) & 0x80u) || R(0x41) == 0x90u) {
        if (R(O_V0 + x) != 0u) {
            --R(O_V0 + x);
            return;
        }
        if (!(R(0x14) & P_B)) { return; }
    }
    mm4_slot_gone(m, x);                               /* $8E54 */
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x3Bu;
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    R(O_BOX + x) = 3u;
}

/* ---- type $0A: Dust Crusher ($3A8E6F) -------------------------------------------------------------- */

/* Across; hit (its animation $4A running, set off by the hit), at frame 4
 * it breaks in four (slots 4-1, $8ECB/$8ECF). */
static void dust_crusher(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x4Au && R(O_FRAME + x) != 0u) {
        uint8_t y;
        if (R(O_FRAME + x) != 4u) { return; }
        for (y = 4u; y != 0u; --y) {
            mm4_slot_clear(m, y);
            mm4_spawn_at(m, x, y, RD(0x8ECBu + y));
            R(O_TYPE + y) = 0x0Au;
            R(O_DIR + y) = RD(0x8ECFu + y);
            R(O_VXSUB + y) = 0x3Eu;
            R(O_VYSUB + y) = 0x3Eu;
            R(O_VX + y) = 4u;
            R(O_VY + y) = 4u;
            R(O_BOX + y) = 0u;
        }
    }
    R(O_TIMER + x) = 0u;                               /* $8EAD */
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    mm4_shot_blocks(m, x);
    R(O_FLAGS + x) &= 0xBFu;
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* ---- type $0B: the Wire ($3A8ED4) ------------------------------------------------------------------ */

/* Up (probe $23; caught: animation $3D) off the top, then down; its line
 * ($046C) to Mega Man; back down to him: he stands (state 0), gone. */
static void wire(Mm4Machine *m, uint8_t x)
{
    if (R(0x30) != 5u) { mm4_slot_gone(m, x); return; }
    R(0x046C) = (uint8_t)(R(0x0378) - 0x0Eu);
    if (mm4_move_dir_y(m, x, 0x23u)) {
        mm4_anim_set(m, x, 0x3Du);
        return;
    }
    if ((R(0x92) & 7u) == 0u) { mm4_sfx_x(m, 0x32u, x); }
    if (R(O_DIR + x) & 8u) {
        if (R(O_YHI + x) == 0u) { return; }
        R(O_Y + x) = 0u;
        R(O_YHI + x) = 0u;
        R(O_DIR + x) = 4u;
        return;
    }
    if (R(O_Y + x) < R(O_V0 + x)) { return; }
    R(0x30) = 0u;
    mm4_slot_gone(m, x);
}

/* ---- types $0C/$0D: Pharaoh Shot ($3A8F25, $3A8F40) ------------------------------------------------ */

static void pharaoh_fly(Mm4Machine *m, uint8_t x)
{
    R(O_BOX + x) = RD(0x8F9Cu + R(O_ANIM + x));
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    mm4_shot_blocks(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* Carry: slot x's $0480/$0498 against the 16-bit $00/$01 place (its SBC's). */
static int sub16(Mm4Machine *m, uint8_t x, uint8_t lo, uint8_t hi, int *zero)
{
    unsigned l = (unsigned)R(O_V1 + x) - lo;
    unsigned h = (unsigned)R(O_V2 + x) - hi - ((l >> 8) & 1u);
    R(0x00) = (uint8_t)l;
    *zero = ((uint8_t)h | R(0x00)) == 0u;
    return h <= 0xFFu;
}

/* The charge over his head ($1C higher): it trails him, catching up at his
 * walking speed ($37/$38) toward where he last was. */
static void pharaoh_charge(Mm4Machine *m, uint8_t x)
{
    int c, z;
    unsigned s;
    if (R(O_FRAME + x) == 0x0Eu) { mm4_anim_set(m, x, 0x49u); }
    s = (unsigned)R(0x0378) - 0x1Cu;
    R(O_Y + x) = (uint8_t)s;
    R(O_YHI + x) = (uint8_t)(R(0x0390) - ((s >> 8) & 1u));
    if (R(O_V0 + x) == 0u) {
        R(O_V0 + x) = 0u;
        if (mm4_dist_x(m, x, &c) < 8u) { return; }
        mm4_face_player(m, x);
        R(O_V1 + x) = R(0x0330);
        R(O_V2 + x) = R(0x0348);
        ++R(O_V0 + x);
        return;
    }
    c = sub16(m, x, R(0x0330), R(0x0348), &z);        /* $8F81 */
    if (!z) {
        if ((R(O_DIR + x) & 1u) ? !c : c) {
            R(O_V1 + x) = R(0x0330);
            R(O_V2 + x) = R(0x0348);
        }
    }
    R(O_VXSUB + x) = R(0x37);                          /* $8FAD */
    R(O_VX + x) = R(0x38);
    mm4_move_dir_x_free(m, x);
    mm4_shot_blocks(m, x);
    c = sub16(m, x, R(O_X + x), R(O_XHI + x), &z);
    if (!z) {
        if ((R(O_DIR + x) & 1u) ? c : !c) { return; }
    }
    R(O_V0 + x) = 0u;
}

int mm4_routine_weapons(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3A88DEu: rush(m, x); return 1;
    case 0x3A88F3u: rush_coil_in(m, x); return 1;
    case 0x3A891Au: rush_air_in(m, x, 0); return 1;
    case 0x3A894Bu: rush_air_in(m, x, 1); return 1;
    case 0x3A8996u: rush_appear(m, x); return 1;
    case 0x3A89E3u: rush_wait(m, x); return 1;
    case 0x3A8A5Du: rush_away(m, x); return 1;
    case 0x3A8A86u: rush_jet(m, x); return 1;
    case 0x3A8B42u: rush_marine(m, x); return 1;
    case 0x3A8B95u: rush_marine_on(m, x); return 1;
    case 0x3A8BA3u: rain(m, x); return 1;
    case 0x3A8BFBu: balloon(m, x); return 1;
    case 0x3A8CA4u: dive_missile(m, x); return 1;
    case 0x3A8D9Eu: ring_out(m, x); return 1;
    case 0x3A8DBCu: ring_turn(m, x); return 1;
    case 0x3A8DD7u: ring_home(m, x); return 1;
    case 0x3A8E31u: drill_bomb(m, x); return 1;
    case 0x3A8E6Fu: dust_crusher(m, x); return 1;
    case 0x3A8ED4u: wire(m, x); return 1;
    case 0x3A8F25u: pharaoh_fly(m, x); return 1;
    case 0x3A8F40u: pharaoh_charge(m, x); return 1;
    case 0x3A8FE6u: return 1;                                /* type $0E: an RTS */
    case 0x3A8FE7u:                                          /* type $0F: the Skull Barrier, on Mega Man */
        R(O_X + x) = R(0x0330);
        R(O_XHI + x) = R(0x0348);
        R(O_Y + x) = R(0x0378);
        R(O_YHI + x) = R(0x0390);
        return 1;
    default: return 0;
    }
}
