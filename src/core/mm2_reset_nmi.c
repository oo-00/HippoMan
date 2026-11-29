#include "core/mm2_reset_nmi.h"

#define BACKGROUND_TABLE_RIGHT ((uint8_t)0x10)
#define PPU_MASK_LEFTMOST ((uint8_t)0x06)

static uint8_t decode_serial_sample(uint8_t sample) {
    return (uint8_t)((sample & 0x03u) != 0u);
}

static uint8_t serial_ror_fold(uint8_t acc, uint8_t bit) {
    return (uint8_t)((acc >> 1) | (bit != 0u ? 0x80u : 0x00u));
}

static void poll_serial_joy(const MM2ResetNmiIO *io, uint8_t *joy1, uint8_t *joy2) {
    uint8_t port_state[2];
    uint8_t bit_idx;
    int port;

    if (io == NULL || io->joy_strobe == NULL || io->joy_read_bit == NULL || joy1 == NULL || joy2 == NULL) {
        return;
    }

    io->joy_strobe(io->user, 1u);
    io->joy_strobe(io->user, 0u);

    port_state[0] = *joy1;
    port_state[1] = *joy2;

    for (port = 1; port >= 0; --port) {
        for (bit_idx = 0; bit_idx < 8u; ++bit_idx) {
            uint8_t sample = io->joy_read_bit(io->user, (uint8_t)port);
            uint8_t carry_like = decode_serial_sample(sample);
            port_state[port] = serial_ror_fold(port_state[port], carry_like);
        }
    }

    *joy1 = port_state[0];
    *joy2 = port_state[1];
}

static void ld11b_mode_a_ld120(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t y;

    for (y = 0; y < state->z1b_screen_update_count; ++y) {
        uint8_t block_base = (uint8_t)(y * 16u);
        uint8_t row_count = 4u;
        uint8_t row;
        uint8_t x;

        if ((state->nmi_ld11b_hdr_0304[y] & 0x80u) != 0u &&
            (uint8_t)(state->nmi_ld11b_hdr_0300[y] & 0x03u) == 0x03u) {
            row_count = 2u;
        }

        io->ppu_addr_write(io->user, state->nmi_ld11b_addr_0308[y]);
        io->ppu_addr_write(io->user, state->nmi_ld11b_addr_030c[y]);
        io->ppu_data_write(io->user, state->nmi_ld11b_seed_0350[y]);

        for (row = 0; row < row_count; ++row) {
            io->ppu_addr_write(io->user, state->nmi_ld11b_hdr_0300[y]);
            io->ppu_addr_write(io->user, (uint8_t)(state->nmi_ld11b_hdr_0304[y] + (uint8_t)(row * 0x20u)));
            for (x = 0; x < 4u; ++x) {
                io->ppu_data_write(io->user, state->nmi_ld11b_stream_0310[block_base + (uint8_t)(row * 4u) + x]);
            }
        }
    }
    state->z1b_screen_update_count = 0u;
}

void mm2_nmi_screen_update_mode_b_ld181(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t block;
    uint8_t x;

    for (block = 0; block < 2u; ++block) {
        uint8_t base_lo = (uint8_t)(state->nmi_ld181_base_0301 + (uint8_t)(block * 0x20u));
        uint8_t attr_lo = (uint8_t)(state->nmi_ld181_attr_0313 + block);
        uint8_t attr_value;

        io->ppu_addr_write(io->user, state->nmi_ld181_base_0300);
        io->ppu_addr_write(io->user, base_lo);
        for (x = 0; x < 8u; ++x) {
            io->ppu_data_write(io->user, state->nmi_ld181_stream_0302[(uint8_t)(block * 8u + x)]);
        }

        io->ppu_addr_write(io->user, state->nmi_ld181_attr_0312);
        io->ppu_addr_write(io->user, attr_lo);
        if (io->ppu_data_read != NULL) {
            /* mm2_ppu_data_read is non-buffered (returns vram[addr] directly), so
             * a single read fetches the current attribute.  The ROM's extra dummy
             * read only models the NES $2007 buffer delay, which we don't emulate;
             * doing two reads here would fetch vram[attr_lo+1] and corrupt the
             * preserved nibble of the read-modify-write. */
            attr_value = io->ppu_data_read(io->user);
            attr_value = (uint8_t)((attr_value & state->nmi_ld181_attr_mask_0314) | state->nmi_ld181_attr_bits_0315[block]);
        } else {
            attr_value = state->nmi_ld181_attr_bits_0315[block];
        }
        io->ppu_addr_write(io->user, state->nmi_ld181_attr_0312);
        io->ppu_addr_write(io->user, attr_lo);
        io->ppu_data_write(io->user, attr_value);
    }

    state->z1b_screen_update_count = 0u;
}

void mm2_nmi_screen_update_ld11b(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    if (state == NULL || io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    if (state->z1b_screen_update_count == 0u) {
        return;
    }

    /* ROM LD11B: `lda $1B; bpl LD120 (mode A) / jmp LD181 (mode B)`.
     * $1B is a single byte: bit7 clear = mode-A stream count, bit7 set = mode-B
     * flag. Mode is selected from bit7 of the count, NOT the unrelated $47. */
    if ((state->z1b_screen_update_count & 0x80u) == 0u) {
        ld11b_mode_a_ld120(state, io);
    } else {
        mm2_nmi_screen_update_mode_b_ld181(state, io);
    }
}

void mm2_nmi_palette_upload_ld0f5(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t i;

    if (state == NULL || io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    io->ppu_addr_write(io->user, 0x3Fu);
    io->ppu_addr_write(io->user, 0x00u);
    for (i = 0; i < 32u; ++i) {
        io->ppu_data_write(io->user, state->nmi_palette_stream[i]);
    }
    io->ppu_addr_write(io->user, 0x3Fu);
    io->ppu_addr_write(io->user, 0x00u);
    state->z3a_palette_latch = 0u;
}

/* Port: the nametable queue (port_nt_*): 2x2 cells (MM1 7:D5C9
 * _object_tiles_update_yellow_devil) and rows (the Wily Machine). */
static void mm2_nmi_port_nt_queue(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t i;
    for (i = 0u; i < state->port_nt_n && i < 16u; ++i) {
        uint16_t a = state->port_nt_addr[i];
        io->ppu_addr_write(io->user, (uint8_t)(a >> 8));
        io->ppu_addr_write(io->user, (uint8_t)a);
        if (state->port_nt_len[i] != 0u) {            /* a row */
            uint8_t k;
            for (k = 0u; k < state->port_nt_len[i] && k < 12u; ++k) {
                io->ppu_data_write(io->user, state->port_nt_data[i][k]);
            }
            continue;
        }
        io->ppu_data_write(io->user, state->port_nt_data[i][0]);
        io->ppu_data_write(io->user, state->port_nt_data[i][1]);
        a = (uint16_t)(a + 0x20u);
        io->ppu_addr_write(io->user, (uint8_t)(a >> 8));
        io->ppu_addr_write(io->user, (uint8_t)a);
        io->ppu_data_write(io->user, state->port_nt_data[i][2]);
        io->ppu_data_write(io->user, state->port_nt_data[i][3]);
    }
    state->port_nt_n = 0u;
}

void mm2_nmi_stream_upload_ld1df(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t i;

    if (state == NULL || io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }

    if (state->z47_stream_upload_count == 0u) {
        return;
    }

    io->ppu_addr_write(io->user, state->nmi_ld1df_addr_03b6);
    io->ppu_addr_write(io->user, state->nmi_ld1df_addr_03b7);
    for (i = 0u; i < state->z47_stream_upload_count; ++i) {
        io->ppu_data_write(io->user, state->nmi_ld1df_stream_03b8[i]);
    }

    state->z47_stream_upload_count = 0u;
}

/* LD223 ($D223) — sprite upload common epilogue.
 * ROM: sty $51 (Y=0 at call site) / lda $F7 / and #$FB / sta $2000 / rts
 * Clears the sprite upload count and disables the sprite CHR page-select bit
 * (bit 2) in zppu_ctrl, which was set at LD1F9 entry.
 * Called as the tail of every LD1F9 mode (Mode A/B/C). */
void mm2_nmi_sprite_upload_epilogue_ld223(MM2ResetNmiState *state) {
    if (state == NULL) {
        return;
    }
    state->z51_sprite_upload_count = 0u;
    state->zppu_ctrl = (uint8_t)(state->zppu_ctrl & ~0x04u);
}

/* LD239 ($D239) — Mode B per-slot CHR tile pair write.
 * ROM: lda $03B5,y/sta $2006 / lda $03BB,y/sta $2006
 *      lda #$02/sta $02 / LD249: lda $01/sta $2007/inc $01/dec $02/bne LD249
 * Sets PPU address to (y_03b5[slot], x_03bb[slot]), then writes tile_lo and
 * tile_lo+1 as a consecutive tile pair. Called twice per slot (tile_lo $E4
 * then $E6 after incrementing x_03bb between passes).
 * ROM LD239 re-entry via 'jmp LD239' for the second pass is modeled as a
 * second call from Mode B with the updated x address and tile_lo=$E6. */
void mm2_nmi_sprite_upload_b_slot_ld239(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t slot,
    uint8_t tile_lo
) {
    if (state == NULL || io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    io->ppu_addr_write(io->user, state->nmi_ld1f9_y_03b5[slot]);
    io->ppu_addr_write(io->user, state->nmi_ld1f9_x_03bb[slot]);
    io->ppu_data_write(io->user, tile_lo);
    io->ppu_data_write(io->user, (uint8_t)(tile_lo + 1u));
}

/* LD208: $54==0 and $51 bit7 clear. ROM loop descends y from $51 down to 1,
 * writing ($03B5+y, $03BB+y) as PPU addr then $03C1+y and $03C1+y+1 as tile pair. */
static void ld1f9_mode_a_ld208(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t count = state->z51_sprite_upload_count;
    uint8_t y;

    for (y = count; y >= 1u; y--) {
        uint8_t slot = (uint8_t)(y - 1u);
        uint8_t tile = state->nmi_ld1f9_tile_03c1[slot];
        io->ppu_addr_write(io->user, state->nmi_ld1f9_y_03b5[slot]);
        io->ppu_addr_write(io->user, state->nmi_ld1f9_x_03bb[slot]);
        io->ppu_data_write(io->user, tile);
        io->ppu_data_write(io->user, (uint8_t)(tile + 1u));
    }
    mm2_nmi_sprite_upload_epilogue_ld223(state);
}

/* LD22D: $54==0 and $51 bit7 set. Strips bit7 from slot count, then for each slot
 * performs two passes: first pass writes $E4/$E5 at ($03B5+y, $03BB+y), then
 * increments $03BB+y in place (ROM: clc/adc #$01/sta $03BB,y), second pass writes
 * $E6/$E7 at the updated address. Constants derive from $01=$E4 not being reset
 * between the outer loop's two iterations. */
static void ld1f9_mode_b_ld22d(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t count = (uint8_t)(state->z51_sprite_upload_count & 0x7Fu);
    uint8_t y;

    for (y = count; y >= 1u; y--) {
        uint8_t slot = (uint8_t)(y - 1u);
        /* First pass: writes $E4/$E5 at (y_03b5[slot], x_03bb[slot]). */
        mm2_nmi_sprite_upload_b_slot_ld239(state, io, slot, 0xE4u);
        /* ROM: clc / lda $03BB,y / adc #$01 / sta $03BB,y */
        state->nmi_ld1f9_x_03bb[slot]++;
        /* Second pass (jmp LD239): $01 continues from $E6, writes $E6/$E7. */
        mm2_nmi_sprite_upload_b_slot_ld239(state, io, slot, 0xE6u);
    }
    mm2_nmi_sprite_upload_epilogue_ld223(state);
}

/* LD269: $54 != 0. Two sub-paths selected by $54 bit7:
 *   Sub-path A (bit7 clear): initial tile index X = $20.
 *   Sub-path B (bit7 set):   initial tile index X read from PPU at ($03B6, $03BC-2).
 * Both paths then write two consecutive tile pairs at ($03B6, $03BC) and ($03B6, $03BC+1),
 * incrementing $03BC twice. Then perform attribute R-M-W at ($03C2, $03C8) with $03D4 mask
 * and $03CE OR bits. Sub-path B additionally recomputes $03CE from the attribute PPU read.
 * nmi_ld1df_addr_03b6 is the shared $03B6 hi byte used by both LD1DF and LD1F9 Mode C. */
static void ld1f9_mode_c_ld269(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t x;
    uint8_t attr_read = 0u;
    uint8_t attr_value;
    uint8_t iter;

    if ((state->z54_sprite_attr_flag & 0x80u) != 0u) {
        /* Sub-path B: lda $03B6 / ldx $03BC / dex / dex / stx $2006, then two reads. */
        uint8_t read_lo = (uint8_t)(state->nmi_ld1f9_addr_03bc - 2u);
        io->ppu_addr_write(io->user, state->nmi_ld1df_addr_03b6);
        io->ppu_addr_write(io->user, read_lo);
        if (io->ppu_data_read != NULL) {
            /* mm2_ppu_data_read is non-buffered, so a single read returns the
             * byte at the set address; the ROM's extra dummy read only models
             * the NES $2007 buffer delay. */
            x = io->ppu_data_read(io->user);
        } else {
            x = 0u;
        }
    } else {
        /* Sub-path A: ldx #$20. */
        x = 0x20u;
    }

    /* ldy #$02 / LD287 loop: two iterations.  LD1F9 sets PPUCTRL bit2 at entry,
     * so $2007 auto-increments by 32 (one nametable row); each iteration writes
     * X at ($03B6:$03BC) and X+1 one row below, forming a 2x2 door block.  The
     * host PPU only models a +1 increment, so re-address the second write. */
    for (iter = 0u; iter < 2u; ++iter) {
        uint16_t base = (uint16_t)(((uint16_t)state->nmi_ld1df_addr_03b6 << 8)
                                   | state->nmi_ld1f9_addr_03bc);
        uint16_t down = (uint16_t)((base + 32u) & 0x3FFFu);
        io->ppu_addr_write(io->user, (uint8_t)(base >> 8));
        io->ppu_addr_write(io->user, (uint8_t)(base & 0xFFu));
        io->ppu_data_write(io->user, x);
        x++;
        io->ppu_addr_write(io->user, (uint8_t)(down >> 8));
        io->ppu_addr_write(io->user, (uint8_t)(down & 0xFFu));
        io->ppu_data_write(io->user, x);
        x++;
        state->nmi_ld1f9_addr_03bc++;
    }

    /* Set attr address, read (dummy + real), optionally recompute $03CE, re-set, write. */
    io->ppu_addr_write(io->user, state->nmi_ld1f9_attr_03c2);
    io->ppu_addr_write(io->user, state->nmi_ld1f9_attr_03c8);
    if (io->ppu_data_read != NULL) {
        /* Single non-buffered read (see tile-index read above). */
        attr_read = io->ppu_data_read(io->user);
    }
    if ((state->z54_sprite_attr_flag & 0x80u) != 0u) {
        /* ROM: lda $03D4 / eor #$FF / lsr / lsr / and $00 / asl / asl / sta $03CE */
        state->nmi_ld1f9_attr_bits_03ce = (uint8_t)(
            (uint8_t)((uint8_t)((uint8_t)(~state->nmi_ld1f9_attr_mask_03d4) >> 2u) & attr_read) << 2u
        );
    }
    attr_value = (uint8_t)((attr_read & state->nmi_ld1f9_attr_mask_03d4) | state->nmi_ld1f9_attr_bits_03ce);
    io->ppu_addr_write(io->user, state->nmi_ld1f9_attr_03c2);
    io->ppu_addr_write(io->user, state->nmi_ld1f9_attr_03c8);
    io->ppu_data_write(io->user, attr_value);


    /* ROM epilogue LD223: sty $54 / sty $51 with Y=0. */
    state->z54_sprite_attr_flag = 0u;
    mm2_nmi_sprite_upload_epilogue_ld223(state);
}

/* Shared-address contract (ROM evidence):
 * - LD1DF (asm/fixed_bank_labeled.s:2476) writes PPU addr from $03B6/$03B7.
 * - LD1F9 Mode C (asm/fixed_bank_labeled.s:2541) also uses $03B6 as tile-write high byte,
 *   with $03BC as low byte and attribute R-M-W at $03C2/$03C8.
 * This is a time-multiplexed address register in NMI: background stream (LD1DF) and
 * sprite CHR/attr update (LD1F9 Mode C) share $03B6/$03B7 ownership across phases. */
void mm2_nmi_sprite_upload_ld1f9(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    if (state == NULL || io == NULL || io->ppu_addr_write == NULL || io->ppu_data_write == NULL) {
        return;
    }
    if (state->z51_sprite_upload_count == 0u) {
        return;
    }

    /* ROM LD1F9 entry: lda $F7 / ora #$04 / sta $2000 — enable sprite CHR page 1.
     * Net effect per call is zero (LD223 clears bit 2 at tail of every mode). */
    state->zppu_ctrl = (uint8_t)(state->zppu_ctrl | 0x04u);

    if (state->z54_sprite_attr_flag != 0u) {
        /* Mode C: ROM lda $54 / bne LD269. */
        ld1f9_mode_c_ld269(state, io);
    } else if ((state->z51_sprite_upload_count & 0x80u) != 0u) {
        /* Mode B: ROM ldy $51 / bmi LD22D. */
        ld1f9_mode_b_ld22d(state, io);
    } else {
        /* Mode A: ROM fall-through to LD208. */
        ld1f9_mode_a_ld208(state, io);
    }
}

void mm2_reset_body(MM2ResetNmiState *state) {
    if (state == NULL) {
        return;
    }

    state->zppu_ctrl = BACKGROUND_TABLE_RIGHT;
    state->zppu_mask = PPU_MASK_LEFTMOST;
    state->jumped_to_init = true;
}

void mm2_reset_irq_entry(MM2ResetNmiState *state) {
    if (state == NULL) {
        return;
    }

    state->irq_disabled = true;
    state->reset_latch++;
    mm2_reset_body(state);
}

void mm2_nmi_signal(MM2ResetNmiState *state) {
    if (state == NULL) {
        return;
    }

    state->znmi_wait = 1;
    state->znmi_frame++;
}

void mm2_nmi_wait_prepare(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    if (state == NULL) {
        return;
    }

    state->zjoy1_pressed_frame = state->zjoy1_pressed;
    state->zjoy2_pressed_frame = state->zjoy2_pressed;

    if (io != NULL && io->ppu_addr_write != NULL && io->ppu_data_write != NULL) {
        mm2_nmi_screen_update_ld11b(state, io);
        mm2_nmi_palette_upload_ld0f5(state, io);
        mm2_nmi_stream_upload_ld1df(state, io);
        mm2_nmi_port_nt_queue(state, io);
        mm2_nmi_sprite_upload_ld1f9(state, io);
    }

    if (io != NULL && io->background_palette != NULL) {
        io->background_palette(io->user);
    }

    state->znmi_wait = 0;
}

bool mm2_nmi_wait_try_complete(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
) {
    uint8_t joy1;
    uint8_t joy2;

    if (state == NULL) {
        return false;
    }

    if (state->znmi_wait == 0) {
        return false;
    }

    joy1 = state->zjoy1_pressed;
    joy2 = state->zjoy2_pressed;
    if (io != NULL && io->joy_strobe != NULL && io->joy_read_bit != NULL) {
        poll_serial_joy(io, &joy1, &joy2);
    } else if (io != NULL && io->joy_poll != NULL) {
        io->joy_poll(io->user, &joy1, &joy2);
    }

    state->zjoy1_pressed = joy1;
    state->zjoy2_pressed = joy2;

    state->zjoy1_pressed_bits = (uint8_t)((state->zjoy1_pressed ^ state->zjoy1_pressed_frame) & state->zjoy1_pressed);
    state->zjoy2_pressed_bits = (uint8_t)((state->zjoy2_pressed ^ state->zjoy2_pressed_frame) & state->zjoy2_pressed);

    if (io != NULL && io->bankswitch != NULL) {
        io->bankswitch(io->user, return_bank);
    }

    return true;
}

/* LC289 ($C289): clear stage object state at stage entry.
 * ROM sequence:
 *   lda #$00 / sta $05AA / sta $05A7 / sta $05A9 / sta $05A8 / sta $AA
 *   lda #$FE / sta $B1 / rts */
void mm2_object_state_clear_lc289(MM2ResetNmiState *state) {
    if (state == NULL) {
        return;
    }
    state->z05aa_obj_dead = 0u;
    state->z05a7_obj_hi   = 0u;
    state->z05a9_obj_lo   = 0u;
    state->z05a8_obj_bank = 0u;
    state->zaa            = 0u;
    state->zb1_stage      = 0xFEu;
}

/* LC427 ($C427): advance palette animation by one game-frame.
 * ROM sequence:
 *   lda $AA      / bne LC45C (skip if $AA nonzero)
 *   lda $0355    / beq LC45C (skip if step_speed zero = disabled)
 *   inc $44      / cmp $44   / bcs LC45C (skip until sub >= step_speed+1)
 *   lda #$00 / sta $44       (reset sub-counter)
 *   inc $43                  (advance frame index)
 *   lda $43 / cmp $0354 / bcc LC447 (wrap if frame >= frame_count)
 *   lda #$00 / sta $43
 * LC447:
 *   asl*4 → tax              (X = frame_index * 16, offset into $0376 table)
 *   ldy #$00 / loop: lda $0376,x / sta $0356,y (copy 16 bytes)
 *   inc $3A                  (bump palette-dirty latch)
 * LC45C: rts */
void mm2_palette_anim_lc427(MM2ResetNmiState *state) {
    uint8_t frame_offset;
    uint8_t y;

    if (state == NULL) {
        return;
    }
    /* $AA nonzero → skip (player dead / active objects cleared) */
    if (state->zaa != 0u) {
        return;
    }
    /* $0355 == 0 → animation disabled */
    if (state->pal_step_speed_0355 == 0u) {
        return;
    }
    /* inc $44; if step_speed >= new_sub, not yet time to advance */
    state->z44_pal_sub++;
    if (state->pal_step_speed_0355 >= state->z44_pal_sub) {
        return;
    }
    /* Reset sub-counter, advance frame index */
    state->z44_pal_sub = 0u;
    state->z43_pal_frame++;
    if (state->z43_pal_frame >= state->pal_frame_count_0354) {
        state->z43_pal_frame = 0u;
    }
    /* Copy 16 bytes: $0356[0..15] = $0376[frame*16 .. frame*16+15]
     * ROM: asl a / asl a / asl a / asl a = frame * 16 (8-bit, wraps safely)
     * $0356 is both pal_out_0356 and the LOW 16 bytes of the NMI palette upload
     * buffer (nmi_palette_stream[0..15]).  LD0F5 uploads all 32 bytes from $0356
     * every NMI, so both aliases must be kept in sync. */
    frame_offset = (uint8_t)((uint8_t)(state->z43_pal_frame) << 4);
    for (y = 0u; y < 16u; y++) {
        uint8_t byte = state->pal_table_0376[(uint8_t)(frame_offset + y)];
        state->pal_out_0356[y] = byte;
        state->nmi_palette_stream[y] = byte;  /* sync: $0356 == nmi_palette_stream[0..15] */
    }
    /* inc $3A: signal palette needs upload */
    state->z3a_palette_latch++;
}

/* LD0D7 ($D0D7): strobe and read both joystick ports into $23/$24.
 * ROM sequence (asm/fixed_bank_labeled.s:LD0D7, line 2349):
 *   ldx #$01 / stx $4016     -- strobe controller latch high
 *   dex / stx $4016           -- strobe low (latch data)
 *   inx
 *   LD0E1: ldy #$08
 *   LD0E3: lda $4016,x       -- read bit from port X
 *          sta $27
 *          lsr a              -- shift bit0 to carry (or bit1 handled below)
 *          ora $27            -- OR with raw: if bit1 set, bit0 of result is 1
 *          lsr a              -- shift to carry (handles either bit0 or bit1)
 *          ror $23,x          -- rotate carry into $23 (port 0) or $24 (port 1)
 *          dey / bne LD0E3
 *   dex / bpl LD0E1           -- repeat for port 0 (x=0)
 *   rts
 * After 8 iterations, $23/$24 hold the new button states (initial value shifts out). */
void mm2_joy_read_ld0d7(MM2ResetNmiState *state, const MM2ResetNmiIO *io) {
    uint8_t j1;
    uint8_t j2;

    if (state == NULL) {
        return;
    }

    j1 = state->zjoy1_pressed;
    j2 = state->zjoy2_pressed;

    /* Use serial strobe+read if available (matches LD0D7 hardware exactly). */
    if (io != NULL && io->joy_strobe != NULL && io->joy_read_bit != NULL) {
        poll_serial_joy(io, &j1, &j2);
    } else if (io != NULL && io->joy_poll != NULL) {
        io->joy_poll(io->user, &j1, &j2);
    }

    state->zjoy1_pressed = j1;
    state->zjoy2_pressed = j2;
}

/* Set by LC07F (0) / LC0D7 (1) before each present so the host can tell a
 * normal frame sync from an LC0D7 frame-pacing wait (water "slow" hold). */
int g_mm2_lc0d7_present = 0;

/* LC07F ($C07F): main-thread frame-sync — wait one NMI frame.
 * ROM sequence (asm/fixed_bank_labeled.s:LC07F, line 126):
 *   lda $23 / sta $25          -- save joy1 to prev
 *   lda $24 / sta $26          -- save joy2 to prev
 *   jsr LC427                  -- palette animation step (writes $0356, bumps $3A)
 *   lda #$00 / sta $1D         -- arm NMI wait latch
 *   LC08E: lda $1D / beq LC08E -- spin until NMI fires and sets $1D nonzero
 *   jsr LD0D7                  -- read joysticks ($23/$24 updated)
 *   $27 = ($23 XOR $25) AND $23 -- joy1 new-press edges
 *   $28 = ($24 XOR $26) AND $24 -- joy2 new-press edges
 *   lda #$0E / jsr Home_Bankswitch / rts
 *
 * In C, the NMI spin is collapsed: we call mm2_nmi_wait_prepare() inline to do
 * the PPU work that the real NMI performs (OAM DMA, palette upload, tile streams).
 * The bankswitch is modeled via io->bankswitch if provided.
 * return_bank: bank to switch to after frame sync (ROM: #$0E for most callers). */
void mm2_frame_sync_lc07f(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
) {
    if (state == NULL) {
        return;
    }
    g_mm2_lc0d7_present = 0;   /* this present is a normal LC07F frame sync */

    /* lda $23 / sta $25 / lda $24 / sta $26: save current joy as prev-frame. */
    state->zjoy1_pressed_frame = state->zjoy1_pressed;
    state->zjoy2_pressed_frame = state->zjoy2_pressed;

    /* jsr LC427: palette animation step (may update pal_out_0356 + nmi_palette_stream). */
    mm2_palette_anim_lc427(state);

    /* NMI simulation: in hardware, the CPU spins here until NMI fires.
     * We collapse the wait by calling the NMI body inline.
     * The NMI body (Entry_NMI / LCFFD): OAM DMA, LD0F5 (palette), LD1DF, LD1F9.
     * mm2_nmi_wait_prepare encapsulates this (it re-saves prev joy first, but
     * joy hasn't changed since our save above, so the values are identical). */
    if (io != NULL && io->ppu_addr_write != NULL && io->ppu_data_write != NULL) {
        mm2_nmi_screen_update_ld11b(state, io);
        mm2_nmi_palette_upload_ld0f5(state, io);
        mm2_nmi_stream_upload_ld1df(state, io);
        mm2_nmi_port_nt_queue(state, io);
        mm2_nmi_sprite_upload_ld1f9(state, io);
    }
    if (io != NULL && io->background_palette != NULL) {
        io->background_palette(io->user);
    }
    state->znmi_frame++;

    /* $D0C6 PRNG step: the ROM's NMI advances $4A once per frame here.  $4A
     * lives in the frame struct (not this NMI state), so the host owns the
     * step; calling it here covers every frame-sync loop (main + nested
     * streaming), unlike the per-gameplay-loop epilogue. */
    if (io != NULL && io->advance_prng != NULL) {
        io->advance_prng(io->user);
    }

    /* jsr LD0D7: read joystick hardware into $23/$24. */
    mm2_joy_read_ld0d7(state, io);

    /* $27 = ($23 XOR $25) AND $23 — new-press edges for joy1.
     * $28 = ($24 XOR $26) AND $24 — new-press edges for joy2. */
    state->zjoy1_pressed_bits = (uint8_t)((state->zjoy1_pressed ^ state->zjoy1_pressed_frame) & state->zjoy1_pressed);
    state->zjoy2_pressed_bits = (uint8_t)((state->zjoy2_pressed ^ state->zjoy2_pressed_frame) & state->zjoy2_pressed);

    /* lda #return_bank / jsr Home_Bankswitch */
    if (io != NULL && io->bankswitch != NULL) {
        io->bankswitch(io->user, return_bank);
    }
}

/* A FORCED-BLANK frame.  The ROM's blocking uploads (LC644, LA87E, ...) run
 * with NMI disabled: a frame of wall-clock elapses, but none of the NMI body
 * does.  $1C does not advance, the $4A PRNG does not step, no joypad read
 * happens and nothing is pushed to the PPU -- the ROM cannot even reach LC0AB
 * there, since that spins waiting for an NMI that will never fire.
 *
 * Present a host frame so the timeline (and any input tape) advances, and do
 * nothing else.  Modelling these frames with mm2_frame_sync_lc0ab instead ran
 * $1C forward once per blanked frame: on targetedBugs each GAME OVER window
 * put the port 8 ahead (16 by frame 6200), which desynchronised $4A -- whose
 * recurrence reads $1C -- and made an enemy drop an item the ROM did not. */
void mm2_frame_blank_lc0ab(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io
) {
    (void)state;
    if (io != NULL && io->background_palette != NULL) {
        io->background_palette(io->user);
    }
}

/* LC0AB ($C0AB): frame-sync variant used by bank-$0D callers.
 * ROM body matches LC07F byte-for-byte, except tail uses lda #$0D before
 * jsr Home_Bankswitch. */
void mm2_frame_sync_lc0ab(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io
) {
    mm2_frame_sync_lc07f(state, io, 0x0Du);
}

/* LC0D7 ($C0D7): NMI wait with PPU rendering enabled, preserving joy registers.
 * ROM sequence (asm/fixed_bank_labeled.s:LC0D7, line 170):
 *   lda $23 / pha          -- save joy1 current ($23)
 *   lda $24 / pha          -- save joy2 current ($24)
 *   lda $27 / pha          -- save joy1 new-press edges ($27)
 *   lda #$1E / ora $F8     -- $F8 (zppu_mask) |= $1E (enable BG=$08 + sprites=$10)
 *   sta $F8 / sta $2001    -- write back shadow and PPU mask register
 *   lda #$00 / sta $1D     -- arm NMI latch
 *   LC0ED: lda $1D / beq LC0ED  -- spin until NMI fires
 *   pla / sta $27          -- restore joy1 edges
 *   pla / sta $24          -- restore joy2
 *   pla / sta $23          -- restore joy1
 *   lda #$0E / jsr Home_Bankswitch / rts
 * Unlike LC07F: joy registers are SAVED and RESTORED (no new joystick read).
 * Unlike LC07F: $F8/$2001 is set to enable rendering (BG + sprites).
 * Unlike LC07F: LC427 (palette animation) is NOT called.
 * Called by LC352/LC819 as a frame-rate pacing extra-wait when $FC catches $FB. */
void mm2_nmi_render_wait_lc0d7(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t return_bank
) {
    uint8_t saved_joy1;
    uint8_t saved_joy2;
    uint8_t saved_joy1_bits;

    if (state == NULL) {
        return;
    }
    g_mm2_lc0d7_present = 1;   /* this present is an LC0D7 frame-pacing wait */

    /* lda $23 / pha / lda $24 / pha / lda $27 / pha */
    saved_joy1      = state->zjoy1_pressed;
    saved_joy2      = state->zjoy2_pressed;
    saved_joy1_bits = state->zjoy1_pressed_bits;

    /* lda #$1E / ora $F8 / sta $F8 / sta $2001: enable BG ($08) + sprites ($10) */
    state->zppu_mask = (uint8_t)(state->zppu_mask | 0x1Eu);

    /* NMI body inline (replaces the $1D arm+spin):
     * same PPU work sequence as LC07F (screen update, palette, streams, sprites). */
    if (io != NULL && io->ppu_addr_write != NULL && io->ppu_data_write != NULL) {
        mm2_nmi_screen_update_ld11b(state, io);
        mm2_nmi_palette_upload_ld0f5(state, io);
        mm2_nmi_stream_upload_ld1df(state, io);
        mm2_nmi_port_nt_queue(state, io);
        mm2_nmi_sprite_upload_ld1f9(state, io);
    }
    if (io != NULL && io->background_palette != NULL) {
        io->background_palette(io->user);
    }
    state->znmi_frame++;
    /* Frame-pacing NMI wait: the ROM NMI runs $D0C6, advancing $4A here too. */
    if (io != NULL && io->advance_prng != NULL) {
        io->advance_prng(io->user);
    }

    /* pla / sta $27 / pla / sta $24 / pla / sta $23: restore joy registers */
    state->zjoy1_pressed_bits = saved_joy1_bits;
    state->zjoy2_pressed      = saved_joy2;
    state->zjoy1_pressed      = saved_joy1;

    /* lda #return_bank / jsr Home_Bankswitch */
    if (io != NULL && io->bankswitch != NULL) {
        io->bankswitch(io->user, return_bank);
    }
}

/* LC100 ($C100): repeat LC07F exactly count times.
 * ROM sequence (asm/fixed_bank_labeled.s:LC100, line 193):
 *   LC100: pha / jsr LC07F / pla / sec / sbc #$01 / bne LC100 / rts
 * Caller places loop count in A before jsr LC100; each iteration calls LC07F
 * (which bankswitches internally to $0E), then decrements until zero.
 * A count of 0 maps to "no iterations" in C (ROM would loop 256 times — undefined
 * caller behavior — so we guard it as a no-op). */
void mm2_frame_wait_n_lc100(
    MM2ResetNmiState *state,
    const MM2ResetNmiIO *io,
    uint8_t count
) {
    if (state == NULL || count == 0u) {
        return;
    }
    do {
        mm2_frame_sync_lc07f(state, io, 0x0Eu);
        count--;
    } while (count != 0u);
}
