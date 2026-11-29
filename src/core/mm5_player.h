/* mm5_player.h -- Mega Man 5's player (docs/MM456_PORT_PLAN.md, Q3): bank
 * $1B $8000 (with $1C at $A000), transcribed.
 *
 * Mega Man is slot 0; his state is $30: 0 standing and walking, 1 in the
 * air, 2 sliding, 3 on a ladder, 6 hurt, 7 dead, 8 READY and the beam-in;
 * (Q4) $19 waiting while a boss's bar fills, $18 the victory, $0F the
 * weapon's pieces flying in, $10 the beam out.  $31 is the way he faces, $33/$34 the shooting pose (its timer, and the
 * animation offset it adds), $35 the slide's timer, $38 the buster's
 * charge, $32 the weapon (0: the buster), $AF the gravity turned over
 * (Gravity Man's: faulted). */
#ifndef MM5_PLAYER_H
#define MM5_PLAYER_H

#include "core/mm5_machine.h"

/* Bank $1B $8000: Mega Man's frame, by his state.  Returns 1 when his death's
 * timer has run out ($1B851C: the main thread restarted, the game's slot
 * killed). */
int mm5_player(Mm5Machine *m);

/* $1FF3BF: the buster's colours ($0610-$0617 from $D4B2, or the weapon's
 * from $0630) back, the palette queued. */
void mm5_buster_palette(Mm5Machine *m);

/* $1B90E3: the Mega Buster's routine (B, the charge). */
void mm5_buster(Mm5Machine *m);
/* mm5_weapons.c: the other weapons' routines ($1B9571/$9581 by $32, the
 * routine's address in $00/$01). */
void mm5_weapon_fire(Mm5Machine *m);

#endif /* MM5_PLAYER_H */
