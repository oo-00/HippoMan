#ifndef MM2_BOSS_AI_H
#define MM2_BOSS_AI_H

#include <stdint.h>

/*
 * Boss AI dispatcher type.  Each dispatcher takes the current boss state
 * index (1-based, as stored by the ROM in $B3 or equivalent) and a
 * function-pointer table.  It does DEX (converts to 0-based), looks up the
 * handler, and calls it.  The void* ctx is forwarded to every handler.
 */
typedef void (*MM2BossHandler)(void *ctx);

/* L80C5 ($80C5, bank 0B): Boss dispatcher — 5-state table at L82D9/L82DE */
void mm2_boss_dispatch_l80c5(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L82E3 ($82E3, bank 0B): Boss dispatcher — 4-state table at L84F3/L84F7 */
void mm2_boss_dispatch_l82e3(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L84FB ($84FB, bank 0B): Boss dispatcher — 4-state table at L864E/L8652 */
void mm2_boss_dispatch_l84fb(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L8656 ($8656, bank 0B): Boss dispatcher — 4-state table at L8796/L879A */
void mm2_boss_dispatch_l8656(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L879E ($879E, bank 0B): Boss dispatcher — 5-state table at L894C/L8951 */
void mm2_boss_dispatch_l879e(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L8956 ($8956, bank 0B): Boss dispatcher — 5-state table at L8B16/L8B1B */
void mm2_boss_dispatch_l8956(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L8B20 ($8B20, bank 0B): Boss dispatcher — 4-state table at L8CBB/L8CBF */
void mm2_boss_dispatch_l8b20(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L8CC3 ($8CC3, bank 0B): Boss dispatcher — 4-state table at L8E08/L8E0C */
void mm2_boss_dispatch_l8cc3(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L8E10 ($8E10, bank 0B): Boss dispatcher — 7-state table at L9205/L920C */
void mm2_boss_dispatch_l8e10(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L9213 ($9213, bank 0B): Boss dispatcher — 3-state table at L9395/L9398 */
void mm2_boss_dispatch_l9213(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L939B ($939B, bank 0B): Boss dispatcher — 6-state table at L9662/L9668 */
void mm2_boss_dispatch_l939b(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L966E ($966E, bank 0B): Boss dispatcher — 2-state table at L96BC/L96BE */
void mm2_boss_dispatch_l966e(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L96C0 ($96C0, bank 0B): Boss dispatcher — 7-state table at L9B1C/L9B23 */
void mm2_boss_dispatch_l96c0(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L9B2A ($9B2A, bank 0B): Boss dispatcher — 11-state table at L9FBD/L9FC8 */
void mm2_boss_dispatch_l9b2a(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx);

/* L82D5 ($82D5, bank 0E): Object state dispatcher — 9-state table at L84DC/L84E5
 * ROM: SEC; LDA $AD; SBC #$76; TAY; STA $AD=#00; LDA tbl_lo,Y; STA $08; LDA tbl_hi,Y; STA $09; JMP ($0008)
 * z_ad: current value of $AD (must be in range [$76, $7E]) */
void mm2_dispatch_l82d5(uint8_t z_ad, const MM2BossHandler *table, void *ctx);

#endif  /* MM2_BOSS_AI_H */
