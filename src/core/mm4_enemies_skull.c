/* mm4_enemies_skull.c -- the enemies of Skull Man's stage ($22 = 7) and
 * Skull Man, transcribed from banks $3B and $38 (docs/MM456_PORT_PLAN.md,
 * P5). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define O_TYPE    0x0300u
#define O_X       0x0330u
#define O_XHI     0x0348u
#define O_Y       0x0378u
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

/* ---- type $3E: the skull turret ($3BA0DC) --------------------------------------------------- */

/* $A0DC: every $A185 frames (the random number, the dispatch's carry c),
 * Mega Man level with it (32 px) and fewer than three out: it opens, and
 * at frame 2 a bouncing shot (type $3F); past it, closed. */
static void skull_turret(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t a, y;
    if (R(O_FRAME + x) == 0u) {
        R(O_TIMER + x) = 0u;
        if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
        R(0xE6) = (uint8_t)(R(0xE4) + R(0xE6) + (c ? 1u : 0u));
        R(O_V0 + x) = RD(0xA185u + (R(0xE6) & 7u));
        if (mm4_dist_y(m, x, &c) >= 0x20u) { return; }
        R(0x00) = 0u;
        for (y = 0x17u; y != 7u; --y) {
            if (R(O_RHI + y) != 0u && R(O_TYPE + y) == 0x3Fu) { ++R(0x00); }
        }
        if (R(0x00) >= 3u) { return; }
        ++R(O_FRAME + x);
    }
    a = R(O_FRAME + x);                                /* $A12B */
    if (a < 2u) { return; }
    if (a != 2u) {
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_TIMER + x) != 3u) { return; }
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x3Fu;
    R(O_BOX + y) = 0xCEu;
    R(O_HP + y) = 1u;
    R(O_VYSUB + y) = 0x6Au;
    R(O_VXSUB + y) = 0x6Au;
    R(O_VY + y) = 1u;
    R(O_VX + y) = 1u;
    a = (R(O_FLAGS + x) & 0x40u) ? 9u : 0x0Au;
    R(O_DIR + y) = a;
    R(0x10) = (uint8_t)((a & 1u) + 0x29u);
    mm4_spawn_offset(m, x, y, 0x65u);
}

/* $A18D (type $3F): the shot bounces off floors and ceilings (probe $16)
 * and walls ($20), a little faster each time up to 5 px. */
static void skull_shot(Mm4Machine *m, uint8_t x)
{
    unsigned s;
    if (R(O_ANIM + x) == 0x66u && R(O_FRAME + x) != 0u) { mm4_anim_set(m, x, 0x65u); }
    if (mm4_move_dir_y(m, x, 0x16u)) {
        mm4_anim_set(m, x, 0x66u);
        R(O_DIR + x) ^= 0x0Cu;
    } else {
        if (!mm4_move_dir_x(m, x, 0x20u)) { return; }
        mm4_turn(m, x);
    }
    if (R(O_VX + x) >= 5u) { return; }                 /* $A1BF */
    s = (unsigned)R(O_VXSUB + x) + 0x66u;
    R(O_VXSUB + x) = (uint8_t)s;
    R(O_VYSUB + x) = (uint8_t)s;
    R(O_VX + x) = (uint8_t)(R(O_VX + x) + (s >> 8));
    R(O_VY + x) = R(O_VX + x);
}

/* ---- type $62: the one that ducks ($3BAACC) ----------------------------------------------- */

/* $AACC: never killed (energy 3 each frame); hit, it ducks ($AB70); else
 * every 64 frames it stands and at frame 4 throws (type $63: far by the
 * distance, $ABB6-$ABCA). */
static void ducker(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    int c;
    R(O_HP + x) = 3u;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (!mm4_shot_hits(m, x)) {
        set_routine(m, x, 0xAB70u);
        mm4_anim_set(m, x, 0x95u);
        return;
    }
    if (R(O_FRAME + x) == 0u) {
        if (R(O_V0 + x) == 0u) { R(O_V0 + x) = 0x40u; return; }
        if (--R(O_V0 + x) == 0u) { ++R(O_FRAME + x); return; }
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_TIMER + x) != 3u) { return; }
    if (R(O_FRAME + x) == 8u) {
        R(O_FRAME + x) = 0u;
        R(O_TIMER + x) = 0u;
        R(O_V0 + x) = 0x40u;
        return;
    }
    if (R(O_FRAME + x) != 4u) { return; }
    {
        uint8_t d = mm4_dist_x(m, x, &c);
        for (i = 4u; i != 0u; --i) {
            if (d >= RD(0xABB6u + i)) { break; }
        }
    }
    R(0x0E) = i;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x63u;
    R(O_BOX + y) = 0x8Fu;
    R(O_DIR + y) = R(O_DIR + x);
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x3Du);
    mm4_spawn_offset(m, x, y, 0x96u);
    i = R(0x0E);
    R(O_VXSUB + y) = RD(0xABBBu + i);
    R(O_VX + y) = RD(0xABC0u + i);
    R(O_VYSUB + y) = RD(0xABC5u + i);
    R(O_VY + y) = RD(0xABCAu + i);
}

/* $AB70: ducked (no box at frame 2, 64 frames), up again at frame $0B. */
static void ducker_down(Mm4Machine *m, uint8_t x)
{
    R(O_HP + x) = 3u;
    if (R(O_V1 + x) != 0u) {
        if (--R(O_V1 + x) != 0u) { R(O_TIMER + x) = 0u; return; }
        ++R(O_FRAME + x);
    }
    R(O_BOX + x) = 0x8Du;
    if (R(O_FRAME + x) == 2u) {
        R(O_BOX + x) = 0u;
        R(O_V1 + x) = 0x40u;
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_FRAME + x) != 0x0Bu) { return; }
    R(O_BOX + x) = 0xCDu;
    set_routine(m, x, 0xAACCu);
    mm4_anim_set(m, x, 0x94u);
}

/* ---- type $69: the gunner behind a shield ($3BAC95) ---------------------------------------- */

/* $AC95: the shield ($A436); Mega Man in front: it aims ($ACD9, animation
 * $73), at frame 8 a shot (type $6A, far by the distance: $AD5E-$AD67),
 * at 9 back for 64 frames. */
static void gunner(Mm4Machine *m, uint8_t x)
{
    unsigned lo, hi;
    mm4_shield_hit(m, x);
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    if (R(O_FLAGS + x) & 0x40u) {
        lo = (unsigned)R(O_X) - R(O_X + x);
        hi = (unsigned)R(O_XHI) - R(O_XHI + x) - ((lo >> 8) & 1u);
    } else {
        lo = (unsigned)R(O_X + x) - R(O_X);
        hi = (unsigned)R(O_XHI + x) - R(O_XHI) - ((lo >> 8) & 1u);
    }
    if (hi <= 0xFFu) { return; }
    set_routine(m, x, 0xACD9u);
    mm4_anim_set(m, x, 0x73u);
}

static void gunner_aim(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    int c;
    mm4_shield_hit(m, x);
    if (R(O_TIMER + x) != 5u) { return; }
    if (R(O_FRAME + x) == 9u) {
        R(O_V0 + x) = 0x40u;
        set_routine(m, x, 0xAC95u);
        mm4_anim_set(m, x, 0x72u);
        return;
    }
    if (R(O_FRAME + x) != 8u) { return; }
    {
        uint8_t d = mm4_dist_x(m, x, &c);
        i = 0u;
        if (d < 0x40u) {
            ++i;
            if (d < 0x30u) { ++i; }
        }
    }
    R(0x0E) = i;
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0x6Au;
    R(O_BOX + y) = 0x8Fu;
    R(O_VXSUB + y) = RD(0xAD5Eu + i);
    R(O_VX + y) = RD(0xAD61u + i);
    R(O_VYSUB + y) = RD(0xAD64u + i);
    R(O_VY + y) = RD(0xAD67u + i);
    R(O_DIR + y) = 1u;
    R(0x10) = 0x45u;
    if (R(O_FLAGS + x) & 0x40u) {
        R(O_DIR + y) = 2u;
        R(0x10) = 0x44u;
    }
    mm4_spawn_offset(m, x, y, 0x18u);
}

/* ---- type $68 ($3BAC51) --------------------------------------------------------------------- */

/* $AC51: at frame $10 8 px lower; at $13 falling ($AC80) -- its STA
 * $03D8,y/$03F0,y with Y still the type ($68) clears slot 8's $0440 and
 * $0458 (a ROM slip, kept). */
static void dropper68(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) == 0x10u) {
        R(O_Y + x) = (uint8_t)(R(O_Y + x) + 8u);
        ++R(O_FRAME + x);
        return;
    }
    if (R(O_FRAME + x) != 0x13u) { return; }
    set_routine(m, x, 0xAC80u);
    R(O_VYSUB + 0x68u) = 0u;
    R(O_VY + 0x68u) = 0u;
    mm4_anim_set(m, x, 0xA1u);
}

static void dropper68_fall(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 0u) { return; }
    if (mm4_move_vertical(m, x, 0x14u)) { ++R(O_FRAME + x); }
    R(O_TIMER + x) = 0u;
}

/* ---- types $BD/$CE: fliers from the screen's edge ($3BB8C4) -------------------------------- */

/* $B8C4: time running, every $22C frames a flier (type $BE) from the
 * right edge ($BD) or the left ($CE), level with Mega Man. */
static void edge_nest(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned s;
    if ((R(0x013C) | R(0x013D)) != 0u) { return; }
    s = (unsigned)R(O_V1 + x) - 1u;
    R(O_V1 + x) = (uint8_t)s;
    R(O_V0 + x) = (uint8_t)(R(O_V0 + x) - ((s >> 8) & 1u));
    if (!(R(O_V0 + x) & 0x80u)) { return; }
    R(O_V0 + x) = 2u;
    R(O_V1 + x) = 0x2Cu;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0xBEu;
    R(O_BOX + y) = 0xD1u;
    R(O_HP + y) = 1u;
    mm4_spawn_at(m, x, y, 0x1Cu);
    R(O_Y + y) = R(O_Y);
    R(O_VXSUB + y) = 0x80u;
    R(O_VYSUB + y) = 0x80u;
    R(O_VX + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_V0 + y) = 0x1Eu;
    if (R(O_TYPE + x) & 1u) {
        R(O_DIR + y) = 0x0Au;
        s = (unsigned)R(0xFC) + 0xF8u;
    } else {
        R(O_DIR + y) = 9u;
        s = (unsigned)R(0xFC) + 8u;
    }
    R(O_X + y) = (uint8_t)s;
    R(O_XHI + y) = (uint8_t)(R(0xF9) + (s >> 8));
    if (m->wide_spawn != 0u) {                         /* WIDE SPAWN: from the wide view's edge */
        long wl, wr, wx = (long)R(O_XHI + y) * 256L + R(O_X + y);
        mm4_wide_edges(m, &wl, &wr);
        wx += (R(O_TYPE + x) & 1u) ? wr : -wl;
        R(O_X + y) = (uint8_t)wx;
        R(O_XHI + y) = (uint8_t)((unsigned long)wx >> 8);
    }
}

/* $B94E (type $BE): across, up and down every 30 frames ($B973). */
static void edge_flier(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    if (--R(O_V0 + x) != 0u) { return; }
    ++R(O_V1 + x);
    R(O_DIR + x) = (uint8_t)((R(O_DIR + x) & 3u) | RD(0xB973u + (R(O_V1 + x) & 3u)));
    R(O_V0 + x) = 0x1Eu;
}

/* ---- type $9C: the jumping skull ($3BB2A3) --------------------------------------------------- */

/* $B2A3: Mega Man within 64 px: it shows ($B2C5). */
static void skull_hopper(Mm4Machine *m, uint8_t x)
{
    int c;
    if (mm4_dist_x(m, x, &c) >= 0x40u) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
    R(O_FLAGS + x) &= 0xFBu;
    set_routine(m, x, 0xB2C5u);
}

/* $B2C5: landed (probe 6), 20 frames' pause; then facing Mega Man it hops
 * ($B2F7). */
static void skull_hopper_wait(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) { return; }
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        set_routine(m, x, 0xB2F7u);
        return;
    }
    if (!mm4_move_vertical(m, x, 6u)) { return; }
    mm4_anim_set(m, x, 0x61u);
    R(O_V0 + x) = 0x14u;
}

/* $B2F7: its box by frame ($B376); at the odd frames' 4th tick, 4 px its
 * way, turning at a wall or an edge ($B36E's probes). */
static void skull_hopper_go(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned s;
    R(O_BOX + x) = RD(0xB376u + R(O_FRAME + x));
    if (R(O_TIMER + x) != 4u || !(R(O_FRAME + x) & 1u)) { return; }
    if (R(O_DIR + x) & 1u) {
        s = (unsigned)R(O_X + x) + 4u;
        R(O_X + x) = (uint8_t)s;
        R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + (s >> 8));
    } else {
        s = (unsigned)R(O_X + x) - 4u;
        R(O_X + x) = (uint8_t)s;
        R(O_XHI + x) = (uint8_t)(R(O_XHI + x) - ((s >> 8) & 1u));
    }
    mm4_probe_row(m, x, 0x18u);                        /* $B33A */
    y = (R(O_DIR + x) & 1u) ? 2u : 0u;
    if (!(R(0x0045u + y) & 0x10u)) {
        mm4_turn(m, x);
        return;
    }
    y = (uint8_t)(((R(O_DIR + x) >> 1) & 1u) | RD(0xB36Eu + R(O_FRAME + x)));
    mm4_probe_col(m, x, y);
    if (R(0x10) & 0x10u) { mm4_turn(m, x); }
}

/* ---- Skull Man (type $71, $38A800) -------------------------------------------------------- */

/* $A9EB: a jump, speeds Y ($AA0C-$AA18), animation 6. */
static void skull_jump(Mm4Machine *m, uint8_t x, uint8_t y)
{
    R(O_VXSUB + x) = RD(0xAA0Cu + y);
    R(O_VX + x) = RD(0xAA10u + y);
    R(O_VYSUB + x) = RD(0xAA14u + y);
    R(O_VY + x) = RD(0xAA18u + y);
    mm4_anim_set(m, x, 6u);
}

/* $A974: back to watching ($A800), facing Mega Man. */
static void skull_watch(Mm4Machine *m, uint8_t x)
{
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = 0u;
    R(O_V2 + x) = 0u;
    set_routine(m, x, 0xA800u);
}

/* $A800: he answers Mega Man: a pad held left or right, three shots
 * ($A95C, not three times running); B pressed, a jump at him (far by
 * the distance), not three times running. */
static void skull_man(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int c;
    if (R(O_ANIM + x) == 6u) {
        if (R(O_FRAME + x) != 1u) { return; }
        ++R(O_FRAME + x);
        R(O_Y + x) = (uint8_t)(R(O_Y + x) - 7u);
        set_routine(m, x, 0xA874u);
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        return;
    }
    if (!(R(0x16) & 3u)) {
        if (!(R(0x14) & 0x40u)) { return; }
        goto jump;
    }
shots:                                                 /* $A855 */
    R(O_V3 + x) = 0u;
    if (++R(O_V4 + x) == 3u) { goto jump; }
    set_routine(m, x, 0xA95Cu);
    mm4_anim_set(m, x, 5u);
    return;
jump:                                                  /* $A836 */
    R(O_V4 + x) = 0u;
    if (++R(O_V3 + x) == 3u) { goto shots; }
    {
        uint8_t d = mm4_dist_x(m, x, &c);
        for (y = 3u; y != 0u; --y) {
            if (d >= RD(0xAA08u + y)) { break; }
        }
    }
    skull_jump(m, x, y);
}

/* $A900: the barrier's box ($F6), the barrier (animation 1) gone. */
static void skull_barrier_off(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_BOX + x) = 0xF6u;
    for (y = 0x17u; y != 7u; --y) {
        if (R(O_ANIM + y) == 1u) { break; }
    }
    mm4_slot_clear(m, y);
}

/* $A874: in the air (frame 2: probe 8/$14; landed, 3), frame 4: landed
 * (animation 4); then the barrier (type $81 at frame 5), and at 8 the
 * stand behind it ($A8E4: $AA5C frames by the random number). */
static void skull_air(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_ANIM + x) == 6u) {
        if (R(O_FRAME + x) == 4u) {
            mm4_face_player(m, x);
            mm4_face_dir(m, x);
            mm4_anim_set(m, x, 4u);
            return;
        }
        if (R(O_FRAME + x) != 2u) { return; }
        if (mm4_move_vertical(m, x, 8u)) {
            ++R(O_FRAME + x);
            return;
        }
        (void)mm4_move_dir_x(m, x, 0x14u);
        R(O_TIMER + x) = 0u;
        return;
    }
    if (R(O_FRAME + x) == 5u) {
        ++R(O_FRAME + x);
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x81u;
        mm4_spawn_at(m, x, y, 1u);
        R(O_BOX + y) = 0x94u;
        return;
    }
    if (R(O_FRAME + x) != 8u) { return; }
    R(0xE6) = (uint8_t)(R(0xE4) + R(0xE6) + 1u);       /* the CMP #$08's carry */
    R(O_V0 + x) = RD(0xAA5Cu + (R(0xE6) & 7u));
    set_routine(m, x, 0xA8E4u);
}

/* $A8E4: behind the barrier (at 30 frames left it goes); then a run at
 * Mega Man (a quarter of the distance, walls turn him), and after 32
 * frames' rest watching again. */
static void skull_stand(Mm4Machine *m, uint8_t x)
{
    int c;
    if (R(O_V0 + x) != 0u) {
        mm4_face_player(m, x);
        mm4_face_dir(m, x);
        R(O_TIMER + x) = 0u;
        if (--R(O_V0 + x) != 0u) {
            if (R(O_V0 + x) != 0x1Eu) { return; }
            skull_barrier_off(m, x);
            return;
        }
        R(O_V2 + x) = 0x20u;                           /* $A918 */
        mm4_anim_set(m, x, 3u);
        R(O_VXSUB + x) = 0u;
        R(O_VX + x) = 3u;
        R(O_V1 + x) = (uint8_t)(mm4_dist_x(m, x, &c) >> 2);
        if (R(O_V1 + x) != 0u) { skull_barrier_off(m, x); return; }
        --R(O_ANIM + x);
        return;
    }
    if (R(O_V1 + x) != 0u) {
        if (mm4_move_dir_x(m, x, 0x14u)) { mm4_turn(m, x); }
        if (--R(O_V1 + x) != 0u) { return; }
        mm4_anim_set(m, x, 2u);
        return;
    }
    if (--R(O_V2 + x) != 0u) { return; }
    skull_watch(m, x);
}

/* $A95C: shots (type $72, aimed: $AA1C-$AA4C) at frames 2, 5, 8; at $0A
 * done. */
static void skull_shoot(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i, f = R(O_FRAME + x);
    if (f == 0x0Au) {
        mm4_anim_set(m, x, 2u);
        skull_watch(m, x);
        return;
    }
    if (f != 2u && f != 5u && f != 8u) { return; }
    ++R(O_FRAME + x);
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    R(0x0E) = mm4_aim_player(m, x);
    R(0x0F) = x;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x2Fu);
    mm4_spawn_offset(m, x, y, 8u);
    R(O_TYPE + y) = 0x72u;
    R(O_BOX + y) = 0x8Fu;
    i = R(0x0E);
    R(O_VYSUB + y) = RD(0xAA3Cu + i);
    R(O_VY + y) = RD(0xAA4Cu + i);
    R(O_VXSUB + y) = RD(0xAA1Cu + i);
    R(O_VX + y) = RD(0xAA2Cu + i);
    R(O_DIR + y) = RD(0xF796u + i);
    if ((R(O_DIR + y) & 3u) == 0u) { R(O_DIR + y) = R(O_DIR + x); }
}

int mm4_routine_skull(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3BA0DCu: skull_turret(m, x, c); return 1;
    case 0x3BA18Du: skull_shot(m, x); return 1;
    case 0x3BAACCu: ducker(m, x); return 1;
    case 0x3BAB70u: ducker_down(m, x); return 1;
    case 0x3BAC95u: gunner(m, x); return 1;
    case 0x3BACD9u: gunner_aim(m, x); return 1;
    case 0x3BAC51u: dropper68(m, x); return 1;
    case 0x3BAC80u: dropper68_fall(m, x); return 1;
    case 0x3BB8C4u: edge_nest(m, x); return 1;
    case 0x3BB94Eu: edge_flier(m, x); return 1;
    case 0x3BB2A3u: skull_hopper(m, x); return 1;
    case 0x3BB2C5u: skull_hopper_wait(m, x); return 1;
    case 0x3BB2F7u: skull_hopper_go(m, x); return 1;
    case 0x38A800u: skull_man(m, x); return 1;
    case 0x38A874u: skull_air(m, x); return 1;
    case 0x38A8E4u: skull_stand(m, x); return 1;
    case 0x38A95Cu: skull_shoot(m, x); return 1;
    default: return 0;
    }
}
