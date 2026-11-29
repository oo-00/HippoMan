/* mm1l_audio.h -- MM1's sound driver for the lift (docs/MM1_LIFT_PLAN.md,
 * L0): bank 4's driver at $9000 (the MM2 driver's ancestor,
 * docs/MM1_CROSSWALK.md section 2), called by the NMI (7:D54C), transcribed
 * over MM1's own RAM ($E0-$F5, $0500-$058F) byte for byte -- mm2_audio.c's
 * MM1 layout makes the same sound but keeps its scratch ($E2/$E3, $E5,
 * $F4/$F5) otherwise, which the lift's RAM parity sees.  Both entries leave
 * m->carry as the ROM's code returns it: the NMI's random step adds it. */
#ifndef MM1L_AUDIO_H
#define MM1L_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#include "core/mm1l_machine.h"

void mm1l_audio_reset(void);

/* 4:9000 _nmi_audio_processing: a frame of the driver. */
void mm1l_audio_processing(Mm1lMachine *m);

/* 4:9003 _nmi_audio_track_queue: A = the id, Y the fade rate ($FD). */
void mm1l_audio_track_queue(Mm1lMachine *m, uint8_t a, uint8_t y);

/* The APU writes since the last call (the platform's sound). */
size_t mm1l_audio_apu_drain(uint16_t *addrs, uint8_t *vals, size_t max);

#endif /* MM1L_AUDIO_H */
