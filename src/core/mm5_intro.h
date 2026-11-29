/* mm5_intro.h -- Mega Man 5's opening story (bank $0C $A000): the text
 * screens, Dr. Light's lab, Proto Man, the city; Start held cuts it short
 * (docs/MM456_PORT_PLAN.md, Q2). */
#ifndef MM5_INTRO_H
#define MM5_INTRO_H

#include "core/mm5_machine.h"

/* x: the caller's X (the music call's $00). */
void mm5_intro(Mm5Machine *m, uint8_t x);

#endif /* MM5_INTRO_H */
