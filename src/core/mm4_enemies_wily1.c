/* mm4_enemies_wily1.c -- the enemies and bosses of Dr. Wily's castle, stages 1-2 ($22 = $0C, $0D),
 * transcribed from banks $35 and $3B (docs/MM456_PORT_PLAN.md, P6).
 *
 * Stage $0C: the blocks that appear in turn ($35B3FD, type $C3; the blocks
 * type $60) and Metall Daddy ($35A02D, type $A6: his body is the
 * background below the split $F0 = 9, moved by the scroll $69/$FA, slot
 * $16 his sprite part; the Mets he drops, type $AA).  Stage $0D: the Met
 * dispenser ($3BB7C5, type $B9; its Mets type $BA), Tako Trash ($35A487,
 * type $AB: palettes in, his bar, then a ball rolled (type $AE) or a bomb
 * thrown (type $AD) every 80 frames) and the platforms that go round his
 * room ($35A5C0, type $AF). */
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
#define O_FLAGS   0x0528u
#define O_FRAME   0x0540u
#define O_ANIM    0x0558u
#define O_TIMER   0x0570u
#define O_RLO     0x0588u
#define O_RHI     0x05A0u
#define O_FLASH   0x05B8u

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* $3FFD9C: the boss's music ($11; $45 in stage $0F) unless on already,
 * and Mega Man held (state 9, $0146 = the boss's slot) once he stands.
 * Returns A: $30 (as mm4_boss.c's). */
static uint8_t boss_hold(Mm4Machine *m, uint8_t x)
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

/* $3EDE4A: the palettes 1-2 and the sprites' back from the fade copy
 * (the boss's hit flash over); Y left 0. */
static void flash_restore(Mm4Machine *m)
{
    unsigned y;
    for (y = 3u; y != 0u; --y) {
        R(0x0604u + y) = R(0x0624u + y);
        R(0x0608u + y) = R(0x0628u + y);
        R(0x060Cu + y) = R(0x062Cu + y);
        R(0x0618u + y) = R(0x0638u + y);
        R(0x061Cu + y) = R(0x063Cu + y);
    }
    R(0x18) = 0xFFu;
}

/* ---- type $C3: the blocks that appear in turn ($35B3FD) --------------------------------------- */

/* $B428: blocks (type $60, animation $11) at the list's places ($B4C5:
 * y, x, then 0 = the last of this turn, positive = another now, negative
 * = the list again from its first byte after), 61 frames apart. */
static void blocks_next(Mm4Machine *m, uint8_t x)
{
    for (;;) {
        uint8_t y, i;
        if (mm4_free_slot_y(m, &y)) { return; }
        mm4_sfx_x(m, 0x39u, x);
        mm4_spawn_at(m, x, y, 0x11u);
        R(O_TYPE + y) = 0x60u;
        R(O_BOX + y) = 0u;
        R(O_FLAGS + y) = 0x92u;
        R(0x00) = x;
        i = R(O_V1 + x);
        R(O_Y + y) = RD(0xB4C5u + i);
        R(O_X + y) = RD(0xB4C6u + i);
        R(0x01) = RD(0xB4C7u + i);
        R(O_V1 + x) = (uint8_t)(R(O_V1 + x) + 3u);
        if (R(0x01) == 0u) { break; }
        if (!(R(0x01) & 0x80u)) { continue; }
        R(O_V1 + x) = RD(0xB4C5u + R(O_V1 + x));
        break;
    }
    R(O_V0 + x) = 0x3Du;
    --R(O_V0 + x);
}

/* $B3FD: 180 frames, then the list for its screen ($B4C3 by $0348 - $0D). */
static void blocks(Mm4Machine *m, uint8_t x)
{
    if (++R(O_V0 + x) != 0xB4u) { return; }
    set_routine(m, x, 0xB423u);
    R(O_V0 + x) = 0u;
    R(O_V1 + x) = RD(0xB4C3u + (uint8_t)(R(O_XHI + x) - 0x0Du));
    blocks_next(m, x);
}

/* $B423 */
static void blocks_wait(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        --R(O_V0 + x);
        return;
    }
    blocks_next(m, x);
}

/* ---- type $A6: Metall Daddy ($35A02D) ------------------------------------------------------ */

/* $A331: not drawn (bit 2): the hit flash off, the palettes back ($DE4A:
 * Y 0).  Returns Y. */
static uint8_t daddy_hidden(Mm4Machine *m, uint8_t x, uint8_t y)
{
    if (!(R(O_FLAGS + x) & 4u)) { return y; }
    R(O_FLASH + x) = 0u;
    flash_restore(m);
    return 0u;
}

/* $A27F: his body's rows into the buffer ($0780: the frame $A3D8, the
 * rows $A38C.. of step $A34C,y; their addresses $A3CE), $19 set. */
static void daddy_rows(Mm4Machine *m, uint8_t y)
{
    uint8_t i, j, a;
    R(0x01) = y;
    i = 0u;
    for (;;) {
        a = RD(0xA3D8u + i);
        R(0x0780u + i) = a;
        if (a & 0x80u) { break; }
        ++i;
    }
    j = RD(0xA387u + RD(0xA34Cu + y));
    for (i = 0u;; ++i, ++j) {
        a = RD(0xA38Cu + j);
        if (a == 1u) { break; }
        R(0x0780u + i) = a;
    }
    for (i = 0u, j = 0u; i != 0x41u; j = (uint8_t)(j + 2u), i = (uint8_t)(i + 0x0Du)) {
        R(0x0780u + i) = RD(0xA3CEu + j);
        R(0x0781u + i) = RD(0xA3CFu + j);
    }
    R(0x19) = 0xFFu;
}

/* A step of his rising or sinking: the scroll $FA and his sprite part's Y
 * ($038E) by $0498, drawn or not ($A359), his rows.  Returns Y. */
static uint8_t daddy_step(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(O_V2 + x);
    R(0xFA) = RD(0xA340u + y);
    R(0x038E) = RD(0xA346u + y);
    R(O_FLAGS + x) = (uint8_t)((R(O_FLAGS + x) & 0xFBu) | RD(0xA359u + y));
    R(0x00) = x;
    daddy_rows(m, y);
    return daddy_hidden(m, x, y);
}

/* $A0D5: rising out of the floor, a step every 4 frames; up, his jump
 * ($A127), open to hits. */
static void daddy_rise(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    a = R(O_V1 + x)++;
    if (a & 3u) { return; }
    a = daddy_step(m, x);
    ++R(O_V2 + x);
    if (a != 5u) { return; }
    R(O_V2 + x) = 4u;
    set_routine(m, x, 0xA127u);
    R(O_BOX + x) |= 0x40u;
}

/* $A0B4: his bar filling; full, Mega Man let go and the rise. */
static void daddy_fill(Mm4Machine *m, uint8_t x)
{
    if (R(0x95) & 7u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xA0D5u);
    R(0x30) = 0u;
    daddy_rise(m, x);
}

/* $A07B: the palettes in from black, $10 a step every 8 frames ($A41E). */
static void daddy_fade(Mm4Machine *m, uint8_t x)
{
    int y;
    unsigned d;
    if (R(0x95) & 7u) { return; }
    for (y = 7; y >= 0; --y) {
        unsigned a = (unsigned)RD(0xA41Eu + (unsigned)y) - R(O_V0 + x);
        uint8_t v = a > 0xFFu ? 0x0Fu : (uint8_t)a;
        R(0x0604u + (unsigned)y) = v;
        R(0x0624u + (unsigned)y) = v;
    }
    R(0x18) = 0xFFu;
    d = (unsigned)R(O_V0 + x) - 0x10u;
    R(O_V0 + x) = (uint8_t)d;
    if (d <= 0xFFu) { return; }
    R(O_V0 + x) = 0u;
    set_routine(m, x, 0xA0B4u);
}

/* $A046: his room's rows redrawn ($1B); then the split ($F0 = 9, line
 * $C0), the fade. */
static void daddy_wait(Mm4Machine *m, uint8_t x)
{
    if (R(0x1B) != 0u) { return; }
    R(0x95) = 0u;
    R(0xBF) = 0u;
    ++R(O_V2 + x);
    set_routine(m, x, 0xA07Bu);
    R(0xFA) = 8u;
    R(0x6A) = 2u;
    R(0xF1) = 0xC0u;
    R(0xF0) = 9u;
    R(0x053E) = 0x90u;
    R(0x0132) = 0x8Fu;
    R(O_V0 + x) = 0x30u;
}

/* $A02D: Mega Man held, his room ($1C = $15). */
static void daddy(Mm4Machine *m, uint8_t x)
{
    if (boss_hold(m, x) != 9u) { return; }
    R(0x1C) = 0x15u;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xA046u);
}

/* $A1E3: the split's scroll and his sprite part at his place. */
static void daddy_place(Mm4Machine *m, uint8_t x)
{
    R(0x69) = (uint8_t)(0xB8u - R(O_X + x));
    R(0xFA) = (uint8_t)(0xD9u - R(O_Y + x));
    R(0x0346) = R(O_X + x);
    R(0x038E) = (uint8_t)(R(O_Y + x) - 0x26u);
}

/* $A190: in the air, kept within $28-$D8; landed at $AB: animation $7C,
 * 90 frames, Mega Man shaken ($AD) if on the ground. */
static void daddy_air(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    R(O_FLAGS + x) &= 0xBFu;
    if (R(O_DIR + x) & 1u) {
        if (R(O_X + x) > 0xD8u) { R(O_X + x) = 0xD8u; }
    } else if (R(O_X + x) <= 0x28u) {
        R(O_X + x) = 0x28u;
    }
    (void)mm4_move_y_free(m, x);
    if (R(O_Y + x) > 0xABu) {
        R(O_Y + x) = 0xABu;
        set_routine(m, x, 0xA203u);
        mm4_anim_set(m, x, 0x7Cu);
        R(O_V0 + x) = 0x5Au;
        if (R(0x30) == 0u || R(0x30) == 2u) { R(0xAD) = 0x5Au; }
    }
    daddy_place(m, x);
}

/* $A140: a wait; then the jump at Mega Man, its speeds by how far he is
 * ($A356: $28/$40/$58), a puff of dust (type $01, animation $7E) at his feet. */
static void daddy_jump_wait(Mm4Machine *m, uint8_t x)
{
    uint8_t a, y;
    int c;
    if (--R(O_V0 + x) != 0u) { return; }
    a = mm4_dist_x(m, x, &c);
    for (y = 2u; y != 0u; --y) {
        if (a >= RD(0xA356u + y)) { break; }
    }
    R(O_VXSUB + x) = RD(0xA37Bu + y);
    R(O_VX + x) = RD(0xA37Eu + y);
    R(O_VYSUB + x) = RD(0xA381u + y);
    R(O_VY + x) = RD(0xA384u + y);
    set_routine(m, x, 0xA190u);
    mm4_face_player(m, x);
    if (!mm4_free_slot_y(m, &y)) {
        mm4_spawn_at(m, x, y, 0x7Eu);
        R(O_Y + y) = 0xB4u;
        R(O_TYPE + y) = 1u;
        R(O_BOX + y) = 0u;
    }
    daddy_air(m, x);
}

/* $A127: the wait before the jump, 60 or 120 frames by the random number
 * (the dispatch's carry c). */
static void daddy_jump(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t a = (uint8_t)(R(0xE4) + R(0xE5) + (c ? 1u : 0u));
    R(0xE4) = a;
    R(O_V0 + x) = RD(0xA354u + (a & 1u));
    set_routine(m, x, 0xA140u);
    daddy_jump_wait(m, x);
}

/* $A2CA: four Mets from the ceiling (type $AA, animation $86) at one of
 * the sets of places ($A377 by the random number, carry c), two of them
 * 16 frames later. */
static void daddy_mets(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t a = (uint8_t)(R(0xE4) + R(0xE5) + (c ? 1u : 0u));
    R(0xE4) = a;
    R(0x01) = RD(0xA377u + (a & 3u));
    R(0x02) = 3u;
    for (;;) {
        uint8_t y, k;
        if (mm4_free_slot_y(m, &y)) { return; }
        mm4_spawn_at(m, x, y, 0x86u);
        R(0x00) = x;
        R(O_X + y) = RD(0xA35Fu + R(0x01));
        k = R(0x02);
        R(O_V0 + y) = RD(0xA36Bu + k);
        R(O_DIR + y) = RD(0xA36Fu + k);
        R(O_FLAGS + y) = RD(0xA373u + k);
        R(O_TYPE + y) = 0xAAu;
        R(O_Y + y) = 0u;
        R(O_HP + y) = 1u;
        R(O_BOX + y) = 0x80u;
        R(O_VXSUB + y) = 0u;
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 0u;
        R(O_VX + y) = 1u;
        --R(0x01);
        if (--R(0x02) & 0x80u) { return; }
    }
}

/* $A203: landed: 60 frames the split line shaking, then animation $7B
 * and the Mets; then sinking back a step every 4 frames, and the rise
 * again after 180 or 240 frames. */
static void daddy_landed(Mm4Machine *m, uint8_t x)
{
    uint8_t a = R(O_V0 + x);
    if (a != 0u) {
        --R(O_V0 + x);
        if (a >= 0x1Eu) {
            R(0xF1) = (uint8_t)(((a & 4u) >> 1) + 0xBEu);
            return;
        }
        if (R(O_ANIM + x) == 0x7Bu) { return; }
        R(0xF1) = 0xC0u;
        {
            int c = 0x7Bu >= R(O_ANIM + x);
            mm4_anim_set(m, x, 0x7Bu);
            daddy_mets(m, x, c);
        }
        return;
    }
    R(O_BOX + x) &= 0xBFu;
    a = R(O_V1 + x)++;
    if (a & 3u) { return; }
    (void)daddy_step(m, x);
    if (!(--R(O_V2 + x) & 0x80u)) { return; }
    R(O_V2 + x) = 1u;
    set_routine(m, x, 0xA0D5u);
    a = (uint8_t)(R(0xE4) + R(0xE5) + 1u);             /* the carry set ($A27F's CMP #$41) */
    R(0xE4) = a;
    R(O_V0 + x) = RD(0xA352u + (a & 1u));
}

/* ---- type $AA: a Met from the ceiling ($35A42A) -------------------------------------------- */

/* $A458: landed: at frame 4 walking off (animation $89); at frame 1 up
 * three px, open to hits. */
static void met_landed(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) != 0x89u) {
        uint8_t f = R(O_FRAME + x);
        if (f == 4u) {
            mm4_anim_set(m, x, 0x89u);
        } else {
            if (f == 1u && R(O_TIMER + x) == 4u) {
                R(O_Y + x) = (uint8_t)(R(O_Y + x) - 3u);
                R(O_BOX + x) = 0xC0u;
            }
            return;
        }
    }
    mm4_move_dir_x_free(m, x);
}

/* $A42A: its wait, then falling (the animation held) to $B9. */
static void met_fall(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_FLAGS + x) &= 0xFBu;
    }
    (void)mm4_move_y_free(m, x);
    R(O_TIMER + x) = 0u;
    if (R(O_Y + x) <= 0xB9u) { return; }
    R(O_Y + x) = 0xB9u;
    set_routine(m, x, 0xA458u);
    met_landed(m, x);
}

/* ---- type $B9: the Met dispenser ($3BB7C5) -------------------------------------------------- */

/* $B81B: a Met (type $BA, animation $0E) out 16 px below, to live 300
 * frames ($0480:$0498). */
static void dispenser_out(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    unsigned s;
    if (mm4_free_slot_y(m, &y)) { return; }
    R(O_TYPE + y) = 0xBAu;
    R(O_BOX + y) = 0xC0u;
    R(O_HP + y) = 1u;
    mm4_spawn_at(m, x, y, 0x0Eu);
    s = (unsigned)R(O_Y + y) + 0x10u;
    R(O_Y + y) = (uint8_t)s;
    R(O_YHI + y) = (uint8_t)(R(O_YHI + y) + (s >> 8));
    R(O_VXSUB + y) = 0u;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 0u;
    R(O_VX + y) = 1u;
    R(O_V1 + y) = 1u;
    R(O_V2 + y) = 0x2Cu;
}

/* $B7C5: at rest (frame 0) a wait, then (fewer than three of its Mets
 * about, slots 8-23) its hatch opens and one comes out; at frame 3 shut
 * again, 180 frames. */
static void dispenser(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_FRAME + x) != 0u) {
        if (R(O_TIMER + x) != 0u || R(O_FRAME + x) != 3u) { return; }
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        R(O_V0 + x) = 0xB4u;
        return;
    }
    R(O_TIMER + x) = 0u;
    if (R(O_V0 + x) != 0u && --R(O_V0 + x) != 0u) { return; }
    R(0x00) = 0u;
    for (y = 0x17u; y != 7u; --y) {
        if (R(O_TYPE + y) == 0xBAu) { ++R(0x00); }
    }
    if (R(0x00) >= 3u) {
        R(O_V0 + x) = 0xB4u;
        return;
    }
    ++R(O_FRAME + x);
    dispenser_out(m, x);
}

/* $B8A3: its life counted down; out, gone (type $80, animation $62). */
static void met_life(Mm4Machine *m, uint8_t x)
{
    unsigned lo = (unsigned)R(O_V2 + x) - 1u;
    unsigned hi = (unsigned)R(O_V1 + x) - ((lo >> 8) & 1u);
    R(O_V2 + x) = (uint8_t)lo;
    R(O_V1 + x) = (uint8_t)hi;
    if (!(hi & 0x80u)) { return; }
    mm4_slot_gone(m, x);
    R(O_TYPE + x) = 0x80u;
    mm4_anim_set(m, x, 0x62u);
}

/* $B860 (type $BA): falling (probe 8); landed, a hop (Y speed 2); landed
 * again, facing Mega Man, walking ($B892, animation $0F). */
static void dmet(Mm4Machine *m, uint8_t x)
{
    met_life(m, x);
    if (!mm4_move_vertical(m, x, 8u)) { return; }
    if (R(O_V0 + x) == 0u) {
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 2u;
        ++R(O_V0 + x);
        return;
    }
    mm4_face_player(m, x);
    mm4_face_dir(m, x);
    set_routine(m, x, 0xB892u);
    mm4_anim_set(m, x, 0x0Fu);
}

/* $B892: walking on the floor (probe $14 across), turned at a wall. */
static void dmet_walk(Mm4Machine *m, uint8_t x)
{
    if (mm4_move_vertical(m, x, 8u) && mm4_move_dir_x(m, x, 0x14u)) { mm4_turn(m, x); }
    met_life(m, x);
}

/* ---- type $AB: Tako Trash ($35A487) --------------------------------------------------------- */

/* $A51C: every 80 frames a ball rolled ($AE, animation $9D, from $94,$6C
 * at 2 px to the left) or a bomb thrown ($AD, animation $9C, from $AC,$24,
 * 4 up, its X speed by the distance over $3A frames, $28 when Mega Man is
 * high) by the random number ($E6). */
static void tako_fight(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a;
    int c;
    if (--R(O_V0 + x) != 0u) { return; }
    R(O_V0 + x) = 0x50u;
    if (mm4_free_slot_y(m, &y)) { return; }
    a = (uint8_t)(R(0xE4) + R(0xE6));                  /* the carry clear ($FB6C) */
    R(0xE6) = a;
    if (!(a & 1u)) {
        mm4_spawn_at(m, x, y, 0x9Du);
        R(O_Y + y) = 0x6Cu;
        R(O_X + y) = 0x94u;
        R(O_TYPE + y) = 0xAEu;
        R(O_BOX + y) = 0x9Au;
        R(O_VXSUB + y) = 0u;
        R(O_VX + y) = 2u;
        return;
    }
    mm4_spawn_at(m, x, y, 0x9Cu);
    R(O_Y + y) = 0x24u;
    R(O_X + y) = 0xACu;
    R(O_TYPE + y) = 0xADu;
    R(O_BOX + y) = 0x8Du;
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    R(0x01) = mm4_dist_x(m, x, &c);
    R(0x03) = R(0x0378) < 0x68u ? 0x28u : 0x3Au;
    R(0x00) = 0u;
    R(0x02) = 0u;
    R(0x0F) = y;
    mm4_divide16(m, x);
    y = R(0x0F);
    R(O_VXSUB + y) = R(0x04);
    R(O_VX + y) = R(0x05);
}

/* $A4FB: his bar filling; full, Mega Man let go. */
static void tako_fill(Mm4Machine *m, uint8_t x)
{
    if (R(0x95) & 7u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xA51Cu);
    R(0x30) = 0u;
    tako_fight(m, x);
}

/* $A487: Mega Man held; his palettes in ($A6EB/$A6F7/$A703), a step every
 * 8 frames; then his bar. */
static void tako(Mm4Machine *m, uint8_t x)
{
    uint8_t y, i;
    if (boss_hold(m, x) != 9u) { return; }
    if (++R(O_V0 + x) & 7u) { return; }
    y = R(O_V1 + x);
    R(0x00) = x;
    for (i = 0u; i != 4u; ++i, ++y) {
        R(0x0604u + i) = R(0x0624u + i) = RD(0xA6EBu + y);
        R(0x0608u + i) = R(0x0628u + i) = RD(0xA6F7u + y);
        R(0x060Cu + i) = R(0x062Cu + i) = RD(0xA703u + y);
    }
    R(0x18) = 0xFFu;
    R(O_V1 + x) = y;
    if (y != 0x0Cu) { return; }
    R(O_V0 + x) = 0x50u;
    R(O_V1 + x) = 0u;
    set_routine(m, x, 0xA4FBu);
    R(0x95) = 0u;
    R(0xBF) = 0u;
    R(0x0132) = 0x8Fu;
    R(O_FLAGS + x) = 0x90u;
    R(0x053C) = 0x91u;
    R(0x053B) = 0x91u;
}

/* $A5A8 (type $AD): the bomb: falling (probe $11) and across; landed, a
 * burst (type $3B, animation $62). */
static void tako_bomb(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_vertical(m, x, 0x11u)) {
        mm4_sub_vx(m, x);
        return;
    }
    mm4_slot_gone(m, x);
    mm4_anim_set(m, x, 0x62u);
    R(O_TYPE + x) = 0x3Bu;
}

/* ---- type $AF: the platforms round Tako Trash's room ($35A5C0) ------------------------------ */

/* $A6D1: Mega Man on it (a px above) carried by $0F across. */
static void plat_carry(Mm4Machine *m, uint8_t x)
{
    uint8_t keep = R(O_Y + x);
    int c;
    --R(O_Y + x);
    c = mm4_player_touch(m, x);
    R(O_Y + x) = keep;
    if (!c) { R(O_X) = (uint8_t)(R(O_X) + R(0x0F)); }
}

/* At the corner $0468 ($A70F: y, $A717: x): the next leg. */
static int plat_at(Mm4Machine *m, uint8_t x)
{
    uint8_t y = R(O_V0 + x);
    return R(O_X + x) == RD(0xA717u + y) && R(O_Y + x) == RD(0xA70Fu + y);
}

/* $A5C0: down a px every other frame (the right-hand one's legs from 4). */
static void plat_down(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_X + x) >= 0x40u) { R(O_V0 + x) = 4u; }
    if (R(0x95) & 1u) { return; }
    ++R(O_Y + x);
    y = R(O_V0 + x);
    if (R(O_Y + x) != RD(0xA70Fu + y) || R(O_X + x) != RD(0xA717u + y)) { return; }
    ++R(O_V0 + x);
    set_routine(m, x, 0xA5FBu);
    R(O_V1 + x) = 0u;
}

/* $A5FB / $A67B: round a corner by the steps $A71F / $A759 (y, x). */
static void plat_turn(Mm4Machine *m, uint8_t x, uint16_t steps, uint16_t next)
{
    uint8_t i;
    if (R(0x95) & 1u) { return; }
    i = R(O_V1 + x);
    R(O_V1 + x) = (uint8_t)(i + 2u);
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + RD(steps + i));
    R(O_X + x) = (uint8_t)(R(O_X + x) + RD(steps + 1u + i));
    R(0x0F) = RD(steps + 1u + i);
    plat_carry(m, x);
    if (!plat_at(m, x)) { return; }
    if (next == 0xA5C0u) {
        set_routine(m, x, next);
        R(O_V0 + x) &= 0xFCu;
    } else {
        ++R(O_V0 + x);
        set_routine(m, x, next);
    }
    R(O_V1 + x) = 0u;
}

/* $A64C: up a px every other frame. */
static void plat_up(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x95) & 1u) { return; }
    --R(O_Y + x);
    y = R(O_V0 + x);
    if (R(O_Y + x) != RD(0xA70Fu + y) || R(O_X + x) != RD(0xA717u + y)) { return; }
    ++R(O_V0 + x);
    set_routine(m, x, 0xA67Bu);
    R(O_V1 + x) = 0u;
}

int mm4_routine_wily1(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    case 0x3A8823u: return 1;                          /* types $01/$60/$80: RTS */
    case 0x35B3FDu: blocks(m, x); return 1;
    case 0x35B423u: blocks_wait(m, x); return 1;
    case 0x35A02Du: daddy(m, x); return 1;
    case 0x35A046u: daddy_wait(m, x); return 1;
    case 0x35A07Bu: daddy_fade(m, x); return 1;
    case 0x35A0B4u: daddy_fill(m, x); return 1;
    case 0x35A0D5u: daddy_rise(m, x); return 1;
    case 0x35A127u: daddy_jump(m, x, c); return 1;
    case 0x35A140u: daddy_jump_wait(m, x); return 1;
    case 0x35A190u: daddy_air(m, x); return 1;
    case 0x35A203u: daddy_landed(m, x); return 1;
    case 0x35A42Au: met_fall(m, x); return 1;
    case 0x35A458u: met_landed(m, x); return 1;
    case 0x3BB7C5u: dispenser(m, x); return 1;
    case 0x3BB860u: dmet(m, x); return 1;
    case 0x3BB892u: dmet_walk(m, x); return 1;
    case 0x35A487u: tako(m, x); return 1;
    case 0x35A4FBu: tako_fill(m, x); return 1;
    case 0x35A51Cu: tako_fight(m, x); return 1;
    case 0x35A5A8u: tako_bomb(m, x); return 1;
    case 0x35A5BDu: mm4_sub_vx(m, x); return 1;        /* type $AE: the ball */
    case 0x35A5C0u: plat_down(m, x); return 1;
    case 0x35A5FBu: plat_turn(m, x, 0xA71Fu, 0xA64Cu); return 1;
    case 0x35A64Cu: plat_up(m, x); return 1;
    case 0x35A67Bu: plat_turn(m, x, 0xA759u, 0xA5C0u); return 1;
    default: return 0;
    }
}
