/* mm5_crystal.c -- the routines of Crystal Man's stage's enemies
 * (docs/MM456_PORT_PLAN.md, Q4): bank $1C $8xxx and bank $1D, transcribed.
 * Dispatched by handler from mm5_enemies.c. */
#include "core/mm5_enemies.h"

#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

static void handler(Mm5Machine *m, uint8_t x, uint16_t h)
{
    R(0x0588u + x) = (uint8_t)h;
    O(MM5_O_HANDLER, x) = (uint8_t)(h >> 8);
}

/* $FF16F: a free slot of 8-23 in Y ($18 when none: the carry set). */
static uint8_t free_y(Mm5Machine *m)
{
    uint8_t y;
    for (y = 8u; y != 0x18u; ++y) {
        if (O(MM5_O_TYPE, y) == 0u) { break; }
    }
    m->carry = y == 0x18u;
    return y;
}

/* ---- type $10 and its rider $11 ($1C8A65-$1C8B60) ---------------------------- */

/* $1C8AC2: its rider ($0468) gone, a burst; else on its way, turned each
 * 60 frames, the shots against it -- killed, the rider falls ($8B42). */
static void t10_run(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x), d, v;
    if (O(MM5_O_TYPE, y) != 0x11u) { mm5_burst(m, x); return; }
    mm5_move_dir_x(m, x);
    if (--O(MM5_O_VARB, x) == 0u) {
        O(MM5_O_VARB, x) = 0x3Cu;
        mm5_turn(m, x);
    }
    if (mm5_shot_hits(m, x)) { return; }
    R(0x00) = 0x40u;
    d = O(MM5_O_DIR, x);
    v = O(MM5_O_VARA, x);
    mm5_shot_hit(m, x);
    y = v;
    R(0x00) = d;
    if (O(MM5_O_TYPE, x) == 0x10u) { return; }
    O(MM5_O_DIR, y) = R(0x00);
    handler(m, y, 0x8B42u);
    O(MM5_O_YSFRAC, y) = 0xC0u;                         /* $FEA34 */
    O(MM5_O_YSPEED, y) = 0xFFu;
}

/* $1C8A65: its rider (type $11) made above it. */
static void t10_start(Mm5Machine *m, uint8_t x)
{
    uint8_t y = free_y(m);
    O(MM5_O_TYPE, y) = 0x11u;
    R(0x0408u + y) = 0xC1u;
    O(MM5_O_LIFE, y) = 3u;
    mm5_spawn_at(m, x, y, 0x47u);
    O(MM5_O_FLAGS, y) = (uint8_t)(O(MM5_O_FLAGS, y) | 0x08u);
    O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) - 0x18u);
    O(MM5_O_YSFRAC, y) = 0u;
    O(MM5_O_YSPEED, y) = 2u;
    O(MM5_O_XSFRAC, y) = 0x6Au;
    O(MM5_O_XSPEED, y) = 1u;
    O(MM5_O_VARA, y) = x;
    O(MM5_O_VARA, x) = y;
    O(MM5_O_DIR, y) = 8u;
    O(MM5_O_VARB, y) = 0x14u;
    handler(m, x, 0x8AC2u);
    O(MM5_O_VARB, x) = 0x3Cu;
    t10_run(m, x);
}

/* $1C8B12 (type $11): riding -- its mount's X and facing, bobbing up and
 * down (turned each 20 frames). */
static void t11_ride(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARA, x);
    R(0x00) = (uint8_t)(O(MM5_O_FLAGS, y) & 0x20u);
    O(MM5_O_FLAGS, x) = (uint8_t)((O(MM5_O_FLAGS, x) & 0xDFu) | R(0x00));
    O(MM5_O_XLO, x) = O(MM5_O_XLO, y);
    O(MM5_O_XHI, x) = O(MM5_O_XHI, y);
    if (--O(MM5_O_VARB, x) == 0u) {
        O(MM5_O_VARB, x) = 0x14u;
        O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 0x0Cu);   /* $8538 */
    }
    mm5_move_dir_y(m, x);
}

/* $1C8B42: fallen off -- it bounces on the ground and turns at walls. */
static void t11_fall(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 7u;
    if (mm5_fall(m, x, &y)) {
        O(MM5_O_YSFRAC, x) = 0xA8u;
        O(MM5_O_YSPEED, x) = 5u;
    }
    if (mm5_move_dir_x_probe(m, x, 0x0Eu)) {
        mm5_turn(m, x);
        mm5_speed_y_reset(m, x);
    }
}

/* ---- type $26: the falling crystal ($1DA7BE) -------------------------------- */

/* $1DA807: a new drop after a random wait ($A82E), hidden, from $30. */
static void t26_reset(Mm5Machine *m, uint8_t x, unsigned c)
{
    unsigned s = (unsigned)R(0xE6) + R(0xE5) + c;
    R(0xE6) = (uint8_t)s;
    O(MM5_O_VARA, x) = RD(0xA82Eu + (s & 3u));
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) | 0x04u);
    O(MM5_O_YLO, x) = 0x30u;
    handler(m, x, 0xA7BEu);
}

/* $1DA7DD: falling; a shot turns off it; at $E8, again. */
static void t26_fall(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
    if (!mm5_shot_hits(m, x)) {
        uint8_t k = R(0x0438u + x);
        R(0x00) = 0u;
        mm5_shot_hit(m, x);
        R(0x0438u + x) = k;
        if (O(MM5_O_TYPE, x) == 0u) {
            O(MM5_O_TYPE, x) = 0x26u;
            t26_reset(m, x, m->carry);
            return;
        }
    }
    if (O(MM5_O_YLO, x) < 0xE8u) { return; }
    t26_reset(m, x, 1u);
}

/* $1DA7BE: waiting ($0468), then shown and falling. */
static void t26_wait(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARA, x) != 0u && --O(MM5_O_VARA, x) != 0u) { return; }
    mm5_speed_y_reset(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xFBu);
    handler(m, x, 0xA7DDu);
    t26_fall(m, x);
}

/* ---- type $67 ($1DAB13): walks, falls, turns at walls ----------------------- */

static void t67(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x15u;
    if (!mm5_fall(m, x, &y)) { return; }
    if (!mm5_move_dir_x_probe(m, x, 0x16u)) { return; }
    mm5_turn(m, x);
}

/* ---- type $2A and its shot $2D ($1C8E61-$1C8F5C) --------------------------- */

/* $1C8E61: facing him ($04C0... $0498 frames), then counting ($0468): at 8
 * a shot (type $2D, from its mouth); at $3C, the pose ($8ECF). */
static void t2a_watch(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_VARC, x) != 0u) {
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        if (--O(MM5_O_VARC, x) != 0u) { return; }
    }
    ++O(MM5_O_VARA, x);                               /* $8E71 */
    if (O(MM5_O_VARA, x) == 8u) {
        y = free_y(m);                                /* $8E9B */
        if (m->carry) { return; }
        O(MM5_O_TYPE, y) = 0x2Du;
        R(0x0408u + y) = 0x87u;
        O(MM5_O_DIR, y) = O(MM5_O_DIR, x);
        R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x2Au);
        mm5_spawn_offset(m, x, y, 0x5Au);
        O(MM5_O_XSFRAC, y) = 0u;
        O(MM5_O_XSPEED, y) = 2u;
        O(MM5_O_VARB, y) = x;
        O(MM5_O_VARB, x) = y;
        return;
    }
    if (O(MM5_O_VARA, x) < 8u) {
        mm5_face_player(m, x);
        mm5_face_dir(m, x);
        return;
    }
    if (O(MM5_O_VARA, x) != 0x3Cu) { return; }
    handler(m, x, 0x8ECFu);
    R(0x0408u + x) = 0xC0u;
    mm5_anim_set(m, x, 0x7Du);
}

/* $1C8EE5: its shot gone, back to watching. */
static void t2a_after(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    O(MM5_O_TIMER, x) = 0u;
    y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) == 0x2Du) { return; }
    handler(m, x, 0x8E61u);
    O(MM5_O_VARA, x) = 0u;
    mm5_anim_set(m, x, 0x4Du);
    O(MM5_O_VARC, x) = 0x78u;
    R(0x0408u + x) = 0x80u;
}

/* $1C8ECF: the pose to its frame 4. */
static void t2a_pose(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 4u || O(MM5_O_FRAME, x) != 4u) { return; }
    handler(m, x, 0x8EE5u);
    t2a_after(m, x);
}

/* $1C8F59: the shot flies. */
static void t2d_fly(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
}

/* $1C8F36: the shot held till its thrower poses ($7D), then thrown. */
static void t2d_held(Mm5Machine *m, uint8_t x)
{
    uint8_t y = O(MM5_O_VARB, x);
    if (O(MM5_O_TYPE, y) != 0x2Au) { mm5_burst(m, x); return; }
    if (O(MM5_O_ANIM, y) != 0x7Du) { return; }
    mm5_anim_set(m, x, 0x96u);
    handler(m, x, 0x8F59u);
    t2d_fly(m, x);
}

/* $1C8F13: the shot growing, to its frame 5. */
static void t2d_grow(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_TIMER, x) != 2u || O(MM5_O_FRAME, x) != 5u) { return; }
    handler(m, x, 0x8F36u);
    mm5_anim_set(m, x, 0x7Cu);
    R(0x0408u + x) = 0x85u;
    t2d_held(m, x);
}

/* ---- type $2E: the platform that goes when stood on ($1C9649) --------------- */

/* $1C96D0: its run over: it falls. */
static void t2e_fall(Mm5Machine *m, uint8_t x)
{
    mm5_gravity_process(m, x);
}

/* $1C9683: on its way (carrying him: $39-$3B), $0468 frames; then a
 * pause of 30 ($0480) and it falls. */
static void t2e_go(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_VARB, x) != 0u) {
        if (--O(MM5_O_VARB, x) != 0u) { return; }
        handler(m, x, 0x96D0u);
        mm5_speed_y_reset(m, x);
        return;
    }
    if (R(0x30) == 0u) {                              /* $969A: he stands on it */
        int c;
        --O(MM5_O_YLO, x);
        c = mm5_touch(m, x);
        ++O(MM5_O_YLO, x);
        if (!c && (O(MM5_O_DIR, x) & 3u) != 0u) {
            R(0x39) = (uint8_t)(O(MM5_O_DIR, x) & 3u);
            R(0x3A) = O(MM5_O_XSFRAC, x);
            R(0x3B) = O(MM5_O_XSPEED, x);
        }
    }
    mm5_move_dir_x(m, x);                              /* $96BC */
    mm5_move_dir_y(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    O(MM5_O_VARB, x) = 0x1Eu;
}

/* $1C966A: waiting for him to stand on it. */
static void t2e_wait(Mm5Machine *m, uint8_t x)
{
    int c;
    if (R(0x30) != 0u) { return; }
    --O(MM5_O_YLO, x);
    c = mm5_touch(m, x);
    ++O(MM5_O_YLO, x);
    if (c) { return; }
    handler(m, x, 0x9683u);
    t2e_go(m, x);
}

/* $1C9649: its way (spawn id bits 0-2: $ED4B's direction, speed row 8)
 * and its run ($96D4: $40 or $38 frames). */
static void t2e_start(Mm5Machine *m, uint8_t x)
{
    uint8_t k = (uint8_t)(O(MM5_O_SPAWN, x) & 7u);
    O(MM5_O_VARA, x) = RD(0x96D4u + (k & 1u));
    mm5_speed_dir(m, x, (uint8_t)(k << 1), 8u);
    handler(m, x, 0x966Au);
    t2e_wait(m, x);
}

/* ---- type $31 and its shots $32 ($1C9C08-$1C9C89) --------------------------- */

/* $1C9C08: walks along its ledge (turning at a wall or the ledge's end);
 * every other time its animation comes round, three shots ($32) up. */
static void t31(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_FRAME, x) == 0u && O(MM5_O_TIMER, x) == 2u) {
        ++O(MM5_O_VARA, x);
        if (!(O(MM5_O_VARA, x) & 1u)) {
            R(0x0E) = 2u;
            R(0x0F) = x;
            for (;;) {
                y = free_y(m);
                if (m->carry) { break; }
                R(0x0408u + y) = 0xC7u;
                O(MM5_O_LIFE, y) = 1u;
                O(MM5_O_TYPE, y) = 0x32u;
                R(0x10) = (uint8_t)((O(MM5_O_DIR, x) & 1u) + 0x55u);
                mm5_spawn_offset(m, x, y, (uint8_t)(2u + R(0x0E)));
                R(0x0D) = y;
                mm5_speed_dir(m, R(0x0D), RD(0x9C7Du + R(0x0E)), 0x10u);
                x = R(0x0F);
                if ((int8_t)--R(0x0E) < 0) { break; }
            }
        }
    }
    y = 0x15u;                                         /* $9C5F */
    (void)mm5_fall(m, x, &y);
    y = (uint8_t)((uint8_t)(O(MM5_O_DIR, x) << 1) & 3u);
    if (R(0x0048u + y) & 0x10u) {
        if (!mm5_move_dir_x_probe(m, x, 0x16u)) { return; }
    }
    O(MM5_O_DIR, x) = (uint8_t)(O(MM5_O_DIR, x) ^ 3u);  /* $852F */
}

/* $1C9C80: a shot, up and along. */
static void t32(Mm5Machine *m, uint8_t x)
{
    mm5_move_up_alt(m, x);
    mm5_move_dir_x(m, x);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);
}

/* ---- type $13 and what it drops ($1C8DE5-$1C8E5E) --------------------------- */

/* $1C8E53: on its way again. */
static void t13_go(Mm5Machine *m, uint8_t x)
{
    mm5_move_dir_x(m, x);
}

/* $1C8DFE: over him: its drop at frame 7 (type $14 below it, a puff
 * beside), on at frame $0B. */
static void t13_drop(Mm5Machine *m, uint8_t x)
{
    uint8_t y;
    if (O(MM5_O_TIMER, x) != 2u) { return; }
    if (O(MM5_O_FRAME, x) == 7u) {
        y = free_y(m);                                 /* $8E1F */
        if (m->carry) { return; }
        O(MM5_O_TYPE, y) = 0x14u;
        mm5_spawn_at(m, x, y, 0x2Bu);
        R(0x0408u + y) = 0xC1u;
        O(MM5_O_LIFE, y) = 1u;
        O(MM5_O_YLO, y) = (uint8_t)(O(MM5_O_YLO, y) + 0x10u);
        O(MM5_O_YSFRAC, y) = 0xC0u;                    /* $FEA34 */
        O(MM5_O_YSPEED, y) = 0xFFu;
        y = free_y(m);
        if (m->carry) { return; }
        O(MM5_O_TYPE, y) = 1u;
        mm5_spawn_at(m, x, y, 0x2Au);
        return;
    }
    if (O(MM5_O_FRAME, x) != 0x0Bu) { return; }
    handler(m, x, 0x8E53u);
    mm5_anim_set(m, x, 0x29u);
}

/* $1C8DE5: flies along till within 8 of him. */
static void t13(Mm5Machine *m, uint8_t x)
{
    int c;
    mm5_move_dir_x(m, x);
    if (mm5_distance_to_player(m, x, &c) >= 8u) { return; }
    mm5_anim_set(m, x, 0x28u);
    handler(m, x, 0x8DFEu);
    t13_drop(m, x);
}

/* $1C8E57 (type $14): falls; landed, a burst. */
static void t14(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 7u;
    if (!mm5_fall(m, x, &y)) { return; }
    mm5_burst(m, x);
}

/* ---- type $17 ($1C8F5D): crawls along the ceiling, turning at its ends ----- */

/* $1C8F8D: a pause ($0468), then turned. */
static void t17_pause(Mm5Machine *m, uint8_t x)
{
    if (--O(MM5_O_VARA, x) != 0u) { return; }
    handler(m, x, 0x8F5Du);
    mm5_turn(m, x);
}

static void t17(Mm5Machine *m, uint8_t x)
{
    O(MM5_O_YSFRAC, x) = 1u;
    O(MM5_O_YSPEED, x) = 1u;
    (void)mm5_move_down_probe(m, x, 0x0Bu);
    if (R(0x0048u + (O(MM5_O_DIR, x) & 1u)) & 0x10u) {
        if (!mm5_move_dir_x_probe(m, x, 0x0Cu)) { return; }
    }
    O(MM5_O_VARA, x) = 0x1Eu;                           /* $8F7E */
    handler(m, x, 0x8F8Du);
    t17_pause(m, x);
}

/* ---- type $20 ($1C9264): hops at him; above, it drops on him ---------------- */

/* $1C9269: waiting ($0468), then a hop at him ($92A1). */
static void t20_hop(Mm5Machine *m, uint8_t x);

static void t20_wait_set(Mm5Machine *m, uint8_t x, uint8_t a)   /* $9330 */
{
    O(MM5_O_VARA, x) = a;
    handler(m, x, 0x9269u);
}

/* $1C931B: landed: its squash to frame 3, then a wait of $2A. */
static void t20_land(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_FRAME, x) != 3u || O(MM5_O_TIMER, x) != 4u) { return; }
    mm5_anim_set(m, x, 0x39u);
    t20_wait_set(m, x, 0x2Au);
}

static void t20_landed(Mm5Machine *m, uint8_t x)      /* $9307 */
{
    mm5_anim_set(m, x, 0x3Au);
    handler(m, x, 0x931Bu);
    mm5_sfx(m, 0x36u, x);
    t20_land(m, x);
}

/* $1C92CF: straight over him: a pause ($0480: a puff at 4), then down. */
static void t20_drop(Mm5Machine *m, uint8_t x)
{
    uint8_t a, y;
    O(MM5_O_TIMER, x) = 0u;
    a = O(MM5_O_VARB, x);
    if (a != 0u) {
        if (--O(MM5_O_VARB, x) != 0u) {
            if (a != 4u) { return; }
            y = free_y(m);
            if (m->carry) { return; }
            O(MM5_O_TYPE, y) = 1u;
            mm5_spawn_at(m, x, y, 0x3Bu);
            return;
        }
        O(MM5_O_YSFRAC, x) = 0u;                       /* $92F1 */
        O(MM5_O_YSPEED, x) = 4u;
    }
    O(MM5_O_TIMER, x) = 0u;                            /* $92FB */
    if (!mm5_move_down_probe(m, x, 0x0Fu)) { return; }
    t20_landed(m, x);
}

static void t20_hop(Mm5Machine *m, uint8_t x)         /* $92A1 */
{
    uint8_t y;
    if (mm5_angle_to_player(m, x) == 8u) {
        handler(m, x, 0x92CFu);
        O(MM5_O_VARB, x) = 0x0Au;
        return;
    }
    O(MM5_O_TIMER, x) = 0u;
    y = 0x0Fu;
    if (mm5_fall(m, x, &y)) { t20_landed(m, x); return; }
    if (mm5_move_dir_x_probe(m, x, 0x12u)) { mm5_turn(m, x); }
}

static void t20_wait(Mm5Machine *m, uint8_t x)        /* $9269 */
{
    if (O(MM5_O_VARA, x) != 0u) {
        O(MM5_O_TIMER, x) = 0u;
        if (--O(MM5_O_VARA, x) != 0u) { return; }
    }
    O(MM5_O_XSFRAC, x) = 0xC4u;                        /* $9278 */
    O(MM5_O_XSPEED, x) = 1u;
    O(MM5_O_YSFRAC, x) = 0xA8u;
    O(MM5_O_YSPEED, x) = 5u;
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    handler(m, x, 0x92A1u);
    O(MM5_O_FRAME, x) = 1u;
    t20_hop(m, x);
}

static void t20(Mm5Machine *m, uint8_t x)             /* $9264 */
{
    t20_wait_set(m, x, 0x3Cu);
    t20_wait(m, x);
}

/* ---- type $18 ($1DA43D): walks; shots count only from behind ---------------- */

static void t18(Mm5Machine *m, uint8_t x)
{
    if (O(MM5_O_ANIM, x) != 0x24u) {
        int turn = mm5_move_dir_x_probe(m, x, 0x18u);
        if (!turn) {
            (void)mm5_tiles_vertical(m, x, 0x20u);
            if (R(0x10) & 0x10u) { goto shots; }
        }
        mm5_anim_set(m, x, 0x24u);                     /* $A456: a wall or the ledge's end */
    }
    if (O(MM5_O_TIMER, x) == 4u) {                     /* $A45B */
        if (O(MM5_O_FRAME, x) == 2u) {
            mm5_turn(m, x);
        } else if (O(MM5_O_FRAME, x) == 4u) {
            mm5_anim_set(m, x, 0x23u);
        }
    }
shots:                                                 /* $A478 */
    R(0x0408u + x) = (uint8_t)(R(0x0408u + x) | 0x40u);
    if (mm5_shot_hits(m, x)) { return; }
    if ((O(MM5_O_DIR, R(0x10)) & 3u) == O(MM5_O_DIR, x)) { return; }
    R(0x0408u + x) = (uint8_t)(R(0x0408u + x) & 0xBFu);
}

/* ---- type $53 ($1DA2B9): hides till he is near, then jumps out ------------- */

/* $1DA30A: out: walks (a jump's fall), turning at walls. */
static void t53_walk(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0x13u;
    int c;
    if (!mm5_fall(m, x, &y)) { return; }
    c = mm5_move_dir_x_probe(m, x, 0x1Au);
    O(MM5_O_FLAGS, x) = (uint8_t)(O(MM5_O_FLAGS, x) & 0xDFu);   /* $8526 */
    if (c) { mm5_turn(m, x); }
}

/* $1DA2D7: coming out ($75): at frame 0 down 4 and hittable; at 2, out. */
static void t53_open(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    if (O(MM5_O_TIMER, x) != 4u) { return; }
    a = O(MM5_O_FRAME, x);
    if (a == 0u) {
        O(MM5_O_YLO, x) = (uint8_t)(O(MM5_O_YLO, x) + 4u);
        R(0x0408u + x) = 0xD1u;
        a = 0xD1u;
    }
    if (a != 2u) { return; }
    mm5_anim_set(m, x, 0x76u);
    handler(m, x, 0xA30Au);
    mm5_face_player(m, x);
    mm5_face_dir(m, x);
    t53_walk(m, x);
}

static void t53(Mm5Machine *m, uint8_t x)
{
    int c;
    if (mm5_distance_to_player(m, x, &c) >= 0x50u) { return; }
    if (mm5_vdistance_to_player(m, x, &c) >= 0x10u) { return; }
    mm5_anim_set(m, x, 0x75u);
    handler(m, x, 0xA2D7u);
}

/* ---- the dispatch ------------------------------------------------------------ */

typedef void (*Routine)(Mm5Machine *m, uint8_t x);
static const struct { uint8_t bank; uint16_t addr; Routine fn; } k_at[] = {
    { 0x1Cu, 0x8A65u, t10_start },
    { 0x1Cu, 0x8AC2u, t10_run },
    { 0x1Cu, 0x8B12u, t11_ride },
    { 0x1Cu, 0x8B42u, t11_fall },
    { 0x1Du, 0xA7BEu, t26_wait },
    { 0x1Du, 0xA7DDu, t26_fall },
    { 0x1Du, 0xAB13u, t67 },
    { 0x1Cu, 0x8E61u, t2a_watch },
    { 0x1Cu, 0x8ECFu, t2a_pose },
    { 0x1Cu, 0x8EE5u, t2a_after },
    { 0x1Cu, 0x8F13u, t2d_grow },
    { 0x1Cu, 0x8F36u, t2d_held },
    { 0x1Cu, 0x8F59u, t2d_fly },
    { 0x1Cu, 0x9649u, t2e_start },
    { 0x1Cu, 0x966Au, t2e_wait },
    { 0x1Cu, 0x9683u, t2e_go },
    { 0x1Cu, 0x96D0u, t2e_fall },
    { 0x1Cu, 0x9C08u, t31 },
    { 0x1Cu, 0x9C80u, t32 },
    { 0x1Cu, 0x8DE5u, t13 },
    { 0x1Cu, 0x8DFEu, t13_drop },
    { 0x1Cu, 0x8E53u, t13_go },
    { 0x1Cu, 0x8E57u, t14 },
    { 0x1Cu, 0x8F5Du, t17 },
    { 0x1Cu, 0x8F8Du, t17_pause },
    { 0x1Cu, 0x9264u, t20 },
    { 0x1Cu, 0x9269u, t20_wait },
    { 0x1Cu, 0x92A1u, t20_hop },
    { 0x1Cu, 0x92CFu, t20_drop },
    { 0x1Cu, 0x931Bu, t20_land },
    { 0x1Du, 0xA43Du, t18 },
    { 0x1Du, 0xA2B9u, t53 },
    { 0x1Du, 0xA2D7u, t53_open },
    { 0x1Du, 0xA30Au, t53_walk },
};

int mm5_crystal_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h)
{
    unsigned i;
    for (i = 0u; i < sizeof k_at / sizeof k_at[0]; ++i) {
        if (k_at[i].bank == bank && k_at[i].addr == h) {
            k_at[i].fn(m, x);
            return 0;
        }
    }
    return -1;
}
