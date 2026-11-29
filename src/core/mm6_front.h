/* mm6_front.h -- Mega Man 6's front end (docs/MM456_PORT_PLAN.md, R2):
 * thread 0 from power-on ($CCB1) -- the copyright, CAPCOM PRESENTS
 * ($D04E), the intro (bank $3D $BD00, a script), the title ($D0A6, $CE76),
 * the stage select ($F05E) and a Robot Master's show (bank $3C $80C5) --
 * the text writer (bank $3C $8631), and threads 1 and 2's palette loops. */
#ifndef MM6_FRONT_H
#define MM6_FRONT_H

#include "core/mm6_machine.h"

/* Thread 0 ($CCB1) from its start, to where the lift stops (a fault). */
void mm6_main(Mm6Machine *m);

/* $F254 ($60) / $F258 ($90): the list at ($0C) made objects of type
 * `type` in the free slots from 22 down (far $41 at `site`, $F26F), each
 * at its place with its animation. */
void mm6_spawn_list(Mm6Machine *m, Mm6Regs *r, uint8_t type, uint16_t site);

/* $F05E: the stage select to the stage picked ($51; the castles: their
 * map), for the Mega Game (mm6_mega.c): 0, or -1 where it stops
 * (m->mega_picture, a fault). */
int mm6_front_select(Mm6Machine *m, Mm6Regs *r);

#endif /* MM6_FRONT_H */
