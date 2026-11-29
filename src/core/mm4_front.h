/* mm4_front.h -- Mega Man 4's front end (docs/MM456_PORT_PLAN.md, P2):
 * bank $39, transcribed over the MM4 machine -- the copyright and CAPCOM
 * screens, the story (mm4_story.h) and the title in turn, GAME START or
 * PASS WORD, the stage select, the boss's show. */
#ifndef MM4_FRONT_H
#define MM4_FRONT_H

#include "core/mm4_machine.h"

/* Bank $39 $800C: power-on to the stage picked ($22), or -1 where the lift
 * stops (a fault). */
int mm4_front_run(Mm4Machine *m);

/* $85AD: the camera, the room's state and the specials cleared. */
void mm4_front_reset_vars(Mm4Machine *m);

/* $9281: text Y typed out, a letter every 10 frames (_x: X at the call,
 * which the first click's $F6BE keeps in $00). */
void mm4_front_type_name(Mm4Machine *m, uint8_t y);
void mm4_front_type_name_x(Mm4Machine *m, uint8_t y, uint8_t x);

/* $809D: the stage select to the stage picked ($22), or -1. */
int mm4_front_select(Mm4Machine *m);

/* The Mega Game's (mm4_mega.c): stage $22's boss's show ($8F93), as
 * the select's pick leaves it. */
void mm4_front_boss_intro(Mm4Machine *m);

#endif /* MM4_FRONT_H */
