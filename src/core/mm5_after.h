/* mm5_after.h -- Mega Man 5's screens between stages (docs/MM456_PORT_PLAN.md,
 * Q4): bank $17.
 *
 * After a Robot Master ($30 = $10 as the main thread starts again,
 * $17801F): the items taken forgotten, then Mega Man in space as the
 * weapon's name is typed ($178860), the password and CONTINUE / STAGE
 * SELECT ($17853B).  After the last life ($1785E2): GAME OVER, the
 * password, the same menu. */
#ifndef MM5_AFTER_H
#define MM5_AFTER_H

#include "core/mm5_machine.h"

/* $17801F: 1 to the stage select, 0 the same stage again ($26), -1 where
 * the lift stops. */
int mm5_after_stage(Mm5Machine *m);

/* $1785E2: as mm5_after_stage. */
int mm5_game_over(Mm5Machine *m);

#endif /* MM5_AFTER_H */
