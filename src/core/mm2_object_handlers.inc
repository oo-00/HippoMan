/* mm2_object_handlers.inc — object-type step handlers extracted from
 * mm2_frame_loop.c to keep that file investigable. This is NOT a standalone
 * translation unit: it is #included exactly once by mm2_frame_loop.c so every
 * file-scope static/table/prototype stays shared. Do not compile directly.
 */

/* ── L9A73_t12 ($9A73, bank 0E): rolling/patrol waypoint follower ─────────
 * Tracks a patrol path defined by near/far waypoint tables (L9B43/L9BBB).
 * Advances through a state machine indexed by zone-adjusted x_page offset.
 * On each waypoint match: snaps position, advances state, sets velocity.
 * ROM: sets obj_0150=0x14; uses L9B25/L9B3C/L9B2C/L9B30/L9B34/L9B38 tables.
 * ---------------------------------------------------------------------------*/
bool mm2_type12_update_l9a73(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t zone_adj;
    uint8_t base;
    uint8_t max_state;
    uint8_t y2;
    uint8_t vel_idx;
    uint8_t pos;
    uint8_t vel_data;
    bool killed;
    uint8_t sec;
    uint8_t *p_0150;   /* $0150,x → obj_0150 (A) / obj_0160 (B = platform half-width) */
    uint8_t *p_state;  /* $04E0,x → obj_state_04e0 (A) / obj_size_04f0 (B) */
    uint8_t *p_xpage;  /* $0440,x → obj_x_page_0440 (A) / obj_2_x_page_0450 (B) */
    uint8_t *p_xhi;    /* $0460,x → obj_x_hi_0460 (A) / obj_2_x_hi_0470 (B) */
    uint8_t *p_yhi;    /* $04A0,x → obj_y_hi_04a0 (A) / obj_2_y_hi_04b0 (B) */
    uint8_t *p_xlo;    /* $0480,x → obj_x_lo_0480 (A) / obj_2_x_lo_0490 (B) */
    uint8_t *p_ylo;    /* $04C0,x → obj_y_lo_04c0 (A) / obj_2_y_lo_04d0 (B) */
    uint8_t *p_0160;   /* $0160,x → obj_0160 (A) / obj_0170 (B = platform top-Y) */

    if (frame == NULL || nmi == NULL) return false;

    /* Dual-pool remap (see the L925B / L8CF4 note on the type-$13 handler): this
     * patrol-platform handler is dispatched for the secondary set, so its
     * $01xx/$04xx position/state/scratch fields shift by +$10.  Velocity stays
     * in the shared obj_[xy]vel_* arrays (per the LEEEF contract).  Registering
     * the platform via obj_0160 (half-width) + obj_0170 (top-Y) is what lets the
     * standing scan snap the player to a valid Y instead of vanishing him. */
    sec     = frame->obj_dispatch_secondary;
    p_0150  = sec ? frame->obj_0160          : frame->obj_0150;
    p_state = sec ? frame->obj_size_04f0     : frame->obj_state_04e0;
    p_xpage = sec ? frame->obj_2_x_page_0450 : frame->obj_x_page_0440;
    p_xhi   = sec ? frame->obj_2_x_hi_0470   : frame->obj_x_hi_0460;
    p_yhi   = sec ? frame->obj_2_y_hi_04b0   : frame->obj_y_hi_04a0;
    p_xlo   = sec ? frame->obj_2_x_lo_0490   : frame->obj_x_lo_0480;
    p_ylo   = sec ? frame->obj_2_y_lo_04d0   : frame->obj_y_lo_04c0;
    p_0160  = sec ? frame->obj_0170          : frame->obj_0160;

    p_0150[slot] = 0x14u;

    if (frame->z2a_zone == 7u) {
        zone_adj = (uint8_t)(p_xpage[slot] - 4u);
    } else {
        zone_adj = (uint8_t)(p_xpage[slot] - 0x1Bu);
    }
    if (zone_adj >= 7u) { zone_adj = 0u; }

    base      = k_l9b25_base[zone_adj];
    max_state = k_l9b3c_max[zone_adj];
    y2        = (uint8_t)(base + p_state[slot]);

    if (zone_adj < 3u) {
        pos      = (y2   < MM2_ETBL_LEN_L9B43_NEAR) ? k_l9b43_near[y2]     : 0u;
        vel_data = ((uint8_t)(y2 + 1u) < MM2_ETBL_LEN_L9B43_NEAR)
                    ? k_l9b43_near[(uint8_t)(y2 + 1u)] : 0u;
    } else {
        pos      = (y2   < MM2_ETBL_LEN_L9BBB_FAR)  ? k_l9bbb_far[y2]      : 0u;
        vel_data = ((uint8_t)(y2 + 1u) < MM2_ETBL_LEN_L9BBB_FAR)
                    ? k_l9bbb_far[(uint8_t)(y2 + 1u)]  : 0u;
    }

    {
        bool match = (vel_data & 0x01u)
            ? (p_xhi[slot] == pos)
            : (p_yhi[slot] == pos);

        if (match) {
            p_xlo[slot] = 0u;
            p_ylo[slot] = 0u;
            p_state[slot] = (uint8_t)(p_state[slot] + 2u);
            if (p_state[slot] == max_state) {
                p_state[slot] = 0u;
            }
            y2 = (uint8_t)(base + p_state[slot]);
        }
    }

    if (zone_adj < 3u) {
        vel_idx = ((uint8_t)(y2 + 1u) < MM2_ETBL_LEN_L9B43_NEAR)
                    ? k_l9b43_near[(uint8_t)(y2 + 1u)] : 0u;
    } else {
        vel_idx = ((uint8_t)(y2 + 1u) < MM2_ETBL_LEN_L9BBB_FAR)
                    ? k_l9bbb_far[(uint8_t)(y2 + 1u)]  : 0u;
    }
    if (vel_idx >= 4u) { vel_idx = 0u; }

    *v_ylo(frame, slot) = k_l9b2c_yvel_lo[vel_idx];
    *v_yhi(frame, slot) = k_l9b30_yvel_hi[vel_idx];
    *v_xlo(frame, slot) = k_l9b34_xvel_lo[vel_idx];
    MM2_OFLAGS(frame, slot)   = k_l9b38_flags[vel_idx];

    killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
    if (killed) {
        p_0150[slot] = 0u;
    }
    p_0160[slot] = (uint8_t)(p_yhi[slot] - 4u);
    return killed;
}

/* ── L9DCE_t15 ($9DCE, bank 0E): stationary proximity-kill enemy ──────────
 * Countdown state; dormant when bit5 set; active when player moves past.
 * OAM sprite packing (display only); LEEBA step.
 * Proximity kill: if player within 16px (no blink), set z2c=0 (stage restart).
 * ---------------------------------------------------------------------------*/
bool mm2_type15_update_l9dce(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;

    /* Type $15 is dispatched SECONDARY (mm2_obj_type_dispatch_l92f0 reads
     * obj_2_type_0410, invoked by L925B with obj_dispatch_secondary=1), so the
     * ROM's X register is 16..31 and every "$xxxx,x" access lands in the
     * pool-B field ($xxxx+$10).  The C port must therefore use:
     *   $04E0,x → obj_size_04f0   (countdown; spawn-set from L9D9A)
     *   $0110,x → obj_dead_0120   (home x threshold; spawn-set from L9D66)
     *   $0460,x → obj_2_x_hi_0470 ; $0440,x → obj_2_x_page_0450
     *   $04A0,x → obj_2_y_hi_04b0 ; $0420,x → obj_hp_0430 (via MM2_OFLAGS)
     * The player (slot 0) is a PRIMARY object, so its position stays in pool A
     * (obj_x_hi_0460[0] / obj_y_hi_04a0[0]).  Reading the old pool-A fields
     * (obj_state_04e0/obj_link_0110/obj_x_hi_0460[slot]) — all left at 0 by the
     * secondary spawn — is why beams "mostly don't trigger" (countdown skipped,
     * home=0 → immediate park) and "don't draw across" (garbage PPU address). */
    if (frame->obj_size_04f0[slot] != 0u) {
        frame->obj_size_04f0[slot]--;
        if (frame->obj_size_04f0[slot] == 0u) {
            MM2_OFLAGS(frame, slot) &= 0xDFu;
            mm2_track_queue_push_lc051(frame, 0x27u);
        } else {
            return false;
        }
    }

    if ((MM2_OFLAGS(frame, slot) & 0x20u) == 0u) {
        /* Not dormant: check player position, latch or go active. */
        bool facing_right = (MM2_OFLAGS(frame, slot) & 0x40u) != 0u;
        bool go_active;
        if (!facing_right) {
            go_active = (frame->obj_2_x_hi_0470[slot] >= frame->obj_dead_0120[slot]);
        } else {
            go_active = (frame->obj_2_x_hi_0470[slot] < frame->obj_dead_0120[slot]);
        }
        if (!go_active) {
            /* L9E06: snap x_hi back to the home latch, then go dormant.
             * ROM: lda $0110,x / sta $0460,x  (obj_x_hi = home). */
            frame->obj_2_x_hi_0470[slot] = frame->obj_dead_0120[slot];
            MM2_OFLAGS(frame, slot) |= 0x20u;
        } else {
            /* Active (L9E16): pack the beam's background tile into the
             * LD1F9 Mode-A upload list so the NMI draws it this frame,
             * then run the LEEBA step.
             *   z09 = $0440 (x page → selects nametable)
             *   z08 = $0460 (x hi)
             *   z0a = $04A0 & $F0 (y hi, tile row)
             * LC8EF composes the PPU address into $03B6[hi]/$03BC[lo];
             * the tile ($74/$76) is chosen from the low addr bit and
             * stored to $03C2, then $51 (upload count) is bumped. */
            uint8_t z51 = nmi->z51_sprite_upload_count;
            bool killed;
            if (z51 < 16u) {
                uint8_t z09 = frame->obj_2_x_page_0450[slot];
                uint8_t z08 = frame->obj_2_x_hi_0470[slot];
                uint8_t z0a = (uint8_t)(frame->obj_2_y_hi_04b0[slot] & 0xF0u);
                uint8_t tile;
                mm2_oam_pack_lc8ef(z51, z08, z09, z0a,
                                   nmi->nmi_ld1f9_x_03bb,
                                   nmi->nmi_ld1f9_y_03b5, NULL);
                tile = ((nmi->nmi_ld1f9_x_03bb[z51] & 0x01u) != 0u)
                           ? 0x76u : 0x74u;
                nmi->nmi_ld1f9_tile_03c1[z51] = tile;
                nmi->z51_sprite_upload_count = (uint8_t)(z51 + 1u);
            }
            killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
            if (killed) {
                MM2_OFLAGS(frame, slot) = (uint8_t)(
                    (MM2_OFLAGS(frame, slot) << 1u) | 0x20u);
            }
            /* Fall through to proximity check below. */
        }
    }

    /* Proximity kill check. */
    if (frame->z4b_blink_ctr == 0u) {
        uint8_t dy = frame->obj_2_y_hi_04b0[slot];
        uint8_t py = frame->obj_y_hi_04a0[0];
        uint8_t ydiff = (dy >= py) ? (uint8_t)(dy - py) : (uint8_t)(py - dy);
        if (ydiff < 0x10u) {
            bool facing_right = (MM2_OFLAGS(frame, slot) & 0x40u) != 0u;
            bool kill;
            if (frame->port_wide_spawn != 0u) {
                /* Port (WIDE SPAWN): a beam can now be live a page away
                 * from Mega Man, so the tip is compared with the pages. */
                long bx = (long)frame->obj_2_x_page_0450[slot] * 256L + frame->obj_2_x_hi_0470[slot];
                long px = (long)frame->obj_x_page_0440[0] * 256L + frame->obj_x_hi_0460[0];
                kill = !facing_right ? (bx < px) : (bx >= px);
            } else if (!facing_right) {
                kill = (frame->obj_2_x_hi_0470[slot] < frame->obj_x_hi_0460[0]);
            } else {
                kill = (frame->obj_2_x_hi_0470[slot] >= frame->obj_x_hi_0460[0]);
            }
            if (kill) {
                /* L9E79: lda #$00 / sta $2C / jmp LC10B — proximity kill
                 * triggers the death explosion + stage restart.  Setting
                 * z2c=0 alone (warp-land) without LC10B would trap the
                 * player forever waiting for the teleport-in animation. */
                frame->z2c_stage_clear = 0u;
                if (cbs != NULL && cbs->nmi_io != NULL) {
                    mm2_stage_restart_lc10b(frame, nmi, cbs->nmi_io, cbs);
                }
                return false;
            }
        }
    }
    return false;
}

/* ── ROM table for L9F22_t17 ─────────────────────────────────────────────*/
static const uint8_t k_l9fcc_anim_clear[5] = { 0x00, 0x02, 0x00, 0x00, 0x00 };

/* ── L9F22_t17 ($9F22, bank 0E): swinging pendulum / aimed projectile ─────
 * Phase 0 (link==0): XY-collision; if state==0: init swing velocities, link=1.
 * Phase 1 (link==1): dist check; on dist<0: transition to link=2, state=$3E.
 * Phase 2-4 (link>=2): on state==0: aim+spawn type-$18; advance link (wrap 4→0).
 * Tick: dec state; clear draw per k_l9fcc_anim_clear; LEEBA step.
 * ---------------------------------------------------------------------------*/
bool mm2_type17_update_l9f22(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    int sec;
    uint8_t *p_state, *p_link, ai, z04;

    if (frame == NULL || nmi == NULL) return false;

    /* L925B dispatches this enemy at X=16+slot, so $04E0,X/$0110,X/$06A0,X/
     * $0680,X resolve to the secondary pool ($04F0/$0120/[16+slot]). */
    sec = frame->obj_dispatch_secondary != 0;
    p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];
    p_link  = sec ? &frame->obj_dead_0120[slot] : &frame->obj_link_0110[slot];
    ai = sec ? (uint8_t)(16u + slot) : slot;

    z04 = *v_yhi(frame, slot);                       /* 9F22: lda $0640,x; sta $04 */
    mm2_xy_collision_lf0cf(frame, slot, 0x0Cu, 0x10u, frame->collision_bank_16k);

    if (*p_link == 0u && *p_state == 0u) {
        *v_xlo(frame, slot) = 0xC0u;
        *v_ylo(frame, slot) = 0xC0u;
        *v_yhi(frame, slot) = 0x04u;
        z04 = 0x04u;                                 /* 9F49: sta $04 (no state write) */
        mm2_facing_dist_lefee(frame, slot);
        (*p_link)++;
        frame->obj_anim_06a0[ai] = 0x01u;
    }

    if (*p_link == 1u) {
        /* 9F5D: bpl (skip unless yvel_hi@entry negative) / 9F61: beq (need collision) */
        if ((int8_t)z04 < 0 && frame->z00_col_result != 0u) {
            *v_xlo(frame, slot) = 0u;
            (*p_link)++;
            *p_state = 0x3Eu;
            frame->obj_anim_06a0[ai] = 0x03u;
        }
    } else if (*p_link >= 2u) {
        if (*p_state == 0u) {
            mm2_facing_dist_lefee(frame, slot);
            {
                uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x18u, cbs);
                if (sy != 0xFFu) {
                    /* 9F88-9A: aim the CHILD (X=Y+$10); $09=02 hi, $08=0C lo */
                    mm2_aim_velocity_lf197(frame, sy, 0x0Cu, 0x02u);
                }
            }
            *p_state = 0x3Eu;
            (*p_link)++;
            if (*p_link == 5u) {
                *p_link = 0u;
            }
        }
    }

    (*p_state)--;
    {
        uint8_t link = *p_link;
        uint8_t anim = frame->obj_anim_06a0[ai];
        uint8_t clear_val = (link < 5u) ? k_l9fcc_anim_clear[link] : 0u;
        if (anim == clear_val) {
            frame->obj_draw_0680[ai] = 0u;
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ── ROM tables for L9FD1_t19 ────────────────────────────────────────────*/
static const uint8_t k_la108[6] = { 0x08, 0x2C, 0x12, 0x08, 0x20, 0x20 };
static const uint8_t k_la10e_xdelta[16] = {
    0xFC,0xFC,0x14,0x1C,0x2C,0xF4,0x04,0x0C,
    0x14,0x24,0xF4,0x04,0x14,0x2C,0x2C,0x04
};
static const uint8_t k_la122_ydelta[16] = {
    0xF8,0x10,0x08,0xF0,0xF8,0x00,0xE8,0x10,
    0xF8,0x08,0x08,0xF8,0x00,0xE8,0x08,0x00
};

/* ── L9FD1_t19 ($9FD1, bank 0E): heavy enemy with detachable secondary ───
 * spawn_06c0==0: spawn 5 type-6 secondaries (LA06B/LA07B path).
 * spawn_06c0!=0: update pattern bytes, manage linked secondary via LEFB3.
 * ---------------------------------------------------------------------------*/
bool mm2_type19_update_l9fd1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    int sec;
    uint8_t *p_06c0, *p_0660, *p_0620, *p_0600, *p_state, *p_type, *p_0100, *p_00f0;
    uint8_t ai;

    if (frame == NULL || nmi == NULL) return false;

    /* Dispatched secondary (X=16+slot): parent $xxx0,X accesses resolve to the
     * pool-B fields ($06C0,X→$06D0, $0660,X→$0670, $0620,X→$0630, $0600,X→
     * $0610, $04E0,X→$04F0, $0400,X→$0410, $0100,X→$0110, $00F0,X→$0100),
     * $06A0/$0680,X are [16+slot]. Child (Y=0..15) accesses already index the
     * pool-B arrays directly. */
    sec = frame->obj_dispatch_secondary != 0;
    p_06c0  = sec ? &frame->obj_06d0[slot]              : &frame->obj_spawn_06c0[slot];
    p_0660  = sec ? &frame->obj_hitbox_y_cmp_0670[slot] : &frame->obj_yvel_lo_0660[slot];
    p_0620  = sec ? &frame->obj_hitbox_x_ref_0630[slot] : &frame->obj_xvel_lo_0620[slot];
    p_0600  = sec ? &frame->obj_hitbox_mask_0610[slot]  : &frame->obj_xvel_hi_0600[slot];
    p_state = sec ? &frame->obj_size_04f0[slot]         : &frame->obj_state_04e0[slot];
    p_type  = sec ? &frame->obj_2_type_0410[slot]       : &frame->obj_type_0400[slot];
    p_0100  = sec ? &frame->obj_link_0110[slot]         : &frame->obj_0100[slot];
    p_00f0  = sec ? &frame->obj_0100[slot]              : &frame->obj_00f0[slot];
    ai = sec ? (uint8_t)(16u + slot) : slot;

    if (*p_06c0 == 0u) {
        /* LA06B path: no secondary attached. */
        frame->obj_anim_06a0[ai] = 0u;
        frame->obj_draw_0680[ai] = 0u;

        if (*p_0620 != 0u) {
            (*p_0620)--;
            return false;
        }

        /* LA07B: spawn up to 5 type-6 secondaries. */
        {
            uint8_t i;
            mm2_track_queue_push_lc051(frame, 0x2Bu);
            for (i = 0u; i < 5u; i++) {
                uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x06u, cbs);
                if (sy != 0xFFu) {
                    frame->obj_2_x_hi_0470[sy] =
                        (uint8_t)(frame->obj_2_x_hi_0470[sy] + k_la10e_xdelta[sy]);
                    frame->obj_2_y_hi_04b0[sy] =
                        (uint8_t)(frame->obj_2_y_hi_04b0[sy] + k_la122_ydelta[sy]);
                }
            }
        }

        /* LA0B4: advance state. */
        (*p_state)++;

        if (*p_state == 8u) {
            uint8_t found_y;
            found_y = mm2_find_active_secondary_lf010(frame, 0x1Au);
            if (found_y != 0xFFu) {
                frame->obj_hp_0430[found_y] = 0u;
                frame->obj_0100[found_y]    = 0xFFu;
            }
            found_y = mm2_find_active_secondary_lf010(frame, 0x1Cu);
            if (found_y != 0xFFu) {
                frame->obj_size_04f0[found_y] = 0xFFu;
            }
            {
                found_y = mm2_find_active_secondary_lf010(frame, 0x2Eu);
                while (found_y != 0xFFu) {
                    uint8_t new_y;
                    frame->obj_hp_0430[found_y]  = 0u;
                    frame->obj_0130[found_y]     = 0xFFu;
                    new_y = frame->obj_dead_0120[found_y];
                    *mm2_spawn_gate_0140(frame, new_y) = 0u;
                    found_y = mm2_find_active_secondary_lf010(frame, 0x2Eu);
                }
            }
            *p_00f0 = 0x2Eu;
            MM2_OFLAGS(frame, slot) >>= 1u;
        }

        *p_0620 = 8u;
        (*p_0620)--;
        return false;
    }

    /* L9FDB: secondary attached. */
    {
        uint8_t spawn_val = *p_06c0;
        uint8_t y_idx     = (spawn_val == *p_0660) ? 2u : 5u;
        uint8_t xi;

        *p_0660 = spawn_val;

        /* Write 4 bytes from LA108[y..y-3] into obj_pattern_0356[15..12]. */
        for (xi = 0u; xi < 4u; xi++) {
            uint8_t pat_idx = (uint8_t)(15u - xi);
            uint8_t tbl_y   = (uint8_t)(y_idx - xi);  /* may wrap to 0xFF */
            frame->obj_pattern_0356[pat_idx] =
                (tbl_y < 6u) ? k_la108[tbl_y] : 0xD0u;
        }
    }

    /* L9FE7 / active path. */
    {
        bool killed;

        if (*p_0620 != 0u) {
            goto t19_la02b;             /* 9FF8: BNE $A02B — anim check (no state dec) */
        }
        frame->obj_anim_06a0[ai] = 0x01u;   /* 9FFA */
        frame->obj_draw_0680[ai] = 0u;      /* 9FFF */
        if (*p_state != 0u) {
            (*p_state)--;               /* A007 BNE A028 → A028: DEC $04E0,x */
            goto t19_la02b;             /* falls into A02B anim check (anim==1 → A050) */
        }
        /* A009: state==0 — fire type-1B. */
        {
            uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x1Bu, cbs);
            if (sy != 0xFFu) {
                frame->obj_2_y_hi_04b0[sy] =
                    (uint8_t)(frame->obj_2_y_hi_04b0[sy] + 0x0Cu);  /* A010-A016 */
            }
        }
        *p_state = 0x02u;               /* A019 */
        (*p_0600)--;                    /* A01E: DEC $0600,x */
        if (*p_0600 != 0u) {
            goto t19_la050;             /* A021: BNE $A050 */
        }
        (*p_0620)++;                    /* A023: INC $0620,x */
        goto t19_la050;                 /* A026: BNE $A050 (always) */

    t19_la02b:                          /* A02B — NOTE: no state decrement here */
        if (frame->obj_anim_06a0[ai] != 0u) {
            goto t19_la050;             /* A02E: BNE $A050 */
        }
        /* A030: anim==0 — reload burst counters. */
        {
            uint8_t z4a3 = frame->z4a_weapon_sub & 0x03u;
            *p_0620 = 0u;               /* A030 */
            *p_0600 = 3u;               /* A035 */
            if (z4a3 != 0u) {
                *p_0600 <<= 1u;         /* A040: ASL $0600,x */
                if ((z4a3 & 0x01u) == 0u) {
                    *p_0600 = (uint8_t)(*p_0600 + 3u);   /* A047-A04D */
                }
            }
        }

    t19_la050:                          /* A050 */
        killed = mm2_object_step_lefb3(frame, nmi, slot, cbs);
        if (killed) {
            MM2_OFLAGS(frame, slot)   = 0x80u;   /* A055 */
            *p_type                   = 0x19u;   /* A05A */
            *p_state                  = 0u;      /* A05F */
            *p_0620                   = 0u;      /* A064 */
            *p_0100                   = 0u;      /* A067 */
        }
        return killed;
    }
}

/* ── ROM tables for LA169_t1C ────────────────────────────────────────────*/
/* 16 B, from the player's assets (MM2_ETBL_LA269_YTARGET); bound in fl_bind_tables. */
static const uint8_t *k_la269_ytarget;
/* 8 B, from the player's assets (MM2_ETBL_LA26C_YADJ); bound in fl_bind_tables. */
static const uint8_t *k_la26c_yadj;
/* 8 B, from the player's assets (MM2_ETBL_LA270_XADJ); bound in fl_bind_tables. */
static const uint8_t *k_la270_xadj;

/* ── LA169_t1C ($A169, bank 0E): stationary turret ───────────────────────
 * Checks if y_hi matches zone-dependent target (LA269 table).
 * On mismatch: snap X to player, clear display, LEEBA.
 * On match (LA18C): yvel=0, LEFB3 hover, OAM pack (display), fire pattern.
 * When anim==3 and state==0: spawn type-$19 (shot) and type-$1A (timer).
 * ---------------------------------------------------------------------------*/
bool mm2_type1c_update_la169(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    int sec;
    uint8_t *p_xpage, *p_yhi, *p_xhi, *p_state, *p_yvel_hi, ai;
    uint8_t zone_idx;
    uint8_t y_target;

    if (frame == NULL || nmi == NULL) return false;

    /* Dispatched secondary (X=16+slot): $0440/$04A0/$0460/$04E0/$04C0,X resolve
     * to the pool-B fields; $06A0/$0680,X are [16+slot]; $0640,X is the physical
     * yvel_hi ($0650+slot) seeded by LD77C. */
    sec = frame->obj_dispatch_secondary != 0;
    p_xpage   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    p_yhi     = sec ? &frame->obj_2_y_hi_04b0[slot]   : &frame->obj_y_hi_04a0[slot];
    p_xhi     = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    p_state   = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    p_yvel_hi = sec ? &frame->obj_hitbox_x_cmp_0650[slot] : &frame->obj_yvel_hi_0640[slot];
    ai = sec ? (uint8_t)(16u + slot) : slot;

    zone_idx = (uint8_t)(*p_xpage - 6u);
    if (zone_idx >= 16u) { zone_idx = 0u; }
    y_target = k_la269_ytarget[zone_idx];

    if (*p_yhi != y_target) {
        MM2_OFLAGS(frame, slot) &= 0xDFu;
        frame->obj_anim_06a0[ai]  = 0u;
        frame->obj_draw_0680[ai]  = 0u;
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    /* LA18C: at target Y — stop descent (clear yvel_hi) and hover/fire. */
    *p_yvel_hi = 0u;
    (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);

    /* OAM pack (display only — local buffers, output discarded). */
    {
        uint8_t anim = frame->obj_anim_06a0[ai];
        uint8_t z09  = *p_xpage;
        uint8_t z0a  = (uint8_t)((*p_yhi
                         + (anim < 8u ? k_la26c_yadj[anim] : 0u)) & 0xE0u);
        uint8_t z08  = (uint8_t)((*p_xhi
                         + (anim < 8u ? k_la270_xadj[anim] : 0u)) & 0xE0u);
        uint8_t buf_03bc[16]; uint8_t buf_03b6[16]; uint8_t z0b;
        uint8_t buf_03c2[16]; uint8_t buf_03c8[16];
        uint8_t buf_03ce[16]; uint8_t buf_03d4[16];
        /* Both LC8EF ($C8EF: ldx $51) and LC91B ($C91B: ldx $51) index their
         * output buffers by $51, NOT by the object slot -- and the queue append
         * below reads $03B6/$03BC/$03C2/$03C8 ABSOLUTELY, i.e. element 0.
         * (Measured at $A1B4 on woodman: $51 = 00, and inputs $08=A0 $09=06
         * $0A=80 yield $03B6=22 $03BC=14 $03C2=23 $03C8=E5 -- PPU $2214 with
         * its attribute at $23E5, matching the ROM's own writes.)  Passing
         * `slot` here wrote element 15 of buffers whose element 0 was then
         * read back unset -- and, since buf_03b6 was a scalar, out of bounds. */
        uint8_t z51 = nmi->z51_sprite_upload_count;
        if (z51 >= 16u) { z51 = 0u; }
        memset(buf_03bc, 0, sizeof(buf_03bc));
        memset(buf_03b6, 0, sizeof(buf_03b6));
        memset(buf_03c2, 0, sizeof(buf_03c2));
        memset(buf_03c8, 0, sizeof(buf_03c8));
        /* Signature is (z51_idx, z08, z09, z0a): $03BC = ((z0a & $F8) << 2)
         * | (z08 >> 3), so the arguments must not be swapped. */
        mm2_oam_pack_lc8ef(z51, z08, z09, z0a, buf_03bc, buf_03b6, &z0b);
        mm2_oam_mask_lc91b(z0b, z08, z09, z0a, z51,
                           buf_03c2, buf_03c8, buf_03ce, buf_03d4);

        /* $A1BA-$A209: append this cell to the LD11B mode-A screen-update
         * queue.  $0300/$0304/$0308/$030C/$0310/$0350 are NOT OAM -- they are
         * that queue, and $1B is its count.  This enemy (Wood Man's assembling
         * robot dog) is drawn into the BACKGROUND, one 2x2-metatile cell per
         * frame, so omitting these writes left it invisible: woodman C f3995
         * onward kept 40 stale tiles for the rest of the tape.
         *
         *   ldy $1B
         *   lda $03B6 / sta $0300,y     lda $03BC / sta $0304,y
         *   lda $03C2 / sta $0308,y     lda $03C8 / sta $030C,y
         *   lda #$FF  / sta $0350,y
         *   tya / asl x4 / tay          ; y*16 = stream offset
         *   [$A1DF] pla -> $00          ; the anim pushed at $A197
         *   ldx $2B / lda $04E0,x / cmp #$FF / bne + ; state $FF selects the
         *   clc / lda $00 / adc #$04 / sta $00      ; four ERASE frames
         *   lda $00 / asl x4 / tax
         *   16x: lda $A274,x / sta $0310,y / inx / iny
         *   inc $1B
         *
         * $A274 holds eight 16-byte cells: 0-3 draw the dog, 4-7 erase it. */
        {
            /* 128 B, from the player's assets. */
            const uint8_t *k_la274_cells = fl_table(MM2_ETBL_LA274_CELLS);
            uint8_t q = nmi->z1b_screen_update_count;
            if (q < 4u) {
                uint8_t idx = anim;
                uint8_t i;
                if (*p_state == 0xFFu) { idx = (uint8_t)(idx + 4u); }
                if (idx < 8u) {
                    nmi->nmi_ld11b_hdr_0300[q]  = buf_03b6[0];
                    nmi->nmi_ld11b_hdr_0304[q]  = buf_03bc[0];
                    nmi->nmi_ld11b_addr_0308[q] = buf_03c2[0];
                    nmi->nmi_ld11b_addr_030c[q] = buf_03c8[0];
                    nmi->nmi_ld11b_seed_0350[q] = 0xFFu;
                    for (i = 0u; i < 16u; i++) {
                        nmi->nmi_ld11b_stream_0310[(uint8_t)(q * 16u + i)] =
                            k_la274_cells[(uint8_t)(idx * 16u + i)];
                    }
                    nmi->z1b_screen_update_count = (uint8_t)(q + 1u);
                }
            }
        }
    }

    /* Fire pattern: anim==3 and state==0. */
    if (frame->obj_anim_06a0[ai] == 3u && *p_state == 0u) {
        uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x19u, cbs);
        uint8_t y0 = (sy != 0xFFu) ? sy : 0u;
        frame->obj_size_04f0[y0]        = 0x08u;
        frame->obj_hitbox_mask_0610[y0] = 0x03u;
        if (sec) { frame->obj_2_y_lo_04d0[slot] = 0x14u; }
        else     { frame->obj_y_lo_04c0[slot]  = 0x14u; }
        if ((frame->z4a_weapon_sub & 0x03u) != 0u) {
            frame->obj_hitbox_mask_0610[y0] <<= 1u;
            if ((frame->z4a_weapon_sub & 0x01u) == 0u) {
                frame->obj_hitbox_mask_0610[y0] =
                    (uint8_t)(frame->obj_hitbox_mask_0610[y0] + 3u);
            }
        }
        sy = mm2_spawn_obj_lf159(frame, nmi, 0x1Au, cbs);
        if (sy != 0xFFu) {
            frame->obj_2_x_hi_0470[sy] =
                (uint8_t)(frame->obj_2_x_hi_0470[sy] + 0x2Fu);
            frame->obj_2_y_hi_04b0[sy] =
                (uint8_t)(frame->obj_2_y_hi_04b0[sy] - 0x0Cu);
        }
        (*p_state)++;
        MM2_OFLAGS(frame, slot) = 0xA0u;
    }
    return false;
}

/* ── LA3ED_t1E ($A3ED, bank 0E): X-locked patrol with secondary guard ─────
 * If xvel_lo==0: check for secondary guard (l95b5). If none: initiate patrol.
 * Locks own X to player X; spawns type-$1F secondary; waits state timer.
 * ---------------------------------------------------------------------------*/
bool mm2_type1e_update_la3ed(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec;
    uint8_t *p_xhi, *p_xpg, *p_state;

    if (frame == NULL || nmi == NULL) return false;

    /* Secondary dispatch (L925B, X=16+slot): $0460/$0440/$04E0/$0620,x resolve
     * to the pool-B / physical bytes.  Reading pool-A left the patrol's tracked
     * X and state timer in dead primary slots, so the chicken never re-homed to
     * the player and spawned off-screen (culled before it could run/jump). */
    sec     = frame->obj_dispatch_secondary;
    p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    p_xpg   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];

    if (*v_xlo(frame, slot) == 0u) {
        if (l95b5_find_active_with_hitbox(frame, slot, 0x1Eu)) {
            return true;
        }
    }

    /* LA3FA: snap X to player slot-0. */
    *p_xhi = frame->obj_x_hi_0460[0];
    *p_xpg = frame->obj_x_page_0440[0];

    if (*p_state == 0u) {
        if (!l96cf_count_active(frame, 0x1Fu, 1u)) {
            uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x1Fu, cbs);
            if (sy != 0xFFu) {
                uint8_t x_orig = frame->obj_2_x_hi_0470[sy];
                frame->obj_2_x_hi_0470[sy] = (uint8_t)(x_orig + 0x78u);
                frame->obj_2_x_page_0450[sy] =
                    (uint8_t)(frame->obj_2_x_page_0450[sy]
                               + (frame->obj_2_x_hi_0470[sy] < x_orig ? 1u : 0u));
                {
                    uint8_t py = frame->obj_y_hi_04a0[0];
                    frame->obj_2_y_hi_04b0[sy] =
                        (py >= 0x2Cu) ? (uint8_t)(py - 0x2Cu) : 0x08u;
                }
            }
        }
        *p_state = 0x1Fu;
    }

    (*p_state)--;
    return false;
}

/* ── ROM table for LA4C2_t23 ─────────────────────────────────────────────*/
static const uint8_t k_la556_timer[4] = { 0x12, 0x1F, 0x1F, 0x3D };

/* ── LA4C2_t23 ($A4C2, bank 0E): floating bomb-dropper ──────────────────
 * Init: state=$6E, flags=$83, spawn type-$26 guard if none active.
 * Active: count down state; on state==0+anim==4+draw==0: fire shot type-$24.
 * LEFB3 step; on LEFB3 kill: if type-$23 active, spawn type-$28.
 * ---------------------------------------------------------------------------*/
bool mm2_type23_update_la4c2(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;

    /* Dispatched SECONDARY (X = 16 + slot), so $0620,x/$04E0,x/$06A0,x/$0680,x
     * alias the pool-B fields: obj_hitbox_x_ref_0630 (the $0620,x init flag),
     * obj_size_04f0 (state), and obj_anim_06a0/obj_draw_0680 at [16+slot].  The
     * old pool-A reads never saw the animation engine's frame-4 fire cue, so
     * the maker never spawned its type-$24 changkey. */
    if (frame->obj_hitbox_x_ref_0630[slot] == 0u) {
        /* Init.  ORDER MATTERS: the ROM clears the active flag ($0420,x=0),
         * counts OTHER active type-$23 (L96CF while THIS slot is inactive), and
         * only THEN sets flags=$83.  Setting $83 first makes L96CF count this
         * slot itself, so the count of 1 is always satisfied and the type-$26
         * emitter is never spawned (LA4C2). */
        bool have_other;
        frame->obj_size_04f0[slot]         = 0x6Eu;
        frame->obj_hitbox_x_ref_0630[slot] = 1u;
        MM2_OFLAGS(frame, slot)   = 0u;
        have_other = l96cf_count_active(frame, 0x23u, 1u);
        MM2_OFLAGS(frame, slot)   = 0x83u;
        if (!have_other) {
            (void)mm2_spawn_obj_lf159(frame, nmi, 0x26u, cbs);
        }
        goto t23_la541;
    }

    if (frame->obj_size_04f0[slot] != 0u) {
        if (frame->obj_anim_06a0[16 + slot] == 2u) {
            frame->obj_anim_06a0[16 + slot] = 0u;
        }
        goto t23_la541;
    }

    /* state==0: check fire condition. */
    if (frame->obj_anim_06a0[16 + slot] != 4u ||
        frame->obj_draw_0680[16 + slot] != 0u) {
        goto t23_la544;
    }

    {
        uint8_t dist = mm2_facing_dist_lefee(frame, slot);
        uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x24u, cbs);
        if (sy != 0xFFu) {
            /* ROM `lda $4A / and #$1F` uses the masked PRNG value but does NOT
             * store it back — only the NMI $D0C6 writes $4A.  The old write-back
             * corrupted the PRNG and broke later drop rolls. */
            uint8_t rnd = (uint8_t)(frame->z4a_weapon_sub & 0x1Fu);
            /* LEFEE stored the player distance in $00 (its return value); the C
             * helper does not mirror it into z00_col_result, so use the return. */
            uint8_t v = (uint8_t)(dist - rnd);
            frame->obj_hitbox_mask_0610[sy]  = (uint8_t)(v >> 5u);
            frame->obj_hitbox_x_ref_0630[sy] = (uint8_t)(v << 3u);
        }
    }
    {
        uint8_t z4a3 = frame->z4a_weapon_sub & 0x03u;
        frame->obj_size_04f0[slot] = k_la556_timer[z4a3];
    }

t23_la541:
    frame->obj_size_04f0[slot]--;
t23_la544:
    {
        bool killed = mm2_object_step_lefb3(frame, nmi, slot, cbs);
        if (killed) {
            /* LA544 tail: on kill, spawn the type-$28 tail segment ONLY when NO
             * other active type-$23 remains.  LF010 returns carry-clear (found)
             * → the ROM's `bcc LA555` SKIPS the spawn, so spawn iff NOT found. */
            uint8_t found = mm2_find_active_secondary_lf010(frame, 0x23u);
            if (found == 0xFFu) {
                (void)mm2_spawn_obj_lf159(frame, nmi, 0x28u, cbs);
            }
        }
        return killed;
    }
}

/* ── LA62A_t29 ($A62A, bank 0E): crawler with linked secondary ───────────
 * Phase 0: count to $3E, spawn type-$2A secondary; link = secondary slot.
 * Phase 1-3: wait for |dy|<$20, set hitbox, advance state → flags=$87.
 * Phase 4+: secondary follows primary Y-$20; XY-collision+fire; LEEBA.
 * ---------------------------------------------------------------------------*/
bool mm2_type29_update_la62a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *p_link, *p_state, *p_yhi, *p_xhi, *p_xpg, *p_xvlo, *p_xvhi;

    if (frame == NULL || nmi == NULL) return false;

    /* Pierrobot body — dispatched SECONDARY (L925B, X=16+slot).  ROM $0110,x is
     * the pool-B link obj_dead_0120[slot] (holds the wheel's slot, or $FF),
     * $04E0,x the state obj_size_04f0[slot], $04A0/$0460/$0440,x the pool-B
     * position bytes, and $0620/$0600,x the physical Xvel obj_hitbox_x_ref_0630/
     * obj_hitbox_mask_0610 that LEEBA reads (type $29 is in the physical list).
     * Reading pool-A left obj_link_0110 (the LE5EC-wiped strike latch) so the
     * body respawned its wheel every frame, never fell/landed, and never rode. */
    p_link  = &frame->obj_dead_0120[slot];
    p_state = &frame->obj_size_04f0[slot];
    p_yhi   = &frame->obj_2_y_hi_04b0[slot];
    p_xhi   = &frame->obj_2_x_hi_0470[slot];
    p_xpg   = &frame->obj_2_x_page_0450[slot];
    p_xvlo  = &frame->obj_hitbox_x_ref_0630[slot];
    p_xvhi  = &frame->obj_hitbox_mask_0610[slot];

    if (*p_link == 0u) {
        (*p_state)++;
        if (*p_state == 0x3Eu) {
            uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x2Au, cbs);
            if (sy != 0xFFu) {
                frame->obj_2_y_hi_04b0[sy]  = 0x08u;
                /* $A645: lda $2B / sta $0120,y -- the child's link holds the
                 * PARENT'S ROM INDEX, and under the L925B secondary dispatch
                 * $2B is 16+slot.  The port keeps z2b_spawn_timer as a logical
                 * 0..15 slot (LF160 needs it that way), so bias it here.  The
                 * value is read back as an index into the 32-byte $0140 gate
                 * table (LEF9E / $A0EE), so the unbiased one cleared the wrong
                 * half -- fullDifficult f7449, $0120 = $0F where the ROM has
                 * $1F.  Same class as the Pipi->egg link at LAC1E. */
                frame->obj_dead_0120[sy]     =
                    frame->obj_dispatch_secondary
                        ? (uint8_t)(16u + frame->z2b_spawn_timer)
                        : frame->z2b_spawn_timer;
                /* $A64A: tya / sta $0110,x -- the PARENT's link holds the
                 * child's raw slot, unbiased. */
                *p_link                      = sy;
            }
            *p_state = 0u;
        }
        return mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }

    {
        uint8_t link = *p_link;

        if (link != 0xFFu && *p_state < 4u) {
            uint8_t dy = (uint8_t)(*p_yhi - frame->obj_2_y_hi_04b0[link]);
            if (dy >= 0x20u) {
                return mm2_object_step_lefb3(frame, nmi, slot, cbs);
            }
            frame->obj_hitbox_y_cmp_0670[link] = 0xD4u;
            frame->obj_hitbox_x_cmp_0650[link]  = 0x02u;
            (*p_state)++;
            if (*p_state < 4u) {
                return mm2_object_step_lefb3(frame, nmi, slot, cbs);
            }
            MM2_OFLAGS(frame, slot) = 0x87u;
        }

        if (link != 0xFFu && *p_state >= 4u) {
            frame->obj_2_y_hi_04b0[link]   = (uint8_t)(*p_yhi - 0x20u);
            frame->obj_2_x_hi_0470[link]   = *p_xhi;
            frame->obj_2_x_page_0450[link] = *p_xpg;
            frame->obj_hitbox_x_cmp_0650[link] = 0u;
        }
    }

    {
        uint8_t x_hi_before = *p_xhi;
        mm2_xy_collision_lf0cf(frame, slot, 0x0Fu, 0x0Eu,
                                frame->collision_bank_16k);

        if (*p_state == 4u && frame->z00_col_result != 0u) {
            mm2_facing_dist_lefee(frame, slot);
            *p_xvlo = 0x47u;
            *p_xvhi = 0x01u;
            (*p_state)++;
        }
        if (*p_xhi != x_hi_before) {
            MM2_OFLAGS(frame, slot) ^= 0x40u;
        }
    }

    {
        bool killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
        if (killed) {
            uint8_t link = *p_link;
            if (link != 0xFFu) {
                frame->obj_dead_0120[link]         = 0xFFu;
                frame->obj_hitbox_y_cmp_0670[link] = 0xD4u;
                frame->obj_hitbox_x_cmp_0650[link]  = 0x02u;
            }
        }
        return killed;
    }
}

/* ── ROM tables for LA877 / LA8EA_t31 ───────────────────────────────────*/
static const uint8_t k_la9b7_yoff[3]  = { 0xF0, 0x10, 0x20 };
static const uint8_t k_la9ba_xmask[3] = { 0x03, 0x02, 0x01 };
static const uint8_t k_la9bd_ymask[3] = { 0x00, 0x40, 0x00 };
static const uint8_t k_la9c0_size[3]  = { 0x01, 0x06, 0x0B };

/* ── LA877 ($A877, bank 0E): shared burst-spawn helper for t31/t38 ───────
 * XY collision; fix anim 0x0F→0x0E; count down state;
 * on reaching 0: spawn 3 type-$33 secondaries with offsets+size from LA9C0.
 * Link==4: slide slot upward and reset. LEEBA step.
 * Called via jmp from LA8EA_t31 when bit3 of flags is set.
 * ---------------------------------------------------------------------------*/
static bool la877_helper(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* Callers (t31 bit3-burst, t38) run under the L925B secondary dispatch, so
     * ROM $04E0/$0110/$04A0/$06A0/$0680,x alias the pool-B state/link/Y/anim/
     * draw bytes.  Velocity ($0620,x) is routed via v_xlo (physical for the
     * migrated types $31/$38, so LEEEF integrates the post-burst charge). */
    uint8_t  sec     = frame->obj_dispatch_secondary;
    uint8_t *p_state = sec ? &frame->obj_size_04f0[slot]  : &frame->obj_state_04e0[slot];
    uint8_t *p_link  = sec ? &frame->obj_dead_0120[slot]  : &frame->obj_link_0110[slot];
    uint8_t *p_yhi   = sec ? &frame->obj_2_y_hi_04b0[slot] : &frame->obj_y_hi_04a0[slot];
    uint8_t  aidx    = sec ? (uint8_t)(16u + slot) : slot;

    mm2_xy_collision_lf0cf(frame, slot, 0x07u, 0x08u, frame->collision_bank_16k);

    if (frame->obj_anim_06a0[aidx] == 0x0Fu) {
        frame->obj_anim_06a0[aidx] = 0x0Eu;
    }

    /* ROM A88E: spawn the 3 reforming blocks ONLY on the state 1->0 DEC edge
     * (LDA $04E0,X; BEQ skip; DEC $04E0,X; BNE skip).  Spawning while state is
     * already 0 (as the C did in an else-branch) reforms Blocky every frame and
     * floods the pool with $33 shards during the Difficult-mode rebuild. */
    if (*p_state != 0u) {
        (*p_state)--;
        if (*p_state == 0u) {
            int8_t idx = 2;
            for (; idx >= 0; idx--) {
                uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x33u, cbs);
                if (sy == 0xFFu) { break; }
                frame->obj_2_y_hi_04b0[sy]  = 0xE0u;
                frame->obj_hp_0430[sy]      = 0xA8u;
                frame->obj_size_04f0[sy]    = k_la9c0_size[(uint8_t)idx];
                /* $A8B5: ldx $2B / txa / sta $0120,y -- the parent's PHYSICAL
                 * index, as at LA645.  LA9EC's positive-link path reads it
                 * back as one. */
                frame->obj_dead_0120[sy]    =
                    sec ? (uint8_t)(16u + frame->z2b_spawn_timer)
                        : frame->z2b_spawn_timer;
            }
        }
    }

    if (*p_link == 4u) {
        *p_yhi = (uint8_t)(*p_yhi - 0x20u);
        MM2_OFLAGS(frame, slot)   = 0x87u;
        *v_xlo(frame, slot)           = 0x41u;
        frame->obj_draw_0680[aidx]    = 0u;
        frame->obj_anim_06a0[aidx]    = 0u;
        *p_link                       = 0u;
    }

    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ── LA8EA_t31 ($A8EA, bank 0E): heavy crawler with burst-spawn ──────────
 * Init (link==0): spawn type-$32 secondary, set link=1.
 * Bit3 of flags: burst mode via la877_helper.
 * Else: wall bounce (LCBC3), Y-collision (LF02C), LEEBA.
 *   On obj_0100 trigger: spawn 3 type-$33 burst secondaries.
 * ---------------------------------------------------------------------------*/
bool mm2_type31_update_la8ea(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* Blocky main body — dispatched SECONDARY (L925B, X=16+slot).  ROM $0110,x
     * (spawn/init link) is obj_dead_0120[slot], $04E0,x (state) is
     * obj_size_04f0[slot], $0460/$0440/$04A0,x are the pool-B position bytes,
     * $06A0/$0680,x are obj_anim_06a0/obj_draw_0680[16+slot], and the hit test
     * $0100,x is the strike latch obj_link_0110[slot] (LE5EC wipes it each
     * frame — reading pool-A obj_0100 meant the body never registered a hit and
     * so never burst into blocks or died).  Velocity is physical (type $31 is in
     * s_type_uses_physical_velocity): the ROM keeps the charge Xvel + gravity
     * Yvel in $0610/$0630/$0650/$0670, so LEEEF (mover) and LF02C (floor clamp)
     * must both read that pool via v_* or the body charges nowhere and falls
     * through the floor. */
    uint8_t  sec      = frame->obj_dispatch_secondary;
    uint8_t *p_link   = sec ? &frame->obj_dead_0120[slot]    : &frame->obj_link_0110[slot];
    uint8_t *p_strike = sec ? &frame->obj_link_0110[slot]    : &frame->obj_0100[slot];
    uint8_t *p_state  = sec ? &frame->obj_size_04f0[slot]    : &frame->obj_state_04e0[slot];
    uint8_t *p_xhi    = sec ? &frame->obj_2_x_hi_0470[slot]  : &frame->obj_x_hi_0460[slot];
    uint8_t *p_xpg    = sec ? &frame->obj_2_x_page_0450[slot]: &frame->obj_x_page_0440[slot];
    uint8_t *p_yhi    = sec ? &frame->obj_2_y_hi_04b0[slot]  : &frame->obj_y_hi_04a0[slot];
    uint8_t  aidx     = sec ? (uint8_t)(16u + slot) : slot;

    if (frame == NULL || nmi == NULL) return false;

    if (*p_link == 0u) {
        uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x32u, cbs);
        if (sy != 0xFFu) {
            /* $A8F4: txa / sta $04F0,y -- X is the parent's PHYSICAL index
             * (16+slot under the L925B secondary dispatch), and LA9C3 reads it
             * back as one.  Storing the C's logical slot here left the byte 16
             * low in objram; harmless for behaviour while nothing compared it,
             * but it is a real parity gap (fullDifficult f9120: $04F0 = $0F
             * where the ROM has $1F).  Store the physical index and let the
             * consumer undo it, as for the type-$2A link at LA645/LA6F6. */
            frame->obj_size_04f0[sy] =
                frame->obj_dispatch_secondary
                    ? (uint8_t)(16u + frame->z2b_spawn_timer)
                    : frame->z2b_spawn_timer;
        }
        *p_link = 1u;
    }

    if ((MM2_OFLAGS(frame, slot) & 0x08u) != 0u) {
        return la877_helper(frame, nmi, slot, cbs);
    }

    /* Normal walk path (LA905). */
    {
        uint8_t borrow = (*p_xhi < 7u) ? 1u : 0u;
        uint8_t z08    = (uint8_t)(*p_xhi - 7u);
        uint8_t z09    = (uint8_t)(*p_xpg - borrow);
        uint8_t z0a    = (uint8_t)(*p_yhi + 0x20u);
        uint8_t col    = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, 0u,
                                                   frame->collision_bank_16k);
        if (col != 0u) {
            uint8_t snap = (uint8_t)(((z08 & 0x0Fu) ^ 0x0Fu) + 1u);
            *p_xhi = (uint8_t)(*p_xhi + snap);
            if (*p_xhi < snap) {
                (*p_xpg)++;
            }
        }
    }

    mm2_y_collision_lf02c(frame, slot, 7u, 0x28u, frame->collision_bank_16k);

    if (frame->obj_anim_06a0[aidx] == 0x0Cu) {
        frame->obj_anim_06a0[aidx] = 0u;
    }

    {
        bool killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
        if (!killed && *p_strike != 0u) {
            int8_t idx;
            frame->obj_anim_06a0[aidx]    = 0x0Du;
            frame->obj_draw_0680[aidx]    = 0u;
            *v_xlo(frame, slot)           = 0u;
            *v_xhi(frame, slot)           = 0u;
            *p_state = 0x7Eu;
            mm2_facing_dist_lefee(frame, slot);
            for (idx = 2; idx >= 0; idx--) {
                uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x33u, cbs);
                if (sy == 0xFFu) { break; }
                frame->obj_2_y_hi_04b0[sy] =
                    (uint8_t)(frame->obj_2_y_hi_04b0[sy] + k_la9b7_yoff[(uint8_t)idx]);
                frame->obj_hitbox_mask_0610[sy]  = k_la9ba_xmask[(uint8_t)idx];
                frame->obj_hitbox_x_ref_0630[sy] = k_la9bd_ymask[(uint8_t)idx];
                frame->obj_hitbox_x_cmp_0650[sy] = 0x04u;
                frame->obj_hitbox_y_cmp_0670[sy] = 0u;
                frame->obj_dead_0120[sy]         = 0xFFu;
            }
            MM2_OFLAGS(frame, slot) = 0x8Fu;
            return false;
        }
        return killed;
    }
}

/* ── LA9EC_t33 ($A9EC, bank 0E): falling spike / slow projectile ─────────
 * Positive link (link>=0 as signed): follow linked primary's Y.
 * Negative link (0x80+): XY collision; on hit while state>0: LEEDA deactivate;
 *   state==0+hit: init fall velocity; no hit: LEEBA.
 * ---------------------------------------------------------------------------*/
bool mm2_type33_update_la9ec(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* Blocky block-shard — dispatched SECONDARY (L925B).  ROM $0110,x is the
     * pool-B link obj_dead_0120[slot] (type31 seeds it $FF = negative → active
     * spike; type30 seeds the parent slot = positive → follow), $04E0,x is
     * obj_size_04f0[slot], $04A0,x is obj_2_y_hi_04b0[slot], $0400,x is
     * obj_2_type_0410[slot], and $06A0/$0680,x are obj_anim/obj_draw[16+slot]. */
    uint8_t  sec, link;
    uint8_t *p_link, *p_state, *p_yhi, *p_type;
    uint8_t  aidx;

    if (frame == NULL || nmi == NULL) return false;

    sec     = frame->obj_dispatch_secondary;
    p_link  = sec ? &frame->obj_dead_0120[slot]   : &frame->obj_link_0110[slot];
    p_state = sec ? &frame->obj_size_04f0[slot]   : &frame->obj_state_04e0[slot];
    p_yhi   = sec ? &frame->obj_2_y_hi_04b0[slot] : &frame->obj_y_hi_04a0[slot];
    p_type  = sec ? &frame->obj_2_type_0410[slot] : &frame->obj_type_0400[slot];
    aidx    = sec ? (uint8_t)(16u + slot) : slot;

    link = *p_link;

    /* $A9EC: ldy $0110,x / bpl $AA21 -- the SIGN selects the branch, and on the
     * positive branch Y is the parent's PHYSICAL index (LA8B5 / LA645 store
     * $2B), so $04A0,y and $0110,y alias the parent's pool-B bytes.  Test the
     * sign on the raw byte, then undo the bias before indexing. */
    if (sec && link != 0xFFu && link >= 16u) { link = (uint8_t)(link - 16u); }

    if ((int8_t)(*p_link) >= 0) {
        /* Positive link: decrement state, update animation. */
        if (*p_state != 0u) {
            (*p_state)--;
            if (*p_state != 0u) {
                goto t33_leeba;
            }
            MM2_OFLAGS(frame, slot)   = 0x8Bu;
            *v_yhi(frame, slot) = 0x04u;
            goto t33_leeba;
        }
        /* State==0: check if linked parent Y >= this shard's Y. */
        if (*p_yhi >= (sec ? frame->obj_2_y_hi_04b0[link] : frame->obj_y_hi_04a0[link])) {
            goto t33_leeba;
        }
        /* Linked caught up: advance the parent's link counter, deactivate self. */
        if (sec) { frame->obj_dead_0120[link]++; }
        else     { frame->obj_link_0110[link]++; }
        MM2_OFLAGS(frame, slot) >>= 1u;
        return false;
    }

    /* Negative link: active spike. */
    mm2_xy_collision_lf0cf(frame, slot, 0x07u, 0x08u, frame->collision_bank_16k);

    if (frame->z00_col_result != 0u) {
        if (*p_state != 0u) {
            /* LEEDA path: deactivate without player damage. */
            *p_type = 0x06u;
            MM2_OFLAGS(frame, slot) = 0x80u;
            frame->obj_draw_0680[aidx]  = 0u;
            frame->obj_anim_06a0[aidx]  = 0u;
            return true;
        }
        /* State==0 + collision: init fall. */
        *v_xlo(frame, slot) = 0u;
        *v_xhi(frame, slot) = 0u;
        *v_ylo(frame, slot) = 0u;
        *v_yhi(frame, slot) = 0x02u;
        (*p_state)++;
    }

t33_leeba:
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * LAA4E_t34 ($AA4E, bank 0E): type-$34 — two-phase enemy (guard spawner / fall)
 *
 * Entry split on z2a_zone:
 *   z2a_zone == $0A → "fall" branch (LAB44): gravity + Y-collision physics.
 *   otherwise       → "guard" branch (LAA57): XY collision + 3-phase AI.
 *
 * Normal branch phases (gate on obj_link_0110[slot]):
 *   Phase 0 (link==0): idle/cooldown. LEFEE facing; if dist<$40 and state==0 →
 *     anim++, link=1, clear bit3 flags, state=$3E; otherwise dec state (clear
 *     draw+anim on every non-init tick).
 *   Phase 1 (link==1): armed. If anim==2: push track $25; spawn 3× type-$35
 *     projectiles with hitbox data from LAB38/LAB3B/LAB3E/LAB41; anim=3, y-=8.
 *     Dec state; on zero → LEFEE, xvel_hi=2, state=$14, link++ (→2).
 *   Phase 3+ (link>=2): recoil. Dec state; on zero → clear xvel/anim/link;
 *     state=LAB34[z4a_weapon_sub&3]; set flags bit3.
 * All branches call LEEBA at end.
 *
 * Fall branch (z2a_zone==$0A / LAB44): if state==0 and y_hi>=$80 → init state=1,
 *   yvel_hi=3; then LF02C Y-collision (z01=8, z02=$10); on hit → yvel_hi=$FF,
 *   xvel_hi=1, clr yvel/xvel_lo; then clamp anim 5→3, LEEBA.
 * ---------------------------------------------------------------------------*/
bool mm2_type34_update_laa4e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    static const uint8_t k_lab34_timer[4] = {0x1Fu, 0x3Eu, 0x9Bu, 0x1Fu};
    static const uint8_t k_lab38_hycmp[3] = {0x25u, 0x00u, 0xDBu};
    static const uint8_t k_lab3b_hxcmp[3] = {0x01u, 0x00u, 0xFEu};
    static const uint8_t k_lab3e_hxref[3] = {0xA3u, 0x00u, 0xA3u};
    static const uint8_t k_lab41_hmask[3] = {0x01u, 0x02u, 0x01u};

    if (frame == NULL || nmi == NULL) return false;

    /* Type $34 is dispatched as a SECONDARY (X = 16 + slot): ROM $04E0,x is the
     * pool-B state obj_size_04f0[slot], $0110,x is the pool-B link
     * obj_dead_0120[slot] (obj_link_0110 = $0100,x is the strike latch LE5EC
     * wipes each frame → the guard never armed / never fired), $06A0,x/$0680,x
     * are obj_anim_06a0/obj_draw_0680[16+slot], and $04A0,x is the object's own
     * Y obj_2_y_hi_04b0[slot] (obj_y_hi_04a0[slot] is a PRIMARY slot — the leap
     * "rise" wrote the wrong object, so the enemy sank instead of standing up).
     * Velocity stays in the shared arrays (type $34 not in the physical list). */

    /* LAA4E: zone $0A → fall branch (LAB44) */
    if (frame->z2a_zone == 0x0Au) {
        int do_lab58 = 1;
        if (frame->obj_size_04f0[slot] == 0u) {
            if (frame->obj_2_y_hi_04b0[slot] < 0x80u) {
                do_lab58 = 0; /* bcc LAB79: skip collision + init */
            } else {
                frame->obj_size_04f0[slot]    = 1u;
                *v_yhi(frame, slot) = 3u;
            }
        }
        if (do_lab58) {
            /* LAB58: Y collision with z01=8, z02=$10 */
            mm2_y_collision_lf02c(frame, slot, 8u, 0x10u,
                                  frame->collision_bank_16k);
            if (frame->z00_col_result != 0u) {
                *v_yhi(frame, slot) = 0xFFu;
                *v_xhi(frame, slot) = 1u;
                *v_ylo(frame, slot) = 0u;
                *v_xlo(frame, slot) = 0u;
            }
        }
        /* LAB79: clamp anim 5 → 3, then LEEBA */
        if (frame->obj_anim_06a0[16 + slot] == 5u) {
            frame->obj_anim_06a0[16 + slot] = 3u;
        }
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    /* LAA57: normal branch — XY tile collision */
    {
        uint8_t z02 = (frame->obj_anim_06a0[16 + slot] < 3u) ? 0x08u : 0x10u;
        mm2_xy_collision_lf0cf(frame, slot, 0x07u, z02,
                               frame->collision_bank_16k);
    }

    if (frame->obj_dead_0120[slot] == 0u) {
        /* Phase 0: idle / cooldown */
        uint8_t z00      = mm2_facing_dist_lefee(frame, slot);
        int     skip_clr = 0;
        if (z00 < 0x40u) {
            if (frame->obj_size_04f0[slot] == 0u) {
                /* Init: arm the guard */
                frame->obj_anim_06a0[16 + slot]++;
                frame->obj_dead_0120[slot]++;
                MM2_OFLAGS(frame, slot) &= 0xF7u; /* clear bit3 */
                frame->obj_size_04f0[slot] = 0x3Eu;
                skip_clr = 1; /* bne LAA9E: skip LAA96 clear */
            } else {
                /* LAA93: dec state, then fall to LAA96 */
                frame->obj_size_04f0[slot]--;
            }
        }
        /* LAA96: z00>=0x40 or (z00<0x40 and state was non-zero) */
        if (!skip_clr) {
            frame->obj_draw_0680[16 + slot] = 0u;
            frame->obj_anim_06a0[16 + slot] = 0u;
        }
    } else if (frame->obj_dead_0120[slot] < 2u) {
        /* Phase 1: armed — spawn projectiles on anim==2 */
        if (frame->obj_anim_06a0[16 + slot] == 2u) {
            int8_t  i;
            uint8_t child;
            mm2_track_queue_push_lc051(frame, 0x25u);
            for (i = 2; i >= 0; i--) {
                child = mm2_spawn_obj_lf159(frame, nmi, 0x35u, cbs);
                if (child == 0xFFu) break; /* bcs LAADC */
                frame->obj_hitbox_y_cmp_0670[child] = k_lab38_hycmp[(uint8_t)i];
                frame->obj_hitbox_x_cmp_0650[child] = k_lab3b_hxcmp[(uint8_t)i];
                frame->obj_hitbox_x_ref_0630[child] = k_lab3e_hxref[(uint8_t)i];
                frame->obj_hitbox_mask_0610[child]  = k_lab41_hmask[(uint8_t)i];
            }
            /* LAADC: always runs (loop exit or bcs LAADC break) */
            frame->obj_anim_06a0[16 + slot] = 3u;
            frame->obj_2_y_hi_04b0[slot] -= 8u;
        }
        /* LAAEA: dec state; on zero advance to phase 3 */
        frame->obj_size_04f0[slot]--;
        if (frame->obj_size_04f0[slot] == 0u) {
            (void)mm2_facing_dist_lefee(frame, slot);
            *v_xhi(frame, slot) = 2u;
            frame->obj_size_04f0[slot]    = 0x14u;
            frame->obj_dead_0120[slot]++;    /* link: 1 → 2 */
        }
    } else {
        /* Phase 3+ (link >= 2): recoil timer */
        frame->obj_size_04f0[slot]--;
        if (frame->obj_size_04f0[slot] == 0u) {
            *v_xhi(frame, slot) = 0u;
            frame->obj_anim_06a0[16 + slot] = 0u;
            frame->obj_dead_0120[slot]      = 0u;
            frame->obj_size_04f0[slot]      = k_lab34_timer[frame->z4a_weapon_sub & 3u];
            MM2_OFLAGS(frame, slot)  |= 0x08u; /* set bit3 */
        }
    }

    /* LAB24: clamp anim 5 → 3 */
    if (frame->obj_anim_06a0[16 + slot] == 5u) {
        frame->obj_anim_06a0[16 + slot] = 3u;
    }
    /* LAB30: LEEBA */
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * LABA4_t37 ($ABA4, bank 0E): type-$37 — player-tracking turret spawner.
 *
 * Guard check (when xvel_lo==0): l95b5 scans for an active type-$37 secondary
 *   with nonzero hitbox_x_ref.  Found (SEC) → return (another live spawner
 *   already exists; a duplicate scroll-spawned turret stays dormant).
 *   Not found (CLC): l95b5 shifts own flags right (side-effect) → fall through
 *   and become the active spawner.
 * When xvel_lo!=0: skip guard check entirely (the primary spawner has a
 *   nonzero hitbox_x_ref, so it always proceeds).
 *
 * Body (LABB1): always sync obj_x_hi/page from slot-0 (player X).
 * State timer:
 *   state==0 → set state=$BB; if <1 active type-$38 AND <2 active type-$3C:
 *     spawn type-$38 child; on success set child hp (LAC0C[facingIdx]) and
 *     spawn X (scroll_x + LAC0A[facingIdx]; facingIdx=0 if player faces right).
 *   state!=0 → no spawn.
 *   LAC04 (always): dec state, rts.
 *
 * ROM data: LAC0A={$F8,$08}  LAC0C={$83,$C3}  (index 0=facing-right)
 * ---------------------------------------------------------------------------*/
bool mm2_type37_update_laba4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* LAC0A: spawn x offset;  LAC0C: child hp */
    static const uint8_t k_lac0a_xoff[2] = {0xF8u, 0x08u};
    static const uint8_t k_lac0c_hp[2]   = {0x83u, 0xC3u};
    uint8_t  sec;
    uint8_t *p_state, *p_xhi, *p_xpg;

    if (frame == NULL || nmi == NULL) return false;

    /* Secondary dispatch (L925B, X=16+slot): $04E0/$0460/$0440/$0620,X resolve
     * to the pool-B / physical bytes.  Reading the pool-A arrays left the
     * spawner's state timer frozen and its tracked X parked in a dead slot. */
    sec     = frame->obj_dispatch_secondary;
    p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    p_xpg   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];

    /* LABA4: if xvel_lo == 0, bail when another live type-$37 spawner exists
     * (ROM `jsr L95B5; bcc LABB1; rts` — SEC/found → rts, CLC/absent → spawn). */
    if (*v_xlo(frame, slot) == 0u) {
        if (l95b5_find_active_with_hitbox(frame, slot, 0x37u)) {
            return false; /* SEC: another spawner is live → rts */
        }
        /* CLC: no other spawner → fall through to LABB1 */
    }

    /* LABB1: sync our X coords with player (slot 0) */
    *p_xhi = frame->obj_x_hi_0460[0];
    *p_xpg = frame->obj_x_page_0440[0];

    /* State==0: try to spawn a type-$38 child */
    if (*p_state == 0u) {
        *p_state = 0xBBu;
        if (!l96cf_count_active(frame, 0x38u, 1u) &&
            !l96cf_count_active(frame, 0x3Cu, 2u)) {
            uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x38u, cbs);
            if (child != 0xFFu) {
                uint8_t    xi;
                uint16_t   xsum;
                /* facing index: 0 = right (bit6 set), 1 = left */
                xi = (frame->obj_flags_0420[0] & 0x40u) ? 0u : 1u;
                frame->obj_hp_0430[child]         = k_lac0c_hp[xi];
                xsum = (uint16_t)frame->z1f_scroll_x_lo + k_lac0a_xoff[xi];
                frame->obj_2_x_hi_0470[child]   = (uint8_t)xsum;
                frame->obj_2_x_page_0450[child] = (uint8_t)((uint16_t)frame->z20_scroll_x_hi
                                                             + (xsum >> 8u));
            }
        }
    }

    /* LAC04: always dec state and return */
    (*p_state)--;
    return false;
}

/* ---------------------------------------------------------------------------
 * LAC12_t38 ($AC12, bank 0E): type-$38 — linked-child short-range projectile.
 *
 * Spawn phase (link==0): spawn one type-$3A child; store parent slot in child's
 *   obj_dead_0120; store (child+1) in own obj_link_0110.  If no slot: lsr flags.
 * Main update (link!=0, LAC27):
 *   state==0: pha/LEFEE/pla (flags restored); update child Y = parent_y+$10,
 *     child X = parent X page+hi; if dist<$30 → hp=$87, state++, anim=2, draw=2;
 *     else if anim==2 → anim=0.
 *   LAC74 (always): if anim==3 → draw=0.
 *   LAC80: LEEBA; if killed → deactivate child (obj_hp_0430[child]=0).
 * ---------------------------------------------------------------------------*/
bool mm2_type38_update_lac12(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t  child;
    bool     killed;
    uint8_t  sec, ai;
    uint8_t *p_link, *p_state, *p_yhi, *p_xhi, *p_xpg;

    if (frame == NULL || nmi == NULL) return false;

    /* Secondary dispatch (L925B, X=16+slot): $0110/$04E0/$04A0/$0460/$0440,X
     * resolve to the pool-B bytes; $06A0/$0680,X are the [32] arrays at 16+slot.
     * Reading the bird's OWN position from the pool-A arrays placed the carried
     * egg at (0,$10) \u2014 floating in the sky instead of below the bird. */
    sec     = frame->obj_dispatch_secondary;
    ai      = sec ? (uint8_t)(16u + slot) : slot;
    p_link  = sec ? &frame->obj_dead_0120[slot]     : &frame->obj_link_0110[slot];
    p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    p_yhi   = sec ? &frame->obj_2_y_hi_04b0[slot]   : &frame->obj_y_hi_04a0[slot];
    p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    p_xpg   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];

    /* LAC12: if link==0, spawn type-$3A child */
    if (*p_link == 0u) {
        child = mm2_spawn_obj_lf159(frame, nmi, 0x3Au, cbs);
        if (child == 0xFFu) {
            /* LAC0E: no slot → lsr flags, rts */
            MM2_OFLAGS(frame, slot) >>= 1u;
            return false;
        }
        /* Link child back to parent (txa; sta $0120,y; iny; tya; sta $0110,x).
         * `txa` stores X, which under the L925B secondary dispatch is the ROM
         * index 16+slot -- NOT the pool-B slot.  $0120 is read back as an index
         * into the 32-byte $0140 gate table (LEF9E and LA0EE both do
         * `ldy $0120,x / sta $0140,y`), so the unbiased value cleared the wrong
         * half of it.  Visible on fullPlay2 f133924 as $35 = 0E where the ROM
         * has 1E. */
        frame->obj_dead_0120[child] = ai;
        *p_link                     = (uint8_t)(child + 1u);
    }

    /* LAC27: main update */
    if (*p_state == 0u) {
        uint8_t saved_flags = MM2_OFLAGS(frame, slot);
        uint8_t z00         = mm2_facing_dist_lefee(frame, slot);
        MM2_OFLAGS(frame, slot) = saved_flags; /* pla; sta $0420,x */

        child = (uint8_t)(*p_link - 1u);
        /* update child position from THIS bird's own (pool-B) position */
        frame->obj_2_y_hi_04b0[child]   = (uint8_t)(*p_yhi + 0x10u);
        frame->obj_2_x_hi_0470[child]   = *p_xhi;
        frame->obj_2_x_page_0450[child] = *p_xpg;

        if (z00 < 0x30u) {
            /* LAC64: player nearby → activate child */
            frame->obj_hp_0430[child]  = 0x87u;
            (*p_state)++;
            frame->obj_anim_06a0[ai]   = 2u;
            frame->obj_draw_0680[ai]   = 2u;
        } else {
            /* dist >= $30: back off if anim==2 */
            if (frame->obj_anim_06a0[ai] == 2u) {
                frame->obj_anim_06a0[ai] = 0u;
            }
        }
    }

    /* LAC74: hide when anim == 3 */
    if (frame->obj_anim_06a0[ai] == 3u) {
        frame->obj_draw_0680[ai] = 0u;
    }

    /* LAC80: step + kill-cleanup */
    killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
    if (killed) {
        /* bcs path: deactivate child */
        child = (uint8_t)(*p_link - 1u);
        frame->obj_hp_0430[child] = 0u;
    }
    return killed;
}

/* ---------------------------------------------------------------------------
 * LAC96_t3A ($AC96, bank 0E): type-$3A — child projectile with death burst.
 *
 * flags bit2 clear → stationary: LEFB3 (no LEEEF), rts.
 * flags bit2 set   → active:
 *   LF02C Y-collision (z01=z02=7); if hit → spawn burst.
 *   Else LEEBA; if killed ($01 != 0 after → C=1 return) → spawn burst.
 *   Burst: 2× type-$3B then 8× type-$3C (tables LAD00–LAD28); lsr flags.
 *
 * ROM data:
 *   LAD00 hp:      $C3,$C3,$C3,$C3,$C3,$83,$83,$83
 *   LAD08 hycmp:   $96,$7B,$1E,$6A,$F0,$00,$E6,$9E
 *   LAD10 hxcmp:   $FE,$00,$01,$01,$01,$02,$01,$00
 *   LAD18 hxref:   $6A,$F0,$A8,$6A,$7B,$00,$9E,$E6
 *   LAD20 hmask:   $01,$01,$01,$01,$00,$00,$00,$01
 *   LAD28 size:    $0B,$21,$1C,$0B,$21,$10,$19,$19
 * ---------------------------------------------------------------------------*/
bool mm2_type3a_update_lac96(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad00_hp = fl_table(MM2_ETBL_LAD00_HP);
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad08_hycmp = fl_table(MM2_ETBL_LAD08_HYCMP);
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad10_hxcmp = fl_table(MM2_ETBL_LAD10_HXCMP);
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad18_hxref = fl_table(MM2_ETBL_LAD18_HXREF);
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad20_hmask = fl_table(MM2_ETBL_LAD20_HMASK);
    /* 8 B, from the player's assets. */
    const uint8_t *k_lad28_size = fl_table(MM2_ETBL_LAD28_SIZE);

    if (frame == NULL || nmi == NULL) return false;

    /* LAC96: bit2 clear → stationary (no LEEEF) */
    if (!(MM2_OFLAGS(frame, slot) & 0x04u)) {
        (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
        return false;
    }

    /* LACA1: active path — Y collision then LEEBA */
    mm2_y_collision_lf02c(frame, slot, 7u, 7u, frame->collision_bank_16k);
    if (frame->z00_col_result == 0u) {
        /* No ground hit: step, then burst ONLY if the egg touched the player
         * (ROM `lda $01; bne LACB6`, $01 = z01_hit_flag set by LE55A) — NOT if a
         * weapon killed it.  Bursting on the LEEBA kill/carry spawned the Copipi
         * birds when the player SHOT the egg; the ROM ignores the carry, so a
         * shot egg just dies (becomes the type-$06 explosion) with no birds. */
        (void)mm2_object_step_leeba(frame, nmi, slot, cbs);
        if (frame->z01_hit_flag == 0u) {
            return false; /* rts: no burst */
        }
        /* z01_hit_flag != 0: egg hit the player → fall through to burst */
    }

    /* LACB6: death burst — 2× type $3B then 8× type $3C */
    {
        uint8_t  c2 = 0xFFu;
        int8_t   i;

        (void)mm2_spawn_obj_lf159(frame, nmi, 0x3Bu, cbs);
        c2 = mm2_spawn_obj_lf159(frame, nmi, 0x3Bu, cbs);
        if (c2 != 0xFFu) {
            /* lda #$C4; sta $0430,y  (encoded STA $0430,Y via .byte $99 trick) */
            frame->obj_hp_0430[c2] = 0xC4u;
        }
        for (i = 7; i >= 0; i--) {
            uint8_t c = mm2_spawn_obj_lf159(frame, nmi, 0x3Cu, cbs);
            if (c == 0xFFu) break; /* bcs LACFC */
            frame->obj_hp_0430[c]             = k_lad00_hp[(uint8_t)i];
            frame->obj_hitbox_y_cmp_0670[c]   = k_lad08_hycmp[(uint8_t)i];
            frame->obj_hitbox_x_cmp_0650[c]   = k_lad10_hxcmp[(uint8_t)i];
            frame->obj_hitbox_x_ref_0630[c]   = k_lad18_hxref[(uint8_t)i];
            frame->obj_hitbox_mask_0610[c]     = k_lad20_hmask[(uint8_t)i];
            frame->obj_size_04f0[c]            = k_lad28_size[(uint8_t)i];
        }
    }
    /* LACFC: lsr $0420,x; rts */
    MM2_OFLAGS(frame, slot) >>= 1u;
    return false;
}

/* ---------------------------------------------------------------------------
 * LA5EE dispatch: routes boss_type 0-8 to the correct per-boss handler.
 * Use as the boss_attack_la59d callback when a full playthrough model is needed.
 * ROM: ldy $A9; lda LA930,y; sta L0008; lda LA939,y; sta $09; jmp (L0008)
 * ---------------------------------------------------------------------------*/
bool mm2_boss_attack_dispatch_la5ee(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2GameFrameCallbacks *cbs,
                                     uint8_t boss_type, uint8_t hit_slot,
                                     void *user)
{
    (void)user;
    switch (boss_type) {
        case 0: return mm2_boss_attack_la601(frame, nmi, cbs, hit_slot);
        case 1: return mm2_boss_attack_la65a(frame, nmi, cbs, hit_slot);
        case 2: return mm2_boss_attack_la6ce(frame, nmi, cbs, hit_slot);
        case 3: return mm2_boss_attack_la725(frame, nmi, cbs, hit_slot);
        case 4: return mm2_boss_attack_la789(frame, nmi, cbs, hit_slot);
        case 5: return mm2_boss_attack_la7e0(frame, nmi, cbs, hit_slot);
        case 6: return mm2_boss_attack_la91b(frame, nmi, cbs, hit_slot);
        case 7: return mm2_boss_attack_la8b6(frame, nmi, cbs, hit_slot);
        case 8: return mm2_boss_attack_la854(frame, nmi, cbs, hit_slot);
        default: return false;
    }
}

/* ---------------------------------------------------------------------------
 * L9523 ($9523, bank 0E): type-$02 secondary object handler.
 *
 * State 0 (init): search for up to 2 active type-$01 secondaries from y=15.
 *   Found ≥2 → state = $62.
 *   Found <2 or none → spawn type-$01 secondary (LF159), state = $31.
 * All states: dec state; LEFAF movement step.
 *
 * ROM: lda $04E0,x; bne L954E;
 *      ldy #$0F; lda #$02; sta $01; lda #$01; sta $00;
 *      [L9532] jsr LF014; bcs L9540; dec $01; beq L9549;
 *      dey; bne L9532; bne L9549;
 *      [L9540] lda #$01; jsr LF159; lda #$31; bne L954B;
 *      [L9549] lda #$62; [L954B] sta $04E0,x;
 *      [L954E] dec $04E0,x; jsr LEFAF; rts
 * ---------------------------------------------------------------------------*/
bool mm2_type02_update_l9523(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *p_state;
    if (frame == NULL || nmi == NULL) return false;

    /* Anko dispatched SECONDARY (L925B): ROM $04E0,x is obj_size_04f0[slot].
     * Reading pool-A obj_state_04e0 saw a garbage primary state (usually != 0),
     * so the init branch never ran and the Anko never spawned its $01 Shrinks. */
    p_state = frame->obj_dispatch_secondary ? &frame->obj_size_04f0[slot]
                                            : &frame->obj_state_04e0[slot];

    if (*p_state == 0u) {
        uint8_t z01     = 2u;
        uint8_t outer_y = 15u;
        uint8_t found_y = 0u;
        bool    need_spawn = true;

        /* L9532: scan for active type-$01 secondaries */
        for (;;) {
            if (!mm2_find_active_secondary_lf014(frame, 1u, outer_y, &found_y)) {
                /* bcs L9540: none found at or below outer_y → spawn */
                break;
            }
            z01--;
            if (z01 == 0u) {
                /* beq L9549: counted 2 → state = $62, no spawn */
                *p_state = 0x62u;
                need_spawn = false;
                break;
            }
            if (found_y == 0u) {
                /* dey → $FF: next LF014 from $FF returns false → bcs L9540 */
                break;
            }
            outer_y = (uint8_t)(found_y - 1u);
            if (outer_y == 0u) {
                /* dey → 0: both bne fall through to L9540 */
                break;
            }
        }

        if (need_spawn) {
            /* L9540: spawn one type-$01 secondary */
            (void)mm2_spawn_obj_lf159(frame, nmi, 1u, cbs);
            *p_state = 0x31u; /* L954B */
        }
    }

    /* L954E: decrement countdown; LEFAF movement step */
    (*p_state)--;
    return mm2_object_step_lefaf(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L998D ($998D, bank 0E): sprite-data writer — static helper for L98E3.
 * Writes L99F9[y_entry], L99F9[y_entry-1], L99F9[y_entry-2] to
 * spr_y_035f/spr_tile_037f/spr_attr_038f/spr_x_039f[2..0].
 * ROM bytes of L99F9: {$20,$15,$0F,$20,$20,$0F} (jsr L0F15; jsr L0F20).
 * ROM: ldx #$02; loop: lda L99F9,y; sta $035F/$037F/$038F/$039F,x; dey; dex; bpl
 * ---------------------------------------------------------------------------*/
static void l998d_sprite_write_l998d(MM2FrameState *frame,
                                     MM2ResetNmiState *nmi, uint8_t y_entry)
{
    /* $99F9, 64 bytes.  The countdown path feeds y from L9A00, whose entries
     * reach $31 -- a 6-entry table with `% 6` folded every fade step back onto
     * the first two palettes, which is why the port oscillated between
     * 0F 20 15 0F and 0F 20 20 0F and never faded to the water colour. */
    /* 64 B, from the player's assets. */
    const uint8_t *l99f9 = fl_table(MM2_ETBL_L99F9);
    int xi;
    uint8_t yi = y_entry;
    (void)frame;
    if (nmi == NULL) { return; }
    /* See the L998D note in mm2_object_handlers2.inc: $035F/$037F/$038F/$039F
     * are the live palette and LC427 animation frames 0/1/2 at bytes 9..11
     * (BG palette 2), not sprite arrays. */
    for (xi = 2; xi >= 0; xi--, yi--) {
        uint8_t val = l99f9[yi & 0x3Fu];
        uint8_t i   = (uint8_t)(9u + (uint8_t)xi);
        nmi->pal_out_0356[i]         = val;
        nmi->nmi_palette_stream[i]   = val;
        nmi->pal_table_0376[i]       = val;
        nmi->pal_table_0376[16u + i] = val;
        nmi->pal_table_0376[32u + i] = val;
    }
}

/* ---------------------------------------------------------------------------
 * L99A5 ($99A5, bank 0E): spawn up to 5 type-$06 segment secondaries.
 * z02 = xvel_lo * 5 (table index); z03 = yvel_lo (Y position base).
 * Each iteration: spawn type-$06, set Y/X positions from L9A25/L9A0C tables,
 * kill spawn if it's off-screen. After loop: queue audio track $2B.
 * ROM: lda #$04; sta $01; compute $02=xvel_lo*5; sta $03=yvel_lo;
 *      [L99B8] jsr LF159 type $06; bcs L99F1; fill $04B0/$0450/$0470,y;
 *      inc $02; dec $01; bpl L99B8;
 *      [L99F1] jsr LC051 track=$2B; rts
 * ---------------------------------------------------------------------------*/
static void l99a5_spawn_segments_l99a5(MM2FrameState *frame,
                                        MM2ResetNmiState *nmi,
                                        uint8_t slot,
                                        const MM2GameFrameCallbacks *cbs)
{
    /* L9A0C: 25 bytes (followed in ROM by L9A25: 30 bytes).
     * Combined for correct overflow reads when z02 >= 25 (xvel_lo=5 path). */
    /* 55 B, from the player's assets. */
    const uint8_t *l9a0c_rom = fl_table(MM2_ETBL_L9A0C_ROM);
    /* L9A25: 30-byte Y-position table */
    /* 30 B, from the player's assets. */
    const uint8_t *l9a25 = fl_table(MM2_ETBL_L9A25);

    int8_t  z01 = 4;
    uint8_t sec   = frame->obj_dispatch_secondary;
    uint8_t cntlo = sec ? frame->obj_hitbox_x_ref_0630[slot]
                        : frame->obj_xvel_lo_0620[slot];
    uint8_t z02 = (uint8_t)(((uint8_t)(cntlo << 2u) + cntlo) & 0xFFu); /* *5 */
    uint8_t z03 = sec ? frame->obj_hitbox_y_cmp_0670[slot]
                      : frame->obj_yvel_lo_0660[slot];

    for (;;) {
        uint8_t new_y = mm2_spawn_obj_lf159(frame, nmi, 6u, cbs);
        if (new_y == 0xFFu) {
            /* bcs L99F1: no free slot */
            break;
        }
        /* Fill position: use z02 as index into l9a25 / l9a0c_rom */
        if (z02 < (uint8_t)MM2_ETBL_LEN_L9A25) {
            frame->obj_2_y_hi_04b0[new_y] = l9a25[z02];
        }
        frame->obj_2_x_page_0450[new_y] = z03;

        /* Compute X hi: l9a0c_rom[z02] (may overflow into L9A25 bytes in ROM) */
        {
            uint8_t xadj = (z02 < (uint8_t)MM2_ETBL_LEN_L9A0C_ROM) ? l9a0c_rom[z02] : 0u;
            bool z03_is_9 = (z03 == 9u); /* php/plp: cmp #$09 result */
            if (!z03_is_9) {
                xadj = (uint8_t)(xadj - 0x20u);
            }
            frame->obj_2_x_hi_0470[new_y] = xadj;

            /* Off-screen check:
             * sec; sbc $1F → carry = (xadj >= z1f)
             * lda $03; sbc $20 → diff = z03 - z20 - (1 - carry)
             * beq L99E9 (skip kill if diff == 0); else kill */
            {
                uint8_t carry1 = (xadj >= frame->z1f_scroll_x_lo) ? 1u : 0u;
                uint8_t diff   = (uint8_t)(z03 - frame->z20_scroll_x_hi
                                           - (1u - carry1));
                /* Port (WIDE SPAWN): kept anywhere in the wide view. */
                if (frame->port_wide_spawn != 0u) {
                    long r = (((long)(z03) * 256L + (long)(xadj)) - ((long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo));
                    diff = (uint8_t)(r < -(long)frame->port_wide_spawn || r >= 256L + (long)frame->port_wide_spawn);
                }
                if (diff != 0u) {
                    frame->obj_hp_0430[new_y] = 0u;
                }
            }
        }

        /* ldx $2B; inc $02; dec $01; bpl L99B8 */
        z02++;
        z01--;
        if (z01 < 0) { break; }
    }

    /* L99F1: queue audio track $2B */
    mm2_track_queue_push_lc051(frame, 0x2Bu);
}

/* ---------------------------------------------------------------------------
 * L98E3 ($98E3, bank 0E): type-$0F secondary object handler (Wily Machine).
 *
 * Top-level branch on obj_xvel_lo_0620[slot]:
 *   == 0 (init/active):
 *     state != 0: write sprite tiles (L998D, y=2 or 5); then update state/vel.
 *     state == 0 and spawn_06c0 != 0: just update state/yvel/step.
 *     spawn_06c0 == 0: death seq — kill type-$10/$02 secondaries, clear link
 *     area, set vel ($06,$0E) to trigger countdown next frame.
 *   != 0 (countdown, L9950):
 *     Dec xvel_hi; branch on xvel_lo vs $05 to pick sprite tiles (L998D);
 *     spawn segments (L99A5) if xvel_lo < $06; dec xvel_lo; if 0 lsr flags.
 *
 * ROM: L98E3–L998C (full body) including L998D / L99A5 helpers.
 * ---------------------------------------------------------------------------*/
bool mm2_type0f_update_l98e3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* L9A00: 12-byte "tile-entry" table indexed by xvel_lo in countdown path */
    /* 12 B, from the player's assets. */
    const uint8_t *l9a00 = fl_table(MM2_ETBL_L9A00);
    uint8_t  sec;
    uint8_t *p_state, *p_spawn, *p_link, *p_typef, *p_yvlo, *p_cntlo, *p_cnthi;

    if (frame == NULL || nmi == NULL) return false;

    /* type $0F dispatched SECONDARY (L925B): ROM $0620/$0600,x are the physical
     * bytes obj_hitbox_x_ref_0630/obj_hitbox_mask_0610 (phase counters),
     * $04E0,x=obj_size_04f0, $06C0,x=obj_06d0, $0440,x=obj_2_x_page_0450,
     * $0660,x=obj_hitbox_y_cmp_0670, $0400,x=obj_2_type_0410, $0110,x=
     * obj_dead_0120.  Reading pool-A froze the whole Anko controller (state /
     * phase counters stuck at 0) so it never advanced or spawned its parts. */
    sec     = frame->obj_dispatch_secondary;
    p_state = sec ? &frame->obj_size_04f0[slot]         : &frame->obj_state_04e0[slot];
    p_spawn = sec ? &frame->obj_06d0[slot]              : &frame->obj_spawn_06c0[slot];
    p_link  = sec ? &frame->obj_dead_0120[slot]         : &frame->obj_link_0110[slot];
    p_typef = sec ? &frame->obj_2_type_0410[slot]       : &frame->obj_type_0400[slot];
    p_yvlo  = sec ? &frame->obj_hitbox_y_cmp_0670[slot] : &frame->obj_yvel_lo_0660[slot];
    p_cntlo = sec ? &frame->obj_hitbox_x_ref_0630[slot] : &frame->obj_xvel_lo_0620[slot];
    p_cnthi = sec ? &frame->obj_hitbox_mask_0610[slot]  : &frame->obj_xvel_hi_0600[slot];

    if (*p_cntlo == 0u) {
        /* --------------- init/active path (xvel_lo == 0) --------------- */
        if (*p_state != 0u) {
            /* Select sprite-data entry: y=2 if state==spawn_06c0, else y=5 */
            uint8_t y_entry = (*p_state == *p_spawn) ? 2u : 5u;
            l998d_sprite_write_l998d(frame, nmi, y_entry);
        }

        /* L98F9: state = spawn_06c0; yvel_lo = x_page_0440; step */
        *p_state = *p_spawn;
        *p_yvlo  = sec ? frame->obj_2_x_page_0450[slot] : frame->obj_x_page_0440[slot];
        (void)mm2_object_step_lefaf(frame, nmi, slot, cbs);

        if (*p_spawn != 0u) {
            /* L994F: rts */
            return false;
        }

        /* spawn_06c0 == 0: boss death sequence */
        MM2_OFLAGS(frame, slot) = 0xA0u;
        *p_typef = 0x0Fu;

        /* L9919: kill type-$10 and type-$02 secondaries */
        {
            /* L99FF[0]=$10, L99FF[1]=L9A00[0]=$02 → search types $10 then $02 */
            static const uint8_t kill_types[2] = {0x10u, 0x02u};
            int xi;
            for (xi = 1; xi >= 0; xi--) {
                uint8_t found_y = mm2_find_active_secondary_lf010(
                    frame, kill_types[xi]);
                if (found_y != 0xFFu) {
                    frame->obj_hp_0430[found_y]   = 0u;
                    frame->obj_dead_0120[found_y] = 0xFFu;
                }
            }
        }

        /* ldx $2B; ldy $0110,x → link slot; write 0 to 4 addresses around $013E+link */
        {
            uint8_t link = *p_link;
            /* ROM: sta $013F,y; sta $0141,y; sta $013E,y; sta $0142,y */
            /* Addresses $013E+link .. $0142+link span obj_0130 / obj_respawn_tgt_0140 / obj_0150 */
#define MM2_WRITE_ZERO_AT(addr) \
            do { \
                unsigned _a = (unsigned)(addr); \
                if      (_a >= 0x0130u && _a <= 0x013Fu) frame->obj_0130[_a - 0x0130u] = 0u; \
                else if (_a >= 0x0140u && _a <= 0x014Fu) frame->obj_respawn_tgt_0140[_a - 0x0140u] = 0u; \
                else if (_a >= 0x0150u && _a <= 0x015Fu) frame->obj_0150[_a - 0x0150u] = 0u; \
            } while (0)
            MM2_WRITE_ZERO_AT(0x013Fu + link);  /* sta $013F,y */
            MM2_WRITE_ZERO_AT(0x0141u + link);  /* sta $0141,y */
            MM2_WRITE_ZERO_AT(0x013Eu + link);  /* sta $013E,y */
            MM2_WRITE_ZERO_AT(0x0142u + link);  /* sta $0142,y */
#undef MM2_WRITE_ZERO_AT
        }

        /* Set velocity to begin countdown on next frame */
        *p_cntlo = 0x0Eu;
        *p_cnthi = 0x06u;
        /* L994F: rts */
        return false;

    } else {
        /* --------------- countdown path (L9950, xvel_lo != 0) ----------- */
        bool    xvel_hi_hit_zero;
        uint8_t y_entry;
        (*p_cnthi)--;
        xvel_hi_hit_zero = (*p_cnthi == 0u);

        if (*p_cntlo >= 5u) {
            if (!xvel_hi_hit_zero) {
                /* cntlo>=5, cnthi!=0: sprite y=2, rts */
                l998d_sprite_write_l998d(frame, nmi, 2u);
                return false;
            }
            /* cntlo>=5, cnthi==0 (L9964): y=5, fall through to L9972 */
            y_entry = 5u;
        } else {
            if (!xvel_hi_hit_zero) {
                /* cntlo<5, cnthi!=0 (bne L998C): rts */
                return false;
            }
            /* cntlo<5, cnthi==0: y = L9A00[cntlo] */
            y_entry = (*p_cntlo < (uint8_t)(MM2_ETBL_LEN_L9A00))
                       ? l9a00[*p_cntlo] : 0u;
        }

        /* L9972: reset cnthi=$09; sprite; spawn segments if cntlo<6;
         * dec cntlo; despawn (LSR flags) when it reaches 0. */
        *p_cnthi = 9u;
        l998d_sprite_write_l998d(frame, nmi, y_entry);
        if (*p_cntlo < 6u) {
            l99a5_spawn_segments_l99a5(frame, nmi, slot, cbs);
        }
        (*p_cntlo)--;
        if (*p_cntlo == 0u) {
            MM2_OFLAGS(frame, slot) >>= 1u;
        }
        return false; /* L998C: rts */
    }
}

/* ---------------------------------------------------------------------------
 * LBC35 ($BC35, bank 0E) — the "table" the type-$74 drip reads its landing
 * SFX id from (`ldy $04E0,x / lda LBC35,y`).  Its base sits INSIDE the code of
 * the $BC30/$BC79 handlers, so only the high indices land on real data: a drip
 * stores its PARENT's type in $04E0, and the only parents are $72 and $73,
 * whose entries ($BCA7/$BCA8, just past the $BCA3 rts) are $3D and $3E.  The
 * whole 256-byte window is lifted verbatim rather than special-casing those
 * two, so an unexpected index reproduces the ROM's code-as-data read instead
 * of silently dropping the push.
 * ---------------------------------------------------------------------------*/
/* 256 B, from the player's assets (MM2_ETBL_LBC35_DRIP_SFX); bound in fl_bind_tables. */
static const uint8_t *k_lbc35_drip_sfx;

/* ---------------------------------------------------------------------------
 * LBC30 ($BC30, bank 0E) — types $72/$73: the Wily-castle ceiling dripper.
 * A stationary emitter (flags $81, no gravity) that periodically drops a
 * type-$74 child.  probe_pc/objs on wilyStages: zone $2A=$0D holds four of
 * them at y=$34/$44 (slots 27,28,30,31), each spawning one drip at a time.
 *
 * ROM:
 *   LBC30: lda $04E0,x; cmp #$3E; bne LBC66      ; only fires on state $3E
 *          lda $06A0,x; cmp #$05; bne LBC75      ; ...and anim frame 5
 *          lda $0680,x;           bne LBC75      ; ...and draw counter 0
 *          lda #$74; jsr LF159; bcs LBC61        ; spawn drip (Y = slot)
 *            lda $0400,x; sta $04F0,y            ; drip's $04E0 = PARENT TYPE
 *            clc; lda $04B0,y; adc #$04; sta $04B0,y   ; drip Y += 4
 *            lda #$FF; sta $0650,y; sta $0670,y  ; drip yvel = ($FF,$FF)
 *   LBC61: lda #$00; sta $04E0,x                 ; restart the cycle
 *   LBC66: inc $04E0,x
 *          lda $06A0,x; cmp #$02; bne LBC75; lda #$00; sta $06A0,x
 *   LBC75: jsr LEFB3; rts
 *
 * Note the state is NOT incremented on the three early exits to LBC75 — the
 * emitter stalls on state $3E until its animation lines up.
 *
 * Secondary field map (X = 16+slot): $0400,x->obj_2_type_0410, $04E0,x->
 * obj_size_04f0, $0680,x->obj_draw_0680[16+s], $06A0,x->obj_anim_06a0[16+s].
 * The spawned child's Y index is a secondary slot, so $04F0,y/$04B0,y are
 * obj_size_04f0[y] (its $04E0) and obj_2_y_hi_04b0[y], and $0650,y/$0670,y
 * are the obj_hitbox_x_cmp_0650/obj_hitbox_y_cmp_0670 velocity aliases.
 * ---------------------------------------------------------------------------*/
static bool mm2_dripper_lbc30(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *p_state;
    uint8_t *p_anim;

    if (frame == NULL || nmi == NULL) { return false; }

    p_state = &frame->obj_size_04f0[slot];
    p_anim  = &frame->obj_anim_06a0[16u + slot];

    if (*p_state == 0x3Eu) {                          /* BC30/BC33 */
        if (*p_anim != 0x05u) {                       /* BC37/BC3A */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs);
        }
        if (frame->obj_draw_0680[16u + slot] != 0u) { /* BC3E */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs);
        }
        {   /* BC43: lda #$74 / jsr LF159 */
            uint8_t y = mm2_spawn_obj_lf159(frame, nmi, 0x74u, cbs);
            if (y != 0xFFu) {                         /* bcc: slot found */
                frame->obj_size_04f0[y] = frame->obj_2_type_0410[slot];
                frame->obj_2_y_hi_04b0[y] =
                    (uint8_t)(frame->obj_2_y_hi_04b0[y] + 0x04u);
                frame->obj_hitbox_x_cmp_0650[y] = 0xFFu;
                frame->obj_hitbox_y_cmp_0670[y] = 0xFFu;
            }
        }
        *p_state = 0u;                                /* BC61 */
    }

    (*p_state)++;                                     /* BC66 */
    if (*p_anim == 0x02u) {                           /* BC69 */
        *p_anim = 0u;
    }
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);   /* BC75 */
}

/* ---------------------------------------------------------------------------
 * LBC79 ($BC79, bank 0E) — type $74: the falling drip itself.
 * Runs the gravity/hazard step (LEEBA) each frame until its Y-collision helper
 * reports contact, then plays a ONE-SHOT landing SFX and latches $06A0 so it
 * never fires again (after which it just runs the stationary step LEFB3).
 *
 * ROM:
 *   LBC79: lda $06A0,x; beq LBC82; jsr LEFB3; rts    ; already splashed
 *   LBC82: lda #$00; sta $0680,x
 *          lda #$03; sta $01; lda #$04; sta $02; jsr LF02C
 *          lda $00; beq LBCA3
 *            ldy $04E0,x; lda LBC35,y; jsr LC051     ; $BC9C — the splash
 *            inc $06A0,x; rts
 *   LBCA3: jsr LEEBA; rts
 *
 * probe_apu on wilyStages: the ROM pushes $3D at frame 75213 and $3E at 75256
 * from $BC9C; with types $72/$73/$74 unimplemented the port emitted silence
 * there (APU divergence at 75216).
 * ---------------------------------------------------------------------------*/
static bool mm2_drip_lbc79(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    /* BC79: already splashed → stationary step only. */
    if (frame->obj_anim_06a0[16u + slot] != 0u) {
        return mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }

    frame->obj_draw_0680[16u + slot] = 0u;            /* BC82 */
    mm2_y_collision_lf02c(frame, slot, 0x03u, 0x04u, frame->collision_bank_16k);

    if (frame->z00_col_result == 0u) {                /* BC92 */
        return mm2_object_step_leeba(frame, nmi, slot, cbs);  /* BCA3 */
    }

    /* BC96: ldy $04E0,x / lda LBC35,y / jsr LC051 / inc $06A0,x */
    mm2_track_queue_push_lc051(
        frame, k_lbc35_drip_sfx[frame->obj_size_04f0[slot]]);
    frame->obj_anim_06a0[16u + slot]++;
    return false;
}

/* ---------------------------------------------------------------------------
 * LBCA9 / LBCB1 ($BCA9/$BCB1, bank 0E) — dropped-item object stepper.
 *
 * The L92F0/L9370 dispatch table is 128 entries wide (lo-bytes $92F0-$936F,
 * hi-bytes $9370-$93EF), not 64: object types $40-$7F have real handlers too.
 * Enemy item-drops (mm2_enemy_drop_lf25a) spawn secondary objects with type
 * $76/$77/$78/$79/$7A/$7B, which dispatch here:
 *   type $76,$78,$7A,$7B → $BCA9  (big items:  z01=7, z02=8)
 *   type $77,$79         → $BCB1  (small items: z01=3, z02=4)
 *
 * ROM ($BCA9 entry loads $01=7/Y=8; $BCB1 entry loads $01=3/Y=4; both merge
 * at $BCB7):
 *   $BCB7: lda $0420,x; cmp #$81; beq $BCF2        -- landed-state branch
 *   -- falling state ($BCBE) --
 *          jsr $EEBA (gravity + hazard/wall step); recheck active bit;
 *          lda $0640,x (yvel_hi); php (save sign); jsr $F0CF (X/Y tile
 *          collision → $00); plp; bpl done (yvel_hi >= 0 → still rising);
 *          lda $00; beq done (no collision); else LAND:
 *            $0110,x = $FA (despawn timer); $0640,x/$0660,x = 0 (stop);
 *            $0420,x = $81 (landed flag; keeps bit7 active, clears gravity).
 *   -- landed state ($BCF2) --
 *          lda $04E0,x; beq $BD04 (draw via $EFAF, no countdown);
 *          dec $0110,x; bne $BD00 (draw via $EFB3); else lsr $0420,x (despawn).
 *
 * Secondary-object field mapping (matches mm2_enemy_drop_lf25a's own spawn
 * init + mm2_object_step_leeef): $0420,x->obj_hp_0430; $04E0,x->obj_size_04f0;
 * $0110,x->obj_link_0110; and $0640/$0660,x with X=16+slot are the physical
 * $0650/$0670 aliases (obj_hitbox_x_cmp_0650/obj_hitbox_y_cmp_0670).
 * ---------------------------------------------------------------------------*/
static bool mm2_item_step_lbca9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 uint8_t slot, uint8_t z01, uint8_t z02,
                                 const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;

    /* ROM $0110,x is the despawn timer; for the secondary item (X=16+slot)
     * that physically resolves to $0120 = obj_dead_0120. */
    uint8_t *p_link = frame->obj_dispatch_secondary
                      ? &frame->obj_dead_0120[slot]
                      : &frame->obj_link_0110[slot];

    /* $BCB7: lda $0420,x; cmp #$81; beq $BCF2 */
    if (frame->obj_hp_0430[slot] == 0x81u) {
        /* $BCF2: landed state — blink/draw + despawn countdown. */
        if (frame->obj_size_04f0[slot] == 0u) {
            /* $BD04: jsr $EFAF (draw, no countdown while $04E0 == 0). */
            return mm2_object_step_lefaf(frame, nmi, slot, cbs);
        }
        /* $BCF7: dec $0110,x; bne $BD00 (draw); else despawn. */
        if (--(*p_link) != 0u) {
            /* $BD00: jsr $EFB3 (draw). */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs);
        }
        /* $BCFC: lsr $0420,x — clear active bit (despawn). */
        frame->obj_hp_0430[slot] >>= 1u;
        return true;
    }

    /* $BCBE: falling state — gravity + hazard/wall step. */
    (void)mm2_object_step_leeba(frame, nmi, slot, cbs);

    /* $BCCC: lda $0420,x; bpl $BCF1 — deactivated by the step. */
    if ((frame->obj_hp_0430[slot] & 0x80u) == 0u) {
        return true;
    }

    /* $BCD1: capture yvel_hi sign, then resolve tile collision.  ROM reads
     * $0640,x / $0660,x; for the secondary item (X=16+slot) those are the
     * physical $0650/$0670 aliases. */
    {
        uint8_t *p_yvhi = frame->obj_dispatch_secondary
                          ? &frame->obj_hitbox_x_cmp_0650[slot]
                          : &frame->obj_yvel_hi_0640[slot];
        uint8_t *p_yvlo = frame->obj_dispatch_secondary
                          ? &frame->obj_hitbox_y_cmp_0670[slot]
                          : &frame->obj_yvel_lo_0660[slot];
        uint8_t yvel_hi = *p_yvhi;
        mm2_xy_collision_lf0cf(frame, slot, z01, z02, frame->collision_bank_16k);

        /* $BCD9: bpl $BCF1 — yvel_hi >= 0 (rising) → not landing yet. */
        if ((yvel_hi & 0x80u) == 0u) {
            return false;
        }
        /* $BCDD: lda $00; beq $BCF1 — no tile collision → keep falling. */
        if (frame->z00_col_result == 0u) {
            return false;
        }
        /* $BCDF: LAND. */
        *p_link = 0xFAu;                        /* despawn timer */
        *p_yvhi = 0u;
        *p_yvlo = 0u;
        frame->obj_hp_0430[slot]      = 0x81u;  /* landed: active, gravity off */
        return false;
    }
}

/* ---------------------------------------------------------------------------
 * mm2_obj_type_dispatch_l92f0 — ROM L92F0/L9370 object-type handler table.
 *
 * Implements the ROM dispatch table for secondary object types.  The ROM
 * table is 128 entries wide; types $00-$3F are enemy/projectile handlers and
 * types $76-$7B are the dropped-item stepper (mm2_item_step_lbca9).  Other
 * $40-$7F entries are stage-specific and remain no-op (default) until needed.
 * Matches MM2ObjectHandlerFn signature; cast cbs from user.
 * Set as cbs->obj_update_handler (with cbs->user = cbs) for accurate traces.
 *
 * ROM table (bank 0E, L92F0[128] lo-bytes / L9370[128] hi-bytes):
 *   type $00,$01 → $948D   type $02     → $9523
 *   type $03     → $9555   type $04     → $95D7
 *   type $05     → $964E   type $06     → $9671
 *   type $07     → $9675   type $08     → $96E5
 *   type $09     → $976F   type $0A     → $9776
 *   type $0B,$0E → $982B   type $0C     → $982F
 *   type $0D     → $988F   type $0F     → $98E3
 *   type $10     → $9A43   type $11     → $9A65
 *   type $12     → $9A73   type $13     → $9C5B
 *   type $14     → $9C90   type $15     → $9DCE
 *   type $16     → $9E81   type $17     → $9F22
 *   type $18,$24,$35,$3B,$3F → $982B
 *   type $19     → $9FD1   type $1A     → $A136
 *   type $1B     → $A154   type $1C     → $A169
 *   type $1D     → $A2F4   type $1E     → $A3ED
 *   type $1F     → $A446   type $20     → $A47E
 *   type $21     → $A485   type $22     → $A4A6
 *   type $23     → $A4C2   type $25     → $A55A
 *   type $26     → $A5AB   type $27     → $A5B8
 *   type $28     → $A5C5   type $29     → $A62A
 *   type $2A     → $A6F1   type $2B     → $A70D
 *   type $2C     → $A72E   type $2D,$2E → $A7D7 (mm2_type2f_or_2d2e)
 *   type $2F     → $A7D3   type $30     → $A7F2
 *   type $31     → $A8EA   type $32     → $A9C3
 *   type $33     → $A9EC   type $34     → $AA4E
 *   type $36     → $AB89   type $37     → $ABA4
 *   type $38     → $AC12
 *   type $39     → $AC8F   type $3A     → $AC96
 *   type $3C     → $AD30   type $3D     → $AD4C
 *   type $3E     → $ADA3
 *   type $76,$78,$7A,$7B → $BCA9 (mm2_item_step_lbca9, big item drop)
 *   type $75             → $BCA9 (mm2_item_step_lbca9, big item drop)
 *   type $77,$79         → $BCB1 (mm2_item_step_lbca9, small item drop)
 * ---------------------------------------------------------------------------*/
/* ── LB2F0 ($B2F0, bank 0E) — type $4E Bubble Man falling-platform spawner ───
 * Secondary-dispatched stage object (obj_dispatch_secondary=1).  Three phases
 * keyed by obj_link_0110:
 *   link==0 : idle/settle.  When the animation counter reaches 2 it launches
 *             with a fixed ballistic velocity (flags=$87, gravity on) and
 *             advances link to 1; otherwise it runs the stationary stepper
 *             LEFB3 (cull/hazard) and, on death, spawns a child type $4F.
 *   link==1 : falling platform.  Runs LF0CF tile collision; once it is moving
 *             down (saved yvel_hi sign) and hits a tile it snaps, zeroes its
 *             velocity, clears gravity, latches state $3E and drops link to 0.
 *             If the player is exactly $10 above (player_Y - obj_Y == $10) it
 *             instead arms the periodic-emitter phase (state $12, link 2).
 *   link>=2 : periodic type-$35 child emitter.  Each time state hits 0 it
 *             queues track $25, spawns a $35 child and writes that child's
 *             hitbox descriptor from four ROM tables indexed by the link value
 *             (2..6).  link wraps at 6 back to 0/state $3F, else increments.
 * Field map (secondary): $0420→MM2_OFLAGS(obj_hp_0430), $04E0→obj_size_04f0,
 * $06A0→obj_anim_06a0[16+s], $0680→obj_draw_0680[16+s], $0110→obj_link_0110,
 * $06C0→obj_06d0, velocities shared [16], $04A0,x→pool-B obj_2_y_hi_04b0,
 * absolute $04A0→player obj_y_hi_04a0[0].  Child writes ($0670/$0650/$0630/
 * $0610,Y and $04F0,Y) target the spawned slot's shared [16] hitbox arrays.
 * ---------------------------------------------------------------------------*/
static bool mm2_stage_obj_l4e_lb2f0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* ROM hitbox tables $B40B/$B410/$B415/$B41A, indexed by link (2..6). */
    static const uint8_t k_b40b_0670[7] = { 0x04u, 0x60u, 0x6Au, 0xA0u, 0x88u, 0x12u, 0x58u };
    static const uint8_t k_b410_0650[7] = { 0x12u, 0x58u, 0xFBu, 0xFCu, 0xFDu, 0xFEu, 0xFFu };
    static const uint8_t k_b415_0630[7] = { 0xFEu, 0xFFu, 0x8Cu, 0x4Eu, 0x9Au, 0xC2u, 0xD2u };
    static const uint8_t k_b41a_0610[7] = { 0xC2u, 0xD2u, 0x06u, 0x07u, 0x07u, 0x07u, 0x07u };
    bool killed;

    if (frame == NULL || nmi == NULL) { return false; }

    /* Secondary-dispatched (X = 16 + slot): ROM $0110,x = obj_dead_0120[slot]
     * (link/phase) and $0600/$0620/$0640/$0660,x = the obj_hitbox_* physical
     * velocity aliases (type $4E is in s_secondary_velocity_physical, so the
     * LEEEF mover / LF02C collision read/write those same bytes). */
    if (frame->obj_dead_0120[slot] == 0u) {                 /* B2F3: bne B339 */
        if (frame->obj_size_04f0[slot] != 0u) {             /* B2F8: bne B322 */
            if (frame->obj_anim_06a0[16 + slot] == 0u) {    /* B325: bne B32A */
                frame->obj_draw_0680[16 + slot] = 0u;       /* B327 */
            }
            frame->obj_size_04f0[slot]--;                   /* B32A: dec state */
        } else if (frame->obj_anim_06a0[16 + slot] == 2u) { /* B2FF: bne B32D */
            MM2_OFLAGS(frame, slot) = 0x87u;                /* B301 */
            (void)mm2_facing_dist_lefee(frame, slot);       /* B306 */
            frame->obj_hitbox_y_cmp_0670[slot] = 0x78u;     /* B309 */
            frame->obj_hitbox_x_cmp_0650[slot] = 0x04u;     /* B30E */
            frame->obj_hitbox_x_ref_0630[slot] = 0xC9u;     /* B313 */
            frame->obj_hitbox_mask_0610[slot]  = 0x01u;     /* B318 */
            frame->obj_dead_0120[slot]++;                   /* B31D → 1 */
        }
        /* B32D */
        killed = mm2_object_step_lefb3(frame, nmi, slot, cbs);
        if (!killed) { return false; }                      /* B330/B335 rts */
        goto spawn_4f;                                      /* B332 → B3FB */
    }

    if (frame->obj_dead_0120[slot] == 1u) {                 /* B33B: bne B39A */
        uint8_t yvel_hi;
        frame->obj_anim_06a0[16 + slot] = 2u;               /* B33D */
        yvel_hi = frame->obj_hitbox_x_cmp_0650[slot];       /* B342 (php) */
        mm2_xy_collision_lf0cf(frame, slot, 0x0Fu, 0x1Cu, frame->collision_bank_16k); /* B34E */
        if ((yvel_hi & 0x80u) == 0u) { goto eeba_only; }    /* B352 bpl B336 */
        if (frame->z00_col_result == 0u) { goto eeba_only; }/* B356 beq B336 */
        mm2_track_queue_push_lc051(frame, 0x21u);           /* B358 */
        frame->obj_anim_06a0[16 + slot] = 3u;               /* B35D */
        frame->obj_hitbox_mask_0610[slot]  = 0u;            /* B362 */
        frame->obj_hitbox_x_ref_0630[slot] = 0u;            /* B367 */
        frame->obj_hitbox_y_cmp_0670[slot] = 0u;            /* B36A */
        frame->obj_hitbox_x_cmp_0650[slot] = 0u;            /* B36D */
        frame->obj_draw_0680[16 + slot] = 0u;               /* B370 */
        MM2_OFLAGS(frame, slot) &= 0xFBu;                   /* B376 clear gravity */
        frame->obj_size_04f0[slot] = 0x3Eu;                 /* B37B */
        frame->obj_dead_0120[slot]--;                       /* B380 → 0 */
        if ((uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_2_y_hi_04b0[slot]) == 0x10u) {
            frame->obj_size_04f0[slot] = 0x12u;             /* B38E */
            frame->obj_dead_0120[slot] = 2u;                /* B393 */
        }
        goto dec_eeba;                                      /* B38C/B398 → B3EF */
    }

    /* B39A: link >= 2 — periodic $35 emitter */
    if (frame->obj_anim_06a0[16 + slot] == 0u) {            /* B39D: bne B3A4 */
        frame->obj_draw_0680[16 + slot] = 0u;               /* B39F */
    }
    if (frame->obj_size_04f0[slot] != 0u) { goto dec_eeba; }/* B3A7: bne B3EF */
    {
        uint8_t link = frame->obj_dead_0120[slot];
        uint8_t cmp_val;
        mm2_track_queue_push_lc051(frame, 0x25u);           /* B3A9 */
        (void)mm2_facing_dist_lefee(frame, slot);           /* B3AE */
        {
            uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x35u, cbs); /* B3B3 */
            if (child != 0xFFu) {                           /* B3B6 bcs B3D4 */
                uint8_t idx = link;                         /* B3BB tax (X=link) */
                frame->obj_hitbox_y_cmp_0670[child] = k_b40b_0670[idx & 0x07u];
                frame->obj_hitbox_x_cmp_0650[child] = k_b410_0650[idx & 0x07u];
                frame->obj_hitbox_x_ref_0630[child] = k_b415_0630[idx & 0x07u];
                frame->obj_hitbox_mask_0610[child]  = k_b41a_0610[idx & 0x07u];
                cmp_val = idx;                              /* B3D4 txa: A=link */
            } else {
                cmp_val = slot; /* spawn fail: X unchanged = slot (ROM quirk) */
            }
        }
        if (cmp_val == 6u) {                                /* B3D7 cmp #6 / bne B3E7 */
            frame->obj_dead_0120[slot] = 0u;                /* B3DB */
            frame->obj_size_04f0[slot] = 0x3Fu;             /* B3E0 */
        } else {
            frame->obj_size_04f0[slot] = 0x12u;             /* B3E7 */
            frame->obj_dead_0120[slot]++;                   /* B3EC */
        }
    }

dec_eeba:
    frame->obj_size_04f0[slot]--;                           /* B3EF dec state */
eeba_only:
    killed = mm2_object_step_leeba(frame, nmi, slot, cbs);  /* B3F2 */
    if (!killed) { return false; }                          /* B3F5/B3FA rts */

spawn_4f:
    if (frame->obj_06d0[slot] != 0u) { return true; }       /* B3FB/B3FE bne rts */
    {
        uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x4Fu, cbs); /* B402 */
        if (child != 0xFFu) {                               /* B405 bcs rts */
            frame->obj_size_04f0[child] = 0x7Eu;            /* B409 */
        }
    }
    return true;
}

/* ── LB421 ($B421, bank 0E) — type $4F Bubble Man spawned emitter ───────────
 * Secondary-dispatched.  Runs LF0CF tile collision (z01=$0B, z02=$0C), then a
 * two-stage cadence keyed by obj_anim_06a0/obj_size_04f0/obj_link_0110:
 *   first frame (anim 0, state 0): arm (anim→1, state $1F, clear flag bit3);
 *   each time state reaches 0: queue track $25, spawn a type-$35 child with
 *   hitbox mask 2, then advance link.  link wraps at 3 → reset (link 0, anim 0,
 *   state $7E, set flag bit3), otherwise reloads state $1F.  Ends by
 *   decrementing state and running the moving stepper LEEBA.  Same secondary
 *   field map as LB2F0. ------------------------------------------------------*/
static bool mm2_stage_obj_l4f_lb421(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    (void)mm2_facing_dist_lefee(frame, slot);               /* B421 */
    frame->obj_draw_0680[16 + slot] = 0u;                   /* B426 */
    mm2_xy_collision_lf0cf(frame, slot, 0x0Bu, 0x0Cu, frame->collision_bank_16k); /* B431 */

    if (frame->obj_anim_06a0[16 + slot] == 0u) {            /* B437: bne B453 */
        frame->obj_anim_06a0[16 + slot] = 0u;               /* B43B (A=0) */
        if (frame->obj_size_04f0[slot] != 0u) { goto dec_eeba; } /* B441: bne B48F */
        frame->obj_anim_06a0[16 + slot]++;                  /* B443 → 1 */
        frame->obj_size_04f0[slot] = 0x1Fu;                 /* B446 */
        MM2_OFLAGS(frame, slot) &= 0xF7u;                   /* B44E clear bit3 */
    }
    if (frame->obj_size_04f0[slot] != 0u) { goto dec_eeba; }/* B456: bne B48F */
    mm2_track_queue_push_lc051(frame, 0x25u);               /* B458 */
    {
        uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x35u, cbs); /* B45F */
        if (child != 0xFFu) {                               /* B462 bcs B469 */
            frame->obj_hitbox_mask_0610[child] = 0x02u;     /* B466 */
        }
    }
    /* B469: `inc $0110,x` — for a secondary object (X=16+slot) $0110,x is the
     * pool-B link obj_dead_0120[slot], NOT obj_link_0110 ($0100,x, the strike
     * latch LE5EC clears every frame).  Using the latch, the burst counter
     * never reached 3, so the emitter never paused and fired an extra shot. */
    frame->obj_dead_0120[slot]++;                          /* B469 */
    if (frame->obj_dead_0120[slot] == 3u) {                /* B46F cmp 3 / bne B48A */
        frame->obj_dead_0120[slot] = 0u;                    /* B475 */
        frame->obj_anim_06a0[16 + slot] = 0u;               /* B478 */
        frame->obj_size_04f0[slot] = 0x7Eu;                 /* B47B */
        MM2_OFLAGS(frame, slot) |= 0x08u;                   /* B483 set bit3 */
    } else {
        frame->obj_size_04f0[slot] = 0x1Fu;                 /* B48A */
    }

dec_eeba:
    frame->obj_size_04f0[slot]--;                           /* B48F dec state */
    return mm2_object_step_leeba(frame, nmi, slot, cbs);    /* B492 */
}

/* ── LB01B ($B01B, bank 0E) — type $46 edge-avoiding jumper enemy ───────────
 * Secondary-dispatched.  link 0 = walk: two forward LCBC3 tile probes decide
 * turns — probe 1 forward+below (Y+9) turns at a LEDGE (no ground ahead),
 * probe 2 forward at feet (Y) turns at a WALL.  When the player is within 5px
 * vertically AND within $11px horizontally, it hops (anim 1, Y-=8, state $70,
 * link→1).  link 1 = airborne hop timer counting state down; on 0 it lands
 * (Y+=8, link→0).  Same secondary field map as LB2F0.
 * $06E0,x → obj_06f0[slot]; velocities are the shared [16] arrays. ------------*/
static bool mm2_stage_obj_l46_lb01b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t off_lo, off_page, x_hi, x_page, z08, z09, z00, dy, saved, dist;
    uint16_t sum;

    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_dead_0120[slot] != 0u) { goto airborne; } /* B01E/B020 */

    /* ── link 0: walk with ledge/wall turn (B023) ─────────────────────────── */
    if (MM2_OFLAGS(frame, slot) & 0x40u) {          /* B027: facing-right */
        off_lo = 0x08u; off_page = 0x00u;           /* B0F6[0]/B0F8[0]: +8 */
    } else {
        off_lo = 0xF8u; off_page = 0xFFu;           /* B0F6[1]/B0F8[1]: -8 */
    }
    x_hi   = frame->obj_2_x_hi_0470[slot];          /* $0460,x */
    x_page = frame->obj_2_x_page_0450[slot];        /* $0440,x */
    sum = (uint16_t)x_hi + off_lo;                  /* B030-B036 */
    z08 = (uint8_t)sum;                             /* $08 */
    z09 = (uint8_t)(x_page + off_page + (uint8_t)(sum >> 8u)); /* $09 (B038-B03E) */

    /* Probe 1: forward + below (Y+9).  Empty → at a ledge → turn (B04F). */
    z00 = mm2_wall_collision_lcbc3(frame, z08, z09,
              (uint8_t)(frame->obj_2_y_hi_04b0[slot] + 0x09u), 0u,
              frame->collision_bank_16k);
    if (z00 == 0u) { goto turn; }                   /* B04F beq */
    /* Probe 2: forward at feet (Y).  Empty → no wall → keep walking (B05D). */
    z00 = mm2_wall_collision_lcbc3(frame, z08, z09,
              frame->obj_2_y_hi_04b0[slot], 0u, frame->collision_bank_16k);
    if (z00 == 0u) { goto walk_cont; }              /* B05D beq */
turn:
    MM2_OFLAGS(frame, slot) ^= 0x40u;               /* B05F flip facing */
walk_cont:
    frame->obj_hitbox_mask_0610[slot] = 0x00u;      /* B069 ($0600,x → $0610 sec) */
    frame->obj_hitbox_x_ref_0630[slot] = 0x41u;     /* B06E walk speed ($0620,x → $0630) */

    /* Unsigned |player_Y - obj_Y| (SEC/SBC/BCS/negate, B071-B07C). */
    if (frame->obj_y_hi_04a0[0] >= frame->obj_2_y_hi_04b0[slot]) {
        dy = (uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_2_y_hi_04b0[slot]);
    } else {
        dy = (uint8_t)(frame->obj_2_y_hi_04b0[slot] - frame->obj_y_hi_04a0[0]);
    }
    if (dy >= 0x05u) { goto walk_step; }            /* B080 bcs */

    /* Vertically aligned: try to hop toward the player. */
    frame->obj_hitbox_x_ref_0630[slot] = 0x00u;     /* B084 ($0620,x → $0630 sec) */
    frame->obj_hitbox_mask_0610[slot] = 0x02u;      /* B089 ($0600,x → $0610 sec) */
    saved = MM2_OFLAGS(frame, slot);                /* B08C-B08F php/pha */
    dist  = mm2_facing_dist_lefee(frame, slot);     /* B090 (sets $00=dist) */
    MM2_OFLAGS(frame, slot) = saved;                /* B093-B094 restore facing */
    if (dist >= 0x11u) { goto walk_step; }          /* B09B bcs */

    frame->obj_anim_06a0[16 + slot] = 0x01u;        /* B09F jump pose */
    frame->obj_2_y_hi_04b0[slot] =
        (uint8_t)(frame->obj_2_y_hi_04b0[slot] - 0x08u); /* B0A8 Y-=8 */
    frame->obj_size_04f0[slot] = 0x70u;             /* B0AD hop timer */
    MM2_OFLAGS(frame, slot) &= 0xF7u;               /* B0B5 clear bit3 */
    frame->obj_dead_0120[slot]++;                   /* B0B8 → 1 (secondary $0110,X) */
    goto airborne;                                  /* B0BB bne */
walk_step:
    frame->obj_anim_06a0[16 + slot] = 0x00u;        /* B0BF */
    frame->obj_06f0[slot] = 0x07u;                  /* B0C4 $06E0,x */
    return mm2_object_step_leeba(frame, nmi, slot, cbs); /* B0C7 */

airborne:
    /* ── link 1: airborne hop timer (B0CB) ────────────────────────────────── */
    if (frame->obj_anim_06a0[16 + slot] == 0x05u) { /* B0CE cmp 5 */
        frame->obj_anim_06a0[16 + slot] = 0x01u;    /* B0D4 loop anim */
    }
    frame->obj_06f0[slot] = 0x09u;                  /* B0D9 $06E0,x */
    frame->obj_size_04f0[slot]--;                   /* B0DC dec state */
    if (frame->obj_size_04f0[slot] == 0u) {         /* B0DF bne */
        frame->obj_dead_0120[slot]--;               /* B0E1 → 0 land */
        frame->obj_anim_06a0[16 + slot] = 0x00u;    /* B0E6 */
        frame->obj_2_y_hi_04b0[slot] =
            (uint8_t)(frame->obj_2_y_hi_04b0[slot] + 0x08u); /* B0EF Y+=8 */
    }
    return mm2_object_step_lefb3(frame, nmi, slot, cbs); /* B0F2 */
}

/* ── LB496 ($B496, bank 0E) — type $50 periodic type-$51 emitter ────────────
 * Secondary-dispatched.  When its state ($04E0,x) hits 0 it reloads to $20 and,
 * provided fewer than 3 type-$51 objects are active and the player is within
 * $48px, spawns a type-$51 child (position copied from the parent by LF159),
 * nudged up $0C px with child state $1F.  Always decrements state and runs the
 * moving stepper LEFB3.  Same secondary field map as LB2F0. -----------------*/
static bool mm2_stage_obj_l50_lb496(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_size_04f0[slot] == 0u) {              /* B499 bne dec */
        frame->obj_size_04f0[slot] = 0x20u;              /* B49D reload */
        if (!l96cf_count_active(frame, 0x51u, 3u)) {     /* B4A9 bcs: skip if ≥3 */
            uint8_t dist = mm2_facing_dist_lefee(frame, slot); /* B4AB (sets $00) */
            if (dist < 0x48u) {                          /* B4B2 bcs: skip if far */
                uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x51u, cbs); /* B4B6 */
                if (child != 0xFFu) {                    /* B4B9 bcs: skip on fail */
                    frame->obj_2_y_hi_04b0[child] =
                        (uint8_t)(frame->obj_2_y_hi_04b0[child] - 0x0Cu); /* B4C1 */
                    frame->obj_size_04f0[child] = 0x1Fu; /* B4C6 */
                }
            }
        }
    }
    frame->obj_size_04f0[slot]--;                        /* B4C9 dec state */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs); /* B4CC */
}

/* ── LAF4C ($AF4C, bank 0E) — Air Man platform pattern-buffer fill ──────────
 * Copies 4 consecutive bytes from k_af69[y_idx..] into the five parallel
 * pattern-fanout buffers ($0356/$0376/$0386/$0396/$03A6) starting at x_idx.
 * These feed the L9115 CHR fanout that reveals/animates the platform tiles.   */
static void mm2_airplat_pattern_fill_laf4c(MM2FrameState *frame,
                                           MM2ResetNmiState *nmi,
                                           uint8_t x_idx, uint8_t y_idx)
{
    static const uint8_t k_af69[16] = {
        0x0Fu, 0x21u, 0x21u, 0x21u,  0x0Fu, 0x31u, 0x35u, 0x21u,
        0x0Fu, 0x30u, 0x25u, 0x10u,  0x0Fu, 0x30u, 0x15u, 0x0Fu
    };
    uint8_t i;
    if (frame == NULL || nmi == NULL) { return; }
    for (i = 0u; i < 4u; ++i) {                          /* AF4E: $02 = 3 → 4x */
        uint8_t v = k_af69[(uint8_t)(y_idx + i) & 0x0Fu];
        uint8_t x = (uint8_t)(x_idx + i);
        uint8_t p = (uint8_t)(x & 0x0Fu);
        /* ROM writes the reveal value to $0356 (the live palette) AND to the
         * four LC427 animation frames $0376/$0386/$0396/$03A6.  In this port
         * $0356 is uploaded to the PPU from nmi->pal_out_0356 /
         * nmi_palette_stream (NOT frame->obj_pattern_0356, which is never
         * uploaded), and the animation source is nmi->pal_table_0376
         * (16 bytes/frame: $0376/$0386/$0396/$03A6 = frames 0..3).  Route the
         * reveal there so the platform body actually materialises on screen. */
        nmi->pal_out_0356[x & 0x1Fu]       = v;          /* AF53 $0356 */
        nmi->nmi_palette_stream[x & 0x1Fu] = v;          /* keep upload alias in sync */
        nmi->pal_table_0376[p]             = v;          /* AF56 $0376 frame 0 */
        nmi->pal_table_0376[16u + p]       = v;          /* AF59 $0386 frame 1 */
        nmi->pal_table_0376[32u + p]       = v;          /* AF5C $0396 frame 2 */
        nmi->pal_table_0376[48u + p]       = v;          /* AF5F $03A6 frame 3 */
    }
}

/* ── LAE49 ($AE49, bank 0E) — type $40/$41 Air Man floating-platform spawner ─
 * Secondary-dispatched.  Faces the player (LEFEE), then:
 *   - flag bit5 set: reveal gate — when the platform's pattern byte reaches $15
 *     it jumps the reveal counter to 4 (fully materialised); otherwise, once the
 *     player is within $60px it arms (flags→$82); still-far & unrevealed → tail.
 *   - reveal counter ($0620) < 4: advance the 4-frame pattern reveal via LAF4C
 *     (every 4 timer ticks).
 *   - counter >= 4 and player within $28px: every $40 timer ticks spawn a type
 *     $45 rider (capped at 3 active) offset ±29px in X per facing, +3 in Y.
 *   - 16-bit lifetime counter ($0640:$0660) at zero: burst two type-$44 debris
 *     children (Y-$25, X ±29) then reload the counter to $0148; each frame the
 *     counter decrements.  Ends by ticking the timer and running LEFB3.
 * Secondary field map per LB2F0.  $0620/$0600/$0640/$0660 are the shared
 * velocity bytes repurposed as counters here. -------------------------------*/
static bool mm2_stage_obj_l40_lae49(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    static const uint8_t k_af79[2] = { 0x08u, 0x0Cu }; /* pattern base index */
    static const uint8_t k_af7b[2] = { 0xC3u, 0x83u }; /* $45 child flags */
    static const uint8_t k_af7d[2] = { 0x1Du, 0xE3u }; /* child X-hi offset   */
    static const uint8_t k_af7f[2] = { 0x00u, 0xFFu }; /* child X-page offset */
    uint8_t dist, y0, pat_base;

    if (frame == NULL || nmi == NULL) { return false; }

    /* ROM `stx $2B` in the L925B loop makes $2B the current (secondary) slot,
     * so the LF160 spawns below copy this platform's own position into their
     * children.  The C loop does not set z2b_spawn_timer, and LF160 copies from
     * the pool-A position arrays regardless of pool; set it here and re-source
     * each child's base position from this platform's pool-B fields after the
     * spawn (the same idiom LEEBA/LEFB3 use for enemy item-drops). */
    frame->z2b_spawn_timer = slot;

    dist     = mm2_facing_dist_lefee(frame, slot);              /* AE49 */
    y0       = (uint8_t)(frame->obj_2_type_0410[slot] - 0x40u); /* AE4D-52 */
    pat_base = k_af79[y0 & 0x01u];                              /* AE53-56 ($01) */

    if (MM2_OFLAGS(frame, slot) & 0x20u) {                      /* AE58-5D */
        if (nmi->pal_out_0356[(uint8_t)(pat_base + 2u) & 0x1Fu]
                == 0x15u) {                                     /* AE61-66 */
            *v_xlo(frame, slot) = 0x04u;                       /* AE68-6A */
            MM2_OFLAGS(frame, slot) = 0x82u;                    /* AE75-77 */
        } else if (dist >= 0x60u) {                             /* AE6F-73 bcs */
            goto tail;                                          /* → AE9B/AF45 */
        } else {
            MM2_OFLAGS(frame, slot) = 0x82u;                    /* AE75-77 */
        }
    }

    if (*v_xlo(frame, slot) < 0x04u) {                         /* AE7A-7F */
        /* reveal counter < 4: advance the pattern every 4 timer ticks */
        if ((frame->obj_size_04f0[slot] & 0x03u) != 0u) {      /* AE81-86 */
            goto tail;
        }
        frame->obj_size_04f0[slot] = 0u;                       /* AE88 */
        {
            uint8_t cnt = *v_xlo(frame, slot);                 /* AE8B */
            *v_xlo(frame, slot) = (uint8_t)(cnt + 1u);         /* AE8E inc */
            mm2_airplat_pattern_fill_laf4c(frame, nmi, pat_base,
                                           (uint8_t)(cnt << 2u)); /* AE91-96 */
        }
        goto tail;                                             /* AE9B */
    }

    /* AE9E: fully revealed — spawn a $45 rider when close */
    if (dist < 0x28u) {                                        /* AE9E-A2 */
        if ((frame->obj_size_04f0[slot] & 0x3Fu) == 0u) {      /* AEA4-A9 */
            if (!l96cf_count_active(frame, 0x45u, 3u)) {       /* AEAB-B4 */
                uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x45u, cbs); /* AEB6-B8 */
                if (child != 0xFFu) {                          /* AEBB bcs */
                    uint8_t  xi = (uint8_t)(*v_xhi(frame, slot) & 0x01u); /* AEBD-C2 */
                    uint16_t s;
                    /* LF160 seeded the child from pool-A; re-source this
                     * platform's pool-B position (what ROM $0470/$0450/$04B0,Y
                     * from $2B=16+slot already holds) before the offsets. */
                    frame->obj_2_x_lo_0490[child]   = frame->obj_2_x_lo_0490[slot];
                    frame->obj_2_x_hi_0470[child]   = frame->obj_2_x_hi_0470[slot];
                    frame->obj_2_x_page_0450[child] = frame->obj_2_x_page_0450[slot];
                    frame->obj_2_y_lo_04d0[child]   = frame->obj_2_y_lo_04d0[slot];
                    frame->obj_2_y_hi_04b0[child]   = frame->obj_2_y_hi_04b0[slot];
                    MM2_OFLAGS(frame, child) = k_af7b[xi];     /* AEC3-C6 */
                    frame->obj_2_y_hi_04b0[child] =
                        (uint8_t)(frame->obj_2_y_hi_04b0[child] + 0x03u); /* AEC9-CF */
                    s = (uint16_t)frame->obj_2_x_hi_0470[child] + k_af7d[xi]; /* AED2-D6 */
                    frame->obj_2_x_hi_0470[child] = (uint8_t)s;             /* AED9 */
                    frame->obj_2_x_page_0450[child] = (uint8_t)
                        (frame->obj_2_x_page_0450[child] + k_af7f[xi]
                         + (uint8_t)(s >> 8u));                /* AEDC-E2 */
                    frame->obj_size_04f0[child] = 0x3Fu;       /* AEE5-E7 */
                    (*v_xhi(frame, slot))++;                   /* AEEC inc */
                }
            }
        }
    }

    /* AEEF: 16-bit lifetime counter at zero → burst two $44 debris children */
    if ((*v_ylo(frame, slot) | *v_yhi(frame, slot)) == 0u) {   /* AEEF-F5 */
        uint8_t li;
        for (li = 1u; (int8_t)li >= 0; --li) {                 /* $01 = 1,0 */
            uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x44u, cbs); /* AEFB-FD */
            uint16_t s;
            if (child == 0xFFu) { break; }                     /* AF00 bcs AF2A */
            /* Re-source this platform's pool-B position (see the $45 spawn). */
            frame->obj_2_x_lo_0490[child]   = frame->obj_2_x_lo_0490[slot];
            frame->obj_2_x_hi_0470[child]   = frame->obj_2_x_hi_0470[slot];
            frame->obj_2_x_page_0450[child] = frame->obj_2_x_page_0450[slot];
            frame->obj_2_y_lo_04d0[child]   = frame->obj_2_y_lo_04d0[slot];
            frame->obj_2_y_hi_04b0[child]   = frame->obj_2_y_hi_04b0[slot];
            /* AF02-07: SBC #$24 with carry clear (LF159 success) → subtract $25 */
            frame->obj_2_y_hi_04b0[child] =
                (uint8_t)(frame->obj_2_y_hi_04b0[child] - 0x25u);
            s = (uint16_t)frame->obj_2_x_hi_0470[child] + k_af7d[li & 0x01u]; /* AF0C-10 */
            frame->obj_2_x_hi_0470[child] = (uint8_t)s;                       /* AF13 */
            frame->obj_2_x_page_0450[child] = (uint8_t)
                (frame->obj_2_x_page_0450[child] + k_af7f[li & 0x01u]
                 + (uint8_t)(s >> 8u));                        /* AF16-1C */
            frame->obj_size_04f0[child] = 0x78u;               /* AF1F-21 */
        }
        *v_ylo(frame, slot) = 0x48u;                           /* AF2A-2C */
        *v_yhi(frame, slot) = 0x01u;                           /* AF2F-31 → $0148 */
    }

    /* AF34: decrement 16-bit lifetime counter ($0640:$0660) by one */
    {
        uint16_t c = (uint16_t)(((uint16_t)*v_yhi(frame, slot) << 8u)
                                | *v_ylo(frame, slot));
        c = (uint16_t)(c - 1u);
        *v_ylo(frame, slot) = (uint8_t)c;
        *v_yhi(frame, slot) = (uint8_t)(c >> 8u);
    }

tail:
    frame->obj_size_04f0[slot]++;                              /* AF45 inc timer */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);       /* AF48 */
}

/* ── LAF81 ($AF81, bank 0E) — type $42/$43 Air Man platform despawn/reset ────
 * Secondary-dispatched.  Halves the object flags (clears the active low bit),
 * marks the slot dead ($0120→$FF), clears its respawn-presence entry
 * ($0140[link]→0), and resets the platform's pattern buffers to the default
 * group via LAF4C.  No stepper — the slot is culled by the object framework. */
static void mm2_stage_obj_l42_laf81(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot)
{
    static const uint8_t k_af79[2] = { 0x08u, 0x0Cu };
    uint8_t link, y0;

    if (frame == NULL || nmi == NULL) { return; }

    MM2_OFLAGS(frame, slot) >>= 1u;                            /* AF81 lsr */
    /* Secondary dispatch (X=16+slot): ROM `sta $0120,x` = $0130+slot =
     * obj_0130[slot] (the LD7CC dead marker), and `ldy $0110,x` = $0120+slot =
     * obj_dead_0120[slot] (the respawn-gate index) — same LD7CC map as
     * mm2_obj_lef8f_clear_registry's z4e!=0 branch. */
    frame->obj_0130[slot] = 0xFFu;                             /* AF84-88: sta $0120,x */
    link = frame->obj_dead_0120[slot];                         /* AF89-8B: ldy $0110,x */
    *mm2_spawn_gate_0140(frame, link) = 0u;                    /* AF8C-8E: sta $0140,y (full 32-byte table) */
    y0 = (uint8_t)(frame->obj_2_type_0410[slot] - 0x42u);      /* AF91-97 */
    mm2_airplat_pattern_fill_laf4c(frame, nmi, k_af79[y0 & 0x01u], 0u); /* AF98-9D */
}

/* ── LAFA1 ($AFA1, bank 0E) — type $44 Air Man platform-debris chunk ─────────
 * Secondary-dispatched child spawned by LAE49.  A 3-phase state machine keyed
 * on its link ($0110,x → obj_dead_0120, per the LE55A pool-B map):
 *   link 0: sit still for $3E frames (zero Y velocity), then advance link.
 *   link 1: burst upward ($FE.C0 ≈ -1.25 px/frame) for $0B frames, advance link.
 *   link>=2: LSR the flags to clear the active bit → the framework culls the
 *            slot (this is the despawn the chunk was missing while undispatched).
 * While its per-phase timer ($04E0,x → obj_size_04f0) is non-zero it just
 * decrements it and runs the LEEBA velocity+anim stepper.  $0640/$0660,x are
 * the Y-velocity bytes; for this secondary object (X=16+slot) they resolve to
 * the physical aliases obj_hitbox_x_cmp_0650/obj_hitbox_y_cmp_0670 (routed via
 * v_yhi/v_ylo), which LEEEF integrates — matching the ROM so the debris moves
 * from its LD77C-seeded velocity instead of sitting frozen. ----------------*/
static bool mm2_stage_obj_l44_lafa1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_size_04f0[slot] == 0u) {                    /* AFA1-A4 */
        uint8_t link = frame->obj_dead_0120[slot];             /* AFA6 $0110,x */
        if (link < 0x01u) {                                    /* AFA9-AB bcs */
            frame->obj_size_04f0[slot]   = 0x3Eu;              /* AFAD-B1 */
            *v_yhi(frame, slot) = 0u;                          /* AFB2-B6 */
            *v_ylo(frame, slot) = 0u;                          /* AFB7 */
            frame->obj_dead_0120[slot]++;                      /* AFBA inc link */
        } else if (link == 0x01u) {                            /* AFBF bne */
            *v_ylo(frame, slot) = 0xC0u;                       /* AFC1-C3 */
            *v_yhi(frame, slot) = 0xFEu;                       /* AFC6-C8 */
            frame->obj_size_04f0[slot]    = 0x0Bu;             /* AFCB-CD */
            frame->obj_dead_0120[slot]++;                      /* AFD0 inc link */
        } else {                                               /* AFD5 link>=2 */
            MM2_OFLAGS(frame, slot) >>= 1u;                    /* AFD5 lsr flags */
            return true;                                       /* AFD8 rts (no step) */
        }
    }
    frame->obj_size_04f0[slot]--;                              /* AFD9 dec state */
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* AFDC jsr EEBA */
}

/* ── LAFE0 ($AFE0, bank 0E) — type $45 Air Man platform-rider ────────────────
 * Secondary-dispatched child spawned by LAE49.  Link-keyed ($0110,x →
 * obj_dead_0120):
 *   link 0: seed a downward drift ($03.33 px/frame, X velocity zeroed) and a
 *           $1A-frame fall timer, advance link.
 *   link 1: once the fall timer expires, advance link (to 2).
 *   link 2: run the bank-0E LA4A6 tail inline — when its $10-frame timer hits
 *           zero, aim its velocity at the player (LF197 speed $0042) and reload
 *           the timer; otherwise decrement and step.  This is what makes a
 *           landed rider home toward Mega Man instead of sitting inert.
 * $04E0,x → obj_size_04f0 (secondary state); $0600/$0620/$0640/$0660,x are the
 * X/Y velocity bytes — for this secondary object (X=16+slot) they resolve to
 * the physical aliases obj_hitbox_mask_0610/x_ref_0630/x_cmp_0650/y_cmp_0670
 * (routed via the v_xhi/v_xlo/v_yhi/v_ylo accessors), which LEEEF integrates.
 * NOTE: LF197 reads the primary
 * Y array (obj_y_hi_04a0) for its vertical aim, matching the existing type-$22
 * reuse; for this secondary rider that is a minor terminal-phase aim
 * imperfection, not a correctness/crash issue. -----------------------------*/
static bool mm2_stage_obj_l45_lafe0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_dead_0120[slot] == 0x02u) {                 /* AFE0-E5 */
        /* AFE7 JMP LA4A6 (bank-0E copy) — inlined with secondary state field. */
        if (frame->obj_size_04f0[slot] == 0u) {                /* A4A6-A9 */
            mm2_aim_velocity_lf197(frame, slot, 0x42u, 0x00u); /* A4AB-B3 */
            frame->obj_size_04f0[slot] = 0x10u;                /* A4B6-B8 */
        }
        frame->obj_size_04f0[slot]--;                          /* A4BB dec state */
        return mm2_object_step_leeba(frame, nmi, slot, cbs);   /* A4BE jsr EEBA */
    }

    if (frame->obj_size_04f0[slot] == 0u) {                    /* AFEA-ED */
        if (frame->obj_dead_0120[slot] != 0u) {                /* AFEF-F2 */
            frame->obj_dead_0120[slot]++;                      /* B010 inc link→2 */
            return true;                                       /* B013 rts */
        }
        frame->obj_size_04f0[slot]    = 0x1Au;                 /* AFF4-F6 */
        *v_xhi(frame, slot) = 0u;                              /* AFF9-FB */
        *v_xlo(frame, slot) = 0u;                              /* AFFE */
        *v_yhi(frame, slot) = 0x03u;                           /* B001-03 */
        *v_ylo(frame, slot) = 0x33u;                           /* B006-08 */
        frame->obj_dead_0120[slot]++;                          /* B00B inc link→1 */
    }
    frame->obj_size_04f0[slot]--;                              /* B014 dec state */
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B017 jsr EEBA */
}

/* ── L96CF ($96CF, bank 0E) single counting pass, shared budget ─────────────
 * Mirrors l96cf_count_active but exposes the running $01 budget (*remaining) so
 * the two chained JSRs at LB121/LB126 share one decrementing count.  Returns
 * the ROM carry: true (SEC) once the budget is spent or the scan walks to the
 * bottom slot, false (CLC) otherwise. -------------------------------------- */
static bool l96cf_scan(const MM2FrameState *frame, uint8_t type,
                       uint8_t *remaining)
{
    uint8_t y = 15u, found_y;
    while (mm2_find_active_secondary_lf014(frame, type, y, &found_y)) {
        if (--(*remaining) == 0u) { return true; }   /* 96D8-DA DEC $01/BEQ */
        if (found_y == 1u)        { return true; }    /* DEY→0, BNE not taken */
        if (found_y == 0u)        { return false; }   /* DEY→$FF → next LF014 CLC */
        y = (uint8_t)(found_y - 1u);                  /* DEY; BNE $96D3 */
    }
    return false;                                     /* 96E1 CLC */
}

/* LB11D-2B: cap the $47 Mole drill emitter — spawn only while the combined live
 * count of $48 + $49 drills stays below 6 (ROM loads $01=6 once and chains two
 * JSR $96CF calls that share it; only the second call's carry is tested). */
static bool mm2_mole_drill_count_lt6(const MM2FrameState *frame)
{
    uint8_t remaining = 6u;                           /* LDA #$06 / STA $01 */
    (void)l96cf_scan(frame, 0x48u, &remaining);       /* B121-23 (carry ignored) */
    return !l96cf_scan(frame, 0x49u, &remaining);     /* B126-2B: !BCS → allowed */
}

/* Mole drill ($47) fanout tables ($B178/$B17E/$B184, bank 0E),
 * indexed by $01 = (fire counter << 1) + child#.  Each fire emits a $49 then a
 * $48 with a cycling X offset and alternating high/low spawn row. */
static const uint8_t k_b178_drill_type[6] = {
    0x49u, 0x48u, 0x49u, 0x48u, 0x49u, 0x48u
};
static const uint8_t k_b17e_drill_xoff[6] = {
    0x18u, 0x58u, 0x50u, 0x20u, 0x28u, 0x60u
};
static const uint8_t k_b184_drill_yhi[6] = {
    0x10u, 0xD0u, 0x10u, 0xD0u, 0x10u, 0xD0u
};

/* ── LB0FA ($B0FA, bank 0E) — type $47 Mole drill emitter ──────────────
 * Secondary-dispatched.  Dormant until L95B5 finds an active $47 with a live
 * hitbox (then RTS); otherwise it locks onto the player's X column and, every
 * $3E frames, fires a pair of vertical drills ($49 rising + $48 falling)
 * capped at 6 live drills.  The fire counter cycles 0→1→2→0 to walk the spawn
 * offset.  Secondary field map: $0460/$0440,x → obj_2_x_hi_0470/x_page_0450;
 * $04E0,x → obj_size_04f0; $0600/$0620,x → shared velocity bytes as counters.
 * The bare $0460/$0440 reads (no ,x) are player slot 0. ---------------------*/
static bool mm2_stage_obj_l47_lb0fa(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    /* B0FA-06: stay dormant until an active $47 with a live hitbox exists.
     * L95B5 sets $0620=1 on miss (arming this emitter permanently).  Secondary:
     * $0620,x arm latch → obj_hitbox_x_ref_0630 (also what L95B5's v_xlo writes);
     * $0600,x base counter → obj_hitbox_mask_0610. */
    if (frame->obj_hitbox_x_ref_0630[slot] == 0u) {           /* B0FA-FD */
        if (l95b5_find_active_with_hitbox(frame, slot, 0x47u)) { /* B0FF-04 */
            return false;                                      /* B106 rts */
        }
    }

    /* B107-12: track the player's X column. */
    frame->obj_2_x_hi_0470[slot]   = frame->obj_x_hi_0460[0];   /* B107-0C */
    frame->obj_2_x_page_0450[slot] = frame->obj_x_page_0440[0]; /* B10D-12 */

    if (frame->obj_size_04f0[slot] == 0u) {                    /* B113-16 */
        frame->obj_size_04f0[slot] = 0x3Eu;                    /* B118-1A reload */
        if (!mm2_mole_drill_count_lt6(frame)) {                /* B11D-2B bcs */
            goto tail;
        }
        {
            uint8_t base = (uint8_t)(frame->obj_hitbox_mask_0610[slot] << 1u); /* B12D-32 */
            uint8_t n;
            for (n = 0u; n < 2u; ++n) {                        /* $02 = 2 iters */
                uint8_t idx   = (uint8_t)(base + n);           /* $01 */
                uint8_t child = mm2_spawn_obj_lf159(frame, nmi,
                                    k_b178_drill_type[idx], cbs); /* B137-3C */
                uint16_t s;
                if (child == 0xFFu) { goto tail; }             /* B13F bcs */
                s = (uint16_t)frame->obj_2_x_hi_0470[child]
                    + k_b17e_drill_xoff[idx];                  /* B143-4A */
                frame->obj_2_x_hi_0470[child]   = (uint8_t)s;  /* B14A */
                frame->obj_2_x_page_0450[child] = (uint8_t)
                    (frame->obj_2_x_page_0450[child]
                     + (uint8_t)(s >> 8u));                    /* B14D-54 */
                frame->obj_2_y_hi_04b0[child] = k_b184_drill_yhi[idx]; /* B155-5A */
            }
            frame->obj_hitbox_mask_0610[slot]++;               /* B163 inc */
            if (frame->obj_hitbox_mask_0610[slot] == 0x03u) {  /* B166-6B */
                frame->obj_hitbox_mask_0610[slot] = 0u;        /* B16D-71 */
            }
        }
    }

tail:
    frame->obj_size_04f0[slot]--;                              /* B172-74 */
    return false;                                              /* B177 rts */
}

/* Mole drill ($48/$49) vertical-velocity table ($B203, bank 0E):
 * per-drill {phase1_lo, phase2_lo, phase1_hi, phase2_hi} interleaved, indexed by
 * the drill's y-index ($01 = 0 for $48 falling column, 4 for $49 rising). */
static const uint8_t k_b203_drill_vy[8] = {
    0x41u, 0xE5u, 0x00u, 0x00u,  0xBFu, 0x1Bu, 0xFFu, 0xFFu
};

/* ── LB1A1 ($B1A1, bank 0E) — type $48/$49 Mole drill shared body ────
 * Secondary-dispatched.  Probes the tile at (self X, target_y) for a wall.
 *   link 0: while clear, seed the phase-1 vertical velocity, advance link, and
 *           set a $4B-frame phase timer.
 *   link>0: when the phase timer expires, swap to the phase-2 velocity; a wall
 *           hit ($00 != 0) forces the phase-1 velocity (bounce).
 * Runs the LEEBA null stepper.  $0110,x → obj_dead_0120 (pool-B link, per the
 * proven LE55A mapping); $04E0,x → obj_size_04f0; $04A0/$0460/$0440,x →
 * obj_2_y_hi_04b0/x_hi_0470/x_page_0450; $0640/$0660,x → physical Y velocity
 * (obj_hitbox_x_cmp_0650/obj_hitbox_y_cmp_0670, read by LEEBA). */
static bool mm2_mole_drill_body_lb1a1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, uint8_t y_idx, uint8_t target_y,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t z00;

    z00 = mm2_wall_collision_lcbc3(frame,
              frame->obj_2_x_hi_0470[slot], frame->obj_2_x_page_0450[slot],
              target_y, 0u, frame->collision_bank_16k);        /* B1A1-B4 */

    if (frame->obj_dead_0120[slot] == 0u) {                    /* B1B6-B9 link */
        if (z00 == 0u) {                                       /* B1BB-BD */
            frame->obj_hitbox_y_cmp_0670[slot] = k_b203_drill_vy[y_idx];       /* B1BF-C6 */
            frame->obj_hitbox_x_cmp_0650[slot] = k_b203_drill_vy[y_idx + 2u];  /* B1C7-CC */
            frame->obj_dead_0120[slot]++;                      /* B1CD inc link */
            frame->obj_size_04f0[slot] = 0x4Bu;                /* B1D0-D4 */
        }
    } else {                                                   /* B1D7 link>0 */
        if (frame->obj_size_04f0[slot] == 0u ||                /* B1D9-DC */
            --frame->obj_size_04f0[slot] == 0u) {              /* B1DE-E1 */
            frame->obj_hitbox_y_cmp_0670[slot] = k_b203_drill_vy[y_idx + 1u];  /* B1E3-E8 */
            frame->obj_hitbox_x_cmp_0650[slot] = k_b203_drill_vy[y_idx + 3u];  /* B1E9-EE */
        }
        if (z00 != 0u) {                                       /* B1EF-F1 */
            frame->obj_hitbox_y_cmp_0670[slot] = k_b203_drill_vy[y_idx];       /* B1F3-F8 */
            frame->obj_hitbox_x_cmp_0650[slot] = k_b203_drill_vy[y_idx + 2u];  /* B1F9-FE */
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B1FF-202 */
}

/* LB18A ($B18A) — $48 falling drill: probe the ceiling at Y-$0C (y-index 0). */
static bool mm2_stage_obj_l48_lb18a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }
    return mm2_mole_drill_body_lb1a1(frame, nmi, slot, 0u,
               (uint8_t)(frame->obj_2_y_hi_04b0[slot] - 0x0Cu), cbs); /* B18A-96 */
}

/* LB197 ($B197) — $49 rising drill: probe the floor at Y+$0C (y-index 4). */
static bool mm2_stage_obj_l49_lb197(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }
    return mm2_mole_drill_body_lb1a1(frame, nmi, slot, 4u,
               (uint8_t)(frame->obj_2_y_hi_04b0[slot] + 0x0Cu), cbs); /* B197-A0 */
}

/* Crash Man gun fire-parameter pool ($B2DC, bank 0E), indexed by fire mode
 * (0 or $0A) plus per-field offset; the last two X-offset lookups add 2 more
 * when the child faces left. */
/* 20 B, from the player's assets (MM2_ETBL_B2DC_CRASHFIRE); bound in fl_bind_tables. */
static const uint8_t *k_b2dc_crashfire;

/* ── LB272 ($B272, bank 0E) — Crash Man gun single-shot fire helper ─────────
 * Computes a spread offset from the $4A counter (masked/added per fire mode),
 * divides it by a per-mode divisor (LC874) to derive the shot's aim bytes,
 * queues the fire SFX (track $25), spawns a type-$4D bomb (LF159) and seeds its
 * hitbox/aim fields and muzzle position (offset by facing).  Same secondary
 * child field-map as LB2F0's $35 spawn. --------------------------------------*/
static void mm2_crash_fire_lb272(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 uint8_t slot, uint8_t fire_idx,
                                 const MM2GameFrameCallbacks *cbs)
{
    uint8_t z0b, z0d, qlo, qhi, child, xi;

    z0b = (uint8_t)((frame->z4a_weapon_sub & k_b2dc_crashfire[fire_idx])
                    + k_b2dc_crashfire[fire_idx + 1u]);        /* B274-7D $0B */
    z0d = k_b2dc_crashfire[fire_idx + 2u];                     /* B27F-82 $0D */
    /* Byte-faithful LC874 (ROM $09 remainder quirk).  The clean
     * mm2_div16_lc874 collapses this to a near-zero integer quotient, so the
     * bomb got almost no X velocity and just fell straight down; lc874_rom
     * yields the real 8.8 fixed-point speed ($0E:$0F) so the shot arcs out. */
    lc874_rom(0u, z0b, 0u, z0d, &qlo, &qhi);                   /* B284-8A → $0E/$0F */

    mm2_track_queue_push_lc051(frame, 0x25u);                  /* B28F-91 */
    (void)slot;
    child = mm2_spawn_obj_lf159(frame, nmi, 0x4Du, cbs);       /* B294-96 */
    if (child == 0xFFu) { return; }                            /* B299 bcs */

    frame->obj_hitbox_y_cmp_0670[child] = k_b2dc_crashfire[fire_idx + 3u]; /* B29D-A0 */
    frame->obj_hitbox_x_cmp_0650[child] = k_b2dc_crashfire[fire_idx + 4u]; /* B2A3-A6 */
    frame->obj_hitbox_x_ref_0630[child] = qlo;                 /* B2A9-AB $0E Xvel-lo */
    frame->obj_hitbox_mask_0610[child]  = qhi;                 /* B2AE-B0 $0F Xvel-hi */
    frame->obj_2_y_hi_04b0[child] = (uint8_t)
        (frame->obj_2_y_hi_04b0[child] - k_b2dc_crashfire[fire_idx + 5u]); /* B2B3-BA */

    xi = fire_idx;                                             /* B29B/B2BD ldx $01 */
    if ((frame->obj_hp_0430[child] & 0x40u) == 0u) {          /* B2BD-C2 facing */
        xi = (uint8_t)(xi + 2u);                               /* B2C4 inx inx */
    }
    {
        uint16_t s = (uint16_t)frame->obj_2_x_hi_0470[child]
                     + k_b2dc_crashfire[xi + 6u];              /* B2C6-CA */
        frame->obj_2_x_hi_0470[child] = (uint8_t)s;            /* B2CD */
        frame->obj_2_x_page_0450[child] = (uint8_t)
            (frame->obj_2_x_page_0450[child] + k_b2dc_crashfire[xi + 7u]
             + (uint8_t)(s >> 8u));                            /* B2D0-D6 */
    }
}

/* ── LB212 ($B212, bank 0E) — type $4B/$4C Crash Man sweeping gun ───────────
 * Secondary-dispatched.  Two firing phases keyed by link:
 *   link 0 (opening): once the base pose (anim 0) is up, every $1F ticks fire a
 *     mode-$0A shot (LB272) and count up; at 6 shots advance to link 1.
 *   link 1 (closing): once the recoil pose (anim 5) is up, every $1F ticks fire
 *     a mode-0 shot and count back down; at 0 return to link 0.
 * Ends by running the moving stepper LEFB3.  Same secondary field map as
 * LB2F0; $0620 is the shot counter, $04E0 the inter-shot timer. --------------*/
static bool mm2_stage_obj_l4b_lb212(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    /* Secondary dispatch (X=16+slot): the phase link ROM `$0110,x` aliases
     * obj_dead_0120[slot], NOT obj_link_0110 (which at X=16+slot is $0100,x =
     * the strike latch LE5EC clears every frame).  Storing the link in
     * obj_link_0110 meant it was wiped before the next tick, so the counter ran
     * past 6 without ever latching link=1 → the cannon never entered the
     * closing (mode-0 arched) phase and only ever fired mode-$0A wide shots.
     * The shot counter stays in the shared obj_xvel_lo_0620 (= the byte LEFB3
     * reads as this type's X velocity, matching ROM `$0620,x`). */
    if (frame->obj_dead_0120[slot] != 0u) {                    /* B212-15 lda $0110,x */
        if (frame->obj_anim_06a0[16 + slot] != 0x05u) {        /* B217-1C */
            goto tail_nodec;                                   /* B23E jmp B26E */
        }
        frame->obj_draw_0680[16 + slot] = 0u;                  /* B21E-20 */
        if (frame->obj_size_04f0[slot] != 0u) { goto dec_timer; } /* B223-26 */
        mm2_crash_fire_lb272(frame, nmi, slot, 0x00u, cbs);    /* B228-2C */
        (*v_xlo(frame, slot))--;                               /* B22F dec counter ($0620,x) */
        if (*v_xlo(frame, slot) == 0u) {                       /* B232 beq */
            frame->obj_dead_0120[slot]--;                      /* B23B dec $0110,x */
            goto tail_nodec;                                   /* B23E */
        }
        frame->obj_size_04f0[slot] = 0x1Fu;                    /* B234-36 */
        goto dec_timer;                                        /* B239 */
    }

    if (frame->obj_anim_06a0[16 + slot] != 0u) {               /* B241-44 */
        goto tail_nodec;                                       /* B26E */
    }
    frame->obj_draw_0680[16 + slot] = 0u;                      /* B246-48 */
    if (frame->obj_size_04f0[slot] != 0u) { goto dec_timer; }  /* B24B-4E */
    mm2_crash_fire_lb272(frame, nmi, slot, 0x0Au, cbs);        /* B250-54 */
    (*v_xlo(frame, slot))++;                                   /* B257 inc counter ($0620,x) */
    if (*v_xlo(frame, slot) == 0x06u) {                        /* B25A-5F */
        frame->obj_dead_0120[slot]++;                          /* B261 inc $0110,x */
        goto tail_nodec;                                       /* B264 */
    }
    frame->obj_size_04f0[slot] = 0x1Fu;                        /* B266-68 */

dec_timer:
    frame->obj_size_04f0[slot]--;                              /* B26B dec timer */
tail_nodec:
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);       /* B26E */
}

/* ── LB5E5 ($B5E5, bank 0E) — type $56 Crash/Wood BG-palette trigger ────────
 * Secondary-dispatched, invisible.  On the normal (non-Wily) path it halves its
 * flags, marks itself disabled ($00F0→$FF), and — outside zone $0A — copies an
 * 8-byte background palette selected by its X-page ($0A base) from the $B629
 * table into the palette-fanout buffer ($035E-$0365).  Zone $0A instead forces
 * $0363-$0365 to $0F.  Zone $0C is a Wily variant that steps while $AA is set
 * and otherwise tracks the boss via the $65 segment-sync ($B97A). --------*/
static bool mm2_segment_sync_lb97a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, bool copy_yvel,
                                   const MM2GameFrameCallbacks *cbs);
static bool mm2_stage_obj_l56_lb5e5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* 24 B, from the player's assets. */
    const uint8_t *k_b629_pal = fl_table(MM2_ETBL_B629_PAL);
    uint8_t xpage, i, y;

    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->z2a_zone == 0x0Cu) {                            /* B5E5-E9 */
        if (nmi->zaa != 0u) {                                  /* B61E-20 $AA (defeat flag) */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs); /* B622 */
        }
        return mm2_segment_sync_lb97a(frame, nmi, slot, true, cbs); /* B626 jmp B97A */
    }

    MM2_OFLAGS(frame, slot) >>= 1u;                            /* B5EB lsr $0420 */
    frame->obj_00f0[slot] = 0xFFu;                             /* B5EE-F0 */

    /* $035E-$0365 is the LIVE palette (BG palettes 2 and 3), uploaded from
     * nmi->pal_out_0356 / nmi_palette_stream.  frame->obj_pattern_0356 is a
     * shadow copy that is never uploaded, so write both. */
    if (frame->z2a_zone == 0x0Au) {                            /* B5F3-F7 */
        for (i = 13u; i <= 15u; ++i) {                         /* B612-14 $0363-$0365 */
            frame->obj_pattern_0356[i]   = 0x0Fu;
            nmi->pal_out_0356[i]         = 0x0Fu;
            nmi->nmi_palette_stream[i]   = 0x0Fu;
        }
        return false;                                          /* B61D */
    }

    xpage = frame->obj_2_x_page_0450[slot];                    /* B5FA $0440,x */
    y = (uint8_t)((uint8_t)(xpage - 0x0Au) << 3u);             /* B5FD-01 (xpage-$0A)*8 */
    for (i = 0u; i < 8u; ++i) {                                /* B603-0F */
        uint8_t idx = (uint8_t)(y + i);
        if (idx < (uint8_t)MM2_ETBL_LEN_B629_PAL) {               /* guard ROM OOB read */
            uint8_t v = k_b629_pal[idx];
            frame->obj_pattern_0356[8 + i] = v;                /* $035E,x */
            nmi->pal_out_0356[8 + i]       = v;
            nmi->nmi_palette_stream[8 + i] = v;
        }
    }
    return false;                                              /* B611 */
}

/* ── LB4D0 ($B4D0, bank 0E) — type $51 Quick Man aimed beam (from $50) ───────
 * Secondary-dispatched 3-phase state machine (keyed by link):
 *   link 0 (charge): count the arming timer down; on expiry set flags $87, face
 *     the player (LEFEE → dist in $00), subtract a random 0-31 jitter from the
 *     distance, convert (dist<<3) into a 16-bit horizontal launch velocity, set
 *     a downward Y velocity ($0640=$04) and advance to link 1.
 *   link 1 (in-flight): run X/Y tile collision (LF0CF, half-extents 5x8); once
 *     the beam is moving down ($0640 bit7) and lands ($00!=0) it parks for $5D
 *     ticks (link 2).  Otherwise keep moving via LEEBA.
 *   link 2 (parked): tick the dwell timer down, then step via LEFB3.
 * Both tails clamp a finished animation ($06A0==$0A → $06).
 *
 * Pool-B field note: this enemy is dispatched at ROM X=16+slot, so its state
 * link `$0110,X` aliases $0120,s = obj_dead_0120[slot] (NOT obj_link_0110,
 * which at X=16+slot is $0110,s — the pool-B strike latch that LE5EC clears
 * every frame with no weapon overlap; see mm2_wall_check_le5ec).  Because this
 * object sets flags bit1 ($87), LE5EC runs each frame, so the link MUST live in
 * obj_dead_0120 to survive.  Same aliasing is documented in LE55A ($0110,x →
 * $0120,s). ------------------------------------------------------------------*/
static bool mm2_stage_obj_l51_lb4d0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_dead_0120[slot] == 0u) {                    /* B4D0-D3 link==0 */
        frame->obj_size_04f0[slot]--;                          /* B4D5 dec timer */
        if (frame->obj_size_04f0[slot] != 0u) {                /* B4D8 */
            goto tail_leeba;                                   /* B534 */
        }
        MM2_OFLAGS(frame, slot) = 0x87u;                       /* B4DA-DE flags=$87 */
        {
            uint8_t d   = mm2_facing_dist_lefee(frame, slot);  /* B4DF $00=dist, sets facing */
            uint8_t sub = frame->z4a_weapon_sub & 0x1Fu;       /* B4E2-E6 $01 */
            uint16_t v;
            d = (d >= sub) ? (uint8_t)(d - sub) : 0u;          /* B4E8-F1 */
            v = (uint16_t)((uint16_t)d << 3u);                 /* B4F3-FD dist<<3 */
            *v_xhi(frame, slot) = (uint8_t)(v >> 8u);   /* B4FE sta $0600,x (physical @ X=16+slot) */
            *v_xlo(frame, slot) = (uint8_t)(v & 0xFFu); /* B503 sta $0620,x */
        }
        *v_yhi(frame, slot) = 0x04u;                    /* B508 sta $0640,x */
        frame->obj_dead_0120[slot]++;                          /* B50B link→1 */
        goto tail_leeba;                                       /* B50E */
    }

    if (frame->obj_dead_0120[slot] < 0x02u) {                  /* B510-12 link==1 */
        uint8_t yvel_hi = *v_yhi(frame, slot);                 /* B514 lda $0640,x */
        mm2_xy_collision_lf0cf(frame, slot, 0x05u, 0x08u,      /* B518-20 */
                               frame->collision_bank_16k);
        if ((yvel_hi & 0x80u) != 0u &&                         /* B523-24 N set (moving down) */
            frame->z00_col_result != 0u) {                     /* B526-28 landed */
            frame->obj_size_04f0[slot] = 0x5Du;                /* B52A-2C dwell */
            frame->obj_dead_0120[slot]++;                      /* B52F link→2 */
            goto b544;                                         /* B532 */
        }
        goto tail_leeba;                                       /* B534 */
    }

b544:                                                          /* link >= 2 */
    if (frame->obj_size_04f0[slot] != 0u) {                    /* B544-47 dwell!=0 */
        frame->obj_size_04f0[slot]--;                          /* B549 */
        /* B54C-55: the anim clamp lives INSIDE the dwell!=0 branch — ROM
         * `beq LB558` (dwell==0) skips both the dec AND the clamp, letting the
         * anim counter advance to its terminal frame so LCEF9 despawns the
         * projectile.  Clamping unconditionally pinned anim at $06 forever, so
         * the object never despawned. */
        if (frame->obj_anim_06a0[16 + slot] == 0x0Au) {        /* B54C-51 */
            frame->obj_anim_06a0[16 + slot] = 0x06u;           /* B553-55 */
        }
    }
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);       /* B558 */

tail_leeba:
    if (frame->obj_anim_06a0[16 + slot] == 0x0Au) {            /* B534-39 */
        frame->obj_anim_06a0[16 + slot] = 0x06u;               /* B53B-3D */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B540 */
}

/* ── LB55C ($B55C, bank 0E): type-$52 timed despawn stepper ─────────────────
 * ROM:  DEC $04E0,X; BEQ +; JSR EFB3; RTS   / +: LSR $0420,X; RTS
 * Secondary-dispatched (X = 16 + slot): decrement obj_size_04f0 dwell timer;
 * while non-zero run the normal object step (LEFB3); on reaching zero shift
 * the active-flag byte (MM2_OFLAGS) right to deactivate the object.
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l52_lb55c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }
    frame->obj_size_04f0[slot]--;                              /* B55C */
    if (frame->obj_size_04f0[slot] == 0u) {                    /* B55F */
        MM2_OFLAGS(frame, slot) >>= 1;                         /* B565 deactivate */
        return false;
    }
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);       /* B561 */
}

/* ── LB569 ($B569, bank 0E): type-$53/$54/$55 APPEARING BLOCK ────────────────
 * (objects_appearing_block_1/2/3 per third_party/mm2_lsmmega/constants —
 * Heat Man's disappearing-block bridge; NOT a generic "oscillating" object.)
 * ROM entry points seed a per-type period into $00:
 *   $53 ($B569) = $7D   $54 ($B56D) = $BB   $55 ($B571) = $FA
 * then share the body at $B573.  Secondary-dispatched (X = 16 + slot), so
 * $0110,X→obj_dead_0120 (link/phase), $0160,X→obj_0170 (phase timer),
 * $0420,X→MM2_OFLAGS, $0460/$04A0,X→obj_2_x_hi_0470/obj_2_y_hi_04b0,
 * $0600/$0620/$0640/$0660,X→SECONDARY $0610/$0630/$0650/$0670 = the LCBA2
 * collision-box arrays obj_hitbox_mask_0610/x_ref_0630/x_cmp_0650/y_cmp_0670
 * (NOT the split-out velocity model — a stationary solid block repurposes the
 * secondary velocity bytes as its collision box),
 * $0680/$06A0,X→obj_draw_0680/obj_anim_06a0[16+slot].
 * Phase machine:
 *   link==0  : latch phase timer = seed, advance link.                B57A-82
 *   link==1  : when timer hits 0, arm flags=$90 (visible + bit4 SOLID),
 *              push track $3C, reset timer=$7D, advance link, clear
 *              draw/anim.                                             B588-A7
 *   link>=2  : reset draw when anim==5, mark size=1, POSITION the solid
 *              collision box (X-cmp = blockX & Xmask, Y-cmp = blockY & Ymask)
 *              so LCB8C/LCBA2 make the block solid at its cell; when timer
 *              hits 0 arm flags=$A0 (invisible, bit4 clear), reset timer=$7D,
 *              retreat link.                                          B5A9-DB
 * All paths fall through the common tail (B5DE): decrement phase timer and
 * run the normal object step (LEFB3).
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l53_lb569(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, uint8_t seed,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t link;
    if (frame == NULL || nmi == NULL) { return false; }

    link = frame->obj_dead_0120[slot];                         /* B575 */
    if (link == 0u) {                                          /* B578 */
        frame->obj_0170[slot] = seed;                          /* B57A-7C */
        frame->obj_dead_0120[slot]++;                          /* B57F link→1 */
    } else if (link == 0x01u) {                                /* B584-86 */
        if (frame->obj_0170[slot] == 0u) {                     /* B588-8B */
            MM2_OFLAGS(frame, slot) = 0x90u;                   /* B58D-91 */
            mm2_track_queue_push_lc051(frame, 0x3Cu);          /* B592-94 */
            frame->obj_0170[slot] = 0x7Du;                     /* B597-99 */
            frame->obj_dead_0120[slot]++;                      /* B59C link→2 */
            frame->obj_draw_0680[16 + slot] = 0u;              /* B59F-A1 */
            frame->obj_anim_06a0[16 + slot] = 0u;              /* B5A4 */
        }
    } else {                                                   /* link >= 2 (B5A9) */
        if (frame->obj_anim_06a0[16 + slot] == 0x05u) {        /* B5A9-AE */
            frame->obj_draw_0680[16 + slot] = 0u;              /* B5B0-B2 */
        }
        frame->obj_size_04f0[slot] = 0x01u;                    /* B5B5-B7 */
        /* B5BA-C9: ROM `lda $0460,x; and $0600,x; sta $0640,x` and
         * `lda $04A0,x; and $0620,x; sta $0660,x` with X = 16+slot (secondary
         * dispatch).  For X>=16 those addresses resolve to the SECONDARY
         * region: $0460,X->$0470 (obj_2_x_hi), $0600,X->$0610, $0640,X->$0650,
         * $04A0,X->$04B0 (obj_2_y_hi), $0620,X->$0630, $0660,X->$0670.  In this
         * port ROM $0610/$0630/$0650/$0670 are the obj_hitbox_* arrays (the
         * LCBA2 collision box), NOT the split-out obj_xvel/yvel velocity model.
         * So this positions the appearing block's SOLID collision box each
         * frame: X-cmp = (blockX & Xmask), Y-cmp = (blockY & Ymask).  LCB8C then
         * lists the block (flags $90 -> bit7+bit4) and LCBA2 makes it solid at
         * its actual cell.  (Batch A originally wrote obj_yvel_* here, which
         * left the box at its LD77C spawn default -> LCBA2 never matched -> the
         * blocks rendered but had no collision.) */
        frame->obj_hitbox_x_cmp_0650[slot] =                   /* B5BA-C0 */
            (uint8_t)(frame->obj_2_x_hi_0470[slot] & frame->obj_hitbox_mask_0610[slot]);
        frame->obj_hitbox_y_cmp_0670[slot] =                   /* B5C3-C9 */
            (uint8_t)(frame->obj_2_y_hi_04b0[slot] & frame->obj_hitbox_x_ref_0630[slot]);
        if (frame->obj_0170[slot] == 0u) {                     /* B5CC-CF */
            MM2_OFLAGS(frame, slot) = 0xA0u;                   /* B5D1-D3 */
            frame->obj_0170[slot] = 0x7Du;                     /* B5D6-D8 */
            frame->obj_dead_0120[slot]--;                      /* B5DB link→1 */
        }
    }
    frame->obj_0170[slot]--;                                   /* B5DE tail */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);       /* B5E1 */
}

/* ── LB641 ($B641, bank 0E): type-$58 bursting-orb stage object ─────────────
 * Secondary-dispatched (X = 16 + slot), so ROM `$04E0,X` resolves to
 * obj_size_04f0[slot], `$0110,X`→obj_dead_0120[slot] (phase/link),
 * `$0420,X`→MM2_OFLAGS, `$0600/$0620/$0640/$0660,X`→shared obj_*vel arrays.
 * Child spawns (Y = child secondary slot 0-15) write the physical bytes that
 * the child reads back as velocity: `$0670,Y`→obj_yvel_lo_0660[child],
 * `$0650,Y`→obj_yvel_hi_0640[child], `$0120,Y`→obj_dead_0120[child],
 * `$04F0,Y`→obj_size_04f0[child].
 * Phase machine (link = obj_dead_0120):
 *   link==0 : run X/Y collision (LF0CF, z01=3,z02=4).  X-wall ($03!=0) →
 *             deactivate.  No floor ($00==0) → LEEBA tail.  Floor hit →
 *             spawn up to four $58 fragments with the burst-velocity table,
 *             then convert self into settling debris (flags=$81, zero vel,
 *             size=$1F) and advance link.                          B641-B69E
 *   link==1 : count size down; at 0, negate the 16-bit Y-velocity (bounce),
 *             advance link, reload size=$1F.  LEEBA tail.          B6A1-B6CA
 *   link>=2 : count size down; at 0 deactivate, else LEEBA tail.  B6CC-B6D8
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l58_lb641(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* $B6D9 / $B6DE burst-velocity fragment tables (indices 1..4 used). */
    static const uint8_t k_b6d9[5] = { 0x00u, 0x41u, 0x82u, 0xC4u, 0x06u };
    static const uint8_t k_b6de[5] = { 0x00u, 0x00u, 0x00u, 0x00u, 0x01u };

    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_dead_0120[slot] == 0u) {                    /* B641 link==0 */
        mm2_xy_collision_lf0cf(frame, slot, 0x03u, 0x04u,      /* B646-4E */
                               frame->collision_bank_16k);
        if (frame->z03_xcol_result != 0u) {                    /* B651 X-wall hit */
            MM2_OFLAGS(frame, slot) >>= 1;                     /* B655 deactivate */
            return false;                                      /* B658 */
        }
        if (frame->z00_col_result == 0u) {                     /* B659 no floor */
            return mm2_object_step_leeba(frame, nmi, slot, cbs); /* B65B→B6D5 */
        }
        {                                                      /* B65D floor → burst */
            uint8_t i;
            for (i = 4u; i != 0u; i--) {                       /* B65F-84 */
                uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x58u, cbs); /* B661 */
                if (child == 0xFFu) { break; }                 /* B666 spawn fail */
                frame->obj_hitbox_y_cmp_0670[child] = k_b6d9[i]; /* B66A $0670,Y Yvel-lo */
                frame->obj_hitbox_x_cmp_0650[child] = k_b6de[i]; /* B670 $0650,Y Yvel-hi */
                frame->obj_dead_0120[child] = 0x01u;           /* B678 $0120,Y */
                frame->obj_size_04f0[child] = 0x1Fu;           /* B67D $04F0,Y */
            }
            MM2_OFLAGS(frame, slot) = 0x81u;                   /* B686 */
            frame->obj_hitbox_y_cmp_0670[slot] = 0u;           /* B68D $0660,X Yvel-lo */
            frame->obj_hitbox_x_cmp_0650[slot] = 0u;           /* B690 $0640,X Yvel-hi */
            frame->obj_hitbox_x_ref_0630[slot] = 0u;           /* B693 $0620,X Xvel-lo */
            frame->obj_hitbox_mask_0610[slot]  = 0u;           /* B696 $0600,X Xvel-hi */
            frame->obj_size_04f0[slot] = 0x1Fu;                /* B699 $04E0,X */
            frame->obj_dead_0120[slot]++;                      /* B69E link→1 (fall through) */
        }
    }

    if (frame->obj_dead_0120[slot] == 0x01u) {                 /* B6A1 link==1 */
        frame->obj_size_04f0[slot]--;                          /* B6A8 $04E0,X */
        if (frame->obj_size_04f0[slot] == 0u) {                /* B6AB */
            uint16_t neg = (uint16_t)((uint16_t)(uint8_t)~frame->obj_hitbox_y_cmp_0670[slot] + 1u); /* B6AD-B5 */
            frame->obj_hitbox_y_cmp_0670[slot] = (uint8_t)neg;
            frame->obj_hitbox_x_cmp_0650[slot] =               /* B6B8-BF */
                (uint8_t)((uint8_t)~frame->obj_hitbox_x_cmp_0650[slot] + (uint8_t)(neg >> 8u));
            frame->obj_dead_0120[slot]++;                      /* B6C2 link→2 */
            frame->obj_size_04f0[slot] = 0x1Fu;                /* B6C5 $04E0,X */
        }
        return mm2_object_step_leeba(frame, nmi, slot, cbs);   /* B6CA→B6D5 */
    }

    frame->obj_size_04f0[slot]--;                              /* B6CC $04E0,X (link>=2) */
    if (frame->obj_size_04f0[slot] == 0u) {                    /* B6CF */
        MM2_OFLAGS(frame, slot) >>= 1;                         /* B6D1 deactivate */
        return false;                                          /* B6D4 */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B6D5 */
}

/* ── LB6E3 ($B6E3, bank 0E): type-$59 two-stage launched stage object ───────
 * Secondary-dispatched (X = 16 + slot): `$04E0,X`→obj_size_04f0[slot] dwell
 * timer, `$0110,X`→obj_dead_0120[slot] phase.  Phase machine:
 *   link==0 : hold; when timer hits 0, advance link, reload timer=$1F and
 *             zero all four velocity bytes (freeze in place).       B6E8-B703
 *   link==1 : hold; when timer hits 0, advance link and aim a speed-$0400
 *             velocity at the player (LF197, speed_lo=0, speed_hi=4). B709-B719
 *   link>=2 : no phase work.
 * All paths run the LEEBA null stepper tail.                          B71C
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l59_lb6e3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t link;
    if (frame == NULL || nmi == NULL) { return false; }

    link = frame->obj_dead_0120[slot];                         /* B6E3 */
    if (link == 0u) {                                          /* B6E6 */
        frame->obj_size_04f0[slot]--;                          /* B6E8 $04E0,X */
        if (frame->obj_size_04f0[slot] == 0u) {                /* B6EB */
            frame->obj_dead_0120[slot]++;                      /* B6ED link→1 */
            frame->obj_size_04f0[slot] = 0x1Fu;                /* B6F2 $04E0,X */
            *v_xhi(frame, slot) = 0u;                          /* B6F7 */
            *v_xlo(frame, slot) = 0u;                          /* B6FA */
            *v_yhi(frame, slot) = 0u;                          /* B6FD */
            *v_ylo(frame, slot) = 0u;                          /* B700 */
        }
    } else if (link == 0x01u) {                                /* B705-07 */
        frame->obj_size_04f0[slot]--;                          /* B709 $04E0,X */
        if (frame->obj_size_04f0[slot] == 0u) {                /* B70C */
            frame->obj_dead_0120[slot]++;                      /* B70E link→2 */
            mm2_aim_velocity_lf197(frame, slot, 0x00u, 0x04u); /* B711-19 */
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B71C */
}

/* ── LB74B ($B74B, bank 0E): type-$5D one-shot glide-then-stop object ────────
 * Secondary-dispatched (X = 16 + slot): `$04E0,X`→obj_size_04f0[slot] glide
 * timer, velocity `$0600/$0620/$0640/$0660,X`→shared obj_*vel arrays.
 * While the glide timer is non-zero, count it down; the frame it reaches 0 all
 * four velocity bytes are zeroed so the object coasts to a dead stop.  Every
 * frame runs the LEEBA null stepper (velocity integrate + off-screen cull).
 * A timer already at 0 skips straight to the tail.                    B74B-B763
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l5d_lb74b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->obj_size_04f0[slot] != 0u) {                    /* B74B/4E $04E0,X */
        frame->obj_size_04f0[slot]--;                          /* B750 */
        if (frame->obj_size_04f0[slot] == 0u) {                /* B753 */
            *v_xhi(frame, slot) = 0u;                          /* B757 $0600,X */
            *v_xlo(frame, slot) = 0u;                          /* B75A $0620,X */
            *v_ylo(frame, slot) = 0u;                          /* B75D $0660,X */
            *v_yhi(frame, slot) = 0u;                          /* B760 $0640,X */
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B763 */
}

/* ── LB767 ($B767, bank 0E): type-$5E landing ring-burst emitter ────────────
 * Secondary-dispatched (X = 16 + slot).  On floor contact the object freezes,
 * then over its lifetime fires expanding rings of type-$5F children whose
 * per-spoke position offsets come from three overlapping fixed-bank tables
 * ($E11F/$E12F/$E13F = one 56-byte array viewed at +0/+16/+32).
 *
 * State machine (state = obj_size_04f0, link/timer = obj_dead_0120):
 *   state==0 : clear anim/draw; Y-collision probe (LF02C, z01=7,z02=8).  No
 *              floor → LEEBA tail.  Floor hit → zero all velocity, push land
 *              track $2E, arm timer=$1F, advance state, LEEBA tail.  B76C-B7A4
 *   state==1 : count timer down; on 0 advance state and reload timer=$38, then
 *              fall into the emit body.                                B7A6-B7B4
 *   emit (state>=2, or state==1 just transitioned):                    B7B7
 *     Every 8th timer value ((timer&7)==0): push emit track $2B, then spawn a
 *     ring of $5F children.  Ring size and starting table index are both
 *     base=(timer>>1)&$0C (0/4/8/12); each child's pool-B position is nudged by
 *     k_e11f/k_e12f/k_e13f[idx] (Y hi / X hi / X page with 16-bit X carry).
 *     The spawn loop breaks on slot exhaustion (LF159 → 0xFF), which bounds it
 *     even when base==0 (ROM DEC/BNE would otherwise wrap to 256).  After the
 *     ring, count the timer down; when it goes negative (bit7 set), deactivate.
 *   tail (B808): clamp anim 4→2, then LEEBA null stepper.
 * --------------------------------------------------------------------------*/
static bool mm2_stage_obj_l5e_lb767(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* $E11F / $E12F / $E13F fixed-bank spoke-offset tables (indices 0..23 used;
     * $E12F is $E11F+16 and $E13F is $E12F+16 — overlapping views baked in). */
    /* 24 B, from the player's assets. */
    const uint8_t *k_e11f = fl_table(MM2_ETBL_E11F);
    /* 24 B, from the player's assets. */
    const uint8_t *k_e12f = fl_table(MM2_ETBL_E12F);
    /* 24 B, from the player's assets. */
    const uint8_t *k_e13f = fl_table(MM2_ETBL_E13F);
    uint8_t state;

    if (frame == NULL || nmi == NULL) { return false; }

    state = frame->obj_size_04f0[slot];                        /* B767 */
    if (state == 0u) {                                         /* B76A */
        frame->obj_anim_06a0[16u + slot] = 0u;                 /* B76C */
        frame->obj_draw_0680[16u + slot] = 0u;                 /* B771 */
        mm2_y_collision_lf02c(frame, slot, 0x07u, 0x08u,       /* B774-7C */
                              frame->collision_bank_16k);
        if (frame->z00_col_result == 0u) {                     /* B77F no floor */
            goto tail_b808;                                    /* B783 */
        }
        *v_xlo(frame, slot) = 0u;                              /* B786 */
        *v_xhi(frame, slot) = 0u;                              /* B78B */
        *v_ylo(frame, slot) = 0u;                              /* B78E */
        *v_yhi(frame, slot) = 0u;                              /* B791 */
        frame->obj_anim_06a0[16u + slot]++;                    /* B794 */
        mm2_track_queue_push_lc051(frame, 0x2Eu);              /* B797 land track */
        frame->obj_dead_0120[slot] = 0x1Fu;                    /* B79C */
        frame->obj_size_04f0[slot]++;                          /* B7A1 state→1 */
        goto tail_b808;                                        /* B7A4 */
    }

    if (state == 0x01u) {                                      /* B7A6 */
        frame->obj_dead_0120[slot]--;                          /* B7AA */
        if (frame->obj_dead_0120[slot] != 0u) {                /* B7AD */
            goto tail_b808;                                    /* B808 */
        }
        frame->obj_size_04f0[slot]++;                          /* B7AF state→2 */
        frame->obj_dead_0120[slot] = 0x38u;                    /* B7B2 */
        /* fall through into emit body */
    }

    /* B7B7 emit body (state>=2, or state==1 that just transitioned). */
    if ((frame->obj_dead_0120[slot] & 0x07u) == 0u) {          /* B7B7 */
        uint8_t base = (uint8_t)((frame->obj_dead_0120[slot] >> 1) & 0x0Cu); /* B7C3 */
        uint8_t idx  = base;                                   /* B7C9 z02 */
        uint8_t count = base;                                  /* B7CD z01 loop count */
        mm2_track_queue_push_lc051(frame, 0x2Bu);              /* B7BE emit track */
        do {                                                   /* B7CF */
            uint8_t child = mm2_spawn_obj_lf159(frame, nmi, 0x5Fu, cbs); /* B7CF */
            uint16_t xsum;
            if (child == 0xFFu) { break; }                     /* B7D4 slot exhausted */
            frame->obj_2_y_hi_04b0[child] =                    /* B7D8-DF Y hi += */
                (uint8_t)(frame->obj_2_y_hi_04b0[child] + k_e11f[idx]);
            xsum = (uint16_t)((uint16_t)frame->obj_2_x_hi_0470[child]
                              + k_e12f[idx]);                  /* B7E2-E9 X hi += (CLC) */
            frame->obj_2_x_hi_0470[child] = (uint8_t)xsum;
            frame->obj_2_x_page_0450[child] =                  /* B7EC-F2 X page += + carry */
                (uint8_t)(frame->obj_2_x_page_0450[child]
                          + k_e13f[idx] + (uint8_t)(xsum >> 8u));
            idx++;                                             /* B7F7 */
            count--;                                           /* B7F9 */
        } while (count != 0u);                                 /* B7FB (base 0 → wraps, bounded by break) */
    }

    frame->obj_dead_0120[slot]--;                              /* B7FF */
    if ((frame->obj_dead_0120[slot] & 0x80u) != 0u) {          /* B802 BPL → bit7 set = underflow */
        MM2_OFLAGS(frame, slot) >>= 1;                         /* B804 deactivate */
        return false;                                          /* B807 */
    }

tail_b808:
    if (frame->obj_anim_06a0[16u + slot] == 0x04u) {           /* B808 */
        frame->obj_anim_06a0[16u + slot] = 0x02u;              /* B80F */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* B814 */
}

/* ── LB97A (bank 0E): Mecha Dragon segment velocity/flags sync ───────────────
 * Copies boss-body slot-1 velocity into this secondary object (via the physical
 * $0610/$0630/$0650/$0670 velocity aliases), seeds its flags from $05A7, steps
 * LEEBA, then finalises flags per boss phase ($B3) / segment type ($69).
 * copy_yvel=false enters at LB986 (skips the Y-velocity copy — the $69 handler
 * seeds its own Y velocity before jumping here). */
static bool mm2_segment_sync_lb97a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, bool copy_yvel,
                                   const MM2GameFrameCallbacks *cbs)
{
    if (copy_yvel) {
        *v_yhi(frame, slot) = frame->obj_yvel_hi_0640[1];      /* LB97A: lda $0641; sta $0640,x */
        *v_ylo(frame, slot) = frame->obj_yvel_lo_0660[1];      /*        lda $0661; sta $0660,x */
    }
    *v_xhi(frame, slot) = frame->obj_xvel_hi_0600[1];          /* LB986: lda $0601; sta $0600,x */
    *v_xlo(frame, slot) = frame->obj_xvel_lo_0620[1];          /*        lda $0621; sta $0620,x */
    frame->obj_hp_0430[slot] = nmi->z05a7_obj_hi;              /* lda $05A7; sta $0420,x */
    (void)mm2_object_step_leeba(frame, nmi, slot, cbs);        /* jsr LEEBA */
    if (frame->zb3_stage_type == 0x08u ||                      /* lda $B3; cmp #$08; beq LB9B1 */
        frame->obj_2_type_0410[slot] == 0x69u) {               /* lda $0400,x; cmp #$69; beq LB9B1 */
        frame->obj_hp_0430[slot] = 0x8Bu;                      /* LB9B1: lda #$8B; sta $0420,x */
        return false;
    }
    frame->obj_hp_0430[slot] |= 0x23u;                         /* lda $0420,x; ora #$23; sta $0420,x */
    return false;
}

/* ── L66 handler (LB9B7, bank 0E): Mecha Dragon body segment (mid) ───────────
 * Animation gate from $05A7 bit6, then the shared segment sync (LB97A). */
static bool mm2_dragon_seg66_lb9b7(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    frame->obj_anim_06a0[16u + slot] =                         /* lda #$00; sta $06A0,x; ($05A7&$40)?inc */
        (uint8_t)((nmi->z05a7_obj_hi & 0x40u) ? 1u : 0u);
    frame->obj_draw_0680[16u + slot] = 0u;                     /* LB9C6: lda #$00; sta $0680,x */
    return mm2_segment_sync_lb97a(frame, nmi, slot, true, cbs);/* jmp LB97A */
}

/* ── L67 handler (LB9CE, bank 0E): Mecha Dragon head segment ─────────────────
 * In the dragon arena descends via LEEBA until Y reaches $80, then (once its
 * spawn anim has cleared) advances the boss-AI phase ($04E1++) and despawns —
 * the trigger that makes the boss-AI spawn the rest of the body. */
static bool mm2_dragon_seg67_lb9ce(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame->z2a_zone != 0x08u) {                            /* lda $2A; cmp #$08; beq LB9D7 */
        return mm2_segment_sync_lb97a(frame, nmi, slot, true, cbs); /* jmp LB97A */
    }
    (void)mm2_object_step_leeba(frame, nmi, slot, cbs);        /* LB9D7: jsr LEEBA */
    if (frame->obj_2_y_hi_04b0[slot] != 0x80u) {               /* lda $04A0,x; cmp #$80; bne LB9F5 */
        frame->obj_anim_06a0[16u + slot] = 0u;                 /* LB9F5: lda #$00; sta $06A0,x */
        frame->obj_draw_0680[16u + slot] = 0u;                 /*        sta $0680,x */
        return false;
    }
    *v_yhi(frame, slot) = 0u;                                  /* lda #$00; sta $0640,x */
    if ((frame->obj_anim_06a0[16u + slot] |                    /* lda $06A0,x; ora $0680,x; bne LB9F4 */
         frame->obj_draw_0680[16u + slot]) != 0u) {
        return false;
    }
    frame->obj_state_04e0[1]++;                                /* inc $04E1 (boss-AI phase advance) */
    frame->obj_hp_0430[slot] >>= 1u;                           /* lsr $0420,x (despawn) */
    return false;
}

/* ── L69 handler (LB9FE, bank 0E): Mecha Dragon body segment (Y-driven) ──────
 * Chooses a vertical velocity from its state/Y then runs the segment sync at
 * the LB986 entry (X velocity + flags, no Y-velocity copy). */
static bool mm2_dragon_seg69_lb9fe(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t yhi = frame->obj_2_y_hi_04b0[slot];                /* $04A0,x */
    if (frame->obj_size_04f0[slot] == 0u) {                    /* lda $04E0,x; bne LBA16 */
        *v_ylo(frame, slot) = 0x80u;                           /* lda #$80; sta $0660,x */
        *v_yhi(frame, slot) = 0xFFu;                           /* lda #$FF; sta $0640,x */
        if (yhi >= 0x7Fu) {                                    /* cmp #$7F; bcc LBA2F; bcs LBA27 */
            *v_yhi(frame, slot) = 0u;                          /* LBA27: sta $0640,x */
            *v_ylo(frame, slot) = 0u;                          /*        sta $0660,x */
        }
    } else {                                                   /* LBA16 */
        *v_ylo(frame, slot) = 0x80u;                           /* lda #$80; sta $0660,x */
        *v_yhi(frame, slot) = 0u;                              /* lda #$00; sta $0640,x */
        if (yhi < 0x68u) {                                     /* cmp #$68; bcs LBA2F */
            *v_yhi(frame, slot) = 0u;                          /* LBA27: sta $0640,x */
            *v_ylo(frame, slot) = 0u;                          /*        sta $0660,x */
        }
    }
    return mm2_segment_sync_lb97a(frame, nmi, slot, false, cbs); /* jmp LB986 */
}


/* ── L6B handler (LBAEF, bank 0E): Wily Machine gravity-arc shot ─────────────
 * Secondary-dispatched.  While the machine is in a move state ($B1<4) the shot
 * accelerates downward (Y velocity += $0040/frame) and LEEBA integrates it into
 * a falling arc; in the hit state ($B1>=4) it floor-probes (LF02C) and, on a
 * solid hit, latches a fixed downward Y velocity ($0478).  Y velocity lives in
 * the physical $0650/$0670 aliases (obj_hitbox_x_cmp_0650 / y_cmp_0670). */
static void mm2_type6b_shot_lbaef(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }

    if (nmi->zb1_stage < 0x04u) {                        /* $BAEF: lda $B1; cmp #$04; bcs $BB0A */
        /* $BAF5: Y velocity ($0640:$0660 = phys $0650:$0670) += $0040 (gravity). */
        uint16_t yv = (uint16_t)(((uint16_t)frame->obj_hitbox_x_cmp_0650[slot] << 8)
                                 | frame->obj_hitbox_y_cmp_0670[slot]);
        yv = (uint16_t)(yv + 0x0040u);
        frame->obj_hitbox_y_cmp_0670[slot] = (uint8_t)yv;         /* $0660,X lo += $40 */
        frame->obj_hitbox_x_cmp_0650[slot] = (uint8_t)(yv >> 8);  /* $0640,X hi += carry */
    } else {
        /* $BB0A: hit state — floor probe; on solid hit latch Y velocity = $0478. */
        mm2_y_collision_lf02c(frame, slot, 0x07u, 0x08u,
                              frame->collision_bank_16k);         /* $BB12 */
        if (frame->z00_col_result != 0u) {                        /* $BB15: lda $00; beq $BB06 */
            frame->obj_hitbox_x_cmp_0650[slot] = 0x04u;           /* $BB19: $0640,X = $04 */
            frame->obj_hitbox_y_cmp_0670[slot] = 0x78u;           /* $BB1E: $0660,X = $78 */
        }
    }
    (void)mm2_object_step_leeba(frame, nmi, slot, cbs);           /* $BB06: jsr LEEBA */
}

/* ── L6A handler (LBA32, bank 0E): Picopico-kun wall block ────────────────────
 * Secondary-dispatched (X=16+slot), so $0110,x→obj_dead_0120, $0160,x→obj_0170,
 * $06A0/$0680,x→obj_anim_06a0/obj_draw_0680[16+slot], $0420,x→MM2_OFLAGS.
 * The block slides in on a timer, holds in place, then aims a shot at the player
 * (LF197) and drifts; when LEEBA culls it (destroyed) the boss HP counter $06C1
 * loses 2.  LBAE3/LBAE7/LBAEB select the re-arm timer and aim speed by $04E0. */
static const uint8_t k_lbae3_pico_timer[4] = {0x3Eu, 0x1Fu, 0x1Fu, 0x1Fu};
static const uint8_t k_lbae7_pico_spdlo[4] = {0x00u, 0x68u, 0x00u, 0x80u};
static const uint8_t k_lbaeb_pico_spdhi[4] = {0x01u, 0x01u, 0x02u, 0x02u};

static void mm2_type6a_block_lba32(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    bool do_lba90 = true;

    if (frame == NULL || nmi == NULL) { return; }

    if (frame->obj_anim_06a0[16u + slot] == 0u) {          /* lda $06A0,x; bne LBA66 */
        frame->obj_draw_0680[16u + slot] = 0u;             /* sta $0680,x */
        if (--frame->obj_dead_0120[slot] != 0u) {          /* dec $0110,x; bne LBA62 */
            (void)mm2_object_step_leeba(frame, nmi, slot, cbs); /* LBA62: jsr LEEBA; rts */
            return;
        }
        if ((MM2_OFLAGS(frame, slot) & 0x40u) == 0u) {     /* lda $0420,x; and #$40; bne LBA4A */
            MM2_OFLAGS(frame, slot) >>= 1u;                /* lsr $0420,x (deactivate); rts */
            return;
        }
        /* LBA4A: slide one step right, advance anim, re-arm the hold timer. */
        frame->obj_2_x_hi_0470[slot] =                     /* clc; lda $0460,x; adc #$08; sta $0460,x */
            (uint8_t)(frame->obj_2_x_hi_0470[slot] + 0x08u);
        frame->obj_anim_06a0[16u + slot]++;                /* inc $06A0,x */
        frame->obj_0170[slot]      = 0x01u;                /* lda #$01; sta $0160,x */
        frame->obj_dead_0120[slot] = 0x0Fu;                /* lda #$0F; sta $0110,x → LBA66 */
    }

    /* LBA66 */
    if (frame->obj_0170[slot] == 0u) {                     /* lda $0160,x; bne LBA90 */
        if (--frame->obj_dead_0120[slot] != 0u) {          /* dec $0110,x; beq LBA86 */
            uint8_t xh = frame->obj_2_x_hi_0470[slot];     /* $0460,x window checks */
            uint8_t yh = frame->obj_2_y_hi_04b0[slot];     /* $04A0,x window checks */
            if (xh >= 0x30u && xh < 0xD0u && yh >= 0x30u && yh < 0xC0u) {
                do_lba90 = false;                          /* in view → skip to LBAC8 */
            }
        }
        if (do_lba90) {                                    /* LBA86 */
            frame->obj_0170[slot]      = 0x01u;            /* lda #$01; sta $0160,x */
            frame->obj_dead_0120[slot] = 0x3Eu;            /* lda #$3E; sta $0110,x */
        }
    }

    if (do_lba90) {                                        /* LBA90: stop, count down to the aim */
        *v_xhi(frame, slot) = 0u;                          /* sta $0600,x */
        *v_xlo(frame, slot) = 0u;                          /* sta $0620,x */
        *v_ylo(frame, slot) = 0u;                          /* sta $0660,x */
        *v_yhi(frame, slot) = 0u;                          /* sta $0640,x */
        if (--frame->obj_dead_0120[slot] == 0u) {          /* dec $0110,x; bne LBAC8 */
            uint8_t y = (uint8_t)(frame->obj_size_04f0[slot] & 0x03u); /* ldy $04E0,x */
            MM2_OFLAGS(frame, slot)    = 0x83u;            /* lda #$83; sta $0420,x */
            frame->obj_06f0[slot]      = 0x01u;            /* lda #$01; sta $06E0,x */
            frame->obj_0170[slot]      = 0u;               /* lda #$00; sta $0160,x */
            frame->obj_dead_0120[slot] = k_lbae3_pico_timer[y]; /* lda LBAE3,y; sta $0110,x */
            mm2_aim_velocity_lf197(frame, slot,            /* $08/$09 = LBAE7/LBAEB[y]; jsr LF197 */
                                   k_lbae7_pico_spdlo[y],
                                   k_lbaeb_pico_spdhi[y]);
        }
    }

    /* LBAC8 */
    if (frame->obj_anim_06a0[16u + slot] == 0x06u) {       /* lda $06A0,x; cmp #$06; bne LBAD4 */
        frame->obj_anim_06a0[16u + slot] = 0x04u;          /* lda #$04; sta $06A0,x */
    }
    if (mm2_object_step_leeba(frame, nmi, slot, cbs)) {    /* jsr LEEBA; bcc LBAE2 */
        frame->obj_spawn_06c0[1] =                         /* sec; lda $06C1; sbc #$02; sta $06C1 */
            (uint8_t)(frame->obj_spawn_06c0[1] - 0x02u);
    }
}


/* ── L6D handler (LBB25, bank 0E): Boobeam Trap cannon (Wily 4) ──────────────
 * A fixed turret.  A 16-bit fire timer is kept in the velocity latch
 * $0600:$0620 (LEFB3 never integrates it, so the cannon stays put); when it
 * wraps the cannon fires a $6E shot aimed at the player.  A killing Crash Bomb
 * hit (LEFB3 carry) drains 6 from the shared boss HP $06C1. --------------------*/
static bool mm2_type6d_cannon_lbb25(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t ai = (uint8_t)(16u + slot);
    uint16_t t;
    uint8_t lo;
    int skip_anim_reset = 0;

    if (frame == NULL || nmi == NULL) { return false; }

    /* BB25: 16-bit fire timer $0620:$0600 -= 1. */
    t = (uint16_t)(((uint16_t)*v_xhi(frame, slot) << 8) | *v_xlo(frame, slot));
    t = (uint16_t)(t - 1u);
    *v_xlo(frame, slot) = (uint8_t)(t & 0xFFu);
    *v_xhi(frame, slot) = (uint8_t)(t >> 8);
    lo = (uint8_t)(t & 0xFFu);

    if (*v_xhi(frame, slot) == 0u) {                       /* BB37: bne LBB76 */
        if (lo == 0u) {                                    /* BB39: beq LBB4C (fire) */
            *v_xlo(frame, slot) = 0x77u;                   /* re-arm timer $0177 */
            *v_xhi(frame, slot) = 0x01u;
            {
                uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x6Eu, cbs);
                if (sy != 0xFFu) {                         /* bcs LBB76 */
                    mm2_aim_velocity_lf197(frame, sy, 0x00u, 0x08u); /* $08=00,$09=08 */
                }
            }
        } else if (lo < 0x3Eu) {                           /* BB3D: cmp #$3E; bcs LBB76 */
            if (frame->obj_anim_06a0[ai] == 0x06u) {       /* BB41: cmp #$06; bne LBB82 */
                frame->obj_anim_06a0[ai] = 0x04u;          /* BB48/BB7F */
            }
            skip_anim_reset = 1;                           /* both anim paths skip LBB76 */
        }
    }
    if (!skip_anim_reset && frame->obj_anim_06a0[ai] == 0x04u) { /* LBB76 */
        frame->obj_anim_06a0[ai] = 0u;
    }

    /* BB82: LEFB3 step; a killing Crash Bomb hit drains 6 from the boss HP. */
    if (mm2_object_step_lefb3(frame, nmi, slot, cbs)) {
        if (frame->obj_spawn_06c0[1] >= 0x06u) {
            frame->obj_spawn_06c0[1] = (uint8_t)(frame->obj_spawn_06c0[1] - 0x06u);
        } else {
            frame->obj_spawn_06c0[1] = 0u;                 /* clamp to 0 */
        }
    }
    return true;
}


/* ── L70 handler (LBB98, bank 0E): Wily-6 drifting background object ─────────
 * The shortest handler in the bank: hold the animation frame at 0 and slide
 * the object right by 3 or 2 pixels per frame, chosen by its animation
 * sequence index.  It never calls a step routine, so it is neither culled nor
 * collidable — pure decoration that scrolls under its own power.
 * $BBAB is two bytes followed by the next routine's opcodes; the ROM indexes
 * it with an unmasked $06A0,x, so carry the following bytes verbatim rather
 * than folding out-of-range indices back onto entry 0. */
static const uint8_t k_lbbab_l70_step[16] = {
    0x03u, 0x02u, 0x20u, 0xEEu, 0xEFu, 0xBDu, 0xE0u, 0x04u,
    0xD0u, 0x22u, 0xA5u, 0x00u, 0xC9u, 0x38u, 0xB0u, 0x18u
};

static void mm2_type70_drift_lbb98(MM2FrameState *frame, uint8_t slot)
{
    uint8_t ai = (uint8_t)(16u + slot);
    uint8_t y;

    if (frame == NULL) { return; }

    frame->obj_draw_0680[ai] = 0u;                     /* lda #$00; sta $0680,x */
    y = frame->obj_anim_06a0[ai];                      /* ldy $06A0,x */
    frame->obj_2_x_hi_0470[slot] =                     /* clc; lda $0460,x; adc $BBAB,y */
        (uint8_t)(frame->obj_2_x_hi_0470[slot]
                  + k_lbbab_l70_step[y & 0x0Fu]);      /* sta $0460,x */
}


/* ── L71 handler (LBBAD, bank 0E): Wily-3 lunging robot fish ─────────────────
 * The mechanical sharks that wait below the floor of the Guts Dozer stage and
 * leap up at Mega Man as he passes.  Three states:
 *   0  submerged.  LEFEE gives the horizontal distance to the player; once it
 *      closes inside $38 pick a launch delay from $BC2D[$4A % 3] and arm.
 *   1  arming.  Count the delay down (abandoning it back to state 0 if the
 *      player walks back out of range), then set the upward velocity and the
 *      active/gravity flags $83 and launch.
 *   2  airborne.  Rising ($0640 positive) until Y climbs past $80, then the
 *      velocity flips to $FF:$FF and the flags to $87 for the fall; once Y
 *      falls back past $E0 the fish goes dormant ($0420 = $A0) and rearms.
 * Secondary-dispatched (X = 16+slot), so $04E0,x → obj_size_04f0,
 * $0110,x → obj_dead_0120, $0420,x → MM2_OFLAGS, $04A0,x → obj_2_y_hi_04b0.
 * Without this handler the type fell to the no-op default: the fish spawned
 * below the floor and never surfaced. */
static const uint8_t k_lbc2d_l71_delay[3] = { 0x1Fu, 0x2Eu, 0x7Du };

static void mm2_type71_lunger_lbbad(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t dist;
    uint8_t state;

    if (frame == NULL || nmi == NULL) { return; }

    dist = mm2_facing_dist_lefee(frame, slot);          /* jsr LEFEE; $00 = dist */
    state = frame->obj_size_04f0[slot];                 /* lda $04E0,x */

    if (state == 0u) {                                  /* bne LBBD7 */
        if (dist < 0x38u) {                             /* cmp #$38; bcs LBBD3 */
            uint8_t quot, rem;
            /* lda $4A; sta $01; lda #$03; sta $02; jsr LC84E; ldy $04 */
            mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x03u, &quot, &rem);
            (void)quot;
            frame->obj_dead_0120[slot] =                /* lda $BC2D,y; sta $0110,x */
                k_lbc2d_l71_delay[rem % 3u];
            frame->obj_size_04f0[slot]++;               /* inc $04E0,x */
        }
        (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);  /* LBBD3 */
        return;
    }

    if (state < 0x02u) {                                /* cmp #$02; bcs LBBFD */
        if (dist >= 0x38u) {                            /* cmp #$38; bcc LBBE6 */
            if (--frame->obj_size_04f0[slot] == 0u) {   /* dec $04E0,x; beq LBBD3 */
                (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
                return;
            }
        }
        if (--frame->obj_dead_0120[slot] != 0u) {       /* dec $0110,x; bne LBBD3 */
            (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
            return;
        }
        *v_yhi(frame, slot) = 0x02u;                    /* lda #$02; sta $0640,x */
        *v_ylo(frame, slot) = 0x00u;                    /* lda #$00; sta $0660,x */
        MM2_OFLAGS(frame, slot) = 0x83u;                /* lda #$83; sta $0420,x */
        frame->obj_size_04f0[slot]++;                   /* inc $04E0,x → state 2 */
    }

    /* LBBFD */
    if ((*v_yhi(frame, slot) & 0x80u) != 0u) {          /* lda $0640,x; bpl LBC15 */
        if (frame->obj_2_y_hi_04b0[slot] >= 0xE0u) {    /* cmp #$E0; bcc LBC29 */
            frame->obj_size_04f0[slot] = 0u;            /* lda #$00; sta $04E0,x */
            MM2_OFLAGS(frame, slot)    = 0xA0u;         /* lda #$A0; sta $0420,x */
        }
    } else if (frame->obj_2_y_hi_04b0[slot] < 0x80u) {  /* LBC15: cmp #$80; bcs LBC29 */
        *v_ylo(frame, slot)     = 0xFFu;                /* lda #$FF; sta $0660,x */
        *v_yhi(frame, slot)     = 0xFFu;                /*          sta $0640,x */
        MM2_OFLAGS(frame, slot) = 0x87u;                /* lda #$87; sta $0420,x */
    }

    (void)mm2_object_step_leeba(frame, nmi, slot, cbs); /* LBC29: jsr LEEBA */
}


/* ── L63 handler (LB855, bank 0E): Mecha Dragon moving block / body segment ───
 * In the dragon arena (z2a_zone==$08) type $63 is the narrow ($10 half-width)
 * ride block Mega Man lands on; elsewhere it is a wider ($58) body segment that
 * follows boss slot 1 (LB97A).  Publishing the half-width→obj_0160 and top-Y
 * →obj_0170 is what lets the L8CF4 platform hitscan land the player on it. */
static bool mm2_stage_obj_l63_lb855(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return false; }

    if (frame->z2a_zone == 0x08u) {                            /* LB855: lda $2A; cmp #$08; beq LB870 */
        frame->obj_0160[slot] = 0x10u;                         /* LB870: lda #$10; sta $0150,x */
        frame->obj_0170[slot] =                                /* sec; lda $04A0,x; sbc #$08; sta $0160,x */
            (uint8_t)(frame->obj_2_y_hi_04b0[slot] - 0x08u);
        if (nmi->zaa != 0u) {                                  /* lda $AA; bne LB88D */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs); /* LB88D: jsr LEFB3 */
        }
        if (mm2_object_step_leeba(frame, nmi, slot, cbs)) {    /* jsr LEEBA; bcc LB88C */
            frame->obj_0160[slot] = 0x00u;                     /* lda #$00; sta $0150,x */
        }
        return false;                                          /* LB88C: rts */
    }

    frame->obj_0160[slot] = 0x58u;                             /* lda #$58; sta $0150,x */
    frame->obj_0170[slot] =                                    /* sec; lda $04A0,x; sbc #$18; sta $0160,x */
        (uint8_t)(frame->obj_2_y_hi_04b0[slot] - 0x18u);
    if (nmi->zaa != 0u) {                                      /* lda $AA; bne LB88D */
        return mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }
    return mm2_segment_sync_lb97a(frame, nmi, slot, true, cbs); /* jmp LB97A */
}

/* Controller phase-machine tables (bank 0E). LB971 = per-index respawn timer
 * (bmi = teardown sentinel); LB976 = per-index block Y-hi (bytes $98,$98,$48,
 * $78, stored in the ROM as the tya/tya/pha/sei opcode fill at $B976). */
static const uint8_t k_lb971_ctrl_timer[5] = { 0x40u, 0x01u, 0x20u, 0x28u, 0xFFu };
static const uint8_t k_lb976_ctrl_ypos[4]  = { 0x98u, 0x98u, 0x48u, 0x78u };

/* ── L64 handler (LB891, bank 0E): Mecha Dragon controller ───────────────────
 * The single type-$64 object (slot 11) that drives the block bridge: one-shot
 * INIT (LB897) seeds boss phase/HP/segment-flag globals and marks the existing
 * ride blocks, then a phase machine (LB8F0) spawns the scrolling $63 blocks on
 * a timer and finally tears the set down.  Without it C never spawned the
 * bridge blocks (ROM 15 vs C 4) and the player fell into the gap. */
static bool mm2_dragon_ctrl_l64_lb891(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t state;

    if (frame == NULL || nmi == NULL) { return false; }

    state = frame->obj_size_04f0[slot];                        /* LB891: lda $04E0,x */
    if (state & 0x80u) { return false; }                       /* bpl LB897; else rts */

    if (state == 0u) {
        /* ── LB897 INIT (state == 0) ───────────────────────────────────── */
        int y;
        uint8_t fy;
        frame->z14_arena_left_bound = frame->z15_arena_right_bound; /* lda $15; sta $14 */
        frame->z38_stage_variant++;                            /* inc $38 */
        frame->obj_06d0[slot] = 0x07u;                         /* lda #$07; sta $06C0,x */
        frame->zb3_stage_type = 0x08u;                         /* lda #$08; sta $B3 */
        nmi->zb1_stage = 0x01u;                                /* lda #$01; sta $B1 */
        /* $B8AD-$B8B6: `$03B6 = $17` / `$03B7 = $E0` — the CHR-RAM destination
         * for the dragon-lair tile stream L8E1E runs 64 times ($20 bytes each,
         * bank 9 $B800 -> CHR $1800-$1FFF).  Omitting it left the stream
         * pointed at whatever the previous upload finished on, so the whole
         * second pattern table came out shifted by $800 and the arena was drawn
         * with the wrong tiles for 1896 frames. */
        nmi->nmi_ld1df_addr_03b6 = 0x17u;
        nmi->nmi_ld1df_addr_03b7 = 0xE0u;
        frame->obj_state_04e0[1] = 0x00u;                      /* sta $04E1 */
        frame->obj_spawn_06c0[1] = 0x00u;                      /* sta $06C1 */
        nmi->z05a9_obj_lo = 0x00u;                             /* sta $05A9 */
        frame->zb2_step_timer = 0x00u;                         /* sta $B2 */
        nmi->z05a7_obj_hi = 0xB8u;                             /* lda #$B8; sta $05A7 */
        for (y = 0x0F; y >= 0; y--) {                          /* LB8CC: sta $0356,x loop */
            /* $B8C6: lda #$0F / ldx #$0F / sta $0356,x -- blanks all four BG
             * palettes for the Mecha Dragon intro.  $0356 is the LIVE palette;
             * the obj_pattern shadow alone never reaches the PPU, so the port
             * kept showing the Wily-1 stage colours through the whole intro. */
            frame->obj_pattern_0356[y]   = 0x0Fu;
            nmi->pal_out_0356[y]         = 0x0Fu;
            nmi->nmi_palette_stream[y]   = 0x0Fu;
        }
        frame->obj_size_04f0[slot]++;                          /* inc $04E0,x → state 1 */
        frame->obj_dead_0120[slot] = 0x18u;                    /* lda #$18; sta $0110,x */
        /* LB8E2: mark every already-active type-$63 block (obj_hitbox_mask=1). */
        for (y = 0x0F; y >= 0; ) {                             /* ldy #$0F; jsr LF014 loop */
            if (!mm2_find_active_secondary_lf014(frame, 0x63u, (uint8_t)y, &fy)) {
                break;                                         /* bcs LB8EF */
            }
            frame->obj_hitbox_mask_0610[fy] = 0x01u;           /* sta $0610,y */
            if (fy == 0u) { break; }                           /* dey; bpl LB8E2 */
            y = (int)fy - 1;
        }
        return false;                                          /* LB8EF: rts */
    }

    /* ── LB8F0 phase machine (state != 0) ──────────────────────────────── */
    frame->z40_dispatch_flag = 0x01u;                          /* lda #$01; sta $40 */
    frame->zaf_dispatch_aux  = 0x00u;                          /* lda #$00; sta $AF */
    frame->z4f_dispatch_lo   = 0x00u;                          /* lda #$00; sta $4F */
    frame->z50_dispatch_hi   = 0x01u;                          /* lda #$01; sta $50 */

    if (state == 0x01u) {
        /* state 1: spawn one block every $40 frames until the counter drains. */
        if (--frame->obj_dead_0120[slot] != 0u) { return false; } /* dec $0110,x; bne LB94E */
        frame->obj_dead_0120[slot] = 0x40u;                    /* lda #$40; sta $0110,x */
        {
            uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x63u, cbs); /* lda #$63; jsr LF159 */
            if (sy != 0xFFu) {
                frame->obj_hitbox_mask_0610[sy] = 0x01u;       /* sta $0610,y */
                frame->obj_size_04f0[sy]        = 0x01u;       /* sta $04F0,y */
            }
        }
        if (--frame->obj_06d0[slot] != 0u) { return false; }   /* dec $06C0,x; bne LB94E */
        frame->obj_size_04f0[slot]++;                          /* inc $04E0,x → state 2 */
        return false;
    }

    /* LB927: state >= 2 — table-driven respawn, then teardown at the sentinel. */
    if (--frame->obj_dead_0120[slot] != 0u) { return false; }  /* dec $0110,x; bne LB94E */
    {
        uint8_t idx = frame->obj_06d0[slot];                   /* ldy $06C0,x */
        uint8_t tmr = k_lb971_ctrl_timer[idx];                 /* lda LB971,y */
        frame->obj_dead_0120[slot] = tmr;                      /* sta $0110,x */
        if (tmr & 0x80u) {
            /* ── LB94F teardown ──────────────────────────────────────── */
            int y;
            uint8_t fy;
            for (y = 0x0F; y >= 0; ) {                          /* ldy #$0F; jsr LF014 loop */
                if (!mm2_find_active_secondary_lf014(frame, 0x63u, (uint8_t)y, &fy)) {
                    break;                                     /* bcs LB962 */
                }
                frame->obj_hitbox_mask_0610[fy] = 0x00u;       /* sta $0610,y */
                if (fy == 0u) { break; }
                y = (int)fy - 1;
            }
            frame->obj_size_04f0[slot] = 0xFFu;                /* lda #$FF; sta $04E0,x */
            nmi->zb1_stage++;                                  /* inc $B1 */
            mm2_track_queue_push_lc051(frame, 0x0Bu);          /* lda #$0B; jsr LC051 */
            return false;
        }
        {
            uint8_t ypos = k_lb976_ctrl_ypos[idx];             /* lda LB976,y; sta $02 */
            uint8_t sy = mm2_spawn_obj_lf159(frame, nmi, 0x63u, cbs); /* lda #$63; jsr LF159 */
            if (sy != 0xFFu) {
                frame->obj_2_y_hi_04b0[sy]      = ypos;        /* lda $02; sta $04B0,y */
                frame->obj_hitbox_mask_0610[sy] = 0x01u;       /* lda #$01; sta $0610,y */
            }
        }
        frame->obj_06d0[slot]++;                               /* inc $06C0,x */
    }
    return false;                                              /* LB94E: rts */
}

