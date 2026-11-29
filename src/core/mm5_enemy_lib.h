/* mm5_enemy_lib.h -- what the enemies' routines of every stage share
 * (docs/MM456_PORT_PLAN.md, Q5): the address macros and the fixed bank's
 * small helpers, as mm3_enemy_lib.h is MM3's.  Each stage's routines are
 * in mm5_<stage>.c, dispatched by handler from mm5_enemies.c. */
#ifndef MM5_ENEMY_LIB_H
#define MM5_ENEMY_LIB_H

#include "core/mm5_enemies.h"
#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_stage.h"

#include <stddef.h>

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))
#define HIT(x)    R(0x0408u + (x))     /* entity_flags: bit 7 hurts him, 6 shots count, the box */

/* A routine by (bank, handler) in a stage file's table. */
typedef void (*Mm5Routine)(Mm5Machine *m, uint8_t x);
typedef struct { uint8_t bank; uint16_t addr; Mm5Routine fn; } Mm5RoutineAt;

static inline int mm5_routine_find(const Mm5RoutineAt *t, unsigned n, Mm5Machine *m, uint8_t x,
                                   uint8_t bank, uint16_t h)
{
    unsigned i;
    for (i = 0u; i < n; ++i) {
        if (t[i].bank == bank && t[i].addr == h) {
            if (t[i].fn != NULL) { t[i].fn(m, x); }   /* (NULL: an RTS) */
            return 0;
        }
    }
    return -1;
}

/* The handler's two bytes ($0588/$05A0). */
static inline void mm5_handler(Mm5Machine *m, uint8_t x, uint16_t h)
{
    R(0x0588u + x) = (uint8_t)h;
    O(MM5_O_HANDLER, x) = (uint8_t)(h >> 8);
}

/* $FF16F: a free slot of 8-23 in Y ($18 when none: the carry set). */
static inline uint8_t mm5_free_y(Mm5Machine *m)
{
    uint8_t y;
    for (y = 8u; y != 0x18u; ++y) {
        if (O(MM5_O_TYPE, y) == 0u) { break; }
    }
    m->carry = y == 0x18u;
    return y;
}

/* $FF2F3: slot Y (a shot that hit) emptied, unless type $C5 or $79. */
static inline void mm5_shot_delete(Mm5Machine *m, uint8_t y)
{
    if (O(MM5_O_TYPE, y) == 0xC5u || O(MM5_O_TYPE, y) == 0x79u) { return; }
    mm5_slot_delete(m, y);
}

/* $FEA34: slot Y's speed up, $FF.C0. */
static inline void mm5_hop_y(Mm5Machine *m, uint8_t y)
{
    O(MM5_O_YSFRAC, y) = 0xC0u;
    O(MM5_O_YSPEED, y) = 0xFFu;
}

/* $1C854D / $1C8550 (catapult_aim_func): slot x's arc by variant y ($857E
 * Y speed, $8582 X speed by the distance a: $80, $50, $20). */
void mm5_catapult(Mm5Machine *m, uint8_t x, uint8_t y, uint8_t a);
/* $1C8592: slot x's jump by row y ($85B7 Y speed, $85BF the frames): X
 * speed = the distance in $01 / the frames ($FF22D). */
void mm5_jump_at(Mm5Machine *m, uint8_t x, uint8_t y);
/* $FF22D: ($01:$00) / ($03:$02) -> $04 (low) / $05; X kept in $09; the
 * carry its last compare's (all zero: m->carry as it was). */
void mm5_divide16(Mm5Machine *m, uint8_t x);
/* $FED5B: slot x's heading ($04B0, 0-15) a step towards Mega Man; its
 * direction from $ED4B; returns the heading (its Y). */
uint8_t mm5_home_turn(Mm5Machine *m, uint8_t x);
uint8_t mm5_home_turn_to(Mm5Machine *m, uint8_t x, uint8_t y);   /* $FED5D: towards slot y */
/* $1C84FC: slot x moved by its speeds (X and Y), $0528 kept. */
void mm5_move_keep(Mm5Machine *m, uint8_t x);

/* The stages' routine sets (0, or -1 when not theirs). */
int mm5_stone_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_napalm_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_gyro_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_star_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_charge_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_wave_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_gravity_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_weapons_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_dark_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
int mm5_wily_routine(Mm5Machine *m, uint8_t x, uint8_t bank, uint16_t h);
/* mm5_dark.c: the bosses' start ($1C84A6) and bar ($1C8477): 0 (the carry clear) when done. */
int mm5_boss_start(Mm5Machine *m, uint8_t x);
int mm5_boss_bar(Mm5Machine *m, uint8_t x);

#endif /* MM5_ENEMY_LIB_H */
