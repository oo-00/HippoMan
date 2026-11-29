/* mm3_objects.h -- Mega Man 3's object engine (docs/MM3_PORT_PLAN.md, N2
 * onward): 32 slots of arrays with a $20 stride from $0300
 * (docs/MM3_CROSSWALK.md section 4), transcribed from MM3's fixed bank.
 *
 * N2 needs the part the boss intro uses: clearing the slots and OAM, a
 * slot's vertical motion, and the sprite renderer that turns every live
 * slot's animation frame into OAM entries (frames in banks $1A/$1B or $15
 * at $8000, shapes and offsets in banks $14/$19 at $A000).
 */
#ifndef MM3_OBJECTS_H
#define MM3_OBJECTS_H

#include "core/mm3_machine.h"

void mm3_objects_clear_oam(Mm3Machine *m);      /* LC5E9 */
void mm3_objects_clear(Mm3Machine *m);          /* LC628: slots 1-31 empty */
void mm3_objects_draw(Mm3Machine *m);           /* LF034: every slot to OAM, and the HP bars */
void mm3_object_move_y(Mm3Machine *m, uint8_t x);  /* LF797: fall under gravity ($99) */
void mm3_move_y_down(Mm3Machine *m, uint8_t x);    /* LF7A8 */
void mm3_move_y_up(Mm3Machine *m, uint8_t x);      /* LF7C8 */
void mm3_gravity(Mm3Machine *m, uint8_t x);        /* LF7E6: the Y speed, less $99 a frame */
void mm3_objects_frame(Mm3Machine *m);          /* LFD52: draw, one frame (the boss intro's) */
void mm3_objects_draw_wait(Mm3Machine *m);      /* LFF5B */
/* Bank $1C $800C: every slot's routine (1-31; mm3_enemies.h), then for
 * slots 16-31 Mega Man's shots against it ($8102: damage by weapon from
 * bank $0A, the explosion, a boss's bar and death) and it against him
 * ($8097: hurt, or dead). */
void mm3_objects_dispatch(Mm3Machine *m);
int  mm3_weapon_hit_body(Mm3Machine *m, uint8_t x);
void mm3_touch(Mm3Machine *m, uint8_t x);          /* bank $1C $8009 (L8097): it against Mega Man */  /* bank $1C $8003 (L8109): the shots, no hittable test; carry */

#endif /* MM3_OBJECTS_H */
