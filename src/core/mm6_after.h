/* mm6_after.h -- Mega Man 6 after a stage (docs/MM456_PORT_PLAN.md, R4):
 * the weapon's screen ($3FF6FB: far $4A, bank $3B $BD1B) after a Robot
 * Master is beaten, and the password with its menu ($3FF2B4: the grid
 * (far $4C), its dots ($F473), the menu (far $02, bank $3C $801D)) after
 * it and after GAME OVER ($11: 0 the stage select, else the stage again). */
#ifndef MM6_AFTER_H
#define MM6_AFTER_H

#include "core/mm6_machine.h"

/* $3FF6FB: the weapon won ($51 the stage). */
void mm6_weapon_get(Mm6Machine *m, Mm6Regs *r);
/* $3FF2B4: the password and the menu; $11 the choice. */
void mm6_password_menu(Mm6Machine *m, Mm6Regs *r);

/* Far routines of these screens (bank $3C $801D, bank $3B $BA45 and
 * $BD1B).  1 when `target` is one. */
int mm6_after_far(Mm6Machine *m, uint32_t target, Mm6Regs *r);

#endif /* MM6_AFTER_H */
