/* mm4_enemies_drill.c -- the enemies of Drill Man's stage ($22 = 2) and
 * Drill Man, transcribed from banks $3A/$3B/$3D and $38 (docs/MM456_PORT_PLAN.md,
 * P5).  Some are met in other stages too (the steering flier $10, the
 * pop-up turrets $50/$56/$5C, the hopper $46, the bat $8E, the walker $A1). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_Y       0x0378u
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
#define O_V3      0x04B0u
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

/* ---- type $10: the flier that steers at Mega Man ($3A9000) ------------------------------ */

/* $9073: its way turned a step toward Mega Man ($F7A6), its speeds by the
 * way ($90AA-$90DA), animation 2 (up) or 3 (down) set as is. */
static void steer(Mm4Machine *m, uint8_t x)
{
    uint8_t y = mm4_steer_player(m, x, NULL);
    R(O_VXSUB + x) = RD(0x90AAu + y);
    R(O_VX + x) = RD(0x90BAu + y);
    R(O_VYSUB + x) = RD(0x90CAu + y);
    R(O_VY + x) = RD(0x90DAu + y);
    R(O_ANIM + x) = R(O_DIR + x) >= 8u ? 2u : 3u;
    R(O_TIMER + x) = 0u;
}

/* $9000: across for a while ($90A2 by the random number, the dispatch's
 * carry c in), then it drops a bomb (type $11) and steers ($9063). */
static void flier(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    if (R(O_V0 + x) == 0u) {
        R(0xE4) = (uint8_t)(R(0xE4) + R(0xE6) + (c ? 1u : 0u));
        R(O_V0 + x) = RD(0x90A2u + (R(0xE4) & 7u));
    }
    mm4_move_dir_x_free(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    set_routine(m, x, 0x9063u);
    R(O_BOX + x) = 0xC0u;
    steer(m, x);
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x11u;
    R(0x10) = 2u;
    mm4_spawn_offset(m, x, y, 4u);
    R(O_DIR + y) = 8u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 2u;
    R(O_BOX + y) = 0xCFu;
    R(O_HP + y) = 1u;
}

/* $9063: moving, a step of steering every 8 frames. */
static void flier_steer(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    ++R(O_V0 + x);
    if ((R(O_V0 + x) & 7u) != 0u) { return; }
    steer(m, x);
}

/* ---- type $40: the dropper of rocks ($3BA1DE) ------------------------------------------- */

/* $A1DE: time running ($013C/$013D: stopped), within 32 px of Mega Man,
 * a rock (type $98) every 120 frames. */
static void rock_dropper(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if ((R(0x013C) | R(0x013D)) != 0u) { return; }
    if (mm4_dist_x(m, x, &c) >= 0x20u) {
        R(O_V0 + x) = 0u;
        return;
    }
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    R(O_V0 + x) = 0x78u;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x98u;
    R(O_BOX + y) = 0xC0u;
    R(O_HP + y) = 1u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    mm4_spawn_at(m, x, y, 0x67u);
}

/* $A223 (type $98): the rock falls (probe $0C); landed, animation $6C,
 * and at its 5th frame four pieces (type $41, $A287-$A29B). */
static void rock(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (R(O_ANIM + x) != 0x6Cu) {
        if (!mm4_move_vertical(m, x, 0x0Cu)) { return; }
        mm4_anim_set(m, x, 0x6Cu);
        return;
    }
    if (R(O_TIMER + x) < 5u) { return; }
    mm4_slot_gone(m, x);
    R(0x0E) = 3u;
    R(0x0F) = x;
    do {
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x41u;
        R(O_BOX + y) = 0xCFu;
        R(O_HP + y) = 1u;
        i = R(0x0E);
        R(O_VXSUB + y) = RD(0xA28Fu + i);
        R(O_VX + y) = RD(0xA293u + i);
        R(O_VYSUB + y) = RD(0xA287u + i);
        R(O_VY + y) = RD(0xA28Bu + i);
        R(O_DIR + y) = RD(0xA297u + i);
        mm4_spawn_at(m, x, y, RD(0xA29Bu + i));
    } while (!(--R(0x0E) & 0x80u));
}

/* $A29F (types $41, $8F): a piece falls and flies; the ground or a wall: gone. */
static void rock_piece(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_vertical(m, x, 0x14u) || mm4_move_dir_x(m, x, 0x1Eu)) {
        mm4_slot_gone(m, x);
        return;
    }
    R(O_FLAGS + x) &= 0xBFu;
}

/* ---- types $50, $56, $5C: the turrets that pop up ($3BA558) ------------------------------ */

/* $A604: shots (type $51) from its mouth, $0E + 1 of them ($A694-$A69A:
 * speeds, and up bits). */
void mm4_turret_shots(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    do {
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x51u;
        R(O_BOX + y) = 0x8Fu;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x39u);
        mm4_spawn_offset(m, x, y, 0x18u);
        i = R(0x0E);
        R(O_VXSUB + y) = RD(0xA694u + i);
        R(O_VYSUB + y) = RD(0xA694u + i);
        R(O_VX + y) = RD(0xA697u + i);
        R(O_VY + y) = RD(0xA697u + i);
        R(O_DIR + y) |= RD(0xA69Au + i);
        x = R(0x0F);
    } while (!(--R(0x0E) & 0x80u));
}

/* $A5FE: three. */
static void turret_three(Mm4Machine *m, uint8_t x)
{
    R(0x0E) = 2u;
    R(0x0F) = x;
    mm4_turret_shots(m, x);
}

/* $A6B9: down again ($A649), animation $8F. */
static void turret_down(Mm4Machine *m, uint8_t x)
{
    set_routine(m, x, 0xA649u);
    R(O_BOX + x) = 0xA0u;
    mm4_anim_set(m, x, 0x8Fu);
}

/* $A558: hidden, facing its way; Mega Man within 64 px: up it comes
 * (frame 1: 3 px higher); at frame 4, three shots (not $5C), then by type:
 * $50 walks ($A69D), $56 jumps ($A6D3), $5C shoots thrice more ($A705). */
static void turret(Mm4Machine *m, uint8_t x)
{
    uint8_t t;
    int c;
    if (R(O_FRAME + x) == 0u) {
        R(O_TIMER + x) = 0u;
        mm4_face_dir(m, x);
        if (mm4_dist_x(m, x, &c) >= 0x40u) { return; }
        ++R(O_FRAME + x);
        R(O_BOX + x) = 0xC0u;
        mm4_fall_speed(m, x);
        return;
    }
    if (R(O_TIMER + x) != 4u) { return; }
    if (R(O_FRAME + x) == 1u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 3u);
        return;
    }
    if (R(O_FRAME + x) != 4u) { return; }
    if (R(O_TYPE + x) != 0x5Cu) { turret_three(m, x); }
    t = R(O_TYPE + x);
    if (t == 0x50u) {                                  /* $A5E0 */
        set_routine(m, x, 0xA69Du);
        R(O_V0 + x) = 0x40u;
        mm4_anim_set(m, x, 0x89u);
        return;
    }
    if (t == 0x56u) {                                  /* $A5B2: the CMP's carry set */
        uint8_t y;
        set_routine(m, x, 0xA6D3u);
        R(0xE5) = (uint8_t)(R(0xE6) + R(0xE5) + 1u);
        y = (uint8_t)(R(0xE5) & 1u);
        R(O_VYSUB + x) = RD(0xA690u + y);
        R(O_VY + x) = RD(0xA692u + y);
        R(O_VXSUB + x) = 0xCCu;
        R(O_VX + x) = 0u;
        mm4_anim_set(m, x, 0x87u);
        return;
    }
    set_routine(m, x, 0xA705u);
    R(O_V2 + x) = 3u;
    mm4_anim_set(m, x, 0x88u);
}

/* $A649: going down (frame 1: 3 px lower); hidden at frame 3 for 64
 * frames, then up again ($A558), facing Mega Man. */
static void turret_hide(Mm4Machine *m, uint8_t x)
{
    if (R(O_V1 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V1 + x) != 0u) { return; }
        set_routine(m, x, 0xA558u);
        mm4_face_player(m, x);
        return;
    }
    if (R(O_TIMER + x) != 4u) { return; }
    if (R(O_FRAME + x) == 1u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 3u);
        return;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    R(O_BOX + x) = 0x80u;
    R(O_V1 + x) = 0x40u;
    mm4_anim_set(m, x, 0x86u);
}

/* $A69D (type $50): walks (probe $1D/$2A) 64 frames, turns to Mega Man,
 * three shots; a wall: down. */
static void turret_walk(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_vertical(m, x, 0x1Du)) { return; }
    if (!mm4_move_dir_x(m, x, 0x2Au)) {
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        turret_three(m, x);
    }
    turret_down(m, x);
}

/* $A6D3 (type $56): a hop (frames 1-3 in the air; landed: frame 4), at
 * frame 4's end down. */
static void turret_hop(Mm4Machine *m, uint8_t x)
{
    if ((R(O_FRAME + x) & 3u) != 0u) {
        if (mm4_move_vertical(m, x, 0x1Du)) {
            R(O_TIMER + x) = 0u;
            R(O_FRAME + x) = 4u;
            return;
        }
        R(O_TIMER + x) = 0u;
        (void)mm4_move_dir_x(m, x, 0x2Au);
        return;
    }
    if (R(O_FRAME + x) == 0u || R(O_TIMER + x) != 4u) { return; }
    turret_down(m, x);
}

/* $A705 (type $5C): a shot at Mega Man every 40 frames, three; then down. */
static void turret_shoot(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    R(0x0F) = x;
    R(0x0E) = 0u;
    mm4_face_player(m, x);
    mm4_turret_shots(m, x);
    if (--R(O_V2 + x) == 0u) {
        turret_down(m, x);
        return;
    }
    R(O_V0 + x) = 0x28u;
}

/* ---- type $46: the hopper ($3BB9F4) ------------------------------------------------------ */

/* $B9F4: crouched facing Mega Man, $1F frames; then a hop, long or short
 * (the random number; far by how far Mega Man is: $BA83), $BA4B. */
static void frog(Mm4Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    int c;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    c = (R(O_DIR + x) & 4u) != 0u;                     /* $F4F6's RORs */
    R(O_TIMER + x) = 0u;
    if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x1Fu; }
    if (--R(O_V0 + x) != 0u) { return; }
    if (((R(0xE5) + R(0xE7) + (c ? 1u : 0u)) & 1u) != 0u) {
        uint8_t d = mm4_dist_x(m, x, &c);
        for (y = 2u; y != 0u; --y) {
            if (d >= RD(0xBA83u + y)) { break; }
        }
    }
    R(O_VYSUB + x) = RD(0xBA8Cu + y);
    R(O_VY + x) = RD(0xBA8Fu + y);
    R(O_VXSUB + x) = RD(0xBA86u + y);
    R(O_VX + x) = RD(0xBA89u + y);
    set_routine(m, x, 0xBA4Bu);
    ++R(O_FRAME + x);
}

/* $BA4B: at frame 2 the jump (animation $1F: probe $32/$3C; landed,
 * animation $20), then crouched again ($3D frames). */
static void frog_jump(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x1Fu) {
        R(O_TIMER + x) = 0u;
        if (mm4_move_vertical(m, x, 0x32u)) {
            mm4_anim_set(m, x, 0x20u);
            return;
        }
        (void)mm4_move_dir_x(m, x, 0x3Cu);
        return;
    }
    if (R(O_FRAME + x) != 2u) { return; }
    set_routine(m, x, 0xB9F4u);
    R(O_V0 + x) = 0x3Du;
    mm4_anim_set(m, x, 0x1Fu);
}

/* ---- types $57-$5B: the light switches ($3DAD0C) ------------------------------------------- */

/* $ADF2: the lights on (its palette animation over): the screen's
 * attributes ($0670 = $7F; this screen: its cells $AE61 by $AE49 set to
 * $55 in $0640, and $1E: the row drawn). */
static void switch_lights(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (R(0x06F2) != 0u) { return; }
    y = R(O_XHI + x);
    R(0x0670u + y) = 0x7Fu;
    if (y != R(0xF9)) { return; }
    R(O_V1 + x) = 0u;
    R(0x00) = x;
    for (i = RD(0xAE49u + y); ; ++i) {
        y = RD(0xAE61u + i);
        if (y == 0u) { break; }
        R(0x0640u + y) = 0x55u;
    }
    R(0x1E) = 0xFFu;
}

/* $AD0C: touched: $57-$5A put up their screen's platforms (type $80,
 * animation $70, the old ones gone: $AE25 by $AE1C + 4 x the type); $5B
 * turns the lights on (the palette animation $8E, $ADD0).  Then its
 * frames' colours ($AE98), and the lights' attributes when done. */
static void light_switch(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) == 0u && !mm4_player_touch(m, x) && R(O_V0 + x) == 0u) {
        if (R(O_TYPE + x) == 0x5Bu) {                  /* $ADD0 */
            ++R(O_V0 + x);
            ++R(O_V1 + x);
            ++R(O_FRAME + x);
            R(0x06F2) = 0x8Eu;
            R(0x06FA) = 0u;
            R(0x06F6) = 0u;
            R(O_TIMER + x) = 0u;
            R(0x0670u + R(O_XHI + x)) = 0x70u;
            return;
        }
        R(0x02) = (uint8_t)(((R(O_TYPE + x) - 0x57u) << 2) + RD(0xAE1Cu + R(O_XHI + x)));
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_TYPE + y) != 0u && R(O_ANIM + y) == 0x70u) { mm4_slot_clear(m, y); }
        }
        for (;;) {                                     /* $AD4D */
            uint8_t i, more;
            if (mm4_free_slot_y(m, &y)) { goto shown; }
            mm4_spawn_at(m, x, y, 0x70u);
            R(O_FLAGS + y) |= 2u;
            R(O_TYPE + y) = 0x80u;
            R(O_BOX + y) = 2u;
            R(0x00) = x;
            i = R(0x02);
            R(O_XHI + y) = RD(0xAE25u + i);
            R(O_X + y) = RD(0xAE26u + i);
            R(O_Y + y) = RD(0xAE27u + i);
            more = RD(0xAE28u + i);
            R(0x02) = (uint8_t)(R(0x02) + 4u);
            if ((uint8_t)(more - 1u) & 0x80u) { break; }
        }
        ++R(O_V0 + x);
    }
shown:                                                 /* $AD91 */
    if (R(O_V0 + x) & 1u) {
        if (R(O_TYPE + x) != 0x5Bu) {
            y = (uint8_t)(R(O_FRAME + x) << 2);
            R(0x0619) = RD(0xAE98u + y);
            R(0x061A) = RD(0xAE99u + y);
            R(0x061B) = RD(0xAE9Au + y);
            R(0x18) = 0xFFu;
        }
        if (R(O_FRAME + x) != 2u) { return; }
        ++R(O_V0 + x);
    }
    R(O_TIMER + x) = 0u;                               /* $ADC5 */
    if (R(O_V1 + x) != 0u) { switch_lights(m, x); }
}

/* ---- type $6D: the flier that lands and shoots ($3BAD70) --------------------------------- */

/* $AD70: steering at Mega Man (every 8 frames, the flier's speeds $90AA);
 * over solid ground (probe $28's two columns) it drops ($ADC3). */
static void lander(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        mm4_move_dir_y_free(m, x);
        mm4_probe_row(m, x, 0x28u);
        if (!(R(0x45) & 0x10u) || !(R(0x46) & 0x10u)) {
            mm4_move_dir_x_free(m, x);
            return;
        }
        set_routine(m, x, 0xADC3u);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
        return;
    }
    R(O_V0 + x) = 8u;
    y = mm4_steer_player(m, x, NULL);
    R(O_VXSUB + x) = RD(0x90AAu + y);
    R(O_VX + x) = RD(0x90BAu + y);
    R(O_VYSUB + x) = RD(0x90CAu + y);
    R(O_VY + x) = RD(0x90DAu + y);
}

/* $ADC3: dropping (animation $9A, probe $29; landed $9B); at frame 6, set
 * up ($ADF1). */
static void lander_drop(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x9Au) {
        if (!mm4_move_vertical(m, x, 0x29u)) { return; }
        mm4_anim_set(m, x, 0x9Bu);
        return;
    }
    if (R(O_FRAME + x) != 6u) { return; }
    set_routine(m, x, 0xADF1u);
    R(O_V1 + x) = 0x1Fu;
    mm4_anim_set(m, x, 0x9Cu);
}

/* $ADF1: facing Mega Man; waiting (animation $9C) then aiming ($9D): at
 * frame 3 a shot (type $6E), at frame 8 waiting $50 frames. */
static void lander_shoot(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_ANIM + x) == 0x9Cu) {
        if (--R(O_V1 + x) != 0u) { return; }
        mm4_anim_set(m, x, 0x9Du);
        return;
    }
    if (R(O_FRAME + x) == 8u) {
        R(O_V1 + x) = 0x50u;
        mm4_anim_set(m, x, 0x9Cu);
        return;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x6Eu;
    R(O_BOX + y) = 0x8Fu;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 2u;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x33u);
    mm4_spawn_offset(m, x, y, 0x18u);
}

/* ---- type $8E: the bat ($3BAFEC) ------------------------------------------------------------ */

/* $AFEC: hanging, $3C or $B4 frames (the random number, the dispatch's
 * carry c in the SBC); then it wakes ($B01B, animation $6A). */
static void bat(Mm4Machine *m, uint8_t x, int c)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_BOX + x) = 0xC0u;
        set_routine(m, x, 0xB01Bu);
        mm4_anim_set(m, x, 0x6Au);
        return;
    }
    R(O_V0 + x) = ((uint8_t)(R(0xE6) - R(0xE5) - (c ? 0u : 1u)) & 1u) ? 0xB4u : 0x3Cu;
}

/* $B01B: flying at Mega Man (aimed every $79 frames: $B0B1-$B0C9); on
 * touching him, back up ($B07D). */
static void bat_fly(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) != 0x6Bu) {
        if (R(O_FRAME + x) != 2u) { return; }
        mm4_anim_set(m, x, 0x6Bu);
    }
    if (R(O_V1 + x) == 0u) {
        uint8_t y = mm4_aim_player(m, x);
        R(O_VXSUB + x) = RD(0xB0B1u + y);
        R(O_VX + x) = RD(0xB0C5u + y);
        R(O_VYSUB + x) = RD(0xB0B5u + y);
        R(O_VY + x) = RD(0xB0C9u + y);
        R(O_DIR + x) = RD(0xF796u + y);
        R(O_V1 + x) = 0x79u;
    }
    --R(O_V1 + x);
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (mm4_player_touch(m, x)) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 2u;
    set_routine(m, x, 0xB07Du);
}

/* $B07D: up to the ceiling (probe $3A), folding ($6C), hanging again. */
static void bat_up(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_up(m, x, 0x3Au)) { return; }
    if (R(O_ANIM + x) != 0x6Cu) { mm4_anim_set(m, x, 0x6Cu); }
    if (R(O_FRAME + x) != 2u) { return; }
    set_routine(m, x, 0xAFECu);
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    R(O_BOX + x) = 0x80u;
    mm4_anim_set(m, x, 0x69u);
}

/* ---- type $A1: the walker that charges ($3BB37E) ----------------------------------------- */

/* $B37E: walking (probe $08/$14, turning at walls); Mega Man within $30
 * px: 10 frames' pause, then the charge ($B3D9: faster, two turns). */
static void charger(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
        set_routine(m, x, 0xB3D9u);
        R(O_V3 + x) = 1u;
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 2u;
        R(O_BOX + x) = 0x8Du;
        R(O_V1 + x) = 0x20u;
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        mm4_anim_set(m, x, 0x68u);
        return;
    }
    if (!mm4_move_vertical(m, x, 8u)) { return; }
    if (mm4_move_dir_x(m, x, 0x14u)) { mm4_turn(m, x); return; }
    if (mm4_dist_x(m, x, &c) >= 0x30u) { return; }
    R(O_V0 + x) = 0x0Au;
}

static void charger_run(Mm4Machine *m, uint8_t x)
{
    if (R(O_V2 + x) != 0u) {
        if (--R(O_V2 + x) != 0u) { return; }
        R(O_V1 + x) = 0x20u;
        mm4_turn(m, x);
    }
    if (!mm4_move_vertical(m, x, 8u)) { return; }      /* $B3EB */
    if (mm4_move_dir_x(m, x, 0x14u)) { mm4_turn(m, x); return; }
    if (--R(O_V1 + x) != 0u) { return; }
    if (!(--R(O_V3 + x) & 0x80u)) {
        R(O_V2 + x) = 0x1Eu;
        return;
    }
    set_routine(m, x, 0xB37Eu);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 1u;
    R(O_BOX + x) = 0xCDu;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    mm4_anim_set(m, x, 0x67u);
}

/* ---- type $B0: the shooter behind a shield ($3BB598) ------------------------------------- */

static void shield(Mm4Machine *m, uint8_t x)
{
    mm4_face_dir(m, x);
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
    }
    ++R(O_FRAME + x);
    R(O_BOX + x) = 0xC0u;
    set_routine(m, x, 0xB5BDu);
}

/* $B5BD: open: at frame 1 a shot (type $B1), frame 3 closed again for
 * $3C or $5A frames (the random number, the CMP's carry). */
static void shield_open(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_TIMER + x) != 6u) { return; }
    if (R(O_FRAME + x) == 1u) {
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0xB1u;
        R(O_BOX + y) = 0x8Fu;
        R(O_HP + y) = 0u;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x39u);
        mm4_spawn_offset(m, x, y, 8u);
        R(O_VXSUB + y) = 0x80u;
        R(O_VX + y) = 1u;
        return;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    R(O_V0 + x) = RD(0xB61Du + ((R(0xE7) + R(0xE5) + 1u) & 1u));
    set_routine(m, x, 0xB598u);
    R(O_BOX + x) = 0x80u;
}

/* ---- Drill Man (type $7E, $38B045) ---------------------------------------------------------- */

/* $B055: move Y: its animation ($B28F), the routine by the animation's
 * low bits ($B2A7/$B2AB): walking and drills ($B06E), a jump at Mega Man
 * ($B104), down into the ground ($B146). */
static void drill_move(Mm4Machine *m, uint8_t x, uint8_t y)
{
    mm4_anim_set(m, x, RD(0xB28Fu + y));
    y = (uint8_t)(R(O_ANIM + x) & 3u);
    R(O_RLO + x) = RD(0xB2A7u + y);
    R(O_RHI + x) = RD(0xB2ABu + y);
}

static void drill_man(Mm4Machine *m, uint8_t x)
{
    R(0xEF) = 0xB8u;
    drill_move(m, x, 1u);
}

/* $B26D: facing Mega Man, 30 frames' rest ($B04D, animation $29). */
static void drill_rest(Mm4Machine *m, uint8_t x)
{
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(O_V1 + x) = 0u;
    R(O_V2 + x) = 0u;
    set_routine(m, x, 0xB04Du);
    R(O_V0 + x) = 0x1Eu;
    mm4_anim_set(m, x, 0x29u);
}

/* $B04D: resting; then the next move ($B71E: facing, $B724). */
static void drill_wait(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    drill_move(m, x, mm4_boss_pick(m, x, (R(O_DIR + x) & 4u) != 0u));
}

/* $B087: walking $2A frames (a wall: rest), turned to Mega Man, a drill
 * (type $7F) at frame 1, back the old way $1A frames at frame 3. */
static void drill_walk(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V1 + x) != 0u) {
        if (--R(O_V1 + x) != 0u) {
            if (mm4_move_dir_x(m, x, 0x32u)) { drill_rest(m, x); }
            return;
        }
        R(O_V2 + x) = R(O_DIR + x);
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        mm4_anim_set(m, x, 0x31u);
        return;
    }
    if (R(O_FRAME + x) == 3u) {
        R(O_DIR + x) = R(O_V2 + x);
        mm4_face_dir(m, x);
        R(O_V1 + x) = 0x1Au;
        mm4_anim_set(m, x, 0x30u);
        return;
    }
    if (R(O_FRAME + x) != 1u) { return; }
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x4Au);
    mm4_spawn_offset(m, x, y, 0x33u);
    R(O_TYPE + y) = 0x7Fu;
    R(O_BOX + y) = 0xC0u;
    R(O_HP + y) = 1u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 4u;
    R(O_V0 + y) = 0x10u;
}

static void drill_walk_start(Mm4Machine *m, uint8_t x)
{
    R(O_VXSUB + x) = 0x80u;
    R(O_VX + x) = 1u;
    R(O_V1 + x) = 0x2Au;
    set_routine(m, x, 0xB087u);
    drill_walk(m, x);
}

/* $B137: the jump: landed, rest. */
static void drill_air(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_vertical(m, x, 0x0Au)) {
        drill_rest(m, x);
        return;
    }
    (void)mm4_move_dir_x(m, x, 0x32u);
}

/* $B104: a jump at Mega Man: across (the distance + $20) / $37, 6.EE up. */
static void drill_jump(Mm4Machine *m, uint8_t x)
{
    int c;
    R(0x01) = (uint8_t)(mm4_dist_x(m, x, &c) + 0x20u);
    R(0x03) = 0x37u;
    R(0x00) = 0u;
    R(0x02) = 0u;
    mm4_divide16(m, x);
    R(O_VXSUB + x) = R(0x04);
    R(O_VX + x) = R(0x05);
    set_routine(m, x, 0xB137u);
    R(O_VYSUB + x) = 0xEEu;
    R(O_VY + x) = 6u;
    drill_air(m, x);
}

/* $B1AB: dirt (type $82, animation $2B) where he digs. */
static void drill_dirt(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_spawn_at(m, x, y, 0x2Bu);
    R(O_TYPE + y) = 0x82u;
    R(O_BOX + y) = 0u;
    R(O_HP + y) = 0u;
    R(O_V0 + y) = 2u;
}

/* $B16B: the hop into the ground: animations $2C-$2E as he rises and
 * falls; landed, the dirt, and down ($B1C8). */
static void drill_dive(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_ANIM + x);
    if (a == 0x2Du) {
        if (R(O_FRAME + x) != 0u) { mm4_anim_set(m, x, 0x2Eu); }
    } else if (a < 0x2Du) {
        if (R(O_VY + x) & 0x80u) { mm4_anim_set(m, x, 0x2Du); }
    }
    if (!mm4_move_vertical(m, x, 0x0Cu)) { return; }   /* $B18B */
    set_routine(m, x, 0xB1C8u);
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 1u;
    R(O_V3 + x) = 0x10u;
    drill_dirt(m, x);
}

/* $B146: at frame 2 of $2A, the hop up (4.E5, box $B6). */
static void drill_dig(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 2u) { return; }
    mm4_anim_set(m, x, 0x2Cu);
    R(O_BOX + x) = 0xB6u;
    R(O_VYSUB + x) = 0xE5u;
    R(O_VY + x) = 4u;
    set_routine(m, x, 0xB16Bu);
    drill_dive(m, x);
}

/* $B1C8: 16 frames, then sinking to $D0; under, $D2 frames ($B1F4). */
static void drill_sink(Mm4Machine *m, uint8_t x)
{
    if (R(O_V3 + x) != 0u && --R(O_V3 + x) != 0u) { return; }
    mm4_add_vy(m, x);
    if (R(O_Y + x) <= 0xD0u) { return; }
    R(O_Y + x) = 0xD0u;
    set_routine(m, x, 0xB1F4u);
    R(O_BOX + x) = 0u;
    R(O_V1 + x) = 0xD2u;
}

/* $B23C: up out of the ground: rising ($2C, then $2A falling; $2A's
 * frame 1: $2F), landed: rest. */
static void drill_rise(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_ANIM + x);
    if (a == 0x2Au) {
        if (R(O_FRAME + x) == 0u) { return; }
        mm4_anim_set(m, x, 0x2Fu);
    } else if (a == 0x2Cu && (R(O_VY + x) & 0x80u)) {
        mm4_anim_set(m, x, 0x2Au);
    }
    if (!(R(O_VY + x) & 0x80u)) {                      /* $B25E */
        (void)mm4_move_y_free(m, x);
        return;
    }
    if (!mm4_move_vertical(m, x, 0x0Au)) { return; }
    drill_rest(m, x);
}

/* $B1F4: under; 30 frames before the end, where Mega Man is (X kept
 * within $20-$E0); at the end up there ($B23C: 6.52 up, box $F6). */
static void drill_under(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V1 + x) != 0u) {
        uint8_t a;
        if (R(O_V1 + x) != 0x1Eu) { return; }
        a = 0x20u;
        if (R(O_X) > 0x20u) {
            a = 0xE0u;
            if (R(O_X) <= 0xE0u) { a = R(O_X); }
        }
        R(O_V2 + x) = a;
        return;
    }
    set_routine(m, x, 0xB23Cu);
    R(O_X + x) = R(O_V2 + x);
    R(O_VYSUB + x) = 0x52u;
    R(O_VY + x) = 6u;
    mm4_anim_set(m, x, 0x2Cu);
    R(O_BOX + x) = 0xF6u;
    drill_dirt(m, x);
    drill_rise(m, x);
}

/* $B2AF (type $7F): his drill: every 20 frames it may burst (the random
 * number, the dispatch's carry c in); a wall: it bursts (type $83). */
static void drill_drill(Mm4Machine *m, uint8_t x, int c)
{
    if (--R(O_V0 + x) == 0u) {
        if (((R(0xE5) + R(0xE6) + (c ? 1u : 0u)) & 3u) == 0u) { goto burst; }
        R(O_V0 + x) = 0x14u;
    }
    if (!mm4_move_dir_x(m, x, 0x0Eu)) { return; }
burst:
    mm4_slot_gone(m, x);
    R(O_TYPE + x) = 0x83u;
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    mm4_anim_set(m, x, 0x62u);
    R(O_BOX + x) = 0x94u;
}

/* $B2E3 (type $82): the dirt: three clods (type $CC, $B32A/$B32D) 8
 * frames apart; then gone. */
static void drill_clods(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (R(O_V1 + x) != 0u && --R(O_V1 + x) != 0u) { return; }
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_spawn_at(m, x, y, 0x2Bu);
    R(O_TYPE + y) = 0xCCu;
    R(O_BOX + y) = 0u;
    i = R(O_V0 + x);
    R(O_X + y) = (uint8_t)(R(O_X + y) + RD(0xB32Au + i));
    R(O_Y + y) = (uint8_t)(0xC0u - RD(0xB32Du + i));
    R(O_V1 + x) = 8u;
    if (!(--R(O_V0 + x) & 0x80u)) { return; }
    mm4_slot_gone(m, x);
}

int mm4_routine_drill(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3A9000u: flier(m, x, c); return 1;
    case 0x3A9063u: flier_steer(m, x); return 1;
    case 0x3A90EAu: mm4_move_dir_y_free(m, x); return 1;     /* type $11: its bomb */
    case 0x3BA1DEu: rock_dropper(m, x); return 1;
    case 0x3BA223u: rock(m, x); return 1;
    case 0x3BA29Fu: rock_piece(m, x); return 1;
    case 0x3BA558u: turret(m, x); return 1;
    case 0x3BA649u: turret_hide(m, x); return 1;
    case 0x3BA69Du: turret_walk(m, x); return 1;
    case 0x3BA6CDu: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $51: its shot */
    case 0x3BA6D3u: turret_hop(m, x); return 1;
    case 0x3BA705u: turret_shoot(m, x); return 1;
    case 0x3BB9F4u: frog(m, x); return 1;
    case 0x3BBA4Bu: frog_jump(m, x); return 1;
    case 0x3DAD0Cu: light_switch(m, x); return 1;
    case 0x3BAD6Au: mm4_move_dir_x_free(m, x); (void)mm4_move_y_free(m, x); return 1;   /* type $6A */
    case 0x3BAD70u: lander(m, x); return 1;
    case 0x3BADC3u: lander_drop(m, x); return 1;
    case 0x3BADF1u: lander_shoot(m, x); return 1;
    case 0x3BAFECu: bat(m, x, c); return 1;
    case 0x3BB01Bu: bat_fly(m, x); return 1;
    case 0x3BB07Du: bat_up(m, x); return 1;
    case 0x3BB37Eu: charger(m, x); return 1;
    case 0x3BB3D9u: charger_run(m, x); return 1;
    case 0x3BB598u: shield(m, x); return 1;
    case 0x3BB5BDu: shield_open(m, x); return 1;
    case 0x3BB61Fu: mm4_move_dir_x_free(m, x); return 1;     /* type $B1: its shot */
    case 0x38B045u: drill_man(m, x); return 1;
    case 0x38B04Du: drill_wait(m, x); return 1;
    case 0x38B06Eu: drill_walk_start(m, x); return 1;
    case 0x38B087u: drill_walk(m, x); return 1;
    case 0x38B104u: drill_jump(m, x); return 1;
    case 0x38B137u: drill_air(m, x); return 1;
    case 0x38B146u: drill_dig(m, x); return 1;
    case 0x38B16Bu: drill_dive(m, x); return 1;
    case 0x38B1C8u: drill_sink(m, x); return 1;
    case 0x38B1F4u: drill_under(m, x); return 1;
    case 0x38B23Cu: drill_rise(m, x); return 1;
    case 0x38B2AFu: drill_drill(m, x, c); return 1;
    case 0x38B2E3u: drill_clods(m, x); return 1;
    default: return 0;
    }
}
