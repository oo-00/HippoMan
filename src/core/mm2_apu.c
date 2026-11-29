/* mm2_apu.c — NES APU emulation. See mm2_apu.h for scope and rationale. */

#include <string.h>
#include <math.h>

#include "core/mm2_apu.h"

/* ── hardware tables ──────────────────────────────────────────────────────── */

static const uint8_t k_length_table[32] = {
    10, 254, 20,  2, 40,  4, 80,  6, 160,  8, 60, 10, 14, 12, 26, 14,
    12,  16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30
};

/* Four duty cycles, 8 steps each: 12.5%, 25%, 50%, 25% inverted. */
static const uint8_t k_duty_table[4][8] = {
    { 0, 1, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 1, 0, 0, 0, 0, 0 },
    { 0, 1, 1, 1, 1, 0, 0, 0 },
    { 1, 0, 0, 1, 1, 1, 1, 1 }
};

/* Triangle's 32-step ramp: 15 down to 0, then 0 back up to 15. */
static const uint8_t k_triangle_table[32] = {
    15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
     0,  1,  2,  3,  4,  5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

static const uint16_t k_noise_period[16] = {
    4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068
};

/* ── envelope / length / sweep / linear counter ───────────────────────────── */

static void env_clock(MM2ApuChannel *c)
{
    if (c->env_start) {
        c->env_start  = false;
        c->env_decay  = 15u;
        c->env_divider = c->env_period;
        return;
    }
    if (c->env_divider > 0u) {
        c->env_divider--;
        return;
    }
    c->env_divider = c->env_period;
    if (c->env_decay > 0u)      { c->env_decay--; }
    else if (c->length_halt)    { c->env_decay = 15u; }  /* loop flag */
}

static uint8_t env_volume(const MM2ApuChannel *c)
{
    return c->env_constant ? c->env_period : c->env_decay;
}

static void length_clock(MM2ApuChannel *c)
{
    if (!c->length_halt && c->length > 0u) { c->length--; }
}

/* Target period the sweep unit would produce; also the mute test.  In
 * negate mode the sum is clamped to zero when it goes negative -- which it
 * does on pulse 1 (ones' complement: -delta - 1) with shift 0, since delta is
 * then the whole period.  $08 in $4001 (negate, shift 0, sweep off) is how
 * MM3-MM6's driver parks the sweep units; unclamped, that read as target
 * $FFFF > $7FF and muted pulse 1 for as long as it stood. */
static uint16_t sweep_target(const MM2ApuChannel *c, bool ones_complement)
{
    uint16_t delta = (uint16_t)(c->timer_period >> c->sweep_shift);
    if (c->sweep_negate) {
        uint16_t sub = (uint16_t)(delta + (ones_complement ? 1u : 0u));
        if (c->timer_period < sub) { return 0u; }
        return (uint16_t)(c->timer_period - sub);
    }
    return (uint16_t)(c->timer_period + delta);
}

static bool sweep_muting(const MM2ApuChannel *c, bool ones_complement)
{
    return c->timer_period < 8u || sweep_target(c, ones_complement) > 0x7FFu;
}

static void sweep_clock(MM2ApuChannel *c, bool ones_complement)
{
    if (c->sweep_divider == 0u && c->sweep_enabled && c->sweep_shift > 0u &&
        !sweep_muting(c, ones_complement)) {
        c->timer_period = sweep_target(c, ones_complement);
    }
    if (c->sweep_divider == 0u || c->sweep_reload) {
        c->sweep_divider = c->sweep_period;
        c->sweep_reload  = false;
    } else {
        c->sweep_divider--;
    }
}

static void linear_clock(MM2ApuChannel *c)
{
    if (c->linear_reload) { c->linear_counter = c->linear_reload_value; }
    else if (c->linear_counter > 0u) { c->linear_counter--; }
    if (!c->linear_control) { c->linear_reload = false; }
}

/* ── per-channel output ───────────────────────────────────────────────────── */

static uint8_t pulse_output(const MM2ApuChannel *c, bool ones_complement)
{
    if (c->length == 0u || !c->enabled) { return 0u; }
    if (sweep_muting(c, ones_complement)) { return 0u; }
    if (k_duty_table[c->duty][c->seq] == 0u) { return 0u; }
    return env_volume(c);
}

static uint8_t triangle_output(const MM2ApuChannel *c)
{
    /* On hardware the sequencer simply stops; the DAC holds its last step. */
    return k_triangle_table[c->seq];
}

static uint8_t noise_output(const MM2ApuChannel *c)
{
    if (c->length == 0u || !c->enabled) { return 0u; }
    if ((c->lfsr & 1u) != 0u) { return 0u; }
    return env_volume(c);
}

/* ── frame sequencer ──────────────────────────────────────────────────────── */

static void quarter_frame(MM2Apu *a)
{
    env_clock(&a->pulse1);
    env_clock(&a->pulse2);
    env_clock(&a->noise);
    linear_clock(&a->triangle);
}

static void half_frame(MM2Apu *a)
{
    length_clock(&a->pulse1);
    length_clock(&a->pulse2);
    length_clock(&a->triangle);
    length_clock(&a->noise);
    sweep_clock(&a->pulse1, true);   /* pulse 1 uses ones-complement negate */
    sweep_clock(&a->pulse2, false);
}

/* ── public API ───────────────────────────────────────────────────────────── */

void mm2_apu_init(MM2Apu *apu, uint32_t sample_rate)
{
    if (apu == NULL) { return; }
    memset(apu, 0, sizeof(*apu));
    apu->sample_rate   = (sample_rate != 0u) ? sample_rate : 44100u;
    apu->pulse1.lfsr   = 1u;
    apu->pulse2.lfsr   = 1u;
    apu->noise.lfsr    = 1u;
    apu->triangle.lfsr = 1u;
}

void mm2_apu_reset(MM2Apu *apu)
{
    MM2Apu keep;
    if (apu == NULL) { return; }
    keep = *apu;
    mm2_apu_init(apu, keep.sample_rate);
    apu->sample_accum = keep.sample_accum;
    apu->mix_sum      = keep.mix_sum;
    apu->mix_count    = keep.mix_count;
    apu->hp_prev_in   = keep.hp_prev_in;
    apu->hp_prev_out  = keep.hp_prev_out;
    apu->lp_prev_out  = keep.lp_prev_out;
}

size_t mm2_apu_samples_per_frame(const MM2Apu *apu)
{
    if (apu == NULL) { return 0u; }
    return (size_t)((apu->sample_rate + 30u) / 60u) + 2u;   /* + slack */
}

void mm2_apu_write(MM2Apu *apu, uint16_t addr, uint8_t v)
{
    MM2ApuChannel *p;
    if (apu == NULL) { return; }

    switch (addr) {
    /* ── pulse 1 / pulse 2 ── */
    case 0x4000: case 0x4004:
        p = (addr == 0x4000) ? &apu->pulse1 : &apu->pulse2;
        p->duty         = (uint8_t)((v >> 6) & 0x03u);
        p->length_halt  = (v & 0x20u) != 0u;
        p->env_constant = (v & 0x10u) != 0u;
        p->env_period   = (uint8_t)(v & 0x0Fu);
        break;
    case 0x4001: case 0x4005:
        p = (addr == 0x4001) ? &apu->pulse1 : &apu->pulse2;
        p->sweep_enabled = (v & 0x80u) != 0u;
        p->sweep_period  = (uint8_t)((v >> 4) & 0x07u);
        p->sweep_negate  = (v & 0x08u) != 0u;
        p->sweep_shift   = (uint8_t)(v & 0x07u);
        p->sweep_reload  = true;
        break;
    case 0x4002: case 0x4006:
        p = (addr == 0x4002) ? &apu->pulse1 : &apu->pulse2;
        p->timer_period = (uint16_t)((p->timer_period & 0x700u) | v);
        break;
    case 0x4003: case 0x4007:
        p = (addr == 0x4003) ? &apu->pulse1 : &apu->pulse2;
        p->timer_period = (uint16_t)((p->timer_period & 0x00FFu) |
                                     ((uint16_t)(v & 0x07u) << 8));
        if (p->enabled) { p->length = k_length_table[(v >> 3) & 0x1Fu]; }
        p->seq       = 0u;
        p->env_start = true;
        break;

    /* ── triangle ── */
    case 0x4008:
        apu->triangle.linear_control      = (v & 0x80u) != 0u;
        apu->triangle.length_halt         = (v & 0x80u) != 0u;
        apu->triangle.linear_reload_value = (uint8_t)(v & 0x7Fu);
        break;
    case 0x400A:
        apu->triangle.timer_period =
            (uint16_t)((apu->triangle.timer_period & 0x700u) | v);
        break;
    case 0x400B:
        apu->triangle.timer_period =
            (uint16_t)((apu->triangle.timer_period & 0x00FFu) |
                       ((uint16_t)(v & 0x07u) << 8));
        if (apu->triangle.enabled) {
            apu->triangle.length = k_length_table[(v >> 3) & 0x1Fu];
        }
        apu->triangle.linear_reload = true;
        break;

    /* ── noise ── */
    case 0x400C:
        apu->noise.length_halt  = (v & 0x20u) != 0u;
        apu->noise.env_constant = (v & 0x10u) != 0u;
        apu->noise.env_period   = (uint8_t)(v & 0x0Fu);
        break;
    case 0x400E:
        apu->noise.noise_mode    = (v & 0x80u) != 0u;
        apu->noise.timer_period  = k_noise_period[v & 0x0Fu];
        break;
    case 0x400F:
        if (apu->noise.enabled) {
            apu->noise.length = k_length_table[(v >> 3) & 0x1Fu];
        }
        apu->noise.env_start = true;
        break;

    /* ── status: channel enables ── */
    case 0x4015:
        apu->pulse1.enabled   = (v & 0x01u) != 0u;
        apu->pulse2.enabled   = (v & 0x02u) != 0u;
        apu->triangle.enabled = (v & 0x04u) != 0u;
        apu->noise.enabled    = (v & 0x08u) != 0u;
        if (!apu->pulse1.enabled)   { apu->pulse1.length = 0u; }
        if (!apu->pulse2.enabled)   { apu->pulse2.length = 0u; }
        if (!apu->triangle.enabled) { apu->triangle.length = 0u; }
        if (!apu->noise.enabled)    { apu->noise.length = 0u; }
        break;

    /* ── frame counter ── */
    case 0x4017:
        apu->frame_mode  = (uint8_t)((v & 0x80u) != 0u ? 1u : 0u);
        apu->irq_inhibit = (v & 0x40u) != 0u;
        apu->frame_cycle = 0u;
        if (apu->frame_mode == 1u) { quarter_frame(apu); half_frame(apu); }
        break;

    default:
        break;   /* $4014 OAM DMA and $4016 controller are not ours */
    }
}

/* Mix the four channels using the NES's non-linear DAC response. */
static double mix(const MM2Apu *a)
{
    double pulse_sum = (double)pulse_output(&a->pulse1, true) +
                       (double)pulse_output(&a->pulse2, false);
    double pulse_out = (pulse_sum > 0.0)
                     ? 95.88 / ((8128.0 / pulse_sum) + 100.0) : 0.0;

    double tri = (double)triangle_output(&a->triangle);
    double noi = (double)noise_output(&a->noise);
    double tnd = (tri > 0.0 || noi > 0.0)
               ? 159.79 / (1.0 / ((tri / 8227.0) + (noi / 12241.0)) + 100.0)
               : 0.0;
    return pulse_out + tnd;
}

size_t mm2_apu_render(MM2Apu *apu, int16_t *out, size_t max_samples,
                      uint32_t cpu_cycles)
{
    size_t n = 0u;
    uint32_t i;
    /* Emit one sample every cpu_hz/sample_rate cycles, tracked in 16.16. */
    const uint32_t step = (uint32_t)(((uint64_t)MM2_APU_CPU_HZ << 16) /
                                     (apu != NULL ? apu->sample_rate : 44100u));

    if (apu == NULL || out == NULL) { return 0u; }

    for (i = 0u; i < cpu_cycles; ++i) {
        bool apu_tick = ((apu->frame_cycle & 1u) == 0u);

        /* Triangle's timer runs at the full CPU rate; the rest at CPU/2. */
        if (apu->triangle.timer == 0u) {
            apu->triangle.timer = apu->triangle.timer_period;
            if (apu->triangle.length > 0u && apu->triangle.linear_counter > 0u &&
                apu->triangle.timer_period >= 2u) {
                apu->triangle.seq = (uint8_t)((apu->triangle.seq + 1u) & 31u);
            }
        } else {
            apu->triangle.timer--;
        }

        if (apu_tick) {
            MM2ApuChannel *pl[2];
            int k;
            pl[0] = &apu->pulse1; pl[1] = &apu->pulse2;
            for (k = 0; k < 2; ++k) {
                if (pl[k]->timer == 0u) {
                    pl[k]->timer = pl[k]->timer_period;
                    pl[k]->seq   = (uint8_t)((pl[k]->seq + 7u) & 7u); /* -1 mod 8 */
                } else {
                    pl[k]->timer--;
                }
            }
            if (apu->noise.timer == 0u) {
                uint16_t fb;
                apu->noise.timer = apu->noise.timer_period;
                fb = (uint16_t)((apu->noise.lfsr & 1u) ^
                     ((apu->noise.noise_mode ? (apu->noise.lfsr >> 6)
                                             : (apu->noise.lfsr >> 1)) & 1u));
                apu->noise.lfsr = (uint16_t)((apu->noise.lfsr >> 1) | (fb << 14));
            } else {
                apu->noise.timer--;
            }
        }

        /* Frame sequencer: quarter frames at 7457/14913/22371/29829 CPU cycles. */
        apu->frame_cycle++;
        if (apu->frame_mode == 0u) {
            switch (apu->frame_cycle) {
            case 7457u:  quarter_frame(apu); break;
            case 14913u: quarter_frame(apu); half_frame(apu); break;
            case 22371u: quarter_frame(apu); break;
            case 29829u: quarter_frame(apu); half_frame(apu);
                         apu->frame_cycle = 0u; break;
            default: break;
            }
        } else {
            switch (apu->frame_cycle) {
            case 7457u:  quarter_frame(apu); break;
            case 14913u: quarter_frame(apu); half_frame(apu); break;
            case 22371u: quarter_frame(apu); break;
            case 37281u: quarter_frame(apu); half_frame(apu);
                         apu->frame_cycle = 0u; break;
            default: break;
            }
        }

        /* Box-filter every CPU cycle into the pending output sample. */
        apu->mix_sum += mix(apu);
        apu->mix_count++;

        apu->sample_accum += (1u << 16);
        if (apu->sample_accum >= step) {
            double s, hp, lp;
            apu->sample_accum -= step;
            s = (apu->mix_count > 0u) ? (apu->mix_sum / (double)apu->mix_count) : 0.0;
            apu->mix_sum = 0.0; apu->mix_count = 0u;

            /* DC blocker, then a gentle low-pass roughly matching the NES. */
            hp = s - apu->hp_prev_in + 0.9995 * apu->hp_prev_out;
            apu->hp_prev_in  = s;
            apu->hp_prev_out = hp;
            lp = apu->lp_prev_out + 0.55 * (hp - apu->lp_prev_out);
            apu->lp_prev_out = lp;

            if (n < max_samples) {
                double v = lp * 28000.0;
                if (v >  32767.0) { v =  32767.0; }
                if (v < -32768.0) { v = -32768.0; }
                out[n++] = (int16_t)v;
            }
        }
    }
    return n;
}
