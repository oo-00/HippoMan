/* mm3_video.h -- Mega Man 3's picture, scanline by scanline
 * (docs/MM3_PORT_PLAN.md, N0).
 *
 * MM3 splits its screen with the MMC3 IRQ: mid-frame writes to PPUCTRL,
 * PPUSCROLL, PPUADDR and the CHR registers (the title-to-select scroll, the
 * pause menu, Gamma, the ending...).  MM2's renderer (mm2_ppu.h) takes one
 * scroll per frame, which cannot draw those frames, so MM3 has its own:
 *
 *   1. mm3_video_frame steps the PPU's scroll registers (the internal v, t,
 *      fine x and write toggle) and the mapper through one frame's writes,
 *      each stamped with its scanline and dot, and applies the PPU's own
 *      per-line updates (the Y increment at dot 256, the horizontal copy at
 *      257, the vertical copy on the pre-render line).  It records the state
 *      each visible line is drawn with.
 *   2. mm3_video_render draws the 240 lines from that record: background
 *      from the nametables, CHR from mm3.nes through each line's CHR banks,
 *      sprites evaluated per line with the hardware's 8-per-line limit
 *      (lifted with the "no flicker" option: mm3_video_render_ex).
 *
 * A line is drawn with the state at dot 321 of the line before it (when
 * the PPU starts fetching it).  A line a write lands inside of (its fetch
 * window, dot 321 of the line before to dot 256) is flagged `midline` and
 * drawn by the PPU's own timeline instead: a tile fetched every 8 dots, two
 * ahead of the picture, with v as it is at that dot (coarse X stepping
 * after each fetch, nothing fetched while rendering is off), and the fine X
 * and the mask as they are at each pixel's dot.
 */
#ifndef MM3_VIDEO_H
#define MM3_VIDEO_H

#include <stdint.h>

#include "core/mm3_mmc3.h"

/* A write, when it happened: line -21..-2 is vblank (241-260), -1 the
 * pre-render line, 0-239 the picture; dot 0-340. */
typedef struct {
    int16_t  line;
    uint16_t dot;
    uint16_t addr;                    /* $2000/$2001/$2005/$2006, or $8000-$FFFF (the mapper);
                                       * $2008: a $2007 read (the MM1 lift's only), val 1 if
                                       * mid-picture (v's coarse X and Y stepped while rendering) */
    uint8_t  val;
    uint8_t  thread;                  /* the game thread's (the port's own record): not timed */
} Mm3VideoWrite;

/* The PPU's scroll state and the mapper, carried from frame to frame. */
typedef struct {
    uint16_t v, t;
    uint8_t  fine_x, w;
    uint8_t  ctrl, mask;
    Mm3Mmc3  mapper;
} Mm3VideoRegs;

/* What one visible line is drawn with. */
typedef struct {
    uint16_t v, t;
    uint8_t  fine_x, w, ctrl, mask;
    uint8_t  midline;                 /* a write landed during this line's fetches */
    Mm3Mmc3  mapper;
    /* For a midline line: the writes in its fetch window (dot 321 of the
     * line before to dot 256), into the frame's list -- valid while the
     * frame's writes are. */
    const Mm3VideoWrite *mid_w;
    uint16_t mid_n;
} Mm3VideoLine;

/* One register write as the PPU/mapper sees it (no timing). */
void mm3_video_write(Mm3VideoRegs *r, uint16_t addr, uint8_t val);

/* One frame from the NMI (line -21) to the end of line 239: the writes (in
 * order) applied at their times, and each line's state recorded.  The write
 * toggle is cleared first (the NMI reads PPUSTATUS). */
void mm3_video_frame(Mm3VideoRegs *r, const Mm3VideoWrite *w, unsigned n, Mm3VideoLine lines[240]);

/* Draws the frame into out_rgba (256 x 240, RGBA).  ciram is the PPU's 2 KB
 * of nametable RAM (mapped by each line's mirroring), pal the 32 palette
 * bytes, oam the 256 bytes of sprite memory. */
void mm3_video_render(const uint8_t ciram[0x800], const uint8_t pal[32], const Mm3Rom *rom,
                      const Mm3VideoLine lines[240], const uint8_t oam[256], uint8_t *out_rgba);

/* The "no flicker" display option (the settings' no_sprite_limit, which
 * MM2 shares; docs/FEATURE_MODES_PLAN.md).  Display only: it changes what is
 * DRAWN, never a game's RAM, nametables, palette, OAM or CHR.
 *
 * nolimit set: every sprite in range of a line is drawn, not the first 8,
 * and `extra` (nextra sprites in OAM's Y/tile/attr/X layout: the ones a
 * game emitted past its 64-entry OAM, its "spill") is drawn behind the 64.
 * nolimit 0 is mm3_video_render to the byte, extras ignored.
 *
 * mm3_video_nolimit is the process's setting (0, the hardware, unless a
 * host turns it on); each game's machine_render passes it here with its
 * spill.  mm3_video_stats counts the last render: the sprite rows drawn,
 * how many were extras, and the lines with more than 8 sprites in range
 * (the gate's measure, tools/flickersweep.py). */
typedef struct {
    unsigned drawn;                   /* sprite rows drawn (one per sprite per line) */
    unsigned extra;                   /* ... of them from the spill */
    unsigned lines_over8;             /* lines with more than 8 sprites in range */
} Mm3VideoStats;

extern int mm3_video_nolimit;
extern Mm3VideoStats mm3_video_stats;

void mm3_video_render_ex(const uint8_t ciram[0x800], const uint8_t pal[32], const Mm3Rom *rom,
                         const Mm3VideoLine lines[240], const uint8_t oam[256],
                         const uint8_t *extra, unsigned nextra, int nolimit, uint8_t *out_rgba);

/* A game's spill (host-only; never in its RAM): with mm3_video_nolimit on,
 * each game's sprite draw goes on past a full OAM into buf -- a copy of the
 * ROM's emit, side-effect free (locals for its RAM temporaries, nothing
 * stepped) -- where the ROM's stops.  The OAM DMA latches it (shown) for the
 * picture, but only while the DMA'd page is still the one the spill was
 * made against (page): anything else that rewrote OAM since -- a scene, a
 * cleared page, a lag's half-drawn one -- shows no spill, never a stale
 * one.  A draw pass marks it stale as it starts (mm3_spill_reset): its
 * first sprite past the OAM starts it anew; until then the last pass's
 * stands for a DMA of the page it was made against (a lag's NMI before the
 * pass has drawn anything). */
#define MM3_SPILL_MAX 192
typedef struct {
    uint16_t n, shown_n;
    uint8_t  fresh;                   /* a new pass began: the next add starts buf over */
    uint8_t  wrapped;                 /* this pass's OAM cursor wrapped (a game's own use) */
    uint8_t  buf[MM3_SPILL_MAX * 4];
    uint8_t  shown[MM3_SPILL_MAX * 4];
    uint8_t  page[256];               /* OAM's page as the spill was last added to */
} Mm3Spill;

void mm3_spill_reset(Mm3Spill *s);
/* One sprite past the game's full OAM; page2 its OAM page now. */
void mm3_spill_add(Mm3Spill *s, const uint8_t *page2, uint8_t y, uint8_t tile, uint8_t attr, uint8_t x);
/* The OAM DMA of page2 (256 bytes): what the next pictures draw. */
void mm3_spill_latch(Mm3Spill *s, const uint8_t *page2);

/* ---- Widescreen (docs/WIDESCREEN_PLAN.md §3) -------------------------------
 * The 400 x 240 view for MM1 and MM3-MM6: the game's own 256 picture
 * (`centre`, mm3_video_render's) in the middle and a 72-px wing each side.
 * The wings are not in the nametables (the games stream only the 256
 * window), so each engine supplies `bg`: a PURE read of its stage map --
 * the tile and 2-bit palette at world pixel column wx, nametable row
 * `row` (0-29) -- returning 0 where the wing is black (past the room).
 * cam_x is the engine's camera; the picture's own scroll (the lines' most
 * common one) is what is used, at the screen nearest cam_x -- a game's RAM
 * can be a frame ahead of the picture its NMI latched.
 * Each wing line is drawn with that line's own fine Y, CHR banks, mask and
 * palette, as the centre's line was; a line drawn mid-change (midline) or
 * whose horizontal scroll is not the camera's (a split: a status strip,
 * parallax) has black wings.  Then the sprites in `spr` (the first listed
 * on top): plain ones (alpha 0) only in the wings, ghosts (alpha > 0)
 * blended anywhere.  Display only: nothing of a game's is written. */
#define MM3_WIDE_VIEW_W 400u
#define MM3_WIDE_WING_W 72u
typedef struct {
    int16_t x;                        /* screen X: 0 the centre's first column */
    uint8_t y, tile, attr;            /* as OAM (y one less than the first line) */
    uint8_t alpha;                    /* 0 a live sprite, else a ghost's opacity */
    uint8_t slot;                     /* an enemy's object slot (it can fade out), else $FF */
} Mm3WideSprite;
typedef int (*Mm3WideBg)(const void *user, long wx, unsigned row, uint8_t *tile, uint8_t *pal);

/* The line record mm3_video_render_ex last drew with (each game's render
 * keeps its own in static storage): what mm3_video_wide needs right after. */
extern const Mm3VideoLine *mm3_video_last_lines;
/* A FILE *: mm3_video_wide_check lists each mismatch there (diagnosis). */
extern void *mm3_video_wide_diag;

void mm3_video_wide(const uint8_t pal[32], const Mm3Rom *rom, const Mm3VideoLine lines[240],
                    long cam_x, Mm3WideBg bg, const void *user,
                    const Mm3WideSprite *spr, unsigned nspr,
                    const uint8_t *centre, uint8_t *out);

/* The gate for an engine's `bg` (the plan's §3.4): on every line the wings
 * would be drawn on, its first pixel row of each tile row (fine Y 0), the
 * 32 tiles of the centre window decoded by `bg` against the nametable the
 * game streamed (tile and attribute palette).  The mismatches, -1 when no
 * line qualified.  *ntiles (if not NULL): the tiles compared. */
int mm3_video_wide_check(const uint8_t ciram[0x800], const Mm3VideoLine lines[240], long cam_x,
                         Mm3WideBg bg, const void *user, unsigned *ntiles);

#endif /* MM3_VIDEO_H */
