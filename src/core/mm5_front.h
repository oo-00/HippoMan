/* mm5_front.h -- Mega Man 5's front end (docs/MM456_PORT_PLAN.md, Q2): bank
 * $17 (with bank $0C at $A000), transcribed over the MM5 machine -- the
 * copyright and CAPCOM screens, the story (mm5_intro.h) and the title in
 * turn, GAME START (the stage select, the boss's show) or PASS WORD. */
#ifndef MM5_FRONT_H
#define MM5_FRONT_H

#include "core/mm5_machine.h"

/* Bank $17 $8000: power-on to the stage picked ($26), or -1 where the lift
 * stops (a fault).  x is the main thread's X on the call. */
int mm5_front_run(Mm5Machine *m, uint8_t x);

/* $1FF3F2: the game's state cleared ($30-$3F, $50-$5F, scrolls, the
 * animations, $06C0-$06FF, $0680-$069E), the weapon's kept for $30 =
 * $16/$17. */
void mm5_clear_state(Mm5Machine *m);

/* $1789FC: CHR banks $EA-$EF and the 32 colours of set Y ($8B74). */
void mm5_front_palette(Mm5Machine *m, uint8_t y);

/* $1780E1: the stage select alone (the Mega Game's, mm5_mega.c): 0 with a
 * stage picked, -1 where it stops (m->mega_picture, a fault). */
int mm5_front_select(Mm5Machine *m);

#endif /* MM5_FRONT_H */
