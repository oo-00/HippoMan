/* mm2_wide.h -- MM2's widescreen wings (docs/WIDESCREEN_PLAN.md §3).
 *
 * The 400-wide view is the 256 picture the game drew, centred, with a
 * 72-pixel wing on each side.  The wings are not in VRAM (the game streams
 * only what the 256 window needs), so they are decoded here straight from
 * the stage bank, the way the game's own streamer (LC96B, mm2_frame_loop.c)
 * reads it:
 *
 *   screen   $8500 + page*$40: 8 columns x 8 rows of 32x32 block ids,
 *            column-major (byte col*8 + row)
 *   block    $8000 + id*4: four 16x16 metatile ids, TL BL TR BR
 *   metatile m: tiles 4m (TL) 4m+1 (BL) 4m+2 (TR) 4m+3 (BR)
 *   attrs    $8400 + id: the block's whole attribute byte
 *
 * Everything here is PURE: it reads the frame, the PPU and the bank and
 * writes only the caller's picture.  The game's state is never touched, so
 * widescreen with the NES's own spawns stays ROM-exact (the plan's §0).
 */
#ifndef MM2_WIDE_H
#define MM2_WIDE_H

#include <stddef.h>
#include <stdint.h>

#include "core/mm2_frame_loop.h"
#include "core/mm2_ppu.h"
#include "core/mm2_reset_nmi.h"

#define MM2_WIDE_VIEW_W 400u   /* 16:9 at the 224 visible lines */
#define MM2_WIDE_WING_W 72u    /* (400 - 256) / 2 */

/* Background tile (tx 0-31, ty 0-29) of stage screen `page`: its tile number
 * and 2-bit palette.  0 when the screen lies outside the bank. */
int mm2_wide_bg_tile(const uint8_t *bank, size_t bank_len, unsigned page,
                     unsigned tx, unsigned ty, uint8_t *tile, uint8_t *pal);

/* Whether the wings can be drawn for this frame: horizontal play, nothing
 * the decoder cannot follow (vertical pans, split scrolls, forced scrolls,
 * the background off, the ~33 frames after a pan or a door when the camera
 * is already past the section bounds the game has not yet updated).  When 0
 * the wings are black. */
int mm2_wide_ok(const MM2FrameState *frame, const MM2ResetNmiState *nmi);

/* The 400x240 view: `centre` (the game's 256x240 picture) in the middle and
 * the wings decoded from `bank`, and over them the wing pieces of the live
 * objects and the ghosts (`spr`: mm2_wide_sprites, mm2_wide_ghosts; the first
 * listed is on top, so list the live ones first); columns outside the current section
 * (pages $14..$15) and frames mm2_wide_ok refuses are black. */
void mm2_wide_compose(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                      const MM2PPUState *ppu, const uint8_t *bank, size_t bank_len,
                      const MM2WideSprite *spr, unsigned nspr,
                      const uint8_t *centre, uint8_t *out);

/* The decoder against the nametable the game streamed: for the 32x30 tiles
 * of the 256 window, how many differ (tile or palette).  The widesweep gate;
 * -1 when the frame is not one mm2_wide_ok accepts, or its section is one
 * screen (its wings are black). */
int mm2_wide_check(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                   const MM2PPUState *ppu, const uint8_t *bank, size_t bank_len);

#endif /* MM2_WIDE_H */
