/*
 * mm2_mode.h — port-side game modes.
 *
 * NOT a lift.  Nothing in this file corresponds to a ROM routine: it is the
 * port's own selection of which added gameplay mode is running, and it exists
 * because the ROM has no byte to spare for one.
 *
 * WHY NOT $CB.  The ROM's difficulty lives in $CB, which is ALSO the buster
 * animation phase (MM2FrameState.zcb_anim_phase) -- see the comment at
 * sdl_main.c's SCREEN_MENU commit and MM2TitleMenuState.z_cb_difficulty, which
 * already exists because the START/PASSWORD menu clobbers the cursor.  Two
 * readers treat $CB as a BOOLEAN (mm2_cond_asl_la929 / LE97F double damage when
 * it is zero; mm2_enemy_drop_lf25a picks the Difficult drop table when it is
 * not), so a cursor value of 2 or 3 written into $CB would read as "Difficult"
 * by luck and as a nonsense animation phase by the same byte.  The mode is
 * therefore kept here and $CB is DERIVED (mm2_mode_derive_cb), never stored
 * from the cursor.
 *
 * SHAPE: a base mode plus modifier flags, not one flat word.  The base modes
 * are mutually exclusive (one DIFF_SELECT cursor row each); the modifiers are
 * chosen on different screens entirely and layer on top.  A flat flag word
 * would make "Normal and Hardcore at once" representable; a flat enum could not
 * express "Randomizer + Hardcore".  The split matches the three UIs exactly:
 *
 *   DIFF_SELECT screen   -> base       (Normal / Difficult / Hardcore)
 *   port menu            -> RANDOMIZER (+ seed)
 *   START/PASSWORD screen-> TIMETRIAL
 *
 * The valid combinations are one table, owned by mm2_mode_is_valid, so a UI
 * that can produce an invalid pair refuses it rather than silently dropping a
 * flag.
 */
#ifndef MM2_MODE_H
#define MM2_MODE_H

#include "mm2_types.h"

/* Base mode — mutually exclusive.  Values ARE the DIFF_SELECT cursor row
 * indices, top to bottom, so the cursor index and the mode are the same
 * number and there is no mapping table to drift. */
typedef enum MM2BaseMode {
    MM2_BASE_NORMAL    = 0,
    MM2_BASE_DIFFICULT = 1,
    MM2_BASE_HARDCORE  = 2
} MM2BaseMode;
/* (The Boss Gauntlet was row 4 here until 2026-09-29; it is now BOSS GAUNTLET
 * on the boot game select, docs/BOSS_GAUNTLET_PLAN.md, and uses these bases
 * only for its difficulty tiers, mm2_gauntlet_tier.) */

/* Rows visible on the DIFF_SELECT screen.  With port modes disabled the screen
 * is the ROM's: Normal and Difficult only. */
#define MM2_BASE_COUNT_STOCK 2u
#define MM2_BASE_COUNT_MODES 3u

/* Hardcore's default world-speed delta, in percent of extra enemy steps per
 * frame (see MM2FrameState.hc_speed_pct).  40 = the world steps 40% more often
 * than the player.  Chosen by play, not by theory.  MM2_HARDCORE_PCT overrides
 * it for tuning. */
#define MM2_HARDCORE_DEFAULT_PCT 40

/* Quick Man's death beams are capped far below the world speed: they are
 * instant-kill and their survivable gaps are tuned to the player's run and
 * slide speed, which Hardcore does not change.  At the world's 40% the corridor
 * stops being tight and starts being geometrically impossible.  The beams get
 * at most this, and never more than the world itself. */
#define MM2_HARDCORE_BEAM_MAX_PCT 5

/* Modifier flags — layered on a base mode. */
#define MM2_MOD_RANDOMIZER 0x01u   /* port menu */
#define MM2_MOD_TIMETRIAL  0x02u   /* START/PASSWORD screen */

typedef struct MM2ModeState {
    uint8_t  base;   /* MM2BaseMode */
    uint8_t  mods;   /* MM2_MOD_* bitmask */
    uint32_t seed;   /* randomizer seed; meaningless without MM2_MOD_RANDOMIZER */
} MM2ModeState;

/* Implemented inline: the build lists sources explicitly per target, and every
 * one of the ~30 targets that compiles mm2_title_menu.c would otherwise have to
 * grow a second file for four branch-free helpers. */

static inline bool mm2_mode_is_valid(const MM2ModeState *mode)
{
    if (mode == NULL) {
        return false;
    }
    if (mode->base > (uint8_t)MM2_BASE_HARDCORE) {
        return false;
    }
    /* No bits outside the two defined modifiers. */
    if ((mode->mods & (uint8_t)~(MM2_MOD_RANDOMIZER | MM2_MOD_TIMETRIAL)) != 0u) {
        return false;
    }
    /* A randomized run reproduces only with its seed; a time-trial run is
     * verified by replaying inputs alone.  Refuse the pair rather than ship two
     * leaderboards that cannot be compared. */
    if ((mode->mods & MM2_MOD_RANDOMIZER) != 0u &&
        (mode->mods & MM2_MOD_TIMETRIAL) != 0u) {
        return false;
    }
    return true;
}

static inline uint8_t mm2_mode_derive_cb(uint8_t base)
{
    /* Normal is the only base that leaves $CB at 0.  (The Boss Gauntlet starts
     * at Normal rules and its win-threshold ramp raises it later.) */
    return (uint8_t)((base == (uint8_t)MM2_BASE_DIFFICULT ||
                      base == (uint8_t)MM2_BASE_HARDCORE) ? 1u : 0u);
}

static inline uint8_t mm2_mode_base_count(uint8_t modes_enabled)
{
    return (modes_enabled != 0u) ? (uint8_t)MM2_BASE_COUNT_MODES
                                 : (uint8_t)MM2_BASE_COUNT_STOCK;
}

static inline const char *mm2_mode_base_name(uint8_t base)
{
    switch (base) {
    case MM2_BASE_NORMAL:    return "NORMAL";
    case MM2_BASE_DIFFICULT: return "DIFFICULT";
    case MM2_BASE_HARDCORE:  return "HARDCORE";
    default:                 return NULL;
    }
}

#endif /* MM2_MODE_H */
