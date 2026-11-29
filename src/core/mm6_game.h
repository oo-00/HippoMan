/* mm6_game.h -- Mega Man 6's stage (docs/MM456_PORT_PLAN.md, R3): thread
 * 0 from the stage's start ($CD49) -- the stage reset ($CE58), its start
 * ($CDC3: CHR, the map drawn a row at a time, $DBD7/$DC66; Mega Man's
 * object, type 3), the frame loop ($CD52: the spawner, the objects, the
 * sprites and the energy bars, the CHR the next screens need), a death
 * ($F0 = 2) and the restart -- and the stage's own objects: the screen
 * objects (type $80, slot 22: the camera's freedom $71, the screen's exits,
 * its routines).  Mega Man is mm6_player.c; the level engine
 * mm6_stage.c. */
#ifndef MM6_GAME_H
#define MM6_GAME_H

#include "core/mm6_machine.h"

/* Thread 0 from $CD49 (after the select or a password): the stage, its
 * deaths, GAME OVER or the stage won and the screens after it, again or
 * until the stage select is next ($CD41): 0; -1 where the lift stops (a
 * fault). */
int mm6_stage_main(Mm6Machine *m, Mm6Regs *r);

/* $DBD7: stage A drawn behind (the weapon's screen: mm6_after.c). */
void mm6_stage_load(Mm6Machine *m, Mm6Regs *r);

/* $DC66: the stage's CHR and the screen at the camera drawn (R5). */
void mm6_screen_draw(Mm6Machine *m, Mm6Regs *r);

/* $CF4A: the energy bars into OAM from $8C (Y). */
void mm6_hud(Mm6Machine *m, Mm6Regs *r);

/* An object's code from `pc` (bank << 16 | address, as mm6_run_objects
 * reaches it) to where it leaves: MM6_OBJ_YIELD ($E468: *next the address
 * it resumes at), MM6_OBJ_DELETE ($E456), MM6_OBJ_DONE (an RTS to the
 * runner, or $E477).  *a: A as it leaves. */
enum { MM6_OBJ_YIELD, MM6_OBJ_DELETE, MM6_OBJ_DONE, MM6_OBJ_NONE };
int mm6_object_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a);

/* Far routines of the stage (bank $3A/$3B): the spawner ($8120, far $40),
 * the CHR of the screen ahead ($822F, far $44; $8250, far $46), the
 * beaten Robot Masters' marks ($BA3F, far $47).  1 when `target` is one. */
int mm6_game_far(Mm6Machine *m, uint32_t target, Mm6Regs *r);

/* The Boss Gauntlet's win flow (m->ga, ga_flow.h; off: nothing): hooks at
 * $3FED3E (the pieces: his death, X 8) and $3FF974 (the room's object
 * counting to its victory, X its slot). */
void mm6_ga_beaten(Mm6Machine *m, uint8_t x);
void mm6_ga_room(Mm6Machine *m, uint8_t x);

#endif /* MM6_GAME_H */
