/* mm4_stage.h -- Mega Man 4's level drawing (docs/MM456_PORT_PLAN.md, P2),
 * transcribed from the fixed bank.
 *
 * A stage is one 8 KB bank at $A000 ($22 | $20): 16x16 tiles as four CHR
 * tile tables ($A000 TL, $A100 TR, $A200 BL, $A300 BR) and a class and
 * palette byte ($A400); 32x32 blocks of four tiles from $A500; screens of
 * 8x8 blocks, 64 bytes each from $A900; the screen order at $B500 (by room
 * $2A); room bytes $B530; palettes $B590.  The front end's screens are
 * stage screens too. */
#ifndef MM4_STAGE_H
#define MM4_STAGE_H

#include "core/mm4_machine.h"

/* $D2CE (switch_bank) / $D2D7: $20/$21 = screen Y of the stage. */
void mm4_screen_ptr(Mm4Machine *m, uint8_t y, int switch_bank);
/* $CFB1: column $24 of room $2A into the NMI's vertical queue. */
void mm4_draw_column(Mm4Machine *m);
/* $DA05: CHR set X uploaded (rendering off). */
void mm4_chr_upload(Mm4Machine *m, uint8_t x);
/* $D17F: block $29 of the screen at $20/$21 into $06C0-$06CF, palettes $10. */
void mm4_block_tiles(Mm4Machine *m);

/* ---- the camera and rooms ($C96E-$CFB0) ---- */
/* $C96E: the camera, once a frame: the horizontal follow, the room's end
 * (a slide of its own frames), the vertical scrolls (their own frames). */
void mm4_camera(Mm4Machine *m);
/* $CEE1: a room entered: palettes, room state cleared, CHR stream begun. */
void mm4_room_enter(Mm4Machine *m);
/* $D052 / $D143: row $24 of room $2A into the horizontal queues (both
 * tables) / the other table's row from $07D0. */
void mm4_row_draw(Mm4Machine *m);
void mm4_row_draw_other(Mm4Machine *m);
/* $DA8B: CHR stream A begun (bank $29 left in) / $DABB: a step of it. */
void mm4_chr_stream_begin(Mm4Machine *m, uint8_t a);
void mm4_chr_stream_step(Mm4Machine *m);
/* $E682 / $E751: the boss shutter closes / opens (16 frames each). */
void mm4_shutter_close(Mm4Machine *m);
void mm4_shutter_open(Mm4Machine *m);

#endif /* MM4_STAGE_H */
