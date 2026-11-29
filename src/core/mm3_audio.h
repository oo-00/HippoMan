/* mm3_audio.h -- Mega Man 3's sound driver (docs/MM3_PORT_PLAN.md, N1).
 *
 * MM3 does not use the MM1/MM2 driver (mm2_audio.h): its engine is Capcom's
 * later ADSR/instrument driver (docs/MM3_CROSSWALK.md section 2).  This is a
 * transcription of it, routine by routine, from the lsmmega disassembly's
 * audio/engine.asm (banks $16-$17): the per-frame pass `_audio_processing`
 * ($8000) and the queue entry `_audio_track_queue` ($8003), with the game's
 * side of the queue (home/audio_queue.asm) and the NMI's drain
 * (home/bankswitch.asm `_audio_bankswitch`).
 *
 * It runs over an image of MM3's RAM -- zero page $C0-$E3 and $0700-$077F,
 * at MM3's addresses -- so the lifted game and the driver share one RAM, as
 * on the NES.  Every table, song and instrument is read from the player's
 * mm3.nes (docs/COPYRIGHT_COMPLIANCE.md): the driver's data lives in banks
 * $16-$18, which it reads as one 24 KB span ($8000-$DFFF; `_read_audio_data`
 * maps $C000+ to bank $18).  The APU writes go to a buffer the host drains.
 */
#ifndef MM3_AUDIO_H
#define MM3_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#define MM3_AUDIO_MAX_WRITES 256u

typedef struct {
    uint8_t       *ram;               /* MM3's 2 KB of RAM */
    const uint8_t *prg;               /* mm3.nes PRG, 32 x 8 KB */
    uint16_t       apu_addr[MM3_AUDIO_MAX_WRITES];
    uint8_t        apu_val[MM3_AUDIO_MAX_WRITES];
    unsigned       apu_n;             /* writes since the last drain */
    unsigned       faults;            /* paths the ROM's data never takes (see mm3_audio.c) */
    /* MM4-MM6 run the same driver (docs/MM456_PORT_PLAN.md): its code and
     * tables at the same addresses, in other banks.  bank[0..2] are the
     * banks read at $8000, $A000 and $C000 (0 = MM3's $16, $17, $18). */
    uint8_t        bank[3];
    uint8_t        fade_y;            /* MM4+: the NMI's drain gives command $F6 this Y (0: MM3, the caller's) */
    uint8_t        game;              /* 3-6 (0 = 3): MM6's driver differs in two places */
} Mm3Audio;

/* The driver's banks for Mega Man `game` (3-6), into au->bank/fade_y/game. */
void mm3_audio_layout(Mm3Audio *au, int game);

/* `_audio_processing` ($8000): one frame of the driver. */
void mm3_audio_process(Mm3Audio *au);

/* `_audio_track_queue` ($8003): start track or sound `id` (0-$38), or run
 * command $F0-$F7; `y` is the Y register the caller had (the fade
 * commands' rate). */
void mm3_audio_track_queue(Mm3Audio *au, uint8_t id, uint8_t y);

/* The game side (home/audio_queue.asm): `_sfx_queue` puts an id in the
 * 8-slot ring at $DC; `_music_queue` also stores it in zmusic_queue. */
void mm3_audio_sfx_queue(Mm3Audio *au, uint8_t id);
void mm3_audio_music_queue(Mm3Audio *au, uint8_t id);

/* The NMI's audio (`_audio_bankswitch`): every queued id through
 * `_audio_track_queue`, then `_audio_processing`.  `y` as above. */
void mm3_audio_nmi(Mm3Audio *au, uint8_t y);

/* MM6's own queue (docs/MM456_PORT_PLAN.md, R1): a 16-entry ring at $B0
 * ($D9 write, $DB read), one id drained a frame by its NMI. */
void mm3_audio_queue16(Mm3Audio *au, uint8_t id, uint8_t x);
void mm3_audio_nmi16(Mm3Audio *au, uint8_t y);

/* Power-on state of the driver's RAM: the ring's slots empty ($88). */
void mm3_audio_init_ram(Mm3Audio *au);

#endif /* MM3_AUDIO_H */
