/* mm5_password.h -- Mega Man 5's PASS WORD screen (bank $17 $83BA,
 * docs/MM456_PORT_PLAN.md, Q2): the menu (the two colours, END), the 6 x 6
 * grid of dots, the check; a wrong one says so. */
#ifndef MM5_PASSWORD_H
#define MM5_PASSWORD_H

#include "core/mm5_machine.h"

/* $17866A: the screen, its colours (rendering back on). */
void mm5_password_screen(Mm5Machine *m);

/* $1783BA: until a right password is in ($6E, $6D, the weapons): 0, then
 * on to the stage select. */
int mm5_password(Mm5Machine *m);

/* $17884A: text x ($9073) into the queue at $0780; returns the X it leaves. */
uint8_t mm5_password_text(Mm5Machine *m, uint8_t x);

#endif /* MM5_PASSWORD_H */
