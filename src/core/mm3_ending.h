/* mm3_ending.h -- Mega Man 3's ending (docs/MM3_PORT_PLAN.md, N6). */
#ifndef MM3_ENDING_H
#define MM3_ENDING_H

#include "core/mm3_machine.h"

/* Bank $0C $8000 (bank $0C at $8000, $0E at $A000): Wily's fall, the ride
 * home, Break Man, the eight bosses' names, the credits.  The credits loop
 * forever, as the ROM's do: it never returns. */
int mm3_ending(Mm3Machine *m);

#endif /* MM3_ENDING_H */
