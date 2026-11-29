/* mm4_boss.c -- a Robot Master's arrival (type $B8, bank $35), Bright
 * Man (type $8B, bank $38 at $A000) and his defeat (types $77 and $2A,
 * bank $35), transcribed (docs/MM456_PORT_PLAN.md, P4).  Mega Man's side
 * of it -- waiting (state 9), the victory (state $0B), teleporting out
 * (state 8) -- is in mm4_player.c. */
#include "core/mm4_enemies.h"

#include "core/mm4_game.h"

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
#define O_SPAWN   0x0438u
#define O_HP      0x0450u
#define O_V0      0x0468u
#define O_V1      0x0480u
#define O_V2      0x0498u
#define O_V3      0x04B0u
#define O_V4      0x04C8u
#define O_V5      0x04E0u
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u

/* ---- the arrival (type $B8, $35A7F9) -------------------------------------------------------- */

/* $35A89F: the boss's index: the stage ($22), or in the castles $A8D4,$AB. */
static uint8_t boss_index(Mm4Machine *m)
{
    uint8_t y = R(0x22);
    if (y >= 8u) { y = RD(0xA8D4u + R(0xAB)); }
    return y;
}

/* $3FFD9C: the boss's music ($11; $45 in stage $0F) unless on already,
 * and Mega Man held (state 9, $0146 = the boss's slot) once he stands.
 * Returns A: $30. */
static uint8_t boss_music_hold(Mm4Machine *m, uint8_t x)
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

/* $A84F: posing, his bar filling a unit every 8 frames ($95) at frame 5;
 * full ($1C), he is himself: type $A8BC, animation, box, speed, 28 of
 * energy, and Mega Man let go (state 0). */
static void arrival_fill(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) != 5u) { return; }
    R(O_TIMER + x) = 0u;
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    mm4_slot_gone(m, x);
    y = boss_index(m);
    R(O_TYPE + x) = RD(0xA8BCu + y);
    mm4_anim_set(m, x, RD(0xA8C4u + y));
    R(O_BOX + x) = RD(0xA8CCu + y);
    R(O_VXSUB + x) = RD(0xA8DEu + y);
    R(O_VX + x) = RD(0xA8E6u + y);
    R(O_HP + x) = 0x1Cu;
    mm4_fall_speed(m, x);
    R(0x30) = 0u;
}

/* $A7F9: beaten before ($A9): Mega Man out (state 8, slots 1-4 cleared);
 * else, with Mega Man held, the boss falls in (free above the line $80,
 * then onto the floor by probe set $A8B4) and poses. */
static void arrival(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(0x22);
    if (y < 8u && (R(0xA9) & RD(0xFCBFu + y)) != 0u) {
        R(0x30) = 8u;
        for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
        return;
    }
    if (boss_music_hold(m, x) != 9u) { return; }
    R(O_TIMER + x) = 0u;
    y = boss_index(m);
    if (RD(0xA8ACu + y) != R(O_ANIM + x)) { mm4_anim_set(m, x, RD(0xA8ACu + y)); }
    if (R(O_Y + x) < 0x80u) {
        (void)mm4_move_y_free(m, x);
        return;
    }
    if (!mm4_move_vertical(m, x, RD(0xA8B4u + y))) { return; }
    R(O_RLO + x) = 0x4Fu;
    R(O_RHI + x) = 0xA8u;
    R(0x95) = 0u;
    R(0xBF) = 0u;
    R(0x0132) = 0x8Fu;
    arrival_fill(m, x);
}

/* ---- Bright Man (type $8B, $38B53C) ---------------------------------------------------------- */

/* $B724: his next move by the random number (carry c into the ADCs) and
 * how far Mega Man is ($B744: 0, 64, 128 px): Y into $B6C8. */
uint8_t mm4_boss_pick(Mm4Machine *m, uint8_t x, int c)
{
    unsigned s = (unsigned)R(0xE7) + R(0xE4) + (unsigned)c;
    uint8_t y;
    s = (s & 0xFFu) + R(0xE5) + (s >> 8);
    R(0x00) = (uint8_t)(s & 7u);
    for (y = 2u; y != 0u; --y) {
        int cc;
        if (mm4_dist_x(m, x, &cc) >= RD(0xB744u + y)) { break; }
    }
    return (uint8_t)((y << 3) + R(0x00));
}

/* $B575: the move's animation ($B6C8), and by its low bit the routine:
 * the jump ($B58E) or the shots ($B5DA). */
static void bright_move(Mm4Machine *m, uint8_t x, uint8_t y)
{
    mm4_anim_set(m, x, RD(0xB6C8u + y));
    y = (uint8_t)(R(O_ANIM + x) & 1u);
    R(O_RLO + x) = RD(0xB6E0u + y);
    R(O_RHI + x) = RD(0xB6E2u + y);
}

/* $B625: resting 30 frames ($B541), animation $34. */
static void bright_rest(Mm4Machine *m, uint8_t x)
{
    R(O_V0 + x) = 0x1Eu;
    R(O_RLO + x) = 0x41u;
    R(O_RHI + x) = 0xB5u;
    mm4_anim_set(m, x, 0x34u);
}

/* $B541: resting; then facing Mega Man, the flash ($B690, animation $37)
 * when his energy is 4, 8 or 16 for the first time ($04C8), else a move. */
static void bright_wait(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    int c;
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    a = R(O_HP + x);
    c = a >= 0x10u;                                    /* the last CMP's carry */
    if (a == 4u || a == 8u || a == 0x10u) {
        if (a != R(O_V4 + x)) {
            R(O_V4 + x) = a;
            R(O_RLO + x) = 0x90u;
            R(O_RHI + x) = 0xB6u;
            mm4_anim_set(m, x, 0x37u);
            return;
        }
        c = 1;
    }
    bright_move(m, x, mm4_boss_pick(m, x, c));
}

/* $B5BE: in the air (probe $13); landed, resting; against a wall rising,
 * the rise stopped. */
static void bright_air(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_vertical(m, x, 0x13u)) {
        bright_rest(m, x);
        return;
    }
    if (!mm4_move_dir_x(m, x, 0x34u)) { return; }
    if (R(O_VY + x) & 0x80u) { return; }
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
}

/* $B58E: the jump: 6.93 up, across to Mega Man in 55 frames ($FC3A). */
static void bright_jump(Mm4Machine *m, uint8_t x)
{
    int c;
    R(O_VYSUB + x) = 0xEEu;
    R(O_VY + x) = 6u;
    R(0x01) = mm4_dist_x(m, x, &c);
    R(0x03) = 0x37u;
    R(0x00) = 0u;
    R(0x02) = 0u;
    mm4_divide16(m, x);
    R(O_VXSUB + x) = R(0x04);
    R(O_VX + x) = R(0x05);
    R(O_RLO + x) = 0xBEu;
    R(O_RHI + x) = 0xB5u;
    bright_air(m, x);
}

/* $B5F6: three shots (type $8C at frame 1: offset $50, directions by the
 * pattern $B6E4 from $0480), 20 frames apart, then resting. */
static void bright_shots(Mm4Machine *m, uint8_t x)
{
    uint8_t y, k;
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    if (R(O_V3 + x) != 0u) {
        if (--R(O_V3 + x) != 0u) { return; }
        mm4_anim_set(m, x, 0x38u);
    }
    if (R(O_FRAME + x) == 1u) {                        /* $B639 */
        ++R(O_FRAME + x);
        R(0x0F) = x;
        if (mm4_free_slot_y(m, &y)) { return; }
        R(O_TYPE + y) = 0x8Cu;
        R(O_BOX + y) = 0x8Fu;
        R(O_DIR + y) = R(O_DIR + x);
        R(0x10) = (uint8_t)((R(O_DIR + x) & 1u) + 0x50u);
        mm4_spawn_offset(m, x, y, 0x08u);
        k = (uint8_t)(RD(0xB6E4u + R(O_V1 + x)) & 3u);
        R(O_VXSUB + y) = RD(0xB704u + k);
        R(O_VX + y) = RD(0xB708u + k);
        R(O_VYSUB + y) = RD(0xB70Cu + k);
        R(O_VY + y) = RD(0xB710u + k);
        R(O_DIR + y) |= RD(0xB714u + k);
        ++R(O_V1 + x);
        return;
    }
    if (R(O_FRAME + x) != 3u) { return; }
    if (--R(O_V2 + x) != 0u) {
        R(O_V3 + x) = 0x14u;
        mm4_anim_set(m, x, 0x34u);
        return;
    }
    bright_rest(m, x);
}

/* $B5DA: the shots begun: the pattern's start by the random number. */
static void bright_shoot(Mm4Machine *m, uint8_t x, int c)
{
    unsigned s = (unsigned)R(0xE6) + R(0xE7) + (unsigned)c;
    R(0xE6) = (uint8_t)s;
    R(O_V1 + x) = (uint8_t)((s & 7u) << 2);
    R(O_V2 + x) = 3u;
    R(O_RLO + x) = 0xF6u;
    R(O_RHI + x) = 0xB5u;
    bright_shots(m, x);
}

/* $B690: the flash: at frame 8, 18 frames of the backdrop flashing ($0610
 * white every other pair) and Mega Man stopped ($AD); at frame $0C,
 * resting. */
static void bright_flash(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(O_FRAME + x) == 0x0Cu) {
        bright_rest(m, x);
        return;
    }
    if (R(O_FRAME + x) == 8u && R(O_V5 + x) == 0u) {
        R(O_V5 + x) = 0x12u;
        R(0xAD) = 0xFFu;
    }
    a = R(O_V5 + x);                                   /* $B6AC */
    if (a == 0u) { return; }
    --R(O_V5 + x);
    R(0x0610) = ((a >> 1) & 1u) ? 0x30u : R(0x0630);
    R(0x18) = 0xFFu;
}

/* ---- the defeat (type $77, $35AFD4) ---------------------------------------------------------- */

/* $35AE7C: the music off, his sound, 16 pieces (type $2E, animation $19)
 * flying from slot $17 ($AF94..: in stage $0F twice as fast). */
static void boss_pieces(Mm4Machine *m, uint8_t x)
{
    mm4_music_x(m, 0xF0u, x);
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
        if (R(0x22) == 0x0Fu) {                        /* $AEC7: twice as fast (ASL / ROL) */
            R(O_VX + y) = (uint8_t)((R(O_VX + y) << 1) | (R(O_VXSUB + y) >> 7));
            R(O_VXSUB + y) = (uint8_t)(R(O_VXSUB + y) << 1);
            R(O_VY + y) = (uint8_t)((R(O_VY + y) << 1) | (R(O_VYSUB + y) >> 7));
            R(O_VYSUB + y) = (uint8_t)(R(O_VYSUB + y) << 1);
        }
        if ((int8_t)--R(0x11) < 0) { break; }
    }
}

/* (P6) for mm4_enemies_wily2.c: $3FFD9C and $35AE7C. */
uint8_t mm4_boss_music_hold(Mm4Machine *m, uint8_t x) { return boss_music_hold(m, x); }
void mm4_boss_pieces(Mm4Machine *m, uint8_t x) { boss_pieces(m, x); }

/* $B051: once Mega Man is on his feet ($30 < 3) and the rest gone, the
 * victory: its music, state $0B, facing the middle; when he is up at $6C
 * over the middle, four orbs (type $2A: $B0F4) fly in from the corners. */
static void boss_won(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_ga_out(m, x);                                  /* the Boss Gauntlet's win flow, at $B051 (off: nothing) */
    if (R(0x30) != 0x0Bu) {
        R(0xAD) = 0u;
        if (R(0x30) >= 3u) { return; }
        for (y = 0x17u; y != 4u; --y) {
            if (R(O_TYPE + y) != 0u && R(O_TYPE + y) != 0x77u) { return; }
        }
        mm4_music_x(m, 0x0Cu, x);
        R(0x30) = 0x0Bu;
        R(0x0148) = 0xFFu;
        for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
        R(O_DIR) = 1u;
        if (R(O_X) > 0x80u) { R(O_DIR) = 2u; }
    }
    if (!(R(O_VY) & 0x80u) || R(O_X) != 0x80u || R(O_Y) != 0x6Cu) { return; }   /* $B093 */
    for (R(0x10) = 3u; !(R(0x10) & 0x80u); --R(0x10)) {
        uint8_t k;
        if (mm4_free_slot_y(m, &y)) { break; }
        mm4_spawn_at(m, x, y, 0x19u);
        R(O_BOX + y) = 0u;
        R(O_HP + y) = 0u;
        R(O_TYPE + y) = 0x77u;
        R(O_RLO + y) = 0xF4u;
        R(O_RHI + y) = 0xB0u;
        R(O_TYPE + y) = 0x2Au;
        R(0x00) = x;
        k = (uint8_t)(R(0x10) << 1);
        R(O_Y + y) = RD(0xB17Cu + k);
        R(O_X + y) = RD(0xB17Du + k);
        R(O_V0 + y) = RD(0xB184u + R(0x10));
    }
    mm4_slot_gone(m, x);
}

/* $3FFC9E: slot x's spawn-list entry taken for good ($0100 bits). */
static void taken_for_good(Mm4Machine *m, uint8_t x)
{
    uint8_t e = R(O_SPAWN + x);
    R(0x00) = RD(0xFCBFu + (e & 7u));
    R(0x01) = (uint8_t)(R(0x00) ^ 0xFFu);
    R(0x0100u + (e >> 3)) = (uint8_t)((R(0x0100u + (e >> 3)) & R(0x01)) | R(0x00));
}

/* $AFFA: a Robot Master beaten again in Dr. Wily's castle: slot 5 a
 * falling energy item (type $C6, animation $1A) where he was; his slot the
 * teleporter back (type $B3, animation $73, at $20,$B4, the spawn entry the
 * one he came through, $0149: taken for good); $AC his bit ($AB). */
static void refight_won(Mm4Machine *m, uint8_t x)
{
    mm4_slot_clear(m, 5u);
    mm4_spawn_at(m, x, 5u, 0x1Au);
    R(O_TYPE + 5u) = 0xC6u;
    R(O_BOX + 5u) = 0u;
    mm4_slot_gone(m, x);
    mm4_anim_set(m, x, 0x73u);
    R(O_FLAGS + x) = 0x90u;
    R(O_BOX + x) = 0x1Cu;
    R(O_TYPE + x) = 0xB3u;
    R(O_X + x) = 0x20u;
    R(O_Y + x) = 0xB4u;
    R(O_SPAWN + x) = R(0x0149);
    taken_for_good(m, x);
    R(0xAC) |= RD(0xFCBFu + R(0xAB));
}

/* $35A797 (type $B3): a teleporter: touched with Mega Man standing, he
 * goes in (state $0F, at its place, animation $32); in the refights' room
 * ($F9 = 9) $0149 its spawn entry and $AB which of the eight ($A7E7: its
 * y, x). */
static void teleporter(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_FLAGS + x) = 0x90u;
    if (mm4_player_touch(m, x)) { return; }
    if (R(0x30) != 0u) { return; }
    R(0x32) = 0u;
    R(0x33) = 0u;
    R(0x30) = 0x0Fu;
    R(O_X) = R(O_X + x);
    R(O_Y) = R(O_Y + x);
    mm4_anim_set(m, 0u, 0x32u);
    if (R(0xF9) != 9u) { return; }
    R(0x0149) = R(O_SPAWN + x);
    R(0xAB) = 0u;
    for (y = 0u;; y = (uint8_t)(y + 2u)) {
        if (R(O_Y + x) == RD(0xA7E7u + y) && R(O_X + x) == RD(0xA7E8u + y)) { return; }
        ++R(0xAB);
    }
}

/* ---- a castle boss's defeat (type $29, $35A8EE) ---------------------------------------------- */

/* $A948: once Mega Man stands ($30 = 0): the boss gone, the split and the
 * scroll off, the victory's music, state $0B ($0148 frames of it: the
 * castles' is standing, then out), slots 1-4 cleared. */
static void castle_dead_end(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x30) != 0u) { return; }
    mm4_slot_gone(m, x);
    R(0xF1) = 0x88u;
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0xFD) = 0u;
    R(0xF0) = 0u;
    R(0xFA) = 0u;
    mm4_music_x(m, 0x0Cu, x);
    R(0x0148) = 0xFFu;
    R(0x30) = 0x0Bu;
    for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
}

/* $A927: the backdrop flashing ($A8DC, every 4 frames) for $90 frames. */
static void castle_dead_flash(Mm4Machine *m, uint8_t x)
{
    R(0x0610) = RD(0xA8DCu + ((R(0x95) >> 2) & 1u));
    R(0x18) = 0xFFu;
    if (R(0x95) != 0x90u) { return; }
    R(O_RLO + x) = 0x48u;
    R(O_RHI + x) = 0xA9u;
    castle_dead_end(m, x);
}

/* $A8EE: the colours $0604-$060F black, slots 8-$16 cleared, $95 from 0,
 * a big burst (type $3C, animation $62), then the flashing. */
static void castle_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0x0Cu; y != 0u; --y) {
        R(0x0603u + y) = 0x0Fu;
        R(0x0623u + y) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    for (y = 0x16u; y != 7u; --y) { mm4_slot_clear(m, y); }
    R(0x95) = 0u;
    mm4_anim_set(m, x, 0u);
    R(O_RLO + x) = 0x27u;
    R(O_RHI + x) = 0xA9u;
    if (!mm4_free_slot_y(m, &y)) {
        mm4_spawn_at(m, x, y, 0x62u);
        R(O_TYPE + y) = 0x3Cu;
    }
    castle_dead_flash(m, x);
}

/* $AFD4: the other slots cleared, his pieces, the bar off, the backdrop
 * back; then waiting for the victory ($B051). */
static void boss_dead(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_ga_beaten(m);                                  /* the Boss Gauntlet's win flow, at $AFD4 (off: nothing) */
    for (y = 0x17u; y != 5u; --y) {
        if (y != R(0xEB)) { mm4_slot_clear(m, y); }
    }
    boss_pieces(m, x);
    if (m->faults) { return; }
    R(0x0132) = 0u;
    R(0x0610) = R(0x0620);
    R(0x18) = 0xFFu;
    if (R(0x22) >= 8u) {                               /* $AFFA: the castles' (the refights) */
        refight_won(m, x);
        return;
    }
    mm4_anim_set(m, x, 0u);
    R(O_RLO + x) = 0x51u;
    R(O_RHI + x) = 0xB0u;
    boss_won(m, x);
}

/* $B0F4 (type $2A): an orb along its path ($B188 / $B213 by $0468 bit 0,
 * dy and dx pairs, $80 ending it; reversed from $0468 = 2). */
static void boss_orb(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(O_V1 + x);
    uint16_t t = (R(O_V0 + x) & 1u) ? 0xB213u : 0xB188u;
    unsigned s;
    if (RD(t + y) == 0x80u) { mm4_slot_gone(m, x); return; }
    R(0x00) = RD(t + y);
    R(0x01) = RD(t + y + 1u);
    if (R(O_V0 + x) >= 2u) {
        R(0x00) = (uint8_t)((R(0x00) ^ 0xFFu) + 1u);
        R(0x01) = (uint8_t)((R(0x01) ^ 0xFFu) + 1u);
    }
    s = (unsigned)R(O_Y + x) + R(0x00);                /* $B136 */
    R(O_Y + x) = (uint8_t)s;
    if (R(O_Y + x) >= 0xF0u) {
        if (!(R(0x00) & 0x80u)) {
            R(O_Y + x) = (uint8_t)(R(O_Y + x) + 0x10u);   /* ADC #$0F, the CMP's carry set */
            ++R(O_YHI + x);
        } else {
            R(O_Y + x) = (uint8_t)(R(O_Y + x) - 0x10u);   /* SBC #$10, the carry set */
            --R(O_YHI + x);
        }
    }
    R(0x02) = (R(0x01) & 0x80u) ? 0xFFu : 0u;
    s = (unsigned)R(O_X + x) + R(0x01);
    R(O_X + x) = (uint8_t)s;
    R(O_XHI + x) = (uint8_t)(R(O_XHI + x) + R(0x02) + (s >> 8));
    R(O_V1 + x) = (uint8_t)(R(O_V1 + x) + 2u);
}

int mm4_routine_boss(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x35A7F9u: arrival(m, x); return 1;
    case 0x35A84Fu: arrival_fill(m, x); return 1;
    case 0x38B53Cu: bright_move(m, x, 0u); return 1;
    case 0x38B541u: bright_wait(m, x); return 1;
    case 0x38B58Eu: bright_jump(m, x); return 1;
    case 0x38B5BEu: bright_air(m, x); return 1;
    case 0x38B5DAu: bright_shoot(m, x, c); return 1;
    case 0x38B5F6u: bright_shots(m, x); return 1;
    case 0x38B690u: bright_flash(m, x); return 1;
    case 0x38B718u: mm4_move_dir_x_free(m, x); mm4_move_dir_y_free(m, x); return 1;   /* type $8C: his shot */
    case 0x35AFD4u: boss_dead(m, x); return 1;
    case 0x35A797u: teleporter(m, x); return 1;
    case 0x35A8EEu: castle_dead(m, x); return 1;
    case 0x35A927u: castle_dead_flash(m, x); return 1;
    case 0x35A948u: castle_dead_end(m, x); return 1;
    case 0x35B051u: boss_won(m, x); return 1;
    case 0x35B0F4u: boss_orb(m, x); return 1;
    default: return 0;
    }
}
