/* mm1l_machine.h -- the machine the lifted Mega Man 1 runs on
 * (docs/MM1_LIFT_PLAN.md, L0).
 *
 * The "l" is for lift: src/core/mm1_*.c is the older conversion that runs
 * MM1's stages on MM2's engine; this is MM1's own code, transcribed to C
 * over an image of MM1's own RAM at MM1's addresses, cited by ROM address
 * (bank:address, e.g. 7:D4A8), as MM3-MM6 are lifted.  Nothing of the ROM
 * is here: code and data come from the player's mm1.nes at run time.
 *
 * What that code sees of the NES: a UxROM cartridge (mapper 2: 16 KB banks,
 * the bank register written through the bus-conflict table at $C000-$C007,
 * bank 7 fixed at $C000), 8 KB of CHR-RAM written through $2007, the PPU's
 * registers logged with the line and dot they land on for mm3_video.h, and
 * MM1's fixed bank: reset ($C008), the NMI ($D4A8) with its sound pass
 * (bank 4's driver, mm1l_audio.h), _nmi_wait ($C01B), the
 * joypad ($D58D).
 *
 * MM1 has one thread.  Its main code waits for the NMI in _nmi_wait; the
 * NMI does the frame's uploads only when it finds the main code waiting
 * ($1F = 0), else just the sound.  Screens are drawn with NMIs off
 * (_nmi_disable): vblanks pass with no NMI at all.  The port keeps no cycle
 * count of the main code, so the vblanks it cannot place by itself -- one
 * with no NMI, or an NMI that comes while the main code works -- come from
 * the ROM's capture (tools/capture_mm1l_state.lua's V and N lines), placed
 * by the count of PPU register writes since power-on (mm1l_sync).
 */
#ifndef MM1L_MACHINE_H
#define MM1L_MACHINE_H

#include <stdint.h>

#include "core/ga_flow.h"
#include "core/mm3_mmc3.h"
#include "core/mm3_video.h"

#define MM1L_MAX_VIDEO_WRITES 2048u
#define MM1L_PRG_SIZE 0x20000u         /* 8 x 16 KB */
/* CRC-32 of mm1.nes's PRG (the US "Mega Man (U)" dump; CHR is RAM). */
#define MM1L_PRG_CRC32 0x6EE4BB0Au

struct Mm1lMachine;

typedef struct {
    void *user;
    /* A frame is finished (mm1l_machine_render draws it).  Returns the pads
     * for the next frame: pad 1 low byte, pad 2 high byte (A $01 ... Right
     * $80). */
    uint16_t (*frame)(void *user, struct Mm1lMachine *m);
} Mm1lIo;

/* A vblank the port cannot place by itself (tools/mm3_statecmp.py --game 1
 * --lags): at port frame `frame`, once `count` PPU register writes have been
 * made since power-on. */
typedef struct {
    uint32_t frame;
    uint8_t  kind;                     /* MM1L_EV_* */
    uint32_t count;
    uint8_t  d0d, carry;               /* MM1L_EV_LAG: the main code's $0D and carry at the NMI */
    uint8_t  at_wait;                  /* MM1L_EV_LAG: not in the stage loop's sprites (the capture's U 0): taken at _nmi_wait */
    uint8_t  obj;                      /* MM1L_EV_LAG: in the objects' pass: taken after slot obj's turn (else $FF) */
} Mm1lEvent;

enum {
    MM1L_EV_VBLANK,                    /* a vblank with NMIs off: the frame passes, nothing runs */
    MM1L_EV_NMI,                       /* the NMI comes there, the main code at work */
    MM1L_EV_LAG                        /* a lag: the NMI (sound only) found the main code at work; taken as
                                          it next waits, the random step with the ROM's $0D and carry */
};

typedef struct Mm1lMachine {
    uint8_t      ram[0x800];           /* MM1's RAM */
    const uint8_t *prg;                /* mm1.nes's PRG, 8 x 16 KB */
    uint8_t      chr[0x2000];          /* CHR-RAM */
    uint8_t      bank;                 /* the UxROM register: the 16 KB bank at $8000 */
    Mm3Rom       rom;                  /* mm3_video's view: CHR-RAM, identity-mapped */
    Mm3VideoRegs regs;
    Mm3VideoRegs frame_regs;
    Mm3VideoWrite writes[MM1L_MAX_VIDEO_WRITES];
    unsigned     nwrites;
    uint8_t      ciram[0x800];
    uint8_t      palette[32];
    uint8_t      oam[256];
    Mm3Spill     spill;               /* host-only: the "no flicker" option's sprites past a full OAM
                                       * (mm3_video.h); never game state */
    uint8_t      read_buf;             /* $2007's read buffer */
    const uint8_t *preads;             /* the capture's P lines: the values 7:CE6E read off the PPU's registers */
    const long  *pcyc;                 /* ... and the CPU cycle in the frame each came (-1: none) */
    unsigned     npreads, preads_i;
    uint8_t      ppu_latch;            /* the PPU's open bus (fceux's PPUGenLatch): the last value on its registers */
    int16_t      line;
    uint16_t     dot;
    int          in_nmi;               /* the NMI's writes are timed; the main code's are not */
    uint16_t     pads;
    uint32_t     nppu;                 /* PPU register writes ($2000-$2007, an OAM DMA's 256 too) since power-on */
    uint32_t     frame;                /* vblanks since the first NMI (the port's frame) */
    int          nmi_seen;             /* the first NMI has come */
    unsigned     faults;               /* paths the lift does not model yet */
    uint32_t     fault_pc[8];          /* the first few, by ROM address (bank << 16 | addr) */
    const Mm1lEvent *events;
    unsigned     nevents;
    unsigned     ev_i;                 /* the events before this one are past */
    uint8_t      carry;                /* the 6502 carry where the C must carry it on */
    int          stop;                 /* the lift stops: the main code returns to the caller */
    void        *exit_jmp;             /* (a jmp_buf of mm1l_main's: a fault unwinds to it) */
    void        *flow_jmp;             /* (a jmp_buf of mm1l_main's: the flow's JMPs, mm1l_flow) */
    int          lag_override;         /* the lag NMI's $0D and carry from its event */
    uint8_t      lag_0d, lag_carry;
    /* Test knobs (tools/capture_mm1l_state.lua's MM1_* = the nesfarm's; mm1l_run --stage ...):
     * -1 / 0 off. */
    int          knob_stage;           /* 5:906A: $31 at each stage start */
    int          knob_stage_once;      /* (MM1_STAGE_ONCE: knob_stage at the first stage start only) */
    int          knob_ckpt;            /* 5:9081: $AB = n x 12 at the first _init_regular */
    int          knob_ckpt_done;
    int          knob_god, knob_invuln, knob_weapon, knob_boss_hp;   /* at 7:DB8C each pass */
    int          knob_weapon_closed;
    int          knob_got;             /* 5:906A: $5D (the weapons got) at each stage start (mm1l_knobs.lua's MM1_GOT) */
    int          knob_boss_room;       /* MM1_BOSS_ROOM (the lift's own; the Boss Gauntlet's): at the stage loop's
                                          first pass, the boss's room entered as 7:D0xx's segment end does
                                          (mm1l_boss_room_poke), Mega Man's energy this (1-28) */
    int          knob_boss_room_done;
    int          knob_boss_room_respawn;  /* (its stage start through 7:C262, once) */
    /* The host's (the SDL build's, core/mm1l_mega.h): 0 off. */
    int          mega;                 /* nested in the Mega Game / the Boss Gauntlet: the results leave mm1l_main */
    int          mega_result;          /* MM1L_MEGA_* */
    int          mega_pick;            /* the select's pick at power-on (-1: MM1's own title and select) */
    uint8_t      mega_got;             /* ... and the weapons got then ($5D) */
    int          gauntlet;             /* a boss beaten: WON at the stage clear's start */
    int          kill_boss, kill_count;   /* the gates' harness: 240 frames into a stage, it is won */
    int          full_hp;              /* the gates': Mega Man's energy held full */
    int          boss_hp_every;        /* each boss's fight starts with this energy (0 off) */
    int          boss_hp_applied;
    int          ckpt_every;           /* every stage starts at this checkpoint + 1 (0 off) */
    int          wily_start;           /* Wily 1's start becomes this Wily stage (6-9; 0 off) */
    int          first_stage;          /* the first stage start becomes this (-1 off; 11: the ending) */
    int          host;                 /* no capture (the SDL build): a read off the map reads the model's
                                          own registers, never a P line (mm1l_pread) */
    int          mega_picture;         /* the select drawn, then back (MM1L_MEGA_NONE) before its loop */
    int          dying;                /* 7:C219 _megaman_death entered (the gauntlet's watch) */
    GaFlow       ga;                   /* the Boss Gauntlet's win flow (ga_flow.h; mm1l_boss.c's mm1l_ga_*):
                                          off (0) by default, every hook skipped */
    int          ga_kill;              /* a test's, with ga.on: n passes of 7:DB8C into his fight, his own
                                          death (MM1_GA_KILL=n); kill_boss with ga.on: 60 */
    int          ga_kill_count;        /* ... its count (from $3E >= 5) */
    uint8_t      ga_slot[2];           /* the drops' slots */
    /* Widescreen's "wide spawn" (docs/WIDESCREEN_PLAN.md §5): enemies made
     * and deleted at the 400-px view's edges, the wings' width out past the
     * camera's 256.  The host writes wide_spawn_req (0 or 72) any time; the
     * engine takes it into wide_spawn at 5:9081 _init_regular (a stage's
     * start, a respawn: every slot empty), and every site tests wide_spawn
     * alone.  0 (the default) is the ROM, byte for byte. */
    uint8_t      wide_spawn_req;
    uint8_t      wide_spawn;
    int16_t      wide_box_l, wide_box_r;   /* (wide_spawn: the box $00/$01 of 7:C9BE, 16-bit, camera-relative) */
    /* Steps of MM1's flow for the host's log (MM1L_EVT_*), NULL off. */
    void       (*on_event)(void *user, int ev, int arg);
    void        *event_user;
    Mm1lIo       io;
} Mm1lMachine;

/* Checks an iNES image is MM1 (mapper 2, 8 x 16 KB PRG, CHR-RAM, the PRG's
 * CRC).  Returns the PRG, or NULL with a reason in err. */
const uint8_t *mm1l_rom_bind(const uint8_t *ines, unsigned long len, char *err, unsigned long err_len);

/* Power-on: the machine cleared, `prg` (mm1l_rom_bind's) kept. */
void mm1l_machine_reset(Mm1lMachine *m, const uint8_t *prg, const Mm1lIo *io);

uint8_t mm1l_rd(Mm1lMachine *m, uint16_t addr);
void    mm1l_wr(Mm1lMachine *m, uint16_t addr, uint8_t v);

/* A path the lift does not model: counted, with where (bank << 16 | addr).
 * The first one stops the main code (m->stop). */
void mm1l_fault(Mm1lMachine *m, uint32_t where);

void mm1l_machine_render(const Mm1lMachine *m, uint8_t *out_rgba);

/* The events due at the port's place: vblanks with no NMI, NMIs in the
 * main code (called before each PPU register write and in _nmi_wait). */
void mm1l_sync(Mm1lMachine *m);

/* Power-on and MM1's code from RESET ($C008) on, the tape's frames through
 * m->io, to where the lift stops (a fault, m->fault_pc: the ROM address it
 * has not got past). */
void mm1l_main(Mm1lMachine *m);

/* ---- the fixed bank (bank 7, MM1's addresses) ------------------------------ */
/* 7:D54C: the NMI's sound pass, queue, bank and random step (m->carry
 * the carry it begins with). */
void mm1l_nmi_sound(Mm1lMachine *m);
void mm1l_nmi_wait(Mm1lMachine *m);                        /* 7:C01B */
/* A read through a pointer below $8000 (a map read off the map): the value
 * the ROM got, the capture's P line; a $2007 read steps the PPU's v, drawn
 * at its time in the picture (mm3_video's $2008). */
uint8_t mm1l_pread(Mm1lMachine *m, uint16_t addr, uint32_t site);
void mm1l_lag_place(Mm1lMachine *m);                       /* a lag NMI due, taken early (the stage loop's) */
void mm1l_lag_object(Mm1lMachine *m, uint8_t x);           /* a lag NMI due in object x's turn: after it */
void mm1l_timer(Mm1lMachine *m, uint8_t a);                /* 7:C20F: A frames */
void mm1l_nmi_disable(Mm1lMachine *m);                     /* 7:D495 */
void mm1l_bankswitch(Mm1lMachine *m, uint8_t b);           /* zbankswitch b: $42 and the register */
void mm1l_bankswitch_stage(Mm1lMachine *m);                /* 7:C39C */
void mm1l_bankswitch_05(Mm1lMachine *m);                   /* 7:C3B3 */
void mm1l_track_queue(Mm1lMachine *m, uint8_t a);          /* 7:C477 */
void mm1l_init_sprites(Mm1lMachine *m, uint8_t y, uint8_t x);   /* 7:D478 */
void mm1l_palette_update_do(Mm1lMachine *m, uint8_t a);    /* 7:D647 */
void mm1l_palette_update(Mm1lMachine *m);                  /* 7:D60A */
void mm1l_screen_update(Mm1lMachine *m);                   /* 7:D673 */
void mm1l_update_background_palette(Mm1lMachine *m);       /* 7:C73F */
void mm1l_update_background_palette_alternative(Mm1lMachine *m);   /* 7:C74F */
void mm1l_update_object_palette(Mm1lMachine *m);           /* 7:C72A */
void mm1l_tiles_init(Mm1lMachine *m);                      /* 7:C75B */
void mm1l_init_stage_palette_special_blockset(Mm1lMachine *m);     /* 7:C483 */
void mm1l_tiles_address(Mm1lMachine *m, uint8_t a);        /* 7:C7AE */
void mm1l_init_object_tiles(Mm1lMachine *m);               /* 7:D5AF (the NMI's, called with NMIs off) */
void mm1l_run_bosses_ai(Mm1lMachine *m);                   /* 7:DB8C (mm1l_boss.c) */

/* The host's view (core/mm1l_mega.h): the results, the flow's steps. */
enum { MM1L_MEGA_NONE, MM1L_MEGA_WON, MM1L_MEGA_QUIT, MM1L_MEGA_ENDING };
enum { MM1L_EVT_TITLE, MM1L_EVT_GAME_OVER, MM1L_EVT_CONTINUE, MM1L_EVT_TO_SELECT, MM1L_EVT_STAGE,
       MM1L_EVT_BOSS_BEATEN, MM1L_EVT_WILY_BEATEN, MM1L_EVT_ENDING_DONE, MM1L_EVT_DEATH };
void mm1l_event(Mm1lMachine *m, int ev, int arg);
void mm1l_mega_leave(Mm1lMachine *m, int result);          /* back to the host (mm1l_main returns) */

/* MM1_START_SEG's ROM patches (the nesfarm's, tools/mm1l_knobs.lua's): stage
 * `stage` started at scroll segment `seg` (+ `page` pages, Mega Man at y), on
 * a writable copy of the PRG. */
void mm1l_prg_start_seg(uint8_t *prg, int stage, int seg, int page, int y);
/* The stage's last scroll segment (the boss's room): its index. */
int  mm1l_boss_segment(const uint8_t *prg, int stage);

#define MM1L_BANK_ADDR(bank, addr) ((uint32_t)(bank) << 16 | (uint32_t)(addr))

#endif /* MM1L_MACHINE_H */
