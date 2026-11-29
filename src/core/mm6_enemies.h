/* mm6_enemies.h -- Mega Man 6's enemies (docs/MM456_PORT_PLAN.md, R4):
 * the spawner's enemies ($3A81C4: a free slot by $E590), the fixed bank's
 * helpers the objects' code shares (mm6_enemy_lib.h), the hit tests both
 * ways ($ECC4/$ECC9 over $F726; the shots' side $388FDF, Mega Man's
 * $388EB9 -- in mm6_player.c), the explosion and its drop ($17), the
 * items (bank $3B $9226-$9524), and the stages' routines by address
 * (mm6_enemies_<stage>.c). */
#ifndef MM6_ENEMIES_H
#define MM6_ENEMIES_H

#include "core/mm6_machine.h"

/* The code of an object of the enemies' banks (mm6_object_code's
 * contract); MM6_OBJ_NONE when `pc` is none of theirs. */
int mm6_enemy_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a);

/* $E590: list index Y already in a slot of 8-21, or a free slot of them:
 * X; the carry: taken (or none free). */
int mm6_spawn_slot(Mm6Machine *m, Mm6Regs *r);

/* $ECC9 ($ECC4: $02 from X's Y first): the objects of slots 21-8 whose box
 * meets X's (at $00-$03): Y and the carry, A its $0583 -- from Y ($ECF5:
 * the next one below Y). */
int mm6_touch(Mm6Machine *m, Mm6Regs *r, int from_y);

/* $E5B8: $11 = $0C when slot Y is left of X, else 4 (A as it leaves). */
void mm6_l_side(Mm6Machine *m, Mm6Regs *r);

/* A stage's screen routine at `a` (bank $39, JSR $E482 from the screen
 * object; R5's stages, mm6_enemies_<stage>.c): -1 none of theirs; 0 it
 * returned; 1 it yielded (*next: the screen object's resume point); 2 the
 * object gone ($E456). */
int mm6_stage_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next);
/* The screen object resumed at `pc` (bank $39) in a stage's routine: -1
 * none of theirs; 0 on at *next in the screen object's own loop ($827E /
 * $82D5); 1 yielded again (*next); 2 the object gone ($E456). */
int mm6_stage_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next);

#endif /* MM6_ENEMIES_H */
