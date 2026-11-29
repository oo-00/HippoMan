/* mm6_castle.h -- Mega Man 6's castles (docs/MM456_PORT_PLAN.md, R6): Mr.
 * X's fortress and Dr. Wily's castle -- their maps (bank $3B $BB06, far
 * $49 from the select's castle cell, $3FF6D4; $BA9D, far $48, $3FF6CF:
 * the way drawn a step at a time to the next stage, $51 = 8-$0F), the
 * castle stages' own routines and bosses, the scenes between them, the
 * ending. */
#ifndef MM6_CASTLE_H
#define MM6_CASTLE_H

#include "core/mm6_machine.h"

/* Far routines of the castles (bank $3A/$3B): 1 when `target` is one. */
int mm6_castle_far(Mm6Machine *m, uint32_t target, Mm6Regs *r);

/* $3ED1F3: the ending (bank $3B $876E), from the Wily Capsule's defeat;
 * it does not return. */
void mm6_ending(Mm6Machine *m, Mm6Regs *r);

/* A castle's boss room (its screen routine after $3FFA03, back at `pc` in
 * bank $39: the boss made, then $3FF95A's wait for his defeat), or a
 * resume point of it: mm6_object_code's contract (mm6_enemies_castle.c). */
int mm6_castle_boss_room(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next, uint8_t *aout);

/* The ending's threads (thread 2: $3B8C05 the letters, $3B8BCA the
 * credits' scroll): 1 when `pc` is theirs (mm6_thread_step's contract). */
int mm6_castle_thread(Mm6Machine *m, uint8_t t, uint16_t pc);

#endif /* MM6_CASTLE_H */
