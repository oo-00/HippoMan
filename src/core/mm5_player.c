/* mm5_player.c -- Mega Man 5's player, bank $1B $8000 (with $1C at $A000),
 * transcribed.  See mm5_player.h. */
#include "core/mm5_player.h"
#include "core/mm5_game.h"

#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_stage.h"
#include "core/mm5_camera.h"
#include "core/mm5_enemies.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

/* Pads ($14 new, $16 held). */
#define P_A       0x80u
#define P_B       0x40u
#define P_UP      0x08u
#define P_DOWN    0x04u

static void anim(Mm5Machine *m, uint8_t a) { mm5_anim_set(m, 0u, a); }

void mm5_buster_palette(Mm5Machine *m)
{
    int y;
    for (y = 3; y >= 0; --y) {
        if (R(0x32) != 0u) {
            R(0x0610u + (unsigned)y) = R(0x0630u + (unsigned)y);
            R(0x0614u + (unsigned)y) = R(0x0634u + (unsigned)y);
        } else {
            R(0x0630u + (unsigned)y) = R(0x0610u + (unsigned)y) = RD(0xD4B2u + (unsigned)y);
            R(0x0634u + (unsigned)y) = R(0x0614u + (unsigned)y) = RD(0xD4B6u + (unsigned)y);
        }
    }
    R(0x0610) = R(0x0600);
    R(0x18) = 0xFFu;
}

/* ---- helpers ---------------------------------------------------------------------- */

/* $984F / $9845: the tiles beside / below him, $36 kept. */
static void tiles_h(Mm5Machine *m, uint8_t y)
{
    uint8_t keep = R(0x36);
    (void)mm5_tiles_horizontal(m, 0u, y);
    R(0x36) = keep;
}

static void tiles_v(Mm5Machine *m, uint8_t y)
{
    uint8_t keep = R(0x36);
    (void)mm5_tiles_vertical(m, 0u, y);
    R(0x36) = keep;
}

/* $916B: the buster's three colours, step y ($8F47/$8F4F/$8F57). */
static void charge_colours(Mm5Machine *m, uint8_t y)
{
    R(0x0611) = R(0x0631) = RD(0x8F47u + y);
    R(0x0612) = R(0x0632) = RD(0x8F4Fu + y);
    R(0x0613) = R(0x0633) = RD(0x8F57u + y);
    R(0x18) = 0xFFu;
}

/* $914C: the colours for charge A ($56 wraps to $50: the full charge's
 * flash). */
static void charge_step(Mm5Machine *m, uint8_t a)
{
    uint8_t y;
    if (a == 0x56u) {
        a = 0x50u;
        R(0x38) = a;
    }
    if (a >= 0x50u) {
        y = (uint8_t)(((a & 0x0Fu) >> 1) + 5u);
    } else if (!(a & 2u)) {                            /* LSR LSR: the carry is bit 1 */
        y = 0u;
    } else {
        y = (uint8_t)((a >> 4) & 7u);
    }
    charge_colours(m, y);
}

/* $918B: a shot from slot y -- its size by the charge ($9591), speed,
 * sound, the pose; the charge's colours back. */
static void fire(Mm5Machine *m, uint8_t y)
{
    uint8_t x = 0u;
    if (R(0x30) == 3u && (R(0x16) & 3u)) {            /* on a ladder: turned */
        O(MM5_O_DIR, 0u) = (uint8_t)(R(0x16) & 3u);
        R(0x31) = O(MM5_O_DIR, 0u);
        mm5_face_dir(m, 0u);
    }
    if (R(0x30) != 4u) {                               /* $919F: the pose */
        R(0x33) = 0x10u;
        if (R(0x34) == 0u) {
            R(0x34) = 1u;
            ++O(MM5_O_ANIM, 0u);
        }
    }
    O(MM5_O_DIR, y) = (O(MM5_O_FLAGS, 0u) & 0x20u) ? 1u : 2u;
    while (R(0x38) >= RD(0x9591u + x)) {               /* $91C5 */
        ++x;
        if (x == 2u) { break; }
    }
    R(0x10) = (uint8_t)((O(MM5_O_DIR, y) & 1u) | RD(0x9597u + x));
    O(MM5_O_XSFRAC, y) = RD(0x959Au + x);
    O(MM5_O_XSPEED, y) = RD(0x959Du + x);
    if (R(0x32) != 1u) { R(0x5B) = RD(0x95A0u + x); }
    mm5_sfx(m, RD(0x95A3u + x), x);
    R(0x0408u + y) = 0u;
    mm5_spawn_offset(m, 0u, y, RD(0x9594u + x));
    R(0x0408u + y) = 0u;
    O(MM5_O_TYPE, y) = 0x70u;
    O(MM5_O_VARA, y) = R(0x38);
    if (R(0x30) == 4u) {
        O(MM5_O_XSFRAC, y) = 0x33u;
        O(MM5_O_XSPEED, y) = 7u;
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + 6u);
    }
    if (R(0x38) != 0u) { charge_colours(m, 0u); }      /* $922D */
    R(0x38) = 0u;
}

/* $90F0: B pressed: a shot from the first free slot of 3-1, unless a
 * charged one ($A8/$A9) is out. */
static void fire_free(Mm5Machine *m)
{
    uint8_t y;
    for (y = 3u; y != 0u; --y) {
        if (O(MM5_O_TYPE, y) != 0u && (O(MM5_O_ANIM, y) == 0xA8u || O(MM5_O_ANIM, y) == 0xA9u)) { return; }
    }
    for (y = 3u; y != 0u; --y) {
        if (O(MM5_O_TYPE, y) == 0u) {
            fire(m, y);
            return;
        }
    }
}

/* $90E3: the Mega Buster -- B pressed a shot; held, the charge ($38, its
 * sound at $20, its colours); let go charged ($10 up), a bigger shot. */
static void buster(Mm5Machine *m);
void mm5_buster(Mm5Machine *m) { buster(m); }

static void buster(Mm5Machine *m)
{
    if (R(0x14) & P_B) {
        if (R(0x0301) == 0x45u) { return; }
        fire_free(m);
        return;
    }
    if (R(0x32) != 0u || R(0x30) == 4u) { return; }   /* $9110 */
    if (!(R(0x16) & P_B)) {
        if (R(0x38) < 0x10u) { return; }
        if (R(0x38) < 0x50u) {
            fire_free(m);
            return;
        }
        if ((R(0x0301) | R(0x0302) | R(0x0303)) == 0u) {
            fire(m, 1u);
            return;
        }
        R(0x38) = 0u;                                  /* $9139 */
    }
    if (R(0x38) == 0x20u) { mm5_sfx(m, 0x22u, 0u); }   /* $913D */
    ++R(0x38);
    charge_step(m, R(0x38));
}

/* $906B: the weapon's routine ($9571/$9581 by $32), unless off the screen
 * or out of energy. */
static void weapon(Mm5Machine *m)
{
    uint8_t y;
    if (O(MM5_O_YHI, 0u) != 0u) { return; }
    y = R(0x32);
    if (R(0x00B0u + y) == RD(0x95C5u + y)) { return; }
    R(0x00) = RD(0x9571u + y);
    R(0x01) = RD(0x9581u + y);
    if (y == 0u) { buster(m); return; }
    mm5_weapon_fire(m);                                /* mm5_weapons.c */
}

/* $95F8: Up on a ladder ($48/$49 = $20): state 3, at the ladder's middle. */
static void ladder_grab(Mm5Machine *m)
{
    if (!(R(0x16) & RD(0x9069u + R(0xAF)))) { return; }
    if (!(O(MM5_O_FLAGS, 0u) & 0x80u)) { return; }
    tiles_h(m, (uint8_t)(2u | R(0xAF)));
    if (O(MM5_O_YHI, 0u) != 0u) { return; }
    if (R(0xAF) != 0u) {
        if (R(0x4A) != 0x20u && R(0x49) != 0x20u) { return; }
    } else if (R(0x48) != 0x20u && R(0x49) != 0x20u) {
        return;
    }
    R(0x30) = 3u;
    O(MM5_O_XLO, 0u) = (uint8_t)((O(MM5_O_XLO, 0u) & 0xF0u) | 8u);
    O(MM5_O_YSFRAC, 0u) = 0x4Cu;
    O(MM5_O_YSPEED, 0u) = 1u;
    anim(m, (uint8_t)(0x0Au + R(0x34)));
}

/* $97DF: on landing, Gyro Man's ($27 = 3) crumbling blocks; the carry
 * passed on. */
static int crumble(Mm5Machine *m, int c)
{
    uint8_t y;
    if (!c || R(0x27) != 3u) { return c; }
    R(0x10) = 0x1Eu;
    if (R(0x48) != 0x30u) {
        if (R(0x4A) != 0x30u) { return c; }
        ++R(0x10);
    }
    for (y = 8u; y != 0x18u && O(MM5_O_TYPE, y) != 0u; ++y) { }   /* $97FA: $FF16F */
    if (y == 0x18u) { return c; }
    mm5_spawn_offset(m, 0u, y, 0x62u);                 /* the block that falls (type $0C) */
    R(0x0408u + y) = 0u;
    O(MM5_O_FLAGS, y) = (uint8_t)((O(MM5_O_FLAGS, y) & 0xDFu) | 0x0Au);
    O(MM5_O_XLO, y) = (uint8_t)((O(MM5_O_XLO, y) & 0xF0u) | 8u);
    O(MM5_O_YLO, y) = 0xC8u;
    O(MM5_O_TYPE, y) = 0x0Cu;
    O(MM5_O_VARA, y) = 0x2Au;
    O(MM5_O_YSFRAC, y) = 0xC0u;                        /* $FEA34 */
    O(MM5_O_YSPEED, y) = 0xFFu;
    mm5_block_pos(m, y);
    mm5_block_mark(m, y);
    O(MM5_O_VARB, y) = R(0x22);
    O(MM5_O_VARC, y) = R(0x10);
    return c;
}

/* $964C: after his fall: the conveyors he stands on (classes $50/$70:
 * pushed by $39/$3A), a vertical stage's ceiling crushing him, the water
 * ($27 = 4, stage $0D), Charge Man's train, and (every other pair of
 * frames) whether he is behind the background (class $60); the carry and
 * $49/$11 kept. */
static int after_fall(Mm5Machine *m, int c)
{
    uint8_t k49 = R(0x49), k11 = R(0x11);
    int push = 0;
    if (R(0x39) != 0u) {
        push = 1;
    } else if (c) {
        uint8_t a;
        R(0x39) = 1u;
        a = R(0x49);
        if (a != 0x50u && a != 0x70u) {
            a = R(0x48);
            if (a == R(0x49)) { a = R(0x4A); }
        }
        if (a == 0x50u || a == 0x70u) {
            if (a == 0x70u) { ++R(0x39); }
            R(0x3A) = 0x80u;
            R(0x3B) = 0u;
            push = 1;
        }
    }
    if (push || c) {
        if (push) {                                    /* $9684 */
            uint8_t f = O(MM5_O_FLAGS, 0u), sf = O(MM5_O_XSFRAC, 0u), sp = O(MM5_O_XSPEED, 0u), d = O(MM5_O_DIR, 0u);
            O(MM5_O_XSFRAC, 0u) = R(0x3A);
            O(MM5_O_XSPEED, 0u) = R(0x3B);
            O(MM5_O_DIR, 0u) = R(0x39);
            (void)mm5_move_dir_x_probe(m, 0u, R(0x30) == 2u ? 4u : 0u);
            O(MM5_O_DIR, 0u) = d;
            O(MM5_O_XSPEED, 0u) = sp;
            O(MM5_O_XSFRAC, 0u) = sf;
            O(MM5_O_FLAGS, 0u) = f;
        }
        R(0x39) = 0u;                                  /* $96C0 */
        if (R(0x46) != 0u && RD(0x97CFu + R(0x26)) != 0u) {
            (void)mm5_tiles_vertical(m, 0u, R(0x30) == 2u ? 0x26u : 0x25u);
            if (R(0x10) & 0x10u) { R(0x36) = 0xF0u; }
        }
    }
    if (R(0x27) == 4u || R(0x26) == 0x0Du) {          /* $96E5: the water ($53; $52 the slow fall) */
        int w = 1;
        if (R(0x27) == 4u) {
            R(0x10) = 0x80u;
            R(0x53) = 0x80u;
        } else if (R(0x0378) >= 0xE0u || R(0x0390) != 0u) {
            R(0x10) = R(0x53);
        } else {
            tiles_v(m, 6u);
            if (R(0x10) == 0x80u) {
            } else if (R(0x10) == 0x20u || R(0x10) == 0x40u) {
                R(0x10) = R(0x53);
            } else {
                R(0x10) = 0u;
            }
        }
        if (R(0x52) == 0u) {                           /* $9728 */
            if (R(0x10) == 0u) { w = 0; } else { R(0x52) = 3u; }
        }
        if (w) { --R(0x52); }
        if (R(0x10) != R(0x53)) {                      /* $9736: in or out: a splash */
            R(0x53) = R(0x10);
            if (R(0x10) == 0u) { R(0x11) = (uint8_t)(R(0x11) + 0x10u); }
            if (R(0x0305) == 0u) {
                mm5_spawn_at(m, 0u, 5u, 0x8Bu);
                R(0x0305) = 1u;
                R(0x037D) = (uint8_t)(R(0x11) & 0xF0u);
                mm5_sfx(m, 0x3Au, 0u);
            }
        }
    } else {
        R(0x52) = 0u;
    }
    if (R(0x26) == 5u && R(0xF9) != 0x13u && R(0xF9) >= 5u && --R(0x57) == 0u) {   /* $9766: the train's rumble */
        uint8_t y = (uint8_t)(R(0x58)++ & 1u);
        R(0x57) = RD(0x97C9u + y);
        mm5_sfx(m, RD(0x97CBu + y), 0u);
        if (R(0x99) == 0u) { R(0xFA) = RD(0x97CDu + y); }
    }
    if (!(R(0x9D) & 2u)) {                             /* $9795 */
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xEFu);
        tiles_h(m, 0x18u);
        if (R(0x42) != 0x60u) { tiles_h(m, 0x19u); }
        if (R(0x42) == 0x60u) { O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x10u); }
    }
    R(0x11) = k11;
    R(0x49) = k49;
    return c;
}

/* ---- the states ------------------------------------------------------------------- */

/* $8215 (state 1, and every state's fall): the Y speed and gravity; in the
 * air, the jump cut short when A is let go; landed, state 0.  Carry:
 * standing (and already state 0). */
static int air(Mm5Machine *m)
{
    uint8_t y = 0u;
    int c = mm5_fall(m, 0u, &y);
    c = crumble(m, c);
    c = after_fall(m, c);
    if (m->faults) { return 0; }
    if (c && R(0x26) == 0x0Eu && O(MM5_O_XHI, 0u) == 4u) {
        O(MM5_O_YSFRAC, 0u) = 0x80u;
        O(MM5_O_YSPEED, 0u) = 0xFDu;
    }
    if (c) {                                           /* $826E: on the ground */
        if (R(0x30) == 0u) { return 1; }
        R(0x30) = 0u;
        anim(m, (uint8_t)(4u + R(0x34)));
        mm5_sfx(m, 0x1Bu, 0u);
    } else {
        if (O(MM5_O_ANIM, 0u) != 7u) {
            anim(m, (uint8_t)(7u + R(0x34)));
            R(0x30) = 1u;
        }
        if ((R(0xAF) != 0u) == ((O(MM5_O_YSPEED, 0u) & 0x80u) != 0u)) {   /* rising */
            if (!(R(0x16) & P_A)) {
                O(MM5_O_YSFRAC, 0u) = 0u;
                O(MM5_O_YSPEED, 0u) = 0u;
            }
        }
    }
    O(MM5_O_DIR, 0u) = (uint8_t)(R(0x16) & 3u);        /* $8283 */
    R(0x31) = O(MM5_O_DIR, 0u);
    (void)mm5_move_dir_x_probe(m, 0u, 0u);
    weapon(m);
    ladder_grab(m);
    return 0;
}

/* $80A4: a jump. */
static void jump(Mm5Machine *m)
{
    O(MM5_O_YSFRAC, 0u) = 0u;
    O(MM5_O_YSPEED, 0u) = R(0xAF) != 0u ? 0xFBu : 5u;
    (void)air(m);
}

/* $832D: the charge's colours go on while he slides. */
static void slide_charge(Mm5Machine *m)
{
    R(0x00) = (uint8_t)(R(0x9D) & 7u);
    if (R(0x38) != 0u) { charge_step(m, (uint8_t)((R(0x38) & 0xF8u) + R(0x00))); }
}

/* $830C: the slide over: standing, walking speed. */
static void slide_end(Mm5Machine *m)
{
    R(0x30) = 0u;
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
    anim(m, 4u);
    O(MM5_O_YSFRAC, 0u) = RD(0x8EF3u + R(0xAF));
    O(MM5_O_YSPEED, 0u) = RD(0x8EF5u + R(0xAF));
    slide_charge(m);
}

/* $82C8: the slide's body: the way turned (the timer $35 cleared), on
 * until the timer runs out or a wall, then up if there is room. */
static void slide_body(Mm5Machine *m)
{
    if (R(0x16) & 3u) {
        R(0x00) = (uint8_t)(R(0x16) & 3u);
        if (!(R(0x00) & R(0x31))) {
            R(0x31) = R(0x00);
            O(MM5_O_DIR, 0u) = R(0x00);
            R(0x35) = 0u;
        }
    }
    if (!mm5_move_dir_x_probe(m, 0u, (uint8_t)((R(0xAF) << 1) + 4u)) && R(0x35) != 0u) {
        if (--R(0x35) != 0u) {
            slide_charge(m);
            return;
        }
    }
    (void)mm5_tiles_vertical(m, 0u, (uint8_t)(2u | R(0xAF)));   /* $82F2: room to stand? */
    if (R(0x10) & 0x10u) {
        slide_charge(m);
        return;
    }
    O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, 0u) - RD(0x8EF1u + R(0xAF)));
    slide_end(m);
}

/* $8299: state 2, sliding: off an edge ends it; A (not Down, room above)
 * jumps out of it. */
static void state_slide(Mm5Machine *m)
{
    uint8_t y = 4u;
    int c = mm5_fall(m, 0u, &y);
    c = after_fall(m, c);
    if (m->faults) { return; }
    if (!c) {
        slide_end(m);
        return;
    }
    if ((R(0x14) & P_A) && !(R(0x16) & P_DOWN)) {
        tiles_v(m, (uint8_t)(2u | R(0xAF)));
        if (R(0x10) == 0u) {
            O(MM5_O_XSFRAC, 0u) = 0x4Cu;
            O(MM5_O_XSPEED, 0u) = 1u;
            jump(m);
            return;
        }
    }
    slide_body(m);
}

/* $820E: the weapon and a ladder above, at the end of state 0's frame. */
static void ground_tail(Mm5Machine *m)
{
    weapon(m);
    ladder_grab(m);
}

/* $808D: state 0, on the ground: A jumps (Down+A slides, the dust in slot
 * 5), Down on a ladder's top climbs down, left/right walk (a step's
 * tiptoe first), B shoots, Up grabs a ladder. */
static void state_ground(Mm5Machine *m)
{
    uint8_t a;
    if (!air(m)) { return; }
    if (R(0x14) & P_A) {
        if (!(R(0x16) & RD(0x9067u + R(0xAF)))) {      /* $80A4: a jump */
            jump(m);
            return;
        }
        R(0x08) = (O(MM5_O_FLAGS, 0u) & 0x20u) ? 1u : 2u;   /* $80C2: a slide */
        if (R(0x16) & 3u) { R(0x08) = (uint8_t)(R(0x16) & 3u); }
        tiles_h(m, (uint8_t)((R(0x08) >> 1) + 8u));
        if (!(R(0x10) & 0x10u)) {
            R(0x31) = R(0x08);
            O(MM5_O_DIR, 0u) = R(0x08);
            R(0x35) = 0x1Au;
            R(0x30) = 2u;
            O(MM5_O_XSFRAC, 0u) = 0x80u;
            O(MM5_O_XSPEED, 0u) = 2u;
            if (R(0x32) == 8u && R(0xB8) != 0x80u) {   /* $8110: the kick (a unit, its sound, $B0) */
                uint8_t v = (uint8_t)(R(0xB8) & 0x7Fu);
                R(0x00) = 1u;                          /* ($953D) */
                v = v < 1u ? 0u : (uint8_t)(v - 1u);
                R(0xB8) = (uint8_t)(v | 0x80u);
                mm5_sfx(m, 0x23u, 0u);
                anim(m, 0xB0u);
            } else {
                anim(m, 0x10u);
            }
            O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, 0u) + RD(0x8EF1u + R(0xAF)));
            R(0x34) = 0u;
            R(0x33) = 0u;
            if (R(0x0305) == 0u) {
                mm5_spawn_at(m, 0u, 5u, 0x17u);
                R(0x0305) = 1u;
                R(0x040D) = 0u;
            }
            slide_body(m);
            return;
        }
    }
    /* $814A */
    if ((R(0x16) & RD(0x8EF7u + R(0xAF))) && R(0x49) == 0x40u) {   /* down a ladder from its top */
        O(MM5_O_YLO, 0u) = (uint8_t)((R(0x11) & 0xF0u) | RD(0x8EF9u + R(0xAF)));
        O(MM5_O_XLO, 0u) = (uint8_t)((O(MM5_O_XLO, 0u) & 0xF0u) | 8u);
        O(MM5_O_YSFRAC, 0u) = 0x4Cu;
        O(MM5_O_YSPEED, 0u) = 1u;
        R(0x30) = 3u;
        anim(m, (uint8_t)(0x14u + R(0x34)));
        ground_tail(m);
        return;
    }
    a = O(MM5_O_ANIM, 0u);
    if (a == 4u || a == 5u) {                          /* $81B5: landing */
        if (!(R(0x16) & 3u)) {
            anim(m, (uint8_t)(0x0Du + R(0x34)));       /* $81E1 */
            ground_tail(m);
            return;
        }
        if (R(0x16) & 3u & R(0x31)) { goto walk; }
        goto step;
    }
    if (a == 0x0Du || a == 0x0Eu || a == 0x0Fu) {      /* $819D: the tiptoe */
        if (O(MM5_O_FRAME, 0u) == 0u) {
            ground_tail(m);
            return;
        }
        if (!(R(0x16) & 3u)) { goto stand; }
        R(0x31) = (uint8_t)(R(0x16) & 3u);
        anim(m, (uint8_t)(4u + R(0x34)));
        goto walk;
    }
step:                                                  /* $81BF */
    if (!(R(0x16) & 3u)) { goto stand; }
    R(0x31) = (uint8_t)(R(0x16) & 3u);
    anim(m, (uint8_t)(0x0Du + R(0x34)));
walk:                                                  /* $81CF */
    if (O(MM5_O_VARE, 0u) != 0u) { goto still; }
    O(MM5_O_DIR, 0u) = R(0x31);
    (void)mm5_move_dir_x_probe(m, 0u, 0u);
    ground_tail(m);
    return;
stand:                                                 /* $81E8 */
    {
        uint8_t y = R(0x73);
        if (y != 0u && R(0x34) == 0u && O(MM5_O_ANIM, y) == 0x52u) {
            if (O(MM5_O_ANIM, 0u) != 0x1Bu) { anim(m, 0x1Bu); }
            return;
        }
    }
still:                                                 /* $8201 */
    a = (uint8_t)(1u + R(0x34));
    if (a != O(MM5_O_ANIM, 0u)) { anim(m, a); }
    ground_tail(m);
}

/* $83C8: off the ladder: state 0, falling. */
static void ladder_off(Mm5Machine *m)
{
    R(0x30) = 0u;
    mm5_speed_y_reset(m, 0u);
    R(0x31) = (O(MM5_O_FLAGS, 0u) & 0x20u) ? 1u : 2u;
}

/* $8340: state 3, on a ladder: up/down climbs (off its top or onto the
 * ground below, back to state 0), A lets go; shooting holds him. */
static void state_ladder(Mm5Machine *m)
{
    uint8_t a;
    int y;
    weapon(m);
    if (m->faults || R(0x34) != 0u) { return; }
    a = (uint8_t)(R(0x16) & 0x0Cu);
    if (a == 0u) {
        O(MM5_O_TIMER, 0u) = 0u;
    } else {
        O(MM5_O_DIR, 0u) = a;
        R(0x31) = a;
        if (mm5_move_dir_y_probe(m, 0u, 0u)) {
            if (O(MM5_O_DIR, 0u) & RD(0x8EF7u + R(0xAF))) { ladder_off(m); return; }
            O(MM5_O_TIMER, 0u) = 0u;                   /* $83B7 */
            goto let_go;
        }
    }
    tiles_h(m, (uint8_t)(2u | R(0xAF)));               /* $836C: still a ladder? */
    for (y = 2; y >= 0; --y) {
        a = R(0x0048u + (unsigned)y);
        if (a == 0x20u || a == 0x40u) { break; }
    }
    if (y < 0) { ladder_off(m); return; }
    O(MM5_O_XLO, 0u) = (uint8_t)((O(MM5_O_XLO, 0u) & 0xF0u) | 8u);    /* $8386 */
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xEFu);
    a = 0x0Au;
    if (R(0x49) == 0u && R(0x0048u + (unsigned)(R(0xAF) << 1)) == 0u) { a = 0x14u; }   /* at its top */
    a = (uint8_t)(a + R(0x34));
    if (a != O(MM5_O_ANIM, 0u)) {
        anim(m, a);
        return;
    }
let_go:                                                /* $83BC */
    if ((R(0x16) & 0x0Cu) || !(R(0x14) & P_A)) { return; }
    ladder_off(m);
}

/* $9859: kept 16 px inside the screen's edges. */
static void screen_edges(Mm5Machine *m)
{
    unsigned s;
    R(0x03) = 0xFFu;
    R(0x00) = (uint8_t)(O(MM5_O_XLO, 0u) - R(0xFC));
    s = (unsigned)R(0x00) - 0x10u;
    R(0x02) = (uint8_t)s;
    if (s <= 0xFFu) {
        ++R(0x03);
        s = (unsigned)R(0x00) - 0xF2u;
        R(0x02) = (uint8_t)s;
        if (s > 0xFFu || R(0x02) == 0u) { return; }
    }
    s = (unsigned)O(MM5_O_XLO, 0u) - R(0x02);
    O(MM5_O_XLO, 0u) = (uint8_t)s;
    O(MM5_O_XHI, 0u) = (uint8_t)(O(MM5_O_XHI, 0u) - R(0x03) - (s > 0xFFu ? 1u : 0u));
}

/* $845F: state 6, hurt: knocked back against the way he faces (slower if
 * the pads push back), until the animation's frame 9: flashing, back to
 * the state he was in ($0498), or sliding. */
static void state_hurt(Mm5Machine *m)
{
    uint8_t y = O(MM5_O_VARD, 0u), f;
    (void)mm5_fall(m, 0u, &y);
    O(MM5_O_XSFRAC, 0u) = 0x80u;
    O(MM5_O_XSPEED, 0u) = 0u;
    if (R(0x16) & 3u) {
        R(0x00) = (uint8_t)((((R(0x16) & 3u) ^ 3u) << 4) & 0x20u);
        if ((O(MM5_O_FLAGS, 0u) & 0x20u) == R(0x00)) { O(MM5_O_XSFRAC, 0u) = 0x40u; }
    }
    y = O(MM5_O_VARD, 0u);
    f = O(MM5_O_FLAGS, 0u);
    if (!(f & 0x20u)) { (void)mm5_move_right_probe(m, 0u, y); }
    else              { (void)mm5_move_left_probe(m, 0u, (uint8_t)(y + 1u)); }
    if (O(MM5_O_VARC, 0u) == 4u) { screen_edges(m); }
    if (R(0x055D) == 0x12u) {                          /* the sweat (slot 5) follows him */
        R(0x0335) = O(MM5_O_XLO, 0u);
        R(0x034D) = O(MM5_O_XHI, 0u);
    }
    O(MM5_O_FLAGS, 0u) = f;
    if (O(MM5_O_FRAME, 0u) != 9u) { return; }
    O(MM5_O_FLASH, 0u) = 0x3Cu;
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
    R(0x30) = O(MM5_O_VARC, 0u);
    if (R(0x30) == 0u) { return; }
    if (R(0x30) != 2u) {
        anim(m, 0x1Du);
        return;
    }
    O(MM5_O_YLO, 0u) = (uint8_t)(O(MM5_O_YLO, 0u) + RD(0x8EF1u + R(0xAF)));
    O(MM5_O_XSFRAC, 0u) = 0x80u;
    O(MM5_O_XSPEED, 0u) = 2u;
    anim(m, 0x10u);
    R(0x35) = 0u;
}

/* $8539: state 8: READY (animation $1A) to its frame $0F, then the beam
 * falls in (animation $13) to the ground and lands (frame 4). */
static void state_beam(Mm5Machine *m)
{
    R(0x52) = 0u;
    R(0x55) = 0u;
    O(MM5_O_FLASH, 0u) = 0u;
    if (O(MM5_O_ANIM, 0u) != 0x13u) {
        if (O(MM5_O_FRAME, 0u) != 0x0Fu) { goto done; }
        anim(m, 0x13u);
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 8u;
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
        O(MM5_O_YLO, 0u) = 0u;
        if (R(0x26) == 0x0Eu && O(MM5_O_XHI, 0u) == 3u) { O(MM5_O_XLO, 0u) = 0x50u; }
    }
    if (O(MM5_O_YLO, 0u) >= 0x70u) {                  /* $857C */
        tiles_h(m, 2u);
        R(0x53) = R(0x49);
        if (!(R(0x10) & 0x10u)) {                      /* $859B: landing? */
            uint8_t y;
            int c;
            {
                unsigned s = (unsigned)O(MM5_O_YSFRAC, 0u) + 0x40u;   /* $EA03 */
                O(MM5_O_YSFRAC, 0u) = (uint8_t)s;
                O(MM5_O_YSPEED, 0u) = (uint8_t)(O(MM5_O_YSPEED, 0u) + (s >> 8));
                if (O(MM5_O_YSPEED, 0u) == 0x0Fu) { O(MM5_O_YSFRAC, 0u) = 0u; }
            }
            y = 0u;
            c = mm5_move_down_probe(m, 0u, y);
            if (!c) { goto hold; }
            if (O(MM5_O_FRAME, 0u) == 0u && O(MM5_O_TIMER, 0u) == 1u) { mm5_sfx(m, 0x2Du, 0u); }
            if (O(MM5_O_FRAME, 0u) != 4u) { goto done; }
            anim(m, 1u);
            R(0x30) = 0u;
            mm5_speed_y_reset(m, 0u);
            goto hold;
        }
    }
    {                                                  /* $8592: still above, falling through */
        unsigned s = (unsigned)O(MM5_O_YSFRAC, 0u) + 0x40u;
        O(MM5_O_YSFRAC, 0u) = (uint8_t)s;
        O(MM5_O_YSPEED, 0u) = (uint8_t)(O(MM5_O_YSPEED, 0u) + (s >> 8));
        if (O(MM5_O_YSPEED, 0u) == 0x0Fu) { O(MM5_O_YSFRAC, 0u) = 0u; }
    }
    mm5_move_down_alt(m, 0u);
hold:                                                  /* $85C9 */
    O(MM5_O_TIMER, 0u) = 0u;
done:                                                  /* $85CE */
    R(0x3E) = O(MM5_O_YLO, 0u);
}

/* ---- the rides (Charge Man's train, Wave Man's bike) ---------------------------- */

/* An animation for him, the shooting pose off ($85DB). */
static void ride_anim(Mm5Machine *m, uint8_t a)
{
    if (O(MM5_O_ANIM, 0u) == a) { return; }
    anim(m, a);
    R(0x34) = 0u;
    R(0x33) = 0u;
}

/* $FE8DE: facing right, moved right. */
static void right_on(Mm5Machine *m)
{
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    mm5_move_right(m, 0u);
}

/* $9859: kept $10-$F2 across the screen. */
static void keep_on_screen(Mm5Machine *m)
{
    unsigned b;
    R(0x03) = 0xFFu;
    R(0x00) = (uint8_t)(O(MM5_O_XLO, 0u) - R(0xFC));
    b = R(0x00) < 0x10u;
    R(0x02) = (uint8_t)(R(0x00) - 0x10u);
    if (!b) {
        ++R(0x03);
        b = R(0x00) < 0xF2u;
        R(0x02) = (uint8_t)(R(0x00) - 0xF2u);
        if (b || R(0x02) == 0u) { return; }
    }
    b = O(MM5_O_XLO, 0u) < R(0x02);                    /* $9878 */
    O(MM5_O_XLO, 0u) = (uint8_t)(O(MM5_O_XLO, 0u) - R(0x02));
    O(MM5_O_XHI, 0u) = (uint8_t)(O(MM5_O_XHI, 0u) - R(0x03) - b);
}

/* $83DF: state 4, on the bike: A hops ($1D/$1E), Left/Right steer ($8F43),
 * the buster; at screen $40, the ride's end (state $0E). */
static void state_bike(Mm5Machine *m)
{
    uint8_t y = 0u;
    int c = mm5_fall(m, 0u, &y);
    R(0x10) = 0x1Eu;
    if (c) {
        --R(0x10);
        if (R(0x14) & P_A) {
            O(MM5_O_YSFRAC, 0u) = 0u;
            O(MM5_O_YSPEED, 0u) = 5u;
            ++R(0x10);
        }
    }
    if (R(0x10) != O(MM5_O_ANIM, 0u)) { anim(m, R(0x10)); }
    if (!(O(MM5_O_YSPEED, 0u) & 0x80u) && !(R(0x16) & P_A)) {
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 0u;
    }
    if (R(0x16) & 3u) {
        O(MM5_O_DIR, 0u) = (uint8_t)(R(0x16) & 3u);
        y = (uint8_t)(O(MM5_O_DIR, 0u) & 2u);
        O(MM5_O_XSFRAC, 0u) = RD(0x8F43u + y);
        O(MM5_O_XSPEED, 0u) = RD(0x8F44u + y);
        mm5_move_dir_x(m, 0u);
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
        keep_on_screen(m);
    }
    buster(m);
    if (c && O(MM5_O_XHI, 0u) == 0x40u) {
        R(0x30) = 0x0Eu;
        O(MM5_O_XSFRAC, 0u) = 0u;
        O(MM5_O_XSPEED, 0u) = 1u;
    }
}

/* $85D4: state 9, dropped from the train's end: falling; below $E0, the
 * screen faded (state $0A). */
static void state_drop(Mm5Machine *m)
{
    ride_anim(m, 7u);
    mm5_gravity_process(m, 0u);
    if (O(MM5_O_YLO, 0u) <= 0xE0u) { return; }
    O(MM5_O_FLAGS, 0u) = 0x24u;
    ++R(0x30);
    O(MM5_O_YLO, 0u) = 0xE8u;
    R(0x95) = 0u;
    mm5_fade_out(m);
    ++R(0x95);
}

/* $8606: state $0A: the colours ($8EFB), in again at X $30 (state 0). */
static void state_dropped(Mm5Machine *m)
{
    int y;
    for (y = 0x0F; y >= 0; --y) { R(0x0620u + (unsigned)y) = RD(0x8EFBu + (unsigned)y); }
    R(0xEB) = 0xF0u;
    R(0x95) = 0u;
    R(0x30) = 0u;
    O(MM5_O_YLO, 0u) = 0u;
    mm5_fade_in(m);
    ++R(0x95);
    O(MM5_O_FLAGS, 0u) = 0x20u;
    O(MM5_O_XLO, 0u) = 0x30u;
}

/* $862E: state $0B, carried along a path ($8F0B: screen, X, Y, the next
 * direction; $0468 the point); its end, falling free (state 0). */
static void state_path(Mm5Machine *m)
{
    uint8_t y, a;
    ride_anim(m, 7u);
    mm5_move_dir_x(m, 0u);
    mm5_move_dir_y(m, 0u);
    y = O(MM5_O_VARA, 0u);
    if (RD(0x8F0Bu + y) != O(MM5_O_XHI, 0u) || RD(0x8F0Cu + y) != O(MM5_O_XLO, 0u) ||
        RD(0x8F0Du + y) != O(MM5_O_YLO, 0u)) {
        return;
    }
    a = RD(0x8F0Eu + y);
    if (!(a & 0x80u)) {
        O(MM5_O_DIR, 0u) = a;
        O(MM5_O_VARA, 0u) = (uint8_t)(y + 4u);
        mm5_sfx(m, 0x1Fu, 0u);
        return;
    }
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xEFu);
    R(0x30) = 0u;
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
    O(MM5_O_YSFRAC, 0u) = 0u;
    O(MM5_O_YSPEED, 0u) = 0xFCu;
}

/* $8696: state $0D, onto the bike: carried right; on it ($1D), at screen
 * $0E the ride (state 4). */
static void state_bike_on(Mm5Machine *m)
{
    uint8_t y = 0u, a;
    int c;
    if (O(MM5_O_ANIM, 0u) == 0x1Du) {
        O(MM5_O_TIMER, 0u) = 0u;
        right_on(m);
        if (O(MM5_O_XHI, 0u) == 0x0Eu) { R(0x30) = 4u; }
        return;
    }
    c = mm5_fall(m, 0u, &y);
    a = c ? 4u : 7u;
    ride_anim(m, a);
    right_on(m);
    if (c && O(MM5_O_XLO, 0u) >= 0xA0u) {
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 5u;
    }
}

/* $86E3: state $0E, the ride's end: carried right; at $40:4C the bike
 * left behind ($1E), a hop; at screen $41, free (state 0). */
static void state_bike_off(Mm5Machine *m)
{
    uint8_t y = O(MM5_O_ANIM, 0u) == 0x1Du ? 0x17u : 0u;
    int c = mm5_fall(m, 0u, &y);
    if (O(MM5_O_ANIM, 0u) == 0x1Du) {
        R(0x00) = (uint8_t)((c ? 0x80u : 0u) | (R(0x00) >> 1));
    } else {
        uint8_t a = c ? 4u : 7u;
        R(0x00) = (uint8_t)((R(0x00) & 0xFEu) | (O(MM5_O_ANIM, 0u) >= 0x1Du ? 1u : 0u));   /* (ROR, ROL: the CMP's carry) */
        if (a != O(MM5_O_ANIM, 0u)) { anim(m, a); }
    }
    right_on(m);
    if (O(MM5_O_ANIM, 0u) == 0x1Du && O(MM5_O_XHI, 0u) == 0x40u && O(MM5_O_XLO, 0u) > 0x4Cu) {
        O(MM5_O_XLO, 0u) = 0x4Cu;
        for (y = 8u; y != 0x18u && O(MM5_O_TYPE, y) != 0u; ++y) { }
        if (y == 0x18u) { return; }
        mm5_spawn_at(m, 0u, y, 0x10u);
        O(MM5_O_TYPE, y) = 0x1Eu;
        anim(m, 7u);
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 5u;
    }
    if (O(MM5_O_XHI, 0u) == 0x41u) {
        R(0x30) = 0u;
        O(MM5_O_XSFRAC, 0u) = 0x4Cu;
        O(MM5_O_XSPEED, 0u) = 1u;
    }
}

/* $8509: state 7, dead: the timer ($0468/$0480) down; out, the restart. */
static int state_dead(Mm5Machine *m)
{
    unsigned t = (unsigned)O(MM5_O_VARA, 0u) | ((unsigned)O(MM5_O_VARB, 0u) << 8);
    O(MM5_O_VARA, 0u) = (uint8_t)(t - 1u);
    O(MM5_O_VARB, 0u) = (uint8_t)((t - 1u) >> 8);
    return t == 0u;
}

/* ---- the boss's room ----------------------------------------------------------------- */

/* $8B4A: state $19, waiting while the boss's bar fills: standing ($01),
 * facing right. */
static void state_boss_wait(Mm5Machine *m)
{
    if (O(MM5_O_ANIM, 0u) != 1u) {
        anim(m, 1u);
        R(0x34) = 0u;
        R(0x33) = 0u;
    }
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
}

/* $8AE4: state $18, the victory: slots 1-4 emptied each frame; on his
 * feet, the music ($11) and $0468 frames; then the boss beaten for good
 * ($6E) and on: the weapon ($0F), or out ($10; $14 Wily's). */
static void state_victory(Mm5Machine *m)
{
    uint8_t y, a;
    for (y = 4u; y != 0u; --y) { mm5_slot_delete(m, y); }
    y = 0u;
    a = mm5_fall(m, 0u, &y) ? 1u : 7u;
    if (a != O(MM5_O_ANIM, 0u)) { anim(m, a); }
    if (O(MM5_O_ANIM, 0u) != 1u) { return; }
    if (R(0xD9) != 0x11u) { mm5_music(m, 0x11u, 0u); }
    if (--O(MM5_O_VARA, 0u) != 0u) { return; }
    R(0x00) = RD(0xF2B2u + (R(0x26) & 7u));
    y = (uint8_t)(R(0x26) >> 3);
    R(0x006Eu + y) = (uint8_t)(R(0x006Eu + y) | R(0x00));
    if (R(0x26) == 0x0Bu) { R(0x30) = 0x14u; return; }
    if (R(0x26) >= 8u) { R(0x30) = 0x10u; return; }
    anim(m, 4u);
    R(0x30) = 0x0Fu;
}

/* $8759: state $0F, the weapon: to the room's middle ($80), a jump; held
 * at $78 as the weapon's pieces fly in (type $4D, $8F5F: four a round, 8
 * rounds, $18 frames apart), then out ($10). */
static void state_weapon(Mm5Machine *m)
{
    uint8_t y = 0u;
    if (mm5_fall(m, 0u, &y)) {
        int c;
        (void)mm5_move_dir_x_probe(m, 0u, 0u);
        c = 0x80u >= O(MM5_O_XLO, 0u);                 /* CPY {x}: the carry */
        if (O(MM5_O_XLO, 0u) != 0x80u) {
            if (O(MM5_O_DIR, 0u) & 1u) { if (c) { return; } }
            else if (!c) { return; }
        }
        O(MM5_O_XLO, 0u) = 0x80u;                      /* $8779 */
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 8u;
        anim(m, 7u);
        O(MM5_O_VARA, 0u) = 0u;
        O(MM5_O_VARB, 0u) = 0u;
        return;
    }
    if (!(O(MM5_O_YSPEED, 0u) & 0x80u) || 0x78u >= O(MM5_O_YLO, 0u)) { return; }   /* $8794 */
    O(MM5_O_YLO, 0u) = 0x78u;
    if (O(MM5_O_VARA, 0u) == 0u) {
        if (O(MM5_O_VARB, 0u) == 0x80u) {
            R(0x30) = 0x10u;
            mm5_speed_y_reset(m, 0u);
            return;
        }
        do {                                           /* $87B6 */
            for (y = 8u; y != 0x18u; ++y) {
                if (O(MM5_O_TYPE, y) == 0u) { break; }
            }
            if (y != 0x18u) {
                uint8_t k;
                mm5_spawn_at(m, 0u, y, 0x19u);
                O(MM5_O_TYPE, y) = 0x4Du;
                k = (uint8_t)(O(MM5_O_VARB, 0u) & 0x1Fu);
                O(MM5_O_XLO, y) = RD(0x8F5Fu + k);
                O(MM5_O_YLO, y) = RD(0x8F60u + k);
                O(MM5_O_VARB, y) = RD(0x8F61u + k);
                O(MM5_O_VARC, y) = 8u;
            }
            O(MM5_O_VARB, 0u) = (uint8_t)(O(MM5_O_VARB, 0u) + 4u);
        } while (O(MM5_O_VARB, 0u) & 0x0Fu);
        O(MM5_O_VARA, 0u) = 0x18u;
        mm5_sfx(m, 0x4Bu, 0u);
    }
    --O(MM5_O_VARA, 0u);                               /* $8801 */
}

/* $8807: state $10, out: on his feet, the beam (animation $13 from its
 * frame 4, the sound); up and away; off the screen, the timer ($0468,
 * $3C) of a death's end ($8509). */
static int state_out(Mm5Machine *m)
{
    if (O(MM5_O_YHI, 0u) != 0u) { return state_dead(m); }
    if (O(MM5_O_ANIM, 0u) != 0x13u) {
        uint8_t y = 0u;
        if (!mm5_fall(m, 0u, &y)) { return 0; }
        O(MM5_O_YSFRAC, 0u) = 0u;
        O(MM5_O_YSPEED, 0u) = 8u;
        anim(m, 0x13u);
        O(MM5_O_FRAME, 0u) = 4u;
        mm5_sfx(m, 0x35u, 0u);
        if (R(0xAF) != 0u) {
            R(0xAF) = 0u;
            O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xBFu);
        }
    }
    if (O(MM5_O_FRAME, 0u) != 0u) { return 0; }        /* $8846 */
    O(MM5_O_TIMER, 0u) = 0u;
    {                                                  /* $FEA03 */
        unsigned s = (unsigned)O(MM5_O_YSFRAC, 0u) + 0x40u;
        O(MM5_O_YSFRAC, 0u) = (uint8_t)s;
        O(MM5_O_YSPEED, 0u) = (uint8_t)(O(MM5_O_YSPEED, 0u) + (s >> 8));
        if (O(MM5_O_YSPEED, 0u) == 0x0Fu) { O(MM5_O_YSFRAC, 0u) = 0u; }
    }
    mm5_move_up_alt(m, 0u);
    if (O(MM5_O_YHI, 0u) == 0u) { return 0; }
    O(MM5_O_VARA, 0u) = 0x3Cu;
    O(MM5_O_VARB, 0u) = 0u;
    return 0;
}

/* $FEA03: the beam's speed up ($40 a frame, to $0F). */
static void beam_speedup(Mm5Machine *m)
{
    unsigned v = (unsigned)O(MM5_O_YSFRAC, 0u) + 0x40u;
    O(MM5_O_YSFRAC, 0u) = (uint8_t)v;
    O(MM5_O_YSPEED, 0u) = (uint8_t)(O(MM5_O_YSPEED, 0u) + (v >> 8));
    if (O(MM5_O_YSPEED, 0u) == 0x0Fu) { O(MM5_O_YSFRAC, 0u) = 0u; }
}

/* $8864: state $11, walked in to $84 (castle stage 4's scene), a pause
 * first ($0480). */
static void state_walk_in(Mm5Machine *m)
{
    uint8_t y = 0u, a;
    if (O(MM5_O_VARB, 0u) != 0u && --O(MM5_O_VARB, 0u) != 0u) { return; }
    a = mm5_fall(m, 0u, &y) ? 4u : 7u;
    if (a != O(MM5_O_ANIM, 0u)) { anim(m, a); }
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);   /* $FE8DE */
    mm5_move_right(m, 0u);
    if (0x84u >= O(MM5_O_XLO, 0u)) { return; }
    O(MM5_O_XLO, 0u) = 0x84u;
    anim(m, 1u);
    R(0x30) = 0x12u;
}

/* $8898: state $12, watching: hit ($11) until frame 9; pushed ($0D) back
 * to $5C. */
static void state_watch(Mm5Machine *m)
{
    if (O(MM5_O_ANIM, 0u) == 0x11u) {
        if (O(MM5_O_FRAME, 0u) == 9u) { anim(m, 1u); }
        return;
    }
    if (O(MM5_O_ANIM, 0u) != 0x0Du) { return; }
    if (O(MM5_O_FRAME, 0u) != 0u) { return; }
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xDFu);   /* $FE904 */
    mm5_move_left(m, 0u);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    if (0x5Cu < O(MM5_O_XLO, 0u)) { return; }
    O(MM5_O_XLO, 0u) = 0x5Cu;
    anim(m, 1u);
}

/* $88CA: state $13, dropped by Proto Man: landed at $40, his energy back
 * to $0468 a unit every 4 frames; the room's blocks ($8F7F: ten, the list
 * at $06C0 by $43) put back one every 4 frames, then free. */
static void state_dropped_in(Mm5Machine *m)
{
    uint8_t y = 0u;
    if (!mm5_fall(m, 0u, &y)) {
        (void)mm5_move_left_probe(m, 0u, 1u);
        return;
    }
    O(MM5_O_XLO, 0u) = 0x40u;
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    if (O(MM5_O_ANIM, 0u) != 1u) {
        anim(m, 1u);
        mm5_slot_delete(m, O(MM5_O_VARB, 0u));
        return;
    }
    if (R(0x9D) & 3u) { return; }
    if (O(MM5_O_VARA, 0u) != R(0xB0)) {
        mm5_sfx(m, 0x26u, 0u);
        ++R(0xB0);
        O(MM5_O_VARB, 0u) = 9u;
        return;
    }
    {
        uint8_t x;
        y = (uint8_t)(O(MM5_O_VARB, 0u) * 6u);
        x = R(0x43);
        R(0x06C0u + x) = RD(0x8F7Fu + y);
        R(0x06C1u + x) = R(0x22) = RD(0x8F80u + y);
        R(0x06C2u + x) = R(0x10) = RD(0x8F81u + y);
        R(0x06C3u + x) = R(0x11) = RD(0x8F82u + y);
        R(0x02) = RD(0x8F83u + y);
        R(0x03) = RD(0x8F84u + y);
        R(0x43) = (uint8_t)(x + 4u);
        for (y = 8u; y != 0x18u && O(MM5_O_TYPE, y) != 0u; ++y) { }   /* $FF16F */
        if (y == 0x18u) { return; }
        mm5_sfx(m, 0x2Bu, 0u);
        mm5_spawn_at(m, 0u, y, 0x42u);
        O(MM5_O_TYPE, y) = 1u;
        O(MM5_O_YLO, y) = R(0x02);
        O(MM5_O_XLO, y) = R(0x03);
        R(0x0408u + y) = 0u;
        mm5_block_draw(m, y, R(0x11), 1);
        if ((int8_t)--O(MM5_O_VARB, 0u) < 0) { R(0x30) = 0u; }
    }
}

/* $898B: state $14, after Dark Man 4: to $38 on his feet; there, out
 * ($30 = $10, the main thread made again as after a death). */
static int state_after_dm4(Mm5Machine *m)
{
    uint8_t y = 0u, a = 7u;
    if (mm5_fall(m, 0u, &y)) {
        if (O(MM5_O_XLO, 0u) < 0x38u) {
            O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
            mm5_move_right(m, 0u);
            if (0x38u >= O(MM5_O_XLO, 0u)) { a = 4u; goto look; }
        } else {
            O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xDFu);
            mm5_move_left(m, 0u);
            if (0x38u < O(MM5_O_XLO, 0u)) { a = 4u; goto look; }
        }
        O(MM5_O_XLO, 0u) = 0x38u;
        O(MM5_O_FLAGS, 0u) = 0x20u;
        a = 1u;
        if (O(MM5_O_ANIM, 0u) == 1u) {
            R(0x30) = 0x10u;
            return 1;
        }
    }
look:
    if (a != O(MM5_O_ANIM, 0u)) {
        anim(m, a);
        R(0x33) = R(0x34) = 0u;
    }
    return 0;
}

/* ---- after the Wily Capsule ($8B64-$8EEE): Wily's escape, the castle falls ---- */

/* $8B64: state $1C, down on his feet ($04 walking, $07 in the air), to $2C;
 * there (the split done, $0468 frames) the room's colours ($8FF3), the
 * castle's shaking ($05F3), the music $4A: state $1D. */
static void state_to_wily(Mm5Machine *m)
{
    uint8_t y = 0u, a;
    int i;
    a = mm5_fall(m, 0u, &y) ? 4u : 7u;
    if (a != O(MM5_O_ANIM, 0u)) {
        anim(m, a);
        R(0x33) = R(0x34) = 0u;
    }
    if (O(MM5_O_ANIM, 0u) != 4u) { return; }
    if (O(MM5_O_XLO, 0u) < 0x2Cu) {
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
        mm5_move_right(m, 0u);
        if (O(MM5_O_XLO, 0u) < 0x2Cu) { return; }
    } else {
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xDFu);
        mm5_move_left(m, 0u);
        if (O(MM5_O_XLO, 0u) > 0x2Cu) { return; }
    }
    O(MM5_O_XLO, 0u) = 0x2Cu;
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    if (O(MM5_O_ANIM, 0u) != 1u) { anim(m, 1u); }
    if (R(0x99) != 0u) { return; }
    if (--O(MM5_O_VARA, 0u) != 0u) { return; }
    R(0x29) = 0x26u;
    R(0x2A) = 3u;
    R(0x2B) = 0u;
    R(0x55) = R(0x2D) = R(0x2E) = R(0x2F) = 0u;
    for (i = 0x0F; i >= 0; --i) { R(0x0600u + (unsigned)i) = R(0x0620u + (unsigned)i) = RD(0x8FF3u + (unsigned)i); }
    R(0x18) = 0xFFu;
    R(0x05F3) = 0x9Au;
    R(0x05FB) = 0u;
    R(0x05F7) = 0u;
    R(0x30) = 0x1Du;
    anim(m, 4u);
    mm5_music(m, 0x4Au, 0u);
}

/* $8CAE: Wily ($0510: his slot) carried along, $14 behind; every 8
 * frames the colours down a step, Wily's bit 4 cleared. */
static void wily_along(Mm5Machine *m)
{
    uint8_t y;
    int i;
    if (!(O(MM5_O_DIR, 0u) & 1u)) {
        y = O(MM5_O_SPAWN, 0u);
        O(MM5_O_YLO, y) = O(MM5_O_YLO, 0u);
        O(MM5_O_XLO, y) = (uint8_t)(O(MM5_O_XLO, 0u) - 0x14u);
    }
    if ((++O(MM5_O_VARA, 0u) & 7u) != 0u) { return; }
    for (i = 3; i >= 0; --i) {
        uint8_t v = R(0x0624u + (unsigned)i);
        v = v < 0x10u ? 0x0Fu : (uint8_t)(v - 0x10u);
        R(0x0604u + (unsigned)i) = R(0x0624u + (unsigned)i) = v;
        v = R(0x062Cu + (unsigned)i);
        v = v < 0x10u ? 0x0Fu : (uint8_t)(v - 0x10u);
        R(0x060Cu + (unsigned)i) = R(0x062Cu + (unsigned)i) = v;
    }
    R(0x18) = 0xFFu;
    y = O(MM5_O_SPAWN, 0u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) & 0xEFu);
}

/* $8C59: state $1E, the leap with Wily; landed: the music $4A, $78 frames
 * ($1F). */
static void state_leap(Mm5Machine *m)
{
    uint8_t y = 0u;
    if (!mm5_fall(m, 0u, &y)) {
        mm5_move_dir_x(m, 0u);
        R(0x3C) = O(MM5_O_XLO, 0u);
        if ((O(MM5_O_YSPEED, 0u) & 0x80u) && (O(MM5_O_DIR, 0u) & 1u)) { O(MM5_O_DIR, 0u) = 2u; }
        wily_along(m);
        return;
    }
    if (O(MM5_O_ANIM, 0u) == 1u) { return; }
    anim(m, 1u);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
    y = O(MM5_O_SPAWN, 0u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 0x20u);
    mm5_music(m, 0x4Au, 0u);
    O(MM5_O_VARA, 0u) = 0x78u;
    O(MM5_O_VARB, 0u) = 0u;
    R(0x30) = 0x1Fu;
    wily_along(m);
}

/* $8C03: state $1D, walking right to screen $0A's $80; the music $15,
 * $0100 frames; the leap. */
static void state_walk_out(Mm5Machine *m)
{
    if (O(MM5_O_ANIM, 0u) != 1u) {
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
        mm5_move_right(m, 0u);
        if (O(MM5_O_XHI, 0u) != 0x0Au) { return; }
        if (0x80u >= O(MM5_O_XLO, 0u)) { return; }
        O(MM5_O_XLO, 0u) = 0x80u;
        anim(m, 1u);
        mm5_music(m, 0x15u, 0u);
        O(MM5_O_VARA, 0u) = 0u;
    }
    if (--O(MM5_O_VARA, 0u) != 0u) { return; }
    O(MM5_O_DIR, 0u) = 1u;
    O(MM5_O_YSFRAC, 0u) = 0xA4u;
    O(MM5_O_YSPEED, 0u) = 6u;
    O(MM5_O_XSFRAC, 0u) = 0x6Au;
    O(MM5_O_XSPEED, 0u) = 2u;
    R(0x30) = 0x1Eu;
    anim(m, 7u);
    R(0x05F3) = 0u;
    state_leap(m);
}

/* $8D04: state $1F, his look $1F after $0468 frames (the room $0B to be
 * drawn); every 16 frames an explosion ($2F, $9007: twelve), then the
 * split set ($20). */
static void state_blasts(Mm5Machine *m)
{
    uint8_t a, y;
    if (O(MM5_O_ANIM, 0u) != 0x1Fu) {
        if (--O(MM5_O_VARA, 0u) != 0u) { return; }
        anim(m, 0x1Fu);
        R(0x23) = 0x0Bu;
        R(0x1E) = 0x80u;
    }
    a = O(MM5_O_VARA, 0u)++;
    if (a & 0x0Fu) { return; }
    for (y = 8u; y != 0x18u && O(MM5_O_TYPE, y) != 0u; ++y) { }   /* $FF16F */
    if (y == 0x18u) { return; }
    mm5_spawn_at(m, 0u, y, 0x42u);
    O(MM5_O_TYPE, y) = 0x2Fu;
    R(0x0408u + y) = 0u;
    {
        uint8_t k = O(MM5_O_VARB, 0u);
        O(MM5_O_YLO, y) = RD(0x9007u + k);
        O(MM5_O_XLO, y) = RD(0x9008u + k);
    }
    O(MM5_O_VARB, 0u) = (uint8_t)(O(MM5_O_VARB, 0u) + 2u);
    if (O(MM5_O_VARB, 0u) != 0x18u) { return; }
    O(MM5_O_VARA, 0u) = O(MM5_O_VARB, 0u) = O(MM5_O_VARC, 0u) = 0u;
    R(0x78) = R(0x79) = 0u;
    R(0x7A) = 0x23u;
    R(0x7B) = 0u;
    R(0x9B) = 0xBFu;
    R(0x99) = 5u;
    R(0x30) = 0x20u;
}

/* $8D7B: state $20, the ceiling coming down ($FA, faster to 8); at $66 it
 * shakes ($78); Wily's saucer ($04F8) gone: the music $4A, state $21. */
static void state_ceiling(Mm5Machine *m)
{
    unsigned v;
    uint8_t y;
    v = (unsigned)O(MM5_O_VARA, 0u) + 0x40u;
    O(MM5_O_VARA, 0u) = (uint8_t)v;
    O(MM5_O_VARB, 0u) = (uint8_t)(O(MM5_O_VARB, 0u) + (v >> 8));
    if (O(MM5_O_VARB, 0u) >= 8u) { O(MM5_O_VARB, 0u) = 8u; O(MM5_O_VARA, 0u) = 0u; }
    v = (unsigned)O(MM5_O_VARC, 0u) - O(MM5_O_VARA, 0u);
    O(MM5_O_VARC, 0u) = (uint8_t)v;
    v = (unsigned)R(0xFA) - O(MM5_O_VARB, 0u) - (v > 0xFFu);
    R(0xFA) = (uint8_t)v;
    if (v > 0xFFu) {
        R(0xFA) = (uint8_t)(R(0xFA) - 0x10u);
        R(0xFD) = 2u;
    }
    if (R(0xFD) == 0u) { return; }
    if (0x66u < R(0xFA)) { return; }
    R(0xFA) = 0x66u;
    R(0x78) = (uint8_t)(R(0x9D) & 2u);
    if (O(MM5_O_ANIM, 0u) != 0xC4u) { anim(m, 0xC4u); }
    y = O(MM5_O_VARG, 0u);
    if (O(MM5_O_TYPE, y) != 0u) { return; }
    O(MM5_O_VARB, 0u) = O(MM5_O_VARC, 0u) = 0u;
    O(MM5_O_VARA, 0u) = 1u;
    R(0x30) = 0x21u;
    mm5_music(m, 0x4Au, 0u);
}

/* $8DEE: state $21, the ceiling back up (to $6E); every 8 frames a block
 * ($C1, $901F: twelve) put back; then walking out ($22). */
static void state_rebuild(Mm5Machine *m)
{
    unsigned v = (unsigned)O(MM5_O_VARC, 0u) + 0x40u;
    uint8_t y, x;
    O(MM5_O_VARC, 0u) = (uint8_t)v;
    R(0xFA) = (uint8_t)(R(0xFA) + (v >> 8));
    if (0x6Eu < R(0xFA)) { R(0xFA) = 0x6Eu; }
    if (--O(MM5_O_VARA, 0u) != 0u) { return; }
    O(MM5_O_VARA, 0u) = 8u;
    y = O(MM5_O_VARB, 0u);
    x = R(0x43);
    R(0x06C0u + x) = RD(0x901Fu + y);
    R(0x06C1u + x) = R(0x22) = RD(0x9020u + y);
    R(0x06C2u + x) = R(0x10) = RD(0x9021u + y);
    R(0x06C3u + x) = R(0x11) = RD(0x9022u + y);
    R(0x02) = RD(0x9023u + y);
    R(0x03) = RD(0x9024u + y);
    R(0x43) = (uint8_t)(x + 4u);
    for (y = 8u; y != 0x18u && O(MM5_O_TYPE, y) != 0u; ++y) { }   /* $FF16F */
    if (y == 0x18u) { return; }
    mm5_sfx(m, 0x2Bu, 0u);
    mm5_spawn_at(m, 0u, y, 0u);
    O(MM5_O_TYPE, y) = 0xC1u;
    O(MM5_O_YLO, y) = R(0x02);
    O(MM5_O_XLO, y) = R(0x03);
    R(0x0408u + y) = 0u;
    mm5_block_draw(m, y, R(0x11), 1);
    O(MM5_O_VARB, 0u) = (uint8_t)(O(MM5_O_VARB, 0u) + 6u);
    if (O(MM5_O_VARB, 0u) != 0x48u) { return; }
    anim(m, 4u);
    R(0x30) = 0x22u;
    O(MM5_O_VARA, 0u) = 0u;
    O(MM5_O_XSFRAC, 0u) = 0x4Cu;
    O(MM5_O_XSPEED, 0u) = 1u;
}

/* $8E96: state $22, walking right to screen $0B; Wily ($0510) gone: $23. */
static void state_walk_end(Mm5Machine *m)
{
    uint8_t y = 0u, a;
    a = mm5_fall(m, 0u, &y) ? 4u : 7u;
    if (a != O(MM5_O_ANIM, 0u)) { anim(m, a); }
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 8u);
    if (O(MM5_O_XHI, 0u) != 0x0Bu) {
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
        mm5_move_right(m, 0u);
    }
    y = O(MM5_O_SPAWN, 0u);
    if (O(MM5_O_TYPE, y) != 0u) { return; }
    R(0x30) = 0x23u;
    O(MM5_O_VARA, 0u) = O(MM5_O_VARB, 0u) = 0x3Cu;
}

/* $8ED0: state $23, the view up ($FA 8 a frame to $50) for $3C frames,
 * then the main thread made again: the ending ($30 = $23). */
static int state_to_ending(Mm5Machine *m)
{
    if (O(MM5_O_VARA, 0u) != 0u && --O(MM5_O_VARA, 0u) != 0u) { return 0; }
    R(0xFA) = (uint8_t)(R(0xFA) - 8u);
    if (0x50u < R(0xFA)) { return 0; }
    R(0xFA) = 0x50u;
    if (--O(MM5_O_VARB, 0u) != 0u) { return 0; }
    return 1;
}

/* $89F3: state $15, into a teleporter (Wily 3): beamed ($13), the room
 * behind it ($6A: $8FBB screen, room, X, the height to land) started. */
static void state_teleport(Mm5Machine *m)
{
    uint8_t y;
    if (O(MM5_O_FRAME, 0u) != 0u) { return; }
    anim(m, 0x13u);
    O(MM5_O_YSFRAC, 0u) = 0u;
    O(MM5_O_YSPEED, 0u) = 8u;
    R(0x30) = 0x16u;
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xEFu);
    y = R(0x6A);
    R(0xF9) = RD(0x8FBBu + y);
    R(0x29) = RD(0x8FBCu + y);
    O(MM5_O_XLO, 0u) = RD(0x8FBDu + y);
    O(MM5_O_VARA, 0u) = RD(0x8FBEu + y);
    O(MM5_O_YLO, 0u) = 0u;
    mm5_stage_restart(m);
    O(MM5_O_TIMER, 0u) = 0u;
}

/* $8A39: state $16, beamed down to $0468; landed (frame 4), standing. */
static void state_beam_down(Mm5Machine *m)
{
    beam_speedup(m);
    mm5_move_down_alt(m, 0u);
    if (O(MM5_O_VARA, 0u) >= O(MM5_O_YLO, 0u)) { O(MM5_O_TIMER, 0u) = 0u; return; }
    O(MM5_O_YLO, 0u) = O(MM5_O_VARA, 0u);
    if (O(MM5_O_FRAME, 0u) != 4u) { return; }
    anim(m, 1u);
    R(0x30) = 0u;
    mm5_speed_y_reset(m, 0u);
}

/* $8A5E: state $17, back from a refight: his energy filled ($0468 units),
 * beamed up and to the teleporters' room ($8FE3 by the screen), there
 * down (frame 4: standing). */
static void state_teleport_back(Mm5Machine *m)
{
    if (O(MM5_O_ANIM, 0u) != 0x13u) {
        if (R(0xB0) != 0x9Cu) {
            if (R(0x9D) & 3u) { O(MM5_O_TIMER, 0u) = 0u; return; }
            mm5_sfx(m, 0x26u, 0u);
            ++R(0xB0);
            if (--O(MM5_O_VARA, 0u) != 0u) { O(MM5_O_TIMER, 0u) = 0u; return; }
        }
        anim(m, 0x13u);
        O(MM5_O_FRAME, 0u) = 4u;
        O(MM5_O_YSPEED, 0u) = 8u;
        O(MM5_O_YSFRAC, 0u) = 0u;
        R(0x33) = R(0x34) = 0u;
        mm5_sfx(m, 0x35u, 0u);
    }
    if (R(0xF9) == 3u) {
        if (O(MM5_O_FRAME, 0u) == 4u) { R(0x30) = 0u; }
        return;
    }
    if (O(MM5_O_FRAME, 0u) != 0u) { return; }
    beam_speedup(m);
    mm5_move_up_alt(m, 0u);
    if (O(MM5_O_YHI, 0u) == 0u) { O(MM5_O_TIMER, 0u) = 0u; return; }
    mm5_speed_y_reset(m, 0u);
    {
        uint8_t y = (uint8_t)((R(0xF9) & 7u) << 1);
        O(MM5_O_XLO, 0u) = RD(0x8FE3u + y);
        O(MM5_O_YLO, 0u) = RD(0x8FE4u + y);
    }
    O(MM5_O_YHI, 0u) = 0u;
    R(0xF9) = 3u;
    R(0x29) = 1u;
    mm5_stage_restart(m);
}

/* ---- the frame ---------------------------------------------------------------------- */

int mm5_player(Mm5Machine *m)
{
    if (R(0x30) >= 6u) {
        R(0x33) = 0u;
        R(0x34) = 0u;
    }
    if (R(0x54) != 0u) {                               /* $8038: frozen */
        O(MM5_O_TIMER, 0u) = 0u;
        if (--R(0x54) == 0u) { mm5_buster_palette(m); }
        return 0;
    }
    if (R(0x33) != 0u && --R(0x33) == 0u) {            /* the shooting pose over */
        O(MM5_O_ANIM, 0u) = (uint8_t)(O(MM5_O_ANIM, 0u) - R(0x34));
        R(0x34) = 0u;
    }
    R(0x37) = 0u;
    R(0x00) = RD(0x8045u + R(0x30));
    R(0x01) = RD(0x8069u + R(0x30));
    switch (R(0x30)) {
    case 0x00: state_ground(m); break;
    case 0x01: (void)air(m); break;
    case 0x02: state_slide(m); break;
    case 0x03: state_ladder(m); break;
    case 0x04: state_bike(m); break;
    case 0x05: break;                                  /* $845E: an RTS */
    case 0x09: state_drop(m); break;
    case 0x0A: state_dropped(m); break;
    case 0x0B: state_path(m); break;
    case 0x0C: break;                                  /* $8695: an RTS */
    case 0x0D: state_bike_on(m); break;
    case 0x0E: state_bike_off(m); break;
    case 0x06: state_hurt(m); break;
    case 0x07: return state_dead(m);
    case 0x08: state_beam(m); break;
    case 0x0F: state_weapon(m); break;
    case 0x10: return state_out(m);
    case 0x11: state_walk_in(m); break;
    case 0x12: state_watch(m); break;
    case 0x13: state_dropped_in(m); break;
    case 0x14: return state_after_dm4(m);
    case 0x15: state_teleport(m); break;
    case 0x16: state_beam_down(m); break;
    case 0x17: state_teleport_back(m); break;
    case 0x18: state_victory(m); break;
    case 0x1C: state_to_wily(m); break;
    case 0x1D: state_walk_out(m); break;
    case 0x1E: state_leap(m); break;
    case 0x1F: state_blasts(m); break;
    case 0x20: state_ceiling(m); break;
    case 0x21: state_rebuild(m); break;
    case 0x22: state_walk_end(m); break;
    case 0x23: return state_to_ending(m);
    case 0x19: state_boss_wait(m); break;
    default:
        mm5_fault(m, 0x1B0000u | ((uint32_t)R(0x01) << 8) | R(0x00));
        break;
    }
    return 0;
}
