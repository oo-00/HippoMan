/* mm2_boss_handlers.inc — robot-master + Wily boss state machines, boss
 * death/dispatch/intro/fight/trigger, extracted from mm2_frame_loop.c. NOT a
 * standalone TU: #included once by mm2_frame_loop.c. Do not compile directly. */

/* ---------------------------------------------------------------------------
 * L8DF0 ($8DF0, bank 0B): boss immune-timer check.
 *
 * ROM: lda $05A8; beq L8DF9
 *      jsr LA14F; rts
 * L8DF9: jsr LA146; lda $02; cmp #$01; bne L8E07
 *      lda #$12; sta $05A8
 * L8E07: rts
 *
 * If z05a8_obj_bank (immune timer) is non-zero: call mm2_boss_update_la14f,
 * return. Else: call mm2_boss_contact_la146; if z02==1 set immune timer
 * to $12 (18 frames).
 * ---------------------------------------------------------------------------*/
void mm2_boss_immune_l8df0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L8DF9: jsr LA146 */
    if (mm2_boss_contact_la146(frame, nmi, nmi_io, cbs)) {
        /* carry set = hit; lda $02 already reflects z02 in the called fn.
         * In ROM: bcc over the sta → set immune timer only if z02==1. */
        if (frame->z02_boss_hit == 1u) {
            nmi->z05a8_obj_bank = 0x12u;
        }
    }
}

/* ---------------------------------------------------------------------------
 * LA08B ($A08B, bank 0B): boss death explosion sequence.
 *
 * Advances z05a7_obj_hi through three stages ($FD / $FE / $FF):
 *   < $FD: lsr $0421; inc $05A7; rts
 *   = $FD: inc $05A7; sta $05A9 = $FD; push track $15; rts
 *   = $FE: dec $05A9; if nonzero → rts; else inc $05A7; $05A9 = $D0
 *           if $05A9 < $40: fall to LA0DC
 *           if $05A9 = $40: dec $05A9; set $0400[0]=$26, clear $06A0/$0680;
 *                           $2C=$0B; push track $3A
 *           LA0DC: if $06A0==3: if $0420 bit7 set: sub $08 from $04A0; if borrow lsr $0420
 *   = $FF (>$FE): dec $05A9; if nonzero → rts; else set $B1=$FF (game-over)
 *
 * ROM: lsr $0421; lda $05A7; cmp #$FD; bcs LA099
 *      inc $05A7; rts
 * LA099: bne LA0A9
 *      inc $05A7; lda #$FD; sta $05A9; lda #$15; jsr LC051; rts
 * LA0A9: cmp #$FE; bne LA0BA
 *      dec $05A9; bne LA0FF
 *      inc $05A7; lda #$D0; sta $05A9
 * LA0BA: lda $05A9; cmp #$40; bcc LA0DC; bne LA0F6
 *      dec $05A9; lda #$26; sta $0400; lda #$00; sta $06A0; sta $0680
 *      lda #$0B; sta $2C; lda #$3A; jsr LC051
 * LA0DC: lda $06A0; cmp #$03; bne LA0FF
 *      lda $0420; bpl LA0F6
 *      sec; lda $04A0; sbc #$08; sta $04A0; bcs LA0FF; lsr $0420
 * LA0F6: dec $05A9; bne LA0FF; lda #$FF; sta $B1
 * LA0FF: rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_death_la08b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    (void)cbs;

    /* lsr $0421: decay flags on second slot */
    frame->obj_flags_0420[1] >>= 1u;

    if (nmi->z05a7_obj_hi < 0xFDu) {
        /* stage 0: just advance timer */
        nmi->z05a7_obj_hi++;
        return;
    }

    if (nmi->z05a7_obj_hi == 0xFDu) {
        /* LA099: reached $FD — start explosion phase */
        nmi->z05a7_obj_hi++;              /* now = $FE */
        nmi->z05a9_obj_lo = 0xFDu;
        mm2_track_queue_push_lc051(frame, 0x15u);
        return;
    }

    if (nmi->z05a7_obj_hi == 0xFEu) {
        /* LA0A9: decrement explosion countdown */
        nmi->z05a9_obj_lo--;
        if (nmi->z05a9_obj_lo != 0u) {
            goto la0ff;
        }
        /* countdown reached 0: move to next sub-stage */
        nmi->z05a7_obj_hi++;              /* now = $FF */
        nmi->z05a9_obj_lo = 0xD0u;
    }

    /* LA0BA: lda $05A9; cmp #$40 */
    if (nmi->z05a9_obj_lo < 0x40u) {
        goto la0dc;
    }
    if (nmi->z05a9_obj_lo == 0x40u) {
        /* == $40: trigger explosion effects */
        nmi->z05a9_obj_lo--;
        frame->obj_type_0400[0]   = 0x26u;
        frame->obj_anim_06a0[0]   = 0u;
        frame->obj_draw_0680[0]   = 0u;
        frame->z2c_stage_clear    = 0x0Bu;
        mm2_track_queue_push_lc051(frame, 0x3Au);
        goto la0dc;
    }
    /* > $40: LA0F6 path */
    goto la0f6;

la0dc:
    /* LA0DC: periodic sink */
    if (frame->obj_anim_06a0[0] != 3u) {
        goto la0ff;
    }
    if (frame->obj_flags_0420[0] & 0x80u) {
        /* bit7 set: sink boss Y by 8/frame and HOLD the $05A9 countdown (ROM
         * SBC #$08 / BCS $A0FF) until the subtract borrows (Y < 8); then clear
         * bit7 and let the countdown resume.  Falling through here instead of
         * holding made the death end ~22 frames early (weapon-get desync). */
        uint8_t y = frame->obj_y_hi_04a0[0];
        frame->obj_y_hi_04a0[0] = (uint8_t)(y - 0x08u);
        if (y >= 0x08u) {
            goto la0ff;
        }
        frame->obj_flags_0420[0] >>= 1u;   /* lsr $0420 */
    }
la0f6:
    nmi->z05a9_obj_lo--;
    if (nmi->z05a9_obj_lo == 0u) {
        nmi->zb1_stage = 0xFFu; /* game-over flag */
    }
la0ff:
    ;
}

/* ---------------------------------------------------------------------------
 * L9FD3 ($9FD3, bank 0B): boss-stage dispatch / death-phase handler.
 *
 * Dispatch path (zb3_stage_type >= 8):
 *   ROM computes X = zb3_stage_type − 8, loads target address from LA100/LA106
 *   dispatch tables (6 entries), and does JMP ($0008) to the chosen handler.
 *   C model: calls boss_stage_handler(frame, nmi, handler_user) with the full
 *   frame state; the callback is responsible for dispatching on zb3_stage_type.
 *
 * Non-dispatch path (zb3_stage_type < 8):
 *   Manages the progressive boss-death explosion, spawning and placing 2 debris
 *   projectiles per tick (slots 1→0, using $C1D8/$C1E0/$C1E8 fixed-bank offset
 *   tables indexed by z05a7_obj_hi & 7).  When z05a7_obj_hi reaches $10 it
 *   multi-inits 28 explosion slots (LC3A8), pushes audio tracks $41/$FF, and
 *   (if zone == $0C) spawns a special slot-$0E projectile and, if zbc != $FF,
 *   sets zb1_stage = 0 to signal stage exit.
 *   If z05a7_obj_hi >= $10 on entry, tails to mm2_boss_death_la08b.
 *
 * boss_stage_handler: NULL-safe callback for the dispatch path (zb3 >= 8).
 * handler_user:       opaque context pointer passed to boss_stage_handler.
 * ---------------------------------------------------------------------------*/

/* Position-offset tables in fixed bank ($C1D8/$C1E0/$C1E8), 8 entries each. */
static const uint8_t k_l9fd3_yhi_c1d8[8] = {
    0xF8u, 0x08u, 0xFBu, 0x05u, 0x00u, 0x00u, 0x05u, 0xFBu
};
static const uint8_t k_l9fd3_xhi_c1e0[8] = {
    0x00u, 0x00u, 0xFBu, 0x05u, 0xFBu, 0x08u, 0xFBu, 0x05u
};
static const uint8_t k_l9fd3_xpg_c1e8[8] = {
    0x00u, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u
};

/* Boss Gauntlet: replace the death animation's WARP with the gauntlet's own
 * exit -- drops plus a door to walk into.  Called when the fade has finished
 * ($B2 back to 0) but LA08B has not yet run.
 *
 * MM2_GA_FORCE_EXIT drives this headlessly after N frames in a boss room, so
 * the post-death state can be measured without beating a boss by hand.  Four
 * rounds of playtesting went into finding what this has to reset; a harness is
 * cheaper than a fifth. */
static void mm2_zone0a_pal_fix_l9155(MM2FrameState *frame,
                                     MM2ResetNmiState *nmi,
                                     const uint8_t *src3);

static void mm2_gauntlet_take_exit(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;   /* the redraw that needed it is gone -- see below */

            frame->ga_exit_placed = 1u;

            /* REDRAW the room, and reset the column cursor with it.
             *
             * The fade only blacks the PALETTE: the dozer's tiles stay in the
             * nametable and stay SOLID, so the player ends a fight sealed
             * inside an invisible tank.  A real trace showed exactly that --
             * px pinned at $6F for 240 frames with input arriving and the state
             * machine cycling, while every later room moved freely.
             *
             * An earlier attempt at this redraw punched holes in the floor
             * (a pit death).  The missing piece was z1a_tile_col: L80AB sets it
             * to $20 right AFTER its two column fills, and the fight has since
             * moved it, so refilling without resetting it wrote at the wrong
             * offsets.  Reset it the way stage-init does.
             *
             * With the tiles actually gone the room can also have its real
             * palette back, so this restores the full measured one rather than
             * leaving the fade's black. */
            if (frame->collision_bank_16k != NULL) {
                mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                                      frame->collision_bank_16k, 0x4000u,
                                      frame->ga_room_page);
                mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                                      frame->collision_bank_16k, 0x4000u,
                                      (uint8_t)(frame->ga_room_page + 1u));
                frame->z1a_tile_col = 0x20u;   /* L80AB's own post-fill reset */
            }
            if (cbs != NULL && cbs->ga_load_sprite_chr != NULL) {
                cbs->ga_load_sprite_chr(frame, nmi, cbs->user);
            }

            /* (superseded note) NO REDRAW, and NO BG palette restore.
             *
             * The redraw (two L907D column fills) was meant to erase the dozer
             * from the nametable, but by this point the room is already drawn
             * and the fight has moved the scroll/column state -- so refilling
             * punched holes in it.  One of those holes was the floor under the
             * player, who then fell onto a tile that classifies as a pit and
             * took the stage-restart path: z2c back to 0, which this codebase
             * already documents as "would trap the player forever waiting for
             * the teleport-in animation".  That was the freeze, and the
             * "random rectangle missing from the floor" was the same bug seen
             * from the other side.
             *
             * The fade itself is the despawn -- it walks the LIVE palette down
             * to black, and the dozer goes with it.  So keep the faded BG
             * palette and restore only the SPRITE rows (16..31), which is what
             * makes the player, the drops and the door visible again in an
             * otherwise darkened room. */
            if (cbs != NULL && cbs->ga_restore_sprite_pal != NULL) {
                cbs->ga_restore_sprite_pal(frame, nmi, cbs->user);
            }

            /* WILY 3 ONLY: black out BG palette 1 for the rest of this room.
             *
             * That palette is what the weapon menu's box is drawn on (its
             * attribute is $55), and this is the one arena whose $40/$41 are
             * stage graphics rather than the menu's box tiles -- so the box
             * comes out as a patch of the room's pattern.  The ROM never has
             * to care: it warps you out, and its own $9155/$9337 fix exists to
             * give that box sensible colours for the brief time it can be
             * seen.  This mode parks the player here after the kill, which is
             * exactly when a weapon gets switched.
             *
             * Written through the same routine the ROM's fix uses, because the
             * live palette alone is not enough: LC427 cycles BG palette 1 back
             * out of pal_table_0376's three animation frames, so a write that
             * skips those is undone within a few frames.  That is why setting
             * the measured room palette did nothing.
             *
             * Measured before changing it: after this fight, NO cell in either
             * nametable draws a non-blank tile on BG palette 1, so nothing but
             * the box changes colour. */
            if (frame->z2a_zone == 0x0Au) {
                static const uint8_t k_ga_pal1_black[3] =
                    { 0x0Fu, 0x0Fu, 0x0Fu };
                mm2_zone0a_pal_fix_l9155(frame, nmi, k_ga_pal1_black);
            }

            /* Retire the boss.  Its object slots are still live, so its parts
             * keep animating (the dozer's jaw) and its HP bar keeps being drawn
             * from a stale slot -- the bar "refilling to one bar".  In the ROM
             * LA08B's exit path is what tears these down; the gauntlet skips
             * LA08B, so it has to do it here.  Slot 0 is the PLAYER and is left
             * alone; the door goes into secondary slot $0F afterwards. */
            {
                uint8_t sl;
                for (sl = 1u; sl < 16u; sl++) {
                    frame->obj_flags_0420[sl] = 0u;   /* primary  */
                    frame->obj_hp_0430[sl]    = 0u;   /* secondary */
                    frame->obj_draw_0680[sl]  = 0u;
                    frame->obj_anim_06a0[sl]  = 0u;
                }
                /* The boss HP BAR is drawn from $06C1 (obj_spawn_06c0[1]);
                 * clearing the object slots alone left it showing one bar. */
                frame->obj_spawn_06c0[1] = 0u;
            }

            /* END THE FADE ON BLACK, which the ROM does and I was skipping.
             *
             * L9382 strobes $0366 during the fade and its LAST write is the
             * WHITE one ($30).  What pins it back to black is
             * `mm2_pal_0366_set(frame, nmi, $0F)` -- and that lives in the very
             * branch of L9122 this takeover intercepts, so breaking in before
             * it left the screen on the white strobe with the dead dozer
             * showing as a silhouette against it.  The port's own comment on
             * that line says exactly this: "the death fade must END on black".
             *
             * With the BG palette black the dozer's tiles are black-on-black,
             * which is how the ROM makes it disappear without erasing it. */
            mm2_pal_0366_set(frame, nmi, 0x0Fu);

            /* Clear any pending pickup latch BEFORE the door exists.
             *
             * $AD holds the type of the last thing touched, and L82D5 applies
             * it on a later pass.  The boss death leaves it set, so the moment
             * the $7D door was spawned the stale latch was applied as if the
             * player had already stepped on it: the chain fired instantly and
             * warped to the NEXT boss's arena, whose own teleport-in state is
             * why control never came back.  Measured -- the force harness shows
             * ga_boss_override jumping from $0B to $02 within a frame of the
             * takeover. */
            frame->zad_pickup_latch = 0u;

            /* MM2_GA_TEST_HURT=<hex>: drive health down at the takeover so a
             * harness run can OBSERVE a pickup landing.  The gauntlet loadout
             * hands out full health and full weapon energy, so a large-health
             * or large-energy drop fills nothing and L82EC returns at once --
             * every earlier "drops do not work" measurement was taken against
             * a player who had nothing to refill. */
            {
                const char *hurt = getenv("MM2_GA_TEST_HURT");
                if (hurt != NULL && hurt[0] != '\0') {
                    uint8_t hv = (uint8_t)strtol(hurt, NULL, 16);
                    frame->obj_spawn_06c0[0]  = hv;
                    frame->z9b_energy_table[1] = hv;
                    frame->z9b_energy_table[2] = hv;
                    frame->z9b_energy_table[3] = hv;
                }
            }

            /* $BD = 0 -- THE reason drops could not be collected and no boss
             * after the first could hurt the player.
             *
             * $BD is the ROM's stage-EXIT transition counter: LC1F0 does
             * `inc $BD` on the way out of a cleared stage, spins in LC819
             * until $B1 == $FF, then clears it and leaves for the stage-select.
             * While it is nonzero LE55A returns at its second gate, which
             * suppresses ALL player/object contact -- damage and pickups alike,
             * since one routine serves both.  That suppression is correct for a
             * stage that is tearing down.
             *
             * This takeover stands in for that exit: it keeps the player in the
             * room instead of leaving the stage, so the ROM never reaches its
             * own $BD = 0 and the flag stays set for the rest of the run.
             * Measured from a playtest trace: contact worked for 1200 frames of
             * the first fight (BD=00, 110 touches, health falling), then the
             * boss died, BD went to 01, and touches stopped dead at 116 -- with
             * every later refusal on the $BD gate, 382 of them against the drops
             * alone, and 270 in the NEXT arena where nothing was ever
             * contact-tested at all.
             *
             * No harness here caught it: MM2_GA_FORCE_EXIT calls this function
             * directly and never runs LC1F0, so the shortcut skipped the one
             * instruction that causes the bug. */
            frame->zbd_transition  = 0u;

            /* MM2_GA_TEST_POS=<pxhex>,<pyhex>: stand the player somewhere
             * specific at the takeover.  The reported sink happens at px $D8 --
             * on top of the block that is solid from $84 to $9C in that column
             * -- and putting him there is how that gets reproduced without
             * beating the boss by hand. */
            {
                const char *tp2 = getenv("MM2_GA_TEST_POS");
                if (tp2 != NULL && tp2[0] != '\0') {
                    unsigned long tx = strtoul(tp2, NULL, 16);
                    const char *comma = strchr(tp2, ',');
                    frame->obj_x_hi_0460[0] = (uint8_t)tx;
                    if (comma != NULL) {
                        frame->obj_y_hi_04a0[0] =
                            (uint8_t)strtoul(comma + 1, NULL, 16);
                    }
                }
            }

            /* MM2_GA_TEST_FLAGS=<hex>: set the player's flags at the takeover,
             * so a reported facing ($80 = bit6 clear) can be reproduced. */
            {
                const char *tf3 = getenv("MM2_GA_TEST_FLAGS");
                if (tf3 != NULL && tf3[0] != '\0') {
                    frame->obj_flags_0420[0] =
                        (uint8_t)strtoul(tf3, NULL, 16);
                }
            }

            /* Hand control back.  $AA is the freeze -- L84EE returns early while
             * bit2 is set, which is why Mega Man stood locked in place. */
            nmi->zaa               = 0u;
            /* zb1_stage = 0, not 1.  LCF5D draws the boss energy bar whenever
             * $B1 != 0 -- so a 1 kept an empty gauge on screen after the boss
             * was gone, which is the "one visible bar of boss HP".  LC808's
             * loop runs while $B1 < 2, so zero keeps it alive just as well and
             * drops the bar.  ($B1 == 0 also makes LC5A9 return early and lets
             * LF25A's enemy drops work, both of which suit a cleared room.) */
            nmi->zb1_stage         = 0u;
            /* $2C = 3, the interactive WALK state -- not 0.
             *
             * State 0 is TELEPORT-IN: it waits for obj_anim_06a0[0] to reach 4
             * and only then advances to 3.  Setting 0 here left the player
             * parked in it forever -- gravity still pulled him to the floor, so
             * he looked unfrozen, but nothing read the joypad.  L84EE gates the
             * buster on $2C in 3..$0A, which is the range that means
             * "interactive"; 3 is the plain ground state. */
            frame->z2c_stage_clear = 0x03u;
            frame->z36_seq_ctr     = 0u;

            /* DOOR FIRST, then the drops.  LF159 allocates by scanning slots
             * 15 down to 0, so it hands out $0F first -- and the door is
             * spawned directly INTO $0F, which overwrote the drop that had just
             * been placed there.  That is the vanishing energy pickup.  Spawning
             * the door first leaves $0F occupied, so LF159 skips it. */
            frame->z2b_spawn_timer = 0u;
            mm2_spawn_projectile_lf160(frame, nmi, 0x7Du, 0x0Fu, cbs);
            /* Door on the far side FROM THE PLAYER, never on top of him.
             *
             * A fixed right-hand door at $D8 was spawning one pixel from him
             * (measured: px=$D7, doorx=$D8), so LE55A latched $7D the instant
             * it existed -- the chain fired immediately and warped to the next
             * arena, whose teleport-in state is what looked like "inputs never
             * come back".  Where he ends up standing when a boss dies is not
             * something this code gets to assume, so pick the opposite side and
             * the separation holds wherever he is.  The drops at $60/$A0 sit
             * between, so they are collected on the way. */
            if (frame->ga_door_fixed_x != 0u) {
                /* This arena pins its door.  The Mecha Dragon owns the whole
                 * upper screen, so its door sits low and right -- out of the
                 * dragon's path -- instead of being placed from wherever the
                 * player happened to be standing when it died. */
                frame->obj_2_x_hi_0470[0x0Fu] = frame->ga_door_fixed_x;
                frame->obj_2_y_hi_04b0[0x0Fu] = frame->ga_door_fixed_y;
                /* ...unless he is standing in it: the door the room's
                 * mirror image away, so it never takes him on to the next
                 * fight before he has had the drops to choose from
                 * (docs/BOSS_GAUNTLET_PLAN.md §11; the dragon's room enters
                 * him at x $D0, its door at $D8).  The probe below checks it. */
                {
                    uint8_t px0 = frame->obj_x_hi_0460[0];
                    uint8_t d0  = (uint8_t)((px0 > frame->ga_door_fixed_x)
                                    ? (px0 - frame->ga_door_fixed_x)
                                    : (frame->ga_door_fixed_x - px0));
                    if (d0 < 0x20u) {
                        frame->obj_2_x_hi_0470[0x0Fu] = (uint8_t)(0x100u - frame->ga_door_fixed_x);
                    }
                }
            } else {
                /* $28 / $D8 are a WIDE room's positions.  A narrow one needs
                 * its own pair or the same rule puts the door in a wall --
                 * Picopico-kun's shaft is open only between $30 and $DF, which
                 * swallows $28 whole and leaves $D8's 16px width flush against
                 * the right wall.  See MM2GauntletRoom.door_lo/door_hi. */
                uint8_t dlo = (frame->ga_door_lo != 0u) ? frame->ga_door_lo : 0x28u;
                uint8_t dhi = (frame->ga_door_hi != 0u) ? frame->ga_door_hi : 0xD8u;
                frame->obj_2_x_hi_0470[0x0Fu] =
                    (uint8_t)((frame->obj_x_hi_0460[0] < 0x80u) ? dhi : dlo);
                /* On the floor under it, as every gauntlet room's door
                 * (§12): $AB is Wily 5's height over a floor at $C0, and the
                 * Alien's floor is $D0 -- his door hung 25 px over it, its
                 * contact a jump away from where a door would be drawn. */
                frame->obj_2_y_hi_04b0[0x0Fu] =
                    mm2_ga_door_floor_y(frame, frame->obj_2_x_hi_0470[0x0Fu], 0xABu);
            }
            /* Remember it for the port-side contact test -- type $7D has no
             * stepper in this port, so nothing else will notice a touch. */
            frame->ga_door_x = frame->obj_2_x_hi_0470[0x0Fu];
            frame->ga_door_y = frame->obj_2_y_hi_04b0[0x0Fu];

            /* MAKE THE DOOR UNMATCHABLE BY THE TILE-COLLISION PROBE.
             *
             * s_lcba2_collision scans the hitbox candidates first and returns a
             * MATCHING candidate's obj_size_04f0 as the collision class,
             * without ever consulting the level geometry.  This door spawns with
             * its mask AND compare bytes at zero, so `(x & 0) != 0` and
             * `(y & 0) != 0` are never true: it matches EVERY probe in the room
             * and answers size 0, which means "not solid".  One object, and the
             * floor stops existing everywhere -- which is the fall through the
             * floor.  Measured: the player's own foot probes read $01/$01 on the
             * takeover frame and $00/$00 from the next frame onward, while an
             * independent level-geometry probe still saw the floor, because that
             * probe skips the hitbox scan.
             *
             * Zero mask with a NON-ZERO compare makes the test always fail,
             * which is exactly how the ROM's own drops sit in this list
             * harmlessly (m00/01).  Clearing bit 4 of its flags was tried
             * first, on the theory that LCB8C's bit-7-and-4 rule builds the
             * list: it does nothing, because the door's flags are $C1 and
             * already have bit 4 clear -- so something other than LCB8C put it
             * in the table, and the table is not rebuilt every frame.
             *
             * These four bytes alias the secondary velocity fields, which this
             * door does not use: type $7D has no stepper in this port. */
            frame->obj_hitbox_mask_0610[0x0Fu]  = 0x00u;
            frame->obj_hitbox_x_cmp_0650[0x0Fu] = 0x01u;
            frame->obj_hitbox_x_ref_0630[0x0Fu] = 0x00u;
            frame->obj_hitbox_y_cmp_0670[0x0Fu] = 0x01u;

            /* THE DOOR MUST NOT SPAWN IN A WALL.
             *
             * Two rooms have now placed it inside solid geometry, both found
             * only by someone playing the mode, so it gets a check: probe the
             * door's own 16x16 footprint against the room and report.  The
             * sweep greps for this, so every room the tape reaches is covered
             * without needing its walls written down anywhere. */
            {
                uint8_t dx = frame->obj_2_x_hi_0470[0x0Fu];
                uint8_t dy = frame->obj_2_y_hi_04b0[0x0Fu];
                uint8_t sx, sy, hits = 0u;
                for (sy = 0u; sy < 2u; sy++) {
                    for (sx = 0u; sx < 2u; sx++) {
                        uint8_t px2 = (uint8_t)(dx - 8u + sx * 0x0Fu);
                        uint8_t py2 = (uint8_t)(dy - 8u + sy * 0x0Fu);
                        if (mm2_wall_collision_lcbc3(frame, px2,
                                frame->z20_scroll_x_hi, py2, 0u,
                                frame->collision_bank_16k) != 0u) {
                            hits++;
                        }
                    }
                }
                fprintf(stderr, "GA_DOORCHECK: boss=%02X door=%02X,%02X "
                                "solid_corners=%u %s\n",
                        frame->ga_boss_override, dx, dy, hits,
                        (hits == 0u) ? "clear" : "IN A WALL");
            }

            if (cbs != NULL && cbs->ga_boss_defeated != NULL) {
                cbs->ga_boss_defeated(frame, nmi, cbs->user);
            }
            if (getenv("MM2_GA_EXITPROBE")) {
                fprintf(stderr, "GA_EXIT placed: zaa=%02X z2c=%02X zb1=%02X "
                                "z23=%02X z27=%02X\n",
                        nmi->zaa, frame->z2c_stage_clear, nmi->zb1_stage,
                        frame->z23_joy1, frame->z27_anim_phase);
            }
            
    if (getenv("MM2_GA_TRACE") != NULL || getenv("MM2_GA_EXITPROBE") != NULL) {
        frame->ga_exit_probe_on = 1u;
        frame->ga_trace_frames  = 0u;
        fprintf(stderr, "GA_EXIT placed: zaa=%02X z2c=%02X zb1=%02X z23=%02X "
                        "bossHP=%02X playerHP=%02X subweapon=%02X\n",
                nmi->zaa, frame->z2c_stage_clear, nmi->zb1_stage,
                frame->z23_joy1, frame->obj_spawn_06c0[1],
                frame->obj_spawn_06c0[0], frame->za9_sub_weapon_slot);
    }
}

void mm2_boss_stage_dispatch_l9fd3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs,
                                    MM2SimpleFn boss_stage_handler,
                                    void *handler_user)
{
    uint8_t z02, z01;

    if (frame == NULL || nmi == NULL) { return; }

    /* 9FD3: sec; lda $B3; sbc #$08; bcc $9FE8
     * Dispatch if zb3_stage_type >= 8 (no borrow → carry set). */
    if (frame->zb3_stage_type >= 0x08u) {
        /* ── Boss Gauntlet: break out BEFORE the death animation's warp ─────
         * The fade (L9122 for $B3 $08/$0A) is the "despawn": it steps the LIVE
         * palette down $10 every 16 frames until the arena is black, and the
         * dozer goes with it.  Only when $B2 reaches 0 does it pin the palette
         * and call LA08B -- and LA08B is the WARP ($B1 = $FF, stage exit).
         *
         * The previous attempt hooked on zb1_stage >= 2, which is what LA08B
         * SETS, so it fired after the warp had already happened: the dozer
         * stayed drawn, the room kept a dead palette, and the player stayed
         * frozen.  Break in at $B2 == 0 instead -- fade complete, LA08B not yet
         * run -- and never call the handler again, so LA08B never runs at all.
         *
         * ga_fade_seen is required because $B2 == 0 also describes the moment
         * BEFORE the fade starts. */
        if (frame->zb2_step_timer != 0u) {
            frame->ga_fade_seen = 1u;
        }

        if (frame->ga_boss_override != 0u && frame->ga_exit_placed == 0u &&
            frame->ga_fade_seen != 0u && frame->zb2_step_timer == 0u) {
            mm2_gauntlet_take_exit(frame, nmi, nmi_io, cbs);
            return;
        }

        /* Run the fade -- but never again once the gauntlet has taken over, or
         * it keeps streaming every frame (the progressive tile corruption). */
        if (frame->ga_exit_placed == 0u && boss_stage_handler != NULL) {
            boss_stage_handler(frame, nmi, handler_user);
        }
        return;
    }

    /* 9FE8: lda #$00; sta $0681 — clear draw counter for boss slot 1 */
    frame->obj_draw_0680[1] = 0u;

    /* 9FED: lda $05A7; cmp #$10; bcc $9FF7 */
    if (nmi->z05a7_obj_hi >= 0x10u) {
        /* 9FF4: jmp $A08B — boss-death continuation (already passed spawn) */
        mm2_boss_death_la08b(frame, nmi, nmi_io, cbs);
        return;
    }

    /* 9FF7: and #$01; bne $A037 — if bit0(z05a7) clear, spawn debris pair */
    if ((nmi->z05a7_obj_hi & 0x01u) == 0u) {
        /* 9FFB: lda $05A7; and #$07; sta z$02 */
        z02 = (uint8_t)(nmi->z05a7_obj_hi & 0x07u);
        /* A002: ldx #$01 */
        z01 = 1u;

        do {
            uint8_t slot;
            unsigned xhi_sum, xpg_sum, yhi_sum;

            /* A004: stx z$01 — save slot counter
             * A006: lda #$60; jsr $A359 — spawn debris in slot z01 with type $60
             *
             * `stx $01` writes the SHARED scratch byte, and the last iteration
             * leaves $01 = 0 there for whatever reads it next -- LB720 probes at
             * `x +- $01` without setting it.  Mirror it at the store, not at the
             * decrement below, so the value left behind is the ROM's 0 and not
             * the loop's terminating $FF. */
            frame->z01_hit_flag = z01;
            slot = z01;
            mm2_boss_shot_init_la359(frame, nmi, 0x60u, slot, cbs);

            /* After boss_shot_init: Y register = slot (txa;tay inside LA359).
             * A00B: ldx z$02 (offset index); A00D: clc
             * A00E: lda $0461; adc $C1E0,X; sta $0470,Y — x_hi += offset */
            xhi_sum = (unsigned)frame->obj_x_hi_0460[1] +
                      (unsigned)k_l9fd3_xhi_c1e0[z02];
            frame->obj_2_x_hi_0470[slot] = (uint8_t)(xhi_sum);

            /* A017: lda $0441; adc $C1E8,X; sta $0450,Y
             * carry from xhi propagates (no CLC between the two ADCs) */
            xpg_sum = (unsigned)frame->obj_x_page_0440[1] +
                      (unsigned)k_l9fd3_xpg_c1e8[z02] +
                      (uint8_t)(xhi_sum >> 8u);
            frame->obj_2_x_page_0450[slot] = (uint8_t)(xpg_sum);

            /* A020: clc; lda $04A1; adc $C1D8,X; sta $04B0,Y */
            yhi_sum = (unsigned)frame->obj_y_hi_04a0[1] +
                      (unsigned)k_l9fd3_yhi_c1d8[z02];
            frame->obj_2_y_hi_04b0[slot] = (uint8_t)(yhi_sum);

            /* A02A: lda #$01; sta $06B0,Y  ($06B0 = obj_anim_06a0[0x10]) */
            frame->obj_anim_06a0[16u + slot] = 1u;

            /* A02F: inx; stx z$02; A032: ldx z$01; dex; bpl $A004 */
            z02++;
            z01--;
        } while (z01 != 0xFFu);   /* BPL: loop while z01 >= 0 (wraps to $FF) */
    }

    /* A037: inc $05A7 */
    nmi->z05a7_obj_hi++;

    /* A03A: lda $05A7; cmp #$10; bne $A08A */
    if (nmi->z05a7_obj_hi != 0x10u) {
        return;
    }

    /* z05a7 == $10: full explosion initialisation.
     * A041: ldx #$1B; A043-A054: set z08=$0461, z09=$0441, z0a=$04A1, z0b=$60
     * A056: jsr $C3A8 — initialise 28 explosion object slots */
    mm2_multi_slot_init_lc3a8(frame,
                               0x1Bu, 0x0Bu,
                               frame->obj_x_hi_0460[1],
                               frame->obj_x_page_0440[1],
                               frame->obj_y_hi_04a0[1],
                               0x60u);

    /* A059: lda #$41; jsr $C051; A05E: lda #$FF; jsr $C051 */
    mm2_track_queue_push_lc051(frame, 0x41u);
    mm2_track_queue_push_lc051(frame, 0xFFu);

    /* A063: lda $2A; cmp #$0C; bne $A08A — Wily castle zone check.
     * Port (BOSS GAUNTLET only): a Robot Master in his own stage's room
     * (zone 0-7, §12) takes the refight's ending, as LC5A9 sent him there. */
    if (frame->z2a_zone != 0x0Cu &&
        !(frame->ga_boss_override != 0u && frame->z2a_zone < 8u)) {
        return;
    }

    /* Wily castle (zone == $0C): spawn special slot-$0E projectile + set state
     *
     * SUPPRESSED FOR BOSS GAUNTLET (ga_boss_override != 0).  The gauntlet places
     * its own tier-dependent drop at boss death, and this unconditional big
     * health lands in SLOT 14 -- the same slot LF159 may already have handed to
     * a gauntlet drop, whose position and type this then overwrites.  That is
     * exactly the reported "the HEALTH spawn disappears and becomes a true
     * dropped-by-boss health drop": the gauntlet's centred item was being
     * clobbered by the ROM's own, back at the boss's coordinates.
     *
     * Only the spawn and its three field writes are skipped; the $BC / zb1_stage
     * exit handling below still runs, because that is what ends the fight. */
    if (frame->ga_boss_override == 0u) {
        /* A069: lda #$76; ldx #$0E; jsr $A359 */
        mm2_boss_shot_init_la359(frame, nmi, 0x76u, 0x0Eu, cbs);

        /* A070: lda #$02; sta $065E */
        frame->obj_hitbox_x_cmp_0650[14] = 0x02u;

        /* A075: lda #$85; sta $043E */
        frame->obj_hp_0430[14] = 0x85u;

        /* A07A: inc $04FE */
        frame->obj_size_04f0[14]++;
    }

    /* A07D: lda $BC; cmp #$FF; beq $A08A */
    if (frame->zbc_boss_flag == 0xFFu) {
        return;
    }

    /* A083: lsr $0421 — decay boss slot-1 flags */
    frame->obj_flags_0420[1] >>= 1u;

    /* A086: lda #$00; sta $B1 — signal stage exit to game loop */
    nmi->zb1_stage = 0u;
    /* A08A: rts */
}

/* ============================================================================
 * Batch 6: Boss-phase frame dispatch (L8003) + shared intro (L80D3) +
 *          Air Man AI (L82E3) + Wood Man AI (L84FB).  (2026-07-06)
 *
 * L8003 is the real boss-phase handler invoked once per game frame by
 * mm2_stage_handler_lc5a9 (via the zone_update_l8003 callback) while a boss
 * battle is active (zb1_stage != 0).  It replaces the frontend stubs so the
 * intro (boss falls in from the top, health bar fills, control hands off to
 * the fight) and the robot-master AI actually run and advance zb1_stage 1 -> 2,
 * unblocking mm2_zone_load_loop_lc808's `while (zb1_stage < 2)` loop.
 *
 * Air Man ($B3 == 1, handler $82E3) and Wood Man ($B3 == 2, handler $84FB)
 * are lifted here; the other robot masters fall through to a no-op until
 * their handlers are lifted.
 *
 * NOTE: internal stage order is 0=Heat, 1=Air, 2=Wood, 3=Bubble, 4=Quick,
 * 5=Flash, 6=Metal, 7=Crash (confirmed by the real ROM stage-init tables in
 * mm2_damage_respawn_trace.c: Heat=0, Air=1, Flash=5).  The $82E3 handler is
 * therefore Air Man (tornado waves + hop), NOT Wood Man.
 * ============================================================================*/

/* $B3-indexed shared-intro tables (14 entries: 8 robot masters + Wily bosses).
 *   k_l813e_intro_xhalf : half-width  passed to LA249 as z01 (right/left probe)
 *   k_l8146_intro_yhalf : half-height passed to LA249 as z02 (floor probe)
 *   k_l814e_intro_anim  : boss anim-frame value that unlocks the health fill
 *   k_l8156_intro_init  : LA10C init type used when control hands off */
/* 14 B, from the player's assets (MM2_ETBL_L813E_INTRO_XHALF); bound in fl_bind_tables. */
static const uint8_t *k_l813e_intro_xhalf;
/* 14 B, from the player's assets (MM2_ETBL_L8146_INTRO_YHALF); bound in fl_bind_tables. */
static const uint8_t *k_l8146_intro_yhalf;
/* 14 B, from the player's assets (MM2_ETBL_L814E_INTRO_ANIM); bound in fl_bind_tables. */
static const uint8_t *k_l814e_intro_anim;
/* 14 B, from the player's assets (MM2_ETBL_L8156_INTRO_INIT); bound in fl_bind_tables. */
static const uint8_t *k_l8156_intro_init;

/* L8003 defeat-drain gate tables (14 entries).
 *   k_l802b_drain_rate : subcounter cadence (also the L8009 gate; all nonzero)
 *   k_l8039_drain_flag : per-tick HP-bar drain amount (0 for robot masters, so
 *                        the L8063 drain is dormant for Woodman — RM defeat
 *                        flows through L9FD3 instead). */
static const uint8_t k_l802b_drain_rate[14] = {
    0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x1Eu,0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x0Fu,0x0Fu};
static const uint8_t k_l8039_drain_flag[14] = {
    0x00u,0x00u,0x00u,0x00u,0x01u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u,0x00u};

/* Air Man ($82F1) tornado-wave tables.
 *   k_l837e_leaf_dur : spawn-phase duration ($04E1), indexed by wave variant
 *   k_l83XX (30 = 5 variants * 6 leaves) : per-leaf spawn parameters
 *     0670 <- k_l8383 (hitbox-y cmp), 0650 <- k_l83a1 (hitbox-x cmp),
 *     0630 <- k_l83bf (hitbox-x ref), 0610 <- k_l83dd (hitbox mask),
 *     04F0 <- k_l83fb (object size). */
static const uint8_t k_l837e_leaf_dur[5] = {0x44u,0x4Au,0x42u,0x43u,0x43u};
/* 30 B, from the player's assets (MM2_ETBL_L8383_LEAF_P0); bound in fl_bind_tables. */
static const uint8_t *k_l8383_leaf_p0;
/* 30 B, from the player's assets (MM2_ETBL_L83A1_LEAF_P1); bound in fl_bind_tables. */
static const uint8_t *k_l83a1_leaf_p1;
/* 30 B, from the player's assets (MM2_ETBL_L83BF_LEAF_P2); bound in fl_bind_tables. */
static const uint8_t *k_l83bf_leaf_p2;
/* 30 B, from the player's assets (MM2_ETBL_L83DD_LEAF_P3); bound in fl_bind_tables. */
static const uint8_t *k_l83dd_leaf_p3;
/* 30 B, from the player's assets (MM2_ETBL_L83FB_LEAF_P4); bound in fl_bind_tables. */
static const uint8_t *k_l83fb_leaf_p4;

/* Air Man ($8480) hop velocity tables (3 hops). */
static const uint8_t k_l84cd_hop_yvlo[3] = {0xE6u,0x76u,0x00u};
static const uint8_t k_l84d0_hop_yvhi[3] = {0x04u,0x07u,0x00u};
static const uint8_t k_l84d3_hop_xvlo[3] = {0x39u,0x9Au,0x00u};
static const uint8_t k_l84d6_hop_xvhi[3] = {0x01u,0x01u,0x00u};

/* ---------------------------------------------------------------------------
 * L8063 ($8063, bank 0B): boss-defeat HP-bar drain tail.
 * Reached from L8003 only when ($AA & 1) and k_l802b_drain_rate[$B3] != 0.
 * For robot masters k_l8039_drain_flag[$B3] == 0, so this drains nothing and
 * the path is effectively dormant (RM defeat runs through L9FD3).  Lifted for
 * faithfulness / special (Wily) bosses.
 * ---------------------------------------------------------------------------*/
static void mm2_boss_defeat_drain_l8063(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                        const MM2ResetNmiIO *nmi_io,
                                        const MM2GameFrameCallbacks *cbs)
{
    uint8_t b3 = frame->zb3_stage_type;
    uint8_t hp, dec;

    /* L8063: lda #$00; sta $0681; jsr LA52D */
    frame->obj_draw_0680[1] = 0u;
    mm2_boss_contact_la52d(frame, nmi, nmi_io, cbs);

    /* lda $A9; cmp #$06; bne L80C4 */
    if (frame->za9_sub_weapon_slot != 0x06u) { return; }
    /* lda $0422; bpl L80C4 */
    if (!(frame->obj_flags_0420[2] & 0x80u)) { return; }
    /* lda $B1; cmp #$02; bcc L80C4 */
    if (nmi->zb1_stage < 0x02u) { return; }

    /* lda $B3; cmp #$05; beq L8086; cmp #$0D; bne L808D */
    if (b3 == 0x05u || b3 == 0x0Du) {
        /* L8086: lda #$1C; sta $06C1 (force full bar) */
        frame->obj_spawn_06c0[1] = 0x1Cu;
        return;
    }

    /* L808D: inc $05A6; ldx $B3; lda $05A6; cmp L802B,x; bne L80C4 */
    nmi->z05a6_drain_sub++;
    if (b3 >= 14u || nmi->z05a6_drain_sub != k_l802b_drain_rate[b3]) { return; }
    /* lda #$00; sta $05A6 */
    nmi->z05a6_drain_sub = 0u;
    /* lda L8039,x; beq L80C4 */
    dec = k_l8039_drain_flag[b3];
    if (dec == 0u) { return; }

    /* sec; lda $06C1; sbc L8039,x; beq L80AF; bcs L80C1 */
    hp = frame->obj_spawn_06c0[1];
    if (hp > dec) {
        /* L80C1: store remaining HP */
        frame->obj_spawn_06c0[1] = (uint8_t)(hp - dec);
    } else {
        /* L80AF: bar reached zero -> finalise defeat */
        frame->obj_flags_0420[2] >>= 1u;   /* lsr $0422 */
        nmi->zaa = 0u;                       /* sta $AA */
        frame->z50_dispatch_hi = 0x01u;      /* sta $50 */
        nmi->z05aa_obj_dead++;               /* inc $05AA */
        frame->obj_spawn_06c0[1] = 0u;       /* sta $06C1 */
    }
}

/* ---------------------------------------------------------------------------
 * L80D3 ($80D3, bank 0B): shared boss intro (all robot masters).
 *   1. Boss falls in from the top; LA249 probes the floor and, on contact,
 *      stops the vertical velocity and sets the "landed" latch ($04E1).
 *   2. Waits until the boss anim frame ($06A1) reaches k_l814e_intro_anim[$B3].
 *   3. Fills the health bar ($06C1) by 1 every 4 frames (with an SFX push)
 *      until it reaches $1C.
 *   4. When full: hand off — zb1_stage = 2, reset $B2/$04E1, init the boss
 *      into fight mode via LA10C(k_l8156_intro_init[$B3]).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_intro_shared_l80d3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                        const MM2ResetNmiIO *nmi_io,
                                        const MM2GameFrameCallbacks *cbs)
{
    uint8_t b3 = frame->zb3_stage_type;
    if (b3 >= 14u) { return; }

    /* L80D3: lda $04E1; bne L8102 — already landed? */
    if (frame->obj_state_04e0[1] == 0u) {
        /* Falling: probe the floor. LA249 writes z00_col_result. */
        mm2_boss_y_wall_la249(frame,
                              k_l813e_intro_xhalf[b3],   /* z01 */
                              k_l8146_intro_yhalf[b3]);  /* z02 */
        if (frame->z00_col_result == 0u) {
            /* L80EE: still falling — clear anim/draw, apply fall movement. */
            frame->obj_anim_06a0[1] = 0u;   /* sta $06A1 */
            frame->obj_draw_0680[1] = 0u;   /* sta $0681 */
            mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);  /* L80F3 */
            return;
        }
        /* L80F7: landed — stop vertical velocity, set landed latch. */
        frame->obj_yvel_hi_0640[1] = 0u;  /* sta $0641 */
        frame->obj_yvel_lo_0660[1] = 0u;  /* sta $0661 */
        frame->obj_state_04e0[1]++;        /* inc $04E1 */
    }

    /* L8102: lda $06A1; cmp L814E,y; bne L80F3 — wait for the ready anim. */
    if (frame->obj_anim_06a0[1] != k_l814e_intro_anim[b3]) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);  /* L80F3 */
        return;
    }
    /* sta $06A1 (re-store, no-op); lda #$00; sta $0681 */
    frame->obj_draw_0680[1] = 0u;

    /* lda $06C1; cmp #$1C; bne L812F — is the health bar full? */
    if (frame->obj_spawn_06c0[1] != 0x1Cu) {
        /* L812F: lda $1C; and #$03; bne L813D — fill 1 unit every 4 frames. */
        if ((nmi->znmi_frame & 0x03u) == 0u) {
            frame->obj_spawn_06c0[1]++;               /* inc $06C1 */
            mm2_track_queue_push_lc051(frame, 0x28u); /* health-fill blip */
        }
        return;
    }

    /* L811B: bar full — hand off control to the live fight. */
    nmi->zb1_stage = 0x02u;              /* lda #$02; sta $B1 */
    frame->zb2_step_timer = 0u;          /* lda #$00; sta $B2 */
    frame->obj_state_04e0[1] = 0u;       /* sta $04E1 */
    mm2_boss_slot_init_la10c(frame, k_l8156_intro_init[b3]);  /* jsr LA10C */
}

/* ---------------------------------------------------------------------------
 * L82F1 ($82F1, bank 0B): Air Man sub-state 1 — spawn a tornado wave.
 * Every third entry ($B2 == 3) transitions to the hop instead.
 * ---------------------------------------------------------------------------*/
static void mm2_airman_spawn_l82f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t variant, quot, rem, base, k;

    /* L82F1: lda #$00; sta $40; sta $4F; sta $50 */
    frame->z40_dispatch_flag = 0u;
    frame->z4f_dispatch_lo   = 0u;
    frame->z50_dispatch_hi   = 0u;

    /* lda $B2; cmp #$03; bne L831B */
    if (frame->zb2_step_timer == 0x03u) {
        /* L82FF: third wave done -> teleport. */
        frame->zb2_step_timer = 0u;                       /* sta $B2 */
        mm2_boss_slot_init_la10c(frame, 0x68u);           /* jsr LA10C */
        frame->obj_flags_0420[1] |= 0x04u;                /* ora #$04 */
        nmi->zb1_stage = 0x04u;                           /* sta $B1 (teleport) */
        frame->obj_yvel_hi_0640[1] = 0xFFu;               /* sta $0641 */
        mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);     /* L837A */
        return;
    }

    /* L831B: variant = $4A mod 5 (5 leaf-wave layouts).  LC84E returns the
     * quotient in $03 and the remainder in $04; the handler's `ldx $04` selects
     * the wave by the REMAINDER, not the quotient. */
    mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x05u, &quot, &rem);
    (void)quot;
    variant = rem;                    /* $04 = z4a % 5, already in [0,4] */

    /* ldx $04; lda L837E,x; sta $04E1 — leaf-phase duration. */
    frame->obj_state_04e0[1] = k_l837e_leaf_dur[variant];

    /* $01 = variant * 6 (asl; sta; asl; adc) — base index into the leaf tables. */
    base = (uint8_t)(variant * 6u);

    /* Spawn 6 leaves (lda #$06; sta $02; loop). */
    for (k = 0u; k < 6u; k++) {
        uint8_t idx = (uint8_t)(base + k);
        /* lda #$5D; ldx #$01; jsr LA352 — spawn leaf, Y = slot. */
        uint8_t slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x5Du, cbs);
        if (slot < 16u) {
            frame->obj_hitbox_y_cmp_0670[slot] = k_l8383_leaf_p0[idx];
            frame->obj_hitbox_x_cmp_0650[slot] = k_l83a1_leaf_p1[idx];
            frame->obj_hitbox_x_ref_0630[slot] = k_l83bf_leaf_p2[idx];
            frame->obj_hitbox_mask_0610[slot]  = k_l83dd_leaf_p3[idx];
            frame->obj_size_04f0[slot]         = k_l83fb_leaf_p4[idx];
        }
    }

    /* lda #$3F; jsr LC051 — leaf-spawn SFX. */
    mm2_track_queue_push_lc051(frame, 0x3Fu);
    /* inc $B2; inc $B1 — advance to the leaf state (stage 3). */
    frame->zb2_step_timer++;
    nmi->zb1_stage++;
    /* lda #$00; sta $06A1; sta $0681 */
    frame->obj_anim_06a0[1] = 0u;
    frame->obj_draw_0680[1] = 0u;

    /* L837A: jsr L84D9; rts */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L8419 ($8419, bank 0B): Air Man sub-state 2 — animate the tornado wave.
 * Waits out the spawn-phase delay ($04E1), then spins the active tornadoes
 * until none remain, at which point it drops back to the spawn state ($B1--).
 * ---------------------------------------------------------------------------*/
static void mm2_airman_tornado_l8419(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    int8_t y;

    /* L8419: lda $04E1; beq L842A — still counting down the delay? */
    if (frame->obj_state_04e0[1] != 0u) {
        /* L841E: sta $0681=0; dec $04E1; tick; rts */
        frame->obj_draw_0680[1] = 0u;
        frame->obj_state_04e0[1]--;
        mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L842A: lda #$5D; jsr LA22D; bcc L8436 — any active leaf left? */
    if (mm2_find_secondary_la22d(frame, 0x5Du) == 0xFFu) {
        /* L842F: none -> dec $B1 (back to spawn), then L841E tail. */
        nmi->zb1_stage--;
        frame->obj_draw_0680[1] = 0u;      /* L841E: sta $0681 */
        frame->obj_state_04e0[1]--;         /* dec $04E1 (0 -> $FF, overwritten next spawn) */
        mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L8436: lda #$01; sta $40 */
    frame->z40_dispatch_flag = 0x01u;
    /* L843A: lda $0421; and #$40; sta $AF — save boss facing. */
    frame->zaf_dispatch_aux = (uint8_t)(frame->obj_flags_0420[1] & 0x40u);

    /* Advance the 16-bit spin phase ($50:$4F) by $10; wrap $4F when $50 hits 4. */
    {
        uint16_t phase = (uint16_t)(((uint16_t)frame->z50_dispatch_hi << 8u)
                                    | frame->z4f_dispatch_lo);
        phase = (uint16_t)(phase + 0x10u);
        frame->z4f_dispatch_lo = (uint8_t)phase;
        frame->z50_dispatch_hi = (uint8_t)(phase >> 8u);
        if (frame->z50_dispatch_hi == 0x04u) {
            frame->z4f_dispatch_lo = 0u;   /* L8452: sta $4F */
        }
    }

    /* L8456: for every active $5D leaf, write the current spin phase. */
    for (y = 15; y >= 0; y--) {
        if (frame->obj_2_type_0410[(uint8_t)y] == 0x5Du
            && (frame->obj_hp_0430[(uint8_t)y] & 0x80u)) {
            frame->obj_hitbox_x_ref_0630[(uint8_t)y] = frame->z4f_dispatch_lo;  /* $0630 */
            frame->obj_hitbox_mask_0610[(uint8_t)y]  = frame->z50_dispatch_hi;  /* $0610 */
        }
    }

    /* L846E: lda $06A1; cmp #$03; bne L847A; lda #$01; sta $06A1 (anim wrap). */
    if (frame->obj_anim_06a0[1] == 0x03u) {
        frame->obj_anim_06a0[1] = 0x01u;
    }

    /* L847A: ldx #$01; jsr L84D9; rts */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L8480 ($8480, bank 0B): Air Man sub-state 3 — hop.
 * Falls until a wall/floor is hit (LA2D4), applies the next hop velocity, and
 * after 3 hops returns to the spawn state (flipping facing).
 * ---------------------------------------------------------------------------*/
static void mm2_airman_hop_l8480(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                       const MM2ResetNmiIO *nmi_io,
                                       const MM2GameFrameCallbacks *cbs)
{
    uint8_t hop;

    /* L8480: jsr L84D9 — animate. */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);

    /* lda #$0B; sta $01; lda #$10; sta $02; jsr LA2D4 — wall/floor probe. */
    mm2_boss_wall_check_la2d4(frame, 0x0Bu, 0x10u);
    /* lda $00; beq L84CC — no contact yet? */
    if (frame->z00_col_result == 0u) { return; }

    /* L8492: apply the current hop velocity. */
    hop = frame->zb2_step_timer;
    if (hop < 3u) {
        frame->obj_yvel_lo_0660[1] = k_l84cd_hop_yvlo[hop];  /* sta $0661 */
        frame->obj_yvel_hi_0640[1] = k_l84d0_hop_yvhi[hop];  /* sta $0641 */
        frame->obj_xvel_lo_0620[1] = k_l84d3_hop_xvlo[hop];  /* sta $0621 */
        frame->obj_xvel_hi_0600[1] = k_l84d6_hop_xvhi[hop];  /* sta $0601 */
    }

    /* inc $B2; lda $B2; cmp #$03; bne L84CC */
    frame->zb2_step_timer++;
    if (frame->zb2_step_timer != 0x03u) { return; }

    /* L84B4: 3 hops done -> back to spawn (stage 2), flip facing. */
    nmi->zb1_stage = 0x02u;                                   /* sta $B1 */
    frame->obj_flags_0420[1] = (uint8_t)((frame->obj_flags_0420[1] & 0xFBu) ^ 0x40u);
    frame->zb2_step_timer = 0u;                               /* sta $B2 */
    mm2_boss_slot_init_la10c(frame, 0x67u);                   /* jsr LA10C */
}

/* ---------------------------------------------------------------------------
 * L82E3 ($82E3, bank 0B): Air Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> spawn (L82F1), 3 -> tornado (L8419), 4 -> hop (L8480)
 * ---------------------------------------------------------------------------*/
static void mm2_boss_airman_l82e3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L84F3,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_airman_spawn_l82f1(frame, nmi, nmi_io, cbs);      break;
        case 0x03u: mm2_airman_tornado_l8419(frame, nmi, nmi_io, cbs);    break;
        case 0x04u: mm2_airman_hop_l8480(frame, nmi, nmi_io, cbs);        break;
        default: break;
    }
}

/* ============================================================================
 * Wood Man ($84FB group, bank 0B): the real robot master fought on stage
 * index 2 (z2a/zb3 == 2, boss object type 0x6C).  Builds a rotating leaf
 * shield ($61), throws it, drops a fan of falling leaves ($62) across the
 * room at fixed columns, then jumps.  Sub-handlers are dispatched on
 * (zb1_stage - 1) via the ROM $864E(lo)/$8652(hi) table:
 *   1 -> intro (L80D3), 2 -> shield (L8509), 3 -> throw (L8583), 4 -> jump (L85BB).
 * Common tail L8636 = mm2_boss_tick_l8636.
 * ============================================================================*/

/* L857F: leaf-fan spawn X (hi) columns for the 4 thrown leaves. */
static const uint8_t k_l857f_leaf_x[4] = {0x40u, 0x70u, 0xA0u, 0xD0u};

/* ---------------------------------------------------------------------------
 * L8509 ($8509, bank 0B): Wood Man sub-state 1 — build the leaf shield, then
 * (once 4 shield leaves exist) drop a fan of falling leaves and advance to
 * the throw state.
 * ---------------------------------------------------------------------------*/
static void mm2_woodman_shield_l8509(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* L8509: jsr LA209 — face the player / compute distance. */
    mm2_facing_dist_la209(frame);

    /* L850C: lda $04E1; bne L851E — first entry spawns the shield core. */
    if (frame->obj_state_04e0[1] == 0u) {
        /* L8511: lda #$61; ldx #$01; jsr LA352 — spawn leaf shield ($61). */
        (void)mm2_boss_shot_spawn_la352(frame, nmi, 0x61u, cbs);
        frame->obj_state_04e0[1]++;                    /* inc $04E1 */
        mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);  /* L857B tail */
        return;
    }

    /* L851E: cmp #$04; bcs L853B — 4 shield leaves built? go throw the fan. */
    if (frame->obj_state_04e0[1] < 0x04u) {
        /* L8522: inc $B2; lda $B2; cmp #$12; bne L8538 — add one leaf / 18 frames. */
        frame->zb2_step_timer++;
        if (frame->zb2_step_timer == 0x12u) {
            frame->zb2_step_timer = 0u;                /* sta $B2 */
            frame->obj_state_04e0[1]++;                /* inc $04E1 */
            /* L8531: lda #$62; ldx #$01; jsr LA352 — add one shield leaf ($62). */
            (void)mm2_boss_shot_spawn_la352(frame, nmi, 0x62u, cbs);
        }
        mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);  /* L8538 -> L857B tail */
        return;
    }

    /* L853B: lda #$62; jsr LA22D; bcc L857B — only throw the fan when no $62
     * leaf is currently active (carry clear = found -> tail). */
    if (mm2_find_secondary_la22d(frame, 0x62u) != 0xFFu) {
        mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L8542: spawn a fan of 4 falling leaves ($62) at the fixed X columns. */
    {
        int8_t ctr;
        for (ctr = 3; ctr >= 0; ctr--) {               /* lda #$03; sta $02; loop */
            uint8_t slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x62u, cbs);
            if (slot >= 16u) { break; }                /* bcs L8574 */
            frame->obj_hp_0430[slot]           = 0xC1u; /* sta $0430,Y */
            frame->obj_2_y_hi_04b0[slot]       = 0x20u; /* sta $04B0,Y */
            frame->obj_size_04f0[slot]         = 0x01u; /* sta $04F0,Y */
            /* ROM sta $0650,Y / sta $0610,Y are the secondary (physical) Yvel-hi
             * / Xvel-hi bytes ($0600+X, X=16+slot).  LEEBA now integrates the
             * physical pool for secondary objects, so write it directly. */
            frame->obj_hitbox_x_cmp_0650[slot] = 0xFEu; /* sta $0650,Y (Yvel-hi phys) */
            frame->obj_hitbox_mask_0610[slot]  = 0x02u; /* sta $0610,Y (Xvel-hi phys) */
            frame->obj_2_x_hi_0470[slot] = k_l857f_leaf_x[(uint8_t)ctr]; /* $0470,Y */
        }
    }

    /* L8574: inc $B1 (-> throw state); lda #$6F; jsr LA10C. */
    nmi->zb1_stage++;
    mm2_boss_slot_init_la10c(frame, 0x6Fu);
    mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);      /* L857B tail */
}

/* ---------------------------------------------------------------------------
 * L8583 ($8583, bank 0B): Wood Man sub-state 2 — throw the shield once the
 * throw animation ($06A1) plays, then advance to the jump state.
 * ---------------------------------------------------------------------------*/
static void mm2_woodman_throw_l8583(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* L8583: lda $06A1; cmp #$02; bcc L85B7 — wait for the throw anim (>= 2). */
    if (frame->obj_anim_06a0[1] >= 0x02u) {
        if (frame->obj_anim_06a0[1] != 0x02u) {
            /* L858A: bne L85B0 — anim > 2: finish, advance to jump. */
            mm2_boss_slot_init_la10c(frame, 0x6Eu);    /* L85B0: lda #$6E; jsr LA10C */
            nmi->zb1_stage++;                          /* inc $B1 -> jump state */
        } else if (frame->obj_draw_0680[1] == 0u) {    /* L858C: lda $0681; bne L85B7 */
            /* L8591: lda #$61; jsr LA22D; bcs L85B7 — release the shield leaf. */
            uint8_t y = mm2_find_secondary_la22d(frame, 0x61u);
            if (y != 0xFFu) {
                uint8_t v;
                /* ROM sta $0610,Y is the secondary (physical) Xvel-hi byte
                 * ($0600+X, X=16+slot).  LEEBA integrates the physical pool for
                 * secondary objects, so write it directly. */
                frame->obj_hitbox_mask_0610[y] = 0x04u;             /* sta $0610,Y (Xvel-hi phys) */
                /* $0430,Y = ($0430,Y & $BF) | ($0421 & $40) */
                v = (uint8_t)((frame->obj_hp_0430[y] & 0xBFu) |
                              (frame->obj_flags_0420[1] & 0x40u));
                frame->obj_hp_0430[y] = v;             /* sta $0430,Y */
                if (v == 0u) {                         /* L85AE: bne L85B7 */
                    mm2_boss_slot_init_la10c(frame, 0x6Eu);
                    nmi->zb1_stage++;
                }
            }
        }
    }

    /* L85B7: jsr L8636; rts */
    mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L85BB ($85BB, bank 0B): Wood Man sub-state 3 — jump; on landing, settle and
 * (once the thrown leaves despawn) loop back to the shield state.
 * ---------------------------------------------------------------------------*/
static void mm2_woodman_jump_l85bb(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    /* L85BB: jsr L8636 — animate / contact-check first. */
    mm2_boss_tick_l8636(frame, nmi, nmi_io, cbs);

    /* L85BE: lda $06A1; cmp #$02; bcc L8635 (rts). */
    if (frame->obj_anim_06a0[1] < 0x02u) { return; }

    /* L85C5: bne L8619 — anim > 2 handled below at L8619. */
    if (frame->obj_anim_06a0[1] == 0x02u) {
        uint8_t yv_sign;

        /* L85C7: lda $0681; bne L85DE — first jump frame sets launch velocity. */
        if (frame->obj_draw_0680[1] == 0u) {
            frame->obj_yvel_hi_0640[1] = 0x04u;        /* sta $0641 */
            frame->obj_xvel_hi_0600[1] = 0x01u;        /* sta $0601 */
            frame->obj_flags_0420[1] |= 0x04u;         /* ora #$04 */
        }
        frame->obj_draw_0680[1] = 0x01u;               /* L85DE: sta $0681 */

        /* L85E3: lda $0641; php — remember yvel sign across the wall probe. */
        yv_sign = frame->obj_yvel_hi_0640[1];
        mm2_boss_wall_check_la2d4(frame, 0x0Fu, 0x10u); /* $01=0F; $02=10; jsr LA2D4 */

        /* L85F3: bpl L8635 — still rising (yvel_hi positive) -> rts. */
        if ((yv_sign & 0x80u) == 0u) { return; }
        /* L85F5: lda $00; beq L8635 — no floor contact yet -> rts. */
        if (frame->z00_col_result == 0u) { return; }

        /* L85F9: landed — settle and enter the recover anim. */
        frame->obj_anim_06a0[1]    = 0x03u;            /* sta $06A1 */
        frame->obj_yvel_hi_0640[1] = 0u;               /* sta $0641 */
        frame->obj_yvel_lo_0660[1] = 0u;               /* sta $0661 */
        frame->obj_xvel_hi_0600[1] = 0u;               /* sta $0601 */
        frame->obj_draw_0680[1]    = 0u;               /* sta $0681 */
        frame->obj_state_04e0[1]   = 0u;               /* sta $04E1 */
        frame->zb2_step_timer      = 0u;               /* sta $B2 */
        frame->obj_flags_0420[1] &= 0xFBu;             /* and #$FB */
    }

    /* L8619: lda $06A1; cmp #$04; bne L8635 (rts). */
    if (frame->obj_anim_06a0[1] != 0x04u) { return; }

    /* L8620: recover complete — once the thrown leaves ($62) are gone, loop. */
    frame->obj_draw_0680[1] = 0u;                      /* sta $0681 */
    /* L8625: lda #$62; jsr LA22D; bcc L8635 — leaves still active -> rts. */
    if (mm2_find_secondary_la22d(frame, 0x62u) != 0xFFu) { return; }
    nmi->zb1_stage = 0x02u;                            /* sta $B1 -> shield state */
    mm2_boss_slot_init_la10c(frame, 0x6Du);            /* lda #$6D; jsr LA10C */
}

/* ---------------------------------------------------------------------------
 * L84FB ($84FB, bank 0B): Wood Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> shield (L8509), 3 -> throw (L8583), 4 -> jump (L85BB)
 * ---------------------------------------------------------------------------*/
static void mm2_boss_woodman_l84fb(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L864E,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_woodman_shield_l8509(frame, nmi, nmi_io, cbs);    break;
        case 0x03u: mm2_woodman_throw_l8583(frame, nmi, nmi_io, cbs);     break;
        case 0x04u: mm2_woodman_jump_l85bb(frame, nmi, nmi_io, cbs);      break;
        default: break;
    }
}

/* ============================================================================
 * Metal Man ($8B20 group, bank 0B): robot master fought on stage index 6
 * (z2a/zb3 == 6, boss object type 0x69).  Alternates between throwing Metal
 * Blades and jumping (reactively, when the player jumps/fires), riding the
 * conveyor arena that the shared tail L8C3E oscillates.  Sub-handlers are
 * dispatched on (zb1_stage - 1) via the ROM $8CBB(lo)/$8CBF(hi) table:
 *   1 -> intro (L80D3), 2 -> throw/aim (L8B2E), 3 & 4 -> jump (L8BB5).
 * The jump-velocity helper L8B74 = mm2_boss_init_l8b74 and the per-frame tail
 * L8C3E = mm2_boss_phase_l8c3e are already lifted.
 * ============================================================================*/

/* ---------------------------------------------------------------------------
 * L8B2E ($8B2E, bank 0B): Metal Man sub-state 1 — throw a blade, or jump.
 * Jumps when the player pressed the trigger this frame ($27 bit1) or when the
 * step timer wraps to $BB; otherwise, if the player is close (< $48), launches
 * the throw arc (variant 3) after facing the player.  Falls to the tail which
 * ticks the timer and runs the shared oscillation phase.
 * ---------------------------------------------------------------------------*/
static void mm2_metalman_throw_l8b2e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* L8B2E: lda #$87; sta $0421 — arm the boss flags (active + gravity). */
    frame->obj_flags_0420[1] = 0x87u;
    /* L8B33: jsr LA209 — face the player, compute |dx| into z00. */
    mm2_facing_dist_la209(frame);

    /* L8B36: lda $27; and #$02; bne L8B42 (jump);
     * L8B3C: lda $B2; cmp #$BB; bne L8B55 (throw) — else fall to jump. */
    if (((frame->z27_anim_phase & 0x02u) != 0u)
        || (frame->zb2_step_timer == 0xBBu)) {
        /* L8B42: vertical jump — variant = z4a % 3 (ROM `ldx $04` = remainder,
         * NOT the quotient $03). */
        uint8_t quot, rem;
        mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x03u, &quot, &rem);
        (void)quot;
        mm2_boss_init_l8b74(frame, nmi, rem);
    } else {
        /* L8B55: throw only when the player is within range. */
        if (frame->z00_col_result < 0x48u) {
            uint8_t f = 0x87u;
            /* L8B5D: ldy $0461; cpy #$80; bcs L8B66; ora #$40 — face right. */
            if (frame->obj_x_hi_0460[1] < 0x80u) {
                f |= 0x40u;
            }
            frame->obj_flags_0420[1] = f;
            /* L8B69: ldx #$03; jsr L8B74 — throw arc (variant 3). */
            mm2_boss_init_l8b74(frame, nmi, 0x03u);
        }
        /* else L8B6E: too far — just tick. */
    }

    /* L8B6E: inc $B2; jsr L8C3E; rts. */
    frame->zb2_step_timer++;
    mm2_boss_phase_l8c3e(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L8BB5 ($8BB5, bank 0B): Metal Man sub-states 2 & 3 — airborne jump.  Runs
 * the shared tail (which applies velocity + wall clip), re-faces the player,
 * and on the way down either hangs at the apex (zeroing Y velocity) or lands
 * (dropping back a stage).  At anim frame 2 it releases an aimed Metal Blade.
 * ---------------------------------------------------------------------------*/
static void mm2_metalman_jump_l8bb5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t z00_saved;

    /* L8BB5: lda $04E1; sta $0421 — restore the latched facing. */
    frame->obj_flags_0420[1] = frame->obj_state_04e0[1];
    /* L8BBB: jsr L8C3E — tick (moves boss with its velocity, wall check). */
    mm2_boss_phase_l8c3e(frame, nmi, nmi_io, cbs);

    /* L8BBE: lda $00; pha; jsr LA209; pla; sta $00 — re-face without losing the
     * floor-collision result the tail wrote into z00. */
    z00_saved = frame->z00_col_result;
    mm2_facing_dist_la209(frame);
    frame->z00_col_result = z00_saved;

    /* L8BC7: lda $0641; bpl L8C06 — while rising, skip the landing logic. */
    if ((frame->obj_yvel_hi_0640[1] & 0x80u) != 0u) {
        /* L8BCC: dec $B2; bne L8BF1 — falling. */
        frame->zb2_step_timer--;
        if (frame->zb2_step_timer == 0u) {
            /* L8BD0: apex reached — hang, zero the vertical velocity. */
            uint8_t hang = (nmi->zb1_stage == 0x04u) ? 0x40u : 0x12u;
            frame->zb2_step_timer      = hang;    /* sty $B2 */
            frame->obj_yvel_hi_0640[1] = 0u;      /* sta $0641 */
            frame->obj_yvel_lo_0660[1] = 0u;      /* sta $0661 */
            frame->obj_flags_0420[1]  &= 0xFBu;   /* and #$FB — stop gravity */
            frame->obj_anim_06a0[1]    = 0x01u;   /* sta $06A1 */
        }
        /* L8BF1: lda $00; beq L8C06 — no floor contact yet? else land. */
        if (frame->z00_col_result != 0u) {
            frame->zb2_step_timer      = 0u;      /* sta $B2 */
            nmi->zb1_stage--;                     /* dec $B1 */
            frame->obj_xvel_hi_0600[1] = 0u;      /* sta $0601 */
            frame->obj_xvel_lo_0620[1] = 0u;      /* sta $0621 */
            mm2_boss_slot_init_la10c(frame, 0x64u); /* landed anim */
        }
    }

    /* L8C06: lda $06A1; bne L8C0E; sta $0681 — idle frame resets draw. */
    if (frame->obj_anim_06a0[1] == 0u) {
        frame->obj_draw_0680[1] = 0u;
    }
    /* L8C0E: cmp #$02; bne L8C3D — only frame 2 launches a blade. */
    if (frame->obj_anim_06a0[1] != 0x02u) { return; }
    /* L8C12: lda $0681; bne L8C3D — once per throw frame. */
    if (frame->obj_draw_0680[1] != 0u) { return; }

    /* L8C17: lda #$23; jsr LC051 — throw SFX. */
    mm2_track_queue_push_lc051(frame, 0x23u);
    /* L8C1C: lda #$5C; ldx #$01; jsr LA352 — spawn a Metal Blade ($5C). */
    {
        uint8_t spawn_slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x5Cu, cbs);
        if (spawn_slot != 0xFFu) {
            /* L8C23: slot = spawn+$10; stx $2B; $08=0; $09=4; jsr LA38C —
             * aim the blade at the player (reuses L9053's setup). */
            mm2_boss_move_l9053(frame, 0x04u, spawn_slot);
        }
    }
    /* L8C35: lda $0421; ora #$04; sta $0421 — re-enable boss gravity. */
    frame->obj_flags_0420[1] |= 0x04u;
}

/* ---------------------------------------------------------------------------
 * L8B20 ($8B20, bank 0B): Metal Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> throw (L8B2E), 3 & 4 -> jump (L8BB5).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_metalman_l8b20(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda $8CBB,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_metalman_throw_l8b2e(frame, nmi, nmi_io, cbs);    break;
        case 0x03u:
        case 0x04u: mm2_metalman_jump_l8bb5(frame, nmi, nmi_io, cbs);     break;
        default: break;
    }
}

/* ============================================================================
 * Heat Man ($80C5 group, bank 0B): robot master fought on stage index 0
 * (z2a/zb3 == 0).  Stands and fires a 3-way spread of aimed fireballs ($58);
 * when the player lands a hit he recoils, turns into a flaming dash that
 * charges across the room, then recovers and resumes firing.  Sub-handlers
 * are dispatched on (zb1_stage - 1) via the ROM $82D9(lo)/$82DE(hi) table:
 *   1 -> intro (L80D3), 2 -> stand/fire (L815E), 3 -> dash (L81FD),
 *   4 -> recoil (L8290), 5 -> recover (L82CC).
 * Common tail L81D3 = jsr LA146 (contact/hitscan + move); on a registered hit
 * it jumps to the recoil state (4).
 * ============================================================================*/

/* L81F4/L81F7/L81FA: per-fireball Y-velocity lo/hi and X-velocity divisor for
 * the 3-way fire spread (index 0..2). */
static const uint8_t k_l81f4_fire_yvlo[3] = {0x36u, 0xA8u, 0x76u};
static const uint8_t k_l81f7_fire_yvhi[3] = {0x07u, 0x05u, 0x03u};
static const uint8_t k_l81fa_fire_div[3]  = {0x3Au, 0x2Eu, 0x1Cu};
/* L828D: recoil-dash step-timer table, indexed by ($4A % 3). */
static const uint8_t k_l828d_dash_timer[3] = {0x1Fu, 0x3Eu, 0x5Du};

/* ---------------------------------------------------------------------------
 * L81D3 ($81D3, bank 0B): Heat Man shared tail — contact/hitscan + move, and
 * on a registered player hit ($02 == 1) transition to the recoil state (4).
 * ---------------------------------------------------------------------------*/
static void mm2_heatman_tail_l81d3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    /* L81D3: ldx #$01; jsr LA146 — boss contact + move (slot 1). */
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);

    /* L81D8: lda $02; cmp #$01; bne L81EE — only act on a registered hit. */
    if (frame->z02_boss_hit != 0x01u) { return; }

    /* L81E0: recoil — turn to the dash, arm the immune timer, play the hit anim. */
    nmi->zb1_stage      = 0x04u;   /* sta $B1 */
    nmi->z05a8_obj_bank = 0x12u;   /* sta $05A8 (immune timer) */
    mm2_boss_slot_init_la10c(frame, 0x53u);  /* jsr LA10C */
}

/* ---------------------------------------------------------------------------
 * L815E ($815E, bank 0B): Heat Man sub-state 1 — stand and, on anim frame 2,
 * fire a 3-way spread of aimed fireballs ($58).  Only fires when no fireball
 * is already active.
 * ---------------------------------------------------------------------------*/
static void mm2_heatman_stand_l815e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t z00, z02, z03, z04, tmp;
    uint8_t zp[3];
    int i;

    /* L815E: lda #$58; jsr LA22D; bcs L816F.  LA22D returns carry CLEAR when a
     * live $58 fireball is found (slot 0..15) and carry SET when none is found
     * (0xFF).  `bcs L816F` therefore takes the FIRE path when NONE is active;
     * the fall-through L8165 (fireball still active) skips firing. */
    if (mm2_find_secondary_la22d(frame, 0x58u) != 0xFFu) {
        /* L8165: a fireball is still active — do not fire. */
        if (frame->obj_anim_06a0[1] != 0u) {          /* bne L81D3 */
            mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
            return;
        }
        frame->obj_draw_0680[1] = 0u;                 /* sta $0681 */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs); /* beq L81D3 */
        return;
    }

    /* L816F: no fireball active — fire on anim frame 2. */
    if (frame->obj_draw_0680[1] != 0u) {              /* bne L81D3 */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
        return;
    }
    if (frame->obj_anim_06a0[1] != 0x02u) {           /* cmp #$02; bne L81D3 */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L817B: fire — compute the three target X offsets around the player. */
    mm2_facing_dist_la209(frame);                     /* jsr LA209 */
    z00 = frame->z00_col_result;                      /* lda $00 */
    z03 = z00;                                        /* sta $03 */
    tmp = (uint8_t)(z00 + 0x20u);                     /* clc; adc #$20 */
    z02 = tmp;                                         /* sta $02 */
    /* sec; sbc #$40; bcs L818E; lda #$00 — clamp (tmp - $40) at 0. */
    z04 = (tmp >= 0x40u) ? (uint8_t)(tmp - 0x40u) : 0x00u;

    /* $02[X] with X = 2,1,0 → $04,$03,$02.  zp[X] mirrors that layout. */
    zp[0] = z02; zp[1] = z03; zp[2] = z04;

    /* Spawn 3 fireballs (loop X = 2 down to 0). */
    for (i = 2; i >= 0; i--) {
        uint8_t q_lo, q_hi, slot;
        /* $0A=0; $0B=$02[X]; $0C=0; $0D=$81FA[X]; jsr LC874 → $0E:$0F.
         * Use the byte-faithful lc874_rom (with the ROM's $09 remainder quirk):
         * the clean mm2_div16_lc874 collapses this to a tiny integer quotient
         * (e.g. 00:03) so the fireballs got almost no X velocity, whereas the
         * ROM's quirky divide yields the real fixed-point speed (e.g. 03:6E). */
        lc874_rom(0u, zp[i], 0u, k_l81fa_fire_div[i], &q_lo, &q_hi);
        /* ldx #$01; lda #$58; jsr LA352 — spawn fireball, Y = slot. */
        slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x58u, cbs);
        if (slot < 16u) {
            /* Faithful ROM writes to the set-B object fields (obj_hitbox_*).
             * Type $58 is in s_secondary_velocity_physical, so LEEEF reads these
             * physical aliases directly.  Do NOT mirror to the shared obj_xvel/
             * obj_yvel arrays: those physically belong to PRIMARY slots, so a
             * fireball spawned into secondary slot 1 would clobber the boss's
             * (primary slot 1) velocity and send him below the floor / airborne. */
            frame->obj_hitbox_y_cmp_0670[slot] = k_l81f4_fire_yvlo[i]; /* $0670 Yvel-lo */
            frame->obj_hitbox_x_cmp_0650[slot] = k_l81f7_fire_yvhi[i]; /* $0650 Yvel-hi */
            frame->obj_hitbox_x_ref_0630[slot] = q_lo;                 /* $0630 Xvel-lo */
            frame->obj_hitbox_mask_0610[slot]  = q_hi;                 /* $0610 Xvel-hi */
            frame->obj_hp_0430[slot] |= 0x04u;                         /* ora #$04 */
        }
    }

    /* L81D3 tail. */
    mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L81FD ($81FD, bank 0B): Heat Man sub-state 2 — the flaming dash, driven by a
 * 3-phase counter in $04E1:
 *   0 -> wind-up: wait out $B2, then charge the dash and arm its duration.
 *   1 -> charge: apply the dash X-velocity, then settle when $B2 expires.
 *   2 -> finish: once the recover anim ($0D) plays, hand to the recover state.
 * ---------------------------------------------------------------------------*/
static void mm2_heatman_dash_l81fd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t st = frame->obj_state_04e0[1];   /* lda $04E1 */

    if (st == 0u) {
        /* L8202: wind-up. */
        if (frame->obj_anim_06a0[1] == 0x02u) {   /* cmp #$02; bne L820E */
            frame->obj_anim_06a0[1] = 0u;          /* sta $06A1 */
        }
        frame->zb2_step_timer--;                   /* L820E: dec $B2 */
        if (frame->zb2_step_timer != 0u) {         /* bne L81D3 */
            mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
            return;
        }
        frame->obj_anim_06a0[1]     = 0x03u;       /* sta $06A1 */
        frame->obj_draw_0680[1]     = 0u;          /* sta $0681 */
        frame->obj_screen_x_06e0[1] = 0x11u;       /* sta $06E1 */
        mm2_facing_dist_la209(frame);              /* jsr LA209 */
        /* $B2 = ($00 >> 2) + $0A. */
        frame->zb2_step_timer = (uint8_t)((frame->z00_col_result >> 2) + 0x0Au);
        mm2_track_queue_push_lc051(frame, 0x38u);  /* dash SFX */
        frame->obj_state_04e0[1]++;                /* inc $04E1 */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs); /* bne L81D3 */
        return;
    }

    if (st == 0x01u) {
        /* L8237: charge. */
        uint8_t anim = frame->obj_anim_06a0[1];    /* lda $06A1 */
        if (anim >= 0x06u) {                       /* cmp #$06; bcc L8247 */
            frame->obj_xvel_hi_0600[1] = 0x04u;    /* ldy #$04; sty $0601 */
        }
        if (anim == 0x09u) {                       /* cmp #$09; bne L8250 */
            frame->obj_anim_06a0[1] = 0x06u;       /* lda #$06; sta $06A1 */
        }
        /* L8250: lda $B2; beq L8258; dec $B2; bne L828A(tail). */
        if (frame->zb2_step_timer != 0u) {
            frame->zb2_step_timer--;
            if (frame->zb2_step_timer != 0u) {
                mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
                return;
            }
        }
        /* L8258: dash done — settle and advance the phase. */
        frame->obj_xvel_hi_0600[1]  = 0u;          /* sta $0601 */
        frame->obj_draw_0680[1]     = 0u;          /* sta $0681 */
        frame->obj_screen_x_06e0[1] = 0x01u;       /* sta $06E1 */
        frame->obj_anim_06a0[1]     = 0x0Au;       /* sta $06A1 */
        frame->obj_state_04e0[1]++;                /* inc $04E1 */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs); /* bne L828A(tail) */
        return;
    }

    /* L826F: finish — wait for the recover anim, then hand off to state 5. */
    if (frame->obj_anim_06a0[1] != 0x0Du) {        /* cmp #$0D; bne L828A */
        mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
        return;
    }
    mm2_boss_slot_init_la10c(frame, 0x50u);        /* lda #$50; jsr LA10C */
    frame->obj_flags_0420[1] = 0x83u;              /* lda #$83; sta $0421 */
    mm2_facing_dist_la209(frame);                  /* jsr LA209 */
    /* inc $06A0,x with x = zb1_stage-1 = 2 at dispatch entry (slot-2 anim). */
    frame->obj_anim_06a0[2]++;
    nmi->zb1_stage = 0x05u;                        /* lda #$05; sta $B1 */
    mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs); /* jmp L81D3 */
}

/* ---------------------------------------------------------------------------
 * L8290 ($8290, bank 0B): Heat Man sub-state 3 — recoil.  Once the hit anim
 * plays, face the player, pick a randomised dash duration, and drop into the
 * dash state (2).
 * ---------------------------------------------------------------------------*/
static void mm2_heatman_recoil_l8290(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t quot, rem;

    /* L8290: lda $06A1; beq L82C8 — wait for the hit anim to start. */
    if (frame->obj_anim_06a0[1] == 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);  /* L82C8: jsr LA14F */
        return;
    }

    nmi->zb1_stage--;   /* dec $B1 (4 -> 3, the dash) */

    /* L8297: face the player based on the boss X page. */
    if (frame->obj_x_hi_0460[1] >= 0x80u) {   /* ldx $0461; cpx #$80; bcs → $8B */
        frame->obj_flags_0420[1] = 0x8Bu;
    } else {
        frame->obj_flags_0420[1] = 0xCBu;
    }

    frame->obj_state_04e0[1]   = 0u;    /* sta $04E1 */
    frame->zb4_boss_hit_timer  = 0u;    /* sta $B4 */

    /* L82AC: $B2 = L828D[$4A % 3]. */
    mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x03u, &quot, &rem);
    frame->zb2_step_timer = k_l828d_dash_timer[rem % 3u];

    mm2_boss_slot_init_la10c(frame, 0x52u);   /* lda #$52; jsr LA10C */
    mm2_track_queue_push_lc051(frame, 0x38u); /* lda #$38; jsr LC051 */
    mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);  /* L82C8: jsr LA14F */
}

/* ---------------------------------------------------------------------------
 * L82CC ($82CC, bank 0B): Heat Man sub-state 4 — recover.  Once the recover
 * anim ($04) completes, re-run the intro hand-off (L811B) to return to the
 * stand/fire state.
 * ---------------------------------------------------------------------------*/
static void mm2_heatman_recover_l82cc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    /* L82CC: lda $06A1; cmp #$04; beq L82D6. */
    if (frame->obj_anim_06a0[1] == 0x04u) {
        /* L82D6: jmp L811B — intro hand-off back to the fight (state 2). */
        nmi->zb1_stage           = 0x02u;   /* sta $B1 */
        frame->zb2_step_timer    = 0u;      /* sta $B2 */
        frame->obj_state_04e0[1] = 0u;      /* sta $04E1 */
        mm2_boss_slot_init_la10c(frame, k_l8156_intro_init[0]); /* b3 == 0 */
        return;
    }
    /* jmp L81D3. */
    mm2_heatman_tail_l81d3(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L80C5 ($80C5, bank 0B): Heat Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> stand/fire (L815E), 3 -> dash (L81FD),
 *   4 -> recoil (L8290), 5 -> recover (L82CC).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_heatman_l80c5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L82D9,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_heatman_stand_l815e(frame, nmi, nmi_io, cbs);     break;
        case 0x03u: mm2_heatman_dash_l81fd(frame, nmi, nmi_io, cbs);      break;
        case 0x04u: mm2_heatman_recoil_l8290(frame, nmi, nmi_io, cbs);    break;
        case 0x05u: mm2_heatman_recover_l82cc(frame, nmi, nmi_io, cbs);   break;
        default: break;
    }
}

/* ===========================================================================
 * Bubble Man AI (L8656, bank 0B) — sub-table L8796(lo)/L879A(hi):
 *   1 -> intro (L80D3), 2 -> rise/fire bubbles (L8664),
 *   3 -> jump/spread (L86EA), 4 -> fall/land (L8754).
 * Shared tail L8771 = mm2_boss_tick_l8771 (contact + X/Y wall clip).
 * ===========================================================================*/

/* L8747: if the boss anim sequence reached 2, reset it to 0. */
static void mm2_bubbleman_anim_reset_l8747(MM2FrameState *frame)
{
    /* lda $06A1; cmp #$02; bne L8753; lda #$00; sta $06A1 */
    if (frame->obj_anim_06a0[1] == 0x02u) {
        frame->obj_anim_06a0[1] = 0x00u;
    }
}

/* L870E: shared movement/attack tail for states 3 and 4 — face the player,
 * and on a cadence fire a spread bubble (type $5A) when within Y range. */
static void mm2_bubbleman_move_l870e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t absdy;

    mm2_facing_dist_la209(frame);              /* L870E: jsr LA209 */

    /* lda $B2; bne L872F */
    if (frame->zb2_step_timer == 0u) {
        /* abs(bossY - playerY) */
        if (frame->obj_y_hi_04a0[1] >= frame->obj_y_hi_04a0[0]) {
            absdy = (uint8_t)(frame->obj_y_hi_04a0[1] - frame->obj_y_hi_04a0[0]);
        } else {
            absdy = (uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_y_hi_04a0[1]);
        }
        /* cmp #$03; bcs L8747 */
        if (absdy >= 0x03u) {
            mm2_bubbleman_anim_reset_l8747(frame);
            return;
        }
        /* lda #$01; sta $05A7; lda #$04; sta $B2 (fall into L872F) */
        nmi->z05a7_obj_hi     = 0x01u;
        frame->zb2_step_timer = 0x04u;
    }

    /* L872F: dec $05A7; bne L8747 */
    nmi->z05a7_obj_hi--;
    if (nmi->z05a7_obj_hi != 0u) {
        mm2_bubbleman_anim_reset_l8747(frame);
        return;
    }
    /* lda #$12; sta $05A7; lda #$03; sta $06A1 */
    nmi->z05a7_obj_hi       = 0x12u;
    frame->obj_anim_06a0[1] = 0x03u;
    /* lda #$5A; ldx #$01; jsr LA352 — spread bubble */
    (void)mm2_boss_shot_spawn_la352(frame, nmi, 0x5Au, cbs);
    /* dec $B2 */
    frame->zb2_step_timer--;
    /* fall into L8747 */
    mm2_bubbleman_anim_reset_l8747(frame);
}

/* L8664 (state 2): float up firing single bubbles ($5B); after the volley,
 * aim a leap toward the player (Y forced to $50) and hand off to state 3. */
static void mm2_bubbleman_rise_l8664(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t quot, rem, absdy, saved_py;

    /* lda #$83; sta $0421 */
    frame->obj_flags_0420[1] = 0x83u;
    /* jsr LA209 */
    mm2_facing_dist_la209(frame);
    /* lda $06A0,x (x=1); bne L8674; sta $0681 */
    if (frame->obj_anim_06a0[1] == 0u) {
        frame->obj_draw_0680[1] = 0u;
    }

    /* lda $04E1; bne L86A0 */
    if (frame->obj_state_04e0[1] == 0u) {
        /* sec; lda $04A1; sbc $04A0; abs — |bossY - playerY| */
        if (frame->obj_y_hi_04a0[1] >= frame->obj_y_hi_04a0[0]) {
            absdy = (uint8_t)(frame->obj_y_hi_04a0[1] - frame->obj_y_hi_04a0[0]);
        } else {
            absdy = (uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_y_hi_04a0[1]);
        }
        /* cmp #$03; bcs L86E6 (tail) */
        if (absdy >= 0x03u) {
            mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
            return;
        }
        /* lda $4A; sta $01; lda #$03; sta $02; jsr LC84E — $4A / 3 */
        mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x03u, &quot, &rem);
        (void)quot;
        /* inc $04; lda $04; sta $04E1 — obj_state = ($4A % 3) + 1 */
        rem = (uint8_t)(rem + 1u);
        frame->obj_state_04e0[1] = rem;
        /* lda #$01; sta $B2 */
        frame->zb2_step_timer = 0x01u;
    }

    /* L86A0: dec $B2; bne L86E6 */
    frame->zb2_step_timer--;
    if (frame->zb2_step_timer != 0u) {
        mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
        return;
    }
    /* lda #$1F; sta $B2 */
    frame->zb2_step_timer = 0x1Fu;
    /* lda #$5B; ldx #$01; jsr LA352 — rising bubble */
    (void)mm2_boss_shot_spawn_la352(frame, nmi, 0x5Bu, cbs);
    /* lda #$01; sta $06A1 */
    frame->obj_anim_06a0[1] = 0x01u;
    /* dec $04E1; bne L86E6 */
    frame->obj_state_04e0[1]--;
    if (frame->obj_state_04e0[1] != 0u) {
        mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
        return;
    }
    /* volley done: aim boss toward (player X, Y=$50) and advance to state 3. */
    saved_py = frame->obj_y_hi_04a0[0];       /* lda $04A0; pha */
    frame->obj_y_hi_04a0[0] = 0x50u;          /* lda #$50; sta $04A0 */
    frame->z2b_spawn_timer  = 0x01u;          /* ldx #$01; stx $2B */
    /* lda #$01; sta $09; lda #$60; sta $08; jsr LA38C (slot 1, speed $0160) */
    mm2_aim_setup_la38c(frame, 0x01u, 0x60u, 0x01u);
    frame->obj_y_hi_04a0[0] = saved_py;       /* pla; sta $04A0 */
    /* lda #$00; sta $B2 */
    frame->zb2_step_timer = 0x00u;
    /* lda $0421; sta $04E1 */
    frame->obj_state_04e0[1] = frame->obj_flags_0420[1];
    /* inc $B1 → state 3 */
    nmi->zb1_stage++;
    /* lda #$62; jsr LA10C */
    mm2_boss_slot_init_la10c(frame, 0x62u);
    /* L86E6: jsr L8771 */
    mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
}

/* L86EA (state 3): leap. Copy latched flags, tick contact/wall, and if the
 * boss has risen above Y=$50 kill velocities and drop into state 4. */
static void mm2_bubbleman_jump_l86ea(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* lda $04E1; sta $0421 */
    frame->obj_flags_0420[1] = frame->obj_state_04e0[1];
    /* jsr L8771 */
    mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
    /* lda $04A1; cmp #$50; bcs L870E */
    if (frame->obj_y_hi_04a0[1] < 0x50u) {
        frame->obj_yvel_hi_0640[1] = 0xFFu;   /* lda #$FF; sta $0641 */
        frame->obj_yvel_lo_0660[1] = 0x00u;   /* lda #$00; sta $0661 */
        frame->obj_xvel_hi_0600[1] = 0x00u;   /* sta $0601 */
        frame->obj_xvel_lo_0620[1] = 0x00u;   /* sta $0621 */
        nmi->zb1_stage = 0x04u;               /* lda #$04; sta $B1 */
    }
    /* L870E: shared movement */
    mm2_bubbleman_move_l870e(frame, nmi, cbs);
}

/* L8754 (state 4): descent. Tick contact/wall; if no landing collision keep
 * moving (L870E), otherwise land, return to state 2 and reset. */
static void mm2_bubbleman_fall_l8754(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* jsr L8771 */
    mm2_boss_tick_l8771(frame, nmi, nmi_io, cbs);
    /* lda $00; beq L870E */
    if (frame->z00_col_result == 0u) {
        mm2_bubbleman_move_l870e(frame, nmi, cbs);
        return;
    }
    /* lda #$02; sta $B1 → state 2 */
    nmi->zb1_stage = 0x02u;
    /* lda #$00; sta $0641; sta $04E1; sta $B2 */
    frame->obj_yvel_hi_0640[1] = 0x00u;
    frame->obj_state_04e0[1]   = 0x00u;
    frame->zb2_step_timer      = 0x00u;
    /* lda #$61; jsr LA10C */
    mm2_boss_slot_init_la10c(frame, 0x61u);
    /* jmp L8747 */
    mm2_bubbleman_anim_reset_l8747(frame);
}

/* ---------------------------------------------------------------------------
 * L8656 ($8656, bank 0B): Bubble Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> rise/fire (L8664), 3 -> jump (L86EA),
 *   4 -> fall/land (L8754).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_bubbleman_l8656(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L8796,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_bubbleman_rise_l8664(frame, nmi, nmi_io, cbs);    break;
        case 0x03u: mm2_bubbleman_jump_l86ea(frame, nmi, nmi_io, cbs);    break;
        case 0x04u: mm2_bubbleman_fall_l8754(frame, nmi, nmi_io, cbs);    break;
        default: break;
    }
}

/* ===========================================================================
 * Quick Man AI (L879E, bank 0B) — sub-table L894C(lo)/L8951(hi):
 *   1 -> intro (L80D3), 2 -> run/leap + apex boomerang spread (L87AC),
 *   3 -> land/recover (L8899), 4 -> dash windup (L88B8),
 *   5 -> pause/recover (L88C1).
 * ===========================================================================*/

/* LA12E ($A12E, bank 0B): temporarily flip boss facing, run the X/Y wall
 * check (LA2D4) probing the opposite direction, restore facing, then run the
 * LA154 contact-damage + LA157 move tail using the flipped-facing flags. */
static void mm2_boss_facing_flip_la12e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                       const MM2ResetNmiIO *nmi_io,
                                       const MM2GameFrameCallbacks *cbs,
                                       uint8_t z01, uint8_t z02)
{
    uint8_t z03;

    /* lda $0421; eor #$40; sta $0421 */
    frame->obj_flags_0420[1] ^= 0x40u;
    /* jsr LA2D4 */
    mm2_boss_wall_check_la2d4(frame, z01, z02);
    /* lda $0421; sta $03 */
    z03 = frame->obj_flags_0420[1];
    /* eor #$40; sta $0421 (restore facing) */
    frame->obj_flags_0420[1] ^= 0x40u;
    /* jmp LA154: jsr LA52D; LA157: move */
    mm2_boss_contact_la52d(frame, nmi, nmi_io, cbs);
    mm2_boss_move_la157(frame, z03);
}

/* Quick Man data tables (bank 0B). */
static const uint8_t k_l8893_qm_yvhi[3]  = {0x07u, 0x08u, 0x04u}; /* leap yvel_hi by $4A%3 */
static const uint8_t k_l8896_qm_divhi[3] = {0x38u, 0x40u, 0x20u}; /* leap xvel divisor hi */
static const uint8_t k_l88b4_qm_stage[2] = {0x02u, 0x05u};        /* reset target stage */
static const uint8_t k_l88b6_qm_type[2]  = {0x55u, 0x58u};        /* reset slot_init type */

/* L8903: Quick Man shared tail — X/Y wall clip (LA2D4 z01=8,z02=12) then the
 * L890E contact tick. */
static void mm2_quickman_tail_l8903(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* lda #$08; sta $01; lda #$0C; sta $02; jsr LA2D4; [fall into L890E] */
    mm2_boss_wall_check_la2d4(frame, 0x08u, 0x0Cu);
    mm2_boss_tick_l890e(frame, nmi, nmi_io, cbs);
}

/* L889E: Quick Man reset-to-ground helper — clears sub-state/timer and sets
 * zb1_stage + slot type from tables indexed by x (0 -> state 2 run, 1 ->
 * state 5 pause). */
static void mm2_quickman_reset_l889e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs, uint8_t x)
{
    /* lda #$00; sta $04E1; sta $B2 */
    frame->obj_state_04e0[1] = 0x00u;
    frame->zb2_step_timer    = 0x00u;
    /* lda $88B4,x; sta $B1 */
    nmi->zb1_stage           = k_l88b4_qm_stage[x];
    /* lda $88B6,x; jsr LA10C */
    mm2_boss_slot_init_la10c(frame, k_l88b6_qm_type[x]);
    /* jsr $8903 */
    mm2_quickman_tail_l8903(frame, nmi, nmi_io, cbs);
}

/* L87AC (state 2): run, and on state==0 compute a leap toward the player
 * (yvel/xvel from $4A%3 profile), then wall-check for landing; at the jump
 * apex (yvel flips up->down) throw a 3-way boomerang spread ($59). */
static void mm2_quickman_run_l87ac(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t quot, rem, z00v, zp[3], yvel_hi_saved, qlo, qhi;

    /* lda $04E1; bne L8802 */
    if (frame->obj_state_04e0[1] == 0u) {
        /* lda #$87; sta $0421 */
        frame->obj_flags_0420[1] = 0x87u;
        /* jsr LA209 (sets z00 = |bossX - playerX|) */
        mm2_facing_dist_la209(frame);
        z00v = frame->z00_col_result;
        /* lda $4A; sta $01; lda #$03; sta $02; jsr LC84E → X = remainder */
        mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x03u, &quot, &rem);
        (void)quot;
        /* $00 = z00; $01 = z00 + $20; $02 = clamp(z00 - $20, 0) */
        zp[0] = z00v;
        zp[1] = (uint8_t)(z00v + 0x20u);
        zp[2] = ((uint8_t)(z00v + 0x20u) >= 0x40u)
              ? (uint8_t)((uint8_t)(z00v + 0x20u) - 0x40u) : 0x00u;
        /* lda #$00; sta $0661 */
        frame->obj_yvel_lo_0660[1] = 0x00u;
        /* lda $8893,x; sta $0641 */
        frame->obj_yvel_hi_0640[1] = k_l8893_qm_yvhi[rem];
        /* lda $00,x → $0B; lda $8896,x → $0D; $0A=$0C=0; jsr LC874.
         * LC874 divides ($0A:$0B) by ($0C:$0D) to a 16-bit quotient $0E:$0F.
         * The ROM seeds the divisor in the HIGH byte ($0D=divhi, $0C=0) so the
         * bit-serial loop yields a FIXED-POINT quotient (int in $0F, 8-bit frac
         * in $0E) — the leap's sub-pixel X speed.  Passing divhi as the div16
         * divisor HIGH byte instead collapses it to an integer (frac lost), so
         * Quick Man drifts ~0.3px/frame off and lands on the wrong column
         * (the walled-off ledge).  Pass divhi as the divisor LOW byte. */
        mm2_div16_lc874(0x00u, zp[rem], k_l8896_qm_divhi[rem], 0x00u, &qlo, &qhi);
        /* lda $0F → $0601; lda $0E → $0621 ($0F=quot hi, $0E=quot lo) */
        frame->obj_xvel_hi_0600[1] = qhi;
        frame->obj_xvel_lo_0620[1] = qlo;
        /* inc $04E1; inc $B2 */
        frame->obj_state_04e0[1]++;
        frame->zb2_step_timer++;
    }

    /* L8802: lda #$08; sta $01; lda #$0C; sta $02; lda $0641; php; jsr LA2D4; plp */
    yvel_hi_saved = frame->obj_yvel_hi_0640[1];
    mm2_boss_wall_check_la2d4(frame, 0x08u, 0x0Cu);
    /* bpl L8826 (skip if pre-check yvel non-negative) */
    if (yvel_hi_saved & 0x80u) {
        /* lda $00; beq L8826 */
        if (frame->z00_col_result != 0u) {
            /* dec $04E1 */
            frame->obj_state_04e0[1]--;
            /* lda $B2; cmp #$03; bne L8826 */
            if (frame->zb2_step_timer == 0x03u) {
                /* ldx #$01; jmp $889E */
                mm2_quickman_reset_l889e(frame, nmi, nmi_io, cbs, 1u);
                return;
            }
        }
    }

    /* L8826: lda $06A1; bne L882E; sta $0681 */
    if (frame->obj_anim_06a0[1] == 0u) {
        frame->obj_draw_0680[1] = 0x00u;
    }
    /* lda $0641; php; jsr $890E; plp */
    yvel_hi_saved = frame->obj_yvel_hi_0640[1];
    mm2_boss_tick_l890e(frame, nmi, nmi_io, cbs);
    /* bmi L8892 (done if pre-tick yvel negative) */
    if (yvel_hi_saved & 0x80u) { return; }
    /* lda $0641; bpl L8892 (done if post-tick yvel non-negative) */
    if (!(frame->obj_yvel_hi_0640[1] & 0x80u)) { return; }
    /* lda $B2; cmp #$02; bne L8892 */
    if (frame->zb2_step_timer != 0x02u) { return; }
    /* lda $B1; cmp #$02; bne L8892 */
    if (nmi->zb1_stage != 0x02u) { return; }

    /* L8849: apex — throw 3 boomerangs ($59) aimed at playerY-$18/$00/+$18. */
    {
        uint8_t saved_py, i;
        /* lda #$00; sta $0681; lda #$01; sta $06A1 */
        frame->obj_draw_0680[1] = 0x00u;
        frame->obj_anim_06a0[1] = 0x01u;
        /* lda $04A0; pha; sec; sbc #$18; sta $04A0 */
        saved_py = frame->obj_y_hi_04a0[0];
        frame->obj_y_hi_04a0[0] = (uint8_t)(saved_py - 0x18u);
        /* lda #$03; sta $02 (loop 3) */
        for (i = 3u; i != 0u; i--) {
            /* lda #$59; ldx #$01; jsr LA352 */
            uint8_t spawn_slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x59u, cbs);
            if (spawn_slot == 0xFFu) { break; }  /* bcs L888E */
            /* tya; clc; adc #$10; tax; sta $2B */
            {
                uint8_t sec_slot = (uint8_t)(spawn_slot + 0x10u);
                frame->z2b_spawn_timer = sec_slot;
                /* lda #$25; sta $04E0,x ($04F0 + spawn_slot = obj_size_04f0) */
                frame->obj_size_04f0[spawn_slot] = 0x25u;
                /* lda #$04; sta $09; lda #$00; sta $08; jsr LA38C */
                mm2_aim_setup_la38c(frame, sec_slot, 0x00u, 0x04u);
            }
            /* clc; lda $04A0; adc #$18; sta $04A0 */
            frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_y_hi_04a0[0] + 0x18u);
            /* dec $02; bne L8861 */
        }
        /* L888E: pla; sta $04A0 */
        frame->obj_y_hi_04a0[0] = saved_py;
    }
}

/* L8899 (state 3): landing — face the player then reset to state 2 (run). */
static void mm2_quickman_land_l8899(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* jsr LA209; ldx #$00; [fall into $889E] */
    mm2_facing_dist_la209(frame);
    mm2_quickman_reset_l889e(frame, nmi, nmi_io, cbs, 0u);
}

/* L88B8 (state 4): brief windup countdown; when it expires, hand off to
 * state 3 (slot $56) via the LA12E facing-flip move. */
static void mm2_quickman_windup_l88b8(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    /* dec $04E1; beq L88E7 */
    frame->obj_state_04e0[1]--;
    if (frame->obj_state_04e0[1] == 0u) {
        /* L88E7: lda #$00; sta $04E1; sta $B2 */
        frame->obj_state_04e0[1] = 0x00u;
        frame->zb2_step_timer    = 0x00u;
        /* lda #$03; sta $B1 */
        nmi->zb1_stage = 0x03u;
        /* lda #$56; jsr LA10C */
        mm2_boss_slot_init_la10c(frame, 0x56u);
        /* lda #$0B; sta $01; lda #$0C; sta $02; jsr LA12E */
        mm2_boss_facing_flip_la12e(frame, nmi, nmi_io, cbs, 0x0Bu, 0x0Cu);
        return;
    }
    /* jsr $8903 */
    mm2_quickman_tail_l8903(frame, nmi, nmi_io, cbs);
}

/* L88C1 (state 5): pause — on entry set flags/xvel and a $3E timer, then count
 * down; when the timer expires reset to state 2 (run). */
static void mm2_quickman_pause_l88c1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    /* lda $04E1; bne L88DA */
    if (frame->obj_state_04e0[1] == 0u) {
        /* lda #$87; sta $0421; jsr LA209 */
        frame->obj_flags_0420[1] = 0x87u;
        mm2_facing_dist_la209(frame);
        /* lda #$02; sta $0601 */
        frame->obj_xvel_hi_0600[1] = 0x02u;
        /* lda #$3E; sta $B2 */
        frame->zb2_step_timer = 0x3Eu;
        /* inc $04E1 */
        frame->obj_state_04e0[1]++;
    }
    /* L88DA: dec $B2; bne L88E3 */
    frame->zb2_step_timer--;
    if (frame->zb2_step_timer == 0u) {
        /* ldx #$00; jsr $889E */
        mm2_quickman_reset_l889e(frame, nmi, nmi_io, cbs, 0u);
    }
    /* L88E3: jsr $8903 */
    mm2_quickman_tail_l8903(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L879E ($879E, bank 0B): Quick Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> run/leap (L87AC), 3 -> land (L8899),
 *   4 -> windup (L88B8), 5 -> pause (L88C1).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_quickman_l879e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L894C,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_quickman_run_l87ac(frame, nmi, nmi_io, cbs);      break;
        case 0x03u: mm2_quickman_land_l8899(frame, nmi, nmi_io, cbs);     break;
        case 0x04u: mm2_quickman_windup_l88b8(frame, nmi, nmi_io, cbs);   break;
        case 0x05u: mm2_quickman_pause_l88c1(frame, nmi, nmi_io, cbs);    break;
        default: break;
    }
}

/* ── Flash Man ($B3 == 5) ─────────────────────────────────────────────────
 * Sub-table L8B16 (lo) / L8B1B (hi), indexed by (zb1_stage - 1):
 *   1 -> $80D3 intro (shared), 2 -> $8964 walk, 3 -> $89B6 prep/flash-spawn,
 *   4 -> $8A0C attack (multi-shot), 5 -> $8AAD leap/fall.
 * Shared tail L8AE4 == mm2_boss_tick_l8ae4 (returns the Y-collision result
 * when descending, 0 while rising).
 * ---------------------------------------------------------------------------*/

/* L8AAB: X offset applied to the aimed shot's spawn X by facing (right,left). */
static const uint8_t k_l8aab_xoff[2] = { 0x08u, 0xF8u };

/* L8964: Flash Man walk (stage 2).  Steps toward the player; after ~0xBB
 * frames of walking begins the flash attack, or hops (stage 5) on a wall hit. */
static void mm2_flashman_walk_l8964(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* lda $0421; ora #$04; sta $0421 — force the gravity bit. */
    frame->obj_flags_0420[1] |= 0x04u;
    /* lda #$06; sta $0621 (xvel_lo); lda #$01; sta $0601 (xvel_hi). */
    frame->obj_xvel_lo_0620[1] = 0x06u;
    frame->obj_xvel_hi_0600[1] = 0x01u;
    /* inc $B2; lda $B2; cmp #$BB; bcc L899A. */
    frame->zb2_step_timer++;
    if (frame->zb2_step_timer >= 0xBBu) {
        /* Walked long enough → begin the flash-attack sequence (stage 3). */
        frame->obj_state_04e0[1] = 0x00u;   /* sta $04E1 */
        nmi->zb1_stage           = 0x03u;   /* sta $B1 */
        mm2_boss_slot_init_la10c(frame, 0x5Au);
        frame->obj_anim_06a0[1]  = 0x03u;   /* sta $06A1 */
        (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
        mm2_track_queue_push_lc051(frame, 0x21u);   /* lda #$21; jsr $C051 */
        return;
    }
    /* L899A: jsr $8AE4 — walk physics + wall/floor probe (sets $03). */
    (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
    /* lda $03; beq L89B5 — no horizontal wall hit → keep walking. */
    if (frame->z03_xcol_result == 0u) { return; }
    /* lda $B1; cmp #$06; beq L89B5 — frozen (time-stopped) → skip. */
    if (nmi->zb1_stage == 0x06u) { return; }
    /* Hit a wall → hop (stage 5). */
    frame->obj_state_04e0[1] = 0x00u;
    nmi->zb1_stage           = 0x05u;
    mm2_boss_slot_init_la10c(frame, 0x5Du);
}

/* L89B6: Flash Man prep (stage 3).  Halts, waits for the arm-raise anim frame,
 * then spawns the screen-flash object (slot 15) and advances to attack. */
static void mm2_flashman_prep_l89b6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* lda #$00; sta $0621; sta $0601 — halt horizontal motion. */
    frame->obj_xvel_lo_0620[1] = 0x00u;
    frame->obj_xvel_hi_0600[1] = 0x00u;
    /* lda $06A1; cmp #$07; bne L8A08 — wait for arm-raise anim frame 7. */
    if (frame->obj_anim_06a0[1] == 0x07u) {
        /* Spawn the flash/lightning object in slot 15. */
        frame->obj_type_0400[15]    = 0x5Fu;                    /* sta $040F */
        frame->obj_flags_0420[15]   = 0x80u;                    /* sta $042F */
        frame->obj_x_hi_0460[15]    = 0x80u;                    /* sta $046F */
        frame->obj_y_hi_04a0[15]    = 0x80u;                    /* sta $04AF */
        frame->obj_x_page_0440[15]  = frame->obj_x_page_0440[1];/* $0441→$044F */
        frame->obj_yvel_lo_0660[15] = 0x00u;                    /* sta $066F */
        frame->obj_yvel_hi_0640[15] = 0x00u;                    /* sta $064F */
        frame->obj_xvel_hi_0600[15] = 0x00u;                    /* sta $060F */
        frame->obj_xvel_lo_0620[15] = 0x00u;                    /* sta $062F */
        frame->obj_draw_0680[15]    = 0x00u;                    /* sta $068F */
        frame->obj_anim_06a0[15]    = 0x00u;                    /* sta $06AF */
        nmi->zaa                    = 0x04u;                    /* lda #$04; sta $AA */
        mm2_pal_0366_set(frame, nmi, 0x20u);                    /* lda #$20; sta $0366 */
        frame->obj_state_04e0[1]    = 0x06u;                    /* lda #$06; sta $04E1 */
        frame->zb2_step_timer       = 0x1Fu;                    /* lda #$1F; sta $B2 */
        nmi->zb1_stage++;                                       /* inc $B1 (3→4) */
        mm2_boss_slot_init_la10c(frame, 0x5Bu);
    }
    /* L8A08: jsr $8AE4. */
    (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
}

/* L8A0C: Flash Man attack (stage 4).  While the flash animation plays, fires an
 * upward-aimed shot every 6 frames; when the anim reaches frame 2 the flash is
 * dismissed and Flash Man returns to walking. */
static void mm2_flashman_attack_l8a0c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    uint8_t saved_py, quot, rem, spawn_slot, sec_slot, facing, off_idx;

    /* lda #$0F; sta $0366 -- this is what ENDS Flash Man's screen flash.  It
     * used to write the shadow alone while the $20 at L89B6 above wrote the
     * upload alias too, so the backdrop stuck white for the rest of the fight:
     * 835 differing palette frames on flashman, 1920 on flashmanDiff. */
    mm2_pal_0366_set(frame, nmi, 0x0Fu);
    /* lda $06A1; beq L8A08 — anim frame 0: nothing yet. */
    if (frame->obj_anim_06a0[1] == 0u) {
        (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
        return;
    }
    /* cmp #$02; bne L8A35. */
    if (frame->obj_anim_06a0[1] == 0x02u) {
        /* Flash finished → resume walking (stage 2). */
        nmi->zb1_stage           = 0x02u;   /* lda #$02; sta $B1 */
        nmi->zaa                 = 0x00u;   /* lda #$00; sta $AA */
        frame->zb2_step_timer    = 0x00u;   /* sta $B2 */
        frame->obj_state_04e0[1] = 0x00u;   /* sta $04E1 */
        frame->obj_flags_0420[15] >>= 1;    /* lsr $042F — deactivate flash obj */
        mm2_boss_slot_init_la10c(frame, 0x5Cu);
        mm2_facing_dist_la209(frame);       /* jsr $A209 */
        (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
        return;
    }
    /* L8A35: jsr $A209; lda #$00; sta $0681. */
    mm2_facing_dist_la209(frame);
    frame->obj_draw_0680[1] = 0x00u;
    /* dec $B2; bne L8A08 — fire on the shot cadence only. */
    frame->zb2_step_timer--;
    if (frame->zb2_step_timer != 0u) {
        (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
        return;
    }
    /* L8A41: lda #$06; sta $B2 — reset the shot cadence. */
    frame->zb2_step_timer = 0x06u;
    /* lda $04A0; pha — save player Y before faking it as the aim target. */
    saved_py = frame->obj_y_hi_04a0[0];
    /* lda $4A; sta $01; lda #$50; sta $02; jsr $C84E — rem = $4A % 0x50. */
    mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x50u, &quot, &rem);
    (void)quot;
    /* sec; lda $04A1; sbc #$28; clc; adc $04; sta $04A0.
     * fake player Y = (bossY - 0x28) + ($4A % 0x50). */
    frame->obj_y_hi_04a0[0] =
        (uint8_t)((uint8_t)(frame->obj_y_hi_04a0[1] - 0x28u) + rem);
    /* lda #$35; ldx #$01; jsr $A352 — spawn shot type $35; bcs L8A9A on fail. */
    spawn_slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x35u, cbs);
    if (spawn_slot != 0xFFu) {
        /* clc; tya; adc #$10; tax; stx $2B — secondary slot index. */
        sec_slot = (uint8_t)(spawn_slot + 0x10u);
        frame->z2b_spawn_timer = sec_slot;
        /* ldy #$00; lda $0421; and #$40; pha; bne L8A83; iny.
         * off_idx = 0 when facing right (bit6 set), else 1. */
        facing  = (uint8_t)(frame->obj_flags_0420[1] & 0x40u);
        off_idx = (facing != 0u) ? 0u : 1u;
        /* clc; lda $0460,X; adc $8AAB,Y; sta $0460,X (X≥16 → obj_2_x_hi_0470). */
        frame->obj_2_x_hi_0470[spawn_slot] =
            (uint8_t)(frame->obj_2_x_hi_0470[spawn_slot] + k_l8aab_xoff[off_idx]);
        /* pla; tay (Y=facing bit); lda #$60; sta $00; jsr $A3A3.
         * z08=0 (lo), z09=8 (hi) set above. */
        mm2_aim_vel_la3a3(frame, sec_slot, facing, 0x60u, 0x00u, 0x08u);
        /* lda #$01; sta $2B. */
        frame->z2b_spawn_timer = 0x01u;
    }
    /* L8A9A: pla; sta $04A0 — restore player Y. */
    frame->obj_y_hi_04a0[0] = saved_py;
    /* L8AA0: dec $04E1; bne L8AA8; inc $06A1. */
    frame->obj_state_04e0[1]--;
    if (frame->obj_state_04e0[1] == 0u) {
        frame->obj_anim_06a0[1]++;
    }
    /* L8AA8: jmp $8A08. */
    (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
}

/* L8AAD: Flash Man leap (stage 5).  Launches upward once, then falls under
 * gravity; on landing returns to walking (stage 2). */
static void mm2_flashman_leap_l8aad(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* lda $04E1; bne L8ACA — one-time launch setup. */
    if (frame->obj_state_04e0[1] == 0u) {
        mm2_facing_dist_la209(frame);           /* jsr $A209 */
        frame->obj_yvel_lo_0660[1] = 0x00u;     /* sta $0661 */
        frame->obj_xvel_hi_0600[1] = 0x00u;     /* sta $0601 */
        frame->obj_yvel_hi_0640[1] = 0x04u;     /* lda #$04; sta $0641 */
        frame->obj_xvel_lo_0620[1] = 0x80u;     /* lda #$80; sta $0621 */
        frame->obj_state_04e0[1]++;             /* inc $04E1 */
    }
    /* L8ACA: jsr $8AE4 — physics; A != 0 once we touch down. */
    if (mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs) == 0u) { return; }
    /* lda $B1; cmp #$06; beq L8ACF — frozen → stay in the leap state. */
    if (nmi->zb1_stage == 0x06u) { return; }
    /* Landed → resume walking (stage 2). */
    frame->obj_state_04e0[1] = 0x00u;
    nmi->zb1_stage           = 0x02u;
    mm2_boss_slot_init_la10c(frame, 0x5Cu);
    /* ROM 8AE1→8AE4: after JSR $A10C the leap-end code FALLS THROUGH into the
     * tick body ($8AE4) a second time — it is not a JSR, so this extra pass runs
     * every time the leap ends.  On a hit z05a8=0x12 (set by the first tick's hit
     * path) so this second pass takes the z05a8!=0 branch = LA14F (a second Y
     * position/gravity integration) + wall check; on a normal landing z05a8=0 so
     * it re-runs the contact scan.  Either way the boss physics advances one more
     * step on the leap-end frame, matching FCEUX (two $04A1 writes at PC=A16A). */
    (void)mm2_boss_tick_l8ae4(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * L8956 ($8956, bank 0B): Flash Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> walk (L8964), 3 -> prep (L89B6),
 *   4 -> attack (L8A0C), 5 -> leap (L8AAD).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_flashman_l8956(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L8B16,x / L8B1B,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_flashman_walk_l8964(frame, nmi, nmi_io, cbs);     break;
        case 0x03u: mm2_flashman_prep_l89b6(frame, nmi, nmi_io, cbs);     break;
        case 0x04u: mm2_flashman_attack_l8a0c(frame, nmi, nmi_io, cbs);   break;
        case 0x05u: mm2_flashman_leap_l8aad(frame, nmi, nmi_io, cbs);     break;
        default: break;
    }
}

/* ── Crash Man ($B3 == 7) ─────────────────────────────────────────────────
 * Sub-table L8E08 (lo) / L8E0C (hi), indexed by (zb1_stage - 1):
 *   1 -> $80D3 intro (shared), 2 -> $8CD1 launch, 3 -> $8CF6 walk/throw,
 *   4 -> $8D80 flight.
 * Shared tail L8DF0 is byte-identical to L84D9 (mm2_boss_tick_l84d9).
 * ---------------------------------------------------------------------------*/

/* L8CD1: Crash Man launch (stage 2).  Kicks off a diagonal hop and advances to
 * the walk/throw state. */
static void mm2_crashman_launch_l8cd1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    /* lda $04E1; ora #$83; sta $0421 — flags = sub-state | active|complex|bit0. */
    frame->obj_flags_0420[1] = (uint8_t)(frame->obj_state_04e0[1] | 0x83u);
    /* lda #$00; sta $0661; sta $0641 — clear Y velocity. */
    frame->obj_yvel_lo_0660[1] = 0x00u;
    frame->obj_yvel_hi_0640[1] = 0x00u;
    /* lda #$47; sta $0621; lda #$01; sta $0601 — X velocity. */
    frame->obj_xvel_lo_0620[1] = 0x47u;
    frame->obj_xvel_hi_0600[1] = 0x01u;
    mm2_boss_slot_init_la10c(frame, 0x6Au);   /* lda #$6A; jsr $A10C */
    nmi->zb1_stage++;                          /* inc $B1 (2→3) */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);  /* jsr $8DF0 */
}

/* L8CF6: Crash Man walk/throw (stage 3).  Paces back and forth, turning at the
 * arena edges; when the $05A7 timer expires (or z27 bit1 is set) computes a
 * ballistic jump toward the player and enters the flight state. */
static void mm2_crashman_walk_l8cf6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t do_throw = 0u;

    /* lda $27; and #$02; bne L8D06 — z27 bit1 forces the throw. */
    if ((frame->z27_anim_phase & 0x02u) != 0u) {
        do_throw = 1u;
    } else {
        /* lda $05A7; beq L8D58 — timer idle → walk. */
        if (nmi->z05a7_obj_hi != 0u) {
            /* dec $05A7; bne L8D58 — count down; on expiry fall to throw. */
            nmi->z05a7_obj_hi--;
            if (nmi->z05a7_obj_hi == 0u) {
                do_throw = 1u;
            }
        }
    }

    if (do_throw) {
        uint8_t z0b, q_lo, q_hi;
        /* L8D06: lda #$87; sta $0421. */
        frame->obj_flags_0420[1] = 0x87u;
        /* jsr $A209 — face player, $00 = |dx|. */
        mm2_facing_dist_la209(frame);
        /* lda $0421; sta $05A9 — snapshot facing for the flight state. */
        nmi->z05a9_obj_lo = frame->obj_flags_0420[1];
        /* lda #$ED; sta $0661; lda #$06; sta $0641 — upward launch velocity. */
        frame->obj_yvel_lo_0660[1] = 0xEDu;
        frame->obj_yvel_hi_0640[1] = 0x06u;
        /* clc; lda $00; adc #$20; sta $0B — dividend hi = |dx| + 0x20. */
        z0b = (uint8_t)(frame->z00_col_result + 0x20u);
        /* lda $4A; and #$01; beq L8D36 — odd weapon sub-type shortens the arc. */
        if ((frame->z4a_weapon_sub & 0x01u) != 0u) {
            /* sec; lda $0B; sbc #$40; bcs L8D34; lda #$00 — clamp at 0. */
            z0b = (z0b >= 0x40u) ? (uint8_t)(z0b - 0x40u) : 0x00u;
        }
        /* lda #$37; sta $0D; lda #$00; sta $0A; sta $0C; jsr $C874.
         * quotient of (0:z0b) / (0x37:0) → $0F (int), $0E (frac).  Use the
         * byte-faithful lc874_rom: the clean mm2_div16_lc874 collapses the 8
         * fractional bits (divisor seeded in the high byte), so the jump lost
         * its sub-pixel X speed (moved ~1.0 px/f instead of ~1.4). */
        lc874_rom(0x00u, z0b, 0x00u, 0x37u, &q_lo, &q_hi);
        frame->obj_xvel_hi_0600[1] = q_hi;   /* $0F int  → xvel_hi ($0601) */
        frame->obj_xvel_lo_0620[1] = q_lo;   /* $0E frac → xvel_lo ($0621) */
        mm2_boss_slot_init_la10c(frame, 0x6Bu);  /* lda #$6B; jsr $A10C */
        nmi->zb1_stage = 0x04u;              /* lda #$04; sta $B1 */
        /* bne L8D7C — tail */
    } else {
        /* L8D58: walk; turn around at the arena edges. */
        uint8_t bx = frame->obj_x_hi_0460[1];   /* ldx $0461 */
        uint8_t turn = 0u;
        if ((frame->obj_flags_0420[1] & 0x40u) != 0u) {
            /* facing right: cpx #$C8; bcc L8D7C (keep going) else turn. */
            if (bx >= 0xC8u) { turn = 1u; }
        } else {
            /* facing left: cpx #$38; bcs L8D7C (keep going) else turn. */
            if (bx < 0x38u) { turn = 1u; }
        }
        if (turn) {
            /* L8D6C: flip bit6 of both the sub-state and the flags. */
            frame->obj_state_04e0[1] ^= 0x40u;
            frame->obj_flags_0420[1] ^= 0x40u;
        }
    }
    /* L8D7C: jsr $8DF0. */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
}

/* L8D80: Crash Man flight (stage 4).  Rides the launch arc; while descending
 * (and grounded) returns to the launch state, otherwise lobs a single Crash
 * Bomb once the throw animation reaches its release frame. */
static void mm2_crashman_flight_l8d80(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    uint8_t pre_yvel;

    /* lda $05A9; sta $0421 — restore the launch-time facing. */
    frame->obj_flags_0420[1] = nmi->z05a9_obj_lo;
    /* lda $0641; php — remember pre-move vertical direction. */
    pre_yvel = frame->obj_yvel_hi_0640[1];
    /* jsr $8DF0 — physics + contact. */
    mm2_boss_tick_l84d9(frame, nmi, nmi_io, cbs);
    /* lda #$0B; sta $01; lda #$0C; sta $02; jsr $A2D4 — wall/floor probe ($00). */
    mm2_boss_wall_check_la2d4(frame, 0x0Bu, 0x0Cu);
    /* plp; bmi L8DA7 — was descending → landing / bomb check. */
    if ((pre_yvel & 0x80u) != 0u) {
        /* L8DA7: lda $00; beq L8DB6. */
        if (frame->z00_col_result != 0u) {
            /* Landed → return to the launch state and reset the pace timer. */
            nmi->zb1_stage    = 0x02u;   /* lda #$02; sta $B1 */
            nmi->z05a7_obj_hi = 0x9Cu;   /* lda #$9C; sta $05A7 */
        } else {
            /* L8DB6: airborne — release a bomb at the throw frame. */
            if (frame->obj_anim_06a0[1] == 0x02u &&   /* cmp #$02; bne L8DE4 */
                frame->obj_draw_0680[1] == 0u) {      /* lda $0681; bne L8DE4 */
                /* lda #$5E; jsr $A22D; bcc L8DE4 — skip if a bomb already exists. */
                if (mm2_find_secondary_la22d(frame, 0x5Eu) == 0xFFu) {
                    /* lda #$5E; ldx #$01; jsr $A352; bcs L8DE4. */
                    uint8_t slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x5Eu, cbs);
                    if (slot != 0xFFu) {
                        /* clc; tya; adc #$10; tax; stx $2B. */
                        uint8_t sec = (uint8_t)(slot + 0x10u);
                        frame->z2b_spawn_timer = sec;
                        /* lda #$24; sta $08; lda #$06; sta $09; jsr $A38C. */
                        mm2_aim_setup_la38c(frame, sec, 0x24u, 0x06u);
                    }
                }
            }
        }
    } else {
        /* Ascending path. L8D9B: lda $0641; bpl L8DE4 — still rising → tail. */
        if ((frame->obj_yvel_hi_0640[1] & 0x80u) != 0u) {
            /* Crest reached (now descending) → switch to the falling anim. */
            frame->obj_anim_06a0[1] = 0x01u;   /* lda #$01; sta $06A1 */
        }
    }
    /* L8DE4: lda $06A1; bne L8DEC; sta $0681 — clear draw while anim idle. */
    if (frame->obj_anim_06a0[1] == 0u) {
        frame->obj_draw_0680[1] = 0x00u;
    }
    /* L8DEC: jsr $A209. */
    mm2_facing_dist_la209(frame);
}

/* ---------------------------------------------------------------------------
 * L8CC3 ($8CC3, bank 0B): Crash Man AI dispatch — routes on (zb1_stage - 1).
 *   1 -> intro (L80D3), 2 -> launch (L8CD1), 3 -> walk/throw (L8CF6),
 *   4 -> flight (L8D80).
 * ---------------------------------------------------------------------------*/
static void mm2_boss_crashman_l8cc3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* dex; lda L8E08,x / L8E0C,x — sub-handler index = zb1_stage - 1. */
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boss_intro_shared_l80d3(frame, nmi, nmi_io, cbs); break;
        case 0x02u: mm2_crashman_launch_l8cd1(frame, nmi, nmi_io, cbs);   break;
        case 0x03u: mm2_crashman_walk_l8cf6(frame, nmi, nmi_io, cbs);     break;
        case 0x04u: mm2_crashman_flight_l8d80(frame, nmi, nmi_io, cbs);   break;
        default: break;
    }
}

/* ===========================================================================
 * Mecha Dragon boss-AI (bank 0B, $B3 == 8): L8E10 7-state machine dispatched
 * by $B1.  States 1-2 (intro + body-segment spawn) are lifted; combat states
 * 3-7 fall through to a no-op until lifted.
 * ===========================================================================*/

/* State-1 lair-fill (LD1DF nametable-stream) tables and state-2 palette. */
/* 15 B, from the player's assets (MM2_ETBL_L8EF7_DRAGON_CNT); bound in fl_bind_tables. */
static const uint8_t *k_l8ef7_dragon_cnt;
/* 15 B, from the player's assets (MM2_ETBL_L8ED9_DRAGON_HI); bound in fl_bind_tables. */
static const uint8_t *k_l8ed9_dragon_hi;
/* 15 B, from the player's assets (MM2_ETBL_L8EE8_DRAGON_LO); bound in fl_bind_tables. */
static const uint8_t *k_l8ee8_dragon_lo;
/* 16 B, from the player's assets (MM2_ETBL_L8F06_DRAGON_DATA); bound in fl_bind_tables. */
static const uint8_t *k_l8f06_dragon_data;
static const uint8_t k_l8f7a_dragon_pal[16] = {
    0x0Fu,0x30u,0x29u,0x19u,0x0Fu,0x27u,0x11u,0x19u,0x0Fu,0x11u,0x29u,0x19u,0x0Fu,0x27u,0x29u,0x19u };

/* State 1 ($8E1E): dragon-lair nametable fade-in intro.  Sub-dispatched by
 * $04E1 (0=delay, 1/2=stream tiles, 3=finish); when done advances $B1 to state
 * 2.  The gameplay-relevant outputs are the frame timing and the final $05A7
 * value the body segments later read as their flags. */
static void mm2_dragon_intro_l8e1e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t e1 = frame->obj_state_04e0[1];
    uint8_t x, y;

    if (e1 == 0u) {
        /* $8E23: lda #$09; jsr LC5F1 — stream 32 bytes of the dragon's sprite
         * CHR (bank 9 $B800+, pointed by $05A7:$05A9) into the LD1DF DMA buffer
         * for CHR $17E0+, advancing source + destination by $20.  Skipping this
         * left the dragon body drawn with leftover (block) CHR. */
        if (cbs != NULL && cbs->chr_read_byte != NULL) {
            uint16_t src = (uint16_t)(((uint16_t)nmi->z05a7_obj_hi << 8) | nmi->z05a9_obj_lo);
            unsigned t;
            for (y = 0u; y < 0x20u; y++) {
                nmi->nmi_ld1df_stream_03b8[y] =
                    cbs->chr_read_byte(0x09u, (uint16_t)(src + y), cbs->chr_read_user);
            }
            nmi->z47_stream_upload_count = 0x20u;                 /* sta $47 */
            t = (unsigned)nmi->nmi_ld1df_addr_03b7 + 0x20u;      /* $03B7 += $20 */
            nmi->nmi_ld1df_addr_03b7 = (uint8_t)t;
            nmi->nmi_ld1df_addr_03b6 = (uint8_t)(nmi->nmi_ld1df_addr_03b6 + (uint8_t)(t >> 8));
            t = (unsigned)nmi->z05a9_obj_lo + 0x20u;             /* $05A9 += $20 */
            nmi->z05a9_obj_lo = (uint8_t)t;
            nmi->z05a7_obj_hi = (uint8_t)(nmi->z05a7_obj_hi + (uint8_t)(t >> 8));
        }
        if (++frame->zb2_step_timer == 0x40u) {
            frame->obj_state_04e0[1] = 1u;
            frame->zb2_step_timer = 0u;
            nmi->z05a7_obj_hi = 0x80u;
        }
        return;
    }
    if (e1 == 1u) {
        x = frame->zb2_step_timer;
        nmi->nmi_ld1df_addr_03b6 = k_l8ed9_dragon_hi[x];
        nmi->nmi_ld1df_addr_03b7 = k_l8ee8_dragon_lo[x];
        nmi->z47_stream_upload_count = k_l8ef7_dragon_cnt[x];
        for (y = 0u; y < k_l8ef7_dragon_cnt[x]; y++) {
            nmi->nmi_ld1df_stream_03b8[y] = nmi->z05a7_obj_hi;   /* sta $03B8,y */
            nmi->z05a7_obj_hi++;                                 /* inc $05A7 */
        }
        if (++frame->zb2_step_timer == 0x0Fu) {
            frame->obj_state_04e0[1] = 2u;
            frame->zb2_step_timer = 0u;
        }
        return;
    }
    if (e1 == 2u) {
        x = frame->zb2_step_timer;
        if (x != 0x10u) {
            nmi->nmi_ld1df_addr_03b6 = 0x23u;
            nmi->nmi_ld1df_addr_03b7 = (uint8_t)((uint8_t)(x << 1) + 0xD0u);
            for (y = 0u; y < 4u; y++) {
                nmi->nmi_ld1df_stream_03b8[y] = k_l8f06_dragon_data[(uint8_t)(x + y)];
            }
            nmi->z47_stream_upload_count = 4u;
            frame->zb2_step_timer = (uint8_t)(x + 4u);
            return;
        }
        /* $8E9F: x == $10 → advance to e1=3, $B2=$1E, fall into $8EB0. */
        frame->obj_state_04e0[1] = 3u;
        nmi->nmi_ld1df_addr_03b6 = 0x23u;
        nmi->nmi_ld1df_addr_03b7 = 0xE0u;
        frame->zb2_step_timer = 0x1Eu;
    }
    /* $8EB0 (e1 >= 3): clear the stream, advance the DMA address, count down. */
    for (y = 0u; y < 0x20u; y++) { nmi->nmi_ld1df_stream_03b8[y] = 0u; }
    nmi->z47_stream_upload_count = 0x20u;
    {
        unsigned s = (unsigned)nmi->nmi_ld1df_addr_03b7 + 0x20u;
        nmi->nmi_ld1df_addr_03b7 = (uint8_t)s;
        nmi->nmi_ld1df_addr_03b6 = (uint8_t)(nmi->nmi_ld1df_addr_03b6 + (uint8_t)(s >> 8));
    }
    if (--frame->zb2_step_timer == 0u) {
        nmi->zb1_stage++;                          /* inc $B1 → state 2 */
        frame->obj_state_04e0[1] = 0u;
    }
}

/* State 2 ($8F16): spawn the dragon body.  Sub-dispatched by $04E1: 0 spawns
 * the $67 head (which descends and, via its LB9CE handler, bumps $04E1 to 2);
 * 2 loads the palette, seeds slot-1 position (LA451), sets $B1=3 (state 3) and
 * spawns the $65/$66 body segments. */
static void mm2_dragon_spawn_body_l8f16(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                        const MM2GameFrameCallbacks *cbs)
{
    uint8_t e1 = frame->obj_state_04e0[1];
    uint8_t y;
    int i;

    if (e1 == 0u) {
        y = mm2_boss_shot_spawn_la352(frame, nmi, 0x67u, cbs);  /* lda #$67; ldx #$01; jsr LA352 */
        if (y != 0xFFu) {
            frame->obj_2_x_page_0450[y] = frame->z20_scroll_x_hi; /* lda $20; sta $0450,y */
            frame->obj_2_x_hi_0470[y]   = 0x30u;                  /* lda #$30; sta $0470,y */
            frame->obj_2_y_hi_04b0[y]   = 0xE0u;                  /* lda #$E0; sta $04B0,y */
        }
        frame->obj_state_04e0[1]++;                              /* inc $04E1 */
        return;
    }
    if (e1 != 2u) { return; }                                    /* L8F35/L8F3A: only $04E1==2 */

    for (i = 0x0F; i >= 0; i--) {                                /* $8F3E: lda $8F7A,x; sta $0356,x */
        /* $0356 is the live palette (all four BG rows) — the Mecha Dragon room
         * palette has to go to nmi->nmi_palette_stream to be uploaded. */
        frame->obj_pattern_0356[i]   = k_l8f7a_dragon_pal[i];
        nmi->pal_out_0356[i]         = k_l8f7a_dragon_pal[i];
        nmi->nmi_palette_stream[i]   = k_l8f7a_dragon_pal[i];
    }
    mm2_boss_spawn_la451(frame, nmi);                            /* jsr LA451 */
    nmi->zb1_stage = 0x03u;                                      /* lda #$03; sta $B1 (state 3) */
    frame->zb2_step_timer = 0x5Du;                              /* lda #$5D; sta $B2 */
    y = mm2_boss_shot_spawn_la352(frame, nmi, 0x65u, cbs);      /* spawn $65 */
    if (y != 0xFFu) {
        frame->obj_2_x_hi_0470[y] = 0x40u;                      /* lda #$40; sta $0470,y */
        frame->obj_2_y_hi_04b0[y] = 0x87u;                      /* lda #$87; sta $04B0,y */
    }
    y = mm2_boss_shot_spawn_la352(frame, nmi, 0x66u, cbs);      /* spawn $66 */
    if (y != 0xFFu) {
        frame->obj_2_x_hi_0470[y] = 0x38u;                      /* lda #$38; sta $0470,y */
        frame->obj_2_y_hi_04b0[y] = 0xBFu;                      /* lda #$BF; sta $04B0,y */
    }
    mm2_track_queue_push_lc051(frame, 0x2Cu);                   /* lda #$2C; jsr LC051 */
}

/* L8FC9 ($8FC9, bank 0B): dragon body Y-velocity oscillator.  Bobs slot-1
 * between Y $53 and $73 by flipping the Y velocity at the limits. */
static void mm2_dragon_bob_l8fc9(MM2FrameState *frame)
{
    uint8_t yhi = frame->obj_y_hi_04a0[1];              /* $04A1 */
    if (frame->obj_state_04e0[1] == 0u) {              /* lda $04E1; bne L8FE5 */
        if (yhi >= 0x53u) {                            /* cmp #$53; bcc L8FE5 (down); bcs L8FD5 */
            frame->obj_state_04e0[1] = 0u;             /* L8FD5: sta $04E1 */
            frame->obj_yvel_hi_0640[1] = 0x00u;        /* lda #$00; sta $0641 */
            frame->obj_yvel_lo_0660[1] = 0x80u;        /* lda #$80; sta $0661 */
            return;
        }
    } else if (yhi >= 0x73u) {                         /* L8FE5: cmp #$73; bcs L8FD5 */
        frame->obj_state_04e0[1] = 0u;
        frame->obj_yvel_hi_0640[1] = 0x00u;
        frame->obj_yvel_lo_0660[1] = 0x80u;
        return;
    }
    /* L8FE5 fall-through (rising): $04E1=1, yvel = $FF:$80. */
    frame->obj_state_04e0[1] = 0x01u;                  /* lda #$01; sta $04E1 */
    frame->obj_yvel_hi_0640[1] = 0xFFu;                /* lda #$FF; sta $0641 */
    frame->obj_yvel_lo_0660[1] = 0x80u;                /* lda #$80; sta $0661 */
}

/* LA231-style: release every active $63 ride block whose X-hi is left of
 * xhi_limit.  The two ROM loops are NOT the same body and must not be shared
 * blindly:
 *
 *   state 3 ($8F8A, limit $60):  lda #$C4 / sta $0430,y
 *                                lda $4A / and #$03 / sta $0610,y   <-- x-velocity
 *   state 4 ($8FFC, limit $90):  lda #$C4 / sta $0430,y
 *                                (no $0610 write at all)
 *
 * `set_xvel` selects which.  Carrying state 3's randomised $0610 into state 4
 * gave a released block an x-velocity of $4A & 3, so it drifted sideways while
 * the ROM's drops straight down -- fullPlay2 f137311, where $4A & 3 was 2 and
 * the block's X ran away at 2 px a frame. */
static void mm2_dragon_arm_blocks(MM2FrameState *frame, uint8_t xhi_limit,
                                  uint8_t set_xvel)
{
    int y;
    for (y = 0x0F; y >= 0; y--) {
        if (frame->obj_2_type_0410[(uint8_t)y] != 0x63u ||
            !(frame->obj_hp_0430[(uint8_t)y] & 0x80u)) { continue; }   /* LA231 */
        if (frame->obj_hp_0430[(uint8_t)y] & 0x04u) { continue; }      /* and #$04; bne */
        if (frame->obj_2_x_hi_0470[(uint8_t)y] >= xhi_limit) { continue; } /* cmp; bcs */
        frame->obj_hp_0430[(uint8_t)y] = 0xC4u;                        /* sta $0430,y */
        if (set_xvel) {                                                /* $8FA8 only */
            frame->obj_hitbox_mask_0610[(uint8_t)y] =                  /* lda $4A; and #$03; sta $0610,y */
                (uint8_t)(frame->z4a_weapon_sub & 0x03u);
        }
    }
}

/* Shared tail for states 5/6 ($9084): bounce slot-1 Y velocity between Y $20
 * and $A0, then run contact with the $05A7 → $83 flag swap. */
static void mm2_dragon_fly_tail_l9084(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    bool do_bounce = false;

    if (frame->obj_anim_06a0[1] == 0u) { frame->obj_draw_0680[1] = 0u; } /* lda $06A1; bne; sta $0681 */

    /* $908C: lda $0641 / bpl $909A -- bit7 CLEAR takes the branch, so the
     * $A0 test is the FALL-THROUGH (bit7 set) and the $20 test is L909A.
     * These were swapped.  The engine integrates `y -= yvel`, so a POSITIVE
     * yvel_hi moves the dragon UP and is the one that has to bounce off the
     * $20 ceiling; with the tests crossed the dragon sailed straight through
     * both limits (fullPlay2 f137616: yvel_hi = $00, y_hi = $1F, the ROM
     * negates to $FF:$B7 and the port kept descending). */
    if (frame->obj_yvel_hi_0640[1] & 0x80u) {          /* $908F bpl not taken */
        if (frame->obj_y_hi_04a0[1] >= 0xA0u) { do_bounce = true; }     /* $9094 cmp #$A0; bcs $90A1 */
    } else {                                             /* L909A */
        if (frame->obj_y_hi_04a0[1] < 0x20u) { do_bounce = true; }      /* $909D cmp #$20; bcc $90A1 */
    }
    if (do_bounce) {                                     /* L90A1: negate the 16-bit Y velocity */
        unsigned lo = (unsigned)((frame->obj_yvel_lo_0660[1] ^ 0xFFu) + 1u);
        frame->obj_yvel_lo_0660[1] = (uint8_t)lo;
        frame->obj_yvel_hi_0640[1] =
            (uint8_t)((frame->obj_yvel_hi_0640[1] ^ 0xFFu) + (uint8_t)(lo >> 8));
    }
    frame->obj_flags_0420[1] = nmi->z05a7_obj_hi;        /* L90B6: lda $05A7; sta $0421 */
    mm2_boss_contact_l9165(frame, nmi, nmi_io, cbs);     /* jsr L9165 */
    frame->obj_flags_0420[1] = 0x83u;                    /* lda #$83; sta $0421 */
}

/* State 3 ($8F8A): main fight — arm the near blocks, bob, contact. */
static void mm2_dragon_fight_l8f8a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    mm2_dragon_arm_blocks(frame, 0x60u, 1u);   /* $8FA8: sets $0610 */
    mm2_dragon_bob_l8fc9(frame);                         /* jsr L8FC9 */
    if (--frame->zb2_step_timer == 0u) {                 /* dec $B2; bne */
        frame->zb2_step_timer = 0x5Du;                   /* lda #$5D; sta $B2 */
    }
    mm2_boss_contact_l9165(frame, nmi, nmi_io, cbs);     /* jsr L9165 */
    if (frame->obj_anim_06a0[1] == 0u) { frame->obj_draw_0680[1] = 0u; }
}

/* State 4 ($8FFC): like state 3 (wider block reach), advance to state 5 when
 * the boss HP counter ($06C1) drains to $1C. */
static void mm2_dragon_fight_l8ffc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    mm2_dragon_arm_blocks(frame, 0x90u, 0u);   /* $8FFC: no $0610 write */
    mm2_dragon_bob_l8fc9(frame);                         /* jsr L8FC9 */
    mm2_boss_contact_l9165(frame, nmi, nmi_io, cbs);     /* jsr L9165 */
    mm2_boss_anim_tick_la118(frame, nmi);                /* jsr LA118 */
    if (frame->obj_spawn_06c0[1] == 0x1Cu) {             /* lda $06C1; cmp #$1C; bne */
        frame->obj_state_04e0[1] = 0u;                   /* sta $04E1 */
        nmi->zb1_stage++;                                /* inc $B1 → state 5 */
    }
}

/* State 5 ($9064): fly right toward X $A0 (aim shots on the way), then state 6. */
static void mm2_dragon_fly_l9064(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs)
{
    if (frame->obj_state_04e0[1] == 0u) {                /* lda $04E1; bne L9071 */
        mm2_boss_setup_l90c5(frame, nmi, 0xA0u);         /* ldy #$A0; jsr L90C5 */
        frame->obj_state_04e0[1]++;                      /* inc $04E1 */
    }
    if (mm2_boss_proximity_l910a(frame, nmi, cbs) ||     /* jsr L910A; bcs L907D */
        frame->obj_x_hi_0460[1] >= 0xA0u) {              /* lda $0461; cmp #$A0; bcc L9084 */
        frame->obj_state_04e0[1] = 0u;                   /* L907D: sta $04E1 */
        nmi->zb1_stage++;                                /* inc $B1 → state 6 */
    }
    mm2_dragon_fly_tail_l9084(frame, nmi, nmi_io, cbs);  /* L9084 tail */
}

/* State 6 ($90E5): fly left toward X $58, then back to state 5. */
static void mm2_dragon_fly_l90e5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs)
{
    if (frame->obj_state_04e0[1] == 0u) {                /* lda $04E1; bne L90F7 */
        mm2_boss_setup_l90c5(frame, nmi, 0x58u);         /* ldy #$58; jsr L90C5 */
        nmi->z05a7_obj_hi = 0x83u;                       /* lda #$83; sta $05A7 */
        frame->obj_state_04e0[1]++;                      /* inc $04E1 */
    }
    /* L90F7: lda $0461; cmp #$58; beq L9100; bcs L9107 (only X <= $58 advances) */
    if (frame->obj_x_hi_0460[1] <= 0x58u) {
        frame->obj_state_04e0[1] = 0u;                   /* L9100: sta $04E1 */
        nmi->zb1_stage--;                                /* dec $B1 → state 5 */
    }
    mm2_dragon_fly_tail_l9084(frame, nmi, nmi_io, cbs);  /* jmp L9084 */
}

/* L8E10 ($8E10, bank 0B): Mecha Dragon 7-state dispatcher (X = $B1). */
static void mm2_boss_dragon_l8e10(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs)
{
    switch (nmi->zb1_stage) {           /* dex; jmp (L9205,x) — state is 1-based $B1 */
        case 0x01u: mm2_dragon_intro_l8e1e(frame, nmi, cbs);              break;
        case 0x02u: mm2_dragon_spawn_body_l8f16(frame, nmi, cbs);         break;
        case 0x03u: mm2_dragon_fight_l8f8a(frame, nmi, nmi_io, cbs);      break;
        case 0x04u: mm2_dragon_fight_l8ffc(frame, nmi, nmi_io, cbs);      break;
        case 0x05u: mm2_dragon_fly_l9064(frame, nmi, nmi_io, cbs);        break;
        case 0x06u: mm2_dragon_fly_l90e5(frame, nmi, nmi_io, cbs);        break;
        default: break;                 /* state 7 (death) not yet lifted */
    }
}

/* L9122 ($9122, bank 0B): shared Wily-boss death-fade handler, reached from
 * L9FD3 (via the LA100/LA106 zb3-dispatch table) while $B1 has bit7 set.  The
 * death table routes both the Mecha Dragon ($B3==8) and Guts Tank ($B3==10) to
 * this $9122 routine.  Fades the boss palette to black over $B2 (=$0D) steps of
 * 16 frames each, pulsing $0366 + an explosion SFX (L9382); when the fade
 * finishes it hands off to LA08B, which drains $05A9 and sets $B1=$FF to exit
 * the stage (the Mega Man warp-out).  MM2SimpleFn shape. */
static void mm2_dragon_death_fade_l9122(MM2FrameState *frame,
                                        MM2ResetNmiState *nmi, void *user)
{
    uint8_t x;
    (void)user;
    if (frame == NULL || nmi == NULL) { return; }
    /* Only the two bosses whose LA100/LA106 death entry is $9122 use this
     * handler; the others (Picopico $9369, Wily 4-6 $9369/$997B/$9D0F) have
     * their own (some still unlifted). */
    if (frame->zb3_stage_type != 0x08u && frame->zb3_stage_type != 0x0Au) { return; }

    /* 9122: lda $B2; bne L912E */
    if (frame->zb2_step_timer == 0u) {
        /* fade done: lda #$0F; sta $0366; jmp LA08B (→ $B1=$FF stage exit).
         * This is what ENDS the death on black: L9382's last strobe write is
         * the WHITE one ($30 at ROM f10796 on wilyStages), and this pin takes
         * over on the very next frame and holds $0F for the rest of the
         * sequence.  Mirror the upload alias or the port ends on a white
         * screen -- the fade loop below already mirrors all three for the same
         * reason. */
        mm2_pal_0366_set(frame, nmi, 0x0Fu);
        mm2_boss_death_la08b(frame, nmi, NULL, NULL);
        return;
    }

    /* L912E: jsr L9382 — $0366 pulse + explosion SFX every 8 frames */
    mm2_boss_sfx_l9382(frame, nmi, &frame->obj_pattern_0356[16]);

    /* lda $1C; and #$0F; bne L9164 — advance one fade step every 16 frames */
    if ((nmi->znmi_frame & 0x0Fu) != 0u) { return; }

    /* L9139: $0356[$0F..0] -= $10 (sbc; clamp to $0F on borrow).  This is the
     * boss-defeat fade to black; $0356 is the LIVE palette, so mirror it or the
     * arena stays fully lit through the whole death sequence. */
    for (x = 0x0Fu; x != 0xFFu; x--) {
        uint8_t v = (uint8_t)(frame->obj_pattern_0356[x] - 0x10u);
        v = (v & 0x80u) ? 0x0Fu : v;
        frame->obj_pattern_0356[x]   = v;
        nmi->pal_out_0356[x]         = v;
        nmi->nmi_palette_stream[x]   = v;
    }
    /* L914B: $036E[$07..0] = $0356[$18..$1F] -= $10 (clamp $0F) */
    for (x = 0x07u; x != 0xFFu; x--) {
        uint8_t v = (uint8_t)(frame->obj_pattern_0356[0x18u + x] - 0x10u);
        v = (v & 0x80u) ? 0x0Fu : v;
        frame->obj_pattern_0356[0x18u + x]   = v;
        nmi->pal_out_0356[0x18u + x]         = v;
        nmi->nmi_palette_stream[0x18u + x]   = v;
    }

    /* dec $B2; bne L9164 — on the final step, arm the LA08B hand-off */
    if (--frame->zb2_step_timer == 0u) {
        nmi->z05a7_obj_hi = 0x70u;   /* lda #$70; sta $05A7 */
    }
}

/* ---------------------------------------------------------------------------
 * L9213 ($9213, bank 0B): Picopico-kun (Wily 2 boss, $B3==9) 3-state handler.
 *   state 1 ($9221): fill the health bar (LA118) then hand to state 2.
 *   state 2 ($9245): every $1F frames spawn a pair of wall blocks (type $6A)
 *                    until 14 batches ($B2 == $0E) are placed, then state 3.
 *   state 3 ($9357): idle until the bar empties, then trigger the exit.
 * ---------------------------------------------------------------------------*/

/* L92DD: block-data group index (into L933F) per batch $B2 (0..13). */
/* 14 B, from the player's assets (MM2_ETBL_L92DD_PICO_GROUP); bound in fl_bind_tables. */
static const uint8_t *k_l92dd_pico_group;
/* L92EB: block Y position ($04B0) per spawn index ($B2*2 + 0/1). */
/* 28 B, from the player's assets (MM2_ETBL_L92EB_PICO_Y); bound in fl_bind_tables. */
static const uint8_t *k_l92eb_pico_y;
/* L9307: block X position ($0470) per spawn index. */
/* 28 B, from the player's assets (MM2_ETBL_L9307_PICO_X); bound in fl_bind_tables. */
static const uint8_t *k_l9307_pico_x;
/* L9323: block size ($04F0) per spawn index. */
/* 28 B, from the player's assets (MM2_ETBL_L9323_PICO_SIZE); bound in fl_bind_tables. */
static const uint8_t *k_l9323_pico_size;
/* L933F: 3 groups of 8 block fields (hitbox/hp/dead), selected by L92DD. */
/* 24 B, from the player's assets (MM2_ETBL_L933F_PICO_DATA); bound in fl_bind_tables. */
static const uint8_t *k_l933f_pico_data;

/* State 1 ($9221): health-bar fill. */
static void mm2_picopico_fill_l9221(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (frame->zb2_step_timer == 0u) {                /* lda $B2; bne L922C */
        frame->zb2_step_timer++;                      /* inc $B2 */
        mm2_track_queue_push_lc051(frame, 0x0Bu);     /* lda #$0B; jsr LC051 */
    }
    mm2_boss_anim_tick_la118(frame, nmi);             /* jsr LA118 */
    if (frame->obj_spawn_06c0[1] == 0x1Cu) {          /* lda $06C1; cmp #$1C */
        frame->obj_state_04e0[1] = 0x6Fu;             /* lda #$6F; sta $04E1 */
        nmi->zb1_stage++;                             /* inc $B1 → state 2 */
        frame->zb2_step_timer = 0u;                   /* lda #$00; sta $B2 */
    }
}

/* State 2 ($9245): spawn a pair of wall blocks every $1F frames. */
static void mm2_picopico_spawn_l9245(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t buf[8];
    uint8_t b2 = frame->zb2_step_timer;
    uint8_t grp, i, x, k;

    if (--frame->obj_state_04e0[1] != 0u) { return; } /* dec $04E1; bne rts */
    frame->obj_state_04e0[1] = 0x1Fu;                 /* lda #$1F; sta $04E1 */
    /* lda #$6A; jsr LA22D; bcc rts — wait until the prior $6A pair has cleared. */
    if (mm2_find_secondary_la22d(frame, 0x6Au) != 0xFFu) { return; }

    grp = k_l92dd_pico_group[b2];                     /* ldy L92DD,x */
    for (i = 0u; i < 8u; i++) {                        /* copy 8 bytes L933F[grp..] */
        buf[i] = k_l933f_pico_data[grp + i];
    }

    k = (uint8_t)(b2 << 1u);                           /* $01 = $B2*2 */
    for (x = 0u; x < 2u; x++) {
        uint8_t slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x6Au, cbs);
        if (slot < 16u) {
            frame->obj_2_y_hi_04b0[slot]       = k_l92eb_pico_y[k];
            frame->obj_2_x_hi_0470[slot]       = k_l9307_pico_x[k];
            frame->obj_size_04f0[slot]         = k_l9323_pico_size[k];
            frame->obj_hitbox_x_cmp_0650[slot] = buf[x];
            frame->obj_hitbox_mask_0610[slot]  = buf[2u + x];
            frame->obj_hp_0430[slot]           = buf[4u + x];
            frame->obj_dead_0120[slot]         = buf[6u + x];
        }
        k++;                                           /* inc $01 */
    }

    /* L92A9-L92D1: blank the two wall squares the blocks just detached from.
     * `lda $B2 / asl / sta $0C`, then a two-pass loop that runs LC8EF over the
     * SAME $9307/$92EB position tables the spawn used, writing the PPU address
     * into $03B6,$51 / $03BC,$51, and finally `lda #$82 / sta $51`.  $51 with
     * bit7 set routes LD1F9 to Mode B (LD22D), which lays the $E4-$E7 blank
     * 2x2 metatile over each square -- the mask that shows which blocks have
     * already come alive.
     *
     * This was skipped as "display-only", which is the same misreading that
     * left the boss arenas drawing the previous room's tiles: $03B6/$03BC are
     * not OAM, they are the LD1F9 upload address, and $51 is its count.  With
     * the loop absent the wall stayed whole for the entire fight. */
    {
        uint8_t oc = (uint8_t)(b2 << 1u);              /* lda $B2; asl; sta $0C */
        for (;;) {                                     /* L92AE */
            uint8_t z09 = frame->obj_x_page_0440[0];   /* lda $0440 → $09 */
            uint8_t z08 = (uint8_t)(k_l9307_pico_x[oc % 28u] & 0xF0u);
            uint8_t z0a = k_l92eb_pico_y[oc % 28u];
            mm2_oam_pack_lc8ef(nmi->z51_sprite_upload_count, z08, z09, z0a,
                               nmi->nmi_ld1f9_x_03bb,
                               nmi->nmi_ld1f9_y_03b5, NULL);
            if (nmi->z51_sprite_upload_count != 0u) { break; } /* lda $51; bne */
            nmi->z51_sprite_upload_count++;            /* inc $51 */
            oc++;                                      /* inc $0C */
        }
        nmi->z51_sprite_upload_count = 0x82u;          /* lda #$82; sta $51 */
    }

    frame->zb2_step_timer++;                            /* inc $B2 */
    if (frame->zb2_step_timer == 0x0Eu) {              /* cmp #$0E */
        nmi->zb1_stage++;                              /* inc $B1 → state 3 */
    }
}

/* State 3 ($9357): idle until the bar empties, then arm the stage exit. */
static void mm2_picopico_death_l9357(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (frame->obj_spawn_06c0[1] != 0u) { return; }    /* lda $06C1; bne L9368 */
    frame->zb2_step_timer = 0xBBu;                      /* lda #$BB; sta $B2 */
    nmi->z05aa_obj_dead++;                              /* inc $05AA */
    mm2_track_queue_push_lc051(frame, 0xFFu);          /* lda #$FF; jsr LC051 */
}

static void mm2_boss_picopico_l9213(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs)
{
    switch (nmi->zb1_stage) {            /* dex; jmp (L9395,x) — 1-based $B1 */
        case 0x01u: mm2_picopico_fill_l9221(frame, nmi);        break;
        case 0x02u: mm2_picopico_spawn_l9245(frame, nmi, cbs);  break;
        case 0x03u: mm2_picopico_death_l9357(frame, nmi);       break;
        default: break;
    }
}

/* L9369 ($9369, bank 0B): Picopico-kun ($B3==9) death handler, reached from
 * L9FD3 (LA100/LA106 table) once $B1 has bit7 set.  Counts the $B2 explosion
 * timer down (pulsing $0366 + SFX via L9382); on the final tick it arms
 * z05a7_obj_hi and hands off to LA08B, which drains $05A9 and sets $2C=$0B /
 * $B1=$FF to run the boss-defeat warp-out.  MM2SimpleFn shape. */
static void mm2_picopico_death_fade_l9369(MM2FrameState *frame,
                                          MM2ResetNmiState *nmi, void *user)
{
    (void)user;
    if (frame == NULL || nmi == NULL) { return; }

    if (frame->zb2_step_timer != 0u) {              /* lda $B2; beq L937A */
        if (--frame->zb2_step_timer != 0u) {        /* dec $B2; beq L9375 */
            mm2_boss_sfx_l9382(frame, nmi, &frame->obj_pattern_0356[16]); /* jsr L9382; rts */
            return;
        }
        nmi->z05a7_obj_hi = 0x80u;                  /* L9375: lda #$80; sta $05A7 */
    }
    mm2_pal_0366_set(frame, nmi, 0x0Fu);            /* L937A: lda #$0F; sta $0366 */
    mm2_boss_death_la08b(frame, nmi, NULL, NULL);   /* jmp LA08B */
}

/* ===========================================================================
 * Guts Tank / Guts-Dozer boss-AI (bank 0B, $B3 == 10): L939B 6-state machine.
 * Wily-3 tank boss.  The tank body is object slot 1; its position lives in the
 * boss-body accumulators B5:B6 (Y) and B7:B8:B9 (X), integrated each frame by
 * L91A4 (direction from $0421 bit6).  The visible tank is assembled from the
 * shared segment objects $69/$63/$67 (zone-gated handlers, lifted with the
 * Mecha Dragon).  States 3..6 form the drive-left / pause / drive-right / pause
 * attack loop; the fight ends via INC $05AA (the LC5A9 wrapper then runs the
 * boss-defeat warp-out — $B1 is left at 7, an out-of-range state that is never
 * re-dispatched).
 * ---------------------------------------------------------------------------*/

/* State-2 segment-spawn tables (indexed by $04E1 sub-state 0..3). */
static const uint8_t k_gutstank_wait_b8_l950d[4]    = { 0xD7u, 0xC7u, 0xA7u, 0x8Cu };
static const uint8_t k_gutstank_spawn_type_l9511[4] = { 0x69u, 0x00u, 0x63u, 0x67u };
static const uint8_t k_gutstank_spawn_yhi_l9515[4]  = { 0x7Fu, 0x00u, 0xA8u, 0x68u };
static const uint8_t k_gutstank_spawn_06f0_l9519[4] = { 0x09u, 0x00u, 0x14u, 0x06u };

/* State 1 ($93A9): boss meter fill (LA118) + the four-phase CHR-streaming intro.
 * The CHR uploads are display-only; only their per-frame counter progression is
 * reproduced so the state-2 handoff lands on the ROM-exact frame.  The ROM falls
 * through phase 2->3 and 3->4 within a single frame, so those transitions do not
 * return here. */
/* Guts Tank intro tables (bank 0B).  $A9C0/$A9CB = the nametable address hi/lo
 * for each of the 11 artwork runs, $A9D6 = their lengths; $A9E1 = the 8 x 22
 * tile rows phase 3 streams; $AA91 = the 6 x 6 attribute bytes phase 4 streams.
 * $A9E1's span overlaps $AA91 exactly as it does in the ROM. */
/* 11 B, from the player's assets (MM2_ETBL_GT_A9C0); bound in fl_bind_tables. */
static const uint8_t *k_gt_a9c0;
/* 11 B, from the player's assets (MM2_ETBL_GT_A9CB); bound in fl_bind_tables. */
static const uint8_t *k_gt_a9cb;
/* 11 B, from the player's assets (MM2_ETBL_GT_A9D6); bound in fl_bind_tables. */
static const uint8_t *k_gt_a9d6;
/* 198 B, from the player's assets (MM2_ETBL_GT_A9E1); bound in fl_bind_tables. */
static const uint8_t *k_gt_a9e1;
/* 36 B, from the player's assets (MM2_ETBL_GT_AA91); bound in fl_bind_tables. */
static const uint8_t *k_gt_aa91;

/* LC5F1 ($C5F1, fixed): copy $20 bytes from (bank, $05A7:$05A9) into the NMI
 * stream buffer, set $47 = $20, then advance BOTH the PPU destination
 * ($03B6:$03B7) and the source ($05A7:$05A9) by $20.  LD1DF uploads at the
 * ADVANCED destination on the next frame sync. */
static void mm2_chr_stream_lc5f1(MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs, uint8_t bank)
{
    unsigned int t;
    uint8_t y;

    if (nmi == NULL || cbs == NULL || cbs->chr_read_byte == NULL) { return; }
    {
        uint16_t src = (uint16_t)(((uint16_t)nmi->z05a7_obj_hi << 8)
                                  | nmi->z05a9_obj_lo);
        for (y = 0u; y < 0x20u; y++) {
            nmi->nmi_ld1df_stream_03b8[y] =
                cbs->chr_read_byte(bank, (uint16_t)(src + y), cbs->chr_read_user);
        }
    }
    nmi->z47_stream_upload_count = 0x20u;
    t = (unsigned int)nmi->nmi_ld1df_addr_03b7 + 0x20u;
    nmi->nmi_ld1df_addr_03b7 = (uint8_t)t;
    nmi->nmi_ld1df_addr_03b6 =
        (uint8_t)(nmi->nmi_ld1df_addr_03b6 + (uint8_t)(t >> 8));
    t = (unsigned int)nmi->z05a9_obj_lo + 0x20u;
    nmi->z05a9_obj_lo = (uint8_t)t;
    nmi->z05a7_obj_hi = (uint8_t)(nmi->z05a7_obj_hi + (uint8_t)(t >> 8));
}

static void mm2_gutstank_intro_l93a9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t xi, yi;
    mm2_boss_anim_tick_la118(frame, nmi);                 /* jsr LA118 (meter) */

    if (frame->obj_state_04e0[1] == 0u) {                 /* $04E1==0: setup */
        frame->z0354_scroll_tmp0 = 0x02u;                 /* sta $0354 */
        frame->z0355_scroll_tmp1 = 0x04u;                 /* sta $0355 */
        nmi->pal_frame_count_0354 = 0x02u;                /* LC427 reads these */
        nmi->pal_step_speed_0355  = 0x04u;
        nmi->z05a7_obj_hi = 0xB2u;                        /* sta $05A7 */
        nmi->z05a9_obj_lo = 0x00u;                        /* sta $05A9 */
        nmi->nmi_ld1df_addr_03b6 = 0x10u;                 /* sta $03B6 */
        nmi->nmi_ld1df_addr_03b7 = 0xE0u;                 /* sta $03B7 */
        frame->zb2_step_timer = 0x69u;                    /* sta $B2 */
        frame->obj_state_04e0[1] = 1u;                    /* inc $04E1 (falls through) */
    }
    if (frame->obj_state_04e0[1] == 1u) {                 /* phase 1: 105-frame countdown */
        /* $93DC: lda #$0B; jsr LC5F1 — 105 x $20 bytes of bank-0B $B200 into
         * CHR $1100 onward.  This is the Guts Tank arena's tile GRAPHICS; the
         * port ran the countdown without the copy, so the arena had no drawn
         * tiles at all, only sprites. */
        mm2_chr_stream_lc5f1(nmi, cbs, 0x0Bu);
        if (--frame->zb2_step_timer == 0u) {
            frame->obj_state_04e0[1] = 2u;                /* inc $04E1 */
            nmi->z05a7_obj_hi = 0x10u;                    /* sta $05A7 */
        }
        return;                                           /* ROM RTS */
    }
    if (frame->obj_state_04e0[1] == 2u) {                 /* phase 2: X++ until $0B */
        if (frame->zb2_step_timer != 0x0Bu) {
            /* $93FA: the 11 artwork runs — address from $A9C0/$A9CB, length
             * from $A9D6, payload an incrementing tile index taken from $05A7. */
            xi = frame->zb2_step_timer;
            nmi->nmi_ld1df_addr_03b6     = k_gt_a9c0[xi];
            nmi->nmi_ld1df_addr_03b7     = k_gt_a9cb[xi];
            nmi->z47_stream_upload_count = k_gt_a9d6[xi];
            for (yi = 0u; yi < k_gt_a9d6[xi]; yi++) {
                nmi->nmi_ld1df_stream_03b8[yi] = nmi->z05a7_obj_hi;
                nmi->z05a7_obj_hi++;
            }
            frame->zb2_step_timer++;
            return;                                       /* ROM RTS after copy */
        }
        nmi->nmi_ld1df_addr_03b6 = 0x21u;
        nmi->nmi_ld1df_addr_03b7 = 0xE0u;
        frame->zb2_step_timer = 0u;
        frame->obj_state_04e0[1] = 3u;                    /* inc $04E1, fall into phase 3 */
    }
    if (frame->obj_state_04e0[1] == 3u) {                 /* phase 3: X += 0x16 until $B0 */
        /* $9437: $47 = $20; $03B7 += $20 (carry into $03B6) — done BEFORE the
         * length check, so it runs on the exit pass too. */
        {
            unsigned int t = (unsigned int)nmi->nmi_ld1df_addr_03b7 + 0x20u;
            nmi->z47_stream_upload_count = 0x20u;
            nmi->nmi_ld1df_addr_03b7 = (uint8_t)t;
            nmi->nmi_ld1df_addr_03b6 =
                (uint8_t)(nmi->nmi_ld1df_addr_03b6 + (uint8_t)(t >> 8));
        }
        if (frame->zb2_step_timer != 0xB0u) {
            /* $9450: 22 tile bytes from $A9E1,X ($47 stays $20 — the ROM
             * uploads 32 and lets the last 10 trail). */
            xi = frame->zb2_step_timer;
            for (yi = 0u; yi < 0x16u; yi++) {
                nmi->nmi_ld1df_stream_03b8[yi] =
                    k_gt_a9e1[(uint8_t)(xi + yi) % (uint8_t)MM2_ETBL_LEN_GT_A9E1];
            }
            frame->zb2_step_timer = (uint8_t)(frame->zb2_step_timer + 0x16u);
            return;
        }
        nmi->nmi_ld1df_addr_03b6 = 0x23u;
        nmi->nmi_ld1df_addr_03b7 = 0xC0u;
        frame->zb2_step_timer = 0u;
        frame->obj_state_04e0[1] = 4u;                    /* inc $04E1, fall into phase 4 */
    }
    /* phase 4: X += 6 until $1E, then hand off to state 2. */
    /* $9472: $03B7 += $08 (carry into $03B6); $47 = 6. */
    {
        unsigned int t = (unsigned int)nmi->nmi_ld1df_addr_03b7 + 0x08u;
        nmi->nmi_ld1df_addr_03b7 = (uint8_t)t;
        nmi->nmi_ld1df_addr_03b6 =
            (uint8_t)(nmi->nmi_ld1df_addr_03b6 + (uint8_t)(t >> 8));
        nmi->z47_stream_upload_count = 0x06u;
    }
    if (frame->zb2_step_timer != 0x1Eu) {
        /* $948D: 6 attribute bytes from $AA91,X. */
        xi = frame->zb2_step_timer;
        for (yi = 0u; yi < 6u; yi++) {
            nmi->nmi_ld1df_stream_03b8[yi] =
                k_gt_aa91[(uint8_t)(xi + yi) % (uint8_t)MM2_ETBL_LEN_GT_AA91];
        }
        frame->zb2_step_timer = (uint8_t)(frame->zb2_step_timer + 0x06u);
        return;
    }
    nmi->z47_stream_upload_count = 0u;                     /* sta $47 */
    frame->obj_state_04e0[1] = 0u;                        /* sta $04E1 */
    nmi->z05a7_obj_hi = 0x8Bu;                            /* sta $05A7 */
    nmi->zb1_stage++;                                     /* inc $B1 -> state 2 */
}

/* Count active secondary objects of the given type (ROM LA231 scan loop). */
static uint8_t mm2_gutstank_count_active(const MM2FrameState *frame, uint8_t type)
{
    uint8_t s, n = 0u;
    for (s = 0u; s < 16u; s++) {
        if (frame->obj_2_type_0410[s] == type
            && (frame->obj_hp_0430[s] & 0x80u) != 0u) {
            n++;
        }
    }
    return n;
}

/* Tail ($9613, shared by $9563): housekeeping, weapon hitscan (LA59D), then
 * either the boss-defeat trigger or the body-position integrate (L91A4). */
static void mm2_gutstank_tail_l9613(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    if (frame->obj_anim_06a0[1] == 0u) {                  /* lda $06A1; bne $961B */
        frame->obj_draw_0680[1] = 0u;                    /* sta $0681 */
    }
    mm2_pal_0366_set(frame, nmi, 0x0Fu);                 /* lda #$0F; sta $0366 */

    if (mm2_boss_hitscan_la59d(frame, nmi, cbs)) {        /* jsr LA59D; bcc $9648 */
        /* Killing blow: stop the tank and arm the boss-defeat warp-out. */
        frame->z0354_scroll_tmp0    = 0u;                /* sta $0354 */
        frame->z0355_scroll_tmp1    = 0u;                /* sta $0355 */
        nmi->pal_frame_count_0354   = 0u;                /* LC427 reads these */
        nmi->pal_step_speed_0355    = 0u;
        frame->zb2_step_timer       = 0x0Du;             /* lda #$0D; sta $B2 */
        frame->obj_yvel_lo_0660[1]  = 0u;                /* sta $0661 */
        frame->obj_yvel_hi_0640[1]  = 0u;                /* sta $0641 */
        frame->obj_xvel_lo_0620[1]  = 0u;                /* sta $0621 */
        frame->obj_xvel_hi_0600[1]  = 0u;                /* sta $0601 */
        nmi->z05aa_obj_dead++;                           /* inc $05AA */
        nmi->zb1_stage = 0x07u;                          /* lda #$07; sta $B1 */
        return;
    }
    /* $9653: apply the drive-direction flags, integrate, then park flags $83. */
    frame->obj_flags_0420[1] = nmi->z05a7_obj_hi;        /* lda $05A7; sta $0421 */
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);    /* jsr L91A4 */
    frame->obj_flags_0420[1] = 0x83u;                    /* lda #$83; sta $0421 */
}

/* Attack cadence ($9563, called by states 3..6).  Counts $04E1 down; on wrap it
 * fires a shot (arc type-$34 when the player is far, aimed type-$35 when close),
 * then always runs the movement tail. */
static void mm2_gutstank_attack_l9563(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs)
{
    uint8_t y;

    if (--frame->obj_state_04e0[1] != 0u) {              /* dec $04E1; bne $9613 */
        mm2_gutstank_tail_l9613(frame, nmi, nmi_io, cbs);
        return;
    }
    frame->obj_state_04e0[1] = 0x3Fu;                    /* lda #$3F; sta $04E1 */
    mm2_facing_dist_la209(frame);                        /* jsr LA209 -> $00 = |dx|, facing */

    if (frame->z00_col_result >= 0x38u) {                /* cmp #$38; bcc $95C6 (close) */
        /* Far: recoil the $69 gun segment, then arc a $34 shot (max 2 live). */
        y = mm2_find_secondary_la22d(frame, 0x69u);      /* lda #$69; jsr LA22D */
        if (y != 0xFFu) { frame->obj_size_04f0[y] = 0x01u; }  /* sta $04F0,y */
        if (mm2_gutstank_count_active(frame, 0x34u) < 2u) {
            y = mm2_boss_shot_spawn_la352(frame, nmi, 0x34u, cbs);
            if (y != 0xFFu) {
                frame->obj_hp_0430[y]           = 0x87u;
                frame->obj_2_y_hi_04b0[y]       =
                    (uint8_t)(frame->obj_2_y_hi_04b0[y] + 0x30u);
                frame->obj_hitbox_x_ref_0630[y] = 0xC4u;  /* xvel_lo */
                frame->obj_hitbox_mask_0610[y]  = 0x01u;  /* xvel_hi */
                frame->obj_hitbox_x_cmp_0650[y] = 0x02u;  /* yvel_hi */
                frame->obj_hitbox_y_cmp_0670[y] = 0xD4u;  /* yvel_lo */
            }
        }
    } else {
        /* Close: aim a $35 shot; x-speed scales with the player distance. */
        uint8_t d = frame->z00_col_result;
        uint16_t v;
        d = (d >= 0x10u) ? (uint8_t)(d - 0x10u) : 0x00u; /* sec; sbc #$10; bcs/else 0 */
        v = (uint16_t)((uint16_t)d << 3u);               /* ($00-$10) * 8 */
        y = mm2_find_secondary_la22d(frame, 0x69u);
        if (y != 0xFFu) { frame->obj_size_04f0[y] = 0x00u; }
        y = mm2_boss_shot_spawn_la352(frame, nmi, 0x35u, cbs);
        if (y != 0xFFu) {
            frame->obj_hp_0430[y]           = 0x85u;
            frame->obj_2_y_hi_04b0[y]       =
                (uint8_t)(frame->obj_2_y_hi_04b0[y] + 0x10u);
            frame->obj_hitbox_x_cmp_0650[y] = 0x04u;              /* yvel_hi */
            frame->obj_hitbox_mask_0610[y]  = (uint8_t)(v >> 8u); /* xvel_hi */
            frame->obj_hitbox_x_ref_0630[y] = (uint8_t)(v & 0xFFu); /* xvel_lo */
        }
        frame->obj_anim_06a0[1] = 0x01u;                 /* sta $06A1 */
    }
    mm2_gutstank_tail_l9613(frame, nmi, nmi_io, cbs);
}

/* State 2 ($94AD): drive in and assemble the tank, spawning the $69/$63/$67
 * segments as the body reaches successive $B8 thresholds. */
static void mm2_gutstank_spawn_l94ad(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs)
{
    uint8_t x, y;

    if ((frame->obj_flags_0420[1] & 0x80u) == 0u) {      /* lda $0421; bmi $94B7 */
        frame->obj_x_hi_0460[1] = 0xFFu;                 /* lda #$FF; sta $0461 */
    }
    x = frame->obj_state_04e0[1];                        /* ldx $04E1 */
    if (frame->zb8_scroll_aux3 == k_gutstank_wait_b8_l950d[x]) {  /* lda $B8; cmp $950D,x */
        if (x == 0x01u) {                                /* cpx #$01; bne $94D2 */
            frame->obj_flags_0420[1] = 0x8Bu;            /* lda #$8B; sta $0421 */
            frame->obj_x_lo_0480[1]  = frame->zb7_scroll_aux2;  /* lda $B7; sta $0481 */
        } else {
            y = mm2_boss_shot_spawn_la352(frame, nmi,
                                          k_gutstank_spawn_type_l9511[x], cbs);
            if (y != 0xFFu) {
                frame->obj_2_y_hi_04b0[y] = k_gutstank_spawn_yhi_l9515[x];  /* $04B0,y */
                frame->obj_2_x_hi_0470[y] = 0xFFu;                          /* $0470,y */
                frame->obj_2_x_lo_0490[y] = frame->zb7_scroll_aux2;         /* $0490,y */
                frame->obj_06f0[y]        = k_gutstank_spawn_06f0_l9519[x];  /* $06F0,y */
            }
        }
        frame->obj_state_04e0[1]++;                      /* inc $04E1 */
        if (frame->obj_state_04e0[1] == 0x04u) {         /* cmp #$04; bne $9509 */
            frame->obj_state_04e0[1] = 0x3Fu;            /* lda #$3F; sta $04E1 */
            nmi->zb1_stage++;                            /* inc $B1 -> state 3 */
        }
    }
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);    /* jsr L91A4 */
}

/* State 3 ($951D): drive left; at $B8==$30 pause (state 4). */
static void mm2_gutstank_drive_left_l951d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                          const MM2ResetNmiIO *nmi_io,
                                          const MM2GameFrameCallbacks *cbs)
{
    if (frame->zb8_scroll_aux3 == 0x30u) {               /* lda $B8; cmp #$30 */
        frame->zb2_step_timer = 0x7Du;                   /* lda #$7D; sta $B2 */
        nmi->zb1_stage++;                                /* inc $B1 -> state 4 */
    }
    nmi->z05a7_obj_hi = 0x8Bu;                           /* lda #$8B; sta $05A7 (face left) */
    frame->obj_xvel_lo_0620[1] = 0x60u;                  /* lda #$60; sta $0621 */
    mm2_gutstank_attack_l9563(frame, nmi, nmi_io, cbs);  /* jsr $9563 */
}

/* State 5 ($9537): drive right; at $B8==$80 pause (state 6). */
static void mm2_gutstank_drive_right_l9537(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                           const MM2ResetNmiIO *nmi_io,
                                           const MM2GameFrameCallbacks *cbs)
{
    if (frame->zb8_scroll_aux3 == 0x80u) {               /* lda $B8; cmp #$80 */
        frame->zb2_step_timer = 0x7Du;                   /* lda #$7D; sta $B2 */
        nmi->zb1_stage++;                                /* inc $B1 -> state 6 */
    }
    nmi->z05a7_obj_hi = 0xCBu;                           /* lda #$CB; sta $05A7 (face right) */
    frame->obj_xvel_lo_0620[1] = 0x60u;                  /* lda #$60; sta $0621 */
    mm2_gutstank_attack_l9563(frame, nmi, nmi_io, cbs);
}

/* States 4 & 6 ($954D): hold in place for $B2 frames, then return to the drive
 * state (state 5 for the state-4 pause, state 3 for the state-6 pause). */
static void mm2_gutstank_pause_l954d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     const MM2GameFrameCallbacks *cbs,
                                     uint8_t next_state)
{
    if (--frame->zb2_step_timer == 0u) {                 /* dec $B2; bne $9557 */
        nmi->zb1_stage = next_state;                     /* lda $00; sta $B1 */
    }
    frame->obj_xvel_hi_0600[1] = 0u;                     /* sta $0601 */
    frame->obj_xvel_lo_0620[1] = 0u;                     /* sta $0621 */
    mm2_gutstank_attack_l9563(frame, nmi, nmi_io, cbs);  /* jsr $9563 */
}

/* L939B ($939B, bank 0B): Guts Tank ($B3==10) 6-state dispatcher (X = $B1). */
static void mm2_boss_gutstank_l939b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_gutstank_intro_l93a9(frame, nmi, cbs);                 break;
        case 0x02u: mm2_gutstank_spawn_l94ad(frame, nmi, nmi_io, cbs);         break;
        case 0x03u: mm2_gutstank_drive_left_l951d(frame, nmi, nmi_io, cbs);    break;
        case 0x04u: mm2_gutstank_pause_l954d(frame, nmi, nmi_io, cbs, 0x05u);  break;
        case 0x05u: mm2_gutstank_drive_right_l9537(frame, nmi, nmi_io, cbs);   break;
        case 0x06u: mm2_gutstank_pause_l954d(frame, nmi, nmi_io, cbs, 0x03u);  break;
        default: break;   /* $B1==7 defeat state: handled by the LC5A9 wrapper */
    }
}

/* ===========================================================================
 * Boobeam Trap boss-AI (bank 0B, $B3 == 11): L966E 2-state machine (Wily 4).
 * A ring of five fixed cannons ($6D) the player must destroy with Crash Bombs.
 * State 1 fills the meter then spawns the cannons; state 2 reuses Picopico's
 * L9357 idle-until-the-bar-empties defeat trigger.
 * ---------------------------------------------------------------------------*/
static const uint8_t k_boobeam_x_l96ad[5]  = { 0x14u, 0x44u, 0xACu, 0xECu, 0xECu };
static const uint8_t k_boobeam_y_l96b2[5]  = { 0x60u, 0x30u, 0x40u, 0x70u, 0xB0u };
static const uint8_t k_boobeam_hp_l96b7[5] = { 0xC3u, 0xC3u, 0x83u, 0x83u, 0x83u };

/* State 1 ($967C): fill the meter (LA118); once full ($06C1==$1C) spawn the 5
 * cannons ($6D) and advance to state 2. */
static void mm2_boobeam_spawn_l967c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs)
{
    int i;
    mm2_boss_anim_tick_la118(frame, nmi);                  /* jsr LA118 */
    if (frame->obj_spawn_06c0[1] != 0x1Cu) { return; }     /* lda $06C1; cmp #$1C; bne L9686 */
    for (i = 4; i >= 0; i--) {                             /* $02 = 4 down to 0 */
        uint8_t y = mm2_boss_shot_spawn_la352(frame, nmi, 0x6Du, cbs);
        if (y != 0xFFu) {
            frame->obj_2_x_hi_0470[y] = k_boobeam_x_l96ad[i];   /* $96AD,x → $0470,y */
            frame->obj_2_y_hi_04b0[y] = k_boobeam_y_l96b2[i];   /* $96B2,x → $04B0,y */
            frame->obj_hp_0430[y]     = k_boobeam_hp_l96b7[i];  /* $96B7,x → $0430,y */
        }
    }
    nmi->zb1_stage++;                                      /* inc $B1 → state 2 */
}

/* L966E ($966E, bank 0B): Boobeam Trap ($B3==11) 2-state dispatcher (X = $B1). */
static void mm2_boss_boobeam_l966e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs)
{
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_boobeam_spawn_l967c(frame, nmi, cbs);  break;
        case 0x02u: mm2_picopico_death_l9357(frame, nmi);      break;  /* $9357 */
        default: break;
    }
}

/* ---------------------------------------------------------------------------
 * Wily Machine (Wily 5 boss, $B3 == 12): L96C0 state machine (bank 0B).
 * Dispatched by $B1 (state): 1 intro/HP-fill+weak-point spawn, 2/5 advance +
 * $6B fire, 3/6 retreat, 4 aimed $6C fire, 7 death.  Each state runs its own
 * $04E1 sub-state + $B2 timer.  The CHR/sprite-upload helpers ($C5F1/$97D4/
 * $97F8/$979B) drive display state only; the gated effects are the $B2/frame
 * timing, the $06C1 HP-bar fill, the $56 weak-point spawn, and $B1 advance.
 * ---------------------------------------------------------------------------*/
/* 20 B, from the player's assets (MM2_ETBL_WILYM_THRESH_L97C0); bound in fl_bind_tables. */
static const uint8_t *k_wilym_thresh_l97c0;
/* 22 B, from the player's assets (MM2_ETBL_WILYM_L9A8C); bound in fl_bind_tables. */
static const uint8_t *k_wilym_l9a8c;
/* 22 B, from the player's assets (MM2_ETBL_WILYM_L9AA2); bound in fl_bind_tables. */
static const uint8_t *k_wilym_l9aa2;
/* 22 B, from the player's assets (MM2_ETBL_WILYM_L9AB8); bound in fl_bind_tables. */
static const uint8_t *k_wilym_l9ab8;
/* $9ACE: the machine's ATTRIBUTE bytes, five per upload.  L97F8 indexes it with
 * $B2, and $B2 covers 0..$13 during the intro ($9730) and $14..$27 during the
 * fire state ($9929) -- so the table is 40 bytes, running exactly up to
 * $9AF6 below.  Carried at 30, the fire state's last two uploads wrote zeros to
 * $27DB and $27E3, and the machine's lower half rendered in the floor's
 * palette while its tiles, CHR, OAM and $3F00 all compared clean. */
/* 40 B, from the player's assets (MM2_ETBL_WILYM_L9ACE); bound in fl_bind_tables. */
static const uint8_t *k_wilym_l9ace;
/* $9AF6: the machine's TILE stream, consumed through $05A9 while $B2 walks
 * $0E..$15 at $9939 with L9AB8[$B2] bytes per frame.  Those counts sum to 38,
 * so that is the table's length -- $9AF6+38 is already code.  Carried at 24,
 * the last five uploads wrote zeros and row 17 of the machine went blank. */
/* 38 B, from the player's assets (MM2_ETBL_WILYM_L9AF6); bound in fl_bind_tables. */
static const uint8_t *k_wilym_l9af6;

/* L97F8 ($97F8, bank 0B): stream 5 bytes of L9ACE (indexed by $B2) into the
 * $03B8 CHR-upload buffer, advance $B2 by 5 and the $03B7 pointer by 8. */
static void mm2_wilym_sprite_col_l97f8(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t x = frame->zb2_step_timer;
    uint8_t y;
    for (y = 0u; y < 0x05u; y++) {
        nmi->nmi_ld1df_stream_03b8[y] =
            (x < MM2_ETBL_LEN_WILYM_L9ACE) ? k_wilym_l9ace[x] : 0u;   /* lda L9ACE,x */
        x++;
    }
    nmi->z47_stream_upload_count = 0x05u;                          /* sty $47 */
    frame->zb2_step_timer = x;                                     /* stx $B2 (+5) */
    nmi->nmi_ld1df_addr_03b7 = (uint8_t)(nmi->nmi_ld1df_addr_03b7 + 0x08u);
}

/* L96CE (state $B1==1): boss intro — CHR-fill the machine sprite, fill the HP
 * bar, then spawn the type-$56 weak point and advance to state 2. */
static void mm2_wilym_intro_l96ce(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs)
{
    uint8_t x;

    (void)nmi_io;
    frame->obj_draw_0680[1] = 0u;                       /* $96CE: sta $0681 */
    if (frame->obj_state_04e0[1] == 0u) {               /* $96D3: lda $04E1; bne $970D */
        nmi->z05a7_obj_hi = 0xB0u;                       /* $96E2 */
        nmi->z05a9_obj_lo = 0x00u;                       /* $96E7 */
        frame->z0354_scroll_tmp0 = 0x00u;                /* $96EC */
        frame->z0355_scroll_tmp1 = 0x00u;
        nmi->pal_frame_count_0354 = 0x00u;               /* LC427 reads these */
        nmi->pal_step_speed_0355  = 0x00u;
        for (x = 0x0Bu; x != 0xFFu; x--) {              /* $96F2: $035A..[0B] = $0F */
            frame->obj_pattern_0356[4u + x] = 0x0Fu;     /* $035A = $0356+4 */
            nmi->pal_out_0356[4u + x]       = 0x0Fu;     /* the LIVE palette */
            nmi->nmi_palette_stream[4u + x] = 0x0Fu;
        }
        nmi->nmi_ld1df_addr_03b6 = 0x15u;                /* $96FC */
        nmi->nmi_ld1df_addr_03b7 = 0xA0u;                /* $9701 */
        frame->zb2_step_timer    = 0x52u;                /* $9706 */
        frame->obj_state_04e0[1]++;                       /* $970A → 1 */
    }

    if (frame->obj_state_04e0[1] == 0x01u) {            /* $970D: cmp #$01; bne $9730 */
        /* $9714: lda #$08 / jsr LC5F1 — 82 x $20 bytes of bank-8 $B000 into CHR
         * $15C0 onward: the Wily Machine's own tile graphics.  Skipping it as
         * "display-only" left the chamber drawn with the gauntlet room's tiles
         * for the whole fight. */
        mm2_chr_stream_lc5f1(nmi, cbs, 0x08u);
        if (--frame->zb2_step_timer != 0u) { return; }   /* $9719: dec $B2; bne rts */
        frame->obj_state_04e0[1]++;                       /* $971E → 2 */
        frame->zb2_step_timer    = 0u;                    /* $9721 */
        nmi->nmi_ld1df_addr_03b6 = 0x27u;                 /* $9725 */
        nmi->nmi_ld1df_addr_03b7 = 0xCBu;                 /* $972A */
        return;
    }

    if (frame->obj_state_04e0[1] == 0x02u) {            /* $9730: cmp #$02; bne $974B */
        if (frame->zb2_step_timer == 0x14u) {            /* cpx #$14; beq $973E */
            frame->obj_state_04e0[1]++;                   /* $973E → 3 */
            frame->zb2_step_timer = 0u;                   /* $9741 */
            nmi->z05a7_obj_hi     = 0x5Cu;                /* $9745 */
            return;
        }
        mm2_wilym_sprite_col_l97f8(frame, nmi);          /* $973A */
        return;
    }

    /* $974B ($04E1 >= 3) */
    if (frame->zb2_step_timer < 0x0Eu) {                 /* cpx #$0E; bcc → $97D4 */
        mm2_boss_sprite_table_setup_l97d4(frame, nmi, frame->zb2_step_timer,
            k_wilym_l9a8c, MM2_ETBL_LEN_WILYM_L9A8C,
            k_wilym_l9aa2, MM2_ETBL_LEN_WILYM_L9AA2,
            k_wilym_l9ab8, MM2_ETBL_LEN_WILYM_L9AB8);       /* $9751 */
        return;
    }
    if (frame->zb2_step_timer < 0x13u &&                 /* cpx #$13; bcs $9774 */
        (nmi->znmi_frame & 0x03u) == 0u) {               /* lda $1C; and #$03; bne $9774 */
        mm2_boss_pattern_fill_l979b(frame, nmi, 0x04u, 0x0Fu, 0x0Bu,
                                    k_wilym_thresh_l97c0, MM2_ETBL_LEN_WILYM_THRESH_L97C0);  /* $975F */
        mm2_boss_pattern_fill_l979b(frame, nmi, 0x18u, 0x1Fu, 0x13u,
                                    k_wilym_thresh_l97c0, MM2_ETBL_LEN_WILYM_THRESH_L97C0);  /* $9768 */
        frame->zb2_step_timer++;                          /* $9771 */
        return;
    }

    /* $9774: fill the HP bar; when full spawn the weak point + advance state. */
    mm2_boss_anim_tick_la118(frame, nmi);                /* $9774 */
    if (frame->obj_spawn_06c0[1] != 0x1Cu) { return; }   /* $9777: cmp #$1C; bne rts */
    nmi->zb1_stage++;                                     /* $977E → state 2 */
    {
        uint8_t y = mm2_boss_shot_spawn_la352(frame, nmi, 0x56u, cbs);  /* $9780/$9784 */
        if (y != 0xFFu) {
            frame->obj_hp_0430[y]     = 0xABu;            /* $9787 */
            frame->obj_2_x_hi_0470[y] = 0xB0u;            /* $978C */
            frame->obj_2_y_hi_04b0[y] = 0x80u;            /* $9791 */
        }
    }
    frame->zb2_step_timer = 0x3Eu;                       /* $9796 */
}

/* L981F ($981F, bank 0B): shared move+fire body for states 2/3 (and 5/6).  Runs
 * the L9A10 hit-phase (where the player's shots drain the boss), then every $B2
 * frames spawns a type-$6B shot aimed by facing distance (A209 + div16 velocity
 * scaled by 1/$1A).  flags_val ($83 advance / $C3 retreat) drives boss facing
 * during the hit-phase; $0421 is forced back to $83 afterwards. */
static void mm2_wilym_move_l981f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs,
                                 uint8_t flags_val)
{
    uint8_t y, saved, q_lo, q_hi;

    frame->obj_flags_0420[1] = flags_val;                /* $981F: sta $0421 */
    nmi->z05a7_obj_hi        = flags_val;                /* $9822: sta $05A7 */
    mm2_boss_hit_phase_l9a10(frame, nmi, nmi_io, cbs);   /* $9825: jsr L9A10 */
    frame->obj_flags_0420[1] = 0x83u;                    /* $9828: sta $0421 */

    if (--frame->zb2_step_timer != 0u) {                 /* $982D: dec $B2; bne $989C */
        frame->obj_flags_0420[1] = 0x83u;                /* $989C */
        return;
    }
    frame->zb2_step_timer = 0x3Eu;                       /* $9831 */

    saved = frame->obj_x_hi_0460[1];                     /* $9835: pha */
    frame->obj_x_hi_0460[1] = (uint8_t)(saved + 0x28u);  /* adc #$28; sta $0461 */
    mm2_facing_dist_la209(frame);                        /* $983F: jsr A209 → z00 = |dx| */
    frame->obj_x_hi_0460[1] = saved;                     /* $9842: pla; sta $0461 */

    /* $9846/$9854: (z00<<8)/$1A00 as 8.8 fixed point via the byte-faithful
     * lc874_rom — the clean mm2_div16_lc874 drops the $0E fractional sub-pixel,
     * freezing the shot's X sub-speed.  q_hi=$0F integer, q_lo=$0E fraction. */
    lc874_rom(0x00u, frame->z00_col_result, 0x00u, 0x1Au, &q_lo, &q_hi);

    y = mm2_boss_shot_spawn_la352(frame, nmi, 0x6Bu, cbs);  /* $9857 */
    if (y == 0xFFu) {                                    /* $985E: bcs $989C */
        frame->obj_flags_0420[1] = 0x83u;
        return;
    }
    frame->obj_2_x_hi_0470[y]      = (uint8_t)(frame->obj_x_hi_0460[1] + 0x28u); /* $9860 */
    frame->obj_2_y_hi_04b0[y]      = (uint8_t)(frame->obj_y_hi_04a0[1] + 0x36u); /* $9869 */
    frame->obj_hitbox_mask_0610[y] = q_hi;               /* $9872: $0F(int)=Xvel hi */
    frame->obj_hitbox_x_ref_0630[y] = q_lo;              /* $9877: $0E(frac)=Xvel lo */
    if (nmi->zb1_stage >= 0x04u) {                       /* $987C: cmp #$04; bcc $989C */
        frame->obj_hp_0430[y]          |= 0x04u;         /* $9882 */
        frame->obj_hitbox_x_cmp_0650[y] = 0u;            /* $9888 */
        frame->obj_hitbox_y_cmp_0670[y] = 0u;
        frame->obj_hitbox_mask_0610[y]  = 0x01u;         /* $9892 */
        frame->obj_hitbox_x_ref_0630[y] = 0x1Eu;         /* $9897 */
    }
    frame->obj_flags_0420[1] = 0x83u;                    /* $989C */
}

/* L9814 (states $B1==2/5): advance until the machine reaches x<$38, then run the
 * shared move+fire body facing $83. */
static void mm2_wilym_advance_l9814(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    if (frame->obj_x_hi_0460[1] < 0x38u) {               /* $9814: cmp #$38; bcs $981D */
        nmi->zb1_stage++;                                /* $9819: inc $B1 → retreat */
    }
    mm2_wilym_move_l981f(frame, nmi, nmi_io, cbs, 0x83u);
}

/* L98A2 (states $B1==3/6): retreat until the machine reaches x>=$98, then run the
 * shared move+fire body facing $C3. */
static void mm2_wilym_retreat_l98a2(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs)
{
    if (frame->obj_x_hi_0460[1] >= 0x98u) {              /* $98A2: cmp #$98; bcc $98AB */
        nmi->zb1_stage--;                                /* $98A9: dec $B1 → advance */
    }
    mm2_wilym_move_l981f(frame, nmi, nmi_io, cbs, 0xC3u); /* $98AB: lda #$C3; jmp $981F */
}

/* L98B0 (state $B1==4): boss reform — LA118 refills the HP bar (+1 every 4
 * frames), every $05AB frames aim a spread type-$6C shot (div8 \$4A by \$18/\$30),
 * and run the $04E1/$B2 re-form animation.  When the HP bar is full ($06C1==$1C)
 * advance to state 5 and seed the faster X drift ($0621=$A3). */
static void mm2_wilym_fire_l98b0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs)
{
    uint8_t x8, y9, quot;

    mm2_boss_anim_tick_la118(frame, nmi);                /* $98B0: refills $06C1 */
    frame->obj_draw_0680[1] = 0u;                         /* $98B3 */
    frame->obj_anim_06a0[1] = 0u;                         /* $98B8 */

    if (--nmi->z05ab_boss_seq == 0u) {                    /* $98BB: dec $05AB; bne $9901 */
        uint8_t sy;
        nmi->z05ab_boss_seq = 0x0Cu;                      /* $98C0 */
        /* $98D0/$98DF read `lda $04` -- the REMAINDER.  LC84E leaves the
         * quotient in $03 and the remainder in $04, and mm2_div8_lc84e takes
         * them in that order (quot, rem), so these took the quotient.  With
         * $4A=$3D that is 2 and 1 instead of $0D and $0D, spawning the shot
         * 11px left and 12px high of the ROM's (wilyStages f71887). */
        mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x18u, &quot, &x8);  /* $98C5: $08 = $4A%$18 */
        mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x30u, &quot, &y9);  /* $98D4: $09 = $4A%$30 */
        sy = mm2_boss_shot_spawn_la352(frame, nmi, 0x6Cu, cbs);   /* $98E3 */
        if (sy != 0xFFu) {                                        /* $98EA: bcs $9901 */
            frame->obj_2_y_hi_04b0[sy] =                          /* $98EC: $04A1-$18+$09 */
                (uint8_t)((frame->obj_y_hi_04a0[1] - 0x18u) + y9);
            frame->obj_2_x_hi_0470[sy] =                          /* $98F8: $0461+$08 */
                (uint8_t)(frame->obj_x_hi_0460[1] + x8);
        }
    }

    /* $9901: $04E1/$B2 re-form animation sub-machine. */
    if (frame->obj_state_04e0[1] == 0u) {                 /* $9901: bne $991C */
        frame->obj_type_0400[1]  = 0x73u;                 /* $9906 */
        nmi->nmi_ld1df_addr_03b6 = 0x27u;                 /* $990B */
        nmi->nmi_ld1df_addr_03b7 = 0xCBu;                 /* $9910 */
        frame->zb2_step_timer    = 0x14u;                 /* $9915 */
        frame->obj_state_04e0[1]++;                        /* $9919 */
    }
    if (frame->obj_state_04e0[1] < 0x02u) {              /* $991C: cmp #$02; bcs $9939 */
        if (frame->zb2_step_timer == 0x28u) {            /* $9923: cpx #$28; beq $992D */
            frame->zb2_step_timer = 0x0Eu;                /* $992D */
            nmi->z05a9_obj_lo     = 0u;                    /* $9931 */
            frame->obj_state_04e0[1]++;                    /* $9936 */
        } else {
            mm2_wilym_sprite_col_l97f8(frame, nmi);       /* $9929 */
            return;                                        /* $992C */
        }
    }
    if (frame->zb2_step_timer < 0x16u) {                 /* $9939: cpx #$16; bcs $9967 */
        uint8_t cnt = k_wilym_l9ab8[frame->zb2_step_timer]; /* $993F sprite table (display) */
        uint8_t yy;
        nmi->nmi_ld1df_addr_03b6 = k_wilym_l9a8c[frame->zb2_step_timer];
        nmi->nmi_ld1df_addr_03b7 = k_wilym_l9aa2[frame->zb2_step_timer];
        nmi->z47_stream_upload_count = cnt;
        for (yy = 0u; yy < cnt; yy++) {                   /* $9955: stream L9AF6[$05A9++] */
            nmi->nmi_ld1df_stream_03b8[yy] =
                (nmi->z05a9_obj_lo < MM2_ETBL_LEN_WILYM_L9AF6) ? k_wilym_l9af6[nmi->z05a9_obj_lo] : 0u;
            nmi->z05a9_obj_lo++;
        }
        frame->zb2_step_timer++;                          /* $9964 */
        return;
    }
    if (frame->obj_spawn_06c0[1] != 0x1Cu) { return; }   /* $9967: cmp #$1C; bne rts */
    nmi->zb1_stage++;                                     /* $996F → state 5 */
    frame->zb2_step_timer      = 0x3Eu;                   /* $9971 */
    frame->obj_xvel_lo_0620[1] = 0xA3u;                   /* $9975: sta $0621 */
}

/* ---------------------------------------------------------------------------
 * Alien / Wily Capsule (Wily 6, $B3==13) — state machine ($9B2A dispatcher,
 * table $9FBD/$9FC8 indexed by $B1).  This is the final boss: an 11-state
 * machine.  $B1==1 is the intro/HP-fill; the remaining states are the fight.
 * ---------------------------------------------------------------------------*/

/* $9C36 (13): per-block secondary-object Y-hi seed for the $70 structure grid. */
/* 13 B, from the player's assets (MM2_ETBL_ALIEN_L9C36); bound in fl_bind_tables. */
static const uint8_t *k_alien_l9c36;
/* $9C43 (13): per-block X-hi (hi nibble) + anim seed (lo nibble). */
/* 13 B, from the player's assets (MM2_ETBL_ALIEN_L9C43); bound in fl_bind_tables. */
static const uint8_t *k_alien_l9c43;
/* $9C50 (28): boss palette-fade table streamed during the intro animation. */
/* 28 B, from the player's assets (MM2_ETBL_ALIEN_L9C50); bound in fl_bind_tables. */
static const uint8_t *k_alien_l9c50;

/* L9B38 (bank 0B): Alien intro / HP-bar fill ($B1==1), a 4-phase ($04E1)
 * sequence.
 *   phase 0: spawn the descending container (D3E0 → type $74 into slot $0E,
 *            constant $FEC0 down-velocity carried by LEEEF), seed $B2=$7D.
 *   phase 1: wait for the container to fall to y>=$E0 (LEEEF drives it), then
 *            count $B2 down and swap the boss sprite to $76.
 *   phase 2: once the $76 anim reaches 3, stream the palette fade while $B2
 *            climbs to $FD, then swap the boss sprite to $77.
 *   phase 3: slide the boss right to x=$D8, fill the HP bar via LA118, and when
 *            full advance to state 2 + spawn the 13-block $70 body grid. */
/* $0356 is the live palette and has three representations in the port: the
 * frame shadow, nmi->pal_out_0356 and nmi->nmi_palette_stream.  Only the last
 * is uploaded (mm2_reset_nmi.c LD1DF), so every write has to reach all three or
 * the change is invisible.  The alien cutscene writes $0356 in five places --
 * the $9E30 lit-room load, the $9E7B brighten ramp, $0366's flash, $0370's
 * blink and the $0374/$0375 pair -- and all of them were shadow-only. */
static void mm2_alien_pal_set(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t idx, uint8_t v)
{
    frame->obj_pattern_0356[idx]   = v;
    nmi->pal_out_0356[idx]         = v;
    nmi->nmi_palette_stream[idx]   = v;
}

static void mm2_alien_intro_l9b38(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2GameFrameCallbacks *cbs)
{
    uint8_t x, y, base, t;

    if (frame->obj_state_04e0[1] == 0u) {               /* $9B38: lda $04E1; bne $9B5D */
        mm2_spawn_secondary_ld3e0(frame, 0x0Fu, 0x0Eu); /* $9B3D: ldy #$0F; ldx #$0E */
        frame->obj_y_hi_04a0[14] = 0x08u;               /* $9B44: sta $04AE */
        frame->obj_x_hi_0460[14] = 0xB4u;               /* $9B49: sta $046E */
        frame->zb2_step_timer    = 0x7Du;               /* $9B4E: sta $B2 */
        frame->z0354_scroll_tmp0 = 0u;                  /* $9B52 */
        frame->z0355_scroll_tmp1 = 0u;
        nmi->pal_frame_count_0354 = 0u;                 /* LC427 reads these */
        nmi->pal_step_speed_0355  = 0u;
        frame->obj_state_04e0[1]++;                      /* $9B5A → 1 */
    }

    if (frame->obj_state_04e0[1] < 0x02u) {             /* $9B5D: cmp #$02; bcs $9B95 */
        /* phase 1 */
        if (frame->obj_flags_0420[14] & 0x80u) {        /* $9B64: lda $042E; bpl $9B7D */
            if (frame->obj_y_hi_04a0[14] < 0x90u) { return; }  /* $9B69: cmp #$90; bcc rts */
            frame->obj_flags_0420[1] = 0x83u;           /* $9B70: ldx #$83; stx $0421 */
            if (frame->obj_y_hi_04a0[14] < 0xE0u) { return; }  /* $9B75: cmp #$E0; bcc rts */
            frame->obj_flags_0420[14] >>= 1u;           /* $9B79: lsr $042E */
            return;
        }
        if (--frame->zb2_step_timer != 0u) { return; }  /* $9B7D: dec $B2; bne rts */
        for (x = 0u; x <= 2u; x++) {                     /* $9B81: $9C50[0..2] → $036F,X */
            /* SP2 entries 1..3: the alien's own colours.  Shadow-only, so the
             * alien rendered in the previous room's palette -- blue, with the
             * face colour landing on black. */
            mm2_alien_pal_set(frame, nmi, (uint8_t)(25u + x), k_alien_l9c50[x]);
        }
        frame->obj_state_04e0[1]++;                      /* $9B8C → 2 */
        mm2_boss_slot_init_la10c(frame, 0x76u);         /* $9B8F: lda #$76; jsr LA10C */
        return;
    }

    if (frame->obj_state_04e0[1] == 0x02u) {            /* $9B95: bne $9BD5 */
        /* phase 2 */
        if (frame->obj_anim_06a0[1] != 0x03u) { return; }  /* $9B97: lda $06A1; cmp #$03 */
        frame->obj_draw_0680[1] = 0u;                    /* $9B9E: sta $0681 */
        base = (frame->zb2_step_timer < 0x7Du) ? 0x0Au : 0x12u;  /* $9BA3/$9BA5/$9BAB */
        if (frame->zb2_step_timer & 0x04u) {             /* $9BAD: and #$04; beq $9BB8 */
            base = (uint8_t)(base + 0x08u);              /* $9BB3 */
        }
        x = base;
        for (y = 7u; y != 0xFFu; y--) {                  /* $9BB8: ldy #$07 (Y=7..0) */
            /* The alien's two-frame colour cycle across SP2+SP3 ($036E,Y). */
            mm2_alien_pal_set(frame, nmi, (uint8_t)(0x18u + y), k_alien_l9c50[x]);
            x--;
        }
        frame->zb2_step_timer++;                         /* $9BC4: inc $B2 */
        if (frame->zb2_step_timer != 0xFDu) { return; }  /* cmp #$FD; bne rts */
        frame->obj_state_04e0[1]++;                      /* $9BCC → 3 */
        mm2_boss_slot_init_la10c(frame, 0x77u);          /* $9BCF: lda #$77; jsr LA10C */
        return;
    }

    /* $9BD5: phase 3 — slide the boss right to $D8, fill the HP bar. */
    if (frame->obj_x_hi_0460[1] != 0xD8u) {             /* $9BD5: cmp #$D8; beq $9BED */
        uint16_t xv = (uint16_t)(((uint16_t)frame->obj_x_hi_0460[1] << 8)
                                 | frame->obj_x_lo_0480[1]);
        xv = (uint16_t)(xv + 0x0080u);                   /* $9BDC: $0481:$0461 += $0080 */
        frame->obj_x_lo_0480[1] = (uint8_t)xv;
        frame->obj_x_hi_0460[1] = (uint8_t)(xv >> 8);
    }
    mm2_boss_anim_tick_la118(frame, nmi);               /* $9BED: jsr LA118 */
    if (frame->obj_spawn_06c0[1] != 0x1Cu) { return; }  /* $9BF0: lda $06C1; cmp #$1C */
    nmi->zb1_stage++;                                    /* $9BF7 → state 2 */
    frame->zb2_step_timer = 0x0Eu;                       /* $9BF9: lda #$0E; sta $B2 */
    nmi->z05a7_obj_hi     = 0x3Eu;                        /* $9BFD: sta $05A7 */
    nmi->z05a9_obj_lo     = 0u;                           /* $9C02: sta $05A9 */
    mm2_alien_pal_set(frame, nmi, 9u, 0x30u);            /* $9C07: sta $035F */
    frame->z2b_spawn_timer = 0x01u;                      /* $9C0C: sta $2B */
    for (x = 0x0Cu; x != 0xFFu; x--) {                   /* $9C10: X=$0C..0 */
        mm2_boss_shot_init_la359(frame, nmi, 0x70u, x, cbs);       /* $9C14 (slot=X) */
        frame->obj_2_y_hi_04b0[x] = k_alien_l9c36[x];    /* $9C1B: sta $04B0,X */
        t = k_alien_l9c43[x];                            /* $9C21: lda $9C43,X */
        frame->obj_2_x_hi_0470[x] =
            (uint8_t)((t & 0xF0u) | 0x04u);              /* $9C29: and #$F0; ora #$04 */
        frame->obj_anim_06a0[16u + x] = (uint8_t)(t & 0x0Fu);  /* $9C2F: $06B0,X */
    }
}

/* L9CD8 (bank 0B): Alien state-2 float helper — every $1C frames advance the
 * motion phase ($05A9), then load the boss (slot 1) velocity from the 8-entry
 * $9CB8/$9CC0/$9CC8/$9CD0 pattern tables (index $05A9 & 7) and set facing from
 * bit 3.  LEEEF (LDCD0 primary loop) integrates the velocity so the boss hovers
 * in the fixed figure-eight orbit. */
static void mm2_alien_move_l9cd8(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    /* 8 B, from the player's assets. */
    const uint8_t *k_l9cb8_yvl = fl_table(MM2_ETBL_L9CB8_YVL);
    /* 8 B, from the player's assets. */
    const uint8_t *k_l9cc0_yvh = fl_table(MM2_ETBL_L9CC0_YVH);
    /* 8 B, from the player's assets. */
    const uint8_t *k_l9cc8_xvl = fl_table(MM2_ETBL_L9CC8_XVL);
    static const uint8_t k_l9cd0_xvh[8] = {0x00u,0x00u,0x01u,0x00u,0x00u,0x00u,0x01u,0x00u};
    uint8_t a, x;

    if (--frame->zb2_step_timer == 0u) {                /* $9CD8: dec $B2; bne $9CE3 */
        nmi->z05a9_obj_lo++;                             /* $9CDC: inc $05A9 */
        frame->zb2_step_timer = 0x1Cu;                  /* $9CDF: lda #$1C; sta $B2 */
    }
    a = nmi->z05a9_obj_lo;                               /* $9CE3: lda $05A9; pha */
    x = (uint8_t)(a & 0x07u);                            /* $9CE7: and #$07; tax */
    frame->obj_yvel_lo_0660[1] = k_l9cb8_yvl[x];        /* $9CEA: sta $0661 */
    frame->obj_yvel_hi_0640[1] = k_l9cc0_yvh[x];        /* $9CF0: sta $0641 */
    frame->obj_xvel_lo_0620[1] = k_l9cc8_xvl[x];        /* $9CF6: sta $0621 */
    frame->obj_xvel_hi_0600[1] = k_l9cd0_xvh[x];        /* $9CFC: sta $0601 */
    frame->obj_flags_0420[1] = (a & 0x08u) ? 0xC3u : 0x83u;  /* $9D02-$9D0B */
}

/* L9C6B (bank 0B): Alien state 2 ($B1==2) — the hovering fight.  Floats via
 * L9CD8, runs the boss-contact hit check (LA146: player shots drain the boss,
 * the boss's body deals contact damage), advances the $B7/$B8/$B9 orbit phase
 * accumulator, and every $3E frames fires a $6F homing shot aimed at the player
 * (LA352 spawn + L9053 aim).  When the boss is defeated at the weak point
 * (z02_boss_hit==1 && z05aa_obj_dead!=0) it resets $04E1 and advances to
 * state 3 ($9D0F). */
static void mm2_alien_state2_l9c6b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t xval, y;
    uint32_t acc;

    mm2_alien_move_l9cd8(frame, nmi);                   /* $9C6B: jsr $9CD8 */
    mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);    /* $9C6E: jsr LA146 */

    xval = 0x0Fu;                                       /* $9C71: ldx #$0F */
    if (frame->z02_boss_hit == 0x01u) {                 /* $9C73: lda $02; cmp #$01 */
        if (nmi->z05aa_obj_dead != 0u) {                /* $9C79: lda $05AA; beq $9C86 */
            frame->obj_state_04e0[1] = 0u;              /* $9C7E: sta $04E1 */
            nmi->zb1_stage++;                            /* $9C83: inc $B1 → state 3 */
            return;                                      /* $9C85: rts */
        }
        xval = 0x30u;                                   /* $9C86: ldx #$30 */
    }
    mm2_pal_0366_set(frame, nmi, xval);                 /* $9C88: stx $0366 */

    /* $9C8B: $B9:$B8:$B7 += $000160 (24-bit orbit-phase accumulator). */
    acc = ((uint32_t)frame->zb9_scroll_aux4 << 16)
        | ((uint32_t)frame->zb8_scroll_aux3 << 8)
        |  (uint32_t)frame->zb7_scroll_aux2;
    acc += 0x000160u;
    frame->zb7_scroll_aux2 = (uint8_t)acc;              /* $9C8C-$9C9C */
    frame->zb8_scroll_aux3 = (uint8_t)(acc >> 8);
    frame->zb9_scroll_aux4 = (uint8_t)(acc >> 16);

    mm2_facing_dist_la209(frame);                       /* $9C9E: jsr LA209 */
    if (--nmi->z05a7_obj_hi != 0u) { return; }          /* $9CA1: dec $05A7; bne $9CB7 */
    nmi->z05a7_obj_hi = 0x3Eu;                           /* $9CA6: lda #$3E; sta $05A7 */
    y = mm2_boss_shot_spawn_la352(frame, nmi, 0x6Fu, cbs);  /* $9CAB: lda #$6F; jsr LA352 */
    if (y == 0xFFu) { return; }                          /* $9CB0: bcs $9CB7 */
    mm2_boss_move_l9053(frame, 0x04u, y);               /* $9CB2: lda #$04; jsr $9053 */
}

/* Alien death cutscene data tables. */
/* 17 B, from the player's assets (MM2_ETBL_ALIEN_L9E30); bound in fl_bind_tables. */
static const uint8_t *k_alien_l9e30;
/* 20 B, from the player's assets (MM2_ETBL_ALIEN_L9E7B); bound in fl_bind_tables. */
static const uint8_t *k_alien_l9e7b;
static const uint8_t k_alien_l9eef[2] = {0x76u,0x00u};
static const uint8_t k_alien_l9ef1[2] = {0x03u,0x02u};

/* $9DAC-$9DC6: one cell of the Wily-machine reveal.
 *
 *   lda #$0C / sta $2A            ; borrow the Wily-5 layout bank
 *   lda $05A7 -> $08 / lda $05A9 -> $09
 *   jsr LCA0B                     ; emit one metatile cell into the LD11B queue
 *   lda #$0D / sta $2A            ; back to the alien zone
 *   inc $05A7 / inc $1A
 *
 * LC96B reads three things from the bank $2A selects ($0C & 7 = 4): the cell's
 * metatile id at ($05A9:$05A7), its attribute byte at $8400+id, and its four
 * tile ids at $8000+id*4.  The stream at bank-4 $8D00 is an 8x8 block of
 * metatiles -- the machine that was projecting the alien.  $05A7 runs $00..$3F,
 * so the 64 cells arrive one per frame over 64 frames as the camera pans.
 *
 * This call was skipped as "display-only", the same misreading that left the
 * three boss arenas drawing the previous room's tiles: $0300/$0304/$0308/$030C/
 * $0310/$0350 are the LD11B screen-update queue, not OAM, and $1B is its count.
 * Without it the room never changed and the reveal never happened.
 *
 * The boss handlers carry no pointer to bank 4, so the 1280-byte metatile
 * window ($8000-$84FF, all LC96B ever reads) is pulled through the generic
 * cbs->chr_read_byte reader -- the same callback LCB0C and LC5F1 use. */
static void mm2_alien_reveal_cell_l9dac(MM2FrameState *frame,
                                        MM2ResetNmiState *nmi,
                                        const MM2GameFrameCallbacks *cbs)
{
    uint8_t win[0x500];   /* bank-4 $8000-$84FF: metatile quads + attributes */
    uint8_t cell;         /* the byte ROM reads with `lda ($08),y`, Y=0 */
    uint16_t i;
    uint8_t z08, z09;

    if (frame == NULL || nmi == NULL) { return; }

    frame->z2a_zone = 0x0Cu;                       /* $9DAC: lda #$0C; sta $2A */
    z08 = nmi->z05a7_obj_hi;                       /* $9DB0: lda $05A7; sta $08 */
    z09 = nmi->z05a9_obj_lo;                       /* $9DB5: lda $05A9; sta $09 */

    if (cbs != NULL && cbs->chr_read_byte != NULL) {
        const uint8_t bank = (uint8_t)(frame->z2a_zone & 0x07u);  /* LC96F */
        const uint16_t addr = (uint16_t)(((uint16_t)z09 << 8) | z08);

        for (i = 0u; i < (uint16_t)sizeof(win); i++) {
            win[i] = cbs->chr_read_byte(bank, (uint16_t)(0x8000u + i),
                                        cbs->chr_read_user);
        }
        cell = cbs->chr_read_byte(bank, addr, cbs->chr_read_user);

        /* DO NOT REPAINT THE ROOM IN A GAUNTLET ARENA.
         *
         * This emitter is the Wily-capsule scene change: it draws the lit Wily
         * room over the arena, cell by cell, as the cutscene pans.  The ROM is
         * leaving this room for good on the way to the capsule fight and the
         * ending, so repainting it costs nothing -- but this mode stays, with
         * drops still to collect and a door to walk to, and the player is left
         * standing in a half-painted cutscene backdrop.  That is the "whole
         * screen is corrupted after the Alien fight".
         *
         * Only the DRAWING is skipped.  The counters below ($05A7, $1A) are
         * what advance the cutscene's phase, and the death does not end
         * without them -- swapping the whole handler for the plain fade every
         * other Wily boss uses was tried first and left $B2 stuck at $0C, so
         * the takeover never fired and the boss never died. */
        if (frame->ga_boss_override != 0u) {
            if (getenv("MM2_GA_EMITPROBE") != NULL) {
                static unsigned n; n++;
                if ((n % 50u) == 1u) {
                    fprintf(stderr, "ALIEN_EMIT skipped #%u (04E1=%02X)\n",
                            n, frame->obj_state_04e0[1]);
                }
            }
            goto skip_emit;
        }
        mm2_emit_stream_lc96b(                     /* $9DBA: jsr LCA0B */
            frame->z2a_zone, z08, frame->z1a_tile_col,
            &nmi->z1b_screen_update_count,
            &cell, win, sizeof(win),
            nmi->nmi_ld11b_stream_0310,
            nmi->nmi_ld11b_stream_0310 + 1u,
            nmi->nmi_ld11b_stream_0310 + 4u,
            nmi->nmi_ld11b_stream_0310 + 5u,
            nmi->nmi_ld11b_hdr_0300,
            nmi->nmi_ld11b_hdr_0304,
            nmi->nmi_ld11b_addr_0308,
            nmi->nmi_ld11b_addr_030c,
            nmi->nmi_ld11b_seed_0350);
    }
skip_emit:

    frame->z2a_zone = 0x0Du;                       /* $9DBD: lda #$0D; sta $2A */
    nmi->z05a7_obj_hi++;                           /* $9DC1: inc $05A7 */
    frame->z1a_tile_col++;                         /* $9DC4: inc $1A */
}

/* L9D0F (bank 0B): Alien death cutscene — the boss-death handler reached via
 * L9FD3 while $B1 is negative.  An 8-phase ($04E1) sequence (sub-state table
 * $9FC0/$9FCB): 1 explosion flash ($B2 countdown), 2 CHR-fade stream ($FD→$60
 * via LCB0C, +2/frame), 3 camera-pan setup that spawns the Wily capsule/pilot
 * objects and swaps the boss to type $78 (Wily), 4 Wily rises via the L9CD8
 * float pattern until $05A9==$24, 5 Wily drops and bounces off the floor twice
 * (LA249), 6 palette flash while $05A7 climbs to $41, 7 Wily lands (LA249) and
 * becomes type $7B, 8 a long fixed countdown ($05A7/$05A9/$05AB) that ends with
 * $B1=$FF so L9FD3 exits the boss to the ending.  The phase-1 LC5F1 CHR stream
 * and the phase-3 LCA0B room emitter are both real: they load and then draw the
 * lit room that reveals Wily's machine. */
static void mm2_alien_death_l9d0f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    uint8_t x, yy;

    if (frame == NULL || nmi == NULL) { return; }

    if (frame->obj_state_04e0[1] == 0u) {               /* $9D0F: ldx $04E1; bne $9D38 */
        nmi->nmi_ld1df_addr_03b7 = 0xE0u;               /* $9D16: $03B7 */
        nmi->nmi_ld1df_addr_03b6 = 0x0Fu;               /* $9D1B: $03B6 */
        nmi->z05a9_obj_lo = 0u;                          /* $9D20: $05A9 */
        nmi->z05a7_obj_hi = 0x94u;                       /* $9D25: $05A7 */
        frame->zb2_step_timer = 0x80u;                   /* $9D2A: $B2 */
        frame->obj_state_04e0[1]++;                       /* $9D2C → 1 */
        mm2_track_queue_push_lc051(frame, 0xFFu);         /* $9D32: C051($FF) */
        frame->obj_flags_0420[1] >>= 1u;                  /* $9D35: lsr $0421 */
    }

    switch (frame->obj_state_04e0[1]) {                  /* $9D38: dispatch $04E1-1 */
    case 1u:  /* $9D65 explosion flash */
        mm2_pattern_fill_l9d46(frame, nmi);              /* $9D65 */
        if (frame->zb2_step_timer != 0u) {               /* $9D68: lda $B2; beq $9D74 */
            /* $9D6C: lda #$08; jsr LC5F1 -- 128 x $20 bytes of bank-8 $9400
             * into CHR $0FE0 onward: the lit Wily room's tile graphics.  The
             * countdown ran without the copy, so the reveal had nothing to
             * draw with. */
            /* THE BG PATTERN TABLE IS NOT OURS TO REPLACE.
             *
             * This streams 128 x $20 bytes of bank-8 $9400 into CHR $0FE0
             * onward -- four kilobytes, i.e. essentially the whole BG pattern
             * table -- so the lit Wily room has graphics to be drawn with.
             * The ROM is on its way out of this room; this mode stays in it,
             * and the arena's own tiles are gone.  The nametable still holds
             * the arena's layout, so every tile index now points at a
             * different picture: the room keeps its shape and changes its
             * skin, which is what "the whole screen is corrupted after the
             * Alien fight" looks like.
             *
             * Measured, from a player's F9 dumps and reproduced here: 252 of
             * 256 BG tiles replaced, with the nametables and sprite CHR
             * byte-identical.  The $B2 countdown below is kept, so the phase
             * still ends and the cutscene still reaches its close. */
            if (frame->ga_boss_override == 0u) {
                mm2_chr_stream_lc5f1(nmi, cbs, 0x08u);
            }
            frame->zb2_step_timer--;                      /* $9D71: dec $B2 */
            return;
        }
        frame->obj_state_04e0[1]++;                       /* $9D74 → 2 */
        frame->obj_00f0[0x0Du] = 0u;                      /* $9D79: $FD=0 */
        frame->obj_00f0[0x0Eu] = 0x0Fu;                   /* $9D7D: $FE=$0F */
        return;

    case 2u:  /* $9D80 CHR-fade stream */
        mm2_pattern_fill_l9d46(frame, nmi);              /* $9D80 */
        if (frame->obj_00f0[0x0Du] < 0x60u) {            /* $9D83: lda $FD; cmp #$60 */
            /* $9D89: jsr LCB0C.  This was called for its $FD advance alone --
             * no CHR destination, no bank reader and no palette outputs -- so
             * the cutscene's CHR fade and its SP2/SP3 load never happened.
             * Wire it like L8416 does. */
            /* Same for the cutscene's CHR fade: in a gauntlet arena it runs
             * for its $FD advance alone, with no bank reader, which is what
             * keeps the phase moving without touching CHR. */
            mm2_stream_step_lcb0c(&frame->obj_00f0[0x0Du], mm2_zone_data_bank(frame),
                frame->obj_00f0[0x0Eu], NULL, 0, NULL, 0,
                (cbs != NULL && frame->ga_boss_override == 0u)
                    ? cbs->chr_read_byte : NULL,
                (frame->ga_boss_override == 0u && cbs != NULL)
                    ? cbs->chr_read_user : NULL,
                &nmi->nmi_ld1df_addr_03b6, &nmi->nmi_ld1df_addr_03b7,
                nmi->nmi_ld1df_stream_03b8, &nmi->z47_stream_upload_count,
                NULL,
                &nmi->nmi_palette_stream[25],        /* $036F (SP2) */
                &nmi->nmi_palette_stream[26],        /* $0370 */
                &nmi->nmi_palette_stream[27],        /* $0371 */
                &nmi->nmi_palette_stream[29],        /* $0373 (SP3) */
                &nmi->nmi_palette_stream[30],        /* $0374 */
                &nmi->nmi_palette_stream[31]);       /* $0375 */
            mm2_lcb64_pal_sync(frame, nmi);
            return;
        }
        /* $9D8D done → falls into $9DAC (one sub-3 pan iteration). */
        frame->obj_state_04e0[1]++;                       /* → 3 */
        nmi->z05a7_obj_hi = 0u;                           /* $9D90: $05A7 */
        nmi->z05a9_obj_lo = 0x8Du;                        /* $9D95: $05A9 */
        frame->z1a_tile_col = 0u;                         /* $9D9A: $1A */
        frame->z1b_stream_slot = 0u;                      /* $9D9E: $1B */
        nmi->z1b_screen_update_count = 0u;                /* the same ROM $1B */
        mm2_alien_reveal_cell_l9dac(frame, nmi, cbs);     /* $9DA0: beq $9DAC */
        return;

    case 3u:  /* $9DA2 camera pan → spawn Wily */
        mm2_pattern_fill_l9d46(frame, nmi);              /* $9DA2 */
        if ((nmi->z05a7_obj_hi & 0x3Fu) != 0u) {         /* $9DA5: and #$3F; beq $9DC7 */
            mm2_alien_reveal_cell_l9dac(frame, nmi, cbs); /* $9DAC-$9DC6 */
            return;
        }
        /* $9DC7 done */
        frame->obj_state_04e0[1]++;                       /* → 4 */
        frame->z20_scroll_x_hi++;                         /* $9DCA: inc $20 */
        frame->obj_x_page_0440[0]++;                      /* $9DCC: inc $0440 */
        frame->obj_x_page_0440[1]++;                      /* $9DCF: inc $0441 */
        frame->zb8_scroll_aux3 = 0u;                      /* $9DD2: $B8 */
        frame->zb9_scroll_aux4 = 0u;                      /* $B9 */
        for (x = 0x10u; x != 0xFFu; x--) {                /* $9DD8: $0356[$10..0]=$9E30 */
            mm2_alien_pal_set(frame, nmi, x, k_alien_l9e30[x]);
        }
        mm2_spawn_secondary_ld3e0(frame, 0x10u, 0x0Eu);  /* $9DE7: D3E0 Y=$10 X=$0E */
        frame->obj_flags_0420[14] = 0x80u;                /* $9DEA: $042E */
        frame->obj_y_hi_04a0[14] = 0xA7u;                 /* $9DEF: $04AE */
        frame->obj_x_hi_0460[14] = 0xE0u;                 /* $9DF4: $046E */
        mm2_spawn_secondary_ld3e0(frame, 0x11u, 0x0Du);  /* $9DFD: D3E0 Y=$11 X=$0D */
        frame->obj_x_hi_0460[13] = 0x80u;                 /* $9E02: $046D */
        frame->obj_y_hi_04a0[13] = 0x37u;                 /* $9E05: $04AD */
        frame->obj_flags_0420[1] = 0x80u;                 /* $9E0A: $0421 */
        frame->obj_y_hi_04a0[1] = 0x80u;                  /* $9E0F: $04A1 */
        frame->obj_x_hi_0460[1] = 0xD8u;                  /* $9E14: $0461 */
        frame->zb2_step_timer = 0x0Eu;                    /* $9E19: $B2 */
        nmi->z05a9_obj_lo = 0u;                            /* $9E1D: $05A9 */
        nmi->z05ab_boss_seq = 0u;                          /* $9E22: $05AB */
        mm2_boss_slot_init_la10c(frame, 0x78u);           /* $9E25: A10C($78) Wily */
        mm2_track_queue_push_lc051(frame, 0x2Au);         /* $9E2A: C051($2A) */
        return;

    case 4u:  /* $9E41 Wily rises via float pattern */
        mm2_frame_parity_l9e6d(nmi, &frame->obj_pattern_0356[26]);  /* $9E41 */
        mm2_alien_pal_set(frame, nmi, 26, frame->obj_pattern_0356[26]);
        if (nmi->z05a9_obj_lo == 0x24u) {                /* $9E44: cmp #$24; beq $9E54 */
            frame->obj_flags_0420[1] = 0x84u;             /* $9E54: $0421 */
            frame->zb2_step_timer = 0u;                   /* $B2 */
            frame->obj_xvel_hi_0600[1] = 0u;              /* $0601 */
            frame->obj_xvel_lo_0620[1] = 0u;              /* $0621 */
            frame->obj_yvel_hi_0640[1] = 0u;              /* $0641 */
            frame->obj_yvel_lo_0660[1] = 0u;              /* $0661 */
            frame->obj_state_04e0[1]++;                   /* → 5 */
            return;
        }
        mm2_alien_move_l9cd8(frame, nmi);                /* $9E4B: jsr $9CD8 */
        mm2_boss_move_la157(frame, frame->obj_flags_0420[1]);  /* $9E50: A157($03=X) */
        return;

    case 5u:  /* $9E8F Wily drops + bounces */
        mm2_frame_parity_l9e6d(nmi, &frame->obj_pattern_0356[26]);  /* $9E8F */
        mm2_alien_pal_set(frame, nmi, 26, frame->obj_pattern_0356[26]);
        mm2_boss_move_la157(frame, 0x80u);              /* $9E92: A157($80) */
        mm2_boss_y_wall_la249(frame, 0x04u, 0x04u);     /* $9E99: A249(4,4) */
        if (frame->z00_col_result == 0u) { return; }    /* $9EA2: lda $00; beq */
        x = frame->zb2_step_timer;                        /* $9EA6: ldx $B2 */
        if (x == 0x02u) {                                 /* $9EA8: cpx #$02; beq $9EBB */
            frame->obj_flags_0420[14] >>= 1u;             /* $9EBB: lsr $042E */
            mm2_boss_slot_init_la10c(frame, 0x79u);       /* $9EBE: A10C($79) */
            frame->obj_y_hi_04a0[1] = 0xA7u;              /* $9EC3: $04A1 */
            frame->obj_x_hi_0460[1] = 0xE0u;              /* $9EC8: $0461 */
            frame->zb2_step_timer = 0x3Eu;                /* $9ECD: $B2 */
            nmi->z05a7_obj_hi = 0u;                        /* $9ED1: $05A7 */
            frame->obj_state_04e0[1]++;                   /* $9ED6 → 6 */
            frame->obj_flags_0420[13] >>= 1u;             /* $9ED9: lsr $042D */
            for (x = 0x0Fu; x != 0xFFu; x--) {            /* $9EDC: lsr $0430,X */
                frame->obj_hp_0430[x] >>= 1u;
            }
            mm2_alien_pal_set(frame, nmi, 30, 0x30u);     /* $9EE4: $0374 */
            mm2_alien_pal_set(frame, nmi, 31, 0x15u);     /* $9EE9: $0375 */
            return;
        }
        frame->obj_yvel_lo_0660[1] = k_alien_l9eef[x];   /* $9EAC: $0661 */
        frame->obj_yvel_hi_0640[1] = k_alien_l9ef1[x];   /* $9EB2: $0641 */
        frame->zb2_step_timer++;                          /* $9EB8: inc $B2 */
        return;

    case 6u:  /* $9EF3 palette flash */
        if (frame->zb2_step_timer != 0u) {               /* $9EF3: lda $B2; beq $9F12 */
            if ((nmi->znmi_frame & 0x07u) == 0u) {       /* $9EF7: and #$07; bne */
                mm2_track_queue_push_lc051(frame, 0x2Bu);
            }
            mm2_alien_pal_set(frame, nmi, 16,             /* $9F02-$9F0C: $0366 */
                (nmi->znmi_frame & 0x04u) ? 0x0Fu : 0x30u);
            frame->zb2_step_timer--;                      /* $9F0F: dec $B2 */
            return;
        }
        mm2_alien_pal_set(frame, nmi, 16, 0x0Fu);         /* $9F12: $0366 */
        nmi->z05a7_obj_hi++;                               /* $9F17: inc $05A7 */
        if (nmi->z05a7_obj_hi == 0x41u) {                /* $9F1D: cmp #$41; beq $9F35 */
            frame->obj_state_04e0[1]++;                   /* $9F35 → 7 */
            mm2_boss_slot_init_la10c(frame, 0x7Au);       /* $9F38: A10C($7A) */
            frame->obj_flags_0420[1] = 0x84u;             /* $9F3D: $0421 */
            frame->obj_xvel_lo_0620[1] = 0x50u;           /* $9F42: $0621 */
            frame->obj_xvel_hi_0600[1] = 0u;              /* $9F47: $0601 */
            frame->obj_yvel_lo_0660[1] = 0x53u;           /* $9F4C: $0661 */
            frame->obj_yvel_hi_0640[1] = 0x06u;           /* $9F51: $0641 */
            return;
        }
        x = (uint8_t)((nmi->z05a7_obj_hi >> 2) & 0x1Cu); /* $9F21: lsr;lsr;and #$1C */
        for (yy = 0u; yy < 4u; yy++) {                    /* $9F26: $0362[Y]=$9E7B[X+Y] */
            /* The room-brightening ramp: BG palette 2 walks $9E7B's five rows
             * as $05A7 climbs to $41.  Shadow-only, so the room never lit. */
            mm2_alien_pal_set(frame, nmi, (uint8_t)(12u + yy),
                              k_alien_l9e7b[x + yy]);
        }
        return;

    case 7u:  /* $9F57 Wily lands */
        mm2_boss_move_la157(frame, 0x84u);              /* $9F57: A157($84) */
        mm2_boss_y_wall_la249(frame, 0x0Cu, 0x0Cu);     /* $9F5E: A249($0C,$0C) */
        if (frame->z00_col_result == 0u) { return; }    /* $9F67: bne $9F6C */
        {
            uint8_t f = (uint8_t)(frame->obj_flags_0420[0] & 0xBFu);  /* $9F6C: and #$BF */
            if (frame->obj_x_hi_0460[0] < 0xB0u) {       /* $9F74: cpx #$B0; bcs */
                f |= 0x40u;                               /* $9F78: ora #$40 */
            }
            frame->obj_flags_0420[0] = f;                 /* $9F7A: sta $0420 */
        }
        mm2_boss_slot_init_la10c(frame, 0x7Bu);           /* $9F7D: A10C($7B) */
        frame->obj_state_04e0[1]++;                       /* $9F82 → 8 */
        nmi->z05a7_obj_hi = 0xFDu;                        /* $9F85: $05A7 */
        nmi->z05a9_obj_lo = 0x80u;                        /* $9F8A: $05A9 */
        nmi->z05ab_boss_seq = 0x02u;                      /* $9F8F: $05AB */
        mm2_track_queue_push_lc051(frame, 0x16u);         /* $9F94: C051($16) */
        return;

    case 8u:  /* $9F9A final countdown → $B1=$FF */
        mm2_facing_dist_la209(frame);                    /* $9F9A: A209 */
        if (nmi->z05a7_obj_hi != 0u) {                   /* $9F9D: lda $05A7; beq $9FA6 */
            nmi->z05a7_obj_hi--;                           /* $9FA2: dec $05A7 */
            return;
        }
        frame->obj_anim_06a0[1] = 0u;                     /* $9FA6: $06A1 */
        frame->obj_draw_0680[1] = 0u;                     /* $9FAB: $0681 */
        if (--nmi->z05a9_obj_lo != 0u) { return; }        /* $9FAE: dec $05A9; bne */
        if (--nmi->z05ab_boss_seq != 0u) { return; }      /* $9FB3: dec $05AB; bne */
        nmi->zb1_stage = 0xFFu;                           /* $9FB8: $B1=$FF */
        return;

    default:
        return;
    }
}

/* L9B2A (bank 0B): Alien ($B3==13) state dispatcher (X = $B1, table $9FBD). */
static void mm2_boss_alien_l9b2a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_alien_intro_l9b38(frame, nmi, cbs); break;
        case 0x02u: mm2_alien_state2_l9c6b(frame, nmi, nmi_io, cbs); break;
        /* States 3-11 (the fight + death $9D0F) are lifted incrementally. */
        default: break;
    }
}

/* L96C0 ($96C0, bank 0B): Wily Machine ($B3==12) state dispatcher (X = $B1). */
static void mm2_boss_wilymachine_l96c0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                       const MM2ResetNmiIO *nmi_io,
                                       const MM2GameFrameCallbacks *cbs)
{
    switch (nmi->zb1_stage) {
        case 0x01u: mm2_wilym_intro_l96ce(frame, nmi, nmi_io, cbs); break;
        case 0x02u: case 0x05u: mm2_wilym_advance_l9814(frame, nmi, nmi_io, cbs); break;
        case 0x03u: case 0x06u: mm2_wilym_retreat_l98a2(frame, nmi, nmi_io, cbs); break;
        case 0x04u: mm2_wilym_fire_l98b0(frame, nmi, cbs); break;
        /* State 7 (death, $B1<0) is handled by mm2_wilym_death_l997b via L9FD3. */
        default: break;
    }
}

/* L997B (bank 0B): Wily Machine ($B3==12) death handler (L9FD3 table entry).
 * Explosion phase ($04E1==0): boss sfx, the machine rises ($04C1:$04A1 -= $80),
 * a $6 explosion spawns each frame; when $B2 counts to $FD, whiten the palette,
 * hand control to player_state $0B, and swap slot 0 to the type-$0C fade object.
 * Rise phase ($04E1!=0): slot 0 sinks to $E0, then $B2 expires -> $B1=$FF. */
static void mm2_wilym_death_l997b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  void *user)
{
    const MM2GameFrameCallbacks *cbs = (const MM2GameFrameCallbacks *)user;
    uint8_t q, rem, sy, x;

    if (frame == NULL || nmi == NULL) { return; }

    if (frame->obj_state_04e0[1] != 0u) {                /* $997B: lda $04E1; beq $999C */
        if (frame->obj_y_hi_04a0[0] < 0xE0u) {           /* $9980: cmp #$E0; bcs $998E */
            frame->obj_y_hi_04a0[0] =
                (uint8_t)(frame->obj_y_hi_04a0[0] + 0x02u); /* $9987 */
            return;
        }
        frame->obj_flags_0420[0] = 0u;                   /* $998E */
        if (--frame->zb2_step_timer == 0u) {             /* $9993: dec $B2; bne $999B */
            nmi->zb1_stage = 0xFFu;                       /* $9997 */
        }
        return;
    }

    /* $999C: explosion phase. */
    mm2_boss_sfx_l9382(frame, nmi, &frame->obj_pattern_0356[16]);   /* $999C */
    if (frame->obj_y_hi_04a0[1] != 0u) {                 /* $999F: lda $04A1; beq $99BA */
        uint16_t yv = (uint16_t)(((uint16_t)frame->obj_y_hi_04a0[1] << 8)
                                 | frame->obj_y_lo_04c0[1]);
        yv = (uint16_t)(yv - 0x0080u);                    /* $99A4: $04C1:$04A1 -= $0080 */
        frame->obj_y_lo_04c0[1] = (uint8_t)yv;
        frame->obj_y_hi_04a0[1] = (uint8_t)(yv >> 8);
        if (frame->obj_y_hi_04a0[1] == 0u) {             /* $99B5: bne $99BA */
            frame->obj_flags_0420[1] = 0u;                /* $99B7: sta $0421 */
        }
    }

    /* $99DD reads `lda $04` -- the REMAINDER, not the quotient.  See $98C5. */
    mm2_div8_lc84e(frame, frame->z4a_weapon_sub, 0x20u, &q, &rem);         /* $99BA */
    (void)q;
    sy = mm2_boss_shot_spawn_la352(frame, nmi, 0x06u, cbs);        /* $99C2 */
    if (sy != 0xFFu) {                                             /* $99CC: bcs $99E4 */
        uint8_t a = frame->z4a_weapon_sub;
        uint8_t c = (uint8_t)((a >> 7) & 1u);            /* $99CE: asl a → carry */
        int k;
        a = frame->z4a_weapon_sub;                       /* $99D0: lda $4A */
        for (k = 0; k < 4; k++) {                         /* $99D3: rol a ×4 */
            uint8_t nc = (uint8_t)((a >> 7) & 1u);
            a = (uint8_t)((a << 1) | c);
            c = nc;
        }
        frame->obj_2_x_hi_0470[sy] = (uint8_t)(a | 0x08u);           /* $99D7 */
        frame->obj_2_y_hi_04b0[sy] = (uint8_t)(rem + 0xC8u);         /* $99DC: lda $04 */
    }

    frame->zb2_step_timer++;                             /* $99E4: inc $B2 */
    if (frame->zb2_step_timer == 0xFDu) {                /* cmp #$FD; beq $99ED */
        for (x = 0x10u; x != 0xFFu; x--) {               /* $99ED: $0356[$10..0]=$0F */
            frame->obj_pattern_0356[x] = 0x0Fu;
        }
        frame->obj_state_04e0[1]++;                       /* $99F7 */
        frame->z2c_stage_clear   = 0x0Bu;                 /* $99FA: player_state $0B */
        frame->obj_anim_06a0[0]  = 0u;                    /* $99FE */
        frame->obj_draw_0680[0]  = 0u;                    /* $0680 */
        frame->obj_type_0400[0]  = 0x0Cu;                 /* $0400 */
        frame->zb2_step_timer    = 0x3Eu;                 /* $B2 */
    }
}

/* ---------------------------------------------------------------------------
 * L8003 ($8003, bank 0B): boss-phase frame dispatch (public entry).
 * Called once per game frame by mm2_stage_handler_lc5a9 via the
 * zone_update_l8003 callback while a boss battle is active.
 * ---------------------------------------------------------------------------*/
void mm2_boss_frame_dispatch_l8003(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    uint8_t b3;

    if (frame == NULL || nmi == NULL) { return; }
    b3 = frame->zb3_stage_type;

#ifdef MM2_BOSS_DBG_ENABLE
    /* Opt-in boss-state trace: set MM2_BOSS_DBG=1 in the environment.  Dumps
     * the fields the Woodman AI touches each frame so a crash's last line
     * pinpoints the state (zb1 phase, spawn Y, sub-state, health) that tripped
     * it.  Compiled only into the sdl-dbg / harness builds. */
    {
        static int s_boss_dbg = -1;
        if (s_boss_dbg < 0) {
            const char *e = getenv("MM2_BOSS_DBG");
            s_boss_dbg = (e != NULL && e[0] != '\0' && e[0] != '0') ? 1 : 0;
        }
        if (s_boss_dbg == 1 && (b3 == 0x02u || b3 == 0x01u)) {
            fprintf(stderr,
                "[boss l8003] b3=%02X zb1=%02X yhi=%02X st=%02X anim=%02X "
                "draw=%02X hp=%02X aa=%02X\n",
                (unsigned)b3, (unsigned)nmi->zb1_stage,
                (unsigned)frame->obj_y_hi_04a0[1],
                (unsigned)frame->obj_state_04e0[1],
                (unsigned)frame->obj_anim_06a0[1],
                (unsigned)frame->obj_draw_0680[1],
                (unsigned)frame->obj_hp_0430[1],
                (unsigned)nmi->zaa);
            fflush(stderr);
        }
    }
#endif

    /* L8003: lda #$01; sta $2B — arm the spawn timer each frame. */
    frame->z2b_spawn_timer = 0x01u;

    /* Port: an MM1 boss runs in the MM1 object runtime instead (M4); this
     * only mirrors it for MM2's boss flow.  Ahead of the L8063 drain, whose
     * contact test would hit the hidden MM2 boss slot. */
    if (mm1_boss_proxy(frame, nmi)) { return; }

    /* L8009: ldy $B3; lda $AA; and #$01; beq L8017;
     *        lda L802B,y; beq L8017; jmp L8063 (defeat drain). */
    if ((nmi->zaa & 0x01u) != 0u && b3 < 14u && k_l802b_drain_rate[b3] != 0u) {
        mm2_boss_defeat_drain_l8063(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L8017: ldx $B1; bpl L801E; jmp L9FD3 (death/explosion when $B1 < 0).
     * For zb3>=8 (Wily bosses) L9FD3 dispatches to a per-boss handler (ROM
     * LA100/LA106 table): $9122 dragon (b3 8/10), $9369 picopico (b3 9/11),
     * $997B Wily Machine (b3 12). */
    if (nmi->zb1_stage & 0x80u) {
        MM2SimpleFn death_fn;
        void *death_user = NULL;
        if (b3 == 0x09u || b3 == 0x0Bu) {
            death_fn = mm2_picopico_death_fade_l9369;
        } else if (b3 == 0x0Cu) {
            death_fn   = mm2_wilym_death_l997b;
            death_user = (void *)(uintptr_t)cbs;   /* $997B spawns $6 explosions */
        } else if (b3 == 0x0Du) {
            death_fn   = mm2_alien_death_l9d0f;     /* $9D0F Wily-capsule cutscene */
            death_user = (void *)(uintptr_t)cbs;
        } else {
            death_fn = mm2_dragon_death_fade_l9122;
        }
        mm2_boss_stage_dispatch_l9fd3(frame, nmi, nmi_io, cbs,
                                      death_fn, death_user);
        return;
    }

    /* L801E: per-boss handler dispatch via L8047/L8055 + JMP ($0008).
     * Heat Man ($B3 == 0, $80C5), Air Man ($B3 == 1, $82E3), Wood Man
     * ($B3 == 2, $84FB), Bubble Man ($B3 == 3, $8656), Quick Man
     * ($B3 == 4, $879E), Flash Man ($B3 == 5, $8956), Metal Man
     * ($B3 == 6, $8B20) and Crash Man ($B3 == 7, $8CC3) are lifted; the
     * remaining robot masters fall through to a no-op until their handlers
     * are lifted. */
    switch (b3) {
        case 0x00u:  /* $80C5: Heat Man */
            mm2_boss_heatman_l80c5(frame, nmi, nmi_io, cbs);
            break;
        case 0x01u:  /* $82E3: Air Man */
            mm2_boss_airman_l82e3(frame, nmi, nmi_io, cbs);
            break;
        case 0x02u:  /* $84FB: Wood Man */
            mm2_boss_woodman_l84fb(frame, nmi, nmi_io, cbs);
            break;
        case 0x03u:  /* $8656: Bubble Man */
            mm2_boss_bubbleman_l8656(frame, nmi, nmi_io, cbs);
            break;
        case 0x04u:  /* $879E: Quick Man */
            mm2_boss_quickman_l879e(frame, nmi, nmi_io, cbs);
            break;
        case 0x05u:  /* $8956: Flash Man */
            mm2_boss_flashman_l8956(frame, nmi, nmi_io, cbs);
            break;
        case 0x06u:  /* $8B20: Metal Man */
            mm2_boss_metalman_l8b20(frame, nmi, nmi_io, cbs);
            break;
        case 0x07u:  /* $8CC3: Crash Man */
            mm2_boss_crashman_l8cc3(frame, nmi, nmi_io, cbs);
            break;
        case 0x08u:  /* $8E10: Mecha Dragon (Wily 1) */
            mm2_boss_dragon_l8e10(frame, nmi, nmi_io, cbs);
            break;
        case 0x09u:  /* $9213: Picopico-kun (Wily 2) */
            mm2_boss_picopico_l9213(frame, nmi, cbs);
            break;
        case 0x0Au:  /* $939B: Guts Tank / Guts-Dozer (Wily 3) */
            mm2_boss_gutstank_l939b(frame, nmi, nmi_io, cbs);
            break;
        case 0x0Bu:  /* $966E: Boobeam Trap (Wily 4) */
            mm2_boss_boobeam_l966e(frame, nmi, cbs);
            break;
        case 0x0Cu:  /* $96C0: Wily Machine (Wily 5) */
            mm2_boss_wilymachine_l96c0(frame, nmi, nmi_io, cbs);
            break;
        case 0x0Du:  /* $9B2A: Alien / Wily Capsule (Wily 6) */
            mm2_boss_alien_l9b2a(frame, nmi, nmi_io, cbs);
            break;
        default:
            break;
    }
}

/* ---------------------------------------------------------------------------
 * L91EF ($91EF, bank 0D): boss AI main loop (QuickMan-type).
 *
 * Computes z07 (weapon dispatch byte) from z9a/z9b based on $FE:
 *   if $FE==0: z07 = (z9a_lo<<1)|$41   (set bit0+bit6 always)
 *   if $FE!=0: z07 = (z9b_hi<<3)|(z9a_lo>>5)
 * Checks z27_anim_phase bit3 → if set: call L9281 sub-dispatch
 * Checks z27_anim_phase bit4/5 → if any: push track $2F (mm2_track_queue_push)
 *   and direction-dispatch via L9670 table + L9274 sub-path
 * Calls L9396 (boss HUD OAM) then LC0AB (frame sync) each iteration.
 * Loops forever: jsr L9396; jsr LC0AB; jmp L91EF.
 *
 * ROM table L9670 (8 bytes): 00,01,02,04,08,10,20,40
 * ROM table L9664 (12 bytes): 98,9A,99,9C,98,98,9A,98,9B,9B,9B,9B
 * ---------------------------------------------------------------------------*/
/* 8 B, from the player's assets (MM2_ETBL_L91EF_MASK_L9670); bound in fl_bind_tables. */
static const uint8_t *k_l91ef_mask_l9670;

/* L9281 sub-dispatch (inlined in L91EF — described separately in L9281 ROM).
 * Returns true if the loop should continue to the HUD+sync tail. */
static bool l91ef_sub_l9281(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t zfd = frame->obj_00f0[0x0Du];

    if (zfd == 0u) {
        /* L9281: $FD==0 → toggle $FE, goto L9274 tail */
        frame->obj_00f0[0x0Eu] ^= 0x01u;
        mm2_boss_ai_reset_l9274(frame, nmi, nmi_io, cbs);
        return false; /* L9274 already loops — do not re-enter L91EF outer */
    }

    if (zfd == 7u) {
        /* L928E: $FD==7 */
        if (frame->za7_ending == 0u) {
            mm2_boss_ai_reset_l9274(frame, nmi, nmi_io, cbs);
            return false;
        }
        frame->za7_ending--;
        /* fall to L9298 wait loop */
        while (frame->obj_spawn_06c0[0] != 0x1Cu) {
            if ((nmi->znmi_frame & 0x03u) == 0u) {
                frame->obj_spawn_06c0[0]++;
                mm2_track_queue_push_lc051(frame, 0x28u);
            }
            mm2_boss_hud_oam_l9396(frame, nmi,
                (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u),
                frame->obj_00f0[0x0Du],
                frame->obj_00f0[0x0Eu],
                frame->obj_spawn_06c0[0]);
            mm2_frame_sync_lc0ab(nmi, nmi_io);
        }
        mm2_boss_ai_reset_l9274(frame, nmi, nmi_io, cbs);
        return false;
    }

    /* L92B6: $FD != 0 and != 7 — complex shoot sequence; modeled as no-op here
     * (sub-weapon spawn path; implementing fully requires LA22D/LA231 etc.) */
    return true;
}

void mm2_boss_ai_l91ef(MM2FrameState *frame, MM2ResetNmiState *nmi,
                        const MM2ResetNmiIO *nmi_io,
                        const MM2GameFrameCallbacks *cbs)
{
    while (true) {
        uint8_t z07;
        uint8_t zfd  = frame->obj_00f0[0x0Du];
        uint8_t zfe  = frame->obj_00f0[0x0Eu];
        uint8_t z27  = frame->z27_anim_phase;
        uint8_t z52  = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);

        /* compute z07 (weapon dispatch byte) */
        if (zfe == 0u) {
            z07 = (uint8_t)((frame->z9a_weapon_lo << 1u) | 0x41u);
        } else {
            z07 = (uint8_t)((frame->z9b_weapon_hi << 3u) |
                            (frame->z9a_weapon_lo >> 5u));
        }

        if (z27 & 0x08u) {
            /* bit3 set: enter L9281 sub-dispatch */
            if (!l91ef_sub_l9281(frame, nmi, nmi_io, cbs)) {
                return; /* L9281 path already looped/exited */
            }
        }

        /* L9214/L9236: up/down navigation with auto-repeat + owned-slot skip.
         * See mm2_boss_fight_l90ec for the detailed contract; the cursor may
         * only stop on FD==0 (row toggle) or an owned weapon column, so START
         * can never equip an un-owned weapon. */
        {
            uint8_t z23 = nmi->zjoy1_pressed;        /* $23 held joypad */
            uint8_t z25 = nmi->zjoy1_pressed_frame;  /* $25 prev-frame joypad */
            int do_move = 0;

            if (z27 & 0x30u) {
                do_move = 1;
            } else if ((z23 & 0x30u) == 0u) {
                frame->obj_00f0[0x0Fu] = 0u;
            } else if ((z25 & 0x30u) != (z23 & 0x30u)) {
                frame->obj_00f0[0x0Fu] = 0u;
            } else {
                frame->obj_00f0[0x0Fu] = (uint8_t)(frame->obj_00f0[0x0Fu] + 1u);
                if (frame->obj_00f0[0x0Fu] >= 0x18u) {
                    frame->obj_00f0[0x0Fu] = 0x08u;
                    do_move = 1;
                }
            }

            if (do_move) {
                uint8_t x_max = (zfe != 0u) ? 6u : 7u;
                mm2_track_queue_push_lc051(frame, 0x2Fu);
                if (z23 & 0x10u) {
                    do {
                        zfd = (zfd == 0u) ? x_max : (uint8_t)(zfd - 1u);
                        if (zfd == 0u) { break; }
                    } while ((k_l91ef_mask_l9670[zfd & 0x07u] & z07) == 0u);
                } else {
                    do {
                        zfd = (uint8_t)(zfd + 1u);
                        if (zfd > x_max) { zfd = 0u; }
                        if (zfd == 0u) { break; }
                    } while ((k_l91ef_mask_l9670[zfd & 0x07u] & z07) == 0u);
                }
                frame->obj_00f0[0x0Du] = zfd;
            }
        }

        /* jsr L9396: boss HUD OAM */
        mm2_boss_hud_oam_l9396(frame, nmi, z52, zfd, zfe,
                                frame->obj_spawn_06c0[0]);

        /* jsr LC0AB: frame sync */
        mm2_frame_sync_lc0ab(nmi, nmi_io);

        /* jmp L91EF: loop unconditionally */
    }
}

/* ---------------------------------------------------------------------------
 * L9274 ($9274, bank 0D): boss AI sub-path — reset $FF to 0, tail.
 *
 * ROM: lda #$00; sta $FF   (clear obj_00f0[0x0F])
 * L9278: jsr L9396; jsr LC0AB; jmp L91EF
 *
 * In C model: sets $FF=0, calls HUD+sync, then re-enters L91EF main loop.
 * This function does NOT return in ROM (jmp L91EF). In C we call mm2_boss_ai_l91ef.
 * ---------------------------------------------------------------------------*/
void mm2_boss_ai_reset_l9274(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs)
{
    uint8_t z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);

    /* lda #$00; sta $FF */
    frame->obj_00f0[0x0Fu] = 0u;

    /* L9278: jsr L9396; jsr LC0AB; jmp L91EF */
    mm2_boss_hud_oam_l9396(frame, nmi, z52,
                            frame->obj_00f0[0x0Du],
                            frame->obj_00f0[0x0Eu],
                            frame->obj_spawn_06c0[0]);
    mm2_frame_sync_lc0ab(nmi, nmi_io);

    /* jmp L91EF: re-enter main boss AI loop */
    mm2_boss_ai_l91ef(frame, nmi, nmi_io, cbs);
}

/* =========================================================================
 * ROM tables for L9715/L9820/L98F3: Wily Machine boss encounter (bank $0D)
 * Sprite descriptor pointer tables: lo=$9BD3[type], hi=$9BDE[type] (11 entries)
 * Boss type lookup per bounce:      $9D83[FD] (5 entries; ROM bleeds into $9D88)
 * Velocity add tables:              $9D88[xi] lo, $9D8A[xi] hi (2 entries each)
 * Death palette table:              $9BB3[0..31] (32 bytes)
 * Fade sequence tables:             $9DA8[zone] init, $9DA9[zone] end (2 entries)
 * ========================================================================= */
/* 11 B, from the player's assets (MM2_ETBL_L9BD3_WM_DESC_LO); bound in fl_bind_tables. */
static const uint8_t *k_l9bd3_wm_desc_lo;
/* 11 B, from the player's assets (MM2_ETBL_L9BDE_WM_DESC_HI); bound in fl_bind_tables. */
static const uint8_t *k_l9bde_wm_desc_hi;
/* L9D83: boss sprite type per right-wall bounce; indices 3-4 bleed from ROM. */
static const uint8_t k_l9d83_wm_type[5] = { 0x00u,0x00u,0x07u,0x08u,0x09u };
static const uint8_t k_l9d88_wm_vel_lo[2] = { 0x18u,0xE9u };
static const uint8_t k_l9d8a_wm_vel_hi[2] = { 0x00u,0xFFu };
/* 32 B, from the player's assets (MM2_ETBL_L9BB3_WM_PAL); bound in fl_bind_tables. */
static const uint8_t *k_l9bb3_wm_pal;
/* L9DA8/L9DA9 map-fade start/end, indexed by zone ($2A).  ROM stores one byte
 * array at $9DA8; L9DA8,x = array[x] (fade start), L9DA9,x = array[x+1] (fade
 * end).  FD counts start→end by +4, so end must be start+4n or the L9981 map
 * loop never terminates (it was truncated to 2 entries, so zone 8 fell back to
 * $94→$76 = unreachable → infinite redraw). */
/* 14 B, from the player's assets (MM2_ETBL_L9DA8_WM_FADE_INIT); bound in fl_bind_tables. */
static const uint8_t *k_l9da8_wm_fade_init;
/* 14 B, from the player's assets (MM2_ETBL_L9DA9_WM_FADE_END); bound in fl_bind_tables. */
static const uint8_t *k_l9da9_wm_fade_end;

/* Helper: emit one OAM slot for the Wily Machine (calls L9AC8 with frame arrays
 * and Wily Machine descriptor tables). Uses the $9BD3/$9BDE pointer tables. */
static void wm_emit_slot(MM2FrameState *frame, uint8_t *z00, uint8_t slot,
                          const uint8_t *zone_bank, size_t zone_bank_len)
{
    mm2_emit_object_oam_l9ac8(
        slot, z00,
        frame->obj_type_0400,  sizeof(frame->obj_type_0400),
        frame->obj_x_page_0440, sizeof(frame->obj_x_page_0440), /* obj_x_hi_0440 */
        frame->obj_x_hi_0460,  sizeof(frame->obj_x_hi_0460),    /* obj_x_lo_0460 */
        frame->obj_y_hi_04a0,  sizeof(frame->obj_y_hi_04a0),
        k_l9bd3_wm_desc_lo, MM2_ETBL_LEN_L9BD3_WM_DESC_LO,
        k_l9bde_wm_desc_hi, MM2_ETBL_LEN_L9BDE_WM_DESC_HI,
        zone_bank, zone_bank_len,
        frame->oam_0200, sizeof(frame->oam_0200));
}

/* -------------------------------------------------------------------------
 * L98F3 ($98F3, bank $0D): Wily Machine exit and death sequence.
 *
 * Called from mm2_wily_machine_fight_l9820 when bounce counter FD reaches 5.
 * Sets boss sprite to death type ($0A), accelerates boss left off screen,
 * then runs the full palette flash / OAM fade / music cue ending sequence.
 * Returns after rts at $99C5.
 *
 * ROM: $98EE lda #$0A; sta $0400
 *      $98F3 fly-off loop (vel += $18 each frame, x -= vel until x_hi < $68)
 *      $9931 OAM clear + strip, wait $3E frames
 *      $9942 OAM clear
 *      $9945-$99C5 mm2_sequence_l9945 (palette flash, OAM fade, music, LA52D)
 * -------------------------------------------------------------------------*/
static void mm2_wily_machine_exit_l98f3(MM2FrameState *frame,
                                         MM2ResetNmiState *nmi,
                                         const MM2ResetNmiIO *nmi_io,
                                         const MM2GameFrameCallbacks *cbs,
                                         const uint8_t *zone_bank_16k,
                                         size_t zone_bank_len)
{
    uint8_t i;
    uint8_t zone_idx;

    (void)cbs;

    /* $98EE: lda #$0A; sta $0400 – switch to death sprite */
    frame->obj_type_0400[0] = 0x0Au;

    /* $98F3 fly-off loop: accelerate boss left until x_hi < $68 */
    for (;;) {
        uint16_t vel16;
        uint16_t x16;

        /* clc; lda $0620; adc #$18; sta $0620; lda $0600; adc #$00; sta $0600 */
        vel16 = (uint16_t)(((uint16_t)frame->obj_xvel_hi_0600[0] << 8) |
                            frame->obj_xvel_lo_0620[0]);
        vel16 = (uint16_t)(vel16 + 0x18u);
        frame->obj_xvel_lo_0620[0] = (uint8_t)(vel16 & 0xFFu);
        frame->obj_xvel_hi_0600[0] = (uint8_t)(vel16 >> 8);

        /* sec; lda $0480; sbc $0620; sta $0480; lda $0460; sbc $0600; sta $0460 */
        x16 = (uint16_t)(((uint16_t)frame->obj_x_hi_0460[0] << 8) |
                          frame->obj_x_lo_0480[0]);
        x16 = (uint16_t)(x16 - vel16);
        frame->obj_x_lo_0480[0] = (uint8_t)(x16 & 0xFFu);
        frame->obj_x_hi_0460[0] = (uint8_t)(x16 >> 8);

        /* cmp #$68; bcc $9931 – exit loop when boss off left of screen */
        if (frame->obj_x_hi_0460[0] < 0x68u) {
            break;
        }

        /* jsr $8473; ldx #$00; stx $00; jsr $9AC8; jsr $99F9; jsr $9A1D; jsr $C0AB */
        mm2_oam_clear_l8473(frame);
        { uint8_t z00 = 0u;  wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len); }
        mm2_scroll_phase_tick_l99f9(frame);
        mm2_oam_strip_l9a1d(frame);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    }

    /* $9931: jsr $8473; jsr $9A1D; lda #$3E; sta $FD */
    mm2_oam_clear_l8473(frame);
    mm2_oam_strip_l9a1d(frame);
    frame->obj_00f0[0x0Du] = 0x3Eu;

    /* $993B loop: jsr $C0AB; dec $FD; bne $993B – wait $3E frames */
    do {
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Du] != 0u);

    /* $9942: jsr $8473 – clear OAM before palette/fade sequence */
    mm2_oam_clear_l8473(frame);

    /* $9945: ldx #$1F; lda,x $9BB3; sta,x $0356; dex; bpl – fill palette.
     * $0356 is the LIVE palette the NMI uploads (nmi_palette_stream, mirrored
     * by pal_out_0356); writing only the frame-side shadow left the Wily-castle
     * arrival showing the $9B93 castle palette for the whole fade. */
    for (i = 0u; i < 32u; i++) {
        frame->obj_pattern_0356[i]   = k_l9bb3_wm_pal[i];
        nmi->pal_out_0356[i]         = k_l9bb3_wm_pal[i];
        nmi->nmi_palette_stream[i]   = k_l9bb3_wm_pal[i];
    }

    /* $9950: lda #$37; sta $FD
     * $9954 loop: set $0366 based on FD bit3; jsr $C0AB; dec $FD; bpl $9954 */
    frame->obj_00f0[0x0Du] = 0x37u;
    do {
        uint8_t blink = ((frame->obj_00f0[0x0Du] & 0x08u) != 0u) ? 0x30u : 0x0Fu;
        mm2_pal_0366_set(frame, nmi, blink);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
        frame->obj_00f0[0x0Du]--;
    } while ((frame->obj_00f0[0x0Du] & 0x80u) == 0u); /* bpl: loop while not negative */

    /* Validate zone index before table lookups */
    zone_idx = frame->z2a_zone;
    if ((size_t)zone_idx >= MM2_ETBL_LEN_L9DA8_WM_FADE_INIT) {
        zone_idx = 0u;
    }

    /* $9968: ldx $2A; lda,x $9DA8; sta $FD – set fade start value */
    frame->obj_00f0[0x0Du] = k_l9da8_wm_fade_init[zone_idx];

    /* $996F: lda #$3E; sta $FE
     * $9973 loop: z00=FD; jsr $9A63; jsr $C0AB; dec $FE; bne */
    frame->obj_00f0[0x0Eu] = 0x3Eu;
    do {
        mm2_oam_seed_l9a63(frame, nmi, frame->obj_00f0[0x0Du]);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Eu] != 0u);

    /* $9981 loop: every 4 frames: push track $28, FD += 4; check end; else seed+sync */
    for (;;) {
        if ((nmi->znmi_frame & 0x03u) == 0u) {
            mm2_track_queue_push_lc051(frame, 0x28u);
            frame->obj_00f0[0x0Du] = (uint8_t)(frame->obj_00f0[0x0Du] + 0x04u);
            if (frame->obj_00f0[0x0Du] == k_l9da9_wm_fade_end[zone_idx]) {
                break;
            }
        }
        mm2_oam_seed_l9a63(frame, nmi, frame->obj_00f0[0x0Du]);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    }

    /* $99A7: lda #$7D; sta $FE
     * $99AB loop: z00=FD; jsr $9A63; jsr $C0AB; dec $FE; bne */
    frame->obj_00f0[0x0Eu] = 0x7Du;
    do {
        mm2_oam_seed_l9a63(frame, nmi, frame->obj_00f0[0x0Du]);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Eu] != 0u);

    /* $99B9: jsr $A52D – reset PPU shadow */
    mm2_ppu_reset_shadow_la52d(frame, nmi);

    /* $99BC: lda #$00; sta $AE – clear scroll mode */
    frame->zae_scroll_mode = 0u;

    /* $99C0: lda #$0E; jsr $C05D – MMC1 control = $0E → restore vertical
     * mirroring for the actual Wily stage (undoes the $0F horizontal set in
     * mm2_boss_intro_l9678).  The remaining bankswitch/ending transition is
     * handled by the caller after this function returns. */
    nmi->mmc1_mirror = 2u;
}

/* -------------------------------------------------------------------------
 * L9820 ($9820, bank $0D): Wily Machine boss fight main loop.
 *
 * Boss bounces left/right between screen boundaries ($18 and $B8).
 * Velocity is accelerated each frame; decelerated when past boundary $68.
 * Right-wall bounces (at $B8) increment bounce counter FD.
 * At FD==3: push music track $11. At FD==5: call exit sequence L98F3.
 *
 * Entry state (set by mm2_wily_machine_approach_l9715 before calling):
 *   obj_type_0400[0] = $06 (normal boss sprite)
 *   obj_anim_06a0[0] = $01 (moving right)
 *   FD = 0 (bounce counter)
 *   obj_xvel_lo_0620[0] = $00, obj_xvel_hi_0600[0] = $04 (initial velocity)
 * -------------------------------------------------------------------------*/
static void mm2_wily_machine_fight_l9820(MM2FrameState *frame,
                                          MM2ResetNmiState *nmi,
                                          const MM2ResetNmiIO *nmi_io,
                                          const MM2GameFrameCallbacks *cbs,
                                          const uint8_t *zone_bank_16k,
                                          size_t zone_bank_len)
{
    for (;;) {
        uint8_t xi;
        uint16_t vel16;
        uint16_t x16;
        uint8_t z00;

        /* --- Physics: update velocity and position --- */
        if (frame->obj_anim_06a0[0] == 0u) {
            /* Moving left: subtract velocity from x */
            /* $9825: ldx #$00; if x_hi < $68: inx (decelerate near left side) */
            xi = (frame->obj_x_hi_0460[0] < 0x68u) ? 1u : 0u;

            /* vel_lo += k_l9d88[xi]; vel_hi += k_l9d8a[xi] */
            vel16 = (uint16_t)(((uint16_t)frame->obj_xvel_hi_0600[0] << 8) |
                                frame->obj_xvel_lo_0620[0]);
            vel16 = (uint16_t)(vel16 +
                                (uint16_t)(((uint16_t)k_l9d8a_wm_vel_hi[xi] << 8) |
                                            k_l9d88_wm_vel_lo[xi]));
            frame->obj_xvel_lo_0620[0] = (uint8_t)(vel16 & 0xFFu);
            frame->obj_xvel_hi_0600[0] = (uint8_t)(vel16 >> 8);

            /* sec; x_lo:x_hi -= vel */
            x16 = (uint16_t)(((uint16_t)frame->obj_x_hi_0460[0] << 8) |
                              frame->obj_x_lo_0480[0]);
            x16 = (uint16_t)(x16 - vel16);
            frame->obj_x_lo_0480[0] = (uint8_t)(x16 & 0xFFu);
            frame->obj_x_hi_0460[0] = (uint8_t)(x16 >> 8);

            /* $9855: cmp #$18; bcs $98BF (in range), bcc $989E (bounce) */
            if (frame->obj_x_hi_0460[0] < 0x18u) {
                goto l989e_bounce;
            }
            /* else: fall through to render */
        } else {
            /* Moving right: add velocity to x */
            /* $985B: ldx #$00; if x_hi >= $68: inx (decelerate near right side) */
            xi = (frame->obj_x_hi_0460[0] >= 0x68u) ? 1u : 0u;

            /* vel_lo += k_l9d88[xi]; vel_hi += k_l9d8a[xi] */
            vel16 = (uint16_t)(((uint16_t)frame->obj_xvel_hi_0600[0] << 8) |
                                frame->obj_xvel_lo_0620[0]);
            vel16 = (uint16_t)(vel16 +
                                (uint16_t)(((uint16_t)k_l9d8a_wm_vel_hi[xi] << 8) |
                                            k_l9d88_wm_vel_lo[xi]));
            frame->obj_xvel_lo_0620[0] = (uint8_t)(vel16 & 0xFFu);
            frame->obj_xvel_hi_0600[0] = (uint8_t)(vel16 >> 8);

            /* clc; x_lo:x_hi += vel */
            x16 = (uint16_t)(((uint16_t)frame->obj_x_hi_0460[0] << 8) |
                              frame->obj_x_lo_0480[0]);
            x16 = (uint16_t)(x16 + vel16);
            frame->obj_x_lo_0480[0] = (uint8_t)(x16 & 0xFFu);
            frame->obj_x_hi_0460[0] = (uint8_t)(x16 >> 8);

            /* $988B: cmp #$68; bcc $98BF (left of right zone) */
            if (frame->obj_x_hi_0460[0] >= 0x68u) {
                /* $988F: ldx $FD; lda,x $9D83; sta $0400 – update sprite type */
                if ((size_t)frame->obj_00f0[0x0Du] < sizeof(k_l9d83_wm_type)) {
                    frame->obj_type_0400[0] =
                        k_l9d83_wm_type[frame->obj_00f0[0x0Du]];
                }

                /* $9897: cmp #$B8; bcc $98BF (before right wall) */
                if (frame->obj_x_hi_0460[0] >= 0xB8u) {
                    goto l989e_bounce;
                }
            }
            /* else: fall through to render */
        }
        goto l98bf_render;

l989e_bounce:
        /* $989E: lda #$00; sta $0600; sta $0620 – zero velocity */
        frame->obj_xvel_lo_0620[0] = 0u;
        frame->obj_xvel_hi_0600[0] = 0u;
        /* $98A6: php; eor #$01; sta $06A0; plp – flip direction, preserve Z
         *        beq $98BF – skip FD if direction WAS 0 (left bounce) */
        {
            uint8_t was_left = (frame->obj_anim_06a0[0] == 0u) ? 1u : 0u;
            frame->obj_anim_06a0[0] ^= 0x01u;
            if (was_left == 0u) {
                /* Direction was right (non-zero): increment bounce counter */
                frame->obj_00f0[0x0Du]++;
                if (frame->obj_00f0[0x0Du] == 0x03u) {
                    mm2_track_queue_push_lc051(frame, 0x11u);
                }
            }
        }

l98bf_render:
        /* $98BF: jsr $8473 – clear OAM */
        mm2_oam_clear_l8473(frame);
        z00 = 0u;

        /* $98C2: ldx #$00; stx $00; jsr $9AC8 – emit slot 0 (always) */
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);

        /* $98C9: lda $0400; bne $98DC – slot 1 only if type == 0 */
        if (frame->obj_type_0400[0] == 0u) {
            /* $98CE: lda $0460; sta $0461 – sync slot 1 x to slot 0 */
            frame->obj_x_hi_0460[1] = frame->obj_x_hi_0460[0];
            /* $98D4: jsr $99C6 – anim tick; $98D7: ldx #$01; jsr $9AC8 */
            mm2_boss_anim_tick_l99c6(frame);
            wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        }

        /* $98DC: jsr $99F9; jsr $9A1D; jsr $C0AB */
        mm2_scroll_phase_tick_l99f9(frame);
        mm2_oam_strip_l9a1d(frame);
        mm2_frame_sync_lc0ab(nmi, nmi_io);

        /* $98E5: lda $FD; cmp #$05; beq $98EE – death check */
        if (frame->obj_00f0[0x0Du] == 0x05u) {
            mm2_wily_machine_exit_l98f3(frame, nmi, nmi_io, cbs,
                                         zone_bank_16k, zone_bank_len);
            return;
        }
        /* $98EB: jmp $9820 – loop */
    }
}

/* -------------------------------------------------------------------------
 * L9715 ($9715, bank $0D): Wily Machine boss approach and initial animation.
 *
 * Entry: fall-through from boss-init code at $96DA. The init code sets:
 *   obj_x_page_0440[0,1] = $FF  (boss starts far right, off screen)
 *   obj_x_hi_0460[0,1]   = $D0
 *   obj_y_hi_04a0[0]      = $68, [1] = $80
 *   obj_type_0400[0,1]    = $00
 *   obj_x_lo_0480[0,1]    = $00, obj_y_lo_04c0[0,1] = $00
 *
 * Phases:
 *   $9715 fly-in: advance x by +$01:$40 per frame until x_page=0, x_hi>=$68
 *   $9755 first display
 *   $9768 anim hold: $3E frames (slots 0+1, no movement)
 *   $9796 descend: $50 frames (y -= $80 each frame)
 *   $97B8 idle anim: $FA frames (obj_draw_0680[2]/obj_type_0400[2] cycle 4-5)
 *   $97E7 ascend: $50 frames (y += $80 each frame)
 *   $9805 setup: push track $FD, set fight initial state
 *   calls mm2_wily_machine_fight_l9820 (does not return until boss dead)
 * -------------------------------------------------------------------------*/
void mm2_wily_machine_approach_l9715(MM2FrameState *frame,
                                      MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs,
                                      const uint8_t *zone_bank_16k,
                                      size_t zone_bank_len)
{
    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    /* ---- $9715 fly-in loop: boss enters from right ---- */
    /* The ROM does $96DC's music push, LA51D, the $96E2..$9712 object init AND
     * this loop's first iteration all in ONE logic pass -- there is no frame
     * sync between $96DC and $974F.  That pass overruns, so the LC0AB at the
     * end of iteration 1 waits an extra frame: probe_lag reads wilyStages
     * f1172 (fullPlay2 f121290) as `passes=0 inc1c=0 prng=1`, and the ROM's
     * $0460 goes $D0 -> $D1 on f1171 and then does not move until f1173.
     *
     * The host completes that setup instantly, so the overrun frame is
     * synthesized by cbs->wily_intro_sync_hold, taken below after this loop's
     * FIRST sync -- which is exactly where the ROM's wait is, so the entry
     * frame carries iteration 1's $0460 ($D1, not $D0). */
    {
    int first_sync = 1;
    for (;;) {
        uint16_t xlo16;
        uint16_t xhi16;
        uint16_t xpg16;
        uint8_t carry1;
        uint8_t carry2;

        /* clc; lda $0480; adc #$40; sta $0480 */
        xlo16 = (uint16_t)frame->obj_x_lo_0480[0] + 0x40u;
        frame->obj_x_lo_0480[0] = (uint8_t)(xlo16 & 0xFFu);
        carry1 = (uint8_t)(xlo16 >> 8);

        /* lda $0460; adc #$01; sta $0460; sta $0461 */
        xhi16 = (uint16_t)frame->obj_x_hi_0460[0] + 0x01u + carry1;
        frame->obj_x_hi_0460[0] = (uint8_t)(xhi16 & 0xFFu);
        frame->obj_x_hi_0460[1] = frame->obj_x_hi_0460[0];
        carry2 = (uint8_t)(xhi16 >> 8);

        /* lda $0440; adc #$00; sta $0440; sta $0441 */
        xpg16 = (uint16_t)frame->obj_x_page_0440[0] + carry2;
        frame->obj_x_page_0440[0] = (uint8_t)(xpg16 & 0xFFu);
        frame->obj_x_page_0440[1] = frame->obj_x_page_0440[0];

        /* bne L973D (x_page != 0: keep looping) */
        /* cmp $0460 #$68; bcs $9755 (x_page==0 and x_hi>=$68: done) */
        if (frame->obj_x_page_0440[0] == 0u && frame->obj_x_hi_0460[0] >= 0x68u) {
            break;
        }

        /* L973D: jsr $99C6; jsr $8473; emit slot 0, slot 1; jsr $C0AB */
        mm2_boss_anim_tick_l99c6(frame);
        mm2_oam_clear_l8473(frame);
        {
            uint8_t z00 = 0u;
            wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
            wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        }
        /* The ROM's wait IS this LC0AB: iteration 1's pass overran, so the
         * sync blocks through one extra frame before the NMI releases it.
         * Synthesize that frame HERE, before the sync -- the position update
         * above has already run, so the frame it emits carries $0460 = $D1
         * exactly as the ROM's does, and the renderoff loop consumes the lag
         * schedule's entry for it instead of leaving present_cb to inject a
         * whole extra frame on top. */
        if (first_sync) {
            first_sync = 0;
            if (cbs != NULL && cbs->wily_intro_sync_hold != NULL) {
                cbs->wily_intro_sync_hold(frame, nmi, cbs->user);
            }
        }
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    }
    }

    /* ---- $9755: first display at arrival position ---- */
    mm2_oam_clear_l8473(frame);
    {
        uint8_t z00 = 0u;
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
    }

    /* ---- $9764: FD=$3E; $9768 anim hold loop ---- */
    frame->obj_00f0[0x0Du] = 0x3Eu;
    do {
        uint8_t z00 = 0u;
        mm2_boss_anim_tick_l99c6(frame);
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Du] != 0u);

    /* ---- $977E: spawn arm object (slot 2) ---- */
    /* $977E: lda #$04; sta $0402 */
    frame->obj_type_0400[2] = 0x04u;
    /* $9783: lda #$6C; sta $0462 */
    frame->obj_x_hi_0460[2] = 0x6Cu;
    /* $9788: lda #$70; sta $04A2 */
    frame->obj_y_hi_04a0[2] = 0x70u;
    /* $978D: lda #$00; sta $0442 */
    frame->obj_x_page_0440[2] = 0x00u;

    /* ---- $9792: FD=$50; $9796 descend loop (y -= $80 per frame) ---- */
    frame->obj_00f0[0x0Du] = 0x50u;
    do {
        uint8_t old_y_lo;
        uint8_t z00 = 0u;

        /* sec; lda $04C0; sbc #$80; sta $04C0; lda $04A0; sbc #$00; sta $04A0 */
        old_y_lo = frame->obj_y_lo_04c0[0];
        frame->obj_y_lo_04c0[0] = (uint8_t)(old_y_lo - 0x80u);
        if (old_y_lo < 0x80u) {
            frame->obj_y_hi_04a0[0]--;
        }

        mm2_boss_anim_tick_l99c6(frame);
        /* jsr $99E5: clear OAM + emit slots 0, 1, 2 */
        mm2_oam_clear_l8473(frame);
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 2, zone_bank_16k, zone_bank_len);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Du] != 0u);

    /* ---- $97B4: FD=$FA; $97B8 idle-anim loop ---- */
    frame->obj_00f0[0x0Du] = 0xFAu;
    do {
        uint8_t z00 = 0u;

        /* inc $0682; if obj_draw_0680[2] >= 8: wrap to 0, inc $0402; if >= 6: wrap to 4 */
        frame->obj_draw_0680[2]++;
        if (frame->obj_draw_0680[2] >= 0x08u) {
            frame->obj_draw_0680[2] = 0u;
            frame->obj_type_0400[2]++;
            if (frame->obj_type_0400[2] >= 0x06u) {
                frame->obj_type_0400[2] = 0x04u;
            }
        }

        mm2_boss_anim_tick_l99c6(frame);
        /* jsr $99E5 */
        mm2_oam_clear_l8473(frame);
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 2, zone_bank_16k, zone_bank_len);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Du] != 0u);

    /* ---- $97E3: FD=$50; $97E7 ascend loop (y += $80 per frame) ---- */
    frame->obj_00f0[0x0Du] = 0x50u;
    do {
        uint16_t y16;
        uint8_t z00 = 0u;

        /* clc; lda $04C0; adc #$80; sta $04C0; lda $04A0; adc #$00; sta $04A0 */
        y16 = (uint16_t)frame->obj_y_lo_04c0[0] + 0x80u;
        frame->obj_y_lo_04c0[0] = (uint8_t)(y16 & 0xFFu);
        if (y16 >= 0x100u) {
            frame->obj_y_hi_04a0[0]++;
        }

        mm2_boss_anim_tick_l99c6(frame);
        /* jsr $99E5 */
        mm2_oam_clear_l8473(frame);
        wm_emit_slot(frame, &z00, 0, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 1, zone_bank_16k, zone_bank_len);
        wm_emit_slot(frame, &z00, 2, zone_bank_16k, zone_bank_len);
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    } while (--frame->obj_00f0[0x0Du] != 0u);

    /* ---- $9805: set up fight state and fall into L9820 ---- */
    /* lda #$FD; jsr $C051 – push music track $FD */
    mm2_track_queue_push_lc051(frame, 0xFDu);

    /* lda #$06; sta $0400 – normal boss sprite */
    frame->obj_type_0400[0] = 0x06u;

    /* lda #$01; sta $06A0 – start moving right */
    frame->obj_anim_06a0[0] = 0x01u;

    /* lda #$00; sta $FD; sta $0620 */
    frame->obj_00f0[0x0Du]     = 0u;
    frame->obj_xvel_lo_0620[0] = 0u;

    /* lda #$04; sta $0600 – initial velocity high byte */
    frame->obj_xvel_hi_0600[0] = 0x04u;

    /* fall through to L9820 */
    mm2_wily_machine_fight_l9820(frame, nmi, nmi_io, cbs, zone_bank_16k, zone_bank_len);
}

/* ── Batch 26: L9678 bank $0D boss-intro entry point ─────────────────────── */

/* Thin callback context used by mm2_boss_intro_l9678 to call mm2_sequence_l9b27
 * and mm2_sequence_l9945 via their callback-based interfaces.               */
typedef struct {
    MM2FrameState       *frame;
    MM2ResetNmiState    *nmi;
    const MM2ResetNmiIO *nmi_io;
} MM2L9678Ctx;

static void l9678_cb_la51d(void *u)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_ppu_enable_gameplay_la51d(c->frame, c->nmi);
}
static void l9678_cb_l9a1d(void *u)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_oam_strip_l9a1d(c->frame);
}
static void l9678_cb_lc0ab(void *u)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    /* The L9B27/L9945 sequences write $0356-$0375 directly.  They are handed
     * nmi->nmi_palette_stream (the buffer LD0F5 actually uploads); keep the
     * pal_out_0356 alias and the frame-side shadow of the same ROM bytes in
     * step before every frame so later readers do not see stale colours. */
    if (c->nmi != NULL) {
        unsigned int i;
        for (i = 0u; i < 32u; ++i) {
            c->nmi->pal_out_0356[i] = c->nmi->nmi_palette_stream[i];
            if (c->frame != NULL) {
                c->frame->obj_pattern_0356[i] = c->nmi->nmi_palette_stream[i];
            }
        }
    }
    mm2_frame_sync_lc0ab(c->nmi, c->nmi_io);
}
static void l9678_cb_lc051(void *u, uint8_t track)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_track_queue_push_lc051(c->frame, track);
}
static void l9678_cb_l8473(void *u)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_oam_clear_l8473(c->frame);
}
static void l9678_cb_l9a63(void *u, uint8_t val)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_oam_seed_l9a63(c->frame, c->nmi, val);
}
static void l9678_cb_la52d(void *u)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    mm2_ppu_reset_shadow_la52d(c->frame, c->nmi);
}
/* LC05D: write MMC1 control; low 2 bits select mirroring ($0E=vertical→2). */
static void l9678_cb_lc05d(void *u, uint8_t ctrl)
{
    MM2L9678Ctx *c = (MM2L9678Ctx *)u;
    c->nmi->mmc1_mirror = (uint8_t)(ctrl & 0x03u);
}

/* -------------------------------------------------------------------------
 * L9678 ($9678, bank $0D): Boss-stage entry point.
 *
 * Called when bank 0D is active at $8006 (which is jmp $9678).
 * Performs PPU/CHR init, then dispatches on z2a_zone:
 *
 *   z2a >= 9  (Wily castle):  mm2_sequence_l9b27 intro → mm2_sequence_l9945
 *   z2a < 9   (robot master): initialise boss state → mm2_wily_machine_approach_l9715
 *
 * ROM: $9678–$96C9 PPU init (ctrl=$10/$06, scroll reset, CHR mode=1, nametable
 *      fill from L9B83×64, vram_write bank=3/$AC, palette L9B93→$0356, OAM clear)
 *      $96CE–$96D9 zone dispatch
 *      $96DA–$9714 robot-master state init (x=$FF:$D0 off-screen, y=$68/$80,
 *                  types=$00/$01, vel=0, draw[1]=0)
 *      $9715–$99C5 approach+fight+ending (see mm2_wily_machine_approach_l9715)
 * -------------------------------------------------------------------------*/
void mm2_boss_intro_l9678(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zone_bank_16k,
                           size_t zone_bank_len,
                           MM2StageInitReadByteFn read_byte, void *read_user,
                           uint8_t *chr_out, size_t chr_out_len)
{
    unsigned int i;

    if (frame == NULL || nmi == NULL) { return; }

    /* $9678: lda #$10; sta $F7; sta $2000   — PPU ctrl shadow */
    nmi->zppu_ctrl = 0x10u;
    /* $967F: lda #$06; sta $F8; sta $2001   — PPU mask shadow */
    nmi->zppu_mask = 0x06u;

    /* $9686: lda #$0F; jsr LC05D — MMC1 control = $0F → horizontal mirroring so
     * the pre-loaded $2800 castle page is distinct from $2000 (sky).  Restored
     * to vertical ($0E) at $99C0 in mm2_wily_machine_exit_l98f3. */
    nmi->mmc1_mirror = 3u;
    /* $968B: jsr L847E                      — clear scroll state */
    mm2_scroll_reset_l847e(frame, nmi);

    /* $968E: lda #$01; jsr LC644            — CHR upload mode 1 (pattern tiles
     * for the boss-room / Wily-reveal screen; without it the $E8 fill tile and
     * the map/ufo sprites are garbage). */
    if (read_byte != NULL && chr_out != NULL) {
        mm2_chr_upload_lc644(1u, read_byte, read_user, chr_out, chr_out_len);
    }

    /* $9693: lda #$20; sta $2006 / ldy #$00; sty $2006  — PPU addr = $2000
     * loop: lda L9B83,y (*64 to $2007) for y=0..15     — nametable fill
     * Uses nmi_io->ppu_addr_write/ppu_data_write if available.             */
    if (nmi_io != NULL && nmi_io->ppu_addr_write != NULL
                       && nmi_io->ppu_data_write != NULL) {
        uint8_t y;
        nmi_io->ppu_addr_write(nmi_io->user, 0x20u);
        nmi_io->ppu_addr_write(nmi_io->user, 0x00u);
        for (y = 0u; y < 0x10u; ++y) {
            size_t toff = (0x9B83u - 0x8000u) + (size_t)y;
            uint8_t tile = (toff < zone_bank_len) ? zone_bank_16k[toff] : 0u;
            uint8_t x;
            for (x = 0u; x < 0x40u; ++x) {
                nmi_io->ppu_data_write(nmi_io->user, tile);
            }
        }
    }

    /* $96AD: lda #$28; sta $2006 / ldy #$00; sty $2006 / lda #$AC; sta $09
     * jsr LC628(bank=3, src=$AC) — VRAM bulk write of the $2800 nametable/
     * attribute page (the map layout). */
    if (nmi_io != NULL && nmi_io->ppu_addr_write != NULL
                       && nmi_io->ppu_data_write != NULL && read_byte != NULL) {
        nmi_io->ppu_addr_write(nmi_io->user, 0x28u);
        nmi_io->ppu_addr_write(nmi_io->user, 0x00u);
        mm2_vram_write_lc628(0x03u, 0xACu, read_byte, read_user,
                             nmi_io->ppu_data_write, nmi_io->user);
    }

    /* $96C0: ldx #$1F; lda L9B93,x; sta $0356,x; dex; bpl  — palette copy */
    for (i = 0u; i < 32u; ++i) {
        size_t toff = (0x9B93u - 0x8000u) + i;
        frame->obj_pattern_0356[i] =
            (toff < zone_bank_len) ? zone_bank_16k[toff] : 0u;
    }
    /* $0356 reaches the PPU only via nmi->pal_out_0356 / nmi_palette_stream (the
     * LD0F5 upload buffer); frame->obj_pattern_0356 is never uploaded.  Mirror
     * the just-loaded stage-intro palette so it actually takes effect (matches
     * mm2_stage_select_l8015; without it the stale stage-select palette shows). */
    memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
    memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);

    /* $96CB: jsr L8473                                  — clear OAM */
    mm2_oam_clear_l8473(frame);

    /* $96CE: lda $2A; cmp #$09; bcc L96DA              — zone dispatch */
    if (frame->z2a_zone >= 0x09u) {
        /* Wily castle path: jsr L9B27; jmp L9945 */
        MM2L9678Ctx ctx;
        const uint8_t *tbl_9e87;
        const uint8_t *tbl_9bb3;
        const uint8_t *tbl_9da8;
        const uint8_t *tbl_9da9;
        size_t off_9e87 = 0x9E87u - 0x8000u;
        size_t off_9bb3 = 0x9BB3u - 0x8000u;
        size_t off_9da8 = 0x9DA8u - 0x8000u;
        size_t off_9da9 = 0x9DA9u - 0x8000u;

        ctx.frame  = frame;
        ctx.nmi    = nmi;
        ctx.nmi_io = nmi_io;

        tbl_9e87 = (off_9e87 + 0x60u <= zone_bank_len) ?
                   zone_bank_16k + off_9e87 : NULL;
        tbl_9bb3 = (off_9bb3 + 32u <= zone_bank_len) ?
                   zone_bank_16k + off_9bb3 : NULL;
        /* L9DA8/L9DA9 are per-zone tables indexed by $2A (ROM: ldx $2A / lda
         * L9DA8,x).  They must span at least z2a+1 bytes or mm2_sequence_l9945's
         * bounds guard drops the entire fade + map-path animation. */
        tbl_9da8 = (off_9da8 + (size_t)frame->z2a_zone + 1u <= zone_bank_len) ?
                   zone_bank_16k + off_9da8 : NULL;
        tbl_9da9 = (off_9da9 + (size_t)frame->z2a_zone + 1u <= zone_bank_len) ?
                   zone_bank_16k + off_9da9 : NULL;

        /* $9945/$9B27 copy their palette tables straight into $0356; target the
         * live upload buffer, not the frame-side shadow (which is never sent to
         * the PPU) — otherwise the Wily-castle intro fade never appears. */
        mm2_sequence_l9b27(
            nmi->nmi_palette_stream, sizeof(nmi->nmi_palette_stream),
            &frame->zae_scroll_mode,
            &frame->obj_00f0[0x0Du],   /* zfd = ZP $FD */
            &frame->obj_00f0[0x0Eu],   /* zfe = ZP $FE */
            tbl_9e87, (tbl_9e87 != NULL) ? 0x60u : 0u,
            l9678_cb_la51d, l9678_cb_l9a1d, l9678_cb_lc0ab,
            l9678_cb_lc051, l9678_cb_l8473, &ctx
        );

        mm2_sequence_l9945(
            frame->z2a_zone, &nmi->znmi_frame,
            &frame->obj_00f0[0x0Du],   /* zfd */
            &frame->obj_00f0[0x0Eu],   /* zfe */
            &frame->zae_scroll_mode,
            &nmi->nmi_palette_stream[16],  /* buf_0366 = $0356+$10 */
            nmi->nmi_palette_stream, sizeof(nmi->nmi_palette_stream),
            tbl_9bb3, (tbl_9bb3 != NULL) ? 32u : 0u,
            tbl_9da8, (tbl_9da8 != NULL) ? (size_t)frame->z2a_zone + 1u : 0u,
            tbl_9da9, (tbl_9da9 != NULL) ? (size_t)frame->z2a_zone + 1u : 0u,
            l9678_cb_lc0ab, l9678_cb_l9a63, l9678_cb_lc051,
            l9678_cb_la52d,
            l9678_cb_lc05d,  /* $0E: restore vertical mirroring for the stage */
            &ctx
        );

    } else {
        /* Robot master path: init boss state ($96DA–$9714), then fall into L9715 */

        /* $96DC: jsr LC051 track $12 — push music track.  Still inside the
         * frozen window, so it is the RESUME NMI that plays it: hand it to the
         * host's pending queue now (wily_intro_hold_post drains only). */
        mm2_track_queue_push_lc051(frame, 0x12u);
        if (cbs != NULL && cbs->wily_intro_hold_post != NULL) {
            cbs->wily_intro_hold_post(frame, nmi, cbs->user);
        }
        /* $96DF: jsr LA51D — enable PPU gameplay mode */
        mm2_ppu_enable_gameplay_la51d(frame, nmi);

        /* $96E2–$9714: initialise object slots 0 and 1 */
        frame->obj_x_page_0440[0]  = 0xFFu;   /* $96E2: sta $0440 */
        frame->obj_x_page_0440[1]  = 0xFFu;   /* $96E7: sta $0441 */
        frame->obj_x_hi_0460[0]    = 0xD0u;   /* $96EA: sta $0460 */
        frame->obj_x_hi_0460[1]    = 0xD0u;   /* $96EF: sta $0461 */
        frame->obj_y_hi_04a0[0]    = 0x68u;   /* $96F2: sta $04A0 */
        frame->obj_y_hi_04a0[1]    = 0x80u;   /* $96F7: sta $04A1 */
        frame->obj_type_0400[0]    = 0x00u;   /* $96FE: sta $0400 */
        frame->obj_draw_0680[1]    = 0x00u;   /* $9701: sta $0681 */
        frame->obj_x_lo_0480[0]    = 0x00u;   /* $9704: sta $0480 */
        frame->obj_x_lo_0480[1]    = 0x00u;   /* $9707: sta $0481 */
        frame->obj_y_lo_04c0[0]    = 0x00u;   /* $970A: sta $04C0 */
        frame->obj_y_lo_04c0[1]    = 0x00u;   /* $970D: sta $04C1 */
        frame->obj_type_0400[1]    = 0x01u;   /* $9712: sta $0401 */

        /* $9715: fall through to approach+fight+ending.  The window's final
         * frozen frame is taken inside that loop, after its first LC0AB. */
        mm2_wily_machine_approach_l9715(frame, nmi, nmi_io, cbs,
                                         zone_bank_16k, zone_bank_len);
    }
}

/* ===========================================================================
 * ROM tables for L90EC/L9185: boss fight initialization (bank $0D)
 * L957F: per-frame PPU address offsets (15 entries, one per animation frame)
 * L9570: animation index per frame (15 entries, indexes into L958E)
 * L958E: animation tile data (9 rows × 16 bytes)
 * L961E: stage-select tile base (16 entries indexed by z2a)
 * L9664: tile index per $A9 slot (12 entries; used in L92B6 loop)
 * L9393: palette fix bytes applied when zone=$0A and zb1_stage!=0
 * =========================================================================== */
/* 15 B, from the player's assets (MM2_ETBL_L957F_ANIM_OFFSETS); bound in fl_bind_tables. */
static const uint8_t *k_l957f_anim_offsets;
/* 15 B, from the player's assets (MM2_ETBL_L9570_ANIM_IDX); bound in fl_bind_tables. */
static const uint8_t *k_l9570_anim_idx;
/* 144 B, from the player's assets (MM2_ETBL_L958E_ANIM_TILES); bound in fl_bind_tables. */
static const uint8_t *k_l958e_anim_tiles;
/* 16 B, from the player's assets (MM2_ETBL_L961E_STAGE_TILE); bound in fl_bind_tables. */
static const uint8_t *k_l961e_stage_tile;
static const uint8_t k_l9393_pal_fix[3] = { 0x27u, 0x11u, 0x16u };

/* ROM $9155 / $9337 (bank 0D): the zone-$0A ("Wily 3" quake room) palette fix.
 *   ldx #$02 / lda <src> / sta $035B,x / sta $037B,x / sta $038B,x
 *             / sta $039B,x / dex / bpl
 * $035B is the LIVE palette (BG palette 1, entries 1..3); $037B/$038B/$039B are
 * the same three bytes inside LC427 animation frames 0/1/2 ($0376/$0386/$0396
 * + 5), which in this port share nmi->pal_table_0376 at a 16-byte stride.
 * The old code treated all four as offsets into frame->obj_pattern_0356 with a
 * $10 stride, which put $2B..$2D and $3B..$3D past the end of that 32-byte
 * array -- clobbering zcb_anim_phase, zb2_step_timer and obj_hitbox_type_0590.
 */
static void mm2_zone0a_pal_fix_l9155(MM2FrameState *frame,
                                     MM2ResetNmiState *nmi,
                                     const uint8_t *src3)
{
    uint8_t xi;

    if (frame == NULL || nmi == NULL) { return; }
    for (xi = 0u; xi < 3u; xi++) {
        uint8_t v = src3[xi];
        uint8_t i = (uint8_t)(5u + xi);
        frame->obj_pattern_0356[i]     = v;   /* $035B,x (shadow) */
        nmi->pal_out_0356[i]           = v;   /* $035B,x (live)   */
        nmi->nmi_palette_stream[i]     = v;
        nmi->pal_table_0376[i]         = v;   /* $037B,x */
        nmi->pal_table_0376[16u + i]   = v;   /* $038B,x */
        nmi->pal_table_0376[32u + i]   = v;   /* $039B,x */
    }
}


/* Port: the third menu page's letters I and G (Ice Slasher, Super Arm) are
 * not in MM2's menu font.  While page 3 shows, tiles $12/$13 (a flag and the
 * E-tank icon, neither drawn there) hold MM1's I and G from the port weapon
 * bank; MM2's are put back when it is left, and at menu close ($0100-$01FF is
 * restored then anyway).  One 32-byte LC760 chunk (FD 9), queued only when
 * the stream is free; *state tracks what the tiles hold. */
static void menu_glyphs(MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs,
                        const uint8_t *bank00, size_t bank00_len,
                        uint8_t *state, uint8_t want)
{
    if (want == *state || cbs == NULL || cbs->port_weapon_window == NULL ||
        nmi->z47_stream_upload_count != 0u) {
        return;
    }
    mm2_copy32_computed_lc760(9u, want ? (uint8_t)MM1_WPN_GLYPH_YBASE : 0x99u,
                              nmi->nmi_ld1df_stream_03b8,
                              want ? cbs->port_weapon_window : bank00,
                              want ? cbs->port_weapon_len : bank00_len,
                              &nmi->nmi_ld1df_addr_03b6,
                              &nmi->nmi_ld1df_addr_03b7,
                              &nmi->z47_stream_upload_count);
    *state = want;
}

/* ---------------------------------------------------------------------------
 * mm2_boss_fight_l90ec ($90EC, bank $0D): boss fight initialization and loop.
 *
 * Clears OAM, saves 7 ZP registers ($B5-$B9/$20/$1F), copies $0354..$0365 to
 * $0700 for later restore, applies zone/stage-specific pattern fill, computes
 * $52/$53 scroll pointers, then runs a 15-frame animation loop (L9185):
 *   - each frame: build OAM attributes (LC8B1), copy animation tiles, queue
 *     CHR copy (LC760), advance frame (LC0AB).
 * After the loop: one final LC760 call, then enters the main boss AI loop
 * (L91EF, implemented as the body below including L9281/L9298/L92B6 paths).
 *
 * On boss death (L92B6): 15 death-flash frames (LCA0B + LC760 + LC0AB), then
 * restores the 7 saved registers, resets boss flags, and returns.
 *
 * Parameters: frame, nmi, nmi_io, cbs (standard), zone_bank_16k/len for LC760
 * ---------------------------------------------------------------------------*/
void mm2_boss_fight_l90ec(MM2FrameState *frame,
                            MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            const uint8_t *zone_bank_16k,
                            size_t zone_bank_len)
{
    uint8_t zfd;
    uint8_t z52;
    uint8_t z53;
    /* LC760 CHR-RAM tile uploads bankswitch to bank $00 (menu box/text) or
     * bank $05 (weapon-select sprites); the ROM does NOT copy from the current
     * bank $0D (zone_bank_16k), which is only kept for signature symmetry. */
    const uint8_t *bank00 = (cbs != NULL) ? cbs->bank00_window : NULL;
    size_t         bank00_len = (cbs != NULL) ? cbs->bank00_len : 0u;
    const uint8_t *bank05 = (cbs != NULL) ? cbs->bank05_window : NULL;
    size_t         bank05_len = (cbs != NULL) ? cbs->bank05_len : 0u;
    uint8_t glyphs = 0u;          /* port: $12/$13 hold MM1's I/G (menu_glyphs) */
    uint8_t carry;
    uint8_t z08;
    uint8_t z09;
    uint8_t z0a;
    uint8_t z0b;
    uint8_t za9;
    /* Saved registers (pushed by $90EC, popped at $9358) */
    uint8_t saved_b5;
    uint8_t saved_b6;
    uint8_t saved_b7;
    uint8_t saved_b8;
    uint8_t saved_b9;
    uint8_t saved_1f;
    uint8_t saved_20;
    uint8_t saved_0354[18];  /* $0354..$0365 saved to $0700 (LC427 frame
                              * count + step speed, then the 16-byte BG palette) */
    int loop_i;

    /* jsr $CC6C – clear OAM */
    mm2_oam_clear_lcc6c(frame);
    /* lda #$00; jsr $D2EF – pattern row palette fill with idx=0 */
    mm2_pal_row_fill_ld2ef(frame, nmi, 0u);

    /* Save 7 ZP registers (pushed in ROM order: $B5,$B6,$B7,$B8,$B9,$20,$1F) */
    saved_b5 = frame->zb5_scroll_aux0;
    saved_b6 = frame->zb6_scroll_aux1;
    saved_b7 = frame->zb7_scroll_aux2;
    saved_b8 = frame->zb8_scroll_aux3;
    saved_b9 = frame->zb9_scroll_aux4;
    saved_20 = frame->z20_scroll_x_hi;
    saved_1f = frame->z1f_scroll_x_lo;

    /* $9109: ldx #$11 / lda $0354,X / sta $0700,X -- snapshot $0354..$0365
     * (18 bytes) for the $9358 restore on menu exit.  $0354/$0355 are LC427's
     * animation frame count and step speed; $0356..$0365 is the 16-byte BG
     * palette.  The LIVE bytes are the nmi-side aliases: LD0F5 uploads
     * nmi_palette_stream (mirrored by pal_out_0356) to PPU $3F00, and
     * frame->obj_pattern_0356 is only a shadow -- and it is based at $0356, so
     * indexing it 0..$11 both MISSED $0354/$0355 and ran two bytes past the
     * end into $0366/$0367.  Alias set matches $A9BF (mm2_frame_loop.c). */
    saved_0354[0] = nmi->pal_frame_count_0354;
    saved_0354[1] = nmi->pal_step_speed_0355;
    for (loop_i = 0; loop_i < 16; loop_i++) {
        saved_0354[2 + loop_i] = nmi->pal_out_0356[(uint8_t)loop_i];
    }

    /* lda #$00; sta $B8/$B7/$B5/$B6 – zero four scroll aux bytes */
    frame->zb8_scroll_aux3 = 0u;
    frame->zb7_scroll_aux2 = 0u;
    frame->zb5_scroll_aux0 = 0u;
    frame->zb6_scroll_aux1 = 0u;

    /* Zone-$04 / stage-variant condition: if z2a==$04 and $03<=z38<=$0E and
     * z38!=$07: fill $0356[0..15] with $0F, increment $20 */
    if (frame->z2a_zone == 0x04u) {
        uint8_t v38 = frame->z38_stage_variant;
        if (v38 >= 0x03u && v38 < 0x0Fu && v38 != 0x07u) {
            uint8_t xi;
            for (xi = 0u; xi <= 0x0Fu; xi++) {
                frame->obj_pattern_0356[xi + 1u] = 0x0Fu; /* sta $0356,x for x=$0F..0 */
            }
            /* Actually: ldx #$0F; txa; sta $0356,x; dex; bpl → fills [0..15] */
            for (xi = 0u; xi < 16u; xi++) {
                frame->obj_pattern_0356[xi] = 0x0Fu;
            }
            frame->z20_scroll_x_hi++;
        }
    }

    /* Secondary condition: if zb1_stage != 0 */
    if (nmi->zb1_stage != 0u) {
        if (frame->zb3_stage_type >= 0x08u) {
            /* stx $1F / clear $1F */
            frame->z1f_scroll_x_lo = 0u;
            if (frame->zb3_stage_type != 0x0Au && frame->zb3_stage_type != 0x0Bu) {
                frame->z20_scroll_x_hi++;
            }
        }
    }

    /* ROM $9155: zone-$0A fill of $035B/$037B/$038B/$039B[0..2] with $0F */
    if (0x0Au == frame->z2a_zone && nmi->zb1_stage != 0u) {
        static const uint8_t k_l9155_zero[3] = { 0x0Fu, 0x0Fu, 0x0Fu };
        mm2_zone0a_pal_fix_l9155(frame, nmi, k_l9155_zero);
    }

    /* Compute $52/$53: z52 = (z1f+$80)&$E0|$04, z53 = z20 + carry */
    {
        uint16_t tmp = (uint16_t)(frame->z1f_scroll_x_lo + 0x80u);
        carry = (tmp > 0xFFu) ? 1u : 0u;
        z52 = (uint8_t)((tmp & 0xE0u) | 0x04u);
        z53 = (uint8_t)(frame->z20_scroll_x_hi + carry);
    }

    /* L9185: animation loop, 15 iterations (FD = 0..14) */
    for (zfd = 0u; zfd < 15u; zfd++) {
        uint8_t anim_row;
        uint8_t yi;

        /* Compute OAM address: $08 = z52 + L957F[FD], $09 = z53 + carry */
        z08 = (uint8_t)(z52 + k_l957f_anim_offsets[zfd]);
        carry = (z52 + k_l957f_anim_offsets[zfd] > 0xFFu) ? 1u : 0u;
        z09 = (uint8_t)(z53 + carry);

        /* lda #$00; sta $1B; jsr $C8B1 (z1b_idx=0): build the LD11B nametable
         * header for this 16-tile block into $0300/$0304/$0308/$030C[0]. */
        nmi->z1b_screen_update_count = 0u;
        mm2_oam_pack_lc8b1(0u, z08, z09,
                            nmi->nmi_ld11b_hdr_0300,
                            nmi->nmi_ld11b_hdr_0304,
                            nmi->nmi_ld11b_addr_0308,
                            nmi->nmi_ld11b_addr_030c,
                            &z0a, &z0b);

        /* Load animation tile row: L958E[L9570[FD]*16..+16] → $0310[0..15] */
        anim_row = k_l9570_anim_idx[zfd];
        for (yi = 0u; yi < 16u; yi++) {
            nmi->nmi_ld11b_stream_0310[yi] = k_l958e_anim_tiles[(uint8_t)(anim_row * 16u + yi)];
        }
        /* Port: the box's tiles ($40/$41) come from MM2's shared BG tiles,
         * which an MM1 stage replaces (there they are door pieces).  Draw the
         * box with the stage's blank tile instead -- black, borderless; the
         * weapon list on it is sprites (docs/MM1_PORT_PLAN.md M2). */
        {
            const uint8_t *pb = mm2_zone_port_block(frame, frame->collision_bank_16k, 0x4000u);
            if (pb != NULL && pb[MM1_PB_BLANK_TILE] != 0xFFu) {
                for (yi = 0u; yi < 16u; yi++) {
                    nmi->nmi_ld11b_stream_0310[yi] = pb[MM1_PB_BLANK_TILE];
                }
            }
        }

        /* lda L961E,x → sta $0350; x = z2a */
        nmi->nmi_ld11b_seed_0350[0] = k_l961e_stage_tile[frame->z2a_zone & 0x0Fu];

        /* lda #$01; sta $1B — arm one LD11B nametable block (the menu box row).
         * Without this the box tiles in $0310 are never written to the
         * nametable, so the surrounding menu frame does not appear. */
        nmi->z1b_screen_update_count = 1u;

        /* z1b = 1; jsr $C760 (ldx #$00 → bank $00 source) */
        mm2_copy32_computed_lc760(zfd, 0x99u,
                                   nmi->nmi_ld1df_stream_03b8,
                                   bank00, bank00_len,
                                   &nmi->nmi_ld1df_addr_03b6,
                                   &nmi->nmi_ld1df_addr_03b7,
                                   &nmi->z47_stream_upload_count);

        /* jsr $C0AB – frame sync */
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    }

    /* After loop: stx $FD (=15), final jsr $C760 (ldx #$00 → bank $00) */
    frame->obj_00f0[0x0Du] = 15u;
    mm2_copy32_computed_lc760(15u, 0x99u,
                               nmi->nmi_ld1df_stream_03b8,
                               bank00, bank00_len,
                               &nmi->nmi_ld1df_addr_03b6,
                               &nmi->nmi_ld1df_addr_03b7,
                               &nmi->z47_stream_upload_count);

    /* lda #$00; sta $FE; sta $FF */
    frame->obj_00f0[0x0Eu] = 0u;
    frame->obj_00f0[0x0Fu] = 0u;

    /* Compute $FD/$FE from $A9: ldx $A9; inx; cpx #$07; bcc → stx $FD
     * else: txa; sbc #$06; tax; inc $FE; stx $FD */
    {
        uint8_t x_tmp = (uint8_t)(frame->za9_sub_weapon_slot + 1u);
        if (frame->za9_sub_weapon_slot >= 12u) {  /* port: MM1's weapons, page 3 */
            x_tmp = (uint8_t)(frame->za9_sub_weapon_slot - 11u);
            frame->obj_00f0[0x0Eu] = 2u;
        } else if (x_tmp >= 0x07u) {
            x_tmp = (uint8_t)(x_tmp - 0x06u);
            frame->obj_00f0[0x0Eu] = 1u;
        }
        frame->obj_00f0[0x0Du] = x_tmp;
    }

    /* === Main boss AI loop (L91EF inlined with L9281/L9298/L92B6) === */
    for (;;) {
        uint8_t z07;
        uint8_t z27;
        uint8_t zfe;

        /* ROM reads $27 (joy1 new-press edges) directly each iteration.  The C
         * port splits $27 into nmi->zjoy1_pressed_bits (the live copy refreshed
         * by every mm2_frame_sync_lc0ab below) and frame->z27_anim_phase (the
         * frame-view alias).  The gameplay loop mirrors nmi→frame once per frame
         * in mm2_stage_init_l84ee, but this menu never routes through that entry
         * point, so without refreshing here the alias stays frozen at its entry
         * value and the START-to-exit / UP-DOWN navigation checks never observe
         * new input — the menu would loop forever.  Mirror the live edges here. */
        frame->z27_anim_phase = nmi->zjoy1_pressed_bits;

        zfd  = frame->obj_00f0[0x0Du];
        zfe  = frame->obj_00f0[0x0Eu];
        z27  = frame->z27_anim_phase;
        z52  = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
        carry = (frame->z1f_scroll_x_lo + 0x80u > 0xFFu) ? 1u : 0u;
        z53  = (uint8_t)(frame->z20_scroll_x_hi + carry);

        /* Compute z07.  Port: a stage an MM1 boss stood in for is beaten
         * but its MM2 weapon not owned (port_mm1_cleared); page 3 is the MM1
         * weapons' (port_wpn_owned). */
        if (zfe == 2u) {
            z07 = frame->port_wpn_owned;
        } else if (zfe == 0u) {
            z07 = (uint8_t)(((frame->z9a_weapon_lo & (uint8_t)~frame->port_mm1_cleared) << 1u) | 0x41u);
        } else {
            /* ROM $91FA: $07=$9A (shifted in), A=$9B (accumulator), z07=A after
             * 3x (asl $07; rol A).  Page-2 ownership comes from $9A's high bits
             * flowing into the $9B accumulator.  $9A/$9B were swapped here, so
             * z07 came out 0 (no page-2 weapon selectable -> cursor stuck on the
             * "next page" cell and Crash Bomber could never be chosen).  $9B is
             * the weapon-unlock high byte (z9b_weapon_hi) — the same field the
             * unlock/password paths and the icon strip use; reading the
             * energy-table alias left the Item rows visible but unselectable. */
            uint8_t a = frame->z9b_weapon_hi;        /* A   = $9B (accumulator) */
            uint8_t m = (uint8_t)(frame->z9a_weapon_lo & (uint8_t)~frame->port_mm1_cleared);
            /* 3x (asl $07; rol A) = shift a:m (a high) left 3 */
            uint8_t c;
            c = (uint8_t)((m & 0x80u) != 0u); a = (uint8_t)((a << 1) | c); m <<= 1;
            c = (uint8_t)((m & 0x80u) != 0u); a = (uint8_t)((a << 1) | c); m <<= 1;
            c = (uint8_t)((m & 0x80u) != 0u); a = (uint8_t)((a << 1) | c);
            z07 = a;
        }
        (void)z07; /* z07 used in direction dispatch below */

        if (z27 & 0x08u) {
            /* L9281 path */
            if (zfd == 0u) {
                /* $FD==0: toggle $FE, reset to L9274.  Port: with an MM1
                 * weapon owned, three pages. */
                if (frame->port_wpn_owned != 0u) {
                    frame->obj_00f0[0x0Eu] = (uint8_t)((frame->obj_00f0[0x0Eu] + 1u) % 3u);
                } else {
                    frame->obj_00f0[0x0Eu] ^= 0x01u;
                }
                frame->obj_00f0[0x0Fu] = 0u;
                z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
                mm2_boss_hud_oam_l9396(frame, nmi, z52, 0u, frame->obj_00f0[0x0Eu],
                                        frame->obj_spawn_06c0[0]);
                menu_glyphs(nmi, cbs, bank00, bank00_len, &glyphs,
                            (uint8_t)(frame->obj_00f0[0x0Eu] == 2u));
                mm2_frame_sync_lc0ab(nmi, nmi_io);
                continue; /* re-enter L91EF */
            }

            if (zfd == 0x07u && zfe != 2u) {    /* (page 3's row 7 is Magnet) */
                /* $FD==7: L928E path */
                if (frame->za7_ending == 0u) {
                    frame->obj_00f0[0x0Fu] = 0u;
                    z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
                    mm2_boss_hud_oam_l9396(frame, nmi, z52, zfd, zfe,
                                            frame->obj_spawn_06c0[0]);
                    mm2_frame_sync_lc0ab(nmi, nmi_io);
                    continue;
                }
                frame->za7_ending--;
                /* L9298 wait loop */
                while (frame->obj_spawn_06c0[0] != 0x1Cu) {
                    if ((nmi->znmi_frame & 0x03u) == 0u) {
                        frame->obj_spawn_06c0[0]++;
                        mm2_track_queue_push_lc051(frame, 0x28u);
                    }
                    z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
                    mm2_boss_hud_oam_l9396(frame, nmi, z52, zfd, zfe,
                                            frame->obj_spawn_06c0[0]);
                    mm2_frame_sync_lc0ab(nmi, nmi_io);
                }
                frame->obj_00f0[0x0Fu] = 0u;
                z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
                mm2_boss_hud_oam_l9396(frame, nmi, z52, zfd, zfe,
                                        frame->obj_spawn_06c0[0]);
                mm2_frame_sync_lc0ab(nmi, nmi_io);
                continue;
            }

            /* L92B6: boss projectile / death sequence
             * Compute A9: if FE==0: A9 = FD-1; else A9 = FD-1+6 */
            {
                uint8_t x_a9 = (uint8_t)(zfd - 1u);
                if (zfe == 2u) {                 /* port: MM1's weapons, 12-18 */
                    x_a9 = (uint8_t)(zfd + 11u);
                } else if (zfe != 0u) {
                    x_a9 = (uint8_t)(x_a9 + 0x06u);
                }
                za9 = x_a9;
                /* stx $A9 (L92C9): commit the selected weapon slot to $A9 so the
                 * equipped weapon (and Mega Man's palette via LD2ED below) change.
                 * NOTE: some weapons (persistent-object types) leave a bit7 slot
                 * that the LC573 pause guard scans, which can block re-opening the
                 * menu; that weapon-handler interaction is tracked separately. */
                frame->za9_sub_weapon_slot = za9;
            }

            /* jsr $CC6C – clear OAM */
            mm2_oam_clear_lcc6c(frame);

            /* Save $1A (z1a_tile_col) */
            {
                uint8_t saved_1a = frame->z1a_tile_col;

                /* Death flash loop: 15 frames */
                for (zfd = 0u; zfd < 15u; zfd++) {
                    uint16_t addr16;
                    uint8_t z08_lo;
                    uint8_t z09_hi;

                    /* Compute address: z52+L957F[FD], z53+carry */
                    z08_lo = (uint8_t)(z52 + k_l957f_anim_offsets[zfd]);
                    carry = (z52 + k_l957f_anim_offsets[zfd] > 0xFFu) ? 1u : 0u;
                    z09_hi = (uint8_t)(z53 + carry);

                    /* lsr $09; ror A ×2: shift z09_hi:z08_lo right 2 */
                    {
                        uint8_t a = z08_lo;
                        uint8_t c;
                        c = (uint8_t)(z09_hi & 0x01u);
                        z09_hi >>= 1;
                        a = (uint8_t)((a >> 1) | (uint8_t)(c << 7));
                        c = (uint8_t)(z09_hi & 0x01u);
                        z09_hi >>= 1;
                        a = (uint8_t)((a >> 1) | (uint8_t)(c << 7));
                        z08_lo = a;
                    }
                    frame->z1a_tile_col = z08_lo & 0x3Fu;
                    z09_hi = (uint8_t)(z09_hi + 0x85u);

                    /* lda #$00; sta $1B — arm the LD11B screen-update block count
                     * so the NMI (LC0AB below) actually UPLOADS the stage-column
                     * that LCA0B emits, redrawing the real background over the
                     * weapon-menu box.  This MUST target nmi->z1b_screen_update_count
                     * (the counter mm2_nmi_screen_update_ld11b consumes); a local
                     * throwaway left the emitted columns un-uploaded, so the box
                     * was never erased on unpause. */
                    nmi->z1b_screen_update_count = 0u;

                    /* jsr LCA0B: emit stream using z08_lo/$1A/$1B.
                     * addr16 is a CPU $8000-window pointer ($85xx-$87xx after the
                     * +$85 hi adjust); convert to a zone-bank FILE offset (-$8000)
                     * before indexing, exactly like mm2_column_fill_l907d.  The
                     * previous code indexed with the raw $85xx address and a
                     * `addr16 < zone_bank_len` guard that ALWAYS failed (0x85xx >
                     * 0x4000), so a NULL column pointer was passed -> metatile
                     * index 0 -> the box erased to a solid color instead of the
                     * real stage tiles. */
                    addr16 = (uint16_t)(((uint16_t)z09_hi << 8) | z08_lo);
                    {
                        const uint8_t *col_ptr = NULL;
                        if (addr16 >= 0x8000u && zone_bank_16k != NULL) {
                            uint16_t off = (uint16_t)(addr16 - 0x8000u);
                            if (off < zone_bank_len) { col_ptr = &zone_bank_16k[off]; }
                        }
                        mm2_emit_stream_lc96b(frame->z2a_zone, z08_lo,
                                          frame->z1a_tile_col,
                                          &nmi->z1b_screen_update_count,
                                          col_ptr,
                                          zone_bank_16k, zone_bank_len,
                                          nmi->nmi_ld11b_stream_0310,
                                          nmi->nmi_ld11b_stream_0310 + 1u,
                                          nmi->nmi_ld11b_stream_0310 + 4u,
                                          nmi->nmi_ld11b_stream_0310 + 5u,
                                          nmi->nmi_ld11b_hdr_0300,
                                          nmi->nmi_ld11b_hdr_0304,
                                          nmi->nmi_ld11b_addr_0308,
                                          nmi->nmi_ld11b_addr_030c,
                                          nmi->nmi_ld11b_seed_0350);
                    }

                    /* jsr $C760 (FD<8: use k_l9664; FD>=8: y=$90, x=0) */
                    if (zfd < 8u) {
                        /* 12 B, from the player's assets. */
                        const uint8_t *k_l9664_tile = fl_table(MM2_ETBL_L9664_TILE);
                        uint8_t y_val = k_l9664_tile[za9 < 12u ? za9 : 0u];
                        /* ldx: bank $05 (za9<9) else bank $00 */
                        const uint8_t *src = (za9 < 0x09u) ? bank05 : bank00;
                        size_t src_len = (za9 < 0x09u) ? bank05_len : bank00_len;
                        /* Port: an MM1 weapon's tiles come from the port
                         * weapon bank (mm1_build_weapon_bank; M5). */
                        if (m1_player_weapon(frame) != 0u && cbs != NULL &&
                            cbs->port_weapon_window != NULL) {
                            y_val = (uint8_t)MM1_WPN_PAGE(m1_player_weapon(frame));
                            src = cbs->port_weapon_window;
                            src_len = cbs->port_weapon_len;
                        }
                        mm2_copy32_computed_lc760(zfd, y_val,
                                                   nmi->nmi_ld1df_stream_03b8,
                                                   src, src_len,
                                                   &nmi->nmi_ld1df_addr_03b6,
                                                   &nmi->nmi_ld1df_addr_03b7,
                                                   &nmi->z47_stream_upload_count);
                    } else {
                        /* L9317: ldy #$90; ldx #$00 → bank $00 */
                        mm2_copy32_computed_lc760(zfd, 0x90u,
                                                   nmi->nmi_ld1df_stream_03b8,
                                                   bank00, bank00_len,
                                                   &nmi->nmi_ld1df_addr_03b6,
                                                   &nmi->nmi_ld1df_addr_03b7,
                                                   &nmi->z47_stream_upload_count);
                    }

                    /* jsr $C0AB – frame sync */
                    mm2_frame_sync_lc0ab(nmi, nmi_io);
                }

                /* stx $FD (=15); final jsr $C760 with y=$90, x=0 (bank $00) */
                frame->obj_00f0[0x0Du] = 15u;
                mm2_copy32_computed_lc760(15u, 0x90u,
                                           nmi->nmi_ld1df_stream_03b8,
                                           bank00, bank00_len,
                                           &nmi->nmi_ld1df_addr_03b6,
                                           &nmi->nmi_ld1df_addr_03b7,
                                           &nmi->z47_stream_upload_count);

                /* jsr $D2ED – update palette row using za9
                 * LD2ED writes 3 bytes from ROM table D302 at z_0366[1..3].
                 * z_0366 = $0366 = obj_pattern_0356[16].
                 * Inline the operation using k_ld2ed_d302 from $D302. */
                {
                    /* ROM table $D302 (48 bytes) */
                    /* 48 B, from the player's assets. */
                    const uint8_t *k_ld2ed_d302_inline = fl_table(MM2_ETBL_LD2ED_D302_INLINE);
                    uint8_t x_idx = (uint8_t)(((uint8_t)(za9 << 2u)) + 1u);
                    uint8_t y_idx;
                    uint8_t m1pal[3];
                    uint8_t m1w = m1_player_weapon(frame);   /* port: MM1's colours */
                    if (m1w != 0u) { mm1_weapon_palette(m1w, m1pal); }
                    for (y_idx = 1u; y_idx < 4u; y_idx++) {
                        /* (ids 12+ never index the 48-byte table) */
                        uint8_t col = (m1w != 0u) ? m1pal[y_idx - 1u]
                                                  : k_ld2ed_d302_inline[x_idx++];
                        /* $0366+y = sprite palette 0 (Mega Man body) colors 1..3.
                         * The live palette that LD0F5 uploads to PPU $3F00 is
                         * nmi->nmi_palette_stream (mirrored by pal_out_0356), NOT
                         * frame->obj_pattern_0356.  Write the equipped-weapon
                         * palette into the live buffers so the color changes. */
                        nmi->pal_out_0356[16u + y_idx]       = col;
                        nmi->nmi_palette_stream[16u + y_idx] = col;
                    }
                }

                /* jsr $C0AB – frame sync */
                mm2_frame_sync_lc0ab(nmi, nmi_io);

                /* pla; sta $1A – restore z1a */
                frame->z1a_tile_col = saved_1a;
            }

            /* ROM $9337: zone-$0A palette fix from $9393.
             *
             * BLACK IN A GAUNTLET ARENA.  This fix is why the weapon menu's
             * box is orange in the Wily 3 room and nowhere else: it writes
             * 27/11/16 into BG palette 1, which is the palette the box's
             * attribute ($55) selects -- and that room is the one whose
             * $40/$41 are stage graphics rather than the menu's box tiles, so
             * the box comes out as a patch of the room's pattern.
             *
             * The ROM can do this because it never lets you pause there and
             * stay; you warp out.  This mode parks the player in the room
             * after the kill, which is exactly when a weapon gets switched.
             * Writing black instead makes the box vanish, leaving the weapon
             * list on plain black.
             *
             * ONLY ONCE THE FIGHT IS OVER (ga_exit_placed).  Gating this on
             * "a gauntlet arena" alone was too wide: closing the menu DURING
             * the fight blacked the palette while the dozer was still drawn on
             * it, and Guts Tank came apart -- the pieces of it that use BG
             * palette 1 simply vanished.  The measurement behind this change
             * was taken AFTER the kill, and only holds there; before it, the
             * room is still using that palette for the boss.
             *
             * Nothing else is gated, so the ROM's own fix runs unchanged in
             * normal play and during every gauntlet fight. */
            if (frame->z2a_zone == 0x0Au && nmi->zb1_stage != 0u) {
                static const uint8_t k_ga_pal_fix_black[3] =
                    { 0x0Fu, 0x0Fu, 0x0Fu };
                mm2_zone0a_pal_fix_l9155(frame, nmi,
                    (frame->ga_boss_override != 0u && frame->ga_exit_placed != 0u)
                        ? k_ga_pal_fix_black : k_l9393_pal_fix);
            }

            /* $9358: ldx #$11 / lda $0700,X / sta $0354,X -- restore the
             * $0354..$0365 snapshot taken at $9109.  Every alias of the region
             * has to be written, exactly like $A9BF (mm2_frame_loop.c): the
             * palette LD0F5 uploads is nmi_palette_stream (mirrored by
             * pal_out_0356), and the frame-side obj_pattern_0356 shadow is
             * re-mirrored onto the live buffer by the frame-sync wrappers, so
             * leaving the shadow on the menu's colours undoes the restore.
             * Writing only the shadow made this restore invisible at the PPU:
             * on targetedBugs the ROM's displayed BG row snapped back to the
             * row that was live at menu entry and held there until LC427's next
             * step, while the port ran on with the menu-side row (f7311-7319,
             * f20493-20505, f28405-28416).
             * Exactly 18 bytes: $0366 onward (sprite palette 0, including the
             * equipped-weapon body colour written above at ROM $92E1) is NOT
             * part of the ROM's snapshot and must survive the restore. */
            nmi->pal_frame_count_0354 = saved_0354[0];
            nmi->pal_step_speed_0355  = saved_0354[1];
            for (loop_i = 0; loop_i < 16; loop_i++) {
                uint8_t pal_v = saved_0354[2 + loop_i];
                nmi->pal_out_0356[(uint8_t)loop_i]       = pal_v;
                nmi->nmi_palette_stream[(uint8_t)loop_i] = pal_v;
                frame->obj_pattern_0356[(uint8_t)loop_i] = pal_v;
            }

            /* Restore 7 ZP registers */
            frame->z1f_scroll_x_lo = saved_1f;
            frame->z20_scroll_x_hi = saved_20;
            frame->zb9_scroll_aux4 = saved_b9;
            frame->zb8_scroll_aux3 = saved_b8;
            frame->zb7_scroll_aux2 = saved_b7;
            frame->zb6_scroll_aux1 = saved_b6;
            frame->zb5_scroll_aux0 = saved_b5;

            /* lda #$00; sta $AC/$2C/$0680/$06A0 */
            frame->zac_rapid_ctr    = 0u;  /* $AC: rapid-fire/spread shot divider */
            frame->z2c_stage_clear  = 0u;
            frame->obj_draw_0680[0] = 0u;
            frame->obj_anim_06a0[0] = 0u;

            /* lda #$1A; sta $0400 */
            frame->obj_type_0400[0] = 0x1Au;

            /* lda #$03; sta $AA
             * $AA is a split ZP byte: frame->z9b_energy_table[$0F] is the frame
             * view, but the teleport-in / screen-redraw and palette-anim (LC427)
             * machinery reads the NMI copy (nmi->zaa).  On unpause the ROM relies
             * on $AA=3 to drive the teleport-in state that redraws the stage over
             * the weapon-menu box, so both aliases must be written. */
            frame->z9b_energy_table[0x0Fu] = 0x03u;
            nmi->zaa                       = 0x03u;

            /* lda #$30; jsr $C051 – push music track $30 */
            mm2_track_queue_push_lc051(frame, 0x30u);

            return; /* rts: return from mm2_boss_fight_l90ec */
        }

        /* L9214/L9236: up/down cursor navigation with auto-repeat.
         * $23 = held joypad (nmi->zjoy1_pressed), $25 = prev-frame joypad
         * (nmi->zjoy1_pressed_frame), $27 = new-press edges (z27).  z07 (=L0007)
         * is the owned-weapons column mask.  The move step SKIPS columns whose
         * L9670 bit is not owned, so the cursor can only ever land on FD==0
         * (row toggle) or a weapon the player actually owns.  Previously the C
         * port did a single unconditional increment with no ownership skip, so
         * the cursor could stop on an un-owned slot (e.g. FD=2) and START would
         * equip it — equipping Air Man ($A9=1) on a fresh game instead of the
         * buster ($A9=0).  This is the faithful $9214-$9278 port. */
        {
            uint8_t z23 = nmi->zjoy1_pressed;        /* $23 held joypad */
            uint8_t z25 = nmi->zjoy1_pressed_frame;  /* $25 prev-frame joypad */
            int do_move = 0;

            if (z27 & 0x30u) {
                /* L9214: new up/down edge → move immediately (L9236) */
                do_move = 1;
            } else if ((z23 & 0x30u) == 0u) {
                /* no up/down held → reset auto-repeat counter (L9274) */
                frame->obj_00f0[0x0Fu] = 0u;
            } else if ((z25 & 0x30u) != (z23 & 0x30u)) {
                /* held direction changed vs previous frame → reset (L9274) */
                frame->obj_00f0[0x0Fu] = 0u;
            } else {
                /* same direction held: advance auto-repeat delay ($FF, #$18) */
                frame->obj_00f0[0x0Fu] = (uint8_t)(frame->obj_00f0[0x0Fu] + 1u);
                if (frame->obj_00f0[0x0Fu] >= 0x18u) {
                    frame->obj_00f0[0x0Fu] = 0x08u;
                    do_move = 1;
                }
            }

            if (do_move) {
                /* L9236: X = ($FE ? 6 : 7) is the max column index (port:
                 * 7 on page 3) */
                uint8_t x_max = (zfe == 2u) ? 7u : (zfe != 0u) ? 6u : 7u;
                mm2_track_queue_push_lc051(frame, 0x2Fu);
                if (z23 & 0x10u) {
                    /* Up ($23 bit4) → decrement, skipping un-owned slots (L9261) */
                    do {
                        zfd = (zfd == 0u) ? x_max : (uint8_t)(zfd - 1u);
                        if (zfd == 0u) { break; }
                    } while ((k_l91ef_mask_l9670[zfd & 0x07u] & z07) == 0u);
                } else {
                    /* Down → increment, skipping un-owned slots (L924A) */
                    do {
                        zfd = (uint8_t)(zfd + 1u);
                        if (zfd > x_max) { zfd = 0u; }
                        if (zfd == 0u) { break; }
                    } while ((k_l91ef_mask_l9670[zfd & 0x07u] & z07) == 0u);
                }
                frame->obj_00f0[0x0Du] = zfd;
            }
        }

        /* L9278/jsr L9396; jsr LC0AB; jmp L91EF */
        z52 = (uint8_t)(((frame->z1f_scroll_x_lo + 0x80u) & 0xE0u) | 0x04u);
        mm2_boss_hud_oam_l9396(frame, nmi, z52, zfd, frame->obj_00f0[0x0Eu],
                                frame->obj_spawn_06c0[0]);
        menu_glyphs(nmi, cbs, bank00, bank00_len, &glyphs,
                    (uint8_t)(frame->obj_00f0[0x0Eu] == 2u));
        mm2_frame_sync_lc0ab(nmi, nmi_io);
    }
}

/* ===========================================================================
 * Batch 15: fixed-bank boss trigger + bank 0E zone gameplay loops
 * Functions: LC573 (fixed), L8171, L8223, L8226 (bank 0E)
 * Source: asm/fixed_bank_labeled.s + asm/bank14_labeled.s
 * ===========================================================================*/

/* ---------------------------------------------------------------------------
 * LC573 ($C573, fixed bank): boss-fight trigger.
 * Scans object slots 15..2; if any has bit7 set (slot busy) → early RTS.
 * If z47_stream_upload_count != 0, syncs a frame (LC07F).
 * Saves $03B6/$03B7, queues audio track $32, calls mm2_boss_fight_l90ec (bank
 * 0D), restores $03B6/$03B7.  Bankswitches back to 0E (implicit in C model).
 *
 * ROM (fixed bank $C573–$C5A8):
 *   LDX #$0F; scan loop slots 15..2: if obj_flags[X] bit7 → early RTS
 *   LDA $47; BEQ skip_sync; JSR $C07F
 *   PHA $03B6; PHA $03B7
 *   LDA #$32; JSR $C051
 *   LDA #$0D; JSR $C000 / JSR $8003 (→ jmp L90EC)
 *   PLA → STA $03B7; PLA → STA $03B6
 *   LDA #$0E; JSR $C000; RTS
 * ---------------------------------------------------------------------------*/
void mm2_boss_trigger_lc573(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs,
                             const uint8_t *zone_layout_bank_16k,
                             size_t zone_layout_bank_len)
{
    uint8_t x;
    uint8_t saved_b6, saved_b7;

    if (frame == NULL || nmi == NULL) { return; }

    /* Port: nor while Mega Man's MM1 weapon is out -- MM1's own rule
     * (stage_loop.asm:14-16).  0 in a stock run. */
    if (frame->mm1obj.wfiring != 0u) { return; }

    /* LDX #$0F; loop: LDA $0420,X; BMI RTS; DEX; CPX #$01; BNE loop
     * Checks slots 15 down to 2 (exits when X reaches 1). */
    {
        uint8_t blocker = 0u;   /* 0 = no active primary object */
        for (x = 15u; x > 1u; x--) {
            if (frame->obj_flags_0420[x] & 0x80u) { blocker = x; break; }
        }
        if (blocker != 0u) {
            /* MM2_PAUSE_PROBE: which PRIMARY slot refused this pause.
             *
             * Was an unconditional print, hunting an object "leaking into pool
             * A".  Nothing leaks, at least in the gauntlet's Wily rooms: the
             * blocker there is the type-$24 damage spark LD332 spawns when the
             * player is hit, which lives about 54 frames and then culls itself
             * (measured with MM2_GA_SPARKPROBE).  So a pause pressed within a
             * second of taking a hit is refused, which is the ROM's own rule --
             * LC573 really does BMI out on any active primary slot 2..15.
             * Gated rather than deleted: the enemies-on-screen case it was
             * opened for is still worth being able to dump. */
            if (getenv("MM2_PAUSE_PROBE") == NULL) { return; }
            fprintf(stderr, "[pause] re-pause BLOCKED by primary slot(s):");
            for (x = 15u; x > 1u; x--) {
                if (frame->obj_flags_0420[x] & 0x80u) {
                    fprintf(stderr, " [%u]flags=$%02X type=$%02X",
                            (unsigned)x, (unsigned)frame->obj_flags_0420[x],
                            (unsigned)frame->obj_type_0400[x]);
                }
            }
            fprintf(stderr, "\n");
            fflush(stderr);
            return;
        }
    }

    /* LDA $47; BEQ skip; JSR LC07F */
    if (nmi->z47_stream_upload_count != 0u) {
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
    }

    /* PHA $03B6; PHA $03B7 */
    saved_b6 = nmi->nmi_ld1df_addr_03b6;
    saved_b7 = nmi->nmi_ld1df_addr_03b7;

    /* LDA #$32; JSR $C051 */
    mm2_track_queue_push_lc051(frame, 0x32u);

    /* [bankswitch to 0D to run the menu CODE] JSR $8003 → jmp L90EC.  The C
     * port has no code banking, so we pass the ZONE LAYOUT bank (zone&7) as the
     * data window: the only thing mm2_boss_fight_l90ec reads from this bank is
     * the menu-exit box-erase (L92D3), which LC96B/LCA0B source from the stage
     * metatile tables in bank (zone&7). */
    nmi->pause_menu_active = 1u;   /* presentation hint for host overlays */
    mm2_boss_fight_l90ec(frame, nmi, nmi_io, cbs,
                         zone_layout_bank_16k, zone_layout_bank_len);
    nmi->pause_menu_active = 0u;

    /* PLA → STA $03B7; PLA → STA $03B6 */
    nmi->nmi_ld1df_addr_03b7 = saved_b7;
    nmi->nmi_ld1df_addr_03b6 = saved_b6;
    /* [bankswitch back to 0E: implicit in C model] */
}
