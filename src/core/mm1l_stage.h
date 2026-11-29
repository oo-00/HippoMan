/* mm1l_stage.h -- MM1's stages, lifted (docs/MM1_LIFT_PLAN.md): the stage's
 * start (_init_regular: its first screens drawn, READY, Mega Man beamed
 * in), the screen drawing it shares with the scrolling, the sprites. */
#ifndef MM1L_STAGE_H
#define MM1L_STAGE_H

#include "core/mm1l_machine.h"

/* 5:9081 _init_regular: the stage from its checkpoint to the first pass
 * of _stage_loop (5:915E). */
void mm1l_init_regular(Mm1lMachine *m);

/* 7:D131 _sprites: every object slot's frame into OAM, the score and the
 * energy bars (mm1l_sprites.c). */
void mm1l_sprites(Mm1lMachine *m);
int  mm1l_draw_object(Mm1lMachine *m);                  /* 7:D16E: slot $0C from OAM $0D (1: full) */

#endif /* MM1L_STAGE_H */
