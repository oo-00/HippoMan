/* mm4_physics.h -- Mega Man 4's movement and terrain library
 * (docs/MM456_PORT_PLAN.md, P3), transcribed from MM4's fixed bank, as
 * mm3_physics.h is MM3's.
 *
 * Every object -- Mega Man (slot 0) and the others -- moves through these:
 * a slot's speed applied ($F22D-$F2F5), then the terrain under the probe
 * set Y read ($D2FC along a row, $D428 down a column: the tile classes into
 * $45+, the highest in $41, their OR in $10), then the slot pushed back out
 * of a solid tile ($D99F-$D9E7).  For Mega Man the platform objects he
 * stands on or walks into are checked too ($F7D8/$F843).
 *
 * The routines return the 6502's carry as their int result; X is the slot,
 * Y the probe set, as MM4 passes them.
 */
#ifndef MM4_PHYSICS_H
#define MM4_PHYSICS_H

#include "core/mm4_machine.h"

void mm4_probe_row(Mm4Machine *m, uint8_t x, uint8_t y);        /* $D2FC */
void mm4_probe_col(Mm4Machine *m, uint8_t x, uint8_t y);        /* $D428 */
void mm4_snap_d99f(Mm4Machine *m, uint8_t x);                   /* $D99F: left out of a wall */
void mm4_snap_d9b7(Mm4Machine *m, uint8_t x);                   /* $D9B7: right */
void mm4_snap_d9cd(Mm4Machine *m, uint8_t x);                   /* $D9CD: down from a ceiling */
void mm4_snap_d9e7(Mm4Machine *m, uint8_t x);                   /* $D9E7: up out of a floor */

int  mm4_move_right(Mm4Machine *m, uint8_t x, uint8_t y);       /* $F000 */
int  mm4_move_left(Mm4Machine *m, uint8_t x, uint8_t y);        /* $F049 */
int  mm4_move_down(Mm4Machine *m, uint8_t x, uint8_t y);        /* $F088 */
int  mm4_move_up(Mm4Machine *m, uint8_t x, uint8_t y);          /* $F0C1 */
int  mm4_move_vertical(Mm4Machine *m, uint8_t x, uint8_t y);    /* $F0F8: by the Y speed, gravity */
void mm4_add_vx(Mm4Machine *m, uint8_t x);                      /* $F22D: x += speed */
void mm4_sub_vx(Mm4Machine *m, uint8_t x);                      /* $F24B */
void mm4_add_vy(Mm4Machine *m, uint8_t x);                      /* $F269: y += speed */
int  mm4_sub_vy(Mm4Machine *m, uint8_t x);                      /* $F289: carry */
int  mm4_move_y_free(Mm4Machine *m, uint8_t x);                 /* $F2A7: by the Y speed, gravity, no terrain; its carry */
void mm4_fall_speed(Mm4Machine *m, uint8_t x);                  /* $F324: Y speed -1 */
int  mm4_move_dir_x(Mm4Machine *m, uint8_t x, uint8_t y);       /* $F3ED: by $0420's bits 0-1 */
int  mm4_move_dir_y(Mm4Machine *m, uint8_t x, uint8_t y);       /* $F400: by bits 2-3 */
void mm4_move_dir_x_free(Mm4Machine *m, uint8_t x);             /* $F413 */
void mm4_move_dir_y_free(Mm4Machine *m, uint8_t x);             /* $F434 */
void mm4_divide16(Mm4Machine *m, uint8_t x);                    /* $FC3A: $01:$00 / $03:$02 -> $05:$04 */
/* $F32F: Mega Man carried along by slot x's X speed (its direction; the
 * sub-pixel from its own), unless near its edge; $F3C1: pushed up out of
 * the floor after. */
void mm4_carry_player(Mm4Machine *m, uint8_t x);
void mm4_carry_player_f37c(Mm4Machine *m, uint8_t x);             /* $F37C: from the move on */
void mm4_carry_player_y(Mm4Machine *m, uint8_t x);
/* $F49C: slot y made at slot x's place plus offset $10 (tables $F50B...), animation `anim`. */
void mm4_spawn_offset(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim);
void mm4_face_dir(Mm4Machine *m, uint8_t x);                    /* $F4F6: the sprite's facing from $0420 */
void mm4_face_player(Mm4Machine *m, uint8_t x);                 /* $F4DC */
void mm4_turn(Mm4Machine *m, uint8_t x);                        /* $F6AB */
uint8_t mm4_dist_y(Mm4Machine *m, uint8_t x, int *c);           /* $F6D7 */
uint8_t mm4_dist_x(Mm4Machine *m, uint8_t x, int *c);           /* $F6E6 */
int  mm4_player_touch(Mm4Machine *m, uint8_t x);                /* $F95D: carry = not touching */
int  mm4_free_slot_x(Mm4Machine *m, uint8_t *x);                /* $FB5C: carry = none */
int  mm4_free_slot_y(Mm4Machine *m, uint8_t *y);                /* $FB6C */
int  mm4_free_slot_y4(Mm4Machine *m, uint8_t *y);               /* $FB7C: from slot 23 down to 5 */
void mm4_weapon_use(Mm4Machine *m);                             /* $FD75 */
/* $F6FD / $F70F: the way (0-15, $F776) from slot x to Mega Man / slot y. */
uint8_t mm4_aim_player(Mm4Machine *m, uint8_t x);
uint8_t mm4_aim_slot(Mm4Machine *m, uint8_t x, uint8_t y);
/* $FB8C: slot x's speeds at Mega Man, $03.$02 along the longer way, the
 * other in proportion ($FC3A twice); $0C the ways (1/2 across, 4/8 up/down). */
void mm4_aim_speed(Mm4Machine *m, uint8_t x);
/* $FD17: slot x set off the way y (0-15; $0420 from $F796), speed set a
 * (0, 8, 16: $FD45/$FD5D). */
void mm4_way_speed(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t a);
/* $F7A6: slot x's way ($04B0, 0-15) turned a step toward Mega Man, $0420 from $F796;
 * returns Y: the way, and (c, may be NULL) the carry. */
uint8_t mm4_steer_player(Mm4Machine *m, uint8_t x, int *c);

#endif /* MM4_PHYSICS_H */
