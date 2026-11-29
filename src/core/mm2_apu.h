/* mm2_apu.h — NES APU emulation for the MM2 C port.
 *
 * The lifted bank-0C audio engine drives the game's music and SFX by writing
 * the APU registers ($4000-$4017), exactly as the ROM does.  This turns that
 * register stream into PCM samples.  It is deliberately platform-independent
 * and allocation-free so the same code serves the SDL and WASM builds and can
 * be driven offline from a captured ROM register trace (tools/probe_apu.lua).
 *
 * Scope note: Mega Man 2 uses pulse 1, pulse 2, triangle and noise. It never
 * writes the DMC registers ($4010-$4013), never uses the sweep units
 * ($4001/$4005), and never writes $4017, so the frame counter stays in its
 * power-on 4-step mode. Sweep and the 5-step sequencer are implemented anyway
 * so the model stays honest if the engine ever exercises them.
 */
#ifndef MM2_APU_H
#define MM2_APU_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* NTSC NES CPU clock, and the frame length the game's NMI cadence implies. */
#define MM2_APU_CPU_HZ        1789773u
#define MM2_APU_CYCLES_FRAME  29780u   /* 29780.5 rounded; see cycle_frac */

typedef struct {
    /* channel period timer */
    uint16_t timer_period;
    uint16_t timer;
    uint8_t  seq;            /* duty sequencer position / triangle step */
    /* length counter */
    uint8_t  length;
    bool     length_halt;
    bool     enabled;
    /* envelope (pulse + noise) */
    bool     env_start;
    bool     env_constant;
    uint8_t  env_period;     /* also the constant volume */
    uint8_t  env_divider;
    uint8_t  env_decay;
    /* pulse only */
    uint8_t  duty;
    bool     sweep_enabled;
    bool     sweep_negate;
    uint8_t  sweep_period;
    uint8_t  sweep_shift;
    uint8_t  sweep_divider;
    bool     sweep_reload;
    /* triangle only */
    uint8_t  linear_reload_value;
    uint8_t  linear_counter;
    bool     linear_reload;
    bool     linear_control;
    /* noise only */
    uint16_t lfsr;
    bool     noise_mode;
} MM2ApuChannel;

typedef struct {
    MM2ApuChannel pulse1, pulse2, triangle, noise;

    uint32_t frame_cycle;      /* CPU cycles into the current frame sequence */
    uint8_t  frame_mode;       /* 0 = 4-step, 1 = 5-step */
    bool     irq_inhibit;

    uint32_t sample_rate;
    uint32_t sample_accum;     /* fixed-point sample position */
    double   mix_sum;          /* box-filter accumulator between samples */
    uint32_t mix_count;

    double   hp_prev_in, hp_prev_out;   /* DC blocker */
    double   lp_prev_out;               /* gentle low-pass */
} MM2Apu;

/* Reset to power-on state and target sample_rate (e.g. 44100). */
void mm2_apu_init(MM2Apu *apu, uint32_t sample_rate);

/* Back to power-on: every register, channel and the frame counter as
 * mm2_apu_init leaves them, keeping the sample rate and the output stage
 * (resampler phase and filters), so the stream carries on without a click.
 * For a host that hands one APU from one game's driver to another's. */
void mm2_apu_reset(MM2Apu *apu);

/* Apply one CPU write to an APU register. Addresses outside $4000-$4017, and
 * the non-audio $4014/$4016, are ignored. */
void mm2_apu_write(MM2Apu *apu, uint16_t addr, uint8_t value);

/* Run the APU for cpu_cycles and append signed 16-bit mono samples to out.
 * Writes at most max_samples; returns how many were produced. */
size_t mm2_apu_render(MM2Apu *apu, int16_t *out, size_t max_samples,
                      uint32_t cpu_cycles);

/* Samples one NES frame produces at the configured rate (~735 at 44100). */
size_t mm2_apu_samples_per_frame(const MM2Apu *apu);

#endif /* MM2_APU_H */
