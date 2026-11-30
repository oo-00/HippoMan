/* mm6_machine.h -- the machine the lifted Mega Man 6 runs on
 * (docs/MM456_PORT_PLAN.md, R2).
 *
 * MM6's code is transcribed to C over an image of MM6's own RAM, at MM6's
 * addresses, as MM4's is (mm4_machine.h): the MMC3 (mm3_mmc3.h, 64 PRG
 * banks), 8 KB of CHR-RAM written through $2007, the PPU's registers logged
 * for mm3_video.h, and MM6's fixed bank ($3E/$3F), which shares little with
 * MM4's: reset ($FF70, $C51E), the NMI ($C000: uploads, scroll, the IRQ's
 * setup, the frame count $F3, the thread timers, the pads $C711, the sound
 * $C8C1 and the random number $C88D), bank switching ($CB91/$CBE9 keep the
 * banks on the stack, $CBC0, $CBDA), the far call ($CB28: the byte after
 * the JSR picks a bank pair and a routine), the palette ($C9EF, the fades
 * $CA3D/$CA89), the nametable clear ($C9BF) and the CHR uploads ($CAA4:
 * direct with rendering off, else through thread 3 and the NMI, $C79C).
 *
 * Threads.  Four ($21-$24: 0 free, 1 waiting $25,y frames, 2 running,
 * 4 ready, 8 to start at $29,y/$2D,y; banks $34,y/$38,y; $3C,y keeps $10;
 * $29,y the stack pointer), run by the scheduler at $C568: after each
 * yield it scans from thread 0 for the first ready, and when none is, it
 * waits for the NMI ($F2 = 0, the NMI sets $88).  Thread 0 (the game,
 * $CCB1) is the C call stack here; the others are stepped from their
 * resume point (tpc[]) to their next yield.  The 6502 stack pointer is
 * followed (sp): MM6 keeps it in RAM ($10 and $01 in far calls, $DA when a
 * sound is queued, $29,y, $90).
 *
 * Timing: the NMI's writes are stamped in vblank; the threads' at the end
 * of vblank (the front end has no raster splits).  A frame whose NMI came
 * with a thread at work (a lag: rendering off, a long upload) is taken
 * from the ROM's capture (--lags: the frames), at the next lag point.
 */
#ifndef MM6_MACHINE_H
#define MM6_MACHINE_H

#include <stdint.h>

#include "core/ga_flow.h"
#include "core/mm3_audio.h"
#include "core/mm3_mmc3.h"
#include "core/mm3_video.h"

#define MM6_MAX_VIDEO_WRITES 4096u

struct Mm6Machine;

typedef struct {
    void *user;
    /* A frame is finished.  Returns the pads for the next frame: pad 1 low
     * byte, pad 2 high byte (tape bits: A $01 ... Right $80). */
    uint16_t (*frame)(void *user, struct Mm6Machine *m);
} Mm6Io;

/* A frame the ROM's timing decides (the capture's): its NMI found a thread
 * at work (a lag), or the Y the NMI's sound gets for a command. */
typedef struct {
    uint32_t frame;
    uint8_t  kind;               /* MM6_LAG, MM6_AUDIO_Y, MM6_IRQ_RING */
    uint8_t  y;                  /* a lag's place's slot; else the value */
    char     place;              /* a lag: 0 (the next lag point), 'o' (the objects, before slot y's
                                    code), 'd' (the sprites, before index y), 't' (thread y's pass), 's' (the scheduler's scan), 'w' (thread 0's yield: y 0 before its sound, 1 after) -- with rendering on */
} Mm6Lag;

enum { MM6_LAG, MM6_AUDIO_Y, MM6_IRQ_RING, MM6_IRQ_0673, MM6_IRQ_F7, MM6_IRQ_DC, MM6_IRQ_SPLASH, MM6_IRQ_WATER, MM6_IRQ_FLIP };   /* R5: MM6_IRQ_DC: Knight's press IRQ's sound queued in its frame (y: X); MM6_IRQ_SPLASH: a splash's Y as the ROM drew it (place: its slot) or Mega Man's box test read it (slot | $80) -- Centaur's water IRQ ($C3D8) races them; MM6_IRQ_WATER: that IRQ came in the stage loop's code after y probes */
/* MM6_IRQ_RING: y = $D9 as the IRQ's sound found it;
                                    R5: MM6_IRQ_0673 / MM6_IRQ_F7: $0673 / $F7 as Blizzard's splits $C18C / $C1AB read them (thread 0 or 2 not there yet) */

typedef struct { uint8_t a, x, y; } Mm6Regs;

typedef struct Mm6Machine {
    uint8_t      ram[0x800];          /* MM6's RAM */
    Mm3Rom       rom;                 /* rom.chr points at chr[] */
    Mm3VideoRegs regs;
    Mm3VideoRegs frame_regs;
    Mm3VideoWrite writes[MM6_MAX_VIDEO_WRITES];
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
    unsigned     faults;
    uint32_t     fault_pc[8];         /* the first few, by ROM address (bank << 16 | addr) */
    uint8_t      sp;                  /* the 6502 stack pointer, as the ROM's */
    uint16_t     tpc[4];              /* threads 1-3: where each resumes (ROM address) */
    uint8_t      ty[4];               /* ... and their Y there (kept on their stacks) */
    uint8_t      obj_a;               /* A as an object's code leaves ($E456, $E477: mm6_enemies.c) */
    uint8_t      screen_c;            /* the carry as the screen object's second JSR $E482 ($3982CF) finds it: an exit taken (R5) */
    /* Wide spawn (docs/WIDESCREEN_PLAN.md §5): the host writes wide_spawn_req
     * (0, or the wing's width: 72) at any time; the engine latches it into
     * wide_spawn as the objects are cleared ($3A8032, mm6_objects_reset: a
     * stage's start or a life's, nothing live).  0 is the ROM.  With it, the
     * spawner and the culls ($E485) of slots 1-21 work to the 400-px view,
     * and the draw leaves the wing objects to the wings (mm6_objects.c). */
    uint8_t      wide_spawn_req;
    uint8_t      wide_spawn;
    uint8_t      no_spawn;            /* MM6_NO_SPAWN (mm6_run --no-spawn 1): the spawner makes no enemy */
    int          spawn_only;          /* MM6_SPAWN_ONLY (--spawn-only n): -1 off; else only entry n of the enemies (tools/mm6_knobs.lua) */
    uint8_t      warp;                /* MM6_WARP=1 / MM6_WARP_AT (--warp 1, --warp-at): the first start from warp_at */
    uint8_t      warp_at[3];          /* ... $0684-$0686 */
    uint8_t      castle;              /* R6: MM6_CASTLE (--castle n): the castle's map to castle stage n (1-4 Mr. X's, 5-8 Dr. Wily's; 9 the ending) */
    int          ac;                  /* R6: MM6_AC (--ac n): -1 off; else the refights won (bit n: Robot Master n's teleporter's blocks $398EDC[n] broken), at the first start */
    uint8_t      ending;              /* ... 9: castle stage 1's first object pass made $D1F3 (the ending) */
    uint8_t      full_hp;
    uint8_t      invuln;              /* R6: MM6_INVULN (--invuln 1): his invincibility ($A2) kept at 2 at $E450 */             /* MM6_FULL_HP (--full-hp 1): his energy refilled before his code */
    /* The Boss Gauntlet's (docs/BOSS_GAUNTLET_PLAN.md; tools/mm6_knobs.lua's
     * MM6_BOSS_ROOM, MM6_START_HP; mm6_run --boss-room 1 --start-hp n):
     * boss_room 1: the first start in stage $51's (0-7) Robot Master's room
     * (mm6_game.c's knobs: $CD4C, $CD4F, $CD56; mm6_boss.c: $F952);
     * start_hp 1-28 (0: the stage's own $1B): his energy $03E5 = n - 1 at
     * $CD4F.  boss_step, boss_adapt: the knob's progress (0 before it). */
    uint8_t      boss_room;
    uint8_t      start_hp;
    uint8_t      boss_step;
    uint8_t      boss_adapt;
    uint8_t      won_hp;              /* his energy in units ($03E5 + 1) as a room's object took him away ($3FF9B4; 0 before) */
    uint8_t      irq_f7;              /* R5: $F7 as the IRQ's splits 4/5 read it (the weapon menu's slide moves it on after them) */
    uint32_t     irq_f7_frame;        /* ... the frame it holds for, | $80000000 */
    uint32_t     water_frame;         /* R5: Centaur's water IRQ's RAM done in the frame's code (an xNN place), | $80000000 */
    uint8_t      water_069c;          /* ... $069C as its split then read it */
    uint32_t     probe_frame;         /* R5: the probes' reads of $0672 ($3EDA46/$DA5C) this frame so far */
    uint8_t      probe_n;
    const Mm6Lag *lags;
    unsigned     nlags, lag_i;
    Mm3Audio     audio;
    Mm6Io        io;
    /* R7: the Mega Game's (mm6_mega.h).  mega: 1 a stage's or the castle's
     * run, then back; n > 1: the select picks cell n - 2 at once (then 1).
     * mega_result: MM6_MEGA_*.  mega_picture: the select drawn and left.
     * kill_boss: a test's, 240 frames into a stage it is won. */
    int          mega;
    int          mega_result;
    int          mega_picture;
    int          kill_boss;
    int          log_drop;            /* the platform's (no ROM lags): a full video-write log drops, no fault */
    GaFlow       ga;                  /* the Boss Gauntlet's win flow (ga_flow.h; mm6_game.c's mm6_ga_*):
                                         off (0) by default, every hook skipped */
    int          ga_kill;             /* a test's, with ga.on: n frames after his bar is full, his own
                                         death (at $CD56: $03ED = 0, a hit $11 at $0574; MM6_GA_KILL=n);
                                         kill_boss with ga.on: 60 */
    int          ga_kill_count;       /* ... its count (from the bar full; -1 done) */
    uint8_t      ga_slot[2];          /* the drops' slots, */
    uint8_t      ga_type[2];          /* ... their types ($38/$39/$49/$4A), and */
    uint8_t      ga_floor;            /* ... his Y as the bar filled (the exit's floor) */
} Mm6Machine;

/* Why a Mega Game run (m->mega) came back. */
enum { MM6_MEGA_NONE, MM6_MEGA_WON, MM6_MEGA_QUIT, MM6_MEGA_ENDING };

/* Power-on, MM6's RESET ($FF70, $C51E) and the scheduler's first round:
 * thread 0 ($CCB1) started.  `rom` must stay valid
 * (mm3_rom_bind_game(.., 6, ..)). */
void mm6_machine_reset(Mm6Machine *m, const Mm3Rom *rom, const Mm6Io *io);

uint8_t mm6_rd(Mm6Machine *m, uint16_t addr);
void    mm6_wr(Mm6Machine *m, uint16_t addr, uint8_t v);

/* A path the lift does not model: counted, with where (bank << 16 | addr). */
void mm6_fault(Mm6Machine *m, uint32_t where);

void mm6_machine_render(const Mm6Machine *m, uint8_t *out_rgba);

/* ---- the fixed bank (MM6's addresses) ------------------------------------
 * Each of these is a JSR'd routine: its caller does the JSR's two bytes of
 * stack (MM6_JSR), the routine its own pushes. */
#define MM6_JSR(m, call) do { (m)->sp = (uint8_t)((m)->sp - 2u); call; (m)->sp = (uint8_t)((m)->sp + 2u); } while (0)

/* $C5F6 (A frames, 0 = 256) / $C62B (one): the running thread waits.  For
 * thread 0 the other threads and the frames run here; it returns when
 * thread 0 is resumed. */
void mm6_wait(Mm6Machine *m, uint8_t frames);
void mm6_wait1(Mm6Machine *m);
void mm6_thread_create(Mm6Machine *m, uint8_t x);    /* $C5C7: thread $C632,x from table entry x */
void mm6_thread_kill(Mm6Machine *m, uint8_t y);      /* $C5F0 */
/* A lag point: the ROM's NMI may come here (a frame the capture says). */
void mm6_lag(Mm6Machine *m);
/* A placed lag point: `place` ('o', 'd') with its slot (mm6_objects.c). */
void mm6_lag_at(Mm6Machine *m, char place, uint8_t slot);

void mm6_bank_push(Mm6Machine *m, uint8_t a, uint8_t x);  /* $CB91: R6 = A, the old banks kept */
uint8_t mm6_bank_pop(Mm6Machine *m, uint8_t a, uint8_t x);/* $CBE9: back (returns X) */
void mm6_bank_pair(Mm6Machine *m, uint8_t y);             /* $CBC0: R6 = Y, R7 = Y+1 */
void mm6_bank_r7(Mm6Machine *m, uint8_t a);               /* $CBDA */
/* $CB28: the far routine the byte after the JSR at `site` names, with the
 * registers r (in and out).  The whole JSR is modelled (sp as before). */
void mm6_far(Mm6Machine *m, uint16_t site, Mm6Regs *r);
/* $CB91 and $CBE9 model their JSR too (sp: 2 deeper after the push). */

void mm6_palette(Mm6Machine *m, uint8_t a, uint8_t x, uint8_t y);  /* $C9EF */
void mm6_fade_out(Mm6Machine *m);                     /* $CA3D */
void mm6_fade_in(Mm6Machine *m);                      /* $CA89 */
void mm6_fade_sub(Mm6Machine *m, uint8_t x);          /* $CA59: palette X-3..X down $10 */
void mm6_fade_from(Mm6Machine *m, uint8_t x);         /* $CA71: palette X-3..X = $0380 less $49 */
void mm6_palette_keep(Mm6Machine *m);                 /* $DEA3: $0360 into $0380 */
void mm6_nt_clear(Mm6Machine *m);                     /* $C9BF */
void mm6_chr(Mm6Machine *m, uint8_t a, uint8_t x);    /* $CAA4: CHR set A */
void mm6_ppu_queue(Mm6Machine *m);                    /* $C6D7: the queue at $0780 */
void mm6_ppu_column(Mm6Machine *m);                   /* $C7DE: the stage's row or column ($60) */
void mm6_chr_queue(Mm6Machine *m, uint8_t a);         /* $CAAA: CHR set A into thread 3's ring */
void mm6_random(Mm6Machine *m);                       /* $C88D: the random number $DF-$E2 stepped */
void mm6_sound_queue(Mm6Machine *m, uint8_t id, uint8_t x);  /* $C8B2: A into the ring, $DA = X */

/* $C5F6's state for a stepped thread (threads 1-3): sp inside the routine. */
void mm6_yield(Mm6Machine *m, uint8_t frames);
void mm6_thread3_step(Mm6Machine *m);                 /* $C905 */

/* ---- the game's side (mm6_front.c) ---- */
/* The routine at bank << 16 | addr, reached by a far call, sp inside it. */
void mm6_far_body(Mm6Machine *m, uint32_t target, Mm6Regs *r);
/* Threads 1 and 2: from m->tpc[y] to their next yield or end. */
void mm6_thread_step(Mm6Machine *m, uint8_t y);
/* R5: a stage's thread code at pc (the fixed bank's, mm6_enemies_<stage>.c):
 * 1 it ran (to its yield or end), 0 none of its. */
int mm6_blizzard_thread(Mm6Machine *m, uint8_t t, uint16_t pc);
/* R5: slot `slot`'s Y as the ROM read it this frame (a uSSYY place: a
 * splash, Centaur's water IRQ racing the read), else its RAM. */
uint8_t mm6_splash_y(const Mm6Machine *m, uint8_t slot);
/* R5: a probe reads $0672 ($3EDA46/$3EDA5C): Centaur's water IRQ's RAM first
 * when the ROM's came after as many such reads this frame (an xNN place). */
void mm6_water_probe(Mm6Machine *m);
/* R8: slot 6's flags ($03BD) as the ROM drew its sprites: Centaur's water
 * IRQ ($C43C: $03BD | $80, not ,X) came in the draw's loop before it (a vNN
 * place), else its RAM. */
uint8_t mm6_flip_3bd(const Mm6Machine *m);
int mm6_yamato_thread(Mm6Machine *m, uint8_t t, uint16_t pc);     /* $3987B0 (mm6_enemies_yamato.c) */

#endif /* MM6_MACHINE_H */
