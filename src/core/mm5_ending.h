/* mm5_ending.h -- Mega Man 5's ending and credits (docs/MM456_PORT_PLAN.md,
 * Q6): bank $0E $A000, the main thread's way when $30 = $23. */
#ifndef MM5_ENDING_H
#define MM5_ENDING_H

#include "core/mm5_machine.h"

/* $0EA000: the ending, the masters and their weapons, the credits, THE
 * END; it never returns (but for a fault).  x: the caller's X. */
void mm5_ending(Mm5Machine *m, uint8_t x);

#endif /* MM5_ENDING_H */
