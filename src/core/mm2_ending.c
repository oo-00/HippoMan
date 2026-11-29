#include <stdint.h>
#include <string.h>

#include "core/mm2_ending.h"
#include "core/mm2_asset_pack.h"
#include "core/mm2_engine_tables.h"

/* Table aliases and ending_bind_tables(), generated from
 * tools/engine_tables.json by tools/gen_engine_tables.py. */
#include "mm2_engine_tables_ending.inc"

/* The ending's sprite-frame offsets, from the pack (the ROM keeps them as a
 * split lo/hi pointer table; the extractor converts them to offsets). */
static const MM2AssetPack *g_ending_assets;

static uint16_t ending_sprite_offset(unsigned frame)
{
    const uint8_t *off = (frame < MM2_ENDING_SPRITE_FRAMES)
        ? mm2_asset_get_sized(g_ending_assets, MM2_ASSET_TABLE,
                              (uint32_t)MM2_TABLE_ENDING_SPRITE_OFF,
                              MM2_ENDING_SPRITE_OFF_LEN)
        : NULL;
    if (off == NULL) { return 0u; }
    return (uint16_t)((uint16_t)off[frame * 2u]
                      | ((uint16_t)off[frame * 2u + 1u] << 8));
}

void mm2_ending_bind_assets(const MM2AssetPack *pack)
{
    g_ending_assets = pack;
    ending_bind_tables(pack);
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8637 ($8637, bank 09): Ending credits sequencer
 * 
 * Drives ending credits animation based on frame counter.
 * Runs every 4 frames (updates $1C bits [1:0] == 0).
 * Increments through frame sequence via $0680 lookup index ($06A0 state).
 * Updates PPU chr/nametable addresses in $03B6/$03B7/$03B8.
 * ─────────────────────────────────────────────────────────────────────────*/

/* L8AC8: base offset into AE8 for each frame segment (16 entries) */


/* L8AD8: terminal count per segment — when current_seq_val == this, advance */


/* L8AE8: tile/attribute table, indexed by AC8[seg] + seq_val */


void mm2_ending_seq_l8637(
    MM2EndingState *ending,
    uint8_t frame_counter)
{
    uint8_t frame_index;
    uint8_t seq_val;
    uint8_t new_seq_val;

    /* Only update every 4 frames: $1C bits [1:0] must be zero */
    if (frame_counter & 0x03u) {
        return;
    }

    frame_index = ending->frame_index;  /* $06A0 */
    seq_val = ending->current_seq_val;  /* $0680 */

    /* cmp L8AD8,x / beq L865E: check terminal for this segment */
    if (seq_val == k_l8637_ad8[frame_index]) {
        goto terminal;
    }

    /* Non-terminal: use (seq_val + AC8[seg]) as index into AE8 */
    ending->ppu_chr_page[0] = k_l8637_ae8[(uint8_t)(seq_val + k_l8637_ac8[frame_index])];
    ending->anim_frame_counter++;              /* inc $47 */
    ending->ppu_nametable_lo++;                /* inc $03B7 */
    new_seq_val = (uint8_t)(seq_val + 1u);     /* inc $0680 (8-bit) */
    ending->current_seq_val = new_seq_val;
    if (new_seq_val != 0u) {                   /* bne L8677 → done */
        return;
    }
    /* Fall through: $0680 wrapped to 0 → same terminal logic */

terminal:
    /* L865E: only advance on EVEN frame_index */
    if (frame_index & 0x01u) {                 /* bne L8677 → odd, skip */
        return;
    }
    ending->frame_index        = (uint8_t)(frame_index + 1u); /* inc $06A0 */
    ending->current_seq_val    = 0x00u;                        /* sta $0680 */
    ending->ppu_chr_addr_lo    = 0x25u;                        /* sta $03B6 */
    ending->ppu_chr_addr_hi    = 0xCCu;                        /* sta $03B7 */
    ending->ppu_nametable_lo   = 0xCCu;   /* $03B7 alias the running/upload path uses */
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8678 ($8678, bank 09): Set ending scroll/chr registers
 *
 * ROM:  lda #$8C; sta $DF; lda #$95; sta $DE; rts
 * Sets the ending-sequence CHR page registers in zero-page ($DE/$DF).
 * Called via L8606 entry stub.
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ending_set_scroll_l8678(MM2EndingState *ending)
{
    ending->z_df = 0x8Cu;   /* sta $DF */
    ending->z_de = 0x95u;   /* sta $DE */
}

/* ─────────────────────────────────────────────────────────────────────────
 * L860C ($860C, bank 09): Copy sprite set into OAM buffer
 *
 * Reads a sprite-set pointer from L8700[sprite_index] (lo) / L8708[sprite_index]
 * (hi).  The pointed-to block starts with a count byte (N), followed by N*4
 * sprite bytes (Y, tile, attr, X).  Copies all N sprites into oam_0200[0..].
 * Returns the total number of bytes written (N*4), stored in $00 by ROM.
 *
 * ROM ($08/$09 = ptr; $01 = inner-count; $02 = outer-count):
 *   ldy $01; lda L8700,y; sta $08; lda L8708,y; sta $09
 *   ldy #0; lda ($08),y; sta $02; iny; ldx #0
 *   [outer] lda #4; sta $01
 *   [inner] lda ($08),y; sta $0200,x; iny; inx; dec $01; bne inner
 *           dec $02; bne outer
 *   stx $00; rts
 * ─────────────────────────────────────────────────────────────────────────*/

/* L8700: lo byte of sprite data pointer (indexed by sprite_index) */

/* L8708: hi byte of sprite data pointer */


/* Offsets into k_l860c_sprite_data for each sprite index */



uint8_t mm2_ending_load_oam_l860c(uint8_t sprite_index, uint8_t *oam_0200)
{
    const uint8_t *block;
    uint8_t count;
    uint8_t x;      /* ROM: X register = OAM write index */
    uint8_t y;      /* ROM: Y register = source offset in block */
    uint8_t inner;  /* ROM: $01 inner loop counter */


    block = &k_l860c_sprite_data[ending_sprite_offset(sprite_index)];
    count = block[0];       /* lda ($08),y where y=0 → count */

    x = 0;
    y = 1;                  /* iny after sta $02 */
    while (count != 0) {    /* dec $02; bne L8621 */
        inner = 4;          /* lda #$04; sta $01 */
        while (inner != 0) {
            oam_0200[x] = block[y]; /* lda ($08),y; sta $0200,x */
            y++;
            x++;
            inner--;        /* dec $01 */
        }
        count--;
    }
    return x;               /* stx $00; rts */
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8600 ($8600, bank 09): Entry stub — jmp L860C
 * Called with $01 = sprite_index already set by caller.
 * ─────────────────────────────────────────────────────────────────────────*/
uint8_t mm2_ending_entry_l8600(uint8_t sprite_index, uint8_t *oam_0200)
{
    return mm2_ending_load_oam_l860c(sprite_index, oam_0200);
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8603 ($8603, bank 09): Entry stub — jmp L8637
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ending_entry_l8603(MM2EndingState *ending, uint8_t frame_counter)
{
    mm2_ending_seq_l8637(ending, frame_counter);
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8606 ($8606, bank 09): Entry stub — jmp L8678
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ending_entry_l8606(MM2EndingState *ending)
{
    mm2_ending_set_scroll_l8678(ending);
}

/* ─────────────────────────────────────────────────────────────────────────
 * L86EB ($86EB, bank 09): Compute PPU nametable address from param
 *
 * ROM: lda #$08; sta $00; lda $01; asl a; rol $00; asl a; rol $00;
 *      sta $03B7; lda $00; sta $03B6; rts
 *
 * Computes {$00,$03B7} = 0x0800 << (param * 2 bits) in a peculiar way:
 *   start with carry=0, A = param
 *   asl A → A<<=1, C = old bit7; rol $00 → $00 = ($00<<1)|C
 *   repeat once more
 *   Result: $03B7 = low 8 bits of (param << 2)  [wraps at 8 bits]
 *           $03B6 = high bits (0x08 shifted left by 2 carry-ins)
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ending_ppu_addr_l86eb(MM2EndingState *ending, uint8_t param)
{
    uint8_t hi = 0x08u;
    uint8_t lo = param;
    uint8_t carry;

    /* asl lo; rol hi */
    carry = (lo & 0x80u) ? 1u : 0u;
    lo = (uint8_t)(lo << 1);
    hi = (uint8_t)((hi << 1) | carry);

    /* asl lo; rol hi */
    carry = (lo & 0x80u) ? 1u : 0u;
    lo = (uint8_t)(lo << 1);
    hi = (uint8_t)((hi << 1) | carry);

    ending->ppu_nametable_lo  = lo;   /* sta $03B7 */
    ending->ppu_chr_addr_lo   = hi;   /* sta $03B6 */
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8681 ($8681, bank 09): Scroll position ticker and PPU CHR page update
 *
 * Advances the 16-bit scroll counter (scroll_lo/$21, scroll_hi/$22) by
 * 0x78 per call.  scroll_hi wraps at 0xF0 back to 0.
 *
 * Two update paths based on scroll_hi:
 *   (a) scroll_hi & 7 == 0 (8-aligned): resets ppu_chr_page[0..31] to 0,
 *       sets anim_frame_counter = 0x20, calls L86EB with param = scroll_hi.
 *   (b) scroll_hi == L8BE0[frame_index]: copies L8C59[frame_index] bytes
 *       from chr_src into ppu_chr_page[], advances z_de/z_df, sets
 *       ppu_nametable_lo = L8C1D[frame_index], increments frame_index.
 *
 * chr_src must point to the data currently addressed by (z_de, z_df).
 * On path (b) z_de/z_df advances by anim_frame_counter bytes.
 * ─────────────────────────────────────────────────────────────────────────*/

/* L8BE0: scroll_hi comparison trigger per frame_index (61 entries) */


/* L8C1D: ppu_nametable_lo value per frame_index (60 entries) */


/* L8C59: tile count per frame_index (61 entries, first segment of large table) */


void mm2_ending_scroll_tick_l8681(MM2EndingState *ending,
                                   const uint8_t *chr_src)
{
    uint8_t new_hi;
    uint8_t tile_count;
    uint8_t x;
    uint16_t ptr;

    /* CLC; LDA $21; ADC #$78; STA $21; LDA $22; ADC #$00 */
    {
        uint16_t sum = (uint16_t)ending->scroll_lo + 0x78u;
        ending->scroll_lo = (uint8_t)(sum & 0xFFu);
        new_hi = (uint8_t)(ending->scroll_hi + (uint8_t)(sum >> 8));
    }

    /* CMP #$F0; BCC L8692; LDA #$00 */
    if (new_hi >= 0xF0u) {
        new_hi = 0x00u;
    }
    ending->scroll_hi = new_hi;  /* STA $22 */

    /* AND #$07; BNE L86AE */
    if ((new_hi & 0x07u) == 0u) {
        /* Aligned update: SEC; LDA $22; STA $01; JSR L86EB */
        mm2_ending_ppu_addr_l86eb(ending, new_hi);

        /* LDX #$20; STX $47; DEX; loop: STA $03B8,x; DEX; BPL */
        ending->anim_frame_counter = 0x20u;
        for (x = 0x1Fu; ; x--) {
            ending->ppu_chr_page[x] = 0x00u;
            if (x == 0u) break;
        }
        return;
    }

    /* L86AE: LDX $06A0; LDA $22; CMP L8BE0,x; BNE L86EA */
    if (ending->frame_index >= 61u ||
        new_hi != k_l8681_be0[ending->frame_index]) {
        return;
    }

    /* Match: compute PPU addr with scroll_hi & $F8 */
    mm2_ending_ppu_addr_l86eb(ending, (uint8_t)(new_hi & 0xF8u));

    /* LDA L8C1D,x; STA $03B7 */
    ending->ppu_nametable_lo = k_l8681_c1d[ending->frame_index];

    /* LDA L8C59,x; STA $47 */
    tile_count = k_l8681_c59[ending->frame_index];
    ending->anim_frame_counter = tile_count;

    /* Loop: LDA ($DE),y; STA $03B8,x; advance $DE/$DF; INX; CPX $47 */
    ptr = (uint16_t)ending->z_de | ((uint16_t)ending->z_df << 8u);
    for (x = 0u; x < tile_count; x++) {
        ending->ppu_chr_page[x] = chr_src[x];
        ptr++;
    }
    ending->z_de = (uint8_t)(ptr & 0xFFu);
    ending->z_df = (uint8_t)(ptr >> 8u);

    /* INC $06A0 */
    ending->frame_index++;
}

/* ─────────────────────────────────────────────────────────────────────────
 * L8609 ($8609, bank 09): JMP entry stub → delegates to L8681
 * ─────────────────────────────────────────────────────────────────────────*/
void mm2_ending_entry_l8609(MM2EndingState *ending, const uint8_t *chr_src)
{
    mm2_ending_scroll_tick_l8681(ending, chr_src);
}
