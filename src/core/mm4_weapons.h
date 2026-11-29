/* mm4_weapons.h -- Mega Man 4's weapons, Rush and the adaptors
 * (docs/MM456_PORT_PLAN.md, P5): firing (bank $3C, with Mega Man) and the
 * shots' routines (object types 4-$0F, bank $3A). */
#ifndef MM4_WEAPONS_H
#define MM4_WEAPONS_H

#include "core/mm4_machine.h"

/* $3C8CBD for $A0 = 1-$0D: the weapon's fire routine ($91EB/$91F9). */
void mm4_weapon_fire(Mm4Machine *m);

/* $3C8CCC: the Mega Buster (mm4_player.c). */
void mm4_buster(Mm4Machine *m);

/* $3A884B: in a $F0 = 4 stage, shot x breaks the block (class $90) it
 * is in ($0140-$0142, a burst); a shot not strong enough is spent. */
void mm4_shot_blocks(Mm4Machine *m, uint8_t x);

/* The shots' routines (types 4-$0F): 1 if handled. */
int mm4_routine_weapons(Mm4Machine *m, uint8_t x, uint32_t key, int c);

#endif /* MM4_WEAPONS_H */
