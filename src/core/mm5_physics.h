/* mm5_physics.h -- Mega Man 5's moves against the terrain
 * (docs/MM456_PORT_PLAN.md, Q3), transcribed from the fixed bank
 * ($1FE6C7-$1FE8DD, $1FEA3F-$1FEA64, $1FED8F-$1FEF86), as mm4_physics.h
 * is MM4's.
 *
 * A slot's speed applied (mm5_objects.h), then the tiles on the probe set
 * Y read (mm5_tiles_horizontal / mm5_tiles_vertical: the classes into $48..,
 * their OR in $10, the highest in $42), then the slot put back out of a
 * solid tile ($EEAF-$EEF7).  For Mega Man (slot 0) the platform objects he
 * stands on or walks into are looked for first ($ED8F/$EDF6; $02/$03 keep
 * where he was).  The routines return the 6502's carry. */
#ifndef MM5_PHYSICS_H
#define MM5_PHYSICS_H

#include "core/mm5_machine.h"

int  mm5_move_right_probe(Mm5Machine *m, uint8_t x, uint8_t y);   /* $E6C7 */
int  mm5_move_left_probe(Mm5Machine *m, uint8_t x, uint8_t y);    /* $E708 */
int  mm5_move_down_probe(Mm5Machine *m, uint8_t x, uint8_t y);    /* $E747 */
int  mm5_move_up_probe(Mm5Machine *m, uint8_t x, uint8_t y);      /* $E780 */
int  mm5_move_dir_x_probe(Mm5Machine *m, uint8_t x, uint8_t y);   /* $EA3F: by $0420 bits 0-1 */
int  mm5_move_dir_y_probe(Mm5Machine *m, uint8_t x, uint8_t y);   /* $EA52: by bits 2-3 */
/* $ED8F / $EDF6: a platform object under/over slot x or beside it: carry.
 * ($11 / $10 the overlap, at most 8; $73 / $01 the platform's slot.) */
int  mm5_platform_vertical(Mm5Machine *m, uint8_t x, uint8_t y);
int  mm5_platform_side(Mm5Machine *m, uint8_t x, uint8_t y);
/* $EF4A / $EF60: Mega Man up / down out of the platform by $11: the carry
 * (back of where he was, $02/$03) and *z (level with it). */
int  mm5_plat_up(Mm5Machine *m, int *z);
int  mm5_plat_down(Mm5Machine *m, int *z);
void mm5_face_dir(Mm5Machine *m, uint8_t x);                      /* $EC30: $0528 bit 5 from $0420 */
void mm5_snap_left(Mm5Machine *m, uint8_t x);                     /* $EEAF: out of a wall on the right */
void mm5_snap_right(Mm5Machine *m, uint8_t x);                    /* $EEC7 */
/* $FEAF5: slot y made at slot x's place plus offset $10 ($EB62/$EBBC),
 * animation `anim` (the spawn's rest, $FEABD). */
void mm5_spawn_offset(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t anim);

#endif /* MM5_PHYSICS_H */
