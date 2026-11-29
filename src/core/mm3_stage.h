/* mm3_stage.h -- Mega Man 3's stage engine: drawing a screen's blocks into
 * the PPU queue (docs/MM3_PORT_PLAN.md, N2 onward).
 *
 * Transcribed from MM3's fixed bank (addresses are MM3's; the code is raw
 * binary in the disassembly -- tools/mm3_dis.py lists it).  A stage bank
 * (or the title/select picture bank $13) is mapped at $A000: screens at
 * $AF00 (64 bytes each), 32x32 blocks at $B700, the 16x16 tiles' CHR at
 * $BB00-$BE00 and their palette/class at $BF00 (docs/MM3_CROSSWALK.md).
 */
#ifndef MM3_STAGE_H
#define MM3_STAGE_H

#include "core/mm3_machine.h"

void mm3_stage_bank(Mm3Machine *m);            /* LC8A0: the stage's bank at $A000 */
void mm3_screen_pointer(Mm3Machine *m, uint8_t a); /* LE8B4: $20/$21 = screen a */
void mm3_block_32(Mm3Machine *m);              /* LE882: $00/$01 = block ($28) of the screen */
void mm3_block_tiles(Mm3Machine *m);           /* LE7F4: the block's 16 tiles at $06C0, attribute in $10 */
void mm3_draw_block_row(Mm3Machine *m, uint8_t y);  /* LEEAB: one block into the queue */
void mm3_draw_screen_step(Mm3Machine *m);      /* LEF8C: 4 blocks of the screen ($70), then attributes */
void mm3_screen_block(Mm3Machine *m, uint8_t y);    /* LE8B1: $20/$21 = screen $AA00[y] */
void mm3_stage_look(Mm3Machine *m, uint8_t a);      /* bank $01 $A000: sprite CHR $EC/$ED and palette $0618 */

/* The level engine (N3). */
void mm3_stage_palette(Mm3Machine *m);          /* LC816: the stage's CHR, then LC83D */
void mm3_room_palette(Mm3Machine *m);           /* LC83D: room $2B's palette and its animation */
int  mm3_draw_column(Mm3Machine *m);            /* LE4F1: a column in direction $10 (always CLC) */
void mm3_scroll(Mm3Machine *m);                 /* LE16A: a frame of the camera, room changes */

#endif /* MM3_STAGE_H */
