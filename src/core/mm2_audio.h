/* mm2_audio.h — bank-0C audio engine (init/redirect/sfx/note/modulator/music
 * read).  Extracted from mm2_frame_loop.h so the audio engine is a real module
 * with its own translation unit (src/core/mm2_audio.c).
 *
 * Safe to include in either order relative to core/mm2_frame_loop.h; the
 * include guards resolve the cycle and MM2FrameState is complete either way. */
#ifndef MM2_AUDIO_H
#define MM2_AUDIO_H

#include <stdint.h>
#include <stddef.h>
#include "core/mm2_frame_loop.h"   /* MM2FrameState */

/* ── Per-game ROM layout ─────────────────────────────────────────────────
 * Mega Man 1's driver (bank 4, $9000) is this same engine relocated +$1000:
 * the byte-code, the RAM layout and the per-frame logic all match (see
 * docs/MM1_CROSSWALK.md).  What differs is where the tables sit in the bank,
 * plus one behavioural change in _music_fade_in_out.  The engine reads those
 * through the active layout; the default is Mega Man 2, so MM2 callers need
 * no changes. */
typedef struct MM2AudioLayout {
    const char *name;
    uint16_t regular_note_table;   /* _regular_note_length_table */
    uint16_t dotted_note_table;    /* _dotted_note_length_table  */
    uint16_t base_note_table;      /* _base_note_table (per-octave pointers) */
    uint16_t track_pointers;       /* track_pointers */
    uint8_t  track_count;          /* valid track ids are 0..track_count-1 */
    /* MM1's _music_fade_in_out starts with `LDA $E8 / BNE @skip`, so a
     * fade request is ignored while another is still running.  MM2 dropped
     * that guard and always restarts the fade. */
    uint8_t  fade_ignores_while_fading;
} MM2AudioLayout;

extern const MM2AudioLayout mm2_audio_layout_mm1;   /* bank 4 */
extern const MM2AudioLayout mm2_audio_layout_mm2;   /* bank 0C */

/* Select the layout the engine reads through.  NULL restores MM2. */
void mm2_audio_set_layout(const MM2AudioLayout *layout);
const MM2AudioLayout *mm2_audio_layout(void);

/* ── Batch 16: bank 0C audio engine leaf functions ──────────────────────── */
/* All operate on frame->audio_ram_0500 (aaudio_ram at $0500) and the audio
 * ZP variables ($E0-$EF, $F0-$F5 via obj_00f0[]).
 * bank_0c: the full 16 KB bank-0C ROM data ($8000-$BFFF); NULL = safe no-op.
 * APU register writes are queued on the frame (mm2_audio_apu_write).
 * Reference: third_party/mm2_lsmmega/audio/engine.asm */

/* L81B2 ($81B2, bank 0C): _audio_init_common.
 * Clears 15 bytes of per-channel state at audio_ram[$EC+$10..$EC+$1E].
 * Called when initialising a new music or SFX channel slot. */
void mm2_audio_init_common_l81b2(MM2FrameState *frame);

/* L8211 ($8211, bank 0C): _redirect_channel_ram_pointers.
 * Advances zaudio_ram_ptr_lo_ec ($EC) by $1F to step to the next channel. */
void mm2_audio_redirect_l8211(MM2FrameState *frame);

/* L8219 ($8219, bank 0C): _init_sfx_channel.
 * Shifts zsfx_channel_e1 ($E1) right 4 times, clearing processed SFX bits. */
void mm2_audio_init_sfx_ch_l8219(MM2FrameState *frame);

/* L8222 ($8222, bank 0C): _init_channel.
 * Silences one APU channel. ch_y==1 -> noise channel (writes $07 to $4015);
 * otherwise writes $00 to SQ1_VOL[apu_x] and SQ1_SWEEP[apu_x].
 * APU register writes are no-ops in the C model. */
void mm2_audio_init_channel_l8222(MM2FrameState *frame,
                                   uint8_t ch_y, uint8_t apu_x);

/* L8207 ($8207, bank 0C): _redirect_channel_ram_pointers_with_sfx.
 * LSR zsfx_channel_e1; if carry set → OR bit7 back in (restore SFX marker).
 * Falls through to mm2_audio_redirect_l8211 (advances $EC by $1F). */
void mm2_audio_redirect_sfx_l8207(MM2FrameState *frame);

/* L816C ($816C, bank 0C): _handle_sfx_mute_channel.
 * Checks if audio_ram[$EC+10:11] is non-zero (modulator in use).
 * If not: calls mm2_audio_init_channel_l8222 with Y=$E5/X=$E6 to silence APU,
 * then checks audio_ram[$EC+0:1]. Modulator path is not yet lifted. */
void mm2_audio_sfx_mute_channel_l816c(MM2FrameState *frame,
                                      const uint8_t *bank_0c);

/* L8516 ($8516, bank 0C): _play_note_with_modulator.
 * Clears bit7 of channel[$EC+$14], conditionally loads channel[$EC+$1E] from
 * channel[zaudio_F4] (masked to low nibble unless triangle channel), then
 * zeroes channel[$EC+$18..$1D] and sets channel[$EC+$1C]=$FF. */
void mm2_audio_play_note_modulator_l8516(MM2FrameState *frame);

/* L8556 ($8556, bank 0C): _audio_cmd_jmp.
 * 6502: pops JSR return address as table base, X=command index, reads
 * 16-bit target from table[cmd_x*2..+1], jumps there.
 * C model: reads target from bank_0c at table_addr+cmd_x*2, stores in
 * obj_00f0[4:5] (zaudio_F4/F5). Caller performs the actual dispatch. */
void mm2_audio_cmd_jmp_l8556(MM2FrameState *frame, const uint8_t *bank_0c,
                               uint8_t cmd_x, uint16_t table_addr);

/* L856D ($856D, bank 0C): _handle_sfx (entry point).
 * If obj_00f0[2] (zsfx_frame/$F2) is zero → jump to _read_sfx_data (L8592,
 * not yet lifted); otherwise check audio_ram[$EC+$11:$12] for active SFX. */
void mm2_audio_handle_sfx_l856d(MM2FrameState *frame, const uint8_t *bank_0c);

/* L86A0 ($86A0, bank 0C): _read_next_sfx_data.
 * Reads one byte from the SFX data stream at obj_00f0[0:1] (zsfx_pointers
 * $F0/$F1), advances the pointer by 1.  Returns the byte (also in A/X).
 * bank_0c: the ROM window containing the SFX data stream. */
uint8_t mm2_audio_read_sfx_byte_l86a0(MM2FrameState *frame,
                                        const uint8_t *bank_0c);

/* L86B4 ($86B4, bank 0C): _music_playingmulticheck.
 * Calls _music_playing (L86C3, inlined here) once if zmusic_multispeed==0,
 * or zmusic_multispeed times otherwise.  _music_playing decides whether to
 * invoke _play_note (L86D3) once or twice based on the triplet flag. */
void mm2_audio_multiplay_check_l86b4(MM2FrameState *frame,
                                      const uint8_t *bank_0c);

/* L86D3 ($86D3, bank 0C): _play_note.
 * Decrements the 16-bit note-length counter at channel[$EC+2:3] by 4.
 * If the counter reaches zero: clears the triplet bit and calls
 *   mm2_audio_read_music_data_l8706 to fetch the next note.
 * If still playing and channel[$EC+10:11]==0: REST (silent frame, returns).
 * _handle_played path (complex envelope/pitch processing) is not yet lifted. */
void mm2_audio_play_note_l86d3(MM2FrameState *frame, const uint8_t *bank_0c);

/* L8706 ($8706, bank 0C): _read_music_data.
 * Reads one byte from the channel music stream (via L8935), decodes note type:
 *   hi-nibble==0 → command byte (dispatch via _music_cmd, not yet lifted).
 *   hi-nibble==$20 → tied note: recurse then _handle_note_tied (not lifted).
 *   hi-nibble==$30 → set triplet flag in channel[$EC+5], then recurse.
 *   otherwise → regular note: compute length via mm2_audio_calc_note_len_l8954.
 * Command handler dispatch (_handle_note_tied etc.) stubs return early. */
void mm2_audio_read_music_data_l8706(MM2FrameState *frame,
                                      const uint8_t *bank_0c);

/* L88A9 ($88A9, bank 0C): _init_volume_envelope.
 * Clears channel[$EC+$0E], then sets the low nibble of channel[$EC+$0F]:
 *   if zaudio_F4 bit7 set → low nibble = $0F (decay start); else $00 (attack).
 * Updates zaudio_F4 (obj_00f0[4]) with the chosen nibble value. */
void mm2_audio_init_vol_envelope_l88a9(MM2FrameState *frame);

/* L88E1 ($88E1, bank 0C): _handle_modulator_data.
 * Computes source = amodulation_pointers ($057C/$057D) + mod_x*4, reads 4
 * consecutive ROM bytes into channel[$EC+$14..$17], advancing F4/F5 pointer.
 * bank_0c: ROM window from which modulation table bytes are read. */
void mm2_audio_modulator_data_l88e1(MM2FrameState *frame,
                                     const uint8_t *bank_0c, uint8_t mod_x);

/* L8903 ($8903, bank 0C): alternate entry into _handle_modulator_data body.
 * ROM: CLC; BNE $8907 (always branches, Z not set by CLC); RTS.
 * $8907 = @undone label inside L88E1: advance F4/F5 by 1 and copy remaining
 * modulation bytes.  C model: calls mm2_audio_modulator_data_l88e1 at the
 * post-setup stage (mod_x=0, using current F4/F5 as source pointer). */
void mm2_audio_modulator_entry_l8903(MM2FrameState *frame,
                                      const uint8_t *bank_0c);

/* L8935 ($8935, bank 0C): _read_next_music_data.
 * Reads the 16-bit data-stream pointer from channel[$EC+0:1] into F4/F5,
 * reads the byte at that ROM address, advances the pointer by 1, returns
 * the byte (also in X register on 6502). */
uint8_t mm2_audio_read_music_byte_l8935(MM2FrameState *frame,
                                         const uint8_t *bank_0c);

/* L8954 ($8954, bank 0C): _calc_note_length.
 * Multiplies note_len_base by channel[$EC+4] (tempo), stores 16-bit result
 * in channel[$EC+2:3] (note-length counter), updates zaudio_F4/F5. */
void mm2_audio_calc_note_len_l8954(MM2FrameState *frame, uint8_t note_len_base);

/* The $FE / $FF audio commands: tear down SFX or music state respectively. */
void mm2_audio_mute_sfx(MM2FrameState *frame, const uint8_t *bank_0c);
void mm2_audio_mute_music(MM2FrameState *frame);

/* L8003: start a queued track (or apply a $FC-$FF audio command). */
void mm2_audio_track_queue_l8003(MM2FrameState *frame, const uint8_t *bank_0c,
                                 uint8_t track_id);

/* L8003 with the Y register made explicit.  Y is the fade rate for a $FD
 * request: MM2's NMI always loads $A0 (which the plain entry point passes);
 * MM1's loads it from a variable the game sets per situation. */
void mm2_audio_track_queue_y(MM2FrameState *frame, const uint8_t *bank_0c,
                             uint8_t track_id, uint8_t y);

/* _handle_played: per-frame envelope/pitch processing for a sounding note.
 * Emits the channel's volume/duty and period APU registers. */
void mm2_audio_handle_played(MM2FrameState *frame);

/* L8000: the per-frame audio driver, called from the NMI handler. */
void mm2_audio_processing_l8000(MM2FrameState *frame, const uint8_t *bank_0c);

/* Record one APU register write from the engine.  The ROM does `STA $4000,X`;
 * the port queues the (addr, value) pair on the frame for the host to drain. */
void mm2_audio_apu_write(MM2FrameState *frame, uint16_t addr, uint8_t value);

/* Drain the queue: copies up to max pairs out and resets the count.
 * Returns the number copied. */
size_t mm2_audio_apu_drain(MM2FrameState *frame, uint16_t *addrs, uint8_t *vals,
                           size_t max);

#endif /* MM2_AUDIO_H */
