/* mm4_enemies_wily2.c -- the enemies and bosses of Dr. Wily's castle, stages 3-4 ($22 = $0E, $0F),
 * transcribed (docs/MM456_PORT_PLAN.md, P6).
 *
 * Stage $0E: Mega Man's trip through a teleporter (state $0F, $3C8A70;
 * the teleporters themselves, type $B3 $35A797, are mm4_boss.c's):
 * screen 5's to the teleporter room (screen 9), the room's eight to the
 * Robot Masters' refights (screens $0A, $0D, $0E by $AB), and once the
 * eight are won ($AC = $FF) a ninth to screen $0B: Wily Machine 4 (type
 * $BC).  Stage $0F: the Wily Capsule (type $C4), its defeat and Wily's
 * scene to the end ($30 = $13: the stage loop's timer, then $C7F6's
 * ending, mm4_ending.c). */
#include "core/mm4_enemies.h"

#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_stage.h"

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
#define O_SPAWN   0x0438u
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

/* ---- Mega Man's trip (state $0F, $3C8A70) ----------------------------------------------------- */

/* $3FE5C8: the room a (its $B530 byte) drawn whole at screen $2A with
 * rendering off: the camera, the room, and in the refights' rooms ($F9 =
 * $0A, $0D, $0E) the Robot Master's CHR ($E67A,$AB) streamed in. */
static void room_redraw(Mm4Machine *m, uint8_t a)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6), b;
    R(0x10) = a;
    R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
    mm4_bankswitch(m);
    R(0x9E) = R(0x9F) = RD(0xB300u + R(0x2A));
    WR(0xA000, 1u);
    R(0x23) = 1u;
    R(0x2F) = 1u;
    b = RD(0xB530u + R(0x10));
    if (b & 0x20u) {
        a = 0x20u;
    } else {
        R(0x23) = 8u;
        WR(0xA000, 0u);
        a = (uint8_t)(b & 0xC0u);
    }
    R(0x2B) = (uint8_t)(a | R(0x10));
    R(0x2D) = (uint8_t)(b & 0x0Fu);
    R(0x2E) = 0u;
    R(0x24) = 0u;
    R(0x0F) = R(0x2A);
    for (;;) {                                         /* $E61B: a column a frame */
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);
        mm4_draw_column(m);
        mm4_thread_wait(m);
        if (R(0x2A) != R(0x0F)) { break; }
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
        if (R(0x24) == 0u) { ++R(0x2A); }
    }
    if (R(0x2B) & 0xC0u) { R(0x2A) = R(0x0F); }
    mm4_render_off(m);
    mm4_room_enter(m);
    if (R(0xF9) == 0x0Au || R(0xF9) == 0x0Du || R(0xF9) == 0x0Eu) {
        mm4_chr_stream_begin(m, RD(0xE67Au + R(0xAB)));
    }
    for (;;) {                                         /* $E65B */
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the drawing (rendering off): taken here */
        mm4_chr_stream_step(m);
        if (R(0x19) == 0u) { break; }
        mm4_screen_update_now(m);
    }
    R(0x18) = 0u;
    R(0xEF) = 0u;
    mm4_render_on(m);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
}

/* $8AF7 (and $3EC697 at a stage start, in bank $3E's copy): in the
 * teleporter room Mega Man at the teleporter $AB's place ($8BD5/$8BDD);
 * the eight won ($AC = $FF), the ninth teleporter's pad drawn ($8BE5 into
 * the NMI's buffer) and the teleporter made in slot 23. */
static void ninth(Mm4Machine *m, uint16_t text)
{
    int i;
    for (i = 0x42; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(text + (unsigned)i); }
    R(0x19) = 0xFFu;
    mm4_spawn_at(m, 0u, 0x17u, 0x73u);
    R(O_BOX + 0x17u) = 0x1Cu;
    R(O_TYPE + 0x17u) = 0xB3u;
    R(O_X + 0x17u) = 0x80u;
    R(O_Y + 0x17u) = 0x44u;
}

void mm4_wily_ninth(Mm4Machine *m)
{
    ninth(m, 0xC92Bu);
}

/* $8A70: at the teleporting animation's frame 4, dark, every slot gone;
 * by the room ($2B; the teleporter room's ninth: $0B) Mega Man's place
 * ($8BB9/$8BC7) and the screen ($8B8D; the refights' by $AB from $8B9B),
 * the room drawn ($E5C8 with $8BA3's room), beaming in (state $0A),
 * the light, the music ($16). */
void mm4_teleporter_trip(Mm4Machine *m)
{
    uint8_t y, a;
    R(0x00) = 0x70u;                                   /* the dispatch's JMP ($0000) ($3C80E3) */
    R(0x01) = 0x8Au;
    if (R(O_FRAME) != 4u) { return; }
    R(0x9A) = 0u;
    R(0x06F0) = R(0x06F1) = R(0x06F2) = R(0x06F3) = 0u;
    mm4_fade_out(m);
    mm4_clear_slots(m);
    y = (uint8_t)(R(0x2B) & 0x0Fu);
    if (y == 9u && R(0xAB) == 8u) { y = 0x0Bu; }
    R(O_X) = R(0x27) = RD(0x8BB9u + y);
    R(O_Y) = RD(0x8BC7u + y);
    a = RD(0x8B8Du + y);
    if (a == 0x0Au) {
        y = (uint8_t)(R(0xAB) + 0x0Eu);
        a = RD(0x8B8Du + y);
    }
    R(0x2A) = R(0xF9) = R(O_XHI) = R(0x28) = a;
    room_redraw(m, RD(0x8BA3u + y));
    if (R(0xF9) == 9u) {                               /* $8AF7 */
        y = R(0xAB);
        R(O_X) = R(0x27) = RD(0x8BD5u + y);
        R(O_Y) = RD(0x8BDDu + y);
        if (R(0xAC) == 0xFFu) { ninth(m, 0x8BE5u); }
    }
    R(0x30) = 0x0Au;
    mm4_anim_set(m, 0u, 0x13u);
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    mm4_fade_in(m);
    ++R(0x9A);
    if (R(0xD9) != 0x16u) { mm4_music_x(m, 0x16u, 0xF0u); }   /* X: the fade's $F0 */
}

static void set_routine(Mm4Machine *m, uint8_t x, uint16_t a)
{
    R(O_RLO + x) = (uint8_t)a;
    R(O_RHI + x) = (uint8_t)(a >> 8);
}

/* ---- Mega Man's side of the end ($3C8C65: state $12) ------------------------------------------ */

/* $8C65: state $12, the capsule beaten: down to the floor (animation 7 in
 * the air), then walking ($F413, animation 4) to x $3C, standing there
 * (animation 1, flags $D0). */
void mm4_player_walk_end(Mm4Machine *m)
{
    R(0x00) = 0x65u;                                   /* the dispatch's JMP ($0000) ($3C80E3) */
    R(0x01) = 0x8Cu;
    R(0x33) = 0u;
    R(0x32) = 0u;
    if (!mm4_move_vertical(m, 0u, 0u)) {
        if (R(O_ANIM) != 7u) { mm4_anim_set(m, 0u, 7u); }
        return;
    }
    if (R(O_X) != 0x3Cu) {
        if (R(O_ANIM) != 4u) { mm4_anim_set(m, 0u, 4u); }
        mm4_move_dir_x_free(m, 0u);
        if (R(O_DIR) & 1u) {
            if (R(O_X) == 0x3Cu) { goto stand; }
            if (R(O_X) < 0x3Cu) { return; }
        } else if (R(O_X) > 0x3Cu) {
            return;
        }
        R(O_X) = 0x3Cu;
    }
stand:
    if (R(O_ANIM) != 1u) { mm4_anim_set(m, 0u, 1u); }
    R(O_FLAGS) = 0xD0u;
}

/* ---- Wily Machine 4 (stage $0E, screen $0B; type $BC, $35AA52) -------------------------------- */

/* The machine (slot 22 by the ROM's own LDX #$16s) drawn in the background
 * below an IRQ split ($F0 = 9: its scroll $69/$6A, $FA); slots 20, 21 and
 * 23 are its parts (the spawn list's type $BB / $01 entries), kept at its
 * place by $ABA6. */

/* $ABA6: the parts at the machine's place (the cockpit, slot 23: 48 px
 * right and 8 down; with animation $30 -- the second form -- 32 px right,
 * slots 20/21 below), and the split's scroll from slot 23. */
static void wm_parts(Mm4Machine *m, uint8_t x)
{
    uint8_t a;
    if (R(O_ANIM + x) != 0x30u) {
        R(0x0347) = (uint8_t)(R(O_X + x) + 0x30u);
        R(0x038F) = (uint8_t)(R(O_Y + x) + 8u);
    } else {
        unsigned s;
        R(0x0347) = (uint8_t)(R(O_X + x) + 0x20u);
        R(0x038F) = R(O_Y + x);
        R(0x03A7) = R(O_YHI + x);
        s = (unsigned)R(0x038F) + 0x30u;
        a = (uint8_t)s;
        if (s > 0xFFu || a >= 0xF0u) { a = (uint8_t)(a + 0x10u); }
        R(0x038D) = a;
        R(0x038C) = a;
        R(0x0345) = R(0x0347);
        R(0x0344) = (uint8_t)(R(0x0347) + 0x1Cu);
    }
    R(0x69) = (uint8_t)(0xC0u - R(0x0347));
    a = (uint8_t)(0xAFu - R(0x038F));
    R(0xFA) = a;
    if (R(0x038F) > 0xAFu) {                           /* the borrow: 16 more, the other nametable */
        R(0xFA) = (uint8_t)(a - 0x10u);
        R(0x6A) = 2u;
    }
}

/* $AAB1: down (Y speed $00.80) with the parts to y $70, then its bar
 * filled ($AAD8: a unit every 8 frames, $1C): Mega Man let go, moving
 * ($AB0C: 32 frames down first). */
static void wm_fill(Mm4Machine *m, uint8_t x)
{
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    R(0x30) = 0u;
    set_routine(m, x, 0xAB0Cu);
    R(O_V0 + x) = 0x20u;
    R(O_V1 + x) = 0x28u;
    R(0x053D) = 0x94u;
    R(0x053C) = 0x94u;
}

static void wm_descend(Mm4Machine *m, uint8_t x)
{
    mm4_add_vy(m, x);
    wm_parts(m, x);
    if (R(O_YHI + x) != 0u || R(O_Y + x) != 0x70u) { return; }
    R(0x95) = 0u;
    R(0xBF) = 0u;
    R(0x0132) = 0x8Fu;
    set_routine(m, x, 0xAAD8u);
    wm_fill(m, x);
}

/* $AA6B: once its picture is drawn ($1B), the split set ($F0 = 9, line
 * $C0) and the machine and its parts above the screen ($0390 = $FF),
 * coming down. */
static void wm_drawn(Mm4Machine *m, uint8_t x)
{
    if (R(0x1B) != 0u) { return; }
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0xF1) = 0xC0u;
    R(0xF0) = 9u;
    set_routine(m, x, 0xAAB1u);
    R(O_YHI + x) = 0xFFu;
    R(0x03A7) = 0xFFu;
    R(O_FLAGS + x) = 0x90u;
    R(0x053F) = 0x90u;
    R(0x053D) = 0x90u;
    R(0x053C) = 0x90u;
    R(O_VYSUB + x) = 0x80u;
    R(O_VXSUB + x) = 0x80u;
    R(O_VY + x) = 0u;
    R(O_VX + x) = 0u;
    R(O_DIR + x) = 4u;
}

/* $AA52: Mega Man held and the boss's music ($FD9C); its picture drawn
 * into the background ($1C = $0C, $1B = $80). */
static void wm_arrive(Mm4Machine *m, uint8_t x)
{
    if (mm4_boss_music_hold(m, x) != 9u) { return; }
    R(0x1C) = 0x0Cu;
    R(0x1B) = 0x80u;
    set_routine(m, x, 0xAA6Bu);
    wm_drawn(m, x);
}

/* $AB0C: the first form: up and down (64 frames each way; going up the
 * parts 20/21 shown again, their animations from the start), and a shot
 * (type $BF from slot 23's place + offset $67, animation $95) every
 * $AEDC,$0498 frames. */
static void wm_move(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    mm4_move_dir_y_free(m, x);
    if (!(R(0x053D) & 4u) && R(0x0555) == 0x12u) {
        R(0x053D) = 0x94u;
        R(0x053C) = 0x94u;
    }
    if (--R(O_V0 + x) == 0u) {
        R(O_V0 + x) = 0x40u;
        R(O_DIR + x) ^= 0x0Cu;
        if (R(O_DIR + x) & 8u) {
            R(0x053D) = 0x90u;
            R(0x053C) = 0x90u;
            R(0x0555) = 0u;
            R(0x0554) = 0u;
            R(0x0585) = 0u;
            R(0x0584) = 0u;
        }
    }
    if (R(O_V1 + x) == 0u) {
        R(O_V1 + x) = RD(0xAEDCu + R(O_V2 + x));
        if (!mm4_free_slot_y(m, &y)) {
            R(0x10) = 0x67u;
            mm4_spawn_offset(m, 0x17u, y, 0x95u);
            x = 0x16u;                                 /* LDX #$16 */
            R(O_TYPE + y) = 0xBFu;
            R(O_BOX + y) = 0x8Du;
            R(O_VXSUB + y) = 0xF6u;
            R(O_VX + y) = 1u;
            R(O_VYSUB + y) = 0x63u;
            R(O_VY + y) = 0u;
            R(O_DIR + y) = 6u;
            if (++R(O_V2 + x) == 3u) { R(O_V2 + x) = 0u; }
        }
    }
    --R(O_V1 + x);
    wm_parts(m, x);
}

/* $AC13 (type $BF): a shot held at the cockpit's mouth (slot 23: 40 px
 * left, 16 down) until its animation's frame 7; then animation $96, away
 * ($AC3B: along its speeds). */
static void wm_shot_fly(Mm4Machine *m, uint8_t x)
{
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
}

static void wm_shot(Mm4Machine *m, uint8_t x)
{
    R(O_Y + x) = (uint8_t)(R(0x038F) + 0x10u);
    R(O_X + x) = (uint8_t)(R(0x0347) - 0x28u);
    if (R(O_FRAME + x) != 7u) { return; }
    mm4_anim_set(m, x, 0x96u);
    set_routine(m, x, 0xAC3Bu);
    wm_shot_fly(m, x);
}

/* $AC41 (type $C0, the first form beaten): its energy back, an explosion
 * (type $3C), and in two frames the picture's changes ($AEDF, to $80, into
 * the NMI's buffer); then the second form: the cockpit's animation $93,
 * its own $94, 16 px left and 8 down, box $CD, the bar from 0, slots 20/21
 * gone. */
static void wm_break(Mm4Machine *m, uint8_t x)
{
    uint8_t y, a, i;
    R(O_HP + x) = 0x1Cu;
    R(O_BOX + x) = 0u;
    if (R(O_V0 + x) == 0u && !mm4_free_slot_y(m, &y)) {
        mm4_spawn_at(m, x, y, 0x62u);
        R(O_TYPE + y) = 0x3Cu;
        R(O_BOX + y) = 0u;
    }
    y = R(O_V0 + x);
    R(0x00) = x;
    i = 0u;
    do {
        a = RD(0xAEDFu + y);
        R(0x0780u + i) = a;
        ++i;
        ++y;
    } while (a != 0x80u);
    R(0x19) = a;
    R(O_V0 + x) = y;
    if (++R(O_V1 + x) != 2u) { return; }
    set_routine(m, x, 0xACC5u);
    mm4_anim_set(m, 0x17u, 0x93u);
    mm4_anim_set(m, x, 0x94u);
    R(O_X + x) = (uint8_t)(R(O_X + x) - 0x10u);
    R(O_Y + x) = (uint8_t)(R(O_Y + x) + 8u);
    R(O_BOX + x) = 0xCDu;
    R(0xBF) = 0u;
    mm4_slot_clear(m, 0x15u);
    mm4_slot_clear(m, 0x14u);
}

/* $ACC5: the second form: Mega Man held again, to y $70 a pixel a frame,
 * the bar filled; then moving ($AD16: left first). */
static void wm_arrive2(Mm4Machine *m, uint8_t x)
{
    if (mm4_boss_music_hold(m, x) != 9u) { return; }
    R(0x6A) = 2u;
    if (R(O_Y + x) != 0x70u) {
        if (R(O_Y + x) < 0x70u && ++R(O_Y + x) != 0u) { wm_parts(m, x); return; }
        if (--R(O_Y + x) != 0u) { wm_parts(m, x); return; }
    }
    if ((R(0x95) & 7u) == 0u) {
        mm4_sfx_x(m, 0x29u, x);
        if (++R(0xBF) == 0x1Cu) {
            R(0x30) = 0u;
            set_routine(m, x, 0xAD16u);
            R(O_DIR + x) = 2u;
            R(O_V0 + x) = 1u;
            R(O_V1 + x) = 0x28u;
        }
    }
    wm_parts(m, x);
}

/* $AD16: the second form: across between x $50 and $90, turning at random
 * ($AF8A), and every 40 frames a shot: straight left when Mega Man is to
 * its left or near its height, else aimed ($FB8C, speed 2). */
static void wm_move2(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y, a;
    if (--R(O_V0 + x) == 0u) {
        unsigned s = (unsigned)R(0xE4) + R(0xE7) + (unsigned)(c != 0);
        R(0xE7) = (uint8_t)s;
        R(O_V0 + x) = RD(0xAF8Au + (R(0xE7) & 7u));
        R(O_DIR + x) ^= 3u;
    }
    mm4_move_dir_x_free(m, x);
    R(O_FLAGS + x) = 0x90u;
    if (R(O_DIR + x) & 1u) {
        a = 0x90u;
        if (a >= R(O_X + x)) { goto shots; }
    } else {
        a = 0x50u;
        if (a < R(O_X + x)) { goto shots; }
    }
    R(O_X + x) = a;
    R(O_DIR + x) ^= 3u;
shots:
    if (--R(O_V1 + x) != 0u) { wm_parts(m, x); return; }
    R(O_V1 + x) = 0x28u;
    {
        int cc, aimed = 0;
        if (R(O_X + x) >= R(O_X) && mm4_dist_y(m, x, &cc) >= 0x30u) { aimed = 1; }
        if (mm4_free_slot_y(m, &y)) { wm_parts(m, x); return; }
        R(0x10) = 0x67u;
        mm4_spawn_offset(m, 0x17u, y, 0x95u);
        x = 0x16u;                                     /* LDX #$16 */
        if (!aimed) {
            R(O_VXSUB + y) = 0u;
            R(O_VX + y) = 2u;
            R(O_DIR + y) = 2u;
        } else {
            R(0x0E) = x;
            R(0x0F) = y;
            R(0x02) = 0u;
            R(0x03) = 2u;
            mm4_aim_speed(m, y);
            R(O_DIR + y) = R(0x0C);
        }
        R(O_FLAGS + y) = 0x90u;
        R(O_TYPE + y) = 0xBFu;
        R(O_BOX + y) = 0x8Du;
    }
    wm_parts(m, x);
}

/* $AE16: sunk: the split off, the cockpit and slots 8-21 gone, animation
 * $97 at the cockpit's x, 16 pieces, up and away ($AE4F); off the top and
 * Mega Man on his feet ($AE61): gone, the victory (music $0C, state $0B),
 * slots 1-4 cleared ($FDDE). */
static void wm_away_end(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x30) >= 3u) { return; }
    mm4_slot_gone(m, x);
    mm4_music_x(m, 0x0Cu, x);
    R(0x30) = 0x0Bu;
    R(0x0148) = 0xFFu;
    for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
}

static void wm_away(Mm4Machine *m, uint8_t x)
{
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) == 0u) { return; }
    set_routine(m, x, 0xAE61u);
    wm_away_end(m, x);
}

static void wm_final(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0xFA) = 0u;
    mm4_slot_clear(m, 0x17u);
    for (y = 0x15u; y != 7u; --y) { mm4_slot_clear(m, y); }
    mm4_anim_set(m, x, 0x97u);
    R(O_X + x) = R(0x0347);
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 1u;
    mm4_boss_pieces(m, x);
    set_routine(m, x, 0xAE4Fu);
    wm_away(m, x);
}

/* $ADD6 (type $27, the second form beaten): sinking ($00.33 a frame) with
 * explosions (type $3C from the cockpit) every 8 frames, to y $88. */
static void wm_sink(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    R(O_VYSUB + x) = 0x33u;
    R(O_VY + x) = 0u;
    mm4_add_vy(m, x);
    wm_parts(m, x);
    if ((R(0x95) & 7u) == 0u && !mm4_free_slot_y(m, &y)) {
        mm4_spawn_at(m, 0x17u, y, 0x62u);
        x = 0x16u;                                     /* LDX #$16 */
        R(O_TYPE + y) = 0x3Cu;
        R(O_BOX + y) = 0u;
    }
    if (R(O_Y + x) == 0x88u) { set_routine(m, x, 0xAE16u); }
}

/* ---- the Wily Capsule (stage $0F, screen 6; type $C4, $35B4EB) -------------------------------- */

/* $B507: its bar filled (a unit every 8 frames); full, Mega Man let go
 * and the capsule off ($B529). */
static void cap_fill(Mm4Machine *m, uint8_t x)
{
    if ((R(0x95) & 7u) != 0u) { return; }
    mm4_sfx_x(m, 0x29u, x);
    if (++R(0xBF) != 0x1Cu) { return; }
    set_routine(m, x, 0xB529u);
    R(0x30) = 0u;
}

/* $B4EB: Mega Man held, the boss's music ($45), the bar. */
static void cap_arrive(Mm4Machine *m, uint8_t x)
{
    if (mm4_boss_music_hold(m, x) != 9u) { return; }
    R(0x95) = 0u;
    R(0xBF) = 0u;
    R(0x0132) = 0x8Fu;
    set_routine(m, x, 0xB507u);
    cap_fill(m, x);
}

/* $B529: to a place at random ($B8AA/$B890, by $E4 = $E4 + $E5 + the
 * dispatch's carry), a ball (type $C5, not drawn yet) at another ($B8BA/
 * $B8A0, by $E5 = $E4 + $E6) with four sparks (type $4D: $B0F4's paths,
 * from $B8C2 by the ball's place) flying in to it; then waiting ($B5EF). */
static void cap_warp(Mm4Machine *m, uint8_t x, int c)
{
    uint8_t y;
    unsigned s = (unsigned)R(0xE4) + R(0xE5) + (unsigned)(c != 0);
    R(0xE4) = (uint8_t)s;
    y = (uint8_t)(RD(0xB8AAu + (R(0xE4) & 0x0Fu)) << 1);
    R(O_Y + x) = RD(0xB890u + y);
    R(O_X + x) = RD(0xB891u + y);
    R(0xE5) = (uint8_t)(R(0xE4) + R(0xE6));            /* the ASL's carry: clear */
    R(0x10) = (uint8_t)(RD(0xB8BAu + (R(0xE5) & 7u)) << 1);
    if (mm4_free_slot_y(m, &y)) { return; }
    mm4_spawn_at(m, x, y, 0x18u);
    R(O_FLAGS + y) = 0x94u;
    R(O_TYPE + y) = 0xC5u;
    R(O_BOX + y) = 0x8Du;
    R(0x00) = x;
    R(O_Y + y) = RD(0xB8A0u + R(0x10));
    R(O_X + y) = RD(0xB8A1u + R(0x10));
    R(0x11) = 3u;
    R(0x12) = (uint8_t)(R(0x10) << 3);
    do {
        uint8_t k;
        if (mm4_free_slot_y(m, &y)) { return; }
        mm4_spawn_at(m, x, y, 0x17u);
        R(O_TYPE + y) = 0x4Du;
        R(O_BOX + y) = 0u;
        R(0x00) = x;
        k = R(0x12);
        R(O_YHI + y) = RD(0xB8C2u + k);
        R(O_Y + y) = RD(0xB8C3u + k);
        R(O_XHI + y) = RD(0xB8C4u + k);
        R(O_X + y) = RD(0xB8C5u + k);
        R(O_V0 + y) = RD(0xB916u + R(0x11));
        R(0x12) = (uint8_t)(R(0x12) + 4u);
    } while (!(--R(0x11) & 0x80u));
    set_routine(m, x, 0xB5EFu);
    R(O_V0 + x) = RD(0xB912u + (R(0xE4) & 1u));
    R(O_V1 + x) = RD(0xB914u + (R(0xE5) & 1u));
}

/* $B5EF: shown ($0468 frames, while drawn), then hidden (flags $94) until
 * $0480 runs out: off again. */
static void cap_wait(Mm4Machine *m, uint8_t x)
{
    if (R(O_V0 + x) != 0u) {
        if (R(O_FLAGS + x) & 4u) { return; }
        if (--R(O_V0 + x) != 0u) { return; }
        R(O_FLAGS + x) = 0x94u;
    }
    if (--R(O_V1 + x) != 0u) { return; }
    set_routine(m, x, 0xB529u);
}

/* $B665/$B66E: the ball: the backdrop back ($0610 = $0F), 21 frames
 * (at 16 the capsule's animation $30), then on along its aim; gone off
 * the screen's height. */
static void ball_fly(Mm4Machine *m, uint8_t x, int first)
{
    if (!first) {
        R(0x0610) = 0x0Fu;
        R(0x18) = 0xFFu;
    }
    if (R(O_V0 + x) != 0u) {
        if (R(O_V0 + x) == 0x10u) { mm4_anim_set(m, 0x17u, 0x30u); }
        if (--R(O_V0 + x) != 0u) { return; }
    }
    mm4_move_dir_x_free(m, x);
    mm4_move_dir_y_free(m, x);
    R(O_FLAGS + x) = 0x90u;
    if (R(O_YHI + x) != 0u) { mm4_slot_gone(m, x); }
}

/* $B615 (type $C5): the ball, hidden until slots 8-22 (but the boss's,
 * $EB) are empty -- the sparks in; then shown, aimed at Mega Man ($FB8C,
 * speed 4), the backdrop a flash ($20), the capsule's animation $16 (its
 * flash cleared, slot 23's flags $90). */
static void ball(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0x16u; y != 7u; --y) {
        if (y != R(0xEB) && R(O_TYPE + y) != 0u) { return; }
    }
    R(O_FLAGS + x) = 0x90u;
    R(0x02) = 0u;
    R(0x03) = 4u;
    mm4_aim_speed(m, x);
    R(O_DIR + x) = R(0x0C);
    set_routine(m, x, 0xB665u);
    R(O_V0 + x) = 0x15u;
    R(0x0610) = 0x20u;
    R(0x18) = 0xFFu;
    mm4_anim_set(m, 0x17u, 0x16u);
    R(0x05B8u + 0x17u) = 0u;
    R(0x053F) = 0x90u;
    ball_fly(m, x, 1);
}

/* $B858: the capsule gone in a flashing backdrop (sound $36 every 8
 * frames), 150 frames; then the end: state $13, 120 frames ($0133). */
static void cap_last(Mm4Machine *m, uint8_t x)
{
    if ((R(O_V0 + x) & 7u) == 0u) { mm4_sfx_x(m, 0x36u, x); }
    R(0x0610) = 0x0Fu;
    if (R(O_V0 + x) & 0x10u) { R(0x0610) = 0x16u; }
    R(0x18) = 0xFFu;
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_slot_gone(m, x);
    R(0x30) = 0x13u;
    R(0x0133) = 0x78u;
    R(0x0134) = 0u;
}

/* $B82D: 60 frames, then Wily (animation $1E) at $80,$27, for the last
 * ($B858). */
static void cap_kneel(Mm4Machine *m, uint8_t x)
{
    if (R(O_ANIM + x) == 0x1Eu) { return; }
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_anim_set(m, x, 0x1Eu);
    R(O_X + x) = 0x80u;
    R(O_Y + x) = 0x27u;
    R(O_V0 + x) = 0x96u;
    set_routine(m, x, 0xB858u);
}

/* $B811: animation $1B to its frame $0C, then animation 0, 60 frames
 * ($B82D). */
static void cap_beg(Mm4Machine *m, uint8_t x)
{
    if (R(O_FRAME + x) != 0x0Cu) { return; }
    mm4_anim_set(m, x, 0u);
    set_routine(m, x, 0xB82Du);
    R(O_V0 + x) = 0x3Cu;
}

/* $B7F8: 60 frames held at the first frame, then animation $1B ($B811). */
static void cap_pause(Mm4Machine *m, uint8_t x)
{
    R(O_TIMER + x) = 0u;
    if (--R(O_V0 + x) != 0u) { return; }
    mm4_anim_set(m, x, 0x1Bu);
    set_routine(m, x, 0xB811u);
    cap_beg(m, x);
}

/* $B7D5: every other frame, 256 counts; then 60 frames still ($B7F8). */
static void cap_wait2(Mm4Machine *m, uint8_t x)
{
    if ((R(0x95) & 1u) != 0u) { return; }
    if (--R(O_V0 + x) != 0u) { return; }
    set_routine(m, x, 0xB7F8u);
    R(O_V0 + x) = 0x3Cu;
    R(O_FRAME + x) = 0u;
    R(O_TIMER + x) = 0u;
}

/* $B7AF: Wily falling (at x $C0) to the floor: animation $1A, music $46
 * ($B7D5). */
static void cap_fall(Mm4Machine *m, uint8_t x)
{
    if (!mm4_move_vertical(m, x, 0u)) { return; }
    if (R(O_ANIM + x) == 0x1Au) { return; }
    mm4_anim_set(m, x, 0x1Au);
    mm4_music_x(m, 0x46u, x);
    R(O_V0 + x) = 0u;
    set_routine(m, x, 0xB7D5u);
}

/* $B721: Mega Man at x $3C: the palette ($B924) faded in, 16 a step every
 * 16 frames from $30 ($FD = 2); past it, Wily at $C0, top, falling
 * ($B7AF), the palette animation $AD, five pieces of the capsule (type
 * $60, animation $1D, from slot 23: $B91A/$B91F). */
static void cap_scene(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    int i;
    if (R(O_X) != 0x3Cu || (R(0x95) & 0x0Fu) != 0u) { return; }
    for (i = 0x0F; i >= 0; --i) {
        uint8_t a = RD(0xB924u + (unsigned)i);
        a = a >= R(O_V0 + x) ? (uint8_t)(a - R(O_V0 + x)) : 0x0Fu;
        R(0x0600u + (unsigned)i) = a;
        R(0x0620u + (unsigned)i) = a;
    }
    R(0x18) = 0xFFu;
    R(0xFD) = 2u;
    if (R(O_V0 + x) >= 0x10u) {
        R(O_V0 + x) = (uint8_t)(R(O_V0 + x) - 0x10u);
        return;
    }
    R(O_V0 + x) = (uint8_t)(R(O_V0 + x) - 0x10u);
    set_routine(m, x, 0xB7AFu);
    R(O_X + x) = 0xC0u;
    R(O_Y + x) = 0u;
    R(O_YHI + x) = 0u;
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 0u;
    R(0x06F4) = 0u;
    R(0x06F8) = 0u;
    R(0x06F0) = 0xADu;
    R(0x10) = x;
    for (R(0x11) = 4u; !(R(0x11) & 0x80u); --R(0x11)) {
        if (mm4_free_slot_y(m, &y)) { break; }
        mm4_spawn_at(m, 0x17u, y, 0x1Du);
        R(O_TYPE + y) = 0x60u;
        R(O_BOX + y) = 0u;
        R(O_Y + y) = RD(0xB91Au + R(0x11));
        R(O_X + y) = RD(0xB91Fu + R(0x11));
    }
}

/* $B6D7: the pieces gone ($1B: the picture's changes drawn; slots 5-22
 * empty) and Mega Man on his feet: he faces the left ($3C), walks there
 * (state $12), slots 1-4 cleared, the bars off, $30 = 48 ($B721). */
static void cap_clear(Mm4Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(0x1B) != 0u) { return; }
    for (y = 0x16u; y != 4u; --y) {
        if (R(O_TYPE + y) != 0u) { return; }
    }
    if (R(0x30) >= 3u) { return; }
    R(O_DIR) = 1u;
    if (R(O_X) >= 0x3Cu) { R(O_DIR) = 2u; }
    R(0x30) = 0x12u;
    for (y = 4u; y != 0u; --y) { mm4_slot_clear(m, y); }
    set_routine(m, x, 0xB721u);
    R(O_V0 + x) = 0x30u;
    R(0x95) = 0u;
    R(0x0130) = 0u;
    R(0x0131) = 0u;
    R(0x0132) = 0u;
    cap_scene(m, x);
}

/* $B6BD: up (Y speed 4) until off the top ($0390); then the capsule's
 * changes drawn ($1B = $80, $1C = 7), waiting ($B6D7). */
static void cap_rise(Mm4Machine *m, uint8_t x)
{
    (void)mm4_sub_vy(m, x);
    if (R(O_YHI + x) == 0u) { return; }
    set_routine(m, x, 0xB6D7u);
    R(0x1B) = 0x80u;
    R(0x1C) = 7u;
    cap_clear(m, x);
}

/* $B697 (type $CB, the capsule beaten): 16 pieces (twice as fast in
 * stage $0F), animation $19, up and away ($B6BD). */
static void cap_dead(Mm4Machine *m, uint8_t x)
{
    R(O_BOX + x) = 0u;
    mm4_boss_pieces(m, x);
    mm4_anim_set(m, x, 0x19u);
    set_routine(m, x, 0xB6BDu);
    R(O_VYSUB + x) = 0u;
    R(O_VY + x) = 4u;
    R(O_FLAGS + x) = 0x90u;
    cap_rise(m, x);
}

int mm4_routine_wily2(Mm4Machine *m, uint8_t x, uint32_t key, int c)
{
    switch (key) {
    /* Wily Machine 4 */
    case 0x35AA52u: wm_arrive(m, x); return 1;
    case 0x35AA6Bu: wm_drawn(m, x); return 1;
    case 0x35AAB1u: wm_descend(m, x); return 1;
    case 0x35AAD8u: wm_fill(m, x); return 1;
    case 0x35AB0Cu: wm_move(m, x); return 1;
    case 0x35AC13u: wm_shot(m, x); return 1;
    case 0x35AC3Bu: wm_shot_fly(m, x); return 1;
    case 0x35AC41u: wm_break(m, x); return 1;
    case 0x35ACC5u: wm_arrive2(m, x); return 1;
    case 0x35AD16u: wm_move2(m, x, c); return 1;
    case 0x35ADD6u: wm_sink(m, x); return 1;
    case 0x35AE16u: wm_final(m, x); return 1;
    case 0x35AE4Fu: wm_away(m, x); return 1;
    case 0x35AE61u: wm_away_end(m, x); return 1;
    /* the Wily Capsule */
    case 0x35B4EBu: cap_arrive(m, x); return 1;
    case 0x35B507u: cap_fill(m, x); return 1;
    case 0x35B529u: cap_warp(m, x, c); return 1;
    case 0x35B5EFu: cap_wait(m, x); return 1;
    case 0x35B615u: ball(m, x); return 1;
    case 0x35B665u: ball_fly(m, x, 0); return 1;
    case 0x35B697u: cap_dead(m, x); return 1;
    case 0x35B6BDu: cap_rise(m, x); return 1;
    case 0x35B6D7u: cap_clear(m, x); return 1;
    case 0x35B721u: cap_scene(m, x); return 1;
    case 0x35B7AFu: cap_fall(m, x); return 1;
    case 0x35B7D5u: cap_wait2(m, x); return 1;
    case 0x35B7F8u: cap_pause(m, x); return 1;
    case 0x35B811u: cap_beg(m, x); return 1;
    case 0x35B82Du: cap_kneel(m, x); return 1;
    case 0x35B858u: cap_last(m, x); return 1;
    default: return 0;
    }
}
