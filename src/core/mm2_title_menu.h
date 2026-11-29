/*
 * Title/menu screen API — a reduced state-machine model of the bank $0D
 * title/menu routines.  All the bank $0D routines below ARE lifted; this API
 * drives them through a compact MM2TitleMenuStepFn state machine rather than a
 * 1:1 call-graph re-creation, so a few display-only sub-features (e.g. the
 * password-grid OAM) are modeled as stubs.
 *
 * Confirmed bank $0D ($8000-$BFFF) entry-point map (all reachable via fixed-bank
 * dispatcher → CPU $8000 jump table at the start of bank $0D):
 *
 *   L8009 → L9EE7  MAIN TITLE/MENU sequence:
 *                     dev/credits text (LA51D on → $FE=$1F/$FF=$0A countdown) →
 *                     $2A=7, title logo animation (LCA0B loop) →
 *                     LA1E0 difficulty select ($CB=0 Normal, 1 Difficult) →
 *                     LA245 Start-press transition →
 *                     LA2C6 $2A=5 START/PASSWORD screen
 *
 *   L8000 → L8015  BOSS/WEAPON-SELECT screen: shown when returning from gameplay
 *                     with $9A boss-beaten bits set; $2A cursor grid, L82CA nav table.
 *
 *   L8003 → L90EC  WEAPON-GET animation: boss portrait fill-in screen.
 *
 *   L8006 → L9678  STAGE-SELECT / intro screen (Wily stages etc.).
 *
 * Confirmed $2A values during the L9EE7 flow:
 *   $2A = 0  dev/credits text screen  (inherits RAM-clear zero; set explicitly at L801B)
 *   $2A = 7  title logo + Normal/Difficult cursor  (set at $9F8D after dev countdown)
 *   $2A = 5  START/PASSWORD select screen  (set at LA2C6 after Start pressed)
 *
 * MM2_TM_SCREEN_MODE_STUB (value 3) is a model-only sentinel used by
 * bootstrap_frame0 / gameplay-trace harness; it is not a ROM $2A value.
 *
 * Lifted infrastructure used by bootstrap_frame0:
 *   mm2_stage_init_run, mm2_frame_step
 *
 * See docs/analysis/lift_status.json for current lift status.
 */
#ifndef MM2_TITLE_MENU_H
#define MM2_TITLE_MENU_H

#include "mm2_types.h"
#include "core/mm2_banking.h"
#include "core/mm2_frame_loop.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_stage_init.h"

#define MM2_TITLE_MENU_NAMETABLE_SIZE (32u * 30u)
#define MM2_TITLE_MENU_PALETTE_SIZE 32u
#define MM2_TITLE_MENU_ASSET_WINDOW 32u

#define MM2_TM_JOY_START ((uint8_t)0x08)
#define MM2_TM_JOY_UP ((uint8_t)0x10)
#define MM2_TM_JOY_DOWN ((uint8_t)0x20)

typedef enum MM2TitleMenuScreen {
    MM2_TM_SCREEN_DEV_TEXT        = 0, /* $2A=0: developer/credits text (L9EE7 init state) */
    MM2_TM_SCREEN_TITLE           = 7, /* $2A=7: title logo + Normal/Difficult cursor (LA1E0) */
    MM2_TM_SCREEN_MENU            = 5, /* $2A=5: START/PASSWORD select (LA2C6/LA311) */
    MM2_TM_SCREEN_PASSWORD_INPUT  = 6, /* model-only: password entry (LA357/LA389 loop) */
    MM2_TM_SCREEN_MODE_STUB       = 3  /* model-only: pre-gameplay bootstrap sentinel */
} MM2TitleMenuScreen;

/* Substate values for MM2_TM_SCREEN_TITLE ($2A=7).
 * Each maps to a phase in the L9EE7→LA277 intro flow. */
#define MM2_TM_SUB_TITLE_SCROLL_ANIM  0u  /* LA049: palette scroll loop (3 palettes × 8-frame steps) */
#define MM2_TM_SUB_TITLE_MUSIC_CUE    1u  /* LA078/LA083: music start + 5 story-text pairs + fade */
#define MM2_TM_SUB_TITLE_SCROLL_IN1   2u  /* LA0E5: scroll $22 $F0→$40 (Mega Man sliding in) */
#define MM2_TM_SUB_TITLE_SCROLL_IN2   3u  /* LA10D: scroll $22 $F0→$C0 (final approach) */
#define MM2_TM_SUB_TITLE_APPROACH     4u  /* LA13A/LA159: Mega Man walk animation */
#define MM2_TM_SUB_TITLE_WIPE         5u  /* LA17C/LA7B0: screen wipe + title reveal */
#define MM2_TM_SUB_TITLE_DIFF_WAIT    6u  /* LA1C5: post-wipe hold */
#define MM2_TM_SUB_TITLE_DIFF_SELECT  7u  /* LA1E0: Normal/Difficult cursor ($CB, $C0/$C1 timeout) */
#define MM2_TM_SUB_TITLE_WALK_OUT     8u  /* LA24E: Mega Man walk-off ($FD countdown) */
#define MM2_TM_SUB_TITLE_SCROLL_OUT   9u  /* LA277: scroll title out ($04B0/$0450 decrement) */
#define MM2_TM_SUB_TITLE_SCROLL_DELAY 10u  /* LA2A5/$3E-frame post-scroll delay before SCREEN_MENU */
#define MM2_TM_SUB_TITLE_DIFF_WIPE   11u  /* LB6F1: difficulty-select wipe animation ($06A0 0→6) */

/* Substate values for MM2_TM_SCREEN_MENU ($2A=5, LA311). */
#define MM2_TM_SUB_MENU_IDLE            0u  /* LA319: cursor blink + input wait */
#define MM2_TM_SUB_MENU_PASSWD_FADE_OUT 1u  /* LA898: palette fade-out $0356→$0F (16 frames) */
#define MM2_TM_SUB_MENU_PASSWD_FADE_IN  2u  /* LA8D4: palette fade-in $0F→LAEF9 (16 frames) */
#define MM2_TM_SUB_MENU_ENTER           3u  /* LA2C6→LA87E: nametable upload, render off (5 frames) */
#define MM2_TM_SUB_MENU_PASSWD_SCROLL   4u  /* LA9CC: horizontal scroll $2400->$2000 ($1F+=8 per 3 frames) */

/* Substate values for MM2_TM_SCREEN_PASSWORD_INPUT (LA357/LA389). */
#define MM2_TM_SUB_PW_INPUT             0u  /* LA389: cursor nav + A/B mark/clear grid */
#define MM2_TM_SUB_PW_WRONG             1u  /* LA468: invalid-password sequence → back to MENU */
#define MM2_TM_SUB_PW_POWERS            2u  /* LA4AD: valid-password powers screen → stage select */
/* Forward-declared so this header stays independent of the container's
 * definition; hosts include core/mm2_asset_pack.h themselves. */
struct MM2AssetPack;

typedef struct MM2TitleMenuState {
    /* The player's extracted assets -- nametables, CHR, palettes and the
     * intro/credit text the screens draw.  Hosts point this at the same pack
     * they put in MM2ResetNmiIO::assets.  NULL means no assets were supplied,
     * and the screens that need them draw nothing; there is no baked fallback
     * (docs/COPYRIGHT_COMPLIANCE.md). */
    const struct MM2AssetPack *assets;

    uint16_t frame_counter;
    uint8_t screen;
    uint8_t substate;   /* phase within screen; use MM2_TM_SUB_TITLE_* for SCREEN_TITLE */
    uint8_t timer;      /* ROM $FE: outer dev-text countdown (31→0) */
    uint8_t z_ff;       /* ROM $FF: inner dev-text countdown (10→1→0, then reset) */
    uint8_t z_fd;       /* ROM $FD: multi-purpose countdown ($19 start-trans, $25 blink, walk-out) */
    uint8_t z_fe;       /* ROM $FE: animation sub-counter (palette row index, wipe src hi byte) */
    uint8_t z_c8;       /* ROM $C8: MUSIC_CUE page-carry for LA553 LAAD46 reads */
    uint8_t z_music_phase; /* MUSIC_CUE sub-phase: 0=row24-write,1=row26-write,2=fade-loop */
    uint8_t menu_index; /* ROM $CB: difficulty cursor.  With modes_enabled it is
                         * the MM2BaseMode row index (0..2) and $CB is DERIVED
                         * from it (mm2_mode_derive_cb); stock it is 0/1 and the
                         * derivation is the identity, so parity is unaffected. */
    uint8_t z_cb_difficulty; /* latched $CB at DIFF_SELECT confirm; survives the START/PASSWORD menu clobbering menu_index → drives gameplay difficulty (drops/damage) */
    uint8_t z_base_mode; /* latched MM2BaseMode at the same instant; carries the
                          * Hardcore selection that $CB cannot hold. */
    /* Port modes: 0 = the ROM's two-row difficulty screen, 1 = three rows
     * (NORMAL/DIFFICULT/HARDCORE).  ZERO IS STOCK deliberately: a
     * zeroed MM2TitleMenuState behaves exactly as before, so every harness,
     * unit test and ROM-parity tape is unaffected unless it opts in.  It is the
     * player-facing app that turns this on -- the same core/app split the
     * sprite-limit toggle uses.  Never store it in MM2Settings: settings get
     * saved, and a headless run that persisted it would silently corrupt every
     * later parity measurement. */
    uint8_t modes_enabled;
    uint8_t z_c0;       /* ROM $C0: DIFF_SELECT cursor blink frame counter */
    uint8_t z_c1;       /* ROM $C1: DIFF_SELECT auto-advance countdown ($0B) */
    uint8_t z_be;       /* ROM $BE: DIFF_SELECT exit flag (0=START pressed → menu, 1=timeout → replay intro) */
    uint8_t palette_phase;
    uint8_t palette_checksum;
    uint8_t pending_menu_cue;   /* LA2F9 cue, raised when the render-off window ends */
    uint8_t pending_scroll_anim; /* transition deferred until logic_hold expires */
    uint8_t logic_hold;     /* frames to hold the state machine (ROM render-off windows) */
    uint8_t nmi_off_frames; /* transition frames that retain LA52D's $F7/$F8 */
    /* Frames the pending render-off keeps $1C frozen AFTER the frame the
     * render-off itself lands on (the host freezes that one off
     * render_off_delay==1).  0 means the default 4.
     *
     * The two title transitions need different spans, measured with probe_pc
     * MM2_PC_WATCH against probe_apu:
     *   START/LA7B0  $1C frozen 115-118, APU silent 115-118  -> 3 here
     *   natural/LA52D $1C frozen 339-343, APU silent 339-342 -> 4 here
     * The natural window holds $1C one frame longer than it silences the APU
     * because LA049's first frame (343) drives the sound driver with no NMI
     * having run, so the freeze cannot simply be read off the silence. */
    uint8_t nmi_off_len;
    /* $1C's freeze after the landing frame.  Usually the same as
     * nmi_off_frames, but the two are independent: at LA7B0 the ROM resumes
     * ticking $1C on the window's last frame, and at LA52D it keeps $1C
     * frozen for a frame the sound driver still runs on (LA049's first).
     * 0 means "same as nmi_off_frames". */
    uint8_t znmi_off_len;
    /* One-shot: LA049's first frame drives the sound driver from the main
     * loop, with no NMI having run.  It is the one frame where the APU is
     * active while $1C is frozen (probe_apu has the ROM quiet 339-342 while
     * probe_pc has $1C held 339-343), so the host cannot infer it from the
     * NMI state and the title has to say so.  Consumed by the host. */
    uint8_t la049_main_loop_audio;
    uint8_t znmi_freeze_frames;
    /* Whether $1C also freezes on the frame the pending render-off lands.
     * It does at the two L9F64 exits (LA7B0/LA52D), where the ROM disables
     * NMI ahead of that frame's NMI, and does NOT at LA2C6, where $1C is
     * still seen to tick on the landing frame.  Inferring this from the
     * delay alone gets one of the three windows wrong either way. */
    uint8_t render_off_freeze;
    uint8_t render_off_delay; /* one-shot: defer LA7B0/LA52D render-off one frame so the transition NMI still runs the $4A PRNG (ROM runs that frame's NMI before the main loop disables render) */
    uint8_t z20_scroll_x_hi; /* ROM $20/L0020: X-scroll hi = base-NT select (PPUCTRL bit0). $01 at SCREEN_MENU → display NT $2400 */
    uint8_t z1f_scroll_x_lo; /* ROM $1F/L001F: fine X-scroll lo. Ramped by LA9CC ($1F+=8) during PASSWORD scroll */
    uint8_t passwd_scroll_ctr; /* LA9CC 3-frame divider (LC0AB x3 between each $1F+=8) */

    /* Animation ZP mirrors (set/read by SCREEN_TITLE substates) */
    uint8_t z21_scroll;   /* ROM $21 lo: PPU scroll X lo byte (written by LA53C/LA5F5 via NMI) */
    uint8_t z22_scroll;   /* ROM $22 hi: PPU scroll X hi (page select 0/$40) */
    uint8_t zae_mode;     /* ROM $AE: scroll mode flag (0=off, 2=scroll-in) */
    uint8_t zbe_flag;     /* ROM $BE: bootstrap flag (0=START path, 1=timeout path) */
    uint8_t z03b6;        /* ROM $03B6 hi PPU addr for LD1DF nametable DMA */
    uint8_t z03b7;        /* ROM $03B7 lo PPU addr for LD1DF nametable DMA */
    uint8_t z0410;        /* ROM $0410: walk animation frame type for LA75F sprite */
    uint8_t z04b0_y_lo;   /* ROM $04B0: Mega Man Y position lo byte (OAM y-base; LA75F $0200,x) */
    uint8_t z0450_y_hi;   /* ROM $0450: Mega Man Y position hi byte; non-zero → sprites hidden */
    uint8_t z0690;        /* ROM $0690: approach phase counter */
    uint8_t z0660;        /* ROM $0660: building/Mega-Man scroll speed lo (init $80) */
    uint8_t z0640;        /* ROM $0640: building/Mega-Man scroll speed hi */

    /* Building animation arrays (LA6F7/LA61B/LA6D3, indices 0-14 used).
     * $0400[i]: building type (0=empty, 1=tall-city, 2=short-city)
     * $0440[i]: y hi byte (page; $FF means off-screen-top; 0 means on-screen)
     * $04A0[i]: y lo byte (pixel position within page)
     * $04C0[i]: scroll carry (sub-pixel accumulator driven by z0660)
     * OAM mirror written each frame by LA6F7 (256 bytes, 64 sprites × 4). */
    uint8_t z0400[16];
    uint8_t z0440[16];
    uint8_t z04a0[16];
    uint8_t z04c0[16];
    uint8_t oam[256];

    /* DIFF_WIPE substate: LB6F1 wipe animation state.
     * NOTE: ROM reuses $06A0 (cursor grid pos) and $0680 (remaining count)
     * for the PASSWORD_INPUT screen (LA357/LA389); the C model reuses them
     * too — same ZP addresses, mutually-exclusive screens. */
    uint8_t z06a0;        /* ROM $06A0: wipe stage / PASSWORD cursor grid pos (0..24) */
    uint8_t z0680;        /* ROM $0680: wipe sprite col / PASSWORD remaining-cell count */
    uint8_t z0681;        /* ROM $0681: wipe sprite row sub-counter (0→3 per 8 frames) */
    uint8_t z0401;        /* ROM $0401: wipe phase flag (0=delay, 1=wipe active) */

    /* PASSWORD_INPUT screen (LA357/LA389): 5×5 grid cell flags.
     * ROM $0420,x: 0=empty, non-zero=filled (dot tile $3F drawn by LA927). */
    uint8_t z0420[25];

    /* PASSWORD outcome (LA415 result → LA468 wrong / LA4AD powers).
     * pw_valid: last validation result. pw_z02: weapon bitmask ($02/$9A).
     * pw_z04: first-filled-cell index ($04). pw_delay: ROM frame-delay ctr. */
    uint8_t pw_valid;
    uint8_t pw_z02;
    uint8_t pw_z04;
    uint8_t pw_delay;

    uint8_t joy1_prev;

    uint16_t vram_upload_bytes;
    uint16_t palette_upload_writes;
    uint16_t palette_transition_events;
    uint16_t start_edge_events;
    uint16_t menu_move_events;
    uint16_t menu_confirm_events;
    uint16_t mode_stub_enter_events;
    uint16_t gameplay_bootstrap_events;
    uint16_t vram_decode_errors;
    uint16_t password_cell_events; /* PASSWORD_INPUT: A-fill/B-clear grid edits */
    uint16_t password_validate_events; /* PASSWORD_INPUT: LA415 completion passes */

    uint8_t bootstrap_pending;
    uint8_t bootstrap_stage_id;
    uint8_t nmi_primed;  /* 0 until first mm2_title_menu_step call primes zppu_ctrl=$90 */

    uint8_t nametable[MM2_TITLE_MENU_NAMETABLE_SIZE];
    uint8_t palette[MM2_TITLE_MENU_PALETTE_SIZE];
    uint8_t title_asset_window[MM2_TITLE_MENU_ASSET_WINDOW];
    uint8_t menu_asset_window[MM2_TITLE_MENU_ASSET_WINDOW];

    /* Audio cues raised by the title/intro sequence.
     * The ROM's title code calls LC051 (Home_TrackQueuePush) directly, but this
     * state machine has no MM2FrameState to reach the $0580 queue, so cues are
     * parked here and the caller forwards them with
     * mm2_title_menu_drain_tracks(). Without this the whole title/intro
     * sequence was silent: the port's first track push was the stage-select
     * tune at frame 312, where the ROM starts the title theme at frame 118. */
    uint8_t prev_substate;   /* for one-shot substate-entry cues */
    uint8_t prev_screen;
    uint8_t audio_init_done;  /* one-shot: L9EE7 startup mutes */   /* for one-shot substate-entry cues */
    uint8_t track_cue[8];
    uint8_t track_cue_count;
} MM2TitleMenuState;

/* Whether the ROM's $1C (MM2ResetNmiState::znmi_frame) is frozen this frame,
 * i.e. no NMI runs: rendering is off, or a title render-off window is open.
 * The host ORs its own boot window in; test harnesses that step the title
 * state machine directly must consult this to keep $1C honest, because
 * anything mirroring a `lda $1C` reads znmi_frame rather than a raw step
 * count (see mm2_title_nmi_frame in mm2_title_menu.c). */
uint8_t mm2_title_nmi_freeze(const MM2TitleMenuState *state,
                             const MM2ResetNmiState *nmi);

/* Initialise the title/menu state machine.
 *
 * `assets` is the player's extracted asset pack -- the source for every
 * nametable, CHR page, palette and text string these screens draw.  It is a
 * parameter rather than something a caller may forget to set because the
 * screens cannot draw anything without it: the port ships no baked copy of
 * the ROM's content (docs/COPYRIGHT_COMPLIANCE.md).  Passing NULL is legal
 * and leaves the screens blank, which is what a host with no ROM gets. */
void mm2_title_menu_init(MM2TitleMenuState *state,
                         const struct MM2AssetPack *assets);
void mm2_title_menu_set_asset_windows(
    MM2TitleMenuState *state,
    const uint8_t *title_window,
    const uint8_t *menu_window,
    size_t len
);
void mm2_title_menu_step(
    MM2TitleMenuState *state,
    MM2ResetNmiState *nmi,
    uint8_t joy1
);

/* L8009 ($8009, bank 0D): jmp-only trampoline to L9EE7.
 * ROM: L8009: jmp L9EE7  (single instruction).
 * Lifts as a forwarding wrapper to mm2_title_menu_step. */
void mm2_title_menu_entry_l8009(
    MM2TitleMenuState *state,
    MM2ResetNmiState *nmi,
    uint8_t joy1
);

/* LC557 ($C557, fixed bank): bankswitch wrapper — switches to bank 0D, calls
 * L8009 (mm2_title_menu_entry_l8009), then restores bank 0E.
 * ROM: lda #$0D / jsr Home_Bankswitch / jsr L8009 / lda #$0E /
 *      jsr Home_Bankswitch / rts */
void mm2_lc557(
    MM2BankingState *bank,
    const MM2BankingIO *bank_io,
    MM2TitleMenuState *title,
    MM2ResetNmiState *nmi,
    uint8_t joy1
);

/* L9F2C ($9F2C, bank 0D): one-time PPU nametable init for the dev-text screen.
 * Clears nametable ($2000-$23FF, 1024 bytes) then writes 4 groups from the
 * LAE95 ROM table (format per group: count, addr_hi, addr_lo, data[count]).
 * Writes go to $2147/$2181/$21CB/$2204 — all in nametable A.
 * Called once at L9EE7 init before the dev-text countdown loop. */
void mm2_title_menu_write_devtext_nametable_l9f2c(const MM2ResetNmiIO *io);

/* L9F9D ($9F9D, bank 0D): write Mega Man 2 title logo nametable to PPU.
 * Reconstructed from L9F9D (phase 1, 2-slot, z08=0x00..0x3F) and L9FBE
 * (phase 2, 1-slot +4 offset, z08=0x40..0x7F); both use bank7/$8A data.
 * CHR mode 2 must already be uploaded. Writes 960 tiles + 64 attr bytes. */
void mm2_title_menu_write_title_logo_nametable_l9f9d(const MM2ResetNmiIO *io);

/* LA2C6 ($A2C6, bank 0D): write START/PASSWORD background nametable to PPU.
 * Reconstructed from two LA87E calls (bank5, z09=$8D, $8D40-$8DBF).
 * Writes 960 tile bytes to $2000 and 64 attribute bytes to $23C0.
 * Must be called before mm2_title_menu_write_menu_nametable_la2e7. */
void mm2_title_menu_write_title_nametable_la2c6(const MM2ResetNmiIO *io);

/* LA2E7 ($A2E7, bank 0D): one-time PPU nametable write for the START/PASSWORD menu.
 * Writes 2 entries from the LAF39 ROM table (format: addr_hi, addr_lo, count, data)
 * until table index reaches $19=25.  ROM addrs are in nametable B ($25xx);
 * with horizontal mirroring, $258C→$218C and $25CC→$21CC. */
void mm2_title_menu_write_menu_nametable_la2e7(const MM2ResetNmiIO *io);

/* LA9EA ($A9EA, bank 0D): write the powers-screen background nametable to PPU.
 * The ROM decodes bank5 metatile data ($8DC0..$8DFF) via LCA0B/LC96B into a
 * blue-brick field + centred black box.  LC96B is large/blocking and shared
 * with gameplay, so the decoded result is embedded verbatim from a real-ROM
 * FCEUX capture (k_powers_nmt) and written to NT $2400 ($2400 tiles / $27C0
 * attrs).  Displayed with $20=$03 (PPUCTRL bit0=1). */
void mm2_title_menu_write_powers_nametable_la9ea(const MM2ResetNmiIO *io);

/* LA7B0 early-START PPU initialisation: apply the two PPU side-effects that
 * LA7B0 performs synchronously (no LC0AB frames run during LA7B0):
 *
 *   1. Write the complete wipe CHR final state (k_la17c_wipe_chr, 2560 bytes)
 *      directly to ppu_vram[$1000..$19FF].  LA7B0 runs 80 iterations of
 *      LC747+LD1DF which fill exactly this region.
 *
 *   2. Write the DIFF_SELECT nametable (960 tile bytes + 64 attr bytes, derived
 *      from ROM bank 0D $B2F1-$B6F0) to PPU $2000 / $23C0 via the io callbacks.
 *
 * The normal 80-frame WIPE path achieves effect 1 through NMI streams and the
 * scroll-in nametable already in VRAM satisfies effect 2.  The early-START path
 * skips those frames entirely, so both must be applied synchronously here. */
void mm2_title_menu_apply_early_start_ppu(
    const MM2ResetNmiIO *io,
    uint8_t             *ppu_vram,
    size_t               vram_size,
    uint8_t              modes_enabled  /* 0 = the ROM's two-row screen */
);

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
);

void mm2_title_menu_snapshot_text(
    const MM2TitleMenuState *state,
    char *out,
    size_t out_len,
    uint8_t rows
);

/* Queue a track id from inside the title state machine (ROM: JSR LC051). */
void mm2_title_menu_queue_track(MM2TitleMenuState *state, uint8_t track_id);

/* Drain queued cues into caller-provided storage; returns how many. */
uint8_t mm2_title_menu_drain_tracks(MM2TitleMenuState *state, uint8_t *out,
                                    uint8_t max);

/* Where the end-of-run screen's SCORE label sits.  The host overlay draws the
 * NUMBER immediately to its right -- this CHR has no numerals -- so the two
 * have to agree on the position. */
/* The end-screen box's interior columns (the box spans 8..25). */
#define MM2_GA_OVER_BOX_L     10u
#define MM2_GA_OVER_BOX_R     23u
#define MM2_GA_OVER_SCORE_ROW 12u
#define MM2_GA_OVER_SCORE_COL 12u
/* The run's time (BOSS GAUNTLET): its TIME label under SCORE, the host
 * overlay's M:SS (or H:MM:SS) to its right, as the score's number. */
#define MM2_GA_OVER_TIME_ROW  13u
/* The MAIN MENU row; the cursor sprite is placed against it. */
#define MM2_GA_OVER_MENU_ROW  17u

/* Load the START/PASSWORD screen's own 32-byte palette into the live palette
 * and the NMI upload buffer. */
void mm2_title_menu_apply_menu_palette(MM2ResetNmiState *nmi);

/* The Boss Gauntlet's end-of-run screen: the START/PASSWORD background with
 * the run's score, a leaderboard placeholder and a MAIN MENU item, written to
 * both nametables.  Pair it with LB101's cursor sprite at X $48, row 21. */
void mm2_title_menu_write_gauntlet_over_nmt(const MM2ResetNmiIO *io,
                                            unsigned wins);

#endif
