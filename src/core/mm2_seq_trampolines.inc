/* mm2_seq_trampolines.inc — display-sequence + object-step/track-push/
 * frame-sync trampoline block extracted from mm2_frame_loop.c. NOT a standalone
 * TU: #included once by mm2_frame_loop.c so all file-scope symbols stay shared.
 * Do not compile directly. */

/* LBD22 ($BD22, bank 0D): Initialize pointer at 0x03B6-B7 to (0xCD, 0x24), buffer[0x03B8] to 0x94, increment z47 */
void mm2_init_pointer_lbd22(uint8_t *ptr_lo,
                            uint8_t *ptr_hi,
                            uint8_t *buf_03b8,
                            uint8_t *z47)
{
    if (ptr_lo != NULL) {
        *ptr_lo = 0x24u;
    }
    if (ptr_hi != NULL) {
        *ptr_hi = 0xCDu;
    }
    if (buf_03b8 != NULL) {
        *buf_03b8 = 0x94u;
    }
    if (z47 != NULL) {
        (*z47)++;
    }
}

/* LB9E0 ($B9E0, bank 0D): Table lookup with optional index increment, write to dual buffers */
void mm2_table_fill_lb9e0(const uint8_t *z06a0,
                          const uint8_t *zff,
                          const uint8_t *table_lba6f,
                          uint8_t *buf_0368,
                          uint8_t *buf_0370)
{
    uint8_t index;
    uint8_t y;
    
    if (z06a0 == NULL) {
        return;
    }
    
    /* Load index from z06A0 */
    index = *z06a0;
    
    /* Optionally increment based on zFF bit 0 */
    if (zff != NULL && (*zff & 0x01u) == 0) {
        index++;
    }
    
    /* Double the index (shift left) */
    index = (uint8_t)(index << 1);
    
    /* Load 2 bytes from table and write to both buffers */
    for (y = 0; y < 2u; y++) {
        uint8_t value = 0u;
        if (table_lba6f != NULL) {
            value = table_lba6f[index + y];
        }
        
        if (buf_0368 != NULL) {
            buf_0368[y] = value;
        }
        if (buf_0370 != NULL) {
            buf_0370[y] = value;
        }
    }
}

/* LB9FF ($B9FF, bank 0D): Table lookup with early-exit, optional decrement, 12-byte load */
void mm2_table_fill_lb9ff(const uint8_t *z06a0,
                          const uint8_t *zff,
                          const uint8_t *table_lba33,
                          uint8_t *buf_0356)
{
    uint8_t index;
    uint8_t y;
    uint8_t temp;
    
    if (z06a0 == NULL) {
        return;
    }
    
    /* Load index from z06A0 */
    index = *z06a0;
    
    /* Early exit if index is 0 */
    if (index == 0) {
        return;
    }
    
    /* Optionally decrement based on zFF bit 0 */
    if (zff != NULL && (*zff & 0x01u)) {
        index--;
    }
    
    /* Calculate index*12: 
     * temp = index*4; index = index*8 + temp = index*12
     */
    temp = (uint8_t)(index << 2);     /* temp = index*4 */
    index = (uint8_t)((index << 3) + temp);
    for (y = 0u; y < 12u; y++) {
        uint8_t value = 0u;
        if (table_lba33 != NULL) {
            value = table_lba33[index + y];
        }
        if (buf_0356 != NULL) {
            buf_0356[y] = value;
        }
    }
}

/* LBDEC ($BDEC, bank 0D): Sequencer around LBD34/LBD22 with pointer and buffer updates */
void mm2_sequence_lbdec(const uint8_t *z1c,
                        uint8_t *z47,
                        const uint8_t *z2a,
                        const uint8_t *buf_0420,
                        uint8_t *ptr_lo,
                        uint8_t *ptr_hi,
                        uint8_t *buf_03b8,
                        MM2StepFn step_lc0ab,
                        void *user)
{
    /* JSR LBD34 */
    mm2_poll_lbd34(z1c, step_lc0ab, user);

    /* JSR LBD22 */
    mm2_init_pointer_lbd22(ptr_lo, ptr_hi, buf_03b8, z47);

    /* JSR LBD34 */
    mm2_poll_lbd34(z1c, step_lc0ab, user);

    /* INC $03B7 */
    if (ptr_hi != NULL) {
        (*ptr_hi)++;
    }

    /* LDX $2A exists in ROM; retained as a read to keep data dependency explicit. */
    if (z2a != NULL) {
        (void)(*z2a);
    }

    /* LDA $0420 ; STA $03B8 ; INC $47 */
    if (buf_03b8 != NULL) {
        *buf_03b8 = (buf_0420 != NULL) ? *buf_0420 : 0u;
    }
    if (z47 != NULL) {
        (*z47)++;
    }

    /* JSR LBD34 */
    mm2_poll_lbd34(z1c, step_lc0ab, user);

    /* JSR LBD22 */
    mm2_init_pointer_lbd22(ptr_lo, ptr_hi, buf_03b8, z47);

    /* INC $03B7 twice */
    if (ptr_hi != NULL) {
        (*ptr_hi)++;
        (*ptr_hi)++;
    }

    /* JSR LC0AB */
    if (step_lc0ab != NULL) {
        step_lc0ab(user);
    }
}

/* LBD3E ($BD3E, bank 0D): Table-stream sequencer with frame-gated updates */
void mm2_sequence_lbd3e(uint8_t selector_a,
                        const uint8_t *z1c,
                        uint8_t *z47,
                        const uint8_t *buf_0420,
                        uint8_t *ptr_lo,
                        uint8_t *ptr_hi,
                        uint8_t *buf_03b8,
                        const uint8_t *table_be1a,
                        MM2StepFn step_lc0ab,
                        void *user)
{
    uint16_t offset = ((uint16_t)(selector_a & 0x1Fu)) << 4;
    uint8_t stream_low;
    uint8_t i;

    if (ptr_lo != NULL) {
        *ptr_lo = (table_be1a != NULL) ? table_be1a[offset] : 0u;
    }
    offset++;
    if (ptr_hi != NULL) {
        *ptr_hi = (table_be1a != NULL) ? table_be1a[offset] : 0u;
    }
    offset++;

    stream_low = (uint8_t)(offset & 0xFFu);

    for (i = 0; i < 0x0Eu; i++) {
        uint8_t value;

        mm2_poll_lbd34(z1c, step_lc0ab, user);

        if (stream_low == 0xF7u && buf_0420 != NULL && *buf_0420 != 0u) {
            value = *buf_0420;
        } else {
            value = (table_be1a != NULL) ? table_be1a[offset] : 0u;
        }

        if (buf_03b8 != NULL) {
            *buf_03b8 = value;
        }
        if (z47 != NULL) {
            (*z47)++;
        }
        if (ptr_hi != NULL) {
            (*ptr_hi)++;
        }

        offset++;
        stream_low++;
    }

    /* ROM restores caller Y before the final LC0AB; callback model has no Y channel. */
    if (step_lc0ab != NULL) {
        step_lc0ab(user);
    }
}

/* L9AC8 ($9AC8, bank 0D): Descriptor-driven metasprite emitter for one object slot */
void mm2_emit_object_oam_l9ac8(uint8_t object_slot,
                               uint8_t *z00,
                               const uint8_t *obj_type_0400,
                               size_t obj_type_0400_len,
                               const uint8_t *obj_x_hi_0440,
                               size_t obj_x_hi_0440_len,
                               const uint8_t *obj_x_lo_0460,
                               size_t obj_x_lo_0460_len,
                               const uint8_t *obj_y_04a0,
                               size_t obj_y_04a0_len,
                               const uint8_t *table_l9bd3,
                               size_t table_l9bd3_len,
                               const uint8_t *table_l9bde,
                               size_t table_l9bde_len,
                               const uint8_t *bank13_window_8000,
                               size_t bank13_window_len,
                               uint8_t *buf_0200,
                               size_t buf_0200_len)
{
    uint8_t type_index;
    uint8_t desc_lo;
    uint8_t desc_hi;
    uint16_t desc_addr;
    size_t desc_index;
    uint8_t count;
    uint8_t oam_index;
    uint8_t x_lo;
    uint8_t x_hi;
    uint8_t y_add;

    if (z00 == NULL || obj_type_0400 == NULL || obj_x_hi_0440 == NULL ||
        obj_x_lo_0460 == NULL || obj_y_04a0 == NULL || table_l9bd3 == NULL ||
        table_l9bde == NULL || bank13_window_8000 == NULL || buf_0200 == NULL) {
        return;
    }

    if ((size_t)object_slot >= obj_type_0400_len ||
        (size_t)object_slot >= obj_x_hi_0440_len ||
        (size_t)object_slot >= obj_x_lo_0460_len ||
        (size_t)object_slot >= obj_y_04a0_len) {
        return;
    }

    type_index = obj_type_0400[object_slot];
    if ((size_t)type_index >= table_l9bd3_len || (size_t)type_index >= table_l9bde_len) {
        return;
    }

    desc_lo = table_l9bd3[type_index];
    desc_hi = table_l9bde[type_index];
    desc_addr = (uint16_t)(((uint16_t)desc_hi << 8) | desc_lo);
    if (desc_addr < 0x8000u) {
        return;
    }

    desc_index = (size_t)(desc_addr - 0x8000u);
    if (desc_index >= bank13_window_len) {
        return;
    }

    count = bank13_window_8000[desc_index++];
    oam_index = *z00;
    x_lo = obj_x_lo_0460[object_slot];
    x_hi = obj_x_hi_0440[object_slot];
    y_add = obj_y_04a0[object_slot];

    while (count > 0u) {
        uint8_t y_pos;
        uint8_t tile;
        uint8_t attr;
        uint8_t x_off;
        uint16_t x_sum;

        if (desc_index + 3u >= bank13_window_len || (size_t)oam_index + 3u >= buf_0200_len) {
            break;
        }

        y_pos = (uint8_t)(bank13_window_8000[desc_index++] + y_add);
        tile = bank13_window_8000[desc_index++];
        attr = bank13_window_8000[desc_index++];
        x_off = bank13_window_8000[desc_index++];

        buf_0200[oam_index] = y_pos;
        buf_0200[(uint8_t)(oam_index + 1u)] = tile;
        buf_0200[(uint8_t)(oam_index + 2u)] = attr;

        x_sum = (uint16_t)x_off + (uint16_t)x_lo;
        if (((uint16_t)x_hi + (x_sum >> 8)) != 0u) {
            buf_0200[oam_index] = 0xF8u;
        } else {
            buf_0200[(uint8_t)(oam_index + 3u)] = (uint8_t)(x_sum & 0xFFu);
            oam_index = (uint8_t)(oam_index + 4u);
        }

        count--;
    }

    *z00 = oam_index;
}

/* L83D5 ($83D5, bank 0D): Boss animation OAM emission from staged descriptor tables */
void mm2_boss_anim_oam_l83d5(uint8_t z2a,
                             uint8_t *z0680,
                             uint8_t *z06a0,
                             uint8_t obj_x_lo_0460,
                             uint8_t obj_y_04a0,
                             const uint8_t *table_l8781,
                             size_t table_l8781_len,
                             const uint8_t *table_l8789,
                             size_t table_l8789_len,
                             const uint8_t *table_l8791,
                             size_t table_l8791_len,
                             const uint8_t *table_l8799,
                             size_t table_l8799_len,
                             const uint8_t *table_l87ed,
                             size_t table_l87ed_len,
                             const uint8_t *table_l8816,
                             size_t table_l8816_len,
                             const uint8_t *bank13_window_8000,
                             size_t bank13_window_len,
                             uint8_t *buf_0200,
                             size_t buf_0200_len)
{
    uint8_t anim_index;
    uint8_t ptr_index;
    uint8_t desc_lo;
    uint8_t desc_hi;
    uint16_t desc_addr;
    size_t desc_index;
    uint8_t count;
    size_t oam_index;

    if (z0680 == NULL || z06a0 == NULL || table_l8781 == NULL || table_l8789 == NULL ||
        table_l8791 == NULL || table_l8799 == NULL || table_l87ed == NULL ||
        table_l8816 == NULL || bank13_window_8000 == NULL || buf_0200 == NULL) {
        return;
    }

    if ((size_t)z2a >= table_l8781_len || (size_t)z2a >= table_l8789_len ||
        (size_t)z2a >= table_l8791_len) {
        return;
    }

    *z0680 = (uint8_t)(*z0680 + 1u);
    if (*z0680 >= table_l8791[z2a]) {
        *z0680 = 0u;
        *z06a0 = (uint8_t)(*z06a0 + 1u);
        if (*z06a0 > table_l8789[z2a]) {
            *z06a0 = table_l8789[z2a];
        }
    }

    anim_index = (uint8_t)(table_l8781[z2a] + *z06a0);
    if ((size_t)anim_index >= table_l8799_len) {
        return;
    }

    ptr_index = table_l8799[anim_index];
    if ((size_t)ptr_index >= table_l87ed_len || (size_t)ptr_index >= table_l8816_len) {
        return;
    }

    desc_lo = table_l87ed[ptr_index];
    desc_hi = table_l8816[ptr_index];
    desc_addr = (uint16_t)(((uint16_t)desc_hi << 8) | desc_lo);
    if (desc_addr < 0x8000u) {
        return;
    }

    desc_index = (size_t)(desc_addr - 0x8000u);
    if (desc_index >= bank13_window_len) {
        return;
    }

    count = bank13_window_8000[desc_index++];
    oam_index = 0u;

    while (count > 0u) {
        if (desc_index + 3u >= bank13_window_len || oam_index + 3u >= buf_0200_len) {
            break;
        }

        buf_0200[oam_index++] = (uint8_t)(obj_y_04a0 + bank13_window_8000[desc_index++]);
        buf_0200[oam_index++] = bank13_window_8000[desc_index++];
        buf_0200[oam_index++] = bank13_window_8000[desc_index++];
        buf_0200[oam_index++] = (uint8_t)(obj_x_lo_0460 + bank13_window_8000[desc_index++]);

        count--;
    }
}

/* ── ROM tables shared by mm2_boss_pan_l81cd and mm2_boss_textscroll_l8200 ── */
/* L8781 ($8781, bank 0D): animation start index per zone (9 zones) */
/* 9 B, from the player's assets (MM2_ETBL_BOSS81CD_L8781); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l8781;
/* L8789 ($8789, bank 0D): max animation index per zone */
/* 9 B, from the player's assets (MM2_ETBL_BOSS81CD_L8789); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l8789;
/* L8791 ($8791, bank 0D): frames per animation step per zone */
/* 9 B, from the player's assets (MM2_ETBL_BOSS81CD_L8791); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l8791;
/* L8799 ($8799, bank 0D): descriptor pointer index table (84 bytes) */
/* 84 B, from the player's assets (MM2_ETBL_BOSS81CD_L8799); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l8799;
/* L87ED ($87ED, bank 0D): descriptor address low byte.
 * 41 entries ($87ED-$8815): k_boss81cd_l8799 indexes this with ptr_index up to
 * 0x28 (40), so the full 41-entry table ($87ED..$8815, 0x29 bytes) is required.
 * Was truncated to [20] → boss zones whose ptr_index >= 20 (e.g. Wood Man z2a=2
 * uses 0x23-0x28) hit the range guard in mm2_boss_anim_oam_l83d5 and emitted
 * ZERO boss-body OAM sprites → the stage-intro boss was invisible. Verbatim
 * from asm/bank13_labeled.s (L87ED). */
/* 41 B, from the player's assets (MM2_ETBL_BOSS81CD_L87ED); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l87ed;
/* L8816 ($8816, bank 0D): descriptor address high byte.
 * 41 entries ($8816-$883F), sibling of L87ED (same truncation fix). Verbatim
 * from asm/bank13_labeled.s (L8816). */
/* 41 B, from the player's assets (MM2_ETBL_BOSS81CD_L8816); bound in fl_bind_tables. */
static const uint8_t *k_boss81cd_l8816;
/* L8521 ($8521, bank 0D): boss-name text scroll tile pairs.
 * 8 pairs used (FD: 0->2->...->E->10 exit); each pair = (lo, hi) for $0368/$0369. */
/* 24 B, from the player's assets (MM2_ETBL_BOSS8200_L8521); bound in fl_bind_tables. */
static const uint8_t *k_boss8200_l8521;
/* L86D9 ($86D9, bank 0D): CHR zone-text page table (3 zones x 10 pages = 30 entries) */
/* Boss-name strings ($86D9, bank 0D): 8 entries x 10 tile bytes, indexed by
 * z2a_zone*10.  Written one tile every 4th frame to NT B $260A+ (row 16) during
 * the stage-select boss reveal.  Tiles: 0x01=A..0x1A=Z, 0x20=blank. */
/* 80 B, from the player's assets (MM2_ETBL_BOSS8200_L86D9); bound in fl_bind_tables. */
static const uint8_t *k_boss8200_l86d9;

/* L81CD ($81CD, bank 0D): Boss-intro Y-pan phase.
 * Zeros obj_draw_0680[0] and adds 8 to obj_y_hi_04a0[0] each frame,
 * emitting boss animation sprites, until Y reaches 0x78.
 * On exit: obj_anim_06a0[0]++; obj_flags_0420[0] = z23 & 1.
 * Sets *out_zfd=0, *out_zfe=8 for caller to pass to mm2_boss_textscroll_l8200. */
void mm2_boss_pan_l81cd(MM2FrameState *frame,
                         MM2ResetNmiState *nmi,
                         const MM2ResetNmiIO *io,
                         const uint8_t *bank0d_16k,
                         size_t bank0d_len,
                         uint8_t *out_zfd,
                         uint8_t *out_zfe,
                         uint8_t z23)
{
    if (frame == NULL || nmi == NULL) { return; }

    do {
        frame->obj_draw_0680[0] = 0u;
        frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_y_hi_04a0[0] + 8u);
        if (frame->obj_y_hi_04a0[0] == 0x78u) { break; }
        mm2_oam_clear_l8473(frame);
        mm2_boss_anim_oam_l83d5(
            frame->z2a_zone,
            &frame->obj_draw_0680[0],
            &frame->obj_anim_06a0[0],
            frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0],
            k_boss81cd_l8781, MM2_ETBL_LEN_BOSS81CD_L8781,
            k_boss81cd_l8789, MM2_ETBL_LEN_BOSS81CD_L8789,
            k_boss81cd_l8791, MM2_ETBL_LEN_BOSS81CD_L8791,
            k_boss81cd_l8799, MM2_ETBL_LEN_BOSS81CD_L8799,
            k_boss81cd_l87ed, MM2_ETBL_LEN_BOSS81CD_L87ED,
            k_boss81cd_l8816, MM2_ETBL_LEN_BOSS81CD_L8816,
            bank0d_16k, bank0d_len,
            frame->oam_0200, sizeof(frame->oam_0200));
        mm2_boss_sprite_all_l8358(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
    } while (1);

    frame->obj_anim_06a0[0] = (uint8_t)(frame->obj_anim_06a0[0] + 1u);
    frame->obj_flags_0420[0] = z23 & 1u;
    if (out_zfd != NULL) { *out_zfd = 0u; }
    if (out_zfe != NULL) { *out_zfe = 8u; }
}

/* L8200 ($8200, bank 0D): Boss-intro text-scroll and CHR streaming phase.
 * Runs 4 sequential sub-phases:
 *  1. 64-frame text tile scroll: $0368/$0369 updated every 8 frames from L8521.
 *  2. 80-frame boss animation hold.
 *  3. 40-frame boss-name reveal: every 4 frames write one name tile from
 *     L86D9[zone*10 + n] to NT B $260A+ via the LD1DF stream (z47=1, $03B7++).
 *  4. 187-frame final hold, then PPU reset via LA52D.
 * $03B6/$03B7 are PPU CHR streaming address bytes (not in MM2FrameState).
 * $03B8 is the PPU CHR page staging byte. */
void mm2_boss_textscroll_l8200(MM2FrameState *frame,
                                MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *io,
                                const uint8_t *bank0d_16k,
                                size_t bank0d_len,
                                uint8_t *buf_03b6,
                                uint8_t *buf_03b7,
                                uint8_t *buf_03b8)
{
    uint8_t zfd;
    uint8_t zfe;

    if (frame == NULL || nmi == NULL) { return; }

    /* Phase 1: text tile scroll (L8200 main loop, 64 frames).
     * FD is the table index (0->2->...->E->10 triggers exit).
     * FE is the per-tile frame countdown (8->1->0 reload). */
    zfd = 0u;
    zfe = 8u;
    while (1) {
        frame->obj_draw_0680[0] = 0u;
        zfe = (uint8_t)(zfe - 1u);
        if (zfe == 0u) {
            zfe = 8u;
            if ((size_t)(zfd + 1u) < MM2_ETBL_LEN_BOSS8200_L8521) {
                frame->obj_pattern_0356[18] = k_boss8200_l8521[zfd];
                frame->obj_pattern_0356[19] = k_boss8200_l8521[zfd + 1u];
                /* Mirror the boss-name colour ramp into the NMI upload buffers
                 * (ROM LD0F5 uploads $0356 each NMI) so the name fades in. */
                nmi->pal_out_0356[18]       = frame->obj_pattern_0356[18];
                nmi->pal_out_0356[19]       = frame->obj_pattern_0356[19];
                nmi->nmi_palette_stream[18] = frame->obj_pattern_0356[18];
                nmi->nmi_palette_stream[19] = frame->obj_pattern_0356[19];
            }
            zfd = (uint8_t)(zfd + 2u);
            if (zfd == 0x10u) { break; }
        }
        mm2_oam_clear_l8473(frame);
        mm2_boss_anim_oam_l83d5(
            frame->z2a_zone,
            &frame->obj_draw_0680[0],
            &frame->obj_anim_06a0[0],
            frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0],
            k_boss81cd_l8781, MM2_ETBL_LEN_BOSS81CD_L8781,
            k_boss81cd_l8789, MM2_ETBL_LEN_BOSS81CD_L8789,
            k_boss81cd_l8791, MM2_ETBL_LEN_BOSS81CD_L8791,
            k_boss81cd_l8799, MM2_ETBL_LEN_BOSS81CD_L8799,
            k_boss81cd_l87ed, MM2_ETBL_LEN_BOSS81CD_L87ED,
            k_boss81cd_l8816, MM2_ETBL_LEN_BOSS81CD_L8816,
            bank0d_16k, bank0d_len,
            frame->oam_0200, sizeof(frame->oam_0200));
        mm2_boss_sprite_all_l8358(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
    }

    /* Phase 2: 80-frame animation hold (L8232).
     * obj_draw_0680[0] is NOT zeroed: L83D5 advances the animation normally. */
    zfd = 0x50u;
    do {
        mm2_oam_clear_l8473(frame);
        mm2_boss_anim_oam_l83d5(
            frame->z2a_zone,
            &frame->obj_draw_0680[0],
            &frame->obj_anim_06a0[0],
            frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0],
            k_boss81cd_l8781, MM2_ETBL_LEN_BOSS81CD_L8781,
            k_boss81cd_l8789, MM2_ETBL_LEN_BOSS81CD_L8789,
            k_boss81cd_l8791, MM2_ETBL_LEN_BOSS81CD_L8791,
            k_boss81cd_l8799, MM2_ETBL_LEN_BOSS81CD_L8799,
            k_boss81cd_l87ed, MM2_ETBL_LEN_BOSS81CD_L87ED,
            k_boss81cd_l8816, MM2_ETBL_LEN_BOSS81CD_L8816,
            bank0d_16k, bank0d_len,
            frame->oam_0200, sizeof(frame->oam_0200));
        mm2_boss_sprite_all_l8358(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
        zfd = (uint8_t)(zfd - 1u);
    } while (zfd != 0u);

    /* Phase 3: boss-name reveal (L825F, 40 frames).
     * FE = z2a * 10 (indexes into L86D9 for this zone's 10-tile name string).
     * Every 4 frames: write L86D9[fe] to NT B via LD1DF, set z47=1, fe++, $03B7++. */
    if (buf_03b6 != NULL) { *buf_03b6 = 0x26u; }
    if (buf_03b7 != NULL) { *buf_03b7 = 0x0Au; }
    zfe = (uint8_t)(frame->z2a_zone * 10u);
    zfd = 0x28u;
    while (1) {
        if ((zfd & 0x03u) == 0u) {
            if (buf_03b8 != NULL && (size_t)zfe < MM2_ETBL_LEN_BOSS8200_L86D9) {
                *buf_03b8 = k_boss8200_l86d9[zfe];
            }
            /* ROM $826D STA $47 = LD1DF stream upload count (not the LD11B
             * screen-update mode); LD1DF writes the name tile to NT B. */
            nmi->z47_stream_upload_count = 1u;
            zfe = (uint8_t)(zfe + 1u);
            if (buf_03b7 != NULL) { *buf_03b7 = (uint8_t)(*buf_03b7 + 1u); }
        }
        mm2_oam_clear_l8473(frame);
        mm2_boss_anim_oam_l83d5(
            frame->z2a_zone,
            &frame->obj_draw_0680[0],
            &frame->obj_anim_06a0[0],
            frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0],
            k_boss81cd_l8781, MM2_ETBL_LEN_BOSS81CD_L8781,
            k_boss81cd_l8789, MM2_ETBL_LEN_BOSS81CD_L8789,
            k_boss81cd_l8791, MM2_ETBL_LEN_BOSS81CD_L8791,
            k_boss81cd_l8799, MM2_ETBL_LEN_BOSS81CD_L8799,
            k_boss81cd_l87ed, MM2_ETBL_LEN_BOSS81CD_L87ED,
            k_boss81cd_l8816, MM2_ETBL_LEN_BOSS81CD_L8816,
            bank0d_16k, bank0d_len,
            frame->oam_0200, sizeof(frame->oam_0200));
        mm2_boss_sprite_all_l8358(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
        zfd = (uint8_t)(zfd - 1u);
        if (zfd == 0u) { break; }
    }

    /* Phase 4: 187-frame final hold (L828A). */
    zfd = 0xBBu;
    do {
        mm2_oam_clear_l8473(frame);
        mm2_boss_anim_oam_l83d5(
            frame->z2a_zone,
            &frame->obj_draw_0680[0],
            &frame->obj_anim_06a0[0],
            frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0],
            k_boss81cd_l8781, MM2_ETBL_LEN_BOSS81CD_L8781,
            k_boss81cd_l8789, MM2_ETBL_LEN_BOSS81CD_L8789,
            k_boss81cd_l8791, MM2_ETBL_LEN_BOSS81CD_L8791,
            k_boss81cd_l8799, MM2_ETBL_LEN_BOSS81CD_L8799,
            k_boss81cd_l87ed, MM2_ETBL_LEN_BOSS81CD_L87ED,
            k_boss81cd_l8816, MM2_ETBL_LEN_BOSS81CD_L8816,
            bank0d_16k, bank0d_len,
            frame->oam_0200, sizeof(frame->oam_0200));
        mm2_boss_sprite_all_l8358(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
        zfd = (uint8_t)(zfd - 1u);
    } while (zfd != 0u);

    /* Phase 5: PPU shadow reset (L829A -> LA52D). */
    mm2_ppu_reset_shadow_la52d(frame, nmi);
}

/* L9B27/L9B43 ($9B27/$9B43, bank 0D): intro paging + wait + OAM clear sequence */
void mm2_sequence_l9b27(uint8_t *buf_0356,
                        size_t buf_0356_len,
                        uint8_t *zae,
                        uint8_t *zfd,
                        uint8_t *zfe,
                        const uint8_t *table_l9e87,
                        size_t table_l9e87_len,
                        MM2StepFn step_la51d,
                        MM2StepFn step_l9a1d,
                        MM2StepFn step_lc0ab,
                        MM2StepValueFn step_lc051,
                        MM2StepFn step_l8473,
                        void *user)
{
    size_t i;
    uint8_t fd_local;
    uint8_t fe_local;
    uint8_t *fd_ptr = (zfd != NULL) ? zfd : &fd_local;
    uint8_t *fe_ptr = (zfe != NULL) ? zfe : &fe_local;

    if (buf_0356 == NULL || table_l9e87 == NULL) {
        return;
    }

    for (i = 0u; i < 0x20u && i < buf_0356_len; ++i) {
        buf_0356[i] = 0x0Fu;
    }

    if (zae != NULL) {
        *zae = 0x02u;
    }

    if (step_la51d != NULL) {
        step_la51d(user);
    }
    if (step_l9a1d != NULL) {
        step_l9a1d(user);
    }

    *fd_ptr = 0x00u;
    *fe_ptr = 0x08u;

    while (1) {
        *fe_ptr = (uint8_t)(*fe_ptr - 1u);
        if (*fe_ptr == 0u) {
            size_t x = *fd_ptr;
            *fe_ptr = 0x08u;

            if (x + 0x20u <= table_l9e87_len) {
                for (i = 0u; i < 0x20u && i < buf_0356_len; ++i) {
                    buf_0356[i] = table_l9e87[x + i];
                }
            }

            x += 0x20u;
            if (x == 0x60u) {
                break;
            }
            *fd_ptr = (uint8_t)x;
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    if (step_lc051 != NULL) {
        step_lc051(user, 0x11u);
    }

    *fe_ptr = 0x02u;
    while (*fe_ptr != 0u) {
        *fd_ptr = 0xA0u;
        while (*fd_ptr != 0u) {
            if (step_lc0ab != NULL) {
                step_lc0ab(user);
            }
            *fd_ptr = (uint8_t)(*fd_ptr - 1u);
        }
        *fe_ptr = (uint8_t)(*fe_ptr - 1u);
    }

    if (step_l8473 != NULL) {
        step_l8473(user);
    }
}

/* L9945/L9981 ($9945/$9981, bank 0D): shared staged OAM/animation sequence */
void mm2_sequence_l9945(uint8_t z2a,
                        const uint8_t *z1c,
                        uint8_t *zfd,
                        uint8_t *zfe,
                        uint8_t *zae,
                        uint8_t *buf_0366,
                        uint8_t *buf_0356,
                        size_t buf_0356_len,
                        const uint8_t *table_l9bb3,
                        size_t table_l9bb3_len,
                        const uint8_t *table_l9da8,
                        size_t table_l9da8_len,
                        const uint8_t *table_l9da9,
                        size_t table_l9da9_len,
                        MM2StepFn step_lc0ab,
                        MM2StepValueFn step_l9a63,
                        MM2StepValueFn step_lc051,
                        MM2StepFn step_la52d,
                        MM2StepValueFn step_lc05d,
                        void *user)
{
    uint8_t i;
    uint8_t fd_local;
    uint8_t fe_local;
    uint8_t *fd_ptr = (zfd != NULL) ? zfd : &fd_local;
    uint8_t *fe_ptr = (zfe != NULL) ? zfe : &fe_local;

    if (buf_0356 == NULL || table_l9bb3 == NULL || table_l9da8 == NULL || table_l9da9 == NULL) {
        return;
    }
    if ((size_t)z2a >= table_l9da8_len || (size_t)z2a >= table_l9da9_len) {
        return;
    }

    for (i = 0u; i < 0x20u && i < buf_0356_len && i < table_l9bb3_len; ++i) {
        buf_0356[i] = table_l9bb3[i];
    }

    *fd_ptr = 0x37u;
    do {
        uint8_t x_value = ((*fd_ptr & 0x08u) != 0u) ? 0x30u : 0x0Fu;
        if (buf_0366 != NULL) {
            *buf_0366 = x_value;
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        *fd_ptr = (uint8_t)(*fd_ptr - 1u);
    } while ((*fd_ptr & 0x80u) == 0u);

    *fd_ptr = table_l9da8[z2a];
    *fe_ptr = 0x3Eu;
    while (*fe_ptr != 0u) {
        if (step_l9a63 != NULL) {
            step_l9a63(user, *fd_ptr);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        *fe_ptr = (uint8_t)(*fe_ptr - 1u);
    }

    while (1) {
        if (z1c != NULL && (*z1c & 0x03u) == 0u) {
            if (step_lc051 != NULL) {
                step_lc051(user, 0x28u);
            }
            *fd_ptr = (uint8_t)(*fd_ptr + 0x04u);
            if (*fd_ptr == table_l9da9[z2a]) {
                break;
            }
        }

        if (step_l9a63 != NULL) {
            step_l9a63(user, *fd_ptr);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    *fe_ptr = 0x7Du;
    while (*fe_ptr != 0u) {
        if (step_l9a63 != NULL) {
            step_l9a63(user, *fd_ptr);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        *fe_ptr = (uint8_t)(*fe_ptr - 1u);
    }

    if (step_la52d != NULL) {
        step_la52d(user);
    }
    if (zae != NULL) {
        *zae = 0u;
    }
    if (step_lc05d != NULL) {
        step_lc05d(user, 0x0Eu);
    }
}

/* L99E5 ($99E5, bank 0D): clear OAM, then emit slots 0..2 via L9AC8 */
void mm2_emit_three_objects_l99e5(uint8_t *z00,
                                  MM2StepFn step_l8473,
                                  MM2StepValueFn step_l9ac8,
                                  void *user)
{
    uint8_t slot;

    if (z00 == NULL) {
        return;
    }

    if (step_l8473 != NULL) {
        step_l8473(user);
    }

    *z00 = 0u;
    for (slot = 0u; slot < 3u; ++slot) {
        if (step_l9ac8 != NULL) {
            step_l9ac8(user, slot);
        }
    }
}

/* LB8F9 ($B8F9, bank 0D): phase-dependent sprite row renderer */
void mm2_sequence_lb8f9(uint8_t z1c,
                        uint8_t zff,
                        uint8_t z06a0,
                        uint8_t *z00,
                        uint8_t *z0680,
                        uint8_t *z0681,
                        uint8_t *buf_0367,
                        uint8_t *buf_036f,
                        uint8_t *buf_0400,
                        uint8_t *buf_0440,
                        uint8_t *buf_0460,
                        uint8_t *buf_04a0,
                        uint8_t *buf_04a1,
                        uint8_t *buf_04c1,
                        uint8_t *buf_0200,
                        size_t buf_0200_len,
                        const uint8_t *table_lba87,
                        size_t table_lba87_len,
                        const uint8_t *table_lba9d,
                        size_t table_lba9d_len,
                        const uint8_t *table_lbab3,
                        size_t table_lbab3_len,
                        const uint8_t *table_lbac3,
                        size_t table_lbac3_len,
                        const uint8_t *table_lbad3,
                        size_t table_lbad3_len,
                        const uint8_t *table_lbad7,
                        size_t table_lbad7_len,
                        MM2StepFn step_l8473,
                        MM2StepFn step_ld624,
                        MM2StepValueFn step_ld627,
                        void *user)
{
    uint8_t y_phase;
    uint8_t tile_val;
    uint8_t x;
    size_t y;

    if (z00 == NULL || z0680 == NULL || z0681 == NULL || buf_0367 == NULL ||
        buf_036f == NULL || buf_0400 == NULL || buf_0440 == NULL || buf_0460 == NULL ||
        buf_04a0 == NULL || buf_04a1 == NULL || buf_04c1 == NULL || buf_0200 == NULL ||
        table_lba87 == NULL || table_lba9d == NULL || table_lbab3 == NULL ||
        table_lbac3 == NULL || table_lbad3 == NULL || table_lbad7 == NULL) {
        return;
    }

    if (step_l8473 != NULL) {
        step_l8473(user);
    }

    if (z06a0 == 0x05u) {
        y_phase = 0x04u;
        x = 0x30u;
        if ((zff & 0x01u) == 0u) {
            y_phase = 0x05u;
            x = 0x0Fu;
        }
        *buf_0367 = x;
        *buf_036f = (uint8_t)(x & 0x0Fu);
        if (step_ld627 != NULL) {
            step_ld627(user, y_phase);
        }
        return;
    }

    *buf_0460 = 0u;
    *buf_04a0 = 0u;
    *buf_0440 = 0u;
    *z00 = 0u;

    *z0680 = (uint8_t)(*z0680 + 1u);
    if (*z0680 == 0x10u) {
        *z0680 = 0u;
        *buf_0400 = (uint8_t)(*buf_0400 + 1u);
        if (*buf_0400 == 0x04u) {
            *buf_0400 = 0u;
        }
    }

    if (z06a0 >= 0x04u) {
        y_phase = *buf_0400;
        if ((zff & 0x01u) == 0u) {
            y_phase = 0x04u;
        }
        if (step_ld627 != NULL) {
            step_ld627(user, y_phase);
        }
        return;
    }

    if (step_ld624 != NULL) {
        step_ld624(user);
    }

    /* $B965-$B977 is ONE 16-bit add, not two 8-bit ones:
     *     clc / lda $04C1 / adc $BAD3,x / sta $04C1
     *           lda $04A1 / adc $BAD7,x / sta $04A1
     * $04C1 is the fraction and $04A1 the whole pixels the falling-object
     * sprites are placed at ($BA87[x] + $04A1), so the high byte's ADC has to
     * carry in from the low.  $BAD7 is 0 for phases 0..2, which means the
     * ENTIRE fall speed of the leaves, snow and petals ($0080/$0080/$00E5 per
     * frame) lives in that carry -- dropping it left all three hanging in the
     * air.  Phase 3's rain has $BAD7 = 8 and fell whether the carry arrived or
     * not, which is why only it looked right. */
    {
        unsigned int lo = (unsigned int)(*buf_04c1);
        unsigned int hi = (unsigned int)(*buf_04a1);
        if ((size_t)z06a0 < table_lbad3_len) { lo += table_lbad3[z06a0]; }
        if ((size_t)z06a0 < table_lbad7_len) { hi += table_lbad7[z06a0]; }
        hi += (lo >> 8);
        *buf_04c1 = (uint8_t)lo;
        *buf_04a1 = (uint8_t)hi;
    }

    if ((z1c & 0x07u) == 0u) {
        *z0681 = (uint8_t)(*z0681 + 1u);
        if (*z0681 == 0x04u) {
            *z0681 = 0u;
        }
    }

    x = (uint8_t)(((z06a0 << 2) + *z0681) & 0xFFu);
    tile_val = ((size_t)x < table_lbab3_len) ? table_lbab3[x] : 0u;

    if (zff != 0u && z06a0 != 0u) {
        uint8_t nib = (uint8_t)(zff >> 4);
        x = (uint8_t)(((z06a0 << 2) + nib) & 0xFFu);
        if ((size_t)x < table_lbac3_len) {
            tile_val = table_lbac3[x];
        }
    }

    y = *z00;
    x = 0x15u;
    while (1) {
        if ((size_t)x >= table_lba87_len || (size_t)x >= table_lba9d_len || y + 3u >= buf_0200_len) {
            break;
        }

        buf_0200[y++] = (uint8_t)(table_lba87[x] + *buf_04a1);
        buf_0200[y++] = tile_val;
        buf_0200[y++] = 0x03u;
        buf_0200[y++] = table_lba9d[x];

        if (x == 0u) {
            break;
        }
        x--;
    }
}

/* LB224 ($B224, bank 0D): multi-phase sequence helper */
void mm2_sequence_lb224(const uint8_t *z1c,
                        const uint8_t *z27,
                        uint8_t z9a,
                        uint8_t z9b,
                        uint8_t za7,
                        uint8_t *buf_0420,
                        size_t buf_0420_len,
                        uint8_t *buf_0200,
                        size_t buf_0200_len,
                        const uint8_t *table_lb0a9,
                        size_t table_lb0a9_len,
                        const uint8_t *table_lb0bd,
                        size_t table_lb0bd_len,
                        const uint8_t *table_lafcb,
                        size_t table_lafcb_len,
                        const uint8_t *table_lb1f0,
                        size_t table_lb1f0_len,
                        const uint8_t *table_lb1f4,
                        size_t table_lb1f4_len,
                        MM2StepFn step_la898,
                        MM2StepFn step_l8473,
                        MM2StepFn step_la9cc,
                        MM2StepFn step_laa25,
                        MM2StepFn step_la927,
                        MM2StepValueFn step_la98b,
                        MM2StepFn step_la8d4,
                        MM2StepFn step_lc0ab,
                        MM2StepValueFn step_lc051,
                        MM2StepFn step_laa09,
                        void *user)
{
    uint8_t z00_local;
    uint8_t z01_local;
    uint8_t z02_local;
    uint8_t z03_local;
    uint8_t x;

    if (z1c == NULL || z27 == NULL || buf_0420 == NULL || buf_0200 == NULL ||
        table_lb0a9 == NULL || table_lb0bd == NULL || table_lafcb == NULL ||
        table_lb1f0 == NULL || table_lb1f4 == NULL) {
        return;
    }
    if (buf_0420_len < 0x19u || buf_0200_len < 0xD4u ||
        table_lb0a9_len < 0x14u || table_lb0bd_len < 0x14u ||
        table_lafcb_len < 0x28u || table_lb1f0_len < 0x04u ||
        table_lb1f4_len < 0x30u) {
        return;
    }

    if (step_la898 != NULL) {
        step_la898(user);
    }
    if (step_l8473 != NULL) {
        step_l8473(user);
    }
    if (step_la9cc != NULL) {
        step_la9cc(user);
    }

    for (x = 0u; x <= 0x18u; ++x) {
        buf_0420[x] = 0u;
    }

    z00_local = z9a;
    z01_local = (uint8_t)(z9a ^ 0xFFu);
    z03_local = (uint8_t)(za7 + 0x05u);
    if ((size_t)za7 < buf_0420_len) {
        buf_0420[za7] = (uint8_t)(buf_0420[za7] + 1u);
    }

    for (x = 0u; x < 0x14u; ++x) {
        uint8_t src_idx = table_lb0bd[x];
        uint8_t src_val = 0u;
        if (src_idx == 0u) {
            src_val = z00_local;
        } else if (src_idx == 1u) {
            src_val = z01_local;
        }

        src_val = (uint8_t)(src_val & table_lb0a9[x]);
        if (src_val != 0u) {
            src_val = 1u;
        }

        if ((size_t)z03_local < buf_0420_len) {
            buf_0420[z03_local] = src_val;
        }

        z03_local = (uint8_t)(z03_local + 1u);
        if (z03_local == 0x19u) {
            z03_local = 0x05u;
        }
    }

    if (step_laa25 != NULL) {
        step_laa25(user);
    }
    if (step_la927 != NULL) {
        step_la927(user);
    }

    buf_0200[0x30u] = 0xF8u;
    buf_0200[0x34u] = 0xF8u;
    buf_0200[0x38u] = 0xF8u;
    buf_0200[0x3Cu] = 0xF8u;

    for (x = 0u; x < 0x28u; ++x) {
        buf_0200[x] = table_lafcb[x];
    }
    for (x = 0u; x < 0x04u; ++x) {
        buf_0200[0x28u + x] = table_lb1f0[x];
    }

    z00_local = (uint8_t)((z9a << 1) | 0x01u);
    z01_local = z9b;
    if ((z9a & 0x80u) != 0u) {
        z01_local = (uint8_t)((z01_local << 1) | 0x01u);
    } else {
        z01_local = (uint8_t)(z01_local << 1);
    }

    x = 0u;
    z02_local = 0x0Cu;
    while (z02_local != 0u) {
        uint8_t carry = (uint8_t)(z01_local & 0x01u);
        uint8_t carry_after_ror;
        z01_local >>= 1;
        carry_after_ror = (uint8_t)(z00_local & 0x01u);
        z00_local = (uint8_t)((z00_local >> 1) | (carry ? 0x80u : 0u));

        if (carry_after_ror != 0u) {
            uint8_t k;
            for (k = 0u; k < 4u; ++k) {
                if ((size_t)x < table_lb1f4_len && (size_t)(0xA4u + x) < buf_0200_len) {
                    buf_0200[0xA4u + x] = table_lb1f4[x];
                }
                x = (uint8_t)(x + 1u);
            }
        } else {
            x = (uint8_t)(x + 4u);
        }

        z02_local = (uint8_t)(z02_local - 1u);
    }

    if (step_la98b != NULL) {
        step_la98b(user, 0x07u);
    }
    if (step_la8d4 != NULL) {
        step_la8d4(user);
    }

    while (((*z27) & 0x01u) == 0u) {
        buf_0200[0x28u] = (((*z1c) & 0x08u) != 0u) ? 0xF8u : 0x98u;
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    if (step_lc051 != NULL) {
        step_lc051(user, 0x42u);
    }
    if (step_la898 != NULL) {
        step_la898(user);
    }
    if (step_l8473 != NULL) {
        step_l8473(user);
    }
    if (step_laa09 != NULL) {
        step_laa09(user);
    }
}

/* LB175/LB17C ($B175/$B17C, bank 0D): shared control loop */
void mm2_loop_lb175(const uint8_t *z1c,
                    const uint8_t *z27,
                    uint8_t *zfd,
                    uint8_t *buf_0200,
                    size_t buf_0200_len,
                    const uint8_t *table_lb1e9,
                    size_t table_lb1e9_len,
                    const uint8_t *table_lb1ed,
                    size_t table_lb1ed_len,
                    MM2StepFn step_la8d4,
                    MM2StepFn step_lc0ab,
                    MM2StepFn step_lb224,
                    MM2StepValueFn step_lc051,
                    MM2StepFn step_lb1d5,
                    void *user)
{
    uint8_t i;

    if (z1c == NULL || z27 == NULL || zfd == NULL || buf_0200 == NULL ||
        table_lb1e9 == NULL || table_lb1ed == NULL) {
        return;
    }
    if (buf_0200_len < 4u || table_lb1e9_len < 4u || table_lb1ed_len < 3u) {
        return;
    }

    if (step_la8d4 != NULL) {
        step_la8d4(user);
    }
    *zfd = 0u;

    while (1) {
        uint8_t a = (uint8_t)(*z27 & 0x3Cu);
        if (a != 0u) {
            if ((a & 0x08u) != 0u) {
                if (*zfd == 0x02u) {
                    if (step_lb224 != NULL) {
                        step_lb224(user);
                    }
                    if (step_la8d4 != NULL) {
                        step_la8d4(user);
                    }
                    *zfd = 0u;
                    continue;
                }
                if (step_lb1d5 != NULL) {
                    step_lb1d5(user);
                }
                return;
            }

            if (step_lc051 != NULL) {
                step_lc051(user, 0x2Fu);
            }

            if (((*z27) & 0x24u) == 0u) {
                *zfd = (uint8_t)(*zfd - 1u);
                if ((*zfd & 0x80u) != 0u) {
                    *zfd = 0x02u;
                }
            } else {
                *zfd = (uint8_t)(*zfd + 1u);
                if (*zfd == 0x03u) {
                    *zfd = 0u;
                }
            }
        }

        for (i = 0u; i < 4u; ++i) {
            buf_0200[i] = table_lb1e9[i];
        }

        if (((*z1c) & 0x08u) == 0u && *zfd < table_lb1ed_len) {
            buf_0200[0] = table_lb1ed[*zfd];
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }
}

/* LBBC9/LBBDD/LBC27/LBC4E ($BBC9/$BBDD/$BC27/$BC4E, bank 0D): shared state loop */
void mm2_loop_lbbc9(const uint8_t *z1c,
                    const uint8_t *z27,
                    uint8_t *zfd,
                    uint8_t *buf_0200,
                    size_t buf_0200_len,
                    uint8_t *buf_0356,
                    size_t buf_0356_len,
                    uint8_t *buf_0374,
                    uint8_t *buf_0700,
                    size_t buf_0700_len,
                    const uint8_t *table_lbf70,
                    size_t table_lbf70_len,
                    const uint8_t *table_lbf6e,
                    size_t table_lbf6e_len,
                    MM2StepFn step_lc0ab,
                    MM2StepFn step_lb224,
                    MM2StepFn step_ld624,
                    MM2StepValueFn step_lc051,
                    MM2StepFn step_la52d,
                    void *user)
{
    if (z1c == NULL || z27 == NULL || zfd == NULL || buf_0200 == NULL ||
        buf_0356 == NULL || buf_0374 == NULL || buf_0700 == NULL ||
        table_lbf70 == NULL || table_lbf6e == NULL) {
        return;
    }
    if (buf_0200_len <= 0xFFu || buf_0356_len < 0x20u || buf_0700_len < 0x20u ||
        table_lbf70_len < 4u || table_lbf6e_len < 2u) {
        return;
    }

    while (1) {
        uint8_t i;

        /* LBBC9: seed footer bytes and reset state */
        for (i = 0u; i < 4u; ++i) {
            buf_0200[0xFCu + i] = table_lbf70[i];
        }
        *buf_0374 = 0x30u;
        *zfd = 0u;

        /* LBBDD loop */
        while (1) {
            uint8_t a = ((*zfd < table_lbf6e_len) ? table_lbf6e[*zfd] : 0u);
            buf_0200[0xFCu] = a;
            if (((*z1c) & 0x08u) == 0u) {
                buf_0200[0xFCu] = 0xF8u;
            }

            a = (uint8_t)((*z27) & 0x3Cu);
            if (a != 0u) {
                if ((a & 0x08u) != 0u) {
                    break;
                }
                if (step_lc051 != NULL) {
                    step_lc051(user, 0x2Fu);
                }
                *zfd ^= 0x01u;
            }

            if (step_lc0ab != NULL) {
                step_lc0ab(user);
            }
        }

        if (*zfd != 0u) {
            /* LBC5E */
            if (step_la52d != NULL) {
                step_la52d(user);
            }
            return;
        }

        /* LBC12: backup and run sub-phases */
        for (i = 0u; i < 0x20u; ++i) {
            buf_0700[i] = buf_0356[i];
        }
        if (step_lb224 != NULL) {
            step_lb224(user);
        }
        if (step_ld624 != NULL) {
            step_ld624(user);
        }
        *zfd = 0x05u;

        /* LBC27/LBC4E: timed reveal loop */
        while (1) {
            if (((*z1c) & 0x03u) == 0u) {
                int x = 0x1F;
                while (x >= 0) {
                    uint8_t cur = buf_0356[(size_t)x];
                    if (cur == 0x0Fu) {
                        buf_0356[(size_t)x] = (uint8_t)(buf_0700[(size_t)x] & 0x0Fu);
                    } else {
                        uint8_t next = (uint8_t)(cur + 0x10u);
                        if (next == buf_0700[(size_t)x] || next < buf_0700[(size_t)x]) {
                            buf_0356[(size_t)x] = next;
                        }
                    }
                    x--;
                }

                *zfd = (uint8_t)(*zfd - 1u);
                if (*zfd == 0u) {
                    break;
                }
            }

            if (step_lc0ab != NULL) {
                step_lc0ab(user);
            }
        }

        /* LBC5B -> LBBC9 (outer while restarts) */
    }
}

/* LBC62 ($BC62, bank 0D): multi-phase timed sequence helper */
void mm2_sequence_lbc62(const uint8_t *z2a,
                        uint8_t *zfd,
                        uint8_t *buf_035c,
                        uint8_t *buf_035d,
                        uint8_t *buf_0366,
                        uint8_t *buf_0368,
                        uint8_t *buf_0369,
                        uint8_t *buf_0370,
                        uint8_t *buf_0371,
                        uint8_t *buf_0373,
                        size_t buf_0373_len,
                        uint8_t *buf_0400,
                        uint8_t *buf_0420,
                        const uint8_t *table_lbf74,
                        size_t table_lbf74_len,
                        const uint8_t *table_lbf5a,
                        size_t table_lbf5a_len,
                        const uint8_t *table_lbf5b,
                        size_t table_lbf5b_len,
                        const uint8_t *table_c281,
                        size_t table_c281_len,
                        MM2StepFn step_l8473,
                        MM2StepFn step_lbdb7,
                        MM2StepFn step_lc0ab,
                        MM2StepFn step_ld624,
                        MM2StepValueFn step_lbd3e,
                        MM2StepFn step_lbdab,
                        MM2StepFn step_lbdec,
                        void *user)
{
    if (z2a == NULL || zfd == NULL || buf_035c == NULL || buf_035d == NULL ||
        buf_0366 == NULL || buf_0368 == NULL || buf_0369 == NULL || buf_0370 == NULL ||
        buf_0371 == NULL || buf_0373 == NULL || buf_0400 == NULL || buf_0420 == NULL ||
        table_lbf74 == NULL || table_lbf5a == NULL || table_lbf5b == NULL || table_c281 == NULL) {
        return;
    }
    if (buf_0373_len < 3u || table_lbf74_len < 3u) {
        return;
    }

    *buf_035c = 0x0Fu;
    *buf_035d = 0x0Fu;

    buf_0373[0] = table_lbf74[0];
    buf_0373[1] = table_lbf74[1];
    buf_0373[2] = table_lbf74[2];

    if (step_l8473 != NULL) {
        step_l8473(user);
    }
    if (step_lbdb7 != NULL) {
        step_lbdb7(user);
    }

    *zfd = 0x7Du;
    while (*zfd != 0u) {
        *buf_0366 = (((*zfd) & 0x08u) != 0u) ? 0x15u : 0x0Fu;
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        *zfd = (uint8_t)(*zfd - 1u);
    }

    *buf_0400 = 0x07u;
    if (step_ld624 != NULL) {
        step_ld624(user);
    }

    if (step_lbd3e != NULL) {
        step_lbd3e(user, 0x0Au);
        step_lbd3e(user, 0x0Bu);
    }
    if (step_lbdab != NULL) {
        step_lbdab(user);
    }
    if (step_lbdb7 != NULL) {
        step_lbdb7(user);
    }

    {
        uint8_t idx = *z2a;
        uint8_t a = ((size_t)idx < table_c281_len) ? table_c281[idx] : 0u;
        a = (uint8_t)(a >> 1);
        a = (uint8_t)(a | 0xA0u);
        *buf_0420 = a;
        *buf_0420 = (uint8_t)(*buf_0420 + 1u);
    }

    if (step_lbd3e != NULL) {
        step_lbd3e(user, 0x0Fu);
        step_lbd3e(user, 0x0Cu);
        step_lbd3e(user, 0x0Du);
        step_lbd3e(user, 0x0Eu);
    }
    if (step_lbdab != NULL) {
        step_lbdab(user);
    }
    if (step_lbdb7 != NULL) {
        step_lbdb7(user);
    }
    if (step_l8473 != NULL) {
        step_l8473(user);
    }

    *buf_0400 = 0x06u;
    if (step_ld624 != NULL) {
        step_ld624(user);
    }
    if (step_lbdec != NULL) {
        step_lbdec(user);
    }

    if (step_lbd3e != NULL) {
        uint8_t sel;
        step_lbd3e(user, 0x08u);
        step_lbd3e(user, 0x09u);
        sel = (uint8_t)((*buf_0420 & 0x0Fu) + 0x0Fu);
        step_lbd3e(user, sel);
    }

    *zfd = 0x7Du;
    while (*zfd != 0u) {
        uint8_t x = 0x12u;
        uint8_t a;

        if (((*zfd) & 0x01u) == 0u) {
            x = (uint8_t)(((*z2a) + 1u) << 1);
        }

        a = ((size_t)x < table_lbf5a_len) ? table_lbf5a[x] : 0u;
        *buf_0368 = a;
        *buf_0370 = a;

        a = ((size_t)x < table_lbf5b_len) ? table_lbf5b[x] : 0u;
        *buf_0369 = a;
        *buf_0371 = a;

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }

        *zfd = (uint8_t)(*zfd - 1u);
    }
}

/* LBB07/LBB2C ($BB07/$BB2C, bank 0D): shared setup/animation sequence */
void mm2_sequence_lbb07(uint8_t popped_a,
                        const uint8_t *z1c,
                        uint8_t *z2a,
                        uint8_t *z47,
                        uint8_t *zfd,
                        uint8_t *buf_0356,
                        size_t buf_0356_len,
                        uint8_t *buf_0368,
                        uint8_t *buf_0369,
                        uint8_t *buf_0370,
                        uint8_t *buf_0371,
                        uint8_t *buf_03b7,
                        uint8_t *buf_03b8,
                        uint8_t *buf_0400,
                        const uint8_t *table_aef9,
                        size_t table_aef9_len,
                        const uint8_t *table_lbe12,
                        size_t table_lbe12_len,
                        const uint8_t *table_lbf5a,
                        size_t table_lbf5a_len,
                        const uint8_t *table_lbf5b,
                        size_t table_lbf5b_len,
                        const uint8_t *table_c281,
                        size_t table_c281_len,
                        MM2StepValueFn step_lc051,
                        MM2StepFn step_l847e,
                        MM2StepValueFn step_la9b2,
                        MM2StepFn step_ld624,
                        MM2StepFn step_lc0ab,
                        MM2StepFn step_lbd34,
                        MM2StepFn step_lbd22,
                        MM2StepValueFn step_lbd3e,
                        MM2StepFn step_lbc62,
                        MM2StepValueFn step_la98b,
                        MM2StepFn step_lbbc9,
                        void *user)
{
    if (z1c == NULL || z2a == NULL || z47 == NULL || zfd == NULL || buf_0356 == NULL ||
        buf_0368 == NULL || buf_0369 == NULL || buf_0370 == NULL || buf_0371 == NULL ||
        buf_03b7 == NULL || buf_03b8 == NULL || buf_0400 == NULL || table_aef9 == NULL ||
        table_lbe12 == NULL || table_lbf5a == NULL || table_lbf5b == NULL || table_c281 == NULL) {
        return;
    }
    if (buf_0356_len < 0x20u || table_aef9_len < 0x3Cu) {
        return;
    }

    *z2a = popped_a;

    if (step_lc051 != NULL) {
        step_lc051(user, 0x17u);
    }
    if (step_l847e != NULL) {
        step_l847e(user);
    }
    if (step_la9b2 != NULL) {
        step_la9b2(user, 0x01u);
    }

    {
        uint8_t x;
        for (x = 0x0Fu;; --x) {
            if ((size_t)(0x10u + x) < buf_0356_len) {
                buf_0356[0x10u + x] = 0x0Fu;
            }
            if (x == 0u) {
                break;
            }
        }
    }

    *buf_0400 = 0x06u;
    if (step_ld624 != NULL) {
        step_ld624(user);
    }

    *zfd = 0x05u;
    while (1) {
        if (((*z1c) & 0x07u) == 0u) {
            mm2_pattern_step_la8ff(buf_0356, table_aef9, 0x1Bu, 0x3Bu, 0x0Fu);
            *zfd = (uint8_t)(*zfd - 1u);
            if (*zfd == 0u) {
                break;
            }
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    if (step_lbd34 != NULL) {
        step_lbd34(user);
    }
    if (step_lbd22 != NULL) {
        step_lbd22(user);
    }
    if (step_lbd34 != NULL) {
        step_lbd34(user);
    }

    *buf_03b7 = (uint8_t)(*buf_03b7 + 1u);
    *buf_03b8 = ((size_t)(*z2a) < table_lbe12_len) ? table_lbe12[*z2a] : 0u;
    *z47 = (uint8_t)(*z47 + 1u);

    if (step_lbd34 != NULL) {
        step_lbd34(user);
    }
    if (step_lbd22 != NULL) {
        step_lbd22(user);
    }

    *buf_03b7 = (uint8_t)(*buf_03b7 + 2u);

    if (step_lc0ab != NULL) {
        step_lc0ab(user);
    }

    if (step_lbd3e != NULL) {
        step_lbd3e(user, 0x08u);
        step_lbd3e(user, 0x09u);
        step_lbd3e(user, *z2a);
        if (*z2a == 0x04u) {
            step_lbd3e(user, 0x13u);
        }
    }

    *zfd = 0x9Cu;
    while (*zfd != 0u) {
        uint8_t x = 0u;
        uint8_t a;

        if (((*zfd) & 0x01u) != 0u) {
            x = (uint8_t)(((*z2a) + 1u) << 1);
        }

        a = ((size_t)x < table_lbf5a_len) ? table_lbf5a[x] : 0u;
        *buf_0368 = a;
        *buf_0370 = a;

        a = ((size_t)x < table_lbf5b_len) ? table_lbf5b[x] : 0u;
        *buf_0369 = a;
        *buf_0371 = a;

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        *zfd = (uint8_t)(*zfd - 1u);
    }

    if ((size_t)(*z2a) < table_c281_len && table_c281[*z2a] != 0u) {
        if (step_lbc62 != NULL) {
            step_lbc62(user);
        }
    }

    if (step_la98b != NULL) {
        step_la98b(user, 0x08u);
    }
    if (step_lc0ab != NULL) {
        step_lc0ab(user);
    }
    if (step_la98b != NULL) {
        step_la98b(user, 0x09u);
    }
    if (step_lc0ab != NULL) {
        step_lc0ab(user);
    }

    if (step_lbbc9 != NULL) {
        step_lbbc9(user);
    }
}

/* LB86C ($B86C, bank 0D): countdown-driven sequence with staged transitions */
void mm2_sequence_lb86c(uint8_t *zfd,
                        uint8_t *zfe,
                        uint8_t *z06a0,
                        uint8_t *z20,
                        uint8_t *z22,
                        const uint8_t *z27,
                        uint8_t *buf_0358,
                        uint8_t *buf_0359,
                        uint8_t *buf_03b6,
                        uint8_t *buf_03b7,
                        uint8_t *z0680,
                        MM2StepFn step_ld637,
                        MM2StepFn step_l8358,
                        MM2StepFn step_lc0ab,
                        MM2StepValueFn step_lc051,
                        MM2StepValueFn step_lba24,
                        MM2StepFn step_ld642,
                        MM2StepFn step_ld64d,
                        MM2StepFn step_la52d,
                        void *user)
{
    if (zfd == NULL || zfe == NULL || z06a0 == NULL || z20 == NULL || z22 == NULL ||
        z27 == NULL || buf_0358 == NULL || buf_0359 == NULL || buf_03b6 == NULL ||
        buf_03b7 == NULL) {
        return;
    }

    while (1) {
        if (step_ld637 != NULL) {
            step_ld637(user);
        }
        if (step_l8358 != NULL) {
            step_l8358(user);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }

        {
            uint16_t timer = (uint16_t)(((uint16_t)(*zfe) << 8) | *zfd);
            timer = (uint16_t)(timer - 1u);
            *zfd = (uint8_t)(timer & 0xFFu);
            *zfe = (uint8_t)((timer >> 8) & 0xFFu);
        }

        if (*zfe != 0u) {
            continue;
        }
        if (*zfd == 0u) {
            break;
        }

        if (*zfd == 0xD0u && *z06a0 >= 0x0Eu) {
            if (step_lc051 != NULL) {
                step_lc051(user, 0x14u);
            }
        }
    }

    while (1) {
        *buf_03b6 = 0x25u;
        *buf_03b7 = 0x80u;
        if (step_lba24 != NULL) {
            step_lba24(user, 0x20u);
        }

        *buf_03b6 = 0x25u;
        *buf_03b7 = 0xC0u;
        if (step_lba24 != NULL) {
            step_lba24(user, 0x20u);
        }

        *z06a0 = (uint8_t)(*z06a0 + 1u);
        if (*z06a0 == 0x10u) {
            break;
        }

        *zfd = 0x49u;
        *zfe = 0x01u;
        if (z0680 != NULL) {
            *z0680 = 0u;   /* $B85D: sta $0680 (current_seq_val), NOT $06A0 */
        }
        *buf_03b6 = 0x25u;
        *buf_03b7 = 0x83u;

        while (1) {
            if (step_ld637 != NULL) {
                step_ld637(user);
            }
            if (step_l8358 != NULL) {
                step_l8358(user);
            }
            if (step_lc0ab != NULL) {
                step_lc0ab(user);
            }

            {
                uint16_t timer = (uint16_t)(((uint16_t)(*zfe) << 8) | *zfd);
                timer = (uint16_t)(timer - 1u);
                *zfd = (uint8_t)(timer & 0xFFu);
                *zfe = (uint8_t)((timer >> 8) & 0xFFu);
            }

            if (*zfe != 0u) {
                continue;
            }
            if (*zfd == 0u) {
                break;
            }

            if (*zfd == 0xD0u && *z06a0 >= 0x0Eu) {
                if (step_lc051 != NULL) {
                    step_lc051(user, 0x14u);
                }
            }
        }
    }

    *buf_0358 = 0x0Fu;
    *buf_0359 = 0x0Fu;
    *z06a0 = 0u;
    *z20 = 0u;

    if (step_ld642 != NULL) {
        step_ld642(user);
    }

    while (1) {
        if (step_ld64d != NULL) {
            step_ld64d(user);
        }
        if (step_l8358 != NULL) {
            step_l8358(user);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }

        if (*z06a0 == 0x3Cu && *z22 == 0u) {
            break;
        }
    }

    while (((*z27) & 0x08u) == 0u) {
        if (step_l8358 != NULL) {
            step_l8358(user);
        }
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    if (step_la52d != NULL) {
        step_la52d(user);
    }
}

/* ============================================================================
 * Bank-0E boss-entry helpers ($836B – $85A2)
 * ============================================================================*/

/* L836B ($836B, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l836b(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L8379 ($8379, bank 0E): jsr $C051; rts
 * A-register (track) provided by caller. */
void mm2_track_push_l8379(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}

/* L8387 ($8387, bank 0E): jsr $C051; rts  (second entry point, same body) */
void mm2_track_push_l8387(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}

/* L8403 ($8403, bank 0E): jsr $CC77; rts */
void mm2_sprite_draw_l8403(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs)
{
    mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L8407 ($8407, bank 0E): display-active init.
 * ROM: lda #$C0; sta $0420; lda #$00; sta $36; sta $2C; jsr $D3A8; rts
 * ---------------------------------------------------------------------------*/
void mm2_display_init_l8407(MM2FrameState *frame)
{
    frame->obj_flags_0420[0] = 0xC0u;
    frame->z36_seq_ctr       = 0x00u;
    frame->z2c_stage_clear   = 0x00u;
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L8412 ($8412, bank 0E): sub-entry of L8407; jsr $D3A8; rts */
void mm2_anim_tick_l8412(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L847A ($847A, bank 0E): jsr $C051; jsr $81DE; rts */
void mm2_boss_entry_l847a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t track, const MM2GameFrameCallbacks *cbs)
{
    mm2_track_queue_push_lc051(frame, track);
    mm2_spawn_masked_set_l81de(frame, nmi, cbs);
}

/* L847D ($847D, bank 0E): jsr $81DE; rts */
void mm2_spawn_set_l847d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2GameFrameCallbacks *cbs)
{
    mm2_spawn_masked_set_l81de(frame, nmi, cbs);
}

/* ---------------------------------------------------------------------------
 * L8481 ($8481, bank 0E): write 3 sprite attribute bytes from ROM table L849A
 * into five spr_* arrays at descending Y indices [2..0].
 * ROM: ldy #$02; loop: lda L849A,x; sta $035F/$037F/$038F/$039F/$03AF,y;
 *      dex; dey; bpl loop; rts
 * Table L849A (6 bytes): {$21,$11,$01,$19,$09,$0A}
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l8481_attr_l849a[6] = {
    0x21u, 0x11u, 0x01u, 0x19u, 0x09u, 0x0Au
};

void mm2_boss_attr_write_l8481(MM2FrameState *frame, uint8_t x_idx)
{
    uint8_t y = 2u;
    do {
        uint8_t val = k_l8481_attr_l849a[x_idx];
        frame->spr_y_035f[y]    = val;
        frame->spr_tile_037f[y] = val;
        frame->spr_attr_038f[y] = val;
        frame->spr_x_039f[y]   = val;
        frame->spr_pal_03af[y]  = val;
        x_idx--;
        if (y == 0u) { break; }
        y--;
    } while (1);
}

/* ---------------------------------------------------------------------------
 * L8521 ($8521, bank 0E): animation tick + wall-collision check for slot 0.
 * ROM: jsr $D3A8; lda $0460→$08; lda $0440→$09; lda $04A0→$0A; lda #0→$0B;
 *      jsr $CBC3; lda $00; cmp #$04; bne done; lda #$04; sta $FB; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_pos_check_l8521(MM2FrameState *frame,
                          const uint8_t *collision_bank_16k)
{
    uint8_t z08, z09, z0a, z0b, result;

    mm2_stage_anim_tick_ld3a8(frame);

    z08 = frame->obj_x_hi_0460[0];
    z09 = frame->obj_x_page_0440[0];
    z0a = frame->obj_y_hi_04a0[0];
    z0b = 0u;

    result = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b,
                                      collision_bank_16k);
    if (result == 0x04u) {
        frame->zfb_pace = 0x04u;
    }
}

/* L855A ($855A, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l855a(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L858A ($858A, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l858a(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L85A2 ($85A2, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l85a2(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* ============================================================================
 * Fixed-bank object Y-velocity helpers ($F0B3, $F242)
 * ============================================================================*/

/* ---------------------------------------------------------------------------
 * LF0B3 ($F0B3, fixed bank): store y_hi into obj_y_hi; clear obj_y_lo (frac);
 * if obj_flags_0420[slot] bit2 set, init obj_yvel_lo=$C0, obj_yvel_hi=$FF.
 * ROM: sta $04A0,x; lda #$00; sta $04C0,x; lda $0420,x; and #$04; beq done;
 *      lda #$C0; sta $0660,x; lda #$FF; sta $0640,x; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_ypos_vinit_lf0b3(MM2FrameState *frame, uint8_t slot, uint8_t y_hi)
{
    frame->obj_y_hi_04a0[slot]  = y_hi;
    frame->obj_y_lo_04c0[slot]  = 0x00u;

    if ((MM2_OFLAGS(frame, slot) & 0x04u) != 0u) {
        frame->obj_yvel_lo_0660[slot] = 0xC0u;
        frame->obj_yvel_hi_0640[slot] = 0xFFu;
    }
}

/* ---------------------------------------------------------------------------
 * LF242 ($F242, fixed bank): restore carry flag (modelled as bool), then if
 * carry is set, negate the 16-bit Y-velocity (obj_yvel_lo_0660, obj_yvel_hi_0640).
 * ROM: plp; bcc done; lda $0660,x; eor #$FF; adc #$01; sta $0660,x;
 *      lda $0640,x; eor #$FF; adc #$00; sta $0640,x; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_yvel_negate_lf242(MM2FrameState *frame, uint8_t slot, bool carry)
{
    if (carry) {
        uint8_t lo     = frame->obj_yvel_lo_0660[slot];
        uint8_t hi     = frame->obj_yvel_hi_0640[slot];
        uint8_t lo_new = (uint8_t)(~lo + 1u);
        uint8_t c_out  = (lo_new == 0u) ? 1u : 0u;
        frame->obj_yvel_lo_0660[slot] = lo_new;
        frame->obj_yvel_hi_0640[slot] = (uint8_t)((uint8_t)(~hi) + c_out);
    }
}

/* ============================================================================
 * Bank-0D helpers ($938F, $9B7F, $A8BB, $A8FB, $A9C5)
 * ============================================================================*/

/* L938F ($938F, bank 0D): jsr $C051; rts */
void mm2_track_push_l938f(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}

/* L9B7F ($9B7F, bank 0D): jsr $8473; rts */
void mm2_oam_clear_l9b7f(MM2FrameState *frame)
{
    mm2_oam_clear_l8473(frame);
}

/* LA9C5 ($A9C5, bank 0D): jsr $8473; jsr $A51D; rts */
void mm2_oam_ppu_enable_la9c5(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_oam_clear_l8473(frame);
    mm2_ppu_enable_gameplay_la51d(frame, nmi);
}

/* LA8BB ($A8BB, bank 0D): jsr $A8BF; rts */
void mm2_pattern_decay_la8bb(uint8_t *obj_pattern_0356,
                               uint8_t x_start,
                               uint8_t stop_after_dex)
{
    mm2_pattern_decay_la8bf(obj_pattern_0356, x_start, stop_after_dex);
}

/* LA8FB ($A8FB, bank 0D): jsr $A8FF; rts */
void mm2_pattern_step_la8fb(uint8_t *obj_pattern_0356,
                              const uint8_t *table_aef9,
                              uint8_t x_start,
                              uint8_t y_start,
                              uint8_t stop_after_dex)
{
    mm2_pattern_step_la8ff(obj_pattern_0356, table_aef9,
                            x_start, y_start, stop_after_dex);
}

/* ============================================================================
 * Bank-0E object-step and anim-tick wrappers ($85EA – $9EAF)
 * ============================================================================*/

/* L85EA ($85EA, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l85ea(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L8688 ($8688, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l8688(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L8764 ($8764, bank 0E): jsr $D3A8; rts */
void mm2_anim_tick_l8764(MM2FrameState *frame)
{
    mm2_stage_anim_tick_ld3a8(frame);
}

/* L91F6 ($91F6, bank 0E): jsr $CC77; rts */
void mm2_sprite_draw_l91f6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs)
{
    mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
}

/* L951D ($951D, bank 0E): jsr $EEBA; rts */
bool mm2_object_step_l951d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* L963A ($963A, bank 0E): jsr $EEBA; rts */
bool mm2_object_step_l963a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* L976B ($976B, bank 0E): jsr $EEBA; rts */
bool mm2_object_step_l976b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* L9885 ($9885, bank 0E): jsr $EFB3; rts */
bool mm2_object_step_l9885(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* L9EAF ($9EAF, bank 0E): jsr $EFB3; rts */
bool mm2_object_step_l9eaf(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* ============================================================================
 * Bank-0D PPU / frame-sync wrappers ($A9C8 – $BE0E)
 * ============================================================================*/

/* LA9C8 ($A9C8, bank 0D): jsr $A51D; rts */
void mm2_ppu_enable_la9c8(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_ppu_enable_gameplay_la51d(frame, nmi);
}

/* LB8F5 ($B8F5, bank 0D): jsr $A52D; rts */
void mm2_ppu_reset_lb8f5(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_ppu_reset_shadow_la52d(frame, nmi);
}

/* LBA2F ($BA2F, bank 0D): jsr $C0AB; rts */
void mm2_frame_sync_lba2f(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io)
{
    mm2_frame_sync_lc0ab(nmi, io);
}

/* LBDA7 ($BDA7, bank 0D): jsr $C0AB; rts */
void mm2_frame_sync_lbda7(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io)
{
    mm2_frame_sync_lc0ab(nmi, io);
}

/* LBE0E ($BE0E, bank 0D): jsr $C0AB; rts */
void mm2_frame_sync_lbe0e(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io)
{
    mm2_frame_sync_lc0ab(nmi, io);
}

/* ============================================================================
 * Fixed-bank energy-bar, track, and object-step wrappers ($CFA4 – $DFCA)
 * ============================================================================*/

/* LCFA4 ($CFA4, fixed bank): jsr $CFA8; rts */
bool mm2_draw_energy_bar_lcfa4(MM2FrameState *frame,
                                uint8_t fill, uint8_t x_pos, uint8_t attr)
{
    return mm2_draw_energy_bar_lcfa8(frame, fill, x_pos, attr);
}

/* LDE14 ($DE14, fixed bank): jsr $EEEF; rts */
bool mm2_object_step_lde14(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}

/* LDE31 ($DE31, fixed bank): jsr $C051; rts */
void mm2_track_push_lde31(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}

/* LDE6A ($DE6A, fixed bank): jsr $EEEF; rts */
bool mm2_object_step_lde6a(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}

/* LDF69 ($DF69, fixed bank): jsr $EEEF; rts */
bool mm2_object_step_ldf69(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}

/* LDFCA ($DFCA, fixed bank): jsr $EEEF; rts */
bool mm2_object_step_ldfca(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}

/* ============================================================================
 * Mass-lifted JSR+RTS wrappers (auto-generated batch)
 * ============================================================================*/

/* ---- Bank 0B: JSR 0xC051 (mm2_track_queue_push_lc051) ---- */
/* L813A ($813A, bank 0B): JSR $C051; rts */
void mm2_track_push_l813a(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* L8996 ($8996, bank 0B): JSR $C051; rts */
void mm2_track_push_l8996(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* L8F76 ($8F76, bank 0B): JSR $C051; rts */
void mm2_track_push_l8f76(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* L9365 ($9365, bank 0B): JSR $C051; rts */
void mm2_track_push_l9365(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* L9E2C ($9E2C, bank 0B): JSR $C051; rts */
void mm2_track_push_l9e2c(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* L9F96 ($9F96, bank 0B): JSR $C051; rts */
void mm2_track_push_l9f96(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* LA0A5 ($A0A5, bank 0B): JSR $C051; rts */
void mm2_track_push_la0a5(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* LA12A ($A12A, bank 0B): JSR $C051; rts */
void mm2_track_push_la12a(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* ---- Bank 0E: JSR 0x998D (l998d_sprite_write) ---- */
/* L95AD ($95AD, bank 0E): JSR $998D; rts */
void mm2_sprite_write_l95ad(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t start_y)
{
    l998d_sprite_write(frame, nmi, start_y);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* L9827 ($9827, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l9827(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* L98DF ($98DF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l98df(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* L9FC8 ($9FC8, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l9fc8(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA150 ($A150, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la150(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LA165 ($A165, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la165(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LA188 ($A188, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la188(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA304 ($A304, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la304(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LA47A ($A47A, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la47a(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA4A2 ($A4A2, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la4a2(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LA4BE ($A4BE, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la4be(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xF159 (mm2_spawn_obj_lf159) ---- */
/* LA552 ($A552, bank 0E): JSR $F159; rts */
uint8_t mm2_spawn_obj_la552(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t type_a, const MM2GameFrameCallbacks *cbs)
{
    return mm2_spawn_obj_lf159(frame, nmi, type_a, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA653 ($A653, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la653(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LA72A ($A72A, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la72a(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LA7CF ($A7CF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la7cf(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA812 ($A812, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la812(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LA873 ($A873, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la873(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LA9E8 ($A9E8, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la9e8(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LAB85 ($AB85, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lab85(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LABA0 ($ABA0, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_laba0(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LAC9D ($AC9D, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lac9d(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LAD48 ($AD48, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lad48(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LAD9B ($AD9B, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lad9b(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LAF48 ($AF48, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_laf48(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LAFDC ($AFDC, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lafdc(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB017 ($B017, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb017(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB0C7 ($B0C7, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb0c7(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LB0F2 ($B0F2, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb0f2(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LB1FF ($B1FF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb1ff(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LB26E ($B26E, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb26e(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LB492 ($B492, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb492(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LB4CC ($B4CC, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb4cc(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LB540 ($B540, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb540(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LB558 ($B558, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb558(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LB561 ($B561, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb561(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LB5E1 ($B5E1, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb5e1(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LB622 ($B622, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb622(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LB6D5 ($B6D5, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb6d5(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB71C ($B71C, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb71c(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB747 ($B747, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb747(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB763 ($B763, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb763(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB814 ($B814, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb814(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB822 ($B822, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb822(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LB851 ($B851, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb851(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xC051 (mm2_track_queue_push_lc051) ---- */
/* LB96D ($B96D, bank 0E): JSR $C051; rts */
void mm2_track_push_lb96d(MM2FrameState *frame, uint8_t track)
{
    mm2_track_queue_push_lc051(frame, track);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LBA62 ($BA62, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lba62(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* LBB06 ($BB06, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbb06(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LBBD3 ($BBD3, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbbd3(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LBC29 ($BC29, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbc29(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LBC75 ($BC75, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbc75(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* LBC7E ($BC7E, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbc7e(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEEBA (mm2_object_step_leeba) ---- */
/* LBCA3 ($BCA3, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbca3(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}
/* ---- Bank 0E: JSR 0xEFB3 (mm2_object_step_lefb3) ---- */
/* LBD00 ($BD00, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbd00(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}
/* ---- Bank fixed: JSR 0xC07F (mm2_frame_sync_lc07f) ---- */
/* LC382 ($C382, bank fixed): JSR $C07F; rts */
void mm2_frame_sync_lc382(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io, uint8_t return_bank)
{
    mm2_frame_sync_lc07f(nmi, io, return_bank);
}
/* ---- Bank fixed: JSR 0xEEEF (mm2_object_step_leeef) ---- */
/* LE012 ($E012, bank fixed): JSR $EEEF; rts */
bool mm2_object_step_le012(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}
/* LE074 ($E074, bank fixed): JSR $EEEF; rts */
bool mm2_object_step_le074(MM2FrameState *frame, uint8_t slot)
{
    return mm2_object_step_leeef(frame, slot);
}
