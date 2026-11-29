/* mm6_player.h -- Mega Man in Mega Man 6 (docs/MM456_PORT_PLAN.md, R3),
 * transcribed: his objects in slot 0 -- type 3 (bank $3B $8DE2, the
 * beam-in: $E037 in the fixed bank), type 4 (bank $38 $802D: standing,
 * walking, in the air, the slide, the ladder, the buster and its charge,
 * the camera's follow, his death and the pit's) -- and theirs: the shots
 * (types 9-$0B, 6), the slide's dust (2), the death's pieces (8), and the
 * charge's palette thread (thread 1, bank $3B $90E2).
 *
 * His code is a coroutine: each yield (JSR $388E95: the pause, the hits,
 * the camera, the screen's edges, then $E468) is a resume point here, as
 * the ROM's are addresses. */
#ifndef MM6_PLAYER_H
#define MM6_PLAYER_H

#include "core/mm6_machine.h"

/* Mega Man's and his objects' code (mm6_object_code's contract);
 * MM6_OBJ_NONE when `pc` is none of theirs. */
int mm6_player_code(Mm6Machine *m, uint8_t x, uint32_t pc, uint16_t *next, uint8_t *a);

/* Thread 1's charge flash (bank $3B $90E2), from m->tpc[t] to its next
 * yield.  0 when `pc` is not its. */
int mm6_player_thread(Mm6Machine *m, uint8_t t, uint16_t pc);

/* $FED3E: the music off, a frame, the explosion's sound, a frame, then
 * the 16 pieces (type 8) of slot X's place into free slots from 21 down. */
void mm6_pieces(Mm6Machine *m, Mm6Regs *r);

/* The weapons' shared routines (mm6_weapons.c): $388FDF, slot X's hits
 * ($0583: its damage) and kept while on the screen -- 1 it yields (the
 * caller's JSR resumes), 0 gone ($E456); $388C43, a shot's start in front
 * of him; $389E8E, the weapon's energy by A (1: none left, the object
 * gone). */
int  mm6_shot_hits(Mm6Machine *m, uint8_t x);
void mm6_shot_begin(Mm6Machine *m, uint8_t x);
int  mm6_weapon_energy(Mm6Machine *m, uint8_t x, uint8_t a);

/* $E0FD: his state A, its animation by $98 and $9B (X = 0). */
void mm6_player_state(Mm6Machine *m, uint8_t a, Mm6Regs *r);

/* $3FE037: the beam falls in from $04CB, lands (sound $37), his pose 8
 * frames, then type 4 in slot 0 (far $41).  x: X as it is called (R6). */
void mm6_beam_fall(Mm6Machine *m, uint8_t x, Mm6Regs *r);

/* $3EDFB9: his teleport out: the CHR, the pose's flash, the beam up and
 * off the top (R6). */
void mm6_beam_out(Mm6Machine *m, Mm6Regs *r);

/* $3FE0BB: the landing's pose 8 frames, then type 4 in slot 0 (R6). */
void mm6_beam_pose(Mm6Machine *m, Mm6Regs *r);

/* $389253: the weapon menu (mm6_menu.c), from his yield on Start. */
void mm6_menu(Mm6Machine *m, Mm6Regs *r);

#endif /* MM6_PLAYER_H */
