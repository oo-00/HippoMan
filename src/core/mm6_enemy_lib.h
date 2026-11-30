/* mm6_enemy_lib.h -- what the enemies' code of every stage shares
 * (docs/MM456_PORT_PLAN.md, R4): the address macros, the coroutine's
 * macros and the fixed bank's helpers (mm6_enemies.c), as mm5_enemy_lib.h
 * is MM5's.
 *
 * An object's code is a coroutine (mm6_objects.h): it runs from where it
 * resumes ($042A/$0413) to a yield -- JSR $E468 itself, or one of the
 * helpers that end in it ($E9D3, $EA1C, $EA6A, $EA7C, $EA95, $EAB3: the
 * hit's damage taken, off the screen deleted) -- which keeps the address
 * after the JSR.  Here each resume point is a case of the routine's
 * switch; a routine returns MM6_OBJ_YIELD (co->next: the resume point),
 * MM6_OBJ_DELETE ($E456) or MM6_OBJ_DONE ($E477, an RTS to the runner). */
#ifndef MM6_ENEMY_LIB_H
#define MM6_ENEMY_LIB_H

#include "core/mm6_enemies.h"
#include "core/mm6_game.h"
#include "core/mm6_objects.h"
#include "core/mm6_stage.h"

#include <stddef.h>

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define WR(a, v)  mm6_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* the slot arrays (stride $17) */
#define O_TYPE    0x03A0u
#define O_FLAGS   0x03B7u
#define O_ANGLE   0x03CEu
#define O_HP      0x03E5u
#define O_LIST    0x03FCu
#define O_XHI     0x046Fu
#define O_X       0x0486u
#define O_XSUB    0x049Du
#define O_YHI     0x04B4u
#define O_Y       0x04CBu
#define O_YSUB    0x04E2u
#define O_HIT     0x056Cu     /* the hit taken: weapon << 4 | damage */
#define O_DMG     0x0583u     /* what touching it does (class << 4 | damage) */
#define O_BOX     0x059Au
#define O_T0      0x05B1u
#define O_T1      0x05C8u
#define O_T2      0x05DFu
#define O_T3      0x05F6u
#define O_T4      0x060Du
#define O_T5      0x0624u
#define O(arr, x) R((arr) + (x))

typedef struct { uint16_t next; } Mm6Co;

/* The object's code, from a resume point. */
typedef int (*Mm6Code)(Mm6Machine *m, uint8_t x, uint16_t pc, Mm6Co *co, Mm6Regs *r);
typedef struct { uint8_t bank; uint16_t lo, hi; Mm6Code fn; } Mm6CodeAt;

/* A yield at `site` (the JSR's address): resumes at site + 3. */
#define YIELD(site) do { co->next = (uint16_t)((site) + 3u); m->obj_a = (uint8_t)(co->next >> 8); \
                         return MM6_OBJ_YIELD; } while (0)
/* JSR <helper> at `site`, the helper ending in $E468 (or $E456/$E477). */
#define YH(site, call) do { int k_; J(k_ = (call)); if (k_ != MM6_OBJ_YIELD) { return k_; } \
                            YIELD(site); } while (0)
/* JMP $E456 / $E477 */
#define DELETE() do { m->obj_a = 0xFFu; return MM6_OBJ_DELETE; } while (0)
#define DONE(a_) do { m->obj_a = (uint8_t)(a_); return MM6_OBJ_DONE; } while (0)

/* ---- the fixed bank's helpers (mm6_enemies.c); r: the registers ---- */

/* $E485: off the screen (the carry); r->a, r->y as it leaves. */
int  mm6_l_offscreen(Mm6Machine *m, Mm6Regs *r);
/* Wide spawn: a, or $FF when Mega Man is more than 255 px from slot X
 * (an 8-bit |dx| of the ROM's would wrap); a with the mode off. */
uint8_t mm6_l_wide_dx(const Mm6Machine *m, uint8_t x, uint8_t a);
/* The yields: $E9D3 (damage, the flash, the explosion $17), $EA1C (the
 * same, $25), $EA6A (no damage), $EA7C (kept above the top), $EA95 ($14:
 * $E9D3), $EAB3 (A: a table of damage by weapon). */
int  mm6_y_e9d3(Mm6Machine *m, Mm6Regs *r);
int  mm6_y_ea1c(Mm6Machine *m, Mm6Regs *r);
int  mm6_y_ea6a(Mm6Machine *m, Mm6Regs *r);
int  mm6_y_ea7c(Mm6Machine *m, Mm6Regs *r);
int  mm6_y_ea95(Mm6Machine *m, Mm6Regs *r);
int  mm6_y_eab3(Mm6Machine *m, Mm6Regs *r);
/* $E468 from a subroutine's own JSR (the caller's resume): *kind. */
/* $EB72: the weapon's own effect on slot X's hit: 2 when it went into
 * $EB9D's loop (a yield: return MM6_OBJ_YIELD), else 0 (R5). */
int  mm6_l_hit_effect(Mm6Machine *m, Mm6Regs *r);
/* $CC70: $01:$00 / $03:$02 -- the quotient $04 (low), $05 ($00); X kept (R5). */
void mm6_l_divide(Mm6Machine *m, Mm6Regs *r);
/* $E59B: a free slot of 21-8 into X (the carry: none, X = 7). */
int  mm6_l_free(Mm6Machine *m, Mm6Regs *r);
/* $E5AB: a new object of type Y in a free slot (X; the carry: none). */
int  mm6_l_new(Mm6Machine *m, Mm6Regs *r);
/* $E5B6 (Y = 0) / $E5B8: $11 = $0C when slot Y is left of X, else 4. */
/* $E5DF: X's flips from its angle ($E5CF). */
void mm6_l_flip(Mm6Machine *m, Mm6Regs *r);
/* $E5EF: animation (A << 3 | angle & 7) of $E603. */
void mm6_l_anim_dir(Mm6Machine *m, Mm6Regs *r);
/* $E60B (STA angle) / $E60E: speeds of table Y at the angle ($E61A), moved
 * ($E4D3); $E614: moved over the terrain ($EC11). */
void mm6_l_speeds(Mm6Machine *m, Mm6Regs *r);
void mm6_l_speed_move(Mm6Machine *m, Mm6Regs *r);
void mm6_l_speed_move_terrain(Mm6Machine *m, Mm6Regs *r);
/* $E4CB (the subpixels 0) / $E4D1 / $E4D3: X moved by $ED.$EB, $EE.$EC. */
void mm6_l_move0(Mm6Machine *m, Mm6Regs *r);
void mm6_l_move(Mm6Machine *m, Mm6Regs *r);
/* $E522 / $E55D with the registers. */
void mm6_l_anim(Mm6Machine *m, Mm6Regs *r);
void mm6_l_anim_keep(Mm6Machine *m, Mm6Regs *r);
/* $E8BC (mirrored when Y's angle is 4) / $E8CC (1) / $E8FD: X at slot Y +
 * offset A ($E943). */
void mm6_l_place(Mm6Machine *m, Mm6Regs *r, int mode);
/* $EC06 ($40) / $EC0A ($2A) / $EC0C (A): the fall ($ECA4), then $EC11: moved
 * over the terrain by the probes at ($08); $11/$12 what it met. */
void mm6_l_fall_terrain(Mm6Machine *m, Mm6Regs *r, uint8_t g);
void mm6_l_move_terrain(Mm6Machine *m, Mm6Regs *r);
/* $ECA4: $05DF/$05F6 += $00 (| 1), 7 at most: $EC/$EE. */
void mm6_l_fall(Mm6Machine *m, Mm6Regs *r);
/* $ECFC (Y = 0) / $ECFE / $ED01: the angle a step towards slot Y. */
void mm6_l_turn(Mm6Machine *m, Mm6Regs *r);
void mm6_l_turn_to(Mm6Machine *m, Mm6Regs *r);
/* $ED21: its list entry taken for good ($0650). */
void mm6_l_taken(Mm6Machine *m, Mm6Regs *r);
/* $EDA8 (Y = 0) / $EDAA: slot Y within $00 (X) and $01 (Y) of X: $11. */
void mm6_l_near(Mm6Machine *m, Mm6Regs *r);
/* $EE19 / $EE69 / $EE9A / $EEC9: the speeds' steps by Y ($EEF8/$EF02). */
void mm6_l_accel_x(Mm6Machine *m, Mm6Regs *r);
void mm6_l_decel_x(Mm6Machine *m, Mm6Regs *r);
void mm6_l_accel_y(Mm6Machine *m, Mm6Regs *r);
void mm6_l_decel_y(Mm6Machine *m, Mm6Regs *r);
/* $EF0C: facing Mega Man; $EF18: turned about. */
void mm6_l_face(Mm6Machine *m, Mm6Regs *r);
void mm6_l_about(Mm6Machine *m, Mm6Regs *r);
/* $F8AE (Y: the target) / $F8BD (at $08-$0A): the angle to it in $11. */
void mm6_l_aim(Mm6Machine *m, Mm6Regs *r);
void mm6_l_aim_at(Mm6Machine *m, Mm6Regs *r);
/* $CC54: Y the first entry of ($08) whose running sum reaches $DF. */
void mm6_l_pick(Mm6Machine *m, Mm6Regs *r);
/* $D9CD (X = $8F) / $D9CF: the probe. */
void mm6_l_probe(Mm6Machine *m, Mm6Regs *r);
/* $EBD1: the start from the bytes before the JSR at `site`. */
void mm6_l_init(Mm6Machine *m, Mm6Regs *r, uint16_t site);
/* $F726: slot Y's box against ($00-$03, box $08) with box $0A: $11 = 3
 * (and the overlaps $EB-$EE) or 0.  X, Y kept; A = X. */
void mm6_l_box(Mm6Machine *m, Mm6Regs *r);
/* far $41 at `site`: slot X a new object of type Y. */
void mm6_l_spawn_far(Mm6Machine *m, Mm6Regs *r, uint16_t site);

/* $31997D (mm6_boss.c): a Robot Master's hits -- MM6_OBJ_YIELD, a delete
 * (dead: his pieces), or MM6_BOSS_KNOCK: a charged shot knocked him back,
 * his code on at $319B24 (mm6_enemy_code, bank $31) (R5). */
#define MM6_BOSS_KNOCK 10
int  mm6_boss_hit(Mm6Machine *m, Mm6Regs *r);

/* $3EDEC9 (mm6_weapons.c): the screen white six times, the game held (the
 * threads 1-2, then 1-3, stopped and on again); X = 0 (R5). */
void mm6_flash(Mm6Machine *m, Mm6Regs *r);
/* $318F74 (mm6_enemies_centaur.c): Centaur Man's time stop held a frame, or
 * let go (R5). */
void mm6_centaur_hold(Mm6Machine *m);

/* The stages' routines (mm6_enemies_<stage>.c). */
extern const Mm6CodeAt mm6_plant_code[];
extern const unsigned mm6_plant_ncode;
extern const Mm6CodeAt mm6_boss_code[];                /* mm6_boss.c */
extern const unsigned mm6_boss_ncode;

/* R5: the other stages' (mm6_enemies_<stage>.c), the weapons'
 * (mm6_weapons.c) and the adaptors' (mm6_adaptors.c) routines, and each
 * stage's screen routines (bank $39) and their yields' resumes. */
#define MM6_STAGE_LIFT(n) \
    extern const Mm6CodeAt mm6_##n##_code[]; \
    extern const unsigned mm6_##n##_ncode; \
    int mm6_##n##_screen(Mm6Machine *m, uint16_t a, Mm6Regs *r, uint16_t *next); \
    int mm6_##n##_resume(Mm6Machine *m, uint8_t x, uint16_t pc, uint16_t *next);
MM6_STAGE_LIFT(blizzard)
MM6_STAGE_LIFT(centaur)
MM6_STAGE_LIFT(flame)
MM6_STAGE_LIFT(yamato)
MM6_STAGE_LIFT(tomahawk)
MM6_STAGE_LIFT(knight)
MM6_STAGE_LIFT(wind)
MM6_STAGE_LIFT(castle)                                 /* (R6: mm6_enemies_castle.c) */
extern const Mm6CodeAt mm6_weapons_code[];
extern const unsigned mm6_weapons_ncode;
extern const Mm6CodeAt mm6_adaptors_code[];
extern const unsigned mm6_adaptors_ncode;

#endif /* MM6_ENEMY_LIB_H */
