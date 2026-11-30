/* mm2_player_engine.inc — player/arena physics + collision + state machine:
 * LCBA2 collision, arena probes, boss/player shared physics (vel/hitscan/yphys/
 * physics), arena scroll, stage_state_* + ladders + fire + state dispatch (L84EE).
 * Extracted from mm2_frame_loop.c. #included once; do not compile directly. */

/* LCBA2's no-hit path falls through to LCBC3 level geometry. */
static uint8_t s_lcba2_collision(const MM2FrameState *frame,
                                  uint8_t z08, uint8_t z09,
                                  uint8_t z0a, uint8_t z0b,
                                  const uint8_t *collision_bank_16k);

/* ── LD3E0 ($D3E0, fixed): secondary object initializer ─────────────────────
 * ROM tables LD44F–LD4CD: type / flags / X-offset / velocities / hitbox-type.
 * src_y = lookup table index (0–17); dst_x = destination slot (0–15).
 * Copies the secondary template into the dst_x slot and places it at the
 * boss position ± X offset based on boss facing direction (obj_flags_0420[0] bit6).
 * --------------------------------------------------------------------------*/
void mm2_spawn_secondary_ld3e0(MM2FrameState *frame, uint8_t src_y, uint8_t dst_x)
{
    /* ROM tables (18 entries each, inline). */
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld44f_type = fl_table(MM2_ETBL_LD44F_TYPE);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld461_flags = fl_table(MM2_ETBL_LD461_FLAGS);
    /* LD473 is a run of 18 bytes spanning LD473–LD484 inclusive. */
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld473_xoff = fl_table(MM2_ETBL_LD473_XOFF);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld485_xvel_lo = fl_table(MM2_ETBL_LD485_XVEL_LO);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld497_xvel_hi = fl_table(MM2_ETBL_LD497_XVEL_HI);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld4a9_yvel_lo = fl_table(MM2_ETBL_LD4A9_YVEL_LO);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld4bb_yvel_hi = fl_table(MM2_ETBL_LD4BB_YVEL_HI);
    /* 18 B, from the player's assets. */
    const uint8_t *k_ld4cd_hitbox = fl_table(MM2_ETBL_LD4CD_HITBOX);

    uint8_t facing_bit;
    uint8_t xoff;
    uint16_t x16;

    if (frame == NULL || src_y > 17u || dst_x > 15u) { return; }

    /* lda LD44F,y / sta $0400,x */
    frame->obj_type_0400[dst_x] = k_ld44f_type[src_y];

    /* lda $0420 / and #$40 / php / ora LD461,y / sta $0420,x / plp */
    facing_bit = frame->obj_flags_0420[0] & 0x40u;
    frame->obj_flags_0420[dst_x] = (uint8_t)(facing_bit | k_ld461_flags[src_y]);

    xoff = k_ld473_xoff[src_y];

    /* plp bne LD40A (facing right) */
    if (facing_bit != 0u) {
        /* LD40A: X += offset (facing right) */
        x16 = (uint16_t)frame->obj_x_hi_0460[0] + xoff;
        frame->obj_x_hi_0460[dst_x]   = (uint8_t)x16;
        frame->obj_x_page_0440[dst_x] = (uint8_t)(frame->obj_x_page_0440[0] + (uint8_t)(x16 >> 8u));
    } else {
        /* facing left: X -= offset */
        x16 = (uint16_t)frame->obj_x_hi_0460[0] - xoff;
        frame->obj_x_hi_0460[dst_x]   = (uint8_t)x16;
        frame->obj_x_page_0440[dst_x] = (uint8_t)(frame->obj_x_page_0440[0]
                                          - ((frame->obj_x_hi_0460[0] < xoff) ? 1u : 0u));
    }

    /* LD41C: copy Y and velocity/hitbox fields */
    frame->obj_y_hi_04a0[dst_x]    = frame->obj_y_hi_04a0[0];
    frame->obj_xvel_lo_0620[dst_x] = k_ld485_xvel_lo[src_y];
    frame->obj_xvel_hi_0600[dst_x] = k_ld497_xvel_hi[src_y];
    frame->obj_yvel_lo_0660[dst_x] = k_ld4a9_yvel_lo[src_y];
    frame->obj_yvel_hi_0640[dst_x] = k_ld4bb_yvel_hi[src_y];
    frame->obj_hitbox_type_0590[dst_x] = k_ld4cd_hitbox[src_y];
    frame->obj_anim_06a0[dst_x]    = 0u;
    frame->obj_draw_0680[dst_x]    = 0u;
    frame->obj_state_04e0[dst_x]   = 0u;
    frame->obj_spawn_06c0[dst_x]   = 0u;
}

/* ── L8A20 ($8A20, bank 0E): 3-probe Y-axis hitbox scanner ──────────────────
 * Probes 3 Y offsets relative to boss Y ($04A0/$F9) using the hitbox table.
 * probe_x / probe_x_page: X position for the probe (set by caller L8922).
 * Outputs: frame->z32_col0, z33_col1, z34_col2 (probe results 0..2),
 *          z37_boss_dir (2 = up if bit7 probe hits),
 *          z2c_stage_clear (may trigger stage restart via LC10B).
 * ROM tables: L8A7E y-offsets {$F4,$FC,$0B}, L8A81 page-offsets {$FF,$FF,$00},
 *             L8A75 result map {0,1,0,3,0,1,1,1,$81}.
 * --------------------------------------------------------------------------*/
void mm2_arena_probe_l8a20(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            uint8_t probe_x, uint8_t probe_x_page)
{
    /* L8A7E y-offsets (x=0..2): boss_y + {$F4, $FC, $0B} */
    static const uint8_t k_l8a7e_yoff[3] = {0xF4u, 0xFCu, 0x0Bu};
    /* L8A75 result map: index = probe result (0..8) */
    static const uint8_t k_l8a75[9] = {0x00u,0x01u,0x00u,0x03u,0x00u,0x01u,0x01u,0x01u,0x81u};

    uint8_t col[3];
    uint8_t acc;
    int8_t xi;

    if (frame == NULL || nmi == NULL) { return; }

    /* 3-probe loop: x=2..0 */
    for (xi = 2; xi >= 0; xi--) {
        uint16_t probe_y_sum = (uint16_t)frame->obj_y_hi_04a0[0] + k_l8a7e_yoff[xi];
        uint8_t probe_y = (uint8_t)probe_y_sum;
        /* ROM ADC chain: the carry from $04A0 + L8A7E[x] feeds the
         * following $F9 + L8A81[x] page calculation. */
        uint8_t probe_y_page = (uint8_t)(frame->zf9_player_blink
                                         + (xi < 2 ? 0xFFu : 0x00u)
                                         + (uint8_t)(probe_y_sum >> 8u));
        /* ROM L8A20 -> LCBA2: object hitboxes first, then LCBC3 tile geometry
         * when no hitbox matches. The old object-only scan made normal walls
         * invisible to L8922's horizontal player physics. */
        col[xi] = s_lcba2_collision(frame, probe_x, probe_x_page,
                                    probe_y, probe_y_page,
                                    frame->collision_bank_16k);
        /* store to z32,z33,z34 */
    }
    frame->z32_col0 = col[0];
    frame->z33_col1 = col[1];
    frame->z34_col2 = col[2];

    /* Accumulate z00 and handle special results */
    acc = 0u;
    for (xi = 2; xi >= 0; xi--) {
        uint8_t r = col[xi];
        uint8_t mapped = (r < 9u) ? k_l8a75[r] : 0u;
        if (mapped & 0x80u) {
            /* bit7 set → boss direction = 2 (moving up/ceiling) */
            frame->z37_boss_dir = 2u;
            /* bne L8A65 (always taken after sty $37) → continue */
        } else if (mapped == 0x03u) {
            /* stage-clear floor: check blink_ctr */
            if (frame->z4b_blink_ctr == 0u) {
                frame->z2c_stage_clear = 0u;
                mm2_stage_restart_lc10b(frame, nmi, nmi_io, cbs);
                return;
            }
        }
        acc |= mapped;
    }
    frame->z00_col_result = acc;
}

/* ── L8A84 ($8A84, bank 0E): 3-probe floor collision using LCBC3 ─────────────
 * Sets z30_grav_lo / z31_grav_hi (= z3b_phy_lo / z3c_phy_hi physics tables),
 * zfb_pace, z35_hit_flag, z39_floor_ctr;
 * optionally spawns type-$0E secondary via LD3E0 / LF159 on floor contact.
 * ROM tables: L8A6D {$40,$1E}, L8A6F {$00,$04}, L8A71 {$04,$05}, L8A73 {$DF,$80}.
 * --------------------------------------------------------------------------*/
void mm2_arena_floor_probe_l8a84(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2GameFrameCallbacks *cbs)
{
    static const uint8_t k_l8a6d_grav[2]   = {0x40u, 0x1Eu};  /* z30 */
    static const uint8_t k_l8a6f_fb[2]     = {0x00u, 0x04u};  /* zfb */
    static const uint8_t k_l8a71_phi[2]    = {0x04u, 0x05u};  /* z3c */
    static const uint8_t k_l8a73_plo[2]    = {0xDFu, 0x80u};  /* z3b */
    static const uint8_t k_l8a7e_yoff[3]   = {0xF4u, 0xFCu, 0x0Bu};
    static const uint8_t k_l8a81_poff[3]   = {0xFFu, 0xFFu, 0x00u};

    uint8_t boss_x    = frame->obj_x_hi_0460[0];
    uint8_t boss_xp   = frame->obj_x_page_0440[0];
    uint8_t col[3];
    int8_t  xi;
    int     tbl_x;    /* 0 = no floor hit, 1 = floor hit */
    uint8_t z01_shift;
    uint8_t z35;
    uint8_t pred_y;
    uint8_t pred_yb;
    uint8_t r;

    if (frame == NULL || nmi == NULL) { return; }

    /* 3-probe: probe Y = {F9:04A0} + {L8A81:L8A7E}[x] as a 16-bit add — the
     * ROM's chained ADC ($8A98/$8A9F) carries the low-byte overflow into the
     * page byte $0B. */
    for (xi = 2; xi >= 0; xi--) {
        uint16_t ysum    = (uint16_t)frame->obj_y_hi_04a0[0] + k_l8a7e_yoff[xi];
        uint8_t  probe_y = (uint8_t)ysum;
        uint8_t  probe_yb = (uint8_t)(frame->zf9_player_blink + k_l8a81_poff[xi]
                                      + (uint8_t)(ysum >> 8u));
        col[xi] = mm2_wall_collision_lcbc3(frame, boss_x, boss_xp,
                                            probe_y, probe_yb,
                                            frame->collision_bank_16k);
    }
    frame->z32_col0 = col[0];
    frame->z33_col1 = col[1];
    frame->z34_col2 = col[2];

    /* Decide floor-contact index: 0=no floor (land grav $40), 1=floor/water ($1E) */
    tbl_x = 0;

    /* $B1/$B3 ($8AB3): during a boss intro (zb1!=0) in the water stage (zb3==3
     * = Bubble Man) the ROM `BEQ $8AE8` jumps INTO the col1==4 body at INC $39,
     * so it FORCES the water-floor path (X=1 → grav $1E) regardless of col1 —
     * it just skips the upward-into-floor spawn block. The old port misread
     * this as "skip to the no-floor land table" and dropped buoyancy, so the
     * boss-gate entry fell at land speed. */
    {
        int water_floor   = 0;   /* run z39 tick + set tbl_x=1 (water/floor) */
        int skip_up_spawn = 0;    /* $B1/$B3 shortcut skips the up-into-floor spawn */
        /* The ROM's X register survives from `$8AB1: ldx #$00` all the way to
         * `$8AFE: stx $2B`, and the only thing that changes it in between is
         * `$8AD8: ldx #$0E` in the splash block -- LD3E0 indexes with X and
         * never writes it (no TAX/LDX/INX/DEX anywhere in $D3E0-$D44E).  $2B is
         * LF160's SOURCE slot, so it decides whose position the spawned bubble
         * inherits. */
        uint8_t x_reg = 0u;       /* $8AB1: ldx #$00 */

        if (mm2_zone_mm1_stage(frame) != 0u) {
            /* Port: MM1 water (Ice) is not MM2's: no buoyancy, no bubbles;
             * any of the three probes in it slows Mega Man to 3/4 time
             * (MM1 _tsa_ycoord's zrunning_type; mm2_stage_state_dispatch_l84ee). */
            if (col[0] == 4u || col[1] == 4u || col[2] == 4u) { frame->port_mm1_water = 1u; }
        } else if (nmi->zb1_stage != 0u && frame->zb3_stage_type == 0x03u) {
            water_floor   = 1;
            skip_up_spawn = 1;
        } else if (col[1] == 4u) {
            water_floor = 1;
        }

        if (water_floor) {
            if (!skip_up_spawn && frame->zfb_pace == 0u
                && (frame->obj_yvel_hi_0640[0] & 0x80u) != 0u) {
                /* Moving up into floor: push sound + spawn slot-$0E secondary */
                mm2_track_queue_push_lc051(frame, 0x3Bu);
                if ((frame->obj_flags_0420[14] & 0x80u) == 0u) {
                    x_reg = 14u;   /* $8AD8: ldx #$0E (survives the LD3E0 call) */
                    mm2_spawn_secondary_ld3e0(frame, 14u, 14u);
                    /* $8ADD: sec / lda $04AE / sbc #$04 / and #$F0 / sta $04AE
                     * -- snap the spawned object's Y DOWN to its tile row.
                     * $04AE is obj_y_hi_04a0[14]; this was writing
                     * obj_x_lo_0480[14] ($048E), which both left the Y
                     * unsnapped ($46 where the ROM has $40) AND scribbled a
                     * stale x_lo into the slot.  fullPlay2 f169013 is the
                     * spawn; the x_lo half surfaced 1500 frames later at
                     * f170725, where LC10B's death-spark spawn reuses slot $0E
                     * and never initialises $0480, so the spark inherited it. */
                    frame->obj_y_hi_04a0[14] =
                        (uint8_t)((frame->obj_y_hi_04a0[14] - 4u) & 0xF0u);
                }
            }
            /* inc $39; the z39 thresholds gate ONLY the periodic slot-$0E bubble
             * spawn — the water/floor physics index (tbl_x=1) is always set. */
            frame->z39_floor_ctr++;
            if (frame->z39_floor_ctr == 0x60u || frame->z39_floor_ctr >= 0x80u) {
                if (frame->z39_floor_ctr >= 0x80u) {
                    frame->z39_floor_ctr = 0u;
                }
                if (frame->zf9_player_blink == 0u) {
                    uint8_t sy;
                    /* $8AFE: stx $2B -- the LIVE X, not a constant.  It is 0 on
                     * 127 of the 128 spawns in fullDifficult, and $0E on the one
                     * frame where the splash block above and the $39 counter
                     * threshold coincide (f33759).  Hardcoding 0 made LF160
                     * source that bubble from poolA[0] -- Mega Man -- instead of
                     * slot $0E; x_hi/x_page happened to match because he was
                     * standing right there, so only x_lo ($B0 vs $00) and y_hi
                     * ($44 vs $40) gave it away. */
                    frame->z2b_spawn_timer = x_reg;
                    sy = mm2_spawn_obj_lf159(frame, nmi, 0x0Eu, cbs);
                    if (sy != 0xFFu) {
                        frame->obj_hp_0430[sy] &= 0xF0u;
                    }
                }
            }
            tbl_x = 1;
        }
    }

    /* L8B0F / L8B12: load physics table (x = tbl_x or tbl_x+1 after inx) */
    {
        int idx = tbl_x; /* 0 or 1 (after the ldx/inx) */
        /* When floor hit: L8B0F runs ldx #$00; inx → x=1. Else bne L8B12 with x=0. */
        /* Because of the bne L8B12 shortcut and L8B0F ldx/inx, idx ends up: */
        /* no-floor path: bne L8B12 → x stays 0 from earlier ldx #$00 → idx=0... but
         * after the probe loop the code does ldx #$00 (implicit) at the first check.
         * Actually: the non-floor path jumps to L8B12 with x=0 (ldx #$00 before L8ABD).
         * The floor path: L8B0F: ldx #$00; inx → x=1; falls to L8B12. */
        /* idx=0 means "no floor" physics, idx=1 means "floor" physics. */
        frame->z30_grav_lo  = k_l8a6d_grav[idx];
        frame->zfb_pace     = k_l8a6f_fb[idx];
        frame->z3c_phy_hi   = k_l8a71_phi[idx];
        frame->z3b_phy_lo   = k_l8a73_plo[idx];
    }

    /* Build z35_hit_flag from z32..z34: if z32[x] == 2, accumulate bit */
    z35 = 0u;
    z01_shift = 2u;
    for (xi = 2; xi >= 0; xi--) {
        if (col[xi] == 2u) {
            z35 |= z01_shift;
        }
        z01_shift = (uint8_t)(z01_shift << 1u);
    }

    /* 4th probe: predicted position ± $0C (using velocity-adjusted Y) */
    {
        uint8_t yvel_hi = frame->obj_yvel_hi_0640[0];
        /* Predicted Y = (y_hi:y_lo) - (yvel_hi:yvel_lo): the ROM's 16-bit
         * subtract (sec / sbc $0660 / sbc $0640).  Dropping the low-byte borrow
         * probed one tile-row too low and missed the ladder-top tile (fullPlay1
         * f108334 probed $2D instead of $2C), so the player never saw the top
         * and kept climbing while the ROM stepped off. */
        uint8_t lo_borrow = (frame->obj_y_lo_04c0[0]
                             < frame->obj_yvel_lo_0660[0]) ? 1u : 0u;
        uint8_t pred = (uint8_t)(frame->obj_y_hi_04a0[0] - yvel_hi - lo_borrow);

        /* The page byte ($0B) carries the borrow/carry of the +-$0C, and both
         * ROM branches reset the flag first (`sec` / `clc`), so it comes purely
         * from `pred +- $0C` -- not from a re-derivation off $04A0/$0640.  The
         * old expression dropped the ADC carry entirely on the rising branch and
         * used the wrong operands on the falling one: at fullPlay2 f133924
         * pred = $0B, so $0A = $FF and $0B = $F9 - 1 = $FF, and the probe hits a
         * solid tile ($00 = 2) that a page of $00 misses -- costing $35 its
         * bit 4 ($0E instead of $1E). */
        if (yvel_hi & 0x80u) {
            /* L8B5F (moving up): clc; adc #$0C; sta $0A; lda $F9; adc #$00 */
            unsigned t = (unsigned)pred + 0x0Cu;
            pred_y  = (uint8_t)t;
            pred_yb = (uint8_t)(frame->zf9_player_blink + (uint8_t)(t >> 8));
        } else {
            /* L8B53 (moving down): sec; sbc #$0C; sta $0A; lda $F9; sbc #$00 */
            uint8_t borrow = (pred < 0x0Cu) ? 1u : 0u;
            pred_y  = (uint8_t)(pred - 0x0Cu);
            pred_yb = (uint8_t)(frame->zf9_player_blink - borrow);
        }
        r = mm2_wall_collision_lcbc3(frame, boss_x, boss_xp, pred_y, pred_yb,
                                      frame->collision_bank_16k);
        if (r == 2u) {
            z35 |= (yvel_hi & 0x80u) ? 0x01u : 0x10u;
        }
    }
    frame->z35_hit_flag = z35;
}

/* ── LCBA2 ($CBA2, fixed): object-hitbox scan with LCBC3 fallthrough ────────
 * ROM: `ldy $55; LCBA4: dey; bmi LCBC3; ldx $56,y; ...match... ; bne LCBA4`.
 * Scans the active object hitboxes ($55 count / $56 base) against the probe
 * X ($08) / Y ($0A); on a match returns the hitbox size ($04F0,x).  When NO
 * hitbox matches (`bmi LCBC3`), control FALLS THROUGH to LCBC3, which reads
 * the level tile geometry from the bankswitched collision bank.  The C
 * This helper is used by arena floor/wall probes that must see level geometry. */
static uint8_t s_lcba2_collision(const MM2FrameState *frame,
                                  uint8_t z08, uint8_t z09,
                                  uint8_t z0a, uint8_t z0b,
                                  const uint8_t *collision_bank_16k)
{
    int8_t y;
    if (frame == NULL) { return 0u; }
    for (y = (int8_t)frame->z55_hitbox_count - 1; y >= 0; y--) {
        uint8_t x = frame->z56_hitbox_table[y]; /* ldx $56,y */
        if ((z08 & frame->obj_hitbox_mask_0610[x]) != frame->obj_hitbox_x_cmp_0650[x]) {
            continue;
        }
        /* Port (WIDE SPAWN): a block can be live a page from the probe. */
        if (frame->port_wide_spawn != 0u && frame->obj_2_x_page_0450[x & 15u] != z09) {
            continue;
        }
        if ((z0a & frame->obj_hitbox_x_ref_0630[x]) != frame->obj_hitbox_y_cmp_0670[x]) {
            continue;
        }
        return frame->obj_size_04f0[x];
    }
    /* bmi LCBC3: no hitbox matched -> level tile geometry.  The gauntlet's
     * port-added floor lives in there now, so that objects stand on it too. */
    return mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b,
                                     collision_bank_16k);
}

/* ── L8C6A ($8C6A, bank 0E): 2-probe X-axis LCBA2 hitbox scan ───────────────
 * Probes boss X ± 7 with input z0a/z0b as Y coordinates.
 * Outputs: z32_col0, z33_col1, z40_dispatch_flag, zaf_dispatch_aux,
 *          z4f_dispatch_lo, z50_dispatch_hi; may update z35_hit_flag, z37_boss_dir.
 * ROM tables: L8CED {$07,$F9}, L8CEF {$00,$FF}, L8CF1 {$01,$02,$80}.
 * --------------------------------------------------------------------------*/
void mm2_arena_hcol_l8c6a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            uint8_t z0a, uint8_t z0b)
{
    static const uint8_t k_l8ced_xoff[2] = {0x07u, 0xF9u};  /* L8CED: x=1=$07, x=0=$F9 */
    static const uint8_t k_l8cef_xpg[2]  = {0x00u, 0xFFu};  /* L8CEF: x-page carry add */
    static const uint8_t k_l8cf1[3]      = {0x01u, 0x02u, 0x80u};

    uint8_t col[2];
    int8_t xi;

    if (frame == NULL || nmi == NULL) { return; }

    /* 2-probe loop: x=1..0 (ROM L8C6E).  ROM computes both the probe X ($08)
     * and its page ($09, with carry from the low add) before calling LCBA2.
     *
     * The ROM's loop counter IS $01 ($8C6A `lda #$01/sta $01`, $8C8A `dec $01`,
     * `bpl $8C6E`), so it runs 1, 0 and EXITS HOLDING $FF.  $01 is shared
     * scratch and that residue outlives this routine: LB720 probes at `x +- $01`
     * without ever setting it (it stores $00 instead -- see mm2_object_handlers2
     * mm2_type5b_update_lb720), so on any frame where this loop is the last
     * writer the bubble probes 255px sideways.  Measured on fullPlay1 f23278.
     * Lifting the counter to a C local alone is behaviourally exact but drops
     * the residue, so mirror it. */
    frame->z01_hit_flag = 1u;
    for (xi = 1; xi >= 0; xi--) {
        uint16_t px16  = (uint16_t)frame->obj_x_hi_0460[0] + k_l8ced_xoff[xi];
        uint8_t  z08   = (uint8_t)px16;
        uint8_t  carry = (uint8_t)(px16 >> 8u);
        uint8_t  z09   = (uint8_t)(frame->obj_x_page_0440[0]
                                    + k_l8cef_xpg[xi] + carry);
        col[xi] = s_lcba2_collision(frame, z08, z09, z0a, z0b,
                                     frame->collision_bank_16k);
        frame->z01_hit_flag--;   /* $8C8A: dec $01 -> 1, 0, then $FF on exit */
    }
    frame->z32_col0 = col[0];
    frame->z33_col1 = col[1];

    frame->z40_dispatch_flag = 0u;

    /* Scan results for dispatch */
    for (xi = 1; xi >= 0; xi--) {
        uint8_t r = col[xi];
        if (r >= 5u && r < 8u) {
            /* r in [5,7]: dispatch type (r-5 = 0,1,2) */
            uint8_t dkey = k_l8cf1[r - 5u];
            frame->z40_dispatch_flag = dkey;
            if ((dkey & 0x80u) == 0u) {
                /* ROM: tay; lda $44,y; sta $AF.  $44=0 so $44+dkey reads
                 * $45 (dkey=1) or $46 (dkey=2) — the platform direction
                 * latch (bit6 = travel direction), NOT a palette value. */
                frame->zaf_dispatch_aux = (dkey == 1u)
                                            ? frame->z45_dir_toggle_a
                                            : frame->z46_dir_toggle_b;
                frame->z50_dispatch_hi = 1u;
                frame->z4f_dispatch_lo = 0u;
            }
            frame->z00_col_result = 1u;
            /* Update z35/z37 based on z35 */
            goto check_z35;
        }
        if (r == 3u) {
            /* stage-clear tile */
            if (frame->z4b_blink_ctr == 0u) {
                frame->z2c_stage_clear = 0u;
                mm2_stage_restart_lc10b(frame, nmi, nmi_io, cbs);
                return;
            }
        }
    }
    /* No dispatch result: combine col bits */
    frame->z00_col_result = (uint8_t)((col[0] | col[1]) & 0x01u);

check_z35:
    if (frame->z35_hit_flag == 0u) { return; }
    if (frame->z35_hit_flag == 1u) {
        /* L8CEA: CMP #$01 leaves A=$01, then STA $00. */
        frame->z00_col_result = 1u;
        return;
    }
    /* z35 >= 2: direction logic from joypad + blink */
    if ((frame->zf9_player_blink & 0x80u) == 0u) { return; }  /* bpl L8CEC */
    if ((frame->z23_joy1 & 0x30u) == 0u) { return; }
    frame->z37_boss_dir = 1u;
}

/* ── L880D ($880D, bank 0E): boss X velocity update ─────────────────────────
 * Reads L890C/L8917 velocity tables indexed by z2c_stage_clear;
 * modifies obj_xvel_hi_0600[0] / obj_xvel_lo_0620[0],
 *          z3e_dist_lo, z3f_dist_hi, z40_dispatch_flag, zaf_dispatch_aux,
 *          z4f_dispatch_lo, z50_dispatch_hi, z42_facing_latch.
 * z23: live joypad-1 byte (bits 7:6 used for direction check).
 * ROM tables: L890C (xvel_hi 8 entries), L8917 (xvel_lo 4 entries),
 *             L8909 (decel step 3 entries).
 * --------------------------------------------------------------------------*/
void mm2_boss_vel_l880d(MM2FrameState *frame, uint8_t z23)
{
    /* L890C: xvel_hi table indexed by z2c (0..10) */
    static const uint8_t k_l890c[11] = {
        0x00u,0x00u,0x00u,0x00u,0x00u,0x01u,0x01u,0x00u,
        0x00u,0x00u,0x00u
    };
    /* L8917: xvel_lo table indexed by z2c (0..10). ROM addresses `L8917,x`
     * with x = z2c up to 10, running past the 4 bytes at L8917 into the
     * adjacent L891B bytes ($20,$60,$50,$80,$00,$00,$00). The full contiguous
     * table is therefore 11 entries — the run (z2c=5) fraction is $60 and the
     * airborne (z2c=6) fraction is $50, giving the real walk/jump speeds
     * $01.60 (1.375 px/f) and $01.50 (1.3125 px/f). (A previous 4-entry copy
     * with a `phase<4` guard zeroed these fractions → movement was too slow.) */
    static const uint8_t k_l8917[11] = {
        0x00u,0x00u,0x90u,0x00u,0x20u,0x60u,0x50u,0x80u,
        0x00u,0x00u,0x00u
    };
    /* L8909: decel step table [0]=slow [1]=normal [2]=fast */
    static const uint8_t k_l8909[3] = {0x80u,0x02u,0x04u};

    uint8_t phase;
    uint8_t vel_hi, vel_lo;
    uint8_t step_idx;
    uint16_t dist16;

    if (frame == NULL) { return; }

    phase = (frame->z2c_stage_clear < 11u) ? frame->z2c_stage_clear : 10u;

    /* Set target velocity from table */
    vel_hi = k_l890c[phase];
    vel_lo = k_l8917[phase];
    frame->obj_xvel_hi_0600[0] = vel_hi;
    frame->obj_xvel_lo_0620[0] = vel_lo;

    /* z3D check: if z3d_load_anim==3 and phase!=6: zero velocity */
    if (frame->z3d_load_anim == 3u && phase != 6u) {
        frame->obj_xvel_lo_0620[0] = 0u;
        frame->obj_xvel_hi_0600[0] = 0u;
    }

    /* z40_dispatch_flag: bit7 set → ICE override path (ROM L883B) */
    if (frame->z40_dispatch_flag & 0x80u) {
        uint8_t flags_bit6 = frame->obj_flags_0420[0] & 0x40u;
        if (flags_bit6 != (frame->z42_facing_latch & 0x40u)) {
            /* direction reversed: bleed momentum via the decel ramp (L8844) */
            goto do_accel;
        }
        /* L8880: compare live velocity to the momentum buffer ($3E/$3F).
         * If velocity < buffer → decelerate (L8844); otherwise capture the
         * current velocity into the buffer so it persists (slippery ice). */
        {
            uint16_t vel16   = ((uint16_t)frame->obj_xvel_hi_0600[0] << 8u)
                                | frame->obj_xvel_lo_0620[0];
            uint16_t dist16b = ((uint16_t)frame->z3f_dist_hi << 8u)
                                | frame->z3e_dist_lo;
            if (vel16 < dist16b) { goto do_accel; }        /* bcc L8844 */
            frame->z3e_dist_lo = frame->obj_xvel_lo_0620[0]; /* $3E = $0620 */
            frame->z3f_dist_hi = frame->obj_xvel_hi_0600[0]; /* $3F = $0600 */
        }
        /* L8897: latch facing, then fall to the L889E dispatch tail */
        frame->z42_facing_latch = frame->obj_flags_0420[0] & 0x40u;
        goto finalize;
    }

    if ((frame->z3e_dist_lo | frame->z3f_dist_hi) == 0u) {
        goto finalize;   /* ROM L882F: beq L889E — apply platform carry */
    }

do_accel:
    {
        uint16_t neu;
        /* Determine decel step index (ROM L8844) */
        step_idx = 0u;
        if (phase != 6u) {
            step_idx = 1u;
            if ((z23 & 0xC0u) != 0u) { step_idx = 2u; }
        }

        /* ROM L8854: $3E:$3F -= L8909[step_idx] (16-bit, step in low byte). */
        dist16 = ((uint16_t)frame->z3f_dist_hi << 8u) | frame->z3e_dist_lo;
        neu = (uint16_t)(dist16 - (uint16_t)k_l8909[step_idx]);

        /* ROM decision after the subtract:
         *   bmi L886B   → new hi bit7 set (>= $8000) → clamp
         *   bne L8873   → new hi in $01..$7F → keep
         *   cpx #$80 / bcs L8873 → new hi == 0 and new lo >= $80 → keep
         *   else        → new < $0080 → clamp
         * Clamp iff (new & $8000) || new < $0080. */
        if ((neu & 0x8000u) != 0u || neu < 0x0080u) {
            /* L886B: zero the momentum buffer, then L8897: latch $42 to the
             * CURRENT facing before the L889E tail.  Skipping this latch is
             * why turning around on ice left $42 (movement direction) stuck on
             * the old heading — the player kept sliding the old way while
             * facing the new one ("walking backwards"). */
            frame->z3e_dist_lo = 0u;
            frame->z3f_dist_hi = 0u;
            frame->z42_facing_latch = frame->obj_flags_0420[0] & 0x40u;
            goto finalize;
        }
        /* L8873: keep the decremented momentum; mirror it into the live
         * velocity; jmp L889E (does NOT re-latch $42). */
        frame->z3e_dist_lo = (uint8_t)neu;
        frame->z3f_dist_hi = (uint8_t)(neu >> 8u);
        frame->obj_xvel_lo_0620[0] = (uint8_t)neu;
        frame->obj_xvel_hi_0600[0] = (uint8_t)(neu >> 8u);
        goto finalize;
    }

finalize:
    /* ROM L880D falls through to L889E: apply the moving-platform velocity
     * carry (or return early for ice / no-dispatch).  Shared with the
     * airborne state-6 call site. */
    mm2_dispatch_vel_l889e(frame, frame->z3e_dist_lo, frame->z3f_dist_hi,
                           &frame->z42_facing_latch);
}

/* ── L8CF4 ($8CF4, bank 0E): boss-platform hit-scan ─────────────────────────
 * Scans secondary-object slots (via $0160[x]) and boss segments ($05A0[x]).
 * Two Y gates: platform Y-center ($04B0/$04A2) >= $09 = OLD foot-Y
 * (z2e_obj_rel_x + $0C) AND platform top-Y ($0170/$05A3) <= $0A = NEW foot-Y
 * (z0a_probe_y, set by the L8B83 caller) — i.e. the feet crossed the surface
 * this frame.  On hit: snaps boss Y, sets z40_dispatch_flag=1, zaf/z4f/z50.
 * Returns true (carry=1) if a platform was found; false otherwise.
 * --------------------------------------------------------------------------*/
bool mm2_boss_hitscan_l8cf4(MM2FrameState *frame)
{
    uint8_t boss_screen_x;
    uint8_t probe_y;

    if (frame == NULL) { return false; }

    /* L0008 = $0460 - $1F (boss screen X) */
    boss_screen_x = (uint8_t)(frame->obj_x_hi_0460[0] - frame->z1f_scroll_x_lo);

    /* $09 = $2E + $0C (probe Y = old_boss_y + 12) */
    probe_y = (uint8_t)(frame->z2e_obj_rel_x + 0x0Cu);

    /* If za9 >= 9: scan boss segments first */
    if (frame->za9_sub_weapon_slot >= 9u && frame->za9_sub_weapon_slot <= 11u) {   /* (port: not 12+) */
        int8_t xi;
        for (xi = 2; xi >= 0; xi--) {
            if (frame->obj_boss_05a0[xi] != 0u) {
                /* Boss segment active: check collision */
                if (frame->zf9_player_blink != 0u) { continue; }
                {
                    uint8_t seg_sx = (uint8_t)(frame->obj_x_hi_0460[2 + xi] - frame->z1f_scroll_x_lo);
                    uint8_t dx;
                    if (seg_sx >= boss_screen_x) {
                        dx = (uint8_t)(seg_sx - boss_screen_x);
                    } else {
                        dx = (uint8_t)(boss_screen_x - seg_sx);
                    }
                    if (dx >= frame->obj_boss_05a0[xi]) { continue; }
                    /* Y check */
                    if (frame->obj_y_hi_04a0[2 + xi] < probe_y) { continue; }
                    /* ROM 8DAA: platform top-Y ($05A3,X) vs $0A = NEW foot-Y
                     * (obj_y_hi_04a0[0]+$0C set by L8B83), NOT the old $2E Y. */
                    if (frame->obj_boss_05a0[3 + xi] > frame->z0a_probe_y &&
                        frame->obj_boss_05a0[3 + xi] != frame->z0a_probe_y) { continue; }
                }
                /* Hit: check for type $3A special */
                if (frame->obj_type_0400[2 + xi] == 0x3Au) {
                    frame->obj_state_04e0[2 + xi] |= 0x80u;
                }
                /* Snap boss Y to segment top - $0C */
                frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_boss_05a0[3 + xi] - 0x0Cu);
                frame->zf9_player_blink = (uint8_t)(frame->zf9_player_blink
                                           - ((frame->obj_boss_05a0[3 + xi] < 0x0Cu) ? 1u : 0u));
                frame->obj_y_lo_04c0[0] = 0u;
                frame->obj_yvel_lo_0660[0] = 0u;
                frame->obj_yvel_hi_0640[0] = 0xFFu;
                frame->z40_dispatch_flag = 1u;
                frame->zaf_dispatch_aux  = frame->obj_flags_0420[2 + xi] & 0x40u;
                /* ROM 8DE6/8DEB read $0622,X/$0602,X = the segment's X velocity
                 * ($0620+2+xi / $0600+2+xi), applied to the player by L889E so
                 * he rides with a horizontally-moving platform.  In the C split-
                 * velocity model that velocity is obj_xvel_lo_0620/obj_xvel_hi_0600
                 * (NOT the $0610/$0630 hitbox-mask arrays). */
                frame->z4f_dispatch_lo   = frame->obj_xvel_lo_0620[2 + xi];
                frame->z50_dispatch_hi   = frame->obj_xvel_hi_0600[2 + xi];
                return true;
            }
        }
    }

    /* Scan secondary slots $0160[x] */
    {
        int8_t xi;
        for (xi = 15; xi >= 0; xi--) {
            uint8_t y_bound = frame->obj_0160[xi];
            if (y_bound == 0u) { continue; }
            if (frame->zf9_player_blink != 0u) { continue; }
            {
                uint8_t sec_sx = (uint8_t)(frame->obj_2_x_hi_0470[xi] - frame->z1f_scroll_x_lo);
                uint8_t dx;
                if (sec_sx >= boss_screen_x) {
                    dx = (uint8_t)(sec_sx - boss_screen_x);
                } else {
                    dx = (uint8_t)(boss_screen_x - sec_sx);
                }
                /* Port (WIDE SPAWN): a platform live a page away would
                 * alias onto Mega Man's column; measure it with the pages. */
                if (frame->port_wide_spawn != 0u) {
                    long d = ((long)frame->obj_2_x_page_0450[xi] * 256L + frame->obj_2_x_hi_0470[xi])
                           - ((long)frame->obj_x_page_0440[0] * 256L + frame->obj_x_hi_0460[0]);
                    if (d < 0L) { d = -d; }
                    dx = (uint8_t)(d > 0xFFL ? 0xFFu : (unsigned)d);
                }
                if (dx >= y_bound) { continue; }
                /* Y check */
                if (frame->obj_2_y_hi_04b0[xi] < probe_y) { continue; }
                /* ROM 8D43: platform top-Y ($0170,X) vs $0A = NEW foot-Y
                 * (obj_y_hi_04a0[0]+$0C set by L8B83), NOT the old $2E Y.
                 * Match window = feet crossed the surface this frame:
                 * platform_Y >= old_foot_Y ($09) && platform_top <= new_foot_Y. */
                if (frame->obj_0170[xi] > frame->z0a_probe_y &&
                    frame->obj_0170[xi] != frame->z0a_probe_y) { continue; }
            }
            /* type $13 check */
            if (frame->obj_2_type_0410[xi] == 0x13u) {
                frame->obj_size_04f0[xi]++;
            }
            /* Snap boss Y to secondary top - $0C */
            frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_0170[xi] - 0x0Cu);
            frame->zf9_player_blink = (uint8_t)(frame->zf9_player_blink
                                       - ((frame->obj_0170[xi] < 0x0Cu) ? 1u : 0u));
            frame->obj_y_lo_04c0[0]  = 0u;
            frame->obj_yvel_lo_0660[0] = 0u;
            frame->obj_yvel_hi_0640[0] = 0xFFu;
            frame->z40_dispatch_flag = 1u;
            frame->zaf_dispatch_aux  = frame->obj_hp_0430[xi] & 0x40u;
            /* ROM 8D7A/8D7F read $0630,X/$0610,X (x=0..15) = the secondary
             * object's X velocity ($0620+16 / $0600+16), applied to the player
             * by L889E so he rides with a horizontally-moving platform.  In the
             * C split-velocity model the secondary pool IS the physical hitbox
             * arrays ($0610=obj_hitbox_mask_0610, $0630=obj_hitbox_x_ref_0630);
             * the $13/$12/$3E handlers now seed velocity there (via v_*), and
             * LEEBA integrates it.  Reading the shared obj_xvel_* arrays gave a
             * zero carry, so Mega Man stood still while the platform slid out
             * from under him. */
            frame->z4f_dispatch_lo   = frame->obj_hitbox_x_ref_0630[xi];
            frame->z50_dispatch_hi   = frame->obj_hitbox_mask_0610[xi];
            return true;
        }
    }
    /* Port: MM1's Magnet Beam platforms (M5), while one is out (MM1's own gate,
     * zweapon_firing == $C7; 0 in a stock run).  _no_damage_collision 5:9634:
     * Mega Man lands when his feet (y + $0E) cross a beam's line this frame
     * within half-width (len & $7C)*2 + $10 of its centre, at the beam's y -
     * $10.  One-way; a beam does not carry him. */
    if (frame->mm1obj.wfiring == 0xC7u) {
        const Mm1ObjState *o = &frame->mm1obj;
        uint16_t me = (uint16_t)((frame->obj_x_page_0440[0] << 8) | frame->obj_x_hi_0460[0]);
        uint8_t old_feet = (uint8_t)(frame->z2e_obj_rel_x + 0x0Eu);   /* old y, as saved by L8B83 */
        uint8_t new_feet = (uint8_t)(frame->z0a_probe_y + 0x02u);     /* new y + $0C, + 2 */
        uint8_t k;
        for (k = 0u; k < 16u; ++k) {
            uint16_t bx, d;
            uint8_t hw;
            if (o->mtim[k] == 0u) { continue; }
            bx = (uint16_t)((o->mscr[k] << 8) | o->mx[k]);
            d  = (me >= bx) ? (uint16_t)(me - bx) : (uint16_t)(bx - me);
            hw = (uint8_t)(((o->mlen[k] & 0x7Cu) << 1) + 0x10u);
            if (d > hw) { continue; }
            if (!(o->my[k] > old_feet && o->my[k] <= new_feet)) { continue; }
            frame->obj_y_hi_04a0[0]   = (uint8_t)(o->my[k] - 0x10u);
            frame->obj_y_lo_04c0[0]   = 0u;
            frame->obj_yvel_lo_0660[0] = 0u;
            frame->obj_yvel_hi_0640[0] = 0xFFu;
            frame->z40_dispatch_flag = 1u;
            frame->zaf_dispatch_aux  = frame->obj_flags_0420[0] & 0x40u;
            frame->z4f_dispatch_lo   = 0u;
            frame->z50_dispatch_hi   = 0u;
            return true;
        }
    }
    /* Port: MM1's foot holders (M7; Guts's track platforms), the list the
     * MM1 object pass built (0 entries outside an MM1 stage).  The same
     * crossing test, half-width $14; the platform carries him along its
     * direction at its speed (MM1's zcurrent_foot_holder_flag).  Standing on
     * one, MM1 keeps his fall speed at $F4 (12 px a frame), so its
     * _no_damage_collision (feet + the speed past the platform's top)
     * holds him there every frame; MM2's landing leaves $FF, and the
     * crossing test caught him only after a 2-px drop: he bobbed a pixel,
     * airborne every other few frames, and a jump pressed then was lost
     * (the farm's route, Guts Man's lifts: tools/mm1_farmcheck.py).  So,
     * having stood on one last frame and not rising, a top within 12 px
     * below his feet holds him, as MM1's does. */
    if (frame->mm1obj.fh_n != 0u) {
        const Mm1ObjState *o = &frame->mm1obj;
        uint16_t me = (uint16_t)((frame->obj_x_page_0440[0] << 8) | frame->obj_x_hi_0460[0]);
        uint8_t old_feet = (uint8_t)(frame->z2e_obj_rel_x + 0x0Eu);
        uint8_t new_feet = (uint8_t)(frame->z0a_probe_y + 0x02u);
        uint8_t stood = frame->mm1obj.fh_stand;
        int k;
        frame->mm1obj.fh_stand = 0u;
        if (stood && new_feet >= old_feet && new_feet < (uint8_t)(old_feet + 0x0Cu)) {
            new_feet = (uint8_t)(old_feet + 0x0Cu);
        }
        for (k = (int)o->fh_n - 1; k >= 0; --k) {
            uint16_t bx = (uint16_t)((o->fh_screen[k] << 8) | o->fh_x[k]);
            uint16_t d  = (me >= bx) ? (uint16_t)(me - bx) : (uint16_t)(bx - me);
            if (d > 0x14u) { continue; }
            if (!(o->fh_y[k] > old_feet && o->fh_y[k] <= new_feet)) { continue; }
            frame->mm1obj.fh_stand = 1u;
            frame->obj_y_hi_04a0[0]   = (uint8_t)(o->fh_y[k] - 0x10u);
            frame->obj_y_lo_04c0[0]   = 0u;
            frame->obj_yvel_lo_0660[0] = 0u;
            frame->obj_yvel_hi_0640[0] = 0xFFu;
            frame->z40_dispatch_flag = 1u;
            frame->zaf_dispatch_aux  = o->fh_dir[k];
            frame->z4f_dispatch_lo   = o->fh_xsf;
            frame->z50_dispatch_hi   = o->fh_xs;
            return true;
        }
    } else {
        frame->mm1obj.fh_stand = 0u;
    }
    return false;
}

/* ── L8B83 ($8B83, bank 0E): boss Y physics with floor/ceiling ───────────────
 * Saves old boss Y to z2e_obj_rel_x (used by L8CF4 as probe Y base),
 * applies Y velocity, tests direction, calls L8C6A (wall) + L8CF4 (platform)
 * on ceiling, adjusts gravity via z30_grav_lo/z31_grav_hi and z3b/z3c.
 * --------------------------------------------------------------------------*/
void mm2_boss_yphys_l8b83(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs)
{
    uint8_t old_y, old_ylo;
    uint8_t yvel_hi;
    int moving_up;

    if (frame == NULL || nmi == NULL) { return; }

    /* Save old Y */
    old_y   = frame->obj_y_hi_04a0[0];
    old_ylo = frame->obj_y_lo_04c0[0];
    frame->z2e_obj_rel_x = old_y;  /* used by L8CF4 */
    frame->z2f_lock      = old_ylo;

    frame->z00_col_result = 0u;

    yvel_hi = frame->obj_yvel_hi_0640[0];
    moving_up = (yvel_hi & 0x80u) != 0u;

    if (moving_up) { frame->z00_col_result--; } /* dec $00 (sets $FF if moving up) */

    /* Apply Y velocity — ROM does a 24-bit subtract $F9:$04A0:$04C0 minus the
     * sign-extended velocity $00:$0640:$0660, where $00 = $FF when yvel_hi is
     * negative (the `dec $00` above) else $00.  The $F9 byte therefore gets
     * `sbc $00`, NOT merely `sbc #0`; subtracting $FF (= +1) cancels the borrow
     * out of the $04A0 sub so $F9 stays constant while standing/falling. */
    {
        uint8_t  sign   = moving_up ? 0xFFu : 0x00u;   /* $00 sign byte */
        uint16_t ylo16  = (uint16_t)frame->obj_y_lo_04c0[0]
                          - frame->obj_yvel_lo_0660[0];
        uint8_t  borrow;
        uint16_t yhi16;
        uint16_t f916;
        frame->obj_y_lo_04c0[0] = (uint8_t)ylo16;
        borrow = (uint8_t)((ylo16 >> 8u) & 1u);
        yhi16  = (uint16_t)frame->obj_y_hi_04a0[0]
                 - frame->obj_yvel_hi_0640[0] - borrow;
        frame->obj_y_hi_04a0[0] = (uint8_t)yhi16;
        borrow = (uint8_t)((yhi16 >> 8u) & 1u);
        f916 = (uint16_t)frame->zf9_player_blink - sign - borrow;
        frame->zf9_player_blink = (uint8_t)f916;
    }

    /* Direction check for z37 — ROM (L8B98 tail): the decision is made purely
     * from the NEW boss Y-hi position (X = new $04A0 after the subtract), NOT
     * from the velocity/move direction:
     *   cpx #$04 ; bcs L8BC6        -- Y_hi <  $04 → floor path, else ceiling
     *   [floor]  lda $2C; cmp #$09; beq +; cmp #$0A; bne L8BD2 ; z37=1
     *   L8BC6:   cpx #$E8 ; bcc L8BD2 ; lda $F9 ; bmi L8BD2 ; z37=3
     * i.e. floor (z37=1) only when Y_hi<$04 and z2c is 9/10; ceiling (z37=3)
     * only when Y_hi>=$E8 and $F9 is non-negative (bit7 clear, ROM `bpl`).
     * The previous C code wrongly gated these on `moving_up` and tested
     * `zf9 == 0` instead of `!(zf9 & 0x80)`, so it set z37 at the wrong times. */
    {
        uint8_t dy = frame->obj_y_hi_04a0[0];   /* X = new $04A0 */
        if (dy < 0x04u) {
            /* floor: only in ladder/climb states z2c 9/10 */
            if (frame->z2c_stage_clear == 9u || frame->z2c_stage_clear == 10u) {
                frame->z37_boss_dir = 1u;
            }
        } else if (dy >= 0xE8u && (frame->zf9_player_blink & 0x80u) == 0u) {
            /* ceiling: Y wrapped near top and $F9 non-negative (bpl) */
            frame->z37_boss_dir = 3u;
        }
    }

    if (!moving_up) {
        /* yvel_hi bit7 clear → Y decreasing → RISING (ROM L8BD2).
         * Probe overhead (Y - $0C); on a hit, snap Y down to the tile bottom. */
        uint8_t z0a = (uint8_t)(frame->obj_y_hi_04a0[0] - 0x0Cu);
        uint8_t z0b = (uint8_t)(frame->zf9_player_blink - ((frame->obj_y_hi_04a0[0] < 0x0Cu) ? 1u : 0u));
        mm2_arena_hcol_l8c6a(frame, nmi, nmi_io, cbs, z0a, z0b);
        if (frame->z00_col_result != 0u) {
            /* Ceiling hit: snap Y.  ROM: Y = Y + (($0A & $0F) ^ $0F) + 1. */
            frame->obj_y_lo_04c0[0] = 0u;
            {
                uint8_t nibble = (uint8_t)(z0a & 0x0Fu);
                uint8_t snapped = (uint8_t)(frame->obj_y_hi_04a0[0] + (0x0Fu ^ nibble) + 1u);
                frame->obj_y_hi_04a0[0] = snapped;
            }
            frame->obj_yvel_lo_0660[0] = 0u;
            frame->obj_yvel_hi_0640[0] = 0u;
        }
    } else {
        /* yvel_hi bit7 set → Y increasing → FALLING (ROM L8C28).
         * Probe the feet (Y + $0C); on a level-floor or platform hit, land. */
        uint8_t z0a = (uint8_t)(frame->obj_y_hi_04a0[0] + 0x0Cu);
        uint8_t z0b = (uint8_t)(frame->zf9_player_blink
                       + ((frame->obj_y_hi_04a0[0] > (uint8_t)(0xFFu - 0x0Cu)) ? 1u : 0u));
        bool carry_set;
        /* ROM 8C2E: $0A = new foot-Y; L8CF4 compares platform top-Y against it. */
        frame->z0a_probe_y = z0a;
        mm2_arena_hcol_l8c6a(frame, nmi, nmi_io, cbs, z0a, z0b);   /* jsr L8C6A */
        carry_set = mm2_boss_hitscan_l8cf4(frame);                 /* jsr L8CF4 */

        /* ROM order: `lda $00; bne L8C44` is tested BEFORE the carry. */
        if (frame->z00_col_result != 0u) {
            /* L8C44: level floor hit — snap Y up to the tile top and zero the
             * fall velocity.  ROM: Y = Y - ($0A & $0F); $F9 -= borrow. */
            uint8_t old_y = frame->obj_y_hi_04a0[0];
            uint8_t frac  = (uint8_t)(z0a & 0x0Fu);
            frame->obj_y_lo_04c0[0] = 0u;
            frame->obj_y_hi_04a0[0] = (uint8_t)(old_y - frac);
            frame->zf9_player_blink = (uint8_t)(frame->zf9_player_blink
                                       - ((old_y < frac) ? 1u : 0u));
            /* jmp L8BFE: zero velocity, then fall into gravity decel (L8C06). */
            frame->obj_yvel_lo_0660[0] = 0u;
            frame->obj_yvel_hi_0640[0] = 0u;
            goto apply_gravity;
        }
        if (carry_set) {
            /* L8C65: platform hit (L8CF4 already snapped Y) — force $00=1 and
             * RETURN without re-applying gravity. */
            frame->z00_col_result = 1u;
            return;
        }
        /* bcc L8C06: no contact — apply gravity. */
    }

apply_gravity:
    /* Apply gravity decel: vel -= z3b/z3c (phy tables loaded by L8A84) */
    {
        uint16_t vel16 = ((uint16_t)frame->obj_yvel_hi_0640[0] << 8u)
                          | frame->obj_yvel_lo_0660[0];
        uint16_t grav16 = ((uint16_t)frame->z30_grav_lo);  /* z30 = grav lo byte (hi=0) */
        vel16 = (uint16_t)(vel16 - grav16);
        frame->obj_yvel_lo_0660[0] = (uint8_t)vel16;
        frame->obj_yvel_hi_0640[0] = (uint8_t)(vel16 >> 8u);
        /* Clamp to max upward velocity $F4xx */
        if ((int8_t)frame->obj_yvel_hi_0640[0] < (int8_t)0xF4u) {
            if (frame->zf9_player_blink == 0u) {  /* bcs path: if page==0 */
                frame->obj_yvel_lo_0660[0] = 0u;
                frame->obj_yvel_hi_0640[0] = 0xF4u;
            }
        }
    }
}

/* ── L8922 ($8922, bank 0E): boss/player movement and physics dispatch ────────
 * Saves old boss X, updates X via velocity, calls L8A20 for hitbox probe;
 * decides scroll direction and calls L8DF5 (right) or L8E65 (left) + L8A84.
 * Also handles right-boundary and left-boundary stops.
 * --------------------------------------------------------------------------*/
void mm2_boss_physics_l8922(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs,
                              const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    uint8_t old_x_page, old_x_hi;
    uint8_t new_x_hi;
    uint8_t probe_x, probe_xp;
    uint16_t x16;

    if (frame == NULL || nmi == NULL) { return; }

    /* $8922: ldx $0440 / stx $2D / ldy $0460 / sty $2E / lda $0480 / sta $2F
     * -- the ROM parks the player's PRE-MOVE X in zero page, not just in
     * registers.  Usually invisible, because L925B's dispatch loop overwrites
     * $2D/$2E straight afterwards; but on a frame with no active secondary
     * object nothing rewrites $2E, and the ROM's value survives to the end of
     * the frame (fullPlay2 f170725, the death frame: $2E = $A8). */
    old_x_page = frame->obj_x_page_0440[0];
    old_x_hi   = frame->obj_x_hi_0460[0];
    frame->z2d_player_rel_x = old_x_page;
    frame->z2e_obj_rel_x    = old_x_hi;
    frame->z2f_lock         = frame->obj_x_lo_0480[0];

    frame->z00_col_result = 0u;

    if ((frame->z42_facing_latch & 0x40u) != 0u) {
        /* Facing right */
        /* Check right boundary: if page == z15 AND x_hi >= $EC: stop */
        if (old_x_page == frame->z15_arena_right_bound && old_x_hi >= 0xECu) {
            frame->z37_boss_dir = 2u;
            goto do_scroll_right;
        }

        /* Advance X position right */
        x16 = (uint16_t)frame->obj_x_lo_0480[0] + frame->obj_xvel_lo_0620[0];
        frame->obj_x_lo_0480[0] = (uint8_t)x16;
        x16 = (uint16_t)frame->obj_x_hi_0460[0] + frame->obj_xvel_hi_0600[0]
               + (uint8_t)(x16 >> 8u);
        frame->obj_x_hi_0460[0]   = (uint8_t)x16;
        frame->obj_x_page_0440[0] = (uint8_t)(old_x_page + (uint8_t)(x16 >> 8u));

        /* Probe X = new boss X + 8 */
        probe_x  = (uint8_t)(frame->obj_x_hi_0460[0] + 8u);
        probe_xp = (uint8_t)(frame->obj_x_page_0440[0]
                              + ((frame->obj_x_hi_0460[0] > (uint8_t)(0xFFu - 8u)) ? 1u : 0u));
        mm2_arena_probe_l8a20(frame, nmi, nmi_io, cbs, probe_x, probe_xp);

        if (frame->z00_col_result != 0u) {
            /* Hitbox hit: snap X back */
            frame->obj_x_lo_0480[0] = 0u;
            new_x_hi = frame->obj_x_hi_0460[0];
            {
                uint8_t correction = (uint8_t)(probe_x & 0x0Fu);
                frame->obj_x_hi_0460[0] = (uint8_t)(new_x_hi - correction);
                frame->obj_x_page_0440[0] = (uint8_t)(frame->obj_x_page_0440[0]
                                             - (new_x_hi < correction ? 1u : 0u));
            }

            /* Scroll direction follows the SIGN of the real displacement
             * (ROM L8997: `sec; lda $0460; sbc $2E; bpl L8A12(right); else
             * abs; jmp L8A19(left)`).  After a wall snap-back new_x <= old_x,
             * so this yields scroll-left; a free advance yields scroll-right. */
            {
                int8_t diff = (int8_t)(uint8_t)(frame->obj_x_hi_0460[0] - old_x_hi);
                if (diff >= 0) {
                    frame->z00_col_result = (uint8_t)diff;
                    goto do_scroll_right;
                }
                frame->z00_col_result = (uint8_t)(-diff);
                goto do_scroll_left;
            }
        }

        /* No collision: scroll direction follows the displacement sign
         * (ROM: converges on L8997 → new_x - old_x >= 0 → L8A12 scroll right). */
        {
            int8_t diff = (int8_t)(uint8_t)(frame->obj_x_hi_0460[0] - old_x_hi);
            if (diff >= 0) {
                frame->z00_col_result = (uint8_t)diff;
                goto do_scroll_right;
            }
            frame->z00_col_result = (uint8_t)(-diff);
            goto do_scroll_left;
        }
    } else {
        /* Facing left */
        /* Left boundary check */
        /* Port: MM1 stops Mega Man at x $10, not $14 (objects_toward.asm
         * @is_megaman): Wily 4's teleporters stand in the doorway at $08. */
        if (old_x_page == frame->z14_arena_left_bound &&
            old_x_hi < ((mm2_zone_mm1_stage(frame) != 0u) ? 0x11u : 0x14u)) {
            goto do_scroll_left_noMove;
        }

        /* Retreat X position left: 24-bit subtract page:hi:lo -= 0:vel_hi:vel_lo
         * (ROM L89B6 `sec; lda $0480; sbc $0620; ... sbc $0600; ... sbc #$00`).
         * The previous C form computed the lo→hi borrow AFTER overwriting
         * obj_x_lo_0480[0], so the borrow test was `(uint8_t)x16 > (uint8_t)x16`
         * = always false: the fractional borrow was dropped and walking LEFT
         * lost 1 px whenever xvel_lo != 0 (e.g. run speed $01.60 → moved only
         * $00.60 = 0.375 px/f instead of 1.375 px/f). */
        {
            uint32_t world = ((uint32_t)frame->obj_x_page_0440[0] << 16)
                           | ((uint32_t)frame->obj_x_hi_0460[0]   << 8)
                           |  (uint32_t)frame->obj_x_lo_0480[0];
            uint32_t vel   = ((uint32_t)frame->obj_xvel_hi_0600[0] << 8)
                           |  (uint32_t)frame->obj_xvel_lo_0620[0];
            world = (world - vel) & 0x00FFFFFFu;
            frame->obj_x_lo_0480[0]   = (uint8_t)world;
            frame->obj_x_hi_0460[0]   = (uint8_t)(world >> 8u);
            frame->obj_x_page_0440[0] = (uint8_t)(world >> 16u);
        }

        /* Probe X = new boss X - 8 */
        probe_x  = (uint8_t)(frame->obj_x_hi_0460[0] - 8u);
        probe_xp = (uint8_t)(frame->obj_x_page_0440[0]
                              - ((frame->obj_x_hi_0460[0] < 8u) ? 1u : 0u));
        mm2_arena_probe_l8a20(frame, nmi, nmi_io, cbs, probe_x, probe_xp);

        if (frame->z00_col_result != 0u) {
            /* Snap X forward */
            frame->obj_x_lo_0480[0] = 0u;
            {
                uint8_t  nibble = probe_x & 0x0Fu;
                /* ROM L89DA: sec; adc $0460 → x_hi + (nibble^$0F) + 1, then
                 * `lda $0440; adc #$00` propagates the add's carry-out into the
                 * page (NOT a `x_hi < nibble` test, which spuriously borrowed a
                 * page when the tile-aligned snap did not overflow). */
                uint16_t sum = (uint16_t)frame->obj_x_hi_0460[0]
                             + (uint8_t)(nibble ^ 0x0Fu) + 1u;
                frame->obj_x_hi_0460[0]   = (uint8_t)sum;
                frame->obj_x_page_0440[0] = (uint8_t)(frame->obj_x_page_0440[0]
                                             + (uint8_t)(sum >> 8u));
            }
        }

        /* Scroll direction follows displacement sign (ROM L8A01:
         * `sec; lda $2E; sbc $0460; bpl L8A19(left); else abs; L8A12(right)`).
         * Moving left (new_x < old_x) → scroll left; a wall snap-forward that
         * pushes new_x past old_x → scroll right. */
        {
            int8_t diff = (int8_t)(uint8_t)(old_x_hi - frame->obj_x_hi_0460[0]);
            if (diff >= 0) {
                frame->z00_col_result = (uint8_t)diff;
                goto do_scroll_left;
            }
            frame->z00_col_result = (uint8_t)(-diff);
            goto do_scroll_right;
        }
    }

do_scroll_right:
    mm2_arena_scroll_right_l8df5(frame, nmi, zone_bank_16k, zone_bank_len);
    mm2_arena_floor_probe_l8a84(frame, nmi, cbs);
    return;

do_scroll_left:
    mm2_arena_scroll_left_l8e65(frame, nmi, zone_bank_16k, zone_bank_len);
    mm2_arena_floor_probe_l8a84(frame, nmi, cbs);
    return;

do_scroll_left_noMove:
    mm2_arena_scroll_left_l8e65(frame, nmi, zone_bank_16k, zone_bank_len);
    mm2_arena_floor_probe_l8a84(frame, nmi, cbs);
}

/* ── L8DF5 ($8DF5, bank 0E): advance scroll camera right ─────────────────────
 * Guard: if (boss_x - scroll_x_lo) < $80, return immediately.
 * Advances z1f_scroll_x_lo by z00_col_result pixels, clamping at z15_arena_right_bound.
 * Emits nametable columns via LC96B using z16/z17 tile pointers.
 * --------------------------------------------------------------------------*/
void mm2_arena_scroll_right_l8df5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    uint8_t delta, step, old_scroll_lo;
    uint8_t z08, z09;

    if (frame == NULL || nmi == NULL) { return; }

    /* Guard: (boss_x - scroll_x_lo) must be >= $80 */
    if ((uint8_t)(frame->obj_x_hi_0460[0] - frame->z1f_scroll_x_lo) < 0x80u) { return; }

    delta = frame->z00_col_result;
    old_scroll_lo = frame->z1f_scroll_x_lo;

    /* Advance scroll X */
    {
        uint16_t s16 = (uint16_t)frame->z1f_scroll_x_lo + delta;
        frame->z1f_scroll_x_lo = (uint8_t)s16;
        frame->z20_scroll_x_hi = (uint8_t)(frame->z20_scroll_x_hi + (uint8_t)(s16 >> 8u));
    }

    /* Clamp to right boundary */
    if (frame->z20_scroll_x_hi == frame->z15_arena_right_bound) {
        uint8_t excess = (uint8_t)(delta - frame->z1f_scroll_x_lo);
        frame->z00_col_result = excess;
        frame->z1f_scroll_x_lo = 0u;
        frame->z1e_scroll_acc  = 0u;
    }

    /* Compute column step: ((old_scroll_lo & 3) + delta) >> 2 */
    step = (uint8_t)(((old_scroll_lo & 0x03u) + delta) >> 2u);
    if (step == 0u) { return; }

    /* Emit 'step' nametable columns using z18/z19 tile pointer */
    z08 = frame->z18_tile_ptr2_lo;
    z09 = frame->z19_tile_ptr2_hi;

    frame->z18_tile_ptr2_lo = (uint8_t)(z08 + step);
    frame->z19_tile_ptr2_hi = (uint8_t)(z09 + ((z08 + step > 0xFFu) ? 1u : 0u));

    frame->z16_tile_ptr_lo = (uint8_t)(frame->z16_tile_ptr_lo + step);
    frame->z17_tile_ptr_hi = (uint8_t)(frame->z17_tile_ptr_hi
                              + ((frame->z16_tile_ptr_lo < (uint8_t)(step)) ? 1u : 0u));

    while (step-- > 0u) {
        /* Compute ROM stream pointer from (z09:z08) */
        uint16_t addr = (uint16_t)((uint16_t)z09 << 8u) | z08;
        const uint8_t *ptr = NULL;
        if (addr >= 0x8000u && zone_bank_16k != NULL) {
            uint16_t off = (uint16_t)(addr - 0x8000u);
            if (off < zone_bank_len) { ptr = &zone_bank_16k[off]; }
        }
        mm2_emit_stream_lc96b(
            frame->z2a_zone, z08, frame->z1a_tile_col, &nmi->z1b_screen_update_count,
            ptr, zone_bank_16k, zone_bank_len,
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
        frame->z1a_tile_col = (uint8_t)((frame->z1a_tile_col + 1u) & 0x3Fu);
        z08 = (uint8_t)(z08 + 1u);
        z09 = (uint8_t)(z09 + ((z08 == 0u) ? 1u : 0u));
    }
}

/* ── L8E65 ($8E65, bank 0E): advance scroll camera left ──────────────────────
 * Guard: if (boss_x - scroll_x_lo) >= $80, return immediately.
 * Retreats z1f_scroll_x_lo by z00_col_result pixels, clamping at z14_arena_left_bound.
 * Emits nametable columns via LC96B using z16/z17 tile pointers (descending).
 * --------------------------------------------------------------------------*/
void mm2_arena_scroll_left_l8e65(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    uint8_t delta, step, old_scroll_lo;
    uint8_t z08, z09;

    if (frame == NULL || nmi == NULL) { return; }

    /* Guard: (boss_x - scroll_x_lo) must be < $80 */
    if ((uint8_t)(frame->obj_x_hi_0460[0] - frame->z1f_scroll_x_lo) >= 0x80u) { return; }

    delta = frame->z00_col_result;
    old_scroll_lo = frame->z1f_scroll_x_lo;

    /* Retreat scroll X */
    {
        uint16_t s16 = (uint16_t)frame->z1f_scroll_x_lo - delta;
        frame->z1f_scroll_x_lo = (uint8_t)s16;
        frame->z20_scroll_x_hi = (uint8_t)(frame->z20_scroll_x_hi
                                  - (uint8_t)((s16 >> 8u) & 0x01u));
    }

    /* Clamp to left boundary.  ROM L8E65 does `lda $14; sec; sbc #1; cmp $20`
     * in 8-bit, so at the level origin (z14 == 0) the subtract wraps to $FF and
     * the clamp fires exactly when z20 borrows down to $FF, snapping it back to
     * z14.  The (uint8_t) cast preserves that 8-bit wraparound — without it the
     * C promotion makes `0 - 1u` == 0xFFFFFFFF, which never equals z20, so the
     * left edge would never lock and the camera would wrap past the origin. */
    if ((uint8_t)(frame->z14_arena_left_bound - 1u) == frame->z20_scroll_x_hi) {
        frame->z20_scroll_x_hi++;
        frame->z00_col_result = (uint8_t)(frame->z00_col_result + frame->z1f_scroll_x_lo);
        frame->z1f_scroll_x_lo = 0u;
        frame->z1e_scroll_acc  = 0u;
    }

    /* Compute step: ((old_scroll_lo ^ 0xFF & 3) + delta) >> 2 */
    step = (uint8_t)((((uint8_t)(old_scroll_lo ^ 0xFFu) & 0x03u) + frame->z00_col_result) >> 2u);
    if (step == 0u) { return; }

    /* Emit step columns in reverse using z16/z17 tile pointer */
    z08 = frame->z16_tile_ptr_lo;
    z09 = frame->z17_tile_ptr_hi;

    frame->z16_tile_ptr_lo = (uint8_t)(z08 - step);
    frame->z17_tile_ptr_hi = (uint8_t)(z09 - ((z08 < step) ? 1u : 0u));

    frame->z18_tile_ptr2_lo = (uint8_t)(frame->z18_tile_ptr2_lo - step);
    frame->z19_tile_ptr2_hi = (uint8_t)(frame->z19_tile_ptr2_hi
                              - ((frame->z18_tile_ptr2_lo > (uint8_t)(0xFFu - step)) ? 1u : 0u));

    while (step-- > 0u) {
        uint16_t addr = (uint16_t)((uint16_t)z09 << 8u) | z08;
        const uint8_t *ptr = NULL;
        if (addr >= 0x8000u && zone_bank_16k != NULL) {
            uint16_t off = (uint16_t)(addr - 0x8000u);
            if (off < zone_bank_len) { ptr = &zone_bank_16k[off]; }
        }
        mm2_emit_stream_lc96b(
            frame->z2a_zone, z08, frame->z1a_tile_col, &nmi->z1b_screen_update_count,
            ptr, zone_bank_16k, zone_bank_len,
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
        frame->z1a_tile_col = (uint8_t)((frame->z1a_tile_col - 1u) & 0x3Fu);
        z08 = (uint8_t)(z08 - 1u);
        z09 = (uint8_t)(z09 - ((z08 == 0xFFu) ? 1u : 0u));
    }
}

/* ── Batch 10: Bank 0E boss intro/turn + arena setup ────────────────────────
 * Routines: LCA16 (fixed), LDA51 (fixed), L879B, L83DF, L8416, L907D, L9185, L90C9
 * All fully unlocked. Lifted 2026-06-24.
 * ──────────────────────────────────────────────────────────────────────────*/

/* ── LCA16 ($CA16, fixed bank): VRAM background tile/attr packet builder ─────
 * Fills the nmi_ld181_* buffers with metatile data from z39_floor_ctr + ROM tile
 * table in zone bank ($8400 palette table, $8500+ metatile data).
 * Called once per frame during boss entrance/exit animation (L9185) and direction
 * dispatch (L9185 loop); consumes one nametable column worth of PPU updates.
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_vram_update_lca16(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    uint8_t z39;
    uint8_t x_flag;
    uint8_t base0, base1, attr12, attr13;
    uint8_t z00_off;
    uint8_t ptr_lo, ptr_hi;
    uint8_t lp;
    uint8_t xi;

    if (frame == NULL || nmi == NULL) { return; }

    z39 = frame->z39_floor_ctr;

    /* Compute PPU base address components from z39 */
    base0 = (uint8_t)(z39 >> 4u);
    base1 = (uint8_t)(((z39 << 3u) & 0x18u) | ((z39 << 4u) & 0xC0u));
    attr13 = (uint8_t)((z39 & 0xF8u) | 0xC0u | ((z39 & 0x03u) << 1u));

    /* Nametable select: bit0 of z20_scroll_x_hi → $20 or $24 */
    x_flag = (frame->z20_scroll_x_hi & 0x01u) ? 0x24u : 0x20u;
    attr12 = (uint8_t)(x_flag | 0x03u);

    nmi->nmi_ld181_base_0300 = (uint8_t)(base0 | x_flag);
    nmi->nmi_ld181_base_0301 = base1;
    nmi->nmi_ld181_attr_0312 = attr12;
    nmi->nmi_ld181_attr_0313 = attr13;

    /* Compute tile-table offset from z39:
     * z00_off = ((z39 & 0x03) << 4) | ((z39 & 0x38) >> 3)
     * (ROM: and #$3B; lsr/ror x3; lsr $00; ora $00; sta $00) */
    z00_off = (uint8_t)(((z39 & 0x03u) << 4u) | ((z39 & 0x38u) >> 3u));

    /* Compute ROM pointer from obj_x_page_0440[0]:
     * ptr = 0x8500 + (page << 6)  (ROM: lsr/ror x2 then adc #$85 for hi byte)
     * ptr_hi = (page >> 2) + 0x85,  ptr_lo = (page & 3) << 6 */
    {
        uint8_t pg = frame->obj_x_page_0440[0];
        ptr_hi = (uint8_t)((pg >> 2u) + 0x85u);
        ptr_lo = (uint8_t)((pg & 0x03u) << 6u);
    }

    /* 2-iteration loop: fill stream_0302[0..3] + attr_bits_0315[0..1] */
    xi = 0u;
    for (lp = 0u; lp < 2u; lp++) {
        /* Read tile index from zone ROM at ptr + z00_off */
        uint16_t ptr16 = (uint16_t)((uint16_t)ptr_hi << 8u) | ptr_lo;
        uint8_t tile_byte = 0u;
        if (ptr16 >= 0x8000u && zone_bank_16k != NULL) {
            uint16_t off = (uint16_t)(ptr16 - 0x8000u + z00_off);
            if (off < zone_bank_len) { tile_byte = zone_bank_16k[off]; }
        }

        /* Compute metatile data address: $8000 + tile_byte * 4
         * (ROM: lda #$20; asl $0A; rol a; asl $0A; rol a; sta $0B → $0B:$0A = 0x80XX | tile*4) */
        {
            uint16_t mtaddr = (uint16_t)(0x8000u + (uint16_t)tile_byte * 4u);
            uint8_t y_base  = (z39 & 0x04u) ? 1u : 0u;
            uint8_t raw0 = 0u, raw2 = 0u;

            /* Read two metatile pairs */
            if (zone_bank_16k != NULL) {
                uint16_t a0 = (uint16_t)(mtaddr - 0x8000u + y_base);
                uint16_t a2 = (uint16_t)(mtaddr - 0x8000u + y_base + 2u);
                if (a0 < zone_bank_len) { raw0 = zone_bank_16k[a0]; }
                if (a2 < zone_bank_len) { raw2 = zone_bank_16k[a2]; }
            }

            /* ROM: lda ($0A),y; asl a; asl a; clc;
             *      sta $0302,x; adc#1; sta $030A,x; adc#1; sta $0303,x; adc#1; sta $030B,x */
            /* For pair at y_base: */
            nmi->nmi_ld181_stream_0302[xi + 0u] = (uint8_t)(raw0 << 2u);
            nmi->nmi_ld181_stream_0302[xi + 8u] = (uint8_t)((raw0 << 2u) + 1u);  /* $030A offset = x+8 */
            nmi->nmi_ld181_stream_0302[xi + 1u] = (uint8_t)((raw0 << 2u) + 2u);
            nmi->nmi_ld181_stream_0302[xi + 9u] = (uint8_t)((raw0 << 2u) + 3u);  /* $030B offset = x+9 */
            /* For pair at y_base+2: same pattern into x+2, x+10, x+3, x+11 */
            nmi->nmi_ld181_stream_0302[xi + 2u] = (uint8_t)(raw2 << 2u);
            nmi->nmi_ld181_stream_0302[xi + 10u]= (uint8_t)((raw2 << 2u) + 1u);
            nmi->nmi_ld181_stream_0302[xi + 3u] = (uint8_t)((raw2 << 2u) + 2u);
            nmi->nmi_ld181_stream_0302[xi + 11u]= (uint8_t)((raw2 << 2u) + 3u);
        }

        /* Palette entry: ROM table at $8400 + tile_byte, masked by $0314 */
        {
            uint8_t pal_mask  = (z39 & 0x04u) ? 0xF0u : 0x0Fu;
            uint8_t pal_raw   = 0u;
            uint16_t pal_off  = (uint16_t)(0x8400u - 0x8000u + tile_byte);
            if (zone_bank_16k != NULL && pal_off < zone_bank_len) {
                pal_raw = zone_bank_16k[pal_off];
            }
            nmi->nmi_ld181_attr_mask_0314       = pal_mask;
            nmi->nmi_ld181_attr_bits_0315[lp]   = (uint8_t)(pal_raw & pal_mask);
        }

        z00_off |= 0x08u;     /* advance to next tile row */
        xi       = (uint8_t)(xi + 4u);  /* each iteration fills 2 metatiles (4 tile slots) */
    }

    /* Signal buffer filled (ROM: $1B=$80 → LD11B selects mode B); flip mask */
    nmi->z1b_screen_update_count      = 0x80u;
    nmi->nmi_ld181_attr_mask_0314    ^= 0xFFu;
}

/* ── LDA51 ($DA51, fixed bank): sub-weapon boss-hit dispatch ─────────────────
 * Guards: blink flag (zf9) and energy level (z9b_energy_table[za9]).
 * On pass: dispatches via LDCB8/LDCC4 table[za9] (sub-weapon damage handlers
 * in the fixed bank, $DAxx-$DCxx — lifted, but not dispatched in this reduced
 * model); in C model returns false (= "hit was processed / carry clear").
 * Returns true = no hit (carry=1). Returns false = hit dispatched (carry=0).
 * ─────────────────────────────────────────────────────────────────────────── */
bool mm2_subweapon_dispatch_lda51(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    (void)nmi;
    if (frame == NULL) { return true; }

    /* Faithful LDA51 carry: mm2_player_fire_buster already ran this frame (it is
     * called before the L84EE state dispatch) and set z_lda51_fired_pose iff a
     * weapon actually fired into the shoot pose (ROM carry clear).  Return true
     * for carry SET (no fire → run the ladder body / allow the turn), false for
     * carry clear (fired → freeze this frame). */
    return frame->z_lda51_fired_pose == 0u;
}

/* ── L879B ($879B, bank 0E): boss direction flip + turn scroll ───────────────
 * Triggered when joypad (z23) has left/right pressed and z35_hit_flag allows.
 * Snaps boss X to tile boundary, calls L8DF5 (right) or L8E65 (left) scroll,
 * flips facing bit in obj_flags_0420[0], calls LD3A8 (anim tick), then models
 * the ROM's pla;pla;jmp L86BC non-local return as returning true.
 * Returns false = normal path (no turn triggered).
 * ─────────────────────────────────────────────────────────────────────────── */
bool mm2_boss_turn_l879b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs,
                          const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    (void)cbs;
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return false; }

    /* Check joypad for left/right (bits 1=right, 0=left in z23 bit1:0? ROM: and #$02; bne L87A7) */
    if ((frame->z23_joy1 & 0x02u) != 0u) {
        /* Call LDA51 sub-weapon dispatch (bcc L8773: if carry clear=hit, jmp L875F) */
        if (!mm2_subweapon_dispatch_lda51(frame, nmi)) {
            /* Carry clear: sub-weapon hit landed, non-local exit skipped; fall to no-turn */
            return false;
        }
        /* Carry set (no hit): fall through to direction check */
    }

    /* Check z35_hit_flag: if zero → no turn */
    if (frame->z35_hit_flag == 0u) { return false; }

    /* Check z23 for left/right press (bits 4:5 = up/down; bits 0:1 = right/left)
     * ROM: and #$30; beq L87AE (return if no directional input) */
    if ((frame->z23_joy1 & 0x30u) == 0u) { return false; }

    /* Check: not (z35_hit_flag==1 && z23 has only up/down) → check combined value */
    {
        uint8_t combined = (uint8_t)((frame->z23_joy1 & 0x30u) | frame->z35_hit_flag);
        if (combined == 0x11u) { return false; }  /* == 0x11: no flip */
        if (combined == 0x2Eu) { return false; }
    }

    /* Snap boss X to tile boundary (and #$F0; ora #$08; sec; sta $0460) */
    {
        uint8_t old_x = frame->obj_x_hi_0460[0];
        uint8_t new_x = (uint8_t)((old_x & 0xF0u) | 0x08u);
        /* sec then sta: set carry then store */
        frame->obj_x_hi_0460[0] = new_x;
        /* Compute delta: if new_x > old_x: scroll right; else: scroll left */
        if (new_x >= old_x) {
            frame->z00_col_result = (uint8_t)(new_x - old_x);
            mm2_arena_scroll_right_l8df5(frame, nmi, zone_bank_16k, zone_bank_len);
        } else {
            frame->z00_col_result = (uint8_t)(old_x - new_x);
            mm2_arena_scroll_left_l8e65(frame, nmi, zone_bank_16k, zone_bank_len);
        }
    }

    /* Flip facing bit in obj_flags_0420[0] */
    frame->obj_flags_0420[0] ^= 0x40u;

    /* Call LD3A8 (anim tick) */
    mm2_stage_anim_tick_ld3a8(frame);

    /* Model pla;pla;jmp L86BC as non-local return */
    return true;
}

/* ── L83DF ($83DF, bank 0E): boss intro sequence ─────────────────────────────
 * Plays track $30, sets z2c=$0B, calls LD3A8, initializes object slots (L9220),
 * then loops LCC77 (sprite draw) + LC07F (frame sync) until obj_anim_06a0[0]==3.
 * ─────────────────────────────────────────────────────────────────────────── */
void mm2_boss_intro_l83df(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    mm2_track_queue_push_lc051(frame, 0x30u);   /* lda #$30; jsr LC051 */
    frame->z2c_stage_clear = 0x0Bu;             /* lda #$0B; sta $2C */
    mm2_stage_anim_tick_ld3a8(frame);           /* jsr LD3A8 */
    mm2_object_init_l9220(frame);               /* jsr L9220 */

    /* L83EE: loop until anim frame 3 */
    while (frame->obj_anim_06a0[0] != 0x03u) {
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);   /* jsr LCC77 */
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);         /* jsr LC07F */
    }
}

/* ════════════════════════════════════════════════════════════════════════════
 * L84EE state machine ($8508..$8776, bank 0E) — the player/camera controller.
 *
 * ROM L84EE: `ldx $2C; lda L8783,x → $08; lda L878F,x → $09; jmp ($0008)`.
 * Jump table (12 entries, indexed by z2c_stage_clear):
 *   0:$8508 1:$8545 2:$8546 3:$8569 4:$85A6 5:$85D3 6:$85FB
 *   7:$868C 8:$868C 9:$86BC 10:$86BC 11:$8776
 * (states 7&8 share $868C; states 9&10 share $86BC.)
 *
 * L879B (boss/player turn) performs a non-local `pla;pla;jmp L86BC` when it
 * flips direction — abandoning the current state handler and running the
 * ladder handler ($86BC) instead. Modeled here as: when mm2_boss_turn_l879b
 * returns true, the caller invokes stage_state_86bc() and returns.
 * ════════════════════════════════════════════════════════════════════════════
 */

/* Forward decl: ladder handler ($86BC) — target of L879B's non-local exit. */
static void stage_state_86bc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs,
                             const uint8_t *zb, size_t zl);

/* L858E shared tail: if new-press RIGHT ($27&1) latch physics vel + $2C=6,
 * then LD3A8.  ROM: lda $27; and #$01; beq L85A2; ($0660=$3B,$0640=$3C,$2C=6);
 * L85A2: jsr LD3A8; rts */
static void stage_tail_l858e(MM2FrameState *frame)
{
    if ((frame->z27_anim_phase & 0x01u) != 0u) {
        frame->obj_yvel_lo_0660[0] = frame->z3b_phy_lo;
        frame->obj_yvel_hi_0640[0] = frame->z3c_phy_hi;
        frame->z2c_stage_clear     = 0x06u;
    }
    mm2_stage_anim_tick_ld3a8(frame);   /* L85A2 */
}

/* L85E6 shared tail: $2C=6; jsr LD3A8; rts */
static void stage_tail_l85e6(MM2FrameState *frame)
{
    frame->z2c_stage_clear = 0x06u;
    mm2_stage_anim_tick_ld3a8(frame);
}

/* ── State 0 ($8508): warp-land ─────────────────────────────────────────────
 * Waits for the teleport-in animation to reach frame 4, then kicks the player
 * into a small settle bounce and advances to state 3 (walk).  Tail L8521 runs
 * a snapshot wall-collision; result 4 → zfb_pace=4. */
static void stage_state_00(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    (void)nmi_io; (void)cbs; (void)zb; (void)zl;
    if (frame->obj_anim_06a0[0] != 0x04u) { return; }   /* cmp #$04; bne rts */
    frame->obj_yvel_lo_0660[0] = 0xC0u;                 /* lda #$C0; sta $0660 */
    frame->obj_yvel_hi_0640[0] = 0xFFu;                 /* lda #$FF; sta $0640 */
    nmi->zaa                   = 0x00u;                  /* lda #$00; sta $AA */
    frame->z2c_stage_clear     = 0x03u;                 /* lda #$03; sta $2C */
    mm2_pos_check_l8521(frame, frame->collision_bank_16k); /* L8521 tail */
}

/* ── State 2 ($8546): settle ─────────────────────────────────────────────────
 * $42 = (flags&$40)^$40; run X+Y physics; if anim still active tick+return,
 * else pick $2C=6 (col clear) or $2C=3 (obstacle). */
static void stage_state_02(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    frame->z42_facing_latch =
        (uint8_t)((frame->obj_flags_0420[0] & 0x40u) ^ 0x40u);
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->obj_anim_06a0[0] != 0u) {                /* bne → L855E skip */
        mm2_stage_anim_tick_ld3a8(frame);
        return;
    }
    /* L855E: ldy #$06; lda $00; beq L8566; ldy #$03; L8566: sty $2C */
    frame->z2c_stage_clear = (frame->z00_col_result != 0u) ? 0x03u : 0x06u;
}

/* ── State 3 ($8569): walk (facing latched) ─────────────────────────────────*/
static void stage_state_03(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    if (mm2_boss_turn_l879b(frame, nmi, nmi_io, cbs, zb, zl)) {
        stage_state_86bc(frame, nmi, nmi_io, cbs, zb, zl);
        return;
    }
    if ((frame->z23_joy1 & 0xC0u) != 0u) {              /* left/right held */
        frame->z2c_stage_clear = 0x04u;
        mm2_dir_sync_l87f2(frame, frame->z23_joy1);
    }
    /* L8579 */
    mm2_boss_vel_l880d(frame, frame->z23_joy1);
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->z00_col_result != 0u) { stage_tail_l858e(frame); return; }
    frame->z2c_stage_clear = 0x06u;
    mm2_stage_anim_tick_ld3a8(frame);
}

/* ── State 4 ($85A6): walk (dir-sync each frame) ────────────────────────────*/
static void stage_state_04(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    if (mm2_boss_turn_l879b(frame, nmi, nmi_io, cbs, zb, zl)) {
        stage_state_86bc(frame, nmi, nmi_io, cbs, zb, zl);
        return;
    }
    mm2_dir_sync_l87f2(frame, frame->z23_joy1);
    mm2_boss_vel_l880d(frame, frame->z23_joy1);
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->z00_col_result == 0u) { stage_tail_l85e6(frame); return; }
    if ((frame->z23_joy1 & 0xC0u) == 0u) {              /* released → back to 3 */
        frame->z2c_stage_clear = 0x03u;
    } else if (frame->obj_anim_06a0[0] == 0x01u) {      /* stride frame → 5 */
        frame->z2c_stage_clear = 0x05u;
    }
    stage_tail_l858e(frame);                            /* L85D0: jmp L858E */
}

/* ── State 5 ($85D3): run (normal playable) ─────────────────────────────────*/
static void stage_state_05(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    if (mm2_boss_turn_l879b(frame, nmi, nmi_io, cbs, zb, zl)) {
        stage_state_86bc(frame, nmi, nmi_io, cbs, zb, zl);
        return;
    }
    mm2_dir_sync_l87f2(frame, frame->z23_joy1);
    mm2_boss_vel_l880d(frame, frame->z23_joy1);
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->z00_col_result == 0u) { stage_tail_l85e6(frame); return; }
    /* L85EE */
    if ((frame->z23_joy1 & 0xC0u) == 0u) {              /* released → 7 (turn) */
        frame->z2c_stage_clear = 0x07u;
    }
    stage_tail_l858e(frame);                            /* L85F8: jmp L858E */
}

/* ── State 6 ($85FB): airborne / falling ────────────────────────────────────*/
static void stage_state_06(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    if (mm2_boss_turn_l879b(frame, nmi, nmi_io, cbs, zb, zl)) {
        stage_state_86bc(frame, nmi, nmi_io, cbs, zb, zl);
        return;
    }
    frame->obj_xvel_lo_0620[0] = 0x00u;                 /* sta $0620 */
    frame->obj_xvel_hi_0600[0] = 0x00u;                 /* sta $0600 */
    if ((frame->z23_joy1 & 0xC0u) != 0u) {
        /* L863C: air steering */
        mm2_dir_sync_l87f2(frame, frame->z23_joy1);
        mm2_boss_vel_l880d(frame, frame->z23_joy1);
    } else if ((frame->z3e_dist_lo | frame->z3f_dist_hi) != 0u) {
        /* L861E: 16-bit $3E:$3F -= $80, clamping to zero */
        uint8_t new_lo  = (uint8_t)(frame->z3e_dist_lo - 0x80u);
        uint8_t borrow  = (frame->z3e_dist_lo < 0x80u) ? 1u : 0u;
        uint8_t new_hi  = (uint8_t)(frame->z3f_dist_hi - borrow);
        frame->z3e_dist_lo = new_lo;
        frame->z3f_dist_hi = new_hi;
        if ((new_hi & 0x80u) != 0u) {                   /* bmi L8634 */
            frame->z3e_dist_lo = 0x00u; frame->z3f_dist_hi = 0x00u;
        } else if (new_hi != 0u) {                      /* bne L8642: keep */
            /* keep */
        } else if (new_lo >= 0x80u) {                   /* cpx #$80; bcs L8642 */
            /* keep */
        } else {                                        /* L8634: zero */
            frame->z3e_dist_lo = 0x00u; frame->z3f_dist_hi = 0x00u;
        }
    } else if ((frame->z40_dispatch_flag & 0x0Fu) != 0u ||
               frame->port_mm1_push != 0u) {             /* port: MM1 current */
        mm2_dispatch_vel_l889e(frame, frame->z3e_dist_lo, frame->z3f_dist_hi,
                               &frame->z42_facing_latch);   /* jsr L889E */
    }
    /* L8642 */
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    if ((frame->obj_yvel_hi_0640[0] & 0x80u) != 0u) {
        /* L866D: moving up */
        mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
        if (frame->z00_col_result == 0u) {
            mm2_stage_anim_tick_ld3a8(frame);           /* L8688 */
            return;
        }
        mm2_track_queue_push_lc051(frame, 0x29u);       /* lda #$29; jsr LC051 */
        frame->z2c_stage_clear =
            ((frame->z25_joy1_prev & 0xC0u) != 0u) ? 0x05u : 0x08u;
        stage_tail_l858e(frame);                        /* jmp L858E */
        return;
    }
    /* moving down */
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->z00_col_result != 0u) { return; }        /* bne L866C rts */
    if ((frame->z23_joy1 & 0x01u) != 0u) { return; }
    if ((frame->obj_yvel_hi_0640[0] & 0x80u) != 0u) { return; }
    if (frame->obj_yvel_hi_0640[0] < 0x01u) { return; } /* bcc */
    if (frame->obj_yvel_hi_0640[0] == 0x01u) { return; }/* beq */
    frame->obj_yvel_hi_0640[0] = 0x01u;                 /* clamp fall speed */
    frame->obj_yvel_lo_0660[0] = 0x00u;
}

/* ── States 7 & 8 ($868C): turn-scroll ──────────────────────────────────────*/
static void stage_state_78(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zb, size_t zl)
{
    if (mm2_boss_turn_l879b(frame, nmi, nmi_io, cbs, zb, zl)) {
        stage_state_86bc(frame, nmi, nmi_io, cbs, zb, zl);
        return;
    }
    mm2_dir_sync_l87f2(frame, frame->z23_joy1);
    mm2_boss_vel_l880d(frame, frame->z23_joy1);
    mm2_boss_physics_l8922(frame, nmi, nmi_io, cbs, zb, zl);
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);
    if (frame->z00_col_result == 0u) { stage_tail_l85e6(frame); return; }
    /* L86A2 */
    if ((frame->z23_joy1 & 0xC0u) != 0u) {
        frame->z2c_stage_clear = 0x04u;
    } else if (frame->obj_anim_06a0[0] == 0x02u) {
        frame->z2c_stage_clear = 0x03u;
    }
    stage_tail_l858e(frame);                            /* L86B9: jmp L858E */
}

/* L874D shared tail (ladder): $2C=x; $35=0; $0660=$C0; $0640=$FF; jsr LD3A8. */
static void stage_ladder_l874d(MM2FrameState *frame, uint8_t x_2c)
{
    frame->z2c_stage_clear     = x_2c;
    frame->z35_hit_flag        = 0x00u;
    frame->obj_yvel_lo_0660[0] = 0xC0u;
    frame->obj_yvel_hi_0640[0] = 0xFFu;
    mm2_stage_anim_tick_ld3a8(frame);                   /* L8764 */
}

/* L86CD ladder body: climb up/down, floor probe, exit selection. */
static void stage_ladder_l86cd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs)
{
    uint8_t dir;
    uint8_t y_out = 0x00u;   /* → $0640 (yvel hi) at L8733 */
    uint8_t x_out = 0x00u;   /* → $0660 (yvel lo) at L8733 */

    if ((frame->z23_joy1 & 0x31u) == 0u) {              /* no up/down/right */
        frame->obj_draw_0680[0] = 0x00u;                /* L875F */
        mm2_stage_anim_tick_ld3a8(frame);
        return;
    }
    dir = (uint8_t)(frame->z23_joy1 & 0x30u);
    if (dir == 0u) { stage_ladder_l874d(frame, 0x06u); return; }  /* L874B */

    if ((dir & 0x10u) == 0u) {
        /* L8708: pressing down (bit5) */
        if (frame->z35_hit_flag == 0x01u) {
            uint16_t yy    = (uint16_t)(frame->obj_y_hi_04a0[0] + 0x0Cu);
            uint8_t  carry = (yy > 0xFFu) ? 1u : 0u;
            frame->obj_y_hi_04a0[0]   = (uint8_t)yy;
            frame->zf9_player_blink   = (uint8_t)(frame->zf9_player_blink + carry);
        }
        /* L871D */
        y_out = 0xFFu; x_out = 0x40u;
        if ((frame->z35_hit_flag & 0x0Cu) == 0u) { frame->z2c_stage_clear = 0x0Au; }
    } else {
        /* pressing up (bit4) */
        y_out = 0x00u; x_out = 0xC0u;
        if ((frame->z35_hit_flag & 0x0Cu) != 0u) {
            /* L86FE */
            if ((frame->z35_hit_flag & 0x08u) == 0u) { frame->z2c_stage_clear = 0x0Au; }
        } else {
            uint8_t base    = (uint8_t)(frame->obj_y_hi_04a0[0] & 0xF0u);
            uint8_t new_lo  = (uint8_t)(base - 0x0Cu);
            uint8_t borrow  = (base < 0x0Cu) ? 1u : 0u;
            frame->obj_y_hi_04a0[0]  = new_lo;
            frame->zf9_player_blink  = (uint8_t)(frame->zf9_player_blink - borrow);
            stage_ladder_l874d(frame, 0x03u);           /* jmp L874D */
            return;
        }
    }
    /* L872B */
    if (frame->z3d_load_anim != 0u) { y_out = 0x00u; x_out = 0x00u; }
    frame->obj_yvel_hi_0640[0] = y_out;                 /* L8733 */
    frame->obj_yvel_lo_0660[0] = x_out;
    mm2_arena_floor_probe_l8a84(frame, nmi, cbs);       /* jsr L8A84 */
    if (frame->z35_hit_flag == 0u) { stage_ladder_l874d(frame, 0x06u); return; }
    mm2_boss_yphys_l8b83(frame, nmi, nmi_io, cbs);      /* jsr L8B83 */
    if (frame->z00_col_result == 0u) {
        mm2_stage_anim_tick_ld3a8(frame);               /* L8764 */
        return;
    }
    stage_ladder_l874d(frame, 0x03u);
}

/* ── States 9 & 10 ($86BC): ladder ──────────────────────────────────────────*/
static void stage_state_86bc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs,
                             const uint8_t *zb, size_t zl)
{
    (void)zb; (void)zl;
    frame->z2c_stage_clear = 0x09u;                     /* lda #$09; sta $2C */
    if ((frame->z23_joy1 & 0x02u) != 0u) {
        /* L8768 */
        mm2_dir_sync_l87f2(frame, frame->z23_joy1);
        if (!mm2_subweapon_dispatch_lda51(frame, nmi)) {
            /* bcc L8773 → L875F */
            frame->obj_draw_0680[0] = 0x00u;
            mm2_stage_anim_tick_ld3a8(frame);
            return;
        }
        stage_ladder_l86cd(frame, nmi, nmi_io, cbs);    /* jmp L86CD */
        return;
    }
    frame->zab_charge_ctr = 0x00u;                      /* L86C9: sta $AB */
    stage_ladder_l86cd(frame, nmi, nmi_io, cbs);
}

/* ── State 11 ($8776): boss-intro pose ──────────────────────────────────────*/
static void stage_state_0b(MM2FrameState *frame)
{
    if (frame->obj_anim_06a0[0] == 0x03u) {             /* cmp #$03; bne rts */
        frame->obj_draw_0680[0] = 0x00u;                /* sta $0680 */
    }
}

/* ── Player shoot pose (LDA8A / LDC4D) ───────────────────────────────────────
 * After a weapon fires (in a playable state), Mega Man enters the shoot pose.
 *   $36 = $0F  — 15-frame shoot timer (z36_seq_ctr); LD3A8 decrements it and
 *                reverts the pose on 0.
 *   $3D = anim_off — shoot-variant animation offset (z3d_load_anim): $01 for
 *                the standard buster/most weapons (LDA8A), $03 for thrown
 *                weapons dispatched through LDC4D (Metal Blade / Crash etc.).
 *   $0400 = LD3D4[$2C] + anim_off — shoot-variant animation ID, selected
 *                immediately so the arm-extended sprite shows on the fire frame.
 */
static void mm2_player_shoot_pose(MM2FrameState *frame, uint8_t anim_off)
{
    uint8_t phase = frame->z2c_stage_clear;
    frame->z36_seq_ctr   = 0x0Fu;
    frame->z3d_load_anim = anim_off;
    frame->z_lda51_fired_pose = 1u;   /* ROM LDA8A/LDC4D → LDA90 clc: carry clear */
    if (phase >= 12u) { phase = 11u; }
    frame->obj_type_0400[0] = (uint8_t)(k_ld3d4_phase_frame[phase] + anim_off);
}

/* Push a fire SFX track ID through the audio callback (Home_TrackQueuePush). */
static void mm2_player_fire_sfx(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2GameFrameCallbacks *cbs, uint8_t sfx)
{
    if (cbs != NULL && cbs->audio_track_push != NULL) {
        cbs->audio_track_push(frame, nmi, sfx, cbs->user);
    }
}

/* ── Player weapon fire dispatch (LDA51) ─────────────────────────────────────
 * ROM LDA51 is the per-frame player-fire handler:
 *   lda $F9; bne exit          — no fire while player is blinking/hidden
 *   ldx $A9; beq buster        — buster ($A9=0) skips the energy gate
 *   lda $9B,x; beq exit        — sub-weapons need energy z9b_energy_table[$A9]
 *   jmp (LDCB8,x)              — dispatch to the per-weapon fire routine
 *
 * The 12 fire routines (LDCB8/LDCC4 pointer table, $DA6C..$DC9D) each check the
 * B rising edge ($27 & $02), pick a free pool-A weapon slot (obj_flags_0420
 * bit7 clear), spawn the weapon-specific projectile template via LD3E0
 * (mm2_spawn_secondary_ld3e0 src_y = template index), deduct energy, play a
 * fire SFX and enter the shoot pose.  Faithful port of $DA6C..$DC9D:
 *
 *   $A9  routine  template  behaviour
 *    0   $DA6C     0        Mega Buster: slots 4→2, no energy, pose $01
 *    1   $DA9F     1        single shot slot 2, flags forced $82
 *    2   $DAB3     2        3-way (slots 4,3,2 all free), SFX $3F, −2 energy
 *    3   $DAE6     3        4-shot line (slots 5→2), needs energy ≥3 (no drain)
 *    4   $DB0A     4        slots 3→2, every 2nd shot −1 energy
 *    5   $DB3B     5        charge weapon ($AB→$0B), every 8th shot −1 energy
 *    6   $DC31     8        special (slot 2), SFX-queue $21, pose $03
 *    7   $DB9F     7        Metal Blade — 8-directional (velocity tables)
 *    8   $DB7A     6        single shot slot 2, −4 energy
 *    9   $DC58     9        slots 4→2, −2 energy, pose $03
 *   10   $DC7D    10        slot 2 + obj state $04E2=$3E / $06C2=$13, pose $03
 *   11   $DC9D    11        slot 2 + obj spawn $06C2=$1F, pose $03
 *
 * The spawned shot (flags bit7 active + bit0 collidable) is moved/culled each
 * frame by LDCD0 → LEEEF, drawn by LCC77, and damages enemies via LE5EC.
 *
 * PORTING NOTE: the ROM dispatch lives in the player object handler routed
 * through the LDD14/LDD24 object-type table (partially mis-decoded by da65),
 * not in the L84EE movement state machine.  We attach it to the player's
 * per-frame update here (the behavioural equivalent). */
void mm2_player_fire_buster(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs)
{
    uint8_t a9;
    int slot;

    if (frame == NULL) { return; }

    /* ROM LDA51 carry is CLEAR only when a weapon reaches the shoot pose
     * (LDA8A/LDC4D → LDA90 clc); every non-firing path (blink, no energy, no
     * B-edge, no free slot) leaves carry SET.  Track that here so the ladder/
     * turn dispatch (mm2_subweapon_dispatch_lda51) can branch faithfully. */
    frame->z_lda51_fired_pose = 0u;

    /* LDA51: no fire while the player sprite is suppressed ($F9). */
    if (frame->zf9_player_blink != 0u) { return; }

    a9 = frame->za9_sub_weapon_slot;
    /* Port: MM1's weapons (ids 12-18) are the MM1 runtime's (M5). */
    if (a9 >= 12u) { mm1_player_weapon_fire(frame, nmi, cbs); return; }
    if (a9 > 11u) { return; }

    /* Sub-weapons ($A9 != 0) require energy (z9b_energy_table[$A9] != 0). */
    if (a9 != 0u && frame->z9b_energy_table[a9] == 0u) { return; }

    switch (a9) {
    case 0u:  /* LDA6C: Mega Buster (template 0) — slots 4→2 */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        for (slot = 4; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) {
                mm2_spawn_secondary_ld3e0(frame, 0u, (uint8_t)slot);
                /* $DA80: lda #$24 / jsr Home_TrackQueuePush.  $38 was a
                 * guess; every other weapon here already uses its ROM id. */
                mm2_player_fire_sfx(frame, nmi, cbs, 0x24u);
                mm2_player_shoot_pose(frame, 0x01u);
                return;
            }
        }
        return;

    case 1u:  /* LDA9F: single shot slot 2 (template 1), flags forced $82 */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        mm2_spawn_secondary_ld3e0(frame, 1u, 2u);
        frame->obj_flags_0420[2] = 0x82u;
        return;

    case 2u:  /* LDAB3: 3-way — needs slots 4,3,2 all free (template 2) */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        for (slot = 4; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) != 0u) { return; }
        }
        for (slot = 4; slot >= 2; slot--) {
            mm2_spawn_secondary_ld3e0(frame, 2u, (uint8_t)slot);
        }
        mm2_player_fire_sfx(frame, nmi, cbs, 0x3Fu);
        frame->z9b_energy_table[2] = (uint8_t)(frame->z9b_energy_table[2] - 2u);
        mm2_player_shoot_pose(frame, 0x01u);
        return;

    case 3u:  /* LDAE6: 4-shot line (slots 5→2, template 3), needs energy ≥3 */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        if ((frame->obj_flags_0420[2] & 0x80u) != 0u) { return; }
        if (frame->z9b_energy_table[3] < 3u) { return; }
        for (slot = 5; slot >= 2; slot--) {
            mm2_spawn_secondary_ld3e0(frame, 3u, (uint8_t)slot);
        }
        return;

    case 4u:  /* LDB0A: single shot slots 3→2 (template 4); every 2nd shot −1 */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        for (slot = 3; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) {
                mm2_spawn_secondary_ld3e0(frame, 4u, (uint8_t)slot);
                mm2_player_fire_sfx(frame, nmi, cbs, 0x24u);
                frame->zac_rapid_ctr++;
                if (frame->zac_rapid_ctr == 2u) {
                    frame->zac_rapid_ctr = 0u;
                    frame->z9b_energy_table[4]--;
                }
                mm2_player_shoot_pose(frame, 0x01u);
                return;
            }
        }
        return;

    case 5u:  /* LDB3B: charge weapon (template 5); fire on B-edge or $AB==$0B */
        if ((frame->z27_anim_phase & 0x02u) == 0u) {
            if (frame->zab_charge_ctr != 0x0Bu) {
                frame->zab_charge_ctr++;
                return;
            }
            /* charge maxed → fall through and fire */
        }
        for (slot = 5; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) {
                mm2_spawn_secondary_ld3e0(frame, 5u, (uint8_t)slot);
                mm2_player_fire_sfx(frame, nmi, cbs, 0x24u);
                frame->zac_rapid_ctr++;
                if (frame->zac_rapid_ctr == 8u) {
                    frame->zac_rapid_ctr = 0u;
                    frame->z9b_energy_table[5]--;
                }
                frame->zab_charge_ctr = 0u;
                mm2_player_shoot_pose(frame, 0x01u);
                return;
            }
        }
        return;

    case 6u:  /* LDC31: special weapon (template 8), slot 2 */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        if ((frame->obj_flags_0420[2] & 0x80u) != 0u) { return; }
        mm2_spawn_secondary_ld3e0(frame, 8u, 2u);
        /* ROM sta $05A6 = $01: seed the boss-drain subcounter so the Time
         * Stopper HP tick (L8063) is in phase (Quick Man weakness). */
        if (nmi != NULL) { nmi->z05a6_drain_sub = 0x01u; }
        mm2_track_queue_push_lc051(frame, 0x21u);
        mm2_player_shoot_pose(frame, 0x03u);
        return;

    case 7u: { /* LDB9F: Metal Blade — 8-directional throw (template 7) */
        /* 16 B, from the player's assets. */
        const uint8_t *k_mb_yvel_lo = fl_table(MM2_ETBL_MB_YVEL_LO);
        /* 16 B, from the player's assets. */
        const uint8_t *k_mb_yvel_hi = fl_table(MM2_ETBL_MB_YVEL_HI);
        /* 16 B, from the player's assets. */
        const uint8_t *k_mb_xvel_lo = fl_table(MM2_ETBL_MB_XVEL_LO);
        /* 16 B, from the player's assets. */
        const uint8_t *k_mb_xvel_hi = fl_table(MM2_ETBL_MB_XVEL_HI);
        uint8_t dir;
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        for (slot = 4; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) {
                mm2_spawn_secondary_ld3e0(frame, 7u, (uint8_t)slot);
                mm2_player_fire_sfx(frame, nmi, cbs, 0x23u);
                frame->zac_rapid_ctr++;
                if (frame->zac_rapid_ctr == 4u) {
                    frame->zac_rapid_ctr = 0u;
                    frame->z9b_energy_table[7]--;
                }
                dir = (uint8_t)((frame->z23_joy1 & 0xF0u) >> 4);
                frame->obj_yvel_lo_0660[slot] = k_mb_yvel_lo[dir];
                frame->obj_yvel_hi_0640[slot] = k_mb_yvel_hi[dir];
                frame->obj_xvel_lo_0620[slot] = k_mb_xvel_lo[dir];
                frame->obj_xvel_hi_0600[slot] = k_mb_xvel_hi[dir];
                mm2_player_shoot_pose(frame, 0x03u);
                return;
            }
        }
        return;
    }

    case 8u:  /* LDB7A: single shot slot 2 (template 6); costs 4 energy */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        if ((frame->obj_flags_0420[2] & 0x80u) != 0u) { return; }
        if (frame->z9b_energy_table[8] < 4u) { return; }
        frame->z9b_energy_table[8] = (uint8_t)(frame->z9b_energy_table[8] - 4u);
        mm2_spawn_secondary_ld3e0(frame, 6u, 2u);
        mm2_player_fire_sfx(frame, nmi, cbs, 0x24u);
        mm2_player_shoot_pose(frame, 0x01u);
        return;

    case 9u:  /* LDC58: single shot slots 4→2 (template 9); costs 2 energy */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        for (slot = 4; slot >= 2; slot--) {
            if ((frame->obj_flags_0420[slot] & 0x80u) == 0u) {
                mm2_spawn_secondary_ld3e0(frame, 9u, (uint8_t)slot);
                frame->z9b_energy_table[9] = (uint8_t)(frame->z9b_energy_table[9] - 2u);
                mm2_player_shoot_pose(frame, 0x03u);
                return;
            }
        }
        return;

    case 10u: /* LDC7D: single shot slot 2 (template $0A) + obj state fields */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        if ((frame->obj_flags_0420[2] & 0x80u) != 0u) { return; }
        mm2_spawn_secondary_ld3e0(frame, 10u, 2u);
        frame->obj_state_04e0[2] = 0x3Eu;   /* $04E2 */
        frame->obj_spawn_06c0[2] = 0x13u;   /* $06C2 */
        mm2_player_shoot_pose(frame, 0x03u);
        return;

    case 11u: /* LDC9D: single shot slot 2 (template $0B) + obj spawn field */
        if ((frame->z27_anim_phase & 0x02u) == 0u) { return; }
        if ((frame->obj_flags_0420[2] & 0x80u) != 0u) { return; }
        mm2_spawn_secondary_ld3e0(frame, 11u, 2u);
        frame->obj_spawn_06c0[2] = 0x1Fu;   /* $06C2 */
        mm2_player_shoot_pose(frame, 0x03u);
        return;

    default:
        return;
    }
}

/* ── L84EE dispatcher ────────────────────────────────────────────────────────
 * ROM: ldx $2C; jmp (L8783,x).  States 1 ($8545) is a bare rts. */
void mm2_stage_state_dispatch_l84ee(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs,
                                     const uint8_t *zone_bank_16k,
                                     size_t zone_bank_len)
{
    /* MM2_GA_HAZTRACE heartbeat: this runs once per gameplay frame regardless
     * of whether any object is contact-tested, so a chained arena in which
     * LE55A is never called still reports -- which a probe living only inside
     * LE55A cannot do. */
    mm2_ga_haz_heartbeat(frame);

    /* And in the app's own per-frame stage path -- the FULL intro here, not
     * just the pins: its hand-off to the fight happens at $B1 == 3, which the
     * boss-room loop has already exited by. */
    if (frame != NULL && nmi != NULL && frame->ga_intro_kind != 0u) {
        mm2_gauntlet_custom_intro(frame, nmi);
        mm2_ga_dragon_log(frame, nmi, NULL, 0u);
    }

    if (frame == NULL || nmi == NULL) { return; }

    /* Port: MM1's teleporter (Wily 4; 0 in stock runs).  MM1 goes on to the
     * next scroll segment with an upward scroll (_teleporting,
     * _run_screen_right) and stands Mega Man at ($10, $B4): here he is put
     * at the top of the screen, climbing, so MM2's own up-transition (L8278,
     * the refight rooms' segments link up) scrolls, then placed. */
    if (frame->port_mm1_teleport == 1u) {
        frame->port_mm1_teleport = 2u;
        frame->port_mm1_tp_page  = frame->z20_scroll_x_hi;
        frame->z2c_stage_clear   = 0x09u;
        frame->obj_y_hi_04a0[0]  = 0x02u;
        frame->obj_yvel_hi_0640[0] = 0u;
        frame->obj_yvel_lo_0660[0] = 0u;
        frame->z37_boss_dir = 1u;
        return;
    }
    if (frame->port_mm1_teleport == 2u) {
        if (frame->z20_scroll_x_hi == frame->port_mm1_tp_page) { return; }
        frame->port_mm1_teleport = 0u;
        frame->obj_x_hi_0460[0] = 0x10u;
        frame->obj_x_lo_0480[0] = 0u;
        frame->obj_y_hi_04a0[0] = 0xB4u;
        frame->obj_flags_0420[0] |= 0x40u;
        frame->z2c_stage_clear = 0x06u;
    }

    /* Port: Guts Man's stomp stuns Mega Man, and a refight's intro holds
     * the pad as MM1's forced flag does (MM1; 0 outside an MM1 stage): no
     * input while it lasts. */
    if (frame->mm1obj.stun != 0u ||
        (frame->mm1obj.refight != 0u && frame->mm1obj.bp < 5u) ||   /* refight intro */
        frame->mm1obj.wm_seq != 0u) {                     /* the Wily Machine's death */
        frame->z23_joy1 = 0u;
        frame->z27_anim_phase = 0u;
    }
    /* Port: in MM1 water Mega Man skips every 4th frame (run_megaman.asm:36;
     * the probes in mm2_arena_floor_probe_l8a84 set it); 0 outside an MM1
     * stage. */
    if (frame->port_mm1_water != 0u) {
        if ((nmi->znmi_frame & 3u) == 0u) { return; }
        frame->port_mm1_water = 0u;
    }

    /* Player buster fire — MM2 lets you shoot in any interactive state
     * (walk/run/turn/air/climb = states 3..$0A).  Not during teleport-in
     * (0,1), hurt-knockback (2), or the boss-intro pose ($0B).
     *
     * Fired BEFORE the $2C state handler below: the ROM's player object
     * handler spawns the shot (LD3E0 @ $D422) before the player-Y movement
     * physics (L8B83 @ $8BAB) integrates $04A0 for this frame, so the shot
     * inherits the frame-start (pre-physics) player position.  Firing after
     * the handler made the shot 1px too low, missing 1-pixel weapon hits
     * (verified via ROM write-order hook at frame 1908). */
    if (frame->z2c_stage_clear >= 0x03u && frame->z2c_stage_clear <= 0x0Au) {
        /* On a ladder the ROM's L86BC handler runs in L84EE (before the LDCD0
         * player object handler that spawns the shot) and syncs facing to the
         * pressed L/R on a B-press (L87F2).  The C fires the buster before the
         * state handler, so replicate that facing sync first — otherwise a shot
         * fired the same frame you switch aim direction goes the OLD way. */
        if ((frame->z2c_stage_clear == 0x09u || frame->z2c_stage_clear == 0x0Au) &&
            (frame->z23_joy1 & 0x02u) != 0u) {
            mm2_dir_sync_l87f2(frame, frame->z23_joy1);
        }
        /* L879B: the fire dispatch runs only while B is held; when B is released
         * the ROM resets $AB=0 so the Quick Boomerang's hold counter can't reach
         * $0B and auto-fire.  Without this the boomerang fired every frame. */
        if ((frame->z23_joy1 & 0x02u) != 0u) {
            mm2_player_fire_buster(frame, nmi, cbs);
        } else {
            frame->zab_charge_ctr = 0u;
        }
    }

    if (getenv("MM2_GA_JOY2") != NULL) {
        static unsigned nj;
        nj++;
        if (nj >= 400u && nj < 408u) {
            fprintf(stderr, "  DISPATCH z2c=%02X z23=%02X z27=%02X px=%02X\n",
                    frame->z2c_stage_clear, frame->z23_joy1,
                    frame->z27_anim_phase, frame->obj_x_hi_0460[0]);
        }
    }
    switch (frame->z2c_stage_clear) {
    case 0x00u: stage_state_00(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x01u: /* $8545: rts */ break;
    case 0x02u: stage_state_02(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x03u: stage_state_03(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x04u: stage_state_04(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x05u: stage_state_05(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x06u: stage_state_06(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x07u:
    case 0x08u: stage_state_78(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x09u:
    case 0x0Au: stage_state_86bc(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len); break;
    case 0x0Bu: stage_state_0b(frame); break;
    default: break;
    }
}
