/* mm1l_mega.h -- the host's entries into the lifted Mega Man 1
 * (docs/MM1_LIFT_PLAN.md, L5), as mm4_mega.h's are MM4's: the Mega Game's
 * pick and the Boss Gauntlet's fight run nested from the port's own
 * screens, and brought back (m->mega) with m->mega_result (MM1L_MEGA_*):
 *   WON     a Robot Master's stage won, after his weapon's screen
 *           (the gauntlet: at the stage clear's start, the boss beaten);
 *   QUIT    GAME OVER's STAGE SELECT;
 *   ENDING  Wily 4's Wily Machine beaten, the ending and credits rolled.
 * A Wily stage won carries on as the ROM does, to the next; a Wily stage's
 * GAME OVER CONTINUE starts Wily 1 again, its STAGE SELECT comes back QUIT.
 *
 * Stages ($31): 0 Cut, 1 Ice, 2 Bomb, 3 Fire, 4 Elec, 5 Guts; 6 Wily 1.
 * `beaten`: bit n = stage n's Robot Master beaten.  The weapons got ($5D)
 * are those bosses' (7:C148's table), with the Magnet Beam once Elec Man's
 * stage is beaten. */
#ifndef MM1L_MEGA_H
#define MM1L_MEGA_H

#include <stdint.h>

#include "core/mm1l_machine.h"

/* $5D for a set of beaten stages. */
uint8_t mm1l_mega_got(const Mm1lMachine *m, uint8_t beaten);

/* After mm1l_machine_reset: power-on past the title, the select's pick
 * `stage` (0-5, or 6: Dr. Wily's show and Wily 1) at once, its show and
 * stage.  Returns the stage, -1 if it is none; mm1l_mega_run runs it. */
int  mm1l_mega_start(Mm1lMachine *m, int stage, uint8_t beaten);
void mm1l_mega_run(Mm1lMachine *m);

/* The stage won (WON): its bit. */
uint8_t mm1l_mega_beaten(const Mm1lMachine *m);

/* The select as it stands (`beaten`), drawn in m by MM1's own code
 * (6:B547, NMIs off: no frame), left before its loop.  The frames'
 * places (tile column and row of each of the seven, bank 6's $BE87), the
 * portraits in m->ram[$0200] (OAM). */
int  mm1l_mega_select_picture(Mm1lMachine *m, uint8_t beaten, uint8_t col[7], uint8_t row[7]);

/* The Boss Gauntlet (docs/BOSS_GAUNTLET_PLAN.md): after mm1l_machine_reset
 * with `prg_rw` (a writable copy of the PRG, which this patches: the
 * checkpoint's start at the boss's segment, mm1l_prg_start_seg), Robot
 * Master `stage` (0-5) with every weapon got and full ($5D = $7F), the
 * stage started straight on the boss's room (no title, select or show; the
 * knob MM1_BOSS_ROOM, mm1l_boss_room_poke: tools/mm1l_bossroomcheck.py
 * holds it to the ROM), Mega Man's energy `hp` (1-28).  Comes back WON at
 * the stage clear's start (or a fault). */
int  mm1l_gauntlet_start(Mm1lMachine *m, uint8_t *prg_rw, uint8_t stage, uint8_t hp);
uint8_t mm1l_gauntlet_hp(const Mm1lMachine *m);          /* Mega Man's energy ($6A) */
uint8_t mm1l_gauntlet_boss_hp(const Mm1lMachine *m);     /* the boss's bar ($06C1) once the fight is on */
int  mm1l_gauntlet_in_boss_room(const Mm1lMachine *m);   /* the boss's AI begun ($3E) */
int  mm1l_gauntlet_dead(const Mm1lMachine *m);           /* 7:C219 _megaman_death */

/* The boss-room start's knobs on a PRG copy and machine (mm1l_run's
 * --start-seg/--boss-room, the gauntlet's): the checkpoint patched to the
 * boss's segment. */
void mm1l_boss_room_setup(uint8_t *prg_rw, int stage);

#endif /* MM1L_MEGA_H */
