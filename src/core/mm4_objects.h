/* mm4_objects.h -- Mega Man 4's object slots and sprite renderer
 * (docs/MM456_PORT_PLAN.md, P2), transcribed from the fixed bank.
 *
 * 24 slots, one array a property at a stride of $18 (MM5's definitions.asm
 * names them): type $0300, X $0330/$0348, Y $0378/$0390, speeds
 * $03A8-$0408, flags $0528 (bit 7 on screen, 6 facing, 5 behind the
 * background, 4 in the world (else a screen position), 3 kept off screen,
 * 2 not drawn), animation $0558 with its frame $0540 and timer $0570,
 * hit flash $05B8. */
#ifndef MM4_OBJECTS_H
#define MM4_OBJECTS_H

#include "core/mm4_machine.h"

void mm4_slot_clear(Mm4Machine *m, uint8_t y);                         /* $FCCF */
void mm4_anim_set(Mm4Machine *m, uint8_t x, uint8_t anim);             /* $F446 / $F490 */
void mm4_spawn_at(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim);  /* $F452 */
void mm4_spawn_here(Mm4Machine *m, uint8_t x, uint8_t y, uint8_t anim);/* $F46B */
void mm4_draw_sprites(Mm4Machine *m);                                  /* $DB3A */
void mm4_debris(Mm4Machine *m);                                        /* $DF5F */
/* $FCE3 (from4: $97 = 4 first) / $FCE7: the sprites drawn, a frame waited. */
void mm4_frame_sprites(Mm4Machine *m, int from4);
/* $FA34: one of Mega Man's shots against slot x: carry clear, $10 the shot. */
int  mm4_shot_hits(Mm4Machine *m, uint8_t x);
/* Bank $3A $8003: every object's routine (slots 1-23), the shots' hits, Mega
 * Man's touches; spikes and walls that kill him. */
void mm4_objects_run(Mm4Machine *m);
/* $3A81CC (bank $3A's $8000): Mega Man touched by slot x: hurt or dead. */
void mm4_player_touched(Mm4Machine *m, uint8_t x);

#endif /* MM4_OBJECTS_H */
