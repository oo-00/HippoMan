/* mm5_enemies.h -- Mega Man 5's spawner and the enemies' routines
 * (docs/MM456_PORT_PLAN.md, Q4), transcribed.
 *
 * The spawner (bank $1B $988A, spawn_entry_routine) walks the stage's list
 * ($AA00 screen, $AA80 x, $AB00 y, $AB80 id, the stage's bank at $A000)
 * from both edges as the camera moves ($AC the way it went, $AD/$AE the
 * next and previous entries): an id of $C0 up is an effect (a palette, the
 * CHR banks, a CHR animation), below it an object made in a free slot of
 * 8-23 from the tables at $1B9A42 (unless already out, $0438, or taken for
 * good, the bits at $0100). */
#ifndef MM5_ENEMIES_H
#define MM5_ENEMIES_H

#include "core/mm5_machine.h"

/* $1B988A (banks $1B/$26 in). */
void mm5_spawner(Mm5Machine *m);

/* $FEC16: slot X's direction ($0420) towards Mega Man: 1 right, 2 left. */
void mm5_face_player(Mm5Machine *m, uint8_t x);

/* $FF15F: a free slot of 8-23 (the first), or -1 (the carry set). */
int mm5_free_slot(Mm5Machine *m);

/* Bank $1D $8A63-$BFFF, and the banks the bosses' types name: slot X's
 * routine by its handler (bank at $A000); 0 if the lift has it, else -1
 * (a fault counted). */
int mm5_enemy_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);

/* The fixed bank's helpers the routines share. */
void mm5_turn(Mm5Machine *m, uint8_t x);                 /* $FEC4A */
void mm5_gravity_process(Mm5Machine *m, uint8_t x);      /* $FE968 */
void mm5_divide8(Mm5Machine *m);                         /* $FF207: $00 / $01 -> $02, rest $03 */
void mm5_take_for_good(Mm5Machine *m, uint8_t x);        /* $FF297 */
void mm5_burst(Mm5Machine *m, uint8_t x);                /* $1DA54D */
/* $FEC94: |his X - slot x's|, *c the carry (he is right of it). */
uint8_t mm5_distance_to_player(Mm5Machine *m, uint8_t x, int *c);
void mm5_gravity_up(Mm5Machine *m, uint8_t x);           /* $FE9E1 */
/* $FEC76: |his Y - slot x's|, *c the carry (he is below it). */
uint8_t mm5_vdistance_to_player(Mm5Machine *m, uint8_t x, int *c);
/* $FECC4 / $FECC2: the angle (0-15) from slot y (Mega Man) to slot x. */
uint8_t mm5_angle_from(Mm5Machine *m, uint8_t x, uint8_t y);
uint8_t mm5_angle_to_player(Mm5Machine *m, uint8_t x);

/* mm5_crystal.c / mm5_boss.c: their routines by (bank, handler): 0, or -1
 * when not theirs. */
int mm5_crystal_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_boss_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);

#endif /* MM5_ENEMIES_H */
