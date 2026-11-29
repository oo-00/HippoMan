/* mm5_objects.h -- Mega Man 5's object slots, their movement helpers and
 * the sprite renderer (docs/MM456_PORT_PLAN.md, Q2), transcribed from the
 * fixed bank.
 *
 * 24 slots, one array a property at a stride of $18 (definitions.asm names
 * them): type $0300, X $0318/$0330/$0348 (frac/low/screen), Y
 * $0360/$0378/$0390, speeds $03A8/$03C0 (X) and $03D8/$03F0 (Y),
 * direction $0420, variables $0468-$0510, display flags $0528 (bit 7 on
 * screen, 6 vertical flip, 5 facing, 4 behind the background, 3 kept off
 * screen, 2 not drawn), animation $0558 with its frame $0540 and timer
 * $0570, hit flash $05B8.
 *
 * The renderer's Y register leaks into its callers' code (the story's
 * gravity reads its hitbox by the Y a frame's draw left), so the routines
 * that end with it return it. */
#ifndef MM5_OBJECTS_H
#define MM5_OBJECTS_H

#include "core/mm5_machine.h"

#define MM5_O_TYPE    0x0300u
#define MM5_O_XFRAC   0x0318u
#define MM5_O_XLO     0x0330u
#define MM5_O_XHI     0x0348u
#define MM5_O_YFRAC   0x0360u
#define MM5_O_YLO     0x0378u
#define MM5_O_YHI     0x0390u
#define MM5_O_XSFRAC  0x03A8u
#define MM5_O_XSPEED  0x03C0u
#define MM5_O_YSFRAC  0x03D8u
#define MM5_O_YSPEED  0x03F0u
#define MM5_O_DIR     0x0420u
#define MM5_O_LIFE    0x0450u
#define MM5_O_VARA    0x0468u
#define MM5_O_VARB    0x0480u
#define MM5_O_VARC    0x0498u
#define MM5_O_VARD    0x04B0u
#define MM5_O_VARE    0x04C8u
#define MM5_O_VARF    0x04E0u
#define MM5_O_VARG    0x04F8u
#define MM5_O_SPAWN   0x0510u
#define MM5_O_FLAGS   0x0528u
#define MM5_O_FRAME   0x0540u
#define MM5_O_ANIM    0x0558u
#define MM5_O_TIMER   0x0570u
#define MM5_O_HANDLER 0x05A0u
#define MM5_O_FLASH   0x05B8u

void mm5_anim_set(Mm5Machine *m, uint8_t x, uint8_t anim);             /* $FEA98 (entity_set_animation) */
/* $FEAA4: slot Y made at slot X's place, flags $60 as X's, cleared, anim. */
void mm5_spawn_at(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t anim);
/* $FF470: slot X's speeds and direction for direction Y ($ED4B) at speed
 * table row A. */
void mm5_speed_dir(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t a);

/* Movement ($FE8E6-$FEA86). */
void mm5_move_right(Mm5Machine *m, uint8_t x);                         /* $FE8E6 */
void mm5_move_left(Mm5Machine *m, uint8_t x);                          /* $FE90C */
void mm5_move_down_alt(Mm5Machine *m, uint8_t x);                      /* $FE92A */
void mm5_move_up_alt(Mm5Machine *m, uint8_t x);                        /* $FE94A */
void mm5_speed_y_apply_down(Mm5Machine *m, uint8_t x);                 /* $FE979 */
void mm5_speed_y_apply_up(Mm5Machine *m, uint8_t x);                   /* $FE999 */
void mm5_gravity(Mm5Machine *m, uint8_t x);                            /* $FE9B7 */
void mm5_speed_y_reset(Mm5Machine *m, uint8_t x);                      /* $FEA1E */
void mm5_speed_y_one(Mm5Machine *m, uint8_t x);                        /* $FEA29 */
void mm5_move_dir_x(Mm5Machine *m, uint8_t x);                         /* $FEA65 */
void mm5_move_dir_y(Mm5Machine *m, uint8_t x);                         /* $FEA86 */
void mm5_snap_down(Mm5Machine *m, uint8_t x);                          /* $FEEDD */
void mm5_snap_up(Mm5Machine *m, uint8_t x);                            /* $FEEF7 */

/* $DF5E: every slot's sprites from OAM offset $9F ($9D's parity the
 * order), the energy bars; returns the Y it leaves. */
uint8_t mm5_draw_objects(Mm5Machine *m, uint8_t y);
/* $FF34A: OAM cleared, the objects drawn from sprite 1, the banks kept;
 * returns Y. */
uint8_t mm5_objects_sprites(Mm5Machine *m, uint8_t y);
/* $FF363: $FF34A with $95 up (the NMI's uploads held), then a frame; returns Y. */
uint8_t mm5_objects_frame(Mm5Machine *m, uint8_t y);
/* $FF391: OAM $00-$BF cleared, the objects drawn from sprite 1 ($95 up),
 * the banks kept, a frame; returns Y. */
uint8_t mm5_objects_frame_c0(Mm5Machine *m, uint8_t y);

/* $EFF8: Mega Man's shots (slots 3-1) against slot x: 0 (the carry
 * clear) on a hit, $10 the shot's slot. */
int mm5_shot_hits(Mm5Machine *m, uint8_t x);
/* $1C809D: slot x hit by the shot in $10 ($00: $0408 bit 6, the shots
 * count): damage by the weapon's table ($A800 by type), the explosion
 * ($B8) at none left, or the shot turned away ($46). */
void mm5_shot_hit(Mm5Machine *m, uint8_t x);
/* $EF87: slot x touching Mega Man: 0 (the carry clear). */
int mm5_touch(Mm5Machine *m, uint8_t x);
/* $1C82C3: slot x's touch hurts Mega Man ($85C3 by type): hurt or dead. */
void mm5_touch_hurt(Mm5Machine *m, uint8_t x);
/* $1C8332: Mega Man dies (x: the X it is called with). */
void mm5_player_die(Mm5Machine *m, uint8_t x);

/* $FF2C4: slot X emptied. */
void mm5_slot_delete(Mm5Machine *m, uint8_t x);
/* Bank $1C $8000: every object's routine (slots 1-23) by its handler
 * (mm5_enemies.h: Crystal Man's stage's enemies, items, his fight; the
 * buster's shots, Mega Man's pieces, the effects here), from slot 5 on the
 * shots against it ($805B) and its touch hurting Mega Man ($8082), then the
 * hurting tiles ($36: hurt or dead). */
void mm5_objects_run(Mm5Machine *m);

#endif /* MM5_OBJECTS_H */
