#ifndef MM2_FRAME_LOOP_H
#define MM2_FRAME_LOOP_H

#include "mm2_types.h"
#include "core/mm2_reset_nmi.h"
#include "core/mm2_stage_init.h"

#define MM2_OBJECT_COUNT 3u
#define MM2_OBJECT_KIND_HARMFUL 1u
#define MM2_OBJECT_KIND_NEUTRAL 2u
#define MM2_OBJECT_KIND_PLATFORM 3u

#define MM2_TILE_PASSABLE 0u
#define MM2_TILE_SOLID 1u
#define MM2_TILE_LADDER 2u
#define MM2_TILE_HAZARD 3u

typedef struct MM2FrameInput {
    uint8_t joy1;
    uint8_t joy2;
} MM2FrameInput;

typedef struct MM2ObjectState {
    uint8_t active;
    uint8_t x_px;
    uint8_t y_px;
    int16_t vx_q4;
    uint8_t anim_phase;
    uint8_t kind;
    uint8_t contact_latch;
    uint8_t respawn_timer;
} MM2ObjectState;

typedef struct MM2CollisionMap {
    uint8_t width_tiles;
    uint8_t height_tiles;
    uint8_t tiles[16u * 16u];
} MM2CollisionMap;

/* Capacity of MM2FrameState.oam_extra, the sprite-limit-removal spill buffer:
 * 256 extra hardware sprites on top of the NES's 64.  MM2's busiest frames emit
 * well under that even with nothing dropped, and an emit that would exceed it
 * simply stops writing -- degrading to the stock 64-sprite behaviour for the
 * remainder of the frame rather than running off the end of the buffer. */
#define MM2_OAM_EXTRA_SPRITES 256u
#define MM2_OAM_EXTRA_BYTES   (MM2_OAM_EXTRA_SPRITES * 4u)

/* Quick Man's death beam (L9DCE).  Its emitter is type $14, which spawns a row
 * and deactivates itself; only PRG bank 4 (Quick Man's stage) carries any. */
#define MM2_HC_BEAM_TYPE 0x15u

/* Forward-declared: the frame state needs only an opaque handle. */
struct MM2AssetPack;

/* Port state, NOT a lift: the Mega Man 1 object runtime (src/core/
 * mm1_objects.inc; docs/MM1_PORT_PLAN.md M3).  MM1's enemies run on their own
 * slots with MM1's own field layout -- the arrays below ARE MM1's object RAM
 * ($0400-$06FF, 32 slots; enemies, their bullets and item drops use slots
 * $10-$1F) -- so MM1's AI code transcribes one to one.  Slot 0 mirrors MM2's
 * Mega Man each frame.  All zero outside an MM1 stage. */
#define MM1_OBJ_SLOTS 32u
typedef struct Mm1ObjState {
    uint8_t ptr[MM1_OBJ_SLOTS];      /* $0400 pointer ($FF = enemy-type)      */
    uint8_t flag[MM1_OBJ_SLOTS];     /* $0420                                  */
    uint8_t fst[MM1_OBJ_SLOTS];      /* $0440 frameset timer (AI state too)    */
    uint8_t screen[MM1_OBJ_SLOTS];   /* $0460                                  */
    uint8_t x[MM1_OBJ_SLOTS];        /* $0480                                  */
    uint8_t xf[MM1_OBJ_SLOTS];       /* $04A0                                  */
    uint8_t xs[MM1_OBJ_SLOTS];       /* $04C0 x speed (magnitude)              */
    uint8_t xsf[MM1_OBJ_SLOTS];      /* $04E0                                  */
    uint8_t y[MM1_OBJ_SLOTS];        /* $0600 ($F8 = free)                     */
    uint8_t yf[MM1_OBJ_SLOTS];       /* $0620                                  */
    uint8_t t[MM1_OBJ_SLOTS];        /* $0640 AI timer                         */
    uint8_t ysf[MM1_OBJ_SLOTS];      /* $0660                                  */
    uint8_t ys[MM1_OBJ_SLOTS];       /* $0680 y speed (signed, + = up)         */
    uint8_t frozen[MM1_OBJ_SLOTS];   /* $06A0                                  */
    uint8_t hp[MM1_OBJ_SLOTS];       /* $06C0                                  */
    uint8_t id[MM1_OBJ_SLOTS];       /* $06E0                                  */
    uint8_t thread[16];              /* $0590 per-enemy "already hit"          */
    uint8_t registry[16];            /* $7B   owning object-set record, $FF    */
    uint8_t left, right;             /* $8B/$8C object-set sweep cursors       */
    uint8_t scroll_dir;              /* $8D  $41 right / $01 left              */
    uint8_t spec_index, spec_id, spec_timer;  /* $6F-$71 special-enemy waves (M7) */
    uint8_t st_size, st_index;       /* $72/$73 _spawn_tiles: tiles left, record */
    /* Foot holders ($0700 afoot_holder_*, M7): what Mega Man can ride this
     * frame (Guts's track platforms, Ice's Foot Holders). */
    uint8_t fh_n, fh_screen[8], fh_x[8], fh_y[8], fh_dir[8], fh_xs, fh_xsf;
    uint8_t force_pad;               /* port: MM1's zjoy1_force_pressed_bits while a
                                        boss's intro holds the pad (the Copy
                                        Robot's, entered down a ladder: Down) */
    uint8_t fh_stand;                /* port: Mega Man stood on a foot holder
                                        last frame (MM1 keeps his fall speed
                                        at $F4 there: see mm2_player_engine) */
    uint8_t last_cam_hi, last_cam_lo;
    uint8_t cam_seen;                /* last_cam holds a real camera position  */
    uint8_t ztsa[2];                 /* $2A/$2B last collision result          */
    uint8_t zrandom;                 /* $46 (0-127)                            */
    uint8_t cur;                     /* $2F zobject_ram_index                  */
    uint8_t stepped;                 /* ran this frame: draw advances animation */
    uint8_t last_step_frame;
    uint8_t live;                    /* reset for the current stage            */
    /* The boss (M4): MM1's zero-page boss state; slot 1 is the boss. */
    uint8_t bp;                      /* $3E zboss_ai_pointer: 0 none, 3 intro,
                                        4 HP fill, >= 5 the boss's own AI      */
    uint8_t bstage;                  /* $3F zboss_move_stage                   */
    uint8_t bflag;                   /* $43 zboss_object_flag (bit 6 = move)   */
    uint8_t btimer;                  /* $44 zboss_move_timer                   */
    uint8_t bspd, bspdf;             /* $49/$48 zboss_coord_speed              */
    uint8_t espd, espdf;             /* $A9/$A8 zenemies_coord_speed (M8)      */
    uint8_t cr_type, cr_seq, cr_ctr; /* the Copy Robot's MM2 player animation */
    uint8_t intro_hold;              /* a boss intro MM1 ran in one blocking
                                        pass: slot 1's frameset is already
                                        where it ends, until the next pass    */
    uint8_t wm_seq, wm_c;            /* the Wily Machine's _boss_death, run a
                                        frame at a time: phase, frame counter */
    uint8_t binv;                   /* $56 zboss_invincibility_time           */
    uint8_t stomp;                   /* $47 zgutsman_stomp_timer (shake, stun) */
    uint8_t shake;                   /* the stomp timer as this frame's NMI
                                        read it (before its decrement)        */
    uint8_t pal_flash;               /* $53 zpalette_update_flag: the
                                        boss entry's BG flash ($48 -> 0)       */
    uint8_t pal_orig[16];            /* the BG palette it flashes back to     */
    uint32_t chr_src[3];             /* a Wily boss's CHR loads (_tiles_update,
                                        M8): mm1.nes PRG offset, PPU address,
                                        32-byte pieces left, rotated; in turn */
    uint16_t chr_dst[3];
    uint8_t  chr_left[3], chr_rot[3], chr_n;
    uint8_t  force_flag, force_screen, force_x;   /* zforce_screen*: the BG's
                                        own scroll (the Wily Machine's sway)  */
    uint8_t hatch;                   /* a vertical boss entry's hatch closing:
                                        frames + 1 (MM1's _close_door)        */
    uint8_t stun;                    /* Mega Man stunned by a stomp: frames
                                        left (MM1's ptr $13 pose, ~47 frames;
                                        the port locks the pad)                */
    uint8_t bcur;                    /* $AC zcurrent_boss                      */
    uint8_t boss_room;               /* the boss room's sprite set is in use   */
    uint8_t boss_dead;               /* HP reached 0: MM2's death flow takes over */
    uint8_t refight;                 /* the boss is a Wily-stage refight (M8):
                                        run without MM2's boss flow           */
    /* Mega Man's MM1 weapon (M4: the Rolling Cutter), slot 5. */
    uint8_t wfiring;                 /* $60 zweapon_firing ($C0 | weapon)      */
    uint8_t wtimer;                  /* $61 zweapon_timer                      */
    uint8_t wys, wysf;               /* $64/$63 zweapon_ycoord_speed           */
    uint8_t wxs, wxsf;               /* $66/$65 zweapon_xcoord_speed           */
    uint8_t wfrac[7];                /* $9F.. zweapon_consume_fraction         */
    uint8_t hbys;                    /* $62 zhyper_bomb_ycoord_speed           */
    uint8_t wpad;                    /* $14 zjoy1_pressed (held; B = $02)      */
    uint8_t wpress;                  /* $18 zjoy1_pressed_bits (new; B = $02)  */
    uint8_t wheavy;                  /* the weapon asked for the heavy pose    */
    uint8_t wlive;                   /* weapons only: an MM1 weapon in an MM2
                                        stage (M5)                             */
    /* Magnet Beam ($05A0-$05FF amagnet_beam_*): [0] of mlen is the growing
     * beam's slot, [5..15] the beams. */
    uint8_t mlen[16], mtim[16], mx[16], mscr[16], mfs[16], my[16];
    /* Mega Man's MM1 weapon as MM2's hit tests see it (M5; mm1_foreign_*):
     * each live hitting part, camera-relative, rebuilt every MM1 step. */
    struct Mm1ForeignShot {
        uint8_t sx, y;       /* screen x (camera-relative), y              */
        uint8_t htype;       /* MM2 hitbox type (LD4DF row: box size)     */
        uint8_t col;         /* MM2 damage column borrowed: MM2 weapon
                                0-8, M1COL_Xk (k x the buster's), or
                                M1COL_FREEZE (Ice Slasher: no damage)     */
        uint8_t bcol;        /* the same against an MM2 boss              */
        uint8_t pierce;      /* MM1's $04 flag: survives a hit            */
        uint8_t slot;        /* the MM1 slot                              */
    } fshot[12];
    uint8_t fshot_n;
    /* Special blocks (M6): MM1 keeps them in RAM and removes Guts blocks
     * (Super Arm, Thunder Beam); the port edits the converted stage bank in
     * place (port_mm1_bank_rw) and logs each byte it changes, to restore at
     * the next (re)start, as MM1's init_regular reloads its table. */
    uint8_t sablk;                   /* $52 zsuper_arm_block_index ($FF none)  */
    uint8_t sb_undo_n;
    uint16_t sb_undo_off[48];
    uint8_t sb_undo_val[48];
} Mm1ObjState;

/* Mm1ForeignShot damage columns beyond MM2's weapon numbers (M5). */
#define M1COL_X2      0x12u   /* 2 x the buster's                         */
#define M1COL_X3      0x13u   /* 3 x the buster's (a charged Atomic Fire)  */
#define M1COL_FREEZE  0x80u   /* no damage; freezes the enemy (MM1 Ice)    */

typedef struct MM2FrameState {
    /* The player's extracted assets.  The metatile collision tables are read
     * from here; there is no baked copy in this tree
     * (docs/COPYRIGHT_COMPLIANCE.md).  NULL leaves the collision tables unset,
     * which the fallback collision model then covers. */
    const struct MM2AssetPack *assets;

    uint16_t player_x_q4;
    uint16_t player_y_q4;
    int16_t vel_x_q4;
    int16_t vel_y_q4;
    uint8_t on_ground;

    uint8_t player_x_px;
    uint8_t player_y_px;
    uint8_t camera_x_px;
    uint8_t camera_y_px;

    uint8_t room_col;
    uint8_t room_row;
    uint8_t active_stage_id;
    uint8_t stream_pending;
    uint8_t anim_phase;
    uint16_t sim_frame;
    uint16_t collision_events;
    uint16_t object_contact_events;
    uint16_t object_harm_events;
    uint16_t object_platform_events;
    uint16_t ladder_contact_events;
    uint16_t hazard_contact_events;
    uint16_t player_damage_events;
    uint16_t player_respawn_events;
    uint8_t damage_recovery_timer;
    uint8_t invuln_timer;
    uint8_t player_health;
    uint8_t respawn_pending;
    uint8_t hazard_latch;

    MM2CollisionMap collision;
    uint8_t metatile_solid[256];
    uint8_t metatile_class[256];

    MM2ObjectState objects[MM2_OBJECT_COUNT];
    uint8_t player_hit_object;

    /* ROM object slot tables (16 slots, indices 0–15; slots 0–1 reserved).
     * Naming follows ROM addresses for direct cross-reference with disasm.
     * LDCD0/LEEEF operate on these arrays each frame. */
    uint8_t obj_flags_0420[16];      /* $0420,x: bit7=active, bit6=moving-right, bit2=gravity, bit1=complex */
    uint8_t obj_type_0400[16];       /* $0400,x: object type/state byte */
    uint8_t obj_x_page_0440[16];     /* $0440,x: X position page byte (24-bit X hi-hi) */
    uint8_t obj_x_hi_0460[16];       /* $0460,x: X position hi byte */
    uint8_t obj_x_lo_0480[16];       /* $0480,x: X position lo byte (fraction) */
    uint8_t obj_y_hi_04a0[16];       /* $04A0,x: Y position hi byte */
    uint8_t obj_y_lo_04c0[16];       /* $04C0,x: Y position lo byte (fraction) */
    uint8_t obj_xvel_hi_0600[16];    /* $0600,x: X velocity hi */
    uint8_t obj_xvel_lo_0620[16];    /* $0620,x: X velocity lo */
    uint8_t obj_yvel_hi_0640[16];    /* $0640,x: Y velocity hi */
    uint8_t obj_yvel_lo_0660[16];    /* $0660,x: Y velocity lo */
    uint8_t obj_screen_x_06e0[16];   /* $06E0,x: screen X relative (output of LDCD0: $0460-$1F) */
    uint8_t obj_spawn_06c0[16];      /* $06C0,x: spawn table index */
    uint8_t obj_06d0[16];            /* $06D0,x: secondary object row/timer (LD753 write) */
    uint8_t obj_06f0[16];            /* $06F0,x: secondary object screen-row select (LD753 write) */
    uint8_t obj_link_0110[16];       /* $0110,x: respawn link slot */
    uint8_t obj_dead_0120[16];       /* $0120,x: per-slot dead flag ($FF when deactivated via LEF9E) */
    uint8_t obj_0130[16];            /* $0130,x: secondary-object type-presence tracker (LD7CC/LA06B) */
    uint8_t obj_respawn_tgt_0140[16]; /* $0140: spawn-presence table indexed by secondary type id */
    uint8_t obj_0150[16];            /* $0150,x: per-slot phase timer (bank-14 handlers) */
    uint8_t obj_0160[16];            /* $0160,x: per-slot Y-boundary param (bank-14 handlers) */
    uint8_t obj_0170[16];            /* $0170,x: per-slot height param (L8D34 / bank-14 handlers) */
    /* Zero-page scroll registers ($1F=scroll X lo, $20/L0020=scroll X hi). */
    uint8_t z1f_scroll_x_lo;         /* $1F: scroll X low byte */
    uint8_t z20_scroll_x_hi;         /* $20/L0020: scroll X high byte */
    uint8_t z21_scroll_sub;          /* $21: scroll subpixel accumulator (L99F9 +$80 tick) */
    uint8_t z22_scroll_phase;        /* $22: scroll phase/high byte used by L99F9/L9A1D */
    uint8_t zae_scroll_mode;         /* $AE: scroll mode flag (set to 2 at L99F9 wrap) */
    uint8_t zb5_scroll_aux0;         /* $B5: scroll/control aux byte (cleared by L847E) */
    uint8_t zb6_scroll_aux1;         /* $B6: scroll/control aux byte (cleared by L847E) */
    uint8_t zb7_scroll_aux2;         /* $B7: scroll/control aux byte (cleared by L847E) */
    uint8_t zb8_scroll_aux3;         /* $B8: scroll/control aux byte (cleared by L847E) */
    uint8_t zb9_scroll_aux4;         /* $B9: scroll/control aux byte (cleared by L847E) */
    /* Zero-page relative-position temps set by L925B before each handler dispatch. */
    uint8_t z2d_player_rel_x;        /* $2D: player X hi minus scroll X lo ($0460[0]-$1F) */
    uint8_t z2e_obj_rel_x;          /* $2E: current slot X hi minus scroll X lo ($0470[s]-$1F) */
    uint8_t z0a_probe_y;             /* $0A: falling foot-Y probe ($04A0[0]+$0C) set by L8B83 before
                                      * L8C6A/L8CF4; the platform hit-scan compares platform top-Y
                                      * ($0170/$05A3) against this NEW foot Y (not the old $2E Y). */
    /* Zero-page gravity/lock globals used by LEEEF. */
    uint8_t z30_grav_lo;             /* $30: Y velocity gravity deceleration lo byte */
    uint8_t z31_grav_hi;             /* $31: Y velocity gravity deceleration hi byte */
    uint8_t z2f_lock;                /* $2F: object processing lock / slot X page relative to scroll */
                                     /* dual-use: L925B writes (obj_2_x_page[s]-scroll_x_hi) before handler call */
    uint8_t obj_dispatch_secondary;  /* which ROM object set the current step/cull routines operate on:
                                      * 0 = primary set A (LDCD0, ROM X=0..15 → obj_flags_0420 active byte),
                                      * 1 = secondary set B (L925B enemies, ROM X=16..31 → obj_hp_0430 active byte).
                                      * Mirrors the ROM `$0420,X` addressing where X selects the set; controls
                                      * which set's active flag the off-screen cull clears (`lsr $0420,X`). */
    /* LD658/LC4CD room tile-boundary streaming counters. */
    uint8_t z48_tile_right;           /* $48: right-scroll room boundary tile counter (init'd by LC4CD, decremented by LD658) */
    uint8_t z49_tile_left;            /* $49: left-scroll room boundary tile counter (init'd by LC4CD, updated by LD658) */
    uint8_t z4c_tile_down;            /* $4C: down-scroll room boundary tile counter (init'd by LC4CD, decremented by LD658) */
    uint8_t z4d_tile_up;              /* $4D: up-scroll room boundary tile counter (init'd by LC4CD, updated by LD658) */
    uint8_t z4e_step_variant;         /* $4E: object-step registry-clear variant, set at step entry
                                      * (LEEBA/LEFB3=0 → clears obj_0100 LD753 registry; LEEAF/LEFAF=1 →
                                      * clears obj_0130 LD7CC registry + restores obj_respawn_tgt_0140).
                                      * Read by LEF8F at secondary-object deactivate/kill so a culled
                                      * scroll-spawned object can respawn when it scrolls back on-screen. */
    /* LC352/LC819 frame-dispatch state. */
    uint8_t z4a_weapon_sub;           /* $4A: spawning-object weapon sub-type bits (L948D: &$03=aim mode, &$01=timer select) */
    uint8_t z4b_blink_ctr;           /* $4B: set to 1 by LC352; used by LCC77 as player invuln blink counter */
    uint8_t z40_dispatch_flag;       /* $40: dispatch flag set by select bank-14 handlers (e.g., LAB89_t36) */
    uint8_t z4f_dispatch_lo;         /* $4F: dispatch low byte set by LAB89_t36 */
    uint8_t z50_dispatch_hi;         /* $50: dispatch high byte set by LAB89_t36 */
    uint8_t zaf_dispatch_aux;        /* $AF: dispatch auxiliary byte set by LAB89_t36 */
    uint8_t zfb_pace;                /* $FB: frame-rate pacing reference; 0 = disabled */
    uint8_t zfc_pace;                /* $FC: frame-rate pacing accumulator; reset when it catches $FB */

    /* ── Hardcore mode: the world steps faster, the player does not ─────────
     * NOT a lift; no ROM byte corresponds to these.  hc_speed_pct is the extra
     * percentage of ENEMY steps per frame (0 = off, 10 = +10%), applied by a
     * Bresenham accumulator in LC352/LC819: hc_accum += pct each frame, and on
     * every wrap past 100 the enemy dispatch (L925B) runs one EXTRA time.
     * 10 gives exactly one extra world step every 10 frames.
     *
     * WHY THE WORLD SPEEDS UP RATHER THAN THE PLAYER SLOWING DOWN.  The obvious
     * reading of "n% faster world, unchanged player" is to run everything n%
     * faster and skip 1 in N player steps.  That costs more than it buys: a
     * skipped player step is a frame with no input read, no i-frame tick and no
     * collision probe while a now-faster enemy moves -- a tunnelling window --
     * and speeding the whole loop up drags the 60Hz display and the APU with
     * it.  Stepping only the enemies extra inverts all of that: the player runs
     * every frame exactly as he always did, the display and music are
     * untouched, and each extra enemy step runs its own contact check, so the
     * faster motion opens no gap it does not also test.
     *
     * Scaling velocities was never an option: they are 8.8 fixed point and a
     * x1.1 rounds, which moves jump arcs and collision for no gain.
     *
     * A zeroed MM2FrameState has hc_speed_pct = 0 and is bit-identical to the
     * ROM, so every parity harness is unaffected unless it opts in. */
    /* Port flag, NOT a lift: suppress L8079's Wily boss-intro cutscene when a
     * mode enters a zone >= 8 deliberately.  Boss Gauntlet enters zone $0C --
     * Wily 5, which owns the eight-door teleporter hub and the refight arena
     * one page right of it -- and must not get the UFO/castle cutscene, whose
     * CHR upload and $2800 page draw would overwrite the hub it is entering
     * for.  Zero (the stock game and every parity harness) keeps the ROM's
     * behaviour exactly. */
    uint8_t port_skip_wily_intro;

    /* Port flag, NOT a lift (M9): the Mega Game saves its own progress, so
     * the GAME OVER menu (LB101) offers CONTINUE and STAGE SELECT only -- the
     * PASSWORD string is not written and the cursor wraps over two rows.
     * Zero (the stock game and every parity harness) keeps the ROM's menu. */
    uint8_t port_no_password;

    /* Port flag, NOT a lift (M9): the Mega Game's MM2 boss reveal
     * (mm2_boss_reveal) starts L811D without the stage-select grid behind
     * it, so its opening frames (the boss CHR streamed in, which the ROM
     * shows over the grid) are shown dark.  Zero keeps the ROM's. */
    uint8_t port_reveal_dark;

    /* Port counter, NOT a lift (M9): boss fights won -- each stage-ending
     * boss (LC1F0's $B1 == $FF exit) and each MM1 refight.  The Mega Game
     * takes it into its stats; nothing reads it otherwise. */
    uint16_t port_bosses_beaten;

    /* Port flag, NOT a lift: skip L80AB's 192-frame stage-entry teleport-in
     * animation.  Boss Gauntlet warps into a boss arena on its first gameplay
     * frame, but L80AB plays that animation FIRST -- 192 frames of the hub on
     * camera before the warp can run, which is exactly the "hub still shows"
     * problem.  The gauntlet does not want a stage teleport-in at all: the
     * arena warp has its own fade and entry.  Zero (the stock game and every
     * parity harness) keeps the ROM's 192 frames. */
    uint8_t port_skip_entry_anim;

    /* Port flag, NOT a lift: make L80AB's tail dispatch straight to LC808 (the
     * boss spawn + fight loop) instead of the zone's normal game loop.
     *
     * Boss Gauntlet needs it because a Wily boss is spawned by LC808, and the
     * ROM only reaches LC808 by the player SCROLLING RIGHT into a per-zone
     * threshold page (L8278 -> L8F39 -> k_l906f_zone_thresh_hi).  Dropping the
     * player into the room crosses no boundary, so the room loaded and the boss
     * never appeared -- measured, zero LC808 calls.  Priming the scroll instead
     * would make the entry depend on the player walking, which an endless mode
     * cannot rely on.
     *
     * Dispatching here rather than rebuilding the room load is the point: L80AB
     * has already done the VRAM init, room load and column fills by this line,
     * so this reuses the ROM's own loader and changes only where it hands off.
     * Zero (the stock game and every parity harness) dispatches as the ROM does. */
    uint8_t port_force_boss_loop;
    /* Port fields, NOT a lift: the boss room's page and the player's position
     * in it, re-applied by the forced dispatch AFTER L80AB's room load.
     *
     * The load keys off the checkpoint segment ($B0) and settles the camera at
     * that segment's START, not at the boss room -- measured: segment 5 of zone
     * $0A lands on page $22 while the boss room is $27.  The boss room is
     * further right inside the same segment, so the forced dispatch draws that
     * page (L907D) and moves the camera onto it before spawning. */
    uint8_t ga_room_page;
    uint8_t ga_room_px;
    uint8_t ga_room_py;
    /* $38 as the ROM has it on entering this boss room.  It is not derivable
     * from the page: the ROM's player ACCUMULATES it walking right from the
     * checkpoint, so a direct jump lands several counts short (measured: 09 vs
     * 0C for zone $09).  $38 feeds LC7A4's per-zone table lookups, so the
     * measured value is applied rather than the walked-up one. */
    uint8_t ga_room_variant;

    /* Port field, NOT a lift: when nonzero, (value - 1) replaces the teleporter
     * door index in L838B, so EVERY hub door leads to the boss the gauntlet
     * chose rather than the one the door is drawn for.
     *
     * Overriding inside the warp rather than at the moment the door is stepped
     * on is deliberate: the door sets $BA during object dispatch and L82D5
     * applies the pickup on a later pass, so a host-side override would depend
     * on landing in exactly the right window between them.  One check at the
     * point of use has no window to miss. */
    uint8_t ga_boss_override;
    /* Port flag, NOT a lift: set once the gauntlet has placed a beaten boss's
     * drops and its warp-out door, so the death dispatch (which runs EVERY
     * FRAME of the death sequence) cannot place them again and count the win
     * repeatedly.  Cleared on entering each arena. */
    /* Boss-room ENTRY items: some arenas cannot be won with what the player
     * walks in carrying.  Spawned by the boss loop on the first interactive
     * frame rather than at entry, because the room load clears objects. */
    /* Set at arena entry: the boss loop must re-emit the room's own level
     * objects once, because entering by teleport skipped them.  See
     * mm2_gauntlet_emit_room_objects. */
    uint8_t ga_emit_room_objects;
    uint8_t ga_emit_lo, ga_emit_hi;  /* the room's level-object index range */
    /* Port-added floor line for an arena that has none (0 = the room's own
     * geometry stands).  The player's tile probe treats any Y at or below this
     * as solid, which is how the Mecha Dragon's block-over-a-pit screen becomes
     * somewhere he can still be standing once the fight is over. */
    uint8_t ga_floor_y;
    /* Fixed exit-door position for this arena (0 = choose the side away from
     * the player). */
    uint8_t ga_door_fixed_x, ga_door_fixed_y;
    /* Boss state to step past on entry (0 = none); see MM2GauntletRoom.b1_skip. */
    uint8_t ga_b1_skip;
    /* Custom arena intro (0 = none, 1 = the Mecha Dragon's).  Phase and step
     * counter for it; see mm2_gauntlet_custom_intro. */
    uint8_t ga_intro_kind;
    uint8_t ga_intro_phase;
    uint8_t ga_intro_x;
    /* The three block slots this arena pins, chosen once (0xFF = unset).
     * Chosen once because "the first three each frame" let the set drift as
     * slots came and went, so the blocks moved between slots and surplus ones
     * slipped through. */
    uint8_t ga_intro_slot[3];
    /* Last boss state this arena saw, so a change into a fly state can reset
     * the boss sub-state its setup is gated on.  See the custom intro. */
    uint8_t ga_intro_lastb1;
    uint8_t ga_test_drop_done;   /* MM2_GA_TEST_DROP one-shot */
    /* The equipped weapon, carried across a Wily room's stage init.
     * ga_keep_weapon is a pending flag; ga_saved_weapon is the $A9 to restore.
     * See the note at the restore site in the host's per-frame path. */
    uint8_t ga_keep_weapon;
    uint8_t ga_saved_weapon;
    /* Per-room positions for the away-from-the-player exit door, 0 = default.
     * See MM2GauntletRoom.door_lo/door_hi. */
    uint8_t ga_door_lo;
    uint8_t ga_door_hi;
    /* NMI frame stamp of the last approach step, so the dragon advances once
     * per frame no matter how many loops call the intro that frame. */
    uint8_t ga_intro_stamp;
    uint8_t ga_entry_items;      /* how many still to spawn (0 = none)      */
    uint8_t ga_entry_item_type;  /* pickup type, e.g. $78 large weapon energy */
    uint8_t ga_exit_placed;
    /* Port flag: the boss-death fade has been SEEN running ($B2 counting down).
     * Needed because "$B2 == 0" alone also describes the moment before the fade
     * starts, so the gauntlet would take the exit over before the animation
     * ever played. */
    uint8_t ga_fade_seen;
    /* Diagnostic: set by the takeover so the next N gameplay frames are logged
     * to MM2_GA_TRACE.  Exists because the control bug only appears after a
     * REAL boss death, which no headless harness here can trigger -- so one
     * playtest has to produce the measurement instead of a description. */
    uint8_t  ga_exit_probe_on;
    uint16_t ga_trace_frames;
    uint8_t  dbg_loop_tag;   /* which frame loop is iterating: 1=LC808 2=LC819 */
    /* Boss Gauntlet warp-out door, checked PORT-SIDE.
     *
     * The ROM's door is object type $7D, and this port's object dispatch sends
     * $7C-$7F to `default` -- their bank-0E handlers ($B720..$BD24) are not
     * lifted.  So the door object draws but never steps, LE55A never runs for
     * it, and $AD is never latched: walking into it cannot do anything.  Rather
     * than depend on an unlifted routine, the gauntlet keeps the door's
     * position here and tests it itself. */
    uint8_t  ga_door_x;
    uint8_t  ga_door_y;

    /* Port fields, NOT a lift: per-zone stand-ins, indexed by z2a (0-13).
     * All zero -- the stock game and every parity harness -- is the ROM.
     *
     * port_zone_bank[z]: the PRG bank zone z's stage data is read from.  0 =
     *   the ROM's own (z & 7); nonzero = a host virtual bank (MM2_VBANK_BASE
     *   and up) holding a converted stage.  Read only via mm2_zone_data_bank().
     * port_zone_mm1[z]: which Mega Man 1 stage zone z is standing in for
     *   (0 = none; 1-10 = Cut, Ice, Bomb, Fire, Elec, Guts, Wily 1-4), so the
     *   zone-keyed table reads can take that stage's values.
     *
     * A map rather than one "current" value because the ROM reads the new
     * zone's bank in the same frame it sets z2a (stage init): a value the host
     * updated per frame would be one zone stale exactly then.
     * See docs/MM1_PORT_PLAN.md. */
    uint8_t  port_zone_bank[14];
    uint8_t  port_zone_mm1[14];
    /* Port field, NOT a lift: start a stage at checkpoint (value - 1) instead
     * of the ROM's (0, or 3 for Wily).  0 = the ROM.  A debug entry point for
     * checking converted MM1 stages checkpoint by checkpoint (MM2_MM1_CHECKPOINT);
     * applied where L8091 sets $B0, so the checkpoint load (LC4CD) and the
     * teleport-in both take it exactly as they take a death respawn's. */
    uint8_t  port_start_checkpoint;
    /* Port fields, NOT a lift: Mega Man 1 audio inside MM1 stages.
     * port_zone_mm1_music[z]: MM1's stage music id for the stage zone z
     *   stands in for (read by the host from mm1.nes, $9394 bank 5).
     * port_audio_mm1: nonzero while the sound domain is MM1 -- the MM1 stage
     *   number (1-10).  Set where the stage music is pushed (L80AB), cleared
     *   on the way out (weapon get, game over, stage select).  Not keyed on
     *   the zone: stage select sets z2a before the boss intro plays its
     *   music, and weapon get overwrites z2a.  While set, LC051 translates
     *   every pushed id to its MM1 counterpart (mm2_track_queue_push_lc051),
     *   and the host runs the driver on MM1's bank and table layout. */
    uint8_t  port_zone_mm1_music[14];
    uint8_t  port_audio_mm1;
    /* Port fields, NOT a lift: MM1's weapons as port weapon ids 12-18 ($A9 =
     * MM1's zcurrent_weapon + 11; M5).  All zero in a stock run.
     *   port_wpn_owned    bit k: id 12+k owned
     *   port_wpn_energy   ids 12-18, 0..$1C (MM2's $9C.. covers only 1-11)
     *   port_mm1_cleared  $9A bits set by an MM1 boss standing in for the
     *                     zone: the stage counts as beaten, but the zone's MM2
     *                     weapon is not owned */
    uint8_t  port_wpn_owned;
    uint8_t  port_wpn_energy[7];
    uint8_t  port_mm1_cleared;
    uint8_t  port_freeze_b[16];      /* pool-B enemy frozen by MM1's Ice Slasher:
                                        frames left (M5) */
    Mm1ObjState mm1obj;              /* port: MM1 object runtime (see above) */

    uint8_t hc_speed_pct;
    uint8_t hc_accum;

    /* Quick Man's death beams are exempt from the world speed-up and get their
     * own, much smaller one.  At 40% the beams become unsurvivable: they are
     * instant-kill, they sweep a fixed corridor, and the gaps are tuned to the
     * player's exact run and slide speed -- which Hardcore does NOT change, so
     * speeding the beams alone removes the gap rather than tightening it.  A
     * cap of a few percent keeps them harder without making the corridor
     * geometrically impossible.
     *
     * Type $15 is the beam (type $14 is the emitter that spawns a row of them
     * and immediately deactivates; only Quick Man's stage, PRG bank 4, carries
     * any -- 10 emitters and nowhere else in the game).  The beams therefore
     * run their own accumulator and are SKIPPED by the world pass, rather than
     * sharing one cadence: two independent Bresenham counters stay exact, while
     * gating one off the other would drop a beam step on any frame the two did
     * not coincide. */
    uint8_t hc_beam_pct;
    uint8_t hc_beam_accum;
    /* Port field, NOT a lift: widescreen's WIDE SPAWN (docs/WIDESCREEN_PLAN.md
     * §5).  0 = the ROM.  Nonzero = the wing width in pixels: enemies spawn
     * and despawn that far outside the 256 window, and every X compare that
     * the ROM makes in 8 bits (it can, because nothing lives off-screen) is
     * made page-aware.  Every changed site reads it as `stock + wide`, so 0
     * is the ROM to the byte.  Latched by the host between stages. */
    uint8_t port_wide_spawn;

    /* Which objects the current L925B pass is for.  0 = a normal frame (no
     * filtering, the ROM path); 1 = the extra WORLD pass (skip beams);
     * 2 = the extra BEAM pass (beams only). */
    uint8_t hc_pass_filter;
    /* Extra world steps actually taken.  Exists so a gate can assert the
     * feature FIRED rather than assuming it did: a Hardcore run must end with
     * this nonzero and a parity run with it zero.  A mode whose effect is only
     * "things feel faster" is exactly the kind that passes every check while
     * doing nothing. */
    uint32_t hc_extra_steps;
    uint32_t hc_beam_steps;   /* same, for the beam pass */
    uint8_t obj_draw_0680[32];       /* $0680-$069F: per-slot animation frame counter (tick'd by LCC77) */
    uint8_t obj_anim_06a0[32];       /* $06A0-$06BF: per-slot animation sequence index (LCC77) */
    /* LC5A9: stage-death / transition state. */
    uint8_t z2a_zone;                /* $2A: stage zone index (compared to $0C for death check) */
    uint8_t z27_anim_phase;          /* $27: animation/phase byte used by L82AB */
    uint8_t z38_stage_variant;       /* $38: stage/subscene variant used by L9115 gate */
    uint8_t z2b_spawn_timer;         /* $2B: cleared to 0 on player-death */
    uint8_t zb0_room_index;          /* $B0: room type index (0 or 3); set by L8091 via (z2a & 8 ? 3 : 0) */
    uint8_t zbc_boss_flag;           /* $BC: $FF = boss still alive (blocks death sequence) */
    uint8_t zbd_transition;          /* $BD: stage-transition counter (inc'd by LC1F0) */
    uint8_t zad_pickup_latch;        /* $AD: special-object (type>=$76) latch set by LE55A/LE5CD; consumed by L82D5 dispatch (bank14 L8171/L8226) */
    uint8_t zba_warp_door;           /* $BA: gauntlet teleporter door# (1-8) the player stepped on; read by the L838B refight warp */
    uint8_t zle5ec_geom_slot;        /* ROM X-reg leaked from LE55A/LD332 into LE5EC geometry ($FF = use the enemy's own) */
    uint8_t obj_hp_0430[16];         /* $0430,x: per-slot hit points (LSR'd across all 16 on death) */
    /* LC1F0: stage-transition / weapon-unlock state. */
    uint8_t z2c_stage_clear;         /* $2C: set to 1 by LC1F0 all-bosses path (triggers LC10B) */
    uint8_t z9a_weapon_lo;           /* $9A: weapon unlock bitmask low byte (OR'd from LC279 table) */
    uint8_t z9b_weapon_hi;           /* $9B: weapon unlock bitmask high byte (OR'd from LC281 table) */
    /* LCC77: sprite/OAM state. */
    uint8_t oam_0200[256];           /* $0200-$02FF: OAM DMA buffer (64 sprites × 4 bytes Y/tile/attr/X) */
    uint8_t z06_oam_idx;             /* $06: OAM write cursor byte offset (0,4,8,...,252) */
    uint8_t z0c_sprite_lo;           /* $0C: OAM sprite window low bound (end of objects) */
    uint8_t z0d_sprite_hi;           /* $0D: OAM sprite window high bound (start of objects) */
    uint8_t za9_sub_weapon_slot;     /* $A9: sub-weapon energy bar slot index (0=none) */
    uint8_t zb3_stage_type;          /* $B3: stage type: $08/$0D=Wily (affects boss bar attr) */
    uint8_t zf9_player_blink;        /* $F9: player sprite suppress flag (nonzero=hide) */
    uint8_t z9b_energy_table[16];    /* ZP $9B-$AA: energy level bytes; z9b_energy_table[y] = ZP[$9B+y] */
    /* LC10B: boss-clear explosion sequence state. */
    uint8_t z36_seq_ctr;             /* $36: explosion/animation phase counter (0-$FF loop) */
    uint8_t z3d_load_anim;          /* $3D: stage-load animation accumulator (LD3A8: += table[z2c]; cleared when frame advances) */
    uint8_t z_lda51_fired_pose;      /* modeling: LDA51 set the shoot pose this frame (= ROM carry clear); read by the ladder/turn dispatch */
    uint8_t za8_boss_ctr;            /* $A8: all-bosses countdown; decremented each LC10B call */
    uint8_t za7_ending;              /* $A7: game-ending flag; set to 0 before L800C call */
    /* LF160: secondary object arrays (projectiles/particles); initialized by LD77C. */
    uint8_t obj_2_type_0410[16];     /* $0410: secondary object type (LD77C writes here) */
    uint8_t obj_2_x_page_0450[16];   /* $0450: secondary object X page */
    uint8_t obj_2_x_hi_0470[16];     /* $0470: secondary object X position hi */
    uint8_t obj_2_x_lo_0490[16];     /* $0490: secondary object X position lo fraction */
    uint8_t obj_2_y_hi_04b0[16];     /* $04B0: secondary object Y position hi */
    uint8_t obj_2_y_lo_04d0[16];     /* $04D0: secondary object Y position lo fraction */
    /* LCBA2: hitbox descriptor arrays.
     * Each slot s stores the collision box half-widths/heights for that object. */
    uint8_t obj_hitbox_mask_0610[16]; /* $0610,x: hitbox X-extent mask (AND'd with dx) */
    uint8_t obj_hitbox_x_ref_0630[16]; /* $0630,x: hitbox Y-extent mask (AND'd with dy) */
    uint8_t obj_hitbox_x_cmp_0650[16]; /* $0650,x: hitbox X-extent comparison value */
    uint8_t obj_hitbox_y_cmp_0670[16]; /* $0670,x: hitbox Y-extent comparison value */
    uint8_t obj_size_04f0[16];        /* $04F0,x: per-slot size/radius byte (returned by LCBA2) */
    /* L948D: per-slot object sub-state / countdown timer ($04E0,x). */
    uint8_t obj_state_04e0[16];       /* $04E0,x: object FSM sub-state / frame countdown */
    /* LCBA2 / LD332: per-object hitbox selector (ZP $55 = count, $56.. = table). */
    uint8_t z55_hitbox_count;         /* $55: number of hitbox entries for current object (LDY; DEY loop) */
    uint8_t z56_hitbox_table[16];     /* $56,y: candidate slot indices built by LCB8C (ROM stx $56,y) */
    /* LC051 / LD332: audio track queue at $0580[16], write index at ZP $66. */
    uint8_t audio_queue_0580[16];     /* $0580: audio track ID queue (up to 16 entries) */
    uint8_t z66_audio_idx;            /* $66: write index into audio_queue_0580 (wraps at 16) */
    /* L9220 / L8D0B: boss/special-object descriptor table at $05A0-$05A5.
     * [0-2]=$05A0-$05A2: presence/X-width counters (cleared to 0 by L9220).
     * [3-5]=$05A3-$05A5: Y half-heights for boss-segment scan (L8CF4). */
    uint8_t obj_boss_05a0[6];         /* $05A0-$05A5: boss segment presence[0-2] + Y-size[3-5] */
    /* LF02C / bank-14 handlers: combined Y-collision result written to ZP $00. */
    uint8_t z00_col_result;           /* $00: collision combined result (0=none) set by LF02C */
    uint8_t z01_hit_flag;             /* $01: enemy-vs-player contact hit-flag, set by LE55A */
    /* LF0CF: X-axis (horizontal wall) collision result written to ZP $03
     * (`sta $03` after the X-solidity lookup, before the X snap). Read by
     * stage-object handlers that distinguish a wall hit from a floor hit. */
    uint8_t z03_xcol_result;          /* $03: X-axis collision result (0=none) set by LF0CF */
    /* L964E / L95B5: per-slot kill markers in zero page and page-1 RAM. */
    uint8_t obj_00f0[16];             /* ZP $F0-$FF ($00F0,x): per-slot disable/kill marker */
    uint8_t obj_0100[16];             /* RAM $0100-$010F ($0100,y): per-slot page-1 scratch kill flag */
    /* L9562 / L9776: bankswitched PRG collision bank used by LCBC3 in bank-14 handlers.
     * Set before calling bank-14 handlers that invoke LCBC3 directly; NULL = returns 0. */
    const uint8_t *collision_bank_16k; /* pointer to 16 KB PRG collision bank data */
    /* Port: the converted MM1 stage bank, writable (M6: Guts blocks removed
     * by Super Arm / Thunder Beam edit it in place).  NULL: none. */
    uint8_t *port_mm1_bank_rw;
    /* Its length.  The same (zone&7) bank is what the pause menu's exit
     * box-erase reads (L92D3 via LC96B), and the gauntlet's boss-room loops
     * have no zone-bank argument of their own to hand it. */
    size_t         collision_bank_len;
    uint8_t  port_mm1_push;          /* an MM1 current carries Mega Man next frame
                                        (Wily 3's flood, M8; MM1's
                                        zcurrent_foot_holder_flag); 0 in stock */
    uint8_t  port_mm1_push_dir, port_mm1_push_lo, port_mm1_push_hi;
    uint8_t  port_mm1_teleport;      /* MM1's teleporter ($43, Wily 4; M8): 1 =
                                        touched, 2 = scrolling up out of page
                                        port_mm1_tp_page; 0 in stock runs     */
    uint8_t  port_mm1_tp_page;
    uint8_t  port_mm1_water;         /* MM1 water touched: Mega Man runs 3 frames
                                        of 4 (M7, Ice); 0 in stock runs        */
    uint8_t  port_mm1_nohit;         /* debug (MM2_MM1_NOHIT, tools/mm1_farmcheck.py):
                                        MM1 enemies' contact and shots do not
                                        hurt Mega Man; 0 in every real run      */
    /* L998D ($998D): sprite-data writer — fills 4 sprite component arrays at $035F/$037F/$038F/$039F. */
    uint8_t spr_y_035f[3];            /* $035F-$0361: sprite Y for 3 multi-sprite sub-slots */
    uint8_t obj_pattern_0376[16];     /* $0376-$0385: pattern fanout bank A (L9115) */
    uint8_t obj_pattern_0386[16];     /* $0386-$0395: pattern fanout bank B (L9115) */
    uint8_t obj_pattern_0396[16];     /* $0396-$03A5: pattern fanout bank C (L9115) */
    uint8_t obj_pattern_03a6[16];     /* $03A6-$03B5: pattern fanout bank D (L9115) */
    uint8_t spr_tile_037f[3];         /* $037F-$0381: sprite tile IDs */
    uint8_t spr_attr_038f[3];         /* $038F-$0391: sprite attributes */
    uint8_t spr_x_039f[3];            /* $039F-$03A1: sprite X positions */
    uint8_t spr_pal_03af[3];          /* $03AF-$03B1: sprite palette/attr group 5 (L8481) */
    uint8_t z0354_scroll_tmp0;        /* $0354: scroll temp byte (cleared by L847E) */
    uint8_t z0355_scroll_tmp1;        /* $0355: scroll temp byte (cleared by L847E) */
    uint8_t obj_pattern_0356[32];     /* $0356-$0375: pattern buffer (L829E copies 32 bytes; LA577 uses first 12) */
    uint8_t zcb_anim_phase;           /* $CB: boss animation phase toggle (0/1); read by LA929/LE97F/LF25A */
    uint8_t zb2_step_timer;           /* $B2: boss step countdown timer; decremented by L9CD8 */
    /* LA59D/LE5EC: per-slot hitbox type for secondary-object contact scan. */
    uint8_t obj_hitbox_type_0590[16]; /* $0590,x: hitbox type index (0-4) → base offset = type*32; LA59D/LE5EC */
    /* LA59D: boss hit-state shared across LA59D → LA146 → callers (models ZP $02/$B4). */
    uint8_t z02_boss_hit;             /* $02: boss-contact hit indicator (0=no hit, 1=new hit; set by LA59D attack handler) */
    uint8_t zb4_boss_hit_timer;       /* $B4: boss hit-in-progress guard (0=idle; LA59D sets 0 on miss, dispatch sets >0) */
    /* Boss arena scroll camera state ($14-$1E) — used by L8DF5/L8E65/L8EDD/L8F39. */
    uint8_t z14_arena_left_bound;    /* $14: left boundary (scroll X hi floor) for L8E65 */
    uint8_t z15_arena_right_bound;   /* $15: right boundary (scroll X hi ceiling) for L8DF5 */
    uint8_t z16_tile_ptr_lo;         /* $16: right-column nametable tile pointer lo */
    uint8_t z17_tile_ptr_hi;         /* $17: right-column nametable tile pointer hi */
    uint8_t z18_tile_ptr2_lo;        /* $18: left-column nametable tile pointer lo */
    uint8_t z19_tile_ptr2_hi;        /* $19: left-column nametable tile pointer hi */
    uint8_t z1a_tile_col;            /* $1A: nametable tile-column counter (0–$3F, mod 64) */
    uint8_t z1b_stream_slot;         /* $1B: DEPRECATED alias. The live LC96B/LD11B stream
                                      *      count lives in MM2ResetNmiState.z1b_screen_update_count
                                      *      (the byte the NMI screen-update reads). Kept for ABI. */
    uint8_t z1e_scroll_acc;          /* $1E: scroll accumulator; reset to 0 at boundary */
    /* Boss arena battle ZP bytes ($23/$32-$42) — used by L880D/L8922/L8B83/L8C6A/L8CF4. */
    uint8_t z23_joy1;                /* $23: joypad-1 live byte (up/down bits 7:6 used by L880D) */
    uint8_t z25_joy1_prev;           /* $25: previous-frame joypad-1 (LC07F: sta $25 before frame wait); read by L866D scroll-dir gate; feeds new-press calc ($27) */
    uint8_t zab_charge_ctr;          /* $AB: sub-weapon charge/hold counter (LDA51/LDB39, capped $0B); reset to 0 by L86BC ladder + L879B turn */
    uint8_t zac_rapid_ctr;           /* $AC: sub-weapon rapid-fire/spread divider (LDB0A/LDB3B/LDB9F); every Nth shot deducts one energy unit */
    uint8_t z32_col0;                /* $32: collision result slot 0 (L8A20/L8A84/L8C6A output) */
    uint8_t z33_col1;                /* $33: collision result slot 1 */
    uint8_t z34_col2;                /* $34: collision result slot 2 (L8A20 probe 2) */
    uint8_t z35_hit_flag;            /* $35: horizontal hit accumulator (L8C6A/L8A84 output) */
    uint8_t z37_boss_dir;            /* $37: boss direction byte (0=right,1=left,2=up,3=ceiling) */
    uint8_t z39_floor_ctr;           /* $39: floor-contact counter (L8A84) */
    uint8_t z3b_phy_lo;              /* $3B: physics decel lo from L8A73 table (L8A84) */
    uint8_t z3c_phy_hi;              /* $3C: physics decel hi from L8A71 table (L8A84) */
    uint8_t z3e_dist_lo;             /* $3E: boss X distance / boundary accumulator lo (L880D); also stage-intro ctr lo cleared by LC7B5 */
    uint8_t z3f_dist_hi;             /* $3F: boss X distance / boundary accumulator hi (L880D); also stage-intro ctr hi cleared by LC7B5 */
    uint8_t z42_facing_latch;        /* $42: facing direction latch — bit6 mirrors obj_flags[0] bit6; also scroll-lock byte set to $40 by LC7B5 */
    uint8_t z45_dir_toggle_a;        /* $45: direction-toggle A — set to $40 by L80AB init, toggled by boss scroll logic */
    uint8_t z46_dir_toggle_b;        /* $46: direction-toggle B — cleared by L80AB init; XOR'd by L82AB scroll toggle */

    /* ── Bank 0C: audio engine RAM ─────────────────────────────────────────── */
    /* aaudio_ram at $0500-$05FF: 4 audio channels × $1F bytes each.
     * Accessed via zaudio_ram_ptr_lo_ec ($EC) as base offset.
     * Offsets $7C-$7D within array = amodulation_pointers ($057C-$057D):
     *   16-bit ROM address of current modulation table. */
    uint8_t audio_ram_0500[256];     /* $0500-$05FF: per-channel audio state     */

    /* Bank 0C audio engine ZP variables ($E0-$EF).
     * Note: $F0-$F5 are shared with obj_00f0[0..5] (same physical ZP RAM). */
    uint8_t zaudio_header_e0;        /* $E0: zaudio_header  — channel mix header  */
    uint8_t zsfx_channel_e1;         /* $E1: zsfx_channel   — SFX channel bitmask */
    uint8_t ztrack_ptr_lo_e2;        /* $E2: ztrack_pointers lo                   */
    uint8_t ztrack_ptr_hi_e3;        /* $E3: ztrack_pointers hi                   */
    uint8_t zplayback_flag_e4;       /* $E4: zplayback_flag — 1=loading, 0=running */
    uint8_t zaudio_e5;               /* $E5: zaudio_E5      — loop counter scratch */
    uint8_t zsfx_apu_reg_e6;         /* $E6: zsfx_apu_register_index              */
    uint8_t zmusic_multispeed_e7;    /* $E7: zmusic_playmultispeed                */
    uint8_t zfade_rate_e8;           /* $E8: zfade_in_out_rate (bit7=direction)   */
    uint8_t zfade_level_e9;          /* $E9: zfade_in_out_level 0..15             */
    uint8_t zaudio_frame_ea;         /* $EA: zaudio_frame   — frame counter       */
    uint8_t zmusic_apu_reg_eb;       /* $EB: zmusic_apu_register_index            */
    uint8_t zaudio_ram_ptr_lo_ec;    /* $EC: zaudio_ram_pointers lo (channel base) */
    uint8_t zaudio_ram_ptr_hi_ed;    /* $ED: zaudio_ram_pointers hi (always $05)  */
    uint8_t zmusic_channel_ee;       /* $EE: zmusic_channel — channel counter 4→0 */
    uint8_t zundo_sfx_channel_ef;    /* $EF: zundo_sfx_channel bitmask            */
    /* obj_00f0[0]=$F0=sfx_ptr_lo, [1]=$F1=sfx_ptr_hi, [2]=$F2=sfx_frame,
     * [3]=$F3=sfx_loop, [4]=$F4=zaudio_F4, [5]=$F5=zaudio_F5 (dual-use). */
    /* APU register writes emitted by the audio engine during this frame's NMI.
     * The ROM's engine stores straight to $4000-$4017; the port records them
     * here instead and the host drains the queue once per frame -- that keeps
     * the engine free of host plumbing, lets tests assert on exact register
     * traffic, and gives the audio lift the same ground-truth gate the graphics
     * work has (diff against tools/probe_apu.lua with tools/compare_apu.py).
     * A frame that somehow overruns the queue drops the excess and counts it in
     * apu_write_overflow rather than corrupting memory. */
    uint16_t apu_write_addr[128];
    uint8_t  apu_write_val[128];
    uint8_t  apu_write_count;
    uint8_t  apu_write_overflow;

    /* Host-only observability (not a ROM cell): the resolved LCC77 metasprite
     * shape id last emitted for the player (slot 0). Written in the sprite draw,
     * never read by game logic; used by the SDL pose-capture tool. */
    uint8_t player_shape_lcc77;

    /* ── Host-only: sprite-limit removal ──────────────────────────────────
     * None of these are ROM cells.  The NES has 256 bytes of OAM = 64 hardware
     * sprites, and LCC77 stops emitting the moment its $06 cursor wraps past
     * the end; the scan ORDER alternates by NMI frame parity (even: objects
     * then bars; odd: bars then objects, and both object halves reversed) so
     * that a DIFFERENT set of objects loses the budget each frame.  That is
     * what the flicker is -- deliberate rotation of who gets dropped, chosen
     * over having the same sprites vanish outright.
     *
     * With spr_nolimit set, the scan does not stop at the budget: it switches
     * to the spill buffer below and keeps going, and the renderer draws those
     * sprites after the 64 real ones.  The continuation is deliberately
     * SIDE-EFFECT FREE -- it peeks animation shapes instead of ticking them,
     * charges no lag cycles, and skips the slot-0/slot-1 counter decrements --
     * so the toggle cannot change game state or frame pacing.  It is purely
     * additive: every byte of oam_0200, every ROM cell and the lag accumulator
     * come out identical to a run with the toggle off.
     *
     * (The port's software renderer already has no 8-sprites-per-scanline
     * limit, so the OAM budget is the only sprite dropout left to remove.) */
    uint8_t  spr_nolimit;        /* toggle; 0 = hardware-accurate 64 sprites.
                                  * The CORE default stays 0 (a zeroed struct is
                                  * the hardware), so every parity harness and
                                  * test is faithful unless it opts in; it is the
                                  * SDL app that turns this on by default for
                                  * players.  See mm2_settings_defaults. */
    uint8_t  spr_spill;          /* internal: emit is writing oam_extra now */
    uint16_t oam_extra_len;      /* bytes used in oam_extra (multiple of 4) */
    uint8_t  oam_extra[MM2_OAM_EXTRA_BYTES];
} MM2FrameState;

/* Host virtual PRG banks start here: 0-15 are mm2.nes, 16+ are the host's
 * (MM1's banks, converted MM1 stages).  Zone ids are 0-13, so a bank number at
 * or above this can never be confused with a zone. */
#define MM2_VBANK_BASE 16u

/* Port: give the MM1 object runtime the player's mm1.nes PRG (8 x 16 KB), the
 * source of every MM1 enemy table it reads.  NULL (the default) disables it. */
void mm1_objects_bind_rom(const uint8_t *mm1_prg);

/* Test entry points for tools/mm1_obj_replay: reset the MM1 runtime for the
 * current zone and checkpoint; run one MM1 stage-loop pass with MM1's own
 * zrandom (run_objects 0 = the world is frozen: spawn and animate only). */
void mm1_objects_replay_reset(MM2FrameState *frame);
void mm1_objects_replay_start_page(MM2FrameState *frame, uint8_t page);
void mm1_objects_replay_event(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              char kind, uint8_t zrandom,   /* 'S' 'R' 'F' 'C' 'D' 'U' */
                              int hit_mask);   /* 'R': MM1's weapon hits, -1 = none given;
                                                  'D': the ROM's OAM index at slot $10 */
/* The boss's pass (_run_bosses_ai) as the ROM ran it: Mega Man's pointer, the
 * held and newly pressed pad ($14, $18), Guts Man's stomp timer ($47, run
 * by MM1's NMI), the boss phase before the call and
 * the door timer (a spawn at phase 2 with the timer out). */
void mm1_objects_replay_boss(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t zrandom, uint8_t mega_ptr, uint8_t pad, uint8_t press, uint8_t stomp,
                             uint8_t rom_bp, uint8_t rom_timer);
/* The Wily Machine's kill, at the ROM's _clear_timer S (no R that frame):
 * the buster's hit (buster = 1) or the port's own MM1 weapon collision;
 * then its _boss_death a frame at a time: 1 if the sequence took the frame
 * (call at the frame's first event; its S and R are the sequence's). */
void mm1_objects_replay_kill(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t zrandom,
                             int buster);
int mm1_objects_replay_seq(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t zrandom);
/* For the next replay event: boss_hit = 1 if MM1's weapons hit the boss this
 * pass (R); oam_at1 = the ROM's OAM index at slot 1 (D; -1 = never reached). */
void mm1_objects_replay_hints(int boss_hit, int oam_at1);
/* Mega Man's MM1 weapon ($A9 = 12..18), as the ROM ran it: a B press
 * (_use_weapons, with the weapon's energy then) and each pass's
 * _run_weapons_trajectory, with Mega Man's MM1 flag, pose pointer and held
 * pad at that moment. */
void mm1_objects_replay_use(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t mflag,
                            uint8_t mptr, uint8_t pad, uint8_t energy);
void mm1_objects_replay_trajectory(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t mflag,
                                   uint8_t mptr, uint8_t pad);

/* Port: Mega Man's palette row ($0366[1..3]) for weapon a9 -- MM2's LD2ED for
 * 0-11, MM1's weapon_palette for the MM1 weapons (12-18). */
void mm2_weapon_palette_row(uint8_t a9, uint8_t out[4]);

/* Port: the energy byte of weapon a9 -- MM2's $9C.. for 1-11, the port's
 * own for the MM1 weapons (12-18) -- or NULL (the buster, or out of range). */
static inline uint8_t *mm2_wpn_energy(MM2FrameState *frame, uint8_t a9)
{
    if (a9 >= 12u && a9 <= 18u) { return &frame->port_wpn_energy[a9 - 12u]; }
    if (a9 >= 1u && a9 <= 11u) { return &frame->z9b_energy_table[a9]; }
    return NULL;
}

/* The PRG bank holding the current zone's stage data.  The ROM bankswitches
 * to (z2a & 7) for this at six sites; the port routes all of them through here
 * so a converted Mega Man 1 stage can stand in for the zone (port_zone_bank).
 * An all-zero map -- the stock game -- is exactly the ROM's choice. */
static inline uint8_t mm2_zone_data_bank(const MM2FrameState *frame)
{
    uint8_t z = frame->z2a_zone;
    if (z < (uint8_t)sizeof frame->port_zone_bank && frame->port_zone_bank[z] != 0u) {
        return frame->port_zone_bank[z];
    }
    return (uint8_t)(z & 0x07u);
}

/* Which MM1 stage the current zone stands in for (0 = none). */
static inline uint8_t mm2_zone_mm1_stage(const MM2FrameState *frame)
{
    uint8_t z = frame->z2a_zone;
    return (z < (uint8_t)sizeof frame->port_zone_mm1) ? frame->port_zone_mm1[z] : 0u;
}

/* Callback type for LDCF1 complex objects (still a stub; LEEEF is now inline). */
typedef void (*MM2ObjectComplexFn)(void *user, uint8_t slot);

/* Callbacks for subroutines called by LC352/LC819/LC5A9 that are not yet fully lifted.
 * All are optional (NULL = skip); callers stub them until the routines are decompiled. */
typedef struct MM2GameFrameCallbacks MM2GameFrameCallbacks;
typedef void (*MM2FrameScrollFn)    (MM2FrameState *, MM2ResetNmiState *, void *);
typedef void (*MM2FrameStageFn)     (MM2FrameState *, MM2ResetNmiState *, void *);
typedef void (*MM2FrameObjectFn)    (MM2FrameState *, MM2ResetNmiState *, void *);
typedef void (*MM2FrameSpriteFn)    (MM2FrameState *, MM2ResetNmiState *, void *);
typedef void (*MM2FrameInitFn)      (MM2FrameState *, MM2ResetNmiState *, void *);
typedef void (*MM2ZoneUpdateFn)     (MM2FrameState *, MM2ResetNmiState *, void *);
/* L84EE: per-iteration stage-load init (LC819). phase = frame->z2c_stage_clear (0-$0B+).
 * Called every LC819 loop iteration when nmi->zaa & 4 == 0.
 * Handler should read/write z2c_stage_clear to advance stage-load phase. */
typedef void (*MM2StageLoadFn)      (MM2FrameState *, MM2ResetNmiState *, uint8_t phase, void *);
/* LC1F0 transition needs nmi_io + cbs because it calls LC819 internally. */
typedef void (*MM2StageTransitionFn)(MM2FrameState *, MM2ResetNmiState *,
                                     const MM2ResetNmiIO *, const MM2GameFrameCallbacks *, void *);
/* Simple stub callbacks for bankswitched routines called from LC1F0 / LC10B stage-exit paths. */
typedef void (*MM2SimpleFn)         (MM2FrameState *, MM2ResetNmiState *, void *);
/* LC10B: audio track queue push (Home_TrackQueuePush). track=$41=boss-clear, $FF=end-marker. */
typedef void (*MM2AudioPushFn)      (MM2FrameState *, MM2ResetNmiState *, uint8_t track, void *);
/* LC10B: zone-bank $BB07 table lookup → $B0 room index. Returns room index (0-4). */
typedef uint8_t (*MM2RoomAssignFn)  (MM2FrameState *, MM2ResetNmiState *, void *);
/* LC10B: L800C game-ending sequence. Returns $FD value: 0→L8088 path, nonzero→L8072 path. */
typedef uint8_t (*MM2GameEndingFn)  (MM2FrameState *, MM2ResetNmiState *, void *);

/* L925B: per-slot object-type handler, normal dispatch (L92F0/L9370 table).
 * slot = secondary slot index 0-15 (6502 X-$10). z2d/z2e/z2f_lock set before call. */
typedef void (*MM2ObjectHandlerFn)    (MM2FrameState *, MM2ResetNmiState *, uint8_t slot, void *);
/* L925B: boss-mode per-slot handler (L93F0[type] != 0 path, fixed-bank boss routines).
 * slot = secondary slot index 0-15. boss_variant = L93F0[type] (1-8). */
typedef void (*MM2ObjectBossHandlerFn)(MM2FrameState *, MM2ResetNmiState *, uint8_t slot, uint8_t boss_variant, void *);
/* LD11B: bank-$0D helper used by LA53C (argument passed in A). */
typedef void (*MM2Ld11bFn)(MM2FrameState *, MM2ResetNmiState *, uint8_t a_value, void *);
/* LA59D: boss-type attack dispatch.
 * Called when LA59D detects a secondary-slot collision against the boss.
 * cbs    — full callback table (needed to call audio_track_push etc. from handler).
 * boss_type — index into LA930/LA939 dispatch table (= frame->za9_sub_weapon_slot).
 * hit_slot  — secondary object slot index (x register in ROM) that hit the boss.
 * Returns false (C=0) → LA146 calls LA14F (boss move).
 *         true  (C=1) → LA146 increments z05aa_obj_dead and returns. */
typedef bool (*MM2BossAttackFn)(MM2FrameState *, MM2ResetNmiState *,
                                 const struct MM2GameFrameCallbacks *,
                                 uint8_t boss_type, uint8_t hit_slot, void *);
/* Generic no-arg step callback for tiny bank-$0D wrapper loops. */
typedef void (*MM2StepFn)(void *);
/* Generic one-byte-argument step callback for tiny wrappers (e.g., LC051 track). */
typedef void (*MM2StepValueFn)(void *user, uint8_t value);

struct MM2GameFrameCallbacks {
    MM2FrameScrollFn         scroll_update_ld658;   /* LD658: scroll/viewport update */
    MM2ObjectHandlerFn       obj_update_handler;    /* L925B normal: per-slot handler (all types, modes $AA==0/4) */
    MM2ObjectBossHandlerFn   obj_boss_handler;      /* L925B boss: per-slot handler ($AA!=0/4, L93F0[type]!=0) */
    MM2StageLoadFn           stage_load_handler;    /* L84EE: stage-load phase handler (LC819 only, phase=z2c) */
    MM2ZoneUpdateFn      zone_update_l8003;      /* L8003: bankswitched zone update (LC5A9) */
    MM2SimpleFn          weapon_unlock_l8012;    /* L8012 (bank $0D): weapon save/unlock (LC1F0) */
    MM2SimpleFn          stage_clear_l8076;      /* L8076 (bank $0D): stage-clear summary (LC1F0) */
    MM2SimpleFn          stage_select_l8079;     /* L8079 (bank $0D): stage-select / next stage (LC1F0) */
    /* NOT A LIFT -- a port hook with no ROM counterpart.  Called in
     * mm2_reset_l8000 AFTER the $9A zone dispatch and BEFORE L8079, which is
     * the only seam where a port mode can choose the zone for itself.
     *
     * Boss Gauntlet needs it because the two existing branches are both wrong
     * for it: $9A != $FF runs the boss-select SCREEN (a menu the gauntlet must
     * not show), and $9A == $FF forces zone 8 and the Wily castle.  The
     * gauntlet sets $9A = $FF to suppress the screen, then overrides the zone
     * here.  NULL (every parity harness and the stock game) is a no-op. */
    MM2SimpleFn          stage_zone_override;
    /* NOT A LIFT -- a port hook.  When non-NULL, it REPLACES the $7D return
     * warp (L8423) for Boss Gauntlet: the ROM's door fades out and shifts one
     * screen LEFT back to the eight-door hub, but the gauntlet has no hub in
     * its flow -- the door out of a boss room leads straight to the NEXT boss
     * room.  Substituting the whole warp rather than patching its tail keeps it
     * to a single fade; letting L8423 run and then re-warping would fade twice.
     * NULL (the stock game and every parity harness) keeps the ROM's return. */
    MM2SimpleFn          ga_chain_next_arena;
    /* NOT A LIFT -- a port hook, called from LC5A9's boss-death path just after
     * the $7D exit door is spawned.  Lets a mode drop a real collectable into
     * the room the player is still standing in.  NULL for the stock game. */
    MM2SimpleFn          ga_boss_defeated;
    /* NOT A LIFT -- a diagnostic hook so the host can dump CHR at a point both
     * a ROM walk-in and a gauntlet warp reach identically.  NULL normally. */
    MM2SimpleFn          ga_chr_dump;
    /* NOT A LIFT -- a port hook called from the forced boss-room dispatch, after
     * L80AB's VRAM init, so a mode can restore the sprite CHR the ROM would
     * have accumulated by walking in.  NULL for the stock game. */
    MM2SimpleFn          ga_load_sprite_chr;
    /* NOT A LIFT -- restores only the SPRITE palette rows after a boss-death
     * fade, leaving the faded BG palette (which is what hides the dead boss). */
    MM2SimpleFn          ga_restore_sprite_pal;
    MM2SimpleFn          title_return_l800f;     /* L800F (bank $0D): title-screen return (LC1F0) */
    MM2SimpleFn          game_reset_lf2d1;       /* LF2D1: game reset entry (LC1F0) */
    MM2AudioPushFn       audio_track_push;       /* Home_TrackQueuePush: music queue push (LC10B) */
    MM2RoomAssignFn      room_assign_bb07;       /* LC1A2: zone-bank $BB07 room-table lookup → $B0 (LC10B) */
    MM2GameEndingFn      game_ending_l800c;      /* L800C (bank $0D): game ending sequence (LC10B) */
    MM2SimpleFn          game_cont_l8088;        /* L8088: post-ending continue path (LC10B, $FD==0) */
    MM2SimpleFn          game_alt_l8072;         /* L8072: post-ending alternate path (LC10B, $FD!=0) */
    MM2SimpleFn          more_bosses_l80ab;      /* L80AB: more bosses remain (LC10B, $A8 > 0 after dec) */
    MM2BossAttackFn      boss_attack_la59d;      /* LA59D: boss-type attack dispatch (bank 0B, LA930/LA939 table) */
    /* The L8079 password/all-cleared entry (z2a>=8) blocks the ROM's main loop
     * for FIVE frames with $1C frozen -- probe_lag reads wilyStages f1168..
     * f1172 as `passes=0` -- but only the first FOUR are blanked: LA51D runs
     * on f1171 ($A523/$A529).  The C does the CHR/nametable work instantly, so
     * the host synthesizes those frames through three hooks, in ROM order:
     *
     *   wily_intro_hold       before mm2_boss_intro_l9678: the four BLANKED
     *                         frames (f1168..f1171).
     *   wily_intro_hold_post  at $96DC, right after the $12 music push: drain
     *                         the push only.  It is the resume NMI that plays
     *                         it, so the host must hand it to pending here
     *                         rather than let the resume present defer it.
     *   wily_intro_sync_hold  inside the $9715 fly-in loop, immediately BEFORE
     *                         its first LC0AB: the fifth frozen frame, which
     *                         RENDERS.  The ROM's wait *is* that LC0AB, and
     *                         taking the frame on the near side of it both
     *                         carries iteration 1's $0460 and lets the hold
     *                         consume the lag schedule's entry for that frame
     *                         -- on the far side, present_cb injects a whole
     *                         extra frame on top of it.
     *
     * The fifth frame sits there because L9678 runs the push, LA51D, the
     * $96E2..$9712 object init AND fly-in iteration 1 in one logic pass (no
     * frame sync anywhere between $96DC and $974F); that pass overruns, so
     * iteration 1's LC0AB waits it out.  Synthesizing it any earlier leaves
     * the port blanked, or the boss unplaced, for a frame the ROM has already
     * drawn.  All three are NULL in tests/tools (no host frame pump). */
    MM2SimpleFn          wily_intro_hold;
    MM2SimpleFn          wily_intro_hold_post;
    MM2SimpleFn          wily_intro_sync_hold;
    /* ending_credits_chr: host hook invoked mid-ending (LB6F1) at the ROM's
     * post-seasons `lda #$05 / jsr LC644` — uploads the credit-font CHR into
     * the host CHR-RAM (the core driver has no chr_out channel).  NULL in
     * tests/tools (credit text stays blank there). */
    MM2SimpleFn          ending_credits_chr;
    /* nmi_io: I/O bundle reachable by fixed-bank routines that receive cbs but
     * not nmi_io (e.g. mm2_hazard_check_le55a's LC10B player-death path).
     * Host populates this at cbs-build time; NULL in unit tests. */
    const MM2ResetNmiIO *nmi_io;
    /* bank0a_window: 16KB bank $0A ROM window ($8000 base) holding the LCE69
     * metasprite shape/offset pointer tables (L8000/$8200/$8100/$8300/$8400/
     * $8500/$8600) and the shape+offset data they reference.  Host populates
     * this at cbs-build time; NULL disables sprite emit (traces/unit tests). */
    const uint8_t       *bank0a_window;
    size_t               bank0a_len;
    /* bank00_window / bank05_window: 16KB PRG bank $00 and $05 ROM windows
     * ($8000 base) used by the pause/weapon-select menu (L90EC).  Its LC760
     * CHR-RAM tile-upload bankswitches to bank $00 (menu box/text tiles) or
     * bank $05 (weapon-select sprite tiles) before copying.  Host populates
     * these at cbs-build time; NULL disables the upload (traces/unit tests). */
    const uint8_t       *bank00_window;
    size_t               bank00_len;
    const uint8_t       *bank05_window;
    size_t               bank05_len;
    /* port_weapon_window: the port weapon bank (mm1_convert.h
     * mm1_build_weapon_bank) -- the MM1 weapons' sprite pages and the third
     * menu page's glyphs.  NULL without mm1.nes (and in traces/tests). */
    const uint8_t       *port_weapon_window;
    size_t               port_weapon_len;
    /* port_mm1_next_stage: after an MM1 Wily boss (Wily 1-3, M8), load the
     * next Wily stage into the zone's bank (MM1 runs them back to back:
     * _stage_clear -> stage + 1 -> _stage_start).  Returns 1 if it did, and
     * LC1F0 then starts that stage at once; 2 after Wily 4 (MM1 complete:
     * MM2's ending plays).  NULL: no chain (and stock). */
    MM2RoomAssignFn      port_mm1_next_stage;
    /* chr_read_byte / chr_read_user: ROM read callback used by LCB0C
     * (mm2_stream_step_lcb0c) to stream per-room enemy CHR from the correct PRG
     * bank ($B461[x2]) as the player crosses screen boundaries.  Host populates
     * these at cbs-build time; NULL falls back to the legacy fixed-bank read
     * (deterministic traces / unit tests). */
    MM2StageInitReadByteFn chr_read_byte;
    void                *chr_read_user;
    void *user;
};

/* Bind this translation unit's engine parameter tables -- animation pointers,
 * weapon damage, object dimensions, palettes, spawn data -- to `pack`.
 *
 * Process-wide, not per frame state: these tables were file-scope constants
 * before they moved into the pack, and every host here runs one pack.  A test
 * or tool that builds an MM2FrameState by hand rather than through
 * mm2_frame_init must call this first, or every table reads as zeros.
 * mm2_frame_init calls it for you. */
void mm2_frame_bind_assets(const struct MM2AssetPack *pack);

/* Initialise frame state.  `assets` supplies the metatile collision tables and
 * binds the engine tables (see above); it may be NULL, in which case the
 * collision tables stay unset and every engine table reads as zeros. */
void mm2_frame_init(MM2FrameState *state, const struct MM2AssetPack *assets);
void mm2_frame_set_stage_id(MM2FrameState *state, uint8_t stage_id);
void mm2_frame_select_stage_metatile_solidity(MM2FrameState *state, uint8_t stage_id);
void mm2_frame_set_metatile_class_table(MM2FrameState *state, const uint8_t *table, size_t table_len);
void mm2_frame_select_stage_metatile_class(MM2FrameState *state, uint8_t stage_id);
void mm2_frame_set_metatile_solidity(MM2FrameState *state, const uint8_t *table, size_t table_len);
void mm2_frame_load_collision_from_stream(MM2FrameState *state, const uint8_t *stream, size_t stream_len);
void mm2_frame_step(
    MM2FrameState *state,
    const MM2ResetNmiState *nmi,
    const MM2FrameInput *input
);

/* LEEEF ($EEEF): advance one simple-object slot — update position, apply gravity,
 * check screen bounds, deactivate if out of bounds.
 * ROM: called from LDCD0 for each active simple slot (bit1 of $0420 clear).
 * Returns true if the slot was deactivated (carry set), false if still alive (carry clear). */
bool mm2_object_step_leeef(MM2FrameState *state, uint8_t slot);

/* LE55A ($E55A, fixed bank): hazard proximity/damage check (real body).
 * Tests player contact with object `slot`; deactivates special objects
 * (type>=$76, latched via $AD) or subtracts LED5C[type] from player HP,
 * running the death sequence (LC10B) on HP==0 or knockback (LD332) otherwise.
 * The LC10B death path is reached via cbs->nmi_io (host-populated). */
void mm2_hazard_check_le55a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LE5EC ($E5EC, fixed bank): wall/platform collision check (stub).
 * Returns 0 if no collision, non-zero if colliding.  Callback. */
uint8_t mm2_wall_check_le5ec(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LEEBA ($EEBA): object step with collision — hazard + wall checks, then LEEEF velocity step.
 * ROM: $4E=0 → LEEBC: check obj_flags & 3:
 *   bit 0 → jsr LE55A (mm2_hazard_check_le55a; may trigger LC10B internally)
 *   bit 1 → jsr LE5EC (wall_check_le5ec callback; carry set → kill path):
 *             jsr LF25A; type→6; flags→$80; draw→0; anim→0; jmp LEF8F (sec; rts)
 *   no kill → fall into LEEEF (velocity integration + screen cull).
 * Returns true if killed/deactivated, false if still alive. */
bool mm2_object_step_leeba(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LEFB3 ($EFB3): stationary-object step with collision — same LE55A/LE5EC checks,
 * but no velocity integration; instead checks z2f_lock to cull off-screen objects.
 * ROM: $4E=0 → LEFB5: check obj_flags & 3 (same LE55A/LE5EC/kill as LEEBA);
 *   no kill → LEFE8: lda $2F; bne LEF8C (deactivate: lsr flags, sec rts);
 *             else clc; rts (alive).
 * Returns true if killed/deactivated, false if still alive. */
bool mm2_object_step_lefb3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LDCD0 ($DCD0): for each active object slot (15 down to 2), compute screen X
 * relative to scroll ($06E0,x = $0460,x - $1F), then call mm2_object_step_leeef
 * for simple objects or complex_fn for complex objects (bit1 of $0420,x set).
 * ROM: ldx #$0F; loop: if $0420,x bit7 clear → skip; bit1 set → complex_fn;
 *      else screen_x=$0460,x-$1F, store $06E0,x, jsr LEEEF. dex; cpx #$01; bne. */
void mm2_object_screen_x_ldcd0(
    MM2FrameState *state,
    MM2ObjectComplexFn complex_fn,
    void *user
);

/* LC352 ($C352): one game frame — object dispatch, scroll, stage, sprite draw,
 * frame-rate pacing, and NMI sync.
 * ROM: bankswitch $0E → clear $0680 → $4B=1 → LDCD0 → LD658 → LC5A9 → L925B
 *      → LCC77 → [LC0D7 if pacing] → LC07F.
 * Unknown subroutines are provided as callbacks (NULL = skip). */
void mm2_game_frame_lc352(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* B1 lag-cost accounting: read the accumulated 6502-cycle estimate for the
 * current logic pass (reset at each LC352 entry).  Used for the lag decision
 * and for calibration against measured logic_duration. */
uint32_t mm2_lag_cyc_get(void);

/* Tape frame number, set by the host; read by core-side debug diagnostics. */
extern unsigned long g_mm2_dbg_frame;
void mm2_lag_cyc_reset(void);

/* LC819 ($C819): stage-load frame loop — repeats the LC352 body until $B1 >= 2.
 * ROM: clear $23/$27 → L84EE → LDCD0 → LD658 → LC5A9 → L925B → LCC77
 *      → [LC0D7 if pacing] → LC07F → lda $B1 / cmp #$02 / bcc loop.
 * Joy inputs are zeroed each iteration; loop exits when nmi->zb1_stage >= 2. */
void mm2_game_frame_loop_lc819(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LC5A9 ($C5A9): stage-death / transition handler.
 * ROM: skip if $B1==0 or $05AA==0; if zone==$0C and $BC!=$FF → damage path
 * (LSR $0430 table, jsr LC289, spawn projectile, reset player pos); else → LC1F0.
 * Unknown bankswitched calls (L8003, LF160, LC1F0) provided as callbacks. */
void mm2_stage_handler_lc5a9(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LC1F0 ($C1F0): stage-exit transition loop.
 * ROM: jsr LC289 → inc $BD → loop LC819 until B1==$FF or (zone==$08 && $37==$03).
 *   All-bosses path: clear $BD, set $2C=1, jmp LC10B (mm2_stage_restart_lc10b direct call).
 *   B1==$FF path: disable PPU ($F7=$10/$F8=$06), clear $B0, OR weapon bits into $9A/$9B
 *     from ROM tables LC279/LC281 (if zone < $08), call L8012 (weapon_unlock_l8012 callback),
 *     then either L8076 (stage_clear_l8076), or advance zone and call L8079/L800F+LF2D1. */
void mm2_stage_transition_lc1f0(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LC386 ($C386): clear all 32 draw-table bytes ($0680-$069F), then run
 * the back half of LC352 (LCC77 → pacing → LC07F).
 * ROM: ldx #$1F / lda #$00 / loop: sta $0680,x / dex / bpl / jmp LC36C */
void mm2_draw_clear_lc386(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LC36C ($C36C): sprite draw + pacing + frame sync back-half of LC352.
 * ROM: jsr LCC77 / frame pacing / jsr LC07F. */
void mm2_sprite_draw_pacing_lc36c(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LCC41 ($CC41): fixed-bank epilogue — bankswitch back to $0E and return.
 * ROM: lda #$0E / jsr Home_Bankswitch / rts. No C side-effect. */
void mm2_fixed_bank_return_lcc41(void);

/* LCC6C ($CC6C): clear OAM shadow buffer to $F8 (hides all sprites).
 * ROM: lda #$F8 / ldx #$00 / loop: sta $0200,x / inx / bne loop / rts */
void mm2_oam_clear_lcc6c(MM2FrameState *frame);

/* LCCE5 ($CCE5): zone-1 (Flash Man) Y-flip fixup.
 * ROM: if zone!=1 skip; ldx $0D / loop: lda $0202,x / ora #$20 / sta $0202,x
 *      / inx*4 / bne / lda #$0E / jsr Home_Bankswitch / rts
 * Sets the vertical-flip attribute bit for every OAM entry in
 * [z0d_sprite_hi, z0c_sprite_lo) stepping by 4. */
void mm2_zone1_yflip_lcce5(MM2FrameState *frame);

/* LCD90 ($CD90): copy OAM write cursor to z0c_sprite_lo, then zone-1 Y-flip.
 * ROM: lda $06 / sta $0C / jmp LCCE5 */
void mm2_sprite_lo_yflip_lcd90(MM2FrameState *frame);

/* LCD97 ($CD97): forward-peek animate for one slot (no counter advance).
 * Checks shape; if non-zero emits the metasprite (bank $0A); if zero deactivates slot.
 * Returns true if OAM is full (carry set). */
bool mm2_anim_peek_forward_lcd97(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
);

/* LCDBF ($CDBF): reverse-peek animate for one slot (no counter advance).
 * Checks shape; if non-zero emits the metasprite (bank $0A); if zero deactivates slot.
 * Returns true if OAM is full (carry set). */
bool mm2_anim_peek_reverse_lcdbf(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
);

/* LCEF5 ($CEF5): unconditional carry-clear return.
 * ROM: clc / rts. Returns false (OAM not full). */
bool mm2_carry_clear_lcef5(void);

/* LCEF9 ($CEF9): reverse-tick animate for one slot (counter advances).
 * Checks shape; if non-zero emits the metasprite (bank $0A); if zero deactivates slot.
 * Returns true if OAM is full (carry set). */
bool mm2_anim_tick_reverse_lcef9(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
);

/* LCFA8 ($CFA8): draw one 7-tile vertical energy bar into OAM buffer.
 * fill   = energy level (4 units per full tile; tile $87 = full, $8B/$8A/$8A/$88 = partial).
 * x_pos  = OAM X byte for all tiles.
 * attr   = OAM attribute byte (palette etc.).
 * Advances frame->z06_oam_idx by 4 per tile (28 bytes total).
 * Returns true if OAM wrapped / became full.
 * ROM: LCFC9 ($CFC9) is a mid-entry into the inner loop body (also lifted here). */
bool mm2_draw_energy_bar_lcfa8(
    MM2FrameState *frame,
    uint8_t fill,
    uint8_t x_pos,
    uint8_t attr
);

/* LD74D ($D74D): fixed-bank epilogue. ROM: lda #$0E / jsr Home_Bankswitch / rts.
 * No C side-effect (bankswitch modeled at call site). */
void mm2_fixed_bank_return_ld74d(void);

/* LCDE7 ($CDE7): forward-tick animate for one slot (counter advances).
 * Checks shape; if non-zero emits the metasprite (bank $0A); if zero deactivates slot.
 * Returns true if OAM is full (carry set). */
bool mm2_anim_tick_forward_lcde7(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
);

/* LCE2F ($CE2F): forward sprite-emit visibility check.
 * Applies blink counter / player-suppress / slot-1 $05A8 logic, then emits the
 * metasprite via LCE69 (reads bank $0A via cbs->bank0a_window). Returns true if
 * OAM is full. */
bool mm2_sprite_emit_check_fwd_lce2f(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    uint8_t shape_y,
    const MM2GameFrameCallbacks *cbs
);

/* LCF41 ($CF41): reverse sprite-emit bit5 gate + emit.
 * If bit5 of obj_flags_0420[slot] is set, returns false (drawn by other means).
 * Otherwise emits the metasprite via LCE69 (reads bank $0A via cbs->bank0a_window).
 * Returns true if OAM is full. */
bool mm2_sprite_emit_check_rev_lcf41(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    uint8_t shape_y,
    const MM2GameFrameCallbacks *cbs
);

/* LCF5D ($CF5D): draw player, sub-weapon, and boss energy bars into OAM.
 * Calls mm2_draw_energy_bar_lcfa8 for each of the three bars.
 * ROM: draws player at X=$18, sub-weapon at X=$10, boss at X=$28.
 * Boss palette attr = $03 if mode $08/$0D (Wily), else $01. */
void mm2_draw_energy_bars_lcf5d(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* Widescreen (docs/WIDESCREEN_PLAN.md §3.3): the sprite tiles of the live
 * objects that fall OUTSIDE the 256 window -- the pieces the ROM's emit
 * (LCE69) clips, and whole objects alive off-screen -- at their 16-bit view
 * X (0 = the window's left edge; negative = the left wing).  Only tiles that
 * reach into [-wing, 0) or [256, 256 + wing) are listed.  Each object's
 * current shape, palette and flip are read exactly as LCC77 reads them, but
 * nothing is written: no animation tick, no retirement, no OAM, no lag.
 * Returns the count (at most max). */
#define MM2_WIDE_GHOST_ALPHA 128u   /* a ghost's opacity (/255), §4 */

typedef struct {
    int16_t x;       /* view X, the window's left edge at 0 */
    uint8_t y;       /* OAM Y (drawn from y + 1) */
    uint8_t tile;
    uint8_t attr;
    uint8_t slot;    /* the object (0-31) the tile belongs to; $FF a ghost */
    uint8_t alpha;   /* 0: a real sprite, drawn in the wings only; else a
                      * ghost, blended at alpha/255 anywhere in the view */
} MM2WideSprite;

unsigned mm2_wide_sprites(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                          const uint8_t *bank0a, size_t bank0a_len, int wing,
                          MM2WideSprite *out, unsigned max);

/* WIDE SPAWN: |object X - player X| with the pages (slot 0-31). */
long mm2_wide_dx(const MM2FrameState *frame, uint8_t slot);

/* Every sprite tile of one live object (slot 0-31) as LCC77 would draw it
 * this frame, at view X (the window's left edge at 0); 0 when it draws none. */
unsigned mm2_wide_slot_tiles(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                             const uint8_t *bank0a, size_t bank0a_len, uint8_t slot,
                             MM2WideSprite *out, unsigned max);

/* The ghosts (§4): the enemies of the two spawn tables ($B600 stream, LD753;
 * $BA00 stream, LD7CC) whose spawn point lies out in the wings and that the
 * ROM would spawn there (not held in a slot, not taken for good), as their
 * type's first shape.  slot is $FF.  Tiles may reach into the window. */
unsigned mm2_wide_ghosts(const MM2FrameState *frame, const uint8_t *zone_bank, size_t zone_len,
                         const uint8_t *bank0a, size_t bank0a_len, int wing,
                         MM2WideSprite *out, unsigned max);

/* LCC77 ($CC77): sprite/OAM draw — animate all 32 object slots, draw energy bars.
 * ROM: bank $0A → LCC6C (clear OAM to $F8) → slot scans (LCDE7/LCEF9) →
 *      LCF5D (player/boss energy bars) → LCCE5 (zone-1 Y-flip fixup) → bank $0E.
 * Animation state advances using embedded ROM tables (LF900/LFA00/LF980/LFA80,
 * animation data $FB00-$FFFF). Actual sprite OAM writes are emitted by LCE69,
 * which reads the shape/offset tables from bank $0A via cbs->bank0a_window
 * (NULL = skip emit, animation state still advances). */
void mm2_sprite_draw_lcc77(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LD77C ($D77C, fixed bank): object-type slot initializer.
 * Sets obj_2_type_0410[slot_x] = type_a and fills secondary-object arrays
 * ($0430/$0610/$0630/$0650/$0670/$06B0/$0690/$04F0/$0120/$0490/$04D0/$0110)
 * from fixed-bank tables (LD805..LDA22).  Fixed bank only — plain C function;
 * nmi/cbs are accepted for caller uniformity but unused. */
void mm2_object_init_ld77c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t type_a, uint8_t slot_x,
                            const MM2GameFrameCallbacks *cbs);

/* LF160 ($F160): spawn secondary object (projectile/explosion) at slot_x with type_a.
 * ROM: jsr LD77C (fixed-bank init via mm2_object_init_ld77c) → copy facing
 * bit from src slot ($2B = z2b_spawn_timer) flags into obj_hp_0430[dst] → copy
 * position from src first-set arrays ($0460/$0440/$0480/$04A0/$04C0) into dst
 * second-set arrays ($0470/$0450/$0490/$04B0/$04D0). clc → rts. */
void mm2_spawn_projectile_lf160(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t type_a,
    uint8_t slot_x,
    const MM2GameFrameCallbacks *cbs
);

/* LC10B ($C10B): boss-clear explosion animation + stage-exit sequencer.
 * ROM: push music $41/$FF → if $2C==0 run 16-frame 2-slot explosion spawn loop
 *   (type $25 at slots 14-15, position offsets from LC1D8/LC1E0/LC1E8 tables) then
 *   LC393 (12-slot scatter-explosion) → loop $A0 LC352 calls; else skip to $E0 calls.
 *   After loops: set PPU ctrl/mask, room-table lookup ($BB07,x → $B0), dec $A8:
 *     $A8>0 → more_bosses_l80ab; $A8==0 → $A7=0, L800C → L8088 or L8072 by $FD.
 * This function never returns to its caller (all exits invoke a terminal callback). */
void mm2_stage_restart_lc10b(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
);

/* LC393 ($C393): scatter 12 type-$25 explosions at slots 2-13 using ROM velocity tables. */
void mm2_scatter_explosion_spawn_lc393(MM2FrameState *frame);

/* LC051 ($C051, fixed): Home_TrackQueuePush — push audio track ID to queue.
 * ROM: LDY $66; CPY #$10; BCS done; STA $0580,Y; INC $66.
 * Pushes 'track' to audio_queue_0580[z66_audio_idx] if queue not full (idx<16). */
void mm2_track_queue_push_lc051(MM2FrameState *frame, uint8_t track);

/* L925B ($925B, bank $0E): bankswitched object-type dispatcher.
 * Called every game frame (LC352 and LC819) after LC5A9 and before LCC77.
 * Reads nmi->zaa to select dispatch mode:
 *   zaa==0 or zaa==4 → normal mode: loop secondary slots 0-15;
 *     for each with obj_hp_0430[s] bit7 set, compute z2d/z2e/z2f_lock,
 *     call cbs->obj_update_handler(frame, nmi, s, user).
 *   zaa other → boss mode: same loop, but check k_l93f0_boss_selector[type]:
 *     ==0 → normal handler; !=0 → cbs->obj_boss_handler(frame, nmi, s, variant, user).
 * Sets frame->z2d_player_rel_x = obj_x_hi_0460[0] - z1f_scroll_x_lo before loop. */
void mm2_object_update_l925b(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2GameFrameCallbacks *cbs
);

/* L84EE ($84EE, bank $0E): per-iteration stage-load init (LC819 only).
 * ROM: lda $AA; and #4; bne → rts (skip when bit2 set).
 *      sta $37,#0; ldx $2C; table-dispatch via L8783[z2c]/L878F[z2c]; jmp (L0008).
 * Clears frame->z37_boss_dir then calls cbs->stage_load_handler(frame, nmi, z2c, user).
 * Handler (in bank14, state $00-$0B) manages z2c_stage_clear phase transitions. */
void mm2_stage_init_l84ee(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2GameFrameCallbacks *cbs
);

/* L84EE state machine ($8508..$8776, bank 0E): the player/camera controller.
 * Dispatches on frame->z2c_stage_clear to one of 12 states (table L8783/L878F):
 *   0 warp-land (anim==4 → $2C=3), 1 idle, 2 settle, 3/4/5 walk+scroll,
 *   6 airborne, 7/8 turn-scroll, 9/10 ladder, 11 boss-intro pose.
 * States advance $2C to hand control to the player after the teleport-in.
 * Call this from the stage_load_handler callback (replaces the LC4CD stub). */
void mm2_stage_state_dispatch_l84ee(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs,
    const uint8_t *zone_bank_16k,
    size_t zone_bank_len
);

/* Player buster fire: on B rising edge ($27 & $02) spawn a Mega Buster shot
 * into a free pool-A weapon slot (4→2, 3-shot on-screen cap).  Uses the ROM
 * weapon template LD3E0 index 0 (type $23, xvel $04.00, hitbox $01) and queues
 * fire SFX $38.  Called each frame from mm2_stage_state_dispatch_l84ee for
 * interactive player states (3..$0A). */
void mm2_player_fire_buster(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2GameFrameCallbacks *cbs
);

/* L82C8 ($82C8, bank14): clear the scroll/exit direction byte $37.
 * ROM: lda #$00 / sta $37 / rts */
void mm2_clear_boss_count_l82c8(MM2FrameState *frame);

/* L91FA ($91FA, bank14): copy player (slot 0) X-page/X-hi/Y-hi to slot 2;
 * reset slot 2 draw counter.
 * ROM: lda $0460/sta $0462; lda $0440/sta $0442; lda $04A0/sta $04A2;
 *      lda #$00/sta $0682 */
void mm2_copy_player_pos_to_slot2_l91fa(MM2FrameState *frame);

/* LD43E ($D43E, fixed): partial or full slot state reset.
 * Zeroes obj_draw_0680, obj_state_04e0, obj_spawn_06c0 for slot.
 * reset_anim_phase = true (carry set in ROM) also zeroes obj_anim_06a0.
 * ROM: bcc [skip_anim] / lda #$00 / sta $06A0,X ... / sta $0680,X / sta $04E0,X / sta $06C0,X / rts */
void mm2_slot_reset_ld43e(MM2FrameState *frame, uint8_t slot, bool reset_anim_phase);

/* LEFEE ($EFEE): compute horizontal distance from player and set facing bit.
 * ROM: clears bit6 of obj_flags_0420[slot]; computes z2e_obj_rel_x - z2d_player_rel_x;
 *   if z2e < z2d (obj is right of player): negates distance, sets bit6 (facing-right).
 * Precondition: L925B has set z2d_player_rel_x and z2e_obj_rel_x for this slot.
 * Returns: absolute horizontal distance in pixels (0-255). */
uint8_t mm2_facing_dist_lefee(
    MM2FrameState *frame,
    uint8_t slot
);

/* LF159 ($F159): find free secondary object slot (LDA43) then spawn via LF160.
 * ROM: pha; jsr LDA43 (scan obj_hp_0430[15..0] for bit7-clear slot);
 *   bcs LF192 (no slot → restore X, return carry-set);
 *   pla; [fall into LF160: jsr LD77C + copy position from z2b_spawn_timer slot].
 * Returns: spawned slot index (0–15) on success; 0xFF when no free slot.
 * ROM carry-clear maps to slot!=0xFF; carry-set maps to slot==0xFF.
 * Callers that only need a success/fail check use (slot != 0xFFu). */
uint8_t mm2_spawn_obj_lf159(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t type_a,
    const MM2GameFrameCallbacks *cbs
);

/* LEF21 ($EF21): X-axis velocity integrate + screen-cull for primary object slots.
 * ROM: check bit6 of obj_flags_0420[slot].
 *   bit6=0: X -= (xvel_hi_0600, xvel_lo_0620); cull left (screen-rel < $08).
 *   bit6=1: X += velocity; cull right (screen-rel >= $F8).
 *   Screen-rel computed as (x_hi - scroll_lo) with page check.
 *   Off-screen: lsr obj_flags_0420[slot]; return true (deactivated).
 * Zero stubs — all fields already in MM2FrameState. */
bool mm2_object_move_x_lef21(MM2FrameState *frame, uint8_t slot);

/* LF010 ($F010) / LF014 ($F014): find active secondary object slot by type.
 * Scans obj_2_type_0410[15..0] for a match with 'type', then checks obj_hp_0430[y]
 * bit7 (active). Returns slot index (0-15) on success, 0xFF if none found.
 * Zero stubs — all fields already in MM2FrameState. */
uint8_t mm2_find_active_secondary_lf010(const MM2FrameState *frame, uint8_t type);

/* LD3A8 ($D3A8): stage-load animation ticker, called by stage-load phase handlers.
 * ROM: ldx $2C; lda LD3D4,x (frame target for this phase); adc $3D (z3d_load_anim);
 *   cmp $0400[0]: if equal → reset obj_anim_06a0[0]=0, obj_draw_0680[0]=0.
 *   sta $0400[0] (write running frame counter).
 *   lda $36: if 0 → reset $3D=0, reload table, rts; else dec $36; rts.
 * Uses: z2c_stage_clear, z3d_load_anim, z36_seq_ctr, obj_type_0400[0],
 *       obj_anim_06a0[0], obj_draw_0680[0]. Zero stubs. */
void mm2_stage_anim_tick_ld3a8(MM2FrameState *frame);

/* LC84E ($C84E): 8-bit unsigned division.
 * Computes dividend / divisor → *quot (quotient), *rem (remainder).
 * ROM: ZP $01=dividend, $02=divisor → result $03=quotient, $04=remainder.
 * Modelled as pure function (no struct access). Zero stubs. */
void mm2_div8_lc84e(MM2FrameState *frame, uint8_t dividend, uint8_t divisor, uint8_t *quot, uint8_t *rem);

/* LC874 ($C874): 16-bit unsigned division.
 * Computes (div_hi:div_lo) / (divisor_hi:divisor_lo) → *quot_lo, *quot_hi.
 * ROM: ZP $0A=dividend lo, $0B=dividend hi, $0C=divisor lo, $0D=divisor hi →
 *   $0E=quotient hi, $0F=quotient lo.
 * Zero check: if all inputs are 0, quotient = 0 immediately.
 * Modelled as pure function. Zero stubs. */
void mm2_div16_lc874(uint8_t div_lo, uint8_t div_hi,
                     uint8_t divisor_lo, uint8_t divisor_hi,
                     uint8_t *quot_lo, uint8_t *quot_hi);

/* LCBA2 ($CBA2): hitbox slot scan.
 * ROM: LDY $55; loop DEY while checking obj_hitbox_mask_0610[X] AND $08
 *   vs obj_hitbox_ref_0650[X] and obj_hitbox_y_mask_0630[X] AND $0A
 *   vs obj_hitbox_y_ref_0670[X]; on match: LDA obj_size_04f0[X]; STA $00.
 * Returns the obj_size_04f0 value for the first matching hitbox entry,
 * or 0 if no match. Zero stubs. */
uint8_t mm2_hitbox_scan_lcba2(const MM2FrameState *frame, uint8_t z08, uint8_t z0a);
uint8_t mm2_hitbox_scan_lcba2_pg(const MM2FrameState *frame, uint8_t z08, unsigned page, uint8_t z0a);

/* LD332 ($D332): hazard-respawn sequence init.
 * Called by LE55A when a hazard kills the player.
 * ROM: push audio track $26 to queue; reset z3d/z36; set z2c=2; call LD3A8;
 *   seed slot-0 object; scan slots 14→1 for first active (obj_flags bit7=0).
 *   Writes obj_yvel_hi_0640[0]=$01, z4b=$6F, obj_yvel_lo_0660[0]=$01,
 *          obj_xvel_hi_0600[0]=$00, obj_xvel_lo_0620[0]=$90;
 *          LSR obj_flags_0420[15]; clear nmi->zaa.
 * Zero stubs (calls LD3A8 which is already lifted; audio push inlined). */
uint8_t mm2_hazard_respawn_init_ld332(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LF197 ($F197): proximity facing + aim velocity setter.
 * Computes the direction from obj[slot] to the player, updates obj_flags[slot]
 * bit6 (facing-right), then sets obj velocity proportional to (speed_lo:speed_hi)
 * along the player-relative angle using mm2_div16_lc874 for each axis.
 * ROM uses zp $2D/$2E (z2d/z2e) for X proximity and $04A0[0]/[slot] for Y.
 * Calls mm2_div16_lc874 twice per dominant axis. Zero stubs. */
void mm2_aim_velocity_lf197(MM2FrameState *frame, uint8_t slot,
                            uint8_t speed_lo, uint8_t speed_hi);

/* L948D (bank 14, $948D): type-0/type-1 secondary object handler.
 * Called by L925B obj_update_handler for secondary slots with type $00 or $01.
 * State machine driven by obj_state_04e0[slot]:
 *   Non-zero: DEC timer, advance anim (reset at 4, clear draw at 7), call LEEBA.
 *   Zero + link==0 (first spawn):
 *     Set link=1, timer=$14, anim=5.
 *     z4a_weapon_sub & 3 != 0 → call mm2_aim_velocity_lf197 with speed ($0C,$02).
 *     z4a_weapon_sub & 3 == 0 → call mm2_facing_dist_lefee, load ROM-table vels.
 *     JMP to per-tick path.
 *   Zero + link!=0 (transition to falling): clear anim/link, set obj_state from
 *     k_l9521_timer_lut[z4a_weapon_sub & 1], zero xvel, set yvel=$FF/$3C. */
bool mm2_object_handler_l948d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* LCBC3 ($CBC3, fixed bank): wall/platform tile collision query.
 * Reads the bankswitched PRG collision bank (z2a_zone & 7) to find the
 * collision type for a tile coordinate in ZP scratch $08-$0B:
 *   z08 = coarse X (bits[7:5]=col hi, bit4=Y sub-selector)
 *   z09 = tile Y row (row address = $8500 + z09*64 in the collision bank)
 *   z0a = sub-X (bits[7:5]=col lo, bit4=Y sub-selector; cleared if z0b<0)
 *   z0b = delta-Y: >0 → no collision (return 0); <0 → clear z0a; 0 → proceed
 * collision_bank_16k: pointer to the 16KB PRG bank data (NULL → return 0).
 * Returns: 0=no collision, 1=passthrough, 2=solid, 3=slope, 4=platform etc. */
uint8_t mm2_wall_collision_lcbc3(const MM2FrameState *frame,
                                  uint8_t z08, uint8_t z09,
                                  uint8_t z0a, uint8_t z0b,
                                  const uint8_t *collision_bank_16k);

/* LF02C ($F02C, fixed): Y-axis tile collision resolver.
 * Probes two corners at (x±z01, probe_y) where probe_y = y_hi±z02 in the
 * direction of Y motion.  Snaps obj_y_hi to tile boundary on solid collision,
 * clears obj_y_lo, and sets settling yvel ($FF.C0) if gravity flag (bit2).
 * Calls mm2_hitbox_scan_lcba2 for slots<15, mm2_wall_collision_lcbc3 for slot=15.
 * collision_bank_16k: bankswitched data for the LCBC3 path (may be NULL when
 *   only LCBA2 slots are active). */
void mm2_y_collision_lf02c(MM2FrameState *frame, uint8_t slot,
                            uint8_t z01, uint8_t z02,
                            const uint8_t *collision_bank_16k);

/* LF0CF ($F0CF, fixed): X-axis tile collision resolver.
 * Probes one corner in the X direction of motion; snaps x_hi/x_page to tile
 * boundary on collision.  Always tail-calls mm2_y_collision_lf02c afterward. */
void mm2_xy_collision_lf0cf(MM2FrameState *frame, uint8_t slot,
                             uint8_t z01, uint8_t z02,
                             const uint8_t *collision_bank_16k);

/* LF0B3 ($F0B3, fixed bank): set obj_y_hi and clear obj_y_lo; if gravity bit set,
 * initialise obj_yvel_lo=$C0 and obj_yvel_hi=$FF.
 * ROM: sta $04A0,x; lda #$00; sta $04C0,x; lda $0420,x; and #$04; beq done;
 *      lda #$C0; sta $0660,x; lda #$FF; sta $0640,x; done: rts */
void mm2_ypos_vinit_lf0b3(MM2FrameState *frame, uint8_t slot, uint8_t y_hi);

/* LF242 ($F242, fixed bank): conditionally negate the 16-bit Y-velocity in slot.
 * Pops a saved carry flag from the 6502 stack (modelled as a bool parameter).
 * If carry=true: 2's-complement negate (obj_yvel_lo_0660[slot], obj_yvel_hi_0640[slot]).
 * ROM: plp; bcc done; lda $0660,x; eor #$FF; adc #$01; sta $0660,x;
 *      lda $0640,x; eor #$FF; adc #$00; sta $0640,x; done: rts */
void mm2_yvel_negate_lf242(MM2FrameState *frame, uint8_t slot, bool carry);

/* LCFA4 ($CFA4, fixed bank): call mm2_draw_energy_bar_lcfa8 and return.
 * ROM: jsr $CFA8; rts */
bool mm2_draw_energy_bar_lcfa4(MM2FrameState *frame,
                                uint8_t fill, uint8_t x_pos, uint8_t attr);

/* LDE14 ($DE14, fixed bank): call mm2_object_step_leeef and return carry.
 * ROM: jsr $EEEF; rts */
bool mm2_object_step_lde14(MM2FrameState *frame, uint8_t slot);

/* LDE31 ($DE31, fixed bank): call mm2_track_queue_push_lc051 and return.
 * ROM: jsr $C051; rts */
void mm2_track_push_lde31(MM2FrameState *frame, uint8_t track);

/* LDE6A ($DE6A, fixed bank): call mm2_object_step_leeef and return carry.
 * ROM: jsr $EEEF; rts */
bool mm2_object_step_lde6a(MM2FrameState *frame, uint8_t slot);

/* LDF69 ($DF69, fixed bank): call mm2_object_step_leeef and return carry.
 * ROM: jsr $EEEF; rts */
bool mm2_object_step_ldf69(MM2FrameState *frame, uint8_t slot);

/* LDFCA ($DFCA, fixed bank): call mm2_object_step_leeef and return carry.
 * ROM: jsr $EEEF; rts */
bool mm2_object_step_ldfca(MM2FrameState *frame, uint8_t slot);

/* -------------------------------------------------------------------------
 * LF014 ($F014, fixed bank): inner-loop entry of LF010 secondary-slot search.
 * Scans obj_2_type_0410[start_y..0] for slots where type matches AND
 * obj_hp_0430 bit7 is set (active).  C=0 = FOUND (*out_y=slot), C=1 = NOT FOUND.
 * start_y is passed by the caller (LF010 initialises it to 15).
 * Callers in bank-14 that want to start from the top always pass start_y=15. */
bool mm2_find_active_secondary_lf014(const MM2FrameState *frame,
                                      uint8_t type, uint8_t start_y,
                                      uint8_t *out_y);

/* LEFAF ($EFAF, fixed bank): stationary-object step, z4e=1 variant.
 * Sets z4e_step_variant=1 (vs LEFB3's 0) so the LEF8F deactivate/kill tail
 * clears the obj_0130 (LD7CC) registry and restores obj_respawn_tgt_0140,
 * instead of clearing the obj_0100 (LD753) registry. Body is otherwise LEFB3. */
bool mm2_object_step_lefaf(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9671 ($9671, bank 14): type-t06 secondary — stationary tick via LEFB3. */
bool mm2_object_handler_l9671(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L964E ($964E, bank 14): type-t05 secondary — kill all type-3 secondaries + self. */
bool mm2_object_handler_l964e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L976F ($976F, bank 14): type-t09 secondary — kill all type-7 secondaries + self.
 * JMPs into L964E at $9652 with A=7; identical body, different type constant. */
bool mm2_object_handler_l976f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L96E5 ($96E5, bank 14): type-t08 secondary — wall-bounce projectile state machine.
 * Uses mm2_y_collision_lf02c then reads frame->z00_col_result.
 * Requires frame->collision_bank_16k for slot=15 LCBC3 path in LF02C. */
bool mm2_object_handler_l96e5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9776 ($9776, bank 14): type-t0A secondary — horizontal-wall bounce with spawn.
 * Uses mm2_wall_collision_lcbc3 via L97F7 inline.
 * Requires frame->collision_bank_16k for LCBC3 probes. */
bool mm2_object_handler_l9776(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9523 ($9523, bank 14): type-t02 secondary — periodic projectile spawner.
 * Counts type-1 secondaries via LF014; spawns type-1 (audio $04) if < 2. */
bool mm2_object_handler_l9523(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9555 ($9555, bank 14): type-t03 secondary — stationary/moving secondary.
 * Moving path (xvel_lo!=0 or l95b5 returns false) invokes L9562 inline helper.
 * Stationary path (l95b5 returns true) returns false directly. */
bool mm2_object_handler_l9555(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9675 ($9675, bank 14): type-t07 secondary — stationary/moving secondary (type-7 variant).
 * Same structure as L9555 but type=7 and uses L9682 moving sub. */
bool mm2_object_handler_l9675(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9501 ($9501, bank 14): timer/animation tick handler.
 * ROM: DEC obj_state_04e0[s]; load obj_anim_06a0[s];
 *   if anim==4: obj_anim_06a0[s]=0; if anim==7: obj_draw_0680[s]=0.
 * Always ends with mm2_object_step_leeba. */
bool mm2_object_handler_l9501(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L9882 ($9882, bank 14): face-player + movement step.
 * ROM: JSR LEFEE (face/distance); JSR LEFB3 (object step); RTS. */
bool mm2_object_handler_l9882(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L988F_t0D ($988F, bank 14): type-t0D secondary -- sniper patrol with fire delay.
 * Clears draw; XY-collision; if link==0 and collision: set state=$3E, inc anim,
 *   clear xvel, inc link. If link!=0: dec state; if state==0: dec anim/link,
 *   face player, set xvel_lo=$E6/xvel_hi=1/yvel_hi=4. LEEBA step. */
bool mm2_object_handler_l988f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, MM2GameFrameCallbacks *cbs);

/* L982B ($982B, bank 14): types t0B/t0E/t18/etc. — delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type0b_update_l982b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9A65 ($9A65, bank 14): type-$11 handler — write 3 death sprites, mark slot
 * dead, deactivate.
 * ROM: ldy #$02 / jsr L998D / lda #$FF / sta $0120,x / lsr $0420,x / rts */
void mm2_type11_update_l9a65(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot);

/* LA104 ($A104, bank 14): decrement obj_xvel_lo for slot.
 * ROM: dec $0620,x / rts */
void mm2_xvel_lo_dec_la104(MM2FrameState *frame, uint8_t slot);

/* LA3E9 ($A3E9, bank 14): delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type_leeba_la3e9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAB30 ($AB30, bank 14): delegate entirely to LEEBA.
 * ROM: jsr LEEBA / rts */
bool mm2_type_leeba_lab30(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA47E_t20 ($A47E, bank 14): type-$20 — kill all type-$1E secondaries + self.
 * ROM: lda #$1E / sta $00 / jmp L9652 */
void mm2_type20_update_la47e(MM2FrameState *frame, uint8_t slot);

/* LAC8F_t39 ($AC8F, bank 14): type-$39 — kill all type-$37 secondaries + self.
 * ROM: lda #$37 / sta $00 / jmp L9652 */
void mm2_type39_update_lac8f(MM2FrameState *frame, uint8_t slot);

/* LA154_t1B ($A154, bank 14): type-$1B — add $0040 to 16-bit Y velocity, then
 * LEEBA step. */
bool mm2_type1b_update_la154(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA136_t1A ($A136, bank 14): type-$1A — init state/$1E on first call; clear
 * draw if anim==0; dec state; LEFB3 step. */
bool mm2_type1a_update_la136(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA4A6_t22 ($A4A6, bank 14): type-$22 — aim velocity toward player on
 * state-0 tick; dec state; LEEBA step. */
bool mm2_type22_update_la4a6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA485_t21 ($A485, bank 14): type-$21 — spawn type-$22 secondary (up to 3)
 * on state-0 tick; dec state; LEFB3 step. */
bool mm2_type21_update_la485(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAB44 ($AB44, bank 14): Y-collision bounce handler; LEEBA step. */
bool mm2_bounce_step_lab44(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA541 ($A541, bank 14): dec state; LEFB3 step; on kill spawn type-$28 if no
 * active type-$23 secondary. */
void mm2_dec_step_la541(MM2FrameState *frame, MM2ResetNmiState *nmi,
                         uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA6F1_t2A ($A6F1, bank 14): type-$2A — LEEBA step; on kill clear secondary
 * object velocities and link. */
bool mm2_type2a_update_la6f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA70D_t2B ($A70D, bank 14): type-$2B — spawn type-$2C secondary (up to 2)
 * on state-0 tick; set state=$7D; dec state; LEFB3 step. */
bool mm2_type2b_update_la70d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA9C3_t32 ($A9C3, bank 14): type-$32 — follow linked slot or deactivate. */
bool mm2_type32_update_la9c3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAD30_t3C ($AD30, bank 14): type-$3C — aim velocity at player when link==0
 * and state reaches 0; then LEEBA step. */
bool mm2_type3c_update_lad30(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAD4C_t3D ($AD4C, bank 14): type-$3D — shadow/child: follow type-$3E parent;
 * spawn type-$3F when state reaches $9D; LEEBA step or deactivate. */
bool mm2_type3d_update_lad4c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LADA3_t3E ($ADA3, bank 14): type-$3E — periodic velocity/flag table step,
 * optional type-$3D spawn when local velocity is zero, then LEEBA step.
 * Tail: clear 0150 on kill; always update 0160 = y_hi - 8. */
bool mm2_type3e_update_lada3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA446_t1F ($A446, bank 14): type-$1F — Y-collision bounce + state/vel management;
 * LEEBA step. */
bool mm2_type1f_update_la446(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA72E_t2C ($A72E, bank 14): type-$2C — multi-phase bounce+launch object;
 * php/plp trick, LEFEE for aim velocity, LEEBA. */
bool mm2_type2c_update_la72e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA7D3_t2F / LA7D7_t2D_t2E ($A7D3/$A7D7, bank 14): sets state byte
 * (0x08 for t2F or 0x01 for t2D/t2E), derives Y velocity bytes by masking
 * current position with X-velocity bytes, then performs LEFAF step. */
bool mm2_type2f_or_2d2e_update_la7d3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      uint8_t slot, uint8_t state_04e0,
                                      const MM2GameFrameCallbacks *cbs);

/* L9A43_t10 ($9A43, bank 14): type-$10 timer/anim tick with LEFAF-equivalent step. */
bool mm2_type10_update_l9a43(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAB89_t36 ($AB89, bank 14): type-$36 branch/dispatch setup + LEFB3 step. */
bool mm2_type36_update_lab89(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA7F2_t30 ($A7F2, bank 14): type-$30 state machine.
 * Uses LEFEE distance gate and LEFB3 while link==0, then LF02C collision,
 * optional track/spawn transition, timed state decay, and LEEBA stepping. */
bool mm2_type30_update_la7f2(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA2F4_t1D ($A2F4, bank 14): type-$1D — ghost/floater: LEFEE distance-gate;
 * two-phase state machine (rising/flying) with Y-collision probes; LEEBA. */
bool mm2_type1d_update_la2f4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9220 ($9220, bank 14): initialize object slot arrays.
 * Clears obj_flags_0420[1..15], obj_hp_0430[0..15], obj_boss_05a0[0..2].
 * If sub-weapon ($A9) is 1 or 6, preserves obj_flags_0420[2].
 * Sets obj_0100[0..15]=0xFF, obj_0130[0..15]=0xFF, obj_0160[0..15]=0.
 * Zero stubs. */
void mm2_object_init_l9220(MM2FrameState *frame);

/* L9C5B_t13 / L9C7F ($9C5B, bank 14): type-$13 object handler.
 * Sets obj_0150[slot]=0x18. If bit2 of flags set or state>=6: active phase
 * (set bit2, LEEBA). Otherwise: dormant phase (LEFB3).
 * Tail: if killed clear obj_0150; always obj_0160 = y_hi - 8. Zero stubs. */
bool mm2_type13_update_l9c5b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9C90_t14 ($9C90, bank 14): type-$14 — spawn wave of type-$15 secondaries.
 * Count and start-index from x_page[slot]-3 via ROM tables L9CDE/L9CEE.
 * Sets hp/x_hi/y_hi/dead/size on each spawned slot from L9CFE/D32/D66/D9A.
 * Deactivates primary slot after loop. Zero stubs. */
void mm2_type14_spawn_l9c90(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9E81_t16 ($9E81, bank 14): type-$16 — alternating fire/land cycle.
 * State 0: toggle z4a bit0; load timer from ROM pair; flags=0x8B; LEFB3.
 * State 1: aim at player (LF197 speed=$83/$00); LEEBA; on kill→state=$FF.
 * State $FF: Y-collision probe; on hit clear yvel, state=$3E; LEEBA.
 * Others: dec state; clear anim/draw; LEFB3. Zero stubs. */
bool mm2_type16_update_l9e81(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LCB8C (fixed bank): build hitbox-candidate list.
 * Scans obj_hp_0430[15..0] for active (bit7) slots with bit4 set.
 * Stores each qualifying slot into z56_hitbox_table[]; count in z55_hitbox_count.
 * ROM: ldx #$0F; ldy #$00; loop: lda $0430,x; bpl skip; and #$10; beq skip;
 *      stx $56,y; iny; skip: dex; bpl loop; sty $55; rts */
void mm2_hitbox_build_lcb8c(MM2FrameState *frame);

/* L843C ($843C, bank 0D): CHR upload (mode 0) + dual-nametable PPU fill.
 * Calls mm2_chr_upload_lc644(0), sets VRAM addr $2000, calls mm2_vram_write_lc628
 * (bank $0B, src $AE00 → 1024 bytes to NT0), then writes 32×32 tiles from
 * ROM table $863F to NT1.  Used by GAME OVER / title-return sequences. */
void mm2_nametable_fill_l843c(
    const MM2ResetNmiIO *nmi_io,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    uint8_t *chr_out,
    size_t chr_out_len);

/* L8473 ($8473, bank 0D): fill OAM buffer with $F8 (hide all sprites).
 * ROM: ldx #$00; lda #$F8; loop: sta $0200,x; inx; bne loop; rts */
void mm2_oam_clear_l8473(MM2FrameState *frame);
/* Port (M9): L8015's boss reveal for zone 0-7 on its own -- see mm2_frame_loop.c. */
void mm2_boss_reveal(MM2FrameState *frame, MM2ResetNmiState *nmi,
                     const MM2ResetNmiIO *io,
                     MM2StageInitReadByteFn read_byte, void *read_user,
                     const uint8_t *bank0d_16k, size_t bank0d_len,
                     uint8_t *chr_out, size_t chr_out_len, uint8_t zone);
/* Port (M9): L8015's picture without its loop -- see mm2_frame_loop.c. */
void mm2_stage_select_draw(MM2FrameState *frame, const MM2ResetNmiIO *io,
                           MM2StageInitReadByteFn read_byte, void *read_user,
                           uint8_t *chr_out, size_t chr_out_len,
                           uint8_t face_first[8], uint8_t face_count[8]);

/* L938F ($938F, bank 0D): push audio track and return.
 * ROM: jsr $C051; rts */
void mm2_track_push_l938f(MM2FrameState *frame, uint8_t track);

/* L9B7F ($9B7F, bank 0D): clear OAM by calling mm2_oam_clear_l8473.
 * ROM: jsr $8473; rts */
void mm2_oam_clear_l9b7f(MM2FrameState *frame);

/* LA9C5 ($A9C5, bank 0D): clear OAM then enable PPU gameplay mode.
 * ROM: jsr $8473; jsr $A51D; rts */
void mm2_oam_ppu_enable_la9c5(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LA9C8 ($A9C8, bank 0D): call mm2_ppu_enable_gameplay_la51d and return.
 * ROM: jsr $A51D; rts */
void mm2_ppu_enable_la9c8(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LB8F5 ($B8F5, bank 0D): call mm2_ppu_reset_shadow_la52d and return.
 * ROM: jsr $A52D; rts */
void mm2_ppu_reset_lb8f5(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LBA2F ($BA2F, bank 0D): call mm2_frame_sync_lc0ab and return.
 * ROM: jsr $C0AB; rts */
void mm2_frame_sync_lba2f(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io);

/* LBDA7 ($BDA7, bank 0D): call mm2_frame_sync_lc0ab and return.
 * ROM: jsr $C0AB; rts */
void mm2_frame_sync_lbda7(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io);

/* LBE0E ($BE0E, bank 0D): call mm2_frame_sync_lc0ab and return.
 * ROM: jsr $C0AB; rts */
void mm2_frame_sync_lbe0e(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io);

/* L8465 ($8465, bank 0D): clear boss-object X/Y positions for slots 1-3.
 * ROM: ldx #$02; lda #$00; loop: sta $0461,x; sta $0481,x; dex; bpl loop; rts */
void mm2_bossobj_xy_clear_l8465(MM2FrameState *frame);

/* L99C6 ($99C6, bank 0D): advance boss animation frame counter.
 * Increments obj_draw_0680[1] mod 6; when it wraps, increments
 * obj_type_0400[1] cycling 1-3.
 * ROM: inc $0681; cmp #$06; bcc end; sta #$00→$0681; inc $0401;
 *      cmp #$04; bcc end; lda #$01; sta $0401 */
void mm2_boss_anim_tick_l99c6(MM2FrameState *frame);

/* LA5F5 ($A5F5, bank 0D): decrement scroll-phase timer; cycle tile index.
 * Decrements obj_draw_0680[16]; when it reaches 0, resets to 5 and
 * increments obj_2_type_0410[0] mod 2.
 * ROM: dec $0690; bne end; lda #$05; sta $0690; inc $0410; cmp #$02;
 *      bne end; lda #$00; sta $0410 */
void mm2_scroll_timer_la5f5(MM2FrameState *frame);

/* L982F_t0C ($982F, bank 14): type-$0C object handler.
 * anim<9: count active type-$0D secondaries; if ≥1 → L9876;
 *   else set anim=9/draw=0, call L9882 twice (ROM fall-through quirk).
 * anim==0x0A, draw==0: spawn 3 type-$0D secondaries with hitbox configs.
 * L9876: if anim==8 reset to 0; L9882 (LEFEE+LEFB3) common exit. */
bool mm2_type0c_update_l982f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L8312 ($8312, bank 0D): draw 4-sprite boss body into oam_0200[$E0..$EF].
 * If znmi_frame bit3 set: fill 16 bytes with $F8 (hide sprites).
 * Else: use z2a_zone to index Y/X offsets from ROM tables L861D/L8626,
 *   combine with L860D tile/attr data into oam_0200[$E0..$EF]. */
void mm2_boss_body_l8312(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L83AC ($83AC, bank 0D): draw z01_count boss sprites into oam_0200.
 * L83B9 ($83B9, bank 0D): inlined as part of L83AC (attribute/X phase).
 * ROM table k_l83ac_sprite_table[96]: Y at even offsets, X at odd.
 * Attribute = $40 if obj_flags_0420[0]!=0, else 0. */
void mm2_boss_sprite_draw_l83ac(MM2FrameState *frame,
                                 uint8_t x_idx, uint8_t y_oam,
                                 uint8_t z00_tile, uint8_t z01_count,
                                 uint8_t z02_x_base);

/* L9507 ($9507, bank 0D): add delta to every sprite X byte in oam_0200. */
void mm2_oam_shift_x_l9507(MM2FrameState *frame, uint8_t delta);

/* L9396 ($9396, bank 0D): build full boss HUD OAM table.
 * Clears OAM, writes header strip, weapon icons, boss HP bar or boss count
 * display, optional weapon energy bars and 'PASS' sprites; then blink-hides
 * and shifts all sprite X positions by (z52 & $E0) - z1f.
 *
 * z52:         value of $52 (screen ptr hi = ($1F+$80)&$E0|$04)
 * zfd:         boss slot for blink ($00=main $00, $01..$06=sub $14+, $07=off)
 * zfe:         mode (0=normal weapon+HP bar; nonzero=boss count bar)
 * obj_hp_06c0: value of RAM[$06C0] (boss HP), used only when zfe==0
 */
void mm2_boss_hud_oam_l9396(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t z52, uint8_t zfd, uint8_t zfe,
                              uint8_t obj_hp_06c0);

/* L8358 ($8358, bank 0D): draw 3-group boss sprite assembly into OAM. */
void mm2_boss_sprite_all_l8358(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L95D7_t04 ($95D7, bank 0E): type-$04 proximity missile handler. */
bool mm2_type04_update_l95d7(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA51D ($A51D, bank 0D): set gameplay PPU bits (mask|=$18, ctrl|=$80). */
void mm2_ppu_enable_gameplay_la51d(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LA52D ($A52D, bank 0D): reset PPU shadow baseline (ctrl=$10, mask=$06). */
void mm2_ppu_reset_shadow_la52d(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L81CD ($81CD, bank 0D): Boss-intro Y-pan — zeros obj_draw_0680[0] and adds 8
 * to obj_y_hi_04a0[0] each frame (emitting boss OAM) until Y reaches 0x78.
 * On exit: obj_anim_06a0[0]++; obj_flags_0420[0] = z23 & 1; *out_zfd=0; *out_zfe=8. */
void mm2_boss_pan_l81cd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                         const MM2ResetNmiIO *io,
                         const uint8_t *bank0d_16k, size_t bank0d_len,
                         uint8_t *out_zfd, uint8_t *out_zfe, uint8_t z23);

/* L8200 ($8200, bank 0D): Boss-intro text-scroll + CHR streaming.
 * Phase 1 (64f): $0368/$0369 updated every 8f from L8521.
 * Phase 2 (80f): animation hold.
 * Phase 3 (40f): CHR zone-text fanout via L86D9 into $03B8 (every 4 frames).
 * Phase 4 (187f): final hold; then PPU reset via LA52D. */
void mm2_boss_textscroll_l8200(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *io,
                                const uint8_t *bank0d_16k, size_t bank0d_len,
                                uint8_t *buf_03b6, uint8_t *buf_03b7,
                                uint8_t *buf_03b8);

/* LA577 ($A577, bank 0E): load 12-byte pattern entry into $0356-$0361 and
 * advance obj_xvel_lo_0620[slot] with wrap check used by t25/t26/t27/t28. */
void mm2_pattern_load_la577(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, uint8_t a_value);

/* LA55A_t25 ($A55A, bank 0E): type-$25 pattern/secondary-gated handler. */
bool mm2_type25_update_la55a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA5AB_t26 ($A5AB, bank 0E): type-$26 variant, index=(xvel+3). */
bool mm2_type26_update_la5ab(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA5B8_t27 ($A5B8, bank 0E): type-$27 variant, index=(xvel^3). */
bool mm2_type27_update_la5b8(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA5C5_t28 ($A5C5, bank 0E): type-$28 variant, index=((xvel^3)+3). */
bool mm2_type28_update_la5c5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* ── Bank-0E batch 7 type handlers ──────────────────────────────────────────*/

/* L9A73_t12 ($9A73, bank 0E): type-$12 — waypoint-tracking patrol platform. */
bool mm2_type12_update_l9a73(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9DCE_t15 ($9DCE, bank 0E): type-$15 — proximity/alignment guard. */
bool mm2_type15_update_l9dce(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9F22_t17 ($9F22, bank 0E): type-$17 — swinging pendulum / aimed projectile. */
bool mm2_type17_update_l9f22(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9FD1_t19 ($9FD1, bank 0E): type-$19 — heavy enemy with detachable secondary. */
bool mm2_type19_update_l9fd1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA169_t1C ($A169, bank 0E): type-$1C — stationary turret with firing arc. */
bool mm2_type1c_update_la169(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA3ED_t1E ($A3ED, bank 0E): type-$1E — X-locked patrol with secondary guard. */
bool mm2_type1e_update_la3ed(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA4C2_t23 ($A4C2, bank 0E): type-$23 — floating bomb-dropper. */
bool mm2_type23_update_la4c2(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA62A_t29 ($A62A, bank 0E): type-$29 — crawler with linked secondary. */
bool mm2_type29_update_la62a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA8EA_t31 ($A8EA, bank 0E): type-$31 — heavy crawler with burst-spawn. */
bool mm2_type31_update_la8ea(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LA9EC_t33 ($A9EC, bank 0E): type-$33 — falling spike / slow projectile. */
bool mm2_type33_update_la9ec(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* LAA4E ($AA4E, bank 0E): type-$34 — guard spawner / falling enemy. */
bool mm2_type34_update_laa4e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LABA4 ($ABA4, bank 0E): type-$37 — player-tracking turret spawner. */
bool mm2_type37_update_laba4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAC12 ($AC12, bank 0E): type-$38 — linked-child short-range projectile. */
bool mm2_type38_update_lac12(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAC96 ($AC96, bank 0E): type-$3A — child projectile with death burst. */
bool mm2_type3a_update_lac96(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L99F9 ($99F9, bank 0D): advance scroll sub accumulator and phase. */
void mm2_scroll_phase_tick_l99f9(MM2FrameState *frame);

/* L9A1D ($9A1D, bank 0D): write up to 5 OAM quad entries at $02EC from table. */
void mm2_oam_strip_l9a1d(MM2FrameState *frame);

/* L847E ($847E, bank 0D): clear scroll/control globals and $0354/$0355. */
void mm2_scroll_reset_l847e(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* ── Bank-0E boss-entry helpers ─────────────────────────────────────────────*/

/* L836B ($836B, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l836b(MM2FrameState *frame);

/* L8379 ($8379, bank 0E): push audio track and return.
 * ROM: jsr $C051; rts */
void mm2_track_push_l8379(MM2FrameState *frame, uint8_t track);

/* L8387 ($8387, bank 0E): push audio track and return (second entry).
 * ROM: jsr $C051; rts */
void mm2_track_push_l8387(MM2FrameState *frame, uint8_t track);

/* L8403 ($8403, bank 0E): call mm2_sprite_draw_lcc77 and return.
 * ROM: jsr $CC77; rts */
void mm2_sprite_draw_l8403(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs);

/* L8407 ($8407, bank 0E): display-active init — set obj_flags_0420[0]=$C0,
 * clear z36_seq_ctr, z2c_stage_clear, then call mm2_stage_anim_tick_ld3a8.
 * ROM: lda #$C0; sta $0420; lda #$00; sta $36; sta $2C; jsr $D3A8; rts */
void mm2_display_init_l8407(MM2FrameState *frame);

/* L8412 ($8412, bank 0E): sub-entry of L8407 — call mm2_stage_anim_tick_ld3a8.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l8412(MM2FrameState *frame);

/* L847A ($847A, bank 0E): push track then spawn masked set.
 * ROM: jsr $C051; jsr $81DE; rts */
void mm2_boss_entry_l847a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t track, const MM2GameFrameCallbacks *cbs);

/* L847D ($847D, bank 0E): call mm2_spawn_masked_set_l81de and return.
 * ROM: jsr $81DE; rts */
void mm2_spawn_set_l847d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2GameFrameCallbacks *cbs);

/* L8481 ($8481, bank 0E): write 3 sprite attribute bytes from table L849A into
 * spr_y_035f/spr_tile_037f/spr_attr_038f/spr_x_039f/spr_pal_03af at indices [2..0].
 * ROM: ldy #$02; loop: lda L849A,x; sta $035F/$037F/$038F/$039F/$03AF,y;
 *      dex; dey; bpl loop; rts  (table L849A[0..5] = {$21,$11,$01,$19,$09,$0A}) */
void mm2_boss_attr_write_l8481(MM2FrameState *frame, uint8_t x_idx);

/* L8521 ($8521, bank 0E): anim tick then X/Y snapshot wall-collision check.
 * Loads slot-0 coords, calls mm2_wall_collision_lcbc3; if result==4 sets zfb_pace=4.
 * ROM: jsr $D3A8; lda $0460→$08; lda $0440→$09; lda $04A0→$0A; lda #0→$0B;
 *      jsr $CBC3; lda $00; cmp #$04; bne done; lda #$04; sta $FB; done: rts */
void mm2_pos_check_l8521(MM2FrameState *frame,
                          const uint8_t *collision_bank_16k);

/* L855A ($855A, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l855a(MM2FrameState *frame);

/* L858A ($858A, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l858a(MM2FrameState *frame);

/* L85A2 ($85A2, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l85a2(MM2FrameState *frame);

/* L85EA ($85EA, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l85ea(MM2FrameState *frame);

/* L8688 ($8688, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l8688(MM2FrameState *frame);

/* L8764 ($8764, bank 0E): call mm2_stage_anim_tick_ld3a8 and return.
 * ROM: jsr $D3A8; rts */
void mm2_anim_tick_l8764(MM2FrameState *frame);

/* L91F6 ($91F6, bank 0E): call mm2_sprite_draw_lcc77 and return.
 * ROM: jsr $CC77; rts */
void mm2_sprite_draw_l91f6(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs);

/* L951D ($951D, bank 0E): call mm2_object_step_leeba and return carry.
 * ROM: jsr $EEBA; rts */
bool mm2_object_step_l951d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L963A ($963A, bank 0E): call mm2_object_step_leeba and return carry.
 * ROM: jsr $EEBA; rts */
bool mm2_object_step_l963a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L976B ($976B, bank 0E): call mm2_object_step_leeba and return carry.
 * ROM: jsr $EEBA; rts */
bool mm2_object_step_l976b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9885 ($9885, bank 0E): call mm2_object_step_lefb3 and return carry.
 * ROM: jsr $EFB3; rts */
bool mm2_object_step_l9885(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L9EAF ($9EAF, bank 0E): call mm2_object_step_lefb3 and return carry.
 * ROM: jsr $EFB3; rts */
bool mm2_object_step_l9eaf(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L829E ($829E, bank 0D): copy 32 bytes from L8499 descending into $0356-$0375.
 * Caller provides source start index in X (commonly $1F or $3F). */
void mm2_pattern_copy_l829e(MM2FrameState *frame, uint8_t x_start);

/* L82AB ($82AB, bank 0D): map z27/z2a to new z2a via L82CA table. */
void mm2_zone_anim_map_l82ab(MM2FrameState *frame);

/* L9115 ($9115, bank 0E): table-driven multi-bank pattern fanout into
 * $0356/$0376/$0386/$0396/$03A6 (gated by z2a/z38). */
void mm2_pattern_fanout_l9115(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L94DD ($94DD, bank 0D): OAM hide-select + global X-shift via L9507.
 * fd mirrors $FD and delta mirrors zp $08 from caller context. */
void mm2_oam_hide_shift_l94dd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t fd, uint8_t delta);

/* L9529 ($9529, bank 0D) with inlined labels L952B/L954D: draw 7 OAM strips.
 * src_val corresponds to the value loaded from $9C,x by caller.
 * y_start corresponds to incoming Y ($00 in ROM), z02_y corresponds to $02. */
uint8_t mm2_oam_strip_draw_l9529(MM2FrameState *frame,
                                  uint8_t src_val,
                                  uint8_t y_start,
                                  uint8_t z02_y);

/* L829A ($829A, bank 0D): wrapper that calls LA52D then returns. */
void mm2_wrapper_l829a(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LA519 ($A519, bank 0D): wrapper that calls LA52D then returns. */
void mm2_wrapper_la519(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* LBC5E ($BC5E, bank 0D): wrapper that calls LA52D then returns. */
void mm2_wrapper_lbc5e(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L99A5 ($99A5, bank 0E): spawn up to 5 type-$06 secondaries using
 * table-driven X/Y placement derived from slot xvel/yvel values. */
void mm2_spawn_type06_wave_l99a5(MM2FrameState *frame,
                                  MM2ResetNmiState *nmi,
                                  uint8_t slot,
                                  const MM2GameFrameCallbacks *cbs);

/* L81DE ($81DE, bank 0E): spawn/position secondary set based on zbc_boss_flag bits. */
void mm2_spawn_masked_set_l81de(MM2FrameState *frame,
                                 MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs);

/* L9A63 ($9A63, bank 0D): clear OAM, seed base strip, optional extra strip copy,
 * and apply zone-specific tile overrides. extra_count mirrors caller's zp $00. */
void mm2_oam_seed_l9a63(MM2FrameState *frame,
                         MM2ResetNmiState *nmi,
                         uint8_t extra_count);

/* LA53C ($A53C, bank 0D): preserve caller scratch bytes around LD11B,
 * then increment caller $08 and $1A.
 * z08/z09 map caller $08/$09; z1a maps caller $1A; z1b_value maps caller $1B. */
void mm2_preserve_call_ld11b_la53c(MM2FrameState *frame,
                                    MM2ResetNmiState *nmi,
                                    uint8_t *z08,
                                    uint8_t *z09,
                                    uint8_t *z1a,
                                    uint8_t z1b_value,
                                    MM2Ld11bFn ld11b,
                                    void *user);

/* LA553 ($A553, bank 0D): copy 0x1B bytes from bank stream at $AD46+($C8<<8)+$FD
 * into caller buffer (models $03B8..), then set caller $47=0x1B and advance $FD/$C8. */
void mm2_stream_copy_la553(uint8_t *dst_03b8,
                            const uint8_t *bank0d_16k,
                            size_t bank_len,
                            uint8_t *zfd,
                            uint8_t *zc8,
                            uint8_t *z47_count);

/* LA57C ($A57C, bank 0D): pattern selection/stream helper.
 * Writes caller $03B6/$03B7 and either 2 or 32 bytes into caller $03B8.. buffer,
 * then sets caller $47 to 0x02 (odd path) or 0x20 (even path). Returns false on
 * even-path early return (input/2 >= 0x1E), matching the ROM rts-without-write path. */
bool mm2_pattern_select_la57c(uint8_t a_value,
                               uint8_t *dst_03b8,
                               const uint8_t *bank0d_16k,
                               size_t bank_len,
                               uint8_t *out_03b6,
                               uint8_t *out_03b7,
                               uint8_t *z47_count);

/* LC70C ($C70C, fixed): copy 32 bytes from caller source ($0008 indirect in ROM)
 * into caller $03B8 buffer and set caller $47=$20.
 * ROM switches to bank A before copy and restores $0D after; bank switching is
 * modeled at call sites, this helper models the data move + counter write. */
void mm2_copy32_to_03b8_lc70c(uint8_t *dst_03b8,
                               const uint8_t *src_0008,
                               uint8_t *z47_count);

/* LC723 ($C723, fixed): copy 32 bytes from caller $9CD0 source buffer into
 * caller $03B8, set caller $03B6=$08, $03B7=$00, and $47=$20. */
void mm2_copy32_9cd0_lc723(uint8_t *dst_03b8,
                            const uint8_t *src_9cd0,
                            uint8_t *out_03b6,
                            uint8_t *out_03b7,
                            uint8_t *z47_count);

/* LC747 ($C747, fixed): copy 32 bytes from caller ($FE) source into caller
 * $03B8 and set caller $47=$20. */
void mm2_copy32_from_fe_lc747(uint8_t *dst_03b8,
                               const uint8_t *src_fe,
                               uint8_t *z47_count);

/* LC760 ($C760, fixed): derive $03B6/$03B7 from $FD, then tail into LC783. */
void mm2_copy32_computed_lc760(uint8_t zfd,
                                uint8_t y_base,
                                uint8_t *dst_03b8,
                                const uint8_t *src_bank_16k,
                                size_t bank_len,
                                uint8_t *out_03b6,
                                uint8_t *out_03b7,
                                uint8_t *z47_count);

/* LC783 ($C783, fixed): store caller A into $03B6, update pointer low byte as
 * ($09 += Y), bank-switch via caller X (modeled at call sites), copy 32 bytes
 * from ($08,$09) into caller $03B8, and set caller $47=$20. */
void mm2_copy32_entry_lc783(uint8_t a_03b6,
                             uint8_t z08_ptr_hi,
                             uint8_t z09_ptr_lo,
                             uint8_t y_base,
                             uint8_t bank_sel,
                             uint8_t *dst_03b8,
                             const uint8_t *src_bank_16k,
                             size_t bank_len,
                             uint8_t *out_03b6,
                             uint8_t *z47_count);

/* LC7A4 ($C7A4, fixed): read Y-indexed byte from banked table $B400 after
 * selecting bank (zone&7), return that value as new Y. Caller models bankswitch. */
uint8_t mm2_table_read_b400_lc7a4(uint8_t zone,
                                   uint8_t y_index,
                                   const uint8_t *bank_16k,
                                   size_t bank_len);

/* LC7B5 ($C7B5, fixed): initialize slot-0 state and loop until Y reaches a
 * room threshold from caller $BB00 table, running LCC77 + LC07F each iteration.
 * Then push track $30, clear caller $2C/$3E/$3F, set caller $42=$40. */
void mm2_intro_loop_lc7b5(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bb00_table,
                           size_t bb00_len,
                           uint8_t room_index_b0,
                           uint8_t *z3e,
                           uint8_t *z3f,
                           uint8_t *z42);

/* LC7C9 ($C7C9, fixed): intro loop core used by LC7B5 — clear slot-0 draw/anim,
 * advance slot-0 Y by $10 each pass, stop when Y matches $BB00[room_index], else
 * run LCC77 + LC07F and repeat. Shares the same post-loop writes as LC7B5. */
void mm2_intro_loop_lc7c9(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bb00_table,
                           size_t bb00_len,
                           uint8_t room_index_b0,
                           uint8_t *z3e,
                           uint8_t *z3f,
                           uint8_t *z42);

/* LC8B1 ($C8B1, fixed): build the LD11B nametable-update header at
 * $0300/$0304/$0308/$030C (four SEPARATE arrays in this port, each indexed by
 * z1b_idx) for one 16-tile block, using z08/z09-derived bitfields.  ROM stores
 * `sta $0300,x / sta $0304,x / sta $0308,x / sta $030C,x` with x=$1B. */
void mm2_oam_pack_lc8b1(uint8_t z1b_idx,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t *hdr_0300,
                         uint8_t *hdr_0304,
                         uint8_t *addr_0308,
                         uint8_t *addr_030c,
                         uint8_t *out_0a,
                         uint8_t *out_0b);

/* LC8EF ($C8EF, fixed): build packed bytes at $03BC/$03B6 for slot index z51_idx
 * from z08/z09/z0a. */
void mm2_oam_pack_lc8ef(uint8_t z51_idx,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t z0a,
                         uint8_t *buf_03bc,
                         uint8_t *buf_03b6,
                         uint8_t *out_0b);

/* LC91B ($C91B, fixed): build packed bytes at $03C8/$03C2/$03CE/$03D4 for slot index
 * z51_idx from A/z08/z09/z0a inputs and the 4-byte LC967 mask table. */
void mm2_oam_mask_lc91b(uint8_t a_in,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t z0a,
                         uint8_t z51_idx,
                         uint8_t *buf_03c2,
                         uint8_t *buf_03c8,
                         uint8_t *buf_03ce,
                         uint8_t *buf_03d4);

/* LCB64 ($CB64, fixed): copy 6 bytes from bank table $B46C+$B42C[x] into
 * $036F,$0370,$0371,$0373,$0374,$0375 (note: $0372 is untouched in ROM). */
void mm2_table_copy_lcb64(uint8_t x_index,
                           const uint8_t *bank_16k,
                           size_t bank_len,
                           uint8_t *out_036f,
                           uint8_t *out_0370,
                           uint8_t *out_0371,
                           uint8_t *out_0373,
                           uint8_t *out_0374,
                           uint8_t *out_0375);

/* LCB0C ($CB0C, fixed): if zfd<$60, set $03B6/$03B7 from zfd, run LCB64 using
 * zfe on zone bank, select source bank/index via $B42C/$B460/$B461 tables, copy
 * 32 bytes of enemy CHR into $03B8, set $47=$20, and advance zfd by 2.
 *
 * ROM-faithful CHR source: the ROM reads the 32 bytes from address
 * (page_hi<<8 | fd<<4) after bankswitching to bank_id = $B461[x2] (page_hi =
 * $B460[x2]).  When `read_byte` is non-NULL it is used with that per-page bank
 * id (the faithful path).  When `read_byte` is NULL the legacy fixed
 * src_bank_16k read is used with the historical byte order, preserving existing
 * deterministic trace/unit-test baselines byte-for-byte. */
bool mm2_stream_step_lcb0c(uint8_t *zfd,
                            uint8_t zone_bank,   /* mm2_zone_data_bank() */
                            uint8_t zfe,
                            const uint8_t *zone_bank_16k,
                            size_t zone_bank_len,
                            const uint8_t *src_bank_16k,
                            size_t src_bank_len,
                            MM2StageInitReadByteFn read_byte,
                            void *read_user,
                            uint8_t *out_03b6,
                            uint8_t *out_03b7,
                            uint8_t *dst_03b8,
                            uint8_t *z47_count,
                            uint8_t *out_src_bank_id,
                            uint8_t *out_036f,
                            uint8_t *out_0370,
                            uint8_t *out_0371,
                            uint8_t *out_0373,
                            uint8_t *out_0374,
                            uint8_t *out_0375);

/* LC96B ($C96B, fixed): banked pattern emitter using ($08) byte selector and
 * z1a/z1b state. Writes packed bytes into $0310/$0311/$0314/$0315 and
 * $0300/$0304/$0308/$030C plus $0350 slot mirror, then increments z1b. */
void mm2_emit_stream_lc96b(uint8_t z2a_zone,
                            uint8_t z08,
                            uint8_t z1a,
                            uint8_t *z1b,
                            const uint8_t *ptr_0008_stream,
                            const uint8_t *zone_bank_16k,
                            size_t zone_bank_len,
                            uint8_t *buf_0310,
                            uint8_t *buf_0311,
                            uint8_t *buf_0314,
                            uint8_t *buf_0315,
                            uint8_t *buf_0300,
                            uint8_t *buf_0304,
                            uint8_t *buf_0308,
                            uint8_t *buf_030c,
                            uint8_t *buf_0350);

/* LCA0B ($CA0B, fixed): wrapper around LC96B that restores prior bank ($29)
 * after the call. Caller models bank side effects via out_restore_bank. */
void mm2_wrapper_lca0b(uint8_t z2a_zone,
                        uint8_t z08,
                        uint8_t z1a,
                        uint8_t *z1b,
                        const uint8_t *ptr_0008_stream,
                        const uint8_t *zone_bank_16k,
                        size_t zone_bank_len,
                        uint8_t *buf_0310,
                        uint8_t *buf_0311,
                        uint8_t *buf_0314,
                        uint8_t *buf_0315,
                        uint8_t *buf_0300,
                        uint8_t *buf_0304,
                        uint8_t *buf_0308,
                        uint8_t *buf_030c,
                        uint8_t *buf_0350,
                        uint8_t current_bank,
                        uint8_t *out_restore_bank);

/* LA87E ($A87E, bank 0D): initialize z1a/z1b to 0 and run
 * [LCA0B, inc z08/z1a, LCA0B, LA53C] until (z08 & 0x3F)==0. */
void mm2_loop_la87e(uint8_t *z08,
                            uint8_t *z1a,
                            uint8_t *z1b,
                            MM2StepFn step_lca0b,
                            MM2StepFn step_la53c,
                            void *user);

/* LA9EA ($A9EA, bank 0D): initialize z1b/z1a to 0 and run
 * [z08=zfd, z09=zfe, LCA0B, inc zfd/z1a, LC0AB] until (zfd & 0x3F)==0. */
void mm2_loop_la9ea(uint8_t *z08,
                            uint8_t *z09,
                            uint8_t *z1a,
                            uint8_t *z1b,
                            uint8_t *zfd,
                            uint8_t zfe,
                            MM2StepFn step_lca0b,
                            MM2StepFn step_lc0ab,
                            void *user);

        /* LA9CC ($A9CC, bank 0D): repeatedly add 8 to z1f (propagate carry into z20),
         * calling LC0AB three times per iteration until z1f becomes 0. */
        void mm2_scroll_loop_inc8_la9cc(uint8_t *z1f,
                                         uint8_t *z20,
                                         MM2StepFn step_lc0ab,
                                         void *user);

        /* LAA09 ($AA09, bank 0D): repeatedly subtract 8 from z1f (propagate borrow into
         * z20), calling LC0AB three times per iteration until z1f becomes 0. */
        void mm2_scroll_loop_dec8_laa09(uint8_t *z1f,
                                         uint8_t *z20,
                                         MM2StepFn step_lc0ab,
                                         void *user);

        /* LA8BF ($A8BF, bank 0D): subtract 0x10 from object pattern bytes in descending
         * index order; clamp underflowed values to 0x0F. */
        void mm2_pattern_decay_la8bf(uint8_t *obj_pattern_0356,
                                      uint8_t x_start,
                                      uint8_t stop_after_dex);

        /* LA8BB ($A8BB, bank 0D): call mm2_pattern_decay_la8bf and return.
         * ROM: jsr $A8BF; rts */
        void mm2_pattern_decay_la8bb(uint8_t *obj_pattern_0356,
                                      uint8_t x_start,
                                      uint8_t stop_after_dex);

        /* LA8B0 ($A8B0, bank 0D): invoke LA8BF for [7..5] and [31..16]. */
        void mm2_pattern_decay_la8b0(uint8_t *obj_pattern_0356);

        /* LA898/LA89C ($A898/$A89C, bank 0D): initialize zfd=4, then repeatedly call
         * LC0AB until (z1c&3)==0 has occurred 4 times; each hit invokes LA8B0 first. */
        void mm2_loop_la898(uint8_t *z1c,
                             uint8_t *zfd,
                             MM2StepFn step_lc0ab,
                             MM2StepFn step_la8b0,
                             void *user);

        /* LA8FF/LA91D ($A8FF/$A91D, bank 0D): descend X/Y together and update
         * object pattern bytes using a +0x10 ramp toward table_aef9, with a special
         * nibble-reseed path when the current pattern is 0x0F. */
        void mm2_pattern_step_la8ff(uint8_t *obj_pattern_0356,
                                     const uint8_t *table_aef9,
                                     uint8_t x_start,
                                     uint8_t y_start,
                                     uint8_t stop_after_dex);

        /* LA8FB ($A8FB, bank 0D): call mm2_pattern_step_la8ff and return.
         * ROM: jsr $A8FF; rts */
        void mm2_pattern_step_la8fb(uint8_t *obj_pattern_0356,
                                     const uint8_t *table_aef9,
                                     uint8_t x_start,
                                     uint8_t y_start,
                                     uint8_t stop_after_dex);

        /* LA8EC ($A8EC, bank 0D): wrapper that invokes LA8FF for [7..5] and [31..16]
         * using matching Y seeds from table_aef9. */
        void mm2_pattern_step_la8ec(uint8_t *obj_pattern_0356,
                                     const uint8_t *table_aef9);

        /* LA98B ($A98B, bank 0D): load descriptor index via table_afbd, then copy
         * [tile_hi, tile_lo, length, payload[length]] from table_af39 into 03B6/03B7/
         * z47/03B8. */
        void mm2_load_descriptor_la98b(uint8_t *x_io,
                                        const uint8_t *table_afbd,
                                        size_t table_afbd_len,
                                        const uint8_t *table_af39,
                                        size_t table_af39_len,
                                        uint8_t *buf_03b6,
                                        uint8_t *buf_03b7,
                                        uint8_t *z47,
                                        uint8_t *buf_03b8,
                                        size_t buf_03b8_len);

        /* LA9B2 ($A9B2, bank 0D): initialize z20/z1f/z22 and copy 0x22 bytes from
         * table_aef7 into 0354, then call L8473 and LA51D hooks. */
        void mm2_init_la9b2(uint8_t a_in,
                             uint8_t *z1f,
                             uint8_t *z20,
                             uint8_t *z22,
                             uint8_t *buf_0354,
                             size_t buf_0354_len,
                             const uint8_t *table_aef7,
                             size_t table_aef7_len,
                             MM2StepFn step_l8473,
                             MM2StepFn step_la51d,
                             void *user);

        /* LA927 ($A927, bank 0D): build a 4-sprite block into 0230 using lb099 with
         * offsets from table_affb/table_lb014 keyed by 06A0, update 036C and 022D, then
         * write per-slot Y visibility bytes into 0201 from 0420 presence flags. */
        void mm2_build_sprite_block_la927(uint8_t z06a0,
                                           uint8_t z1c,
                                           uint8_t z0680,
                                           const uint8_t *table_affb,
                                           size_t table_affb_len,
                                           const uint8_t *table_lb014,
                                           size_t table_lb014_len,
                                           const uint8_t *table_lb099,
                                           size_t table_lb099_len,
                                           const uint8_t *table_lb091,
                                           size_t table_lb091_len,
                                           uint8_t *buf_0230,
                                           size_t buf_0230_len,
                                           uint8_t *buf_0201,
                                           size_t buf_0201_len,
                                           const uint8_t *buf_0420,
                                           size_t buf_0420_len,
                                           uint8_t *buf_036c,
                                           uint8_t *buf_022d,
                                           uint8_t *z08,
                                           uint8_t *z09);

        /* LAA25 ($AA25, bank 0D): fill 25 OAM entries at 0200 using table_affb/lb014
         * with +4 position bias and fixed tile/attr bytes [0x0F, 0x00]. */
        void mm2_fill_oam_laa25(uint8_t *buf_0200,
                                 size_t buf_0200_len,
                                 const uint8_t *table_affb,
                                 size_t table_affb_len,
                                 const uint8_t *table_lb014,
                                 size_t table_lb014_len);

        /* LA6D3 ($A6D3, bank 0D): search slots 2..14 for first free object (0400==0),
         * then initialize type/state fields and position seed. */
        void mm2_spawn_slot_la6d3(uint8_t type_value,
                                   uint8_t *buf_0400,
                                   size_t buf_0400_len,
                                   uint8_t *buf_0440,
                                   size_t buf_0440_len,
                                   uint8_t *buf_04a0,
                                   size_t buf_04a0_len,
                                   uint8_t *buf_04c0,
                                   size_t buf_04c0_len);

/* LA61B ($A61B, bank 0D): advances active object slots [2..14] by 0660/0640,
 * despawns overflowed entries, conditionally updates slots 0/1 with wrap/spawn,
 * then advances shared velocity and accumulator state. */
void mm2_step_objects_la61b(uint8_t *buf_0400,
                                                         size_t buf_0400_len,
                                                         uint8_t *buf_0440,
                                                         size_t buf_0440_len,
                                                         uint8_t *buf_04a0,
                                                         size_t buf_04a0_len,
                                                         uint8_t *buf_04c0,
                                                         size_t buf_04c0_len,
                                                         uint8_t *z22,
                                                         uint8_t zae,
                                                         uint8_t *z0640,
                                                         uint8_t *z0660,
                                                         uint8_t *buf_04b0,
                                                         uint8_t *buf_0450);

                    /* LA6F7 ($A6F7, bank 0D): calls L8473, then iterates object slots 2..14 and
                     * emits metasprite quads into 0200 using table_aae3 offsets/tiles/attrs.
                     * Type==1 uses 12 quads from base 0x00, others use 4 quads from base 0x30. */
                    void mm2_emit_object_oam_la6f7(uint8_t *oam_cursor,
                                                              const uint8_t *buf_0400,
                                                              size_t buf_0400_len,
                                                              const uint8_t *buf_0440,
                                                              size_t buf_0440_len,
                                                              const uint8_t *buf_04a0,
                                                              size_t buf_04a0_len,
                                                              uint8_t *buf_0200,
                                                              size_t buf_0200_len,
                                                              const uint8_t *table_aae3,
                                                              size_t table_aae3_len,
                                                              MM2StepFn step_l8473,
                                                              void *user);

                            /* LA75F ($A75F, bank 0D): choose a frame stream by 0410 and emit quads into
                             * 0200 at oam_cursor using 04B0/0450 as base position. Offscreen rows write
                             * only Y=0xF8 and still advance stream by 4 bytes. */
                            void mm2_emit_scroll_oam_la75f(uint8_t mode_0410,
                                                            uint8_t *oam_cursor,
                                                            uint8_t scroll_x_low_04b0,
                                                            uint8_t scroll_x_high_0450,
                                                            const uint8_t *const *frame_ptrs,
                                                            size_t frame_ptrs_len,
                                                            const size_t *frame_lens,
                                                            uint8_t *buf_0200,
                                                            size_t buf_0200_len);

                                            /* LA4AD ($A4AD, bank 0D): setup wrapper and timed animation sequence around
                                             * LA9EA/LC0AB/LA898/L8473/LA9CC/LA8D4/LA52D with conditional 4-byte block
                                             * copies from table_lb0d1 into 0200 based on rotating bits from z01/z02. */
                                            void mm2_sequence_la4ad(uint8_t z02_in,
                                                            uint8_t z04_in,
                                                            uint8_t *z01,
                                                            uint8_t *z02,
                                                            uint8_t *z9a,
                                                            uint8_t *z9b,
                                                            uint8_t *za7,
                                                            uint8_t *zfd,
                                                            uint8_t *zfe,
                                                            uint8_t *buf_0200,
                                                            size_t buf_0200_len,
                                                            const uint8_t *table_lb0d1,
                                                            size_t table_lb0d1_len,
                                                            MM2StepFn step_la9ea,
                                                            MM2StepFn step_lc0ab,
                                                            MM2StepFn step_la898,
                                                            MM2StepFn step_l8473,
                                                            MM2StepFn step_la9cc,
                                                            MM2StepFn step_la8d4,
                                                            MM2StepFn step_la52d,
                                                            void *user);

/* LA311/LA319 ($A311/$A319, bank 0D): initialize zfd/z9a/z9b to 0, then loop
 * on LA319 until ($27&0x3C)&0x08 becomes set (LA350 branch point). */
void mm2_loop_la311(uint8_t *zfd,
                     uint8_t *z9a,
                     uint8_t *z9b,
                     const uint8_t *z1c,
                     const uint8_t *z27,
                     uint8_t *buf_0200,
                     size_t buf_0200_len,
                     const uint8_t *table_lafc7,
                     size_t table_lafc7_len,
                     MM2StepValueFn step_lc051,
                     MM2StepFn step_lc0ab,
                     void *user,
                     uint8_t *out_fd_on_exit);

            /* LA3D4 ($A3D4, bank 0D): internal sublabel that stores A into $06A0 before
             * falling through to LA3DE loop body. */
            void mm2_store_za06a0_la3d4(uint8_t value,
                             uint8_t *z06a0);

/* ── Batch 22: password-screen inner loop and invalid-path animation ──────── */

/* LA415 ($A415, bank 0D): password validation pass (shared).
 * Extracted from the LA389 inner loop so the per-frame title-menu model and the
 * blocking mm2_password_input_la389 share ONE implementation of the check.
 * Scans the 25-cell grid ($0420) starting from the first filled cell among the
 * first four rows-of-entry, walks 20 entries folding each filled cell's bit
 * (table_lb0a9) into byte scratch[table_lb0bd] (2 bytes), and reports validity.
 *   buf_0420   : 25 grid-cell flags (0=empty, non-zero=filled).
 *   out_z02    : scratch byte 0 (weapon bitmask; used by mm2_sequence_la4ad).
 *   out_z04    : index of first filled cell (used by mm2_sequence_la4ad).
 * Returns true  → password valid  ((scratch[0] | scratch[1]) == $FF).
 * Returns false → password invalid. */
bool mm2_password_validate_la415(const uint8_t *buf_0420,
                                 size_t         buf_0420_len,
                                 const uint8_t *table_lb0a9,
                                 size_t         lb0a9_len,
                                 const uint8_t *table_lb0bd,
                                 size_t         lb0bd_len,
                                 uint8_t       *out_z02,
                                 uint8_t       *out_z04);


/* LA389 ($A389, bank 0D) / LA3DE ($A3DE, bank 0D): password-input inner loop.
 * Implements the main input phase of the password-entry screen:
 *   • directional pad with auto-repeat (timer in zfe_repeat_timer / $FE)
 *   • A button fills current cell ($0420,x); B button clears it
 *   • loops (jsr LA927 + jsr LC0AB) until all 9 cells are filled
 *   • then runs the 20-entry validation pass over the LB0A9/LB0BD tables
 * Returns true  → password accepted; caller should call mm2_sequence_la4ad.
 * Returns false → password rejected; caller should call mm2_invalid_la468
 *                 then restart from mm2_loop_la311.
 * LA3DE is a sub-entry that skips the initial directional-repeat check on
 * the very first call; both entry points are modeled by this single function.
 * out_z02: password data byte (used by mm2_sequence_la4ad as z02_in).
 * out_z04: index of first filled cell (used by mm2_sequence_la4ad as z04_in). */
bool mm2_password_input_la389(uint8_t       *z06a0,
                               uint8_t       *buf_0420,
                               size_t         buf_0420_len,
                               uint8_t       *z0680,
                               uint8_t       *zfe,
                               const uint8_t *z27,
                               const uint8_t *z23,
                               const uint8_t *z25,
                               const uint8_t *table_lb02d,
                               size_t         lb02d_len,
                               const uint8_t *table_lb046,
                               size_t         lb046_len,
                               const uint8_t *table_lb05f,
                               size_t         lb05f_len,
                               const uint8_t *table_lb078,
                               size_t         lb078_len,
                               const uint8_t *table_lb0a9,
                               size_t         lb0a9_len,
                               const uint8_t *table_lb0bd,
                               size_t         lb0bd_len,
                               MM2StepValueFn step_lc051,
                               MM2StepFn      step_la927,
                               MM2StepFn      step_lc0ab,
                               void          *user,
                               uint8_t       *out_z02,
                               uint8_t       *out_z04);

/* LA468 ($A468, bank 0D): invalid-password animation sequence.
 * ROM: [ldx #$02; jsr LA98B]; wait $7D frames; [ldx #$03; jsr LA98B];
 *      jsr LA898; jsr L8473; jsr LAA09; jsr LA8D4; wait $7D frames;
 *      jsr LA898; [ldx #$00; jsr LA98B; jsr LC0AB]; [ldx #$01; jsr LA98B; jsr LC0AB];
 *      jsr LA8D4; jmp LA311 (restart — handled by caller).
 * step_la98b: called with the ldx value as `value` parameter (0/1/2/3). */
void mm2_invalid_la468(MM2StepValueFn step_la98b,
                        MM2StepFn      step_lc0ab,
                        MM2StepFn      step_la898,
                        MM2StepFn      step_l8473,
                        MM2StepFn      step_laa09,
                        MM2StepFn      step_la8d4,
                        void          *user);

            /* LB1D5 ($B1D5, bank 0D): calls LA52D, pops caller-saved A from stack into
             * z2a, sets za8 to 3, and returns. The popped value is supplied explicitly. */
            void mm2_finish_lb1d5(uint8_t popped_a,
                                   uint8_t *z2a,
                                   uint8_t *za8,
                                   MM2StepFn step_la52d,
                                   void *user);

            /* LBA24 ($BA24, bank 0D): blank one 32-tile row -- set $47 = $20, fill
             * $03B8[0..$1F] with `fill` (the ROM's A at the call site, always the
             * credits font's blank tile #$20), then LC0AB. */
            void mm2_init_loop_lba24(uint8_t *z47,
                                     uint8_t fill,
                                     uint8_t *buf_03b8,
                                     MM2StepFn step_lc0ab,
                                     void *user);

            /* LBD34 ($BD34, bank 0D): Polling loop that repeatedly calls LC0AB until
             * (z1C & 0x07) becomes 0. */
            void mm2_poll_lbd34(const uint8_t *z1c,
                                MM2StepFn step_lc0ab,
                                void *user);

            /* LBDAB ($BDAB, bank 0D): Delay loop that calls LC0AB 125 times (zFD = 0x7D).
             * Stores/updates zFD and loops until it reaches 0. */
            void mm2_delay_lbdab(uint8_t *zfd,
                                 MM2StepFn step_lc0ab,
                                 void *user);

            /* LBDB7 ($BDB7, bank 0D): Clears 32-byte buffer at 0x03B8, initializes
             * a 16-bit pointer at 0x03B6-07 to (0xAB, 0x24), then loops 9 times,
             * incrementing pointer by 0x20 each iteration, setting z47=0x0F, and calling LC0AB. */
            void mm2_pointer_loop_lbdb7(uint8_t *buf_03b8,
                                        uint8_t *ptr_lo,
                                        uint8_t *ptr_hi,
                                        uint8_t *z47,
                                        uint8_t *zfd,
                                        MM2StepFn step_lc0ab,
                                        void *user);

            /* LBD22 ($BD22, bank 0D): Initialize three bytes at 0x03B6-B8 to (0x24, 0xCD, 0x94)
             * and increment z47. */
            void mm2_init_pointer_lbd22(uint8_t *ptr_lo,
                                        uint8_t *ptr_hi,
                                        uint8_t *buf_03b8,
                                        uint8_t *z47);

            /* LB9E0 ($B9E0, bank 0D): Table lookup with conditional index adjustment.
             * Reads index from z06A0, optionally increments based on zFF bit, loads 2 bytes
             * from table at offset (index*2), writes to both 0x0368 and 0x0370 buffers. */
            void mm2_table_fill_lb9e0(const uint8_t *z06a0,
                                      const uint8_t *zff,
                                      const uint8_t *table_lba6f,
                                      uint8_t *buf_0368,
                                      uint8_t *buf_0370);

            /* LB9FF ($B9FF, bank 0D): Table lookup with early exit check and conditional index adjustment.
             * Reads index from z06A0 (exits if 0), optionally decrements based on zFF bit, calculates
             * offset as (index*4 + index*8 = index*12), loads 12 bytes from table_LBA33, writes to 0x0356. */
            void mm2_table_fill_lb9ff(const uint8_t *z06a0,
                                      const uint8_t *zff,
                                      const uint8_t *table_lba33,
                                      uint8_t *buf_0356);

            /* LBDEC ($BDEC, bank 0D): Small sequencer around LBD34/LBD22.
             * Waits on frame gates, initializes pointer bytes, copies $0420 -> $03B8,
             * adjusts pointer high byte, and performs a final LC0AB step. */
            void mm2_sequence_lbdec(const uint8_t *z1c,
                                    uint8_t *z47,
                                    const uint8_t *z2a,
                                    const uint8_t *buf_0420,
                                    uint8_t *ptr_lo,
                                    uint8_t *ptr_hi,
                                    uint8_t *buf_03b8,
                                    MM2StepFn step_lc0ab,
                                    void *user);

            /* LBD3E ($BD3E, bank 0D): Table-stream sequencer.
             * Uses A as a nibble-scaled table selector into table_BE1A, initializes
             * 0x03B6/0x03B7, then performs 14 frame-gated writes to 0x03B8 while
             * incrementing z47 and pointer high byte each iteration. */
            void mm2_sequence_lbd3e(uint8_t selector_a,
                                    const uint8_t *z1c,
                                    uint8_t *z47,
                                    const uint8_t *buf_0420,
                                    uint8_t *ptr_lo,
                                    uint8_t *ptr_hi,
                                    uint8_t *buf_03b8,
                                    const uint8_t *table_be1a,
                                    MM2StepFn step_lc0ab,
                                    void *user);

            /* L9AC8 ($9AC8, bank 0D): Descriptor-driven metasprite emitter for one object slot.
             * Selects a descriptor pointer from L9BD3/L9BDE by object type, then emits quads
             * into OAM at z00 cursor. If X high-byte carry is non-zero, writes Y=0xF8 and does
             * not advance the OAM cursor for that quad. */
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
                                           size_t buf_0200_len);

                        /* L83D5 ($83D5, bank 0D): Advances z0680/z06A0 animation state from stage-indexed
                         * tables, selects a descriptor pointer via L8799/L87ED/L8816, then emits sprite quads
                         * into OAM from that descriptor using base object X/Y coordinates. */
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
                                                                                 size_t buf_0200_len);

                                                          /* L9B27/L9B43 ($9B27/$9B43, bank 0D): Intro sequence.
                                                           * Fills 0x0356 with 0x0F, sets zae=2, runs LA51D/L9A1D hooks, then loops on LC0AB
                                                           * while paging 0x20-byte chunks from table_L9E87 every 8 ticks until 0x60 bytes shown.
                                                           * Plays track 0x11 via LC051, executes two 0xA0-frame waits, then clears OAM via L8473. */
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
                                                                             void *user);

                                                    /* L9945/L9981 ($9945/$9981, bank 0D): Shared staged OAM/animation sequence.
                                                     * Copies 0x20 bytes from L9BB3 to 0x0356, blinks 0x0366 while waiting, runs
                                                     * an initial 0x3E-frame L9A63 phase, then loops at L9981 with periodic track 0x28
                                                     * pushes and fd step-ups until table_L9DA9[z2a] is reached. Finishes with a 0x7D-frame
                                                     * hold, LA52D reset, clears zae, and bankswitches via LC05D(0x0E). */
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
                                                                            void *user);

                                                    /* L99E5 ($99E5, bank 0D): Clears OAM, then emits object descriptors for slots 0..2
                                                     * via L9AC8 while threading the OAM cursor through z00. */
                                                    void mm2_emit_three_objects_l99e5(uint8_t *z00,
                                                                                      MM2StepFn step_l8473,
                                                                                      MM2StepValueFn step_l9ac8,
                                                                                      void *user);

                                                    /* LB8F9 ($B8F9, bank 0D): Clears OAM and renders phase-dependent sprite rows.
                                                     * For z06a0==5 and z06a0>=4 paths, dispatches LD627 with selected phase value.
                                                     * For z06a0<4 path, runs LD624, updates motion accumulators, picks tile from
                                                     * LBAB3/LBAC3, then emits 0x16 quads into OAM from LBA87/LBA9D. */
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
                                                                            void *user);

                                                    /* LB224 ($B224, bank 0D): Multi-phase title/sequence helper.
                                                     * Initializes state masks in 0x0420, emits OAM blocks/tables, conditionally writes
                                                     * 12 groups of 4 bytes into 0x02A4 based on rotated z9a/z9b bits, then enters a
                                                     * frame wait loop on (z27 & 1). Finishes with track 0x42 push and LA898/L8473/LAA09. */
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
                                                                            void *user);

                                                    /* LB175/LB17C ($B175/$B17C, bank 0D): Shared control loop.
                                                     * Entry at LB175 performs LA8D4 and clears zfd. Loop watches z27 bits, updates
                                                     * zfd with wrap behavior, refreshes first OAM quad from LB1E9/LB1ED tables, calls
                                                     * LC0AB each frame, and branches to LB224 or LB1D5 paths when bit3 is set. */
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
                                                                        void *user);

                                                    /* LBBC9/LBBDD/LBC27/LBC4E ($BBC9/$BBDD/$BC27/$BC4E, bank 0D): Shared state loop.
                                                     * Seeds 0x02FC..0x02FF and 0x0374, loops on z27 transitions with LC0AB pacing,
                                                     * conditionally dispatches LB224 and LD624, then performs a 5-step reveal by blending
                                                     * 0x0700 backup nibbles into 0x0356 before returning to LBBC9 or exiting via LA52D. */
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
                                                                        void *user);

                                                    /* LBC62 ($BC62, bank 0D): Multi-phase sequence with two 0x7D-frame timed loops.
                                                     * Initializes UI/OAM state, performs BD3E/BDAB/BDB7 phases around LD624/BDEC,
                                                     * and animates 0x0368/0x0369/0x0370/0x0371 from LBF5A/LBF5B under LC0AB pacing. */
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
                                                                            void *user);

                                                    /* LBB07/LBB2C ($BB07/$BB2C, bank 0D): Shared setup/animation sequence.
                                                     * Restores z2a from caller-pushed A, runs pattern descent pacing, performs
                                                     * BD34/BD22/BD3E staging, optional BC62 branch via C281[z2a], then hands off
                                                     * to LBBC9 cluster. */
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
                                                                            void *user);

                                                    /* LB86C ($B86C, bank 0D): Countdown-driven sequence with staged transitions.
                                                     * Runs D637/8358/C0AB per tick while decrementing FE:FD; at terminal phase,
                                                     * advances scripted windows via BA24, then enters D642/D64D polling until
                                                     * z06a0==0x3C and z22==0 before waiting for (z27 & 0x08) and finishing at A52D. */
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
                                                                            void *user);

/* ============================================================================
 * Mass-lifted JSR+RTS wrappers (auto-generated batch)
 * ============================================================================*/

/* -- Bank 0B -- */
/* L813A ($813A, bank 0B): JSR $C051; rts */
void mm2_track_push_l813a(MM2FrameState *frame, uint8_t track);
/* L8996 ($8996, bank 0B): JSR $C051; rts */
void mm2_track_push_l8996(MM2FrameState *frame, uint8_t track);
/* L8F76 ($8F76, bank 0B): JSR $C051; rts */
void mm2_track_push_l8f76(MM2FrameState *frame, uint8_t track);
/* L9365 ($9365, bank 0B): JSR $C051; rts */
void mm2_track_push_l9365(MM2FrameState *frame, uint8_t track);
/* L9E2C ($9E2C, bank 0B): JSR $C051; rts */
void mm2_track_push_l9e2c(MM2FrameState *frame, uint8_t track);
/* L9F96 ($9F96, bank 0B): JSR $C051; rts */
void mm2_track_push_l9f96(MM2FrameState *frame, uint8_t track);
/* LA0A5 ($A0A5, bank 0B): JSR $C051; rts */
void mm2_track_push_la0a5(MM2FrameState *frame, uint8_t track);
/* LA12A ($A12A, bank 0B): JSR $C051; rts */
void mm2_track_push_la12a(MM2FrameState *frame, uint8_t track);
/* -- Bank 0E -- */
/* L95AD ($95AD, bank 0E): JSR $998D; rts */
void mm2_sprite_write_l95ad(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t start_y);
/* L9827 ($9827, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l9827(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* L98DF ($98DF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l98df(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* L9FC8 ($9FC8, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_l9fc8(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA150 ($A150, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la150(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA165 ($A165, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la165(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA188 ($A188, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la188(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA304 ($A304, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la304(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA47A ($A47A, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la47a(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA4A2 ($A4A2, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la4a2(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA4BE ($A4BE, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la4be(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA552 ($A552, bank 0E): JSR $F159; rts */
uint8_t mm2_spawn_obj_la552(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t type_a, const MM2GameFrameCallbacks *cbs);
/* LA653 ($A653, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la653(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA72A ($A72A, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la72a(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA7CF ($A7CF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la7cf(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA812 ($A812, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la812(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA873 ($A873, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_la873(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LA9E8 ($A9E8, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_la9e8(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAB85 ($AB85, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lab85(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LABA0 ($ABA0, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_laba0(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAC9D ($AC9D, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lac9d(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAD48 ($AD48, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lad48(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAD9B ($AD9B, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lad9b(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAF48 ($AF48, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_laf48(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LAFDC ($AFDC, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lafdc(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB017 ($B017, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb017(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB0C7 ($B0C7, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb0c7(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB0F2 ($B0F2, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb0f2(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB1FF ($B1FF, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb1ff(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB26E ($B26E, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb26e(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB492 ($B492, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb492(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB4CC ($B4CC, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb4cc(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB540 ($B540, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb540(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB558 ($B558, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb558(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB561 ($B561, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb561(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB5E1 ($B5E1, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb5e1(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB622 ($B622, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lb622(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB6D5 ($B6D5, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb6d5(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB71C ($B71C, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb71c(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB747 ($B747, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb747(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB763 ($B763, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb763(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB814 ($B814, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb814(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB822 ($B822, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb822(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB851 ($B851, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lb851(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LB96D ($B96D, bank 0E): JSR $C051; rts */
void mm2_track_push_lb96d(MM2FrameState *frame, uint8_t track);
/* LBA62 ($BA62, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lba62(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBB06 ($BB06, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbb06(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBBD3 ($BBD3, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbbd3(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBC29 ($BC29, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbc29(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBC75 ($BC75, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbc75(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBC7E ($BC7E, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbc7e(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBCA3 ($BCA3, bank 0E): JSR $EEBA; rts */
bool mm2_object_step_lbca3(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* LBD00 ($BD00, bank 0E): JSR $EFB3; rts */
bool mm2_object_step_lbd00(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot, const MM2GameFrameCallbacks *cbs);
/* -- Bank fixed -- */
/* LC382 ($C382, bank fixed): JSR $C07F; rts */
void mm2_frame_sync_lc382(MM2ResetNmiState *nmi, const MM2ResetNmiIO *io, uint8_t return_bank);
/* LE012 ($E012, bank fixed): JSR $EEEF; rts */
bool mm2_object_step_le012(MM2FrameState *frame, uint8_t slot);
/* LE074 ($E074, bank fixed): JSR $EEEF; rts */
bool mm2_object_step_le074(MM2FrameState *frame, uint8_t slot);

/* ============================================================
 * Batch 2 declarations (2026-06-24)
 * ============================================================*/
void    mm2_boss_slot_init_la10c(MM2FrameState *frame, uint8_t type_a);
void    mm2_frame_parity_l9e6d(MM2ResetNmiState *nmi, uint8_t *buf_0370);
void    mm2_boss_anim_tick_la118(MM2FrameState *frame, MM2ResetNmiState *nmi);
void    mm2_boss_sfx_l9382(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t *buf_0366);
void    mm2_cond_asl_la929(MM2FrameState *frame);
void    mm2_cond_asl_le97f(MM2FrameState *frame);
void    mm2_dir_sync_l87f2(MM2FrameState *frame, uint8_t z23);
uint8_t mm2_scroll_cull_le4e9(MM2FrameState *frame, uint8_t slot);
void    mm2_bg_load_lde18(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t y_idx, uint8_t *buf_0367, uint8_t *buf_0369);
void    mm2_boss_yvel_l8fc9(MM2FrameState *frame);
void    mm2_slot_clone_init_le4ff(MM2FrameState *frame, uint8_t slot_src, uint8_t y_type);
void    mm2_dispatch_vel_l889e(MM2FrameState *frame, uint8_t z3e, uint8_t z3f, uint8_t *out_z42);
void    mm2_hitbox_dir_scan_le3ed(MM2FrameState *frame, uint8_t slot, uint8_t z01, uint8_t z02, uint8_t *z03);
uint8_t mm2_enemy_drop_lf25a(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_move_la157(MM2FrameState *frame, uint8_t z03_dir);
void    mm2_aim_vel_la3a3(MM2FrameState *frame, uint8_t slot, uint8_t y_dir_flags, uint8_t z00, uint8_t z_lo8, uint8_t z_hi9);
uint8_t mm2_find_secondary_la22d(const MM2FrameState *frame, uint8_t type_a);
void    mm2_boss_step_l9cd8(MM2FrameState *frame, MM2ResetNmiState *nmi);
void    mm2_facing_dist_la209(MM2FrameState *frame);
void    mm2_pattern_fill_l9d46(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* Batch 3: Boss contact / update chain */
void    mm2_boss_contact_la52d(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_update_la14f(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_aim_setup_la38c(MM2FrameState *frame, uint8_t slot, uint8_t z_lo8, uint8_t z_hi9);
void    mm2_boss_init_l8b74(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t x_idx);

/* Batch 4: Boss spawn + boss shot spawn chain */
void    mm2_boss_spawn_la451(MM2FrameState *frame, MM2ResetNmiState *nmi);
void    mm2_boss_shot_init_la359(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t type_a, uint8_t slot, const MM2GameFrameCallbacks *cbs);
uint8_t mm2_boss_shot_spawn_la352(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t type_a, const MM2GameFrameCallbacks *cbs);

/* Batch 5: Boss wall-collision + contact chain (LA59D/LA146/LCC63/LA249/LA2D4) */
uint8_t mm2_hitbox_wallscan_lcc63(MM2FrameState *frame, uint8_t z08, uint8_t z09, uint8_t z0a);
bool    mm2_boss_hitscan_la59d(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs);
bool    mm2_boss_contact_la146(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_y_wall_la249(MM2FrameState *frame, uint8_t z01, uint8_t z02);
void    mm2_boss_wall_check_la2d4(MM2FrameState *frame, uint8_t z01, uint8_t z02);
void    mm2_boss_tick_l84d9(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_tick_l8636(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_tick_l8771(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
void    mm2_boss_tick_l890e(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);
uint8_t mm2_boss_tick_l8ae4(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);

/* Batch 6: Boss-phase frame dispatch (L8003) + shared intro (L80D3) + Woodman
 * AI (L82E3).  mm2_boss_frame_dispatch_l8003 is the real L8003 handler the
 * frontend zone_update_l8003 callback must invoke each frame during a boss
 * battle (it advances zb1_stage 1 -> 2 during the intro, unblocking the boss
 * zone-load loop). */
void    mm2_boss_frame_dispatch_l8003(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs);

/* Batch 6: LA59D dispatch targets — per-boss-type attack handlers (bank 0B) */
bool mm2_boss_attack_la601(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la65a(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la6ce(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la725(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la789(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la7e0(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la854(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la8b6(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
bool mm2_boss_attack_la91b(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t hit_slot);
/* LA5EE dispatch: routes to the correct per-boss handler; use as boss_attack_la59d callback. */
bool mm2_boss_attack_dispatch_la5ee(MM2FrameState *frame, MM2ResetNmiState *nmi, const MM2GameFrameCallbacks *cbs, uint8_t boss_type, uint8_t hit_slot, void *user);

/* mm2_obj_type_dispatch_l92f0 — ROM L92F0/L9370 object-type dispatch table.
 * Implements MM2ObjectHandlerFn; cast user to (const MM2GameFrameCallbacks *).
 * Usage: set cbs->obj_update_handler = mm2_obj_type_dispatch_l92f0;
 *        set cbs->user               = (void *)cbs;
 * All ROM object types are lifted; types not dispatched by this table are
 * no-ops (see the mm2_object_update_l925b wiring_audit gap note for the
 * $40-$74 / $7C-$7F stage-object-stepper family). */
void mm2_obj_type_dispatch_l92f0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, void *user);

/* ── Batch 9: Boss arena gameplay (bank 0E + fixed bank) ─────────────────────
 * Boss arena routines: scroll camera, floor/wall probes, physics, hit-scan.
 * All fully unlocked (no stubs). Added 2026-07-XX. */

/* LD3E0 ($D3E0, fixed): secondary object initializer — copies type/flags/vel/hitbox
 * from ROM tables LD44F..LD4CD using src_y as table index into dst_x slot. */
void    mm2_spawn_secondary_ld3e0(MM2FrameState *frame, uint8_t src_y, uint8_t dst_x);

/* L8A20 ($8A20, bank 0E): 3-probe Y-axis hitbox scanner.
 * Probes 3 Y offsets relative to boss Y ($04A0/$F9) using LCBA2 hitbox scan.
 * probe_x / probe_x_page are the X position for the hitbox check (set by caller).
 * Writes z32_col0/z33_col1/z34_col2; may update z37_boss_dir, z2c_stage_clear;
 * may tail-call mm2_stage_restart_lc10b. Sets frame->z00_col_result. */
void    mm2_arena_probe_l8a20(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               uint8_t probe_x, uint8_t probe_x_page);

/* L8DF5 ($8DF5, bank 0E): advance scroll camera right by z00_col_result pixels.
 * Guard: ($0460 − $1F) < $80 → returns immediately (boss not far enough right).
 * Clamps to z15_arena_right_bound; emits up to $01 nametable columns via LC96B.
 * Modifies z1f_scroll_x_lo, z20_scroll_x_hi, z1e_scroll_acc, z16/z17/z18/z19/z1a/z1b. */
void    mm2_arena_scroll_right_l8df5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                      const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* L8E65 ($8E65, bank 0E): advance scroll camera left by z00_col_result pixels.
 * Guard: ($0460 − $1F) >= $80 → returns immediately (boss not far enough left).
 * Clamps to z14_arena_left_bound; emits up to $01 nametable columns via LC96B.
 * Modifies z1f_scroll_x_lo, z20_scroll_x_hi, z1e_scroll_acc, z16/z17/z18/z19/z1a/z1b. */
void    mm2_arena_scroll_left_l8e65(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* L8A84 ($8A84, bank 0E): 3-probe floor/wall collision using LCBC3.
 * Sets z30_grav_lo/z31_grav_hi/z3b_phy_lo/z3c_phy_hi from physics tables;
 * sets z35_hit_flag; may spawn type-$0E object via LD3E0/LF159; updates z39_floor_ctr. */
void    mm2_arena_floor_probe_l8a84(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     const MM2GameFrameCallbacks *cbs);

/* L8C6A ($8C6A, bank 0E): 2-probe X-axis LCBA2 hitbox scan at (boss_x ± 7).
 * z0a / z0b: Y probe coordinates set by caller (computed from boss Y ± $0C).
 * Outputs: z32_col0, z33_col1, z40_dispatch_flag, zaf_dispatch_aux, z4f/z50;
 * may update z35_hit_flag, z37_boss_dir, z2c_stage_clear;
 * may tail-call mm2_stage_restart_lc10b. */
void    mm2_arena_hcol_l8c6a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               uint8_t z0a, uint8_t z0b);

/* L880D ($880D, bank 0E): boss X velocity update.
 * Reads L890C/L8917 velocity tables indexed by z2c_stage_clear phase;
 * modifies obj_xvel_hi_0600[0] / obj_xvel_lo_0620[0], z3e_dist_lo / z3f_dist_hi,
 * z40_dispatch_flag, zaf_dispatch_aux, z4f_dispatch_lo / z50_dispatch_hi, z42_facing_latch.
 * z23: live joypad-1 byte (bits 7:6 = up/down). */
void    mm2_boss_vel_l880d(MM2FrameState *frame, uint8_t z23);

/* L8CF4 ($8CF4, bank 0E): boss-platform hit-scan.
 * Probes boss screen-relative X against secondary slots (z0160) and boss segments ($05A0).
 * Uses z2e_obj_rel_x as Y-base (= old boss Y before velocity update in L8B83).
 * On hit: snaps boss Y ($04A0/$F9), sets z40_dispatch_flag=1, zaf/z4f/z50 (dispatch).
 * Returns true (carry=1) if a platform was found; false (carry=0) if not.
 * On carry=1 with z00==0: L8C65 sets z00_col_result=1 (caller interprets hard stop). */
bool    mm2_boss_hitscan_l8cf4(MM2FrameState *frame);

/* L8B83 ($8B83, bank 0E): boss Y physics with floor/ceiling detection.
 * Saves old Y to z2e (used by L8CF4 as Y-base), applies Y velocity to $04A0/$04C0,
 * tests ceiling/floor direction, calls L8C6A (wall) and L8CF4 (platform) on ceiling,
 * adjusts gravity via z30_grav_lo/z31_grav_hi and z3b_phy_lo/z3c_phy_hi. */
void    mm2_boss_yphys_l8b83(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs);

/* L8922 ($8922, bank 0E): boss/player movement and physics dispatch.
 * Saves old boss X to z2d/z2e, updates boss X via velocity, calls L8A20 (Y-probe);
 * on result: calls L8DF5+L8A84 (scroll right) or L8E65+L8A84 (scroll left).
 * Also handles left-arena-boundary stop. Writes z37_boss_dir, z00_col_result. */
void    mm2_boss_physics_l8922(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *nmi_io,
                                const MM2GameFrameCallbacks *cbs,
                                const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* ── Batch 10: Bank 0E boss intro/turn + arena setup (bank 0E + fixed bank) ─
 * Routines: LCA16, LDA51, L879B, L83DF, L8416, L907D, L9185, L90C9
 * ─────────────────────────────────────────────────────────────────────────── */

/* LCA16 ($CA16, fixed): compute NMI background tile/attribute update packet from
 * z39_floor_ctr + z20_scroll_x_hi + obj_x_page_0440[0] + zone ROM data at $8400,$8500.
 * Writes nmi_ld181_base_0300/0301, nmi_ld181_attr_0312/0313, nmi_ld181_stream_0302[0..3],
 * nmi_ld181_attr_mask_0314, nmi_ld181_attr_bits_0315[0..1]; sets z1b_stream_slot=$80. */
void mm2_vram_update_lca16(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* LDA51 ($DA51, fixed): sub-weapon boss-hit dispatch.
 * Guard: if zf9_player_blink != 0 → return true (carry=1, no hit).
 * Guard: if za9 != 0 AND z9b_energy_table[za9] == 0 → return true.
 * Else: dispatch via LDCB8/LDCC4 table[za9] (modeled: return false = hit processed). */
bool mm2_subweapon_dispatch_lda51(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* L879B ($879B, bank 0E): boss direction flip + turn scroll.
 * Reads z23 (joypad1) and z35_hit_flag; if joypad has left/right and z35 allows:
 *   snaps boss X to tile boundary, calls L8DF5 or L8E65 (scroll), flips facing bit,
 *   calls LD3A8, then does non-local return (models pla;pla;jmp L86BC as return true).
 * Returns true = non-local exit occurred (callers must propagate); false = normal. */
bool mm2_boss_turn_l879b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs,
                          const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* L83DF ($83DF, bank 0E): boss intro — plays track $30, sets z2c=$0B, calls LD3A8,
 * initializes objects (L9220), then loops LCC77+LC07F until obj_anim_06a0[0] == 3. */
void mm2_boss_intro_l83df(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs);

/* L8416 ($8416, bank 0E): streaming wait loop.
 * Loops: mm2_stream_step_lcb0c ($FD/$FE/$2A) + mm2_frame_sync_lc07f
 * until frame->obj_00f0[0x0D] ($FD) >= $60. */
void mm2_frame_wait_l8416(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zone_bank_16k, size_t zone_bank_len,
                           const uint8_t *src_bank_16k,  size_t src_bank_len);

/* L907D ($907D, bank 0E): full-screen column emitter.
 * Emits 64 nametable column pairs via LC96B (with optional LC07F frame sync per pair)
 * and LD11B screen update. Input A = starting column (from caller). */
void mm2_column_fill_l907d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            const uint8_t *zone_bank_16k, size_t zone_bank_len,
                            uint8_t a_col_start);

/* L9185 ($9185, bank 0E): boss entrance/exit scroll animation loop.
 * Reads z37_boss_dir (0=entering, 1=exiting); selects motion tables from L9212-L921E;
 * loops: LCC77 + LCA16 + LCB0C + LC07F; moves boss Y+X each frame by table delta;
 * stops when z39 < 0 or z39==0x3C. Optionally mirrors pos to slot 2 (L91FA). */
void mm2_boss_scroll_anim_l9185(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs,
                                 const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                 const uint8_t *src_bank_16k,  size_t src_bank_len);

/* L90C9 ($90C9, bank 0E): boss scroll direction dispatcher.
 * If z37_boss_dir bit0 set: call L9185 (exit/ceiling animation).
 * Else: call L90D2 → L9115 (pattern fanout), then L9185 loop. */
void mm2_boss_dir_dispatch_l90c9(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs,
                                  const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                  const uint8_t *src_bank_16k,  size_t src_bank_len);

/* ── Batch 11: bank 0B boss gameplay + bank 0E pair ─────────────────────── */

/* L9035 ($9035, bank 0B): boss approach — push audio, spawn shot via LA352,
 * adjust secondary Y, then set up movement via L9053. */
void mm2_boss_approach_l9035(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs);

/* L8EDD ($8EDD, bank 0E): zone scroll left (boss enters from right).
 * Object-init → dec z38/B400-table → column fill → dec obj_x_page_0440[0]
 * → boss_dir_dispatch (L90C9) → dec z20, adjust tile ptrs, frame_sync
 * → second column fill → clear zf9/z42 → LD658 tile-boundary update. */
void mm2_zone_scroll_left_l8edd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2ResetNmiIO *nmi_io,
                                 const MM2GameFrameCallbacks *cbs,
                                 const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                 const uint8_t *src_bank_16k,  size_t src_bank_len);

/* L8F39 ($8F39, bank 0E): zone scroll right (boss enters from left).
 * Object-init → column fill (z15+1) → optional L8F55 audio/OAM loop (z37 bit0)
 * → boss_dir_dispatch → inc z20, frame_sync, column fill (z15+2)
 * → inc z38/B400-table → adjust tile ptrs → optional L8FE6 loop
 * → set z42=0x40 → LD658 tile-boundary update. */
void mm2_zone_scroll_right_l8f39(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2ResetNmiIO *nmi_io,
                                  const MM2GameFrameCallbacks *cbs,
                                  const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                  const uint8_t *src_bank_16k,  size_t src_bank_len);

/* LC808 ($C808, fixed bank): zone-transition boss-spawn + frame loop.
 * Saves zone to $B3, calls mm2_boss_spawn_la451 (bank 0B L8000→LA451),
 * then loops clearing joy inputs and calling L84EE/LDCD0/LD658/LC5A9/L925B/LCC77
 * with frame-pacing and NMI sync, until zb1_stage >= 2. */
void mm2_zone_load_loop_lc808(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* L8278 ($8278, bank 0E): zone scroll boundary dispatcher.
 * Called when z37 != 0. Checks whether scroll position ($1F==0, $20 at left or
 * right zone bound) crossed a boundary; if so triggers L8EDD (left) or L8F39
 * (right) zone-scroll animation; after right scroll, if z20==L906F[zone] calls
 * LC808. On non-boundary non-page path (z1F!=0): if z37==3, sets z2c=1 and calls
 * LC10B (stage restart). Clears z37 on all normal return paths. */
void mm2_zone_boundary_check_l8278(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs,
                                    const uint8_t *zone_bank_16k, size_t zone_bank_len,
                                    const uint8_t *src_bank_16k,  size_t src_bank_len);

/* L9053 ($9053, bank 0B): boss movement setup — set speed params and call
 * mm2_aim_setup_la38c for slot (y_slot + $10).
 * a_hi9 = $09 (speed hi), y_slot = secondary spawn slot. */
void mm2_boss_move_l9053(MM2FrameState *frame, uint8_t a_hi9, uint8_t y_slot);

/* L90C5 ($90C5, bank 0B): boss target-X setup — temporarily overrides player X
 * with y_x460, calls mm2_aim_setup_la38c for slot 1, then sets nmi->z05a7. */
void mm2_boss_setup_l90c5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t y_x460);

/* L910A ($910A, bank 0B): boss proximity check.
 * Computes |obj_y_hi_04a0[0] - obj_y_hi_04a0[1]|. If < 4: call L9035, return
 * true (carry set). Else: return false (carry clear). */
bool mm2_boss_proximity_l910a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2GameFrameCallbacks *cbs);

/* L9165 ($9165, bank 0B): boss contact / death handler.
 * Clamps velocities if Y >= $B0. Sets palette. Calls LA59D (hitscan).
 * On hit: sets death state. Falls through to mm2_boss_velocity_l91a4. */
void mm2_boss_contact_l9165(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs);

/* L91A4 ($91A4, bank 0B): boss velocity apply.
 * Calls LA14F (boss update), adjusts zb5/zb6 by slot-1 Y vel, adjusts
 * zb7/zb8/zb9 by slot-1 X vel based on obj_flags_0420[1] bit6. */
void mm2_boss_velocity_l91a4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs);

/* LAF4C ($AF4C, bank 0E): palette column fill.
 * For 4 iterations: reads table[y_row+i], writes to obj_pattern arrays
 * at column x_col+i across all 5 pattern banks ($0356/$0376/$0386/$0396/$03A6). */
void mm2_pal_col_fill_laf4c(MM2FrameState *frame, uint8_t x_col, uint8_t y_row);

/* ── Batch 13: bank 0B boss pattern/sprite helpers ──────────────────────── */

/* L979B ($979B, bank 0B): update obj_pattern_0356 entries against a threshold table.
 * For each x from x_start down to stop_x+1 (and y from y_start down in sync):
 *   if obj_pattern_0356[x]==0x0F: store table_l97c0[y] & 0x0F
 *   else: store obj_pattern_0356[x]+0x10 if new_val <= table_l97c0[y]; else skip.
 * ROM: sta $00; [loop] lda $0356,x; cmp #$0F; bne ...; lda L97C0,y; and #$0F; jmp store;
 *       clc; adc #$10; cmp L97C0,y; beq/bcs skip; store: sta $0356,x; dex; dey; cpx $00; bne loop */
void mm2_boss_pattern_fill_l979b(MM2FrameState *frame,
                                  MM2ResetNmiState *nmi,
                                  uint8_t stop_x,
                                  uint8_t x_start,
                                  uint8_t y_start,
                                  const uint8_t *table_l97c0,
                                  size_t table_l97c0_len);

/* L97D4 ($97D4, bank 0B): set up NMI sprite-upload state from indexed tables.
 * Loads nmi_ld1df_addr_03b6/03b7 and z47_stream_upload_count from the three tables
 * at x_idx, then fills nmi_ld1df_stream_03b8[0..count-1] with consecutive
 * z05a7_obj_hi values (incrementing z05a7 each step).
 * Increments frame->zb2_step_timer on return.
 * ROM: lda L9A8C,x/sta $03B6; lda L9AA2,x/sta $03B7; lda L9AB8,x/sta $47;
 *       ldy #0; [loop] lda $05A7; sta $03B8,y; inc $05A7; iny; cpy $47; bne loop;
 *       inc $B2; rts */
void mm2_boss_sprite_table_setup_l97d4(MM2FrameState *frame,
                                        MM2ResetNmiState *nmi,
                                        uint8_t x_idx,
                                        const uint8_t *table_l9a8c,
                                        size_t table_l9a8c_len,
                                        const uint8_t *table_l9aa2,
                                        size_t table_l9aa2_len,
                                        const uint8_t *table_l9ab8,
                                        size_t table_l9ab8_len);

/* LB272 ($B272, bank 0E): secondary-object spawn + hitbox/position setup.
 * Uses x_type (ZP $01) to index combined ROM table for div16 inputs and
 * hitbox/position parameters. Spawns type $4D secondary, fills hitbox fields. */
void mm2_spawn_adjust_lb272(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t x_type,
                             const MM2GameFrameCallbacks *cbs);

/* ── Batch 12: fixed-bank helpers + bank 0D AI loop + bank 0B boss ──────── */

/* LD2EF ($D2EF, fixed): pattern palette row fill.
 * asl a twice (a_idx*4), write ROM table[a*4+1..+3] to obj_pattern_0356[17..19]. */
void mm2_pal_row_fill_ld2ef(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t a_idx);

/* LD753 ($D753, fixed): secondary object type init.
 * Searches $0100-$010F for a slot with type==Y. If found returns; else
 * finds free slot via LDA43, fills secondary-object tables from ROM.
 * zone_bank_16k: pointer to current 16KB PRG bank (for $B600-$B900 tables). */
void mm2_sec_obj_type_init_ld753(MM2FrameState *frame,
                                  uint8_t type_y,
                                  const uint8_t *zone_bank_16k);

/* LD7CC ($D7CC, fixed): zone secondary-object slot init.
 * Scans $0130[15..0] for an existing entry with type_y; if found returns.
 * Allocates a free slot via LDA43; fills X/Y/page from zone_bank_16k at
 * $BA00/$BA40/$BA80/$BAC0; calls LD77C; writes $0120/$06D0. */
void mm2_sec_obj_zone_init_ld7cc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  uint8_t type_y, const uint8_t *zone_bank_16k,
                                  const MM2GameFrameCallbacks *cbs);

/* LD658 ($D658, fixed): room tile-boundary streaming update.
 * Switches to zone bank (z2a & 7), builds 16-bit scroll reference, then sweeps
 * z48/z49 (right/left horizontal) and z4c/z4d (down/up vertical) boundary tile
 * counters against zone-bank tables at $B5FF/$B6FF/$B9FF/$BA3F.
 * Left-facing: emit tiles for z48 (LD753) and z4c (LD7CC); scan-only z49/z4d.
 * Right-facing: emit tiles for z49 (LD753) and z4d (LD7CC); scan-only z48/z4c.
 * zone_bank_16k: 16KB PRG bank window for zone (z2a & 7). */
void mm2_scroll_update_ld658(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs,
                              const uint8_t *zone_bank_16k, size_t zone_bank_len);

/* LCCDB ($CCDB, fixed): OAM sprite row hide / restore continuation.
 * Called after LCC77 exit: if carry set skip dec $2B; else dec/BPL loop.
 * When z2a==1: walks OAM $0202 entries OR'ing bit5 (hide). Bankswitch to $0E. */
void mm2_oam_sprite_hide_lccdb(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *nmi_io, bool carry_set);

/* LC3A8 ($C3A8, fixed): multi-slot object init.
 * Initializes slots from x down to (x - z0b - 1), writing obj_flags/type/x/y/vel
 * from ZP scratch registers and ROM velocity tables indexed by Y. */
void mm2_multi_slot_init_lc3a8(MM2FrameState *frame,
                                uint8_t x_slot, uint8_t y_z0b,
                                uint8_t z08_x_hi, uint8_t z09_x_page,
                                uint8_t z0a_y_hi, uint8_t z0b_count);

/* LC5F1 ($C5F1, fixed): sprite-emit with stream-pointer advance.
 * Loads z05a7/z05a9 into z09/z08, calls LC70C for slot Y, then adds $20 to
 * both nmi->nmi_ld1df_addr_03b7 and nmi->z05a7/z05a9, bankswitches to z0b. */
void mm2_sprite_emit_lc5f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io, uint8_t y_slot,
                             uint8_t z0b_bank);

/* L8DF0 ($8DF0, bank 0B): boss immune-timer check.
 * If z05a8_obj_bank nonzero: call boss_update_la14f and return.
 * If zero: call boss_contact_la146; if z02==1 set immune timer ($12). */
void mm2_boss_immune_l8df0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs);

/* LA08B ($A08B, bank 0B): boss death explosion sequence.
 * Advances z05a7_obj_hi through stages $FD/$FE/$FF, decrementing z05a9 count,
 * pushing audio cues, and setting obj_type_0400[0] on completion. */
void mm2_boss_death_la08b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs);

/* ── Batch 20: bank 0B boss phase / scroll / hit-phase ────────────────────── */

/* L8C3E ($8C3E, bank 0B): boss oscillation phase tick.
 * Increments the 16-bit boss-phase counter ($05A7/$05A9 in nmi).  When the lo
 * byte reaches $77 and hi byte is non-zero, resets the counter, toggles
 * z45/z46 direction toggles, and copies 3 bytes from the L8CB5 direction table
 * into obj_pattern_0376[5..7].  Calls boss_update or boss_contact depending on
 * nmi->z05a8_obj_bank, then boss_wall_check. */
void mm2_boss_phase_l8c3e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs);

/* L9563 ($9563, bank 0B): boss scroll / secondary-object attack dispatch.
 * Decrements obj_state_04e0[1] countdown; when it reaches 0, resets to $3F
 * and runs facing-distance-dependent attack logic (close: type-$34 shot setup;
 * far: type-$35 shot spawn with velocity scaled by distance).  Tail runs
 * boss_hitscan; on hit jumps to the shared boss-death tail (L9625). */
void mm2_boss_scroll_l9563(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs);

/* L9A10 ($9A10, bank 0B): boss hit-phase handler.
 * Sets obj_pattern_0356[16] ($0366) to $0F.  Applies flag to
 * obj_flags_0420[1] based on zb1_stage and energy_table[14].
 * Calls boss_hitscan (LA59D); on hit: if zb1 < 4, clears velocity/state and
 * sets z05ab_boss_seq=$0C and zb1=4; else calls boss_slot_init and spawns type-
 * $56 shot.  On hit always jumps to L9625 boss-death tail (shared with L9563).
 * On no hit: calls boss_velocity_l91a4. */
void mm2_boss_hit_phase_l9a10(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *nmi_io,
                                const MM2GameFrameCallbacks *cbs);

/* ── Batch 21: callback-dispatch stubs for bank-0B/0D entry trampolines ───── */

/* L8003 ($8003, bank 0B): bankswitched zone/boss-phase dispatch.
 * ROM: lda #$01; sta $2B; check $AA/$B3; jmp (L8047,y)/$9FD3/L8063.
 * C: dispatch through cbs->zone_update_l8003 callback. */
void mm2_zone_update_l8003(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs);

/* L8079 ($8079, bank 0D): stage-select / next-stage dispatch.
 * ROM: called from LC1F0 after stage clear; jmp to next stage or title.
 * C: dispatch through cbs->stage_select_l8079 callback. */
void mm2_stage_select_l8079(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs);

/* L800C ($800C, bank 0D): game-over entry trampoline.
 * ROM: jmp LB101 (game-over sequence).
 * C: dispatch through cbs->game_ending_l800c callback. */
void mm2_game_over_l800c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io,
                          const MM2GameFrameCallbacks *cbs);

/* LB101 ($B101, bank 0D): Game-Over screen.
 * Shows "GAME OVER" text, presents a 3-option menu (CONTINUE/STAGE SELECT/PASSWORD).
 * Saves and restores frame->z2a_zone.  Sets frame->za8_boss_ctr = 3 on exit.
 * PPU: writes 9 "GAME OVER" tiles to $21CC via nmi_io->ppu_addr_write/ppu_data_write.
 * Returns 0 when the player makes a non-password choice (cursor != 2 + Start).
 * For cursor == 2 (PASSWORD): calls mm2_sequence_lb224 internally and loops.
 * Block until player presses Start. */
uint8_t mm2_game_over_lb101(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs);

/* L800F ($800F, bank 0D): ending / title-return trampoline.
 * ROM: jmp LB6F1 (ending/credits sequence).
 * C: dispatch through cbs->title_return_l800f callback. */
void mm2_title_return_l800f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs);

/* L8012 ($8012, bank 0D): get-weapon / weapon-unlock trampoline.
 * ROM: jmp LBAE0 (get-weapon screen).
 * C: dispatch through cbs->weapon_unlock_l8012 callback. */
void mm2_weapon_unlock_l8012(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs);

/* LB6F1 ($B6F1, bank 0D): Megaman ending — changing-seasons murals + credits.
 * Blocking cutscene: zone $05, 6 seasonal murals, then the credits scroll.
 * bank_0d = mural streams/tables; bank_09 = credits cast CHR (LD64D). */
void mm2_ending_lb6f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                       const MM2ResetNmiIO *nmi_io,
                       const MM2GameFrameCallbacks *cbs,
                       const uint8_t *bank_0d_16k, size_t bank_0d_len,
                       const uint8_t *bank_09_16k, size_t bank_09_len);

/* LBAE0 ($BAE0, bank 0D): get-weapon screen.
 * Displays the weapon-get animation, weapon name, and energy bar, then returns.
 * Uses frame->z2a_zone (saved/restored).  Calls mm2_frame_sync_lc0ab for pacing. */
void mm2_get_weapon_lbae0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bank05_16k, size_t bank05_len);

/* L8015 ($8015, bank 0D): stage-select screen loop.
 * Initialises the stage-select display (PPU nametable, OAM sprites), then
 * runs the cursor/selection menu loop until a valid boss is chosen.
 * On exit: calls mm2_boss_show_l811d to animate the boss intro, then returns.
 *
 * Defeated bosses (bits in frame->z9a_weapon_lo) have their nametable cell
 * cleared; alive bosses have their OAM sprite entries added.
 * Cursor movement plays track $2F; selecting a boss plays track $3A.
 * Special case: if cursor is at slot 0 and all 8 bosses are defeated
 * (z9a_weapon_lo == $FF), z2a is set to 8 and PPU shadows are reset via
 * mm2_ppu_reset_shadow_la52d instead of running the boss-show sequence. */
void mm2_stage_select_l8015(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *io,
                              MM2StageInitReadByteFn read_byte, void *read_user,
                              const uint8_t *bank0d_16k, size_t bank0d_len,
                              uint8_t *chr_out, size_t chr_out_len);

/* L811D ($811D, bank 0D): boss-intro animation loop.
 * Entry: zfd (pointed to by caller) must be 0x30 on entry.
 * Phase A (0x30 frames): scrolls the boss CHR tile address (obj_x_lo_0480 /
 *   obj_x_hi_0460 += 0x20 per frame); when obj_x_lo_0480 wraps to zero,
 *   advances obj_draw_0680[0] by one.  Streams the boss-portrait CHR from PRG
 *   bank obj_x_page_0440[slot] at CPU (obj_x_hi_0460:obj_x_lo_0480) into the
 *   NMI $03B8 buffer (LD1DF uploads to CHR-RAM $0A00+).  read_byte/read_user
 *   supply the ROM bytes; pass NULL to skip the CHR stream (count-only).
 * Phase B: copies pattern tables, sets scroll, waits 0x18 frames with OAM
 *   clear, then calls mm2_boss_pan_l81cd and mm2_boss_textscroll_l8200. */
void mm2_boss_show_l811d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *io,
                          MM2StageInitReadByteFn read_byte, void *read_user,
                          const uint8_t *bank0d_16k, size_t bank0d_len);

/* Boss-body CHR loader for the in-stage boss FIGHT.
 *
 * The ROM streams the boss-room sprite CHR into CHR-RAM $0A00-$0FFF as the
 * player scrolls into the boss corridor (per-room "sprite set" streaming via
 * _load_stage_scrolling / _load_boss_tiles).  That per-room streaming is not
 * modelled in the C port, so the boss body (metasprite tiles $A0-$AD, drawn by
 * mm2_sprite_draw_lcc77) has no CHR at fight time and renders blank.
 *
 * This helper reproduces the exact same 1536-byte (6-page) boss-portrait CHR
 * upload that the stage-select boss reveal (mm2_boss_show_l811d) performs, but
 * writes it straight into a caller-owned CHR-RAM buffer at $0A00 so the fight
 * shows the correct boss.  Source pages come from the same ROM tables the
 * reveal uses (L8671 hi-addr + L86A1 bank), indexed by boss_idx (0-7); during
 * the fight boss_idx == (frame->z2a_zone & 7).  Returns 0 on bad args, else 1.
 *
 * chr_vram must be at least 0x1000 bytes (a full CHR-RAM half); the boss tiles
 * land at chr_vram[0x0A00 .. 0x0FFF].  read_byte/read_user supply ROM bytes. */
/* Boss Gauntlet: enter boss_idx's refight arena directly and run the fight.
 * PORT FUNCTION (no ROM counterpart) -- see the definition for the measured
 * pre-state it establishes and why zone $0C must already be loaded. */
/* MM2_GA_ROOMMAP=<file>: append an ASCII map of the arena's solid tiles. */
void mm2_ga_room_map(const MM2FrameState *frame);
/* BOSS GAUNTLET's exit door (§12 of docs/BOSS_GAUNTLET_PLAN.md): the y a door
 * stands at over the floor under column x (fallback: no floor there), and the
 * door's position while it is out (1) -- the Wily takeover's contact box or a
 * Robot Master room's $7D in secondary slot $0F.  LCC77 draws it there. */
uint8_t mm2_ga_door_floor_y(const MM2FrameState *frame, uint8_t x, uint8_t fallback);
int     mm2_ga_exit_pos(const MM2FrameState *frame, uint8_t *x, uint8_t *y);

/* The positional half of a custom arena intro -- camera, blocks, strays.  Safe
 * to call more than once a frame, and it needs to be: see its definition. */
void mm2_gauntlet_custom_intro_pin(MM2FrameState *frame);

/* MM2_GA_DRAGONLOG: per-frame record of the dragon's arena; `event` non-NULL
 * logs a one-off (a music push) instead of the periodic line. */
void mm2_ga_dragon_log(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                       const char *event, unsigned arg);

/* Run this arena's custom intro, if it has one: see MM2GauntletRoom.intro_kind.
 * Called once per frame from the boss-room loop. */
void mm2_gauntlet_custom_intro(MM2FrameState *frame, MM2ResetNmiState *nmi);

/* Emit an arena's own level objects after a teleport entry (see
 * ga_emit_room_objects). */
void mm2_gauntlet_emit_room_objects(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const uint8_t *zone_bank_16k,
                                    size_t zone_bank_len,
                                    const MM2GameFrameCallbacks *cbs);

/* Spawn the pickups a boss room starts with (see ga_entry_items). */
void mm2_gauntlet_spawn_entry_items(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs);

void mm2_gauntlet_enter_arena(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs,
                              uint8_t boss_idx);

uint8_t mm2_boss_load_body_chr(uint8_t boss_idx,
                                MM2StageInitReadByteFn read_byte, void *read_user,
                                uint8_t *chr_vram, size_t chr_vram_len);

/* Boss-room sprite palette loader for the in-stage boss FIGHT.
 *
 * Writes the boss's two sprite palette rows (sprite palette 2 and 3) into a
 * caller-owned 32-byte palette buffer laid out like PPU $3F00-$3F1F.  The boss
 * body metasprite (drawn by mm2_sprite_draw_lcc77) uses sprite palette 3, so
 * without this the body renders as a black silhouette.  Colours come from each
 * stage's boss-room "sprite set" (see *_sprites_set.asm).  Only the AI-lifted
 * bosses (Air Man idx1, Wood Man idx2) have transcribed palettes today; other
 * indices return 0 and leave pal32 unchanged.  boss_idx == (frame->z2a_zone&7).
 * Returns 0 on bad args / untranscribed boss, else 1. */
uint8_t mm2_boss_load_body_palette(uint8_t boss_idx, uint8_t *pal32, size_t len);

/* L91EF ($91EF, bank 0D): boss AI main loop.
 * Computes weapon dispatch byte, dispatches to AI sub-paths, runs
 * HUD OAM + frame sync each iteration. Loops indefinitely via jmp L91EF. */
void mm2_boss_ai_l91ef(MM2FrameState *frame, MM2ResetNmiState *nmi,
                        const MM2ResetNmiIO *nmi_io,
                        const MM2GameFrameCallbacks *cbs);

/* L90EC ($90EC, bank $0D): the PAUSE / WEAPON-SELECT MENU.  The `boss_fight`
 * in the name is a MISNOMER kept for churn -- it cost real time once, so:
 * $90EC is bank $0D's jump-table slot 1 ($8003: jmp $90EC) and its only caller
 * is LC573 ($C598), which the bank-$0E gameplay loops reach on `lda $27 /
 * and #$08` -- the START press.  The routine's LC760 uploads come from banks
 * $00 (menu box/text) and $05 (weapon sprites), not from bank $0D.
 * Saves 7 ZP regs, runs 15-frame approach animation (LC8B1+LC760+LC0AB),
 * then enters the main loop (L91EF) including L9281/L9298/L92B6 paths.
 * On exit (L92B6): 15 flash frames, restore regs, return.
 * $9109/$9358 snapshot and restore $0354-$0365 -- LC427's frame count and step
 * speed plus the 16-byte BG palette -- around the menu's own palette, and the
 * restore must write EVERY alias of that region (see mm2_boss_handlers.inc).
 * zone_bank_16k/len: 16K bank-0D window for LC760/LCA0B sprite/tile streams. */
void mm2_boss_fight_l90ec(MM2FrameState *frame,
                            MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs,
                            const uint8_t *zone_bank_16k,
                            size_t zone_bank_len);

/* L9274 ($9274, bank 0D): boss AI sub-path — reset $FF counter to 0, tail. */
void mm2_boss_ai_reset_l9274(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs);

/* ── Batch 26: bank $0D boss-intro entry point ───────────────────────────── */

/* L9678 ($9678, bank $0D): Boss-stage entry point.  Called as jmp target from
 * L8006 (bank $0D: jmp $9678) when bank $0D is the active PRG bank.
 *
 * PPU/CHR init: sets PPU ctrl=$10/mask=$06 shadow, resets scroll, fills
 * nametable from L9B83 (visual), copies L9B93 palette to $0356, clears OAM.
 *
 * Zone dispatch:
 *   z2a_zone >= 9 (Wily castle): runs mm2_sequence_l9b27 intro animation,
 *     then mm2_sequence_l9945 palette-fade/ending sequence.
 *   z2a_zone <  9 (robot master): initialises boss object state at slots 0/1
 *     (start off-screen right), then calls mm2_wily_machine_approach_l9715.
 *
 * zone_bank_16k/zone_bank_len: full 16 KiB bank-$0D window; provides L9B83
 * nametable tiles, L9B93 palette, L9E87 Wily intro table, and L9BB3/L9DA8/9
 * ending tables. */
void mm2_boss_intro_l9678(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *zone_bank_16k,
                           size_t zone_bank_len,
                           MM2StageInitReadByteFn read_byte, void *read_user,
                           uint8_t *chr_out, size_t chr_out_len);

/* L9715 ($9715, bank $0D): Wily Machine boss approach and initial animation.
 * Entry: fall-through from boss-init at $96DA (boss starts off-screen right).
 * Phases: fly-in → anim hold → descend → idle-anim → ascend → fight.
 * Calls mm2_wily_machine_fight_l9820 at the end; does not return until boss dead.
 * zone_bank_16k/zone_bank_len: 16K bank-0D window for L9AC8 sprite descriptors. */
void mm2_wily_machine_approach_l9715(MM2FrameState *frame,
                                      MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io,
                                      const MM2GameFrameCallbacks *cbs,
                                      const uint8_t *zone_bank_16k,
                                      size_t zone_bank_len);

/* ── Batch 14: bank 0E type-handler lifts ───────────────────────────────── */

/* L9523 ($9523, bank 0E): type-$02 secondary object handler.
 * State 0 (init): scan from y=15 for up to 2 active type-$01 secondaries.
 *   Found ≥2 → state = $62.  Found <2 (or none) → spawn type-$01, state = $31.
 * All states: dec state; LEFAF movement step.
 * ROM: lda $04E0,x; bne L954E;
 *      ldy #$0F; sta $01/$00; [L9532] jsr LF014; bcs L9540; dec $01; beq L9549;
 *      dey; bne L9532; bne L9549;
 *      [L9540] lda #$01; jsr LF159; lda #$31; bne L954B;
 *      [L9549] lda #$62; [L954B] sta $04E0,x; [L954E] dec $04E0,x; jsr LEFAF; rts */
bool mm2_type02_update_l9523(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* L98E3 ($98E3, bank 0E): type-$0F secondary object handler (Wily Machine).
 * Two top-level paths gated on obj_xvel_lo_0620[slot]:
 *
 * xvel_lo == 0 (init/active path):
 *   If state != 0: pick sprite-data entry (y=2 if state==spawn_06c0, else y=5);
 *   call L998D (sprite write). Then: state = spawn_06c0; yvel_lo = x_page; LEFAF.
 *   If spawn_06c0 == 0: enter death sequence: set flags=$A0, type=$0F, kill
 *   type-$10 and type-$02 secondaries, clear 4 bytes at [$013E+link]; set vel.
 *
 * xvel_lo != 0 (countdown path, L9950):
 *   Dec xvel_hi. Compare xvel_lo with $05:
 *   ≥$05: if xvel_hi hit 0 → y=5, else y=2; call L998D.
 *   < $05: if xvel_hi != 0 → rts; else y=L9A00[xvel_lo]; call L998D; spawn
 *   segments (L99A5) if xvel_lo < $06; dec xvel_lo; if 0 → lsr flags.
 *
 * Uses static helpers l998d_sprite_write (inline) and l99a5_spawn_segments (inline).
 * ROM: L98E3–L994F (init path) + L9950–L998C (countdown path) + L998D + L99A5 */
bool mm2_type0f_update_l98e3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs);

/* ── Batch 15: fixed-bank boss trigger + bank 0E zone gameplay loops ──────── */

/* LC573 ($C573, fixed bank): boss-fight trigger.
 * Scans object slots 15..2 for any busy (bit7) slot; returns early if found.
 * If z47_stream_upload_count != 0, calls mm2_frame_sync_lc07f.
 * Saves/restores $03B6/$03B7, queues track $32, calls mm2_boss_fight_l90ec.
 * zone_layout_bank_16k/len: the ZONE LAYOUT bank (zone&7) — LC96B/LCA0B
 * bankswitch to (zone & 7) to read the stage metatile tables ($8400 + the
 * $85xx column pointers) that the menu-exit box-erase (L92D3) redraws.  This
 * must NOT be the bank $0D code window; passing $0D made the erase read menu
 * code bytes as tiles, redrawing the box area with garbage. */
void mm2_boss_trigger_lc573(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs,
                             const uint8_t *zone_layout_bank_16k,
                             size_t zone_layout_bank_len);

/* L82D5 ($82D5, bank 0E): item-pickup effect dispatcher. Reads the pickup type
 * latched in zad_pickup_latch ($AD) by LE55A on contact, applies its effect
 * (health / weapon energy / E-tank / 1-up) and clears the latch. Called at the
 * top of each zone game-loop iteration (L8171/L8226). No-op when $AD == 0.
 * Pushes the pickup SFX (health/energy $28, E-tank/1-up $42) via
 * cbs->audio_track_push when a callback is wired (nmi/cbs may be NULL). */
void mm2_pickup_apply_l82d5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs);

/* L8171 ($8171, bank 0E): zone gameplay loop — non-boss zones.
 * Runs one iteration per frame: hitbox build → stage init → obj screen-X →
 * scroll update (LD658) → stage handler → obj update → sprite draw →
 * [zone boundary check if z37 != 0] → frame pacing → frame sync.
 * Loops until nmi->zb1_stage >= 2.
 * zone_bank_0e: current zone tile/table data; zone_bank_0d: for boss fight
 * (LC573 → mm2_boss_fight_l90ec); src_bank_0b: boss spawn data (LC573 →
 * L8278 → L8EDD/L8F39 → L90C9 → LA352/boss spawn). */
void mm2_zone_game_loop_l8171(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len);

/* L8226 ($8226, bank 0E): boss-zone gameplay loop (zone == $0C).
 * Same structure as L8171 but omits LD658 (no horizontal scrolling).
 * Loops until nmi->zb1_stage >= 2. */
void mm2_boss_zone_loop_l8226(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len);

/* L8223 ($8223, bank 0E): boss-zone entry — init + gameplay loop.
 * Calls mm2_spawn_masked_set_l81de (L81DE: boss scene init) then falls
 * through to mm2_boss_zone_loop_l8226. */
void mm2_boss_zone_init_l8223(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len);

/* bank-0C audio engine — see core/mm2_audio.h */
#include "core/mm2_audio.h"

/* ── Batch 17: fixed-bank stage-init (LC4CD) ────────────────────────────── */

/* LC4CD ($C4CD, fixed bank): stage boundary + VRAM init.
 *
 * ROM sequence (abbreviated):
 *   lda $2A / and #$07 / jsr Home_Bankswitch       ; switch to zone bank
 *   ldy $B0                                         ; room index
 *   lda $BB06,y / sta $20 / sta $0440               ; scroll x hi + x-page[0]
 *   lda $BB0C,y / sta $48 / sta $49                 ; right/left tile counters
 *   lda $BB12,y / sta $4C / sta $4D                 ; down/up tile counters
 *   lda $BB18,y / sta $17                           ; tile-ptr hi
 *   lda $BB1E,y / sta $16                           ; tile-ptr lo
 *   lda $BB24,y / sta $19                           ; tile-ptr2 hi
 *   lda $BB2A,y / sta $18                           ; tile-ptr2 lo
 *   lda $BB30,y / sta $38                           ; stage variant
 *   lda $BB36,y / sta $14                           ; arena left bound
 *   lda $BB3C,y / sta $15                           ; arena right bound
 *   ldx $38 / jsr LCB64                             ; table-copy helper
 *   [push 12 bytes from $B460[B0..B0+11] onto CPU stack]
 *   [6-pair PPU upload: for each (page_hi, bank_id) pair write 256 bytes
 *    from (bank_id, page_hi<<8+y) to PPU $2007 starting at VRAM $0A00]
 *   lda #$0E / jsr Home_Bankswitch                  ; restore bank $0E
 *   if $B0 == 2: jsr L9115                          ; conditional pattern fanout
 *   rts
 *
 * Parameters
 *   frame           — output state struct (z20/z14-z19/z38/z48/z49/z4c/z4d/
 *                     obj_x_page_0440[0])
 *   nmi             — needed for the $C553 tail's `jsr L9115`: that routine
 *                     writes the LIVE palette and LC427's animation rows, none
 *                     of which live on the frame side.  Passing NULL makes the
 *                     zone palette override a no-op (see mm2_pattern_fanout_l9115).
 *   room_index_b0   — $B0: room type index (0 or 3 normally)
 *   zone_bank_16k   — raw 16 KB buffer of the zone bank (bank z2a_zone & 7)
 *   zone_bank_len   — must be >= 0x4000
 *   read_byte       — callback for multi-bank PPU upload reads (may be NULL)
 *   read_user       — opaque user pointer for read_byte
 *   ppu_data_write  — callback for PPU $2007 write (may be NULL)
 *   ppu_user        — opaque user pointer for ppu_data_write
 *   out_036f..0375  — output pointers for LCB64 table-copy results (may be NULL)
 */
void mm2_stage_load_lc4cd(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t room_index_b0,
    const uint8_t *zone_bank_16k,
    size_t zone_bank_len,
    MM2StageInitReadByteFn read_byte,
    void *read_user,
    MM2PpuDataWriteFn ppu_data_write,
    void *ppu_user,
    uint8_t *out_036f,
    uint8_t *out_0370,
    uint8_t *out_0371,
    uint8_t *out_0373,
    uint8_t *out_0374,
    uint8_t *out_0375
);

/* ---- Batch 18: bank 0E stage-init sub-entry points ---- */

/* L8088 ($8088, bank 0E): energy-table fill + stage init body.
 * ROM: ldx #$0A / lda #$1C / L808C: sta $9C,x / dex / bpl L808C
 *   falls through to L8091.
 * Fills z9b_energy_table[1..11] with 0x1C (ZP $9C-$A6), then calls
 * mm2_l8091_bank0e.  MM2SimpleFn-compatible (game_cont_l8088 callback). */
void mm2_l8088_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user);

/* L808C ($808C, bank 0E): mid-fill loop label inside L8088.
 * Not independently called via JSR; only a backward-branch target within L8088.
 * Merged into mm2_l8088_bank0e — use that function. */

/* L8091 ($8091, bank 0E): room-index compute + object-table fill.
 * ROM: computes $B0 = (z2a & 8) ? 3 : 0; fills $0140-$015F with $14;
 *   clears $BC; falls through to L80AB.  L80AB is lifted as
 *   mm2_stage_init_l80ab but is not invoked on this MM2SimpleFn re-entry
 *   (which lacks the stage_code/zone-bank/read_byte/ppu_write context it
 *   needs); the primary reset path mm2_reset_l8000 calls it directly.
 * Stores room index in frame->zb0_room_index for future L80AB use.
 * MM2SimpleFn-compatible. */
void mm2_l8091_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user);

/* L8076 ($8076, bank 0E): bankswitch trampoline + zone-conditional dispatch.
 * ROM: jsr LC565 (→ mm2_stage_select_l8015, lifted) then
 *   L8079: if z2a < 8 → L8088; elif z2a >= 9 → L8091; else (z2a==8) → L8088.
 * The LC565/LC071 bankswitch sub-calls are omitted on this MM2SimpleFn
 * re-entry (signature lacks their nmi_io/read_byte/cbs/zone-bank context);
 * both targets are lifted and are invoked directly by mm2_reset_l8000.
 * MM2SimpleFn-compatible (stage_clear_l8076 entry from LC25D). */
void mm2_l8076_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user);

/* L8072 ($8072, bank 0E): set boss counter + call L8076.
 * ROM: lda #$03 / sta $A8 / fall to L8076.
 * Sets frame->za8_boss_ctr = 3 then calls mm2_l8076_bank0e.
 * MM2SimpleFn-compatible (game_alt_l8072 callback). */
void mm2_l8072_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user);

/* ---- Batch 19: L80AB stage-entry initialization ---- */

/* L80AB ($80AB, bank 0E): full stage-entry initialization + gameplay loop dispatch.
 * ROM sequence:
 *   $46=0; $45=$40; $F7=$10→$2000; $F8=$06→$2001      (init direction toggles + PPU ctrl/mask)
 *   jsr LC45D (mm2_vram_init_lc45d)                    (CHR+OAM pattern init)
 *   $06C0=$1C; $AA=0; $A9=0                             (clear first obj spawn slot + energy hi bytes)
 *   jsr LD2ED (mm2_ld2ed)                               (scene init)
 *   jsr LC4CD (mm2_stage_load_lc4cd)                   (zone table load)
 *   $1F=$1E=$22=$B5-$B9=0; $0460=$0480=0; $43=$44=0; $B1=0   (clear scroll/obj/NMI state)
 *   lda $20 / jsr L907D × 2                            (fill two screen columns)
 *   $1A=$20                                             (tile column init)
 *   jsr LCC6C                                           (clear OAM buffer)
 *   $F8|=$1E→$2001; $F7|=$80→$2000→$1D                 (enable PPU sprites+bg+NMI)
 *   $30=$40; $31=0                                      (set gravity)
 *   lcx $2A/lda L81D0[z2a]/jsr LC051                   (push zone music track)
 *   copy L81BC[0..19] → $0200[0..19]                   (init OAM with intro data)
 *   loop $C0 iterations: fill oam[0/4/8/12/16] + LC07F (192-frame entry animation)
 *   jsr LCC6C                                           (clear OAM after anim)
 *   $3B=$DF; $3C=$04; jsr L9220; jsr LC7B5             (physics + intro-scroll setup)
 *   if z2a==$0C → jmp L8223; else jmp L8171            (boss or normal game loop)
 *
 * stage_code_16k: bank-14 ROM data; L81BC sprite table at [0x1BC], L81D0 music table at [0x1D0].
 *   May be NULL — entry-animation sprite copy and music push are skipped if NULL.
 * zone_data_bank_16k: zone data bank (z2a_zone & 7); used for LC4CD tile load and L907D/LC7B5.
 * read_byte/ppu_data_write: callbacks forwarded to LC45D (CHR upload) and LC4CD (PPU tile write).
 *   Both may be NULL — CHR upload and PPU tile upload are no-ops if NULL.
 * zone_bank_0d_16k/src_bank_0b_16k: forwarded to the final game loop (L8171 or L8223). */
void mm2_stage_init_l80ab(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs,
    const uint8_t *stage_code_16k,    size_t stage_code_len,
    const uint8_t *zone_data_bank_16k, size_t zone_data_bank_len,
    MM2StageInitReadByteFn read_byte,  void *read_user,
    MM2PpuDataWriteFn ppu_data_write,  void *ppu_user,
    const uint8_t *zone_bank_0d_16k,  size_t zone_bank_0d_len,
    const uint8_t *src_bank_0b_16k,   size_t src_bank_0b_len
);

/* ── Batch 27: bank 0E reset entry point ─────────────────────────────────── */

/* Callback type for a single title-menu frame step (ROM LC557 trampoline).
 * Called once per NMI-frame boundary inside the LC557 do-loop in L8000.
 * Returns the current value of ROM $BE (zbe_flag):
 *   non-zero → title screen still active (keep looping)
 *   zero     → title screen done (continue to stage dispatch) */
typedef uint8_t (*MM2TitleMenuStepFn)(void *user, MM2ResetNmiState *nmi, uint8_t joy1);

/* L8000 ($8000, bank 0E): reset/startup entry point.
 *
 * Phase 0 (hardware init, no-op in C model):
 *   SEI; init stack; 2-vblank wait; zero RAM $0000-$07FF; MMC1 serial init.
 * Phase 1 (init):
 *   za8_boss_ctr = 3; za7_ending = 0.
 * Phase 2 (title-menu loop, LC557):
 *   If title_step != NULL: loop { title_step(title_user,nmi,joy1) } until ret==0.
 *   Equivalent to: do { jsr LC557 } while ($BE != 0).
 * Phase 3 (zone dispatch):
 *   z9a_weapon_lo == $FF → z2a_zone = 8; fall to L8079.
 *   z9a_weapon_lo != $FF → za8_boss_ctr = 3;
 *                          jsr LC565 (= mm2_stage_select_l8015, bank 0D);
 *                          fall to L8079.
 *   L8079: if z2a >= 8: jsr LC071 (= mm2_boss_intro_l9678, bank 0D)
 *          if z2a < 9:  fill z9b_energy_table[1..11] with $1C.
 *   L8091: zb0_room_index = (z2a & 8) ? 3 : 0;
 *          fill obj_respawn_tgt_0140 + obj_0150 with $14;
 *          zbc_boss_flag = 0.
 *   L80AB: mm2_stage_init_l80ab (CHR init + entry anim + game loop dispatch).
 *
 * All pointer params may be NULL; each sub-function null-guards independently.
 * Passing nmi=NULL makes all NMI-dependent loops exit immediately (safe for
 * unit tests). */
void mm2_reset_l8000(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs,
    /* Title-menu loop (LC557): NULL skips the loop */
    MM2TitleMenuStepFn title_step,
    void *title_user,
    uint8_t joy1,
    /* Forwarded to mm2_stage_init_l80ab: */
    const uint8_t *stage_code_16k,     size_t stage_code_len,
    const uint8_t *zone_data_bank_16k, size_t zone_data_bank_len,
    MM2StageInitReadByteFn read_byte,  void *read_user,
    MM2PpuDataWriteFn ppu_data_write,  void *ppu_user,
    const uint8_t *zone_bank_0d_16k,  size_t zone_bank_0d_len,
    const uint8_t *src_bank_0b_16k,   size_t src_bank_0b_len,
    /* SDL host PPU CHR-RAM buffer for the stage-select CHR upload (mode 0).
     * NULL on headless paths, which skips the upload (determinism-preserving). */
    uint8_t *chr_out, size_t chr_out_len
);

/* ── Batch 25: bank 0B boss-stage dispatch ───────────────────────────────── */

/* L9FD3 ($9FD3, bank 0B): boss-stage dispatch / progressive death handler.
 *
 * Dispatch path (zb3_stage_type >= 8):
 *   ROM loads dispatch address from LA100/LA106 table (6 entries indexed by
 *   zb3_stage_type − 8) and jumps to the chosen handler.  Dispatch targets:
 *     idx 0,2 → $9122  idx 1,3 → $9369  idx 4 → $997B  idx 5 → $9D0F
 *   C model: delegates to boss_stage_handler(frame, nmi, handler_user); NULL
 *   skips the dispatch (no-op).
 *
 * Non-dispatch path (zb3_stage_type < 8):
 *   If z05a7_obj_hi >= $10: tails to mm2_boss_death_la08b.
 *   Else: every other tick (bit0 of z05a7 clear) spawns two debris projectiles
 *   in slots 1 and 0 using fixed-bank position-offset tables ($C1D8/$C1E0/$C1E8)
 *   indexed by z05a7_obj_hi & 7, then increments z05a7_obj_hi.
 *   When z05a7_obj_hi reaches $10: multi-inits 28 explosion slots via LC3A8
 *   (x_slot=0x1B, y_z0b=0x0B, type=0x60), pushes audio tracks $41/$FF, and if
 *   zone == $0C spawns a type-$76 projectile in slot $0E, sets hitbox/hp/size
 *   for slot 14, and (if zbc_boss_flag != $FF) flags zb1_stage = 0 for exit.
 *
 * boss_stage_handler: callback for the zb3 >= 8 dispatch path; may be NULL.
 * handler_user:       opaque context for boss_stage_handler. */
void mm2_boss_stage_dispatch_l9fd3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2ResetNmiIO *nmi_io,
                                    const MM2GameFrameCallbacks *cbs,
                                    MM2SimpleFn boss_stage_handler,
                                    void *handler_user);

#endif
