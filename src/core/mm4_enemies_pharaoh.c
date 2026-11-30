/* mm4_enemies_pharaoh.c -- the enemies of Pharaoh Man's stage ($22 = 3)
 * and Pharaoh Man, transcribed from banks $3A/$3B and $38
 * (docs/MM456_PORT_PLAN.md, P5). */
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

/* ---- type $12: the cart that carries Mega Man ($3A90ED) ------------------------------------- */

/* $91A7: a shot or its dust, $0E the kind ($919E-$91A6: offset, animation,
 * type $80/$39; $0420 = $0E), 2 px a frame. */
static void cart_shot(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_BOX + y) = 0x8Fu;
    R(O_HP + y) = 0u;
    i = R(0x0E);
    R(O_DIR + y) = i;
    R(O_TYPE + y) = RD(0x91A4u + i);
    R(0x10) = RD(0x919Eu + i);
    mm4_spawn_offset(m, x, y, RD(0x91A1u + i));
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 2u;
}

/* $90ED: waiting (stood on -- the touch a pixel higher -- it starts,
 * $9124); at its frame 3, shots both ways. */
static void cart(Mm4Machine *m, uint8_t x)
{
    int c;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    if (!c) {
        set_routine(m, x, 0x9124u);
        R(O_V0 + x) = 0x0Eu;
        mm4_anim_set(m, x, 8u);
        return;
    }
    if (R(O_FRAME + x) != 3u || R(O_TIMER + x) != 0u) { return; }
    R(0x0E) = 2u;
    do {
        cart_shot(m, x);
    } while (--R(0x0E) != 0u);
}

/* $9124: a bounce ($0E frames: down, the dust at 8, then up), then off
 * to the right ($9155). */
static void cart_start(Mm4Machine *m, uint8_t x)
{
    uint8_t a = --R(O_V0 + x);
    if (a == 0u) {
        set_routine(m, x, 0x9155u);
        R(O_DIR + x) = 1u;
        return;
    }
    if (a < 8u) {
        --R(O_Y + x);
        mm4_anim_set(m, x, 6u);
        return;
    }
    if (a == 8u) {
        R(0x0E) = 0u;
        cart_shot(m, x);
    }
    ++R(O_Y + x);
}

/* $9155: rolling (probe $13/$14), Mega Man carried when on it ($0480:
 * the touch's carry); a wall: it bursts (type $80, animation $62). */
static void cart_roll(Mm4Machine *m, uint8_t x)
{
    int c;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    ++R(O_Y + x);
    R(O_V1 + x) = c ? 1u : 0u;
    c = mm4_move_vertical(m, x, 0x13u);
    if (R(O_V1 + x) == 0u) {
        R(0x0378) = (uint8_t)(R(O_Y + x) - 0x17u);
        mm4_carry_player_y(m, x);
    }
    if (!c) { return; }
    if (R(O_V1 + x) == 0u) { mm4_carry_player(m, x); }
    if (!mm4_move_dir_x(m, x, 0x14u)) { return; }
    R(O_TYPE + x) = 0x80u;
    R(O_RHI + x) = 0u;
    mm4_anim_set(m, x, 0x62u);
}

/* ---- type $15: the sand that spits ($3A93AF) ------------------------------------------------ */

/* $93AF: time running, every $22C frames a hopper (type $14) up out of
 * the sand ($D8), 1 or 2 px across (the random number). */
static void sand(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if ((R(0x013C) | R(0x013D)) != 0u) { return; }
    if (R(O_V1 + x) != 0u) {
        unsigned s = (unsigned)R(O_V0 + x) - 1u;
        R(O_V0 + x) = (uint8_t)s;
        R(O_V1 + x) = (uint8_t)(R(O_V1 + x) - ((s >> 8) & 1u));
        if (R(O_V1 + x) != 0u) { return; }
    }
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x14u;
    mm4_spawn_at(m, x, y, 0x15u);
    R(O_FLAGS + y) |= 0x20u;
    R(O_Y + y) = 0xD8u;
    R(O_BOX + y) = 0x95u;
    R(O_HP + y) = 4u;
    R(O_DIR + y) = 8u;
    R(O_VYSUB + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VY + y) = 1u;
    R(O_VX + y) = 1u;
    R(O_V1 + y) = 3u;
    R(O_VX + y) = (uint8_t)(((R(0xE7) + R(0xE4)) & 1u) + R(O_VX + y));   /* the carry clear ($FB6C) */
    R(O_V1 + x) = 2u;
    R(O_V0 + x) = 0x2Cu;
}

/* $949B: its sand trail: 3 puffs (type $80, animation $48) 8 frames apart
 * ($94DC/$94DF). */
static void sand_trail(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (R(O_V1 + x) == 0u) { return; }
    if (R(O_V2 + x) != 0u) {
        --R(O_V2 + x);
        return;
    }
    --R(O_V1 + x);
    R(O_V2 + x) = 8u;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x80u;
    mm4_spawn_at(m, x, y, 0x48u);
    i = R(O_V1 + x);
    R(O_Y + y) = (uint8_t)(0xC0u - RD(0x94DCu + i));
    R(O_X + y) = (uint8_t)(R(O_X + y) + RD(0x94DFu + i));
}

/* $9470: hopping along (probe $14) its $04B0 frames; a wall or the time
 * up: back down into the sand ($942B). */
static void sand_hop(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_dir_x(m, x, 0x14u) && --R(O_V3 + x) != 0u) { return; }
    R(O_DIR + x) = 4u;
    set_routine(m, x, 0x942Bu);
    R(O_V1 + x) = 3u;
    R(O_BOX + x) = 0x95u;
    mm4_anim_set(m, x, 0x15u);
}

/* $942B (type $14): up out of the sand to $B0 (then hopping: facing Mega
 * Man, $94E2 frames by the random number), or down into it to $D0 (gone). */
static void sand_rise(Mm4Machine *m, uint8_t x)
{
    sand_trail(m, x);
    mm4_move_dir_y_free(m, x);
    if (!(R(O_DIR + x) & 8u)) {
        if (R(O_Y + x) < 0xD0u) { return; }
        mm4_slot_gone(m, x);
        return;
    }
    if (R(O_Y + x) >= 0xB0u) { return; }
    set_routine(m, x, 0x9470u);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(O_V3 + x) = RD(0x94E2u + ((R(0xE6) + R(0xE4) + ((R(O_DIR + x) >> 2) & 1u)) & 3u));
    mm4_anim_set(m, x, 0x14u);
    R(O_BOX + x) = 0xD5u;
    sand_hop(m, x);
}

/* ---- type $33: the bird that drops eggs ($3A9CA2) -------------------------------------------- */

/* $9D48: its speed by its way ($9D65/$9D67). */
static void bird_speed(Mm4Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)(R(O_DIR + x) & 1u);
    R(O_VXSUB + x) = RD(0x9D65u + y);
    R(O_VX + x) = RD(0x9D67u + y);
}

/* $9CB7: flying across; at the screen's edge it turns (twice at most);
 * after $28 frames a volley of 1-3 eggs (type $34; the random number, c
 * the carry of the edge's compares), then every $3C frames. */
static void bird_fly(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    mm4_move_dir_x_free(m, x);
    y = (uint8_t)(R(O_X + x) - R(0xFC));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: it turns at the wide view's edges */
        long wl, wr, rel = ((long)R(O_XHI + x) * 256L + R(O_X + x)) - ((long)R(0xF9) * 256L + R(0xFC));
        mm4_wide_edges(m, &wl, &wr);
        if (rel >= 256L + wr - 16L) { y = 0xFFu; }
        else if (rel < -wl + 16L) { y = 0u; }
        else if (rel < 0x10L) { y = 0x10u; }
        else if (rel > 0xEFL) { y = 0xEFu; }
        else { y = (uint8_t)rel; }
    }
    if (R(O_DIR + x) & 1u) {
        c = y >= 0xF0u;
        if (!c) { goto on; }
    } else {
        c = y >= 0x10u;
        if (c) { goto on; }
    }                                                  /* $9CD3 */
    c = R(O_V3 + x) >= 2u;
    if (R(O_V3 + x) != 2u) {
        ++R(O_V3 + x);
        mm4_turn(m, x);
        bird_speed(m, x);
    }
on:                                                    /* $9CE3 */
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(0xE6) = (uint8_t)(R(0xE6) + R(0xE5) + (c ? 1u : 0u));
        R(O_V1 + x) = RD(0x9D5Bu + (R(0xE6) & 7u));
    } else if (--R(O_V2 + x) != 0u) {
        return;
    }
    R(0x0F) = x;                                       /* $9D03 */
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x34u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 2u;
    mm4_spawn_at(m, x, y, 0x57u);
    R(O_Y + y) = (uint8_t)(R(O_Y + y) + 0x0Cu);
    R(O_DIR + y) = 4u;
    R(O_BOX + y) = 0x8Fu;
    R(O_V2 + x) = RD(0x9D63u + (R(O_DIR + x) & 1u));
    if (--R(O_V1 + x) != 0u) { return; }
    R(O_V0 + x) = 0x3Cu;
}

static void bird(Mm4Machine *m, uint8_t x)
{
    mm4_face_player(m, x);
    bird_speed(m, x);
    R(O_V0 + x) = 0x28u;
    set_routine(m, x, 0x9CB7u);
    bird_fly(m, x);
}

/* ---- type $9A: the mummy's head ($3BB198) ------------------------------------------------- */

/* $B198: hidden till Mega Man is within 128 px; it rises (to frame 6),
 * then $B1D7. */
static void mummy(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    if (R(O_FLAGS + x) & 4u) {
        if (mm4_dist_x(m, x, &c) >= 0x80u) { return; }
        R(O_FLAGS + x) &= 0xFBu;
        R(O_BOX + x) = 0xD5u;
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_FRAME + x) < 6u) { return; }
    set_routine(m, x, 0xB1D7u);
}

/* $B1D7: facing Mega Man; at frame $15 a shot at him (type $9B, one of 8
 * ways: $B27D-$B295), at $1F 64 frames' pause, at $26 hidden again for 30. */
static void mummy_up(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_V1 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V1 + x) != 0u) { return; }
        ++R(O_FRAME + x);
    }
    if (R(O_TIMER + x) != 0u) { return; }
    switch (R(O_FRAME + x)) {
    case 0x15u:
        y = mm4_aim_player(m, x);
        R(0x0E) = (uint8_t)(y >> 1);
        R(O_DIR + x) |= (uint8_t)(RD(0xF796u + y) & 0x0Cu);
        R(0x0F) = x;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x9Bu;
        R(O_BOX + y) = 0x8Eu;
        R(O_HP + y) = 3u;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x33u);
        mm4_spawn_offset(m, x, y, 0x99u);
        i = R(0x0E);
        R(O_VYSUB + y) = RD(0xB28Du + i);
        R(O_VY + y) = RD(0xB295u + i);
        R(O_VXSUB + y) = RD(0xB27Du + i);
        R(O_VX + y) = RD(0xB285u + i);
        return;
    case 0x1Fu:
        R(O_V1 + x) = 0x40u;
        return;
    case 0x26u:
        R(O_FLAGS + x) |= 4u;
        R(O_BOX + x) = 0x95u;
        set_routine(m, x, 0xB198u);
        R(O_V0 + x) = 0x1Eu;
        return;
    default:
        return;
    }
}

/* ---- Pharaoh Man (type $84, $38B330) ----------------------------------------------------- */

/* $B352: move Y ($B516-$B528): 0 the big shot ($B387), 1 a jump at Mega
 * Man ($B3C9), 2 two jumps ($B3F8). */
static void pharaoh_move(Mm4Machine *m, uint8_t x, uint8_t y)
{
    mm4_anim_set(m, x, RD(0xB516u + y));
    R(O_RLO + x) = RD(0xB519u + y);
    R(O_RHI + x) = RD(0xB51Cu + y);
    R(O_VYSUB + x) = RD(0xB51Fu + y);
    R(O_VY + x) = RD(0xB522u + y);
    R(O_V1 + x) = RD(0xB525u + y);
    R(O_V2 + x) = RD(0xB528u + y);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 2u;
}

static void pharaoh(Mm4Machine *m, uint8_t x)
{
    R(O_V3 + x) = 2u;
    pharaoh_move(m, x, 2u);
}

/* $B33A: resting, facing Mega Man; then the next move ($B71E, $B4FE). */
static void pharaoh_rest(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(O_V3 + x) = R(O_DIR + x);
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    y = mm4_boss_pick(m, x, (R(O_DIR + x) & 4u) != 0u);
    pharaoh_move(m, x, RD(0xB4FEu + y));
}

/* $B417: 30 frames' rest ($B33A, animation $39). */
static void pharaoh_stop(Mm4Machine *m, uint8_t x)
{
    set_routine(m, x, 0xB33Au);
    R(O_V0 + x) = 0x1Eu;
    R(O_V1 + x) = 0u;
    R(O_V2 + x) = 0u;
    mm4_anim_set(m, x, 0x39u);
}

/* $B387: the big shot (type $85) at frame $12, done at $15. */
static void pharaoh_big(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_FRAME + x) == 0x15u) { pharaoh_stop(m, x); return; }
    if (R(O_FRAME + x) != 0x12u) { return; }
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x85u;
    R(O_BOX + y) = 0x91u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 6u;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x2Bu);
    mm4_spawn_offset(m, x, y, 0x3Fu);
}

/* $B476: in the air (odd animations), turned to Mega Man: the animation
 * flipped between $3B and $3D, the way kept. */
static void pharaoh_turn(Mm4Machine *m, uint8_t x)
{
    if (!(R(O_ANIM + x) & 1u)) { return; }
    R(0x00) = R(O_DIR + x);
    R(0x01) = R(O_V3 + x);
    mm4_face_player(m, x);
    R(O_V3 + x) = R(O_DIR + x);
    if (R(O_DIR + x) != R(0x01)) { R(O_ANIM + x) = R(O_ANIM + x) == 0x3Du ? 0x3Bu : 0x3Du; }
    R(O_DIR + x) = R(0x00);
}

/* $B4A6: a small shot (type $86) aimed at Mega Man at 4 px a frame
 * ($FB8C), from his hand by the animation. */
static void pharaoh_small(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x0F) = x;
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x86u;
    R(O_BOX + y) = 0x8Fu;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x0D) = (uint8_t)(R(O_ANIM + x) & 3u);
    if (R(0x0D) != 0u) { R(O_DIR + y) ^= 3u; }
    R(0x10) = (uint8_t)((R(O_DIR + y) & 1u) + R(0x0D) + 0x4Cu);
    mm4_spawn_offset(m, x, y, 0x40u);
    R(0x02) = 0u;
    R(0x03) = 4u;
    mm4_aim_speed(m, y);
    R(O_DIR + y) = (uint8_t)((R(0x0C) & 0x0Cu) | R(O_DIR + y));
}

/* $B3F8: a jump ($0480 frames of the rising animation, then falling's);
 * landed, another (4.E5) or rest; the second shot in the air at frame 2. */
static void pharaoh_air(Mm4Machine *m, uint8_t x)
{
    pharaoh_turn(m, x);
    if (mm4_move_vertical(m, x, 0x0Au)) {
        if (--R(O_V2 + x) == 0u) { pharaoh_stop(m, x); return; }
        R(O_VYSUB + x) = 0xE5u;
        R(O_VY + x) = 4u;
        R(O_V1 + x) = 0x10u;
        return;
    }
    if (mm4_move_dir_x(m, x, 0x32u)) {                 /* $B433 */
        R(O_V2 + x) = 1u;
    } else if (R(O_V1 + x) != 0u && --R(O_V1 + x) == 0u) {
        ++R(O_ANIM + x);
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_ANIM + x) & 1u) { return; }                /* $B455 */
    if (R(O_FRAME + x) == 4u) {
        --R(O_ANIM + x);
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_FRAME + x) != 2u) { return; }
    pharaoh_small(m, x);
}

/* $B3C9: at Mega Man: across by the distance / $32 (the rising
 * animation's time 0 if he is within 128 px). */
static void pharaoh_leap(Mm4Machine *m, uint8_t x)
{
    int c;
    R(0x01) = mm4_dist_x(m, x, &c);
    if (R(0x01) < 0x80u) { R(O_V1 + x) = 0u; }
    R(0x03) = 0x32u;
    R(0x00) = 0u;
    R(0x02) = 0u;
    mm4_divide16(m, x);
    R(O_VXSUB + x) = R(0x04);
    R(O_VX + x) = R(0x05);
    set_routine(m, x, 0xB3F8u);
    pharaoh_air(m, x);
}

int mm4_routine_pharaoh(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3A90EDu: cart(m, x); return 1;
    case 0x3A9124u: cart_start(m, x); return 1;
    case 0x3A9155u: cart_roll(m, x); return 1;
    case 0x3A91DCu: mm4_move_dir_x_free(m, x); return 1;     /* type $39: its shot */
    case 0x3A93AFu: sand(m, x); return 1;
    case 0x3A942Bu: sand_rise(m, x); return 1;
    case 0x3A9470u: sand_hop(m, x); return 1;
    case 0x3A9CA2u: bird(m, x); return 1;
    case 0x3A9CB7u: bird_fly(m, x); return 1;
    case 0x3A9D69u: mm4_move_dir_y_free(m, x); return 1;     /* type $34: its egg */
    case 0x3BB198u: mummy(m, x); return 1;
    case 0x3BB1D7u: mummy_up(m, x); return 1;
    case 0x3BB29Du: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $9B */
    case 0x38B330u: pharaoh(m, x); return 1;
    case 0x38B33Au: pharaoh_rest(m, x); return 1;
    case 0x38B387u: pharaoh_big(m, x); return 1;
    case 0x38B3C9u: pharaoh_leap(m, x); return 1;
    case 0x38B3F8u: pharaoh_air(m, x); return 1;
    case 0x38B52Bu: mm4_move_dir_x_free(m, x); return 1;     /* type $85 */
    case 0x38B52Eu:                                          /* type $86 */
        mm4_move_dir_x_free(m, x);
        mm4_move_dir_y_free(m, x);
        if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
        return 1;
    default: return 0;
    }
}
