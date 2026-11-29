/* mm4_enemies.h -- Mega Man 4's spawner and object routines
 * (docs/MM456_PORT_PLAN.md, P4), transcribed.
 *
 * The spawner (bank $38 $8000) walks the stage's list (its bank at $A000:
 * screen $B100, x $B180, y $B200, id $B280) from both edges as the camera
 * moves ($9E/$9F); an id's type, flags, box, animation, energy and speed
 * are bank $38's tables ($817F-$84E6); ids $C0 up are palette changes.
 *
 * The object routines are found by address, as the engine's dispatch
 * ($3A8003) reads them from $8683/$8753 by type, their bank at $A000 from
 * $85B3: each file of routines answers for its own. */
#ifndef MM4_ENEMIES_H
#define MM4_ENEMIES_H

#include "core/mm4_machine.h"

/* Bank $38 $8000: the spawner, once a frame. */
void mm4_spawner(Mm4Machine *m);

/* Slot x's routine at `addr` ($A000 up: in the bank at $A000, R(0xF6)),
 * the dispatch's carry `c` (its CMP of the bank against $F6).  Faults when
 * it is not lifted. */
void mm4_routine(Mm4Machine *m, uint8_t x, uint16_t addr, int c);

/* The routine tables of each file: 1 if handled. */
int mm4_routine_common(Mm4Machine *m, uint8_t x, uint32_t key, int c);   /* mm4_enemies.c */
int mm4_routine_bright(Mm4Machine *m, uint8_t x, uint32_t key, int c);   /* mm4_enemies_bright.c */
int mm4_routine_boss(Mm4Machine *m, uint8_t x, uint32_t key, int c);     /* mm4_boss.c */
int mm4_routine_toad(Mm4Machine *m, uint8_t x, uint32_t key, int c);     /* mm4_enemies_toad.c */
int mm4_routine_dust(Mm4Machine *m, uint8_t x, uint32_t key, int c);     /* mm4_enemies_dust.c */
int mm4_routine_ring(Mm4Machine *m, uint8_t x, uint32_t key, int c);     /* mm4_enemies_ring.c */
int mm4_routine_pharaoh(Mm4Machine *m, uint8_t x, uint32_t key, int c);  /* mm4_enemies_pharaoh.c */
int mm4_routine_drill(Mm4Machine *m, uint8_t x, uint32_t key, int c);    /* mm4_enemies_drill.c */
int mm4_routine_dive(Mm4Machine *m, uint8_t x, uint32_t key, int c);     /* mm4_enemies_dive.c */
int mm4_routine_skull(Mm4Machine *m, uint8_t x, uint32_t key, int c);    /* mm4_enemies_skull.c */
int mm4_routine_cossack1(Mm4Machine *m, uint8_t x, uint32_t key, int c); /* mm4_enemies_cossack1.c (P6) */
int mm4_routine_cossack2(Mm4Machine *m, uint8_t x, uint32_t key, int c); /* mm4_enemies_cossack2.c */
int mm4_routine_wily1(Mm4Machine *m, uint8_t x, uint32_t key, int c);    /* mm4_enemies_wily1.c */
int mm4_routine_wily2(Mm4Machine *m, uint8_t x, uint32_t key, int c);    /* mm4_enemies_wily2.c */

/* $38B724: a boss's next move: the random number ($E7 + $E4 + $E5, the
 * carry c in) & 7, plus 8 for each of 64/128 px Mega Man is away. */
uint8_t mm4_boss_pick(Mm4Machine *m, uint8_t x, int c);

/* $3BA604: the pop-up turret's shots (type $51), $0E + 1 of them, $0F the
 * shooter (mm4_enemies_drill.c). */
void mm4_turret_shots(Mm4Machine *m, uint8_t x);

/* $3BA436: a shielded enemy's box: hit from behind only (mm4_enemies_dust.c). */
void mm4_shield_hit(Mm4Machine *m, uint8_t x);

/* $3FFC14: $00 / $01: the quotient in $02, the remainder in $03. */
void mm4_divide8(Mm4Machine *m);

/* $3BBC4A: an item placed in the stage, touched: taken (mm4_enemies.c). */
void mm4_item_placed(Mm4Machine *m, uint8_t x);

/* $3EDC00: slot x emptied (its spawn-list place forgotten). */
void mm4_slot_gone(Mm4Machine *m, uint8_t x);

/* (P6, mm4_enemies_wily2.c) $3C8A70: Mega Man's state $0F, through one
 * of stage $0E's teleporters; $3EC697: at the stage's start in the
 * teleporter room, the eight won ($AC = $FF): the ninth teleporter. */
void mm4_teleporter_trip(Mm4Machine *m);
void mm4_wily_ninth(Mm4Machine *m);
/* $3C8C65: state $12, the capsule beaten: Mega Man walks to x $3C. */
void mm4_player_walk_end(Mm4Machine *m);
/* (mm4_boss.c) $3FFD9C: the boss's music, Mega Man held (A: $30, 9 held);
 * $35AE7C: the music off, 16 pieces from slot 23. */
uint8_t mm4_boss_music_hold(Mm4Machine *m, uint8_t x);
void mm4_boss_pieces(Mm4Machine *m, uint8_t x);

/* Mega Man's states $0C (held by Dr. Cossack's machine), $0D (after it)
 * and $10 (walked into stage $0A's boss room), bank $3C
 * (mm4_enemies_cossack2.c): 1 if handled, for mm4_player.c's switch. */
int mm4_player_state_cossack(Mm4Machine *m);

#endif /* MM4_ENEMIES_H */
