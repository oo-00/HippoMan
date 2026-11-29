/* mm4_player.h -- Mega Man 4's player (docs/MM456_PORT_PLAN.md, P3):
 * bank $3C $8000 (with $3D at $A000), transcribed. */
#ifndef MM4_PLAYER_H
#define MM4_PLAYER_H

#include "core/mm4_machine.h"

/* Bank $3C $8000: Mega Man's frame (slot 0), by his state $30. */
void mm4_player(Mm4Machine *m);

#endif /* MM4_PLAYER_H */
