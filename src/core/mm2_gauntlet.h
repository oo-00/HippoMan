/*
 * mm2_gauntlet.h — Boss Gauntlet: the boss order, difficulty ramp, drops.
 *
 * NOT a lift.  The ROM's Wily-5 refight rush is the chassis this rides on
 * (L838B warp-in / L8423 return / L8416 per-boss CHR+palette stream), but the
 * ordering, the endless progression and the drop rules are the port's own.
 *
 * SCOPE OF THIS FILE: the deterministic spine only -- which boss is next, how
 * hard it is, and what it drops.  Room geometry (the teleport door in each
 * boss's real room, the Mecha Dragon floor, the Boobeam Trap energy) is the
 * separate and much larger half of the feature; see docs/FEATURE_MODES_PLAN.md.
 *
 * NO SEED (2026-09-30, docs/BOSS_GAUNTLET_PLAN.md).  The order was a seeded
 * shuffled bag; bosses vary too much in difficulty for two such runs to be a
 * fair comparison, so every run now meets the same bosses in the same order:
 * each loaded game's own fixed list, taken round-robin (mm2_gauntlet_fight_at).
 * Everything here is a pure function of (loaded games, win count), which is
 * what makes a run replayable from a tape and comparable with any other run
 * on the same set of ROMs.  The ROM's own randomness ($4A) is never touched.
 */
#ifndef MM2_GAUNTLET_H
#define MM2_GAUNTLET_H

#include "mm2_types.h"
#include "core/mm2_mode.h"

/* ── The roster ──────────────────────────────────────────────────────────────
 * $B3 boss indices, as the boss AI dispatch uses them:
 *   0..7   the eight Robot Masters (refight rooms already exist, L838B)
 *   8      Mecha Dragon     (Wily 1)  -- room needs a FLOOR added
 *   9      Picopico-kun     (Wily 2)
 *   10     Guts Tank        (Wily 3)
 *   11     Boobeam Trap     (Wily 4)  -- room must start with 3 large energy
 *   12     Wily Machine     (Wily 5)
 *   13     Alien            (Wily 6)
 */
#define MM2_GA_BOSS_COUNT      14u
#define MM2_GA_ROBOT_MASTERS    8u
#define MM2_GA_BOSS_MECHA_DRAGON 8u
#define MM2_GA_BOSS_BOOBEAM     11u


/* ── Which MM2 bosses the gauntlet can enter ─────────────────────────────────
 * The roster above is the full $B3 range; this mask is the subset whose room
 * the gauntlet can enter: every boss but Wily 12, the Machine -- too hard a
 * fight to drop on a run unannounced, and its mechanism-C routing is unbuilt.
 * MM2's fixed order below lists exactly these (test_gauntlet checks it). */
#define MM2_GA_ROSTER_PLAYABLE 0x2FFFu   /* bosses 0..11 and 13; NOT 12 */

static inline uint8_t mm2_gauntlet_roster_has(uint16_t mask, uint8_t boss)
{
    return (uint8_t)((boss < MM2_GA_BOSS_COUNT) ? ((mask >> boss) & 1u) : 0u);
}

/* ── The in-run score readout ────────────────────────────────────────────────
 * Bosses beaten, drawn at the top centre of the screen as BACKGROUND tiles.
 *
 * Sprites were the obvious route and are not available: across the thirteen
 * arenas exactly ONE sprite tile is free, so there is nowhere to put a font.
 * Background CHR is nearly as tight -- measured by dumping every arena's
 * pattern tables AND its nametables, because a tile being blank is not what
 * makes it safe to overwrite.  What makes it safe is the room never DRAWING
 * it: $00..$03 are blank in every arena and are also the background tile, so
 * a font written there would tile the whole screen with digits.
 *
 * Counting only never-drawn tiles: 4 are free in all thirteen rooms, and no
 * 10-tile window is free in all of them.  Every room individually has a run of
 * at least 12, so the font gets a per-room base.  Two values cover the roster:
 * Guts Tank is the room that blocks $3C, and the eight Robot Masters are what
 * block $F4, and those two sets do not overlap.
 *
 * MEASURED, and re-derivable: MM2_GA_CHRDUMP writes each arena's pattern
 * tables and raw nametables, and the never-drawn set is the complement of the
 * tile bytes in the four nametable mirrors. */
#define MM2_GA_SCORE_TILES      10u
#define MM2_GA_SCORE_BASE_MAIN  0x3Cu   /* free in twelve of the thirteen */
#define MM2_GA_SCORE_BASE_GUTS  0xF4u   /* Guts Tank draws over $3C.. */
#define MM2_GA_BOSS_GUTS_TANK   10u

static inline uint8_t mm2_gauntlet_score_tile_base(uint8_t boss)
{
    return (uint8_t)((boss == MM2_GA_BOSS_GUTS_TANK) ? MM2_GA_SCORE_BASE_GUTS
                                                     : MM2_GA_SCORE_BASE_MAIN);
}

/* A 3x5 numeral centred in an 8x8 cell: rows 1..5, columns 2..4.  Stored as
 * the three lit columns per row; the CHR builder shifts them into place and
 * writes BOTH bitplanes, so a digit comes out in colour 3 of whatever BG
 * palette the attribute table already gives that corner of the screen. */
static const uint8_t k_mm2_gauntlet_digits[MM2_GA_SCORE_TILES][5] = {
    {7u,5u,5u,5u,7u},  /* 0 */
    {2u,6u,2u,2u,7u},  /* 1 */
    {7u,1u,7u,4u,7u},  /* 2 */
    {7u,1u,7u,1u,7u},  /* 3 */
    {5u,5u,7u,1u,1u},  /* 4 */
    {7u,4u,7u,1u,7u},  /* 5 */
    {7u,4u,7u,5u,7u},  /* 6 */
    {7u,1u,1u,1u,1u},  /* 7 */
    {7u,5u,7u,5u,7u},  /* 8 */
    {7u,5u,7u,1u,7u}   /* 9 */
};

#define MM2_GA_START_ETANKS      4u
#define MM2_GA_ENERGY_FULL    0x1Cu   /* the ROM's full bar, as L8088 writes */


/* ── Boss room entry states, MEASURED ────────────────────────────────────────
 * Probing every boss-fight entry on the wilyStages and fullPlay2 tapes (see
 * NEXT_STEPS.md) shows the fourteen bosses do NOT share one entry path.  There
 * are FOUR, which is the whole reason the Wily half is more than a data change:
 *
 *  A. Robot Masters 0-7  -- mm2_refight_warp_l838b, zone $0C page $19.
 *     ONE arena page for all eight; per-boss look comes from L8416's CHR and
 *     sprite-palette stream.  This is what mm2_gauntlet_enter_arena drives.
 *  B. Wily 9,10,11,13    -- mm2_zone_load_loop_lc808, where the ZONE IS the
 *     boss index.  Each fights in its own real room, so each needs its own
 *     zone loaded -- not a warp inside one zone.
 *  C. Wily 12 (Machine)  -- mm2_boss_loop_lc80c, zone $0C page $29.  Same zone
 *     as the arena but a different page.
 *  D. Wily 8 (Mecha Dragon) -- NO room load at all.  Triggered by an object
 *     handler mid-stage (mm2_object_handlers.inc: `zb3_stage_type = $08`,
 *     zb1_stage = 1, plus its own dragon-lair CHR stream to $1800-$1FFF).  It
 *     is a ride-block sequence over a pit, which is why it needs a FLOOR before
 *     it can be a standalone fight.
 *
 * The rows below are the measured entry state for B and C.  x/y are the
 * player's position at the moment the fight begins.  Nothing consumes this
 * table yet -- it is recorded so the Wily work is data plus one entry path per
 * mechanism, rather than a fresh measurement each time. */
typedef struct MM2GauntletRoom {
    uint8_t boss;     /* $B3 */
    uint8_t zone;     /* $2A */
    uint8_t page;     /* $20 / $14 / $15 / $0440 all take this */
    uint8_t variant;  /* $38 */
    uint8_t px, py;   /* player entry position */
    /* $B0, the checkpoint segment L80AB's room load keys off.
     *
     * MEASURED FROM THE ROM, not derived: every Wily boss room runs at $B0 = 3.
     * The earlier 5 came from applying mm2_room_assign_bb07's formula to the
     * boss page, and it is wrong -- $B0 selects which OBJECT LIST the room
     * loads, so a 5 gave Boobeam's arena another room's enemies ($4F/$4E/$22/
     * $21) and never the $68/$57 that are its Crash walls.  The room still
     * looked right, because the tiles come from the page and $38.
     *
     * The values below are read straight off a ROM-faithful wilyStages replay
     * at the frame each fight goes live ($B1 == 2).  That replay needs
     * MM2_LAG_SCHEDULE: without it the tape desyncs and wanders into an
     * entirely different stage, which is how an earlier pass concluded no tape
     * reaches these rooms at all. */
    uint8_t room_index;
    /* The room's own level-object index range, [obj_lo, obj_hi) into the zone's
     * VERTICAL list ($BA00-$BAC0, emitted by LD7CC).  Measured as the ROM's
     * z4c/z4d at the frame each fight goes live.
     *
     * Only Boobeam's room has a non-empty range: its five $57 are the Crash
     * walls, and without them the fight is free.  Entering by teleport skips
     * the scroll that would emit them -- and worse, arrives with the pool full
     * of the approach's enemies, so even a retry finds no slot.  Every other
     * Wily room measures z4c == z4d, an empty range, and is left alone. */
    uint8_t obj_lo, obj_hi;
    /* Port-added floor for a room that has none.  0 = the room's own geometry
     * is enough.
     *
     * The Mecha Dragon's final screen needs one and cannot be given a drawn
     * one: its nametable is entirely tile $03 -- measured, every cell -- so the
     * screen is an empty void and the three stationary blocks the ROM puts
     * there are SPRITES, not background.  There is no ground graphic in that
     * room's CHR to copy either; the most-filled BG tiles in it are dragon
     * texture and would read as noise.
     *
     * So the floor is collision-only, near the bottom of the visible screen,
     * where standing on it reads as the room's floor rather than as hovering
     * in mid-air.
     *
     * Raised from $D0 to $C0 after playtesting: at $D0 the floor was too low
     * to jump from onto the blocks.  Still on the grid.
     *
     * IT MUST BE 16-PIXEL ALIGNED.  The landing snap aligns the foot probe to a
     * tile boundary (y -= y & $0F), so a line off the grid -- $D8 was tried --
     * snaps the foot back ABOVE the floor every time he lands, and he bounces
     * in a permanent landing animation, drifts into the dragon and dies.  That
     * death re-enters the arena, which is why the dragon's room loaded three
     * times in a harness run against Boobeam's one.  $D0 is on the grid.  The ROM never needs any of this because that fight ENDS the
     * stage; only an endless mode leaves the player standing there afterwards. */
    uint8_t floor_y;
    /* Fixed exit-door position, 0 = pick the side away from the player.  The
     * dragon occupies the whole upper screen, so its door is pinned low and
     * right, out of its path, rather than chosen from where the player
     * happened to be standing. */
    uint8_t door_x, door_y;
    /* Where the away-from-the-player rule puts its door in THIS room, 0 = the
     * default $28 / $D8.  Those two are a wide room's positions, and they only
     * have to miss by one 16px cell to put the door in a wall: Picopico-kun's
     * room is a single open shaft, open only across $30..$CF, with a wall cell
     * at $20..$2F and another at $D0..$DF -- so BOTH defaults are inside a
     * wall.  $40 and $C0 clear each by a tile, footprint included.  Measured
     * off the room map at door height, by indexing its columns rather than
     * reading them: counted by eye the right wall looks like $E0..$EF, and a
     * door pinned to $D0 on that reading is just as buried as $D8 was.
     *
     * Kept as a pair, rather than pinning one spot like door_x above, because
     * this room is narrow: a single fixed door has nowhere to be that the
     * player might not also be standing, and a door that spawns on him is
     * latched by LE55A the instant it exists and warps the run onward. */
    uint8_t door_lo, door_hi;
    /* Boss state to step past on entry, 0 = none.
     *
     * The Mecha Dragon's $B1 == 3 is the CHASE: it arms the near blocks, bobs,
     * and loops its own $5D timer forever with no advance condition -- in the
     * ROM, reaching the stationary blocks is what moves it to state 4, and
     * state 4 is where the health bar finally fills.  This mode enters AT that
     * screen, so it has to make that advance itself; otherwise the player is
     * held through the whole chase and ends up behind the dragon, which is
     * exactly what playtesting showed.  States 1 and 2 still run: state 2 is
     * what spawns the dragon's body segments. */
    uint8_t b1_skip;
    /* Custom arena intro, 0 = none.  1 is the Mecha Dragon's: three stationary
     * blocks and a dragon driven in from off-screen left, Guts Tank style,
     * with no chase, no moving blocks and no forced scroll. */
    uint8_t intro_kind;
} MM2GauntletRoom;

static const MM2GauntletRoom k_mm2_gauntlet_rooms[] = {
    /* boss  zone  page  $38   px    py    $B0  -- mechanism */
    /* boss zone page $38 px py $B0 obj_lo obj_hi floor door_x door_y lo hi */
    /* Entry px is $D0, NOT the ROM's measured $A5.
     *
     * $A5 is where the ROM's player ends up, but he ARRIVES there on foot at
     * the end of the chase, with the dragon already behind him.  Warping in
     * there instead puts him inside the dragon's fly-in path -- its combat
     * states range over X $58..$A0 -- and control comes back at almost the
     * same moment the dragon arrives (measured: about 94 frames from entry,
     * and the dragon's state 1 begins as the warp animation completes), so it
     * shoves him along and pins him.  $D0 is clear of that range, next to the
     * blocks and the pinned door, which is where this arena wants him anyway.
     * py $B4 stands him on the added floor rather than up on the blocks. */
    /* door y $AB, not $B4 (§12): the door stands on the added floor ($C0)
     * as Wily 5's does on its own, so the beam drawn for it does too. */
    {  8u,  0x08u, 0x2Au, 0x0Eu, 0xD0u, 0xB4u, 5u, 0x0Cu, 0x0Cu,
       0xC0u, 0xD8u, 0xABu, 0u, 0u, 0u, 1u }, /* Mecha Dragon (D): floor, pinned door,
                                       * custom intro owns the state jump */
    {  9u,  0x09u, 0x27u, 0x0Cu, 0x7Eu, 0xB4u, 5u, 0x20u, 0x20u,
       0u, 0u, 0u, 0x40u, 0xC0u, 0u, 0u },
    { 10u,  0x0Au, 0x27u, 0x17u, 0x20u, 0xB4u, 5u, 0x14u, 0x14u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },
    { 11u,  0x0Bu, 0x26u, 0x14u, 0x21u, 0xB4u, 5u, 0x14u, 0x1Bu,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },
    { 12u,  0x0Cu, 0x19u, 0x13u, 0x20u, 0xB4u, 5u, 0x0Eu, 0x0Eu,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },
    { 13u,  0x0Du, 0x1Fu, 0x0Eu, 0x1Cu, 0xC4u, 5u, 0x12u, 0x12u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },
    /* The eight Robot Masters in their OWN stage's boss room (2026-10-02,
     * docs/BOSS_GAUNTLET_PLAN.md §12) -- no longer Wily 5's refight arena.
     * Measured from MM2 itself: each stage's recorded tape (build/<stage>_
     * input_tape.txt) replayed to LC808's entry, the instant the boss doors
     * have shut behind him (MM2_BOSSROOM_PROBE's WILYROOM line): $B3 = the
     * zone, the page ($20 = L906F's threshold), $38, x $17 just inside the
     * door, his y there, scroll $1F 0.  $B0 is the furthest checkpoint the
     * tapes show for the stage (only its object list and landing differ; the
     * room is drawn from the page).  Entered as the Wily rooms are (L80AB on
     * the boss page, port_force_boss_loop), then the stage's own loop (L8171)
     * runs the fight, as L8278 -> LC808 -> L8171 does in a real playthrough;
     * the room's sprite set ($FE = $38) streamed by the host
     * (sdl_gauntlet_load_sprite_chr).  Robot Master rows have no level
     * objects to re-emit (obj 0,0), no floor, no pinned door. */
    {  0u,  0x00u, 0x17u, 0x06u, 0x17u, 0x94u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Heat Man   */
    {  1u,  0x01u, 0x15u, 0x04u, 0x17u, 0x74u, 1u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Air Man    */
    {  2u,  0x02u, 0x17u, 0x0Du, 0x17u, 0x74u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Wood Man   */
    {  3u,  0x03u, 0x15u, 0x07u, 0x17u, 0x67u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Bubble Man */
    {  4u,  0x04u, 0x17u, 0x11u, 0x17u, 0x74u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Quick Man  */
    {  5u,  0x05u, 0x13u, 0x09u, 0x17u, 0x74u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Flash Man  */
    {  6u,  0x06u, 0x15u, 0x04u, 0x17u, 0x74u, 0u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u },                  /* Metal Man  */
    {  7u,  0x07u, 0x13u, 0x10u, 0x17u, 0x74u, 2u, 0u, 0u,
       0u, 0u, 0u, 0u, 0u, 0u, 0u }                   /* Crash Man  */
    /* Boss 8 IS the Mecha Dragon's final screen -- the stationary three-block
     * set on the right, where the ROM's chase ends and the bar finally fills.
     * Measured there ($B1 == 2): zone 08 page 2A $38 0E px A5 py 84, object
     * range empty.  The earlier chase screens are not copied; this mode wants
     * the fight, not the approach. */
};

static inline const MM2GauntletRoom *mm2_gauntlet_room(uint8_t boss)
{
    unsigned i;
    for (i = 0u; i < sizeof(k_mm2_gauntlet_rooms) /
                     sizeof(k_mm2_gauntlet_rooms[0]); i++) {
        if (k_mm2_gauntlet_rooms[i].boss == boss) {
            return &k_mm2_gauntlet_rooms[i];
        }
    }
    return NULL;
}


/* ── Sprite CHR per Wily boss room, MEASURED ────────────────────────────────
 * A direct warp into a Wily boss room left the SPRITE pattern table wrong while
 * the BG table was byte-perfect -- diffing CHR-RAM against the ROM's own
 * walked-in fight showed the difference confined entirely to $0900-$0FFF
 * (1573 of 8192 bytes; the BG half identical).  That is the "9/10 correct
 * screen with garbage sprite tiles".
 *
 * The cause is not one missing load.  The ROM streams enemy CHR section by
 * section AS THE PLAYER WALKS, so by the time it reaches the boss those seven
 * pages hold an accumulation from SEVEN DIFFERENT BANKS -- there is no single
 * "boss room CHR" to copy.  What there is, per boss, is an exact byte-for-byte
 * provenance: each page was located by searching the ROM for the 256 bytes the
 * ROM itself had in CHR at the fight.
 *
 * So the table is the measurement.  {bank, cpu_hi} for CHR $0900..$0F00, and
 * the destination is the index: entry i lands at $0900 + i*$100.
 *
 * Re-derive with: dump CHR at LC808 entry on wilyStages (MM2_GA_CHRDUMP), then
 * for each page search mm2.nes for those 256 bytes.  That is how these came out
 * and it is how they should be checked if a boss ever renders wrong again. */
typedef struct MM2GauntletChrPage { uint8_t bank, cpu_hi; } MM2GauntletChrPage;

#define MM2_GA_CHR_PAGES 7u   /* $0900..$0F00 */

typedef struct MM2GauntletChrSet {
    uint8_t boss;
    MM2GauntletChrPage page[MM2_GA_CHR_PAGES];
} MM2GauntletChrSet;

static const MM2GauntletChrSet k_mm2_gauntlet_chr[] = {
    { 9u, { {0u,0x9Bu},{5u,0x9Du},{5u,0x9Eu},{5u,0x9Fu},{4u,0x9Eu},{3u,0x90u},{3u,0x9Fu} } },
    {10u, { {5u,0x98u},{7u,0xAFu},{7u,0xB0u},{2u,0x92u},{3u,0x9Au},{7u,0xB1u},{6u,0xB1u} } },
    {11u, { {0u,0x9Bu},{6u,0x97u},{2u,0x9Cu},{2u,0x9Du},{3u,0x9Du},{2u,0x9Fu},{6u,0x97u} } },
    { 8u, { {5u,0x98u},{7u,0xAAu},{7u,0xABu},{7u,0xACu},{7u,0xADu},{7u,0xAEu},{3u,0x96u} } },
    {13u, { {9u,0x84u},{0u,0x9Cu},{0u,0x9Du},{0u,0x9Eu},{6u,0x94u},{6u,0x95u},{0u,0x9Fu} } }
    /* No row for 12 (mechanism C): it is not entered by this path, so a row
     * would claim a measurement that was never taken.  Boss 8's row WAS
     * measured -- dumped from the ROM's own dragon fight (zone 08, $B1 == 3,
     * page 2A) and matched back to {bank, cpu_hi} by searching every PRG bank
     * for each page's 256 bytes.  The same search reproduces Guts Tank's
     * existing row exactly, which is how the method was checked. */
};

static inline const MM2GauntletChrSet *mm2_gauntlet_chr_set(uint8_t boss)
{
    unsigned i;
    for (i = 0u; i < sizeof(k_mm2_gauntlet_chr) /
                     sizeof(k_mm2_gauntlet_chr[0]); i++) {
        if (k_mm2_gauntlet_chr[i].boss == boss) { return &k_mm2_gauntlet_chr[i]; }
    }
    return NULL;
}


/* ── Boss room palette per Wily boss, MEASURED ──────────────────────────────
 * The remaining visual difference after CHR-RAM went byte-exact was colour:
 * things drawn blue that should be orange/yellow.  Diffing the live palette
 * ($0356, 32 bytes) against the ROM's own walked-in fight showed it differs in
 * up to twelve entries -- for Guts Tank the whole BG row 0 (28 17 18 vs
 * 27 37 30) plus most of the sprite rows.
 *
 * Same cause as the sprite CHR: the ROM accumulates the room's palette AS THE
 * PLAYER WALKS IN, and a direct warp inherits whatever the previous room left.
 * So the fix is the same shape -- carry the measured value.
 *
 * Re-derive exactly as for the CHR: MM2_GA_CHRDUMP appends pal_out_0356 to each
 * dump, so dumping wilyStages and reading bytes $2000-$201F gives these rows. */
/* Colour 0 of a 4-colour palette row (the shared backdrop, one byte) and the
 * {bank, CPU address} of its colours 1-3 in the player's ROM.  The Gauntlet's
 * palettes are measured, but every row's three colours sit in the ROM -- most
 * in the stage's own palette table at $BE00-$BFFF -- so the port carries where
 * they are, not what they are, as k_mm2_gauntlet_chr does for the CHR.
 * Derived and checked byte-for-byte by tools/gauntlet_pal_refs.py; read back
 * by sdl_main.c (sdl_gauntlet_pal_fill). */
typedef struct MM2GaPalRef { uint8_t c0, bank; uint16_t addr; } MM2GaPalRef;

/* row[0..3] the BG palettes, row[4..7] the sprite palettes (row[4], Mega
 * Man's, is never applied: the equipped weapon owns it). */
typedef struct MM2GauntletPal { uint8_t boss; MM2GaPalRef row[8]; } MM2GauntletPal;

static const MM2GauntletPal k_mm2_gauntlet_pal[] = {
    /* Measured from the ROM's own fights, sampled INSIDE the fight ($B1 == 3)
     * rather than at the instant $B1 hits 2 -- that instant is mid intro-fade
     * and every BG entry reads $0F there.  Boss 10's palette 1 reads
     * 0F 27 11 16 during the fight and 0F 29 18 07 after (a player's F9
     * dumps); the in-fight value is the one kept. */
    { 8u, { {0x0Fu,11u,0x8F7Bu}, {0x0Fu,11u,0x8F7Fu}, {0x0Fu,11u,0x8F83u}, {0x0Fu,11u,0x8F87u}, {0x0Fu, 0u,0xBE13u}, {0x0Fu, 0u,0xBE17u}, {0x0Fu, 0u,0xB4B4u}, {0x0Fu,11u,0x8F87u} } },
    { 9u, { {0x0Fu, 1u,0xBF33u}, {0x0Fu, 1u,0xBF37u}, {0x0Fu, 1u,0xBF3Bu}, {0x0Fu, 1u,0xBF3Fu}, {0x0Fu,15u,0x931Fu}, {0x0Fu, 1u,0xBE17u}, {0x0Fu, 1u,0xB4EAu}, {0x0Fu, 1u,0xB4EDu} } },
    { 10u, { {0x0Fu, 2u,0xBF33u}, {0x0Fu, 2u,0xBF37u}, {0x0Fu, 2u,0xBF3Bu}, {0x0Fu, 2u,0xBF3Fu}, {0x0Fu,15u,0x9317u}, {0x0Fu, 2u,0xBE17u}, {0x0Fu, 2u,0xB4EAu}, {0x0Fu, 2u,0xB4EDu} } },
    { 11u, { {0x0Fu, 3u,0xBF03u}, {0x0Fu, 3u,0xBF07u}, {0x0Fu, 3u,0xBF0Bu}, {0x0Fu, 3u,0xBF0Fu}, {0x0Fu, 7u,0xB4DBu}, {0x0Fu, 3u,0xBE17u}, {0x0Fu, 3u,0xB4EAu}, {0x0Fu, 3u,0xB4EDu} } },
    { 13u, { {0x0Fu, 5u,0xBF03u}, {0x0Fu, 5u,0xBF07u}, {0x0Fu, 5u,0x842Au}, {0x0Fu, 5u,0xBF0Fu}, {0x0Fu, 5u,0xBE13u}, {0x0Fu, 5u,0xBE17u}, {0x0Fu, 5u,0xB4B4u}, {0x0Fu, 5u,0x842Au} } },
};

static inline const MM2GauntletPal *mm2_gauntlet_pal(uint8_t boss)
{
    unsigned i;
    for (i = 0u; i < sizeof(k_mm2_gauntlet_pal) /
                     sizeof(k_mm2_gauntlet_pal[0]); i++) {
        if (k_mm2_gauntlet_pal[i].boss == boss) { return &k_mm2_gauntlet_pal[i]; }
    }
    return NULL;
}

/* ── Robot Master rooms' BG palette, MEASURED (§12) ────────────────────────
 * A Robot Master's stage changes its BG palette on the way to the boss --
 * palette objects in the level (Quick Man's lights, Bubble Man's water, Air
 * Man's girders) that a start on the boss page never passes, so the room came
 * up in the stage opening's colours (Quick Man's black).  Measured as the
 * Wily rooms' are: each stage's tape replayed to 40 frames into the fight
 * (MM2_CHR_AT, which appends LC427's source): the animation's frames ($0376),
 * their count ($0354) and speed ($0355); a room with no animation keeps its
 * live BG palette as frame 0.  Every other byte of the room -- CHR, both
 * pattern tables, the nametable, the sprite palettes -- already matched the
 * walked-in room.  Indexed by $B3 (0 Heat .. 7 Crash). */
typedef struct MM2GauntletRmPal {
    uint8_t boss, count, speed;
    MM2GaPalRef row[16];          /* frame f's BG row r is row[f * 4 + r] */
} MM2GauntletRmPal;

static const MM2GauntletRmPal k_mm2_gauntlet_rm_pal[8] = {
    { 0u, 3u, 6u, { {0x0Fu, 0u,0xBE03u}, {0x0Fu, 0u,0xBE07u}, {0x0Fu, 0u,0xBE0Bu}, {0x0Fu, 0u,0xBE0Fu}, {0x0Fu, 0u,0xBE33u}, {0x0Fu, 0u,0xBE37u}, {0x0Fu, 0u,0xBE3Bu}, {0x0Fu, 0u,0xBE3Fu}, {0x0Fu, 0u,0xBE43u}, {0x0Fu, 0u,0xBE47u}, {0x0Fu, 0u,0xBE4Bu}, {0x0Fu, 0u,0xBE4Fu} } },
    { 1u, 4u, 16u, { {0x21u, 1u,0xBE03u}, {0x0Fu, 1u,0xBE07u}, {0x0Fu,14u,0x9172u}, {0x0Fu, 1u,0xBE07u}, {0x21u, 1u,0xBE33u}, {0x0Fu, 1u,0xBE07u}, {0x0Fu,14u,0x9172u}, {0x0Fu, 1u,0xBE07u}, {0x21u, 1u,0xB920u}, {0x0Fu, 1u,0xBE07u}, {0x0Fu,14u,0x9172u}, {0x0Fu, 1u,0xBE07u}, {0x21u, 1u,0xBE33u}, {0x0Fu, 1u,0xBE07u}, {0x0Fu,14u,0x9172u}, {0x0Fu, 1u,0xBE07u} } },
    { 2u, 0u, 0u, { {0x0Fu, 2u,0xBE03u}, {0x0Fu, 2u,0xBE07u}, {0x0Fu, 2u,0xBE0Bu}, {0x0Fu, 2u,0xBE0Fu} } },
    { 3u, 3u, 4u, { {0x11u, 3u,0xBE03u}, {0x0Fu, 3u,0xBE07u}, {0x0Fu, 4u,0xBF40u}, {0x0Fu, 3u,0xBE0Fu}, {0x11u, 3u,0xBE03u}, {0x0Fu, 3u,0xBE07u}, {0x0Fu, 4u,0xBF40u}, {0x0Fu, 3u,0xBE3Fu}, {0x11u, 3u,0xBE03u}, {0x0Fu, 3u,0xBE07u}, {0x0Fu, 4u,0xBF40u}, {0x0Fu, 3u,0xBE4Fu} } },
    { 4u, 0u, 0u, { {0x0Fu, 4u,0xBE03u}, {0x0Fu, 4u,0xBE07u}, {0x0Fu, 4u,0xBE0Bu}, {0x0Fu, 4u,0xBE0Fu} } },
    { 5u, 3u, 32u, { {0x0Fu, 5u,0xBE23u}, {0x0Fu, 5u,0xBE27u}, {0x0Fu, 5u,0xBE2Bu}, {0x0Fu, 5u,0xBE2Fu}, {0x0Fu, 5u,0xBE33u}, {0x0Fu, 5u,0xBE37u}, {0x0Fu, 5u,0xBE3Bu}, {0x0Fu, 5u,0xBE3Fu}, {0x0Fu, 5u,0xBE43u}, {0x0Fu, 5u,0xBE47u}, {0x0Fu, 5u,0xBE4Bu}, {0x0Fu, 5u,0xBE4Fu} } },
    { 6u, 4u, 3u, { {0x0Fu, 6u,0xBE23u}, {0x0Fu, 6u,0xBE27u}, {0x0Fu, 6u,0xBE2Bu}, {0x0Fu, 6u,0xBE2Fu}, {0x0Fu, 6u,0xBE33u}, {0x0Fu, 6u,0xBE37u}, {0x0Fu, 6u,0xBE3Bu}, {0x0Fu, 6u,0xBE3Fu}, {0x0Fu, 6u,0xBE43u}, {0x0Fu, 6u,0xBE47u}, {0x0Fu, 6u,0xBE4Bu}, {0x0Fu, 6u,0xBE4Fu}, {0x0Fu, 6u,0xBE53u}, {0x0Fu, 6u,0xBE57u}, {0x0Fu, 6u,0xBE5Bu}, {0x0Fu, 6u,0xBE5Fu} } },
    { 7u, 0u, 0u, { {0x0Fu, 7u,0xBE03u}, {0x0Fu, 7u,0xBE07u}, {0x0Fu, 7u,0xBE0Fu}, {0x0Fu,14u,0x917Cu} } },
};

/* ── Robot Master rooms' level-object cursors, MEASURED (§12) ─────────────
 * LD658's four object-list cursors ($48/$49 horizontal, $4C/$4D vertical) as
 * the ROM has them at LC808's entry in each boss room (the stage tapes,
 * MM2_BOSSROOM_PROBE): a start on the boss page leaves them at the
 * checkpoint's, and the objects the room load emitted there (Quick Man's
 * beams, Air Man's platforms, whose palette writes repaint the room) live on.
 * The entry clears the object slots as L8F39's door transition does (L9220)
 * and puts these back.  Indexed by $B3. */
static const uint8_t k_mm2_gauntlet_rm_cursors[8][4] = {
    { 0x3Eu, 0x3Eu, 0x08u, 0x0Au },   /* Heat   */
    { 0x17u, 0x17u, 0x09u, 0x0Bu },   /* Air    */
    { 0x24u, 0x24u, 0x0Au, 0x0Cu },   /* Wood   */
    { 0x1Eu, 0x1Eu, 0x0Eu, 0x10u },   /* Bubble */
    { 0x16u, 0x16u, 0x0Cu, 0x0Eu },   /* Quick  */
    { 0x0Fu, 0x0Fu, 0x10u, 0x12u },   /* Flash  */
    { 0x16u, 0x16u, 0x07u, 0x09u },   /* Metal  */
    { 0x22u, 0x22u, 0x07u, 0x09u }    /* Crash  */
};

/* ── Robot Master rooms' shut door, MEASURED (§12) ─────────────────────────
 * The one nametable difference left between a boss-page start and the
 * walked-in room: the boss door behind him, which L8F39 shuts by queueing
 * MM2's shutter tiles ($20/$22 over $21/$23, four 16x16 cells down from the
 * door's top) into the left column, and the attribute bytes they carry.  The
 * page fill draws the level map's open doorway there instead.  Each boss
 * room's page is odd ($2400); measured against the stage tapes' rooms 40
 * frames into the fight (MM2_CHR_AT): {top tile row, attr $27xx, value,
 * attr $27xx, value}.  Indexed by $B3. */
static const uint8_t k_mm2_gauntlet_rm_door[8][5] = {
    { 12u, 0xD8u, 0x88u, 0xE0u, 0x88u },   /* Heat   */
    {  8u, 0xD0u, 0x11u, 0xD8u, 0x11u },   /* Air    */
    {  8u, 0xD0u, 0xEEu, 0xD8u, 0xEEu },   /* Wood   */
    {  8u, 0xD0u, 0x88u, 0xD8u, 0x88u },   /* Bubble */
    {  8u, 0xD0u, 0x44u, 0xD8u, 0x44u },   /* Quick  */
    {  8u, 0xD0u, 0x11u, 0xD8u, 0x11u },   /* Flash  */
    {  8u, 0xD0u, 0xCCu, 0xD8u, 0xCCu },   /* Metal  */
    {  8u, 0xD0u, 0xA2u, 0xD8u, 0x62u }    /* Crash  */
};

/* ── Starting loadout ───────────────────────────────────────────────────────
 * "All weapons fully charged and 4 E-tanks."  Two of the three pieces are the
 * ROM's own: L8079/L8088 already refills z9b_energy_table[1..11] to $1C on
 * every stage entry, and the health bar starts full.  What the gauntlet adds is
 * every weapon UNLOCKED ($9A) and the E-tank count.
 *
 * NOTE $9A = $FF has a second meaning in mm2_reset_l8000's phase 3: "all Robot
 * Masters beaten", which routes to zone 8 (Wily) and SKIPS the boss-select
 * screen.  Gauntlet does not go through that dispatch, so it is safe here --
 * but anything that later re-enters via mm2_reset_l8000 with this state set
 * will take the Wily branch, which is a trap worth knowing about.
 *
 * NOTE $A7 is the E-TANK count and $A8 the LIFE count, despite the struct
 * fields being named za7_ending / za8_boss_ctr. */
typedef struct MM2GauntletLoadout {
    uint8_t weapons_unlocked; /* -> z9a_weapon_lo   */
    uint8_t items_unlocked;   /* -> z9b_weapon_hi   */
    uint8_t etanks;           /* -> za7_ending      */
    uint8_t energy;           /* -> z9b_energy_table[1..11] */
    uint8_t health;           /* -> obj_spawn_06c0[0]       */
    uint8_t lives;            /* -> za8_boss_ctr    */
} MM2GauntletLoadout;

static inline MM2GauntletLoadout mm2_gauntlet_loadout(void)
{
    MM2GauntletLoadout l;
    l.weapons_unlocked = 0xFFu;
    /* ITEMS TOO, not just weapons.  $9B is the item mask -- LC281 grants bit 0
     * from zone 0, bit 1 from zone 1 and bit 2 from zone 5, which are Items
     * 1, 2 and 3.  Without them Boobeam Trap is unbeatable: its walls need
     * Crash Bomber shots the player cannot reach without Item-1/2, so a gauntlet
     * that grants every weapon but no item still hands out an unwinnable room.
     * Energy for them is already covered -- the loadout fills all 11 slots. */
    l.items_unlocked   = 0x07u;
    l.etanks           = MM2_GA_START_ETANKS;
    l.energy           = MM2_GA_ENERGY_FULL;
    l.health           = MM2_GA_ENERGY_FULL;   /* the bar's full value is $1C too */
    /* ONE life, so a death ends the run.
     *
     * LC1CF respawns at the checkpoint while $A8 is non-zero and only reaches
     * the ending -- the gauntlet's end-of-run screen -- when it hits zero.  A
     * score is the whole point of the mode, and extra lives would mean a score
     * that a player could keep pushing after failing; the run ends when it
     * ends.
     *
     * ONE, not zero: LC1CF does `dec $A8` and THEN tests, so 1 decrements to 0
     * and ends the run, while 0 underflows to $FF and buys 255 more lives --
     * measured as the player simply respawning in the arena over and over. */
    l.lives            = 1u;
    return l;
}


/* ── Drop rules, one per tier ───────────────────────────────────────────────*/
typedef enum MM2GauntletDrop {
    MM2_GA_DROP_BIG_BOTH = 0, /* a large health AND a large weapon energy */
    MM2_GA_DROP_BIG_ONE,      /* one large health OR one large energy     */
    MM2_GA_DROP_ANY_ONE,      /* one random item, either size            */
    MM2_GA_DROP_SMALL_ONE     /* one small item only                     */
} MM2GauntletDrop;

/* Pickup object types, as L82D5 dispatches them. */
#define MM2_GA_ITEM_BIG_HEALTH   0x76u
#define MM2_GA_ITEM_SMALL_HEALTH 0x77u
#define MM2_GA_ITEM_BIG_ENERGY   0x78u
#define MM2_GA_ITEM_SMALL_ENERGY 0x79u

/* ── The progression ramp ───────────────────────────────────────────────────
 * Tiers are five wins each until the last, which runs forever.  base/hc_pct
 * feed MM2BaseMode's derived $CB and MM2FrameState.hc_speed_pct respectively,
 * so Gauntlet reuses Hardcore's machinery rather than duplicating it. */
typedef struct MM2GauntletTier {
    uint8_t base;     /* MM2BaseMode: drives the derived $CB */
    uint8_t hc_pct;   /* world speed-up; 0 = not Hardcore    */
    uint8_t drop;     /* MM2GauntletDrop                     */
} MM2GauntletTier;

/* wins = bosses already defeated, so the FIRST fight asks with wins == 0. */
static inline MM2GauntletTier mm2_gauntlet_tier(uint16_t wins)
{
    MM2GauntletTier t;
    unsigned band = (unsigned)(wins / 5u);

    switch (band) {
    case 0u:  /* bosses 1-5   */
        t.base = MM2_BASE_NORMAL;    t.hc_pct =  0u; t.drop = MM2_GA_DROP_BIG_BOTH;  break;
    case 1u:  /* bosses 6-10  */
        t.base = MM2_BASE_DIFFICULT; t.hc_pct =  0u; t.drop = MM2_GA_DROP_BIG_BOTH;  break;
    case 2u:  /* bosses 11-15 */
        t.base = MM2_BASE_HARDCORE;  t.hc_pct = 20u; t.drop = MM2_GA_DROP_BIG_ONE;   break;
    case 3u:  /* bosses 16-20 */
        t.base = MM2_BASE_HARDCORE;  t.hc_pct = 30u; t.drop = MM2_GA_DROP_BIG_ONE;   break;
    case 4u:  /* bosses 21-25 */
        t.base = MM2_BASE_HARDCORE;  t.hc_pct = 40u; t.drop = MM2_GA_DROP_ANY_ONE;   break;
    default:  /* bosses 26+   */
        t.base = MM2_BASE_HARDCORE;  t.hc_pct = 50u; t.drop = MM2_GA_DROP_SMALL_ONE; break;
    }
    return t;
}

/* ── The stream (drops only) ────────────────────────────────────────────────
 * A pure indexed hash (splitmix32's finaliser over seed/stream/index), NOT a
 * running LCG, so the Nth value is derivable without the first N-1.  Only the
 * drops' coin flips use it now, from one fixed seed: a given win always drops
 * the same thing, in every run. */
#define MM2_GA_STREAM_DROP  2u
#define MM2_GA_DROP_SEED    0u

static inline uint32_t mm2_gauntlet_rand(uint32_t seed, uint32_t stream,
                                         uint32_t index)
{
    uint32_t x = seed;
    x += stream * 0x9E3779B9u;
    x += index  * 0x85EBCA6Bu;
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* ── Every loaded game's bosses (BOSS GAUNTLET, docs/BOSS_GAUNTLET_PLAN.md) ──
 * A fight is a (game, boss) pair, packed in one byte: the game in the high
 * nibble, the boss in the low.  MM2 is game 0, so an MM2 fight's id IS its
 * boss number above and nothing that already speaks MM2 boss numbers moves.
 * The other games' bosses are their Robot Masters, numbered as each game's
 * own entry takes them: MM1 0-5 Cut, Ice, Bomb, Fire, Elec, Guts (the MM1
 * stage numbers); MM3-MM6 0-7, the stage ($22 / $26 / $51) their gauntlet
 * entry starts (mmN_gauntlet_start).
 *
 * `games` is a mask of the games whose ROM is loaded, bit g for game g. */
#define MM2_GA_GAME_MM2 0u
#define MM2_GA_GAME_MM1 1u
#define MM2_GA_GAME_MM3 3u
#define MM2_GA_GAME_MM4 4u
#define MM2_GA_GAME_MM5 5u
#define MM2_GA_GAME_MM6 6u
#define MM2_GA_GAMES_ALL 0x7Bu              /* 0, 1, 3, 4, 5, 6 */
#define MM2_GA_ID(g, b)    ((uint8_t)(((unsigned)(g) << 4) | ((unsigned)(b) & 15u)))
#define MM2_GA_ID_GAME(id) ((uint8_t)((id) >> 4))
#define MM2_GA_ID_BOSS(id) ((uint8_t)((id) & 15u))
#define MM2_GA_LAP_MAX 51u                  /* 6 + 13 + 4 x 8: every ROM loaded */

/* An MM1 fight (on MM2's engine): MM1's weapons, bit n for MM1 weapon n+1
 * (the six Robot Masters' and the Magnet Beam), all full; the height the
 * player beams down to on the boss page (a checkpoint row's y: $x4). */
#define MM2_GA_MM1_WEAPONS  0x7Fu
#define MM2_GA_MM1_ENTRY_Y  0x94u

/* ── The order ──────────────────────────────────────────────────────────────
 * Each game has a FIXED list, its Robot Masters in their robot-number order
 * (the Mega Game select's cells, mega_select.c's k_layout, list them so):
 *   MM1  Cut, Ice, Bomb, Fire, Elec, Guts         (the game's own order)
 *   MM2  Metal, Air, Bubble, Quick, Crash, Flash, Heat, Wood (DWN-009..016),
 *        then its Wily bosses in stage order: Mecha Dragon, Picopico-kun,
 *        Guts Tank, Boobeam Trap, Alien (no Wily Machine)
 *   MM3  Needle, Magnet, Gemini, Hard, Top, Snake, Spark, Shadow
 *   MM4  Bright, Toad, Drill, Pharaoh, Ring, Dust, Dive, Skull
 *   MM5  Gravity, Wave, Stone, Gyro, Star, Charge, Napalm, Crystal
 *   MM6  Blizzard, Centaur, Flame, Knight, Plant, Tomahawk, Wind, Yamato
 * mapped to the ids each game's entry takes: MM2's $B3 (its zones: 0 Heat,
 * 1 Air, 2 Wood, 3 Bubble, 4 Quick, 5 Flash, 6 Metal, 7 Crash), MM6's $51
 * (0 Blizzard, 1 Wind, 2 Plant, 3 Flame, 4 Yamato, 5 Tomahawk, 6 Knight,
 * 7 Centaur); MM1's stage numbers and MM3-MM5's stages are already in order.
 *
 * The run goes ROUND-ROBIN over the loaded games, in game order MM1, MM2,
 * MM3, MM4, MM5, MM6: round r takes each game's r-th boss; a game whose list
 * is used up drops out of the rounds.  When every list is used up, that is a
 * LAP, and the next lap is the same sequence again (the win count, and so
 * the difficulty ramp, carries on).  Endless, as before. */
#define MM2_GA_ROUND_GAMES 6u

/* Round order position i (0 MM1 .. 5 MM6) -> game id. */
static inline uint8_t mm2_gauntlet_round_game(uint8_t i)
{
    static const uint8_t k[MM2_GA_ROUND_GAMES] = {
        MM2_GA_GAME_MM1, MM2_GA_GAME_MM2, MM2_GA_GAME_MM3,
        MM2_GA_GAME_MM4, MM2_GA_GAME_MM5, MM2_GA_GAME_MM6
    };
    return (i < MM2_GA_ROUND_GAMES) ? k[i] : 0xFFu;
}

/* How many bosses game g's list holds (0: not a gauntlet game). */
static inline uint8_t mm2_gauntlet_game_bosses(uint8_t g)
{
    switch (g) {
    case MM2_GA_GAME_MM1: return 6u;
    case MM2_GA_GAME_MM2: return 13u;
    case MM2_GA_GAME_MM3: case MM2_GA_GAME_MM4:
    case MM2_GA_GAME_MM5: case MM2_GA_GAME_MM6: return 8u;
    default: return 0u;
    }
}

/* Game g's k-th boss in its fixed order (its boss number). */
static inline uint8_t mm2_gauntlet_game_boss(uint8_t g, uint8_t k)
{
    static const uint8_t k_mm2[13] = { 6u, 1u, 3u, 4u, 7u, 5u, 0u, 2u,   /* Metal .. Wood */
                                       8u, 9u, 10u, 11u, 13u };          /* Wily 1-4, 6   */
    static const uint8_t k_mm6[8]  = { 0u, 7u, 3u, 6u, 2u, 5u, 1u, 4u }; /* Blizzard .. Yamato */
    if (k >= mm2_gauntlet_game_bosses(g)) { return 0xFFu; }
    if (g == MM2_GA_GAME_MM2) { return k_mm2[k]; }
    if (g == MM2_GA_GAME_MM6) { return k_mm6[k]; }
    return k;                                  /* MM1, MM3-MM5: already in order */
}

/* One lap's length over the loaded games. */
static inline uint16_t mm2_gauntlet_lap_len(uint8_t games)
{
    uint16_t n = 0u;
    uint8_t i;
    for (i = 0u; i < MM2_GA_ROUND_GAMES; ++i) {
        uint8_t g = mm2_gauntlet_round_game(i);
        if ((games >> g) & 1u) { n = (uint16_t)(n + mm2_gauntlet_game_bosses(g)); }
    }
    return n;
}

/* The fight at `position` (0 = the first fight) over the loaded games: a pure
 * function, so the Nth fight is derivable from the win count alone.  No
 * loaded game: MM2's first (the caller always has MM2). */
static inline uint8_t mm2_gauntlet_fight_at(uint32_t position, uint8_t games)
{
    uint16_t lap = mm2_gauntlet_lap_len(games);
    uint32_t k;
    uint8_t  r, i;

    if (lap == 0u) { return MM2_GA_ID(MM2_GA_GAME_MM2, mm2_gauntlet_game_boss(MM2_GA_GAME_MM2, 0u)); }
    k = position % lap;
    for (r = 0u; r < 16u; ++r) {                       /* rounds; no list is longer than 13 */
        for (i = 0u; i < MM2_GA_ROUND_GAMES; ++i) {
            uint8_t g = mm2_gauntlet_round_game(i);
            if (!((games >> g) & 1u) || r >= mm2_gauntlet_game_bosses(g)) { continue; }
            if (k == 0u) { return MM2_GA_ID(g, mm2_gauntlet_game_boss(g, r)); }
            k--;
        }
    }
    return MM2_GA_ID(MM2_GA_GAME_MM2, mm2_gauntlet_game_boss(MM2_GA_GAME_MM2, 0u));   /* not reached */
}

/* Where fight `id` stands in the first lap over the loaded games, -1 if the
 * order never deals it (its game not loaded, or not in its game's list: MM2's
 * Wily Machine).  A forced first fight (MM2_GAUNTLET_FORCE_GAME / _BOSS)
 * starts the run there, and the order goes on from it. */
static inline int mm2_gauntlet_fight_index(uint8_t games, uint8_t id)
{
    uint16_t lap = mm2_gauntlet_lap_len(games), p;
    for (p = 0u; p < lap; ++p) {
        if (mm2_gauntlet_fight_at(p, games) == id) { return (int)p; }
    }
    return -1;
}

/* ── Drops ──────────────────────────────────────────────────────────────────
 * Returns how many items to spawn (1 or 2) and fills `out`.  The tier decides
 * the rule; the fixed stream decides the coin flips, indexed by win count so
 * a given win always drops the same thing, in every run. */
static inline uint8_t mm2_gauntlet_drop_items(uint16_t wins,
                                              uint8_t out[2])
{
    static const uint8_t k_any[4] = {
        MM2_GA_ITEM_BIG_HEALTH,  MM2_GA_ITEM_SMALL_HEALTH,
        MM2_GA_ITEM_BIG_ENERGY,  MM2_GA_ITEM_SMALL_ENERGY
    };
    MM2GauntletTier t = mm2_gauntlet_tier(wins);
    uint32_t r = mm2_gauntlet_rand(MM2_GA_DROP_SEED, MM2_GA_STREAM_DROP, wins);

    switch (t.drop) {
    case MM2_GA_DROP_BIG_BOTH:
        out[0] = MM2_GA_ITEM_BIG_HEALTH;
        out[1] = MM2_GA_ITEM_BIG_ENERGY;
        return 2u;
    case MM2_GA_DROP_BIG_ONE:
        out[0] = ((r & 1u) != 0u) ? MM2_GA_ITEM_BIG_ENERGY
                                  : MM2_GA_ITEM_BIG_HEALTH;
        return 1u;
    case MM2_GA_DROP_ANY_ONE:
        out[0] = k_any[r % 4u];
        return 1u;
    case MM2_GA_DROP_SMALL_ONE:
    default:
        out[0] = ((r & 1u) != 0u) ? MM2_GA_ITEM_SMALL_ENERGY
                                  : MM2_GA_ITEM_SMALL_HEALTH;
        return 1u;
    }
}


/* Apply one fight's drop to the player's bars.
 *
 * `wins` is the count BEFORE this win is recorded, i.e. the same index the
 * fight itself used -- fight N asks with wins == N-1.  Awarding with the
 * incremented count would hand out the NEXT tier's drop and shift the whole
 * ramp by one, which is the kind of off-by-one that looks right in play for a
 * long time; mm2_gauntlet_apply_drop exists so that ordering is covered by a
 * test instead of living in host wiring.
 *
 * `hp` always exists; `weapon` is NULL when the buster is equipped, which is
 * the ROM's own behaviour (L82D5's $78/$79 handlers no-op with $A9 == 0) and
 * means an energy drop is simply wasted then.
 *
 * Returns the number of items awarded. */
static inline uint8_t mm2_gauntlet_apply_drop(uint16_t wins,
                                              uint8_t *hp, uint8_t *weapon)
{
    uint8_t items[2];
    uint8_t n = mm2_gauntlet_drop_items(wins, items);
    uint8_t i;

    for (i = 0u; i < n; i++) {
        uint8_t big = (uint8_t)(items[i] == MM2_GA_ITEM_BIG_HEALTH ||
                                items[i] == MM2_GA_ITEM_BIG_ENERGY);
        uint8_t amount = big ? 0x0Au : 0x02u;   /* L82D5's fill amounts */
        uint8_t is_health = (uint8_t)(items[i] == MM2_GA_ITEM_BIG_HEALTH ||
                                      items[i] == MM2_GA_ITEM_SMALL_HEALTH);
        uint8_t *target = is_health ? hp : weapon;

        if (target != NULL) {
            unsigned v = (unsigned)(*target) + amount;
            *target = (uint8_t)((v >= MM2_GA_ENERGY_FULL) ? MM2_GA_ENERGY_FULL
                                                          : (uint8_t)v);
        }
    }
    return n;
}

/* ── Per-room guarantees ────────────────────────────────────────────────────
 * Boobeam Trap cannot be beaten without enough Crash Bomber: it has more
 * targets than a full bar has shots if any are wasted, and the room has no
 * refill.  Its room therefore ALWAYS starts with three large weapon-energy
 * pickups.  This is a completability rule, not a difficulty one, so it does not
 * scale with the tier. */
#define MM2_GA_BOOBEAM_ENERGY_DROPS 3u

static inline uint8_t mm2_gauntlet_room_energy_drops(uint8_t boss)
{
    return (boss == MM2_GA_BOSS_BOOBEAM) ? MM2_GA_BOOBEAM_ENERGY_DROPS : 0u;
}

#endif /* MM2_GAUNTLET_H */
