/* mm4_password.h -- Mega Man 4's PASS WORD screen and the castle screens
 * reached from the stage select (bank $39; docs/MM456_PORT_PLAN.md, P2). */
#ifndef MM4_PASSWORD_H
#define MM4_PASSWORD_H

#include "core/mm4_machine.h"

/* Bank $39 $9672 (A = 0 from the title): the password entered and checked
 * until valid; $A9 (beaten), $AA = 0 and the weapons ($B0-$BF) granted.
 * Returns 0 to go on to the stage select ($809D), or -1 where the lift
 * stops (m->faults). */
int mm4_password(Mm4Machine *m);

/* $80FE (the select's pick $22 >= 8): Dr. Cossack's castle screen ($8107,
 * $AA < $0F) or Dr. Wily's ($83E8), the map to the next castle stage.
 * Returns that stage ($22, 8-15), or -1 where the lift stops. */
int mm4_castle(Mm4Machine *m);

/* $92C9: text X ($9529) into the NMI's text buffer, $19 = $FF; returns
 * X after (its length). */
uint8_t mm4_message(Mm4Machine *m, uint8_t x);
/* $8F49: the password screen drawn with text A, faded in (X = $F0 after). */
void mm4_password_screen(Mm4Machine *m, uint8_t a);

#endif /* MM4_PASSWORD_H */
