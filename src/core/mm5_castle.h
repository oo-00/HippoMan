/* mm5_castle.h -- Mega Man 5's castles (docs/MM456_PORT_PLAN.md, Q6): the
 * scenes between the castle stages, bank $17 $9272-$97EA. */
#ifndef MM5_CASTLE_H
#define MM5_CASTLE_H

#include "core/mm5_machine.h"

/* $179272: Proto Man's castle's map, $26 = $6C the next castle stage. */
void mm5_castle_map(Mm5Machine *m);
/* $1792CD: Dr. Wily's castle's map, $26 = $6C the next. */
void mm5_castle_wily_map(Mm5Machine *m);
/* $1792FD / $1792A2 on: the map's music (Wily's), blink, sprites and path. */
void mm5_castle_wily_rest(Mm5Machine *m, int wily, uint8_t x0);

/* $179331: Proto Man's castle falls (after its fourth stage), then Wily's map. */
void mm5_castle_fall(Mm5Machine *m);

#endif /* MM5_CASTLE_H */
