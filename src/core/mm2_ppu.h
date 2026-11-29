#ifndef MM2_PPU_H
#define MM2_PPU_H

/*
 * mm2_ppu.h — Concrete NES PPU state for the MM2 C model.
 *
 * The NES PPU exposes its VRAM through two memory-mapped registers:
 *   $2006 — VRAM address (written twice: hi byte then lo byte)
 *   $2007 — VRAM data  (read/write; auto-increments address after each access)
 *
 * MM2ResetNmiIO already carries ppu_addr_write / ppu_data_write /
 * ppu_data_read callbacks that model these register writes. MM2PPUState is
 * the concrete backing store: a flat 16 KB array mirroring the PPU's
 * addressable space ($0000-$3FFF), plus the two-byte address latch.
 *
 * Usage in tests:
 *   MM2PPUState ppu;
 *   MM2ResetNmiIO io;
 *   mm2_ppu_init(&ppu);
 *   mm2_ppu_attach_io(&ppu, &io);   // wires the three callbacks; sets io.user=&ppu
 *   // ... call lifted functions that use nmi_io->ppu_addr_write etc. ...
 *   // Assert on ppu.vram[$2000] etc.
 *
 * IMPORTANT: mm2_ppu_attach_io sets io->user = &ppu.  If the same io struct
 * is also used for joy/bankswitch callbacks that need a different user pointer,
 * create a wrapper harness and wire each callback individually.
 */

#include "mm2_types.h"
#include "core/mm2_reset_nmi.h"

/* ── PPU address space size ──────────────────────────────────────────────── */
#define MM2_PPU_VRAM_SIZE  0x4000u   /* 16 KB: $0000-$3FFF */

/* ── Concrete PPU state ──────────────────────────────────────────────────── */
typedef struct MM2PPUState {
    uint8_t  vram[MM2_PPU_VRAM_SIZE]; /* flat PPU address space ($0000-$3FFF) */
    uint16_t addr;                    /* current VRAM address (set by $2006 ×2) */
    uint8_t  addr_latch;              /* 0=expecting hi byte, 1=expecting lo byte */
    /* PPUCTRL bit2: VRAM address auto-increment after each $2007 access --
     * 1 (across) or 32 (down).  MM2 uses the down mode for LD1F9's tile-pair
     * writes: `$D1F9: lda $F7 / ora #$04 / sta $2000` sets it in the HARDWARE
     * register without storing back to the $F7 shadow, and LD223 clears it
     * again at the tail.  32 when set, anything else means 1. */
    uint8_t  addr_inc;
    uint8_t  nt_mirror;               /* 0=four-screen (default), 2=MMC1 vertical ($2800=$2000,$2C00=$2400), 3=MMC1 horizontal ($2400=$2000,$2C00=$2800) */
} MM2PPUState;

/* ── Lifecycle ────────────────────────────────────────────────────────────── */

/* Zero all VRAM and reset the address latch. */
void mm2_ppu_init(MM2PPUState *ppu);

/* ── Direct state operations ─────────────────────────────────────────────── */

/* Model a $2006 write.  First call sets address bits 8-13 (hi);
 * second call sets bits 0-7 (lo) and latches the address. */
void mm2_ppu_addr_write(MM2PPUState *ppu, uint8_t value);

/* Model a $2007 write.  Stores `data` at ppu->vram[addr & 0x3FFF], then
 * increments addr by 1 (horizontal mode; the game always uses mode 0). */
void mm2_ppu_data_write(MM2PPUState *ppu, uint8_t data);

/* Model a $2007 read.  Returns the byte at ppu->vram[addr & 0x3FFF], then
 * increments addr by 1.  The NES hardware "dummy read" behaviour (first read
 * after a $2006 pair returns stale data) is NOT modelled here because all
 * callers that use the dummy-read pattern already account for it explicitly. */
uint8_t mm2_ppu_data_read(MM2PPUState *ppu);

/* ── MM2ResetNmiIO callback wrappers ─────────────────────────────────────── */
/* These have the MM2PpuAddrWriteFn / MM2PpuDataWriteFn / MM2PpuDataReadFn
 * signatures and cast `user` to MM2PPUState *.  They are suitable for
 * direct assignment to MM2ResetNmiIO fields. */

void    mm2_ppu_cb_addr_write(void *user, uint8_t value);
void    mm2_ppu_cb_data_write(void *user, uint8_t value);
uint8_t mm2_ppu_cb_data_read (void *user);

/* ── Convenience: wire all three callbacks into an io struct ─────────────── */
/* Sets io->ppu_addr_write, io->ppu_data_write, io->ppu_data_read and
 * io->user = ppu.  Other fields of *io are left unchanged.
 * NOTE: this overwrites io->user; see the IMPORTANT note at the top. */
void mm2_ppu_attach_io(MM2PPUState *ppu, MM2ResetNmiIO *io);

/* The RGB (3 bytes) the renderer draws NES colour `nes_color` (0-63) with. */
const uint8_t *mm2_ppu_sys_rgb(uint8_t nes_color);

/* ── Pixel renderer ──────────────────────────────────────────────────────── */

#define MM2_PPU_SCREEN_W  256u   /* pixels per scanline */
#define MM2_PPU_SCREEN_H  240u   /* visible scanlines   */

/* Render one 256×240 frame to out_rgba (RGBA8888, row-major, top-left first).
 *
 * Expected ppu->vram[] layout (written by the game via $2006/$2007):
 *   $0000-$0FFF  CHR pattern table 0 (tiles 0-255 × 16 bytes each)
 *   $1000-$1FFF  CHR pattern table 1 (tiles 0-255 × 16 bytes each)
 *   $2000-$23FF  Nametable 0 — left screen  (960 B tiles + 64 B attributes)
 *   $2400-$27FF  Nametable 1 — right screen (960 B tiles + 64 B attributes)
 *   $3F00-$3F1F  Palette RAM (32 NES color-index bytes; written by LD0F5)
 *
 * MM2 uses vertical mirroring throughout: $2800-$2BFF mirrors $2000,
 * $2C00-$2FFF mirrors $2400.  Nametable scrolling is purely horizontal.
 *
 * oam_256: pointer to frame->oam_0200[256] (64 sprites × 4 bytes each:
 *          byte 0=Y, byte 1=tile, byte 2=attr, byte 3=X).
 *          May be NULL — sprites are skipped.
 *
 * scroll_x: horizontal scroll 0-255 (wraps across NT0↔NT1 at pixel 256).
 * scroll_y: vertical scroll 0-239; MM2 always passes 0 during gameplay.
 *
 * ppuctrl: shadow of PPU $2000 (from nmi->zppu_ctrl):
 *   bit 0 — base nametable X select (0=$2000, 1=$2400)
 *   bit 3 — sprite pattern table   (0=$0000, 1=$1000)
 *   bit 4 — BG pattern table       (0=$0000, 1=$1000)
 *   bit 5 — sprite height           (0=8×8,  1=8×16)
 *
 * ppumask: shadow of PPU $2001 (from nmi->zppu_mask):
 *   bit 3 — show background  (0=black)
 *   bit 4 — show sprites     (0=hide)
 *
 * out_rgba: caller-supplied 256×240×4-byte output buffer (RGBA, A=255).
 *           Must not be NULL. */
void mm2_ppu_render(const MM2PPUState *ppu,
                    const uint8_t *oam_256,
                    uint8_t scroll_x,
                    uint8_t scroll_y,
                    uint8_t ppuctrl,
                    uint8_t ppumask,
                    uint8_t *out_rgba);

/* As mm2_ppu_render, plus a SPILL of extra sprites drawn behind the 64 real
 * ones -- the sprite-limit-removal path (MM2FrameState.oam_extra /
 * .oam_extra_len; see spr_nolimit there).
 *
 * oam_extra:       extra_sprites * 4 bytes in the same Y/tile/attr/X layout as
 *                  hardware OAM.  May be NULL.
 * extra_sprites:   how many of them to draw; 0 makes this identical to
 *                  mm2_ppu_render, which is exactly what that now forwards.
 *
 * Priority: the spill is painted BEFORE oam_256, so every real hardware sprite
 * still wins over every spilled one, and sprite 0 still wins over all.  That
 * ordering is what makes the toggle additive -- turning it on can only fill in
 * pixels the stock frame left to the background, never repaint one the stock
 * frame had already decided.
 *
 * Note there is no 8-sprites-per-scanline limit in either entry point: this
 * renderer never had one, so the hardware's per-scanline dropout is already
 * absent and the OAM budget is the only sprite loss the toggle has to undo. */
void mm2_ppu_render_ex(const MM2PPUState *ppu,
                       const uint8_t *oam_256,
                       const uint8_t *oam_extra,
                       unsigned extra_sprites,
                       uint8_t scroll_x,
                       uint8_t scroll_y,
                       uint8_t ppuctrl,
                       uint8_t ppumask,
                       uint8_t *out_rgba);

#endif /* MM2_PPU_H */
