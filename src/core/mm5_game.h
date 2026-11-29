/* mm5_game.h -- Mega Man 5's main thread ($DDE8, docs/MM456_PORT_PLAN.md):
 * slot 1 started, the front end (bank $17: after a death, $17859C: a life
 * off, the checkpoint), then the stage (Q3): Mega Man made, the stage's start
 * ($D311: the first screen drawn with rendering off, the room, the palettes,
 * the music), and the game's own thread (slot 0, $DE70) started in the main
 * thread's place: each frame Mega Man (mm5_player.h, bank $1B), the objects
 * (bank $1C: mm5_objects.h), the camera and rooms (mm5_camera.h), the
 * spawner -- faulted unless m->no_spawn --, the block redraws ($DA31), the
 * sprites.  His death's timer out ($1B851C) makes the main thread again.
 * Where the lift stops it faults: the weapon menu (Start, $1EDE99), GAME
 * OVER ($1785E2), the spawner ($1B988A). */
#ifndef MM5_GAME_H
#define MM5_GAME_H

#include "core/mm5_machine.h"

/* From reset: runs until the lift stops (m->faults). */
void mm5_main(Mm5Machine *m);
/* The same from the stage's start ($DE23: $26 and the rest set; the Mega
 * Game's, mm5_mega.c). */
void mm5_main_stage(Mm5Machine *m);
/* $1ED460: the stage's start again from $F9/$29 (Wily 3's teleporters). */
void mm5_stage_restart(Mm5Machine *m);

/* The gauntlet's win flow (m->ga, core/ga_flow.h; mm5_game.c): the hooks
 * the objects' code calls ($1C805B the kill, $0AA1C5 the defeat's wait cut,
 * $03A41D the exit's look held). */
void mm5_ga_kill(Mm5Machine *m, uint8_t x);
void mm5_ga_defeat_wait(Mm5Machine *m, uint8_t x);
void mm5_ga_exit(Mm5Machine *m, uint8_t x);

#endif /* MM5_GAME_H */
