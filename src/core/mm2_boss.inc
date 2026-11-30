/* mm2_boss.inc — boss slot/physics/attack/tick/intro block extracted from
 * mm2_frame_loop.c. NOT a standalone TU: #included once by mm2_frame_loop.c so
 * all file-scope symbols stay shared. Do not compile directly. */

/* ============================================================================
 * Batch 2: 20 ROM-faithful lifts (2026-06-24)
 * ============================================================================*/

/* ---------------------------------------------------------------------------
 * LA10C ($A10C, bank 0B): Initialize boss primary slot 1 with type A,
 * clear draw/anim counters.
 * ROM: sta $0401; lda #$00; sta $0681; sta $06A1; rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_slot_init_la10c(MM2FrameState *frame, uint8_t type_a)
{
    frame->obj_type_0400[1]  = type_a;
    frame->obj_draw_0680[1]  = 0x00u;
    frame->obj_anim_06a0[1]  = 0x00u;
}

/* ---------------------------------------------------------------------------
 * L9E6D ($9E6D, bank 0B): Set *buf_0370 = 0x2C if znmi_frame bit2 set, else 0.
 * ROM: ldx #$2C; lda $1C; and #$04; bne store; ldx #$00; store: stx buf_0370
 * ---------------------------------------------------------------------------*/
void mm2_frame_parity_l9e6d(MM2ResetNmiState *nmi, uint8_t *buf_0370)
{
    *buf_0370 = (nmi->znmi_frame & 0x04u) ? 0x2Cu : 0x00u;
}

/* ---------------------------------------------------------------------------
 * LA118 ($A118, bank 0B): Every 4 frames, if boss spawn counter < 0x1C,
 * increment it and push audio track 0x28.
 * ROM: lda $1C; and #$03; bne done; lda $06C1; cmp #$1C; beq done;
 *   inc $06C1; lda #$28; jsr LC051; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_anim_tick_la118(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if ((nmi->znmi_frame & 0x03u) != 0u) return;
    if (frame->obj_spawn_06c0[1] == 0x1Cu) return;
    frame->obj_spawn_06c0[1]++;
    mm2_track_queue_push_lc051(frame, 0x28u);
}

/* ---------------------------------------------------------------------------
 * L9382 ($9382, bank 0B): Every 8 frames push track 0x2B; store 0x0F or 0x30
 * to *buf_0366.
 * ROM: ldx #$0F; lda $1C; and #$07; bne store; lda #$2B; jsr LC051; ldx #$30;
 *   store: stx buf_0366; rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_sfx_l9382(MM2FrameState *frame, MM2ResetNmiState *nmi,
                         uint8_t *buf_0366)
{
    uint8_t x = 0x0Fu;
    if ((nmi->znmi_frame & 0x07u) == 0u) {
        mm2_track_queue_push_lc051(frame, 0x2Bu);
        x = 0x30u;
    }
    *buf_0366 = x;
    /* Every ROM caller of L9382 is writing the one byte $0366 (the white strobe
     * of the boss death, drawn against a BG palette dimming toward black --
     * that contrast is what silhouettes the boss).  The pointer param is kept
     * because the probes and tests pass their own scratch byte, but the real
     * aliases are set here so it cannot matter which one a caller points at. */
    mm2_pal_0366_set(frame, nmi, x);
}

/* ---------------------------------------------------------------------------
 * LA929 ($A929, bank 0B): If zcb_anim_phase == 0, arithmetic-shift z00_col_result left.
 * ROM: lda $CB; bne done; asl $00; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_cond_asl_la929(MM2FrameState *frame)
{
    if (frame->zcb_anim_phase == 0u) {
        frame->z00_col_result = (uint8_t)(frame->z00_col_result << 1u);
    }
}

/* ---------------------------------------------------------------------------
 * LE97F ($E97F, fixed bank): Identical to LA929 — if zcb_anim_phase == 0,
 * arithmetic-shift z00_col_result left.
 * ROM: lda $CB; bne done; asl $00; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_cond_asl_le97f(MM2FrameState *frame)
{
    if (frame->zcb_anim_phase == 0u) {
        frame->z00_col_result = (uint8_t)(frame->z00_col_result << 1u);
    }
}

/* ---------------------------------------------------------------------------
 * L87F2 ($87F2, bank 0E): Sync obj_flags_0420[0] bit6 from z23 bits 7:6.
 * If z23 & 0xC0 is nonzero: clear bit6 of flags[0], then set bit6 = ~(z23 bit6).
 * ROM: lda z23; and #$C0; beq done; lda $0420; and #$BF; sta $0420;
 *   lda z23; and #$40; eor #$40; ora $0420; sta $0420; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_dir_sync_l87f2(MM2FrameState *frame, uint8_t z23)
{
    if ((z23 & 0xC0u) == 0u) return;
    frame->obj_flags_0420[0] = (frame->obj_flags_0420[0] & 0xBFu)
                              | ((z23 ^ 0x40u) & 0x40u);
}

/* ---------------------------------------------------------------------------
 * LE4E9 ($E4E9, fixed bank): Check if obj[slot] X page == scroll X page
 * (accounting for sub-page carry). If not, shift obj_flags_0420[slot] right.
 * Returns 0 (carry clear = in-range) or 1 (carry set = out-of-range/culled).
 * ROM: sec; lda $0460,x; sbc $1F; lda $0440,x; sbc L0020;
 *   bcc fail; bne fail; clc; rts;
 *   fail: lsr $0420,x; sec; rts
 * ---------------------------------------------------------------------------*/
uint8_t mm2_scroll_cull_le4e9(MM2FrameState *frame, uint8_t slot)
{
    uint8_t borrow_lo = (frame->obj_x_hi_0460[slot] < frame->z1f_scroll_x_lo) ? 1u : 0u;
    uint8_t expected_page = (uint8_t)(frame->z20_scroll_x_hi + borrow_lo);
    if (frame->obj_x_page_0440[slot] != expected_page) {
        MM2_OFLAGS(frame, slot) >>= 1u;
        return 1u; /* carry set */
    }
    return 0u; /* carry clear */
}

/* ---------------------------------------------------------------------------
 * LDE18 ($DE18, fixed bank): Atomic Fire charge-flash palette writer.  Loads
 * two NES palette color indices from LDE39/LDE3A[y_idx] into the sprite-palette
 * entries pointed to by buf_0367 and buf_0369 (ROM $0367/$0369 = the $0356
 * palette buffer + $11/$13, i.e. PPU $3F11/$3F13).  Callers pass
 * nmi_palette_stream[17/19] so the LD0F5 NMI upload makes the charging orb
 * pulse.  Every 8 frames push a charge-SFX track from LDE35[z00_col_result >> 1]
 * to the audio queue.
 * ROM: lda LDE39,y → $0367; lda LDE3A,y → $0369;
 *   lda $1C; and #$07; bne done; lda $00; lsr; tay; lda LDE35,y; jsr LC051
 * ---------------------------------------------------------------------------*/
static const uint8_t k_lde35_tracks[4] = {0x35,0x35,0x36,0x37};
static const uint8_t k_lde39_val[8]    = {0x0F,0x15,0x31,0x15,0x35,0x2C,0x30,0x30};
static const uint8_t k_lde3a_val[8]    = {0x15,0x31,0x15,0x35,0x2C,0x30,0x30,0x00};

void mm2_bg_load_lde18(MM2FrameState *frame, MM2ResetNmiState *nmi,
                        uint8_t y_idx,
                        uint8_t *buf_0367, uint8_t *buf_0369)
{
    *buf_0367 = k_lde39_val[y_idx & 7u];
    *buf_0369 = k_lde3a_val[y_idx & 7u];
    if ((nmi->znmi_frame & 0x07u) == 0u) {
        uint8_t track_y = (uint8_t)(frame->z00_col_result >> 1u);
        mm2_track_queue_push_lc051(frame, k_lde35_tracks[track_y & 3u]);
    }
}

/* ---------------------------------------------------------------------------
 * L8FC9 ($8FC9, bank 0B): Set boss slot-1 Y velocity based on Y position.
 * Threshold $53 (lower bound) and $73 (upper bound).
 * ROM: lda $04E1; bne L8FE5; lda $04A1; cmp #$53; bcc L8FE5;
 *   [L8FD5] lda #0; sta $04E1; sta $0641; lda #$80; sta $0661; rts;
 *   [L8FE5] lda $04A1; cmp #$73; bcs L8FD5; lda #1; sta $04E1; lda #$FF;
 *   sta $0641; lda #$80; sta $0661; rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_yvel_l8fc9(MM2FrameState *frame)
{
    uint8_t y = frame->obj_y_hi_04a0[1];
    if (frame->obj_state_04e0[1] == 0u && y < 0x53u) {
        /* state=0 and above threshold: push upward */
        frame->obj_state_04e0[1]  = 0x01u;
        frame->obj_yvel_hi_0640[1] = 0xFFu;
        frame->obj_yvel_lo_0660[1] = 0x80u;
        return;
    }
    /* state!=0, or state=0 and y >= 0x53 */
    if (y >= 0x73u) {
        /* at ceiling: stop (move down) */
        frame->obj_state_04e0[1]  = 0x00u;
        frame->obj_yvel_hi_0640[1] = 0x00u;
        frame->obj_yvel_lo_0660[1] = 0x80u;
    } else {
        /* mid-range: push upward */
        frame->obj_state_04e0[1]  = 0x01u;
        frame->obj_yvel_hi_0640[1] = 0xFFu;
        frame->obj_yvel_lo_0660[1] = 0x80u;
    }
}

/* ---------------------------------------------------------------------------
 * LE4FF ($E4FF, fixed bank): Clone position from slot slot_src into the slot
 * at z00_col_result, initialise type/flags/velocities/state from ROM tables
 * indexed by y_type, compute screen-relative X, restore X from z2b_spawn_timer.
 * ROM: save $0460,x/$0440,x/$04A0,x; ldx $00; init from LD44F..LD4BB tables;
 *   restore pos; clear anim/state; set screen_x; ldx $2B; rts
 * ---------------------------------------------------------------------------*/
/* 18 B, from the player's assets (MM2_ETBL_LD44F_TYPE); bound in fl_bind_tables. */
static const uint8_t *k_ld44f_type;
/* 18 B, from the player's assets (MM2_ETBL_LD461_FLAGS); bound in fl_bind_tables. */
static const uint8_t *k_ld461_flags;
/* 18 B, from the player's assets (MM2_ETBL_LD485_XVLO); bound in fl_bind_tables. */
static const uint8_t *k_ld485_xvlo;
/* 18 B, from the player's assets (MM2_ETBL_LD497_XVHI); bound in fl_bind_tables. */
static const uint8_t *k_ld497_xvhi;
/* 18 B, from the player's assets (MM2_ETBL_LD4A9_YVLO); bound in fl_bind_tables. */
static const uint8_t *k_ld4a9_yvlo;
/* 18 B, from the player's assets (MM2_ETBL_LD4BB_YVHI); bound in fl_bind_tables. */
static const uint8_t *k_ld4bb_yvhi;

void mm2_slot_clone_init_le4ff(MM2FrameState *frame, uint8_t slot_src, uint8_t y_type)
{
    /* Save source position */
    uint8_t saved_x_hi   = frame->obj_x_hi_0460[slot_src];
    uint8_t saved_x_page = frame->obj_x_page_0440[slot_src];
    uint8_t saved_y_hi   = frame->obj_y_hi_04a0[slot_src];

    /* Switch to dest slot (ldx $00) */
    uint8_t dst = frame->z00_col_result;

    frame->obj_type_0400[dst]      = k_ld44f_type[y_type];
    frame->obj_flags_0420[dst]     = k_ld461_flags[y_type];
    frame->obj_x_hi_0460[dst]      = saved_x_hi;
    frame->obj_x_page_0440[dst]    = saved_x_page;
    frame->obj_y_hi_04a0[dst]      = saved_y_hi;
    frame->obj_xvel_lo_0620[dst]   = k_ld485_xvlo[y_type];
    frame->obj_xvel_hi_0600[dst]   = k_ld497_xvhi[y_type];
    frame->obj_yvel_lo_0660[dst]   = k_ld4a9_yvlo[y_type];
    frame->obj_yvel_hi_0640[dst]   = k_ld4bb_yvhi[y_type];
    frame->obj_anim_06a0[dst]      = 0x00u;
    frame->obj_draw_0680[dst]      = 0x00u;
    frame->obj_state_04e0[dst]     = 0x00u;
    frame->obj_screen_x_06e0[dst]  = (uint8_t)(frame->obj_x_hi_0460[dst]
                                                - frame->z1f_scroll_x_lo);

    /* ldx $2B: restore X from z2b_spawn_timer (caller context, not modelled) */
    (void)frame->z2b_spawn_timer;
}

/* ---------------------------------------------------------------------------
 * L889E ($889E, bank 0E): Velocity-dispatch for primary slot 0.
 * Applies dispatch velocity (+/-) to obj_xvel_0600/0620[0] based on z40
 * low-nibble and direction match vs zaf. Stores result direction to *out_z42.
 * ROM: lda $40; bpl skip→rts; and #$0F; beq L88FA;
 *   lda $0420; and #$40; cmp $AF; beq L88E4 (add); else subtract…
 *   L88FA: lda $3F; ora $3E; beq L8901→store_dir; else rts
 * ---------------------------------------------------------------------------*/
void mm2_dispatch_vel_l889e(MM2FrameState *frame, uint8_t z3e, uint8_t z3f,
                             uint8_t *out_z42)
{
    uint8_t z42_sink;

    if (frame == NULL) { return; }
    /* out_z42 mirrors ZP $42; allow NULL to discard the result (probe-safe). */
    if (out_z42 == NULL) { out_z42 = &z42_sink; }

    /* ROM L889E: lda $40; bpl L88A3; rts — continue (apply platform carry)
     * when bit7 is CLEAR (dkey $01/$02); return only when bit7 SET (ice). */
    if (frame->z40_dispatch_flag & 0x80u) return; /* bmi-equivalent → rts */

    /* Port: an MM1 current (Wily 3's flood) is a foot-holder carry every
     * frame, on the ground and in the air -- MM1's _ice_tsa_move runs the
     * same add/subtract.  Consumed here, as MM1 clears its flag; 0 in a
     * stock run. */
    if (frame->port_mm1_push != 0u && (frame->z40_dispatch_flag & 0x0Fu) == 0u) {
        frame->port_mm1_push = 0u;
        frame->zaf_dispatch_aux = frame->port_mm1_push_dir;
        frame->z4f_dispatch_lo  = frame->port_mm1_push_lo;
        frame->z50_dispatch_hi  = frame->port_mm1_push_hi;
        frame->z40_dispatch_flag = 0x01u;
        mm2_dispatch_vel_l889e(frame, z3e, z3f, out_z42);
        frame->z40_dispatch_flag = 0u;
        return;
    }

    if ((frame->z40_dispatch_flag & 0x0Fu) == 0u) {
        /* L88FA path: low nibble zero */
        if ((z3f | z3e) != 0u) return;
        *out_z42 = frame->obj_flags_0420[0] & 0x40u;
        return;
    }

    /* low nibble nonzero: velocity dispatch */
    if ((frame->obj_flags_0420[0] & 0x40u) == frame->zaf_dispatch_aux) {
        /* L88E4: facing matches dispatch direction → add */
        uint16_t sum = (uint16_t)frame->obj_xvel_lo_0620[0]
                     + (uint16_t)frame->z4f_dispatch_lo;
        frame->obj_xvel_lo_0620[0] = (uint8_t)sum;
        frame->obj_xvel_hi_0600[0] = (uint8_t)((uint16_t)frame->obj_xvel_hi_0600[0]
                                               + (uint16_t)frame->z50_dispatch_hi
                                               + (uint8_t)(sum >> 8u));
        *out_z42 = frame->zaf_dispatch_aux;
    } else {
        /* facing differs → subtract; negate result if borrow (L88CB) */
        uint8_t lo_borrow = (frame->obj_xvel_lo_0620[0] < frame->z4f_dispatch_lo) ? 1u : 0u;
        frame->obj_xvel_lo_0620[0] = (uint8_t)(frame->obj_xvel_lo_0620[0]
                                               - frame->z4f_dispatch_lo);
        bool hi_borrow = ((uint16_t)frame->obj_xvel_hi_0600[0]
                          < (uint16_t)frame->z50_dispatch_hi + lo_borrow);
        frame->obj_xvel_hi_0600[0] = (uint8_t)(frame->obj_xvel_hi_0600[0]
                                               - frame->z50_dispatch_hi - lo_borrow);
        if (hi_borrow) {
            /* L88CB: borrow → negate 16-bit xvel to its two's-complement
             * magnitude (ROM: `EOR #$FF; ADC #$01` on lo, then `EOR #$FF;
             * ADC #$00` on hi, propagating a SINGLE carry bit).
             * Each complement MUST be masked to 8 bits first: in C, `~uint8_t`
             * promotes to int with the upper bits set (~0xA4 == 0xFFFFFF5B), so
             * `(~lo) >> 8` would inject a bogus 0xFF "carry" into the high byte,
             * leaving xvel_hi == 0xFF — a huge NEGATIVE velocity that the
             * facing-based position integrator then applies as a full-page
             * step, so the player's world X page runs away by one page per
             * frame while facing right → the moving-platform terrain-collision
             * corruption. Masking keeps the carry a clean 0/1 bit. */
            uint16_t neg_lo = (uint16_t)((uint8_t)~frame->obj_xvel_lo_0620[0]) + 1u;
            frame->obj_xvel_lo_0620[0] = (uint8_t)neg_lo;
            frame->obj_xvel_hi_0600[0] = (uint8_t)((uint8_t)~frame->obj_xvel_hi_0600[0]
                                                    + (uint8_t)(neg_lo >> 8u));
            *out_z42 = frame->zaf_dispatch_aux;
        } else {
            *out_z42 = frame->obj_flags_0420[0] & 0x40u;
        }
    }
}

/* ---------------------------------------------------------------------------
 * LE3ED ($E3ED, fixed bank): Two-pass hitbox direction scan for slot x.
 * Pass 1: scan hitbox at (x_hi±z01, y_hi-8) based on facing.
 * Pass 2: scan hitbox at (x_hi, y_hi±z02/z03) based on yvel sign.
 * Stores pass-1 result flag to *z03 and pass-2 result flag to z00_col_result.
 * ROM: lda $0420,x; and #$40; bne right; [left: sub z01]; [right: add z01];
 *   setup y±8; jsr LCBA2; ldx $2B; ldy $00; LE468[y] → push; … jsr LCBA2;
 *   … store; pla; sta $03; rts
 * ---------------------------------------------------------------------------*/
static const uint8_t k_le468_flag[9] = {0x00,0x01,0x00,0x01,0x00,0x01,0x01,0x01,0x01};

void mm2_hitbox_dir_scan_le3ed(MM2FrameState *frame, uint8_t slot,
                                uint8_t z01, uint8_t z02, uint8_t *z03)
{
    uint8_t dst = frame->z2b_spawn_timer;
    uint8_t result1, result2;
    uint8_t x_hi_adj, x_page_adj;
    uint16_t tmp;

    /* Pass 1: X offset based on facing direction (bit6 of flags[slot]) */
    if (MM2_OFLAGS(frame, slot) & 0x40u) {
        /* facing right: add z01 */
        tmp = (uint16_t)frame->obj_x_hi_0460[slot] + z01;
        x_hi_adj   = (uint8_t)tmp;
        x_page_adj = (uint8_t)(frame->obj_x_page_0440[slot] + (tmp >> 8));
    } else {
        /* facing left: subtract z01 */
        tmp = (uint16_t)frame->obj_x_hi_0460[slot] - z01;
        x_hi_adj   = (uint8_t)tmp;
        x_page_adj = (uint8_t)(frame->obj_x_page_0440[slot]
                               - ((frame->obj_x_hi_0460[slot] < z01) ? 1u : 0u));
    }

    /* Save adjusted X into scratch ($08:$09), Y = y_hi - 8, set $0A:$0B */
    {
        uint8_t y_adj  = (uint8_t)(frame->obj_y_hi_04a0[slot] - 8u);
        uint8_t y_page = (frame->obj_y_hi_04a0[slot] < 8u) ? 0xFFu : 0x00u;
        /* LCBA2 scans the entity-hitbox table, then falls through to LCBC3's
         * level-tile probe when nothing matches; the C splits the two, so
         * replicate the fall-through here (a ceiling is a tile, not an entity). */
        result1 = mm2_hitbox_scan_lcba2_pg(frame, x_hi_adj, x_page_adj, y_adj);
        if (result1 == 0u) {
            result1 = mm2_wall_collision_lcbc3(frame, x_hi_adj, x_page_adj,
                                               y_adj, y_page, frame->collision_bank_16k);
        }
    }

    /* ldx $2B; ldy $00 → push first result flag */
    result1 = k_le468_flag[result1 & 8u ? 8u : result1];

    /* Pass 2: Y offset based on yvel_hi sign */
    {
        uint8_t y_adj2;
        uint8_t y_page2;
        if (frame->obj_yvel_hi_0640[dst] & 0x80u) {
            /* yvel negative (moving up): y + z03 */
            uint16_t s = (uint16_t)frame->obj_y_hi_04a0[slot] + *z03;
            y_adj2  = (uint8_t)s;
            y_page2 = (uint8_t)(s >> 8);
        } else {
            /* yvel positive (moving down): y - z02 */
            y_adj2  = (uint8_t)(frame->obj_y_hi_04a0[slot] - z02);
            y_page2 = (frame->obj_y_hi_04a0[slot] < z02) ? 0xFFu : 0x00u;
        }
        /* ROM reloads $08=$0460,x / $09=$0440,x (object's own X, NOT the pass-1
         * facing-adjusted probe) before the pass-2 scan; LCBA2 → LCBC3 again. */
        result2 = mm2_hitbox_scan_lcba2_pg(frame, frame->obj_x_hi_0460[slot], frame->obj_x_page_0440[slot], y_adj2);
        if (result2 == 0u) {
            result2 = mm2_wall_collision_lcbc3(frame, frame->obj_x_hi_0460[slot],
                                               frame->obj_x_page_0440[slot],
                                               y_adj2, y_page2, frame->collision_bank_16k);
        }
    }

    /* Store results */
    frame->z00_col_result = k_le468_flag[result2 & 8u ? 8u : result2];
    *z03 = result1;
}

/* ---------------------------------------------------------------------------
 * LF25A ($F25A, fixed bank): enemy-death item-drop roll.
 * Called from the object step (LEEBA/LEFB3) when an enemy dies on a weapon/
 * wall hit. Rolls a random pickup from a probability table selected by
 * frame->zcb_anim_phase and, when a drop is chosen, spawns a pickup object
 * (types $76-$7B: health / weapon-energy / 1up / E-tank) at a free slot via
 * LF159/LF160. Returns nothing but the drop when $B1 (zb1_stage) is non-zero.
 *
 * All tables and the divide helper (LC84E) are in the fixed bank, so no bank
 * switch is required — the routine is a self-contained C body (not a host
 * callback). Returns the spawned drop's slot index (0-15), or 0xFF when no
 * drop was rolled or no free slot was available. The caller re-sources the
 * drop's position from the dead enemy's actual object pool.
 *
 * ROM: lda $B1; beq LF25F; rts; … jsr LC84E; lda $CB; beq LF2B6; …
 * ---------------------------------------------------------------------------*/
uint8_t mm2_enemy_drop_lf25a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs)
{
    uint8_t quot, rem, rng;
    uint8_t type_a = 0u;
    uint8_t slot;

    if (nmi->zb1_stage != 0u) return 0xFFu;

    /* ROM LF25A: lda $4A; sta $01; lda #$64; sta $02; jsr $C84E → rem = $4A % 100. */
    rng = frame->z4a_weapon_sub;
    mm2_div8_lc84e(frame, rng, 0x64u, &quot, &rem);
    (void)quot;

    if (getenv("MM2_DROP_LOG") != NULL) {
        static unsigned s_drop_n = 0u;
        fprintf(stderr, "DROP #%u rng=%02X rem=%02X cb=%02X\n",
                s_drop_n++, rng, rem, frame->zcb_anim_phase);
    }

    if (frame->zcb_anim_phase != 0u) {
        /* CB != 0 table (ROM LF25F): rem == 0x62 → $7B (was wrongly 0x61) */
        if      (rem < 0x30u)  return 0xFFu;
        else if (rem < 0x49u)  type_a = 0x79u;
        else if (rem < 0x58u)  type_a = 0x77u;
        else if (rem < 0x5Du)  type_a = 0x78u;
        else if (rem < 0x61u)  type_a = 0x76u;
        else if (rem == 0x62u) type_a = 0x7Bu;
        else return 0xFFu;
    } else {
        /* CB == 0 table (ROM LF2B6): rem == 0x63 → $7B (was wrongly 0x62) */
        if      (rem < 0x1Cu)  return 0xFFu;
        else if (rem < 0x26u)  type_a = 0x79u;
        else if (rem < 0x30u)  type_a = 0x77u;
        else if (rem < 0x4Eu)  type_a = 0x78u;
        else if (rem < 0x62u)  type_a = 0x76u;
        else if (rem == 0x63u) type_a = 0x7Bu;
        else return 0xFFu;
    }

    slot = mm2_spawn_obj_lf159(frame, nmi, type_a, cbs);
    if (slot == 0xFFu) return 0xFFu; /* bcs LF2B5 */

    frame->obj_hp_0430[slot]           = 0x84u;
    frame->obj_hitbox_x_cmp_0650[slot] = 0x02u;
    frame->obj_size_04f0[slot]         = 0x01u;
    return slot;
}

/* ---------------------------------------------------------------------------
 * LA157 ($A157, bank 0B): Update boss slot-1 Y position by subtracting
 * Y velocity, clamp at 0xF0, optionally decelerate Y velocity by gravity,
 * then move X by +/- X velocity based on z03_dir bit6, with screen culling.
 * ROM: sec; sub yvel from y_lo/y_hi; clamp y_hi≤$F0;
 *   if gravity: clc; yvel_lo-=grav_lo+1; yvel_hi-=grav_hi+borrow;
 *   if facing right (z03 bit6): add xvel; else subtract xvel; screen cull.
 * ---------------------------------------------------------------------------*/
void mm2_boss_move_la157(MM2FrameState *frame, uint8_t z03_dir)
{
    /* Subtract Y velocity from Y position (16-bit) */
    {
        uint16_t y = (uint16_t)frame->obj_y_lo_04c0[1]
                   - (uint16_t)frame->obj_yvel_lo_0660[1];
        uint8_t borrow = (frame->obj_y_lo_04c0[1] < frame->obj_yvel_lo_0660[1]) ? 1u : 0u;
        frame->obj_y_lo_04c0[1] = (uint8_t)y;
        frame->obj_y_hi_04a0[1] = (uint8_t)(frame->obj_y_hi_04a0[1]
                                            - frame->obj_yvel_hi_0640[1] - borrow);
    }
    if (frame->obj_y_hi_04a0[1] > 0xF0u) {
        frame->obj_y_hi_04a0[1] = 0xF0u;
    }

    /* Gravity: if bit2 of flags[1] set, decelerate Y velocity by (grav+1) */
    if (frame->obj_flags_0420[1] & 0x04u) {
        uint16_t yv = (uint16_t)frame->obj_yvel_lo_0660[1]
                    | ((uint16_t)frame->obj_yvel_hi_0640[1] << 8u);
        uint16_t grav = (uint16_t)frame->z30_grav_lo
                      | ((uint16_t)frame->z31_grav_hi << 8u);
        yv = (uint16_t)(yv - grav - 1u);
        frame->obj_yvel_lo_0660[1] = (uint8_t)yv;
        frame->obj_yvel_hi_0640[1] = (uint8_t)(yv >> 8u);
    }

    /* Update X position based on facing direction (z03_dir bit6) */
    if (z03_dir & 0x40u) {
        /* facing right: add X velocity */
        uint16_t xlo = (uint16_t)frame->obj_x_lo_0480[1]
                     + (uint16_t)frame->obj_xvel_lo_0620[1];
        uint8_t carry = (uint8_t)(xlo >> 8u);
        frame->obj_x_lo_0480[1] = (uint8_t)xlo;
        uint16_t xhi = (uint16_t)frame->obj_x_hi_0460[1]
                     + (uint16_t)frame->obj_xvel_hi_0600[1] + carry;
        carry = (uint8_t)(xhi >> 8u);
        frame->obj_x_hi_0460[1] = (uint8_t)xhi;
        frame->obj_x_page_0440[1] = (uint8_t)(frame->obj_x_page_0440[1]
                                              + carry);
        /* Right edge cull: if screen_x >= 0xF8, clamp */
        {
            uint8_t borrow = (frame->obj_x_hi_0460[1] < frame->z1f_scroll_x_lo) ? 1u : 0u;
            uint8_t pg_diff = (uint8_t)(frame->obj_x_page_0440[1]
                                       - frame->z20_scroll_x_hi - borrow);
            if (pg_diff != 0u || (uint8_t)(frame->obj_x_hi_0460[1]
                                           - frame->z1f_scroll_x_lo) >= 0xF8u) {
                frame->obj_x_page_0440[1] = frame->z20_scroll_x_hi;
                frame->obj_x_hi_0460[1]   = 0xF8u;
            }
        }
    } else {
        /* facing left: subtract X velocity */
        uint8_t borrow_lo = (frame->obj_x_lo_0480[1] < frame->obj_xvel_lo_0620[1]) ? 1u : 0u;
        frame->obj_x_lo_0480[1] = (uint8_t)(frame->obj_x_lo_0480[1]
                                            - frame->obj_xvel_lo_0620[1]);
        uint8_t borrow_hi = ((uint16_t)frame->obj_x_hi_0460[1]
                             < (uint16_t)frame->obj_xvel_hi_0600[1] + borrow_lo) ? 1u : 0u;
        frame->obj_x_hi_0460[1] = (uint8_t)(frame->obj_x_hi_0460[1]
                                            - frame->obj_xvel_hi_0600[1] - borrow_lo);
        frame->obj_x_page_0440[1] = (uint8_t)(frame->obj_x_page_0440[1] - borrow_hi);
        /* Left edge cull: if screen_x < 8, clamp */
        {
            uint8_t borrow = (frame->obj_x_hi_0460[1] < frame->z1f_scroll_x_lo) ? 1u : 0u;
            uint8_t pg_diff = (uint8_t)(frame->obj_x_page_0440[1]
                                       - frame->z20_scroll_x_hi - borrow);
            if (pg_diff != 0u
                || (uint8_t)(frame->obj_x_hi_0460[1]
                             - frame->z1f_scroll_x_lo) < 0x08u) {
                frame->obj_x_page_0440[1] = frame->z20_scroll_x_hi;
                frame->obj_x_hi_0460[1]   = 0x08u;
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * LA3A3 ($A3A3, bank 0B): Compute angle-proportional velocity toward/from
 * target. Clears obj_flags[slot] bit6, sets from y_dir_flags. Computes
 * |dy| = |player_y_hi - target_y_hi|, chooses X-dominant or Y-dominant path,
 * calls mm2_div16_lc874 twice to split speed proportionally, stores to
 * z2b-slot xvel/yvel. Negates yvel if player is above target.
 * ROM: lda $0420,x; and #$BF; sta $0420,x; tya; ora $0420,x; sta $0420,x;
 *   sec; lda $04A0; sbc $04A0,x; php; bcs LA3C0; negate; LA3C0: sta $01;
 *   cmp $00; bcs LA401; [X-dom]; LA401: [Y-dom]; LA439: plp; bcc…negate yvel
 * ---------------------------------------------------------------------------*/
void mm2_aim_vel_la3a3(MM2FrameState *frame, uint8_t slot, uint8_t y_dir_flags,
                        uint8_t z00, uint8_t z_lo8, uint8_t z_hi9)
{
    uint8_t dy;
    bool carry; /* carry from (player_y - target_y): 1 = player_y >= target_y */
    uint8_t q1_lo, q1_hi, q2_lo, q2_hi;
    uint8_t *p_rs_xhi, *p_rs_xlo, *p_rs_yhi, *p_rs_ylo;
    uint8_t *p_tgt_xhi, *p_tgt_xlo, *p_tgt_yhi, *p_tgt_ylo;

    /* Boss projectiles are passed slot = secondary_slot + $10; in the ROM this
     * addresses the pool-B flag/position ($0430/$04B0) and the pool-B velocity
     * fields ($0610/$0630/$0650/$0670).  This port keeps secondary velocity in
     * the SHARED obj_xvel/obj_yvel arrays (indexed by the raw slot 0-15) that
     * LEEEF integrates, and reads pool-B flags/Y from obj_hp_0430/obj_2_y_hi.
     * Normalise the write index (`rs`) and the proportional-axis target (`tgt`)
     * so a secondary aim lands in-bounds and where the mover actually reads. */
    bool     is_sec = (slot >= 16u);
    uint8_t  rs     = is_sec ? (uint8_t)(slot - 16u) : slot;
    uint8_t  tgt    = frame->z2b_spawn_timer;
    uint8_t *pflags = is_sec ? &frame->obj_hp_0430[rs] : &MM2_OFLAGS(frame, slot);
    uint8_t  tgt_y  = is_sec ? frame->obj_2_y_hi_04b0[rs] : frame->obj_y_hi_04a0[slot];

    if (tgt >= 16u) { tgt = (uint8_t)(tgt - 16u); }

    /* ROM LA3A3 writes velocity to $0600,X (X = the passed slot).  For a
     * secondary aim (slot >= 16) X is 16+rs, so $0600,X = $0610,rs — the
     * physical alias the mover reads (obj_hitbox_* arrays).  Route each write to
     * the same pool s_type_uses_physical_velocity/LEEEF reads, else the shot's
     * velocity lands in the shared array and the secondary shot never moves. */
    {
        bool rs_phys  = is_sec;   /* ROM writes $0600,X; X=16+slot for a secondary
                                   * target → the physical $0610 aliases. */
        bool tgt_phys = is_sec;
        p_rs_xhi  = rs_phys  ? &frame->obj_hitbox_mask_0610[rs]   : &frame->obj_xvel_hi_0600[rs];
        p_rs_xlo  = rs_phys  ? &frame->obj_hitbox_x_ref_0630[rs]  : &frame->obj_xvel_lo_0620[rs];
        p_rs_yhi  = rs_phys  ? &frame->obj_hitbox_x_cmp_0650[rs]  : &frame->obj_yvel_hi_0640[rs];
        p_rs_ylo  = rs_phys  ? &frame->obj_hitbox_y_cmp_0670[rs]  : &frame->obj_yvel_lo_0660[rs];
        p_tgt_xhi = tgt_phys ? &frame->obj_hitbox_mask_0610[tgt]  : &frame->obj_xvel_hi_0600[tgt];
        p_tgt_xlo = tgt_phys ? &frame->obj_hitbox_x_ref_0630[tgt] : &frame->obj_xvel_lo_0620[tgt];
        p_tgt_yhi = tgt_phys ? &frame->obj_hitbox_x_cmp_0650[tgt] : &frame->obj_yvel_hi_0640[tgt];
        p_tgt_ylo = tgt_phys ? &frame->obj_hitbox_y_cmp_0670[tgt] : &frame->obj_yvel_lo_0660[tgt];
    }

    /* Clear bit6, OR in y_dir_flags */
    *pflags = (uint8_t)((*pflags & 0xBFu) | y_dir_flags);

    /* Compute dy = |player_y_hi - slot_y_hi|, save sign in carry */
    carry = (frame->obj_y_hi_04a0[0] >= tgt_y);
    if (carry) {
        dy = (uint8_t)(frame->obj_y_hi_04a0[0] - tgt_y);
    } else {
        dy = (uint8_t)(tgt_y - frame->obj_y_hi_04a0[0]);
    }

    if (dy < z00) {
        /* X-dominant (ROM: cmp $00 → bcc, i.e. |dy| < |dx| falls through).
         * xvel = full speed z_hi9:z_lo8; yvel proportional to |dy|/|dx|.
         * ROM stores each LC874 quotient as $0E=lo/$0F=hi, so the divisor for
         * the second divide is (q1_hi:q1_lo) = div16(..., q1_lo, q1_hi) and the
         * result is written yvel_hi=q2_hi ($0F), yvel_lo=q2_lo ($0E). */
        *p_rs_xhi = z_hi9;
        *p_rs_xlo = z_lo8;
        /* First div: (z00:0) / (z_hi9:z_lo8) → q1 ($0E frac, $0F int) */
        lc874_rom(0u, z00, z_lo8, z_hi9, &q1_lo, &q1_hi);
        /* Second div: (dy:0) / (q1_hi:q1_lo) → q2 (yvel magnitude) */
        lc874_rom(0u, dy, q1_lo, q1_hi, &q2_lo, &q2_hi);
        *p_tgt_yhi = q2_hi;
        *p_tgt_ylo = q2_lo;
    } else {
        /* Y-dominant: yvel = full speed; xvel proportional to |dx|/|dy|. */
        *p_rs_yhi = z_hi9;
        *p_rs_ylo = z_lo8;
        /* First div: (dy:0) / (z_hi9:z_lo8) → q1 */
        lc874_rom(0u, dy, z_lo8, z_hi9, &q1_lo, &q1_hi);
        /* Second div: (z00:0) / (q1_hi:q1_lo) → q2 (xvel magnitude) */
        lc874_rom(0u, z00, q1_lo, q1_hi, &q2_lo, &q2_hi);
        *p_tgt_xhi = q2_hi;
        *p_tgt_xlo = q2_lo;
    }

    /* Negate yvel when the player is at or below the target (carry set from
     * player_y - target_y).  LEEEF integrates Y as Y -= yvel, so a downward
     * (increasing-Y) shot toward a lower player needs a negative yvel.  ROM:
     * LA439 plp / bcc LA450 (skip when carry clear) / negate $0640:$0660.
     * The previous port negated on !carry, which flipped the vertical aim so
     * boss shots (e.g. Metal Man's blade) always veered up/down away from the
     * player instead of tracking him. */
    if (carry) {
        /* ROM LA43C: eor #$FF; adc #$01 with carry-in STILL SET from the dy
         * subtract (we only reach here when carry set) → lo = ~lo + 1 + 1;
         * then eor #$FF; adc #$00 + carry-out for the high byte.  An 8-bit
         * complement is required so (lo>>8) is the real carry, not 0xFF. */
        uint16_t lo = (uint16_t)((uint8_t)~(*p_tgt_ylo)) + 2u;
        uint16_t hi = (uint16_t)((uint8_t)~(*p_tgt_yhi))
                      + (lo >> 8u);
        *p_tgt_ylo = (uint8_t)lo;
        *p_tgt_yhi = (uint8_t)hi;
    }
}

/* ---------------------------------------------------------------------------
 * LA22D ($A22D, bank 0B): Find first active secondary slot with obj_2_type
 * matching type_a, scanning slots 15..0.
 * "Active" = obj_hp_0430[y] bit7 set.
 * Returns slot index (0-15) on success, 0xFF on failure.
 * (ROM: carry-clear + Y=slot on success; carry-set on failure.)
 * ROM: sta $00; ldy #$0F; [LA231] lda $00; cmp $0410,y; beq LA23D;
 *   dey; bpl LA231; sec; rts; LA23D: lda $0430,y; bmi LA247(clc;rts);
 *   dey; bpl LA231; sec; rts
 * ---------------------------------------------------------------------------*/
uint8_t mm2_find_secondary_la22d(const MM2FrameState *frame, uint8_t type_a)
{
    int8_t y = 15;
    while (y >= 0) {
        if (frame->obj_2_type_0410[(uint8_t)y] == type_a) {
            if (frame->obj_hp_0430[(uint8_t)y] & 0x80u) {
                return (uint8_t)y; /* found: carry clear */
            }
        }
        y--;
    }
    return 0xFFu; /* not found: carry set */
}

/* ---------------------------------------------------------------------------
 * L9CD8 ($9CD8, bank 0B): Advance boss step timer; when expired (zb2==0),
 * increment z05a9 and reload timer to 0x1C. Load velocity table entry indexed
 * by z05a9 & 7 into boss slot-1 xvel/yvel. Set flags = 0x83 or 0xC3 based on
 * z05a9 bit3.
 * ROM: dec $B2; bne L9CE3; inc $05A9; lda #$1C; sta $B2;
 *   L9CE3: lda $05A9; pha; and #$07; tax; load vels; ldx #$83;
 *   pla; and #$08; beq L9D0B; ldx #$C3; L9D0B: stx $0421; rts
 * ---------------------------------------------------------------------------*/
/* 8 B, from the player's assets (MM2_ETBL_L9CB8_YVLO); bound in fl_bind_tables. */
static const uint8_t *k_l9cb8_yvlo;
/* 8 B, from the player's assets (MM2_ETBL_L9CC0_YVHI); bound in fl_bind_tables. */
static const uint8_t *k_l9cc0_yvhi;
/* 8 B, from the player's assets (MM2_ETBL_L9CC8_XVLO); bound in fl_bind_tables. */
static const uint8_t *k_l9cc8_xvlo;
static const uint8_t k_l9cd0_xvhi[8] = {0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00};

void mm2_boss_step_l9cd8(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t phase;

    frame->zb2_step_timer--;
    if (frame->zb2_step_timer == 0u) {
        nmi->z05a9_obj_lo++;
        frame->zb2_step_timer = 0x1Cu;
    }

    phase = nmi->z05a9_obj_lo & 0x07u;
    frame->obj_yvel_lo_0660[1] = k_l9cb8_yvlo[phase];
    frame->obj_yvel_hi_0640[1] = k_l9cc0_yvhi[phase];
    frame->obj_xvel_lo_0620[1] = k_l9cc8_xvlo[phase];
    frame->obj_xvel_hi_0600[1] = k_l9cd0_xvhi[phase];

    frame->obj_flags_0420[1] = (nmi->z05a9_obj_lo & 0x08u) ? 0xC3u : 0x83u;
}

/* ---------------------------------------------------------------------------
 * LA209 ($A209, bank 0B): Compute absolute horizontal distance between
 * primary slot-0 and slot-1, update slot-1 facing direction.
 * Clears slot-1 bit6 (facing right). Computes A = x_hi[1] - x_hi[0].
 * If borrow (x_hi[1] < x_hi[0]): negate, set bit6 (slot-1 faces right).
 * z00_col_result = |x_hi[1] - x_hi[0]|.
 * ROM: lda $0421; and #$BF; sta $0421; sec; lda a:$0461; sbc $0460;
 *   sta $00; bcs done; [negate, set bit6]; done: rts
 * ---------------------------------------------------------------------------*/
void mm2_facing_dist_la209(MM2FrameState *frame)
{
    frame->obj_flags_0420[1] &= 0xBFu; /* clear bit6 */
    if (frame->obj_x_hi_0460[1] >= frame->obj_x_hi_0460[0]) {
        frame->z00_col_result = (uint8_t)(frame->obj_x_hi_0460[1]
                                         - frame->obj_x_hi_0460[0]);
    } else {
        frame->z00_col_result = (uint8_t)(frame->obj_x_hi_0460[0]
                                         - frame->obj_x_hi_0460[1]);
        frame->obj_flags_0420[1] |= 0x40u; /* set bit6: face right */
    }
}

/* ---------------------------------------------------------------------------
 * L9D46 ($9D46, bank 0B): Every 16 frames push track 0x2B. Fill
 * obj_pattern_0356[0..16] with 0x0F (if znmi_frame bit2 set) or 0x30.
 * ROM: lda $1C; and #$0F; bne L9D51; lda #$2B; jsr LC051;
 *   L9D51: ldx #$10; ldy #$0F; lda $1C; and #$04; bne L9D5D; ldy #$30;
 *   L9D5D: tya; L9D5E: sta $0356,x; dex; bpl L9D5E; rts
 * ---------------------------------------------------------------------------*/
void mm2_pattern_fill_l9d46(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t fill;
    int8_t  x;

    if ((nmi->znmi_frame & 0x0Fu) == 0u) {
        mm2_track_queue_push_lc051(frame, 0x2Bu);
    }
    fill = (nmi->znmi_frame & 0x04u) ? 0x0Fu : 0x30u;
    for (x = 16; x >= 0; x--) {
        /* $0356 is the LIVE palette.  Only nmi_palette_stream is uploaded, so
         * writing the frame shadow alone made the alien's death flash invisible
         * -- the room stayed dark through the whole cutscene. */
        frame->obj_pattern_0356[(uint8_t)x] = fill;
        nmi->pal_out_0356[(uint8_t)x]       = fill;
        nmi->nmi_palette_stream[(uint8_t)x] = fill;
    }
}

/* ============================================================================
 * Batch 3: Boss contact / update chain (2026-06-24)
 * ============================================================================*/

/* ---------------------------------------------------------------------------
 * LA52D ($A52D, bank 0B): Check if player is within boss hitbox range and
 * apply contact damage. Skips if stage transitioning ($2C==0), zbd_transition
 * nonzero, or player-blink flag nonzero. Computes abs(player_x-boss_x) and
 * abs(player_y-boss_y), compares to LD4E4[boss_screen_x] and LD584[boss_screen_x].
 * On hit: flip player facing opposite boss, call LD332 (knockback), set z01=1.
 * On death (hp → 0): clear z2c, clear hp, call LC10B (stage restart).
 *
 * ROM: lda #0→z01; lda $2C beq; lda $BD bne; lda $F9 bne;
 *   sec; lda $0460; sbc $0461; abs; ldy $06E1; cmp LD4E4,y; bcs skip;
 *   sec; lda $04A0; sbc $04A1; abs; cmp LD584,y; bcs skip;
 *   lda $4B bne; ldy $B3; sec; lda $06C0; sbc LA9B2,y; sta $06C0;
 *   beq LA578(die); bcs LA582(hit); LA578: jmp LC10B; LA582: flip+LD332+z01=1
 * ---------------------------------------------------------------------------*/

/* Proximity hitbox width table k_ld4e4_width[256] ($D4E4) and height table
 * k_ld584_height[256] ($D584) are defined above near mm2_hazard_check_le55a,
 * their first (fixed-bank) user. */

/* Boss contact damage per stage type (bank 0B $A9B2).  FOURTEEN entries, one
 * per $B3: 0..7 the robot masters, 8..$0D the Wily bosses.  $A9C0 is where the
 * Guts Tank's artwork table begins, so 14 is the whole of it -- and $B3 never
 * exceeds $0D (mm2_boss_stage_dispatch_l8003 uses the same bound).
 *
 * The port carried the first eight and indexed `$B3 & 7`, folding every Wily
 * boss onto a robot master's number:
 *
 *     $08 Mecha Dragon   ROM $1C   port $08
 *     $09 Picopico-kun   ROM $08   port $08   (& 7 happened to agree)
 *     $0A Guts Tank      ROM $04   port $08
 *     $0B Boobeam Trap   ROM $08   port $04
 *     $0C Wily Machine   ROM $0A   port $04
 *     $0D Alien          ROM $14   port $04
 *
 * so the whole castle was far more forgiving than the ROM.  This is what
 * fullPlay1's longsweep frontier at f193967 was: the player clips the Wily
 * Machine and the ROM goes $16 -> $0C where the port goes $16 -> $12. */
/* 14 B, from the player's assets (MM2_ETBL_LA9B2_DAMAGE); bound in fl_bind_tables. */
static const uint8_t *k_la9b2_damage;

void mm2_boss_contact_la52d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t abs_dx, abs_dy;
    uint8_t tbl_y;
    uint8_t new_hp;

    /* lda #0; sta $01 — z01 is a ZP scratch not modelled in frame struct; skipped */

    /* Gate checks */
    if (frame->z2c_stage_clear == 0u) return;
    if (frame->zbd_transition != 0u) return;
    if (frame->zf9_player_blink != 0u) return;

    /* X distance: abs(player_x_hi - boss_x_hi) */
    if (frame->obj_x_hi_0460[0] >= frame->obj_x_hi_0460[1]) {
        abs_dx = (uint8_t)(frame->obj_x_hi_0460[0] - frame->obj_x_hi_0460[1]);
    } else {
        abs_dx = (uint8_t)(frame->obj_x_hi_0460[1] - frame->obj_x_hi_0460[0]);
    }

    tbl_y = frame->obj_screen_x_06e0[1];  /* ldy $06E1 */
    if (abs_dx >= k_ld4e4_width[tbl_y]) return;

    /* Y distance: abs(player_y_hi - boss_y_hi) */
    if (frame->obj_y_hi_04a0[0] >= frame->obj_y_hi_04a0[1]) {
        abs_dy = (uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_y_hi_04a0[1]);
    } else {
        abs_dy = (uint8_t)(frame->obj_y_hi_04a0[1] - frame->obj_y_hi_04a0[0]);
    }
    if (abs_dy >= k_ld584_height[tbl_y]) return;   /* cmp LD584,y; bcs ... */

    /* Invincibility check */
    if (frame->z4b_blink_ctr != 0u) return;

    /* Apply damage.  $A56A: sec / lda $06C0 / sbc $A9B2,y / sta $06C0 /
     *                beq $A578 / bcs $A582
     * TWO branches reach the death path: BEQ (hp hit exactly 0) and the
     * FALL-THROUGH when BCS is not taken, i.e. carry clear -- the subtract
     * UNDERFLOWED because the blow was bigger than the remaining HP.  Testing
     * only `== 0` let a lethal hit wrap the HP instead of killing: fullPlay2
     * f180716 is $12 - $1C = $F6, so the port survived with 246 HP (a full bar
     * and effectively invincible) where the ROM dies. */
    {
        uint8_t dmg = (frame->zb3_stage_type < MM2_ETBL_LEN_LA9B2_DAMAGE)
                      ? k_la9b2_damage[frame->zb3_stage_type] : 0u;
        uint8_t old_hp = frame->obj_spawn_06c0[0];
        new_hp = (uint8_t)(old_hp - dmg);
        frame->obj_spawn_06c0[0] = new_hp;

        if (new_hp == 0u || old_hp < dmg) {
            /* LA578: player death */
            frame->z2c_stage_clear = 0x00u;
            frame->obj_spawn_06c0[0] = 0x00u;
            mm2_stage_restart_lc10b(frame, nmi, nmi_io, cbs);
            return;
        }
    }

    /* LA582: player hit but alive — flip player facing opposite boss, call knockback */
    frame->obj_flags_0420[0] = (frame->obj_flags_0420[0] & 0xBFu)
                              | ((frame->obj_flags_0420[1] & 0x40u) ^ 0x40u);
    mm2_hazard_respawn_init_ld332(frame, nmi);
    /* inc $01 (z01=1, not modelled in frame struct) */
}

/* ---------------------------------------------------------------------------
 * LA14F ($A14F, bank 0B): Boss update — save boss facing direction, call
 * LA52D (contact check), then call LA157 (boss position update).
 * Falls through to LA157 which is mm2_boss_move_la157.
 * ROM: lda $0421; sta $03; LA154: jsr LA52D; LA157: <boss move body>
 * ---------------------------------------------------------------------------*/
void mm2_boss_update_la14f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    uint8_t z03 = frame->obj_flags_0420[1];  /* lda $0421; sta $03 */
    frame->z03_xcol_result = z03;             /* ROM sta $03 — persists if the
                                               * caller's tick skips LA2D4 (hit
                                               * frame), so the walk still sees a
                                               * non-zero $03 and hops. */
    mm2_boss_contact_la52d(frame, nmi, nmi_io, cbs);  /* LA154: jsr LA52D */
    mm2_boss_move_la157(frame, z03);  /* LA157: boss position update */
}

/* ---------------------------------------------------------------------------
 * LA38C ($A38C, bank 0B): Compute facing direction from player X vs slot X,
 * then dispatch to mm2_aim_vel_la3a3. Speed (z_lo8:z_hi9) must be pre-loaded
 * by caller (in 6502 these are ZP $08:$09).
 * ROM: ldy #$40; sec; lda $0460; sbc $0460,x; sta $00; bcs LA3A3;
 *   eor #$FF; adc #$01; ldy #$00; sta $00; (fall into LA3A3)
 * ---------------------------------------------------------------------------*/
void mm2_aim_setup_la38c(MM2FrameState *frame, uint8_t slot,
                          uint8_t z_lo8, uint8_t z_hi9)
{
    uint8_t y_dir, z00, tgt_x;

    /* ROM `$0460,x` with x = slot: for a boss projectile the caller passes
     * slot = secondary_slot + $10, so $0460,x addresses $0470,n = the pool-B
     * X-hi array.  Resolve the target column from the correct pool. */
    tgt_x = (slot >= 16u) ? frame->obj_2_x_hi_0470[slot - 16u]
                          : frame->obj_x_hi_0460[slot];

    if (frame->obj_x_hi_0460[0] >= tgt_x) {
        /* player is at same X or right of slot → boss faces right */
        y_dir = 0x40u;
        z00   = (uint8_t)(frame->obj_x_hi_0460[0] - tgt_x);
    } else {
        /* player is left of slot → boss faces left */
        y_dir = 0x00u;
        z00   = (uint8_t)(tgt_x - frame->obj_x_hi_0460[0]);
    }
    mm2_aim_vel_la3a3(frame, slot, y_dir, z00, z_lo8, z_hi9);
}

/* ---------------------------------------------------------------------------
 * L8B74 ($8B74, bank 0B): Initialise boss slot 1 with type $65 and velocity
 * from ROM tables indexed by x_idx (0-3). Resets step timer to 1.
 * Also sets zb1_stage from table and copies flags[1] to state[1].
 * ROM: lda #$65; jsr LA10C; lda #$01; sta $B2;
 *   lda L8BA1,x→$0661; L8BA5,x→$0641; L8BA9,x→$0621; L8BAD,x→$0601;
 *   L8BB1,x→$B1; lda $0421; sta $04E1; rts
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l8ba1_yvlo[4] = {0xED,0xA8,0x00,0x00};
static const uint8_t k_l8ba5_yvhi[4] = {0x06,0x05,0x04,0x08};
static const uint8_t k_l8ba9_xvlo[4] = {0x00,0x00,0x00,0x20};
static const uint8_t k_l8bad_xvhi[4] = {0x00,0x00,0x00,0x02};
static const uint8_t k_l8bb1_stg[4]  = {0x03,0x03,0x03,0x04};

void mm2_boss_init_l8b74(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          uint8_t x_idx)
{
    mm2_boss_slot_init_la10c(frame, 0x65u);
    frame->zb2_step_timer         = 0x01u;
    frame->obj_yvel_lo_0660[1]    = k_l8ba1_yvlo[x_idx & 3u];
    frame->obj_yvel_hi_0640[1]    = k_l8ba5_yvhi[x_idx & 3u];
    frame->obj_xvel_lo_0620[1]    = k_l8ba9_xvlo[x_idx & 3u];
    frame->obj_xvel_hi_0600[1]    = k_l8bad_xvhi[x_idx & 3u];
    nmi->zb1_stage                = k_l8bb1_stg[x_idx & 3u];
    frame->obj_state_04e0[1]      = frame->obj_flags_0420[1];
}

/* ---------------------------------------------------------------------------
 * LA451 ($A451, bank 0B) — boss slot-1 position / velocity init from tables
 *
 * Indexed by frame->zb3_stage_type ($B3), loads 9 per-boss attributes into
 * slot-1 object arrays, then clears 6 object fields + 2 NMI counters +
 * zb2_step_timer, and sets nmi->zb1_stage = 1.
 *
 * ROM:
 *   ldx $B3
 *   lda $20; sta $0441            scroll-X high byte → boss X page
 *   lda LA4AF,x; sta $0421       boss flags
 *   lda LA4BD,x; sta $0461       boss X hi
 *   lda LA4CB,x; sta $04A1       boss Y hi
 *   lda LA4D9,x; sta $0401       boss object type
 *   lda LA4E7,x; sta $06E1       screen-X (display column)
 *   lda LA4F5,x; sta $0621       X velocity lo
 *   lda LA503,x; sta $0601       X velocity hi
 *   lda LA511,x; sta $0661       Y velocity lo
 *   lda LA51F,x; sta $0641       Y velocity hi
 *   lda #$00
 *   sta $04C1; sta $0481; sta $0681; sta $06A1
 *   sta $04E1; sta $06C1; sta $05A8; sta $05AA; sta $B2
 *   lda #$01; sta $B1; rts
 * ---------------------------------------------------------------------------*/
/* 14 B, from the player's assets (MM2_ETBL_LA4AF_FLAGS); bound in fl_bind_tables. */
static const uint8_t *k_la4af_flags;
/* 14 B, from the player's assets (MM2_ETBL_LA4BD_X_HI); bound in fl_bind_tables. */
static const uint8_t *k_la4bd_x_hi;
/* 14 B, from the player's assets (MM2_ETBL_LA4CB_Y_HI); bound in fl_bind_tables. */
static const uint8_t *k_la4cb_y_hi;
/* 14 B, from the player's assets (MM2_ETBL_LA4D9_TYPE); bound in fl_bind_tables. */
static const uint8_t *k_la4d9_type;
/* 14 B, from the player's assets (MM2_ETBL_LA4E7_SCR_X); bound in fl_bind_tables. */
static const uint8_t *k_la4e7_scr_x;
/* 14 B, from the player's assets (MM2_ETBL_LA4F5_XVEL_LO); bound in fl_bind_tables. */
static const uint8_t *k_la4f5_xvel_lo;
static const uint8_t k_la503_xvel_hi[14]= {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
static const uint8_t k_la511_yvel_lo[14]= {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
static const uint8_t k_la51f_yvel_hi[14]= {0xF8,0xF8,0xF8,0xF8,0xF8,0xF8,0xF8,0xF8,0x00,0x00,0x00,0x00,0x00,0x00};

void mm2_boss_spawn_la451(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t x = frame->zb3_stage_type;   /* ldx $B3 */

    frame->obj_x_page_0440[1]    = frame->z20_scroll_x_hi;     /* lda $20; sta $0441 */
    frame->obj_flags_0420[1]     = k_la4af_flags[x];           /* lda LA4AF,x; sta $0421 */
    frame->obj_x_hi_0460[1]      = k_la4bd_x_hi[x];            /* lda LA4BD,x; sta $0461 */
    frame->obj_y_hi_04a0[1]      = k_la4cb_y_hi[x];            /* lda LA4CB,x; sta $04A1 */
    frame->obj_type_0400[1]      = k_la4d9_type[x];            /* lda LA4D9,x; sta $0401 */
    frame->obj_screen_x_06e0[1]  = k_la4e7_scr_x[x];          /* lda LA4E7,x; sta $06E1 */
    frame->obj_xvel_lo_0620[1]   = k_la4f5_xvel_lo[x];        /* lda LA4F5,x; sta $0621 */
    frame->obj_xvel_hi_0600[1]   = k_la503_xvel_hi[x];        /* lda LA503,x; sta $0601 */
    frame->obj_yvel_lo_0660[1]   = k_la511_yvel_lo[x];        /* lda LA511,x; sta $0661 */
    frame->obj_yvel_hi_0640[1]   = k_la51f_yvel_hi[x];        /* lda LA51F,x; sta $0641 */

    /* lda #$00 / sta $04C1..$05AA,$B2 */
    frame->obj_y_lo_04c0[1]      = 0;  /* sta $04C1 */
    frame->obj_x_lo_0480[1]      = 0;  /* sta $0481 */
    frame->obj_draw_0680[1]      = 0;  /* sta $0681 */
    frame->obj_anim_06a0[1]      = 0;  /* sta $06A1 */
    frame->obj_state_04e0[1]     = 0;  /* sta $04E1 */
    frame->obj_spawn_06c0[1]     = 0;  /* sta $06C1 */
    nmi->z05a8_obj_bank           = 0;  /* sta $05A8 */
    nmi->z05aa_obj_dead           = 0;  /* sta $05AA */
    frame->zb2_step_timer         = 0;  /* sta $B2  */
    nmi->zb1_stage                = 1;  /* lda #$01; sta $B1 */
}

/* ---------------------------------------------------------------------------
 * LA359 ($A359, bank 0B) — init boss projectile in an already-chosen slot
 *
 * Calls the LD77C object-type initializer via callback, then copies boss
 * (slot 1) position into the destination slot's secondary-coord arrays.
 *
 * ROM (A = type_a, X = slot):
 *   jsr LD77C
 *   txa; tay                          Y = slot
 *   lda $0421; and #$40; ora $0430,y; sta $0430,y   copy facing bit
 *   lda $0481; sta $0490,y            boss X lo → slot secondary X lo
 *   lda $0461; sta $0470,y            boss X hi → slot secondary X hi
 *   lda $0441; sta $0450,y            boss X page → slot secondary X page
 *   lda $04C1; sta $04D0,y            boss Y lo → slot secondary Y lo
 *   lda $04A1; sta $04B0,y            boss Y hi → slot secondary Y hi
 *   clc; rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_shot_init_la359(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t type_a, uint8_t slot,
                               const MM2GameFrameCallbacks *cbs)
{
    /* jsr LD77C: fixed-bank object-type slot init */
    mm2_object_init_ld77c(frame, nmi, type_a, slot, cbs);

    /* copy facing bit from boss flags into new slot attr */
    frame->obj_hp_0430[slot] = (uint8_t)(
        (frame->obj_flags_0420[1] & 0x40u) | frame->obj_hp_0430[slot]);

    /* copy boss (slot 1) first-set position → new slot secondary-set position */
    frame->obj_2_x_lo_0490[slot]   = frame->obj_x_lo_0480[1];    /* $0481 → $0490,y */
    frame->obj_2_x_hi_0470[slot]   = frame->obj_x_hi_0460[1];    /* $0461 → $0470,y */
    frame->obj_2_x_page_0450[slot] = frame->obj_x_page_0440[1];  /* $0441 → $0450,y */
    frame->obj_2_y_lo_04d0[slot]   = frame->obj_y_lo_04c0[1];    /* $04C1 → $04D0,y */
    frame->obj_2_y_hi_04b0[slot]   = frame->obj_y_hi_04a0[1];    /* $04A1 → $04B0,y */

    /* LD77C wrote this projectile's launch velocity into the ROM set-B object
     * velocity fields ($0610/$0630/$0650/$0670) = the obj_hitbox_* aliases, and
     * the secondary stepper reads those directly (X=16+slot), so no shared-pool
     * mirror is needed. */
    /* clc: success (no carry to model in C) */
}

/* ---------------------------------------------------------------------------
 * LA352 ($A352, bank 0B) — find a free object slot then spawn a boss projectile
 *
 * Finds the first inactive object slot via LDA43, then delegates to LA359 to
 * initialise it.  Returns the assigned slot index, or 0xFF if no slot was
 * available (mirrors the carry-set / carry-clear ROM convention).
 *
 * ROM (A = type_a):
 *   pha               save type_a
 *   jsr LDA43         X = free slot (C=0) or no slot (C=1)
 *   bcs LA389         no slot: restore A, sec, rts
 *   pla               restore type_a
 *   [fall into LA359]
 * LA389: pla; sec; rts
 * ---------------------------------------------------------------------------*/
uint8_t mm2_boss_shot_spawn_la352(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t type_a,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t slot = lda43_find_free_slot(frame);  /* jsr LDA43 */
    if (slot == 0xFFu) return 0xFFu;              /* bcs → sec; rts */
    mm2_boss_shot_init_la359(frame, nmi, type_a, slot, cbs);
    return slot;                                  /* clc: success */
}

/* ---------------------------------------------------------------------------
 * LCC63 ($CC63, fixed bank) — bankswitched LCBA2 wrapper used by boss wall-
 * collision checks.
 *
 * ROM: JSR $CBA2 / LDA #$0B / JSR $C000 / RTS
 * In C: call mm2_hitbox_scan_lcba2 (LCBA2 portion), then if no hitbox match
 *       (result=0 or count=0), call mm2_wall_collision_lcbc3 with the boss
 *       coordinates.  The LDA #$0B / JSR $C000 re-bankswitch is transparent
 *       to the C model.
 *
 * Parameters z08, z09, z0a mirror the ZP scratch ($08/$09/$0A) that the ROM
 * sets up before calling LCC63; z0b is always 0 in the boss context.
 * Uses frame->collision_bank_16k for the LCBC3 tile-map probe (NULL=no hit).
 * ---------------------------------------------------------------------------*/
uint8_t mm2_hitbox_wallscan_lcc63(MM2FrameState *frame,
                                   uint8_t z08, uint8_t z09, uint8_t z0a)
{
    uint8_t r;
    if (frame == NULL) { return 0u; }

    /* LCBA2: entity-hitbox scan.
     * When z55_hitbox_count == 0 (common in boss battle), the loop
     * immediately falls through to LCBC3 returning 0. */
    r = mm2_hitbox_scan_lcba2_pg(frame, z08, z09, z0a);
    if (r != 0u) { return r; }

    /* LCBC3: tile-map wall collision. */
    return mm2_wall_collision_lcbc3(frame, z08, z09, z0a, 0u,
                                    frame->collision_bank_16k);
}

/* ---------------------------------------------------------------------------
 * LA59D ($A59D, bank 0B) — boss-adjacent secondary-slot hitbox scan with
 * boss-type attack dispatch.
 *
 * Scans slots 9 (or 8 per nmi->znmi_frame bit0), 7, 5, 3 in pairs (dex;dex).
 * For each active slot (bit7=1) with bit0 set in obj_flags_0420:
 *   Computes the proximity hitbox overlap between that slot and the boss
 *   (slot 1) using obj_hitbox_type_0590[x] * 32 + obj_screen_x_06e0[1] as
 *   an index into k_ld4e4_width and k_ld584_height.
 *   If X-distance < width AND Y-distance < height → collision.
 *
 * On first collision (zb4_boss_hit_timer == 0):
 *   Calls cbs->boss_attack_la59d (boss-type attack dispatch).
 *   The callback implements the per-boss animation/attack and should set
 *   z02_boss_hit=1 and increment zb4_boss_hit_timer.
 *   Returns: whatever the callback returns (carry-equivalent).
 * On zb4_boss_hit_timer != 0 (already processing): returns false (C=0).
 * On no collision found: z02_boss_hit=0, zb4_boss_hit_timer=0, returns false.
 *
 * ROM: LA59D–LA5EE (no-hit: clc rts); LA5EE–end (hit dispatch with jmp (L0008)).
 * ---------------------------------------------------------------------------*/
static bool mm2_boss_foreign_hit(MM2FrameState *f, MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs,
                                 const struct Mm1ForeignShot *shot);

bool mm2_boss_hitscan_la59d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs)
{
    int8_t x;
    uint8_t boss_x, boss_y, boss_scr;

    if (frame == NULL) { return false; }

    boss_x   = frame->obj_x_hi_0460[1];
    boss_y   = frame->obj_y_hi_04a0[1];
    boss_scr = frame->obj_screen_x_06e0[1];  /* $06E1 */

    /* ldx #$09; lda $1C; and #$01; bne LA5A6; dex */
    x = (int8_t)(((nmi != NULL) && (nmi->znmi_frame & 0x01u)) ? 9 : 8);

    for (; x >= 2; x -= 2) {
        uint8_t flags = frame->obj_flags_0420[(uint8_t)x];
        uint8_t tbl_y, abs_dx, abs_dy;

        /* lda $0420,x; bpl LA5DE (skip if inactive, bit7=0) */
        if (!(flags & 0x80u)) { continue; }
        /* and #$01; beq LA5DE (skip if bit0=0) */
        if (!(flags & 0x01u)) { continue; }

        /* ldy $0590,x; lda $D4DF,y = type*32; adc $06E1 = boss screen X; tay */
        tbl_y = (uint8_t)(frame->obj_hitbox_type_0590[(uint8_t)x] * 0x20u + boss_scr);

        /* sec; lda $0461; sbc $06E0,x; abs */
        if (boss_x >= frame->obj_screen_x_06e0[(uint8_t)x]) {
            abs_dx = (uint8_t)(boss_x - frame->obj_screen_x_06e0[(uint8_t)x]);
        } else {
            abs_dx = (uint8_t)(frame->obj_screen_x_06e0[(uint8_t)x] - boss_x);
        }
        /* cmp $D4E4,y; bcs LA5DE (no hit) */
        if (abs_dx >= k_ld4e4_width[tbl_y]) { continue; }

        /* sec; lda $04A1; sbc $04A0,x; abs */
        if (boss_y >= frame->obj_y_hi_04a0[(uint8_t)x]) {
            abs_dy = (uint8_t)(boss_y - frame->obj_y_hi_04a0[(uint8_t)x]);
        } else {
            abs_dy = (uint8_t)(frame->obj_y_hi_04a0[(uint8_t)x] - boss_y);
        }
        /* cmp $D584,y; bcc LA5EE (hit!) */
        if (abs_dy >= k_ld584_height[tbl_y]) {
            continue;
        }

        /* LA5EE: hit found */
        /* lda $B4; bne LA5EC (already processing).  ROM $02 is a shared scratch
         * that is not 1 on this path; clear the dedicated flag so a stale hit
         * from a prior frame cannot re-arm the boss immunity (z05a8). */
        if (frame->zb4_boss_hit_timer != 0u) {
            frame->z02_boss_hit = 0u;
            return false; /* clc */
        }

        /* Dispatch to boss-type attack handler via cbs->boss_attack_la59d */
        if (cbs != NULL && cbs->boss_attack_la59d != NULL) {
            return cbs->boss_attack_la59d(frame, nmi, cbs,
                                          frame->za9_sub_weapon_slot,
                                          (uint8_t)x,
                                          cbs->user);
        }
        /* No callback: behave as LA658 (clc; rts) */
        return false;
    }

    /* Port: Mega Man's MM1 weapon (M5); 0 parts in a stock run. */
    if (frame->mm1obj.fshot_n != 0u) {
        uint8_t i;
        for (i = 0u; i < frame->mm1obj.fshot_n; ++i) {
            const struct Mm1ForeignShot *sh = &frame->mm1obj.fshot[i];
            uint8_t tbl_y, abs_dx, abs_dy;
            if (frame->mm1obj.y[sh->slot] == 0xF8u) { continue; }
            tbl_y  = (uint8_t)(sh->htype * 0x20u + boss_scr);
            abs_dx = (boss_x >= sh->sx) ? (uint8_t)(boss_x - sh->sx) : (uint8_t)(sh->sx - boss_x);
            if (abs_dx >= k_ld4e4_width[tbl_y]) { continue; }
            abs_dy = (boss_y >= sh->y) ? (uint8_t)(boss_y - sh->y) : (uint8_t)(sh->y - boss_y);
            if (abs_dy >= k_ld584_height[tbl_y]) { continue; }
            if (frame->zb4_boss_hit_timer != 0u) {
                frame->z02_boss_hit = 0u;
                return false;
            }
            return mm2_boss_foreign_hit(frame, nmi, cbs, sh);
        }
    }

    /* No collision found: LA5DE path */
    /* ldx $2B; lda #$00; sta $B4; sta $02 */
    frame->zb4_boss_hit_timer = 0u;
    frame->z02_boss_hit       = 0u;
    return false;  /* clc */
}

/* ---------------------------------------------------------------------------
 * LA249 ($A249, bank 0B) — boss Y-axis wall collision check and snap.
 *
 * Probes in the Y direction of boss motion using two X corners (±z01).
 * Called as a common tail from LA2D4 and directly from some boss routines.
 *
 * ROM:
 *   lda #0; sta $0B
 *   lda $0641; php               save yvel sign
 *   bpl LA25C                    if non-negative (moving UP in NES coords)
 *     probe_y = y_hi + z02       (positive yvel = moves up, so probe above)
 *     jmp LA262
 *   LA25C: probe_y = y_hi - z02  (negative yvel = moves down, probe below)
 *   LA262: $0A = probe_y
 *   right probe: L0008=x_hi+z01, $09=page; jsr LCC63 → $02 via LA349
 *   left  probe: L0008=x_hi-z01, $09=page; jsr LCC63 → OR into $00
 *   beq LA2D2 → no collision (plp; rts)
 *   plp; bmi → moving down: snap y up (probe_y & ~$0F + $0F)
 *            → moving up: snap y down (probe_y & ~$0F); clr y_lo; bounce yvel
 * ---------------------------------------------------------------------------*/
void mm2_boss_y_wall_la249(MM2FrameState *frame, uint8_t z01, uint8_t z02)
{
    uint8_t yvel_hi, probe_y, x_hi, x_page, z09, z08, r1, r2, combined;

    if (frame == NULL) { return; }
    /* Every ROM caller stages the probe half-width with `sta $01` immediately
     * before the call (the three internal `jmp LA249` tail-jumps at $A32A/
     * $A342/$A346 re-enter with $01 already set, so passing it through is the
     * same value).  $01 is shared scratch, and LB720 later probes with whatever
     * is left in it -- so the write has to reach RAM, not just this frame. */
    frame->z01_hit_flag = z01;

    yvel_hi = frame->obj_yvel_hi_0640[1];  /* $0641 */
    x_hi    = frame->obj_x_hi_0460[1];     /* $0461 */
    x_page  = frame->obj_x_page_0440[1];   /* $0441 */

    /* ROM LA249: php (save N of yvel_hi); bpl LA25C.  Object Y moves via
     * `Y -= yvel`, so POSITIVE yvel = moving UP (Y shrinks) and NEGATIVE yvel
     * (bit7 set) = moving DOWN (Y grows).  The probe looks in the direction of
     * travel:
     *   yvel POSITIVE (bpl, moving up):   probe_y = y - z02  (sbc $02) — above
     *   yvel NEGATIVE (bmi, moving down): probe_y = y + z02  (adc $02) — below
     * A falling boss carries yvel_hi=0xF8 (negative), so it must probe BELOW
     * itself for the floor.  (The earlier port had the add/subtract swapped,
     * which made a downward-moving boss probe the ceiling and "land" instantly
     * at its spawn Y instead of dropping in.) */
    if (!(yvel_hi & 0x80u)) {
        /* moving up: probe above */
        probe_y = (uint8_t)(frame->obj_y_hi_04a0[1] - z02);
    } else {
        /* moving down: probe below (floor) */
        probe_y = (uint8_t)(frame->obj_y_hi_04a0[1] + z02);
    }
    /* $0A = probe_y */

    /* Right-corner probe: x + z01 */
    {
        uint16_t r16 = (uint16_t)x_hi + z01;
        z08 = (uint8_t)r16;
        z09 = (uint8_t)(x_page + (uint8_t)(r16 >> 8u));
    }
    r1 = mm2_hitbox_wallscan_lcc63(frame, z08, z09, probe_y);
    /* ldy $00; lda LA349,y; sta $02 */
    r1 = (r1 < 9u) ? k_lf150_solidity[r1] : 0u;

    /* Left-corner probe: x - z01 */
    {
        uint16_t l16 = (uint16_t)x_hi - z01;
        z08 = (uint8_t)l16;
        z09 = (uint8_t)(x_page - (uint8_t)((l16 >> 8u) & 1u));
    }
    r2 = mm2_hitbox_wallscan_lcc63(frame, z08, z09, probe_y);
    /* ldy $00; lda LA349,y; ora $02; sta $00 */
    r2 = (r2 < 9u) ? k_lf150_solidity[r2] : 0u;
    combined = r1 | r2;
    frame->z00_col_result = combined;  /* LA296: sta $00 (output read by callers) */

    /* beq LA2D2: no collision */
    if (combined == 0u) { return; }  /* plp; rts */

    /* Snap boss Y to the tile boundary, clear y_lo (ROM: plp; bmi LA2AA). */
    if (!(yvel_hi & 0x80u)) {
        /* was moving UP (positive yvel): hit ceiling.
         * ROM: lda $0A; and #$0F; eor #$0F; sec; adc $04A1
         *   => y_hi = y_hi + 0x10 - (probe_y & 0x0F). */
        frame->obj_y_hi_04a0[1] = (uint8_t)(frame->obj_y_hi_04a0[1]
                                            + 0x10u - (probe_y & 0x0Fu));
    } else {
        /* was moving DOWN (negative yvel): hit floor.
         * ROM LA2AA: lda $04A1; pha; lda $0A; and #$0F; sta $02; pla; sec; sbc $02
         *   => y_hi = y_hi - (probe_y & 0x0F). */
        frame->obj_y_hi_04a0[1] = (uint8_t)(frame->obj_y_hi_04a0[1]
                                            - (probe_y & 0x0Fu));
    }
    frame->obj_y_lo_04c0[1] = 0u;  /* sta $04C1 */

    /* If gravity flag (bit2 of boss flags): set settling yvel */
    if (frame->obj_flags_0420[1] & 0x04u) {
        frame->obj_yvel_lo_0660[1] = 0xC0u;  /* sta $0661 */
        frame->obj_yvel_hi_0640[1] = 0xFFu;  /* sta $0641 */
    }
    /* (plp discarded — flag only needed for snap direction, which we already used) */
}

/* ---------------------------------------------------------------------------
 * LA2D4 ($A2D4, bank 0B) — boss X-axis wall collision check + Y via LA249.
 *
 * Probes in boss's facing direction (bit6 of obj_flags_0420[1]):
 *   facing right: probe X = x_hi + z01
 *   facing left:  probe X = x_hi - z01
 * Calls LCC63 → if collision, snaps boss X to tile boundary.
 * Always falls through to LA249 for Y-axis check.
 *
 * ROM: LA2D4–LA302: facing-based X probe setup; LA302: jsr LCC63; LA349 lookup
 *      → if hit: adjust X; jmp LA249.  LA345 (no X hit): plp; jmp LA249.
 * ---------------------------------------------------------------------------*/
void mm2_boss_wall_check_la2d4(MM2FrameState *frame, uint8_t z01, uint8_t z02)
{
    uint8_t flags, probe_x_hi, x_hi, x_page, z08, z09, z0a, r, solid;
    bool facing_right;

    if (frame == NULL) { return; }
    /* `sta $01` at the ROM call sites -- see mm2_boss_y_wall_la249. */
    frame->z01_hit_flag = z01;

    x_hi    = frame->obj_x_hi_0460[1];   /* $0461 */
    x_page  = frame->obj_x_page_0440[1]; /* $0441 */
    flags   = frame->obj_flags_0420[1];  /* $0421 */
    z0a     = frame->obj_y_hi_04a0[1];   /* $0A = $04A1 */

    /* lda $0421; and #$40; php; beq LA2F5 (facing left) */
    facing_right = (flags & 0x40u) != 0u;

    if (facing_right) {
        /* sec; lda $0461; adc $01 — SEC carry-in makes this x + z01 + 1. */
        uint16_t r16 = (uint16_t)(((uint16_t)x_page << 8) | x_hi) + z01 + 1u;
        z08  = (uint8_t)r16;
        z09  = (uint8_t)(r16 >> 8u);
        probe_x_hi = z08;
    } else {
        /* clc; lda $0461; sbc $01 — CLC borrow makes this x - z01 - 1. */
        uint16_t l16 = (uint16_t)(((uint16_t)x_page << 8) | x_hi) - z01 - 1u;
        z08  = (uint8_t)l16;
        z09  = (uint8_t)(l16 >> 8u);
        probe_x_hi = z08;
    }

    r     = mm2_hitbox_wallscan_lcc63(frame, z08, z09, z0a);  /* jsr LCC63 */
    solid = (r < 9u) ? k_lf150_solidity[r] : 0u;

    /* ROM LA30C: `lda LA349,y; sta $03` — record the X-axis solidity so callers
     * (e.g. Flash Man state 2 at L899D) can test for a horizontal wall hit. */
    frame->z03_xcol_result = solid;

    if (solid != 0u) {
        /* X collision: align boss X to tile boundary */
        if (facing_right) {
            /* lda L0008; and #$0F; sta $00; sec; lda $0461; sbc $00 */
            uint8_t offs = probe_x_hi & 0x0Fu;
            uint16_t sx = (uint16_t)x_hi - offs;
            frame->obj_x_hi_0460[1]    = (uint8_t)sx;
            frame->obj_x_page_0440[1]  = (uint8_t)(x_page - (uint8_t)((sx >> 8u) & 1u));
        } else {
            /* lda L0008; and #$0F; eor #$0F; sec; adc $0461 */
            uint8_t offs = (uint8_t)((probe_x_hi & 0x0Fu) ^ 0x0Fu);
            uint16_t sx = (uint16_t)x_hi + offs + 1u;
            frame->obj_x_hi_0460[1]    = (uint8_t)sx;
            frame->obj_x_page_0440[1]  = (uint8_t)(x_page + (uint8_t)(sx >> 8u));
        }
    }
    /* plp discarded; always fall into LA249 for Y check */
    mm2_boss_y_wall_la249(frame, z01, z02);
}

/* ---------------------------------------------------------------------------
 * LA146 ($A146, bank 0B) — boss contact-check dispatch.
 *
 * ROM:
 *   jsr LA59D        scan secondary slots for boss-hit; dispatch attack handler
 *   bcc LA14F        if C=0 (typical) → call LA14F (boss contact + move)
 *   inc $05AA        if C=1 (attack handler flagged it) → increment dead latch
 *   rts
 *
 * LA14F is mm2_boss_update_la14f (already lifted, batch 3).
 * Returns: true if the attack handler returned C=1 (z05aa was incremented).
 *          false otherwise (boss moved normally).
 * ---------------------------------------------------------------------------*/
bool mm2_boss_contact_la146(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    bool carry;
    if (frame == NULL || nmi == NULL) { return false; }

    carry = mm2_boss_hitscan_la59d(frame, nmi, cbs);  /* jsr LA59D */
    if (!carry) {
        /* bcc LA14F: boss contact check + move */
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        return false;
    }
    /* carry set: attack handler signalled — increment z05aa */
    nmi->z05aa_obj_dead++;  /* inc $05AA */
    return true;
}

/* ---------------------------------------------------------------------------
 * L84D9 ($84D9, bank 0B) — boss contact-check tick (e.g., Cut Man variant 0).
 *
 * ROM:
 *   lda $05A8; beq L84E4       if z05a8 non-zero → boss already in contact mode
 *   jsr LA14F; jmp L84F2       call boss update (contact + move), done
 *   L84E4: jsr LA146           normal: scan hitbox + move
 *   lda $02; cmp #$01
 *   bne L84F2; lda #$12; sta $05A8   if new hit → set immune timer ($12)
 *   L84F2: rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_tick_l84d9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (nmi->z05a8_obj_bank != 0u) {
        /* already in contact/immune state → just update */
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        return;
    }
    /* normal path: hitbox scan + boss move */
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
    if (frame->z02_boss_hit == 1u) {
        nmi->z05a8_obj_bank = 0x12u;  /* set immune timer */
    }
}

/* ---------------------------------------------------------------------------
 * L8636 ($8636, bank 0B) — boss contact-check tick (e.g., Metal Man variant).
 *
 * ROM: identical pattern to L84D9 but just ends with rts (no jmp L84F2).
 * ---------------------------------------------------------------------------*/
void mm2_boss_tick_l8636(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        return;
    }
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
    if (frame->z02_boss_hit == 1u) {
        nmi->z05a8_obj_bank = 0x12u;
    }
}

/* ---------------------------------------------------------------------------
 * L8771 ($8771, bank 0B) — boss contact-check tick with X/Y wall clip.
 *
 * ROM:
 *   [same contact-check pattern as L8636]
 *   L878A: lda #$09; sta $01; lda #$0C; sta $02; jsr LA2D4; rts
 * Calls LA2D4 unconditionally (z01=9, z02=12).
 * ---------------------------------------------------------------------------*/
void mm2_boss_tick_l8771(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
    } else {
        mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
        if (frame->z02_boss_hit == 1u) {
            nmi->z05a8_obj_bank = 0x12u;
        }
    }
    mm2_boss_wall_check_la2d4(frame, 9u, 12u);  /* lda #$09 sta $01; lda #$0C sta $02; jsr LA2D4 */
}

/* ---------------------------------------------------------------------------
 * L890E ($890E, bank 0B) — boss contact-check tick with extended $02 handling.
 *
 * ROM:
 *   lda $05A8; beq L8919; jsr LA14F; jmp L894B
 *   L8919: jsr LA146; lda $02; beq L894B; cmp #$01; bne L892B
 *     .byte $A9; L8925: .byte $12; sta $05A8; bne L894B
 *   L892B: [z02>=2]: zero xvel, set yvel=$FF.C0, type=$57 (LA10C), $B1=4, $04E1=$3E
 *   L894B: rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_tick_l890e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        return;
    }
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
    if (frame->z02_boss_hit == 0u) { return; }
    if (frame->z02_boss_hit == 1u) {
        nmi->z05a8_obj_bank = 0x12u;  /* .byte $A9; L8925: .byte $12; sta $05A8 */
        return;
    }
    /* z02 >= 2: extended hit response */
    frame->obj_xvel_hi_0600[1]   = 0u;          /* sta $0601 */
    frame->obj_xvel_lo_0620[1]   = 0u;          /* sta $0621 */
    frame->obj_yvel_hi_0640[1]   = 0xFFu;       /* sta $0641 */
    frame->obj_yvel_lo_0660[1]   = 0xC0u;       /* sta $0661 */
    mm2_boss_slot_init_la10c(frame, 0x57u);      /* jsr LA10C */
    nmi->zb1_stage               = 4u;           /* sta $B1=4 */
    frame->obj_state_04e0[1]     = 0x3Eu;        /* sta $04E1 */
}

/* ---------------------------------------------------------------------------
 * L8AE4 ($8AE4, bank 0B) — boss contact-check tick with Y-directional result.
 *
 * ROM:
 *   [same contact-check as L84D9, but with early rts in immune path]
 *   L8AFE: lda #$08; sta $01; lda #$0C; sta $02
 *           lda $0641; php                  save yvel sign
 *           jsr LA2D4
 *           plp
 *           bpl L8B13   → moving up: lda #$00; rts
 *   L8B13:  lda #$00; rts
 *   [fall-through if moving down]: lda $00; rts
 *
 * Returns: 0 if boss moving up (or not applicable),
 *          wall-collision-type byte if moving down (from z00_col_result via LA249).
 * ---------------------------------------------------------------------------*/
uint8_t mm2_boss_tick_l8ae4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t yvel_hi;

    if (frame == NULL || nmi == NULL) { return 0u; }

    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        goto wall_check;
    }
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
    if (frame->z02_boss_hit == 1u) {
        nmi->z05a8_obj_bank = 0x12u;
        return 0x12u;   /* ROM 8AF8: LDA #$12; STA $05A8; RTS — returns A=$12
                         * (NON-ZERO), so a hit ENDS the current leap/action. */
    }

wall_check:
    /* lda $0641; php saved sign; jsr LA2D4 z01=8,z02=12; plp; bpl → 0 */
    yvel_hi = frame->obj_yvel_hi_0640[1];
    mm2_boss_wall_check_la2d4(frame, 8u, 12u);

    if (!(yvel_hi & 0x80u)) {
        /* bpl L8B13: was moving up (non-negative yvel) → return 0 */
        return 0u;
    }
    /* moving down: return z00_col_result (set by mm2_boss_y_wall_la249) */
    return frame->z00_col_result;
}

/* ===========================================================================
 * Batch 6: LA59D dispatch targets — per-boss-type attack handlers (bank 0B)
 *
 * These 9 functions are the jump targets of the jmp (L0008) dispatch in LA5EE.
 * They share common logic: look up a hit threshold from a per-boss table indexed
 * by $B3 (zb3_stage_type), then either:
 *   - Hit:    call LA929 (cond-ASL z00), queue track_enemy_hit, set z02=1,
 *             inc zb4, decrement $06C1 by z00; kill if $06C1→0 (return true).
 *   - Miss:   set velocities/state, queue track_enemy_immune, set z02=2 (or 1).
 *   - Immune: set $06C1=$1C, z02=0, lsr $0420,x; return false.
 *
 * Per-boss lookup tables (from ROM $A942-$A9B1):
 * ===========================================================================*/
/* 14 B, from the player's assets (MM2_ETBL_LA942); bound in fl_bind_tables. */
static const uint8_t *k_la942;
/* 14 B, from the player's assets (MM2_ETBL_LA950); bound in fl_bind_tables. */
static const uint8_t *k_la950;
/* 14 B, from the player's assets (MM2_ETBL_LA95E); bound in fl_bind_tables. */
static const uint8_t *k_la95e;
/* 14 B, from the player's assets (MM2_ETBL_LA96C); bound in fl_bind_tables. */
static const uint8_t *k_la96c;
/* LA97A-LA987: 14 contiguous bytes; first 6 labeled LA97A, next 8 at LA980 */
/* 14 B, from the player's assets (MM2_ETBL_LA97A); bound in fl_bind_tables. */
static const uint8_t *k_la97a;
/* 14 B, from the player's assets (MM2_ETBL_LA988); bound in fl_bind_tables. */
static const uint8_t *k_la988;
/* 14 B, from the player's assets (MM2_ETBL_LA996); bound in fl_bind_tables. */
static const uint8_t *k_la996;
/* 14 B, from the player's assets (MM2_ETBL_LA9A4); bound in fl_bind_tables. */
static const uint8_t *k_la9a4;

/*
 * Shared hit sequence (LA61B / LA696 / LA6E3 / LA73A / LA79E / LA7F5 / LA8CB / LA869):
 * 1. mm2_cond_asl_la929  — may double z00 if zcb_anim_phase==0
 * 2. queue track_enemy_hit ($2B) via audio_track_push
 * 3. z02=1, zb4++
 * 4. $06C1 -= z00; if result==0 → return true (kill, C=1)
 * 5. else zero obj_flags_0420[slot], return false (continue, C=0)
 *
 * NOTE: caller must set f->z00_col_result = threshold BEFORE calling.
 */
static bool la_boss_hit_core(MM2FrameState *f, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs);

static bool la_boss_hit_seq(MM2FrameState *f, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    if (la_boss_hit_core(f, nmi, cbs)) { return true; }
    /* bcs → continue: zero obj_flags_0420[slot] (common to all handlers) */
    f->obj_flags_0420[slot] = 0u;
    return false;   /* clc; rts */
}

/* Steps 1-4 of the shared hit sequence: true = the boss is killed.  (Port:
 * split out for Mega Man's MM1 weapons, which have no MM2 slot to clear.) */
static bool la_boss_hit_core(MM2FrameState *f, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs)
{
    uint8_t c, z, r;
    mm2_cond_asl_la929(f);
    if (cbs != NULL && cbs->audio_track_push != NULL) {
        cbs->audio_track_push(f, nmi, 0x2Bu, cbs->user); /* track_enemy_hit */
    }
    f->z02_boss_hit       = 1u;
    f->zb4_boss_hit_timer++;
    c = f->obj_spawn_06c0[1];   /* $06C1 */
    z = f->z00_col_result;      /* $00 after LA929 */
    r = (uint8_t)(c - z);
    f->obj_spawn_06c0[1]  = r;
    /* ROM LA632: beq LA636 (==0) then bcs LA658 (c>=z → continue); a borrow
     * (c<z, carry clear) FALLS THROUGH to the kill.  Testing only `r==0` let an
     * over-killing blow underflow $06C1 (e.g. 04-08=$FC), so the boss survived
     * at ~full HP instead of dying. */
    if (c <= z) {
        f->obj_spawn_06c0[1] = 0u;  /* LA636: lda #$00; sta $06C1 */
        return true;                 /* sec; rts — kill, C=1 */
    }
    return false;
}

static void la_queue_immune(MM2FrameState *f, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs, uint8_t z02_val);

/* Port (M5): a part of Mega Man's MM1 weapon (mm1obj.fshot) hit the MM2 boss.
 * Its threshold is the one the MM2 weapon it borrows would get (column bcol:
 * MM2 weapon 0-8, or M1COL_X2/X3 = 2x/3x the buster's, the 3x with Atomic
 * Fire's Heat Man immunity), through the same bit-3 gate, immune path and hit
 * sequence -- but no MM2 weapon slot to consume or deflect: a non-piercing
 * MM1 part is used up.  true = the boss is killed. */
static bool mm2_boss_foreign_hit(MM2FrameState *f, MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs,
                                 const struct Mm1ForeignShot *shot)
{
    uint8_t b3 = f->zb3_stage_type, v, threshold = 0u;
    bool kill;
    if (b3 >= 14u) { return false; }
    if ((f->obj_flags_0420[1] & 0x08u) == 0u) {
        switch (shot->bcol) {
        case 0u: threshold = k_la942[b3]; break;
        case 2u: threshold = k_la95e[b3]; break;
        case 3u: threshold = k_la96c[b3]; break;
        case 4u: threshold = k_la97a[b3]; break;
        case 5u: threshold = k_la988[b3]; break;
        case 7u: threshold = k_la9a4[b3]; break;
        case 8u: threshold = k_la996[b3]; break;
        case M1COL_X2:
            v = k_la942[b3];
            threshold = (v & 0x80u) ? v : (uint8_t)((v > 0x3Fu) ? 0x7Fu : v * 2u);
            break;
        case M1COL_X3:
            v = k_la942[b3];
            if (b3 == 0u) { v = 0x80u; }                 /* LA65A: Heat Man */
            threshold = (v & 0x80u) ? v : (uint8_t)((v > 0x2Au) ? 0x7Fu : v * 3u);
            break;
        default: break;
        }
    }
    if (threshold == 0u) {                               /* bounces off */
        la_queue_immune(f, nmi, cbs, 2u);
        if (!shot->pierce) { f->mm1obj.y[shot->slot] = 0xF8u; }
        return false;
    }
    if (threshold & 0x80u) {                             /* LA91B: immune */
        f->obj_spawn_06c0[1] = 0x1Cu;
        f->z02_boss_hit = 0u;
        if (!shot->pierce) { f->mm1obj.y[shot->slot] = 0xF8u; }
        return false;
    }
    f->z00_col_result = threshold;
    kill = la_boss_hit_core(f, nmi, cbs);
    if (!shot->pierce) { f->mm1obj.y[shot->slot] = 0xF8u; }
    return kill;
}

/* Shared immune path (LA91B): $06C1=$1C, z02=0, lsr $0420,x, return false */
static bool la91b_immune(MM2FrameState *f, uint8_t slot)
{
    f->obj_spawn_06c0[1]    = 0x1Cu;
    f->z02_boss_hit         = 0u;
    f->obj_flags_0420[slot] >>= 1u;  /* lsr $0420,x */
    return false;
}

/* Shared miss helper: queue track_enemy_immune, z02=2 */
static void la_queue_immune(MM2FrameState *f, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs, uint8_t z02_val)
{
    if (cbs != NULL && cbs->audio_track_push != NULL) {
        cbs->audio_track_push(f, nmi, 0x2Du, cbs->user); /* track_enemy_immune */
    }
    f->z02_boss_hit = z02_val;
}

/* ---------------------------------------------------------------------------
 * LA601 (dispatch index 0 = default weapon / Mega Buster, $A9==0): general
 * boss hit handler.  This is the code that falls through immediately after the
 * `jmp (L0008)` dispatch, so `$A9 == 0` (buster equipped) lands here — the
 * buster damages every boss whose LA942[$B3] threshold is a non-zero positive.
 *
 * ROM ($A601):
 *   lda $0421; and #$08; bne LA63D      boss "flash/deflect" flag bit3 → deflect
 *   ldy $B3; lda LA942,y; sta $00; beq LA63D   threshold 0 → deflect
 *   php; lsr $0420,x; plp                consume weapon; keep threshold's N flag
 *   bpl LA61B                            threshold bit7 clear → LA61B (hit)
 *   jmp LA91B                            threshold bit7 set  → immune
 * LA63D deflect: lda $0420,x; eor #$40; and #$FE; sta $0420,x
 *   lda #$05; sta $0640,x; sta $0600,x  bounce the shot up/right
 *   lda #$2D; jsr LC051; lda #$02; sta $02; clc; rts   (track_enemy_immune)
 *
 * NOTE: the previous port mis-traced the `php` as saving the N flag from the
 * dispatch `lda LA939,y` ($A6, negative) and hard-coded an always-immune path,
 * which made every primary boss invulnerable to the buster.
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la601(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t threshold;

    /* lda $0421; and #$08; bne LA63D */
    if ((f->obj_flags_0420[1] & 0x08u) == 0u) {
        /* ldy $B3; lda LA942,y; sta $00; beq LA63D */
        threshold = (f->zb3_stage_type < 14u) ? k_la942[f->zb3_stage_type] : 0u;
        f->z00_col_result = threshold;
        if (threshold != 0u) {
            /* php; lsr $0420,x; plp; bpl LA61B; jmp LA91B */
            f->obj_flags_0420[slot] >>= 1u;
            if (threshold & 0x80u) {
                return la91b_immune(f, slot);           /* jmp LA91B */
            }
            return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA61B */
        }
    }

    /* LA63D: deflect the shot (flip facing bit6, clear bit0, bounce vel 5). */
    f->obj_flags_0420[slot] = (uint8_t)((f->obj_flags_0420[slot] ^ 0x40u) & 0xFEu);
    f->obj_yvel_hi_0640[slot] = 0x05u;    /* sta $0640,x */
    f->obj_xvel_hi_0600[slot] = 0x05u;    /* sta $0600,x */
    la_queue_immune(f, nmi, cbs, 2u);      /* lda #$2D; jsr LC051; z02=2 */
    return false;                          /* LA658: clc; rts */
}

/* ---------------------------------------------------------------------------
 * LA65A (boss_type 1): B3-gated hit with LA950/LA942 threshold logic.
 *
 * ROM: lda $B3; cmp #$00; bne LA663; jmp LA91B  (B3==0 → immune)
 *      LA663: check $0421 bit3; ldy $B3; lda LA950,y (threshold from state)
 *        $04E0,x < 2: threshold = LA942[B3]
 *        $04E0,x == 2: threshold = LA942[B3] * 3
 *        $04E0,x > 2: threshold = LA950[B3]
 *      hit→LA696 (hit_seq + zero $0420,x); miss→LA6B8; immune→LA91B
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la65a(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, z, threshold, st;

    b3 = f->zb3_stage_type;
    if (b3 == 0u) { return la91b_immune(f, slot); }  /* jmp LA91B */

    /* LA663: lda $0421; and #$08; bne LA6B8 */
    if (f->obj_flags_0420[1] & 0x08u) { goto la6b8_miss; }

    z         = (b3 < 14u) ? k_la950[b3] : 0u;
    if (z == 0u) { goto la6b8_miss; }

    st        = f->obj_state_04e0[slot];
    if (st < 2u) {
        threshold = (b3 < 14u) ? k_la942[b3] : 0u;   /* LA68A */
    } else if (st == 2u) {
        /* LA67F: clc; lda LA942,y; asl; adc LA942,y → 3× */
        uint8_t v = (b3 < 14u) ? k_la942[b3] : 0u;
        threshold = (uint8_t)(v + v + v);
    } else {
        threshold = z;  /* LA950[B3] stays */
    }
    if (threshold == 0u) { goto la6b8_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }  /* jmp LA91B */

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA696 */

la6b8_miss: /* LA6B8: lda #$2D; jsr LC051; lda #$02; sta $02; lsr $0420,x */
    la_queue_immune(f, nmi, cbs, 2u);
    f->obj_flags_0420[slot] >>= 1u;
    return false;
}

/* ---------------------------------------------------------------------------
 * LA6CE (boss_type 2): bit3-gated hit with LA95E threshold.
 *
 * ROM: lda $0421; and #$08; bne LA705 (miss if bit3)
 *      ldy $B3; lda LA95E,y; sta $00; beq LA705; bpl LA6E3; jmp LA91B
 *      hit→LA6E3 (hit_seq); miss→LA705 (type=$3D, anim/draw=0, clear bit0 of flags)
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la6ce(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la705_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la95e[b3] : 0u;
    if (threshold == 0u) { goto la705_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA6E3 */

la705_miss: /* LA705: immune SFX, z02=2, clear bit0, type=$3D, anim/draw=0 */
    la_queue_immune(f, nmi, cbs, 2u);
    f->obj_flags_0420[slot] &= (uint8_t)~0x01u;
    f->obj_type_0400[slot]   = 0x3Du;
    f->obj_anim_06a0[slot]   = 0u;
    f->obj_draw_0680[slot]   = 0u;
    return false;
}

/* ---------------------------------------------------------------------------
 * LA725 (boss_type 3): bit3-gated hit with LA96C threshold.
 *
 * ROM: check bit3 → LA75C (miss); ldy $B3; lda LA96C,y; hit→LA73A; immune→LA91B
 *      miss LA75C: clear bits of $0420,x, type=$3B, zero many fields
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la725(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la75c_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la96c[b3] : 0u;
    if (threshold == 0u) { goto la75c_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA73A */

la75c_miss: /* LA75C: immune SFX, z02=2, clear bits, type=$3B, zero fields */
    la_queue_immune(f, nmi, cbs, 2u);
    f->obj_flags_0420[slot] &= 0xF2u;
    f->obj_type_0400[slot]   = 0x3Bu;
    f->obj_anim_06a0[slot]   = 0u;
    f->obj_draw_0680[slot]   = 0u;
    f->obj_state_04e0[slot]  = 0u;
    f->obj_spawn_06c0[slot]  = 0u;   /* $06C0,x */
    return false;
}

/* ---------------------------------------------------------------------------
 * LA789 (boss_type 4): bit3-gated hit with LA97A threshold.
 *
 * ROM: check bit3 → LA7C0 (miss); ldy $B3; lda LA97A,y; hit→LA79E; immune→LA91B
 *      miss LA7C0: zero velocities, $0640,x=4, $0420,x=$80, immune SFX, z02=2
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la789(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la7c0_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la97a[b3] : 0u;
    if (threshold == 0u) { goto la7c0_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA79E */

la7c0_miss: /* LA7C0: zero velocities, yvel_hi=4, flags=$80, immune SFX, z02=2 */
    f->obj_xvel_hi_0600[slot] = 0u;
    f->obj_xvel_lo_0620[slot] = 0u;
    f->obj_yvel_lo_0660[slot] = 0u;
    f->obj_yvel_hi_0640[slot] = 4u;
    f->obj_flags_0420[slot]   = 0x80u;
    la_queue_immune(f, nmi, cbs, 2u);
    return false;
}

/* ---------------------------------------------------------------------------
 * LA7E0 (boss_type 5): bit3-gated hit with LA988 threshold.
 *
 * ROM: check bit3 → LA817 (miss); ldy $B3; lda LA988,y; hit→LA7F5; immune→LA91B
 *      miss LA817: type=$3C, complex flag transform, zero vels, $0620,x=$C0,
 *                  $0640,x=4, immune SFX, z02=2, ldx $2B (no-op in C)
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la7e0(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la817_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la988[b3] : 0u;
    if (threshold == 0u) { goto la817_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA7F5 */

la817_miss: /* LA817 */
    f->obj_type_0400[slot]    = 0x3Cu;
    /* lda $0420,x; and #$C0; eor #$40; ora #$04 */
    f->obj_flags_0420[slot]   = (uint8_t)((f->obj_flags_0420[slot] & 0xC0u) ^ 0x40u) | 0x04u;
    f->obj_anim_06a0[slot]    = 0u;
    f->obj_draw_0680[slot]    = 0u;
    f->obj_xvel_hi_0600[slot] = 0u;
    f->obj_yvel_lo_0660[slot] = 0u;
    f->obj_xvel_lo_0620[slot] = 0xC0u;
    f->obj_yvel_hi_0640[slot] = 4u;
    la_queue_immune(f, nmi, cbs, 2u);
    /* ldx $2B: restores x to boss slot — no-op in C */
    return false;
}

/* ---------------------------------------------------------------------------
 * LA854 (boss_type 8): bit3-gated hit with LA996 threshold.
 *
 * ROM: check bit3 → LA88B (partial miss); ldy $B3; lda LA996,y; hit→LA869;
 *      immune→LA91B
 *      miss LA88B: if type==$2F or state==2: clc;rts (no effect);
 *                  else: anim=5, draw=0, spawn=$38, state++, immune SFX, z02=1
 * NOTE: dispatch table maps boss_type 8 to 0xA854, not 0xA91B.
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la854(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la88b_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la996[b3] : 0u;
    if (threshold == 0u) { goto la88b_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA869 */

la88b_miss: /* LA88B */
    /* if type==$2F or state==2: no effect (clc; rts) */
    if (f->obj_type_0400[slot] == 0x2Fu) { return false; }
    if (f->obj_state_04e0[slot] == 2u)   { return false; }
    f->obj_anim_06a0[slot]   = 5u;
    f->obj_draw_0680[slot]   = 0u;
    f->obj_spawn_06c0[slot]  = 0x38u;   /* $06C0,x */
    f->obj_state_04e0[slot]++;
    la_queue_immune(f, nmi, cbs, 1u);   /* z02=1 (partial hit indicator) */
    return false;
}

/* ---------------------------------------------------------------------------
 * LA8B6 (boss_type 7): bit3-gated hit with LA9A4 threshold.
 *
 * ROM: check bit3 → LA8ED (miss); ldy $B3; lda LA9A4,y; hit→LA8CB; immune→LA91B
 *      miss LA8ED: set velocities ($0640=3, $0660=$B2, $0600=1, $0620=$87),
 *                  $0420,x &= $F0, immune SFX, z02=2
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la8b6(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    uint8_t b3, threshold;

    if (f->obj_flags_0420[1] & 0x08u) { goto la8ed_miss; }
    b3        = f->zb3_stage_type;
    threshold = (b3 < 14u) ? k_la9a4[b3] : 0u;
    if (threshold == 0u) { goto la8ed_miss; }
    if (threshold & 0x80u) { return la91b_immune(f, slot); }

    f->z00_col_result = threshold;
    return la_boss_hit_seq(f, nmi, cbs, slot);  /* LA8CB */

la8ed_miss: /* LA8ED: set velocity for bouncing projectile */
    f->obj_yvel_hi_0640[slot] = 3u;
    f->obj_yvel_lo_0660[slot] = 0xB2u;
    f->obj_xvel_hi_0600[slot] = 1u;
    f->obj_xvel_lo_0620[slot] = 0x87u;
    f->obj_flags_0420[slot]  &= 0xF0u;
    la_queue_immune(f, nmi, cbs, 2u);
    return false;
}

/* ---------------------------------------------------------------------------
 * LA91B (boss_type 6): unconditional immune.
 *
 * ROM: lda #$1C; sta $06C1; lda #$00; sta $02; lsr $0420,x; clc; rts
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_la91b(MM2FrameState *f, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs, uint8_t slot)
{
    (void)nmi; (void)cbs;
    return la91b_immune(f, slot);
}
