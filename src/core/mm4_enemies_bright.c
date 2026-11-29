/* mm4_enemies_bright.c -- the enemies of Bright Man's stage ($22 = 0),
 * transcribed from bank $3A/$3B (docs/MM456_PORT_PLAN.md, P4). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_XSUB    0x0318u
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
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_HP      0x0450u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u

/* ---- type $37: the bulb that hops ($3A9E3F) ------------------------------------------- */

/* $9E9A: its fall ($F0F8 probe 8); in the air (0468 = 1, animation $2C,
 * frame 1); landed, frames 2-3 of the landing, then walking ($2B). */
static void bulb_fall(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_vertical(m, x, 8u)) {
        R(O_TIMER + x) = 0u;
        if (R(O_V0 + x) != 0u) { return; }
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
        ++R(O_V0 + x);
        mm4_anim_set(m, x, 0x2Cu);
        ++R(O_FRAME + x);
        return;
    }
    if (R(O_V0 + x) == 0u) { return; }                 /* $9EBD */
    if (R(O_FRAME + x) == 3u) {
        --R(O_V0 + x);                                 /* $9ED3 */
        mm4_anim_set(m, x, 0x2Bu);
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 1u;
        return;
    }
    if (R(O_FRAME + x) >= 2u) { return; }
    R(O_FRAME + x) = 2u;
}

/* $9E3F: it walks (probe $14); at a wall it jumps ($0468 set, speed
 * $4.25), turning as it falls; walking, it turns to Mega Man every 64
 * frames. */
static void bulb(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x2Cu && (R(O_FRAME + x) & 1u) == 0u) { return; }
    bulb_fall(m, x);
    if (!mm4_move_dir_x(m, x, 0x14u)) {
        if (R(O_V0 + x) != 0u) { return; }
        R(O_V1 + x) = (uint8_t)((R(O_V1 + x) + 1u) & 0x3Fu);
        if (R(O_V1 + x) != 0u) { return; }
        mm4_face_player(m, x);
        return;
    }
    if (R(O_V0 + x) == 0u) {                           /* $9E6C */
        mm4_anim_set(m, x, 0x2Cu);
        R(O_VYSUB + x) = 0x25u;
        R(O_VY + x) = 4u;
        ++R(O_V0 + x);
        return;
    }
    if (!(R(O_VY + x) & 0x80u)) { return; }            /* $9E84 */
    R(O_DIR + x) ^= 3u;
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 0u;
}

/* $9EE6 (type $C8: the bulb shot down): an explosion (type $80, animation
 * $62) where it was, and its light (type $38) thrown up. */
static void bulb_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_slot_gone(m, x);
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x80u;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x38u;
    mm4_spawn_at(m, x, y, 0x49u);
    R(O_BOX + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 6u;
    R(O_V0 + y) = 0u;
    R(O_V1 + y) = 0u;
}

/* $9F1D (type $38): the light rises until it falls, hides, and bursts in
 * three explosions (type $80, animation $4A, offsets $1C..) ten frames
 * apart; after the third, the room's light back if it was out. */
static void bulb_light(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
    } else {
        (void)mm4_move_y_free(m, x);
        if (!(R(O_VY + x) & 0x80u)) { return; }
        R(O_FLAGS + x) |= 0x04u;
    }
    R(0x0F) = x;                                       /* $9F38 */
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x80u;
    R(O_BOX + y) = 0u;
    R(0x10) = (uint8_t)(R(O_V1 + x) + 0x1Cu);
    mm4_spawn_offset(m, x, y, 0x4Au);
    R(O_V0 + x) = 0x0Au;
    ++R(O_V1 + x);
    if (R(O_V1 + x) != 3u) { return; }
    mm4_slot_gone(m, x);
    if (R(0x0135) == 0u || (R(0x0135) & 0x80u)) { return; }
    R(0x0136) = 0u;
    R(0x0137) = 0x30u;
    R(0x0135) = 0x80u;
}

/* ---- type $16: the hopping platform ($3A94E6) ---------------------------------------------- */

/* $95C0: its next hop count ($0480 = random 0-7, $E4 with carry c;
 * $0498 = $95F6,it). */
static void hopper_pick(Mm4Machine *m, uint8_t x, int c)
{
    unsigned s = (unsigned)R(0xE6) + R(0xE4) + (unsigned)c;
    R(0xE4) = (uint8_t)s;
    R(O_V1 + x) = (uint8_t)(s & 7u);
    R(0x0498u + x) = RD(0x95F6u + R(O_V1 + x));        /* $95CB */
}

/* $94E6: waiting until Mega Man stands on it (a line above); then off
 * ($9516), to the right. */
static void hopper(Mm4Machine *m, uint8_t x)
{
    int c;
    R(O_TIMER + x) = 0u;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    if (c) { return; }
    R(O_DIR + x) = 1u;
    R(O_V0 + x) = 0x14u;
    R(O_RLO + x) = 0x16u;
    R(O_RHI + x) = 0x95u;
    hopper_pick(m, x, 0);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 0u;
}

/* $9516: its steps ($0540 0-5: the height $962A and time $9630 of each;
 * 4 a hop up ($95D5: speeds by the count, sound $31), 5 counting hops
 * down and turning), walking (probe $9624) and falling (probe $961E);
 * Mega Man on it carried ($F32F, $F3C1, 19 lines above). */
static void hopper_go(Mm4Machine *m, uint8_t x)
{
    int c;
    uint8_t y;
    R(O_TIMER + x) = 0u;
    R(0x04B0u + x) = 0u;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    R(0x04B0u + x) = (uint8_t)c;                       /* ROL: 1 = not on it */
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) == 0u) {
        y = ++R(O_FRAME + x);
        if (y == 6u) {
            R(O_FRAME + x) = 0u;
            y = 0u;
        }
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0x962Au + y));
        R(O_V0 + x) = RD(0x9630u + y);
        if (R(O_FRAME + x) == 4u) {
            y = R(O_V1 + x);                           /* $95D5 */
            R(O_VYSUB + x) = RD(0x960Eu + y);
            R(O_VY + x) = RD(0x9616u + y);
            R(O_VXSUB + x) = RD(0x95FEu + y);
            R(O_VX + x) = RD(0x9606u + y);
            mm4_sfx_x(m, 0x31u, x);
            --R(0x0498u + x);
        } else if (R(O_FRAME + x) > 4u && R(0x0498u + x) == 0u) {
            R(0x0498u + x) = RD(0x95F6u + R(O_V1 + x));   /* $95CB */
            mm4_turn(m, x);
        }
    }
    if (mm4_move_vertical(m, x, RD(0x961Eu + R(O_FRAME + x)))) {   /* $9571 */
        if (R(O_FRAME + x) != 4u) { goto carry; }
        R(O_V0 + x) = 1u;
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
    }
    if (mm4_move_dir_x(m, x, RD(0x9624u + R(O_FRAME + x)))) {      /* $9591 */
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
        mm4_turn(m, x);
        hopper_pick(m, x, 1);
    }
carry:                                                 /* $95AB */
    if (R(0x04B0u + x) != 0u) { return; }
    R(O_Y) = (uint8_t)(R(O_Y + x) - 0x13u);
    mm4_carry_player(m, x);
    mm4_carry_player_y(m, x);
}

/* ---- type $A7: the thrower ($3BB430) -------------------------------------------------------- */

/* $B434: resting ($0468) at its animation's start, then an attack by
 * $B57B.. -- the one not used twice running ($0498/$04B0 count them), else
 * by the random number (the CMP's carry in the ADC). */
static void thrower(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    if ((R(O_FRAME + x) | R(O_TIMER + x)) != 0u) { return; }
    y = 1u;
    if (R(0x0498u + x) != 2u) {
        y = 0u;
        if (R(0x04B0u + x) != 2u) {
            unsigned s = (unsigned)R(0xE6) + R(0xE7) + (2u >= R(0x04B0u + x) ? 1u : 0u);
            y = (uint8_t)(s & 1u);
        }
    }
    R(O_RLO + x) = RD(0xB57Du + y);                    /* $B45C */
    R(O_RHI + x) = RD(0xB57Fu + y);
    R(O_V1 + x) = RD(0xB581u + y);
    R(O_ANIM + x) = RD(0xB57Bu + y);
}

/* $B531: back to resting, 60 frames, animation $60. */
static void thrower_rest(Mm4Machine *m, uint8_t x)
{
    R(O_RLO + x) = 0x34u;
    R(O_RHI + x) = 0xB4u;
    R(O_V0 + x) = 0x3Cu;
    mm4_anim_set(m, x, 0x60u);
}

/* $B475: the lob -- at frame 3 a ball (type $A9, animation $63) thrown to
 * land by Mega Man (x speed = distance / 40, or / 50 from 96 px: $FC3A);
 * frame 5, again after 32 frames, $0480 times. */
static void thrower_lob(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        ++R(O_ANIM + x);
    }
    if (R(O_FRAME + x) == 3u) {                        /* $B4AE */
        ++R(O_FRAME + x);
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0xA9u;
        R(O_BOX + y) = 0x8Fu;
        R(O_HP + y) = 0u;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x63u);
        mm4_spawn_offset(m, x, y, 0x63u);
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 4u;
        R(0x03) = 0x28u;
        R(0x01) = mm4_dist_x(m, x, &c);
        if (R(0x01) >= 0x60u) { R(0x03) = 0x32u; }
        R(0x00) = 0u;
        R(0x02) = 0u;
        R(0x0F) = y;
        mm4_divide16(m, x);
        y = R(0x0F);
        R(O_VXSUB + y) = R(0x04);
        R(O_VX + y) = R(0x05);
        return;
    }
    if (R(O_FRAME + x) != 5u) { return; }
    mm4_anim_set(m, x, 0x60u);
    if (--R(O_V1 + x) != 0u) {
        R(O_V0 + x) = 0x20u;
        return;
    }
    R(0x04B0u + x) = 0u;                               /* $B4A3 */
    ++R(0x0498u + x);
    thrower_rest(m, x);
}

/* $B50A: the shot -- at frame 9 a shot (type $A8, animation 8, 4 px a
 * frame); at frame $0F again from the start, $0480 times.  (Its X after
 * the shot is $0F's, stale: $B578.) */
static void thrower_shoot(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_FRAME + x) == 9u) {                        /* $B545 */
        ++R(O_FRAME + x);
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0xA8u;
        R(O_BOX + y) = 0x8Fu;
        R(O_HP + y) = 0u;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x65u);
        mm4_spawn_offset(m, x, y, 0x08u);
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 4u;
        m->rx = R(0x0F);
        return;
    }
    if (R(O_FRAME + x) != 0x0Fu) { return; }
    if (--R(O_V1 + x) != 0u) {
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        return;
    }
    R(0x0498u + x) = 0u;
    ++R(0x04B0u + x);
    thrower_rest(m, x);
}

/* ---- type $3D: the one that drops from the ceiling ($3BA030) -------------------------------- */

/* $A030: hanging until Mega Man is within 80 px across, or a shot passes
 * under it (the shot gone); then it drops (animation $0A, 2 of energy, a
 * puff (type $80, animation $62) where it hung); landed at frame 8,
 * walking ($A0BD). */
static void dropper2(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (R(O_ANIM + x) == 0x0Au) {
        if (!mm4_move_vertical(m, x, 0x0Eu)) {
            R(O_TIMER + x) = 0u;
            return;
        }
        if (R(O_FRAME + x) != 8u) { return; }          /* $A044 */
        R(O_V0 + x) = 0x14u;
        R(O_RLO + x) = 0xBDu;
        R(O_RHI + x) = 0xA0u;
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
        mm4_anim_set(m, x, 0x0Bu);
        return;
    }
    if (mm4_dist_x(m, x, &c) >= 0x50u) {               /* $A067 */
        if (mm4_shot_hits(m, x)) { return; }
        y = R(0x10);
        if (R(O_Y + y) >= R(O_Y + x)) { return; }
        mm4_slot_clear(m, y);
    }
    mm4_anim_set(m, x, 0x0Au);                         /* $A080 */
    R(O_HP + x) = 2u;
    R(O_BOX + x) = 0xC0u;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + 8u);
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x80u;
    R(O_BOX + y) = 0u;
    R(O_HP + y) = 0u;
    mm4_spawn_at(m, x, y, 0x62u);
    R(O_Y + y) = (uint8_t)(R(O_Y + y) - 8u);
}

/* $A0BD: after 20 frames facing Mega Man, it walks (probe $1C, falling
 * probe 6), turning at walls. */
static void dropper2_walk(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_face_player(m, x);
    }
    if (!mm4_move_vertical(m, x, 6u)) { return; }
    if (!mm4_move_dir_x(m, x, 0x1Cu)) { return; }
    mm4_turn(m, x);
}

/* ---- types $2F and $C9: the platforms on arcs ($3DA90D, $3DA980) ------------------------- */

/* Mega Man (a line above) on slot x: carry clear (the ROL into $0480). */
static void on_top(Mm4Machine *m, uint8_t x)
{
    int c;
    R(O_V1 + x) = 0u;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    R(O_V1 + x) = (uint8_t)c;
}

/* $A96B / $AA0A: Mega Man on it carried, 20 lines above. */
static void arc_carry(Mm4Machine *m, uint8_t x)
{
    if (R(O_V1 + x) != 0u) { return; }
    R(O_Y) = (uint8_t)(R(O_Y + x) - 0x14u);
    mm4_carry_player(m, x);
    mm4_carry_player_y(m, x);
}

/* $A927 (type $2F): once stood on, it rides its arc ($AA1F: the drop a
 * frame, 72 of them), then falls away. */
static void arc_fall_go(Mm4Machine *m, uint8_t x)
{
    on_top(m, x);
    if (R(O_V0 + x) == 0x48u) {
        (void)mm4_move_y_free(m, x);
    } else {
        uint8_t y;
        mm4_move_dir_x_free(m, x);
        R(O_FLAGS + x) &= 0xBFu;
        y = R(O_V0 + x)++;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0xAA1Fu + y));
        if (y == 0x47u) {
            R(O_VXSUB + x) = 0u;
            R(O_VX + x) = 0u;
        }
    }
    arc_carry(m, x);
}

/* $A90D: waiting to be stood on. */
static void arc_fall(Mm4Machine *m, uint8_t x)
{
    int c;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    if (c) { return; }
    R(O_RLO + x) = 0x27u;
    R(O_RHI + x) = 0xA9u;
    R(O_DIR + x) = 1u;
    arc_fall_go(m, x);
}

/* $A99A (type $C9): once stood on, back and forth along its arc, resting
 * 10 frames at each end. */
static void arc_swing_go(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x0498u + x) != 0u) {
        --R(0x0498u + x);
        return;
    }
    on_top(m, x);
    mm4_move_dir_x_free(m, x);
    R(O_FLAGS + x) &= 0xBFu;
    if (R(O_DIR + x) & 1u) {
        y = R(O_V0 + x)++;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0xAA1Fu + y));
        if (y != 0x47u) { arc_carry(m, x); return; }
    } else {
        y = R(O_V0 + x)--;
        R(0x00) = (uint8_t)((RD(0xAA1Fu + y) ^ 0xFFu) + 1u);
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(0x00));
        if (y != 0u) { arc_carry(m, x); return; }
    }
    R(O_V0 + x) = y;                                   /* $A9F9: an end */
    R(O_DIR + x) ^= 3u;
    R(0x0498u + x) = 0x0Au;
    arc_carry(m, x);
}

static void arc_swing(Mm4Machine *m, uint8_t x)
{
    int c;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    if (c) { return; }
    R(O_RLO + x) = 0x9Au;
    R(O_RHI + x) = 0xA9u;
    R(O_DIR + x) = 1u;
    arc_swing_go(m, x);
}

/* ---- type $1C: the fly that drops its seed ($3A992B) ------------------------------------- */

/* $992B: it flies along ($F413), its wings' dust (type $80, animation $4E)
 * at frame 9; after two flaps ($0468) it stops to drop ($9988). */
static void dropper(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(O_FRAME + x) | R(O_TIMER + x)) == 0u) { ++R(O_V0 + x); }
    if (R(O_TIMER + x) == 0u && R(O_FRAME + x) == 9u) {
        R(0x0F) = x;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x80u;
        R(0x10) = 2u;
        mm4_spawn_offset(m, x, y, 0x4Eu);
        R(O_FLAGS + y) = (uint8_t)(((R(O_DIR + x) & 1u) << 6) | R(O_FLAGS + x));
    }
    if (R(O_V0 + x) < 2u) {                            /* $9967 */
        mm4_move_dir_x_free(m, x);
        R(O_FLAGS + x) &= 0xBFu;
        return;
    }
    ++R(O_ANIM + x);                                   /* $997A */
    R(O_RLO + x) = 0x88u;
    R(O_RHI + x) = 0x99u;
}

/* $9988: hovering: its seed (type $1D, animation $4F, falling, 32 frames
 * held) at frame 1; at frame 3 back to flying ($992B, animation $4C). */
static void dropper_drop(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) == 3u && R(O_TIMER + x) == 2u) {
        R(O_RLO + x) = 0x2Bu;
        R(O_RHI + x) = 0x99u;
        R(O_V0 + x) = 0u;
        mm4_anim_set(m, x, 0x4Cu);
        return;
    }
    if (R(O_TIMER + x) != 0u || R(O_FRAME + x) != 1u) { return; }   /* $99AA */
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x1Du;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    R(0x10) = 2u;
    mm4_spawn_offset(m, x, y, 0x4Fu);
    R(O_V1 + y) = 0x20u;
    R(O_BOX + y) = 0xCEu;
    R(O_HP + y) = 2u;
}

/* $99ED (type $1D): the seed falls (free), and after its 32 frames, on
 * every 8th frame by the random number (ADC with $F2A7's carry), bursts
 * into five pieces (type $1E, animation $50, speeds $9A57..). */
static void dropper_seed(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c = mm4_move_y_free(m, x);
    unsigned s;
    if (R(O_V1 + x) != 0u) {
        if (--R(O_V1 + x) != 0u) { return; }
    }
    ++R(O_V0 + x);                                     /* $99FA */
    if ((R(O_V0 + x) & 7u) != 0u) { return; }
    s = (unsigned)R(0xE5) + R(0xE6) + (unsigned)c;
    R(0xE6) = (uint8_t)s;
    if (R(0xE6) & 1u) { return; }
    mm4_slot_gone(m, x);
    R(0x0E) = 4u;
    R(0x0F) = x;
    do {                                               /* $9A17 */
        uint8_t k;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x1Eu;
        mm4_spawn_at(m, x, y, 0x50u);
        R(O_BOX + y) = 0x8Fu;
        R(O_HP + y) = 0u;
        k = R(0x0E);
        R(O_VXSUB + y) = RD(0x9A57u + k);
        R(O_VX + y) = RD(0x9A5Cu + k);
        R(O_VYSUB + y) = RD(0x9A61u + k);
        R(O_VY + y) = RD(0x9A66u + k);
        R(O_DIR + y) = RD(0x9A6Bu + k);
    } while ((int8_t)--R(0x0E) >= 0);
}

/* $9A70 (type $1E): a piece, flying straight. */
static void dropper_piece(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
}

/* $3DAA86 (type $4C: the fly shot down): its explosion (animation $62),
 * and the lights out -- the room's fade to dark ($0135 = 1) for 600
 * frames ($0143/$0144), unless it is dark or fading already. */
static void dropper_dead(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x62u) { return; }
    mm4_anim_set(m, x, 0x62u);
    if ((R(0x0135) & 0x7Fu) != 0u) { return; }
    R(0x0136) = 0u;
    R(0x0137) = 0x10u;
    R(0x0135) = 1u;
    R(0x0143) = 0x58u;
    R(0x0144) = 2u;
}

/* $A4BD: a face open.  Animation $79 (turning) to frame 5, then $7A at a
 * random frame (the face, $E4); its timer at 16 fires a shot (type $4F,
 * animation $7B, offset $A54D by the face), at 32 back to $A477. */
static void totem_face(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_ANIM + x) == 0x79u) {
        unsigned s;
        if (R(O_FRAME + x) != 5u) { return; }
        mm4_anim_set(m, x, 0x7Au);
        s = (unsigned)R(0xE6) + R(0xE4) + 1u;          /* the CMP #$05's carry */
        R(0xE4) = (uint8_t)s;
        R(O_FRAME + x) = (uint8_t)(s & 7u);
        return;
    }
    if (R(O_TIMER + x) == 0x10u) {                     /* $A4F6 */
        R(0x0F) = x;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x4Fu;
        R(O_BOX + y) = 0x8Fu;
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 2u;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x00) = (uint8_t)(R(O_DIR + x) & 1u);
        R(0x10) = (uint8_t)(RD(0xA54Du + R(O_FRAME + x)) + R(0x00));
        mm4_spawn_offset(m, x, y, 0x7Bu);
        R(O_V0 + x) = 0x40u;
        return;
    }
    if (R(O_TIMER + x) != 0x20u) { return; }
    R(O_RLO + x) = 0x77u;
    R(O_RHI + x) = 0xA4u;
    mm4_anim_set(m, x, 0x79u);
}

/* $A534: in the air; landed, back to $A477 and 64 frames. */
static void totem_jump(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    if (!mm4_move_vertical(m, x, 0x1Cu)) { return; }
    R(O_RLO + x) = 0x77u;
    R(O_RHI + x) = 0xA4u;
    R(O_V0 + x) = 0x40u;
}

/* ---- type $4E: the totem that fires from its faces ($3BA46D) ------------------------------ */

/* $A46D: facing Mega Man; within 4 px across it jumps ($A534: 5.66 up);
 * else every 20 frames ($0468), by the random number ($E7, the CMP's
 * carry in the ADC), a face opens ($A4BD) -- or 64 frames more. */
static void totem_from_a477(Mm4Machine *m, uint8_t x)
{
    int c;
    unsigned s;
    R(O_TIMER + x) = 0u;                               /* $A477 */
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (mm4_dist_x(m, x, &c) < 4u) {
        R(O_VYSUB + x) = 0xA9u;
        R(O_VY + x) = 5u;
        R(O_RLO + x) = 0x34u;
        R(O_RHI + x) = 0xA5u;
        return;
    }
    if (--R(O_V0 + x) != 0u) { return; }               /* $A49E */
    s = (unsigned)R(0xE5) + R(0xE7) + 1u;
    R(0xE7) = (uint8_t)s;
    if ((R(0xE7) & 3u) == 0u) {
        R(O_V0 + x) = 0x40u;                           /* $A52E */
        return;
    }
    ++R(O_FRAME + x);                                  /* $A4B0 */
    R(O_RLO + x) = 0xBDu;
    R(O_RHI + x) = 0xA4u;
    totem_face(m, x);
}

static void totem(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x14u; }
    totem_from_a477(m, x);
}

int mm4_routine_bright(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3A9E3Fu: bulb(m, x); return 1;
    case 0x3A9EE6u: bulb_dead(m, x); return 1;
    case 0x3A9F1Du: bulb_light(m, x); return 1;
    case 0x3A992Bu: dropper(m, x); return 1;
    case 0x3A9988u: dropper_drop(m, x); return 1;
    case 0x3A99EDu: dropper_seed(m, x); return 1;
    case 0x3A9A70u: dropper_piece(m, x); return 1;
    case 0x3DAA86u: dropper_dead(m, x); return 1;
    case 0x3BA46Du: totem(m, x); return 1;
    case 0x3A94E6u: hopper(m, x); return 1;
    case 0x3DA90Du: arc_fall(m, x); return 1;
    case 0x3DA927u: arc_fall_go(m, x); return 1;
    case 0x3DA980u: arc_swing(m, x); return 1;
    case 0x3DA99Au: arc_swing_go(m, x); return 1;
    case 0x3BA030u: dropper2(m, x); return 1;
    case 0x3BA0BDu: dropper2_walk(m, x); return 1;
    case 0x3BB430u: case 0x3BB434u: thrower(m, x); return 1;
    case 0x3BB475u: thrower_lob(m, x); return 1;
    case 0x3BB50Au: thrower_shoot(m, x); return 1;
    case 0x3BB58Fu: mm4_move_dir_x_free(m, x); return 1;     /* type $A8: its shot */
    case 0x3BB592u: (void)mm4_move_y_free(m, x); mm4_move_dir_x_free(m, x); return 1;   /* $A9: its ball */
    case 0x3A9516u: hopper_go(m, x); return 1;
    case 0x3BA477u: totem_from_a477(m, x); return 1;
    case 0x3BA4BDu: totem_face(m, x); return 1;
    case 0x3BA534u: totem_jump(m, x); return 1;
    case 0x3BA555u: mm4_move_dir_x_free(m, x); return 1;    /* type $4F: its shot */
    default: return 0;
    }
}
