/* mm3_menu.h -- Mega Man 3's weapon menu (docs/MM3_PORT_PLAN.md, N4),
 * transcribed from bank 2 ($A000).  The menu slides up from the bottom of
 * the screen over an IRQ split (index 1), shows the weapons' energy, and
 * slides away.
 *
 * Lifted: the weapon get ($A000): the menu opens by itself, the new
 * weapon's bar fills, it closes on the new weapon; the pause menu ($A003).
 */
#ifndef MM3_MENU_H
#define MM3_MENU_H

#include "core/mm3_machine.h"

/* Bank 2 $A000 (the caller maps it): the weapon $A1/$B4 just won, shown
 * filling; it is selected when the menu closes. */
void mm3_weapon_get(Mm3Machine *m);

/* Bank 2 $A003 (the caller maps it): the pause menu -- a weapon chosen
 * (and its page's Rush shown in), an E-tank drunk, the page turned (B). */
void mm3_pause(Mm3Machine *m);

#endif /* MM3_MENU_H */
