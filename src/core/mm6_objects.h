/* mm6_objects.h -- Mega Man 6's object slots and sprite renderer
 * (docs/MM456_PORT_PLAN.md, R2), transcribed from the fixed bank.
 *
 * 23 slots, one array a property at a stride of $17: type $03A0 (0 free),
 * flags $03B7 (bit 0 not drawn, 1 not animated, 6 facing (h flip), 7 v
 * flip, 5 behind), X $0486 (hi $046F, sub $049D), Y $04CB (hi $04B4, sub
 * $04E2), code $042A/$0413 in banks $0441 (and +1): each object is a
 * coroutine that yields ($E468) where it resumes next frame; animation
 * $053E/$0527 (bank $0458), its frame $0510, timer $0555, length $04F9. */
#ifndef MM6_OBJECTS_H
#define MM6_OBJECTS_H

#include "core/mm6_machine.h"

/* $E1DD ($8C = 0) / $E1E1: every slot's sprites into $0200, the order
 * turned each frame; the rest hidden.  r: X kept, A = X, Y as it ends. */
void mm6_draw_sprites(Mm6Machine *m, Mm6Regs *r);
void mm6_draw_sprites_from(Mm6Machine *m, Mm6Regs *r);
/* $E41C: every slot's code, 22 down to 0.  r: in X; out A, X. */
void mm6_run_objects(Mm6Machine *m, Mm6Regs *r);
/* $E522: slot X's animation Y from its start. */
void mm6_anim_set(Mm6Machine *m, uint8_t x, uint8_t y);
/* $E55D: slot X's animation Y, its frame kept. */
void mm6_anim_change(Mm6Machine *m, uint8_t x, uint8_t y);
/* $E8CC (facing 1: dx mirrored when slot Y faces right) / $E8FD: slot X
 * at slot Y + offset A ($E943). */
void mm6_place_rel(Mm6Machine *m, uint8_t x, uint8_t y, uint8_t a, int facing);
/* $E4D3: slot X moved by $ED.$EB and $EE.$EC. */
void mm6_move(Mm6Machine *m, uint8_t x);
/* $E61A: the speeds of table Y at slot X's angle $03CE. */
void mm6_speeds(Mm6Machine *m, uint8_t x, uint8_t y);
/* $EBD1: an object's start from the bytes before its JSR at `site`. */
void mm6_obj_init(Mm6Machine *m, uint8_t x, uint16_t site);
/* $E485: slot X off the camera's screen (below $F8, or 4 in from its
 * left edge): the carry.  *a: A as it leaves. */
int mm6_offscreen(Mm6Machine *m, uint8_t x, uint8_t *a);
/* Wide spawn (m->wide_spawn != 0): the live window, screen X from the
 * camera ($57:$56): [*lo, *hi).  Each side is the wing's (72 px) as far as
 * the room ($71: mm6_wide.c's room()) goes; where it ends at the camera,
 * $E485's own edge (4 / 256). */
void mm6_wide_window(const Mm6Machine *m, int *lo, int *hi);
/* With m->wide_spawn, $E485's X test of slots 1-21 by mm6_wide_window:
 * 1 off, 0 on, -1 not this slot's (the stock test stands). */
int mm6_wide_off(const Mm6Machine *m, uint8_t x);
/* $E4A7: slot X at place Y ($E4B9/$E4C2). */
void mm6_place(Mm6Machine *m, uint8_t x, uint8_t y);
/* Bank $3A $81F0 (far $41): slot X a new object of type Y.  r out. */
void mm6_spawn(Mm6Machine *m, Mm6Regs *r);
/* Bank $3A $8032 (far $42): the object lists' pointers ($74-$7F) from
 * entry Y, every slot freed. */
void mm6_objects_reset(Mm6Machine *m, Mm6Regs *r);

#endif /* MM6_OBJECTS_H */
