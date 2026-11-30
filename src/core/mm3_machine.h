/* mm3_machine.h -- the machine the lifted Mega Man 3 runs on
 * (docs/MM3_PORT_PLAN.md, N2).
 *
 * MM3's code is transcribed to C over an image of MM3's own RAM, at MM3's
 * addresses, as mm1_front.c does for MM1.  This module is what that code
 * sees of the NES:
 *
 *   - reads of $8000-$FFFF go through the MMC3 model (mm3_mmc3.h), so a
 *     table read sees whichever bank MM3 has switched in;
 *   - writes to the PPU ($2000-$2007), OAM DMA and the mapper update the
 *     PPU's registers, its nametable RAM and palette, and are logged with
 *     the scanline they land on, for mm3_video.h to draw the frame;
 *   - MM3's home bank: reset, the NMI (with the audio it runs on its way
 *     out, mm3_audio.h), the IRQ raster-split handlers, the thread
 *     scheduler, the joypad, PPU init and bank switching
 *     (third_party/mm3_lsmmega/home/).
 *
 * Threads.  MM3 runs its game on a cooperative thread scheduler with four
 * slots, but only ever starts thread 0 (tools/mm3_dis.py: one
 * _thread_jumpset call, at reset).  So a yield (`_thread_wait`) is the
 * frame boundary: mm3_thread_wait finishes the frame (the IRQ splits, the
 * picture handed to the host), runs the NMI, and resumes thread 0 -- the
 * scheduler reading the joypad -- as the NES does.
 *
 * Timing.  Writes the NMI makes are stamped in vblank; the IRQ handlers'
 * at the line the MMC3 counter fires on, plus the handler's own cycles.
 * Writes from the game's thread are stamped at the end of vblank: the
 * frames they land inside of on the NES (rendering switched on or off
 * mid-picture) are the ones the pixel compare reports.
 */
#ifndef MM3_MACHINE_H
#define MM3_MACHINE_H

#include <stdint.h>

#include "core/ga_flow.h"
#include "core/mm3_audio.h"
#include "core/mm3_mmc3.h"
#include "core/mm3_video.h"

#define MM3_MAX_VIDEO_WRITES 1024u

struct Mm3Machine;

typedef struct {
    void *user;
    /* A frame is finished: its picture is m->frame_regs + m->writes over
     * m->ciram/palette/oam (mm3_machine_render).  Returns the pads for the
     * next frame (NES bit order, A $01 ... Right $80): pad 1 low byte, pad 2
     * high byte. */
    uint16_t (*frame)(void *user, struct Mm3Machine *m);
} Mm3Io;

/* Why a Mega Game run (m->mega) came back. */
enum {
    MM3_MEGA_NONE,
    MM3_MEGA_WON,                /* a stage won ($61 has its bit) */
    MM3_MEGA_QUIT,               /* the game over's STAGE SELECT */
    MM3_MEGA_ENDING              /* Wily's stages cleared: the ending and the credits seen */
};

/* A lag frame (mm3_lag): the frame (m->frame) whose NMI comes while thread
 * 0 is still at work, and where it comes. */
typedef struct {
    uint32_t frame;
    uint8_t  place;              /* MM3_LAG_* */
    uint8_t  slot;               /* the draw's slot ($FE before all, $FF after) */
} Mm3Lag;

enum {
    MM3_LAG_LOGIC,               /* in the logic: taken as the draw begins */
    MM3_LAG_DRAW,                /* in the draw, before slot's flicker test */
    MM3_LAG_DRAWN,               /* ... after it */
    MM3_LAG_WAIT,                /* $EE cleared, not yet waiting: a full NMI */
    MM3_LAG_AUDIO_Y,             /* not a lag: the Y the NMI's audio gets (slot) -- the scheduler's
                                  * idle loop's, which the C cannot time, for a sound command */
    MM3_LAG_IRQ_STALE            /* not a lag: the frame's IRQs came before the thread set their
                                  * values ($69-$6B, $7B): they read the NMI's (irq_seen) */
};

typedef struct Mm3Machine {
    uint8_t      ram[0x800];          /* MM3's RAM */
    Mm3Rom       rom;
    Mm3VideoRegs regs;                /* the PPU's registers and the mapper, now */
    Mm3VideoRegs frame_regs;          /* ... as the frame began (at the NMI) */
    Mm3VideoWrite writes[MM3_MAX_VIDEO_WRITES];
    unsigned     nwrites;
    uint8_t      ciram[0x800];        /* nametable RAM */
    uint8_t      palette[32];
    uint8_t      oam[256];
    Mm3Spill     spill;               /* host-only: the "no flicker" option's sprites past a full OAM
                                       * (mm3_video.h); never game state */
    int16_t      line;                /* where a write lands (mm3_video.h) */
    uint16_t     dot;
    uint16_t     pads;                /* read by the next _joy */
    uint32_t     frame;               /* NMIs so far */
    unsigned     faults;              /* paths the lift does not model yet (logged) */
    int          no_spawn;            /* leave the spawner out (N3: no enemies, mm3_game.h) */
    int          spawn_only;          /* >= 0: only that spawn-list entry (a boss's fight) */
    int          vscroll;             /* 1 while the screen scrolls to the room above or below (for the tools) */
    int          full_en;             /* 1: a test's -- the weapons' and Rush's energy refilled each frame ($CD34) */
    int          full_hp;             /* 1: a test's -- his energy refilled each frame ($CD34), never while dying */
    int          spawn_from;          /* >= 0: only the entries from that one on (a boss of several) */
    uint8_t      thread_y;            /* Y as the game thread waits (the NMI's audio gets it: $C3) -- known after LEF8C */
    int          enter_ready;
    int          scene_first;
    int          mega;                /* 1: the Mega Game's -- a stage, a phase or Wily's run, then back (mm3_mega_*) */
    int          mega_result;         /* MM3_MEGA_*: why the run came back */
    int          mega_picture;        /* 1: the select drawn and left (mm3_mega_select_picture) */
    uint8_t      mega_doc;
    int          kill_boss;           /* a test's: 240 frames into a stage (not Wily's), the boss-beaten state $0C */
    int          kill_count;            /* the Doc Robots already beaten ($61 bits, the Doc phase's) */
    uint8_t      irq_seen[4];         /* $69 $6A $6B $7B as the NMI left them (MM3_LAG_IRQ_STALE) */         /* 1: the game starts with the scene at $CBCE (a password past Break Man) */         /* the select set the stage up itself (L9ABC): on at READY, $C9B3 */
    int          wily;                /* >= 0: a test's -- past Break Man, the map to Wily stage n ($CB54) */
    int          warp;                /* 1: a test's -- the first state 0 dies, to the last checkpoint ($CD8B) */
    int          boss_room;           /* 1: the gauntlet's -- a Robot Master's stage ($22 0-7) starts in his
                                       * room ($C909's draw, mm3_game.c; MM3_BOSS_ROOM=1) */
    uint8_t      start_hp;            /* 1-28: with boss_room, his energy as READY starts ($C9B7); 0: full */
    uint8_t      boss_room_ready;     /* (the knob's: the room set up, READY's pokes next) */
    GaFlow       ga;                  /* the gauntlet's win flow (core/ga_flow.h; mm3_game.c): off by
                                       * default -- with ga.on, in a boss room, the victory ($30 $0C) is
                                       * cut after the explosion: the drops and the exit (a teleporter)
                                       * appear and the run comes back WON as it is taken (MM3_GA_FLOW=1,
                                       * tools/mm3_bossroom.lua) */
    uint16_t     ga_kill;             /* with ga.on and kill_boss: the boss's hit tests ($8109) before the kill (0: 120) */
    uint16_t     ga_kill_count;       /* (the kill's count) */
    uint8_t      ga_slot[2];          /* (the drops' slots) */
    const Mm3Lag *lags;               /* lag frames, ascending (mm3_lag) */
    unsigned     nlags;
    Mm3Audio     audio;
    Mm3Io        io;
    /* WIDE SPAWN (docs/WIDESCREEN_PLAN.md §5): the host writes wide_spawn_req (0, or the wing width
     * 72) at any time; the stage's start and a checkpoint's (mm3_game.c, the slots just cleared)
     * latch it into wide_spawn, which the engine tests.  0 is the ROM.  With it on, the spawner's
     * edges and the cull (draw_slot) move wide_spawn px out (clamped to the room), objects in the
     * wings count as on screen ($0580 bit 7: they hit and are hit), their sprites go to OAM at the
     * 16-bit X (only the pieces in the 256 window), and the X distances the helpers return are the
     * true 16-bit ones capped at $FF.  wide_sx: draw_slot's 16-bit screen X for its emit (scratch). */
    uint8_t      wide_spawn_req;
    uint8_t      wide_spawn;
    int16_t      wide_sx;
    const char  *fault_file;          /* where the first fault was counted (MM3_FAULT): the lift's */
    int          fault_line;          /* source file and line, and what it met (an object id, a */
    unsigned     fault_what;          /* table index ...; 0 when nothing more is known) */
} Mm3Machine;

/* A fault: a path the lift does not model.  The first one's place is kept
 * (m->fault_file/line/what) so the host and the tools can say where. */
#define MM3_FAULT_WHAT(m, what) \
    ((m)->faults++ == 0u ? ((m)->fault_file = __FILE__, (m)->fault_line = __LINE__, \
                            (m)->fault_what = (unsigned)(what)) : 0u)
#define MM3_FAULT(m) MM3_FAULT_WHAT(m, 0u)

/* Power-on and MM3's RESET ($FE00): RAM cleared, the sound ring emptied,
 * banks and CHR set, both nametables cleared, thread 0 set to start at the
 * main thread.  `rom` must stay valid. */
void mm3_machine_reset(Mm3Machine *m, const Mm3Rom *rom, const Mm3Io *io);

/* CPU reads and writes as MM3's code makes them. */
uint8_t mm3_rd(Mm3Machine *m, uint16_t addr);
void    mm3_wr(Mm3Machine *m, uint16_t addr, uint8_t v);

/* The frame's picture into out_rgba (256 x 240 RGBA). */
void mm3_machine_render(const Mm3Machine *m, uint8_t *out_rgba);

/* WIDE SPAWN: the window [*lo, *hi) of screen X (the camera's 16-bit X 0) objects live in: the
 * stock [0, 256) with m->wide_spawn 0, else wide_spawn px further out on each side but not past
 * the current horizontal room's ends ($2A bit 5; vertical rooms: the stock window). */
void mm3_wide_window(const Mm3Machine *m, long *lo, long *hi);
/* An 8-bit |distance| as the routines read it: with wide spawn the true 16-bit one capped at
 * $FF; else `stock` (the low byte, as the ROM). */
uint8_t mm3_wide_dist(const Mm3Machine *m, uint8_t stock, long d16);

/* ---- home bank routines (MM3's names) ------------------------------------ */
void mm3_thread_wait(Mm3Machine *m);                  /* _thread_wait: one frame */
void mm3_thread_timer(Mm3Machine *m, uint8_t x);      /* _thread_timer: X frames */
/* A lag frame: the NES's next NMI comes while thread 0 is still at work.
 * The C has no cycle count, so where the ROM overruns is given (m->lags,
 * from a capture: tools/mm3_statecmp.py --lags).  The sprite draw and
 * LFF57 call this at each place an NMI may be listed for; on a listed
 * frame and place the NMI is taken there -- thread 0 not waiting, so the
 * scheduler leaves it running and the pads go unread. */
void mm3_lag(Mm3Machine *m, uint8_t place, uint8_t slot);
void mm3_bankswitch(Mm3Machine *m);                   /* _bankswitch ($F4/$F5 to R6/R7) */
void mm3_chr_bankswitch(Mm3Machine *m);               /* _chr_bankswitch ($E8-$ED now) */
void mm3_chr_bankswitch_update(Mm3Machine *m);        /* _chr_bankswitch_update (next NMI) */
void mm3_fade_out(Mm3Machine *m);                     /* LC752: 4 steps of 4 frames */
void mm3_fade_in(Mm3Machine *m);                      /* LC74C */
void mm3_disable_render(Mm3Machine *m);
void mm3_enable_render(Mm3Machine *m);
void mm3_disable_nmi(Mm3Machine *m);
void mm3_enable_nmi(Mm3Machine *m);
void mm3_init_ppu(Mm3Machine *m, uint8_t a, uint8_t x, uint8_t y);   /* _init_ppu */
void mm3_screen_update_init(Mm3Machine *m);           /* _screen_update_init: the queue now */
/* x: the X register the caller had, which the queue routines keep in $00. */
void mm3_music_queue(Mm3Machine *m, uint8_t id, uint8_t x);
int  mm3_sfx_queue(Mm3Machine *m, uint8_t id, uint8_t x);   /* returns the carry it leaves */

#endif /* MM3_MACHINE_H */
