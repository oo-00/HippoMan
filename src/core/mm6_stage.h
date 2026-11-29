/* mm6_stage.h -- Mega Man 6's level engine (docs/MM456_PORT_PLAN.md, R3),
 * transcribed from the fixed bank ($D1FB-$DDF8).
 *
 * A stage is a data bank at $8000 ($6E) and one at $A000 ($6F): the map
 * ($52/$53: a byte per 32x32 block, eight across a screen's column of
 * rows), the blocks ($67/$66: four 16x16 tiles each), the tiles' CHR
 * ($62/$63: four pages, TL TR BL BR; the attribute and class page after
 * them, $63 + 4: class in the high nibble), and broken blocks' ($0340
 * bits: the tiles from $9B../$9F00).  The camera is $56/$57 (X) and
 * $58/$59 (Y); a point is $4D/$4F (X) and $4E/$50 (Y). */
#ifndef MM6_STAGE_H
#define MM6_STAGE_H

#include "core/mm6_machine.h"

/* $D8AB: the nametable and attribute addresses of the point $4D/$4E
 * ($5C/$5D, $5E/$5F, $5A, $6A, $6B, $6C). */
void mm6_nt_addr(Mm6Machine *m);
/* $D900: the map pointer ($54/$55) of the point, $5B its tile row. */
void mm6_map_ptr(Mm6Machine *m);
/* $D1FB: a row of 32 tiles into $07B0 and its attributes into $0300 ($60
 * = $68 for the NMI; $FB = 0).  r out. */
void mm6_row_build(Mm6Machine *m, Mm6Regs *r);
/* $D31E: a column of 30 tiles into $07B0 and its attributes ($60 = $76;
 * $FB = 1).  r out. */
void mm6_column_build(Mm6Machine *m, Mm6Regs *r);
/* $D9CD (X = $8F) / $D9CF: the terrain class under slot X + ($00, $01)
 * (signed), kept in $11 when not below it (then mapped by the stage,
 * $DAFF/$DB0F; $13 the tile).  r: X in; A, Y out. */
void mm6_probe(Mm6Machine *m, Mm6Regs *r);
/* $DB4F / $DB5E / $DB6D: the snap speeds out of a tile ($ED, or $EE). */
void mm6_snap_left(Mm6Machine *m);
void mm6_snap_right(Mm6Machine *m);
void mm6_snap_up(Mm6Machine *m);
/* $DBAD: the camera moved by $6D in direction A (1 right $DCDE, 2 left
 * $DD3E, 3 down $DD8E, 4 up $DDCE); a column or row drawn when it
 * crosses one.  X kept. */
void mm6_camera_move(Mm6Machine *m, uint8_t a, Mm6Regs *r);
/* $D6F1: slots 1-21 freed. */
void mm6_free_slots(Mm6Machine *m);
/* The screen exits (the screen object's handlers, by $9A88 of bank $39):
 * $D583 down (a pit), $D53C down (another's), $D5CD/$D60E up (a ladder's
 * top), $D64F right, $D6AF left.  Returns the carry (1: taken). */
int mm6_exit(Mm6Machine *m, uint16_t h, Mm6Regs *r);

/* $D71C: the camera a screen to the right, 128 frames (Mega Man carried). */
void mm6_scroll_right(Mm6Machine *m, Mm6Regs *r);

#endif /* MM6_STAGE_H */
