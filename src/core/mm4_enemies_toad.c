/* mm4_enemies_toad.c -- the enemies of Toad Man's stage ($22 = 1) and
 * Toad Man, transcribed from banks $3A/$3B/$3D and $38 (docs/MM456_PORT_PLAN.md,
 * P5). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_XSUB    0x0318u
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
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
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

/* ---- type $18: the flier that drops three ($3A96A2) ------------------------------------ */

/* $973E: its Y speed less $0.10 a frame, Y moved (no terrain), X by its way ($F413). */
static void flier_move(Mm4Machine *m, uint8_t x)
{
    unsigned s = (unsigned)R(O_VYSUB + x) - 0x10u;
    R(O_VYSUB + x) = (uint8_t)s;
    R(O_VY + x) = (uint8_t)(R(O_VY + x) - ((s >> 8) & 1u));
    s = (unsigned)R(O_YSUB + x) + R(O_VYSUB + x);
    R(O_YSUB + x) = (uint8_t)s;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + R(O_VY + x) + (s >> 8));
    mm4_move_dir_x_free(m, x);
}

/* $96A2: first, its arc ($1.F0 down, less each frame), $42 frames, three
 * drops 16 frames apart at its starting height; then off at 3 px a frame
 * ($9762). */
static void flier(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) == 0u) {
        R(O_VYSUB + x) = 0xF0u;
        R(O_VY + x) = 1u;
        R(O_V0 + x) = 0x42u;
        R(O_V2 + x) = 0x10u;
        R(O_V3 + x) = 3u;
        R(O_V4 + x) = R(O_Y + x);
    }
    if (--R(O_V0 + x) == 0u) {                         /* $96CB */
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 3u;
        set_routine(m, x, 0x9762u);
        mm4_anim_set(m, x, 0x2Fu);
        return;
    }
    if (R(O_V3 + x) != 0u && --R(O_V2 + x) == 0u) {   /* $96E4 */
        unsigned s;
        --R(O_V3 + x);
        R(0x0F) = x;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_DIR + y) = R(O_DIR + x);
        R(O_TYPE + y) = 0x19u;
        mm4_spawn_at(m, x, y, 0x31u);
        R(O_Y + y) = R(O_V4 + x);
        s = (unsigned)((R(O_DIR + x) & 1u) ? 1u : 0xFFu) + R(0xFC);
        R(O_X + y) = (uint8_t)s;
        R(O_XHI + y) = (uint8_t)(R(0xF9) + (s >> 8));
        if (m->wide_spawn != 0u) {                     /* WIDE SPAWN: from the wide view's edge */
            long wl, wr, wx = (long)R(O_XHI + y) * 256L + R(O_X + y);
            mm4_wide_edges(m, &wl, &wr);
            wx += (R(O_DIR + x) & 1u) ? -wl : wr;
            R(O_X + y) = (uint8_t)wx;
            R(O_XHI + y) = (uint8_t)((unsigned long)wx >> 8);
        }
        R(O_BOX + y) = 0xCEu;
        R(O_HP + y) = 1u;
        R(O_VXSUB + y) = 0x33u;                        /* $9689 */
        R(O_VX + y) = 1u;
        R(O_VYSUB + y) = 0xF0u;
        R(O_VY + y) = 1u;
        R(O_V0 + y) = R(O_V0 + x);
        R(O_V2 + x) = 0x10u;
    }
    flier_move(m, x);
}

/* $9766 (type $19): a drop falls as its parent's arc until its time is
 * up, then flies at Mega Man, one of 16 ways ($97AB-$97DB). */
static void flier_drop(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (--R(O_V0 + x) != 0u) {
        flier_move(m, x);
        return;
    }
    y = mm4_aim_player(m, x);
    R(O_DIR + x) = RD(0x97C3u + y);
    mm4_anim_set(m, x, RD(0x97D3u + y));
    y &= 7u;
    R(O_VXSUB + x) = RD(0x97ABu + y);
    R(O_VX + x) = RD(0x97B7u + y);
    R(O_VYSUB + x) = RD(0x97AFu + y);
    R(O_VY + x) = RD(0x97BBu + y);
    set_routine(m, x, 0x97A5u);
}

/* ---- type $1F: the hopper ($3A9A76) ------------------------------------------------------ */

/* $9A7C: a hop: its height by the random number ($E6 += $E4 and the carry
 * c; $9AFF/$9B03), 1 px a frame; crouched $20 frames first ($9AAA). */
static void hopper_hop(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    R(0xE6) = (uint8_t)(R(0xE6) + R(0xE4) + (c ? 1u : 0u));
    y = (uint8_t)(R(0xE6) & 3u);
    R(O_VYSUB + x) = RD(0x9AFFu + y);
    R(O_VY + x) = RD(0x9B03u + y);
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 1u;
    R(O_V0 + x) = 0x20u;
    set_routine(m, x, 0x9AAAu);
}

/* $9AAA: crouched (the count), then frame 2 in the air (landed: frame 3;
 * a wall: stopped), frame 3's end: the next hop (turned if stopped). */
static void hopper_go(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
        ++R(O_FRAME + x);
        return;
    }
    a = R(O_FRAME + x);
    if (a == 2u) {                                     /* $9ADF */
        R(O_TIMER + x) = 0u;
        if (mm4_move_vertical(m, x, 0x0Cu)) {
            ++R(O_FRAME + x);
            return;
        }
        if (!mm4_move_dir_x(m, x, 0x14u)) { return; }
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
        return;
    }
    if (a != 3u || R(O_TIMER + x) != 9u) { return; }
    if (R(O_VX + x) == 0u) { mm4_turn(m, x); }
    R(O_FRAME + x) = 0u;
    hopper_hop(m, x, 1);                               /* the CMP #$09's carry */
    hopper_go(m, x);
}

static void hopper(Mm4Machine *m, uint8_t x)
{
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    hopper_hop(m, x, (R(O_DIR + x) & 4u) != 0u);       /* $F4F6's RORs: bit 2 */
    hopper_go(m, x);
}

/* ---- type $35: the one that drops from the ceiling ($3A9D6C) ------------------------------ */

/* $9D6C: hidden (flags bit 2) until Mega Man is within $3C px; then it
 * falls (probe $0A), and landed opens ($9DAA). */
static void dropper(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_FLAGS + x) & 4u) {
        if (mm4_dist_x(m, x, &c) >= 0x3Cu) { return; }
        R(O_FLAGS + x) &= 0xFBu;
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 1u;
        return;
    }
    if (!mm4_move_down(m, x, 0x0Au)) { return; }
    mm4_anim_set(m, x, 0x5Du);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    set_routine(m, x, 0x9DAAu);
}

/* $9DAA: open at frame 7: animation $60, still ($9DC9). */
static void dropper_open(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) < 7u) { return; }
    mm4_anim_set(m, x, 0x60u);
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
    set_routine(m, x, 0x9DC9u);
}

/* $9DC9: animation $5F: walking (probe $0E/$18, turning at walls); else at
 * frame 8 a shot (type $36), at frame 9 walking ($C0 box, 8 px lower). */
static void dropper_walk(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_ANIM + x) == 0x5Fu) {
        if (!mm4_move_vertical(m, x, 0x0Eu)) { return; }
        if (!mm4_move_dir_x(m, x, 0x18u)) { return; }
        mm4_turn(m, x);
        return;
    }
    if (R(O_TIMER + x) != 2u) { return; }
    if (R(O_FRAME + x) == 9u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 8u);
        R(O_BOX + x) = 0xC0u;
        mm4_anim_set(m, x, 0x5Fu);
        return;
    }
    if (R(O_FRAME + x) != 8u) { return; }
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x36u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 2u;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x11u);
    mm4_spawn_offset(m, x, y, 0x61u);
    R(O_BOX + y) = 0xDAu;
    R(O_HP + y) = 1u;
}

/* ---- type $61: the climber ($3BA9A7) --------------------------------------------------- */

/* $AAA5 */
static void climber_face(Mm4Machine *m, uint8_t x)
{
    R(O_FLAGS + x) &= 0xBFu;
}

/* $A9E7: turned about. */
static void climber_turn(Mm4Machine *m, uint8_t x)
{
    R(O_DIR + x) ^= 3u;
    climber_face(m, x);
}

/* $A9A7: along the floor or ceiling ($0468 frames, probe $22 above: a
 * wall ahead or no ceiling turns it); within 64 px of Mega Man: it lets
 * go ($AA11), animation $91. */
static void climber(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_x(m, x, &c) < 0x40u) {
        set_routine(m, x, 0xAA11u);
        mm4_fall_speed(m, x);
        R(O_DIR + x) = 4u;
        mm4_anim_set(m, x, 0x91u);
        return;
    }
    if (R(O_V0 + x) != 0u) {                           /* $A9C5 */
        --R(O_V0 + x);
        (void)mm4_move_up(m, x, 0x22u);
        if ((R(0x0045u + ((R(O_DIR + x) & 1u) << 1)) & 0x10u) && !mm4_move_dir_x(m, x, 0x2Cu)) {
            climber_face(m, x);
            return;
        }
        climber_turn(m, x);
        return;
    }
    R(O_VYSUB + x) = 0u;                               /* $A9F2 */
    R(O_VY + x) = 1u;
    R(O_V0 + x) = 0x14u;
    if ((R(O_DIR + x) & 3u) == 0u) { mm4_face_player(m, x); return; }
    R(O_DIR + x) = 0u;
}

/* $AA11: frames 1-4: 8 px off, down (or up, $0420 = 8) to the floor (the
 * ceiling); frame 4: down: walking on the floor ($AA8D, animation $92);
 * up: back on the ceiling ($A9A7, animation $90). */
static void climber_drop(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_FRAME + x);
    if (a == 1u) {
        R(O_Y + x) = R(O_DIR + x) == 4u ? (uint8_t)(R(O_Y + x) + 8u) : (uint8_t)(R(O_Y + x) - 8u);
        ++R(O_FRAME + x);
        a = 2u;
    }
    if (a == 2u) {                                     /* $AA6D */
        int c;
        R(O_TIMER + x) = 0u;
        if (R(O_DIR + x) == 4u) { c = mm4_move_vertical(m, x, 0x21u); }
        else { c = mm4_move_up(m, x, 0x22u); }
        if (c) { ++R(O_FRAME + x); }
        return;
    }
    if (a != 4u) { return; }
    if (R(O_DIR + x) == 4u) {
        set_routine(m, x, 0xAA8Du);
        mm4_face_player(m, x);
        mm4_anim_set(m, x, 0x92u);
        return;
    }
    set_routine(m, x, 0xA9A7u);                        /* $AA39 */
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 1u;
    mm4_anim_set(m, x, 0x90u);
}

/* $AA8D: walking on the floor (probe $21/$2C); Mega Man 64 px away or
 * more: back up to the ceiling ($AA11 with $0420 = 8, animation $93). */
static void climber_walk(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_x(m, x, &c) >= 0x40u) {
        set_routine(m, x, 0xAA11u);
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 2u;
        R(O_DIR + x) = 8u;
        mm4_anim_set(m, x, 0x93u);
        return;
    }
    if (!mm4_move_vertical(m, x, 0x21u)) { return; }
    if (mm4_move_dir_x(m, x, 0x2Cu)) { climber_turn(m, x); return; }
    climber_face(m, x);
}

/* ---- type $70: the jumper that leaves a trail ($3BAE4F) ------------------------------------ */

/* $AE4F: walking (probe $1C, turning at walls), facing Mega Man; within
 * 64 px, a high jump ($6.52 up, $1.33 across), $60: the height it keeps
 * leaving pieces at ($AE94). */
static void jumper(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_move_dir_x(m, x, 0x1Cu)) { mm4_turn(m, x); }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (mm4_dist_x(m, x, &c) >= 0x40u) { return; }
    R(O_VYSUB + x) = 0x52u;
    R(O_VY + x) = 6u;
    R(O_VXSUB + x) = 0x33u;
    R(O_VX + x) = 1u;
    set_routine(m, x, 0xAE94u);
    R(O_V0 + x) = 0x60u;
    R(O_V1 + x) = R(O_Y + x);
    mm4_anim_set(m, x, 0x99u);
}

/* $AE94: in the air (no terrain): each new row class ($D2FC probe 2, its
 * top bits) under it leaves a piece (type $80, 16 px lower unless class
 * $60 -- then it lands, $AEFC); below where it started, done ($0498). */
static void jumper_air(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    (void)mm4_move_y_free(m, x);
    mm4_move_dir_x_free(m, x);
    if (R(O_V2 + x) != 0u) { return; }
    mm4_probe_row(m, x, 2u);
    a = (uint8_t)(R(0x10) & 0xE0u);
    if (a == R(O_V0 + x)) {
        if (R(O_V1 + x) >= R(O_Y + x)) { return; }
        ++R(O_V2 + x);
        return;
    }
    R(O_V0 + x) = a;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x80u;
    R(O_BOX + y) = 0u;
    mm4_spawn_at(m, x, y, 0xA4u);
    R(O_Y + y) = (uint8_t)(R(O_Y + y) & 0xF0u);
    R(O_FLAGS + y) &= 0xBFu;
    if (R(O_V0 + x) != 0x60u) {
        R(O_Y + y) = (uint8_t)(R(O_Y + y) + 0x10u);
        return;
    }
    set_routine(m, x, 0xAEFCu);
}

/* $AEFC: down to where it started; then walking again ($AF19 -> $AE4F at a wall). */
static void jumper_land(Mm4Machine *m, uint8_t x)
{
    (void)mm4_move_y_free(m, x);
    if (R(O_V1 + x) >= R(O_Y + x)) { return; }
    R(O_Y + x) = R(O_V1 + x);
    mm4_anim_set(m, x, 0x98u);
    set_routine(m, x, 0xAF19u);
    if (!mm4_move_dir_x(m, x, 0x1Cu)) { return; }
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 2u;
    set_routine(m, x, 0xAE4Fu);
}

/* $AF19 */
static void jumper_walk(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_dir_x(m, x, 0x1Cu)) { return; }
    R(O_VXSUB + x) = 0u;
    R(O_VX + x) = 2u;
    set_routine(m, x, 0xAE4Fu);
}

/* ---- type $2B: the snail, the mid-boss ($3DA602) ------------------------------------------- */

/* $A5C5: Mega Man held while it comes (state 9 from 0). */
static void snail_hold(Mm4Machine *m)
{
    if (R(0x30) == 0u) { R(0x30) = 9u; }
}

/* $A7CD: hit only from frame $0B of its animation on (box bit 6). */
static void snail_box(Mm4Machine *m, uint8_t x)
{
    R(O_BOX + x) |= 0x40u;
    if (R(O_FRAME + x) < 0x0Bu) { R(O_BOX + x) &= 0xBFu; }
}

/* $A602: it drops in (no terrain) to $7F; at frame 3 its shell drawn a
 * block a time ($1C/$1D: blocks $A806); after six, it wakes ($A67D):
 * X $B0, Mega Man let go, slots 21/22 shown, its palette ($A822). */
static void snail(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    snail_hold(m);
    (void)mm4_move_y_free(m, x);
    if (R(O_Y + x) > 0x7Fu) {
        R(O_Y + x) = 0x7Fu;
        if (R(O_FRAME + x) != 3u) { return; }
        if (!(R(0x1D) & 0x80u)) {
            R(0x1C) = 0x1Cu;
            y = R(O_V0 + x);
            ++R(O_V0 + x);
            R(0x1D) = RD(0xA806u + y);
            if (R(O_V0 + x) == 6u) {
                int i;
                mm4_anim_set(m, x, 0x36u);
                R(O_X + x) = 0xB0u;
                set_routine(m, x, 0xA67Du);
                R(0x30) = 0u;
                R(0x053E) &= 0xFBu;
                R(0x053D) &= 0xFBu;
                R(O_V0 + x) = 0x8Cu;
                R(O_V1 + x) = 0u;
                R(O_V2 + x) = 0u;
                for (i = 7; i >= 0; --i) {
                    R(0x0604u + (unsigned)i) = RD(0xA822u + (unsigned)i);
                    R(0x0624u + (unsigned)i) = RD(0xA822u + (unsigned)i);
                }
                R(0x18) = 0xFFu;
            }
        }
    }
    R(O_TIMER + x) = 0u;
}

/* $A6AC: a bomb (type $2C) lobbed from its mouth, far by how far Mega
 * Man is ($A81C/$A81F). */
static void snail_bomb(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a, i;
    int c;
    R(O_V1 + x) = 0u;
    R(O_V0 + x) = 0x8Cu;
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_spawn_at(m, x, y, 0x39u);
    R(O_X + y) = 0xD4u;
    R(O_Y + y) = 0x60u;
    R(O_TYPE + y) = 0x2Cu;
    R(O_BOX + y) = 0xCEu;
    R(O_HP + y) = 2u;
    R(0x0F) = x;
    a = mm4_dist_x(m, x, &c);
    i = a < 0x41u ? 0u : a < 0x61u ? 1u : 2u;
    R(O_VYSUB + y) = 0xE5u;
    R(O_VY + y) = 4u;
    R(O_VXSUB + y) = RD(0xA81Cu + i);
    R(O_VX + y) = RD(0xA81Fu + i);
    R(O_DIR + y) = 2u;
}

/* $A721: its eye flies out at Mega Man (one of the ways $A80C has; the
 * speeds $A82A-$A83F), $A75F. */
static void snail_eye(Mm4Machine *m, uint8_t x)
{
    uint8_t y, d;
    R(O_V1 + x) = 1u;
    y = mm4_aim_player(m, x);
    d = RD(0xA80Cu + y);
    if (d == 0u) { return; }
    R(O_DIR + x) = d;
    y = (uint8_t)(y - 9u);
    R(O_VYSUB + x) = RD(0xA82Au + y);
    R(O_VY + x) = RD(0xA831u + y);
    R(O_VXSUB + x) = RD(0xA838u + y);
    R(O_VX + x) = RD(0xA83Fu + y);
    set_routine(m, x, 0xA75Fu);
    R(O_V0 + x) = 0u;
}

/* $A67D: every $8C frames, by the random number ($E4 += $E5 and the
 * carry of $A7CD's CMP): a bomb or the eye, neither three times running
 * ($0480 the last, $0498 the count). */
static void snail_wait(Mm4Machine *m, uint8_t x)
{
    int c;
    snail_box(m, x);
    c = R(O_FRAME + x) >= 0x0Bu;
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    R(0xE4) = (uint8_t)(R(0xE4) + R(0xE5) + (c ? 1u : 0u));
    if ((R(0xE4) & 3u) != 0u) {
        if (R(O_V1 + x) != 0u) {
            R(O_V2 + x) = 0u;                          /* $A6A7 */
            snail_bomb(m, x);
            return;
        }
        R(O_V2 + x) = (uint8_t)((R(O_V2 + x) + 1u) & 3u);
        if (R(O_V2 + x) == 0u) {
            R(O_V2 + x) = 0u;                          /* $A71C */
            snail_eye(m, x);
            return;
        }
        snail_bomb(m, x);
        return;
    }
    if (R(O_V1 + x) == 0u) {                           /* $A708 */
        R(O_V2 + x) = 0u;
        snail_eye(m, x);
        return;
    }
    R(O_V2 + x) = (uint8_t)((R(O_V2 + x) + 1u) & 3u);
    if (R(O_V2 + x) == 0u) {
        R(O_V2 + x) = 0u;
        snail_bomb(m, x);
        return;
    }
    snail_eye(m, x);
}

/* $A75F: the eye out: moving (no terrain), bounced at the screen's
 * edges ($10, $D0: its way reversed, 20 frames' rest); back at $B0: home
 * ($A67D). */
static void snail_eye_fly(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    snail_box(m, x);
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    R(O_FLAGS + x) &= 0xBFu;
    if (R(O_DIR + x) & 1u) {                           /* $A7AA: going right: home? */
        if (R(O_X + x) <= 0xB0u) { return; }
        R(O_X + x) = 0xB0u;
        R(O_Y + x) = 0x80u;
        R(O_V0 + x) = 0x8Cu;
        set_routine(m, x, 0xA67Du);
        mm4_anim_set(m, x, 0x36u);
        return;
    }
    if (R(O_X + x) <= 0x10u) {
        R(O_X + x) = 0x10u;
    } else {
        a = 0x10u;
        if (R(O_Y + x) > 0x10u) {
            a = 0xD0u;
            if (R(O_Y + x) <= 0xD0u) { return; }
        }
        R(O_Y + x) = a;
    }
    R(O_V0 + x) = 0x14u;                               /* $A79C */
    R(O_DIR + x) ^= 0x0Fu;
}

/* $A7E5 (type $2C): its bomb: falls (probe $11) and flies ($1A); the
 * ground or a wall: it bursts (type $83, animation $62). */
static void snail_bomb_fly(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_vertical(m, x, 0x11u) && !mm4_move_dir_x(m, x, 0x1Au)) { return; }
    mm4_slot_gone(m, x);
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x83u;
    R(O_BOX + x) = 0xB7u;
}

/* $A846 (type $2D, the snail beaten): its shell's blocks drawn back ($A806
 * at screen $F9), then slots 6-23 cleared and a burst (type $3C) in slot 22. */
static void snail_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x1D) & 0x80u) { return; }
    R(0x1C) = R(0xF9);
    y = R(O_V0 + x);
    ++R(O_V0 + x);
    R(0x1D) = RD(0xA806u + y);
    if (R(O_V0 + x) != 6u) { return; }
    for (y = 0x17u; y != 5u; --y) { mm4_slot_clear(m, y); }
    R(0x0558u + 0x16u) = 0x62u;                        /* $F490 with Y = $16 */
    R(0x0540u + 0x16u) = 0u;
    R(0x0570u + 0x16u) = 0u;
    R(O_TYPE + 0x16u) = 0x3Cu;
}

/* ---- the big burst (types $3B, $47, $83: $3A9F85) --------------------------------------------- */

/* $9F94: pieces (type $80, animation $62) at the offsets $9FDF, one then
 * two every other frame, nine in all; then gone. */
static void burst_go(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_V0 + x), y;
    if (a != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        a = 1u;
    }
    R(0x0E) = a;
    R(0x0F) = x;
    do {
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x80u;
        R(O_BOX + y) = 0u;
        R(O_HP + y) = 0u;
        R(0x10) = RD(0x9FDFu + R(O_V1 + x));
        mm4_spawn_offset(m, x, y, 0x62u);
        ++R(O_V1 + x);
    } while (!(--R(0x0E) & 0x80u));
    R(O_V0 + x) = 2u;
    if (R(O_V1 + x) == 9u) { mm4_slot_gone(m, x); }
}

/* $9FE8 (type $3C): a mid-boss's end: five big bursts (type $3B, the
 * offsets $A02B) 6 frames apart; then gone. */
static void burst_chain(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_sfx_x(m, 0x28u, x);
    R(O_TYPE + y) = 0x3Bu;
    R(O_BOX + y) = 0u;
    R(0x10) = RD(0xA02Bu + R(O_V1 + x));
    mm4_spawn_offset(m, x, y, 0x62u);
    R(O_V0 + x) = 6u;
    if (++R(O_V1 + x) == 5u) { mm4_slot_gone(m, x); }
}

/* $3DA5D3 (type $90, a mid-boss beaten): slots 6-23 cleared, a chain of
 * bursts (type $3C) in slot 23, the palette's $0608.. from $0610. */
static void midboss_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int i;
    (void)x;
    for (y = 0x17u; y != 5u; --y) { mm4_slot_clear(m, y); }
    R(0x0558u + 0x17u) = 0x62u;                        /* $F490 with Y = $17 */
    R(0x0540u + 0x17u) = 0u;
    R(0x0570u + 0x17u) = 0u;
    R(O_TYPE + 0x17u) = 0x3Cu;
    for (i = R(0x22) == 3u ? 3 : 7; i >= 0; --i) {
        R(0x0608u + (unsigned)i) = R(0x0610);
        R(0x0628u + (unsigned)i) = R(0x0610);
    }
    R(0x18) = 0xFFu;
}

static void burst(Mm4Machine *m, uint8_t x)
{
    mm4_sfx_x(m, 0x28u, x);
    set_routine(m, x, 0x9F94u);
    burst_go(m, x);
}

/* ---- Toad Man (type $8D, $38B747) --------------------------------------------------------- */

/* $B747: facing Mega Man, $40 frames; B pressed (his shot's answer): a
 * jump at Mega Man ($B7A7, 6 px up, across by the distance / $30); the
 * time up: the rain dance ($B7DA, animation $43). */
static void toad(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x40u; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (--R(O_V0 + x) == 0u) {
        set_routine(m, x, 0xB7DAu);
        mm4_anim_set(m, x, 0x43u);
        return;
    }
    if (!(R(0x14) & 0x40u)) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 6u;
    R(0x01) = mm4_dist_x(m, x, &c);
    R(0x03) = 0x30u;
    R(0x00) = 0u;
    R(0x02) = 0u;
    mm4_divide16(m, x);
    R(O_VXSUB + x) = R(0x04);
    R(O_VX + x) = R(0x05);
    set_routine(m, x, 0xB7A7u);
    mm4_anim_set(m, x, 0x42u);
}

/* $B81E: back to waiting. */
static void toad_back(Mm4Machine *m, uint8_t x)
{
    set_routine(m, x, 0xB747u);
    mm4_anim_set(m, x, 0x41u);
}

/* $B7A7: the jump (frame 1: in the air, landed frame 2; frame 3: done). */
static void toad_jump(Mm4Machine *m, uint8_t x)
{
    uint8_t f = R(O_FRAME + x);
    if (f == 3u) { toad_back(m, x); return; }
    if (f != 1u) { return; }
    R(O_TIMER + x) = 0u;
    if (mm4_move_vertical(m, x, 0x0Au)) {
        ++R(O_FRAME + x);
        return;
    }
    if (mm4_move_dir_x(m, x, 0x32u) && !(R(O_VY + x) & 0x80u)) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 0u;
    }
}

/* $B7DA: the dance: shot before frame 8, it stops; at frame 8 the acid
 * rain ($013A: 120 frames of it, $0145 him): 8 frames in, Mega Man hurt
 * ($3A8000) unless safe. */
static void toad_dance(Mm4Machine *m, uint8_t x)
{
    if (R(O_V1 + x) == 0u) {
        if (R(O_FRAME + x) != 8u) {
            if (mm4_shot_hits(m, x)) { return; }
            toad_back(m, x);
            return;
        }
        mm4_anim_set(m, x, 0x6Eu);
        R(O_V1 + x) = 0x80u;
        R(0x0145) = x;
        R(0x013B) = 0u;
        R(0x013A) = 0x78u;
    }
    if (R(O_V1 + x) == 0x78u && R(0x3C) == 0u && R(0x30) < 6u) { mm4_player_touched(m, x); }
    if (--R(O_V1 + x) != 0u) { return; }
    toad_back(m, x);
}

int mm4_routine_toad(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3A96A2u: flier(m, x); return 1;
    case 0x3A9762u: mm4_move_dir_x_free(m, x); return 1;
    case 0x3A9766u: flier_drop(m, x); return 1;
    case 0x3A97A5u: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;
    case 0x3A9A76u: hopper(m, x); return 1;
    case 0x3A9AAAu: hopper_go(m, x); return 1;
    case 0x3A9D6Cu: dropper(m, x); return 1;
    case 0x3A9DAAu: dropper_open(m, x); return 1;
    case 0x3A9DC9u: dropper_walk(m, x); return 1;
    case 0x3A9E3Cu: mm4_move_dir_x_free(m, x); return 1;     /* type $36: its shot */
    case 0x3A9F85u: burst(m, x); return 1;
    case 0x3A9F94u: burst_go(m, x); return 1;
    case 0x3A9FE8u: burst_chain(m, x); return 1;
    case 0x3DA5D3u: midboss_dead(m, x); return 1;
    case 0x3BA9A7u: climber(m, x); return 1;
    case 0x3BAA11u: climber_drop(m, x); return 1;
    case 0x3BAA8Du: climber_walk(m, x); return 1;
    case 0x3BAE4Cu: mm4_move_dir_x_free(m, x); return 1;     /* type $6E */
    case 0x3BAE4Fu: jumper(m, x); return 1;
    case 0x3BAE94u: jumper_air(m, x); return 1;
    case 0x3BAEFCu: jumper_land(m, x); return 1;
    case 0x3BAF19u: jumper_walk(m, x); return 1;
    case 0x3DA602u: snail(m, x); return 1;
    case 0x3DA67Du: snail_wait(m, x); return 1;
    case 0x3DA75Fu: snail_eye_fly(m, x); return 1;
    case 0x3DA7E5u: snail_bomb_fly(m, x); return 1;
    case 0x3DA846u: snail_dead(m, x); return 1;
    case 0x38B747u: toad(m, x); return 1;
    case 0x38B7A7u: toad_jump(m, x); return 1;
    case 0x38B7DAu: toad_dance(m, x); return 1;
    default: return 0;
    }
}
