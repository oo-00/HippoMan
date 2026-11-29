/* mm4_enemies_dust.c -- the enemies of Dust Man's stage ($22 = 5) and
 * Dust Man, transcribed from banks $3B/$3D and $38 (docs/MM456_PORT_PLAN.md,
 * P5). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_Y       0x0378u
#define O_YHI     0x0390u
#define O_VXSUB   0x03A8u
#define O_VX      0x03C0u
#define O_VYSUB   0x03D8u
#define O_VY      0x03F0u
#define O_BOX     0x0408u
#define O_DIR     0x0420u
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* ---- type $48: the one with a shield ($3BA3FD) ------------------------------------------- */

/* $A436: hit from behind only (the box's bit 6 cleared for a shot from
 * its front).  $A3FD: walking $40 frames (a wall: the turn, animation
 * $77, at its frame 6 turned about). */
void mm4_shield_hit(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_BOX + x) |= 0x40u;                             /* $A436 */
    if (mm4_shot_hits(m, x)) { return; }
    y = R(0x10);
    {
        unsigned lo = (unsigned)R(O_X + x) - R(O_X + y);
        unsigned hi = (unsigned)R(O_XHI + x) - R(O_XHI + y) - ((lo >> 8) & 1u);
        if (hi <= 0xFFu) {                             /* the shot on its left */
            if (R(O_FLAGS + x) & 0x40u) { return; }
        } else if (!(R(O_FLAGS + x) & 0x40u)) {
            return;
        }
    }
    R(O_BOX + x) &= 0xBFu;
}

static void shield_walker(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) != 0x77u) {
        if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x40u; }
        if (mm4_move_dir_x(m, x, 0x14u) || --R(O_V0 + x) == 0u) { mm4_anim_set(m, x, 0x77u); }
    } else {
        if (R(O_FRAME + x) != 6u) { return; }
        R(O_V0 + x) = 0x40u;
        mm4_anim_set(m, x, 0x76u);
        mm4_turn(m, x);
    }
    mm4_shield_hit(m, x);
}

/* ---- type $5E: the ceiling that comes down ($3DAEA3) ------------------------------------- */

/* $AF00: the scroll's Y ($FA/$FD) from its height, $013E the floor's lift
 * for the probes ($D566) and the split. */
static void press_scroll(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_Y + x);
    R(0xFA) = a;
    R(0xFD) = a != 0u ? 2u : 0u;
    if (a != 0u) {
        unsigned s = (unsigned)a + 0x10u;
        a = (uint8_t)(((uint8_t)s ^ 0xFFu) + 1u + (s >> 8));
    }
    R(0x013E) = a;
}

/* $AF1E: kept at Mega Man's X. */
static void follow_x(Mm4Machine *m, uint8_t x)
{
    R(O_X + x) = R(O_X);
    R(O_XHI + x) = R(O_XHI);
}

/* $AEA3: the room's row redrawn ($1C = $18); then the split ($F0 = 4,
 * line $C0) and down and up every 128 frames at half a px ($013F its way). */
static void press(Mm4Machine *m, uint8_t x)
{
    R(0x1C) = 0x18u;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xAEB7u);
    follow_x(m, x);
}

static void press_move(Mm4Machine *m, uint8_t x)
{
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { follow_x(m, x); return; }
        R(0x013E) = 0u;
        R(0xF1) = 0xC0u;
        R(0xF0) = 4u;
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0u;
        R(O_DIR + x) = 8u;
        R(0x013F) = 4u;
        R(O_V0 + x) = 0x80u;
    }
    mm4_move_dir_y_free(m, x);                         /* $AEE3 */
    if (--R(O_V0 + x) == 0u) {
        R(O_DIR + x) ^= 0x0Cu;
        R(0x013F) ^= 0x0Cu;
        R(O_V0 + x) = 0x80u;
    }
    press_scroll(m, x);
    follow_x(m, x);
}

/* ---- type $73: the blocks that stack up ($3DAFB7) ------------------------------------------ */

/* $AFB7: after 60 frames, four blocks (type $74, animations $A5-$A8) rise
 * from below to their places ($B13C/$B144), $15 frames apart; then gone. */
static void stacker(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (R(O_V0 + x) != 0x3Cu) {
        ++R(O_V0 + x);
        return;
    }
    if (R(O_V1 + x) == 0u) {
        i = R(O_V2 + x);
        R(0x0E) = RD(0xB13Cu + i);
        R(0x0F) = RD(0xB144u + i);
        if (mm4_free_slot_y(m, &y)) { mm4_slot_gone(m, x); return; }
        R(0x10) = (uint8_t)((i & 1u) + 0x39u);         /* the carry clear ($FB6C) */
        mm4_spawn_offset(m, x, y, (uint8_t)(i + 0xA5u));
        R(O_FLAGS + y) |= 2u;
        R(O_DIR + y) = 8u;
        R(O_V0 + y) = (uint8_t)(R(O_Y + y) + R(0x0E));
        R(O_V1 + y) = R(0x0F);
        R(O_Y + y) = 0xE8u;
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 2u;
        R(O_TYPE + y) = 0x74u;
        R(O_BOX + y) = 0u;
        R(O_V1 + x) = 0x15u;
        if (++R(O_V2 + x) == 4u) { mm4_slot_gone(m, x); return; }
    }
    --R(O_V1 + x);
}

/* $B033 (type $74): a block rising to its place (or, split, falling off
 * the screen); the last, at its place, becomes the stack's face ($B099). */
static void stacker_block(Mm4Machine *m, uint8_t x)
{
    if (R(O_V2 + x) != 0u && --R(O_V2 + x) != 0u) { return; }
    mm4_move_dir_y_free(m, x);
    if (!(R(O_DIR + x) & 8u)) {
        if (R(O_YHI + x) == 0u) { return; }
        mm4_slot_gone(m, x);
        return;
    }
    if (R(O_V0 + x) < R(O_Y + x)) { return; }
    R(O_Y + x) = R(O_V0 + x);
    if (--R(O_V1 + x) != 0u) { return; }
    if (R(O_ANIM + x) != 0xA8u) {
        mm4_slot_gone(m, x);
        return;
    }
    mm4_anim_set(m, x, 0xA9u);
    R(O_BOX + x) = 0x14u;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) - 8u);
    R(O_X + x) = (uint8_t)(R(O_X + x) - 8u);
    set_routine(m, x, 0xB099u);
    R(O_V0 + x) = 0x58u;
    R(O_V1 + x) = 2u;
}

/* $B0D5: at frame 2 it splits into four falling blocks again ($B13C-$B144),
 * and is gone. */
static void stacker_split(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) != 2u) { return; }
    R(0x0C) = 3u;
    do {
        uint8_t i = R(0x0C);
        R(0x0D) = RD(0xB13Cu + i);
        R(0x0E) = RD(0xB140u + i);
        R(0x0F) = RD(0xB144u + i);
        if (mm4_free_slot_y(m, &y)) { break; }
        mm4_spawn_at(m, x, y, (uint8_t)(0xA5u + i));  /* the carry clear ($FB6C) */
        R(O_FLAGS + y) |= 2u;
        R(O_DIR + y) = 4u;
        R(O_Y + y) = (uint8_t)(R(O_Y + y) + R(0x0D));
        R(O_X + y) = (uint8_t)(R(O_X + y) + R(0x0E));
        R(O_V2 + y) = R(0x0F);
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 2u;
        R(O_TYPE + y) = 0x74u;
        R(O_BOX + y) = 0u;
    } while (!(--R(0x0C) & 0x80u));
    mm4_slot_gone(m, x);
}

/* $B099: the face, frame $0C held $258 frames; then animation $AA and
 * the split ($B0D5). */
static void stacker_face(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    if (R(O_FRAME + x) != 0x0Cu) { return; }
    R(O_TIMER + x) = 0u;
    s = (unsigned)R(O_V0 + x) - 1u;
    R(O_V0 + x) = (uint8_t)s;
    R(O_V1 + x) = (uint8_t)(R(O_V1 + x) - ((s >> 8) & 1u));
    if ((R(O_V0 + x) | R(O_V1 + x)) != 0u) {
        stacker_split(m, x);
        return;
    }
    mm4_anim_set(m, x, 0xAAu);
    set_routine(m, x, 0xB0D5u);
    R(O_V0 + x) = 0x58u;
    R(O_V1 + x) = 2u;
}

/* ---- type $B4: the dropper of fliers ($3BB622) --------------------------------------------- */

/* $B622: time running, Mega Man within 32 px: a flier (type $B2) every
 * 120 frames. */
static void flier_nest(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if ((R(0x013C) | R(0x013D)) != 0u) { return; }
    mm4_face_dir(m, x);
    if (mm4_dist_x(m, x, &c) >= 0x20u) { return; }
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0xB2u;
    R(O_BOX + y) = 0xC0u;
    R(O_HP + y) = 1u;
    R(O_DIR + y) = R(O_DIR + x);
    mm4_spawn_at(m, x, y, 0x9Eu);
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 3u;
    R(O_V0 + x) = 0x78u;
}

/* $B66C (type $B2): up for $B6DD frames (the random number, the dispatch's
 * carry c), then off in a zigzag ($B6B5: its way turning every 11 frames, $B6E1). */
static void nest_flier(Mm4Machine *m, uint8_t x, int c)
{
    R(O_V0 + x) = RD(0xB6DDu + ((R(0xE6) + R(0xE7) + (c ? 1u : 0u)) & 3u));
    set_routine(m, x, 0xB684u);
}

static void nest_flier_up(Mm4Machine *m, uint8_t x)
{
    (void)mm4_sub_vy(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    R(O_VYSUB + x) = 0xB3u;
    R(O_VY + x) = 0u;
    R(O_VXSUB + x) = 0x59u;
    R(O_VX + x) = 0u;
    R(O_DIR + x) = 2u;
    R(O_V1 + x) = 0x0Bu;
    set_routine(m, x, 0xB6B5u);
}

static void nest_flier_zig(Mm4Machine *m, uint8_t x)
{
    uint8_t f;
    mm4_add_vy(m, x);
    f = R(O_FLAGS + x);
    mm4_move_dir_x_free(m, x);
    R(O_FLAGS + x) = f;
    if (--R(O_V1 + x) != 0u) { return; }
    R(O_V1 + x) = 0x0Bu;
    ++R(O_V2 + x);
    R(O_DIR + x) = RD(0xB6E1u + (R(O_V2 + x) & 3u));
}

/* ---- Dust Man (type $79, $38AD28) ---------------------------------------------------------- */

/* $AD34: move Y's animation ($AE42), its routine by the animation's low
 * bits ($AE5A/$AE5E): the shot ($AD4D), the jump ($AD92), the suction ($ADD6). */
static void dust_move(Mm4Machine *m, uint8_t x, uint8_t y)
{
    mm4_anim_set(m, x, RD(0xAE42u + y));
    y = (uint8_t)(R(O_ANIM + x) & 3u);
    R(O_RLO + x) = RD(0xAE5Au + y);
    R(O_RHI + x) = RD(0xAE5Eu + y);
}

static void dust_man(Mm4Machine *m, uint8_t x)
{
    dust_move(m, x, 3u);
}

/* $AD2C: resting, then the next move ($B71E). */
static void dust_wait(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    dust_move(m, x, mm4_boss_pick(m, x, (R(O_DIR + x) & 4u) != 0u));
}

/* $AE2E: 30 frames' rest (animation $12). */
static void dust_rest(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 0x1Eu;
    set_routine(m, x, 0xAD2Cu);
    mm4_anim_set(m, x, 0x12u);
}

/* $AD4D: at frame $18 his shot (type $7A: it bursts after a quarter of the
 * distance), at $1C rest. */
static void dust_shoot(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (R(O_FRAME + x) == 0x1Cu) { dust_rest(m, x); return; }
    if (R(O_FRAME + x) != 0x18u) { return; }
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x48u);
    mm4_spawn_offset(m, x, y, 0x17u);
    R(O_TYPE + y) = 0x7Au;
    R(O_BOX + y) = 0x80u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 4u;
    R(O_V0 + y) = (uint8_t)(mm4_dist_x(m, x, &c) >> 2);
}

/* $AD92: the jump: frame 1 the take-off (7.BD up), 2 in the air (landed:
 * 3), 4 rest. */
static void dust_jump(Mm4Machine *m, uint8_t x)
{
    uint8_t f = R(O_FRAME + x);
    if (f == 1u) {
        ++R(O_FRAME + x);
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 8u);
        R(O_VYSUB + x) = 0xBDu;
        R(O_VY + x) = 7u;
        return;
    }
    if (f == 4u) { dust_rest(m, x); return; }
    if (f != 2u) { return; }
    R(O_TIMER + x) = 0u;
    if (mm4_move_vertical(m, x, 0x0Cu)) {
        ++R(O_FRAME + x);
        return;
    }
    (void)mm4_move_dir_x(m, x, 0x14u);
}

/* $ADD6: the suction (animation $1C, $F0 frames): Mega Man pulled at 1
 * px a frame ($F37C) unless hurt (then it stops soon). */
static void dust_suck(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) != 0x1Cu) {
        R(O_BOX + x) = 0xA3u;
        if (R(O_FRAME + x) == 0u) { return; }
        R(O_V1 + x) = 0xF0u;
        mm4_anim_set(m, x, 0x1Cu);
        return;
    }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (--R(O_V1 + x) != 0u) {
        if (R(0x30) >= 4u) {
            if (R(O_V1 + x) >= 0xE0u) { return; }
        } else {
            R(O_DIR + x) ^= 3u;
            R(O_VXSUB + x) = 0u;
            R(O_VX + x) = 1u;
            mm4_carry_player_f37c(m, x);
            return;
        }
    }
    R(O_VXSUB + x) = 0x80u;                            /* $AE1F */
    R(O_VX + x) = 1u;
    R(O_BOX + x) = 0xE3u;
    dust_rest(m, x);
}

/* $AE62 (type $7A): his shot, then four pieces (type $7B, $AEB0/$AEB4). */
static void dust_shot(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (--R(O_V0 + x) != 0u) {
        mm4_move_dir_x_free(m, x);
        R(O_FLAGS + x) &= 0xBFu;
        return;
    }
    mm4_slot_gone(m, x);
    R(0x0F) = x;
    R(0x0E) = 3u;
    do {
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x7Bu;
        R(O_BOX + y) = 0x8Fu;
        R(O_VXSUB + y) = 0xD4u;
        R(O_VYSUB + y) = 0xD4u;
        R(O_VX + y) = 2u;
        R(O_VY + y) = 2u;
        R(O_DIR + y) = RD(0xAEB4u + R(0x0E));
        mm4_spawn_at(m, x, y, RD(0xAEB0u + R(0x0E)));
    } while (!(--R(0x0E) & 0x80u));
}

int mm4_routine_dust(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3BA3FDu: shield_walker(m, x); return 1;
    case 0x3DAEA3u: press(m, x); return 1;
    case 0x3DAEB7u: press_move(m, x); return 1;
    case 0x3DAFB7u: stacker(m, x); return 1;
    case 0x3DB033u: stacker_block(m, x); return 1;
    case 0x3DB099u: stacker_face(m, x); return 1;
    case 0x3DB0D5u: stacker_split(m, x); return 1;
    case 0x3BB622u: flier_nest(m, x); return 1;
    case 0x3BB66Cu: nest_flier(m, x, c); return 1;
    case 0x3BB684u: nest_flier_up(m, x); return 1;
    case 0x3BB6B5u: nest_flier_zig(m, x); return 1;
    case 0x38AD28u: dust_man(m, x); return 1;
    case 0x38AD2Cu: dust_wait(m, x); return 1;
    case 0x38AD4Du: dust_shoot(m, x); return 1;
    case 0x38AD92u: dust_jump(m, x); return 1;
    case 0x38ADD6u: dust_suck(m, x); return 1;
    case 0x38AE62u: dust_shot(m, x); return 1;
    case 0x38AEB8u:                                          /* type $7B */
        mm4_move_dir_x_free(m, x);
        R(O_FLAGS + x) &= 0xBFu;
        mm4_move_dir_y_free(m, x);
        return 1;
    default: return 0;
    }
}
