/* mm5_machine.h -- the machine the lifted Mega Man 5 runs on
 * (docs/MM456_PORT_PLAN.md, Q2).
 *
 * MM5's code is transcribed to C over an image of MM5's own RAM, at MM5's
 * addresses, as MM4's is (mm4_machine.h).  This is what that code sees of
 * the NES: the MMC3 (mm3_mmc3.h, 32 PRG banks, 256 KB of CHR-ROM whose six
 * bank registers the NMI rewrites every frame from $EA-$EF), the PPU's
 * registers logged with the line and dot they land on for mm3_video.h, and
 * MM5's fixed bank ($1E/$1F): reset ($FE00), the NMI ($C000) with the audio
 * it runs on its way out ($C12B -> $C147 -> $FF68), the IRQ raster splits
 * ($C169, JMP ($0097) from the tables at $C280/$C288/$C290 by $9A), the
 * thread scheduler ($FEAB), the joypad ($C2E5), bank switching ($FF43).
 *
 * Threads.  MM5's scheduler has four slots ($80-$8F: flag, timer, saved
 * stack pointer / start address).  Reset starts the main thread ($DDE8) as
 * slot 2; it starts slot 1 ($DB46: the random number $E4-$E7, the palette
 * and CHR animations) and, at the stage, slot 0 (the game) before it ends.
 * Every NMI the scheduler scans from slot 0, so a frame runs slot 1 then
 * the main thread; a yield ($FF22) rescans at once, so a slot started (flag
 * 8) runs right after the yield that follows.  Only slot 0 reads the pads
 * as it resumes ($FEEB); the front end (slot 2) reads them itself.
 * mm5_wait (the main thread's yield) runs the rest of the scheduler's
 * rounds: slot 1, the frame's end, the NMI, until the main thread's timer
 * runs out.
 *
 * Timing, as MM4's: the NMI's and the IRQ handlers' writes are counted in
 * cycles; the game thread's are stamped at the end of vblank.  An NMI that
 * comes while a thread is at work (a lag: the screen draws with rendering
 * off) is taken from the ROM's capture (mm5_lag_count).
 */
#ifndef MM5_MACHINE_H
#define MM5_MACHINE_H

#include <stdint.h>

#include "core/ga_flow.h"
#include "core/mm3_audio.h"
#include "core/mm3_mmc3.h"
#include "core/mm3_video.h"

#define MM5_MAX_VIDEO_WRITES 1024u

struct Mm5Machine;

typedef struct {
    void *user;
    /* A frame is finished (mm5_machine_render draws it).  Returns the pads
     * for the next frame: pad 1 low byte, pad 2 high byte (A $01 ...
     * Right $80). */
    uint16_t (*frame)(void *user, struct Mm5Machine *m);
} Mm5Io;

/* A frame the ROM's timing decides and the port cannot count. */
typedef struct {
    uint32_t frame;
    uint8_t  place;              /* MM5_LAG_* */
    uint16_t arg;
} Mm5Lag;

enum {
    MM5_LAG_COUNT,               /* the NMI comes after `arg` $2007 writes since the last $2001 write */
    MM5_LAG_AUDIO_Y,             /* not a lag: the Y the NMI's audio gets (arg) for a sound command */
    MM5_LAG_AT,                  /* the NMI comes at the port's place `arg` (MM5_AT_*) */
    MM5_LAG_RING,                /* not a lag: the ring's write index ($DA) as $C1E7's IRQ played
                                    the sound (the game queued the rest after it) */
    MM5_LAG_STALE,               /* not a lag: $C1E7's IRQ read $79/$A2/$7A before the game set them */
    MM5_LAG_SPLIT                /* not a lag (Q6): a $78 (arg bit 0: $C1CA/$C24D) or $79 (bit 1: $C269) split read early */
};

enum {
    MM5_AT_MUSIC = 1,            /* the stage's start, after its music is queued ($D3F8-$D455) */
    MM5_AT_SLOT1 = 2,            /* slot 1 resuming ($FEE3): the game's frame over, the animations' not begun */
    MM5_AT_WAIT = 3,             /* in a yield ($FF22-$FF33) before its flag is 1: a full NMI, the frame lost */
    MM5_AT_SKIP1 = 4,            /* the scheduler's scan ($FEAB-$FEC6) with slot 1 ready: the NMI's $90 = $FF
                                    starts it again from slot 0 (slot 1 runs after the game's next frame) */
    MM5_AT_SLOT1_END = 5,        /* slot 1's pass done, in its yield ($FF22-$FF33): it loses the next frame */
    MM5_AT_SLOT1_PAL = 6,        /* slot 1 in its palette animations ($DB82-$DB95: $18 = 0 meanwhile) */
    MM5_AT_SLOT1_CHR = 7,        /* slot 1 in its CHR animation, its bank not yet stored ($DB97-$DBCD) */
    MM5_AT_SLOT1_TEST = 8,       /* slot 1's animations: their test of $19/$1A/$1B made ($DB6E-$DB72) */
    MM5_AT_SLOT1_READ = 9,       /* ... $18 read, not yet cleared ($DB7A-$DB80) */
    MM5_AT_SLOT1_CUR = 10        /* slot 1 committed ($FECC: $91 = 1 stored), its flag not yet 2 */
};

/* Why a Mega Game run (m->mega, mm5_mega.h) came back. */
enum {
    MM5_MEGA_NONE,
    MM5_MEGA_WON,                /* a Robot Master's stage won ($6E has his bit, his weapon full) */
    MM5_MEGA_QUIT,               /* the game over's STAGE SELECT */
    MM5_MEGA_ENDING              /* the castles cleared: the ending, the credits, THE END and Start */
};

typedef struct Mm5Machine {
    uint8_t      ram[0x800];          /* MM5's RAM */
    Mm3Rom       rom;
    Mm3VideoRegs regs;
    Mm3VideoRegs frame_regs;
    Mm3VideoWrite writes[MM5_MAX_VIDEO_WRITES];
    unsigned     nwrites;
    uint8_t      ciram[0x800];
    uint8_t      palette[32];
    uint8_t      oam[256];
    Mm3Spill     spill;               /* host-only: the "no flicker" option's sprites past a full OAM
                                       * (mm3_video.h); never game state */
    int16_t      line;
    uint16_t     dot;
    uint16_t     pads;
    uint16_t     n2007;               /* $2007 writes since the last $2001 write (the lag places) */
    uint32_t     frame;               /* NMIs so far */
    unsigned     faults;              /* paths the lift does not model yet */
    uint32_t     fault_pc[8];         /* the first few, by ROM address (bank << 16 | addr) */
    const Mm5Lag *lags;
    unsigned     nlags;
    unsigned     lag_i;               /* the lags before this one are past */
    Mm3Audio     audio;
    Mm5Io        io;
    int          no_spawn;            /* the spawner off (mm5_run --no-spawn 1; the capture's MM5_NO_SPAWN) */
    int          carry;               /* the 6502 carry an object routine starts with (the dispatch's CMP $F6) */
    /* Test knobs (tools/mm5_knobs.lua; mm5_run --spawn-only n --warp 1 --full-hp 1): as the stage
     * starts the first time ($D311), the spawn list's entries taken for good but spawn_only (-1: off),
     * the start from the stage's last checkpoint; his energy full each frame ($DEAC). */
    int          spawn_only;
    int          ac;          /* Q6: $6B + 1 (Wily 3's refights won) at that first start (0: off; MM5_AC, --ac n) */
    int          warp;
    int          full_hp;
    int          ending_knob;         /* MM5_CASTLE=9: state $23 at the first free frame ($DEAC) */
    int          castle;              /* MM5_CASTLE=n (--castle n): the castle map to castle stage n (1-8) */
    int          knobs_done;
    /* The boss gauntlet's (mm5_mega.h, mm5_gauntlet_start; tools/mm5_knobs.lua's MM5_BOSS_ROOM=1,
     * mm5_run --boss-room 1): boss_room, at that first stage start ($D311), a Robot Master's stage
     * (0-7) from his boss room (mm5_boss_rooms: $F9, $29, $68, $69, $0330); start_hp (1-28, 0
     * off): his energy ($B0 = $80 | n) once at the game thread's first free frame ($DEAC). */
    int          boss_room;
    int          start_hp;
    GaFlow       ga;                  /* the gauntlet's win flow (core/ga_flow.h; mm5_game.c): off by
                                       * default -- with ga.on, in a boss room ($26 0-7), his defeat's wait
                                       * ($0AA1C5) ends at once his pieces are gone: the drops (items, type
                                       * $57) and the exit (Wily 3's teleporter, type $AF, in his slot) --
                                       * no victory ($30 $18), no weapon, no out; the run comes back WON as
                                       * the teleporter's beam ends (MM5_GA_FLOW=1, tools/mm5_knobs.lua) */
    uint16_t     ga_kill;             /* with ga.on and kill_boss: his passes at the shots' test ($1C805B)
                                       * before the kill (0: 120) */
    uint16_t     ga_kill_count;       /* (the kill's count) */
    uint8_t      ga_slot[2];          /* (the drops' slots) */
    uint8_t      ga_exit_slot;        /* (the exit's slot: his) */
    uint8_t      irq_prev[3];         /* $79, $A2, $7A as the last frame's logic left them (stale IRQs) */
    uint8_t      irq_prev78;          /* $78 likewise (Q6: the splits' MM5_LAG_SPLIT) */
    /* The Mega Game (mm5_mega.h): a stage or the castles, then back.  mega: 1 on; 2 + n: the
     * select picks cell n at once (then 1).  mega_result: MM5_MEGA_*.  mega_picture: the select
     * drawn and left.  kill_boss: a test's, 240 frames on the ground into a stage it is won. */
    int          mega;
    int          mega_result;
    int          mega_picture;
    int          kill_boss;
    int          log_drop;            /* the platform's (no ROM lags): a full video-write log drops, no fault */
    /* WIDE SPAWN (docs/WIDESCREEN_PLAN.md §5): the host writes wide_spawn_req (0, or the wing width
     * 72) at any time; the stage's start ($D311, stage_start: no enemies live) latches it into
     * wide_spawn, which the engine tests.  0 is the ROM.  With it on, the spawner's edges and the
     * cull (draw_slot) move wide_spawn px out (clamped to the room), objects in the wings count as
     * on screen ($0528 bit 7: they hit and are hit), their sprites are drawn at the 16-bit X (only
     * the pieces in the 256 window), and the 8-bit X distances the enemies' helpers return are
     * capped at $FF.  wide_sx: draw_slot's 16-bit screen X for draw_frame (scratch). */
    uint8_t      wide_spawn_req;
    uint8_t      wide_spawn;
    int16_t      wide_sx;
} Mm5Machine;

/* Power-on and MM5's RESET ($FE00) up to the scheduler's first round: the
 * main thread ($DDE8) is slot 2, started at once.  `rom` must stay valid
 * (mm3_rom_bind_game(.., 5, ..)). */
/* The boss-room knob's table (mm5_game.c): per stage 0-7 the room's
 * screen, room ($A950's index), the last checkpoint's look, Mega Man's X. */
extern const uint8_t mm5_boss_rooms[8][4];

void mm5_machine_reset(Mm5Machine *m, const Mm3Rom *rom, const Mm5Io *io);

uint8_t mm5_rd(Mm5Machine *m, uint16_t addr);
void    mm5_wr(Mm5Machine *m, uint16_t addr, uint8_t v);

/* A path the lift does not model: counted, with where (bank << 16 | addr). */
void mm5_fault(Mm5Machine *m, uint32_t where);

void mm5_machine_render(const Mm5Machine *m, uint8_t *out_rgba);

/* WIDE SPAWN: the window [*lo, *hi) of screen X (the camera's 16-bit X 0) objects live in: the
 * stock [0, 256) with m->wide_spawn 0, else wide_spawn px further out on each side but not past
 * the current horizontal room's ends (vertical rooms and the offset ones, $46: the stock window). */
void mm5_wide_window(const Mm5Machine *m, long *lo, long *hi);
/* An 8-bit |distance| as the routines read it: with wide spawn the true 16-bit one capped at
 * $FF; else `stock` (the low byte, as the ROM). */
uint8_t mm5_wide_dist(const Mm5Machine *m, uint8_t stock, long d16);

/* ---- the fixed bank (MM5's addresses) ------------------------------------ */
/* $FF24 (async_next_frame.a) for the main thread: A = n frames (0 = 256);
 * $FF22 is n = 1.  X/Y are the caller's (pushed and pulled). */
void mm5_wait(Mm5Machine *m, uint8_t n);
void mm5_wait_frames(Mm5Machine *m, uint8_t x);          /* $FF1B: X single frames (0 = 256) */
/* A place the ROM's NMI may come during a long upload ($2007 counted). */
void mm5_lag_count(Mm5Machine *m);
/* A place the ROM's NMI may come that the count cannot tell (MM5_AT_*). */
int mm5_lag_at(Mm5Machine *m, uint8_t place);           /* 1: taken */
void mm5_bankswitch(Mm5Machine *m);                      /* $FF43: $F5/$F6 to R6/R7 */
void mm5_banks_a(Mm5Machine *m, uint8_t a);              /* $FF3D: $F5 = a, $F6 = a + 1 */
void mm5_fade_out(Mm5Machine *m);                        /* $C3F1 (X = $10, Y = $FF after) */
void mm5_fade_in(Mm5Machine *m);                         /* $C3EB (X = $F0, Y = $FF after) */
void mm5_render_off(Mm5Machine *m);                      /* $C2D1 */
void mm5_render_on(Mm5Machine *m);                       /* $C2DB */
void mm5_fill_nt(Mm5Machine *m, uint8_t a, uint8_t x, uint8_t y);   /* $C343 */
void mm5_clear_oam(Mm5Machine *m, uint8_t x);            /* $C391 ($C38F: from 0) */
void mm5_clear_slots(Mm5Machine *m);                     /* $C39D */
void mm5_reset_vars(Mm5Machine *m);                      /* $C3B8 */
void mm5_update_now(Mm5Machine *m);                      /* $C298: the $0780 queue now */
void mm5_screen_update(Mm5Machine *m, uint8_t x);        /* $C29C: the queue from X, $19 as it is */
uint8_t mm5_joy(Mm5Machine *m);                          /* $C2E5; returns its Y (pad 1 held) */
void mm5_mirroring(Mm5Machine *m, uint8_t a);            /* $FFB7 */
/* $FEC5D / $FEC5B: a sound or a track into the ring ($DC, index $DA);
 * x is the caller's X ($00 keeps it). */
void mm5_sfx(Mm5Machine *m, uint8_t id, uint8_t x);
void mm5_music(Mm5Machine *m, uint8_t id, uint8_t x);
/* $DDF4-$DDFE: slot 1 ($DB46) started as the main thread does it. */
void mm5_slot1_create(Mm5Machine *m);

#endif /* MM5_MACHINE_H */
