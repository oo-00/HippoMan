/* mm2_object_handlers2.inc — handler/table block extracted from mm2_frame_loop.c to keep
 * that file investigable. NOT a standalone TU: #included exactly once by
 * mm2_frame_loop.c so every file-scope static/table/prototype stays shared.
 * Do not compile directly. */

/* ROM straight-shot velocity table ($DA01/$DA02/$DA21/$DA22 in fixed bank) */
#define L948D_SHOT_XVEL_HI  0x01u   /* $DA01 */
#define L948D_SHOT_XVEL_LO  0xE3u   /* $DA02 */
#define L948D_SHOT_YVEL_HI  0x00u   /* $DA21 */
#define L948D_SHOT_YVEL_LO  0xC7u   /* $DA22 */

bool mm2_object_handler_l948d(MM2FrameState       *frame,
                               MM2ResetNmiState    *nmi,
                               uint8_t              slot,
                               MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec, aidx;
    uint8_t *p_state, *p_link;
    if (frame == NULL || nmi == NULL) { return false; }
    if (slot > 15u) { return false; }

    /* type $00/$01 (Anko Shrink / stage shot) dispatched SECONDARY (L925B):
     * ROM $04E0,x=obj_size_04f0, $0110,x=obj_dead_0120, $06A0/$0680,x=[16+slot].
     * Reading pool-A left the state/link garbage so the object never counted
     * down its lifetime and lingered off its intended path, damaging the
     * player.  Velocity stays shared (type not in the physical list; LF197 and
     * LEEBA both use the shared arrays for it). */
    sec     = frame->obj_dispatch_secondary;
    aidx    = sec ? (uint8_t)(16u + slot) : slot;
    p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];
    p_link  = sec ? &frame->obj_dead_0120[slot] : &frame->obj_link_0110[slot];

    /* ── tick path (L9501): entered when state != 0, or after spawn init ── */
    if (*p_state != 0u) {
        goto l9501_tick;
    }

    /* ── spawn / transition ─────────────────────────────────────────────── */
    if (*p_link == 0u) {
        /* First spawn: set up timer, anim, velocity */
        frame->obj_draw_0680[aidx] = 0u;
        *p_link = 1u;
        *p_state = 0x14u;
        frame->obj_anim_06a0[aidx]  = 5u;

        if ((frame->z4a_weapon_sub & 0x03u) != 0u) {
            /* Aimed shot: call LF197 with speed ($0C, $02) */
            mm2_aim_velocity_lf197(frame, slot, 0x0Cu, 0x02u);
            /* reload slot (LDX $2B mirrors slot) */
            goto l9501_tick;
        } else {
            /* Straight shot: call LEFEE then use ROM-table velocities */
            mm2_facing_dist_lefee(frame, slot);
            *v_xhi(frame, slot) = L948D_SHOT_XVEL_HI;
            *v_xlo(frame, slot) = L948D_SHOT_XVEL_LO;
            *v_yhi(frame, slot) = L948D_SHOT_YVEL_HI;
            *v_ylo(frame, slot) = L948D_SHOT_YVEL_LO;
            if (L948D_SHOT_YVEL_LO != 0u) {
                /* BNE $9501: yvel_lo non-zero → straight to tick */
                goto l9501_tick;
            }
            /* yvel_lo == 0 → fall through to transition-to-falling */
        }
    }

    /* Transition to falling (link != 0, or straight-shot yvel_lo == 0) */
    frame->obj_anim_06a0[aidx]  = 0u;
    *p_link  = 0u;
    *p_state = k_l9521_timer[frame->z4a_weapon_sub & 0x01u];
    *v_xhi(frame, slot) = 0u;
    *v_xlo(frame, slot) = 0u;
    *v_ylo(frame, slot) = 0x3Cu;
    *v_yhi(frame, slot) = 0xFFu;
    /* fall through to tick */

l9501_tick:
    /* L9501: DEC state, animate, call LEEBA */
    (*p_state)--;

    {
        uint8_t anim = frame->obj_anim_06a0[aidx];
        if (anim >= 4u) {
            if (anim == 4u) {
                frame->obj_anim_06a0[aidx] = 0u;
            } else if (anim == 7u) {
                frame->obj_draw_0680[aidx] = 0u;
            }
        }
    }

    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * LF014 ($F014, fixed bank): secondary-slot search, Y passed by caller.
 *
 * Inner-loop entry of LF010 — Y is passed in instead of being initialised to
 * 15.  Scans obj_2_type_0410[Y..0] for the first slot where the type matches
 * AND obj_hp_0430[Y] bit7 is set (object active).
 *
 * ROM ($F014–$F02B):
 *   F014  LDA $00           ; load type from ZP $00
 *   F016  CMP $0410,Y       ; compare with obj_2_type_0410[Y]
 *   F019  BEQ $F020         ; type match → check active flag
 *   F01B  DEY
 *   F01C  BPL $F016         ; Y≥0: continue scan
 *   F01E  SEC: RTS          ; not found
 *   F020  LDA $0430,Y       ; type matched: load hp byte
 *   F023  BMI $F02A         ; bit7 set → FOUND
 *   F025  DEY
 *   F026  BPL $F014         ; Y≥0: restart full loop (reload type, re-scan)
 *   F028  SEC: RTS          ; not found
 *   F02A  CLC: RTS          ; FOUND — Y = slot, C = 0
 *
 * Both "no match" and "match but inactive" cases decrement Y and continue the
 * scan, so the net effect is a simple two-condition scan.
 *
 * Returns: true (C=0) with *out_y = slot on success; false (C=1) if not found.
 * ---------------------------------------------------------------------------*/
bool mm2_find_active_secondary_lf014(const MM2FrameState *frame,
                                      uint8_t type, uint8_t start_y,
                                      uint8_t *out_y)
{
    int y;
    for (y = (int)start_y; y >= 0; y--) {
        if (frame->obj_2_type_0410[(uint8_t)y] == type &&
            (frame->obj_hp_0430[(uint8_t)y] & 0x80u)) {
            *out_y = (uint8_t)y;
            return true;  /* CLC; RTS */
        }
    }
    return false;  /* SEC; RTS */
}

/* ---------------------------------------------------------------------------
 * L9671 ($9671, bank 14): type-t06 secondary — stationary object tick.
 * ROM: JSR $EFB3; RTS.
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9671(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L9652 ($9652): shared kill-loop body for L964E / L976F.
 *
 * Scans secondary slots 15→0 for active objects of *type*, kills each found
 * (clears hp, sets page-1 kill marker), then clears the calling object's own
 * flags and sets its ZP kill marker.
 *
 * ROM (L9652 body, reached by fall-through from L964E or JMP from L976F):
 *   9652  LDY #$0F
 *   9654  JSR $F014     ; find active secondary of type(z00) from Y downward
 *   9657  BCS $9666     ; not found → cleanup
 *   9659  STA $0430,Y=0 ; clear hp (deactivate)
 *   965E  STA $0100,Y=FF; page-1 kill flag
 *   9663  DEY
 *   9664  BPL $9654     ; continue from slot below
 *   9666  STA $0420,X=0 ; clear own flags  (X = z2b = slot)
 *   966D  STA $00F0,X=FF; own ZP kill marker
 *   9670  RTS
 * ---------------------------------------------------------------------------*/
static void l9652_kill_all_type(MM2FrameState *frame, uint8_t slot, uint8_t type)
{
    uint8_t y = 15u;
    uint8_t found_y;
    /* BPL at $9664: Y starts at 15, DEY after each kill.
     * If found_y=0: DEY → Y=$FF (negative), BPL not taken → loop ends. */
    while (mm2_find_active_secondary_lf014(frame, type, y, &found_y)) {
        frame->obj_hp_0430[found_y] = 0u;       /* $965B: STA $0430,Y */
        frame->obj_0100[found_y]    = 0xFFu;    /* $9660: STA $0100,Y */
        if (found_y == 0u) break;               /* DEY→$FF, BPL not taken */
        y = found_y - 1u;                       /* DEY; BPL $9654 */
    }
    /* $9666: clear own slot. X is a secondary object (16+slot), so
     * $00F0,X = $0100+slot — this clears the LD753 dedup registry (obj_0100),
     * letting the next scroll-spawned cleaner of this type spawn. */
    MM2_OFLAGS(frame, slot) = 0u;           /* $9668: STA $0420,X */
    frame->obj_0100[slot]       = 0xFFu;        /* $966D: STA $00F0,X (→ $0100,slot) */
}

/* L964E ($964E, bank 14): type-t05 — kill all type-3 secondaries + self.
 * ROM: LDA #$03; STA $00; [fall through to L9652] */
bool mm2_object_handler_l964e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    (void)nmi; (void)cbs;
    l9652_kill_all_type(frame, slot, 3u);
    return false;
}

/* L976F ($976F, bank 14): type-t09 — kill all type-7 secondaries + self.
 * ROM: LDA #$07; STA $00; JMP $9652 */
bool mm2_object_handler_l976f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    (void)nmi; (void)cbs;
    l9652_kill_all_type(frame, slot, 7u);
    return false;
}

/* ---------------------------------------------------------------------------
 * ROM table at $99F9 (bank 14): 40 bytes of sprite component data for L998D.
 * ---------------------------------------------------------------------------*/
/* 64 B, from the player's assets (MM2_ETBL_L998D_TABLE); bound in fl_bind_tables. */
static const uint8_t *k_l998d_table;

/* L998D ($998D, bank 14): install a 3-byte BG PALETTE from a ROM table.
 *
 * Called with LDY=<entry> before JSR $998D; X is restored to z2b (slot) on exit.
 * ROM: LDX #$02
 *      loop: LDA $99F9,Y; STA $035F,X; STA $037F,X; STA $038F,X; STA $039F,X
 *            DEY; DEX; BPL loop
 *      LDX $2B; RTS
 *
 * Those four destinations are NOT sprite arrays -- they are palette state:
 *   $0356 is the 32-byte LIVE palette, so $035F,x = bytes 9..11 = BG palette 2.
 *   $0376 is LC427's 64-byte animation table (4 frames x 16), so $037F/$038F/
 *   $039F,x = frames 0/1/2, bytes 9..11.  (Frame 3 at $03AF is deliberately
 *   NOT written by the ROM.)
 * Writing both the live palette and the animation frames is what makes the
 * change stick: LC427 would otherwise overwrite $0356 on its next step.
 *
 * This is the BG-palette reveal trick Bubble Man's stage uses to turn solid
 * blue background tiles into artwork -- the anko fish, and the netting in the
 * pre-boss hallway and boss room.  Routing these into four dead "sprite"
 * arrays left BG palette 2 at the flat water value, so all of that artwork
 * rendered as solid blue.  Proven with MM2_NT_SHOT_PAL: the same port VRAM
 * re-rendered with the ROM's palette shows the fish. */
static void l998d_sprite_write(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t start_y)
{
    int x;
    uint8_t y = start_y;
    (void)frame;
    if (nmi == NULL) { return; }
    for (x = 2; x >= 0; x--) {
        uint8_t val = k_l998d_table[y & 0x3Fu];
        uint8_t i   = (uint8_t)(9u + (uint8_t)x);   /* $0356 + 9 = $035F */
        nmi->pal_out_0356[i]         = val;         /* STA $035F,X */
        nmi->nmi_palette_stream[i]   = val;         /* upload alias */
        nmi->pal_table_0376[i]       = val;         /* STA $037F,X (frame 0) */
        nmi->pal_table_0376[16u + i] = val;         /* STA $038F,X (frame 1) */
        nmi->pal_table_0376[32u + i] = val;         /* STA $039F,X (frame 2) */
        y--;
    }
}

/* ---------------------------------------------------------------------------
 * L96CF ($96CF, bank 14): count up to `count` active secondaries of `type`.
 *
 * ROM: STA $00; LDY #$0F; loop: JSR $F014; BCS→CLC/RTS (not found);
 *      DEC $01; BEQ→SEC/RTS (found enough); DEY; BNE loop; BEQ→SEC/RTS.
 *
 * Returns true (SEC) if `count` active instances were found, false (CLC) if
 * not enough.  Equivalent to: "are there at least `count` active type-X slots?"
 * ---------------------------------------------------------------------------*/
static bool l96cf_count_active(const MM2FrameState *frame,
                                uint8_t type, uint8_t count)
{
    uint8_t y = 15u;
    uint8_t found_y;
    while (mm2_find_active_secondary_lf014(frame, type, y, &found_y)) {
        if (--count == 0u) return true;   /* $96DA: BEQ $96E3 → SEC, RTS */
        /* $96DC: DEY. If found_y==1, DEY→0: BNE not taken → BEQ $96E3 → SEC */
        /* If found_y==0, DEY→$FF: BNE taken, LF014(Y=$FF) has BPL fail → SEC → CLC */
        if (found_y == 1u) return true;
        if (found_y == 0u) return false;  /* LF014($FF) immediately returns SEC → CLC */
        y = found_y - 1u;
    }
    return false;  /* $96E1: CLC, RTS */
}

/* ---------------------------------------------------------------------------
 * L95B5 ($95B5, bank 14): find first active secondary of `type` with nonzero
 * hitbox_x_ref_0630.
 *
 * ROM: STA $00; LDY #$0F; JSR $F014;
 *   BCS $95D0 (not found) → xvel_lo[slot]=1; CLC; RTS.
 *   LDA $0630,Y; BEQ $95CD (hitbox==0):
 *     $95CD: DEY; BNE $95B9 (loop); fall→$95D0.
 *   LSR $0420,X; LDA #$00; STA $00F0,X; SEC; RTS.
 *
 * Returns true (SEC): flags[slot] >>= 1, obj_00f0[slot]=0, found with hitbox.
 * Returns false (CLC): xvel_lo[slot]=1, not found or no hitbox.
 * ---------------------------------------------------------------------------*/
static bool l95b5_find_active_with_hitbox(MM2FrameState *frame,
                                           uint8_t slot, uint8_t type)
{
    uint8_t y = 15u;
    uint8_t found_y;
    while (mm2_find_active_secondary_lf014(frame, type, y, &found_y)) {
        if (frame->obj_hitbox_x_ref_0630[found_y] != 0u) {
            MM2_OFLAGS(frame, slot) >>= 1u;   /* $95C3: LSR $0420,X */
            /* $95C8: STA $00F0,X — for a secondary object (X=16+slot) this
             * aliases to $0100+slot (the LD753 dedup registry), not obj_00f0. */
            if (frame->obj_dispatch_secondary) {
                frame->obj_0100[slot] = 0u;
            } else {
                frame->obj_00f0[slot] = 0u;
            }
            return true;                            /* SEC, RTS */
        }
        /* $95CD: DEY; BNE $95B9 — hitbox==0, try next */
        if (found_y < 2u) break;  /* DEY→0: BNE not taken → fall to $95D0 */
        y = found_y - 1u;
    }
    *v_xlo(frame, slot) = 1u;  /* $95D0: LDA #$01; STA $0620,X (physical for migrated) */
    return false;                          /* CLC, RTS */
}

/* ---------------------------------------------------------------------------
 * L9555 ($9555, bank 14): type-t03 secondary — stationary guard / moving shot.
 *
 * Stationary path (xvel_lo==0 AND l95b5 returns true):
 *   Find active type-3 secondary with nonzero hitbox → shift flags, RTS.
 *
 * Moving path (L9562): copy player X to self, state machine:
 *   state==0: check if ≥3 type-4 secondaries exist; if not, spawn type-4,
 *             adjust spawned secondary X by link-indexed offset, INC link.
 *             Set state=$4B.
 *   state!=0: DEC state; LDY=#$17; JSR L998D (write sprite data).
 *
 * ROM data tables (bank 14):
 *   $95B1 = {$50, $C8}  — secondary x_hi adjustment by (link&1)
 *   $95B3 = {$00, $FF}  — secondary x_page carry adjustment
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9555(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    /* type $03 (M-445 fish generator) dispatched SECONDARY (L925B): ROM $0460/
     * $0440,x=obj_2_x_hi_0470/obj_2_x_page_0450, $04E0,x=obj_size_04f0,
     * $0110,x=obj_dead_0120.  Reading pool-A meant the player-X copy landed in
     * an unused primary slot, so the generator never tracked the player (stayed
     * at its spawn edge) and its state clock desynced. */
    uint8_t  sec     = frame->obj_dispatch_secondary;
    uint8_t *p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    uint8_t *p_xpg   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    uint8_t *p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    uint8_t *p_link  = sec ? &frame->obj_dead_0120[slot]     : &frame->obj_link_0110[slot];

    /* $9555: LDA $0620,X; BNE $9562 */
    if (*v_xlo(frame, slot) == 0u) {
        /* $955A: LDA #$03; JSR $95B5; BCC $9562; RTS */
        if (l95b5_find_active_with_hitbox(frame, slot, 3u)) {
            return false;  /* $9561: RTS — stationary, hitbox found */
        }
    }

    /* L9562: moving path — copy player (slot 0) X to this slot */
    *p_xhi = frame->obj_x_hi_0460[0];
    *p_xpg = frame->obj_x_page_0440[0];

    if (*p_state == 0u) {
        /* $9573: state==0 — spawn type-4 if fewer than 3 already exist */
        if (!l96cf_count_active(frame, 4u, 3u)) {
            /* $957E: spawn type-4 secondary; get the new slot directly */
            uint8_t new_slot = lda43_find_free_slot(frame);
            if (new_slot != 0xFFu) {
                mm2_spawn_projectile_lf160(frame, nmi, 4u, new_slot, cbs);
                /* $9585: adjust spawned secondary X by link-indexed offset */
                static const uint8_t k_xhi_off[2] = {0x50u, 0xC8u};  /* $95B1 */
                static const uint8_t k_xpg_off[2] = {0x00u, 0xFFu};  /* $95B3 */
                uint8_t link = *p_link & 0x01u;
                uint16_t sum = (uint16_t)frame->obj_2_x_hi_0470[new_slot]
                               + k_xhi_off[link];
                frame->obj_2_x_hi_0470[new_slot]   = (uint8_t)sum;
                frame->obj_2_x_page_0450[new_slot]  = (uint8_t)(
                    frame->obj_2_x_page_0450[new_slot]
                    + k_xpg_off[link]
                    + (uint8_t)(sum >> 8u));
                (*p_link)++;                        /* $95A0: INC $0110,X */
            }
        }
        /* $95A3: set state = $4B */
        *p_state = 0x4Bu;
    }

    /* $95A8: DEC state; LDY=#$17; JSR $998D (write sprite data) */
    (*p_state)--;
    l998d_sprite_write(frame, nmi, 0x17u);
    return false;
}

/* ---------------------------------------------------------------------------
 * L9675 ($9675, bank 14): type-t07 secondary — stationary/moving, type-7 variant.
 *
 * Same structure as L9555/L9562 but:
 *   - Stationary: l95b5 searches type 7 (not 3)
 *   - Moving (L9682): counts/spawns type-8 secondaries (not type-4)
 *                     L9682 uses {$30,$E0} / {$00,$FF} X-offset tables
 *                     State = $5D (not $4B)
 *                     No L998D call at end (L9682 ends with DEC state; RTS)
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9675(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    /* type $07 (Claw generator) dispatched SECONDARY (L925B): same pool-B needs
     * as the M-445 generator $03 (L9555) — player-X copy, state, and link live
     * in the pool-B arrays; the L95B5 stationary-latch is on physical $0630. */
    uint8_t  sec     = frame->obj_dispatch_secondary;
    uint8_t *p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    uint8_t *p_xpg   = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    uint8_t *p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    uint8_t *p_link  = sec ? &frame->obj_dead_0120[slot]     : &frame->obj_link_0110[slot];

    /* $9675: LDA $0620,X; BNE $9682 */
    if (*v_xlo(frame, slot) == 0u) {
        if (l95b5_find_active_with_hitbox(frame, slot, 7u)) {
            return false;  /* stationary, hitbox found */
        }
    }

    /* L9682: moving path */
    *p_xhi = frame->obj_x_hi_0460[0];
    *p_xpg = frame->obj_x_page_0440[0];

    if (*p_state == 0u) {
        if (!l96cf_count_active(frame, 8u, 2u)) {
            uint8_t new_slot = lda43_find_free_slot(frame);
            if (new_slot != 0xFFu) {
                mm2_spawn_projectile_lf160(frame, nmi, 8u, new_slot, cbs);
                static const uint8_t k_xhi_off[2] = {0x30u, 0xE0u};  /* $96CB */
                static const uint8_t k_xpg_off[2] = {0x00u, 0xFFu};  /* $96CD */
                uint8_t link = *p_link & 0x01u;
                uint16_t sum = (uint16_t)frame->obj_2_x_hi_0470[new_slot]
                               + k_xhi_off[link];
                frame->obj_2_x_hi_0470[new_slot]   = (uint8_t)sum;
                frame->obj_2_x_page_0450[new_slot]  = (uint8_t)(
                    frame->obj_2_x_page_0450[new_slot]
                    + k_xpg_off[link]
                    + (uint8_t)(sum >> 8u));
                (*p_link)++;
            }
        }
        *p_state = 0x5Du;
    }

    /* $96C7: DEC state; RTS (L9682 does NOT call L998D) */
    (*p_state)--;
    return false;
}

/* ---------------------------------------------------------------------------
 * LC051 ($C051, fixed): Home_TrackQueuePush.
 * ROM: LDY $66; CPY #$10; BCS done; STA $0580,Y; INC $66; RTS.
 * ---------------------------------------------------------------------------*/
/* Port, NOT a lift: MM2 track/SFX id -> the Mega Man 1 id played in its
 * place while the sound domain is MM1 (frame->port_audio_mm1).  Our own
 * correspondence, not ROM data; ids from both games' constants/track.asm.
 * MM1_DROP = nothing close enough, stay silent.  Stage music ($00-$09) and
 * boss music ($0B) are handled in mm2_track_to_mm1, keyed on the stage.
 * $FC-$FF (multispeed, fade, mute sfx, mute music) mean the same in both
 * drivers and pass through. */
#define MM1_DROP 0xF0u
static const uint8_t k_mm2_to_mm1_track[0x43] = {
    /* $00-$09 stage music (below)          */ 0,0,0,0,0,0,0,0,0,0,
    /* $0A boss_show  $0B boss (below)      */ 0x02u, 0,
    /* $0C stage_select $0D title $0E open  */ 0x01u, MM1_DROP, MM1_DROP,
    /* $0F game_over $10 password $11 castle*/ 0x03u, MM1_DROP, MM1_DROP,
    /* $12 wily_ufo $13 ending $14 staff    */ 0x11u, 0x0Eu, MM1_DROP,
    /* $15 boss_defeated $16 wily_defeated  */ 0x04u, 0x00u,
    /* $17 get_weapon                       */ MM1_DROP,
    /* $18-$20 unused                       */ MM1_DROP, MM1_DROP, MM1_DROP,
                                               MM1_DROP, MM1_DROP, MM1_DROP,
                                               MM1_DROP, MM1_DROP, MM1_DROP,
    /* $21 time_stopper $22 unused          */ 0x14u, MM1_DROP,
    /* $23 metal_blade -> rolling_cutter    */ 0x25u,
    /* $24 mega_buster $25 enemy_bullet     */ 0x14u, 0x15u,
    /* $26 megaman_hit $27 force_beam       */ 0x16u, MM1_DROP,
    /* $28 refill $29 landing               */ 0x18u, 0x19u,
    /* $2A wily_control $2B enemy_hit       */ MM1_DROP, 0x1Bu,
    /* $2C mecha_dragon $2D enemy_immune    */ MM1_DROP, 0x1Du,
    /* $2E crash_bomber $2F select          */ 0x14u, 0x1Fu,
    /* $30 teleport_in $31 leaf_shield      */ 0x20u, 0x14u,
    /* $32 open_menu -> pause $33 unused    */ 0x22u, MM1_DROP,
    /* $34 door                             */ 0x24u,
    /* $35-$37 atomic fire charge           */ MM1_DROP, MM1_DROP, MM1_DROP,
    /* $38 atomic_fire_release -> fire_storm*/ 0x2Eu,
    /* $39 fly_boy $3A teleport_out         */ 0x19u, 0x20u,
    /* $3B jump_into_water $3C appearing    */ 0x2Bu, 0x2Cu,
    /* $3D/$3E red_liquid -> flood          */ 0x30u, 0x30u,
    /* $3F air_shooter $40 unused           */ 0x14u, MM1_DROP,
    /* $41 death $42 1up                    */ 0x31u, 0x32u,
};

/* The MM1 id to push for MM2 id `track` in MM1 stage `stage` (1-10), or
 * MM1_DROP. */
static uint8_t mm2_track_to_mm1(const MM2FrameState *frame, uint8_t stage,
                                uint8_t track)
{
    if (track >= 0xFCu) { return track; }
    if (track <= 0x09u) {                       /* stage music, from mm1.nes */
        uint8_t z = frame->z2a_zone;
        return (z < (uint8_t)sizeof frame->port_zone_mm1_music)
             ? frame->port_zone_mm1_music[z] : MM1_DROP;
    }
    if (track == 0x0Bu) {                       /* stage_loop.asm:266-274 */
        return (stage >= 7u) ? 0x0Bu /* wily_boss_fighting */
                             : 0x0Du /* boss_fighting */;
    }
    return (track < (uint8_t)sizeof k_mm2_to_mm1_track)
         ? k_mm2_to_mm1_track[track] : MM1_DROP;
}

void mm2_track_queue_push_lc051(MM2FrameState *frame, uint8_t track)
{
    /* Record music pushes while the dragon's arena is up: the reported failure
     * starts the moment the boss music does. */
    mm2_ga_dragon_log(frame, NULL, "music", track);

    if (frame == NULL) return;
    if (frame->port_audio_mm1 != 0u) {          /* port: MM1 sound domain */
        track = mm2_track_to_mm1(frame, frame->port_audio_mm1, track);
        if (track == MM1_DROP) { return; }
    }
    if (frame->z66_audio_idx < 0x10u) {
        frame->audio_queue_0580[frame->z66_audio_idx] = track;
        frame->z66_audio_idx++;
    }
}

/* ---------------------------------------------------------------------------
 * L9501 ($9501, bank 14): timer/animation tick handler.
 *
 * ROM:
 *   DEC $04E0,X                      ; obj_state_04e0[s]--
 *   LDA $06A0,X                      ; anim = obj_anim_06a0[s]
 *   CMP #$04; BCC exit               ; if anim < 4: skip
 *   BNE check7                       ; if anim != 4: check for 7
 *   LDA #$00; STA $06A0,X; BEQ exit  ; anim==4: reset anim index, exit
 *   check7: CMP #$07; BNE exit       ; if anim != 7: exit
 *   LDA #$00; STA $0680,X            ; anim==7: reset draw counter
 *   exit: JSR $EEBA; RTS
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9501(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    uint8_t anim;

    if (frame == NULL || nmi == NULL) return false;

    frame->obj_state_04e0[slot]--;
    anim = frame->obj_anim_06a0[slot];
    if (anim >= 4u) {
        if (anim == 4u) {
            frame->obj_anim_06a0[slot] = 0u;
        } else if (anim == 7u) {
            frame->obj_draw_0680[slot] = 0u;
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L9882 ($9882, bank 14): face-player + movement step.
 * ROM: JSR $EFEE; JSR $EFB3; RTS.
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9882(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;
    mm2_facing_dist_lefee(frame, slot);
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L988F_t0D ($988F, bank 14): type-t0D secondary -- sniper patrol with fire
 * delay.
 *
 * ROM:
 *   LDA #$00; STA $0680,X            ; clear draw counter
 *   LDA #$03; STA $01; LDA #$04; STA $02; JSR $F0CF  ; XY collision
 *   LDA $0110,X; BNE link_nonzero
 *   ; link==0:
 *     LDA $00; BEQ exit              ; no collision: exit
 *     LDA #$3E; STA $04E0,X          ; state = $3E
 *     INC $06A0,X                    ; anim++
 *     LDA #$00; STA $0620,X; STA $0600,X  ; clear xvel
 *     INC $0110,X; BNE exit          ; link++ (→1), exit
 *   ; link!=0:
 *     DEC $04E0,X; BNE exit          ; dec state; if nonzero: exit
 *     DEC $06A0,X; DEC $0110,X       ; dec anim, dec link
 *     JSR $EFEE                      ; face player
 *     LDA #$A2; STA $0620,X          ; (dead write -- immediately overwritten)
 *     LDA #$01; STA $0600,X          ; xvel_hi = 1
 *     LDA #$E6; STA $0620,X          ; xvel_lo = $E6
 *     LDA #$04; STA $0640,X          ; yvel_hi = 4
 *   exit: JSR $EEBA; RTS
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l988f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec, aidx;
    uint8_t *p_link, *p_state, *p_xvlo, *p_xvhi, *p_yvhi;

    if (frame == NULL || nmi == NULL) return false;

    /* Petit Kerog dispatched SECONDARY (L925B, X=16+slot): draw/anim are the
     * [32]-array entries at 16+slot, the phase link $0110,x is obj_dead_0120
     * (obj_link_0110 = $0100,x is the LE5EC-wiped strike latch), the timer
     * $04E0,x is obj_size_04f0, and the jump velocity $0620/$0600/$0640,x are
     * the physical obj_hitbox_* aliases (0x0D is in the physical-velocity list
     * so LEEBA reads them — matching the Kerog's seeded outward spread). */
    sec     = frame->obj_dispatch_secondary;
    aidx    = sec ? (uint8_t)(16u + slot)              : slot;
    p_link  = sec ? &frame->obj_dead_0120[slot]        : &frame->obj_link_0110[slot];
    p_state = sec ? &frame->obj_size_04f0[slot]        : &frame->obj_state_04e0[slot];
    p_xvlo  = sec ? &frame->obj_hitbox_x_ref_0630[slot]: &frame->obj_xvel_lo_0620[slot];
    p_xvhi  = sec ? &frame->obj_hitbox_mask_0610[slot] : &frame->obj_xvel_hi_0600[slot];
    p_yvhi  = sec ? &frame->obj_hitbox_x_cmp_0650[slot]: &frame->obj_yvel_hi_0640[slot];

    frame->obj_draw_0680[aidx] = 0u;
    mm2_xy_collision_lf0cf(frame, slot, 0x03u, 0x04u, frame->collision_bank_16k);

    if (*p_link == 0u) {
        if (frame->z00_col_result != 0u) {
            *p_state = 0x3Eu;
            frame->obj_anim_06a0[aidx]++;
            *p_xvlo = 0u;
            *p_xvhi = 0u;
            (*p_link)++;
        }
    } else {
        (*p_state)--;
        if (*p_state == 0u) {
            frame->obj_anim_06a0[aidx]--;
            (*p_link)--;
            mm2_facing_dist_lefee(frame, slot);
            /* $98CD: LDA #$A2; STA $0620,X -- dead write (overwritten below) */
            *p_xvhi = 0x01u;
            *p_xvlo = 0xE6u;
            *p_yvhi = 0x04u;
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L97F7 ($97F7, bank 14): wall-probe body shared by L9776.
 *
 * Entry: z08=probe_x_hi (x+/-$0C), z09=probe_x_page (with carry/borrow),
 *        z0A=obj_y_hi, z0B=0, z02=width ($0C phase0 / $04 phase1).
 * Probes twice (z0A, then z0A+z02) with mm2_wall_collision_lcbc3.
 * If probe1 hits: toggle facing bit (bit6 of obj_flags_0420[slot]).
 * If probe2 hits: skip toggle.
 * If neither hits: toggle facing bit.
 * Always ends with mm2_object_step_leeba.
 *
 * ROM (entered by JMP from L9776's facing-right path or fall-through from
 *      the facing-left path at $97EA):
 *   STA $09                          ; z09 = page±carry
 *   LDA $04A0,X; STA $0A             ; z0A = y_hi
 *   LDA #$00; STA $0B               ; z0B = 0
 *   JSR $CBC3; LDX $2B              ; probe1; restore slot
 *   LDA $00; AND #$01; BNE toggle   ; if probe1 hits: toggle
 *   CLC; LDA $0A; ADC $02; STA $0A  ; z0A += z02
 *   JSR $CBC3; LDX $2B              ; probe2; restore slot
 *   LDA $00; AND #$01; BNE exit     ; if probe2 hits: skip toggle
 *   toggle: LDA $0420,X; EOR #$40; STA $0420,X
 *   exit: JSR $EEBA; RTS
 * ---------------------------------------------------------------------------*/
static bool l97f7_wall_probe(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, uint8_t z08, uint8_t z09,
                              uint8_t z0A, uint8_t z02,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t hit1, hit2;

    hit1 = mm2_wall_collision_lcbc3(frame, z08, z09, z0A, 0u,
                                    frame->collision_bank_16k) & 0x01u;
    if (hit1 != 0u) {
        MM2_OFLAGS(frame, slot) ^= 0x40u;
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }
    z0A = (uint8_t)(z0A + z02);
    hit2 = mm2_wall_collision_lcbc3(frame, z08, z09, z0A, 0u,
                                    frame->collision_bank_16k) & 0x01u;
    if (hit2 == 0u) {
        MM2_OFLAGS(frame, slot) ^= 0x40u;
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L9776_t0A ($9776, bank 14): type-t0A secondary -- horizontal-wall bounce
 * with projectile spawn.
 *
 * Phase 0 (state==0):
 *   z02=$0C; cap obj_anim_06a0[s] at 1 (reset to 0 if >=2).
 *   If spawn_06c0[s] != $14: spawn type-$0B projectile (lda43 + lf160),
 *     set hp flags on new slot, y_hi+=8, xvel=(1,$47), screen_x=3, anim=3,
 *     state++.
 *   Then: movement probe.
 * Phase 1 (state!=0):
 *   z02=$04; if obj_anim_06a0[s] >= 5: cap to 3.
 *   Then: movement probe.
 * Movement probe:
 *   Facing right (bit6): z08=x_hi+$0C, z09=page+carry.
 *   Facing left:         z08=x_hi-$0C, z09=page-borrow.
 *   Call l97f7_wall_probe(z08, z09, y_hi, z02).
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l9776(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    uint8_t phase, z02, anim, x_hi, z08, z09;
    uint8_t new_slot;
    uint8_t  sec, aidx;
    uint8_t *p_phase, *p_spawn, *p_scrx, *p_yhi, *p_xhi, *p_xpg, *p_xvhi, *p_xvlo;

    if (frame == NULL || nmi == NULL) return false;

    /* Tanishi dispatched SECONDARY (L925B, X=16+slot): phase $04E0,x is
     * obj_size_04f0, anim $06A0,x is [16+slot], the spawn-timer $06C0,x and
     * screen-X $06E0,x are the secondary halves obj_06d0/obj_06f0, the position
     * $0460/$0440/$04A0,x are the pool-B bytes, and the drive velocity
     * $0600/$0620,x are the physical obj_hitbox_* aliases (0x0A is in the
     * physical-velocity list so LEEBA reads them).  Reading pool-A meant the
     * wall probe tested a primary slot's X, so the edge test flip-flopped the
     * facing bit every frame and the enemy jittered in place instead of driving
     * across its platform. */
    sec     = frame->obj_dispatch_secondary;
    aidx    = sec ? (uint8_t)(16u + slot)          : slot;
    p_phase = sec ? &frame->obj_size_04f0[slot]    : &frame->obj_state_04e0[slot];
    p_spawn = sec ? &frame->obj_06d0[slot]         : &frame->obj_spawn_06c0[slot];
    p_scrx  = sec ? &frame->obj_06f0[slot]         : &frame->obj_screen_x_06e0[slot];
    p_yhi   = sec ? &frame->obj_2_y_hi_04b0[slot]  : &frame->obj_y_hi_04a0[slot];
    p_xhi   = sec ? &frame->obj_2_x_hi_0470[slot]  : &frame->obj_x_hi_0460[slot];
    p_xpg   = sec ? &frame->obj_2_x_page_0450[slot]: &frame->obj_x_page_0440[slot];
    p_xvhi  = sec ? &frame->obj_hitbox_mask_0610[slot]  : &frame->obj_xvel_hi_0600[slot];
    p_xvlo  = sec ? &frame->obj_hitbox_x_ref_0630[slot] : &frame->obj_xvel_lo_0620[slot];

    phase = *p_phase;
    if (phase == 0u) {
        z02 = 0x0Cu;
        anim = frame->obj_anim_06a0[aidx];
        if (anim >= 2u) {
            frame->obj_anim_06a0[aidx] = 0u;
        }
        if (*p_spawn != 0x14u) {
            /* Spawn type-$0B and set up state */
            new_slot = lda43_find_free_slot(frame);
            if (new_slot != 0xFFu) {
                mm2_spawn_projectile_lf160(frame, nmi, 0x0Bu, new_slot, cbs);
                frame->obj_hp_0430[new_slot] =
                    (uint8_t)((frame->obj_hp_0430[new_slot] | 0x04u) ^ 0x40u);
            }
            *p_yhi = (uint8_t)(*p_yhi + 0x08u);
            *p_xvhi = 0x01u;
            *p_xvlo = 0x47u;
            *p_scrx = 0x03u;
            frame->obj_anim_06a0[aidx] = 0x03u;
            (*p_phase)++;
        }
    } else {
        z02 = 0x04u;
        anim = frame->obj_anim_06a0[aidx];
        if (anim >= 5u) {
            frame->obj_anim_06a0[aidx] = 0x03u;
        }
    }

    /* Movement: probe for wall in direction of motion */
    x_hi = *p_xhi;
    if (MM2_OFLAGS(frame, slot) & 0x40u) {
        /* facing right: CLC; ADC #$0C with carry into page */
        z08 = (uint8_t)(x_hi + 0x0Cu);
        z09 = (uint8_t)(*p_xpg + (z08 < x_hi ? 1u : 0u));
    } else {
        /* facing left: SEC; SBC #$0C with borrow into page */
        z08 = (uint8_t)(x_hi - 0x0Cu);
        z09 = (uint8_t)(*p_xpg - (z08 > x_hi ? 1u : 0u));
    }
    return l97f7_wall_probe(frame, nmi, slot, z08, z09,
                            *p_yhi, z02, cbs);
}

/* ---------------------------------------------------------------------------
 * L96E5_t08 ($96E5, bank 14): type-t08 secondary -- Y-wall-bounce projectile.
 *
 * State machine (obj_state_04e0[s] = phase):
 *   Phase 0: set hitbox (z01=$0B, z02=$08); call LF02C (Y-collision).
 *     No collision (z00==0): exit via LEEBA.
 *     Collision: phase=1, yvel=($76,$03), flags|=0x04, call LEFEE.
 *       LEFEE dist!=0: exit via LEEBA.
 *       LEFEE dist==0: immediately do phase-1 collision (yvel=(0,2), phase=2),
 *                      exit via LEEBA.
 *   Phase 1: call LF02C. No collision: exit. Collision: yvel=(0,2), phase=2.
 *   Phase 2: call LF02C. No collision: exit. Collision: yvel=($C0,$FF),
 *     xvel=(0,$A3), phase=3, flags&=~0x04.
 *   Phase 3: call LF02C. Collision (z00!=0): exit (stay in phase 3).
 *     No collision: phase=0, xvel=0, flags|=0x04.
 *   All paths: exit via mm2_object_step_leeba.
 *
 * Note: LDA #$0C at $9752 is a dead load (immediately overwritten by LDA $00).
 * ---------------------------------------------------------------------------*/
bool mm2_object_handler_l96e5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs)
{
    uint8_t  phase, col;
    uint8_t *p_state;

    if (frame == NULL || nmi == NULL) return false;

    /* type $08 (Claw) dispatched SECONDARY (L925B): phase=obj_size_04f0,
     * velocity via v_* accessors (physical — LD77C seeds its drop velocity
     * there and LEEBA integrates it). */
    p_state = frame->obj_dispatch_secondary ? &frame->obj_size_04f0[slot]
                                            : &frame->obj_state_04e0[slot];

    mm2_y_collision_lf02c(frame, slot, 0x0Bu, 0x08u, frame->collision_bank_16k);

    phase = *p_state;

    if (phase == 0u) {
        col = frame->z00_col_result;
        if (col == 0u) {
            return mm2_object_step_leeba(frame, nmi, slot, cbs);
        }
        /* Collision in phase 0: advance to phase 1 */
        (*p_state)++;
        *v_ylo(frame, slot) = 0x76u;
        *v_yhi(frame, slot) = 0x03u;
        MM2_OFLAGS(frame, slot) |= 0x04u;
        if (mm2_facing_dist_lefee(frame, slot) != 0u) {
            return mm2_object_step_leeba(frame, nmi, slot, cbs);
        }
        /* dist==0: ROM falls through into phase-handler with A=0.
         * CMP #$03 (0!=3), LDA z00 (non-zero), LDA phase (1), CMP #$02 (NE):
         * executes phase-1 collision immediately. */
        *v_ylo(frame, slot) = 0x00u;
        *v_yhi(frame, slot) = 0x02u;
        (*p_state)++;   /* phase -> 2 */
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    if (phase == 3u) {
        /* Phase 3: if still colliding, stay; else reset */
        col = frame->z00_col_result;
        if (col != 0u) {
            return mm2_object_step_leeba(frame, nmi, slot, cbs);
        }
        *p_state = 0u;
        *v_xlo(frame, slot) = 0u;
        *v_xhi(frame, slot) = 0u;
        MM2_OFLAGS(frame, slot) |= 0x04u;
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    /* Phase 1 or 2 */
    col = frame->z00_col_result;
    if (col == 0u) {
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }
    if (phase == 2u) {
        *v_ylo(frame, slot) = 0xC0u;
        *v_yhi(frame, slot) = 0xFFu;
        *v_xhi(frame, slot) = 0u;
        *v_xlo(frame, slot) = 0xA3u;
        (*p_state)++;   /* phase -> 3 */
        MM2_OFLAGS(frame, slot) &= 0xFBu; /* clear bit2 */
    } else {
        /* phase 1 */
        *v_ylo(frame, slot) = 0u;
        *v_yhi(frame, slot) = 2u;
        (*p_state)++;   /* phase -> 2 */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* L982B ($982B, bank 14): types t0B/t0E/t18/etc. — delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type0b_update_l982b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LB720 ($B720, bank 14): type-$5B handler — Bubble Man's thrown enemy bubble.
 * A buoyant projectile: LEEEF integrates its physical velocity + applies gravity
 * ($1E water grav → Yvel −$1F/frame) so it lobs.  On bumping the ceiling while
 * rising it reverses to a fixed downward Yvel; a side-wall hit pops it.
 * $5B is physical-velocity-listed, so its velocity lives in the obj_hitbox_*
 * aliases ($0640,x=obj_hitbox_x_cmp_0650, $0660,x=obj_hitbox_y_cmp_0670).
 * ROM:
 *   lda $0640,x; php                    ; save Yvel sign (bit7=rising)
 *   lda #$07; sta $00; lda #$08; sta $02; jsr LF0CF
 *   plp; bpl LB740                      ; moving down → no ceiling reverse
 *   lda $00; beq LB740                  ; no Y collision → skip
 *   lda #$03; sta $0640,x; lda #$76; sta $0660,x   ; reverse to Yvel $0376 (down)
 * LB740:
 *   lda $03; beq LB747; lsr $0420,x     ; X-wall hit → deactivate
 * LB747: jsr LEEBA; rts */
static bool mm2_type5b_update_lb720(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t yvel_hi;
    if (frame == NULL || nmi == NULL) { return false; }

    yvel_hi = frame->obj_hitbox_x_cmp_0650[slot];   /* lda $0640,x; php */

    /* jsr LF0CF (X+Y tile collision; sets z00_col_result / z03_xcol_result).
     * LB724-B72A store $00 and $02 but NEVER $01, and $01 is LF0CF's X-probe
     * half-width (`adc $01` / `sbc $01` at LF0E4/LF0F4) -- so the probe runs on
     * whatever the last writer of that shared scratch byte left there.  This is
     * a genuine ROM ZP leak, not an oversight to paper over: measured on
     * fullPlay2 f83714-83715 the two live bubbles read DIFFERENT offsets in the
     * same frame -- slot 09 reads $09 (staged by the boss wall-check at
     * $878A-$878C) and slot 0D reads $00 (left by slot 09's own LE55A contact
     * check at $E55E).  A fixed 0x07 probed 7px wider than the ROM for slot 0D,
     * found a side wall the ROM never saw, and popped the bubble 9 frames
     * early. */
    mm2_xy_collision_lf0cf(frame, slot, frame->z01_hit_flag, 0x08u,
                           frame->collision_bank_16k);

    /* plp; bpl / lda $00; beq — reverse only when rising into a ceiling. */
    if ((yvel_hi & 0x80u) != 0u && frame->z00_col_result != 0u) {
        frame->obj_hitbox_x_cmp_0650[slot] = 0x03u;   /* Yvel-hi = $03 */
        frame->obj_hitbox_y_cmp_0670[slot] = 0x76u;   /* Yvel-lo = $76 */
    }

    /* lda $03; beq LB747; lsr $0420,x — pop on a side-wall hit. */
    if (frame->z03_xcol_result != 0u) {
        MM2_OFLAGS(frame, slot) = (uint8_t)(MM2_OFLAGS(frame, slot) >> 1);
    }

    return mm2_object_step_leeba(frame, nmi, slot, cbs);   /* jsr LEEBA */
}

/* LB818 ($B818, bank 14): type-$62 handler (Wood Man leaf).
 * The state byte selects behaviour (ROM `lda $04E0,x` with X=16+slot -> the
 * port's obj_size_04f0[slot]):
 *   0  = shield-forming leaf: clear its draw slot and run LEEBA.  LD77C/LA359
 *        already seeded an outward launch velocity, so it flies off-screen and
 *        LEEEF culls it (this is how the shield leaves despawn).
 *   !=0 = falling-fan leaf: on the first active frame (anim|draw == 0) flip the
 *        facing bit and latch an upward launch velocity (Yvel = $FE00); every
 *        frame add gravity (Yvel += $0020); then run LEEBA.
 * Velocity fields ($0640,x/$0660,x, X=16+slot) map to the port's SHARED
 * obj_yvel_hi_0640/obj_yvel_lo_0660 arrays that LEEEF integrates.
 * ROM:
 *   lda $04E0,x; bne LB826
 *   lda #$00; sta $0680,x; jmp LEEBA
 * LB826:
 *   lda $06A0,x; ora $0680,x; bne LB840
 *   lda $0430,x; eor #$40; sta $0430,x
 *   lda #$FE; sta $0640,x; lda #$00; sta $0660,x
 * LB840:
 *   clc; lda $0660,x; adc #$20; sta $0660,x
 *   lda $0640,x; adc #$00; sta $0640,x; jmp LEEBA */
static bool mm2_type62_leaf_update_lb818(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                          uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL) { return false; }

    if (frame->obj_size_04f0[slot] == 0u) {           /* lda $04E0,x; bne LB826 */
        frame->obj_draw_0680[16u + slot] = 0u;        /* lda #$00; sta $0680,x */
        return mm2_object_step_leeba(frame, nmi, slot, cbs);   /* jmp LEEBA */
    }

    /* LB826: first active frame latches the downward launch velocity. */
    if ((frame->obj_anim_06a0[16u + slot] |
         frame->obj_draw_0680[16u + slot]) == 0u) {   /* ora; bne LB840 */
        frame->obj_hp_0430[slot] ^= 0x40u;            /* eor #$40 (flip facing) */
        *v_yhi(frame, slot) = 0xFEu;                  /* lda #$FE; sta $0640,x */
        *v_ylo(frame, slot) = 0x00u;                  /* lda #$00; sta $0660,x */
    }

    /* LB840: gravity — Yvel += $0020 (16-bit). */
    {
        uint16_t yv = (uint16_t)(((uint16_t)(*v_yhi(frame, slot)) << 8)
                                 | *v_ylo(frame, slot));
        yv = (uint16_t)(yv + 0x0020u);
        *v_ylo(frame, slot) = (uint8_t)yv;
        *v_yhi(frame, slot) = (uint8_t)(yv >> 8);
    }

    return mm2_object_step_leeba(frame, nmi, slot, cbs);       /* jmp LEEBA */
}

/* L9A65 ($9A65, bank 14): type-$11 handler — write 3 death sprites, mark slot
 * dead, deactivate.
 * ROM: ldy #$02 / jsr L998D / lda #$FF / sta $0120,x / lsr $0420,x / rts */
void mm2_type11_update_l9a65(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot)
{
    if (frame == NULL) return;
    l998d_sprite_write(frame, nmi, 2u);        /* ldy #$02 / jsr L998D */
    frame->obj_dead_0120[slot]  = 0xFFu;       /* lda #$FF / sta $0120,x */
    MM2_OFLAGS(frame, slot) >>= 1;         /* lsr $0420,x */
}

/* LA104 ($A104, bank 14): decrement obj_xvel_lo for slot.
 * ROM: dec $0620,x / rts */
void mm2_xvel_lo_dec_la104(MM2FrameState *frame, uint8_t slot)
{
    if (frame == NULL) return;
    (*v_xlo(frame, slot))--;                   /* dec $0620,x */
}

/* LA3E9 ($A3E9, bank 14): delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type_leeba_la3e9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LAB30 ($AB30, bank 14): delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type_leeba_lab30(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA47E_t20 ($A47E, bank 14): type-$20 — kill all type-$1E secondaries + self.
 * ROM: lda #$1E / sta $00 / jmp L9652 */
void mm2_type20_update_la47e(MM2FrameState *frame, uint8_t slot)
{
    if (frame == NULL) return;
    l9652_kill_all_type(frame, slot, 0x1Eu);   /* jmp L9652 with type=$1E */
}

/* LAC8F_t39 ($AC8F, bank 14): type-$39 — kill all type-$37 secondaries + self.
 * ROM: lda #$37 / sta $00 / jmp L9652 */
void mm2_type39_update_lac8f(MM2FrameState *frame, uint8_t slot)
{
    if (frame == NULL) return;
    l9652_kill_all_type(frame, slot, 0x37u);   /* jmp L9652 with type=$37 */
}

/* LA154_t1B ($A154, bank 14): type-$1B — add $0040 to 16-bit Y velocity, then
 * delegate to LEEBA.
 * ROM: clc / lda $0660,x / adc #$40 / sta $0660,x /
 *      lda $0640,x / adc #$00 / sta $0640,x / jsr LEEBA / rts */
bool mm2_type1b_update_la154(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    int sec;
    uint8_t *p_yvel_hi, *p_yvel_lo;
    uint16_t yvel;
    if (frame == NULL || nmi == NULL) return false;
    /* Secondary dispatch (X=16+slot): $0640/$0660,X are the physical velocity
     * aliases obj_hitbox_x_cmp_0650 / obj_hitbox_y_cmp_0670 (type $1B is in
     * s_secondary_velocity_physical, so LEEBA->LEEEF integrates these). */
    sec = frame->obj_dispatch_secondary != 0;
    p_yvel_hi = sec ? &frame->obj_hitbox_x_cmp_0650[slot] : &frame->obj_yvel_hi_0640[slot];
    p_yvel_lo = sec ? &frame->obj_hitbox_y_cmp_0670[slot] : &frame->obj_yvel_lo_0660[slot];
    yvel  = (uint16_t)*p_yvel_lo | ((uint16_t)*p_yvel_hi << 8u);
    yvel += 0x0040u;
    *p_yvel_lo = (uint8_t)(yvel & 0xFFu);
    *p_yvel_hi = (uint8_t)(yvel >> 8u);
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA136_t1A ($A136, bank 14): type-$1A — init state/$1E on first call; clear
 * draw if anim==0; dec state; LEFB3 step.
 * ROM: lda $04E0,x / bne LA145 / lda #$6E / STA $04E0,x [.byte $9D trick] /
 *      lda #$01 / sta $06A0,x /
 *      LA145: lda $06A0,x / bne LA14D / sta $0680,x /
 *      LA14D: dec $04E0,x / jsr LEFB3 / rts */
bool mm2_type1a_update_la136(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    int sec;
    uint8_t *p_state, ai;
    if (frame == NULL || nmi == NULL) return false;
    /* Secondary dispatch (X=16+slot): $04E0,X→obj_size_04f0; $06A0/$0680,X→[16+slot]. */
    sec = frame->obj_dispatch_secondary != 0;
    p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];
    ai = sec ? (uint8_t)(16u + slot) : slot;
    if (*p_state == 0u) {
        *p_state = 0x6Eu;                       /* lda #$6E / STA $04E0,x */
        frame->obj_anim_06a0[ai]  = 1u;         /* lda #$01 / sta $06A0,x */
    }
    /* LA145: */
    if (frame->obj_anim_06a0[ai] == 0u) {
        frame->obj_draw_0680[ai] = 0u;          /* lda $06A0,x (==0) / sta $0680,x */
    }
    (*p_state)--;                               /* dec $04E0,x */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* LA4A6_t22 ($A4A6, bank 14): type-$22 — aim velocity toward player on state-0
 * tick; dec state; LEEBA step.
 * ROM: lda $04E0,x / bne LA4BB /
 *      lda #$00 / sta $09 / lda #$42 / sta L0008 / jsr LF197 /
 *      lda #$10 / sta $04E0,x /
 *      LA4BB: dec $04E0,x / jsr LEEBA / rts */
bool mm2_type22_update_la4a6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *state;

    if (frame == NULL || nmi == NULL) return false;
    state = frame->obj_dispatch_secondary ? frame->obj_size_04f0
                                          : frame->obj_state_04e0;
    if (state[slot] == 0u) {
        mm2_aim_velocity_lf197(frame, slot, 0x42u, 0x00u);  /* lda #$42/$00 / jsr LF197 */
        state[slot] = 0x10u;                                /* lda #$10 / sta $04E0,x */
    }
    state[slot]--;                               /* dec $04E0,x */
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA485_t21 ($A485, bank 14): type-$21 — spawn type-$22 secondary (up to 3)
 * on state-0 tick; dec state; LEFB3 step.
 * ROM: lda $04E0,x / bne LA49F /
 *      lda #$03 / sta $01 / lda #$22 / jsr L96CF (count≥3 → bcs LA49A) /
 *      lda #$22 / jsr LF159 /
 *      LA49A: lda #$DA / sta $04E0,x /
 *      LA49F: dec $04E0,x / jsr LEFB3 / rts */
bool mm2_type21_update_la485(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *state;

    if (frame == NULL || nmi == NULL) return false;
    state = frame->obj_dispatch_secondary ? frame->obj_size_04f0
                                          : frame->obj_state_04e0;
    if (state[slot] == 0u) {
        if (!l96cf_count_active(frame, 0x22u, 3u)) {       /* bcs LA49A: skip if ≥3 */
            (void)mm2_spawn_obj_lf159(frame, nmi, 0x22u, cbs); /* lda #$22 / jsr LF159 */
        }
        state[slot] = 0xDAu;                               /* lda #$DA / sta $04E0,x */
    }
    state[slot]--;                               /* dec $04E0,x */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* LAB44 ($AB44, bank 14): Y-collision bounce handler; LEEBA step.
 * ROM: if state==0 and y_hi≥$80: inc state, yvel_hi=3.
 *      Y-collision probe (z01=8, z02=$10).
 *      If collision: yvel_hi=$FF, xvel_hi=1, yvel_lo=0, xvel_lo=0.
 *      If anim==5: reset anim to 3.
 *      jsr LEEBA / rts */
bool mm2_bounce_step_lab44(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;
    if (frame->obj_state_04e0[slot] == 0u) {
        if (frame->obj_y_hi_04a0[slot] >= 0x80u) {        /* cmp #$80 / bcc LAB79 */
            frame->obj_state_04e0[slot]++;                  /* inc $04E0,x */
            *v_yhi(frame, slot) = 3u;                     /* lda #$03 / sta $0640,x */
        }
    }
    /* LAB58: y-collision probe */
    mm2_y_collision_lf02c(frame, slot, 8u, 0x10u, frame->collision_bank_16k);
    if (frame->z00_col_result != 0u) {                     /* beq LAB79 */
        *v_yhi(frame, slot) = 0xFFu;                  /* lda #$FF / sta $0640,x */
        *v_xhi(frame, slot) = 1u;                     /* lda #$01 / sta $0600,x */
        *v_ylo(frame, slot) = 0u;                     /* lda #$00 / sta $0660,x */
        *v_xlo(frame, slot) = 0u;                     /* sta $0620,x */
    }
    /* LAB79: anim clamp */
    if (frame->obj_anim_06a0[slot] == 5u) {               /* cmp #$05 / bne LAB85 */
        frame->obj_anim_06a0[slot] = 3u;                  /* lda #$03 / sta $06A0,x */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA541 ($A541, bank 14): dec state; LEFB3 step; on kill spawn type-$28 if no
 * active type-$23 secondary.
 * ROM: dec $04E0,x /
 *      LA544: jsr LEFB3 / bcc LA555 (alive→exit) /
 *      lda #$23 / jsr LF010 / bcc LA555 (found type-$23→exit) /
 *      lda #$28 / jsr LF159 / LA555: rts */
void mm2_dec_step_la541(MM2FrameState *frame, MM2ResetNmiState *nmi,
                         uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return;
    frame->obj_state_04e0[slot]--;              /* dec $04E0,x */
    if (!mm2_object_step_lefb3(frame, nmi, slot, cbs)) return;  /* bcc LA555 */
    /* killed: check for existing type-$23 secondary */
    if (mm2_find_active_secondary_lf010(frame, 0x23u) != 0xFFu) return; /* bcc LA555 */
    (void)mm2_spawn_obj_lf159(frame, nmi, 0x28u, cbs);   /* lda #$28 / jsr LF159 */
}

/* LA6F1_t2A ($A6F1, bank 14): type-$2A — LEEBA step; on kill clear secondary
 * object velocities and link.
 * ROM: jsr LEEBA / bcc LA70C /
 *      ldy $0110,x / cpy #$FF / beq LA70C /
 *      lda #$00 / sta $0600,y / lda #$A3 / sta $0620,y /
 *      lda #$FF / sta $0110,y / LA70C: rts */
bool mm2_type2a_update_la6f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t link;
    if (frame == NULL || nmi == NULL) return false;
    if (!mm2_object_step_leeba(frame, nmi, slot, cbs)) return false; /* bcc LA70C */
    link = frame->obj_dead_0120[slot];         /* ldy $0110,x (secondary) */
    if (link == 0xFFu) return true;            /* cpy #$FF / beq LA70C */
    /* $A645 stores the body's ROM INDEX here (`lda $2B`, and $2B is 16+slot
     * under the L925B secondary dispatch), so Y is 16+bodyslot and $0600,y /
     * $0620,y / $0110,y alias the body's pool-B bytes
     * obj_hitbox_mask_0610 / obj_hitbox_x_ref_0630 / obj_dead_0120 -- type $29
     * is in the physical list and reads the first two as velocity.  Undo the
     * bias to get the C slot. */
    if (link >= 16u) { link = (uint8_t)(link - 16u); }
    frame->obj_hitbox_mask_0610[link]  = 0u;   /* lda #$00 / sta $0600,y */
    frame->obj_hitbox_x_ref_0630[link] = 0xA3u; /* lda #$A3 / sta $0620,y */
    frame->obj_dead_0120[link]    = 0xFFu;     /* lda #$FF / sta $0110,y */
    return true;
}

/* LA70D_t2B ($A70D, bank 14): type-$2B — spawn type-$2C secondary (up to 2)
 * on state-0 tick; set state=$7D; dec state; LEFB3 step.
 * ROM: lda $04E0,x / bne LA727 /
 *      lda #$02 / sta $01 / lda #$2C / jsr L96CF (bcs LA722) /
 *      lda #$2C / jsr LF159 /
 *      LA722: lda #$7D / sta $04E0,x /
 *      LA727: dec $04E0,x / jsr LEFB3 / rts */
bool mm2_type2b_update_la70d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;
    if (frame->obj_size_04f0[slot] == 0u) {
        if (!l96cf_count_active(frame, 0x2Cu, 2u)) {       /* bcs LA722: skip if ≥2 */
            (void)mm2_spawn_obj_lf159(frame, nmi, 0x2Cu, cbs);
        }
        frame->obj_size_04f0[slot] = 0x7Du;    /* lda #$7D / sta $04E0,x (secondary) */
    }
    frame->obj_size_04f0[slot]--;               /* dec $04E0,x (secondary) */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* LA7D3_t2F / LA7D7_t2D_t2E ($A7D3/$A7D7, bank 14): shared LEFAF step setup */
bool mm2_type2f_or_2d2e_update_la7d3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      uint8_t slot, uint8_t state_04e0,
                                      const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;

    /* ROM LA7D3/LA7D7 (secondary-dispatched, X = 16 + slot): `sta $04E0,x` then
     * `$0640,x = $0460,x & $0600,x` and `$0660,x = $04A0,x & $0620,x` resolve to
     * the SECONDARY hitbox aliases, positioning this block's SOLID collision box
     * each frame ($04E0,x->obj_size_04f0 = hitbox size 1/8; $0460/$0600/$0640,x
     * ->obj_2_x_hi/obj_hitbox_mask/obj_hitbox_x_cmp; $04A0/$0620/$0660,x->
     * obj_2_y_hi/obj_hitbox_x_ref/obj_hitbox_y_cmp).  Writing the primary
     * obj_state_04e0/obj_yvel_* arrays left xcmp/ycmp/size = 0, so LCB8C/LCBA2
     * never made the block solid to the player (walk-through). */
    frame->obj_size_04f0[slot] = state_04e0;
    frame->obj_hitbox_x_cmp_0650[slot] =
        (uint8_t)(frame->obj_2_x_hi_0470[slot] & frame->obj_hitbox_mask_0610[slot]);
    frame->obj_hitbox_y_cmp_0670[slot] =
        (uint8_t)(frame->obj_2_y_hi_04b0[slot] & frame->obj_hitbox_x_ref_0630[slot]);

    /* LEFAF sets z4e=1 then flows into LEFB3: on cull it restores the $0140
     * scroll-spawn gate (obj_0130/LD7CC path) so these solid blocks respawn
     * when they scroll back on-screen — required for the boss-corridor gate
     * blocks (flashman) that stop the player. */
    return mm2_object_step_lefaf(frame, nmi, slot, cbs);
}

/* L9A43_t10 ($9A43, bank 14): type-$10 timer/anim tick with LEFAF step */
bool mm2_type10_update_l9a43(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec, aidx;
    uint8_t *p_state;
    if (frame == NULL || nmi == NULL) return false;

    /* type $10 dispatched SECONDARY (L925B): ROM $04E0,x=obj_size_04f0,
     * $06A0/$0680,x=[16+slot]. Reading pool-A froze the state counter so the
     * Anko body segment never animated/advanced. */
    sec     = frame->obj_dispatch_secondary;
    aidx    = sec ? (uint8_t)(16u + slot) : slot;
    p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];

    if (*p_state == 0u) {
        frame->obj_anim_06a0[aidx] = 0x01u;
        *p_state = 0x70u;
    }

    if (frame->obj_anim_06a0[aidx] >= 0x04u) {
        frame->obj_draw_0680[aidx] = 0u;
    }

    (*p_state)--;

    /* L9A61: `jsr LEFAF` -- NOT LEFB3.  LEFAF sets z4e=1, so when this object
     * is culled by the scroll, LEF8F clears the obj_0130 (LD7CC) registry and
     * restores the $0140 gate instead of clearing obj_0100 (LD753).  Through
     * LEFB3 the $0130 entry survived the cull, and the next LD658 z4D pass
     * found its own dedup scan already holding this id -- so the object never
     * respawned on scroll-back.  Measured on fullPlay2: the ROM culls sec slot
     * 7 at f77025 (`$0137=FF pc=EFA3`) and re-spawns the same type-$10 object
     * into slot $0B at f77035; the port culled it and then skipped the
     * respawn, leaving the object absent for the rest of the room. */
    return mm2_object_step_lefaf(frame, nmi, slot, cbs);
}

/* LAB89_t36 ($AB89, bank 14): type-$36 branch/dispatch setup + LEFB3 step */
bool mm2_type36_update_lab89(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) return false;

    /* Port (WIDE SPAWN): the 16-bit X, so one in a wing is not aliased. */
    if (frame->port_wide_spawn != 0u
            ? (long)frame->z2d_player_rel_x < (((long)(frame->obj_2_x_page_0450[slot]) * 256L + (long)(frame->obj_2_x_hi_0470[slot])) - ((long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo))
            : frame->z2d_player_rel_x < frame->z2e_obj_rel_x) {
        frame->z40_dispatch_flag = 0x01u;
        frame->zaf_dispatch_aux = 0x00u;
        frame->z4f_dispatch_lo = 0xA3u;
        frame->z50_dispatch_hi = 0x00u;
    }

    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* LA7F2_t30 ($A7F2, bank 14): type-$30 state machine — Metal Man stage "press"
 * (spiked block that drops from a chain when the player is near, then rises).
 * Dispatched SECONDARY (L925B): link ($0110,x)→obj_dead_0120, state
 * ($04E0,x)→obj_size_04f0, Yvel ($0640/$0660,x)→physical
 * obj_hitbox_x_cmp_0650/obj_hitbox_y_cmp_0670. Type $30 is in
 * s_type_uses_physical_velocity so LEEBA/LEFB3 move it by the physical Yvel. */
bool mm2_type30_update_la7f2(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t *p_link, *p_state, *p_yvhi, *p_yvlo;
    if (frame == NULL || nmi == NULL) return false;

    if (frame->obj_dispatch_secondary) {
        p_link  = &frame->obj_dead_0120[slot];
        p_state = &frame->obj_size_04f0[slot];
        p_yvhi  = &frame->obj_hitbox_x_cmp_0650[slot];
        p_yvlo  = &frame->obj_hitbox_y_cmp_0670[slot];
    } else {
        p_link  = &frame->obj_link_0110[slot];
        p_state = &frame->obj_state_04e0[slot];
        p_yvhi  = &frame->obj_yvel_hi_0640[slot];
        p_yvlo  = &frame->obj_yvel_lo_0660[slot];
    }

    if (*p_link == 0u) {
        uint8_t dist = mm2_facing_dist_lefee(frame, slot);
        if (dist < 0x28u) {
            MM2_OFLAGS(frame, slot) = 0x87u;
            *p_yvhi = 0xFFu;
            *p_yvlo = 0xC0u;
            (*p_link)++;
        }
        return mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }

    mm2_y_collision_lf02c(frame, slot, 8u, 8u, frame->collision_bank_16k);

    if (*p_link < 2u) {
        if (frame->z00_col_result != 0u) {
            uint8_t spawned;
            mm2_track_queue_push_lc051(frame, 0x21u);
            *p_state = 0x2Bu;
            (*p_link)++;

            spawned = mm2_spawn_obj_lf159(frame, nmi, 0x52u, cbs);
            if (spawned != 0xFFu) {
                frame->obj_2_y_hi_04b0[spawned] = (uint8_t)(frame->obj_2_y_hi_04b0[spawned] - 0x28u);
                frame->obj_size_04f0[spawned] = 0x2Bu;
            }
        }
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    if (*p_state != 0u) {
        (*p_state)--;
        if (*p_state == 0u) {
            *p_yvhi = 0u;
            *p_yvlo = 0x62u;
            MM2_OFLAGS(frame, slot) = 0x83u;
        }
    } else if (frame->z00_col_result != 0u) {
        *p_yvlo = 0u;
        *p_link = 0u;
    }

    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA9C3_t32 ($A9C3, bank 14): type-$32 — follow linked slot or deactivate.
 * ROM: ldy $04E0,x / lda $0420,y / bpl LA9CF /
 *      and #$08 / beq LA9D3 /
 *      LA9CF: lsr $0420,x / rts /
 *      LA9D3: lda $0460,y / sta $0460,x / lda $0440,y / sta $0440,x /
 *             clc / lda $04A0,y / adc #$08 / sta $04A0,x /
 *             jsr LEFB3 / rts */
bool mm2_type32_update_la9c3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t y, yflags;
    uint8_t sec;
    if (frame == NULL || nmi == NULL) return false;
    /* Blocky follower body — dispatched SECONDARY (L925B).  The parent slot
     * index is stored in this object's pool-B state (ROM $04E0,x =
     * obj_size_04f0[slot]), and the parent's flags/position live in the pool-B
     * arrays.  Reading pool-A obj_state_04e0 pointed at the wrong (primary)
     * slot, so the follower never saw its parent die and lingered on the floor
     * damaging the player. */
    sec = frame->obj_dispatch_secondary;
    if (sec) {
        y      = frame->obj_size_04f0[slot];    /* ldy $04E0,x — parent ROM index */
        /* LA8F4 stores the parent's PHYSICAL index (16+slot); $0420,y then
         * aliases the parent's pool-B flags.  Undo the bias for the C slot. */
        if (y >= 16u) { y = (uint8_t)(y - 16u); }
        yflags = MM2_OFLAGS(frame, y);          /* lda $0420,y (pool-B flags) */
        if ((yflags & 0x80u) == 0u || (yflags & 0x08u) != 0u) {
            MM2_OFLAGS(frame, slot) >>= 1;      /* lsr $0420,x */
            return true;
        }
        frame->obj_2_x_hi_0470[slot]   = frame->obj_2_x_hi_0470[y];
        frame->obj_2_x_page_0450[slot] = frame->obj_2_x_page_0450[y];
        frame->obj_2_y_hi_04b0[slot]   = (uint8_t)(frame->obj_2_y_hi_04b0[y] + 8u);
        return mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }
    y      = frame->obj_state_04e0[slot];       /* ldy $04E0,x — y = parent slot index */
    yflags = MM2_OFLAGS(frame, y);          /* lda $0420,y */
    if ((yflags & 0x80u) == 0u || (yflags & 0x08u) != 0u) {
        /* bpl LA9CF (bit7=0) or bit3≠0: deactivate */
        MM2_OFLAGS(frame, slot) >>= 1;     /* lsr $0420,x */
        return true;
    }
    /* bit7=1 and bit3=0: copy parent position + 8 */
    frame->obj_x_hi_0460[slot]    = frame->obj_x_hi_0460[y];    /* lda $0460,y / sta $0460,x */
    frame->obj_x_page_0440[slot]  = frame->obj_x_page_0440[y];  /* lda $0440,y / sta $0440,x */
    frame->obj_y_hi_04a0[slot]    = (uint8_t)(frame->obj_y_hi_04a0[y] + 8u); /* adc #$08 */
    return mm2_object_step_lefb3(frame, nmi, slot, cbs);
}

/* LAD30_t3C ($AD30, bank 14): type-$3C — aim velocity at player when link==0
 * and state reaches 0; then LEEBA step.
 * ROM: lda $0110,x / bne LAD48 / dec $04E0,x / bne LAD48 /
 *      lda #$47 / sta L0008 / lda #$01 / sta $09 / jsr LF197 /
 *      inc $0110,x / LAD48: jsr LEEBA / rts */
bool mm2_type3c_update_lad30(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec;
    uint8_t *p_link, *p_state;

    if (frame == NULL || nmi == NULL) return false;

    /* Secondary dispatch (L925B, X=16+slot): $0110,x → obj_dead_0120 and
     * $04E0,x → obj_size_04f0 (the burst LACB6 seeds obj_size_04f0). */
    sec     = frame->obj_dispatch_secondary;
    p_link  = sec ? &frame->obj_dead_0120[slot] : &frame->obj_link_0110[slot];
    p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];

    if (*p_link == 0u) {
        (*p_state)--;
        if (*p_state == 0u) {
            mm2_aim_velocity_lf197(frame, slot, 0x47u, 0x01u); /* lda #$47/$01 / jsr LF197 */
            (*p_link)++;       /* inc $0110,x */
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LAD4C_t3D ($AD4C, bank 14): type-$3D — shadow/child: follow type-$3E parent;
 * spawn type-$3F when state reaches $9D; LEEBA step or deactivate.
 * ROM: ldy $0110,x / lda $0420,y / bpl LAD9F / lda $0400,y / cmp #$3E /
 *      bne LAD9F / [copy pos from y, dec $14] / jsr LEFEE / inc $04E0,x /
 *      cmp #$9D: spawn $3F, reset anim/draw/state / anim-clamp 2→0 /
 *      jsr LEEBA / rts / LAD9F: lsr $0420,x / rts */
bool mm2_type3d_update_lad4c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t link;
    /* Dual-pool remap (L92F0 dispatches this handler for the secondary set,
     * hardware X = 16+slot).  ROM $01xx/$04xx fields shift +$10 for the
     * secondary half; the $06xx animation arrays are single [32] arrays so the
     * secondary index is 16+slot.  The parent link (ROM $0110,x) aliases the
     * primary $0120 dead-flag byte for the secondary pool, i.e. obj_dead_0120.
     * Without this remap the child read the wrong pool's flags/type, failed the
     * "parent is an active $3E" test and self-deactivated, so the rider that is
     * supposed to sit on the Air Man platform never appeared. */
    uint8_t  sec;
    uint8_t *p_link, *p_type, *p_y, *p_x, *p_xpg, *p_stat;
    uint8_t  aidx;

    if (frame == NULL || nmi == NULL) return false;

    sec    = frame->obj_dispatch_secondary;
    p_link = sec ? frame->obj_dead_0120     : frame->obj_link_0110;
    p_type = sec ? frame->obj_2_type_0410   : frame->obj_type_0400;
    p_y    = sec ? frame->obj_2_y_hi_04b0   : frame->obj_y_hi_04a0;
    p_x    = sec ? frame->obj_2_x_hi_0470   : frame->obj_x_hi_0460;
    p_xpg  = sec ? frame->obj_2_x_page_0450 : frame->obj_x_page_0440;
    p_stat = sec ? frame->obj_size_04f0     : frame->obj_state_04e0;
    aidx   = sec ? (uint8_t)(16u + slot)    : slot;   /* $06A0/$0680 [32] */

    link = p_link[slot];                        /* ldy $0110,x */
    /* LADB7 stores the parent's PHYSICAL index (16+slot), so $0420,y / $0400,y
     * / $04A0,y / $0460,y / $0440,y alias the parent's pool-B bytes.  Undo the
     * bias for the C slot. */
    if (sec && link >= 16u) { link = (uint8_t)(link - 16u); }
    if ((MM2_OFLAGS(frame, link) & 0x80u) == 0u ||
        p_type[link] != 0x3Eu) {
        /* bpl LAD9F or type≠$3E: deactivate */
        MM2_OFLAGS(frame, slot) >>= 1;     /* lsr $0420,x */
        return true;
    }
    /* Parent is active type-$3E: follow position */
    p_y[slot]   = (uint8_t)(p_y[link] - 0x14u);
    p_x[slot]   = p_x[link];
    p_xpg[slot] = p_xpg[link];
    (void)mm2_facing_dist_lefee(frame, slot);   /* jsr LEFEE */
    p_stat[slot]++;                             /* inc $04E0,x */
    if (p_stat[slot] == 0x9Du) {
        (void)mm2_spawn_obj_lf159(frame, nmi, 0x3Fu, cbs); /* lda #$3F / jsr LF159 */
        frame->obj_anim_06a0[aidx] = 3u;       /* lda #$03 / sta $06A0,x */
        frame->obj_draw_0680[aidx] = 0u;       /* lda #$00 / sta $0680,x */
        p_stat[slot] = 0u;                     /* sta $04E0,x */
    }
    if (frame->obj_anim_06a0[aidx] == 2u) {    /* cmp #$02 / bne LAD9B */
        frame->obj_anim_06a0[aidx] = 0u;       /* lda #$00 / sta $06A0,x */
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LADA3_t3E ($ADA3, bank 14): type-$3E — periodic velocity/flag table step. */
bool mm2_type3e_update_lada3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    /* 16 B, from the player's assets. */
    const uint8_t *k_lae09_yvel_lo = fl_table(MM2_ETBL_LAE09_YVEL_LO);
    /* 16 B, from the player's assets. */
    const uint8_t *k_lae19_yvel_hi = fl_table(MM2_ETBL_LAE19_YVEL_HI);
    /* 16 B, from the player's assets. */
    const uint8_t *k_lae29_xvel_lo = fl_table(MM2_ETBL_LAE29_XVEL_LO);
    /* 16 B, from the player's assets. */
    const uint8_t *k_lae39_flags = fl_table(MM2_ETBL_LAE39_FLAGS);
    bool killed;
    /* Dual-pool remap (same rationale as the $13/$12 platform handlers): L92F0
     * dispatches $3E for the secondary set (hardware X = 16+slot), so every
     * $01xx/$04xx field shifts +$10.  Crucially the standability registration
     * writes ROM $0150,x (half-width) and $0160,x (top-Y); for the secondary
     * half those land in obj_0160 (the scan's gate) and obj_0170 (its snap
     * target).  Modelled as the primary obj_0150/obj_0160 the handler stored a
     * Y-coordinate (~$78) into obj_0160, which the standing-on-object scan
     * (L8CF4) reads as a very wide half-width → it matched at almost any X and
     * snapped the player to a garbage obj_0170 → Mega Man vanished whenever his
     * Y crossed the platform, independent of horizontal distance.  The $0110,x
     * counter aliases the primary $0120 dead-flag byte (obj_dead_0120) for the
     * secondary pool. */
    uint8_t  sec;
    uint8_t *p_hw, *p_topy, *p_ysrc, *p_state, *p_link;

    if (frame == NULL || nmi == NULL) return false;

    sec     = frame->obj_dispatch_secondary;
    p_hw    = sec ? frame->obj_0160        : frame->obj_0150;      /* $0150,x half-width */
    p_topy  = sec ? frame->obj_0170        : frame->obj_0160;      /* $0160,x top-Y */
    p_ysrc  = sec ? frame->obj_2_y_hi_04b0 : frame->obj_y_hi_04a0; /* $04A0,x Y */
    p_state = sec ? frame->obj_size_04f0   : frame->obj_state_04e0;/* $04E0,x state */
    p_link  = sec ? frame->obj_dead_0120   : frame->obj_link_0110; /* $0110,x counter/child-link */

    p_hw[slot] = 0x18u;

    if ((uint8_t)(*v_xlo(frame, slot) | *v_ylo(frame, slot)) == 0u) {
        uint8_t spawned = mm2_spawn_obj_lf159(frame, nmi, 0x3Du, cbs);
        if (spawned != 0xFFu) {
            /* $ADB7: txa / sta $0120,y -- X is the parent's PHYSICAL index
             * (16+slot under the L925B secondary dispatch), and LAD4C reads it
             * back as one.  Same family as LA645 / LA8B5 / LAC1E; fullPlay2
             * f17880 had $0F where the ROM has $1F. */
            p_link[spawned] = sec ? (uint8_t)(16u + slot) : slot;
            frame->obj_2_y_hi_04b0[spawned] = (uint8_t)(p_ysrc[slot] - 0x14u);
        }
    }

    if (p_state[slot] == 0u) {
        /* $ADC9: lda $0110,x / and #$0F / tay / clc / adc #$01 / sta $0110,x
         * -- the MASKED value is what gets incremented and stored, so the
         * counter stays inside 0..$0F.  Incrementing the unmasked byte only
         * matched while nothing ever left a value >= $10 in it; LADB7's child
         * link does exactly that (it stores the parent's PHYSICAL index), and
         * fullPlay2 f18552 then read $11 where the ROM reads $01. */
        uint8_t yv = (uint8_t)(p_link[slot] & 0x0Fu);
        p_link[slot] = (uint8_t)(yv + 1u);
        *v_ylo(frame, slot) = k_lae09_yvel_lo[yv];
        *v_yhi(frame, slot) = k_lae19_yvel_hi[yv];
        *v_xlo(frame, slot) = k_lae29_xvel_lo[yv];
        MM2_OFLAGS(frame, slot) = k_lae39_flags[yv];
        p_state[slot] = 0x2Au;
    }

    p_state[slot]--;
    killed = mm2_object_step_leeba(frame, nmi, slot, cbs);

    if (killed) {
        p_hw[slot] = 0u;
    }
    p_topy[slot] = (uint8_t)(p_ysrc[slot] - 8u);
    return killed;
}

/* LA446_t1F ($A446, bank 14): type-$1F — Y-collision bounce + state/vel management;
 * LEEBA step.
 * ROM: lda #$08 / sta $01 / lda #$14 / sta $02 / jsr LF02C /
 *      lda $00 / beq LA470 /
 *      lda $04E0,x / cmp #$13 / bne LA46B /
 *      [lda #$04/sta $0640,x / lda #$78/sta $0660,x / lda #$00/sta $04E0,x] /
 *      LA46B: inc $04E0,x / bne LA47A /
 *      LA470: lda #$02/sta $06A0,x / lda #$03/sta $0680,x /
 *      LA47A: jsr LEEBA / rts */
bool mm2_type1f_update_la446(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t  sec;
    uint8_t *p_state, *p_anim, *p_draw;

    if (frame == NULL || nmi == NULL) return false;

    /* Secondary dispatch (L925B, X=16+slot): $04E0/$06A0/$0680/$0640/$0660,x
     * resolve to the pool-B / physical bytes; pool-A writes left the run/jump
     * on an invisible ghost while the drawn enemy stayed frozen. */
    sec     = frame->obj_dispatch_secondary;
    p_state = sec ? &frame->obj_size_04f0[slot]     : &frame->obj_state_04e0[slot];
    p_anim  = sec ? &frame->obj_anim_06a0[16u + slot] : &frame->obj_anim_06a0[slot];
    p_draw  = sec ? &frame->obj_draw_0680[16u + slot] : &frame->obj_draw_0680[slot];

    mm2_y_collision_lf02c(frame, slot, 8u, 0x14u, frame->collision_bank_16k);
    if (frame->z00_col_result != 0u) {              /* beq LA470 */
        if (*p_state == 0x13u) {                    /* cmp #$13 / bne LA46B */
            *v_yhi(frame, slot) = 4u;
            *v_ylo(frame, slot) = 0x78u;
            *p_state            = 0u;
        }
        (*p_state)++;                               /* LA46B: inc */
        if (*p_state != 0u) {                       /* bne LA47A */
            return mm2_object_step_leeba(frame, nmi, slot, cbs);
        }
        /* state overflowed: fall through to LA470 */
    }
    /* LA470: */
    *p_anim = 2u;
    *p_draw = 3u;
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA72E_t2C ($A72E, bank 14): type-$2C — multi-phase bounce+launch object.
 * ROM: [if link==0: inc link] / [if link<2: clear anim/draw, save N from
 *      yvel_hi via php, jsr LF0CF, plp / bpl: LEEBA / if col: push track $39,
 *      clear vel+flags_bit2, inc link] / [if link==2 and anim==9: set yvel_lo=$E5,
 *      state=$47, inc link] / [if anim==$0B: anim=9] / dec state / bne: LEEBA /
 *      [state==0: flags=$87, jsr LEFEE, {asl/rol}×3 → xvel_hi=dist>>5 xvel_lo=dist<<3,
 *      yvel=3/$76, link=1] / jsr LEEBA / rts */
bool mm2_type2c_update_la72e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t dist;
    bool    yvel_hi_neg;
    uint8_t *p_xvhi, *p_xvlo, *p_yvhi, *p_yvlo;

    if (frame == NULL || nmi == NULL) return false;

    /* ROM LA72E runs at physical X=16+slot for secondary dispatch, so every
     * $0600/$0620/$0640/$0660,x velocity access resolves to the physical
     * $0610/$0630/$0650/$0670 aliases.  Operate on them directly (no shared
     * mirror): LEEEF and LF02C route this type's velocity to the same bytes. */
    if (frame->obj_dispatch_secondary != 0u) {
        p_xvhi = &frame->obj_hitbox_mask_0610[slot];
        p_xvlo = &frame->obj_hitbox_x_ref_0630[slot];
        p_yvhi = &frame->obj_hitbox_x_cmp_0650[slot];
        p_yvlo = &frame->obj_hitbox_y_cmp_0670[slot];
    } else {
        p_xvhi = &frame->obj_xvel_hi_0600[slot];
        p_xvlo = &frame->obj_xvel_lo_0620[slot];
        p_yvhi = &frame->obj_yvel_hi_0640[slot];
        p_yvlo = &frame->obj_yvel_lo_0660[slot];
    }

    if (frame->obj_dead_0120[slot] == 0u) {         /* bne LA736 */
        frame->obj_dead_0120[slot]++;               /* inc $0110,x (secondary) */
    }
    /* LA736: */
    if (frame->obj_dead_0120[slot] < 2u) {          /* cmp #$02 / bcs LA779 */
        frame->obj_anim_06a0[16u + slot] = 0u;
        frame->obj_draw_0680[16u + slot] = 0u;
        yvel_hi_neg = (*p_yvhi & 0x80u) != 0u;      /* lda $0640,x / php */
        mm2_xy_collision_lf0cf(frame, slot, 8u, 0x14u, frame->collision_bank_16k);
        /* plp / bpl LA7CF */
        if (yvel_hi_neg && frame->z00_col_result != 0u) {
            mm2_track_queue_push_lc051(frame, 0x39u);
            *p_yvhi = 0u;
            *p_yvlo = 0u;
            *p_xvhi = 0u;
            *p_xvlo = 0u;
            MM2_OFLAGS(frame, slot)  &= 0xFBu;  /* and #$FB */
            frame->obj_dead_0120[slot]++;            /* inc $0110,x (secondary) */
        } else {
            return mm2_object_step_leeba(frame, nmi, slot, cbs); /* bpl/beq LA7CF */
        }
    }
    /* LA779: */
    if (frame->obj_dead_0120[slot] == 2u) {         /* cmp #$02 / bne LA794 */
        if (frame->obj_anim_06a0[16u + slot] == 9u) { /* cmp #$09 / bne LA7CF */
            *p_yvlo = 0xE5u;
            frame->obj_size_04f0[slot] = 0x47u;
            frame->obj_dead_0120[slot]++;
        } else {
            return mm2_object_step_leeba(frame, nmi, slot, cbs); /* bne LA7CF */
        }
    }
    /* LA794: */
    if (frame->obj_anim_06a0[16u + slot] == 0x0Bu) { /* cmp #$0B / bne LA7A0 */
        frame->obj_anim_06a0[16u + slot] = 9u;
    }
    /* LA7A0: */
    frame->obj_size_04f0[slot]--;
    if (frame->obj_size_04f0[slot] != 0u) {         /* bne LA7CF */
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }
    /* state == 0: launch */
    MM2_OFLAGS(frame, slot)  = 0x87u;
    dist = mm2_facing_dist_lefee(frame, slot);      /* jsr LEFEE; $00 = dist */
    /* lda #$00 / asl $00 / rol A (×3) → xvel_hi = dist>>5, xvel_lo = dist<<3 */
    *p_xvhi = (uint8_t)((dist >> 5u) & 0x07u);
    *p_xvlo = (uint8_t)(dist << 3u);
    *p_yvhi = 3u;
    *p_yvlo = 0x76u;
    frame->obj_dead_0120[slot] = 1u;
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* LA2F4_t1D ($A2F4, bank 14): type-$1D — ghost/floater: LEFEE distance-gate;
 * two-phase state machine (rising/flying) with Y-collision probes; LEEBA.
 * ROM: jsr LEFEE / and $0420,x #$20 / beq LA31D /
 *      [bit5: dist>=50→LEFB3; else clear anim/draw/bit5, yvel_hi=4, fall→LA31D] /
 *      LA31D: bne LA344 (anim!=0) / [anim==0: clear draw, lf02c(7,1),
 *      if col: yvel_hi=0,inc anim; jmp LA3E9] /
 *      LA344: cmp #$02 / bne LA357 / [anim==2: y_hi+=5, inc anim] /
 *      LA357: cmp #$08 / bcs LA39E /
 *      [anim<8: dist>=20→inc state, cmp #$7D→LA37C, anim==7→anim=3,LEEBA] /
 *      LA37C: y_hi-=20, flags|=4, state=2, anim=8, draw=0; LEEBA /
 *      LA39E: lf02c(8,$10), draw=0; [anim==9: if col→anim=8,state=$32,xvel=0] /
 *      [anim!=9: dec state, if 0→vel launch+inc anim]; jsr LEEBA / rts */
bool mm2_type1d_update_la2f4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t dist;
    uint8_t sec, ai;
    uint8_t *p_state, *p_yhi, *p_xvhi, *p_xvlo, *p_yvhi, *p_yvlo;

    if (frame == NULL || nmi == NULL) return false;

    /* Pool-aware fields: for secondary dispatch (L925B, X=16+slot) ROM
     * $04E0/$06A0/$0680/$04A0/$06x0,X resolve to the pool-B ($04F0/$04B0) and
     * physical velocity ($0610/$0630/$0650/$0670) bytes.  Reading them as the
     * pool-A arrays ran the ape's state machine on primary slot-15's fields, so
     * the lunge animation stalled and it died mid-jump. */
    sec = frame->obj_dispatch_secondary;
    ai  = sec ? (uint8_t)(16u + slot) : slot;
    p_state = sec ? &frame->obj_size_04f0[slot]   : &frame->obj_state_04e0[slot];
    p_yhi   = sec ? &frame->obj_2_y_hi_04b0[slot] : &frame->obj_y_hi_04a0[slot];
    if (sec) {
        p_xvhi = &frame->obj_hitbox_mask_0610[slot];
        p_xvlo = &frame->obj_hitbox_x_ref_0630[slot];
        p_yvhi = &frame->obj_hitbox_x_cmp_0650[slot];
        p_yvlo = &frame->obj_hitbox_y_cmp_0670[slot];
    } else {
        p_xvhi = &frame->obj_xvel_hi_0600[slot];
        p_xvlo = &frame->obj_xvel_lo_0620[slot];
        p_yvhi = &frame->obj_yvel_hi_0640[slot];
        p_yvlo = &frame->obj_yvel_lo_0660[slot];
    }

    dist = mm2_facing_dist_lefee(frame, slot);      /* jsr LEFEE; A=$00=dist */
#ifdef MM2_DBG_APE
    if (getenv("MM2_DBG_APE")) {
        extern unsigned long g_mm2_dbg_frame;
        if (g_mm2_dbg_frame >= 7535u && g_mm2_dbg_frame <= 7543u)
            fprintf(stderr, "[APE f=%lu ENTER] state=%02X anim=%02X hp=%02X y=%02X dist=%02X\n",
                    g_mm2_dbg_frame, *p_state, frame->obj_anim_06a0[ai],
                    frame->obj_hp_0430[slot], *p_yhi, dist);
    }
#endif

    if ((MM2_OFLAGS(frame, slot) & 0x20u) != 0u) { /* and #$20 / beq LA31D */
        if (dist >= 0x50u) {                            /* cmp #$50 / bcc LA308 */
            return mm2_object_step_lefb3(frame, nmi, slot, cbs);
        }
        /* LA308: close — clear state, enable fall */
        frame->obj_anim_06a0[ai]   = 0u;
        frame->obj_draw_0680[ai]   = 0u;
        MM2_OFLAGS(frame, slot) &= 0xDFu;          /* and #$DF */
        *p_yvhi = 4u;
        /* fall into LA31D */
    }

    /* LA31D: */
    if (frame->obj_anim_06a0[ai] == 0u) {              /* bne LA344 */
        frame->obj_draw_0680[ai] = 0u;
        mm2_y_collision_lf02c(frame, slot, 7u, 1u, frame->collision_bank_16k);
        if (frame->z00_col_result != 0u) {              /* bne LA339 */
            *p_yvhi = 0u;
            frame->obj_anim_06a0[ai]++;
        }
        return mm2_object_step_leeba(frame, nmi, slot, cbs); /* jmp LA3E9 */
    }

    /* LA344: */
    if (frame->obj_anim_06a0[ai] == 2u) {              /* cmp #$02 / bne LA357 */
        *p_yhi = (uint8_t)(*p_yhi + 5u);
        frame->obj_anim_06a0[ai]++;
    }

    /* LA357: */
    if (frame->obj_anim_06a0[ai] < 8u) {               /* cmp #$08 / bcs LA39E */
        /* dist (from LEFEE, = ROM's $00 at this point) */
        if (dist >= 0x20u) {                            /* cmp #$20 / bcc LA37C */
            (*p_state)++;
            if (*p_state == 0x7Du) {                    /* cmp #$7D / beq LA37C */
                goto la37c;
            }
            if (frame->obj_anim_06a0[ai] == 7u) {      /* cmp #$07 / bne LA3E9 */
                frame->obj_anim_06a0[ai] = 3u;
            }
            return mm2_object_step_leeba(frame, nmi, slot, cbs); /* bne LA3E9 */
        }
    la37c:
        /* LA37C: snap up + launch, then FALL THROUGH to LA39E.  ROM ends this
         * block with `lda #$00; sta $0680,x; bne LA3E9` — A is $00 so the BNE is
         * NOT taken and the flying phase (LA39E) runs the SAME frame (dec state
         * 2->1).  Returning here instead launched the ape one frame late, so its
         * lunge trajectory was shifted and it missed the player-contact kill. */
        *p_yhi = (uint8_t)(*p_yhi - 0x20u);
        MM2_OFLAGS(frame, slot)  |= 0x04u;
        *p_state = 2u;
        frame->obj_anim_06a0[ai]  = 8u;
        frame->obj_draw_0680[ai]  = 0u;
        /* fall through to LA39E */
    }

    /* LA39E: anim >= 8 (flying phase) */
    mm2_y_collision_lf02c(frame, slot, 8u, 0x10u, frame->collision_bank_16k);
    frame->obj_draw_0680[ai] = 0u;                      /* lda #$00 / sta $0680,x */
#ifdef MM2_DBG_APE
    if (getenv("MM2_DBG_APE")) {
        extern unsigned long g_mm2_dbg_frame;
        if (g_mm2_dbg_frame >= 7535u && g_mm2_dbg_frame <= 7543u)
            fprintf(stderr, "[APE f=%lu LA39E] state=%02X anim=%02X z00=%02X\n",
                    g_mm2_dbg_frame, *p_state, frame->obj_anim_06a0[ai], frame->z00_col_result);
    }
#endif
    if (frame->obj_anim_06a0[ai] == 9u) {               /* cmp #$09 / beq LA3D3 */
        /* LA3D3: */
        if (frame->z00_col_result != 0u) {              /* beq LA3E9 */
            frame->obj_anim_06a0[ai]  = 8u;
            *p_state = 0x32u;
            *p_xvlo  = 0u;
            *p_xvhi  = 0u;
        }
    } else {
        (*p_state)--;
        if (*p_state == 0u) {                           /* bne LA3E9 */
            *p_yvhi = 3u;
            *p_yvlo = 0x76u;
            *p_xvhi = 1u;
            *p_xvlo = 0x7Bu;
            frame->obj_anim_06a0[ai]++;
        }
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * L9220 ($9220, bank 14): initialize object slot arrays.
 *
 * If sub-weapon slot ($A9) is 1 or 6, saves obj_flags_0420[2] before clearing.
 * Clears obj_flags_0420[1..15] and obj_hp_0430[0..15] (loop x=31..1).
 * Clears obj_boss_05a0[0..2].  Restores saved value into obj_flags_0420[2].
 * Then fills obj_0100[0..15]=0xFF, obj_0130[0..15]=0xFF, obj_0160[0..15]=0.
 * ROM: ldx #$00; lda $A9; cmp #$06; beq L922C; cmp #$01; bne L922F;
 *   L922C: ldx $0422;
 *   L922F: txa; pha; lda #$00; ldx #$1F;
 *   L9235: sta $0420,x; dex; bne L9235;
 *   sta $05A0; sta $05A1; sta $05A2; pla; sta $0422;
 *   ldx #$0F; L924A: lda #$FF; sta $0100,x; sta $0130,x;
 *                    lda #$00; sta $0160,x; dex; bpl L924A; rts
 * ---------------------------------------------------------------------------*/
void mm2_object_init_l9220(MM2FrameState *frame)
{
    uint8_t saved;
    int8_t  i;

    if (frame == NULL) return;
    mm1_objects_clear(frame);      /* port: an MM1 stage's enemies too */

    /* ldx #$00; cmp $A9 → save $0422 if sub-weapon is 1 or 6 */
    saved = 0u;
    if (frame->za9_sub_weapon_slot == 6u || frame->za9_sub_weapon_slot == 1u) {
        saved = frame->obj_flags_0420[2]; /* ldx $0422 */
    }

    /* lda #$00; ldx #$1F; sta $0420,x loop (x=31..1)
     * $0420+1..$042F → obj_flags_0420[1..15]
     * $0430..$043F   → obj_hp_0430[0..15] */
    for (i = 31; i >= 1; i--) {
        if (i <= 15) {
            frame->obj_flags_0420[i] = 0u;
        } else {
            frame->obj_hp_0430[(uint8_t)(i - 16)] = 0u;
        }
    }

    /* sta $05A0/$05A1/$05A2 */
    frame->obj_boss_05a0[0] = 0u;
    frame->obj_boss_05a0[1] = 0u;
    frame->obj_boss_05a0[2] = 0u;

    /* pla; sta $0422 */
    frame->obj_flags_0420[2] = saved;

    /* ldx #$0F; loop: $FF→$0100,x; $FF→$0130,x; $00→$0160,x */
    for (i = 15; i >= 0; i--) {
        frame->obj_0100[(uint8_t)i] = 0xFFu;
        frame->obj_0130[(uint8_t)i] = 0xFFu;
        frame->obj_0160[(uint8_t)i] = 0x00u;
    }
}

/* ---------------------------------------------------------------------------
 * L9C5B_t13 ($9C5B, bank 14): type-$13 object handler.
 *
 * Sets obj_0150[slot]=0x18.  If bit2 of flags set OR state>=6: active phase
 * (set bit2, call LEEBA).  Otherwise: dormant phase (call LEFB3).
 * Tail (L9C7F): if killed, clear obj_0150; always set obj_0160 = y_hi - 8.
 * ROM: lda #$18 / sta $0150,x / lda $0420,x / and #$04 / bne L9C74 /
 *   lda $04E0,x / cmp #$06 / bcs L9C74 / jsr LEFB3 / jmp L9C7F /
 *   L9C74: lda $0420,x / ora #$04 / sta $0420,x / jsr LEEBA /
 *   L9C7F: bcc L9C86 / lda #$00 / sta $0150,x /
 *   L9C86: sec / lda $04A0,x / sbc #$08 / sta $0160,x / rts
 * ---------------------------------------------------------------------------*/
bool mm2_type13_update_l9c5b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    bool killed;
    uint8_t sec;
    uint8_t *p_0150;   /* $0150,x → obj_0150 (set A) / obj_0160 (set B = platform half-width) */
    uint8_t *p_state;  /* $04E0,x → obj_state_04e0 (A) / obj_size_04f0 (B) */
    uint8_t *p_ysrc;   /* $04A0,x → obj_y_hi_04a0 (A) / obj_2_y_hi_04b0 (B) */
    uint8_t *p_0160;   /* $0160,x → obj_0160 (A) / obj_0170 (B = platform top-Y) */

    if (frame == NULL || nmi == NULL) return false;

    /* Dual-pool remap: L925B dispatches this handler for the secondary set
     * (hardware X = 16+slot), so every $01xx/$04xx scratch field shifts by +$10.
     * The two platform-registration writes the standing-on-object scan (L8CF4)
     * reads — $0150,x (half-width / eligibility) and $0160,x (top-Y) — land in
     * obj_0160 and obj_0170 for the secondary pool, with the top-Y sourced from
     * the pool-B Y ($04B0,x = obj_2_y_hi_04b0).  Modelling them as the primary
     * obj_0150/obj_0160 left obj_0170 (the scan's snap target) unwritten, so the
     * player was snapped to a garbage Y and $F9 underflowed → Mega Man vanished. */
    sec     = frame->obj_dispatch_secondary;
    p_0150  = sec ? frame->obj_0160        : frame->obj_0150;
    p_state = sec ? frame->obj_size_04f0   : frame->obj_state_04e0;
    p_ysrc  = sec ? frame->obj_2_y_hi_04b0 : frame->obj_y_hi_04a0;
    p_0160  = sec ? frame->obj_0170        : frame->obj_0160;

    p_0150[slot] = 0x18u;

    if ((MM2_OFLAGS(frame, slot) & 0x04u) ||
        p_state[slot] >= 6u) {
        /* L9C74: active phase */
        MM2_OFLAGS(frame, slot) |= 0x04u;
        killed = mm2_object_step_leeba(frame, nmi, slot, cbs);
    } else {
        killed = mm2_object_step_lefb3(frame, nmi, slot, cbs);
    }

    /* L9C7F / L9C86 tail */
    if (killed) {
        p_0150[slot] = 0u;
    }
    p_0160[slot] = (uint8_t)(p_ysrc[slot] - 8u);
    return killed;
}

/* ---------------------------------------------------------------------------
 * L9C90_t14 ($9C90, bank 14): type-$14 object handler — spawn wave of secondaries.
 *
 * Computes count and start-index from x_page[slot]-3 via L9CDE/L9CEE tables.
 * Loops: spawn type-$15 secondary; set hp/x-offset/y-hi/dead-flag/size from
 *   L9CFE/L9D32/L9D66/L9D9A tables; advance table index.
 * After loop: deactivate primary slot (lsr flags) and clear obj_00f0[slot].
 * ROM: sec / lda $0440,x / sbc #$03 / tay /
 *   lda L9CDE,y / sta $02 / lda L9CEE,y / sta $01 /
 *   L9CA1: lda #$15 / jsr LF159 / ldx $01 / lda L9CFE,x / sta $0430,y /
 *     and #$40 / bne L9CB6 / lda #$FC / bne L9CB8 / L9CB6: lda #$04 /
 *     L9CB8: sta $0470,y / lda L9D32,x / sta $04B0,y /
 *     lda L9D66,x / sta $0120,y / lda L9D9A,x / sta $04F0,y /
 *     ldx $2B / inc $01 / dec $02 / bne L9CA1 /
 *   lsr $0420,x / lda #$00 / sta $F0,x / rts
 * ---------------------------------------------------------------------------*/
/* 16 B, from the player's assets (MM2_ETBL_L9C90_COUNT_L9CDE); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_count_l9cde;
/* 16 B, from the player's assets (MM2_ETBL_L9C90_START_L9CEE); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_start_l9cee;
/* 52 B, from the player's assets (MM2_ETBL_L9C90_ATTR_L9CFE); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_attr_l9cfe;
/* 52 B, from the player's assets (MM2_ETBL_L9C90_YHI_L9D32); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_yhi_l9d32;
/* 52 B, from the player's assets (MM2_ETBL_L9C90_DEAD_L9D66); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_dead_l9d66;
/* 52 B, from the player's assets (MM2_ETBL_L9C90_SIZE_L9D9A); bound in fl_bind_tables. */
static const uint8_t *k_l9c90_size_l9d9a;

void mm2_type14_spawn_l9c90(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t base, count, tidx;
    uint8_t spawn_slot, attr;

    if (frame == NULL || nmi == NULL) return;

    /* sec; lda $0440,x; sbc #$03 → base = x_page - 3.  Type $14 is dispatched
     * SECONDARY (X = 16 + slot), so $0440,x aliases the pool-B x-page field
     * obj_2_x_page_0450[slot] — NOT obj_x_page_0440 (pool A), which is left
     * stale by the secondary spawn and yields the wrong count/table index
     * (spawning too many beams from the wrong rows/directions). */
    base  = (uint8_t)(frame->obj_2_x_page_0450[slot] - 3u);
    count = k_l9c90_count_l9cde[base & 0x0Fu];
    tidx  = k_l9c90_start_l9cee[base & 0x0Fu];

    while (count != 0u) {
        /* lda #$15; jsr LF159 */
        spawn_slot = mm2_spawn_obj_lf159(frame, nmi, 0x15u, cbs);
        if (spawn_slot != 0xFFu) {
            attr = k_l9c90_attr_l9cfe[tidx];
            frame->obj_hp_0430[spawn_slot]  = attr;           /* sta $0430,y */
            frame->obj_2_x_hi_0470[spawn_slot] =
                (attr & 0x40u) ? 0x04u : 0xFCu;              /* sta $0470,y */
            frame->obj_2_y_hi_04b0[spawn_slot] =
                k_l9c90_yhi_l9d32[tidx];                     /* sta $04B0,y */
            frame->obj_dead_0120[spawn_slot] =
                k_l9c90_dead_l9d66[tidx];                    /* sta $0120,y */
            frame->obj_size_04f0[spawn_slot] =
                k_l9c90_size_l9d9a[tidx];                    /* sta $04F0,y */

            /* LF159->LD77C already seeded this beam's sweep velocity into the
             * set-B velocity fields ($0610/$0630/$0650/$0670, the obj_hitbox_*
             * aliases), and that is where LEEEF reads it: v_xhi/v_xlo/v_yhi/
             * v_ylo resolve to those bytes for every secondary object, with no
             * per-type gate.  There used to be a mirror into the SHARED pool-A
             * arrays here, from before LEEEF was migrated; it no longer feeds
             * anything and only wrote velocity into primary slots 12/13's
             * storage, which is what objsweep saw at fullPlay2 f2111 (the ROM
             * has $00:$00 there, the port had the beam's $04:$40).  The ROM's
             * $9CB8..$9CCD writes $0470/$04B0/$0120/$04F0 and nothing else. */
        }
        tidx++;    /* inc $01 */
        count--;   /* dec $02 */
    }

    /* lsr $0420,x (deactivate); lda #$00; sta $F0,x */
    MM2_OFLAGS(frame, slot) >>= 1u;
    frame->obj_00f0[slot] = 0u;
}

/* ---------------------------------------------------------------------------
 * L9E81_t16 ($9E81, bank 14): type-$16 object handler — alternating fire.
 *
 * State 0 (idle): toggle $4A bit0; load timer from L9F20[bit]; set flags=0x8B.
 * State 1 (firing): clear bit3 of flags; if anim==8 reset to 5, aim at player
 *   (speed=$83/$00), then LEEBA; if LEEBA returned kill-flag set velocity to
 *   stationary and state to $FF.
 * State $FF (landing): if anim==8 reset to 5; probe Y-collision (z01=4,z02=8);
 *   if hit: clear yvel, set flags=0x8B, state=$3E; then LEEBA.
 * States 2..($FF-1): dec state; clear anim/draw; LEFB3.
 * ROM: L9E81: lda $04E0,x / bne L9E9C / lda $4A / eor #$01 / sta $4A /
 *   and #$01 / tay / lda L9F20,y / sta $04E0,x / lda #$8B / sta $0420,x /
 *   bne L9EAF (→ LEFB3) /
 *   L9E9C: cmp #$01 / beq L9EB3 / cmp #$FF / beq L9EEF / dec $04E0,x /
 *   lda #$00 / sta $06A0,x / sta $0680,x / L9EAF: jsr LEFB3 / rts /
 *   L9EB3: and #$F7→flags / cmp $06A0,x #$08 / reset-to-5 if match /
 *     sta #$00→z09; sta #$83→z08; jsr LF197; jsr LEEBA;
 *     if $01!=0: clear vels, state=$FF /
 *   L9EEF: cmp $06A0,x #$08 / reset-to-5 /
 *     z01=4,z02=8,jsr LF02C / if $00!=0: clear yvel, flags=0x8B, state=$3E /
 *     jsr LEEBA / rts
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l9e81_timer_l9f20[2] = {0x3E, 0x9C};

bool mm2_type16_update_l9e81(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t state;
    uint8_t *p_flags;   /* ROM $0420,X: set-A (primary) or set-B (secondary) */
    uint8_t *p_state;   /* ROM $04E0,X: primary obj_state_04e0 / secondary obj_size_04f0 */
    uint8_t ai;         /* ROM $06A0,X/$0680,X: [32] arrays, secondary = 16+slot */

    if (frame == NULL || nmi == NULL) return false;

    /* The ROM's `sta $0420,x` targets the 32-byte object-flag table; for a
     * secondary object (X=16..31, obj_dispatch_secondary set by L925B) that is
     * the set-B region, which the C port stores in obj_hp_0430[slot].  Writing
     * obj_flags_0420[slot] unconditionally corrupts a PRIMARY slot and can
     * leave its bit7 set (e.g. slot 15 → blocks the pause guard LC573). */
    p_flags = (frame->obj_dispatch_secondary != 0u)
                  ? &frame->obj_hp_0430[slot]
                  : &frame->obj_flags_0420[slot];
    /* ROM $04E0,X (state timer) resolves to $04F0+slot = obj_size_04f0 for a
     * secondary object; $06A0,X/$0680,X are [32] arrays indexed 16+slot. */
    p_state = (frame->obj_dispatch_secondary != 0u)
                  ? &frame->obj_size_04f0[slot]
                  : &frame->obj_state_04e0[slot];
    ai = (frame->obj_dispatch_secondary != 0u) ? (uint8_t)(16u + slot) : slot;

    state = *p_state;

    if (state == 0u) {
        /* idle: toggle $4A and load timer */
        frame->z4a_weapon_sub ^= 0x01u;
        *p_state =
            k_l9e81_timer_l9f20[frame->z4a_weapon_sub & 0x01u];
        *p_flags = 0x8Bu;
        /* bne L9EAF → LEFB3 */
        (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
        return false;
    }

    if (state == 1u) {
        /* firing: LEEBA every frame; aim ONLY on the anim==8 frame.
         * ROM L9EBB: cmp $06A0,x #$08 / bne L9ED2 — the anim=5 reset AND the
         * jsr LF197 aim both live inside that branch, so the enemy retargets
         * once per animation cycle (not every frame). */
        *p_flags &= (uint8_t)~0x08u;                 /* and #$F7 */
        if (frame->obj_anim_06a0[ai] == 8u) {
            frame->obj_anim_06a0[ai] = 5u;
            /* lda #$00→z09 (hi); lda #$83→z08 (lo); jsr LF197 → (speed_lo,speed_hi) */
            mm2_aim_velocity_lf197(frame, slot, 0x83u, 0x00u);
        }
        /* jsr LEEBA sets $01 (z01_hit_flag) via LE55A on player contact. */
        (void)mm2_object_step_leeba(frame, nmi, slot, cbs);
        if (frame->z01_hit_flag != 0u) {
            /* lda $01 / beq L9EEE → if non-zero: set stationary, state=$FF */
            *v_xhi(frame, slot)            = 0u;
            *v_xlo(frame, slot)            = 0u;
            *v_ylo(frame, slot)            = 0u;
            *v_yhi(frame, slot)            = 2u;
            *p_state                       = 0xFFu;
        }
        return frame->z01_hit_flag != 0u;
    }

    if (state == 0xFFu) {
        /* landing: Y-collision probe then LEEBA */
        if (frame->obj_anim_06a0[ai] == 8u) {
            frame->obj_anim_06a0[ai] = 5u;
        }
        mm2_y_collision_lf02c(frame, slot, 4u, 8u, frame->collision_bank_16k);
        if (frame->z00_col_result != 0u) {
            *v_yhi(frame, slot)            = 0u;
            *v_ylo(frame, slot)            = 0u;
            *p_flags                       = 0x8Bu;
            *p_state                       = 0x3Eu;
        }
        return mm2_object_step_leeba(frame, nmi, slot, cbs);
    }

    /* states 2..0xFE: countdown + LEFB3 */
    (*p_state)--;
    frame->obj_anim_06a0[ai] = 0u;
    frame->obj_draw_0680[ai] = 0u;
    (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
    return false;
}

/* ── LCB8C (fixed bank): build hitbox-candidate list ─────────────────────────
 * ROM: ldx #$0F; ldy #$00
 * LCB90: lda $0430,x; bpl LCB9C; and #$10; beq LCB9C; stx $56,y; iny;
 * LCB9C: dex; bpl LCB90; sty $55; rts
 * ---------------------------------------------------------------------------*/
void mm2_hitbox_build_lcb8c(MM2FrameState *frame)
{
    uint8_t y = 0;
    int x;
    for (x = 15; x >= 0; x--) {
        uint8_t hp = frame->obj_hp_0430[x];
        if ((hp & 0x80u) && (hp & 0x10u)) {
            frame->z56_hitbox_table[y] = (uint8_t)x; /* stx $56,y */
            y++;
        }
    }
    frame->z55_hitbox_count = y;
}

/* ── L843C ($843C, bank 0D): CHR upload + dual-nametable PPU fill ─────────────
 * ROM:
 *   lda #$00; jsr $C644       -- CHR upload mode 0
 *   lda #$20; sta $2006       -- PPU addr hi = $20
 *   ldy #$00; sty $2006       -- PPU addr lo = $00  (VRAM addr = $2000)
 *   lda #$AE; sta $09         -- $09 (src_hi) = $AE
 *   lda #$0B; jsr $C628       -- VRAM bulk write bank $0B, src $AE00 (1024 b)
 *   ldy #$1F                  -- Y = 31 (outer loop)
 * L8456: lda $863F,y          -- load row-tile from table
 *   ldx #$20                  -- X = 32 (inner loop: write same tile 32 times)
 * L845B: sta $2007; dex; bne L845B
 *   dey; bpl L8456             -- next row (32 rows -> 1024 bytes to VRAM)
 *   rts
 *
 * Fills nametable 0 ($2000, 1024 bytes) from bank $0B at $AE00 via LC628, then
 * fills nametable 1 ($2400, 1024 bytes) by writing each of 32 row-tiles
 * (from the $863F table) 32 times.  Called during GAME OVER / title-return.
 * ---------------------------------------------------------------------------*/
void mm2_nametable_fill_l843c(
    const MM2ResetNmiIO *nmi_io,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len)
{
    /* ROM table at $863F: 32 tile values (one per nametable row, outer loop
     * runs Y = 31..0 i.e. rows 31 down to 0). */
    /* 32 B, from the player's assets. */
    const uint8_t *k_l863f_row_tiles = fl_table(MM2_ETBL_L863F_ROW_TILES);
    int y;
    int x;

    /* jsr $C644, A=0: CHR upload mode 0 */
    mm2_chr_upload_lc644(0u, read_byte, read_user, chr_out, chr_out_len);

    /* lda #$20; sta $2006; ldy #$00; sty $2006  — set VRAM address to $2000 */
    if (nmi_io != NULL && nmi_io->ppu_addr_write != NULL) {
        nmi_io->ppu_addr_write(nmi_io->user, 0x20u);
        nmi_io->ppu_addr_write(nmi_io->user, 0x00u);
    }

    /* $09=$AE; lda #$0B; jsr $C628 — write 1024 bytes from bank $0B at $AE00 */
    if (nmi_io != NULL) {
        mm2_vram_write_lc628(0x0Bu, 0xAEu,
                             read_byte, read_user,
                             nmi_io->ppu_data_write, nmi_io->user);
    }

    /* ldy #$1F .. L8456/L845B: write 32 rows × 32 tiles to next nametable */
    if (nmi_io != NULL && nmi_io->ppu_data_write != NULL) {
        for (y = 31; y >= 0; y--) {
            uint8_t tile = k_l863f_row_tiles[y];
            for (x = 0; x < 32; x++) {
                nmi_io->ppu_data_write(nmi_io->user, tile);
            }
        }
    }
}

/* ── L8473 ($8473, bank 0D): fill OAM buffer with $F8 ────────────────────────
 * ROM: ldx #$00; lda #$F8; L8477: sta $0200,x; inx; bne L8477; rts
 * ---------------------------------------------------------------------------*/
void mm2_oam_clear_l8473(MM2FrameState *frame)
{
    memset(frame->oam_0200, 0xF8u, sizeof(frame->oam_0200));
}

/* ── L8465 ($8465, bank 0D): clear boss-object X/Y positions for slots 1-3 ───
 * ROM: ldx #$02; lda #$00
 * L8469: sta $0461,x; sta $0481,x; dex; bpl L8469; rts
 * ---------------------------------------------------------------------------*/
void mm2_bossobj_xy_clear_l8465(MM2FrameState *frame)
{
    frame->obj_x_hi_0460[1] = 0u;
    frame->obj_x_hi_0460[2] = 0u;
    frame->obj_x_hi_0460[3] = 0u;
    frame->obj_x_lo_0480[1] = 0u;
    frame->obj_x_lo_0480[2] = 0u;
    frame->obj_x_lo_0480[3] = 0u;
}

/* ── L979B ($979B, bank 0B): boss pattern array threshold fill ─────────────
 * For each x from x_start down to stop_x+1, and y from y_start down in sync:
 *   if pattern[x]==0x0F: pattern[x] = table[y] & 0x0F
 *   else: pattern[x] += 0x10 if new_val <= table[y]; otherwise skip.
 * Called by L9773 (boss spider phase): two back-to-back calls advancing x/y ranges.
 * ROM: sta $00 / loop: lda $0356,x; cmp #$0F; bne L97AC; lda L97C0,y; and #$0F;
 *       jmp L97B6; L97AC: clc; adc #$10; cmp L97C0,y; beq L97B6; bcs L97B9;
 *       L97B6: sta $0356,x; L97B9: dex; dey; cpx $00; bne loop; rts
 * -----------------------------------------------------------------------*/
void mm2_boss_pattern_fill_l979b(MM2FrameState *frame,
                                  MM2ResetNmiState *nmi,
                                  uint8_t stop_x,
                                  uint8_t x_start,
                                  uint8_t y_start,
                                  const uint8_t *table_l97c0,
                                  size_t table_l97c0_len)
{
    uint8_t x;
    uint8_t y;

    if (frame == NULL || table_l97c0 == NULL) {
        return;
    }

    x = x_start;
    y = y_start;

    do {
        uint8_t cur   = frame->obj_pattern_0356[x];
        uint8_t thresh = (y < table_l97c0_len) ? table_l97c0[y] : 0u;
        uint8_t new_val;
        bool    store;

        if (cur == 0x0Fu) {
            new_val = thresh & 0x0Fu;
            store   = true;
        } else {
            new_val = (uint8_t)(cur + 0x10u);
            /* beq L97B6 (equal → store) or bcs L97B9 (≥ → skip); else fall-through → store */
            store   = (new_val <= thresh);
        }

        if (store) {
            /* $0356 is the LIVE palette: this is the boss-reveal ramp that
             * lifts each entry back out of $0F toward its L97C0 target after
             * the arena blank.  Writing only the frame-side shadow left the
             * Wily Machine's chamber black for the whole fight. */
            frame->obj_pattern_0356[x] = new_val;
            if (nmi != NULL) {
                nmi->pal_out_0356[x & 0x1Fu]       = new_val;
                nmi->nmi_palette_stream[x & 0x1Fu] = new_val;
            }
        }

        x--;
        y--;
    } while (x != stop_x);
}

/* ── L97D4 ($97D4, bank 0B): set up NMI sprite-upload state from indexed tables ───
 * Sets nmi_ld1df_addr_03b6/03b7 = L9A8C[x_idx]/L9AA2[x_idx].
 * Sets nmi->z47_stream_upload_count = L9AB8[x_idx].
 * Fills nmi_ld1df_stream_03b8[0..count-1] with consecutive z05a7_obj_hi values.
 * Increments frame->zb2_step_timer.
 * ROM: lda L9A8C,x/sta $03B6; lda L9AA2,x/sta $03B7; lda L9AB8,x/sta $47;
 *       ldy #0; L97E7: lda $05A7; sta $03B8,y; inc $05A7; iny; cpy $47; bne L97E7;
 *       inc $B2; rts
 * -----------------------------------------------------------------------*/
void mm2_boss_sprite_table_setup_l97d4(MM2FrameState *frame,
                                        MM2ResetNmiState *nmi,
                                        uint8_t x_idx,
                                        const uint8_t *table_l9a8c,
                                        size_t table_l9a8c_len,
                                        const uint8_t *table_l9aa2,
                                        size_t table_l9aa2_len,
                                        const uint8_t *table_l9ab8,
                                        size_t table_l9ab8_len)
{
    uint8_t y;
    uint8_t count;

    if (frame == NULL || nmi == NULL) {
        return;
    }
    if (table_l9a8c == NULL || table_l9aa2 == NULL || table_l9ab8 == NULL) {
        return;
    }
    if (x_idx >= table_l9a8c_len || x_idx >= table_l9aa2_len ||
        x_idx >= table_l9ab8_len) {
        return;
    }

    nmi->nmi_ld1df_addr_03b6 = table_l9a8c[x_idx];
    nmi->nmi_ld1df_addr_03b7 = table_l9aa2[x_idx];
    count = table_l9ab8[x_idx];
    nmi->z47_stream_upload_count = count;

    for (y = 0u; y < count; y++) {
        nmi->nmi_ld1df_stream_03b8[y] = nmi->z05a7_obj_hi;
        nmi->z05a7_obj_hi++;
    }

    frame->zb2_step_timer++;
}

/* ── L99C6 ($99C6, bank 0D): advance boss animation frame counter ─────────────
 * Increments obj_draw_0680[1] mod 6; when it wraps, increments
 * obj_type_0400[1] cycling 1-3.
 * ROM: inc $0681; lda $0681; cmp #$06; bcc end; lda #$00; sta $0681;
 *      inc $0401; lda $0401; cmp #$04; bcc end; lda #$01; sta $0401
 * ---------------------------------------------------------------------------*/
void mm2_boss_anim_tick_l99c6(MM2FrameState *frame)
{
    frame->obj_draw_0680[1]++;
    if (frame->obj_draw_0680[1] >= 6u) {
        frame->obj_draw_0680[1] = 0u;
        frame->obj_type_0400[1]++;
        if (frame->obj_type_0400[1] >= 4u) {
            frame->obj_type_0400[1] = 1u;
        }
    }
}

/* ── LA5F5 ($A5F5, bank 0D): decrement scroll-phase timer; cycle tile index ──
 * ROM: dec $0690; bne end; lda #$05; sta $0690; inc $0410; lda $0410;
 *      cmp #$02; bne end; lda #$00; sta $0410
 * ---------------------------------------------------------------------------*/
void mm2_scroll_timer_la5f5(MM2FrameState *frame)
{
    frame->obj_draw_0680[16]--;
    if (frame->obj_draw_0680[16] == 0u) {
        frame->obj_draw_0680[16] = 5u;
        frame->obj_2_type_0410[0]++;
        if (frame->obj_2_type_0410[0] == 2u) {
            frame->obj_2_type_0410[0] = 0u;
        }
    }
}

/* ── L8312 ($8312, bank 0D): draw 4-sprite boss body into $02E0-$02EF ─────────
 * If znmi_frame bit3 set (L834D): fill $02E0-$02EF with $F8 (hide sprites).
 * Else: offset each sprite Y by k_l8312_y_offset[z2a_zone] and X by
 *   k_l8312_x_offset[z2a_zone]; copy tile/attr bytes raw from k_l8312_sprite_base.
 * ROM: lda $1C; and #$08; bne L834D; ldy $2A; lda L861D,y→$09; lda L8626,y→$08;
 *   ldx #$00; loop: clc; L860D,x+$09→$02E0,x; raw; raw; L860D,x+$08→$02E0,x;
 *   inx×4; cpx #$10; bne loop. L834D: lda #$F8; ldx #$0F; fill $02E0,x; dex; bpl.
 * ---------------------------------------------------------------------------*/
/* 16 B, from the player's assets (MM2_ETBL_L8312_SPRITE_BASE); bound in fl_bind_tables. */
static const uint8_t *k_l8312_sprite_base;
/* 9 B, from the player's assets (MM2_ETBL_L8312_Y_OFFSET); bound in fl_bind_tables. */
static const uint8_t *k_l8312_y_offset;
/* 9 B, from the player's assets (MM2_ETBL_L8312_X_OFFSET); bound in fl_bind_tables. */
static const uint8_t *k_l8312_x_offset;

void mm2_boss_body_l8312(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (nmi->znmi_frame & 0x08u) {
        /* L834D: lda #$F8; ldx #$0F; loop: sta $02E0,x; dex; bpl loop */
        memset(&frame->oam_0200[0xE0], 0xF8u, 16u);
    } else {
        uint8_t y_base = k_l8312_y_offset[frame->z2a_zone];
        uint8_t x_base = k_l8312_x_offset[frame->z2a_zone];
        int x;
        for (x = 0; x < 16; x += 4) {
            frame->oam_0200[0xE0 + x]     = k_l8312_sprite_base[x]     + y_base;
            frame->oam_0200[0xE0 + x + 1] = k_l8312_sprite_base[x + 1];
            frame->oam_0200[0xE0 + x + 2] = k_l8312_sprite_base[x + 2];
            frame->oam_0200[0xE0 + x + 3] = k_l8312_sprite_base[x + 3] + x_base;
        }
    }
}

/* ── L83AC ($83AC, bank 0D) / L83B9 ($83B9, bank 0D): boss sprite draw ───────
 * Draws z01_count sprites into OAM starting at y_oam, using ROM table
 * k_l83ac_sprite_table (Y/X offsets indexed by x_idx, stride 2) and
 * explicit tile ID z00_tile.  Attribute is $40 if obj_flags_0420[0]!=0 else $00.
 * L83B9 is an inlined mid-loop entry (attribute phase); no standalone callers.
 * ROM L83AC: lda L8729,x→oam[y]; lda $00→oam[y]; [L83B9] lda $0420→attr;
 *   lda L872A,x+$02→oam[y]; inx;inx; dec $01; bne L83AC; rts
 * ROM table: 96 bytes at $8729 in bank 0D (Y at even offsets, X at odd).
 * ---------------------------------------------------------------------------*/
/* 96 B, from the player's assets (MM2_ETBL_L83AC_SPRITE_TABLE); bound in fl_bind_tables. */
static const uint8_t *k_l83ac_sprite_table;

void mm2_boss_sprite_draw_l83ac(MM2FrameState *frame,
                                 uint8_t x_idx, uint8_t y_oam,
                                 uint8_t z00_tile, uint8_t z01_count,
                                 uint8_t z02_x_base)
{
    uint8_t attr = (frame->obj_flags_0420[0] != 0u) ? 0x40u : 0x00u;
    do {
        frame->oam_0200[y_oam++] = k_l83ac_sprite_table[x_idx];        /* Y */
        frame->oam_0200[y_oam++] = z00_tile;                            /* tile */
        frame->oam_0200[y_oam++] = attr;                               /* attr */
        frame->oam_0200[y_oam++] = (uint8_t)(k_l83ac_sprite_table[x_idx + 1u]
                                              + z02_x_base);            /* X */
        x_idx += 2u;
    } while (--z01_count != 0u);
}

/* ── L982F_t0C ($982F, bank 14): type-$0C object handler ─────────────────────
 * Phase (anim<9): call l96cf_count_active(0x0D,1); if found → check anim==8;
 *   if not found → set anim=9/draw=0, call common exit (LEFEE+LEFB3) twice.
 * Phase (anim==0x0A, draw==0): spawn 3 type-$0D secondaries with hitbox table
 *   data; if spawn fails → L9876; after loop → L9876.
 * L9876: if anim==8, reset to 0; common exit.
 * Common exit (L9882): mm2_facing_dist_lefee + mm2_object_step_lefb3.
 * ROM tables: L9889[0..2]={$15,$8D,$A2}, L988C[0..2]={$04,$02,$01}
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l982f_hitbox_ref[3]  = {0x15u, 0x8Du, 0xA2u};
static const uint8_t k_l982f_hitbox_mask[3] = {0x04u, 0x02u, 0x01u};

bool mm2_type0c_update_l982f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t anim;
    uint8_t spawned;
    int8_t  z01;
    uint8_t aidx;

    if (frame == NULL || nmi == NULL) return false;

    /* Kerog is dispatched SECONDARY (L925B, X=16+slot), so ROM $06A0/$0680,x are
     * obj_anim_06a0/obj_draw_0680[16+slot].  Reading pool-A [slot] tracked a
     * primary object's animation, so the state machine never reached anim $0A
     * and the 3 Petit Kerog ($0D) were never spawned. */
    aidx = frame->obj_dispatch_secondary ? (uint8_t)(16u + slot) : slot;
    anim = frame->obj_anim_06a0[aidx];

    if (anim < 9u) {
        if (l96cf_count_active(frame, 0x0Du, 1u)) {
            /* carry set: found ≥1 active type-0D → goto L9876 */
            goto l9876;
        }
        /* not found: initialise phase, call common exit once (jsr L9882),
         * then fall to L984E where A=0 ≠ 0x0A → bne L9882 → exit again */
        frame->obj_anim_06a0[aidx] = 9u;
        frame->obj_draw_0680[aidx] = 0u;
        mm2_object_handler_l9882(frame, nmi, slot, cbs);  /* first L9882 */
        return mm2_object_handler_l9882(frame, nmi, slot, cbs); /* bne L9882 */
    }

    /* L984E: anim >= 9 */
    if (anim != 0x0Au) goto l_exit;
    if (frame->obj_draw_0680[aidx] != 0u) goto l_exit;

    /* L985B: spawn 3 type-$0D secondaries */
    z01 = 2;
    do {
        spawned = mm2_spawn_obj_lf159(frame, nmi, 0x0Du, cbs);
        if (spawned == 0xFFu) goto l9876;
        frame->obj_hitbox_x_ref_0630[spawned] = k_l982f_hitbox_ref[(uint8_t)z01];
        frame->obj_hitbox_mask_0610[spawned]   = k_l982f_hitbox_mask[(uint8_t)z01];
    } while (--z01 >= 0);

l9876:
    if (frame->obj_anim_06a0[aidx] == 8u) {
        frame->obj_anim_06a0[aidx] = 0u;
    }
l_exit:
    return mm2_object_handler_l9882(frame, nmi, slot, cbs);
}

/* ── L9507 ($9507, bank 0D): shift all OAM sprite X positions by delta ────────
 * Adds delta to every sprite's X byte (byte 3 of each 4-byte OAM entry) for
 * all 64 sprites in the OAM shadow buffer.
 * ROM: ldx #$00; clc; lda $0203,x; adc $08; sta $0203,x; inx×4; bne loop.
 * ---------------------------------------------------------------------------*/
void mm2_oam_shift_x_l9507(MM2FrameState *frame, uint8_t delta)
{
    int x;
    for (x = 0; x < 256; x += 4) {
        frame->oam_0200[3 + x] = (uint8_t)(frame->oam_0200[3 + x] + delta);
    }
}

/* ── L8358 ($8358, bank 0D): draw all 3 boss sprite groups into OAM ──────────
 * Orchestrates 3 calls to mm2_boss_sprite_draw_l83ac (groups of 21, 13, 7
 * sprites) advancing OAM index and ROM-table index between calls.
 * For each group (z03=2→0): if obj_flags[0]!=0 set tile to $80 (or $81 if
 *   znmi_frame bit2 clear); add delta to obj_x_lo/x_hi[z03+1] (with carry);
 *   call draw; advance x_idx by 2×count, y_oam by 4×count; z00++.
 * ROM tables L83A3/L83A6/L83A9 at $83A3/$83A6/$83A9 in bank 0D.
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l8358_count[3]  = {0x07u, 0x0Du, 0x15u};
static const uint8_t k_l8358_xlo_d[3]  = {0x00u, 0x47u, 0x41u};
static const uint8_t k_l8358_xhi_d[3]  = {0x04u, 0x01u, 0x00u};

void mm2_boss_sprite_all_l8358(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t y_oam = 0x50u, x_idx = 0u, z00 = 0x30u;
    int     z03;
    for (z03 = 2; z03 >= 0; z03--) {
        uint16_t carry;
        if (frame->obj_flags_0420[0] != 0u) {
            z00 = (nmi->znmi_frame & 0x04u) ? 0x80u : 0x81u;
        }
        carry = (uint16_t)frame->obj_x_lo_0480[(uint8_t)z03 + 1u] + k_l8358_xlo_d[z03];
        frame->obj_x_lo_0480[(uint8_t)z03 + 1u] = (uint8_t)carry;
        frame->obj_x_hi_0460[(uint8_t)z03 + 1u] += k_l8358_xhi_d[z03] + (uint8_t)(carry >> 8);
        mm2_boss_sprite_draw_l83ac(frame, x_idx, y_oam, z00,
                                    k_l8358_count[z03],
                                    frame->obj_x_hi_0460[(uint8_t)z03 + 1u]);
        x_idx = (uint8_t)(x_idx + 2u * k_l8358_count[z03]);
        y_oam = (uint8_t)(y_oam + 4u * k_l8358_count[z03]);
        z00++;
    }
}

/* ── L95D7_t04 ($95D7, bank 0E): type-$04 object handler ─────────────────────
 * Proximity missile: fires when |player_y - obj_y| <= 2.
 * Phase 1 (xvel_lo==0): if |y0-yx| < 3 or >= $FE → call LEFEE then init.
 *   If |y0-yx| in [3..$FD]: only call LEEBA.
 * Init (state==0): state=11; load velocity from L963E[link&7]/L9646[link&7];
 *   if link in [4..11]: negate yvel (2's complement), yvel_hi=$FF if nonzero;
 *   link = (link+1) & $0F.
 * Each frame: dec state.
 * ROM tables: L963E ($963E bank 0E) xvel[8], L9646 ($9646 bank 0E) yvel[8].
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l95d7_xvel[8] = {0x17u,0x5Eu,0xADu,0xE3u,0xE3u,0xADu,0x5Eu,0x17u};
static const uint8_t k_l95d7_yvel[8] = {0xF5u,0xE3u,0xADu,0x5Eu,0x5Eu,0xADu,0xE3u,0xF5u};

bool mm2_type04_update_l95d7(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    bool run_sm = true;

    /* type $04 (M-445 fish) dispatched SECONDARY (L925B): own Y=obj_2_y_hi_04b0,
     * state=obj_size_04f0, link=obj_dead_0120, velocity via v_* accessors.
     * Reading pool-A state meant the launch-velocity init never ran, so the
     * fish sat frozen at its spawn point instead of swimming toward the player. */
    uint8_t  sec     = frame->obj_dispatch_secondary;
    uint8_t *p_state = sec ? &frame->obj_size_04f0[slot]   : &frame->obj_state_04e0[slot];
    uint8_t *p_link  = sec ? &frame->obj_dead_0120[slot]   : &frame->obj_link_0110[slot];
    uint8_t  own_y   = sec ? frame->obj_2_y_hi_04b0[slot]  : frame->obj_y_hi_04a0[slot];

    if (*v_xlo(frame, slot) == 0u) {
        uint8_t dy = (uint8_t)(frame->obj_y_hi_04a0[0] - own_y);
        if (dy >= 3u && dy < 0xFEu) {
            run_sm = false;
        } else {
            mm2_facing_dist_lefee(frame, slot);
        }
    }
    if (run_sm) {
        if (*p_state == 0u) {
            uint8_t link     = *p_link;
            uint8_t y        = link & 0x07u;
            uint8_t yvel_orig = k_l95d7_yvel[y];
            *p_state           = 0x0Bu;
            *v_xhi(frame, slot) = 0u;
            *v_yhi(frame, slot) = 0u;
            *v_xlo(frame, slot) = k_l95d7_xvel[y];
            *v_ylo(frame, slot) = yvel_orig;
            if (link >= 4u && link < 0x0Cu) {
                uint8_t neg = (uint8_t)(~yvel_orig + 1u);
                *v_ylo(frame, slot) = neg;
                *v_yhi(frame, slot) = (neg == 0u) ? 0u : 0xFFu;
            }
            *p_link = (uint8_t)((link + 1u) & 0x0Fu);
        }
        (*p_state)--;
    }
    return mm2_object_step_leeba(frame, nmi, slot, cbs);
}

/* ── LA51D ($A51D, bank 0D): set PPU mask/ctrl bits for gameplay display ─────
 * ROM: lda $F8; ora #$18; sta $F8; lda $F7; ora #$80; sta $F7/$2000; rts
 * Model: update NMI shadow registers only (zppu_mask, zppu_ctrl).
 * ---------------------------------------------------------------------------*/
void mm2_ppu_enable_gameplay_la51d(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    (void)frame;
    nmi->zppu_mask = (uint8_t)(nmi->zppu_mask | 0x18u);
    nmi->zppu_ctrl = (uint8_t)(nmi->zppu_ctrl | 0x80u);
}

/* ── LA52D ($A52D, bank 0D): set baseline PPU ctrl/mask shadows ──────────────
 * ROM: lda #$10; sta $F7/$2000; lda #$06; sta $F8/$2001; rts
 * Model: update NMI shadow registers only (zppu_ctrl, zppu_mask).
 * ---------------------------------------------------------------------------*/
void mm2_ppu_reset_shadow_la52d(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    (void)frame;
    nmi->zppu_ctrl = 0x10u;
    nmi->zppu_mask = 0x06u;
}

/* ── LA577 ($A577, bank 0E): copy 12-byte pattern entry to $0356-$0361 ──────
 * Entry A selects one of 12-byte rows in LA5D6 table (index = A*12).
 * Then increments obj_xvel_lo_0620[slot], checks ==4 for deactivation,
 * sets state=8 and decrements once before return.
 * ROM tail shared with LA55A/LA5AB/LA5B8/LA5C5 via LA598/LA5A2/LA5A7.
 * ---------------------------------------------------------------------------*/
/* $A5D6, 12 bytes per row.  Row 6 ($A61E) was missing: the array stopped at 72
 * bytes, so a_value == 6 read 12 bytes off the end and painted BG palettes 0-2
 * with whatever followed.  Row 7 ($A62A) is the next routine's opcodes -- the
 * ROM would read those too, so they are transcribed verbatim rather than
 * clamped, and the index is masked so the C read can never go out of bounds. */
/* 96 B, from the player's assets (MM2_ETBL_LA5D6_PATTERN); bound in fl_bind_tables. */
static const uint8_t *k_la5d6_pattern;

static bool l_a598_to_a5a7(MM2FrameState *frame, uint8_t slot, bool do_lsr)
{
    /* $04E0,x / $00F0,x are pool-relative: dispatched SECONDARY (X=16+slot)
     * they land on obj_size_04f0[slot] and obj_0100[slot] respectively.  The
     * type-$25 explosion runs in BOTH pools (primary via LC393/LC10B death
     * scatter, secondary via the L92F0 enemy-explosion table).
     *
     * LA598's `bne LA5A2` skips the LSR/despawn-mark based on the Z flag the
     * CALLER left set: LA577 falls in after `cmp #$04` (LSR iff v_xlo==4); the
     * type-$25 `$0357==$0F` fade path falls in after `cmp #$0F` with Z set (LSR
     * always); the active-$23/$26 paths fall in with A=hp nonzero, Z clear (no
     * LSR).  do_lsr carries that inherited condition. */
    uint8_t  sec     = frame->obj_dispatch_secondary;
    uint8_t *p_state = sec ? &frame->obj_size_04f0[slot] : &frame->obj_state_04e0[slot];
    uint8_t *p_f0    = sec ? &frame->obj_0100[slot]      : &frame->obj_00f0[slot];
    if (do_lsr) {
        MM2_OFLAGS(frame, slot) >>= 1u;
        *p_f0 = 0xFFu;
    }
    *p_state = 8u;
    (*p_state)--;
    return false;
}

void mm2_pattern_load_la577(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, uint8_t a_value)
{
    uint8_t x = (uint8_t)(a_value * 12u);
    uint8_t y;
    /* $A582: lda $A5D6,x / sta $0356,y — 12 bytes = BG palettes 0,1,2 of the
     * LIVE palette (Quick Man's laser-room flash, the Metal Man conveyor rooms
     * and friends).  The frame-side shadow is never uploaded, so route it to
     * nmi->nmi_palette_stream as well. */
    for (y = 0; y < 12u; y++) {
        uint8_t v = k_la5d6_pattern[(uint8_t)(x + y) % (uint8_t)MM2_ETBL_LEN_LA5D6_PATTERN];
        frame->obj_pattern_0356[y] = v;
        if (nmi != NULL) {
            nmi->pal_out_0356[y]       = v;
            nmi->nmi_palette_stream[y] = v;
        }
    }
    (*v_xlo(frame, slot))++;
    (void)l_a598_to_a5a7(frame, slot, *v_xlo(frame, slot) == 4u);
}

/* ── LA55A_t25 ($A55A, bank 0E): type-$25 handler ───────────────────────────
 * If $0357 == $0F, or active type-$23 exists, or active type-$26 exists:
 *   run LA598/LA5A2/LA5A7 tail.
 * Else if state!=0: run LA5A7 tail (dec only).
 * Else: fall into LA577 with A=xvel_lo.
 * ---------------------------------------------------------------------------*/
bool mm2_type25_update_la55a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    (void)cbs;

    /* $A55A: lda $0357; cmp #$0F — read the live palette byte, which is what
     * LA577/LC427/the room load actually write. */
    if (((nmi != NULL) ? nmi->pal_out_0356[1]
                       : frame->obj_pattern_0356[1]) == 0x0Fu) {
        /* Fade path: cmp #$0F left Z set → LA598 always LSRs. */
        return l_a598_to_a5a7(frame, slot, true);
    }
    if (mm2_find_active_secondary_lf010(frame, 0x23u) != 0xFFu) {
        /* Active $23 found: A=hp nonzero, Z clear → LA598 skips the LSR. */
        return l_a598_to_a5a7(frame, slot, false);
    }
    if (mm2_find_active_secondary_lf010(frame, 0x26u) != 0xFFu) {
        return l_a598_to_a5a7(frame, slot, false);
    }
    {
        uint8_t *p_state = frame->obj_dispatch_secondary
                               ? &frame->obj_size_04f0[slot]
                               : &frame->obj_state_04e0[slot];
        if (*p_state != 0u) {
            (*p_state)--;
            return false;
        }
    }

    mm2_pattern_load_la577(frame, nmi, slot, *v_xlo(frame, slot));
    return false;
}

/* ── LA5AB_t26 ($A5AB, bank 0E): type-$26 handler ───────────────────────────
 * state!=0: dec state and return.
 * else: A=xvel_lo+3, then enter LA577.
 * ---------------------------------------------------------------------------*/
bool mm2_type26_update_la5ab(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi;
    (void)cbs;

    {
        uint8_t *p_state = frame->obj_dispatch_secondary
                               ? &frame->obj_size_04f0[slot]
                               : &frame->obj_state_04e0[slot];
        if (*p_state != 0u) {
            (*p_state)--;
            return false;
        }
    }
    mm2_pattern_load_la577(frame, nmi, slot, (uint8_t)(*v_xlo(frame, slot) + 3u));
    return false;
}

/* ── LA5B8_t27 ($A5B8, bank 0E): type-$27 handler ───────────────────────────
 * state!=0: dec state and return.
 * else: A=xvel_lo^3, then enter LA577.
 * ---------------------------------------------------------------------------*/
bool mm2_type27_update_la5b8(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi;
    (void)cbs;

    {
        uint8_t *p_state = frame->obj_dispatch_secondary
                               ? &frame->obj_size_04f0[slot]
                               : &frame->obj_state_04e0[slot];
        if (*p_state != 0u) {
            (*p_state)--;
            return false;
        }
    }
    mm2_pattern_load_la577(frame, nmi, slot, (uint8_t)(*v_xlo(frame, slot) ^ 0x03u));
    return false;
}

/* ── LA5C5_t28 ($A5C5, bank 0E): type-$28 handler ───────────────────────────
 * state!=0: dec state and return.
 * else: A=(xvel_lo^3)+3, then enter LA577.
 * ---------------------------------------------------------------------------*/
bool mm2_type28_update_la5c5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi;
    (void)cbs;

    {
        uint8_t *p_state = frame->obj_dispatch_secondary
                               ? &frame->obj_size_04f0[slot]
                               : &frame->obj_state_04e0[slot];
        if (*p_state != 0u) {
            (*p_state)--;
            return false;
        }
    }
    mm2_pattern_load_la577(frame, nmi, slot,
                            (uint8_t)((*v_xlo(frame, slot) ^ 0x03u) + 3u));
    return false;
}

