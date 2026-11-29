#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/mm2_host.h"
#include "core/mm2_ppu.h"

/* ── Callback stubs ─────────────────────────────────────────────────────── */

static void mm2_host_ppu_addr_write_cb(void *user, uint8_t value)
{
    mm2_ppu_addr_write(&((MM2HostCtx *)user)->ppu, value);
}

static void mm2_host_ppu_data_write_cb(void *user, uint8_t value)
{
    MM2HostCtx *host = (MM2HostCtx *)user;
    /* PPUCTRL bit2 selects the $2007 auto-increment: 1 across, 32 down.  The
     * core mirrors the ROM's window for it -- mm2_nmi_sprite_upload_ld1f9 sets
     * bit2 ($D1F9 `lda $F7 / ora #$04 / sta $2000`) and LD223 clears it -- so
     * read it here.  Without this every "down" tile-pair write landed
     * horizontally: quickman f1734 put the ROM's $2520 byte at $2501. */
    host->ppu.addr_inc =
        (host->nmi != NULL && (host->nmi->zppu_ctrl & 0x04u) != 0u) ? 32u : 1u;
    mm2_ppu_data_write(&host->ppu, value);
}

static uint8_t mm2_host_ppu_data_read_cb(void *user)
{
    return mm2_ppu_data_read(&((MM2HostCtx *)user)->ppu);
}

/* Called at the end of every NMI frame (after palette + stream uploads).
 * Renders one 256×240 frame and fires the host present callback. */
static void mm2_host_bg_pal_cb(void *user)
{
    MM2HostCtx *host = (MM2HostCtx *)user;
    uint8_t scroll_x = (host->frame != NULL) ? host->frame->z1f_scroll_x_lo : 0u;
    uint8_t ppuctrl  = 0u;
    uint8_t ppumask  = (host->nmi   != NULL) ? host->nmi->zppu_mask           : 0u;
    const uint8_t *oam = (host->frame != NULL) ? host->frame->oam_0200 : NULL;

    /* Display the CURRENT ($F7, scroll) pair the NMI uploads this frame.
     * render_ppuctrl is re-derived from the current zae_mode so it never
     * mixes the lagged golden $F7 with the current scroll (which flashed the
     * wrong nametable at the SI1→SI2 wrap).  Fall back to zppu_ctrl only if a
     * producer never set render_ppuctrl (it is always non-zero once set). */
    if (host->nmi != NULL) {
        ppuctrl = (host->nmi->render_ppuctrl != 0u) ? host->nmi->render_ppuctrl
                                                    : host->nmi->zppu_ctrl;
    }

    /* Gameplay horizontal scroll uses a 9-bit position: the low 8 bits are the
     * fine scroll ($1F → $2005) and the 9th bit is the base-nametable-X select
     * (PPUCTRL bit0), which the ROM NMI (LD034) derives from the coarse scroll
     * high byte: `lda $20; eor $01; and #$01; ora $F7; sta $2000` (the $01 term
     * is the B8/B9 split-scroll borrow, 0 in normal play).  The title path
     * already bakes bit0 into render_ppuctrl; the gameplay fallback path
     * (render_ppuctrl == 0) must fold z20 & 1 into bit0 here, otherwise the fine
     * scroll wrap (255→0) snaps the view 256 px and shows the stale nametable. */
    if (host->frame != NULL && host->nmi != NULL &&
        host->nmi->render_ppuctrl == 0u) {
        ppuctrl = (uint8_t)((ppuctrl & 0xFEu)
                            | (host->frame->z20_scroll_x_hi & 0x01u));
    }

    uint8_t scroll_y = (host->nmi != NULL) ? host->nmi->bg_scroll_y : 0u;

    /* Gameplay vertical scroll: the ROM NMI (LD034) writes the Y fine scroll as
     * `$22 - $B6` to $2005 and folds the NT-Y-select ($AE) into $2000.  The
     * title path pre-bakes bg_scroll_y/render_ppuctrl, so only drive this on the
     * gameplay fallback (render_ppuctrl == 0).  $B6/$B8/$AE are 0 in normal play,
     * so horizontal scrolling is unchanged; during a vertical pan $22 ramps and
     * the renderer straddles the two stacked nametables. */
    if (host->frame != NULL && host->nmi != NULL &&
        host->nmi->render_ppuctrl == 0u) {
        /* ROM LD034, exactly:
         *   lda #$00 / sta $01
         *   lda $1F / sta $00
         *   lda $B8 / beq +            ; the whole split block is skipped when
         *   sec / lda $00 / sbc $B8 / sta $00      ;  $B8 == 0
         *   lda #$00 / sbc $B9 / and #$01 / sta $01
         * +: lda $00 / sta $2005
         *   ...
         *   lda $20 / eor $01 / and #$01 / ora $F7 / ora $AE / sta $F7 / sta $2000
         *
         * $01 is the HIGH byte of the 16-bit subtraction ($20:$1F) - ($B9:$B8),
         * so $B9 is part of the page select.  Modelling only the low-byte borrow
         * (as `z1f < zb8`) inverts the page whenever $B9 is nonzero: during the
         * Guts Tank fight $B9 = $FF, and the tank's background -- drawn into
         * $2000 while $2400 is displayed -- appeared a full screen too far left,
         * already on screen and driving off to the left instead of entering from
         * the right. */
        uint8_t b8 = host->frame->zb8_scroll_aux3;
        uint8_t z01 = 0u;

        scroll_x = host->frame->z1f_scroll_x_lo;
        if (b8 != 0u) {
            uint8_t borrow = (host->frame->z1f_scroll_x_lo < b8) ? 1u : 0u;
            scroll_x = (uint8_t)(host->frame->z1f_scroll_x_lo - b8);
            z01 = (uint8_t)((0u - (unsigned int)host->frame->zb9_scroll_aux4
                             - (unsigned int)borrow) & 1u);
        }

        scroll_y = host->frame->z22_scroll_phase;
        if (host->frame->zb6_scroll_aux1 != 0u) {
            scroll_y = (uint8_t)(scroll_y - host->frame->zb6_scroll_aux1);
        }

        ppuctrl  = (uint8_t)((ppuctrl & 0xFCu)
                             | ((host->frame->z20_scroll_x_hi ^ z01) & 0x01u)
                             | (host->frame->zae_scroll_mode & 0x02u));

        /* Port: an MM1 forced scroll (the Wily Machine's body sways on the
         * BG: MM1's NMI swaps zforce_screen/_xcoord in for the scroll; 0
         * outside an MM1 boss room). */
        if (host->frame->mm1obj.force_flag != 0u) {
            scroll_x = host->frame->mm1obj.force_x;
            ppuctrl  = (uint8_t)((ppuctrl & 0xFEu) | (host->frame->mm1obj.force_screen & 1u));
        }

        /* Port: Guts Man's stomp shakes the background (MM1's NMI 7:D4F8:
         * on odd timer values x/y offsets (0,-8) (+8,0) (0,+8) (-8,0) in
         * turn; 0 outside an MM1 boss room). */
        if (host->frame->mm1obj.shake & 1u) {
            static const int8_t k_dx[4] = { 0, 8, 0, -8 };
            static const int8_t k_dy[4] = { -8, 0, 8, 0 };
            unsigned k = (host->frame->mm1obj.shake >> 1) & 3u;
            uint16_t pos = (uint16_t)(((ppuctrl & 1u) << 8) | scroll_x);
            pos = (uint16_t)((pos + (uint16_t)(int16_t)k_dx[k]) & 0x1FFu);
            scroll_x = (uint8_t)pos;
            ppuctrl  = (uint8_t)((ppuctrl & 0xFEu) | (pos >> 8));
            scroll_y = (uint8_t)(((unsigned)scroll_y + 240u + (unsigned)(int)k_dy[k]) % 240u);
        }
    }

    /* Gameplay (render_ppuctrl == 0) mirrors per the live MMC1 control value:
     * vertical ($2800≡$2000) throughout normal play, horizontal (nt_mirror 3,
     * $2000/$2800 distinct) during the Wily-UFO / castle reveal.  mmc1_mirror
     * defaults to 0, which we treat as vertical.  The title/menu manages its
     * own nametable layout, so leave it four-screen. */
    if (host->nmi != NULL && host->nmi->render_ppuctrl == 0u) {
        host->ppu.nt_mirror = (host->nmi->mmc1_mirror == 3u) ? 3u : 2u;
    } else {
        host->ppu.nt_mirror = 0u;
    }

    /* Sprite-limit removal: when the game emitted past the hardware's 64-sprite
     * OAM (MM2FrameState.spr_nolimit), those extra sprites are in oam_extra and
     * get painted behind the real ones.  oam_extra_len is 0 whenever the toggle
     * is off, so this is the stock call in that case. */
    {
        const uint8_t *oam_x = NULL;
        unsigned       oam_x_n = 0u;
        if (host->frame != NULL) {
            oam_x   = host->frame->oam_extra;
            oam_x_n = (unsigned)(host->frame->oam_extra_len / 4u);
        }
        mm2_ppu_render_ex(&host->ppu, oam, oam_x, oam_x_n,
                          scroll_x, scroll_y, ppuctrl, ppumask, host->rgba);

        /* MM2_SPR_PIXELS=<path>: per frame, how many PIXELS the spill actually
         * added, measured by rendering the same state again without it.  This
         * exists because "the spill buffer is non-empty" is NOT evidence that
         * anything reached the screen -- the renderer could be ignoring it
         * entirely and every buffer-level check would still pass.  Costs a
         * second render, so it only runs when the variable is set. */
        if (oam_x_n != 0u) {
            static FILE *pxfp = NULL;
            static int   pxtried = 0;
            if (!pxtried) {
                const char *pp = getenv("MM2_SPR_PIXELS");
                pxtried = 1;
                if (pp != NULL && pp[0] != '\0') { pxfp = fopen(pp, "w"); }
            }
            if (pxfp != NULL) {
                static uint8_t ref[MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u];
                size_t i, n = 0u;
                mm2_ppu_render_ex(&host->ppu, oam, NULL, 0u,
                                  scroll_x, scroll_y, ppuctrl, ppumask, ref);
                for (i = 0u; i < sizeof(ref); i += 4u) {
                    if (ref[i]      != host->rgba[i] ||
                        ref[i + 1u] != host->rgba[i + 1u] ||
                        ref[i + 2u] != host->rgba[i + 2u]) { n++; }
                }
                fprintf(pxfp, "SPRPX extra=%u added=%zu\n", oam_x_n, n);
                fflush(pxfp);
                /* host->rgba is untouched by the reference render, so nothing
                 * needs restoring before present(). */
            }
        }
    }

    if (host->present != NULL) {
        host->present(host->present_user, host->rgba);
    }
}

/* ── Public API ─────────────────────────────────────────────────────────── */

void mm2_host_init(MM2HostCtx *host)
{
    if (host == NULL) { return; }
    memset(host, 0, sizeof(*host));
    mm2_ppu_init(&host->ppu);
}

void mm2_host_attach(MM2HostCtx *host, MM2ResetNmiIO *io)
{
    if (host == NULL || io == NULL) { return; }
    io->ppu_addr_write    = mm2_host_ppu_addr_write_cb;
    io->ppu_data_write    = mm2_host_ppu_data_write_cb;
    io->ppu_data_read     = mm2_host_ppu_data_read_cb;
    io->background_palette = mm2_host_bg_pal_cb;
    io->user              = host;
}
