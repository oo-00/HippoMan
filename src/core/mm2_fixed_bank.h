#ifndef MM2_FIXED_BANK_H
#define MM2_FIXED_BANK_H

struct MM2AssetPack;

/* Bind the fixed bank's ROM tables (CHR upload banks/pages, the LD2ED table)
 * to the player's assets.  Unbound they read as zeros, so call this before the
 * CHR upload paths run. */
void mm2_fixed_bank_bind_assets(const struct MM2AssetPack *pack);

#include <stddef.h>
#include <stdint.h>

#include "core/mm2_banking.h"
#include "core/mm2_ending.h"
#include "core/mm2_frame_loop.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_stage_init.h"

/*
 * Fixed-bank ($C000-$FFFF) wrapper routines.
 *
 * The fixed bank always maps to CPU $C000-$FFFF (bank 15 / PRG bank 0x0F).
 * These routines call Home_Bankswitch to switch in a swappable bank, invoke
 * a function there, and switch back.  In the C model, bank switching is a
 * real call to mm2_bankswitch() that updates zcurrent_bankswitch; the inner
 * functions are called directly as C functions.
 */

/* ─────────────────────────────────────────────────────────────────────────
 * LD631 ($D631, fixed bank): Bankswitch back to bank 0D.
 *   ROM: lda #$0D / jsr Home_Bankswitch / rts
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld631(MM2BankingState *bank, const MM2BankingIO *io);

/* ─────────────────────────────────────────────────────────────────────────
 * LD637 ($D637, fixed bank): Switch to bank09, run L8603 (ending seq ticker),
 * switch back to bank0D.
 *   ROM: lda #$09 / jsr Home_Bankswitch / jsr L8603 / jmp LD631
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld637(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending, uint8_t frame_counter);

/* ─────────────────────────────────────────────────────────────────────────
 * LD642 ($D642, fixed bank): Switch to bank09, run L8606 (set scroll regs),
 * switch back to bank0D.
 *   ROM: lda #$09 / jsr Home_Bankswitch / jsr L8606 / jmp LD631
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld642(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending);

/* ─────────────────────────────────────────────────────────────────────────
 * LD64D ($D64D, fixed bank): Switch to bank09, run L8609 (scroll tick),
 * switch back to bank0D.
 *   ROM: lda #$09 / jsr Home_Bankswitch / jsr L8609 / jmp LD631
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld64d(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending, const uint8_t *chr_src);

/* ─────────────────────────────────────────────────────────────────────────
 * LD627 ($D627, fixed bank): Store sprite index ($01 ← Y), switch to bank09,
 * call L8600 (load OAM sprite set), switch back to bank0D.
 *   ROM: sty $01 / lda #$09 / jsr Bankswitch / jsr L8600 / lda #$0D / jsr Bankswitch / rts
 *
 * sprite_idx: sprite set index (was in Y on ROM entry)
 * oam_0200:   pointer to the 256-byte OAM shadow buffer at $0200
 * ─────────────────────────────────────────────────────────────────────────*/
uint8_t mm2_ld627(MM2BankingState *bank, const MM2BankingIO *io,
               uint8_t sprite_idx, uint8_t *oam_0200);

/* ─────────────────────────────────────────────────────────────────────────
 * LD624 ($D624, fixed bank): Load sprite index from $0400, fall into LD627.
 *   ROM: ldy $0400 / [fall to LD627]
 *
 * z_0400: value of RAM[$0400] (sprite set index loaded into Y by ROM)
 * ─────────────────────────────────────────────────────────────────────────*/
uint8_t mm2_ld624(MM2BankingState *bank, const MM2BankingIO *io,
               uint8_t z_0400, uint8_t *oam_0200);
/* ─────────────────────────────────────────────────────────────────────────
 * LD2ED ($D2ED, fixed bank): Copy 3 bytes from ROM table $D302 into $0366[1..3].
 *
 * ROM: LDA $A9; ASL A; ASL A; TAX; INX; LDY #$01
 *      loop: LDA $D302,X; STA $0366,Y; INY; INX; CPY #$04; BNE loop; RTS
 *
 * Computes X = (z_a9 << 2) + 1 and copies D302[X..X+2] → z_0366[1..3].
 * z_a9 must be in range [0, 11].
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld2ed(uint8_t z_a9, uint8_t *z_0366);

/* ─────────────────────────────────────────────────────────────────────────
 * LC644 ($C644, fixed bank): CHR-RAM bulk uploader.
 *
 * Fills chr_out[8192] with tile bitmap data read from PRG ROM banks.
 * mode (A on ROM entry) selects which tile set to load:
 *   0 → title screen tiles (banks 5 @ $9000, 8 @ $8800)
 *   1 → stage CHR set 1    (banks 6 @ $9000, 9 @ $9000)
 *   2 → stage CHR set 2    (banks 6 @ $9000, 0 @ $9800, 9 @ $A000)
 *   3..6 → boss/other sets (see ROM tables $C689-$C70B)
 *
 * ROM tables at $C689/$C690/$C697/$C6BE/$C6E5 encode the set of 256-byte
 * pages to copy.  All pages are written sequentially starting at PPU $0000
 * (CHR RAM offset 0).
 *
 * After upload the ROM switches back to bank $0D.  In the C model there is
 * no actual bank switch; we call read_byte() for each source byte directly.
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_chr_upload_lc644(
    uint8_t mode,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len
);

/* ─────────────────────────────────────────────────────────────────────────
 * LC628 ($C628, fixed bank): Bank-switched VRAM bulk write (1024 bytes).
 *
 * Switches to PRG bank `bank`, reads 4 × 256 bytes from CPU address
 * (src_hi << 8) .. (src_hi << 8) + 0x3FF, and writes each byte to $2007
 * (PPU data register), then switches back to bank $0D.
 *
 * Caller is responsible for having set the PPU address ($2006 × 2) before
 * calling; the 1024 written bytes auto-increment the PPU VRAM pointer.
 *
 * ROM entry: caller loads A = bank, $09 = src_hi, then JSR $C628.
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_vram_write_lc628(
    uint8_t bank,
    uint8_t src_hi,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    MM2PpuDataWriteFn ppu_data_write,
    void *ppu_user
);

/* ─────────────────────────────────────────────────────────────────────────
 * LC45D ($C45D, fixed bank): Full VRAM initialisation (CHR + patterns +
 * palette).
 *
 * ROM entry: $2A ZP holds the zone/stage index (bits 0-2 select the PRG
 * bank; bit 3 selects descriptor table $BC00 vs $BD00).
 *
 * Behaviour:
 *   1. Switches to bank ($2A & 7).
 *   2. Reads the CHR segment descriptor table at $BC00 or $BD00:
 *        byte 0      : segment count N
 *        bytes 1..N*3: N × (src_hi, page_count, bank) triplets
 *   3. Writes all CHR pages sequentially to chr_out starting at offset 0
 *      (PPU CHR RAM $0000).  Up to chr_out_len bytes are written.
 *   4. Reads 98 bytes (Y = 97..0) from $BE00 (or $BF00) into out_0354[],
 *      which covers RAM $0354-$03B5 (scroll temporaries, obj_pattern_*).
 *   5. Calls mm2_nmi_palette_upload_ld0f5(nmi, io) to upload the palette.
 *   6. Switches to bank $0E and returns.
 *
 * out_0354 must be at least 98 bytes.  chr_out must be at least 8192 bytes.
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_vram_init_lc45d(
    uint8_t z2a,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len,
    uint8_t *out_0354,
    size_t out_0354_len,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *io
);

/* LC45D with the zone's data bank given explicitly (mm2_zone_data_bank), so a
 * port-converted stage can stand in for the zone.  z2a still picks the robot
 * ($BC00/$BE00) or Wily ($BD00/$BF00) tables.  mm2_vram_init_lc45d is this
 * with zone_bank = z2a & 7, the ROM's bankswitch. */
void mm2_vram_init_lc45d_bank(
    uint8_t z2a,
    uint8_t zone_bank,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len,
    uint8_t *out_0354,
    size_t out_0354_len,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *io
);

/* ── Batch 17: fixed-bank trampolines (LC071, LC565, LF2D1) ─────────────── */

/* Callback type: a swappable-bank entry function with no state parameters.
 * Used for the blocked callees of LC071, LC565, and LF2D1 which switch to a
 * banked ROM window and call a single function there before returning. */
typedef void (*MM2BankCallFn)(void *user);

/* LC071 ($C071, fixed bank): switch to bank $0D, call L8006 (bank 0D), switch
 * back to bank $0E.
 *   ROM: lda #$0D / jsr Home_Bankswitch / jsr L8006 / lda #$0E / jsr HBS / rts
 * bank0d_l8006: callback for bank-0D entry at $8006 (jmp L9678 — BLOCKED by
 * self-modifying code); pass NULL to no-op the inner call. */
void mm2_bankswitch_lc071(MM2BankingState *bank, const MM2BankingIO *io,
                           MM2BankCallFn bank0d_l8006, void *cb_user);

/* LC565 ($C565, fixed bank): switch to bank $0D, call L8000 (bank 0D), switch
 * back to bank $0E.
 *   ROM: lda #$0D / jsr Home_Bankswitch / jsr L8000 / lda #$0E / jsr HBS / rts
 * bank0d_l8000: callback for bank-0D entry at $8000 (jmp L8015 — BLOCKED by
 * ZP $FD usage); pass NULL to no-op the inner call. */
void mm2_bankswitch_lc565(MM2BankingState *bank, const MM2BankingIO *io,
                           MM2BankCallFn bank0d_l8000, void *cb_user);

/* LD08D ($D08D, fixed bank): NMI audio processing handler.
 * Called from the NMI handler to process audio and the track queue.
 *
 * If zbankswitch_status is non-zero, increments zdelay_track_queue and returns
 * early (unless the delay counter wraps to zero, in which case audio runs).
 * Normal path: calls nmi_audio_processing callback (bank-0C $8000), drains the
 * track queue via nmi_audio_track_queue callbacks, then restores the bank.
 * Epilogue (always): updates z4a PRNG = (obj_x_lo_0480[0] XOR z4a + znmi_frame) >> 1. */
void mm2_nmi_audio_ld08d(MM2BankingState *bank, const MM2BankingIO *bank_io,
                          MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LD08D ($D08D, fixed bank): NMI audio processing handler.
 * Called from the NMI handler to process audio and the track queue.
 *
 * If zbankswitch_status ($68) is non-zero, increments zdelay_track_queue ($67)
 * and returns early (unless the delay counter wraps to zero, in which case
 * audio runs normally).  Normal path: calls nmi_audio_processing callback
 * (bank-0C $8000), drains the track queue via nmi_audio_track_queue callbacks,
 * then restores the bank via mm2_bankswitch.  Epilogue (always): updates the
 * z4a PRNG as: z4a = (obj_x_lo_0480[0] XOR z4a + znmi_frame) >> 1. */
void mm2_nmi_audio_ld08d(MM2BankingState *bank, const MM2BankingIO *bank_io,
                          MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LF2D1 ($F2D1, fixed bank): soft-reset entry point.
 *   ROM: lda #$10 / sta $2000   (disable NMI — no-op in C model)
 *        lda #$06 / sta $2001   (enable BG rendering — no-op)
 *        lda #$0E / jsr Home_Bankswitch
 *        jmp L8000               (tail-call bank-0E init — BLOCKED by LC4CD)
 * bank0e_l8000: callback for bank-0E L8000; pass NULL to skip the tail call. */
void mm2_softReset_lf2d1(MM2BankingState *bank, const MM2BankingIO *io,
                          MM2BankCallFn bank0e_l8000, void *cb_user);

/* LC80C ($C80C, fixed bank): boss-spawn + game-frame loop.
 *   ROM: lda #$0B / jsr $C000   — bankswitch to bank 0B
 *        jsr $8000              — bank-0B L8000 = JMP $A451 (mm2_boss_spawn_la451)
 *        lda #$0E / jsr $C000   — bankswitch back to bank 0E
 *        [LC819 body]           — frame loop identical to mm2_game_frame_loop_lc819
 *                                 (clear $23/$27, stage-load, objects, sprites,
 *                                  pacing, PPU → repeat until nmi->zb1_stage >= 2)
 * Called from bank-0E $83D3 (boss encounter entry, after zb3 init). */
void mm2_boss_loop_lc80c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs);

#endif /* MM2_FIXED_BANK_H */
