/* mm4_after.h -- what follows a stage: bank $39 $8003 ($8C7C), the
 * weapon's screen and the password after a boss beaten, GAME OVER after
 * the last life, and their menu (docs/MM456_PORT_PLAN.md, P4). */
#ifndef MM4_AFTER_H
#define MM4_AFTER_H

#include "core/mm4_machine.h"

/* $8C7C: from the stage's end ($30: 7 dead, else won) to the next stage
 * start ($C541, $22 set) -- through the menu, the stage select if picked.
 * 0, or -1 where the lift stops. */
int mm4_after_stage(Mm4Machine *m);

#endif /* MM4_AFTER_H */
