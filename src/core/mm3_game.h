/* mm3_game.h -- Mega Man 3's game: the main thread from the stage's start
 * ($C8F7) -- a stage drawn, READY, Mega Man beamed in, then the frame loop
 * ($CA73): pause, Mega Man, the camera, the objects, the spawner, the
 * stage's specials (bank $09), the sprites (docs/MM3_PORT_PLAN.md, N3).
 *
 * A death costs a life and goes back to the last checkpoint ($CB78); the
 * last life, to GAME OVER.  A stage won goes on through the weapon's screen,
 * the password and the select to the next stage (mm3_front.h).  The
 * spawner (bank $1A $9C00, mm3_enemies.h) runs unless m->no_spawn (N3's
 * runs) -- or only for entry m->spawn_only (a boss's test).  Not yet (they
 * count a fault and return): the pause menu, the cutscenes.  Lag frames
 * come from m->lags (mm3_lag).
 */
#ifndef MM3_GAME_H
#define MM3_GAME_H

#include "core/mm3_machine.h"

/* The game from $C8F7, after the front end.  Returns when it reaches what
 * is not lifted yet (m->faults says why). */
void mm3_game_run(Mm3Machine *m);

/* The boss-room knob (m->boss_room, the Boss Gauntlet's): stage n's (0-7,
 * $22) boss room, its screen ($F9) -- 0 for any other stage. */
uint8_t mm3_boss_room_screen(uint8_t stage);

/* The gauntlet's win flow (m->ga, core/ga_flow.h): the hooks the objects'
 * and the player's code call ($8109 the kill, $CD8B the victory cut). */
void mm3_ga_kill(Mm3Machine *m, uint8_t x);
void mm3_ga_player(Mm3Machine *m);

#endif /* MM3_GAME_H */
