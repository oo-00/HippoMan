/* mm5_stage.h -- Mega Man 5's level drawing and tile collision
 * (docs/MM456_PORT_PLAN.md, Q2), transcribed from the fixed bank.
 *
 * A stage's layout is in bank $26 at $A000: the screen order at $A900
 * (screen $47 -> 64 bytes from $B600), one byte a 32x32 block; its tiles
 * in bank $27: blocks of four 16x16 tiles from $B200, the tiles' four CHR
 * tiles at $AD00/$AE00/$AF00/$B000 and their class and palette at $B100.
 * The front end's screens are drawn the same way. */
#ifndef MM5_STAGE_H
#define MM5_STAGE_H

#include "core/mm5_machine.h"

/* $D7A3: $20/$21 = screen Y of the stage ($47 = Y, the stage's bank in). */
void mm5_screen_ptr(Mm5Machine *m, uint8_t y);
/* $D95D: block $22 of screen $23 into the queue at $0780 (the nametable's
 * page from $10), $19 set. */
void mm5_block_queue(Mm5Machine *m);
/* $DAFC: screen $23 of stage $26/$27 into nametable $10 ($08: $2800),
 * block by block with rendering off; returns the X it leaves. */
uint8_t mm5_draw_screen(Mm5Machine *m);
/* $1EDA47: the rows or attributes the objects ask for ($1E, set by the
 * lifts and the background bosses), into the queue. */
void mm5_rows_special(Mm5Machine *m);
/* $D4E2: column $25 of screen $24 into the queue at $0780 (the nametable's
 * attributes at $0640 kept), $1A set. */
void mm5_column_queue(Mm5Machine *m);
/* $D583 / $D674: row $25 of screen $24 into the queues at $0780 and $07D0
 * (both nametables), $19 set / the other table's row from $07D0. */
void mm5_row_queue(Mm5Machine *m);
void mm5_row_other(Mm5Machine *m);
/* $D8EB: in a $46 stage, the broken blocks' bits of the columns coming in
 * cleared. */
void mm5_attr_clear(Mm5Machine *m);
/* $1EC4A1: slot X's tiles below or above it (hitbox Y from $C807) into
 * $48.., $10 (their classes or'ed), $42 (the highest); returns the Y it
 * leaves. */
uint8_t mm5_tiles_vertical(Mm5Machine *m, uint8_t x, uint8_t y);
/* $1EC5AA: slot X's tiles beside it (hitbox X from $C8E2) into $48..,
 * $10, $42 (a ladder's top read as a ladder); returns the Y it leaves. */
uint8_t mm5_tiles_horizontal(Mm5Machine *m, uint8_t x, uint8_t y);
/* $1FE7B7: slot X (not Mega Man) falls or rises by its speed and gravity,
 * stopped by the tiles; returns the carry (1: landed/hit), the Y it leaves in *y. */
int mm5_fall(Mm5Machine *m, uint8_t x, uint8_t *y);

#endif /* MM5_STAGE_H */
