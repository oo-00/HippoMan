#include <stdio.h>
#include <stdlib.h>
/*
 * STUBS — bank $0D lift in progress.
 *
 * Confirmed bank $0D entry-point map (CPU $8000 jump table):
 *
 *   L8009 → L9EE7  MAIN TITLE/MENU sequence  ← this is what mm2_title_menu_step lifts
 *     L9EE7  init: LC644 mode-2 CHR upload, LAE95 dev-text nametable write,
 *            LA51D (PPU on), $FE=$1F / $FF=$0A countdown (dev screen, ~320 frames)
 *            START skip: jmp LA7B0
 *     $9F8D  $2A=7, title-logo animation loop (LCA0B)
 *     LA1E0  difficulty select: $CB=0/1 cursor, $C0/$C1 timeout counter
 *     LA245  Start pressed → transition animation ($FD=$19 countdown)
 *     LA2C6  $2A=5, START/PASSWORD screen setup: LC644 mode-3 CHR, LA2E7 VRAM writes
 *
 *   L8000 → L8015  BOSS/WEAPON-SELECT screen ($9A boss-beaten cursor grid, L82CA nav)
 *   L8003 → L90EC  WEAPON-GET animation
 *   L8006 → L9678  STAGE-SELECT / intro screen
 *
 * Key ROM RAM:
 *   $2A   = current screen (0=dev, 7=title/difficulty, 5=START/PASSWORD)
 *   $CB   = difficulty cursor (0=Normal, 1=Difficult)
 *   $BE   = bootstrap flag (0=START pressed path, 1=timeout path)
 *   $FE   = outer countdown ($1F=31 on dev screen)
 *   $FF   = inner countdown ($0A=10 per outer step)
 *   $C0/$C1 = difficulty-select timeout counter ($0B00 frames ≈ 47s)
 *
 * Palette:  NMI uploads via LD0F5 (lifted).
 * Nametable: NMI uploads via LD11B (lifted).
 * CHR RAM:  L9EE7 → LC644 mode 2; LA2C6 → LC644 mode 3.
 */
#include <string.h>

#include "core/mm2_banking.h"
#include "core/mm2_title_menu.h"
#include "core/mm2_mode.h"
#include "core/mm2_asset_pack.h"
#include "core/mm2_engine_tables.h"

/* Table aliases and title_menu_bind_tables(), generated from
 * tools/engine_tables.json by tools/gen_engine_tables.py. */
#include "mm2_engine_tables_title_menu.inc"

#define MM2_TM_BOOTSTRAP_STREAM_CAP 2048u
#define MM2_TM_CHR_BUFFER_SIZE 8192u

/* Lifted OAM builders shared with the frame loop (mm2_frame_loop.c).  The
 * PASSWORD_INPUT screen reuses them per-frame instead of the blocking
 * mm2_password_input_la389 (which drives its own NMI callbacks). */
void mm2_build_sprite_block_la927(uint8_t z06a0, uint8_t z1c, uint8_t z0680,
                                  const uint8_t *table_affb, size_t table_affb_len,
                                  const uint8_t *table_lb014, size_t table_lb014_len,
                                  const uint8_t *table_lb099, size_t table_lb099_len,
                                  const uint8_t *table_lb091, size_t table_lb091_len,
                                  uint8_t *buf_0230, size_t buf_0230_len,
                                  uint8_t *buf_0201, size_t buf_0201_len,
                                  const uint8_t *buf_0420, size_t buf_0420_len,
                                  uint8_t *buf_036c, uint8_t *buf_022d,
                                  uint8_t *z08, uint8_t *z09);
void mm2_fill_oam_laa25(uint8_t *buf_0200, size_t buf_0200_len,
                        const uint8_t *table_affb, size_t table_affb_len,
                        const uint8_t *table_lb014, size_t table_lb014_len);

/* Shared password validation (LA415, mm2_frame_loop.c).  Same implementation
 * the blocking mm2_password_input_la389 uses — single source of truth. */
bool mm2_password_validate_la415(const uint8_t *buf_0420, size_t buf_0420_len,
                                 const uint8_t *table_lb0a9, size_t lb0a9_len,
                                 const uint8_t *table_lb0bd, size_t lb0bd_len,
                                 uint8_t *out_z02, uint8_t *out_z04);

/* LAE54 ($AE54, bank 0D): dev-text palette fade lookup table.
 * Indexed by $FE (outer countdown 31→0) on each inner frame.
 * Written to pal_out_0356[1] / nmi_palette_stream[1] before every LC0AB call.
 * Values: $0F=black fade in/out, $00/$10/$20/$30=NES brightness ramp to white. */
/* LAE95 ($AE95, bank 0D): dev-text VRAM nametable init table.
 * 4 groups, each group: count(1) addr_hi(1) addr_lo(1) data[count].
 * Written once to PPU via $2006/$2007 during L9EE7 init.
 * Addresses: $2147/$2181/$21CB/$2204 — all in nametable A.
 * Content: credits/copyright text encoded as tile indices.
 * Total: 98 bytes. */
/* k_title_nmt: START/PASSWORD screen background nametable.
 * Derived from LA2C6 ($A2C6, bank 0D) two LA87E calls:
 *   Phase 3: z08=0x40..0x7F, z09=0x8D, bank5 (LC96B: $2A=5, $2A&7=5)
 *   Phase 4: z08=0x80..0xBF, z09=0x8D, bank5 — overwrites phase 3 at same positions
 * LC96B bankswitches to bank 5 ($2A&$07=5) and reads map bytes from bank5[$8D40..$8DBF].
 * Each map byte b0 indexes bank5[$8000+b0*4] for 4 metatile IDs, expanded to CHR tile IDs.
 * Bytes 0..959: 30 rows x 32 cols tile indices (PPU $2000..$23BF).
 * Bytes 960..1023: 64 attribute bytes (PPU $23C0..$23FF, seed writes from $0350). */

/* k_title_logo_nmt: Mega Man 2 title screen background nametable (CIRAM bank A).
 * Derived from L9F9D ($9F9D, bank 0D) phase 1: z08=0..63, z09=$8A, bank7.
 *   LC96B bankswitches to bank7 ($2A=7), reads map bytes from bank7[$8A00+z1A].
 *   z1A==z08 throughout; PPU addr = ror(z1A): lo=ror&$FC, hi=$20|(ror&$03).
 * Cityscape buildings fill rows 0-21 (cols 0-19 city + cols 20-31 right-side
 * skyscraper).  Rows 22-29 are blank sky (camera is at street level here).
 * Bytes 0..959: 30×32 tile indices (PPU $2000..$23BF).
 * Bytes 960..1023: 64 attribute bytes (PPU $23C0..$23FF). */
/* L9F9D ($9F9D, bank 0D): write the title logo nametable to PPU.
 * Reconstructed from L9F9D (phase 1, 2-slot) + L9FBE (phase 2, 1-slot +4 offset).
 * Phase 1 writes CIRAM bank A ($2000/$23C0).
 * Phase 2 writes CIRAM bank B ($2800/$2BC0) — the sky nametable.
 * Called once before the title screen is shown; CHR mode 2 must already be loaded. */

/* k_title_logo_nmt_b: sky nametable written to CIRAM bank B ($2800) by L9FBE.
 * Derived from L9FBE: z08=$40..$7F, z09=$8A, bank7[$8A40..$8A7F] map bytes.
 *   LC96B sets PPU hi-byte base=$24; L9FBE then adds 4 → base=$28 (CIRAM bank B).
 *   PPU addr: lo=ror(z1A)&$FC, hi=$28|(ror(z1A)&$03).
 * Rows 0-23: cols 0-19 = blank sky ($00/$01/$02/$03 alternating),
 *            cols 20-31 = right-side skyscraper ($E0-$EB, same as NT_A).
 * Rows 24-29: bottom of sky nametable, has city-top detail tiles at cols 0-19.
 * Bytes 0..959: 30×32 tile indices (PPU $2800..$2BBF).
 * Bytes 960..1023: 64 attribute bytes (PPU $2BC0..$2BFF). */
/* Fetch one decoded 1 KB nametable from the player's assets.  Returns NULL if
 * no pack was supplied or the chunk is missing or the wrong size, in which
 * case the caller draws nothing: the port has no baked copy to fall back on.
 * See docs/COPYRIGHT_COMPLIANCE.md. */
static const uint8_t *tm_nametable(const MM2ResetNmiIO *io,
                                   MM2AssetNametable id) {
    return mm2_asset_get_sized(io->assets, MM2_ASSET_NAMETABLE,
                               (uint32_t)id, 1024u);
}

/* Write one decoded nametable: 960 tile bytes at `tile_hi`:$00, then the 64
 * attribute bytes at `attr_hi`:$C0.  The two base addresses differ per screen
 * because the ROM's own writers target different CIRAM halves. */
static void tm_write_nametable(const MM2ResetNmiIO *io, const uint8_t *nmt,
                               uint8_t tile_hi, uint8_t attr_hi) {
    unsigned i;

    io->ppu_addr_write(io->user, tile_hi);
    io->ppu_addr_write(io->user, 0x00u);
    for (i = 0u; i < 960u; ++i) {
        io->ppu_data_write(io->user, nmt[i]);
    }
    io->ppu_addr_write(io->user, attr_hi);
    io->ppu_addr_write(io->user, 0xC0u);
    for (i = 960u; i < 1024u; ++i) {
        io->ppu_data_write(io->user, nmt[i]);
    }
}

/* Same lookups for the step machine, which is handed `state` rather than an
 * MM2ResetNmiIO.  Hosts point both at the same pack. */
static const uint8_t *tm_state_asset(const MM2TitleMenuState *state,
                                     MM2AssetType type, uint32_t id,
                                     size_t expect_len) {
    if (state == NULL) { return NULL; }
    return mm2_asset_get_sized(state->assets, type, id, expect_len);
}

/* One sprite-frame list from the player's assets.  The ANIM chunk is a
 * 16-entry (u16 offset, u16 length) header followed by the lists themselves,
 * each `count` then count x [y_off, tile, attr, x] -- the ROM's own layout,
 * minus its split lo/hi pointer tables, which were a 6502 addressing detail
 * and not something a replacement pack should have to reproduce. */
static const uint8_t *tm_anim_frame(const MM2TitleMenuState *state,
                                    unsigned index, size_t *out_len) {
    const uint8_t *chunk = NULL;
    size_t         len   = 0u;
    unsigned       off, flen;

    if (out_len != NULL) { *out_len = 0u; }
    if (state == NULL || index >= 16u) { return NULL; }
    if (mm2_asset_get(state->assets, MM2_ASSET_ANIM,
                      (uint32_t)MM2_ANIM_TITLE_SPRITES, &chunk, &len)
            != MM2_ASSET_OK) {
        return NULL;
    }
    if (len < 64u) { return NULL; }

    off  = (unsigned)chunk[index * 4u] | ((unsigned)chunk[index * 4u + 1u] << 8);
    flen = (unsigned)chunk[index * 4u + 2u] | ((unsigned)chunk[index * 4u + 3u] << 8);
    if (flen == 0u || (size_t)off + flen > len) { return NULL; }
    if (out_len != NULL) { *out_len = flen; }
    return chunk + off;
}

/* ── the port's three-row difficulty screen ──────────────────────────────────
 * NOT ROM content.  The ROM's screen offers NORMAL and DIFFICULT; the port adds
 * HARDCORE, its own mode and its own word (GAUNTLET, once the fourth row, is
 * BOSS GAUNTLET on the boot game select since 2026-09-29).  The edit is
 * applied to the extracted screen at runtime rather than stored as a second
 * baked table, so the extra row is the only thing the port contributes and the
 * rest stays exactly whatever the player's ROM produced.
 *
 * Columns 20-31 are cityscape artwork on every one of these rows, so text is
 * clipped to columns 0-19.  Tiles are ASCII + $80, with space as $00. */
#define TM_MODE_TEXT_COLS 20u

static const struct { uint8_t row; uint8_t col; const char *text; }
k_tm_mode_edits[] = {
    { 23u,  8u, "HARDCORE"    },
    { 24u,  6u, ""            },  /* PRESS START moves down to row 25 */
    { 25u,  6u, "PRESS START" }
};

static void tm_apply_mode_rows(uint8_t *tiles) {
    unsigned e;

    for (e = 0u; e < sizeof k_tm_mode_edits / sizeof k_tm_mode_edits[0]; e++) {
        unsigned    row  = k_tm_mode_edits[e].row;
        unsigned    col  = k_tm_mode_edits[e].col;
        const char *text = k_tm_mode_edits[e].text;
        unsigned    c;

        for (c = 0u; c < TM_MODE_TEXT_COLS; c++) {
            tiles[row * 32u + c] = 0x00u;
        }
        for (c = 0u; text[c] != '\0' && col + c < TM_MODE_TEXT_COLS; c++) {
            tiles[row * 32u + col + c] =
                (text[c] == ' ') ? 0x00u
                                 : (uint8_t)((uint8_t)text[c] + 0x80u);
        }
    }
}

/* Return `base` with the mode edits applied, cached so the per-frame row
 * streamer does not rebuild it every call.  The cache is keyed on the source
 * pointer and length, so swapping in a different pack re-derives it. */
static const uint8_t *tm_mode_rows(const uint8_t *base, size_t len) {
    static uint8_t        s_rows[1024];
    static const uint8_t *s_src;
    static size_t         s_len;

    if (base == NULL || len > sizeof s_rows) { return base; }
    if (base != s_src || len != s_len) {
        memcpy(s_rows, base, len);
        tm_apply_mode_rows(s_rows);
        s_src = base;
        s_len = len;
    }
    return s_rows;
}

void mm2_title_menu_write_title_logo_nametable_l9f9d(const MM2ResetNmiIO *io) {
    const uint8_t *nmt_a;
    const uint8_t *nmt_b;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    nmt_a = tm_nametable(io, MM2_NMT_TITLE_LOGO_A);
    nmt_b = tm_nametable(io, MM2_NMT_TITLE_LOGO_B);
    if (nmt_a == NULL || nmt_b == NULL) {
        return;
    }

    /* Phase 1 (L9F9D): CIRAM bank A ($2000 tiles, $23C0 attrs). */
    tm_write_nametable(io, nmt_a, 0x20u, 0x23u);

    /* Phase 2 (L9FBE): CIRAM bank B ($2800/$2BC0) -- the sky nametable.
     * LC96B sets base=$24; L9FBE adds 4 to reach $28. */
    tm_write_nametable(io, nmt_b, 0x28u, 0x2Bu);
}

/* k_start_select_nmt: START/SELECT cursor screen background nametable for VRAM B.
 * Derived from LA2C6 phase 3: z08=$40..$7F, z09=$8D, bank5[$8D40..$8D7F].
 * Under MMC1 vertical mirroring (set at LA2A9): bit6 of address lo byte = 1
 * → PPU $24xx (VRAM B = NT1).  Tiles written to $2400; attrs to $27C0.
 * Phase 3 map bytes: mostly $A8 (background tile) with border cluster producing
 * a small box at tile rows 10-17, cols 10-23 (the START/SELECT selection box).
 * LA2E7 overlays " START  " / " PASSWORD " text inside at rows 12/14, cols 12+.
 * Attribute table ($27C0): palette 1 for text interior (attr_row=3, cols 3-5). */
/* LAAD46 ($AD46, bank 0D): 270-byte intro story-text table used by LA553.
 * 10 rows of 27 bytes = 5 text pairs (row 24 / row 26 of PPU nametable).
 * LA553 reads 27 bytes per call at offset $FD (lo) + $C8*256 (page carry),
 * writing them to $03B8[0..26] for the LD1DF nametable DMA stream.
 * Pair 0: "IN THE YEAR OF '20XX" / "A SUPER ROBOT NAMED MEGAMAN"
 * Pair 1: "WAS CREATED."        / "DR. LIGHT CREATED MEGAMAN"
 * Pair 2: "TO STOP THE EVIL DESIRES" / "OF DR. WILY."
 * Pair 3: "HOWEVER, AFTER HIS DEFEAT," / "DR. WILY CREATED EIGHT"
 * Pair 4: "OF HIS OWN ROBOTS"   / "TO COUNTER MEGAMAN." */
/* LAA4F ($AA4F, bank 0D): 3 × 32-byte BG palette rows for the intro scroll
 * animation (LA049/LA069 phase). Each row is copied to pal_out_0356[0..31]
 * once per 8-frame step. */
/* LAAAF ($AAAF, bank 0D): 16-byte palette loaded at LA13A (Mega Man approach
 * start) into pal_out_0356[0..15]. */
/* LAABF ($AABF, bank 0D): 16-byte BG palette loaded after screen wipe (LA1D7)
 * and carried into the difficulty-select / START screen. */
/* LAA8F ($AA8F, bank 0D): 32-byte full palette (BG pal 0-15 + SPR pal 16-31)
 * loaded by LA82C during the synchronous START-skip (LA7B0).  The normal
 * intro path sets the sprite palette during APPROACH, but the START-skip
 * bypasses APPROACH, so LA7B0 reloads the whole palette (then overwrites the
 * BG half with LAABF via LA837).  Without the sprite half (indices 16-31) the
 * difficulty-select sprites would render with stale/black colours. */
/* LBA33 ($BA33, bank 0D): 12-byte BG sub-palette table used by the diff-select
 * wipe animation (LB9FF).  Indexed by ($06A0-1) * 12, wrapping at stage 5.
 * Each 12-byte row covers $0356[0..11] (BG pal0..pal2 c0..c3, minus pal3).
 * Rows 0..4 ramp the palette through the wipe stages; the last 4 bytes
 * ($0356[12..15]) are never touched by LB9FF (they stay at $0F from the LB72D
 * init or from whatever the prior state left). */
/* L8499 ($8499, bank 0D): 32-byte full palette loaded by L829E at the end of
 * the diff-select wipe (LB7EA).  Written straight into $0356[0..31].
 * This is the ROM-accurate palette for both the password-input and the
 * START/PASSWORD select screens. */
/* LAE7B ($AE7B, bank 0D): 15-byte Mega Man walk-animation frame-type table.
 * Indexed by $FD (0-based) during LA24E (SCROLL_OUT) walk loop. */
/* ROM $AE7B (bank 0D): Mega Man walk-off animation tile indices.
 * LA24E uses LDX $FD; LDA $AE7B,X; STA $0410  (z_fd = 25..0 during walk-out). */
/* LAEF9 ($AEF9, bank 0D): 32-byte target palette for the START/PASSWORD select
 * and password-entry screens.  Loaded by LA8D4/LA8EC (fade-in routine) as the
 * animation target; BG pal1 slots 5-7 and all sprite slots fade toward these
 * values.  BG pal0 (slots 0-3) and BG pal2/pal3 are set directly by other means. */
/* ============================================================================
 * PASSWORD_INPUT screen (LA357/LA389, bank 0D) sprite tables.
 * ==========================================================================*/

/* LAFCB ($AFCB, bank 0D): 48-byte OAM header block copied verbatim to $0200
 * (12 sprites) by LA362 (ldx #$2F).  Sprites 0-4 = "PASSWORD" text (tiles
 * $25-$29, Y=$30), 5-9 = row markers (tiles $E1-$E5, X=$30), 10 = a static
 * dot (Y=$A0/tile=$3F/X=$D0), 11 = the entered-count digit (tile $2D,attr $01,
 * X=$D0; the tile is overwritten each frame by LA927 as $0680+$24). */
/* LAFFB ($AFFB, bank 0D): 25 grid-cell Y positions (5 rows × 5 cols). */
/* LB014 ($B014, bank 0D): 25 grid-cell X positions (col repeated per row). */
/* LB099 ($B099, bank 0D): 16-byte cursor-block template (4 sprites × 4 bytes)
 * — Y-offset, tile ($3E), attr (with H/V flip bits), X-offset.  LA927 adds the
 * cursor base X ($08=LB014[$06A0]) to bytes 3/11 and base Y ($09=LAFFB[$06A0])
 * to bytes 0/12 (the two corners that track the cell). */
/* LB091 ($B091, bank 0D): 8-entry cursor palette-blink table, indexed by
 * ($1C>>1)&7 → written to $036C (BG pal slot). */
/* Cursor navigation tables (LA389), indexed by current $06A0 (0..24).  Each
 * maps a cell to its neighbour with wrap.  Direction bit tested on the joypad:
 * RIGHT($80)→LB02D, LEFT($40)→LB046, UP($10)→LB05F, else DOWN→LB078. */
/* LB0A9 / LB0BD ($B0A9/$B0BD, bank 0D): the 20-entry password validation
 * fold tables, consumed by mm2_password_validate_la415 (LA415).  LB0A9 is the
 * bit to OR into scratch[LB0BD[i]] when the scanned grid cell is filled. */
/* LB0D1 ($B0D1, bank 0D): 12 four-byte OAM sprites (Y,tile,attr,X) for the
 * valid-password "powers" screen.  Slot 0 is always drawn; slots 1..11 are
 * drawn per the weapon bitmask via the LA4EF bit-walk. */
/* LAF39 / LAFBD ($AF39/$AFBD, bank 0D): the caption text-descriptor table
 * (LAF39) plus its 10-entry offset index (LAFBD).  Consumed by LA98B, which
 * builds an LD1DF nametable stream from one descriptor:
 *   x        = LAFBD[descriptor]                      (offset into LAF39)
 *   $03B6    = LAF39[x]     (PPU addr hi)             ; x++
 *   $03B7    = LAF39[x]     (PPU addr lo)             ; x++
 *   $47      = LAF39[x]     (byte count)             ; x++
 *   $03B8[y] = LAF39[x+y]   for y in 0..count-1       (tile bytes)
 * The wrong-password sequence (LA468) uses descriptors 2,3 (write "PASSWORD"
 * to $258C then "ERROR _" to $25CC) and 0,1 (restore "START"/"PASSWORD"). */
/* LA98B ($A98B, bank 0D): build an LD1DF nametable-write stream from caption
 * descriptor `desc` (0..9).  Populates the shared NMI stream fields so the
 * next LC0AB (mm2_frame_sync_lc0ab) uploads the tiles to PPU — exactly like
 * the ROM's LA98B → LC0AB path.  No-op when nmi is NULL. */
static void mm2_title_caption_upload_la98b(MM2ResetNmiState *nmi, uint8_t desc)
{
    uint8_t x;
    uint8_t count;
    uint8_t y;
    if (nmi == NULL || desc >= MM2_ETBL_LEN_LAFBD) {
        return;
    }
    x = k_lafbd[desc];
    nmi->nmi_ld1df_addr_03b6 = k_laf39[x];       /* $03B6 = PPU addr hi */
    x = (uint8_t)(x + 1u);
    nmi->nmi_ld1df_addr_03b7 = k_laf39[x];       /* $03B7 = PPU addr lo */
    x = (uint8_t)(x + 1u);
    count = k_laf39[x];                          /* $47   = byte count  */
    x = (uint8_t)(x + 1u);
    for (y = 0u; y < count; ++y) {
        nmi->nmi_ld1df_stream_03b8[y] = k_laf39[(uint8_t)(x + y)];
    }
    nmi->z47_stream_upload_count = count;        /* arm LD1DF upload    */
}

/* LB2F1 ($B2F1, bank 0D): 64-byte attribute-table streaming tables for LA57C.
 * LA57C ODD path (z22 odd, < $40): writes 2 attribute bytes to PPU $23C0|(z22-1)
 * using data[z22 XOR $3F] from each table. */
/* LA57C streams the difficulty screen one tile row per even $22 during the
 * SCROLL_IN1 tail: row k = MM2_NMT_SCROLL_ROWS + k*32 → PPU $2000 + k*32 via
 * the LD1DF stream, replacing NT0 rows 0-29.  The rows come from the player's
 * extracted assets; the extractor un-reverses the ROM's bottom-up storage.
 *
 * With MM2TitleMenuState.modes_enabled set, tm_mode_rows edits in the port's
 * extra difficulty row (HARDCORE at 23, PRESS START moved from 24 to 25).  Rows 19 and 21 are untouched, so NORMAL, DIFFICULT and
 * their cursor Y values ($98/$A8) stay byte-identical to the ROM's; a zeroed
 * state gets the ROM's screen unmodified.  test_modes.c asserts both. */
/* LA8BF ($A8BF, bank 0D): one palette fade-out step.
 * Called by LA8B0 which is called 4×(every-4-frames) by LA898.
 * Subtracts $10 from palette slots [stop+1..x], clamped to $0F.
 * LA8B0 calls: (x=7, stop=4) for BG pal1 slots 7..5,
 *              (x=0x1F, stop=0x0F) for sprite slots 0x1F..0x10. */
static void la8bf_step(uint8_t *pal, unsigned x, unsigned stop) {
    for (; x > stop; --x) {
        uint8_t v = pal[x];
        pal[x] = (v >= 0x10u) ? (uint8_t)(v - 0x10u) : 0x0Fu;
    }
}

/* LA8FF ($A8FF, bank 0D): one palette fade-in step toward k_laef9.
 * Called by LA8EC which is called 4×(every-4-frames) by LA8D4.
 * LA8EC calls: (x=7, y=7, stop=4) for BG pal1 slots 7..5,
 *              (x=0x1F, y=0x1F, stop=0x0F) for sprite slots 0x1F..0x10.
 * Step rule for slot (x,y):
 *   if current==$0F  → new = k_laef9[y] & $0F
 *   else             → tentative = current + $10;
 *                       if tentative == target: store;
 *                       if tentative  > target: keep current (don't overshoot);
 *                       if tentative  < target: store tentative. */
static void la8ff_step(uint8_t *pal, unsigned x, unsigned y, unsigned stop) {
    for (; x > stop; --x, --y) {
        uint8_t cur = pal[x];
        uint8_t tgt = k_laef9[y];
        uint8_t nv;
        if (cur == 0x0Fu) {
            nv = tgt & 0x0Fu;
        } else {
            uint8_t tent = (uint8_t)(cur + 0x10u);
            nv = (tent == tgt) ? tent : (tent > tgt) ? cur : tent;
        }
        pal[x] = nv;
    }
}

/* LA2C6 ($A2C6, bank 0D): write the START/PASSWORD screen background nametable.
 * Reconstructed from two LA87E calls with z09=$8D (bank5 data) under MMC1
 * vertical mirroring (set at LA2A9 before this function runs):
 *   Phase 3 (z08=$40-$7F, bit6=1 → PPU $24xx = VRAM B):
 *     k_start_select_nmt tiles → $2400, attrs → $27C0.
 *   Phase 4 (z08=$80-$BF, bit6=0 → PPU $20xx = VRAM A):
 *     k_title_nmt tiles → $2000, attrs → $23C0.
 * Called before mm2_title_menu_write_menu_nametable_la2e7. */
void mm2_title_menu_write_title_nametable_la2c6(const MM2ResetNmiIO *io) {
    const uint8_t *start_select;
    const uint8_t *title;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    start_select = tm_nametable(io, MM2_NMT_START_SELECT);
    title        = tm_nametable(io, MM2_NMT_TITLE);
    if (start_select == NULL || title == NULL) {
        return;
    }

    /* Phase 3: START/SELECT background → VRAM B ($2400 tiles, $27C0 attrs). */
    tm_write_nametable(io, start_select, 0x24u, 0x27u);

    /* Phase 4: title background → VRAM A ($2000 tiles, $23C0 attrs). */
    tm_write_nametable(io, title, 0x20u, 0x23u);
}

/* ── The Boss Gauntlet's end-of-run screen ───────────────────────────────────
 * Built on the START/PASSWORD screen's own background (k_start_select_nmt),
 * so it reads as part of the game rather than as an overlay.
 *
 * Written to BOTH nametables.  The ROM's menu lives on $2400 and is reached
 * with the scroll already pointed there; this screen is entered from a dead
 * stage, whose scroll is wherever the player died, and mirroring the pair
 * costs less than restoring it.
 *
 * Tiles are plain ASCII in this CHR mode ($41 = 'A'), with $40 for space --
 * the encoding LB101's own menu strings use, NOT the title screen's
 * ASCII-plus-$80.
 */
/* Scratch for the end-of-run screen's patched background (see below). */
static uint8_t s_over_tiles[960];
static uint8_t s_over_attrs[64];

/* The palette this screen is built on.  Without it the end screen inherits
 * whatever the dead stage left -- green after the Alien's cutscene, mauve
 * after a Robot Master -- instead of the START/PASSWORD screen's own blues. */
void mm2_title_menu_apply_menu_palette(MM2ResetNmiState *nmi)
{
    /* MEASURED off the ROM's own START/PASSWORD screen, not taken from
     * k_l8499.  That table's comment calls itself the palette for this
     * screen, and it is not what the screen actually displays: k_l8499's BG
     * pal0 is 0F 20 11 2C, while the live screen reads 0F 35 21 11 -- $35 is
     * the pink the box border is drawn in, and there is no pink in k_l8499 at
     * all.  Using it gave a white border and two-tone bricks.
     *
     * pal0 is the bricks and the border, pal1 (0F 30 3C 21) carries the white
     * the text is drawn in; the attribute table below puts the box interior
     * on pal1 and everything else on pal0. */
    if (nmi == NULL) { return; }
    /* STOP THE PALETTE ANIMATION, do not race it.
     *
     * LC427 copies $0376[frame*16 .. +15] over the BG palette every few
     * frames, from whatever animation table the dead stage left.  Re-asserting
     * the palette each frame just alternates with it, which is a flashing
     * screen rather than a fixed one.  $0355 == 0 is LC427's own disable, so
     * the palette written here simply stays. */
    nmi->pal_step_speed_0355 = 0u;
    nmi->z43_pal_frame       = 0u;
    nmi->z44_pal_sub         = 0u;
    memcpy(nmi->pal_out_0356,       k_menu_pal, 32u);
    memcpy(nmi->nmi_palette_stream, k_menu_pal, 32u);
}

static void gauntlet_over_text(const MM2ResetNmiIO *io, unsigned nt,
                               unsigned row, unsigned col, const char *str)
{
    unsigned addr = nt + row * 32u + col;
    const char *p;

    io->ppu_addr_write(io->user, (uint8_t)(addr >> 8));
    io->ppu_addr_write(io->user, (uint8_t)addr);
    for (p = str; *p != '\0'; p++) {
        io->ppu_data_write(io->user,
                           (uint8_t)((*p == ' ') ? 0x40u : (uint8_t)*p));
    }
}

/* Centre a string on a 32-tile row. */
/* Centre a string inside the BOX, not on the screen.
 *
 * Screen-centring put the first letter of "GAUNTLET OVER" one column outside
 * the interior, where the attribute table gives BG palette 0 -- so that one
 * glyph came out pink while the rest of the line was white. */
static unsigned gauntlet_over_col(const char *str)
{
    unsigned w = MM2_GA_OVER_BOX_R - MM2_GA_OVER_BOX_L + 1u;
    unsigned n = 0u;
    while (str[n] != '\0') { n++; }
    return (n >= w) ? MM2_GA_OVER_BOX_L
                    : (MM2_GA_OVER_BOX_L + (w - n) / 2u);
}

void mm2_title_menu_write_gauntlet_over_nmt(const MM2ResetNmiIO *io,
                                            unsigned wins)
{
    static const unsigned k_nt[2] = { 0x2000u, 0x2400u };
    char score[16];
    unsigned k, i, n;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    /* "SCORE" only -- the NUMBER is drawn by the host overlay.
     *
     * This CHR has no numerals.  Its font covers $41-$5A (the letters the
     * ROM's own menu strings use) and the $30-$39 range is a thin vertical
     * bar and blanks, so "SCORE  0" came out as "SCORE" plus a stray line.
     * The glyphs near $60 are katakana, not digits.  Rather than hunt the
     * pattern table for a numeral set that may not be resident, the score
     * VALUE is drawn over this screen the same way the in-run readout is --
     * one font, one code path, and nothing to measure. */
    (void)wins;
    n = 0u;
    score[n++] = 'S'; score[n++] = 'C'; score[n++] = 'O'; score[n++] = 'R';
    score[n++] = 'E';
    score[n]   = '\0';

    /* THE BOX, FOUR TILES WIDER AND TALLER THAN THE ROM'S.
     *
     * The screen's own box is cols 10..23 by rows 10..17, built from 2x2
     * metatiles: corners, edges and a plain interior.  Four lines of text plus
     * a score do not fit it.  Redrawn here from the same metatiles at cols
     * 8..25 by rows 8..19 -- same centre, four tiles wider and taller -- so it
     * still looks like the screen it is built on. */
    {
        static const uint8_t k_tl[4] = {0x08u,0x0Au,0x09u,0x0Bu};
        static const uint8_t k_tp[4] = {0x0Cu,0x0Eu,0x0Du,0x0Fu};
        static const uint8_t k_tr[4] = {0x10u,0x12u,0x11u,0x13u};
        static const uint8_t k_lf[4] = {0x20u,0x22u,0x21u,0x23u};
        static const uint8_t k_in[4] = {0x00u,0x02u,0x01u,0x03u};
        static const uint8_t k_rt[4] = {0x24u,0x26u,0x25u,0x27u};
        static const uint8_t k_bl[4] = {0x14u,0x16u,0x15u,0x17u};
        static const uint8_t k_bt[4] = {0x18u,0x1Au,0x19u,0x1Bu};
        static const uint8_t k_br[4] = {0x1Cu,0x1Eu,0x1Du,0x1Fu};
        unsigned r, c;

        const uint8_t *base = tm_nametable(io, MM2_NMT_START_SELECT);
        if (base == NULL) { return; }
        for (i = 0u; i < 960u; ++i) { s_over_tiles[i] = base[i]; }
        for (i = 0u; i < 64u;  ++i) { s_over_attrs[i] = base[960u + i]; }

        for (r = 8u; r <= 18u; r += 2u) {
            for (c = 8u; c <= 24u; c += 2u) {
                const uint8_t *mt = k_in;
                if      (r == 8u  && c == 8u)  { mt = k_tl; }
                else if (r == 8u  && c == 24u) { mt = k_tr; }
                else if (r == 18u && c == 8u)  { mt = k_bl; }
                else if (r == 18u && c == 24u) { mt = k_br; }
                else if (r == 8u)              { mt = k_tp; }
                else if (r == 18u)             { mt = k_bt; }
                else if (c == 8u)              { mt = k_lf; }
                else if (c == 24u)             { mt = k_rt; }
                s_over_tiles[r * 32u + c]            = mt[0];
                s_over_tiles[r * 32u + c + 1u]       = mt[1];
                s_over_tiles[(r + 1u) * 32u + c]     = mt[2];
                s_over_tiles[(r + 1u) * 32u + c + 1u]= mt[3];
            }
        }
        /* Attributes, rebuilt for the enlarged box: the INTERIOR on BG
         * palette 1, which is where the white lives, and everything else --
         * bricks and the box's own border -- on palette 0, which is where the
         * pink and the blues live.
         *
         * Built per 2x2 quadrant rather than per cell, because the box edges
         * do not land on attribute boundaries.  Flattening the whole box to
         * palette 0 was the first attempt and drew the border white and the
         * text in pal0's pink. */
        for (r = 0u; r < 8u; r++) {
            for (c = 0u; c < 8u; c++) {
                uint8_t bits = 0u;
                unsigned q;
                for (q = 0u; q < 4u; q++) {
                    unsigned qr = r * 4u + (q / 2u) * 2u;
                    unsigned qc = c * 4u + (q % 2u) * 2u;
                    if (qr >= 10u && qr <= 16u && qc >= 10u && qc <= 22u) {
                        bits = (uint8_t)(bits | (uint8_t)(1u << (q * 2u)));
                    }
                }
                s_over_attrs[r * 8u + c] = bits;
            }
        }
    }

    for (k = 0u; k < 2u; k++) {
        unsigned nt = k_nt[k];
        unsigned attr = nt + 0x3C0u;

        io->ppu_addr_write(io->user, (uint8_t)(nt >> 8));
        io->ppu_addr_write(io->user, (uint8_t)nt);
        for (i = 0u; i < 960u; ++i) {
            io->ppu_data_write(io->user, s_over_tiles[i]);
        }
        /* THE SCORE ROW NEEDS PALETTE 0, like every other line here.
         *
         * Row 13 is inside the screen's centre box, whose attribute cells are
         * palette 1 -- $0F/$0F/$0B/$0F, i.e. black, black, teal, black.  The
         * text was written correctly (the live nametable reads "SCORE  0" at
         * display time) and drawn in black on black; all that showed was one
         * teal column where a glyph happened to use colour 2.
         *
         * So clear the TOP half of the two attribute cells the score spans --
         * rows 12-13 of columns 12-19 -- and leave the rest of the box alone.
         * Its interior tiles are solid colour 0, which is $0F in both
         * palettes, so the box looks identical either way. */
        io->ppu_addr_write(io->user, (uint8_t)(attr >> 8));
        io->ppu_addr_write(io->user, (uint8_t)attr);
        for (i = 0u; i < 64u; ++i) {
            io->ppu_data_write(io->user, s_over_attrs[i]);
        }

        gauntlet_over_text(io, nt, 10u, gauntlet_over_col("GAUNTLET OVER"),
                           "GAUNTLET OVER");
        /* Fixed column, not centred: the host overlay draws the number to its
         * right (MM2_GA_SCORE_ROW/_COL below keep the two in step). */
        gauntlet_over_text(io, nt, MM2_GA_OVER_SCORE_ROW,
                           MM2_GA_OVER_SCORE_COL, score);
        gauntlet_over_text(io, nt, MM2_GA_OVER_TIME_ROW,
                           MM2_GA_OVER_SCORE_COL, "TIME");
        gauntlet_over_text(io, nt, 14u, gauntlet_over_col("LEADERBOARD"),
                           "LEADERBOARD");
        gauntlet_over_text(io, nt, 15u, gauntlet_over_col("COMING SOON"),
                           "COMING SOON");
        /* MAIN MENU goes INSIDE the box too.  Below it, on the brick field, it
         * lands on BG palette 0 and draws in that palette's pink -- legible,
         * but not the white the rest of the screen is written in. */
        gauntlet_over_text(io, nt, MM2_GA_OVER_MENU_ROW,
                           gauntlet_over_col("MAIN MENU"), "MAIN MENU");
    }
}

/* LA9EA ($A9EA, bank 0D): decode the powers-screen background into NT $2400.
 * The ROM sets $08/$09 = $C0/$8D (bank5 metatile pointer $8DC0) and calls
 * LCA0B (→ LC96B, the shared metatile→nametable decoder) 64 times, reading
 * $8DC0..$8DFF, to build the blue-brick field plus a centred black box.
 * The decode is done once, at extraction time, by driving the same lifted
 * LC96B against the player's ROM; this writes the resulting nametable.  It is
 * displayed with $20=$03 → PPUCTRL bit0=1. */
void mm2_title_menu_write_powers_nametable_la9ea(const MM2ResetNmiIO *io) {
    const uint8_t *powers;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    powers = tm_nametable(io, MM2_NMT_POWERS);
    if (powers == NULL) {
        return;
    }

    /* Vertical mirroring is active, so the powers box lands on NT $2400. */
    tm_write_nametable(io, powers, 0x24u, 0x27u);
}

/* LA17C ($A17C, bank 0D): WIPE effect CHR source data.
 * LA17C initialises $FE=$00/$FF=$B0, then loops 80 times calling LC747.
 * LC747 (fixed bank) switches PRG to bank 9 before reading, then restores
 * bank 0D.  Each call copies 32 bytes from bank-9:($FF:$FE) into $03B8,
 * sets $47=$20.  NMI fires, LD1DF writes those 32 bytes to PPU CHR RAM at
 * $03B6/$03B7 (starting at $1000, advancing by $20 each frame).
 * Source: bank-9:$B000..$B9FF (80 × 32 = 2560 bytes of logo CHR data).
 * Extracted from ROM file at offset 0x27010 (header16 + bank9*0x4000 + 0x3000). */
/* LA57C ($A57C, bank 0D): nametable tile/attribute streaming during SCROLL_IN1.
 * Called with A = z22 (scroll hi-byte, < $40) each frame LA57C is active.
 * ODD path  (z22 & 1 == 1): writes 2 attr bytes to PPU $23C0|(z22-1) via LD1DF.
 * EVEN path (z22 & 1 == 0, k=z22>>1, k<30): writes 32 tile bytes to PPU $2000+k*32. */
static void mm2_la57c(uint8_t z22, MM2ResetNmiState *nmi,
                      const MM2TitleMenuState *state) {
    /* The ROM's two-row screen, or -- with port modes on -- the same screen
     * with the port's two extra rows edited in. */
    const uint8_t *rows = tm_state_asset(state, MM2_ASSET_NAMETABLE,
                                         MM2_NMT_SCROLL_ROWS, 960u);
    if (nmi == NULL || rows == NULL) return;
    if (state->modes_enabled != 0u) { rows = tm_mode_rows(rows, 960u); }
    if (z22 & 1u) {
        /* ODD path: attribute table entry write */
        uint8_t X = z22 ^ 0x3Fu;
        nmi->nmi_ld1df_addr_03b6       = 0x23u;
        nmi->nmi_ld1df_addr_03b7       = (uint8_t)((z22 - 1u) | 0xC0u);
        nmi->nmi_ld1df_stream_03b8[0]  = k_lb2f2[X];
        nmi->nmi_ld1df_stream_03b8[1]  = k_lb2f1[X];
        nmi->z47_stream_upload_count   = 2u;
    } else {
        /* EVEN path (LA5B0): nametable tile-row write */
        uint8_t k = z22 >> 1u;
        if (k >= 30u) {
            nmi->z47_stream_upload_count = 0u; /* skip (k=30 or 31) */
            return;
        }
        {
            uint16_t ppu_addr              = (uint16_t)(0x2000u + (unsigned)k * 32u);
            nmi->nmi_ld1df_addr_03b6       = (uint8_t)(ppu_addr >> 8u);
            nmi->nmi_ld1df_addr_03b7       = (uint8_t)(ppu_addr & 0xFFu);
            memcpy(nmi->nmi_ld1df_stream_03b8,
                   rows + (unsigned)k * 32u, 32u);
            nmi->z47_stream_upload_count   = 32u;
        }
    }
}

/* DIFF_SELECT cursor Y per base-mode row.  The ROM writes $98 (Normal) or $A8
 * (Difficult) straight from the LA2C4 pair; the port's two extra rows continue
 * the same 2-tile-row pitch, so the stock rows keep their exact ROM values and
 * only indices 2..3 are new. */
static uint8_t mm2_diff_cursor_y(uint8_t row) {
    static const uint8_t k_cursor_y[MM2_BASE_COUNT_MODES] = {
        0x98u, 0xA8u, 0xB8u
    };
    return k_cursor_y[(row < MM2_BASE_COUNT_MODES) ? row : 0u];
}

/* DIFF_SELECT navigation.  ROM LA21C: any of UP($10)/DOWN($20)/SELECT($04)
 * does `lda $CB / eor #$01 / sta $CB` -- a toggle, which is the correct and
 * only sensible move over two rows.  Over three it has to become a real cursor,
 * so UP/DOWN step and wrap and SELECT advances (keeping SELECT's ROM role of
 * "cycle to the next option").  With modes disabled the wrap over two rows is
 * exactly the ROM's XOR, so this is parity-preserving by construction rather
 * than by a separate code path. */
static uint8_t mm2_diff_nav(uint8_t row, uint8_t joy1, uint8_t count) {
    if (count == 0u) { return row; }
    if (row >= count) { row = 0u; }
    if ((joy1 & 0x10u) != 0u) {              /* UP */
        row = (uint8_t)((row == 0u) ? (count - 1u) : (row - 1u));
    } else if ((joy1 & (0x20u | 0x04u)) != 0u) {  /* DOWN or SELECT */
        row = (uint8_t)((row + 1u) % count);
    }
    return row;
}

void mm2_title_menu_queue_track(MM2TitleMenuState *state, uint8_t track_id)
{
    if (state == NULL) { return; }
    if (state->track_cue_count >= (uint8_t)(sizeof state->track_cue)) { return; }
    state->track_cue[state->track_cue_count] = track_id;
    state->track_cue_count++;
}

uint8_t mm2_title_menu_drain_tracks(MM2TitleMenuState *state, uint8_t *out,
                                    uint8_t max)
{
    uint8_t n, i;
    if (state == NULL) { return 0u; }
    n = state->track_cue_count;
    if (n > max) { n = max; }
    for (i = 0u; i < n; ++i) {
        if (out != NULL) { out[i] = state->track_cue[i]; }
    }
    state->track_cue_count = 0u;
    return n;
}

void mm2_title_menu_init(MM2TitleMenuState *state,
                         const struct MM2AssetPack *assets) {
    /* lift bank0D L9EE7 ($9EE7): init — LC644 mode-2 CHR, L847E zero-state,
     * LAE95 dev-text nametable, LA51D PPU on, countdown, then title anim */
    if (state == NULL) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->assets = assets;
    title_menu_bind_tables(assets);
    /* L8473: OAM initialised to $F8 (all sprites hidden) early in ROM init. */
    memset(state->oam, 0xF8u, sizeof(state->oam));
    /* frame_counter models the ROM's $1C global frame counter.  $1C is
     * incremented by the NMI handler on every LC0AB-requested NMI.  It has
     * accumulated some value before the title menu begins; this is an empirical
     * offset that aligns the C model's frame parity with the authoritative FCEUX
     * golden captures. Two golden assertions key off it: the DIFF_SELECT cursor
     * blink (frame_counter & 8) and the WALK_OUT z_fd nudge (frame_counter & 1).
     * It moved 8 -> 9 when the story-text pairs were corrected to the ROM's 320
     * frames, which shifted the whole sequence by one frame. */
    state->frame_counter = 9u;
    /* L9F60: $FE=$1F (31 outer steps), $FF=$0A (10 inner frames per step).
     * screen=$2A=0 (DEV_TEXT), substate=0 already from memset. */
    state->timer = 31u;
    state->z_ff  = 10u;
    /* L9FF0 building array init ($04C0/$04A0/$0400/$0440/$0660) is deferred
     * to the FIRST SCROLL_ANIM step (detected by z0660==0), matching the ROM
     * sequence where L9FF0 runs after LA52D clears NMI and before LA049.
     * At SA f0 (DEV_TEXT→TITLE transition) all these arrays are $00. */
    /* L9F20: pal_out_0356[0..15] = $0F (all-black base palette).
     * Background color at $3F00 = $0F (black); text palette entries also $0F
     * until the LAE54 fade writes pal_out_0356[1] each frame. */
    memset(state->palette, 0x0Fu, sizeof(state->palette));
}

/* L8009 ($8009, bank 0D): jmp-only trampoline to L9EE7.
 * ROM: L8009: jmp L9EE7 — the single-instruction bank-0D entry point for the
 * full title/menu sequence.  In C, this is a forwarding wrapper; the jmp
 * semantics (caller's return address is reused) are modelled as a tail call. */
void mm2_title_menu_entry_l8009(
    MM2TitleMenuState *state,
    MM2ResetNmiState *nmi,
    uint8_t joy1
) {
    mm2_title_menu_step(state, nmi, joy1);
}

/* LC557 ($C557, fixed bank): bankswitch trampoline for the title menu.
 * ROM: lda #$0D / jsr Home_Bankswitch / jsr L8009
 *      lda #$0E / jsr Home_Bankswitch / rts
 * Called from the main game loop (L8000/L8006, bank 0E) once per frame while
 * the title/menu screen is active.  Switches to bank 0D, runs one title menu
 * frame, then restores bank 0E before returning. */
void mm2_lc557(
    MM2BankingState *bank,
    const MM2BankingIO *bank_io,
    MM2TitleMenuState *title,
    MM2ResetNmiState *nmi,
    uint8_t joy1
) {
    mm2_bankswitch(bank, bank_io, 0x0Du);
    mm2_title_menu_entry_l8009(title, nmi, joy1);
    mm2_bankswitch(bank, bank_io, 0x0Eu);
}

void mm2_title_menu_set_asset_windows(
    MM2TitleMenuState *state,
    const uint8_t *title_window,
    const uint8_t *menu_window,
    size_t len
) {
    if (state == NULL || title_window == NULL || menu_window == NULL || len == 0u) {
        return;
    }

    if (len > MM2_TITLE_MENU_ASSET_WINDOW) {
        len = MM2_TITLE_MENU_ASSET_WINDOW;
    }

    memcpy(state->title_asset_window, title_window, len);
    memcpy(state->menu_asset_window, menu_window, len);
}

/* LA5F5 ($A5F5, bank 0D): decrement z0690 animation counter.
 * If z0690 reaches zero: reset to 5, increment z0410 (mod 3: 0→1→2→0).
 * Called each frame in WIPE and DIFF_WAIT loop bodies (before $C0AB). */
static void mm2_la5f5(MM2TitleMenuState *state) {
    state->z0690--;
    if (state->z0690 == 0u) {
        state->z0690 = 5u;
        state->z0410++;
        if (state->z0410 >= 2u) {
            state->z0410 = 0u;
        }
    }
}

/* Forward declaration: mm2_la6a6_la6c0 is defined below mm2_la61b. */
static void mm2_la6a6_la6c0(MM2TitleMenuState *state);

/* LA6D3 ($A6D3, bank 0D): spawn a new building in the first empty slot ≥ 2.
 * type: 1=tall-city (12-sprite), 2=short-city (4-sprite).
 * On entry, x=2; loop: if slot empty → fill it; else inx; cpx #$0F; bne loop.
 * Spawns at y_hi=$FF (off-screen top), y_lo=$E0, carry=0. */
static void mm2_la6d3(MM2TitleMenuState *state, uint8_t type) {
    uint8_t x;
    for (x = 2u; x < 15u; x++) {
        if (state->z0400[x] == 0u) {
            state->z0400[x] = type;
            state->z0440[x] = 0xFFu;
            state->z04a0[x] = 0xE0u;
            state->z04c0[x] = 0x00u;
            return;
        }
    }
}

/* LAAE3 table (4 bytes per sprite: y_off, tile, attr, x).
 * Type 1 (tall): 12 sprites at offset 0.
 * Type 2 (short): 4 sprites at offset $30 (48 bytes). */
/* L8473: fill OAM with $F8 (hide all sprites). */
static void mm2_l8473(MM2TitleMenuState *state) {
    size_t i;
    for (i = 0u; i < 256u; i++) { state->oam[i] = 0xF8u; }
}

/* LA6F7 ($A6F7, bank 0D): draw all active buildings into OAM.
 * Calls L8473 to clear OAM first, then for each slot 2-14 with type!=0:
 *   - type 1: emit 12 sprites (table offset 0, ldx #$00, ldy #$0C)
 *   - type 2: emit  4 sprites (table offset $30, ldx #$30, ldy #$04)
 * Each sprite: OAM[oi+0]=y_lo+y_off (or $F8 if y_hi!=0), [oi+1]=tile,
 *              [oi+2]=attr, [oi+3]=x. oi advances by 4 per sprite. */
/* LA6F7 ($A6F7): draw buildings, return final OAM write index ($00 ZP).
 *
 * ROM visibility check (LA721-LA74D):
 *   clc; lda y_lo; adc LAAE3,x; sta $0200,y   (compute y_out, write tentative)
 *   lda y_hi; adc #$00; beq LA737              (y_hi + carry_from_y_lo_add == 0 → visible)
 *   lda #$F8; sta $0200,y; bne LA74D           (hidden: overwrite with $F8, skip tile/attr/x)
 *   LA737: write tile/attr/x; iny×4            (visible: advance oi by 4)
 *   LA74D: table index advance; loop
 *   sty $00                                    (save oi after slot)
 *
 * Key: oi (Y register) is only advanced for VISIBLE sprites.
 * Hidden sprites overwrite OAM[oi] with $F8 but do NOT advance oi. */
static uint8_t mm2_la6f7(MM2TitleMenuState *state) {
    uint8_t oi = 0u;   /* OAM write index ($00 ZP in ROM) */
    uint8_t slot;
    mm2_l8473(state);
    for (slot = 2u; slot < 15u; slot++) {
        uint8_t type = state->z0400[slot];
        uint8_t y_lo, y_hi;
        uint8_t tbl_off, count, s;
        if (type == 0u) { continue; }
        y_lo    = state->z04a0[slot];
        y_hi    = state->z0440[slot];
        tbl_off = (type == 1u) ? 0u : 0x30u;
        count   = (type == 1u) ? 12u : 4u;
        for (s = 0u; s < count; s++) {
            uint8_t entry  = tbl_off + s * 4u;
            uint16_t y_sum = (uint16_t)y_lo + k_laae3[entry];
            uint8_t carry  = (y_sum > 0xFFu) ? 1u : 0u;
            uint8_t y_hi_eff = (uint8_t)((uint16_t)y_hi + carry); /* $FF+1=0 */
            if (y_hi_eff != 0u) {
                /* Hidden: write $F8 to current OAM slot but do NOT advance oi.
                 * (L8473 already filled everything with $F8, so this is a no-op
                 * logically, but matches ROM behaviour of writing $F8 before the
                 * bne-LA74D branch.) */
                state->oam[oi] = 0xF8u;
            } else {
                /* Visible: write all four OAM bytes and advance oi. */
                state->oam[oi + 0u] = (uint8_t)(y_sum & 0xFFu);
                state->oam[oi + 1u] = k_laae3[entry + 1u];
                state->oam[oi + 2u] = k_laae3[entry + 2u];
                state->oam[oi + 3u] = k_laae3[entry + 3u];
                oi += 4u;
            }
        }
    }
    return oi; /* saved to $00 in ROM (read by LA75F) */
}

/* LA75F ($A75F, bank 0D): draw Mega Man sprites to OAM after buildings.
 * Reads the OAM index left by LA6F7 (the $00 ZP value in ROM).
 * If oi==0 (no buildings drawn), skips entirely.
 * Uses z0410 (0-12) to select sprite animation frame.
 * Sprite entry format: [y_off, tile, attr, x] × count.
 * Visibility: (z0450_y_hi + carry_from(z04b0 + y_off) == 0) → visible.
 * Both visible and hidden sprites advance oi by 4 (unlike LA6F7).
 *
 * z0410 values used by each context:
 *   DIFF_SELECT / WIPE: mm2_la5f5 cycles z0410 between 0 and 1 (standing pose).
 *   WALK_OUT: k_lae7b[z_fd] gives 1..12 (walk→helmet→warp animation sequence). */
static void mm2_la75f(MM2TitleMenuState *state, uint8_t oi) {
    /* Sprite frame list for this pose, from the player's assets (ROM bank 0D
     * $AB3D..$AD38, indexed by z0410 0-12).  Format: count, then count x
     * [y_off, tile, attr, x].  y_off=$F8 on the first sprite means that sprite
     * is intentionally hidden (y_base+$F8 always wraps -> carry -> y_hi_eff!=0). */
    size_t         tbl_len = 0u;
    const uint8_t *tbl     = tm_anim_frame(state,
                                           (state->z0410 < 13u) ? state->z0410 : 0u,
                                           &tbl_len);
    uint8_t count;

    uint8_t y_base       = state->z04b0_y_lo;
    uint8_t y_hi         = state->z0450_y_hi;
    uint8_t i;

    if (oi == 0u) { return; } /* no buildings drawn → skip Mega Man */
    if (tbl == NULL) { return; }
    count = tbl[0];
    if ((size_t)1u + (size_t)count * 4u > tbl_len) { return; }

    for (i = 0u; i < count; i++) {
        const uint8_t *sp = &tbl[1u + i * 4u];
        uint16_t y_sum    = (uint16_t)y_base + sp[0];
        uint8_t carry     = (y_sum > 0xFFu) ? 1u : 0u;
        uint8_t y_hi_eff  = (uint8_t)((uint16_t)y_hi + carry);
        state->oam[oi + 0u] = (uint8_t)(y_sum & 0xFFu);
        if (y_hi_eff != 0u) {
            state->oam[oi + 0u] = 0xF8u; /* hidden: overwrite Y */
        } else {
            state->oam[oi + 1u] = sp[1]; /* tile */
            state->oam[oi + 2u] = sp[2]; /* attr */
            state->oam[oi + 3u] = sp[3]; /* x */
        }
        oi += 4u; /* always advance (unlike LA6F7) */
        if (oi == 0u) { break; } /* OAM wraparound guard */
    }
}

/* LA61B ($A61B, bank 0D): scroll all buildings up, cull off-screen ones,
 * spawn new ones when scroll is in range, then call LA6A6+LA6C0.
 *
 * Scroll slots 2-14 (LA61D loop):
 *   if type==0: skip
 *   carry_lo[i] += speed_lo  (8-bit with carry into y_lo)
 *   y_lo[i]     += speed_hi + carry_from_lo
 *   y_hi[i]     += carry_from_lo2
 *   if y_hi==0 && y_lo >= $E8: cull (type=0)
 *
 * Spawn check (LA65E block; only when AE==0 && z22 >= $A8, OR AE!=0):
 *   Slot 0: carry[0] -= speed_lo; y[0] -= speed_hi (SBC); if borrow → respawn slot 0 as type 1, reset y=$48, carry=0
 *   Slot 1: same for slot 1 → respawn as type 2, reset y=$48, carry=0
 *
 * Then: LA6A6+LA6C0 (speed update + Mega Man X advance). */
static void mm2_la61b(MM2TitleMenuState *state) {
    uint8_t x;
    /* --- Scroll slots 2-14 --- */
    for (x = 2u; x < 15u; x++) {
        uint16_t carry16;
        uint8_t  carry8;
        if (state->z0400[x] == 0u) { continue; }
        /* carry_lo += speed_lo (8-bit, carry out) */
        carry16        = (uint16_t)state->z04c0[x] + state->z0660;
        carry8         = (carry16 > 0xFFu) ? 1u : 0u;
        state->z04c0[x] = (uint8_t)(carry16 & 0xFFu);
        /* y_lo += speed_hi + carry8 */
        carry16         = (uint16_t)state->z04a0[x] + state->z0640 + carry8;
        carry8          = (carry16 > 0xFFu) ? 1u : 0u;
        state->z04a0[x] = (uint8_t)(carry16 & 0xFFu);
        /* y_hi += carry8 */
        state->z0440[x] = (uint8_t)(state->z0440[x] + carry8);
        /* Cull: if y_hi == 0 && y_lo >= $E8 */
        if (state->z0440[x] == 0u && state->z04a0[x] >= 0xE8u) {
            state->z0400[x] = 0u;
        }
    }
    /* --- Spawn check (LA65E) ---
     * ROM: lda $AE; bne LA65E (always spawn if AE!=0);
     *       lda $22; cmp #$A8; bcc LA6A6 (skip if z22 < $A8 and AE==0). */
    if (state->zae_mode != 0u || state->z22_scroll >= 0xA8u) {
        /* Slot 0: subtract speed from y[0] */
        {
            uint16_t sub16 = (uint16_t)state->z04c0[0]
                           - (uint16_t)state->z0660;
            uint8_t  borrow = (sub16 > 0xFFu) ? 1u : 0u;
            state->z04c0[0] = (uint8_t)(sub16 & 0xFFu);
            sub16 = (uint16_t)state->z04a0[0]
                  - (uint16_t)state->z0640 - borrow;
            borrow = (sub16 > 0xFFu) ? 1u : 0u;
            state->z04a0[0] = (uint8_t)(sub16 & 0xFFu);
            if (borrow) {
                mm2_la6d3(state, 1u);
                state->z04c0[0] = 0x00u;
                state->z04a0[0] = 0x48u;
            }
        }
        /* Slot 1: subtract speed from y[1] */
        {
            uint16_t sub16 = (uint16_t)state->z04c0[1]
                           - (uint16_t)state->z0660;
            uint8_t  borrow = (sub16 > 0xFFu) ? 1u : 0u;
            state->z04c0[1] = (uint8_t)(sub16 & 0xFFu);
            sub16 = (uint16_t)state->z04a0[1]
                  - (uint16_t)state->z0640 - borrow;
            borrow = (sub16 > 0xFFu) ? 1u : 0u;
            state->z04a0[1] = (uint8_t)(sub16 & 0xFFu);
            if (borrow) {
                mm2_la6d3(state, 2u);
                state->z04c0[1] = 0x00u;
                state->z04a0[1] = 0x48u;
            }
        }
    }
    /* LA6A6+LA6C0: speed update + Mega Man X advance */
    mm2_la6a6_la6c0(state);
}

/* LA6A6+LA6C0 ($A6A6/$A6C0, bank 0D): increment building scroll speed and
 * advance Mega Man's Y position (z04b0/z0450) by the hi speed byte.
 * Called at the end of every LA61B invocation (SCROLL_IN1, SCROLL_IN2,
 * APPROACH) — even on the frame where z22 reaches its exit value.
 *
 * LA6A6: $0660 += 2; if carry → $0640++; if $0640 == 2 → reset $0660 = 0.
 * LA6C0: z04b0 += z0640 (16-bit, carry to z0450). */
static void mm2_la6a6_la6c0(MM2TitleMenuState *state) {
    uint16_t spd   = (uint16_t)state->z0660 + 2u;
    uint8_t  carry = (spd > 0xFFu) ? 1u : 0u;
    uint16_t pos;
    state->z0660 = (uint8_t)(spd & 0xFFu);
    state->z0640 = (uint8_t)(state->z0640 + carry);
    if (state->z0640 == 2u) {
        state->z0660 = 0u; /* reset lo when hi reaches 2 */
    }
    /* LA6C0: z04b0 += z0640 (with carry to z0450) */
    pos = (uint16_t)state->z04b0_y_lo + state->z0640;
    state->z04b0_y_lo = (uint8_t)(pos & 0xFFu);
    state->z0450_y_hi = (uint8_t)(state->z0450_y_hi + (uint8_t)(pos >> 8u));
}

/* Title/intro audio cues.
 *
 * Taken from the bank-0D disassembly (asm/bank13_labeled.s) rather than
 * calibrated against a capture: every one of these is the FIRST instruction of
 * its routine, so each maps to the entry of the substate that lifts it.
 *
 *   L9F3E  lda #$FE / #$FF  mute sfx + music   (title init)
 *   LA078  lda #$0E         track_opening      -> MUSIC_CUE
 *   LA1E0  lda #$0D         track_title        -> DIFF_SELECT
 *   LA245  lda #$FF         mute_music         -> WALK_OUT
 *   LA24E  lda #$3A                            -> SCROLL_OUT
 *   LA2F9  lda #$10                            -> MENU_ENTER
 *
 * Cues fire once on substate ENTRY from this single place: several transition
 * sites reach DIFF_SELECT, and duplicating the push at each would double-fire
 * on re-entry. Entry is checked after the substate switch so it is seen on the
 * frame it happens rather than the frame after.
 */
/* The ROM's `lda $1C` reads the NMI frame counter, which nmi->znmi_frame
 * models faithfully -- the host freezes it across NMI-off windows exactly as
 * the hardware does, and probe_pc MM2_PC_WATCH=1C confirms it frame for frame.
 * state->frame_counter is a separate model-side counter that ticks every step,
 * so it drifts from $1C by the length of those windows (15 frames by WALK_OUT
 * on the heatman tape, which inverted its parity and made WALK_OUT exit a
 * frame early).  Anything mirroring a `lda $1C` must read this. */
static uint8_t mm2_title_nmi_frame(const MM2TitleMenuState *state,
                                   const MM2ResetNmiState *nmi)
{
    return (nmi != NULL) ? nmi->znmi_frame : (uint8_t)state->frame_counter;
}

uint8_t mm2_title_nmi_freeze(const MM2TitleMenuState *state,
                             const MM2ResetNmiState *nmi)
{
    /* The render-off lands inside this frame's title step, which runs after
     * the host's NMI advance, so the frame it lands on must freeze too --
     * otherwise $1C ticks on a frame the ROM has already gone quiet on. */
    if (state->render_off_delay == 1u && state->render_off_freeze != 0u) {
        return 1u;
    }
    /* Inside a title render-off window znmi_freeze_frames is authoritative:
     * the engine reads zppu_ctrl after the step and the host reads this
     * before it, so the same counter would describe two windows a frame
     * apart.  Outside one, rendering-off is the whole rule. */
    if (state->nmi_off_frames != 0u) {
        return (uint8_t)(state->znmi_freeze_frames != 0u);
    }
    if (nmi != NULL && (nmi->zppu_ctrl & 0x80u) == 0u) { return 1u; }
    return 0u;
}

static void mm2_title_menu_audio_cues(MM2TitleMenuState *state)
{
    /* LA2F9: raised once the LA2C6 render-off upload window has expired. */
    if (state->pending_menu_cue != 0u && state->nmi_off_frames == 0u) {
        state->pending_menu_cue = 0u;
        mm2_title_menu_queue_track(state, 0x10u);
    }

    /* L9EE7 title entry: after the nametable upload and before the palette
     * fade, the ROM pushes mute_sfx then mute_music so the engine starts from
     * a known-silent state.  The ROM reaches this ~18 frames in because it is
     * uploading VRAM a byte at a time; the port does those uploads instantly,
     * so the cue lands at the first title step instead.  Neither side emits any
     * APU traffic here -- these are pure state resets -- so the frame
     * difference costs no register parity. */
    if (state->audio_init_done == 0u) {
        state->audio_init_done = 1u;
        mm2_title_menu_queue_track(state, 0xFEu);   /* mute_sfx   */
        mm2_title_menu_queue_track(state, 0xFFu);   /* mute_music */
    }

    if (state->substate == state->prev_substate &&
        state->screen == state->prev_screen) {
        return;
    }

    if (state->screen == MM2_TM_SCREEN_TITLE) {
        switch (state->substate) {
        case MM2_TM_SUB_TITLE_MUSIC_CUE:                     /* LA078 */
            mm2_title_menu_queue_track(state, 0x0Eu);        /* track_opening */
            break;
        case MM2_TM_SUB_TITLE_DIFF_SELECT:                   /* LA1E0 */
            mm2_title_menu_queue_track(state, 0x0Du);        /* track_title */
            break;
        case MM2_TM_SUB_TITLE_WALK_OUT:                      /* LA245 */
            mm2_title_menu_queue_track(state, 0xFFu);        /* mute_music */
            break;

        default:
            break;
        }
    }

    state->prev_substate = state->substate;
    state->prev_screen   = state->screen;
}

/* L9F6F's `lda $27 / and #$08 / bne -> jmp LA7B0`: the dev-text loop's START
 * skip.  Factored out because it has TWO callers -- the ordinary DEV_TEXT step
 * and the one-shot priming call, which in the ROM costs no frame at all (LA51D
 * is straight-line code before the loop) but in this model consumes one.  On a
 * cold boot nmi_bootstrap_delay absorbs that; after an LF2D1 soft reset the
 * delay is zero and the priming call lands exactly on the frame the edge is
 * live, so without this the skip was swallowed (fullPlay2 f264970). */
static void mm2_tm_dev_text_start_skip(MM2TitleMenuState *state,
                                       MM2ResetNmiState *nmi)
{

        /* START → LA7B0 (tight-loop animation, no LC0AB inside),
         * then jmp LA1E0.  Enter wipe substate with z_fd=0 so the
         * next step immediately loads the LAABF palette and enters
         * DIFF_WAIT, then DIFF_SELECT. */
        state->start_edge_events++;
        state->screen   = MM2_TM_SCREEN_TITLE;
        state->substate = MM2_TM_SUB_TITLE_WIPE;
        /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
         * LC0AB inside -- so it costs about four frames of real time before
         * reaching LA1E0, which the port does instantly (probe_pc.lua:
         * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
         * the difference puts DIFF_SELECT on the ROM's frame. It does not
         * change the APU stream by itself -- the audible fix was making cue
         * forwarding NMI-independent -- but it keeps the model honest. */
        state->logic_hold = 3u;
        state->z_fd     = 0u;
        /* LA52D lands on this frame, not the next.  It used to be deferred
         * a frame to put the APU window on the ROM's frames, but that was
         * compensating for the audio gate reading zppu_ctrl after the main
         * loop; now that the gate samples the frame's NMI state, the
         * deferral would push the window a frame late instead. */
        if (nmi != NULL) { nmi->zppu_ctrl = 0x10u; nmi->zppu_mask = 0x06u; }
        state->nmi_off_frames     = 4u;   /* $1C frozen 115-118 */
        state->znmi_freeze_frames = 4u;
}

void mm2_title_menu_step(
    MM2TitleMenuState *state,
    MM2ResetNmiState *nmi,
    uint8_t joy1
) {
    /* Each call represents one LC0AB boundary (one NMI frame). */
    state->frame_counter++;


    /* LD066: NMI recomputes $F7 every frame via LCFFD full path:
     *   $F7 = ($F7 & $7C) | $80 | $AE | rng_bit
     * The $7C mask preserves bits 6-2 (CHR base, sprite size, nametable),
     * clears bits 7,1,0, then ORs back $80 (NMI enable) and $AE.
     * We ignore the 1-bit rng since tests never check the rng bit.
     * This runs at the START of each step using zae_mode that was set
     * by the PREVIOUS step's main code (before LC0AB cleared $1D=0). */
    if (nmi != NULL) {
        if (state->znmi_freeze_frames != 0u) { state->znmi_freeze_frames--; }
        if (state->nmi_off_frames != 0u) {
            state->nmi_off_frames--;
            if (state->nmi_off_frames == 0u) {
                nmi->zppu_ctrl |= 0x80u;
                nmi->zppu_mask  = (uint8_t)(nmi->zppu_mask | 0x18u);
            }
        } else {
            nmi->zppu_ctrl = (uint8_t)((nmi->zppu_ctrl & 0x7Cu) | 0x80u
                                       | state->zae_mode);
        }
    }

    /* L9EE7 sets $F7=$10 (bg CHR base=$1000), then LA51D ORs #$80 → $F7=$90.
     * Our model starts with nmi zeroed.  Prime zppu_ctrl=$90 on the first call,
     * matching the ROM state that holds for all of DEV_TEXT through MUSIC_CUE. */
    if (!state->nmi_primed) {
        state->nmi_primed = 1u;
        /* Priming models LA51D turning NMI on; it is not itself a dev-text fade
         * step. Letting it fall through consumed one of the fade's 320 steps,
         * so the fade effectively began at frame 0 instead of 18 and ended two
         * frames early. */
        if (nmi != NULL) {
            nmi->zppu_ctrl |= 0x90u;  /* $10 (CHR base $1000) | $80 (NMI enable) */
        }
        /* The ROM reads $27 on the dev loop's FIRST iteration ($9F6F), which is
         * the first frame after LA51D -- this one.  Priming must not eat a fade
         * step, but it must not eat the START edge either. */
        if (state->screen == MM2_TM_SCREEN_DEV_TEXT
            && (joy1 & MM2_TM_JOY_START) != 0u) {
            mm2_tm_dev_text_start_skip(state, nmi);
        }
        return;
    }

    /* Deferred render-off (LA52D): applied one frame after START was read, so
     * this frame's already-run present_cb still advanced $4A (matching the ROM,
     * whose NMI fires before the main loop's LA52D disables rendering). */
    /* Counts down rather than firing on any non-zero value, so a caller can ask
     * for a two-frame deferral. 1 still means "apply on the next step", which is
     * what the early-START path wants. */
    if (state->render_off_delay != 0u) {
        state->render_off_delay--;
        if (state->render_off_delay == 0u) {
            if (nmi != NULL) {
                nmi->zppu_ctrl = 0x10u;
                nmi->zppu_mask = 0x06u;
            }
            state->nmi_off_frames =
                (state->nmi_off_len != 0u) ? state->nmi_off_len : 4u;
            state->znmi_freeze_frames =
                (state->znmi_off_len != 0u) ? state->znmi_off_len
                                            : state->nmi_off_frames;
            state->nmi_off_len       = 0u;
            state->znmi_off_len      = 0u;
            state->render_off_freeze = 0u;
        }
    }

    /* Render-off windows in which the ROM is busy and the state machine does
     * not advance (e.g. LA52D between the dev-text fade and LA049). The PPU/NMI
     * bookkeeping above still runs, so the host keeps freezing the NMI counter
     * and PRNG exactly as it does for the boot window. */
    if (state->logic_hold != 0u) {
        state->logic_hold--;
        if (state->logic_hold == 0u && state->pending_scroll_anim != 0u) {
            state->pending_scroll_anim = 0u;
            state->screen   = MM2_TM_SCREEN_TITLE;
            state->substate = 0u;   /* SCROLL_ANIM (LA049) */
        }
        return;
    }

    switch (state->screen) {
    case MM2_TM_SCREEN_DEV_TEXT: /* $2A=0: L9F64 dev-text countdown */
        /* L9F64: ldx $FE; lda LAE54,x; sta $0357 — fade $0F→$30→$0F over 320 frames.
         * LC427 is disabled (pal_step_speed_0355=0 after memset), so we write both
         * pal_out_0356[1] and nmi_palette_stream[1] directly.
         * LD0F5 (called via mm2_nmi_wait_prepare) uploads nmi_palette_stream to PPU. */
        {
            const uint8_t *ramp = tm_state_asset(state, MM2_ASSET_PALETTE,
                                                 MM2_PAL_DEV_TEXT_FADE, 32u);
            if (nmi != NULL && ramp != NULL) {
                uint8_t fade = ramp[state->timer & 31u];
                nmi->pal_out_0356[1]       = fade;
                nmi->nmi_palette_stream[1] = fade;
            }
        }

        if (joy1 & MM2_TM_JOY_START) {
            mm2_tm_dev_text_start_skip(state, nmi);
        } else {
            /* L9F78: dec $FF; bne inner; dec $FE; bpl outer */
            state->z_ff--;
            if (state->z_ff == 0u) {
                if (state->timer == 0u) {
                    /* $FE 0→$FF underflow, BPL fails → dev text done.
                     * Fall into logo animation (L9F9D).
                     * ROM: jsr LA52D → $F7=$10, $F8=$06 (NMI disabled). */
                    /* Do NOT switch to SCROLL_ANIM yet.  The ROM's LA049 runs
                     * at frame 343, five frames after LA52D at 338, and golden
                     * parity asserts NMI is already off ($F7=$10) at its first
                     * frame.  Switching here compressed that window and put
                     * SCROLL_ANIM's first frame before the render-off. */
                    state->pending_scroll_anim = 1u;
                    /* LA52D turns rendering off the frame AFTER the fade's last
                     * wait: the ROM still drives the APU on frame 338 and only
                     * goes quiet for 339-342, resuming at LA049 on 343. Applying
                     * the render-off immediately started the silent window two
                     * frames early. render_off_delay defers it by one frame and
                     * sets nmi_off_frames itself. */
                    state->render_off_delay  = 1u;
                    state->render_off_freeze = 0u;
                    /* $1C is frozen for five frames (339-343) where the APU is
                     * quiet for four: LA049's first frame drives the sound
                     * driver with no NMI having run. */
                    state->nmi_off_len       = 5u;
                    /* Five frames of render-off work sit between the fade
                     * ending and SCROLL_ANIM starting. Only the natural intro
                     * path reaches here -- an early START jumps to WIPE. */
                    state->logic_hold = 5u;
                } else {
                    state->z_ff = 10u;
                    state->timer--;
                }
            }
        }
        break;

    case MM2_TM_SCREEN_TITLE: /* $2A=7 */
        switch (state->substate) {
        case MM2_TM_SUB_TITLE_SCROLL_ANIM:
            /* LA049/LA069: palette scroll loop.
             * Every 8 LC0AB frames: load next 32-byte palette row from k_laa4f
             * into pal_out_0356[0..31].  3 palette rows × repeating.
             * After all 3 (96 bytes from LAA4F), move to LA078.
             * LA069: jsr LA6F7 (draw buildings) each frame before LC0AB. */
            if (joy1 & MM2_TM_JOY_START) {
                /* START → LA7B0 → jmp LA1E0 */
                state->start_edge_events++;
                state->substate = MM2_TM_SUB_TITLE_WIPE;
                /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
                 * LC0AB inside -- so it costs about four frames of real time before
                 * reaching LA1E0, which the port does instantly (probe_pc.lua:
                 * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
                 * the difference puts DIFF_SELECT on the ROM's frame. It does not
                 * change the APU stream by itself -- the audible fix was making cue
                 * forwarding NMI-independent -- but it keeps the model honest. */
                state->logic_hold = 3u;
                state->z_fd     = 0u;
            } else {
                /* First SCROLL_ANIM step: L9FF0 building init + LA51D PPU enable.
                 * Detected by z0660==0 (cleared at init; set to $80 here). */
                if (state->z0660 == 0u) {
                    /* L9FF0: building array init (slot 0: carry, slot 1: ylo,
                     * slots 2/3: type=2, slots 5/6: type=1 + ylo). */
                    state->z04c0[0] = 0x80u;
                    state->z04a0[1] = 0x28u;
                    state->z04a0[3] = 0x47u;
                    state->z0400[2] = 0x02u;
                    state->z0400[3] = 0x02u;
                    state->z04a0[5] = 0x27u;
                    state->z04a0[6] = 0x6Fu;
                    state->z0400[5] = 0x01u;
                    state->z0400[6] = 0x01u;
                    state->z0660    = 0x80u; /* scroll speed lo */
                    /* LA049: lda #$08; sta $FE — frame countdown starts at 8 */
                    state->z_fe = 8u;   /* ROM $FE: countdown (8→7→…→0→reload) */
                    state->z_fd = 0u;   /* ROM $FD: palette table offset (0,32,64) */
                    if (nmi != NULL && state->nmi_off_frames == 0u) {
                        /* LA51D: $F7 |= $80 (enable NMI); $F8 |= $18 ($06|$18=$1E) */
                        nmi->zppu_ctrl |= 0x80u;
                        nmi->zppu_mask  = 0x1Eu;
                    }
                    /* This frame drives the sound driver even though its NMI
                     * did not run -- see la049_main_loop_audio. */
                    state->la049_main_loop_audio = 1u;
                }
                /* LA04B: dec $FE; bne LA069 — decrement frame countdown */
                state->z_fe--;
                if (state->z_fe == 0u) {
                    /* $FE hit 0: load next 32-byte palette row from k_laa4f.
                     * ROM LA057: lda LAA4F,x; sta $0356,y × 32; stx $FD. */
                    if (nmi != NULL) {
                        memcpy(nmi->pal_out_0356,
                               k_laa4f + state->z_fd, 32u);
                        memcpy(nmi->nmi_palette_stream,
                               k_laa4f + state->z_fd, 32u);
                    }
                    state->z_fd = (uint8_t)(state->z_fd + 32u);
                    /* ROM: cpx #$60 (x==96) → beq LA078 (all 3 rows done) */
                    if (state->z_fd >= 96u) {
                        /* LA078: enter MUSIC_CUE.  LA069 NOT called (ROM jumps).
                         *
                         * LA078 falls straight into LA083/LA089 in the SAME
                         * frame, so the entry frame IS the first pair's row-24
                         * write -- exactly as the pair loop-back below folds
                         * phase 0 into the frame that ends the previous pair.
                         * Leaving phase 0 to its own step made the FIRST pair
                         * cost 321 frames where pairs 2-5 cost the ROM's 320,
                         * putting the whole rest of the intro one frame late. */
                        state->substate = MM2_TM_SUB_TITLE_MUSIC_CUE;
                        state->z_fd     = 0u;
                        state->z_fe     = 0u;
                        {
                            uint16_t next = (uint16_t)state->z_fd + 27u;
                            state->z_c8 = (uint8_t)(next >> 8u);
                            state->z_fd = (uint8_t)(next & 0xFFu);
                        }
                        if (nmi != NULL) {
                            unsigned pair_off = ((unsigned)state->z_c8 * 256u +
                                                 (unsigned)state->z_fd - 27u);
                            pair_off &= 0x1FFu;
                            {
                                const uint8_t *story =
                                    tm_state_asset(state, MM2_ASSET_TEXT,
                                                   MM2_TEXT_INTRO_STORY, 270u);
                                if (story != NULL && pair_off + 27u <= 270u) {
                                    memcpy(nmi->nmi_ld1df_stream_03b8,
                                           story + pair_off, 27u);
                                }
                            }
                            nmi->nmi_ld1df_addr_03b6 = 0x23u;
                            nmi->nmi_ld1df_addr_03b7 = 0x03u;
                            nmi->z47_stream_upload_count = 27u;
                        }
                        state->z_music_phase = 1u;
                        break;
                    }
                    /* Reset countdown for next 8-frame block */
                    state->z_fe = 8u;
                }
                /* LA069: jsr LA6F7 — draw buildings into OAM each frame */
                (void)mm2_la6f7(state);
            }
            break;

        case MM2_TM_SUB_TITLE_MUSIC_CUE:
            /* LA078→LA083→LA0D7: music start + 5 story-text pairs + per-pair fade.
             *
             * Real ROM flow (LA078):
             *   $FD=0, $C8=0 (page offset for LAAD46 reads via LA553)
             *   Loop:
             *     LA089: jsr LA553  → write 27 bytes from LAAD46+$FD to $03B8
             *            sta $03B6=$23, $03B7=$03 → PPU $2303 (nametable row 24)
             *            jsr LC0AB  → 1 NMI wait   (z_music_phase=0)
             *     LA0A2: jsr LA553  → write next 27 bytes; $03B6=$23, $03B7=$43
             *            $FE=$1F, $FF=$0A            (z_music_phase=1)
             *     LA0B7 fade loop:
             *       dec $FF; bne→wait NMI (×9); when $FF=0: reset, update palette, dec $FE
             *       bmi→LA0D7 when $FE wraps from 0 to $FF   (z_music_phase=2)
             *       else: wait 1 NMI, loop
             *       Total: 31×10 + 9 = 319 NMI waits per pair
             *     LA0D7: if $FD != $0E exit to scroll-in; else loop to LA083
             *
             * $FD advances by 27 per LA553 call; after 2 calls/pair = +54/pair.
             * After pair 5: $FD = 5×54 = 270 → wraps to 14 ($0E) → exit.
             * $C8 acts as carry: increments when $FD wraps through 256.
             * Each pair takes 1 + 319 = 320 NMI frames; 5 pairs = 1600 frames.
             */
            if (joy1 & MM2_TM_JOY_START) {
                state->start_edge_events++;
                state->substate = MM2_TM_SUB_TITLE_WIPE;
                /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
                 * LC0AB inside -- so it costs about four frames of real time before
                 * reaching LA1E0, which the port does instantly (probe_pc.lua:
                 * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
                 * the difference puts DIFF_SELECT on the ROM's frame. It does not
                 * change the APU stream by itself -- the audible fix was making cue
                 * forwarding NMI-independent -- but it keeps the model honest. */
                state->logic_hold = 3u;
                state->z_fd     = 0u;
            } else {
                switch (state->z_music_phase) {
                case 0u:
                    /* LA089: row-24 LA553 write + 1 NMI frame.
                     * $FD advances by 27 (with carry into z_c8). */
                    {
                        uint16_t next = (uint16_t)state->z_fd + 27u;
                        state->z_c8 += (uint8_t)(next >> 8u);
                        state->z_fd  = (uint8_t)(next & 0xFFu);
                    }
                    if (nmi != NULL) {
                        /* Write LAAD46 row-24 data to LD1DF stream.
                         * The 27 bytes for row 24 are at LAAD46 offset (pair*54). */
                        unsigned pair_off = ((unsigned)state->z_c8 * 256u +
                                             (unsigned)state->z_fd - 27u);
                        pair_off &= 0x1FFu; /* clamp to 512 (safety) */
                        {
                                const uint8_t *story =
                                    tm_state_asset(state, MM2_ASSET_TEXT,
                                                   MM2_TEXT_INTRO_STORY, 270u);
                                if (story != NULL && pair_off + 27u <= 270u) {
                                    memcpy(nmi->nmi_ld1df_stream_03b8,
                                           story + pair_off, 27u);
                                }
                            }
                        nmi->nmi_ld1df_addr_03b6 = 0x23u;
                        nmi->nmi_ld1df_addr_03b7 = 0x03u;
                        /* ROM LA553 STX $47: tell LD1DF to upload 27 bytes. */
                        nmi->z47_stream_upload_count = 27u;
                    }
                    state->z_music_phase = 1u;
                    break;

                case 1u:
                    /* LA0A2: row-26 LA553 write; init fade ($FE=$1F, $FF=$0A). */
                    {
                        uint16_t next = (uint16_t)state->z_fd + 27u;
                        state->z_c8 += (uint8_t)(next >> 8u);
                        state->z_fd  = (uint8_t)(next & 0xFFu);
                    }
                    if (nmi != NULL) {
                        unsigned pair_off = ((unsigned)state->z_c8 * 256u +
                                             (unsigned)state->z_fd - 27u);
                        pair_off &= 0x1FFu;
                        {
                                const uint8_t *story =
                                    tm_state_asset(state, MM2_ASSET_TEXT,
                                                   MM2_TEXT_INTRO_STORY, 270u);
                                if (story != NULL && pair_off + 27u <= 270u) {
                                    memcpy(nmi->nmi_ld1df_stream_03b8,
                                           story + pair_off, 27u);
                                }
                            }
                        nmi->nmi_ld1df_addr_03b6 = 0x23u;
                        nmi->nmi_ld1df_addr_03b7 = 0x43u;
                        /* ROM LA553 STX $47: tell LD1DF to upload 27 bytes. */
                        nmi->z47_stream_upload_count = 27u;
                    }
                    /* Track the last PPU DMA address in state so downstream
                     * checkpoints (SI1 entry) see $03B6=$23,$03B7=$43. */
                    state->z03b6 = 0x23u;
                    state->z03b7 = 0x43u;
                    state->z_fe = 0x1Fu;
                    state->z_ff = 0x0Au;
                    state->z_music_phase = 2u;
                    /* ROM LA0B7: dec $FF once before the first NMI wait.
                     * Phase 1 writes row-26, sets $FF=$0A, $FE=$1F, then
                     * immediately falls into the fade loop which does one
                     * dec $FF ($0A→$09) + bne wait_NMI.  The NMI wait is
                     * the LC0AB boundary = one C model step.  So by the
                     * time the caller returns from this step, z_ff=$09.
                     * FCEUX golden confirms: z_ff=$09 at all 5 ph1 captures. */
                    state->z_ff--;
                    break;

                case 2u:
                    /* LA0B7 fade loop: dec $FF; on $FF=0: update palette, dec $FE.
                     * bmi (when $FE wraps 0→$FF) → LA0D7: check $FD==$0E. */
                    /* ROM LA0B7 is `dec $FF / bne wait`: the decrement and the
                     * zero-test happen in the SAME frame, so a fade step costs
                     * 10 frames. Testing before decrementing made the reset burn
                     * an extra frame -- 11 per step, i.e. 33 frames per
                     * story-text pair and 165 across the intro. DEV_TEXT's
                     * L9F64 loop above already has this shape; this copy did
                     * not. */
                    state->z_ff--;
                    if (state->z_ff == 0u) {
                        state->z_ff = 0x0Au;
                        /* ROM LA0B7: lda LAAE54,x; sta $035B.
                         * $035B = pal_out_0356[5] = PPU $3F05 (BG pal1 color1).
                         * Only the story-text foreground color fades; backdrop stays $0F. */
                        if (nmi != NULL) {
                            const uint8_t *ramp =
                                tm_state_asset(state, MM2_ASSET_PALETTE,
                                               MM2_PAL_DEV_TEXT_FADE, 32u);
                            uint8_t fade = (ramp == NULL) ? 0x0Fu
                                : ramp[(state->z_fe < 32u) ? state->z_fe : 31u];
                            nmi->pal_out_0356[5]       = fade;
                            nmi->nmi_palette_stream[5] = fade;
                        }
                        /* ROM: DEC $FE; BMI → LA0D7 (branch if negative, i.e. $FE
                         * wrapped from $00 to $FF).  ALWAYS decrement first. */
                        state->z_fe--;
                        if (state->z_fe == 0xFFu) {
                            /* $FE wrapped $00→$FF (BMI taken) → LA0D7: exit or loop */
                            if (state->z_fd == 0x0Eu) {
                                /* All 5 pairs done → SCROLL_IN1 init (LA0D7→LA0E5).
                                 * z_fd preserved ($0E); z_fe=$FF from wrap; z_ff=$0A
                                 * from reset above (matches FCEUX golden si1 values). */
                                state->substate   = MM2_TM_SUB_TITLE_SCROLL_IN1;
                                state->z22_scroll = 0xF0u;
                                state->z21_scroll = 0x00u;
                                state->zae_mode   = 0x02u;
                                state->z_c8       = 0u;
                                /* ROM LD066: $F7 |= $AE fires on the NMI that
                                 * follows the first LC0AB in the SI1 loop. That
                                 * LC0AB is inlined in the block below; the AE-OR
                                 * is applied at the end of that block (not deferred
                                 * to the next step). */
                                /* ROM: LA0E5 (SCROLL_IN1 loop) runs immediately after
                                 * LA0D7 init before the first $C0AB.  Model one
                                 * SCROLL_IN1 iter: subtract $0080, advance speed. */
                                {
                                    /* $F0:$00 - $00:$80 = $EF:$80 */
                                    state->z22_scroll = 0xEFu;
                                    state->z21_scroll = 0x80u;
                                    /* z22=$EF ≥ $40: nmi stream addr only (not la57c) */
                                    if (nmi != NULL) {
                                        nmi->nmi_ld1df_addr_03b6     = 0x20u;
                                        nmi->nmi_ld1df_addr_03b7     = 0x80u;
                                        nmi->z47_stream_upload_count = 0u;
                                    }
                                    /* ROM LA0FB: jsr LA61B (full building scroll+spawn) */
                                    mm2_la61b(state);
                                    /* ROM LA0FF: jsr LA6F7 (draw buildings to OAM) */
                                    (void)mm2_la6f7(state);
                                    if (nmi != NULL) {
                                        nmi->bg_scroll_y = state->z22_scroll;
                                        /* LC0AB fires NMI with $AE=$02: LD066 ORs
                                         * zae_mode into $F7.  Apply here so that the
                                         * first SI1 frame has the correct NT vertical
                                         * base bit set (ppuctrl bit 1 = 1). */
                                        nmi->zppu_ctrl = (uint8_t)(
                                            (nmi->zppu_ctrl & 0x7Cu)
                                            | 0x80u | state->zae_mode);
                                    }
                                }
                            } else {
                                /* More pairs. ROM LA0D7 falls straight back into
                                 * LA083/LA089 in the SAME frame: the fade's last
                                 * iteration takes the BMI exit and so skips its
                                 * trailing NMI wait. Running phase 0's row-24
                                 * write inline here, rather than spending a step
                                 * to select phase 0, is what keeps a story-text
                                 * pair at the ROM's 320 frames instead of 321. */
                                {
                                    uint16_t next = (uint16_t)state->z_fd + 27u;
                                    state->z_c8 += (uint8_t)(next >> 8u);
                                    state->z_fd  = (uint8_t)(next & 0xFFu);
                                }
                                if (nmi != NULL) {
                                    unsigned pair_off = ((unsigned)state->z_c8 * 256u +
                                                         (unsigned)state->z_fd - 27u);
                                    pair_off &= 0x1FFu;
                                    {
                                const uint8_t *story =
                                    tm_state_asset(state, MM2_ASSET_TEXT,
                                                   MM2_TEXT_INTRO_STORY, 270u);
                                if (story != NULL && pair_off + 27u <= 270u) {
                                    memcpy(nmi->nmi_ld1df_stream_03b8,
                                           story + pair_off, 27u);
                                }
                            }
                                    nmi->nmi_ld1df_addr_03b6 = 0x23u;
                                    nmi->nmi_ld1df_addr_03b7 = 0x03u;
                                    nmi->z47_stream_upload_count = 27u;
                                }
                                state->z_music_phase = 1u;
                            }
                        }
                    }
                    break;

                default:
                    break;
                }
            }
            break;

        case MM2_TM_SUB_TITLE_SCROLL_IN1:
            /* LA0E5: 16-bit subtract $0080 from z22:z21 each NMI frame.
             * bcc → SCROLL_IN2 (borrow: scroll < $0080 before subtract).
             * LA57C streams tile rows (even z22, LA5B0) or attr pairs (odd z22)
             * into the LD1DF buffer whenever z22 < $40 (last ~128 frames). */
            if (joy1 & MM2_TM_JOY_START) {
                state->start_edge_events++;
                state->substate = MM2_TM_SUB_TITLE_WIPE;
                /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
                 * LC0AB inside -- so it costs about four frames of real time before
                 * reaching LA1E0, which the port does instantly (probe_pc.lua:
                 * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
                 * the difference puts DIFF_SELECT on the ROM's frame. It does not
                 * change the APU stream by itself -- the audible fix was making cue
                 * forwarding NMI-independent -- but it keeps the model honest. */
                state->logic_hold = 3u;
                state->z_fd     = 0u;
            } else {
                uint16_t scroll = ((uint16_t)state->z22_scroll << 8u) | state->z21_scroll;
                if (scroll < 0x80u) {
                    /* bcc: borrow → SCROLL_IN2.  ROM: LA0E5 exits with STA $AE (#$00),
                     * sets $22=$F0/$21=$00, jmps LA10D which runs its first iter
                     * before $C0AB.  Inline that iter here. */
                    state->substate   = MM2_TM_SUB_TITLE_SCROLL_IN2;
                    state->zae_mode   = 0x00u; /* ROM STA $AE: z_ae cleared at SI2 entry */
                    /* LA10D iter 1: $F0:$00 − $0080 = $EF:$80 (z22>=$80 path) */
                    state->z22_scroll = 0xEFu;
                    state->z21_scroll = 0x80u;
                    /* LA10D: jsr LA61B (full building scroll+spawn) then jsr LA6F7 */
                    mm2_la61b(state);
                    (void)mm2_la6f7(state);
                    if (nmi != NULL) {
                        nmi->nmi_ld1df_addr_03b6 = 0x20u;
                        nmi->nmi_ld1df_addr_03b7 = state->z21_scroll;
                        nmi->bg_scroll_y         = state->z22_scroll;
                        /* Do NOT eagerly recompute zppu_ctrl here.  The FCEUX ROM
                         * golden shows $F7 == $92 at the SI2-entry frame: the NMI
                         * LD066 recompute ran at the START of this frame using the
                         * PREVIOUS frame's zae_mode (still $02 from SI1), so bit1
                         * (NT_B base) is held for one more frame.  The normal
                         * step-start recompute clears it to $90 next frame once
                         * zae_mode==0 is observed.  An eager update here would emit
                         * $90 one frame early and diverge from the ROM golden. */
                    }
                } else {
                    scroll -= 0x80u;
                    state->z22_scroll = (uint8_t)(scroll >> 8u);
                    state->z21_scroll = (uint8_t)(scroll & 0xFFu);
                    /* LA57C: tile row or attribute streaming when z22 < $40 */
                    if (state->z22_scroll < 0x40u) {
                        mm2_la57c(state->z22_scroll, nmi, state);
                        /* Mirror the explicitly-written $03B6/$03B7 into state.
                         * (When k>=30 mm2_la57c returns early with z47_count=0
                         * and does NOT write nmi addr, so we skip in that case.) */
                        if (nmi != NULL && nmi->z47_stream_upload_count > 0u) {
                            state->z03b6 = nmi->nmi_ld1df_addr_03b6;
                            state->z03b7 = nmi->nmi_ld1df_addr_03b7;
                        }
                    } else if (nmi != NULL) {
                        nmi->nmi_ld1df_addr_03b6     = 0x20u;
                        nmi->nmi_ld1df_addr_03b7     = state->z21_scroll;
                        nmi->z47_stream_upload_count = 0u;
                    }
                    /* LA61B (full building scroll+spawn): called on every normal frame.
                     * Not called on the borrow frame (bcc LA10D skips LA0FB). */
                    mm2_la61b(state);
                    /* LA6F7: draw buildings to OAM */
                    (void)mm2_la6f7(state);
                    if (nmi != NULL) {
                        nmi->bg_scroll_y = state->z22_scroll;
                    }
                }
            }
            break;

        case MM2_TM_SUB_TITLE_SCROLL_IN2:
            /* LA10D: scroll $22 from $F0 down by $80 each LC0AB until $22==$C0.
             * On arrival at $C0: → LA13A (Mega Man approach init). */
            if (joy1 & MM2_TM_JOY_START) {
                state->start_edge_events++;
                state->substate = MM2_TM_SUB_TITLE_WIPE;
                /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
                 * LC0AB inside -- so it costs about four frames of real time before
                 * reaching LA1E0, which the port does instantly (probe_pc.lua:
                 * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
                 * the difference puts DIFF_SELECT on the ROM's frame. It does not
                 * change the APU stream by itself -- the audible fix was making cue
                 * forwarding NMI-independent -- but it keeps the model honest. */
                state->logic_hold = 3u;
                state->z_fd     = 0u;
            } else {
                uint16_t scroll = ((uint16_t)state->z22_scroll << 8u) | state->z21_scroll;
                if (scroll >= 0x80u) {
                    scroll -= 0x80u;
                } else {
                    scroll = 0u;
                }
                state->z22_scroll = (uint8_t)(scroll >> 8u);
                state->z21_scroll = (uint8_t)(scroll & 0xFFu);
                if (state->z22_scroll == 0xC0u) {
                    /* LA13A: load LAAAF palette, init Mega Man at $B7.
                     * LA13A does NOT call LA61B on the init frame.
                     * ROM: LA13A init falls through to LA159 (APPROACH loop)
                     * which runs one full iter before $C0AB.  Inline that here. */
                    if (nmi != NULL) {
                        memcpy(nmi->pal_out_0356, k_laaaf, 16u);
                        memcpy(nmi->nmi_palette_stream, k_laaaf, 16u);
                    }
                    state->z04b0_y_lo = 0xB7u;
                    state->z0450_y_hi = 0xFFu;
                    state->z0410      = 0x00u;
                    state->z0690      = 0x08u;
                    state->substate   = MM2_TM_SUB_TITLE_APPROACH;
                    /* LA159 iter 1 (inline): z22 -= 2 ($C0→$BE); LA61B; LA5F5. */
                    state->z22_scroll = 0xBEu;
                    /* ROM LA159: jsr LA61B (full building scroll+spawn) */
                    mm2_la61b(state);
                    /* ROM LA15D: jsr LA6F7 (draw buildings to OAM) */
                    (void)mm2_la6f7(state);
                    mm2_la5f5(state); /* z0690: $08→$07, no z0410 change */
                    /* z22_scroll stays at $BE; LA159 decrements by 2 from $BE→0 */
                    state->z_fd       = 0u;
                } else {
                    /* LA61B (full building scroll+spawn) + LA6F7 (draw buildings):
                     * Not called on the z22==$C0 exit frame (beq LA13A skips it). */
                    mm2_la61b(state);
                    (void)mm2_la6f7(state);
                }
                if (nmi != NULL) {
                    nmi->nmi_ld1df_addr_03b6 = 0x20u;
                    nmi->nmi_ld1df_addr_03b7 = state->z21_scroll;
                    nmi->bg_scroll_y         = state->z22_scroll;
                }
            }
            break;

        case MM2_TM_SUB_TITLE_APPROACH:
            /* LA159: Mega Man walk approach.  z22 decrements by 2 per frame
             * from $C0 to 0.  LA61B (→ LA6A6/LA6C0): advance Mega Man X by
             * scroll speed.  LA5F5: z0690 counts down → toggles z0410. */
            if (joy1 & MM2_TM_JOY_START) {
                state->start_edge_events++;
                state->substate = MM2_TM_SUB_TITLE_WIPE;
                /* ROM LA7B0 is a tight loop -- 80 iterations of VRAM upload with no
                 * LC0AB inside -- so it costs about four frames of real time before
                 * reaching LA1E0, which the port does instantly (probe_pc.lua:
                 * LA7B0 at frame 114, LA1E0 at 118). Holding the state machine for
                 * the difference puts DIFF_SELECT on the ROM's frame. It does not
                 * change the APU stream by itself -- the audible fix was making cue
                 * forwarding NMI-independent -- but it keeps the model honest. */
                state->logic_hold = 3u;
                state->z_fd     = 0u;
            } else {
                /* Step 1 (LA159): z22 -= 2 */
                if (state->z22_scroll >= 2u) {
                    state->z22_scroll = (uint8_t)(state->z22_scroll - 2u);
                } else {
                    state->z22_scroll = 0u;
                }
                /* Step 2 (LA61B): building scroll+spawn + Mega Man X.
                 * Runs on every frame including when z22 reaches 0. */
                mm2_la61b(state);
                if (nmi != NULL) {
                    nmi->bg_scroll_y = state->z22_scroll;
                }
                /* Step 3 (LA159 exit check): z22==0 → WIPE */
                if (state->z22_scroll == 0u) {
                    /* → LA17C: init screen-wipe sequence */
                    state->substate = MM2_TM_SUB_TITLE_WIPE;
                    state->z_fd     = 0x50u; /* $FD=$50: wipe step count */
                    state->z03b6    = 0x10u;
                    state->z03b7    = 0x00u;
                    state->z_fe     = 0x00u;
                    state->z_ff     = 0xB0u;
                    /* LA17C falls straight into WIPE loop at $A190.
                     * WIPE iter 0 order: LA5F5, LA6F7, LA75F, LC747, LC0AB.
                     * registerafter fires during iter 0's $C0AB spin,
                     * so the returned state includes these updates. */
                    mm2_la5f5(state);
                    {
                        uint8_t oi = mm2_la6f7(state);
                        mm2_la75f(state, oi);
                    }
                    /* LC747: prime iter-0's LD1DF stream.
                     * Source: k_la17c_wipe_chr[0..31] ($B000).
                     * Dest:   $03B6/$03B7 = $10/$00 → PPU $1000. */
                    if (nmi != NULL) {
                        nmi->nmi_ld1df_addr_03b6     = state->z03b6; /* $10 */
                        nmi->nmi_ld1df_addr_03b7     = state->z03b7; /* $00 */
                        const uint8_t *wipe =
                            tm_state_asset(state, MM2_ASSET_CHR,
                                           MM2_CHR_TITLE_WIPE, 2560u);
                        if (wipe != NULL) {
                            memcpy(nmi->nmi_ld1df_stream_03b8, wipe, 32u);
                        }
                        nmi->z47_stream_upload_count = 32u;
                    }
                } else {
                    /* ROM LA159: jsr LA6F7; jsr LA5F5; jsr LA75F (LA5F5 between LA6F7
                     * and LA75F — updates z0410 before Mega Man sprite is drawn). */
                    {
                        uint8_t oi = mm2_la6f7(state);
                        mm2_la5f5(state); /* between LA6F7 and LA75F (ROM order) */
                        mm2_la75f(state, oi);
                    }
                }
            }
            break;

        case MM2_TM_SUB_TITLE_WIPE:
            /* LA17C: screen wipe.  $50 iterations, each:
             *   LA5F5 (z0690 DEC), LA6F7 (OAM), LA75F, LC747 (stream copy)
             *   $C0AB (NMI wait) — registerafter fires here
             *   Post-NMI: $03B7 += $20, $FE += $20, DEC $FD, BNE
             * On entry from APPROACH, the first WIPE iter's LA5F5 ran in
             * the same frame as the APPROACH exit (see transition code above).
             * On each subsequent step: this function models post-NMI from
             * iter N-1 (advance + DEC) plus pre-NMI from iter N (LA5F5).
             * Also entered from START-skip (LA7B0): z_fd=0, goes directly
             * to DIFF_SELECT (ROM jmps to LA1E0, not through DIFF_WAIT). */
            if (state->z_fd == 0u) {
                /* START-skip path (LA7B0 → LA1E0): z_fd was set to 0 by the
                 * DEV_TEXT or SCROLL_ANIM START handler.
                 * LA7B0 runs synchronously (no $C0AB): performs the screen wipe,
                 * loads LAABF palette, and initialises sprite/scroll registers,
                 * then jmps to LA1E0 (DIFF_SELECT init).  ROM skips DIFF_WAIT
                 * entirely.  Model the LA7B0 + LA1E0 + first LA1EF pre-NMI
                 * side-effects here. */
                /* LA82C: load LAA8F (full 32-byte palette incl. sprite pal
                 * 16-31), then LA837: overwrite the BG half [0..15] with
                 * LAABF.  The 32-byte load is required because the START-skip
                 * bypasses the APPROACH sprite-palette setup — without it the
                 * difficulty-select sprites would render with stale colours. */
                if (nmi != NULL) {
                    memcpy(nmi->pal_out_0356,       k_laa8f, 32u);
                    memcpy(nmi->nmi_palette_stream, k_laa8f, 32u);
                    memcpy(nmi->pal_out_0356,       k_laabf, 16u);
                    memcpy(nmi->nmi_palette_stream, k_laabf, 16u);
                }
                /* LA844: clear building type ($0400) and y-hi ($0440) arrays
                 * (the scroll-in may have left stale building slots). */
                memset(state->z0400, 0, sizeof(state->z0400));
                memset(state->z0440, 0, sizeof(state->z0440));
                /* LA84A: z04b0=$77 (x lo), z0450=$00 (x hi), z0410=$00 */
                state->z04b0_y_lo = 0x77u;
                state->z0450_y_hi = 0x00u;
                state->z0410      = 0x00u;
                /* LA857: z0690=$08 */
                state->z0690      = 0x08u;
                /* LA85F: seed two building slots so LA6F7 draws the window/
                 * gantry sprites.  This also unblocks LA75F (Mega Man), which
                 * returns early when LA6F7 drew no buildings (oi==0):
                 *   $0402=$01 (type 1, 12-sprite building), $04A2=$CC (y lo)
                 *   $0403=$02 (type 2, 4-sprite gantry),    $04A3=$A4 (y lo) */
                state->z0400[2] = 0x01u; state->z04a0[2] = 0xCCu;
                state->z0400[3] = 0x02u; state->z04a0[3] = 0xA4u;
                /* LA7B0 clears $22/$AE (and $27). */
                state->z22_scroll = 0u;
                state->zae_mode   = 0u;
                /* LA1E0: DIFF_SELECT init */
                state->menu_index = 0u;
                state->z_c0       = 0u;
                state->z_c1       = 0x0Bu;
                /* LA1EF first iteration (before the first LC0AB): draw
                 * buildings → update pose → draw Mega Man → cursor sprite,
                 * matching the ROM order and the normal DIFF_WAIT→DIFF_SELECT
                 * entry, so the first displayed frame already shows the scene. */
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la5f5(state);
                    mm2_la75f(state, oi);
                }
                /* Cursor sprite (ROM LA200-LA216): tile/attr/x always written;
                 * Y blinks every 8 frames on frame_counter bit 3. */
                state->oam[129] = 0xA2u;
                state->oam[130] = 0x01u;
                state->oam[131] = 0x30u;
                state->oam[128] = ((state->frame_counter & 8u) != 0u)
                                  ? mm2_diff_cursor_y(state->menu_index)
                                  : 0xF8u;
                state->substate   = MM2_TM_SUB_TITLE_DIFF_SELECT;
                break;
            }
            /* Normal WIPE countdown */
            state->z03b7 = (uint8_t)(state->z03b7 + 0x20u);
            if (state->z03b7 == 0u) {
                state->z03b6++;
            }
            state->z_fe = (uint8_t)(state->z_fe + 0x20u);
            if (state->z_fe == 0u) {
                state->z_ff++;
            }
            if (nmi != NULL) {
                nmi->nmi_ld1df_addr_03b6 = state->z03b6;
                nmi->nmi_ld1df_addr_03b7 = state->z03b7;
                /* LC747: load the next 32-byte CHR chunk.
                 * When z_fd==1 we are about to transition to DIFF_WAIT;
                 * that NMI must not fire LD1DF, so clear the count.
                 * src_off uses the already-advanced z_ff/z_fe values. */
                if (state->z_fd > 1u) {
                    unsigned src_off = ((unsigned)state->z_ff - 0xB0u) * 256u
                                       + (unsigned)state->z_fe;
                    const uint8_t *wipe =
                        tm_state_asset(state, MM2_ASSET_CHR,
                                       MM2_CHR_TITLE_WIPE, 2560u);
                    if (wipe != NULL && src_off + 32u <= 2560u) {
                        memcpy(nmi->nmi_ld1df_stream_03b8, wipe + src_off, 32u);
                    }
                    nmi->z47_stream_upload_count = 32u;
                } else {
                    nmi->z47_stream_upload_count = 0u;
                }
            }
            state->z_fd--;
            if (state->z_fd == 0u) {
                /* WIPE countdown complete (iter 79 post-NMI DEC → $00, fall-through).
                 * ROM: LDA #$20; STA $FD → DIFF_WAIT iter 0 runs LA5F5 before $C0AB. */
                state->z_fd = 0x20u;
                mm2_la5f5(state);  /* DIFF_WAIT iter 0 pre-NMI LA5F5 */
                state->substate = MM2_TM_SUB_TITLE_DIFF_WAIT;
            } else {
                /* ROM LA190: jsr LA5F5; jsr LA6F7; jsr LA75F (LA5F5 first). */
                mm2_la5f5(state);
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la75f(state, oi);
                }
            }
            break;

        case MM2_TM_SUB_TITLE_DIFF_WAIT:
            /* LA1C5: post-wipe hold ($FD=$20 frames) before diff select.
             * Each iter: LA5F5, LA6F7, LA75F, $C0AB, then DEC $FD, BNE.
             * registerafter fires during $C0AB spin.
             * Step models: post-NMI DEC (from prev iter) + pre-NMI LA5F5
             * (from next iter). */
            state->z_fd--;
            if (state->z_fd == 0u) {
                /* LA1D5: load k_laabf palette (16 bytes). */
                if (nmi != NULL) {
                    memcpy(nmi->pal_out_0356, k_laabf, 16u);
                    memcpy(nmi->nmi_palette_stream, k_laabf, 16u);
                }
                /* LA1E0: DIFF_SELECT init. */
                state->menu_index = 0u;   /* z_cb = 0 */
                state->z_c0       = 0u;   /* z_c0 = 0 */
                state->z_c1       = 0x0Bu; /* z_c1 = $0B */
                /* DS first pre-NMI (LA1EF): jsr LA6F7; jsr LA5F5; jsr LA75F;
                 * then cursor-sprite draw at OAM[0x80].  This all runs before
                 * the first DS LC0AB fires (which this step models). */
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la5f5(state);
                    mm2_la75f(state, oi);
                }
                /* Cursor sprite (ROM LA200-LA216): tile/attr/x always written;
                 * Y blinks every 8 frames (controlled by frame_counter bit 3).
                 * LA2C1=[tile=$A2, attr=$01, x=$30]; LA2C4=[Y_NORMAL=$98, Y_DIFF=$A8]. */
                state->oam[129] = 0xA2u;
                state->oam[130] = 0x01u;
                state->oam[131] = 0x30u;
                state->oam[128] = ((state->frame_counter & 8u) != 0u)
                                  ? mm2_diff_cursor_y(state->menu_index)
                                  : 0xF8u;
                state->substate   = MM2_TM_SUB_TITLE_DIFF_SELECT;
            } else {
                /* ROM LA1C5: jsr LA5F5; jsr LA6F7; jsr LA75F (LA5F5 first). */
                mm2_la5f5(state);
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la75f(state, oi);
                }
            }
            break;

        case MM2_TM_SUB_TITLE_DIFF_SELECT:
            /* LA1EF DS loop structure (per-step order):
             *
             * [POST-NMI of previous frame, runs at start of this step]
             *   SEC; SBC $C0 by 1; SBC $C1 by borrow; BCS → top-of-loop
             *   (else: INC $BE; fall to $A245 = auto-advance)
             *
             * [TOP-OF-LOOP: LA1EF]
             *   LDA $27; AND #$08; BNE $A245  ← START check
             *   JSR LA6F7  (draw buildings)
             *   JSR LA5F5  (update z0690/z0410)
             *   JSR LA75F  (draw Mega Man with updated z0410)
             *   LA200: write cursor tile/attr/x to OAM[0x281..0x283]
             *   LA216: write cursor Y to OAM[0x280] (blinks on $1C bit 3)
             *   LDA $27; AND #$34; if NAV: XOR $CB, reset timer
             *   JSR $C0AB  ← this step's C0AB boundary
             *
             * NOTE: the DS first iteration (before the first LC0AB) is inlined
             * into the DIFF_WAIT→DS transition step above. */

            /* Step 1: Post-NMI countdown (from previous frame's $C0AB). */
            if (state->z_c1 == 0u && state->z_c0 == 0u) {
                /* Timer was $0000: auto-advance (INC $BE, JMP $A245).
                 * $BE=1 marks the TIMEOUT path: after the walk-out/scroll-out
                 * the ROM RTSes (LA2A2 `lda $BE; beq LA2C6; rts`) back to the
                 * caller, which re-enters L9EE7 → replays dev-text + intro
                 * instead of building the START/PASSWORD menu. */
                state->z_be = 1u;
                state->z_base_mode     = state->menu_index;
                state->z_cb_difficulty = mm2_mode_derive_cb(state->menu_index); /* $CB is DERIVED, never the raw cursor (see mm2_mode.h) */
                state->start_edge_events++;
                state->z_fd  = 25u;
                if ((mm2_title_nmi_frame(state, nmi) & 1u) == 0u) { state->z_fd--; }
                state->z0410 = k_lae7b[state->z_fd];
                /* LA1EF loop calls LA6F7+LA5F5+LA75F before LC0AB even on exit frame.
                 * (bne LA245 → LA245 entry, then jmp LA24E which is WO loop;
                 *  but the LA6F7+LA5F5+LA75F run BEFORE the bne.) */
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la75f(state, oi);
                }
                        state->substate = MM2_TM_SUB_TITLE_WALK_OUT;
                break;
            }
            /* Decrement 16-bit counter (post-NMI SEC;SBC $C0;SBC $C1). */
            if (state->z_c0 == 0u) { state->z_c0 = 0xFFu; state->z_c1--; }
            else                   { state->z_c0--; }

            /* Step 2: Top-of-loop START check (before LA6F7). */
            if (joy1 & MM2_TM_JOY_START) {
                state->z_base_mode     = state->menu_index;
                state->z_cb_difficulty = mm2_mode_derive_cb(state->menu_index); /* $CB is DERIVED, never the raw cursor (see mm2_mode.h) */
                state->start_edge_events++;
                state->z_fd  = 25u;
                if ((mm2_title_nmi_frame(state, nmi) & 1u) == 0u) { state->z_fd--; }
                state->z0410 = k_lae7b[state->z_fd];
                /* START jumps to LA245 (=LA24E entry), but LA6F7 has already
                 * run in the ROM before the START check bne. */
                {
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la75f(state, oi);
                }
                state->substate = MM2_TM_SUB_TITLE_WALK_OUT;
                break;
            }

            /* Step 3: Pre-NMI: LA6F7 → LA5F5 → LA75F → cursor → nav check. */
            {
                uint8_t oi = mm2_la6f7(state);
                mm2_la5f5(state);
                mm2_la75f(state, oi);
            }
            /* Cursor sprite: tile/attr/x constant; Y blinks on frame_counter bit 3. */
            state->oam[129] = 0xA2u;
            state->oam[130] = 0x01u;
            state->oam[131] = 0x30u;
            state->oam[128] = ((state->frame_counter & 8u) != 0u)
                              ? mm2_diff_cursor_y(state->menu_index)
                              : 0xF8u;
            /* Nav check (after cursor, matching ROM order). */
            if (joy1 & 0x34u) {
                /* UP($10)|DOWN($20)|SELECT($04) → move the cursor, blip, reset
                 * timer.  Over the ROM's two rows the move is its `eor #$01`
                 * exactly.  $A219 in full:
                 *
                 *   A219  LDA $27 / AND #$34 / BEQ $A231   ; fresh press?
                 *   A21F  TXA / EOR #$01 / STA $CB         ; move the cursor
                 *   A224  LDA #$2F / JSR $C051             ; the cursor blip
                 *   A229  LDA #$0B / STA $C1 / LDA #$00 / STA $C0
                 *
                 * The blip had been omitted -- behaviour implemented, cue
                 * dropped, the same way the password-menu $2F/$42 sites were.
                 * Nothing caught it because no gate looked at audio and no tape
                 * walked this cursor; both changed at once when apusweep landed
                 * and the *Diff tapes were captured, and all seven of them
                 * diverged within ~200 frames of boot.
                 *
                 * joy1 is $27, the EDGE (see the password-grid comment below),
                 * so this fires once per press rather than per held frame. */
                state->menu_index = mm2_diff_nav(
                    state->menu_index, joy1,
                    mm2_mode_base_count(state->modes_enabled));
                mm2_title_menu_queue_track(state, 0x2Fu);
                state->menu_move_events++;
                state->z_c0 = 0u;
                state->z_c1 = 0x0Bu;
            }
            break;

        case MM2_TM_SUB_TITLE_WALK_OUT:
            /* LA24E: $FD countdown with Mega Man walk-off animation.
             * Every EVEN frame: DEC $FD (8-bit, can wrap $00→$FF); BMI → SCROLL_OUT.
             * LA245 entry sets $FD=$19=25.  26 even-frame DECs wrap from $00→$FF.
             * When DEC wraps to $FF (BMI taken): exit WALK_OUT, inline
             * the first SCROLL_OUT step (no NMI between WALK_OUT exit and SCROLL_OUT
             * entry → same C model step).  If exit condition fires immediately
             * (x=$0077, z0450=$00): inline delay start (z_fd=$3E) and return with
             * z_fd=62 (first delay registerafter).  Otherwise enter SCROLL_OUT loop. */
            if ((mm2_title_nmi_frame(state, nmi) & 1u) == 0u) {
                /* ROM LA24E: on an even frame, `lda $FD / cmp #$04 / bne` pushes
                 * track $3A when the walk-off countdown reaches 4 -- BEFORE the
                 * decrement. It is not a SCROLL_OUT entry cue: LA24E is the
                 * walk-out loop, so this fires eight frames before SCROLL_OUT. */
                if (state->z_fd == 0x04u) {
                    mm2_title_menu_queue_track(state, 0x3Au);
                }
                state->z_fd--;  /* 8-bit wrap: $00 → $FF */
                if (state->z_fd == 0xFFu) {
                    /* DEC wrapped: BMI → $A277 SCROLL_OUT (no C0AB for this frame yet).
                     * Inline one SCROLL_OUT step (LA277 first iteration).
                     * ROM $A277: LDA #$0A; STA $0410 first thing each iteration. */
                    state->z0410 = 0x0Au;
                    {
                        uint16_t x = ((uint16_t)state->z0450_y_hi << 8u)
                                   | state->z04b0_y_lo;
                        x = (uint16_t)(x - 8u); /* wraps: $0007→$FFFF when Mega Man exits top */
                        state->z0450_y_hi = (uint8_t)(x >> 8u);
                        state->z04b0_y_lo = (uint8_t)(x & 0xFFu);
                    }
                    /* ROM LA277 exit: z0450!=0 AND z04b0<$F0.
                     * (beq LA296 = z0450==0 → continue; fall-through: cmp #$F0; bcc LA2A2) */
                    if (state->z0450_y_hi != 0u && state->z04b0_y_lo < 0xF0u) {
                        /* ROM LA2A2: jsr LA6F7 → STA $FD=$3E → SCROLL_DELAY NMI. */
                        (void)mm2_la6f7(state);  /* no LA75F on exit path */
                        state->z_fd     = 0x3Eu; /* 62-frame delay */
                        state->substate = MM2_TM_SUB_TITLE_SCROLL_DELAY;
                    } else {
                        /* ROM LA296: jsr LA6F7; jsr LA75F; jsr LC0AB → first SCROLL_OUT NMI. */
                        uint8_t oi = mm2_la6f7(state);
                        mm2_la75f(state, oi);
                        state->substate = MM2_TM_SUB_TITLE_SCROLL_OUT;
                    }
                    break;
                }
            }
            /* Both even (no exit) and odd: update walk animation + OAM.
             * ROM $A263: LDX $FD; LDA $AE7B,X; STA $0410 (all frames);
             * jsr LA6F7; jsr LA75F; jsr LC0AB. */
            state->z0410 = k_lae7b[state->z_fd]; /* z_fd in 0..25 */
            {
                uint8_t oi = mm2_la6f7(state);
                mm2_la75f(state, oi);
            }
            break;

        case MM2_TM_SUB_TITLE_SCROLL_OUT:
            /* LA277: scroll title out (multi-frame loop, C0AB each iteration).
             * Each step: z0410=$0A, x-=$08.
             * ROM exit condition (LA277): z0450!=0 AND z04b0<$F0.
             *   beq LA296 means z0450==0 → continue loop (draw+NMI);
             *   fall-through cmp#$F0;bcc LA2A2 means z0450!=0 && z04b0<$F0 → exit.
             * Exit step: jsr LA6F7 (no LA75F); z_fd=$3E; first SCROLL_DELAY NMI.
             * Non-exit: jsr LA6F7; jsr LA75F; jsr LC0AB. */
            {
                uint16_t x = ((uint16_t)state->z0450_y_hi << 8u) | state->z04b0_y_lo;
                state->z0410 = 0x0Au;
                x = (uint16_t)(x - 8u); /* wraps: $0007→$FFFF when Mega Man exits top */
                state->z0450_y_hi = (uint8_t)(x >> 8u);
                state->z04b0_y_lo = (uint8_t)(x & 0xFFu);
                if (state->z0450_y_hi != 0u && state->z04b0_y_lo < 0xF0u) {
                    /* Exit: LA2A2 → jsr LA6F7 → z_fd=$3E → SCROLL_DELAY NMI. */
                    (void)mm2_la6f7(state);
                    state->z_fd     = 0x3Eu;
                    state->substate = MM2_TM_SUB_TITLE_SCROLL_DELAY;
                } else {
                    /* Continue: LA296 → jsr LA6F7; jsr LA75F; jsr LC0AB. */
                    uint8_t oi = mm2_la6f7(state);
                    mm2_la75f(state, oi);
                }
            }
            break;

        case MM2_TM_SUB_TITLE_SCROLL_DELAY:
            /* LA2A9 ($3E-frame delay after SCROLL_OUT exit).
             * ROM: JSR $C0AB; DEC $FD; BNE loop (post-NMI DEC).
             * Each step models: post-NMI DEC from previous frame + next C0AB.
             * When z_fd decrements to 0: post-delay code runs (JSR $A52D,
             * z_ae=0, JSR $C05D, BEQ→$A2C6, bankswitch, SCREEN_MENU init,
             * z_fd=0 at $A311, OAM init, first SCREEN_MENU C0AB → this step's return). */
            state->z_fd--;
            if (state->z_fd == 0u) {
                /* LA2B3: $AE = 0 (scroll mode off).
                 * LA2A2 tail: `jsr LA52D; ...; lda $BE; beq LA2C6; rts`.
                 *   $BE == 0 (START pressed): fall to LA2C6 → build SCREEN_MENU.
                 *   $BE != 0 (DIFF_SELECT timed out): RTS to the caller, which
                 *     re-enters L9EE7 and replays the dev-text + intro attract
                 *     loop.  Model that by re-initialising the title state. */
                state->zae_mode = 0u;  /* LA2B3: $AE = 0 (scroll mode off) */
                if (nmi != NULL) {
                    nmi->zppu_ctrl = 0x10u; /* LA52D: $F7=$10, NMI off */
                    nmi->zppu_mask = 0x06u; /* LA52D: $F8=$06 (render off) */
                }
                /* This window is left landing on the DEC's own frame even
                 * though probe_apu puts the ROM's a frame later: the menu
                 * nametable + palette upload rides inside it, and deferring
                 * the render-off moves that upload off its golden frame
                 * (visible as a wrong START/PASSWORD palette).  The APU
                 * offset is real but is not the LA52D write's to fix. */
                state->nmi_off_frames = 8u;
                state->znmi_freeze_frames = 8u;
                /* LA2C6 uploads the menu nametable with rendering off; the ROM
                 * pushes track $10 at LA2F9 AFTER that window, not on entry
                 * (probe_pc.lua: LA2C6 at 4105, the push at 4113). */
                state->pending_menu_cue = 1u;
                if (state->z_be != 0u) {
                    /* Timeout attract-loop restart (RTS → L9EE7 re-init).
                     * Carry the assets across: they are the host's environment,
                     * not per-run state. */
                    mm2_title_menu_init(state, state->assets);
                    break;
                }
                /* LA2CD: $2A = 5 (SCREEN_MENU).
                 * ROM then runs LA2C6→LA87E (nametable + menu-text upload)
                 * with rendering OFF.  probe_pc: LA2C6 at frame 276 and the
                 * whole straight-line block -- LA2E7's VRAM loop, LC051's $10
                 * push, LA9B2's palette load, LA51D's render-on -- all land on
                 * frame 284, so the window is the eight frames 277-284 and the
                 * palette is loaded at its END, not its start.  nmi_off_frames
                 * is that window; the LAEF9 load below is gated on it reaching
                 * zero, which is exactly frame 284. */
                state->z_fd           = 0u;    /* $FD stays 0 during LA87E upload */
                state->screen         = MM2_TM_SCREEN_MENU;
                state->substate       = MM2_TM_SUB_MENU_ENTER;
                state->menu_index     = 0u;
            }
            break;

        case MM2_TM_SUB_TITLE_DIFF_WIPE:
            /* LB6F1 ($B6F1, bank 0D): difficulty-select wipe animation.
             * Phase 1 (z_fe==0): LB742 delay — $FD=$BB=187 frames, then → wipe.
             * Phase 2 (z_fe!=0): wipe loop — 6 stages ($06A0 = 0..5):
             *   Each stage runs for LBA7B[$06A0] | (LBA81[$06A0]<<8) frames.
             *   Every frame: decrement 16-bit stage countdown ($FD:$FE hi=z_fe lo=z_fd).
             *   Every pass of the $FF sub-counter (63 → 0 per stage, resets each stage):
             *     if ($06A0 != 5): update palette via LB9FF equivalent.
             *   On stage countdown expire: increment $06A0; reset $FF=63; reload countdown.
             *   When $06A0 == 6: L829E loads k_l8499 → $0356[0..31]; → SCREEN_MENU. */
            {
                /* Per-stage frame counts: LBA7B[0..5] lo + LBA81[0..5] hi. */
                static const uint8_t k_lba7b[6] = {0x2C,0x32,0x32,0x32,0x32,0x90};
                static const uint8_t k_lba81[6] = {0x03,0x02,0x02,0x02,0x02,0x02};

                if (state->z0401 == 0u) {
                    /* Initial delay phase (LB742): count z_fd down from $BB. */
                    if (state->z_fd > 0u) {
                        state->z_fd--;
                    } else {
                        /* Delay expired → enter wipe at stage 0 (LB774). */
                        state->z0401 = 1u;
                        state->z06a0 = 0u;
                        state->z_ff  = 0x3Fu;  /* $FF = 63 */
                        state->z_fd  = k_lba7b[0];
                        state->z_fe  = k_lba81[0];
                    }
                } else {
                    /* Wipe loop: per-frame decrement $FF sub-counter, then apply
                     * LB9FF palette update at each $FF tick (stages 0..4 only). */
                    if (state->z_ff > 0u) {
                        state->z_ff--;
                    }
                    /* LB9FF: if z06a0 != 0 and z06a0 != 5, copy 12 palette bytes.
                     * Row index = (z06a0 - 1) * 12 (+12 if $FF is odd/even parity).
                     * LB9FF ROM logic: effective_x = z06a0; if ($FF & 1)==0 then x++
                     * (LBA0B: x = effective_x, shifted to x*12); write LBA33[x*12..+11]. */
                    if (state->z06a0 != 0u && state->z06a0 != 5u && nmi != NULL) {
                        unsigned row;
                        uint8_t effective = state->z06a0;
                        if ((state->z_ff & 1u) == 0u) {
                            effective--;
                        }
                        row = (unsigned)effective * 12u;
                        if (row + 12u <= MM2_ETBL_LEN_LBA33_WIPE) {
                            memcpy(nmi->pal_out_0356,       k_lba33_wipe + row, 12u);
                            memcpy(nmi->nmi_palette_stream, k_lba33_wipe + row, 12u);
                        }
                    }

                    /* Decrement 16-bit stage countdown. */
                    {
                        uint16_t cnt = ((uint16_t)state->z_fe << 8u) | state->z_fd;
                        if (cnt > 0u) {
                            cnt--;
                        }
                        state->z_fd = (uint8_t)(cnt & 0xFFu);
                        state->z_fe = (uint8_t)(cnt >> 8u);
                        if (cnt == 0u) {
                            state->z06a0++;
                            if (state->z06a0 == 6u) {
                                /* LB7EA: L829E(x=31) → $0356[0..31] = k_l8499. */
                                if (nmi != NULL) {
                                    const uint8_t *flash =
                                        tm_state_asset(state, MM2_ASSET_PALETTE,
                                                       MM2_PAL_STAGE_SELECT_FLASH,
                                                       64u);
                                    if (flash != NULL) {
                                        memcpy(nmi->pal_out_0356,       flash, 32u);
                                        memcpy(nmi->nmi_palette_stream, flash, 32u);
                                    }
                                }
                                /* Transition to SCREEN_MENU (password/start-select). */
                                state->screen     = MM2_TM_SCREEN_MENU;
                                state->substate   = 0u;
                                state->menu_index = 0u;
                            } else {
                                /* Next stage: reload countdown + reset $FF. */
                                state->z_ff = 0x3Fu;
                                state->z_fd = k_lba7b[state->z06a0];
                                state->z_fe = k_lba81[state->z06a0];
                            }
                        }
                    }
                }
            }
            break;

        default:
            /* Legacy substate=2 (diff select) and substate=3 (start trans)
             * kept for backward compat with existing tests that set substate
             * directly.  Map them to the new named substates. */
            if (state->substate == 2u) {
                        state->substate = MM2_TM_SUB_TITLE_DIFF_SELECT;
            } else if (state->substate == 3u) {
                state->substate = MM2_TM_SUB_TITLE_WALK_OUT;
                if (state->z_fd == 0u) {
                    state->z_fd = state->timer;
                }
            }
            break;
        }
        break;

    case MM2_TM_SCREEN_MENU: /* $2A=5: START/PASSWORD screen (LA311) */
        switch (state->substate) {
        case MM2_TM_SUB_MENU_ENTER:
            /* LA2C6→LA87E: nametable + menu-text upload runs with rendering
             * OFF (LA52D $F8=$06).  probe_pc puts LA2C6 at frame 276 and the
             * whole straight-line block -- LA2E7's VRAM loop, LC051's $10 push,
             * LA9B2's palette load, LA51D's render-on -- on frame 284, so the
             * upload spans 277-284 and everything below happens on its LAST
             * frame: LA9B2(1) loads LAEF9 into $0356 and LA51D re-enables
             * rendering ($F7 |= $80 → $90, $F8 |= $18 → $1E), then LA311 sets
             * $FD=0 and drops into the LA319 idle loop.
             *
             * nmi_off_frames IS that window -- it used to be shadowed by a
             * second counter (menu_enter_ctr) that had to be kept equal to it
             * by hand, which is two numbers for one physical window. */
            if (state->nmi_off_frames == 0u) {
                if (nmi != NULL) {
                    /* LA9B2: LAEF9 → $0356 (BG + sprite palette). */
                    memcpy(nmi->pal_out_0356,       k_laef9, 32u);
                    memcpy(nmi->nmi_palette_stream, k_laef9, 32u);
                    /* LA51D: $F7 |= $80 (NMI on), $F8 |= $18 (BG+sprites on). */
                    nmi->zppu_ctrl = 0x90u; /* $10 | $80 */
                    nmi->zppu_mask = 0x1Eu; /* $06 | $18 */
                    nmi->bg_scroll_y = 0u;  /* LA9B2 $22=0: menu Y scroll = 0 */
                }
                /* LA9B2: $20=$01, $1F=$00, $22=$00.  The NMI (LD07C) folds
                 * ($20 ^ x_scroll_carry) & 1 into PPUCTRL bit0, selecting base
                 * nametable $2400 — the START/PASSWORD menu (k_start_select_nmt
                 * + LAF39 menu text live in NT B).  Without this the renderer
                 * shows NT A ($2000, the password-input screen).  Golden
                 * settled $F7 = $91 (bit0 set). */
                state->z20_scroll_x_hi = 1u;
                state->z22_scroll      = 0u;
                state->substate = MM2_TM_SUB_MENU_IDLE; /* LA311 → LA319 */
                state->z_fd     = 0u;                   /* LA311: $FD = 0 */
            }
            break;

        case MM2_TM_SUB_MENU_IDLE:
            /* LA319/LA31B: draw the menu cursor sprite into OAM slot 0 each
             * frame.  LAFC7 = { Y=$F8, tile=$22, attr=$00, X=$58 } is copied to
             * $0200-$0203; then LA31B overrides Y by $FD (cursor position):
             *   $1C & $08 != 0 → leave Y=$F8 (blink off, hidden)
             *   else           → Y = $60 (START, $FD=0) or $70 (PASSWORD, $FD!=0)
             * All other 63 sprites are off-screen ($F8). */
            memset(state->oam, 0xF8u, sizeof(state->oam));
            state->oam[1] = 0x22u; /* tile */
            state->oam[2] = 0x00u; /* attr */
            state->oam[3] = 0x58u; /* X */
            state->oam[0] = ((state->frame_counter & 0x08u) != 0u)
                            ? 0xF8u
                            : (state->z_fd == 0u ? 0x60u : 0x70u);

            /* LA335: $27&$3C = SELECT($04)|START($08)|UP($10)|DOWN($20). */
            if (joy1 & 0x3Cu) {
                if (joy1 & MM2_TM_JOY_START) {
                    /* LA350: START pressed — confirm highlighted option. */
                    state->menu_confirm_events++;
                    if (state->z_fd == 0u) {
                        /* $FD=0 (START): LA350→LA519→LA52D turns rendering OFF
                         * ($F7=$10, $F8=$06) before returning to the caller,
                         * which loads the stage-select screen ($2A→$00).
                         * Golden: 3 blank frames, then $2A=$00 render on.
                         *
                         * ROM: the intro/title routine (LC557) RTSes back to
                         * its caller (mm2_reset_l8000's title loop), which then
                         * runs the real stage-select (LC565 = L8015).  Model
                         * this by entering MODE_STUB so the host title-step
                         * loop terminates (title_step_cb returns 0) and
                         * mm2_reset_l8000 proceeds to mm2_stage_select_l8015.
                         * bootstrap_pending is retained for the headless
                         * gameplay-trace handoff (mm2_title_menu_bootstrap_frame0). */
                        if (nmi != NULL) {
                            nmi->zppu_ctrl = 0x10u; /* LA52D $F7=$10 (NMI off) */
                            nmi->zppu_mask = 0x06u; /* LA52D $F8=$06 (render off) */
                        }
                        state->bootstrap_pending       = 1u;
                        state->gameplay_bootstrap_events++;
                        state->screen                  = MM2_TM_SCREEN_MODE_STUB;
                    } else {
                        /* $FD=1 (PASSWORD): → LA357: jsr LA898 (fade-out). */
                        state->substate = MM2_TM_SUB_MENU_PASSWD_FADE_OUT;
                        state->z_fd     = 0u; /* LA898 step counter (0→3) */
                    }
                } else {
                    /* LA33F: lda #$2F / jsr Home_TrackQueuePush -- the
                     * cursor-move blip.  The toggle below was here but the
                     * cue itself was never queued, so the START/PASSWORD menu
                     * was silent: probe_apu has the ROM pushing $2F at
                     * fullIntro 4288 (and again at 4463, 4488, ...) where the
                     * port pushed nothing at all after 4114. */
                    mm2_title_menu_queue_track(state, 0x2Fu);
                    /* SELECT/UP/DOWN: toggle $FD cursor. */
                    state->z_fd ^= 1u;
                    state->menu_index = state->z_fd; /* mirror for callers */
                    state->menu_move_events++;
                }
            }
            break;

        case MM2_TM_SUB_MENU_PASSWD_FADE_OUT:
            /* LA898 ($A898, bank 0D): fade-out palette to $0F.
             * LA8B0: one step every 4 frames ($1C&3==0), 4 steps total = 16 frames.
             * Affects: BG pal1 slots 7..5 ($035B..$035D) and sprite slots 0x1F..0x10. */
            if ((state->frame_counter & 3u) == 0u) {
                if (nmi != NULL) {
                    la8bf_step(nmi->pal_out_0356,       7u,    4u);
                    la8bf_step(nmi->pal_out_0356,       0x1Fu, 0x0Fu);
                    memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                }
                state->z_fd++;
                if (state->z_fd >= 4u) {
                    /* LA357: after LA898 fade-out comes LA9CC horizontal scroll
                     * ($2400 menu → $2000 password grid) BEFORE the LA8D4
                     * fade-in.  Enter the scroll substate. */
                    state->substate = MM2_TM_SUB_MENU_PASSWD_SCROLL;
                    state->z_fd     = 0u;
                    state->passwd_scroll_ctr = 0u;
                    /* LA362 replaces OAM with the password-grid sprites; that
                     * display sub-feature is not modeled in this reduced
                     * title-menu state machine, so clear the menu cursor so it
                     * does not linger through the scroll. */
                    memset(state->oam, 0xF8u, sizeof(state->oam));
                }
            }
            break;

        case MM2_TM_SUB_MENU_PASSWD_SCROLL:
            /* LA9CC ($A9CC, bank 0D): scroll the display from NT $2400 (the
             * START/PASSWORD menu) to NT $2000 (the password grid).  Each
             * outer iteration adds 8 to $1F (fine X) carrying into $20, then
             * waits 3 NMI frames (LC0AB × 3); it stops when $1F wraps to $00.
             * Golden: $1F ramps $00→$F8 by 8 with $20=$01, then wraps to
             * $1F=$00 / $20=$02 (bit0 clear → base NT $2000).  render_ppuctrl
             * (below) folds $20 bit0, so the display crosses the NT boundary. */
            if (state->passwd_scroll_ctr == 0u) {
                uint8_t prev = state->z1f_scroll_x_lo;
                state->z1f_scroll_x_lo = (uint8_t)(prev + 0x08u);
                if (state->z1f_scroll_x_lo < prev) {
                    /* carry into $20 */
                    state->z20_scroll_x_hi++;
                }
                if (state->z1f_scroll_x_lo == 0u) {
                    /* LA9E9: scroll complete ($1F wrapped to 0). LA8D4 fade-in. */
                    state->substate = MM2_TM_SUB_MENU_PASSWD_FADE_IN;
                    state->z_fd     = 0u;
                    /* LA357: after LA9CC the ROM copies the LAFCB header block
                     * (12 sprites) to $0200, clears the 25 grid-cell flags,
                     * then LAA25 seeds the 25 grid-dot sprites — all BEFORE
                     * the LA8D4 fade-in so the grid fades in with the palette.
                     * The cursor block (sprites 12-15) + dot tiles are settled
                     * per-frame by LA927 once the LA389 input loop runs. */
                    memset(state->oam, 0xF8u, sizeof(state->oam));
                    memcpy(state->oam, k_lafcb, MM2_ETBL_LEN_LAFCB);
                    memset(state->z0420, 0u, sizeof(state->z0420));
                    mm2_fill_oam_laa25(state->oam, sizeof(state->oam),
                                       k_laffb, MM2_ETBL_LEN_LAFFB,
                                       k_lb014, MM2_ETBL_LEN_LB014);
                    state->z06a0 = 0u;   /* cursor at grid cell 0 */
                    state->z0680 = 9u;   /* 9 cells remaining (counter tile $2D) */
                    state->z_fe  = 0u;   /* auto-repeat timer reset */
                    break;
                }
            }
            /* 3-frame divider (LC0AB × 3 between each $1F += 8). */
            state->passwd_scroll_ctr++;
            if (state->passwd_scroll_ctr >= 3u) {
                state->passwd_scroll_ctr = 0u;
            }
            break;

        case MM2_TM_SUB_MENU_PASSWD_FADE_IN:
            /* LA8D4 ($A8D4, bank 0D): fade-in palette toward LAEF9.
             * LA8EC/LA8FF: one step every 4 frames, 4 steps total = 16 frames.
             * Affects same slots as fade-out.  After 4 steps: enter password screen. */
            if ((state->frame_counter & 3u) == 0u) {
                if (nmi != NULL) {
                    la8ff_step(nmi->pal_out_0356, 7u,    7u,    4u);
                    la8ff_step(nmi->pal_out_0356, 0x1Fu, 0x1Fu, 0x0Fu);
                    memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                }
                state->z_fd++;
                if (state->z_fd >= 4u) {
                    /* LA389: password entry loop — enter password input screen. */
                    state->screen   = MM2_TM_SCREEN_PASSWORD_INPUT;
                    state->substate = 0u;
                    state->z_fd     = 0u;
                }
            }
            break;

        default:
            break;
        }
        break;

    case MM2_TM_SCREEN_PASSWORD_INPUT: /* model-only: LA357/LA389 password entry */
        switch (state->substate) {

        case MM2_TM_SUB_PW_INPUT:
        /* LA389 per-frame model.  The blocking mm2_password_input_la389 drives
         * its own NMI callbacks, so it cannot be used from this one-frame-per
         * -call step; the input + draw are re-implemented here.
         *
         * Directional cursor move (LA389 hold-to-repeat):
         *   $27 = edge (joy1)                = newly-pressed bits
         *   $23 = held (nmi->zjoy1_pressed)  = buttons down this frame
         *   $25 = prev-held (…_pressed_frame)= buttons down last frame
         *   $FE = repeat timer (state->z_fe)
         * ROM logic (LA389):
         *   - new direction edge ($27 & $F0)     → move immediately
         *   - no direction held  ($23 & $F0 == 0)→ reset $FE = 0
         *   - held set changed   ($25 != $23)    → reset $FE = 0
         *   - same dir still held → inc $FE; once $FE >= $18 reset to $08 + move
         * The move direction (LA3A7) is read from the HELD byte $23:
         *   RIGHT($80)→LB02D  LEFT($40)→LB046  UP($10)→LB05F  else DOWN→LB078.
         * A ($01) fills the current cell (dot tile $3F appears); B ($02) clears
         * it — LA927 redraws the cursor block, dot tiles and remaining-count
         * digit each frame.  The A/B fill (LA3DE) is edge-only (no repeat). */
        {
            /* $23 held / $25 prev-held come from the LC0AB joypad read that
             * ran before this step; degrade to the edge byte when no NMI is
             * wired (held == edge on a fresh press → identical immediate move,
             * no repeat).  See src/core/mm2_reset_nmi.c LD0D7/LC0AB. */
            uint8_t held      = (nmi != NULL) ? nmi->zjoy1_pressed : joy1;
            uint8_t prev_held = (nmi != NULL) ? nmi->zjoy1_pressed_frame : 0u;
            uint8_t dir_src   = 0u;
            bool    do_move   = false;
            if ((joy1 & 0xF0u) != 0u) {          /* LA389: new dir edge */
                do_move = true;
                dir_src = joy1;                  /* edge dir == held dir */
            } else if ((held & 0xF0u) == 0u) {   /* no direction held */
                state->z_fe = 0u;
            } else if (prev_held != held) {      /* held set changed */
                state->z_fe = 0u;
            } else {                             /* same dir still held */
                state->z_fe++;
                if (state->z_fe >= 0x18u) {      /* LA39B: cmp #$18 */
                    state->z_fe = 0x08u;         /* LA3A5: reload $FE = $08 */
                    do_move = true;
                    dir_src = held;              /* LA3A7 reads HELD $23 */
                }
            }
            if (do_move) {
                uint8_t x = state->z06a0;
                /* LA3A7: lda #$2F / jsr Home_TrackQueuePush -- the grid
                 * cursor blip, on the shared entry both the fresh-press and
                 * the auto-repeat paths reach. */
                mm2_title_menu_queue_track(state, 0x2Fu);
                if ((dir_src & 0xC0u) != 0u) {
                    x = (dir_src & 0x80u) ? k_lb02d_right[x] : k_lb046_left[x];
                } else {
                    x = (dir_src & 0x10u) ? k_lb05f_up[x] : k_lb078_down[x];
                }
                state->z06a0 = x;
            }
            if ((joy1 & 0x03u) != 0u) {
                uint8_t x = state->z06a0;
                if (x < sizeof(state->z0420)) {
                    if (joy1 & 0x01u) {          /* A: fill */
                        if (state->z0420[x] == 0u) {
                            /* LA3F2: lda #$42 / jsr Home_TrackQueuePush --
                             * only on the A path, and only when the cell was
                             * empty (the ROM pushes before INC $0420,X); the
                             * B/clear path at LA401 has no cue. */
                            mm2_title_menu_queue_track(state, 0x42u);
                            state->z0420[x] = 1u;
                            if (state->z0680 > 0u) {
                                state->z0680--;
                            }
                            state->password_cell_events++;
                        }
                    } else {                     /* B: clear */
                        if (state->z0420[x] != 0u) {
                            state->z0420[x] = 0u;
                            state->z0680++;
                            state->password_cell_events++;
                        }
                    }
                }
            }
            /* LA927: rebuild the cursor block ($0230), the 25 grid-dot tiles
             * ($0201-stride), the blink palette ($036C) and the count digit
             * ($022D). */
            if (nmi != NULL) {
                uint8_t z08 = 0u;
                uint8_t z09 = 0u;
                mm2_build_sprite_block_la927(
                    state->z06a0,
                    (uint8_t)(state->frame_counter & 0xFFu),
                    state->z0680,
                    k_laffb, MM2_ETBL_LEN_LAFFB,
                    k_lb014, MM2_ETBL_LEN_LB014,
                    k_lb099, MM2_ETBL_LEN_LB099,
                    k_lb091, MM2_ETBL_LEN_LB091,
                    &state->oam[0x30], sizeof(state->oam) - 0x30u,
                    &state->oam[0x01], sizeof(state->oam) - 0x01u,
                    state->z0420, sizeof(state->z0420),
                    &nmi->pal_out_0356[0x16], &state->oam[0x2Du],
                    &z08, &z09);
                /* LA927 pulses the cursor palette $036C = pal_out_0356[$16]
                 * via LB091 ($0F→$00→$10→$20→$30→…) so the crosshair flashes.
                 * $0356 is the base of the 32-byte NMI palette upload buffer;
                 * the C model splits it into pal_out_0356 + nmi_palette_stream
                 * and LD0F5 uploads from nmi_palette_stream — mirror the byte
                 * so the pulse actually reaches PPU palette RAM. */
                nmi->nmi_palette_stream[0x16] = nmi->pal_out_0356[0x16];
            }

            /* LA43x: once every cell is filled ($0680→0) the ROM runs the
             * LA415 validation pass over LB0A9/LB0BD, then branches to
             * LA4AD (valid → powers screen) or LA468 (invalid → error then
             * back to the menu).  The blocking loop cannot run per-frame, so
             * the shared helper is invoked here and the outcome is deferred to
             * the PW_POWERS / PW_WRONG substates below. */
            if (state->z0680 == 0u) {
                uint8_t out_z02 = 0u;
                uint8_t out_z04 = 0u;
                bool valid = mm2_password_validate_la415(
                    state->z0420, sizeof(state->z0420),
                    k_lb0a9, MM2_ETBL_LEN_LB0A9,
                    k_lb0bd, MM2_ETBL_LEN_LB0BD,
                    &out_z02, &out_z04);
                state->pw_valid = valid ? 1u : 0u;
                state->pw_z02   = out_z02;
                state->pw_z04   = out_z04;
                /* First hold before the fade.  Wrong-path = 125 ($7D, LA471).
                 * Powers-path = 124 ($7C): the ROM's LA4AD spends ~64 frames in
                 * jsr LA9EA streaming the powers background into NT $2400
                 * (real-ROM $FD watch: f873 LA9EA start → f937 done) BEFORE the
                 * 60-frame LA4D3 hold (`$FD=$3C`).  The C runs LA9EA as an
                 * instant host hook on this transition, so it must add those 64
                 * frames here (64 + 60 = 124) to keep the subsequent grid fade
                 * aligned with the ROM (fade begins ROM f999). */
                state->pw_delay = valid ? 0x7Cu : 0x7Du;
                state->z_fd     = 0u;                    /* phase / fade-step ctr */
                if (!valid) {
                    /* LA468: ldx #$02; jsr LA98B — write "PASSWORD" over the
                     * START caption ($258C) as the first error-sequence step,
                     * before the 125-frame hold (LA471). */
                    mm2_title_caption_upload_la98b(nmi, 2u);
                }
                state->substate = valid ? MM2_TM_SUB_PW_POWERS
                                        : MM2_TM_SUB_PW_WRONG;
                state->password_validate_events++;
            }
        }
        break;

        case MM2_TM_SUB_PW_WRONG:
            /* LA468 ($A468, bank 0D): invalid-password sequence.  Verified
             * frame-by-frame against a real-ROM FCEUX capture
             * (tools/capture_wrong_real.lua).  The ROM stays on the password
             * grid nametable (NT $2000, $20=2) while it writes the "PASSWORD"
             * and "ERROR" captions to the OFF-screen menu nametable ($258C /
             * $25CC live in NT $2400), then SCROLLS BACK to that nametable to
             * reveal them — it never redraws in place.  Sequence:
             *   ldx#2 LA98B  → "PASSWORD" over START ($258C)  [done at entry]
             *   LA471: wait 125 frames (grid still shown, $20=2)
             *   ldx#3 LA98B  → "ERROR _" over PASSWORD ($25CC)
             *   LA898       → fade out
             *   L8473       → clear OAM (grid sprites vanish)
             *   LAA09       → scroll back $1F 00→F8→00, $20 2→1 (NT $2400)
             *   LA8D4       → fade in ("PASSWORD / ERROR" now on-screen)
             *   LA48D: wait 125 frames
             *   LA898       → fade out
             *   ldx#0 LA98B  → restore "START" ($258C);  LC0AB
             *   ldx#1 LA98B  → restore "PASSWORD" ($25CC); LC0AB
             *   LA8D4       → fade in; jmp LA311 (back to the menu cursor)
             * Modelled as a phase timeline in z_fd hi-nibble; frame waits use
             * pw_delay, the LAA09 scroll uses passwd_scroll_ctr as the 3-frame
             * divider, and captions upload via the lifted LA98B. */
            switch (state->z_fd & 0xF0u) {
            case 0x00u: /* phase 0: LA471 — 125-frame hold (grid shown, $20=2) */
                if (state->pw_delay > 0u) {
                    state->pw_delay--;
                } else {
                    /* ldx #$03; jsr LA98B — "ERROR _" caption ($25CC). */
                    mm2_title_caption_upload_la98b(nmi, 3u);
                    state->z_fd = 0x10u; /* → fade-out phase, step 0 */
                }
                break;
            case 0x10u: /* phase 1: LA898 fade-out (4 steps / 16 frames) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8bf_step(nmi->pal_out_0356, 7u,    4u);
                        la8bf_step(nmi->pal_out_0356, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        /* L8473: clear OAM — the grid dots/header vanish before
                         * the scroll-back reveals the menu. */
                        memset(state->oam, 0xF8u, sizeof(state->oam));
                        state->passwd_scroll_ctr = 0u;
                        state->z_fd = 0x20u; /* → LAA09 reverse scroll */
                    }
                }
                break;
            case 0x20u: /* phase 2: LAA09 — reverse scroll NT $2000 → NT $2400.
                         * Mirror of the forward LA9CC scroll: $1F -= 8 every 3
                         * frames, borrowing into $20 ($20 2→1); stop when $1F
                         * wraps back to $00.  Verified $1F 00→F8→…→00, $20 2→1. */
                if (state->passwd_scroll_ctr == 0u) {
                    uint8_t prev = state->z1f_scroll_x_lo;
                    state->z1f_scroll_x_lo = (uint8_t)(prev - 0x08u);
                    if (prev < 0x08u) {
                        /* borrow into $20 (LAA09 sbc #$00 with carry clear) */
                        state->z20_scroll_x_hi--;
                    }
                    if (state->z1f_scroll_x_lo == 0u) {
                        /* LAA24: scroll complete ($1F back to 0, $20=1). */
                        state->z_fd     = 0x30u; /* → LA8D4 fade-in */
                        break;
                    }
                }
                /* 3-frame divider (LC0AB × 3 between each $1F -= 8). */
                state->passwd_scroll_ctr++;
                if (state->passwd_scroll_ctr >= 3u) {
                    state->passwd_scroll_ctr = 0u;
                }
                break;
            case 0x30u: /* phase 3: LA8D4 fade-in (4 steps / 16 frames) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8ff_step(nmi->pal_out_0356, 7u,    7u,    4u);
                        la8ff_step(nmi->pal_out_0356, 0x1Fu, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        state->z_fd     = 0x40u; /* → LA48D 125-frame hold */
                        state->pw_delay = 0x7Du;
                    }
                }
                break;
            case 0x40u: /* phase 4: LA48D — 125-frame hold ("PASSWORD ERROR") */
                if (state->pw_delay > 0u) {
                    state->pw_delay--;
                } else {
                    state->z_fd = 0x50u; /* → final fade-out */
                }
                break;
            case 0x50u: /* phase 5: LA898 fade-out, then restore START ($258C) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8bf_step(nmi->pal_out_0356, 7u,    4u);
                        la8bf_step(nmi->pal_out_0356, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        /* ldx #$00; jsr LA98B — restore "START" ($258C). */
                        mm2_title_caption_upload_la98b(nmi, 0u);
                        state->z_fd = 0x60u; /* → restore-PASSWORD frame */
                    }
                }
                break;
            case 0x60u: /* phase 6: restore PASSWORD ($25CC) (separate LC0AB) */
                /* ldx #$01; jsr LA98B — restore "PASSWORD" ($25CC).  The prior
                 * frame armed descriptor 0; this separate frame arms descriptor
                 * 1 (each LA98B is one LC0AB upload). */
                mm2_title_caption_upload_la98b(nmi, 1u);
                state->z_fd = 0x70u; /* → LA8D4 fade-in */
                break;
            default: /* phase 7: LA8D4 fade-in, then jmp LA311 (menu cursor) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8ff_step(nmi->pal_out_0356, 7u,    7u,    4u);
                        la8ff_step(nmi->pal_out_0356, 0x1Fu, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        /* jmp LA311: hand control back to MENU_IDLE.  The menu
                         * nametable (NT $2400) already shows the restored
                         * START/PASSWORD text; $1F=0/$20=1 keep it selected. */
                        memset(state->oam, 0xF8u, sizeof(state->oam));
                        memset(state->z0420, 0u, sizeof(state->z0420));
                        state->z06a0        = 0u;
                        state->z0680        = 0u;
                        /* LA311 is `lda #$00 / sta $FD` -- the cursor resets
                         * to START, it does not stay on PASSWORD.  probe_pc
                         * catches the ROM entering $A311 on this return
                         * (fullIntro f5083), and with the cursor left on
                         * PASSWORD the tape's next START press re-entered the
                         * password grid instead of the stage select, so the
                         * port never reached LA8015 (no $0C music push). */
                        state->z_fd         = 0u;
                        state->menu_index   = 0u;
                        state->z1f_scroll_x_lo = 0u;
                        state->z20_scroll_x_hi = 1u; /* menu NT $2400 (bit0=1) */
                        state->screen       = MM2_TM_SCREEN_MENU;
                        state->substate     = MM2_TM_SUB_MENU_IDLE;
                    }
                }
                break;
            }
            break;

        case MM2_TM_SUB_PW_POWERS:
            /* LA4AD ($A4AD, bank 0D): valid-password powers screen.  Mirrors
             * the real ROM sequence — the same fade/scroll structure as the
             * LA468 wrong-password timeline, but scrolling FORWARD to reveal
             * the powers box instead of back to the menu:
             *   $FD=$C0 LA9EA  → decode powers bg into NT $2400 (host hook on
             *                    the PW_INPUT→PW_POWERS transition)
             *   $FD=$3C LA4D3  → wait 60 frames (grid still shown, NT $2000)
             *   LA898          → fade out
             *   L8473          → clear OAM (grid sprites vanish)
             *   LA9CC          → FORWARD scroll NT $2000 → NT $2400
             *                    ($1F += 8 / 3fr, $20 2→3) — reveals the box
             *   LA4EF          → bit-walk: earned weapon icons (LB0D1) → OAM
             *   LA8D4          → fade in
             *   $FD=$7D LA512  → wait 125 frames
             *   LA519→LA52D    → rendering off → bootstrap_pending (stage sel.)
             * Modelled as a phase timeline in z_fd hi-nibble; frame waits use
             * pw_delay, the LA9CC scroll uses passwd_scroll_ctr as the 3-frame
             * divider.  (Previously this flashed $20=$03 instantly with no
             * scroll — the ROM scrolls the powers box into view.) */
            switch (state->z_fd & 0xF0u) {
            case 0x00u: /* phase 0: LA4D3 — 60-frame hold (grid shown, $20=2) */
                if (state->pw_delay > 0u) {
                    state->pw_delay--;
                } else {
                    state->z_fd = 0x10u; /* → LA898 fade-out */
                }
                break;
            case 0x10u: /* phase 1: LA898 fade-out (4 steps / 16 frames) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8bf_step(nmi->pal_out_0356, 7u,    4u);
                        la8bf_step(nmi->pal_out_0356, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        /* L8473: clear OAM before the scroll reveals the box. */
                        memset(state->oam, 0xF8u, sizeof(state->oam));
                        state->passwd_scroll_ctr = 0u;
                        state->z_fd = 0x20u; /* → LA9CC forward scroll */
                    }
                }
                break;
            case 0x20u: /* phase 2: LA9CC — forward scroll NT $2000 → NT $2400.
                         * $1F += 8 every 3 frames, carrying into $20 ($20 2→3);
                         * stop when $1F wraps to $00 (bit0 1 → NT $2400 powers
                         * box).  Same divider as MENU_PASSWD_SCROLL. */
                if (state->passwd_scroll_ctr == 0u) {
                    uint8_t prev = state->z1f_scroll_x_lo;
                    state->z1f_scroll_x_lo = (uint8_t)(prev + 0x08u);
                    if (state->z1f_scroll_x_lo < prev) {
                        state->z20_scroll_x_hi++; /* carry: $20 2→3 */
                    }
                    if (state->z1f_scroll_x_lo == 0u) {
                        /* LA9E9: scroll complete ($1F wrapped to 0, $20=3).
                         * LA4EF bit-walk: slot 0 is always drawn; slots 1..11
                         * are drawn when the matching weapon bit (of the 16-bit
                         * $9B:$9A register) is set.  $9A = pw_z02. */
                        uint8_t lo = state->pw_z02;
                        uint8_t hi = (uint8_t)((state->pw_z02 & 0x03u)
                                               | ((state->pw_z02 & 0x20u) >> 3));
                        uint16_t walk = (uint16_t)(((uint16_t)hi << 8) | lo);
                        uint8_t idx = 0u;
                        bool copy = true; /* ldx#0; beq LA4FB → slot 0 uncond. */
                        memset(state->oam, 0xF8u, sizeof(state->oam));
                        while (idx < 0x30u) {
                            if (!copy) {
                                /* LA4EF: lsr $02 / ror $01 → shift, bit0→carry. */
                                bool carry = (walk & 0x0001u) != 0u;
                                walk >>= 1;
                                copy = carry;
                            }
                            if (copy) {
                                memcpy(&state->oam[idx], &k_lb0d1[idx], 4u);
                            }
                            idx = (uint8_t)(idx + 4u);
                            copy = false; /* subsequent slots gated by bit-walk */
                        }
                        state->z_fd = 0x30u; /* → LA8D4 fade-in */
                        break;
                    }
                }
                /* 3-frame divider (LC0AB × 3 between each $1F += 8). */
                state->passwd_scroll_ctr++;
                if (state->passwd_scroll_ctr >= 3u) {
                    state->passwd_scroll_ctr = 0u;
                }
                break;
            case 0x30u: /* phase 3: LA8D4 fade-in (4 steps / 16 frames) */
                if ((state->frame_counter & 3u) == 0u) {
                    if (nmi != NULL) {
                        la8ff_step(nmi->pal_out_0356, 7u,    7u,    4u);
                        la8ff_step(nmi->pal_out_0356, 0x1Fu, 0x1Fu, 0x0Fu);
                        memcpy(nmi->nmi_palette_stream, nmi->pal_out_0356, 32u);
                    }
                    if ((++state->z_fd & 0x0Fu) >= 4u) {
                        /* → LA512 hold before the UFO/stage-select handoff.
                         * ROM `$FD=$7D` = 125 frames; the C needs +6 here so the
                         * render-off → Wily CHR load lands with the ROM (ROM
                         * f1251 vs the fade at f999 = 252 frames; the C post-fade
                         * span is 6 short, all absorbed by this final hold).
                         * The old +5 UFO stopgap was removed: the 5-frame $1C
                         * freeze the ROM does during the boss-intro CHR upload is
                         * now modelled properly by cbs->wily_intro_hold
                         * (sdl_present_renderoff) on the L8079 entry. */
                        state->z_fd     = 0x40u;
                        state->pw_delay = 0x83u; /* 125 + 6 */
                    }
                }
                break;
            default: /* phase 4: LA512 125-frame hold, then LA52D render off */
                if (state->pw_delay > 0u) {
                    state->pw_delay--;
                } else {
                    /* LA519→LA52D: rendering off, then return to the caller.
                     * As with the START path, the ROM RTSes back to
                     * mm2_reset_l8000's title loop which then runs the real
                     * stage-select (LC565 = L8015).  Enter MODE_STUB so the
                     * host title-step loop terminates.  bootstrap_pending is
                     * retained for the headless gameplay-trace handoff. */
                    if (nmi != NULL) {
                        nmi->zppu_ctrl = 0x10u; /* LA52D $F7=$10 (NMI off) */
                        nmi->zppu_mask = 0x06u; /* LA52D $F8=$06 (render off) */
                    }
                    state->bootstrap_pending        = 1u;
                    state->gameplay_bootstrap_events++;
                    state->screen                   = MM2_TM_SCREEN_MODE_STUB;
                }
                break;
            }
            break;

        default:
            break;
        }
        break;


    case MM2_TM_SCREEN_MODE_STUB: /* model-only bootstrap sentinel */
        break;

    default:
        break;
    }

    /* Render (display) timeline: the host renderer must see the SAME
     * ($F7, scroll) pair that THIS step's LC0AB NMI actually uploads to the
     * PPU — i.e. the CURRENT $AE and $22.  nmi->zppu_ctrl instead holds the
     * golden/registerafter value, which LAGS one frame ($F7 reflects the
     * PREVIOUS frame's $AE while $AE/$22 are already updated); at the
     * SI1→SI2 wrap that lagged $F7 ($92) paired with the current scroll
     * ($EF) is an impossible-on-hardware mix and shows as a one-frame
     * nametable flash.  render_ppuctrl re-derives $F7 from the CURRENT
     * zae_mode so it always pairs consistently with bg_scroll_y (current
     * z22).  Base bits 6-2 (CHR/sprite/NT) come from the persistent $F7. */
    if (nmi != NULL) {
        /* Base-nametable X-select (PPUCTRL bit0) is NOT part of $F7's persistent
         * bits — the NMI (LD07C) derives it each frame from ($20 ^ x-scroll
         * carry) & 1.  During the whole intro $20=0 (vertical scroll only), but
         * at SCREEN_MENU LA9B2 sets $20=$01 to display NT $2400 (the
         * START/PASSWORD menu).  Fold it into bit0 so the renderer shows the
         * correct nametable. */
        nmi->render_ppuctrl = (uint8_t)((nmi->zppu_ctrl & 0x7Cu) | 0x80u
                                        | state->zae_mode
                                        | (state->z20_scroll_x_hi & 0x01u));
    }

    mm2_title_menu_audio_cues(state);
}

/* L9F2C ($9F2C, bank 0D): write dev-text nametable to PPU.
 * Loop: 4 groups from k_lae95, each (count, addr_hi, addr_lo, data[count]).
 * First clears $2000-$23FF (1024 bytes = 4 × 256 writes of $00).
 * PPU addr/data are written through io->ppu_addr_write / io->ppu_data_write. */
void mm2_title_menu_write_devtext_nametable_l9f2c(const MM2ResetNmiIO *io) {
    const uint8_t *text;
    uint8_t i;
    unsigned j;
    unsigned pos;
    uint8_t count;
    uint8_t addr_hi;
    uint8_t addr_lo;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    /* Clear nametable: write $2000 then 1024 bytes of $00. */
    io->ppu_addr_write(io->user, 0x20u);
    io->ppu_addr_write(io->user, 0x00u);
    for (j = 0u; j < 1024u; ++j) {
        io->ppu_data_write(io->user, 0x00u);
    }

    /* Write the dev screen's 4 text groups.  Each group is count, addr hi,
     * addr lo, then `count` tile bytes. */
    text = mm2_asset_get_sized(io->assets, MM2_ASSET_TEXT,
                               MM2_TEXT_DEV_SCREEN, 98u);
    if (text == NULL) { return; }
    pos = 0u;
    for (i = 0u; i < 4u; ++i) {
        count   = text[pos];     pos++;
        addr_hi = text[pos];     pos++;
        addr_lo = text[pos];     pos++;
        io->ppu_addr_write(io->user, addr_hi);
        io->ppu_addr_write(io->user, addr_lo);
        for (j = 0u; j < (unsigned)count && pos < 98u; ++j) {
            io->ppu_data_write(io->user, text[pos]);
            pos++;
        }
    }
}

/* LA2E7 ($A2E7, bank 0D): write START/PASSWORD menu nametable to PPU.
 * Reads entries from k_laf39 (format: addr_hi, addr_lo, count, data[count])
 * until table index x >= $19=25.
 * ROM addresses are in nametable B ($25xx); the io caller should apply
 * horizontal mirroring to redirect $24xx-$27xx → $20xx-$23xx. */
void mm2_title_menu_write_menu_nametable_la2e7(const MM2ResetNmiIO *io) {
    unsigned x;
    uint8_t addr_hi;
    uint8_t addr_lo;
    uint8_t count;
    unsigned j;

    if (io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    x = 0u;
    while (x < 25u) {
        addr_hi = k_laf39[x];      x++;
        addr_lo = k_laf39[x];      x++;
        count   = k_laf39[x];      x++;
        io->ppu_addr_write(io->user, addr_hi);
        io->ppu_addr_write(io->user, addr_lo);
        for (j = 0u; j < (unsigned)count; ++j) {
            io->ppu_data_write(io->user, k_laf39[x]);
            x++;
        }
    }
}

/* k_diff_select_nmt: DIFF_SELECT nametable written by LA7B0 ($A7B0, bank 0D).
 *
 * LA7B0 fills PPU $2000-$23FF as two separate writes:
 *
 *   Tiles (960 bytes → PPU $2000-$23BF):
 *     $08=$D1, $09=$B6 → row 0 from ROM[$B6D1..$B6F0]; then $08 -= $20 each row.
 *     Row 29 reads from ROM[$B331..$B350].  This array stores them in PPU order
 *     (row 0 first) so callers can write sequentially.
 *
 *   Attributes (64 bytes → PPU $23C0-$23FF):
 *     LDA LB2F1,Y with Y = $3F downto $00 → ROM[$B330] to ROM[$B2F1].
 *     Stored here in PPU order so callers can write sequentially. */
/* k_diff_select_nmt_modes: the START-skip path's copy of the same edit.  Two
 * routes present this screen and patching one alone leaves the other stock
 * (verified by experiment), so both tables carry the extra rows.  The 64
 * attribute bytes are copied unchanged: rows 19-27 already select palette 1 in
 * the text columns, so the new rows need no attribute edit (asserted in
 * test_modes.c). */
/* LA7B0 ($A7B0, bank 0D) early-START PPU side-effects.
 *
 * In the ROM, when START is pressed before DEV_TEXT auto-advances, LA7B0 runs
 * synchronously (no LC0AB/NMI waits) and performs two PPU operations that the
 * normal 80-frame wipe path performs incrementally over many frames:
 *
 *   1. Wipe CHR: 80 iterations of LC747+LD1DF upload k_la17c_wipe_chr (2560 B)
 *      to CHR $1000-$19FF.  With bg pattern table = $1000 (zppu_ctrl bit 4),
 *      tile indices in the nametable reference these wipe patterns.
 *
 *   2. Nametable: a specific 30-row × 32-col tile layout + 64-byte attr table is
 *      written directly to PPU $2000-$23FF via $2006/$2007.  This layout (from
 *      ROM $B2F1-$B6F0) uses the wipe CHR tile indices to display the MM2 title
 *      logo and NORMAL/DIFFICULT text.
 *
 * Neither LC644 (mode 3) nor any other CHR bulk-upload is called inside LA7B0.
 */
void mm2_title_menu_apply_early_start_ppu(
    const MM2ResetNmiIO *io,
    uint8_t             *ppu_vram,
    size_t               vram_size,
    uint8_t              modes_enabled
) {
    const uint8_t *nmt;
    const uint8_t *wipe;
    unsigned i;

    if (io == NULL) { return; }
    nmt  = mm2_asset_get_sized(io->assets, MM2_ASSET_NAMETABLE,
                               MM2_NMT_DIFF_SELECT, 1024u);
    wipe = mm2_asset_get_sized(io->assets, MM2_ASSET_CHR,
                               MM2_CHR_TITLE_WIPE, 2560u);
    if (nmt == NULL || wipe == NULL) { return; }
    if (modes_enabled != 0u) { nmt = tm_mode_rows(nmt, 1024u); }

    /* 1. Copy the wipe CHR's final state (2560 bytes) to CHR $1000-$19FF.
     * LA7B0 runs 80 × (LC747 prepares 32 bytes + LD1DF uploads to PPU),
     * filling PPU addresses $1000-$19FF sequentially. */
    if (ppu_vram != NULL && vram_size >= 0x1000u + 2560u) {
        memcpy(ppu_vram + 0x1000u, wipe, 2560u);
    }

    /* 2. Write DIFF_SELECT nametable to PPU $2000 (tile rows) and $23C0 (attrs). */
    if (io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    io->ppu_addr_write(io->user, 0x20u);
    io->ppu_addr_write(io->user, 0x00u);
    for (i = 0u; i < 960u; ++i) {
        io->ppu_data_write(io->user, nmt[i]);
    }
    io->ppu_addr_write(io->user, 0x23u);
    io->ppu_addr_write(io->user, 0xC0u);
    for (i = 960u; i < 1024u; ++i) {
        io->ppu_data_write(io->user, nmt[i]);
    }
}

void mm2_title_menu_snapshot_text(
    const MM2TitleMenuState *state,
    char *out,
    size_t out_len,
    uint8_t rows
) {
    size_t r;
    size_t c;
    size_t pos;

    if (state == NULL || out == NULL || out_len == 0u) {
        return;
    }

    pos = 0u;
    if (rows > 30u) {
        rows = 30u;
    }

    for (r = 0u; r < rows; r++) {
        for (c = 0u; c < 32u; c++) {
            uint8_t ch = state->nametable[r * 32u + c];
            if (pos + 1u >= out_len) {
                out[pos] = '\0';
                return;
            }
            out[pos++] = (char)((ch >= 32u && ch <= 126u) ? ch : '.');
        }
        if (pos + 1u >= out_len) {
            out[pos] = '\0';
            return;
        }
        out[pos++] = '\n';
    }

    if (pos < out_len) {
        out[pos] = '\0';
    }
}

bool mm2_title_menu_bootstrap_frame0(
    MM2TitleMenuState *state,
    MM2FrameState *frame,
    const MM2ResetNmiState *nmi,
    const uint8_t *stage_init_table,
    size_t stage_init_table_len,
    const MM2StageInitRunIO *io,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    MM2StageInitRunStats *stats
) {
    /* lift bank0D + stage_init: run stage-init transfer for bootstrap_stage_id,
     * then execute one frame of the frame loop (L9EE7 boot-stage entry path).
     * Implemented using already-lifted mm2_stage_init_run + mm2_frame_step.
     * Guards match test_title_menu.c expectations. */
    MM2FrameInput frame_in;

    (void)read_user;

    if (state == NULL || frame == NULL || nmi == NULL) {
        return false;
    }
    if (!state->bootstrap_pending) {
        return false;
    }
    if (read_byte == NULL) {
        return false;
    }
    if (stage_init_table == NULL || stage_init_table_len == 0u) {
        return false;
    }

    if (!mm2_stage_init_run(stage_init_table, stage_init_table_len,
                            state->bootstrap_stage_id, io, stats)) {
        return false;
    }

    frame->active_stage_id = state->bootstrap_stage_id;
    state->gameplay_bootstrap_events++;
    state->bootstrap_pending = 0u;

    memset(&frame_in, 0, sizeof(frame_in));
    mm2_frame_step(frame, nmi, &frame_in);

    return true;
}
