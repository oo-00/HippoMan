/* mm5_camera.h -- Mega Man 5's camera and rooms (docs/MM456_PORT_PLAN.md,
 * Q3), transcribed from the fixed bank ($1EC9DD-$1ED0C5).
 *
 * A stage is a strip of screens ($F9, the camera's X $FC) cut into rooms
 * by the table at $A950 (the stage's bank): a room's byte has its last
 * screen ($2A, $2B the screen within it) in bits 0-4, bit 5 "the next room
 * goes on to the right", bits 6-7 the way a vertical room goes (6 down, 7
 * up).  In a horizontal room the camera follows Mega Man ($C9DD: a column
 * ($D4E2) drawn each 8 px); at its end a slide into the next room ($CB5F,
 * its own frames).  At a screen's top or bottom edge ($CD10) the stage goes
 * on up or down (a room change by $A950 or the table at $A9E0): a
 * vertical scroll of its own frames ($CE7C, a row ($D583) each 8 px). */
#ifndef MM5_CAMERA_H
#define MM5_CAMERA_H

#include "core/mm5_machine.h"

/* $C9DD: the camera, once a frame (the stage's bank at $A000). */
void mm5_camera(Mm5Machine *m);

/* $CD10: at the room's edges, the stage going on up or down (a vertical
 * scroll); the camera's end. */
void mm5_camera_edges(Mm5Machine *m);
/* Bank $00 $8000 (through $F32D: the stage's bank at $A000): a room's
 * colours. */
void mm5_room_palette(Mm5Machine *m);

/* $1ED16B: the boss's shutter behind him shut (a row each 4 frames; at
 * once with rendering off, as the stage starts in the corridor). */
void mm5_shutter_close(Mm5Machine *m);

/* Blocks the objects change ($1ED7DB-$1ED8EA): slot x's block's place
 * ($22, $10), marked in $0680 ($1ED8C7), tile y drawn there (set1c: $1C
 * up, $1ED7DB; else $1ED806). */
void mm5_block_pos(Mm5Machine *m, uint8_t x);
void mm5_block_mark(Mm5Machine *m, uint8_t x);
void mm5_block_draw(Mm5Machine *m, uint8_t x, uint8_t y, int set1c);

#endif /* MM5_CAMERA_H */
