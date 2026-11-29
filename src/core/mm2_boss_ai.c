#include "core/mm2_boss_ai.h"

/*
 * All five boss AI dispatchers share the same 6-byte ROM pattern:
 *
 *   DEX              ; convert 1-based state to 0-based index in X
 *   LDA tbl_lo,X    ; load lo byte of target address
 *   STA $08
 *   LDA tbl_hi,X    ; load hi byte
 *   STA $09
 *   JMP ($0008)     ; indirect jump to handler
 *
 * In C each dispatcher receives the 1-based state, a caller-provided table
 * of function pointers (replacing the ROM address tables), and a context
 * pointer forwarded to the selected handler.
 *
 * The ROM tables for each dispatcher are documented in the comments but are
 * not embedded here — the caller supplies its own table matching the boss it
 * is implementing.  ROM target addresses are noted as reference.
 */

/* ── L80C5 ($80C5, bank 0B): 5-state dispatcher ─────────────────────────
 * ROM table L82D9/L82DE (5 entries):
 *   [0] $80D3  [1] $815E  [2] $81FD  [3] $8290  [4] $82CC
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l80c5(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);   /* DEX → 0-based; jmp (table[x]) */
}

/* ── L82E3 ($82E3, bank 0B): 4-state dispatcher ─────────────────────────
 * ROM table L84F3/L84F7 (4 entries):
 *   [0] $80D3  [1] $82F1  [2] $8419  [3] $8480
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l82e3(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L84FB ($84FB, bank 0B): 4-state dispatcher ─────────────────────────
 * ROM table L864E/L8652 (4 entries):
 *   [0] $80D3  [1] $8509  [2] $8583  [3] $85BB
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l84fb(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L8656 ($8656, bank 0B): 4-state dispatcher ─────────────────────────
 * ROM table L8796/L879A (4 entries):
 *   [0] $80D3  [1] $8664  [2] $86EA  [3] $8754
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l8656(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L879E ($879E, bank 0B): 5-state dispatcher ─────────────────────────
 * ROM table L894C/L8951 (5 entries):
 *   [0] $80D3  [1] $87AC  [2] $8899  [3] $88B8  [4] $88C1
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l879e(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L8956 ($8956, bank 0B): 5-state dispatcher ─────────────────────────
 * ROM table L8B16/L8B1B (5 entries):
 *   [0] $80D3  [1] $8964  [2] $89B6  [3] $8A0C  [4] $8AAD
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l8956(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L8B20 ($8B20, bank 0B): 4-state dispatcher ─────────────────────────
 * ROM table L8CBB/L8CBF (4 entries):
 *   [0] $80D3  [1] $8B2E  [2] $8BB5  [3] $8BB5
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l8b20(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L8CC3 ($8CC3, bank 0B): 4-state dispatcher ─────────────────────────
 * ROM table L8E08/L8E0C (4 entries):
 *   [0] $80D3  [1] $8CD1  [2] $8CF6  [3] $8D80
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l8cc3(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L8E10 ($8E10, bank 0B): 7-state dispatcher ─────────────────────────
 * ROM table L9205/L920C (7 entries):
 *   [0] $8E1E  [1] $8F16  [2] $8F8A  [3] $8FFC
 *   [4] $9064  [5] $90E5  [6] $9122
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l8e10(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L9213 ($9213, bank 0B): 3-state dispatcher ─────────────────────────
 * ROM table L9395/L9398 (3 entries):
 *   [0] $9221  [1] $9245  [2] $9357
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l9213(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L939B ($939B, bank 0B): 6-state dispatcher ─────────────────────────
 * ROM table L9662/L9668 (6 entries):
 *   [0] $93A9  [1] $94AD  [2] $951D  [3] $9547  [4] $9537  [5] $954B
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l939b(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L966E ($966E, bank 0B): 2-state dispatcher ─────────────────────────
 * ROM table L96BC/L96BE (2 entries):
 *   [0] $967C  [1] $9357
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l966e(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L96C0 ($96C0, bank 0B): 7-state dispatcher ─────────────────────────
 * ROM table L9B1C/L9B23 (7 entries):
 *   [0] $96CE  [1] $9814  [2] $98A2  [3] $98B0
 *   [4] $9814  [5] $98A2  [6] $997B
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l96c0(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L9B2A ($9B2A, bank 0B): 11-state dispatcher ────────────────────────
 * ROM table L9FBD/L9FC8 (11 entries):
 *   [0] $9B38  [1] $9C6B  [2] $9D0F  [3] $9D65  [4] $9D80
 *   [5] $9DA2  [6] $9E41  [7] $9E8F  [8] $9EF3  [9] $9F57  [10] $9F9A
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_boss_dispatch_l9b2a(uint8_t state_1based,
                              const MM2BossHandler *table,
                              void *ctx)
{
    table[state_1based - 1u](ctx);
}

/* ── L82D5 ($82D5, bank 0E): 9-state object dispatcher ─────────────────
 * ROM table L84DC/L84E5 (9 entries):
 *   [0] $82EC  [1] $82F0  [2] $8327  [3] $832B  [4] $836F
 *   [5] $837D  [6] $838B  [7] $8423  [8] $84A3
 *
 * Pattern:  SEC; LDA $AD; SBC #$76; TAY  → 0-based index from $AD
 *           LDA #$00; STA $AD            → clear $AD (caller handles in C)
 *           LDA lo,Y; STA $08; LDA hi,Y; STA $09; JMP ($0008)
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_dispatch_l82d5(uint8_t z_ad, const MM2BossHandler *table, void *ctx)
{
    table[(uint8_t)(z_ad - 0x76u)](ctx);
}
