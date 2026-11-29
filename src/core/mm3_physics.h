/* mm3_physics.h -- Mega Man 3's movement and terrain library
 * (docs/MM3_PORT_PLAN.md, N3), transcribed from MM3's fixed bank.
 *
 * Every object -- Mega Man (slot 0) and the others -- moves through these:
 * a slot's speed applied ($F71D-$F779), then the terrain under the probe set
 * Y read ($E8D6 vertical, $E9E3 horizontal: tile classes into $42+, the
 * highest in $41, their OR in $10), then the slot pushed back out of a solid
 * tile ($EDCB-$EE13).  For Mega Man the platform objects he stands on or
 * walks into are checked too ($F97E/$FA00).
 *
 * The routines return the 6502's carry ("hit something") as their int
 * result; X is the slot, Y the probe set, as MM3 passes them.
 */
#ifndef MM3_PHYSICS_H
#define MM3_PHYSICS_H

#include "core/mm3_machine.h"

int  mm3_move_right(Mm3Machine *m, uint8_t x, uint8_t y);       /* $F580 */
int  mm3_move_left(Mm3Machine *m, uint8_t x, uint8_t y);        /* $F5C4 */
int  mm3_move_right_keep(Mm3Machine *m, uint8_t x, uint8_t y);   /* $F588: the sprite not turned */
int  mm3_move_left_keep(Mm3Machine *m, uint8_t x, uint8_t y);    /* $F5CC */
int  mm3_move_down(Mm3Machine *m, uint8_t x, uint8_t y);        /* $F606 */
int  mm3_move_up(Mm3Machine *m, uint8_t x, uint8_t y);          /* $F642 */
int  mm3_move_vertical(Mm3Machine *m, uint8_t x, uint8_t y);    /* $F67C: by the Y speed, gravity */
void mm3_probe_vertical(Mm3Machine *m, uint8_t x, uint8_t y);   /* $E8D6 */
void mm3_probe_horizontal(Mm3Machine *m, uint8_t x, uint8_t y); /* $E9E3 */
void mm3_fall_speed(Mm3Machine *m, uint8_t x);                  /* $F81B */
void mm3_add_vx(Mm3Machine *m, uint8_t x);                      /* $F71D: x += speed */
void mm3_sub_vx(Mm3Machine *m, uint8_t x);                      /* $F73B: x -= speed */
void mm3_add_vy(Mm3Machine *m, uint8_t x);                      /* $F759: y += speed */
void mm3_sub_vy(Mm3Machine *m, uint8_t x);                      /* $F779: y -= speed */
int  mm3_break_mark(Mm3Machine *m, uint8_t x);                  /* $EE57: a broken block's tile off */
void mm3_set_anim(Mm3Machine *m, uint8_t x, uint8_t anim);      /* $F835 */
void mm3_spawn_child(Mm3Machine *m, uint8_t x, uint8_t y, uint8_t anim);   /* $F846 */
int  mm3_free_slot_x(Mm3Machine *m, uint8_t *x);                /* $FC43: a free enemy slot, X */
int  mm3_free_slot_y(Mm3Machine *m, uint8_t *y);                /* $FC53: ... Y */


/* Facing, distances, touches.  Carry results as int. */
void    mm3_face(Mm3Machine *m, uint8_t x);                     /* $F869: toward Mega Man */
int     mm3_face_sprite(Mm3Machine *m, uint8_t x);              /* $F883: the sprite flipped to match */
uint8_t mm3_dist_y(Mm3Machine *m, uint8_t x, int *c);           /* $F8B3: |dy|, c: he is below */
uint8_t mm3_dist_x(Mm3Machine *m, uint8_t x, int *c);           /* $F8C2: |dx|, c: he is right */
int     mm3_player_touch(Mm3Machine *m, uint8_t x);             /* $FAE2: 0 = touching him */
int     mm3_shot_hit(Mm3Machine *m, uint8_t x);                 /* $FB7B: 0 = a shot ($10) hit it */
void    mm3_snap_up(Mm3Machine *m, uint8_t x);              /* $EE13: out of the floor, up */
void    mm3_divide(Mm3Machine *m);                              /* $FCEB */
void    mm3_divide16(Mm3Machine *m, uint8_t x);                 /* $FD11: $00:$01 / $02:$03 -> $04:$05 (X kept in $09) */
void    mm3_aim(Mm3Machine *m, uint8_t x);                      /* $FC63: at him, speed $02:$03; $0C the way */

#endif /* MM3_PHYSICS_H */
