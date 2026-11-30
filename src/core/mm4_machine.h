/* mm4_machine.h -- the machine the lifted Mega Man 4 runs on
 * (docs/MM456_PORT_PLAN.md, P2).
 *
 * MM4's code is transcribed to C over an image of MM4's own RAM, at MM4's
 * addresses, as MM3's is (mm3_machine.h).  This is what that code sees of
 * the NES: the MMC3 (mm3_mmc3.h, 64 PRG banks), 8 KB of CHR-RAM written
 * through $2007, the PPU's registers logged with the line and dot they land
 * on for mm3_video.h, and MM4's fixed bank ($3E/$3F): reset ($FE00), the
 * NMI ($C000) with the audio it runs on its way out ($C127 -> $FF5C), the
 * IRQ raster splits ($C149, JMP ($009C)), the thread scheduler ($FEA5), the
 * joypad ($C37D), PPU init ($C3D5), bank switching ($FF37).
 *
 * Threads.  Unlike MM3, MM4 runs two: thread 0 is the game; thread 1
 * ($C4D6, started by the main thread at $C527) steps the random number
 * ($E4-$E7) and the palette animations (bank $20 $B800) once a frame.
 * Both only ever yield for one frame ($FF1C), so the scheduler's round is
 * fixed: after the NMI thread 0 runs to its yield, then thread 1 to its.
 * mm4_thread_wait (thread 0's yield) runs thread 1's frame, finishes the
 * frame, takes the NMI and resumes thread 0 (the joypad read first).
 *
 * Timing, as MM3's: the NMI's and the IRQ handlers' writes are counted in
 * cycles; the game thread's are stamped at the end of vblank.
 */
#ifndef MM4_MACHINE_H
#define MM4_MACHINE_H

#include <stdint.h>

#include "core/ga_flow.h"
#include "core/mm3_audio.h"
#include "core/mm3_mmc3.h"
#include "core/mm3_video.h"
#include "core/mm4_cpu_state.h"

#define MM4_MAX_VIDEO_WRITES 1024u

struct Mm4Machine;

typedef struct {
    void *user;
    /* A frame is finished (mm4_machine_render draws it).  Returns the pads
     * for the next frame: pad 1 low byte, pad 2 high byte (A $01 ...
     * Right $80). */
    uint16_t (*frame)(void *user, struct Mm4Machine *m);
} Mm4Io;

/* A frame the ROM's timing decides and the port cannot count (mm4_lag). */
typedef struct {
    uint32_t frame;
    uint8_t  place;              /* MM4_LAG_* */
    uint8_t  slot;
    uint16_t pc;                 /* MM4_LAG_T1: where thread 1 was, and its A, X, Y, P */
    uint8_t  a, xr, yr, p;
} Mm4Lag;

enum {
    MM4_LAG_LOGIC,               /* the NMI comes while thread 0 is at work: taken as the draw begins */
    MM4_LAG_DRAW,                /* ... in the sprite draw, before slot's test */
    MM4_LAG_DRAWN,               /* ... after it */
    MM4_LAG_WAIT,
    MM4_LAG_AUDIO_Y,             /* not a lag: the Y the NMI's audio gets (slot) for a sound command */
    MM4_LAG_IRQ_STALE,
    MM4_LAG_CHR,                 /* in the CHR upload ($DA05), slot = its pages left ($04); $FF: past it, rendering still off ($C373) */
    MM4_LAG_T1,                  /* the NMI finds thread 1 part way through its pass (mm4_cpu.h) */
    MM4_LAG_OAM                  /* in the sprite draw ($DB3A): at slot $96 = slot, sprite $97 = pc */
};

typedef struct Mm4Machine {
    uint8_t      ram[0x800];          /* MM4's RAM */
    Mm3Rom       rom;                 /* rom.chr points at chr[] */
    Mm3VideoRegs regs;
    Mm3VideoRegs frame_regs;
    Mm3VideoWrite writes[MM4_MAX_VIDEO_WRITES];
    unsigned     nwrites;
    uint8_t      ciram[0x800];
    uint8_t      palette[32];
    uint8_t      oam[256];
    Mm3Spill     spill;               /* host-only: the "no flicker" option's sprites past a full OAM
                                       * (mm3_video.h); never game state */
    uint8_t      chr[0x2000];         /* CHR-RAM */
    int16_t      line;
    uint16_t     dot;
    uint16_t     pads;
    uint32_t     frame;               /* NMIs so far */
    unsigned     faults;              /* paths the lift does not model yet */
    uint32_t     fault_pc[8];         /* the first few, by ROM address (bank << 16 | addr) */
    uint8_t      thread_y;            /* Y as thread 0 waits: what the NMI's audio gets */
    int          no_spawn;           /* test knobs (tools/mm4_knobs.lua): the spawner off, */
    int          spawn_only;         /* ... only the spawn list's entry n (-1: all), */
    int          spawn_also[4];      /* ... and these (0: none; MM4_SPAWN_ONLY=a,b,...), */
    int          warp;               /* ... the first stage start from its last checkpoint, */
    int          full_hp;            /* ... his energy refilled every frame, */
    int          full_en;            /* ... the weapons' energy too ($B1-$BE, bit 7 kept), */
    int          ac;                 /* ... $AC = n at the first stage start (the refights won; -1 off), */
    int          checkpoint;         /* ... the first stage start from checkpoint n ($1F = n; 0 off), */
    int          castle;             /* ... the castle screen ($80FE) to castle stage n (1-8: $22 = 7 + n;
                                        9: the ending; 11-18: the after-stage ($398C7C) as castle stage n - 10's) */
    int          ending;             /* ... (9) pending: on at the stage loop's timer out ($C7F6), $30 = $13 */
    int          boss_room;          /* ... (the Boss Gauntlet) each Robot Master's stage start ($22 0-7) in
                                        his room: $C592 and $C68B's pokes (mm4_game.c; MM4_BOSS_ROOM=1) */
    int          boss_room_hp;       /* ... and his energy ($B0 = $80 | n, 1-28) there; 0: the ROM's full
                                        (MM4_BOSS_ROOM_HP=n) */
    const Mm4Lag *lags;
    unsigned     nlags;
    Mm3Audio     audio;
    Mm4Io        io;
    uint8_t      rx;                  /* X as an object routine returns (bank $3A's dispatch: its $8097 uses it) */
    Mm4CpuState  t1;                  /* thread 1 cut by an NMI (MM4_LAG_T1), and */
    int          t1_cut;              /* ... 1: its pass to finish after the NMI */
    int          mega;                /* 1: the Mega Game's -- a stage or the castle's run, then back (mm4_mega.h) */
    int          mega_result;         /* MM4_MEGA_*: why the run came back */
    int          mega_picture;        /* 1: the select drawn and left (mm4_mega_select_picture) */
    int          kill_boss;           /* a test's: 240 frames standing into a stage, the stage won */
    int          log_drop;            /* the platform's (no ROM lags): a full video-write log drops, no fault */
    int          kill_count;          /* ... its count */
    GaFlow       ga;                  /* the Boss Gauntlet's win flow (ga_flow.h; mm4_game.c's mm4_ga_*):
                                         off (0) by default, every hook skipped */
    int          ga_kill;             /* a test's, with ga.on: n frames after his bar is full, his own
                                         death ($8382's pokes; MM4_GA_KILL=n); kill_boss with ga.on: 60 */
    int          ga_kill_count;       /* ... its count (from the bar full; -1 done) */
    int          ga_wait;             /* ... frames at $B051 since his death (the drops at 90, or the room clear) */
    uint8_t      ga_slot[2];          /* the drops' slots, and */
    uint8_t      ga_exit_slot;        /* ... the exit's (the teleporter, type $B3) */
    uint8_t      ga_chr;              /* ... 1: the items' tile $8B queued back (ga_draw) */
    /* WIDE SPAWN (docs/WIDESCREEN_PLAN.md §5): the host's request, the wing
     * width (72) or 0, written any time; the engine latches it into
     * wide_spawn at each stage start (stage_start, mm4_game.c: the slots
     * just cleared, a death's restart too).  0 is the ROM exactly. */
    uint8_t      wide_spawn_req;
    uint8_t      wide_spawn;
    int16_t      wide_sx;             /* ... the slot being drawn's 16-bit screen X (render_slot) */
} Mm4Machine;

/* WIDE SPAWN: how far past the 256 window's left / right edge the live
 * view reaches this frame -- wide_spawn, cut at the horizontal room's ends
 * ($F9 - $2E .. + $2D) and 0 in a vertical or one-screen room (the wings
 * black there, as mm4_wide.c draws them). */
static inline void mm4_wide_edges(const Mm4Machine *m, long *wl, long *wr)
{
    const uint8_t *r = m->ram;
    long cam, first, end;
    *wl = *wr = 0L;
    if (m->wide_spawn == 0u) { return; }
    if ((r[0x2B] & 0xC0u) || ((r[0x2B] & 0x10u) && r[0x2D] == 0u)) { return; }
    cam   = (long)r[0xF9] * 256L + r[0xFC];
    first = (long)(uint8_t)(r[0xF9] - r[0x2E]) * 256L;
    end   = first + ((long)r[0x2D] + 1L) * 256L;
    *wl = cam - first;
    *wr = end - (cam + 256L);
    if (*wl > (long)m->wide_spawn) { *wl = m->wide_spawn; }
    if (*wr > (long)m->wide_spawn) { *wr = m->wide_spawn; }
    if (*wl < 0L) { *wl = 0L; }
    if (*wr < 0L) { *wr = 0L; }
}

/* WIDE SPAWN: an 8-bit |dx| the ROM takes from a 16-bit difference (lo,
 * hi as its SBCs leave them), capped at $FF when the true distance is
 * more -- what a wing object 256+ px off would alias to. */
static inline uint8_t mm4_wide_cap(const Mm4Machine *m, unsigned lo, unsigned hi, uint8_t a)
{
    if (m->wide_spawn != 0u) {
        int d = (int)(int16_t)(uint16_t)(((hi & 0xFFu) << 8) | (lo & 0xFFu));
        if (d > 255 || d < -255) { return 0xFFu; }
    }
    return a;
}

/* Why a Mega Game run (m->mega) came back. */
enum { MM4_MEGA_NONE, MM4_MEGA_WON, MM4_MEGA_QUIT, MM4_MEGA_ENDING };

/* Power-on and MM4's RESET ($FE00) up to the scheduler's first round: the
 * main thread ($C50C) is thread 0, started at once.  `rom` must stay
 * valid (mm3_rom_bind_game(.., 4, ..)). */
void mm4_machine_reset(Mm4Machine *m, const Mm3Rom *rom, const Mm4Io *io);

uint8_t mm4_rd(Mm4Machine *m, uint16_t addr);
void    mm4_wr(Mm4Machine *m, uint16_t addr, uint8_t v);

/* A path the lift does not model: counted, with where (bank << 16 | addr). */
void mm4_fault(Mm4Machine *m, uint32_t where);

void mm4_machine_render(const Mm4Machine *m, uint8_t *out_rgba);

/* ---- the fixed bank (MM4's addresses) ------------------------------------ */
void mm4_thread_wait(Mm4Machine *m);                  /* $FF1C: one frame */
void mm4_thread_timer(Mm4Machine *m, uint8_t x);      /* $FF15: X frames (0 = 256) */
void mm4_thread1_create(Mm4Machine *m);               /* $C51D-$C527: thread 1 at $C4D6 */
void mm4_lag(Mm4Machine *m, uint8_t place, uint8_t slot);
/* An NMI in the sprite draw (MM4_LAG_OAM) taken where $96/$97 match. */
void mm4_lag_oam(Mm4Machine *m);
/* ... in an HP bar's loop ($DF00): at its sprite k, step `step` (mm4_objects.c) */
void mm4_lag_bar(Mm4Machine *m, uint8_t k, uint8_t step);
void mm4_bankswitch(Mm4Machine *m);                   /* $FF37: $F5/$F6 to R6/R7 */
void mm4_prg(Mm4Machine *m, uint8_t lo, uint8_t hi);  /* $F5 = lo, $F6 = hi (unless 0), then $FF37 */
void mm4_fade_out(Mm4Machine *m);                     /* $C457 */
void mm4_fade_in(Mm4Machine *m);                      /* $C451 */
void mm4_render_off(Mm4Machine *m);                   /* $C369 */
void mm4_render_on(Mm4Machine *m);                    /* $C373 */
void mm4_nmi_off(Mm4Machine *m);                      /* $C355 */
void mm4_nmi_on(Mm4Machine *m);                       /* $C35F */
void mm4_init_ppu(Mm4Machine *m, uint8_t a, uint8_t x, uint8_t y);   /* $C3D5 */
void mm4_clear_oam(Mm4Machine *m);                    /* $C421 (from $97) */
void mm4_clear_slots(Mm4Machine *m);                  /* $C438 */
void mm4_screen_update_now(Mm4Machine *m);            /* $C330 */
/* $F6BE / $F6BC: a sound or a track into the ring ($DC, index $DA). */
void mm4_sfx(Mm4Machine *m, uint8_t id);
void mm4_music(Mm4Machine *m, uint8_t id);
void mm4_sfx_x(Mm4Machine *m, uint8_t id, uint8_t x);     /* ... $00 = the caller's X */
void mm4_music_x(Mm4Machine *m, uint8_t id, uint8_t x);

#endif /* MM4_MACHINE_H */
