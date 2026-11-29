/* mm4_enemies_ring.c -- the enemies of Ring Man's stage ($22 = 4) and
 * Ring Man, transcribed from banks $3A/$3B/$3D and $38
 * (docs/MM456_PORT_PLAN.md, P5). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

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
#define O_SPAWN   0x0438u
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
#define O_V5      0x04E0u
#define O_V6      0x04F8u
#define O_V7      0x0510u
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

/* ---- types $20-$23: the bridges that grow ($3DA000) ------------------------------------------ */

/* $A257-$A33A: by the type's low bits and the screen, an entry of eight
 * ($A26B...): its nametable address, its tiles, its length, its speed. */
static uint8_t bridge_entry(Mm4Machine *m, uint8_t x)
{
    return (uint8_t)(((R(O_TYPE + x) & 3u) << 3) + RD(0xA257u + R(O_XHI + x)));   /* the ASLs' carry clear */
}

/* $A22E: the block's bit's byte in $0680 (the half-screen from the
 * screen's low bit in a horizontal room). */
static uint8_t bridge_byte(Mm4Machine *m, uint8_t x)
{
    unsigned c = 0u;
    if ((R(0x2B) & 0xC0u) == 0u) { c = R(O_XHI + x) & 1u; }
    return (uint8_t)((((unsigned)R(O_V3 + x) >> 1) | (c << 7)) >> 2);
}

/* $A000: stood on from above, it takes a free block slot ($0120-$0123)
 * and starts growing ($A0CB). */
static void bridge(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i, lo, hi;
    y = bridge_entry(m, x);
    R(O_BOX + x) = RD(0xA271u + y);
    R(O_X + x) = RD(0xA26Du + y);
    if (mm4_player_touch(m, x)) { return; }
    if (R(0x0378) >= R(O_Y + x)) { return; }
    for (y = 3u; ; --y) {
        if (!(R(0x0120u + y) & 0x80u)) { break; }
        if (y == 0u) { return; }
    }
    R(0x00) = y;
    R(O_VY + x) = y;
    i = bridge_entry(m, x);
    R(0x01) = i;
    R(O_X + x) = RD(0xA272u + i);
    R(O_V0 + x) = 0u;
    lo = RD(0xA26Bu + i);
    hi = RD(0xA26Cu + i);
    R(O_V4 + x) = hi;
    y = R(0x00);
    R(0x0120u + y) = (uint8_t)(0x80u | R(O_XHI + x));
    R(O_V1 + x) = 0u;
    R(0x012Cu + y) = 0u;
    R(0x0128u + y) = hi;
    R(0x0124u + y) = lo;
    y = R(0x01);
    R(O_V2 + x) = RD(0xA26Eu + y);
    R(O_V3 + x) = RD(0xA270u + y);
    R(O_HP + x) = RD(0xA270u + y);
    R(O_V5 + x) = RD(0xA271u + y);
    R(O_V6 + x) = 0u;
    R(O_BOX + x) = 1u;
    R(O_FLAGS + x) |= 2u;
    R(O_DIR + x) = RD(0xA26Fu + y);
    y = (uint8_t)(R(O_DIR + x) & 2u);
    R(O_V7 + x) = R(O_X + x);
    R(O_YSUB + x) = (uint8_t)(R(O_X + x) + RD(0xA334u + y));
    R(O_VYSUB + x) = R(O_YSUB + x);
    mm4_face_dir(m, x);
    set_routine(m, x, 0xA0CBu);
}

/* $A0D4/$A1AD: moving its way (4 px a frame off screen) to its next
 * block's place ($0360); carry: there, and the NMI's queue free. */
static int bridge_step(Mm4Machine *m, uint8_t x)
{
    uint8_t v = R(O_VX + x);
    if (!(R(O_FLAGS + x) & 0x80u)) { R(O_VX + x) = 4u; }
    mm4_move_dir_x_free(m, x);
    R(O_VX + x) = v;
    if (R(O_DIR + x) & 1u) {
        if (R(O_X + x) < R(O_YSUB + x)) { return 0; }
    } else if (R(O_YSUB + x) < R(O_X + x)) {
        return 0;
    }
    return (R(0x19) | R(0x1A)) == 0u;
}

/* $A128: the next block: its bit's step, the column on, drawn. */
static void bridge_next(Mm4Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)(R(O_DIR + x) & 2u);
    R(O_V3 + x) = (uint8_t)(R(O_V3 + x) + RD(0xA337u + y));
    R(0x00) = RD(0xA333u + y);
    R(0x01) = RD(0xA334u + y);
    y = R(O_VY + x);
    R(0x0128u + y) = (uint8_t)(R(0x0128u + y) + R(0x00));
    R(O_YSUB + x) = (uint8_t)(((R(O_X + x) + R(0x01)) & 0xF0u) | 8u);
    ++R(O_V6 + x);
    R(0x0120u + y) |= 0x40u;
}

/* $A0CB: growing a block at a time ($0680's bit set: solid); all out,
 * it waits and then goes back ($A1A4). */
static void bridge_grow(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    if (!bridge_step(m, x)) { return; }
    if (R(O_V5 + x) != R(O_V6 + x)) {
        R(0x00) = RD(0xFCBFu + (R(O_V3 + x) & 7u));
        y = bridge_byte(m, x);
        R(0x0680u + y) |= R(0x00);
        bridge_next(m, x);
        return;
    }
    set_routine(m, x, 0xA1A4u);                        /* $A167 */
    y = R(O_VY + x);
    R(0x012Cu + y) = R(O_V2 + x);
    if (R(O_ANIM + x) != 0x2Au) { mm4_anim_set(m, x, 0x4Bu); }
    R(0x0128u + y) = R(O_V4 + x);
    R(O_X + x) = R(O_V7 + x);
    R(O_YSUB + x) = R(O_VYSUB + x);
    R(O_V3 + x) = R(O_HP + x);
    R(O_V6 + x) = 0u;
}

/* $A1A4: going back, a block at a time ($0680's bit cleared); then idle
 * again ($A000). */
static void bridge_shrink(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    if (!bridge_step(m, x)) { return; }
    if (R(O_V5 + x) != R(O_V6 + x)) {
        R(0x00) = RD(0xFCC7u + (R(O_V3 + x) & 7u));
        y = bridge_byte(m, x);
        R(0x0680u + y) &= R(0x00);
        bridge_next(m, x);
        return;
    }
    R(O_FLAGS + x) &= 0xFDu;                           /* $A204 */
    R(O_DIR + x) = 0u;
    R(0x0120u + R(O_VY + x)) = 0u;
    set_routine(m, x, 0xA000u);
    if (R(O_ANIM + x) != 0x2Au) { mm4_anim_set(m, x, 0x29u); }
}

/* ---- type $24: the tower of blocks, the mid-boss ($3DA33B) -------------------------------- */

/* $A5C5 / $A5CE: Mega Man held while it comes (state 9), let go. */
static void tower_hold(Mm4Machine *m)
{
    if (R(0x30) == 0u) { R(0x30) = 9u; }
}

/* $A40D: the split's line ($F1) under it. */
static void tower_line(Mm4Machine *m, uint8_t x)
{
    R(0xF1) = (uint8_t)(R(O_Y + x) - 0x24u);
}

/* $A33B: Mega Man held, the attributes ($1B), the block row ($1C = $1A). */
static void tower(Mm4Machine *m, uint8_t x)
{
    tower_hold(m);
    R(0x1B) = 0x80u;
    R(0x1C) = 0x1Au;
    set_routine(m, x, 0xA356u);
    R(O_TIMER + x) = 0u;
}

/* $A356: the split on ($F0 = 1), then it rises (half a px a frame) to
 * $44, shows (animation $5B) and comes down to $44 again; at frame 3,
 * its palette, slot 22 shown ($A3D7). */
static void tower_rise(Mm4Machine *m, uint8_t x)
{
    int i;
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { return; }
        R(0x5E) = 0u;
        ++R(0xF0);
        tower_line(m, x);
        return;
    }
    tower_hold(m);
    if (R(O_ANIM + x) != 0x5Bu) {
        unsigned s = (unsigned)R(O_YSUB + x) - 0x80u;
        R(O_YSUB + x) = (uint8_t)s;
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - ((s >> 8) & 1u));
        if (R(O_Y + x) != 0x44u) { tower_line(m, x); return; }
        mm4_anim_set(m, x, 0x5Bu);
        R(O_FLAGS + x) &= 0xFBu;
        R(O_Y + x) = 0u;
        return;
    }
    (void)mm4_move_y_free(m, x);                       /* $A397 */
    if (R(O_Y + x) <= 0x44u) {
        R(O_TIMER + x) = 0u;
        return;
    }
    R(O_Y + x) = 0x44u;
    if (R(O_FRAME + x) != 3u) { return; }
    mm4_anim_set(m, x, 0x0Cu);
    for (i = 3; i != 0; --i) {
        R(0x0600u + (unsigned)i) = RD(0xA59Du + (unsigned)i);
        R(0x0620u + (unsigned)i) = RD(0xA59Du + (unsigned)i);
    }
    R(0x18) = 0x0Fu;
    R(0x053E) &= 0xFBu;
    set_routine(m, x, 0xA3D7u);
    tower_line(m, x);
}

/* $A3D7: a shake (3 down, 3 up; slot 22 with it), then the fight ($A416),
 * Mega Man let go. */
static void tower_shake(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    R(O_TIMER + x) = 0u;
    a = R(O_V1 + x);
    ++R(O_V1 + x);
    if (a < 3u) { ++R(O_Y + x); }
    else { --R(O_Y + x); }
    R(0x038E) = R(O_Y + x);
    if (R(O_V1 + x) == 6u) {
        set_routine(m, x, 0xA416u);
        R(O_V1 + x) = 0x3Cu;
        R(0x30) = 0u;
    }
    tower_line(m, x);
}

/* $A4DE: block slot x knocked out: the stack above it down a block. */
static void tower_knock(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    uint8_t y;
    mm4_anim_set(m, x, 0u);
    R(O_V1 + x) = 0x78u;
    R(O_V2 + x) = 0x10u;
    R(0x00) = R(O_Y + x);
    R(0x038F) = (uint8_t)(R(0x038F) + 0x10u);
    R(0x038E) = R(0x038F);
    s = (unsigned)R(0x038F) + 0x71u;
    R(O_Y + x) = (uint8_t)s;
    R(O_YHI + x) = (uint8_t)(R(O_YHI + x) + (s >> 8));
    for (y = 0x15u; y != 0x10u; --y) {
        if (R(O_YHI + y) != 0u || R(O_Y + y) >= R(0x00)) { continue; }
        R(O_Y + y) = (uint8_t)(R(O_Y + y) + 0x10u);
    }
}

/* $A525: a block below: after its wait, the stack (slots 17-23) up a
 * pixel ($0498 times) until at $C6. */
static void tower_lift(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V1 + x) != 0u && --R(O_V1 + x) != 0u) { return; }
    if (R(O_YHI + x) != 0u || R(O_Y + x) >= 0xC6u) { return; }
    for (y = 0x17u; y != 0x10u; --y) {
        unsigned s = (unsigned)R(O_Y + y) - 1u;
        R(O_Y + y) = (uint8_t)s;
        R(O_YHI + y) = (uint8_t)(R(O_YHI + y) - ((s >> 8) & 1u));
    }
    --R(O_V2 + x);
}

/* $A416: at its frames 6 and 8, a flier (type $25, at most two); its
 * blocks (slots 17-21): each takes two hits (the weapon's $A5B5, a
 * charged shot one more), then it is knocked out ($A4DE). */
static void tower_fight(Mm4Machine *m, uint8_t x)
{
    uint8_t y, k;
    if (R(O_TIMER + x) == 0u && (R(O_FRAME + x) == 6u || R(O_FRAME + x) == 8u)) {
        R(0x11) = 0u;
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_TYPE + y) == 0x25u) { ++R(0x11); }
        }
        if (R(0x11) != 2u && !mm4_free_slot_y(m, &y)) {
            R(0x10) = 0x10u;
            mm4_spawn_offset(m, x, y, 0x10u);
            R(O_TYPE + y) = 0x25u;
            R(O_BOX + y) = 0xCEu;
            R(O_HP + y) = 1u;
            R(O_V0 + y) = 0x40u;
            R(O_V1 + y) = 1u;
            R(O_V3 + y) = 0x0Cu;
            R(O_DIR + y) = 2u;
            R(O_VXSUB + y) = 0u;
            R(O_VX + y) = 2u;
        }
    }
    R(0x04) = x;                                       /* $A479 */
    for (k = 0x15u; k != 0x10u; --k) {
        if (R(O_ANIM + k) == 0x17u && R(O_FRAME + k) == 5u) {
            tower_knock(m, k);
            continue;
        }
        if (R(O_YHI + k) != 0u || R(O_Y + k) >= 0xB6u) {
            tower_lift(m, k);
            continue;
        }
        while (!mm4_shot_hits(m, k)) {                 /* $A4A3 */
            R(0x00) = RD(0xA5B5u + R(0xA0));
            y = R(0x10);
            if (R(O_ANIM + y) == 0x23u) { ++R(0x00); }
            mm4_slot_clear(m, y);
            R(O_V0 + k) = (uint8_t)(R(O_V0 + k) + R(0x00));
            if (R(O_V0 + k) >= 2u) {
                R(O_V0 + k) = 0u;
                mm4_anim_set(m, k, 0x17u);
                break;
            }
        }
    }
    x = R(0x04);
    tower_line(m, x);
}

/* $A55B (type $25): the flier: every 8 frames of its time a step toward
 * Mega Man ($F7A6, its animation $A5A5, speed set 0: $FD17); gone off
 * screen. */
static void tower_flier(Mm4Machine *m, uint8_t x)
{
    if (!(R(O_FLAGS + x) & 0x80u)) {
        mm4_slot_gone(m, x);
        return;
    }
    if ((R(O_V0 + x) | R(O_V1 + x)) != 0u) {
        unsigned s = (unsigned)R(O_V0 + x) - 1u;
        R(O_V0 + x) = (uint8_t)s;
        R(O_V1 + x) = (uint8_t)(R(O_V1 + x) - ((s >> 8) & 1u));
        if ((R(O_V0 + x) & 7u) == 0u) {
            uint8_t y;
            (void)mm4_steer_player(m, x, NULL);
            y = R(O_V3 + x);
            R(O_ANIM + x) = RD(0xA5A5u + y);
            mm4_way_speed(m, x, y, 0u);
        }
    }
    mm4_move_dir_x_free(m, x);
    mm4_face_dir(m, x);
    mm4_move_dir_y_free(m, x);
}

/* $3DAA67 (type $4B, the tower beaten): slots 6-23 cleared, a chain of
 * bursts (type $3C) in slot 22, the split off ($F0 = 0, $F1 = $88). */
static void tower_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    (void)x;
    for (y = 0x17u; y != 5u; --y) { mm4_slot_clear(m, y); }
    R(O_ANIM + 0x16u) = 0x62u;                         /* $F490 with Y = $16 */
    R(0x0540u + 0x16u) = 0u;
    R(0x0570u + 0x16u) = 0u;
    R(O_TYPE + 0x16u) = 0x3Cu;
    R(0xF0) = 0u;
    R(0xF1) = 0x88u;
}

/* $3DA877 (type $3A, the head-thrower beaten): on screen $0A its wall's
 * blocks drawn away first ($1C = $1A, $A8BE; then $3E: the tiles gone,
 * the burst at $50,$C0); a chain of bursts (type $3C). */
static void thrower_dead(Mm4Machine *m, uint8_t x)
{
    if (R(O_XHI + x) == 0x0Au) {
        uint8_t y;
        if (R(0x1D) & 0x80u) { return; }
        R(0x1C) = 0x1Au;
        y = R(O_V0 + x);
        ++R(O_V0 + x);
        R(0x1D) = RD(0xA8BEu + y);
        if (R(O_V0 + x) != 5u) { return; }
        ++R(0x3E);
    }
    mm4_slot_gone(m, x);                               /* $A89A */
    R(O_BOX + x) = 0u;
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x3Cu;
    if (R(O_XHI + x) != 0x0Au) { return; }
    R(O_X + x) = 0x50u;
    R(O_Y + x) = 0xC0u;
}

/* ---- type $1A: the turret that aims ($3A97E3) --------------------------------------------- */

/* $9899: every 8 frames its way a step toward Mega Man ($F7A6; straight
 * up or down taken as the side it faces), its animation ($98DD).
 * Returns the carry it leaves (c: the one it was given). */
static int turret_aim(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    if (R(O_V4 + x) != 0u && --R(O_V4 + x) != 0u) { return c; }
    y = mm4_steer_player(m, x, &c);
    if (y == 0u) {
        y = (R(O_FLAGS + x) & 0x40u) ? 1u : 0x0Fu;
    } else {
        c = y >= 8u;
        if (y == 8u) { y = (R(O_FLAGS + x) & 0x40u) ? 7u : 9u; }
    }
    R(O_V2 + x) = y;
    R(O_ANIM + x) = RD(0x98DDu + y);
    R(O_V4 + x) = 8u;
    return c;
}

/* $9823: aimed, a shot (type $1B, $98ED-$9915) every 30 frames, $0468 of
 * them; then waiting again ($97E3). */
static void turret_fire(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y, i;
    (void)turret_aim(m, x, c);
    if (R(O_V1 + x) == 0u || --R(O_V1 + x) != 0u) { return; }
    ++R(O_ANIM + x);
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x1Bu;
    i = R(O_V2 + x);
    R(O_DIR + y) = RD(0x97C3u + i);
    R(O_VXSUB + y) = RD(0x98EDu + i);
    R(O_VX + y) = RD(0x9901u + i);
    R(O_VYSUB + y) = RD(0x98F1u + i);
    R(O_VY + y) = RD(0x9905u + i);
    R(0x10) = RD(0x9915u + i);
    mm4_spawn_offset(m, x, y, 0x18u);
    R(O_BOX + y) = 0x8Fu;
    R(O_V4 + x) = 0x10u;
    R(O_V1 + x) = 0x1Eu;
    if (--R(O_V0 + x) != 0u) { return; }
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    R(O_V2 + x) = 0u;
    set_routine(m, x, 0x97E3u);
}

/* $97E3: aiming; every 60 frames, by the random number (c: the carry),
 * a volley of $98D5 shots now or later (at most three waits). */
static void turret(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t a;
    c = turret_aim(m, x, c);
    if (R(O_V1 + x) != 0u) {
        --R(O_V1 + x);
        return;
    }
    {
        unsigned s = (unsigned)R(0xE4) + R(0xE6) + (c ? 1u : 0u);
        R(0xE6) = (uint8_t)s;
        c = s > 0xFFu;
        a = (uint8_t)(s & 3u);
    }
    if (a != 0u) {
        ++R(O_V0 + x);
        if (R(O_V0 + x) != 3u) {
            R(O_V1 + x) = 0x3Cu;
            return;
        }
        a = 3u;
        c = 1;
    }
    R(O_V0 + x) = RD(0x98D5u + ((a + R(0xE5) + (c ? 1u : 0u)) & 7u));   /* $9809 */
    R(O_V1 + x) = 0x3Cu;
    set_routine(m, x, 0x9823u);
    turret_fire(m, x, 1);
}

/* ---- type $30: the one that throws its head ($3A9B07) ----------------------------------------- */

/* $9C8E: the slot of type $00 (23 down to 8); none: slot 7 cleared ($FCCF)
 * and 7. */
static uint8_t find_type(Mm4Machine *m)
{
    uint8_t y;
    for (y = 0x17u; y != 7u; --y) {
        if (R(O_TYPE + y) != 0u && R(O_TYPE + y) == R(0x00)) { return y; }
    }
    mm4_slot_clear(m, y);
    return y;
}

/* $9B07: every $79 frames, facing Mega Man, its head (type $31) off. */
static void thrower(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x79u; }
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_anim_set(m, x, 0x53u);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(O_BOX + x) = 0xC2u;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x31u;
    mm4_spawn_at(m, x, y, 0x54u);
    R(O_FLAGS + y) &= 0xBFu;
    R(O_BOX + y) = 0x82u;
    R(O_HP + y) = 0x12u;
    set_routine(m, x, 0x9B51u);
}

/* $9B56 (type $31): the head: at its frame 0 it bursts into six (type
 * $32, $9C0F-$9C2D) and hides; back together (frame 1), home to its body
 * (type $30, $9B07 again). */
static void thrower_head(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_TIMER + x) != 4u) { return; }
    if (R(O_FRAME + x) != 0u) {
        mm4_slot_gone(m, x);
        R(0x00) = 0x30u;
        y = find_type(m);
        if (R(O_TYPE + y) == 0u) { return; }
        R(O_ANIM + y) = 0x52u;                         /* $F490 */
        R(O_FRAME + y) = 0u;
        R(O_TIMER + y) = 0u;
        R(O_BOX + y) = 0x93u;
        R(O_V0 + y) = 0u;
        R(O_FLAGS + y) &= 0xBFu;
        set_routine(m, y, 0x9B07u);
        return;
    }
    R(O_FLAGS + x) |= 4u;                              /* $9B93 */
    set_routine(m, x, 0x9C0Eu);
    R(0xE7) = (uint8_t)(R(0xE5) + R(0xE7) + 1u);       /* the CMP #$04's carry */
    R(O_V0 + x) = RD(0x9B52u + (R(0xE7) & 3u));
    R(0x0E) = 5u;
    R(0x0F) = x;
    do {
        uint8_t i;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x32u;
        R(0x10) = RD(0x9C0Fu + R(0x0E));
        mm4_spawn_offset(m, x, y, 0x55u);
        R(O_FLAGS + y) |= 8u;
        R(O_V0 + y) = R(O_V0 + x);
        R(O_V1 + y) = R(O_V0 + x);
        i = R(0x0E);
        R(O_VXSUB + y) = RD(0x9C15u + i);
        R(O_VX + y) = RD(0x9C1Bu + i);
        R(O_VYSUB + y) = RD(0x9C21u + i);
        R(O_VY + y) = RD(0x9C27u + i);
        R(O_DIR + y) = RD(0x9C2Du + i);
        R(O_BOX + y) = 0x8Du;
    } while (!(--R(0x0E) & 0x80u));
}

/* $9C33 (type $32): a piece: out, then back the way it came; home, the
 * head shown again ($9B56 at frame 1). */
static void thrower_piece(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_TIMER + x) = 0u;
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    R(O_FLAGS + x) &= 0xBFu;
    if (--R(O_V0 + x) != 0u) { return; }
    if (R(O_FRAME + x) == 0u) {
        ++R(O_FRAME + x);
        R(O_DIR + x) ^= 0x0Fu;
        R(O_V0 + x) = R(O_V1 + x);
        return;
    }
    mm4_slot_gone(m, x);
    R(0x00) = 0x31u;
    y = find_type(m);
    if (R(O_TYPE + y) == 0u) { return; }
    R(O_FLAGS + y) &= 0xFBu;
    R(O_FRAME + y) = 1u;
    R(O_TIMER + y) = 0u;
    set_routine(m, y, 0x9B56u);
}

/* ---- types $42/$43: the walker that throws items ($3BA2B9) -------------------------------- */

/* $A2CD: within 32 px, it stops (animation $59): at frame 4 an item
 * (type $44, $A3B5/$A3C5 by the random number), at 7 it flies off ($A378). */
static void walker_stop(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    int c;
    mm4_face_dir(m, x);
    if (R(O_ANIM + x) != 0x59u) {
        if (mm4_dist_x(m, x, &c) >= 0x20u) { return; }
        set_routine(m, x, 0xA2CDu);
        mm4_anim_set(m, x, 0x59u);
        return;
    }
    if (R(O_FRAME + x) == 7u) {
        R(O_V0 + x) = 0x50u;
        set_routine(m, x, 0xA378u);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
        mm4_anim_set(m, x, 0x58u);
        return;
    }
    if (R(O_FRAME + x) != 4u) { return; }
    ++R(O_FRAME + x);
    R(O_TIMER + x) = 0u;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x44u;
    R(O_SPAWN + y) = R(O_SPAWN + x);
    R(O_BOX + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 1u;
    R(O_VY + y) = 4u;
    R(O_DIR + y) = R(O_DIR + x);
    R(0xE7) = (uint8_t)(R(0xE5) + R(0xE7));            /* the carry clear ($FB6C) */
    R(0x0E) = (uint8_t)(R(0xE7) & 0x0Fu);
    a = RD((R(O_TYPE + x) == 0x43u ? 0xA3C5u : 0xA3B5u) + R(0x0E));
    mm4_spawn_at(m, x, y, a);
    R(O_Y + y) = (uint8_t)(R(O_Y + y) - 0x0Cu);
}

/* $A2B9: walking (probe $0E/$22). */
static void walker(Mm4Machine *m, uint8_t x)
{
    mm4_face_dir(m, x);
    if (!mm4_move_vertical(m, x, 0x0Eu)) { return; }
    if (mm4_move_dir_x(m, x, 0x22u)) { mm4_turn(m, x); }
    walker_stop(m, x);
}

/* $A378: a pause, then up and away (faster), gone off the top. */
static void walker_fly(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_DIR + x) = 8u;
        mm4_anim_set(m, x, 0x6Du);
        return;
    }
    if (R(O_FRAME + x) == 4u) { R(O_TIMER + x) = 0u; }
    s = (unsigned)R(O_VYSUB + x) + 0x40u;
    R(O_VYSUB + x) = (uint8_t)s;
    R(O_VY + x) = (uint8_t)(R(O_VY + x) + (s >> 8));
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* $A3D5 (type $44): the item falls (landed: a placed item, $A3FA) and
 * flies (a wall stops it); touched, taken ($BC4A). */
static void walker_item(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_move_vertical(m, x, 0x0Eu)) { set_routine(m, x, 0xA3FAu); }
    c = mm4_move_dir_x(m, x, 0x18u);
    R(O_FLAGS + x) &= 0xBFu;
    if (c) { R(O_DIR + x) = 0u; }
    mm4_item_placed(m, x);
}

/* ---- type $64: the steering flier ($3BABD5) ------------------------------------------------ */

static void swooper(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    ++R(O_V0 + x);
    if ((R(O_V0 + x) & 7u) != 0u) {
        mm4_move_dir_x_free(m, x);
        mm4_move_dir_y_free(m, x);
        return;
    }
    y = mm4_steer_player(m, x, NULL);
    R(O_VXSUB + x) = RD(0xAC01u + y);
    R(O_VX + x) = RD(0xAC15u + y);
    R(O_VYSUB + x) = RD(0xAC05u + y);
    R(O_VY + x) = RD(0xAC19u + y);
}

/* ---- type $B7: the crawler ($3BB780) ------------------------------------------------------ */

/* $B780: crawling ($0.C0; 2 px a frame when level with Mega Man), turning
 * at walls and edges. */
static void crawler(Mm4Machine *m, uint8_t x)
{
    int c;
    R(O_VXSUB + x) = 0xC0u;
    R(O_VX + x) = 0u;
    if (mm4_dist_y(m, x, &c) < 8u) {
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 2u;
    }
    (void)mm4_move_vertical(m, x, 0x0Eu);
    if (!(R(0x0045u + (R(O_DIR + x) & 1u)) & 0x10u) || mm4_move_dir_x(m, x, 0x18u)) {
        R(O_DIR + x) ^= 3u;
    }
    R(O_FLAGS + x) &= 0xBFu;
}

/* ---- Ring Man (type $75, $38AA6A) ---------------------------------------------------------- */

/* $ABEC: carry: two of his rings (type $01) out already. */
static int rings_out(Mm4Machine *m)
{
    uint8_t y;
    R(0x00) = 0u;
    for (y = 0x17u; y != 7u; --y) {
        if (R(O_TYPE + y) != 0u && R(O_TYPE + y) == R(0x01)) { ++R(0x00); }
    }
    return R(0x00) >= 2u;
}

/* $AC0D: a ring (type $76) thrown: out for (the distance + $20) / 6 + 1
 * frames at 6 px, back twice as long. */
static void ring_throw(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x2Bu);
    mm4_spawn_offset(m, x, y, 0x10u);
    R(O_FLAGS + y) |= 8u;
    R(O_TYPE + y) = 0x76u;
    R(O_BOX + y) = 0x80u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 6u;
    R(O_DIR + y) = R(O_DIR + x);
    R(O_V1 + y) = R(O_DIR + x);
    R(O_V2 + y) = x;
    R(0x00) = (uint8_t)(mm4_dist_x(m, x, &c) + 0x20u);
    R(0x01) = 6u;
    R(0x0F) = y;
    mm4_divide8(m);
    y = R(0x0F);
    ++R(0x02);
    R(O_V0 + y) = R(0x02);
    R(O_V3 + y) = (uint8_t)(R(0x02) << 1);
}

static void ring_face_throw(Mm4Machine *m, uint8_t x)
{
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    ring_throw(m, x);
}

/* $AA6A: waiting ($0468) then a jump ($AABB, 6.52 up); else a ring
 * thrown standing (animation $11) unless two are out. */
static void ring_man(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_VYSUB + x) = 0x52u;
        R(O_VY + x) = 6u;
        set_routine(m, x, 0xAABBu);
        mm4_anim_set(m, x, 0x0Cu);
        return;
    }
    if (R(O_ANIM + x) != 0x11u) {
        R(0x01) = 0x76u;
        if (!rings_out(m)) {
            mm4_anim_set(m, x, 0x11u);
            return;
        }
        R(O_V0 + x) = 0x1Eu;
        return;
    }
    if (R(O_FRAME + x) == 2u) { ring_face_throw(m, x); return; }
    if (R(O_FRAME + x) != 4u) { return; }
    mm4_anim_set(m, x, 9u);
    R(O_V0 + x) = 0x1Eu;
}

/* $AABB: the jump: frame 1 the take-off (8 px up), in the air (frame 2:
 * falling, a ring thrown unless two are out: $AB3D), landed (frame 3 ->
 * 4), frame 5: the run at Mega Man ($AB63). */
static void ring_jump(Mm4Machine *m, uint8_t x)
{
    uint8_t f = R(O_FRAME + x);
    if (f == 2u && (R(O_VY + x) & 0x80u)) {
        R(0x01) = 0x76u;
        if (rings_out(m)) { ++R(O_FRAME + x); }
        set_routine(m, x, 0xAB3Du);
        mm4_anim_set(m, x, 0x0Du);
        return;
    }
    if (f == 2u || f == 3u) {                          /* $AAE6 */
        R(O_TIMER + x) = 0u;
        if (mm4_move_vertical(m, x, 0x0Cu)) { ++R(O_FRAME + x); }
        return;
    }
    if (f == 1u) {
        ++R(O_FRAME + x);
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 8u);
        return;
    }
    if (f != 5u) { return; }
    {
        int c;
        uint8_t a;
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        set_routine(m, x, 0xAB63u);
        a = (uint8_t)(mm4_dist_x(m, x, &c) + 0x20u);
        c = a & 1u;                                    /* the LSR's carry */
        R(O_V1 + x) = (uint8_t)(a >> 1);
        R(O_V3 + x) = 0u;
        R(O_V2 + x) = (uint8_t)((R(0xE6) - R(0xE5) - (c ? 0u : 1u)) & 3u);
        if (R(O_V2 + x) == 0u) { ++R(O_V2 + x); }
        mm4_anim_set(m, x, 0x0Au);
    }
}

/* $AB3D: the throw in the air: at frame 2 a ring, at 4 back to the jump
 * (landing). */
static void ring_air_throw(Mm4Machine *m, uint8_t x)
{
    (void)mm4_move_vertical(m, x, 0x0Cu);
    if (R(O_FRAME + x) == 2u) { ring_face_throw(m, x); return; }
    if (R(O_FRAME + x) != 4u) { return; }
    set_routine(m, x, 0xAABBu);
    --R(O_ANIM + x);
    R(O_FRAME + x) = 3u;
}

/* $AB63: the run ($0480 frames; a wall ends it): B pressed, the $0498th
 * time a ring thrown back at Mega Man if he is behind; then 32 frames'
 * rest and waiting ($AA6A). */
static void ring_run(Mm4Machine *m, uint8_t x)
{
    if (R(O_V4 + x) != 0u) {
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        if (--R(O_V4 + x) != 0u) { return; }
        set_routine(m, x, 0xAA6Au);
        return;
    }
    if (mm4_move_dir_x(m, x, 0x14u)) {
        if (R(O_ANIM + x) != 0x0Au) { goto throwing; }
        goto rest;
    }
    if (R(O_ANIM + x) != 0x0Au) { goto throwing; }
    if (--R(O_V1 + x) == 0u) { goto rest; }
    if (!(R(0x14) & 0x40u)) { return; }
    ++R(O_V3 + x);
    if (R(O_V3 + x) != R(O_V2 + x)) { goto throwing; }
    R(0x01) = 0x76u;
    if (rings_out(m)) { return; }
    if (R(O_DIR + x) & 1u) {
        if (R(O_X + x) >= R(O_X)) { return; }
    } else if (R(O_X + x) < R(O_X)) {
        return;
    }
    ++R(O_ANIM + x);
    return;
rest:                                                  /* $AB9A */
    R(O_V4 + x) = 0x20u;
    mm4_anim_set(m, x, 9u);
    return;
throwing:                                              /* $ABD8 */
    if (R(O_FRAME + x) == 6u) { ring_throw(m, x); return; }
    if (R(O_FRAME + x) != 8u) { return; }
    --R(O_ANIM + x);
    R(O_FRAME + x) = 3u;
}

/* $AC77: 8 frames, then the ring turns home ($AC87). */
static void ring_turn_soon(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 8u;
    set_routine(m, x, 0xAC87u);
}

/* $ACE9: moving; the time up: $AC77; home (within 20 px of its thrower): gone. */
static void ring_move(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    unsigned lo, hi;
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) == 0u) { ring_turn_soon(m, x); }
    y = R(O_V2 + x);                                   /* $ACF7 */
    lo = (unsigned)R(O_X + x) - R(O_X + y);
    hi = (unsigned)R(O_XHI + x) - R(O_XHI + y) - ((lo >> 8) & 1u);
    a = (uint8_t)lo;
    if (hi > 0xFFu) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    if (a >= 0x14u) { return; }
    if (R(O_Y + x) >= R(O_Y + y)) { a = (uint8_t)(R(O_Y + x) - R(O_Y + y)); }
    else { a = (uint8_t)((uint8_t)((R(O_Y + x) - R(O_Y + y)) ^ 0xFFu) + 1u); }
    if (a >= 0x14u) { return; }
    mm4_slot_gone(m, x);
}

/* $ACA6: homing: at its thrower ($F70F), its way kept on a side it
 * already goes (the bits of $0480), speed set $10 ($FD17). */
static void ring_home(Mm4Machine *m, uint8_t x)
{
    R(0x00) = mm4_aim_slot(m, x, R(O_V2 + x));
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

/* $AC87: the turn: its way at its thrower, for $04B0 frames ($ACA6 after). */
static void ring_turn(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V0 + x) != 0u) { return; }
    set_routine(m, x, 0xACA6u);
    R(0x00) = mm4_aim_slot(m, x, R(O_V2 + x));
    R(O_V0 + x) = R(O_V3 + x);
    if (R(O_V0 + x) == 0u) { ring_home(m, x); return; }
    mm4_way_speed(m, x, R(0x00), 0x10u);
    ring_move(m, x);
}

/* $AC6C (type $76): out straight its time. */
static void ring_out(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    ring_turn_soon(m, x);
}

int mm4_routine_ring(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3DA000u: bridge(m, x); return 1;
    case 0x3DA0CBu: bridge_grow(m, x); return 1;
    case 0x3DA1A4u: bridge_shrink(m, x); return 1;
    case 0x3DA33Bu: tower(m, x); return 1;
    case 0x3DA356u: tower_rise(m, x); return 1;
    case 0x3DA3D7u: tower_shake(m, x); return 1;
    case 0x3DA416u: tower_fight(m, x); return 1;
    case 0x3DA55Bu: tower_flier(m, x); return 1;
    case 0x3DAA67u: tower_dead(m, x); return 1;
    case 0x3DA877u: thrower_dead(m, x); return 1;
    case 0x3A97E3u: turret(m, x, c); return 1;
    case 0x3A9823u: turret_fire(m, x, c); return 1;
    case 0x3A9925u: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $1B: its shot */
    case 0x3A9B07u: thrower(m, x); return 1;
    case 0x3A9B51u: case 0x3A9C0Eu: return 1;                 /* RTS: waiting */
    case 0x3A9B56u: thrower_head(m, x); return 1;
    case 0x3A9C33u: thrower_piece(m, x); return 1;
    case 0x3BA2B9u: walker(m, x); return 1;
    case 0x3BA2CDu: walker_stop(m, x); return 1;
    case 0x3BA378u: walker_fly(m, x); return 1;
    case 0x3BA3D5u: walker_item(m, x); return 1;
    case 0x3BA3FAu: mm4_item_placed(m, x); return 1;
    case 0x3BABCFu: mm4_move_dir_x_free(m, x); (void)mm4_move_y_free(m, x); return 1;   /* type $63 */
    case 0x3BABD5u: swooper(m, x); return 1;
    case 0x3BB780u: crawler(m, x); return 1;
    case 0x38AA64u: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $72 */
    case 0x38AA6Au: ring_man(m, x); return 1;
    case 0x38AABBu: ring_jump(m, x); return 1;
    case 0x38AB3Du: ring_air_throw(m, x); return 1;
    case 0x38AB63u: ring_run(m, x); return 1;
    case 0x38AC6Cu: ring_out(m, x); return 1;
    case 0x38AC87u: ring_turn(m, x); return 1;
    case 0x38ACA6u: ring_home(m, x); return 1;
    default: return 0;
    }
}
