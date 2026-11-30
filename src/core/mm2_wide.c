/* mm2_wide.c -- MM2's widescreen wings; see mm2_wide.h. */
#include "core/mm2_wide.h"

#include <string.h>

int mm2_wide_bg_tile(const uint8_t *bank, size_t bank_len, unsigned page,
                     unsigned tx, unsigned ty, uint8_t *tile, uint8_t *pal)
{
    size_t  so = 0x0500u + (size_t)page * 0x40u + (size_t)(tx >> 2) * 8u + (ty >> 2);
    size_t  mo;
    uint8_t blk, mt, at;
    unsigned q;

    if (bank == NULL || so >= bank_len || tx > 31u || ty > 29u) { return 0; }
    blk = bank[so];
    mo  = (size_t)blk * 4u + ((tx >> 1) & 1u) * 2u + ((ty >> 1) & 1u);  /* TL BL TR BR */
    if (mo >= bank_len || 0x0400u + (size_t)blk >= bank_len) { return 0; }
    mt  = bank[mo];
    at  = bank[0x0400u + blk];
    q   = ((ty >> 1) & 1u) * 2u + ((tx >> 1) & 1u);
    *tile = (uint8_t)(mt * 4u + (tx & 1u) * 2u + (ty & 1u));
    *pal  = (uint8_t)((at >> (q * 2u)) & 3u);
    return 1;
}

int mm2_wide_ok(const MM2FrameState *frame, const MM2ResetNmiState *nmi)
{
    if (frame == NULL || nmi == NULL) { return 0; }
    if (nmi->render_ppuctrl != 0u) { return 0; }          /* title / menu screens */
    if (nmi->pause_menu_active != 0u) { return 0; }       /* the weapon menu */
    /* In a stage: what the hippo overlay keys on too (sdl_main.c).  The
     * stage select and the boss intro run with render_ppuctrl 0 as well. */
    if (frame->z2c_stage_clear < 2u || frame->z2c_stage_clear > 0x0Au) { return 0; }
    if ((nmi->zppu_mask & 0x08u) == 0u) { return 0; }     /* background off */
    if (nmi->mmc1_mirror == 3u) { return 0; }             /* Wily UFO / castle reveal */
    if (frame->z22_scroll_phase != 0u || frame->zb6_scroll_aux1 != 0u ||
        frame->zb8_scroll_aux3 != 0u || frame->zae_scroll_mode != 0u) { return 0; }
    if (frame->mm1obj.force_flag != 0u || (frame->mm1obj.shake & 1u) != 0u) { return 0; }
    /* After a vertical pan or a boss door, the game moves the camera into the
     * new section ~33 frames before it updates the section's bounds ($14/$15).
     * Until it does, the bounds are the old section's, so a wing would show
     * the old section's screen beside the new one; keep the wings black. */
    if (frame->z20_scroll_x_hi < frame->z14_arena_left_bound ||
        frame->z20_scroll_x_hi > frame->z15_arena_right_bound) { return 0; }
    return 1;
}

/* One background pixel row of tile (tile, pal) into out (8 RGBA pixels, from
 * px0 to px1 exclusive). */
static void tile_row(const MM2PPUState *ppu, unsigned chr_base, uint8_t tile, uint8_t pal,
                     unsigned fy, unsigned px0, unsigned px1, uint8_t *out, uint8_t *opq)
{
    const uint8_t *p = &ppu->vram[chr_base + (unsigned)tile * 16u + fy];
    unsigned px;
    for (px = px0; px < px1; ++px) {
        unsigned bit = 7u - px;
        unsigned c   = ((p[0] >> bit) & 1u) | (((p[8] >> bit) & 1u) << 1);
        uint8_t  nes = ppu->vram[0x3F00u + (c ? pal * 4u + c : 0u)] & 0x3Fu;
        const uint8_t *rgb = mm2_ppu_sys_rgb(nes);
        out[0] = rgb[0]; out[1] = rgb[1]; out[2] = rgb[2]; out[3] = 255u;
        out += 4;
        *opq++ = (uint8_t)(c != 0u);
    }
}

/* The wing sprites, over the wing background: only wing columns, only where
 * the section is (lo..hi in view X), behind opaque BG when attr bit5 says so. */
static void wing_sprites(const MM2PPUState *ppu, uint8_t ppuctrl, const MM2WideSprite *spr,
                         unsigned nspr, long vlo, long vhi, const uint8_t *opaque, uint8_t *out)
{
    const unsigned W = MM2_WIDE_VIEW_W, WING = MM2_WIDE_WING_W;
    unsigned h = (ppuctrl & 0x20u) ? 16u : 8u, k;
    unsigned base = (ppuctrl & 0x08u) ? 0x1000u : 0u;

    for (k = nspr; k-- > 0u; ) {                       /* the first listed is drawn last */
        const MM2WideSprite *s = &spr[k];
        unsigned row;
        if (s->y >= 0xEFu) { continue; }
        for (row = 0u; row < h; ++row) {
            unsigned sy = (unsigned)s->y + 1u + row, r = (s->attr & 0x80u) ? h - 1u - row : row;
            unsigned addr, col;
            if (sy >= MM2_PPU_SCREEN_H) { continue; }
            if (h == 16u) {
                unsigned tn = (s->tile & 0xFEu) + (r >= 8u ? 1u : 0u);
                addr = ((s->tile & 1u) ? 0x1000u : 0u) + tn * 16u + (r & 7u);
            } else {
                addr = base + (unsigned)s->tile * 16u + r;
            }
            for (col = 0u; col < 8u; ++col) {
                long     vx = (long)s->x + (long)WING + (long)col;   /* view column */
                unsigned bit = (s->attr & 0x40u) ? col : 7u - col, c;
                int      centre = vx >= (long)WING && vx < (long)(WING + MM2_PPU_SCREEN_W);
                if (vx < 0L || vx >= (long)W) { continue; }
                if (centre && s->alpha == 0u) { continue; }     /* the centre is the ROM's */
                if (vx < vlo || vx >= vhi) { continue; }
                c = ((ppu->vram[addr] >> bit) & 1u) | (((ppu->vram[addr + 8u] >> bit) & 1u) << 1);
                if (c == 0u) { continue; }
                if ((s->attr & 0x20u) && !centre && opaque[sy * W + (unsigned)vx]) { continue; }
                {
                    const uint8_t *rgb = mm2_ppu_sys_rgb(ppu->vram[0x3F10u + (s->attr & 3u) * 4u + c] & 0x3Fu);
                    uint8_t *p = out + ((size_t)sy * W + (size_t)vx) * 4u;
                    if (s->alpha == 0u) {
                        p[0] = rgb[0]; p[1] = rgb[1]; p[2] = rgb[2];
                    } else {                                     /* a ghost: blended */
                        unsigned a = s->alpha, i;
                        for (i = 0u; i < 3u; ++i) {
                            p[i] = (uint8_t)((p[i] * (255u - a) + rgb[i] * a) / 255u);
                        }
                    }
                    p[3] = 255u;
                }
            }
        }
    }
}

void mm2_wide_compose(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                      const MM2PPUState *ppu, const uint8_t *bank, size_t bank_len,
                      const MM2WideSprite *spr, unsigned nspr,
                      const uint8_t *centre, uint8_t *out)
{
    static uint8_t opaque[MM2_WIDE_VIEW_W * MM2_PPU_SCREEN_H];
    const unsigned W = MM2_WIDE_VIEW_W, WING = MM2_WIDE_WING_W, NW = MM2_PPU_SCREEN_W;
    unsigned y;
    int      ok = mm2_wide_ok(frame, nmi) && ppu != NULL && bank != NULL;
    long     cam = 0, lo = 0, hi = 0;
    unsigned chr = 0u;

    if (ok) {
        cam = (long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo;
        lo  = (long)frame->z14_arena_left_bound * 256L;
        hi  = ((long)frame->z15_arena_right_bound + 1L) * 256L;
        chr = (nmi->zppu_ctrl & 0x10u) ? 0x1000u : 0u;
        if (hi <= lo) { ok = 0; }
    }

    for (y = 0u; y < MM2_PPU_SCREEN_H; ++y) {
        uint8_t *row = out + (size_t)y * W * 4u;
        int      side;
        memcpy(row + (size_t)WING * 4u, centre + (size_t)y * NW * 4u, (size_t)NW * 4u);
        for (side = 0; side < 2; ++side) {
            unsigned sx0 = side ? WING + NW : 0u;   /* the wing's first view column */
            unsigned sx  = sx0;
            memset(row + (size_t)sx0 * 4u, 0, (size_t)WING * 4u);
            memset(opaque + (size_t)y * W + sx0, 0, WING);
            if (!ok) { continue; }
            while (sx < sx0 + WING) {
                long     wx = cam + (long)sx - (long)WING;          /* world pixel */
                unsigned fx = (unsigned)(wx & 7L);
                unsigned n  = 8u - fx;
                uint8_t  tile, pal;
                if (n > sx0 + WING - sx) { n = sx0 + WING - sx; }
                if (wx >= lo && wx < hi &&
                    mm2_wide_bg_tile(bank, bank_len, (unsigned)(wx >> 8),
                                     (unsigned)((wx >> 3) & 31L), y >> 3, &tile, &pal)) {
                    tile_row(ppu, chr, tile, pal, y & 7u, fx, fx + n, row + (size_t)sx * 4u,
                             opaque + (size_t)y * W + sx);
                }
                sx += n;
            }
        }
    }
    if (ok && spr != NULL && nspr > 0u && (nmi->zppu_mask & 0x10u)) {
        wing_sprites(ppu, nmi->zppu_ctrl, spr, nspr, lo - cam + (long)WING, hi - cam + (long)WING,
                     opaque, out);
    }
}

int mm2_wide_check(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                   const MM2PPUState *ppu, const uint8_t *bank, size_t bank_len)
{
    long cam, wx0, wx;
    int  bad = 0;

    if (!mm2_wide_ok(frame, nmi) || ppu == NULL || bank == NULL) { return -1; }
    /* A one-screen section (a shaft, a boss room) has black wings, so what
     * the decoder makes of it never shows; skip it.  (Shafts are where the
     * game is still streaming a new screen for ~30 frames after a pan.) */
    if (frame->z15_arena_right_bound <= frame->z14_arena_left_bound) { return -1; }
    cam = (long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo;
    wx0 = cam >> 3;
    for (wx = wx0; wx <= (cam + 255L) >> 3; ++wx) {
        unsigned page = (unsigned)(wx >> 5), tx = (unsigned)(wx & 31L), ty;
        unsigned nt   = (page & 1u) ? 0x2400u : 0x2000u;
        for (ty = 0u; ty < 30u; ++ty) {
            uint8_t tile, pal, at, vpal;
            if (!mm2_wide_bg_tile(bank, bank_len, page, tx, ty, &tile, &pal)) { ++bad; continue; }
            at   = ppu->vram[nt + 0x3C0u + (ty >> 2) * 8u + (tx >> 2)];
            vpal = (uint8_t)((at >> ((((ty >> 1) & 1u) * 2u + ((tx >> 1) & 1u)) * 2u)) & 3u);
            if (ppu->vram[nt + ty * 32u + tx] != tile || vpal != pal) { ++bad; }
        }
    }
    return bad;
}
