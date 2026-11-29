/* mm4_thread1.h -- Mega Man 4's second thread ($C4D6): each frame the
 * random number ($E4-$E7) and the palette animations (bank $20 $B800).
 * docs/MM456_PORT_PLAN.md, P2; mm4_machine.h runs it after thread 0. */
#ifndef MM4_THREAD1_H
#define MM4_THREAD1_H

#include "core/mm4_machine.h"

/* One pass of its loop, $C4D9-$C506 (its yield is the caller's). */
void mm4_thread1_frame(Mm4Machine *m);

#endif /* MM4_THREAD1_H */
