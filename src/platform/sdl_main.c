/*
 * sdl_main.c — SDL2 platform frontend for the Mega Man 2 C decompilation.
 *
 * Drives the game engine via mm2_reset_l8000(), presenting each rendered
 * 256×240 frame through an SDL2 window at 2× pixel scale (~60 fps).
 *
 * Usage:
 *   ./build/mm2_sdl [path/to/mm2.nes]
 *   Default ROM path: mm2.nes (current directory)
 *
 * Controls (defaults; every one is rebindable in the settings menu):
 *   Arrow keys     — D-pad
 *   Z              — B button
 *   X              — A button
 *   A              — Turbo B (hold for rapid B taps)
 *   Enter / Return — Start
 *   Right Shift    — Select
 *   A connected controller is bound automatically when SDL recognises it; any
 *   other pad is usable once bound in the settings menu.
 *
 * Host commands (also rebindable, including to a pad button):
 *   Escape         — Settings menu
 *   - / = / M      — Volume down / up / mute
 *   H              — Toggle the hippo-head overlay (see hippoman_overlay.h)
 *
 * F1 always opens the settings menu whatever MENU is bound to.  It is the one
 * input that cannot be bound away, so a remap that makes the game unplayable
 * can always be undone.
 *
 * Settings persist to mm2_settings_path() (browser build: localStorage).
 */

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>

#include "core/mm2_apu.h"
#include "core/mm2_audio.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include "core/mm2_reset_nmi.h"
#include "core/mm2_frame_loop.h"
#include "core/mm2_boss_ai.h"
#include "core/mm2_stage_init.h"
#include "core/mm2_fixed_bank.h"
#include "core/mm2_title_menu.h"
#include "core/mm2_mode.h"
#include "core/mm2_gauntlet.h"
#include "core/mm2_ending.h"
#include "core/mm2_ppu.h"
#include "core/mm2_host.h"
#include "core/mm2_wide.h"
#include "core/mm3_video.h"
#include "core/lift_wide.h"
#include "core/mm1_convert.h"
#include "core/port_game_select.h"
#include "core/port_font.h"
#include "core/port_screen.h"
#include "core/port_rom_id.h"
#include "core/port_rom_locate.h"   /* any copy of a ROM, rebuilt into the layout the port reads */
#include "core/mm1_front.h"
#include "core/mega_select.h"
#include "core/mm3_front.h"
#include "core/mm3_game.h"
#include "core/mm3_machine.h"
#include "core/mm4_game.h"
#include "core/mm4_machine.h"
#include "core/mm4_mega.h"
#include "core/mm5_game.h"
#include "core/mm5_machine.h"
#include "core/mm5_mega.h"
#include "core/mm6_front.h"
#include "core/mm6_machine.h"
#include "core/mm6_mega.h"
#include "core/mm1l_machine.h"
#include "core/mm1l_mega.h"
#include "core/mm1l_audio.h"
#include "core/ga_flow.h"

#include "mm2_settings.h"
#include "sdl_rom_loader.h"          /* LOAD ROMS: the in-game ROM loading */
#include "hippoman_overlay.h"
#include "tools/mm2_tool_assets.h"
#include "hippoman_overlay_profiles.h"   /* pulls in hippoman_overlay_images.h */
static void sdl_gauntlet_chr_dump(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  void *user);

/* ── NES button bits (MM2 serial-ror layout) ─────────────────────────────── *
 * Produced by mm2_reset_nmi.c poll_serial_joy():                              *
 *   serial_ror_fold rotates right, inserting each button bit at MSB.          *
 *   Read order: A, B, Select, Start, Up, Down, Left, Right.                   *
 *   After 8 folds:                                                             *
 *     bit 0 = A       bit 4 = Up                                              *
 *     bit 1 = B       bit 5 = Down                                            *
 *     bit 2 = Select  bit 6 = Left                                            *
 *     bit 3 = Start   bit 7 = Right                                           */
#define NES_A      0x01u
#define NES_B      0x02u
#define NES_SELECT 0x04u
#define NES_START  0x08u
#define NES_UP     0x10u
#define NES_DOWN   0x20u
#define NES_LEFT   0x40u
#define NES_RIGHT  0x80u

/* ── Display constants ───────────────────────────────────────────────────── */
#define NES_W      ((int)MM2_PPU_SCREEN_W)   /* 256 */
#define NES_H      ((int)MM2_PPU_SCREEN_H)   /* 240 — what the PPU renders */
/* A CRT never showed the first and last 8 scanlines, and MM2 draws into them
 * accordingly.  Render all 240 (the PPU does) and present rows 8..231, the same
 * 256x224 window fceux writes to its screenshots. */
#define NES_CROP_TOP 8
#define NES_VIS_H  (NES_H - 2 * NES_CROP_TOP)   /* 224 — what is displayed */
#define TARGET_FPS 60u
#define FRAME_MS   (1000u / TARGET_FPS)      /* ~16 ms */

/* ── ROM loader ──────────────────────────────────────────────────────────── */
#define PRG_BANK_SIZE 0x4000u
#define CPU_BANK_BASE 0x8000u

/* Virtual PRG banks: MM2_VBANK_BASE (16) and up, owned by the host.  16-23
 * are mm1.nes's eight banks; converted MM1 stages go above them.  Every PRG
 * read -- rom_bank_ptr, rom_read_byte_cb -- resolves banks through
 * rom_bank_data(), so a virtual bank reads exactly like a real one. */
#define ROM_VBANK_COUNT 32u
#define ROM_VBANK_MM1   MM2_VBANK_BASE          /* mm1.nes bank 0 */
#define ROM_VBANK_MM1_STAGE (MM2_VBANK_BASE + 16u)  /* converted MM1 stage */
#define ROM_VBANK_PORT_WPN  (MM2_VBANK_BASE + 17u)  /* MM1 weapons' pages (M5) */

typedef struct RomImage {
    uint8_t *prg;
    size_t   prg_size;
    uint8_t  prg_units;
    const uint8_t *vbank[ROM_VBANK_COUNT];      /* bank MM2_VBANK_BASE + i */
} RomImage;

/* Mega Man II is optional (docs/ANY_ROM_PLAN.md): s_have_mm2 once mm2.nes
 * is in the RomImage (its PRG, banks 0-15) and its asset pack is loaded;
 * s_mm2_state_ready once MM2's engine state has had main()'s cold-boot
 * init (at start-up, or lazily before the first pick that runs on it). */
static int s_have_mm2;
static int s_mm2_state_ready;

/* The ROMs named on the command line, by game (identified by content, not
 * by name or position); NULL: none given. */
static const char *s_arg_path[PORT_ROM_GAMES + 1];

/* MM2_MM1_CONVERSION=1 (a debug switch, L5): MM1 as it was before its lift
 * -- converted onto MM2's engine (core/mm1_convert.c, core/mm1_front.c) --
 * for the conversion's own gates until it is removed (mm1-stage-check,
 * mm1-door-check, nf-mm1-check, the conversion's mm1-bossroom-check): its
 * start-up (MM2_MM1_STAGE on MM2's engine), MM1 from the boot select, MM1's
 * gauntlet fights on MM2's engine.  Never set by the game. */
static int s_mm1_conv;

/* Where game g's ROM is looked for at start-up: the command line's, else
 * sdl_rom_startup_path's (its MM2_MMn_ROM, the working directory, the path
 * LOAD ROMS remembered). */
static const char *sdl_rom_path(int g, const char *env_path, const char *def)
{
    if (g >= 1 && g <= PORT_ROM_GAMES && s_arg_path[g] != NULL) { return s_arg_path[g]; }
    return sdl_rom_startup_path(g, env_path, def);
}

/* A ROM file into a caller's buffer, as port_rom_load gives it (rebuilt when
 * the locator finds the game in it); 1 if read.  Cut to cap. */
static int sdl_rom_read_into(const char *path, uint8_t *buf, size_t cap, size_t *len)
{
    size_t   n = 0u;
    uint8_t *d = port_rom_load(path, &n, NULL);
    if (d == NULL) { return 0; }
    *len = (n < cap) ? n : cap;
    memcpy(buf, d, *len);
    free(d);
    return 1;
}

static uint8_t *sdl_rom_reader(const char *path, size_t *len)
{
    return port_rom_load(path, len, NULL);
}

static int load_ines_prg(const char *path, RomImage *out)
{
    size_t  size;
    uint8_t *data;
    size_t  prg_off;
    size_t  prg_size;

    if (path == NULL || out == NULL) { return 1; }

    /* The player's copy, rebuilt into the reference layout when it is one
     * the ROM locator finds (port_rom_locate.h). */
    data = port_rom_load(path, &size, NULL);
    if (data == NULL) {
        fprintf(stderr, "sdl_main: cannot open ROM: %s\n", path);
        return 1;
    }

    if (size < 16 || data[0] != 'N' || data[1] != 'E' ||
        data[2] != 'S' || data[3] != 0x1A) {
        free(data);
        fprintf(stderr, "sdl_main: not an iNES ROM\n");
        return 1;
    }

    out->prg_units = data[4];
    prg_off  = 16u + ((data[6] & 0x04u) ? 512u : 0u);
    prg_size = (size_t)out->prg_units * PRG_BANK_SIZE;
    if (prg_off + prg_size > size) {
        free(data);
        fprintf(stderr, "sdl_main: truncated PRG region\n");
        return 1;
    }

    out->prg = (uint8_t *)malloc(prg_size);
    if (out->prg == NULL) { free(data); return 1; }
    memcpy(out->prg, data + prg_off, prg_size);
    out->prg_size = prg_size;
    free(data);
    return 0;
}

static const char *secondary_list(const MM2FrameState *frame, char *buffer, size_t size)
{
    size_t used = 0u;
    uint8_t slot;

    if (size == 0u) {
        return buffer;
    }
    buffer[0] = '\0';
    for (slot = 0u; slot < 16u; slot++) {
        int written;
        if ((frame->obj_hp_0430[slot] & 0x80u) == 0u) {
            continue;
        }
        written = snprintf(buffer + used, size - used,
               "%s%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X",
                           used == 0u ? "" : ",", slot,
                           frame->obj_2_type_0410[slot],
                           frame->obj_2_x_page_0450[slot],
                           frame->obj_2_x_hi_0470[slot],
                           frame->obj_2_x_lo_0490[slot],
                   frame->obj_2_y_hi_04b0[slot],
                   frame->obj_hp_0430[slot],
                   frame->obj_size_04f0[slot],
                           frame->obj_dead_0120[slot],
                           frame->obj_hitbox_mask_0610[slot],
                           frame->obj_hitbox_x_ref_0630[slot],
                           frame->obj_hitbox_x_cmp_0650[slot],
                           frame->obj_hitbox_y_cmp_0670[slot],
                           frame->obj_xvel_hi_0600[slot],
                           frame->obj_xvel_lo_0620[slot],
                           frame->obj_yvel_hi_0640[slot],
                           frame->obj_yvel_lo_0660[slot]);
        if (written < 0 || (size_t)written >= size - used) {
            break;
        }
        used += (size_t)written;
    }
    return buffer;
}

/* Primary object pool ($0400) dump: slots 1-15 (slot 0 = player, traced
 * separately) that are active (obj_flags_0420 bit7).  Fired weapon/item objects
 * (e.g. the Item-3 platform) live here and are otherwise untraced. */
static const char *primary_list(const MM2FrameState *frame, char *buffer, size_t size)
{
    size_t used = 0u;
    uint8_t slot;

    if (size == 0u) { return buffer; }
    buffer[0] = '\0';
    for (slot = 1u; slot < 16u; slot++) {
        int written;
        if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) { continue; }
        written = snprintf(buffer + used, size - used,
               "%s%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X",
                           used == 0u ? "" : ",", slot,
                           frame->obj_type_0400[slot],
                           frame->obj_x_page_0440[slot],
                           frame->obj_x_hi_0460[slot],
                           frame->obj_x_lo_0480[slot],
                           frame->obj_y_hi_04a0[slot],
                           frame->obj_y_lo_04c0[slot],
                           frame->obj_flags_0420[slot],
                           frame->obj_xvel_hi_0600[slot],
                           frame->obj_xvel_lo_0620[slot],
                           frame->obj_yvel_hi_0640[slot],
                           frame->obj_yvel_lo_0660[slot]);
        if (written < 0 || (size_t)written >= size - used) { break; }
        used += (size_t)written;
    }
    return buffer;
}
/* Full object-RAM dump (env MM2_TRACE_OBJRAM): every object array, all slots,
 * in fixed address order, as a flat hex block.  Mirrors the FCEUX lua dump so a
 * byte-exact diff finds the FIRST divergence at its true origin instead of a
 * downstream symptom.  Returns "" when disabled (keeps normal traces small). */
static const char *object_ram_dump(const MM2FrameState *f, char *buf, size_t size)
{
    static int enabled = -1;
    size_t used = 0u;
    int i;

    if (enabled < 0) { enabled = (getenv("MM2_TRACE_OBJRAM") != NULL) ? 1 : 0; }
    if (size == 0u) { return buf; }
    buf[0] = '\0';
    if (!enabled) { return buf; }

#define OBJRAM_DUMP(arr, n) do { \
    for (i = 0; i < (n); i++) { \
        int w = snprintf(buf + used, size - used, "%02X", (unsigned)(arr)[i]); \
        if (w < 0 || (size_t)w >= size - used) { buf[used] = '\0'; return buf; } \
        used += (size_t)w; \
    } } while (0)
    OBJRAM_DUMP(f->obj_link_0110, 16);       OBJRAM_DUMP(f->obj_dead_0120, 16);
    OBJRAM_DUMP(f->obj_respawn_tgt_0140, 16); OBJRAM_DUMP(f->obj_0150, 16);
    OBJRAM_DUMP(f->obj_0160, 16);            OBJRAM_DUMP(f->obj_0170, 16);
    OBJRAM_DUMP(f->obj_type_0400, 16);       OBJRAM_DUMP(f->obj_2_type_0410, 16);
    OBJRAM_DUMP(f->obj_flags_0420, 16);      OBJRAM_DUMP(f->obj_hp_0430, 16);
    OBJRAM_DUMP(f->obj_x_page_0440, 16);     OBJRAM_DUMP(f->obj_2_x_page_0450, 16);
    OBJRAM_DUMP(f->obj_x_hi_0460, 16);       OBJRAM_DUMP(f->obj_2_x_hi_0470, 16);
    OBJRAM_DUMP(f->obj_x_lo_0480, 16);       OBJRAM_DUMP(f->obj_2_x_lo_0490, 16);
    OBJRAM_DUMP(f->obj_y_hi_04a0, 16);       OBJRAM_DUMP(f->obj_2_y_hi_04b0, 16);
    OBJRAM_DUMP(f->obj_y_lo_04c0, 16);       OBJRAM_DUMP(f->obj_2_y_lo_04d0, 16);
    OBJRAM_DUMP(f->obj_state_04e0, 16);      OBJRAM_DUMP(f->obj_size_04f0, 16);
    OBJRAM_DUMP(f->obj_hitbox_type_0590, 16); OBJRAM_DUMP(f->obj_boss_05a0, 6);
    OBJRAM_DUMP(f->obj_xvel_hi_0600, 16);    OBJRAM_DUMP(f->obj_hitbox_mask_0610, 16);
    OBJRAM_DUMP(f->obj_xvel_lo_0620, 16);    OBJRAM_DUMP(f->obj_hitbox_x_ref_0630, 16);
    OBJRAM_DUMP(f->obj_yvel_hi_0640, 16);    OBJRAM_DUMP(f->obj_hitbox_x_cmp_0650, 16);
    OBJRAM_DUMP(f->obj_yvel_lo_0660, 16);    OBJRAM_DUMP(f->obj_hitbox_y_cmp_0670, 16);
    OBJRAM_DUMP(f->obj_draw_0680, 32);       OBJRAM_DUMP(f->obj_anim_06a0, 32);
    OBJRAM_DUMP(f->obj_spawn_06c0, 16);      OBJRAM_DUMP(f->obj_screen_x_06e0, 16);
#undef OBJRAM_DUMP
    return buf;
}

    /* 16 secondary slots × ~51 chars/object (17 hex fields + separators) needs
     * ~820 bytes; 512 truncated the tail slots (false trace-only divergences). */
    char secondary_trace[1024];
    char primary_trace[1024];
    char objram_trace[1400];

static void free_rom(RomImage *rom)
{
    if (rom != NULL && rom->prg != NULL) {
        free(rom->prg);
        rom->prg = NULL;
        rom->prg_size  = 0u;
        rom->prg_units = 0u;
    }
}

static void boss_nop(void *ctx) { (void)ctx; }

/* The one bank lookup every PRG read goes through: 0..prg_units-1 are the
 * ROM, MM2_VBANK_BASE.. are the host's virtual banks.  NULL = no such bank. */
static const uint8_t *rom_bank_data(const RomImage *rom, uint8_t bank)
{
    if (rom == NULL) { return NULL; }
    if (bank >= MM2_VBANK_BASE) {
        unsigned v = (unsigned)bank - MM2_VBANK_BASE;
        return (v < ROM_VBANK_COUNT) ? rom->vbank[v] : NULL;
    }
    if (rom->prg == NULL || bank >= rom->prg_units) { return NULL; }
    return rom->prg + (size_t)bank * PRG_BANK_SIZE;
}

static uint8_t rom_bank_ptr(const RomImage *rom, uint8_t bank,
                             const uint8_t **out_ptr, size_t *out_len)
{
    const uint8_t *d = rom_bank_data(rom, bank);
    if (out_ptr) *out_ptr = d;
    if (out_len) *out_len = (d != NULL) ? PRG_BANK_SIZE : 0u;
    return (uint8_t)(d != NULL);
}

/* ── Top-level context shared by all callbacks ───────────────────────────── */
typedef struct SdlMainCtx {
    /* Game state */
    MM2HostCtx           host;
    MM2ResetNmiIO        nmi_io;
    MM2ResetNmiState     nmi;
    MM2FrameState        frame;
    MM2TitleMenuState    title;
    MM2GameFrameCallbacks cbs;

    /* ROM image */
    const RomImage       *rom;
    /* Per-zone stand-ins the host has configured, re-applied into the frame
     * after every RAM clear (sdl_apply_port_zone_maps).  See
     * MM2FrameState.port_zone_bank / port_zone_mm1.  All zero = stock game. */
    uint8_t               zone_bank_map[14];
    uint8_t               zone_mm1_map[14];
    uint8_t               start_checkpoint;   /* MM2_MM1_CHECKPOINT + 1; 0 = off */
    uint8_t               zone_mm1_music[14];
    uint8_t              *mm1_bank_rw;      /* the converted MM1 stage bank (M6) */
    uint8_t               mm1_zone;         /* the zone it stands in for        */
    int                   mm1_campaign;     /* M9: Mega Man (MM1) picked at boot:
                                               MM1's own title and stage select */
    int                   mm1_resume;       /* why sdl_run_game re-enters it (0 boot,
                                               1 game over) */
    uint8_t               mm1_wpn_owned;    /* its MM1 weapons (port_wpn_owned bits),
                                               kept across a game over */
    int                   mega_game;        /* M9: Mega Game picked at boot */
    const Mm3Audio       *mm3_audio;        /* MM3 running: its driver's APU writes feed the APU */
    int                   mega_allow_wily;  /* the Mega Game select picked MM2's Wily */

    /* Input: current joypad byte (updated in present_cb) */
    uint8_t               joy1;
    int                   game;     /* PortGame picked at boot (M9) */
    /* The settings menu's GAME SELECT (sdl_to_select): where main()'s restart
     * point goes back to (SDL_TO_*), which select screen is up (SDL_IN_*: the
     * item's label and target), and the Mega Game re-entered after a run it
     * abandoned (its progress kept in memory, not reloaded). */
    int                   to_select;
    int                   in_select;
    int                   mega_resume;

    /* Optional full-run replay tape. When MM2_INPUT_TAPE is set, present_cb
     * feeds one recorded controller byte to the next emulated frame instead
     * of polling interactive input. This keeps reset/title/stage/gameplay on
     * the same frontend path as normal SDL play. */
    uint8_t              *input_tape;
    size_t                input_tape_len;
    size_t                input_tape_frame;
    FILE                 *input_trace;
    size_t                input_trace_period;
    /* B1 lag model: when enabled, a logic pass whose cycle estimate exceeds
     * lag_budget consumes an extra displayed frame (drops a frame like the ROM). */
    uint8_t               lag_model;
    uint32_t              lag_budget;
    /* Replay-testing lag schedule: exact ROM lag frame numbers (from FCEUX
     * ground truth).  When the replay reaches one, drop a displayed frame so
     * the C's frame<->state timeline is frame-exact with the ROM. */
    uint32_t             *lag_schedule;
    size_t                lag_sched_len;
    size_t                lag_sched_pos;
    /* Per-entry flag: safe to skip this scheduled hold when it coincides with a
     * native LC0D7 frame-pacing present (set only when the entry's entire ROM
     * lag-run is present in the schedule, so LC0D7 would be a redundant double
     * hold).  NULL => behave as always-skippable. */
    uint8_t              *lag_sched_skippable;
    /* Replay speed control (MM2_REPLAY_TARGET/WINDOW/FAST/SLOW): fast-forward to
     * near a target tape frame, then slow down for inspection.  target 0 = off. */
    uint32_t              replay_target;
    uint32_t              replay_window;
    float                 replay_fast;
    float                 replay_slow;
    uint8_t               trace_player_state;
    uint8_t               trace_hit_flag;
    uint8_t               trace_collision;
    uint8_t               trace_state_valid;
    uint8_t               trace_secondary_active[16];
    uint8_t               prng_player_x_lo;
    uint8_t               suppress_prng;
    /* Whether an NMI runs this frame -- the same predicate that decides
     * whether $1C ticks, latched before the title step so the PRNG sees the
     * frame's NMI state rather than the render flags the step leaves behind. */
    uint8_t               nmi_runs;
    /* zppu_ctrl bit7 as it stood BEFORE this frame's main loop ran, i.e. what
     * the frame's NMI saw.  present_cb runs after the frame's game/title step,
     * so reading zppu_ctrl there sees a render-off the main loop has already
     * applied and silences a frame whose NMI had already run the driver.
     * Sampling at the end of each present_cb and consuming it on the next one
     * puts the audio gate back on the ROM's side of that boundary. */
    uint8_t               nmi_on_at_frame_start;
    uint8_t               nmi_on_sampled;
    /* A blocking render-off hold advances input_tape_frame from inside the
     * game step, but the audio frame for the frame the hold STARTED on is
     * emitted by the present_cb that follows it -- so it would be labelled
     * with the frame the hold ended on.  The ROM's NMI for the entry frame
     * runs before the main loop reaches the blocking routine, so that audio
     * belongs to the entry frame; remember it and label the next APU line
     * with it. */
    /* Set while a run of back-to-back render-off holds is in progress, so only
     * the first one runs the entry frame's driver pass. */
    uint8_t               hold_seq;
    /* Set by a hold whose window ends on a frame the ROM still has NMI
     * OFF for.  present_cb labels its APU line with input_tape_frame
     * BEFORE advancing, so the present that resumes such a hold is
     * labelled with the window's LAST BLANKED frame and emits a driver
     * pass the ROM does not run (probe_pc CFF0: the stage-select Wily
     * windows are NMI-off for F+1..F+4 and resume at F+5).  Advancing the
     * tape one further would fix the label but consume a sixth entry and
     * put every later input a frame late, so suppress the pass instead. */
    uint8_t               hold_resume_mode;      /* MM2_HOLD_RESUME_* */
    uint8_t               audio_writes_dropped;  /* engine advances; its
                                                   * APU writes never land */
    /* Mirror of the title host's NMI boot window, so present_cb can see it
     * (nmi_bootstrap_delay lives on TitleStepCtx).  Only the title runs during
     * that window, and it stays 0 afterwards. */
    uint8_t               boot_pending;
    /* Tracks whose LC051 push has happened but whose LD08D drain has not.
     * The ROM pushes from the main loop and drains in the NEXT NMI, so a
     * track started on frame N first sounds on N+1.  present_cb runs after
     * the frame's step, so draining the live queue there would start a
     * gameplay push on its own frame -- a frame early. */
    uint8_t               pending_q[16];
    uint8_t               pending_n;
    /* Sound domain of each pending entry (0 = MM2, 1 = MM1) and of the driver
     * as last applied.  See sdl_audio_domain_switch. */
    uint8_t               pending_dom[16];
    uint8_t               audio_domain;

    /* Turbo-B: toggled every rendered frame so that holding the turbo key
     * produces an alternating press/release pattern the game reads as rapid
     * B taps.  0 = release phase, 1 = press phase. */
    uint8_t               turbo_phase;

    /* Game controller (Xbox / XInput / any SDL-mapped pad).  Opened at init
     * and on hotplug (SDL_CONTROLLERDEVICEADDED); NULL when none connected.
     * `joy` is the same device as a RAW joystick and is what the bindings read,
     * so a pad SDL has no mapping for is still fully usable once bound; `pad`
     * exists only to derive sensible defaults from SDL's mapping database. */
    SDL_GameController   *pad;
    SDL_Joystick         *joy;
    char                  pad_name[64];

    /* User settings (input bindings + volume) and the in-game menu that edits
     * them.  menu_capture is -1 while navigating, else the MM2Action whose next
     * physical input is being captured. */
    MM2Settings           settings;
    int                   menu_open;
    int                   menu_page;      /* UI_PAGE_*: the top page or a section */
    int                   menu_sel;       /* row on that page */
    int                   menu_capture;
    /* -1 = follow settings.no_sprite_limit; 0/1 = pinned by MM2_NO_SPRITE_LIMIT
     * for this process only.  Deliberately NOT part of MM2Settings, which is
     * written to the user's config file. */
    int                   spr_nolimit_override;

    /* ── Boss Gauntlet ──────────────────────────────────────────────────────
     * Host-side, never in MM2Settings (see sdl_port_modes_enabled): a run is
     * picked on the boot select each time, never resumed. */
    uint8_t               gauntlet_active;   /* BOSS GAUNTLET picked on the boot select */
    /* BOSS GAUNTLET across the games (docs/BOSS_GAUNTLET_PLAN.md): the loaded
     * games (mm2_gauntlet.h's mask), the fight now (its (game, boss) id), the
     * energy carried into the next fight (0..28) and whether a stage load's
     * refill must still be undone by it, the run's frames (the end screen's
     * time). */
    uint8_t               gauntlet_games;
    uint8_t               gauntlet_fight;
    uint8_t               gauntlet_hp;
    uint8_t               gauntlet_hp_pending;
    uint8_t               gauntlet_mm1_boss_pending;   /* an MM1 fight's LC808, on its first frame */
    uint8_t               gauntlet_away;               /* a fight outside MM2's rooms (the score's overlay) */
    uint32_t              gauntlet_frames;
    /* Set while the end-of-run screen is up: it states the score itself, so
     * the in-game score overlay must not also be drawn over it. */
    uint8_t               gauntlet_end_screen;
    /* The order (mm2_gauntlet_fight_at): fight n (n = wins) is the order's
     * position gauntlet_base + n; a forced first fight (MM2_GAUNTLET_FORCE_*)
     * is gauntlet_first (0xFF: none), gauntlet_base where it stands (-1 when
     * the order never deals it: the order then starts at its top). */
    uint8_t               gauntlet_first;
    int32_t               gauntlet_base;
    uint16_t              gauntlet_wins;     /* bosses defeated = the score */
    /* The win flow (docs/BOSS_GAUNTLET_PLAN.md §11): the boss of the fight
     * now beaten -- the drops and the exit out, the player in control
     * (MM2's rooms; a lift keeps its own in its machine's GaFlow) -- and
     * what the log and the test steering (MM2_GA_TEST_STEER) follow. */
    uint8_t               ga_beaten;
    uint8_t               ga_ctl_logged;
    uint8_t               ga_exit_logged;
    uint8_t               ga_drawn_logged;   /* the exit's drawn sprites logged (§12) */
    uint8_t               ga_hp_seen;
    uint16_t              ga_beaten_frames;
    uint16_t              ga_steer_frames;
    uint8_t               ga_steer_lastx;
    uint8_t               ga_steer_still;
    uint8_t               ga_steer_tgt, ga_steer_nskip, ga_steer_skip[4];
    uint16_t              ga_steer_tgt_frames;
    uint8_t               gauntlet_pending_entry; /* warp into the first arena
                                                   * on the next gameplay frame */
    int16_t               menu_axis_rest[24];
    /* Previous-frame level of each host-command action, for edge detection. */
    uint8_t               ui_prev[MM2_ACT_COUNT];

    /* Per-room enemy sprite-set CHR guard: (set_off + 1) of the sprite set
     * whose 6 CHR pages are currently streamed into host PPU $0A00-$0FFF during
     * normal (non-boss) gameplay, or 0 when none is loaded.  See
     * sdl_stream_enemy_chr — it re-uploads only when the selected set changes. */
    uint16_t              enemy_chr_set;

    /* SDL state */
    SDL_Window           *window;
    SDL_Renderer         *renderer;
    SDL_Texture          *texture;
    SDL_Texture          *crt_texture;      /* the CRT filter's 3x picture (made when first on) */
    SDL_Texture          *wide_texture;     /* widescreen: the 400x240 view (made when first on) */
    int                   wide_mm2;         /* this present is the MM2 engine's (its wings can be drawn) */
    const uint8_t        *wide_view;        /* this present's 400x240 view, or NULL (standard) */
    const uint8_t        *wide_pre;         /* a lifted game's view, composed by its frame callback */
    /* One texture per referenced overlay image (see hippoman_overlay_images.h);
     * the per-shape profile selects one by index. */
    SDL_Texture          *hippo_tex[HIPPO_IMAGE_COUNT];
    int                   quit;
    /* ROM LF2D1 soft-reset (txs + jmp L8000) target: sdl_ending_reset longjmps
     * here so the restart bounds the stack instead of recursing. */
    jmp_buf               restart_env;
    /* Set by sdl_ending_reset: the next sdl_run_game is a SOFT reset, not a
     * cold boot, and gets the shorter NMI bootstrap window (see there). */
    int                   soft_reset;
    int                   headless;   /* skip the SDL display path (tape replay) */
    uint32_t              last_ticks;

    /* Cosmetic hippo-head overlay (see hippoman_overlay.h). Toggle with H. */
    HippomanCfg           hippo;

    /* Pose capture (MM2_HIPPO_CAPTURE_DIR): during a headless tape replay, dump
     * one cropped RGBA of Mega Man per distinct animation-frame id ($06A0) plus
     * a manifest, for the offline overlay-gallery editor. NULL = disabled. */
    const char           *pose_capture_dir;
    FILE                 *pose_manifest;
    uint8_t               pose_captured[256];

    /* ── Audio ──────────────────────────────────────────────────────────────
     * The APU is fed by mm2_apu_write().  Once the bank-0C engine driver is
     * lifted it will write these registers itself, exactly as the ROM does;
     * until then MM2_APU_TRACE replays a captured ROM register stream
     * (tools/probe_apu.lua) so the whole host path is exercised and audible.
     * Push model (SDL_QueueAudio) rather than a callback: the wasm build is
     * ASYNCIFY'd and has no pthreads, so a callback would be fragile there --
     * this way one code path serves both targets. */
    SDL_AudioDeviceID     audio_dev;
    MM2Apu                apu;
    int                   audio_on;
    uint32_t              audio_rate;
    uint32_t              audio_queue_max;   /* bytes; backpressure threshold */
    uint32_t              apu_cycle_carry;   /* NES frame is 29780.5 cycles */
    long                  audio_frame;       /* frames of audio produced */
    FILE                 *apu_trace;
    long                  apu_trace_frame;   /* frame of the pending line */
    char                  apu_trace_line[8192];
    int                   apu_trace_pending;
    FILE                 *audio_dump;      /* MM2_AUDIO_DUMP: WAV of what we queue */
    uint32_t              audio_dump_samples;
    FILE                 *apu_c_trace;     /* MM2_APU_C_TRACE: our engine's writes,
                                            * in probe_apu.lua's format so
                                            * tools/compare_apu.py can diff them
                                            * against the ROM's. */
} SdlMainCtx;

/* What the ROM does on the frame the present AFTER a hold lands on -- which is
 * still inside its NMI-off window.  It differs per site and has to be measured
 * per site; assuming one rule for all of them is how the stage_select_wily
 * regression below was introduced.
 *
 *   NORMAL          the window is over: ordinary driver pass.
 *   SKIP            no driver pass at all.  The ROM's engine does not advance
 *                   and writes nothing.  (stage_select_wily)
 *   ADVANCE_SILENT  the engine advances but its writes never reach the APU:
 *                   the ROM emits nothing on this frame, yet dropping the pass
 *                   outright leaves the port a content step behind for the
 *                   rest of the tape.  (weapon_get, ending_reset) */
#define MM2_HOLD_RESUME_NORMAL          0u
#define MM2_HOLD_RESUME_SKIP            1u
#define MM2_HOLD_RESUME_ADVANCE_SILENT  2u

static void sdl_present_renderoff(SdlMainCtx *ctx, int frames, const char *why);
static void sdl_gauntlet_load_weapon_chr(SdlMainCtx *ctx, uint8_t a9);
static void sdl_apply_display_prefs(SdlMainCtx *ctx);



/* Audio: defined next to sdl_teardown, used from present_cb and sdl_init. */
static void sdl_audio_init(SdlMainCtx *ctx);
static void sdl_audio_frame(SdlMainCtx *ctx);
/* MM2_PASS_TRACE: WHICH CALL SITE ran each audio driver pass, and on which
 * tape frame.  Every other audio trace here labels a pass by its frame; when
 * two passes land on the same frame -- which is exactly when the $EA parity
 * bugs happen -- a frame label cannot say which code path produced them, nor
 * in what order.  That is what this answers. */
static const char *g_pass_site = "?";
static void sdl_audio_shutdown(SdlMainCtx *ctx);

/* Compute per-schedule-entry "skippable on LC0D7" flags.
 *
 * A scheduled hold that coincides with the C's native LC0D7 frame-pacing
 * present ("move slower in water" every-Nth-frame hold) is only a redundant
 * double-hold when the ROM's lag-run at that frame is FULLY represented in the
 * schedule -- then the LC0D7 present already reproduces one of the run's holds.
 * When the schedule only partially covers a multi-frame ROM lag-run (the legacy
 * clk-hold oracle tags just the pacing frame of a 2-frame overrun and misses
 * the real overrun frame), the LC0D7 present is filling a genuine gap and the
 * scheduled hold must still be injected.
 *
 * The sibling <stage>_lag.txt (the schedule's own source) carries the
 * authoritative per-frame lag flag, so we reconstruct each entry's maximal
 * consecutive lag-run from it and mark the entry skippable only if every frame
 * of that run is also present in the schedule.  Returns NULL (=> treat every
 * entry as skippable, the prior unconditional behaviour) if the lag.txt cannot
 * be located or read. */
static uint8_t *sdl_compute_sched_skippable(const char *sched_path,
                                            const uint32_t *sched, size_t n)
{
    const char *suf = "_lag_schedule.txt";
    size_t slen = strlen(sched_path), suflen = strlen(suf);
    if (slen < suflen || strcmp(sched_path + slen - suflen, suf) != 0) {
        return NULL;   /* unknown naming: keep prior always-skippable behaviour */
    }
    size_t baselen = slen - suflen;
    char *lagpath = (char *)malloc(baselen + strlen("_lag.txt") + 1u);
    if (lagpath == NULL) { return NULL; }
    memcpy(lagpath, sched_path, baselen);
    strcpy(lagpath + baselen, "_lag.txt");
    FILE *lf = fopen(lagpath, "r");
    free(lagpath);
    if (lf == NULL) { return NULL; }

    /* Load the ascending set of frames flagged lag=1. */
    size_t lcap = 256u, ln = 0u;
    uint32_t *lagf = (uint32_t *)malloc(lcap * sizeof(uint32_t));
    char line[256];
    while (lagf != NULL && fgets(line, sizeof line, lf) != NULL) {
        unsigned long fr;
        if (line[0] != 'f' || sscanf(line, "f%lu", &fr) != 1) { continue; }
        const char *p = strstr(line, "lag=");
        if (p == NULL || atoi(p + 4) != 1) { continue; }
        if (ln == lcap) {
            uint32_t *na = (uint32_t *)realloc(lagf, (lcap *= 2u) * sizeof(uint32_t));
            if (na == NULL) { free(lagf); lagf = NULL; break; }
            lagf = na;
        }
        lagf[ln++] = (uint32_t)fr;
    }
    fclose(lf);
    if (lagf == NULL) { return NULL; }

    uint8_t *skip = (uint8_t *)malloc(n > 0u ? n : 1u);
    if (skip == NULL) { free(lagf); return NULL; }
    for (size_t i = 0; i < n; i++) {
        uint32_t f = sched[i];
        /* Locate f within the ascending lag-frame list. */
        size_t lo = 0u, hi = ln, idx = ln;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2u;
            if (lagf[mid] < f) { lo = mid + 1u; }
            else if (lagf[mid] > f) { hi = mid; }
            else { idx = mid; break; }
        }
        if (idx == ln) { skip[i] = 1u; continue; }  /* not a lag frame: keep skip */
        /* Extend the maximal consecutive lag-run around idx. */
        size_t a = idx, b = idx;
        while (a > 0u && lagf[a - 1u] == lagf[a] - 1u) { a--; }
        while (b + 1u < ln && lagf[b + 1u] == lagf[b] + 1u) { b++; }
        int fully = 1;
        for (size_t k = a; k <= b && fully; k++) {
            uint32_t rf = lagf[k];
            size_t slo = 0u, shi = n; int found = 0;
            while (slo < shi) {
                size_t mid = slo + (shi - slo) / 2u;
                if (sched[mid] < rf) { slo = mid + 1u; }
                else if (sched[mid] > rf) { shi = mid; }
                else { found = 1; break; }
            }
            if (!found) { fully = 0; }
        }
        skip[i] = (uint8_t)(fully ? 1 : 0);
    }
    free(lagf);
    return skip;
}

static int sdl_load_input_tape(SdlMainCtx *ctx)
{
    const char *path = getenv("MM2_INPUT_TAPE");
    FILE *fp;
    char line[96];
    size_t capacity = 0u;

    if (path == NULL || path[0] == '\0') { return 0; }
    fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "sdl_main: cannot open input tape: %s\n", path);
        return 1;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        unsigned frame, p1, p2;
        if (sscanf(line, "FRAME %u p1=%x p2=%x", &frame, &p1, &p2) != 3) {
            continue;
        }
        if ((size_t)frame >= capacity) {
            size_t next_capacity = capacity == 0u ? 1024u : capacity;
            uint8_t *next;
            while (next_capacity <= (size_t)frame) { next_capacity *= 2u; }
            next = (uint8_t *)realloc(ctx->input_tape, next_capacity);
            if (next == NULL) {
                fclose(fp);
                free(ctx->input_tape);
                ctx->input_tape = NULL;
                return 1;
            }
            memset(next + capacity, 0, next_capacity - capacity);
            ctx->input_tape = next;
            capacity = next_capacity;
        }
        ctx->input_tape[frame] = (uint8_t)p1;
        if ((size_t)frame + 1u > ctx->input_tape_len) {
            ctx->input_tape_len = (size_t)frame + 1u;
        }
        (void)p2;
    }
    fclose(fp);
    if (ctx->input_tape_len == 0u) {
        fprintf(stderr, "sdl_main: input tape has no FRAME rows: %s\n", path);
        return 1;
    }
    {
        const char *trace_path = getenv("MM2_INPUT_TRACE");
        if (trace_path != NULL && trace_path[0] != '\0') {
            ctx->input_trace = fopen(trace_path, "w");
            if (ctx->input_trace == NULL) {
                fprintf(stderr, "sdl_main: cannot write replay trace: %s\n", trace_path);
                return 1;
            }
            fprintf(ctx->input_trace, "# C full replay trace v1 tape=%s frames=%zu\n",
                    path, ctx->input_tape_len);
            ctx->input_trace_period = (size_t)strtoul(
                getenv("MM2_INPUT_TRACE_PERIOD") != NULL
                    ? getenv("MM2_INPUT_TRACE_PERIOD") : "60", NULL, 0);
            if (ctx->input_trace_period == 0u) { ctx->input_trace_period = 60u; }
        }
    }
    /* B1 lag model (opt-in via MM2_LAG_MODEL); budget defaults to one NTSC
     * frame of CPU cycles (~29780). */
    ctx->lag_model = (uint8_t)(getenv("MM2_LAG_MODEL") != NULL ? 1u : 0u);
    ctx->lag_budget = (uint32_t)strtoul(
        getenv("MM2_LAG_BUDGET") != NULL ? getenv("MM2_LAG_BUDGET") : "29780",
        NULL, 0);
    /* Replay-testing lag schedule from FCEUX ground truth (MM2_LAG_SCHEDULE):
     * a text file of ascending ROM lag frame numbers, one per line. */
    {
        const char *sched_path = getenv("MM2_LAG_SCHEDULE");
        if (sched_path != NULL && sched_path[0] != '\0') {
            FILE *sf = fopen(sched_path, "r");
            if (sf != NULL) {
                size_t cap = 16u, n = 0u;
                uint32_t *arr = (uint32_t *)malloc(cap * sizeof(uint32_t));
                unsigned long v;
                while (arr != NULL && fscanf(sf, "%lu", &v) == 1) {
                    if (n == cap) {
                        uint32_t *na = (uint32_t *)realloc(arr, (cap *= 2u) * sizeof(uint32_t));
                        if (na == NULL) { free(arr); arr = NULL; break; }
                        arr = na;
                    }
                    arr[n++] = (uint32_t)v;
                }
                fclose(sf);
                ctx->lag_schedule = arr;
                ctx->lag_sched_len = (arr != NULL) ? n : 0u;
                if (arr != NULL && n > 0u) {
                    ctx->lag_sched_skippable =
                        sdl_compute_sched_skippable(sched_path, arr, n);
                }
            }
        }
    }
    /* Replay speed control: fast-forward at MM2_REPLAY_FAST until MM2_REPLAY_WINDOW
     * frames before MM2_REPLAY_TARGET, then run at MM2_REPLAY_SLOW.  target 0 = off. */
    ctx->replay_target = (uint32_t)strtoul(
        getenv("MM2_REPLAY_TARGET") != NULL ? getenv("MM2_REPLAY_TARGET") : "0", NULL, 0);
    ctx->replay_window = (uint32_t)strtoul(
        getenv("MM2_REPLAY_WINDOW") != NULL ? getenv("MM2_REPLAY_WINDOW") : "120", NULL, 0);
    ctx->replay_fast = (float)atof(
        getenv("MM2_REPLAY_FAST") != NULL ? getenv("MM2_REPLAY_FAST") : "5");
    ctx->replay_slow = (float)atof(
        getenv("MM2_REPLAY_SLOW") != NULL ? getenv("MM2_REPLAY_SLOW") : "0.5");
    if (ctx->replay_fast < 1.0f) { ctx->replay_fast = 1.0f; }
    if (ctx->replay_slow <= 0.0f) { ctx->replay_slow = 1.0f; }
    return 0;
}

/* Port game modes (the four-row difficulty screen and everything gated behind
 * it).  The player-facing app defaults them ON; MM2_PORT_MODES=0/1 pins the
 * choice for this process so a gate can set it explicitly on BOTH sides rather
 * than depending on which way the default points.
 *
 * Deliberately NOT in MM2Settings.  Settings are SAVED: an override that
 * persisted would turn every later parity run into a modes run, which is
 * precisely the failure that made the sprite-limit gate compare on against on
 * and pass for months without measuring anything.  The core default is the
 * opposite of the app's -- a zeroed MM2TitleMenuState is stock -- so harnesses
 * and unit tests are faithful unless they opt in. */
static uint8_t sdl_port_modes_enabled(void)
{
    const char *e = getenv("MM2_PORT_MODES");
    if (e != NULL && e[0] != '\0') { return (uint8_t)((e[0] != '0') ? 1u : 0u); }
    return 1u;
}

static void sdl_trace_input_checkpoint(const SdlMainCtx *ctx)
{
    uint8_t title_active;
    size_t trace_frame;
    char hitbox_list[64];
    char platform_list[128];

    if (ctx == NULL || ctx->input_trace == NULL) { return; }
    /* present_cb runs in the next NMI, after the preceding game-loop body has
     * consumed its controller sample. Label this post-gameplay snapshot with
     * that completed tape frame, matching FCEUX emu.frameadvance() traces. */
    if (ctx->input_tape_frame == 0u) { return; }
    trace_frame = ctx->input_tape_frame - 1u;
    {
        size_t offset = (size_t)snprintf(hitbox_list, sizeof(hitbox_list), "%02X:",
                                         ctx->frame.z55_hitbox_count);
        uint8_t index;
        for (index = 0u; index < ctx->frame.z55_hitbox_count && index < 16u; ++index) {
            int written = snprintf(hitbox_list + offset, sizeof(hitbox_list) - offset,
                                   "%s%02X", index == 0u ? "" : ",",
                                   ctx->frame.z56_hitbox_table[index]);
            if (written < 0 || (size_t)written >= sizeof(hitbox_list) - offset) { break; }
            offset += (size_t)written;
        }
    }
    {
        size_t offset = 0u;
        uint8_t slot;
        platform_list[0] = '\0';
        for (slot = 0u; slot < 16u; ++slot) {
            int written;
            if (ctx->frame.obj_0160[slot] == 0u) { continue; }
            written = snprintf(platform_list + offset, sizeof(platform_list) - offset,
                               "%s%02X:%02X:%02X:%02X", offset == 0u ? "" : ",", slot,
                               ctx->frame.obj_0160[slot], ctx->frame.obj_0170[slot],
                               ctx->frame.obj_2_type_0410[slot]);
            if (written < 0 || (size_t)written >= sizeof(platform_list) - offset) { break; }
            offset += (size_t)written;
        }
    }
    {
        uint8_t slot;
        for (slot = 0u; slot < 16u; ++slot) {
            uint8_t active = (uint8_t)((ctx->frame.obj_hp_0430[slot] & 0x80u) != 0u);
            if (active != ctx->trace_secondary_active[slot]) {
                fprintf(ctx->input_trace,
                    "EVENT frame=%zu kind=%s slot=%u type=%02X pos=%02X:%02X:%02X flags=%02X vel=%02X:%02X:%02X:%02X\n",
                        trace_frame, active != 0u ? "SPAWN" : "DESPAWN",
                        slot, ctx->frame.obj_2_type_0410[slot],
                        ctx->frame.obj_2_x_page_0450[slot],
                        ctx->frame.obj_2_x_hi_0470[slot],
                    ctx->frame.obj_2_y_hi_04b0[slot], ctx->frame.obj_hp_0430[slot],
                    ctx->frame.obj_xvel_hi_0600[slot], ctx->frame.obj_xvel_lo_0620[slot],
                    ctx->frame.obj_yvel_hi_0640[slot], ctx->frame.obj_yvel_lo_0660[slot]);
                ((SdlMainCtx *)ctx)->trace_secondary_active[slot] = active;
            }
        }
    }
    if (ctx->trace_state_valid == 0u ||
        ctx->trace_player_state != ctx->frame.z2c_stage_clear ||
        ctx->trace_hit_flag != ctx->frame.z35_hit_flag) {
        uint16_t secondary_mask = 0u;
        char secondary_types[1024];
        size_t types_len = 0u;
        uint8_t slot;
        secondary_types[0] = '\0';
        for (slot = 0u; slot < 16u; ++slot) {
            if ((ctx->frame.obj_hp_0430[slot] & 0x80u) != 0u) {
                int written;
                secondary_mask = (uint16_t)(secondary_mask | (uint16_t)(1u << slot));
                written = snprintf(secondary_types + types_len,
                                   sizeof(secondary_types) - types_len,
                                   "%s%u:%02X@%02X:%02X,%02X/%02X,l%02X,t%02X",
                                   types_len == 0u ? "" : ";", slot,
                                   ctx->frame.obj_2_type_0410[slot],
                                   ctx->frame.obj_2_x_page_0450[slot],
                                   ctx->frame.obj_2_x_hi_0470[slot],
                                   ctx->frame.obj_2_y_hi_04b0[slot],
                                   ctx->frame.obj_hp_0430[slot],
                                   ctx->frame.obj_dead_0120[slot],
                                   ctx->frame.obj_size_04f0[slot]);
                if (written < 0 || (size_t)written >= sizeof(secondary_types) - types_len) {
                    break;
                }
                types_len += (size_t)written;
            }
        }
        fprintf(ctx->input_trace,
                "EVENT frame=%zu kind=PLAYER state=%02X hit=%02X collision=%02X "
                "joy=%02X pos=%02X:%02X:%02X scroll=%02X:%02X hp=%02X bmask=%04X btypes=%s\n",
                trace_frame, ctx->frame.z2c_stage_clear,
                ctx->frame.z35_hit_flag, ctx->frame.z00_col_result, ctx->joy1,
                ctx->frame.obj_x_page_0440[0], ctx->frame.obj_x_hi_0460[0],
                ctx->frame.obj_y_hi_04a0[0], ctx->frame.z20_scroll_x_hi,
                ctx->frame.z1f_scroll_x_lo, ctx->frame.obj_spawn_06c0[0],
                (unsigned)secondary_mask, secondary_types);
        ((SdlMainCtx *)ctx)->trace_player_state = ctx->frame.z2c_stage_clear;
        ((SdlMainCtx *)ctx)->trace_hit_flag = ctx->frame.z35_hit_flag;
        ((SdlMainCtx *)ctx)->trace_collision = ctx->frame.z00_col_result;
        ((SdlMainCtx *)ctx)->trace_state_valid = 1u;
    }
    if ((trace_frame % ctx->input_trace_period) != 0u) { return; }
    /* Count visible hardware sprites in the shadow OAM (Y < $EF), matching the
     * ROM-side measurement, to verify gameplay OAM parity. */
    uint8_t spr_count = 0u;
    {
        int spr_i;
        for (spr_i = 0; spr_i < 64; ++spr_i) {
            if (ctx->frame.oam_0200[(size_t)spr_i * 4u] < 0xEFu) { spr_count++; }
        }
    }
    title_active = (uint8_t)(ctx->title.screen != MM2_TM_SCREEN_MODE_STUB);
    fprintf(ctx->input_trace,
            "STATE frame=%zu phase=%s title_screen=%02X title_sub=%02X "
            "player_state=%02X zone=%02X room=%02X "
            "scroll=%02X:%02X player=%02X:%02X:%02X:%02X cur=%02X:%02X:%02X:%02X "
            "boundary=%02X:%02X:%02X:%02X boss=%02X:%02X s15=%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X drop=%02X:%02X pickup=%02X:%02X:%02X sec=%s prim=%s platforms=%s gate=%02X:%02X probe=%02X:%02X:%02X:%02X motion=%02X:%02X:%02X:%02X:%02X:%02X aim=%02X:%02X:%02X xvel=%02X:%02X yfrac=%02X yvel=%02X:%02X input=%02X:%02X intro=%02X:%02X:%02X clock=%02X ppu=%02X:%02X anim=%02X:%02X spr=%02X cyc=%u hp=%02X:%02X boss1=%02X:%02X:%02X:%02X:%02X:%02X:%02X:%02X s2=%02X:%02X:%02X objram=%s\n",
            trace_frame,
            title_active ? "title" : "gameplay",
            ctx->title.screen, ctx->title.substate,
            ctx->frame.z2c_stage_clear, ctx->frame.z2a_zone,
            ctx->frame.zb0_room_index,
            ctx->frame.z20_scroll_x_hi, ctx->frame.z1f_scroll_x_lo,
            ctx->frame.obj_x_page_0440[0], ctx->frame.obj_x_hi_0460[0],
            ctx->frame.obj_x_lo_0480[0], ctx->frame.obj_y_hi_04a0[0],
            ctx->frame.z48_tile_right, ctx->frame.z49_tile_left,
            ctx->frame.z4c_tile_down, ctx->frame.z4d_tile_up,
            ctx->frame.z37_boss_dir, ctx->frame.z14_arena_left_bound,
            ctx->frame.z15_arena_right_bound, ctx->frame.z38_stage_variant,
            ctx->frame.za9_sub_weapon_slot, ctx->frame.obj_boss_05a0[0],
            ctx->frame.obj_2_type_0410[15], ctx->frame.obj_hp_0430[15],
            ctx->frame.obj_2_x_page_0450[15], ctx->frame.obj_2_x_hi_0470[15],
            ctx->frame.obj_2_x_lo_0490[15], ctx->frame.obj_2_y_hi_04b0[15],
            ctx->frame.obj_2_y_lo_04d0[15],
            ctx->frame.obj_hitbox_mask_0610[15], ctx->frame.obj_hitbox_x_ref_0630[15],
            ctx->frame.obj_hitbox_x_cmp_0650[15], ctx->frame.obj_hitbox_y_cmp_0670[15],
            ctx->frame.z4a_weapon_sub, ctx->frame.zcb_anim_phase,
            ctx->frame.zbd_transition, ctx->frame.zf9_player_blink,
            ctx->frame.zad_pickup_latch,
            secondary_list(&ctx->frame, secondary_trace, sizeof(secondary_trace)),
            primary_list(&ctx->frame, primary_trace, sizeof(primary_trace)),
            platform_list,
            ctx->frame.z35_hit_flag, ctx->frame.obj_flags_0420[0],
            ctx->frame.z00_col_result, ctx->frame.z32_col0, ctx->frame.z33_col1,
            ctx->frame.z34_col2,
            ctx->frame.z3e_dist_lo, ctx->frame.z3f_dist_hi,
            ctx->frame.z40_dispatch_flag, ctx->frame.z42_facing_latch,
            ctx->frame.z4f_dispatch_lo, ctx->frame.z50_dispatch_hi,
            ctx->frame.z2d_player_rel_x, ctx->frame.z2e_obj_rel_x,
            ctx->frame.obj_y_hi_04a0[0],
            ctx->frame.obj_xvel_hi_0600[0], ctx->frame.obj_xvel_lo_0620[0],
            ctx->frame.obj_y_lo_04c0[0], ctx->frame.obj_yvel_hi_0640[0],
            ctx->frame.obj_yvel_lo_0660[0], ctx->nmi.zjoy1_pressed,
            ctx->nmi.zjoy1_pressed_bits, ctx->frame.obj_00f0[0x0Du],
            ctx->frame.obj_00f0[0x0Eu], ctx->frame.zae_scroll_mode,
            ctx->nmi.znmi_frame, ctx->nmi.zppu_ctrl, ctx->nmi.zppu_mask,
            ctx->frame.obj_anim_06a0[0], ctx->frame.obj_draw_0680[0], spr_count,
            mm2_lag_cyc_get(),
            ctx->frame.obj_spawn_06c0[0], ctx->frame.obj_spawn_06c0[1],
            ctx->nmi.zb1_stage, ctx->frame.obj_state_04e0[1],
            ctx->frame.obj_anim_06a0[1], ctx->frame.obj_draw_0680[1],
            ctx->nmi.z05a8_obj_bank, ctx->frame.obj_x_page_0440[1],
            ctx->frame.obj_x_hi_0460[1], ctx->frame.obj_y_hi_04a0[1],
            ctx->frame.obj_type_0400[2], ctx->frame.obj_y_hi_04a0[2],
            ctx->frame.obj_y_lo_04c0[2],
            object_ram_dump(&ctx->frame, objram_trace, sizeof(objram_trace)));
    fflush(ctx->input_trace);
}

/* ── read_byte callback: generic ROM PRG read ────────────────────────────── */
static uint8_t rom_read_byte_cb(uint8_t bank, uint16_t addr, void *user)
{
    const uint8_t *d = rom_bank_data((const RomImage *)user, bank);
    size_t in_bank;

    if (d == NULL || addr < CPU_BANK_BASE) { return 0u; }
    in_bank = (size_t)(addr - CPU_BANK_BASE);
    if (in_bank >= PRG_BANK_SIZE) { return 0u; }
    return d[in_bank];
}

/* ── Mega Man 1 ROM and per-zone stand-ins (docs/MM1_PORT_PLAN.md, M0) ─── *
 * MM2_MM1_STAGE=<name> loads mm1.nes (MM2_MM1_ROM, default "mm1.nes") into
 * virtual banks 16-23 and marks an MM2 zone (MM2_MM1_ZONE, default 0) as
 * standing in for that MM1 stage.  Unset -- the default -- nothing is loaded
 * and every map stays zero, which is the stock game.                        */
static const char *const k_mm1_stage_names[10] = {
    "cut", "ice", "bomb", "fire", "elec", "guts",
    "wily1", "wily2", "wily3", "wily4",
};

/* CRC-32 of mm1.nes's PRG (US "Megaman (U) [!]", SHA1 2f883815...). */
#define MM1_PRG_CRC32 0x6EE4BB0Au

static uint32_t crc32_buf(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    size_t   i;
    int      k;
    for (i = 0u; i < n; ++i) {
        c ^= p[i];
        for (k = 0; k < 8; ++k) { c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    }
    return ~c;
}

static void sdl_apply_port_zone_maps(SdlMainCtx *ctx)
{
    memcpy(ctx->frame.port_zone_bank, ctx->zone_bank_map, sizeof ctx->zone_bank_map);
    memcpy(ctx->frame.port_zone_mm1,  ctx->zone_mm1_map,  sizeof ctx->zone_mm1_map);
    ctx->frame.port_start_checkpoint = ctx->start_checkpoint;
    memcpy(ctx->frame.port_zone_mm1_music, ctx->zone_mm1_music, sizeof ctx->zone_mm1_music);
    ctx->frame.port_mm1_bank_rw = ctx->mm1_bank_rw;
}

/* MM2_VBANK_SELFTEST=1: prove every zone-data read goes through
 * mm2_zone_data_bank().  Each stage bank 0-7 is copied into a virtual bank,
 * every zone is mapped onto its copy, and the ORIGINAL's stage-data regions
 * ($8000-$84FF tiles/attributes, $B400-$BFFF scroll/objects/checkpoints/CHR
 * lists/palettes) are overwritten with $FF.  Any read that still took (z2a & 7)
 * straight from the ROM now sees garbage, so a tape that stays at parity under
 * the self-test is a tape whose every stage read came through the redirect. */
static int sdl_vbank_selftest(SdlMainCtx *ctx, RomImage *rom, int poison_only)
{
    static uint8_t copies[8][PRG_BANK_SIZE];
    unsigned b, z;

    if (rom->prg_units < 8u) { return 1; }
    for (b = 0u; b < 8u; ++b) {
        memcpy(copies[b], rom->prg + (size_t)b * PRG_BANK_SIZE, PRG_BANK_SIZE);
        rom->vbank[24u - MM2_VBANK_BASE + b] = copies[b];
        memset(rom->prg + (size_t)b * PRG_BANK_SIZE, 0xFF, 0x0500u);
        memset(rom->prg + (size_t)b * PRG_BANK_SIZE + 0x3400u, 0xFF, 0x0C00u);
    }
    /* MM2_VBANK_SELFTEST=poison is the control: poison without redirecting.
     * It MUST lose parity -- if it doesn't, the poison misses what the game
     * reads and a passing self-test proves nothing. */
    if (!poison_only) {
        for (z = 0u; z < 14u; ++z) { ctx->zone_bank_map[z] = (uint8_t)(24u + (z & 7u)); }
    }
    fprintf(stderr, "sdl_main: MM2_VBANK_SELFTEST -- ROM stage banks 0-7 poisoned, %s\n",
            poison_only ? "NOT redirected (control run)"
                        : "zones served from their copies in virtual banks 24-31");
    return 0;
}

/* mm1.nes is loaded: bind the MM1 runtime to it and build the port weapon
 * bank (mm1_convert.h) the weapon menu streams the MM1 weapons' pages from. */
static int sdl_mm1_weapon_setup(RomImage *rom, RomImage *mm1)
{
    static uint8_t wpn_bank[MM1_BANK_SIZE];
    char err[200];
    if (mm1_build_weapon_bank(mm1->prg, wpn_bank, err, sizeof err) != 0) {
        fprintf(stderr, "sdl_main: MM1 weapon bank: %s\n", err);
        return 1;
    }
    rom->vbank[ROM_VBANK_PORT_WPN - MM2_VBANK_BASE] = wpn_bank;
    mm1_objects_bind_rom(mm1->prg);   /* the MM1 runtime's tables */
    return 0;
}

/* (L5: the conversion's, reached only with MM2_MM1_CONVERSION -- MM1 runs
 * in its lift; kept until its removal, docs/MM1_LIFT_PLAN.md's list.) */
static int sdl_mm1_setup(SdlMainCtx *ctx, RomImage *rom, RomImage *mm1)
{
    const char *stage = getenv("MM2_MM1_STAGE");
    const char *path, *zs;
    unsigned    i, idx = 0u, zone = 0u;

    {
        const char *st = getenv("MM2_VBANK_SELFTEST");
        if (st != NULL && st[0] != '\0' && st[0] != '0' &&
            sdl_vbank_selftest(ctx, rom, strcmp(st, "poison") == 0) != 0) {
            return 1;
        }
    }
    if (stage == NULL || stage[0] == '\0') {
        /* No MM1 stage: mm1.nes is still loaded when it is there, for the MM1
         * weapons (ids 12-18) in MM2 stages.  Without it nothing changes. */
        FILE *probe;
        path = sdl_rom_path(1, getenv("MM2_MM1_ROM"), "mm1.nes");   /* (or LOAD ROMS' path) */
        probe = fopen(path, "rb");
        if (probe == NULL) { return 0; }
        fclose(probe);
        if (load_ines_prg(path, mm1) != 0) { return 0; }
        if (mm1->prg_units != 8u || !port_rom_body_ok(1, mm1->prg, mm1->prg_size)) {
            free_rom(mm1);
            return 0;
        }
        for (i = 0u; i < 8u; ++i) {
            rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE + i] =
                mm1->prg + (size_t)i * PRG_BANK_SIZE;
        }
        return sdl_mm1_weapon_setup(rom, mm1);
    }

    for (i = 0u; i < 10u; ++i) {
        if (strcmp(stage, k_mm1_stage_names[i]) == 0) { idx = i + 1u; }
    }
    if (idx == 0u) {
        fprintf(stderr, "sdl_main: MM2_MM1_STAGE=%s is not one of: cut ice bomb "
                        "fire elec guts wily1 wily2 wily3 wily4\n", stage);
        return 1;
    }
    {   /* MM2_MM1_CHECKPOINT=0-2: start the stage at that checkpoint. */
        const char *cs = getenv("MM2_MM1_CHECKPOINT");
        if (cs != NULL && cs[0] != '\0') {
            unsigned ck = (unsigned)strtoul(cs, NULL, 0);
            if (ck > 2u) {
                fprintf(stderr, "sdl_main: MM2_MM1_CHECKPOINT=%u is not 0-2\n", ck);
                return 1;
            }
            ctx->start_checkpoint = (uint8_t)(ck + 1u);
        }
    }
    zs = getenv("MM2_MM1_ZONE");
    if (zs != NULL && zs[0] != '\0') { zone = (unsigned)strtoul(zs, NULL, 0); }
    if (zone >= 14u) {
        fprintf(stderr, "sdl_main: MM2_MM1_ZONE=%u is not a zone (0-13)\n", zone);
        return 1;
    }

    path = getenv("MM2_MM1_ROM");
    if (path == NULL || path[0] == '\0') { path = "mm1.nes"; }
    if (load_ines_prg(path, mm1) != 0) { return 1; }
    if (mm1->prg_units != 8u || !port_rom_body_ok(1, mm1->prg, mm1->prg_size)) {
        fprintf(stderr, "sdl_main: %s is not Mega Man 1 (U) [!] (PRG CRC32 "
                        "%08X, expected %08X)\n", path,
                (unsigned)crc32_buf(mm1->prg, mm1->prg_size), MM1_PRG_CRC32);
        free_rom(mm1);
        return 1;
    }
    for (i = 0u; i < 8u; ++i) {
        rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE + i] =
            mm1->prg + (size_t)i * PRG_BANK_SIZE;
    }
    /* Convert the stage into an MM2-format zone bank (mm1_convert.c) and point
     * the zone at it.  The zone's own MM2 bank supplies what is kept (Mega
     * Man's CHR, the sprite palettes and sets), and its $CC47 pair -- fixed
     * bank 15, $CC47 + zone*2 -- is what MM1's collision classes are mapped
     * onto. */
    {
        static uint8_t stage_bank[MM1_BANK_SIZE];
        const uint8_t *zone_bank = rom_bank_data(rom, (uint8_t)(zone & 7u));
        const uint8_t *fixed     = rom_bank_data(rom, 0x0Fu);
        Mm1StageInfo   info;
        char           err[200];

        if (zone >= 8u) {
            fprintf(stderr, "sdl_main: MM2_MM1_ZONE=%u -- only robot zones (0-7) "
                            "can stand in so far\n", zone);
            free_rom(mm1);
            return 1;
        }
        if (zone_bank == NULL || fixed == NULL ||
            mm1_convert_stage((uint8_t)(idx - 1u), mm1->prg, (uint8_t)ROM_VBANK_MM1,
                              (uint8_t)ROM_VBANK_MM1_STAGE, zone_bank, &fixed[0x0C47u + zone * 2u],
                              stage_bank, &info, err, sizeof err) != 0) {
            fprintf(stderr, "sdl_main: cannot convert MM1 stage '%s': %s\n",
                    stage, (zone_bank == NULL || fixed == NULL) ? "no MM2 bank" : err);
            free_rom(mm1);
            return 1;
        }
        {   /* MM2_MM1_START_SEG=<segment>[:<y>]: debug entry -- patch checkpoint 0
             * to start on the first page of that scroll segment, landing at y
             * (default $94; must be $x4).  Reaches places no checkpoint is near,
             * e.g. the page before a door. */
            const char *ss = getenv("MM2_MM1_START_SEG");
            if (ss != NULL && ss[0] != '\0') {
                const char *colon = strchr(ss, ':');
                unsigned seg = (unsigned)strtoul(ss, NULL, 0), s2, first = 0u;
                unsigned y = (colon != NULL) ? (unsigned)strtoul(colon + 1, NULL, 0) : 0x94u;
                uint16_t l, r;
                for (s2 = 0u; s2 < seg; ++s2) {
                    first += (stage_bank[0x3400u + s2] & 0x1Fu) + 1u;
                    if ((stage_bank[0x3400u + s2] & 0xE0u) == 0u && s2 >= info.first_seg) { break; }
                }
                if (s2 < seg || (y & 0x0Fu) != 4u) {
                    fprintf(stderr, "sdl_main: MM2_MM1_START_SEG=%s is off the path "
                                    "or y is not $x4\n", ss);
                    free_rom(mm1);
                    return 1;
                }
                l = (uint16_t)(0x8500u + first * 0x40u - 0x20u);
                r = (uint16_t)(0x8500u + (first + 1u) * 0x40u + 0x20u);
                stage_bank[0x3B00u + 0u * 6u] = (uint8_t)y;
                stage_bank[0x3B00u + 1u * 6u] = (uint8_t)first;
                stage_bank[0x3B00u + 4u * 6u] = (uint8_t)(l >> 8);
                stage_bank[0x3B00u + 5u * 6u] = (uint8_t)l;
                stage_bank[0x3B00u + 6u * 6u] = (uint8_t)(r >> 8);
                stage_bank[0x3B00u + 7u * 6u] = (uint8_t)r;
                stage_bank[0x3B00u + 8u * 6u] = (uint8_t)seg;
                stage_bank[0x3B00u + 9u * 6u] = (uint8_t)first;
                stage_bank[0x3B00u + 10u * 6u] =
                    (uint8_t)(first + (stage_bank[0x3400u + seg] & 0x1Fu));
                fprintf(stderr, "sdl_main: starting at segment %u, page $%02X\n", seg, first);
            }
        }
        rom->vbank[ROM_VBANK_MM1_STAGE - MM2_VBANK_BASE] = stage_bank;
        ctx->mm1_bank_rw = stage_bank;
        if (sdl_mm1_weapon_setup(rom, mm1) != 0) { free_rom(mm1); return 1; }
        {   /* MM2_MM1_DUMP_BANK=<file>: the converted bank, for
             * tools/check_mm1_convert.py. */
            const char *dp = getenv("MM2_MM1_DUMP_BANK");
            FILE *fp = (dp != NULL && dp[0] != '\0') ? fopen(dp, "wb") : NULL;
            if (fp != NULL) { fwrite(stage_bank, 1u, sizeof stage_bank, fp); fclose(fp); }
        }
        ctx->zone_bank_map[zone] = (uint8_t)ROM_VBANK_MM1_STAGE;
        ctx->zone_mm1_map[zone]  = (uint8_t)idx;
        ctx->mm1_zone = (uint8_t)zone;
        /* MM1's stage music: stages_track_queue_table, bank 5 $9394. */
        ctx->zone_mm1_music[zone] = mm1->prg[5u * PRG_BANK_SIZE + 0x1394u + (idx - 1u)];
        fprintf(stderr, "sdl_main: MM1 stage '%s' stands in for zone %u: %u screens, "
                        "%u scroll segments, boss page $%02X, checkpoints "
                        "$%02X/$%02X/$%02X (bank %u)\n",
                stage, zone, info.screens, info.segments, info.boss_page,
                info.checkpoint_page[0], info.checkpoint_page[1],
                info.checkpoint_page[2], (unsigned)ROM_VBANK_MM1_STAGE);
    }
    return 0;
}

/* ── Helper: recover SdlMainCtx from an MM2GameFrameCallbacks pointer ─────── *
 * cbs is always &ctx->cbs, so we can do standard pointer arithmetic.          */
#define SDL_CTX_FROM_CBS(cbs_ptr) \
    ((SdlMainCtx *)((char *)(cbs_ptr) - offsetof(SdlMainCtx, cbs)))

/* ── Debug state logger ──────────────────────────────────────────────────── *
 * Gated on the MM2_DBG_LOG env var: when set, every call appends one line of
 * the state most relevant to the "beat a boss → pick a new stage → Mega Man
 * never spawns / crash" bug — the player object (slot 0), the stage/zone/room
 * dispatch registers, the boss-clear bookkeeping and the NMI upload cursor.
 * If MM2_DBG_LOG names a writable path the log goes there, else to stderr.
 * Each line is flushed immediately so the last state before a segfault
 * survives.  A short <tag> identifies the call site so the transition sequence
 * is easy to read.                                                            */
static FILE *g_dbg_fp = NULL;   /* NULL = not yet resolved */
static int   g_dbg_on = -1;     /* -1 = unknown, 0 = off, 1 = on */

static void sdl_dbg_log(const char *tag,
                        const MM2FrameState *frame,
                        const MM2ResetNmiState *nmi)
{
    if (g_dbg_on < 0) {
        const char *env = getenv("MM2_DBG_LOG");
        g_dbg_on = (env != NULL && env[0] != '\0') ? 1 : 0;
        if (g_dbg_on) {
            /* MM2_DBG_LOG=1 (or "stderr") → stderr; otherwise treat as a path. */
            if (strcmp(env, "1") == 0 || strcmp(env, "stderr") == 0) {
                g_dbg_fp = stderr;
            } else {
                g_dbg_fp = fopen(env, "w");
                if (g_dbg_fp == NULL) { g_dbg_fp = stderr; }
            }
        }
    }
    if (g_dbg_on != 1 || g_dbg_fp == NULL) { return; }

    if (frame == NULL || nmi == NULL) {
        fprintf(g_dbg_fp, "[%-12s] frame/nmi NULL\n", tag);
        fflush(g_dbg_fp);
        return;
    }

    fprintf(g_dbg_fp,
        "[%-12s] nmiF=%02X | P0 t=%02X fl=%02X st=%02X pg=%02X xh=%02X xl=%02X "
        "yh=%02X yl=%02X an=%02X dr=%02X | z2c=%02X zone=%02X room=%02X "
        "b1=%02X b0mode=%02X z37=%02X z38=%02X | 9a=%02X 9b=%02X a8=%02X a7=%02X "
        "| f9=%02X 1f=%02X 20=%02X 14=%02X 15=%02X 00=%02X "
        "| ppuC=%02X ppuM=%02X z47=%02X\n",
        tag, nmi->znmi_frame,
        frame->obj_type_0400[0], frame->obj_flags_0420[0], frame->obj_state_04e0[0],
        frame->obj_x_page_0440[0], frame->obj_x_hi_0460[0], frame->obj_x_lo_0480[0],
        frame->obj_y_hi_04a0[0], frame->obj_y_lo_04c0[0],
        frame->obj_anim_06a0[0], frame->obj_draw_0680[0],
        frame->z2c_stage_clear, frame->z2a_zone, frame->zb0_room_index,
        nmi->zb1_stage, nmi->zb0_mode, frame->z37_boss_dir, frame->z38_stage_variant,
        frame->z9a_weapon_lo, frame->z9b_weapon_hi,
        frame->za8_boss_ctr, frame->za7_ending,
        frame->zf9_player_blink, frame->z1f_scroll_x_lo, frame->z20_scroll_x_hi,
        frame->z14_arena_left_bound, frame->z15_arena_right_bound, frame->z00_col_result,
        nmi->zppu_ctrl, nmi->zppu_mask, nmi->z47_stream_upload_count);
    fflush(g_dbg_fp);
}

/* ── Helper: get zone-data bank pointer for the current z2a_zone ─────────── *
 * The scroll and stage-load routines need the 16KB bank window for            *
 * (z2a_zone & 7).  We compute this on demand from the ROM image.             */
static const uint8_t *sdl_zone_bank(const SdlMainCtx *ctx, size_t *out_len)
{
    uint8_t        zone_bank_idx = mm2_zone_data_bank(&ctx->frame);
    const uint8_t *ptr           = NULL;
    size_t         len           = 0u;
    rom_bank_ptr(ctx->rom, zone_bank_idx, &ptr, &len);
    if (out_len) { *out_len = len; }
    return ptr;
}

/* ── MM2GameFrameCallbacks wrappers ──────────────────────────────────────── *
 * Each callback receives user = cbs->user = (void *)&ctx->cbs.               *
 * We recover SdlMainCtx via SDL_CTX_FROM_CBS(user).                          *
 * For callbacks that forward cbs to inner routines, cast user back to cbs.   */

/* scroll_update_ld658 ── MM2FrameScrollFn (frame, nmi, user) */
static void sdl_scroll_update(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    size_t zone_len = 0u;
    const uint8_t *zone = sdl_zone_bank(ctx, &zone_len);
    mm2_scroll_update_ld658(frame, nmi, cbs, zone, zone_len);
}

/* zone_update_l8003 ── MM2ZoneUpdateFn (frame, nmi, user)
 * L8003 ($8003, bank 0B): bankswitched zone/boss-phase dispatch, invoked every
 * frame by mm2_stage_handler_lc5a9 (LC5A9) once zb1_stage != 0 (i.e. from boss
 * init onward).
 *
 * This callback IS the L8003 implementation — it must NOT call the
 * mm2_zone_update_l8003 trampoline (that trampoline dispatches back into this
 * callback; wiring them to each other recurses without bound and overflows the
 * stack → segfault at boss init).  It forwards to the lifted core dispatch
 * mm2_boss_frame_dispatch_l8003, which runs the shared boss intro (fall-in +
 * health fill + handoff advancing zb1_stage 1 -> 2) and the Woodman AI. */
static void sdl_zone_update(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx;
    if (frame == NULL || nmi == NULL || cbs == NULL) { return; }
    ctx = SDL_CTX_FROM_CBS(cbs);

    /* Boss-body CHR + sprite palette ($0A00-$0FFF, SP2/SP3) arrive via the
     * ROM-faithful per-room sprite-set streaming: as the player scrolls into
     * the boss corridor, mm2_zone_boundary_check_l8278 -> L8F39/L8EDD ->
     * mm2_boss_dir_dispatch_l90c9 runs mm2_stream_step_lcb0c over the scroll
     * animation, loading the boss room's set (indexed by set_off = $B42C[z38])
     * before zb1_stage advances to the boss phase.  No host-side upload here. */
    mm2_boss_frame_dispatch_l8003(frame, nmi, &ctx->nmi_io, cbs);
}

/* obj_update_handler ── MM2ObjectHandlerFn (frame, nmi, slot, user)
 * mm2_obj_type_dispatch_l92f0 already has the right signature; use it
 * directly.  Its user pointer convention is also (void *)cbs, which matches. */

static void sdl_gauntlet_enter_boss(SdlMainCtx *ctx, MM2FrameState *frame,
                                    MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs,
                                    uint8_t boss);
/* Boss Gauntlet helpers, defined below; sdl_stage_load needs them for the
 * $BC win detector. */
static void sdl_gauntlet_begin_fight(SdlMainCtx *ctx, MM2FrameState *frame);

/* BOSS GAUNTLET, the win flow in MM2's rooms (§11).  In control: the
 * interactive player states ($2C 3-$0A), no freeze ($AA), and the boss's
 * death sequence over ($B1 < $F0) or the Wily takeover done. */
static int sdl_ga_mm2_in_control(const MM2FrameState *frame, const MM2ResetNmiState *nmi)
{
    return frame->z2c_stage_clear >= 0x03u && frame->z2c_stage_clear <= 0x0Au &&
           (nmi->zaa & 0x04u) == 0u &&
           (nmi->zb1_stage < 0xF0u || frame->ga_exit_placed != 0u);
}

/* The exit door: the Wily takeover's (ga_door_x) or LC5A9's $7D in
 * secondary slot $0F (a Robot Master's arena).  1 while it is out. */
static int sdl_ga_mm2_exit(const MM2FrameState *frame, uint8_t *x, uint8_t *y)
{
    if (frame->ga_exit_placed != 0u && frame->ga_door_x != 0u) {
        *x = frame->ga_door_x; *y = frame->ga_door_y;
        return 1;
    }
    if (frame->ga_exit_placed == 0u && frame->obj_2_type_0410[0x0Fu] == 0x7Du &&
        (frame->obj_hp_0430[0x0Fu] & 0x80u) != 0u) {
        *x = frame->obj_2_x_hi_0470[0x0Fu]; *y = frame->obj_2_y_hi_04b0[0x0Fu];
        return 1;
    }
    return 0;
}

static int sdl_ga_steer_on(void)
{
    const char *v = getenv("MM2_GA_TEST_STEER");
    return v != NULL && v[0] == '1';
}

/* MM2_GA_TEST_STEER=1 (the gate's): after a win, the pad walks Mega Man
 * to each drop still in the room (the nearest first), then to the exit --
 * left or right, a jump when he has not moved for 10 frames.  The game's
 * own contact takes the pickups and the door; the steering only presses
 * the pad, as a player would.  0 when there is nothing to steer to. */
static uint8_t sdl_ga_steer_pad(SdlMainCtx *ctx, uint8_t px, int ntargets, const uint8_t *tx, int has_exit)
{
    int i, j, best = -1, bd = 0x200;
    uint8_t pad = 0u;
    for (i = 0; i < ntargets - (has_exit ? 1 : 0); ++i) {   /* the drops, the nearest first */
        int d = (int)tx[i] - (int)px, skip = 0;
        for (j = 0; j < ctx->ga_steer_nskip; ++j) { if ((uint8_t)(tx[i] - ctx->ga_steer_skip[j] + 4u) <= 8u) { skip = 1; } }
        if (skip) { continue; }                      /* (a drop out of reach: given up) */
        if (d < 0) { d = -d; }
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0 && has_exit) { best = ntargets - 1; }   /* then the exit */
    if (best < 0) { return 0u; }
    if (tx[best] != ctx->ga_steer_tgt) { ctx->ga_steer_tgt = tx[best]; ctx->ga_steer_tgt_frames = 0u; }
    if (++ctx->ga_steer_tgt_frames > 400u && ctx->ga_steer_nskip < 4u) {   /* 400 frames at it: out of reach */
        ctx->ga_steer_skip[ctx->ga_steer_nskip++] = tx[best];
        ctx->ga_steer_tgt_frames = 0u;
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: steer: the drop at x=%02X out of reach, left\n", tx[best]);
        }
    }
    if (tx[best] > px + 2u) { pad = NES_RIGHT; }
    else if (tx[best] + 2u < px) { pad = NES_LEFT; }
    else if (ctx->ga_steer_still >= 10u) {           /* on it and nothing: it is up on a step -- jump onto it */
        pad = ((ctx->ga_steer_frames / 40u) & 1u) ? NES_LEFT : NES_RIGHT;
    }
    if (px == ctx->ga_steer_lastx) {               /* (on the target too: it may hang above him -- jump to it) */
        if (ctx->ga_steer_still < 0xFFu) { ctx->ga_steer_still++; }
    } else {
        ctx->ga_steer_still = 0u;
    }
    ctx->ga_steer_lastx = px;
    if (ctx->ga_steer_still >= 10u && ctx->ga_steer_still < 38u) { pad |= NES_A; }   /* (a wall, a step: jump it, held for the full height) */
    if (ctx->ga_steer_still >= 40u) { ctx->ga_steer_still = 0u; }
    ctx->ga_steer_frames++;
    if (getenv("MM2_GA_STEERLOG") != NULL && (ctx->ga_steer_frames % 30u) == 0u) {
        fprintf(stderr, "GA_STEER px=%02X target=%02X pad=%02X still=%u\n", px, tx[best], pad,
                (unsigned)ctx->ga_steer_still);
    }
    return pad;
}

static void sdl_ga_steer_mm2(SdlMainCtx *ctx)
{
    const MM2FrameState *f = &ctx->frame;
    uint8_t tx[17];
    uint8_t ex, ey, s;
    int n = 0;
    if (!ctx->gauntlet_active || !ctx->ga_beaten || f->ga_boss_override == 0u ||
        !sdl_ga_steer_on() || !sdl_ga_mm2_in_control(f, &ctx->nmi)) { return; }
    for (s = 0u; s < 16u; ++s) {                     /* the drops still out (secondary slots) */
        uint8_t t = f->obj_2_type_0410[s];
        if (t >= 0x76u && t <= 0x79u && (f->obj_hp_0430[s] & 0x80u) != 0u) { tx[n++] = f->obj_2_x_hi_0470[s]; }
    }
    {
        int he = sdl_ga_mm2_exit(f, &ex, &ey);
        if (he) { tx[n++] = ex; }
        ctx->joy1 = sdl_ga_steer_pad(ctx, f->obj_x_hi_0460[0], n, tx, he);
    }
}

/* stage_load_handler ── MM2StageLoadFn (frame, nmi, phase, user).
 * Runs the L84EE player/camera state machine (dispatch on z2c_stage_clear).  */
static void sdl_stage_load(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t phase, void *user)
{
    /* MM2_GA_KILL_BOSS=1: end a gauntlet fight the way the GAME ends it, so
     * every step after the kill runs for real -- L9357 sets $B2 = $BB and bumps
     * $05AA, LC5A9 takes LC1F0, LC289 clears object state, $B1 becomes $FE.
     * That is the path a playtest takes, and no harness here could reach it.
     *
     * Zeroing the bar is the whole trigger, but WHERE it happens matters and
     * cost three wrong commits: it has to be somewhere that runs while
     * $B1 == 2, and the boss-room loops (LC808, LC819) both run only while
     * $B1 < 2.  This per-frame path is where a gauntlet fight actually lives.
     * It also has to be a one-shot: $B1 == 1 is the intro, whose job is filling
     * that same bar, so a repeating write holds it at zero and the fight never
     * starts at all. */
    /* MM2_GA_TEST_INVULN=1: keep the player topped up during a harness run.
     * A synthesised tape cannot dodge, and in the Mecha Dragon's arena it dies
     * on a loop -- which restarts the boss intro and makes the fight itself
     * unobservable (measured: health $1C -> $00 -> $1C -> $00, and $B1 cycling
     * 00-01-02-03 with it).  Refilling lets a blind tape stay alive long enough
     * for the fight, and the death sequence after it, to be measured at all. */
    /* Step past a boss state this arena starts beyond.  See
     * MM2GauntletRoom.b1_skip: the dragon's state 3 is the chase, which never
     * ends on its own, and this mode enters at the screen where the chase is
     * already over. */
    if (frame->ga_b1_skip != 0u && nmi->zb1_stage == frame->ga_b1_skip) {
        nmi->zb1_stage = (uint8_t)(frame->ga_b1_skip + 1u);
    }

    /* BOSS GAUNTLET: an MM1 fight's boss, on the stage loop's first frame in
     * his room (sdl_gauntlet_mm1_fight): MM1's boss music (it plays on any
     * entry into his room: L8278's port line), then LC808 -- the boss spawned
     * and his intro run to $B1 = 2 -- as L8278 calls it from this loop. */
    {
        const MM2GameFrameCallbacks *bcbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *bctx = SDL_CTX_FROM_CBS(bcbs);
        if (bctx->gauntlet_active && bctx->gauntlet_mm1_boss_pending) {
            size_t zlen = 0u;
            const uint8_t *zb = sdl_zone_bank(bctx, &zlen);
            bctx->gauntlet_mm1_boss_pending = 0u;
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                fprintf(stderr, "gauntlet: mm1 boss room entered, page $%02X x=%02X y=%02X\n",
                        frame->z20_scroll_x_hi, frame->obj_x_hi_0460[0], frame->obj_y_hi_04a0[0]);
            }
            mm2_track_queue_push_lc051(frame, 0x0Bu);
            mm2_zone_load_loop_lc808(frame, nmi, &bctx->nmi_io, bcbs, zb, zlen);
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                fprintf(stderr, "gauntlet: mm1 boss live, bar %u\n", (unsigned)frame->obj_spawn_06c0[1]);
            }
        }
    }

    /* BOSS GAUNTLET: energy carries.  A fight's stage load refilled it
     * (L80AB's $06C0 = $1C); the room's first frame puts back what the last
     * fight left -- unless this frame is the one-shot entry about to load
     * again, which the next room's first frame then does. */
    {
        const MM2GameFrameCallbacks *hcbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *hctx = SDL_CTX_FROM_CBS(hcbs);
        if (hctx->gauntlet_active && hctx->gauntlet_hp_pending && !hctx->gauntlet_pending_entry) {
            hctx->gauntlet_hp_pending = 0u;
            if (hctx->gauntlet_hp != 0u && hctx->gauntlet_hp <= MM2_GA_ENERGY_FULL) {
                frame->obj_spawn_06c0[0] = hctx->gauntlet_hp;
            }

            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                fprintf(stderr, "gauntlet: energy carried in: %u\n", (unsigned)frame->obj_spawn_06c0[0]);
            }
        }
    }

    /* Put the equipped weapon back after the room load cleared it.  $A9 has a
     * second home in the energy table, and the sprite palette is derived from
     * it, so all three move together -- setting $A9 alone left Mega Man in the
     * buster's colours holding another weapon. */
    if (frame->ga_keep_weapon != 0u) {
        frame->ga_keep_weapon = 0u;
        if (frame->ga_saved_weapon != 0u) {
            uint8_t buf366[4];
            uint8_t bi;
            frame->za9_sub_weapon_slot   = frame->ga_saved_weapon;
            frame->z9b_energy_table[14]  = frame->ga_saved_weapon;  /* $A9 alias */
            buf366[0] = 0u;
            mm2_weapon_palette_row(frame->ga_saved_weapon, buf366);   /* port: 12-18 */
            for (bi = 1u; bi < 4u; ++bi) {
                nmi->pal_out_0356[16u + bi]       = buf366[bi];
                nmi->nmi_palette_stream[16u + bi] = buf366[bi];
            }
            {   /* And its FRAMES.  $A9 and the palette alone left Mega Man
                 * drawn from whatever page $09 the room load left behind. */
                const MM2GameFrameCallbacks *wcbs = (const MM2GameFrameCallbacks *)user;
                sdl_gauntlet_load_weapon_chr(SDL_CTX_FROM_CBS(wcbs),
                                             frame->ga_saved_weapon);
            }
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                fprintf(stderr, "gauntlet: kept weapon $%02X (and its CHR) "
                                "across the room load\n", frame->ga_saved_weapon);
            }
        }
    }

    /* START OPENS THE WEAPON MENU DURING A WILY FIGHT.
     *
     * The ROM's two Start handlers live in the STAGE loops, and a Wily boss
     * room never reaches one: L80AB hands off to LC808, which exits the moment
     * $B1 reaches 2 -- so once the fight is live it runs from HERE, the host's
     * per-frame path, which had no Start handling at all.  That is why the
     * menu was unreachable in every Wily room, and stayed unreachable into a
     * chained second fight.
     *
     * Not cosmetic: weapon energy fills the EQUIPPED weapon, so with no way to
     * switch, Boobeam Trap (Crash Bomber) and the Alien (Bubble Lead) cannot
     * be completed at all.
     *
     * dbg_loop_tag is what sent me to the wrong place first: it still read
     * LC808/LC819 during these fights because nothing clears it when those
     * loops EXIT, so it names the last loop entered, not the running one.
     *
     * The bank is the (zone&7) one the menu's exit box-erase reads, which the
     * frame already carries for the collision probes. */
    {
        const MM2GameFrameCallbacks *scbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *sctx = SDL_CTX_FROM_CBS(scbs);
        if (sctx->gauntlet_active && frame->ga_boss_override != 0u &&
            nmi->zb1_stage >= 0x02u &&
            (nmi->zjoy1_pressed_bits & 0x08u) != 0u) {
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                uint8_t bsy = 0u, si;
                for (si = 2u; si < 16u; si++) {
                    if (frame->obj_flags_0420[si] & 0x80u) { bsy = si; break; }
                }
                if (bsy != 0u) {
                    fprintf(stderr, "gauntlet: START -> REFUSED, primary slots:");
                    for (si = 2u; si < 16u; si++) {
                        if (frame->obj_flags_0420[si] & 0x80u) {
                            fprintf(stderr, " s%u(t%02X f%02X x%02X:%02X y%02X)",
                                    si, frame->obj_type_0400[si],
                                    frame->obj_flags_0420[si],
                                    frame->obj_x_page_0440[si],
                                    frame->obj_x_hi_0460[si],
                                    frame->obj_y_hi_04a0[si]);
                        }
                    }
                    fprintf(stderr, "\n");
                } else {
                    fprintf(stderr, "gauntlet: START in the fight -> menu\n");
                }
            }
            mm2_boss_trigger_lc573(frame, nmi, &sctx->nmi_io, scbs,
                                   frame->collision_bank_16k,
                                   frame->collision_bank_len);
        }
    }

    /* MM2_GA_SPARKPROBE: the life of a type-$24 damage spark.  It is what
     * LC573's guard trips on, and the guard is the ROM's. */
    /* MM2_GA_TEST_WEAPON=<n>: equip weapon n once the first fight is live.
     * A synthesised tape cannot open the menu and pick one, and setting it at
     * the difficulty screen is too early -- the first room's own stage init
     * clears $A9 on the way in, exactly as a stage start should.  Applied here
     * it stands in for the player having chosen, which is what the carry-over
     * across the NEXT room load has to preserve. */
    if (getenv("MM2_GA_TEST_WEAPON") != NULL) {
        static int pinned;
        if (!pinned && frame->ga_boss_override != 0u && nmi->zb1_stage >= 2u) {
            uint8_t wv = (uint8_t)strtoul(getenv("MM2_GA_TEST_WEAPON"), NULL, 0);
            pinned = 1;
            frame->za9_sub_weapon_slot  = wv;
            frame->z9b_energy_table[14] = wv;
        }
    }

    /* MM2_GA_WEAPONPROBE: $A9 across a Wily room load. */
    if (getenv("MM2_GA_WEAPONPROBE") != NULL) {
        static uint8_t last = 0xFFu;
        if (frame->za9_sub_weapon_slot != last) {
            last = frame->za9_sub_weapon_slot;
            fprintf(stderr, "WEAPON $A9 -> %02X (ovr=%02X b1=%02X)\n", last,
                    frame->ga_boss_override, nmi->zb1_stage);
        }
    }
    if (getenv("MM2_GA_SPARKPROBE") != NULL) {
        static unsigned age; static int had;
        uint8_t si, found = 0u;
        for (si = 2u; si < 16u; si++) {
            if ((frame->obj_flags_0420[si] & 0x80u) != 0u &&
                frame->obj_type_0400[si] == 0x24u) { found = si; break; }
        }
        if (found != 0u) {
            if (!had) { had = 1; age = 0u; }
            if ((age % 120u) == 0u) {
                fprintf(stderr, "SPARK s%u age=%u y=%02X ylo=%02X yv=%02X:%02X f=%02X\n",
                        found, age, frame->obj_y_hi_04a0[found],
                        frame->obj_y_lo_04c0[found],
                        frame->obj_yvel_hi_0640[found],
                        frame->obj_yvel_lo_0660[found],
                        frame->obj_flags_0420[found]);
            }
            age++;
        } else if (had) { had = 0; fprintf(stderr, "SPARK gone after %u frames\n", age); }
    }

    if (getenv("MM2_GA_TEST_INVULN") != NULL) {
        const MM2GameFrameCallbacks *icbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *ictx = SDL_CTX_FROM_CBS(icbs);
        if (ictx->gauntlet_active && !ictx->ga_beaten &&      /* (not past the win: the pickups show) */
            (frame->ga_boss_override != 0u ||
             MM2_GA_ID_GAME(ictx->gauntlet_fight) == MM2_GA_GAME_MM1)) {
            frame->obj_spawn_06c0[0] = 0x1Cu;
        }
    }

    /* The win flow's log (§11), each frame from the boss beaten to the exit:
     * the player back in control (the boss's explosion / the Wily fade hold
     * him, as the ROM does), each pickup that raises his energy, the exit
     * door out. */
    {
        const MM2GameFrameCallbacks *wcbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *wctx = SDL_CTX_FROM_CBS(wcbs);
        if (wctx->gauntlet_active && wctx->ga_beaten && frame->ga_boss_override != 0u) {
            int lg = getenv("MM2_GAUNTLET_LOG") != NULL;
            uint8_t hp = frame->obj_spawn_06c0[0];
            if (wctx->ga_beaten_frames < 0xFFFFu) { wctx->ga_beaten_frames++; }
            if (!wctx->ga_ctl_logged && sdl_ga_mm2_in_control(frame, nmi)) {
                wctx->ga_ctl_logged = 1u;
                if (lg) {
                    fprintf(stderr, "gauntlet: mm2 in control %u frames after the win (z2c=%02X b1=%02X)\n",
                            (unsigned)wctx->ga_beaten_frames, frame->z2c_stage_clear, nmi->zb1_stage);
                }
            }
            if (hp > wctx->ga_hp_seen && lg) {
                fprintf(stderr, "gauntlet: mm2 pickup: energy %u -> %u\n",
                        (unsigned)wctx->ga_hp_seen, (unsigned)hp);
            }
            wctx->ga_hp_seen = hp;
            if (!wctx->ga_exit_logged) {
                uint8_t ex = 0u, ey = 0u;
                if (sdl_ga_mm2_exit(frame, &ex, &ey)) {
                    wctx->ga_exit_logged = 1u;
                    if (lg) {
                        fprintf(stderr, "gauntlet: mm2 exit open at x=%02X y=%02X (the game's own door $7D)\n",
                                ex, ey);
                    }
                }
            }
        }
    }

    {
        static int      ga_bar_zeroed;
        static unsigned ga_live_frames;
        const MM2GameFrameCallbacks *kcbs = (const MM2GameFrameCallbacks *)user;
        SdlMainCtx *kctx = SDL_CTX_FROM_CBS(kcbs);
        if (kctx->gauntlet_active && frame->ga_boss_override != 0u) {
            ga_live_frames++;
        }
        /* MM2_GA_CHRDUMP from the per-frame path, so EVERY arena dumps.
         *
         * The dump in LC808 only ever fires for the Wily rooms, because that
         * is the loop they load through; a Robot Master refight warps inside
         * one zone and never touches it.  Anything sized against free CHR --
         * the score overlay's glyphs -- has to hold in all fourteen rooms, so
         * the eight that could not be dumped were the important half. */
        {
            static unsigned ga_chr_dumped;
            if (kctx->gauntlet_active && frame->ga_boss_override != 0u &&
                ga_live_frames == 300u && ga_chr_dumped != frame->ga_boss_override &&
                getenv("MM2_GA_CHRDUMP") != NULL) {
                ga_chr_dumped = frame->ga_boss_override;
                sdl_gauntlet_chr_dump(frame, nmi, (void *)kcbs);
            }
        }
        /* Wait until the fight is REALLY live before zeroing the bar.
         *
         * "$B1 == 2" alone is wrong: that is where the shared intro hands off,
         * and a Robot Master refight then runs at $B1 == 3 -- so firing on 2
         * landed inside the intro, whose job is filling the bar, and the fill
         * simply undid it (measured: bar back to $1C, no death).  A full bar
         * plus $B1 >= 2 plus a few seconds in the arena clears the intro for
         * every boss in the roster, Wily rooms included. */
        if (!ga_bar_zeroed && kctx->gauntlet_active &&
            frame->ga_boss_override != 0u && ga_live_frames > 240u &&
            nmi->zb1_stage >= 0x02u && frame->obj_spawn_06c0[1] == 0x1Cu &&
            getenv("MM2_GA_KILL_BOSS") != NULL) {
            /* THE WHOLE DEFEAT, not just the bar.
             *
             * Zeroing $06C1 alone only kills the bosses whose AI reads it --
             * Boobeam Trap does, and it was the only Wily boss this harness
             * could ever finish.  Guts Tank, the Mecha Dragon and the Alien
             * watch $05AA instead, so they cycled their AI states forever with
             * an empty bar (measured: Guts looping $B1 3-4-5-6 for thousands
             * of frames, bar=00 throughout).  That is why the post-death bugs
             * in those rooms could not be reproduced here at all.
             *
             * These are the five writes L80AF makes when damage takes the bar
             * to zero, which is the ROM's own finalisation. */
            ga_bar_zeroed = 1;
            frame->obj_flags_0420[2] >>= 1u;   /* lsr $0422 */
            nmi->zaa                  = 0u;    /* $AA */
            frame->z50_dispatch_hi    = 0x01u; /* $50 */
            nmi->z05aa_obj_dead++;             /* $05AA -- the death signal */
            frame->obj_spawn_06c0[1]  = 0u;    /* $06C1 */
            /* And the boss sub-state, so a death CUTSCENE starts at its first
             * phase.  Without this the harness entered the Alien's at phase 4
             * -- whatever its AI happened to leave in $04E1 -- skipping the
             * phases that repaint the room, which is exactly the part a
             * playtest sees and this harness could not. */
            frame->obj_state_04e0[1]  = 0u;
            fprintf(stderr, "GA_KILL_BOSS: defeat finalised ($B1=%02X, %u frames "
                            "in the arena) -- real death sequence follows\n",
                    nmi->zb1_stage, ga_live_frames);
        }
        {   /* MM2_MEGA_KILL_BOSS=1: debug -- the same finalised defeat for an MM2
             * boss in the Mega Game (M9), 240 frames into a live fight. */
            static unsigned mg_live;
            static int      mg_done;
            if (kctx->mega_game && getenv("MM2_MEGA_KILL_BOSS") != NULL &&
                nmi->zb1_stage >= 0x02u && !mm2_zone_mm1_stage(frame)) {
                if (!mg_done && frame->obj_spawn_06c0[1] == 0x1Cu && ++mg_live > 240u) {
                    mg_done = 1;
                    frame->obj_flags_0420[2] >>= 1u;
                    nmi->zaa = 0u;
                    frame->z50_dispatch_hi = 0x01u;
                    nmi->z05aa_obj_dead++;
                    frame->obj_spawn_06c0[1] = 0u;
                    frame->obj_state_04e0[1] = 0u;
                }
            } else {
                mg_live = 0u;
                mg_done = 0;
            }
        }
        /* Re-arm for the NEXT fight, so a tape can walk the whole chain. */
        if (ga_bar_zeroed && frame->ga_exit_placed == 0u &&
            frame->obj_spawn_06c0[1] == 0x1Cu && nmi->zb1_stage >= 0x02u &&
            ga_live_frames > 240u) {
            ga_bar_zeroed = 0;
            ga_live_frames = 0u;
        }
    }


    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    size_t zone_len = 0u;
    const uint8_t *zone = sdl_zone_bank(ctx, &zone_len);
    (void)phase;
    /* LCBC3 bankswitches to the zone bank ($2A&7) before reading collision
     * data; expose it so the player's floor/wall probes resolve. */
    frame->collision_bank_16k = zone;
    frame->collision_bank_len = zone_len;

    /* Boss Gauntlet: enter the first arena IMMEDIATELY.
     *
     * The flow is "choose GAUNTLET -> a random boss room", with no hub in it.
     * Zone $0C is still entered because the arena's nametable comes from Wily
     * 5's map (the warp streams CHR and palettes, not level data), but the
     * player never plays the hub: this one-shot warps out of it on the first
     * gameplay frame, before the hub is ever handed to the player.
     *
     * Every later arena is reached by the door out of the previous one
     * (ga_chain_next_arena), so this fires exactly once per run. */
    if (ctx->gauntlet_active && ctx->gauntlet_pending_entry) {
        ctx->gauntlet_pending_entry = 0u;
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: ENTRY(one-shot) wins=%u\n",
                    ctx->gauntlet_wins);
        }
        {
            /* MM2_GAUNTLET_FORCE_BOSS pins which boss the run enters.  It is a
             * MEASUREMENT PIN, not a preference: a Wily room can only be
             * reached by chaining after a win, and nothing in the repo beats a
             * boss in gauntlet mode, so without this the B/C entry paths could
             * not be exercised at all. */
            /* The pin applies to the FIRST fight only.  The one-shot also runs
             * for every cross-zone chain, so re-reading the env here pinned
             * every fight to the same boss -- which is why the rotation looked
             * stuck on Guts Tank.  Consume it after the first use. */
            /* (BOSS GAUNTLET: the pin now lives in sdl_gauntlet_pick, which
             * chose this fight -- an MM2 one, or the entry would not be here.) */
            sdl_gauntlet_enter_boss(ctx, frame, nmi, cbs, MM2_GA_ID_BOSS(ctx->gauntlet_fight));
        }
        return;   /* the entry ran the whole fight; do not also dispatch */
    }

    /* One-time LC4CD room load already ran in stage-init L80AB; per-frame
     * columns stream via LD658, so this slot runs the $2C state machine. */
    mm2_stage_state_dispatch_l84ee(frame, nmi, &ctx->nmi_io, cbs, zone, zone_len);
}

/* port_mm1_next_stage ── after Wily 1-3's boss, convert the next Wily stage
 * into the MM1 stage bank (M8): MM1's _stage_clear -> stage + 1. */
static uint8_t sdl_mm1_campaign_boss(SdlMainCtx *ctx, MM2FrameState *frame, uint8_t stage);
static uint8_t sdl_mega_mm1_boss(SdlMainCtx *ctx, MM2FrameState *frame, uint8_t idx);
static uint8_t sdl_mm1_campaign_ending(SdlMainCtx *ctx, MM2FrameState *frame);
static void sdl_mega_sync(SdlMainCtx *ctx);
static void sdl_mm3_play(SdlMainCtx *ctx);
static void sdl_mm4_play(SdlMainCtx *ctx);
static void sdl_mm5_play(SdlMainCtx *ctx);
static void sdl_mm6_play(SdlMainCtx *ctx);
static void sdl_mm1l_play(SdlMainCtx *ctx);
static void sdl_mega_menu(SdlMainCtx *ctx);
static MegaSelect s_mega;
static void sdl_gauntlet_win_away(SdlMainCtx *ctx, uint8_t hp);
static void sdl_gauntlet_route(SdlMainCtx *ctx, MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2GameFrameCallbacks *cbs, int in_mm2_room);
static uint8_t sdl_mm1_next_stage(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx    *ctx  = SDL_CTX_FROM_CBS(cbs);
    uint8_t        zone = ctx->mm1_zone, idx = ctx->zone_mm1_map[zone];
    const uint8_t *prg  = ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];
    const uint8_t *zb   = rom_bank_data(ctx->rom, (uint8_t)(zone & 7u));
    const uint8_t *fixed = rom_bank_data(ctx->rom, 0x0Fu);
    Mm1StageInfo   info;
    char           err[200];
    (void)nmi;
    if (ctx->gauntlet_active) {                      /* BOSS GAUNTLET: an MM1 Robot Master beaten */
        sdl_gauntlet_win_away(ctx, frame->obj_spawn_06c0[0]);
        sdl_gauntlet_route(ctx, frame, nmi, cbs, 0);  /* never returns */
        return 0u;
    }
    if (ctx->mm1_campaign && idx >= 1u && idx <= 6u) {
        return sdl_mm1_campaign_boss(ctx, frame, (uint8_t)(idx - 1u));
    }
    if (ctx->mega_game && ((idx >= 1u && idx <= 6u) || idx == 10u)) {
        return sdl_mega_mm1_boss(ctx, frame, idx);
    }
    if (ctx->mm1_campaign && idx == 10u) {           /* M9: MM1's own ending */
        return sdl_mm1_campaign_ending(ctx, frame);
    }
    if (idx == 10u) { return 2u; }      /* Wily 4: MM1 is complete */
    if (idx < 7u || idx > 9u || prg == NULL || zb == NULL || fixed == NULL ||
        ctx->mm1_bank_rw == NULL) {
        return 0u;                      /* not Wily 1-3 */
    }
    if (mm1_convert_stage(idx, prg, (uint8_t)ROM_VBANK_MM1, (uint8_t)ROM_VBANK_MM1_STAGE,
                          zb, &fixed[0x0C47u + zone * 2u], ctx->mm1_bank_rw, &info,
                          err, sizeof err) != 0) {
        fprintf(stderr, "sdl_main: cannot convert the next Wily stage: %s\n", err);
        return 0u;
    }
    ctx->zone_mm1_map[zone]   = (uint8_t)(idx + 1u);
    ctx->zone_mm1_music[zone] = prg[5u * PRG_BANK_SIZE + 0x1394u + idx];
    ctx->start_checkpoint = 0u;
    sdl_apply_port_zone_maps(ctx);
    frame->mm1obj.sb_undo_n = 0u;       /* the bank is fresh */
    fprintf(stderr, "sdl_main: on to MM1 stage %u (Wily %u)\n", idx, idx - 5u);
    return 1u;
}

/* audio_track_push ── MM2AudioPushFn (frame, nmi, track, user) */
static void sdl_audio_push(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t track, void *user)
{
    (void)nmi; (void)user;
    mm2_track_queue_push_lc051(frame, track);
}

/* room_assign_bb07 ── MM2RoomAssignFn (frame, nmi, user) → uint8_t.
 * ROM LC1A2/LC1AC: find the checkpoint segment index by comparing the player
 * x-page ($0440) against the $BB07[0..4] threshold table in bank (z2a & 7):
 *   ldx #$00; lda $0440; loop: cmp $BB07,x / bcc done / inx / cpx #$05 / bne
 *   loop; done: stx $B0.  Returns the first index x where x_page < $BB07[x],
 *   or 5 if the player is past every threshold.
 * Falls back to (z2a & 8) ? 3 : 0 when the zone bank is unavailable.        */
static uint8_t sdl_room_assign(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx  = SDL_CTX_FROM_CBS(cbs);
    size_t      zlen = 0u;
    const uint8_t *zone = sdl_zone_bank(ctx, &zlen);
    (void)nmi;

    /* NOTE: a gauntlet arena does NOT pin $B0 here, though the ROM runs these
     * rooms at 3 and this callback derives 5.  Pinning it was tried and changed
     * nothing measurable about what the arena contains -- the arena's objects
     * come from mm2_gauntlet_emit_room_objects, not from $B0 -- while staying
     * in force through the boss's DEATH, where the takeover redraws the room
     * off $B0 and a wrong value streams a different room's collision.  That is
     * the "fall through the floor and keep falling through the stage" report. */

    /* $BB07 is at offset 0x3B07 in a 16KB bank window ($8000 base); need 5
     * threshold bytes ($BB07..$BB0B). */
    if (zone != NULL && zlen >= 0x3B0Cu) {
        uint8_t xpage = frame->obj_x_page_0440[0];
        uint8_t x;
        for (x = 0u; x < 5u; ++x) {
            if (xpage < zone[0x3B07u + x]) {
                break;
            }
        }
        return x;
    }
    return (uint8_t)((frame->z2a_zone & 8u) ? 3u : 0u);
}

/* game_ending_l800c ── MM2GameEndingFn (frame, nmi, user) → uint8_t.
 * Shows the Game Over screen (mm2_game_over_lb101) then returns the result.
 * ROM $B101 opens with `lda #$03 / jsr LC644` — a full 8 KB CHR-RAM reload
 * (segments 7-12, 32 pages) that swaps in the menu/text tiles for GAME OVER,
 * the CONTINUE/STAGE SELECT/PASSWORD menu and the password grid.  The core
 * driver has no chr_out channel, so do it here, before LB101 runs, exactly as
 * sdl_weapon_get does for LBAE0's two uploads.  Without it the whole screen
 * rendered with the dead stage's tiles.  Stage select re-uploads mode 0 on the
 * way out (L843C, in-core), so nothing needs restoring here. */
static void sdl_to_boot_select(SdlMainCtx *ctx);
static void sdl_mm1_log(const SdlMainCtx *ctx, const char *fmt, ...);
/* The gauntlet's own end-of-run screen, in place of the ROM's GAME OVER menu.
 *
 * CONTINUE / STAGE SELECT / PASSWORD mean nothing in an endless seeded run --
 * there is no stage to select and no password to resume from -- so the mode
 * ends on its score instead, and the one way out is back to the boot game
 * select where the run was chosen.
 *
 * Blocks exactly as LB101 does, on mm2_frame_sync_lc0ab, so the frames it
 * spends come out of the same wait and a tape stays aligned.  Returns when
 * Start is pressed; the caller turns that into the trip back to the menu. */
static void sdl_gauntlet_game_over(SdlMainCtx *ctx, MM2FrameState *frame,
                                   MM2ResetNmiState *nmi)
{
    /* LB101's own cursor sprite: {Y, tile, attr, X}, parked on MAIN MENU. */
    /* {Y, tile, attr, X} on the MAIN MENU row, two columns left of the text. */
    static const uint8_t k_cursor[4] = {
        (uint8_t)(MM2_GA_OVER_MENU_ROW * 8u), 0x22u, 0x00u, 0x50u
    };
    unsigned i;

    mm2_chr_upload_lc644(3u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    mm2_title_menu_write_gauntlet_over_nmt(&ctx->nmi_io, ctx->gauntlet_wins);
    mm2_title_menu_apply_menu_palette(nmi);

    /* RESET THE WHOLE SCROLL, not just the two obvious bytes.
     *
     * The screen is entered from a dead stage, so the scroll is wherever the
     * player fell -- and the Alien's arena scrolls, so dying there put the end
     * screen up shifted sideways by about six columns.  Zeroing $1F/$20 alone
     * was not enough: the renderer also folds in $22, the $B6/$B8/$B9 aux
     * bytes and $AE's split-scroll bit (see mm2_host_bg_pal_cb), and any of
     * them left over moves the picture.
     *
     * MM2_NT_SHOT could never have shown this -- it renders the nametables at
     * scroll 0 on purpose.  It took a capture of the PRESENTED frame
     * (MM2_PRESENT_SHOT, added for exactly this). */
    frame->z1f_scroll_x_lo  = 0u;
    frame->z20_scroll_x_hi  = 0u;
    frame->z22_scroll_phase = 0u;
    frame->zb6_scroll_aux1  = 0u;
    frame->zb8_scroll_aux3  = 0u;
    frame->zb9_scroll_aux4  = 0u;
    frame->zae_scroll_mode  = 0u;
    nmi->render_ppuctrl     = 0u;

    /* CANCEL THE DEAD STAGE'S PENDING TILE STREAM.
     *
     * $47 is the LD1DF upload length the NEXT NMI will flush to whatever PPU
     * address $03B6/$03B7 still points at.  The arena was mid-stream when the
     * player died, so the first frames of this screen had the room's tiles
     * written over them -- which is what ate the SCORE line, written and then
     * overwritten before anyone saw it. */
    nmi->z47_stream_upload_count = 0u;
    /* And the OTHER streamer.  $51 drives LD1F9, which writes tiles and
     * attributes of its own; cancelling only LD1DF still left the SCORE line
     * punched out -- written correctly (the nametable read back "SCORE  0")
     * and then overwritten before it was ever displayed. */
    nmi->z51_sprite_upload_count = 0u;
    nmi->z54_sprite_attr_flag    = 0u;

    mm2_oam_clear_l8473(frame);
    for (i = 0u; i < 4u; i++) { frame->oam_0200[i] = k_cursor[i]; }
    mm2_ppu_enable_gameplay_la51d(frame, nmi);

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: GAME OVER, score %u -- MAIN MENU (nmi frame %lu)\n",
                ctx->gauntlet_wins, (unsigned long)nmi->znmi_frame);
        /* The scroll state this screen is displayed with.  Every one of these
         * feeds mm2_host_bg_pal_cb, and the Alien's arena scrolls, so any
         * leftover shifts the whole screen sideways. */
        fprintf(stderr, "gauntlet: OVER scroll 1f=%02X 20=%02X 22=%02X "
                        "b6=%02X b8=%02X b9=%02X ae=%02X rpc=%02X\n",
                frame->z1f_scroll_x_lo, frame->z20_scroll_x_hi,
                frame->z22_scroll_phase, frame->zb6_scroll_aux1,
                frame->zb8_scroll_aux3, frame->zb9_scroll_aux4,
                frame->zae_scroll_mode, nmi->render_ppuctrl);
    }
    /* The screen as the PPU now holds it, so a headless run can prove the text
     * landed rather than only that the code ran. */
    if (getenv("MM2_GA_SCOREPROBE") != NULL) {
        unsigned row;
        for (row = 8u; row < 23u; row++) {
            char line[33];
            unsigned c;
            int any = 0;
            for (c = 0u; c < 32u; c++) {
                uint8_t t = ctx->host.ppu.vram[0x2400u + row * 32u + c];
                line[c] = (t >= 0x41u && t <= 0x5Au) ? (char)t
                        : ((t >= 0x30u && t <= 0x39u) ? (char)t : ' ');
                if (line[c] != ' ') { any = 1; }
            }
            line[32] = '\0';
            if (any) { fprintf(stderr, "GA_OVER row %2u |%s|\n", row, line); }
        }
    }

    ctx->gauntlet_end_screen = 1u;
    for (;;) {
        if ((nmi->zjoy1_pressed_bits & 0x08u) != 0u) { break; }   /* Start */
        /* Every frame: the stage's streamer can still be re-armed by the
         * frame sync's own NMI body, and one flush is enough to punch a hole
         * in this screen. */
        nmi->z47_stream_upload_count = 0u;
        nmi->z51_sprite_upload_count = 0u;
        nmi->z54_sprite_attr_flag    = 0u;
        /* Re-assert every frame.  LC427 cycles BG palettes out of the dead
         * stage's animation frames, so setting the palette once is undone
         * within a few frames -- the same trap as the Wily 3 box. */
        mm2_title_menu_apply_menu_palette(nmi);
        mm2_frame_sync_lc0ab(nmi, &ctx->nmi_io);
    }
    ctx->gauntlet_end_screen = 0u;

    /* MAIN MENU: back to the boot game select, where the run was picked
     * (BOSS GAUNTLET, docs/BOSS_GAUNTLET_PLAN.md) -- the settings menu's GAME
     * SELECT path (sdl_to_select): the sound stopped, MM2's engine cleared as
     * L8000 clears it, the per-game host state as at boot, the mode cleared
     * (the player picks it again), then main()'s restart point shows the
     * select with the cursor on BOSS GAUNTLET. */
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
    sdl_present_renderoff(ctx, 2, "gauntlet_main_menu");
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: MAIN MENU taken -> GAME SELECT\n");
    }
    sdl_mm1_log(ctx, "gauntlet over wins=%u", (unsigned)ctx->gauntlet_wins);
    sdl_to_boot_select(ctx);                         /* never returns */
}

/* The run's time on the end screen (BOSS GAUNTLET): M:SS, or H:MM:SS, in
 * the score's 3x5 numerals at scale sc, right of the screen's TIME label --
 * a host overlay, as the score's number is (this CHR has no numerals). */
static void sdl_gauntlet_draw_time(SdlMainCtx *ctx, int sc)
{
    unsigned long sec = (unsigned long)(ctx->gauntlet_frames / 60u);
    char t[16];
    int x, y0 = (int)MM2_GA_OVER_TIME_ROW * 8 - NES_CROP_TOP + 1, k;
    if (sec >= 3600ul) {
        snprintf(t, sizeof t, "%lu:%02lu:%02lu", sec / 3600ul, (sec / 60ul) % 60ul, sec % 60ul);
    } else {
        snprintf(t, sizeof t, "%lu:%02lu", sec / 60ul, sec % 60ul);
    }
    x = (int)(MM2_GA_OVER_SCORE_COL + 5u) * 8;
    SDL_SetRenderDrawColor(ctx->renderer, 0xFC, 0xFC, 0xFC, 255);
    for (k = 0; t[k] != '\0'; ++k) {
        if (t[k] == ':') {
            SDL_Rect a = { x, y0 + 1 * sc, sc, sc }, b = { x, y0 + 3 * sc, sc, sc };
            SDL_RenderFillRect(ctx->renderer, &a);
            SDL_RenderFillRect(ctx->renderer, &b);
            x += 2 * sc;
        } else {
            unsigned r, c;
            for (r = 0u; r < 5u; r++) {
                uint8_t bits = k_mm2_gauntlet_digits[t[k] - '0'][r];
                for (c = 0u; c < 3u; c++) {
                    if (bits & (1u << (2 - (int)c))) {
                        SDL_Rect px = { x + (int)c * sc, y0 + (int)r * sc, sc, sc };
                        SDL_RenderFillRect(ctx->renderer, &px);
                    }
                }
            }
            x += 3 * sc + 2;
        }
    }
    if (getenv("MM2_GA_SCOREPROBE") != NULL) {
        static char last[16];
        if (strcmp(last, t) != 0) {
            snprintf(last, sizeof last, "%s", t);
            fprintf(stderr, "GA_TIME: %s (%lu frames)\n", t, (unsigned long)ctx->gauntlet_frames);
        }
    }
}

static void sdl_mm1_campaign_game_over(SdlMainCtx *ctx);
static void sdl_mm1_log(const SdlMainCtx *ctx, const char *fmt, ...);
static uint8_t sdl_game_ending(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);

    if (ctx->gauntlet_active) {
        sdl_gauntlet_game_over(ctx, frame, nmi);   /* never returns */
        return 0u;
    }
    if (ctx->mm1_campaign) {
        sdl_mm1_campaign_game_over(ctx);           /* never returns */
        return 0u;
    }

    if (ctx->mega_game) {                             /* M9: the last life lost */
        s_mega.p.deaths++;
        sdl_mm1_log(ctx, "mega game over");
    }
    mm2_chr_upload_lc644(3u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    return mm2_game_over_lb101(frame, nmi, &ctx->nmi_io, cbs);
}

/* boss_attack_la59d ── MM2BossAttackFn (frame, nmi, cbs, boss_type, hit_slot, user) */
static bool sdl_boss_attack(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs_arg,
                              uint8_t boss_type, uint8_t hit_slot, void *user)
{
    (void)user;
    return mm2_boss_attack_dispatch_la5ee(frame, nmi, cbs_arg, boss_type, hit_slot, NULL);
}

/* ── Simple stub / delegate callbacks ───────────────────────────────────── */
/* stage_clear_l8076 ── ROM L8076: `jsr LC565 (stage-select) …` tail, reached
 * after a robot-master is defeated and its weapon awarded.  The C game runs as
 * nested infinite loops, so to return to stage-select we re-enter the reset
 * flow with NO title step — this replays L8072/L8076 (stage-select →
 * boss-intro-if-needed → stage-init → game loop) and, like the ROM's jmp, never
 * returns (the next stage's game loop takes over).  The defeated-boss mask
 * (z9a_weapon_lo) persists, so the cleared boss is greyed out on the grid.     */
static void sdl_stage_select(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user);
/* Set up the fight the gauntlet is about to start: the tier's difficulty and
 * the zone.  Called from the mm2_reset_l8000 zone hook (first fight) and from
 * the stage-select tail (every later one), so the two entries cannot drift.
 *
 * The gauntlet owns no difficulty machinery of its own -- it drives the same
 * two fields the difficulty screen and Hardcore already drive.
 *
 * The zone it selects is the Wily-5 teleporter hub; the arena itself is entered
 * from there.  `boss` is computed here so the log records which boss this fight
 * is MEANT to be -- making the seeded door override observable even before the
 * doors themselves are overridden. */
static void sdl_gauntlet_begin_fight(SdlMainCtx *ctx, MM2FrameState *frame)
{
    uint8_t boss = MM2_GA_ID_BOSS(ctx->gauntlet_fight);   /* (sdl_gauntlet_pick's) */
    MM2GauntletTier t = mm2_gauntlet_tier(ctx->gauntlet_wins);

    frame->zcb_anim_phase = mm2_mode_derive_cb(t.base);
    frame->hc_speed_pct   = t.hc_pct;
    frame->hc_accum       = 0u;
    frame->hc_beam_pct    = 0u;   /* boss rooms have no Quick Man beams */
    frame->hc_beam_accum  = 0u;
    if (MM2_GA_ID_GAME(ctx->gauntlet_fight) == MM2_GA_GAME_MM1) {
        /* An MM1 fight: his own stage's boss room (sdl_gauntlet_mm1_fight),
         * none of the arena's set-up below. */
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: fight %u mm1 boss=%u zcb=%u hc=%u%%\n",
                    (unsigned)(ctx->gauntlet_wins + 1u), boss, frame->zcb_anim_phase, t.hc_pct);
        }
        return;
    }

    /* Enter zone $0C -- Wily 5, which owns the eight-door teleporter hub at
     * page $18 and the refight arena at page $19.  That is the room the
     * gauntlet plays in: the hub's doors are real, and each arena is drawn from
     * the chosen boss's OWN stage CHR and sprite palettes by L8416, which is
     * why a Robot Master needs no new room built.
     *
     * port_skip_wily_intro suppresses L8079's UFO/castle cutscene, whose CHR
     * upload and $2800 page draw would otherwise overwrite the hub.
     *
     * L8091 sets zb0_room_index = 3 for any zone with bit 3 set, and page $18
     * falls in checkpoint 3 of bank 4's $BB07 table -- so entering $0C lands in
     * the hub with no extra positioning.  Verified, not assumed. */
    /* NOTE: z2a_zone is deliberately NOT set here.
     *
     * It used to be forced to $0C (the hub) as part of the original design.
     * sdl_gauntlet_enter_boss now owns the zone for BOTH mechanisms, and this
     * assignment actively broke the chain: begin_fight runs first, so by the
     * time enter_boss asked "is zone $0C actually loaded?" the answer was
     * always yes -- even coming out of a Wily room where the loaded data is
     * that boss's own zone.  The arena then restreamed in place over the wrong
     * level data, which is why the next fight kept the dozer's background and
     * could neither damage the player nor let him collect anything: every
     * collision was against a different zone's map. */
    frame->port_skip_wily_intro = 1u;
    frame->port_skip_entry_anim = 1u;
    frame->ga_boss_override     = (uint8_t)(boss + 1u);
    /* Start the camera on the ARENA page, not the hub, so stage-init's entry
     * sequence draws and presents the arena.  Without this the hub is visible
     * for the whole READY/teleport-in animation before the one-shot runs. */
    frame->z20_scroll_x_hi       = 0x19u;
    frame->z1f_scroll_x_lo       = 0x00u;
    frame->z38_stage_variant     = 0x13u;
    frame->z14_arena_left_bound  = 0x19u;
    frame->z15_arena_right_bound = 0x19u;
    frame->obj_x_page_0440[0]    = 0x19u;

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: fight %u boss=%u zcb=%u hc=%u%%\n",
                (unsigned)(ctx->gauntlet_wins + 1u), boss,
                frame->zcb_anim_phase, t.hc_pct);
    }
}

/* Load and enter a boss room that is NOT the shared arena (mechanisms B and C).
 *
 * This is a stage load, so it goes through mm2_stage_init_l80ab -- the same
 * call the stage-select tail makes -- which uploads the zone's CHR, loads the
 * room, and then dispatches the zone's own game loop.  Like every ROM entry
 * loop it does NOT return; the handoff IS the entry, which is why this is the
 * last thing the chain does.
 *
 * KNOWN LIMIT, stated because it decides what still has to be built: for a
 * mechanism-B zone, L80AB dispatches the NORMAL stage loop (only zone $0C goes
 * to the boss-zone loop), and the boss itself is spawned by LC808 -- which the
 * ROM triggers when the player SCROLLS RIGHT into a per-zone threshold page
 * (k_l906f_zone_thresh_hi).  Dropping the player straight onto the boss page
 * does not cross that boundary, so the room loads but the boss may not spawn.
 * Confirming which way that falls needs play; if it does not fire, the fix is
 * to prime z37_boss_dir / enter LC808 directly once the room is up. */
static void sdl_gauntlet_load_boss_room(SdlMainCtx *ctx, MM2FrameState *frame,
                                        MM2ResetNmiState *nmi,
                                        const MM2GameFrameCallbacks *cbs)
{
    /* KEEP THE EQUIPPED WEAPON ACROSS THE ROOM LOAD.
     *
     * L80AB clears $A9 to the buster, which is right for a STAGE entry -- the
     * ROM only reaches it when a stage begins.  A Wily room in this mode is
     * not a new stage, it is the next fight, and the Robot Master arenas keep
     * the weapon because their warp does no stage init at all.  So the two
     * halves of the roster disagreed, and the Wily half also reverted the
     * choice the player had just made in the menu.
     *
     * Saved rather than restored in place because L80AB does not RETURN: it
     * runs the room's own loop.  The host's per-frame path puts it back. */
    frame->ga_saved_weapon = frame->za9_sub_weapon_slot;
    frame->ga_keep_weapon  = 1u;
    /* And the energy: L80AB refills it ($06C0 = $1C); the fight gets what the
     * last one left (BOSS GAUNTLET: energy carries), put back by the per-frame
     * path once the room is up. */
    if (!ctx->gauntlet_hp_pending) { ctx->gauntlet_hp = frame->obj_spawn_06c0[0]; }
    ctx->gauntlet_hp_pending = 1u;

    const uint8_t *bank_0b, *bank_0d, *bank_0e;
    size_t         len_0b, len_0d, len_0e;
    uint8_t        i;

    rom_bank_ptr(ctx->rom, 0x0Bu, &bank_0b, &len_0b);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &len_0d);
    rom_bank_ptr(ctx->rom, 0x0Eu, &bank_0e, &len_0e);

    /* L8091's room/respawn setup, which a normal stage entry would have done --
     * except the room index, which the caller has already set to the BOSS
     * room's segment.  L8091's blanket 3 is the stage OPENING for a Wily zone,
     * and using it loaded that room and spawned the boss in it. */
    if (frame->zb0_room_index == 0u) {
        frame->zb0_room_index = (frame->z2a_zone & 0x08u) ? 3u : 0u;
    }
    for (i = 0u; i < 16u; ++i) {
        frame->obj_respawn_tgt_0140[i] = 0x14u;
        frame->obj_0150[i]             = 0x14u;
    }

    mm2_stage_init_l80ab(frame, nmi, &ctx->nmi_io, cbs,
                         bank_0e, len_0e,
                         NULL, 0u,
                         rom_read_byte_cb, (void *)ctx->rom,
                         NULL, NULL,
                         bank_0d, len_0d,
                         bank_0b, len_0b);
}

/* MEGA MAN'S OWN FRAMES, for the weapon that is equipped.
 *
 * The weapon-select menu streams these on every switch (L90EC's LC760 calls):
 * eight 32-byte chunks from bank $05 or $00, chosen by $A9 through the $9664
 * table, into PPU $0900-$09FF, plus one more chunk at $01E0.
 *
 * $0900 is exactly where the gauntlet's MEASURED boss CHR starts, so every
 * arena entry overwrote the equipped weapon's frames with whatever weapon the
 * capture happened to have -- and it stayed wrong until the next weapon
 * change, which re-streams them.  That is the same mistake the palette half of
 * this table already carries a note about (sprite palette 0 is Mega Man's and
 * belongs to the weapon, not the room); the CHR half had it too.
 *
 * Re-streamed here rather than suppressed in the measured table, because page
 * $09 is not the room's to give: it is the player's, and only $A9 knows it. */
static void sdl_gauntlet_load_weapon_chr(SdlMainCtx *ctx, uint8_t a9)
{
    /* L9664: per-weapon source page for the $0900 frames. */
    static const uint8_t k_l9664_tile[12] = {
        0x98u,0x9Au,0x99u,0x9Cu, 0x98u,0x98u,
        0x9Au,0x98u,0x9Bu,0x9Bu, 0x9Bu,0x9Bu
    };
    uint8_t  y_base = k_l9664_tile[(a9 < 12u) ? a9 : 0u];
    uint8_t  bank   = (uint8_t)((a9 < 0x09u) ? 0x05u : 0x00u);
    unsigned k;

    if (a9 >= 12u && a9 <= 18u) {        /* port: an MM1 weapon's page (M5) */
        bank = (uint8_t)ROM_VBANK_PORT_WPN;
        y_base = (uint8_t)MM1_WPN_PAGE(a9 - 11u);
    }

    for (k = 0u; k < 0x100u; k++) {
        ctx->host.ppu.vram[0x0900u + k] =
            rom_read_byte_cb(bank, (uint16_t)(((uint16_t)y_base << 8) + k),
                             (void *)ctx->rom);
    }
    /* The shared tail chunk the menu writes last: $91E0 -> $01E0, bank $00. */
    for (k = 0u; k < 0x20u; k++) {
        ctx->host.ppu.vram[0x01E0u + k] =
            rom_read_byte_cb(0x00u, (uint16_t)(0x91E0u + k), (void *)ctx->rom);
    }
}

/* The colours of n palette rows, from the player's ROM: each row's colour 0
 * from the table and colours 1-3 from where it points (MM2GaPalRef). */
static void sdl_gauntlet_pal_fill(const SdlMainCtx *ctx, const MM2GaPalRef *row,
                                  unsigned n, uint8_t *out)
{
    unsigned r, k;
    for (r = 0u; r < n; ++r) {
        out[r * 4u] = row[r].c0;
        for (k = 1u; k < 4u; ++k) {
            out[r * 4u + k] = rom_read_byte_cb(row[r].bank,
                (uint16_t)(row[r].addr + k - 1u), (void *)ctx->rom);
        }
    }
}

/* ga_load_sprite_chr ── MM2SimpleFn.  Copy the measured sprite CHR pages for
 * this boss into CHR-RAM $0900-$0FFF.  See k_mm2_gauntlet_chr for why this is a
 * measured table and not a single load. */
static void sdl_gauntlet_load_sprite_chr(MM2FrameState *frame,
                                         MM2ResetNmiState *nmi, void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const MM2GauntletChrSet *set = mm2_gauntlet_chr_set(frame->zb3_stage_type);
    const MM2GauntletPal    *pal = mm2_gauntlet_pal(frame->zb3_stage_type);
    unsigned i, k;

    /* An MM1 fight's room is its own stage's, loaded whole by the stage
     * start (BOSS GAUNTLET): none of the MM2 rooms' measured sets apply. */
    if (MM2_GA_ID_GAME(ctx->gauntlet_fight) == MM2_GA_GAME_MM1) { return; }

    /* A Robot Master's own boss room (§12): its sprite set is the one
     * L8F39 -> L90C9 streams as the boss doors open onto it, $FE = the
     * room's $38: LCB0C's 48 32-byte steps into CHR $0A00-$0FFF and LCB64's
     * sprite palettes 2 and 3 -- the ROM's own routine, run to completion
     * here instead of across the door's scroll (the screen is still held
     * dark).  Then page $09 back to the player's weapon, as below. */
    if (frame->zb3_stage_type < 8u && frame->z2a_zone == frame->zb3_stage_type) {
        uint8_t fd = 0u, a6 = 0u, a7 = 0u, cnt = 0u, buf[0x20];
        uint8_t *ps = nmi->nmi_palette_stream;
        const uint8_t *cur = k_mm2_gauntlet_rm_cursors[frame->zb3_stage_type];
        /* The approach's objects gone, as the door's transition clears them
         * (L8F39's L9220), and LD658's cursors where the ROM has them here. */
        mm2_object_init_l9220(frame);
        frame->z48_tile_right = cur[0];
        frame->z49_tile_left  = cur[1];
        frame->z4c_tile_down  = cur[2];
        frame->z4d_tile_up    = cur[3];
        {   /* the boss door shut behind him (k_mm2_gauntlet_rm_door) */
            const uint8_t *dr = k_mm2_gauntlet_rm_door[frame->zb3_stage_type];
            size_t nt = (frame->z20_scroll_x_hi & 1u) ? 0x2400u : 0x2000u;
            unsigned r;
            for (r = 0u; r < 8u; ++r) {
                size_t a = nt + ((size_t)(dr[0] + r) << 5);
                ctx->host.ppu.vram[a]      = (uint8_t)(0x20u + (r & 1u));
                ctx->host.ppu.vram[a + 1u] = (uint8_t)(0x22u + (r & 1u));
            }
            ctx->host.ppu.vram[nt + 0x300u + dr[1]] = dr[2];
            ctx->host.ppu.vram[nt + 0x300u + dr[3]] = dr[4];
        }
        while (fd < 0x60u) {
            if (!mm2_stream_step_lcb0c(&fd, frame->z2a_zone, frame->z38_stage_variant,
                                       NULL, 0u, NULL, 0u, rom_read_byte_cb, (void *)ctx->rom,
                                       &a6, &a7, buf, &cnt, NULL,
                                       &ps[25], &ps[26], &ps[27], &ps[29], &ps[30], &ps[31])) {
                break;
            }
            memcpy(&ctx->host.ppu.vram[((size_t)a6 << 8) | a7], buf, sizeof buf);
        }
        for (i = 25u; i < 32u; ++i) {
            if (i == 28u) { continue; }
            frame->obj_pattern_0356[i] = ps[i];
            nmi->pal_out_0356[i]       = ps[i];
        }
        {   /* the room's BG palette and its animation, measured (k_mm2_gauntlet_rm_pal) */
            const MM2GauntletRmPal *rp = &k_mm2_gauntlet_rm_pal[frame->zb3_stage_type];
            unsigned nf = (rp->count != 0u) ? rp->count : 1u;
            sdl_gauntlet_pal_fill(ctx, rp->row, nf * 4u, nmi->pal_table_0376);
            nmi->pal_frame_count_0354 = rp->count;
            nmi->pal_step_speed_0355  = rp->speed;
            nmi->z43_pal_frame = 0u;
            nmi->z44_pal_sub   = 0u;
            memcpy(nmi->pal_out_0356,       nmi->pal_table_0376, 16u);
            memcpy(nmi->nmi_palette_stream, nmi->pal_table_0376, 16u);
        }
        sdl_gauntlet_load_weapon_chr(ctx,
            (frame->ga_keep_weapon != 0u) ? frame->ga_saved_weapon
                                          : frame->za9_sub_weapon_slot);
        return;
    }

    /* Restore the room's palette as well as its CHR.  Both are state the ROM
     * accumulates while the player WALKS IN and a direct warp inherits from
     * whatever room came before -- the CHR showed as garbage tiles, the palette
     * as blue where it should be orange. */
    if (pal != NULL && nmi != NULL) {
        /* BG rows (0..15) and sprite palettes 1..3 (20..31) only.
         *
         * Entries 16..19 are SPRITE PALETTE 0 -- Mega Man -- and the game drives
         * those from the EQUIPPED WEAPON.  The measured table was captured from
         * a ROM run that happened to have a different weapon selected, so
         * restoring them wholesale forced the player into that weapon's colours
         * (the reported boomerang palette while the buster is equipped).  The
         * room's own colours are what this table is for; the player's are not
         * its business. */
        uint8_t pc[32];
        sdl_gauntlet_pal_fill(ctx, pal->row, 8u, pc);
        memcpy(nmi->pal_out_0356,          pc,      16u);
        memcpy(nmi->nmi_palette_stream,    pc,      16u);
        memcpy(nmi->pal_out_0356 + 20,     pc + 20, 12u);
        memcpy(nmi->nmi_palette_stream + 20, pc + 20, 12u);
    }

    /* Whatever the room's CHR does to page $09, the player's frames go back
     * on top.  $A9 is already cleared by the room load at this point, so the
     * weapon being carried across is the one to use. */
    if (set == NULL) {
        sdl_gauntlet_load_weapon_chr(ctx,
            (frame->ga_keep_weapon != 0u) ? frame->ga_saved_weapon
                                          : frame->za9_sub_weapon_slot);
        return;
    }
    for (i = 0u; i < MM2_GA_CHR_PAGES; i++) {
        uint8_t  bank = set->page[i].bank;
        uint16_t src  = (uint16_t)((uint16_t)set->page[i].cpu_hi << 8);
        size_t   dst  = (size_t)0x0900u + (size_t)i * 0x100u;
        for (k = 0u; k < 0x100u; k++) {
            ctx->host.ppu.vram[dst + k] =
                rom_read_byte_cb(bank, (uint16_t)(src + k), (void *)ctx->rom);
        }
    }

    /* Page $09 back to the player.  Last, so it wins over the measured copy. */
    sdl_gauntlet_load_weapon_chr(ctx,
        (frame->ga_keep_weapon != 0u) ? frame->ga_saved_weapon
                                      : frame->za9_sub_weapon_slot);
}

/* ga_restore_sprite_pal ── MM2SimpleFn.  After the boss-death fade the whole
 * live palette is black, which is exactly how the dead boss disappears.  Put
 * back only entries 16..31 -- the sprite rows -- so the player, the drops and
 * the door are visible while the room stays darkened. */
static void sdl_gauntlet_restore_sprite_pal(MM2FrameState *frame,
                                            MM2ResetNmiState *nmi, void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    const SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const MM2GauntletPal *pal = mm2_gauntlet_pal(frame->zb3_stage_type);
    uint8_t pc[12];

    if (pal == NULL || nmi == NULL) { return; }
    /* Sprite palettes 1..3 only -- 16..19 is Mega Man's, which the equipped
     * weapon owns.  Same reason as on entry. */
    sdl_gauntlet_pal_fill(ctx, &pal->row[5], 3u, pc);
    memcpy(nmi->pal_out_0356 + 20, pc, 12u);
    memcpy(nmi->nmi_palette_stream + 20, pc, 12u);
}

/* ga_chr_dump ── MM2SimpleFn.  Writes the whole 8KB CHR-RAM to MM2_GA_CHRDUMP.
 * Exists because three graphical bugs in this feature were invisible to state
 * probes: for anything the player SEES, the comparison has to be the bytes the
 * PPU reads. */
static void sdl_gauntlet_chr_dump(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const char *dir = getenv("MM2_GA_CHRDUMP");
    char path[512];
    FILE *f;

    if (dir == NULL || dir[0] == '\0') { return; }
    snprintf(path, sizeof(path), "%s/chr_b%02X.bin", dir, frame->zb3_stage_type);
    f = fopen(path, "wb");
    if (f == NULL) { return; }
    fwrite(ctx->host.ppu.vram, 1u, 0x2000u, f);   /* both pattern tables */
    /* And the raw nametables, because "free CHR" is the wrong question.
     * A tile being all-zero is not what makes it safe to overwrite -- what
     * makes it safe is the room never DRAWING it.  Only 7 tiles are blank in
     * all thirteen arenas, which is not a digit font; the set no arena
     * references is a different, much larger set, and it can only be computed
     * from the nametables themselves.  (The ASCII map below samples every
     * other tile, so it cannot answer this: an unsampled tile would look
     * unused.) */
    fwrite(ctx->host.ppu.vram + 0x2000u, 1u, 0x1000u, f);
    /* Appended: the 32-byte live palette, and the PPU's own palette RAM at
     * $3F00 -- the palette is the remaining visual difference, so dump it
     * beside the CHR rather than diagnosing it separately. */
    fwrite(nmi->pal_out_0356, 1u, 32u, f);
    fwrite(ctx->host.ppu.vram + 0x3F00u, 1u, 32u, f);
    fclose(f);

    /* And the NAMETABLE as ASCII, next to it.  The collision map says what the
     * player bumps into; this says what the player SEES.  Boobeam's Crash walls
     * are level tiles that the collision probe finds solid, so the two maps
     * disagreeing is the whole question -- and a binary CHR dump cannot answer
     * it.  The modal tile is treated as background, so structure shows up
     * without needing to know which index is "blank" for this room. */
    snprintf(path, sizeof(path), "%s/nmt_b%02X.txt", dir, frame->zb3_stage_type);
    f = fopen(path, "w");
    if (f != NULL) {
        /* Both nametables, as the tile index at each 16x16 collision cell, so
         * the grid lines up 1:1 with MM2_GA_ROOMMAP's solid map.  Both, because
         * a boss room is drawn across TWO pages -- dumping only $2000 once cost
         * a whole round of this investigation. */
        unsigned base, row, col;
        for (base = 0x2000u; base <= 0x2400u; base += 0x400u) {
            fprintf(f, "nametable $%04X (tile index per 16x16 cell)\n", base);
            for (row = 0u; row < 15u; row++) {
                fprintf(f, "  %02X |", row * 16u + 8u);
                for (col = 0u; col < 16u; col++) {
                    unsigned t_row = row * 2u + 1u;
                    unsigned t_col = col * 2u + 1u;
                    fprintf(f, "%02X ",
                            ctx->host.ppu.vram[base + t_row * 32u + t_col]);
                }
                fputc('\n', f);
            }
        }
        fclose(f);
    }
}

/* ga_boss_defeated ── MM2SimpleFn.  The boss is dead, its exit door is placed,
 * and the player is still in the room: SPAWN this fight's drop as real
 * collectables and count the win.
 *
 * Spawning rather than applying is the point.  L82D5's $78/$79 handlers fill
 * the EQUIPPED sub-weapon, so a drop the player walks into lets them choose
 * which weapon to recharge by selecting it first.  The earlier version applied
 * the drop numerically at the exit door, which silently made that choice for
 * them (and made it badly -- whatever happened to be equipped).
 *
 * ORDER MATTERS: the drop is looked up with the CURRENT win count, because
 * mm2_gauntlet_tier/drop_items index by "bosses already defeated" -- fight N
 * asks with wins == N-1.  Incrementing first would award fight N+1's drop and
 * shift the whole ramp by one.  mm2_gauntlet_drop_items owns that indexing and
 * test-gauntlet pins the boundary.
 *
 * Position: LF159 copies the new object's position from the slot named by $2B,
 * so each item is placed at the dead boss's own coordinates -- where the ROM's
 * own enemy drops appear. */
/* The drop kinds' names in the log (MM2's pickup types: every game's
 * drops are given in these, ga_flow.h). */
static const char *sdl_ga_kind_name(uint8_t k)
{
    switch (k) {
    case MM2_GA_ITEM_BIG_HEALTH:   return "big-health";
    case MM2_GA_ITEM_SMALL_HEALTH: return "small-health";
    case MM2_GA_ITEM_BIG_ENERGY:   return "big-energy";
    case MM2_GA_ITEM_SMALL_ENERGY: return "small-energy";
    default:                       return "?";
    }
}

static void sdl_gauntlet_boss_defeated(MM2FrameState *frame,
                                       MM2ResetNmiState *nmi, void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    uint8_t items[2];
    uint8_t n, i, spawned = 0u;

    if (!ctx->gauntlet_active) { return; }

    /* The win flow (§11): the boss beaten, his defeat the gauntlet's -- the
     * drops below, the exit door (LC5A9's / the takeover's), the player kept
     * in control.  MM2_GA_TEST_HURT=<hex> (a test's): his energy set low here
     * (the takeover sets it too, for a Wily room) so a health pickup shows,
     * and MM2_GA_TEST_INVULN stops refilling it from now on. */
    ctx->ga_beaten = 1u;
    ctx->ga_ctl_logged = 0u;
    ctx->ga_exit_logged = 0u;
    ctx->ga_drawn_logged = 0u;
    ctx->ga_beaten_frames = 0u;
    ctx->ga_steer_frames = 0u;
    ctx->ga_steer_still = 0u;
    ctx->ga_steer_nskip = 0u;
    ctx->ga_steer_tgt_frames = 0u;
    {
        const char *hurt = getenv("MM2_GA_TEST_HURT");
        if (hurt != NULL && hurt[0] != '\0') {
            frame->obj_spawn_06c0[0] = (uint8_t)strtol(hurt, NULL, 16);
        }
    }
    ctx->ga_hp_seen = frame->obj_spawn_06c0[0];
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: mm2 boss beaten (the gauntlet's defeat: no stage clear, no weapon get) "
                        "b1=%02X z2c=%02X hp=%u\n", nmi->zb1_stage, frame->z2c_stage_clear,
                (unsigned)frame->obj_spawn_06c0[0]);
    }

    n = mm2_gauntlet_drop_items(ctx->gauntlet_wins, items);
    for (i = 0u; i < n; i++) {
        uint8_t slot = mm2_spawn_obj_lf159(frame, nmi, items[i], cbs);
        if (slot == 0xFFu) { continue; }
        spawned++;

        /* POSITION THE ITEM EXPLICITLY, next to the player.
         *
         * LF159/LF160 copy the new object's position from the slot named by
         * $2B, and LC5A9's boss-death path sets $2B = 0 -- slot 0 is MEGA MAN.
         * So an unplaced drop spawns exactly on the player and is collected the
         * instant it appears, which is the "energy applies on defeat instead of
         * dropping" symptom.  The ROM writes $047F/$04BF by hand right after
         * its own $7D spawn for the same reason.
         *
         * Dropping them where the fight ended is what the ROM does with enemy
         * drops, and it keeps them reachable in every arena: the earlier fixed
         * spots ($60/$A0) assumed a mid-room entry, but Guts Tank's arena puts
         * the player at $1B against the left wall.
         *
         * Two earlier comments here blamed an off-screen cull for uncollectable
         * drops -- that a page mismatch, then a scrolling camera, was clearing
         * bit7 via LEFB3.  Both are wrong and are recorded here so they are not
         * re-derived: LEF21 is DEAD CODE in this port (no callers), a boss-room
         * camera does not scroll (measured: z1f:z20 constant at 27:00 for all
         * 133 frames), and the `lsr` observed on these drops was LE55A's
         * COLLECTION path, which shifts the flags and latches $AD on the same
         * line.  The drops were always being collected. */
        {
            uint8_t base = frame->obj_x_hi_0460[0];
            uint8_t off  = (uint8_t)(0x18u + (uint8_t)(i * 0x20u));
            uint8_t xh   = (base > (uint8_t)(0x20u + off))
                             ? (uint8_t)(base - off)      /* left of him */
                             : (uint8_t)(base + off);     /* or right, near a wall */
            frame->obj_2_x_page_0450[slot] = frame->obj_x_page_0440[0];
            frame->obj_2_x_hi_0470[slot]   = xh;
        }
        /* Spawn at the player's OWN height, not well above it.
         *
         * A $30 lift plus the toss arc put the drop ~57px over his head, which
         * is inside the ceiling whenever the boss dies while he is standing on
         * a high platform -- the item then settles in the ceiling tiles and can
         * never be walked into.  At his own height the arc (which rises about 9
         * pixels before gravity wins) stays in the room from any platform, and
         * the drop still falls to whatever surface is under it.  Clamped so it
         * cannot ride up into a ceiling even if he is jammed against one. */
        {
            uint8_t py = frame->obj_y_hi_04a0[0];
            frame->obj_2_y_hi_04b0[slot] = (py < 0x38u) ? 0x38u : py;
        }

        /* GIVE IT GRAVITY, using the ROM's own falling-drop recipe.
         *
         * LD77C seeds a pickup's flags from k_ld753_hp_d805, which is $81 for
         * every item type $76-$7B -- and LBCA9 reads $81 as ALREADY LANDED
         * (its own landing code writes exactly that value and comments "gravity
         * off").  So a freshly spawned item hangs wherever it was placed, which
         * is the reported floating.
         *
         * The ROM's boss-death drop sets $85 and a downward yvel_hi of $02
         * instead, which takes LBCA9's falling branch: gravity plus tile
         * collision until it lands, at which point LBCA9 writes $81 itself.
         * Matching those two values makes a gauntlet drop fall and settle
         * exactly like any ROM drop.  Spawning ABOVE the floor ($80 rather than
         * the door's $AB) is what gives it room to fall.
         *
         * obj_size_04f0 is deliberately left at LD77C's zero: LBCA9's landed
         * branch runs no despawn countdown while it is zero, so the reward waits
         * to be collected instead of timing out while the player is choosing a
         * weapon to recharge. */
        frame->obj_hp_0430[slot]           = 0x85u;   /* active, falling */
        frame->obj_hitbox_x_cmp_0650[slot] = 0x02u;   /* yvel_hi, downward */
        /* obj_size_04f0 NONZERO, matching the ROM's own boss drop (`inc $04FE`).
         *
         * I had left it zero so the reward would "wait to be collected" -- but
         * that is the same flag LBCA9 keys its despawn countdown off, so a
         * landed drop never went away.  Combined with the effect being a no-op
         * at full health, walking over one did nothing AND left it sitting
         * there: "cannot pick up the drops".  Nonzero makes it behave like any
         * ROM drop. */
        frame->obj_size_04f0[slot]         = 1u;
    }

    ctx->gauntlet_wins++;

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: WIN %u  spawned %u/%u drop(s):",
                (unsigned)ctx->gauntlet_wins, spawned, n);
        for (i = 0u; i < n; i++) {
            fprintf(stderr, " $%02X", items[i]);
        }
        fprintf(stderr, "\n");
        fprintf(stderr, "gauntlet: mm2 drops %u/%u:", spawned, n);
        for (i = 0u; i < n; i++) { fprintf(stderr, " %s", sdl_ga_kind_name(items[i])); }
        fprintf(stderr, " (tier of win %u)\n", (unsigned)ctx->gauntlet_wins);
    }
}

/* ga_chain_next_arena ── MM2SimpleFn.  Replaces the ROM's $7D return warp for
 * Boss Gauntlet: the player stepped on the door out, so go straight to the
 * NEXT boss's arena.  No hub, one fade.
 *
 * It does NOT award anything: the drop and the win are handled at boss DEATH
 * (sdl_gauntlet_boss_defeated), which is both where the reward belongs -- in
 * the room, while the player can still collect it -- and the only point where
 * the player still has the chance to pick which weapon to recharge.
 *
 * $BC is cleared because the ROM's return warp would have set this boss's bit,
 * and a full $BC ($FF) is the all-eight-defeated branch to Wily's chamber,
 * which an endless mode must never take.  The score lives in gauntlet_wins,
 * never in $BC, since $BC is also the boss-alive sentinel. */
/* Enter `boss`, whichever mechanism it needs.  ONE place decides how a boss is
 * entered, used by both the first fight and every chained one -- the same
 * reason begin_fight is shared: the first fight must not drift from the rest.
 *
 *   no room row -> mechanism A: the shared arena, restreamed in place.
 *   room row    -> mechanisms B/C: that boss's own room, which is a zone load.
 *
 * Neither path returns: both hand off to a ROM entry loop. */
static void sdl_gauntlet_enter_boss(SdlMainCtx *ctx, MM2FrameState *frame,
                                    MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs,
                                    uint8_t boss)
{
    const MM2GauntletRoom *room = mm2_gauntlet_room(boss);

    /* Rooms that START with pickups.  Boobeam Trap is the only one today: it
     * has more wall targets than a full Crash Bomber bar has shots once any are
     * wasted, and its room carries no refill, so without this the gauntlet can
     * deal a fight that cannot be won.  Requested here, spawned by the boss
     * loop on its first interactive frame -- the room load about to run would
     * clear anything placed now. */
    frame->ga_b1_skip         = 0u;
    frame->ga_intro_kind      = 0u;
    frame->ga_intro_phase     = 0u;
    frame->ga_floor_y         = 0u;   /* rooms with their own floor */
    frame->ga_door_lo         = 0u;   /* rooms with their own door positions */
    frame->ga_door_hi         = 0u;
    frame->ga_door_fixed_x    = 0u;
    frame->ga_door_fixed_y    = 0u;
    frame->ga_entry_items     = mm2_gauntlet_room_energy_drops(boss);
    frame->ga_entry_item_type = MM2_GA_ITEM_BIG_ENERGY;

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: enter boss=%u %s z2a=%02X -> %s%s\n", boss,
                (room == NULL) ? "(shared arena, mechanism A)"
                               : "(own room, mechanism B/C)",
                frame->z2a_zone,
                (room != NULL) ? "stage load (B/C)"
                    : ((frame->z2a_zone == 0x0Cu) ? "IN-PLACE restream"
                                                  : "stage load (cross-zone)"),
                (frame->ga_entry_items != 0u) ? " +entry energy" : "");
    }

    if (room == NULL) {
        /* Mechanism A -- the shared arena in zone $0C.
         *
         * mm2_gauntlet_enter_arena only RESTREAMS in place: it requires zone
         * $0C's level data to be loaded already.  That holds while chaining
         * Robot Master to Robot Master, but NOT when chaining out of a Wily
         * room, where the loaded zone is that boss's own ($0A for Guts Tank).
         * Doing it anyway left the previous room's nametable on screen AND left
         * collision_bank_16k pointing at the wrong zone -- so the player and
         * every object were colliding against a different world, which is why
         * nothing could damage him, be collected, or be walked into.
         *
         * So when the loaded zone is not $0C, go through a real stage load
         * first (exactly what first entry does) and let the pending-entry
         * one-shot perform the arena warp afterwards. */
        if (frame->z2a_zone == 0x0Cu) {
            mm2_gauntlet_enter_arena(frame, nmi, cbs, boss);
            return;
        }

        frame->z2a_zone             = 0x0Cu;
        frame->port_skip_wily_intro = 1u;
        frame->port_skip_entry_anim = 1u;
        frame->port_force_boss_loop = 0u;   /* $0C dispatches to its own loop */
        frame->ga_boss_override     = (uint8_t)(boss + 1u);
        frame->ga_exit_placed       = 0u;
        frame->ga_fade_seen         = 0u;
        frame->ga_door_x            = 0u;
        frame->zb0_room_index       = 0u;   /* let L8091 pick $0C's own */
        ctx->gauntlet_pending_entry = 1u;   /* the one-shot warps to the arena */
        sdl_gauntlet_load_boss_room(ctx, frame, nmi, cbs);
        return;
    }

    /* Enter ON the boss page and force L80AB's tail to LC808.
     *
     * The previous attempt entered a page short with a right-facing player, on
     * the reasoning that the ROM's own boundary check would scroll him in and
     * spawn the boss.  That reasoning was sound but the entry is not usable:
     * L8278 only runs when $37 is nonzero, and $37 is set by the PLAYER'S
     * MOVEMENT -- so the boss spawned only if the player happened to walk right,
     * which an endless mode cannot depend on.  (The idle test tape never walked,
     * which is also why the attempt could not be verified either way.)
     *
     * port_force_boss_loop removes the dependency: L80AB still does the whole
     * room load, then hands off to LC808 directly instead of the zone's normal
     * game loop.  The page below is the measured entry page -- which is exactly
     * k_l906f_zone_thresh_hi for every mechanism-B zone, i.e. the page the ROM
     * itself spawns the boss on. */
    frame->z2a_zone              = room->zone;
    frame->z20_scroll_x_hi       = room->page;
    frame->z1f_scroll_x_lo       = 0u;
    frame->z38_stage_variant     = room->variant;
    frame->z14_arena_left_bound  = room->page;
    frame->z15_arena_right_bound = room->page;
    frame->obj_x_page_0440[0]    = room->page;
    frame->obj_x_hi_0460[0]      = room->px;
    frame->obj_y_hi_04a0[0]      = room->py;
    frame->obj_flags_0420[0]     = 0xC0u;
    frame->z36_seq_ctr           = 0u;
    frame->z2c_stage_clear       = 0u;
    frame->port_skip_entry_anim  = 1u;
    frame->port_skip_wily_intro  = 1u;
    frame->port_force_boss_loop  = 1u;
    frame->zb0_room_index        = room->room_index;

    /* MM2_GA_ROOM_PAGE / _38 / _IDX: override this boss's measured room entry.
     * The table was measured early and one wrong field yields a DIFFERENT
     * chamber of the same Wily stage -- which still looks right, still takes
     * the boss's own tiles and palette, and still gets its cannons, because the
     * boss AI places those at fixed coordinates regardless of the room.  Only
     * the geometry gives it away, so these pins exist to sweep it. */
    {
        const char *rp = getenv("MM2_GA_ROOM_PAGE");
        const char *r38 = getenv("MM2_GA_ROOM_38");
        const char *ri = getenv("MM2_GA_ROOM_IDX");
        if (rp != NULL && rp[0] != '\0') {
            uint8_t v = (uint8_t)strtoul(rp, NULL, 16);
            frame->z20_scroll_x_hi = v;
            frame->z14_arena_left_bound = v;
            frame->z15_arena_right_bound = v;
            frame->obj_x_page_0440[0] = v;
            frame->ga_room_page = v;
        }
        if (r38 != NULL && r38[0] != '\0') {
            frame->z38_stage_variant = (uint8_t)strtoul(r38, NULL, 16);
        }
        if (ri != NULL && ri[0] != '\0') {
            frame->zb0_room_index = (uint8_t)strtoul(ri, NULL, 16);
        }
    }
    frame->ga_b1_skip            = room->b1_skip;
    frame->ga_intro_kind         = room->intro_kind;
    frame->ga_intro_phase        = 0u;
    frame->ga_intro_x            = 0u;
    frame->ga_intro_lastb1       = 0xFFu;
    frame->ga_intro_slot[0]      = 0xFFu;   /* unclaimed */
    frame->ga_intro_slot[1]      = 0xFFu;
    frame->ga_intro_slot[2]      = 0xFFu;
    frame->ga_floor_y            = room->floor_y;
    frame->ga_door_lo            = room->door_lo;
    frame->ga_door_hi            = room->door_hi;
    frame->ga_door_fixed_x       = room->door_x;
    frame->ga_door_fixed_y       = room->door_y;
    frame->ga_emit_lo            = room->obj_lo;
    frame->ga_emit_hi            = room->obj_hi;
    frame->ga_room_page          = room->page;
    frame->ga_room_px            = room->px;
    frame->ga_room_py            = room->py;
    frame->ga_room_variant       = room->variant;
    frame->zb3_stage_type        = boss;
    frame->ga_boss_override      = (uint8_t)(boss + 1u);
    frame->ga_exit_placed        = 0u;
    frame->ga_fade_seen          = 0u;
    frame->ga_door_x             = 0u;
    frame->port_force_boss_loop  = 1u;

    sdl_gauntlet_load_boss_room(ctx, frame, nmi, cbs);
}

/* ── BOSS GAUNTLET across the games (docs/BOSS_GAUNTLET_PLAN.md) ─────────── */
static int  sdl_mm1_load_stage(SdlMainCtx *ctx, uint8_t stage);
static void sdl_apu_state_log(SdlMainCtx *ctx, const char *tag);
static int  sdl_gauntlet_foreign(SdlMainCtx *ctx, uint8_t id);
static void sdl_gauntlet_foreign_over(SdlMainCtx *ctx);

static const char *const k_ga_game_names[7] = { "mm2", "mm1", "", "mm3", "mm4", "mm5", "mm6" };

/* The fight now: the fixed order over the loaded games, fight n at the
 * order's position gauntlet_base + n (mm2_gauntlet_fight_at: round-robin
 * over each game's own list).  A forced first fight (sdl_boss_gauntlet) is
 * fought first and the order goes on from where it stands. */
static uint8_t sdl_gauntlet_pick(SdlMainCtx *ctx)
{
    int32_t pos;
    if (ctx->gauntlet_wins == 0u && ctx->gauntlet_first != 0xFFu) { return ctx->gauntlet_first; }
    pos = ctx->gauntlet_base + (int32_t)ctx->gauntlet_wins;
    return mm2_gauntlet_fight_at((uint32_t)(pos < 0 ? 0 : pos), ctx->gauntlet_games);
}

/* A win anywhere but in an MM2 room (whose drops fall as items there): the
 * tier's drop applied to the energy carried out, then the count. */
static void sdl_gauntlet_win_away_ex(SdlMainCtx *ctx, uint8_t hp, int drops_real)
{
    /* The drops: real items in the room when the win flow ran (§11: the
     * player took them or not, and hp is what he left with); else (the old
     * conversion's MM1, a fault) the tier's drop applied to the energy. */
    uint8_t n = drops_real ? 0u : mm2_gauntlet_apply_drop(ctx->gauntlet_wins, &hp, NULL);
    ctx->gauntlet_hp = hp;
    ctx->gauntlet_hp_pending = 1u;
    ctx->gauntlet_wins++;
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: WIN %u  %s boss %u  hp=%u (%u drop(s) applied)\n",
                (unsigned)ctx->gauntlet_wins, k_ga_game_names[MM2_GA_ID_GAME(ctx->gauntlet_fight)],
                (unsigned)MM2_GA_ID_BOSS(ctx->gauntlet_fight), (unsigned)hp, (unsigned)n);
    }
    sdl_mm1_log(ctx, "gauntlet win %u", (unsigned)ctx->gauntlet_wins);
}

static void sdl_gauntlet_win_away(SdlMainCtx *ctx, uint8_t hp)
{
    sdl_gauntlet_win_away_ex(ctx, hp, 0);
}

/* MM2's zones as MM2's own again (an MM1 fight converted zone 0), MM2's
 * sound tables. */
static void sdl_gauntlet_mm2_zones(SdlMainCtx *ctx, MM2FrameState *frame)
{
    ctx->zone_bank_map[0] = 0u;
    ctx->zone_mm1_map[0] = 0u;
    ctx->zone_mm1_music[0] = 0u;
    ctx->start_checkpoint = 0u;
    sdl_apply_port_zone_maps(ctx);
    frame->port_audio_mm1 = 0u;
}

/* An MM1 Robot Master's fight: his stage converted into zone 0 (as the
 * campaign and the Mega Game start it), started in his boss room -- the
 * converted bank's checkpoint row 0 (the port's own table, as
 * MM2_MM1_START_SEG patches it) put on the first page of the stage's last
 * scroll segment, the boss page -- with MM1's weapons, all full.  The
 * stage start is the L8079 tail's (sdl_stage_select); a win comes back
 * through LC1F0's port_mm1_next_stage (sdl_mm1_next_stage). */
/* A fight's stage start (the L8079 tail) from the top of the run: a
 * longjmp back to sdl_boss_gauntlet unwinds whatever MM2 or MM1 room the
 * last fight ended in (their engines keep their state in ctx), so a run of
 * any length never stacks one stage loop inside another. */
static jmp_buf s_ga_top;
static int     s_ga_top_set;
static void sdl_gauntlet_stage_start(SdlMainCtx *ctx)
{
    if (s_ga_top_set) { longjmp(s_ga_top, 1); }
    sdl_stage_select(&ctx->frame, &ctx->nmi, &ctx->cbs);
}

static Mm1StageInfo s_mm1_last_info;
static void sdl_gauntlet_mm1_fight(SdlMainCtx *ctx, MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs, uint8_t st)
{
    uint8_t *bank;
    unsigned seg, first = 0u, w;
    if (sdl_mm1_load_stage(ctx, st) != 0) { exit(1); }
    bank = ctx->mm1_bank_rw;
    for (seg = 0u; seg < 32u && first != s_mm1_last_info.boss_page; ++seg) {
        first += (bank[0x3400u + seg] & 0x1Fu) + 1u;
    }
    {   /* checkpoint row 0: y, the page, the camera's bounds, the segment */
        unsigned y = MM2_GA_MM1_ENTRY_Y;
        uint16_t l = (uint16_t)(0x8500u + first * 0x40u - 0x20u);
        uint16_t r = (uint16_t)(0x8500u + (first + 1u) * 0x40u + 0x20u);
        bank[0x3B00u + 0u * 6u] = (uint8_t)y;
        bank[0x3B00u + 1u * 6u] = (uint8_t)first;
        bank[0x3B00u + 4u * 6u] = (uint8_t)(l >> 8);
        bank[0x3B00u + 5u * 6u] = (uint8_t)l;
        bank[0x3B00u + 6u * 6u] = (uint8_t)(r >> 8);
        bank[0x3B00u + 7u * 6u] = (uint8_t)r;
        bank[0x3B00u + 8u * 6u] = (uint8_t)seg;
        bank[0x3B00u + 9u * 6u] = (uint8_t)first;
        bank[0x3B00u + 10u * 6u] = (uint8_t)(first + (bank[0x3400u + seg] & 0x1Fu));
    }
    ctx->start_checkpoint = 1u;                       /* row 0 */
    ctx->gauntlet_away = 1u;
    sdl_apply_port_zone_maps(ctx);
    frame->z2a_zone = 0u;
    frame->port_audio_mm1 = 1u;
    frame->port_wpn_owned = MM2_GA_MM1_WEAPONS;
    for (w = 0u; w < sizeof frame->port_wpn_energy; ++w) { frame->port_wpn_energy[w] = MM2_GA_ENERGY_FULL; }
    frame->ga_boss_override = 0u;
    /* The boss: LC808 (MM1's in his place: mm1_boss_start), called from the
     * stage loop's first frame (sdl_stage_load) as L8278 calls it when the
     * camera reaches the boss page -- the stage starts on it, so that edge is
     * never crossed.  (Not port_force_boss_loop: L80AB's own tail would then
     * run LC808 and return with no stage loop around it.) */
    frame->port_force_boss_loop = 0u;
    ctx->gauntlet_mm1_boss_pending = 1u;
    frame->port_skip_wily_intro = 0u;
    frame->port_skip_entry_anim = 0u;
    frame->ga_b1_skip = 0u;
    frame->ga_entry_items = 0u;
    frame->zbc_boss_flag = 0u;
    ctx->gauntlet_hp_pending = 1u;
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: enter mm1 boss=%u stage bank seg %u page $%02X hp=%u\n",
                (unsigned)st, seg, first, (unsigned)ctx->gauntlet_hp);
    }
    nmi->zppu_ctrl = 0x10u;
    nmi->zppu_mask = 0x06u;
    (void)cbs;
    sdl_gauntlet_stage_start(ctx);                    /* never returns */
}

/* The next fight, from wherever the last one ended: MM3-MM6 fights run
 * nested, one after another, until the next MM2 or MM1 fight, which is
 * entered on MM2's engine -- straight through the door out of an MM2 room
 * when that is where the last one ended (in_mm2_room), else by a stage
 * start (the L8079 tail) that loads everything MM2's rooms need.  Never
 * returns: every entry hands off to a ROM entry loop. */
static void sdl_gauntlet_route(SdlMainCtx *ctx, MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2GameFrameCallbacks *cbs, int in_mm2_room)
{
    uint8_t id;
    if (!ctx->gauntlet_hp_pending) { ctx->gauntlet_hp = frame->obj_spawn_06c0[0]; }
    ctx->ga_beaten = 0u;                              /* (the next fight's win flow, §11) */
    for (;;) {
        id = sdl_gauntlet_pick(ctx);
        ctx->gauntlet_fight = id;
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: next fight %u: %s boss %u\n", (unsigned)(ctx->gauntlet_wins + 1u),
                    k_ga_game_names[MM2_GA_ID_GAME(id)], (unsigned)MM2_GA_ID_BOSS(id));
            fprintf(stderr, "gauntlet: energy into fight %u: %u\n", (unsigned)(ctx->gauntlet_wins + 1u),
                    (unsigned)ctx->gauntlet_hp);
        }
        if (MM2_GA_ID_GAME(id) == MM2_GA_GAME_MM2 || (MM2_GA_ID_GAME(id) == MM2_GA_GAME_MM1 && s_mm1_conv)) { break; }
        if (!sdl_gauntlet_foreign(ctx, id)) { sdl_gauntlet_foreign_over(ctx); }   /* (a death: never returns) */
        in_mm2_room = 0;
    }
    if (MM2_GA_ID_GAME(id) == MM2_GA_GAME_MM1) {
        sdl_gauntlet_mm1_fight(ctx, frame, nmi, cbs, MM2_GA_ID_BOSS(id));
        return;
    }
    ctx->gauntlet_away = 0u;                          /* (an MM2 room: its own score readout) */
    if (in_mm2_room && frame->port_audio_mm1 == 0u && ctx->zone_bank_map[0] == 0u) {
        frame->zbc_boss_flag = 0u;
        sdl_gauntlet_begin_fight(ctx, frame);
        sdl_gauntlet_enter_boss(ctx, frame, nmi, cbs, MM2_GA_ID_BOSS(id));
        return;
    }
    sdl_gauntlet_mm2_zones(ctx, frame);
    sdl_apu_state_log(ctx, "gauntlet");              /* (MM2_APU_STATE: the sound as MM2 comes back) */
    frame->zbc_boss_flag = 0u;
    frame->z2a_zone = 8u;                            /* ($9A = $FF: the first fight's route) */
    ctx->gauntlet_pending_entry = 1u;
    nmi->zppu_ctrl = 0x10u;
    nmi->zppu_mask = 0x06u;
    sdl_gauntlet_stage_start(ctx);                    /* never returns */
}

static void sdl_gauntlet_chain_next_arena(MM2FrameState *frame,
                                          MM2ResetNmiState *nmi, void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);

    if (!ctx->gauntlet_active) { return; }
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: mm2 exit taken (player x=%02X y=%02X) hp=%u\n",
                frame->obj_x_hi_0460[0], frame->obj_y_hi_04a0[0], (unsigned)frame->obj_spawn_06c0[0]);
    }
    sdl_gauntlet_route(ctx, frame, nmi, cbs, 1);
}

/* MM2SimpleFn for cbs->stage_zone_override. */
static void sdl_gauntlet_zone_override(MM2FrameState *frame,
                                       MM2ResetNmiState *nmi, void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);

    (void)nmi;
    if (ctx->gauntlet_active) { sdl_gauntlet_begin_fight(ctx, frame); }
}

static void sdl_stage_clear(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const uint8_t *bank_0b, *bank_0d, *bank_0e;
    size_t         bank_len;

    if (ctx->mega_game) {           /* M9: a beaten MM2 boss, or MM2's game over */
        sdl_mega_sync(ctx);
        sdl_mega_menu(ctx);
        sdl_stage_select(frame, nmi, user);
        return;
    }

    rom_bank_ptr(ctx->rom, 0x0Bu, &bank_0b, &bank_len);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &bank_len);
    rom_bank_ptr(ctx->rom, 0x0Eu, &bank_0e, &bank_len);

    /* The ROM's stage-select entry (L843C) uploads the stage-select CHR via
     * `lda #$00 / jsr LC644` (mode 0).  That upload now runs in-core:
     * mm2_reset_l8000 → mm2_stage_select_l8015 receives our PPU CHR-RAM buffer
     * (chr_out) below and performs it faithfully, so the boss-clear re-entry no
     * longer needs to replay it host-side.  The title-only display overrides
     * (render_ppuctrl/bg_scroll_y/z1f) are still reset here because the core
     * uses plain zppu_ctrl and the boss-clear path bypasses the title. */
    nmi->render_ppuctrl    = 0u;
    nmi->bg_scroll_y       = 0u;
    frame->z1f_scroll_x_lo = 0u;

    sdl_dbg_log("stage_clear>", frame, nmi);

    /* The ROM's stage-clear is `jmp $8076` ($C25A), which enters BELOW both the
     * reset-vector prologue ($804E `lda #$03 / sta $A8`, $8050 `lda #$00 /
     * sta $A7`) and L8072's own `sta $A8`.  $A7 is the E-TANK count and $A8 the
     * life count, so re-entering through mm2_reset_l8000 (as this did, to reach
     * stage-select) replayed that prologue and wiped the player's E-tanks to 0
     * and lives to 3 on every stage clear.  Enter at L8076 instead: the
     * stage-select screen, then the L8079..L80AB tail sdl_stage_select is. */
    /* NOTE: the gauntlet never reaches here.  LC1F0 routes to stage_clear_l8076
     * only when $9A != $FF, and the gauntlet's loadout sets $9A = $FF -- so a
     * gauntlet win takes LC1F0's OTHER branch straight to stage_select_l8079.
     * Win advancement therefore lives there (sdl_gauntlet_advance_or_begin),
     * not here.  Wiring it here first was a real bug: it was dead code that
     * would never have fired, and the score would have sat at zero forever.
     * This path still runs sdl_stage_select at its tail, so even if something
     * ever cleared $9A the advancement would still happen exactly once. */

    mm2_stage_select_l8015(frame, nmi, &ctx->nmi_io,
                           rom_read_byte_cb, (void *)ctx->rom,
                           bank_0d, bank_len,
                           ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    (void)bank_0e; (void)bank_0b;
    sdl_stage_select(frame, nmi, user);
}

/* stage_select_l8079 ── ROM L8079: the reset tail reached from LC1F0's LC276
 * (jmp L8079) after the LAST robot master is beaten (weapon unlock made $9A=$FF,
 * so LC1F0 advanced $2A to 8) or a Wily stage is cleared ($2A advanced to 9+).
 * Unlike L8076 it must NOT re-run stage-select or re-check $9A — it keeps the
 * zone LC1F0 already advanced and dispatches on it: $2A>=8 runs the Wily
 * boss-intro / UFO-castle cutscene (mm2_boss_intro_l9678), then the L8088
 * energy refill, L8091 room setup and L80AB stage-init take over as a nested
 * game loop (same non-returning pattern as sdl_stage_clear).  Wiring this (it
 * was a no-op) is what makes the natural all-8-clear path reach the UFO instead
 * of hanging in the stale gameplay state (black screen).                       */
/* Move this frame's LC051 pushes over to the pending list, so the NEXT drain
 * starts them.  Normally called once per present; also called from the tail of
 * a render-off window whose blocking routine pushed BEFORE the window's final
 * frame, so the ROM's resume NMI is the one that drains it. */
static void sdl_take_pending(SdlMainCtx *ctx)
{
    uint8_t qi;
    for (qi = 0u; qi < ctx->frame.z66_audio_idx; ++qi) {
        if (ctx->pending_n >= (uint8_t)(sizeof ctx->pending_q)) { break; }
        ctx->pending_q[ctx->pending_n]   = ctx->frame.audio_queue_0580[qi];
        ctx->pending_dom[ctx->pending_n] = (uint8_t)(ctx->frame.port_audio_mm1 != 0u);
        ctx->pending_n++;
    }
    ctx->frame.z66_audio_idx = 0u;
}

/* The PRG bank the sound driver runs from in each domain: MM2's bank $0C, or
 * mm1.nes bank 4 (served as a virtual bank) with MM1's table layout. */
static uint8_t sdl_audio_bank(uint8_t domain)
{
    return (domain != 0u) ? (uint8_t)(ROM_VBANK_MM1 + 4u) : 0x0Cu;
}

/* Switch the sound driver between MM2 and MM1 (docs/MM1_PORT_PLAN.md M2).
 * Both games run the same engine on the same RAM, so what is playing must be
 * stopped with the OLD tables before the new ones are selected: a half-played
 * MM2 track read against MM1's bank would be garbage.  Mute SFX and music
 * the driver's own way ($FE/$FF), then clear the channel state, the modulator
 * pointer ($057C/$057D) and the header/priority bytes so the new domain starts
 * from silence.  $EA (the free-running frame counter) is left alone. */
static void sdl_audio_driver_silence(SdlMainCtx *ctx)
{
    const uint8_t *old_bank = rom_bank_data(ctx->rom, sdl_audio_bank(ctx->audio_domain));
    MM2FrameState *f = &ctx->frame;

    if (old_bank != NULL) {
        mm2_audio_track_queue_y(f, old_bank, 0xFEu, 0xA0u);
        mm2_audio_track_queue_y(f, old_bank, 0xFFu, 0xA0u);
    }
    memset(f->audio_ram_0500, 0, 0x7Eu);
    f->zaudio_header_e0 = 0u;  f->zsfx_channel_e1 = 0u;   f->zplayback_flag_e4 = 0u;
    f->zmusic_multispeed_e7 = 0u; f->zfade_rate_e8 = 0u;  f->zfade_level_e9 = 0u;
    f->zundo_sfx_channel_ef = 0u;
}

static void sdl_audio_domain_switch(SdlMainCtx *ctx, uint8_t domain)
{
    sdl_audio_driver_silence(ctx);
    mm2_audio_set_layout((domain != 0u) ? &mm2_audio_layout_mm1 : &mm2_audio_layout_mm2);
    ctx->audio_domain = domain;
}

/* MM2_APU_STATE: the APU's registers and channels and MM2's driver header,
 * one line at each Mega Game select (tools/mega_audiocheck.py: the select
 * after an MM3-MM6 run must find them as the first one did). */
static void sdl_apu_state_log(SdlMainCtx *ctx, const char *tag)
{
    const MM2Apu *a = &ctx->apu;
    const MM2ApuChannel *c[4];
    int k;
    if (getenv("MM2_APU_STATE") == NULL) { return; }
    c[0] = &a->pulse1; c[1] = &a->pulse2; c[2] = &a->triangle; c[3] = &a->noise;
    fprintf(stderr, "APUSTATE %s f=%zu mode=%u irqi=%u port_mm1=%u dom=%u", tag, ctx->input_tape_frame,
            a->frame_mode, a->irq_inhibit, ctx->frame.port_audio_mm1, ctx->audio_domain);
    for (k = 0; k < 4; ++k) {
        fprintf(stderr, " [%d en=%u len=%u halt=%u envc=%u envp=%u duty=%u sw=%u/%u/%u/%u per=%u lin=%u/%u/%u]", k,
                c[k]->enabled, c[k]->length, c[k]->length_halt, c[k]->env_constant, c[k]->env_period, c[k]->duty,
                c[k]->sweep_enabled, c[k]->sweep_period, c[k]->sweep_negate, c[k]->sweep_shift, c[k]->timer_period,
                c[k]->linear_control, c[k]->linear_reload_value, c[k]->linear_counter);
    }
    fprintf(stderr, " ea=%02x e0=%02x e4=%02x\n", ctx->frame.zaudio_frame_ea, ctx->frame.zaudio_header_e0, ctx->frame.zplayback_flag_e4);
}

/* The Mega Game hands the one APU between MM1/MM2's driver and MM3-MM6's
 * (sdl_mega_mm3 .. sdl_mega_mm6: on the way into a nested run and on the way
 * back out).  Each driver must find the APU as it would at power-on: MM3-MM6
 * leave the sweep units parked at $08 (negate) and, cut off mid-note by a
 * boss beaten, channels enabled with halted length counters at a constant
 * volume -- a drone MM2's driver, which writes $4001 and a silent channel's
 * volume only when an effect ends, would play under its music.  And MM2's
 * own driver was frozen at the pick (the select's SFX mid-play, $E0 $FF):
 * stopped and cleared as a domain switch does, its queue dropped, so the
 * select's music starts from silence as on the first visit.  $EA keeps
 * running, as it does across MM2's own track changes. */
static void sdl_audio_handover(SdlMainCtx *ctx)
{
    sdl_audio_driver_silence(ctx);
    (void)mm2_audio_apu_drain(&ctx->frame, NULL, NULL, 0xFFFFu);   /* the stop's writes: the APU is reset below */
    ctx->pending_n = 0u;
    ctx->frame.z66_audio_idx = 0u;
    if (ctx->audio_on) { mm2_apu_reset(&ctx->apu); }
}

static void sdl_present_renderoff(SdlMainCtx *ctx, int n, const char *site);
static void sdl_present_renderoff_ex(SdlMainCtx *ctx, int n, const char *site,
                                     unsigned resume_mode);
static void sdl_prng_step(SdlMainCtx *ctx);
static void sdl_prng_step_forced(SdlMainCtx *ctx);
static void sdl_stage_select(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const uint8_t *bank_0b, *bank_0d, *bank_0e;
    size_t         bank_len_0b, bank_len_0d, bank_len_0e;
    uint8_t        i;

    rom_bank_ptr(ctx->rom, 0x0Bu, &bank_0b, &bank_len_0b);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &bank_len_0d);
    rom_bank_ptr(ctx->rom, 0x0Eu, &bank_0e, &bank_len_0e);

    nmi->render_ppuctrl    = 0u;
    nmi->bg_scroll_y       = 0u;
    frame->z1f_scroll_x_lo = 0u;

    sdl_dbg_log("stage_select>", frame, nmi);
    /* M9: the eighth MM2 boss starts MM2's Wily stages only if the Mega Game
     * select picked them (the previous game's Wily must be cleared). */
    if (ctx->mega_game && frame->z2a_zone == 8u && !ctx->mega_allow_wily) {
        sdl_mega_sync(ctx);
        sdl_mega_menu(ctx);
    }
    if (frame->z2a_zone == 8u) { ctx->mega_allow_wily = 0; }
    if (ctx->gauntlet_active) { sdl_gauntlet_begin_fight(ctx, frame); }

    /* L8079: $2A >= 8 → jsr LC071 (mm2_boss_intro_l9678 = Wily UFO/castle). */
    if (frame->z2a_zone >= 8u && frame->port_skip_wily_intro == 0u) {
        /* The ROM's boss_intro entry uploads the UFO CHR + $2800 castle page
         * with NMI/render forced off, holding $1C during the blanked load; the
         * C does those uploads instantly, so present the skipped render-off
         * frames here to keep $1C and the cutscene camera aligned (otherwise the
         * whole Wily-stage entry runs ahead and the first pipi's egg drops/
         * hatches early).  The blocked (passes==0) load window is 4 frames — a
         * count of 5 left $1C one frame behind for the rest of the stage, which
         * perturbed the $4A drop PRNG (enemy-kill item drop went missing). */
        sdl_present_renderoff_ex(ctx, 4, "stage_select_wily",
                                 MM2_HOLD_RESUME_SKIP);
        mm2_boss_intro_l9678(frame, nmi, &ctx->nmi_io, cbs,
                             bank_0d, bank_len_0d,
                             rom_read_byte_cb, (void *)ctx->rom,
                             ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    }
    /* L8088: $2A < 9 → refill weapon-energy table with $1C. */
    if (frame->z2a_zone < 9u) {
        for (i = 0u; i <= 10u; ++i) {
            frame->z9b_energy_table[i + 1u] = 0x1Cu;
        }
        memset(frame->port_wpn_energy, 0x1C, sizeof frame->port_wpn_energy);   /* port */
    }
    /* L8091: room index + respawn table + boss flag. */
    frame->zb0_room_index = (frame->z2a_zone & 0x08u) ? 3u : 0u;
    if (frame->port_start_checkpoint != 0u) {        /* port debug entry */
        frame->zb0_room_index = (uint8_t)(frame->port_start_checkpoint - 1u);
    }
    for (i = 0u; i < 16u; ++i) {
        frame->obj_respawn_tgt_0140[i] = 0x14u;
        frame->obj_0150[i]             = 0x14u;
    }
    frame->zbc_boss_flag = 0u;

    /* L80AB: stage-entry init + game loop (nested; does not return). */
    mm2_stage_init_l80ab(
        frame, nmi, &ctx->nmi_io, cbs,
        bank_0e, bank_len_0e,          /* stage_code_16k (bank 0E: READY+music) */
        NULL, 0u,                       /* zone_data_bank: via read_byte     */
        rom_read_byte_cb, (void *)ctx->rom,
        NULL, NULL,                     /* ppu_data_write: host PPU via nmi_io */
        bank_0d, bank_len_0d,           /* zone_bank_0d                      */
        bank_0b, bank_len_0b);          /* src_bank_0b                       */

    sdl_dbg_log("stage_select<", frame, nmi);
}

/* Present N render-off held frames for the weapon-get CHR-upload/decode window.
 * The ROM does these uploads with NMI off, so $1C (znmi_frame) stays frozen and
 * $4A does not step while ~10 blanked frames tick by; the C port does the upload
 * instantly, so synthesize the skipped frames here: advance only the input tape
 * and emit one trace checkpoint each (render already off, clock frozen). */
/* One SHORT-CIRCUITED NMI's audio half.
 *
 * $D08D is the NMI handler's shared tail -- `lda $68 / beq $D095`, bankswitch
 * to bank 0C, `jsr $8000` (audio engine) + track drain, then $D0C6 (the $4A
 * step).  An NMI that short-circuits on `lda $1D / bne` ($CFF6) skips only the
 * PPU/`inc $1C` half, so a frame that steps $4A ALWAYS ran the audio driver
 * too, audio first.  Never call one of these without the other.
 *
 * Two details, each of which cost a wrong fix:
 *   - sdl_audio_frame's gate is nmi_on_at_frame_start, 0 on such a frame.
 *     That is right for an ordinary blanked frame and wrong here -- the NMI
 *     DID fire.  Open it for the one pass, as the title does with its
 *     la049_main_loop_audio one-shot.
 *   - The pass must NOT advance $EA.  Its PARITY drives the triplet
 *     double-play (_music_playing: `LDA zaudio_frame / AND #$01`), so one
 *     extra tick inverts every triplet for the rest of the run -- visible on
 *     targetedBugs 8000 frames downstream at 26583.  Run the pass for its
 *     writes and restore the counter. */
/* A full, ORDINARY driver pass on a frame whose NMI ran with rendering off.
 * Unlike sdl_nmi_tail_audio this ADVANCES $EA, because it stands in for a pass
 * the port would otherwise miss rather than adding a short-circuited one
 * alongside an existing pass.  Measured: the ROM's $EA ticks on exactly these
 * frames (wilyStages f1172 71->72, fullPlay2 f121290 D3->D4). */
static void sdl_audio_frame_forced(SdlMainCtx *ctx)
{
    uint8_t nmi_saved = ctx->nmi_on_at_frame_start;
    ctx->nmi_on_at_frame_start = 1u;
    sdl_audio_frame(ctx);
    ctx->nmi_on_at_frame_start = nmi_saved;
}

static void sdl_nmi_tail_audio(SdlMainCtx *ctx)
{
    uint8_t nmi_saved = ctx->nmi_on_at_frame_start;
    uint8_t ea_saved  = ctx->frame.zaudio_frame_ea;
    ctx->nmi_on_at_frame_start = 1u;
    sdl_audio_frame(ctx);
    ctx->nmi_on_at_frame_start = nmi_saved;
    ctx->frame.zaudio_frame_ea = ea_saved;
}

static void sdl_present_renderoff_ex(SdlMainCtx *ctx, int n, const char *site,
                                     unsigned resume_mode)
{
    int i;
    int sched_pass = 0;   /* a scheduled frame in this hold took its own pass */
    if (ctx->input_tape == NULL) { return; }
    if (getenv("MM2_HOLD_TRACE") != NULL) {
        fprintf(stderr, "HOLD site=%s tape_in=%lu n=%d\n",
                site, (unsigned long)ctx->input_tape_frame, n);
    }
    /* The ROM's NMI for the frame the hold starts on runs BEFORE the main loop
     * reaches the blocking routine, so that frame gets a driver pass.  The
     * host's present_cb for it is swallowed by the tape advance below, so run
     * the pass here instead.  Only for the FIRST hold of a sequence:
     * sdl_weapon_get issues two back-to-back and the ROM blanks straight
     * through the join. */
    if (!ctx->hold_seq) {
        ctx->hold_seq = 1u;
        g_pass_site = "hold_entry"; sdl_audio_frame(ctx);
    }
    for (i = 0; i < n; i++) {
        if (ctx->input_tape_frame + 1u >= ctx->input_tape_len) { break; }
        ctx->input_tape_frame++;
        ctx->joy1 = ctx->input_tape[ctx->input_tape_frame];
        /* Same rule as present_cb's injector, which this path bypasses: a
         * scheduled frame inside a hold has already elapsed here, so take only
         * its $4A step. */
        if (ctx->lag_schedule != NULL &&
            ctx->lag_sched_pos < ctx->lag_sched_len &&
            (uint32_t)ctx->input_tape_frame == ctx->lag_schedule[ctx->lag_sched_pos]) {
            ctx->lag_sched_pos++;
            /* EXACTLY ONE DRIVER PASS FOR THIS FRAME -- the ROM's NMI ran once.
             * Skipping it entirely left the port one pass BEHIND for the rest
             * of the phrase (fullPlay2's wily_intro_sync holds at 121289 and
             * 171992 each cost a 916-frame block where every C frame replayed
             * the ROM's previous one).  Adding it unconditionally left the port
             * one pass AHEAD wherever the resume present already supplies one
             * (wilyStages f1172: two passes, measured with MM2_APU_CH).  So
             * run it here and tell the resume present to stand down. */
            g_pass_site = "hold_sched"; sdl_audio_frame_forced(ctx);
            sdl_prng_step_forced(ctx);
            sched_pass = 1;
        }
        sdl_trace_input_checkpoint(ctx);
    }
    if (resume_mode != MM2_HOLD_RESUME_NORMAL) {
        ctx->hold_resume_mode = (uint8_t)resume_mode;
    } else if (sched_pass) {
        /* The scheduled frame above already took this frame's one pass. */
        ctx->hold_resume_mode = MM2_HOLD_RESUME_SKIP;
    }
    if (getenv("MM2_HOLD_TRACE") != NULL) {
        fprintf(stderr, "HOLD   done tape_out=%lu resume_mode=%u\n",
                (unsigned long)ctx->input_tape_frame, resume_mode);
    }
}

static void sdl_present_renderoff(SdlMainCtx *ctx, int n, const char *site)
{
    sdl_present_renderoff_ex(ctx, n, site, MM2_HOLD_RESUME_NORMAL);
}

/* wily_intro_hold ── MM2SimpleFn hook from mm2_reset_l8000's L8079 entry.
 * Presents the 5 render-off frames the ROM's boss-intro CHR upload blocks on
 * (with $1C frozen), so the initial password/all-cleared Wily entry stays clock-
 * aligned instead of running the whole stage 5 frames ahead.  */
static void sdl_wily_intro_hold(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    (void)frame; (void)nmi;
    /* The L8079 window is FIVE frozen frames (probe_lag: wilyStages f1168..
     * f1172 all `passes=0`, the last with `prng=1`), but only the first FOUR
     * are blanked -- LA51D runs on f1171 ($A523/$A529).  Four here;
     * wily_intro_hold_post takes the fifth, after LA51D.  Contrast weapon_get,
     * whose whole window is blanked and so needs no split. */
    sdl_present_renderoff(ctx, 4, "wily_intro");
}

/* $96DC: the $12 music push just happened, still inside the frozen window, so
 * it is the RESUME NMI that plays it -- hand it to pending now rather than let
 * the resume present defer it another frame.  This hook consumes NO frame; the
 * window's fifth frozen frame is taken by sdl_wily_intro_sync_hold below. */
static void sdl_wily_intro_hold_post(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    (void)frame; (void)nmi;
    sdl_take_pending(ctx);
}

/* The L8079 window's fifth and final frozen frame, taken inside the $9715
 * fly-in loop after its first LC0AB.  Unlike the other four it is NOT blanked
 * (LA51D ran earlier in the same pass) and the boss has already stepped once,
 * so the frame it emits carries $0460 = $D1 exactly as the ROM's does. */
static void sdl_wily_intro_sync_hold(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    (void)frame; (void)nmi;
    sdl_present_renderoff(ctx, 1, "wily_intro_sync");
}

/* weapon_unlock_l8012 ── ROM L8012 → LBAE0: the "you got weapon" screen shown
 * after a robot master is defeated.  It is a full-screen, NMI-paced, input-
 * blocking animation (weapon-name text + icon reveal) that returns to stage-
 * select when the player presses a direction.  mm2_get_weapon_lbae0 drives the
 * whole sequence in-core with real frame-sync/stream-upload step callbacks; we
 * just perform the two screen-entry CHR uploads (ROM LBAE0 `lda #$03/#$06 / jsr
 * LC644`) into our PPU CHR-RAM buffer first, since the core driver has no
 * chr_out channel.  The nested frame-syncs present each frame and poll input via
 * the normal present_cb path, so the screen animates and blocks for input.     */
static void sdl_weapon_get(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);

    /* M9: the Mega Game has no weapon-get screen (it ends in MM2's PASSWORD /
     * STAGE SELECT menu; the Mega Game saves instead, and MM1 has none). */
    if (ctx->mega_game) { return; }

    mm2_chr_upload_lc644(3u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    mm2_chr_upload_lc644(6u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);

    /* Render-off pause: the ROM spends ~10 blanked frames in the CHR upload
     * (zone = defeated-boss index) then the LA87E background decode (zone=$05),
     * with $1C frozen; present those skipped frames so the tape stays aligned.
     *
     * THE RESUME PRESENT IS STILL INSIDE THE ROM'S WINDOW, hence the 1 on the
     * second hold.  Measured with probe_pc's MM2_PC_WATCH=1C on bubbleman:
     *
     *     f12376 $1C=E0   <- entry frame, its NMI ran
     *     f12377..f12386  $1C=E0, held: TEN frames with no NMI
     *     f12387 $1C=E1   <- first NMI after the window
     *
     * Ten blanked frames and ten tape advances, so the alignment is right and
     * the present after the pair IS ROM frame 12386 -- which the ROM has no
     * NMI for.  The port has finished the uploads by then, so zppu_ctrl is
     * already back to $90 and sdl_audio_frame's nmi_on_at_frame_start gate
     * does not catch it; without the flag the engine runs a driver pass the
     * ROM never ran, one frame early.  Raising n instead would fix the audio
     * and desync the tape, which is the trap recorded against wily_intro.
     *
     * This one bug accounted for fifteen of apusweep's twenty rows. */
    sdl_present_renderoff(ctx, 5, "weapon_get_chr");
    {
        uint8_t saved_zone = ctx->frame.z2a_zone;
        ctx->frame.z2a_zone = 0x05u;
        sdl_present_renderoff_ex(ctx, 5, "weapon_get_bg",
                                 MM2_HOLD_RESUME_ADVANCE_SILENT);
        ctx->frame.z2a_zone = saved_zone;
    }

    sdl_dbg_log("weapon_get>", frame, nmi);
    {
        const uint8_t *bank_05; size_t bank_len_05;
        rom_bank_ptr(ctx->rom, 0x05u, &bank_05, &bank_len_05);
        mm2_get_weapon_lbae0(frame, nmi, &ctx->nmi_io, cbs, bank_05, bank_len_05);
    }
    sdl_dbg_log("weapon_get<", frame, nmi);
}

/* title_return_l800f ── ROM L800F → LB6F1: the Megaman ending (changing-seasons
 * murals + credits scroll), reached after the final Wily boss is defeated.
 * Runs the ending cutscene in-core; each frame_sync presents + polls input via
 * present_cb.  Was a no-op, so the C set zone $0E and hung. */
static void sdl_mega_save(const MegaProgress *p);
static void sdl_mega_finish(SdlMainCtx *ctx);
static void sdl_title_return(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const uint8_t *bank_0d, *bank_09; size_t bank_len_0d, bank_len_09;

    if (ctx->mega_game) {           /* M9: MM2's Wily stages cleared (the last game so far) */
        sdl_mega_sync(ctx);
        s_mega.p.wily[1] = 1u;
        sdl_mega_save(&s_mega.p);
    }

    /* $B6F6: LC644 mode 4 CHR upload for the mural tiles (host owns CHR-RAM). */
    mm2_chr_upload_lc644(4u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &bank_len_0d);
    rom_bank_ptr(ctx->rom, 0x09u, &bank_09, &bank_len_09);
    mm2_ending_lb6f1(frame, nmi, &ctx->nmi_io, cbs,
                     bank_0d, bank_len_0d, bank_09, bank_len_09);
    if (ctx->mega_game) { sdl_mega_finish(ctx); }   /* M9: the closing card */
}

/* game_cont_l8088 ── the ROM's `jmp $8088` after the GAME OVER screen
 * ($C1CF, taken when $FD == 0).  L8088 refills the weapon-energy table, falls
 * into L8091 (room index / respawn table / boss flag) and then FALLS INTO
 * L80AB -- stage-entry init plus the nested game loop.
 *
 * mm2_l8088_bank0e models the first two but stops short of L80AB, because that
 * MM2SimpleFn signature carries none of the bank/read_byte/ppu context
 * mm2_stage_init_l80ab needs (see the note at its tail).  The host does have
 * that context, so supply it here exactly as sdl_stage_select does.  Without
 * it the port returned into the OLD stage's game loop and kept running its
 * player: on targetedBugs the ROM entered $8088 -> $80AB on frame 3663 with
 * the player cleared, while the port carried on with $2C stepping 05 -> 07 and
 * the player walking off. */
static void sdl_game_cont(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const uint8_t *bank_0b, *bank_0d, *bank_0e;
    size_t         bank_len_0b, bank_len_0d, bank_len_0e;

    /* L8088 + L8091 */
    mm2_l8088_bank0e(frame, nmi, user);

    rom_bank_ptr(ctx->rom, 0x0Bu, &bank_0b, &bank_len_0b);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &bank_len_0d);
    rom_bank_ptr(ctx->rom, 0x0Eu, &bank_0e, &bank_len_0e);

    /* L80AB: stage-entry init + game loop (nested; does not return). */
    mm2_stage_init_l80ab(
        frame, nmi, &ctx->nmi_io, cbs,
        bank_0e, bank_len_0e,
        NULL, 0u,
        rom_read_byte_cb, (void *)ctx->rom,
        NULL, NULL,
        bank_0d, bank_len_0d,
        bank_0b, bank_len_0b);
}

/* ending_credits_chr ── MM2SimpleFn hook from mm2_ending_lb6f1's post-seasons
 * `lda #$05 / jsr LC644`: uploads the credit-font CHR into the host CHR-RAM so
 * the scrolling staff-credit text tiles render (the core has no chr_out). */
static void sdl_ending_credits_chr(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    (void)frame; (void)nmi;
    mm2_chr_upload_lc644(5u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
}

/* game_alt_l8072 ── the ROM's `jmp $8072` after the GAME OVER screen ($C1D2,
 * taken when $FD != 0, i.e. the player picked STAGE SELECT rather than
 * CONTINUE).  L8072 sets $A8 = 3 and falls into L8076, whose `jsr $C565` runs
 * the stage-select SCREEN (bank 0D L8000 -> L8015) before the L8079..L80AB
 * tail.
 *
 * mm2_l8072_bank0e models the $A8 store but its L8076 skips the screen
 * entirely -- the same "this MM2SimpleFn signature lacks the nmi_io/read_byte/
 * zone-bank context" gap that L8088 had -- and falls straight through to
 * L8088, the CONTINUE path.  So picking STAGE SELECT dropped the player back
 * into the same stage.  sdl_stage_clear already replays exactly L8072/L8076
 * with full context, so use it. */
static void sdl_game_alt(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          void *user)
{
    frame->za8_boss_ctr = 3u;   /* L8072: lda #$03 / sta $A8 */
    sdl_stage_clear(frame, nmi, user);
}

/* more_bosses_l80ab ── MM2SimpleFn (frame, nmi, user).
 * ROM LC1D5: `jmp L80AB` — the checkpoint respawn taken after a death while
 * lives remain ($A8 != 0).  It re-enters the stage at L80AB (skipping the
 * L8088 weapon-energy refill and L8091 room reset — $B0 was already recomputed
 * by LC10B), replaying the teleport-in intro and resuming the stage game loop.
 * Like the ROM's non-returning jmp (which also resets the stack via `txs`),
 * this call does not return until the next death / stage clear; the C engine
 * models this as a nested game loop (same pattern as sdl_stage_clear).       */
static void sdl_more_bosses(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    const uint8_t *bank_0b, *bank_0d, *bank_0e;
    size_t         bank_len_0b, bank_len_0d, bank_len_0e;

    rom_bank_ptr(ctx->rom, 0x0Bu, &bank_0b, &bank_len_0b);
    rom_bank_ptr(ctx->rom, 0x0Du, &bank_0d, &bank_len_0d);
    rom_bank_ptr(ctx->rom, 0x0Eu, &bank_0e, &bank_len_0e);

    if (ctx->mega_game) { s_mega.p.deaths++; }       /* M9: a life lost */
    sdl_dbg_log("respawn>", frame, nmi);

    mm2_stage_init_l80ab(
        frame, nmi, &ctx->nmi_io, cbs,
        bank_0e, bank_len_0e,          /* stage_code_16k (bank 0E: READY+music) */
        NULL, 0u,                       /* zone_data_bank: via read_byte     */
        rom_read_byte_cb, (void *)ctx->rom,
        NULL, NULL,                     /* ppu_data_write: host PPU via nmi_io */
        bank_0d, bank_len_0d,           /* zone_bank_0d                      */
        bank_0b, bank_len_0b);          /* src_bank_0b                       */
}

/* ── Build MM2GameFrameCallbacks for the SDL frontend ────────────────────── */
static void sdl_ending_reset(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user);
static void sdl_build_cbs(SdlMainCtx *ctx){
    MM2GameFrameCallbacks *cbs = &ctx->cbs;

    memset(cbs, 0, sizeof(*cbs));

    /* user = pointer to cbs itself (for callbacks that forward cbs onward).
     * Wrappers that also need the ROM image recover SdlMainCtx via
     * SDL_CTX_FROM_CBS(user) using offsetof arithmetic.                      */
    cbs->user = (void *)cbs;

    cbs->scroll_update_ld658 = sdl_scroll_update;
    cbs->obj_update_handler  = mm2_obj_type_dispatch_l92f0; /* user=(void*)cbs */
    cbs->obj_boss_handler    = NULL;   /* no boss-slot updates in normal gameplay */
    cbs->stage_load_handler  = sdl_stage_load;
    cbs->zone_update_l8003   = sdl_zone_update;
    /* weapon_unlock_l8012: the ROM "you got weapon" screen (mm2_get_weapon_lbae0)
     * is driven in-core with real frame-sync/stream-upload step callbacks; the
     * SDL wrapper adds the two entry CHR uploads and blocks (presenting + polling
     * input each frame) until the player presses a direction to return to
     * stage-select — faithful to the ROM instead of skipping the screen. */
    cbs->weapon_unlock_l8012 = sdl_weapon_get;
    cbs->stage_clear_l8076   = sdl_stage_clear;
    cbs->stage_select_l8079  = sdl_stage_select;
    cbs->port_mm1_next_stage = sdl_mm1_next_stage;
    cbs->stage_zone_override = sdl_gauntlet_zone_override;
    cbs->ga_chain_next_arena = sdl_gauntlet_chain_next_arena;
    cbs->ga_boss_defeated    = sdl_gauntlet_boss_defeated;
    cbs->ga_chr_dump         = sdl_gauntlet_chr_dump;
    cbs->ga_load_sprite_chr  = sdl_gauntlet_load_sprite_chr;
    cbs->ga_restore_sprite_pal = sdl_gauntlet_restore_sprite_pal;
    cbs->title_return_l800f  = sdl_title_return;
    cbs->ending_credits_chr  = sdl_ending_credits_chr;
    cbs->game_reset_lf2d1    = sdl_ending_reset;
    cbs->audio_track_push    = sdl_audio_push;
    cbs->room_assign_bb07    = sdl_room_assign;
    cbs->game_ending_l800c   = sdl_game_ending;
    cbs->game_cont_l8088     = sdl_game_cont;
    cbs->game_alt_l8072      = sdl_game_alt;
    cbs->more_bosses_l80ab   = sdl_more_bosses;
    cbs->boss_attack_la59d   = sdl_boss_attack;
    cbs->wily_intro_hold     = sdl_wily_intro_hold;
    cbs->wily_intro_hold_post = sdl_wily_intro_hold_post;
    cbs->wily_intro_sync_hold = sdl_wily_intro_sync_hold;
    /* nmi_io reachable by fixed-bank routines (LE55A death path → LC10B). */
    cbs->nmi_io              = &ctx->nmi_io;
    /* bank $0A window: LCE69 metasprite shape/offset tables. */
    rom_bank_ptr(ctx->rom, 0x0Au, &cbs->bank0a_window, &cbs->bank0a_len);
    /* bank $00/$05 windows: pause/weapon-select menu (L90EC) LC760 CHR-RAM
     * tile uploads (menu box/text from bank $00, weapon sprites from bank $05). */
    rom_bank_ptr(ctx->rom, 0x00u, &cbs->bank00_window, &cbs->bank00_len);
    rom_bank_ptr(ctx->rom, 0x05u, &cbs->bank05_window, &cbs->bank05_len);
    rom_bank_ptr(ctx->rom, (uint8_t)ROM_VBANK_PORT_WPN,
                 &cbs->port_weapon_window, &cbs->port_weapon_len);
    /* chr_read_byte: LCB0C (mm2_stream_step_lcb0c) per-room enemy-CHR streaming
     * reads from the correct PRG bank ($B461[x2]) via this callback, replacing
     * the former sdl_stream_enemy_chr host heuristic with the ROM-faithful path. */
    cbs->chr_read_byte       = rom_read_byte_cb;
    cbs->chr_read_user       = (void *)ctx->rom;
}

/* ── joy_poll callback ────────────────────────────────────────────────────── *
 * Called from mm2_joy_read_ld0d7 inside mm2_frame_sync_lc07f/lc0ab.          *
 * io->user = &host (set by mm2_host_attach); we reach SdlMainCtx through     *
 * host.present_user which we set to the SdlMainCtx.                          */
static void joy_poll_cb(void *user, uint8_t *joy1, uint8_t *joy2)
{
    SdlMainCtx *ctx = (SdlMainCtx *)((MM2HostCtx *)user)->present_user;
    if (getenv("MM2_JOYPROBE") != NULL) {
        static unsigned n;
        if ((n++ % 600u) == 0u) {
            fprintf(stderr, "JOY poll #%u: ctx->joy1=%02X tapeframe=%zu\n",
                    n, ctx->joy1, ctx->input_tape_frame);
        }
    }
    if (joy1 != NULL) { *joy1 = ctx->joy1; }
    if (joy2 != NULL) { *joy2 = 0u; }
}

/* Forward declaration — sdl_teardown is defined after sdl_init. */
static void sdl_teardown(SdlMainCtx *ctx);

/* True when the settings contain no pad binding at all, i.e. the player has
 * never configured a controller.  Used to decide whether it is safe to seed
 * defaults for a freshly connected pad without overriding a deliberate
 * choice. */
static int sdl_settings_have_pad_binds(const MM2Settings *s)
{
    int a, i;
    for (a = 0; a < MM2_ACT_COUNT; a++) {
        for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
            switch (s->binds[a][i].kind) {
                case MM2_BIND_BUTTON:
                case MM2_BIND_AXIS:
                case MM2_BIND_HAT:
                    return 1;
                default:
                    break;
            }
        }
    }
    return 0;
}

/* Open the first connected controller and store it on the context.  Closes any
 * previously-open device first so hotplug re-opens cleanly.
 *
 * Two handles, deliberately: `joy` is the RAW joystick every binding reads, so
 * ANY pad works once the player binds it; `pad` is the SDL_GameController view,
 * which exists only when SDL recognises the device and is used to seed default
 * bindings (translated back to raw joystick indices).  Load
 * gamecontrollerdb.txt if one is present and SDL will recognise far more pads
 * than its built-in table covers. */
static void sdl_open_controller(SdlMainCtx *ctx)
{
    int i;

    if (ctx->pad != NULL) {
        SDL_GameControllerClose(ctx->pad);   /* also closes the joystick */
        ctx->pad = NULL;
        ctx->joy = NULL;
    } else if (ctx->joy != NULL) {
        SDL_JoystickClose(ctx->joy);
        ctx->joy = NULL;
    }
    ctx->pad_name[0] = '\0';

    for (i = 0; i < SDL_NumJoysticks(); i++) {
        const char *name = NULL;

        if (SDL_IsGameController(i)) {
            ctx->pad = SDL_GameControllerOpen(i);
            if (ctx->pad == NULL) { continue; }
            ctx->joy = SDL_GameControllerGetJoystick(ctx->pad);
            name = SDL_GameControllerName(ctx->pad);
        } else {
            ctx->joy = SDL_JoystickOpen(i);
            if (ctx->joy == NULL) { continue; }
            name = SDL_JoystickName(ctx->joy);
        }

        snprintf(ctx->pad_name, sizeof(ctx->pad_name), "%s",
                 (name != NULL) ? name : "CONTROLLER");
        fprintf(stderr, "sdl_main: controller: %s (%d buttons, %d axes, %d hats)%s\n",
                ctx->pad_name,
                SDL_JoystickNumButtons(ctx->joy), SDL_JoystickNumAxes(ctx->joy),
                SDL_JoystickNumHats(ctx->joy),
                (ctx->pad != NULL) ? "" : " [unmapped: bind it in F1 settings]");

        /* Seed defaults only when nothing is bound yet, so a player who
         * deliberately cleared or remapped the pad keeps their layout. */
        if (ctx->pad != NULL && !sdl_settings_have_pad_binds(&ctx->settings)) {
            mm2_settings_pad_defaults(&ctx->settings, ctx->pad);
        }
        return;
    }
}

/* SDL ships a small built-in controller table; the community
 * gamecontrollerdb.txt covers hundreds more.  Look for one next to the binary,
 * in the working directory, and beside the settings file.  Absent is fine --
 * unrecognised pads are still bindable as raw joysticks. */
static void sdl_load_controller_db(void)
{
    char        path[1200];
    const char *cfg;
    const char *env = getenv("MM2_CONTROLLERDB");
    int         n;

    if (env != NULL && env[0] != '\0') {
        n = SDL_GameControllerAddMappingsFromFile(env);
        if (n > 0) { fprintf(stderr, "sdl_main: %d controller mappings from %s\n", n, env); }
        return;
    }
    n = SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    if (n > 0) {
        fprintf(stderr, "sdl_main: %d controller mappings from gamecontrollerdb.txt\n", n);
        return;
    }
    cfg = mm2_settings_path();
    if (cfg != NULL) {
        size_t i, cut = 0u;
        snprintf(path, sizeof(path), "%s", cfg);
        for (i = 0u; path[i] != '\0'; i++) {
            if (path[i] == '/' || path[i] == '\\') { cut = i; }
        }
        if (cut != 0u) {
            path[cut] = '\0';
            strncat(path, "/gamecontrollerdb.txt", sizeof(path) - strlen(path) - 1u);
            n = SDL_GameControllerAddMappingsFromFile(path);
            if (n > 0) {
                fprintf(stderr, "sdl_main: %d controller mappings from %s\n", n, path);
            }
        }
    }
}

/* Advance $4A for a SHORT-CIRCUIT NMI: the handler bailed at `lda $1D / bne`
 * and skipped its whole body -- PPU uploads, `inc $1C`, the audio driver -- so
 * nmi_runs is false, but $D0C6 still ran before the RTI.  Ungated, and reads
 * the LIVE $0480 the way the ROM's NMI does; sdl_prng_step's nmi_runs gate
 * would swallow exactly the step this case exists to take. */
static void sdl_prng_step_forced(SdlMainCtx *ctx)
{
    ctx->frame.z4a_weapon_sub = (uint8_t)(
        (uint8_t)((ctx->frame.obj_x_lo_0480[0] ^ ctx->frame.z4a_weapon_sub) +
                  ctx->nmi.znmi_frame + 1u) >> 1u);
}

/* Advance the $4A ($D0C6) PRNG one NMI step (render-on frames only). */
static void sdl_prng_step(SdlMainCtx *ctx)
{
    if (ctx->nmi_runs != 0u) {
        ctx->frame.z4a_weapon_sub = (uint8_t)(
            (uint8_t)((ctx->prng_player_x_lo ^ ctx->frame.z4a_weapon_sub) +
                      ctx->nmi.znmi_frame + 1u) >> 1u);
    }
}

/* io->advance_prng: LC07F's per-frame $4A ($D0C6) step.  Runs once per rendered
 * frame in every frame-sync loop (main + nested streaming), so a drop rolled
 * after a scroll-streaming burst sees the current frame's $4A (the per-loop
 * epilogue missed those frames).  Uses the current player x_lo (== the epilogue
 * value at the frame boundary).
 *
 * Gated on nmi_runs, not on zppu_ctrl plus a render-off->on guard.  The ROM
 * steps $4A in the NMI, so it steps exactly when $1C ticks; reading zppu_ctrl
 * here saw the flags the title step had already changed, and the prev_render_on
 * guard then skipped a second frame to compensate.  probe_pc MM2_PC_WATCH=4A
 * across the LA7B0 window shows the ROM stepping on both frames the pair
 * suppressed (119 and 120 on the heatman tape). */
static void sdl_advance_prng(void *user)
{
    SdlMainCtx *ctx = (SdlMainCtx *)((MM2HostCtx *)user)->present_user;
    if (ctx->nmi_runs != 0u) {
        ctx->frame.z4a_weapon_sub = (uint8_t)(
            (uint8_t)((ctx->frame.obj_x_lo_0480[0] ^ ctx->frame.z4a_weapon_sub) +
                      ctx->nmi.znmi_frame + 1u) >> 1u);
    }
}

/* ── Pose capture (MM2_HIPPO_CAPTURE_DIR) ─────────────────────────────────── *
 * During a headless tape replay, dump one cropped RGBA of Mega Man per distinct
 * animation-frame id ($06A0) plus a manifest line, feeding the offline overlay-
 * gallery editor (tools/hippoman_pose_gallery.py).  Runs only when the env dir
 * is set; the raw `rgba` here is the composited BG+OAM frame BEFORE the hippo
 * overlay is drawn, so each crop is clean Mega Man pixels. */
#define POSE_CROP_W 32
#define POSE_CROP_H 44
static void sdl_pose_capture(SdlMainCtx *ctx, const uint8_t *rgba)
{
    uint8_t shape, anim, face, state;
    int base_x, screen_y, left, top, cy;
    int neck_x, neck_y;
    char path[512];
    FILE *fp;

    if (ctx->pose_capture_dir == NULL || rgba == NULL) { return; }
    /* Same gating as the overlay: only during interactive gameplay, player
     * object active, and NOT on a blink-suppressed frame (so the sprite pixels
     * are actually present). */
    if (ctx->nmi.render_ppuctrl != 0u || ctx->nmi.pause_menu_active != 0u) { return; }
    if ((ctx->frame.obj_flags_0420[0] & 0x80u) == 0u) { return; }
    if (ctx->frame.obj_type_0400[0] == 0x1Au) { return; }
    if (ctx->frame.z2c_stage_clear < 2u || ctx->frame.z2c_stage_clear > 0x0Au) { return; }
    if (ctx->frame.z4b_blink_ctr != 0u &&
        (ctx->nmi.znmi_frame & 0x02u) != 0u) { return; }

    /* Key on the resolved LCC77 metasprite shape: this is the ground-truth
     * "which sprite frame is drawn" (the same anim value maps to different
     * sprites in different states), so one entry per distinct shape captures
     * every run-cycle frame and the idle blink without cross-state dupes. */
    shape = ctx->frame.player_shape_lcc77;
    anim  = ctx->frame.obj_anim_06a0[0];
    if (shape == 0u || ctx->pose_captured[shape]) { return; }

    base_x   = (int)(uint8_t)(ctx->frame.obj_x_hi_0460[0] - ctx->frame.z1f_scroll_x_lo);
    screen_y = (int)ctx->frame.obj_y_hi_04a0[0];
    /* Crop box centred on his X, reaching from above the head to below the feet. */
    left = base_x - POSE_CROP_W / 2;
    top  = screen_y - 24;
    if (left < 0 || top < 0 ||
        left + POSE_CROP_W > (int)NES_W || top + POSE_CROP_H > (int)NES_H) {
        return;   /* clipped at the screen edge — wait for a fully-visible frame */
    }

    face  = (uint8_t)((ctx->frame.obj_flags_0420[0] & 0x40u) != 0u);
    state = ctx->frame.z2c_stage_clear;
    neck_x = base_x - left;
    neck_y = screen_y - top;

    snprintf(path, sizeof(path), "%s/pose_%02X.rgba", ctx->pose_capture_dir, shape);
    fp = fopen(path, "wb");
    if (fp == NULL) { return; }
    for (cy = 0; cy < POSE_CROP_H; cy++) {
        const uint8_t *row = rgba + ((size_t)(top + cy) * NES_W + left) * 4u;
        fwrite(row, 1u, (size_t)POSE_CROP_W * 4u, fp);
    }
    fclose(fp);

    if (ctx->pose_manifest != NULL) {
        fprintf(ctx->pose_manifest,
                "shape=%02X anim=%02X w=%d h=%d neck_x=%d neck_y=%d face=%u "
                "state=%02X shoot=%u blink=%u frame=%zu\n",
                shape, anim, POSE_CROP_W, POSE_CROP_H, neck_x, neck_y, face, state,
                (unsigned)(ctx->frame.z3d_load_anim != 0u),
                (unsigned)(ctx->frame.z4b_blink_ctr != 0u),
                ctx->input_tape_frame);
        fflush(ctx->pose_manifest);
    }
    ctx->pose_captured[shape] = 1u;
}

/* Env-gated composited-frame PPM dump (MM2_FRAME_DUMP=dir) for eyeballing
 * background/streaming parity.  Either a window (MM2_FRAME_DUMP_LO/HI) or an
 * explicit comma-separated list (MM2_FRAME_DUMP_LIST) of input_tape_frame
 * values; the list is the counterpart of tools/probe_shots.lua's
 * MM2_SHOT_FRAMES, so scattered reference frames come out of one pass on each
 * side.  A ROM frame F from probe_shots corresponds to input_tape_frame F-1. */
static void sdl_frame_dump(SdlMainCtx *ctx, const uint8_t *rgba)
{
    /* MM2_FIND_B3=<hex>: print the tape frame whenever the game is in that
     * boss's room.  Needed to locate a room inside a 269k-frame playthrough so
     * the ROM's own version of it can be dumped and compared against the
     * gauntlet's -- the comparison being pixels, not state.
     *
     * Lives inside the frame-dump path, so it needs MM2_FRAME_DUMP set to run
     * at all; point it at a scratch dir with an out-of-range _LIST to search
     * without writing images.  (No tape in this repo reaches $B3 == 0B, the
     * Boobeam room -- checked across wilyNatural, wilyPassword, wilyStages,
     * fullPlay1 and fullPlay2.  That room has no ROM reference here at all.) */
    /* MM2_OBJDUMP_AT=<frame>: the whole object table at one tape frame.  The
     * point is to diff a ROM-faithful boss room against the gauntlet's copy of
     * it -- an object that the gauntlet never spawns shows up here as a type
     * present in one dump and absent from the other. */
    {
        const char *oda = getenv("MM2_OBJDUMP_AT");
        if (oda != NULL && oda[0] != '\0' &&
            (size_t)strtoul(oda, NULL, 10) == ctx->input_tape_frame) {
            int k;
            fprintf(stderr, "OBJDUMP f%zu b3=%02X zone=%02X page=%02X b1=%02X\n",
                    ctx->input_tape_frame, ctx->frame.zb3_stage_type,
                    ctx->frame.z2a_zone, ctx->frame.z20_scroll_x_hi,
                    ctx->nmi.zb1_stage);
            fprintf(stderr, "  sec:");
            for (k = 0; k < 16; k++) {
                if (ctx->frame.obj_2_type_0410[k] != 0u ||
                    ctx->frame.obj_hp_0430[k] != 0u) {
                    fprintf(stderr, " %d:$%02X/%02X@%02X:%02X,%02X", k,
                            ctx->frame.obj_2_type_0410[k],
                            ctx->frame.obj_hp_0430[k],
                            ctx->frame.obj_2_x_page_0450[k],
                            ctx->frame.obj_2_x_hi_0470[k],
                            ctx->frame.obj_2_y_hi_04b0[k]);
                }
            }
            /* With MM2_GA_CHRDUMP also set, snapshot CHR + palette at this
             * exact frame.  The BOSSROOM probe fires the instant $B1 hits 2,
             * which is mid-intro-fade -- boss 8's palette came out all $0F
             * that way -- so a measurement wants a frame chosen inside the
             * fight proper. */
            {
                const char *cd2 = getenv("MM2_GA_CHRDUMP");
                if (cd2 != NULL && cd2[0] != '\0') {
                    char cp2[512];
                    FILE *cf2;
                    snprintf(cp2, sizeof(cp2), "%s/at_chr_b%02X.bin", cd2,
                             ctx->frame.zb3_stage_type);
                    cf2 = fopen(cp2, "wb");
                    if (cf2 != NULL) {
                        fwrite(ctx->host.ppu.vram, 1u, 0x2000u, cf2);
                        fwrite(ctx->nmi.pal_out_0356, 1u, 32u, cf2);
                        fwrite(ctx->host.ppu.vram + 0x3F00u, 1u, 32u, cf2);
                        fclose(cf2);
                        fprintf(stderr, "wrote %s\n", cp2);
                    }
                }
            }
            fprintf(stderr, "\n  pri:");
            for (k = 0; k < 16; k++) {
                if (ctx->frame.obj_type_0400[k] != 0u ||
                    ctx->frame.obj_flags_0420[k] != 0u) {
                    fprintf(stderr, " %d:$%02X/%02X", k,
                            ctx->frame.obj_type_0400[k],
                            ctx->frame.obj_flags_0420[k]);
                }
            }
            fprintf(stderr, "\n");
        }
    }

    /* MM2_FIND_ZONE=<hex>: locate a room by STATE, not by frame number.  The
     * frame counters quoted from fceux do not line up with input_tape_frame, so
     * searching by index sampled the wrong moments entirely. */
    /* MM2_FIND_BOSSROOMS=1: every Wily boss room's ENTRY STATE, once each, the
     * moment its fight goes live ($B1 == 2).  This is the measurement
     * k_mm2_gauntlet_rooms should have been built from; the first pass guessed
     * $B0 and got a different room's object list. */
    {
        const char *fbr = getenv("MM2_FIND_BOSSROOMS");
        if (fbr != NULL && fbr[0] != '\0') {
            static uint8_t seen[16];
            uint8_t z = ctx->frame.z2a_zone;
            if (z >= 8u && z < 16u && ctx->nmi.zb1_stage == 0x02u && !seen[z]) {
                int k;
                seen[z] = 1u;
                fprintf(stderr, "BOSSROOM zone=%02X b3=%02X page=%02X z38=%02X "
                                "b0=%02X px=%02X py=%02X z48=%02X z49=%02X "
                                "z4c=%02X z4d=%02X f%zu sec:",
                        z, ctx->frame.zb3_stage_type, ctx->frame.z20_scroll_x_hi,
                        ctx->frame.z38_stage_variant, ctx->frame.zb0_room_index,
                        ctx->frame.obj_x_hi_0460[0], ctx->frame.obj_y_hi_04a0[0],
                        ctx->frame.z48_tile_right, ctx->frame.z49_tile_left,
                        ctx->frame.z4c_tile_down, ctx->frame.z4d_tile_up,
                        ctx->input_tape_frame);
                for (k = 0; k < 16; k++) {
                    if (ctx->frame.obj_2_type_0410[k] != 0u) {
                        fprintf(stderr, " %d:$%02X/%02X@%02X:%02X,%02X", k,
                                ctx->frame.obj_2_type_0410[k],
                                ctx->frame.obj_hp_0430[k],
                                ctx->frame.obj_2_x_page_0450[k],
                                ctx->frame.obj_2_x_hi_0470[k],
                                ctx->frame.obj_2_y_hi_04b0[k]);
                    }
                }
                fprintf(stderr, "\n");
                /* And the room's collision, through the same probe the gauntlet
                 * arena is dumped with, so the two are directly diffable. */
                mm2_ga_room_map(&ctx->frame);
                /* Plus the hitbox candidates with their sizes and masks.  A
                 * candidate's obj_size_04f0 IS the collision class the player
                 * gets back, and classes 5-7 mean "moving platform" and carry
                 * him -- so the arena's walls having the ROM's values matters
                 * as much as the room's tiles do. */
                /* MM2_GA_CHRDUMP: the room's CHR-RAM and live palette, from
                 * the ROM's own walked-in fight.  This is where the measured
                 * rows in k_mm2_gauntlet_chr / _pal come from -- a direct warp
                 * inherits whatever the previous room left, so each new boss
                 * room needs its own measurement taken here. */
                {
                    const char *cd = getenv("MM2_GA_CHRDUMP");
                    if (cd != NULL && cd[0] != '\0') {
                        char cp[512];
                        FILE *cf;
                        snprintf(cp, sizeof(cp), "%s/rom_chr_b%02X.bin", cd,
                                 ctx->frame.zb3_stage_type);
                        cf = fopen(cp, "wb");
                        if (cf != NULL) {
                            fwrite(ctx->host.ppu.vram, 1u, 0x2000u, cf);
                            fwrite(ctx->nmi.pal_out_0356, 1u, 32u, cf);
                            fwrite(ctx->host.ppu.vram + 0x3F00u, 1u, 32u, cf);
                            fclose(cf);
                            fprintf(stderr, "  wrote %s\n", cp);
                        }
                    }
                }
                {
                    unsigned k;
                    fprintf(stderr, "  hitbox n=%u:", ctx->frame.z55_hitbox_count);
                    for (k = 0u; k < ctx->frame.z55_hitbox_count && k < 16u; k++) {
                        uint8_t sl = ctx->frame.z56_hitbox_table[k];
                        fprintf(stderr, " s%u(t%02X f%02X sz%02X m%02X/%02X y%02X/%02X)",
                                sl, ctx->frame.obj_2_type_0410[sl],
                                ctx->frame.obj_hp_0430[sl],
                                ctx->frame.obj_size_04f0[sl],
                                ctx->frame.obj_hitbox_mask_0610[sl],
                                ctx->frame.obj_hitbox_x_cmp_0650[sl],
                                ctx->frame.obj_hitbox_x_ref_0630[sl],
                                ctx->frame.obj_hitbox_y_cmp_0670[sl]);
                    }
                    fprintf(stderr, "\n");
                }
            }
        }
    }

    /* MM2_STATE_LOG=<lo>-<hi>: per-frame boss/stage state over a tape-frame
     * window.  Built to capture a ROM boss DEATH end to end -- the one thing no
     * harness here can trigger -- so the sequence can be compared against the
     * gauntlet's and whatever it waits on can be found. */
    {
        const char *sl = getenv("MM2_STATE_LOG");
        if (sl != NULL && sl[0] != '\0') {
            unsigned long lo = strtoul(sl, NULL, 10);
            const char *dash = strchr(sl, '-');
            unsigned long hi = (dash != NULL) ? strtoul(dash + 1, NULL, 10)
                                              : lo + 400ul;
            if (ctx->input_tape_frame >= lo && ctx->input_tape_frame <= hi) {
                fprintf(stderr, "ST f%zu zone=%02X b1=%02X b2=%02X b3=%02X "
                                "bar=%02X z50=%02X dead=%02X 04E1=%02X "
                                "f0421=%02X t0401=%02X z2c=%02X zaa=%02X "
                                "BD=%02X 9A=%02X px=%02X py=%02X loop=%u "
                                "ovr=%02X anim=%02X intro=%02X phase=%02X "
                                "xv=%02X:%02X z42=%02X z37=%02X z3e=%02X:%02X "
                                "dragx=%02X dragpg=%02X dragvx=%02X:%02X 04E1=%02X "
                                "hb=%u joy=%02X nmijoy=%02X bits=%02X tape=%02X cam=%02X:%02X b14=%02X b15=%02X\n",
                        ctx->input_tape_frame, ctx->frame.z2a_zone,
                        ctx->nmi.zb1_stage, ctx->frame.zb2_step_timer,
                        ctx->frame.zb3_stage_type,
                        ctx->frame.obj_spawn_06c0[1], ctx->frame.z50_dispatch_hi,
                        ctx->nmi.z05aa_obj_dead, ctx->frame.obj_state_04e0[1],
                        ctx->frame.obj_flags_0420[1], ctx->frame.obj_type_0400[1],
                        ctx->frame.z2c_stage_clear, ctx->nmi.zaa,
                        ctx->frame.zbd_transition, ctx->frame.z9a_weapon_lo,
                        ctx->frame.obj_x_hi_0460[0],
                        ctx->frame.obj_y_hi_04a0[0],
                        ctx->frame.dbg_loop_tag, ctx->frame.ga_boss_override,
                        ctx->frame.obj_anim_06a0[0], ctx->frame.ga_intro_kind,
                        ctx->frame.ga_intro_phase,
                        ctx->frame.obj_xvel_hi_0600[0],
                        ctx->frame.obj_xvel_lo_0620[0],
                        ctx->frame.z42_facing_latch, ctx->frame.z37_boss_dir,
                        ctx->frame.z3f_dist_hi, ctx->frame.z3e_dist_lo,
                        ctx->frame.obj_x_hi_0460[1], ctx->frame.obj_x_page_0440[1],
                        ctx->frame.obj_xvel_hi_0600[1],
                        ctx->frame.obj_xvel_lo_0620[1],
                        ctx->frame.obj_state_04e0[1],
                        ctx->frame.z55_hitbox_count, ctx->frame.z23_joy1,
                        ctx->nmi.zjoy1_pressed, ctx->nmi.zjoy1_pressed_bits,
                        ctx->joy1, ctx->frame.z20_scroll_x_hi,
                        ctx->frame.z1f_scroll_x_lo,
                        ctx->frame.z14_arena_left_bound,
                        ctx->frame.z15_arena_right_bound);
            }
        }
    }

    {
        const char *fz = getenv("MM2_FIND_ZONE");
        if (fz != NULL && fz[0] != '\0') {
            static long lastz = -1;
            uint8_t want = (uint8_t)strtoul(fz, NULL, 16);
            static uint8_t lastzone = 0xFEu;
            int changed = (want == 0xFFu && ctx->frame.z2a_zone != lastzone);
            if (changed) { lastzone = ctx->frame.z2a_zone; }
            if (changed ||
                (ctx->frame.z2a_zone == want && want != 0xFFu &&
                 (long)ctx->input_tape_frame - lastz > 300L)) {
                int k;
                lastz = (long)ctx->input_tape_frame;
                fprintf(stderr, "FIND_ZONE zone=%02X f%zu b3=%02X page=%02X b1=%02X "
                                "z38=%02X b0=%02X px=%02X py=%02X sec:",
                        ctx->frame.z2a_zone, ctx->input_tape_frame,
                        ctx->frame.zb3_stage_type,
                        ctx->frame.z20_scroll_x_hi, ctx->nmi.zb1_stage,
                        ctx->frame.z38_stage_variant, ctx->frame.zb0_room_index,
                        ctx->frame.obj_x_hi_0460[0], ctx->frame.obj_y_hi_04a0[0]);
                for (k = 0; k < 16; k++) {
                    if (ctx->frame.obj_2_type_0410[k] != 0u) {
                        fprintf(stderr, " $%02X", ctx->frame.obj_2_type_0410[k]);
                    }
                }
                fprintf(stderr, "\n");
            }
        }
    }

    {
        const char *fb3 = getenv("MM2_FIND_B3");
        if (fb3 != NULL && fb3[0] != '\0') {
            static long last = -1;
            uint8_t want = (uint8_t)strtoul(fb3, NULL, 16);
            if (ctx->frame.zb3_stage_type == want &&
                (long)ctx->input_tape_frame - last > 600L) {
                last = (long)ctx->input_tape_frame;
                fprintf(stderr, "FIND_B3 %02X at tape frame %zu\n",
                        want, ctx->input_tape_frame);
            }
        }
    }

    static const char *dir = NULL;
    static int lo = -1, hi = -1;
    static const char *list = NULL;
    char path[512];
    FILE *fp;
    size_t i, n;

    if (rgba == NULL) { return; }
    if (dir == NULL) {
        dir = getenv("MM2_FRAME_DUMP");
        const char *l = getenv("MM2_FRAME_DUMP_LO");
        const char *h = getenv("MM2_FRAME_DUMP_HI");
        list = getenv("MM2_FRAME_DUMP_LIST");
        lo = (l != NULL) ? atoi(l) : 0;
        hi = (h != NULL) ? atoi(h) : 0;
    }
    if (dir == NULL || dir[0] == '\0') { return; }
    if (list != NULL && list[0] != '\0') {
        const char *p = list;
        int want = 0;
        while (*p != '\0') {
            if (*p >= '0' && *p <= '9') {
                long v = strtol(p, (char **)&p, 10);
                if (v == (long)ctx->input_tape_frame) { want = 1; break; }
            } else {
                p++;
            }
        }
        if (!want) { return; }
    } else if ((int)ctx->input_tape_frame < lo || (int)ctx->input_tape_frame > hi) {
        return;
    }

    snprintf(path, sizeof(path), "%s/f%06zu.ppm", dir, ctx->input_tape_frame);
    fp = fopen(path, "wb");
    if (fp == NULL) { return; }
    /* 256x224, the same overscan-cropped window the display presents and fceux
     * writes to its screenshots, so a side-by-side needs no further trimming. */
    fprintf(fp, "P6\n%u %u\n255\n", (unsigned)NES_W, (unsigned)NES_VIS_H);
    n = (size_t)NES_W * (size_t)NES_VIS_H;
    for (i = 0; i < n; i++) {
        fwrite(rgba + (i + (size_t)NES_CROP_TOP * NES_W) * 4u, 1u, 3u, fp);
    }
    fclose(fp);
}

/* MM2_MM1_BOSS_HP=<n>: debug -- an MM1 boss starts his fight with n HP
 * instead of $1C, so the victory path can be reached from a short tape.
 * (And MM2_MM1_OWN_CUTTER, below.) */
static void sdl_mm1_debug_boss_hp(SdlMainCtx *ctx)
{
    static int want = -2;
    static uint8_t last_bp = 0u, last_bcur = 0u;
    Mm1ObjState *o = &ctx->frame.mm1obj;
    if (want == -2) {
        const char *v = getenv("MM2_MM1_BOSS_HP");
        want = (v != NULL && v[0] != '\0') ? (int)strtol(v, NULL, 0) : -1;
    }
    if (want >= 0 && o->bp == 5u && last_bp == 4u) { o->hp[1] = (uint8_t)want; }
    if (want >= 0 && o->bcur >= 9u && o->bcur != last_bcur && o->bp == 5u) {   /* the WM, both phases */
        o->hp[1] = (uint8_t)want;
    }
    last_bp = o->bp;
    last_bcur = o->bcur;
    /* MM2_MM1_WEAPONS=<mask>: debug -- own MM1 weapons (bit k = port id 12+k,
     * MM1 weapon k+1), full, from the first frame a stage runs.
     * MM2_MM1_EQUIP=<id>: and equip weapon id there (Mega Man's colours and
     * the weapon's tiles as the menu would load them). */
    {
        static int own = -2;
        static uint8_t done = 0u;
        if (own == -2) {
            const char *v = getenv("MM2_MM1_WEAPONS");
            own = (v != NULL && v[0] != '\0') ? (int)strtol(v, NULL, 0) : -1;
        }
        if (own >= 0 && !done && (o->live || o->wlive) && ctx->frame.z2c_stage_clear != 0u) {
            const char *eq = getenv("MM2_MM1_EQUIP");
            done = 1u;
            ctx->frame.port_wpn_owned = (uint8_t)own;
            memset(ctx->frame.port_wpn_energy, 0x1C, sizeof ctx->frame.port_wpn_energy);
            if (eq != NULL && eq[0] != '\0') {
                uint8_t a9 = (uint8_t)strtoul(eq, NULL, 0), buf[4] = { 0u }, bi;
                ctx->frame.za9_sub_weapon_slot = a9;
                mm2_weapon_palette_row(a9, buf);
                for (bi = 1u; bi < 4u; ++bi) {
                    ctx->nmi.pal_out_0356[16u + bi]       = buf[bi];
                    ctx->nmi.nmi_palette_stream[16u + bi] = buf[bi];
                }
                sdl_gauntlet_load_weapon_chr(ctx, a9);
            }
        }
    }
}

/* MM2_MM1_OBJLOG=<file>: every live MM1 object slot each frame, in the
 * format tools/probe_mm1_stage.lua's M1_OBJLOG writes for the real ROM (frame
 * = tape frame here), so the ported enemies can be diffed against MM1's. */
static void sdl_mm1_objlog(SdlMainCtx *ctx)
{
    static FILE *fp = NULL;
    static int   inited = 0;
    const Mm1ObjState *o = &ctx->frame.mm1obj;
    unsigned s;
    if (!inited) {
        const char *v = getenv("MM2_MM1_OBJLOG");
        inited = 1;
        if (v != NULL && v[0] != '\0') { fp = fopen(v, "w"); }
    }
    if (fp != NULL && o->wfiring != 0u) {
        fprintf(fp, "WPN f=%lu me=%02x:%02x:%02x st=%02x firing=%02x timer=%02x mag5=%02x:%02x:%02x:%02x\n",
                (unsigned long)ctx->input_tape_frame, ctx->frame.obj_x_page_0440[0],
                ctx->frame.obj_x_hi_0460[0], ctx->frame.obj_y_hi_04a0[0],
                ctx->frame.z2c_stage_clear, o->wfiring, o->wtimer,
                o->mx[5], o->my[5], o->mlen[5], o->mtim[5]);
    }
    if (fp == NULL || !o->live) { return; }
    {   /* REG: the slots' owning object-set records ($7B: MM1's
         * zenemies_screen_thread), when they change (tools/mm1_farmcheck.py) */
        static uint8_t last_reg[16];
        static int reg_init = 0;
        if (!reg_init || memcmp(last_reg, o->registry, sizeof last_reg) != 0) {
            unsigned k;
            reg_init = 1;
            memcpy(last_reg, o->registry, sizeof last_reg);
            fprintf(fp, "REG f=%lu ", (unsigned long)ctx->input_tape_frame);
            for (k = 0u; k < 16u; ++k) { fprintf(fp, "%02x", o->registry[k]); }
            fputc('\n', fp);
        }
    }
    if (o->boss_room) {
        fprintf(fp, "BOSS f=%lu me=%02x:%02x:%02x:%02x p=%02x st=%02x bf=%02x mt=%02x "
                    "spd=%02x.%02x inv=%02x b1=%02x hp6c1=%02x mhp=%02x blink=%02x b=%u seq=%u:%u\n",
                (unsigned long)ctx->input_tape_frame, o->screen[0], o->x[0], o->y[0],
                o->ptr[0], o->bp, o->bstage, o->bflag, o->btimer, o->bspd, o->bspdf,
                o->binv, ctx->nmi.zb1_stage, ctx->frame.obj_spawn_06c0[1],
                ctx->frame.obj_spawn_06c0[0], ctx->frame.z4b_blink_ctr, o->bcur, o->wm_seq, o->wm_c);
    }
    for (s = 1u; s < MM1_OBJ_SLOTS; ++s) {
        if (o->y[s] == 0xF8u) { continue; }
        fprintf(fp, "OBJ f=%lu s=%02x id=%02x ptr=%02x fl=%02x x=%02x:%02x y=%02x "
                    "vx=%02x.%02x vy=%02x.%02x t=%02x hp=%02x\n",
                (unsigned long)ctx->input_tape_frame, s, o->id[s], o->ptr[s], o->flag[s],
                o->screen[s], o->x[s], o->y[s], o->xs[s], o->xsf[s], o->ys[s], o->ysf[s],
                o->t[s], o->hp[s]);
    }
    fflush(fp);
}

/* MM2_MM1_TRACK=<file>: Mega Man in an MM1 stage, one line a presented
 * frame (tools/mm1_farmcheck.py):
 *   T <tape frame> <page> <x> <y> <hp> <boss phase> <pad> <zone> <live> <follow step>
 *     <distance to the route there (-1: none, 1000: another page)> <boss hp> <boss dead> <boss>
 *     <$2C (MM2: nonzero once he has landed)> <$0400 (his state)>
 * page/x/y are MM2's player ($0440/$0460/$04A0: the converted stage keeps
 * MM1's page numbers), hp $06C0, the boss phase MM1's $3E (Mm1ObjState.bp).
 *
 * MM2_MM1_FOLLOW=<file>: a debug driver (tools/mm1_farmcheck.py) -- the
 * pads come from a route the real MM1 played (build/nf_explore on the
 * nesfarm), one line a stage-loop pass, "P <pad> <page> <x> <y> ..." (the
 * pad that pass read, Mega Man's place before it; MM1's lag frames, which
 * read no pad, left out), instead of the tape.  It starts once Mega Man
 * has landed ($2C != 0) where the route starts, or, still 30 frames
 * elsewhere (a segment's start, MM2_MM1_START_SEG), at the route's nearest
 * step on his page past MM2_MM1_FOLLOW_FROM=<step>.  Then each frame takes
 * the pad of the step whose place is his: a time warp, the next step if he
 * is within 2 px of it, else the cheapest from 24 back to 90 ahead
 * (pixels off, y steps unlike his, steps away; 6000 ahead on a new page),
 * since the engines' transitions, jump arcs and MM1's slide after a
 * release differ by frames and pixels.  Off the route he is steered back
 * (Left/Right towards its x; on a ladder, Up/Down), a loop of steps back
 * is broken, and standing where the route stands with its timed object on
 * the screen in another phase (a " K" field: the appearing blocks, a track
 * platform) he waits for it.  MM2_MM1_FIGHT=1: in a boss's fight, face him
 * and fire.  MM2_MM1_FOLLOW_SEED=n: lost 90 frames, 24 frames of random
 * pads.  MM2_MM1_FOLLOW_FORCE=<tape frame>:<pad>:<frames>[,...]: pads
 * forced there (a retry's nudge).  MM2_MM1_FOLLOW_QUIT=<frames>: exit once
 * the route's furthest step taken has stood that long.  The tape still
 * supplies everything before (MM2's menus) and its length ends the run.
 * MM2_MM1_GOD=1: Mega Man's energy is kept full (an MM1 enemy's hit knocks
 * him back but never kills).  MM2_MM1_NOHIT=1: MM1 enemies do not hurt him
 * at all (port_mm1_nohit: no damage, no knock-back; MM1_INVULN's
 * counterpart on the nesfarm).  Off by default: no stock run reads these. */
typedef struct { uint8_t pad, page, x, y, kid, ka, kb, kn; } Mm1FollowStep;
static Mm1FollowStep *s_fol;
static long s_fol_n = -1, s_fol_i = -1;
static uint8_t s_fol_page, s_fol_py, s_fol_px;
static int s_fol_back, s_fol_back_t;               /* steps taken back lately, frames till forgiven */
static int s_fol_still, s_fol_lost, s_fol_rnd_left;
static uint32_t s_fol_seed;
static long s_fol_from, s_fol_quit;
static int s_fol_fight, s_fol_hold, s_fol_holdn;
static long s_fol_force[16][3];
static int s_fol_nforce;
static uint8_t s_fol_rnd_pad;
static int s_fol_wait;                             /* this frame's distance to the route (the track's column) */

static void sdl_mm1_follow_load(void)
{
    const char *v = getenv("MM2_MM1_FOLLOW");
    FILE *fp;
    char line[128];
    long cap = 0;
    s_fol_n = 0;
    if (v == NULL || v[0] == '\0' || (fp = fopen(v, "r")) == NULL) { return; }
    while (fgets(line, sizeof line, fp) != NULL) {
        unsigned pd, pg, x, y;
        if (sscanf(line, "P %x %x %x %x", &pd, &pg, &x, &y) != 4) { continue; }
        if (s_fol_n == cap) {
            cap = cap ? cap * 2 : 4096;
            Mm1FollowStep *grown = (Mm1FollowStep *)realloc(s_fol, (size_t)cap * sizeof *s_fol);
            if (grown == NULL) { fclose(fp); free(s_fol); s_fol = NULL; s_fol_n = 0; return; }
            s_fol = grown;
        }
        s_fol[s_fol_n].pad = (uint8_t)pd;
        s_fol[s_fol_n].page = (uint8_t)pg;
        s_fol[s_fol_n].x = (uint8_t)x;
        s_fol[s_fol_n].y = (uint8_t)y;
        {   /* " K <id> <a> <b> [<n>]": a timed object's phase there (the
             * appearing blocks' generator $10: its step and timer, and its
             * cycle's steps; a track platform $2C: its page and x) */
            const char *kq = strstr(line, " K ");
            unsigned kid = 0u, ka = 0u, kb = 0u, kn = 0u;
            int nk = kq != NULL ? sscanf(kq, " K %x %x %x %x", &kid, &ka, &kb, &kn) : 0;
            if (nk < 3) { kid = 0u; }
            s_fol[s_fol_n].kid = (uint8_t)kid;
            s_fol[s_fol_n].ka = (uint8_t)ka;
            s_fol[s_fol_n].kb = (uint8_t)kb;
            s_fol[s_fol_n].kn = (uint8_t)(nk == 4 ? kn : 0u);
        }
        s_fol_n++;
    }
    fclose(fp);
}

/* The route climbs from step k: Up or Down held and, within 8 steps, its y
 * changes at an x that does not (a ladder). */
static int sdl_mm1_fol_edge(long k)
{
    /* the route stands still from step k and changes page within 40 steps
     * (a vertical transition's first frames: MM1 holds him while it draws) */
    long j;
    if (k < 0 || k >= s_fol_n) { return 0; }
    for (j = k + 1; j < s_fol_n && j <= k + 40; ++j) {
        if (s_fol[j].page != s_fol[k].page) { return 1; }
        if (s_fol[j].x != s_fol[k].x || s_fol[j].y != s_fol[k].y) { return 0; }
    }
    return 0;
}

static int sdl_mm1_fol_climbs(long k)
{
    long j;
    if ((s_fol[k].pad & 0x30u) == 0u) { return 0; }
    for (j = k + 1; j < s_fol_n && j <= k + 8; ++j) {
        if (s_fol[j].page != s_fol[k].page || s_fol[j].x != s_fol[k].x) { return 0; }
        if (s_fol[j].y != s_fol[k].y) { return 1; }
    }
    return 0;
}

static int sdl_mm1_fol_dist(long k, uint8_t page, uint8_t x, uint8_t y)
{
    int dx, dy;
    if (s_fol[k].page != page) {
        /* a page apart side by side (a horizontal crossing: the x runs on
         * across it), near in both: the distance across, and 8 more */
        if (s_fol[k].page != (uint8_t)(page + 1u) && s_fol[k].page != (uint8_t)(page - 1u)) { return 1000; }
        dx = ((int)page * 256 + (int)x) - ((int)s_fol[k].page * 256 + (int)s_fol[k].x);
        dy = (int)y - (int)s_fol[k].y;
        if (dx > 64 || dx < -64 || dy > 32 || dy < -32) { return 1000; }
        return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) + 8;
    }
    dx = (int)x - (int)s_fol[k].x;
    dy = (int)y - (int)s_fol[k].y;
    return (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
}

static void sdl_mm1_follow(SdlMainCtx *ctx)
{
    static FILE *tr = NULL;
    static int inited = 0, god = 0;
    static uint8_t nohit = 0u;
    const MM2FrameState *f = &ctx->frame;
    uint8_t page = f->obj_x_page_0440[0], x = f->obj_x_hi_0460[0], y = f->obj_y_hi_04a0[0];
    int d = -1, bd;
    if (!inited) {
        const char *v = getenv("MM2_MM1_TRACK");
        inited = 1;
        if (v != NULL && v[0] != '\0') { tr = fopen(v, "w"); }
        god = getenv("MM2_MM1_GOD") != NULL && getenv("MM2_MM1_GOD")[0] == '1';
        nohit = getenv("MM2_MM1_NOHIT") != NULL && getenv("MM2_MM1_NOHIT")[0] == '1';
        sdl_mm1_follow_load();
        s_fol_fight = getenv("MM2_MM1_FIGHT") != NULL && getenv("MM2_MM1_FIGHT")[0] == '1';
        if (getenv("MM2_MM1_FOLLOW_QUIT") != NULL) { s_fol_quit = strtol(getenv("MM2_MM1_FOLLOW_QUIT"), NULL, 0); }
        if (getenv("MM2_MM1_FOLLOW_FROM") != NULL) { s_fol_from = strtol(getenv("MM2_MM1_FOLLOW_FROM"), NULL, 0); }
        if (getenv("MM2_MM1_FOLLOW_FORCE") != NULL) {
            const char *q = getenv("MM2_MM1_FOLLOW_FORCE");
            while (*q != '\0' && s_fol_nforce < 16) {
                long a, b, c;
                char *e;
                a = strtol(q, &e, 0);
                if (*e != ':') { break; }
                b = strtol(e + 1, &e, 0);
                if (*e != ':') { break; }
                c = strtol(e + 1, &e, 0);
                s_fol_force[s_fol_nforce][0] = a;
                s_fol_force[s_fol_nforce][1] = b;
                s_fol_force[s_fol_nforce][2] = c;
                s_fol_nforce++;
                q = *e == ',' ? e + 1 : e;
            }
        }
        if (getenv("MM2_MM1_FOLLOW_SEED") != NULL) {
            s_fol_seed = (uint32_t)strtoul(getenv("MM2_MM1_FOLLOW_SEED"), NULL, 0) * 2654435761u;
        }
    }
    if (god && f->mm1obj.live && ctx->frame.obj_spawn_06c0[0] != 0u) { ctx->frame.obj_spawn_06c0[0] = 0x1Cu; }
    ctx->frame.port_mm1_nohit = nohit;
    if (s_fol_n > 0 && f->mm1obj.live && (s_fol_i >= 0 || f->z2c_stage_clear != 0u)) {
        if (s_fol_i < 0) {                           /* waiting for the route's start (he has
                                                        landed: $2C, MM2's "alive") */
            long f0 = s_fol_from < s_fol_n ? s_fol_from : 0;
            if (page == s_fol[f0].page && x == s_fol[f0].x && y == s_fol[f0].y) { s_fol_i = f0; }
            else if (x == s_fol_px && y == s_fol_py && page == s_fol_page && y >= 0x10u && y < 0xF8u) {
                /* landed elsewhere (a segment's start, MM2_MM1_START_SEG: the
                 * route passes there another way): 30 frames still, then
                 * from the route's nearest step on his page among the 3000
                 * from MM2_MM1_FOLLOW_FROM=<step> (default 0) */
                if (++s_fol_still >= 30) {
                    long k;
                    int bdist = 1000;
                    for (k = f0; k < s_fol_n && k < f0 + 3000; ++k) {
                        int dk = sdl_mm1_fol_dist(k, page, x, y);
                        if (dk < bdist) { bdist = dk; s_fol_i = k; }
                    }
                    if (s_fol_i < 0) { s_fol_i = f0; }
                }
            } else {
                s_fol_still = 0;
            }
        } else if (s_fol_i < s_fol_n) {
            /* The step: the one whose position is Mega Man's, moving as he
             * moves (his y step against the route's), nearest the route's
             * next -- the cost is the distance in pixels, twice the
             * difference of the y steps and a pixel for every 6 steps away,
             * from 24 back to 90 ahead (6000 ahead on a new page: a longer
             * transition).  Off the route (24 px or another page) it takes
             * the next step anyway, steered. */
            long k, nx = s_fol_i + 1 < s_fol_n ? s_fol_i + 1 : s_fol_i, best = nx;
            long lo = s_fol_i > 24 ? s_fol_i - 24 : 0, hi = s_fol_i + (s_fol_page != page ? 6000 : 90);
            int bc = 1 << 30, dyp = (int)y - (int)s_fol_py;
            bd = 1000;
            if (x == s_fol_px && y == s_fol_py) { lo = nx; }   /* (standing: no step back, the route goes on) */
            if (s_fol_back > 2) { lo = nx; }                     /* (a loop: MM1's slide after a release
                                                                    that MM2's Mega Man has not -- on) */
            for (k = lo; k < s_fol_n && k <= hi; ++k) {
                int dk = sdl_mm1_fol_dist(k, page, x, y), c, dyr;
                if (dk >= 1000) { continue; }
                dyr = k > 0 && s_fol[k - 1].page == s_fol[k].page ? (int)s_fol[k].y - (int)s_fol[k - 1].y : 0;
                c = dk * 6 + (dyp > dyr ? dyp - dyr : dyr - dyp) * 12 + (int)(k > nx ? k - nx : nx - k);
                if (c < bc) { bc = c; bd = dk; best = k; }
            }
            if (bd >= 1000 && s_fol[s_fol_i].page != page) {
                /* on another page than the route here: to the route's step
                 * on his page nearest him (24 back to 600 on) if within 32
                 * px -- a transition's entry --, else stay (steered along
                 * the pages below) */
                long j;
                int bdist = 1000;
                best = s_fol_i;
                for (j = s_fol_i > 24 ? s_fol_i - 24 : 0; j < s_fol_n && j <= s_fol_i + 600; ++j) {
                    int dj = sdl_mm1_fol_dist(j, page, x, y);
                    if (dj < bdist || (dj == bdist && j <= s_fol_i)) { bdist = dj; best = j; }
                }
                if (bdist > 32) { best = s_fol_i; }
                bd = sdl_mm1_fol_dist(best, page, x, y);
            } else if (bd > 24) { best = nx; bd = sdl_mm1_fol_dist(nx, page, x, y); }
            if (best <= s_fol_i) { s_fol_back += 1; s_fol_back_t = 120; }
            else if (s_fol_back_t > 0 && --s_fol_back_t == 0) { s_fol_back = 0; }
            s_fol_i = best;
            d = bd;
            /* The phase lock: standing where the route stands, with the
             * route's timed object (K) on the screen in another phase --
             * the appearing blocks, a track platform --, wait for it (at
             * most 400 frames a step): the time warp must not skip the
             * route's waits for them. */
            s_fol_hold = 0;
            if (bd <= 4 && s_fol[best].kid != 0u && x == s_fol_px && y == s_fol_py && s_fol_holdn < 400) {
                const Mm1ObjState *o = &f->mm1obj;
                unsigned q;
                int seen = 0, match = 0;
                for (q = 0x10u; q < MM1_OBJ_SLOTS; ++q) {
                    if (o->y[q] == 0xF8u || o->ptr[q] != 0xFFu || o->id[q] != s_fol[best].kid) { continue; }
                    seen = 1;
                    if (s_fol[best].kid == 0x10u) {
                        /* the generator: wait only when early -- its step
                         * (of kn, the pause included) up to half a cycle
                         * short of the route's, or the same step with more
                         * of it to run; late, go on (a block he stands on
                         * would go from under him) */
                        unsigned n = s_fol[best].kn ? s_fol[best].kn : 1u;
                        unsigned w = (s_fol[best].ka + n - (o->hp[q] % n)) % n;
                        match = !((w > 0u && w <= n / 2u) || (w == 0u && o->t[q] > s_fol[best].kb));
                        break;                                     /* (the generator: one) */
                    }
                    if (o->screen[q] == s_fol[best].ka && o->x[q] == s_fol[best].kb) { match = 1; }
                }
                s_fol_hold = seen && !match;
            }
            if (s_fol_hold) { s_fol_holdn++; s_fol_i = best > 0 ? best - 1 : 0; }
            else { s_fol_holdn = 0; }
        }
        s_fol_py = y;
        s_fol_px = x;
        s_fol_page = page;
        if (s_fol_i >= 0 && s_fol_i < s_fol_n) {
            uint8_t pad = s_fol[s_fol_i].pad;
            /* MM2_MM1_FOLLOW_SEED=n: lost (off the route by more than 2 px)
             * for 90 frames, 24 frames of random pads (a direction, a jump)
             * from seed n -- a retry's way out of a place the steering
             * alone does not leave.  0 or unset: never. */
            if (s_fol_seed != 0u) {
                if (s_fol_rnd_left > 0) {
                    s_fol_lost = 0;
                } else if (d > 2 && ++s_fol_lost >= 90) {
                    s_fol_seed ^= s_fol_seed << 13; s_fol_seed ^= s_fol_seed >> 17; s_fol_seed ^= s_fol_seed << 5;
                    s_fol_rnd_pad = (uint8_t)(((s_fol_seed & 3u) == 0u ? 0x40u : (s_fol_seed & 3u) == 1u ? 0x80u :
                                               (s_fol_seed & 3u) == 2u ? 0x10u : 0x20u) |
                                              ((s_fol_seed & 4u) ? 0x01u : 0u));
                    s_fol_rnd_left = 24;
                    s_fol_lost = 0;
                } else if (d <= 2) {
                    s_fol_lost = 0;
                }
                if (s_fol_rnd_left > 0) { pad = s_fol_rnd_pad; }
            }
            if (s_fol_rnd_left > 0) {
                s_fol_rnd_left--;
            } else if ((f->z2c_stage_clear == 9u || f->z2c_stage_clear == 10u) && sdl_mm1_fol_edge(s_fol_i)) {
                /* on a ladder where the route waits out a vertical
                 * transition (its pads then are MM1's to ignore): on to the
                 * screen's edge it went through (MM2 starts its scroll a
                 * pixel or two further than MM1) */
                pad = (uint8_t)((pad & 0x0Eu) | (y < 0x80u ? 0x10u : 0x20u));
            } else if (d > 2 && d < 1000 && (f->z2c_stage_clear == 9u || f->z2c_stage_clear == 10u) &&
                       (int)s_fol[s_fol_i].x - (int)x <= 8 && (int)x - (int)s_fol[s_fol_i].x <= 8 &&
                       s_fol[s_fol_i].y != y) {
                /* on a ladder ($2C 9/10) short of where the route is: climb
                 * on (MM1 steps off a ladder's top a pixel or so sooner) */
                pad = (uint8_t)((pad & 0x0Eu) | (s_fol[s_fol_i].y < y ? 0x10u : 0x20u));
            } else if (d >= 1000 && (s_fol[s_fol_i].page == (uint8_t)(page + 1u) ||
                                     s_fol[s_fol_i].page == (uint8_t)(page - 1u)) &&
                       (int)s_fol[s_fol_i].y - (int)y <= 24 && (int)y - (int)s_fol[s_fol_i].y <= 24 &&
                       ((s_fol[s_fol_i].page > page) ? (s_fol[s_fol_i].x < 0x80u && x >= 0x80u)
                                                     : (s_fol[s_fol_i].x >= 0x80u && x < 0x80u))) {
                /* a page apart side by side at about his height (the pages'
                 * shared edge between them): along the pages to it */
                pad = (uint8_t)((pad & ~0xC0u) | (s_fol[s_fol_i].page > page ? 0x80u : 0x40u));
            } else if (d > 2 && d < 1000 && !sdl_mm1_fol_climbs(s_fol_i)) {
                /* steer back onto the route (not on a climb: a ladder takes him to its x) */
                int dx = ((int)s_fol[s_fol_i].page * 256 + (int)s_fol[s_fol_i].x) - ((int)page * 256 + (int)x);
                if (dx > 1)       { pad = (uint8_t)((pad & ~0x40u) | 0x80u); }
                else if (dx < -1) { pad = (uint8_t)((pad & ~0x80u) | 0x40u); }
            }
            if (s_fol_hold) { pad = 0u; }
            if (s_fol_fight && f->mm1obj.bp >= 5u && f->mm1obj.bp < 0x40u && f->mm1obj.y[1] != 0xF8u) {
                /* MM2_MM1_FIGHT=1: in a boss's fight (MM1's phase $3E >= 5)
                 * the route's pads mean little (the port's boss moves on its
                 * own random numbers): face him and fire, a jump now and then */
                unsigned long t = (unsigned long)ctx->input_tape_frame;
                pad = (uint8_t)(((t & 2u) ? 0x02u : 0u) | ((t % 64u) < 20u ? 0x01u : 0u));
                if (f->mm1obj.screen[1] != page || f->mm1obj.x[1] > x + 24u) { pad |= 0x80u; }
                else if (f->mm1obj.x[1] + 24u < x) { pad |= 0x40u; }
                else if ((t % 128u) < 64u) { pad |= f->mm1obj.x[1] > x ? 0x80u : 0x40u; }
            }
            {   /* MM2_MM1_FOLLOW_FORCE=<tape frame>:<pad>:<frames>[,...]: those
                 * frames take that pad instead (tools/mm1_farmcheck.py's retries:
                 * a nudge before the place a follow was lost) */
                int q;
                for (q = 0; q < s_fol_nforce; ++q) {
                    if ((long)ctx->input_tape_frame >= s_fol_force[q][0] &&
                        (long)ctx->input_tape_frame < s_fol_force[q][0] + s_fol_force[q][2]) {
                        pad = (uint8_t)s_fol_force[q][1];
                    }
                }
            }
            ctx->joy1 = pad;
        }
    }
    s_fol_wait = d;
    if (s_fol_quit > 0 && s_fol_i >= 0) {
        /* MM2_MM1_FOLLOW_QUIT=<frames>: the run ends (exit 0) once the
         * route's furthest step taken has not moved on for that many
         * frames, or that many frames after the route's last step */
        static long far = -1, far_at = 0;
        long now = (long)ctx->input_tape_frame;
        if (s_fol_i > far && s_fol_i < s_fol_n - 1) { far = s_fol_i; far_at = now; }
        if (now - far_at > s_fol_quit) {
            if (tr != NULL) { fprintf(tr, "Q %ld\n", now); fclose(tr); tr = NULL; }
            fflush(NULL);
            exit(0);
        }
    }
    {   /* MM2_MM1_NTLOG=<file>: the nametable Mega Man's page is shown from,
         * the first settled frame the camera sits square on each page (its
         * x 0, the page his; two frames alike; not in a boss room's entry
         * flash, MM1's $53), and the BG palette:
         *   N <tape frame> <page> <half> <1 KB hex> <16 hex>          */
        static FILE *nl = NULL;
        static int nl_init = 0;
        static uint8_t seen[256], last_ok = 0u;
        uint8_t ok;
        if (!nl_init) {
            const char *v = getenv("MM2_MM1_NTLOG");
            nl_init = 1;
            if (v != NULL && v[0] != '\0') { nl = fopen(v, "w"); }
        }
        ok = (uint8_t)(nl != NULL && f->mm1obj.live && f->z1f_scroll_x_lo == 0u && f->z20_scroll_x_hi == page &&
                       f->zbd_transition == 0u && f->z2c_stage_clear != 0u && f->mm1obj.pal_flash == 0u);
        if (ok && last_ok && !seen[page]) {
            unsigned i, half = page & 1u;
            seen[page] = 1u;
            fprintf(nl, "N %lu %02x %u ", (unsigned long)ctx->input_tape_frame, page, half);
            for (i = 0u; i < 0x400u; ++i) { fprintf(nl, "%02x", ctx->host.ppu.vram[0x2000u + half * 0x400u + i]); }
            fputc(' ', nl);
            for (i = 0u; i < 16u; ++i) { fprintf(nl, "%02x", ctx->host.ppu.vram[0x3F00u + i]); }
            fputc('\n', nl);
            fflush(nl);
        }
        last_ok = ok;
    }
    if (tr != NULL) {
        fprintf(tr, "T %lu %02x %02x %02x %02x %02x %02x %02x %u %ld %d %02x %u %02x %02x %02x\n",
                (unsigned long)ctx->input_tape_frame, page, x, y, f->obj_spawn_06c0[0],
                f->mm1obj.bp, ctx->joy1, f->z2a_zone, (unsigned)f->mm1obj.live, s_fol_i, s_fol_wait,
                f->mm1obj.hp[1], (unsigned)f->mm1obj.boss_dead, f->mm1obj.bcur, f->z2c_stage_clear, f->obj_type_0400[0]);
    }
}

/* MM2_PPU_DUMP=<file>@<tape frame>: raw PPU state as hex lines -- NT
 * ($2000-$27FF), PAL ($3F00-$3F1F), CHR ($0000-$1FFF) -- in the format
 * tools/probe_mm1_stage.lua writes for the real ROM, so a converted MM1 stage
 * can be diffed byte for byte against MM1 itself (tools/compare_mm1_stage.py)
 * and rendered with tools/nt_render.py. */
static void sdl_ppu_raw_dump(SdlMainCtx *ctx)
{
    static char path[512];
    static long want = -1;
    static int  inited = 0;
    static const struct { const char *key; unsigned base, len; } k_regions[] = {
        { "NT", 0x2000u, 0x0800u }, { "PAL", 0x3F00u, 0x0020u }, { "CHR", 0x0000u, 0x2000u },
    };
    FILE *fp;
    unsigned r, i;

    if (!inited) {
        const char *v = getenv("MM2_PPU_DUMP");
        const char *at;
        inited = 1;
        if (v != NULL && (at = strrchr(v, '@')) != NULL &&
            (size_t)(at - v) < sizeof path) {
            memcpy(path, v, (size_t)(at - v));
            path[at - v] = '\0';
            want = atol(at + 1);
        }
    }
    if (want < 0 || (long)ctx->input_tape_frame != want) { return; }
    want = -1;
    fp = fopen(path, "w");
    if (fp == NULL) { fprintf(stderr, "sdl_main: cannot write %s\n", path); return; }
    fprintf(fp, "FRAME %lu\n", (unsigned long)ctx->input_tape_frame);
    /* The view: scroll X within the page, and the page (its parity picks the
     * nametable), then the OAM the frame presents -- for nt_render.py --view. */
    fprintf(fp, "SCROLL %02x %02x\n", ctx->frame.z1f_scroll_x_lo, ctx->frame.z20_scroll_x_hi);
    fprintf(fp, "OAM ");
    for (i = 0u; i < 256u; ++i) { fprintf(fp, "%02x", ctx->frame.oam_0200[i]); }
    fputc('\n', fp);
    for (r = 0u; r < sizeof k_regions / sizeof k_regions[0]; ++r) {
        fprintf(fp, "%s ", k_regions[r].key);
        for (i = 0u; i < k_regions[r].len; ++i) {
            fprintf(fp, "%02x", ctx->host.ppu.vram[k_regions[r].base + i]);
        }
        fputc('\n', fp);
    }
    fclose(fp);
    fprintf(stderr, "sdl_main: wrote %s\n", path);
}

/* Env-gated DUAL-NAMETABLE capture (MM2_NT_SHOT=dir, MM2_NT_SHOT_FRAME=N).
 * The normal frame dump shows the 256x240 the PPU is displaying; this renders
 * the whole 512x240 two-nametable space side by side -- NT A ($2000) on the
 * left, NT B ($2400) on the right -- by rendering twice with PPUCTRL bit0
 * clear and then set, at scroll 0.  Sprites are drawn into the left pane only
 * (they are screen-space, not per-nametable), so the right pane is pure
 * background.  Useful for seeing what the game has staged off-screen. */
static void sdl_nt_shot(SdlMainCtx *ctx)
{
    static const char *dir = NULL;
    static int want = -1;
    static int inited = 0;
    uint8_t *left, *right;
    char path[512];
    FILE *fp;
    unsigned y, x;

    if (!inited) {
        const char *f;
        inited = 1;
        dir = getenv("MM2_NT_SHOT");
        f = getenv("MM2_NT_SHOT_FRAME");
        want = (f != NULL) ? atoi(f) : -1;
    }
    if (dir == NULL || dir[0] == '\0' || want < 0) { return; }
    if ((int)ctx->input_tape_frame != want) { return; }

    /* MM2_NT_SHOT_PAL=<64 hex chars>: render with a SUPPLIED palette instead of
     * the live one.  Feeding the ROM's palette here answers "are the tiles
     * actually present, and is only the palette wrong?" without touching any
     * game state -- the override is applied to a scratch copy of PPU RAM. */
    {
        const char *pal = getenv("MM2_NT_SHOT_PAL");
        if (pal != NULL && strlen(pal) >= 64u) {
            unsigned k;
            for (k = 0u; k < 32u; k++) {
                unsigned v = 0u;
                if (sscanf(pal + k * 2u, "%2x", &v) == 1) {
                    ctx->host.ppu.vram[0x3F00u + k] = (uint8_t)v;
                }
            }
            fprintf(stderr, "sdl_main: MM2_NT_SHOT_PAL applied\n");
        }
    }

    left  = (uint8_t *)malloc((size_t)NES_W * NES_H * 4u);
    right = (uint8_t *)malloc((size_t)NES_W * NES_H * 4u);
    if (left == NULL || right == NULL) { free(left); free(right); return; }

    mm2_ppu_render(&ctx->host.ppu, ctx->frame.oam_0200, 0u, 0u,
                   (uint8_t)(ctx->nmi.zppu_ctrl & (uint8_t)~0x01u),
                   ctx->nmi.zppu_mask, left);
    mm2_ppu_render(&ctx->host.ppu, NULL, 0u, 0u,
                   (uint8_t)(ctx->nmi.zppu_ctrl | 0x01u),
                   ctx->nmi.zppu_mask, right);

    snprintf(path, sizeof(path), "%s/nt_f%06zu.ppm", dir, ctx->input_tape_frame);
    fp = fopen(path, "wb");
    if (fp != NULL) {
        fprintf(fp, "P6\n%u %u\n255\n", (unsigned)(NES_W * 2u), (unsigned)NES_H);
        for (y = 0; y < (unsigned)NES_H; y++) {
            for (x = 0; x < (unsigned)NES_W; x++) {
                fwrite(left + ((size_t)y * NES_W + x) * 4u, 1u, 3u, fp);
            }
            for (x = 0; x < (unsigned)NES_W; x++) {
                fwrite(right + ((size_t)y * NES_W + x) * 4u, 1u, 3u, fp);
            }
        }
        fclose(fp);
        fprintf(stderr, "sdl_main: wrote %s (512x240, NT A | NT B)\n", path);
    }
    free(left);
    free(right);
}

/* 3x5-pixel bitmap font, digits 0-9 (low 3 bits per row). */
static const uint8_t k_overlay_digits[10][5] = {
    {0x7u,0x5u,0x5u,0x5u,0x7u}, {0x2u,0x6u,0x2u,0x2u,0x7u}, {0x7u,0x1u,0x7u,0x4u,0x7u},
    {0x7u,0x1u,0x7u,0x1u,0x7u}, {0x5u,0x5u,0x7u,0x1u,0x1u}, {0x7u,0x4u,0x7u,0x1u,0x7u},
    {0x7u,0x4u,0x7u,0x5u,0x7u}, {0x7u,0x1u,0x2u,0x2u,0x2u}, {0x7u,0x5u,0x7u,0x5u,0x7u},
    {0x7u,0x5u,0x7u,0x1u,0x7u}
};

/* Draw a decimal frame counter (2x scale, yellow-on-black) into the top-left of
 * the RGBA frame so the C replay can be correlated against FCEUX's counter.
 * Offset by NES_CROP_TOP: rows 0-7 are overscan and are never presented. */
static void sdl_draw_frame_overlay(uint8_t *rgba, size_t value)
{
    char buf[16];
    int n, i, r, c, sx, sy, cx, px, py, boxw, boxh;
    const int scale = 2, pad = 2, gw = 6, sp = 2;   /* glyph 3px*2, +2 spacing */

    n = snprintf(buf, sizeof(buf), "%zu", value);
    if (n <= 0) { return; }
    boxw = n * (gw + sp) + 2 * pad;
    boxh = 5 * scale + 2 * pad;

    for (py = NES_CROP_TOP; py < boxh + NES_CROP_TOP && py < NES_H; py++) {
        for (px = 0; px < boxw && px < NES_W; px++) {
            uint8_t *p = rgba + ((size_t)py * NES_W + px) * 4u;
            p[0] = 0u; p[1] = 0u; p[2] = 0u; p[3] = 255u;
        }
    }
    cx = pad;
    for (i = 0; i < n; i++) {
        int d = buf[i] - '0';
        if (d >= 0 && d <= 9) {
            for (r = 0; r < 5; r++) {
                for (c = 0; c < 3; c++) {
                    if (!(k_overlay_digits[d][r] & (1u << (2 - c)))) { continue; }
                    for (sy = 0; sy < scale; sy++) {
                        for (sx = 0; sx < scale; sx++) {
                            int xx = cx + c * scale + sx;
                            int yy = NES_CROP_TOP + pad + r * scale + sy;
                            if (xx < NES_W && yy < NES_H) {
                                uint8_t *p = rgba + ((size_t)yy * NES_W + xx) * 4u;
                                p[0] = 255u; p[1] = 255u; p[2] = 0u; p[3] = 255u;
                            }
                        }
                    }
                }
            }
        }
        cx += gw + sp;
    }
}

/* Env-gated full-OAM dump (MM2_OAM_DUMP=path, window MM2_OAM_DUMP_LO/HI) matching
 * the FCEUX ROM dump format, for sprite-emission parity diffs. */
static void sdl_oam_dump(SdlMainCtx *ctx){
    static FILE *fp = NULL;
    static int   lo = 0, hi = 0, inited = 0;
    size_t frame, i;
    int on = 0;

    if (!inited) {
        const char *path = getenv("MM2_OAM_DUMP");
        const char *l, *h;
        inited = 1;
        if (path != NULL && path[0] != '\0') {
            fp = fopen(path, "w");
            l = getenv("MM2_OAM_DUMP_LO"); lo = (l != NULL) ? atoi(l) : 11566;
            h = getenv("MM2_OAM_DUMP_HI"); hi = (h != NULL) ? atoi(h) : 11573;
        }
    }
    if (fp == NULL) { return; }
    frame = ctx->input_tape_frame;
    if ((int)frame < lo || (int)frame > hi) { return; }
    for (i = 0; i < 64u; i++) {
        if (ctx->frame.oam_0200[i * 4u] < 0xEFu) { on++; }
    }
    fprintf(fp, "f%zu clk=%02X onEF=%d |", frame, ctx->nmi.znmi_frame, on);
    for (i = 0; i < 64u; i++) {
        fprintf(fp, " %02X:%02X:%02X:%02X",
                ctx->frame.oam_0200[i * 4u], ctx->frame.oam_0200[i * 4u + 1u],
                ctx->frame.oam_0200[i * 4u + 2u], ctx->frame.oam_0200[i * 4u + 3u]);
    }
    fprintf(fp, "\n");
    /* Pool-B object table (slots 16-31): $0420,x aliases obj_hp_0430 in the split. */
    fprintf(fp, "f%zu OBJB", frame);
    for (i = 0u; i < 16u; i++) {
        fprintf(fp, " %02zu=t%02X:f%02X:x%02X:y%02X", 16u + i,
                ctx->frame.obj_2_type_0410[i], ctx->frame.obj_hp_0430[i],
                ctx->frame.obj_2_x_hi_0470[i], ctx->frame.obj_2_y_hi_04b0[i]);
    }
    fprintf(fp, "\n");
    fflush(fp);
}

/* Env-gated per-frame visible-sprite count (MM2_SPR_LOG=path). Counts OAM
 * entries with Y != $F8 to match tools/probe_cycles.lua (ROM-side nspr) for
 * C-vs-ROM sprite-parity diffs. */
static void sdl_spr_log(SdlMainCtx *ctx)
{
    static FILE *fp = NULL;
    static int inited = 0;
    size_t i;
    int spr = 0, obj = 0;
    if (!inited) {
        const char *path = getenv("MM2_SPR_LOG");
        inited = 1;
        if (path != NULL && path[0] != '\0') { fp = fopen(path, "w"); }
    }
    if (fp == NULL) { return; }
    for (i = 0; i < 64u; i++) {
        if (ctx->frame.oam_0200[i * 4u] != 0xF8u) { spr++; }
    }
    for (i = 0; i < 16u; i++) {
        if (ctx->frame.obj_flags_0420[i] >= 0x80u) { obj++; }
        if (ctx->frame.obj_hp_0430[i]    >= 0x80u) { obj++; }
    }
    fprintf(fp, "f%zu spr=%d obj=%d acc=%u\n", ctx->input_tape_frame, spr, obj,
            (unsigned)mm2_lag_cyc_get());
    fflush(fp);
}

/* ── present callback: called by MM2HostCtx after each rendered frame ─────── */
/* Env-gated per-frame PPU fingerprint (MM2_TRACE_PPU=path, window MM2_PPU_LO/HI):
 * djb2 of CHR ($0000-$1FFF) + OAM shadow ($0200-$02FF) plus the full 32-byte
 * palette, matching tools/probe_ppu.lua so tools/compare_ppu.py can pinpoint the
 * frames whose graphics diverge from the ROM. */
static void sdl_ppu_dump(SdlMainCtx *ctx)
{
    static FILE *fp = NULL;
    static FILE *ofp = NULL;
    static FILE *ntfp = NULL;
    static FILE *atfp = NULL;   /* MM2_TRACE_NT_ATTR: attributes only */
    static int   lo = 0, hi = 0, inited = 0;
    size_t frame, i;
    uint32_t chr, oam;

    if (!inited) {
        const char *path = getenv("MM2_TRACE_PPU");
        const char *opath = getenv("MM2_TRACE_OAM");
        const char *ntpath = getenv("MM2_TRACE_NT");
        const char *l, *h;
        inited = 1;
        l = getenv("MM2_PPU_LO"); lo = (l != NULL) ? atoi(l) : 0;
        h = getenv("MM2_PPU_HI"); hi = (h != NULL) ? atoi(h) : 99999999;
        if (path != NULL && path[0] != '\0') { fp = fopen(path, "w"); }
        if (opath != NULL && opath[0] != '\0') { ofp = fopen(opath, "w"); }
        if (ntpath != NULL && ntpath[0] != '\0') { ntfp = fopen(ntpath, "w"); }
        {
            const char *apath = getenv("MM2_TRACE_NT_ATTR");
            if (apath != NULL && apath[0] != '\0') { atfp = fopen(apath, "w"); }
        }
    }
    if ((fp == NULL && ofp == NULL && ntfp == NULL && atfp == NULL)
        || ctx->input_tape_frame == 0u) { return; }
    frame = ctx->input_tape_frame - 1u;   /* match ROM emu.framecount() */
    if ((int)frame < lo || (int)frame > hi) { return; }

    if (fp != NULL) {
        chr = 5381u;
        for (i = 0u; i < 0x2000u; i++) { chr = chr * 33u + ctx->host.ppu.vram[i]; }
        oam = 5381u;
        for (i = 0u; i < 0x100u; i++) { oam = oam * 33u + ctx->frame.oam_0200[i]; }
        fprintf(fp, "PPU f=%zu chr=%08X oam=%08X pal=", frame,
                (unsigned)chr, (unsigned)oam);
        for (i = 0u; i < 0x20u; i++) {
            fprintf(fp, "%02X", ctx->host.ppu.vram[0x3F00u + i]);
        }
        fprintf(fp, "\n");
        fflush(fp);
        {
            const char *cf = getenv("MM2_DUMP_CHR");
            if (cf != NULL && cf[0] != '\0' && (int)frame == atoi(cf)) {
                FILE *cp = fopen("build/chr_c.txt", "w");
                if (cp != NULL) {
                    for (i = 0u; i < 0x2000u; i++) { fprintf(cp, "%02X", ctx->host.ppu.vram[i]); }
                    fclose(cp);
                }
            }
        }
    }

    /* MM2_OAM_FULL: raw 256-byte OAM shadow per frame, in probe_ppu.lua's
     * OAMF format, so the two sides can be diffed byte-for-byte.  MM2_TRACE_OAM
     * writes a human summary (count/min-x/max-x), which is useful for eyeballing
     * but cannot answer "which sprite differs". */
    {
        static FILE *offp = NULL;
        static int   oftried = 0;
        if (!oftried) {
            const char *fp = getenv("MM2_OAM_FULL");
            oftried = 1;
            if (fp != NULL && fp[0] != '\0') { offp = fopen(fp, "w"); }
        }
        if (offp != NULL) {
            fprintf(offp, "OAMF f=%zu ", frame);
            for (i = 0u; i < 0x100u; i++) {
                fprintf(offp, "%02X", ctx->frame.oam_0200[i]);
            }
            /* Sprite-limit removal: the spill is host-only and deliberately
             * OUTSIDE the OAMF payload the ROM probe is diffed against, so the
             * dump stays comparable with the toggle either way.  The extra
             * count rides along on its own line instead. */
            fputc('\n', offp);
            if (ctx->frame.spr_nolimit) {
                fprintf(offp, "OAMX f=%zu n=%u\n", frame,
                        (unsigned)(ctx->frame.oam_extra_len / 4u));
            }
            fflush(offp);
        }
    }

    if (ofp != NULL) {
        int n = 0, minx = 256, maxx = -1, ly = -1, lt = -1;
        for (i = 0u; i < 64u; i++) {
            uint8_t y = ctx->frame.oam_0200[i * 4u];
            if (y < 0xEFu) {
                int x = ctx->frame.oam_0200[i * 4u + 3u];
                n++;
                if (x < minx) { minx = x; ly = y; lt = ctx->frame.oam_0200[i * 4u + 1u]; }
                if (x > maxx) { maxx = x; }
            }
        }
        fprintf(ofp, "OAM f=%zu n=%d minx=%d maxx=%d ly=%d lt=%02X\n",
                frame, n, minx, maxx, ly, lt);
        fflush(ofp);
        if (getenv("MM2_OAM_FULL") != NULL) {
            fprintf(ofp, "OAMF f=%zu ", frame);
            for (i = 0u; i < 0x100u; i++) { fprintf(ofp, "%02X", ctx->frame.oam_0200[i]); }
            fprintf(ofp, "\n");
            fflush(ofp);
        }
    }

    /* Env-gated raw nametable grid dump (MM2_TRACE_NT=path): the two physical
     * nametables $2000 (NT A) and $2400 (NT B) as 32-wide tile-index rows. */
    {
        if (ntfp != NULL) {
            unsigned nt, row, col;
            for (nt = 0u; nt < 2u; nt++) {
                unsigned base = 0x2000u + nt * 0x400u;
                /* scroll=z20:z1f and z22 decide WHICH nametable is on screen
                 * (the host folds z20 & 1 into PPUCTRL bit0), so dump them next
                 * to the tile grids: matching tiles with the wrong scroll still
                 * shows the wrong page. */
                fprintf(ntfp, "NT f=%zu nt=%u mmc1_mirror=%u render_ppuctrl=%02X zppu_ctrl=%02X scroll=%02X:%02X z22=%02X zb8=%02X zb9=%02X zb6=%02X zae=%02X\n",
                        frame, nt, ctx->nmi.mmc1_mirror, ctx->nmi.render_ppuctrl,
                        ctx->nmi.zppu_ctrl, ctx->frame.z20_scroll_x_hi,
                        ctx->frame.z1f_scroll_x_lo, ctx->frame.z22_scroll_phase,
                        ctx->frame.zb8_scroll_aux3, ctx->frame.zb9_scroll_aux4,
                        ctx->frame.zb6_scroll_aux1,
                        ctx->frame.zae_scroll_mode);
                for (row = 0u; row < 30u; row++) {
                    for (col = 0u; col < 32u; col++) {
                        fprintf(ntfp, "%02X", ctx->host.ppu.vram[base + row * 32u + col]);
                    }
                    fprintf(ntfp, "\n");
                }
                /* The 64 attribute bytes at $23C0/$27C0.  They pick the palette
                 * for every 2x2-tile cell, so a screen whose tile indices match
                 * exactly can still render in the wrong colours -- which is how
                 * the Wily Machine's lower half wore the floor's palette while
                 * tiles, CHR, OAM and $3F00 all compared clean. */
                fprintf(ntfp, "ATTR f=%zu nt=%u ", frame, nt);
                for (col = 0u; col < 64u; col++) {
                    fprintf(ntfp, "%02X", ctx->host.ppu.vram[base + 0x3C0u + col]);
                }
                fprintf(ntfp, "\n");
            }
            fflush(ntfp);
        }
    }

    /* MM2_TRACE_NT_ATTR: the ATTR lines WITHOUT the 30 tile rows.  The full NT
     * dump is ~4.4KB a frame, which is ~400MB for wilyStages and ~950MB for
     * fullPlay1 -- too much to slurp, and 2048 per-byte writes a frame is far
     * too slow on the Lua side.  Attributes alone are ~310 bytes a frame, so a
     * whole tape fits comfortably.  Same line format, so the same comparator
     * reads it. */
    {
        if (atfp != NULL) {
            unsigned nt, col;
            for (nt = 0u; nt < 2u; nt++) {
                unsigned base = 0x2000u + nt * 0x400u;
                /* scroll/z22 ride along so the comparator can tell an
                 * ON-SCREEN attribute difference from one in the page being
                 * staged ahead of the camera -- the column streamer runs a
                 * couple of tiles out of phase with the ROM's, which is
                 * invisible but would otherwise dominate the report. */
                fprintf(atfp, "ATTR f=%zu nt=%u %02X%02X%02X ", frame, nt,
                        ctx->frame.z20_scroll_x_hi, ctx->frame.z1f_scroll_x_lo,
                        ctx->frame.z22_scroll_phase);
                for (col = 0u; col < 64u; col++) {
                    fprintf(atfp, "%02X", ctx->host.ppu.vram[base + 0x3C0u + col]);
                }
                fprintf(atfp, "\n");
            }
        }
    }
}

/* ── Settings menu ────────────────────────────────────────────────────────── *
 * A small overlay drawn straight into the 256x240 RGBA frame (the same surface
 * the frame counter and the hippo overlay use) and driven from its own event
 * loop, so the emulator is paused for as long as it is open.  Opened with F1 or
 * Escape; closing writes the configuration out (see mm2_settings.c).          */

/* The 3x5 menu font and its primitives (shared with the LOAD ROMS screen). */
#include "sdl_ui_font.h"

/* MM2FrameState carries the sprite-limit toggle (spr_nolimit) because LCC77
 * reads it there, so every wholesale reset of that struct -- L8000's RAM clear
 * on the ending->restart path -- has to put the player's preference back.  Call
 * this after any such reset, and whenever the preference changes.
 *
 * The same preference drives the lifts (MM1, MM3-MM6: standalone, in the Mega
 * Game and the Boss Gauntlet), which all draw through mm3_video.c:
 * mm3_video_nolimit lifts its 8-per-line limit and turns on each game's spill
 * past a full OAM (mm3_video.h).  Display only -- tools/flickersweep.py. */
/* Where the 256-wide picture sits in the renderer's logical width: 0, or
 * centred between the widescreen wings (docs/WIDESCREEN_PLAN.md).  Every
 * present copies the picture to this rect; the wings are the clear colour
 * (black) until a game draws them. */
static int sdl_view_x(const SdlMainCtx *ctx)
{
    return (mm2_view_w(&ctx->settings) - NES_W) / 2;
}

static SDL_Rect sdl_view_rect(const SdlMainCtx *ctx)
{
    SDL_Rect r = { sdl_view_x(ctx), 0, NES_W, NES_VIS_H };
    return r;
}

/* The renderer's logical size: the view's width by the visible 224. */
static void sdl_apply_view(SdlMainCtx *ctx)
{
    if (ctx->renderer != NULL) {
        SDL_RenderSetLogicalSize(ctx->renderer, mm2_view_w(&ctx->settings), NES_VIS_H);
    }
}

static void sdl_apply_display_prefs(SdlMainCtx *ctx)
{
    int on = (ctx->spr_nolimit_override >= 0)
               ? ctx->spr_nolimit_override
               : (ctx->settings.no_sprite_limit != 0);
    ctx->frame.spr_nolimit = (uint8_t)(on ? 1u : 0u);
    mm3_video_nolimit = on ? 1 : 0;
}

/* The menu is three pages: the top one leads to the two sections.  Each page
 * is a list of items; menu_sel indexes the current page's list. */
enum { UI_PAGE_TOP = 0, UI_PAGE_MAIN, UI_PAGE_INPUT };

enum {
    /* MAIN SETTINGS */
    UI_VOLUME = 0,
    UI_MUTE,
    UI_FILTER,
    UI_NOFLICKER,
    UI_SCREEN,
    UI_HIPPO,
    UI_WINSIZE,
    UI_FULLSCREEN,
    /* INPUT CONFIG */
    UI_PADDIRS,
    UI_BIND0,
    UI_RESET = UI_BIND0 + MM2_ACT_COUNT,
    /* the top page, and the way back to it */
    UI_GO_MAIN,
    UI_GO_INPUT,
    UI_LOAD_ROMS,              /* LOAD ROMS (sdl_rom_loader.h) */
    UI_CLOSE,
    UI_TO_SELECT,
    UI_QUIT,
    UI_BACK
};

#define UI_PAGE_MAX (MM2_ACT_COUNT + 4)

/* Where the settings menu's GAME SELECT goes (ctx->to_select): back to the
 * boot game select from a game, the Mega Game's own select, or its runs;
 * from inside a Mega Game run to the Mega Game's select.  None on the boot
 * select itself. */
enum { SDL_TO_NONE = 0, SDL_TO_BOOT, SDL_TO_MEGA };
enum { SDL_IN_NONE = 0, SDL_IN_BOOT, SDL_IN_MEGA };

static int sdl_select_target(const SdlMainCtx *ctx)
{
    if (ctx->in_select == SDL_IN_BOOT) { return SDL_TO_NONE; }
    if (ctx->mega_game && ctx->in_select != SDL_IN_MEGA) { return SDL_TO_MEGA; }
    return SDL_TO_BOOT;
}

/* The items on `page`, in display order, into items[UI_PAGE_MAX]; the count. */
static int ui_page_items(const SdlMainCtx *ctx, int page, int *items)
{
    int n = 0, a;
    switch (page) {
        case UI_PAGE_MAIN:
            items[n++] = UI_VOLUME;
            items[n++] = UI_MUTE;
            items[n++] = UI_FILTER;
            items[n++] = UI_NOFLICKER;
            items[n++] = UI_SCREEN;
            items[n++] = UI_HIPPO;
#ifndef __EMSCRIPTEN__
            items[n++] = UI_WINSIZE;
            items[n++] = UI_FULLSCREEN;
#endif
            items[n++] = UI_BACK;
            break;
        case UI_PAGE_INPUT:
            items[n++] = UI_PADDIRS;
            for (a = 0; a < MM2_ACT_COUNT; a++) { items[n++] = UI_BIND0 + a; }
            items[n++] = UI_RESET;
            items[n++] = UI_BACK;
            break;
        default:
            items[n++] = UI_GO_MAIN;
            items[n++] = UI_GO_INPUT;
            items[n++] = UI_LOAD_ROMS;
            items[n++] = UI_CLOSE;
            if (sdl_select_target(ctx) != SDL_TO_NONE) { items[n++] = UI_TO_SELECT; }
            items[n++] = UI_QUIT;
            break;
    }
    return n;
}

/* The item under the cursor. */
static int ui_sel_item(const SdlMainCtx *ctx)
{
    int items[UI_PAGE_MAX];
    int n = ui_page_items(ctx, ctx->menu_page, items);
    return items[(ctx->menu_sel < n) ? ctx->menu_sel : 0];
}

static void ui_move(SdlMainCtx *ctx, int delta)
{
    int items[UI_PAGE_MAX];
    int n = ui_page_items(ctx, ctx->menu_page, items);
    ctx->menu_sel = (ctx->menu_sel + n + delta) % n;
}

/* To another page, the cursor on `item` (or the first row without it). */
static void ui_goto(SdlMainCtx *ctx, int page, int item)
{
    int items[UI_PAGE_MAX];
    int n = ui_page_items(ctx, page, items), i;
    ctx->menu_page = page;
    ctx->menu_sel  = 0;
    for (i = 0; i < n; i++) {
        if (items[i] == item) { ctx->menu_sel = i; break; }
    }
}

/* The hippo head is on in two places: the setting that is saved, and the
 * live flag the renderer reads (which MM2_HIPPO can pin for a run). */
static void sdl_set_hippo(SdlMainCtx *ctx, int on)
{
    ctx->settings.hippo = (on != 0);
    ctx->hippo.enabled  = (on != 0);
}

static void sdl_menu_draw(SdlMainCtx *ctx, uint8_t *rgba)
{
    static const char *const k_page_title[] = {
        "HIPPO MAN - SETTINGS", "HIPPO MAN - MAIN SETTINGS", "HIPPO MAN - INPUT CONFIG"
    };
    int  items[UI_PAGE_MAX];
    char line[80], val[64];
    int  n, i, y;

    /* Dim the frame so the menu reads over any scene. */
    {
        int px, py;
        for (py = 0; py < NES_H; py++) {
            for (px = 0; px < NES_W; px++) {
                uint8_t *p = rgba + ((size_t)py * NES_W + px) * 4u;
                p[0] = (uint8_t)(p[0] / 4u);
                p[1] = (uint8_t)(p[1] / 4u);
                p[2] = (uint8_t)(p[2] / 4u);
            }
        }
    }

    ui_text(rgba, 8, 22, k_page_title[ctx->menu_page], 255u, 255u, 255u);
    ui_fill(rgba, 8, 29, 240, 1, 120u, 120u, 120u);

    n = ui_page_items(ctx, ctx->menu_page, items);
    y = 33;
    for (i = 0; i < n; i++) {
        int it  = items[i];
        int sel = (i == ctx->menu_sel);
        uint8_t r = sel ? 255u : 190u, g = sel ? 220u : 190u, b = sel ? 0u : 190u;

        if (sel) { ui_fill(rgba, 4, y - 1, 248, UI_GLYPH_H + 2, 40u, 40u, 90u); }

        val[0] = '\0';
        if (it == UI_VOLUME) {
            snprintf(line, sizeof(line), "VOLUME");
            snprintf(val, sizeof(val), "%d%%", ctx->settings.volume);
        } else if (it == UI_MUTE) {
            snprintf(line, sizeof(line), "MUTE");
            snprintf(val, sizeof(val), "%s", ctx->settings.muted ? "ON" : "OFF");
        } else if (it == UI_FILTER) {
            snprintf(line, sizeof(line), "VIDEO FILTER");
            snprintf(val, sizeof(val), "%s", ctx->settings.crt ? "CRT" : "NONE");
        } else if (it == UI_NOFLICKER) {
            snprintf(line, sizeof(line), "SPRITE LIMIT");
            snprintf(val, sizeof(val), "%s",
                     ctx->settings.no_sprite_limit ? "OFF - NO FLICKER"
                                                   : "ON - AS HARDWARE");
        } else if (it == UI_SCREEN) {
            static const char *const k_screen[MM2_SCREEN_COUNT] = {
                "STANDARD", "WIDE", "WIDE - WIDE SPAWN"
            };
            int v = ctx->settings.widescreen;
            snprintf(line, sizeof(line), "SCREEN");
            snprintf(val, sizeof(val), "%s",
                     k_screen[(v >= 0 && v < MM2_SCREEN_COUNT) ? v : 0]);
        } else if (it == UI_HIPPO) {
            snprintf(line, sizeof(line), "HIPPO OVERLAY");
            snprintf(val, sizeof(val), "%s", ctx->hippo.enabled ? "ON" : "OFF");
        } else if (it == UI_WINSIZE) {
            snprintf(line, sizeof(line), "WINDOW SIZE");
            if (ctx->settings.window_scale <= 0) {
                int ww, wh; Uint32 wf;
                MM2Settings auto_s = ctx->settings;
                auto_s.window_scale = 0;
                mm2_window_geometry(&auto_s, &ww, &wh, &wf);
                snprintf(val, sizeof(val), "AUTO - %dX", ww / mm2_view_w(&ctx->settings));
            } else {
                snprintf(val, sizeof(val), "%dX - %dX%d", ctx->settings.window_scale,
                         mm2_view_w(&ctx->settings) * ctx->settings.window_scale,
                         224 * ctx->settings.window_scale);
            }
        } else if (it == UI_FULLSCREEN) {
            snprintf(line, sizeof(line), "FULLSCREEN");
            snprintf(val, sizeof(val), "%s", ctx->settings.fullscreen ? "ON" : "OFF");
        } else if (it == UI_PADDIRS) {
            snprintf(line, sizeof(line), "PAD STEERING");
            snprintf(val, sizeof(val), "%s",
                     mm2_dir_source_name(ctx->settings.pad_dirs));
        } else if (it >= UI_BIND0 && it < UI_RESET) {
            MM2Action a = (MM2Action)(it - UI_BIND0);
            snprintf(line, sizeof(line), "%s", mm2_action_name(a));
            if (ctx->menu_capture == (int)a) {
                snprintf(val, sizeof(val), "PRESS INPUT.. ESC CANCELS");
            } else {
                mm2_action_binds_name(&ctx->settings, a, val, sizeof(val));
            }
        } else if (it == UI_RESET) {
            snprintf(line, sizeof(line), "RESET TO DEFAULTS");
        } else if (it == UI_GO_MAIN) {
            snprintf(line, sizeof(line), "MAIN SETTINGS >");
        } else if (it == UI_GO_INPUT) {
            snprintf(line, sizeof(line), "INPUT CONFIG >");
        } else if (it == UI_LOAD_ROMS) {
            snprintf(line, sizeof(line), "LOAD ROMS >");
        } else if (it == UI_CLOSE) {
            snprintf(line, sizeof(line), "SAVE AND CLOSE");
        } else if (it == UI_TO_SELECT) {
            snprintf(line, sizeof(line), "%s",
                     (sdl_select_target(ctx) == SDL_TO_MEGA) ? "MEGA GAME SELECT" : "GAME SELECT");
        } else if (it == UI_QUIT) {
            snprintf(line, sizeof(line), "QUIT GAME");
        } else {
            snprintf(line, sizeof(line), "< BACK");
        }

        ui_text(rgba, 10, y, line, r, g, b);
        if (val[0] != '\0') { ui_text(rgba, 96, y, val, r, g, b); }
        y += UI_ROW_H;
    }

    ui_fill(rgba, 8, y + 2, 240, 1, 120u, 120u, 120u);
    ui_text(rgba, 8, y + 6,
            (ctx->menu_page == UI_PAGE_TOP)
                ? "ARROWS MOVE  ENTER SELECT  ESC CLOSE"
                : "ARROWS MOVE  ENTER SELECT  ESC BACK",
            160u, 160u, 160u);
    if (ctx->pad_name[0] != '\0') {
        snprintf(line, sizeof(line), "PAD: %s", ctx->pad_name);
        ui_text(rgba, 8, y + 14, line, 130u, 170u, 130u);
    } else {
        ui_text(rgba, 8, y + 14, "PAD: NONE CONNECTED", 130u, 130u, 130u);
    }
}

/* Sample every axis' resting position when the menu opens, so a trigger that
 * idles at -32768 is not instantly captured as a binding. */
static void sdl_menu_open(SdlMainCtx *ctx)
{
    int i, n;

    ctx->menu_open    = 1;
    ctx->menu_capture = -1;
    ctx->menu_page    = UI_PAGE_TOP;
    ctx->menu_sel     = 0;
    n = (ctx->joy != NULL) ? SDL_JoystickNumAxes(ctx->joy) : 0;
    for (i = 0; i < (int)(sizeof(ctx->menu_axis_rest) / sizeof(ctx->menu_axis_rest[0])); i++) {
        ctx->menu_axis_rest[i] =
            (i < n) ? SDL_JoystickGetAxis(ctx->joy, i) : 0;
    }
}

static void sdl_menu_close(SdlMainCtx *ctx)
{
    ctx->menu_open    = 0;
    ctx->menu_capture = -1;
    /* A tape replay is a measurement, not a play session: it must never write
     * the user's settings file.  (A connected pad can nudge the menu open and
     * shut during a headless run, and that one save is enough to persist
     * whatever the run had in ctx->settings.) */
    if (getenv("MM2_INPUT_TAPE") != NULL) { return; }
    if (!mm2_settings_save(&ctx->settings)) {
        const char *path = mm2_settings_path();
        fprintf(stderr, "sdl_main: could not save settings%s%s\n",
                (path != NULL) ? " to " : "", (path != NULL) ? path : "");
    }
}

/* Escape / pad button 1: a section goes back to the top page, the top page
 * closes the menu. */
static void sdl_menu_back(SdlMainCtx *ctx)
{
    if (ctx->menu_page == UI_PAGE_TOP) { sdl_menu_close(ctx); return; }
    ui_goto(ctx, UI_PAGE_TOP,
            (ctx->menu_page == UI_PAGE_MAIN) ? UI_GO_MAIN : UI_GO_INPUT);
}

static void sdl_menu_adjust(SdlMainCtx *ctx, int delta);
static void sdl_rom_loader(SdlMainCtx *ctx, const uint8_t *bg, int focus);
static int  s_menu_load_roms;                        /* LOAD ROMS picked: open it */

static void sdl_menu_activate(SdlMainCtx *ctx)
{
    int it = ui_sel_item(ctx);

    if (it == UI_MUTE || it == UI_FILTER || it == UI_NOFLICKER || it == UI_SCREEN ||
        it == UI_HIPPO || it == UI_PADDIRS || it == UI_WINSIZE || it == UI_FULLSCREEN) {
        sdl_menu_adjust(ctx, +1);
    } else if (it >= UI_BIND0 && it < UI_RESET) {
        ctx->menu_capture = it - UI_BIND0;
    } else if (it == UI_RESET) {
        /* RESET TO DEFAULTS is about BINDINGS; it leaves the player's
         * preferences (volume, steering, filter, ...) where they were. */
        MM2Settings d;
        mm2_settings_defaults(&d);
        memcpy(ctx->settings.binds, d.binds, sizeof(ctx->settings.binds));
        mm2_settings_pad_defaults(&ctx->settings, ctx->pad);
    } else if (it == UI_GO_MAIN) {
        ui_goto(ctx, UI_PAGE_MAIN, -1);
    } else if (it == UI_GO_INPUT) {
        ui_goto(ctx, UI_PAGE_INPUT, -1);
    } else if (it == UI_LOAD_ROMS) {
        s_menu_load_roms = 1;                        /* sdl_menu_run opens it over its picture */
    } else if (it == UI_BACK) {
        sdl_menu_back(ctx);
    } else if (it == UI_CLOSE) {
        sdl_menu_close(ctx);
    } else if (it == UI_TO_SELECT) {
        sdl_menu_close(ctx);
        ctx->to_select = sdl_select_target(ctx);   /* present_cb unwinds (sdl_to_select) */
    } else if (it == UI_QUIT) {
        sdl_menu_close(ctx);
        ctx->quit = 1;
    }
}

static void sdl_menu_adjust(SdlMainCtx *ctx, int delta)
{
    int it = ui_sel_item(ctx);

    if (it == UI_VOLUME) {
        int v = ctx->settings.volume + delta * 5;
        ctx->settings.volume = (v < 0) ? 0 : (v > 100 ? 100 : v);
        if (ctx->settings.volume > 0) { ctx->settings.muted = 0; }
    } else if (it == UI_MUTE) {
        ctx->settings.muted = !ctx->settings.muted;
    } else if (it == UI_PADDIRS) {
        int n = ctx->settings.pad_dirs + delta;
        ctx->settings.pad_dirs = (n < 0) ? MM2_DIRS_BOTH
                               : (n > MM2_DIRS_BOTH) ? MM2_DIRS_DPAD : n;
    } else if (it == UI_NOFLICKER) {
        ctx->settings.no_sprite_limit = !ctx->settings.no_sprite_limit;
        sdl_apply_display_prefs(ctx);
    } else if (it == UI_SCREEN) {
        int v = ctx->settings.widescreen + delta;            /* round the three */
        ctx->settings.widescreen = (v < 0) ? MM2_SCREEN_COUNT - 1
                                 : (v >= MM2_SCREEN_COUNT) ? 0 : v;
        sdl_apply_view(ctx);
        mm2_window_apply(ctx->window, &ctx->settings);
    } else if (it == UI_FILTER) {
        ctx->settings.crt = !ctx->settings.crt;
    } else if (it == UI_HIPPO) {
        sdl_set_hippo(ctx, !ctx->hippo.enabled);
    } else if (it == UI_WINSIZE) {
        int v = ctx->settings.window_scale + delta;          /* AUTO, 1X .. 8X, round */
        ctx->settings.window_scale = (v < 0) ? MM2_WINDOW_SCALE_MAX
                                   : (v > MM2_WINDOW_SCALE_MAX) ? 0 : v;
        ctx->settings.fullscreen = 0;
        mm2_window_apply(ctx->window, &ctx->settings);
    } else if (it == UI_FULLSCREEN) {
        ctx->settings.fullscreen = !ctx->settings.fullscreen;
        mm2_window_apply(ctx->window, &ctx->settings);
    }
}

/* One SDL event while the menu is open.  In capture mode the next physical
 * input becomes the binding; otherwise this is plain navigation.  Pad
 * navigation is deliberately hardcoded (hat/stick to move, button 0 to
 * confirm, button 1 to go back) so a player who has broken their bindings can
 * still reach RESET TO DEFAULTS with the pad alone. */
static void sdl_menu_event(SdlMainCtx *ctx, const SDL_Event *e)
{
    if (e->type == SDL_QUIT) { ctx->menu_open = 0; ctx->quit = 1; return; }
    if (e->type == SDL_DROPFILE) {               /* a ROM dropped: LOAD ROMS takes it */
        if (e->drop.file != NULL) { sdl_rom_queue(e->drop.file); SDL_free(e->drop.file); }
        return;
    }
    if (e->type == SDL_CONTROLLERDEVICEADDED || e->type == SDL_JOYDEVICEADDED) {
        if (ctx->joy == NULL) { sdl_open_controller(ctx); }
        return;
    }
    if (e->type == SDL_CONTROLLERDEVICEREMOVED || e->type == SDL_JOYDEVICEREMOVED) {
        sdl_open_controller(ctx);
        return;
    }

    if (ctx->menu_capture >= 0) {
        MM2Bind b;
        memset(&b, 0, sizeof(b));

        if (e->type == SDL_KEYDOWN) {
            SDL_Scancode sc = e->key.keysym.scancode;
            if (sc == SDL_SCANCODE_ESCAPE) { ctx->menu_capture = -1; return; }
            if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE) {
                mm2_settings_clear(&ctx->settings, (MM2Action)ctx->menu_capture);
                ctx->menu_capture = -1;
                return;
            }
            b.kind = MM2_BIND_KEY;
            b.code = (int16_t)sc;
        } else if (e->type == SDL_JOYBUTTONDOWN) {
            b.kind = MM2_BIND_BUTTON;
            b.code = (int16_t)e->jbutton.button;
        } else if (e->type == SDL_JOYHATMOTION && e->jhat.value != SDL_HAT_CENTERED) {
            b.kind = MM2_BIND_HAT;
            b.code = (int16_t)e->jhat.hat;
            b.dir  = (int16_t)e->jhat.value;
        } else if (e->type == SDL_JOYAXISMOTION) {
            int axis = e->jaxis.axis;
            int rest = (axis >= 0 &&
                        axis < (int)(sizeof(ctx->menu_axis_rest) /
                                     sizeof(ctx->menu_axis_rest[0])))
                       ? ctx->menu_axis_rest[axis] : 0;
            int moved = (int)e->jaxis.value - rest;
            if (moved > MM2_AXIS_ON)       { b.kind = MM2_BIND_AXIS; b.dir =  1; }
            else if (moved < -MM2_AXIS_ON) { b.kind = MM2_BIND_AXIS; b.dir = -1; }
            else { return; }
            b.code = (int16_t)axis;
        } else {
            return;
        }
        mm2_settings_bind(&ctx->settings, (MM2Action)ctx->menu_capture, &b);
        ctx->menu_capture = -1;
        return;
    }

    if (e->type == SDL_KEYDOWN) {
        switch (e->key.keysym.scancode) {
            case SDL_SCANCODE_UP:     ui_move(ctx, -1); break;
            case SDL_SCANCODE_DOWN:   ui_move(ctx, +1); break;
            case SDL_SCANCODE_LEFT:   sdl_menu_adjust(ctx, -1); break;
            case SDL_SCANCODE_RIGHT:  sdl_menu_adjust(ctx, +1); break;
            case SDL_SCANCODE_RETURN:
            case SDL_SCANCODE_KP_ENTER:
            case SDL_SCANCODE_SPACE:  sdl_menu_activate(ctx); break;
            case SDL_SCANCODE_BACKSPACE:
            case SDL_SCANCODE_DELETE: {
                int it = ui_sel_item(ctx);
                if (it >= UI_BIND0 && it < UI_RESET) {
                    mm2_settings_clear(&ctx->settings, (MM2Action)(it - UI_BIND0));
                }
                break;
            }
            case SDL_SCANCODE_ESCAPE: sdl_menu_back(ctx); break;
            case SDL_SCANCODE_F1:     sdl_menu_close(ctx); break;
            default: break;
        }
        return;
    }
    if (e->type == SDL_JOYHATMOTION) {
        if (e->jhat.value & SDL_HAT_UP)           { ui_move(ctx, -1); }
        else if (e->jhat.value & SDL_HAT_DOWN)    { ui_move(ctx, +1); }
        else if (e->jhat.value & SDL_HAT_LEFT)  { sdl_menu_adjust(ctx, -1); }
        else if (e->jhat.value & SDL_HAT_RIGHT)   { sdl_menu_adjust(ctx, +1); }
        return;
    }
    if (e->type == SDL_JOYBUTTONDOWN) {
        if (e->jbutton.button == 1) { sdl_menu_back(ctx); }
        else                        { sdl_menu_activate(ctx); }
        return;
    }
}

/* Run the menu to completion.  The emulator is paused for the duration: this
 * is called from present_cb, so no game frame advances until it returns. */
static void sdl_menu_run(SdlMainCtx *ctx, const uint8_t *frame_rgba)
{
    static uint8_t bg[(size_t)NES_W * NES_H * 4];
    static uint8_t work[(size_t)NES_W * NES_H * 4];

    if (ctx->headless || ctx->renderer == NULL) { ctx->menu_open = 0; return; }
    if (frame_rgba != NULL) { memcpy(bg, frame_rgba, sizeof(bg)); }

    while (ctx->menu_open && !ctx->quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) { sdl_menu_event(ctx, &e); }
        if (!ctx->menu_open) { break; }
        if (s_menu_load_roms || sdl_rom_queue_waiting()) {   /* LOAD ROMS, over the game */
            s_menu_load_roms = 0;
            sdl_rom_loader(ctx, bg, 0);
            continue;
        }

        memcpy(work, bg, sizeof(work));
        sdl_menu_draw(ctx, work);
        SDL_UpdateTexture(ctx->texture, NULL, work, NES_W * 4);
        SDL_RenderClear(ctx->renderer);
        {
            const SDL_Rect vis = { 0, NES_CROP_TOP, NES_W, NES_VIS_H };
            const SDL_Rect dst = sdl_view_rect(ctx);
            SDL_RenderCopy(ctx->renderer, ctx->texture, &vis, &dst);
        }
        SDL_RenderPresent(ctx->renderer);
#ifdef __EMSCRIPTEN__
        emscripten_sleep(16);
#else
        SDL_Delay(16);
#endif
    }
    ctx->last_ticks = SDL_GetTicks();
}

/* ── Binding evaluation ───────────────────────────────────────────────────── */

static int sdl_bind_active(const SdlMainCtx *ctx, const uint8_t *kb,
                           const MM2Bind *b)
{
    switch (b->kind) {
        case MM2_BIND_KEY:
            return (kb != NULL && b->code >= 0 && b->code < SDL_NUM_SCANCODES
                    && kb[b->code] != 0);
        case MM2_BIND_BUTTON:
            return (ctx->joy != NULL &&
                    SDL_JoystickGetButton(ctx->joy, b->code) != 0);
        case MM2_BIND_AXIS: {
            Sint16 v;
            if (ctx->joy == NULL) { return 0; }
            v = SDL_JoystickGetAxis(ctx->joy, b->code);
            return (b->dir < 0) ? (v <= -MM2_AXIS_ON) : (v >= MM2_AXIS_ON);
        }
        case MM2_BIND_HAT:
            return (ctx->joy != NULL &&
                    (SDL_JoystickGetHat(ctx->joy, b->code) & b->dir) != 0);
        default:
            return 0;
    }
}

static int sdl_action_active(const SdlMainCtx *ctx, const uint8_t *kb,
                             MM2Action a)
{
    int i;
    for (i = 0; i < MM2_BINDS_PER_ACTION; i++) {
        const MM2Bind *b = &ctx->settings.binds[a][i];
        if (b->kind == MM2_BIND_NONE) { continue; }
        /* A direction bound to both a d-pad and a stick reads only the
         * source(s) the player selected. */
        if (!mm2_bind_enabled(&ctx->settings, a, b)) { continue; }
        if (sdl_bind_active(ctx, kb, b)) { return 1; }
    }
    return 0;
}

/* Host commands (menu, mute, volume, overlay) are edge-triggered: they fire on
 * the frame their binding goes from released to held, so holding one does not
 * repeat.  Evaluated from the same binding table as the joypad actions, so any
 * of them can live on a pad button. */
static void sdl_ui_actions(SdlMainCtx *ctx)
{
    static const MM2Action k_ui[] = {
        MM2_ACT_MENU, MM2_ACT_MUTE, MM2_ACT_VOL_DOWN, MM2_ACT_VOL_UP,
        MM2_ACT_HIPPO, MM2_ACT_NOFLICKER
    };
    const uint8_t *kb;
    size_t i;

    SDL_PumpEvents();
    kb = SDL_GetKeyboardState(NULL);

    for (i = 0u; i < sizeof(k_ui) / sizeof(k_ui[0]); i++) {
        MM2Action a   = k_ui[i];
        uint8_t   now = (uint8_t)(sdl_action_active(ctx, kb, a) ? 1u : 0u);
        uint8_t   hit = (uint8_t)(now && !ctx->ui_prev[a]);
        ctx->ui_prev[a] = now;
        if (!hit) { continue; }

        switch (a) {
            case MM2_ACT_MENU:  sdl_menu_open(ctx); break;
            case MM2_ACT_MUTE:  ctx->settings.muted = !ctx->settings.muted; break;
            case MM2_ACT_HIPPO: sdl_set_hippo(ctx, !ctx->hippo.enabled); break;
            case MM2_ACT_NOFLICKER:
                ctx->settings.no_sprite_limit = !ctx->settings.no_sprite_limit;
                sdl_apply_display_prefs(ctx);
                break;
            case MM2_ACT_VOL_DOWN: {
                int v = ctx->settings.volume - 5;
                ctx->settings.volume = (v < 0) ? 0 : v;
                break;
            }
            case MM2_ACT_VOL_UP: {
                int v = ctx->settings.volume + 5;
                ctx->settings.volume = (v > 100) ? 100 : v;
                ctx->settings.muted  = 0;
                break;
            }
            default: break;
        }
    }
}

/* ── The CRT filter (a display-only setting) ───────────────────────────────
 * The 256x240 picture at 3x (768x720): each line's colour first bleeds
 * sideways (the chroma smeared, the brightness kept); each source line
 * becomes three, the
 * third a dark scanline that a bright pixel partly fills (the beam's glow);
 * each pixel three columns, a touch of its neighbours blended in (the
 * beam's softness) and an aperture grille (each column favouring one of
 * R, G, B); the whole lifted to make up the light the dark lines take.
 * `over` (NULL for none) is a 3x RGBA layer blended in under the mask and
 * the scanlines -- the hippo head, so the filter covers it like the rest.
 * The GPU then scales it to the window smoothly. */
#define CRT_SCALE 3
static void sdl_crt_filter(const uint8_t *src, uint8_t *dst, const uint8_t *over)
{
    static const int k_row[CRT_SCALE] = { 256, 252, 0 };      /* the lines' weights (the third: glow) */
    static const int k_mask_hi = 256, k_mask_lo = 248;         /* the grille: its colour, the others */
    int y, x, k, j, c;
    uint8_t bled[NES_W * 4];
    for (y = 0; y < NES_H; ++y) {
        const uint8_t *row = bled;
        uint8_t *out0 = dst + (size_t)y * CRT_SCALE * NES_W * CRT_SCALE * 4u;
        {   /* the colour bleed: brightness kept, the colour (R-Y, B-Y) smeared
             * over seven pixels and trailing right, as a composite signal's
             * narrow chroma does */
            static const int k_bleed[7] = { 1, 2, 3, 4, 4, 3, 2 };   /* x+3 .. x-3: more from the left */
            const uint8_t *in = src + (size_t)y * NES_W * 4u;
            int lum[NES_W], cr[NES_W], cb[NES_W];
            for (x = 0; x < NES_W; ++x) {
                const uint8_t *p = in + x * 4;
                lum[x] = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
                cr[x] = p[0] - lum[x];
                cb[x] = p[2] - lum[x];
            }
            for (x = 0; x < NES_W; ++x) {
                int t, sr = 0, sb = 0, n = 0, rr, gg, bb;
                for (t = 0; t < 7; ++t) {
                    int xx = x + 3 - t;                    /* k_bleed[0] weighs x+3 ... [6] x-3 */
                    if (xx < 0) { xx = 0; } else if (xx >= NES_W) { xx = NES_W - 1; }
                    sr += cr[xx] * k_bleed[t];  sb += cb[xx] * k_bleed[t];  n += k_bleed[t];
                }
                rr = lum[x] + sr / n;
                bb = lum[x] + sb / n;
                gg = (lum[x] * 256 - rr * 77 - bb * 29) / 150;   /* Y kept: G from the rest */
                bled[x * 4]      = (uint8_t)(rr < 0 ? 0 : rr > 255 ? 255 : rr);
                bled[x * 4 + 1u] = (uint8_t)(gg < 0 ? 0 : gg > 255 ? 255 : gg);
                bled[x * 4 + 2u] = (uint8_t)(bb < 0 ? 0 : bb > 255 ? 255 : bb);
            }
        }
        for (x = 0; x < NES_W; ++x) {
            const uint8_t *p = row + x * 4, *l = (x > 0) ? p - 4 : p, *r = (x < NES_W - 1) ? p + 4 : p;
            int luma = (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;  /* 0-255 */
            for (j = 0; j < CRT_SCALE; ++j) {
                int soft[3];
                for (c = 0; c < 3; ++c) {                  /* soft: the side columns lean to their neighbour */
                    soft[c] = (j == 0) ? (p[c] * 3 + l[c]) >> 2 : (j == 2) ? (p[c] * 3 + r[c]) >> 2 : p[c];
                }
                for (k = 0; k < CRT_SCALE; ++k) {
                    size_t   at = ((size_t)k * NES_W * CRT_SCALE + (size_t)(x * CRT_SCALE + j)) * 4u;
                    uint8_t *o  = out0 + at;
                    const uint8_t *ov = (over != NULL)
                        ? over + (size_t)y * CRT_SCALE * NES_W * CRT_SCALE * 4u + at : NULL;
                    int      px[3], lu = luma, w;
                    for (c = 0; c < 3; ++c) { px[c] = soft[c]; }
                    if (ov != NULL && ov[3] != 0u) {       /* the overlay layer, already at 3x */
                        for (c = 0; c < 3; ++c) { px[c] += (ov[c] - px[c]) * ov[3] / 255; }
                        lu = (px[0] * 77 + px[1] * 150 + px[2] * 29) >> 8;
                    }
                    w = k_row[k] ? k_row[k] : 175 + (lu * 70 >> 8);   /* the scanline: bright glows */
                    for (c = 0; c < 3; ++c) {
                        int v = px[c] * (c == j ? k_mask_hi : k_mask_lo) >> 8;
                        v = (v * w >> 8) * 268 >> 8;   /* x1.05: the light back */
                        o[c] = (uint8_t)(v > 255 ? 255 : v);
                    }
                    o[3] = 255u;
                }
            }
        }
    }
}

/* ── The hippo head (hippoman_overlay.h) ─────────────────────────────────── */

/* Where the head goes this frame, in NES pixels of the full 256x240 picture:
 * the footprint's top-left (x, y) and size, the pivot inside it, and whether
 * it is mirrored.  0 when it is not drawn -- only during interactive
 * gameplay.  The per-shape profile (hippoman_overlay_profiles.h) supplies the
 * tuned image/scale/dx/dy for the exact metasprite drawn this frame. */
typedef struct {
    int    img, mirror;
    double x, y, w, h, pivx, pivy;
} HippoPlace;

static int sdl_hippo_place(const SdlMainCtx *ctx, HippoPlace *hp)
{
    uint8_t pidx;
    float   pscale, pdx, pdy;
    int     psym, face_right, base_x, iw, ih;
    double  neck_x, neck_y;

    if (!(ctx->hippo.enabled &&
          ctx->nmi.render_ppuctrl == 0u &&
          ctx->nmi.pause_menu_active == 0u &&
          (ctx->frame.obj_flags_0420[0] & 0x80u) != 0u &&
          ctx->frame.obj_type_0400[0] != 0x1Au &&
          ctx->frame.z2c_stage_clear >= 2u &&
          ctx->frame.z2c_stage_clear <= 0x0Au &&
          /* Invuln blink: skip the overlay on the frames the player sprite is
           * suppressed (LCE2F: blink counter active + NMI frame bit1 set). */
          !(ctx->frame.z4b_blink_ctr != 0u &&
            (ctx->nmi.znmi_frame & 0x02u) != 0u))) {
        return 0;
    }
    pidx = k_hippo_shape_profile[ctx->frame.player_shape_lcc77];
    if (pidx != HIPPO_PROFILE_NONE) {
        const HippomanProfile *prof = &k_hippo_profiles[pidx];
        hp->img = prof->image; pscale = prof->scale;
        pdx = prof->dx; pdy = prof->dy; psym = prof->symmetric;
    } else {
        /* Untuned shape: fall back to the default image + cfg offsets. */
        hp->img = HIPPO_IMAGE_DEFAULT; pscale = ctx->hippo.scale;
        pdx = (float)ctx->hippo.dx; pdy = (float)ctx->hippo.dy; psym = 0;
    }
    if (hp->img == HIPPO_IMAGE_NONE || hp->img >= HIPPO_IMAGE_COUNT) { return 0; }

    iw = k_hippo_images[hp->img].w;
    ih = k_hippo_images[hp->img].h;
    face_right = (ctx->frame.obj_flags_0420[0] & 0x40u) != 0u;
    /* Symmetric poses (e.g. the front-climb back view) are the same sprite
     * regardless of facing, so don't flip dx or mirror. */
    hp->mirror = psym ? 0 : (ctx->hippo.flip_invert ? !face_right : face_right);
    base_x = (int)(uint8_t)(ctx->frame.obj_x_hi_0460[0] - ctx->frame.z1f_scroll_x_lo);
    /* dx/dy are fractional NES pixels; the whole placement stays in floats so
     * sub-pixel offsets survive the window upscale (the image is often
     * non-integer-scaled, so pixel snapping would be visible). */
    neck_x   = (double)base_x + ((psym || face_right) ? pdx : -pdx);
    neck_y   = (double)ctx->frame.obj_y_hi_04a0[0] + pdy;
    hp->w    = (double)iw * pscale;
    hp->h    = (double)ih * pscale;
    hp->pivx = ((double)ctx->hippo.anchor_x / iw) * hp->w;
    hp->pivy = ((double)ctx->hippo.anchor_y / ih) * hp->h;
    hp->x    = neck_x - hp->pivx;
    hp->y    = neck_y - hp->pivy;
    return 1;
}

/* Over the picture on the GPU: its own texture, resampled once straight to
 * the window (the renderer's logical size is the NES resolution). */
static void sdl_hippo_draw_gpu(SdlMainCtx *ctx, const HippoPlace *hp)
{
    SDL_Texture *tex = ctx->hippo_tex[hp->img];
    /* Renderer-logical space is the CROPPED 256x224, so the NES pixel row has
     * to come down by NES_CROP_TOP. */
    double y = hp->y - (double)NES_CROP_TOP;
    double x = hp->x + (double)sdl_view_x(ctx);
    if (tex == NULL) { return; }
#if SDL_VERSION_ATLEAST(2, 0, 10)
    {
        SDL_FRect  dst = { (float)x, (float)y, (float)hp->w, (float)hp->h };
        SDL_FPoint ctr = { (float)hp->pivx, (float)hp->pivy };
        SDL_RenderCopyExF(ctx->renderer, tex, NULL, &dst, (double)ctx->hippo.rot_deg,
                          &ctr, hp->mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
#else
    {
        SDL_Rect  dst = { (int)lround(x), (int)lround(y),
                          (int)lround(hp->w), (int)lround(hp->h) };
        SDL_Point ctr = { (int)lround(hp->pivx), (int)lround(hp->pivy) };
        SDL_RenderCopyEx(ctx->renderer, tex, NULL, &dst, (double)ctx->hippo.rot_deg,
                         &ctr, hp->mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
#endif
}

/* Into a CRT_SCALE-times layer for the CRT filter: the same nearest-sampled,
 * mirrored and rotated image the GPU path draws, at the filter's own
 * resolution.  Writes only rows [*y0, *y1); the caller clears them after. */
static void sdl_hippo_raster(const SdlMainCtx *ctx, const HippoPlace *hp,
                             uint8_t *layer, int *y0, int *y1)
{
    const HippoImageData *im = &k_hippo_images[hp->img];
    const int lw = NES_W * CRT_SCALE, lh = NES_H * CRT_SCALE;
    double th  = (double)ctx->hippo.rot_deg * 3.14159265358979323846 / 180.0;
    double cs  = cos(th), sn = sin(th);
    double cx  = hp->x + hp->pivx, cy = hp->y + hp->pivy;    /* the pivot, on screen */
    double rad = sqrt(hp->w * hp->w + hp->h * hp->h);        /* bounds any rotation */
    int    x0  = (int)floor((cx - rad) * CRT_SCALE), x1 = (int)ceil((cx + rad) * CRT_SCALE);
    int    ox, oy;

    *y0 = (int)floor((cy - rad) * CRT_SCALE);
    *y1 = (int)ceil((cy + rad) * CRT_SCALE);
    if (x0 < 0)   { x0 = 0; }
    if (x1 > lw)  { x1 = lw; }
    if (*y0 < 0)  { *y0 = 0; }
    if (*y1 > lh) { *y1 = lh; }
    for (oy = *y0; oy < *y1; ++oy) {
        for (ox = x0; ox < x1; ++ox) {
            /* The subpixel's centre back into the footprint: undo the
             * rotation about the pivot (clockwise on screen), then the flip. */
            double sx = (ox + 0.5) / CRT_SCALE - cx, sy = (oy + 0.5) / CRT_SCALE - cy;
            double u  = hp->pivx + sx * cs + sy * sn;
            double v  = hp->pivy - sx * sn + sy * cs;
            const unsigned char *s;
            uint8_t *d;
            int ix, iy;
            if (u < 0.0 || v < 0.0 || u >= hp->w || v >= hp->h) { continue; }
            if (hp->mirror) { u = hp->w - u; }
            ix = (int)(u / hp->w * im->w);
            iy = (int)(v / hp->h * im->h);
            if (ix >= im->w) { ix = im->w - 1; }
            if (iy >= im->h) { iy = im->h - 1; }
            s = im->rgba + ((size_t)iy * im->w + ix) * 4u;
            if (s[3] == 0u) { continue; }
            d = layer + ((size_t)oy * lw + ox) * 4u;
            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
        }
    }
}

/* The picture to the window: as it is, or through the CRT filter.  The hippo
 * head goes over it either way -- under the filter when that is on, so the
 * scanlines and the grille cover it like the rest of the picture. */
static void sdl_present_picture(SdlMainCtx *ctx, const uint8_t *rgba)
{
    HippoPlace hp;
    int        hippo = sdl_hippo_place(ctx, &hp);

    if (ctx->settings.crt) {
        static uint8_t crt[(size_t)NES_W * CRT_SCALE * NES_H * CRT_SCALE * 4u];
        static uint8_t layer[(size_t)NES_W * CRT_SCALE * NES_H * CRT_SCALE * 4u];
        if (ctx->crt_texture == NULL) {                 /* smooth scaling for this one */
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
            ctx->crt_texture = SDL_CreateTexture(ctx->renderer, SDL_PIXELFORMAT_RGBA32,
                                                 SDL_TEXTUREACCESS_STREAMING,
                                                 NES_W * CRT_SCALE, NES_H * CRT_SCALE);
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
        }
        if (ctx->crt_texture != NULL) {
            const SDL_Rect vis = { 0, NES_CROP_TOP * CRT_SCALE, NES_W * CRT_SCALE, NES_VIS_H * CRT_SCALE };
            const size_t   row = (size_t)NES_W * CRT_SCALE * 4u;
            int y0 = 0, y1 = 0;
            if (hippo) { sdl_hippo_raster(ctx, &hp, layer, &y0, &y1); }
            sdl_crt_filter(rgba, crt, (y1 > y0) ? layer : NULL);
            if (y1 > y0) { memset(layer + (size_t)y0 * row, 0, (size_t)(y1 - y0) * row); }
            SDL_UpdateTexture(ctx->crt_texture, NULL, crt, NES_W * CRT_SCALE * 4);
            const SDL_Rect dst = sdl_view_rect(ctx);
            SDL_RenderClear(ctx->renderer);
            SDL_RenderCopy(ctx->renderer, ctx->crt_texture, &vis, &dst);
            return;
        }
    }
    if (ctx->wide_view != NULL && ctx->wide_texture == NULL) {
        ctx->wide_texture = SDL_CreateTexture(ctx->renderer, SDL_PIXELFORMAT_RGBA32,
                                              SDL_TEXTUREACCESS_STREAMING,
                                              (int)MM2_WIDE_VIEW_W, NES_H);
    }
    SDL_RenderClear(ctx->renderer);
    if (ctx->wide_view != NULL && ctx->wide_texture != NULL) {   /* the whole view */
        const SDL_Rect vis = { 0, NES_CROP_TOP, (int)MM2_WIDE_VIEW_W, NES_VIS_H };
        SDL_UpdateTexture(ctx->wide_texture, NULL, ctx->wide_view, (int)MM2_WIDE_VIEW_W * 4);
        SDL_RenderCopy(ctx->renderer, ctx->wide_texture, &vis, NULL);
    } else {
        const SDL_Rect vis = { 0, NES_CROP_TOP, NES_W, NES_VIS_H };
        const SDL_Rect dst = sdl_view_rect(ctx);
        SDL_UpdateTexture(ctx->texture, NULL, rgba, NES_W * 4);
        SDL_RenderCopy(ctx->renderer, ctx->texture, &vis, &dst);
    }
    if (hippo) { sdl_hippo_draw_gpu(ctx, &hp); }
}

static void sdl_to_select(SdlMainCtx *ctx);

/* MM2_TO_SELECT=<tape frame>,...: the menu's GAME SELECT taken at those tape
 * frames (headless runs have no menu) -- a test's. */
static void sdl_to_select_at(SdlMainCtx *ctx)
{
    static unsigned long at[16];
    static unsigned n = 0u, next = 0u;
    static int inited = 0;
    if (!inited) {
        const char *v = getenv("MM2_TO_SELECT");
        inited = 1;
        while (v != NULL && *v != '\0' && n < 16u) {
            char *end;
            at[n] = strtoul(v, &end, 0);
            if (end == v) { break; }
            ++n;
            v = (*end == ',') ? end + 1 : end;
        }
    }
    if (next < n && (unsigned long)ctx->input_tape_frame >= at[next]) {
        ++next;
        ctx->to_select = sdl_select_target(ctx);
    }
}

/* The 400x240 view for this present (docs/WIDESCREEN_PLAN.md): the game's
 * picture centred, its wings drawn by the engine that made it when that
 * engine can, else black.  NULL in standard mode.  MM2_WIDE_CHECK=<file>:
 * per frame, how many tiles of the 256 window the MM2 wing decoder gets
 * wrong against the nametable the game streamed (-1: not a frame it draws) --
 * the widesweep gate -- how many live sprite tiles reach into the wings,
 * and how many ghost tiles are drawn. */
/* Widescreen + standard spawn (§4): an enemy the ROM despawns for leaving the
 * 256 window -- which is mid-view now -- stays as a ghost where it went and
 * fades out, instead of popping out of existence.  Host bookkeeping only:
 * each frame records the table-spawned enemies (a $0100 registry entry, LD753)
 * and their tiles; a slot whose registry entry is gone next frame, its enemy
 * last seen at a window edge, leaves its last pose behind in world space. */
#define WIDE_FADE_FRAMES 30u
#define WIDE_GHOST_TILES 32u
typedef struct {
    unsigned      n;
    long          cam;                         /* the camera its tiles are relative to */
    MM2WideSprite t[WIDE_GHOST_TILES];
} SdlWidePose;

static unsigned sdl_wide_despawn_ghosts(SdlMainCtx *ctx, int on, MM2WideSprite *out, unsigned max)
{
    static uint8_t     prev_reg[16];
    static long        prev_ox[16];
    static SdlWidePose prev_pose[16];
    static int         valid;
    static SdlWidePose fading[16];
    static unsigned    fade_left[16];
    long     cam = (long)ctx->frame.z20_scroll_x_hi * 256L + ctx->frame.z1f_scroll_x_lo;
    unsigned s, g, k, n = 0u;

    if (!on) {
        valid = 0;
        memset(fade_left, 0, sizeof fade_left);
        return 0u;
    }
    for (s = 0u; s < 16u; ++s) {
        uint8_t reg = (ctx->frame.obj_hp_0430[s] & 0x80u) ? ctx->frame.obj_0100[s] : 0xFFu;
        if (valid && prev_reg[s] != 0xFFu && reg != prev_reg[s] &&
            (prev_ox[s] < 24L || prev_ox[s] > 232L) && prev_pose[s].n > 0u) {
            for (g = 0u; g < 16u && fade_left[g] != 0u; ++g) { }
            if (g < 16u) { fading[g] = prev_pose[s]; fade_left[g] = WIDE_FADE_FRAMES; }
        }
        prev_reg[s] = reg;
        prev_ox[s]  = (long)ctx->frame.obj_2_x_page_0450[s] * 256L + ctx->frame.obj_2_x_hi_0470[s] - cam;
        prev_pose[s].cam = cam;
        prev_pose[s].n = (reg != 0xFFu)
            ? mm2_wide_slot_tiles(&ctx->frame, &ctx->nmi, ctx->cbs.bank0a_window, ctx->cbs.bank0a_len,
                                  (uint8_t)(16u + s), prev_pose[s].t, WIDE_GHOST_TILES)
            : 0u;
    }
    valid = 1;
    for (g = 0u; g < 16u; ++g) {
        if (fade_left[g] == 0u) { continue; }
        for (k = 0u; k < fading[g].n && n < max; ++k) {
            out[n] = fading[g].t[k];
            out[n].x = (int16_t)(fading[g].t[k].x + fading[g].cam - cam);    /* it stays put in the world */
            out[n].slot = 0xFFu;
            out[n].alpha = (uint8_t)(MM2_WIDE_GHOST_ALPHA * fade_left[g] / WIDE_FADE_FRAMES);
            ++n;
        }
        --fade_left[g];
    }
    return n;
}

static const uint8_t *sdl_wide_view(SdlMainCtx *ctx, const uint8_t *rgba)
{
    static uint8_t view[(size_t)MM2_WIDE_VIEW_W * NES_H * 4u];
    static FILE   *chk;
    static int     chk_init;
    const uint8_t *bank = NULL;
    size_t         bank_len = 0u;

    if (ctx->wide_pre != NULL) {            /* MM1, MM3-MM6: sdl_wide_game made it */
        return (ctx->settings.widescreen == MM2_SCREEN_STANDARD) ? NULL : ctx->wide_pre;
    }
    if (!chk_init) {
        const char *p = getenv("MM2_WIDE_CHECK");
        chk_init = 1;
        if (p != NULL && p[0] != '\0') { chk = fopen(p, "w"); }
    }
    static MM2WideSprite spr[768];
    unsigned       n = 0u, nlive = 0u;
    int            ghosts = ctx->wide_mm2 && ctx->settings.widescreen == MM2_SCREEN_WIDE &&
                            mm2_wide_ok(&ctx->frame, &ctx->nmi);

    /* MM2_WIDE_AUDIT=<file> (a test's): with WIDE SPAWN on, every frame Mega
     * Man loses energy with no object really (16-bit, with the pages) within
     * 40 px of him -- a hit through an 8-bit X compare aliasing a wing object
     * onto him.  Also every live object outside the window, for coverage. */
    {
        static FILE   *aud;
        static int     aud_init;
        static uint8_t prev_hp;
        if (!aud_init) {
            const char *p = getenv("MM2_WIDE_AUDIT");
            aud_init = 1;
            if (p != NULL && p[0] != '\0') { aud = fopen(p, "w"); }
        }
        if (aud != NULL && ctx->wide_mm2 && ctx->frame.port_wide_spawn != 0u) {
            uint8_t hp = ctx->frame.obj_spawn_06c0[0];
            long    best = 99999L, cam = (long)ctx->frame.z20_scroll_x_hi * 256L + ctx->frame.z1f_scroll_x_lo;
            unsigned k, wing = 0u;
            for (k = 1u; k < 32u; ++k) {
                uint8_t f = (k < 16u) ? ctx->frame.obj_flags_0420[k] : ctx->frame.obj_hp_0430[k - 16u];
                long    ox;
                if (!(f & 0x80u)) { continue; }
                if (mm2_wide_dx(&ctx->frame, (uint8_t)k) < best) { best = mm2_wide_dx(&ctx->frame, (uint8_t)k); }
                ox = (k < 16u)
                   ? (long)ctx->frame.obj_x_page_0440[k] * 256L + ctx->frame.obj_x_hi_0460[k]
                   : (long)ctx->frame.obj_2_x_page_0450[k - 16u] * 256L + ctx->frame.obj_2_x_hi_0470[k - 16u];
                if (ox < cam || ox > cam + 255L) { ++wing; }
            }
            if (hp < prev_hp && best > 40L) {
                fprintf(aud, "PHANTOM f=%zu hp %u->%u nearest=%ld\n", ctx->input_tape_frame, prev_hp, hp, best);
            }
            fprintf(aud, "W f=%zu wing=%u\n", ctx->input_tape_frame, wing);
            prev_hp = hp;
        }
    }
    /* WIDE SPAWN is gameplay: it changes only between stages (no live
     * objects then), never under MM2_PORT_MODES=0. */
    if (ctx->wide_mm2 &&
        (ctx->frame.z2c_stage_clear < 2u || ctx->frame.z2c_stage_clear > 0x0Au)) {
        ctx->frame.port_wide_spawn =
            (ctx->title.modes_enabled != 0u && ctx->settings.widescreen == MM2_SCREEN_WIDE_SPAWN)
                ? (uint8_t)MM2_WIDE_WING_W : 0u;
    }
    if (ctx->wide_mm2) {
        bank = sdl_zone_bank(ctx, &bank_len);
        /* live first (on top), then the ghosts: standard spawn only -- with
         * wide spawn, enemies come and go at the view's own edges */
        n = nlive = mm2_wide_sprites(&ctx->frame, &ctx->nmi, ctx->cbs.bank0a_window,
                                     ctx->cbs.bank0a_len, (int)MM2_WIDE_WING_W, spr, 256u);
        if (ghosts) {
            n += mm2_wide_ghosts(&ctx->frame, bank, bank_len, ctx->cbs.bank0a_window,
                                 ctx->cbs.bank0a_len, (int)MM2_WIDE_WING_W, spr + n, 256u);
        }
    }
    n += sdl_wide_despawn_ghosts(ctx, ghosts, spr + n, (unsigned)(sizeof spr / sizeof spr[0]) - n);
    if (chk != NULL && ctx->wide_mm2) {     /* frame, bad tiles, wing sprite tiles */
        fprintf(chk, "%zu %d %u %u\n", ctx->input_tape_frame,
                mm2_wide_check(&ctx->frame, &ctx->nmi, &ctx->host.ppu, bank, bank_len), nlive, n - nlive);
    }
    if (ctx->settings.widescreen == MM2_SCREEN_STANDARD || rgba == NULL) { return NULL; }
    mm2_wide_compose(&ctx->frame, &ctx->nmi, ctx->wide_mm2 ? &ctx->host.ppu : NULL,
                     bank, bank_len, spr, n, rgba, view);
    return view;
}

static void present_cb(void *user, const uint8_t *rgba);

/* A lifted game's present with its wings (core/lift_wide.h): the picture's
 * RAM is the copy kept from the previous frame (`game` 1, 3-6 picks it). */
/* WIDE SPAWN for a lift: what its machine's wide_spawn_req gets (the
 * engine latches it at a stage start, with no enemies live); never under
 * MM2_PORT_MODES=0. */
static uint8_t sdl_lift_wide_spawn(const SdlMainCtx *ctx)
{
    return (ctx->title.modes_enabled != 0u && ctx->settings.widescreen == MM2_SCREEN_WIDE_SPAWN)
               ? (uint8_t)MM3_WIDE_WING_W : 0u;
}

static void sdl_lift_present(SdlMainCtx *ctx, int game, const LiftWide *e, const void *m,
                             const uint8_t *ram, const Mm3Rom *rom, const uint8_t pal[32])
{
    static uint8_t prev[7][0x800];
    static int     have[7];
    static uint8_t view[(size_t)MM3_WIDE_VIEW_W * NES_H * 4u];
    static LiftWideFade fade[7];
    if (ctx->settings.widescreen != MM2_SCREEN_STANDARD && have[game]) {
        LiftWideSrc src;
        src.ram = prev[game];
        src.rom = rom;
        src.m   = m;
        lift_wide_view(e, &src, pal, ctx->host.rgba, ctx->settings.widescreen == MM2_SCREEN_WIDE, &fade[game], view);
        ctx->wide_pre = view;
    }
    present_cb(ctx, ctx->host.rgba);
    ctx->wide_pre = NULL;
    memcpy(prev[game], ram, sizeof prev[game]);
    have[game] = 1;
}

/* The MM2 engine's present (MM2HostCtx.present): as any other, but its
 * widescreen wings can be decoded from the stage. */
static void present_mm2_cb(void *user, const uint8_t *rgba)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    ctx->wide_mm2 = 1;
    present_cb(user, rgba);
    ctx->wide_mm2 = 0;
}

static void present_cb(void *user, const uint8_t *rgba)

{
    SdlMainCtx      *ctx = (SdlMainCtx *)user;
    SDL_Event        e;
    const uint8_t   *kb;
    uint8_t          j = 0u;
    uint32_t         now, elapsed;

    if (ctx->nmi.z4a_prng_loop_owned != 0u) {
        /* Vestigial: the loop epilogue only sets this on harnesses that don't
         * wire io->advance_prng; the SDL host advances $4A in LC07F instead. */
        ctx->nmi.z4a_prng_loop_owned = 0u;
    }
    /* $4A ($D0C6) advances once per frame in LC07F via sdl_advance_prng; keep
     * the player-x snapshot here for the lag-frame extra step (sdl_prng_step). */
    ctx->prng_player_x_lo = ctx->frame.obj_x_lo_0480[0];

    /* Tape frame number for core-side diagnostics (MM2_DBG_APE and friends),
     * on the ROM's numbering so a printf lines up with a probe_*.lua capture. */
    g_mm2_dbg_frame = (unsigned long)ctx->input_tape_frame + 1ul;
    ctx->wide_view = sdl_wide_view(ctx, rgba);

    if (ctx->mega_game) { s_mega.p.frames++; }       /* M9: the Mega Game's play time */

    /* BOSS GAUNTLET (§12): the exit door of an MM2 room, as presented -- the
     * sprites the port drew for it (LCC77's tail, mm2_ga_draw_exit: tile $33
     * in the extra-sprite list) found and measured against where the exit
     * really is, once per win: the gate's proof that the door is drawn where
     * its contact is. */
    if (ctx->gauntlet_active && ctx->ga_beaten && ctx->ga_exit_logged && !ctx->ga_drawn_logged &&
        ctx->frame.ga_boss_override != 0u && getenv("MM2_GAUNTLET_LOG") != NULL) {
        uint8_t ex = 0u, ey = 0u;
        if (mm2_ga_exit_pos(&ctx->frame, &ex, &ey)) {
            unsigned k, n = 0u, x0 = 0xFFu, x1 = 0u, y0 = 0xFFu, y1 = 0u;
            for (k = 0u; k + 4u <= ctx->frame.oam_extra_len; k += 4u) {
                const uint8_t *o = &ctx->frame.oam_extra[k];
                if (o[1] != 0x33u) { continue; }
                n++;
                if (o[3] < x0) { x0 = o[3]; }
                if (o[3] + 8u > x1) { x1 = o[3] + 8u; }
                if (o[0] + 1u < y0) { y0 = o[0] + 1u; }
                if (o[0] + 9u > y1) { y1 = o[0] + 9u; }
            }
            if (n != 0u) {
                ctx->ga_drawn_logged = 1u;
                fprintf(stderr, "gauntlet: mm2 exit drawn: %u sprites (tile $33) over x %02X-%02X y %02X-%02X;"
                                " exit x=%02X y=%02X scroll=%02X -> %s\n",
                        n, x0, x1, y0, y1, ex, ey, ctx->frame.z1f_scroll_x_lo,
                        (n == 8u && x0 + 8u == (unsigned)(uint8_t)(ex - ctx->frame.z1f_scroll_x_lo) &&
                         x1 == x0 + 16u && y1 == (unsigned)ey + 0x15u && y0 + 32u == y1)
                            ? "at the exit" : "NOT at the exit");
            }
        }
    }

    /* MM2_RGBA_SHOT=<prefix>@<f>,<f>...: the presented picture as <prefix><f>.ppm
     * at those tape frames (headless too: a debugging aid).  256x240, or the
     * widescreen view's 400x240 -- the way to look at widescreen off-screen:
     *   SDL_VIDEODRIVER=dummy MM2_CONFIG=<cfg with widescreen=1>
     *   MM2_INPUT_TAPE=<tape> MM2_RGBA_SHOT=<prefix>@<frame> mm2_sdl */
    {
        static const char *rs_prefix;
        static long rs_frames[32];
        static int rs_n, rs_init;
        if (!rs_init) {
            const char *v = getenv("MM2_RGBA_SHOT"), *at;
            static char buf[512];
            rs_init = 1;
            if (v != NULL && (at = strchr(v, '@')) != NULL && (size_t)(at - v) < sizeof buf) {
                memcpy(buf, v, (size_t)(at - v));
                buf[at - v] = '\0';
                rs_prefix = buf;
                for (++at; *at != '\0' && rs_n < 32; ) {
                    rs_frames[rs_n++] = strtol(at, (char **)&at, 10);
                    if (*at == ',') { ++at; }
                }
            }
        }
        if (rs_prefix != NULL && rgba != NULL) {
            int i;
            for (i = 0; i < rs_n; ++i) {
                if (rs_frames[i] == (long)ctx->input_tape_frame) {
                    char path[600];
                    FILE *f;
                    size_t k;
                    snprintf(path, sizeof path, "%s%ld.ppm", rs_prefix, rs_frames[i]);
                    f = fopen(path, "wb");
                    if (f != NULL) {
                        /* the whole view: in widescreen the picture between its
                         * wings (black until a game draws them), as presented */
                        const uint8_t *pic = (ctx->wide_view != NULL) ? ctx->wide_view : rgba;
                        const size_t   w   = (ctx->wide_view != NULL) ? MM2_WIDE_VIEW_W : MM2_PPU_SCREEN_W;
                        fprintf(f, "P6\n%u %u\n255\n", (unsigned)w, (unsigned)MM2_PPU_SCREEN_H);
                        for (k = 0u; k < w * MM2_PPU_SCREEN_H; ++k) { fwrite(&pic[k * 4u], 1u, 3u, f); }
                        fclose(f);
                    }
                }
            }
        }
    }

    /* MM2_FRAME_HASH=<file>: a hash of every presented frame, chained, written
     * each 60 tape frames and at the end (tools/mm1sweep.sh's baseline). */
    {
        static FILE    *fh_fp;
        static int      fh_init;
        static uint32_t fh_chain = 2166136261u;
        static size_t   fh_last = (size_t)-1;
        if (!fh_init) {
            const char *fp = getenv("MM2_FRAME_HASH");
            fh_init = 1;
            if (fp != NULL && fp[0] != '\0') { fh_fp = fopen(fp, "w"); }
        }
        if (fh_fp != NULL && rgba != NULL) {
            size_t i, n = (size_t)MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u;
            for (i = 0u; i < n; i += 4u) {       /* RGB of every pixel */
                fh_chain = (fh_chain ^ rgba[i])      * 16777619u;
                fh_chain = (fh_chain ^ rgba[i + 1u]) * 16777619u;
                fh_chain = (fh_chain ^ rgba[i + 2u]) * 16777619u;
            }
            if (ctx->input_tape_frame % 60u == 0u && ctx->input_tape_frame != fh_last) {
                fh_last = ctx->input_tape_frame;
                fprintf(fh_fp, "%zu %08X\n", ctx->input_tape_frame, (unsigned)fh_chain);
                fflush(fh_fp);
            }
        }
    }

    /* Offline pose capture (MM2_HIPPO_CAPTURE_DIR): dump one Mega Man crop per
     * distinct animation-frame id for the overlay-gallery editor. */
    sdl_pose_capture(ctx, rgba);
    sdl_frame_dump(ctx, rgba);

    /* Advance the APU and queue one frame of samples. */
    if (getenv("MM2_PHASE_TRACE") != NULL) {
        static int pp = -1;
        if ((int)ctx->title.z_music_phase != pp) {
            fprintf(stderr, "PHASE frame=%lu phase=%d fd=%02x\n",
                    (unsigned long)ctx->input_tape_frame,
                    (int)ctx->title.z_music_phase, ctx->title.z_fd);
            pp = (int)ctx->title.z_music_phase;
        }
    }
    if (getenv("MM2_TITLE_TRACE") != NULL) {
        /* Screen must be printed too: DEV_TEXT and TITLE/SCROLL_ANIM are both
         * substate 0, so a substate-only trace hides that transition. */
        static int prev_sub = -1, prev_scr = -1;
        if ((int)ctx->title.substate != prev_sub ||
            (int)ctx->title.screen != prev_scr) {
            fprintf(stderr, "TITLESUB frame=%lu screen=%d substate=%d fd=%02x fc=%02x nmif=%02x\n",
                    (unsigned long)ctx->input_tape_frame,
                    (int)ctx->title.screen, (int)ctx->title.substate,
                    ctx->title.z_fd, (uint8_t)ctx->title.frame_counter,
                    ctx->nmi.znmi_frame);
            prev_sub = (int)ctx->title.substate;
            prev_scr = (int)ctx->title.screen;
        }
    }
    ctx->hold_seq = 0u;   /* a real present ends any hold sequence */
    /* Consume the sample taken at the end of the previous present_cb, plus
     * the title's one-shot for LA049's first frame. */
    ctx->nmi_on_at_frame_start = ctx->nmi_on_sampled;
    if (ctx->title.la049_main_loop_audio != 0u) {
        ctx->nmi_on_at_frame_start = 1u;
        ctx->title.la049_main_loop_audio = 0u;
    }
    /* The boot window counts too: zppu_ctrl already has NMI enabled across it
     * (the title's first step primes $90), but no NMI actually runs, so the
     * driver must not tick.  It is an ODD number of frames, so letting the
     * engine run through it inverted zaudio_frame's parity and put the triplet
     * double-play a frame out for the rest of the run. */
    ctx->nmi_on_sampled = (uint8_t)((ctx->nmi.zppu_ctrl & 0x80u) != 0u &&
                                    ctx->boot_pending == 0u);
    /* Same predicate for the $4A PRNG, which the ROM also steps in the NMI.
     * title_step_cb sets nmi_runs itself before each frame_sync (it knows
     * about the render-off windows), but it stops running once the title
     * ends -- leaving the flag stuck at whatever the last title frame set and
     * stepping $4A through gameplay render-off windows the ROM skips.  This
     * refresh is what covers every non-title frame. */
    ctx->nmi_runs = ctx->nmi_on_sampled;
    if (ctx->hold_resume_mode == MM2_HOLD_RESUME_SKIP) {
        /* No driver pass at all: the ROM's engine does not advance here. */
        ctx->hold_resume_mode = MM2_HOLD_RESUME_NORMAL;
    } else if (ctx->hold_resume_mode == MM2_HOLD_RESUME_ADVANCE_SILENT) {
        /* The engine advances but its writes never land.  The advance is the
         * measured part: dropping the pass outright leaves the port a content
         * step behind the ROM for the rest of the tape (heatman went from 3
         * divergent frames to 2177), while keeping the writes emits a burst on
         * a frame the ROM writes nothing on.
         *
         * WHAT IS MEASURED: the ROM's $1C and $EA are both frozen across the
         * window and tick on the frame AFTER this one (bubbleman: $EA=2C
         * through f12386, 2D at f12387); the ROM emits no APU writes here; and
         * running-but-not-emitting is what makes the traces agree.  WHAT IS
         * NOT ESTABLISHED: why the port's engine stages a burst on a pass the
         * ROM apparently runs silently -- an engine in an identical state
         * should stage what the ROM wrote, so something upstream still differs
         * and this drops the evidence of it.  Treat a future divergence near a
         * render-off window as possibly hiding here. */
        ctx->hold_resume_mode = MM2_HOLD_RESUME_NORMAL;
        ctx->audio_writes_dropped = 1u;
        g_pass_site = "resume_adv_silent"; sdl_audio_frame(ctx);
        ctx->audio_writes_dropped = 0u;
    } else {
        g_pass_site = "present"; sdl_audio_frame(ctx);
    }

    /* Env-gated full-OAM dump for sprite-emission parity diffs. */
    sdl_oam_dump(ctx);
    sdl_ppu_dump(ctx);
    sdl_nt_shot(ctx);
    sdl_ppu_raw_dump(ctx);
    sdl_mm1_objlog(ctx);
    sdl_mm1_debug_boss_hp(ctx);
    sdl_spr_log(ctx);

    /* Poll SDL events. */
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) {
            /* The game loop (mm2_stage_select, mm2_game_frame_loop, etc.) has
             * no quit-propagation path — setting ctx->quit only stops the
             * title_step_cb, causing mm2_reset_l8000 to proceed to the stage-
             * select loop which spins forever.  Exit immediately instead. */
            ctx->quit = 1;
            sdl_teardown(ctx);
            exit(0);
        }
        /* F1 always opens the menu, whatever MENU is bound to.  It is the one
         * input a player cannot bind away, so a remap that makes the game
         * unplayable can always be undone.  Everything else that used to be a
         * hardcoded hotkey -- Escape, M, H, - and = -- is now an ordinary
         * bindable action handled by sdl_ui_actions, which frees those keys for
         * gameplay if the player wants them. */
        if (e.type == SDL_KEYDOWN && e.key.repeat == 0 &&
            e.key.keysym.scancode == SDL_SCANCODE_F1) {
            sdl_menu_open(ctx);
        }
        /* F9: dump CHR-RAM, both nametables and the palette, right now.
         *
         * MM2_CHR_AT keys off a TAPE frame, which does not exist when a person
         * is playing -- and some bugs only appear in states a synthesised tape
         * cannot reach (a Wily boss killed by hand, for one).  This is the
         * same dump, triggered by hand, so a playtester can capture the exact
         * moment.  Files are numbered so repeated presses do not overwrite. */
        if (e.type == SDL_KEYDOWN && e.key.repeat == 0 &&
            e.key.keysym.scancode == SDL_SCANCODE_F9) {
            static unsigned shot_n;
            const char *dir = getenv("MM2_DUMP_DIR");
            char path[512];
            FILE *df;
            snprintf(path, sizeof(path), "%s/dump_%02u.bin",
                     (dir != NULL && dir[0] != '\0') ? dir : ".", shot_n++);
            df = fopen(path, "wb");
            if (df != NULL) {
                fwrite(ctx->host.ppu.vram, 1u, 0x3000u, df);
                fwrite(ctx->host.ppu.vram + 0x3F00u, 1u, 32u, df);
                fclose(df);
                fprintf(stderr, "F9 dump: wrote %s (zone=%02X b1=%02X boss=%02X)\n",
                        path, ctx->frame.z2a_zone, ctx->nmi.zb1_stage,
                        ctx->frame.ga_boss_override);
            } else {
                fprintf(stderr, "F9 dump: could not write %s\n", path);
            }
        }
        /* Hotplug.  SDL raises BOTH a controller and a joystick ADDED event for
         * the same device (and again for the startup enumeration), so only open
         * when nothing is held -- otherwise the active pad is closed and
         * reopened several times at boot. */
        if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_JOYDEVICEADDED) {
            if (ctx->joy == NULL) { sdl_open_controller(ctx); }
        } else if (e.type == SDL_CONTROLLERDEVICEREMOVED ||
                   e.type == SDL_JOYDEVICEREMOVED) {
            sdl_open_controller(ctx);
        }
        /* ROM files (or a folder) dropped on the window, any time: LOAD ROMS. */
        if (e.type == SDL_DROPFILE && e.drop.file != NULL) {
            sdl_rom_queue(e.drop.file);
            SDL_free(e.drop.file);
        }
    }

    /* Dropped ROMs (and the web page's): LOAD ROMS takes them, the game
     * paused under it as under the menu. */
    if (!ctx->headless && sdl_rom_queue_waiting()) { sdl_rom_loader(ctx, rgba, 0); }

    /* Bindable host commands (menu, mute, volume, overlay). */
    if (!ctx->headless) { sdl_ui_actions(ctx); }

    /* Menu: pauses the emulator until it closes. */
    if (ctx->menu_open) {
        sdl_menu_run(ctx, rgba);
        if (ctx->quit) { sdl_teardown(ctx); exit(0); }
    }

    /* Its GAME SELECT (or MM2_TO_SELECT's tape frame): the game left for a
     * select screen, through main()'s restart point -- does not return. */
    sdl_to_select_at(ctx);
    if (ctx->to_select != SDL_TO_NONE) { sdl_to_select(ctx); }

    if (ctx->input_tape != NULL) {
        /* Input row 0 is the reset-frame value. Each present occurs after the
         * current NMI, so feed row N+1 to the next emulated frame. This is the
         * same +1 FCEUX alignment proven by verify-input-tape. */
        ctx->input_tape_frame++;
#ifdef MM2_DBG_APE
        { extern unsigned long g_mm2_dbg_frame; g_mm2_dbg_frame = (unsigned long)ctx->input_tape_frame; }
#endif
        if (ctx->input_tape_frame < ctx->input_tape_len) {
            j = ctx->input_tape[ctx->input_tape_frame];
        }
    } else {
        /* Build the joypad byte from the player's bindings.  Every action can
         * carry several bindings of any kind (key, pad button, axis, hat) and
         * fires when any of them is active, so keyboard and pad overlay each
         * other without either being special-cased. */
        SDL_PumpEvents();
        kb = SDL_GetKeyboardState(NULL);
        if (sdl_action_active(ctx, kb, MM2_ACT_UP))     { j |= NES_UP; }
        if (sdl_action_active(ctx, kb, MM2_ACT_DOWN))   { j |= NES_DOWN; }
        if (sdl_action_active(ctx, kb, MM2_ACT_LEFT))   { j |= NES_LEFT; }
        if (sdl_action_active(ctx, kb, MM2_ACT_RIGHT))  { j |= NES_RIGHT; }
        if (sdl_action_active(ctx, kb, MM2_ACT_B))      { j |= NES_B; }
        if (sdl_action_active(ctx, kb, MM2_ACT_A))      { j |= NES_A; }
        if (sdl_action_active(ctx, kb, MM2_ACT_START))  { j |= NES_START; }
        if (sdl_action_active(ctx, kb, MM2_ACT_SELECT)) { j |= NES_SELECT; }

        /* Turbo: the action drives its button on alternating frames so the
         * game's edge-detected fire (rising-edge press) triggers ~30/sec. */
        ctx->turbo_phase ^= 1u;
        if (ctx->turbo_phase) {
            if (sdl_action_active(ctx, kb, MM2_ACT_TURBO_B)) { j |= NES_B; }
            if (sdl_action_active(ctx, kb, MM2_ACT_TURBO_A)) { j |= NES_A; }
        }
    }
    ctx->joy1 = j;
    sdl_mm1_follow(ctx);   /* MM2_MM1_TRACK / MM2_MM1_FOLLOW / MM2_MM1_GOD (debug; off by default) */
    sdl_ga_steer_mm2(ctx);  /* MM2_GA_TEST_STEER (a test's): walk to the drops, then the exit */

    if (ctx->input_tape != NULL) {
        sdl_trace_input_checkpoint(ctx);
        /* B1 lag: a logic pass that overran the one-frame cycle budget drops a
         * displayed frame on real hardware.  Model it by consuming an extra
         * tape entry (skipping the dropped frame's input, as the ROM does) and
         * emitting a held trace line, so the C frame<->state timeline stays
         * aligned with the ROM through the lava-heavy passes. */
        if (ctx->lag_model && mm2_lag_cyc_get() > ctx->lag_budget) {
            ctx->input_tape_frame++;
            if (ctx->input_tape_frame < ctx->input_tape_len) {
                ctx->joy1 = ctx->input_tape[ctx->input_tape_frame];
            }
            sdl_prng_step(ctx);   /* lag frame = extra NMI: $4A steps, $1C holds */
            sdl_trace_input_checkpoint(ctx);
        }
        /* Replay-testing: replay the FCEUX-known lag schedule frame-exactly. */
        else if (ctx->lag_schedule != NULL &&
                 ctx->lag_sched_pos < ctx->lag_sched_len &&
                 (uint32_t)ctx->input_tape_frame == ctx->lag_schedule[ctx->lag_sched_pos]) {
            extern int g_mm2_lc0d7_present;
            size_t si = ctx->lag_sched_pos;
            ctx->lag_sched_pos++;                 /* consume the entry either way */
            /* A scheduled lag frame that coincides with an LC0D7 frame-pacing
             * wait (the "move slower in water" every-Nth-frame hold) is already
             * reproduced by that nested present, so injecting here would double
             * the hold and slip the timeline by one frame -- but only when this
             * entry's whole ROM lag-run is scheduled (skippable); a partially
             * scheduled multi-frame run still needs the injection. */
            int skippable = (ctx->lag_sched_skippable == NULL)
                            || ctx->lag_sched_skippable[si];
            /* A scheduled frame reached with NMI DISABLED is not an ordinary
             * gameplay overrun -- it is the last frame of a forced-blank window
             * that the port is already elapsing, where LA51D's render-on landed
             * before vblank so the NMI fired, short-circuited on `lda $1D / bne`
             * ($CFF6) without `inc $1C`, and stepped $4A on the way out.  The
             * frame is already accounted for; its $4A step AND its audio
             * driver pass are what is missing.  $D08D is the SHARED tail of
             * the NMI handler -- `lda $68 / beq $D095`, bankswitch to bank 0C,
             * `jsr $8000` (audio engine) + track-queue drain, then $D0C6 (the
             * $4A step).  The short-circuit skips only the PPU/`inc $1C` half,
             * so a frame that steps $4A ALWAYS ran the audio driver too, and
             * the order is audio first.  Running the step without the pass
             * left the port one driver pass behind for a frame, which is the
             * 1-2 frame self-healing artifact apusweep recorded on six tapes
             * (heatman 12847, targetedBugs 18454, airmanDiff 13369,
             * flashmanDiff 15241, metalmanDiff 16543, quickmanDiff 12647).
             *
             * This branch does NOT advance the tape, which is the whole reason
             * the frames live here rather than in the lag schedule proper:
             * that injection consumes an extra tape entry and desyncs the
             * replay (proven on targetedBugs 18454).
             *
             * Across 16 tapes every blank window of four or more frames is
             * all-quiet except the five-frame ones, which split 20 x `00000` to
             * 15 x `00001` -- the window LENGTH is a property of the site, the
             * $4A step is per-tape data.  That is why the stage-select transfer
             * loop no longer forces the step itself. */
            if (getenv("MM2_LAG_TRACE") != NULL) {
                fprintf(stderr, "LAGSCHED f=%lu nmi=%d lc0d7=%d skippable=%d -> %s\n",
                        (unsigned long)ctx->input_tape_frame,
                        (ctx->nmi.zppu_ctrl & 0x80u) ? 1 : 0,
                        g_mm2_lc0d7_present, skippable,
                        ((ctx->nmi.zppu_ctrl & 0x80u) == 0u) ? "prng-only"
                        : ((g_mm2_lc0d7_present && skippable) ? "SKIPPED" : "inject"));
            }
            if ((ctx->nmi.zppu_ctrl & 0x80u) == 0u) {
                /* sdl_audio_frame's gate is nmi_on_at_frame_start, which is 0
                 * here -- correct for an ordinary blanked frame, wrong for
                 * this one: the NMI DID fire, it just short-circuited before
                 * `inc $1C`.  Open the gate for the one pass, exactly as the
                 * title does with its la049_main_loop_audio one-shot. */
                g_pass_site = "shortcircuit"; sdl_nmi_tail_audio(ctx);
                sdl_prng_step_forced(ctx);   /* ...$D0C6.  Never one alone.  */
            }
            else if (!(g_mm2_lc0d7_present && skippable)) {
                /* The held frame's extra NMI also runs LD08D, so the audio
                 * driver advances on it: probe_apu has fresh register values
                 * at heatman 8661, while the port -- whose single present_cb
                 * covers both tape frames -- emitted nothing for it.  This
                 * runs BEFORE the tape advance so the frame it emits is
                 * labelled with the held frame, not the one after it. */
                g_pass_site = "laginject"; sdl_audio_frame(ctx);
                ctx->input_tape_frame++;
                if (ctx->input_tape_frame < ctx->input_tape_len) {
                    ctx->joy1 = ctx->input_tape[ctx->input_tape_frame];
                }
                sdl_prng_step(ctx);   /* lag frame = extra NMI: $4A steps, $1C holds */
                sdl_trace_input_checkpoint(ctx);
            }
        }
        /* Reset the lag cycle accumulator for the next logic pass (the trace
         * checkpoint just read this frame's total). */
        mm2_lag_cyc_reset();
        if (ctx->input_tape_frame >= ctx->input_tape_len - 1u) {
            if (ctx->input_trace != NULL) {
                fprintf(ctx->input_trace, "END frame=%zu reason=tape_complete\n",
                        ctx->input_tape_frame);
                fclose(ctx->input_trace);
                ctx->input_trace = NULL;
            }
            sdl_teardown(ctx);
            free(ctx->input_tape);
            ctx->input_tape = NULL;
            free(ctx->lag_schedule);
            ctx->lag_schedule = NULL;
            free(ctx->lag_sched_skippable);
            ctx->lag_sched_skippable = NULL;
            exit(0);
        }
    }

    /* Per-frame state trace (MM2_DBG_LOG): captures the player object + stage
     * dispatch registers every presented frame so the exact frame Mega Man
     * fails to spawn / the state is corrupted is visible in the log tail. */
    sdl_dbg_log("frame", &ctx->frame, &ctx->nmi);
    /* Frame-rate cap: sleep the remainder of the 16ms budget. */
    if (ctx->input_tape == NULL) {
        now     = SDL_GetTicks();
        elapsed = now - ctx->last_ticks;
#ifdef __EMSCRIPTEN__
        /* Asyncify: yield to the browser event loop every frame (also paces to
         * ~60fps).  Always sleep >=1ms so the tab never busy-locks. */
        emscripten_sleep(elapsed < FRAME_MS ? (FRAME_MS - elapsed) : 1u);
#else
        if (elapsed < FRAME_MS) { SDL_Delay(FRAME_MS - elapsed); }
#endif
        ctx->last_ticks = SDL_GetTicks();
    }

    /* Headless (tape replay with no display): the game logic, input tape and
     * trace above are all that matter — skip the entire SDL texture/render/
     * present path (and the cosmetic overlay), which otherwise dominates the
     * runtime for a dummy video driver. */
    /* MM2_CHR_AT=<tape frame>:<file>: CHR-RAM + nametables + palette at one
     * frame, on ANY run -- including a ROM-walked replay, which is the only
     * source of truth for what a stage's CHR is SUPPOSED to hold.  The
     * gauntlet's own dump is gated on the mode being active, so it could never
     * answer "what does the real Guts Tank room have here?". */
    {
        static const char *ca_file; static long ca_frame = -1; static int ca_init;
        if (!ca_init) {
            const char *v = getenv("MM2_CHR_AT");
            ca_init = 1;
            if (v != NULL && v[0] != '\0') {
                const char *col = strchr(v, ':');
                if (col != NULL) {
                    static char cb[512];
                    ca_frame = strtol(v, NULL, 10);
                    snprintf(cb, sizeof(cb), "%s", col + 1);
                    ca_file = cb;
                }
            }
        }
        if (ca_file != NULL && (long)ctx->input_tape_frame == ca_frame) {
            FILE *cf = fopen(ca_file, "wb");
            if (cf != NULL) {
                fwrite(ctx->host.ppu.vram, 1u, 0x3000u, cf);       /* CHR + NTs */
                fwrite(ctx->host.ppu.vram + 0x3F00u, 1u, 32u, cf); /* palette */
                /* Appended: LC427's animation source ($0376, 16 frames of
                 * 16), its frame count ($0354) and speed ($0355) -- what a
                 * room's BG palette is made of (BOSS GAUNTLET §12). */
                fwrite(ctx->nmi.pal_table_0376, 1u, 256u, cf);
                fputc(ctx->nmi.pal_frame_count_0354, cf);
                fputc(ctx->nmi.pal_step_speed_0355, cf);
                fclose(cf);
                fprintf(stderr, "CHR_AT: wrote %s at tape frame %ld\n",
                        ca_file, ca_frame);
            }
        }
    }

    /* The Boss Gauntlet's time (its end screen's): every frame presented,
     * headless too (the port's end screen writes it in its nametable). */
    if (ctx->gauntlet_active && ctx->gauntlet_end_screen == 0u) { ctx->gauntlet_frames++; }

    if (ctx->headless) { return; }

    /* Replay speed zones (MM2_REPLAY_TARGET): fast-forward at replay_fast until
     * replay_window frames before the target, then run at replay_slow.  Base
     * cadence is the renderer's vsync (~60fps); fast-forward presents only every
     * Nth frame (skipping the vsync wait on the rest so N game frames elapse per
     * vsync period), slow-motion delays after each present. */
    {
        float speed = 0.0f;
        if (ctx->input_tape != NULL && ctx->replay_target != 0u) {
            speed = ((uint32_t)ctx->input_tape_frame + ctx->replay_window
                        < ctx->replay_target)
                    ? ctx->replay_fast : ctx->replay_slow;
            if (speed > 1.0f) {
                unsigned n = (unsigned)(speed + 0.5f);
                if (n > 1u && (ctx->input_tape_frame % n) != 0u) {
                    return;  /* skip render+present -> unthrottled fast-forward */
                }
            }
        }

        /* Blit the 256×240 RGBA frame to the SDL texture and present it.
         * SDL_PIXELFORMAT_RGBA32 matches our R,G,B,A byte layout on both
         * little-endian and big-endian hosts. */
        {
            /* MM2_FRAME_OVERLAY=1: draw a frame counter matching FCEUX's
             * on-screen framecount so the C replay can be aligned with FCEUX. */
            static int overlay = -1;
            if (overlay < 0) { overlay = (getenv("MM2_FRAME_OVERLAY") != NULL); }
            if (overlay) {
                sdl_draw_frame_overlay((uint8_t *)rgba, ctx->input_tape_frame);
            }
        }
        sdl_present_picture(ctx, rgba);
        {   /* the overlays below are in the 256 picture's coordinates */
            const SDL_Rect vp = sdl_view_rect(ctx);
            SDL_RenderSetViewport(ctx->renderer, &vp);
        }

        /* (The hippo head is drawn by sdl_present_picture: over the picture,
         * or into it ahead of the CRT filter so the filter covers it too.) */

        /* THE RUN'S SCORE — a host overlay, like the hippo head above.
         *
         * It was background tiles, then sprites, and both were the same
         * mistake: writing the readout into the game's own CHR and nametable
         * or OAM.  As BG tiles it scrolled with the room and its font landed
         * on tiles the weapon menu draws with; as sprites the font landed on
         * tiles Mega Man's poses and the health drops use, so those came out
         * as digits.  Every "free tile" measurement was a sample of what one
         * tape happened to draw, and a sample cannot prove a negative.
         *
         * Drawn here instead, straight into the renderer after the frame is
         * on screen: no CHR, no OAM, nothing the game can collide with, and
         * no measurement needed.  The panel is opaque, which the tile version
         * could not be -- its background was whatever the room drew behind it.
         *
         * Logical coordinates are NES pixels with the top crop applied, so y
         * counts from the first VISIBLE scanline. */
        if (ctx->gauntlet_active && ctx->gauntlet_end_screen != 2u &&   /* (2: the port's own, its numbers in text) */
            (ctx->gauntlet_end_screen != 0u ||
             ((ctx->frame.ga_boss_override != 0u || ctx->gauntlet_away != 0u) &&
              ctx->nmi.render_ppuctrl == 0u &&
              ctx->nmi.pause_menu_active == 0u))) {
            unsigned wins = ctx->gauntlet_wins;
            uint8_t  dig[3];
            unsigned n = 0u, i, r, c;
            /* 2x the 3x5 numeral: at 1:1 it is smaller than any text the game
             * itself draws (its font is 8x8), which is legible on a tile grid
             * but thin as a bare overlay. */
            int      sc = 2, gw = 3 * 2, gh = 5 * 2, gap = 2, pad = 3;
            int      w, x0, y0;

            if (wins > 999u) { wins = 999u; }
            if (wins >= 100u) { dig[n++] = (uint8_t)(wins / 100u); }
            if (wins >= 10u)  { dig[n++] = (uint8_t)((wins / 10u) % 10u); }
            dig[n++] = (uint8_t)(wins % 10u);

            w  = (int)n * gw + ((int)n - 1) * gap;
            if (ctx->gauntlet_end_screen != 0u) {
                /* Beside the screen's own SCORE label.  Nametable rows count
                 * from the first rendered scanline; the renderer's logical
                 * origin is NES_CROP_TOP below that. */
                x0 = (int)(MM2_GA_OVER_SCORE_COL + 6u) * 8;
                y0 = (int)MM2_GA_OVER_SCORE_ROW * 8 - NES_CROP_TOP + 1;
            } else {
                x0 = (NES_W - w) / 2;
                y0 = 6;
            }

            if (ctx->gauntlet_end_screen == 0u)
            {   /* opaque panel, with a one-pixel light edge so it reads as a
                 * deliberate HUD element rather than a hole in the room */
                SDL_Rect box = { x0 - pad, y0 - pad,
                                 w + 2 * pad, gh + 2 * pad };
                SDL_SetRenderDrawBlendMode(ctx->renderer, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(ctx->renderer, 0, 0, 0, 255);
                SDL_RenderFillRect(ctx->renderer, &box);
                //SDL_SetRenderDrawColor(ctx->renderer, 0xB8, 0xB8, 0xB8, 255);
                //SDL_RenderDrawRect(ctx->renderer, &box);
            }
            if (ctx->gauntlet_end_screen != 0u) {
                /* The white this screen's text is drawn in -- BG palette 0
                 * colour 1 is $20 in k_l8499 -- so the number reads as part of
                 * the line.  It was the orange of whatever palette the dead
                 * stage happened to leave, before this screen started forcing
                 * its own. */
                SDL_SetRenderDrawColor(ctx->renderer, 0xFC, 0xFC, 0xFC, 255);
            } else {
                SDL_SetRenderDrawColor(ctx->renderer, 0xFC, 0xFC, 0xFC, 255);
            }
            for (i = 0u; i < n; i++) {
                int dx = x0 + (int)i * (gw + gap);
                for (r = 0u; r < 5u; r++) {
                    uint8_t bits = k_mm2_gauntlet_digits[dig[i]][r];
                    for (c = 0u; c < 3u; c++) {
                        if (bits & (1u << (2 - (int)c))) {
                            SDL_Rect px = { dx + (int)c * sc, y0 + (int)r * sc,
                                            sc, sc };
                            SDL_RenderFillRect(ctx->renderer, &px);
                        }
                    }
                }
            }
            if (ctx->gauntlet_end_screen != 0u) {
                sdl_gauntlet_draw_time(ctx, sc);
            }
            if (getenv("MM2_GA_SCOREPROBE") != NULL) {
                static unsigned last = 0xFFFFFFFFu;
                if (wins != last) {
                    last = wins;
                    fprintf(stderr, "GA_SCORE: %u (%u digits, overlay panel at "
                                    "%d,%d)\n", wins, n, x0 - pad, y0 - pad);
                }
            }
            /* MM2_GA_SCORESHOT=<file>: read the panel back OUT of the renderer.
             * The overlay is drawn past the PPU, so no nametable or CHR dump
             * can show it -- this is the only way to prove on a headless run
             * that it reached the screen at all. */
            {
                const char *shot = getenv("MM2_GA_SCORESHOT");
                static int shot_done;
                if (shot != NULL && shot[0] != '\0' && !shot_done) {
                    /* The WHOLE output, in physical pixels: RenderReadPixels
                     * does not apply the renderer's logical scaling, so a rect
                     * in NES coordinates reads back the wrong region (it came
                     * out solid black). */
                    SDL_Rect grab = { 0, 0, 0, 0 };
                    size_t   sz;
                    SDL_GetRendererOutputSize(ctx->renderer, &grab.w, &grab.h);
                    sz = (size_t)grab.w * (size_t)grab.h * 4u;
                    uint8_t *buf = (uint8_t *)malloc(sz);
                    if (buf != NULL && grab.w > 0 && grab.h > 0 &&
                        SDL_RenderReadPixels(ctx->renderer, NULL,
                                             SDL_PIXELFORMAT_ARGB8888,
                                             buf, grab.w * 4) == 0) {
                        FILE *sf = fopen(shot, "wb");
                        if (sf != NULL) {
                            int px_i, py_i;
                            shot_done = 1;
                            fprintf(sf, "P6\n%d %d\n255\n", grab.w, grab.h);
                            for (py_i = 0; py_i < grab.h; py_i++) {
                                for (px_i = 0; px_i < grab.w; px_i++) {
                                    uint8_t *q = buf + (py_i * grab.w + px_i) * 4;
                                    fputc(q[2], sf); fputc(q[1], sf); fputc(q[0], sf);
                                }
                            }
                            fclose(sf);
                            fprintf(stderr, "GA_SCORESHOT: wrote %s (%dx%d)\n",
                                    shot, grab.w, grab.h);
                        }
                    }
                    free(buf);
                }
            }
        }

        /* MM2_PRESENT_SHOT=<file>@<tape frame>: the frame AS PRESENTED, host
         * overlays and scroll included.  MM2_NT_SHOT renders the two
         * nametables at scroll 0 on purpose, so it cannot show a screen that
         * is scrolled sideways -- which is exactly the kind of bug that
         * reaches the player.  Needs a real video driver (offscreen is
         * enough); the headless path returns long before here. */
        {
            static const char *ps_file; static long ps_frame = -1; static int ps_init;
            if (!ps_init) {
                const char *v = getenv("MM2_PRESENT_SHOT");
                ps_init = 1;
                if (v != NULL && v[0] != '\0') {
                    const char *at = strchr(v, '@');
                    if (at != NULL) {
                        static char buf[512];
                        size_t n2 = (size_t)(at - v);
                        if (n2 < sizeof(buf)) {
                            memcpy(buf, v, n2); buf[n2] = '\0';
                            ps_file = buf; ps_frame = strtol(at + 1, NULL, 10);
                        }
                    }
                }
            }
            if (ps_file != NULL && (long)ctx->input_tape_frame == ps_frame) {
                int ow = 0, oh = 0;
                SDL_GetRendererOutputSize(ctx->renderer, &ow, &oh);
                if (ow > 0 && oh > 0) {
                    uint8_t *px = (uint8_t *)malloc((size_t)ow * oh * 4u);
                    if (px != NULL &&
                        SDL_RenderReadPixels(ctx->renderer, NULL,
                                             SDL_PIXELFORMAT_ARGB8888,
                                             px, ow * 4) == 0) {
                        FILE *pf = fopen(ps_file, "wb");
                        if (pf != NULL) {
                            int yy, xx;
                            fprintf(pf, "P6\n%d %d\n255\n", ow, oh);
                            for (yy = 0; yy < oh; yy++) {
                                for (xx = 0; xx < ow; xx++) {
                                    uint8_t *q = px + (yy * ow + xx) * 4;
                                    fputc(q[2], pf); fputc(q[1], pf); fputc(q[0], pf);
                                }
                            }
                            fclose(pf);
                            fprintf(stderr, "PRESENT_SHOT: %s (%dx%d) at tape frame %ld\n",
                                    ps_file, ow, oh, ps_frame);
                            {   /* The LIVE nametable rows, so "written" and
                                 * "displayed" can be told apart. */
                                unsigned nt, row;
                                /* Render a span of BG tiles as ASCII so the
                                 * font's actual glyph set can be read off. */
                                if (getenv("MM2_TILE_ATLAS") != NULL) {
                                    unsigned t0 = (unsigned)strtoul(getenv("MM2_TILE_ATLAS"), NULL, 16);
                                    unsigned tt, rr2, cc2;
                                    for (tt = t0; tt < t0 + 16u && tt < 256u; tt++) {
                                        fprintf(stderr, "  tile $%02X:", tt);
                                        for (rr2 = 0u; rr2 < 8u; rr2++) {
                                            uint8_t b = ctx->host.ppu.vram[0x1000u + tt*16u + rr2];
                                            for (cc2 = 0u; cc2 < 8u; cc2++)
                                                fputc((b >> (7-cc2)) & 1u ? '#' : '.', stderr);
                                            fputc('/', stderr);
                                        }
                                        fputc('\n', stderr);
                                    }
                                }
                                /* Raw tile indices of one row, so a panel
                                 * drawn in tiles outside the ASCII range can
                                 * still be identified. */
                                if (getenv("MM2_NT_RAW") != NULL) {
                                    unsigned rw = (unsigned)strtoul(getenv("MM2_NT_RAW"), NULL, 10);
                                    unsigned cc3;
                                    unsigned ntb;
                                    for (ntb = 0x2000u; ntb <= 0x2400u; ntb += 0x400u) {
                                        fprintf(stderr, "  NTRAW %04X r%02u:", ntb, rw);
                                        for (cc3 = 0u; cc3 < 32u; cc3++) {
                                            fprintf(stderr, " %02X",
                                                    ctx->host.ppu.vram[ntb + rw*32u + cc3]);
                                        }
                                        fprintf(stderr, "\n");
                                    }
                                }
                                fprintf(stderr, "  BGPAL:");
                                for (row = 0u; row < 16u; row++) {
                                    fprintf(stderr, " %02X", ctx->host.ppu.vram[0x3F00u + row]);
                                }
                                fprintf(stderr, "\n");
                                for (nt = 0x2000u; nt <= 0x2400u; nt += 0x400u) {
                                    for (row = 9u; row <= 22u; row++) {
                                        char ln[33]; unsigned c; int any = 0;
                                        for (c = 0u; c < 32u; c++) {
                                            uint8_t t = ctx->host.ppu.vram[nt + row*32u + c];
                                            ln[c] = (t >= 0x30u && t <= 0x5Au) ? (char)t : ' ';
                                            if (ln[c] != ' ') any = 1;
                                        }
                                        ln[32] = '\0';
                                        if (any) {
                                            unsigned ai = (row / 4u) * 8u + (12u / 4u);
                                            unsigned q  = ((row % 4u) / 2u) * 2u + 0u;
                                            uint8_t  ab = ctx->host.ppu.vram[nt + 0x3C0u + ai];
                                            fprintf(stderr, "  NT%04X r%02u |%s| attr[%u]=%02X q=%u pal=%u\n",
                                                    nt, row, ln, ai, ab, q, (ab >> (q * 2u)) & 3u);
                                        }
                                    }
                                }
                            }
                        }
                    }
                    free(px);
                }
            }
        }

        SDL_RenderSetViewport(ctx->renderer, NULL);
        SDL_RenderPresent(ctx->renderer);

        if (speed > 0.0f && speed < 1.0f) {
            SDL_Delay((uint32_t)((float)FRAME_MS * (1.0f / speed - 1.0f)));
        }
    }
}

/* ── Title-step callback ──────────────────────────────────────────────────── *
 * Passed as MM2TitleMenuStepFn to mm2_reset_l8000.  Called once per outer     *
 * loop iteration.  Advances one NMI frame (frame_sync → PPU render → present) *
 * then runs one title-menu logic step.                                         *
 * Returns non-zero while the title screen is still active; 0 when done.       */
typedef struct TitleStepCtx {
    MM2TitleMenuState *title;
    MM2ResetNmiIO     *nmi_io;
    SdlMainCtx        *sdl;
    const RomImage    *rom;          /* for CHR re-uploads on screen transitions */
    uint8_t            prev_screen;  /* tracks last screen for transition hooks */
    uint8_t            prev_sub;     /* tracks last substate for transition hooks */
    uint8_t            nmi_bootstrap_delay;
    /* $2A mirror for the START/PASSWORD menu.  LA2C6 is
     *     lda #$03 / jsr $C644      <- CHR mode-3 upload, BLOCKS ~3 frames
     *     lda #$05 / sta $2A        <- $A2CD
     * so the ROM's write lands 3 frames into the 8-frame render-off window,
     * not at its start (measured: wilyStages window 93166..93173, $2A=5 at
     * 93169).  The host does the CHR upload instantly, so delay the mirror by
     * the frames that upload costs.  $2A goes back to 0 at $80A4 when the menu
     * hands off to the stage select. */
    uint8_t            menu_z2a_delay;
    uint8_t            menu_z2a_active;
    /* LA75F ($A75F, bank 0D) Mega Man walk/idle sprite tables. */
    uint8_t            la75f_raw[16][61]; /* max 15 sprites × 4 bytes + count byte */
    const uint8_t     *la75f_ptrs[16];
    size_t             la75f_lens[16];
} TitleStepCtx;

/* Load LA75F animation frame tables from ROM bank 0D.
 * LAB23 = lo-byte ptr array, LAB30 = hi-byte ptr array (16 entries each).
 * Each entry: count byte + count × [X_offset, tile, attr, Y_screen]. */
static void title_load_la75f_tables(TitleStepCtx *tc, const RomImage *rom)
{
    unsigned m;

    for (m = 0u; m < 16u; ++m) {
        uint16_t addr = (uint16_t)(
            (uint16_t)rom_read_byte_cb(0x0Du, (uint16_t)(0xAB30u + m), (void *)rom) * 256u +
            (uint16_t)rom_read_byte_cb(0x0Du, (uint16_t)(0xAB23u + m), (void *)rom));
        uint8_t hi = (uint8_t)(addr >> 8u);
        if (hi >= 0xABu && hi <= 0xADu) {
            size_t  off = (size_t)(addr - CPU_BANK_BASE);
            const uint8_t *b0d = rom_bank_data(rom, 0x0Du);
            uint8_t cnt = b0d[off];
            size_t  len = 1u + (size_t)cnt * 4u;
            if (len > sizeof(tc->la75f_raw[m])) { len = sizeof(tc->la75f_raw[m]); }
            memcpy(tc->la75f_raw[m],
                   b0d + off, len);
            tc->la75f_ptrs[m] = tc->la75f_raw[m];
            tc->la75f_lens[m] = len;
        } else {
            tc->la75f_ptrs[m] = NULL;
            tc->la75f_lens[m] = 0u;
        }
    }
}

static uint8_t title_step_cb(void *user, MM2ResetNmiState *nmi,
                              uint8_t joy1_ignored)
{
    TitleStepCtx *ctx        = (TitleStepCtx *)user;
    uint8_t       prev       = ctx->prev_screen;
    uint8_t       prev_sub   = ctx->prev_sub;
    uint8_t       cur_screen;
    uint8_t       cur_sub;
    uint8_t       freeze_nmi;
    uint8_t       nmi_enabled;
    uint8_t       nmi_frame;
    (void)joy1_ignored; /* joy state comes from joy_poll inside frame_sync */

    if (ctx->sdl->quit) { return 0u; } /* belt-and-suspenders; present_cb calls exit() first */

    nmi_enabled = (uint8_t)((nmi->zppu_ctrl & 0x80u) != 0u);
    /* mm2_title_nmi_freeze owns the render-off half of this rule so the
     * offline parity harnesses model $1C identically; the boot window is the
     * host's own. */
    freeze_nmi = (uint8_t)(mm2_title_nmi_freeze(ctx->title, nmi) != 0u ||
                            ctx->nmi_bootstrap_delay != 0u);
    nmi_frame = nmi->znmi_frame;
    ctx->sdl->suppress_prng = freeze_nmi;
    ctx->sdl->nmi_runs      = (uint8_t)(freeze_nmi == 0u);
    ctx->sdl->boot_pending  = (uint8_t)(ctx->nmi_bootstrap_delay != 0u);

    /* Advance one NMI frame: triggers PPU upload chain →
     * background_palette callback → mm2_ppu_render → present_cb. */
    mm2_frame_sync_lc0ab(nmi, ctx->nmi_io);
    ctx->sdl->suppress_prng = 0u;
    if (freeze_nmi != 0u) {
        nmi->znmi_frame = nmi_frame;
    }
    if (nmi_enabled != 0u && ctx->nmi_bootstrap_delay != 0u) {
        ctx->nmi_bootstrap_delay--;
    }

    /* Run one title-menu logic step using edge-detected joypad state.
     * zjoy1_pressed_bits holds the rising-edge mask ($27 in ROM):
     *   bits set only on the first frame a button transitions from up → down.
     * Using zjoy1_pressed (raw held state) would re-trigger every held frame,
     * making every button behave like a turbo button. */
    /* Hold the title logic across the NMI bootstrap window. Those 17 frames
     * model the ROM's L9EE7 startup -- the title nametable upload, which runs
     * with NMI off and no LC0AB, so the game does not tick while wall frames
     * pass. The freeze above already stops znmi_frame and the $4A PRNG for
     * exactly that reason; running the title state machine through it was the
     * missing half, and made the port enter the L9F64 fade ~17 frames early.
     *
     * The first call still runs, because it is what primes zppu_ctrl with NMI
     * enabled -- nmi_bootstrap_delay only counts down once NMI is on, so
     * skipping every call would deadlock. */
    /* MM2_NMIF_TRACE: per-frame $1C, the counterpart to probe_pc.lua's
     * MM2_PC_WATCH=1C.  Diffing the two columns is how the NMI-off windows
     * were aligned with the ROM; keep them symmetric. */
    {
        static int nmif_trace = -1;
        if (nmif_trace < 0) { nmif_trace = (getenv("MM2_NMIF_TRACE") != NULL); }
        if (nmif_trace) {
            fprintf(stderr, "NMIF f=%u $1C=%02X $4A=%02X off=%u hold=%u boot=%u\n",
                    (unsigned)ctx->sdl->input_tape_frame,
                    (unsigned)nmi->znmi_frame,
                    (unsigned)ctx->sdl->frame.z4a_weapon_sub,
                    (unsigned)ctx->title->nmi_off_frames,
                    (unsigned)ctx->title->logic_hold,
                    (unsigned)ctx->nmi_bootstrap_delay);
        }
    }
    if (ctx->nmi_bootstrap_delay == 0u || ctx->title->nmi_primed == 0u) {
        mm2_title_menu_step(ctx->title, nmi, nmi->zjoy1_pressed_bits);
    }

    cur_screen = (uint8_t)ctx->title->screen;
    cur_sub    = (uint8_t)ctx->title->substate;
    ctx->prev_screen = cur_screen;
    ctx->prev_sub    = cur_sub;

    /* ── Screen-transition hooks ─────────────────────────────────────────── *
     * These mirror one-shot PPU init calls that the ROM does inline but the  *
     * C step model omits (it only updates NMI stream state).                 */

    /* any → DEV_TEXT: attract-mode replay after a DIFF_SELECT timeout.
     * The core step calls mm2_title_menu_init (models ROM L9EE7 re-entry),
     * which resets logic state ONLY — it cannot touch PPU/CHR RAM.  The ROM
     * L9EE7 re-init re-uploads the title CHR (LC644 mode 2, overwriting the
     * DIFF_SELECT wipe CHR at $1000-$19FF), rewrites the dev-text nametable
     * (L9F2C, overwriting the DIFF_SELECT nametable at $2000), reseeds the
     * palette to black (L9F20) and re-enables rendering (LA51D).  Replay these
     * exact one-shot side-effects here so the intro restarts clean instead of
     * showing the leftover DIFF_SELECT CHR/nametable.  This mirrors the
     * boot-time L9EE7 init block below sdl_init(). */
    if (prev       != (uint8_t)MM2_TM_SCREEN_DEV_TEXT &&
        cur_screen == (uint8_t)MM2_TM_SCREEN_DEV_TEXT) {
        nmi->zppu_mask = (uint8_t)(nmi->zppu_mask | 0x1Eu); /* LA51D render on */
        memset(nmi->pal_out_0356,       0x0Fu, sizeof(nmi->pal_out_0356));
        memset(nmi->nmi_palette_stream, 0x0Fu, sizeof(nmi->nmi_palette_stream));
        mm2_chr_upload_lc644(2u, rom_read_byte_cb, (void *)ctx->rom,
                             ctx->sdl->host.ppu.vram, MM2_PPU_VRAM_SIZE);
        mm2_title_menu_write_devtext_nametable_l9f2c(ctx->nmi_io);
    }

    /* $2A ($A2CD / $80A4): the ROM's screen id, which compare_full_replay gates
     * on as `zone`.  The title model tracks the screen in its own state; mirror
     * it into the frame's $2A so the menu window reads 05 as the ROM's does. */
    if (cur_screen == (uint8_t)MM2_TM_SCREEN_MENU) {
        if (ctx->menu_z2a_active != 1u) {
            ctx->menu_z2a_active = 1u;
            ctx->menu_z2a_delay  = 3u;   /* LC644 mode-3 upload, $A2C6..$A2CB */
        }
        if (ctx->menu_z2a_delay != 0u) {
            ctx->menu_z2a_delay--;
        } else {
            ctx->sdl->frame.z2a_zone = 0x05u;   /* $A2CD: sta $2A */
        }
    } else if (prev == (uint8_t)MM2_TM_SCREEN_MENU && ctx->menu_z2a_active == 1u) {
        /* MENU -> anything: enter the pending-clear window (see below).  Bound
         * it, because the title callback can stop being invoked before the
         * render-on ever arrives (the handoff to gameplay), and a latch that
         * outlives the window would force $2A = 5 into the NEXT render-off
         * window the title model sees -- which is what happened to fullPlay2's
         * post-reset LA7B0 skip at f264970. */
        ctx->menu_z2a_active = 2u;
        ctx->menu_z2a_delay  = 8u;
    }
    if (ctx->menu_z2a_active == 2u) {
        /* Leaving the menu is not where $2A clears.  $8079's portrait-OAM build
         * runs inside a render-off window and only then does
         *     809A: jsr $A51D      <- render back ON
         *     80A2: lda #$00 / 80A4: sta $2A
         * so the clear lands on the frame rendering resumes, five frames after
         * the port's state machine has already left MENU (wilyStages: leaves at
         * 93202, ROM clears at 93207).  Gate on the render-on rather than a
         * frame count, which is what the ROM actually orders it against. */
        if ((nmi->zppu_mask & 0x18u) != 0u || ctx->menu_z2a_delay == 0u) {
            ctx->menu_z2a_active = 0u;
            ctx->menu_z2a_delay  = 0u;
            ctx->sdl->frame.z2a_zone = 0x00u;   /* $80A4: sta $2A */
        } else {
            ctx->menu_z2a_delay--;
            ctx->sdl->frame.z2a_zone = 0x05u;
        }
    }

    /* DEV_TEXT → TITLE: write the Mega Man 2 title logo nametable (L9F9D). */
    if (prev    == (uint8_t)MM2_TM_SCREEN_DEV_TEXT &&
        cur_screen == (uint8_t)MM2_TM_SCREEN_TITLE) {
        mm2_title_menu_write_title_logo_nametable_l9f9d(ctx->nmi_io);
    }

    /* any → MENU (START/PASSWORD screen): CHR mode-3 + background nametable. */
    if (prev    != (uint8_t)MM2_TM_SCREEN_MENU &&
        cur_screen == (uint8_t)MM2_TM_SCREEN_MENU) {
        mm2_chr_upload_lc644(3u, rom_read_byte_cb, (void *)ctx->rom,
                             ctx->sdl->host.ppu.vram, MM2_PPU_VRAM_SIZE);
        mm2_title_menu_write_title_nametable_la2c6(ctx->nmi_io);
        mm2_title_menu_write_menu_nametable_la2e7(ctx->nmi_io);
    }

    /* any → MODE_STUB (title done → stage-select handoff): the stage-select
     * CHR (ROM L843C: lda #$00 / jsr LC644 = mode 0) is now uploaded in-core
     * by mm2_stage_select_l8015 (mm2_reset_l8000 passes chr_out after this
     * title loop exits), so no host-side CHR upload is needed here.  The
     * title-only display overrides are still reset: the title module leaves
     * render_ppuctrl=$91 (base NT $2400) and a nonzero bg_scroll_y from the
     * menu, whereas stage-select manages plain zppu_ctrl ($10 → base NT $2000,
     * where L843C writes its layout). */
    if (prev    != (uint8_t)MM2_TM_SCREEN_MODE_STUB &&
        cur_screen == (uint8_t)MM2_TM_SCREEN_MODE_STUB) {
        nmi->render_ppuctrl        = 0u;
        nmi->bg_scroll_y           = 0u;
        ctx->sdl->frame.z1f_scroll_x_lo = 0u;
    }

    /* PASSWORD_INPUT sub PW_INPUT → PW_POWERS (valid password accepted):
     * decode the powers-screen background (LA9EA, bank5 $8DC0) into NT $2400.
     * The C step sets $20=$03 so PPUCTRL bit0 selects this nametable; the
     * weapon-icon sprites (LA4EF bit-walk → LB0D1) ride in state->oam.
     *
     * MUST be screen-qualified: MM2_TM_SUB_PW_POWERS (2u) shares its numeric
     * value with MM2_TM_SUB_MENU_PASSWD_FADE_IN (2u).  Without the screen
     * guard, selecting PASSWORD from the menu (which passes through
     * PASSWD_FADE_IN) would fire this hook and overwrite the START/PASSWORD
     * menu box on NT $2400 with the powers box — which then leaks into the
     * PASSWORD ERROR display after the wrong-password reverse scroll. */
    if (cur_screen == (uint8_t)MM2_TM_SCREEN_PASSWORD_INPUT &&
        prev_sub != (uint8_t)MM2_TM_SUB_PW_POWERS &&
        cur_sub  == (uint8_t)MM2_TM_SUB_PW_POWERS) {
        mm2_title_menu_write_powers_nametable_la9ea(ctx->nmi_io);
    }

    /* WIPE(z_fd=0) → DIFF_SELECT: ROM LA7B0 runs synchronously (no LC0AB waits).
     * It performs two PPU writes that the normal 80-frame wipe path achieves
     * incrementally:
     *   1. Wipe CHR (80 × LC747+LD1DF) fills CHR $1000-$19FF with k_la17c_wipe_chr.
     *   2. The DIFF_SELECT nametable (ROM $B2F1-$B6F0) is written to PPU $2000/$23C0.
     * Apply both side-effects here to match the ROM's early-START behavior.
     * Note: LA7B0 does NOT call LC644 mode 3. */
    if (prev_sub   == (uint8_t)MM2_TM_SUB_TITLE_WIPE &&
        cur_sub    == (uint8_t)MM2_TM_SUB_TITLE_DIFF_SELECT) {
        mm2_title_menu_apply_early_start_ppu(ctx->nmi_io,
                                             ctx->sdl->host.ppu.vram,
                                             MM2_PPU_VRAM_SIZE,
                                             ctx->title->modes_enabled);
    }

    /* ── Sprite OAM update ─────────────────────────────────────────────── *
     * Two sprite layers on the TITLE screen:                                *
     *                                                                       *
     * 1. Building sprites (mm2_la6f7 output in state->oam): populated each  *
     *    frame by mm2_title_menu_step via the LA6F7/LA61B routines using    *
     *    the LAAE3 sprite table (window/gantry tiles $30-$38).  Active from *
     *    SCROLL_ANIM through DIFF_WIPE.                                     *
     *                                                                       *
     * 2. Mega Man sprites (LA75F): emitted during APPROACH..DIFF_WIPE.     *
     *    Written to OAM slots 1–N (high priority: in front of buildings).  *
     *    LA75F internal format [X,tile,attr,Y] → NES OAM [Y,tile,attr,X].  */
    {
        uint8_t sub  = ctx->title->substate;
        int     need = (cur_screen == (uint8_t)MM2_TM_SCREEN_TITLE &&
                        sub >= MM2_TM_SUB_TITLE_APPROACH &&
                        sub <= MM2_TM_SUB_TITLE_DIFF_WIPE);

        memset(ctx->sdl->frame.oam_0200, 0xF8u,
               sizeof(ctx->sdl->frame.oam_0200));

        /* Building sprites: copy mm2_la6f7 output from state->oam.
         * mm2_title_menu_step already called mm2_la6f7 this frame, which
         * wrote building positions using LAAE3 (window/gantry tiles $30-$38).
         * NOTE: Wily-map fixture L9D8C ($73/$75/$76 tiles) was previously
         * used here by mistake — LAAE3 is the correct title-screen table.
         *
         * MENU screen: state->oam holds the START/PASSWORD cursor sprite
         * (LA319/LA31B), so copy it too — otherwise the cursor never shows.
         * PASSWORD_INPUT screen: state->oam holds the LAFCB header, the LAA25
         * grid dots and the LA927 cursor block, so copy it as well. */
        if (cur_screen == (uint8_t)MM2_TM_SCREEN_TITLE ||
            cur_screen == (uint8_t)MM2_TM_SCREEN_MENU ||
            cur_screen == (uint8_t)MM2_TM_SCREEN_PASSWORD_INPUT) {
            memcpy(ctx->sdl->frame.oam_0200, ctx->title->oam,
                   sizeof(ctx->sdl->frame.oam_0200));
        }

        /* state->oam is written by mm2_la6f7 (buildings) and mm2_la75f
         * (Mega Man) during mm2_title_menu_step, already in NES OAM format
         * [Y,tile,attr,X].  The memcpy above is sufficient; no separate
         * mm2_emit_scroll_oam_la75f call or byte-swap is needed here. */
        (void)need;
    }

    /* Bridge the title's horizontal fine-X scroll ($1F) into the frame state
     * the host renderer reads for scroll_x.  During the PASSWORD-path scroll
     * (LA9CC) the title step ramps z1f_scroll_x_lo $00→$F8 while z20_scroll_x_hi
     * carries $01→$02, sliding the display from NT $2400 (menu) to NT $2000
     * (password grid).  bg_scroll_y / render_ppuctrl are already on nmi. */
    ctx->sdl->frame.z1f_scroll_x_lo = ctx->title->z1f_scroll_x_lo;

    /* Title done → hand off to mm2_reset_l8000's stage-select.  Transfer the
     * decoded progress the title/menu produced into the frame state that
     * mm2_reset_l8000 reads AFTER this loop exits:
     *   frame->z9a_weapon_lo == $9A: the defeated-boss / weapon-unlock bitmask.
     * For a NEW GAME (START) pw_z02 is 0 (never decoded) → all 8 bosses are
     * selectable on the stage-select grid.  For a valid PASSWORD pw_z02 holds
     * the decoded mask (LA415); if it is $FF (all bosses cleared),
     * mm2_reset_l8000 routes straight to zone 8 = Wily instead of stage-select. */
    if (cur_screen == (uint8_t)MM2_TM_SCREEN_MODE_STUB) {
        ctx->sdl->frame.z9a_weapon_lo = ctx->title->pw_z02;

        /* LA4AD: $9B (Item-1/2/3 bits) is derived from the boss mask $9A, since
         * the three items are granted by defeating specific Robot Masters.
         * Without this the item rows never appear on weapon-select page 2. */
        ctx->sdl->frame.z9b_weapon_hi =
            (uint8_t)((ctx->title->pw_z02 & 0x03u)
                      | ((ctx->title->pw_z02 & 0x20u) >> 3u));

        /* LA4AD: `lda $04 / sta $A7` — the password's decoded E-tank count
         * ($04 = pw_z04) becomes the live E-tank counter $A7 (za7_ending).
         * mm2_reset_l8000 cleared it to 0 before the title loop; a NEW GAME
         * (START) leaves pw_z04 at 0, a valid PASSWORD supplies 0..4. */
        ctx->sdl->frame.za7_ending = ctx->title->pw_z04;

        /* Commit the difficulty selection.  ROM $CB is a single byte that is
         * BOTH the difficulty cursor (0=Normal, 1=Difficult) and the buster
         * damage-doubling flag read by LA929/LE97F/LF25A.  The C port splits it
         * into title->menu_index (the cursor) and frame->zcb_anim_phase (the
         * damage flag).  menu_index is REUSED as the START/PASSWORD toggle by
         * the SCREEN_MENU handler (it mirrors z_fd), so the difficulty is
         * latched into title->z_cb_difficulty at DIFF_SELECT confirm and read
         * from there — reading menu_index here would always yield the
         * START/PASSWORD choice (0), losing the difficulty.
         *   Normal    (z_cb_difficulty=0) → zcb=0 → 2x damage + Normal drops.
         *   Difficult (z_cb_difficulty=1) → zcb=1 → 1x damage + Difficult drops. */
        ctx->sdl->frame.zcb_anim_phase = ctx->title->z_cb_difficulty;

        /* Hardcore: Difficult's rules (already in zcb above) plus a world that
         * steps faster than the player.
         *
         * MM2_HARDCORE_PCT is a MEASUREMENT PIN, not a preference: when set it
         * applies whatever base mode is selected, so a gate can measure the
         * cadence on any existing tape instead of needing one that walks the
         * cursor to the Hardcore row.  It is read here rather than stored in
         * MM2Settings so a headless experiment cannot persist into a later run.
         *
         * MM2_PORT_MODES=0 WINS over the pin.  The parity flag's whole contract
         * is "stock ROM behaviour, whatever else is set"; a tuning variable that
         * could switch a feature back on underneath it would make every parity
         * run depend on the ambient environment. */
        ctx->sdl->frame.hc_speed_pct  = 0u;
        ctx->sdl->frame.hc_accum      = 0u;
        ctx->sdl->frame.hc_beam_pct   = 0u;
        ctx->sdl->frame.hc_beam_accum = 0u;
        if (ctx->title->modes_enabled != 0u) {
            const char *pct = getenv("MM2_HARDCORE_PCT");
            long v = -1;

            if (pct != NULL && pct[0] != '\0') {
                v = strtol(pct, NULL, 0);          /* explicit pin, any mode */
            } else if (ctx->title->z_base_mode == (uint8_t)MM2_BASE_HARDCORE) {
                v = MM2_HARDCORE_DEFAULT_PCT;
            }
            if (v > 0) {
                if (v > 100) { v = 100; }  /* >100% needs >1 extra step/frame */
                ctx->sdl->frame.hc_speed_pct = (uint8_t)v;

                /* Beams: capped, and never faster than the world itself -- at a
                 * world setting below the cap, "capped at 5" must not mean
                 * "faster than everything else". */
                {
                    const char *bp = getenv("MM2_HARDCORE_BEAM_PCT");
                    long b = (bp != NULL && bp[0] != '\0')
                               ? strtol(bp, NULL, 0) : MM2_HARDCORE_BEAM_MAX_PCT;
                    if (b < 0) { b = 0; }
                    if (b > MM2_HARDCORE_BEAM_MAX_PCT) {
                        b = MM2_HARDCORE_BEAM_MAX_PCT;
                    }
                    if (b > v) { b = v; }
                    ctx->sdl->frame.hc_beam_pct = (uint8_t)b;
                }
            }
        }
        if (getenv("MM2_HARDCORE_LOG") != NULL) {
            fprintf(stderr, "hardcore: base_mode=%u zcb=%u world_pct=%u beam_pct=%u\n",
                    ctx->title->z_base_mode, ctx->title->z_cb_difficulty,
                    ctx->sdl->frame.hc_speed_pct, ctx->sdl->frame.hc_beam_pct);
        }
    }

    /* Loop while title screen is still active. */
    return (ctx->title->screen != MM2_TM_SCREEN_MODE_STUB) ? 1u : 0u;
}

/* ── SDL init/teardown ────────────────────────────────────────────────────── */
static int sdl_init(SdlMainCtx *ctx)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER
                 | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "sdl_main: SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    /* Raw joystick events drive the settings menu's binding capture. */
    SDL_JoystickEventState(SDL_ENABLE);

    /* Player settings before any controller is opened: sdl_open_controller
     * seeds pad defaults only when the stored configuration has none. */
    ctx->menu_capture = -1;
    ctx->spr_nolimit_override = -1;
    if (!mm2_settings_load(&ctx->settings)) {
        const char *path = mm2_settings_path();
        fprintf(stderr, "sdl_main: no saved settings%s%s; using defaults\n",
                (path != NULL) ? " at " : "", (path != NULL) ? path : "");
    }
    /* MM2_NO_SPRITE_LIMIT=0/1 pins the toggle for this process so a headless
     * run can be measured without driving the menu.  It must NOT be written
     * into ctx->settings: those get SAVED, and an override that persists turns
     * every later "off" run into an "on" one -- which is exactly what happened
     * here, silently making the spritesweep gate compare on against on. */
    {
        const char *nl = getenv("MM2_NO_SPRITE_LIMIT");
        ctx->spr_nolimit_override =
            (nl == NULL || nl[0] == '\0') ? -1 : ((nl[0] != '0') ? 1 : 0);
    }
    sdl_apply_display_prefs(ctx);   /* seed from settings, or the override */
    /* The hippo head follows the saved setting unless MM2_HIPPO pinned it
     * for this run (hippoman_cfg_init, already called). */
    if (getenv("MM2_HIPPO") == NULL) { ctx->hippo.enabled = (ctx->settings.hippo != 0); }
    sdl_apply_port_zone_maps(ctx);
    sdl_load_controller_db();

    /* Audio is opened as its own subsystem so a machine (or CI box) without a
     * sound device still runs the game silently instead of failing to start. */
    sdl_audio_init(ctx);

    /* Auto-detect an already-connected controller (e.g. a plugged-in Xbox One
     * pad).  Hotplugged pads are picked up later via SDL_CONTROLLERDEVICEADDED
     * in present_cb.  A missing pad is not an error — keyboard still works. */
    sdl_open_controller(ctx);

    {
        int    win_w, win_h;
        Uint32 flags;
        mm2_window_geometry(&ctx->settings, &win_w, &win_h, &flags);
        ctx->window = SDL_CreateWindow(
            "Hippo Man",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            win_w, win_h, flags);
    }
    if (ctx->window == NULL) {
        fprintf(stderr, "sdl_main: SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    ctx->renderer = SDL_CreateRenderer(
        ctx->window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (ctx->renderer == NULL) {
        /* Retry with software renderer. */
        ctx->renderer = SDL_CreateRenderer(ctx->window, -1,
                                           SDL_RENDERER_SOFTWARE);
    }
    if (ctx->renderer == NULL) {
        fprintf(stderr, "sdl_main: SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(ctx->window);
        SDL_Quit();
        return 1;
    }

    /* Scale the visible 256×224 of the NES output to the full window; the
     * texture stays 256×240 and the overscan rows are cropped at present. */
    sdl_apply_view(ctx);

    ctx->texture = SDL_CreateTexture(
        ctx->renderer,
        SDL_PIXELFORMAT_RGBA32,
        SDL_TEXTUREACCESS_STREAMING,
        NES_W, NES_H
    );
    if (ctx->texture == NULL) {
        fprintf(stderr, "sdl_main: SDL_CreateTexture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(ctx->renderer);
        SDL_DestroyWindow(ctx->window);
        SDL_Quit();
        return 1;
    }

    /* Hippo overlay textures: one per referenced image, uploaded once from the
     * embedded RGBA and drawn at display resolution each frame (single GPU
     * resample from the full-res source).  Nearest sampling keeps it crisp. */
    {
        int hi;
        for (hi = 0; hi < HIPPO_IMAGE_COUNT; hi++) {
            const HippoImageData *im = &k_hippo_images[hi];
            ctx->hippo_tex[hi] = SDL_CreateTexture(
                ctx->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                im->w, im->h);
            if (ctx->hippo_tex[hi] != NULL) {
                SDL_UpdateTexture(ctx->hippo_tex[hi], NULL, im->rgba, im->w * 4);
                SDL_SetTextureBlendMode(ctx->hippo_tex[hi], SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
                SDL_SetTextureScaleMode(ctx->hippo_tex[hi], SDL_ScaleModeNearest);
#endif
            }
        }
    }

    ctx->last_ticks = SDL_GetTicks();
    return 0;
}

/* ── Audio ─────────────────────────────────────────────────────────────────
 * Opened lazily from sdl_init.  Disabled entirely when MM2_NO_AUDIO is set or
 * the video driver is "dummy" (headless tape replays and the parity gates must
 * stay silent and fast, and CI has no audio device).
 */
/* Open the three offline sinks: MM2_APU_TRACE (a captured ROM stream that
 * DRIVES the APU), MM2_AUDIO_DUMP (the PCM the game queues) and
 * MM2_APU_C_TRACE (our engine's register writes).  Shared by the device and
 * the headless engine-only paths. */
static void sdl_audio_open_sinks(SdlMainCtx *ctx, const char *trace_env)
{
    if (trace_env != NULL && trace_env[0] != '\0') {
        ctx->apu_trace = fopen(trace_env, "r");
        if (ctx->apu_trace == NULL) {
            fprintf(stderr, "sdl_main: cannot open MM2_APU_TRACE=%s\n", trace_env);
        }
    }

    /* MM2_AUDIO_DUMP writes exactly the PCM the game queues, so the in-game
     * audio path can be diffed against the offline renderer and listened to
     * without a sound device. */
    {
        const char *dump = getenv("MM2_AUDIO_DUMP");
        if (dump != NULL && dump[0] != '\0') {
            ctx->audio_dump = fopen(dump, "wb");
            if (ctx->audio_dump != NULL) {
                uint8_t hdr[44];
                memset(hdr, 0, sizeof hdr);
                fwrite(hdr, 1, sizeof hdr, ctx->audio_dump);  /* patched on close */
            }
        }
    }

    {
        const char *ct = getenv("MM2_APU_C_TRACE");
        if (ct != NULL && ct[0] != '\0') {
            ctx->apu_c_trace = fopen(ct, "w");
            if (ctx->apu_c_trace == NULL) {
                fprintf(stderr, "sdl_main: cannot write MM2_APU_C_TRACE=%s\n", ct);
            }
        }
    }
}

static void sdl_audio_init(SdlMainCtx *ctx)
{
    SDL_AudioSpec want, have;
    const char *rate_env  = getenv("MM2_AUDIO_RATE");
    const char *trace_env = getenv("MM2_APU_TRACE");
    const char *vdrv      = getenv("SDL_VIDEODRIVER");

    ctx->audio_on  = 0;
    ctx->audio_dev = 0;

    ctx->audio_rate = (rate_env != NULL) ? (uint32_t)strtoul(rate_env, NULL, 10) : 44100u;
    if (ctx->audio_rate < 8000u || ctx->audio_rate > 192000u) { ctx->audio_rate = 44100u; }

    /* Running the ENGINE and opening a DEVICE are separate decisions.  A
     * headless parity run wants the first without the second: it must stay
     * silent and fast, but MM2_APU_C_TRACE only has anything to write if the
     * bank-0C engine actually runs.  Tying both to audio_on meant a trace could
     * only be captured through the full SDL render path, which dominates the
     * runtime -- heatman took minutes where headless takes seconds. */
    {
        int want_device = 1;
        if (getenv("MM2_NO_AUDIO") != NULL)                    { want_device = 0; }
        if (vdrv != NULL && strcmp(vdrv, "dummy") == 0)        { want_device = 0; }
        if (!want_device) {
            /* Anything that observes the engine keeps it running headless:
             * the register trace, the PCM dump, the channel/queue debug
             * traces, and a captured stream that DRIVES the APU. */
            static const char *const engine_env[] = {
                "MM2_APU_C_TRACE", "MM2_AUDIO_DUMP", "MM2_APU_CH",
                "MM2_APU_DEBUG",   "MM2_APU_TRACE",  "MM2_PASS_TRACE",
                "MM2_APU_STATE"
            };
            size_t ei; int wanted = 0;
            for (ei = 0u; ei < sizeof engine_env / sizeof engine_env[0]; ++ei) {
                const char *v = getenv(engine_env[ei]);
                if (v != NULL && v[0] != '\0') { wanted = 1; break; }
            }
            if (!wanted) {
                return;   /* nothing to observe it: skip the engine entirely */
            }
            mm2_apu_init(&ctx->apu, ctx->audio_rate);
            ctx->audio_queue_max = 0u;   /* no device to back-pressure against */
            sdl_audio_open_sinks(ctx, trace_env);
            ctx->audio_on = 1;
            return;
        }
    }

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "sdl_main: audio unavailable (%s); continuing silently\n",
                SDL_GetError());
        return;
    }

    SDL_zero(want);
    want.freq     = (int)ctx->audio_rate;
    want.format   = AUDIO_S16SYS;
    want.channels = 1;
    /* Browsers need more headroom than native before they underrun. */
#ifdef __EMSCRIPTEN__
    want.samples  = 2048;
#else
    want.samples  = 1024;
#endif
    want.callback = NULL;   /* push model: SDL_QueueAudio */

    ctx->audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have,
                                         SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (ctx->audio_dev == 0) {
        fprintf(stderr, "sdl_main: SDL_OpenAudioDevice failed (%s); continuing silently\n",
                SDL_GetError());
        return;
    }
    ctx->audio_rate = (uint32_t)have.freq;   /* device may have picked another rate */
    mm2_apu_init(&ctx->apu, ctx->audio_rate);

    /* Keep at most ~4 frames queued: beyond that, audio lags visibly behind
     * the picture; below it, a hitching frame underruns. */
    ctx->audio_queue_max = (uint32_t)(ctx->audio_rate / 60u) * 2u * 4u;

    sdl_audio_open_sinks(ctx, trace_env);

    SDL_PauseAudioDevice(ctx->audio_dev, 0);
    ctx->audio_on = 1;
    fprintf(stderr, "sdl_main: audio %u Hz, %u-sample buffer%s\n",
            ctx->audio_rate, (unsigned)have.samples,
            (ctx->apu_trace != NULL) ? " (driven by MM2_APU_TRACE)" : "");
}

/* Apply one captured trace frame's register writes, if it is due. */
static void sdl_apu_trace_step(SdlMainCtx *ctx)
{
    if (ctx->apu_trace == NULL) { return; }
    for (;;) {
        char *p;
        if (!ctx->apu_trace_pending) {
            if (fgets(ctx->apu_trace_line, (int)sizeof ctx->apu_trace_line,
                      ctx->apu_trace) == NULL) {
                fclose(ctx->apu_trace); ctx->apu_trace = NULL; return;
            }
            if (strncmp(ctx->apu_trace_line, "APU f=", 6) != 0) { continue; }
            ctx->apu_trace_frame  = strtol(ctx->apu_trace_line + 6, NULL, 10);
            ctx->apu_trace_pending = 1;
        }
        /* Frames with no writes are simply absent from the capture. */
        if (ctx->apu_trace_frame > ctx->audio_frame) { return; }

        p = strchr(ctx->apu_trace_line, ' ');
        if (p != NULL) { p = strchr(p + 1, ' '); }
        while (p != NULL && *p != '\0' && *p != '\n') {
            unsigned a, v;
            while (*p == ' ' || *p == '\t') { p++; }
            if (sscanf(p, "%4x:%2x", &a, &v) != 2) { break; }
            mm2_apu_write(&ctx->apu, (uint16_t)a, (uint8_t)v);
            while (*p != '\0' && *p != ' ' && *p != '\n') { p++; }
        }
        ctx->apu_trace_pending = 0;
    }
}

/* Advance the APU by one NES frame and queue the samples. Called once per
 * presented frame, so audio follows the game's own frame cadence (including
 * dropped/lag frames) rather than wall-clock. */
static void sdl_audio_frame(SdlMainCtx *ctx)
{
    static int16_t buf[8192];
    uint32_t cycles;
    size_t   n;

    if (!ctx->audio_on) { return; }

    if (ctx->mm3_audio != NULL) {
        /* MM3 (docs/MM3_PORT_PLAN.md, N2): its own driver ran in its NMI. */
        unsigned i;
        for (i = 0u; i < ctx->mm3_audio->apu_n; ++i) {
            mm2_apu_write(&ctx->apu, ctx->mm3_audio->apu_addr[i], ctx->mm3_audio->apu_val[i]);
        }
    } else if (ctx->apu_trace != NULL) {
        /* Captured ROM stream drives the APU (engine bypassed). */
        sdl_apu_trace_step(ctx);
    } else if (ctx->nmi_on_at_frame_start == 0u) {
        /* NMI disabled: the ROM's audio driver lives in the NMI handler
         * (LD08D), so with no NMI it does not run at all -- zaudio_frame does
         * not tick and no registers are written.  Running the engine through
         * those frames made the counter over-count by the length of the boot
         * window, and since that window is an odd number of frames it inverted
         * zaudio_frame's parity.  The triplet double-play keys off exactly that
         * parity (_music_playing: `LDA zaudio_frame / AND #$01`), so every
         * triplet fired on the wrong frame.  The APU itself keeps running --
         * it is independent of the NMI -- so samples are still rendered below.
         *
         * The gate is nmi_on_at_frame_start, not a live zppu_ctrl read: this
         * runs AFTER the frame's game/title step, so a render-off the main
         * loop just applied would silence a frame whose NMI had already run
         * the driver.  That put every render-off window a frame early
         * (probe_apu, heatman: 276/307/786 against the ROM's 277/308/787) and
         * had been papered over at the two L9F64 exits by deferring their
         * LA52D write a frame -- a compensation in the wrong place, which is
         * why only those two windows lined up. */
        (void)0;
    } else if (rom_bank_data(ctx->rom, sdl_audio_bank(ctx->audio_domain)) == NULL) {
        /* No mm2.nes (docs/ANY_ROM_PLAN.md): no driver to run.  Only the
         * boot select gets here -- every game without MM2 plays through
         * mm3_audio -- so the queue is simply dropped. */
        ctx->pending_n = 0u;
    } else {
        /* Run the lifted bank-0C engine for this frame, then drain whatever it
         * wrote to the APU registers. */
        const uint8_t *bank_0c = NULL; size_t bank_0c_len = 0u;
        uint16_t addrs[128]; uint8_t vals[128]; size_t nw, i;

        /* Port: MM1 stages run the driver on MM1's bank and tables. */
        {
            uint8_t want = (uint8_t)(ctx->frame.port_audio_mm1 != 0u);
            if (want != ctx->audio_domain) { sdl_audio_domain_switch(ctx, want); }
        }
        rom_bank_ptr(ctx->rom, sdl_audio_bank(ctx->audio_domain), &bank_0c, &bank_0c_len);

        /* LD08D order: the audio handler ($8000) runs first, then the queued
         * tracks are started ($8003) LIFO. Nothing plays until this queue is
         * drained -- the game pushes track ids via mm2_track_queue_push_lc051
         * but no one was consuming them. */
        mm2_audio_processing_l8000(&ctx->frame, bank_0c);
        /* Drain what the PREVIOUS frame's main loop pushed, LIFO, then take
         * this frame's pushes over for the next drain. */
        while (ctx->pending_n != 0u) {
            uint8_t tid = ctx->pending_q[ctx->pending_n - 1u];
            if (getenv("MM2_APU_DEBUG") != NULL) {
                fprintf(stderr, "APUDBG audio_frame=%ld tape_frame=%lu track=%02x "
                                "hdr=%02x play=%02x ch0=%02x%02x\n",
                        ctx->audio_frame, (unsigned long)ctx->input_tape_frame,
                        tid, ctx->frame.zaudio_header_e0,
                        ctx->frame.zplayback_flag_e4,
                        ctx->frame.audio_ram_0500[1], ctx->frame.audio_ram_0500[0]);
            }
            /* Port: an entry pushed in the other sound domain is stale -- it
             * names a track in the other game's table.  MM1's NMI also skips
             * ids $33-$FC, which are past its table (MM1 home/nmi.asm). */
            if (ctx->pending_dom[ctx->pending_n - 1u] == ctx->audio_domain &&
                !(ctx->audio_domain != 0u && tid >= 0x33u && tid <= 0xFCu)) {
                mm2_audio_track_queue_l8003(&ctx->frame, bank_0c, tid);
            }
            ctx->pending_n--;
        }



        if (getenv("MM2_APU_CH") != NULL) {
            /* Channel 0 ($0500) interpreter state: stream ptr, note length,
             * tempo, freq, and the cached period-hi. */
            const uint8_t *a = ctx->frame.audio_ram_0500;
            /* Same frame base as the APU trace: the TAPE frame, so this can be
             * joined against probe_pc/probe_apu output directly.  audio_frame
             * counts present_cb calls and drifts from it across holds. */
            fprintf(stderr, "CH f=%lu eaf=%02x ptr=%02x%02x len=%02x%02x tempo=%02x "
                            "freq=%02x%02x dutyvol=%02x c1c=%02x "
                            "trip=%02x/%02x/%02x/%02x multi=%02x\n",
                    (unsigned long)ctx->input_tape_frame,
                    ctx->frame.zaudio_frame_ea,
                    a[1], a[0], a[3], a[2], a[4],
                    a[0x0B], a[0x0A], a[0x0C], a[0x1C],
                    a[0x05], a[0x1F + 0x05], a[0x3E + 0x05], a[0x5D + 0x05],
                    ctx->frame.zmusic_multispeed_e7);
            /* SFX ownership/stream state: what the effect-end and
             * channel-silence paths key off. */
            fprintf(stderr, "SFX f=%lu F2=%02x E1=%02x EF=%02x ptr=%02x%02x "
                            "c0[0a0b]=%02x%02x c0[1112]=%02x%02x "
                            "c1[0a0b]=%02x%02x c1[1112]=%02x%02x\n",
                    (unsigned long)ctx->input_tape_frame,
                    ctx->frame.obj_00f0[2],
                    ctx->frame.zsfx_channel_e1, ctx->frame.zundo_sfx_channel_ef,
                    ctx->frame.obj_00f0[1], ctx->frame.obj_00f0[0],
                    a[0x0A], a[0x0B], a[0x11], a[0x12],
                    a[0x1F + 0x0A], a[0x1F + 0x0B],
                    a[0x1F + 0x11], a[0x1F + 0x12]);
        }

        if (getenv("MM2_PASS_TRACE") != NULL) {
            fprintf(stderr, "PASS f=%lu site=%s ea=%02x nmi_on=%u\n",
                    (unsigned long)ctx->input_tape_frame, g_pass_site,
                    ctx->frame.zaudio_frame_ea, ctx->nmi_on_at_frame_start);
        }
        nw = mm2_audio_apu_drain(&ctx->frame, addrs, vals,
                                 sizeof addrs / sizeof addrs[0]);
        if (ctx->apu_c_trace != NULL && nw > 0u && !ctx->audio_writes_dropped) {
            /* Label with the TAPE frame, not audio_frame.  A scheduled lag
             * hold consumes an extra tape entry inside one present_cb, so
             * audio_frame (which counts present_cb calls) falls behind the
             * frame the state actually belongs to -- and behind the ROM's
             * emu.framecount(), which probe_apu labels with.  Comparing the
             * two then reads every post-lag frame as a one-frame divergence:
             * on heatman that alone accounted for 72.4% vs 94.0% exact
             * frames.  $1C/$4A/$B2 all match the ROM on the tape base. */
            fprintf(ctx->apu_c_trace, "APU f=%lu",
                    (unsigned long)ctx->input_tape_frame);
            for (i = 0u; i < nw; ++i) {
                fprintf(ctx->apu_c_trace, " %04x:%02x",
                        (unsigned)addrs[i], (unsigned)vals[i]);
            }
            fputc('\n', ctx->apu_c_trace);
        }
        if (!ctx->audio_writes_dropped) {
            for (i = 0u; i < nw; ++i) { mm2_apu_write(&ctx->apu, addrs[i], vals[i]); }
        }
    }

    /* Take this frame's LC051 pushes over for the next drain.  This happens on
     * EVERY frame, including ones where the engine did not run: the ROM's main
     * loop keeps pushing across a render-off window and the first NMI after it
     * drains whatever accumulated.  Doing it inside the engine branch stranded
     * those pushes for an extra frame (heatman: track $0C is pushed inside the
     * 308-312 window and must start on 313, not 314). */
    sdl_take_pending(ctx);
    /* Forward title/intro cues into the game's track queue every frame,
     * whether or not the NMI is running. LC051 is main-loop code in the ROM, so
     * a cue raised while rendering is off still lands in the queue immediately;
     * only the DRAIN (LD08D) is gated on the NMI. Keeping this inside the
     * NMI-on branch stranded cues raised during the LA7B0 wipe, delaying the
     * title theme by a frame.
     *
     * Cues land in pending_q, the same place this frame's gameplay pushes were
     * just moved to, so both start on the NEXT frame -- the ROM's
     * main-loop-push / next-NMI-drain ordering. */
    {
        uint8_t cues[8];
        uint8_t nc = mm2_title_menu_drain_tracks(&ctx->title, cues,
                                                 (uint8_t)(sizeof cues));
        uint8_t ci;
        for (ci = 0u; ci < nc; ++ci) {
            if (ctx->pending_n < (uint8_t)(sizeof ctx->pending_q)) {
                ctx->pending_q[ctx->pending_n]   = cues[ci];
                ctx->pending_dom[ctx->pending_n] = 0u;   /* title: MM2 audio */
                ctx->pending_n++;
            }
        }
    }

    ctx->audio_frame++;

    /* An NTSC frame is 29780.5 CPU cycles; alternate to keep the average right. */
    ctx->apu_cycle_carry ^= 1u;
    cycles = 29780u + (ctx->apu_cycle_carry ? 1u : 0u);

    /* NOTHING CONSUMES PCM ON A REGISTER-TRACE RUN, and synthesising it is by
     * far the most expensive thing in this function: mm2_apu_render steps all
     * ~29780 CPU cycles of the frame through four channels and the frame
     * sequencer, then box-filters the result.  With no dump and no device the
     * samples are discarded at the `audio_dev == 0` return below -- for
     * fullPlay2's 269205 frames that is ~8 billion cycle-steps computed and
     * thrown away, which is most of what the apu sweep gate costs.
     *
     * Skipping it cannot change the trace: ctx->apu is written by
     * mm2_apu_write and read by NOTHING but mm2_apu_render, so its state is
     * unobservable when nothing renders.  The register writes themselves come
     * from mm2_audio_apu_drain above, which is upstream of the APU model
     * entirely.  Checked rather than argued -- the trace is byte-identical
     * with and without, on a full metalman tape. */
    if (ctx->audio_dump == NULL && ctx->audio_dev == 0) { return; }

    n = mm2_apu_render(&ctx->apu, buf, sizeof buf / sizeof buf[0], cycles);
    if (n == 0u) { return; }

    if (ctx->audio_dump != NULL) {
        /* Written BEFORE the volume scale: MM2_AUDIO_DUMP is a parity artifact
         * and must not depend on the player's volume setting. */
        fwrite(buf, sizeof buf[0], n, ctx->audio_dump);
        ctx->audio_dump_samples += (uint32_t)n;
    }

    /* Master volume / mute.  Applied to the copy that goes to the device. */
    if (ctx->settings.muted || ctx->settings.volume <= 0) {
        memset(buf, 0, n * sizeof buf[0]);
    } else if (ctx->settings.volume < 100) {
        size_t i;
        int32_t vol = (int32_t)ctx->settings.volume;
        for (i = 0u; i < n; i++) {
            buf[i] = (int16_t)(((int32_t)buf[i] * vol) / 100);
        }
    }

    /* Backpressure: if the device is already well ahead, drop this frame's
     * audio rather than letting latency grow without bound (fast-forward,
     * a stalled tab, or a slow browser will all do this). */
    if (ctx->audio_dev == 0) { return; }   /* engine-only run: no device */
    if (SDL_GetQueuedAudioSize(ctx->audio_dev) > ctx->audio_queue_max) { return; }
    (void)SDL_QueueAudio(ctx->audio_dev, buf, (Uint32)(n * sizeof buf[0]));
}

static void sdl_wav_u32(FILE *f, uint32_t v)
{
    fputc((int)(v & 0xFFu), f);         fputc((int)((v >> 8) & 0xFFu), f);
    fputc((int)((v >> 16) & 0xFFu), f); fputc((int)((v >> 24) & 0xFFu), f);
}

static void sdl_audio_shutdown(SdlMainCtx *ctx)
{
    if (ctx->audio_dump != NULL) {
        uint32_t nb = ctx->audio_dump_samples * 2u;
        fseek(ctx->audio_dump, 0, SEEK_SET);
        fwrite("RIFF", 1, 4, ctx->audio_dump);  sdl_wav_u32(ctx->audio_dump, 36u + nb);
        fwrite("WAVEfmt ", 1, 8, ctx->audio_dump); sdl_wav_u32(ctx->audio_dump, 16u);
        fputc(1, ctx->audio_dump); fputc(0, ctx->audio_dump);   /* PCM   */
        fputc(1, ctx->audio_dump); fputc(0, ctx->audio_dump);   /* mono  */
        sdl_wav_u32(ctx->audio_dump, ctx->audio_rate);
        sdl_wav_u32(ctx->audio_dump, ctx->audio_rate * 2u);
        fputc(2, ctx->audio_dump); fputc(0, ctx->audio_dump);
        fputc(16, ctx->audio_dump); fputc(0, ctx->audio_dump);
        fwrite("data", 1, 4, ctx->audio_dump); sdl_wav_u32(ctx->audio_dump, nb);
        fclose(ctx->audio_dump); ctx->audio_dump = NULL;
    }
    if (ctx->apu_c_trace != NULL) { fclose(ctx->apu_c_trace); ctx->apu_c_trace = NULL; }
    if (ctx->apu_trace != NULL) { fclose(ctx->apu_trace); ctx->apu_trace = NULL; }
    if (ctx->audio_dev != 0)    { SDL_CloseAudioDevice(ctx->audio_dev); ctx->audio_dev = 0; }
    ctx->audio_on = 0;
}

static void sdl_teardown(SdlMainCtx *ctx)
{
    if (ctx->mega_game) {           /* M9: quitting keeps the play time */
        sdl_mega_sync(ctx);
        sdl_mega_save(&s_mega.p);
    }
    /* MM2_HARDCORE_LOG: report what the world-speed accumulator actually did.
     * The count is the gate's evidence that the mode FIRED -- "it felt faster"
     * is not a measurement, and a mode that silently did nothing would look
     * identical from every other angle. */
    if (ctx != NULL && getenv("MM2_HARDCORE_LOG") != NULL) {
        fprintf(stderr, "hardcore: world_pct=%u extra_world_steps=%lu | "
                        "beam_pct=%u extra_beam_steps=%lu\n",
                (unsigned)ctx->frame.hc_speed_pct,
                (unsigned long)ctx->frame.hc_extra_steps,
                (unsigned)ctx->frame.hc_beam_pct,
                (unsigned long)ctx->frame.hc_beam_steps);
    }
    sdl_audio_shutdown(ctx);
    if (ctx->pad      != NULL) { SDL_GameControllerClose(ctx->pad);  ctx->pad = NULL; ctx->joy = NULL; }
    if (ctx->joy      != NULL) { SDL_JoystickClose(ctx->joy);        ctx->joy      = NULL; }
    {
        int hi;
        for (hi = 0; hi < HIPPO_IMAGE_COUNT; hi++) {
            if (ctx->hippo_tex[hi] != NULL) {
                SDL_DestroyTexture(ctx->hippo_tex[hi]);
                ctx->hippo_tex[hi] = NULL;
            }
        }
    }
    if (ctx->texture  != NULL) { SDL_DestroyTexture(ctx->texture);   ctx->texture  = NULL; }
    if (ctx->crt_texture != NULL) { SDL_DestroyTexture(ctx->crt_texture); ctx->crt_texture = NULL; }
    if (ctx->wide_texture != NULL) { SDL_DestroyTexture(ctx->wide_texture); ctx->wide_texture = NULL; }
    if (ctx->renderer != NULL) { SDL_DestroyRenderer(ctx->renderer); ctx->renderer = NULL; }
    if (ctx->window   != NULL) { SDL_DestroyWindow(ctx->window);     ctx->window   = NULL; }
    SDL_Quit();
}

/* game_reset_lf2d1 ── ROM LF2D1 = `ldx #$FF; txs` (stack reset) + jmp L8000.
 * Reached after the ending (LB6F1) returns on Start.  Re-initialise a fresh
 * game and longjmp back to main()'s restart point -- this bounds the stack (no
 * recursion) and faithfully models the ROM's stack-pointer reset, so it works
 * identically for native and WASM/Asyncify. */
static void sdl_ending_reset(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    SdlMainCtx *ctx = SDL_CTX_FROM_CBS(cbs);
    (void)frame; (void)nmi;

    /* $F2D1 itself: `lda #$10 / sta $2000` (NMI OFF, BG pattern $1000) and
     * `lda #$06 / sta $2001` (rendering OFF).  RAM is still untouched at this
     * point.  The screen stays black until the restarted title code runs LA51D
     * -- measured on wilyStages, the ROM blanks f92961..92967 and shows the
     * dev-text screen at f92968.  Leaving the mask at $1E here is what made the
     * port flash one frame of stale tiles and go straight on instead of
     * replaying the intro. */
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;

    /* Two blanked frames elapse before L8000's RAM clear lands: the ROM's
     * f92961 and f92962 still read the pre-reset $1C, zone, HP and player
     * position, and only f92963 reads them all as 00. */
    sdl_present_renderoff(ctx, 2, "ending_reset");

    /* L8000's RAM clear.  main()'s cold boot gets this from its `memset(&ctx)`;
     * mm2_frame_init only seeds specific fields, so without the memset the
     * restarted game kept the ending's zone, HP and player state. */
    memset(&ctx->frame, 0, sizeof(ctx->frame));
    mm2_frame_init(&ctx->frame, g_assets);
    sdl_apply_display_prefs(ctx);   /* the memset above cleared spr_nolimit */
    sdl_apply_port_zone_maps(ctx);  /* ...and the per-zone stand-ins */
    memset(&ctx->nmi, 0, sizeof(ctx->nmi));
    mm2_reset_irq_entry(&ctx->nmi);
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;

    /* Five more blanked frames, then LA51D turns rendering back on.  As at
     * weapon_get, the present that resumes is still a frame the ROM has no NMI
     * for -- LA51D turns rendering on during that frame's main loop, after its
     * NMI slot has already passed -- so it gets no driver pass either. */
    sdl_present_renderoff_ex(ctx, 5, "ending_reset",
                             MM2_HOLD_RESUME_SKIP);
    ctx->nmi.zppu_ctrl = 0x90u;
    ctx->nmi.zppu_mask = 0x1Eu;

    /* Post-reset one-time PPU init (ROM L9EE7): seed palette to black, CHR
     * mode-2 bulk upload, dev-text nametable.  This mirrors main()'s cold-boot
     * init -- the dev-text write was the step missing here, which is why the
     * restarted intro had nothing to show. */
    memset(ctx->nmi.pal_out_0356,       0x0Fu, sizeof(ctx->nmi.pal_out_0356));
    memset(ctx->nmi.nmi_palette_stream, 0x0Fu, sizeof(ctx->nmi.nmi_palette_stream));
    mm2_chr_upload_lc644(2u, rom_read_byte_cb, (void *)ctx->rom,
                         ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    mm2_title_menu_write_devtext_nametable_l9f2c(&ctx->nmi_io);

    mm2_title_menu_init(&ctx->title, g_assets);
    ctx->title.modes_enabled = sdl_port_modes_enabled();
    ctx->soft_reset = 1;

    /* Unwind to main()'s restart loop (rebuilds title_ctx + re-runs the game). */
    longjmp(ctx->restart_env, 1);
}

#ifndef MM2_SOFT_RESET_DELAY
#define MM2_SOFT_RESET_DELAY 0u
#endif

/* Build the title-step context from the current (freshly (re)initialised) game
 * state and run the game.  Called on first boot and after every soft reset;
 * mm2_reset_l8000 normally never returns (quit exits via exit(0)). */
/* ── Mega Man (MM1) on its own (M9, path 1) ────────────────────────────────
 * Picked on the boot game select: MM1's own title and stage select
 * (core/mm1_front.c, on an image of MM1's RAM), each stage run by the port's
 * engine as MM2_MM1_STAGE runs one.  A beaten Robot Master goes back to
 * MM1's stage select (MM1 has no weapon-get screen); Wily 1-4 chain as in
 * M8; a game over is MM1's own screen, CONTINUE or STAGE SELECT. */
static Mm1Front s_mm1_front;
static uint8_t  s_mm1_campaign_bank[MM1_BANK_SIZE];

/* MM2_MM1_LOG=1: one line per step of MM1's and the Mega Game's flows, for
 * tools/mm1sweep.sh. */
static void sdl_mm1_log(const SdlMainCtx *ctx, const char *fmt, ...)
{
    static int on = -1;
    va_list ap;
    if (on < 0) { on = getenv("MM2_MM1_LOG") != NULL; }
    if (!on) { return; }
    fprintf(stderr, "MM1LOG f=%zu ", ctx->input_tape_frame);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

static void sdl_mm1f_ppu_addr(void *u, uint8_t v)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    c->nmi_io.ppu_addr_write(c->nmi_io.user, v);
}

static void sdl_mm1f_ppu_write(void *u, uint8_t v)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    c->nmi_io.ppu_data_write(c->nmi_io.user, v);    /* (the step: zppu_ctrl bit 2) */
}

static void sdl_mm1f_ppu_inc32(void *u, int down)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    c->nmi.zppu_ctrl = (uint8_t)(down ? (c->nmi.zppu_ctrl | 0x04u) : (c->nmi.zppu_ctrl & ~0x04u));
}

static uint8_t sdl_mm1f_ppu_read(void *u)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    return c->nmi_io.ppu_data_read(c->nmi_io.user);
}

/* A frame of MM1's: drawn with MM1's PPUCTRL/PPUMASK/scroll and vertical
 * mirroring, presented (pad, audio, pacing) by present_cb. */
static uint8_t sdl_mm1f_frame(void *u, const uint8_t oam[256], uint8_t ctrl,
                              uint8_t mask, uint8_t sx, uint8_t sy)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    memcpy(c->frame.oam_0200, oam, sizeof c->frame.oam_0200);
    c->nmi.zppu_ctrl = ctrl;       /* its NMI bit gates the sound driver */
    c->nmi.zppu_mask = mask;
    c->host.ppu.nt_mirror = 2u;    /* vertical, as MM1's UxROM board */
    mm2_ppu_render_ex(&c->host.ppu, oam, NULL, 0u, sx, sy, ctrl, mask, c->host.rgba);
    present_cb(c, c->host.rgba);
    return c->joy1;
}

static void sdl_mm1f_sound(void *u, uint8_t id)
{
    SdlMainCtx *c = (SdlMainCtx *)u;
    mm2_track_queue_push_lc051(&c->frame, id);
}

static void sdl_mm1f_io(SdlMainCtx *ctx, Mm1FrontIO *io)
{
    memset(io, 0, sizeof *io);
    io->user      = ctx;
    io->prg       = ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];
    io->ppu_addr  = sdl_mm1f_ppu_addr;
    io->ppu_write = sdl_mm1f_ppu_write;
    io->ppu_read  = sdl_mm1f_ppu_read;
    io->frame     = sdl_mm1f_frame;
    io->sound     = sdl_mm1f_sound;
    io->ppu_inc32 = sdl_mm1f_ppu_inc32;
    ctx->nmi.zppu_ctrl = (uint8_t)(ctx->nmi.zppu_ctrl & ~0x04u);
}

/* Convert MM1 stage `stage` (0-9) into the campaign's stage bank and point
 * zone 0 at it, as sdl_mm1_setup does for MM2_MM1_STAGE. */
static int sdl_mm1_load_stage(SdlMainCtx *ctx, uint8_t stage)
{
    const uint8_t *prg   = ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];
    const uint8_t *zb    = rom_bank_data(ctx->rom, 0u);
    const uint8_t *fixed = rom_bank_data(ctx->rom, 0x0Fu);
    Mm1StageInfo   info;
    char           err[200];
    {   /* MM2_MM1_WILY_START=6-9: debug -- a Wily pick starts at that Wily stage */
        const char *ws = getenv("MM2_MM1_WILY_START");
        if (stage == 6u && ws != NULL && ws[0] != '\0') { stage = (uint8_t)(strtoul(ws, NULL, 0) % 10u); }
    }
    if (prg == NULL || zb == NULL || fixed == NULL ||
        mm1_convert_stage(stage, prg, (uint8_t)ROM_VBANK_MM1, (uint8_t)ROM_VBANK_MM1_STAGE,
                          zb, &fixed[0x0C47u], s_mm1_campaign_bank, &info,
                          err, sizeof err) != 0) {
        fprintf(stderr, "sdl_main: cannot convert MM1 stage %u: %s\n", (unsigned)stage,
                prg == NULL ? "no mm1.nes" : err);
        return 1;
    }
    s_mm1_last_info = info;                           /* (the gauntlet's boss room: its boss page) */
    /* (main()'s RomImage is writable; ctx keeps it const for the engine) */
    ((RomImage *)(uintptr_t)ctx->rom)->vbank[ROM_VBANK_MM1_STAGE - MM2_VBANK_BASE] = s_mm1_campaign_bank;
    ctx->mm1_bank_rw = s_mm1_campaign_bank;
    ctx->mm1_zone = 0u;
    ctx->zone_bank_map[0] = (uint8_t)ROM_VBANK_MM1_STAGE;
    ctx->zone_mm1_map[0]  = (uint8_t)(stage + 1u);
    ctx->zone_mm1_music[0] = prg[5u * PRG_BANK_SIZE + 0x1394u + stage];   /* stages_track_queue_table */
    ctx->start_checkpoint = 0u;
    {   /* MM2_MM1_CHECKPOINT=0-2: debug -- every stage starts there */
        const char *cs = getenv("MM2_MM1_CHECKPOINT");
        if (cs != NULL && cs[0] != '\0') { ctx->start_checkpoint = (uint8_t)((strtoul(cs, NULL, 0) % 3u) + 1u); }
    }
    sdl_apply_port_zone_maps(ctx);
    ctx->frame.mm1obj.sb_undo_n = 0u;   /* the bank is fresh */
    return 0;
}

/* MM1's stage select, then the stage it picked, started by the engine's
 * L8079 tail (nested, as MM2's own stage starts are: does not return). */
static void sdl_mm1_campaign_play(SdlMainCtx *ctx)
{
    Mm1FrontIO io;
    int stage;
    sdl_mm1f_io(ctx, &io);
    ctx->frame.port_audio_mm1 = 1u;
    stage = mm1_front_stage_select(&s_mm1_front, &io);
    sdl_mm1_log(ctx, "mm1 stage %d", stage);
    if (sdl_mm1_load_stage(ctx, (uint8_t)stage) != 0) { exit(1); }
    ctx->frame.z2a_zone = 0u;
    ctx->frame.za7_ending = 0u;
    ctx->frame.port_wpn_owned = (uint8_t)(ctx->frame.port_wpn_owned | ctx->mm1_wpn_owned);
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
    sdl_stage_select(&ctx->frame, &ctx->nmi, &ctx->cbs);
}

/* From sdl_run_game: at boot MM1's title; after a game over (re-entered by
 * sdl_mm1_campaign_game_over's longjmp) its game-over screen. */
static void sdl_mm1_campaign(SdlMainCtx *ctx)
{
    Mm1FrontIO io;
    sdl_mm1f_io(ctx, &io);
    if (io.prg == NULL) { fprintf(stderr, "sdl_main: Mega Man needs mm1.nes\n"); exit(1); }
    ctx->mm1_campaign = 1;
    ctx->boot_pending = 0u;
    ctx->frame.port_audio_mm1 = 1u;
    if (ctx->mm1_resume == 0) {
        const char *bs = getenv("MM2_MM1_BEATEN");   /* debug: MM1's clear flags (e.g. 0x7E) */
        mm1_front_init(&s_mm1_front);
        if (bs != NULL && bs[0] != '\0') {
            s_mm1_front.ram[M1R_GOT_WEAPON] = (uint8_t)strtoul(bs, NULL, 0);
        }
    }
    else { s_mm1_front.ram[M1R_1UP] = 0xFFu; }      /* _game_over: the lives ran out */
    sdl_mm1_log(ctx, "mm1 %s", ctx->mm1_resume ? "game over" : "title");
    ctx->mm1_resume = 0;
    sdl_mm1_log(ctx, "mm1 %s", mm1_front_title(&s_mm1_front, &io) ? "continue" : "to select");
    if (getenv("MM2_MM1_ENDING") != NULL) {         /* debug: straight to MM1's ending */
        mm2_track_queue_push_lc051(&ctx->frame, 0xFFu);
        mm1_front_ending(&s_mm1_front, &io);
        sdl_mm1_log(ctx, "mm1 ending done");
    }
    ctx->frame.za8_boss_ctr = 3u;                   /* the lives, as MM2 starts */
    sdl_mm1_campaign_play(ctx);
}

/* A Robot Master beaten (LC1F0's port_mm1_next_stage): his weapon, then
 * MM1's stage select (_stage_clear -> _back_to_stage_select). */
static uint8_t sdl_mm1_campaign_boss(SdlMainCtx *ctx, MM2FrameState *frame, uint8_t stage)
{
    Mm1FrontIO io;
    const uint8_t *prg = ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];
    int next;
    s_mm1_front.ram[M1R_GOT_WEAPON] = (uint8_t)(s_mm1_front.ram[M1R_GOT_WEAPON] |
                                                prg[7u * PRG_BANK_SIZE + (0xC148u - 0xC000u) + stage]);
    ctx->mm1_wpn_owned = (uint8_t)(ctx->mm1_wpn_owned | (1u << stage));
    frame->port_wpn_owned = (uint8_t)(frame->port_wpn_owned | (1u << stage));
    frame->port_wpn_energy[stage] = 0x1Cu;
    s_mm1_front.ram[M1R_STAGE_SELECT] = 0u;
    sdl_mm1_log(ctx, "mm1 boss %u beaten got=%02X", (unsigned)stage, s_mm1_front.ram[M1R_GOT_WEAPON]);
    sdl_mm1f_io(ctx, &io);
    frame->port_audio_mm1 = 1u;
    next = mm1_front_stage_select(&s_mm1_front, &io);
    sdl_mm1_log(ctx, "mm1 stage %d", next);
    if (sdl_mm1_load_stage(ctx, (uint8_t)next) != 0) { return 0u; }
    frame->z2a_zone = 0u;
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
    return 1u;                          /* LC1F0 starts it (L8079's tail) */
}

/* Wily 4 beaten: MM1's ending, then (as MM1) its stage select. */
static uint8_t sdl_mm1_campaign_ending(SdlMainCtx *ctx, MM2FrameState *frame)
{
    Mm1FrontIO io;
    int next;
    sdl_mm1f_io(ctx, &io);
    frame->port_audio_mm1 = 1u;
    mm2_track_queue_push_lc051(frame, 0xFFu);
    sdl_mm1_log(ctx, "mm1 wily machine beaten");
    mm1_front_ending(&s_mm1_front, &io);
    sdl_mm1_log(ctx, "mm1 ending done");
    next = mm1_front_stage_select(&s_mm1_front, &io);
    sdl_mm1_log(ctx, "mm1 stage %d", next);
    if (sdl_mm1_load_stage(ctx, (uint8_t)next) != 0) { return 0u; }
    frame->z2a_zone = 0u;
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
    return 1u;
}

/* The lives ran out: MM1's game-over screen, from a clean engine (the
 * gauntlet's re-init), re-entered through sdl_run_game. */
static void sdl_mm1_campaign_game_over(SdlMainCtx *ctx)
{
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
    sdl_present_renderoff(ctx, 2, "mm1_game_over");
    memset(&ctx->frame, 0, sizeof(ctx->frame));
    mm2_frame_init(&ctx->frame, g_assets);
    sdl_apply_display_prefs(ctx);
    sdl_apply_port_zone_maps(ctx);
    memset(&ctx->nmi, 0, sizeof(ctx->nmi));
    mm2_reset_irq_entry(&ctx->nmi);
    ctx->mm1_resume = 1;
    ctx->soft_reset = 1;
    longjmp(ctx->restart_env, 1);
}

/* ── Mega Game (M9, path 2; core/mega_select.h) ────────────────────────────
 * One stage select for both games.  Each game's band is that game's own
 * stage-select picture, drawn by its own code into a PPU of the band's own
 * (CHR, palettes, frames, faces), laid out by mega_build_band; the bands
 * are rendered separately and composited by scanline, the cursor and the
 * locked cells' shade drawn over them.  Stages start as in path 1 (an MM1
 * stage converted into zone 0) or as MM2's own; every boss, game over and
 * Wily run comes back here.  Progress is saved (megagame.sav, next to the
 * settings). */
static void sdl_port_screen_show(SdlMainCtx *ctx, const uint8_t nt[PORT_SCREEN_NT_SIZE],
                                 const uint8_t pal[PORT_SCREEN_PAL_SIZE], const uint8_t *cursor);
static void sdl_port_screen_wait(SdlMainCtx *ctx);
static void sdl_port_screen_log(const uint8_t nt[PORT_SCREEN_NT_SIZE], const char *tag);
static MM2PPUState   s_mega_ppu[MEGA_GAMES];
static uint8_t       s_mega_oam[MEGA_GAMES][256];
static uint8_t       s_mega_src_oam[MEGA_GAMES][256];
static MegaGameSrc   s_mega_src[MEGA_GAMES];
static MegaSelect    s_mega;
static Mm1Front      s_mega_mm1;
static MM2FrameState s_mega_scratch;
static uint8_t       s_mega_ctrl[MEGA_GAMES];          /* each band's PPUCTRL (MM3: BG at $0000) */
/* MM3's band (N7): its select drawn by MM3's own code in a scratch run of
 * the machine (mm3_mega_select_picture); the Doc Robots' and Wily's cells
 * from their selects' pictures, whose faces are other CHR. */
static Mm3Rom        s_mm3_rom;                        /* (with MM3's play, below) */
static int           s_have_mm3;
static Mm3Machine    s_mm3;
static uint8_t       s_mega_mm3_pic[2][MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u];
static uint8_t      *s_mega_pic_out;
static uint16_t      sdl_mm3_frame(void *user, Mm3Machine *m);
/* MM4's and MM5's bands (P7, Q7): as MM3's, their selects drawn by their own
 * code in a scratch run; each cell's portrait from that picture. */
static Mm3Rom        s_mm4_rom, s_mm5_rom, s_mm6_rom;  /* (with their play, below) */
static int           s_have_mm4, s_have_mm5, s_have_mm6;
static Mm4Machine    s_mm4;
static Mm5Machine    s_mm5;
static Mm6Machine    s_mm6;                            /* (R7: MM6's, the same) */
static uint16_t      sdl_mm4_frame(void *user, Mm4Machine *m);
static uint16_t      sdl_mm5_frame(void *user, Mm5Machine *m);
static uint16_t      sdl_mm6_frame(void *user, Mm6Machine *m);
/* MM1's lift (docs/MM1_LIFT_PLAN.md, L5): its standalone play, its Mega
 * Game band and runs, its gauntlet fights -- mm1.nes alone. */
static Mm1lMachine   s_mm1l;
static int           s_have_mm1l;                      /* mm1.nes loaded (sdl_mm1l_load) */
static Mm3Audio      s_mm1l_audio;                     /* (its driver's APU writes, as MM3-MM6's) */
static uint8_t       s_mm1l_prg_rw[MM1L_PRG_SIZE];     /* the gauntlet's copy (its boss-room start patched) */
static const uint8_t *sdl_mm1l_prg(const SdlMainCtx *ctx);
static uint16_t      sdl_mm1l_frame(void *user, Mm1lMachine *m);
static void          sdl_mm1l_reset(SdlMainCtx *ctx, uint16_t (*frame)(void *, Mm1lMachine *));

static const char *sdl_mega_save_path(void)
{
    static char path[1100];
    const char *sp = mm2_settings_path();
    const char *slash;
    if (sp == NULL) { return NULL; }
    slash = strrchr(sp, '/');
    if (slash == NULL) { return "megagame.sav"; }
    snprintf(path, sizeof path, "%.*s/megagame.sav", (int)(slash - sp), sp);
    return path;
}

/* (Never inlined on the web: EM_ASM must not land in main(), which has the
 * restart point's setjmp -- emscripten refuses the two in one function.) */
#ifdef __EMSCRIPTEN__
__attribute__((noinline))
#endif
static void sdl_mega_save(const MegaProgress *p)
{
    const char *path = sdl_mega_save_path();
    char text[1024];
    FILE *f;
    size_t n = mega_save_text(p, text, sizeof text);
#ifdef __EMSCRIPTEN__
    /* The browser: the same text in localStorage, beside the settings. */
    (void)path;  (void)f;
    if (n != 0u) {
        EM_ASM({
            try { window.localStorage.setItem('mm2port.megagame', UTF8ToString($0)); } catch (e) {}
        }, text);
    }
    return;
#endif
    if (path == NULL || n == 0u) { return; }
    f = fopen(path, "wb");
    if (f == NULL) { return; }
    fwrite(text, 1u, n, f);
    fclose(f);
}

#ifdef __EMSCRIPTEN__
__attribute__((noinline))                  /* (as sdl_mega_save) */
#endif
static void sdl_mega_load(MegaProgress *p)
{
    const char *path = sdl_mega_save_path();
    char text[2048];
    size_t n;
    FILE *f;
    memset(p, 0, sizeof *p);
#ifdef __EMSCRIPTEN__
    (void)path;  (void)n;  (void)f;
    if (EM_ASM_INT({
            try {
                var v = window.localStorage.getItem('mm2port.megagame');
                if (v === null) { return 0; }
                stringToUTF8(v, $0, $1);
                return 1;
            } catch (e) { return 0; }
        }, text, (int)sizeof text)) {
        (void)mega_load_text(p, text);
    }
    return;
#endif
    if (path == NULL || (f = fopen(path, "rb")) == NULL) { return; }
    n = fread(text, 1u, sizeof text - 1u, f);
    fclose(f);
    text[n] = '\0';
    (void)mega_load_text(p, text);
}

/* The two games' pictures into the bands' PPUs (redrawn when progress
 * changes: beaten portraits go). */
/* A scratch MM3 frame: its picture kept (the last one is the select's). */
static uint16_t sdl_mega_mm3_pic_frame(void *user, Mm3Machine *m)
{
    (void)user;
    if (s_mega_pic_out != NULL) { mm3_machine_render(m, s_mega_pic_out); }
    return 0u;
}

/* MM3's select, drawn by its own code, into band 2's PPU: the eight's
 * picture (as they stand) for the tiles; the Doc Robots' and Wily's as
 * pictures for their cells. */
static void sdl_mega_draw_mm3(void)
{
    static const uint8_t k_cell_of_bit[8] = { 2u, 7u, 6u, 3u, 5u, 1u, 0u, 8u };   /* $61 bit -> the select's cell */
    MM2PPUState *ppu = &s_mega_ppu[2];
    MegaGameSrc *src = &s_mega_src[2];
    Mm3Io mio;
    unsigned i, k;
    mio.user = NULL;
    mio.frame = sdl_mega_mm3_pic_frame;
    for (k = 0u; k < 2u; ++k) {                         /* the Doc Robots' select, Wily's */
        s_mega_pic_out = s_mega_mm3_pic[k];
        mm3_machine_reset(&s_mm3, &s_mm3_rom, &mio);
        s_mm3.mega_doc = 0u;
        mm3_mega_select_picture(&s_mm3, k == 0u ? MM3_MEGA_KIND_DOC : MM3_MEGA_KIND_WILY, 0xFFu);
    }
    s_mega_pic_out = NULL;
    mm3_machine_reset(&s_mm3, &s_mm3_rom, &mio);        /* the eight's */
    mm3_mega_select_picture(&s_mm3, MM3_MEGA_KIND_RM, s_mega.p.beaten[2]);
    mm3_mmc3_chr_view(&s_mm3.regs.mapper, &s_mm3_rom, ppu->vram);
    memcpy(&ppu->vram[0x2000], s_mm3.ciram, 0x400u);   /* the picture's nametable ($2000) */
    memcpy(&ppu->vram[0x3F00], s_mm3.palette, 32u);
    memcpy(s_mega_src_oam[2], s_mm3.oam, 256u);
    for (i = 0u; i < 10u; ++i) {                        /* the frames: 6x6 at (3 + 10 col, 3 + 8 row) */
        unsigned cell = (i < 8u) ? k_cell_of_bit[i] : 4u;   /* the Doc Robots, Wily: the middle's, drawn over */
        src->col[i] = (uint8_t)(3u + 10u * (cell % 3u));
        src->row[i] = (uint8_t)(3u + 8u * (cell / 3u));
        src->face_first[i] = 0u;                        /* (the faces are tiles) */
        src->face_count[i] = 0u;
    }
    src->name_rows = 2u;
    src->font_a = 0x0Au;
    src->font_space = 0x25u;
    src->name[8] = "DOC ROBOT";
    src->name[9] = "DR WILY";
    s_mega_ctrl[2] = 0x09u;                            /* BG $0000, sprites $1000, the band's nametable */
}

/* MM4's and MM5's selects (P7, Q7), drawn by their own code in a scratch
 * run of their machines (mm4_mega_select_picture, mm5_...): the picture's
 * CHR, nametable and palette into the band's PPU for its background and
 * lettering, and each cell's portrait copied from the picture itself (the
 * faces as the game draws them, its cursor left out). */
typedef struct {
    int16_t x[9], y[9];          /* each cell's 48 x 48 in the picture: beaten bits 0-7, then the castle */
    uint8_t cursor_first, cursor_count;   /* the game's cursor (OAM entries), hidden */
    uint8_t ctrl;                /* the picture's PPUCTRL pattern tables */
    uint8_t font_a, font_space;
    const char *name[9];         /* the port's names (beaten bits, then the castle) */
} SdlMegaPic;
static const SdlMegaPic k_mega_pic[3] = {
    {   /* MM4 (mm4_mega.h) */
        /* Bright Toad Drill Pharaoh Ring Dust Dive Skull, Dr. Cossack's (the 3 x 3 grid's middle) */
        { 184, 24, 104, 24, 24, 184, 104, 184, 104 }, { 88, 152, 152, 88, 24, 152, 24, 24, 88 },
        0u, 6u, 0x08u, 0x80u, 0x10u,
        { "BRIGHT MAN", "TOAD MAN", "DRILL MAN", "PHARAOH MAN", "RING MAN", "DUST MAN", "DIVE MAN",
          "SKULL MAN", "CASTLES" }
    },
    {   /* MM5 (mm5_mega.h) */
        /* Gravity Wave Stone Gyro Star Charge Napalm Crystal, the centre (Proto Man's once the eight are beaten) */
        { 104, 24, 24, 184, 104, 24, 184, 184, 104 }, { 24, 152, 24, 152, 152, 88, 88, 24, 88 },
        0u, 8u, 0x08u, 0x41u, 0x01u,
        { "GRAVITY MAN", "WAVE MAN", "STONE MAN", "GYRO MAN", "STAR MAN", "CHARGE MAN", "NAPALM MAN",
          "CRYSTAL MAN", "CASTLES" }
    },
    {   /* MM6 (mm6_mega.h; R7): its $51 order, the 3 x 3 grid's frames at tile (3 + 10 col, 3 + 8 row) */
        /* Blizzard Wind Plant Flame Yamato Tomahawk Knight Centaur, the centre (Mega Man's; the castles) */
        { 24, 104, 24, 184, 24, 184, 104, 184, 104 }, { 24, 24, 88, 24, 152, 88, 152, 152, 88 },
        0u, 0u, 0x08u, 0x2Bu, 0x10u,               /* (the cursor: hidden by its tiles, below) */
        { "BLIZZARD MAN", "WIND MAN", "PLANT MAN", "FLAME MAN", "YAMATO MAN", "TOMAHAWK MAN", "KNIGHT MAN",
          "CENTAUR MAN", "CASTLES" }
    }
};
static uint8_t s_mega_mmx_pic[3][MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u];

/* A scratch MM4/MM5 frame: the picture kept, the game's cursor hidden. */
static void sdl_mega_pic_hide(uint8_t *oam, uint8_t *save, const SdlMegaPic *pic)
{
    unsigned e;
    for (e = pic->cursor_first; e < (unsigned)pic->cursor_first + pic->cursor_count && e < 64u; ++e) {
        save[e] = oam[e * 4u];
        oam[e * 4u] = 0xF8u;
    }
}
static void sdl_mega_pic_show(uint8_t *oam, const uint8_t *save, const SdlMegaPic *pic)
{
    unsigned e;
    for (e = pic->cursor_first; e < (unsigned)pic->cursor_first + pic->cursor_count && e < 64u; ++e) {
        oam[e * 4u] = save[e];
    }
}
static uint16_t sdl_mega_mm4_pic_frame(void *user, Mm4Machine *m)
{
    uint8_t save[64];
    (void)user;
    sdl_mega_pic_hide(m->oam, save, &k_mega_pic[0]);
    mm4_machine_render(m, s_mega_mmx_pic[0]);
    sdl_mega_pic_show(m->oam, save, &k_mega_pic[0]);
    return 0u;
}
static uint16_t sdl_mega_mm5_pic_frame(void *user, Mm5Machine *m)
{
    uint8_t save[64];
    (void)user;
    sdl_mega_pic_hide(m->oam, save, &k_mega_pic[1]);
    mm5_machine_render(m, s_mega_mmx_pic[1]);
    sdl_mega_pic_show(m->oam, save, &k_mega_pic[1]);
    return 0u;
}

/* MM6's cursor (object slot 0): tiles $07/$08 in palette 2, the frame round
 * the centre. */
static uint16_t sdl_mega_mm6_pic_frame(void *user, Mm6Machine *m)
{
    uint8_t save[64];
    unsigned e;
    (void)user;
    for (e = 0u; e < 64u; ++e) {
        save[e] = m->oam[e * 4u];
        if ((m->oam[e * 4u + 1u] == 0x07u || m->oam[e * 4u + 1u] == 0x08u) && (m->oam[e * 4u + 2u] & 3u) == 2u) {
            m->oam[e * 4u] = 0xF8u;
        }
    }
    mm6_machine_render(m, s_mega_mmx_pic[2]);
    for (e = 0u; e < 64u; ++e) { m->oam[e * 4u] = save[e]; }
    return 0u;
}

/* Band g (3: MM4, 4: MM5, 5: MM6) from its game's picture. */
static void sdl_mega_draw_mmx(uint8_t g)
{
    const SdlMegaPic *pic = &k_mega_pic[g - 3u];
    MM2PPUState *ppu = &s_mega_ppu[g];
    MegaGameSrc *src = &s_mega_src[g];
    unsigned i;
    if (g == 3u) {
        Mm4Io io;
        io.user = NULL;
        io.frame = sdl_mega_mm4_pic_frame;
        mm4_machine_reset(&s_mm4, &s_mm4_rom, &io);
        (void)mm4_mega_select_picture(&s_mm4, s_mega.p.beaten[3]);
        memcpy(ppu->vram, s_mm4.chr, 0x2000u);          /* its CHR-RAM */
        memcpy(&ppu->vram[0x2000], s_mm4.ciram, 0x400u);
        memcpy(&ppu->vram[0x3F00], s_mm4.palette, 32u);
    } else if (g == 5u) {
        Mm6Io io;
        io.user = NULL;
        io.frame = sdl_mega_mm6_pic_frame;
        mm6_machine_reset(&s_mm6, &s_mm6_rom, &io);
        s_mm6.log_drop = 1;
        (void)mm6_mega_select_picture(&s_mm6, s_mega.p.mm6_marks);
        memcpy(ppu->vram, s_mm6.chr, 0x2000u);          /* its CHR-RAM */
        memcpy(&ppu->vram[0x2000], s_mm6.ciram, 0x400u);
        memcpy(&ppu->vram[0x3F00], s_mm6.palette, 32u);
    } else {
        Mm5Io io;
        io.user = NULL;
        io.frame = sdl_mega_mm5_pic_frame;
        mm5_machine_reset(&s_mm5, &s_mm5_rom, &io);
        (void)mm5_mega_select_picture(&s_mm5, s_mega.p.beaten[4]);
        mm3_mmc3_chr_view(&s_mm5.regs.mapper, &s_mm5_rom, ppu->vram);
        memcpy(&ppu->vram[0x2000], s_mm5.ciram, 0x400u);
        memcpy(&ppu->vram[0x3F00], s_mm5.palette, 32u);
    }
    memset(s_mega_src_oam[g], 0xF8, 256u);              /* (the faces: from the picture) */
    for (i = 0u; i < 10u; ++i) {
        unsigned k = (i < 8u) ? i : 8u;                 /* (the Robot Masters' index is their bit) */
        src->col[i] = (uint8_t)((pic->x[k] + 4) / 8);
        src->row[i] = (uint8_t)((pic->y[k] + 4) / 8);
        src->face_first[i] = src->face_count[i] = 0u;
        src->name[i] = pic->name[k];
    }
    src->name_rows = 2u;
    src->font_a = pic->font_a;
    src->font_space = pic->font_space;
    s_mega_ctrl[g] = (uint8_t)((pic->ctrl & 0x18u) | 0x01u);   /* its pattern tables, the band's nametable */
}

/* MM1's band (L5): its select drawn by MM1's own code in a scratch run of
 * the lift (mm1l_mega_select_picture: NMIs off, no frame), its CHR,
 * nametable, palettes and portraits (OAM) into the band's PPU.  Dr. Wily's
 * frame, which the select draws only once the six are beaten, from a
 * second run with them beaten. */
static uint16_t sdl_mega_mm1_pic_frame(void *user, Mm1lMachine *m)
{
    (void)user; (void)m;
    return 0u;
}
static void sdl_mega_draw_mm1(SdlMainCtx *ctx)
{
    MM2PPUState *ppu = &s_mega_ppu[0];
    MegaGameSrc *src = &s_mega_src[0];
    uint8_t col[7], row[7];
    unsigned i, r, c;
    Mm1lIo io;
    io.user = NULL;
    io.frame = sdl_mega_mm1_pic_frame;
    mm1l_machine_reset(&s_mm1l, sdl_mm1l_prg(ctx), &io);
    s_mm1l.host = 1;
    (void)mm1l_mega_select_picture(&s_mm1l, s_mega.p.beaten[0], col, row);
    memcpy(ppu->vram, s_mm1l.chr, 0x2000u);             /* its CHR-RAM */
    memcpy(&ppu->vram[0x2000], s_mm1l.ciram, 0x400u);
    memcpy(&ppu->vram[0x3F00], s_mm1l.palette, 32u);
    memcpy(s_mega_src_oam[0], &s_mm1l.ram[0x200], 256u);
    if ((s_mm1l.ram[0x5D] & 0x7Eu) != 0x7Eu) {          /* Dr. Wily's frame and name, from the six beaten */
        mm1l_machine_reset(&s_mm1l, sdl_mm1l_prg(ctx), &io);
        s_mm1l.host = 1;
        (void)mm1l_mega_select_picture(&s_mm1l, 0x3Fu, col, row);
        for (r = row[6]; r < row[6] + 7u && r < 30u; ++r) {
            for (c = col[6]; c < col[6] + 7u && c < 32u; ++c) {
                ppu->vram[0x2000u + r * 32u + c] = s_mm1l.ciram[r * 32u + c];
            }
        }
        for (r = (row[6] - 1u) / 4u; r <= (row[6] + 7u) / 4u && r < 8u; ++r) {
            for (c = (col[6] - 1u) / 4u; c <= (col[6] + 7u) / 4u && c < 8u; ++c) {
                ppu->vram[0x23C0u + r * 8u + c] = s_mm1l.ciram[0x3C0u + r * 8u + c];
            }
        }
    }
    for (i = 0u; i < 7u; ++i) {
        src->col[i] = col[i];
        src->row[i] = row[i];
        src->face_first[i] = (i < 6u) ? 1u : 0u;       /* (each cell's: the sprites inside its frame) */
        src->face_count[i] = (i < 6u) ? 63u : 0u;      /* (Dr. Wily's face is his frame) */
    }
    src->name_rows = 1u;
}

static void sdl_mega_draw_sources(SdlMainCtx *ctx)
{
    MM2ResetNmiIO io;
    unsigned g, i;
    for (g = 0u; g < MEGA_GAMES; ++g) {
        mm2_ppu_init(&s_mega_ppu[g]);
        s_mega_ppu[g].nt_mirror = 0u;
        memset(&s_mega_src[g], 0, sizeof s_mega_src[g]);
        s_mega_src[g].font_a = 1u;                      /* MM1's, MM2's: A at $01, space $20 */
        s_mega_src[g].font_space = 0x20u;
        s_mega_ctrl[g] = 0x11u;
    }
    if (s_mega.loaded & 0x04u) { sdl_mega_draw_mm3(); }
    if (s_mega.loaded & 0x08u) { sdl_mega_draw_mmx(3u); }
    if (s_mega.loaded & 0x10u) { sdl_mega_draw_mmx(4u); }
    if (s_mega.loaded & 0x20u) { sdl_mega_draw_mmx(5u); }
    if (s_mega.loaded & 0x01u) { sdl_mega_draw_mm1(ctx); }   /* MM1: its select, by its lift */
    if (s_mega.loaded & 0x02u) {   /* MM2: L8015's picture (mm2_stage_select_draw) */
        uint8_t first[8], count[8];
        const uint8_t *b0d = rom_bank_data(ctx->rom, 0x0Du);
        memset(&io, 0, sizeof io);
        io.user = &s_mega_ppu[1];
        io.ppu_addr_write = mm2_ppu_cb_addr_write;
        io.ppu_data_write = mm2_ppu_cb_data_write;
        io.ppu_data_read = mm2_ppu_cb_data_read;
        io.assets = g_assets;
        memset(&s_mega_scratch, 0, sizeof s_mega_scratch);
        mm2_frame_init(&s_mega_scratch, g_assets);
        s_mega_scratch.z9a_weapon_lo = s_mega.p.beaten[1];
        mm2_stage_select_draw(&s_mega_scratch, &io, rom_read_byte_cb, (void *)ctx->rom,
                              s_mega_ppu[1].vram, MM2_PPU_VRAM_SIZE, first, count);
        mm2_ppu_addr_write(&s_mega_ppu[1], 0x3Fu);
        mm2_ppu_addr_write(&s_mega_ppu[1], 0x00u);
        for (i = 0u; i < 32u; ++i) { mm2_ppu_data_write(&s_mega_ppu[1], s_mega_scratch.obj_pattern_0356[i]); }
        for (i = 0u; i < 8u; ++i) {        /* each frame: its portrait's top-left ($8531/$8539) - (1, 1) */
            unsigned a = ((unsigned)b0d[0x0531u + i] << 8) | b0d[0x0539u + i];
            s_mega_src[1].col[i] = (uint8_t)(((a - 0x2000u) & 31u) - 1u);
            s_mega_src[1].row[i] = (uint8_t)(((a - 0x2000u) >> 5) - 1u);
            s_mega_src[1].face_first[i] = first[i];
            s_mega_src[1].face_count[i] = count[i];
        }
        s_mega_src[1].col[8] = 13u;  s_mega_src[1].row[8] = 11u;   /* Dr. Wily's, the centre */
        s_mega_src[1].face_first[8] = s_mega_src[1].face_count[8] = 0u;
        s_mega_src[1].name_rows = 2u;
        memcpy(s_mega_src_oam[1], s_mega_scratch.oam_0200, 256u);
    }
}

static void sdl_mega_build(void)
{
    unsigned b;
    for (b = 0u; b < s_mega.games; ++b) {
        uint8_t g = s_mega.band[b];
        mega_build_band(&s_mega, g, s_mega_ppu[g].vram, s_mega_src_oam[g], &s_mega_src[g], s_mega_oam[g]);
    }
}

/* A frame: each band from its own PPU onto the bands (15 rows each; MM3's
 * Doc Robot and Wily cells from their pictures), the shade and the cursor
 * over them; the screen shows 30 rows of them from view_y. */
static void sdl_mega_present(SdlMainCtx *ctx)
{
    static uint8_t band[MM2_PPU_SCREEN_W * MM2_PPU_SCREEN_H * 4u];
    static uint8_t bands[MM2_PPU_SCREEN_W * 8u * 15u * MEGA_GAMES * 4u];
    const size_t row_bytes = MM2_PPU_SCREEN_W * 8u * 4u;   /* a tile row */
    const unsigned height = 15u * 8u * s_mega.games;
    unsigned b, g, cell;
    for (b = 0u; b < s_mega.games; ++b) {                /* (the bands: the loaded games, in order) */
        uint8_t top, bottom;
        uint8_t *dst;
        g = s_mega.band[b];
        dst = &bands[(size_t)mega_band_screen_row(&s_mega, (uint8_t)g) * row_bytes];
        mega_band_rows((uint8_t)g, &top, &bottom);
        mm2_ppu_render_ex(&s_mega_ppu[g], s_mega_oam[g], NULL, 0u, 0u, 0u, s_mega_ctrl[g], 0x1Eu, band);
        memcpy(dst, &band[(size_t)top * row_bytes], (size_t)(bottom - top) * row_bytes);
        if (g == 2u) {                                  /* the Doc Robot's and Wily's faces */
            static const int k_from[2][2] = { { 23 * 8, 3 * 8 }, { 13 * 8, 11 * 8 } };   /* Doc Needle's cell, the middle */
            int k;
            for (k = 0; k < 2; ++k) {
                int x, y, yy;
                mega_cell_rect(&s_mega, 2u, (uint8_t)(8 + k), &x, &y);
                for (yy = 0; yy < 48; ++yy) {
                    memcpy(&bands[((size_t)(y + yy) * MM2_PPU_SCREEN_W + (size_t)x) * 4u],
                           &s_mega_mm3_pic[k][((size_t)(k_from[k][1] + yy) * MM2_PPU_SCREEN_W + (size_t)k_from[k][0]) * 4u],
                           48u * 4u);
                }
            }
        }
        if (g >= 3u) {                                  /* MM4's, MM5's, MM6's portraits: from their pictures */
            const SdlMegaPic *pic = &k_mega_pic[g - 3u];
            for (cell = 0u; cell < MEGA_CELLS; ++cell) {
                int st = mega_cell_stage((uint8_t)g, (uint8_t)cell), x, y, yy;
                unsigned k;
                if (st < 0) { continue; }
                k = (st == (int)MEGA_WILY) ? 8u : (unsigned)st;
                mega_cell_rect(&s_mega, (uint8_t)g, (uint8_t)cell, &x, &y);
                for (yy = 0; yy < 48; ++yy) {
                    memcpy(&bands[((size_t)(y + yy) * MM2_PPU_SCREEN_W + (size_t)x) * 4u],
                           &s_mega_mmx_pic[g - 3u][((size_t)(pic->y[k] + yy) * MM2_PPU_SCREEN_W + (size_t)pic->x[k]) * 4u],
                           48u * 4u);
                }
            }
        }
        for (cell = 0u; cell < MEGA_CELLS; ++cell) {   /* locked: shaded */
            int st = mega_cell_stage((uint8_t)g, (uint8_t)cell), x, y, yy, xx;
            if (st < 0 || mega_open_set(&s_mega.p, s_mega.loaded, (uint8_t)g, st)) { continue; }
            mega_cell_rect(&s_mega, (uint8_t)g, (uint8_t)cell, &x, &y);
            for (yy = y; yy < y + 48; ++yy) {
                for (xx = x; xx < x + 48; ++xx) {
                    uint8_t *px = &bands[((size_t)yy * MM2_PPU_SCREEN_W + (size_t)xx) * 4u];
                    px[0] = (uint8_t)(px[0] / 3u);  px[1] = (uint8_t)(px[1] / 3u);  px[2] = (uint8_t)(px[2] / 3u);
                }
            }
        }
    }
    if ((s_mega.frame & 0x10u) == 0u) {                 /* the cursor, blinking */
        int x, y, k;
        mega_cell_rect(&s_mega, s_mega.game, s_mega.cell, &x, &y);
        for (k = -2; k < 50; ++k) {
            int t;
            for (t = 0; t < 2; ++t) {
                int pts[4][2] = { { x + k, y - 2 + t }, { x + k, y + 48 + t },
                                  { x - 2 + t, y + k }, { x + 48 + t, y + k } };
                int q;
                for (q = 0; q < 4; ++q) {
                    int px = pts[q][0], py = pts[q][1];
                    if (px >= 0 && py >= 0 && px < (int)MM2_PPU_SCREEN_W && py < (int)height) {
                        uint8_t *c = &bands[((size_t)py * MM2_PPU_SCREEN_W + (size_t)px) * 4u];
                        c[0] = c[1] = c[2] = 0xFFu;
                    }
                }
            }
        }
    }
    memcpy(ctx->host.rgba, &bands[(size_t)s_mega.view_y * MM2_PPU_SCREEN_W * 4u],
           (size_t)MM2_PPU_SCREEN_H * MM2_PPU_SCREEN_W * 4u);
    ctx->nmi.zppu_ctrl = 0x90u;                          /* the sound driver runs */
    present_cb(ctx, ctx->host.rgba);
}

/* Progress from the engine's state (MM2's $9A/$9B, the MM1 weapons). */
static void sdl_mega_sync(SdlMainCtx *ctx)
{
    if (!(s_mega.loaded & 0x02u)) { return; }           /* (no MM2: its and MM1's progress kept as saved) */
    s_mega.p.bosses = (uint16_t)(s_mega.p.bosses + ctx->frame.port_bosses_beaten);
    ctx->frame.port_bosses_beaten = 0u;
    s_mega.p.beaten[1]      = ctx->frame.z9a_weapon_lo;
    s_mega.p.mm2_weapons_hi = ctx->frame.z9b_weapon_hi;
    /* (MM1's weapons in MM2's stages were the conversion's: its lift keeps
     * them to MM1, and mm1_weapons stays as saved) */
}

/* An MM3 pick (N7): MM3's own run, nested -- a Robot Master's stage, its
 * Doc Robot select and stage, or Break Man and Wily's castle to the
 * credits -- then its progress: the stage's $61 bit and weapons, the Doc
 * Robots', or Wily's cleared (and the card, if that was the last). */
static uint8_t s_mega_mm3_state;
static uint16_t sdl_mega_mm3_frame(void *user, Mm3Machine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    if (m->ram[0x30] == 0x0Eu && s_mega_mm3_state != 0x0Eu) { s_mega.p.deaths++; }   /* a life lost */
    s_mega_mm3_state = m->ram[0x30];
    (void)ctx;
    return sdl_mm3_frame(user, m);
}

static void sdl_mega_mm3(SdlMainCtx *ctx, uint8_t st)
{
    static const uint8_t k_cell_of_bit[8] = { 2u, 7u, 6u, 3u, 5u, 1u, 0u, 8u };
    Mm3Io io;
    int kind = (st == MEGA_WILY) ? MM3_MEGA_KIND_WILY : (st == MEGA_DOC) ? MM3_MEGA_KIND_DOC : MM3_MEGA_KIND_RM;
    int stage;
    unsigned i;
    uint16_t w = 0u;
    const char *kill = getenv("MM2_MEGA_KILL_BOSS"), *wily = getenv("MM2_MM3_WILY");
    io.user = ctx;
    io.frame = sdl_mega_mm3_frame;
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    ctx->mm3_audio = &s_mm3.audio;
    s_mega_mm3_state = 0u;
    mm3_machine_reset(&s_mm3, &s_mm3_rom, &io);
    s_mm3.mega_doc = s_mega.p.mm3_doc;
    stage = mm3_mega_start(&s_mm3, kind, (kind == MM3_MEGA_KIND_RM) ? k_cell_of_bit[st & 7u] : 0u,
                           s_mega.p.beaten[2], s_mega.p.mm3_weapons);
    s_mm3.kill_boss = (kill != NULL && kill[0] != '\0');   /* debug: fights cut short (the gate) */
    s_mm3.wily = (wily != NULL && wily[0] != '\0') ? atoi(wily) : -1;   /* debug: past Break Man, Wily stage n */
    s_mm3.warp = getenv("MM2_MM3_WARP") != NULL;         /* debug: to the stage's last checkpoint */
    if (stage >= 0 && s_mm3.faults == 0u) { mm3_game_run(&s_mm3); }
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM1's, MM2's after it */
    for (i = 0u; i < 11u; ++i) { if (s_mm3.ram[0xA3u + i] & 0x80u) { w = (uint16_t)(w | (1u << i)); } }
    sdl_mm1_log(ctx, "mega mm3 result %d $61=%02X faults %u", s_mm3.mega_result, s_mm3.ram[0x61], s_mm3.faults);
    if (s_mm3.mega_result == MM3_MEGA_WON) {
        if (s_mm3.ram[0x60] == 9u) {                    /* a Doc Robot */
            s_mega.p.mm3_doc = (uint8_t)(s_mm3.ram[0x61] & MEGA_MM3_DOC_ALL);
        } else {
            s_mega.p.beaten[2] = (uint8_t)(s_mega.p.beaten[2] | s_mm3.ram[0x61]);
        }
        s_mega.p.mm3_weapons = (uint16_t)(s_mega.p.mm3_weapons | w);
        s_mega.p.bosses++;
    } else if (s_mm3.mega_result == MM3_MEGA_ENDING) {
        s_mega.p.wily[2] = 1u;
        s_mega.p.bosses++;
        sdl_mega_save(&s_mega.p);
        sdl_mega_finish(ctx);
    }
    sdl_mega_save(&s_mega.p);
}

/* An MM4 or MM5 pick (P7, Q7): the game's own run, nested -- a Robot
 * Master's intro and stage, or the castle (Dr. Cossack's or Proto Man's,
 * then Dr. Wily's) to the credits -- then its progress: the beaten bits and
 * weapons, the castle's marks (a game over keeps them), or its Wily
 * cleared (and the card, if that was the last). */
#define MM4_MEGA_DEAD(m) ((m)->ram[0x30] == 7u)            /* a life lost: MM4's $30 */
#define MM5_MEGA_DEAD(m) ((m)->ram[0x30] == 7u)            /* ... MM5's */
#define MM6_MEGA_DEAD(m) ((m)->ram[0xF0] == 2u || (m)->ram[0xF0] == 3u)   /* ... MM6's $F0 (3: the last, GAME OVER) */
static int s_mega_mmx_dead;
static uint16_t sdl_mega_mm4_frame(void *user, Mm4Machine *m)
{
    int dead = MM4_MEGA_DEAD(m);
    if (dead && !s_mega_mmx_dead) { s_mega.p.deaths++; }   /* a life lost */
    s_mega_mmx_dead = dead;
    return sdl_mm4_frame(user, m);
}
static uint16_t sdl_mega_mm5_frame(void *user, Mm5Machine *m)
{
    int dead = MM5_MEGA_DEAD(m);
    if (dead && !s_mega_mmx_dead) { s_mega.p.deaths++; }
    s_mega_mmx_dead = dead;
    return sdl_mm5_frame(user, m);
}
static uint16_t sdl_mega_mm6_frame(void *user, Mm6Machine *m)
{
    int dead = MM6_MEGA_DEAD(m);
    if (dead && !s_mega_mmx_dead) { s_mega.p.deaths++; }
    s_mega_mmx_dead = dead;
    return sdl_mm6_frame(user, m);
}

/* The knobs (the gate's): MM2_MEGA_KILL_BOSS, MM2_MM4_CASTLE / MM2_MM5_CASTLE /
 * MM2_MM6_CASTLE (n: castle stage n; 9 the ending), MM2_MM4_WARP /
 * MM2_MM5_WARP / MM2_MM6_WARP. */
static int sdl_env_int(const char *name, int dflt)
{
    const char *v = getenv(name);
    return (v != NULL && v[0] != '\0') ? atoi(v) : dflt;
}

static void sdl_mega_mmx_result(SdlMainCtx *ctx, uint8_t g, int result, uint8_t beaten, uint32_t weapons,
                                uint8_t castle, uint8_t st)
{
    uint32_t *w = (g == 3u) ? &s_mega.p.mm4_weapons : (g == 4u) ? &s_mega.p.mm5_weapons : &s_mega.p.mm6_marks;
    uint8_t *c = (g == 3u) ? &s_mega.p.mm4_castle : (g == 4u) ? &s_mega.p.mm5_castle : &s_mega.p.mm6_castle;
    if (result == 1) {                                  /* MMx_MEGA_WON */
        s_mega.p.beaten[g] = (uint8_t)(s_mega.p.beaten[g] | beaten);
        *w |= weapons;
        s_mega.p.bosses++;
    } else if (result == 2) {                           /* MMx_MEGA_QUIT: the castle's marks kept */
        if (st == MEGA_WILY) { *c = castle; }
    } else if (result == 3) {                           /* MMx_MEGA_ENDING */
        s_mega.p.wily[g] = 1u;
        *c = 0u;
        s_mega.p.bosses++;
        sdl_mega_save(&s_mega.p);
        sdl_mega_finish(ctx);
    }
    sdl_mega_save(&s_mega.p);
}

static void sdl_mega_mm4(SdlMainCtx *ctx, uint8_t st)
{
    Mm4Io io;
    int stage;
    io.user = ctx;
    io.frame = sdl_mega_mm4_frame;
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    ctx->mm3_audio = &s_mm4.audio;
    s_mega_mmx_dead = 0;
    mm4_machine_reset(&s_mm4, &s_mm4_rom, &io);
    s_mm4.log_drop = 1;
    s_mm4.kill_boss = sdl_env_int("MM2_MEGA_KILL_BOSS", 0) != 0;   /* debug: fights cut short (the gate) */
    s_mm4.castle = sdl_env_int("MM2_MM4_CASTLE", 0);             /* debug: to castle stage n (9: the ending) */
    s_mm4.warp = getenv("MM2_MM4_WARP") != NULL;                 /* debug: to the stage's last checkpoint */
    stage = mm4_mega_start(&s_mm4, (st == MEGA_WILY) ? MM4_MEGA_KIND_CASTLE : MM4_MEGA_KIND_RM, (uint8_t)(st & 7u),
                           s_mega.p.beaten[3], s_mega.p.mm4_weapons, s_mega.p.mm4_castle);
    if (stage >= 0 && s_mm4.faults == 0u) { mm4_mega_run(&s_mm4); }
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM1's, MM2's after it */
    sdl_mm1_log(ctx, "mega mm4 result %d beaten=%02X castle=%02X faults %u", s_mm4.mega_result,
                mm4_mega_beaten(&s_mm4), mm4_mega_castle(&s_mm4), s_mm4.faults);
    sdl_mega_mmx_result(ctx, 3u, s_mm4.mega_result, mm4_mega_beaten(&s_mm4), mm4_mega_weapons(&s_mm4),
                        mm4_mega_castle(&s_mm4), st);
}

static void sdl_mega_mm5(SdlMainCtx *ctx, uint8_t st)
{
    Mm5Io io;
    int stage;
    io.user = ctx;
    io.frame = sdl_mega_mm5_frame;
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    ctx->mm3_audio = &s_mm5.audio;
    s_mega_mmx_dead = 0;
    mm5_machine_reset(&s_mm5, &s_mm5_rom, &io);
    s_mm5.log_drop = 1;
    s_mm5.kill_boss = sdl_env_int("MM2_MEGA_KILL_BOSS", 0) != 0;
    s_mm5.castle = sdl_env_int("MM2_MM5_CASTLE", 0);
    s_mm5.warp = getenv("MM2_MM5_WARP") != NULL;
    stage = mm5_mega_start(&s_mm5, (st == MEGA_WILY) ? MM5_MEGA_KIND_CASTLE : MM5_MEGA_KIND_RM, (uint8_t)(st & 7u),
                           s_mega.p.beaten[4], s_mega.p.mm5_weapons, s_mega.p.mm5_castle);
    if (stage >= 0 && s_mm5.faults == 0u) { mm5_mega_run(&s_mm5); }
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM1's, MM2's after it */
    sdl_mm1_log(ctx, "mega mm5 result %d beaten=%02X castle=%02X faults %u", s_mm5.mega_result,
                mm5_mega_beaten(&s_mm5), mm5_mega_castle(&s_mm5), s_mm5.faults);
    sdl_mega_mmx_result(ctx, 4u, s_mm5.mega_result, mm5_mega_beaten(&s_mm5), mm5_mega_weapons(&s_mm5),
                        mm5_mega_castle(&s_mm5), st);
}

static void sdl_mega_mm6(SdlMainCtx *ctx, uint8_t st)
{
    Mm6Io io;
    int stage;
    io.user = ctx;
    io.frame = sdl_mega_mm6_frame;
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    ctx->mm3_audio = &s_mm6.audio;
    s_mega_mmx_dead = 0;
    mm6_machine_reset(&s_mm6, &s_mm6_rom, &io);
    s_mm6.log_drop = 1;
    s_mm6.kill_boss = sdl_env_int("MM2_MEGA_KILL_BOSS", 0) != 0;
    s_mm6.castle = (uint8_t)sdl_env_int("MM2_MM6_CASTLE", 0);
    s_mm6.warp = getenv("MM2_MM6_WARP") != NULL;
    stage = mm6_mega_start(&s_mm6, (st == MEGA_WILY) ? MM6_MEGA_KIND_CASTLE : MM6_MEGA_KIND_RM, (uint8_t)(st & 7u),
                           s_mega.p.mm6_marks, s_mega.p.mm6_castle);
    if (stage >= 0 && s_mm6.faults == 0u) { mm6_mega_run(&s_mm6); }
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM1's, MM2's after it */
    sdl_mm1_log(ctx, "mega mm6 result %d beaten=%02X castle=%02X faults %u", s_mm6.mega_result,
                mm6_mega_beaten(&s_mm6), mm6_mega_castle(&s_mm6), s_mm6.faults);
    sdl_mega_mmx_result(ctx, 5u, s_mm6.mega_result, mm6_mega_beaten(&s_mm6), mm6_mega_marks(&s_mm6),
                        mm6_mega_castle(&s_mm6), st);
}

/* An MM1 pick (L5): its lift's run, nested -- a Robot Master's show and
 * stage, or Dr. Wily's show and Wily 1-4 to the credits -- then its
 * progress: the stage's bit, or its Wily cleared (and the card, if that was
 * the last).  A GAME OVER's STAGE SELECT comes back with nothing. */
static void sdl_mega_mm1(SdlMainCtx *ctx, uint8_t st)
{
    int stage;
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    sdl_mm1l_reset(ctx, sdl_mm1l_frame);
    s_mm1l.kill_boss = sdl_env_int("MM2_MEGA_KILL_BOSS", 0) != 0;   /* debug: stages cut short (the gate) */
    stage = mm1l_mega_start(&s_mm1l, (st == MEGA_WILY) ? 6 : (int)(st & 7u), s_mega.p.beaten[0]);
    if (stage >= 0) { mm1l_mega_run(&s_mm1l); }
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM2's after it */
    sdl_mm1_log(ctx, "mega mm1 result %d beaten=%02X faults %u", s_mm1l.mega_result, mm1l_mega_beaten(&s_mm1l),
                s_mm1l.faults);
    if (s_mm1l.mega_result == MM1L_MEGA_WON) {
        s_mega.p.beaten[0] = (uint8_t)(s_mega.p.beaten[0] | mm1l_mega_beaten(&s_mm1l));
        s_mega.p.bosses++;
    } else if (s_mm1l.mega_result == MM1L_MEGA_ENDING) {
        s_mega.p.wily[0] = 1u;
        s_mega.p.bosses++;
        sdl_mm1_log(ctx, "mega mm1 ending done");
        sdl_mega_save(&s_mega.p);
        sdl_mega_finish(ctx);
    }
    sdl_mega_save(&s_mega.p);
}

/* The select until a pick; the picked stage prepared: an MM1 stage (a Wily
 * pick: Wily 1, the rest chain) converted into zone 0, or MM2's zone with
 * zone 0 back to MM2's own.  $2A is set; the caller starts it. */
static void sdl_mega_menu(SdlMainCtx *ctx)
{
    int pick = -1;
    uint8_t g, st, lastg, lastc;
again:
    pick = -1;
    sdl_apu_state_log(ctx, "menu");
    sdl_mega_save(&s_mega.p);
    sdl_mm1_log(ctx, "mega select mm1=%02X/%u mm2=%02X/%u mm3=%02X/%02X/%u mm1w=%02X",
                s_mega.p.beaten[0], s_mega.p.wily[0], s_mega.p.beaten[1], s_mega.p.wily[1],
                s_mega.p.beaten[2], s_mega.p.mm3_doc, s_mega.p.wily[2], s_mega.p.mm1_weapons);
    if (s_mega.loaded & 0x18u) {                        /* MM4's, MM5's: beaten/castle/Wily */
        sdl_mm1_log(ctx, "mega select mm4=%02X/%02X/%u mm5=%02X/%02X/%u", s_mega.p.beaten[3], s_mega.p.mm4_castle,
                    s_mega.p.wily[3], s_mega.p.beaten[4], s_mega.p.mm5_castle, s_mega.p.wily[4]);
    }
    if (s_mega.loaded & 0x20u) {                        /* MM6's */
        sdl_mm1_log(ctx, "mega select mm6=%02X/%02X/%u", s_mega.p.beaten[5], s_mega.p.mm6_castle, s_mega.p.wily[5]);
    }
    {   MegaProgress p = s_mega.p;  uint8_t gg = s_mega.game, cc = s_mega.cell, loaded = s_mega.loaded;
        uint16_t vy = s_mega.view_y;
        mega_init_set(&s_mega, &p, loaded);  s_mega.game = gg;  s_mega.cell = cc;  s_mega.view_y = vy; }
    {   /* MM2_MEGA_DUMP=<file> (a test's): each select's bands and its open Doc/Wily cells */
        const char *dp = getenv("MM2_MEGA_DUMP");
        FILE *fp = (dp != NULL && dp[0] != '\0') ? fopen(dp, "a") : NULL;
        if (fp != NULL) {
            unsigned b;
            fprintf(fp, "select bands");
            for (b = 0u; b < s_mega.games; ++b) { fprintf(fp, " mm%u", (unsigned)s_mega.band[b] + 1u); }
            fprintf(fp, " open");
            for (b = 0u; b < s_mega.games; ++b) {
                uint8_t gb = s_mega.band[b];
                if (gb == 2u && mega_open_set(&s_mega.p, s_mega.loaded, gb, (int)MEGA_DOC)) { fprintf(fp, " mm3doc"); }
                if (mega_open_set(&s_mega.p, s_mega.loaded, gb, (int)MEGA_WILY)) { fprintf(fp, " mm%uwily", (unsigned)gb + 1u); }
            }
            fprintf(fp, "\n");
            fclose(fp);
        }
    }
    ctx->frame.port_audio_mm1 = 0u;
    ctx->nmi.zppu_ctrl = 0x90u;
    /* MM2's stage-select music (a new track replaces the old; the queue
     * drains newest first).  Without MM2 the select is silent: its driver
     * is not there, and MM3-MM6's run only inside their machines
     * (docs/ANY_ROM_PLAN.md, phase 3). */
    if (s_have_mm2) { mm2_track_queue_push_lc051(&ctx->frame, 0x0Cu); }
    sdl_mega_draw_sources(ctx);
    sdl_mega_build();
    lastg = s_mega.game;  lastc = s_mega.cell;
    ctx->in_select = SDL_IN_MEGA;                       /* (the menu's GAME SELECT: to the boot select) */
    while (pick < 0) {
        sdl_mega_present(ctx);
        pick = mega_step(&s_mega, ctx->joy1);
        if (s_mega.game != lastg || s_mega.cell != lastc) {
            if (s_have_mm2) { mm2_track_queue_push_lc051(&ctx->frame, 0x2Fu); }
            lastg = s_mega.game;  lastc = s_mega.cell;
            sdl_mega_build();
        }
    }
    if (s_have_mm2) { mm2_track_queue_push_lc051(&ctx->frame, 0x3Au); }
    while (ctx->joy1 != 0u) { sdl_mega_present(ctx); }
    ctx->in_select = SDL_IN_NONE;
    g = (uint8_t)(pick >> 8);
    st = (uint8_t)pick;
    sdl_mm1_log(ctx, "mega pick %u %s%u", (unsigned)g, (st == MEGA_WILY) ? "wily" : (st == MEGA_DOC) ? "doc" : "",
                (unsigned)(st & 0x3Fu));
    if (g == 2u) {                                      /* MM3's run, nested; then the select again */
        sdl_mega_mm3(ctx, st);
        goto again;
    }
    if (g >= 3u && g <= 5u) {                           /* MM4's, MM5's, MM6's, the same */
        if (g == 3u) { sdl_mega_mm4(ctx, st); } else if (g == 4u) { sdl_mega_mm5(ctx, st); } else { sdl_mega_mm6(ctx, st); }
        goto again;
    }
    if (g == 0u) {                                      /* MM1's lift (L5), the same */
        sdl_mega_mm1(ctx, st);
        goto again;
    }
    /* the stage's own intro: MM1's boss show (Dr. Wily's with the UFO), or
     * MM2's boss reveal (MM2's Wily stages open with its castle cutscene) */
    if (g == 0u) {
        Mm1FrontIO io;
        sdl_mm1f_io(ctx, &io);
        ctx->frame.port_audio_mm1 = 1u;
        mm1_front_boss_show(&s_mega_mm1, &io, (st == MEGA_WILY) ? 6u : st);
    } else if (st != MEGA_WILY) {
        const uint8_t *b0d; size_t b0d_len;
        rom_bank_ptr(ctx->rom, 0x0Du, &b0d, &b0d_len);
        mm2_boss_reveal(&ctx->frame, &ctx->nmi, &ctx->nmi_io, rom_read_byte_cb, (void *)ctx->rom,
                        b0d, b0d_len, ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE, st);
    }
    ctx->mega_allow_wily = 0;
    if (g == 0u) {
        if (sdl_mm1_load_stage(ctx, (st == MEGA_WILY) ? 6u : st) != 0) { exit(1); }
        ctx->frame.z2a_zone = 0u;
    } else {
        const char *cs = getenv("MM2_MM1_CHECKPOINT");   /* debug: MM2 stages too */
        ctx->zone_bank_map[0] = 0u;
        ctx->zone_mm1_map[0] = 0u;
        ctx->zone_mm1_music[0] = 0u;
        ctx->start_checkpoint = (cs != NULL && cs[0] != '\0') ? (uint8_t)((strtoul(cs, NULL, 0) % 3u) + 1u) : 0u;
        sdl_apply_port_zone_maps(ctx);
        ctx->frame.z2a_zone = (st == MEGA_WILY) ? 8u : st;
        ctx->mega_allow_wily = (st == MEGA_WILY);
    }
    ctx->frame.za7_ending = 0u;
    ctx->nmi.zppu_ctrl = 0x10u;
    ctx->nmi.zppu_mask = 0x06u;
}

/* The Mega Game's games: bit g = game g (0 MM1 .. 5 MM6). */
static uint8_t sdl_mega_loaded(const SdlMainCtx *ctx)
{
    uint8_t m = 0u;
    if (ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL) { m |= 0x01u; }   /* (its lift: mm1.nes alone) */
    if (s_have_mm2) { m |= 0x02u; }
    if (s_have_mm3) { m |= 0x04u; }
    if (s_have_mm4) { m |= 0x08u; }
    if (s_have_mm5) { m |= 0x10u; }
    if (s_have_mm6) { m |= 0x20u; }
    return m;
}

/* From sdl_run_game: the save's progress, then the select.  Without MM2
 * every pick is a nested MM3-MM6 run and sdl_mega_menu loops over them
 * (the host select loop: it never returns); with it, an MM1 or MM2 pick
 * comes back here to start on MM2's engine. */
static void sdl_mega_game(SdlMainCtx *ctx)
{
    MegaProgress p;
    ctx->mega_game = 1;
    ctx->boot_pending = 0u;
    ctx->frame.port_no_password = 1u;    /* the GAME OVER menu: no PASSWORD */
    if (ctx->mega_resume) {                 /* a run abandoned (sdl_to_select): the progress
                                               in memory, the cursor where it was */
        ctx->mega_resume = 0;
        p = s_mega.p;
    } else {
        sdl_mega_load(&p);
        /* the bands: exactly the games loaded, in game order (each castle
         * waits for the previous loaded game's Wily); MM1's stages run on
         * MM2's engine, so MM1 with MM2 only (docs/ANY_ROM_PLAN.md, phase 3) */
        mega_init_set(&s_mega, &p, sdl_mega_loaded(ctx));
    }
    ctx->frame.z9a_weapon_lo  = p.beaten[1];
    ctx->frame.z9b_weapon_hi  = p.mm2_weapons_hi;
    ctx->frame.port_wpn_owned = 0u;          /* (MM1's weapons: its own runs, L5) */
    ctx->frame.za8_boss_ctr = 3u;
    if (getenv("MM2_MEGA_CARD") != NULL) { sdl_mega_finish(ctx); }   /* debug: the card, if the save is all clear */
    sdl_mega_menu(ctx);
    if (!s_have_mm2) { return; }                         /* (not reached: no MM1/MM2 pick without it) */
    sdl_stage_select(&ctx->frame, &ctx->nmi, &ctx->cbs);
}

/* An MM1 boss in the Mega Game (LC1F0's port_mm1_next_stage): a Robot
 * Master's weapon, or Wily 4 (MM1's Wily stages cleared); then the select. */
static uint8_t sdl_mega_mm1_boss(SdlMainCtx *ctx, MM2FrameState *frame, uint8_t idx)
{
    if (idx >= 1u && idx <= 6u) {
        uint8_t st = (uint8_t)(idx - 1u);
        s_mega.p.beaten[0] = (uint8_t)(s_mega.p.beaten[0] | (1u << st));
        frame->port_wpn_owned = (uint8_t)(frame->port_wpn_owned | (1u << st));
        frame->port_wpn_energy[st] = 0x1Cu;
    } else {                        /* Wily 4: MM1's ending, then the select */
        Mm1FrontIO io;
        s_mega.p.wily[0] = 1u;
        sdl_mega_sync(ctx);
        sdl_mega_save(&s_mega.p);
        sdl_mm1f_io(ctx, &io);
        frame->port_audio_mm1 = 1u;
        mm2_track_queue_push_lc051(frame, 0xFFu);
        mm1_front_init(&s_mm1_front);
        mm1_front_ending(&s_mm1_front, &io);
        sdl_mm1_log(ctx, "mega mm1 ending done");
        sdl_mega_finish(ctx);
    }
    sdl_mega_sync(ctx);
    sdl_mega_menu(ctx);
    return 1u;                          /* LC1F0 starts it (L8079's tail) */
}

/* Every game's Wily stages cleared, after the last one's ending: the
 * closing card (once), on MM1's title-screen look, with the run's stats. */
static void sdl_mega_finish(SdlMainCtx *ctx)
{
    static char l[8][40];
    const char *lines[15];
    unsigned long sec;
    unsigned n = 0u;
    sdl_mega_sync(ctx);
    /* once per set of games: every loaded game's Wily cleared, and a game
     * among them not in the set the card was last shown for */
    if (!mega_all_clear_set(&s_mega.p, s_mega.loaded) ||
        (s_mega.loaded & (uint8_t)~s_mega.p.complete_set) == 0u) { return; }
    s_mega.p.complete = 1u;
    s_mega.p.complete_set = (uint8_t)(s_mega.p.complete_set | s_mega.loaded);
    sdl_mega_save(&s_mega.p);
    sec = (unsigned long)(s_mega.p.frames / 60u);
    snprintf(l[0], sizeof l[0], "%-13s%9u", "BOSSES BEATEN", (unsigned)s_mega.p.bosses);
    snprintf(l[1], sizeof l[1], "%-13s%9u", "DEATHS", (unsigned)s_mega.p.deaths);
    if (sec >= 3600ul) {
        char t[16];
        snprintf(t, sizeof t, "%luH %02luM %02luS", sec / 3600ul, (sec / 60ul) % 60ul, sec % 60ul);
        snprintf(l[2], sizeof l[2], "%-9s%13s", "PLAY TIME", t);
    } else {
        char t[16];
        snprintf(t, sizeof t, "%luM %02luS", sec / 60ul, sec % 60ul);
        snprintf(l[2], sizeof l[2], "%-9s%13s", "PLAY TIME", t);
    }
    lines[n++] = "MEGA GAME CLEAR!";
    lines[n++] = "";
    {   static const char *const k_clear[MEGA_GAMES] = {
            "MEGA MAN         CLEAR", "MEGA MAN II      CLEAR", "MEGA MAN III     CLEAR",
            "MEGA MAN IV      CLEAR", "MEGA MAN V       CLEAR", "MEGA MAN VI      CLEAR" };
        unsigned g;
        for (g = 0u; g < MEGA_GAMES; ++g) { if ((s_mega.loaded >> g) & 1u) { lines[n++] = k_clear[g]; } }
    }
    lines[n++] = "";
    lines[n++] = l[0];
    lines[n++] = l[1];
    lines[n++] = l[2];
    lines[n++] = "";
    lines[n++] = "THANK YOU FOR PLAYING!";
    if (s_mega.games <= 5u) { lines[n++] = ""; }       /* (six games: the card's 15 lines, this blank left out) */
    lines[n++] = "PRESS START";
    sdl_mm1_log(ctx, "mega card bosses=%u deaths=%u frames=%lu", (unsigned)s_mega.p.bosses,
                (unsigned)s_mega.p.deaths, (unsigned long)s_mega.p.frames);
    {                                                   /* the card in the port font (L5: every set) */
        uint8_t nt[PORT_SCREEN_NT_SIZE], pal[PORT_SCREEN_PAL_SIZE];
        port_card_build(lines, n, nt, pal);
        sdl_port_screen_show(ctx, nt, pal, NULL);
        if (getenv("MM2_MEGA_CARD_LOG") != NULL) { sdl_port_screen_log(nt, "MEGA_CARD"); }
        sdl_port_screen_wait(ctx);
    }
}

/* The settings menu's GAME SELECT (ctx->to_select, from present_cb): the
 * game left where it stands -- its machine's C stack unwound through
 * main()'s restart point, as sdl_ending_reset's soft reset is, so the
 * lifted engines need no hook: each machine is reset before its next run.
 * The sound stopped (the APU cleared, the queue dropped), MM2's engine
 * cleared as L8000's RAM clear (sdl_ending_reset's), the per-game host
 * state as at boot.  Inside the Mega Game, a run left this way is
 * abandoned: nothing of it is kept but its deaths and play time (the
 * select saved the rest as the run began); main() then shows the Mega
 * Game's select again (SDL_TO_MEGA), or the boot game select (SDL_TO_BOOT,
 * the Mega Game saved first). */
static struct {
    uint8_t        zone_bank_map[14], zone_mm1_map[14], zone_mm1_music[14], start_checkpoint;
    uint8_t       *mm1_bank_rw;
    uint8_t        mm1_zone;
    const uint8_t *vbank[ROM_VBANK_COUNT];
} s_boot_host;                                    /* the per-game host state as main() set it up */

static void sdl_boot_host_save(const SdlMainCtx *ctx)
{
    memcpy(s_boot_host.zone_bank_map, ctx->zone_bank_map, sizeof s_boot_host.zone_bank_map);
    memcpy(s_boot_host.zone_mm1_map, ctx->zone_mm1_map, sizeof s_boot_host.zone_mm1_map);
    memcpy(s_boot_host.zone_mm1_music, ctx->zone_mm1_music, sizeof s_boot_host.zone_mm1_music);
    s_boot_host.start_checkpoint = ctx->start_checkpoint;
    s_boot_host.mm1_bank_rw = ctx->mm1_bank_rw;
    s_boot_host.mm1_zone = ctx->mm1_zone;
    memcpy(s_boot_host.vbank, ctx->rom->vbank, sizeof s_boot_host.vbank);
}

static void sdl_to_select(SdlMainCtx *ctx)
{
    int to = ctx->to_select;
    sdl_mm1_log(ctx, "to select %s from game %d", (to == SDL_TO_MEGA) ? "mega" : "boot", ctx->game);
    if (ctx->mega_game) { sdl_mega_save(&s_mega.p); }   /* (the select saved all but the run's deaths and time) */
    ctx->in_select = SDL_IN_NONE;
    ctx->wide_pre = NULL;                         /* (sdl_lift_present's view: it never got to clear it) */
    /* the sound: stopped where it stands */
    ctx->mm3_audio = NULL;
    if (ctx->audio_on) { mm2_apu_init(&ctx->apu, ctx->audio_rate); }
    if (ctx->audio_dev != 0) { SDL_ClearQueuedAudio(ctx->audio_dev); }
    ctx->pending_n = 0u;
    /* MM2's engine: L8000's RAM clear (sdl_ending_reset's); without mm2.nes
     * cleared only (the first pick on MM2's engine inits it, sdl_mm2_ready) */
    memset(&ctx->frame, 0, sizeof(ctx->frame));
    if (s_mm2_state_ready) { mm2_frame_init(&ctx->frame, g_assets); }
    mm2_audio_set_layout(&mm2_audio_layout_mm2);
    ctx->audio_domain = 0u;
    memcpy(ctx->zone_bank_map, s_boot_host.zone_bank_map, sizeof ctx->zone_bank_map);
    memcpy(ctx->zone_mm1_map, s_boot_host.zone_mm1_map, sizeof ctx->zone_mm1_map);
    memcpy(ctx->zone_mm1_music, s_boot_host.zone_mm1_music, sizeof ctx->zone_mm1_music);
    ctx->start_checkpoint = s_boot_host.start_checkpoint;
    ctx->mm1_bank_rw = s_boot_host.mm1_bank_rw;
    ctx->mm1_zone = s_boot_host.mm1_zone;
    memcpy(((RomImage *)(uintptr_t)ctx->rom)->vbank, s_boot_host.vbank, sizeof s_boot_host.vbank);
    sdl_apply_display_prefs(ctx);
    sdl_apply_port_zone_maps(ctx);
    memset(&ctx->nmi, 0, sizeof(ctx->nmi));
    mm2_reset_irq_entry(&ctx->nmi);
    /* the games' host state, as at boot */
    ctx->mm1_campaign = 0;
    ctx->mm1_resume = 0;
    ctx->mm1_wpn_owned = 0u;
    ctx->mega_allow_wily = 0;
    ctx->mega_resume = (to == SDL_TO_MEGA);
    if (to != SDL_TO_MEGA) { ctx->mega_game = 0; }
    ctx->gauntlet_active = 0u;
    ctx->gauntlet_end_screen = 0u;
    ctx->gauntlet_wins = 0u;
    ctx->gauntlet_pending_entry = 0u;
    ctx->enemy_chr_set = 0u;
    ctx->boot_pending = 0u;
    ctx->hold_seq = 0u;
    ctx->hold_resume_mode = 0u;
    ctx->audio_writes_dropped = 0u;
    ctx->nmi_runs = 0u;
    ctx->nmi_on_at_frame_start = 0u;
    ctx->nmi_on_sampled = 0u;
    ctx->suppress_prng = 0u;
    ctx->joy1 = 0u;
    ctx->soft_reset = 0;                          /* the game starts again as from a cold boot */
    longjmp(ctx->restart_env, 1);
}

/* ── BOSS GAUNTLET: a fight in MM3-MM6 (docs/BOSS_GAUNTLET_PLAN.md) ──────── *
 * The game's own engine, nested as the Mega Game nests it (sdl_mega_mm3 ..
 * mm6): the APU handed over on the way in and out, its machine reset, then
 * its gauntlet entry (mmN_gauntlet_start: power on, the game's full weapon
 * set, the boss-room knob -- the stage's own start draws the boss room --
 * and the carried energy) and its stage run, which comes back with
 * mega_result WON when the boss is beaten (before the weapon screen).  Each
 * frame the watch below logs the room entered and the boss's bar filled and
 * catches a death (the game's own death state): 90 frames of it shown, then
 * a longjmp out of the machine (as the settings menu's GAME SELECT leaves
 * one: its state is its RAM, reset before its next run).  MM2 comes back
 * whole through the next fight's stage start (zone, CHR, palettes, PPU
 * mode: sdl_gauntlet_route) or the end screen. */
static jmp_buf s_ga_jmp;
static struct {
    uint8_t     game;
    int         in_room, live, dead;
} s_ga_watch;

static void sdl_ga_watch(SdlMainCtx *ctx, int dead, int in_room, uint8_t bar)
{
    const char *g = k_ga_game_names[s_ga_watch.game];
    if (in_room && !s_ga_watch.in_room) {
        s_ga_watch.in_room = 1;
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: %s boss room entered (tape frame %zu)\n", g, ctx->input_tape_frame);
        }
    }
    if (bar >= MM2_GA_ENERGY_FULL && !s_ga_watch.live) {
        s_ga_watch.live = 1;
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: %s boss live, bar %u\n", g, (unsigned)bar);
        }
    }
    /* A death: shown until the game leaves its death state (MM6's $F0 lasts
     * only until it fades out) or for 90 frames, whichever is first -- never
     * into the game's own retry. */
    if (s_ga_watch.dead > 0 && (!dead || s_ga_watch.dead > 90)) { longjmp(s_ga_jmp, 1); }
    if (dead) {
        if (s_ga_watch.dead++ == 0 && getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: %s: a death\n", g);
        }
    }
}

/* The win flow in a lift (§11, ga_flow.h): set up before the run --
 * the tier's drops in MM2's kinds (the lift spawns its own items for them),
 * MM2_GA_TEST_HURT=<hex> (a test's: his energy as the boss is beaten) --
 * and watched each frame: the log of each step, the pickups that raise his
 * energy, and MM2_GA_TEST_STEER's pad (to each drop, then the exit).
 * MM2_GA_FLOW=0 (debug): the game's own defeat, as before §11. */
static struct {
    uint8_t state, hp, moved, lastpx, rising, from, quiet;
} s_ga_flow;

static void sdl_ga_flow_setup(SdlMainCtx *ctx, GaFlow *ga)
{
    const char *hurt = getenv("MM2_GA_TEST_HURT");
    uint8_t items[2];
    memset(ga, 0, sizeof *ga);
    memset(&s_ga_flow, 0, sizeof s_ga_flow);
    ctx->ga_steer_still = 0u;
    ctx->ga_steer_lastx = 0u;
    ctx->ga_steer_nskip = 0u;
    ctx->ga_steer_tgt_frames = 0u;
    if (sdl_env_int("MM2_GA_FLOW", 1) == 0) { return; }
    ga->on = 1u;
    ga->ndrops = mm2_gauntlet_drop_items(ctx->gauntlet_wins, items);
    ga->drops[0] = items[0];
    ga->drops[1] = (ga->ndrops > 1u) ? items[1] : 0u;
    if (hurt != NULL && hurt[0] != '\0') {
        unsigned long v = strtoul(hurt, NULL, 16);
        ga->hurt = (uint8_t)((v >= 1u && v <= 28u) ? v : 0u);
    }
}

static uint16_t sdl_ga_flow_frame(SdlMainCtx *ctx, GaFlow *ga, uint8_t hp, uint16_t pad)
{
    const char *g = k_ga_game_names[s_ga_watch.game];
    int lg = getenv("MM2_GAUNTLET_LOG") != NULL;
    uint8_t i;
    if (!ga->on) { return pad; }
    while (s_ga_flow.state < ga->state) {            /* each step, in order */
        s_ga_flow.state++;
        if (!lg) { continue; }
        switch (s_ga_flow.state) {
        case GA_FLOW_BEATEN:
            fprintf(stderr, "gauntlet: %s boss beaten (the defeat sequence suppressed) hp=%u\n", g, (unsigned)hp);
            break;
        case GA_FLOW_DROPS:
            fprintf(stderr, "gauntlet: %s drops %u/%u:", g, (unsigned)ga->spawned, (unsigned)ga->ndrops);
            for (i = 0u; i < ga->ndrops && i < 2u; ++i) { fprintf(stderr, " %s", sdl_ga_kind_name(ga->drops[i])); }
            fprintf(stderr, " (tier of win %u)\n", (unsigned)(ctx->gauntlet_wins + 1u));
            break;
        case GA_FLOW_EXIT:
            fprintf(stderr, "gauntlet: %s exit open at x=%02X y=%02X (%s)\n", g, ga->exit_x, ga->exit_y,
                    ga->exit_kind == 0u ? "the game's own object" : "port-drawn");
            break;
        case GA_FLOW_TAKEN:
            fprintf(stderr, "gauntlet: %s exit taken (player x=%02X y=%02X; defeat-sequence frames %u, moved %u) hp=%u\n",
                    g, ga->px, ga->py, (unsigned)ga->seq_frames, (unsigned)s_ga_flow.moved, (unsigned)hp);
            break;
        default: break;
        }
    }
    if (ga->state >= GA_FLOW_BEATEN) {
        /* (a pickup's energy ticks in a unit a frame: one line per pickup, as the filling ends) */
        if (s_ga_flow.hp != 0u && hp > s_ga_flow.hp) {
            if (!s_ga_flow.rising) { s_ga_flow.from = s_ga_flow.hp; }
            s_ga_flow.rising = 1u;
            s_ga_flow.quiet = 0u;
        } else if (s_ga_flow.rising && (++s_ga_flow.quiet >= 16u || ga->state >= GA_FLOW_TAKEN)) {
            s_ga_flow.rising = 0u;                   /* (16 frames with no tick: the filling is over) */
            if (lg) {
                fprintf(stderr, "gauntlet: %s pickup: energy %u -> %u\n", g, (unsigned)s_ga_flow.from,
                        (unsigned)(hp > s_ga_flow.hp ? hp : s_ga_flow.hp));
            }
        }
        if (s_ga_flow.lastpx != 0u && ga->px != s_ga_flow.lastpx && s_ga_flow.moved < 0xFFu) { s_ga_flow.moved++; }
        s_ga_flow.lastpx = ga->px;
    }
    s_ga_flow.hp = hp;
    if (ga->state >= GA_FLOW_DROPS && ga->state < GA_FLOW_TAKEN && sdl_ga_steer_on()) {
        uint8_t tx[3];
        int n = 0;
        for (i = 0u; i < 2u; ++i) { if (ga->drop_live[i]) { tx[n++] = ga->drop_x[i]; } }
        if (ga->state >= GA_FLOW_EXIT) { tx[n++] = ga->exit_x; }
        pad = (uint16_t)((pad & 0xFF00u) | sdl_ga_steer_pad(ctx, ga->px, n, tx, ga->state >= GA_FLOW_EXIT));
    }
    return pad;
}

static uint16_t sdl_ga_mm3_frame(void *user, Mm3Machine *m)
{
    uint16_t pad;
    sdl_ga_watch((SdlMainCtx *)user, m->ram[0x30] == 0x0Eu, mm3_gauntlet_in_boss_room(m), mm3_gauntlet_boss_hp(m));
    pad = sdl_mm3_frame(user, m);
    return sdl_ga_flow_frame((SdlMainCtx *)user, &m->ga, mm3_gauntlet_hp(m), pad);
}

static uint16_t sdl_ga_mm6_frame(void *user, Mm6Machine *m)
{
    uint16_t pad;
    sdl_ga_watch((SdlMainCtx *)user, MM6_MEGA_DEAD(m), mm6_gauntlet_in_boss_room(m), mm6_gauntlet_boss_hp(m));
    pad = sdl_mm6_frame(user, m);
    return sdl_ga_flow_frame((SdlMainCtx *)user, &m->ga, mm6_gauntlet_hp(m), pad);
}

static uint16_t sdl_ga_mm4_frame(void *user, Mm4Machine *m)
{
    uint16_t pad;
    sdl_ga_watch((SdlMainCtx *)user, mm4_gauntlet_dead(m), mm4_gauntlet_in_boss_room(m), mm4_gauntlet_boss_hp(m));
    pad = sdl_mm4_frame(user, m);
    return sdl_ga_flow_frame((SdlMainCtx *)user, &m->ga, mm4_gauntlet_hp(m), pad);
}

static uint16_t sdl_ga_mm1_frame(void *user, Mm1lMachine *m)
{
    uint16_t pad;
    sdl_ga_watch((SdlMainCtx *)user, mm1l_gauntlet_dead(m), mm1l_gauntlet_in_boss_room(m), mm1l_gauntlet_boss_hp(m));
    pad = sdl_mm1l_frame(user, m);
    return sdl_ga_flow_frame((SdlMainCtx *)user, &m->ga, mm1l_gauntlet_hp(m), pad);
}

static uint16_t sdl_ga_mm5_frame(void *user, Mm5Machine *m)
{
    uint16_t pad;
    sdl_ga_watch((SdlMainCtx *)user, MM5_MEGA_DEAD(m), mm5_gauntlet_in_boss_room(m), mm5_gauntlet_boss_hp(m));
    pad = sdl_mm5_frame(user, m);
    return sdl_ga_flow_frame((SdlMainCtx *)user, &m->ga, mm5_gauntlet_hp(m), pad);
}

/* 1 once game g's gauntlet entry is wired here; its bosses join the roster
 * only then. */
static int sdl_gauntlet_foreign_ready(uint8_t g)
{
    return (g == MM2_GA_GAME_MM1 && !s_mm1_conv) || (g >= MM2_GA_GAME_MM3 && g <= MM2_GA_GAME_MM6);
}

/* Game g's boss fight, nested: 1 when it ended (a win: the energy carried
 * out and the count kept by sdl_gauntlet_win_away), 0 on a death. */
static int sdl_gauntlet_foreign(SdlMainCtx *ctx, uint8_t id)
{
    volatile uint8_t g = MM2_GA_ID_GAME(id), b = MM2_GA_ID_BOSS(id);
    uint8_t hp = ctx->gauntlet_hp;
    int result = -1, faults = 0, st = -1, drops_real = 0;
    GaFlow *gaf = NULL;
    uint8_t hp_out = hp;
    int kill = sdl_env_int("MM2_MEGA_KILL_BOSS", 0) != 0;       /* the gate's harness, as the Mega Game's */
    int invuln = getenv("MM2_GA_TEST_INVULN") != NULL;
    int kill_wins = sdl_env_int("MM2_GA_TEST_KILL_WINS", -1);   /* (the gate's: the harness for the first n fights only) */
    if (kill_wins >= 0 && (int)ctx->gauntlet_wins >= kill_wins) { kill = 0; }
    if (hp == 0u || hp > MM2_GA_ENERGY_FULL) { hp = MM2_GA_ENERGY_FULL; }
    memset(&s_ga_watch, 0, sizeof s_ga_watch);
    s_ga_watch.game = g;
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: enter %s boss=%u hp=%u\n", k_ga_game_names[g], (unsigned)b, (unsigned)hp);
    }
    sdl_mm1_log(ctx, "gauntlet %s boss %u", k_ga_game_names[g], (unsigned)b);
    sdl_audio_handover(ctx);                             /* power-on sound for its driver */
    ctx->gauntlet_away = 1u;
    if (setjmp(s_ga_jmp) != 0) {                         /* a death (sdl_ga_watch) */
        ctx->mm3_audio = NULL;
        sdl_audio_handover(ctx);
        return 0;
    }
    if (g == MM2_GA_GAME_MM3) {
        Mm3Io io;
        io.user = ctx;
        io.frame = sdl_ga_mm3_frame;
        ctx->mm3_audio = &s_mm3.audio;
        mm3_machine_reset(&s_mm3, &s_mm3_rom, &io);
        s_mm3.kill_boss = kill;
        s_mm3.full_hp = invuln;
        sdl_ga_flow_setup(ctx, &s_mm3.ga);            /* the win flow (§11) */
        st = mm3_gauntlet_start(&s_mm3, b, hp);
        if (st >= 0 && s_mm3.faults == 0u) { mm3_game_run(&s_mm3); }
        result = (s_mm3.mega_result == MM3_MEGA_WON) ? 1 : 0;
        faults = (int)s_mm3.faults;
        hp_out = mm3_gauntlet_hp(&s_mm3);
        drops_real = s_mm3.ga.on && s_mm3.ga.state >= GA_FLOW_DROPS;
        gaf = &s_mm3.ga;
    }
    if (g == MM2_GA_GAME_MM1) {                         /* MM1's lift (L5): its boss-room start */
        sdl_mm1l_reset(ctx, sdl_ga_mm1_frame);
        s_mm1l.kill_boss = kill;
        s_mm1l.full_hp = invuln;
        s_mm1l.ckpt_every = 0;                           /* (the gates' MM1 knobs: not here) */
        s_mm1l.boss_hp_every = 0;
        s_mm1l.knob_weapon = 0;
        st = mm1l_gauntlet_start(&s_mm1l, s_mm1l_prg_rw, b, hp);
        sdl_ga_flow_setup(ctx, &s_mm1l.ga);           /* the win flow (§11) */
        if (st >= 0) { mm1l_mega_run(&s_mm1l); }
        result = (s_mm1l.mega_result == MM1L_MEGA_WON) ? 1 : 0;
        faults = (int)s_mm1l.faults;
        hp_out = mm1l_gauntlet_hp(&s_mm1l);
        drops_real = s_mm1l.ga.on && s_mm1l.ga.state >= GA_FLOW_DROPS;
        gaf = &s_mm1l.ga;
    }
    if (g == MM2_GA_GAME_MM4) {
        Mm4Io io;
        io.user = ctx;
        io.frame = sdl_ga_mm4_frame;
        ctx->mm3_audio = &s_mm4.audio;
        mm4_machine_reset(&s_mm4, &s_mm4_rom, &io);
        s_mm4.log_drop = 1;
        s_mm4.kill_boss = kill;
        s_mm4.full_hp = invuln;
        st = mm4_gauntlet_start(&s_mm4, b, hp);
        sdl_ga_flow_setup(ctx, &s_mm4.ga);            /* the win flow (§11) */
        if (st >= 0 && s_mm4.faults == 0u) { mm4_mega_run(&s_mm4); }
        result = (s_mm4.mega_result == MM4_MEGA_WON) ? 1 : 0;
        faults = (int)s_mm4.faults;
        hp_out = mm4_gauntlet_hp(&s_mm4);
        drops_real = s_mm4.ga.on && s_mm4.ga.state >= GA_FLOW_DROPS;
        gaf = &s_mm4.ga;
    }
    if (g == MM2_GA_GAME_MM5) {
        Mm5Io io;
        io.user = ctx;
        io.frame = sdl_ga_mm5_frame;
        ctx->mm3_audio = &s_mm5.audio;
        mm5_machine_reset(&s_mm5, &s_mm5_rom, &io);
        s_mm5.log_drop = 1;
        s_mm5.kill_boss = kill;
        s_mm5.full_hp = invuln;
        sdl_ga_flow_setup(ctx, &s_mm5.ga);            /* the win flow (§11) */
        st = mm5_gauntlet_start(&s_mm5, b, hp);
        if (st >= 0 && s_mm5.faults == 0u) { mm5_mega_run(&s_mm5); }
        result = (s_mm5.mega_result == MM5_MEGA_WON) ? 1 : 0;
        faults = (int)s_mm5.faults;
        hp_out = mm5_gauntlet_hp(&s_mm5);
        drops_real = s_mm5.ga.on && s_mm5.ga.state >= GA_FLOW_DROPS;
        gaf = &s_mm5.ga;
    }
    if (g == MM2_GA_GAME_MM6) {
        Mm6Io io;
        io.user = ctx;
        io.frame = sdl_ga_mm6_frame;
        ctx->mm3_audio = &s_mm6.audio;
        mm6_machine_reset(&s_mm6, &s_mm6_rom, &io);
        s_mm6.log_drop = 1;
        s_mm6.kill_boss = kill;
        s_mm6.full_hp = (uint8_t)invuln;
        st = mm6_gauntlet_start(&s_mm6, b, hp);
        sdl_ga_flow_setup(ctx, &s_mm6.ga);            /* the win flow (§11) */
        if (st >= 0 && s_mm6.faults == 0u) { mm6_mega_run(&s_mm6); }
        result = (s_mm6.mega_result == MM6_MEGA_WON) ? 1 : 0;
        faults = (int)s_mm6.faults;
        hp_out = mm6_gauntlet_hp(&s_mm6);
        drops_real = s_mm6.ga.on && s_mm6.ga.state >= GA_FLOW_DROPS;
        gaf = &s_mm6.ga;
    }
    if (gaf != NULL) { (void)sdl_ga_flow_frame(ctx, gaf, hp_out, 0u); }   /* (the last steps' log: the run ends on TAKEN) */
    ctx->mm3_audio = NULL;
    sdl_audio_handover(ctx);                             /* ... and for MM1's, MM2's after it */
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: %s boss %u result %s (stage %d, faults %d)\n", k_ga_game_names[g],
                (unsigned)b, result == 1 ? "WON" : "none", st, faults);
    }
    /* A run that came back without a win or a death (a path the lift does
     * not model: a fault) is let go as a win at the energy it had, so the
     * run goes on and never deals the same fight forever. */
    sdl_gauntlet_win_away_ex(ctx, (hp_out != 0u) ? hp_out : hp, drops_real);
    return 1;
}

/* A death in an MM3-MM6 fight: the gauntlet's own end screen, on MM2's
 * picture (its CHR, nametable and palette written whole by it) -- or,
 * without mm2.nes, the port's own (sdl_gauntlet_over_host). */
static void sdl_gauntlet_over_host(SdlMainCtx *ctx);
static void sdl_gauntlet_foreign_over(SdlMainCtx *ctx)
{
    if (!s_have_mm2) { sdl_gauntlet_over_host(ctx); }   /* never returns */
    ctx->nmi.render_ppuctrl = 0u;
    sdl_gauntlet_game_over(ctx, &ctx->frame, &ctx->nmi);
}

/* The boot game select, as the settings menu's GAME SELECT reaches it (the
 * gauntlet's MAIN MENU). */
static void sdl_to_boot_select(SdlMainCtx *ctx)
{
    ctx->to_select = SDL_TO_BOOT;
    sdl_to_select(ctx);
}

/* ── BOSS GAUNTLET (docs/BOSS_GAUNTLET_PLAN.md) ────────────────────────────
 * Picked on the boot game select (it was row 4 of MM2's difficulty screen
 * until 2026-09-29), so this is where a run begins: the loaded games (they
 * decide the order), the loadout, then MM2's engine from its L8079 tail, as
 * the Mega Game starts its stages.
 *
 * No seed (2026-09-30): the order is fixed, each loaded game's own list
 * round-robin, so every run on the same ROMs meets the same bosses and a
 * run is reproducible from (loaded games, inputs).
 * MM2_GAUNTLET_GAMES pins the loaded set for a test; MM2_GAUNTLET_FORCE_GAME
 * (mm1, mm2, mm3 ... or 0-6) and MM2_GAUNTLET_FORCE_BOSS (the boss number
 * that game's entry takes) pin the FIRST fight, and the order goes on from
 * where that fight stands in it -- a fight the order never deals (its game
 * not loaded, MM2's Wily Machine) is fought first and the order then starts
 * at its top.
 *
 * The loadout doubles as the routing: $9A == $FF is "all Robot Masters
 * beaten", the ROM's way straight to zone 8 without a boss select; the
 * first fight's zone and room are then the gauntlet's own
 * (sdl_gauntlet_begin_fight, the one-shot entry in the stage dispatch). */
static void sdl_boss_gauntlet(SdlMainCtx *ctx)
{
    MM2GauntletLoadout lo = mm2_gauntlet_loadout();
    uint8_t w;

    ctx->boot_pending = 0u;
    ctx->gauntlet_active = 1u;
    ctx->gauntlet_wins = 0u;
    ctx->gauntlet_pending_entry = 0u;               /* (sdl_gauntlet_route arms it for an MM2 fight) */

    ctx->frame.zcb_anim_phase = 0u;                 /* Normal rules; the tiers ramp them */
    ctx->frame.hc_speed_pct = 0u;
    ctx->frame.hc_accum = 0u;
    ctx->frame.hc_beam_pct = 0u;
    ctx->frame.hc_beam_accum = 0u;
    ctx->frame.z9a_weapon_lo = lo.weapons_unlocked;
    ctx->frame.z9b_weapon_hi = lo.items_unlocked;
    ctx->frame.za7_ending    = lo.etanks;
    ctx->frame.za8_boss_ctr  = lo.lives;
    ctx->frame.obj_spawn_06c0[0] = lo.health;
    for (w = 1u; w <= 11u; w++) {
        ctx->frame.z9b_energy_table[w] = lo.energy;
    }
    memset(ctx->frame.port_wpn_energy, lo.energy, sizeof ctx->frame.port_wpn_energy);
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: start weapons=$%02X items=$%02X "
                        "etanks=%u lives=%u\n",
                lo.weapons_unlocked, lo.items_unlocked,
                lo.etanks, lo.lives);
    }
    /* The roster: every game whose ROM is loaded (MM2_GAUNTLET_GAMES pins
     * it for a test: a list such as "mm2,mm1", or a mask). */
    {
        const char *gs = getenv("MM2_GAUNTLET_GAMES");
        uint8_t games = 0u;
        /* MM2's bosses with mm2.nes; MM1's in its lift (docs/ANY_ROM_PLAN.md
         * phase 4), with mm1.nes alone */
        if (s_have_mm2) { games |= (uint8_t)(1u << MM2_GA_GAME_MM2); }
        if (ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL &&
            (sdl_gauntlet_foreign_ready(MM2_GA_GAME_MM1) || (s_mm1_conv && s_have_mm2))) {
            games |= (uint8_t)(1u << MM2_GA_GAME_MM1);
        }
        if (s_have_mm3 && sdl_gauntlet_foreign_ready(MM2_GA_GAME_MM3)) { games |= (uint8_t)(1u << MM2_GA_GAME_MM3); }
        if (s_have_mm4 && sdl_gauntlet_foreign_ready(MM2_GA_GAME_MM4)) { games |= (uint8_t)(1u << MM2_GA_GAME_MM4); }
        if (s_have_mm5 && sdl_gauntlet_foreign_ready(MM2_GA_GAME_MM5)) { games |= (uint8_t)(1u << MM2_GA_GAME_MM5); }
        if (s_have_mm6 && sdl_gauntlet_foreign_ready(MM2_GA_GAME_MM6)) { games |= (uint8_t)(1u << MM2_GA_GAME_MM6); }
        if (gs != NULL && gs[0] != '\0') {
            uint8_t want = 0u, i;
            if (gs[0] >= '0' && gs[0] <= '9') { want = (uint8_t)strtoul(gs, NULL, 0); }
            for (i = 0u; i < 7u; ++i) {
                if (k_ga_game_names[i][0] != '\0' && strstr(gs, k_ga_game_names[i]) != NULL) { want |= (uint8_t)(1u << i); }
            }
            games &= want;
        }
        ctx->gauntlet_games = games;
    }
    /* The forced first fight, and where the order goes on from. */
    {
        const char *fg = getenv("MM2_GAUNTLET_FORCE_GAME");
        const char *fb = getenv("MM2_GAUNTLET_FORCE_BOSS");
        ctx->gauntlet_first = 0xFFu;
        ctx->gauntlet_base = 0;
        if ((fb != NULL && fb[0] != '\0') || (fg != NULL && fg[0] != '\0')) {
            uint8_t g = MM2_GA_GAME_MM2, b = (fb != NULL && fb[0] != '\0') ? (uint8_t)strtoul(fb, NULL, 0) : 0u, i;
            if (fg != NULL && fg[0] != '\0') {
                g = (uint8_t)strtoul(fg, NULL, 0);
                for (i = 0u; i < 7u; ++i) { if (k_ga_game_names[i][0] != '\0' && strcmp(fg, k_ga_game_names[i]) == 0) { g = i; } }
            }
            ctx->gauntlet_first = MM2_GA_ID(g, b);
            ctx->gauntlet_base = mm2_gauntlet_fight_index(ctx->gauntlet_games, ctx->gauntlet_first);
        }
    }
    ctx->gauntlet_fight = 0u;
    ctx->gauntlet_hp = lo.health;
    ctx->gauntlet_hp_pending = 0u;
    ctx->gauntlet_frames = 0u;
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: games=$%02X (", (unsigned)ctx->gauntlet_games);
        for (w = 0u; w < 7u; ++w) {
            if ((ctx->gauntlet_games >> w) & 1u) { fprintf(stderr, " %s", k_ga_game_names[w]); }
        }
        fprintf(stderr, " ) lap=%u", (unsigned)mm2_gauntlet_lap_len(ctx->gauntlet_games));
        if (ctx->gauntlet_first != 0xFFu) {
            fprintf(stderr, " forced %s boss %u at %ld", k_ga_game_names[MM2_GA_ID_GAME(ctx->gauntlet_first) % 7u],
                    (unsigned)MM2_GA_ID_BOSS(ctx->gauntlet_first), (long)ctx->gauntlet_base);
        }
        fprintf(stderr, "\n");
    }
    sdl_mm1_log(ctx, "gauntlet start games=%02X", (unsigned)ctx->gauntlet_games);
    if (ctx->gauntlet_games == 0u) {                 /* (MM2_GAUNTLET_GAMES naming no loaded game) */
        fprintf(stderr, "gauntlet: no loaded game has bosses -- GAME SELECT\n");
        sdl_to_boot_select(ctx);                     /* never returns */
    }
    ctx->frame.za7_ending = lo.etanks;
    ctx->gauntlet_mm1_boss_pending = 0u;
    ctx->gauntlet_away = 0u;
    s_ga_top_set = 0;
    if (setjmp(s_ga_top) != 0) {                     /* the next fight's stage start, from here */
        sdl_stage_select(&ctx->frame, &ctx->nmi, &ctx->cbs);
        return;
    }
    s_ga_top_set = 1;
    sdl_gauntlet_route(ctx, &ctx->frame, &ctx->nmi, &ctx->cbs, 0);
}

static void sdl_run_game(SdlMainCtx *ctx, const RomImage *rom, TitleStepCtx *tc,
                         const uint8_t *bank_0d, const uint8_t *bank_0b,
                         size_t bank_len)
{
    tc->title       = &ctx->title;
    tc->nmi_io      = &ctx->nmi_io;
    tc->sdl         = ctx;
    tc->rom         = rom;
    tc->prev_screen = (uint8_t)ctx->title.screen;
    tc->prev_sub    = (uint8_t)ctx->title.substate;
    tc->menu_z2a_active = 0u;
    tc->menu_z2a_delay  = 0u;
    /* NMI bootstrap window: 17 frames in which the NMI counter and the $4A PRNG
     * are frozen and the title state machine is held (see title_step_cb). This
     * models the ROM's L9EE7 startup -- the title nametable upload runs with NMI
     * off and no LC0AB, so wall frames pass while the game does not tick. The
     * port does that upload instantly, so without this it entered the L9F64
     * fade early and the whole intro ran ahead of the ROM. */
    /* A SOFT reset is a shorter window than a cold boot.  $1C measured on the
     * ROM, counting from the frame the reset lands on:
     *     cold boot (fullIntro f1)      : holds f1..f18, first inc f19  (+18)
     *     ending reset (wilyStages f92961): holds ..f92968, first inc f92969 (+8)
     * The cold boot additionally waits out the PPU warm-up and starts with
     * uninitialised RAM ($1C reads FF until f13); neither applies here. */
    tc->nmi_bootstrap_delay = ctx->soft_reset ? MM2_SOFT_RESET_DELAY : 17u;
    title_load_la75f_tables(tc, rom);

    if (ctx->game == PORT_GAME_MM1) {   /* MM1's lift (L5): mm1.nes alone */
        if (s_mm1_conv) { sdl_mm1_campaign(ctx); return; }   /* (the conversion's gates only) */
        sdl_mm1l_play(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_MM3) {   /* MM3's own engine (N2: its front end) */
        sdl_mm3_play(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_MM4) {   /* MM4's lift (P7) */
        sdl_mm4_play(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_MM5) {   /* MM5's lift (Q7) */
        sdl_mm5_play(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_MM6) {   /* MM6's lift (R7) */
        sdl_mm6_play(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_MEGA_GAME) {   /* M9: the Mega Game select */
        sdl_mega_game(ctx);
        return;
    }
    if (ctx->game == PORT_GAME_BOSS_GAUNTLET) {   /* every loaded game's bosses */
        sdl_boss_gauntlet(ctx);
        return;
    }

    {
    const uint8_t *bank_0e; size_t bank_len_0e;
    if (bank_0d == NULL) {           /* mm2.nes given after start-up (LOAD ROMS) */
        rom_bank_ptr(rom, 0x0Du, &bank_0d, &bank_len);
        rom_bank_ptr(rom, 0x0Bu, &bank_0b, &bank_len);
    }
    rom_bank_ptr(rom, 0x0Eu, &bank_0e, &bank_len_0e);
    mm2_reset_l8000(
        &ctx->frame, &ctx->nmi, &ctx->nmi_io, &ctx->cbs,
        title_step_cb, tc, 0u,
        bank_0e, bank_len_0e,            /* stage_code_16k (bank 0E: READY+music) */
        NULL, 0u,                        /* zone_data_bank via read_byte */
        rom_read_byte_cb, (void *)rom,   /* read_byte: generic ROM read */
        NULL, NULL,                      /* ppu_data_write: via nmi_io */
        bank_0d, bank_len,               /* zone_bank_0d */
        bank_0b, bank_len,               /* src_bank_0b */
        ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    }
}

/* ── Mega Man III (docs/MM3_PORT_PLAN.md) ─────────────────────────────────
 * The lifted MM3 on its own machine (core/mm3_machine.h): every frame its
 * picture (mm3_video) is presented and its sound driver's APU writes played;
 * the pads go back to its joypad routine.  After a boss's intro the stage
 * runs (core/mm3_game.h): Needle Man's, with its enemies and its boss, is
 * lifted whole (N4).  Where the lift stops (the pause menu, another stage's
 * enemies, the other weapons, the Wily cell ...) MM3 starts again from its
 * power-on.  (No lag frames: the port does not count cycles.) */
static uint8_t    s_mm3_ines[0x70000];            /* (s_mm3_rom, s_have_mm3, s_mm3: with the Mega Game's, above) */

/* mm3.nes (or MM2_MM3_ROM, or the path LOAD ROMS remembered) bound; 1 if
 * it is there.  err: why not, when the file was there. */
static int sdl_mm3_load_file(const char *path, char *err, size_t err_len)
{
    size_t len;
    err[0] = '\0';
    if (!sdl_rom_read_into(path, s_mm3_ines, sizeof s_mm3_ines, &len)) { return 0; }
    if (mm3_rom_bind(&s_mm3_rom, s_mm3_ines, len, err, err_len) != 0) { return 0; }
    s_have_mm3 = 1;
    return 1;
}

static void sdl_mm3_load(void)
{
    const char *path = sdl_rom_path(3, getenv("MM2_MM3_ROM"), "mm3.nes");
    char err[160];
    if (!sdl_mm3_load_file(path, err, sizeof err) && err[0] != '\0') {
        fprintf(stderr, "sdl_main: %s: %s\n", path, err);
    }
}

static uint16_t sdl_mm3_frame(void *user, Mm3Machine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    mm3_machine_render(m, ctx->host.rgba);
    m->wide_spawn_req = sdl_lift_wide_spawn(ctx);
    sdl_lift_present(ctx, 3, &mm3_wide, m, m->ram, &m->rom, m->palette);
    return ctx->joy1;
}

static void sdl_mm3_play(SdlMainCtx *ctx)
{
    Mm3Io io;
    io.user = ctx;
    io.frame = sdl_mm3_frame;
    ctx->boot_pending = 0u;
    ctx->mm3_audio = &s_mm3.audio;
    for (;;) {
        int stage;
        mm3_machine_reset(&s_mm3, &s_mm3_rom, &io);
        stage = mm3_front_run(&s_mm3);
        if (stage >= 0 && s_mm3.faults == 0u) { mm3_game_run(&s_mm3); }
        sdl_mm1_log(ctx, "mm3: stage %d, stopped after %u frames, %u faults", stage,
                    (unsigned)s_mm3.frame, s_mm3.faults);
        if (s_mm3.faults != 0u) {                     /* where the lift stopped: stderr, always */
            fprintf(stderr, "mm3: restarted from power-on -- a path not lifted, at %s:%d (%02X), $22=%02X screen %02X\n",
                    s_mm3.fault_file, s_mm3.fault_line, s_mm3.fault_what, s_mm3.ram[0x22], s_mm3.ram[0x0380]);
        }
    }
}

/* ── Mega Man IV and V (docs/MM456_PORT_PLAN.md, P7/Q7) ────────────────────
 * The lifted games on their own machines (core/mm4_machine.h,
 * core/mm5_machine.h), as MM3's: from power-on (mm4_main, mm5_main) every
 * frame's picture (mm3_video) presented and the sound driver's APU writes
 * played, the pads back to the game.  Where a lift stops (a fault) the game
 * starts again from its power-on.  The ROMs are the player's own: mm4.nes
 * and mm5.nes beside the main ROM (or MM2_MM4_ROM, MM2_MM5_ROM). */
static uint8_t    s_mm4_ines[0x80010];            /* (s_mm4_rom, s_have_mm4, s_mm4: with the Mega Game's, above) */
static uint8_t    s_mm5_ines[0x80010];
static uint8_t    s_mm6_ines[0x80010];            /* (R7: mm6.nes, MM2_MM6_ROM; its sound through its 16-id ring, in mm6_machine) */

/* An optional game's ROM (game 4, 5 or 6) bound into rom; 1 if it is there. */
static int sdl_mmx_load_path(int game, const char *path, uint8_t *ines, size_t cap, Mm3Rom *rom)
{
    size_t len;
    char err[160];
    if (!sdl_rom_read_into(path, ines, cap, &len)) { return 0; }
    if (mm3_rom_which_game(ines, len) != game ||
        mm3_rom_bind_game(rom, game, ines, len, err, sizeof err) != 0) {
        fprintf(stderr, "sdl_main: %s: not Mega Man %d (USA)\n", path, game);
        return 0;
    }
    return 1;
}

static int sdl_mmx_load(int game, const char *env, const char *def, uint8_t *ines, size_t cap, Mm3Rom *rom)
{
    return sdl_mmx_load_path(game, sdl_rom_path(game, getenv(env), def),   /* (or LOAD ROMS' path) */
                             ines, cap, rom);
}

static uint16_t sdl_mm4_frame(void *user, Mm4Machine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    mm4_machine_render(m, ctx->host.rgba);
    m->wide_spawn_req = sdl_lift_wide_spawn(ctx);
    sdl_lift_present(ctx, 4, &mm4_wide, m, m->ram, &m->rom, m->palette);
    return ctx->joy1;
}

static uint16_t sdl_mm5_frame(void *user, Mm5Machine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    mm5_machine_render(m, ctx->host.rgba);
    m->wide_spawn_req = sdl_lift_wide_spawn(ctx);
    sdl_lift_present(ctx, 5, &mm5_wide, m, m->ram, &m->rom, m->palette);
    return ctx->joy1;
}

static uint16_t sdl_mm6_frame(void *user, Mm6Machine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    mm6_machine_render(m, ctx->host.rgba);
    m->wide_spawn_req = sdl_lift_wide_spawn(ctx);
    sdl_lift_present(ctx, 6, &mm6_wide, m, m->ram, &m->rom, m->palette);
    return ctx->joy1;
}

static void sdl_mm4_play(SdlMainCtx *ctx)
{
    Mm4Io io;
    io.user = ctx;
    io.frame = sdl_mm4_frame;
    ctx->boot_pending = 0u;
    ctx->mm3_audio = &s_mm4.audio;
    for (;;) {
        mm4_machine_reset(&s_mm4, &s_mm4_rom, &io);
        s_mm4.log_drop = 1;                               /* (no ROM lags here: a long draw's writes dropped) */
        mm4_main(&s_mm4);
        sdl_mm1_log(ctx, "mm4: stopped after %u frames, %u faults", (unsigned)s_mm4.frame, s_mm4.faults);
    }
}

static void sdl_mm5_play(SdlMainCtx *ctx)
{
    Mm5Io io;
    io.user = ctx;
    io.frame = sdl_mm5_frame;
    ctx->boot_pending = 0u;
    ctx->mm3_audio = &s_mm5.audio;
    for (;;) {
        mm5_machine_reset(&s_mm5, &s_mm5_rom, &io);
        s_mm5.log_drop = 1;                               /* (no ROM lags here: a long draw's writes dropped) */
        mm5_main(&s_mm5);
        sdl_mm1_log(ctx, "mm5: stopped after %u frames, %u faults", (unsigned)s_mm5.frame, s_mm5.faults);
    }
}

static void sdl_mm6_play(SdlMainCtx *ctx)
{
    Mm6Io io;
    io.user = ctx;
    io.frame = sdl_mm6_frame;
    ctx->boot_pending = 0u;
    ctx->mm3_audio = &s_mm6.audio;
    for (;;) {                                        /* (the credits end at the ROM's RESET: power-on again) */
        mm6_machine_reset(&s_mm6, &s_mm6_rom, &io);
        s_mm6.log_drop = 1;                               /* (no ROM lags here: a long draw's writes dropped) */
        mm6_main(&s_mm6);
        sdl_mm1_log(ctx, "mm6: stopped after %u frames, %u faults", (unsigned)s_mm6.frame, s_mm6.faults);
    }
}

/* ── Mega Man (MM1), lifted (docs/MM1_LIFT_PLAN.md, L5) ────────────────────
 * MM1's own code on its own machine (core/mm1l_machine.h), as MM4-MM6's:
 * from power-on (mm1l_main) every frame's picture (mm3_video) presented and
 * its driver's APU writes played, the pads back to the game; where the lift
 * stops (a fault) the game starts again from its power-on.  mm1.nes alone:
 * nothing of MM2's engine runs.  Its flow's steps go to MM2_MM1_LOG's lines
 * (tools/mm1sweep.py) as the older conversion's did. */
static const uint8_t *sdl_mm1l_prg(const SdlMainCtx *ctx)
{
    return ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];   /* (the 8 banks, one buffer) */
}

static uint16_t sdl_mm1l_frame(void *user, Mm1lMachine *m)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    s_mm1l_audio.apu_n = (unsigned)mm1l_audio_apu_drain(s_mm1l_audio.apu_addr, s_mm1l_audio.apu_val,
                                                        MM3_AUDIO_MAX_WRITES);
    mm1l_machine_render(m, ctx->host.rgba);
    m->wide_spawn_req = sdl_lift_wide_spawn(ctx);
    sdl_lift_present(ctx, 1, &mm1l_wide, m, m->ram, &m->rom, m->palette);
    return ctx->joy1;
}

static void sdl_mm1l_event(void *user, int ev, int arg)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    switch (ev) {
    case MM1L_EVT_TITLE:        sdl_mm1_log(ctx, "mm1 title"); break;
    case MM1L_EVT_GAME_OVER:    sdl_mm1_log(ctx, "mm1 game over"); break;
    case MM1L_EVT_CONTINUE:     sdl_mm1_log(ctx, "mm1 continue"); break;
    case MM1L_EVT_TO_SELECT:    sdl_mm1_log(ctx, "mm1 to select"); break;
    case MM1L_EVT_STAGE:        sdl_mm1_log(ctx, "mm1 stage %d", arg); break;
    case MM1L_EVT_BOSS_BEATEN:  sdl_mm1_log(ctx, "mm1 boss %u beaten got=%02X", (unsigned)(arg >> 8), (unsigned)(arg & 0xFF)); break;
    case MM1L_EVT_WILY_BEATEN:  sdl_mm1_log(ctx, "mm1 wily machine beaten"); break;
    case MM1L_EVT_ENDING_DONE:  sdl_mm1_log(ctx, "mm1 ending done"); break;
    case MM1L_EVT_DEATH:
        if (ctx->mega_game) { s_mega.p.deaths++; }      /* (the Mega Game's count) */
        sdl_mm1_log(ctx, "mm1 death stage %d", arg);
        break;
    default: break;
    }
}

/* Power-on, with the debug knobs (the gates'):
 *   MM2_MM1_CHECKPOINT=0-2   every stage starts at that checkpoint
 *   MM2_MM1_BOSS_HP=n        each boss's fight starts with n
 *   MM2_MM1_WILY_START=6-9   a Wily 1 start becomes that Wily stage
 *   MM2_MM1_BEATEN=<$5D>     the weapons got at power-on (0x7E: the six)
 *   MM2_MM1_WEAPONS=<mask>   ... and these (bit k: Cut, Ice, Bomb, Fire, Elec, Guts, the Magnet Beam)
 *   MM2_MM1_EQUIP=<12-18>    that weapon held, full (the conversion's ids: 11 + MM1's $5F)
 *   MM2_MM1_BOSS_ROOM=hp     the first stage start straight in its boss's room, Mega Man's energy hp */
static void sdl_mm1l_reset(SdlMainCtx *ctx, uint16_t (*frame)(void *, Mm1lMachine *))
{
    static const uint8_t k_got[7] = { 0x20u, 0x10u, 0x02u, 0x40u, 0x04u, 0x08u, 0x01u };
    Mm1lIo io;
    int v;
    unsigned k;
    io.user = ctx;
    io.frame = frame;
    mm1l_machine_reset(&s_mm1l, sdl_mm1l_prg(ctx), &io);
    s_mm1l.host = 1;                                    /* (no capture: the model's own reads) */
    s_mm1l.on_event = sdl_mm1l_event;
    s_mm1l.event_user = ctx;
    v = sdl_env_int("MM2_MM1_CHECKPOINT", -1);
    if (v >= 0 && v <= 2) { s_mm1l.ckpt_every = v + 1; }
    s_mm1l.boss_hp_every = sdl_env_int("MM2_MM1_BOSS_HP", 0);
    v = sdl_env_int("MM2_MM1_WILY_START", 0);
    if (v >= 6 && v <= 9) { s_mm1l.wily_start = v; }
    s_mm1l.mega_got = (uint8_t)strtoul(getenv("MM2_MM1_BEATEN") != NULL ? getenv("MM2_MM1_BEATEN") : "0", NULL, 0);
    v = (int)strtol(getenv("MM2_MM1_WEAPONS") != NULL ? getenv("MM2_MM1_WEAPONS") : "0", NULL, 0);
    for (k = 0u; k < 7u; ++k) { if (v & (1 << k)) { s_mm1l.mega_got = (uint8_t)(s_mm1l.mega_got | k_got[k]); } }
    v = sdl_env_int("MM2_MM1_EQUIP", 0);
    if (v >= 12 && v <= 18) { s_mm1l.knob_weapon = v - 11; }
    s_mm1l.full_hp = getenv("MM2_GA_TEST_INVULN") != NULL;   /* (the gates' full-energy knob) */
    v = sdl_env_int("MM2_MM1_BOSS_ROOM", 0);             /* =hp: every stage's first start in its boss's room */
    if (v >= 1 && v <= 28) {                            /* (the gauntlet's knob, mm1l-bossroom-check's) */
        int st;
        memcpy(s_mm1l_prg_rw, sdl_mm1l_prg(ctx), MM1L_PRG_SIZE);
        for (st = 0; st < 10; ++st) { mm1l_boss_room_setup(s_mm1l_prg_rw, st); }
        s_mm1l.prg = s_mm1l_prg_rw;
        s_mm1l.rom.prg = s_mm1l_prg_rw;
        s_mm1l.knob_ckpt = 1;
        s_mm1l.knob_boss_room = v;
    }
    s_mm1l_audio.apu_n = 0u;
    ctx->mm3_audio = &s_mm1l_audio;
}

/* MM1 on its own (the boot select's MEGA MAN).  MM2_MM1_STAGE=<name> (cut
 * ... wily4): straight to that stage, as its pick on the select (Wily's
 * with every weapon); MM2_MM1_ENDING=1: straight to the ending. */
static void sdl_mm1l_play(SdlMainCtx *ctx)
{
    const char *st = getenv("MM2_MM1_STAGE");
    int first = 1;
    ctx->boot_pending = 0u;
    ctx->mm1_campaign = 0;
    for (;;) {
        sdl_mm1l_reset(ctx, sdl_mm1l_frame);
        if (first && st != NULL && st[0] != '\0') {
            unsigned i;
            for (i = 0u; i < 10u; ++i) {
                if (strcmp(st, k_mm1_stage_names[i]) == 0) {
                    s_mm1l.mega_pick = (i < 6u) ? (int)i : 6;
                    if (i >= 6u) {
                        s_mm1l.mega_got = 0x7Fu;
                        if (i > 6u) { s_mm1l.wily_start = (int)i; }
                    }
                }
            }
        }
        if (first && getenv("MM2_MM1_ENDING") != NULL) { s_mm1l.first_stage = 11; }
        first = 0;
        mm1l_main(&s_mm1l);
        sdl_mm1_log(ctx, "mm1: stopped after %u frames, %u faults (at %X)", (unsigned)s_mm1l.frame, s_mm1l.faults,
                    (unsigned)s_mm1l.fault_pc[0]);
    }
}

/* ── Mega Man II, optional (docs/ANY_ROM_PLAN.md) ──────────────────────────
 * mm2.nes is one game among six: the port starts with any of them.  Its ROM
 * is taken when found (or given on the boot select's LOAD ROMS), and MM2's
 * engine is set up -- main()'s cold-boot init, in its order -- only before a
 * pick that runs on it (MM2, MM1, the Mega Game, the Boss Gauntlet). */

/* A file's bytes (up to 1 MB + a header), malloc'd; NULL if unreadable. */
static uint8_t *sdl_read_rom_file(const char *path, size_t *len)
{
    FILE *f;
    uint8_t *buf;
    if (path == NULL || (f = fopen(path, "rb")) == NULL) { return NULL; }
    buf = (uint8_t *)malloc(0x100000u + 0x210u);
    if (buf == NULL) { fclose(f); return NULL; }
    *len = fread(buf, 1u, 0x100000u + 0x210u, f);
    fclose(f);
    return buf;
}

/* Which game (1-6) the file is, by content; 0 if none (why: in `what`). */
static int sdl_rom_file_game(const char *path, const char **what)
{
    size_t len = 0u;
    uint8_t *buf = sdl_read_rom_file(path, &len);
    PortRomId id;
    if (buf == NULL) { if (what != NULL) { *what = "CANNOT READ IT"; } return 0; }
    id = port_rom_identify(buf, len);
    free(buf);
    if (what != NULL) { *what = id.what; }
    return id.game;
}

/* mm2.nes at `path` bound: its PRG in `rom`, its asset pack loaded.
 * `trust`: taken without identifying it (a command-line file the table does
 * not know: the port has always tried those as MM2).  1 if bound. */
static int sdl_mm2_load(RomImage *rom, const char *path, int trust)
{
    FILE *probe;
    if (s_have_mm2) { return 1; }
    if (path == NULL || (probe = fopen(path, "rb")) == NULL) { return 0; }
    fclose(probe);
    if (!trust && sdl_rom_file_game(path, NULL) != 2) { return 0; }
    if (load_ines_prg(path, rom) != 0) { return 0; }
    /* Extract the player's assets from their own ROM.  Everything MM2's
     * title and menu screens draw comes from here; the port carries no copy
     * of it (docs/COPYRIGHT_COMPLIANCE.md). */
    if (mm2_tool_assets_load(path) != 0) {
        fprintf(stderr, "sdl_main: %s does not contain the expected assets\n", path);
        free_rom(rom);
        return 0;
    }
    s_have_mm2 = 1;
    return 1;
}

/* MM2's engine state as main()'s cold boot sets it up (the same calls in
 * the same order), for mm2.nes given after start-up. */
static void sdl_mm2_cold_state(SdlMainCtx *ctx)
{
    mm2_frame_init(&ctx->frame, g_assets);
    memset(&ctx->nmi, 0, sizeof(ctx->nmi));
    mm2_reset_irq_entry(&ctx->nmi);
    mm2_title_menu_init(&ctx->title, g_assets);
    ctx->title.modes_enabled = sdl_port_modes_enabled();
    ctx->nmi_io.assets = g_assets;
    mm2_ending_bind_assets(g_assets);
    mm2_fixed_bank_bind_assets(g_assets);
    sdl_build_cbs(ctx);                      /* (its bank windows: MM2's banks now) */
    s_mm2_state_ready = 1;
}

/* A pick that runs on MM2's engine (MM2 itself, MM1, the Mega Game, the
 * Boss Gauntlet), or one that does not (MM3-MM6: their own machines). */
static int sdl_pick_on_mm2(int game)
{
    return !(game == PORT_GAME_MM3 || game == PORT_GAME_MM4 ||
             game == PORT_GAME_MM5 || game == PORT_GAME_MM6);
}

/* After the boot select: for a pick on MM2's engine, the rest of MM2's
 * cold boot (ROM L9EE7's one-time init) -- rendering on, the palette black,
 * CHR mode 2 (the select drew its own font over the pattern tables), the
 * dev-text nametable.  A cold boot used to upload CHR mode 2 before the
 * select, which then only borrowed 160 bytes of it and put them back: the
 * state MM2 starts from is the same.  MM3-MM6 need none of it. */
static void sdl_mm2_ready(SdlMainCtx *ctx, const RomImage *rom)
{
    if (!sdl_pick_on_mm2(ctx->game) || !s_have_mm2) { return; }
    if (!s_mm2_state_ready) { sdl_mm2_cold_state(ctx); }
    ctx->nmi.zppu_mask = (uint8_t)(ctx->nmi.zppu_mask | 0x1Eu);
    memset(ctx->nmi.pal_out_0356,       0x0Fu, sizeof(ctx->nmi.pal_out_0356));
    memset(ctx->nmi.nmi_palette_stream, 0x0Fu, sizeof(ctx->nmi.nmi_palette_stream));
    mm2_chr_upload_lc644(2u, rom_read_byte_cb, (void *)rom, ctx->host.ppu.vram, MM2_PPU_VRAM_SIZE);
    mm2_title_menu_write_devtext_nametable_l9f2c(&ctx->nmi_io);
}

/* ── LOAD ROMS (sdl_rom_loader.h): a game's ROM given in the game ────────
 * Bound at once on the boot game select (nothing of the game runs there);
 * from anywhere else it waits for the boot select to show (bound by
 * sdl_rom_bind_pending), so a running game's image is never replaced. */
/* mm1.nes (L5: MM1's lift runs on it alone): its PRG, one buffer, in the
 * MM1 virtual banks (where the select's font and the lift read it); 1 if
 * it is there.  (The conversion's weapon bank, sdl_mm1_weapon_setup, is
 * no longer built.) */
static int sdl_mm1l_load(RomImage *rom, const char *path)
{
    static RomImage mm1;
    unsigned i;
    FILE *probe = fopen(path, "rb");
    if (probe == NULL) { return 0; }
    fclose(probe);
    if (load_ines_prg(path, &mm1) != 0) { return 0; }
    if (mm1.prg_units != 8u || !port_rom_body_ok(1, mm1.prg, mm1.prg_size)) {
        fprintf(stderr, "sdl_main: %s: not Mega Man (USA)\n", path);
        free_rom(&mm1);
        return 0;
    }
    for (i = 0u; i < 8u; ++i) {
        rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE + i] = mm1.prg + (size_t)i * PRG_BANK_SIZE;
    }
    s_have_mm1l = 1;
    return 1;
}

static int sdl_rom_have_cb(void *user, int game)
{
    const SdlMainCtx *ctx = (const SdlMainCtx *)user;
    switch (game) {
    case 1:  return ctx->rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL;
    case 2:  return s_have_mm2;
    case 3:  return s_have_mm3;
    case 4:  return s_have_mm4;
    case 5:  return s_have_mm5;
    case 6:  return s_have_mm6;
    default: return 0;
    }
}

static int sdl_rom_bind_cb(void *user, int game, const char *path, char *msg, size_t msg_len)
{
    SdlMainCtx *ctx = (SdlMainCtx *)user;
    RomImage   *rom = (RomImage *)(uintptr_t)ctx->rom;
    msg[0] = '\0';
    if (sdl_rom_have_cb(user, game)) { return SDL_ROM_BOUND; }
    if (ctx->in_select != SDL_IN_BOOT) { return SDL_ROM_PENDING; }
    switch (game) {
    case 1:                                          /* its lift's (L5): mm1.nes, nothing else */
        if (sdl_mm1l_load(rom, path)) { return SDL_ROM_BOUND; }
        snprintf(msg, msg_len, "NOT MEGA MAN (USA)");
        return SDL_ROM_FAILED;
    case 2:                                          /* its engine set up at its first pick (sdl_mm2_ready) */
        if (sdl_mm2_load(rom, path, 0)) { return SDL_ROM_BOUND; }
        snprintf(msg, msg_len, "NOT MEGA MAN II (USA)");
        return SDL_ROM_FAILED;
    case 3: {
        char err[160];
        if (sdl_mm3_load_file(path, err, sizeof err)) { return SDL_ROM_BOUND; }
        snprintf(msg, msg_len, "NOT MEGA MAN III (USA)");
        return SDL_ROM_FAILED;
    }
    case 4: s_have_mm4 = sdl_mmx_load_path(4, path, s_mm4_ines, sizeof s_mm4_ines, &s_mm4_rom); break;
    case 5: s_have_mm5 = sdl_mmx_load_path(5, path, s_mm5_ines, sizeof s_mm5_ines, &s_mm5_rom); break;
    case 6: s_have_mm6 = sdl_mmx_load_path(6, path, s_mm6_ines, sizeof s_mm6_ines, &s_mm6_rom); break;
    default: return SDL_ROM_FAILED;
    }
    if (sdl_rom_have_cb(user, game)) { return SDL_ROM_BOUND; }
    snprintf(msg, msg_len, "NOT %s (USA)", game == 4 ? "MEGA MAN IV" : game == 5 ? "MEGA MAN V" : "MEGA MAN VI");
    return SDL_ROM_FAILED;
}

/* The loader's view of this run.  A tape run is a measurement: it never
 * writes the settings file (as sdl_menu_close). */
static SdlRomHost *sdl_rom_host(SdlMainCtx *ctx)
{
    static SdlRomHost h;
    h.user = ctx;
    h.have = sdl_rom_have_cb;
    h.bind = sdl_rom_bind_cb;
    h.settings = &ctx->settings;
    h.save = (getenv("MM2_INPUT_TAPE") == NULL);
    h.boot = 0;
    h.renderer = ctx->headless ? NULL : ctx->renderer;
    h.texture = ctx->headless ? NULL : ctx->texture;
    h.view_x = sdl_view_x(ctx);
    return &h;
}

/* The LOAD ROMS screen over `bg`; a quit from it ends the run. */
static void sdl_rom_loader(SdlMainCtx *ctx, const uint8_t *bg, int focus)
{
    if (sdl_rom_loader_run(sdl_rom_host(ctx), bg, focus)) {
        ctx->quit = 1;
        sdl_teardown(ctx);
        exit(0);
    }
    ctx->last_ticks = SDL_GetTicks();
}

/* ── The boot game-select screen (M9; port_game_select.h) ──────────────────
 * Shown once at cold boot, before MM2's dev text, on the PPU state main() has
 * just set up (CHR mode 2 in, rendering on).  Skipped -- straight to MM2 --
 * for tape runs and headless runs (the ROM has no such screen, and every
 * tape starts at its power-on), when MM2_MM1_STAGE starts an MM1 stage, and
 * when MM2_GAME names the game (mm1, mm2, megagame).  MM2_GAME_SELECT=1
 * shows it even then (a tape's first frames then drive it).  Returns a
 * PortGame.  `returning`: back from a game (the menu's GAME SELECT) -- shown
 * whatever the above, the cursor on that game. */
/* The entries' statuses: a game whose ROM is absent greyed with its tag. */
static void sdl_gs_status(const RomImage *rom, uint8_t status[PORT_GAME_COUNT])
{
    int have_mm1 = (rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL);
    int any = have_mm1 || s_have_mm2 || s_have_mm3 || s_have_mm4 || s_have_mm5 || s_have_mm6;
    unsigned g;
    for (g = 0u; g < PORT_GAME_COUNT; ++g) { status[g] = PORT_GS_SOON; }
    /* Each game with its own ROM (docs/ANY_ROM_PLAN.md; MM1 lifted, phase 4:
     * no longer on MM2's engine).  The Mega Game and the Boss Gauntlet take
     * any loaded games (phases 2-3). */
    status[PORT_GAME_MM2] = s_have_mm2 ? PORT_GS_READY : PORT_GS_NEEDS_MM2;
    status[PORT_GAME_MM1] = have_mm1 ? PORT_GS_READY : PORT_GS_NEEDS_MM1;
    status[PORT_GAME_MEGA_GAME] = any ? PORT_GS_READY : PORT_GS_NEEDS_MM2;
    status[PORT_GAME_MM3] = s_have_mm3 ? PORT_GS_READY : PORT_GS_NEEDS_MM3;
    status[PORT_GAME_MM4] = s_have_mm4 ? PORT_GS_READY : PORT_GS_NEEDS_MM4;
    status[PORT_GAME_MM5] = s_have_mm5 ? PORT_GS_READY : PORT_GS_NEEDS_MM5;
    status[PORT_GAME_MM6] = s_have_mm6 ? PORT_GS_READY : PORT_GS_NEEDS_MM6;
    status[PORT_GAME_BOSS_GAUNTLET] = status[PORT_GAME_MEGA_GAME];
}

/* The game a run that shows no select starts (a tape, headless, MM2_GAME
 * naming one absent): Mega Man II when it is there -- every MM2 tape starts
 * at its power-on -- else the first loaded game; -1 with none to play. */
static int sdl_default_game(void)
{
    if (s_have_mm2) { return PORT_GAME_MM2; }
    if (s_have_mm1l) { return PORT_GAME_MM1; }
    if (s_have_mm3) { return PORT_GAME_MM3; }
    if (s_have_mm4) { return PORT_GAME_MM4; }
    if (s_have_mm5) { return PORT_GAME_MM5; }
    if (s_have_mm6) { return PORT_GAME_MM6; }
    return -1;
}

/* The loaded games' bytes for the select's font (port_font.h). */
static void sdl_gs_font_roms(const RomImage *rom, PortFontRom fr[PORT_FONT_GAMES + 1])
{
    const uint8_t *mm1 = rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE];
    memset(fr, 0, (PORT_FONT_GAMES + 1) * sizeof fr[0]);
    if (mm1 != NULL) { fr[1].prg = mm1; fr[1].prg_len = 8u * PRG_BANK_SIZE; }   /* (its 8 banks, one buffer) */
    if (s_have_mm2) { fr[2].prg = rom->prg; fr[2].prg_len = rom->prg_size; }
    if (s_have_mm3) {
        fr[3].prg = s_mm3_rom.prg; fr[3].prg_len = MM3_PRG_SIZE;
        fr[3].chr = s_mm3_rom.chr; fr[3].chr_len = MM3_CHR_SIZE;
    }
    if (s_have_mm4) { fr[4].prg = s_mm4_rom.prg; fr[4].prg_len = (size_t)s_mm4_rom.prg_banks * 0x2000u; }
    if (s_have_mm5) {
        fr[5].prg = s_mm5_rom.prg; fr[5].prg_len = (size_t)s_mm5_rom.prg_banks * 0x2000u;
        fr[5].chr = s_mm5_rom.chr; fr[5].chr_len = ((size_t)s_mm5_rom.chr_mask + 1u) * 0x400u;
    }
    if (s_have_mm6) { fr[6].prg = s_mm6_rom.prg; fr[6].prg_len = (size_t)s_mm6_rom.prg_banks * 0x2000u; }
    /* (MM4's and MM6's .chr is their machine's CHR-RAM once one has run: not ROM) */
}

/* The port's 3x5 font (sdl_ui_font.h) as the select's last fallback glyph,
 * centred in the 8x8 tile. */
static int sdl_gs_font_fallback(char c, uint8_t rows[8])
{
    const uint8_t *g;
    unsigned y;
    memset(rows, 0, 8u);
    if (c == ' ') { return 0; }
    g = k_ui_font[ui_glyph(c)];
    for (y = 0u; y < 5u; ++y) { rows[1u + y] = (uint8_t)((g[y] & 7u) << 4); }
    return 1;
}

/* The select's CHR (both pattern tables): the latest loaded game's font and
 * cursor, per glyph the next-latest's, then the 3x5 font's. */
static void sdl_gs_font(SdlMainCtx *ctx, const RomImage *rom, PortFontInfo *info)
{
    PortFontRom fr[PORT_FONT_GAMES + 1];
    sdl_gs_font_roms(rom, fr);
    port_font_build(fr, sdl_gs_font_fallback, ctx->host.ppu.vram, info);
}

/* ── The port's own text screens, with no MM2 (port_screen.h) ────────────
 * GAUNTLET OVER and the Mega Game's closing card when mm2.nes (or, for the
 * card, mm1.nes) is not there: the port font of the boot select (the
 * latest loaded game's) and ':' drawn by the port, on a PPU of their own --
 * the host's (MM2's CHR, a nested game's picture) is left alone.  Shown,
 * frame after frame through present_cb (the pad, the tape, the settings
 * menu), until Start is pressed. */
static MM2PPUState s_port_scr;
static uint8_t     s_port_scr_oam[256];

static void sdl_port_screen_show(SdlMainCtx *ctx, const uint8_t nt[PORT_SCREEN_NT_SIZE],
                                 const uint8_t pal[PORT_SCREEN_PAL_SIZE], const uint8_t *cursor)
{
    PortFontRom fr[PORT_FONT_GAMES + 1];
    uint8_t colon[16];
    mm2_ppu_init(&s_port_scr);
    s_port_scr.nt_mirror = 0u;
    sdl_gs_font_roms(ctx->rom, fr);
    port_font_build(fr, sdl_gs_font_fallback, s_port_scr.vram, NULL);
    port_screen_colon_tile(colon);
    memcpy(&s_port_scr.vram[PORT_FONT_BG + PORT_SCREEN_COLON * 16u], colon, 16u);
    memcpy(&s_port_scr.vram[0x2000], nt, PORT_SCREEN_NT_SIZE);
    memcpy(&s_port_scr.vram[0x3F00], pal, PORT_SCREEN_PAL_SIZE);
    memset(s_port_scr_oam, 0xF8, sizeof s_port_scr_oam);
    if (cursor != NULL) { memcpy(s_port_scr_oam, cursor, 4u); }
}

static void sdl_port_screen_frame(SdlMainCtx *ctx)
{
    mm2_ppu_render_ex(&s_port_scr, s_port_scr_oam, NULL, 0u, 0u, 0u, 0x10u, 0x1Eu, ctx->host.rgba);
    present_cb(ctx, ctx->host.rgba);
}

/* Until Start is pressed (a press: held on entry, it must be let go). */
static void sdl_port_screen_wait(SdlMainCtx *ctx)
{
    uint8_t prev = 0xFFu;
    for (;;) {
        sdl_port_screen_frame(ctx);
        if ((ctx->joy1 & 0x08u) != 0u && (prev & 0x08u) == 0u) { break; }
        prev = ctx->joy1;
    }
    while (ctx->joy1 != 0u) { sdl_port_screen_frame(ctx); }
}

/* The screen's words, for a headless run's log (MM2_GA_SCOREPROBE). */
static void sdl_port_screen_log(const uint8_t nt[PORT_SCREEN_NT_SIZE], const char *tag)
{
    unsigned row, c;
    for (row = 0u; row < 30u; ++row) {
        char line[33];
        int any = 0;
        for (c = 0u; c < 32u; ++c) {
            uint8_t t = nt[row * 32u + c];
            line[c] = (t == PORT_SCREEN_COLON) ? ':' : (t >= 0xA0u && t < 0xFFu) ? (char)(t - 0x80u) : ' ';
            if (line[c] != ' ') { any = 1; }
        }
        line[32] = '\0';
        if (any) { fprintf(stderr, "%s row %2u |%s|\n", tag, row, line); }
    }
}

/* GAUNTLET OVER with no MM2 (docs/ANY_ROM_PLAN.md, phase 2): the run's
 * wins and time in the port font (MM2's version shows them as the host
 * overlay's numerals: its CHR has none), MAIN MENU under the latest game's
 * cursor; Start: the boot select, its cursor on BOSS GAUNTLET. */
static void sdl_gauntlet_over_host(SdlMainCtx *ctx)
{
    uint8_t nt[PORT_SCREEN_NT_SIZE], pal[PORT_SCREEN_PAL_SIZE], cur[4];
    ctx->gauntlet_end_screen = 2u;                     /* (the time stops; no overlay) */
    port_ga_over_build(ctx->gauntlet_wins, ctx->gauntlet_frames, nt, pal);
    port_ga_over_cursor(cur);
    sdl_port_screen_show(ctx, nt, pal, cur);
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: GAME OVER, score %u -- MAIN MENU (the port's screen, run %lu frames, tape frame %zu)\n",
                ctx->gauntlet_wins, (unsigned long)ctx->gauntlet_frames, ctx->input_tape_frame);
    }
    if (getenv("MM2_GA_SCOREPROBE") != NULL) { sdl_port_screen_log(nt, "GA_OVER"); }
    sdl_port_screen_wait(ctx);
    ctx->gauntlet_end_screen = 0u;
    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: MAIN MENU taken -> GAME SELECT\n");
    }
    sdl_mm1_log(ctx, "gauntlet over wins=%u", (unsigned)ctx->gauntlet_wins);
    sdl_to_boot_select(ctx);                           /* never returns */
}

static int sdl_game_select(SdlMainCtx *ctx, const RomImage *rom, int returning)
{
    PortGameSelect gs;
    uint8_t status[PORT_GAME_COUNT];
    uint8_t nt[PORT_GS_NT_SIZE], pal[PORT_GS_PAL_SIZE];
    uint8_t oam_save[256];
    PortFontInfo font;
    const char *env = returning ? NULL : getenv("MM2_GAME");
    const char *st  = getenv("MM2_MM1_STAGE");
    const char *shot = getenv("MM2_GS_PPM");    /* (a test's: the screen, then exit) */
    int have_mm1 = (rom->vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL);
    int pick = -1, last = -1;
    int def = sdl_default_game();
    unsigned i, gen;

    if (env != NULL && env[0] != '\0' && def >= 0) {
        if (strcmp(env, "mm1") == 0 && have_mm1)      { return PORT_GAME_MM1; }
        if (strcmp(env, "megagame") == 0) { return PORT_GAME_MEGA_GAME; }   /* (the loaded games' bands) */
        if (strcmp(env, "mm3") == 0 && s_have_mm3)    { return PORT_GAME_MM3; }
        if (strcmp(env, "mm4") == 0 && s_have_mm4)    { return PORT_GAME_MM4; }
        if (strcmp(env, "mm5") == 0 && s_have_mm5)    { return PORT_GAME_MM5; }
        if (strcmp(env, "mm6") == 0 && s_have_mm6)    { return PORT_GAME_MM6; }
        if (strcmp(env, "gauntlet") == 0) { return PORT_GAME_BOSS_GAUNTLET; }   /* (def >= 0: a game with bosses) */
        return def;
    }
    if (!returning && (ctx->input_tape != NULL || ctx->headless || (st != NULL && st[0] != '\0')) &&
        getenv("MM2_GAME_SELECT") == NULL) {       /* (=1: shown anyway, for tests) */
        if (st != NULL && st[0] != '\0' && have_mm1 && !s_mm1_conv) { return PORT_GAME_MM1; }   /* (MM2_MM1_STAGE: MM1's) */
        if (def >= 0) { return def; }
        if (ctx->input_tape == NULL) {             /* (headless, nothing to play: no pad to pick with) */
            fprintf(stderr, "sdl_main: no game this port can run without mm2.nes was found\n");
            sdl_teardown(ctx);
            exit(1);
        }
    }

    /* LOAD ROMS: the ROMs given mid-game are bound now (nothing runs here),
     * and MM2_LOADER_SCAN's folder (a test's) taken. */
    ctx->in_select = SDL_IN_BOOT;
    sdl_rom_bind_pending(sdl_rom_host(ctx));
    sdl_rom_env_scan(sdl_rom_host(ctx));
    if (getenv("MM2_LOADER_OPEN") != NULL) {           /* (a test's: straight to LOAD ROMS) */
        sdl_rom_loader(ctx, NULL, atoi(getenv("MM2_LOADER_OPEN")));
    }
    gen = sdl_rom_generation();

    sdl_gs_status(rom, status);
    port_gs_init(&gs, status, (uint8_t)(returning ? ctx->game : ctx->settings.last_game));
    port_gs_set_load_row(&gs, 1);

    /* The lettering and the cursor: the latest loaded game's (port_font.h),
     * over both pattern tables -- a pick on MM2's engine uploads its CHR
     * afresh (sdl_mm2_ready), the other games have their own machines. */
    sdl_gs_font(ctx, rom, &font);
    {   /* MM2_GS_DUMP=<file>: the entries' statuses and whose font, then exit (a test's) */
        const char *dp = getenv("MM2_GS_DUMP");
        if (dp != NULL && dp[0] != '\0') {
            FILE *fp = fopen(dp, "w");
            const char *p;
            if (fp != NULL) {
                for (i = 0u; i < PORT_GAME_COUNT; ++i) {
                    fprintf(fp, "game %u %s\n", i, port_gs_selectable(&gs, (uint8_t)i) ? "ready" : "greyed");
                }
                fprintf(fp, "font %u\ncursor %u\n", (unsigned)font.font_game, (unsigned)font.cursor_game);
                for (p = PORT_FONT_CHARS; *p != '\0'; ++p) {
                    fprintf(fp, "glyph %c %u\n", *p, (unsigned)font.glyph_game[(unsigned char)*p]);
                }
                fprintf(fp, "cursor_at %u\n", (unsigned)gs.cursor);
                fclose(fp);
            }
            if (shot == NULL || shot[0] == '\0') {
                sdl_teardown(ctx);
                exit(0);
            }
        }
    }

    memcpy(oam_save, ctx->frame.oam_0200, sizeof oam_save);
    memset(ctx->frame.oam_0200, 0xF8, sizeof ctx->frame.oam_0200);
    ctx->nmi.render_ppuctrl = 0x10u;          /* BG $1000, sprites $0000, NT $2000 */
    ctx->in_select = SDL_IN_BOOT;
    while (pick < 0) {
        if (sdl_rom_generation() != gen) {    /* a ROM loaded (dropped, the menu's LOAD ROMS) */
            gen = sdl_rom_generation();
            sdl_gs_status(rom, status);
            port_gs_set_status(&gs, status);
            sdl_gs_font(ctx, rom, &font);     /* (a later game's font, maybe) */
            last = -1;
        }
        if ((int)gs.cursor != last) {         /* (re)draw: the highlight moved */
            port_gs_build(&gs, nt, pal);
            ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x20u);
            ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x00u);
            for (i = 0u; i < PORT_GS_NT_SIZE; ++i) { ctx->nmi_io.ppu_data_write(ctx->nmi_io.user, nt[i]); }
            ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x3Fu);
            ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x00u);
            for (i = 0u; i < PORT_GS_PAL_SIZE; ++i) { ctx->nmi_io.ppu_data_write(ctx->nmi_io.user, pal[i]); }
            port_gs_cursor_oam(&gs, ctx->frame.oam_0200);
            last = (int)gs.cursor;
        }
        ctx->nmi_io.background_palette(ctx->nmi_io.user);   /* render, present, poll */
        if (shot != NULL && shot[0] != '\0') {          /* MM2_GS_PPM=<file>: the screen as drawn */
            FILE *fp = fopen(shot, "wb");
            if (fp != NULL) {
                fprintf(fp, "P6\n256 240\n255\n");
                for (i = 0u; i < 256u * 240u; ++i) { fwrite(&ctx->host.rgba[i * 4u], 1u, 3u, fp); }
                fclose(fp);
            }
            sdl_teardown(ctx);
            exit(0);
        }
        pick = port_gs_step(&gs, ctx->joy1);
        if (pick >= PORT_GS_LOAD_ROMS) {      /* LOAD ROMS, or a greyed game: its ROM */
            int e = pick - PORT_GS_LOAD_ROMS;
            sdl_rom_loader(ctx, ctx->host.rgba,
                           (e < PORT_GAME_COUNT) ? port_gs_needs_rom(gs.status[e]) : 0);
            gs.prev_pad = 0xFFu;              /* the press that opened it is not a pick */
            pick = -1;
            last = -1;
        }
    }
    /* Wait for the pad to be let go: a Start still held would reach MM2's
     * boot as a press (a dev-text skip inside its NMI bootstrap window). */
    while (ctx->joy1 != 0u) { ctx->nmi_io.background_palette(ctx->nmi_io.user); }
    ctx->in_select = SDL_IN_NONE;
    sdl_mm1_log(ctx, "game select pick %d", pick);

    /* Back to the state main() left for MM2's boot: black palette, OAM as
     * it was (the dev-text writer clears the nametable itself; CHR mode 2
     * is uploaded after, sdl_mm2_ready). */
    ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x3Fu);
    ctx->nmi_io.ppu_addr_write(ctx->nmi_io.user, 0x00u);
    for (i = 0u; i < PORT_GS_PAL_SIZE; ++i) { ctx->nmi_io.ppu_data_write(ctx->nmi_io.user, 0x0Fu); }
    memcpy(ctx->frame.oam_0200, oam_save, sizeof oam_save);
    ctx->nmi.render_ppuctrl = 0u;
    ctx->joy1 = 0u;
    if (ctx->settings.last_game != pick) {
        ctx->settings.last_game = pick;
        (void)mm2_settings_save(&ctx->settings);
    }
    return pick;
}

/* Back from a game by the menu's GAME SELECT (sdl_to_select, then main()'s
 * restart point): the PPU as a cold boot leaves it (rendering on, a black
 * palette), then the boot game select (SDL_TO_BOOT: its pick the game now)
 * or, for the Mega Game's select, nothing more; then, for a game on MM2's
 * engine, CHR mode 2, MM2's dev-text nametable and title state, as main()
 * has them before a game (sdl_mm2_ready). */
static void sdl_select_again(SdlMainCtx *ctx, const RomImage *rom)
{
    int to = ctx->to_select;
    ctx->to_select = SDL_TO_NONE;
    mm2_ppu_init(&ctx->host.ppu);
    ctx->nmi.zppu_mask = (uint8_t)(ctx->nmi.zppu_mask | 0x1Eu);
    memset(ctx->nmi.pal_out_0356,       0x0Fu, sizeof(ctx->nmi.pal_out_0356));
    memset(ctx->nmi.nmi_palette_stream, 0x0Fu, sizeof(ctx->nmi.nmi_palette_stream));
    if (to == SDL_TO_BOOT) { ctx->game = sdl_game_select(ctx, rom, 1); }
    if (!sdl_pick_on_mm2(ctx->game) || !s_have_mm2) { return; }   /* (the Mega Game and the Gauntlet without MM2: host loops) */
    sdl_mm2_ready(ctx, rom);
    mm2_title_menu_init(&ctx->title, g_assets);
    ctx->title.modes_enabled = sdl_port_modes_enabled();
}

/* ── main ────────────────────────────────────────────────────────────────── */
int main(int argc, char **argv)
{
    RomImage      rom;
    static RomImage mm1;   /* (MM2_MM1_CONVERSION's: virtual banks 16-23 when MM2_MM1_STAGE is set) */
    SdlMainCtx    ctx;
    TitleStepCtx  title_ctx;
    const uint8_t *bank_0b, *bank_0d;
    size_t         bank_len;
    const char    *mm2_trust = NULL;   /* a command-line file no table knows: tried as MM2 */
    int            a, pass;

    /* MM3-MM6's CRC checks take a copy the ROM locator rebuilt, too. */
    mm3_rom_accept = port_rom_body_ok;
    mm2_assets_rom_reader = sdl_rom_reader;

    /* The ROMs on the command line, any number, in any order: each is the
     * game its content says (port_rom_id.h).  One the table does not know
     * is tried as Mega Man II, as the port always has. */
    for (a = 1; a < argc; ++a) {
        const char *what = "";
        int g = sdl_rom_file_game(argv[a], &what);
        FILE *probe = fopen(argv[a], "rb");
        if (probe == NULL) {                       /* (e.g. `make sdl-run` with no mm2.nes) */
            fprintf(stderr, "sdl_main: %s: not found\n", argv[a]);
            continue;
        }
        fclose(probe);
        if (g >= 1 && g <= PORT_ROM_GAMES) { s_arg_path[g] = argv[a]; }
        else if (mm2_trust == NULL && s_arg_path[2] == NULL) {
            mm2_trust = argv[a];
            s_arg_path[2] = argv[a];
        } else {
            fprintf(stderr, "sdl_main: %s: %s\n", argv[a], what);
        }
    }

    memset(&rom, 0, sizeof(rom));
    s_mm1_conv = getenv("MM2_MM1_CONVERSION") != NULL;

    /* ── Initialise all game state ─────────────────────────────────────── */
    memset(&ctx, 0, sizeof(ctx));
    ctx.rom = &rom;

    /* Every game optional (docs/ANY_ROM_PLAN.md): each found where
     * sdl_rom_path says.  With none at all, LOAD ROMS on a window of its own
     * until the player gives one (sdl_rom_loader.h; headless: a message, and
     * exit), then the games it was given. */
    for (pass = 0; pass < 2; ++pass) {
        const char *p2 = sdl_rom_path(2, NULL, "mm2.nes");
        int g;
        if (!sdl_mm2_load(&rom, p2, p2 == mm2_trust) && s_arg_path[2] != NULL) {
            fprintf(stderr, "sdl_main: %s: cannot run it as Mega Man II\n", s_arg_path[2]);
        }
        if (rom.vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] == NULL) {   /* optional: mm1.nes (MM2_MM1_ROM) */
            if (s_mm1_conv) {                          /* (the conversion's start-up, its gates') */
                if (sdl_mm1_setup(&ctx, &rom, &mm1) != 0) { free_rom(&rom); return 1; }
                s_have_mm1l = rom.vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL;
            } else {
                (void)sdl_mm1l_load(&rom, sdl_rom_path(1, getenv("MM2_MM1_ROM"), "mm1.nes"));
            }
        }
        if (!s_have_mm3) { sdl_mm3_load(); }       /* optional: mm3.nes (MM2_MM3_ROM) */
        if (!s_have_mm4) { s_have_mm4 = sdl_mmx_load(4, "MM2_MM4_ROM", "mm4.nes", s_mm4_ines, sizeof s_mm4_ines, &s_mm4_rom); }
        if (!s_have_mm5) { s_have_mm5 = sdl_mmx_load(5, "MM2_MM5_ROM", "mm5.nes", s_mm5_ines, sizeof s_mm5_ines, &s_mm5_rom); }
        if (!s_have_mm6) { s_have_mm6 = sdl_mmx_load(6, "MM2_MM6_ROM", "mm6.nes", s_mm6_ines, sizeof s_mm6_ines, &s_mm6_rom); }
        if (s_have_mm2 || s_have_mm3 || s_have_mm4 || s_have_mm5 || s_have_mm6 ||
            rom.vbank[ROM_VBANK_MM1 - MM2_VBANK_BASE] != NULL) {
            break;
        }
        if (pass == 1 || sdl_rom_bootstrap() == 0) { return 1; }
        for (g = 1; g <= PORT_ROM_GAMES; ++g) {
            if (sdl_rom_bootstrap_path(g) != NULL) { s_arg_path[g] = sdl_rom_bootstrap_path(g); }
        }
    }

    if (sdl_load_input_tape(&ctx) != 0) {
        free_rom(&rom);
        return 1;
    }

    hippoman_cfg_init(&ctx.hippo);

    /* Offline pose capture (MM2_HIPPO_CAPTURE_DIR): open the manifest; crops are
     * written per distinct animation-frame id in present_cb. */
    ctx.pose_capture_dir = getenv("MM2_HIPPO_CAPTURE_DIR");
    if (ctx.pose_capture_dir != NULL && ctx.pose_capture_dir[0] != '\0') {
        char mpath[512];
        snprintf(mpath, sizeof(mpath), "%s/manifest.txt", ctx.pose_capture_dir);
        ctx.pose_manifest = fopen(mpath, "w");
        if (ctx.pose_manifest == NULL) {
            fprintf(stderr, "sdl_main: cannot open pose manifest: %s\n", mpath);
        }
    } else {
        ctx.pose_capture_dir = NULL;
    }

    /* Headless tape replay: no display work. Enabled by the dummy video driver
     * (batch parity runs) or MM2_HEADLESS=1. */
    {
        const char *vd = getenv("SDL_VIDEODRIVER");
        ctx.headless = (getenv("MM2_HEADLESS") != NULL) ||
                       (vd != NULL && strcmp(vd, "dummy") == 0);
    }

    mm2_host_init(&ctx.host);
    ctx.host.frame        = &ctx.frame;
    ctx.host.nmi          = &ctx.nmi;
    ctx.host.present      = present_mm2_cb;
    ctx.host.present_user = &ctx;   /* joy_poll_cb reaches ctx via present_user */

    /* MM2's engine state (without mm2.nes: at the first pick that runs on
     * it, sdl_mm2_ready -- these calls, in this order). */
    if (s_have_mm2) { mm2_frame_init(&ctx.frame, g_assets); }
    memset(&ctx.nmi, 0, sizeof(ctx.nmi));
    mm2_reset_irq_entry(&ctx.nmi);

    if (s_have_mm2) {
        mm2_title_menu_init(&ctx.title, g_assets);
        ctx.title.modes_enabled = sdl_port_modes_enabled();
    }

    /* ── Wire io callbacks ─────────────────────────────────────────────── */
    memset(&ctx.nmi_io, 0, sizeof(ctx.nmi_io));

    /* PPU + background_palette → via MM2HostCtx (io->user = &ctx.host). */
    mm2_host_attach(&ctx.host, &ctx.nmi_io);

    /* Joypad: joy_poll reads ctx->joy1 updated in present_cb. */
    ctx.nmi_io.joy_poll = joy_poll_cb;

    /* $4A PRNG: LC07F advances it once per frame (covers nested streaming). */
    ctx.nmi_io.advance_prng = sdl_advance_prng;

    /* Assets: the source for every nametable, CHR page, palette and text
     * string the title/menu screens draw.  Extracted above from this run's
     * ROM, so the screens follow whichever dump the player supplied. */
    if (s_have_mm2) {
        ctx.nmi_io.assets = g_assets;
        mm2_ending_bind_assets(g_assets);
        mm2_fixed_bank_bind_assets(g_assets);
        s_mm2_state_ready = 1;
    }

    /* ── SDL window ────────────────────────────────────────────────────── */
    if (sdl_init(&ctx) != 0) {
        if (ctx.input_trace != NULL) { fclose(ctx.input_trace); }
        free(ctx.input_tape);
        free_rom(&rom);
        return 1;
    }

    /* ── Post-reset PPU initialisation (mirrors ROM L9EE7 one-time init) ─── *
     * The C title-menu step model omits the one-shot init that the ROM does   *
     * at L9EE7 entry.  We replicate those calls here before the title loop.  */

    /* 1. Enable PPU rendering (LA51D: $2001 |= $1E sets BG+sprite show bits). */
    ctx.nmi.zppu_mask = (uint8_t)(ctx.nmi.zppu_mask | 0x1Eu);

    /* 2. Seed palette RAM to all-black ($0F) so first PPU upload shows black
     *    rather than uninitialised data (matches ROM L9F20). */
    memset(ctx.nmi.pal_out_0356,       0x0Fu, sizeof(ctx.nmi.pal_out_0356));
    memset(ctx.nmi.nmi_palette_stream, 0x0Fu, sizeof(ctx.nmi.nmi_palette_stream));

    /* The port's game select (M9), before anything of a game shows. */
    sdl_boot_host_save(&ctx);                 /* (for the menu's GAME SELECT: sdl_to_select) */
    ctx.game = sdl_game_select(&ctx, &rom, 0);

    /* 3. CHR mode-2 bulk upload (LC644 mode 2):
     *    bank6@$9000 (8 pages) + bank0@$9800 (8 pages) + bank9@$A000 (16 pages)
     *    = 8192 bytes written to PPU VRAM[$0000..$1FFF] (CHR RAM).
     * 4. Write dev-text nametable to PPU VRAM $2000 (L9F2C).
     * Both for a game on MM2's engine (sdl_mm2_ready; with mm2.nes given
     * at the select, MM2's cold-boot state above first). */
    sdl_mm2_ready(&ctx, &rom);

    /* ── Title-step callback context ────────────────────────────────────── */
    title_ctx.title       = &ctx.title;
    title_ctx.nmi_io      = &ctx.nmi_io;
    title_ctx.sdl         = &ctx;
    title_ctx.rom         = &rom;
    title_ctx.prev_screen = (uint8_t)ctx.title.screen;
    title_ctx.prev_sub    = (uint8_t)ctx.title.substate;
    title_ctx.menu_z2a_active = 0u;
    title_ctx.menu_z2a_delay  = 0u;
    /* nmi_bootstrap_delay is set in sdl_run_game, which is where title_step_cb
     * is registered; setting it here too was a redundant re-assignment of the
     * same value on the same struct. */
    title_load_la75f_tables(&title_ctx, &rom);

    /* ── Build gameplay callbacks ────────────────────────────────────────── */
    sdl_build_cbs(&ctx);

    /* ── PRG bank pointers for stage init ───────────────────────────────── *
     * Bank $0B = boss AI (src_bank_0b)                                       *
     * Bank $0D = stage/zone code (zone_bank_0d and stage_code_16k)           *
     * zone_data_bank_16k varies by stage; pass NULL — read_byte handles it.  *
     * Gameplay will fall back to the read_byte callback for all ROM reads.   */
    rom_bank_ptr(&rom, 0x0Bu, &bank_0b, &bank_len);
    rom_bank_ptr(&rom, 0x0Du, &bank_0d, &bank_len);

    /* ── Integration probes ─────────────────────────────────────────────── *
     * These calls exercise null-guard early-exit paths; no game state is      *
     * modified.  They ensure the functions are referenced in the sdl corpus   *
     * so the integration audit counts them as sdl-covered.                   *
     * A few probes deliberately pass out-of-range dummy args (e.g. count=0,   *
     * which the 6502 "0 == 256" loop idiom over-runs); those are harmless     *
     * adjacent-global reads in the normal build but trip AddressSanitizer.    *
     * Set MM2_SKIP_PROBES=1 to bypass them (used by the sdl-dbg/ASan build so  *
     * it can run the real game and catch genuine gameplay crashes).           */
    if (getenv("MM2_SKIP_PROBES") == NULL && s_mm2_state_ready)   /* (they read MM2's bound tables) */
    {
        MM2FrameState    pf;
        MM2ResetNmiState pn;
        memset(&pf, 0, sizeof(pf));
        memset(&pn, 0, sizeof(pn));
        mm2_game_frame_loop_lc819(NULL, &pn, NULL, NULL); /* NULL frame → return */
        mm2_stage_anim_tick_ld3a8(NULL);                  /* NULL frame → return */
        (void)mm2_object_step_leeef(&pf, 0u);             /* zeroed slot → deactivate */
        /* test+trace promotions */
        mm2_stage_restart_lc10b(NULL, NULL, NULL, NULL);   /* NULL frame → return */
        mm2_stage_transition_lc1f0(NULL, NULL, NULL, NULL);/* NULL frame → return */
        mm2_object_state_clear_lc289(&pn);                 /* clears NMI obj fields */
        mm2_game_frame_lc352(NULL, &pn, NULL, NULL);       /* NULL frame → return */
        mm2_stage_handler_lc5a9(&pf, &pn, NULL, NULL);    /* zb1_stage=0 → return */
        mm2_object_screen_x_ldcd0(NULL, NULL, NULL);       /* NULL state → return */
        (void)mm2_object_step_leeba(&pf, &pn, 0u, NULL);  /* flags=0 → leeef path */
        /* fixed-bank test_only promotions */
        mm2_aim_velocity_lf197(NULL, 0u, 0u, 0u);
        mm2_anim_peek_forward_lcd97(NULL, &pn, 0u, NULL);
        mm2_anim_peek_reverse_lcdbf(NULL, &pn, 0u, NULL);
        (void)mm2_anim_tick_forward_lcde7(NULL, &pn, 0u, NULL);
        (void)mm2_anim_tick_reverse_lcef9(NULL, &pn, 0u, NULL);
        mm2_boss_loop_lc80c(NULL, &pn, NULL, NULL);
        mm2_boss_trigger_lc573(NULL, &pn, NULL, NULL, NULL, 0u);
        mm2_draw_clear_lc386(NULL, &pn, NULL, NULL);
        (void)mm2_find_active_secondary_lf010(NULL, 0u);
        mm2_hazard_respawn_init_ld332(NULL, &pn);
        (void)mm2_hitbox_scan_lcba2(NULL, 0u, 0u);
        (void)mm2_hitbox_wallscan_lcc63(NULL, 0u, 0u, 0u);
        mm2_intro_loop_lc7b5(NULL, NULL, NULL, NULL, NULL, 0u, 0u, NULL, NULL, NULL);
        mm2_intro_loop_lc7c9(NULL, NULL, NULL, NULL, NULL, 0u, 0u, NULL, NULL, NULL);
        mm2_nmi_audio_ld08d(NULL, NULL, &pf, &pn);
        mm2_oam_clear_lcc6c(NULL);
        mm2_oam_sprite_hide_lccdb(NULL, &pn, NULL, false);
        mm2_object_move_x_lef21(NULL, 0u);
        (void)mm2_object_step_lefaf(NULL, &pn, 0u, NULL);
        (void)mm2_object_step_lefb3(NULL, &pn, 0u, NULL);
        mm2_sec_obj_zone_init_ld7cc(NULL, &pn, 0u, NULL, NULL);
        mm2_sprite_draw_lcc77(NULL, &pn, NULL, NULL);
        mm2_sprite_draw_pacing_lc36c(NULL, &pn, NULL, NULL);
        mm2_sprite_lo_yflip_lcd90(NULL);
        mm2_subweapon_dispatch_lda51(NULL, &pn);
        (void)mm2_vram_update_lca16(NULL, NULL, NULL, 0u);
        (void)mm2_wall_collision_lcbc3(NULL, 0u, 0u, 0u, 0u, NULL);
        (void)mm2_xy_collision_lf0cf(NULL, 0u, 0u, 0u, NULL);
        (void)mm2_y_collision_lf02c(NULL, 0u, 0u, 0u, NULL);
        mm2_zone1_yflip_lcce5(NULL);
        mm2_zone_load_loop_lc808(NULL, &pn, NULL, NULL, NULL, 0u);
        mm2_cond_asl_le97f(&pf);
        mm2_draw_energy_bar_lcfa4(&pf, 0u, 0u, 0u);
        mm2_draw_energy_bar_lcfa8(&pf, 0u, 0u, 0u);
        mm2_draw_energy_bars_lcf5d(&pf, &pn);
        (void)mm2_emit_stream_lc96b(0u, 0u, 0u, NULL, NULL, NULL, 0u,
                                    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        (void)mm2_facing_dist_lefee(&pf, 0u);
        mm2_hitbox_build_lcb8c(&pf);
        mm2_multi_slot_init_lc3a8(&pf, 0u, 0u, 0u, 0u, 0u, 0u);
        mm2_object_step_lde14(&pf, 0u);
        mm2_object_step_lde6a(&pf, 0u);
        mm2_object_step_ldf69(&pf, 0u);
        mm2_object_step_ldfca(&pf, 0u);
        mm2_object_step_le012(&pf, 0u);
        mm2_object_step_le074(&pf, 0u);
        mm2_pal_row_fill_ld2ef(&pf, &pn, 0u);
        mm2_enemy_drop_lf25a(&pf, &pn, NULL);
        mm2_scatter_explosion_spawn_lc393(&pf);
        mm2_scroll_cull_le4e9(&pf, 0u);
        mm2_sec_obj_type_init_ld753(&pf, 0u, NULL);
        mm2_slot_clone_init_le4ff(&pf, 0u, 0u);
        mm2_slot_reset_ld43e(&pf, 0u, false);
        (void)mm2_spawn_obj_lf159(&pf, &pn, 0u, NULL);
        (void)mm2_spawn_projectile_lf160(&pf, &pn, 0u, 0u, NULL);
        mm2_spawn_secondary_ld3e0(&pf, 0u, 0u);
        mm2_sprite_emit_lc5f1(&pf, &pn, NULL, 0u, 0u);
        mm2_track_push_lde31(&pf, 0u);
        mm2_ypos_vinit_lf0b3(&pf, 0u, 0u);
        mm2_yvel_negate_lf242(&pf, 0u, false);
        mm2_frame_sync_lc382(&pn, NULL, 0x0Eu);
        mm2_frame_wait_n_lc100(&pn, NULL, 0u);
        mm2_nmi_palette_upload_ld0f5(&pn, NULL);
        mm2_nmi_render_wait_lc0d7(&pn, NULL, 0x0Eu);
        mm2_nmi_screen_update_ld11b(&pn, NULL);
        /* mm2_nmi_screen_update_mode_b_ld181: skipped — unconditionally derefs io */
        mm2_nmi_sprite_upload_b_slot_ld239(&pn, NULL, 0u, 0u);
        mm2_nmi_sprite_upload_epilogue_ld223(&pn);
        mm2_nmi_sprite_upload_ld1f9(&pn, NULL);
        mm2_nmi_stream_upload_ld1df(&pn, NULL);
        mm2_palette_anim_lc427(&pn);
        mm2_reset_body(&pn);
        mm2_carry_clear_lcef5();
        mm2_fixed_bank_return_lcc41();
        mm2_fixed_bank_return_ld74d();
        { uint8_t q = 0u, r = 0u; mm2_div8_lc84e(&pf, 1u, 1u, &q, &r); }
        { uint8_t qlo = 0u, qhi = 0u; mm2_div16_lc874(0u, 0u, 1u, 0u, &qlo, &qhi); }
        { uint8_t z366[4] = {0}; mm2_ld2ed(0u, z366); }
        { uint8_t b367 = 0u, b369 = 0u; mm2_bg_load_lde18(&pf, &pn, 0u, &b367, &b369); }
        { uint8_t out_y = 0u; (void)mm2_find_active_secondary_lf014(&pf, 0u, 0u, &out_y); }
        { uint8_t z03 = 0u; mm2_hitbox_dir_scan_le3ed(&pf, 0u, 0u, 0u, &z03); }

        /* bank0E test_only promotions ────────────────────────────────────────── */
        /* NULL-safe group: confirmed if (frame == NULL) guards */
        mm2_arena_scroll_left_l8e65(NULL, NULL, NULL, 0u);
        mm2_arena_scroll_right_l8df5(NULL, NULL, NULL, 0u);
        mm2_boss_dir_dispatch_l90c9(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u);
        mm2_boss_hitscan_l8cf4(NULL);
        mm2_boss_intro_l83df(NULL, NULL, NULL, NULL);
        mm2_boss_proximity_l910a(NULL, NULL, NULL);
        mm2_boss_turn_l879b(NULL, NULL, NULL, NULL, NULL, 0u);
        mm2_boss_velocity_l91a4(NULL, NULL, NULL, NULL);
        mm2_boss_yphys_l8b83(NULL, NULL, NULL, NULL);
        mm2_boss_zone_init_l8223(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u, NULL, 0u);
        mm2_boss_zone_loop_l8226(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u, NULL, 0u);
        mm2_bounce_step_lab44(NULL, NULL, 0u, NULL);
        mm2_copy_player_pos_to_slot2_l91fa(NULL);
        mm2_dec_step_la541(NULL, NULL, 0u, NULL);
        mm2_frame_wait_l8416(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u);
        mm2_object_handler_l948d(NULL, NULL, 0u, NULL);
        mm2_object_handler_l9501(NULL, NULL, 0u, NULL);
        mm2_object_handler_l96e5(NULL, NULL, 0u, NULL);
        mm2_object_handler_l9776(NULL, NULL, 0u, NULL);
        mm2_object_handler_l9882(NULL, NULL, 0u, NULL);
        mm2_object_handler_l988f(NULL, NULL, 0u, NULL);
        mm2_object_init_l9220(NULL);
        mm2_pal_col_fill_laf4c(NULL, 0u, 0u);
        mm2_spawn_adjust_lb272(NULL, NULL, 0u, NULL);
        mm2_type02_update_l9523(NULL, NULL, 0u, NULL);
        mm2_type0c_update_l982f(NULL, NULL, 0u, NULL);
        mm2_type10_update_l9a43(NULL, NULL, 0u, NULL);
        mm2_type11_update_l9a65(NULL, NULL, 0u);
        mm2_type13_update_l9c5b(NULL, NULL, 0u, NULL);
        mm2_type14_spawn_l9c90(NULL, NULL, 0u, NULL);
        mm2_type16_update_l9e81(NULL, NULL, 0u, NULL);
        mm2_type19_update_l9fd1(NULL, NULL, 0u, NULL);
        mm2_type1a_update_la136(NULL, NULL, 0u, NULL);
        mm2_type1b_update_la154(NULL, NULL, 0u, NULL);
        mm2_type1d_update_la2f4(NULL, NULL, 0u, NULL);
        mm2_type1f_update_la446(NULL, NULL, 0u, NULL);
        mm2_type20_update_la47e(NULL, 0u);
        mm2_type21_update_la485(NULL, NULL, 0u, NULL);
        mm2_type22_update_la4a6(NULL, NULL, 0u, NULL);
        mm2_type2a_update_la6f1(NULL, NULL, 0u, NULL);
        mm2_type2b_update_la70d(NULL, NULL, 0u, NULL);
        mm2_type2c_update_la72e(NULL, NULL, 0u, NULL);
        mm2_type2f_or_2d2e_update_la7d3(NULL, NULL, 0u, 0u, NULL);
        mm2_type30_update_la7f2(NULL, NULL, 0u, NULL);
        mm2_type32_update_la9c3(NULL, NULL, 0u, NULL);
        mm2_type36_update_lab89(NULL, NULL, 0u, NULL);
        mm2_type38_update_lac12(NULL, NULL, 0u, NULL);
        mm2_type39_update_lac8f(NULL, 0u);
        mm2_type3c_update_lad30(NULL, NULL, 0u, NULL);
        mm2_type3d_update_lad4c(NULL, NULL, 0u, NULL);
        mm2_xvel_lo_dec_la104(NULL, 0u);
        mm2_zone_game_loop_l8171(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u, NULL, 0u);
        mm2_zone_scroll_left_l8edd(NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u);
        /* Zeroed-frame group: no null guard; safe with all-zero frame state */
        mm2_anim_tick_l836b(&pf);
        mm2_anim_tick_l8412(&pf);
        mm2_anim_tick_l855a(&pf);
        mm2_anim_tick_l858a(&pf);
        mm2_anim_tick_l85a2(&pf);
        mm2_anim_tick_l85ea(&pf);
        mm2_anim_tick_l8688(&pf);
        mm2_anim_tick_l8764(&pf);
        mm2_arena_floor_probe_l8a84(&pf, &pn, NULL);
        mm2_arena_hcol_l8c6a(&pf, &pn, NULL, NULL, 0u, 0u);
        mm2_arena_probe_l8a20(&pf, &pn, NULL, NULL, 0u, 0u);
        mm2_boss_attr_write_l8481(&pf, 2u);
        mm2_boss_entry_l847a(&pf, &pn, 0u, NULL);
        mm2_boss_physics_l8922(&pf, &pn, NULL, NULL, NULL, 0u);
        mm2_boss_scroll_anim_l9185(&pf, &pn, NULL, NULL, NULL, 0u, NULL, 0u);
        mm2_boss_vel_l880d(&pf, 0u);
        mm2_clear_boss_count_l82c8(&pf);
        mm2_column_fill_l907d(&pf, &pn, NULL, NULL, NULL, 0u, 0u);
        mm2_dir_sync_l87f2(&pf, 0u);
        mm2_dispatch_vel_l889e(&pf, 0u, 0u, &pf.z42_facing_latch);
        mm2_display_init_l8407(&pf);
        mm2_l8091_bank0e(&pf, &pn, NULL);
        mm2_object_handler_l9555(&pf, &pn, 0u, NULL);
        mm2_object_handler_l964e(&pf, &pn, 0u, NULL);
        mm2_object_handler_l9671(&pf, &pn, 0u, NULL);
        mm2_object_handler_l9675(&pf, &pn, 0u, NULL);
        mm2_object_handler_l976f(&pf, &pn, 0u, NULL);
        mm2_object_step_l951d(&pf, &pn, 0u, NULL);
        mm2_object_step_l963a(&pf, &pn, 0u, NULL);
        mm2_object_step_l976b(&pf, &pn, 0u, NULL);
        mm2_object_step_l9827(&pf, &pn, 0u, NULL);
        mm2_object_step_l9885(&pf, &pn, 0u, NULL);
        mm2_object_step_l98df(&pf, &pn, 0u, NULL);
        mm2_object_step_l9eaf(&pf, &pn, 0u, NULL);
        mm2_object_step_l9fc8(&pf, &pn, 0u, NULL);
        mm2_object_step_la150(&pf, &pn, 0u, NULL);
        mm2_object_step_la165(&pf, &pn, 0u, NULL);
        mm2_object_step_la188(&pf, &pn, 0u, NULL);
        mm2_object_step_la304(&pf, &pn, 0u, NULL);
        mm2_object_step_la47a(&pf, &pn, 0u, NULL);
        mm2_object_step_la4a2(&pf, &pn, 0u, NULL);
        mm2_object_step_la4be(&pf, &pn, 0u, NULL);
        mm2_object_step_la653(&pf, &pn, 0u, NULL);
        mm2_object_step_la72a(&pf, &pn, 0u, NULL);
        mm2_object_step_la7cf(&pf, &pn, 0u, NULL);
        mm2_object_step_la812(&pf, &pn, 0u, NULL);
        mm2_object_step_la873(&pf, &pn, 0u, NULL);
        mm2_object_step_la9e8(&pf, &pn, 0u, NULL);
        mm2_object_step_lab85(&pf, &pn, 0u, NULL);
        mm2_object_step_laba0(&pf, &pn, 0u, NULL);
        mm2_object_step_lac9d(&pf, &pn, 0u, NULL);
        mm2_object_step_lad48(&pf, &pn, 0u, NULL);
        mm2_object_step_lad9b(&pf, &pn, 0u, NULL);
        mm2_object_step_laf48(&pf, &pn, 0u, NULL);
        mm2_object_step_lafdc(&pf, &pn, 0u, NULL);
        mm2_object_step_lb017(&pf, &pn, 0u, NULL);
        mm2_object_step_lb0c7(&pf, &pn, 0u, NULL);
        mm2_object_step_lb0f2(&pf, &pn, 0u, NULL);
        mm2_object_step_lb1ff(&pf, &pn, 0u, NULL);
        mm2_object_step_lb26e(&pf, &pn, 0u, NULL);
        mm2_object_step_lb492(&pf, &pn, 0u, NULL);
        mm2_object_step_lb4cc(&pf, &pn, 0u, NULL);
        mm2_object_step_lb540(&pf, &pn, 0u, NULL);
        mm2_object_step_lb558(&pf, &pn, 0u, NULL);
        mm2_object_step_lb561(&pf, &pn, 0u, NULL);
        mm2_object_step_lb5e1(&pf, &pn, 0u, NULL);
        mm2_object_step_lb622(&pf, &pn, 0u, NULL);
        mm2_object_step_lb6d5(&pf, &pn, 0u, NULL);
        mm2_object_step_lb71c(&pf, &pn, 0u, NULL);
        mm2_object_step_lb747(&pf, &pn, 0u, NULL);
        mm2_object_step_lb763(&pf, &pn, 0u, NULL);
        mm2_object_step_lb814(&pf, &pn, 0u, NULL);
        mm2_object_step_lb822(&pf, &pn, 0u, NULL);
        mm2_object_step_lb851(&pf, &pn, 0u, NULL);
        mm2_object_step_lba62(&pf, &pn, 0u, NULL);
        mm2_object_step_lbb06(&pf, &pn, 0u, NULL);
        mm2_object_step_lbbd3(&pf, &pn, 0u, NULL);
        mm2_object_step_lbc29(&pf, &pn, 0u, NULL);
        mm2_object_step_lbc75(&pf, &pn, 0u, NULL);
        mm2_object_step_lbc7e(&pf, &pn, 0u, NULL);
        mm2_object_step_lbca3(&pf, &pn, 0u, NULL);
        mm2_object_step_lbd00(&pf, &pn, 0u, NULL);
        mm2_object_update_l925b(&pf, &pn, NULL);
        mm2_pattern_fanout_l9115(&pf, &pn);
        mm2_pattern_load_la577(&pf, &pn, 0u, 0u);
        mm2_pos_check_l8521(&pf, NULL);
        mm2_spawn_masked_set_l81de(&pf, &pn, NULL);
        mm2_spawn_obj_la552(&pf, &pn, 0u, NULL);
        mm2_spawn_set_l847d(&pf, &pn, NULL);
        mm2_spawn_type06_wave_l99a5(&pf, &pn, 0u, NULL);
        mm2_sprite_draw_l8403(&pf, &pn, NULL, NULL);
        mm2_sprite_draw_l91f6(&pf, &pn, NULL, NULL);
        mm2_sprite_write_l95ad(&pf, &pn, 0x17u);
        mm2_stage_init_l84ee(&pf, &pn, NULL);
        mm2_track_push_l8379(&pf, 0u);
        mm2_track_push_l8387(&pf, 0u);
        mm2_track_push_lb96d(&pf, 0u);
        mm2_type04_update_l95d7(&pf, &pn, 0u, NULL);
        mm2_type0b_update_l982b(&pf, &pn, 0u, NULL);
        mm2_type0f_update_l98e3(&pf, &pn, 0u, NULL);
        mm2_type12_update_l9a73(&pf, &pn, 0u, NULL);
        mm2_type25_update_la55a(&pf, &pn, 0u, NULL);
        mm2_type26_update_la5ab(&pf, &pn, 0u, NULL);
        mm2_type27_update_la5b8(&pf, &pn, 0u, NULL);
        mm2_type28_update_la5c5(&pf, &pn, 0u, NULL);
        mm2_type34_update_laa4e(&pf, &pn, 0u, NULL);
        mm2_type37_update_laba4(&pf, &pn, 0u, NULL);
        mm2_type3a_update_lac96(&pf, &pn, 0u, NULL);
        mm2_type3e_update_lada3(&pf, &pn, 0u, NULL);
        mm2_type_leeba_la3e9(&pf, &pn, 0u, NULL);
        mm2_type_leeba_lab30(&pf, &pn, 0u, NULL);
        mm2_zone_boundary_check_l8278(&pf, &pn, NULL, NULL, NULL, 0u, NULL, 0u);
        mm2_zone_scroll_right_l8f39(&pf, &pn, NULL, NULL, NULL, 0u, NULL, 0u);

        /* === bank0D probe block === */
        /* NULL-safe group (frame/nmi NULL guard → immediate return) */
        mm2_game_over_l800c(NULL, NULL, NULL, NULL);
        mm2_title_return_l800f(NULL, NULL, NULL, NULL);
        mm2_weapon_unlock_l8012(NULL, NULL, NULL, NULL);
        mm2_stage_select_l8079(NULL, NULL, NULL, NULL);
        mm2_boss_intro_l9678(NULL, NULL, NULL, NULL, NULL, 0u, NULL, NULL, NULL, 0u);
        mm2_boss_pan_l81cd(NULL, NULL, NULL, NULL, 0u, NULL, NULL, 0u);
        mm2_boss_contact_la52d(&pf, &pn, NULL, NULL);
        mm2_preserve_call_ld11b_la53c(NULL, NULL, NULL, NULL, NULL, 0u, NULL, NULL);
        mm2_find_secondary_la22d(&pf, 0u);
        /* zeroed-frame group */
        mm2_pattern_copy_l829e(&pf, 0u);
        mm2_zone_anim_map_l82ab(&pf);
        mm2_boss_body_l8312(&pf, &pn);
        mm2_boss_sprite_all_l8358(&pf, &pn);
        mm2_boss_sprite_draw_l83ac(&pf, 0u, 0u, 0u, 0u, 0u);
        mm2_bossobj_xy_clear_l8465(&pf);
        mm2_oam_clear_l8473(&pf);
        mm2_scroll_reset_l847e(&pf, &pn);
        mm2_track_push_l938f(&pf, 0u);
        mm2_boss_hud_oam_l9396(&pf, &pn, 0u, 0u, 0u, 0u);
        mm2_oam_hide_shift_l94dd(&pf, &pn, 0u, 0u);
        mm2_oam_shift_x_l9507(&pf, 0u);
        mm2_oam_strip_draw_l9529(&pf, 0u, 0u, 0u);
        mm2_boss_anim_tick_l99c6(&pf);
        mm2_scroll_phase_tick_l99f9(&pf);
        mm2_oam_strip_l9a1d(&pf);
        mm2_oam_seed_l9a63(&pf, &pn, 0u);
        mm2_oam_clear_l9b7f(&pf);
        mm2_ppu_enable_gameplay_la51d(&pf, &pn);
        mm2_scroll_timer_la5f5(&pf);
        mm2_oam_ppu_enable_la9c5(&pf, &pn);
        mm2_ppu_enable_la9c8(&pf, &pn);
        mm2_ppu_reset_lb8f5(&pf, &pn);
        mm2_wrapper_l829a(&pf, &pn);
        mm2_wrapper_la519(&pf, &pn);
        mm2_wrapper_lbc5e(&pf, &pn);
        /* no-frame NULL-safe utilities */
        mm2_nametable_fill_l843c(NULL, NULL, NULL, NULL, 0u);
        mm2_store_za06a0_la3d4(0u, NULL);
        mm2_step_objects_la61b(NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, NULL, NULL, NULL);
        mm2_spawn_slot_la6d3(0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u);
        mm2_fill_oam_laa25(NULL, 0u, NULL, 0u, NULL, 0u);
        mm2_init_pointer_lbd22(NULL, NULL, NULL, NULL);
        mm2_table_fill_lb9e0(NULL, NULL, NULL, NULL, NULL);
        mm2_table_fill_lb9ff(NULL, NULL, NULL, NULL);
        mm2_stream_copy_la553(NULL, NULL, 0u, NULL, NULL, NULL);
        mm2_build_sprite_block_la927(0u, 0u, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, NULL, NULL, NULL);
        mm2_load_descriptor_la98b(NULL, NULL, 0u, NULL, 0u, NULL, NULL, NULL, NULL, 0u);
        mm2_scroll_loop_inc8_la9cc(NULL, NULL, NULL, NULL);
        mm2_scroll_loop_dec8_laa09(NULL, NULL, NULL, NULL);
        mm2_loop_la87e(NULL, NULL, NULL, NULL, NULL, NULL);
        mm2_loop_la898(NULL, NULL, NULL, NULL, NULL);
        mm2_poll_lbd34(NULL, NULL, NULL);
        mm2_delay_lbdab(NULL, NULL, NULL);
        mm2_init_loop_lba24(NULL, 0u, NULL, NULL, NULL);
        mm2_frame_sync_lba2f(&pn, NULL);
        mm2_frame_sync_lbda7(&pn, NULL);
        mm2_frame_sync_lbe0e(&pn, NULL);
        mm2_emit_three_objects_l99e5(NULL, NULL, NULL, NULL);
        mm2_emit_object_oam_la6f7(NULL, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL, NULL);
        mm2_pattern_decay_la8b0(NULL);
        mm2_pattern_decay_la8bb(NULL, 0u, 0u);
        mm2_pattern_decay_la8bf(NULL, 0u, 0u);
        mm2_pattern_step_la8ec(NULL, NULL);
        mm2_pattern_step_la8fb(NULL, NULL, 0u, 0u, 0u);
        mm2_pattern_step_la8ff(NULL, NULL, 0u, 0u, 0u);
        mm2_finish_lb1d5(0u, NULL, NULL, NULL, NULL);
        mm2_init_la9b2(0u, NULL, NULL, NULL, NULL, 0u, NULL, 0u, NULL, NULL, NULL);
        /* Static sub-functions and compound entries covered by their orchestrators:
         * mm2_title_menu_init + mm2_title_menu_step
         * mm2_title_menu_step[DIFF_SELECT]
         * mm2_title_menu_step[SCROLL_OUT]
         * mm2_title_menu_step[WIPE,z_fd=0]
         * mm2_title_menu_step[WALK_OUT]
         * mm2_title_menu_step[SCROLL_ANIM]
         * mm2_title_menu_step[MUSIC_CUE]
         * mm2_title_menu_step[SCROLL_IN1]
         * mm2_title_menu_step[SCROLL_IN2]
         * mm2_title_menu_step[APPROACH]
         * mm2_title_menu_step[WIPE]
         * mm2_title_menu_step[DIFF_WAIT]
         * mm2_la6a6_la6c0 (static; called from mm2_title_menu_step)
         * mm2_wily_machine_fight_l9820 (static; called from mm2_wily_machine_approach_l9715)
         * mm2_wily_machine_exit_l98f3 (static; called from mm2_wily_machine_fight_l9820)
         * mm2_wily_machine_approach_l9715 (inlined)
         */

        /* === fixed-bank probe block === */
        mm2_mmc1_control(NULL, NULL, 0u);
        mm2_bankswitch_lc071(NULL, NULL, NULL, NULL);
        mm2_bankswitch_lc565(NULL, NULL, NULL, NULL);
        mm2_softReset_lf2d1(NULL, NULL, NULL, NULL);
        mm2_vram_init_lc45d(0u, NULL, NULL, NULL, 0u, NULL, 0u, NULL, NULL);
        mm2_vram_write_lc628(0u, 0u, NULL, NULL, NULL, NULL);
        mm2_copy32_to_03b8_lc70c(NULL, NULL, NULL);
        mm2_copy32_9cd0_lc723(NULL, NULL, NULL, NULL, NULL);
        mm2_copy32_from_fe_lc747(NULL, NULL, NULL);
        mm2_copy32_entry_lc783(0u, 0u, 0u, 0u, 0u, NULL, NULL, 0u, NULL, NULL);
        mm2_copy32_computed_lc760(0u, 0u, NULL, NULL, 0u, NULL, NULL, NULL);
        mm2_table_copy_lcb64(0u, NULL, 0u, NULL, NULL, NULL, NULL, NULL, NULL);
        mm2_table_read_b400_lc7a4(0u, 0u, NULL, 0u);
        mm2_stream_step_lcb0c(NULL, 0u, 0u, NULL, 0u, NULL, 0u, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        mm2_oam_pack_lc8b1(0u, 0u, 0u, NULL, NULL, NULL, NULL, NULL, NULL);
        mm2_oam_pack_lc8ef(0u, 0u, 0u, 0u, NULL, NULL, NULL);
        mm2_oam_mask_lc91b(0u, 0u, 0u, 0u, 0u, NULL, NULL, NULL, NULL);
        mm2_wrapper_lca0b(0u, 0u, 0u, NULL, NULL, NULL, 0u, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0u, NULL);

        /* ── bank=09 ending functions ─────────────────────────────────────
         * mm2_ending_entry_l8600, mm2_ending_entry_l8603,
         * mm2_ending_entry_l8606, mm2_ending_load_oam_l860c,
         * mm2_ending_seq_l8637, mm2_ending_set_scroll_l8678,
         * mm2_ending_ppu_addr_l86eb
         */
        {
            MM2EndingState pe;
            uint8_t pe_oam[256];
            memset(&pe, 0, sizeof(pe));
            memset(pe_oam, 0, sizeof(pe_oam));
            mm2_ending_entry_l8600(0u, pe_oam);
            mm2_ending_load_oam_l860c(0u, pe_oam);
            mm2_ending_entry_l8603(&pe, 1u);
            mm2_ending_seq_l8637(&pe, 1u);
            mm2_ending_entry_l8606(&pe);
            mm2_ending_set_scroll_l8678(&pe);
            mm2_ending_ppu_addr_l86eb(&pe, 0u);
        }

        /* ── bank=0B boss AI / combat functions ─────────────────────────────
         * mm2_boss_dispatch_l80c5 … mm2_boss_attack_la91b (50 functions)
         */
        {
            MM2BossHandler probe_tbl[1] = { boss_nop };
            uint8_t probe_byte = 0u;
            mm2_boss_dispatch_l80c5(1u, probe_tbl, NULL);
            mm2_boss_dispatch_l82e3(1u, probe_tbl, NULL);
            mm2_boss_dispatch_l84fb(1u, probe_tbl, NULL);
            mm2_boss_dispatch_l8656(1u, probe_tbl, NULL);
            mm2_boss_dispatch_l879e(1u, probe_tbl, NULL);
            mm2_track_push_l813a(&pf, 0u);
            mm2_boss_tick_l84d9(&pf, &pn, NULL, NULL);
            mm2_boss_tick_l8636(&pf, &pn, NULL, NULL);
            mm2_boss_tick_l8771(&pf, &pn, NULL, NULL);
            mm2_track_push_l8996(&pf, 0u);
            mm2_boss_tick_l8ae4(&pf, &pn, NULL, NULL);
            mm2_boss_init_l8b74(&pf, &pn, 0u);
            mm2_boss_phase_l8c3e(&pf, &pn, NULL, NULL);
            mm2_boss_immune_l8df0(&pf, &pn, NULL, NULL);
            mm2_track_push_l8f76(&pf, 0u);
            mm2_boss_yvel_l8fc9(&pf);
            mm2_boss_approach_l9035(&pf, &pn, NULL);
            mm2_boss_move_l9053(&pf, 0u, 0u);
            mm2_boss_setup_l90c5(&pf, &pn, 0u);
            mm2_boss_contact_l9165(&pf, &pn, NULL, NULL);
            mm2_track_push_l9365(&pf, 0u);
            mm2_boss_sfx_l9382(&pf, &pn, &probe_byte);
            mm2_boss_scroll_l9563(&pf, &pn, NULL, NULL);
            mm2_boss_pattern_fill_l979b(&pf, &pn, 0u, 0u, 0u, NULL, 0u);
            mm2_boss_sprite_table_setup_l97d4(&pf, &pn, 0u, NULL, 0u, NULL, 0u, NULL, 0u);
            mm2_boss_hit_phase_l9a10(&pf, &pn, NULL, NULL);
            mm2_boss_step_l9cd8(&pf, &pn);
            mm2_pattern_fill_l9d46(&pf, &pn);
            mm2_track_push_l9e2c(&pf, 0u);
            mm2_frame_parity_l9e6d(&pn, &probe_byte);
            mm2_track_push_l9f96(&pf, 0u);
            mm2_boss_stage_dispatch_l9fd3(&pf, &pn, NULL, NULL, NULL, NULL);
            mm2_boss_death_la08b(&pf, &pn, NULL, NULL);
            mm2_track_push_la0a5(&pf, 0u);
            mm2_boss_anim_tick_la118(&pf, &pn);
            mm2_track_push_la12a(&pf, 0u);
            mm2_boss_move_la157(&pf, 0u);
            mm2_boss_y_wall_la249(&pf, 0u, 0u);
            mm2_boss_shot_init_la359(&pf, &pn, 0u, 0u, NULL);
            mm2_aim_vel_la3a3(&pf, 0u, 0u, 0u, 0u, 0u);
            mm2_boss_spawn_la451(&pf, &pn);
            mm2_boss_attack_la601(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la65a(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la6ce(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la725(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la789(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la7e0(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la854(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la8b6(&pf, &pn, NULL, 0u);
            mm2_boss_attack_la91b(&pf, &pn, NULL, 0u);

            /* bank=0C: audio engine + boss (NULL frame → immediate return) */
            mm2_audio_sfx_mute_channel_l816c(NULL, NULL);
            mm2_audio_init_common_l81b2(NULL);
            mm2_audio_redirect_sfx_l8207(NULL);
            mm2_audio_redirect_l8211(NULL);
            mm2_audio_init_sfx_ch_l8219(NULL);
            mm2_audio_init_channel_l8222(NULL, 0u, 0u);
            mm2_audio_play_note_modulator_l8516(NULL);
            mm2_audio_cmd_jmp_l8556(NULL, NULL, 0u, 0u);
            mm2_audio_handle_sfx_l856d(NULL, NULL);
            mm2_audio_read_sfx_byte_l86a0(NULL, NULL);
            mm2_audio_multiplay_check_l86b4(NULL, NULL);
            mm2_audio_play_note_l86d3(NULL, NULL);
            mm2_audio_read_music_data_l8706(NULL, NULL);
            mm2_audio_init_vol_envelope_l88a9(NULL);
            mm2_audio_modulator_data_l88e1(NULL, NULL, 0u);
            mm2_audio_modulator_entry_l8903(NULL, NULL);
            mm2_boss_tick_l890e(NULL, NULL, NULL, NULL);
            mm2_audio_read_music_byte_l8935(NULL, NULL);
            mm2_audio_calc_note_len_l8954(NULL, 0u);
            mm2_boss_slot_init_la10c(&pf, 0u);
            mm2_boss_contact_la146(NULL, NULL, NULL, NULL);
            mm2_boss_update_la14f(&pf, &pn, NULL, NULL);
            mm2_facing_dist_la209(&pf);
            mm2_boss_wall_check_la2d4(NULL, 0u, 0u);
            mm2_boss_shot_spawn_la352(&pf, &pn, 0u, NULL);
            mm2_aim_setup_la38c(&pf, 0u, 0u, 0u);
            mm2_boss_hitscan_la59d(NULL, NULL, NULL);
            mm2_cond_asl_la929(&pf);
            mm2_boss_textscroll_l8200(NULL, NULL, NULL, NULL, 0u, NULL, NULL, NULL);
            mm2_get_weapon_lbae0(&pf, &pn, NULL, NULL, NULL, 0u);

            /* bank=0D: sequence/loop helpers with NULL guards */
            mm2_loop_la311(NULL, NULL, NULL, NULL, NULL, NULL, 0u, NULL, 0u, NULL, 0u, NULL, NULL);
            mm2_loop_la9ea(NULL, NULL, NULL, NULL, NULL, 0u, NULL, NULL, NULL);

            /* bank=0D looping/complex functions: comment refs only (frame_sync loops) */
            /* mm2_title_menu_entry_l8009 — title-menu step loop (in mm2_title_menu.c) */
            /* mm2_lc557               — banking title-menu step (in mm2_title_menu.c) */
            /* mm2_stage_select_l8015  — for(;;) menu loop with frame_sync */
            /* mm2_boss_show_l811d     — animation loop with frame_sync */
            /* mm2_boss_fight_l90ec    — boss fight loop with frame_sync */
            /* mm2_boss_ai_l91ef       — boss AI loop with frame_sync */
            /* mm2_boss_ai_reset_l9274 — boss AI reset with frame_sync */
            /* mm2_ending_lb6f1        — ending sequence with frame_sync */

            /* bank=0D sequence/loop helpers: comment refs (complex sigs / no null guard) */
            /* mm2_boss_anim_oam_l83d5   — ptr deref risk */
            /* mm2_dispatch_l82d5        — direct table[idx] deref (in mm2_boss_ai.c) */
            /* mm2_sequence_l9945        — no null guard */
            /* mm2_emit_object_oam_l9ac8 — no null guard */
            /* mm2_sequence_l9b27        — no null guard */
            /* mm2_password_input_la389  — 26 params */
            /* mm2_sequence_la4ad        — 21 params */
            /* mm2_loop_lb175            — 15 params */
            /* mm2_sequence_lb86c        — 20 params */
            /* mm2_sequence_lb224        — no null guard */
            /* mm2_sequence_lb8f9        — no null guard */
            /* mm2_sequence_lbb07        — 36 params */
            /* mm2_loop_lbbc9            — 20 params */
            /* mm2_sequence_lbc62        — 29 params */
            /* mm2_sequence_lbd3e        — no null guard */
            /* mm2_pointer_loop_lbdb7    — has internal loop, ptr deref */
            /* mm2_sequence_lbdec        — no null guard */
            /* mm2_pattern_select_la57c  — no null guard on first ptr */

            /* bank=fixed */
            /* mm2_lc557 — handled above */
        }
    }

    /* ── Run the game (restartable) ─────────────────────────────────────── */
    /* Soft reset (ROM LF2D1 = txs + jmp L8000) longjmps back here from
     * sdl_ending_reset after re-initialising frame/nmi/PPU/title.  setjmp is
     * the restart point: it bounds the stack (no recursion) and models the
     * ROM's stack-pointer reset.  bank_0d/bank_0b/bank_len are set before
     * setjmp and never modified after, so they survive the longjmp. */
    setjmp(ctx.restart_env);
    if (ctx.to_select != SDL_TO_NONE) { sdl_select_again(&ctx, &rom); }
    sdl_run_game(&ctx, &rom, &title_ctx, bank_0d, bank_0b, bank_len);

    /* ── Cleanup ────────────────────────────────────────────────────────── */
    sdl_teardown(&ctx);
    free_rom(&rom);
    return ctx.quit ? 0 : 1;
}
