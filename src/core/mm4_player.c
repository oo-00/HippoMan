/* mm4_player.c -- Mega Man 4's player, bank $3C $8000 (with $3D at
 * $A000), transcribed.  See mm4_player.h.
 *
 * Mega Man is slot 0; his state is $30: 0 standing and walking, 1 in the
 * air, 2 sliding, 3 on a ladder, 6 hurt, 7 dead, $0A beaming in (READY,
 * then the beam).  $31 is the way he faces, $32/$33 the shooting pose
 * (its timer, and the animation offset it adds), $35 the buster's charge,
 * $36 the charge's palette step, $37/$38 his walking speed. */
#include "core/mm4_player.h"

#include "core/mm4_enemies.h"
#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_stage.h"
#include "core/mm4_weapons.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define WR(a, v)  mm4_wr(m, (uint16_t)(a), (uint8_t)(v))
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
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_FLASH   0x05B8u

/* Pads ($14 new, $16 held). */
#define P_A       0x80u
#define P_B       0x40u
#define P_START   0x10u
#define P_UP      0x08u
#define P_DOWN    0x04u

static void anim(Mm4Machine *m, uint8_t a) { mm4_anim_set(m, 0u, a); }

/* ---- helpers ---------------------------------------------------------------------------- */

/* $8B38: Wily's stage $0E: Mega Man behind the background near its
 * pillars ($8C28...). */
static void stage_0e(Mm4Machine *m)
{
    uint8_t y, a;
    if (R(0x22) != 0x0Eu) { return; }
    R(O_FLAGS) = (uint8_t)(R(O_FLAGS) & 0xDFu);
    for (y = 0u; ; ) {
        if (R(O_XHI) < RD(0x8C28u + y)) { return; }
        if (R(O_XHI) == RD(0x8C28u + y)) {
            a = (uint8_t)(R(O_X) - RD(0x8C33u + y));
            if (R(O_X) < RD(0x8C33u + y)) { a = (uint8_t)(-a); }
            if (a < 0x18u) {
                a = (uint8_t)(R(O_Y) - RD(0x8C3Eu + y));
                if (R(O_Y) < RD(0x8C3Eu + y)) { a = (uint8_t)(-a); }
                if (a < 0x10u) {
                    R(O_FLAGS) = (uint8_t)(R(O_FLAGS) | 0x20u);
                    return;
                }
            }
        }
        ++y;                                           /* $8B7D: ten, the eleventh only once $AC = $FF */
        if (y == 0x0Bu) { return; }
        if (y == 0x0Au && R(0xAC) != 0xFFu) { return; }
    }
}

/* $93C9 / $93D1: the conveyor's push reset (stage 8's). */
static void push_reset(Mm4Machine *m)
{
    R(0xA3) = 0u;
    R(0xA7) = 0u;
    R(0xA8) = 0u;
    R(0xA5) = 1u;
    R(0xA6) = 0u;
}

static void push(Mm4Machine *m, int c);

/* $9458: the ice's push ($39 its way, $3B.$3A its speed) and the facing;
 * returns the carry: c when there is none, else clear. */
static int ice_push(Mm4Machine *m, int c)
{
    R(0x39) = R(0xA3);
    if (R(0xA3) == 0u) { return c; }
    R(0x3A) = R(0xA7);
    R(0x3B) = R(0xA8);
    push(m, c);
    mm4_face_dir(m, 0u);
    return 0;
}

/* $93A1 / $93F0: the momentum $A8.$A7 less $A6.$A5 (below zero: all reset,
 * returns 0); then $A6.$A5 a unit less (below zero -- or, for the slide,
 * at zero -- back to 1). */
static int ice_slow(Mm4Machine *m, int zero)
{
    unsigned s = (unsigned)R(0xA7) - R(0xA5);
    unsigned t = (unsigned)R(0xA8) - R(0xA6) - ((s >> 8) & 1u);
    R(0xA7) = (uint8_t)s;
    R(0xA8) = (uint8_t)t;
    if (t > 0xFFu) {
        push_reset(m);
        return 0;
    }
    s = (unsigned)R(0xA5) - 1u;
    t = (unsigned)R(0xA6) - ((s >> 8) & 1u);
    R(0xA5) = (uint8_t)s;
    R(0xA6) = (uint8_t)t;
    if (t > 0xFFu || (zero && (R(0xA5) | R(0xA6)) == 0u)) {
        R(0xA5) = 1u;
        R(0xA6) = 0u;
    }
    return 1;
}

/* $938F: stage 8's ice (sliding on after he stops, slower every 4
 * frames); else nothing. */
static void ice_slide(Mm4Machine *m)
{
    if (R(0x22) != 8u || R(0xA4) != 0xB0u) { return; }
    if ((R(0x95) & 3u) == 0u && !ice_slow(m, 1)) { return; }
    (void)ice_push(m, 1);
}

/* $93DB: stage 8's ice: a turn slows the momentum first; the way he
 * faces gains every other frame, up to his walking speed; carry: walk as
 * usual. */
static int ice_walk(Mm4Machine *m)
{
    unsigned s, t;
    if (R(0x22) != 8u || R(0xA4) != 0xB0u) {
        push_reset(m);
        return 1;
    }
    if (R(0xA3) != 0u && R(0xA3) != R(O_DIR)) {
        if (!ice_slow(m, 0)) { return 0; }
        return ice_push(m, 1);
    }
    R(0xA3) = R(O_DIR);                                /* $9419 */
    if (!(R(0x95) & 1u)) { return ice_push(m, 1); }
    s = (unsigned)R(0xA7) + R(0xA5);
    t = (unsigned)R(0xA8) + R(0xA6) + (s >> 8);
    R(0xA7) = (uint8_t)s;
    R(0xA8) = (uint8_t)t;
    s = (unsigned)R(O_VXSUB) - R(0xA7);
    t = (unsigned)R(O_VX) - R(0xA8) - ((s >> 8) & 1u);
    if (t > 0xFFu) {
        R(0xA7) = R(O_VXSUB);
        R(0xA8) = R(O_VX);
        return ice_push(m, 0);
    }
    s = (unsigned)R(0xA5) + 1u;                        /* $944B */
    t = (unsigned)R(0xA6) + (s >> 8);
    R(0xA5) = (uint8_t)s;
    R(0xA6) = (uint8_t)t;
    return ice_push(m, (int)(t >> 8));
}

/* $946E: on landing, the ice's momentum from the pads. */
static void land_momentum(Mm4Machine *m)
{
    R(0xA3) = (uint8_t)(R(0x16) & 3u);
    if (R(0xA3) == 0u) {
        push_reset(m);
        return;
    }
    R(0xA7) = R(O_VXSUB);
    R(0xA8) = R(O_VX);
    R(0xA5) = 0x1Au;
    R(0xA6) = 0u;
}

/* $92C5: the conveyors and wind ($39: pushing; stages 1 and 8); the carry
 * it is given kept (PHP/PLP), and rotated into $0F. */
static void push(Mm4Machine *m, int c)
{
    R(0x0F) = (uint8_t)((R(0x0F) >> 1) | (c ? 0x80u : 0u));
    if (R(0x39) == 0u) {
        if (R(0x22) == 8u) {                           /* $92E7: stage 8's */
            if (R(0xEF) == 0u) { return; }
            mm4_probe_row(m, 0u, 0x10u);
            if (R(0x10) != 0xC0u) { return; }
            if (R(0x30) == 2u) {
                R(O_VXSUB) = 0u;
                R(O_VX) = 2u;
            } else {
                R(O_VXSUB) = 0x80u;
                R(O_VX) = 0u;
            }
            return;
        }
        if (R(0x22) != 1u) { return; }
        if (R(0xF9) < 8u) {                            /* Toad's rain: in the air, blown left */
            if (R(0x0F) & 0x80u) { return; }
            R(0x39) = 2u;
        } else {                                       /* $9314: his sewers' currents */
            mm4_probe_row(m, 0u, 0x10u);
            R(0x00) = 1u;
            if (R(0x10) != 0x80u) {
                ++R(0x00);
                if (R(0x10) != 0xA0u) {
                    if (R(0x10) == 0xC0u) {            /* rising water: the fall slowed */
                        unsigned s = (unsigned)R(O_VYSUB) - 0x4Cu;
                        R(O_VYSUB) = (uint8_t)s;
                        R(O_VY) = (uint8_t)(R(O_VY) - ((s >> 8) & 1u));
                    }
                    return;
                }
            }
            R(0x39) = R(0x00);
        }
        R(0x3A) = 0x80u;                               /* $9343 */
        R(0x3B) = 0u;
    }
    {                                                  /* $934D: pushed $39's way at $3B.$3A */
        uint8_t f = R(O_FLAGS), vs = R(O_VXSUB), v = R(O_VX), d = R(O_DIR);
        R(O_VXSUB) = R(0x3A);
        R(O_VX) = R(0x3B);
        R(O_DIR) = R(0x39);
        (void)mm4_move_dir_x(m, 0u, R(0x30) == 2u ? 4u : 0u);
        R(O_DIR) = d;
        R(O_VX) = v;
        R(O_VXSUB) = vs;
        R(O_FLAGS) = f;
        R(0x39) = 0u;
    }
}

/* $948C: in water ($60 at probe $38), bubbles (slot 6, routine $66). */
static void bubbles(Mm4Machine *m)
{
    if (R(0x30) >= 5u || R(0x0306) != 0u) { return; }
    mm4_probe_row(m, 0u, 0x38u);
    if (R(0x10) != 0x60u) { return; }
    R(O_BOX + 6u) = 0u;
    mm4_spawn_at(m, 0u, 6u, 0x7Eu);
    {
        unsigned s = (unsigned)R(O_Y + 6u) - 4u;
        R(O_Y + 6u) = (uint8_t)s;
        if (s > 0xFFu) { return; }
    }
    R(O_TYPE + 6u) = 0x66u;
    R(O_FLAGS + 6u) &= 0xBFu;
    R(O_VYSUB + 6u) = 0u;
    R(O_VY + 6u) = 1u;
}

/* $8CCC: the Mega Buster.  B pressed: a shot (anim $18, sound $21) from the
 * first free slot of 1-3, unless a charged one is out; B held, the charge
 * ($35, counted in the frame's head); let go charged ($20 up), a bigger
 * shot (anim $21; $5C up: $20 and sound $3D), the charge's flash. */
void mm4_buster(Mm4Machine *m)
{
    uint8_t y;
    R(0x11) = 0x18u;
    R(0x12) = 0x21u;
    if (R(0x35) != 0u && R(0xA0) == 0u) {
        uint8_t a;
        unsigned x;
        if (R(0x16) & P_B) { return; }
        R(0x11) = 0x21u;
        R(0x36) = 7u;
        a = R(0x35);
        R(0x35) = 0u;
        if (a < 0x20u) { return; }
        ++R(0x36);
        if (a >= 0x40u) {
            ++R(0x36);
            if (a >= 0x5Cu) {
                R(0x36) = 0u;
                --R(0x11);
                R(0x12) = 0x3Du;
            }
        }
        y = (uint8_t)(R(0x36) << 2);                  /* $8D0C: the palette's step (one colour: no INY) */
        for (x = 0u; x < 3u; ++x) {
            R(0x0611u + x) = RD(0x929Eu + y);
            R(0x0631u + x) = RD(0x929Eu + y);
        }
        ++R(0x36);
        if (R(0x36) > 7u) { R(0x36) = 7u; }
    } else if (!(R(0x14) & P_B)) {
        return;
    }
    /* $8D35 */
    R(0x00) = 0u;
    R(0x35) = 1u;
    for (y = 3u; y != 0u; --y) {
        if (R(O_TYPE + y) == 0u) {
            R(0x00) = y;
        } else if (R(O_ANIM + y) == 0x20u || R(O_ANIM + y) == 0x23u) {
            return;                                   /* a charged shot out */
        }
    }
    y = R(0x00);
    if (y == 0u) { return; }
    if (R(0x30) == 3u && R(0xA0) == 0u && (R(0x16) & 3u)) {   /* on a ladder: turned */
        R(O_DIR) = (uint8_t)(R(0x16) & 3u);
        R(0x31) = R(O_DIR);
        mm4_face_dir(m, 0u);
    }
    R(0x32) = 0x10u;
    if (R(0x33) == 0u) {
        R(0x33) = 1u;
        ++R(O_ANIM);
    }
    R(O_DIR + y) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
    R(0x10) = (uint8_t)(R(O_DIR + y) & 1u);
    mm4_spawn_offset(m, 0u, y, R(0x11));
    if (R(0xA0) == 3u) { R(O_Y + y) = (uint8_t)(R(O_Y + y) + 8u); }
    mm4_sfx_x(m, R(0x12), 0u);
    R(O_VXSUB + y) = 0x33u;
    R(O_VX + y) = 4u;
    R(O_TYPE + y) = 2u;
    R(O_BOX + y) = 0u;
    if (R(O_ANIM + y) == 0x20u) { R(O_BOX + y) = 1u; }
}

/* $8CBD: the weapon's routine ($91EB/$91F9 by $A0). */
static void weapon(Mm4Machine *m)
{
    if (R(0xA0) == 0u) { mm4_buster(m); return; }
    mm4_weapon_fire(m);                                /* mm4_weapons.c */
}

/* $922B: Up on a ladder (probe 2's classes $45/$46 = $20): state 3, at
 * the ladder's middle. */
static void ladder_grab(Mm4Machine *m)
{
    if (!(R(0x16) & P_UP) || !(R(O_FLAGS) & 0x80u)) { return; }
    mm4_probe_col(m, 0u, 2u);
    if (R(O_YHI) != 0u) { return; }
    if (R(0x45) != 0x20u && R(0x46) != 0x20u) { return; }
    R(0x30) = 3u;
    R(O_X) = (uint8_t)((R(O_X) & 0xF0u) | 8u);
    R(O_VYSUB) = 0x4Cu;
    R(O_VY) = 1u;
    anim(m, (uint8_t)(0x0Au + R(0x33)));
}

/* $83F2: a platform object (slot 23 down to 8, $0528 bit 1) above his
 * slide, the one he'd stand up into; carry. */
static int platform_above(Mm4Machine *m)
{
    uint8_t x;
    for (x = 0x17u; x != 7u; --x) {
        int c;
        if (R(O_TYPE + x) == 0u || !(R(O_FLAGS + x) & 2u)) { continue; }
        R(O_ANIM) = 1u;
        c = mm4_player_touch(m, x);
        R(O_ANIM) = 0x10u;
        if (!c && R(O_Y) >= R(O_Y + x)) { return 1; }
    }
    return 0;
}

/* ---- the states --------------------------------------------------------------------------- */

/* $82C8 (state 1, and every state's fall): the Y speed and gravity; in the
 * air, the jump cut short when A is let go; landed, state 0.  Carry:
 * standing (and already state 0). */
static int air(Mm4Machine *m)
{
    int c;
    R(0xA4) = 0u;
    c = mm4_move_vertical(m, 0u, 0u);
    if (R(0x22) == 8u && (R(O_VY) & 0x80u)) {         /* stage 8: ice under him ($A4) */
        if (R(0x45) == 0xB0u || R(0x46) == 0xB0u || R(0x47) == 0xB0u) { R(0xA4) = 0xB0u; }
    }
    push(m, c);
    if (m->faults) { return 0; }
    if (c) {                                           /* $8320: on the ground */
        if (R(0x30) == 0u) { return 1; }
        mm4_sfx_x(m, 0x23u, 0u);
        R(0x30) = 0u;
        anim(m, (uint8_t)(0x04u + R(0x33)));
        land_momentum(m);
        R(0x0498) = 0u;
    } else {
        if (R(O_ANIM) != 7u) {
            anim(m, (uint8_t)(7u + R(0x33)));
            R(0x30) = 1u;
        }
        if (!(R(O_VY) & 0x80u)) {                      /* rising */
            if (R(0x0498) != 0u) { goto steer; }
            if (!(R(0x16) & P_A)) {
                R(O_VYSUB) = 0u;
                R(O_VY) = 0u;
            }
        }
        R(0x0498) = 0u;
    }
steer:                                                 /* $833D */
    R(O_DIR) = (uint8_t)(R(0x16) & 3u);
    R(0x31) = R(O_DIR);
    (void)mm4_move_dir_x(m, 0u, 0u);
    weapon(m);
    ladder_grab(m);
    return 0;
}

static void state_air(Mm4Machine *m) { (void)air(m); }

/* $83C3: the slide over if there is room to stand ($83D3: state 0). */
static void slide_stand(Mm4Machine *m)
{
    mm4_probe_row(m, 0u, 3u);
    if (R(0x10) & 0x10u) { return; }
    if (platform_above(m)) { return; }
    R(0x30) = 0u;
    R(O_VXSUB) = R(0x37) = 0x4Cu;
    R(O_VX) = R(0x38) = 1u;
    anim(m, 4u);
    mm4_fall_speed(m, 0u);
}

/* $8368 (the slide's body): a jump out of it (A, not Down, room above);
 * the way turned; on until the timer $34 runs out and he can stand. */
static void slide_body(Mm4Machine *m)
{
    if ((R(0x14) & P_A) && !(R(0x16) & P_DOWN)) {
        mm4_probe_row(m, 0u, 3u);
        if (R(0x10) == 0u && !platform_above(m)) {
            R(O_VXSUB) = R(0x37) = 0x4Cu;
            R(O_VX) = R(0x38) = 1u;
            R(O_VYSUB) = 0u;
            R(O_VY) = 5u;
            (void)air(m);
            return;
        }
    }
    if (R(0x16) & 3u) {                                /* $839D */
        R(0x00) = (uint8_t)(R(0x16) & 3u);
        if ((R(0x00) & R(0x31)) == 0u) {
            R(0x31) = R(0x00);
            R(O_DIR) = R(0x00);
            R(0x34) = 0u;
        }
    }
    if (!mm4_move_dir_x(m, 0u, 4u) && R(0x34) != 0u) {   /* $83B4 */
        if (--R(0x34) != 0u) { return; }
    }
    slide_stand(m);
}

/* $8353: state 2, sliding: off an edge ends it. */
static void state_slide(Mm4Machine *m)
{
    int c = mm4_move_vertical(m, 0u, 4u);
    push(m, c);
    if (m->faults) { return; }
    if (!c) {
        mm4_probe_row(m, 0u, 0x39u);
        if (!(R(0x10) & 0x10u)) {
            R(0x30) = 0u;                              /* $83D3 */
            R(O_VXSUB) = R(0x37) = 0x4Cu;
            R(O_VX) = R(0x38) = 1u;
            anim(m, 4u);
            mm4_fall_speed(m, 0u);
            return;
        }
    }
    slide_body(m);
}

/* $8130: state 0, on the ground: A jumps (Down+A slides, the dust in
 * slot 5), Down on a ladder's top climbs down, left/right walk (a step's
 * tiptoe first), B shoots, Up grabs a ladder. */
static void state_ground(Mm4Machine *m)
{
    uint8_t a;
    if (!air(m)) { return; }
    if (R(0x14) & P_A) {
        if (R(0x04B0) != 0u || !(R(0x16) & P_DOWN)) {  /* $8149: a jump */
            R(O_VYSUB) = 0u;
            R(O_VY) = 5u;
            (void)air(m);
            return;
        }
        /* $8156: a slide */
        R(0x08) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
        if (R(0x16) & 3u) { R(0x08) = (uint8_t)(R(0x16) & 3u); }
        mm4_probe_col(m, 0u, (uint8_t)((R(0x08) >> 1) + 6u));
        if (!(R(0x10) & 0x10u)) {
            R(0x31) = R(0x08);
            R(O_DIR) = R(0x08);
            R(0x34) = 0x1Au;
            R(0x30) = 2u;
            R(O_VXSUB) = R(0x37) = 0x80u;
            R(O_VX) = R(0x38) = 2u;
            anim(m, 0x10u);
            R(O_Y) = (uint8_t)(R(O_Y) + 2u);
            R(0x33) = 0u;
            R(0x32) = 0u;
            if (R(0x0305) == 0u) {
                a = 0x17u;
                if (R(0x22) == 1u && R(O_XHI) < 8u) { a = 0x31u; }
                mm4_spawn_at(m, 0u, 5u, a);
                R(O_TYPE + 5u) = 1u;
                R(O_BOX + 5u) = 0u;
            }
            slide_body(m);
            return;
        }
    }
    /* $81D6 */
    if ((R(0x16) & P_DOWN) && R(0x46) == 0x40u) {      /* down a ladder from its top */
        R(O_Y) = (uint8_t)(R(0x11) & 0xF0u);
        R(O_X) = (uint8_t)((R(O_X) & 0xF0u) | 8u);
        R(O_VYSUB) = 0x4Cu;
        R(O_VY) = 1u;
        R(0x30) = 3u;
        anim(m, (uint8_t)(0x14u + R(0x33)));
        goto tail;
    }
    if (R(0x04B0) != 0u) { goto stand; }
    a = R(O_ANIM);
    if (a == 4u || a == 5u) {                          /* $8243: landing */
        if (!(R(0x16) & 3u)) {
            a = (uint8_t)(0x0Du + R(0x33));            /* $8292 */
            anim(m, a);
            ice_slide(m);
            goto tail;
        }
        if (R(0x16) & 3u & R(0x31)) { goto walk; }
        goto step;
    }
    if (a == 0x0Du || a == 0x0Eu || a == 0x0Fu) {      /* $822B: the tiptoe */
        if (R(O_FRAME) == 0u) {
            ice_slide(m);
            goto tail;
        }
        if (!(R(0x16) & 3u)) { goto stand; }
        R(0x31) = (uint8_t)(R(0x16) & 3u);
        anim(m, (uint8_t)(4u + R(0x33)));
        goto walk;
    }
step:                                                  /* $824D */
    if (!(R(0x16) & 3u)) { goto stand; }
    R(0x31) = (uint8_t)(R(0x16) & 3u);
    anim(m, (uint8_t)(0x0Du + R(0x33)));
walk:                                                  /* $825D */
    R(O_DIR) = R(0x31);
    if (ice_walk(m)) { (void)mm4_move_dir_x(m, 0u, 0u); }
    if (m->faults) { return; }
    if (R(0x22) == 1u && R(O_XHI) < 8u && R(0x0305) == 0u) {   /* Toad's rain: splashes */
        mm4_spawn_at(m, 0u, 5u, 0x2Fu);
        R(O_TYPE + 5u) = 1u;
        R(O_BOX + 5u) = 0u;
    }
    goto tail;
stand:                                                 /* $8299 */
    a = (uint8_t)(1u + R(0x33));
    if (a != R(O_ANIM)) { anim(m, a); }
    ice_slide(m);
tail:                                                  /* $82A9 */
    weapon(m);
    ladder_grab(m);
    if (R(0xA0) == 5u && R(O_ANIM) == 1u && (R(0x16) & P_UP)) { anim(m, 0x38u); }
}

/* $8420: state 3, on a ladder: up/down climbs (off the top or onto the
 * ground below, back to state 0), A lets go; shooting holds him. */
static void state_ladder(Mm4Machine *m)
{
    uint8_t a;
    int y;
    weapon(m);
    if (R(0x33) != 0u) { return; }
    a = (uint8_t)(R(0x16) & 0x0Cu);
    if (a == 0u) {
        R(O_TIMER) = 0u;
    } else {
        R(O_DIR) = a;
        R(0x31) = a;
        if (mm4_move_dir_y(m, 0u, 0u)) {
            if (R(O_DIR) & 8u) { goto held; }
            goto off;
        }
    }
    mm4_probe_col(m, 0u, 2u);                          /* $8449: still a ladder? */
    for (y = 2; y >= 0; --y) {
        a = R(0x0045u + (unsigned)y);
        if (a == 0x20u || a == 0x40u) { break; }
    }
    if (y < 0) { goto off; }
    R(O_X) = (uint8_t)((R(O_X) & 0xF0u) | 8u);        /* $8460 */
    a = 0x0Au;
    if (R(0x46) == 0u && R(0x45) == 0u) { a = 0x14u; } /* at its top: the climb over */
    a = (uint8_t)(a + R(0x33));
    if (a != R(O_ANIM)) {
        anim(m, a);
        return;
    }
    goto let_go;
held:                                                  /* $8481 */
    R(O_TIMER) = 0u;
let_go:                                                /* $8486 */
    if (!(R(0x14) & P_A) || (R(0x16) & 0x0Cu)) { return; }
off:                                                   /* $8492 */
    R(0x44) = R(0x41);
    R(0x30) = 0u;
    mm4_fall_speed(m, 0u);
    R(0x31) = (R(O_FLAGS) & 0x40u) ? 1u : 2u;
}

/* $84AD: state 4, riding Rush Marine (animation $27 boarding, then $29):
 * steered by the pads ($854D-$857D), kept within $10-$E0, the buster;
 * a unit every 60 frames: out, he stands again (the Marine's CHR stream
 * $4A played out first). */
static void state_marine(Mm4Machine *m)
{
    uint8_t y;
    if (R(O_ANIM) == 0x27u) {
        if (R(O_FRAME) != 4u) { return; }
        anim(m, 0x29u);
    }
    y = (uint8_t)(R(0x16) & 0x0Fu);
    R(O_DIR) = y;
    R(O_VXSUB) = RD(0x854Du + y);
    R(O_VX) = RD(0x855Du + y);
    R(O_VYSUB) = RD(0x856Du + y);
    R(O_VY) = RD(0x857Du + y);
    (void)mm4_move_dir_y(m, 0u, 0x1Au);
    if (R(O_DIR) & 8u) {
        mm4_probe_row(m, 0u, 2u);
        if (R(0x10) != 0x60u) { mm4_snap_d9cd(m, 0u); }
    }
    if (R(O_Y) <= 0x10u) { R(O_Y) = 0x10u; }
    else if (R(O_Y) > 0xE0u) { R(O_Y) = 0xE0u; }
    (void)mm4_move_dir_x(m, 0u, 0x26u);
    mm4_buster(m);
    if (--R(0x0510) != 0u) { return; }
    R(0x0510) = 0x3Cu;
    mm4_weapon_use(m);
    if ((R(0xB3) & 0x7Fu) != 0u) { return; }
    anim(m, 7u);
    mm4_chr_stream_begin(m, 0x4Au);
    R(0x9A) = 0u;
    for (;;) {
        uint8_t f5 = R(0xF5), f6 = R(0xF6);            /* $FD05 */
        mm4_chr_stream_step(m);
        R(0xF6) = f6;
        R(0xF5) = f5;
        mm4_bankswitch(m);
        if (R(0x19) == 0u) { break; }
        mm4_frame_sprites(m, 1);
    }
    ++R(0x9A);
    R(0x30) = 0u;
}

/* $858D: state 5, on the Wire: once its hook holds (animation $3D) he is
 * pulled up (4 px a frame, a ceiling stops him: the buster); A or Down
 * lets go. */
static void state_wire(Mm4Machine *m)
{
    uint8_t a;
    if (R(0x055C) != 0x3Du) { return; }
    a = (uint8_t)(0x3Au + R(0x33));
    if (a != R(O_ANIM)) {
        anim(m, a);
        R(O_VYSUB) = 0u;
        R(O_VY) = 4u;
    }
    mm4_probe_row(m, 0u, 2u);
    R(0x44) = R(0x10);
    if (mm4_move_up(m, 0u, 0x25u)) { mm4_buster(m); }
    R(0x046C) = (uint8_t)(R(O_Y) - 0x0Eu);
    if ((R(0x14) & P_A) || (R(0x16) & P_DOWN)) {
        mm4_slot_clear(m, 4u);
        R(0x30) = 0u;
    }
}

/* $85DD: state 6, hurt: knocked back ($0480's probe set) away from the
 * way he faces, unless he was sliding (then only falling) or state 4;
 * at frame 9 of the animation, 60 frames safe ($3C) and back to the old
 * state ($0468: the slide, state 4, else standing). */
static void state_hurt(Mm4Machine *m)
{
    uint8_t a;
    if (R(0x0468) != 4u) {
        uint8_t keep;
        (void)mm4_move_vertical(m, 0u, R(0x0480));
        R(O_VXSUB) = 0x80u;
        R(O_VX) = 0u;
        keep = R(O_FLAGS);
        if (R(0x0468) != 2u) {
            if (!(R(O_FLAGS) & 0x40u)) { (void)mm4_move_right(m, 0u, R(0x0480)); }
            else { (void)mm4_move_left(m, 0u, (uint8_t)(R(0x0480) + 1u)); }
        }
        R(0x0334) = R(O_X);
        R(0x034C) = R(O_XHI);
        R(O_FLAGS) = keep;
    }
    if (R(O_FRAME) != 9u) { return; }
    R(0x3C) = 0x3Cu;
    R(O_FLASH) = 0x3Cu;
    a = R(0x0468);
    if (a == 4u) {
        R(0x30) = a;
        anim(m, 0x29u);
        return;
    }
    if (a == 2u) {
        R(0x30) = a;
        anim(m, 0x10u);
        R(0x34) = 0u;
        slide_stand(m);
        return;
    }
    R(0x30) = 0u;
    anim(m, 0u);
}

/* $865D: state 8, teleporting out: animation $32 (upright, flags $90,
 * sound $41); at its frame 4 he rises, faster every frame, and the stage
 * ends 120 frames on ($0133). */
static void state_teleport(Mm4Machine *m)
{
    if (R(O_ANIM) != 0x32u) {
        anim(m, 0x32u);
        R(O_FLAGS) = 0x90u;
        R(O_VYSUB) = 0u;
        R(O_VY) = 0u;
        R(0x33) = 0u;
        R(0x32) = 0u;
        mm4_sfx_x(m, 0x41u, 0u);
    }
    if (R(O_FRAME) != 4u || R(O_YHI) != 0u) { return; }
    {
        unsigned s;
        R(O_TIMER) = 0u;
        s = (unsigned)R(O_VYSUB) + 0x40u;
        R(O_VYSUB) = (uint8_t)s;
        R(O_VY) = (uint8_t)(R(O_VY) + (s >> 8));
        (void)mm4_sub_vy(m, 0u);
        R(0x0133) = 0x78u;
        R(0x0134) = 0u;
    }
}

/* $86AD: state 9, held while a boss arrives: falling to the ground,
 * standing, facing right. */
static void state_held(Mm4Machine *m)
{
    if (mm4_move_vertical(m, 0u, 0u) && R(O_ANIM) != 1u) { anim(m, 1u); }
    R(0x32) = 0u;
    R(0x33) = 0u;
    R(0x31) = 1u;
    R(O_DIR) = 1u;
    mm4_face_dir(m, 0u);
}

/* $87A7: state $0B, the victory: landed after $0148 frames standing (else
 * the fall's animation), he walks to the middle (a jump up a wall), jumps
 * (8 up) there, and floats at $6C while the orbs fly in; then down, and
 * out (state 8). */
static void state_victory(Mm4Machine *m)
{
    uint8_t a;
    int c;
    R(0x32) = 0u;
    R(0x33) = 0u;
    c = mm4_move_vertical(m, 0u, 0u);
    a = 7u;
    if (c) { a = R(0x0148) != 0u ? 1u : 4u; }
    if (a != R(O_ANIM)) { anim(m, a); }
    if (R(0x0148) != 0u) {
        --R(0x0148);
        return;
    }
    if (R(0x22) >= 8u) {                               /* $8844: the castles' */
        if (R(O_ANIM) == 4u) { R(0x30) = 8u; }
        return;
    }
    if (R(O_X) != 0x80u) {
        if (mm4_move_dir_x(m, 0u, 0u)) {
            R(O_VYSUB) = 0u;
            R(O_VY) = 5u;
        }
        if (R(O_DIR) & 1u) {                           /* $87EC */
            if (R(O_X) < 0x80u) { return; }
        } else if (R(O_X) > 0x80u) {
            return;
        }
        R(O_X) = 0x80u;                                /* $8805 */
        R(O_VYSUB) = 0u;
        R(O_VY) = 8u;
        return;
    }
    if (!(R(O_VY) & 0x80u)) { return; }                /* $8813 */
    R(0x00) = R(O_Y);
    if (R(O_Y) <= 0x6Cu) { return; }
    R(O_Y) = 0x6Cu;
    {
        uint8_t y;
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_TYPE + y) != 0u) { return; }
        }
    }
    R(O_Y) = R(0x00);
    if (R(O_ANIM) != 4u) { return; }
    R(0x30) = 8u;
}

/* $86CE: state $0A: READY (animation $33) to its frame $19, then the beam
 * falls in (animation $13) to the ground and lands (frame 4). */
static void state_beam(Mm4Machine *m)
{
    if (R(O_ANIM) != 0x13u) {
        if (R(O_FRAME) != 0x19u) { return; }
        anim(m, 0x13u);
        R(O_FLAGS) |= 0x40u;
        R(O_Y) = 0u;
        R(O_FLAGS) |= RD(0xC86Bu + R(0x22));
        if (R(0x22) == 0x0Eu) {
            if (R(0xF9) == 9u) {
                R(O_X) = 0x68u;
                R(0x27) = 0x68u;
            }
        } else if (R(0x22) == 1u && R(O_XHI) == 0x1Au) {
            R(O_FLAGS) &= 0xDFu;
        }
    }
    /* $8720 */
    mm4_probe_col(m, 0u, 2u);
    R(0x44) = R(0x10);
    if ((R(0x10) & 0x10u) || R(O_Y) < 0x40u) {         /* still above: falling through */
        mm4_move_y_free(m, 0u);
    } else {
        if (!mm4_move_vertical(m, 0u, 0u)) { goto hold; }
        if (R(O_FRAME) == 0u && R(O_TIMER) == 1u) { mm4_sfx_x(m, 0x33u, 0u); }
        if (R(O_FRAME) != 4u) { return; }
        anim(m, 1u);
        R(0x30) = 0u;
        R(0xA3) = 0u;
        R(0xA7) = 0u;
        R(0xA8) = 0u;
        R(0x31) = 1u;
        R(O_DIR) = 1u;
    }
hold:
    R(O_TIMER) = 0u;
}

/* ---- the frame ------------------------------------------------------------------------------- */

void mm4_player(Mm4Machine *m)
{
    uint8_t xr = 0x3Du;                                /* X as the frame loop calls: $3D */
    /* $8000: Bright Man's (stage 0) light, back after its time */
    if (R(0x22) == 0u && R(0x0135) == 0x40u) {
        unsigned t = ((unsigned)R(0x0143) | ((unsigned)R(0x0144) << 8)) - 1u;
        R(0x0143) = (uint8_t)t;
        R(0x0144) = (uint8_t)(t >> 8);
        if ((R(0x0143) | R(0x0144)) == 0u) {
            R(0x0136) = 0u;
            R(0x0137) = 0x30u;
            R(0x0135) = 0x80u;
        }
    }
    stage_0e(m);
    if (m->faults) { return; }
    if (R(0x32) != 0u && --R(0x32) == 0u) {            /* the shooting pose over */
        R(O_ANIM) = (uint8_t)(R(O_ANIM) - R(0x33));
        R(0x33) = 0u;
    }
    if (R(0xA0) == 0u) {
        if (R(0x36) != 0u) {                           /* the charge's flash, stepping */
            uint8_t y = (uint8_t)(R(0x36) << 2);
            for (xr = 0u; xr < 3u; ++xr, ++y) {
                R(0x0611u + xr) = RD(0x929Eu + y);
                R(0x0631u + xr) = RD(0x929Eu + y);
            }
            ++R(0x18);
            R(0x36) = (uint8_t)((R(0x36) + 1u) & 7u);
        } else if (R(0x35) != 0u && R(0x30) < 4u && (R(0x16) & P_B)) {   /* $8073: charging */
            ++R(0x35);
            if (R(0x35) == 0x32u) { mm4_sfx_x(m, 0x22u, xr); }
            if (R(0x35) >= 0x64u) {
                R(0x35) = 0x5Cu;
                mm4_sfx_x(m, 0x27u, xr);
            }
            {
                uint8_t a = (uint8_t)((R(0x35) >> 3) & 0xFCu);
                if (a != 0u) {                         /* its colours */
                    uint8_t y;
                    R(0x00) = a;
                    y = (uint8_t)(((R(0x35) >> 1) & 3u) | R(0x00));
                    R(0x0611) = R(0x0631) = RD(0x926Du + y);
                    R(0x0612) = R(0x0632) = RD(0x927Du + y);
                    R(0x0613) = R(0x0633) = RD(0x928Du + y);
                    ++R(0x18);
                }
            }
        }
    }
    if (R(0x3C) != 0u) {                               /* $80CF: safe after a hit, flashing */
        --R(0x3C);
        R(O_FLASH) = R(0x3C);
    }
    if (R(0xAD) != 0u) {                               /* frozen (a boss's arrival...) */
        R(O_TIMER) = 0u;
        --R(0xAD);
        return;
    }
    bubbles(m);
    switch (R(0x30)) {
    case 0x00: state_ground(m); break;
    case 0x01: state_air(m); break;
    case 0x02: state_slide(m); break;
    case 0x03: state_ladder(m); break;
    case 0x04: state_marine(m); break;
    case 0x05: state_wire(m); break;
    case 0x06: state_hurt(m); break;
    case 0x07: break;                                  /* dead: $865C is an RTS */
    case 0x08: state_teleport(m); break;
    case 0x09: state_held(m); break;
    case 0x0B: state_victory(m); break;
    case 0x0A: state_beam(m); break;
    case 0x0F: mm4_teleporter_trip(m); break;          /* $8A70: through a teleporter (mm4_enemies_wily2.c) */
    case 0x12: mm4_player_walk_end(m); break;          /* $8C65: the capsule beaten (mm4_enemies_wily2.c) */
    case 0x13: state_teleport(m); break;               /* the end: $865D, as state 8's */
    default:
        if (mm4_player_state_cossack(m)) { break; }    /* $0C, $0D, $10: Dr. Cossack's castle (mm4_enemies_cossack2.c) */
        mm4_fault(m, 0x3C0000u | (uint32_t)(RD(0x80FAu + R(0x30)) | (RD(0x810Eu + R(0x30)) << 8)));
        break;
    }
}
