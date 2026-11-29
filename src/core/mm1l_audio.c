/* mm1l_audio.c -- MM1's sound driver for the lift.  See mm1l_audio.h;
 * transcribed from bank 4 with the lsmmega disassembly's names, cited by
 * bank:address. */
#include "core/mm1l_audio.h"

#include <string.h>


#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))

#define ZHEADER   0xE0u     /* zaudio_header: music priority (low nibble), sfx's (high) */
#define ZSFXCH    0xE1u     /* zsfx_channel */
#define ZTRACK    0xE2u     /* ztrack_pointers, 2 bytes */
#define ZFLAG     0xE4u     /* zplayback_flag */
#define ZE5       0xE5u
#define ZSFXAPU   0xE6u     /* zsfx_apu_register_index */
#define ZMULTI    0xE7u     /* zmusic_playmultispeed */
#define ZFADE     0xE8u     /* zfade_in_out_rate */
#define ZFADELVL  0xE9u
#define ZFRAME    0xEAu     /* zaudio_frame */
#define ZRAMPTR   0xECu     /* zaudio_ram_pointers (lo; hi $ED = 5) */
#define ZUNDO     0xEFu     /* zundo_sfx_channel */
#define ZSFXPTR   0xF0u     /* zsfx_pointers, 2 bytes */
#define ZSFXFRAME 0xF2u
#define ZSFXLOOP  0xF3u
#define AUDIO_RAM 0x0500u
#define Z_PAUSE_ADDR 0x41u   /* zpause */
#define MOD_PTRS  0x057Cu   /* amodulation_pointers */

/* The APU writes the driver makes (the platform drains them). */
static uint16_t g_apu_addr[256];
static uint8_t  g_apu_val[256];
static size_t   g_apu_n;

void mm1l_audio_reset(void)
{
    g_apu_n = 0u;
}

size_t mm1l_audio_apu_drain(uint16_t *addrs, uint8_t *vals, size_t max)
{
    size_t n = g_apu_n < max ? g_apu_n : max;
    memcpy(addrs, g_apu_addr, n * sizeof *addrs);
    memcpy(vals, g_apu_val, n);
    g_apu_n = 0u;
    return n;
}

static void apu(uint16_t addr, uint8_t v)
{
    if (g_apu_n < sizeof g_apu_val) {
        g_apu_addr[g_apu_n] = addr;
        g_apu_val[g_apu_n] = v;
        ++g_apu_n;
    }
}

#define ZMUSICAPU 0xEBu     /* zmusic_apu_register_index */
#define ZCHANNEL  0xEEu     /* zmusic_channel: 4 pulse 1 ... 2 the triangle, 1 the noise */
#define ZF4       0xF4u
#define ZF5       0xF5u
/* The channel's bytes ((zaudio_ram_pointers),Y: $0500 + $EC + o). */
#define CH(o)     m->ram[(AUDIO_RAM + R(ZRAMPTR) + (unsigned)(o)) & 0x7FFu]

static void init_channel(uint8_t y, uint8_t x);
static void handle_modulator_data(Mm1lMachine *m, uint8_t x);
static void read_music_data(Mm1lMachine *m);

/* 4:9508 _break_frame: the noise off, or the channel's period registers 0. */
static void break_frame(Mm1lMachine *m)
{
    if (R(ZCHANNEL) == 1u) {
        apu(0x4015u, 0x07u);
        return;
    }
    apu((uint16_t)(0x4002u + R(ZMUSICAPU)), 0u);
    apu((uint16_t)(0x4003u + R(ZMUSICAPU)), 0u);
}

/* 4:9522 _play_note_with_modulator: the modulator's counters restarted;
 * the volume from the channel's byte $F4 when $16's bit 7 says so. */
static void play_note_with_modulator(Mm1lMachine *m)
{
    uint8_t y;
    CH(0x14) = (uint8_t)(CH(0x14) & 0x7Fu);
    if (CH(0x16) & 0x80u) {
        uint8_t a = CH(R(ZF4));
        if (R(ZCHANNEL) != 2u) { a &= 0x0Fu; }
        CH(0x1E) = a;
    }
    for (y = 0x18u; y < 0x1Eu; ++y) { CH(y) = 0u; }
    CH(0x1C) = 0xFFu;
}

/* 4:9554 _play_note_with_tied: the same, the period's high byte kept. */
static void play_note_with_tied(Mm1lMachine *m)
{
    uint8_t keep = CH(0x1C);
    play_note_with_modulator(m);
    CH(0x1C) = keep;
}

/* 4:9408 _pitch_envelope_common: the pitch envelope (the channel's $F5
 * and on), the pitch bend ($14/$15/$19, into $1A/$1B), the period out. */
static void pitch_envelope_common(Mm1lMachine *m)
{
    uint8_t y = (uint8_t)(R(ZF5) & 0x7Fu), x = 0u, a, lo, hi;
    unsigned s;
    a = CH(y);
    if (a != 0u) {
        if (a & 0x80u) { x = 0xFFu; }
        ++y;
        s = (unsigned)a + CH(y);
        CH(y) = (uint8_t)s;
        ++y;
        CH(y) = (uint8_t)(x + CH(y) + (s >> 8));
    }
    if (!(R(ZF5) & 0x80u) && (R(ZUNDO) & 1u)) { return; }
    /* 4:942C @handle_pitch_bend */
    a = (uint8_t)(CH(0x14) & 0x7Fu);
    if (a != 0u && a == CH(0x18)) {
        CH(0x18) = 0u;
        x = 0u;
        R(ZF4) = (uint8_t)(CH(0x15) >> 5);             /* ROL x4, AND #7 */
        if (CH(0x19) & 0x80u) {
            R(ZF4) = (uint8_t)(0u - R(ZF4));
            x = 0xFFu;
        }
        s = (unsigned)R(ZF4) + CH(0x1A);
        CH(0x1A) = (uint8_t)s;
        CH(0x1B) = (uint8_t)(x + CH(0x1B) + (s >> 8));
        R(ZF4) = (uint8_t)(CH(0x15) & 0x1Fu);
        a = (uint8_t)(CH(0x19) + 1u);
        CH(0x19) = a;
        if ((a & 0x7Fu) == R(ZF4)) {
            CH(0x19) = (uint8_t)(CH(0x19) & 0x80u);
            if (CH(0x14) & 0x80u) {
                CH(0x14) = (uint8_t)(CH(0x14) & 0x7Fu);          /* @change_pitch_direction */
            } else {
                CH(0x14) = (uint8_t)(CH(0x14) | 0x80u);
                a = CH(0x19);
                CH(0x19) = (a & 0x80u) ? (uint8_t)(a & 0x7Fu) : (uint8_t)(a | 0x80u);
            }
        }
    }
    /* 4:94B3 @skip_or_handle_common: the period, $1A/$1B plus the note's */
    R(ZF5) = (uint8_t)((R(ZF5) & 0x7Fu) + 1u);
    s = (unsigned)CH(0x1A) + CH(R(ZF5));
    lo = (uint8_t)s;
    a = CH(0x1B);
    ++R(ZF5);
    hi = (uint8_t)(a + CH(R(ZF5)) + (s >> 8));
    if (R(ZCHANNEL) == 1u) {                           /* the noise: its mode bit from the duty byte */
        apu(0x4015u, 0x0Fu);
        lo = (uint8_t)(lo & 0x0Fu);
        ++R(ZF5);
        R(ZF4) = (uint8_t)(CH(R(ZF5)) & 0x80u);
        lo = (uint8_t)(lo | R(ZF4));
        hi = 0u;
    }
    apu((uint16_t)(0x4002u + R(ZMUSICAPU)), lo);
    if (hi == CH(0x1C)) { return; }
    CH(0x1C) = hi;
    apu((uint16_t)(0x4003u + R(ZMUSICAPU)), (uint8_t)(hi | 0x08u));
}

/* 4:9399 _handle_modulator_volume_envelope: the modulator's volume steps
 * ($16/$17 into $1E), the volume ($F4, the duty byte at $F5's) out. */
static void handle_modulator_volume_envelope(Mm1lMachine *m)
{
    uint8_t a = (uint8_t)(CH(0x16) & 0x7Fu);
    if (a != 0u) {
        if (a == CH(0x1D)) {
            CH(0x1D) = 0u;
            a = (uint8_t)(CH(0x17) + CH(0x1E));
            if (a == 0u || (a & 0x80u)) {
                CH(0x1E) = 1u;
                CH(0x17) = (uint8_t)(0u - CH(0x17));
            } else {
                CH(0x1E) = a;
                if (a >= 0x10u) {
                    CH(0x1E) = 0x0Fu;
                    CH(0x17) = (uint8_t)(0u - CH(0x17));
                }
            }
        }
        if (CH(0x1E) < R(ZF4)) { R(ZF4) = CH(0x1E); }
    }
    if (R(ZCHANNEL) != 2u) {
        R(ZF4) = (uint8_t)((CH(R(ZF5) & 0x7Fu) & 0xF0u) | R(ZF4));
    }
    apu((uint16_t)(0x4000u + R(ZMUSICAPU)), R(ZF4));
    R(ZF5) = (R(ZF5) & 0x80u) ? 0x90u : 0x09u;
    pitch_envelope_common(m);
}

/* 4:92F6 _handle_played: a sounding note's frame -- the fade, the volume
 * envelope ($0D-$0F), then the modulator's volume and the pitch. */
static void handle_played(Mm1lMachine *m)
{
    uint8_t a = CH(0x0C), x, y;
    if (R(ZCHANNEL) != 2u) { a &= 0x0Fu; }
    R(ZF4) = a;
    if (R(ZFADE) & 0x7Fu) {
        a = R(ZFADELVL);
        if (R(ZCHANNEL) == 2u) {
            for (x = 0x0Cu; x != 0u; --x) { a = (uint8_t)(a + R(ZFADELVL)); }
        }
        y = a;
        if (!(R(ZFADE) & 0x80u)) {
            x = 0xFFu;
            for (;;) {
                ++x;
                if (x == R(ZF4)) { break; }
                if (--y == 0u) { R(ZF4) = x; break; }
            }
        } else {
            for (;;) {
                if (--R(ZF4) == 0u) { break; }
                if (--y == 0u) { break; }
            }
        }
    }
    if (R(ZCHANNEL) != 2u) {
        x = CH(0x0D);
        a = (uint8_t)(x & 0x7Fu);
        if (a != 0u) {
            if (a == CH(0x0E)) {
                CH(0x0E) = 0u;
                R(ZF5) = (uint8_t)(CH(0x0F) >> 4);
                if (x & 0x80u) { R(ZF5) = (uint8_t)(0u - R(ZF5)); }
                a = (uint8_t)((CH(0x0F) & 0x0Fu) + R(ZF5));
                if (a & 0x80u) {
                    a = 0u;
                } else if (a >= R(ZF4)) {
                    a = R(ZF4);
                }
            } else {
                a = (uint8_t)(CH(0x0F) & 0x0Fu);
                if (a >= R(ZF4)) { a = R(ZF4); }
            }
            R(ZF4) = a;
            CH(0x0F) = (uint8_t)((CH(0x0F) & 0xF0u) | R(ZF4));
        }
    }
    if (!(R(ZUNDO) & 1u)) {
        R(ZF5) = 0x0Cu;
        handle_modulator_volume_envelope(m);
    } else {
        R(ZF5) = 0x09u;
        pitch_envelope_common(m);
    }
}

/* 4:96AC _read_next_sfx_data */
static uint8_t read_next_sfx_data(Mm1lMachine *m)
{
    uint16_t p = (uint16_t)(R(ZSFXPTR) | R(ZSFXPTR + 1u) << 8);
    uint8_t x = RD(p);
    ++p;
    R(ZSFXPTR) = (uint8_t)(p & 0xFFu);
    R(ZSFXPTR + 1u) = (uint8_t)(p >> 8);
    return x;
}

/* 4:9941 _read_next_music_data: the channel's stream ($00/$01). */
static uint8_t read_next_music_data(Mm1lMachine *m)
{
    uint16_t p;
    uint8_t x;
    R(ZF4) = CH(0);
    R(ZF5) = CH(1);
    p = (uint16_t)(R(ZF4) | R(ZF5) << 8);
    x = RD(p);
    ++p;
    CH(0) = (uint8_t)(p & 0xFFu);
    CH(1) = (uint8_t)(p >> 8);
    return x;
}

/* 4:9562 _audio_cmd_jmp: the command X's routine from the table after the
 * caller's JSR ($F4/$F5 = its address). */
static uint16_t cmd_target(Mm1lMachine *m, uint16_t table, uint8_t x)
{
    uint8_t y = (uint8_t)((x << 1) + 1u);
    uint16_t t;
    R(ZF4) = (uint8_t)((table - 1u) & 0xFFu);          /* the JSR's return address, pulled */
    R(ZF5) = (uint8_t)((table - 1u) >> 8);
    t = (uint16_t)(RD((uint16_t)(table - 1u + y)) | RD((uint16_t)(table + y)) << 8);
    R(ZF4) = (uint8_t)(t & 0xFFu);
    R(ZF5) = (uint8_t)(t >> 8);
    return t;
}

/* 4:9960 _calc_note_length: A times the tempo ($04) into $02/$03. */
static void calc_note_length(Mm1lMachine *m, uint8_t a)
{
    uint8_t y = CH(4), acc = 0u;
    R(ZF4) = a;
    R(ZF5) = 0u;
    do {
        unsigned s = (unsigned)acc + R(ZF4);
        acc = (uint8_t)s;
        if (s >> 8) { ++R(ZF5); }
    } while (--y != 0u);
    CH(2) = acc;
    CH(3) = R(ZF5);
}

/* 4:98B5 _init_volume_envelope */
static void init_volume_envelope(Mm1lMachine *m)
{
    CH(0x0E) = 0u;
    R(ZF4) = (R(ZF4) & 0x80u) ? 0x0Fu : 0u;
    CH(0x0F) = (uint8_t)((CH(0x0F) & 0xF0u) | R(ZF4));
}

/* 4:98ED _handle_modulator_data: modulator X's four bytes (from the
 * track's table, $057C) into $14-$17. */
static void handle_modulator_data(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = 0u, y;
    unsigned s;
    if (x != 0u) {
        do { a = (uint8_t)(a + 4u); } while (--x != 0u);
    }
    s = (unsigned)a + R(MOD_PTRS);
    R(ZF4) = (uint8_t)s;
    R(ZF5) = (uint8_t)(R(MOD_PTRS + 1u) + (s >> 8));
    for (y = 0x14u;;) {
        CH(y) = RD((uint16_t)(R(ZF4) | R(ZF5) << 8));
        if (++y == 0x18u) { return; }
        s = (unsigned)R(ZF4) + 1u;
        R(ZF4) = (uint8_t)s;
        R(ZF5) = (uint8_t)(R(ZF5) + (s >> 8));
    }
}

/* 4:9740 _handle_note_common: X the note byte -- a tie pending, or the
 * note's period (the octave's table, $07/$08), its volume envelope. */
static void handle_note_common(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(CH(6) & 0xE0u);
    if (a != 0u) {
        R(ZF4) = (uint8_t)(a - 0x20u);
        CH(6) = (uint8_t)((CH(6) & 0x1Fu) | R(ZF4));
        if (R(ZUNDO) & 1u) { return; }
        play_note_with_tied(m);
        return;
    }
    a = (uint8_t)(x & 0x1Fu);
    if (a == 0u) {
        x = 0u;
    } else if (R(ZCHANNEL) == 1u) {
        x = 0u;
    } else {
        unsigned s = (unsigned)(uint8_t)(a << 1) + CH(7);
        uint16_t p;
        R(ZF4) = (uint8_t)s;
        R(ZF5) = (uint8_t)(CH(8) + (s >> 8));
        p = (uint16_t)(R(ZF4) | R(ZF5) << 8);
        x = RD((uint16_t)(p + 1u));
        a = RD(p);
    }
    CH(0x0A) = a;
    CH(0x0B) = x;
    R(ZF4) = CH(0x0D);
    if (R(ZF4) & 0x7Fu) { init_volume_envelope(m); }
    if (R(ZUNDO) & 1u) { return; }
    R(ZF4) = 0x0Cu;
    play_note_with_modulator(m);
    break_frame(m);
}

/* 4:97CC _music_cmd: the commands 0-9 (4:97CF's table), each reading on
 * (4:9712 _read_music_data) but the dotted note and the end. */
static int music_cmd(Mm1lMachine *m, uint8_t x)
{
    uint8_t a, b;
    switch (cmd_target(m, 0x97CFu, x)) {
    case 0x97E3u:                                      /* _cmd_tempo */
        CH(4) = read_next_music_data(m);
        return 1;
    case 0x97EDu:                                      /* _cmd_pitch_envelope */
        CH(9) = read_next_music_data(m);
        return 1;
    case 0x97F7u:                                      /* _cmd_duty_cycle */
        R(ZF4) = read_next_music_data(m);
        CH(0x0C) = (uint8_t)((CH(0x0C) & 0x3Fu) | R(ZF4));
        return 1;
    case 0x9807u:                                      /* _cmd_volume */
        a = read_next_music_data(m);
        if (R(ZCHANNEL) != 2u) {
            R(ZF4) = a;
            a = (uint8_t)((CH(0x0C) & 0xC0u) | R(ZF4));
        }
        CH(0x0C) = a;
        return 1;
    case 0x9821u:                                      /* _cmd_loop */
        x = read_next_music_data(m);
        if (x != 0u) {
            R(ZF4) = (uint8_t)(CH(5) & 0x7Fu);
            if (x == R(ZF4)) {                         /* @regular_loop: done, on past the address */
                unsigned s;
                CH(5) = (uint8_t)(CH(5) & 0x80u);
                s = (unsigned)CH(0) + 2u;
                CH(0) = (uint8_t)s;
                CH(1) = (uint8_t)(CH(1) + (s >> 8));
                return 1;
            }
            ++R(ZF4);
            CH(5) = (uint8_t)((CH(5) & 0x80u) | R(ZF4));
        }
        a = read_next_music_data(m);                   /* @infinity_loop: back */
        b = read_next_music_data(m);
        CH(0) = a;
        CH(1) = b;
        return 1;
    case 0x9869u: {                                    /* _cmd_base_note: the octave's table ($9991 +) */
        unsigned s;
        a = read_next_music_data(m);
        R(ZF4) = 0x91u;
        R(ZF5) = 0x99u;
        s = (unsigned)(uint8_t)(a << 1) + R(ZF4);
        CH(7) = (uint8_t)s;
        CH(8) = (uint8_t)(R(ZF5) + (s >> 8));
        return 1;
    }
    case 0x9886u:                                      /* _cmd_dotted_note_set */
        x = read_next_music_data(m);
        calc_note_length(m, RD(0x9989u + (x >> 5)));
        handle_note_common(m, x);
        return 0;
    case 0x9899u:                                      /* _cmd_volume_envelope */
        a = read_next_music_data(m);
        CH(0x0D) = a;
        CH(0x0F) = read_next_music_data(m);
        R(ZF4) = a;
        if (a & 0x7Fu) { init_volume_envelope(m); }
        return 1;
    case 0x98D3u:                                      /* _cmd_modulator */
        x = read_next_music_data(m);
        R(ZF4) = x;
        CH(6) = (uint8_t)((CH(6) & 0xE0u) | R(ZF4));
        if (!(R(ZUNDO) & 1u)) { handle_modulator_data(m, x); }
        return 1;
    case 0x9923u:                                      /* _cmd_music_end */
        CH(0) = 0u;
        CH(1) = 0u;
        R(ZHEADER) = (uint8_t)(R(ZHEADER) & 0xF0u);
        if (R(ZUNDO) & 1u) { return 0; }
        init_channel(R(ZCHANNEL), (uint8_t)(R(ZMUSICAPU) + 2u));
        return 0;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(4, 0x9576));
        return 0;
    }
}

/* 4:9712 _read_music_data: commands until a note -- a tie ($2x: the next
 * note tied, n frames), the triplet flag ($30), a note (its length from
 * $9981 by bits 5-7, times the tempo). */
static void read_music_data(Mm1lMachine *m)
{
    for (;;) {
        uint8_t x = read_next_music_data(m), a = (uint8_t)(x & 0xF0u);
        if (a == 0u) {
            if (music_cmd(m, x)) { continue; }
            return;
        }
        if (a == 0x20u) {
            uint8_t n = (uint8_t)(x & 7u);
            read_music_data(m);
            R(ZF4) = (uint8_t)(n << 5);                /* 4:97AE _handle_note_tied (RORs, AND #$E0) */
            CH(6) = (uint8_t)((CH(6) & 0x1Fu) | R(ZF4));
            return;
        }
        if (a == 0x30u) {                              /* 4:97C1 _handle_triplet_note_flag */
            CH(5) = (uint8_t)(CH(5) | 0x80u);
            continue;
        }
        calc_note_length(m, RD(0x9981u + (x >> 5)));
        handle_note_common(m, x);
        return;
    }
}

/* 4:96DF _play_note: the note's length down by 4; at its end the next. */
static void play_note(Mm1lMachine *m)
{
    if ((CH(2) | CH(3)) != 0u) {
        unsigned s = (unsigned)CH(2) - 4u;
        uint8_t c = (uint8_t)((s >> 8) == 0u);
        CH(2) = (uint8_t)s;
        CH(3) = (uint8_t)(0xFFu + CH(3) + c);
        if ((CH(3) | CH(2)) != 0u) {
            if ((CH(0x0A) | CH(0x0B)) == 0u) { return; }
            handle_played(m);
            return;
        }
    }
    CH(5) = (uint8_t)(CH(5) & 0x7Fu);
    read_music_data(m);
}

/* 4:96C0 _music_playingmulticheck / 4:96CF _music_playing: the note once
 * a frame (a triplet's twice on odd frames), $E7 times if set. */
static void music_playing(Mm1lMachine *m)
{
    if ((CH(5) & 0x80u) && (R(ZFRAME) & 1u)) { play_note(m); }
    play_note(m);
}

static void music_playingmulticheck(Mm1lMachine *m)
{
    uint8_t a = R(ZMULTI);
    if (a == 0u) { music_playing(m); return; }
    do {
        music_playing(m);
    } while (--a != 0u);
}

/* 4:959E _read_sfx_data: the effect's commands until a note. */
static void read_sfx_data(Mm1lMachine *m)
{
    for (;;) {
        uint8_t x = read_next_sfx_data(m), a;
        if (!(x & 0x80u)) {
            switch (cmd_target(m, 0x95D1u, x)) {       /* 4:95CE _sfx_cmd */
            case 0x95DFu:                              /* _sfx_cmd_frame */
                R(ZSFXFRAME) = read_next_sfx_data(m);
                continue;
            case 0x95E7u:                              /* _sfx_cmd_pitch_envelope */
                CH(0x10) = read_next_sfx_data(m);
                continue;
            case 0x95F1u:                              /* _sfx_cmd_duty_cycle */
                R(ZF4) = read_next_sfx_data(m);
                CH(0x13) = (uint8_t)((CH(0x13) & 0x3Fu) | R(ZF4));
                continue;
            case 0x9601u:                              /* _sfx_cmd_volume */
                a = read_next_sfx_data(m);
                if (R(ZCHANNEL) != 2u) {
                    R(ZF4) = a;
                    a = (uint8_t)((CH(0x13) & 0xC0u) | R(ZF4));
                }
                CH(0x13) = a;
                continue;
            case 0x961Bu:                              /* _sfx_cmd_loop */
                x = read_next_sfx_data(m);
                if (x != 0u) {
                    if (x == R(ZSFXLOOP)) {            /* @regular_loop */
                        unsigned s;
                        R(ZSFXLOOP) = 0u;
                        s = (unsigned)R(ZSFXPTR) + 2u;
                        R(ZSFXPTR) = (uint8_t)s;
                        R(ZSFXPTR + 1u) = (uint8_t)(R(ZSFXPTR + 1u) + (s >> 8));
                        continue;
                    }
                    ++R(ZSFXLOOP);
                }
                R(ZF4) = read_next_sfx_data(m);        /* @infinity_loop */
                R(ZSFXPTR + 1u) = read_next_sfx_data(m);
                R(ZSFXPTR) = R(ZF4);
                continue;
            case 0x964Cu:                              /* _sfx_cmd_modulator */
                R(ZF4) = 0x14u;
                do {
                    a = read_next_sfx_data(m);
                    CH(R(ZF4)) = a;
                    ++R(ZF4);
                } while (R(ZF4) != 0x18u);
                continue;
            case 0x9662u: {                            /* _sfx_cmd_end: the music's channel back */
                unsigned s = (unsigned)R(ZSFXPTR) + 0xFFFFu;
                R(ZSFXPTR) = (uint8_t)s;
                R(ZSFXPTR + 1u) = (uint8_t)(R(ZSFXPTR + 1u) - (R(ZSFXPTR) == 0xFFu));
                R(ZHEADER) = (uint8_t)(R(ZHEADER) & 0x0Fu);
                R(ZSFXCH) = 0u;
                R(ZUNDO) = (uint8_t)(R(ZUNDO) & 0xFEu);
                if ((CH(0x0A) | CH(0x0B)) == 0u) {
                    init_channel(R(ZCHANNEL), (uint8_t)(R(ZMUSICAPU) + 2u));
                    if ((CH(0) | CH(1)) == 0u) { return; }
                }
                handle_modulator_data(m, (uint8_t)(CH(6) & 0x1Fu));   /* @return_play_music */
                R(ZF4) = 0x0Cu;
                play_note_with_modulator(m);
                return;
            }
            default:
                mm1l_fault(m, MM1L_BANK_ADDR(4, 0x95CE));
                return;
            }
        }
        a = (uint8_t)(x & 0x0Fu);
        if (a == 0x0Fu) {                              /* a tied note: its byte skipped */
            (void)read_next_sfx_data(m);
            play_note_with_tied(m);
            return;
        }
        R(ZF4) = (uint8_t)(a & 7u);
        a = read_next_sfx_data(m);
        CH(0x11) = a;
        CH(0x12) = R(ZF4);
        R(ZF4) = 0x13u;
        play_note_with_modulator(m);
        break_frame(m);
        return;
    }
}

/* 4:9579 _handle_sfx: an effect's frame -- its next data when its frame
 * count ($F2) is out, else its sounding note's volume and pitch. */
static void handle_sfx(Mm1lMachine *m)
{
    uint8_t a;
    if (R(ZSFXFRAME) == 0u) { read_sfx_data(m); return; }
    if ((CH(0x11) | CH(0x12)) == 0u) { return; }
    a = CH(0x13);
    if (R(ZCHANNEL) != 2u) { a &= 0x0Fu; }
    R(ZF4) = a;
    R(ZF5) = 0x93u;
    handle_modulator_volume_envelope(m);
}

/* 4:923F _audio_processing: each channel (pulse 1, pulse 2, the triangle,
 * the noise; $0500 + n x $1F): its effect, its music (paused: $41 bit 0)
 * or silence; the fade; the effect's frame count.  The carry it returns is
 * its last LSR's (the NMI's random step adds it); with the playback flag
 * set ($E4: a track being set up) it returns at once, the carry kept. */
void mm1l_audio_processing(Mm1lMachine *m)
{
    ++R(ZFRAME);
    if (R(ZFLAG) != 0u) { return; }
    R(ZRAMPTR) = 0u;
    R(ZRAMPTR + 1u) = 5u;
    R(ZMUSICAPU) = 0u;
    R(ZCHANNEL) = 4u;
    for (;;) {
        uint8_t c;
        ++CH(0x18);
        ++CH(0x1D);
        if (R(ZUNDO) & 1u) { handle_sfx(m); }
        if (!(R(Z_PAUSE_ADDR) & 1u) && (CH(0) | CH(1)) != 0u) {
            ++CH(0x0E);
            music_playingmulticheck(m);
        } else if (!(R(ZUNDO) & 1u)) {                 /* @skip_2 */
            init_channel(R(ZCHANNEL), (uint8_t)(R(ZMUSICAPU) + 2u));
        }
        c = (uint8_t)(R(ZUNDO) & 1u);                  /* @done_1 */
        R(ZUNDO) = (uint8_t)(R(ZUNDO) >> 1);
        if (c) { R(ZUNDO) = (uint8_t)(R(ZUNDO) | 0x80u); }
        if (--R(ZCHANNEL) == 0u) { break; }
        R(ZMUSICAPU) = (uint8_t)(R(ZMUSICAPU) + 4u);
        {
            unsigned s = (unsigned)R(ZRAMPTR) + 0x1Fu;
            R(ZRAMPTR) = (uint8_t)s;
            R(ZRAMPTR + 1u) = (uint8_t)(R(ZRAMPTR + 1u) + (s >> 8));
        }
    }
    {                                                  /* @done_2: the fade's step */
        uint8_t rate = (uint8_t)(R(ZFADE) & 0x7Fu);
        if (rate != 0u && rate == R(ZFRAME)) {
            R(ZFRAME) = (uint8_t)(R(ZFRAME) & 1u);
            ++R(ZFADELVL);
            if (R(ZFADELVL) == 0x10u) {
                if (!(R(ZFADE) & 0x80u)) { R(ZFADE) = 0u; }
                R(ZFADELVL) = 0x0Fu;
            }
        }
    }
    if (R(ZSFXFRAME) != 0u) { --R(ZSFXFRAME); }
    m->carry = (uint8_t)((R(ZUNDO) >> 3) & 1u);        /* the fourth LSR's */
    R(ZUNDO) = (uint8_t)(R(ZUNDO) >> 4);
}

/* ---- the queue's entry (4:9003) --------------------------------------------------- */

/* 4:9219 _redirect_channel_ram_pointers: the next channel's $1F bytes. */
static void redirect(Mm1lMachine *m)
{
    unsigned s = (unsigned)R(ZRAMPTR) + 0x1Fu;
    R(ZRAMPTR) = (uint8_t)s;
    m->carry = (uint8_t)(s >> 8);
}

/* 4:920F _redirect_channel_ram_pointers_with_sfx: $E1 rotated right (its
 * channel bit kept round), then the next channel. */
static void redirect_with_sfx(Mm1lMachine *m)
{
    uint8_t c = (uint8_t)(R(ZSFXCH) & 1u);
    R(ZSFXCH) = (uint8_t)(R(ZSFXCH) >> 1);
    if (c) { R(ZSFXCH) = (uint8_t)(R(ZSFXCH) | 0x80u); }
    redirect(m);
}

/* 4:9221 _init_sfx_channel: $E1 >> 4 (four LSRs: the carry is bit 3). */
static void init_sfx_channel(Mm1lMachine *m)
{
    m->carry = (uint8_t)((R(ZSFXCH) >> 3) & 1u);
    R(ZSFXCH) = (uint8_t)(R(ZSFXCH) >> 4);
}

/* 4:91BA _audio_init_common: the channel's $10-$1E cleared. */
static void audio_init_common(Mm1lMachine *m)
{
    uint8_t x = (uint8_t)(R(ZRAMPTR) + 0x10u), y;
    m->carry = (uint8_t)(((unsigned)R(ZRAMPTR) + 0x10u) >> 8);
    for (y = 0x0Fu; y != 0u; --y) { R(AUDIO_RAM + x) = 0u; ++x; }
}

/* 4:922A _init_channel: channel Y (1: the noise, $4015 = 7) silenced at
 * APU register X. */
static void init_channel(uint8_t y, uint8_t x)
{
    if (y == 1u) {
        apu(0x4015u, 0x07u);
    } else {
        apu((uint16_t)(0x4000u + x), 0u);
        apu((uint16_t)(0x4001u + x), 0u);
    }
}

/* 4:91CC _handle_sfx_mute_modulator: the music's modulator entry (the
 * channel's $06 bits 0-4, 4 bytes each, from $057C) back into $14-$17. */
static void sfx_mute_modulator(Mm1lMachine *m)
{
    uint8_t e5 = R(ZE5), e6 = R(ZSFXAPU), x, y, a, n;
    uint16_t base;
    R(ZE5) = R(MOD_PTRS);
    R(ZSFXAPU) = R(MOD_PTRS + 1u);
    x = (uint8_t)(R(ZRAMPTR) + 6u);
    a = (uint8_t)(R(AUDIO_RAM + x) & 0x1Fu);
    if (a != 0u) {
        y = a;
        a = 0u;
        do { a = (uint8_t)(a + 4u); } while (--y != 0u);
    }
    y = a;
    x = (uint8_t)(x + 0x0Eu);
    base = (uint16_t)(R(ZE5) | R(ZSFXAPU) << 8);
    for (n = 4u; n != 0u; --n) {
        R(AUDIO_RAM + x) = RD((uint16_t)(base + y));
        ++y;
        ++x;
    }
    m->carry = 1u;                                     /* its SEC; SBC #$01 down to 0 */
    R(ZSFXAPU) = e6;
    R(ZE5) = e5;
}

/* 4:9171 _handle_sfx_mute_channel: the channel silenced unless its music
 * note sounds ($0A/$0B); its modulator back if the music plays on. */
static void sfx_mute_channel(Mm1lMachine *m)
{
    uint8_t x = (uint8_t)(R(ZRAMPTR) + 0x0Au);
    m->carry = (uint8_t)(((unsigned)R(ZRAMPTR) + 0x0Au) >> 8);
    if ((R(AUDIO_RAM + x) | R(AUDIO_RAM + (uint8_t)(x + 1u))) != 0u) { sfx_mute_modulator(m); return; }
    init_channel(R(ZE5), R(ZSFXAPU));
    x = R(ZRAMPTR);
    if ((R(AUDIO_RAM + x) | R(AUDIO_RAM + (uint8_t)(x + 1u))) != 0u) { sfx_mute_modulator(m); }
}

/* 4:913F _mute_sfx */
static void mute_sfx(Mm1lMachine *m)
{
    R(ZHEADER) = (uint8_t)(R(ZHEADER) & 0x0Fu);
    R(ZE5) = 4u;
    R(ZSFXAPU) = 2u;
    do {
        if (R(ZSFXCH) & 1u) {
            audio_init_common(m);
            sfx_mute_channel(m);
        }
        redirect_with_sfx(m);
        {
            unsigned s = (unsigned)R(ZSFXAPU) + 4u;
            R(ZSFXAPU) = (uint8_t)s;
            m->carry = (uint8_t)(s >> 8);
        }
    } while (--R(ZE5) != 0u);
    R(ZSFXCH) = 0u;
    R(ZUNDO) = 0u;
    R(ZFLAG) = 0u;
}

/* 4:9193 _mute_music */
static void mute_music(Mm1lMachine *m)
{
    R(ZHEADER) = (uint8_t)(R(ZHEADER) & 0xF0u);
    R(ZMULTI) = 0u;
    R(ZFADE) = 0u;
    R(ZE5) = 4u;
    do {
        uint8_t x = R(ZRAMPTR);
        R(AUDIO_RAM + x) = 0u;
        R(AUDIO_RAM + (uint8_t)(x + 1u)) = 0u;
        redirect(m);
    } while (--R(ZE5) != 0u);
    R(ZFLAG) = 0u;
}

void mm1l_audio_track_queue(Mm1lMachine *m, uint8_t a, uint8_t y)
{
    uint8_t x, hdr;
    uint16_t tp;
    if (a == 0xFCu) {                                  /* 4:912A _music_playmultispeed */
        R(ZMULTI) = (uint8_t)(y + 1u);
        m->carry = 1u;
        return;
    }
    if (a == 0xFDu) {                                  /* 4:912E _music_fade_in_out */
        m->carry = 1u;
        if (R(ZFADE) != 0u) { return; }
        R(ZFADE) = y;
        R(ZFADELVL) = 1u;
        R(ZFRAME) = (uint8_t)(R(ZFRAME) & 1u);
        return;
    }
    if (a >= 0xFEu) {
        R(ZFLAG) = 1u;
        R(ZRAMPTR) = 0u;
        if (a == 0xFEu) { mute_sfx(m); } else { mute_music(m); }
        return;
    }
    /* 4:902F: the track's header (bank 4's track_pointers, $9A60) */
    x = (uint8_t)(a << 1);
    R(ZTRACK) = RD(0x9A60u + x);
    ++x;
    R(ZTRACK + 1u) = RD(0x9A60u + x);
    tp = (uint16_t)(R(ZTRACK) | R(ZTRACK + 1u) << 8);
    hdr = RD(tp);
    if ((hdr & 0x0Fu) == 0u) {
        /* 4:90BC @is_sfx: its priority (high nibble) against the playing one's */
        uint8_t pend, n;
        R(ZE5) = (uint8_t)(R(ZHEADER) & 0xF0u);
        if (hdr < R(ZE5)) { m->carry = 0u; return; }
        R(ZE5) = hdr;
        R(ZHEADER) = (uint8_t)((R(ZHEADER) & 0x0Fu) | hdr);
        R(ZFLAG) = 1u;
        R(ZRAMPTR) = 0u;
        {
            unsigned s = (unsigned)R(ZTRACK) + 2u;
            R(ZSFXPTR) = (uint8_t)s;
            R(ZSFXPTR + 1u) = (uint8_t)(R(ZTRACK + 1u) + (s >> 8));
        }
        R(ZSFXFRAME) = 0u;
        R(ZSFXLOOP) = 0u;
        x = (uint8_t)(RD(tp + 1u) & 0x0Fu);
        pend = (uint8_t)(x | R(ZSFXCH));
        R(ZSFXCH) = x;
        R(ZE5) = 4u;
        R(ZSFXAPU) = 2u;
        do {
            n = (uint8_t)(pend & 1u);
            pend = (uint8_t)(pend >> 1);
            if (n) {
                audio_init_common(m);
                if (!(R(ZSFXCH) & 1u)) { sfx_mute_channel(m); }
            }
            redirect_with_sfx(m);
            {
                unsigned s = (unsigned)R(ZSFXAPU) + 4u;
                R(ZSFXAPU) = (uint8_t)s;
            }
        } while (--R(ZE5) != 0u);
        init_sfx_channel(m);
        R(ZUNDO) = R(ZSFXCH);
        R(ZFLAG) = 0u;
        return;
    }
    /* music: its priority (low nibble) against the playing one's */
    R(ZE5) = (uint8_t)(R(ZHEADER) & 0x0Fu);
    if (hdr < R(ZE5)) { m->carry = 0u; return; }
    R(ZE5) = hdr;                                      /* 4:9050 @is_music */
    R(ZHEADER) = (uint8_t)((R(ZHEADER) & 0xF0u) | hdr);
    R(ZFLAG) = 1u;
    R(ZRAMPTR) = 0u;
    R(ZMULTI) = 0u;
    R(ZFADE) = 0u;
    R(ZE5) = 4u;
    a = 1u;
    for (;;) {                                         /* 4:906E @mainloop: each channel's pointer */
        unsigned s = (unsigned)R(ZTRACK) + a;
        uint8_t yy;
        R(ZTRACK) = (uint8_t)s;
        R(ZTRACK + 1u) = (uint8_t)(R(ZTRACK + 1u) + (s >> 8));
        tp = (uint16_t)(R(ZTRACK) | R(ZTRACK + 1u) << 8);
        x = R(ZRAMPTR);
        for (yy = 0u; yy < 2u; ++yy) { R(AUDIO_RAM + x) = RD(tp + yy); ++x; }
        for (yy = 0x0Eu; yy != 0u; --yy) { R(AUDIO_RAM + x) = 0u; ++x; }
        if (!(R(ZSFXCH) & 1u)) { audio_init_common(m); }
        redirect_with_sfx(m);
        if (--R(ZE5) == 0u) { break; }
        a = 2u;
    }
    R(MOD_PTRS) = RD(tp + 2u);                         /* 4:90A7 @done */
    R(MOD_PTRS + 1u) = RD(tp + 3u);
    init_sfx_channel(m);
    R(ZFLAG) = 0u;
}
