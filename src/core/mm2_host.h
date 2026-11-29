#ifndef MM2_HOST_H
#define MM2_HOST_H

#include <stdint.h>

#include "core/mm2_ppu.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_frame_loop.h"

/* ── MM2HostCtx ─────────────────────────────────────────────────────────────
 * Bundles the PPU VRAM model with borrowed pointers to the frame / NMI state
 * that the game engine updates each tick.
 *
 * Usage:
 *   MM2HostCtx    host;
 *   MM2ResetNmiIO io = {0};
 *   mm2_host_init(&host);
 *   host.frame = &frame_state;   // borrowed — must outlive all callbacks
 *   host.nmi   = &nmi_state;     // borrowed — must outlive all callbacks
 *   mm2_host_attach(&host, &io); // wires all PPU + present callbacks
 *
 * Each time the game completes an NMI frame (background_palette fires), the
 * host calls mm2_ppu_render() and — if present != NULL — hands the resulting
 * RGBA buffer to the caller. */

/* Called once per rendered frame; rgba is the 256×240×4 output buffer owned
 * by the MM2HostCtx (valid only for the duration of the callback). */
typedef void (*MM2FramePresentFn)(void *user, const uint8_t *rgba);

typedef struct MM2HostCtx {
    MM2PPUState              ppu;          /* VRAM model, fed by game via io */
    const MM2FrameState     *frame;        /* borrowed — OAM, scroll X */
    const MM2ResetNmiState  *nmi;          /* borrowed — zppu_ctrl/mask */
    MM2FramePresentFn        present;      /* frame-ready sink; may be NULL */
    void                    *present_user;
    uint8_t                  rgba[MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u];
} MM2HostCtx;

/* Zero-initialise host and reset its embedded PPU. */
void mm2_host_init(MM2HostCtx *host);

/* Wire host into io:
 *   io->ppu_addr_write   → mm2_ppu_addr_write(&host->ppu, …)
 *   io->ppu_data_write   → mm2_ppu_data_write(&host->ppu, …)
 *   io->ppu_data_read    → mm2_ppu_data_read(&host->ppu)
 *   io->background_palette → render frame + call host->present
 *   io->user             → host
 * Other io fields are left unchanged. */
void mm2_host_attach(MM2HostCtx *host, MM2ResetNmiIO *io);

#endif /* MM2_HOST_H */
