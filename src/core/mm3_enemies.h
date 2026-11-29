/* mm3_enemies.h -- Mega Man 3's enemies, items and the spawner
 * (docs/MM3_PORT_PLAN.md, N4), transcribed from banks $1C/$1D (the routines
 * by id, $83C7/$84C7) and $1A ($9C00, the spawner).
 *
 * Lifted: Needle Man's stage's enemies and what they fire, the explosion
 * that may leave an item, the items (energy, weapon energy, E-tank, 1-up),
 * a boss's arrival (routine $58) and Needle Man himself ($C0/$C7, bank 6)
 * with his needles ($AF, bank 4).  Other ids return 0: the dispatch counts
 * a fault.
 */
#ifndef MM3_ENEMIES_H
#define MM3_ENEMIES_H

#include "core/mm3_machine.h"

/* Slot x's routine for its id ($0320), as bank $1C's dispatch calls it,
 * c the carry it arrives with.  Returns 0 for an id not lifted yet. */
int mm3_enemy(Mm3Machine *m, uint8_t x, uint8_t id, int c);

/* Bank $1A $9C00: the stage's objects that scrolled into range spawned. */
void mm3_spawn(Mm3Machine *m);

#endif /* MM3_ENEMIES_H */
