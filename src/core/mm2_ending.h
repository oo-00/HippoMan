#ifndef MM2_ENDING_H
#define MM2_ENDING_H

#include <stdint.h>

typedef struct MM2EndingState {
    /* $06A0: frame state index (pairs) */
    uint8_t frame_index;
    
    /* $0680: current sequence value index */
    uint8_t current_seq_val;
    
    /* $47: animation frame counter / tile copy count */
    uint8_t anim_frame_counter;
    
    /* $03B6: PPU chr address low byte */
    uint8_t ppu_chr_addr_lo;
    
    /* $03B6+1: PPU chr address high byte (used in reset) */
    uint8_t ppu_chr_addr_hi;
    
    /* $03B7: PPU nametable addr (incremented) */
    uint8_t ppu_nametable_lo;
    
    /* $03B8..$03D7: PPU CHR page tile buffer (32 bytes, $03B8 at [0]) */
    uint8_t ppu_chr_page[32];

    /* $DE: ending scroll X low / CHR page lo (set by L8678) */
    uint8_t z_de;

    /* $DF: ending scroll X high / CHR page hi (set by L8678) */
    uint8_t z_df;

    /* $21: scroll position low byte (16-bit counter incremented by L8681) */
    uint8_t scroll_lo;

    /* $22: scroll position high byte */
    uint8_t scroll_hi;
} MM2EndingState;

/* L8637: Ending credits animation sequencer */
struct MM2AssetPack;

/* Bind the ending's tables -- credits text, sprite frames, scroll data -- to
 * the player's assets.  Call before any entry point below; unbound, they read
 * as zeros and the sequence draws nothing. */
void mm2_ending_bind_assets(const struct MM2AssetPack *pack);

void mm2_ending_seq_l8637(
    MM2EndingState *ending,
    uint8_t frame_counter);

/* L8678: Set ending scroll/chr page registers ($DE=$95, $DF=$8C) */
void mm2_ending_set_scroll_l8678(MM2EndingState *ending);

/* L860C: Copy sprite set [sprite_index] from ROM into OAM buffer at oam_0200.
 * Returns total bytes written (stored in $00 by ROM). */
uint8_t mm2_ending_load_oam_l860c(uint8_t sprite_index, uint8_t *oam_0200);

/* L8600: Entry stub → calls mm2_ending_load_oam_l860c($01) */
uint8_t mm2_ending_entry_l8600(uint8_t sprite_index, uint8_t *oam_0200);

/* L8603: Entry stub → calls mm2_ending_seq_l8637 */
void mm2_ending_entry_l8603(MM2EndingState *ending, uint8_t frame_counter);

/* L8606: Entry stub → calls mm2_ending_set_scroll_l8678 */
void mm2_ending_entry_l8606(MM2EndingState *ending);

/* L86EB: Compute PPU nametable address from $01 and store to $03B6/$03B7.
 * ROM: $00 = 8; $00 <<= $01 (two asl/rol); stores result hi→$03B6, lo→$03B7. */
void mm2_ending_ppu_addr_l86eb(MM2EndingState *ending, uint8_t param);

/* L8681 ($8681, bank 09): Scroll position ticker and PPU CHR page update.
 * Advances 16-bit scroll counter ($21/$22) by 0x78 per call.  Wraps hi byte
 * at 0xF0 back to 0.  On aligned boundaries (scroll_hi & 7 == 0) resets the
 * CHR page buffer.  On named frame checkpoints copies tile data from
 * chr_src[0..N-1] into ppu_chr_page[] and advances z_de/z_df by N bytes. */
void mm2_ending_scroll_tick_l8681(MM2EndingState *ending,
                                   const uint8_t *chr_src);

/* L8609 ($8609, bank 09): Entry stub — delegates to mm2_ending_scroll_tick_l8681 */
void mm2_ending_entry_l8609(MM2EndingState *ending, const uint8_t *chr_src);

#endif  /* MM2_ENDING_H */
