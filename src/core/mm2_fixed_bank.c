#include <stdio.h>
#include <stdlib.h>
#include "core/mm2_fixed_bank.h"
#include "core/mm2_asset_pack.h"
#include "core/mm2_engine_tables.h"

/* Table aliases and fixed_bank_bind_tables(), generated from
 * tools/engine_tables.json by tools/gen_engine_tables.py. */
#include "mm2_engine_tables_fixed_bank.inc"

/* The fixed bank has no state struct of its own, so binding is an explicit
 * call the host makes once, alongside the other bind entry points. */
void mm2_fixed_bank_bind_assets(const struct MM2AssetPack *pack)
{
    fixed_bank_bind_tables(pack);
}
#include "core/mm2_banking.h"
#include "core/mm2_ending.h"
#include "core/mm2_frame_loop.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_stage_init.h"

#include <stddef.h>

/*
 * Fixed-bank ($C000-$FFFF) bankswitch wrapper routines for the ending
 * subsystem (bank09 calls).
 *
 * ROM pattern for each:
 *   lda #bank / jsr Home_Bankswitch   — switch to target bank
 *   jsr Lxxxx                          — call bank09 function
 *   [jmp LD631]                        — switch back to bank0D, rts
 *
 * In the C model, mm2_bankswitch() updates zcurrent_bankswitch and
 * triggers the MMC1 serial write.  The inner bank09 functions are called
 * as direct C calls (no real bank switch needed at runtime).
 */

/* LD631 ($D631): lda #$0D / jsr Home_Bankswitch / rts */
void mm2_ld631(MM2BankingState *bank, const MM2BankingIO *io)
{
    mm2_bankswitch(bank, io, 0x0Du);
}

/* LD637 ($D637): lda #$09 / jsr Bankswitch / jsr L8603 / jmp LD631 */
void mm2_ld637(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending, uint8_t frame_counter)
{
    mm2_bankswitch(bank, io, 0x09u);
    mm2_ending_entry_l8603(ending, frame_counter);
    mm2_ld631(bank, io);
}

/* LD642 ($D642): lda #$09 / jsr Bankswitch / jsr L8606 / jmp LD631 */
void mm2_ld642(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending)
{
    mm2_bankswitch(bank, io, 0x09u);
    mm2_ending_entry_l8606(ending);
    mm2_ld631(bank, io);
}

/* LD64D ($D64D): lda #$09 / jsr Bankswitch / jsr L8609 / jmp LD631 */
void mm2_ld64d(MM2BankingState *bank, const MM2BankingIO *io,
               MM2EndingState *ending, const uint8_t *chr_src)
{
    mm2_bankswitch(bank, io, 0x09u);
    mm2_ending_entry_l8609(ending, chr_src);
    mm2_ld631(bank, io);
}

/* LD627 ($D627): sty $01 / lda #$09 / jsr Bankswitch / jsr L8600 /
 *                lda #$0D / jsr Bankswitch / rts
 *
 * The ROM stores Y into $01 (sprite_idx) before calling L8600.  L8600 reads
 * $01 internally; in the C model this becomes an explicit parameter.
 *
 * Returns L8600's byte count.  The count leaves L8600 in ZERO PAGE $00
 * (`stx $00`), not in A, so the trailing `lda #$0D` does not destroy it --
 * and LB8F9's bird loop reads it back (`ldy $00`) as the OAM offset to append
 * at.  Discarding it made that loop start at 0 and overwrite the walking
 * Mega Man metasprite this call had just written. */
uint8_t mm2_ld627(MM2BankingState *bank, const MM2BankingIO *io,
                  uint8_t sprite_idx, uint8_t *oam_0200)
{
    uint8_t count;
    mm2_bankswitch(bank, io, 0x09u);
    count = mm2_ending_entry_l8600(sprite_idx, oam_0200);
    mm2_ld631(bank, io);
    return count;
}

/* LD624 ($D624): ldy $0400 / [fall into LD627]
 *
 * Loads the sprite index from RAM[$0400] into Y, then falls through to LD627.
 * z_0400 = value of RAM[$0400] at time of call. */
uint8_t mm2_ld624(MM2BankingState *bank, const MM2BankingIO *io,
                  uint8_t z_0400, uint8_t *oam_0200)
{
    return mm2_ld627(bank, io, z_0400, oam_0200);
}

/* ─────────────────────────────────────────────────────────────────────────
 * LD2ED ($D2ED, fixed bank): Copy 3 bytes from ROM table $D302 into $0366[1..3]
 *
 * ROM pattern (9 instructions):
 *   LDA $A9 / ASL A / ASL A / TAX / INX
 *   LDY #$01
 *   [loop: LDA $D302,X / STA $0366,Y / INY / INX / CPY #$04 / BNE loop]
 *   RTS
 *
 * Table $D302 (12 entries × 4 bytes each = 48 bytes):
 *   Entry n starts at offset n*4.  The function reads bytes at offsets n*4+1,
 *   n*4+2, n*4+3 (skipping byte 0 of each group via the initial INX).
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ld2ed(uint8_t z_a9, uint8_t *z_0366)
{
    /* X = $A9 * 4 + 1 (two ASL + INX) */
    uint8_t x = (uint8_t)((z_a9 << 2u) + 1u);
    /* Loop y=1..3: $0366[y] = $D302[x++] */
    z_0366[1] = k_ld2ed_d302[x];
    z_0366[2] = k_ld2ed_d302[(uint8_t)(x + 1u)];
    z_0366[3] = k_ld2ed_d302[(uint8_t)(x + 2u)];
}

/* =========================================================================
 * LC644 ($C644, fixed bank) — CHR-RAM bulk uploader
 *
 * ROM tables ($C689-$C70B):
 *   k_lc644_seg_count[mode] = number of segments to copy
 *   k_lc644_seg_start[mode] = first segment index in the flat tables below
 *   k_lc644_bank[seg]       = PRG bank number to read from
 *   k_lc644_src_hi[seg]     = CPU address hi byte ($09 on ROM entry)
 *   k_lc644_pages[seg]      = number of 256-byte pages in this segment
 *
 * All pages are written sequentially to PPU CHR RAM starting at $0000.
 * After the loop the ROM restores bank $0D; in the C model we simply return.
 * =========================================================================*/
static const uint8_t k_lc644_seg_count[7] = {2, 2, 3, 6, 14, 4, 8};
static const uint8_t k_lc644_seg_start[7] = {0, 2, 4, 7, 13, 27, 31};

/* ROM $C697 -- bank number for each segment (39 entries) */
/* ROM $C6BE -- source CPU-address hi byte for each segment (39 entries) */
/* ROM $C6E5 -- number of 256-byte pages per segment (39 entries) */
void mm2_chr_upload_lc644(
    uint8_t mode,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len
) {
    size_t chr_pos = 0u;
    unsigned int s;
    unsigned int p;
    unsigned int i;
    uint8_t seg;
    uint8_t seg_end;

    if (read_byte == NULL || chr_out == NULL || chr_out_len < 8192u || mode >= 7u) {
        return;
    }

    seg     = k_lc644_seg_start[mode];
    seg_end = (uint8_t)(seg + k_lc644_seg_count[mode]);

    for (s = seg; s < (unsigned int)seg_end; ++s) {
        uint8_t  bank_id   = k_lc644_bank[s];
        uint8_t  base_hi   = k_lc644_src_hi[s];
        uint8_t  num_pages = k_lc644_pages[s];

        for (p = 0u; p < (unsigned int)num_pages; ++p) {
            uint16_t page_base = (uint16_t)(((uint16_t)base_hi + (uint16_t)p) << 8);
            for (i = 0u; i < 256u; ++i) {
                if (chr_pos < chr_out_len) {
                    chr_out[chr_pos++] = read_byte(bank_id,
                                                   (uint16_t)(page_base + (uint16_t)i),
                                                   read_user);
                }
            }
        }
    }
}

/* =========================================================================
 * LC628 ($C628, fixed bank) -- Bank-switched VRAM bulk write (1024 bytes)
 *
 * ROM entry: A = bank, $09 = src_hi.
 *   JSR Home_Bankswitch     -- switch to bank
 *   STA $08, #$00           -- src lo = $00
 *   LDX #$04                -- 4 pages of 256 bytes
 *   inner loop: LDA ($08),Y -> STA $2007 (256 times, INC $09 between pages)
 *   LDA #$0D; JSR Home_Bankswitch  -- restore bank $0D
 *   RTS
 * =========================================================================*/
void mm2_vram_write_lc628(
    uint8_t bank,
    uint8_t src_hi,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    MM2PpuDataWriteFn ppu_data_write,
    void *ppu_user
) {
    unsigned int p;
    unsigned int i;

    if (read_byte == NULL || ppu_data_write == NULL) {
        return;
    }

    for (p = 0u; p < 4u; ++p) {
        uint16_t base = (uint16_t)(((uint16_t)src_hi + (uint16_t)p) << 8);
        for (i = 0u; i < 256u; ++i) {
            ppu_data_write(ppu_user,
                           read_byte(bank, (uint16_t)(base + (uint16_t)i), read_user));
        }
    }
}

/* =========================================================================
 * LC45D ($C45D, fixed bank) -- Full VRAM init: CHR + OAM patterns + palette
 *
 * Descriptor table layout at $BC00 (or $BD00 when $2A bit 3 is set):
 *   byte 0      : N = segment count
 *   bytes 1..N*3: N x { src_hi, page_count, bank_select }
 *   offset +$200: 98-byte OAM pattern config ($BE00..$BE61)
 *                 copied to out_0354[0..97] (covers $0354-$03B5)
 * =========================================================================*/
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
) {
    mm2_vram_init_lc45d_bank(z2a, (uint8_t)(z2a & 0x07u), read_byte, read_user, chr_out, chr_out_len, out_0354, out_0354_len, nmi, io);
}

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
) {
    uint8_t  bank_curr;
    uint16_t tbl_base;
    uint8_t  seg_count;
    uint8_t  desc_off;
    size_t   chr_pos;
    int      stream_ppu;
    unsigned int s;
    unsigned int p;
    unsigned int i;
    unsigned int y;

    if (read_byte == NULL) {
        return;
    }

    bank_curr = zone_bank;
    tbl_base  = (z2a & 0x08u) ? 0xBD00u : 0xBC00u;

    seg_count = read_byte(bank_curr, tbl_base, read_user);
    chr_pos   = 0u;
    desc_off  = 1u;

    /* ROM LC45D writes CHR straight to PPU $0000 via $2007 (`lda #$00 /
     * sta $2006 / sta $2006` then a `sta $2007` stream).  The C model's
     * chr_out buffer is a test/analysis capture only.  When no capture buffer
     * is requested (chr_out == NULL) but a host PPU write path is wired via
     * io, stream the CHR to PPU $0000 exactly like the ROM — this is what
     * uploads the stage's tile graphics to the host on stage entry. */
    stream_ppu = (chr_out == NULL && io != NULL &&
                  io->ppu_addr_write != NULL && io->ppu_data_write != NULL);
    if (stream_ppu) {
        io->ppu_addr_write(io->user, 0x00u);  /* $2006 hi → $00 */
        io->ppu_addr_write(io->user, 0x00u);  /* $2006 lo → $00 (PPU addr $0000) */
    }

    for (s = 0u; s < (unsigned int)seg_count; ++s) {
        uint8_t src_hi    = read_byte(bank_curr, (uint16_t)(tbl_base + desc_off),       read_user);
        uint8_t num_pages = read_byte(bank_curr, (uint16_t)(tbl_base + desc_off + 1u),  read_user);
        uint8_t seg_bank  = read_byte(bank_curr, (uint16_t)(tbl_base + desc_off + 2u),  read_user);
        desc_off = (uint8_t)(desc_off + 3u);

        for (p = 0u; p < (unsigned int)num_pages; ++p) {
            uint16_t page_base = (uint16_t)(((uint16_t)src_hi + (uint16_t)p) << 8);
            for (i = 0u; i < 256u; ++i) {
                if (chr_out != NULL) {
                    if (chr_pos < chr_out_len) {
                        chr_out[chr_pos] = read_byte(seg_bank,
                                                     (uint16_t)(page_base + (uint16_t)i),
                                                     read_user);
                    }
                } else if (stream_ppu) {
                    io->ppu_data_write(io->user,
                                       read_byte(seg_bank,
                                                 (uint16_t)(page_base + (uint16_t)i),
                                                 read_user));
                }
                chr_pos++;
            }
        }
    }

    /* Palette config block at tbl_base + $200.  ROM init_stage (LC45D) does
     * `INC z0B` ×2 (pointer += $200) then copies 98 bytes to $0354
     * (ano_of_palette).  This is the stage PALETTE data — NOT an "OAM pattern
     * config": $0354 = animation frame count, $0355 = animation speed,
     * $0356-$0375 = the live 32-byte background+sprite palette,
     * $0376-$03B5 = the 64-byte palette-animation set.  The ROM always lands
     * this in $0354-$03B5 (the live palette RAM); the optional out_0354 buffer
     * is only a test/analysis capture of the same bytes. */
    {
        uint16_t cfg_base = (uint16_t)(tbl_base + 0x200u);
        uint8_t  cfg[98];
        for (y = 0u; y <= 97u; ++y) {
            cfg[y] = read_byte(bank_curr, (uint16_t)(cfg_base + (uint16_t)y), read_user);
        }
        if (out_0354 != NULL && out_0354_len >= 98u) {
            for (y = 0u; y <= 97u; ++y) { out_0354[y] = cfg[y]; }
        }
        /* Distribute into the live NMI palette RAM so LD0F5 uploads the real
         * stage palette.  Previously this copy was gated on out_0354 != NULL,
         * but mm2_stage_init_l80ab passes out_0354 = NULL → the palette was
         * never loaded → LD0F5 uploaded an all-zero palette → the stage/intro
         * rendered with a black ($00 = universal-background) palette. */
        if (nmi != NULL) {
            nmi->pal_frame_count_0354 = cfg[0];
            nmi->pal_step_speed_0355  = cfg[1];
            for (y = 0u; y < 32u; ++y) {
                nmi->pal_out_0356[y]       = cfg[2u + y];
                nmi->nmi_palette_stream[y] = cfg[2u + y];
            }
            for (y = 0u; y < 64u; ++y) {
                nmi->pal_table_0376[y] = cfg[34u + y];
            }
        }
    }

    /* palette upload (LD0F5) */
    if (nmi != NULL && io != NULL) {
        mm2_nmi_palette_upload_ld0f5(nmi, io);
    }
}

/* =========================================================================
 * Batch 17: fixed-bank trampolines
 * =========================================================================*/

/* LC071 ($C071): lda #$0D / jsr HBS / jsr L8006 / lda #$0E / jsr HBS / rts */
void mm2_bankswitch_lc071(MM2BankingState *bank, const MM2BankingIO *io,
                           MM2BankCallFn bank0d_l8006, void *cb_user)
{
    mm2_bankswitch(bank, io, 0x0Du);
    if (bank0d_l8006 != NULL) {
        bank0d_l8006(cb_user);
    }
    mm2_bankswitch(bank, io, 0x0Eu);
}

/* LC565 ($C565): lda #$0D / jsr HBS / jsr L8000 / lda #$0E / jsr HBS / rts */
void mm2_bankswitch_lc565(MM2BankingState *bank, const MM2BankingIO *io,
                           MM2BankCallFn bank0d_l8000, void *cb_user)
{
    mm2_bankswitch(bank, io, 0x0Du);
    if (bank0d_l8000 != NULL) {
        bank0d_l8000(cb_user);
    }
    mm2_bankswitch(bank, io, 0x0Eu);
}

/* LD08D ($D08D, fixed bank): NMI audio processing handler.
 * ROM:
 *   $D08D: lda $68; beq $D095         — if zbankswitch_status!=0: delay path
 *   $D091: inc $67; bne $D0C6         — inc delay; if nonzero goto epilogue
 *   $D095: <MMC1 bankswitch seq $FFF0> — switch to bank 0C
 *   $D0AA: jsr $8000                  — call bank-0C audio handler
 *   $D0AD: ldx $66; beq $D0C1         — if queue empty, skip
 *   $D0B1: lda $057F,x; cmp #$FD      — load track; FD is special
 *   $D0B8: ldy #$A0                   — Y param for FD tracks (in bank-0C)
 *   $D0BA: jsr $8003                  — call bank-0C track queue handler
 *   $D0BD: dec $66; bne $D0AD         — next track
 *   $D0C1: lda $29; jsr $C000         — restore bank (Home_Bankswitch)
 *   $D0C6: lda $0480; eor $4A; adc $1C; lsr; sta $4A — PRNG update (epilogue)
 */
void mm2_nmi_audio_ld08d(MM2BankingState *bank, const MM2BankingIO *bank_io,
                          MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (bank == NULL || frame == NULL || nmi == NULL) {
        return;
    }

    /* $D08D: lda $68; beq $D095: delay path when bankswitch in progress */
    if (bank->zbankswitch_status != 0u) {
        bank->zdelay_track_queue++;
        /* bne $D0C6: if still non-zero after inc, skip audio and go to epilogue */
        if (bank->zdelay_track_queue != 0u) {
            goto epilogue;
        }
    }

    /* $D095-$D0A9: MMC1 bankswitch to bank 0C + call audio handler at $8000 */
    if (bank_io != NULL && bank_io->nmi_audio_processing != NULL) {
        bank_io->nmi_audio_processing(bank_io->user);
    }

    /* $D0AD-$D0BF: drain the track queue (LIFO: highest index first) */
    while (bank->ztrack_queue_pointer != 0u) {
        uint8_t x = bank->ztrack_queue_pointer;
        uint8_t track_id = bank->track_queue[x - 1u];
        /* FD track: Y=$A0 is a parameter used internally by bank-0C handler;
         * our callback doesn't model Y, so we just forward the track ID. */
        if (bank_io != NULL && bank_io->nmi_audio_track_queue != NULL) {
            bank_io->nmi_audio_track_queue(track_id, bank_io->user);
        }
        bank->ztrack_queue_pointer = (uint8_t)(x - 1u);
    }

    /* $D0C1: lda $29; jsr $C000 — restore the current game bank */
    mm2_bankswitch(bank, bank_io, bank->zcurrent_bankswitch);

epilogue:
    /* $D0C6: lda $0480; eor $4A; adc $1C; lsr; sta $4A — PRNG update
     * Home_Bankswitch returns with carry equal to bit 3 of the restored bank:
     * its final mapper write is preceded by the fourth `LSR A`, and the later
     * LDA/STA instructions preserve C. */
    frame->z4a_weapon_sub = (uint8_t)(
        (uint8_t)((frame->obj_x_lo_0480[0] ^ frame->z4a_weapon_sub) +
                  nmi->znmi_frame + ((bank->zcurrent_bankswitch >> 3u) & 1u)) >> 1u);
}

/* LF2D1 ($F2D1): PPU disable (no-op) / lda #$0E / jsr HBS / jmp L8000 */
void mm2_softReset_lf2d1(MM2BankingState *bank, const MM2BankingIO *io,
                          MM2BankCallFn bank0e_l8000, void *cb_user)
{
    /* lda #$10; sta $2000  — disable NMI: no-op in C model */
    /* lda #$06; sta $2001  — enable rendering: no-op in C model */
    mm2_bankswitch(bank, io, 0x0Eu);
    if (bank0e_l8000 != NULL) {
        bank0e_l8000(cb_user);
    }
}

/* ---------------------------------------------------------------------------
 * LC80C ($C80C, fixed bank): boss-spawn + game-frame loop.
 *
 * ROM:
 *   C80C: lda #$0B; jsr $C000   — bankswitch to bank 0B
 *   C811: jsr $8000             — bank-0B L8000 = JMP $A451 = mm2_boss_spawn_la451
 *   C814: lda #$0E; jsr $C000   — bankswitch back to bank 0E
 *   C819-C84D: [LC819 body]     — game-frame loop identical to mm2_game_frame_loop_lc819
 *
 * In the C model the bankswitch operations are implicit: mm2_boss_spawn_la451
 * models the bank-0B call, and mm2_game_frame_loop_lc819 models the loop body.
 * ---------------------------------------------------------------------------*/
void mm2_boss_loop_lc80c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (getenv("MM2_BOSSROOM_PROBE")) {
        fprintf(stderr, "BOSSROOM b3=%02X z2a=%02X z20=%02X z1f=%02X z38=%02X "
                        "z14=%02X z15=%02X p0440=%02X px=%02X py=%02X "
                        "b0=%02X fe=%02X\n",
                frame->zb3_stage_type, frame->z2a_zone, frame->z20_scroll_x_hi,
                frame->z1f_scroll_x_lo, frame->z38_stage_variant,
                frame->z14_arena_left_bound, frame->z15_arena_right_bound,
                frame->obj_x_page_0440[0], frame->obj_x_hi_0460[0],
                frame->obj_y_hi_04a0[0], frame->zb0_room_index,
                frame->obj_00f0[0x0Eu]);
    }
    /* C80C-C813: bankswitch to 0B, call L8000 (= JMP $A451 = mm2_boss_spawn_la451),
     * bankswitch back to 0E. */
    mm2_boss_spawn_la451(frame, nmi);
    /* C819-C84D: game-frame loop (identical to mm2_game_frame_loop_lc819). */
    mm2_game_frame_loop_lc819(frame, nmi, nmi_io, cbs);
}
