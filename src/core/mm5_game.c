/* mm5_game.c -- Mega Man 5's main thread ($DDE8) and the game's ($DE70),
 * transcribed.  See mm5_game.h. */
#include "core/mm5_game.h"

#include "core/mm5_camera.h"
#include "core/mm5_enemies.h"
#include "core/mm5_front.h"
#include "core/mm5_menu.h"
#include "core/mm5_objects.h"
#include "core/mm5_player.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define WR(a, v)  mm5_wr(m, (uint16_t)(a), (uint8_t)(v))

/* ---- the stage's start ($D311) ------------------------------------------------------ */

/* The X $C29C leaves: the queue's end. */
static uint8_t queue_end(Mm5Machine *m)
{
    uint8_t x = 0u;
    while (!(R(0x0780u + x) & 0x80u)) { x = (uint8_t)(x + R(0x0782u + x) + 4u); }
    return x;
}

/* Bank $0B $814D: a checkpoint's CHR banks, CHR animation and colours
 * ($68: the set, $8194/$81A8), once. */
static void checkpoint_look(Mm5Machine *m)
{
    unsigned p;
    uint8_t y = R(0x68);
    if (y == 0u) { return; }
    R(0x00) = RD(0x8194u + y);
    R(0x01) = RD(0x81A8u + y);
    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    R(0x68) = 0u;
    R(0xEA) = RD(p);
    R(0xEB) = RD(p + 1u);
    R(0x05D0) = RD(p + 3u);
    R(0x05D2) = 0u;
    R(0x05D1) = 0u;
    for (y = 4u; y < 0x14u; ++y) { R(0x061Cu + y) = RD(p + y); }
    for (; y < 0x18u; ++y) {
        R(0x05DCu + y) = RD(p + y);
        R(0x05E4u + y) = 0u;
        R(0x05E0u + y) = 0u;
    }
}

/* Bank $0B $8000: Wily 3's teleporter room ($26 = $0E, screen 3) come
 * into: each Robot Master beaten ($6B, bit by bit) his teleporter drawn
 * over ($80AB's queue at $80CD's place, the attribute bits $80CF) and its
 * spawn taken for good ($0100 from $AD's index on, $F2B2); the ninth's
 * spawn taken too, but for all eight ($6B = $FF): then free, the room's
 * blocks ($812C: $06C0.., $43 = $20) and the way on drawn ($80E5). */
static void teleporter_room(Mm5Machine *m)
{
    uint8_t x, y;
    R(0x10) = R(0x6B);
    R(0x11) = R(0xAD);                                /* the spawn list's next index */
    R(0x12) = 0x15u;
    for (;;) {
        unsigned c = R(0x10) & 1u;
        R(0x10) = (uint8_t)(R(0x10) >> 1);
        if (c) {
            unsigned v;
            int i;
            for (i = 0x21; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x80ABu + (unsigned)i); }
            y = R(0x12);
            R(0x0780) = R(0x0787) = R(0x078E) = R(0x0795) = RD(0x80CDu + y);
            v = RD(0x80CEu + y);
            R(0x0781) = (uint8_t)v;
            v = (v & 0xFFu) + 0x20u;                  /* CLC; ADC #$20 (the carry on) */
            R(0x0788) = (uint8_t)v;
            v = (v & 0xFFu) + 0x20u + (v >> 8);
            R(0x078F) = (uint8_t)v;
            v = (v & 0xFFu) + 0x20u + (v >> 8);
            R(0x0796) = (uint8_t)v;
            R(0x079D) = (uint8_t)(RD(0x80CFu + y) | R(0x079D));
            mm5_update_now(m);
            x = (uint8_t)(R(0x11) & 7u);
            y = (uint8_t)(R(0x11) >> 3);
            R(0x0100u + y) = (uint8_t)(R(0x0100u + y) | RD(0xF2B2u + x));
        }
        ++R(0x11);
        R(0x12) = (uint8_t)(R(0x12) - 3u);
        if (R(0x12) & 0x80u) { break; }
    }
    x = (uint8_t)(R(0x11) & 7u);
    y = (uint8_t)(R(0x11) >> 3);
    R(0x0100u + y) = (uint8_t)(R(0x0100u + y) | RD(0xF2B2u + x));
    if (R(0x6B) != 0xFFu) { return; }
    R(0x0100u + y) = (uint8_t)(R(0x0100u + y) & RD(0xF2BAu + x));
    R(0x43) = 0x20u;
    for (y = 0x20u; y != 0xFFu; --y) { R(0x06BFu + y) = RD(0x812Cu + y); }
    for (y = 0x47u; y != 0xFFu; --y) { R(0x0780u + y) = RD(0x80E5u + y); }
    mm5_update_now(m);
}

/* The boss-room knob's table (m->boss_room; tools/mm5_knobs.lua's
 * MM5_BOSS_ROOM=1), per stage $26 0-7: the boss room's screen ($F9, $69),
 * its room ($29, as the checkpoint table keeps it: $A950's index), the
 * look of the stage's last checkpoint ($68: CHR banks, animation and
 * colours) and Mega Man's X ($0330: $18, where the ROM's shutter scroll
 * leaves him).  Measured on the ROM (the boss tapes, tools/mm5_tapes/
 * <stage>_boss.rle): the frame the shutter's scroll ends in the room. */
const uint8_t mm5_boss_rooms[8][4] = {
    { 0x15u, 0x0Bu, 0x01u, 0x18u },                    /* 0 Gravity Man */
    { 0x43u, 0x0Eu, 0x03u, 0x18u },                    /* 1 Wave Man */
    { 0x21u, 0x14u, 0x05u, 0x18u },                    /* 2 Stone Man */
    { 0x1Bu, 0x0Fu, 0x06u, 0x18u },                    /* 3 Gyro Man */
    { 0x16u, 0x0Bu, 0x07u, 0x18u },                    /* 4 Star Man */
    { 0x1Cu, 0x08u, 0x08u, 0x18u },                    /* 5 Charge Man */
    { 0x1Cu, 0x0Eu, 0x0Au, 0x18u },                    /* 6 Napalm Man */
    { 0x1Cu, 0x11u, 0x0Cu, 0x18u },                    /* 7 Crystal Man */
};

/* $D311-$D45F: dark, everything reset, the first screen ($F9) drawn with
 * rendering off, the room ($29), the palettes, the music, the weapon's
 * colours, the light. */
static void stage_start(Mm5Machine *m)
{
    uint8_t y, x;
    int i;
    if (!m->knobs_done && (m->warp || m->spawn_only >= 0 || m->ac > 0 || (m->boss_room && R(0x26) < 8u))) {   /* (tools/mm5_knobs.lua's, at $D311) */
        m->knobs_done = 1;
        if (m->ac > 0) { R(0x6B) = (uint8_t)(m->ac - 1); }
        if (m->warp) {
            unsigned k = 0x17u * 0x2000u + 0x116Cu + (unsigned)R(0x6C) * 6u - (m->warp == 2 ? 3u : 0u);   /* (2: the first one, $179169) */
            R(0xF9) = m->rom.prg[k];
            R(0x29) = m->rom.prg[k + 1u];
            R(0x68) = m->rom.prg[k + 2u];
            R(0x69) = m->rom.prg[k];
        }
        if (m->boss_room && R(0x26) < 8u) {           /* (the boss room: its screen, room, look, his X) */
            const uint8_t *b = mm5_boss_rooms[R(0x26)];
            R(0xF9) = b[0];
            R(0x29) = b[1];
            R(0x68) = b[2];
            R(0x69) = b[0];
            R(0x0330) = b[3];
        }
        if (m->spawn_only >= 0) {
            for (i = 0; i < 0x10; ++i) { R(0x0100u + (unsigned)i) = 0xFFu; }
            R(0x0100u + ((unsigned)m->spawn_only >> 3)) =
                (uint8_t)(0xFFu - m->rom.prg[0x1Fu * 0x2000u + 0x12B2u + ((unsigned)m->spawn_only & 7u)]);
        }
    }
    R(0x95) = 0u;
    mm5_fade_out(m);
    ++R(0x1B);
    mm5_clear_oam(m, 0u);
    mm5_clear_slots(m);
    m->wide_spawn = m->wide_spawn_req;                 /* (WIDE SPAWN latched: no object out) */
    mm5_reset_vars(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    R(0x24) = R(0xF9);
    R(0x0348) = R(0xF9);
    R(0x27) = RD(0xD4C2u + R(0x26));
    for (;;) {                                         /* $D33A: a column at a time, 33 */
        mm5_column_queue(m);
        WR(0x2000, R(0xFF) | 0x04u);
        R(0x1A) = 0u;
        mm5_screen_update(m, 0u);
        WR(0x2000, R(0xFF));
        if (R(0x24) != R(0xF9)) { break; }
        R(0x25) = (uint8_t)((R(0x25) + 1u) & 0x1Fu);
        if (R(0x25) == 0u) { ++R(0x24); }
    }
    x = queue_end(m);
    mm5_lag_count(m);                                  /* an NMI after the last column: before the music */
    R(0xF6) = R(0x26);                                 /* $D364 */
    mm5_bankswitch(m);
    for (i = 0x0F; i >= 0; --i) {
        R(0x0620u + (unsigned)i) = RD(0xA988u + (unsigned)i);
        R(0x0630u + (unsigned)i) = RD(0xD4B2u + (unsigned)i);
        if (i < 4) {
            R(0x05F0u + (unsigned)i) = RD(0xA998u + (unsigned)i);
            R(0x05F4u + (unsigned)i) = 0u;
            R(0x05F8u + (unsigned)i) = 0u;
        }
    }
    R(0x0630) = R(0x0620);
    R(0xEA) = RD(0xA980);
    R(0xEB) = RD(0xA981);
    R(0xAD) = R(0xAE) = RD(0xAC00u + R(0xF9));
    R(0x28) = 1u;
    R(0xAC) = 1u;
    R(0x03A8) = 0x4Cu;
    R(0x03C0) = 1u;
    y = R(0x29);
    R(0x00) = y;
    R(0x2A) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
    R(0x2B) = 0u;
    R(0x29) = (uint8_t)((RD(0xA950u + y) & 0xE0u) | R(0x00));
    if (R(0x29) & 0x20u) {
        R(0x29) = (uint8_t)(R(0x29) & 0x3Fu);
        mm5_mirroring(m, 1u);
    } else {
        R(0x24) = R(0xF9);
        mm5_mirroring(m, 0u);
    }
    if (RD(0xA968u + R(0x00)) & 0x80u) { mm5_shutter_close(m); }
    {                                                  /* $F32D */
        uint8_t f5 = R(0xF5), f6 = R(0xF6);
        uint8_t a = (uint8_t)(RD(0xA968u + (R(0x29) & 0x1Fu)) & 0x3Fu);
        R(0xF5) = 0u;
        R(0xF6) = R(0x26);
        mm5_bankswitch(m);
        if (a != 0u) {                                 /* the palette's path leaves X = $10 */
            unsigned p = 0x809Eu + ((unsigned)(uint8_t)(a - 1u) << 3);
            if (RD(p) & 0x80u) { x = 0x10u; }
        }
        mm5_room_palette(m);
        R(0xF6) = f6;
        R(0xF5) = f5;
        mm5_bankswitch(m);
    }
    if (m->faults) { return; }
    mm5_music(m, RD(0xD4D2u + R(0x26)), x);
    mm5_lag_at(m, MM5_AT_MUSIC);
    R(0xF5) = 1u;
    mm5_bankswitch(m);
    R(0xED) = RD(0x85F1u + R(0x50));
    y = (uint8_t)(R(0x50) << 2);
    R(0x0631) = RD(0x854Bu + y);
    R(0x0632) = RD(0x854Cu + y);
    R(0x0633) = RD(0x854Du + y);
    R(0x44) = R(0xFC);
    R(0x45) = R(0xFA);
    R(0x3E) = R(0x0378);
    R(0x3D) = R(0x0348);
    R(0x3C) = R(0x0330);
    R(0xF5) = 0x0Bu;
    mm5_bankswitch(m);
    checkpoint_look(m);
    if (R(0x26) == 0x0Eu && R(0xF9) == 3u) { teleporter_room(m); }
    if (R(0x26) == 0x0Bu && R(0x69) == 4u) {          /* $D474: Dark Man 4's room, again: $06C0.. from $1B:$8F7F */
        uint8_t y = 0x36u, x = 0x28u;
        R(0xF5) = 0x1Bu;
        mm5_bankswitch(m);
        R(0x43) = x;
        do {
            R(0x06BCu + x) = RD(0x8F7Fu + y);
            R(0x06BDu + x) = RD(0x8F80u + y);
            R(0x06BEu + x) = RD(0x8F81u + y);
            R(0x06BFu + x) = RD(0x8F82u + y);
            y = (uint8_t)(y - 6u);
            x = (uint8_t)(x - 4u);
        } while (x != 0u);
    }
    mm5_render_on(m);
    mm5_wait(m, 1u);
    R(0x1B) = 0u;
    mm5_fade_in(m);
}

/* $1ED460: the stage started again where $F9/$29 say (a teleporter's
 * room, Wily 3), the banks kept, $95 up. */
void mm5_stage_restart(Mm5Machine *m)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    stage_start(m);
    ++R(0x95);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
}

/* ---- the Boss Gauntlet's win flow (m->ga, core/ga_flow.h; MM5_GA_FLOW=1) ------------------
 *
 * What MM2's gauntlet does after a win, in MM5's own terms.  The ROM's
 * defeat: the shot that takes his last unit ($1C81B3) makes his slot type
 * $B4 ($87C3), whose routine ($0AA129) empties slots 8-23 but his, stops
 * the music and throws his sixteen pieces (type 3); then $0AA1C5 waits $FF
 * frames (Mega Man free, state 0) and puts him in the victory ($30 = $18:
 * the jingle $11, $6E, the weapon $0F, out $10, the select).  A refight in
 * Wily 3 ($26 = $0E) turns his slot into the way back there ($0AA1B5).
 * The hooks, flag-gated RAM pokes mirrored by tools/mm5_knobs.lua at the
 * same PCs (with ga.on == 0 none of this runs):
 *   $1C805B (the kill, kill_boss; the shots' test after each routine, $A6
 *         the slot): from his (slot $56, the bar on, not $B3/$B4)
 *         ga_kill-th pass on, his energy 1, his flash 0 and a buster shot
 *         (slot 1, type $70) on him -- the ROM's own hit does the rest;
 *   $0AA1C5 (his defeat's wait, X his slot): the first pass BEATEN (his
 *         energy to ga.hurt); once no piece (type 3) is left in slots 6-23
 *         -- or $3F passes on, with slots 8-23 free for the drops (at most
 *         $EF passes) -- the drops: MM5's items (type $57: $ADCC's
 *         fall, $ADED's pickup, no time out; animations $74/$75 energy,
 *         $76/$77 weapon) in the first free slots of 8-23 at his height,
 *         x -/+ $18/$38 -- and the exit: his slot made Wily 3's teleporter
 *         (type $AF, $03A41D: Mega Man on the ground in it, state $15 and
 *         the beam) on the far side, on the floor, drawn as Mega Man's own
 *         beam (animation $13 in bank $12, the teleporter's); its wait
 *         left at 2, so the ROM's $A1C5 goes on and returns (no victory);
 *   $03A41D (the teleporter's routine, X its slot): the exit's animation
 *         timer ($0570) 0 each pass -- the beam's frame held, a still beam.
 * Touched: TAKEN ($30 = $15), and as the beam's animation comes round to
 * its frame 0 -- before $1B89F3 would start the room behind it -- the run
 * comes back WON as a won stage does ($6E his bit, his weapon full). */

#define GA_FLOOR_Y 0xB4u                          /* the exit's Y: Mega Man's on the floor, each room flat ($18-$D8) */
static const uint8_t k_ga_item[4][2] = {          /* GA_FLOW_* $76-$79: the item's animation, its fall's probe ($AF20/$AF25) */
    { 0x74u, 0x23u }, { 0x75u, 0x13u }, { 0x76u, 0x23u }, { 0x77u, 0x13u } };

static int ga_on(const Mm5Machine *m)
{
    return m->ga.on && m->boss_room && R(0x26) < 8u;
}

void mm5_ga_kill(Mm5Machine *m, uint8_t x)
{
    unsigned n = m->ga_kill ? m->ga_kill : 120u;
    uint8_t t = R(0x0300u + x);
    if (!m->kill_boss || !ga_on(m) || m->ga.state != GA_FLOW_FIGHT) { return; }
    if (x != R(0x56) || !(R(0x2F) & 0x80u) || t == 0u || t == 0xB3u || t == 0xB4u) { return; }
    if (m->ga_kill_count < 0xFFFFu) { ++m->ga_kill_count; }
    if (m->ga_kill_count < n) { return; }
    R(0x0450u + x) = 1u;                              /* his energy: one hit from death */
    R(0x05B8u + x) = 0u;                              /* (not flashing: the hit counts) */
    R(0x0301u) = 0x70u;                               /* the hit: a buster shot on him */
    R(0x0529u) = 0x80u;
    R(0x0331u) = R(0x0330u + x);
    R(0x0349u) = R(0x0348u + x);
    R(0x0379u) = R(0x0378u + x);
    R(0x0391u) = 0u;
}

void mm5_ga_defeat_wait(Mm5Machine *m, uint8_t x)
{
    uint8_t px, y, i, side;
    if (!ga_on(m) || m->ga.state >= GA_FLOW_DROPS) { return; }
    if (m->ga.state == GA_FLOW_FIGHT) {
        m->ga.state = GA_FLOW_BEATEN;
        if (m->ga.hurt >= 1u && m->ga.hurt <= 28u) { R(0xB0) = (uint8_t)(0x80u | m->ga.hurt); }
    }
    if (R(0x0468u + x) > 0x10u) {                     /* his pieces gone -- or $3F passes on, slots */
        uint8_t pieces = 0u, room = 0u, want = 0u;    /* free for the drops (at most $EF passes) */
        for (y = 6u; y < 0x18u; ++y) {
            if (R(0x0300u + y) == 3u) { ++pieces; }
            if (y >= 8u && R(0x0300u + y) == 0u) { ++room; }
        }
        for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
            if (m->ga.drops[i] >= GA_FLOW_BIG_HEALTH && m->ga.drops[i] <= GA_FLOW_SMALL_ENERGY) { ++want; }
        }
        if (pieces != 0u && (R(0x0468u + x) > 0xC0u || room < want)) { return; }
    }
    px = R(0x0330u);
    y = 8u;
    for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
        uint8_t k = m->ga.drops[i], d = (uint8_t)(i ? 0x38u : 0x18u);
        if (k < GA_FLOW_BIG_HEALTH || k > GA_FLOW_SMALL_ENERGY) { continue; }
        while (y < 0x18u && R(0x0300u + y) != 0u) { ++y; }   /* $FF16F's: the first free of 8-23 */
        if (y == 0x18u) { break; }
        k = (uint8_t)(k - GA_FLOW_BIG_HEALTH);
        R(0x0300u + y) = 0x57u;                       /* an item: $ADCC (falls), then $ADED; no time out */
        R(0x05A0u + y) = 0u;                          /* (its routine from the type's) */
        R(0x0558u + y) = k_ga_item[k][0];
        R(0x0540u + y) = 0u;
        R(0x0570u + y) = 0u;
        R(0x0468u + y) = k_ga_item[k][1];             /* its probe ($AF25's) */
        R(0x0480u + y) = 0u;
        R(0x0498u + y) = 0u;
        R(0x04B0u + y) = 0u;
        R(0x04C8u + y) = 0u;
        R(0x04E0u + y) = 0u;
        R(0x04F8u + y) = 0u;
        R(0x0510u + y) = 0u;
        R(0x0528u + y) = 0u;
        R(0x05B8u + y) = 0u;
        R(0x0450u + y) = 0u;
        R(0x0408u + y) = 0u;
        R(0x0438u + y) = 0xFFu;
        R(0x0420u + y) = 0u;
        R(0x0318u + y) = 0u;
        R(0x0360u + y) = 0u;
        R(0x03A8u + y) = 0u;
        R(0x03C0u + y) = 0u;
        R(0x03D8u + y) = 0u;                          /* ($FE9B4's speed: down) */
        R(0x03F0u + y) = 0xFFu;
        R(0x0330u + y) = (uint8_t)(px >= 0x50u ? px - d : px + d);
        R(0x0348u + y) = R(0x0348u);
        R(0x0378u + y) = R(0x0378u);
        R(0x0390u + y) = 0u;
        m->ga_slot[m->ga.spawned++] = y;
    }
    m->ga.state = GA_FLOW_DROPS;
    side = px < 0x80u;                                /* the far side from him */
    R(0x0300u + x) = 0xAFu;                           /* his slot: Wily 3's teleporter */
    R(0x05A0u + x) = 0u;
    R(0x0558u + x) = 0x13u;                           /* (drawn: the beam, bank $12's animation $13) */
    R(0x0540u + x) = 0u;
    R(0x0570u + x) = 0u;
    R(0x0528u + x) = 0u;
    R(0x05B8u + x) = 0u;
    R(0x0450u + x) = 0u;
    R(0x0408u + x) = 0x0Eu;                           /* (a box 18 x 16; no hurt) */
    R(0x0438u + x) = 0xFFu;
    R(0x0420u + x) = 0u;
    R(0x03C0u + x) = 0u;
    R(0x03F0u + x) = 0u;
    R(0x0330u + x) = side ? 0xD8u : 0x28u;
    R(0x0348u + x) = R(0x0348u);
    R(0x0378u + x) = GA_FLOOR_Y;
    R(0x0390u + x) = 0u;
    R(0x0468u + x) = 2u;                              /* ($A1C5 goes on: 1, back) */
    m->ga_exit_slot = x;
    m->ga.exit_kind = 0u;
    m->ga.state = GA_FLOW_EXIT;
}

void mm5_ga_exit(Mm5Machine *m, uint8_t x)
{
    if (!ga_on(m) || m->ga.state < GA_FLOW_EXIT || x != m->ga_exit_slot) { return; }
    R(0x0570u + x) = 0u;                              /* its animation's timer: the beam (frame 0) held */
}

/* Each frame, after the sprites: what the host reads. */
static void ga_frame(Mm5Machine *m)
{
    unsigned i;
    uint8_t sx = R(0xFC);
    m->ga.px = (uint8_t)(R(0x0330u) - sx);
    m->ga.py = R(0x0378u);
    for (i = 0u; i < 2u; ++i) {
        uint8_t y = m->ga_slot[i];
        m->ga.drop_live[i] = (uint8_t)(i < m->ga.spawned && R(0x0300u + y) == 0x57u &&
                                       R(0x0558u + y) >= 0x74u && R(0x0558u + y) <= 0x77u);
        if (m->ga.drop_live[i]) {
            m->ga.drop_x[i] = (uint8_t)(R(0x0330u + y) - sx);
            m->ga.drop_y[i] = R(0x0378u + y);
        }
    }
    if (m->ga.state >= GA_FLOW_EXIT) {
        m->ga.exit_x = (uint8_t)(R(0x0330u + m->ga_exit_slot) - sx);
        m->ga.exit_y = R(0x0378u + m->ga_exit_slot);
    }
    if (m->ga.state >= GA_FLOW_BEATEN && m->ga.seq_frames < 0xFFu &&
        (R(0x30) == 0x18u || R(0x30) == 0x0Fu || R(0x30) == 0x10u || R(0xD9) == 0x11u)) {
        ++m->ga.seq_frames;                           /* the ROM's own sequence: must not be seen */
    }
    if (m->ga.state == GA_FLOW_EXIT && R(0x30) == 0x15u) { m->ga.state = GA_FLOW_TAKEN; }
}

/* The exit taken, its beam round: back as a won stage comes back
 * (mm5_front_run's $30 = $10 with m->mega). */
static void ga_won(Mm5Machine *m)
{
    uint8_t s = (uint8_t)(R(0x6C) & 7u), y = (uint8_t)(s << 1);
    const uint8_t *t = &m->rom.prg[0x17u * 0x2000u + 0x1111u];   /* (bank $17's $9111) */
    R(0x6E) = (uint8_t)(R(0x6E) | m->rom.prg[0x1Fu * 0x2000u + 0x12B2u + s]);
    R(0x67) = R(0x6E);
    R(0x00B0u + t[y]) = 0x9Cu;
    if (t[y + 1u] != 0u) { R(0x00B0u + t[y + 1u]) = 0x9Cu; }
    m->mega_result = MM5_MEGA_WON;
}

/* ---- the game's thread ($DE70) ---------------------------------------------------------- */

/* $DA31: the queued block redraws ($1E) -- none in Q3's stages. */
static void specials(Mm5Machine *m)
{
    R(0x10) = 4u;
    if (R(0x2C) != 0u) { R(0x10) = 8u; }
    R(0x10) |= 0x20u;
    if ((R(0x19) | R(0x1A)) != 0u || R(0x1E) == 0u) { return; }
    mm5_rows_special(m);
}

/* $DE70-$DF4C: the game's frame loop.  Returns when Mega Man's death has run
 * its time (1: the main thread to restart), or -1 where the lift stops. */
static int game_loop(Mm5Machine *m)
{
    if (m->kill_boss) { m->kill_boss = 1; }           /* (the test's count, from the stage's start) */
    for (;;) {
        if (R(0x15) & 2u) { R(0xA0) = (uint8_t)(R(0xA0) ^ 1u); }
        if (R(0xA0) != 0u) {                           /* (pad 2's pause) */
            mm5_wait(m, 1u);
            continue;
        }
        if (R(0x30) < 4u && R(0x54) == 0u && (R(0x14) & 0x10u)) {
            R(0xF5) = 1u;                              /* $1EDE99: the weapon menu (Start) */
            R(0xF6) = 8u;
            mm5_bankswitch(m);
            mm5_sfx(m, 0x29u, 0u);
            mm5_menu(m);
            if (m->faults) { return -1; }
        }
        if (m->full_hp && R(0x30) != 7u &&             /* (the knob, at $DEAC -- not once ga.hurt is set) */
            !(m->ga.on && m->ga.hurt != 0u && m->ga.state >= GA_FLOW_BEATEN)) {
            R(0xB0) = 0x9Cu;
        }
        if (m->start_hp > 0 && R(0x30) != 7u) {        /* (the gauntlet's energy, once, at $DEAC: after $DE4F's refill) */
            R(0xB0) = (uint8_t)(0x80u | (unsigned)(m->start_hp > 28 ? 28 : m->start_hp));
            m->start_hp = 0;
        }
        if (m->kill_boss && !m->ga.on && R(0x30) == 0u && ++m->kill_boss > 241) {   /* (a test's, mm5_mega: the stage won) */
            m->kill_boss = 1;
            if (R(0x26) == 0x0Fu) {
                m->ending_knob = 1;                    /* (the Capsule's: the ending, below) */
            } else {
                R(0x006Eu + (R(0x26) >> 3)) = (uint8_t)(R(0x006Eu + (R(0x26) >> 3)) | RD(0xF2B2u + (R(0x26) & 7u)));
                R(0x30) = 0x10u;                       /* (state_victory's end: out, as won) */
            }
        }
        if (m->ending_knob && R(0x30) == 0u) {         /* (MM5_CASTLE=9, at $DEAC: the ending by state $23) */
            m->ending_knob = 0;
            R(0x30) = 0x23u;
            R(0x0468) = 0u;
            R(0x0480) = 1u;
            R(0xFA) = 0u;
        }
        mm5_banks_a(m, 0x1Bu);
        if (mm5_player(m)) { return 1; }
        if (m->faults) { return -1; }
        mm5_banks_a(m, 0x1Cu);
        mm5_objects_run(m);
        if (m->faults) { return -1; }
        R(0xF6) = R(0x26);
        mm5_bankswitch(m);
        mm5_camera(m);
        if (m->faults) { return -1; }
        R(0xF5) = 0x1Bu;
        R(0xF6) = R(0x26);
        mm5_bankswitch(m);
        if (!m->no_spawn) { mm5_spawner(m); }          /* spawn_entry_routine */
        specials(m);
        if (m->faults) { return -1; }
        R(0x44) = R(0xFC);
        R(0x45) = R(0xFA);
        R(0x3E) = R(0x0378);
        R(0x3F) = R(0x0390);
        R(0x3C) = R(0x0330);
        R(0x3D) = R(0x0348);
        if (R(0x3D) >= R(0x69)) { R(0x69) = R(0x3D); }
        if (R(0x26) == 0u) {                           /* Gravity Man's scrolling CHR */
            uint8_t y = (uint8_t)((R(0xFC) >> 1) & 3u);
            if (RD(0xDF53u + (R(0x29) & 0x1Fu)) == 0u) { y = (uint8_t)((R(0x9D) >> 3) & 3u); }
            R(0xEA) = RD(0xDF4Fu + y);
        }
        mm5_lag_count(m);                              /* an NMI in the logic ($95 up: no uploads): taken here */
        R(0x9F) = 4u;
        mm5_clear_oam(m, 0u);
        (void)mm5_draw_objects(m, 0u);
        R(0x95) = 0u;
        R(0x73) = 0u;
        if (R(0x15) & 1u) {                            /* (pad 2's A) */
            mm5_fault(m, 0x1EDF30u);
            return -1;
        }
        if (m->ga.on) { ga_frame(m); }                /* the gauntlet's win flow: what the host reads */
        mm5_wait(m, 1u);
        if (m->ga.on && m->ga.state == GA_FLOW_TAKEN && R(0x0540) == 0u) {   /* the exit taken, its beam round */
            ga_won(m);
            return -1;
        }
        ++R(0x95);
    }
}

/* $DE23-$DE6D: Mega Man made (slot 0: READY), the stage's start, his bars
 * on, state 8; the game's thread (slot 0, $DE70) started and the main
 * thread ended. */
static int stage(Mm5Machine *m)
{
    R(0x14) = R(0x15) = R(0x16) = R(0x17) = 0u;
    mm5_anim_set(m, 0u, 0x1Au);
    mm5_speed_y_reset(m, 0u);
    R(0x0300) = 1u;
    R(0x0528) = 0x80u;
    R(0x0330) = 0x80u;
    R(0x0378) = 0x80u;
    stage_start(m);
    if (m->faults) { return -1; }
    R(0xBD) |= 0x80u;
    R(0xBE) |= 0x80u;
    R(0x2D) = 0x80u;
    R(0xB0) = 0x9Cu;
    R(0x30) = 8u;
    R(0x94) = 0xDEu;                                   /* init_subsystem(0): $DE70 */
    R(0x93) = 0x70u;
    R(0x82) = 0x70u;
    R(0x83) = 0xDEu;
    R(0x80) = 8u;
    R(0x88) = 0u;                                      /* kill_current_subsystem */
    R(0x90) = 0u;                                      /* $FEAB: slot 0 started */
    R(0x91) = 0u;
    R(0x80) = 2u;
    R(0x93) = R(0x82);
    R(0x94) = R(0x83);
    return game_loop(m);
}

static void main_thread(Mm5Machine *m, int at_stage)
{
    for (;;) {
        if (at_stage) { at_stage = 0; goto stage_now; }   /* (the Mega Game's, mm5_main_stage) */
        /* $DDE8 (its stack at $8F, the IRQ on) */
        R(0xA1) = 0x40u;
        R(0x96) = 1u;
        mm5_slot1_create(m);                           /* X = 4 after (init_subsystem) */
        R(0xF9) = 0u;
        R(0x29) = 0u;
        R(0x0330) = 0u;
        R(0x0348) = 0u;
        R(0x0378) = 0u;
        R(0x0390) = 0u;
        R(0x95) = 0u;
        R(0xF5) = 0x17u;
        R(0xF6) = 0x0Cu;
        mm5_bankswitch(m);
        if (mm5_front_run(m, 4u) < 0) { return; }
stage_now:
        if (stage(m) < 0) { return; }
        /* $1B851C: the death's time out -- the main thread made again (slot
         * 2, $DDE8), slots 3, 1 and 0 ended, the scheduler round starts it */
        R(0x94) = 0xDDu;
        R(0x93) = 0xE8u;
        R(0x8A) = 0xE8u;
        R(0x8B) = 0xDDu;
        R(0x88) = 8u;
        R(0x8C) = 0u;
        R(0x84) = 0u;
        R(0x80) = 0u;
        R(0x90) = 0u;
        R(0x91) = 2u;
        R(0x88) = 2u;
        R(0x93) = R(0x8A);
        R(0x94) = R(0x8B);
    }
}

void mm5_main(Mm5Machine *m) { main_thread(m, 0); }

void mm5_main_stage(Mm5Machine *m) { main_thread(m, 1); }
