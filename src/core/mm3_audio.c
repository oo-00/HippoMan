/* mm3_audio.c -- Mega Man 3's sound driver, transcribed from the lsmmega
 * disassembly's audio/engine.asm.  See mm3_audio.h.
 *
 * The routines keep MM3's names (m3a_ + the label) and shape.  Registers
 * that carry values between routines are passed and returned explicitly;
 * where the 6502 carries a flag across instructions (a carry into ROL/ADC,
 * a Z flag a branch tests after a JSR) the C carries it too, and says so.
 * Scratch bytes zaudio_C1-C4 are MM3's own RAM, as the routines use them.
 *
 * Two data-dependent paths the 6502 would take with a corrupt stack are not
 * modelled -- an SFX jump whose target's low byte is $00 falls into the
 * loop-count code with an unbalanced PLP -- and count in `faults` instead;
 * mm3-audio-check requires 0 over every id.
 */
#include "core/mm3_audio.h"

#include <string.h>

/* RAM (ram/ram.asm). */
#define zplayback_flag         0xC0u
#define zaudio_C1              0xC1u
#define zaudio_C2              0xC2u
#define zaudio_C3              0xC3u
#define zaudio_C4              0xC4u
#define zinstrument_lo         0xC5u
#define zinstrument_hi         0xC6u
#define zdec_note_length       0xC7u
#define zdec_note_length_rate  0xC8u
#define ztempo_hi              0xC9u
#define ztempo_lo              0xCAu
#define zglobal_transpose      0xCBu
#define zfade_direction        0xCCu
#define zfade_level            0xCDu
#define zsfx_priority          0xCEu
#define zsfx_channel           0xCFu
#define zsfx_lo                0xD0u
#define zsfx_hi                0xD1u
#define zsfx_global_transpose  0xD2u
#define zsfx_frames            0xD3u
#define zsfx_ads               0xD4u
#define zsfx_ads_remain        0xD5u
#define zsfx_loop              0xD6u
#define zsfx_repeat            0xD7u
#define zsfx_pitch_tune        0xD8u
#define zmusic_queue           0xD9u
#define zsfx_queue_index       0xDAu
#define zsfx_queue_index_undo  0xDBu
#define zsfx_queue             0xDCu

#define achannel_instrument        0x700u
#define astats_adsr_state          0x704u
#define ainvert_vibrato            0x708u
#define achannel_volume_duty_cycle 0x70Cu
#define aadsr_volume               0x710u
#define achannel_pitch_tune        0x714u
#define achannel_pitch_slide       0x718u
#define anote                      0x71Cu
#define afreq_lo                   0x720u
#define afreq_hi                   0x724u
#define amusic_lo                  0x728u
#define amusic_hi                  0x72Cu
#define anote_flags                0x730u
#define achannel_transpose         0x734u
#define anote_length_remain        0x738u
#define anote_ads                  0x73Cu
#define anote_ads_remain           0x740u
#define achannel_loop_counter      0x744u
#define achannel_handle            0x77Cu

/* The driver's tables, at their addresses in bank $16 (mm3.dbg).  MM6's
 * driver has one byte less at $814F and seven more at $8883 (see
 * m3a_is_sound / m3a_note_freq): its jump tables sit a byte lower, its
 * note tables seven higher (docs/MM456_PORT_PLAN.md, R1). */
#define MM6_TABLES         (au->game == 6u ? 7u : 0u)
#define MM6_JUMPS          (au->game == 6u ? 1u : 0u)
#define T_TRIPLET_LENGTH   (0x8915u + MM6_TABLES)
#define T_REGULAR_LENGTH   (0x891Cu + MM6_TABLES)
#define T_OCTAVE           (0x8923u + MM6_TABLES)
#define T_ADR              (0x8933u + MM6_TABLES)
#define T_FREQ_INDEX       (0x8953u + MM6_TABLES)
#define T_NOTE_FREQ        (0x895Bu + MM6_TABLES)
#define T_NO_OF_TRACKS     0x8A40u
#define T_INSTRUMENT_PTRS  0x8A41u
#define T_TRACK_PTRS       0x8A43u

/* The jump tables after each `JSR _audio_cmd_jmp`. */
#define J_SOUND_CMD        (0x81B5u - MM6_JUMPS)
#define J_SFX_CMD          (0x8329u - MM6_JUMPS)
#define J_MUSIC_CMD        (0x84A7u - MM6_JUMPS)
#define J_ADSR             (0x86C7u - MM6_JUMPS)

#define AUDIO_BANK 0x16u            /* $8000: banks $16, $17, then $18 for $C000+ */

static Mm3Audio *au;

#define RAM(a) (au->ram[(a) & 0x7FFu])

/* A read of $8000-$DFFF as the driver sees it (banks $16/$17 mapped, and
 * _read_audio_data's bank $18 for $C000+). */
static uint8_t rom(unsigned addr)
{
    unsigned off = (addr - 0x8000u) & 0x7FFFu;
    if (au->bank[0] != 0u && off < 0x6000u) {      /* MM4-MM6: the banks the game has for them */
        return au->prg[(size_t)au->bank[off >> 13] * 0x2000u + (off & 0x1FFFu)];
    }
    return au->prg[(size_t)AUDIO_BANK * 0x2000u + off];
}

/* `LDA (zp), Y` through a zero-page pointer, with banks $16/$17 mapped. */
static uint8_t ind(unsigned zp, uint8_t y)
{
    unsigned p = (unsigned)RAM(zp) | ((unsigned)RAM(zp + 1u) << 8);
    p = (p + y) & 0xFFFFu;
    if (p >= 0xC000u) { ++au->faults; }            /* the fixed bank: never in the ROM's data */
    return rom(p);
}

static void apu(unsigned addr, uint8_t v)
{
    if (au->apu_n < MM3_AUDIO_MAX_WRITES) {
        au->apu_addr[au->apu_n] = (uint16_t)addr;
        au->apu_val[au->apu_n] = v;
        ++au->apu_n;
    }
}

/* _audio_cmd_jmp's trace: it pops its return address into zaudio_C1/C2 to
 * index the table after the JSR, and jumps through them -- leaving the
 * handler's address there, which later code does not always overwrite. */
static void cmd_jmp(unsigned table, uint8_t index)
{
    RAM(zaudio_C1) = rom(table + 2u * index);
    RAM(zaudio_C2) = rom(table + 2u * index + 1u);
}

/* _fraction255: zaudio_C1:C2 = C1 * C4, by shift and add. */
static void m3a_fraction255(void)
{
    int y, c;
    RAM(zaudio_C2) = 0u;
    for (y = 8; y > 0; --y) {
        c = (RAM(zaudio_C2) >> 7) & 1;                /* ASL C2 */
        RAM(zaudio_C2) = (uint8_t)(RAM(zaudio_C2) << 1);
        {                                             /* ROL C1 */
            int c2 = (RAM(zaudio_C1) >> 7) & 1;
            RAM(zaudio_C1) = (uint8_t)((RAM(zaudio_C1) << 1) | c);
            c = c2;
        }
        if (c) {
            unsigned s = (unsigned)RAM(zaudio_C2) + RAM(zaudio_C4);
            RAM(zaudio_C2) = (uint8_t)s;
            RAM(zaudio_C1) = (uint8_t)(RAM(zaudio_C1) + (s >> 8));
        }
    }
}

/* _read_audio_data: A = hi, Y = lo; returns the byte (Y becomes 0).  C1/C2
 * hold the pointer afterwards, as the callers rely on. */
static uint8_t m3a_read_audio_data(uint8_t hi, uint8_t lo)
{
    RAM(zaudio_C1) = lo;
    RAM(zaudio_C2) = hi;                              /* $C0+: stored -$20, read, restored */
    return rom(((unsigned)hi << 8) | lo);
}

static void m3a_init_channel(uint8_t x)
{
    uint8_t y = (uint8_t)(((x & 3u) ^ 3u) << 2);
    apu(0x4000u + y, (uint8_t)(y == 8u ? 0x00u : 0x30u));
}

static void m3a_handle_channel(uint8_t x, uint8_t y, uint8_t a)
{
    RAM(zaudio_C4) = y;
    apu(0x4000u + (((((unsigned)x & 3u) ^ 3u) << 2) | y), a);
}

static uint8_t m3a_read_sfx_data(void)
{
    uint8_t lo = RAM(zsfx_lo), hi = RAM(zsfx_hi);
    if (++RAM(zsfx_lo) == 0u) { ++RAM(zsfx_hi); }
    return m3a_read_audio_data(hi, lo);
}

static uint8_t m3a_read_music_data(uint8_t x)
{
    uint8_t lo = RAM(amusic_lo + x), hi = RAM(amusic_hi + x);
    if (++RAM(amusic_lo + x) == 0u) { ++RAM(amusic_hi + x); }
    return m3a_read_audio_data(hi, lo);
}

static void m3a_play_rest(uint8_t x)
{
    RAM(astats_adsr_state + x) = (uint8_t)((RAM(astats_adsr_state + x) & 0xF8u) | 0x03u);
}

static void m3a_instrument_done(uint8_t x)
{
    RAM(ainvert_vibrato + x) = 0u;
    RAM(astats_adsr_state + x) &= 0x37u;
}

static void m3a_connect_had_set(uint8_t x)
{
    if (RAM(astats_adsr_state + x) & 0x08u) { m3a_instrument_done(x); }
}

/* _init_adsr (Y is preserved by the caller's copy). */
static void m3a_init_adsr(uint8_t x)
{
    uint8_t y = 0u;
    RAM(astats_adsr_state + x) &= 0xF8u;
    if (x == 0x29u || x == 0x01u) {
        if (x == 0x01u) {
            RAM(zaudio_C1) = RAM(zsfx_frames);
            RAM(zaudio_C4) = RAM(achannel_volume_duty_cycle + x);
            m3a_fraction255();
            y = RAM(zaudio_C1);
        }
        ++y;                                          /* @is_triangle */
        RAM(astats_adsr_state + x) = (uint8_t)(RAM(astats_adsr_state + x) + 2u);
    }
    RAM(aadsr_volume + x) = y;
}

static void m3a_write_freq(uint8_t x, uint8_t hi)
{
    RAM(afreq_hi + x) = hi;
    RAM(afreq_lo + x) = RAM(zaudio_C3);
    if (ind(zinstrument_lo, 4u) & 0x80u) { m3a_instrument_done(x); }
    else                                 { m3a_connect_had_set(x); }
}

static void m3a_handle_freq_index(uint8_t x, uint8_t a)
{
    uint8_t y;
    if (a >= 0x60u) { a = 0x5Fu; }
    RAM(zaudio_C3) = (uint8_t)(a + 1u);
    if (x >= 0x28u) {
        uint8_t note = RAM(anote + x);
        int skip = 0;
        if (note == 0u) {
            skip = 1;
        } else if (note == RAM(zaudio_C3)) {
            if (RAM(anote_flags + x) & 0x80u) { m3a_connect_had_set(x); return; }
            skip = 1;
        } else {
            int carry = note >= RAM(zaudio_C3);       /* CMP zaudio_C3 */
            uint8_t slide = RAM(achannel_pitch_slide + x);
            if (slide == 0u) {
                skip = 1;
            } else {
                slide = carry ? (uint8_t)(slide & 0x7Fu) : (uint8_t)(slide | 0x80u);
                RAM(achannel_pitch_slide + x) = slide;
                RAM(astats_adsr_state + x) |= 0x20u;
                a = RAM(zaudio_C3);
                RAM(zaudio_C3) = note;                /* the slide starts from the old note */
                RAM(anote + x) = a;
            }
        }
        if (skip) {
            RAM(astats_adsr_state + x) &= 0xDFu;
            RAM(anote + x) = RAM(zaudio_C3);
        }
    }
    y = (uint8_t)(RAM(zaudio_C3) << 1);               /* @is_sfx */
    RAM(zaudio_C3) = rom(T_NOTE_FREQ - 2u + y);
    m3a_write_freq(x, rom(T_NOTE_FREQ - 1u + y));
}

static void m3a_read_instrument_pointers(uint8_t y)
{
    unsigned off = (unsigned)(uint8_t)(y - 1u) * 8u;
    unsigned lo = (off & 0xFFu) + rom(T_INSTRUMENT_PTRS + 1u);
    RAM(zaudio_C3) = (uint8_t)(off >> 8);             /* ASL / ROL zaudio_C3, three times */
    RAM(zinstrument_lo) = (uint8_t)lo;
    RAM(zinstrument_hi) = (uint8_t)((off >> 8) + rom(T_INSTRUMENT_PTRS) + (lo >> 8));
}

static void m3a_cmd_instrument(uint8_t x)
{
    uint8_t a = (uint8_t)(RAM(zaudio_C3) + 1u);
    RAM(zaudio_C3) = a;
    if (a == RAM(achannel_instrument + x)) { return; }
    RAM(achannel_instrument + x) = a;
    RAM(astats_adsr_state + x) |= 0x08u;
    m3a_read_instrument_pointers(a);
}

static void m3a_cmd_volume(uint8_t x)
{
    uint8_t a;
    if (x == 0x01u && RAM(zaudio_C3) != 0u) {
        a = RAM(zaudio_C3);
    } else {
        a = (uint8_t)((RAM(achannel_volume_duty_cycle + x) & 0xC0u) | RAM(zaudio_C3) | 0x30u);
    }
    RAM(achannel_volume_duty_cycle + x) = a;
}

static void m3a_cmd_duty_cycle(uint8_t x)
{
    RAM(achannel_volume_duty_cycle + x) =
        (uint8_t)((RAM(achannel_volume_duty_cycle + x) & 0x0Fu) | RAM(zaudio_C3) | 0x30u);
}

static void m3a_cmd_pitch_tune(uint8_t x)  { RAM(achannel_pitch_tune + x) = RAM(zaudio_C3); }
static void m3a_cmd_pitch_slide(uint8_t x) { RAM(achannel_pitch_slide + x) = RAM(zaudio_C3); }

static void m3a_cmd_channel_flags(uint8_t x)
{
    RAM(anote_flags + x) = (uint8_t)((RAM(anote_flags + x) & 0x97u) | RAM(zaudio_C3));
}

/* ---- _init_* and the commands $F0-$F7 ---------------------------------- */

static void m3a_init_channel_pointers_common(void)
{
    uint8_t saved = RAM(zsfx_channel);
    int x;
    for (x = 3; x >= 0; --x) {
        int c = RAM(zsfx_channel) & 1;
        RAM(zsfx_channel) >>= 1;
        if (c) { continue; }
        m3a_init_channel((uint8_t)x);
        if ((RAM(amusic_hi + 0x28u + (unsigned)x) | RAM(amusic_lo + 0x28u + (unsigned)x)) != 0u) {
            RAM(achannel_handle + (unsigned)x) = 0xFFu;
        }
    }
    RAM(zsfx_channel) = saved;
    apu(0x4001u, 0x08u);
    apu(0x4005u, 0x08u);
    apu(0x4015u, 0x0Fu);
}

static void m3a_init_sfx(void)
{
    if (RAM(zsfx_channel) == 0u) { return; }
    RAM(zsfx_channel) ^= 0x0Fu;
    m3a_init_channel_pointers_common();
    RAM(zsfx_channel) = 0u;
}

static void m3a_init_sfx_pointers(void)
{
    RAM(zsfx_priority) = 0u;
    RAM(zsfx_lo) = 0u;
    RAM(zsfx_hi) = 0u;
    RAM(zsfx_repeat) = 0u;
    RAM(zsfx_pitch_tune) = 0u;
    m3a_init_sfx();
}

static void m3a_init_music_pointers(void)
{
    int x;
    for (x = 3; x >= 0; --x) {
        RAM(amusic_hi + 0x28u + (unsigned)x) = 0u;
        RAM(amusic_lo + 0x28u + (unsigned)x) = 0u;
    }
    m3a_init_channel_pointers_common();
}

static void m3a_fade_out(void)
{
    uint8_t y;
    RAM(zplayback_flag) &= 0x0Fu;
    y = RAM(zaudio_C3);
    RAM(zfade_direction) = y;
    if (y != 0u) {
        y = 0xFFu;
        if (RAM(zfade_level) != y) { return; }
        y = 0u;                                       /* INY */
    }
    RAM(zfade_level) = y;
}

static void m3a_is_sound_cmd(uint8_t a, uint8_t y)
{
    RAM(zaudio_C3) = y;
    cmd_jmp(J_SOUND_CMD, (uint8_t)(a & 7u));
    switch (a & 7u) {
    case 0: m3a_init_music_pointers(); m3a_init_sfx_pointers(); break;   /* _init_audio */
    case 1: m3a_init_sfx_pointers(); break;
    case 2: m3a_init_music_pointers(); break;
    case 3:                                                              /* _pause_music */
        RAM(zplayback_flag) |= 0x02u;
        m3a_init_channel_pointers_common();
        break;
    case 4: RAM(zplayback_flag) &= 0xFDu; break;                        /* _play_music */
    case 5: {                                                            /* _fade_in */
        uint8_t c3 = RAM(zaudio_C3);
        RAM(zaudio_C3) = (uint8_t)(c3 << 1);
        if (RAM(zaudio_C3) != 0u) { RAM(zaudio_C3) = (uint8_t)((RAM(zaudio_C3) >> 1) | 0x80u); }
        m3a_fade_out();
        break;
    }
    case 6: m3a_fade_out(); break;
    default: RAM(zsfx_pitch_tune) = (uint8_t)(0u - RAM(zaudio_C3)); break;
    }
}

/* ---- starting a track --------------------------------------------------- */

static void m3a_is_music(void)
{
    int x;
    RAM(ztempo_hi) = 0x01u;
    RAM(ztempo_lo) = 0x99u;
    RAM(zdec_note_length_rate) = 0u;
    RAM(zglobal_transpose) = 0u;
    RAM(zfade_direction) = 0u;
    RAM(zfade_level) = 0u;
    for (x = 0x53; x >= 0; --x) { RAM(amusic_lo + (unsigned)x) = 0u; }
    for (x = 3; x >= 0; --x) {
        uint8_t v;
        if (++RAM(zaudio_C1) == 0u) { ++RAM(zaudio_C2); }
        v = m3a_read_audio_data(RAM(zaudio_C2), RAM(zaudio_C1));
        RAM(amusic_hi + 0x28u + (unsigned)x) = v;
        if (++RAM(zaudio_C1) == 0u) { ++RAM(zaudio_C2); }
        v = m3a_read_audio_data(RAM(zaudio_C2), RAM(zaudio_C1));
        RAM(amusic_lo + 0x28u + (unsigned)x) = v;
    }
    m3a_init_channel_pointers_common();
}

/* _read_track_pointers: A is the id (below no_of_track_pointers). */
static void m3a_read_track_pointers(uint8_t a)
{
    uint8_t x = (uint8_t)(a << 1);
    uint8_t lo = rom(T_TRACK_PTRS + 1u + x), hi = rom(T_TRACK_PTRS + x);
    uint8_t v, prio;
    int y;
    if ((lo | hi) == 0u) { return; }
    v = m3a_read_audio_data(hi, lo);
    if (v == 0u) { m3a_is_music(); return; }
    ++x;                                              /* INX */
    RAM(zaudio_C4) = v;
    prio = (uint8_t)(v & 0x7Fu);
    if (prio < RAM(zsfx_priority)) { return; }
    {
        int equal = prio == RAM(zsfx_priority);      /* the CMP's Z, for the BNE */
        RAM(zsfx_priority) = prio;
        if (equal && (RAM(zsfx_loop) & 0x80u) && !(RAM(zaudio_C4) & 0x80u)) {
            RAM(zsfx_repeat) = 0u;
        }
    }
    RAM(zsfx_loop) = 0u;                              /* STY; ASL C4; ROR zsfx_loop */
    RAM(zsfx_loop) = (uint8_t)(RAM(zaudio_C4) & 0x80u);
    RAM(zaudio_C4) = (uint8_t)(RAM(zaudio_C4) << 1);
    if (RAM(zsfx_loop) & 0x80u) { RAM(zsfx_repeat) = x; }
    if (au->game == 6u) {                             /* MM6 ($34814F): the pointer's hi in X, C2 left */
        uint8_t hi = RAM(zaudio_C2);
        if (++RAM(zaudio_C1) == 0u) { ++hi; }
        RAM(zsfx_lo) = RAM(zaudio_C1);
        RAM(zsfx_hi) = hi;
    } else {
        if (++RAM(zaudio_C1) == 0u) { ++RAM(zaudio_C2); }
        RAM(zsfx_lo) = RAM(zaudio_C1);
        RAM(zsfx_hi) = RAM(zaudio_C2);
    }
    RAM(zsfx_global_transpose) = 0u;
    RAM(zsfx_frames) = 0u;
    RAM(zsfx_ads) = 0u;
    RAM(zsfx_ads_remain) = 0u;
    for (y = 0x27; y >= 0; --y) { RAM(achannel_instrument + (unsigned)y) = 0u; }
}

static void m3a_branch_audio_track_queue(uint8_t a, uint8_t y)
{
    uint8_t n;
    if (a >= 0xF0u) { m3a_is_sound_cmd(a, y); return; }
    n = rom(T_NO_OF_TRACKS);
    while (a >= n) { a = (uint8_t)(a - n); }
    m3a_read_track_pointers(a);
}

void mm3_audio_track_queue(Mm3Audio *a, uint8_t id, uint8_t y)
{
    au = a;
    ++RAM(zplayback_flag);
    m3a_branch_audio_track_queue(id, y);
    --RAM(zplayback_flag);
}

/* ---- SFX data ------------------------------------------------------------ */

static void m3a_handle_sfx_data(void)
{
    for (;;) {
        uint8_t b = m3a_read_sfx_data();
        RAM(zaudio_C4) = b;
        if (b & 0x80u) {                              /* the SFX ends */
            RAM(zsfx_priority) = 0u;
            if (RAM(zsfx_repeat) & 1u) {
                m3a_read_track_pointers((uint8_t)(RAM(zsfx_repeat) >> 1));
                continue;
            }
            m3a_init_sfx_pointers();
            return;
        }
        {
            int c = RAM(zaudio_C4) & 1;               /* ASL then LSR C4: bit 0 */
            RAM(zaudio_C4) = (uint8_t)((uint8_t)(RAM(zaudio_C4) << 1) >> 1);
            RAM(zaudio_C4) >>= 1;
            if (c) {
                uint8_t cnt = (uint8_t)(m3a_read_sfx_data() << 1);
                int jump = 1;
                if (cnt != 0u) {
                    int bit7 = (RAM(zsfx_loop) >> 7) & 1;
                    RAM(zsfx_loop) = (uint8_t)(RAM(zsfx_loop) << 1);
                    if (cnt == RAM(zsfx_loop)) {      /* @set_loop_count */
                        unsigned s;
                        RAM(zsfx_loop) = (uint8_t)(bit7 << 7);
                        s = (unsigned)RAM(zsfx_lo) + 2u;
                        RAM(zsfx_lo) = (uint8_t)s;
                        if (s > 0xFFu) { ++RAM(zsfx_hi); }
                        jump = 0;
                    } else {
                        RAM(zsfx_loop) = (uint8_t)((RAM(zsfx_loop) >> 1) | (bit7 << 7));
                        ++RAM(zsfx_loop);
                    }
                }
                if (jump) {                           /* @loop_z */
                    uint8_t hi = m3a_read_sfx_data();
                    uint8_t lo = m3a_read_sfx_data();
                    RAM(zsfx_lo) = lo;
                    RAM(zsfx_hi) = hi;
                    if (lo != 0u) { continue; }
                    ++au->faults;                     /* falls into @set_loop_count with a stray PLP */
                    return;
                }
            }
        }
        if (RAM(zaudio_C4) & 1u) { RAM(zsfx_ads) = m3a_read_sfx_data(); }       /* @check_sfx_ads */
        RAM(zaudio_C4) >>= 1;
        if (RAM(zaudio_C4) & 1u) { RAM(zsfx_global_transpose) = m3a_read_sfx_data(); }
        RAM(zaudio_C4) >>= 1;
        {                                             /* @done */
            uint8_t frames = m3a_read_sfx_data(), mask;
            RAM(zsfx_frames) = frames;
            RAM(zaudio_C1) = frames;
            RAM(zaudio_C4) = RAM(zsfx_ads);
            m3a_fraction255();
            RAM(zsfx_ads_remain) = (uint8_t)(RAM(zaudio_C1) + 1u);
            ++RAM(zplayback_flag);
            mask = m3a_read_sfx_data();
            if ((uint8_t)(mask ^ RAM(zsfx_channel)) != 0u) {
                RAM(zsfx_channel) = (uint8_t)(mask ^ RAM(zsfx_channel));
                m3a_init_sfx();
            }
            RAM(zsfx_channel) = mask;
        }
        return;
    }
}

static void m3a_is_sfx(void)
{
    if (RAM(zsfx_frames) == 0u) { m3a_handle_sfx_data(); return; }
    --RAM(zsfx_frames);
    --RAM(zsfx_ads_remain);
}

/* ---- _handle_adsr: the envelope, the volume and the frequency out ------- */

static void m3a_handle_adsr(uint8_t x)
{
    uint8_t a, y;
    RAM(zaudio_C4) = RAM(aadsr_volume + x);
    cmd_jmp(J_ADSR, (uint8_t)(RAM(astats_adsr_state + x) & 7u));
    switch (RAM(astats_adsr_state + x) & 7u) {
    case 0: {                                         /* @adsr_attack */
        unsigned s = (unsigned)RAM(zaudio_C4) + rom(T_ADR + ind(zinstrument_lo, 0u));
        if (s > 0xFFu || (uint8_t)s >= 0xF0u) {
            a = 0xF0u;
            ++RAM(astats_adsr_state + x);
        } else {
            a = (uint8_t)s;
        }
        RAM(aadsr_volume + x) = a;
        break;
    }
    case 1: {                                         /* @adsr_decay */
        uint8_t rate = ind(zinstrument_lo, 1u);
        int done = 1;
        if (rate != 0u) {
            uint8_t sub = rom(T_ADR + rate);
            if (RAM(zaudio_C4) >= sub) {
                a = (uint8_t)(RAM(zaudio_C4) - sub);
                if (a >= ind(zinstrument_lo, 2u)) {
                    RAM(aadsr_volume + x) = a;
                    done = 0;
                }
            }
        }
        if (done) {
            a = ind(zinstrument_lo, 2u);
            ++RAM(astats_adsr_state + x);
            RAM(aadsr_volume + x) = a;
        }
        break;
    }
    case 2:                                           /* @adsr_sustain */
        break;
    case 3: {                                         /* @adsr_release */
        if ((x & 3u) == 1u) {
            ++RAM(astats_adsr_state + x);
            RAM(aadsr_volume + x) = 0u;
        } else {
            uint8_t rate = ind(zinstrument_lo, 3u);
            if (rate != 0u) {
                uint8_t sub = rom(T_ADR + rate);
                if (RAM(zaudio_C4) >= sub) {
                    RAM(aadsr_volume + x) = (uint8_t)(RAM(zaudio_C4) - sub);
                } else {
                    ++RAM(astats_adsr_state + x);
                    RAM(aadsr_volume + x) = 0u;
                }
            }
        }
        break;
    }
    case 4:                                           /* @adsr_nothing */
        return;
    default:
        ++au->faults;                                 /* the table has five entries */
        return;
    }

    /* @adsr_sustain: the volume written. */
    if (x >= 0x28u && (RAM(zsfx_channel) & 0x80u)) { goto not_replace; }
    {
        int sfx_triangle = 0, to_not_max = 0;
        if (x >= 0x28u) {
            a = RAM(zfade_level);
            if (!(RAM(zfade_direction) & 0x80u)) { a ^= 0xFFu; }
            if (a != 0xFFu) { to_not_max = 1; }
        }
        if (to_not_max) {                             /* @not_max */
            if (x == 0x29u) {
                RAM(zaudio_C4) = a;
                RAM(zaudio_C1) = RAM(anote_ads_remain + x);
                m3a_fraction255();
                a = RAM(zaudio_C1);
                if (a == 0u) { goto not_mute; }
                sfx_triangle = 1;
            } else if (a < RAM(aadsr_volume + x)) {
                goto not_adsr_volume;
            } else {
                a = RAM(aadsr_volume + x);
                goto not_adsr_volume;
            }
        } else if ((x & 3u) == 1u) {                  /* @is_sfx */
            sfx_triangle = 1;
        } else {
            a = RAM(aadsr_volume + x);                /* @not_sfx_triangle */
            goto not_adsr_volume;
        }
        if (sfx_triangle) {                           /* @is_sfx_triangle */
            a = RAM(aadsr_volume + x);
            if (a != 0u) { a = 0xFFu; }
            goto not_mute;
        }
    }
not_adsr_volume:
    RAM(zaudio_C3) = (uint8_t)((a >> 4) ^ 0x0Fu);
    {
        uint8_t vib = ind(zinstrument_lo, 6u);
        if (vib >= 0x05u) {
            RAM(zaudio_C4) = vib;
            a = RAM(ainvert_vibrato + x);
            if (RAM(astats_adsr_state + x) & 0x40u) { a ^= 0xFFu; }
            if (a != 0u) {
                RAM(zaudio_C1) = a;
                m3a_fraction255();
                a = (uint8_t)(RAM(zaudio_C1) >> 2);
                if (a >= 0x10u) { goto mute; }
                if (a >= RAM(zaudio_C3)) { RAM(zaudio_C3) = a; }
            }
        }
    }
    RAM(zaudio_C4) = 0x10u;                           /* @skip_volume_vibrato_handle */
    a = (uint8_t)(RAM(achannel_volume_duty_cycle + x) - RAM(zaudio_C3));
    if (a & 0x10u) { goto not_mute; }
mute:
    a = (uint8_t)(RAM(achannel_volume_duty_cycle + x) & 0xF0u);
not_mute:
    m3a_handle_channel(x, 0u, a);

    /* The frequency: vibrato, the SFX pitch tune, the octave shift. */
    {
        int regular = 1;
        if (!(RAM(achannel_handle + (x & 3u)) & 0x80u)) {
            uint8_t pv = ind(zinstrument_lo, 5u);
            if (pv != 0u) {
                RAM(zaudio_C4) = pv;
                a = RAM(ainvert_vibrato + x);
                if (RAM(astats_adsr_state + x) & 0x40u) { a ^= 0xFFu; }
                if (a != 0u) {
                    unsigned v16;
                    RAM(zaudio_C1) = a;
                    m3a_fraction255();
                    /* LSR A / ROR C2, four times: {C1, C2} >> 4. */
                    v16 = (((unsigned)RAM(zaudio_C1) << 8) | RAM(zaudio_C2)) >> 4;
                    RAM(zaudio_C2) = (uint8_t)v16;
                    y = (uint8_t)(v16 >> 8);
                    if ((y | RAM(zaudio_C2)) != 0u) {
                        uint8_t hi = 0u;
                        int down = (RAM(astats_adsr_state + x) & 0x80u) != 0u;
                        if (!down) {
                            unsigned s = (unsigned)RAM(zaudio_C2) + RAM(afreq_lo + x);
                            RAM(zaudio_C2) = (uint8_t)s;
                            hi = (uint8_t)(y + RAM(afreq_hi + x) + (s >> 8));
                            /* ADC / BNE @up: a $00 high byte falls into
                             * @pitch_top_to_bottom with C2 already summed. */
                            if (hi == 0u) { down = 1; }
                        }
                        if (down) {                    /* @pitch_top_to_bottom */
                            unsigned d = (unsigned)RAM(afreq_lo + x) - RAM(zaudio_C2);
                            RAM(zaudio_C1) = y;
                            RAM(zaudio_C2) = (uint8_t)d;
                            hi = (uint8_t)(RAM(afreq_hi + x) - y - ((d >> 8) & 1u));
                        }
                        y = hi;
                        if (y != 0u) { regular = 0; }  /* @up: TAY / BNE @common */
                    }
                }
            }
        }
        if (regular) {                                /* @do_regular_freq */
            RAM(zaudio_C2) = RAM(afreq_lo + x);
            y = RAM(afreq_hi + x);
        }
    }
    if (x < 0x28u && (RAM(zsfx_loop) & 0x80u) && RAM(zsfx_pitch_tune) != 0u) {
        uint8_t lo = RAM(zaudio_C2);
        unsigned s;
        RAM(zaudio_C4) = RAM(zsfx_pitch_tune);
        RAM(zaudio_C1) = y;
        m3a_fraction255();
        s = (unsigned)lo + RAM(zaudio_C2);
        RAM(zaudio_C2) = (uint8_t)s;
        y = (uint8_t)(RAM(zaudio_C1) + (s >> 8));
    }
    if ((x & 3u) == 0u) {                             /* noise */
        RAM(zaudio_C2) = (uint8_t)((y & 0x0Fu) | ind(zinstrument_lo, 7u));
        RAM(zaudio_C1) = 0u;
    } else {
        uint8_t oct;
        a = y;
        y = 8u;
        do { --y; } while (a < rom(T_FREQ_INDEX + y));
        RAM(zaudio_C1) = a;
        y = (uint8_t)(y + RAM(zaudio_C1));
        RAM(zaudio_C1) = (uint8_t)((y & 7u) + 7u);
        oct = (uint8_t)((y & 0x38u) ^ 0x38u);
        while (oct != 0u) {                           /* LSR C1 / ROR C2 per octave below 7 */
            int c = RAM(zaudio_C1) & 1;
            RAM(zaudio_C1) >>= 1;
            RAM(zaudio_C2) = (uint8_t)((RAM(zaudio_C2) >> 1) | (c << 7));
            oct = (uint8_t)(oct - 8u);
        }
        {
            uint8_t tune = RAM(achannel_pitch_tune + x);
            if (tune != 0u) {
                unsigned s = (unsigned)RAM(zaudio_C2) + tune;
                RAM(zaudio_C2) = (uint8_t)s;
                RAM(zaudio_C1) = (uint8_t)(RAM(zaudio_C1) + ((tune & 0x80u) ? 0xFFu : 0u) + (s >> 8));
                if (au->game == 6u && (RAM(zaudio_C2) | RAM(zaudio_C1)) == 0u) { ++RAM(zaudio_C2); }   /* MM6 $348883 */
            }
        }
    }
    m3a_handle_channel(x, 2u, RAM(zaudio_C2));        /* @done */
    if (RAM(zaudio_C1) != RAM(achannel_handle + (x & 3u))) {
        RAM(achannel_handle + (x & 3u)) = RAM(zaudio_C1);
        m3a_handle_channel(x, 3u, (uint8_t)(RAM(zaudio_C1) | 0x08u));
    }

not_replace:
    if (RAM(astats_adsr_state + x) & 0x20u) {
        uint8_t slide = RAM(achannel_pitch_slide + x);
        if (slide != 0u) {
            int neg = (slide >> 7) & 1;               /* the ASL's carry, PHP'd */
            uint8_t d = (uint8_t)(slide << 1), sy = 0u;
            unsigned s, t, lo_t, hi_t;
            int c, reached;
            if (neg) { d = (uint8_t)(~d + 1u); sy = 0xFFu; }
            s = (unsigned)RAM(afreq_lo + x) + d;
            RAM(afreq_lo + x) = (uint8_t)s;
            RAM(afreq_hi + x) = (uint8_t)(RAM(afreq_hi + x) + sy + (s >> 8));
            t = (unsigned)(uint8_t)(RAM(anote + x) << 1);
            lo_t = rom(T_NOTE_FREQ - 2u + t);
            hi_t = rom(T_NOTE_FREQ - 1u + t);
            /* SEC / SBC lo / SBC hi: carry = (freq & $3FFF) >= target. */
            c = ((unsigned)RAM(afreq_lo + x) >= lo_t) ? 1 : 0;
            c = ((unsigned)(RAM(afreq_hi + x) & 0x3Fu) >= hi_t + (unsigned)(1 - c)) ? 1 : 0;
            /* LDA #$FF / ADC #0 / PLP / ADC #0 */
            {
                unsigned r1 = 0xFFu + (unsigned)c;
                unsigned r2 = (r1 & 0xFFu) + (unsigned)neg;
                reached = (r2 & 0xFFu) == 0u;
            }
            if (!reached || x == 0u) { goto skip; }
            RAM(afreq_lo + x) = (uint8_t)lo_t;
            RAM(afreq_hi + x) = (uint8_t)hi_t;
        }
        RAM(astats_adsr_state + x) &= 0xDFu;           /* @no_pitch_slide */
    }
skip:
    {
        uint8_t rate = (uint8_t)(ind(zinstrument_lo, 4u) & 0x7Fu);
        if (rate != 0u) {
            unsigned s = (unsigned)rate + RAM(ainvert_vibrato + x);
            RAM(ainvert_vibrato + x) = (uint8_t)s;
            if (s > 0xFFu) { RAM(astats_adsr_state + x) = (uint8_t)(RAM(astats_adsr_state + x) + 0x40u); }
        }
    }
}

/* ---- the channels ---------------------------------------------------------- */

static void m3a_sfx_cmd_done(uint8_t x)
{
    uint8_t y = m3a_read_sfx_data();
    if (y == 0u) {
        RAM(aadsr_volume + x) = 0u;
        RAM(astats_adsr_state + x) = (uint8_t)((RAM(astats_adsr_state + x) & 0xF8u) | 0x04u);
        m3a_init_channel(x);
        return;
    }
    RAM(astats_adsr_state + x) |= 0x20u;
    RAM(anote + x) = (RAM(achannel_pitch_slide + x) & 0x80u) ? 0x54u : 0x0Au;
    if (y & 0x80u) {
        if (x == 0x01u) { m3a_init_adsr(x); }
        m3a_connect_had_set(x);
        return;
    }
    m3a_init_adsr(x);                                 /* @next_sfx_note */
    RAM(achannel_handle + x) = 0xFFu;
    --y;
    if (x == 0u) {
        RAM(zaudio_C3) = 0u;
        m3a_write_freq(x, (uint8_t)(y ^ 0x0Fu));
        return;
    }
    m3a_handle_freq_index(x, (uint8_t)(y + RAM(zsfx_global_transpose)));
}

static void m3a_handle_sfx_channel(uint8_t x)
{
    uint8_t y = RAM(achannel_instrument + x);
    if (y != 0u) { m3a_read_instrument_pointers(y); }
    if (!(RAM(zplayback_flag) & 1u)) {
        m3a_handle_adsr(x);
        if (RAM(zsfx_frames) == 0u) { return; }
        if (x == 0x01u) {
            if (--RAM(aadsr_volume + x) != 0u) { return; }
        } else if (RAM(zsfx_ads_remain) != 0u) {
            return;
        }
        if (!(RAM(astats_adsr_state + x) & 0x04u)) { m3a_play_rest(x); }
        return;
    }
    {                                                 /* @handle_sfx */
        uint8_t mask;
        RAM(zaudio_C4) = 0u;
        mask = m3a_read_sfx_data();
        for (;;) {
            int bit = mask & 1;
            mask >>= 1;
            if (bit) {
                RAM(zaudio_C3) = m3a_read_sfx_data();
                cmd_jmp(J_SFX_CMD, RAM(zaudio_C4));
                switch (RAM(zaudio_C4)) {
                case 0: m3a_cmd_instrument(x); break;
                case 1: m3a_cmd_duty_cycle(x); break;
                case 2: m3a_cmd_volume(x); break;
                case 3: m3a_cmd_pitch_slide(x); break;
                case 4: m3a_cmd_pitch_tune(x); break;
                default: ++au->faults; break;
                }
            }
            if (mask == 0u) { break; }
            ++RAM(zaudio_C4);
        }
        m3a_sfx_cmd_done(x);
    }
}

/* The loop/break commands: returns 1 if the channel's data pointer moved. */
static void m3a_set_cmd_loop_pointers(uint8_t x, uint8_t which)
{
    uint8_t y = (uint8_t)(x + which);
    uint8_t a;
    RAM(zaudio_C2) = which;
    if (RAM(zaudio_C4) < 0x12u) {                     /* a loop */
        a = RAM(achannel_loop_counter + y);
        if (a == 0u) { a = RAM(zaudio_C3); }          /* SBC #1 borrowed: start the count */
        else         { a = (uint8_t)(a - 1u); }
        RAM(achannel_loop_counter + y) = a;
        if (a == 0u) { goto skip_2bytes; }
    } else {                                          /* a break */
        a = (uint8_t)(RAM(achannel_loop_counter + y) - 1u);
        if (a != 0u) { goto skip_2bytes; }
        RAM(achannel_loop_counter + y) = a;
        m3a_cmd_channel_flags(x);
    }
    RAM(zaudio_C3) = m3a_read_music_data(x);          /* @read_2bytes */
    RAM(amusic_lo + x) = m3a_read_music_data(x);      /* _cmd_music_jump */
    RAM(amusic_hi + x) = RAM(zaudio_C3);
    return;
skip_2bytes:
    {
        unsigned s = (unsigned)RAM(amusic_lo + x) + 2u;
        RAM(amusic_lo + x) = (uint8_t)s;
        if (s > 0xFFu) { ++RAM(amusic_hi + x); }
    }
}

/* _music_cmd: returns 1 for _cmd_music_end, which (PLA PLA) returns from
 * _handle_music itself. */
static int m3a_music_cmd(uint8_t x, uint8_t a)
{
    if (a >= 0x04u) {
        RAM(zaudio_C4) = a;
        RAM(zaudio_C3) = m3a_read_music_data(x);
    }
    cmd_jmp(J_MUSIC_CMD, a);
    switch (a) {
    case 0x00: RAM(anote_flags + x) ^= 0x20u; break;                         /* triplet */
    case 0x01: RAM(anote_flags + x) ^= 0x40u; break;                         /* connect */
    case 0x02: RAM(anote_flags + x) |= 0x10u; break;                         /* dotted */
    case 0x03: RAM(anote_flags + x) ^= 0x08u; break;                         /* octave jump */
    case 0x04: m3a_cmd_channel_flags(x); break;
    case 0x05:                                                               /* tempo */
        RAM(zdec_note_length_rate) = 0u;
        RAM(ztempo_lo) = m3a_read_music_data(x);
        RAM(ztempo_hi) = RAM(zaudio_C3);
        break;
    case 0x06: RAM(anote_ads + x) = RAM(zaudio_C3); break;
    case 0x07: m3a_cmd_volume(x); break;
    case 0x08: m3a_cmd_instrument(x); break;
    case 0x09:                                                               /* octave */
        RAM(anote_flags + x) = (uint8_t)((RAM(anote_flags + x) & 0xF8u) | RAM(zaudio_C3));
        break;
    case 0x0A: RAM(zglobal_transpose) = RAM(zaudio_C3); break;
    case 0x0B: RAM(achannel_transpose + x) = RAM(zaudio_C3); break;
    case 0x0C: m3a_cmd_pitch_tune(x); break;
    case 0x0D: m3a_cmd_pitch_slide(x); break;
    case 0x0E: case 0x12: m3a_set_cmd_loop_pointers(x, 0x00u); break;
    case 0x0F: case 0x13: m3a_set_cmd_loop_pointers(x, 0x04u); break;
    case 0x10: case 0x14: m3a_set_cmd_loop_pointers(x, 0x08u); break;
    case 0x11: case 0x15: m3a_set_cmd_loop_pointers(x, 0x0Cu); break;
    case 0x16:                                                               /* jump */
        RAM(amusic_lo + x) = m3a_read_music_data(x);
        RAM(amusic_hi + x) = RAM(zaudio_C3);
        break;
    case 0x17:                                                               /* end */
        RAM(amusic_lo + x) = 0u;
        RAM(amusic_hi + x) = 0u;
        if (!(RAM(zsfx_channel) & 0x80u)) { m3a_init_channel(x); }
        return 1;
    case 0x18: m3a_cmd_duty_cycle(x); break;
    default: ++au->faults; break;                     /* $19-$1F: past the table */
    }
    return 0;
}

static void m3a_play_note_done(uint8_t x)
{
    uint8_t a, y, n;
    for (;;) {
        a = m3a_read_music_data(x);
        if (a >= 0x20u) { break; }
        if (m3a_music_cmd(x, a)) { return; }
    }
    /* _is_note: length (bits 5-7), then the note (bits 0-4). */
    y = (uint8_t)((a >> 5) - 1u);
    {
        uint8_t f = RAM(anote_flags + x), len;
        if (f & 0x20u) {
            len = rom(T_TRIPLET_LENGTH + y);
        } else {
            len = rom(T_REGULAR_LENGTH + y);
            if (f & 0x10u) {                          /* dotted */
                RAM(zaudio_C3) = len;
                RAM(anote_flags + x) = (uint8_t)(f & 0xEFu);
                len = (uint8_t)((len >> 1) + len);
            }
        }
        y = (uint8_t)(len + RAM(anote_length_remain + x));
        RAM(anote_length_remain + x) = y;
    }
    n = (uint8_t)(a & 0x1Fu);
    if (n == 0u) {
        m3a_play_rest(x);
        RAM(anote_ads_remain + x) = 0xFFu;            /* @max_ads */
        return;
    }
    RAM(zaudio_C4) = y;
    RAM(zaudio_C1) = RAM(anote_ads + x);
    m3a_fraction255();
    RAM(anote_ads_remain + x) = RAM(zaudio_C1) ? RAM(zaudio_C1) : 1u;
    y = (uint8_t)(n - 1u);
    if (RAM(anote_flags + x) & 0x80u) {               /* connected to the last note */
        if (RAM(achannel_pitch_slide + x) == 0u) {
            m3a_connect_had_set(x);
            goto connect_switch;
        }
    } else {
        m3a_init_adsr(x);
        if (!(RAM(zsfx_channel) & 0x80u)) {
            RAM(zaudio_C3) = y;                       /* STY / LDY zaudio_C3 around the store */
            RAM(achannel_handle + (x & 3u)) = 0xFFu;
        }
    }
    if ((x & 3u) == 0u) {                             /* @freq_handling: noise */
        RAM(zaudio_C3) = 0u;
        m3a_write_freq(x, (uint8_t)((y & 0x0Fu) ^ 0x0Fu));
    } else {
        uint8_t o = rom(T_OCTAVE + (RAM(anote_flags + x) & 0x0Fu));
        RAM(zaudio_C3) = y;
        m3a_handle_freq_index(x, (uint8_t)(o + y + RAM(zglobal_transpose) + RAM(achannel_transpose + x)));
    }
connect_switch:
    {
        uint8_t f = RAM(anote_flags + x);
        RAM(zaudio_C4) = (uint8_t)((f & 0x40u) << 1);
        f = (uint8_t)((f & 0x7Fu) | ((f & 0x40u) << 1));
        RAM(anote_flags + x) = f;
        if (f & 0x80u) { RAM(anote_ads_remain + x) = 0xFFu; }
    }
}

static void m3a_handle_music(uint8_t ch)
{
    uint8_t x = (uint8_t)(ch | 0x28u);
    uint8_t y;
    if ((RAM(amusic_lo + x) | RAM(amusic_hi + x)) == 0u) { return; }
    if (RAM(anote_length_remain + x) == 0u) { m3a_play_note_done(x); return; }
    y = RAM(achannel_instrument + x);
    if (y != 0u) {
        m3a_read_instrument_pointers(y);
        m3a_handle_adsr(x);
    }
    {
        unsigned r = (unsigned)RAM(anote_ads_remain + x) - RAM(zdec_note_length);
        RAM(anote_ads_remain + x) = (uint8_t)r;
        if ((uint8_t)r == 0u || r > 0xFFu) { m3a_play_rest(x); }
    }
    {
        unsigned r = (unsigned)RAM(anote_length_remain + x) - RAM(zdec_note_length);
        RAM(anote_length_remain + x) = (uint8_t)r;
        if ((uint8_t)r == 0u || r > 0xFFu) { m3a_play_note_done(x); }
    }
}

void mm3_audio_process(Mm3Audio *a)
{
    int x;
    au = a;
    if (RAM(zplayback_flag) & 1u) { return; }
    if ((RAM(zsfx_lo) | RAM(zsfx_hi)) != 0u) { m3a_is_sfx(); }
    {
        unsigned s = (unsigned)RAM(ztempo_lo) + RAM(zdec_note_length_rate);
        RAM(zdec_note_length_rate) = (uint8_t)s;
        RAM(zdec_note_length) = (uint8_t)(RAM(ztempo_hi) + (s >> 8));
    }
    {
        uint8_t saved = RAM(zsfx_channel);
        for (x = 3; x >= 0; --x) {
            int c = RAM(zsfx_channel) & 1;
            RAM(zsfx_channel) >>= 1;
            if (c) {
                RAM(zsfx_channel) |= 0x80u;
                m3a_handle_sfx_channel((uint8_t)x);
            }
            if (!(RAM(zplayback_flag) & 0x02u)) { m3a_handle_music((uint8_t)x); }
        }
        RAM(zsfx_channel) = saved;
    }
    RAM(zplayback_flag) = (uint8_t)(RAM(zplayback_flag) & 0xFEu);   /* LSR / ASL */
    {
        uint8_t fd = (uint8_t)(RAM(zfade_direction) & 0x7Fu);
        if (fd != 0u) {
            unsigned v = (unsigned)fd << 4;           /* {C1, A} */
            unsigned s = (v & 0xFFu) + RAM(zplayback_flag);
            RAM(zaudio_C1) = (uint8_t)(v >> 8);
            RAM(zplayback_flag) = (uint8_t)s;
            s = (unsigned)RAM(zaudio_C1) + RAM(zfade_level) + (s >> 8);
            if (s > 0xFFu) {
                RAM(zfade_direction) &= 0x80u;
                RAM(zfade_level) = 0xFFu;
            } else {
                RAM(zfade_level) = (uint8_t)s;
            }
        }
    }
}

void mm3_audio_sfx_queue(Mm3Audio *a, uint8_t id)
{
    uint8_t x;
    au = a;
    x = RAM(zsfx_queue_index);
    if (RAM(zsfx_queue + x) == 0x88u) {
        RAM(zsfx_queue + x) = id;
        RAM(zsfx_queue_index) = (uint8_t)((x + 1u) & 7u);
    }
}

void mm3_audio_music_queue(Mm3Audio *a, uint8_t id)
{
    au = a;
    RAM(zmusic_queue) = id;
    mm3_audio_sfx_queue(a, id);
}

void mm3_audio_nmi(Mm3Audio *a, uint8_t y)
{
    au = a;
    for (;;) {
        uint8_t x = RAM(zsfx_queue_index_undo), id = RAM(zsfx_queue + x);
        if (id == 0x88u) { break; }
        RAM(zsfx_queue + x) = 0x88u;
        RAM(zsfx_queue_index_undo) = (uint8_t)((x + 1u) & 7u);
        /* MM4's drain ($3FFF74) sets Y = $14 for the fade command itself. */
        mm3_audio_track_queue(a, id, (a->fade_y != 0u && id == 0xF6u) ? a->fade_y : y);
        au = a;
    }
    mm3_audio_process(a);
}

/* MM6's queue ($3EC8B2 / $3EC8C1): a 16-entry ring at $B0 (write index
 * $D9, read index $DB, $DA the caller's X), drained one id a frame. */
void mm3_audio_queue16(Mm3Audio *a, uint8_t id, uint8_t x)
{
    uint8_t w;
    au = a;
    RAM(0xDAu) = x;
    w = RAM(0xD9u);
    RAM(0xB0u + w) = id;
    RAM(0xD9u) = (uint8_t)((w + 1u) & 0x0Fu);
}

void mm3_audio_nmi16(Mm3Audio *a, uint8_t y)
{
    au = a;
    if (RAM(0xDBu) != RAM(0xD9u)) {
        mm3_audio_track_queue(a, RAM(0xB0u + RAM(0xDBu)), y);
        au = a;
        RAM(0xDBu) = (uint8_t)((RAM(0xDBu) + 1u) & 0x0Fu);
    }
    mm3_audio_process(a);
}

void mm3_audio_layout(Mm3Audio *a, int game)
{
    static const uint8_t k_banks[7][3] = {
        [4] = { 0x1Eu, 0x1Fu, 0x1Du },          /* $3FFF5C; _read_audio_data's $C000+ is bank $1D */
        [5] = { 0x18u, 0x19u, 0x1Au },
        [6] = { 0x34u, 0x35u, 0x36u },
    };
    a->game = (uint8_t)(game >= 4 && game <= 6 ? game : 3);
    if (game < 4 || game > 6) { a->bank[0] = 0u; a->fade_y = 0u; return; }
    memcpy(a->bank, k_banks[game], 3);
    a->fade_y = (uint8_t)(game == 4 ? 0x14u : 0u);    /* MM5's drain ($1FFF84) passes the caller's Y, as MM3's */
}

void mm3_audio_init_ram(Mm3Audio *a)
{
    unsigned i;
    au = a;
    for (i = 0u; i < 8u; ++i) { RAM(zsfx_queue + i) = 0x88u; }
}
