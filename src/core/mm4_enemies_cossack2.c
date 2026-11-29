/* mm4_enemies_cossack2.c -- the enemies and bosses of Dr. Cossack's castle, stages 3-4 ($22 = $0A, $0B),
 * transcribed from banks $35/$38/$3B/$3D (docs/MM456_PORT_PLAN.md, P6).
 *
 * Stage $0A: the shutter (type $45), the lift (type $5D), the wall
 * crawler (type $78) and the boss (type $9E: the shutters open, it slides
 * in and fires; beaten (type $49), its second form (type $A2) comes in from
 * the other side and runs round the room's edges; beaten (type $4A), the
 * victory).  Stage $0B: Dr. Cossack's machine (type $92): it grabs Mega Man;
 * brought down to 2 of energy it retreats, and falls once the scene
 * (Proto Man, state $0D's type $A4) has set its animation $76 -- its $6C
 * hands over to the scenes.
 *
 * Mega Man's states these stages use ($10 walked in, $0C held by the
 * machine, $0D after it) are here too (mm4_player_state_cossack), for
 * mm4_player.c's switch. */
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
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
#define O_V5      0x04E0u
#define O_V6      0x04F8u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u
#define O_FLASH   0x05B8u

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* A + M + c into A, the carry out in *c (the 6502's ADC). */
static uint8_t adc(uint8_t a, uint8_t v, int *c)
{
    unsigned s = (unsigned)a + v + (*c ? 1u : 0u);
    *c = s > 0xFFu;
    return (uint8_t)s;
}

/* $3FFD9C: the boss's music ($11; $45 in stage $0F) unless on already,
 * and Mega Man held (state 9, $0146 = the boss's slot) once he stands.
 * Returns A. */
static uint8_t music_hold(Mm4Machine *m, uint8_t x)
{
    uint8_t id = R(0x22) == 0x0Fu ? 0x45u : 0x11u;
    if (id != R(0xD9)) { mm4_music_x(m, id, x); }
    if (R(0x30) == 9u || R(0x30) != 0u) { return R(0x30); }
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0x30) = 9u;
    R(0x0146) = x;
    return 9u;
}

/* $3FFDDE: slots 4-1 cleared. */
static void clear_1_4(Mm4Machine *m)
{
    uint8_t y;
    for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
}

/* $35AE7C (music: the music off first) / $35AE81: his sound, 16 pieces
 * (type $2E, animation $19) flying from slot $17 ($AF94..: in stage $0F
 * twice as fast). */
static void pieces(Mm4Machine *m, uint8_t x, int music)
{
    if (music) { mm4_music_x(m, 0xF0u, x); }
    mm4_sfx_x(m, 0x25u, x);
    R(0x10) = x;
    R(0x11) = 0x0Fu;
    for (;;) {
        uint8_t y, k;
        if (mm4_free_slot_y4(m, &y)) { break; }
        mm4_spawn_at(m, 0x17u, y, 0x19u);
        R(O_FLAGS + y) = 0x90u;
        R(O_TYPE + y) = 0x2Eu;
        R(O_BOX + y) = 0u;
        k = R(0x11);
        R(O_VXSUB + y) = RD(0xAF94u + k);
        R(O_VX + y) = RD(0xAFA4u + k);
        R(O_VYSUB + y) = RD(0xAFB4u + k);
        R(O_VY + y) = RD(0xAFC4u + k);
        if (R(0x22) == 0x0Fu) {
            unsigned s = (unsigned)R(O_VXSUB + y) << 1;
            R(O_VXSUB + y) = (uint8_t)s;
            R(O_VX + y) = (uint8_t)((R(O_VX + y) << 1) | (s >> 8));
            s = (unsigned)R(O_VYSUB + y) << 1;
            R(O_VYSUB + y) = (uint8_t)s;
            R(O_VY + y) = (uint8_t)((R(O_VY + y) << 1) | (s >> 8));
        }
        if ((int8_t)--R(0x11) < 0) { break; }
    }
}

/* ---- type $45: the boss room's shutter ($35B32C) --------------------------------------------- */

/* $B354: $0468 frames, then animation $AC, falling ($F2A7) to $D0: gone
 * (type $80, animation $62, drawn). */
static void shutter_fall(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_anim_set(m, x, 0xACu);
    }
    (void)mm4_move_y_free(m, x);                       /* $B363 */
    if (R(O_Y + x) < 0xD0u) { return; }
    mm4_slot_gone(m, x);
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x80u;
    R(O_FLAGS + x) &= 0xFBu;
}

/* $B32C: once Mega Man is at X $40: its tiles ($B480, $43 bytes into the
 * buffer $0780), animation $AB, $1F frames. */
static void shutter(Mm4Machine *m, uint8_t x)
{
    int y;
    if (R(0x0330) != 0x40u) { return; }
    for (y = 0x42; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0xB480u + (unsigned)y); }
    R(0x19) = 0xFFu;
    set_routine(m, x, 0xB354u);
    R(O_V0 + x) = 0x1Fu;
    mm4_anim_set(m, x, 0xABu);
    shutter_fall(m, x);
}

/* ---- type $5D: the lift that rises under Mega Man ($35B383) ---------------------------------- */

/* $B3E1: Mega Man on it: touching one pixel up, his box as animation 1's.
 * Carry: not. */
static int lift_touch(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(O_Y + x), a = R(O_ANIM);
    int c;
    --R(O_Y + x);
    R(O_ANIM) = 1u;
    c = mm4_player_touch(m, x);
    R(O_ANIM) = a;
    R(O_Y + x) = y;
    return c;
}

/* $B3B7: up at 0.5 with him on, else down at 1.5. */
static void lift_move(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    if (!lift_touch(m, x)) {
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0u;
        R(O_DIR + x) = 4u;
    } else {
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 1u;
        R(O_DIR + x) = 8u;
    }
    mm4_move_dir_y_free(m, x);
}

/* $B39C: at its animation's frame $0B, waiting for him. */
static void lift_wait(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 0x0Bu) { return; }
    R(O_TIMER + x) = 0u;
    if (lift_touch(m, x)) { return; }
    set_routine(m, x, 0xB3B7u);
    lift_move(m, x);
}

/* $B383: shown ($0528 bit 2 off) once he is within $60. */
static void lift(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_x(m, x, &c) >= 0x60u) { return; }
    R(O_FLAGS + x) &= 0xFBu;
    set_routine(m, x, 0xB39Cu);
    lift_wait(m, x);
}

/* ---- type $78: the wall crawler ($3BAF35) ---------------------------------------------------- */

static void crawler_up(Mm4Machine *m, uint8_t x);

/* $AF79: along (probe set $30); blocked, the crawl goes on free; else
 * round the corner: down ($AF57) or up ($AFC9). */
static void crawler_side(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_dir_x(m, x, 0x30u)) {
        mm4_move_dir_y_free(m, x);
        return;
    }
    if (R(O_DIR + x) & 8u) {
        set_routine(m, x, 0xAF57u);
        if (R(O_DIR + x) & 1u) { R(O_X + x) += 2u; } else { R(O_X + x) -= 2u; }
        return;
    }
    set_routine(m, x, 0xAFC9u);                        /* $AFA9 */
    if (R(O_DIR + x) & 1u) { R(O_X + x) += 2u; } else { R(O_X + x) -= 2u; }
    crawler_up(m, x);
}

/* $AF57: down (probe set $2A): on a floor, along it. */
static void crawler_down(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_down(m, x, 0x2Au)) {
        mm4_move_dir_x_free(m, x);
        return;
    }
    R(O_DIR + x) ^= 0x0Fu;
    set_routine(m, x, 0xAF79u);
    R(O_Y + x) += 2u;
    crawler_side(m, x);
}

/* $AFC9: up (probe set $2B): under a ceiling, along it. */
static void crawler_up(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_up(m, x, 0x2Bu)) {
        mm4_move_dir_x_free(m, x);
        return;
    }
    R(O_DIR + x) ^= 0x0Fu;
    R(O_Y + x) -= 2u;
    set_routine(m, x, 0xAF79u);
}

/* $AF35: first its way (down, and as it faces), 1.3 a frame. */
static void crawler(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) == 0u) {
        uint8_t y = 1u;
        if (!(R(O_FLAGS + x) & 0x40u)) { y = 2u; }
        R(O_DIR + x) = (uint8_t)(y | 8u);
        R(O_VYSUB + x) = 0x4Cu;
        R(O_VY + x) = 1u;
        ++R(O_V0 + x);
    }
    crawler_down(m, x);
}

/* ---- type $9E: stage $0A's boss ($38B82E), its second form (type $A2, $38B9EF) ------------------ */

/* $BC71 (opening, the tiles by $BD4E, the place up $40) / $BCDA (closing:
 * $BD52, down $40): every 4 frames one of four steps of the shutter's
 * tiles at $04E0:$04C8 into the buffer, until $04B0 = 4. */
static void shutter_tiles(Mm4Machine *m, uint8_t x, int close)
{
    int y;
    uint8_t k;
    unsigned s;
    if (R(O_V3 + x) == 4u) { return; }
    if ((R(0x95) & 3u) != 0u) { return; }
    for (y = 0x0A; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0xBD43u + (unsigned)y); }
    R(0x0781) = R(O_V4 + x);
    R(0x0786) = (uint8_t)(R(O_V4 + x) | 0x20u);
    R(0x0780) = R(O_V5 + x);
    R(0x0785) = R(O_V5 + x);
    k = RD((close ? 0xBD52u : 0xBD4Eu) + R(O_V3 + x));
    R(0x0783) = RD(0xBD56u + k);
    R(0x0784) = RD(0xBD57u + k);
    R(0x0788) = RD(0xBD58u + k);
    R(0x0789) = RD(0xBD59u + k);
    R(0x19) = 0xFFu;
    ++R(O_V3 + x);
    if (close) {
        s = (unsigned)R(O_V4 + x) + 0x40u;
        R(O_V4 + x) = (uint8_t)s;
        R(O_V5 + x) = (uint8_t)(R(O_V5 + x) + (s >> 8));
    } else {
        s = (unsigned)R(O_V4 + x) - 0x40u;
        R(O_V4 + x) = (uint8_t)s;
        R(O_V5 + x) = (uint8_t)(R(O_V5 + x) - ((s >> 8) & 1u));
    }
    mm4_sfx_x(m, 0x2Cu, x);
}

/* $B9AF: its next run: $0480 frames ($B9D7 by the random number, c the
 * carry in), the way and speed ($B9DB/$B9DD). */
static void boss1_next(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    R(0xE5) = adc(R(0xE5), R(0xE7), &c);
    y = (uint8_t)(R(0xE5) & 3u);
    R(O_V1 + x) = RD(0xB9D7u + y);
    y = (uint8_t)(adc(R(O_V1 + x), R(0xE6), &c) & 1u);
    R(O_DIR + x) = RD(0xB9DBu + y);
    R(O_VX + x) = RD(0xB9DDu + y);
    R(O_VXSUB + x) = 0u;
}

/* $B8F1: $0468 frames still; then running along the floor (probe set
 * $38, turning at a wall) for $0480 frames; then its shot's animation
 * ($5C/$5D by the random number, c the carry in) and $0498 ($B9D5). */
static void boss1_run(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
        boss1_next(m, x, c);
        return;
    }
    c = mm4_move_dir_x(m, x, 0x38u);                   /* $B903 */
    if (c) { R(O_DIR + x) ^= 3u; }
    R(O_FLAGS + x) &= 0xBFu;
    if (--R(O_V1 + x) != 0u) { return; }
    set_routine(m, x, 0xB93Du);
    y = (uint8_t)(adc(R(0xE6), R(0xE5), &c) & 1u);
    mm4_anim_set(m, x, (uint8_t)(y + 0x5Cu));
    R(O_V2 + x) = RD(0xB9D5u + y);
}

/* $B93D: at its frame 1, $0498 + 1 shots (type $A0, $B9E0..); at the
 * timer's 8, still for $1E frames (animation $54). */
static void boss1_shoot(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) == 0u) { return; }
    if (R(O_TIMER + x) != 0u) {
        if (R(O_TIMER + x) != 8u) { return; }
        R(O_V0 + x) = 0x1Eu;
        set_routine(m, x, 0xB8F1u);
        mm4_anim_set(m, x, 0x54u);
        return;
    }
    R(0x0F) = x;                                       /* $B95F */
    R(0x0E) = R(O_V2 + x);
    for (;;) {
        uint8_t y, e;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0xA0u;
        R(O_BOX + y) = 0x8Fu;
        R(O_HP + y) = 0u;
        R(0x10) = (uint8_t)(0x54u + R(0x0E));
        mm4_spawn_offset(m, x, y, 0x08u);
        e = R(0x0E);
        R(O_VYSUB + y) = RD(0xB9E6u + e);
        R(O_VY + y) = RD(0xB9E9u + e);
        R(O_VXSUB + y) = RD(0xB9E0u + e);
        R(O_VX + y) = RD(0xB9E3u + e);
        R(O_DIR + y) = RD(0xB9ECu + e);
        --R(0x0E);
        if ((R(0x0E) & 0x80u) || R(0x0E) == 0u) { return; }
    }
}

/* $B8D7: the shutter closing behind it; closed, $B8F1. */
static void boss1_close(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    shutter_tiles(m, x, 1);
    if (R(O_V3 + x) != 4u) { return; }
    set_routine(m, x, 0xB8F1u);
}

/* $B8B2: in from the left to $D8. */
static void boss1_in(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    if (R(O_X + x) != 0xD8u) { return; }
    R(O_V3 + x) = 0u;
    R(0x95) = 0u;
    R(O_V4 + x) = 0x9Eu;
    R(O_V5 + x) = 0x20u;
    set_routine(m, x, 0xB8D7u);
    boss1_close(m, x);
}

/* $B88F: the shutter at $215E opening; open, it comes in from X $1118. */
static void boss1_open(Mm4Machine *m, uint8_t x)
{
    shutter_tiles(m, x, 0);
    if (R(O_V3 + x) != 4u) { return; }
    set_routine(m, x, 0xB8B2u);
    R(O_X + x) = 0x18u;
    R(O_XHI + x) = 0x11u;
    R(O_FLAGS + x) = 0x98u;
    boss1_in(m, x);
}

/* $B858: the music, Mega Man held; its bar filling a unit every 8 frames
 * ($95); full, the shutter. */
static void boss1_fill(Mm4Machine *m, uint8_t x)
{
    if (music_hold(m, x) != 9u) { return; }
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xB88Fu);
    R(O_V3 + x) = 0u;
    R(0x95) = 0u;
    R(0x30) = 0u;
    R(O_V4 + x) = 0x5Eu;
    R(O_V5 + x) = 0x21u;
    boss1_open(m, x);
}

/* $B842: once Mega Man has walked in to $40: the bar on. */
static void boss1_wait(Mm4Machine *m, uint8_t x)
{
    if (R(0x0330) != 0x40u) { return; }
    R(0x0132) = 0x8Fu;
    set_routine(m, x, 0xB858u);
    boss1_fill(m, x);
}

/* $B82E: Mega Man walks in (state $10). */
static void boss1(Mm4Machine *m, uint8_t x)
{
    R(0x32) = 0u;
    R(0x33) = 0u;
    R(0x30) = 0x10u;
    set_routine(m, x, 0xB842u);
    boss1_wait(m, x);
}

/* $BC62 (types $9F/$A0): a shot, straight on; gone off the screen's height. */
static void boss_shot(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* $BBF4: slot $17's $0480 from $B9D7 by the random number (c in). */
static void boss2_rand(Mm4Machine *m, int c)
{
    uint8_t y = (uint8_t)(adc(R(0xE6), R(0xE7), &c) & 3u);
    R(0x0497) = RD(0xB9D7u + y);
}

/* $BA28: the right shutter closing behind it; closed, round the room
 * ($BA5A) at 2 a frame. */
static void boss2_close(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    shutter_tiles(m, x, 1);
    if (R(O_V3 + x) != 4u) { return; }
    R(O_VXSUB + x) = 0u;
    R(O_VYSUB + x) = 0u;
    R(O_VX + x) = 2u;
    R(O_VY + x) = 2u;
    R(O_DIR + x) = 6u;
    boss2_rand(m, 1);
    set_routine(m, x, 0xBA5Au);
}

/* $BA03: in to $D8. */
static void boss2_in(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    if (R(O_X + x) != 0xD8u) { return; }
    R(O_V3 + x) = 0u;
    R(0x95) = 0u;
    R(O_V4 + x) = 0x5Eu;
    R(O_V5 + x) = 0x22u;
    set_routine(m, x, 0xBA28u);
    boss2_close(m, x);
}

/* $B9EF (type $A2): the shutter at $231E opening; open, in. */
static void boss2(Mm4Machine *m, uint8_t x)
{
    shutter_tiles(m, x, 0);
    if (R(O_V3 + x) != 4u) { return; }
    set_routine(m, x, 0xBA03u);
    boss2_in(m, x);
}

/* $BA5A: after $0498 frames still, along its side of the room ($0468:
 * the side, $BC06/$BC0A the probe sets); at the corner round it ($BAE4);
 * after $0480 frames its shot's animation ($BB21). */
static void boss2_move(Mm4Machine *m, uint8_t x)
{
    uint8_t v;
    int c;
    if (R(O_V2 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V2 + x) != 0u) { return; }
    }
    v = R(O_V0 + x);                                   /* $BA69 */
    if (mm4_move_dir_y(m, x, RD(0xBC06u + v)) && (R(O_V0 + x) & 1u)) { goto corner; }
    v = R(O_V0 + x);                                   /* $BA7C */
    c = mm4_move_dir_x(m, x, RD(0xBC0Au + v));
    if (!c || (R(O_V0 + x) & 1u)) {
        if (--R(O_V1 + x) != 0u) { goto done; }        /* $BABD */
        set_routine(m, x, 0xBB21u);
        {
            uint8_t a = (uint8_t)(adc(R(0xE6), R(0xE4), &c) & 1u);
            mm4_anim_set(m, x, (uint8_t)(a + 8u + R(O_ANIM + x)));
        }
        goto done;
    }
corner:                                                /* $BA8F */
    set_routine(m, x, 0xBAE4u);
    v = R(O_V0 + x);
    R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xBC0Eu + v));
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0xBC12u + v));
    ++R(O_ANIM + x);
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
done:
    R(O_FLAGS + x) &= 0xBFu;
}

/* $BAE4: round the corner (6 frames), onto the next side. */
static void boss2_corner(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_TIMER + x) != 6u) { return; }
    set_routine(m, x, 0xBA5Au);
    y = (uint8_t)((R(O_V0 + x) + 1u) & 3u);
    R(O_V0 + x) = y;
    R(O_DIR + x) = RD(0xBC02u + y);
    R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xBC16u + y));
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(0xBC1Au + y));
    mm4_anim_set(m, x, RD(0xBC1Eu + y));
}

/* $BB21: at its frame 1, a shot at Mega Man (type $9F, odd animations) or
 * four from its sides (type $A0); at the timer's 8, still $1E frames. */
static void boss2_shoot(Mm4Machine *m, uint8_t x)
{
    uint8_t y, e;
    if (R(O_FRAME + x) == 0u) { return; }
    if (R(O_TIMER + x) != 0u) {
        if (R(O_TIMER + x) != 8u) { return; }
        R(O_V2 + x) = 0x1Eu;
        set_routine(m, x, 0xBA5Au);
        mm4_anim_set(m, x, (uint8_t)((R(O_ANIM + x) - 8u) & 0xFEu));
        return;
    }
    R(0x0F) = x;
    if (R(O_ANIM + x) & 1u) {
        R(0x0E) = mm4_aim_player(m, x);
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x9Fu;
        R(O_BOX + y) = 0x80u;
        R(O_HP + y) = 0u;
        R(0x10) = (uint8_t)(0x57u + R(O_V0 + x));
        mm4_spawn_offset(m, x, y, 0x32u);
        e = R(0x0E);
        R(O_VXSUB + y) = RD(0xBC22u + e);
        R(O_VX + y) = RD(0xBC36u + e);
        R(O_VYSUB + y) = RD(0xBC26u + e);
        R(O_VY + y) = RD(0xBC3Au + e);
        R(O_DIR + y) = RD(0xF796u + e);
        return;
    }
    R(0x0E) = 3u;                                      /* $BB9B */
    R(0x0D) = (uint8_t)(R(O_V0 + x) << 1);
    do {
        uint8_t k;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0xA0u;
        R(O_BOX + y) = 0x8Eu;
        R(O_HP + y) = 0u;
        k = (uint8_t)(((R(0x0E) & 2u) >> 1) + R(0x0D));
        R(0x10) = (uint8_t)(k + 0x5Bu);
        R(O_DIR + y) = RD(0xBC5Au + k);
        mm4_spawn_offset(m, x, y, 0x08u);
        e = R(0x0E);
        R(O_VXSUB + y) = RD(0xBC4Au + e);
        R(O_VX + y) = RD(0xBC4Eu + e);
        R(O_VYSUB + y) = RD(0xBC52u + e);
        R(O_VY + y) = RD(0xBC56u + e);
        --R(0x0E);
    } while (!(R(0x0E) & 0x80u));
}

/* $35B29E (type $49): the first form beaten: its pieces, and the second
 * form (type $A2) set up at the right shutter ($231E), 14 of energy. */
static void boss1_beaten(Mm4Machine *m, uint8_t x)
{
    mm4_sfx_x(m, 0x25u, x);
    pieces(m, x, 0);
    mm4_slot_gone(m, x);
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    R(O_V2 + x) = 0u;
    R(O_V3 + x) = 0u;
    R(0x95) = 0u;
    R(O_V4 + x) = 0x1Eu;
    R(O_V5 + x) = 0x23u;
    R(O_TYPE + x) = 0xA2u;
    R(O_X + x) = 0x18u;
    R(O_XHI + x) = 0x11u;
    R(O_Y + x) = 0xC0u;
    R(O_HP + x) = 0x0Eu;
    R(O_DIR + x) = 2u;
    R(O_BOX + x) = 0xD4u;
    mm4_anim_set(m, x, 0x50u);
}

/* $35B313: Mega Man on his feet ($30 = 0): the victory (its music, state
 * $0B, slots 1-4 cleared). */
static void boss2_won(Mm4Machine *m, uint8_t x)
{
    if (R(0x30) != 0u) { return; }
    mm4_slot_gone(m, x);
    mm4_music_x(m, 0x0Cu, x);
    R(0x30) = 0x0Bu;
    R(0x0148) = 0xFFu;
    clear_1_4(m);
}

/* $35B2FD: the rest gone (slots $16-5), then $B313. */
static void boss2_wait(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0x16u; y != 4u; --y) {
        if (R(O_TYPE + y) != 0u) { return; }
    }
    set_routine(m, x, 0xB313u);
    boss2_won(m, x);
}

/* $35B2EB (type $4A): the second form beaten: the music off, its pieces. */
static void boss2_beaten(Mm4Machine *m, uint8_t x)
{
    pieces(m, x, 1);
    mm4_anim_set(m, x, 0u);
    set_routine(m, x, 0xB2FDu);
    boss2_wait(m, x);
}

/* ---- type $92: Dr. Cossack's machine ($3DB65D) ---------------------------------------------- */

/* $B9D6: the background's scroll: $69 = $C0 - slot $17's X, $6A = $FD. */
static void cossack_scroll(Mm4Machine *m)
{
    R(0x69) = (uint8_t)(0xC0u - R(0x0347));
    R(0x6A) = R(0xFD);
}

/* $B9A7: the machine is drawn in the background: its Y as the scroll
 * ($FA, $FD bit 1 the other name table), its parts (slots $15/$16) with it. */
static void cossack_bg(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    R(0xFD) &= 0xFDu;
    s = 0x2Fu - (unsigned)R(O_Y + x);
    R(0xFA) = (uint8_t)s;
    if (s > 0xFFu) {
        R(0xFA) = (uint8_t)(R(0xFA) - 0x10u);
        R(0xFD) |= 2u;
    }
    R(0x0346) = R(0x0347);                             /* $B9C1 */
    R(0x0345) = R(0x0347);
    R(0x038D) = R(0x038F);
    R(0x038E) = (uint8_t)(R(0x038F) + 0x28u);
    cossack_scroll(m);
}

/* $B9E3: Mega Man in its claw. */
static void cossack_carry(Mm4Machine *m, uint8_t x)
{
    R(0x0378) = (uint8_t)(R(O_Y + x) + 0x28u);
    R(0x0330) = R(O_X + x);
}

/* $B94C: each frame: brought to 2 of energy (Mega Man free), it gives
 * up: the bar off, its palettes, $B9F3, Mega Man state $0D; then drawn. */
static void cossack_tail(Mm4Machine *m, uint8_t x)
{
    int y;
    if (R(O_HP + x) == 2u && R(0x30) < 2u) {
        R(0x0130) = 0u;
        R(0x0131) = 0u;
        R(0x0132) = 0u;
        R(O_FLASH + x) = 0u;
        for (y = 7; y >= 0; --y) {
            R(0x0608u + (unsigned)y) = RD(0xBA60u + (unsigned)y);
            R(0x0628u + (unsigned)y) = RD(0xBA60u + (unsigned)y);
            R(0x0618u + (unsigned)y) = RD(0xBA68u + (unsigned)y);
            R(0x0638u + (unsigned)y) = RD(0xBA68u + (unsigned)y);
        }
        R(0x18) = 0xFFu;
        set_routine(m, x, 0xB9F3u);
        R(0x30) = 0x0Du;
        clear_1_4(m);
        R(0x04F8) = 0x3Cu;
        R(0x0420) = 2u;
        if (0x2Cu >= R(0x0330)) { R(0x0420) = 1u; }
    }
    cossack_bg(m, x);
}

/* $B929: $3C frames, then its next move ($B702). */
static void cossack_again(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 0x3Cu;
    set_routine(m, x, 0xB702u);
}

/* $B8A9: Mega Man caught: state $0C, the claw closed (slot $16's $6C),
 * lifted ($B8DB). */
static void cossack_catch(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 0x1Eu;
    set_routine(m, x, 0xB8DBu);
    mm4_anim_set(m, 0x16u, 0x6Cu);
    R(0x30) = 0x0Cu;
    R(0x32) = 0u;
    R(0x33) = 0u;
    mm4_anim_set(m, 0u, 0x07u);
    R(0x03D8) = 0u;
    R(0x03F0) = 0xFCu;
}

/* The claw's reach: Mega Man touched $28 under it (its box 0 unless
 * `keep`).  Carry: not. */
static int cossack_reach(Mm4Machine *m, uint8_t x, int keep)
{
    uint8_t y = R(O_Y + x), b = R(O_BOX + x);
    int c;
    R(O_Y + x) = (uint8_t)(y + 0x28u);
    if (!keep) { R(O_BOX + x) = 0u; }
    c = mm4_player_touch(m, x);
    if (!keep) { R(O_BOX + x) = b; }
    R(O_Y + x) = y;
    return c;
}

/* $B89C: back up to its height ($B93A). */
static void cossack_rise_set(Mm4Machine *m, uint8_t x)
{
    set_routine(m, x, 0xB93Au);
    cossack_tail(m, x);
}

/* $B7CE: every $04B0 frames three shots (type $94: $BA78..) toward him;
 * $B83D: the claw's reach. */
static void cossack_fire(Mm4Machine *m, uint8_t x, int c)
{
    if (--R(O_V3 + x) == 0u) {
        uint8_t y, d;
        R(0xE4) = adc(R(0xE4), R(0xE5), &c);
        R(O_V3 + x) = RD(0xBA76u + (R(0xE4) & 1u));
        d = R(O_DIR + x);
        mm4_face_player(m, x);
        R(0x11) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) | 0x52u);
        R(O_DIR + x) = d;
        R(0x12) = 2u;
        do {
            uint8_t k;
            if (mm4_free_slot_y(m, &y)) { break; }
            mm4_spawn_offset(m, x, y, 0x18u);
            R(O_TYPE + y) = 0x94u;
            R(O_BOX + y) = 0x8Eu;
            R(0x00) = x;
            k = R(0x12);
            R(O_VXSUB + y) = RD(0xBA7Eu + k);
            R(O_VX + y) = RD(0xBA81u + k);
            R(O_VYSUB + y) = RD(0xBA84u + k);
            R(O_VY + y) = RD(0xBA87u + k);
            R(O_DIR + y) = (uint8_t)((R(0x11) & RD(0xBA7Bu + k)) | RD(0xBA78u + k));
        } while (!(--R(0x12) & 0x80u));
    }
    if (R(0x30) >= 2u) { cossack_rise_set(m, x); return; }   /* $B83D */
    if (!cossack_reach(m, x, 0)) { cossack_catch(m, x); }
    cossack_tail(m, x);
}

/* $B778: across (turning at $28/$E0) for $0498 frames; close over him,
 * by the random number, down ($B865). */
static void cossack_across(Mm4Machine *m, uint8_t x)
{
    int c;
    uint8_t a;
    mm4_move_dir_x_free(m, x);
    a = R(O_X + x);
    c = a >= 0x28u;
    if (a >= 0xE0u) {
        if (R(O_DIR + x) & 1u) { R(O_DIR + x) ^= 3u; }
    } else if (a < 0x28u) {
        if (R(O_DIR + x) & 2u) { R(O_DIR + x) ^= 3u; }
    }
    if (--R(O_V2 + x) == 0u) {                         /* $B79E */
        R(O_V0 + x) = 0x78u;                           /* $B7BF */
        set_routine(m, x, 0xB702u);
        cossack_fire(m, x, c);
        return;
    }
    {
        int cc;
        a = mm4_dist_x(m, x, &cc);
    }
    if (a >= 0x10u) {
        cossack_fire(m, x, 1);
        return;
    }
    c = 0;
    R(0xE4) = adc(R(0xE4), R(0xE5), &c);
    if ((R(0xE4) & 7u) != 0u) {
        cossack_fire(m, x, c);
        return;
    }
    set_routine(m, x, 0xB865u);
}

/* $B75C: $0498 frames across ($BA74), facing him. */
static void cossack_go_across(Mm4Machine *m, uint8_t x)
{
    int c = 1;
    R(0xE5) = adc(R(0xE4), R(0xE5), &c);
    R(O_V2 + x) = RD(0xBA74u + (R(0xE5) & 1u));
    mm4_face_player(m, x);
    set_routine(m, x, 0xB778u);
    cossack_across(m, x);
}

/* $B742: up or down a pixel a frame to its height $0480. */
static void cossack_height(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_Y + x) == R(O_V1 + x)) {
        cossack_go_across(m, x);
        return;
    }
    c = R(O_Y + x) >= R(O_V1 + x);
    if (R(O_DIR + x) & 8u) {
        if (--R(O_Y + x) != 0u) { cossack_fire(m, x, c); return; }
    }
    ++R(O_Y + x);
    cossack_fire(m, x, c);
}

/* $B702: $0468 frames (at its end the claw open: slot $16's $6E); then a
 * height ($BA70 by the random number, c the carry in). */
static void cossack_move(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t a;
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        if (R(0x056E) != 0x6Eu) { mm4_anim_set(m, 0x16u, 0x6Eu); }
        return;
    }
    R(0xE5) = adc(R(0xE4), R(0xE5), &c);               /* $B719 */
    a = RD(0xBA70u + (R(0xE5) & 3u));
    R(O_V1 + x) = a;
    if (a == R(O_Y + x)) {
        cossack_go_across(m, x);
        return;
    }
    R(O_DIR + x) = a >= R(O_Y + x) ? 4u : 8u;
    set_routine(m, x, 0xB742u);
    cossack_height(m, x);
}

/* $B6E1: its bar filling a unit every 8 frames; full, Mega Man let go. */
static void cossack_fill(Mm4Machine *m, uint8_t x)
{
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xB702u);
    R(0x30) = 0u;
    cossack_move(m, x, 1);
}

/* $B678: after the screen's scroll ($1B), the split ($F0 = 6, line $90);
 * its palette faded in every 16 frames ($BA60 less $0468); in, the bar. */
static void cossack_fade(Mm4Machine *m, uint8_t x)
{
    int y;
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { return; }
        R(0x95) = 0u;
        R(0xF1) = 0x90u;
        R(0xF0) = 6u;
        R(O_V0 + x) = 0x30u;
        cossack_scroll(m);
    }
    if ((R(0x95) & 0x0Fu) != 0u) { return; }           /* $B692 */
    for (y = 7; y >= 0; --y) {
        uint8_t a = RD(0xBA60u + (unsigned)y);
        a = a >= R(O_V0 + x) ? (uint8_t)(a - R(O_V0 + x)) : 0x0Fu;
        R(0x0608u + (unsigned)y) = a;
        R(0x0628u + (unsigned)y) = a;
    }
    R(0x18) = 0xFFu;
    {
        uint8_t v = R(O_V0 + x);
        R(O_V0 + x) = (uint8_t)(v - 0x10u);
        if (v >= 0x10u) { return; }
    }
    set_routine(m, x, 0xB6E1u);
    R(O_V3 + x) = 0x78u;
    R(0x0132) = 0x8Fu;
    R(0x95) = 0u;
    R(0xBF) = 0u;
    R(O_FLAGS + x) = 0x90u;
    R(0x053E) = 0x90u;
    R(0x053D) = 0x90u;
}

/* $B65D: the music, Mega Man held; the screen scrolled ($1C = $14,
 * $1B = $80). */
static void cossack(Mm4Machine *m, uint8_t x)
{
    if (music_hold(m, x) != 9u) { return; }
    R(0x1C) = 0x14u;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xB678u);
}

/* $B865: down 4 a frame to the floor's height ($5F right of $58, else
 * $77); he in reach, caught; at the floor, back up. */
static void cossack_down(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + 4u);
    a = R(O_X + x) >= 0x58u ? 0x5Fu : 0x77u;
    if (a >= R(O_Y + x)) { cossack_tail(m, x); return; }
    R(O_Y + x) = a;
    if (R(0x30) < 2u && !cossack_reach(m, x, 1)) {
        cossack_catch(m, x);
        cossack_tail(m, x);
        return;
    }
    cossack_rise_set(m, x);
}

/* $B8DB: $1E frames, then up with him to $2F; $3C frames. */
static void cossack_lift(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        cossack_carry(m, x);
        --R(O_V0 + x);                                 /* $B8E3 */
        cossack_tail(m, x);
        return;
    }
    --R(O_Y + x);
    cossack_carry(m, x);
    if (0x2Fu < R(O_Y + x)) { cossack_tail(m, x); return; }
    R(O_Y + x) = 0x2Fu;
    R(O_V0 + x) = 0x3Cu;
    set_routine(m, x, 0xB90Au);
    cossack_tail(m, x);
}

/* $B90A: $3C frames holding him; then the claw open (slot $16's $6D),
 * down 4 a frame to $37; again. */
static void cossack_drop(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        cossack_carry(m, x);
        --R(O_V0 + x);
        cossack_tail(m, x);
        return;
    }
    mm4_anim_set(m, 0x16u, 0x6Du);
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + 4u);
    if (R(O_Y + x) == 0x37u) { cossack_again(m, x); }
    cossack_tail(m, x);
}

/* $B93A: up (or down) a pixel a frame to its height $0480; there, again. */
static void cossack_rise(Mm4Machine *m, uint8_t x)
{
    if (R(O_Y + x) == R(O_V1 + x)) {
        cossack_again(m, x);
    } else if (R(O_Y + x) < R(O_V1 + x)) {
        ++R(O_Y + x);
    } else if (--R(O_Y + x) == 0u) {
        ++R(O_Y + x);
    }
    cossack_tail(m, x);
}

/* $B9F3: beaten: up to $2F, across to $C0 (Mega Man's $04F8 kept at
 * $3C); there the split off ($F0 unless 8), and once its animation is $76
 * (the scene's), $BA36. */
static void cossack_retreat(Mm4Machine *m, uint8_t x)
{
    if (R(O_Y + x) != 0x2Fu) {
        --R(O_Y + x);
    } else if (R(O_X + x) != 0xC0u) {
        if (R(O_X + x) > 0xC0u) { --R(O_X + x); } else { ++R(O_X + x); }
    } else {
        if (R(0xF0) != 8u) { R(0xF0) = 0u; }           /* $BA1A */
        if (R(O_ANIM + x) == 0x76u) { set_routine(m, x, 0xBA36u); }
        return;
    }
    R(0x04F8) = 0x3Cu;                                 /* $BA12 */
    cossack_bg(m, x);
}

/* $BA36: falling ($F2A7) and left to $80; there $6C = 1 ($6D = 0): the
 * scenes' (mm4_after.c, the ending). */
static void cossack_fall(Mm4Machine *m, uint8_t x)
{
    if (R(O_Y + x) == 0x80u) { return; }
    (void)mm4_move_y_free(m, x);
    --R(O_X + x);
    if (R(O_Y + x) < 0x80u) { return; }
    R(O_Y + x) = 0x80u;
    if (R(0x6C) != 0u) { return; }
    R(0x6D) = 0u;
    ++R(0x6C);
}

/* ---- Mega Man's states $0C, $0D, $10 (bank $3C) ------------------------------------------------ */

/* $3C8850 (state $0C): held in the claw (slot $16's animation $6C);
 * dropped, falling ($F0F8); landed, hurt 6 (state 6, animation $11): at
 * 0, dead ($3D). */
static void state_held_claw(Mm4Machine *m)
{
    uint8_t a;
    if (R(0x056E) == 0x6Cu) { return; }
    if (!mm4_move_vertical(m, 0u, 0u)) { return; }
    mm4_anim_set(m, 0u, 0x11u);
    R(0x30) = 6u;
    R(0x32) = 0u;
    R(0x33) = 0u;
    R(0x0468) = 0u;
    R(0x0480) = 0u;
    a = (uint8_t)(R(0xB0) & 0x1Fu);
    a = a >= 6u ? (uint8_t)(a - 6u) : 0u;
    R(0xB0) = (uint8_t)(a | 0x80u);
    if ((R(0xB0) & 0x1Fu) != 0u) { return; }
    R(0xB0) = 0x80u;
    R(0x3D) = 0xFFu;
    R(0x30) = 0u;
}

/* $3C8895 (state $0D): after the machine: down, walked to X $2C, facing
 * left; after $04F8 frames Proto Man (type $A4, slot $13, animation $78)
 * at X $D8. */
static void state_after_cossack(Mm4Machine *m)
{
    uint8_t y;
    if (!mm4_move_vertical(m, 0u, 0u)) {
        if (R(O_ANIM) != 7u) { mm4_anim_set(m, 0u, 7u); }
    } else {
        if (R(O_X) == 0x2Cu) { goto timer; }
        if (R(O_ANIM) != 4u) { mm4_anim_set(m, 0u, 4u); }
    }
    (void)mm4_move_dir_x(m, 0u, 0u);                   /* $88BA */
    if (R(O_DIR) & 1u) {
        if (0x2Bu >= R(O_X)) { return; }
    } else if (0x2Cu < R(O_X)) {
        return;
    }
    R(O_X) = 0x2Cu;                                    /* $88D6 */
    mm4_anim_set(m, 0u, 1u);
    R(O_FLAGS) |= 0x40u;
timer:                                                 /* $88E8 */
    if (R(0x04F8) == 0u) { return; }
    if (--R(0x04F8) != 0u) { return; }
    y = 0x13u;
    mm4_slot_clear(m, y);
    mm4_spawn_at(m, 0u, y, 0x78u);
    R(O_TYPE + y) = 0xA4u;
    R(O_X + y) = 0xD8u;
    R(O_Y + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_FLAGS + y) &= 0xA0u;
}

/* $3C8C49 (state $10): walking in (its speed, $F22D) to X $40, then 0. */
static void state_walk_in(Mm4Machine *m)
{
    if (R(O_ANIM) != 4u) { mm4_anim_set(m, 0u, 4u); }
    mm4_add_vx(m, 0u);
    if (0x40u >= R(O_X)) { return; }
    R(O_X) = 0x40u;
    R(0x30) = 0u;
}

/* ---- after the machine: Proto Man (type $A4), Kalinka (type $A3), the
 * scene (state $0E), Dr. Cossack (type $A5) ------------------------------------------------ */

/* $35AA15: $3C frames (animation $79), then leaving: at frame 2 up
 * faster ($40 more a frame, $F289); off the top, gone. */
static void proto_leave(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_anim_set(m, x, 0x78u);
        R(O_FRAME + x) = 4u;
    }
    if (R(O_FRAME + x) != 2u) { return; }              /* $AA29 */
    R(O_TIMER + x) = 0u;
    s = (unsigned)R(O_VYSUB + x) + 0x40u;
    R(O_VYSUB + x) = (uint8_t)s;
    R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* $35A9B6 (type $A4): Proto Man beams down ($F2A7) to $84; landed
 * (frame 4), animation $79, Kalinka (type $A3, slot $14, animation $74)
 * at X $C8; both $3C frames. */
static void proto(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) == 0u) {
        R(O_TIMER + x) = 0u;
        (void)mm4_move_y_free(m, x);
        if (0x84u >= R(O_Y + x)) { return; }
        R(O_Y + x) = 0x84u;
        ++R(O_FRAME + x);
    }
    if (R(O_FRAME + x) != 4u) { return; }              /* $A9D0 */
    if (R(O_ANIM + x) == 0x79u) {
        proto_leave(m, x);
        return;
    }
    mm4_anim_set(m, x, 0x79u);
    y = 0x14u;
    mm4_slot_clear(m, y);
    mm4_spawn_at(m, x, y, 0x74u);
    R(O_TYPE + y) = 0xA3u;
    R(O_V0 + x) = 0x3Cu;
    R(O_V0 + y) = 0x3Cu;
    R(O_X + y) = 0xC8u;
    R(O_Y + y) = 0x84u;
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
    set_routine(m, x, 0xAA15u);
}

/* $35A971 (type $A3): Kalinka, after $0468 frames, walks left to $88;
 * there the split ($F0 = 8, line $B8) and the scene (state $0E, text 0);
 * from text 1 on she faces right. */
static void kalinka(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
    }
    if (R(O_X + x) != 0x88u) {                         /* $A980 */
        if (--R(O_X + x) != 0u) { return; }
    }
    R(O_TIMER + x) = 0u;                               /* $A98C */
    R(0xF1) = 0xB8u;
    if (R(0xF0) != 8u) {
        R(0xF0) = 8u;
        R(0x6C) = 0u;
        R(0x6D) = 0u;
        R(0x30) = 0x0Eu;
    }
    if (R(0x6C) == 1u) { R(O_FLAGS + x) |= 0x40u; }    /* $A9A7 */
}

/* $35A000 (type $A5): Dr. Cossack falls ($F2A7) to $A4; there, at
 * frame 4, animation $71, the next text ($6C), Kalinka (slot $14) facing
 * left. */
static void cossack_man(Mm4Machine *m, uint8_t x)
{
    (void)mm4_move_y_free(m, x);
    if (0xA4u < R(O_Y + x)) {
        R(O_Y + x) = 0xA4u;
        if (R(O_FRAME + x) != 4u) { return; }
        mm4_anim_set(m, x, 0x71u);
        R(0x6D) = 0u;
        ++R(0x6C);
        R(0x053C) &= 0xBFu;
    }
    R(O_TIMER + x) = 0u;                               /* $A027 */
}

/* $3C8A04 (text 1's end): once the claw is open (slot $16's $6E): the
 * background's colours black, Dr. Cossack (type $A5, slot $16,
 * animation $78) at X $68, the machine's end (type $3C, slot $15). */
static void scene_end1(Mm4Machine *m)
{
    int i;
    uint8_t y;
    if (R(0x056E) != 0x6Eu) { return; }
    for (i = 0x0B; i >= 0; --i) {
        R(0x0604u + (unsigned)i) = 0x0Fu;
        R(0x0624u + (unsigned)i) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    y = 0x16u;
    mm4_slot_clear(m, y);
    mm4_anim_set(m, y, 0x78u);
    R(O_TYPE + y) = 0xA5u;
    R(O_X + y) = 0x68u;
    R(O_Y + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_FLAGS + y) &= 0xA0u;
    y = 0x15u;
    mm4_slot_clear(m, y);
    R(O_TYPE + y) = 0x3Cu;
    R(O_V0 + y) = 0u;
    R(O_V1 + y) = 0u;
    R(O_V2 + y) = 0u;
    R(O_V3 + y) = 0u;
    mm4_anim_set(m, y, 0u);
}

/* $3C891A (state $0E): the scene's text $6C ($95F2/$95F5), a letter a
 * frame into the buffer (row $2844, $FD the next row $2884); $FE waits
 * for A or B (a blinking mark at $28AF), then clears the rows; $FF: the
 * text's end ($8A6A: $89E5, $8A04, $8A5B). */
static void state_scene(Mm4Machine *m)
{
    uint8_t a;
    int y;
    if (R(0x6D) == 0u) {
        uint8_t k = R(0x6C);
        R(0x6E) = RD(0x95F2u + k);
        R(0x6F) = RD(0x95F5u + k);
        goto rows;
    }
    ++R(0x0781);
    goto next;
rows:                                                  /* $892A */
    R(0x0780) = 0x28u;
    R(0x0781) = 0x44u;
    R(0x0782) = 0u;
next:                                                  /* $893E */
    a = RD((uint16_t)(R(0x6E) | (R(0x6F) << 8)) + R(0x6D));
    if (!(a & 0x80u)) {
        R(0x0783) = a;
        ++R(0x6D);
        goto show;
    }
    if (a == 0xFDu) {
        R(0x0780) = 0x28u;
        R(0x0781) = 0x84u;
        ++R(0x6D);
        goto next;
    }
    if (a == 0xFEu) {
        if (!(R(0x14) & 0xC0u)) {
            R(0x0780) = 0x28u;
            R(0x0781) = 0xAFu;
            R(0x0783) = 0u;
            if (R(0x95) & 8u) { R(0x0783) = 0x2Fu; }
            goto show;
        }
        R(0x0780) = 0x28u;                             /* $8999 */
        R(0x0781) = 0x44u;
        R(0x079B) = 0x28u;
        R(0x079C) = 0x84u;
        R(0x0782) = 0x17u;
        R(0x079D) = 0x17u;
        for (y = 0x17; y >= 0; --y) {
            R(0x0783u + (unsigned)y) = 0u;
            R(0x079Eu + (unsigned)y) = 0u;
        }
        R(0x07B6) = 0x28u;
        R(0x07B7) = 0xAFu;
        R(0x07B8) = 0u;
        R(0x07B9) = 0u;
        R(0x07BA) = 0xFFu;
        R(0x19) = 0xFFu;
        R(0x9A) = 0u;
        mm4_thread_wait(m);
        ++R(0x9A);
        ++R(0x6D);
        goto rows;
    }
    R(0x00) = RD(0x8A6Au + R(0x6C));                   /* JMP ($0000) from $8A6A/$8A6D */
    R(0x01) = RD(0x8A6Du + R(0x6C));
    switch (R(0x6C)) {
    case 0:                                            /* $89E5: the machine lets go (slot $17's $76) */
        if (0x76u >= R(0x056F)) { return; }
        mm4_anim_set(m, 0x17u, 0x76u);
        R(0x053F) &= 0xBFu;
        R(0x03EF) = 0xD4u;
        R(0x0407) = 2u;
        return;
    case 1: scene_end1(m); return;
    case 2:                                            /* $8A5B: out (state 8), the stage's timer 1 */
        R(0x30) = 8u;
        R(0x0133) = 1u;
        R(0x0134) = 0u;
        return;
    default:
        mm4_fault(m, 0x3C8959u);
        return;
    }
show:                                                  /* $8949 */
    R(0x0784) = 0xFFu;
    R(0x19) = 0xFFu;
}

int mm4_player_state_cossack(Mm4Machine *m)
{
    uint8_t st = R(0x30);
    if (st != 0x0Cu && st != 0x0Du && st != 0x0Eu && st != 0x10u) { return 0; }
    R(0x00) = RD(0x80FAu + st);                        /* $3C80E3: JMP ($0000) to the state's routine */
    R(0x01) = RD(0x810Eu + st);
    switch (st) {
    case 0x0C: state_held_claw(m); return 1;
    case 0x0D: state_after_cossack(m); return 1;
    case 0x0E: state_scene(m); return 1;
    case 0x10: state_walk_in(m); return 1;
    default: return 0;
    }
}

int mm4_routine_cossack2(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    /* stage $0A */
    case 0x35B32Cu: shutter(m, x); return 1;
    case 0x35B354u: shutter_fall(m, x); return 1;
    case 0x35B383u: lift(m, x); return 1;
    case 0x35B39Cu: lift_wait(m, x); return 1;
    case 0x35B3B7u: lift_move(m, x); return 1;
    case 0x3BAF35u: crawler(m, x); return 1;
    case 0x3BAF57u: crawler_down(m, x); return 1;
    case 0x3BAF79u: crawler_side(m, x); return 1;
    case 0x3BAFC9u: crawler_up(m, x); return 1;
    case 0x38B82Eu: boss1(m, x); return 1;
    case 0x38B842u: boss1_wait(m, x); return 1;
    case 0x38B858u: boss1_fill(m, x); return 1;
    case 0x38B88Fu: boss1_open(m, x); return 1;
    case 0x38B8B2u: boss1_in(m, x); return 1;
    case 0x38B8D7u: boss1_close(m, x); return 1;
    case 0x38B8F1u: boss1_run(m, x, c); return 1;
    case 0x38B93Du: boss1_shoot(m, x); return 1;
    case 0x38B9EFu: boss2(m, x); return 1;
    case 0x38BA03u: boss2_in(m, x); return 1;
    case 0x38BA28u: boss2_close(m, x); return 1;
    case 0x38BA5Au: boss2_move(m, x); return 1;
    case 0x38BAE4u: boss2_corner(m, x); return 1;
    case 0x38BB21u: boss2_shoot(m, x); return 1;
    case 0x38BC62u: boss_shot(m, x); return 1;
    case 0x35B29Eu: boss1_beaten(m, x); return 1;
    case 0x35B2EBu: boss2_beaten(m, x); return 1;
    case 0x35B2FDu: boss2_wait(m, x); return 1;
    case 0x35B313u: boss2_won(m, x); return 1;
    /* stage $0B */
    case 0x3DB65Du: cossack(m, x); return 1;
    case 0x3DB678u: cossack_fade(m, x); return 1;
    case 0x3DB6E1u: cossack_fill(m, x); return 1;
    case 0x3DB702u: cossack_move(m, x, c); return 1;
    case 0x3DB742u: cossack_height(m, x); return 1;
    case 0x3DB778u: cossack_across(m, x); return 1;
    case 0x3DB865u: cossack_down(m, x); return 1;
    case 0x3DB8DBu: cossack_lift(m, x); return 1;
    case 0x3DB90Au: cossack_drop(m, x); return 1;
    case 0x3DB93Au: cossack_rise(m, x); return 1;
    case 0x3DB9F3u: cossack_retreat(m, x); return 1;
    case 0x3DBA36u: cossack_fall(m, x); return 1;
    case 0x35A9B6u: proto(m, x); return 1;
    case 0x35AA15u: proto_leave(m, x); return 1;
    case 0x35A971u: kalinka(m, x); return 1;
    case 0x35A000u: cossack_man(m, x); return 1;
    case 0x3DBA8Au: return 1;                          /* type $93: an RTS */
    case 0x3DBA8Bu: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $94: its shot */
    default: return 0;
    }
}
