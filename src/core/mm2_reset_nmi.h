#ifndef MM2_RESET_NMI_H
#define MM2_RESET_NMI_H

#include "mm2_types.h"

typedef void (*MM2BackgroundPaletteFn)(void *user);
typedef void (*MM2JoyPollFn)(void *user, uint8_t *joy1, uint8_t *joy2);
typedef void (*MM2BankswitchFn)(void *user, uint8_t bank_value);
typedef void (*MM2JoyStrobeFn)(void *user, uint8_t value);
typedef uint8_t (*MM2JoyReadBitFn)(void *user, uint8_t port);
typedef void (*MM2PpuAddrWriteFn)(void *user, uint8_t value);
typedef void (*MM2PpuDataWriteFn)(void *user, uint8_t value);
typedef uint8_t (*MM2PpuDataReadFn)(void *user);
/* Advance the $4A ($D0C6) PRNG one NMI step; the host owns $4A (it lives in the
 * frame struct), so LC07F calls this once per rendered frame. */
typedef void (*MM2AdvancePrngFn)(void *user);

/* Forward declaration: the NMI/PPU layer needs only an opaque handle, so it
 * does not take a dependency on the asset container's definition. */
struct MM2AssetPack;

typedef struct MM2ResetNmiIO {
    MM2BackgroundPaletteFn background_palette;
    MM2JoyPollFn joy_poll;
    MM2JoyStrobeFn joy_strobe;
    MM2JoyReadBitFn joy_read_bit;
    MM2PpuAddrWriteFn ppu_addr_write;
    MM2PpuDataWriteFn ppu_data_write;
    MM2PpuDataReadFn ppu_data_read;
    MM2BankswitchFn bankswitch;
    MM2AdvancePrngFn advance_prng;
    void *user;
    /* Where ROM-derived content comes from: nametables, CHR, palettes and
     * text are read from the player's own extracted assets, never from a copy
     * baked into this source tree (docs/COPYRIGHT_COMPLIANCE.md).  NULL means
     * a caller supplied no assets, and the routines that need them write
     * nothing at all -- there is deliberately no built-in fallback, because a
     * fallback is exactly the baked copy we are removing. */
    const struct MM2AssetPack *assets;
} MM2ResetNmiIO;

typedef struct MM2ResetNmiState {
    uint8_t zppu_ctrl;
    uint8_t zppu_mask;

    uint8_t znmi_wait;
    uint8_t znmi_frame;

    uint8_t zjoy1_pressed;
    uint8_t zjoy2_pressed;
    uint8_t zjoy1_pressed_frame;
    uint8_t zjoy2_pressed_frame;
    uint8_t zjoy1_pressed_bits;
    uint8_t zjoy2_pressed_bits;
    uint8_t z1b_screen_update_count;
    /* $47 — the LD1DF stream byte count, and the ONLY meaning of $47.  The
     * NMI runs it to zero (LD1ED: sta $2007 / dec $47 / bne), so it is 0 on
     * every frame boundary.  LC573 reads it to decide whether an extra
     * LC07F sync is needed.  Modelling it as a second "screen update mode"
     * field left it permanently armed after the dragon fight. */
    uint8_t z47_stream_upload_count;
    uint8_t z3a_palette_latch;
    uint8_t nmi_palette_stream[32];
    uint8_t nmi_ld11b_hdr_0300[16];
    uint8_t nmi_ld11b_hdr_0304[16];
    uint8_t nmi_ld11b_addr_0308[16];
    uint8_t nmi_ld11b_addr_030c[16];
    uint8_t nmi_ld11b_seed_0350[16];
    uint8_t nmi_ld11b_stream_0310[64];
    uint8_t nmi_ld181_stream_0302[16];
    uint8_t nmi_ld181_base_0300;
    uint8_t nmi_ld181_base_0301;
    uint8_t nmi_ld181_attr_0312;
    uint8_t nmi_ld181_attr_0313;
    uint8_t nmi_ld181_attr_mask_0314;
    uint8_t nmi_ld181_attr_bits_0315[4];
    uint8_t nmi_ld1df_addr_03b6;
    uint8_t nmi_ld1df_addr_03b7;
    uint8_t nmi_ld1df_stream_03b8[256];
    /* Port: 2x2-tile nametable writes (MM1's Yellow Devil body, M8; MM1's
     * aobject_ppu_address/data with zyellow_devil_object_tiles_flag): tiles
     * 0-1 at addr, 2-3 at addr + $20.  Flushed each NMI; 0 in stock runs. */
    uint8_t  port_nt_n;
    uint16_t port_nt_addr[16];
    uint8_t  port_nt_data[16][12];
    uint8_t  port_nt_len[16];       /* 0: a 2x2 cell (4 bytes); else a row of
                                       this many bytes (the Wily Machine's)  */

    /* bg_scroll_y: background Y scroll value to pass to mm2_ppu_render.
     * Must be set from z22_scroll by mm2_title_menu_step during SCROLL_IN1,
     * SCROLL_IN2, and APPROACH.  Read by mm2_host_bg_pal_cb in place of the
     * hardcoded 0u.  Stays 0 until the wiring is implemented — that is the
     * bug these tests exist to discover. */
    uint8_t bg_scroll_y;

    /* render_ppuctrl: the $F7 value the host renderer must display.
     * Unlike zppu_ctrl (which holds the golden/registerafter-timeline value,
     * where $F7 LAGS one frame behind $AE), render_ppuctrl is re-derived from
     * the CURRENT zae_mode at the end of each step, so it pairs consistently
     * with bg_scroll_y (current z22) — i.e. it is exactly what THIS step's
     * LC0AB NMI uploads to PPU $2000.  Set by mm2_title_menu_step; read by
     * mm2_host_bg_pal_cb.  Zero until first set (host falls back to zppu_ctrl). */
    uint8_t render_ppuctrl;

    /* mmc1_mirror: live MMC1 control-register mirroring bits (0-1) as last set
     * via the ROM's Home_MMC1Control ($C05D / LC05D) writes.  3 = horizontal
     * ($2000 top, $2800 bottom distinct), any other value = vertical
     * ($2800 mirrors $2000).  Gameplay default is $0E→vertical; the Wily-UFO /
     * castle reveal (L9678) sets $0F→horizontal so its pre-loaded $2800 castle
     * page is visible, then restores $0E→vertical at $99C0.  Read by
     * mm2_host_bg_pal_cb to drive ppu.nt_mirror.  Zero = vertical (default). */
    uint8_t mmc1_mirror;

    /* pause_menu_active: presentation hint (non-golden).  Set while the
     * pause/weapon-select menu loop (L90EC) runs — the game clears the gameplay
     * sprites during it — so the host can suppress its own overlays. */
    uint8_t pause_menu_active;

    /* LD1F9: sprite CHR tile upload (gated by $51). */
    /* z51 = 0 means no upload; 1..16 = Mode A (forward write); bit7 set = Mode B. */
    uint8_t z51_sprite_upload_count;
    /* z54: 0 = Mode A or B; nonzero = Mode C (attr read-modify-write). */
    uint8_t z54_sprite_attr_flag;
    /* Per-sprite arrays (1-indexed in ROM; C model uses 0-based: [0] = slot y=1). */
    uint8_t nmi_ld1f9_y_03b5[16];   /* PPU addr hi for each sprite slot */
    uint8_t nmi_ld1f9_x_03bb[16];   /* PPU addr lo for each sprite slot */
    uint8_t nmi_ld1f9_tile_03c1[16];/* Tile index pair base for each slot (Mode A) */
    /* LD1F9 Mode C: tile write address lo byte ($03BC, mutated per call).
     * Hi byte for tile writes is shared with LD1DF: nmi_ld1df_addr_03b6 ($03B6). */
    uint8_t nmi_ld1f9_addr_03bc;
    /* LD1F9 Mode C: attribute PPU address and R-M-W mask/bits. */
    uint8_t nmi_ld1f9_attr_03c2;
    uint8_t nmi_ld1f9_attr_03c8;
    uint8_t nmi_ld1f9_attr_mask_03d4;
    uint8_t nmi_ld1f9_attr_bits_03ce; /* recomputed from PPU read when z54 bit7 set */

    uint8_t reset_latch;
    bool irq_disabled;
    bool jumped_to_init;

    /* LC289: object state clear ($05AA,$05A7,$05A9,$05A8,$AA,$B1) */
    uint8_t zaa;               /* $AA: nonzero = player dead / no live objects */
    uint8_t zb0_mode;          /* $B0: game-mode register; cleared to 0 by LC1F0 stage-exit */
    uint8_t zb1_stage;         /* $B1: $FE=stage active, $FF=exiting, $02+=advance */
    uint8_t zfe_repeat_timer;  /* $FE: button auto-repeat timer (password input LA389:
                                *   increments while direction held, reset to 0 on change,
                                *   fires at 24 then resets to 8 for continuous repeat) */
    uint8_t z05aa_obj_dead;    /* $05AA: player dead latch */
    uint8_t z05ab_boss_seq;    /* $05AB: boss sequence countdown counter (set to $0C by L9A10, dec'd by L98AB) */
    uint8_t z05a6_drain_sub;   /* $05A6: boss-defeat HP-drain subcounter (L8063 special/Wily path) */
    uint8_t z05a7_obj_hi;      /* $05A7: active object source address hi */
    uint8_t z05a9_obj_lo;      /* $05A9: active object source address lo */
    uint8_t z05a8_obj_bank;    /* $05A8: active object source bank */

    /* Set by the gameplay loops when they run the $4A ($D0C6) PRNG epilogue
     * themselves at the top of the frame (before object/boss AI reads $4A), so
     * the host NMI callback skips its post-logic copy for that frame.  On real
     * hardware the NMI PRNG runs before the main loop's logic; the C loops read
     * $4A during logic, so the update must precede it, not follow it. */
    uint8_t z4a_prng_loop_owned;

    /* LC427: palette animation ($43,$44,$3A,$0354,$0355,$0356,$0376) */
    uint8_t z43_pal_frame;           /* $43: animation frame index (wraps at pal_frame_count_0354) */
    uint8_t z44_pal_sub;             /* $44: sub-frame counter (resets on each advance) */
    uint8_t pal_frame_count_0354;    /* $0354: number of frames in animation sequence */
    uint8_t pal_step_speed_0355;     /* $0355: game-frames per animation advance (0=disabled) */
    uint8_t pal_table_0376[256];     /* $0376: 16 bytes per frame, up to 16 frames */
    uint8_t pal_out_0356[32];        /* $0356–$0375: BG palette [0..15] + sprite palette [16..31] */
} MM2ResetNmiState;

void mm2_reset_irq_entry(MM2ResetNmiState *state);
void mm2_reset_body(MM2ResetNmiState *state);

/* LC289: clear object/stage state at stage entry.
 * ROM: lda #$00 / sta $05AA/$05A7/$05A9/$05A8/$AA; lda #$FE / sta $B1 */
void mm2_object_state_clear_lc289(MM2ResetNmiState *state);

/* LC427: advance palette animation one game-frame.
 * ROM: gated by $AA (skip if nonzero) and $0355 (disabled if zero).
 * Advances $43 every ($0355+1) frames, copies 16 bytes from $0376 to $0356,
 * also syncs $0356 alias into nmi_palette_stream[0..15], bumps $3A. */
void mm2_palette_anim_lc427(MM2ResetNmiState *state);

/* LD0D7 ($D0D7): strobe and read both joystick ports into zjoy1/zjoy2_pressed.
 * ROM: stx $4016 (strobe), 8-bit serial read from $4016/x for ports 1 and 0.
 * Uses io->joy_strobe + joy_read_bit if available, else joy_poll. */
void mm2_joy_read_ld0d7(MM2ResetNmiState *state, const MM2ResetNmiIO *io);

/* LC07F ($C07F): main-thread frame-sync — advance one NMI frame.
 * ROM: save joy prev → jsr LC427 → arm $1D → spin for NMI → jsr LD0D7 → edge bits → bankswitch.
 * In C the NMI spin is collapsed: PPU work is done inline via the NMI-side helpers.
 * return_bank: bank to restore after sync (ROM callers use $0E). */
void mm2_frame_sync_lc07f(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
);

/* LC0AB ($C0AB): same frame-sync body as LC07F, but returns to bank $0D. */
/* A forced-blank frame: present a host frame WITHOUT running the NMI body,
 * advancing $1C or stepping the $4A PRNG.  Use for the frames the ROM's
 * blocking, NMI-off uploads (LC644 / LA87E / ...) consume. */
void mm2_frame_blank_lc0ab(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io
);

void mm2_frame_sync_lc0ab(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io
);

/* LC0D7 ($C0D7): NMI wait with PPU rendering enabled, joy registers preserved.
 * ROM: push $23/$24/$27 → $F8|=$1E → sta $2001 → arm $1D → spin → pop → bankswitch.
 * Enables BG+sprites in PPU mask (zppu_mask |= $1E). Joy inputs unchanged.
 * Called by LC352/LC819 for frame-pacing extra wait when $FC catches $FB. */
void mm2_nmi_render_wait_lc0d7(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
);

/* LC100 ($C100): call LC07F exactly count times.
 * ROM: pha / jsr LC07F / pla / sec / sbc #$01 / bne loop.
 * LC07F bankswitches to $0E on each iteration. count=0 is a no-op. */
void mm2_frame_wait_n_lc100(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t count
);

void mm2_nmi_signal(MM2ResetNmiState *state);
void mm2_nmi_screen_update_ld11b(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
/* LD181 ($D181): mode-B screen update — writes two 8-byte nametable strips plus
 * attribute read-modify-write. Called by LD11B when bit7 of z1b_screen_update_count set. */
void mm2_nmi_screen_update_mode_b_ld181(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
void mm2_nmi_palette_upload_ld0f5(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
void mm2_nmi_stream_upload_ld1df(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
void mm2_nmi_sprite_upload_ld1f9(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
/* LD223 ($D223): sprite-upload common epilogue — clears z51 count and bit2 of zppu_ctrl.
 * ROM: sty $51 / lda $F7 / and #$FB / sta $2000 / rts */
void mm2_nmi_sprite_upload_epilogue_ld223(MM2ResetNmiState *state);
/* LD239 ($D239): Mode B per-slot CHR tile-pair write.
 * Writes PPU addr (y_03b5[slot], x_03bb[slot]) then tile_lo and tile_lo+1.
 * Called twice per slot from Mode B: first with tile_lo=$E4 then with $E6. */
void mm2_nmi_sprite_upload_b_slot_ld239(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t slot,
    uint8_t tile_lo
);
void mm2_nmi_wait_prepare(MM2ResetNmiState *state, const MM2ResetNmiIO *io);
bool mm2_nmi_wait_try_complete(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
);

#endif
