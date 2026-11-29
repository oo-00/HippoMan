/* mm3_player.c -- Mega Man's states.  See mm3_player.h; labels are MM3's
 * addresses (tools/mm3_dis.py). */
#include "core/mm3_player.h"
#include "core/mm3_game.h"

#include "core/mm3_objects.h"
#include "core/mm3_menu.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define O_FLAGS   0x0300u
#define O_ID      0x0320u
#define O_XSUB    0x0340u
#define O_X       0x0360u
#define O_XSCR    0x0380u
#define O_Y       0x03C0u
#define O_YSCR    0x03E0u
#define O_VXSUB   0x0400u
#define O_VX      0x0420u
#define O_VYSUB   0x0440u
#define O_VY      0x0460u
#define O_HIT     0x0480u
#define O_DIR     0x04A0u
#define O_AI      0x0500u
#define O_SPRITE  0x0580u
#define O_FRAME   0x05A0u
#define O_ANIM    0x05C0u
#define O_TIMER   0x05E0u

#define ZSTATE    0x30u          /* the state */
#define ZFACING   0x31u          /* 1 right, 2 left */
#define ZSHOOT    0x32u          /* frames of the shooting pose left */
#define ZSLIDE    0x33u          /* frames of slide left */
#define ZWEAPON   0xA0u
#define ZENERGY   0xA2u          /* the weapons' energy, from $A2 */
#define ZPHASE_60 0x60u          /* the phase: 9 Doc Robots, $12 Wily, $FF past Break Man */

#define PRESSED   zjoy1_pressed_bits
#define HELD      zjoy1_pressed
#define B_A       0x80u
#define B_B       0x40u
#define B_UP      0x08u
#define B_DOWN    0x04u

#define T_SHOT_DX      0xD31Bu
#define T_SHOT_ANIM    0xD323u
#define T_SHOT_ID      0xD32Fu
#define T_SHOT_SLOTS   0xD33Du
#define T_SHOT_SFX     0xD349u
#define T_ENERGY_COST  0xDF1Bu
#define T_ENERGY_RATE  0xDF27u

#define A_STAND    0x01u
#define A_WALK     0x04u
#define A_JUMP     0x07u
#define A_CLIMB    0x0Au
#define A_LAND     0x0Du
#define A_SLIDE    0x10u
#define A_LADDER_TOP 0x14u

static void fire(Mm3Machine *m);

static void pose_shoot(Mm3Machine *m)            /* LD370 (A kept) */
{
    ++R(O_ANIM);
    if (R(ZWEAPON) == 0x0Au) { ++R(O_ANIM); }
}

static void pose_unshoot(Mm3Machine *m)          /* LD37F */
{
    --R(O_ANIM);
    if (R(ZWEAPON) == 0x0Au) { --R(O_ANIM); }
}

/* LD370's CMP #$0A leaves the carry the landing returns (LD007). */
static int pose_shoot_carry(Mm3Machine *m)
{
    pose_shoot(m);
    return R(ZWEAPON) >= 0x0Au;
}

/* LD355: the shooting pose runs out. */
static void shoot_timer(Mm3Machine *m)
{
    if (R(ZSHOOT) == 0u || --R(ZSHOOT) != 0u) { return; }
    pose_unshoot(m);
    if (R(O_ANIM) != A_WALK) {
        R(O_TIMER) = 0u;
        R(O_FRAME) = 0u;
    }
}

/* LCF3D: a step in direction A. */
static void step(Mm3Machine *m, uint8_t a)
{
    if (a & 1u) { (void)mm3_move_right(m, 0u, 0u); }
    else        { (void)mm3_move_left(m, 0u, 1u); }
}

/* LCF59: the pose, and B fires. */
static void shoot_check(Mm3Machine *m)
{
    shoot_timer(m);
    if (R(PRESSED) & B_B) { fire(m); }
}

/* ---- the buster -------------------------------------------------------------- */

static void use_energy_now(Mm3Machine *m);

/* LDECE: a weapon's energy used; the Rush Jet's run out, he falls. */
static void use_energy(Mm3Machine *m)
{
    if (R(ZWEAPON) >= 6u && (R(ZWEAPON) & 1u)) { return; }
    use_energy_now(m);
}

/* LDED8: (Rush, ridden) the energy counted down, whatever the weapon. */
static void use_energy_now(Mm3Machine *m)
{
    uint8_t y = R(ZWEAPON), a;
    ++R(0xB5u);
    if (R(0xB5u) != RD(T_ENERGY_RATE + y)) { return; }
    R(0xB5u) = 0u;
    {
        unsigned d = (unsigned)(R(ZENERGY + y) & 0x1Fu) - RD(T_ENERGY_COST + y);
        a = (d > 0xFFu) ? 0u : (uint8_t)d;
    }
    a |= 0x80u;
    R(ZENERGY + y) = a;
    if (a != 0x80u) { return; }
    if (y == 0x09u) {
        R(zchr_bank_data + 3u) = 2u;
        mm3_chr_bankswitch_update(m);
        mm3_set_anim(m, 0u, A_STAND);
        R(ZSTATE) = 0u;
    } else if (y != 0x0Bu) {
        return;
    }
    R(0x0301u) = 0u;
}

/* LD135: the weapon's shot into slot y (no test), from his hand. */
static void shot_place(Mm3Machine *m, uint8_t y)
{
    (void)mm3_sfx_queue(m, RD(T_SHOT_SFX + R(ZWEAPON)), R(ZWEAPON));
    R(O_FLAGS + y) = 0x80u;
    R(O_SPRITE + y) = (uint8_t)(((R(ZFACING) & 1u) << 6) | 0x90u);   /* ROR x3, AND #$40: bit 0 */
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 4u;
    R(O_DIR + y) = R(ZFACING);
    {
        uint8_t x = (uint8_t)(R(ZFACING) & 2u);
        unsigned s = (unsigned)R(O_X) + RD(T_SHOT_DX + x);
        R(O_X + y) = (uint8_t)s;
        R(O_XSCR + y) = (uint8_t)(R(O_XSCR) + RD(T_SHOT_DX + 1u + x) + (s >> 8));
    }
    R(O_Y + y) = R(O_Y);
    R(O_YSCR + y) = R(O_YSCR);
    R(O_HIT + y) = 0u;
    R(O_FRAME + y) = 0u;
    R(O_TIMER + y) = 0u;
    R(O_XSUB + y) = 0u;
    R(O_AI + y) = 0u;
    R(O_ANIM + y) = RD(T_SHOT_ANIM + R(ZWEAPON));
    R(O_ID + y) = RD(T_SHOT_ID + R(ZWEAPON));
    ++R(0x3Bu);
}

/* LD103: the shooting pose, and the shot into a free slot of the weapon's
 * (1-3).  Returns the carry: 1 = fired, *slot its slot. */
static int fire_buster(Mm3Machine *m, uint8_t *slot)
{
    uint8_t y;
    if (R(ZSHOOT) == 0u) { pose_shoot(m); }
    if (R(O_ANIM) != 0x05u && R(O_ANIM) != 0x0Eu && R(O_ANIM) != 0x0Fu) {
        R(O_FRAME) = 0u;
        R(O_TIMER) = 0u;
    }
    R(ZSHOOT) = 0x10u;
    for (y = RD(T_SHOT_SLOTS + R(ZWEAPON)); ; --y) {
        if (y == 0u) { *slot = 0u; return 0; }
        if (!(R(O_FLAGS + y) & 0x80u)) { break; }
    }
    shot_place(m, y);
    *slot = y;
    return 1;
}

/* LD212: the Gemini Laser, three at once (slots 1-3), held a while. */
static void fire_gemini(Mm3Machine *m)
{
    uint8_t y, i;
    if (!fire_buster(m, &y)) { return; }
    shot_place(m, (uint8_t)(y + 1u));
    shot_place(m, (uint8_t)(y + 2u));
    for (i = 1u; i <= 3u; ++i) {
        R(O_AI + i) = 0xB4u;
        R(O_VYSUB + i) = 0u;
        R(O_VY + i) = 0u;
    }
    R(O_X + 1u) &= 0xFCu;
    R(O_X + 2u) = R(O_X + 1u);
    R(O_X + 3u) = R(O_X + 1u);
}

/* LD24D: the Hard Knuckle -- standing or in the air, a pose, then the fist. */
static void fire_hard(Mm3Machine *m)
{
    uint8_t y = R(ZSTATE), dummy;
    if ((R(0x0301u) & 0x80u) || y >= 4u || RD(0xD293u + y) == 0u) { return; }
    (void)fire_buster(m, &dummy);
    y = R(ZSTATE);
    mm3_set_anim(m, 0u, RD(0xD293u + y));
    if (y == 3u) { R(O_ANIM + 1u) = 0xAEu; }
    R(O_VXSUB + 1u) = 0u;
    R(O_VX + 1u) = 0u;
    R(O_VY + 1u) = 0u;
    R(O_VYSUB + 1u) = 0x80u;
    ++R(O_TIMER + 1u);
    R(O_AI) = R(ZSTATE);                              /* his own: the state to go back to */
    R(0x0520u) = 0x10u;
    R(ZSTATE) = 0x0Bu;
}

/* LD1A6: Rush -- called in (slot 1), or the buster once he is here. */
static void fire_rush(Mm3Machine *m)
{
    uint8_t y;
    if (R(O_ANIM) >= 0xD7u || (R(O_SPRITE) & 0x80u && (R(0x0301u) & 0x80u))) {
        (void)fire_buster(m, &y);
        return;
    }
    if (!(R(O_SPRITE) & 0x80u)) { return; }
    mm3_spawn_child(m, 0u, 1u, 0x13u);
    R(O_Y + 1u) = 0u;
    R(O_YSCR + 1u) = 0u;
    R(O_HIT + 1u) = 0x11u;
    R(O_DIR + 1u) = R(ZFACING);
    {
        uint8_t x = (uint8_t)(R(ZFACING) & 2u);
        unsigned s = (unsigned)R(O_X) + RD(0xD31Fu + x);
        R(O_X + 1u) = (uint8_t)s;
        R(O_XSCR + 1u) = (uint8_t)(R(O_XSCR) + RD(0xD320u + x) + (s >> 8));
    }
    R(O_ID + 1u) = 0x80u;
    R(O_VYSUB + 1u) = 0xABu;
    R(O_VY + 1u) = 0xFFu;
}

/* LD0DA: B -- the weapon's fire routine (by $D303), if it has energy and a
 * free slot. */
static void fire(Mm3Machine *m)
{
    uint8_t y = R(ZWEAPON);
    if ((R(ZENERGY + y) & 0x1Fu) == 0u) { return; }
    y = RD(T_SHOT_SLOTS + y);                         /* (Top Spin's 0: from $0300 down, round through $FF) */
    while (R(O_FLAGS + y) & 0x80u) {
        if (--y == 0u) { return; }
    }
    use_energy(m);
    switch (R(ZWEAPON)) {
    case 0x01: fire_gemini(m); break;
    case 0x02:                                        /* LD1FB: the Needle Cannon, high and low */
        if (fire_buster(m, &y)) { R(O_Y + y) = (uint8_t)(R(O_Y + y) + RD(0xD33Bu + (R(0x3Bu) & 1u))); }
        break;
    case 0x03: fire_hard(m); break;
    case 0x05:                                        /* LD29F: Top Spin, in the air */
        if (R(ZSTATE) != 1u || R(O_ANIM) == 0xA3u) { break; }
        mm3_set_anim(m, 0u, 0xA3u);
        (void)mm3_sfx_queue(m, 0x2Cu, 0u);
        break;
    case 0x06:                                        /* LD2B4: the Search Snake */
        if (!fire_buster(m, &y)) { break; }
        R(O_VYSUB + y) = 0x44u;
        R(O_VY + y) = 3u;
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 1u;
        R(O_AI + y) = 0x13u;
        break;
    case 0x0A:                                        /* LD2D3: the Shadow Blade, eight ways */
        if (!fire_buster(m, &y)) { break; }
        if (R(HELD) & 0x0Bu) { R(O_DIR + y) = (uint8_t)(R(HELD) & 0x0Bu); }
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 4u;
        R(O_AI + y) = 0x14u;
        R(O_X + y) = R(O_X);
        R(O_XSCR + y) = R(O_XSCR);
        R(O_Y + y) = R(O_Y);
        break;
    case 0x07: case 0x09: case 0x0Bu: fire_rush(m); break;
    default: (void)fire_buster(m, &y); break;        /* 0, 4 (Magnet), 8 (Spark): LD103 */
    }
}

/* ---- the states --------------------------------------------------------------- */

static int air(Mm3Machine *m);                   /* LD007 */

/* LD47E: Up or Down by a ladder takes it (clears the carry); otherwise the
 * carry the caller had comes back. */
static int grab_ladder(Mm3Machine *m, int carry)
{
    uint8_t h = R(HELD), a;
    if (R(O_YSCR) != 0u) { return carry; }
    if (!(h & B_UP)) {
        if (!(h & B_DOWN)) { return carry; }
        if (R(0x43u) == 0x40u) {                      /* on a ladder's top: climb down it */
            R(O_X) = (uint8_t)((R(O_X) & 0xF0u) | 8u);
            R(O_Y) = (uint8_t)(R(0x11u) & 0xF0u);
            a = A_LADDER_TOP;
            goto take;
        }
    }
    mm3_probe_horizontal(m, 0u, 4u);
    if (R(0x44u) != 0x20u && R(0x44u) != 0x40u && R(0x43u) != 0x20u && R(0x43u) != 0x40u) { return carry; }
    R(O_X) = (uint8_t)((R(0x12u) & 0xF0u) | 8u);
    a = A_CLIMB;
take:
    mm3_set_anim(m, 0u, a);
    R(ZSTATE) = 3u;
    R(O_VYSUB) = 0x4Cu;
    R(O_VY) = 1u;
    R(ZSHOOT) = 0u;
    return 0;
}

/* LCEAD: a jump (pad 2's A held: the debug high jump). */
static int jump(Mm3Machine *m)
{
    if (!(R(zjoy2_pressed) & 0x01u)) {
        R(O_VYSUB) = 0xE5u;
        R(O_VY) = 0x04u;
    } else {
        R(O_VYSUB) = 0x00u;
        R(O_VY) = 0x08u;
    }
    return air(m);
}

/* LD007: in the air -- the jump cut short, water, the fall, landing.
 * Returns the carry: set when he stands. */
static int air(Mm3Machine *m)
{
    int carry;
    if (!(R(O_VY) & 0x80u)) {
        if (R(0x3Au) != 0u) { goto probe; }
        if (!(R(HELD) & B_A)) { mm3_fall_speed(m, 0u); }   /* A let go: the jump ends */
    }
    R(0x3Au) = 0u;
probe:
    mm3_probe_vertical(m, 0u, 6u);
    R(0x0Fu) = R(0x10u);
    carry = mm3_move_vertical(m, 0u, 0u);
    if (R(0x0Fu) == 0x80u) {                          /* in water */
        if (R(0xB9u) == 0u) {
            R(0xB9u) = 3u;
            if (R(0xBAu) == 0u) {                     /* the splash */
                ++R(0xBAu);
                (void)mm3_sfx_queue(m, 0x1Fu, 0u);
                R(0x0304u) = 0x80u;
                R(0x0584u) = R(O_SPRITE);
                mm3_set_anim(m, 4u, 0x68u);
                R(0x0364u) = R(O_X);
                R(0x0384u) = R(O_XSCR);
                R(0x03C4u) = (uint8_t)((R(O_Y) & 0xF0u) - 8u);
                R(0x03E4u) = R(O_YSCR);
                R(0x0484u) = 0u;
                R(0x0324u) = 0u;
            }
        }
    } else {
        R(0xBAu) = 0u;
        R(0xB9u) = 0u;
    }
    carry = grab_ladder(m, carry);
    if (carry) {                                      /* landed */
        if (R(ZSTATE) == 0u) { return 1; }
        carry = mm3_sfx_queue(m, 0x13u, 0u);
        R(ZSTATE) = 0u;
        mm3_set_anim(m, 0u, A_LAND);
        ++R(O_FRAME);
        if (R(ZSHOOT) != 0u) { carry = pose_shoot_carry(m); }
        return carry;
    }
    if (R(ZSTATE) == 3u) { return 0; }
    if (R(ZSTATE) != 1u) {
        mm3_set_anim(m, 0u, A_JUMP);
        R(ZSTATE) = 1u;
        if (R(ZSHOOT) != 0u) { pose_shoot(m); }
    }
    if (R(HELD) & 0x03u) {
        R(ZFACING) = (uint8_t)(R(HELD) & 0x03u);
        step(m, R(ZFACING));
    }
    shoot_check(m);
    return 0;
}

static void slide_move(Mm3Machine *m);

/* LD38E: Down + A on the ground -- a slide, unless the way ahead is shut. */
static void slide_start(Mm3Machine *m)
{
    uint8_t y;
    if (R(HELD) & 0x03u) { R(ZFACING) = (uint8_t)(R(HELD) & 0x03u); }
    y = (uint8_t)((R(ZFACING) & 1u) ? 4u : 5u);
    mm3_probe_vertical(m, 0u, y);
    if (R(0x10u) & 0x10u) { return; }
    R(ZSTATE) = 2u;
    R(ZSLIDE) = 0x14u;
    mm3_set_anim(m, 0u, A_SLIDE);
    R(O_Y) = (uint8_t)(R(O_Y) + 2u);
    R(O_VXSUB) = 0x80u;
    R(O_VX) = 0x02u;
    R(0x0304u) = 0x80u;                               /* the dust, slot 4 */
    R(0x0584u) = R(O_SPRITE);
    mm3_set_anim(m, 4u, 0x17u);
    R(0x0364u) = R(O_X);
    R(0x0384u) = R(O_XSCR);
    R(0x03C4u) = R(O_Y);
    R(0x03E4u) = R(O_YSCR);
    R(0x0484u) = 0u;
    R(0x0324u) = 0u;
    slide_move(m);                                    /* BEQ @D412: moves this frame too */
}

/* The end of a slide (LD45D / LD455): standing or falling. */
static void slide_end(Mm3Machine *m, uint8_t anim)
{
    mm3_set_anim(m, 0u, anim);
    R(O_VXSUB) = 0x4Cu;
    R(O_VX) = 0x01u;
    R(ZSTATE) = 0u;
}

/* @D43E: the slide stops, unless a ceiling holds him down; A jumps. */
static void slide_stop(Mm3Machine *m)
{
    mm3_probe_vertical(m, 0u, 1u);
    if (R(0x10u) & 0x10u) { return; }
    R(ZSLIDE) = 0u;
    R(ZSTATE) = 0u;
    if (R(PRESSED) & B_A) {
        R(O_VXSUB) = 0x4Cu;
        R(O_VX) = 0x01u;
        (void)jump(m);
        return;
    }
    slide_end(m, A_WALK);
}

/* @D412: a frame of the slide's run. */
static void slide_move(Mm3Machine *m)
{
    if (R(ZFACING) & 1u) { (void)mm3_move_right(m, 0u, 2u); }
    else                 { (void)mm3_move_left(m, 0u, 3u); }
    if ((R(0x10u) & 0x10u) || R(ZSLIDE) == 0u) { slide_stop(m); return; }
    --R(ZSLIDE);
    if (R(ZSLIDE) >= 0x0Cu) { return; }
    if (R(PRESSED) & B_A) { slide_stop(m); }
}

static void state_slide(Mm3Machine *m)           /* LD3FD */
{
    uint8_t h;
    if (!mm3_move_vertical(m, 0u, 2u)) {              /* no floor: falls */
        R(ZSLIDE) = 0u;
        slide_end(m, A_STAND);
        return;
    }
    h = (uint8_t)(R(HELD) & 0x03u);
    if (h != 0u && h != R(ZFACING)) {                 /* turned: stops */
        R(ZFACING) = h;
        slide_stop(m);
        return;
    }
    slide_move(m);
}

/* LCF66: on the Rush Jet -- steered up and down, he (id $82) under Mega Man. */
static void rush_jet(Mm3Machine *m)
{
    uint8_t a;
    use_energy_now(m);
    if (R(0x0321u) != 0x82u) {
        R(0x0321u) = 0x82u;
        R(0x05E1u) &= 0x7Fu;
    }
    if (R(PRESSED) & B_A) { (void)jump(m); return; }
    a = (uint8_t)(R(HELD) & 0x03u);
    if (a != 0u) {
        R(ZFACING) = a;
        step(m, a);
        mm3_set_anim(m, 0u, A_STAND);
        if (R(ZSHOOT) != 0u) { pose_shoot(m); }
    }
    a = (uint8_t)(R(HELD) & 0x0Cu);
    if (a != 0u) {
        R(O_VYSUB) = 0x80u;
        R(O_VY) = 1u;
        if (a & B_UP) {
            (void)mm3_move_up(m, 0u, 1u);
            if (0x0Cu >= R(O_Y)) { R(O_Y) = 0x0Cu; }
        } else {
            (void)mm3_move_down(m, 0u, 7u);
        }
        R(0x03C1u) = (uint8_t)(R(O_Y) + 0x0Eu);
        mm3_fall_speed(m, 0u);
    }
    shoot_timer(m);
    if (R(PRESSED) & B_B) { fire(m); }
}

/* LD831: state 7 -- still, the sprites' tiles cycled every 30 frames. */
static void state_7(Mm3Machine *m)
{
    int y;
    R(O_TIMER) = 0u;
    if (--R(O_AI) != 0u) { return; }
    R(O_AI) = 0x1Eu;
    for (y = 0x68; y >= 0; y -= 4) {
        uint8_t a = (uint8_t)(R(0x0201u + (unsigned)y) + 1u);
        R(0x0201u + (unsigned)y) = (a == 0xFAu) ? 0xF7u : a;
    }
}

/* LD858: state 8 -- riding the Rush Marine: swims in water, hops on land. */
static void state_marine(Mm3Machine *m)
{
    uint8_t a, anim;
    use_energy_now(m);
    if (R(O_ANIM) == 0xDAu) {
        if (R(O_FRAME) != 3u) { return; }
        mm3_set_anim(m, 0u, 0xDBu);
    }
    mm3_probe_vertical(m, 0u, 6u);
    if (R(0x10u) != 0x80u) {                          /* out of the water */
        if (R(O_ANIM) != 0xDBu) { mm3_set_anim(m, 0u, 0xDBu); }
        if (mm3_move_vertical(m, 0u, 0u)) {
            if (!(R(PRESSED) & B_A)) { goto shoot; }
            goto hop;
        }
        goto steer;
    }
    if (R(O_ANIM) != 0xDCu) { mm3_set_anim(m, 0u, 0xDCu); }
    if (R(PRESSED) & B_A) {                           /* @D8BD: A at the surface leaps out */
        mm3_probe_vertical(m, 0u, 1u);
        if (R(0x10u) != 0x80u) { goto hop; }
    }
    a = (uint8_t)(R(HELD) & 0x03u);
    if (a != 0u) { R(ZFACING) = a; step(m, a); }
    R(O_VYSUB) = 0x80u;
    R(O_VY) = 1u;
    a = (uint8_t)(R(HELD) & 0x0Cu);
    if (a != 0u) {
        if (a & B_DOWN) { (void)mm3_move_down(m, 0u, 0u); return; }
        (void)mm3_move_up(m, 0u, 1u);
        mm3_probe_vertical(m, 0u, 6u);
        if (R(0x10u) != 0x80u) { R(O_Y) = (uint8_t)((R(O_Y) & 0xF0u) + 0x10u); }
    }
    goto shoot;
hop:                                                  /* @D8A0 */
    R(O_VYSUB) = 0xE5u;
    R(O_VY) = 4u;
    (void)mm3_move_vertical(m, 0u, 0u);
steer:                                                /* @D8AF */
    a = (uint8_t)(R(HELD) & 0x03u);
    if (a != 0u) { R(ZFACING) = a; step(m, a); }
shoot:                                                /* @D910: no shooting pose */
    anim = R(O_ANIM);
    shoot_timer(m);
    if (R(PRESSED) & B_B) { fire(m); }
    R(ZSHOOT) = 0u;
    R(O_ANIM) = anim;
}

/* LD991: state $0A -- Top Spin's bounce off what it hit. */
static void state_spin_back(Mm3Machine *m)
{
    if (!mm3_move_vertical(m, 0u, 0u)) {
        uint8_t sprite = R(O_SPRITE);
        if (sprite & 0x40u) { (void)mm3_move_left(m, 0u, 1u); } else { (void)mm3_move_right(m, 0u, 0u); }
        R(O_SPRITE) = sprite;
        if (--R(O_AI) != 0u) { return; }
    }
    R(O_AI) = 0u;
    R(ZSTATE) = 0u;
}

/* LDF33: state $13 -- Break Man gone, Mega Man teleports out: off the top,
 * the weapons filled, the way to Wily's castle ($74 = $80, $60 = $FF). */
static void state_break_out(Mm3Machine *m)
{
    int y;
    if (R(O_ANIM) != 0x13u) {
        if (!mm3_move_vertical(m, 0u, 0u)) { return; }
        mm3_set_anim(m, 0u, 0x13u);
        ++R(O_FRAME);
        R(O_VYSUB) = 0u;
        R(O_VY) = 0u;
    }
    if (R(O_FRAME) != 0u) { return; }
    R(O_TIMER) = 0u;
    mm3_sub_vy(m, 0u);
    if (R(O_YSCR) == 0u) {
        unsigned s = (unsigned)R(O_VYSUB) + R(0x99u);
        R(O_VYSUB) = (uint8_t)s;
        R(O_VY) = (uint8_t)(R(O_VY) + (s >> 8));
        return;
    }
    R(ZSTATE) = 0u;
    R(0x74u) = 0x80u;
    R(ZPHASE_60) = 0xFFu;
    for (y = 0x0B; y >= 0; --y) { R(ZENERGY + (unsigned)y) = 0x9Cu; }
}

/* LDD14: state $10 (Wily 1's end) -- the next part of the screen drawn from
 * below (bank $11 screen 4), then it scrolls up under a split. */
static void state_wily_rise(Mm3Machine *m)
{
    int y;
    if (mm3_move_vertical(m, 0u, 0u) && R(O_ANIM) != A_STAND) { mm3_set_anim(m, 0u, A_STAND); }
    if (R(zirq_nametable_address) != 0x26u) {
        R(zirq_nametable_address) = 0x26u;
        mm3_wr(m, 0xA000u, 0u);
        R(0x70u) = 0u;
        R(0x28u) = 0u;
    } else if (R(0x70u) == 0u) {
        goto scroll;
    }
    R(zbank_data_2_undo) = 0x11u;
    mm3_bankswitch(m);
    mm3_screen_pointer(m, 4u);
    R(0x10u) = 4u;
    mm3_draw_screen_step(m);
    return;
scroll:
    for (y = 0x0F; y >= 0; --y) {
        if (R(0x0308u + (unsigned)y) & 0x80u) { return; }
    }
    if (R(zirq_index_undo) != 0x0Bu) {
        R(zirq_index_undo) = 0x0Bu;
        R(znametable_undo) |= 1u;
        R(zscreen_ycoord) = 0x50u;
        R(zscanline_undo) = 0x52u;
    }
    if (R(zscreen_ycoord) < 3u) {
        R(zscreen_ycoord) = 0u;
        R(ZSTATE) = 0u;
    } else {
        R(zscreen_ycoord) = (uint8_t)(R(zscreen_ycoord) - 3u);
    }
    for (y = 3; y >= 0; --y) {
        uint8_t t = RD(0xDDA6u + (unsigned)y);
        if (t >= R(zscreen_ycoord)) {
            R(0x03DCu + (unsigned)y) = (uint8_t)(t - R(zscreen_ycoord));
            R(0x059Cu + (unsigned)y) &= 0xFBu;
        }
    }
    if (R(ZSTATE) != 0u) { R(0x059Eu) |= 4u; }
}

/* LDDAA: state $11 -- a teleporter taken (Wily 4): the next room drawn, or,
 * the last done ($DE5E's entry negative), on to the next scene ($74). */
static void state_teleport(Mm3Machine *m)
{
    uint8_t y, a;
    int i;
    if (R(O_FRAME) != 4u) { return; }
    y = R(0x6Cu);
    a = RD(0xDE5Eu + y);
    if (a & 0x80u) {
        R(0x74u) = a;
        ++R(0x75u);
        R(ZENERGY) = 0x9Cu;
        return;
    }
    R(zscreen_pause_flag) = 0u;
    mm3_fade_out(m);
    R(0x97u) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    mm3_objects_clear(m);
    R(zbank_data_2_undo) = 1u;
    mm3_bankswitch(m);
    y = R(0x6Cu);
    if (y == 0u) { R(0x6Eu) = 0u; }
    a = RD(0xDE5Eu + y);
    R(0xF9u) = a;
    R(O_XSCR) = a;
    R(0x2Bu) = a;
    R(0x29u) = a;
    R(0x2Au) = 0x20u;
    R(O_X) = RD(0xDE72u + y);
    R(O_Y) = RD(0xDE86u + y);
    R(0x9Eu) = RD(0xDE9Au + y);
    R(0x9Fu) = R(0x9Eu);
    mm3_stage_look(m, RD(0xDEAEu + y));
    mm3_chr_bankswitch_update(m);
    R(ZFACING) = 1u;
    R(0x23u) = 1u;
    R(0x2Eu) = 1u;
    --R(0x29u);
    R(0x24u) = 0x1Fu;
    for (i = 0x21; i != 0; --i) {
        R(0x10u) = 1u;
        (void)mm3_draw_column(m);
        mm3_thread_wait(m);
    }
    R(0x2Cu) = 0u;
    R(0x2Du) = 0u;
    R(0x5Au) = 0u;
    if (R(0xF9u) == 8u) { mm3_music_queue(m, 0x0Au, 0x1Cu); }   /* (X: LE4F1's last LDX $03) */
    mm3_thread_wait(m);
    mm3_fade_in(m);
    mm3_set_anim(m, 0u, 0x13u);
    R(ZSTATE) = 0x12u;
}

/* LDE52: state $12 -- beamed in: standing again. */
static void state_teleported(Mm3Machine *m)
{
    if (R(O_FRAME) == 4u) { R(ZSTATE) = 0u; }
}

/* LDF8A: state $14 (Wily 5's end) -- to the middle, Proto Man ($EE) comes,
 * then away and out. */
static void state_wily5_end(Mm3Machine *m)
{
    int c = mm3_move_vertical(m, 0u, 0u);
    R(0x0Fu) = (uint8_t)((R(0x0Fu) >> 1) | (c ? 0x80u : 0u));
    if (!c) {
        if (R(O_ANIM) != A_JUMP) { mm3_set_anim(m, 0u, A_JUMP); }
    } else if (R(O_ANIM) != A_WALK) {
        mm3_set_anim(m, 0u, A_WALK);
    }
    if ((R(O_FLAGS) & 0x0Fu) == 0u && R(O_X) != 0x50u) {
        if (R(O_X) >= 0x50u) { --R(O_X); } else { ++R(O_X); }
        if (R(O_X) != 0x50u) { return; }
        if (!(R(0x031Fu) & 0x80u)) {
            R(0x031Fu) = 0x80u;
            R(0x059Fu) = 0x90u;
            R(0x05DFu) = 0x6Du;
            R(0x05FFu) = 0u;
            R(0x05BFu) = 0u;
            R(0x03FFu) = 0u;
            R(0x03DFu) = 0u;
            R(0x0520u) = 0u;
            R(0x039Fu) = R(0xF9u);
            R(0x037Fu) = 0xC0u;
            R(0x033Fu) = 0xEEu;
            R(O_AI) = 0x5Au;
            R(O_SPRITE) |= 0x40u;
            R(O_AI) = 0x78u;
            ++R(O_FLAGS);
        }
    }
    if (R(O_AI) != 0u) {                              /* @E015 */
        --R(O_AI);
        mm3_set_anim(m, 0u, A_STAND);
        return;
    }
    if ((R(O_FLAGS) & 0x0Fu) == 2u) {                 /* @E068 */
        if (R(0x0Fu) & 0x80u) {
            if (R(0x0520u) != 0u) {
                R(O_FLAGS) = 0x81u;
                R(O_AI) = 0u;
                R(ZSTATE) = 0x0Du;
                return;
            }
            ++R(0x0520u);
            R(O_AI) = 0x78u;
        }
        --R(O_X);
        return;
    }
    if (R(O_X) == 0xA0u) {
        R(O_VYSUB) = 0xE5u;
        R(O_VY) = 4u;
        ++R(O_FLAGS);
        return;
    }
    if (R(O_ANIM) != A_WALK) { mm3_set_anim(m, 0u, A_WALK); }
    if (++R(O_X) != 0xA0u) { return; }
    R(0x05DFu) = 0x6Eu;
    R(0x05FFu) = 0u;
    R(0x05BFu) = 0u;
    R(O_AI) = 0x3Cu;
}

/* LE08C: state $15 (Wily 6's end) -- to $68, and the ceiling comes down:
 * four pieces ($F9), a spawn every 64 frames. */
static void state_wily6_end(Mm3Machine *m)
{
    uint8_t a, y, k;
    a = mm3_move_vertical(m, 0u, 0u) ? A_WALK : A_JUMP;
    if (R(O_ANIM) != a) { mm3_set_anim(m, 0u, a); }
    if (R(O_X) != 0x68u) {
        if (R(O_X) >= 0x68u) { --R(O_X); } else { ++R(O_X); }
        return;
    }
    if (R(O_ANIM) != A_STAND) { mm3_set_anim(m, 0u, A_STAND); }
    if (++R(O_AI) != 0u) { return; }
    R(O_AI) = 0xC0u;
    if (R(0x0520u) == 4u) { return; }
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_FLAGS + y) = 0x80u;
    R(O_SPRITE + y) = 0x90u;
    R(O_Y + y) = 0u;
    R(O_YSCR + y) = 0u;
    R(O_TIMER + y) = 0u;
    R(O_FRAME + y) = 0u;
    R(O_HIT + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_ANIM + y) = 0x7Cu;
    R(O_ID + y) = 0xF9u;
    R(0x0520u + y) = 0xC4u;
    k = R(0x0520u);
    R(O_AI + y) = k;
    ++R(0x0520u);
    R(O_X + y) = RD(0xE166u + k);
    R(O_XSCR + y) = R(0xF9u);
}

/* LD9BE: state $0B -- the Hard Knuckle's throw, then back. */
static void state_knuckle(Mm3Machine *m)
{
    uint8_t y;
    if (--R(0x0520u) != 0u) { return; }
    y = R(O_AI);
    R(ZSTATE) = y;
    mm3_set_anim(m, 0u, RD(0xD297u + y));
    R(ZSHOOT) = 0u;
}

static void state_ground(Mm3Machine *m)          /* LCE36 */
{
    uint8_t anim;
    if (!air(m)) { return; }
    if (R(0x5Du) == 1u) {                             /* on Rush */
        if (R(O_ANIM) == 0x11u) { mm3_set_anim(m, 0u, 1u); }
        switch (R(0x05C1u)) {
        case 0xD7u: rush_jet(m); return;
        case 0xD8u:                                   /* LCE61: the Coil, once */
            if (R(0x05A1u) != 0u) { break; }
            ++R(0x3Au);
            R(O_VYSUB) = 0xEEu;
            R(O_VY) = 6u;
            ++R(0x05A1u);
            R(0x0501u) = 0x3Cu;
            R(0x0581u) &= 0xFEu;
            use_energy_now(m);
            (void)air(m);
            return;
        case 0xD9u:                                   /* LCFE0: onto the Marine */
            R(O_X) = R(0x0361u);
            R(O_XSCR) = R(0x0381u);
            R(O_Y) = R(0x03C1u);
            R(0x0301u) = 0u;
            R(zchr_bank_data + 3u) = 5u;
            mm3_chr_bankswitch_update(m);
            R(ZSTATE) = 8u;
            mm3_set_anim(m, 0u, 0xDAu);
            return;
        default: break;
        }
    }
    if (R(O_ANIM) == A_SLIDE) {
        if ((R(PRESSED) & B_A) && (R(HELD) & B_DOWN)) { slide_start(m); }
        return;
    }
    if (R(PRESSED) & B_A) {
        if (R(HELD) & B_DOWN) { slide_start(m); }
        else                  { (void)jump(m); }
        return;
    }
    anim = R(O_ANIM);
    if (anim == A_WALK || anim == 0x05u) {            /* walking: on, or a stop */
        uint8_t a = (uint8_t)(R(HELD) & R(ZFACING));
        if (a != 0u) {
            shoot_check(m);
            step(m, a);
            return;
        }
        goto stop;
    }
    if (anim == A_LAND || anim == 0x0Eu || anim == 0x0Fu) {
        if (R(O_FRAME) == 0u) { shoot_check(m); return; }
    }
    if (R(HELD) & 0x03u) {                            /* @CF0A */
        R(ZFACING) = (uint8_t)(R(HELD) & 0x03u);
        shoot_check(m);
        anim = R(O_ANIM);
        if (anim == A_LAND || anim == 0x0Eu || anim == 0x0Fu) {
            mm3_set_anim(m, 0u, A_WALK);              /* @CF24 */
            if (R(ZSHOOT) != 0u) { pose_shoot(m); }
            step(m, R(ZFACING));
            return;
        }
        goto stop;
    }
    if (R(ZSHOOT) == 0u && R(O_ANIM) != A_STAND) { mm3_set_anim(m, 0u, A_STAND); }   /* @CF4B */
    shoot_check(m);
    return;
stop:                                                 /* @CEF9: the step to a stop */
    mm3_set_anim(m, 0u, A_LAND);
    if (R(ZSHOOT) != 0u) { pose_shoot(m); }
    step(m, R(ZFACING));
}

static void state_ladder(Mm3Machine *m)          /* LD4EB */
{
    uint8_t h;
    shoot_timer(m);
    if (R(PRESSED) & B_B) {
        h = (uint8_t)(R(HELD) & 0x03u);
        if (h != 0u && h != R(ZFACING)) {
            R(ZFACING) = h;
            R(O_SPRITE) ^= 0x40u;
        }
        fire(m);
    }
    if (R(ZSHOOT) != 0u) { return; }
    h = (uint8_t)(R(HELD) & 0x0Cu);
    if (h == 0u) {
        if (R(PRESSED) & B_A) { goto let_go; }
        R(O_TIMER) = 0u;                              /* @D5B4: the climb pauses */
        return;
    }
    R(O_X) = (uint8_t)((R(O_X) & 0xF0u) | 8u);
    if (h & B_DOWN) {
        if (R(O_ANIM) != A_CLIMB) { mm3_set_anim(m, 0u, A_CLIMB); }
        if (mm3_move_down(m, 0u, 0u)) { goto let_go; }
        if (R(O_YSCR) != 0u) { R(O_Y) = 0u; return; }
        mm3_probe_horizontal(m, 0u, 4u);
        if (R(0x44u) == 0x20u || R(0x44u) == 0x40u || R(0x43u) == 0x20u || R(0x43u) == 0x40u) { return; }
        goto let_go;
    }
    if (mm3_move_up(m, 0u, 1u)) { R(O_TIMER) = 0u; return; }
    if (R(O_YSCR) != 0u) { R(O_Y) = 0xEFu; return; }
    if (R(O_Y) < 0x10u) { return; }
    mm3_probe_horizontal(m, 0u, 4u);
    if (R(0x44u) == 0x20u || R(0x44u) == 0x40u || R(0x43u) == 0x20u || R(0x43u) == 0x40u) { return; }
    if (R(O_ANIM) != A_LADDER_TOP) { mm3_set_anim(m, 0u, A_LADDER_TOP); }
    if ((R(O_Y) & 0x0Fu) >= 0x0Cu) { return; }
let_go:                                               /* @D5AD */
    R(ZSTATE) = 0u;
    mm3_fall_speed(m, 0u);
}

static void state_beam_in(Mm3Machine *m)         /* LD5BA */
{
    if (R(O_FRAME) == 0u) {
        int falling = R(0x22u) == 0x07u ? R(O_Y) < 0x30u : R(O_Y) < 0x68u;
        if (falling) {
            mm3_object_move_y(m, 0u);
            R(O_TIMER) = 0u;
        } else if (!mm3_move_vertical(m, 0u, 0u)) {
            R(O_TIMER) = 0u;
        }
    }
    if (R(O_TIMER) == 0u && R(O_FRAME) == 1u) { (void)mm3_sfx_queue(m, 0x34u, 0u); }
    if (R(O_FRAME) == 4u) {
        R(ZSTATE) = 0u;
        R(ZSHOOT) = 0u;
        R(0x39u) = 0u;
    }
}

/* State $0E (LD779): dead.  On the screen he bursts into 16 pieces (slots
 * 0-15, routine $10) flying out by the tables at $D7F1; in a pit ($03E0
 * set) nothing shows.  256 frames on ($3F), $3C tells the game. */
#define T_PIECE_VXSUB 0xD7F1u
#define T_PIECE_VX    0xD801u
#define T_PIECE_VYSUB 0xD811u
#define T_PIECE_VY    0xD821u

static void state_death(Mm3Machine *m)
{
    R(0x3Du) = 0u;
    if (R(O_ANIM) != 0x7Au) {
        if (R(O_YSCR) != 0u) { goto count; }
        {
            int y;
            for (y = 0x0F; y >= 0; --y) {
                unsigned u = (unsigned)y;
                R(O_ANIM + u) = 0x7Au;
                R(O_TIMER + u) = 0u;
                R(O_FRAME + u) = 0u;
                R(O_HIT + u) = 0u;
                R(O_X + u) = R(O_X);
                R(O_XSCR + u) = R(O_XSCR);
                R(O_Y + u) = R(O_Y);
                R(O_YSCR + u) = R(O_YSCR);
                R(O_ID + u) = 0x10u;
                R(O_FLAGS + u) = 0x80u;
                R(O_SPRITE + u) = 0x90u;
                R(O_VXSUB + u) = RD(T_PIECE_VXSUB + u);
                R(O_VX + u) = RD(T_PIECE_VX + u);
                R(O_VYSUB + u) = RD(T_PIECE_VYSUB + u);
                R(O_VY + u) = RD(T_PIECE_VY + u);
            }
        }
        R(O_VYSUB) = 0x00u;
        R(O_VY) = 0x03u;
    }
    mm3_sub_vy(m, 0u);
count:
    if (++R(0x3Fu) == 0u) { ++R(0x3Cu); }
}

/* State $06 (LD6AB): hurt.  The first frame keeps his pose in $3E and
 * puts the sweat (slot 4) on him; he is knocked back until the hurt
 * animation's frame 9, then back to standing (or sliding), 60 frames
 * safe ($39) and flashing. */
static void state_hurt(Mm3Machine *m)
{
    uint8_t a;
    if (R(O_ANIM) != 0x11u && R(O_ANIM) != 0xB1u) {
        R(0x3Eu) = R(O_ANIM);
        mm3_set_anim(m, 0u, (R(0x3Eu) >= 0xD9u) ? 0xB1u : 0x11u);
        R(ZSHOOT) = 0u;
        mm3_fall_speed(m, 0u);
        R(O_FLAGS + 4u) = 0x80u;
        R(O_SPRITE + 4u) = R(O_SPRITE);
        mm3_set_anim(m, 4u, 0x12u);
        R(O_X + 4u) = R(O_X);
        R(O_XSCR + 4u) = R(O_XSCR);
        R(O_Y + 4u) = R(O_Y);
        R(O_YSCR + 4u) = R(O_YSCR);
        R(O_HIT + 4u) = 0u;
        R(O_ID + 4u) = 0u;
    }
    if (R(0x3Eu) != 0x10u && R(0x3Eu) < 0x79u) {      /* knocked back */
        uint8_t sprite;
        (void)mm3_move_vertical(m, 0u, 0u);
        R(O_VXSUB) = 0x80u;
        R(O_VX) = 0x00u;
        sprite = R(O_SPRITE);
        if (!(sprite & 0x40u)) { (void)mm3_move_right(m, 0u, 0u); } else { (void)mm3_move_left(m, 0u, 1u); }
        R(O_X + 4u) = R(O_X);
        R(O_XSCR + 4u) = R(O_XSCR);
        R(O_SPRITE) = sprite;
    }
    if (R(O_FRAME) != 0x09u) { return; }
    a = R(0x3Eu);
    if (a == 0x10u || a >= 0xD9u) { mm3_set_anim(m, 0u, a); }
    R(ZSTATE) = (a == 0x10u) ? 0x02u : (a >= 0xD9u) ? 0x08u : 0x00u;
    R(0x39u) = 0x3Cu;
    R(O_TIMER) |= 0x80u;
}

/* State $09 (LD929): the boss arrives -- Mega Man stands while the boss's
 * bar ($B0) fills, a unit every 4 frames. */
static void state_boss_wait(Mm3Machine *m)
{
    if (!mm3_move_vertical(m, 0u, 0u)) { return; }
    if (R(O_ANIM) != 0x01u) {
        R(O_ANIM) = 0x01u;
        R(O_TIMER) = 0u;
        R(O_FRAME) = 0u;
    }
    if (R(0x22u) == 0x10u) {                          /* @D942: Wily 5 -- the machine's backdrop first */
        int draw = 0;
        if (R(zirq_nametable_address) != 0x26u) {     /* the first time: into the other nametable */
            R(zirq_nametable_address) = 0x26u;
            mm3_wr(m, 0xA000u, 0u);
            R(0x70u) = 0u;
            R(0x28u) = 0u;
            draw = 1;
        } else if (R(0x70u) != 0u) {                  /* @D95B: still drawing */
            draw = 1;
        }
        if (draw) {                                   /* @D95F: screen $1A, a step a frame */
            R(zbank_data_2_undo) = 0x10u;
            mm3_bankswitch(m);
            mm3_screen_pointer(m, 0x1Au);
            R(0x10u) = 4u;
            mm3_draw_screen_step(m);
            return;
        }
    }
    if (R(0xB0u) == 0x9Cu) { R(ZSTATE) = 0u; return; }
    if (R(0x95u) & 3u) { return; }
    if (++R(0xB0u) == 0x81u) { return; }
    (void)mm3_sfx_queue(m, 0x1Cu, 0u);
}

/* LDB3A: the new weapon's 16 pieces (routine $11) closing in on him, from
 * the $DCE1/$DCD1 ring at the speeds of step $0500. */
static void absorb(Mm3Machine *m)
{
    uint8_t x = RD(0xDD00u + R(0x0500u)), y;
    for (y = 0x1Fu; y != 0x0Fu; --y) {
        mm3_spawn_child(m, x, y, 0x5Bu);              /* (X is the table's index here) */
        R(O_HIT + y) = 0u;
        R(O_ID + y) = 0x11u;
        R(O_X + y) = RD(0xDCE1u + y);
        R(O_XSCR + y) = R(O_XSCR);
        R(O_Y + y) = RD(0xDCD1u + y);
        R(O_VXSUB + y) = RD(0xDC71u + x);
        R(O_VX + y) = RD(0xDC89u + x);
        R(O_VYSUB + y) = RD(0xDCA1u + x);
        R(O_VY + y) = RD(0xDCB9u + x);
        --x;
    }
    (void)mm3_sfx_queue(m, 0x32u, x);
}

/* State $0C (LD9D3): the boss beaten.  The victory music; Mega Man walks
 * to the middle and jumps; at the top the pieces fly in four times, then
 * the weapon is his (bank 2 $A000's menu) and he leaves (state $0D). */
static void state_victory(Mm3Machine *m)
{
    int y, c, doc_mid;
    if ((R(0x0500u) & 0x0Fu) != 0u && (R(O_VY) & 0x80u) && R(O_Y) >= 0x68u) {
        R(O_Y) = 0x68u;                               /* at the top: held */
        for (y = 0x0F; y >= 0; --y) {
            if (R(O_FLAGS + 0x10u + (unsigned)y) & 0x80u) { return; }
        }
        if (R(0x0500u) != 4u) {
            absorb(m);
            ++R(0x0500u);
            return;
        }
        (void)mm3_sfx_queue(m, 0x31u, 0u);            /* @DA03: the weapon */
        R(0xA1u) = RD(0xDD04u + R(0x22u));
        R(0xB4u) = RD(0xDD0Cu + R(0x22u));
        R(0xA2u + (uint8_t)(R(0xA1u) + R(0xB4u))) = 0x80u;
        R(zbank_data_2_undo) = 0x02u;
        mm3_bankswitch(m);
        mm3_weapon_get(m);
        R(ZSTATE) = 0x0Du;
        R(O_FLAGS) = 0x80u;
        return;
    }
    if (R(0x22u) >= 0x10u && (R(0x95u) & 7u) == 0u &&  /* @DA31: Wily's flashing */
        !(R(0x0520u) != 0u && R(0x0610u) == 0x0Fu)) {
        R(0x0610u) ^= 0x2Fu;
        R(zpalette_update_flag) = 0xFFu;
    }
    c = mm3_move_vertical(m, 0u, 0u);
    if (c && R(0x0520u) != 0u && R(O_ANIM) != 0x01u) { mm3_set_anim(m, 0u, 0x01u); }
    R(0x0Fu) = (uint8_t)((R(0x0Fu) << 1) | (unsigned)c);
    for (y = 0x0F; y >= 0; --y) {
        if (R(0x22u) == 0x11u && y == 0) { break; }
        if (R(O_FLAGS + 0x10u + (unsigned)y) & 0x80u) { return; }   /* the boss's pieces still out */
    }
    doc_mid = R(0x22u) >= 0x08u && R(0x22u) < 0x0Cu && R(0xF9u) < 0x18u;   /* @DA82: a Doc Robot mid-stage */
    if (!doc_mid) {
        uint8_t tune = (R(0x22u) == 0x11u) ? 0x37u : 0x38u;          /* @DA92: the victory's music */
        if (R(zmusic_queue) != tune) {
            if (tune == 0x37u) { R(znametable_undo) = 0u; }
            mm3_music_queue(m, tune, 0u);
            R(0x0520u) = 0xFFu;
        }
        if (R(0x0520u) != 0u) {
            if (--R(0x0520u) != 0u) { return; }
            if (R(0x22u) >= 0x10u) { R(znametable_undo) = 0u; }
        }
    }
    if (R(0x22u) >= 0x08u) {                          /* @DB89 */
        if (R(0x22u) >= 0x10u) {                      /* @DBB5: Wily's -- on to the next part */
            R(0x0610u) = 0x0Fu;
            R(zpalette_update_flag) = 0x0Fu;
            R(zirq_index_undo) = 0u;
            R(zirq_xcoord_2) = 0u;
            R(zirq_nametable) = 0u;
            R(znametable_undo) = 0u;
            R(ZSTATE) = (uint8_t)(R(0x22u) + 4u);
            R(O_FLAGS) = 0x80u;
            R(0x0500u) = 0u;
            R(0x0520u) = 0u;
            R(0x0540u) = 0u;
            R(0x0560u) = 0u;
            return;
        }
        if (doc_mid) {                                /* the stage goes on */
            R(ZSTATE) = 0u;
            mm3_music_queue(m, RD(0xCD0Cu + R(0x22u)), 0u);
            return;
        }
        R(O_FLAGS) = 0x81u;                           /* @DBA6: he leaves */
        R(0x0500u) = 0u;
        R(ZSTATE) = 0x0Du;
        return;
    }
    R(z00) = (uint8_t)y;                              /* @DAD1 */
    if (R(O_X) != 0x80u) {                            /* to the middle */
        if (R(O_X) < 0x80u) {
            c = mm3_move_right(m, 0u, 0u);
            R(z00) = (uint8_t)((R(z00) << 1) | (unsigned)c);
            if (R(O_X) > 0x80u) { R(O_X) = 0x80u; }
        } else {
            c = mm3_move_left(m, 0u, 1u);
            R(z00) = (uint8_t)((R(z00) << 1) | (unsigned)c);
            if (R(O_X) < 0x80u) { R(O_X) = 0x80u; }
        }
    }
    c = R(0x0Fu) & 1u;                                /* @DB00 */
    R(0x0Fu) >>= 1;
    y = c ? 0 : 1;
    if (RD(0xDC7Fu + (unsigned)y) != R(O_ANIM)) { mm3_set_anim(m, 0u, RD(0xDC7Fu + (unsigned)y)); }
    if (y == 1) { return; }
    c = R(z00) & 1u;
    R(z00) >>= 1;
    if (!c) { return; }
    if (R(O_X) != 0x80u) {                            /* a hop over what is in the way */
        R(O_VYSUB) = 0xE5u;
        R(O_VY) = 0x04u;
        return;
    }
    R(O_VYSUB) = 0x00u;                               /* the jump */
    R(O_VY) = 0x08u;
    ++R(0x0500u);
}

/* State $0D (LDBE1): he teleports out; off the top, the stage is won ($59). */
static void state_leave(Mm3Machine *m)
{
    if ((R(O_FLAGS) & 0x0Fu) == 0u) {
        if (!mm3_move_vertical(m, 0u, 0u)) {
            if (R(O_FRAME) == 4u) { mm3_set_anim(m, 0u, 0x07u); }
            return;
        }
        ++R(O_FLAGS);
        R(O_VYSUB) = 0xFFu;                           /* (A as the landing left it) */
        R(O_VY) = 0xFFu;
        R(0x0500u) = 0x3Cu;
        mm3_set_anim(m, 0u, 0x01u);
        return;
    }
    if (R(0x0500u) != 0u) { --R(0x0500u); return; }
    if (R(O_ANIM) != 0x13u) {
        mm3_set_anim(m, 0u, 0x13u);
        (void)mm3_sfx_queue(m, 0x34u, 0u);
        R(O_FRAME) = 4u;
    }
    if (R(O_FRAME) != 2u) { return; }
    {
        unsigned s;
        R(O_TIMER) = 0u;
        s = (unsigned)R(O_VYSUB) + R(0x99u);
        R(O_VYSUB) = (uint8_t)s;
        R(O_VY) = (uint8_t)(R(O_VY) + (s >> 8));
        mm3_sub_vy(m, 0u);
    }
    if (R(O_YSCR) == 0u) { return; }
    if (R(0x22u) >= 0x0Cu) {
        R(0x74u) = 0xFFu;
        ++R(0x75u);
        R(0xA2u) = 0x9Cu;
        return;
    }
    R(0x61u) |= RD(0xDEC2u + R(0x22u));
    ++R(0x59u);
    if (R(0x22u) == 0x00u) { R(0xADu) = 0x9Cu; }
    else if (R(0x22u) == 0x07u) { R(0xABu) = 0x9Cu; }
}

/* State $0F (LCDCC): held -- Proto Man's whistle, Hard Man's landing;
 * he stands where he lands. */
static void state_held(Mm3Machine *m)
{
    if (R(0x5Au) & 0x80u) { R(O_TIMER) = 0u; return; }
    if (!mm3_move_vertical(m, 0u, 0u)) { return; }
    if (R(O_ANIM) != 0x01u) {
        mm3_set_anim(m, 0u, 0x01u);
        R(ZSHOOT) = 0u;
    }
}

/* LCDEC: a platform carries him ($36 its way, $37/$38 its speed) -- moved
 * at its speed, his own speed and facing kept. */
static void ride(Mm3Machine *m)
{
    uint8_t sprite = R(O_SPRITE), vxsub = R(O_VXSUB), vx = R(O_VX), y;
    R(O_VXSUB) = R(0x37u);
    R(O_VX) = R(0x38u);
    y = (R(ZSTATE) == 2u) ? 2u : 0u;
    if (R(0x36u) & 1u) { (void)mm3_move_right(m, 0u, y); } else { (void)mm3_move_left(m, 0u, (uint8_t)(y + 1u)); }
    R(O_VX) = vx;
    R(O_VXSUB) = vxsub;
    R(z00) = (uint8_t)(sprite & 0x40u);
    R(O_SPRITE) = (uint8_t)((R(O_SPRITE) & 0xBFu) | R(z00));
    R(0x36u) = 0u;
}

/* State $05 (LD613): a magnet (the slot in $34, anim $62) holds him up;
 * Up/Down nudge him, A jumps off, he drifts with it ($35). */
static void state_magnet(Mm3Machine *m)
{
    uint8_t y = R(0x34u);
    if (!(R(O_FLAGS + y) & 0x80u) || R(O_ANIM + y) != 0x62u) {
        R(ZSTATE) = 0u;
        mm3_fall_speed(m, 0u);
        return;
    }
    if (R(HELD) & 0x0Cu) {
        uint8_t vysub = R(O_VYSUB), vy = R(O_VY);
        R(z00) = (uint8_t)(R(HELD) & 0x0Cu);
        R(O_VYSUB) = 0x40u;
        R(O_VY) = 0u;
        if (R(z00) & 0x08u) { (void)mm3_move_up(m, 0u, 1u); } else { (void)mm3_move_down(m, 0u, 0u); }
        R(O_VY) = vy;
        R(O_VYSUB) = vysub;
    }
    if ((R(O_VYSUB) | R(O_VY)) == 0u) {
        uint8_t sprite;
        if (R(PRESSED) & B_A) { (void)jump(m); return; }
        R(O_VXSUB) = 0u;
        R(O_VX) = 1u;
        sprite = R(O_SPRITE);
        step(m, R(0x35u));
        R(O_SPRITE) = sprite;
    }
    (void)mm3_move_up(m, 0u, 1u);                     /* @D67E */
    {
        unsigned s = (unsigned)R(O_VYSUB) + 0x40u;
        R(O_VYSUB) = (uint8_t)s;
        R(O_VY) = (uint8_t)(R(O_VY) + (s >> 8));
        if (R(O_VY) >= 7u) { R(O_VYSUB) = 0u; }
    }
    R(O_VXSUB) = 0x4Cu;
    R(O_VX) = 0x01u;
    if (R(HELD) & 0x03u) {                            /* LD0C1 */
        R(ZFACING) = (uint8_t)(R(HELD) & 0x03u);
        step(m, R(ZFACING));
    }
    shoot_timer(m);
    if (R(PRESSED) & B_B) { fire(m); }
}

void mm3_player(Mm3Machine *m)
{
    if (m->full_hp && R(ZSTATE) != 0x0Eu &&           /* a test's ($CD34): his energy full -- */
        !(m->ga.on && m->ga.hurt != 0u && m->ga.state >= GA_FLOW_BEATEN)) {   /* (not once ga.hurt is set) */
        R(0xA2u) = 0x9Cu;
    }
    if (m->full_en) {                                 /* a test's ($CD34): the weapons' and Rush's full */
        unsigned a;
        for (a = 0xA3u; a <= 0xADu; ++a) { R(a) = 0x9Cu; }
    }
    if (!(R(O_VX) == 2u && R(ZSTATE) == 2u)) {        /* the walk speed, unless sliding */
        R(O_VXSUB) = 0x4Cu;
        R(O_VX) = 0x01u;
    }
    R(0x99u) = 0x40u;
    R(0x5Du) = 0u;
    if (R(0x36u) != 0u) { ride(m); }                  /* LCDEC: carried by a platform */
    if (R(0x39u) != 0u && --R(0x39u) == 0u) { R(O_TIMER) &= 0x7Fu; }
    if (!(R(HELD) & B_B)) {
        R(0x1Fu) = 0xE0u;
    } else {
        R(0x1Fu) = (uint8_t)(R(0x1Fu) + 0x20u);
        if (R(0x1Fu) == 0u && R(ZWEAPON) == 2u) { R(PRESSED) |= B_B; }   /* the Needle Cannon's auto-fire */
    }
    if (m->warp == 1 && m->wily < 0 && R(ZSTATE) == 0u) {   /* a test's ($CD8B): to the stage's last checkpoint (with --wily, in the Wily stage) */
        m->warp = 2;
        R(0x6Fu) = 0xFEu;
        R(ZSTATE) = 0x0Eu;
    }
    if (m->ga.on) { mm3_ga_player(m); }               /* the gauntlet's win flow ($CD8B, mm3_game.c) */
    R(z00) = RD(0xCD9Au + R(ZSTATE));                 /* @CD8B: the state's routine, JMP ($0000) */
    R(z01) = RD(0xCDB0u + R(ZSTATE));
    switch (R(ZSTATE)) {
    case 0: state_ground(m); break;
    case 1: (void)air(m); break;
    case 2: state_slide(m); break;
    case 3: state_ladder(m); break;
    case 4: state_beam_in(m); break;
    case 5: state_magnet(m); break;
    case 6: state_hurt(m); break;
    case 7: state_7(m); break;
    case 8: state_marine(m); break;
    case 9: state_boss_wait(m); break;
    case 0x0A: state_spin_back(m); break;
    case 0x0B: state_knuckle(m); break;
    case 0x0C: state_victory(m); break;
    case 0x0D: state_leave(m); break;
    case 0x0E: state_death(m); break;
    case 0x0F: state_held(m); break;
    case 0x10: state_wily_rise(m); break;
    case 0x11: state_teleport(m); break;
    case 0x12: state_teleported(m); break;
    case 0x13: state_break_out(m); break;
    case 0x14: state_wily5_end(m); break;
    case 0x15: state_wily6_end(m); break;
    default: (void)MM3_FAULT(m); break;                      /* (the table has $16) */
    }
}
