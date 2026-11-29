/* mm6_player.c -- Mega Man in Mega Man 6, transcribed: bank $38 $802D-
 * $9250 (his states, the buster, the shots), bank $3B $8DE2-$8E7E (the
 * beam-in's object, the dust, the pieces), the fixed bank's $E005-$E0FD
 * (the beam-in) and $ED3E (his pieces), and thread 1's charge flash (bank
 * $3B $90E2).  See mm6_player.h. */
#include "core/mm6_player.h"

#include "core/mm6_boss.h"
#include "core/mm6_enemies.h"
#include "core/mm6_enemy_lib.h"
#include "core/mm6_game.h"
#include "core/mm6_objects.h"
#include "core/mm6_stage.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* A diversion (a JMP out of a routine into his states: a ladder, a death)
 * leaves the stack as deep as it was there, until his next yield resets
 * it: its depth. */
static uint8_t g_dsp;

/* ---- small routines ------------------------------------------------------------- */

/* $D9CD: the probe for slot $8F at ($00, $01). */
static void probe(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    mm6_probe(m, r);
}

/* $E4CB: slot $8F moved by $ED/$EE alone. */
static void move_whole(Mm6Machine *m, Mm6Regs *r)
{
    R(0xEB) = 0u;
    R(0xEC) = 0u;
    r->x = R(0x8F);
    mm6_move(m, r->x);
    r->a = R(0x04B4u + r->x);
}

/* $E4D1: slot $8F moved. */
static void move_slot(Mm6Machine *m, Mm6Regs *r)
{
    r->x = R(0x8F);
    mm6_move(m, r->x);
    r->a = R(0x04B4u + r->x);
}

/* $E0FD: his state A ($94), its animation by $98 (shooting) and $9B (the
 * adaptor): $E114 + $E111. */
static void set_state(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    uint8_t y;
    R(0x94) = a;
    a = (uint8_t)(a | R(0x98));
    y = R(0x9B);
    y = (uint8_t)(a + RD(0xE111u + y));
    y = RD(0xE114u + y);
    r->x = 0u;
    r->y = y;
    mm6_anim_set(m, 0u, y);                           /* JMP $E522 */
    r->a = 1u;
    r->y = 0u;
}

void mm6_player_state(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    set_state(m, a, r);
}

/* $388531: facing the way held ($99), the sprite's flip with it. */
static void face(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    r->a = R(0x99);
    if (r->a == 0u || r->a == R(0x03CE)) { return; }
    R(0x03CE) = r->a;
    y = r->a;
    r->y = y;
    r->a = (uint8_t)((R(0x03B7) & 0xBFu) | RD(0x8000u + y));
    R(0x03B7) = r->a;
}

/* $E005: the sprites, the bars, a frame; X kept. */
static void frame_show(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    m->sp = (uint8_t)(m->sp - 1u);                    /* TXA PHA */
    R(0x8C) = 0u;
    J(mm6_draw_sprites_from(m, r));
    J(mm6_hud(m, r));
    m->sp = (uint8_t)(m->sp + 1u);
    r->x = x;
    r->a = x;
    mm6_wait1(m);                                     /* JMP $C62B */
}

/* ---- the buster ($38856A, $862C) ------------------------------------------------ */

/* $388605: the shooting pose's animation ($96) for his state. */
static void shot_pose(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    R(0x00) = (uint8_t)(R(0x9B) << 2);
    y = (uint8_t)((R(0x00) << 1) | R(0x94));
    r->y = y;
    r->a = RD(0xE12Cu + y);
    R(0x96) = r->a;
}

/* $388615: the new shot (slot X) his way; the pose held 16 frames. */
static void shot_start(Mm6Machine *m, Mm6Regs *r)
{
    r->y = R(0x96);
    R(0x03CEu + r->x) = R(0x03CE);
    R(0x97) = 0x10u;
    R(0x98) = 0x18u;
    R(0x9E) = 0u;
    r->a = 0u;
    r->x = R(0x8F);
}

/* $3886B2: the pose's end. */
static void pose_timer(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    r->a = R(0x97);
    if (r->a == 0u) { return; }
    if (--R(0x97) != 0u) { r->a = R(0x97); return; }
    y = (uint8_t)((R(0x9B) << 3) | R(0x94));
    y = RD(0xE114u + y);
    r->y = y;
    J(mm6_anim_change(m, r->x, y));
    R(0x98) = 0u;
    r->a = 0u;
}

/* $38862C: the buster: B fires (a charged shot on its release), held it
 * charges ($9E; at $24 the flash, thread 1). */
static uint16_t buster(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y, a;
    if (R(0x42) & 0x40u) {
        R(0xA4) = 3u;
    } else if (R(0x40) & 0x40u) {
        /* $38868C: the Jet none; Power twice as fast, $A5 its bar */
        if (R(0x9B) == 1u) { r->a = 0x40u; goto charge; }
        if (R(0x9B) == 2u) {
            ++R(0x9E);
            R(0xA5) = (uint8_t)(R(0x9E) >> 2);
        }
        a = ++R(0x9E);
        if (a >= R(0x06AB)) {
            R(0x9E) = R(0x06AB);
            r->y = R(0x06AB);
        }
        r->a = a;
        goto charge;
    } else {
        R(0xA5) = 0xFFu;
        a = R(0x9E);
        r->a = a;
        if (a < 0x24u) { goto charge; }
        if (R(0x9B) == 2u) { R(0xA4) = 3u; }
    }
    /* $38864C */
    J(shot_pose(m, r));
    if (R(0x96) & 0x80u) { r->x = R(0x8F); return 0u; }
    y = R(0x00);
    a = R(0x9E);
    if (a >= R(0x06AB)) { ++y; }
    if (a >= 0x24u) { ++y; }
    y = RD(0x854Au + y);
    r->y = y;
    {                                                 /* $E510: a free slot of 3-0 */
        int x;
        m->sp = (uint8_t)(m->sp - 2u);
        for (x = 3; x >= 0; --x) {
            if (R(0x03A0u + (unsigned)x) == 0u) { break; }
        }
        if (x < 0) {                                  /* none: SEC, then LDX $8F */
            m->sp = (uint8_t)(m->sp + 2u);
            r->x = R(0x8F);
            return 0u;
        }
        r->x = (uint8_t)x;
        r->a = R(0x03A0u + (unsigned)x);
        mm6_far(m, 0xE51Cu, r);
        m->sp = (uint8_t)(m->sp + 2u);
    }
    J(shot_start(m, r));
    if (R(0x9B) == 2u) {                              /* Power: his punch ($E522, JMP $388417) */
        J(mm6_anim_set(m, r->x, r->y));
        r->a = 1u;
        r->y = 0u;
        g_dsp = m->sp;
        return 0x8417u;
    }
    J(mm6_anim_change(m, r->x, r->y));
    r->a = R(0x22);
    if (r->a != 0u) {                                 /* the charge's flash off */
        r->y = 1u;
        mm6_thread_kill(m, 1u);
        J(mm6_palette(m, R(0xAE), r->x, r->y));
        r->a = R(0xAE);
    }
    r->x = R(0x8F);
    return 0u;
charge:
    /* $3886A9 */
    if (r->a == 0x24u) {
        r->x = 2u;
        mm6_thread_create(m, 2u);                     /* thread 1: $3B90E2 */
        r->y = 1u;
        r->a = 0x3Bu;
    }
    J(pose_timer(m, r));
    return 0u;
}

/* $3885D9 (weapons 3, 5, 8: Plant Barrier's -- the weapon's screen after
 * Plant Man shows it): B, none of slots 1-4 in use: the weapon's object
 * ($80 + $0699) into slot 1, the pose; else the pose's end ($3886B2). */
static void barrier_fire(Mm6Machine *m, Mm6Regs *r)
{
    if (!(R(0x42) & 0x40u)) {
        r->x = R(0x8F);
        J(pose_timer(m, r));
        return;
    }
    J(shot_pose(m, r));
    if (R(0x96) & 0x80u) { r->x = R(0x8F); return; }
    if ((R(0x03A1) | R(0x03A2) | R(0x03A3) | R(0x03A4)) != 0u) { r->x = R(0x8F); return; }
    r->y = (uint8_t)(R(0x0699) + 0x80u);
    r->x = 1u;
    mm6_far(m, 0x85FBu, r);
    J(shot_start(m, r));
    r->y = R(0x96);
    J(mm6_anim_change(m, r->x, r->y));                /* JMP $E55D */
}

/* $3FE512: a free slot from X down to 0 made an object of type Y (far $41
 * at $E51C).  0: none (the carry set, X = $FF). */
static int free_slot(Mm6Machine *m, Mm6Regs *r)
{
    int x;
    m->sp = (uint8_t)(m->sp - 2u);
    for (x = (int8_t)r->x; x >= 0; --x) {
        if (R(0x03A0u + (unsigned)x) == 0u) { break; }
    }
    if (x < 0) {
        m->sp = (uint8_t)(m->sp + 2u);
        r->x = 0xFFu;
        return 0;
    }
    r->x = (uint8_t)x;
    r->a = 0u;
    mm6_far(m, 0xE51Cu, r);
    m->sp = (uint8_t)(m->sp + 2u);
    return 1;
}

/* $38859B: the new shot (slot X) takes the pads ($40 into its $05B1),
 * his pose ($388615, $E55D). */
static void shot_fired(Mm6Machine *m, Mm6Regs *r)
{
    R(0x05B1u + r->x) = R(0x40);
    J(shot_start(m, r));
    r->y = R(0x96);
    J(mm6_anim_change(m, r->x, r->y));
}

/* $38857A / $38857E (X = 2) / $388582 (X = 3): B, a free slot of X-0:
 * the weapon's object ($80 + $0699); else the pose's end. */
static void slot_fire(Mm6Machine *m, Mm6Regs *r)
{
    if (!(R(0x42) & 0x40u)) {
        r->x = R(0x8F);
        J(pose_timer(m, r));
        return;
    }
    J(shot_pose(m, r));
    if (R(0x96) & 0x80u) { r->x = R(0x8F); return; }
    r->a = (uint8_t)(R(0x0699) + 0x80u);
    r->y = r->a;
    if (!free_slot(m, r)) { r->x = R(0x8F); return; }
    J(shot_fired(m, r));
}

/* $3885AE (weapon 9: Beat's whistle): B -- Beat (type $0D) into slot 4
 * when it is free and he is had (sound $2E); else a buster shot (type 9,
 * slots 3-0). */
static void beat_fire(Mm6Machine *m, Mm6Regs *r)
{
    if (!(R(0x42) & 0x40u)) {
        r->x = R(0x8F);
        J(pose_timer(m, r));
        return;
    }
    J(shot_pose(m, r));
    if (R(0x96) & 0x80u) { r->x = R(0x8F); return; }
    if (R(0x03A4) == 0u && !(R(0x0691) & 0x80u)) {
        R(0xDC) = 0x2Eu;
        r->y = 0x0Du;
        r->x = 4u;
        mm6_far(m, 0x85CBu, r);
        return;
    }
    r->y = 9u;
    r->x = 3u;
    if (!free_slot(m, r)) { r->x = R(0x8F); return; }
    J(shot_fired(m, r));
}

/* $38856A: the weapon ($0699) by $8556/$8560.  Returns the pc it diverts
 * to (Power's punch: $388417), else 0. */
static uint16_t weapon(Mm6Machine *m, Mm6Regs *r)
{
    uint16_t h;
    r->y = R(0x0699);
    R(0x08) = RD(0x8556u + r->y);
    R(0x09) = RD(0x8560u + r->y);
    h = (uint16_t)(R(0x08) | (R(0x09) << 8));
    switch (h) {                                      /* JMP ($0008) */
    case 0x862C: return buster(m, r);
    case 0x85D9: barrier_fire(m, r); return 0u;
    case 0x857A:
    case 0x857E: r->x = 2u; slot_fire(m, r); return 0u;
    case 0x8582: r->x = 3u; slot_fire(m, r); return 0u;
    case 0x85AE: beat_fire(m, r); return 0u;
    default: mm6_fault(m, 0x380000u | h); return 0u;
    }
}

/* ---- movement ($3886CE-$38887D) ---------------------------------------------------- */

/* $3888EA (R5: Flame's oil): the splash -- sound $50, $067C = $064B, the
 * marker $44 in slot 6 at his X, his Y + $0D to the tile's row + 6. */
static void splash(Mm6Machine *m, Mm6Regs *r)
{
    R(0xDC) = 0x50u;
    R(0x067C) = R(0x064B);
    r->y = 0x44u;
    r->x = 6u;
    mm6_far(m, 0x88F8u, r);
    R(0x04CB + 6u) = (uint8_t)(((R(0x04CB) + 0x0Du) & 0xF0u) | 6u);
    R(0x0486 + 6u) = R(0x0486);
    r->x = 6u;
    r->a = R(0x0486);
}

/* $3889BA (R5, Centaur's): the splash ($72) in slot 6 at his X, his Y +
 * $01 to the tile's row + 2. */
static void water_splash(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s = (unsigned)R(0x04CB) + R(0x01);
    r->x = 6u;
    R(0x04CB + 6u) = (uint8_t)((s & 0xF0u) + 2u + (s >> 8));
    R(0x0486 + 6u) = R(0x0486);
    R(0x046F + 6u) = R(0x046F);
    r->a = R(0x046F);
    r->y = 0x72u;
    mm6_far(m, 0x89D7u, r);
}

/* $38887E: the class A under his feet or head ($888C). Returns the pc it
 * diverts to (0: none). */
static uint16_t floor_class(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    uint16_t h = (uint16_t)(RD(0x888Cu + a) | (RD(0x88ACu + a) << 8));
    R(0x0C) = (uint8_t)h;
    R(0x0D) = (uint8_t)(h >> 8);
    r->y = a;
    switch (h) {
    case 0x8979:                                      /* nothing (from ice: $899C's) */
        R(0x01) = 0u;
        r->a = R(0x067C);
        if (r->a == 8u) {                             /* (R5, Centaur's) out of the water */
            R(0x067C) = R(0x064B);
            R(0x11) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            J(probe(m, r));
            r->a = R(0x11);
            if (r->a == 8u) { water_splash(m, r); }
        }
        return 0u;
    case 0x899C:                                      /* (R5, Centaur's) the water: in it, a splash; */
        r->a = R(0x067C);                             /* under, the bubbles ($40 in slot 6) */
        if (r->a == 0u) {
            R(0x067C) = R(0x064B);
            R(0x11) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            J(probe(m, r));
            r->a = R(0x11);
            if (r->a == 0u) {
                R(0x01) = 0x10u;
                water_splash(m, r);
                return 0u;
            }
        }
        r->a = R(0x03A6);
        if (r->a != 0u) { return 0u; }
        r->x = 6u;
        r->y = 0x40u;
        mm6_far(m, 0x89E5u, r);
        return 0u;
    case 0x8978:
    case 0x8A95:
        return 0u;
    case 0x88CC:                                      /* behind: the sprite under the scenery */
        if (R(0x067C) == 9u) { J(splash(m, r)); }
        R(0x03B7) |= 0x20u;
        r->a = R(0x03B7);
        return 0u;
    case 0x88DF:
        r->a = R(0x067C);
        if (r->a == 6u) { J(splash(m, r)); }
        return 0u;
    case 0x89EA:
        r->a = R(0x05C8);
        if (r->a & 0x80u) { return 0u; }
        r->a = R(0x04CB);
        if (r->a >= 0x47u) { return 0u; }
        R(0x064B) = 0u;
        r->a = 0u;
        return 0u;
    case 0x89FC:                                      /* (R6) a block that falls away: stood on, it is marked */
        if (!(R(0x05C8) & 0x80u)) {                   /* broken ($DB94), drawn so ($D92E), and a weight ($8B) */
            unsigned c;                               /* made where it was (Mr. X 2's) */
            int k;
            R(0x80) = R(0x13);
            R(0x4F) = R(0x046F);
            r->a = R(0x00);
            if (r->a & 0x80u) { --R(0x4F); }
            c = (unsigned)r->a + R(0x0486);
            R(0x4D) = (uint8_t)(c & 0xF0u);
            R(0x4F) = (uint8_t)(R(0x4F) + (c >> 8));
            R(0x4E) = (uint8_t)((R(0x04CB) + R(0x01)) & 0xF0u);
            J(mm6_nt_addr(m));
            r->y = (uint8_t)(R(0x80) & 7u);           /* $DB94 */
            R(0x00) = RD(0xDFB1u + r->y);
            r->y = (uint8_t)(R(0x80) >> 3);
            R(0x0340u + r->y) = (uint8_t)(R(0x0340u + r->y) | R(0x00));
            J(mm6_door_block(m));
            r->y = 0x8Bu;
            J(k = mm6_l_new(m, r));                   /* $E5AB (the carry: none) */
            if (!k) {
                R(0x0486u + r->x) = (uint8_t)(R(0x4D) + 8u);
                R(0x046Fu + r->x) = R(0x4F);
                r->a = (uint8_t)(R(0x4E) + 7u);
                R(0x04CBu + r->x) = r->a;
            }
        }
        goto solid;
    case 0x8A90:                                      /* a ladder's top: a floor going down */
        r->a = R(0xEE);
        if (r->a & 0x80u) { return 0u; }
        goto solid;
    case 0x8A89:                                      /* spikes */
        r->a = R(0xA2);
        if (r->a != 0u) { goto solid; }
        g_dsp = m->sp;
        return 0x8E62u;
    case 0x8A50:                                      /* conveyors */
    case 0x8A5D:
        R(0x069A) = 0x80u;
        R(0x069B) = h == 0x8A50u ? 0xFFu : 0u;
        goto solid;
    case 0x8A6A:
        R(0x03B7) |= 0x20u;
        goto solid;
    case 0x8910:                                      /* (R5, Knight's: $8910/$8921, as $892F with $AE/$AF in slot 6) */
        R(0x05C8) = 4u;
        R(0x05B1) = 1u;
        r->a = 0xF0u;
        r->y = 0xAEu;
        goto spring;
    case 0x8921:
        R(0x05B1) = 1u;
        R(0x05C8) = 0xF7u;
        r->y = 0xAFu;
        R(0x9D) = 0u;
        r->a = 0x10u;
        goto spring;
    case 0x892F:                                      /* a springy leaf: bounced up ($57 its sway in slot 6) */
        R(0xDC) = 0x54u;
        r->y = 0x57u;
        R(0x05B1) = 1u;
        R(0x05C8) = 0xFBu;
        if (R(0x40) & 0x80u) {
            R(0x05B1) = 0x0Cu;
            R(0x05C8) = 0xF8u;
        }
        R(0x9D) = 0u;
        r->a = 0x10u;
    spring:
        r->x = 6u;
        R(0x04CB + 6u) = (uint8_t)((R(0x04CB) + r->a) & 0xF0u);
        R(0x0486 + 6u) = (uint8_t)((R(0x0486) + R(0x00)) & 0xF0u);
        R(0x046F + 6u) = R(0x046F);
        r->a = R(0x046F);
        mm6_far(m, 0x8971u, r);
        J(mm6_snap_up(m));                            /* $8A7F */
        r->x = R(0x8F);
        ++R(0xAD);
        J(move_whole(m, r));
        return 0u;
    case 0x8A72:
    solid:
        r->a = 0u;
        r->y = R(0x05C8);
        if (!(r->y & 0x80u)) { R(0x05B1) = 0u; }
        R(0x05C8) = 0u;
        J(mm6_snap_up(m));
        r->x = R(0x8F);
        ++R(0xAD);
        J(move_whole(m, r));
        return 0u;
    default:
        mm6_fault(m, 0x380000u | h);
        return 0u;
    }
}

/* $388A96: the class A beside him ($8AA4). */
static uint16_t side_class(Mm6Machine *m, uint8_t a, Mm6Regs *r)
{
    uint16_t h = (uint16_t)(RD(0x8AA4u + a) | (RD(0x8AC4u + a) << 8));
    R(0x0C) = (uint8_t)h;
    R(0x0D) = (uint8_t)(h >> 8);
    r->y = a;
    switch (h) {
    case 0x8AE4:
        return 0u;
    case 0x8B06:
        R(0x03B7) |= 0x20u;
        r->a = R(0x03B7);
        return 0u;
    case 0x8AFF:                                      /* spikes */
        r->a = R(0xA2);
        if (r->a != 0u) { goto wall; }
        g_dsp = m->sp;
        return 0x8E62u;
    case 0x8AE5:
        R(0x03B7) |= 0x20u;
        goto wall;
    case 0x8AED:
    wall:
        R(0xA0) = 0u;
        R(0xA1) = 0u;
        R(0x12) = R(0x11);
        J(mm6_snap_left(m));
        r->x = R(0x8F);
        J(move_whole(m, r));
        return 0u;
    default:
        mm6_fault(m, 0x380000u | h);
        return 0u;
    }
}

/* A probe at offsets $9119,y / $912D,y (or the Y from another row). */
static void probe_at(Mm6Machine *m, uint8_t ix, uint8_t iy, Mm6Regs *r)
{
    R(0x00) = RD(0x9119u + ix);
    R(0x01) = RD(0x912Du + iy);
    J(probe(m, r));
}

/* $3886FB: moved by $ED.$EB (and the conveyor's $069B.$069A) and
 * $EE.$EC, then the terrain: his feet or head ($07), his side ($05, and
 * one more while moving), the other corners ($06); stuck in a wall (a
 * death, $F3 & 7 = 0); a ladder to take (Up/Down: $38834E).  Returns
 * the pc it diverts to (0: none). */
static uint16_t move_terrain(Mm6Machine *m, Mm6Regs *r)
{
    unsigned s;
    uint8_t a, y;
    uint16_t d;
    s = (unsigned)R(0x069A) + R(0xEB);
    R(0xEB) = (uint8_t)s;
    R(0xED) = (uint8_t)(R(0xED) + R(0x069B) + (s >> 8));
    R(0x96) = (uint8_t)(R(0xED) | R(0xEB));
    R(0x069B) = 0u;
    R(0x069A) = 0u;
    R(0xAD) = 0u;
    a = (R(0xED) & 0x80u) ? 2u : 0u;
    R(0x05) = (uint8_t)(a | R(0xA3));
    R(0x07) = 0x12u;
    a = 4u;
    if (R(0xEE) & 0x80u) {
        a = 6u;
        ++R(0x07);
    }
    R(0x06) = (uint8_t)(a | R(0xA3));
    J(move_slot(m, r));
    R(0x03B7) &= 0xDFu;
    R(0x11) = 0u;
    R(0x12) = 0u;
    y = R(0x07);
    J(probe_at(m, y, y, r));
    R(0x067C) = R(0x064B);
    R(0x064B) = R(0x11);
    if (R(0x11) != 0u) { R(0xA7) = R(0x11); }
    J(d = floor_class(m, R(0x11), r));
    if (d) { return d; }
    R(0x11) = 0u;
    R(0x00) = RD(0x9119u + R(0x05));
    R(0x01) = RD(0x912Fu + R(0x07));
    J(probe(m, r));
    if (R(0x11) != 0u) {
        J(d = side_class(m, R(0x11), r));
        if (d) { return d; }
        a = R(0x11);
        R(0x11) = 0u;
        r->y = 0u;
        if (a & 1u) { goto after; }
    }
    /* $38878C */
    if (R(0x96) != 0u) {
        y = R(0x05);
        ++R(0x05);
        J(probe_at(m, y, y, r));
        if (R(0x11) != 0u) {
            J(d = side_class(m, R(0x11), r));
            if (d) { return d; }
            a = R(0x11);
            R(0x11) = 0u;
            r->y = 0u;
            if (a & 1u) { goto after; }
        }
    }
    /* $3887B2 */
    y = R(0x06);
    ++R(0x06);
    J(probe_at(m, y, y, r));
    if (R(0x11) != 0u) {
        J(d = floor_class(m, R(0x11), r));
        if (d) { return d; }
        R(0x11) = 0u;
    }
    y = R(0x06);
    J(probe_at(m, y, y, r));
    if (R(0x11) != 0u) {
        J(d = floor_class(m, R(0x11), r));
        if (d) { return d; }
        R(0x11) = 0u;
    }
    y = R(0x05);
    J(probe_at(m, y, y, r));
    if (R(0x11) != 0u) {
        J(d = side_class(m, R(0x11), r));
        if (d) { return d; }
    }
after:
    /* $3887FE */
    if (R(0xAD) != 0u) { ++R(0x04CB); }
    if ((R(0xF3) & 7u) == 0u && R(0xA2) == 0u) {      /* inside a wall? */
        R(0x00) = 0u;
        a = 0xFCu;
        if (R(0xF3) & 8u) {
            a = 0xFBu;
            if (R(0x94) == 3u) { a = 0xFCu; }
        }
        R(0x01) = a;
        R(0x11) = 0u;
        J(probe(m, r));
        if (R(0x11) != 3u && (R(0x11) & 1u)) { g_dsp = m->sp; return 0x8E62u; }
    }
    /* $388839: a ladder */
    a = (uint8_t)(R(0x40) & 0x0Cu);
    r->a = a;
    if (a == 0u) { return 0u; }
    y = (a & 8u) ? 0x11u : 0x10u;
    R(0x11) = 0u;
    J(probe_at(m, y, y, r));
    r->x = R(0x8F);
    a = R(0x11);
    r->a = a;
    if (a != 4u) {
        if (a != 3u) { return 0u; }
        R(0x04CB) = (uint8_t)(R(0x04CB) + 8u);
    }
    R(0x05B1) = 0u;
    R(0x05C8) = 0u;
    J(mm6_snap_right(m));
    J(move_whole(m, r));
    g_dsp = m->sp;
    return 0x834Eu;
}

/* $3886CE (the weapon first, unless $9E < 0) / $3886D5: gravity ($40 a
 * frame, $18 in water, 7 at most), then $3886FB. */
static uint16_t physics(Mm6Machine *m, int weapon_first, int gravity, Mm6Regs *r)
{
    unsigned s;
    uint8_t a;
    if (weapon_first && !(R(0x9E) & 0x80u)) {
        uint16_t d;
        J(d = weapon(m, r));
        if (m->faults || d) { return d; }
    }
    if (gravity) {
        a = R(0x064B) == 8u ? 0x18u : 0x40u;
        s = (unsigned)a + R(0x05B1);
        R(0x05B1) = (uint8_t)s;
        R(0xEC) = (uint8_t)s;
        a = (uint8_t)(R(0x05C8) + (s >> 8));
        if (!(a & 0x80u) && a >= 8u) { a = 7u; }
        R(0x05C8) = a;
        R(0xEE) = a;
    }
    return move_terrain(m, r);
}

/* $388BD5 (from $388B0F, $388BA0): the walking speed by $99 (none, right,
 * left), then $3886CE. */
static uint16_t walk(Mm6Machine *m, int check_ground, Mm6Regs *r)
{
    uint8_t y;
    if (check_ground) {
        /* $388B0F */
        if (R(0xA7) == 0x15u || R(0xA7) == 5u) {
            /* $388B19: on ice -- the momentum $A1.$A0 eased towards the pad's
             * way ($8C02/$8C05 by its sign, $8BFC/$8BFF by $99); its sign
             * turned: stopped.  Moving with it (or none): $388B5E.  (R5:
             * the Blizzard stage agent's) */
            if ((R(0xA1) | R(0xA0)) != 0u) {
                unsigned s;
                y = 1u;
                if (R(0xA1) & 0x80u) { ++y; }
                if ((uint8_t)(y ^ R(0x99)) != 0u) {
                    s = (unsigned)RD(0x8C02u + y) + R(0xA0);
                    R(0xA0) = (uint8_t)s;
                    R(0x00) = R(0xA1);
                    R(0xA1) = (uint8_t)(R(0xA1) + RD(0x8C05u + y) + (s >> 8));
                    y = R(0x99);
                    s = (unsigned)RD(0x8BFCu + y) + R(0xA0);
                    R(0xA0) = (uint8_t)s;
                    R(0xEB) = (uint8_t)s;
                    R(0xA1) = (uint8_t)(R(0xA1) + RD(0x8BFFu + y) + (s >> 8));
                    R(0xED) = R(0xA1);
                    if ((R(0xA1) ^ R(0x00)) & 0x80u) {
                        R(0xA0) = 0u;
                        R(0xA1) = 0u;
                    }
                    r->y = y;
                    r->a = R(0xA1);
                    return physics(m, 1, 1, r);
                }
            }
            /* $388B5E */
            y = R(0x99);
            r->y = y;
            if (R(0xA7) == 0x15u) {
                R(0xA1) = R(0xED) = RD(0x8BF0u + y);
                R(0xA0) = R(0xEB) = RD(0x8BF3u + y);
            } else {
                R(0xA1) = R(0xED) = RD(0x8BEAu + y);
                R(0xA0) = R(0xEB) = RD(0x8BEDu + y);
            }
            r->a = R(0xA0);
            return physics(m, 1, 1, r);
        }
        if (R(0x064B) == 9u) {                        /* $388B91 (R5: Flame's oil): the slow walk */
            y = R(0x99);
            r->y = y;
            R(0xED) = RD(0x8BF6u + y);
            R(0xEB) = RD(0x8BF9u + y);
            r->a = R(0xEB);
            return physics(m, 1, 1, r);
        }
    }
    /* $388BA0 */
    if (R(0xA7) == 0x0Cu || R(0xA7) == 0x0Au) {
        if (R(0x064B) == 0x0Cu || R(0x064B) == 0x0Au) {
            /* $388BB8 (R5, Wind Man's fans): blown up -- $05C8.$05B1 up
             * by $FF.$B0 (the low nibble 1), $FC at the most */
            unsigned s = 0xB0u + R(0x05B1), t;
            R(0x05B1) = (uint8_t)((s & 0xF0u) | 1u);
            t = 0xFFu + R(0x05C8) + (s >> 8);
            if (((uint8_t)t & 0x80u) && (uint8_t)t < 0xFCu) { t = 0xFCu; }
            R(0x05C8) = (uint8_t)t;
        }
    }
    R(0xA1) = 0u;
    R(0xA0) = 0u;
    y = R(0x99);
    r->y = y;
    R(0xED) = RD(0x8BEAu + y);
    R(0xEB) = RD(0x8BEDu + y);
    return physics(m, 1, 1, r);
}

/* $388C09: the camera after him: $6D = his move (8 at most); scrolled
 * when he moves away from the middle ($80). */
static void follow(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t a, x;
    unsigned s;
    R(0x00) = 1u;
    s = (unsigned)R(0x0486) - R(0x9F);
    a = (uint8_t)s;
    if (a & 0x80u) {                                  /* EOR #$FF, ADC #1 (the SBC's carry in) */
        a = (uint8_t)((a ^ 0xFFu) + 1u + (s <= 0xFFu ? 1u : 0u));
        ++R(0x00);
    }
    if (a >= 9u) { a = 8u; }
    R(0x6D) = a;
    R(0x9F) = R(0x0486);
    a = (uint8_t)(R(0x0486) - R(0x56));
    x = 1u;
    r->x = x;
    if (a == 0x80u) { r->a = 0u; return; }
    if (a < 0x80u) { x = 2u; }
    r->x = x;
    mm6_camera_move(m, (uint8_t)(x & R(0x00)), r);    /* JMP $DBAD */
}

/* ---- his hits ($388EB9) ----------------------------------------------------------- */

/* $388F72: hurt by the damage in $04's low nibble (not while blinking or
 * already hurt this frame); the enemy's $056C marked $30. */
static void hurt_by(Mm6Machine *m, Mm6Regs *r)
{
    if (R(0xA2) != 0u || R(0x96) != 0u) { return; }
    R(0x04) &= 0x0Fu;
    R(0x03E5) = (uint8_t)(R(0x03E5) - R(0x04));
    ++R(0x96);
    if (R(0x056Cu + r->y) == 0u) { R(0x056Cu + r->y) = 0x30u; }
}

/* $388F96: a solid object: pushed out along the smaller overlap. */
static void pushed(Mm6Machine *m, Mm6Regs *r)
{
    r->x = 0u;
    if (R(0xEB) >= R(0xEC)) {
        R(0xED) = 0u;
        if (!(R(0x05C8) & 0x80u)) { R(0x05B1) = 0u; }
        R(0x05C8) = 0u;
        R(0x056Cu + r->y) = 0x20u;
        ++R(0x04CB);
    } else {
        R(0x056Cu + r->y) = 0x40u;
        R(0xEE) = 0u;
    }
    R(0xEB) = 0u;                                     /* $E4CB */
    R(0xEC) = 0u;
    r->x = R(0x8F);
    mm6_move(m, r->x);
    r->a = R(0x04B4u + r->x);
}

/* $388EB9: the objects he meets ($ECC9 from his feet + $059A), each by
 * its class ($8F46/$8F56 by $0583's high nibble, X = the class). */
static void mega_hits(Mm6Machine *m, Mm6Regs *r)
{
    int c;
    R(0x96) = 0u;
    R(0x02) = (uint8_t)(R(0x04CBu + r->x) + R(0x059A));
    J(c = mm6_touch(m, r, 0));
    while (c) {
        uint16_t h;
        R(0x04) = r->a;
        r->x = (uint8_t)(r->a >> 4);
        R(0x08) = RD(0x8F46u + r->x);
        R(0x09) = RD(0x8F56u + r->x);
        h = (uint16_t)(R(0x08) | (R(0x09) << 8));
        switch (h) {
        case 0x8F71: break;
        case 0x8F72: J(hurt_by(m, r)); break;
        case 0x8F96: J(pushed(m, r)); break;
        case 0x8F6C: R(0x056Cu + r->y) = 0x20u; break;
        case 0x8F66: J(hurt_by(m, r)); J(pushed(m, r)); break;
        default: mm6_fault(m, 0x380000u | h); return;
        }
        J(c = mm6_touch(m, r, 1));
    }
}

/* ---- the yield ($388E95) ----------------------------------------------------------- */

/* JSR $388E95: the pause ($38924D), the blink of his invincibility ($A2),
 * the hits ($ECC9: none without enemies), his energy (dead: $388E62), a
 * hit ($96: $3884B0), the camera, above the top (hidden) or below the
 * bottom (the pit: 60 frames, $388F03), kept on the screen ($A8-$F4),
 * then $E468.  Returns 0 when it yields (*next the resume point), else
 * the pc it diverts to.  hits: 1 from $388EB9 (no pause, no blink); 2
 * from $388E98 (no pause: Centaur Man's time held, his code's resume
 * point set there each frame, R5). */
static uint16_t wrap_at(Mm6Machine *m, Mm6Regs *r, uint16_t resume, uint16_t *next, int hits)
{
    uint8_t a, y, s0 = m->sp;
    m->sp = (uint8_t)(s0 - (hits == 2 ? 0u : 2u));  /* JSR $388E95 (hits 2: $388E98 as his code, R5) */
    if (hits != 1) {
        if (hits == 0 && (R(0x42) & 0x10u)) {         /* Start: the weapon menu ($38924D) */
            J(mm6_menu(m, r));
            if (m->faults) { return 0u; }
        }
        R(0x03B7) &= 0xFEu;
        r->x = 0u;
        if (R(0xA2) != 0u) {                          /* invincible: blinking */
            --R(0xA2);
            R(0x00) = (uint8_t)((R(0xA2) >> 1) & 1u);
            R(0x03B7) = (uint8_t)((R(0x03B7) & 0xFEu) | R(0x00));
        }
    }
    /* $388EB9 */
    J(mega_hits(m, r));
    if (m->faults) { return 0u; }
    g_dsp = m->sp;
    if (R(0x03E5) & 0x80u) { return 0x8E62u; }
    if (R(0x96) != 0u) { return 0x84B0u; }
    J(follow(m, r));
    if (R(0x04B4) != 0u) {                            /* above the top: hidden */
        R(0x04CB) = 0u;
        R(0x04B4) = 0u;
        R(0x03B7) |= 1u;
    } else if (R(0x04CB) >= 0xF0u) {                  /* below the bottom: the pit */
        R(0x03B7) = 1u;
        R(0xDC) = 0x26u;
        R(0x95) = 0x3Cu;
        m->sp = s0;
        *next = 0x8F13u;
        return 0u;
    }
    /* $388F2A: kept on the screen */
    a = (uint8_t)(R(0x0486) - R(0x56));
    y = a;
    if (y < R(0xA8)) { a = R(0xA8); }
    if (y >= 0xF4u) { a = 0xF4u; }
    R(0x0486) = (uint8_t)(a + R(0x56));
    m->sp = s0;
    *next = resume;
    return 0u;
}

static uint16_t wrap(Mm6Machine *m, Mm6Regs *r, uint16_t resume, uint16_t *next)
{
    return wrap_at(m, r, resume, next, 0);
}

/* ---- his death ($388E62, $FED3E) ------------------------------------------------- */

/* $FED69: 8 pieces (type 8) into free slots from X down, their speed $05,
 * their angles 14..0.  Carry: none left. */
static int pieces(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x;
    R(0x04) = 7u;
    do {
        if (R(0x03A0u + x) == 0u) {
            r->x = x;
            r->y = 8u;
            mm6_far(m, 0xED74u, r);
            R(0x05DFu + x) = R(0xF3);
            R(0x05C8u + x) = R(0x05);
            R(0x03CEu + x) = (uint8_t)(R(0x04) << 1);
            R(0x0486u + x) = R(0x06);
            R(0x04CBu + x) = R(0x07);
            R(0x04B4u + x) = 0u;
            R(0x046Fu + x) = R(0x046F);
            r->a = R(0x046F);
            if ((int8_t)--R(0x04) < 0) { r->x = x; return 0; }
        }
    } while (--x != 0u);
    r->x = x;
    return 1;
}

void mm6_pieces(Mm6Machine *m, Mm6Regs *r)          /* $FED3E */
{
    int full;
    mm6_ga_beaten(m, r->x);                           /* the Boss Gauntlet's win flow, at $3FED3E (off: nothing) */
    R(0xDC) = 0xF0u;
    J(mm6_wait1(m));
    R(0xDC) = 0x26u;
    J(mm6_wait1(m));
    R(0x06) = R(0x0486u + r->x);
    R(0x07) = R(0x04CBu + r->x);
    R(0x05) = 5u;
    r->x = 0x15u;
    J(full = pieces(m, r));
    if (full) { return; }
    R(0x05) = 9u;
    J(pieces(m, r));
}

/* ---- the beam out ($3EDFB9) ------------------------------------------------------- */

/* $3EDFB9: his teleport's CHR, the flash (8 frames of the pose, $E024),
 * the beam rising until off the top, hidden. */
void mm6_beam_out(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t k;
    J(mm6_chr(m, 0x2Au, r->x));
    J(mm6_wait1(m));
    R(0xDC) = 0x3Au;
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $E024 */
    R(0x03B7) &= 0xFEu;
    r->x = 0u;
    J(mm6_anim_set(m, 0u, 6u));
    for (k = 8u; k != 0u; --k) {
        r->x = k;
        J(frame_show(m, r));
    }
    m->sp = (uint8_t)(m->sp + 2u);
    r->x = 0u;
    J(mm6_anim_set(m, 0u, 0x66u));
    R(0x060D) = 0u;
    R(0x0624) = 0xFEu;
    do {
        J(frame_show(m, r));
        R(0xEB) = 0u;
        R(0xED) = 0u;
        r->x = 0u;
        r->y = 2u;
        J(mm6_l_decel_y(m, r));
        mm6_move(m, 0u);
    } while (R(0x04CB) >= 8u);
    R(0x03B7) |= 1u;
    J(frame_show(m, r));
    R(0x03B7) &= 0xFEu;
    R(0x05B1) = 0u;
    R(0x05C8) = 0u;
}

/* ---- the Jet ($388254) ------------------------------------------------------------- */

/* $388254: the Jet's move -- none left (not the Jet, or the fuel out: $9C
 * a unit every 4 frames, $9D) diverts to $3880EA; else his way held
 * ($800F/$8012), the weapon, $3886FB. */
static uint16_t jet_move(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t y;
    uint16_t d;
    if (R(0x9B) != 1u) { g_dsp = m->sp; return 0x80EAu; }
    if (--R(0x9D) == 0u) {
        R(0x9D) = 4u;
        if (--R(0x9C) & 0x80u) {
            R(0x05C8) = 0u;
            R(0xDC) = 0x3Fu;
            g_dsp = m->sp;
            return 0x80EAu;
        }
    }
    J(face(m, r));
    y = R(0x99);
    r->y = y;
    R(0xED) = RD(0x800Fu + y);
    R(0xEB) = RD(0x8012u + y);
    J(d = weapon(m, r));
    if (m->faults || d) { return d; }
    return move_terrain(m, r);                        /* JMP $3886FB */
}

/* ---- Mega Man (type 4: bank $38 $802D) --------------------------------------------- */

#define WRAP(resume) do { uint16_t d_ = wrap(m, &r, (resume), next); \
    if (m->faults) { return MM6_OBJ_DELETE; }                          \
    if (d_ == 0u) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; } \
    m->sp = g_dsp; pc = d_; goto again; } while (0)
#define DIVERT(call) do { uint16_t d_; J(d_ = (call)); \
    if (m->faults) { return MM6_OBJ_DELETE; } if (d_ != 0u) { m->sp = g_dsp; pc = d_; goto again; } } while (0)

static int mega_man(Mm6Machine *m, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.a = 0u;
    r.x = 0u;
    r.y = 0u;
again:
    if (m->faults) { return MM6_OBJ_DELETE; }
    switch (pc) {
    case 0x802D:
        R(0x03CE) = 1u;
        R(0x03B7) = 0x40u;
        R(0xA8) = 0x10u;
        R(0x9E) = 0u;
        R(0x9D) = 0u;
        R(0xA2) = 0u;
        R(0xA1) = 0u;
        R(0xA0) = 0u;
        /* fall through */
    case 0x8047:                                      /* standing */
        R(0x059A) = 0u;
        J(set_state(m, 0u, &r));
        /* fall through */
    case 0x804F:
        DIVERT(walk(m, 1, &r));
        WRAP(0x8055);
    case 0x8055:
        if (R(0x05C8) != 0u) { pc = (R(0x05C8) & 0x80u) ? 0x80EFu : 0x80EAu; goto again; }
        if (R(0x9A) != 0u) { pc = 0x80C3u; goto again; }
        if (R(0x99) == 0u) { pc = 0x804Fu; goto again; }
        if (R(0xA7) == 5u) { pc = 0x8096u; goto again; }
        J(face(m, &r));
        J(set_state(m, 1u, &r));
        DIVERT(walk(m, 1, &r));
        R(0x95) = 6u;
        WRAP(0x808A);
    case 0x8084:
        DIVERT(weapon(m, &r));
        WRAP(0x808A);
    case 0x808A:
        if (R(0x9A) != 0u) { pc = 0x80C3u; goto again; }
        if (--R(0x95) != 0u) { pc = 0x8084u; goto again; }
        if (R(0x99) == 0u) { pc = 0x8047u; goto again; }
        /* fall through */
    case 0x8096:                                      /* walking */
        R(0xA3) = 0u;
        R(0x059A) = 0u;
        J(face(m, &r));
        J(set_state(m, 2u, &r));
        /* fall through */
    case 0x80A5:
        if (R(0x9A) != 0u) { pc = 0x80C3u; goto again; }
        DIVERT(walk(m, 1, &r));
        WRAP(0x80AF);
    case 0x80AF:
        if (R(0x05C8) != 0u) { pc = 0x80EAu; goto again; }
        if (R(0x99) == 0u) { pc = 0x8047u; goto again; }
        if (R(0x99) != R(0x03CE)) { pc = 0x8096u; goto again; }
        pc = 0x80A5u;
        goto again;
    case 0x80C3:                                      /* A: a jump, or Down + A: the slide */
        if (R(0x9B) == 0u && (R(0x03CE) ^ 3u) != 0u && (R(0x40) & 4u)) { pc = 0x828Au; goto again; }
        R(0x05C8) = R(0x064B) == 9u ? 0xFBu : 0xFAu;
        /* fall through */
    case 0x80EA:
        R(0x05B1) = 0xCCu;
        /* fall through */
    case 0x80EF:                                      /* in the air */
        R(0x059A) = 0u;
        J(set_state(m, 7u, &r));
        /* fall through */
    case 0x80F9:
        if (R(0xA7) == 0x15u) {
            DIVERT(walk(m, 1, &r));
        } else {
            DIVERT(walk(m, 0, &r));
        }
        WRAP(0x810B);
    case 0x810B:
        if (R(0x9B) == 1u && !(R(0x05C8) & 0x80u) && !(R(0x9C) & 0x80u) && (R(0x40) & 0x80u)) {
            pc = 0x8180u;                             /* the Jet: A held on the way down */
            goto again;
        }
        if (!(R(0x40) & 0x80u) && (R(0x05C8) & 0x80u)) {
            uint8_t a = R(0x05C8);
            if (R(0x064B) == 8u || a >= 0xFBu) {
                if ((R(0x05B1) & 0x0Cu) == 0x0Cu) { R(0x05C8) = 0u; }
            }
        }
        J(face(m, &r));
        if (R(0x05B1) != 0u) { pc = 0x80F9u; goto again; }
        R(0x9D) = 0u;
        R(0xDC) = 0x24u;                              /* landed */
        if (R(0x9B) == 0u) { pc = 0x8096u; goto again; }
        r.y = RD(0x802Au + R(0x9B));                  /* an adaptor's landing: 8 frames */
        J(mm6_anim_set(m, r.x, r.y));
        r.a = 1u;
        r.y = 0u;
        R(0x98) = 0u;
        R(0x95) = 8u;
        /* fall through */
    case 0x8166:
        if (R(0x40) != 0u) { pc = (R(0x42) & 0x80u) ? 0x80C3u : 0x8096u; goto again; }
        WRAP(0x816D);
    case 0x816D:
        if (--R(0x95) != 0u) { pc = 0x8166u; goto again; }
        pc = 0x8047u;
        goto again;

    case 0x8180:                                      /* the Jet: up while A is held, the fuel ($9C) a unit every 4 frames */
        R(0xA7) = 0u;
        R(0xDC) = 0x2Du;
        R(0x9D) = 4u;
        J(set_state(m, 6u, &r));
        /* fall through */
    case 0x8191: {
        unsigned c = (unsigned)R(0x05B1) + 0xE0u;
        uint8_t a;
        R(0x05B1) = (uint8_t)c;
        R(0xEC) = (uint8_t)c;
        a = (uint8_t)(R(0x05C8) + 0xFFu + (c >> 8));
        if (a & 0x80u) { pc = 0x81C7u; goto again; }
        R(0x05C8) = a;
        R(0xEE) = a;
        DIVERT(jet_move(m, &r));
        if (R(0x064B) & 1u) { pc = 0x81BBu; goto again; }
        WRAP(0x81B5);
    }
    case 0x81B5:
        if (R(0x40) & 0x80u) { pc = 0x8191u; goto again; }
        /* fall through */
    case 0x81BB:
        R(0xDC) = 0x3Fu;
        pc = 0x80EAu;
        goto again;
    case 0x81C2:
        J(set_state(m, 6u, &r));
        /* fall through */
    case 0x81C7: {                                    /* the hover: $54 above, 10 frames still */
        uint8_t a = (uint8_t)(R(0x04CB) - 0x54u);
        if (R(0x04CB) < 0x54u) { a = 0u; }
        R(0x064D) = a;
        R(0x95) = 0x0Au;
    }
        /* fall through */
    case 0x81D8:
        R(0xEE) = 0u;
        R(0xEC) = 0u;
        R(0x05B1) = 0u;
        R(0x05C8) = 0u;
        DIVERT(jet_move(m, &r));
        WRAP(0x81EA);
    case 0x81EA:
        if (!(R(0x40) & 0x80u)) { pc = 0x81BBu; goto again; }
        if (--R(0x95) != 0u) { pc = 0x81D8u; goto again; }
        --R(0x05C8);
        /* fall through */
    case 0x81F7: {
        unsigned c;
        uint8_t a;
        if (R(0x04CB) < R(0x064D)) { pc = 0x81D8u; goto again; }
        R(0xEC) = 0u;
        R(0xEE) = 0u;
        if (R(0x064B) != 0x0Eu) {
            c = (unsigned)R(0x05B1) + 0xF8u;
            R(0x05B1) = (uint8_t)c;
            R(0xEC) = (uint8_t)c;
            a = (uint8_t)(R(0x05C8) + 0xFFu + (c >> 8));
            if (!(a & 0x80u)) { pc = 0x8191u; goto again; }
            if (R(0x064B) == 8u) {
                a = 0xFFu;
                R(0x05B1) = 0u;
                R(0xEC) = 0u;
            }
            if (a == 0xFEu) {
                R(0x05B1) = 0u;
                R(0xEC) = 0u;
            }
            R(0x05C8) = a;
            R(0xEE) = a;
        }
        DIVERT(jet_move(m, &r));
        WRAP(0x8247);
    }
    case 0x8247:
        if (R(0x40) & 0x80u) { pc = 0x81F7u; goto again; }
        R(0xDC) = 0x3Fu;
        pc = 0x80EAu;
        goto again;

    case 0x8417:                                      /* Power's punch: 12 frames, the weapon off ($9E) */
        mm6_sound_queue(m, 0x2Bu, r.x);
        r.y = 1u;
        mm6_thread_kill(m, 1u);
        J(mm6_palette(m, 0x0Bu, r.x, r.y));
        R(0x9E) = 0xFFu;
        R(0x97) = 0u;
        R(0x98) = 0u;
        R(0x95) = 0x0Cu;
        J(face(m, &r));
        if (R(0x94) == 4u || R(0x94) == 5u) { pc = 0x849Eu; goto again; }
        if (R(0x05B1) == 0u) { pc = 0x8489u; goto again; }
        /* fall through */
    case 0x8446:
        if (R(0x05B1) == 0u) {                        /* $38847E: landed */
            if (R(0x9B) == 2u) { J(mm6_anim_change(m, 0u, 0x34u)); }
            pc = 0x8489u;
            goto again;
        }
        if ((R(0x05C8) & 0x80u) && R(0xA7) != 0x0Au && !(R(0x40) & 0x80u) && (R(0x05B1) & 0x0Cu) == 0x0Cu) {
            R(0x05C8) = 0u;
        }
        DIVERT(walk(m, 1, &r));
        J(face(m, &r));
        WRAP(0x8473);
    case 0x8473:
        if (--R(0x95) != 0u) { pc = 0x8446u; goto again; }
        R(0x9E) = 0u;
        pc = 0x80EFu;
        goto again;
    case 0x8489:
        R(0x99) = 0u;
        DIVERT(walk(m, 1, &r));
        WRAP(0x8493);
    case 0x8493:
        if (--R(0x95) != 0u) { pc = 0x8489u; goto again; }
        R(0x9E) = 0u;
        pc = 0x8047u;
        goto again;
    case 0x849E:
        R(0x99) = 0u;
        WRAP(0x84A5);
    case 0x84A5:
        if (--R(0x95) != 0u) { pc = 0x849Eu; goto again; }
        R(0x9E) = 0u;
        pc = 0x834Eu;
        goto again;

    case 0x828A:                                      /* the slide */
        R(0x98) = 0u;
        R(0x95) = 0x1Au;
        r.y = 2u;
        r.x = 5u;
        mm6_far(m, 0x8296u, &r);                      /* its dust (type 2) into slot 5 */
        R(0x059A) = 3u;
        R(0xA3) = 8u;
        R(0x94) = 3u;
        r.y = 3u;
        r.x = R(0x8F);
        J(mm6_anim_set(m, r.x, 3u));
        pc = 0x82B2u;
        goto again;
    case 0x82AF:
        WRAP(0x82B2);
    case 0x82B2: {
        uint8_t y = R(0x03CE);
        if (R(0x064B) == 9u) {
            R(0xED) = RD(0x8009u + y);
            R(0xEB) = RD(0x800Cu + y);
        } else {
            R(0xED) = RD(0x8003u + y);
            R(0xEB) = RD(0x8006u + y);
        }
        DIVERT(physics(m, 1, 1, &r));
        if (R(0x12) == 0u && R(0x05B1) < 0x41u) {
            if (R(0x9A) == 0u || (R(0x40) & 4u)) {
                if (R(0x99) == 0u || R(0x99) == R(0x03CE)) {
                    if (--R(0x95) != 0u) { pc = 0x82AFu; goto again; }
                }
            }
        }
        /* $3882FA: the end, unless under a ceiling */
        r.x = 0u;
        J(face(m, &r));
        R(0x95) = 4u;
        R(0x11) = 0u;
        R(0x00) = RD(0x9127);
        R(0x01) = RD(0x9133);
        J(probe(m, &r));
        if (R(0x11) & 1u) { pc = 0x82AFu; goto again; }
        r.x = 0u;
        R(0x11) = 0u;
        R(0x00) = RD(0x9128);
        R(0x01) = RD(0x9134);
        J(probe(m, &r));
        if (R(0x11) & 1u) { pc = 0x82AFu; goto again; }
        y = R(0x03CE);
        R(0xA1) = RD(0x8BEAu + y);
        R(0xA0) = RD(0x8BEDu + y);
        R(0xA3) = 0u;
        pc = R(0x05B1) != 0u ? 0x80EAu : 0x8047u;
        goto again;
    }

    case 0x834E:                                      /* a ladder */
        R(0xDC) = 0x3Fu;
        R(0x03B7) &= 0xDFu;
        R(0xA3) = 0u;
        R(0x9D) = 0u;
        R(0x97) = 0u;
        R(0x98) = 0u;
        /* fall through */
    case 0x8364:
        J(set_state(m, 4u, &r));
        /* fall through */
    case 0x8369: {
        uint8_t a;
        R(0x11) = 0u;
        R(0x00) = RD(0x9129);
        R(0x01) = RD(0x913D);
        J(probe(m, &r));
        if (R(0x11) == 8u) { R(0x11) = 0u; }
        R(0x00) = RD(0x912A);
        R(0x01) = RD(0x913E);
        J(probe(m, &r));
        r.x = R(0x8F);
        a = R(0x11);
        if (a == 4u) {
            if (R(0x94) != 4u) { J(set_state(m, 4u, &r)); }
        } else if (a == 3u) {
            if (((R(0x04CB) + 0x0Du) & 8u) == 0u) { pc = 0x8047u; goto again; }
            J(set_state(m, 5u, &r));
        } else {
            pc = 0x8047u;
            goto again;
        }
        /* $3883B9 */
        DIVERT(weapon(m, &r));
        if (R(0x97) == 0u && (R(0x40) & 0x0Cu)) {
            uint8_t y = (uint8_t)((R(0x40) & 0x0Cu) >> 2);
            R(0xEE) = RD(0x8BEAu + y);
            R(0xEC) = RD(0x8BEDu + y);
            R(0xED) = 0u;
            R(0xEB) = 0u;
            J(move_slot(m, &r));
            WRAP(0x83DF);
        }
        pc = 0x83E5u;
        goto again;
    }
    case 0x83DF:
        pc = 0x8369u;
        goto again;
    case 0x83E5:
        if (R(0x9A) != 0u) { pc = 0x80EAu; goto again; }
        WRAP(0x83ECu);
    case 0x83EC:
        if (!(R(0x0510) & 0x80u)) { ++R(0x0555u + r.x); }
        DIVERT(weapon(m, &r));
        if (R(0x97) == 0x10u) {
            J(face(m, &r));
            R(0x0510) = 0u;
        }
        if ((R(0x40) & 0x0Cu) == 0u || R(0x97) != 0u) { pc = 0x83E5u; goto again; }
        pc = 0x8364u;
        goto again;

    case 0x84B0:                                      /* hurt: knocked back 30 frames, 60 blinking */
        J(mm6_palette(m, R(0xAE), r.x, r.y));
        r.y = RD(0x852Eu + R(0x9B));
        r.x = 0u;
        J(mm6_anim_set(m, 0u, r.y));
        r.y = 1u;
        mm6_thread_kill(m, 1u);
        R(0xDC) = 0x25u;
        r.x = 5u;
        r.y = 7u;
        mm6_far(m, 0x84CDu, &r);                      /* the spark (type 7) into slot 5 */
        R(0x95) = 0x1Eu;
        R(0xA2) = 0x3Cu;
        R(0x9E) = 0u;
        R(0x05B1) = 0u;
        R(0x05C8) = 0u;
        R(0xA5) = 0xFFu;
        /* fall through */
    case 0x84E7: {
        uint8_t y;
        R(0x03B7) &= 0xFEu;
        y = R(0x03CE);
        if ((y & R(0x99)) != 0u) { y = (uint8_t)((y & R(0x99)) | 4u); }
        r.y = y;
        R(0xEB) = RD(0x801Bu + y);
        R(0xED) = RD(0x8022u + y);
        R(0xEC) = 0u;
        R(0xEE) = 0u;
        R(0x40) &= 0xC3u;
        DIVERT(physics(m, 0, 1, &r));
        {
            uint16_t d_ = wrap_at(m, &r, 0x8516u, next, 1);
            if (m->faults) { return MM6_OBJ_DELETE; }
            if (d_ == 0u) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; }
            m->sp = g_dsp;
            pc = d_;
            goto again;
        }
    }
    case 0x8E98: {                                    /* R5: held by Centaur Man's time stop ($318F74): the wrap's */
        uint16_t d_ = wrap_at(m, &r, 0xE453u, next, 2);   /* body; its $E468 takes the runner's return: $E453 */
        if (m->faults) { return MM6_OBJ_DELETE; }
        if (d_ == 0u) { *aout = (uint8_t)(*next >> 8); return MM6_OBJ_YIELD; }
        m->sp = g_dsp;
        pc = d_;
        goto again;
    }
    case 0xE453:                                      /* JMP $E477 (A: $0413's $E4, as $E44B loaded it) */
        *aout = 0xE4u;
        return MM6_OBJ_DONE;
    case 0x8516:
        if (--R(0x95) != 0u) { pc = 0x84E7u; goto again; }
        R(0x9D) = 0u;
        if (R(0x94) != 3u) { pc = 0x8047u; goto again; }
        R(0x95) = 1u;
        pc = 0x829Au;
        goto again;
    case 0x829A:
        R(0x059A) = 3u;
        R(0xA3) = 8u;
        R(0x94) = 3u;
        r.y = 3u;
        r.x = R(0x8F);
        J(mm6_anim_set(m, r.x, 3u));
        pc = 0x82B2u;
        goto again;

    case 0x8E62:                                      /* dead: the pieces, 240 frames */
        r.x = 0u;
        R(0x03A1) = 0u;
        R(0x03A2) = 0u;
        R(0x03A3) = 0u;
        R(0x03A4) = 0u;
        J(mm6_pieces(m, &r));
        R(0x95) = 0xF0u;
        R(0x03B7) = 1u;
        *next = 0x8E7Fu;
        *aout = 0x8Eu;
        return MM6_OBJ_YIELD;
    case 0x8E7F:
        if (--R(0x95) != 0u) { *next = 0x8E7Fu; *aout = 0x8Eu; return MM6_OBJ_YIELD; }
        /* fall through */
    case 0x8E83:
        R(0x04CB) = 0x10u;
        --R(0xA9);
        R(0xF0) = (R(0xA9) & 0x80u) ? 3u : 2u;
        *aout = 0xFFu;
        return MM6_OBJ_DELETE;
    case 0x8F13:                                      /* the pit's 60 frames */
        if (--R(0x95) != 0u) { *next = 0x8F13u; *aout = 0x8Fu; return MM6_OBJ_YIELD; }
        pc = 0x8E83u;
        goto again;
    case 0x9145:                                      /* the stage won: to the middle, the orbs, away */
        r.y = 1u;
        mm6_thread_kill(m, 1u);
        mm6_free_slots(m);
        R(0x05DF) = R(0x05B1);
        R(0x05F6) = R(0x05C8);
        J(mm6_palette(m, R(0xAE), r.x, r.y));
        R(0x98) = 0u;
        if (R(0x06A5) & 0x80u) { pc = 0x9208u; goto again; }
        R(0xDC) = 0x3Au;
        if (R(0x51) & 8u) { pc = 0x9208u; goto again; }
        R(0x0486) = 0x80u;
        J(set_state(m, 7u, &r));
        R(0x05DF) = 0u;
        R(0x05F6) = 0xF8u;
        *next = 0x918Bu;
        *aout = 0x91u;
        return MM6_OBJ_YIELD;
    case 0x918B:
        R(0xED) = 0u;
        R(0xEB) = 0u;
        R(0x00) = 0x40u;
        r.x = 0u;
        J(mm6_l_fall(m, &r));
        mm6_move(m, 0u);
        if ((R(0x05F6) & 0x80u) || R(0x04CB) < 0x78u) { *next = 0x918Bu; *aout = 0x91u; return MM6_OBJ_YIELD; }
        R(0xDC) = 0x5Fu;
        R(0x04CB) = 0x78u;
        R(0x95) = 3u;
        r.x = 8u;
        do {                                          /* the four orbs (type 1) */
            r.y = 1u;
            mm6_far(m, 0x91B8u, &r);
            J(mm6_anim_set(m, r.x, 9u));
            r.y = R(0x95);
            R(0x0486u + r.x) = RD(0xEF53u + r.y);
            R(0x04CBu + r.x) = RD(0xEF57u + r.y);
            R(0x05DFu + r.x) = 0u;
            R(0x05B1u + r.x) = 0u;
            R(0x049Du + r.x) = 0u;
            R(0x04E2u + r.x) = 0u;
            R(0x05C8u + r.x) = RD(0x9244u + r.y);
            R(0x05F6u + r.x) = RD(0x9248u + r.y);
            ++r.x;
        } while ((int8_t)--R(0x95) >= 0);
        R(0x05B1) = 0xDCu;
        /* fall through */
    case 0x91FB:
        if (--R(0x05B1) != 0u) { *next = 0x91FBu; *aout = 0x91u; return MM6_OBJ_YIELD; }
        R(0xDC) = 0xF0u;
        mm6_free_slots(m);
        *next = 0x9208u;
        *aout = 0x92u;
        return MM6_OBJ_YIELD;
    case 0x9208:                                      /* down to the floor */
        R(0xED) = 0u;
        R(0xEB) = 0u;
        r.x = 0u;
        R(0x00) = 0x40u;
        J(mm6_l_fall(m, &r));
        J(move_slot(m, &r));
        R(0x11) = 0u;
        R(0x00) = 7u;
        R(0x01) = 0x0Cu;
        J(probe(m, &r));
        if (R(0x11) == 0u) {
            R(0x00) = 0xF9u;
            J(probe(m, &r));
            if (R(0x11) == 0u) { *next = 0x9208u; *aout = 0x92u; return MM6_OBJ_YIELD; }
        }
        J(mm6_snap_up(m));
        J(mm6_beam_out(m, &r));
        R(0xF0) = 1u;
        *aout = 0xFFu;
        return MM6_OBJ_DELETE;
    default:
        mm6_fault(m, 0x380000u | pc);
        return MM6_OBJ_DELETE;
    }
}

/* ---- the beam-in (type 3: bank $3B $8DE2, $E037) ---------------------------------- */

static int beam_in(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.a = 0u;
    r.x = x;
    r.y = 0u;
    switch (pc) {
    case 0x8DE2:
        R(0x70) = 1u;
        J(mm6_anim_set(m, x, 0x17u));
        J(mm6_place(m, x, 0u));
        R(0x046F) = R(0x57);
        R(0x05B1u + x) = 0x34u;
        *next = 0x8DFDu;
        *aout = 0x8Du;
        return MM6_OBJ_YIELD;
    case 0x8DFD:
        if (--R(0x05B1u + x) != 0u) { *next = 0x8DFDu; *aout = 0x8Du; return MM6_OBJ_YIELD; }
        R(0x04CB) = 0x10u;
        *next = 0x8E0Au;
        *aout = 0x8Eu;
        return MM6_OBJ_YIELD;
    case 0x8E0A:                                      /* JMP $E037 */
        break;
    default:
        mm6_fault(m, 0x3B0000u | pc);
        return MM6_OBJ_DELETE;
    }
    mm6_beam_fall(m, x, &r);                          /* (JMP $E037) */
    if (m->faults) { return MM6_OBJ_DELETE; }
    *aout = r.a;
    return MM6_OBJ_DONE;
}

/* $3FE037: the beam falls to the ground, lands; then type 4 (R6: the
 * teleporters' room's too). */
void mm6_beam_fall(Mm6Machine *m, uint8_t x, Mm6Regs *rr)
{
    Mm6Regs r = *rr;
    J(mm6_chr(m, 0x2Au, x));
    R(0x03B7) = (uint8_t)((R(0x03B7) & 0xDFu) | 0x40u);
    R(0x03CE) = 1u;
    x = 0u;
    r.x = 0u;
    R(0x05C8) = 0u;
    R(0x05B1) = 0u;
    R(0x98) = 0u;
    R(0x060D) = 0u;
    J(mm6_anim_set(m, 0u, 0x66u));
    R(0x0624) = 4u;
    for (;;) {
        uint8_t a;
        /* $E063 */
        J(frame_show(m, &r));
        R(0xED) = 0u;
        R(0xEB) = 0u;
        r.x = 0u;
        r.y = 2u;
        {                                             /* $EE9A: gravity */
            unsigned s = (unsigned)R(0x060D) + RD(0xEEF8u + 2u);
            R(0x060D) = (uint8_t)s;
            R(0xEC) = (uint8_t)s;
            a = (uint8_t)(R(0x0624) + RD(0xEF02u + 2u) + (s >> 8));
            R(0x0624) = a;
            R(0xEE) = a;
            if (R(0x03CE) == 0u) { mm6_fault(m, 0x3FEEB6u); return; }
        }
        if (R(0xEE) >= 8u) { R(0xEE) = 7u; }
        J(mm6_move(m, 0u));
        if (R(0x04CB) < 0x20u) { continue; }
        if (R(0x0486) == 0x80u && R(0x04CB) < 0x70u) { continue; }
        R(0x00) = 0u;
        R(0x11) = 0u;
        R(0x01) = 0x0Bu;
        r.x = 0u;
        J(mm6_probe(m, &r));
        R(0x064B) = R(0x11);
        if (R(0x11) & 1u) { break; }
    }
    R(0xDC) = 0x37u;
    J(mm6_snap_up(m));
    R(0xEB) = 0u;
    R(0xED) = 0u;
    J(mm6_move(m, 0u));
    mm6_beam_pose(m, &r);
    *rr = r;
}

/* $3FE0BB: his landing's pose 8 frames, then type 4 in slot 0 (R6). */
void mm6_beam_pose(Mm6Machine *m, Mm6Regs *rr)
{
    Mm6Regs r = *rr;
    r.x = 0u;
    J(mm6_anim_set(m, 0u, 5u));
    r.a = 1u;
    r.y = 0u;
    R(0x05B1) = 8u;
    do {
        J(frame_show(m, &r));
    } while (--R(0x05B1) != 0u);
    r.y = 4u;
    r.a = 0u;
    mm6_far(m, 0xE0D1u, &r);                          /* type 4 into slot 0 */
    *rr = r;
}

/* ---- the shots ------------------------------------------------------------------- */

/* $388C43: a shot's start: his flags, his facing's speed ($8C3D), in
 * front of him ($E8CC, offset 4); sound $23. */
static void shot_begin(Mm6Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x05DFu + x) = 0u;
    R(0xDC) = 0x23u;
    R(0x03B7u + x) = (uint8_t)(R(0x03B7) & 0xDEu);
    y = R(0x03CE);
    R(0x05C8u + x) = RD(0x8C3Du + y);
    J(mm6_place_rel(m, x, 0u, 4u, 1));
}

/* $389034: the charged shot's tail (slots 1-4) gone. */
static void tail_off(Mm6Machine *m)
{
    R(0x03A1) = 0u;
    R(0x03A2) = 0u;
    R(0x03A3) = 0u;
    R(0x03A4) = 0u;
}

static int weapon_energy(Mm6Machine *m, uint8_t x, uint8_t a);

/* $3890D6: the shot turned back off the target (Y): its $0583 the
 * target's hit, the shot harmless, going back up and away. */
static void shot_reflect(Mm6Machine *m, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y, a;
    a = R(0x0583u + x);
    if (a == 0x94u || a == 0xDFu) { return; }
    R(0x056Cu + y) = a;
    R(0x0583u + x) = 0u;
    R(0xEE) = 0u;
    R(0xEB) = 0u;                                     /* $E4CB */
    R(0xEC) = 0u;
    x = R(0x8F);
    mm6_move(m, x);
    R(0x05C8u + x) = (uint8_t)((R(0x05C8u + x) ^ 0xFFu) + 1u);
    R(0x05DFu + x) = 0xFCu;
    R(0x03B7u + x) ^= 0x40u;
    r->y = (uint8_t)((R(0x03B7u + x) >> 6) & 1u);
    R(0x03CEu + x) = RD(0x9117u + r->y);
    R(0xDC) = 0x27u;
    r->x = x;
}

/* The shot's handlers by the target's class ($388FBF/$388FCF): X the
 * shot, Y the target.  1: the shot is gone ($E456). */
static int shot_handler(Mm6Machine *m, uint16_t h, Mm6Regs *r)
{
    uint8_t x = r->x, y = r->y, a;
    switch (h) {
    case 0x9021:                                      /* hurt it */
        R(0x056Cu + y) = R(0x0583u + x);
        return 0;
    case 0x9027:
        return 0;
    case 0x9028:
        if (R(0x0583u + x) == 0x94u) { R(0x03A0u + y) = 0u; tail_off(m); }
        return 0;
    case 0x90A2:                                      /* a shield: from behind only */
        if (R(0x03A0u + y) != 0xA2u) {
            if ((R(0x0583u + x) & 0xF0u) == 0x50u) { goto hurt; }
            if (R(0x0583u + x) == 0x14u) { goto hurt; }
        }
        J(mm6_l_side(m, r));
        if (R(0x11) == R(0x03CEu + y)) { goto hurt; }
        a = R(0x0583u + x);
        if (a == 0x94u || a == 0xDFu) { return 0; }
        R(0x0583u + x) = 0u;
        J(shot_reflect(m, r));
        return 0;
    case 0x90D6:
        J(shot_reflect(m, r));
        return 0;
    case 0x9067:
    hurt:
        a = R(0x0583u + x);
        R(0x056Cu + y) = a;
        if (a == 0xDFu) {                             /* $389088 Beat: at class 1 his energy less its */
            if ((R(0x0583u + y) & 0xF0u) == 0x10u) {
                return weapon_energy(m, x, (uint8_t)(R(0x03E5u + y) ^ 0xFFu));
            }
            R(0x056Cu + y) = 0u;
            return 0;
        }
        if (a == 0x62u) {                             /* $389043 the whirlwind: the weak carried off */
            if (!((uint8_t)(R(0x03E5u + y) - 2u) & 0x80u)) { return 1; }
            if ((R(0x0583u + y) & 0xF0u) == 0xE0u) { return 1; }
            R(0x0486u + x) = R(0x0486u + y);
            R(0x046Fu + x) = R(0x046Fu + y);
            R(0x056Cu + x) = R(0x0583u + y);
            return 0;
        }
        if (a == 0x94u) { tail_off(m); return 0; }
        R(0x04) = (uint8_t)(a & 0x0Fu);
        if ((uint8_t)(R(0x03E5u + y) + 1u) >= R(0x04)) { return 1; }   /* it held: the shot gone */
        return 0;
    default:
        mm6_fault(m, 0x380000u | h);
        return 1;
    }
}

/* $388FDF: the shot's hits ($0583: its damage; $ECC4 each target met,
 * its class's handler), then kept while on the screen ($E485).  1:
 * yield, 0: gone. */
static int shot_step(Mm6Machine *m, uint8_t x)
{
    Mm6Regs r;
    int c;
    r.x = x;
    r.y = 0u;
    r.a = R(0x0583u + x);
    if (r.a != 0u) {
        R(0x02) = R(0x04CBu + x);                     /* $ECC4 */
        J(c = mm6_touch(m, &r, 0));
        while (c) {
            uint16_t h;
            R(0x04) = r.a;
            r.x = (uint8_t)(r.a >> 4);
            R(0x08) = RD(0x8FBFu + r.x);
            R(0x09) = RD(0x8FCFu + r.x);
            h = (uint16_t)(R(0x08) | (R(0x09) << 8));
            r.x = R(0x8F);
            R(0x06AE) = r.y;
            J(c = shot_handler(m, h, &r));
            if (m->faults || c) { return 0; }
            r.y = R(0x06AE);
            J(c = mm6_touch(m, &r, 1));
        }
        if (R(0x0583u + x) == 0x94u || R(0x0583u + x) == 0xDFu) { return 1; }
    }
    {
        uint8_t a;
        return !mm6_offscreen(m, x, &a);              /* $E485 */
    }
}

static int shot(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.a = 0u;
    r.x = x;
    r.y = 0u;
    switch (pc) {
    case 0x8C9D:                                      /* type 9: the buster's */
    case 0x8CBC:                                      /* $0A: half charged */
    case 0x8CD0:                                      /* $0B: charged */
        J(mm6_obj_init(m, x, pc));
        J(shot_begin(m, x));
        if (pc == 0x8CBCu) {
            mm6_sound_queue(m, 0x28u, x);
        } else if (pc == 0x8CD0u) {
            r.y = 6u;
            r.x = 1u;
            mm6_far(m, 0x8CDAu, &r);                  /* its tail (type 6) in slots 1 and 2 */
            r.y = 6u;
            r.x = 2u;
            mm6_far(m, 0x8CE1u, &r);
            x = R(0x8F);
            mm6_sound_queue(m, 0x28u, x);
            R(0x05C8u + x) = RD(0x8C40u + R(0x03CE));
        }
        /* fall through */
        goto move;
    case 0x8C6A:                                      /* (R6) type $E4: a shot at Mega Man's side ($388C79, */
        J(mm6_obj_init(m, x, pc));                    /*  Wily 1's boss's), on as the buster's */
        r.y = 1u;
        if (!(R(0x0486) < R(0x0486u + x))) { r.y = 2u; }
        r.a = r.y;
        R(0x03CEu + x) = r.y;
        R(0x05C8u + x) = RD(0x8C3Du + r.y);
        R(0x05DFu + x) = 0u;
        /* fall through */
    case 0x8CB3:
    move:
        R(0xED) = R(0x05C8u + x);
        R(0xEE) = R(0x05DFu + x);
        R(0xEB) = 0u;
        R(0xEC) = 0u;
        J(mm6_move(m, x));
        {
            int k;
            m->sp = (uint8_t)(m->sp - 2u);
            k = shot_step(m, x);
            m->sp = (uint8_t)(m->sp + 2u);
            if (!k) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
        }
        *next = 0x8CB3u;
        *aout = 0x8Cu;
        return MM6_OBJ_YIELD;
    case 0x8E56:                                      /* type 6: the charged shot's tail */
    case 0x8E59:
        if (pc == 0x8E56u || R(0x03A3) != 0u) {
            *next = 0x8E59u;
            *aout = 0x8Eu;
            return MM6_OBJ_YIELD;
        }
        R(0x03A0u + x) = 0u;
        *aout = 0u;
        return MM6_OBJ_DONE;
    default:
        mm6_fault(m, 0x380000u | pc);
        return MM6_OBJ_DELETE;
    }
}

/* $DB94 then $D92E: block $80 marked broken ($0340) and drawn broken. */
static void block_out(Mm6Machine *m)
{
    uint8_t y = (uint8_t)(R(0x80) & 7u);
    R(0x00) = RD(0xDFB1u + y);
    y = (uint8_t)(R(0x80) >> 3);
    R(0x0340u + y) = (uint8_t)(R(0x0340u + y) | R(0x00));
    J(mm6_door_block(m));
}

/* $388D9D (R6): a charged fist on a block of class $0B: sound $3E ($2C off
 * stage 0), the 32x32 block broken ($3FE14F: four 16x16s from $13 & $FC,
 * the fist at its centre; frames until the queue is out), the fist the
 * pieces ($7A, far $41). */
static void fist_block(Mm6Machine *m, uint8_t x, Mm6Regs *r)
{
    unsigned s;
    int k;
    R(0xDC) = R(0x51) != 0u ? 0x2Cu : 0x3Eu;
    m->sp = (uint8_t)(m->sp - 2u);                    /* JSR $E14F */
    R(0x80) = (uint8_t)(R(0x13) & 0xFCu);
    R(0x4D) = (uint8_t)(R(0x0486u + x) & 0xE0u);
    R(0x0486u + x) = (uint8_t)(R(0x4D) + 0x10u);
    R(0x4E) = (uint8_t)((uint8_t)(R(0x04CBu + x) - R(0x067B)) & 0xE0u);
    s = (unsigned)R(0x4E) + 0x10u;
    s = (s & 0xFFu) + R(0x067B) + (s >> 8);
    R(0x04CBu + x) = (uint8_t)s;
    J(mm6_nt_addr(m));
    for (k = 0; k < 4; ++k) {
        if (k == 1 || k == 3) {
            R(0x6B) = (uint8_t)(R(0x6B) + 2u);
            R(0x5C) = (uint8_t)(R(0x5C) + 2u);
        } else if (k == 2) {
            --R(0x6B);
            R(0x5C) = (uint8_t)(R(0x5C) + 0x3Eu);
        }
        J(block_out(m));
    }
    do { J(mm6_wait1(m)); } while (R(0x47) != 0u);
    m->sp = (uint8_t)(m->sp + 2u);
    r->x = R(0x8F);
    r->y = 0x7Au;
    r->a = 0u;
    mm6_far(m, 0x8DAEu, r);                           /* the pieces */
}

/* $388E43: the point a row of blocks down ($5C/$5D + $40), a block out. */
static void block_down(Mm6Machine *m)
{
    unsigned s = (unsigned)R(0x5C) + 0x40u;
    R(0x5C) = (uint8_t)s;
    R(0x5D) = (uint8_t)(R(0x5D) + (s >> 8));
    block_out(m);                                     /* (JMP $D92E after $DB94) */
}

/* $388DF8 (R6): a charged fist on a wall of class $1B: its 32x64 broken
 * ($13 & $FC down two block rows), the fist a burst ($25), a frame. */
static void fist_wall(Mm6Machine *m, uint8_t x, Mm6Regs *r)
{
    unsigned s;
    R(0x80) = (uint8_t)(R(0x13) & 0xFCu);
    R(0x4D) = (uint8_t)(R(0x0486u + x) & 0xF0u);
    R(0x0486u + x) = (uint8_t)(R(0x4D) + 8u);
    s = (unsigned)((uint8_t)(R(0x04CBu + x) - 0x20u) & 0xC0u) + 0x20u;
    R(0x4E) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x04CBu + x) = (uint8_t)s;
    J(mm6_nt_addr(m));
    J(block_out(m));
    ++R(0x6B);
    J(block_down(m));
    --R(0x6B);
    J(block_down(m));
    ++R(0x6B);
    J(block_down(m));
    r->x = R(0x8F);
    r->y = 0x25u;
    r->a = 0u;
    mm6_far(m, 0x8E39u, r);
    J(mm6_wait1(m));
}

/* ---- Power's fist (types $0C, $0E, $0F: $388D28, $8D13, $8CFE) --------------------- */

/* The fist: 7 frames at his hand, then out ($0583 $12/$13/$14: the charged
 * one breaks blocks, $388D9D/$388DF8) for $05B1 frames, 10 more still. */
static int fist(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    r.a = 0u;
    r.x = x;
    r.y = 0u;
    switch (pc) {
    case 0x8CFE:
    case 0x8D13:
    case 0x8D28:
        J(mm6_obj_init(m, x, pc));
        R(0x05B1u + x) = pc == 0x8CFEu ? 4u : pc == 0x8D13u ? 0x0Cu : 0x10u;
        R(0x05F6u + x) = pc == 0x8CFEu ? 0x2Cu : pc == 0x8D13u ? 0x30u : 0x35u;
        ++R(0x03B7u + x);
        R(0xA6) = 7u;
        *next = 0x8D3Fu;
        *aout = 0x8Du;
        return MM6_OBJ_YIELD;
    case 0x8D3F:
        if (--R(0xA6) != 0u) { *next = 0x8D3Fu; *aout = 0x8Du; return MM6_OBJ_YIELD; }
        J(shot_begin(m, x));
        J(mm6_anim_set(m, x, R(0x05F6u + x)));
        /* fall through */
    case 0x8D88:
        if (pc == 0x8D88u && --R(0x05B1u + x) == 0u) {
            R(0x05B1u + x) = 0x0Au;
            *next = 0x8D95u;
            *aout = 0x8Du;
            return MM6_OBJ_YIELD;
        }
        if (R(0x0583u + x) == 0x14u) {                /* the charged one: a block where it is */
            R(0x11) = 0u;
            R(0x00) = 0u;
            R(0x01) = 0u;
            r.x = R(0x8F);
            J(mm6_probe(m, &r));
            if (R(0x11) == 0x0Bu || R(0x11) == 0x1Bu) {   /* (R6) a block broken, the fist gone ($E477) */
                m->sp = (uint8_t)(m->sp - 2u);
                if (R(0x11) == 0x0Bu) {
                    fist_block(m, x, &r);             /* $388D9D */
                } else {
                    fist_wall(m, x, &r);              /* $388DF8 */
                }
                m->sp = (uint8_t)(m->sp + 2u);
                *aout = r.a;
                return MM6_OBJ_DONE;
            }
        }
        R(0xED) = R(0x05C8u + x);
        R(0xEE) = R(0x05DFu + x);
        R(0xEB) = 0u;                                 /* $E4CB */
        R(0xEC) = 0u;
        mm6_move(m, x);
        {
            int k;
            m->sp = (uint8_t)(m->sp - 2u);
            k = shot_step(m, x);
            m->sp = (uint8_t)(m->sp + 2u);
            if (m->faults) { return MM6_OBJ_DELETE; }
            if (!k) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
        }
        *next = 0x8D88u;
        *aout = 0x8Du;
        return MM6_OBJ_YIELD;
    case 0x8D95:
        if (--R(0x05B1u + x) != 0u) { *next = 0x8D95u; *aout = 0x8Du; return MM6_OBJ_YIELD; }
        *aout = 0xFFu;
        return MM6_OBJ_DELETE;
    default:
        mm6_fault(m, 0x380000u | pc);
        return MM6_OBJ_DELETE;
    }
}

/* ---- bank $3B: the slide's dust (type 2), the pieces (type 8) --------------------- */

static int objects_3b(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    switch (pc) {
    case 0x8E52:                                      /* the dust: 17 frames at his feet */
        J(mm6_anim_set(m, x, 0x0Du));
        if (R(0x94) != 3u) { R(0x03A0u + x) = 0u; *aout = 0u; return MM6_OBJ_DONE; }
        R(0x03B7u + x) = (uint8_t)(R(0x03B7) & 0xFEu);
        R(0x05B1u + x) = 0x11u;
        J(mm6_place_rel(m, x, 0u, 3u, 0));
        *next = 0x8E74u;
        *aout = 0x8Eu;
        return MM6_OBJ_YIELD;
    case 0x8E74:
        if (--R(0x05B1u + x) != 0u) { *next = 0x8E74u; *aout = 0x8Eu; return MM6_OBJ_YIELD; }
        R(0x03A0u + x) = 0u;
        *aout = 0u;
        return MM6_OBJ_DONE;
    case 0x9981:                                      /* type 1: a weapon's orb, drawn to him */
    case 0x999B:
        if (pc == 0x999Bu) {
            unsigned c;
            if (!((uint8_t)(R(0x0486u + x) - R(0x0486)) & 0x80u)) { R(0xEB) = 0x80u; R(0xED) = 0xFFu; }
            else { R(0xEB) = 0x80u; R(0xED) = 0u; }
            c = (unsigned)R(0xEB) + R(0x05B1u + x);
            R(0x05B1u + x) = (uint8_t)c;
            R(0x05C8u + x) = (uint8_t)(R(0xED) + R(0x05C8u + x) + (c >> 8));
            if (!((uint8_t)(R(0x04CBu + x) - R(0x04CB)) & 0x80u)) { R(0xEB) = 0x80u; R(0xED) = 0xFFu; }
            else { R(0xEB) = 0x80u; R(0xED) = 0u; }
            c = (unsigned)R(0xEB) + R(0x05DFu + x);
            R(0x05DFu + x) = (uint8_t)c;
            R(0x05F6u + x) = (uint8_t)(R(0xED) + R(0x05F6u + x) + (c >> 8));
        }
        R(0xEB) = R(0x05B1u + x);
        R(0xED) = R(0x05C8u + x);
        R(0xEC) = R(0x05DFu + x);
        R(0xEE) = R(0x05F6u + x);
        mm6_move(m, x);
        *next = 0x999Bu;
        *aout = 0x99u;
        return MM6_OBJ_YIELD;
    case 0x8E0D: {                                    /* type 7: the spark of a hit, 24 frames */
        Mm6Regs r;
        r.x = x;
        r.y = 0u;
        r.a = 3u;
        J(mm6_place_rel(m, x, 0u, 3u, 0));
        J(mm6_anim_set(m, x, 0x0Bu));
        R(0x05B1u + x) = 0x18u;
        (void)r;
        *next = 0x8E21u;
        *aout = 0x8Eu;
        return MM6_OBJ_YIELD;
    }
    case 0x8E21:
        if (--R(0x05B1u + x) != 0u) { *next = 0x8E21u; *aout = 0x8Eu; return MM6_OBJ_YIELD; }
        *aout = 0xFFu;
        return MM6_OBJ_DELETE;
    case 0x8E29:                                      /* a piece: from next frame */
        if (R(0xF3) == R(0x05DFu + x)) { *next = 0x8E33u; *aout = 0x8Eu; return MM6_OBJ_YIELD; }
        /* fall through */
    case 0x8E33:
        J(mm6_anim_set(m, x, 9u));
        R(0x05B1u + x) = 0x80u;
        /* fall through */
    case 0x8E3D:
    case 0x8E4C:
        J(mm6_speeds(m, x, R(0x05C8u + x)));
        mm6_move(m, x);                                /* JMP $E4D3 */
        {
            uint8_t a;
            if (mm6_offscreen(m, x, &a)) { *aout = 0xFFu; return MM6_OBJ_DELETE; }   /* $E485 */
        }
        *next = 0x8E4Cu;
        *aout = 0x8Eu;
        return MM6_OBJ_YIELD;
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- Plant Barrier (type $85: bank $38 $9D08; its leaves $8D: $9D58) ---------------- */

/* $389E8E: the weapon's energy by A (full: $FF); empty: the object gone
 * (not $DF's).  1: gone. */
static int weapon_energy(Mm6Machine *m, uint8_t x, uint8_t a)
{
    uint8_t y = R(0x0699), v;
    if (R(0x0688u + y) & 0x80u) {
        return R(0x0583u + x) != 0xDFu;
    }
    v = (uint8_t)(a + R(0x0688u + y));
    if (v >= 0x1Cu) { v = 0xFFu; }
    R(0x0688u + y) = v;
    return 0;
}

static int barrier(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout)
{
    Mm6Regs r;
    int k;
    r.x = x;
    r.y = 0u;
    r.a = 0u;
    for (;;) {
        switch (pc) {
        case 0x9D08:                                  /* four leaves ($8D) into slots 1-4 about him */
            m->sp = (uint8_t)(m->sp - 2u);
            k = weapon_energy(m, x, 0xFCu);
            m->sp = (uint8_t)(m->sp + 2u);
            if (k) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
            R(0x063B) = 0u;
            r.x = 1u;
            for (k = 0; k < 4; ++k) {                 /* $389D23 */
                m->sp = (uint8_t)(m->sp - 2u);
                r.y = 0x8Du;
                mm6_far(m, 0x9D25u, &r);
                R(0x05DFu + r.x) = R(0x0486);
                R(0x05F6u + r.x) = R(0x04CB);
                r.y = 0u;
                J(mm6_place_rel(m, r.x, 0u, (uint8_t)(0x1Du + R(0x063B)), 0));
                r.y = R(0x063B);
                R(0x03CEu + r.x) = RD(0x9D4Eu + r.y);
                ++r.x;
                ++R(0x063B);
                m->sp = (uint8_t)(m->sp + 2u);
            }
            *aout = R(0x063B);
            return MM6_OBJ_DONE;
        case 0x9D58:
            J(mm6_obj_init(m, x, 0x9D58u));
            /* fall through */
        case 0x9D5B:
            R(0x05B1u + x) = 2u;
            /* fall through */
        case 0x9D60:
            J(mm6_speeds(m, x, 8u));
            mm6_move(m, x);
            R(0xED) = (uint8_t)(R(0x0486) - R(0x05DFu + x));
            R(0xEE) = (uint8_t)(R(0x04CB) - R(0x05F6u + x));
            R(0xEB) = 0u;                             /* $E4CB */
            R(0xEC) = 0u;
            mm6_move(m, R(0x8F));
            R(0x05DFu + x) = R(0x0486);
            R(0x05F6u + x) = R(0x04CB);
            m->sp = (uint8_t)(m->sp - 2u);
            k = shot_step(m, x);                      /* $388FDF */
            m->sp = (uint8_t)(m->sp + 2u);
            if (m->faults) { return MM6_OBJ_DELETE; }
            if (!k) { *aout = 0xFFu; return MM6_OBJ_DELETE; }
            *next = 0x9D89u;
            *aout = 0x9Du;
            return MM6_OBJ_YIELD;
        case 0x9D89:
            if (--R(0x05B1u + x) != 0u) { pc = 0x9D60u; continue; }
            R(0x03CEu + x) = (uint8_t)((R(0x03CEu + x) + 1u) & 0x0Fu);
            R(0x03B7u + x) = 0u;
            {
                uint8_t a;
                if (mm6_offscreen(m, x, &a)) { R(0x03B7u + x) = 1u; }
            }
            pc = 0x9D5Bu;
            continue;
        default:
            mm6_fault(m, 0x380000u | pc);
            return MM6_OBJ_DELETE;
        }
    }
}

int mm6_shot_hits(Mm6Machine *m, uint8_t x)
{
    return shot_step(m, x);
}

void mm6_shot_begin(Mm6Machine *m, uint8_t x)
{
    shot_begin(m, x);
}

int mm6_weapon_energy(Mm6Machine *m, uint8_t x, uint8_t a)
{
    return weapon_energy(m, x, a);
}

int mm6_player_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a)
{
    uint16_t p = (uint16_t)pc;
    switch (pc >> 16) {
    case 0x3B:
        if (p >= 0x8DE2u && p <= 0x8E0Au && p != 0x8E0Du) { return beam_in(m, x, p, next, a); }
        return objects_3b(m, x, p, next, a);
    case 0x38:
        if ((p >= 0x8C9Du && p <= 0x8CD0u) || p == 0x8C6Au || p == 0x8E56u || p == 0x8E59u) { return shot(m, x, p, next, a); }
        if (p >= 0x8CFEu && p <= 0x8D95u) { return fist(m, x, p, next, a); }
        if (p >= 0x9D08u && p <= 0x9DAAu) { return barrier(m, x, p, next, a); }
        if (p >= 0x9AC1u && p < 0xA000u) { return MM6_OBJ_NONE; }   /* the weapons' (mm6_weapons.c) */
        return mega_man(m, p, next, a);
    default:
        return MM6_OBJ_NONE;
    }
}

/* ---- thread 1: the charge's flash (bank $3B $90E2) --------------------------------- */

/* $3B9129: palettes from $9143 + $E3,x, a step every $E7,x frames (not
 * while the objects run: $8F); 0 starts again, $FF ends. */
int mm6_player_thread(Mm6Machine *m, uint8_t t, uint16_t pc)
{
    uint8_t x = R(0x33), y = m->ty[t];
    for (;;) {
        switch (pc) {
        case 0x90E2:
            R(0xDC) = 0x29u;
            m->sp = (uint8_t)(m->sp - 2u);            /* JSR $911C (an adaptor's: $90F3) */
            y = R(0x9B) != 0u ? 0x2Du : 0u;
            goto start;
        case 0x90F8:
            y = 0x23u;
            goto start;
        case 0x90FC:                                  /* (R5: Flame's oil, by $C5C7 entry 4) */
            y = 0x28u;
            goto start;
        case 0x910C:                                  /* (R5: Knight's, by $C5C7 entry $0B) */
            y = 0x4Bu;
            goto start;
        case 0x9100:                                  /* (R5: Tomahawk's, by $C5C7 entry 6) */
            y = 0x35u;
            goto start;
        case 0x9104:
            y = 0x3Du;
            goto start;
        case 0x9108:
            y = 0x43u;
            goto start;
        case 0x9110:
            y = 0x51u;
            goto start;
        case 0x9114:
            y = 0x5Fu;
            goto start;
        case 0x9118:                                  /* (R5: Centaur's, by $C5C7 entry $0E; unverified) */
            y = 0x57u;
            goto start;
        case 0x90EF:
            y = 0x1Eu;                                /* BNE $911C */
        start:
            R(0xE7u + x) = RD(0x9143u + y);
            ++y;
            R(0xE3u + x) = y;
            /* fall through */
        case 0x9126:
            y = R(0xE3u + x);
            /* fall through */
        case 0x9129:
            if (R(0x8F) & 0x80u) {
                uint8_t a = RD(0x9143u + y);
                if (a == 0u) { pc = 0x9126u; continue; }
                if (a == 0xFFu) {
                    m->sp = (uint8_t)(m->sp + 2u);    /* RTS to $90EF ($90F8: the adaptor's JSR) */
                    pc = R(0x9B) != 0u ? 0x90F8u : 0x90EFu;
                    continue;
                }
                J(mm6_palette(m, a, x, y));
                ++y;
            }
            J(mm6_yield(m, R(0xE7u + x)));
            m->tpc[t] = 0x9129u;
            m->ty[t] = y;
            return 1;
        /* (R5: Centaur's) $3B91A8-$91C6 by $C5C7: CHR sets $80 + $91F6,x, a
         * step every $E7,x frames (not while the objects run: $8F); 0 starts
         * again (X: m->ty) */
        case 0x91A8: case 0x91AD: case 0x91B2: case 0x91B7:
        case 0x91BC: case 0x91C1: case 0x91C6:
            y = RD((uint16_t)(pc + 1u));
            R(0xE7u + x) = RD(0x91F6u + y);
            ++y;
            R(0xE3u + x) = y;
            /* fall through */
        case 0x91D5:
            y = R(0xE3u + x);                         /* (X in the ROM) */
            /* fall through */
        case 0x91DB:
            if (R(0x8F) & 0x80u) {
                uint8_t a = RD(0x91F6u + y);
                if (a == 0u) { pc = 0x91D5u; continue; }
                J(mm6_chr(m, (uint8_t)(a + 0x80u), y));
                ++y;
            }
            J(mm6_yield(m, R(0xE7u + x)));
            m->tpc[t] = 0x91DBu;
            m->ty[t] = y;
            return 1;
        default:
            return 0;
        }
    }
}
