/*
 * ga_flow.h -- the Boss Gauntlet's win flow in a lifted game (MM1 via mm1l,
 * MM3-MM6): what MM2's gauntlet does after every boss win, made the same in
 * every game (docs/BOSS_GAUNTLET_PLAN.md §11).
 *
 *   - the game's own boss-defeat sequence is suppressed: no freeze, no
 *     victory jingle, no teleport-out, no weapon-get screen;
 *   - the player keeps control;
 *   - the tier's drops (mm2_gauntlet_drop_items: MM2's item kinds) appear as
 *     the game's own item objects, to be picked up or not;
 *   - an exit appears, and touching it ends the fight (mega_result WON).
 *
 * Each lift's machine carries one GaFlow (`ga`), off by default: with
 * ga.on == 0 every hook is skipped and the lift runs exactly as the ROM.
 * The hooks are flag-gated RAM pokes at ROM PCs, mirrored in the game's
 * knobs Lua (MMn_GA_FLOW=1, MMn_GA_DROPS=76,78, ...), so fceux runs the same
 * patched flow for parity.  The host (sdl_main.c sdl_gauntlet_foreign) sets
 * on/drops/hurt before the run and reads the rest each frame for its log and
 * its test steering.
 */
#ifndef GA_FLOW_H
#define GA_FLOW_H

#include <stdint.h>

/* The drop kinds: MM2's pickup types (mm2_gauntlet.h MM2_GA_ITEM_*), mapped
 * by each lift to its own item objects. */
#define GA_FLOW_BIG_HEALTH    0x76u
#define GA_FLOW_SMALL_HEALTH  0x77u
#define GA_FLOW_BIG_ENERGY    0x78u
#define GA_FLOW_SMALL_ENERGY  0x79u

/* ga.state: where the flow stands (only ever rises). */
enum {
    GA_FLOW_FIGHT = 0,     /* the fight is on */
    GA_FLOW_BEATEN,        /* the boss beaten, the game's defeat sequence suppressed */
    GA_FLOW_DROPS,         /* the drops are out (the game's item objects) */
    GA_FLOW_EXIT,          /* the exit is out */
    GA_FLOW_TAKEN          /* the player touched the exit: mega_result WON follows */
};

typedef struct GaFlow {
    /* set by the host before the run */
    uint8_t on;            /* 1: the gauntlet's win flow (0: the ROM's own defeat) */
    uint8_t ndrops;        /* 0-2 */
    uint8_t drops[2];      /* GA_FLOW_* kinds */
    uint8_t hurt;          /* a test's: 1-28, Mega Man's energy set to this as the boss is beaten
                              (so a pickup shows); also stops the full-hp knob from then on */
    /* kept by the lift while on */
    uint8_t state;         /* GA_FLOW_* */
    uint8_t spawned;       /* drops actually spawned (a slot found) */
    uint8_t seq_frames;    /* frames (saturating) the game's own defeat sequence was seen
                              running after the win -- 0 when the suppression holds */
    uint8_t px, py;        /* Mega Man on screen (x, y), each frame */
    uint8_t drop_live[2];  /* 1 while drop i is still in the room */
    uint8_t drop_x[2], drop_y[2];   /* drop i on screen */
    uint8_t exit_x, exit_y;         /* the exit on screen (with state >= GA_FLOW_EXIT) */
    uint8_t exit_kind;     /* 0 the game's own object, 1 port-drawn (host checks the hitbox) */
} GaFlow;

#endif /* GA_FLOW_H */
