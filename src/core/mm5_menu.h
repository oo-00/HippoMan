/* mm5_menu.h -- Mega Man 5's weapon menu (docs/MM456_PORT_PLAN.md, Q5). */
#ifndef MM5_MENU_H
#define MM5_MENU_H

#include "core/mm5_machine.h"

/* Bank $01 $8000 (bank $08 at $A000), from the game's loop ($1EDE99). */
void mm5_menu(Mm5Machine *m);

#endif /* MM5_MENU_H */
