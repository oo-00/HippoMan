/* mm6_mega.h -- the Mega Game's Mega Man 6 entries (docs/MM456_PORT_PLAN.md,
 * R7; MM4's and MM5's are mm4_mega.h, mm5_mega.h): the lifted MM6 run
 * nested from the Mega Game's select, and back.
 *
 * Progress as MM6's password keeps it:
 *   marks    $0692-$0695 (bits 0-7, 8-15, 16-23, 24-31): stage y's
 *            Robot Master beaten in byte $F6AF[y] -- $F6B7[y] (1: stages
 *            0-3, 2: 4-7), 4 his stage left by its second way (the Beat
 *            plate: all four with it, Beat); bit 31: $0696, the Energy
 *            Balancer.  The weapons follow from them ($3BBA45, the ROM's).
 *   beaten   bit y = stage $51 y's Robot Master: 0 Blizzard, 1 Wind,
 *            2 Plant, 3 Flame, 4 Yamato, 5 Tomahawk, 6 Knight, 7 Centaur.
 *   castle   bit n: castle stage n + 1 won ($51 = 8 + n; bits 0-3 Mr. X's
 *            fortress, 4-7 Dr. Wily's castle).
 * The core's hooks are flag checks on m->mega / mega_picture / kill_boss
 * (mm6_front.c, mm6_game.c, mm6_after.c, mm6_castle.c). */
#ifndef MM6_MEGA_H
#define MM6_MEGA_H

#include "core/mm6_machine.h"

enum { MM6_MEGA_KIND_RM, MM6_MEGA_KIND_CASTLE };

/* Power on (past the copyright, the intro and the title: as the title's
 * GAME START leaves it), the progress, then a Robot Master's pick (stage
 * 0-7: MM6's own select picks his cell, his show) or the castle (kind
 * CASTLE: all eight beaten; the map of the next castle stage by `castle`).
 * Returns the stage ($51) for mm6_mega_run, -1 if nothing started. */
int  mm6_mega_start(Mm6Machine *m, int kind, uint8_t stage, uint32_t marks, uint8_t castle);
/* The game from the stage on, back with m->mega_result set (MM6_MEGA_*;
 * NONE: a fault).  The credits' end (the ROM's RESET, $3B8B60) is ENDING. */
void mm6_mega_run(Mm6Machine *m);
uint8_t  mm6_mega_beaten(const Mm6Machine *m);
uint32_t mm6_mega_marks(const Mm6Machine *m);
uint8_t  mm6_mega_castle(const Mm6Machine *m);
/* The stage select with `marks`, drawn by MM6's code (io.frame sees each
 * frame; the last is the picture: a few frames into the select's loop). */
int  mm6_mega_select_picture(Mm6Machine *m, uint32_t marks);

/* ---- the Boss Gauntlet's (docs/BOSS_GAUNTLET_PLAN.md) --------------------
 * After mm6_machine_reset (m->io set; m->log_drop = 1 on the platform):
 * stage 0-7 is $51's order -- 0 Blizzard Man, 1 Wind Man, 2 Plant Man,
 * 3 Flame Man, 4 Yamato Man, 5 Tomahawk Man, 6 Knight Man, 7 Centaur Man.
 * Power on as mm6_mega_start's (the Energy Balancer, no Robot Master
 * beaten: his room's object sees him not beaten), then straight to the
 * stage, no select and no boss show (the stage's start, $CE58/$CDC3/$DBD7,
 * rebuilds everything the show leaves: the CHR, palette, nametable, the
 * objects, threads 1 and 2, the scroll), with the boss-room knob
 * (m->boss_room, tools/mm6_knobs.lua's MM6_BOSS_ROOM): the stage starts in
 * his room -- the beam in at its door, the room's own object walks him in,
 * the boss arrives and his bar fills as in the ROM; the eight weapons and
 * Beat full ($0689-$0691 = $1B), the Rush adaptors (Jet, Power) had.
 * hp: his energy in bar units 1-28 ($03E5 = hp - 1: MM6 keeps units - 1,
 * dead below 0) from the room's first frame (m->start_hp, poked after the
 * stage's refill).  Returns the stage, -1 if nothing started.  Then
 * mm6_mega_run: back with m->mega_result WON when the boss is beaten (his
 * room's object marked him and took Mega Man away, before the weapon
 * screen: mm6_stage_main's $CD9B), QUIT after a GAME OVER's select.
 *
 * Death: watch RAM $F0 each frame -- 2 (a life lost) or 3 (GAME OVER) --
 * as the Mega Game does; it holds in the boss rooms (his energy below 0:
 * $F0 = 2, the lives $A9 = 2 as power-on leaves them). */
int     mm6_gauntlet_start(Mm6Machine *m, uint8_t stage, uint8_t hp);
uint8_t mm6_gauntlet_hp(const Mm6Machine *m);          /* his energy 0-28 now */
uint8_t mm6_gauntlet_boss_hp(const Mm6Machine *m);     /* the boss's bar 0-28 (0 before he is there) */
int     mm6_gauntlet_in_boss_room(const Mm6Machine *m);/* 1 once the camera is in the boss's room */

#endif /* MM6_MEGA_H */
