#include <string.h>

#include "core/mm2_ppu.h"

/* ── NES system palette (64 entries, RGB, standard NTSC 2C02 approximation) */
static const uint8_t k_nes_sys_pal[64][3] = {
    /* $00 */ { 84, 84, 84}, /* $01 */ {  0, 30,116}, /* $02 */ {  8, 16,144}, /* $03 */ { 48,  0,136},
    /* $04 */ { 68,  0,100}, /* $05 */ { 92,  0, 48}, /* $06 */ { 84,  4,  0}, /* $07 */ { 60, 24,  0},
    /* $08 */ { 32, 42,  0}, /* $09 */ {  8, 58,  0}, /* $0A */ {  0, 64,  0}, /* $0B */ {  0, 60,  0},
    /* $0C */ {  0, 50, 60}, /* $0D */ {  0,  0,  0}, /* $0E */ {  0,  0,  0}, /* $0F */ {  0,  0,  0},

    /* $10 */ {152,150,152}, /* $11 */ {  8, 76,196}, /* $12 */ { 48, 50,236}, /* $13 */ { 92, 30,228},
    /* $14 */ {136, 20,176}, /* $15 */ {160, 20,100}, /* $16 */ {152, 34, 32}, /* $17 */ {120, 60,  0},
    /* $18 */ { 84, 90,  0}, /* $19 */ { 40,114,  0}, /* $1A */ {  8,124,  0}, /* $1B */ {  0,118, 40},
    /* $1C */ {  0,102,120}, /* $1D */ {  0,  0,  0}, /* $1E */ {  0,  0,  0}, /* $1F */ {  0,  0,  0},

    /* $20 */ {236,238,236}, /* $21 */ { 76,154,236}, /* $22 */ {120,124,236}, /* $23 */ {176, 98,236},
    /* $24 */ {228, 84,236}, /* $25 */ {236, 88,180}, /* $26 */ {236,106,100}, /* $27 */ {212,136, 32},
    /* $28 */ {160,170,  0}, /* $29 */ {116,196,  0}, /* $2A */ { 76,208, 32}, /* $2B */ { 56,204,108},
    /* $2C */ { 56,180,204}, /* $2D */ { 60, 60, 60}, /* $2E */ {  0,  0,  0}, /* $2F */ {  0,  0,  0},

    /* $30 */ {236,238,236}, /* $31 */ {168,204,236}, /* $32 */ {188,188,236}, /* $33 */ {212,178,236},
    /* $34 */ {236,174,236}, /* $35 */ {236,174,212}, /* $36 */ {236,180,176}, /* $37 */ {228,196,144},
    /* $38 */ {204,210,120}, /* $39 */ {180,222,120}, /* $3A */ {168,226,144}, /* $3B */ {152,226,180},
    /* $3C */ {160,214,228}, /* $3D */ {160,162,160}, /* $3E */ {  0,  0,  0}, /* $3F */ {  0,  0,  0}
};

void mm2_ppu_init(MM2PPUState *ppu)
{
    if (ppu == NULL) { return; }
    memset(ppu->vram, 0, sizeof(ppu->vram));
    ppu->addr       = 0u;
    ppu->addr_latch = 0u;   /* expecting hi byte next */
}

void mm2_ppu_addr_write(MM2PPUState *ppu, uint8_t value)
{
    if (ppu == NULL) { return; }

    if (ppu->addr_latch == 0u) {
        /* First write: set bits 8-13 (only the low 6 bits of value are used
         * by the NES; bits 14-15 are forced to 0 giving a 14-bit address). */
        ppu->addr = (uint16_t)(((uint16_t)(value & 0x3Fu) << 8)
                               | (ppu->addr & 0x00FFu));
        ppu->addr_latch = 1u;
    } else {
        /* Second write: set bits 0-7 and latch the address. */
        ppu->addr = (uint16_t)((ppu->addr & 0xFF00u) | (uint16_t)value);
        ppu->addr_latch = 0u;
    }
}

void mm2_ppu_data_write(MM2PPUState *ppu, uint8_t data)
{
    uint16_t idx;
    if (ppu == NULL) { return; }
    idx = ppu->addr & (MM2_PPU_VRAM_SIZE - 1u);
    ppu->vram[idx] = data;
    /* NES palette RAM: $3F10/$3F14/$3F18/$3F1C are the same physical locations
     * as $3F00/$3F04/$3F08/$3F0C (the universal-background-colour slots).
     * Writes to the sprite-palette copies ($3F1x where x = 0,4,8,C) must also
     * update the BG-palette copies so that pal_rgb(ppu, 0) reflects the last
     * write.  Condition: palette range ($3Fxx), bit4=1, bits[1:0]=0. */
    if ((idx & 0xFF00u) == 0x3F00u && (idx & 0x0013u) == 0x0010u) {
        ppu->vram[idx ^ 0x0010u] = data;
    }
    ppu->addr = (uint16_t)((ppu->addr +
                            ((ppu->addr_inc == 32u) ? 32u : 1u)) & 0x3FFFu);
}

uint8_t mm2_ppu_data_read(MM2PPUState *ppu)
{
    uint8_t value;
    if (ppu == NULL) { return 0u; }
    value = ppu->vram[ppu->addr & (MM2_PPU_VRAM_SIZE - 1u)];
    ppu->addr = (uint16_t)((ppu->addr + 1u) & 0x3FFFu);
    return value;
}

/* ── Callback wrappers ───────────────────────────────────────────────────── */

void mm2_ppu_cb_addr_write(void *user, uint8_t value)
{
    mm2_ppu_addr_write((MM2PPUState *)user, value);
}

void mm2_ppu_cb_data_write(void *user, uint8_t value)
{
    mm2_ppu_data_write((MM2PPUState *)user, value);
}

uint8_t mm2_ppu_cb_data_read(void *user)
{
    return mm2_ppu_data_read((MM2PPUState *)user);
}

void mm2_ppu_attach_io(MM2PPUState *ppu, MM2ResetNmiIO *io)
{
    if (ppu == NULL || io == NULL) { return; }
    io->ppu_addr_write = mm2_ppu_cb_addr_write;
    io->ppu_data_write = mm2_ppu_cb_data_write;
    io->ppu_data_read  = mm2_ppu_cb_data_read;
    io->user           = ppu;
}

/* ── Pixel renderer ──────────────────────────────────────────────────────── */

/* Helper: read a palette RAM byte and convert to RGB.
 * Palette RAM lives at $3F00-$3F1F in PPU VRAM.
 * The value stored is a 6-bit NES color index into k_nes_sys_pal[]. */
static const uint8_t *pal_rgb(const MM2PPUState *ppu, unsigned entry)
{
    uint8_t idx = ppu->vram[0x3F00u + (entry & 0x1Fu)] & 0x3Fu;
    return k_nes_sys_pal[idx];
}

const uint8_t *mm2_ppu_sys_rgb(uint8_t nes_color)
{
    return k_nes_sys_pal[nes_color & 0x3Fu];
}

/* Helper: write one RGBA pixel to out_rgba at screen position (px, py). */
static void put_pixel(uint8_t *out_rgba,
                      unsigned px, unsigned py,
                      const uint8_t *rgb)
{
    uint8_t *p = out_rgba + (py * MM2_PPU_SCREEN_W + px) * 4u;
    p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2]; p[3] = 0xFFu;
}

void mm2_ppu_render(const MM2PPUState *ppu,
                    const uint8_t *oam_256,
                    uint8_t scroll_x,
                    uint8_t scroll_y,
                    uint8_t ppuctrl,
                    uint8_t ppumask,
                    uint8_t *out_rgba)
{
    mm2_ppu_render_ex(ppu, oam_256, NULL, 0u,
                      scroll_x, scroll_y, ppuctrl, ppumask, out_rgba);
}

void mm2_ppu_render_ex(const MM2PPUState *ppu,
                       const uint8_t *oam_256,
                       const uint8_t *oam_extra,
                       unsigned extra_sprites,
                       uint8_t scroll_x,
                       uint8_t scroll_y,
                       uint8_t ppuctrl,
                       uint8_t ppumask,
                       uint8_t *out_rgba)
{
    /* bg_opaque[py*W+px] = 1 if BG painted an opaque pixel; used for sprite
     * priority.  Static to keep it off the stack (60 KB). */
    static uint8_t bg_opaque[MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H];

    unsigned px, py;
    unsigned bg_chr_base;
    unsigned spr_chr_base;

    if (ppu == NULL || out_rgba == NULL) { return; }

    bg_chr_base  = (ppuctrl & 0x10u) ? 0x1000u : 0x0000u;
    spr_chr_base = (ppuctrl & 0x08u) ? 0x1000u : 0x0000u;

    /* ── Pass 1: Background ──────────────────────────────────────────────── */
    for (py = 0u; py < MM2_PPU_SCREEN_H; ++py) {
        for (px = 0u; px < MM2_PPU_SCREEN_W; ++px) {
            unsigned offset = py * MM2_PPU_SCREEN_W + px;

            if ((ppumask & 0x08u) == 0u) {
                /* BG rendering disabled — black output, no opaque pixels. */
                uint8_t *p = out_rgba + offset * 4u;
                p[0] = 0u; p[1] = 0u; p[2] = 0u; p[3] = 0xFFu;
                bg_opaque[offset] = 0u;
                continue;
            }

            /* World pixel position: 9-bit X with horizontal-scroll wrapping.
             * Y uses NES horizontal mirroring: the two nametables are stacked
             * vertically — NT_A at wy 0-239 ($2000/$2400), NT_B at wy 240-479
             * ($2800/$2C00).  Do NOT mask wy to 8 bits before the NT select. */
            unsigned wx   = ((unsigned)px + (unsigned)scroll_x) & 0x1FFu;
            unsigned wy   = (unsigned)py + (unsigned)scroll_y;
            unsigned nt_y_base = (ppuctrl >> 1u) & 1u; /* ppuctrl bit 1: 0=NT_A first, 1=NT_B first */
            unsigned nt_y_flip = (wy >= 240u) ? 1u : 0u; /* cross the 240-row boundary */
            unsigned wy_local  = nt_y_flip ? wy - 240u : wy; /* 0-239 within selected NT row */

            /* Tile indices within the selected nametable. */
            unsigned tile_col = (wx >> 3u) & 0x1Fu;
            unsigned tile_row = wy_local >> 3u;         /* 0-29 within NT */
            unsigned fine_x   = wx & 7u;
            unsigned fine_y   = wy_local & 7u;

            /* Nametable select: ppuctrl bit 0 = base X-NT; wx bit 8 flips X;
             * (ppuctrl bit 1) ^ nt_y_flip = effective vertical NT bank.
             * MM2 uses horizontal mirroring: $2000=$2400 (mirrored), $2800=$2C00.
             * The horizontal-scroll X-flip is still active within each row. */
            unsigned nt_sel  = ((ppuctrl & 0x01u) ^ ((wx >> 8u) & 1u)) & 1u;
            unsigned nt_base = 0x2000u + (nt_y_base ^ nt_y_flip) * 0x0800u + nt_sel * 0x0400u;

            /* MMC1 vertical mirroring (gameplay): $2800≡$2000, $2C00≡$2400.  A
             * vertical scroll wraps onto the same physical NT, so map the
             * Y-flipped ($2800/$2C00) read back by clearing address bit 11. */
            if (ppu->nt_mirror == 2u) { nt_base &= ~0x0800u; }
            else if (ppu->nt_mirror == 3u) { nt_base &= ~0x0400u; }

            /* Fetch tile index from nametable. */
            uint8_t tile_idx = ppu->vram[nt_base + tile_row * 32u + tile_col];

            /* Fetch attribute byte (one byte covers 4×4 tiles = 32×32 px). */
            unsigned attr_addr = nt_base + 0x3C0u
                                 + (tile_row >> 2u) * 8u
                                 + (tile_col >> 2u);
            uint8_t  attr_byte = ppu->vram[attr_addr];
            unsigned attr_shift = ((tile_row & 2u) ? 4u : 0u)
                                 | ((tile_col & 2u) ? 2u : 0u);
            unsigned pal_hi = (attr_byte >> attr_shift) & 3u;

            /* Fetch 2 CHR bitplanes for this row of the tile. */
            unsigned chr_lo_addr = bg_chr_base + (unsigned)tile_idx * 16u + fine_y;
            uint8_t  chr_lo = ppu->vram[chr_lo_addr];
            uint8_t  chr_hi = ppu->vram[chr_lo_addr + 8u];

            /* Combine bitplanes into 2-bit pixel value. */
            unsigned bit     = 7u - fine_x;
            unsigned pix_val = (((unsigned)chr_lo >> bit) & 1u)
                              | ((((unsigned)chr_hi >> bit) & 1u) << 1u);

            /* Palette lookup. Entry 0 = backdrop (universal background). */
            unsigned pal_entry = (pix_val == 0u) ? 0u : (pal_hi * 4u + pix_val);
            put_pixel(out_rgba, px, py, pal_rgb(ppu, pal_entry));
            bg_opaque[offset] = (pix_val != 0u) ? 1u : 0u;
        }
    }

    /* ── Pass 2: Sprites ─────────────────────────────────────────────────── */
    if ((ppumask & 0x10u) == 0u) { return; }
    if (oam_extra == NULL) { extra_sprites = 0u; }
    if (oam_256 == NULL && extra_sprites == 0u) { return; }

    {
        unsigned spr_h = (ppuctrl & 0x20u) ? 16u : 8u; /* 8×8 or 8×16 */
        /* One reverse walk over [spill | hardware OAM] as a single list, so
         * sprite 0 is still painted last and wins, and every spilled sprite is
         * painted before (i.e. loses to) every real one.  si < 64 indexes
         * oam_256; si >= 64 indexes the spill. */
        int total = (int)((oam_256 != NULL ? 64u : 0u) + extra_sprites);
        int si;

        for (si = total - 1; si >= 0; --si) {
            const uint8_t *oam;
            if (oam_256 == NULL) {
                oam = oam_extra + (unsigned)si * 4u;
            } else if (si < 64) {
                oam = oam_256 + (unsigned)si * 4u;
            } else {
                oam = oam_extra + (unsigned)(si - 64) * 4u;
            }
            uint8_t spr_y    = oam[0];
            uint8_t spr_tile = oam[1];
            uint8_t spr_attr = oam[2];
            uint8_t spr_x    = oam[3];
            unsigned row;

            /* $EF and above: sprite is off the visible area. */
            if (spr_y >= 0xEFu) { continue; }

            /* Sprite occupies scanlines spr_y+1 .. spr_y+spr_h (exclusive). */
            for (row = 0u; row < spr_h; ++row) {
                unsigned screen_y = (unsigned)spr_y + 1u + row;
                unsigned spr_row;
                uint16_t chr_addr;
                uint8_t  chr_lo, chr_hi;
                unsigned col;

                if (screen_y >= MM2_PPU_SCREEN_H) { continue; }

                /* Vertical flip: bit 7 of attr. */
                spr_row = (spr_attr & 0x80u) ? (spr_h - 1u - row) : row;

                /* CHR address: 8×16 uses tile bit 0 to select pattern table. */
                if (spr_h == 16u) {
                    unsigned pt = ((unsigned)spr_tile & 1u) ? 0x1000u : 0x0000u;
                    unsigned tn = (unsigned)spr_tile & 0xFEu;
                    if (spr_row >= 8u) { tn += 1u; spr_row -= 8u; }
                    chr_addr = (uint16_t)(pt + tn * 16u + spr_row);
                } else {
                    chr_addr = (uint16_t)(spr_chr_base
                                         + (unsigned)spr_tile * 16u + spr_row);
                }

                chr_lo = ppu->vram[chr_addr];
                chr_hi = ppu->vram[(uint16_t)(chr_addr + 8u)];

                for (col = 0u; col < 8u; ++col) {
                    unsigned screen_x = (unsigned)spr_x + col;
                    unsigned bit, pix_val, offset;
                    unsigned pal_entry;

                    if (screen_x >= MM2_PPU_SCREEN_W) { break; }

                    /* Horizontal flip: bit 6 of attr. */
                    bit = (spr_attr & 0x40u) ? col : (7u - col);

                    pix_val = (((unsigned)chr_lo >> bit) & 1u)
                            | ((((unsigned)chr_hi >> bit) & 1u) << 1u);
                    if (pix_val == 0u) { continue; } /* transparent */

                    offset = screen_y * MM2_PPU_SCREEN_W + screen_x;

                    /* Priority: bit 5 = 1 → behind background; skip if BG
                     * has an opaque pixel here. */
                    if ((spr_attr & 0x20u) && bg_opaque[offset]) { continue; }

                    /* Sprite palette entries at $3F10+. */
                    pal_entry = 0x10u
                              + ((unsigned)spr_attr & 3u) * 4u
                              + pix_val;
                    put_pixel(out_rgba, screen_x, screen_y,
                              pal_rgb(ppu, pal_entry));
                }
            }
        }
    }
}
