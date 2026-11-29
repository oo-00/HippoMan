/* mm3_enemy_lib.h -- what the enemy routines share (mm3_enemies*.c): the
 * slot arrays, the RAM and ROM accessors, and the little routines several
 * stages' enemies call.  Internal to the enemy files. */
#ifndef MM3_ENEMY_LIB_H
#define MM3_ENEMY_LIB_H

#include "core/mm3_machine.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define O_FLAGS   0x0300u
#define O_ID      0x0320u
#define O_XSUB    0x0340u
#define O_X       0x0360u
#define O_XSCR    0x0380u
#define O_YSUB    0x03A0u
#define O_Y       0x03C0u
#define O_YSCR    0x03E0u
#define O_VXSUB   0x0400u
#define O_VX      0x0420u
#define O_VYSUB   0x0440u
#define O_VY      0x0460u
#define O_HIT     0x0480u
#define O_DIR     0x04A0u
#define O_SPAWN   0x04C0u
#define O_HP      0x04E0u
#define O_T0      0x0500u        /* the routines' own counters */
#define O_T1      0x0520u
#define O_T2      0x0540u
#define O_T3      0x0560u
#define O_SPRITE  0x0580u
#define O_FRAME   0x05A0u
#define O_ANIM    0x05C0u
#define O_TIMER   0x05E0u

#define T_BEATEN_BITS 0xDEC2u    /* bit n, n = 0-7 */

void mm3e_by_dir(Mm3Machine *m, uint8_t x);             /* L1C_9776: x by the speed, its way */
void mm3e_fly(Mm3Machine *m, uint8_t x);                /* L1C_9885: fly; gone off the screen's height */
int  mm3e_face_turn(Mm3Machine *m, uint8_t x);          /* L06_A836: face him, the sprite flipped too */
uint8_t mm3e_heading(Mm3Machine *m, uint8_t x);         /* LF8D9: his direction from x, 0-15 */

/* The stages' enemy files: 1 = the id's routine ran, 0 = not theirs. */
int mm3_enemy_hard(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_top(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_magnet(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_shadow(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_spark(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_snake(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_gemini(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_weapon(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_doc(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_wily1(Mm3Machine *m, uint8_t x, uint8_t id, int c);
int mm3_enemy_wily2(Mm3Machine *m, uint8_t x, uint8_t id, int c);
void mm3e_carry_down(Mm3Machine *m, uint8_t x);         /* L1D_B2AF: a lift down, him on it */
void mm3e_bomb_0c(Mm3Machine *m, uint8_t x);            /* L1C_9F12: routine $0C */
void mm3e_burst(Mm3Machine *m, uint8_t x);              /* L1D_A960: routines $19/$3A */
void mm3e_laser(Mm3Machine *m, uint8_t x, uint16_t table, uint8_t down, uint8_t up);
void mm3e_proto_man(Mm3Machine *m, uint8_t x);          /* routines $52/$53 */
void mm3e_proto_whistle(Mm3Machine *m, uint8_t x);      /* L1D_A249: his whistle, Mega Man held */
void mm3e_proto_rise(Mm3Machine *m, uint8_t x);         /* L1D_A1A2: up and away */

#endif /* MM3_ENEMY_LIB_H */
