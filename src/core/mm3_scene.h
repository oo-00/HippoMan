/* mm3_scene.h -- the scenes on the way to Wily (docs/MM3_PORT_PLAN.md, N6). */
#ifndef MM3_SCENE_H
#define MM3_SCENE_H

#include "core/mm3_machine.h"

/* @CBCE: $74 was set (a = its value) -- the castle past Break Man, the map
 * between Wily's stages; the next stage is in $22.  -1: not lifted (the
 * ending). */
int mm3_scene(Mm3Machine *m, uint8_t a);

#endif /* MM3_SCENE_H */
