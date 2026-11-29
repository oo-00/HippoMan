/* mm4_enemies_dive.c -- the enemies of Dive Man's stage ($22 = 6) and
 * Dive Man, transcribed from banks $3A/$3B/$3D and $38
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

/* ---- types $6B/$6C: the water that rises and falls ($3DAF2B) -------------------------------- */

/* $AF78: the scroll's Y from its height, $013E the water's line (the
 * probes' $D61A, the split), kept at Mega Man's X. */
static void water_scroll(Mm4Machine *m, uint8_t x, int moved)
{
    uint8_t a;
    if (moved) {
        a = R(O_Y + x);
        R(0xFA) = a;
        R(0xFD) = a != 0u ? 2u : 0u;
    }
    a = R(O_Y + x);                                    /* $AF87 */
    if (a != 0u) {
        unsigned s = (unsigned)a + 0x10u;
        a = (uint8_t)(((uint8_t)s ^ 0xFFu) + 1u + (s >> 8));
    }
    R(0x013E) = (uint8_t)(a + 0x10u);
    R(O_X + x) = R(O_X);
    R(O_XHI + x) = R(O_XHI);
}

static void water(Mm4Machine *m, uint8_t x)
{
    R(0x1C) = 0x1Eu;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xAF3Fu);
    water_scroll(m, x, 1);
}

/* $AF3F: the split on ($F0 = 5, line $78); up and down every $90 frames. */
static void water_move(Mm4Machine *m, uint8_t x)
{
    if (R(0xF0) == 0u) {
        if (R(0x1B) != 0u) { water_scroll(m, x, 0); return; }
        R(0xF1) = 0x78u;
        R(0xF0) = 5u;
        R(O_DIR + x) = 8u;
        R(O_V0 + x) = 0x90u;
        R(O_VYSUB + x) = 0x80u;
        R(O_VY + x) = 0u;
    }
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) == 0u) {
        R(O_DIR + x) ^= 0x0Cu;
        R(O_V0 + x) = 0x90u;
    }
    water_scroll(m, x, 1);
}

/* ---- type $52: the whale, the mid-boss ($3DAAAF) -------------------------------------------- */

/* $AAAF: it comes down to $6F; at frame 3 awake: slots 20-22 shown, its
 * palette ($ACFD), the split ($F0 = 2), $AB28. */
static void whale(Mm4Machine *m, uint8_t x)
{
    int i;
    if (R(O_FRAME + x) == 0u) {
        (void)mm4_move_y_free(m, x);
        if (R(O_Y + x) > 0x6Fu) {
            R(O_Y + x) = 0x6Fu;
            ++R(O_FRAME + x);
        }
        R(O_TIMER + x) = 0u;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    mm4_anim_set(m, x, 0x80u);
    for (i = 2; i >= 0; --i) { R(0x053Cu + (unsigned)i) &= 0xFBu; }
    for (i = 7; i >= 0; --i) {
        R(0x0608u + (unsigned)i) = RD(0xACFDu + (unsigned)i);
        R(0x0628u + (unsigned)i) = RD(0xACFDu + (unsigned)i);
    }
    R(0x18) = 0xFFu;
    set_routine(m, x, 0xAB28u);
    R(O_VYSUB + x) = 0x20u;
    R(O_VY + x) = 0u;
    R(O_VXSUB + x) = 0x80u;
    R(O_VX + x) = 0u;
    R(O_DIR + x) = 9u;
    R(O_V0 + x) = 0x80u;
    R(O_V1 + x) = 0x3Cu;
    R(0xF1) = 0x40u;
    R(0xF0) = 2u;
}

/* $AB98: a torpedo (type $53) from its mouth. */
static void whale_torpedo(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_V2 + x) = 0u;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_V1 + x) = 0x3Cu;
    R(0x10) = 0x3Bu;
    mm4_spawn_offset(m, x, y, 0x8Au);
    R(O_VXSUB + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_VX + y) = 4u;
    R(O_TYPE + y) = 0x53u;
    R(O_DIR + y) = 2u;
    R(O_BOX + y) = 0x80u;
    R(O_V0 + y) = 4u;
    R(O_V1 + y) = 0x0Cu;
}

/* $ABDF: a mine (type $54) blown up out of its spout (type $80). */
static void whale_mine(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_V2 + x) = 1u;
    R(O_V3 + x) = 0u;
    R(O_V1 + x) = 0xFFu;
    R(0x10) = 0x3Cu;
    mm4_spawn_offset(m, x, y, 0x8Du);
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    R(O_TYPE + y) = 0x54u;
    R(O_BOX + y) = 0x8Eu;
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_spawn_at(m, x, y, 0x82u);
    R(O_TYPE + y) = 0x80u;
    R(O_BOX + y) = 0u;
    R(O_V4 + x) = y;
}

/* $AB28: floating up and down (every 128 frames), its spout's slots with
 * it, the split under it; after a mine, the current carries Mega Man
 * (left half); every 60 frames by the random number (c: the split's SBC
 * carry) a torpedo, or after five a mine. */
static void whale_swim(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_V2 + x) != 0u) {
        if (R(O_X) < 0x80u) { mm4_carry_player(m, x); }
    } else {
        mm4_move_dir_y_free(m, x);
    }
    R(0x038E) = R(O_Y + x);                            /* $AB3D */
    R(0x038D) = R(O_Y + x);
    R(0x038C) = R(O_Y + x);
    c = R(O_Y + x) >= 0x2Du;
    R(0xF1) = (uint8_t)(R(O_Y + x) - 0x2Du);
    if (--R(O_V0 + x) == 0u) {
        R(O_V0 + x) = 0x80u;
        R(O_DIR + x) ^= 0x0Cu;
    }
    if (R(O_V1 + x) != 0u) {
        uint8_t y;
        if (--R(O_V1 + x) != 0u) { return; }
        y = R(O_V4 + x);
        if (y != 0u) { mm4_slot_clear(m, y); }
        return;
    }
    R(O_V4 + x) = 0u;                                  /* $AB73 */
    R(0xE5) = (uint8_t)(R(0xE4) + R(0xE5) + (c ? 1u : 0u));
    if ((R(0xE5) & 3u) != 0u) {
        if (R(O_V2 + x) != 0u) {
            R(O_V3 + x) = 0u;                          /* $AB93 */
            whale_torpedo(m, x);
            return;
        }
        if (++R(O_V3 + x) == 5u) { whale_mine(m, x); return; }
        whale_torpedo(m, x);
        return;
    }
    if (R(O_V2 + x) != 0u) {                           /* $ABDA */
        R(O_V3 + x) = 0u;
        whale_torpedo(m, x);
        return;
    }
    whale_mine(m, x);
}

/* $AC29 (type $53): the torpedo: every 5 frames a step toward Mega Man
 * (below the level only), speed set 8 ($FD17), its animation ($ACFC). */
static void torpedo(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) == 0u) {
        uint8_t a = mm4_aim_player(m, x), y;
        if (a >= 9u && a != R(O_V1 + x)) {
            if (a < R(O_V1 + x)) { --R(O_V1 + x); }
            else { ++R(O_V1 + x); }
        }
        mm4_way_speed(m, x, R(O_V1 + x), 8u);
        y = R(O_V1 + x);
        R(O_DIR + x) = RD(0xF796u + y);
        mm4_anim_set(m, x, RD(0xACFCu + y));
        R(O_V0 + x) = 5u;
    }
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    --R(O_V0 + x);
}

/* $AC6A (type $54): the mine rises off the top; then four fall from
 * there across the screen ($ACE7: 10 frames hidden, then falling). */
static void mine(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) == 0u) { return; }
    mm4_anim_set(m, x, 0x8Eu);
    R(O_Y + x) = 0u;
    R(O_YHI + x) = 0u;
    R(O_FLAGS + x) |= 4u;
    R(O_X + x) = 0x14u;
    R(0x03) = 0x14u;
    set_routine(m, x, 0xACE7u);
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 1u;
    R(O_V0 + x) = 0x0Au;
    R(0x02) = 3u;
    do {
        if (mm4_free_slot_y(m, &y)) { return; }
        mm4_spawn_at(m, x, y, 0x8Eu);
        R(0x03) = (uint8_t)(R(0x03) + 0x28u);
        R(O_X + y) = R(0x03);
        R(O_TYPE + y) = 0x54u;
        R(O_BOX + y) = 0x8Eu;
        set_routine(m, y, 0xACE7u);
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 1u;
        R(O_V0 + y) = 0x0Au;
    } while (--R(0x02) != 0u);
}

static void mine_fall(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_FLAGS + x) &= 0xFBu;
    }
    mm4_add_vy(m, x);
}

/* ---- type $5F: the spike that rises ($3BA952) ------------------------------------------------ */

/* $A958: Mega Man within 64 px: up it goes (probe $1F; a ceiling: down),
 * back to where it was. */
static void riser_wait(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_x(m, x, &c) >= 0x40u) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 2u;
    set_routine(m, x, 0xA978u);
    R(O_DIR + x) = 4u;
    if (mm4_move_dir_y(m, x, 0x1Fu)) {
        R(O_DIR + x) = 8u;
        R(O_VY + x) = 1u;
        return;
    }
    if (R(O_DIR + x) & 4u) { return; }
    if (R(O_V0 + x) < R(O_Y + x)) { return; }
    R(O_Y + x) = R(O_V0 + x);
    set_routine(m, x, 0xA958u);
}

static void riser_move(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_dir_y(m, x, 0x1Fu)) {
        R(O_DIR + x) = 8u;
        R(O_VY + x) = 1u;
        return;
    }
    if (R(O_DIR + x) & 4u) { return; }
    if (R(O_V0 + x) < R(O_Y + x)) { return; }
    R(O_Y + x) = R(O_V0 + x);
    set_routine(m, x, 0xA958u);
}

static void riser(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = R(O_Y + x);
    riser_wait(m, x);
}

/* ---- type $65: the frog that swims ($3BA729) ------------------------------------------------ */

/* $A8F1: its bubbles (type $66), $78 and $28 frames apart. */
static void frog_bubbles(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V2 + x) != 0u) {
        --R(O_V2 + x);
        return;
    }
    R(O_V2 + x) = RD(0xA93Du + (R(O_V1 + x) & 1u));
    ++R(O_V1 + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x66u;
    R(O_BOX + y) = 0u;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x42u);
    mm4_spawn_offset(m, x, y, 0x7Eu);
    R(O_FLAGS + y) &= 0xBFu;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 1u;
}

/* $A870: its fall in water (gravity $15), held under the water's line
 * ($013E; not in stage $0C) unless in water ($60); carry: landed. */
static int frog_fall(Mm4Machine *m, uint8_t x, uint8_t y)
{
    int c;
    uint8_t a;
    R(0x99) = 0x15u;
    c = mm4_move_vertical(m, x, y);
    if (R(0x22) != 0x0Cu && R(0x013E) >= R(O_Y + x)) {
        a = R(0x013E);
    } else {
        if (R(0x10) == 0x60u) { goto out; }
        a = R(O_Y + x);
    }
    R(O_Y + x) = a;
    R(O_V4 + x) = 0xFFu;
    if (!(R(O_VY + x) & 0x80u)) { mm4_fall_speed(m, x); }
out:
    R(0x99) = 0x40u;
    return c;
}

/* $A8B5: a swim stroke: 2.95 up, across by the random number ($A8E9/$A8ED;
 * c the carry in), facing Mega Man ($A762). */
static void frog_stroke(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    R(O_VYSUB + x) = 0x95u;
    R(O_VY + x) = 2u;
    R(0xE5) = (uint8_t)(R(0xE7) - R(0xE5) - (c ? 0u : 1u));
    y = (uint8_t)(R(0xE5) & 3u);
    R(O_VXSUB + x) = RD(0xA8E9u + y);
    R(O_VX + x) = RD(0xA8EDu + y);
    set_routine(m, x, 0xA762u);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    mm4_anim_set(m, x, 0x7Du);
}

/* $A729: hidden; Mega Man within 64 px: up (frame 3: 8 px higher, a stroke). */
static void frog(Mm4Machine *m, uint8_t x)
{
    int c;
    frog_bubbles(m, x);
    if (R(O_FRAME + x) == 0u) {
        R(O_TIMER + x) = 0u;
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        if (mm4_dist_x(m, x, &c) >= 0x40u) { return; }
        ++R(O_FRAME + x);
        R(O_BOX + x) = 0xD1u;
        return;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    c = R(O_Y + x) >= 8u;
    R(O_Y + x) = (uint8_t)(R(O_Y + x) - 8u);
    R(O_V0 + x) = 0x0Cu;
    frog_stroke(m, x, c);
}

/* $A805: on the floor (animation $9F: sitting $40 frames then hiding,
 * $A729); else after $0C frames another stroke, the fall ($A821). */
static void frog_floor(Mm4Machine *m, uint8_t x)
{
    int c;
    frog_bubbles(m, x);
    if (R(O_ANIM + x) == 0x9Fu) {
        if (R(O_V3 + x) != 0u) {
            R(O_TIMER + x) = 0u;
            if (--R(O_V3 + x) != 0u) { return; }
            set_routine(m, x, 0xA729u);
            R(O_V4 + x) = 0u;
            mm4_anim_set(m, x, 0x7Cu);
            return;
        }
        if (R(O_FRAME + x) != 3u) { return; }
        R(O_V3 + x) = 0x40u;
        R(O_BOX + x) = 0xA0u;
        return;
    }
    c = R(O_ANIM + x) >= 0x9Fu;                        /* the CMP's carry */
    R(O_TIMER + x) = 0u;
    if (!(R(O_V4 + x) & 0x80u) && --R(O_V0 + x) == 0u) {
        unsigned s;
        R(O_V0 + x) = 0x20u;                           /* $A8A5 */
        s = (unsigned)R(0xE6) + R(0xE7) + (c ? 1u : 0u);
        R(0xE7) = (uint8_t)s;
        if ((R(0xE7) & 1u) != 0u) { return; }
        frog_stroke(m, x, s > 0xFFu);
        return;
    }
    if (!frog_fall(m, x, 0x26u)) {                     /* $A821 */
        (void)mm4_move_dir_x(m, x, 0x2Eu);
        return;
    }
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + 8u);
    mm4_anim_set(m, x, 0x9Fu);
}

/* $A762: swimming (animation $7D; $7C: at frame 3 back to $7D): after
 * $0C frames three shots ($A5FE, fewer than six out); rising, it moves
 * (probe $2E); falling onto the floor it sits ($A7E5), else a new stroke
 * wait ($A805). */
static void frog_swim(Mm4Machine *m, uint8_t x)
{
    frog_bubbles(m, x);
    if (R(O_ANIM + x) == 0x7Cu) {
        if (R(O_FRAME + x) != 3u) { return; }
        mm4_anim_set(m, x, 0x7Du);
        return;
    }
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) == 0u) {
        uint8_t y;
        R(0x00) = 0u;
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_TYPE + y) == 0x51u) { ++R(0x00); }
        }
        if (R(0x00) < 6u) {
            R(0x0E) = 2u;
            R(0x0F) = x;
            mm4_turret_shots(m, x);
        }
    }
    (void)frog_fall(m, x, 0x26u);                      /* $A7A1 */
    if (!(R(O_VY + x) & 0x80u)) {
        (void)mm4_move_dir_x(m, x, 0x2Eu);
        return;
    }
    if (R(0x10) & 0x10u) {
        set_routine(m, x, 0xA7E5u);
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 0u;
        mm4_anim_set(m, x, 0x9Fu);
        return;
    }
    set_routine(m, x, 0xA805u);
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
    R(O_V0 + x) = 0x0Cu;
}

/* $A7E5: landing; landed, $A805. */
static void frog_land(Mm4Machine *m, uint8_t x)
{
    frog_bubbles(m, x);
    if (R(O_FRAME + x) == 3u) { R(O_TIMER + x) = 0u; }
    if (!frog_fall(m, x, 0x0Eu)) { return; }
    set_routine(m, x, 0xA805u);
    frog_floor(m, x);
}

/* $A93F (type $66): a bubble rises (probe $23) while in water, on screen. */
static void bubble(Mm4Machine *m, uint8_t x)
{
    (void)mm4_move_up(m, x, 0x23u);
    if (R(0x10) == 0x60u && R(O_YHI + x) == 0u) { return; }
    mm4_slot_gone(m, x);
}

/* ---- type $91: the shrimp ($3BB0D9) --------------------------------------------------------- */

/* $B152: speed and animation Y ($B170-$B190). */
static void shrimp_speed(Mm4Machine *m, uint8_t x, uint8_t y)
{
    R(O_VXSUB + x) = RD(0xB178u + y);
    R(O_VX + x) = RD(0xB180u + y);
    R(O_VYSUB + x) = RD(0xB188u + y);
    R(O_VY + x) = RD(0xB190u + y);
    mm4_anim_set(m, x, RD(0xB170u + y));
}

/* $B121: kept under the water's line; moving; after $30 frames level. */
static void shrimp_swim(Mm4Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(0x013E) + 8u);
    if (a >= R(O_Y + x)) {
        R(O_Y + x) = a;
        mm4_anim_set(m, x, 0x66u);
    }
    mm4_move_dir_y_free(m, x);                         /* $B134 */
    mm4_move_dir_x_free(m, x);
    if (R(O_V0 + x) == 0u || --R(O_V0 + x) != 0u) { return; }
    R(O_DIR + x) &= 3u;
    shrimp_speed(m, x, 4u);
}

/* $B0D9: drifting (facing Mega Man while his $0498 is 0 -- the ROM reads
 * slot 0's); after $30 frames it darts at him ($B121). */
static void shrimp(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_move_dir_y_free(m, x);
    mm4_move_dir_x_free(m, x);
    if (R(0x0498) == 0u) {
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
    }
    if (++R(O_V2 + x) != 0x30u) { return; }
    set_routine(m, x, 0xB121u);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    y = mm4_aim_player(m, x);
    R(0x00) = (uint8_t)(y & 7u);
    R(O_DIR + x) = (uint8_t)((RD(0xF796u + y) & 0xFCu) | R(O_DIR + x));
    R(O_V0 + x) = 0x30u;
    shrimp_speed(m, x, R(0x00));
    shrimp_swim(m, x);
}

/* ---- type $B6: the jellyfish ($3BB6E5) ------------------------------------------------------ */

/* $B703: up and down (64 frames each, 30 frames' pause); Mega Man near
 * (64 px both ways) for 64 frames, by the random number it bursts
 * ($B761: animation $A8, then type $83). */
static void jelly_go(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_y(m, x, &c) >= 0x40u) { goto reset; }
    if (mm4_dist_x(m, x, &c) >= 0x40u) { goto move; }
    if (R(O_V2 + x) == 0u) { goto reset; }
    if (--R(O_V2 + x) != 0u) { goto move; }
    if (((R(0xE5) + R(0xE6)) & 1u) != 0u) { goto reset; }   /* the carry clear (the CMP #$40) */
    set_routine(m, x, 0xB761u);
    R(O_V0 + x) = 0x40u;
    mm4_anim_set(m, x, 0xA8u);
    return;
reset:
    R(O_V2 + x) = 0x40u;
move:                                                  /* $B73C */
    if (R(O_V1 + x) != 0u) {
        if (--R(O_V1 + x) != 0u) { return; }
        R(O_V0 + x) = 0x40u;
        R(O_DIR + x) ^= 0x0Cu;
    }
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) == 0u) { R(O_V1 + x) = 0x1Eu; }
}

static void jelly(Mm4Machine *m, uint8_t x)
{
    R(O_VYSUB + x) = 0x40u;
    R(O_VY + x) = 0u;
    R(O_DIR + x) = 8u;
    R(O_V0 + x) = 0x40u;
    set_routine(m, x, 0xB703u);
    jelly_go(m, x);
}

static void jelly_burst(Mm4Machine *m, uint8_t x)
{
    if (--R(O_V0 + x) != 0u) { return; }
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    mm4_slot_gone(m, x);
    R(O_TYPE + x) = 0x83u;
    R(O_BOX + x) = 0x94u;
    mm4_anim_set(m, x, 0x62u);
}

/* ---- Dive Man (type $7C, $38AEC6) --------------------------------------------------------- */

/* $AF0C: the charge's wind-up ($AF94, animation $1E). */
static void dive_charge(Mm4Machine *m, uint8_t x)
{
    ++R(O_V3 + x);
    R(O_V2 + x) = 0u;
    set_routine(m, x, 0xAF94u);
    R(O_BOX + x) = 0xC2u;
    mm4_anim_set(m, x, 0x1Eu);
}

/* $AFBF: resting ($AEC9), facing Mega Man. */
static void dive_rest(Mm4Machine *m, uint8_t x)
{
    R(O_BOX + x) = 0xE4u;
    set_routine(m, x, 0xAEC9u);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
}

/* $AEC9: rested: missiles ($AF29: fewer than two out; not three times
 * running, and only far off unless charged thrice), else a charge. */
static void dive_wait(Mm4Machine *m, uint8_t x)
{
    int c;
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_V2 + x) == 3u) { dive_charge(m, x); return; }
    if (R(O_V3 + x) != 3u && mm4_dist_x(m, x, &c) < 0x50u) { dive_charge(m, x); return; }
    R(0x01) = 0x7Du;
    {
        uint8_t y;
        R(0x00) = 0u;
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_TYPE + y) != 0u && R(O_TYPE + y) == R(0x01)) { ++R(0x00); }
        }
        if (R(0x00) >= 2u) { dive_charge(m, x); return; }
    }
    ++R(O_V2 + x);
    R(O_V3 + x) = 0u;
    set_routine(m, x, 0xAF29u);
    R(O_V1 + x) = 1u;
    mm4_anim_set(m, x, 0x1Du);
}

/* $AF29: a missile (type $7D) at frame 2, rest at 4 (after the second). */
static void dive_missiles(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_anim_set(m, x, 0x1Du);
    }
    if (R(O_FRAME + x) == 4u) {
        mm4_anim_set(m, x, 0x24u);
        R(O_V0 + x) = 0x1Eu;
        if (R(O_V1 + x) != 0u) { dive_rest(m, x); return; }
        ++R(O_V1 + x);
        return;
    }
    if (R(O_FRAME + x) != 2u) { return; }
    ++R(O_FRAME + x);
    if (mm4_free_slot_y(m, &y)) { return; }
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x2Du);
    mm4_spawn_offset(m, x, y, 0x1Fu);
    R(O_TYPE + y) = 0x7Du;
    R(O_BOX + y) = 0xCEu;
    R(O_HP + y) = 1u;
    R(O_V0 + y) = 0u;
    R(O_V3 + y) = (uint8_t)((R(O_DIR + x) << 2) | 4u);
    R(O_V4 + y) = 0xFFu;
}

/* $AF94: the charge: at frame 6 of $1E, off (animation $26) for (the
 * distance + $10) / 4 frames (a wall stops it: $28); then rest. */
static void dive_run(Mm4Machine *m, uint8_t x)
{
    int c;
    uint8_t a = R(O_ANIM + x);
    if (a == 0x26u) {
        if (--R(O_V1 + x) != 0u && !mm4_move_dir_x(m, x, 0x0Cu)) { return; }
        mm4_anim_set(m, x, 0x28u);
        return;
    }
    if (a == 0x1Eu) {
        if (R(O_FRAME + x) != 6u) { return; }
        R(O_X + x) = (uint8_t)(R(O_X + x) + RD(0xAFFCu + (R(O_DIR + x) & 1u)));
        mm4_anim_set(m, x, 0x26u);
        R(O_V1 + x) = (uint8_t)((uint8_t)(mm4_dist_x(m, x, &c) + 0x10u) >> 2);
        return;
    }
    if (R(O_FRAME + x) == 0u) { return; }
    mm4_anim_set(m, x, 0x24u);
    R(O_V0 + x) = 0x1Eu;
    dive_rest(m, x);
}

/* $AFFE (type $7D): his missile: every 5 frames of its time a step at Mega
 * Man ($F7A6, animation $B035, speed set 0); gone off the screen. */
static void dive_missile(Mm4Machine *m, uint8_t x)
{
    if (R(O_V4 + x) != 0u) {
        --R(O_V4 + x);
        if (R(O_V0 + x) == 0u) {
            uint8_t y;
            (void)mm4_steer_player(m, x, NULL);
            y = R(O_V3 + x);
            mm4_anim_set(m, x, RD(0xB035u + y));
            R(0x10) = 0u;
            mm4_way_speed(m, x, y, 0u);
            R(O_V0 + x) = 5u;
        }
        --R(O_V0 + x);
    }
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

int mm4_routine_dive(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    (void)c;
    switch (key) {
    case 0x3DAF2Bu: water(m, x); return 1;
    case 0x3DAF3Fu: water_move(m, x); return 1;
    case 0x3DAFA6u: R(O_Y + x) = (uint8_t)(R(0x013E) + 8u); return 1;   /* type $CF */
    case 0x3DAFB0u: R(O_Y + x) = R(0x013E); return 1;                  /* type $6F */
    case 0x3DAAAFu: whale(m, x); return 1;
    case 0x3DAB28u: whale_swim(m, x); return 1;
    case 0x3DAC29u: torpedo(m, x); return 1;
    case 0x3DAC6Au: mine(m, x); return 1;
    case 0x3DACE7u: mine_fall(m, x); return 1;
    case 0x3DACFCu: return 1;                                /* type $55: an RTS */
    case 0x3BA952u: riser(m, x); return 1;
    case 0x3BA958u: riser_wait(m, x); return 1;
    case 0x3BA978u: riser_move(m, x); return 1;
    case 0x3BA729u: frog(m, x); return 1;
    case 0x3BA762u: frog_swim(m, x); return 1;
    case 0x3BA7E5u: frog_land(m, x); return 1;
    case 0x3BA805u: frog_floor(m, x); return 1;
    case 0x3BA93Fu: bubble(m, x); return 1;
    case 0x3BB0D9u: shrimp(m, x); return 1;
    case 0x3BB121u: shrimp_swim(m, x); return 1;
    case 0x3BB6E5u: jelly(m, x); return 1;
    case 0x3BB703u: jelly_go(m, x); return 1;
    case 0x3BB761u: jelly_burst(m, x); return 1;
    case 0x38AEC6u: dive_charge(m, x); return 1;
    case 0x38AEC9u: dive_wait(m, x); return 1;
    case 0x38AF29u: dive_missiles(m, x); return 1;
    case 0x38AF94u: dive_run(m, x); return 1;
    case 0x38AFFEu: dive_missile(m, x); return 1;
    default: return 0;
    }
}
