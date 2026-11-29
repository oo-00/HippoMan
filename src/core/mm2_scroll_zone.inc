/* Defined in mm2_boss_handlers.inc (both are included by mm2_frame_loop.c). */
static void mm2_gauntlet_take_exit(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs);

/* mm2_scroll_zone.inc — zone/camera scroll + nametable streaming (frame-wait,
 * column fill, vertical/horizontal scroll, boss-gate doors, zone load/boundary),
 * extracted from mm2_frame_loop.c. #included once; do not compile directly. */

/* ── Port, NOT a lift: Mega Man 1 doors (docs/MM1_PORT_PLAN.md, M2) ──────────
 * A converted MM1 stage carries a port block ($B300 of its zone bank, see
 * mm1_convert.h) that stands in for the zone-keyed door and boss tables.
 * MM1 draws its doors itself: scripted steps, each one 32x32 block of
 * 16x16 frames plus a full attribute byte (MM1 home/door.asm).  MM2's door
 * loops keep their timing and door sound; on each of their four segment
 * frames the matching MM1 step is queued on the LD11B 32x32 block upload --
 * the same queue the weapon menu and Wood Man's dog draw through.
 * NULL (every MM2 zone) = the ROM's own door code, untouched. */
static const uint8_t *mm2_zone_port_block(const MM2FrameState *frame,
                                          const uint8_t *zone_bank_16k,
                                          size_t zone_bank_len)
{
    if (mm2_zone_mm1_stage(frame) == 0u || zone_bank_16k == NULL ||
        zone_bank_len < (size_t)(MM1_PB_OFFSET + MM1_PB_LEN) ||
        zone_bank_16k[MM1_PB_OFFSET + MM1_PB_MAGIC] != MM1_PB_MAGIC_VALUE) {
        return NULL;
    }
    return &zone_bank_16k[MM1_PB_OFFSET];
}

/* Queue step k of the MM1 door script at `script` on page `page`. */
static void mm1_door_step(MM2ResetNmiState *nmi, const uint8_t *pb,
                          uint8_t script, uint8_t k, uint8_t page)
{
    unsigned s = (unsigned)MM1_PB_DOOR_SCRIPTS + script;
    uint8_t  pos, fr, q, cell, a0, a1, i;
    const uint8_t *ids;

    if (s + 2u + (unsigned)k * 2u >= MM1_PB_LEN || k >= pb[s]) { return; }
    pos = pb[s + 1u + (unsigned)k * 2u];            /* x>>5 <<5 | y>>3 */
    fr  = pb[s + 2u + (unsigned)k * 2u];
    if ((unsigned)MM1_PB_DOOR_FRAMES + fr * 4u + 3u >= MM1_PB_DOOR_ATTRS ||
        (unsigned)MM1_PB_DOOR_ATTRS + fr >= MM1_PB_DOOR_SCRIPTS) { return; }
    q = nmi->z1b_screen_update_count;
    if (q >= 4u) { return; }

    cell = (uint8_t)((pos >> 5) * 8u + ((pos & 0x1Fu) >> 2));   /* col*8 + row */
    mm2_oam_pack_lc8b1(q, (uint8_t)(cell << 2), page,
                       nmi->nmi_ld11b_hdr_0300, nmi->nmi_ld11b_hdr_0304,
                       nmi->nmi_ld11b_addr_0308, nmi->nmi_ld11b_addr_030c,
                       &a0, &a1);
    /* 16x16 id m is tiles 4m (TL) 4m+1 (BL) 4m+2 (TR) 4m+3 (BR); the stream is
     * the 4x4 tile block row by row.  Frame ids are TL, BL, TR, BR. */
    ids = &pb[MM1_PB_DOOR_FRAMES + fr * 4u];
    for (i = 0u; i < 16u; ++i) {
        uint8_t row = (uint8_t)(i >> 2), col = (uint8_t)(i & 3u);
        uint8_t id  = ids[((row >> 1) & 1u) + ((col >> 1) & 1u) * 2u];
        nmi->nmi_ld11b_stream_0310[(uint8_t)(q * 16u + i)] =
            (uint8_t)((id << 2) + (row & 1u) + (col & 1u) * 2u);
    }
    nmi->nmi_ld11b_seed_0350[q] = pb[MM1_PB_DOOR_ATTRS + fr];
    nmi->z1b_screen_update_count = (uint8_t)(q + 1u);
}

/* Port (M6): redraw the 32x32 cell `idx` (col*8 + row) of page `page` as
 * block `b` of the converted bank -- MM1's _update_stage_screen after a Guts
 * block is removed -- on the same LD11B queue the doors use. */
static void mm1_block_redraw(MM2ResetNmiState *nmi, const uint8_t *bank,
                             uint8_t page, uint8_t idx, uint8_t b)
{
    uint8_t q = nmi->z1b_screen_update_count, a0, a1, i;
    if (bank == NULL || q >= 4u) { return; }
    mm2_oam_pack_lc8b1(q, (uint8_t)(idx << 2), page,
                       nmi->nmi_ld11b_hdr_0300, nmi->nmi_ld11b_hdr_0304,
                       nmi->nmi_ld11b_addr_0308, nmi->nmi_ld11b_addr_030c,
                       &a0, &a1);
    for (i = 0u; i < 16u; ++i) {                       /* as mm1_door_step */
        uint8_t row = (uint8_t)(i >> 2), col = (uint8_t)(i & 3u);
        uint8_t id  = (uint8_t)(bank[(unsigned)b * 4u + ((row >> 1) & 1u) + ((col >> 1) & 1u) * 2u] & 0x3Fu);
        nmi->nmi_ld11b_stream_0310[(uint8_t)(q * 16u + i)] =
            (uint8_t)((id << 2) + (row & 1u) + (col & 1u) * 2u);
    }
    nmi->nmi_ld11b_seed_0350[q] = bank[0x0400u + b];
    nmi->z1b_screen_update_count = (uint8_t)(q + 1u);
}

/* ── L8416 ($8416, bank 0E): streaming wait loop ─────────────────────────────
 * Loops: stream step (LCB0C using $FD/$FE/$2A) + frame sync (LC07F)
 * until obj_00f0[0x0D] ($FD) >= $60.
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_frame_wait_l8416(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zone_bank_16k, size_t zone_bank_len,
                           const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    for (;;) {
        mm2_stream_step_lcb0c(
            &frame->obj_00f0[0x0Du],          /* zfd = $FD */
            mm2_zone_data_bank(frame),                   /* zone data bank */
            frame->obj_00f0[0x0Eu],            /* zfe = $FE */
            zone_bank_16k, zone_bank_len,
            src_bank_16k,  src_bank_len,
            cbs ? cbs->chr_read_byte : NULL,
            cbs ? cbs->chr_read_user : NULL,
            &nmi->nmi_ld1df_addr_03b6,
            &nmi->nmi_ld1df_addr_03b7,
            nmi->nmi_ld1df_stream_03b8,
            &nmi->z47_stream_upload_count,
            NULL,                              /* out_src_bank_id: discard */
            &nmi->nmi_palette_stream[25],      /* $036F (SP2) */
            &nmi->nmi_palette_stream[26],      /* $0370 */
            &nmi->nmi_palette_stream[27],      /* $0371 */
            &nmi->nmi_palette_stream[29],      /* $0373 (SP3) */
            &nmi->nmi_palette_stream[30],      /* $0374 */
            &nmi->nmi_palette_stream[31]       /* $0375 */
        );
        mm2_lcb64_pal_sync(frame, nmi);
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);   /* jsr LC07F */
        if (frame->obj_00f0[0x0Du] >= 0x60u) { break; }
    }
}

/* ── L907D ($907D, bank 0E): full-screen nametable column emitter ────────────
 * Given starting column index in a_col_start:
 *   ptr_hi = (a_col_start >> 2) + 0x85,  ptr_lo = (a_col_start & 3) << 6
 *   z1a_tile_col = 0; loop 64 iterations (z08 & 0x3F != 0):
 *     emit 2 columns via LC96B;
 *     if $F7&$80: call LC07F (frame sync); continue;
 *     else: call LD11B (screen update).
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_column_fill_l907d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            const uint8_t *zone_bank_16k, size_t zone_bank_len,
                            uint8_t a_col_start)
{
    uint8_t z08;      /* lo byte of ROM ptr = tile_col counter */
    uint8_t z09;      /* hi byte of ROM ptr */
    uint8_t saved_z1a;
    (void)cbs;

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    /* Compute starting ROM ptr from a_col_start:
     * lsr a; ror L0008; lsr a; ror L0008; clc; adc #$85; sta $09 */
    z08 = (uint8_t)((a_col_start & 0x03u) << 6u);
    z09 = (uint8_t)((a_col_start >> 2u) + 0x85u);
    saved_z1a = frame->z1a_tile_col;
    frame->z1a_tile_col = 0u;

    do {
        const uint8_t *ptr0 = NULL;
        const uint8_t *ptr1 = NULL;
        uint8_t z08_saved, z09_saved;

        /* Emit column pair via LC96B (two calls, inc z08/z1a between) */
        {
            uint16_t addr0 = (uint16_t)((uint16_t)z09 << 8u) | z08;
            if (addr0 >= 0x8000u && zone_bank_16k != NULL) {
                uint16_t off = (uint16_t)(addr0 - 0x8000u);
                if (off < zone_bank_len) { ptr0 = &zone_bank_16k[off]; }
            }
        }
        mm2_emit_stream_lc96b(
            frame->z2a_zone, z08, frame->z1a_tile_col, &nmi->z1b_screen_update_count,
            ptr0, zone_bank_16k, zone_bank_len,
            nmi->nmi_ld11b_stream_0310,
            nmi->nmi_ld11b_stream_0310 + 1u,
            nmi->nmi_ld11b_stream_0310 + 4u,
            nmi->nmi_ld11b_stream_0310 + 5u,
            nmi->nmi_ld11b_hdr_0300,
            nmi->nmi_ld11b_hdr_0304,
            nmi->nmi_ld11b_addr_0308,
            nmi->nmi_ld11b_addr_030c,
            nmi->nmi_ld11b_seed_0350
        );
        z08 = (uint8_t)(z08 + 1u);
        z09 = (uint8_t)(z09 + ((z08 == 0u) ? 1u : 0u));
        frame->z1a_tile_col = (uint8_t)((frame->z1a_tile_col + 1u) & 0x3Fu);

        /* Save z08/z09 for recovery after frame sync */
        z08_saved = z08;
        z09_saved = z09;

        /* Emit second column */
        {
            uint16_t addr1 = (uint16_t)((uint16_t)z09 << 8u) | z08;
            if (addr1 >= 0x8000u && zone_bank_16k != NULL) {
                uint16_t off = (uint16_t)(addr1 - 0x8000u);
                if (off < zone_bank_len) { ptr1 = &zone_bank_16k[off]; }
            }
        }
        mm2_emit_stream_lc96b(
            frame->z2a_zone, z08, frame->z1a_tile_col, &nmi->z1b_screen_update_count,
            ptr1, zone_bank_16k, zone_bank_len,
            nmi->nmi_ld11b_stream_0310,
            nmi->nmi_ld11b_stream_0310 + 1u,
            nmi->nmi_ld11b_stream_0310 + 4u,
            nmi->nmi_ld11b_stream_0310 + 5u,
            nmi->nmi_ld11b_hdr_0300,
            nmi->nmi_ld11b_hdr_0304,
            nmi->nmi_ld11b_addr_0308,
            nmi->nmi_ld11b_addr_030c,
            nmi->nmi_ld11b_seed_0350
        );

        /* Push saved ptr to stack (ROM: pha; pha) then decide sync */
        /* ROM: lda $F7; and #$80; beq L90AF (no frame sync) */
        if (nmi->zppu_ctrl & 0x80u) {
            /* NMI armed: call LC07F, then restore ptr */
            mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
            /* Restore z08/z09 from saved values (ROM: pla; pla after jmp L90B4) */
        } else {
            /* Call LD11B with current screen-update count ($1B) */
            mm2_nmi_screen_update_ld11b(nmi, nmi_io);
        }

        /* L90B4: recover ptr, advance, check loop */
        z08 = (uint8_t)(z08_saved + 1u);
        z09 = (uint8_t)(z09_saved + ((z08 == 0u) ? 1u : 0u));
        frame->z1a_tile_col = (uint8_t)((frame->z1a_tile_col + 1u) & 0x3Fu);

    } while ((z08 & 0x3Fu) != 0u);    /* loop until z08 & $3F == 0 (64 iters) */

    frame->z1a_tile_col = saved_z1a;  /* restore z1a (ROM: pla; sta $1A) */
}

/* ── L9185 ($9185, bank 0E): boss entrance/exit scroll animation ──────────────
 * Selects motion tables by z37_boss_dir (0=entering, nonzero=exiting).
 * Loop: LCC77 + LCA16 + LCB0C + LC07F each frame, advance boss Y+X+z22+z39.
 * If za9==1: also call L91FA (copy boss pos to slot 2).
 * Stops when z39 becomes negative (bmi) or == 0x3C.
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_boss_scroll_anim_l9185(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs,
                                 const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                 const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    /* Motion tables: x=0 → entering, x=1 → exiting */
    static const uint8_t k_l9212_z39[2]  = {0x3Bu, 0x00u};
    static const uint8_t k_l9214_dz39[2] = {0xFFu, 0x01u};
    static const uint8_t k_l9216_dylo[2] = {0xBFu, 0x41u};
    static const uint8_t k_l9218_dyhi[2] = {0x03u, 0xFCu};
    static const uint8_t k_l921a_dz22[2] = {0xFCu, 0x04u};
    static const uint8_t k_l921c_z22[2]  = {0xEFu, 0x00u};
    static const uint8_t k_l921e_dfy9[2] = {0x00u, 0xFFu};

    uint8_t xi;
    int8_t z39s;   /* signed z39 for bmi/cmp #$3C check */

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    /* ROM L9185: `lda $37; lsr a; ...; tax` — the motion-table index is the
     * value LEFT IN A by the LSR, i.e. z37 >> 1, NOT bit0 (the carry).  The
     * `bne L9193` likewise skips the "entering" setup when z37>>1 != 0.
     *
     * The previous port used `z37 & 1`, which coincidentally matches for
     * z37 = 3 (downward fall/exit: both select index 1) — so those transitions
     * worked — but is wrong for z37 = 1 (upward ladder screen-transition):
     * ROM selects index 0 (dY = +$03BF → screen scrolls UP), while `& 1`
     * selected index 1 (dY = -$03BF → screen scrolls DOWN).  That inverted
     * Wood Man's climb-up transition, dropping the player at the top of the
     * screen (stuck in the wall) instead of continuing up the shaft. */
    xi = (uint8_t)(frame->z37_boss_dir >> 1u);  /* lda $37; lsr a; tax */

    /* z37>>1 == 0 (z37 = 0 or 1): "entering"/scroll-up setup — z2c=9 + LD3A8
     * (ROM `bne L9193` skips this when z37>>1 != 0). */
    if (xi == 0u) {
        frame->z2c_stage_clear = 0x09u;
        mm2_stage_anim_tick_ld3a8(frame);  /* also pops A and restores it at L9192 */
    }

    /* Initialize z39 and z22 from tables */
    frame->z39_floor_ctr  = k_l9212_z39[xi];
    frame->z22_scroll_phase = k_l921c_z22[xi];
    frame->obj_00f0[0x0Du] = 0u;   /* lda #$00; sta $FD */

    /* Animation loop */
    for (;;) {
        /* LCC77 + LCA16 + LCB0C + LC07F */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
        mm2_vram_update_lca16(frame, nmi, zone_bank_16k, zone_bank_len);
        mm2_stream_step_lcb0c(
            &frame->obj_00f0[0x0Du],
            mm2_zone_data_bank(frame),
            frame->obj_00f0[0x0Eu],
            zone_bank_16k, zone_bank_len,
            src_bank_16k, src_bank_len,
            cbs ? cbs->chr_read_byte : NULL,
            cbs ? cbs->chr_read_user : NULL,
            &nmi->nmi_ld1df_addr_03b6,
            &nmi->nmi_ld1df_addr_03b7,
            nmi->nmi_ld1df_stream_03b8,
            &nmi->z47_stream_upload_count,
            NULL,
            &nmi->nmi_palette_stream[25],
            &nmi->nmi_palette_stream[26],
            &nmi->nmi_palette_stream[27],
            &nmi->nmi_palette_stream[29],
            &nmi->nmi_palette_stream[30],
            &nmi->nmi_palette_stream[31]
        );
        mm2_lcb64_pal_sync(frame, nmi);
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

        /* Optionally mirror boss position to slot 2 (L91FA) */
        if (frame->za9_sub_weapon_slot == 1u) {
            mm2_copy_player_pos_to_slot2_l91fa(frame);
        }

        /* Advance motion: boss Y, z22, z39 */
        {
            /* ROM L91BB: 24-bit add $F9:$04A0:$04C0 += signed delta; the carry
             * chains through all three bytes (so $F9, Mega Man's Y-page byte,
             * stays put instead of drifting and suppressing his sprite). */
            uint16_t ylo_sum = (uint16_t)frame->obj_y_lo_04c0[0] + k_l9216_dylo[xi];
            uint16_t yhi_sum = (uint16_t)frame->obj_y_hi_04a0[0] + k_l9218_dyhi[xi]
                               + (uint8_t)(ylo_sum >> 8u);
            frame->obj_y_lo_04c0[0] = (uint8_t)ylo_sum;
            frame->obj_y_hi_04a0[0] = (uint8_t)yhi_sum;
            frame->zf9_player_blink = (uint8_t)(frame->zf9_player_blink
                                       + k_l921e_dfy9[xi] + (uint8_t)(yhi_sum >> 8u));
        }
        frame->z22_scroll_phase = (uint8_t)(frame->z22_scroll_phase
                                   + k_l921a_dz22[xi]);
        frame->z39_floor_ctr    = (uint8_t)(frame->z39_floor_ctr
                                   + k_l9214_dz39[xi]);

        /* Loop exit: bmi (bit7 set) or == 0x3C */
        z39s = (int8_t)frame->z39_floor_ctr;
        if (z39s < 0 || frame->z39_floor_ctr == 0x3Cu) { break; }
    }

    /* Post-loop: zero z21, z22, obj_y_lo, call LCC77 */
    frame->z21_scroll_sub   = 0u;
    frame->z22_scroll_phase = 0u;
    frame->obj_y_lo_04c0[0] = 0u;
    mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
}

/* ── L90C9 ($90C9, bank 0E): boss scroll direction dispatcher ────────────────
 * If z37_boss_dir bit0 is set: call L9185 (boss exiting/ceiling anim).
 * Else: call L90D2 → L9115 (pattern fanout), then transition into L9185 loop
 * to handle boss entering animation.
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_boss_dir_dispatch_l90c9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs,
                                  const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                  const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    if (frame == NULL || nmi == NULL) { return; }

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: L90C9 entrance dispatch (intro_kind=%02X "
                        "z37=%02X ovr=%02X)\n",
                frame->ga_intro_kind, frame->z37_boss_dir,
                frame->ga_boss_override);
    }

    if (frame->z37_boss_dir & 0x01u) {
        /* Exiting animation */
        mm2_boss_scroll_anim_l9185(frame, nmi, nmi_io, cbs,
                                    zone_bank_16k, zone_bank_len,
                                    src_bank_16k, src_bank_len);
        return;
    }

    /* L90D2: init vars, call L9115 (pattern fanout), scroll 64 columns with anim loop */
    {
        uint8_t y;

        mm2_pattern_fanout_l9115(frame, nmi);    /* jsr L9115 */

        /* A custom arena does NOT scroll into itself.
         *
         * This loop is the boss-room entrance scroll: 63 iterations, each
         * advancing $1F by four AND dragging the player's X along with it --
         * a full screen of forced scrolling, with the level's objects emitting
         * as it crosses their boundaries.  For the Mecha Dragon's stage that
         * is the chase, and it runs inside the ROOM LOAD, before any of the
         * boss-room loops exist, which is why pinning the camera and the
         * boundary cursors in those loops changed nothing a player could see.
         *
         * The arena is one screen and its intro brings the dragon in itself, so
         * there is nothing here to scroll to. */
        if (frame->ga_intro_kind != 0u) {
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                fprintf(stderr, "gauntlet: skipped the boss-room entrance "
                                "scroll (63 columns)\n");
            }
            frame->z1f_scroll_x_lo = 0u;
            return;
        }
        frame->z3e_dist_lo  = 0u;
        frame->z3f_dist_hi  = 0u;
        frame->obj_00f0[0x0Du] = 0u;

        /* L90DF: ROM `ldy #$3F ... dey; bne L90DF` runs the body 0x3F = 63 times
         * (Y counts down to 0 and exits BEFORE the body), then `sty $1F` = 0.
         * Running it 64x emitted one extra scroll present (z1f wrapping FC->00 as
         * its own frame), which delayed the z20 page carry + corridor lock by one
         * frame vs the ROM. */
        for (y = 0x3Fu; y != 0u; y--) {
            /* ROM: tya; pha; lda #$01; clc (no-op clear); lda $1F; adc #$04; sta $1F */
            frame->z1f_scroll_x_lo = (uint8_t)(frame->z1f_scroll_x_lo + 0x04u);
            /* clc; lda $0480; adc #$C0; sta $0480 */
            {
                uint8_t old_xlo = frame->obj_x_lo_0480[0];
                frame->obj_x_lo_0480[0] = (uint8_t)(old_xlo + 0xC0u);
                /* carry: 0xC0+x >= 0x100 when x >= 0x40 */
                if ((uint16_t)old_xlo + 0xC0u >= 0x100u) {
                    frame->obj_x_hi_0460[0]++;
                }
            }

            /* If za9 == 1: mirror position */
            if (frame->za9_sub_weapon_slot == 1u) {
                mm2_copy_player_pos_to_slot2_l91fa(frame);
            }

            /* One frame: sprite draw + stream step + frame sync */
            mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
            mm2_stream_step_lcb0c(
                &frame->obj_00f0[0x0Du],
                mm2_zone_data_bank(frame),
                frame->obj_00f0[0x0Eu],
                zone_bank_16k, zone_bank_len,
                src_bank_16k, src_bank_len,
                cbs ? cbs->chr_read_byte : NULL,
                cbs ? cbs->chr_read_user : NULL,
                &nmi->nmi_ld1df_addr_03b6,
                &nmi->nmi_ld1df_addr_03b7,
                nmi->nmi_ld1df_stream_03b8,
                &nmi->z47_stream_upload_count,
                NULL,
                &nmi->nmi_palette_stream[25],
                &nmi->nmi_palette_stream[26],
                &nmi->nmi_palette_stream[27],
                &nmi->nmi_palette_stream[29],
                &nmi->nmi_palette_stream[30],
                &nmi->nmi_palette_stream[31]
            );
            mm2_lcb64_pal_sync(frame, nmi);
            mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
        }

        frame->z1f_scroll_x_lo = 0u;
    }
}

/* ===========================================================================
 * L8EDD / L8F39 / L8278: zone-scroll left/right and transition dispatcher
 * Source: asm/bank14_labeled.s (bank 0E)
 * ROM tables at L9045, L9053, L9061, L906F (bank 0E).
 * ===========================================================================*/

/* Zone-OAM column offset per zone (L9045, bank 0E, 14 entries).
 * Entry 0 = $60 (RTS opcode used as data), entries 1–7 = $40, 8–9 = $00,
 * 10–11 = $80, 12 = $00, 13 = $80. */
/* 14 B, from the player's assets (MM2_ETBL_L9045_ZONE_OAM); bound in fl_bind_tables. */
static const uint8_t *k_l9045_zone_oam;

/* Zone OAM mask per zone (L9053, bank 0E, 14 entries). */
/* 14 B, from the player's assets (MM2_ETBL_L9053_ZONE_MASK); bound in fl_bind_tables. */
static const uint8_t *k_l9053_zone_mask;

/* Lower scroll-x threshold per zone (L9061, bank 0E, 14 entries).
 * L8F55 / L8FE6 gate: skip audio/OAM if z20 < thresh. */
/* 14 B, from the player's assets (MM2_ETBL_L9061_ZONE_THRESH_LO); bound in fl_bind_tables. */
static const uint8_t *k_l9061_zone_thresh_lo;

/* Upper scroll-x threshold per zone (L906F, bank 0E, 14 entries).
 * L8FE6 match: if z20 == thresh, push $0B audio (zone-exit cue). */
/* 14 B, from the player's assets (MM2_ETBL_L906F_ZONE_THRESH_HI); bound in fl_bind_tables. */
static const uint8_t *k_l906f_zone_thresh_hi;

/* ── L8EDD ($8EDD, bank 0E): zone scroll left (boss enters from right) ────────
 * Sequence:
 *   L9220 (object init) → decrement z38, read $B400 table, update z14/z15
 *   → column_fill (z15 = old_z14 - 1)
 *   → dec obj_x_page_0440[0], set $FE = z38, boss_dir_dispatch_l90c9
 *   → dec z20, subtract $40 from z16:z17 and z18:z19
 *   → frame_sync, column_fill (z15 - 1 = old_z14 - 2)
 *   → clear zf9/z42, call LD658 (tile-boundary update).
 * --------------------------------------------------------------------------*/
void mm2_zone_scroll_left_l8edd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs,
                                 const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                 const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    uint8_t old_z14, new_y_val, z15;

    if (frame == NULL || nmi == NULL) { return; }

    /* jsr L9220: clear all object slots */
    mm2_object_init_l9220(frame);

    /* ldx $14; dex; stx $15 */
    old_z14 = frame->z14_arena_left_bound;
    z15 = (uint8_t)(old_z14 - 1u);
    frame->z15_arena_right_bound = z15;

    /* dec $38; ldy $38; jsr LC7A4 (B400 table lookup by zone + z38) */
    frame->z38_stage_variant--;
    new_y_val = mm2_table_read_b400_lc7a4(frame->z2a_zone,
                                           frame->z38_stage_variant,
                                           zone_bank_16k, zone_bank_len);

    /* tya; and #$1F; sta $14  →  new_z14 = y_val & 0x1F
     * txa; sec; sbc $14; sta $14  →  z14 = (old_z14-1) - new_z14 */
    frame->z14_arena_left_bound = (uint8_t)(z15 - (new_y_val & 0x1Fu));

    /* lda $15; jsr L907D  (first column fill: col = old_z14 - 1) */
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_bank_16k, zone_bank_len, z15);

    /* dec $0440 */
    frame->obj_x_page_0440[0]--;

    /* lda $38; sta $FE (obj_00f0[0x0E] = z38 for L90C9 dispatch) */
    frame->obj_00f0[0x0Eu] = frame->z38_stage_variant;

    /* jsr L90C9: boss direction dispatch (scroll animation) */
    mm2_boss_dir_dispatch_l90c9(frame, nmi, nmi_io, cbs,
                                 zone_bank_16k, zone_bank_len,
                                 src_bank_16k, src_bank_len);

    /* dec $20: advance scroll page left */
    frame->z20_scroll_x_hi--;

    /* sec; lda $16; sbc #$40; sta $16; lda $17; sbc #$00; sta $17 */
    {
        uint8_t borrow = (frame->z16_tile_ptr_lo < 0x40u) ? 1u : 0u;
        frame->z16_tile_ptr_lo = (uint8_t)(frame->z16_tile_ptr_lo - 0x40u);
        frame->z17_tile_ptr_hi = (uint8_t)(frame->z17_tile_ptr_hi - borrow);
    }

    /* sec; lda $18; sbc #$40; sta $18; lda $19; sbc #$00; sta $19 */
    {
        uint8_t borrow = (frame->z18_tile_ptr2_lo < 0x40u) ? 1u : 0u;
        frame->z18_tile_ptr2_lo = (uint8_t)(frame->z18_tile_ptr2_lo - 0x40u);
        frame->z19_tile_ptr2_hi = (uint8_t)(frame->z19_tile_ptr2_hi - borrow);
    }

    /* jsr LC07F: NMI frame sync */
    mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

    /* sec; lda $15; sbc #$01; jsr L907D  (second column fill: col = old_z14 - 2) */
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_bank_16k, zone_bank_len,
                          (uint8_t)(z15 - 1u));

    /* lda #$00; sta $F9 (clear player-blink flag) */
    frame->zf9_player_blink = 0u;

    /* lda #$00; sta $42 (facing left) */
    frame->z42_facing_latch = 0u;

    /* jsr LD658: tile-boundary streaming update */
    mm2_scroll_update_ld658(frame, nmi, cbs, zone_bank_16k, zone_bank_len);
}

/* ── L8F39 ($8F39, bank 0E): zone scroll right (boss enters from left) ───────
 * Sequence:
 *   L9220 → column_fill (z15+1) → inc obj_x_page_0440[0]
 *   → L8F55 loop (if z37 bit0 clear and z20 >= L9061[zone]): 25 frames of
 *     audio/OAM every 8th frame then frame_sync, push $FE track at end
 *   → L8F91: set $FE = z38+1, boss_dir_dispatch_l90c9, inc z20, frame_sync
 *   → column_fill (z15+2)
 *   → inc z38, read $B400 table, update z14/z15, adjust z16-z19 (+$40)
 *   → clear zf9, optional L8FE6 loop (25 frames audio/OAM)
 *   → L903D: set z42 = 0x40 (facing right), call LD658
 * --------------------------------------------------------------------------*/
void mm2_zone_scroll_right_l8f39(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs,
                                  const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                  const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    uint8_t old_z15, col_start, new_y_val;
    uint8_t zone;

    if (frame == NULL || nmi == NULL) { return; }

    zone = (frame->z2a_zone < 14u) ? frame->z2a_zone : 0u;

    /* jsr L9220: clear all object slots */
    mm2_object_init_l9220(frame);

    /* ldx $15; inx; txa; pha; jsr L907D (col = z15+1, save z15+1 on stack) */
    old_z15  = frame->z15_arena_right_bound;
    col_start = (uint8_t)(old_z15 + 1u); /* virtual stack: saved = z15+1 */
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_bank_16k, zone_bank_len, col_start);

    /* inc $0440 */
    frame->obj_x_page_0440[0]++;

    /* lda $37; and #$01; bne L8F91 */
    if (!(frame->z37_boss_dir & 0x01u)) {
        /* L8F55 setup: $FD = 0x18, $FE = 0 */
        frame->obj_00f0[0x0Du] = 0x18u;
        frame->obj_00f0[0x0Eu] = 0u;

        /* Port: an MM1 stage opens its own doors, on exactly its two door
         * pages (MM1 stage_loop.asm _run_screen_right). */
        const uint8_t *pb = mm2_zone_port_block(frame, zone_bank_16k, zone_bank_len);
        uint8_t door_script = 0xFFu;
        if (pb != NULL) {
            if (frame->z20_scroll_x_hi == pb[MM1_PB_DOOR1_PAGE]) {
                door_script = pb[MM1_PB_DOOR1_SCRIPT];
                /* MM1 loads its past-door-1 BG palette here (_run_screen_right;
                 * Ice and Elec differ from the stage's own). */
                if (pb[MM1_PB_DOOR1_PAL_ON] != 0u) {
                    uint8_t k;
                    for (k = 0u; k < 16u; ++k) {
                        nmi->pal_out_0356[k]       = pb[MM1_PB_DOOR1_PAL + k];
                        nmi->nmi_palette_stream[k] = pb[MM1_PB_DOOR1_PAL + k];
                        nmi->pal_table_0376[k]     = pb[MM1_PB_DOOR1_PAL + k];
                    }
                }
            } else if (pb[MM1_PB_DOOR2_PAGE] != 0xFFu &&
                       frame->z20_scroll_x_hi == pb[MM1_PB_DOOR2_PAGE]) {
                door_script = pb[MM1_PB_DOOR2_SCRIPT];
            }
        }

        /* L8F55 loop: if z20 >= thresh, run 25-frame OAM/audio sequence */
        if ((pb != NULL) ? (door_script != 0xFFu)
                         : (frame->z20_scroll_x_hi >= k_l9061_zone_thresh_lo[zone])) {
            do {
                if (pb != NULL && !(frame->obj_00f0[0x0Du] & 0x07u)) {
                    mm2_track_queue_push_lc051(frame, 0x34u);
                    mm1_door_step(nmi, pb, door_script,
                                  (uint8_t)((0x18u - frame->obj_00f0[0x0Du]) >> 3),
                                  frame->z20_scroll_x_hi);
                } else
                /* Every 8th iteration: push track $34 + OAM pack */
                if (!(frame->obj_00f0[0x0Du] & 0x07u)) {
                    uint8_t z09 = frame->z20_scroll_x_hi;
                    uint8_t z08 = 0xF0u;
                    uint8_t z0a = (uint8_t)(((uint8_t)(frame->obj_00f0[0x0Du] << 1u))
                                            + k_l9045_zone_oam[zone]);
                    uint8_t out_0b = 0u;
                    mm2_track_queue_push_lc051(frame, 0x34u);
                    /* LC8EF/LC91B build one LD1F9 Mode-C door-segment tile+attr
                     * upload; $51 is 0 here (NMI resets it each frame) so the
                     * scalar Mode-C fields are index 0. */
                    mm2_oam_pack_lc8ef(0u, z08, z09, z0a,
                                       &nmi->nmi_ld1f9_addr_03bc,
                                       &nmi->nmi_ld1df_addr_03b6, &out_0b);
                    mm2_oam_mask_lc91b(out_0b, z08, z09, z0a, 0u,
                                       &nmi->nmi_ld1f9_attr_03c2,
                                       &nmi->nmi_ld1f9_attr_03c8,
                                       &nmi->nmi_ld1f9_attr_bits_03ce,
                                       &nmi->nmi_ld1f9_attr_mask_03d4);
                    /* lda #$80; sta $54; inc $51 */
                    nmi->z54_sprite_attr_flag    = 0x80u;
                    nmi->z51_sprite_upload_count = 1u;
                }
                /* L8F85: frame sync, decrement $FD, bpl L8F55 */
                mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
                frame->obj_00f0[0x0Du] = (uint8_t)(frame->obj_00f0[0x0Du] - 1u);
            } while (!(frame->obj_00f0[0x0Du] & 0x80u)); /* bpl: loop while >= 0 */
            /* After bpl fails (0xFF): lda #$FE; jsr LC051 */
            mm2_track_queue_push_lc051(frame, 0xFEu);
        }
        /* else: bcc L8F91 — skip loop, fall through to L8F91 */
    }

    /* L8F91: lda $38; sta $FE; inc $FE  ($FE = z38 + 1) */
    frame->obj_00f0[0x0Eu] = (uint8_t)(frame->z38_stage_variant + 1u);

    /* jsr L90C9: boss direction dispatch */
    mm2_boss_dir_dispatch_l90c9(frame, nmi, nmi_io, cbs,
                                 zone_bank_16k, zone_bank_len,
                                 src_bank_16k, src_bank_len);

    /* inc $20: advance scroll page right */
    frame->z20_scroll_x_hi++;

    /* jsr LC07F */
    mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

    /* clc; lda $15; adc #$02; jsr L907D (col = old_z15 + 2) */
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_bank_16k, zone_bank_len,
                          (uint8_t)(old_z15 + 2u));

    /* inc $38; ldy $38; jsr LC7A4 */
    frame->z38_stage_variant++;
    new_y_val = mm2_table_read_b400_lc7a4(frame->z2a_zone,
                                           frame->z38_stage_variant,
                                           zone_bank_16k, zone_bank_len);

    /* tya; and #$1F; sta $14 */
    frame->z14_arena_left_bound = new_y_val & 0x1Fu;

    /* pla; tax; clc; adc $14; sta $15; stx $14
     * (pop = col_start = old_z15+1; X = col_start; A = col_start + new_z14) */
    frame->z15_arena_right_bound = (uint8_t)(col_start
                                             + frame->z14_arena_left_bound);
    frame->z14_arena_left_bound  = col_start; /* stx $14 */

    /* clc; lda $18; adc #$40; sta $18; lda $19; adc #$00; sta $19 */
    {
        uint8_t old18 = frame->z18_tile_ptr2_lo;
        frame->z18_tile_ptr2_lo = (uint8_t)(old18 + 0x40u);
        frame->z19_tile_ptr2_hi = (uint8_t)(frame->z19_tile_ptr2_hi
                                            + ((frame->z18_tile_ptr2_lo < old18) ? 1u : 0u));
    }

    /* clc; lda $16; adc #$40; sta $16; lda $17; adc #$00; sta $17 */
    {
        uint8_t old16 = frame->z16_tile_ptr_lo;
        frame->z16_tile_ptr_lo = (uint8_t)(old16 + 0x40u);
        frame->z17_tile_ptr_hi = (uint8_t)(frame->z17_tile_ptr_hi
                                           + ((frame->z16_tile_ptr_lo < old16) ? 1u : 0u));
    }

    /* lda #$00; sta $F9 */
    frame->zf9_player_blink = 0u;

    /* lda $37; and #$01; bne L903D */
    if (!(frame->z37_boss_dir & 0x01u)) {
        /* L8FE6 setup: $FD = 0, $FE = 0 */
        frame->obj_00f0[0x0Du] = 0u;
        frame->obj_00f0[0x0Eu] = 0u;

        /* Port: an MM1 stage closes a door only behind you in the boss room
         * (MM1 has none at the corridor entry). */
        const uint8_t *pb = mm2_zone_port_block(frame, zone_bank_16k, zone_bank_len);

        /* L8FE6 loop: up to 25 frames of audio/OAM */
        while (1) {
            /* ldx $2A; lda $20; cmp L9061,x; bcc L903D */
            if ((pb != NULL) ? (frame->z20_scroll_x_hi != pb[MM1_PB_BOSS_PAGE])
                             : (frame->z20_scroll_x_hi < k_l9061_zone_thresh_lo[zone])) {
                break; /* jump to L903D */
            }
            /* cmp L906F,x; bne L9003 */
            if (frame->z20_scroll_x_hi == ((pb != NULL) ? pb[MM1_PB_BOSS_PAGE]
                                                        : k_l906f_zone_thresh_hi[zone])) {
                /* lda #$0B; jsr LC051 */
                mm2_track_queue_push_lc051(frame, 0x0Bu);
                /* lda $2A; cmp #$0B; beq L9003; cmp #$08; bcs L903D */
                if (frame->z2a_zone != 0x0Bu && frame->z2a_zone >= 0x08u) {
                    break; /* goto L903D */
                }
            }
            /* L9003: lda $FD; and #$07; bne L902D */
            if (pb != NULL && !(frame->obj_00f0[0x0Du] & 0x07u)) {
                mm2_track_queue_push_lc051(frame, 0x34u);
                mm1_door_step(nmi, pb, pb[MM1_PB_CLOSE_SCRIPT],
                              (uint8_t)(frame->obj_00f0[0x0Du] >> 3),
                              frame->z20_scroll_x_hi);
            } else
            if (!(frame->obj_00f0[0x0Du] & 0x07u)) {
                uint8_t z09 = frame->z20_scroll_x_hi;
                uint8_t z08 = 0x00u;
                uint8_t z0a = (uint8_t)(((uint8_t)(frame->obj_00f0[0x0Du] << 1u))
                                        + k_l9045_zone_oam[zone]);
                uint8_t out_0b = 0u;
                mm2_track_queue_push_lc051(frame, 0x34u);
                /* LD1F9 Mode-C door-segment upload (scalar fields, index 0). */
                mm2_oam_pack_lc8ef(0u, z08, z09, z0a,
                                   &nmi->nmi_ld1f9_addr_03bc,
                                   &nmi->nmi_ld1df_addr_03b6, &out_0b);
                /* ldx $2A; lda L9053,x; jsr LC91B */
                mm2_oam_mask_lc91b(k_l9053_zone_mask[zone], z08, z09, z0a, 0u,
                                   &nmi->nmi_ld1f9_attr_03c2,
                                   &nmi->nmi_ld1f9_attr_03c8,
                                   &nmi->nmi_ld1f9_attr_bits_03ce,
                                   &nmi->nmi_ld1f9_attr_mask_03d4);
                /* inc $54; inc $51 */
                nmi->z54_sprite_attr_flag++;
                nmi->z51_sprite_upload_count = 1u;
            }
            /* L902D: jsr LC07F; inc $FD; cmp #$19; bne L8FE6 */
            mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
            frame->obj_00f0[0x0Du]++;
            if (frame->obj_00f0[0x0Du] == 0x19u) { break; }
        }
        /* lda #$FE; jsr LC051 (only if loop ran to completion without L903D break) */
        if (frame->obj_00f0[0x0Du] == 0x19u) {
            mm2_track_queue_push_lc051(frame, 0xFEu);
        }
    }

    /* L903D: lda #$40; sta $42 (facing right) */
    frame->z42_facing_latch = 0x40u;

    /* jsr LD658 */
    mm2_scroll_update_ld658(frame, nmi, cbs, zone_bank_16k, zone_bank_len);
}

/* ── LC808 ($C808, fixed bank): zone-transition boss-spawn + load loop ───────
 * Called from L8278 (right boundary) and L849A (direct) in bank 0E.
 * Sequence:
 *   lda $2A; sta $B3          ← save zone as boss-spawn index
 *   [bankswitch 0B] jsr $8000 ← calls LA451 (mm2_boss_spawn_la451): sets up
 *                               per-zone object slots, zb2=0, zb1=1
 *   [bankswitch 0E]
 *   do {                      ← loop body (identical to LC819)
 *       $23=$27=0             ← clear joy inputs each frame
 *       jsr L84EE / LDCD0 / LD658 / LC5A9 / L925B / LCC77
 *       frame-pacing ($FB/$FC → optional LC0D7)
 *       jsr LC07F
 *   } while $B1 < 2;
 *   rts
 * The loop exits when zb1_stage reaches 2+ (set by LC5A9/LC3A8 dispatch).
 * --------------------------------------------------------------------------*/
void mm2_zone_load_loop_lc808(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* lda $2A; sta $B3: save zone index for mm2_boss_spawn_la451 */
    frame->zb3_stage_type = frame->z2a_zone;

    if (getenv("MM2_BOSSROOM_PROBE")) {
        fprintf(stderr, "WILYROOM b3=%02X z2a=%02X z20=%02X z1f=%02X z38=%02X "
                        "z14=%02X z15=%02X p0440=%02X px=%02X py=%02X b0=%02X\n",
                frame->zb3_stage_type, frame->z2a_zone, frame->z20_scroll_x_hi,
                frame->z1f_scroll_x_lo, frame->z38_stage_variant,
                frame->z14_arena_left_bound, frame->z15_arena_right_bound,
                frame->obj_x_page_0440[0], frame->obj_x_hi_0460[0],
                frame->obj_y_hi_04a0[0], frame->zb0_room_index);
        fprintf(stderr, "         cursors z48=%02X z49=%02X z4c=%02X z4d=%02X\n",
                frame->z48_tile_right, frame->z49_tile_left,
                frame->z4c_tile_down, frame->z4d_tile_up);
        fprintf(stderr, "         zppu_mask=%02X zppu_ctrl=%02X (render %s)\n",
                nmi->zppu_mask, nmi->zppu_ctrl,
                ((nmi->zppu_mask & 0x18u) != 0u) ? "ON" : "OFF -- BLACK SCREEN");
        {
            int k, nz = 0;
            for (k = 0; k < 32; k++) { if (nmi->pal_out_0356[k] != 0x0Fu &&
                                           nmi->pal_out_0356[k] != 0x00u) nz++; }
            fprintf(stderr, "         palette nonblack=%d/32  bg=%02X %02X %02X %02X\n",
                    nz, nmi->pal_out_0356[0], nmi->pal_out_0356[1],
                    nmi->pal_out_0356[2], nmi->pal_out_0356[3]);
            fprintf(stderr, "         obj_state[1]=%02X (intro setup %s) "
                            "03b6=%02X 03b7=%02X 05a7=%02X z47=%02X\n",
                    frame->obj_state_04e0[1],
                    (frame->obj_state_04e0[1] == 0u) ? "WILL RUN" : "SKIPPED",
                    nmi->nmi_ld1df_addr_03b6, nmi->nmi_ld1df_addr_03b7,
                    nmi->z05a7_obj_hi, nmi->z47_stream_upload_count);
            fprintf(stderr, "         FD=%02X FE=%02X (CHR stream cursor)\n",
                    frame->obj_00f0[0x0Du], frame->obj_00f0[0x0Eu]);
        if (cbs != NULL && cbs->ga_chr_dump != NULL) {
            cbs->ga_chr_dump(frame, nmi, cbs->user);
        }
        }
    }

    /* [bankswitch to 0B] jsr $8000 (→ jmp LA451) [bankswitch back to 0E] */
    mm2_boss_spawn_la451(frame, nmi);
    mm1_boss_start(frame);            /* port: an MM1 boss in its place (M4) */

    /* MM2_GA_TRACE_FRAMES=<n>: how long the post-takeover trace runs (default
     * 240).  A fall through the floor and down through the stage outlasts 240
     * frames, and the interesting part is the end of it. */

    /* MM2_GA_FORCE_EXIT=<n>: after n iterations in a gauntlet boss room, drive
     * the post-death takeover directly.  Diagnostic only -- it exists because
     * reaching that state otherwise means beating a boss by hand, and four
     * playtest rounds went into finding what the takeover has to reset. */
    {
        const char *fe = getenv("MM2_GA_FORCE_EXIT");
        unsigned long force_at = (fe != NULL && fe[0] != '\0')
                                   ? strtoul(fe, NULL, 0) : 0ul;
        unsigned long iter = 0ul;

    /* LC819-equivalent loop: runs until zb1_stage >= 2 */
    do {
        if (force_at != 0ul && iter == 0ul) {
            fprintf(stderr, "GA_FORCE armed: at=%lu override=%02X placed=%02X\n",
                    force_at, frame->ga_boss_override, frame->ga_exit_placed);
        }
        /* MM2_GA_KILL_CANNONS=<n>: at iteration n, destroy Boobeam's five $6D
         * cannons the way Crash Bombs do -- deactivate each and drain 6 from
         * the bar -- and let the GAME run its own defeat from there.  This is
         * the only harness here that reaches a real Wily-boss death: FORCE_EXIT
         * calls the takeover directly and KILL_BOSS's bar-zeroing triggers
         * nothing, so every "works" measurement was taken on a path real play
         * never follows. */
        {
            const char *kc = getenv("MM2_GA_KILL_CANNONS");
            unsigned long kill_at = (kc != NULL && kc[0] != '\0')
                                      ? strtoul(kc, NULL, 0) : 0ul;
            static int killed_once;        /* the loop is re-entered; fire once */
            static unsigned long kill_seen;  /* ...so the count must persist too */
            if (kill_at != 0ul && frame->ga_boss_override != 0u &&
                !killed_once && ++kill_seen >= kill_at) {
                uint8_t c;
                killed_once = 1;
                for (c = 0u; c < 16u; c++) {
                    if (frame->obj_2_type_0410[c] == 0x6Du) {
                        frame->obj_hp_0430[c] >>= 1u;
                    }
                }
                /* All five gone drains 30 from a bar of $1C, so the bar is
                 * empty by definition -- and an empty bar IS Boobeam's defeat
                 * trigger (state 2 reuses Picopico's L9357 idle-until-empty). */
                frame->obj_spawn_06c0[1] = 0u;
                fprintf(stderr, "GA_KILL_CANNONS: all cannons down, bar 0\n");
            }
        }

        if (force_at != 0ul && frame->ga_boss_override != 0u &&
            frame->ga_exit_placed == 0u && ++iter >= force_at) {
            if (0) {   /* KILL_BOSS moved out of this gate; see below */
            } else {
                frame->ga_fade_seen    = 1u;
                frame->zb2_step_timer  = 0u;
                /* Emulate LC1F0's `inc $BD` before taking the room over.
                 *
                 * A real boss death enters the stage-exit transition, which
                 * increments the contact suppressor; this shortcut does not,
                 * and that single missing instruction is why the harness
                 * reported working drops for days while play had none.  Setting
                 * it here keeps the shortcut honest about the state the
                 * takeover actually has to clear. */
                frame->zbd_transition++;
                /* The room, immediately before and after the takeover.  The
                 * takeover redraws two pages; if that redraw streams different
                 * level data, the floor the player is standing on stops
                 * existing -- which is the reported fall. */
                mm2_ga_room_map(frame);
                mm2_gauntlet_take_exit(frame, nmi, nmi_io, cbs);
                mm2_ga_room_map(frame);
                if (frame->zbd_transition != 0u) {
                    fprintf(stderr, "GA_SELFCHECK FAIL: $BD=%02X after the "
                                    "takeover -- LE55A will refuse every "
                                    "contact, so no drop can be collected and "
                                    "no boss can hurt the player\n",
                            frame->zbd_transition);
                }
            }
        }
        frame->dbg_loop_tag = 1u;   /* LC808 */

        /* Start opens the weapon menu here too -- see the note in LC819.  This
         * loop runs the arena's intro and, for some rooms, part of the fight. */
        if (frame->ga_boss_override != 0u &&
            (nmi->zjoy1_pressed_bits & 0x08u) != 0u) {
            if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                /* LC573 refuses while any PRIMARY slot 2..15 is busy, so log
                 * the request as well as the outcome -- "no handler" and
                 * "handler refused" look identical from outside. */
                uint8_t bsy = 0u, si;
                for (si = 2u; si < 16u; si++) {
                    if (frame->obj_flags_0420[si] & 0x80u) { bsy = si; break; }
                }
                fprintf(stderr, "gauntlet: START in LC808 -> menu%s\n",
                        (bsy != 0u) ? " REFUSED (primary slot busy)" : "");
            }
            mm2_boss_trigger_lc573(frame, nmi, nmi_io, cbs,
                                   frame->collision_bank_16k,
                                   frame->collision_bank_len);
        }
        /* lda #$00; sta $23; sta $27: clear joy1 current + new-press edges.
         *
         * SKIPPED once the gauntlet has taken a boss-room exit over, and this
         * is the input bug.  LC808 clears the joypad and then calls L84EE
         * immediately, so the player's state machine mirrors the CLEARED value;
         * the port's collapsed NMI (LC07F) only refills it at the END of the
         * iteration.  The ROM survives this because its NMI fires
         * asynchronously mid-frame, and a normal fight survives it because that
         * frame gets a second, uncleared L84EE call -- measured: at the mirror
         * point a live arena fight (LC819) reads $80 while this loop reads $00
         * every single frame.
         *
         * Once the boss is dead the gauntlet keeps the player in this loop
         * indefinitely, which the ROM never does, so the clear has to give way.
         * Gated on ga_exit_placed: during the fight itself the ROM's own
         * ordering is preserved exactly.          *
         * GATED ON ga_boss_override, NOT ga_exit_placed.  The original gate
         * assumed the only way to be parked in this loop was AFTER a boss
         * died, and that held while the roster was the eight Robot Masters:
         * they share one arena and chain through mechanism A.  A Wily room
         * chained as the SECOND fight lands a LIVE fight in here with
         * ga_exit_placed still 0, so the clear ran every frame of it and the
         * player never got control -- measured on the Alien and reproduced on
         * Picopico-kun, 28533 frames of NMIjoy=00 against a tape holding Left
         * and Right the whole time.  ga_boss_override is 0 in normal play, so
         * every ROM path keeps its exact ordering either way.
                  *
         * STILL CLEARED WHILE THE BAR FILLS.  Skipping it for the whole arena
         * was too wide: $B1 < 2 is the boss intro, and that clear IS what
         * holds the player still while the energy bar fills.  Without it the
         * fight can be opened from a position the intro was never meant to
         * allow -- walking behind Air Man before he is live, for one.  So the
         * skip applies only once the fight is actually running ($B1 >= 2) or
         * the gauntlet has parked the player here after a kill.
         *
         * $B1 >= $F0 IS THE DEATH SEQUENCE, and the player is frozen through
         * it, as in the ROM -- nobody walks Mega Man around during a boss's
         * explosion.  Letting him move there is not cosmetic: the Alien's room
         * releases the camera at $B1 == $FE, and walking then scrolls it onto
         * pages the arena never loaded, so the boundary emitter fills both
         * nametables with another room's tiles.  Measured: 112, then 632, then
         * 960 of 960 cells rewritten, with BG CHR untouched the whole time --
         * it was never a CHR problem.  Held still, nothing changes at all.
         */
        if (frame->ga_boss_override == 0u ||
            ((nmi->zb1_stage < 0x02u || nmi->zb1_stage >= 0xF0u) &&
             frame->ga_exit_placed == 0u)) {
            nmi->zjoy1_pressed      = 0u;
            nmi->zjoy1_pressed_bits = 0u;
            /* Port: an MM1 boss's intro forces the pad as MM1 does
             * (zjoy1_force_pressed_bits; mm1_objects.inc m1_wily_load):
             * 0 in every MM2 room. */
            nmi->zjoy1_pressed = frame->mm1obj.force_pad;
        }
        if (frame->ga_exit_placed != 0u) {
            /* Apply pending pickups -- this loop does not either.  Same gap and
             * same reason as LC819: L82D5 is called from the STAGE loop, and
             * the gauntlet can park the player in EITHER boss loop after a
             * kill, so both need it.  Without this the latch just accumulates
             * and neither the drops nor the $7D door respond. */
            mm2_pickup_apply_l82d5(frame, nmi, cbs);
            /* Port-side door contact.  Type $7D has no stepper here (see
             * ga_door_x), so the gauntlet tests the overlap itself and chains
             * directly.  16px horizontal, 24px vertical -- roughly the ROM's
             * own pickup box, and generous enough that a walk-past connects. */
            if (frame->ga_door_x != 0u) {
                uint8_t pxp = frame->obj_x_hi_0460[0];
                uint8_t pyp = frame->obj_y_hi_04a0[0];
                uint8_t dx  = (uint8_t)((pxp > frame->ga_door_x)
                                ? (pxp - frame->ga_door_x)
                                : (frame->ga_door_x - pxp));
                uint8_t dy  = (uint8_t)((pyp > frame->ga_door_y)
                                ? (pyp - frame->ga_door_y)
                                : (frame->ga_door_y - pyp));
                if (dx < 16u && dy < 24u) {
                    frame->ga_door_x = 0u;    /* one-shot */
                    if (cbs != NULL && cbs->ga_chain_next_arena != NULL) {
                        cbs->ga_chain_next_arena(frame, nmi, cbs->user);
                    }
                }
            }
        }

        /* Give a teleported-into arena its own level objects, once, before
         * anything else runs.  Here because this is where the zone bank the
         * emitter reads from is in scope. */
        if (frame->ga_emit_room_objects != 0u) {
            mm2_gauntlet_emit_room_objects(frame, nmi, zone_bank_16k,
                                           zone_bank_len, cbs);
        }

        /* jsr L84EE */
        mm2_stage_init_l84ee(frame, nmi, cbs);

        /* REVERTED: a per-frame purge of foreign-page objects.
         *
         * It did clear the approach's strays, but it also deleted whatever the
         * BOSS owns whenever that strayed off the arena page -- the dragon's
         * body segments do, as it flies near the page edges -- so the dragon
         * came out drawn wrong.  Scoping an arena by object page is the wrong
         * instrument: the page is not what distinguishes "belongs to this
         * fight" from "followed us in".
         *
         * The strays re-emit from LD658's boundary sweep, so the cursors that
         * sweep is driven by (z48/z49/z4c/z4d) are where this should be
         * addressed -- the ROM's values for each of these rooms are measured
         * and recorded in k_mm2_gauntlet_rooms' comments. */

        /* This arena's custom intro, if it has one (the Mecha Dragon's). */
        /* NOT gated on $2C.  It used to require the interactive state, so it
         * did nothing during the ~94 non-interactive frames of the warp-in --
         * and that is exactly the window the stage's forced scroll runs in.
         * The pins have to hold from the moment the arena exists, not from the
         * moment the player can move. */
        if (frame->ga_intro_kind != 0u) {
            mm2_gauntlet_custom_intro(frame, nmi);
            mm2_ga_dragon_log(frame, nmi, NULL, 0u);
        }

        /* MM2_GA_CHRDUMP: snapshot this arena once, whichever boss it is.  The
         * dump used to hang off the entry-items path, which only Boobeam takes,
         * so no other room could be measured. */
        if (frame->ga_boss_override != 0u && frame->z2c_stage_clear >= 0x03u &&
            cbs != NULL && cbs->ga_chr_dump != NULL &&
            getenv("MM2_GA_CHRDUMP") != NULL) {
            static uint8_t dumped_for;
            if (dumped_for != frame->ga_boss_override) {
                dumped_for = frame->ga_boss_override;
                cbs->ga_chr_dump(frame, nmi, cbs->user);
            }
        }

        /* Pickups the room STARTS with (Boobeam's Crash Bomber energy).  Done
         * here, on the first INTERACTIVE frame, because the room load clears
         * the object table and the boss intro re-seeds it -- $2C in 3..$0A is
         * the range L84EE treats as interactive. */
        if (frame->ga_entry_items != 0u && frame->z2c_stage_clear >= 0x03u) {
            mm2_gauntlet_spawn_entry_items(frame, nmi, cbs);
        }

        /* MM2_GA_TRACE=<file>: after the gauntlet takes a boss-room exit over,
         * log every field that can hold the player still, for 240 frames.  One
         * playtest through a real kill then answers what a description cannot:
         * whether the joypad is arriving, which $2C state he is in, whether the
         * freeze flag is set, and whether he is being drawn at all. */
        if (frame->ga_exit_probe_on != 0u &&
            frame->ga_trace_frames < mm2_ga_trace_limit()) {
            const char *tp = getenv("MM2_GA_TRACE");
            if (tp != NULL && tp[0] != '\0') {
                FILE *tf = mm2_ga_trace_file();
                if (tf != NULL) {
                    char drops[256]; int dn = 0; uint8_t ds;
                    drops[0] = '\0';
                    for (ds = 0u; ds < 16u; ds++) {
                        uint8_t ty = frame->obj_2_type_0410[ds];
                        if (ty >= 0x75u && ty <= 0x7Du) {
                            dn += snprintf(drops + dn, sizeof(drops) - (size_t)dn,
                                           " [s%u t%02X f%02X sz%02X cd%02X"
                                           " pg%02X x%02X y%02X]",
                                           ds, ty, frame->obj_hp_0430[ds],
                                           frame->obj_size_04f0[ds],
                                           frame->obj_dead_0120[ds],
                                           frame->obj_2_x_page_0450[ds],
                                           frame->obj_2_x_hi_0470[ds],
                                           frame->obj_2_y_hi_04b0[ds]);
                            if (dn >= (int)sizeof(drops) - 24) { break; }
                        }
                    }
                    fprintf(tf, "f%-3u z2c=%02X zaa=%02X z23=%02X z27=%02X "
                                "flags0=%02X px=%02X py=%02X zb1=%02X "
                                "latch=%02X z36=%02X b2=%02X "
                                "NMIjoy=%02X NMIbits=%02X loop=%u\n",
                            frame->ga_trace_frames, frame->z2c_stage_clear,
                            nmi->zaa, frame->z23_joy1, frame->z27_anim_phase,
                            frame->obj_flags_0420[0], frame->obj_x_hi_0460[0],
                            frame->obj_y_hi_04a0[0], nmi->zb1_stage,
                            frame->zad_pickup_latch, frame->z36_seq_ctr,
                            frame->zb2_step_timer,
                            nmi->zjoy1_pressed, nmi->zjoy1_pressed_bits,
                            frame->dbg_loop_tag);
                    {
                        /* Ask the game's own wall probe what is under his feet.
                         * A fall with ground=1 means he is being moved, not
                         * dropped; ground=0 says the collision under him really
                         * is gone, and then $B0/zone/page say which room got
                         * streamed in place of the arena. */
                        /* Three depths, because the player's Y is not his
                         * feet: standing on the arena floor ($C8) at py $B4,
                         * a +8 probe still reads open air. */
                        uint8_t g1 = mm2_wall_collision_lcbc3(
                            frame, frame->obj_x_hi_0460[0],
                            frame->obj_x_page_0440[0],
                            (uint8_t)(frame->obj_y_hi_04a0[0] + 0x08u), 0u,
                            frame->collision_bank_16k);
                        uint8_t g2 = mm2_wall_collision_lcbc3(
                            frame, frame->obj_x_hi_0460[0],
                            frame->obj_x_page_0440[0],
                            (uint8_t)(frame->obj_y_hi_04a0[0] + 0x10u), 0u,
                            frame->collision_bank_16k);
                        uint8_t g3 = mm2_wall_collision_lcbc3(
                            frame, frame->obj_x_hi_0460[0],
                            frame->obj_x_page_0440[0],
                            (uint8_t)(frame->obj_y_hi_04a0[0] + 0x18u), 0u,
                            frame->collision_bank_16k);
                        unsigned ground = (unsigned)((g1 != 0u) ? 1u : 0u)
                                        | (unsigned)((g2 != 0u) ? 2u : 0u)
                                        | (unsigned)((g3 != 0u) ? 4u : 0u);
                        fprintf(tf, "     b0=%02X zone=%02X z38=%02X z4c=%02X "
                                    "z4d=%02X z48=%02X z49=%02X ground=%u\n",
                                frame->zb0_room_index, frame->z2a_zone,
                                frame->z38_stage_variant, frame->z4c_tile_down,
                                frame->z4d_tile_up, frame->z48_tile_right,
                                frame->z49_tile_left, ground);
                    }
                    {
                        /* The player's own collision column, same probe and
                         * same arguments he uses, y = 0..$F8 step 8. */
                        char strip[34];
                        unsigned k;
                        for (k = 0u; k < 32u; k++) {
                            strip[k] = (mm2_wall_collision_lcbc3(
                                            frame, frame->obj_x_hi_0460[0],
                                            frame->obj_x_page_0440[0],
                                            (uint8_t)(k * 8u), 0u,
                                            frame->collision_bank_16k) != 0u)
                                         ? '#' : '.';
                        }
                        strip[32] = '\0';
                        fprintf(tf, "     col@px: %s\n", strip);
                    }
                    fprintf(tf, "     cam=%02X:%02X ppg=%02X HP=%02X E=%02X,%02X,%02X\n",
                            frame->z20_scroll_x_hi, frame->z1f_scroll_x_lo,
                            frame->obj_x_page_0440[0],
                            frame->obj_spawn_06c0[0],
                            frame->z9b_energy_table[1], frame->z9b_energy_table[2],
                            frame->z9b_energy_table[3]);
                    fprintf(tf, "     drops:%s\n",
                            (drops[0] != '\0') ? drops : " NONE");
                    fflush(tf);
                }
            }
            frame->ga_trace_frames++;
        }

        /* jsr LDCD0 */
        mm2_object_screen_x_ldcd0(frame, mm2_weapon_proj_dispatch_ldcf1,
                                  &(MM2ProjDispatchCtx){ frame, nmi });

        /* jsr LD658 */
        mm2_scroll_update_ld658(frame, nmi, cbs, zone_bank_16k, zone_bank_len);

        /* jsr LC5A9 */
        mm2_stage_handler_lc5a9(frame, nmi, nmi_io, cbs);

        /* jsr L925B */
        mm2_object_update_l925b(frame, nmi, cbs);

        /* Re-pin after the object step and before the draw: LD658 emitted and
         * moved things since the pass at the top of the frame. */
        if (frame->ga_intro_kind != 0u) {
            mm2_gauntlet_custom_intro_pin(frame);
        }

        /* jsr LCC77 */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

        /* Frame-rate pacing: if $FB != 0, inc $FC; when $FC >= $FB call LC0D7 */
        if (frame->zfb_pace != 0u) {
            frame->zfc_pace++;
            if (frame->zfc_pace >= frame->zfb_pace) {
                mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
                frame->zfc_pace = 0u;
            }
        }

        /* jsr LC07F */
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

        /* lda $B1; cmp #$02; bcc loop */
    } while (nmi->zb1_stage < 2u);
    }
}

/* ── L8278 ($8278, bank 0E): zone scroll boundary dispatcher ─────────────────
 * Called when z37 != 0 (boss-direction / zone-scroll flag is set).
 * Checks whether the scroll position ($1F=0 and $20 == $14 or $15) crossed a
 * zone boundary; if so triggers the appropriate scroll animation and boss spawn.
 *
 * Flow:
 *   ldx $1F; bne L82BB  — not on page boundary → boss-dir exit check
 *   ldx $20; beq L8298  — z20==0: skip left check, try right
 *   cpx $14; bne L8298  — if z20 != left_bound, try right
 *   [LC7A4 table read for z38-1] & k_l82cc[z37]; if 0 → L8298
 *   jsr L8EDD; jmp L82C8
 *   L8298: cpx $15; bne L82BB
 *   [LC7A4 table read for z38] & k_l82d0[z37]; if 0 → L82BB
 *   jsr L8F39; if z20==L906F[zone]: jsr LC808; jmp L82C8
 *   L82BB: if z37 != 3: z37=0, rts; else z2c=1, jmp LC10B
 *   L82C8: z37=0; rts (L82CC = RTS opcode, also used as k_l82cc[0]=$60)
 * --------------------------------------------------------------------------*/
void mm2_zone_boundary_check_l8278(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs,
                                    const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                    const uint8_t *src_bank_16k,  size_t src_bank_len)
{
    /* k_l82cc: left-boundary gate mask per z37 value (L82CC in ROM, 0=$60 RTS) */
    static const uint8_t k_l82cc[4] = { 0x60u, 0x40u, 0x00u, 0x80u };
    /* k_l82d0: right-boundary gate mask per z37 value (L82D0 in ROM) */
    static const uint8_t k_l82d0[4] = { 0x20u, 0x80u, 0x20u, 0x40u };

    uint8_t z20 = 0u;
    uint8_t z37_idx;
    uint8_t tbl_val;
    uint8_t zone;

    if (frame == NULL || nmi == NULL) { return; }

    /* ldx $1F; bne L82BB: not on 256-pixel page boundary */
    if (frame->z1f_scroll_x_lo != 0u) { goto L82BB; }

    /* ldx $20 */
    z20 = frame->z20_scroll_x_hi;

    /* beq L8298: z20==0, skip left boundary (check right instead) */
    if (z20 == 0u) { goto L8298; }

    /* cpx $14; bne L8298: if z20 != left bound, check right */
    if (z20 != frame->z14_arena_left_bound) { goto L8298; }

    /* ldy $38; dey; jsr LC7A4; tya: table[z38-1] & k_l82cc[z37] */
    tbl_val = mm2_table_read_b400_lc7a4(frame->z2a_zone,
                                         (uint8_t)(frame->z38_stage_variant - 1u),
                                         zone_bank_16k, zone_bank_len);
    z37_idx = frame->z37_boss_dir & 3u;
    if ((tbl_val & k_l82cc[z37_idx]) == 0u) { goto L8298; }

    /* jsr L8EDD */
    mm2_zone_scroll_left_l8edd(frame, nmi, nmi_io, cbs,
                                zone_bank_16k, zone_bank_len,
                                src_bank_16k, src_bank_len);
    /* jmp L82C8: clear z37 and return */
    frame->z37_boss_dir = 0u;
    return;

L8298:
    /* cpx $15; bne L82BB */
    if (z20 != frame->z15_arena_right_bound) { goto L82BB; }

    /* ldy $38; jsr LC7A4; tya: table[z38] & k_l82d0[z37] */
    tbl_val = mm2_table_read_b400_lc7a4(frame->z2a_zone,
                                         frame->z38_stage_variant,
                                         zone_bank_16k, zone_bank_len);
    z37_idx = frame->z37_boss_dir & 3u;
    if ((tbl_val & k_l82d0[z37_idx]) == 0u) { goto L82BB; }

    /* jsr L8F39 */
    mm2_zone_scroll_right_l8f39(frame, nmi, nmi_io, cbs,
                                 zone_bank_16k, zone_bank_len,
                                 src_bank_16k, src_bank_len);

    /* ldx $2A; lda $20; cmp L906F,x; bne L82B8 */
    zone = (frame->z2a_zone < 14u) ? frame->z2a_zone : 0u;
    {
        const uint8_t *pb = mm2_zone_port_block(frame, zone_bank_16k, zone_bank_len);
        uint8_t boss_page = (pb != NULL) ? pb[MM1_PB_BOSS_PAGE]
                                         : k_l906f_zone_thresh_hi[zone];
        /* Port: MM1 starts the boss music on ANY entry into the boss room
         * (stage_loop.asm:259-279); MM2 only in the horizontal door loop, so a
         * vertical entry (Bomb, Elec) would be silent. */
        if (pb != NULL && frame->z20_scroll_x_hi == boss_page &&
            (frame->z37_boss_dir & 0x01u) != 0u) {
            mm2_track_queue_push_lc051(frame, 0x0Bu);
        }
        if (frame->z20_scroll_x_hi != boss_page) { goto L82B8_port; }
    }
    {
        /* jsr LC808 */
        mm2_zone_load_loop_lc808(frame, nmi, nmi_io, cbs,
                                  zone_bank_16k, zone_bank_len);
    }
L82B8_port:
    /* L82B8: jmp L82C8 */
    frame->z37_boss_dir = 0u;
    return;

L82BB:
    /* lda $37; cmp #$03; bne L82C8 */
    if (frame->z37_boss_dir != 3u) {
        frame->z37_boss_dir = 0u; /* L82C8: clear z37 and return */
        return;
    }
    /* lda #$01; sta $2C; jmp LC10B */
    frame->z2c_stage_clear = 1u;
    mm2_stage_restart_lc10b(frame, nmi, nmi_io, cbs);
}
