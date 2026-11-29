/* mm2_audio.c — bank-0C audio engine (init/redirect/sfx/note/modulator/music
 * read).  Was mm2_audio.inc, #included into mm2_frame_loop.c; now a real
 * translation unit.  The engine is fully self-contained: it calls nothing
 * outside this file and touches only MM2FrameState plus the bank-0C ROM image.
 *
 * APU register writes ($4000/$4001/$4015) are queued on the frame via
 * mm2_audio_apu_write(); the host drains them into src/core/mm2_apu.c. */

#include <stddef.h>
#include <stdint.h>

#include "core/mm2_frame_loop.h"
#include "core/mm2_audio.h"

/* Helper: read one byte from bank_0c at the given 16-bit CPU address.
 * Returns 0 if bank_0c is NULL or address is out of the $8000-$BFFF window. */
static uint8_t audio_read_bank(const uint8_t *bank_0c, uint16_t addr)
{
    if (bank_0c == NULL || addr < 0x8000u || addr >= 0xc000u) { return 0u; }
    return bank_0c[(uint16_t)(addr - 0x8000u)];
}

/* Resolve a byte in the current channel state block ($EC + off). */
static uint8_t *ch(MM2FrameState *f, uint8_t off)
{
    return &f->audio_ram_0500[(uint8_t)(f->zaudio_ram_ptr_lo_ec + off)];
}

/* zaudio_F4 / zaudio_F5 share ZP with obj_00f0[4] / obj_00f0[5]. */
#define AF4(f) ((f)->obj_00f0[4])
#define AF5(f) ((f)->obj_00f0[5])

/* Defined further down; forward-declared for callers that appear earlier. */
static void mm2_audio_handle_sfx_mute_modulator(MM2FrameState *frame,
                                                 const uint8_t *bank_0c);
static void mm2_audio_handle_modulator_volume_envelope(MM2FrameState *frame);

/* ── music stream interpreter ──────────────────────────────────────────────
 * _read_music_data decodes one byte of a channel's music stream:
 *   hi nibble 0   -> command, dispatched through the table at $87C3
 *   $2x           -> tied-note prefix (recurse, then apply the tie)
 *   $3x           -> set the triplet flag, then recurse
 *   otherwise     -> a note: length from bits 6-4, pitch from bits 4-0
 *
 * The ROM table addresses come from the active MM2AudioLayout:
 *   MM2 bank 0C: $8975 regular  $897D dotted  $8985 base note  $8A50 tracks
 *   MM1 bank 4 : $9981 regular  $9989 dotted  $9991 base note  $9A60 tracks
 * MM2's were located by opcode pattern against the extracted bank; MM1's are
 * the symbols of the lsmmega/mm1 disassembly, whose bank 4 matches mm1.nes.
 * The music command jump table ($87C3 / $97CF) is modelled as a switch.
 */
const MM2AudioLayout mm2_audio_layout_mm2 = {
    "Mega Man 2", 0x8975u, 0x897Du, 0x8985u, 0x8A50u, 0x43u, 0u
};
const MM2AudioLayout mm2_audio_layout_mm1 = {
    "Mega Man 1", 0x9981u, 0x9989u, 0x9991u, 0x9A60u, 0x33u, 1u
};

static const MM2AudioLayout *s_layout = &mm2_audio_layout_mm2;

void mm2_audio_set_layout(const MM2AudioLayout *layout)
{
    s_layout = (layout != NULL) ? layout : &mm2_audio_layout_mm2;
}

const MM2AudioLayout *mm2_audio_layout(void) { return s_layout; }

static void mm2_audio_handle_note_common(MM2FrameState *frame,
                                          const uint8_t *bank_0c, uint8_t note);

/* _init_volume_envelope: reset the envelope frame counter and seed the current
 * volume to full ($0F) for a decaying envelope, 0 for a rising one. */
static void mm2_audio_init_volume_envelope(MM2FrameState *frame)
{
    uint8_t seed;
    *ch(frame, 0x0Eu) = 0u;
    seed = ((AF4(frame) & 0x80u) != 0u) ? 0x0Fu : 0x00u;
    AF4(frame) = seed;
    *ch(frame, 0x0Fu) = (uint8_t)((*ch(frame, 0x0Fu) & 0xF0u) | seed);
}

/* _break_frame: silence this channel's period registers for one frame. */
static void mm2_audio_break_frame(MM2FrameState *frame)
{
    if (frame->zmusic_channel_ee == 1u) {
        mm2_audio_apu_write(frame, 0x4015u, 0x07u);
        return;
    }
    mm2_audio_apu_write(frame, (uint16_t)(0x4002u + frame->zmusic_apu_reg_eb), 0u);
    mm2_audio_apu_write(frame, (uint16_t)(0x4003u + frame->zmusic_apu_reg_eb), 0u);
}

/* _play_note_with_tied: run the modulator note-start but preserve ch[$1C], the
 * cached period-high byte, so a tied note does not re-trigger the hi write. */
static void mm2_audio_play_note_with_tied(MM2FrameState *frame)
{
    uint8_t saved = *ch(frame, 0x1Cu);
    mm2_audio_play_note_modulator_l8516(frame);
    *ch(frame, 0x1Cu) = saved;
}

/* _handle_modulator_data: copy 4 modulator bytes from amodulation_pointers
 * ($057C/$057D) + index*4 into ch[$14..$17]. */
static void mm2_audio_handle_modulator_data(MM2FrameState *frame,
                                             const uint8_t *bank_0c, uint8_t idx)
{
    uint16_t src;
    uint8_t  i;

    src = (uint16_t)(((uint16_t)frame->audio_ram_0500[0x7Du] << 8) |
                      frame->audio_ram_0500[0x7Cu]);
    src = (uint16_t)(src + (uint16_t)((uint16_t)idx * 4u));
    for (i = 0u; i < 4u; ++i) {
        *ch(frame, (uint8_t)(0x14u + i)) =
            audio_read_bank(bank_0c, (uint16_t)(src + i));
    }
}

/* _handle_note_common: start a note — look up its frequency, reset the volume
 * envelope, then trigger the modulator and break the frame. */
static void mm2_audio_handle_note_common(MM2FrameState *frame,
                                          const uint8_t *bank_0c, uint8_t note)
{
    uint8_t freq_lo = 0u, freq_hi = 0u;

    /* A pending tie (ch[$06] bits 7-5) consumes one note instead of retriggering. */
    if ((uint8_t)(*ch(frame, 0x06u) & 0xE0u) != 0u) {
        uint8_t tie = (uint8_t)((*ch(frame, 0x06u) & 0xE0u) - 0x20u);
        /* $873F: STA $F4 -- the ROM keeps the decremented tie in $F4, and
         * _play_note_with_tied reaches L8516 without setting it again, so
         * L8516's `LDY $F4 / LDA ($EC),Y` indexes the channel block BY THE TIE
         * VALUE.  Leaving it in a local let L8516 index with whatever $F4 held
         * (the music pointer's low byte from _read_next_music_data), which put
         * a stray ch[$18] into the modulator volume. */
        AF4(frame) = tie;
        *ch(frame, 0x06u) = (uint8_t)((*ch(frame, 0x06u) & 0x1Fu) | tie);
        if ((frame->zundo_sfx_channel_ef & 1u) != 0u) { return; }
        mm2_audio_play_note_with_tied(frame);
        return;
    }

    if ((uint8_t)(note & 0x1Fu) == 0u) {
        /* Pitch 0 is a rest: zero frequency silences without stopping the note. */
        freq_lo = 0u; freq_hi = 0u;
    } else if (frame->zmusic_channel_ee == 1u) {
        /* Noise has no frequency table: the note index is the period byte. */
        freq_lo = (uint8_t)(note & 0x1Fu);
        freq_hi = 0u;
    } else {
        /* freq_table = ch[$07:$08] + pitch*2, little-endian entry.
         * The ROM masks the pitch (AND #$1F) BEFORE the ASL; using the raw
         * stream byte here indexes far past the table and yields nonsense
         * periods (an 11-bit period cannot have a high byte above 7). */
        uint16_t sum = (uint16_t)((uint16_t)(uint8_t)((note & 0x1Fu) << 1) +
                                  *ch(frame, 0x07u));
        uint16_t tbl = (uint16_t)((((uint16_t)*ch(frame, 0x08u) +
                                    ((sum >> 8) & 1u)) & 0xFFu) << 8);
        tbl = (uint16_t)(tbl | (uint8_t)sum);
        freq_lo = audio_read_bank(bank_0c, tbl);
        freq_hi = audio_read_bank(bank_0c, (uint16_t)(tbl + 1u));
    }

    *ch(frame, 0x0Au) = freq_lo;
    *ch(frame, 0x0Bu) = freq_hi;

    AF4(frame) = *ch(frame, 0x0Du);
    if ((uint8_t)(AF4(frame) & 0x7Fu) != 0u) {
        mm2_audio_init_volume_envelope(frame);
    }

    if ((frame->zundo_sfx_channel_ef & 1u) != 0u) { return; }
    AF4(frame) = 0x0Cu;
    mm2_audio_play_note_modulator_l8516(frame);
    mm2_audio_break_frame(frame);
}


/* Helper: copy 4 bytes from ROM at F4/F5 to channel[$EC+$14..$17].
 * Advances F4/F5 after each byte except the last (matches 6502 loop). */
static void audio_modulator_copy(MM2FrameState *frame, const uint8_t *bank_0c)
{
    uint8_t ec  = frame->zaudio_ram_ptr_lo_ec;
    uint16_t src = (uint16_t)((uint16_t)frame->obj_00f0[5] << 8u)
                   | frame->obj_00f0[4];
    uint8_t y;
    for (y = 0x14u; y < 0x17u; y++) {
        frame->audio_ram_0500[(uint8_t)(ec + y)] = audio_read_bank(bank_0c, src);
        src = (uint16_t)(src + 1u);
        frame->obj_00f0[4] = (uint8_t)(src & 0xffu);
        frame->obj_00f0[5] = (uint8_t)((src >> 8u) & 0xffu);
    }
    /* Last byte: read but do NOT advance pointer (matches @loop→RTS path) */
    frame->audio_ram_0500[(uint8_t)(ec + y)] = audio_read_bank(bank_0c, src);
}

/* ---------------------------------------------------------------------------
 * L81B2 ($81B2, bank 0C): _audio_init_common
 * Clears 15 bytes at audio_ram[$EC+$10..$EC+$1E] (SFX overlay fields).
 * ROM: LDY #$0F; X=$EC+$10; LDA #0; loop: STA $0500,X; INX; DEY; BNE.
 * ---------------------------------------------------------------------------*/
void mm2_audio_init_common_l81b2(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    uint8_t base = (uint8_t)(frame->zaudio_ram_ptr_lo_ec + 0x10u);
    uint8_t y = 0x0fu;
    do {
        frame->audio_ram_0500[(uint8_t)(base + (0x0fu - y))] = 0u;
        y = (uint8_t)(y - 1u);
    } while (y != 0u);
    /* One more: Y==0 means the loop ran 15 times (y=F,E,...,1, then exits) */
}

/* ---------------------------------------------------------------------------
 * L8211 ($8211, bank 0C): _redirect_channel_ram_pointers
 * Advances zaudio_ram_ptr_lo_ec ($EC) by $1F (step to next channel slot).
 * ROM: LDA #$1F; CLC; ADC $EC; STA $EC; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_redirect_l8211(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    frame->zaudio_ram_ptr_lo_ec = (uint8_t)(frame->zaudio_ram_ptr_lo_ec + 0x1fu);
}

/* ---------------------------------------------------------------------------
 * L8219 ($8219, bank 0C): _init_sfx_channel
 * Shifts zsfx_channel_e1 ($E1) right 4 times.
 * ROM: 4× LSR $E1; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_init_sfx_ch_l8219(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    frame->zsfx_channel_e1 = (uint8_t)(frame->zsfx_channel_e1 >> 4u);
}

/* ---------------------------------------------------------------------------
 * L8222 ($8222, bank 0C): _init_channel
 * Silences one APU channel.  ch_y==1 → noise (write $07 to APU_STATUS $4015).
 * Otherwise write $00 to SQ1_VOL[$4000+apu_x] and SQ1_SWEEP[$4001+apu_x].
 * Writes are queued on the frame via mm2_audio_apu_write().
 * ROM: CPY #$01; BEQ→$822F; LDA #$00; STA $4000,X; STA $4001,X; RTS.
 *      $822F: LDA #$07; STA $4015; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_init_channel_l8222(MM2FrameState *frame,
                                   uint8_t ch_y, uint8_t apu_x)
{
    if (frame == NULL) { return; }
    if (ch_y == 1u) {
        /* $822F: noise -- LDA #$07 / STA $4015 (leaves noise disabled). */
        mm2_audio_apu_write(frame, 0x4015u, 0x07u);
        return;
    }
    /* LDA #$00 / STA $4000,X / STA $4001,X */
    mm2_audio_apu_write(frame, (uint16_t)(0x4000u + apu_x), 0x00u);
    mm2_audio_apu_write(frame, (uint16_t)(0x4001u + apu_x), 0x00u);
}

/* ---------------------------------------------------------------------------
 * L8207 ($8207, bank 0C): _redirect_channel_ram_pointers_with_sfx
 * LSR zsfx_channel_e1 ($E1); if the shifted-out bit was 1, set bit7 of $E1
 * (restores the SFX-active marker).  Then advances $EC by $1F (L8211).
 * ROM: LSR $E1; BCC→L8211; LDA $E1; ORA #$80; STA $E1; [fall-L8211].
 * ---------------------------------------------------------------------------*/
void mm2_audio_redirect_sfx_l8207(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    uint8_t carry = frame->zsfx_channel_e1 & 0x01u;
    frame->zsfx_channel_e1 = (uint8_t)(frame->zsfx_channel_e1 >> 1u);
    if (carry != 0u) {
        frame->zsfx_channel_e1 |= 0x80u;
    }
    mm2_audio_redirect_l8211(frame);
}

/* ---------------------------------------------------------------------------
 * L816C ($816C, bank 0C): _handle_sfx_mute_channel
 * Checks audio_ram[$EC+10:11]; if non-zero -> _handle_sfx_mute_modulator.
 * Otherwise calls mm2_audio_init_channel_l8222(Y=$E5, X=$E6) to silence APU,
 * then checks audio_ram[$EC+0:1]; if non-zero -> the same modulator reload.
 * ROM: LDA $EC; CLC; ADC #$0A; TAX; LDA $0500,X; ORA $0501,X; BNE→L81C4;
 *      LDY $E5; LDX $E6; JSR $8222; LDX $EC; LDA $0500,X; ORA $0501,X; BNE→L81C4; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_sfx_mute_channel_l816c(MM2FrameState *frame,
                                       const uint8_t *bank_0c)
{
    uint8_t ec, x10;

    if (frame == NULL) { return; }
    ec  = frame->zaudio_ram_ptr_lo_ec;
    x10 = (uint8_t)(ec + 10u);

    /* A music note sounding on this channel: reload its modulator so the
     * interrupted note resumes correctly (ROM branches to L81C4). */
    if ((frame->audio_ram_0500[x10] | frame->audio_ram_0500[(uint8_t)(x10 + 1u)]) != 0u) {
        mm2_audio_handle_sfx_mute_modulator(frame, bank_0c);
        return;
    }

    /* LDY $E5; LDX $E6; JSR $8222 — silence the APU channel */
    mm2_audio_init_channel_l8222(frame, frame->zaudio_e5, frame->zsfx_apu_reg_e6);

    ec = frame->zaudio_ram_ptr_lo_ec;

    /* A music stream still loaded: same modulator reload. */
    if ((frame->audio_ram_0500[ec] | frame->audio_ram_0500[(uint8_t)(ec + 1u)]) != 0u) {
        mm2_audio_handle_sfx_mute_modulator(frame, bank_0c);
    }
}

/* ---------------------------------------------------------------------------
 * L8516 ($8516, bank 0C): _play_note_with_modulator
 * Clears bit7 of channel[$EC+$14] (modulator pitch frame/direction).
 * If bit7 of channel[$EC+$16] was set: load channel[$EC+zaudio_F4], mask to
 *   low nibble unless triangle channel (zmusic_channel_ee==2), store to [$1E].
 * Clears channel[$EC+$18..$1D]; sets channel[$EC+$1C]=$FF.
 * ROM: LDY #$14; LDA ($EC),Y; AND #$7F; STA ($EC),Y;
 *      LDY #$16; LDA ($EC),Y; ASL; BCC→@increase;
 *      LDY $F4; LDA ($EC),Y; LDX #$02; CPX $EE; BEQ→@is_tri; AND #$0F;
 *      @is_tri: LDY #$1E; STA ($EC),Y;
 *      @increase: LDX #$06; LDA #$00; LDY #$18;
 *      @loop: STA ($EC),Y; INY; DEX; BNE→@loop;
 *      LDA #$FF; LDY #$1C; STA ($EC),Y; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_play_note_modulator_l8516(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    uint8_t ec = frame->zaudio_ram_ptr_lo_ec;

    /* Clear bit7 of channel[$14] */
    frame->audio_ram_0500[(uint8_t)(ec + 0x14u)] &= 0x7fu;

    /* Test bit7 of channel[$16] (modulator volume envelope direction) */
    uint8_t ch16 = frame->audio_ram_0500[(uint8_t)(ec + 0x16u)];
    if ((ch16 & 0x80u) != 0u) {
        uint8_t f4 = frame->obj_00f0[4]; /* zaudio_F4 */
        uint8_t v  = frame->audio_ram_0500[(uint8_t)(ec + f4)];
        if (frame->zmusic_channel_ee != 2u) {
            v &= 0x0fu;
        }
        frame->audio_ram_0500[(uint8_t)(ec + 0x1eu)] = v;
    }

    /* Zero channel[$18..$1D] (6 bytes via LDX #6 / DEX / BNE loop) */
    {
        uint8_t i;
        for (i = 0u; i < 6u; i++) {
            frame->audio_ram_0500[(uint8_t)(ec + 0x18u + i)] = 0u;
        }
    }
    /* Set channel[$1C] = $FF (apu register hi flag override) */
    frame->audio_ram_0500[(uint8_t)(ec + 0x1cu)] = 0xffu;
}

/* ---------------------------------------------------------------------------
 * L8556 ($8556, bank 0C): _audio_cmd_jmp
 * 6502: pops JSR return address (= table base − 1) from stack, reads the
 * 16-bit target at table[cmd_x*2 .. +1], stores in zaudio_F4/F5, jumps.
 * C model: reads target from bank_0c[table_addr−$8000 + cmd_x*2 .. +1] and
 * stores in obj_00f0[4:5] (zaudio_F4/F5).  Actual dispatch is left to caller.
 * ROM: TXA; ASL; TAY; INY; PLA→$F4; PLA→$F5;
 *      LDA ($F4),Y; TAX; INY; LDA ($F4),Y; STA $F5; STX $F4; JMP ($F4).
 * ---------------------------------------------------------------------------*/
void mm2_audio_cmd_jmp_l8556(MM2FrameState *frame, const uint8_t *bank_0c,
                               uint8_t cmd_x, uint16_t table_addr)
{
    if (frame == NULL || bank_0c == NULL) { return; }
    if (table_addr < 0x8000u || table_addr >= 0xc000u) { return; }
    uint16_t off = (uint16_t)(table_addr - 0x8000u) + (uint16_t)(cmd_x * 2u);
    if (off + 1u >= 0x4000u) { return; }
    uint16_t target = (uint16_t)bank_0c[off]
                      | ((uint16_t)bank_0c[off + 1u] << 8u);
    frame->obj_00f0[4] = (uint8_t)(target & 0xffu);        /* zaudio_F4 */
    frame->obj_00f0[5] = (uint8_t)((target >> 8u) & 0xffu); /* zaudio_F5 */
}

/* ── SFX stream interpreter ────────────────────────────────────────────────
 * The SFX side mirrors the music side but reads from its own pointer
 * (zsfx_pointers, $F0/$F1) and uses the $10-$13 channel fields rather than
 * $09-$0C.  Its command table is the second inline jump table ($85C5 in
 * MM2, $95D1 in MM1), modelled here as a switch.
 * A byte with bit7 SET is a note; bit7 clear is a command index.
 */

static void mm2_audio_read_sfx_data(MM2FrameState *frame, const uint8_t *bank_0c);

/* _handle_sfx_mute_modulator: reload ch[$14..$17] from the modulator table for
 * the index in ch[$06], used when an SFX takes over a channel mid-note. */
static void mm2_audio_handle_sfx_mute_modulator(MM2FrameState *frame,
                                                 const uint8_t *bank_0c)
{
    uint16_t src;
    uint8_t  idx, i;

    src = (uint16_t)(((uint16_t)frame->audio_ram_0500[0x7Du] << 8) |
                      frame->audio_ram_0500[0x7Cu]);
    idx = (uint8_t)(*ch(frame, 0x06u) & 0x1Fu);
    src = (uint16_t)(src + (uint16_t)((uint16_t)idx * 4u));
    for (i = 0u; i < 4u; ++i) {
        *ch(frame, (uint8_t)(0x14u + i)) =
            audio_read_bank(bank_0c, (uint16_t)(src + i));
    }
}

/* _sfx_cmd: the seven handlers behind the jump table at $85C5. */
static void mm2_audio_sfx_cmd(MM2FrameState *frame, const uint8_t *bank_0c,
                               uint8_t cmd)
{
    uint8_t v;

    switch (cmd) {
    case 0x00u:  /* _sfx_cmd_frame — how many frames this step lasts */
        frame->obj_00f0[2] = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        break;

    case 0x01u:  /* _sfx_cmd_pitch_envelope */
        *ch(frame, 0x10u) = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        break;

    case 0x02u:  /* _sfx_cmd_duty_cycle — top two bits of ch[$13] */
        v = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        *ch(frame, 0x13u) = (uint8_t)((*ch(frame, 0x13u) & 0x3Fu) | v);
        break;

    case 0x03u:  /* _sfx_cmd_volume — whole byte on triangle, low six bits else */
        v = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        *ch(frame, 0x13u) = (frame->zmusic_channel_ee == 2u)
                          ? v
                          : (uint8_t)((*ch(frame, 0x13u) & 0xC0u) | v);
        break;

    case 0x04u: { /* _sfx_cmd_loop */
        uint8_t count = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        if (count != 0u) {
            if (count == frame->obj_00f0[3]) {        /* zsfx_loop */
                uint16_t p;
                frame->obj_00f0[3] = 0u;
                p = (uint16_t)(((uint16_t)frame->obj_00f0[1] << 8) |
                                frame->obj_00f0[0]);
                p = (uint16_t)(p + 2u);               /* skip the target */
                frame->obj_00f0[0] = (uint8_t)p;
                frame->obj_00f0[1] = (uint8_t)(p >> 8);
                break;
            }
            frame->obj_00f0[3] = (uint8_t)(frame->obj_00f0[3] + 1u);
        }
        /* Infinite loop, or another pass: jump to the stored address. */
        {
            uint8_t lo = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
            uint8_t hi = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
            frame->obj_00f0[1] = hi;
            frame->obj_00f0[0] = lo;
        }
        break;
    }

    case 0x05u: { /* _sfx_cmd_modulator — four bytes straight into ch[$14..$17] */
        uint8_t i;
        for (i = 0x14u; i < 0x18u; ++i) {
            *ch(frame, i) = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        }
        break;
    }

    case 0x06u: { /* _sfx_cmd_end — hand the channel back to the music */
        uint16_t p = (uint16_t)(((uint16_t)frame->obj_00f0[1] << 8) |
                                 frame->obj_00f0[0]);
        p = (uint16_t)(p - 1u);
        frame->obj_00f0[0] = (uint8_t)p;
        frame->obj_00f0[1] = (uint8_t)(p >> 8);

        frame->zaudio_header_e0    &= 0x0Fu;
        frame->zsfx_channel_e1      = 0x00u;
        frame->zundo_sfx_channel_ef = (uint8_t)(frame->zundo_sfx_channel_ef & 0xFEu);

        if ((*ch(frame, 0x0Au) | *ch(frame, 0x0Bu)) == 0u) {
            /* No music note pending: silence the channel. */
            mm2_audio_init_channel_l8222(frame, frame->zmusic_channel_ee,
                                         (uint8_t)(frame->zmusic_apu_reg_eb + 2u));
            if ((*ch(frame, 0x00u) | *ch(frame, 0x01u)) == 0u) {
                return;   /* no music stream either -- nothing to resume */
            }
        }
        /* @return_play_music: restore the music note that was interrupted. */
        mm2_audio_handle_modulator_data(frame, bank_0c,
                                        (uint8_t)(*ch(frame, 0x06u) & 0x1Fu));
        AF4(frame) = 0x0Cu;
        mm2_audio_play_note_modulator_l8516(frame);
        return;   /* the stream is finished; do not keep reading */
    }

    default:
        return;   /* unknown command: stop rather than run off the stream */
    }

    mm2_audio_read_sfx_data(frame, bank_0c);
}

/* _read_sfx_data: decode one byte of the SFX stream.
 * bit7 set -> note (low nibble $0F means a tied note), else a command index. */
static void mm2_audio_read_sfx_data(MM2FrameState *frame, const uint8_t *bank_0c)
{
    uint8_t b = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);

    if ((b & 0x80u) == 0u) {           /* ASL / BCS: bit7 clear -> command */
        mm2_audio_sfx_cmd(frame, bank_0c, b);
        return;
    }

    if ((uint8_t)(b & 0x0Fu) == 0x0Fu) {
        /* Tied note: consume the operand, then retrigger without resetting the
         * cached period-hi. */
        (void)mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
        mm2_audio_play_note_with_tied(frame);
        return;
    }

    AF4(frame) = (uint8_t)(b & 0x07u);
    *ch(frame, 0x11u) = mm2_audio_read_sfx_byte_l86a0(frame, bank_0c);
    *ch(frame, 0x12u) = AF4(frame);
    AF4(frame) = 0x13u;
    mm2_audio_play_note_modulator_l8516(frame);
    mm2_audio_break_frame(frame);
}

/* ---------------------------------------------------------------------------
 * L856D ($856D, bank 0C): _handle_sfx.
 *
 * zsfx_frame ($F2) is the per-step countdown ticked down in _audio_processing's
 * epilogue.  While it is zero the stream advances -- _read_sfx_data decodes the
 * next note or command; once a step has set a frame count the effect just holds
 * its note, running the modulator/pitch chain each frame.
 * ---------------------------------------------------------------------------*/
void mm2_audio_handle_sfx_l856d(MM2FrameState *frame, const uint8_t *bank_0c)
{
    if (frame == NULL) { return; }

    if (frame->obj_00f0[2] == 0u) {           /* zsfx_frame */
        mm2_audio_read_sfx_data(frame, bank_0c);
        return;
    }

    /* @nz: nothing sounding on this channel means the effect is done. */
    if ((*ch(frame, 0x11u) | *ch(frame, 0x12u)) == 0u) {
        return;
    }

    /* @undone: hold the note.  ch[$13] carries the SFX duty/volume; the
     * triangle uses the whole byte, everything else just the volume nibble.
     * F5 bit7 selects the SFX field group ($11/$12 rather than $0A/$0B) inside
     * the pitch chain. */
    {
        uint8_t vol = *ch(frame, 0x13u);
        if (frame->zmusic_channel_ee != 2u) { vol &= 0x0Fu; }
        AF4(frame) = vol;
        AF5(frame) = (uint8_t)(0x13u | 0x80u);
        mm2_audio_handle_modulator_volume_envelope(frame);
    }
}

/* ---------------------------------------------------------------------------
 * L86A0 ($86A0, bank 0C): _read_next_sfx_data
 * Reads one byte from the SFX stream at obj_00f0[0:1] ($F0/$F1), advances ptr.
 * ROM: LDY #$00; LDA ($F0),Y; TAX; LDA #$01; CLC; ADC $F0; STA $F0;
 *      LDA #$00; ADC $F1; STA $F1; TXA; RTS.
 * ---------------------------------------------------------------------------*/
uint8_t mm2_audio_read_sfx_byte_l86a0(MM2FrameState *frame,
                                        const uint8_t *bank_0c)
{
    if (frame == NULL) { return 0u; }
    uint16_t ptr = (uint16_t)frame->obj_00f0[0]
                   | ((uint16_t)frame->obj_00f0[1] << 8u);
    uint8_t  byte = audio_read_bank(bank_0c, ptr);
    ptr = (uint16_t)(ptr + 1u);
    frame->obj_00f0[0] = (uint8_t)(ptr & 0xffu);
    frame->obj_00f0[1] = (uint8_t)((ptr >> 8u) & 0xffu);
    return byte;
}

/* ---------------------------------------------------------------------------
 * L8935 ($8935, bank 0C): _read_next_music_data
 * Reads channel[$EC+0:1] as 16-bit data-stream ptr, stores in F4/F5, reads
 * the byte at that address, advances ptr by 1, returns byte.
 * ROM: LDY #$00; LDA ($EC),Y→$F4; INY; LDA ($EC),Y→$F5;
 *      DEY; LDA ($F4),Y; TAX; advance ptr via ($EC),Y; TXA; RTS.
 * ---------------------------------------------------------------------------*/
uint8_t mm2_audio_read_music_byte_l8935(MM2FrameState *frame,
                                         const uint8_t *bank_0c)
{
    if (frame == NULL) { return 0u; }
    uint8_t  ec     = frame->zaudio_ram_ptr_lo_ec;
    uint8_t  ptr_lo = frame->audio_ram_0500[(uint8_t)(ec + 0u)];
    uint8_t  ptr_hi = frame->audio_ram_0500[(uint8_t)(ec + 1u)];
    uint16_t ptr    = (uint16_t)ptr_lo | ((uint16_t)ptr_hi << 8u);

    frame->obj_00f0[4] = ptr_lo; /* zaudio_F4 */
    frame->obj_00f0[5] = ptr_hi; /* zaudio_F5 */

    uint8_t byte = audio_read_bank(bank_0c, ptr);

    ptr = (uint16_t)(ptr + 1u);
    frame->audio_ram_0500[(uint8_t)(ec + 0u)] = (uint8_t)(ptr & 0xffu);
    frame->audio_ram_0500[(uint8_t)(ec + 1u)] = (uint8_t)((ptr >> 8u) & 0xffu);

    return byte;
}

/* ---------------------------------------------------------------------------
 * L8954 ($8954, bank 0C): _calc_note_length
 * Multiplies note_len_base by channel[$EC+4] (tempo), storing the 16-bit
 * result in channel[$EC+2:3] and in zaudio_F4/F5.
 * ROM: STA $F4; LDA #0; STA $F5; LDY #$04; LDA ($EC),Y; TAY;
 *      LDA #0; @loop: CLC; ADC $F4; BCC→skip; INC $F5; skip: DEY; BNE @loop;
 *      LDY #$02; STA ($EC),Y; INY; LDA $F5; STA ($EC),Y; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_calc_note_len_l8954(MM2FrameState *frame, uint8_t note_len_base)
{
    if (frame == NULL) { return; }
    uint8_t ec = frame->zaudio_ram_ptr_lo_ec;

    frame->obj_00f0[4] = note_len_base; /* zaudio_F4 */
    frame->obj_00f0[5] = 0u;            /* zaudio_F5 */

    uint8_t tempo  = frame->audio_ram_0500[(uint8_t)(ec + 4u)];
    uint8_t result_lo = 0u;
    uint8_t result_hi = 0u;

    if (tempo != 0u) {
        uint8_t y = tempo;
        do {
            uint16_t sum = (uint16_t)result_lo + note_len_base;
            result_lo = (uint8_t)(sum & 0xffu);
            result_hi = (uint8_t)(result_hi + (uint8_t)(sum >> 8u));
            y = (uint8_t)(y - 1u);
        } while (y != 0u);
    }

    frame->obj_00f0[4] = result_lo; /* zaudio_F4 = result lo (STA $F4 at end) */
    frame->obj_00f0[5] = result_hi; /* zaudio_F5 */
    frame->audio_ram_0500[(uint8_t)(ec + 2u)] = result_lo;
    frame->audio_ram_0500[(uint8_t)(ec + 3u)] = result_hi;
}

/* ---------------------------------------------------------------------------
 * L88A9 ($88A9, bank 0C): _init_volume_envelope
 * Clears channel[$EC+$0E]; sets low nibble of channel[$EC+$0F] to $0F (if
 * zaudio_F4 bit7 set = decay) or $00 (if bit7 clear = attack); updates F4.
 * ROM: LDA #0; LDY #$0E; STA ($EC),Y; LDA $F4; BPL→@increase;
 *      LDA #$0F; JMP @decay; @increase: LDA #0; @decay: STA $F4;
 *      LDY #$0F; LDA ($EC),Y; AND #$F0; ORA $F4; STA ($EC),Y; RTS.
 * ---------------------------------------------------------------------------*/
void mm2_audio_init_vol_envelope_l88a9(MM2FrameState *frame)
{
    if (frame == NULL) { return; }
    uint8_t ec = frame->zaudio_ram_ptr_lo_ec;

    frame->audio_ram_0500[(uint8_t)(ec + 0x0eu)] = 0u;

    uint8_t f4    = frame->obj_00f0[4]; /* zaudio_F4 */
    uint8_t nibble = ((f4 & 0x80u) != 0u) ? 0x0fu : 0x00u;
    frame->obj_00f0[4] = nibble;

    uint8_t ch0f = frame->audio_ram_0500[(uint8_t)(ec + 0x0fu)];
    frame->audio_ram_0500[(uint8_t)(ec + 0x0fu)] = (uint8_t)((ch0f & 0xf0u) | nibble);
}

/* ---------------------------------------------------------------------------
 * L88E1 ($88E1, bank 0C): _handle_modulator_data
 * Computes source = amodulation_pointers + mod_x*4, reads 4 bytes from ROM
 * into channel[$EC+$14..$17].  Updates zaudio_F4/F5 (obj_00f0[4:5]).
 * ROM: TXA; BEQ→@zmod; LDA #0; @loop4: CLC; ADC #4; DEX; BNE @loop4;
 *      @zmod: CLC; ADC $057C; STA $F4; LDA #0; ADC $057D; STA $F5;
 *      LDX #0; LDY #$14; @loop: LDA ($F4,X); STA ($EC),Y; INY; CPY #$18;
 *      BNE→@undone; RTS;
 *      @undone: LDA #1; CLC; ADC $F4; STA $F4; LDA #0; ADC $F5; STA $F5;
 *               JMP @loop.
 * ---------------------------------------------------------------------------*/
void mm2_audio_modulator_data_l88e1(MM2FrameState *frame,
                                     const uint8_t *bank_0c, uint8_t mod_x)
{
    if (frame == NULL) { return; }

    /* Compute offset = mod_x × 4 (TXA; BEQ @zmod; LDA #0; loop: CLC; ADC #4) */
    uint8_t offset = 0u;
    if (mod_x != 0u) {
        uint8_t x = mod_x;
        do {
            offset = (uint8_t)(offset + 4u);
            x = (uint8_t)(x - 1u);
        } while (x != 0u);
    }

    /* CLC; ADC $057C/$057D → F4/F5 = amodulation_pointers + offset */
    uint8_t  mod_lo  = frame->audio_ram_0500[0x7cu]; /* $057C */
    uint8_t  mod_hi  = frame->audio_ram_0500[0x7du]; /* $057D */
    uint16_t src     = (uint16_t)((uint16_t)mod_hi << 8u) | mod_lo;
    src = (uint16_t)(src + offset);
    frame->obj_00f0[4] = (uint8_t)(src & 0xffu);
    frame->obj_00f0[5] = (uint8_t)((src >> 8u) & 0xffu);

    /* Copy 4 bytes from ROM[src] to channel[$EC+$14..$17] */
    audio_modulator_copy(frame, bank_0c);
}

/* ---------------------------------------------------------------------------
 * L8903 ($8903, bank 0C): alternate entry into _handle_modulator_data body
 * ROM: $18 (CLC); $D0 $01 (BNE +1 → $8907); $60 (RTS).
 * CLC does not set Z, so BNE is always taken (jumps to $8907 = @undone of
 * L88E1): advance F4/F5 by 1 and re-enter the modulator copy loop.
 * C model: advance F4/F5 by 1 then copy remaining bytes via audio_modulator_copy.
 * ---------------------------------------------------------------------------*/
void mm2_audio_modulator_entry_l8903(MM2FrameState *frame,
                                      const uint8_t *bank_0c)
{
    if (frame == NULL) { return; }
    /* CLC (implicit); BNE → $8907 (@undone): LDA #1; CLC; ADC $F4; STA $F4 ... */
    uint16_t ptr = (uint16_t)frame->obj_00f0[4]
                   | ((uint16_t)frame->obj_00f0[5] << 8u);
    ptr = (uint16_t)(ptr + 1u);
    frame->obj_00f0[4] = (uint8_t)(ptr & 0xffu);
    frame->obj_00f0[5] = (uint8_t)((ptr >> 8u) & 0xffu);
    audio_modulator_copy(frame, bank_0c);
}

/* ---------------------------------------------------------------------------
 * L86D3 ($86D3, bank 0C): _play_note
 * Decrements note-length counter channel[$EC+2:3] by 4.  If reaches zero:
 *   clears triplet bit in channel[$EC+5] and calls _read_music_data (L8706).
 * If still playing and channel[$EC+10:11]==0: REST (silent frame, return).
 * The still-playing path runs _handle_played (envelope/pitch + APU writes).
 * ---------------------------------------------------------------------------*/
void mm2_audio_play_note_l86d3(MM2FrameState *frame, const uint8_t *bank_0c)
{
    if (frame == NULL) { return; }
    uint8_t ec  = frame->zaudio_ram_ptr_lo_ec;
    uint8_t nlo = frame->audio_ram_0500[(uint8_t)(ec + 2u)];
    uint8_t nhi = frame->audio_ram_0500[(uint8_t)(ec + 3u)];

    if ((nlo | nhi) != 0u) {
        /* Decrement 16-bit note length by 4 */
        uint8_t borrow = (nlo < 4u) ? 1u : 0u;
        nlo = (uint8_t)(nlo - 4u);
        nhi = (uint8_t)(nhi - borrow);
        frame->audio_ram_0500[(uint8_t)(ec + 2u)] = nlo;
        frame->audio_ram_0500[(uint8_t)(ec + 3u)] = nhi;

        if ((nlo | nhi) != 0u) {
            /* Note still playing: check for REST */
            if ((frame->audio_ram_0500[(uint8_t)(ec + 10u)] |
                 frame->audio_ram_0500[(uint8_t)(ec + 11u)]) == 0u) {
                return; /* REST: channel silent this tick */
            }
            /* JMP _handle_played: the note is still sounding, so run the
             * per-frame envelope/pitch chain that emits the APU registers. */
            mm2_audio_handle_played(frame);
            return;
        }
    }

    /* @done: note expired — clear triplet bit, read next music data */
    frame->audio_ram_0500[(uint8_t)(ec + 5u)] &= 0x7fu;
    mm2_audio_read_music_data_l8706(frame, bank_0c);
}

/* ---------------------------------------------------------------------------
 * L8706 ($8706, bank 0C): _read_music_data
 * Reads one byte from the channel music stream via L8935, decodes:
 *   hi-nibble==0   -> command byte; dispatched via the table at $87C3.
 *   hi-nibble==$20 -> tied-note prefix: recurse, then apply the tie.
 *   hi-nibble==$30 -> set triplet flag in channel[$EC+5]; recurse.
 *   otherwise      -> regular note; length via L8954, then _handle_note_common.
 * ---------------------------------------------------------------------------*/
static void mm2_audio_music_cmd(MM2FrameState *frame, const uint8_t *bank_0c,
                                 uint8_t cmd);

void mm2_audio_read_music_data_l8706(MM2FrameState *frame,
                                      const uint8_t *bank_0c)
{
    uint8_t byte_x, hi;

    if (frame == NULL || bank_0c == NULL) { return; }

    byte_x = mm2_audio_read_music_byte_l8935(frame, bank_0c);
    hi     = (uint8_t)(byte_x & 0xF0u);

    if (hi == 0u) {                       /* command */
        mm2_audio_music_cmd(frame, bank_0c, byte_x);
        return;
    }

    if (hi == 0x20u) {                    /* tied-note prefix */
        uint8_t tie = (uint8_t)(byte_x & 0x07u);
        mm2_audio_read_music_data_l8706(frame, bank_0c);
        /* _handle_note_tied: ROR x4 then AND #$E0 leaves the input's low three
         * bits in bits 7-5, i.e. a shift of 5 -- not 4, which would drop bit0
         * off the bottom of the mask and halve every tie value. */
        tie = (uint8_t)((tie << 5) & 0xE0u);
        *ch(frame, 0x06u) = (uint8_t)((*ch(frame, 0x06u) & 0x1Fu) | tie);
        return;
    }

    if (hi == 0x30u) {                    /* set triplet flag, then re-read */
        *ch(frame, 0x05u) |= 0x80u;
        mm2_audio_read_music_data_l8706(frame, bank_0c);
        return;
    }

    /* Regular note: bits 7-5 index the note-length table, bits 4-0 the pitch.
     * ROM: TXA / ROL x4 / AND #$07.  Four rotations through carry leave the
     * ORIGINAL bits 7-6-5 in bits 2-1-0, so the index is (byte >> 5) & 7, not
     * >> 4.  Getting it wrong picks a note length one table step too long
     * (index 6 = 32 rather than index 3 = 4), so every note sustained about 8x
     * and the stream never advanced past its first note.  The incoming carry
     * lands in bit 3 and is masked off, so it cannot affect the result. */
    {
        uint8_t len_idx = (uint8_t)((byte_x >> 5) & 0x07u);
        mm2_audio_calc_note_len_l8954(frame,
            audio_read_bank(bank_0c,
                (uint16_t)(s_layout->regular_note_table + len_idx)));
        mm2_audio_handle_note_common(frame, bank_0c, byte_x);
    }
}

/* _music_cmd: the ten handlers behind the jump table at $87C3.  Each reads its
 * operand bytes from the stream and then continues interpreting, so a run of
 * commands is consumed in one call. */
static void mm2_audio_music_cmd(MM2FrameState *frame, const uint8_t *bank_0c,
                                 uint8_t cmd)
{
    uint8_t v;

    switch (cmd) {
    case 0x00u:  /* _cmd_tempo */
        *ch(frame, 0x04u) = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        break;

    case 0x01u:  /* _cmd_pitch_envelope */
        *ch(frame, 0x09u) = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        break;

    case 0x02u:  /* _cmd_duty_cycle — top two bits of ch[$0C] */
        v = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        *ch(frame, 0x0Cu) = (uint8_t)((*ch(frame, 0x0Cu) & 0x3Fu) | v);
        break;

    case 0x03u:  /* _cmd_volume — low six bits, or the whole byte on triangle */
        v = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        *ch(frame, 0x0Cu) = (frame->zmusic_channel_ee == 2u)
                          ? v
                          : (uint8_t)((*ch(frame, 0x0Cu) & 0xC0u) | v);
        break;

    case 0x04u: { /* _cmd_loop */
        uint8_t count = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        uint8_t lo, hi2;
        if (count != 0u) {
            uint8_t seen = (uint8_t)(*ch(frame, 0x05u) & 0x7Fu);
            if (count == seen) {
                /* Loop finished: clear the counter and skip the target. */
                uint16_t sum;
                *ch(frame, 0x05u) &= 0x80u;
                sum = (uint16_t)(*ch(frame, 0x00u) + 2u);
                *ch(frame, 0x00u) = (uint8_t)sum;
                *ch(frame, 0x01u) = (uint8_t)(*ch(frame, 0x01u) +
                                              ((sum >> 8) & 1u));
                break;
            }
            *ch(frame, 0x05u) = (uint8_t)((*ch(frame, 0x05u) & 0x80u) |
                                          (uint8_t)(seen + 1u));
        }
        /* Infinite loop, or another pass: jump to the stored address. */
        lo  = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        hi2 = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        *ch(frame, 0x00u) = lo;
        *ch(frame, 0x01u) = hi2;
        break;
    }

    case 0x05u: { /* _cmd_base_note — select the octave's frequency table */
        uint16_t sum;
        v   = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        sum = (uint16_t)((uint16_t)(uint8_t)(v << 1) +
                         (uint8_t)(s_layout->base_note_table & 0xFFu));
        *ch(frame, 0x07u) = (uint8_t)sum;
        *ch(frame, 0x08u) = (uint8_t)((s_layout->base_note_table >> 8) +
                                      ((sum >> 8) & 1u));
        break;
    }

    case 0x06u:  /* _cmd_dotted_note_set */
        v = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        mm2_audio_calc_note_len_l8954(frame,
            audio_read_bank(bank_0c,
                (uint16_t)(s_layout->dotted_note_table +
                           (uint8_t)((v >> 5) & 0x07u))));  /* ROL x4, see above */
        mm2_audio_handle_note_common(frame, bank_0c, v);
        return;   /* _handle_note_common ends the run */

    case 0x07u:  /* _cmd_volume_envelope */
        v = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        *ch(frame, 0x0Du) = v;
        *ch(frame, 0x0Fu) = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        AF4(frame) = v;
        if ((uint8_t)(v & 0x7Fu) != 0u) { mm2_audio_init_volume_envelope(frame); }
        break;

    case 0x08u:  /* _cmd_modulator */
        v = mm2_audio_read_music_byte_l8935(frame, bank_0c);
        *ch(frame, 0x06u) = (uint8_t)((*ch(frame, 0x06u) & 0xE0u) | v);
        if ((frame->zundo_sfx_channel_ef & 1u) == 0u) {
            mm2_audio_handle_modulator_data(frame, bank_0c, v);
        }
        break;

    case 0x09u:  /* _cmd_music_end */
        *ch(frame, 0x00u) = 0u;
        *ch(frame, 0x01u) = 0u;
        frame->zaudio_header_e0 &= 0xF0u;
        if ((frame->zundo_sfx_channel_ef & 1u) == 0u) {
            mm2_audio_init_channel_l8222(frame, frame->zmusic_channel_ee,
                                         (uint8_t)(frame->zmusic_apu_reg_eb + 2u));
        }
        return;   /* the stream is over; do not keep reading */

    default:
        return;   /* unknown command: stop rather than run off the stream */
    }

    mm2_audio_read_music_data_l8706(frame, bank_0c);
}

/* ---------------------------------------------------------------------------
 * L86B4 ($86B4, bank 0C): _music_playingmulticheck
 * Calls _music_playing (L86C3, inlined here) once if zmusic_multispeed==0,
 * or exactly zmusic_multispeed times via a PHA/JSR/PLA/SEC/SBC/#1/BNE loop.
 * _music_playing: checks triplet flag (channel[$EC+5] bit7) and zaudio_frame
 * parity to decide calling _play_note (L86D3) once or twice.
 * ---------------------------------------------------------------------------*/
void mm2_audio_multiplay_check_l86b4(MM2FrameState *frame,
                                      const uint8_t *bank_0c)
{
    if (frame == NULL) { return; }

    /* Inline _music_playing (L86C3): triplet-aware wrapper for _play_note */
    /* Returns true if it should be called again (always false here — it
     * returns after processing). */
    uint8_t count = frame->zmusic_multispeed_e7;

    do {
        uint8_t ec  = frame->zaudio_ram_ptr_lo_ec;
        uint8_t ch5 = frame->audio_ram_0500[(uint8_t)(ec + 5u)];

        /* ASL channel[5]: bit7 (triplet flag) → carry */
        if ((ch5 & 0x80u) != 0u) {
            /* Triplet active: check frame parity */
            if ((frame->zaudio_frame_ea & 0x01u) != 0u) {
                /* Odd frame + triplet: JSR _play_note (call), then fall-through */
                mm2_audio_play_note_l86d3(frame, bank_0c);
            }
            /* Even frame OR after odd-frame first call: call _play_note */
        }
        mm2_audio_play_note_l86d3(frame, bank_0c);

        if (count == 0u) { break; }
        count = (uint8_t)(count - 1u);
    } while (count != 0u);
}

/* ---------------------------------------------------------------------------
 * _mute_sfx / _mute_music — the $FE and $FF audio commands.
 *
 * Both clear their half of zaudio_header's priority nibble (SFX in the high
 * nibble, music in the low one) so the next track of that kind is accepted
 * regardless of what was playing, then tear down the per-channel state.
 *
 * These emit no APU traffic themselves: they reset engine state, and the
 * silence reaches the APU on the next _audio_processing pass when the affected
 * channels fall through to _init_channel. That matches the ROM, which writes
 * nothing to $4000-$4017 around its own startup mutes.
 * ---------------------------------------------------------------------------*/
void mm2_audio_mute_sfx(MM2FrameState *frame, const uint8_t *bank_0c)
{
    if (frame == NULL) { return; }

    frame->zaudio_header_e0 &= 0x0Fu;
    frame->zaudio_e5         = 0x04u;
    frame->zsfx_apu_reg_e6   = 0x02u;

    /* $E5 IS the loop counter (`DEC $E5 / BNE` at $815D), so it counts
     * 4,3,2,1 across the channels -- and _handle_sfx_mute_channel passes it to
     * L8222 as the channel number (`LDY $E5; LDX $E6; JSR $8222`), where
     * `CPY #$01` selects the noise channel's `STA $4015` instead of a period
     * write.  Running this as a plain 4-iteration loop left $E5 pinned at 4,
     * so the noise channel was silenced with `400E/400F = 0` where the ROM
     * writes `4015:07` (probe_apu: crashman 1661, metalman 9983, airman
     * 15451).  It also has to end at 0, which later reads of $E5 depend on. */
    do {
        /* LDA zsfx_channel / LSR / BCC: tests bit0 without consuming it --
         * _redirect_channel_ram_pointers_with_sfx does the actual shift. */
        if ((frame->zsfx_channel_e1 & 1u) != 0u) {
            mm2_audio_init_common_l81b2(frame);
            mm2_audio_sfx_mute_channel_l816c(frame, bank_0c);
        }
        mm2_audio_redirect_sfx_l8207(frame);
        frame->zsfx_apu_reg_e6 = (uint8_t)(frame->zsfx_apu_reg_e6 + 4u);
        frame->zaudio_e5--;
    } while (frame->zaudio_e5 != 0u);

    frame->zsfx_channel_e1      = 0x00u;
    frame->zundo_sfx_channel_ef = 0x00u;
    frame->zplayback_flag_e4    = 0x00u;
}

void mm2_audio_mute_music(MM2FrameState *frame)
{
    if (frame == NULL) { return; }

    frame->zaudio_header_e0    &= 0xF0u;
    frame->zmusic_multispeed_e7 = 0x00u;
    frame->zfade_rate_e8        = 0x00u;
    frame->zaudio_e5            = 0x04u;

    /* Same `DEC $E5 / BNE` loop ($81A7).  This one writes no APU registers,
     * but it must still leave $E5 at 0 the way the ROM does. */
    do {
        *ch(frame, 0x00u) = 0u;      /* clear the channel's stream pointer */
        *ch(frame, 0x01u) = 0u;
        mm2_audio_redirect_l8211(frame);
        frame->zaudio_e5--;
    } while (frame->zaudio_e5 != 0u);

    frame->zplayback_flag_e4 = 0x00u;
}

/* ---------------------------------------------------------------------------
 * L8003 ($8003, bank 0C): _nmi_audio_track_queue — start a track.
 *
 * Called from the NMI handler once per queued track id.  Ids $FC-$FF are
 * commands (multispeed, fade, mute SFX, mute music); anything else indexes
 * track_pointers ($8A50 in MM2 bank 0C, $9A60 in MM1 bank 4), a table of 16-bit pointers to track
 * headers.  A header is:
 *   +0 : channel/priority byte -- low nibble = music priority, high nibble =
 *        SFX priority; zero low nibble means this is an SFX, not music
 *   +1 : (SFX only) channel bitmask
 *   +2.. : four 2-byte channel stream pointers, then the modulator pointer
 *
 * A new track only takes over if its priority is >= the priority currently
 * held in zaudio_header ($E0); that is what stops a stage tune from being
 * stomped by every pickup jingle.
 *
 * This is the routine that loads ch[0]/ch[1] for each channel, so nothing
 * plays at all until it runs.
 * ---------------------------------------------------------------------------*/

void mm2_audio_track_queue_l8003(MM2FrameState *frame, const uint8_t *bank_0c,
                                  uint8_t track_id)
{
    /* MM2's NMI (LD08D) always calls in with Y = $A0 ($D0B7: LDY #$A0). */
    mm2_audio_track_queue_y(frame, bank_0c, track_id, 0xA0u);
}

void mm2_audio_track_queue_y(MM2FrameState *frame, const uint8_t *bank_0c,
                             uint8_t track_id, uint8_t y)
{
    uint16_t tp;
    uint8_t  hdr0, prio;

    if (frame == NULL || bank_0c == NULL) { return; }

    /* $FC-$FF are commands rather than track indices.  $FE/$FF run the lifted
     * mute routines below.  $FC (multispeed) and $FD (fade) are accepted and
     * ignored: _music_playmultispeed and _music_fade_in_out are not lifted, and
     * neither is reached by any tape captured so far -- zmusic_playmultispeed
     * and zfade_in_out_rate stay 0, which is the state the engine already
     * handles. */
    if (track_id == 0xFCu) {                       /* music_playmultispeed */
        return;
    }
    if (track_id == 0xFDu) {                       /* music_fade_in_out */
        /* $812D: STY $E8 / LDA #$01 STA $E9 / LDA $EA AND #$01 STA $EA.
         * In MM2, Y is $A0, set by LD08D just before the call ($D0B7:
         * LDY #$A0), so the rate is $20 with bit7 marking a fade OUT; MM1
         * loads Y from a variable.  Resetting $EA is what puts the fade steps on the ROM's frames: the epilogue steps the
         * level when $EA reaches the rate, and the attenuation is already
         * applied.  This was a no-op ("not reached by any tape captured so
         * far") until wilyStages, which pushes $FD at frame 1765. */
        if (s_layout->fade_ignores_while_fading && frame->zfade_rate_e8 != 0u) {
            return;                                /* MM1: LDA $E8 / BNE @skip */
        }
        frame->zfade_rate_e8    = y;
        frame->zfade_level_e9   = 0x01u;
        frame->zaudio_frame_ea &= 0x01u;
        return;
    }
    if (track_id == 0xFEu || track_id == 0xFFu) {  /* mute_sfx / mute_music */
        frame->zplayback_flag_e4    = 0x01u;
        frame->zaudio_ram_ptr_lo_ec = 0x00u;
        if (track_id == 0xFEu) { mm2_audio_mute_sfx(frame, bank_0c); }
        else                   { mm2_audio_mute_music(frame); }
        return;
    }

    /* ASL / TAX / LDA track_pointers,X — 16-bit little-endian entry. */
    tp = (uint16_t)(s_layout->track_pointers + (uint16_t)((uint16_t)track_id << 1));
    if (tp + 1u < 0x8000u || tp + 1u >= 0xC000u) { return; }
    frame->ztrack_ptr_lo_e2 = audio_read_bank(bank_0c, tp);
    frame->ztrack_ptr_hi_e3 = audio_read_bank(bank_0c, (uint16_t)(tp + 1u));

    hdr0 = audio_read_bank(bank_0c,
              (uint16_t)(((uint16_t)frame->ztrack_ptr_hi_e3 << 8) |
                          frame->ztrack_ptr_lo_e2));

    if ((uint8_t)(hdr0 & 0x0Fu) == 0u) {
        /* ── SFX ── priority lives in the high nibble. */
        prio = (uint8_t)(frame->zaudio_header_e0 & 0xF0u);
        if (hdr0 < prio) { return; }               /* CPX/BCS: lower priority */
        frame->zaudio_e5      = hdr0;
        frame->zaudio_header_e0 =
            (uint8_t)((frame->zaudio_header_e0 & 0x0Fu) | hdr0);
        frame->zplayback_flag_e4    = 0x01u;
        frame->zaudio_ram_ptr_lo_ec = 0x00u;

        {
            uint16_t base = (uint16_t)(((uint16_t)frame->ztrack_ptr_hi_e3 << 8) |
                                        frame->ztrack_ptr_lo_e2);
            uint16_t sfxp = (uint16_t)(base + 2u);
            uint8_t  mask, pending;

            frame->obj_00f0[0] = (uint8_t)(sfxp & 0xFFu);   /* $F0 sfx ptr lo */
            frame->obj_00f0[1] = (uint8_t)(sfxp >> 8);      /* $F1 sfx ptr hi */
            frame->obj_00f0[2] = 0u;                        /* $F2 sfx frame  */
            frame->obj_00f0[3] = 0u;                        /* $F3 sfx loop   */

            mask    = (uint8_t)(audio_read_bank(bank_0c, (uint16_t)(base + 1u)) & 0x0Fu);
            pending = (uint8_t)(mask | frame->zsfx_channel_e1);
            frame->zsfx_channel_e1  = mask;
            frame->zaudio_e5        = 0x04u;
            frame->zsfx_apu_reg_e6  = 0x02u;

            /* As in _mute_sfx, $E5 is the loop counter itself
             * (`DEC $E5 / BNE` at $8118), so it runs 4,3,2,1 and reaches
             * _handle_sfx_mute_channel as the CHANNEL NUMBER -- 1 on the noise
             * pass, which is what selects `STA $4015` over a period write. */
            do {
                bool take = (pending & 1u) != 0u;
                pending = (uint8_t)(pending >> 1);
                if (take) {
                    mm2_audio_init_common_l81b2(frame);
                    if ((frame->zsfx_channel_e1 & 1u) == 0u) {
                        mm2_audio_sfx_mute_channel_l816c(frame, bank_0c);
                    }
                }
                mm2_audio_redirect_sfx_l8207(frame);
                frame->zsfx_apu_reg_e6 = (uint8_t)(frame->zsfx_apu_reg_e6 + 4u);
                frame->zaudio_e5--;
            } while (frame->zaudio_e5 != 0u);
            mm2_audio_init_sfx_ch_l8219(frame);
            frame->zundo_sfx_channel_ef = frame->zsfx_channel_e1;
        }
        frame->zplayback_flag_e4 = 0x00u;
        return;
    }

    /* ── music ── priority lives in the low nibble. */
    prio = (uint8_t)(frame->zaudio_header_e0 & 0x0Fu);
    if (hdr0 < prio) { return; }
    frame->zaudio_e5        = hdr0;
    frame->zaudio_header_e0 = (uint8_t)((frame->zaudio_header_e0 & 0xF0u) | hdr0);
    frame->zplayback_flag_e4    = 0x01u;
    frame->zaudio_ram_ptr_lo_ec = 0x00u;
    frame->zmusic_multispeed_e7 = 0x00u;
    frame->zfade_rate_e8        = 0x00u;

    {
        uint16_t tptr = (uint16_t)(((uint16_t)frame->ztrack_ptr_hi_e3 << 8) |
                                    frame->ztrack_ptr_lo_e2);
        uint8_t  step = 0x01u;          /* first advance is +1, then +2 */
        uint8_t  n;

        for (n = 0u; n < 4u; ++n) {
            uint8_t x, k;
            tptr = (uint16_t)(tptr + step);
            step = 0x02u;
            x = frame->zaudio_ram_ptr_lo_ec;

            /* Two bytes of channel stream pointer, then 14 bytes cleared. */
            for (k = 0u; k < 2u; ++k) {
                frame->audio_ram_0500[(uint8_t)(x)] =
                    audio_read_bank(bank_0c, (uint16_t)(tptr + k));
                x++;
            }
            for (k = 0u; k < 14u; ++k) { frame->audio_ram_0500[(uint8_t)(x)] = 0u; x++; }

            if ((frame->zsfx_channel_e1 & 1u) == 0u) {
                mm2_audio_init_common_l81b2(frame);
            }
            mm2_audio_redirect_sfx_l8207(frame);
        }

        /* Modulator pointer lives at header+2 and goes to $057C/$057D. */
        frame->audio_ram_0500[0x7Cu] =
            audio_read_bank(bank_0c, (uint16_t)(tptr + 2u));
        frame->audio_ram_0500[0x7Du] =
            audio_read_bank(bank_0c, (uint16_t)(tptr + 3u));
    }

    mm2_audio_init_sfx_ch_l8219(frame);
    frame->zplayback_flag_e4 = 0x00u;
}

/* ── per-frame note processing: _handle_played and its tail chain ───────────
 * _handle_played -> _handle_modulator_volume_envelope (music)
 *                -> _pitch_envelope_common            (sfx, or as a tail call)
 * This chain is where the engine actually writes the APU: the volume/duty
 * register ($4000 + base) and the period pair ($4002/$4003 + base).
 * Channel-state offsets are documented at the top of engine.asm; ch() resolves
 * one relative to the current channel block ($EC).                           */


/* _pitch_envelope_common: applies the pitch envelope and modulator pitch bend,
 * then emits the channel's period registers.
 * F5 selects the field group: $09 for music (freq at $0A/$0B), $90 for SFX
 * (bit7 = "sfx", freq at $11/$12). */
static void mm2_audio_pitch_envelope_common(MM2FrameState *frame)
{
    uint8_t y, x_hi, a;

    /* Pitch envelope: ch[F5&$7F] is a signed per-frame delta added to the
     * 16-bit value at ch[F5+1..F5+2]. */
    y    = (uint8_t)(AF5(frame) & 0x7Fu);
    x_hi = 0u;
    a    = *ch(frame, y);
    if (a != 0u) {
        uint16_t sum;
        if ((a & 0x80u) != 0u) { x_hi = 0xFFu; }   /* DEX: sign-extend */
        y++;
        sum = (uint16_t)a + *ch(frame, y);
        *ch(frame, y) = (uint8_t)sum;
        y++;
        sum = (uint16_t)x_hi + *ch(frame, y) + (uint16_t)((sum >> 8) & 1u);
        *ch(frame, y) = (uint8_t)sum;
    }

    /* An SFX-owned channel with a music-side F5 stops here. */
    if ((AF5(frame) & 0x80u) == 0u &&
        (frame->zundo_sfx_channel_ef & 1u) != 0u) {
        return;
    }

    /* Modulator pitch bend (vibrato): every ch[$14] frames, step ch[$1A:$1B]
     * by +/- the 3-bit depth in ch[$15], flipping direction every ch[$15]&$1F
     * steps. */
    if ((uint8_t)(*ch(frame, 0x14u) & 0x7Fu) != 0u &&
        (uint8_t)(*ch(frame, 0x14u) & 0x7Fu) == *ch(frame, 0x18u)) {
        uint8_t depth, i, bend_hi = 0u;
        bool    carry;
        uint16_t sum;

        *ch(frame, 0x18u) = 0u;

        /* ROL A x4 through carry; C is 1 here, set by the CMP that got us in. */
        depth = *ch(frame, 0x15u);
        carry = true;
        for (i = 0u; i < 4u; ++i) {
            bool nc = (depth & 0x80u) != 0u;
            depth = (uint8_t)((depth << 1) | (carry ? 1u : 0u));
            carry = nc;
        }
        depth &= 0x07u;

        if ((*ch(frame, 0x19u) & 0x80u) != 0u) {   /* ASL -> C = old bit7 */
            depth   = (uint8_t)(0u - depth);       /* bend downward */
            bend_hi = 0xFFu;
        }

        sum = (uint16_t)depth + *ch(frame, 0x1Au);
        *ch(frame, 0x1Au) = (uint8_t)sum;
        sum = (uint16_t)bend_hi + *ch(frame, 0x1Bu) + (uint16_t)((sum >> 8) & 1u);
        *ch(frame, 0x1Bu) = (uint8_t)sum;

        /* Advance the step counter; at the limit, flip direction. */
        *ch(frame, 0x19u) = (uint8_t)(*ch(frame, 0x19u) + 1u);
        if ((uint8_t)(*ch(frame, 0x19u) & 0x7Fu) ==
            (uint8_t)(*ch(frame, 0x15u) & 0x1Fu)) {
            *ch(frame, 0x19u) &= 0x80u;
            if ((*ch(frame, 0x14u) & 0x80u) != 0u) {
                *ch(frame, 0x14u) &= 0x7Fu;        /* @change_pitch_direction */
            } else {
                *ch(frame, 0x14u) |= 0x80u;
                if ((*ch(frame, 0x19u) & 0x80u) != 0u) {
                    *ch(frame, 0x19u) &= 0x7Fu;
                } else {
                    *ch(frame, 0x19u) |= 0x80u;
                }
            }
        }
    }

    /* @skip_or_handle_common: period = pitch_bend + freq, then emit. */
    {
        uint8_t  lo, hi;
        uint16_t sum;

        AF5(frame) = (uint8_t)((AF5(frame) & 0x7Fu) + 1u);
        sum = (uint16_t)*ch(frame, 0x1Au) + *ch(frame, AF5(frame));
        lo  = (uint8_t)sum;
        AF5(frame)++;
        hi  = (uint8_t)(*ch(frame, 0x1Bu) + *ch(frame, AF5(frame)) +
                        (uint8_t)((sum >> 8) & 1u));

        if (frame->zmusic_channel_ee == 1u) {
            /* Noise: $4015 enable-all, then the period byte carries the mode
             * bit from ch[F5+1] and only the low nibble selects the period. */
            mm2_audio_apu_write(frame, 0x4015u, 0x0Fu);
            lo &= 0x0Fu;
            AF5(frame)++;
            AF4(frame) = (uint8_t)(*ch(frame, AF5(frame)) & 0x80u);
            lo = (uint8_t)(lo | AF4(frame));
            hi = 0u;
        }

        /* STA SQ1_VOL,X with X = apu_index + 2 -> $4002 + base (period lo). */
        mm2_audio_apu_write(frame,
                            (uint16_t)(0x4002u + frame->zmusic_apu_reg_eb), lo);

        /* The high byte is only written when it changed -- ch[$1C] caches it.
         * That is why $4003/$4007 appear only intermittently in a ROM trace. */
        if (hi != *ch(frame, 0x1Cu)) {
            *ch(frame, 0x1Cu) = hi;
            mm2_audio_apu_write(frame,
                                (uint16_t)(0x4003u + frame->zmusic_apu_reg_eb),
                                (uint8_t)(hi | 0x08u));
        }
    }
}

/* _handle_modulator_volume_envelope: applies the modulator's volume envelope,
 * emits the volume/duty register, then tails into the pitch envelope. */
static void mm2_audio_handle_modulator_volume_envelope(MM2FrameState *frame)
{
    uint8_t period = (uint8_t)(*ch(frame, 0x16u) & 0x7Fu);

    if (period != 0u) {
        if (period == *ch(frame, 0x1Du)) {
            /* Envelope frame reached: step the modulator volume by ch[$17]. */
            uint8_t v;
            *ch(frame, 0x1Du) = 0u;
            v = (uint8_t)(*ch(frame, 0x17u) + *ch(frame, 0x1Eu));
            if (v == 0u || (v & 0x80u) != 0u) {
                *ch(frame, 0x1Eu) = 0x01u;         /* floor at 1 */
            } else {
                *ch(frame, 0x1Eu) = v;
                if (v >= 0x10u) { *ch(frame, 0x1Eu) = 0x0Fu; }
                else            { goto compare_volume; }
            }
            /* @continue: invert the envelope direction. */
            *ch(frame, 0x17u) = (uint8_t)(0u - *ch(frame, 0x17u));
        }
    compare_volume:
        if (*ch(frame, 0x1Eu) < AF4(frame)) { AF4(frame) = *ch(frame, 0x1Eu); }
    }

    /* @le: fold the duty-cycle nibble back in (not for the triangle, which has
     * no volume/duty register). */
    if (frame->zmusic_channel_ee != 2u) {
        uint8_t y = (uint8_t)(AF5(frame) & 0x7Fu);
        AF4(frame) = (uint8_t)((*ch(frame, y) & 0xF0u) | AF4(frame));
    }

    /* @is_triangle: STA SQ1_VOL,X with X = apu_index -> $4000 + base. */
    mm2_audio_apu_write(frame, (uint16_t)(0x4000u + frame->zmusic_apu_reg_eb),
                        AF4(frame));

    AF5(frame) = ((AF5(frame) & 0x80u) != 0u) ? (uint8_t)(0x10u | 0x80u) : 0x09u;
    mm2_audio_pitch_envelope_common(frame);
}

/* L?? _handle_played: runs once per frame for a channel whose note is still
 * sounding. Applies the global fade, then the channel's volume envelope, then
 * hands off to the modulator/pitch chain that emits the APU registers. */
void mm2_audio_handle_played(MM2FrameState *frame)
{
    uint8_t vol;

    if (frame == NULL) { return; }

    /* The triangle has no volume nibble: its ch[$0C] is used whole. */
    vol = *ch(frame, 0x0Cu);
    if (frame->zmusic_channel_ee != 2u) { vol &= 0x0Fu; }
    AF4(frame) = vol;

    /* Global fade in/out. The triangle scales the level by 13 because its
     * "volume" is really a linear-counter load, on a different scale. */
    if ((uint8_t)(frame->zfade_rate_e8 & 0x7Fu) != 0u) {
        uint8_t amount = frame->zfade_level_e9;
        if (frame->zmusic_channel_ee == 2u) {
            uint8_t i;
            for (i = 0u; i < 12u; ++i) {
                amount = (uint8_t)(amount + frame->zfade_level_e9);
            }
        }
        if ((frame->zfade_rate_e8 & 0x80u) == 0u) {
            /* Fade in: cap the volume at the level reached so far. */
            uint8_t x = 0u;
            while (amount != 0u) {
                if (x == AF4(frame)) { goto fade_done; }
                x++;
                amount--;
            }
            AF4(frame) = (uint8_t)(x - 1u);
        } else {
            /* Fade out: step the volume down, flooring at 0. */
            while (amount != 0u) {
                AF4(frame)--;
                if (AF4(frame) == 0u) { goto fade_done; }
                amount--;
            }
        }
    }
fade_done:

    /* Volume envelope (skipped for the triangle). */
    if (frame->zmusic_channel_ee != 2u) {
        uint8_t dir    = *ch(frame, 0x0Du);
        uint8_t period = (uint8_t)(dir & 0x7Fu);
        if (period != 0u) {
            uint8_t v;
            if (period == *ch(frame, 0x0Eu)) {
                uint8_t step;
                *ch(frame, 0x0Eu) = 0u;
                step = (uint8_t)(*ch(frame, 0x0Fu) >> 4);
                if ((dir & 0x80u) != 0u) { step = (uint8_t)(0u - step); }
                v = (uint8_t)((*ch(frame, 0x0Fu) & 0x0Fu) + step);
                if ((v & 0x80u) != 0u) { v = 0u; }   /* BPL failed -> clamp 0 */
            } else {
                v = (uint8_t)(*ch(frame, 0x0Fu) & 0x0Fu);
            }
            if (v >= AF4(frame)) { v = AF4(frame); }
            AF4(frame) = v;
            *ch(frame, 0x0Fu) = (uint8_t)((*ch(frame, 0x0Fu) & 0xF0u) | v);
        }
    }

    /* @zframe: music runs the modulator envelope; SFX goes straight to pitch. */
    if ((frame->zundo_sfx_channel_ef & 1u) == 0u) {
        AF5(frame) = 0x0Cu;
        mm2_audio_handle_modulator_volume_envelope(frame);
    } else {
        AF5(frame) = 0x09u;
        mm2_audio_pitch_envelope_common(frame);
    }
}

/* ---------------------------------------------------------------------------
 * L8000 ($8000, bank 0C): _audio_processing — the per-frame audio driver.
 *
 * Called from the NMI handler (LD08D) once per frame.  Walks the four channel
 * state blocks ($0500 + n*$1F, n = 0..3), ticking the modulator counters,
 * running SFX or music for each, then applies the global fade and SFX frame
 * counters.
 *
 * Channel order is 4,3,2,1 with zmusic_apu_register_index stepping 0,4,8,12 —
 * i.e. pulse 1, pulse 2, triangle, noise.  zmusic_channel == 1 is the noise
 * channel, which _init_channel special-cases.
 *
 * zundo_sfx_channel ($EF) is a rotating bitmask: bit0 says "this channel is
 * currently owned by an SFX".  Each iteration shifts it right and re-injects
 * the shifted-out bit at bit7, and the four extra shifts in the epilogue
 * complete a full 8-bit rotation, leaving $EF exactly as it started.
 *
 * zpause ($41) is a Mega Man 1 leftover and is always 0 here, so the ROM's
 * `LDA zpause / LSR / BCS` pause path is unreachable in MM2 and is modelled as
 * "never paused" rather than adding an unused state byte.
 * ---------------------------------------------------------------------------*/
void mm2_audio_processing_l8000(MM2FrameState *frame, const uint8_t *bank_0c)
{
    uint8_t ch;

    if (frame == NULL) { return; }

    /* INC zaudio_frame; LDA zplayback_flag; BEQ @process; RTS */
    frame->zaudio_frame_ea++;
    if (frame->zplayback_flag_e4 != 0u) { return; }   /* still loading a track */

    /* ptr = $0500, apu index = 0, channel counter = 4 */
    frame->zaudio_ram_ptr_lo_ec = 0x00u;
    frame->zaudio_ram_ptr_hi_ed = 0x05u;
    frame->zmusic_apu_reg_eb    = 0x00u;
    frame->zmusic_channel_ee    = 0x04u;

    for (ch = 0u; ch < 4u; ++ch) {
        uint8_t ec = frame->zaudio_ram_ptr_lo_ec;

        /* ch[$18]++ (modulator pitch frame counter),
         * ch[$1D]++ (modulator volume-envelope frame counter) */
        frame->audio_ram_0500[(uint8_t)(ec + 0x18u)]++;
        frame->audio_ram_0500[(uint8_t)(ec + 0x1Du)]++;

        /* LDA zundo_sfx_channel; LSR; BCC @skip_1 — tests bit0 in A only. */
        if ((frame->zundo_sfx_channel_ef & 1u) != 0u) {
            mm2_audio_handle_sfx_l856d(frame, bank_0c);
            ec = frame->zaudio_ram_ptr_lo_ec;   /* handle_sfx may re-point $EC */
        }

        /* zpause is always 0 in MM2, so control always reaches @unpause. */
        if ((frame->audio_ram_0500[(uint8_t)(ec + 0u)] |
             frame->audio_ram_0500[(uint8_t)(ec + 1u)]) != 0u) {
            /* A track is loaded on this channel: tick $0E and run the music. */
            frame->audio_ram_0500[(uint8_t)(ec + 0x0Eu)]++;
            mm2_audio_multiplay_check_l86b4(frame, bank_0c);
        } else if ((frame->zundo_sfx_channel_ef & 1u) == 0u) {
            /* @skip_2: no music and no SFX — silence this APU channel.
             * X = zmusic_apu_register_index + 2 (period regs), Y = channel.
             *
             * $EF is RE-READ here ($8286: LDA $EF / LSR / BCS), not carried
             * over from the test at $825E that chose whether to run the SFX.
             * _sfx_cmd_end clears bit0 while handle_sfx is running, so on the
             * frame an effect ends the ROM already sees the channel as
             * unowned and silences it; reusing the cached flag deferred that
             * write by a frame (probe_apu, heatman 246: the ROM writes
             * 4002/4003/4006/4007 = 0, the port only caught up at 247). */
            mm2_audio_init_channel_l8222(frame, frame->zmusic_channel_ee,
                                         (uint8_t)(frame->zmusic_apu_reg_eb + 2u));
        }

        /* @done_1: LSR $EF; if the shifted-out bit was set, re-inject at bit7. */
        {
            uint8_t carry = (uint8_t)(frame->zundo_sfx_channel_ef & 1u);
            frame->zundo_sfx_channel_ef =
                (uint8_t)(frame->zundo_sfx_channel_ef >> 1);
            if (carry != 0u) { frame->zundo_sfx_channel_ef |= 0x80u; }
        }

        /* @skip_3: advance to the next channel unless this was the last. */
        frame->zmusic_channel_ee--;
        if (frame->zmusic_channel_ee == 0u) { break; }
        frame->zmusic_apu_reg_eb    = (uint8_t)(frame->zmusic_apu_reg_eb + 4u);
        frame->zaudio_ram_ptr_lo_ec = (uint8_t)(frame->zaudio_ram_ptr_lo_ec + 0x1Fu);
        /* The ROM also carries into $ED; all four blocks live inside $05xx. */
    }

    /* @done_2: fade in/out, driven off the free-running frame counter. */
    {
        uint8_t rate = (uint8_t)(frame->zfade_rate_e8 & 0x7Fu);
        if (rate != 0u && rate == frame->zaudio_frame_ea) {
            frame->zaudio_frame_ea &= 0x01u;
            frame->zfade_level_e9++;
            if (frame->zfade_level_e9 == 0x10u) {
                if ((frame->zfade_rate_e8 & 0x80u) == 0u) {
                    frame->zfade_rate_e8 = 0x00u;   /* fade in finished */
                }
                frame->zfade_level_e9 = 0x0Fu;
            }
        }
    }

    /* @skip_4: tick the SFX frame counter ($F2, shared with obj_00f0[2]). */
    if (frame->obj_00f0[2] != 0u) { frame->obj_00f0[2]--; }

    /* @zframe: four more shifts complete the 8-bit rotation of $EF. */
    frame->zundo_sfx_channel_ef = (uint8_t)(frame->zundo_sfx_channel_ef >> 4);
}

/* ── APU register sink ─────────────────────────────────────────────────────
 * The ROM's engine writes the APU directly.  The port queues the writes on the
 * frame so the host can drain them into the emulated APU, and so tests and the
 * parity gate can see exactly what the engine emitted.                       */

void mm2_audio_apu_write(MM2FrameState *frame, uint16_t addr, uint8_t value)
{
    if (frame == NULL) { return; }
    if (frame->apu_write_count >= (uint8_t)(sizeof frame->apu_write_addr /
                                            sizeof frame->apu_write_addr[0])) {
        if (frame->apu_write_overflow < 255u) { frame->apu_write_overflow++; }
        return;
    }
    frame->apu_write_addr[frame->apu_write_count] = addr;
    frame->apu_write_val[frame->apu_write_count]  = value;
    frame->apu_write_count++;
}

size_t mm2_audio_apu_drain(MM2FrameState *frame, uint16_t *addrs, uint8_t *vals,
                           size_t max)
{
    size_t n, i;
    if (frame == NULL) { return 0u; }
    n = frame->apu_write_count;
    if (n > max) { n = max; }
    for (i = 0u; i < n; ++i) {
        if (addrs != NULL) { addrs[i] = frame->apu_write_addr[i]; }
        if (vals  != NULL) { vals[i]  = frame->apu_write_val[i]; }
    }
    frame->apu_write_count = 0u;
    return n;
}
