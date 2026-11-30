#include <string.h>
#include <stdio.h>   /* temporary re-pause guard diagnostic (issue #1) */
#include <stdlib.h>
#include <stdlib.h>
#ifdef MM2_BOSS_DBG_ENABLE
#include <stdlib.h>
#endif

#include "core/mm2_frame_loop.h"
#include "core/mm2_fixed_bank.h"
#include "core/mm2_object_behavior_table.h"
#include "core/mm2_metatile.h"
#include "core/mm2_engine_tables.h"
#include "core/mm1_convert.h"

/* The Mega Man 1 object runtime (mm1_objects.inc, included further down);
 * hooked from L925B, LCC77, L80AB and L9220.  No-ops outside an MM1 stage. */
static void mm1_objects_step(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2GameFrameCallbacks *cbs);
static void mm1_objects_draw(MM2FrameState *frame, MM2ResetNmiState *nmi);
static void mm1_objects_step_frozen(MM2FrameState *frame, MM2ResetNmiState *nmi);
static void mm1_objects_step_ex(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2GameFrameCallbacks *cbs, uint8_t frozen_world,
                                uint8_t short_frozen, uint8_t do_spawn);
static void mm1_boss_start(MM2FrameState *frame);
static void m1_sb_restore(MM2FrameState *frame);
static uint8_t mm1_stage_boss_weapon(const MM2FrameState *frame, uint8_t zone);
static void mm1_player_weapon_fire(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs);
static void mm1_objects_reset(MM2FrameState *frame);
static void mm1_objects_clear(MM2FrameState *frame);

/* Table aliases and frame_loop_bind_tables(), generated from
 * tools/engine_tables.json by tools/gen_engine_tables.py. */
#include "mm2_engine_tables_frame_loop.inc"

/* The frame loop's own shorthand for the shared accessor. */
#define fl_table(id) mm2_engine_table(id)

#define MM2_JOY_RIGHT ((uint8_t)0x01)
#define MM2_JOY_LEFT ((uint8_t)0x02)
#define MM2_JOY_DOWN ((uint8_t)0x04)
#define MM2_JOY_UP ((uint8_t)0x08)

#define MM2_ACCEL_Q4 5
#define MM2_FRICTION_Q4 2
#define MM2_MAX_SPEED_Q4 24
#define MM2_MAX_FALL_Q4 32
#define MM2_GRAVITY_Q4 3
#define MM2_JUMP_IMPULSE_Q4 40
#define MM2_CAMERA_BIAS_X 64
#define MM2_CAMERA_BIAS_Y 48
#define MM2_DAMAGE_RECOVERY_FRAMES 12u
#define MM2_INVULN_FRAMES 24u
#define MM2_RESPAWN_INVULN_FRAMES 32u
#define MM2_PLAYER_HEALTH_MAX 3u
#define MM2_LADDER_CLIMB_Q4 16

#define MM2_PLAYER_W 10
#define MM2_PLAYER_H 14

/* ---------------------------------------------------------------------------
 * Lag-cost accounting (B1): accumulate a 6502-cycle estimate over one logic
 * pass so a per-frame overrun (> one-frame budget) reproduces the ROM's
 * dropped-frame lag.  Charges are added at the ported hot paths (object
 * dispatch, metasprite emission, OAM clear, per-frame base) and calibrated
 * against the measured logic_duration.  Read out for the lag decision + trace.
 * ------------------------------------------------------------------------- */
static uint32_t g_lag_cyc_acc;

static void mm2_lag_cyc_charge(uint32_t n) { g_lag_cyc_acc += n; }
#ifdef MM2_DBG_APE
unsigned long g_mm2_dbg_frame = 0u;
#endif
void mm2_lag_cyc_reset(void) { g_lag_cyc_acc = 0u; }
uint32_t mm2_lag_cyc_get(void) { return g_lag_cyc_acc; }

/* Tape frame number for the MM2_DBG_APE diagnostics; set by the SDL host. */
unsigned long g_mm2_dbg_frame = 0ul;

/* Per-object AI-dispatch cost (6502 cycles), calibrated from ROM per-slot
 * bracketing.  Keyed by object type; type $58 (Heat Man lava) costs far more on
 * its spawn/init frame (state byte == 0) than in steady animation. */
static uint32_t mm2_ai_cyc(uint8_t type, uint8_t state)
{
    switch (type) {
    case 0x58u: return (state == 0u) ? 1466u : 321u;
    case 0x2Fu: return 153u;
    case 0x60u: return 227u;
    case 0x23u: return 269u;
    case 0x24u: return 171u;
    default:    return 100u;
    }
}

/* ---------------------------------------------------------------------------
 * Pool-selected object $0420,X flag byte.
 *
 * ROM `$0420,X` spans 32 entries.  In this C port the low 16 (primary pool:
 * player, player weapon shots, bosses) live in obj_flags_0420[0..15] and the
 * high 16 (secondary pool: scroll-spawned enemies) live in obj_hp_0430[0..15],
 * both indexed by the same slot 0-15 and selected at runtime by
 * frame->obj_dispatch_secondary (0 = primary via LDCD0, 1 = secondary via
 * L925B).  A secondary-dispatched enemy handler that writes obj_flags_0420[slot]
 * directly corrupts a PRIMARY slot (the classic "pool-confusion" bug — e.g. a
 * bit7-set write makes a phantom active primary object that blocks re-pause).
 * MM2_OFLAGS() resolves to the correct pool's flag byte for the current
 * dispatch context and is a valid lvalue (usable for read, =, |=, &=, ^=, >>=).
 * ---------------------------------------------------------------------------*/
/* Defined below; used by the boss-loop trace in mm2_scroll_zone.inc, which is
 * included ahead of it. */
/* ONE handle for both boss-loop traces.
 *
 * They used to open the same path independently -- LC808 with "w", LC819 with
 * "a" -- so a run appended to the previous run's file and the two blocks'
 * independent frame counters interleaved.  Reading that as a single timeline
 * produced a completely wrong account of a fall (one recording's column paired
 * against another's probe), so this is a correctness fix for the instrument,
 * not tidying. */
static FILE *mm2_ga_trace_file(void)
{
    static FILE *f;
    static int   tried;
    if (!tried) {
        const char *tp = getenv("MM2_GA_TRACE");
        tried = 1;
        if (tp != NULL && tp[0] != '\0') { f = fopen(tp, "w"); }
    }
    return f;
}

static unsigned mm2_ga_trace_limit(void);
static FILE    *mm2_ga_trace_file(void);

#define MM2_OFLAGS(f, s) \
    (*((f)->obj_dispatch_secondary ? &(f)->obj_hp_0430[(s)] \
                                   : &(f)->obj_flags_0420[(s)]))

/* Context passed as the `user` pointer to the LDCF1 weapon-projectile dispatch
 * so the Atomic Fire charge handler (LDD34) can reach the NMI frame counter
 * ($1C, = nmi->znmi_frame) for its charge-sprite / charge-sound timing. */
typedef struct MM2ProjDispatchCtx {
    MM2FrameState    *frame;
    MM2ResetNmiState *nmi;
} MM2ProjDispatchCtx;

/* Forward declaration: the shoot-pose helper is defined later in the file but
 * is invoked by the Atomic Fire fire path (ROM `jmp LDA8A`). */
static void mm2_player_shoot_pose(MM2FrameState *frame, uint8_t anim_off);

typedef struct PlayerStepState {
    int16_t x_q4;
    int16_t y_q4;
    uint8_t x_px;
    uint8_t y_px;
} PlayerStepState;

static int16_t clamp_speed(int16_t value) {
    if (value > MM2_MAX_SPEED_Q4) {
        return MM2_MAX_SPEED_Q4;
    }
    if (value < -MM2_MAX_SPEED_Q4) {
        return -MM2_MAX_SPEED_Q4;
    }
    return value;
}

static int16_t clamp_fall_speed(int16_t value) {
    if (value > MM2_MAX_FALL_Q4) {
        return MM2_MAX_FALL_Q4;
    }
    if (value < -MM2_JUMP_IMPULSE_Q4) {
        return -MM2_JUMP_IMPULSE_Q4;
    }
    return value;
}

static int16_t apply_friction(int16_t value) {
    if (value > 0) {
        value -= MM2_FRICTION_Q4;
        if (value < 0) {
            value = 0;
        }
    } else if (value < 0) {
        value += MM2_FRICTION_Q4;
        if (value > 0) {
            value = 0;
        }
    }
    return value;
}

static uint8_t smooth_camera_axis(uint8_t camera, uint8_t target) {
    if (camera < target) {
        return (uint8_t)(camera + 1u);
    }
    if (camera > target) {
        return (uint8_t)(camera - 1u);
    }
    return camera;
}

static uint8_t near_u8(uint8_t a, uint8_t b, uint8_t d) {
    return (a > b) ? (uint8_t)((a - b) <= d) : (uint8_t)((b - a) <= d);
}

static uint8_t collision_solid_at(const MM2CollisionMap *map, uint8_t world_x, uint8_t world_y) {
    uint8_t tx;
    uint8_t ty;

    if (map == NULL || map->width_tiles == 0u || map->height_tiles == 0u) {
        return 0u;
    }

    tx = (uint8_t)(world_x >> 4);
    ty = (uint8_t)(world_y >> 4);

    if (tx >= map->width_tiles || ty >= map->height_tiles) {
        return 1u;
    }

    {
        uint8_t cls = map->tiles[(size_t)ty * map->width_tiles + tx];
        return (uint8_t)(cls == MM2_TILE_SOLID);
    }
}

static uint8_t collision_class_at(const MM2CollisionMap *map, uint8_t world_x, uint8_t world_y) {
    uint8_t tx;
    uint8_t ty;

    if (map == NULL || map->width_tiles == 0u || map->height_tiles == 0u) {
        return MM2_TILE_PASSABLE;
    }

    tx = (uint8_t)(world_x >> 4);
    ty = (uint8_t)(world_y >> 4);

    if (tx >= map->width_tiles || ty >= map->height_tiles) {
        return MM2_TILE_SOLID;
    }

    return map->tiles[(size_t)ty * map->width_tiles + tx] & 0x03u;
}

static uint8_t collision_any_solid_at(
    const MM2CollisionMap *map,
    const uint8_t *x_samples,
    size_t x_count,
    const uint8_t *y_samples,
    size_t y_count
) {
    size_t xi;
    size_t yi;

    for (xi = 0u; xi < x_count; xi++) {
        for (yi = 0u; yi < y_count; yi++) {
            if (collision_solid_at(map, x_samples[xi], y_samples[yi])) {
                return 1u;
            }
        }
    }

    return 0u;
}

static void apply_player_input(MM2FrameState *state, uint8_t joy) {
    if ((joy & MM2_JOY_RIGHT) != 0u) {
        state->vel_x_q4 += MM2_ACCEL_Q4;
    }
    if ((joy & MM2_JOY_LEFT) != 0u) {
        state->vel_x_q4 -= MM2_ACCEL_Q4;
    }
    if (state->on_ground != 0u && (joy & MM2_JOY_UP) != 0u) {
        state->vel_y_q4 = -MM2_JUMP_IMPULSE_Q4;
        state->on_ground = 0u;
    }

    if ((joy & (MM2_JOY_RIGHT | MM2_JOY_LEFT)) == 0u) {
        state->vel_x_q4 = apply_friction(state->vel_x_q4);
    }

    state->vel_x_q4 = clamp_speed(state->vel_x_q4);
    state->vel_y_q4 += MM2_GRAVITY_Q4;
    state->vel_y_q4 = clamp_fall_speed(state->vel_y_q4);
}

static void integrate_player_step(MM2FrameState *state, PlayerStepState *step) {
    step->x_q4 = (int16_t)state->player_x_q4 + state->vel_x_q4;
    step->y_q4 = (int16_t)state->player_y_q4 + state->vel_y_q4;

    if (step->x_q4 < 0) {
        step->x_q4 = 0;
        state->vel_x_q4 = 0;
    }
    if (step->y_q4 < 0) {
        step->y_q4 = 0;
        state->vel_y_q4 = 0;
    }

    if (step->x_q4 > (255 << 4)) {
        step->x_q4 = (255 << 4);
        state->vel_x_q4 = 0;
    }
    if (step->y_q4 > (255 << 4)) {
        step->y_q4 = (255 << 4);
        state->vel_y_q4 = 0;
    }

    step->x_px = (uint8_t)(step->x_q4 >> 4);
    step->y_px = (uint8_t)(step->y_q4 >> 4);
}

static void resolve_horizontal_collision(MM2FrameState *state, PlayerStepState *step) {
    uint8_t y_samples[4];

    y_samples[0] = (uint8_t)(state->player_y_px + 1u);
    y_samples[1] = (uint8_t)(state->player_y_px + (MM2_PLAYER_H / 3u));
    y_samples[2] = (uint8_t)(state->player_y_px + ((2u * MM2_PLAYER_H) / 3u));
    y_samples[3] = (uint8_t)(state->player_y_px + MM2_PLAYER_H - 1u);

    if (state->vel_x_q4 > 0) {
        uint8_t edge_x = (uint8_t)(step->x_px + MM2_PLAYER_W);
        if (collision_any_solid_at(&state->collision, &edge_x, 1u, y_samples, 4u)) {
            uint8_t tx = (uint8_t)(edge_x >> 4);
            step->x_px = (uint8_t)(tx * 16u - MM2_PLAYER_W - 1u);
            step->x_q4 = (int16_t)(step->x_px << 4);
            state->vel_x_q4 = 0;
            state->collision_events++;
        }
    } else if (state->vel_x_q4 < 0) {
        uint8_t edge_x = step->x_px;
        if (collision_any_solid_at(&state->collision, &edge_x, 1u, y_samples, 4u)) {
            uint8_t tx = (uint8_t)(edge_x >> 4);
            step->x_px = (uint8_t)((tx + 1u) * 16u);
            step->x_q4 = (int16_t)(step->x_px << 4);
            state->vel_x_q4 = 0;
            state->collision_events++;
        }
    }
}

static void resolve_vertical_collision(MM2FrameState *state, PlayerStepState *step) {
    uint8_t x_samples[4];

    state->on_ground = 0u;
    x_samples[0] = (uint8_t)(step->x_px + 1u);
    x_samples[1] = (uint8_t)(step->x_px + (MM2_PLAYER_W / 3u));
    x_samples[2] = (uint8_t)(step->x_px + ((2u * MM2_PLAYER_W) / 3u));
    x_samples[3] = (uint8_t)(step->x_px + MM2_PLAYER_W - 1u);

    if (state->vel_y_q4 > 0) {
        uint8_t edge_y = (uint8_t)(step->y_px + MM2_PLAYER_H);
        if (collision_any_solid_at(&state->collision, x_samples, 4u, &edge_y, 1u)) {
            uint8_t ty = (uint8_t)(edge_y >> 4);
            step->y_px = (uint8_t)(ty * 16u - MM2_PLAYER_H - 1u);
            step->y_q4 = (int16_t)(step->y_px << 4);
            state->vel_y_q4 = 0;
            state->on_ground = 1u;
            state->collision_events++;
        }
    } else if (state->vel_y_q4 < 0) {
        uint8_t edge_y = step->y_px;
        if (collision_any_solid_at(&state->collision, x_samples, 4u, &edge_y, 1u)) {
            uint8_t ty = (uint8_t)(edge_y >> 4);
            step->y_px = (uint8_t)((ty + 1u) * 16u);
            step->y_q4 = (int16_t)(step->y_px << 4);
            state->vel_y_q4 = 0;
            state->collision_events++;
        }
    }
}

static void commit_player_step(MM2FrameState *state, const PlayerStepState *step) {
    state->player_x_q4 = (uint16_t)step->x_q4;
    state->player_y_q4 = (uint16_t)step->y_q4;
    state->player_x_px = step->x_px;
    state->player_y_px = step->y_px;
}

static void apply_player_respawn(MM2FrameState *state) {
    if (state == NULL) {
        return;
    }

    state->player_x_px = 32u;
    state->player_y_px = 128u;
    state->player_x_q4 = (uint16_t)(state->player_x_px << 4);
    state->player_y_q4 = (uint16_t)(state->player_y_px << 4);
    state->vel_x_q4 = 0;
    state->vel_y_q4 = 0;
    state->on_ground = 0u;
    state->camera_x_px = 0u;
    state->camera_y_px = 95u;
    state->room_col = (uint8_t)(state->camera_x_px >> 4);
    state->room_row = (uint8_t)(state->camera_y_px >> 4);
    state->stream_pending = 1u;
    state->player_health = MM2_PLAYER_HEALTH_MAX;
    state->damage_recovery_timer = 0u;
    state->invuln_timer = MM2_RESPAWN_INVULN_FRAMES;
    state->respawn_pending = 0u;
    state->hazard_latch = 0u;
    state->player_respawn_events++;
}

static void update_player_damage_timers(MM2FrameState *state) {
    if (state == NULL) {
        return;
    }

    if (state->damage_recovery_timer > 0u) {
        state->damage_recovery_timer--;
    }
    if (state->invuln_timer > 0u) {
        state->invuln_timer--;
    }
    if (state->respawn_pending != 0u) {
        apply_player_respawn(state);
    }
}

static uint8_t try_apply_player_damage(MM2FrameState *state) {
    if (state == NULL || state->invuln_timer != 0u) {
        return 0u;
    }

    state->player_damage_events++;
    state->damage_recovery_timer = MM2_DAMAGE_RECOVERY_FRAMES;
    state->invuln_timer = MM2_INVULN_FRAMES;
    if (state->player_health > 0u) {
        state->player_health--;
    }
    if (state->player_health == 0u) {
        state->respawn_pending = 1u;
        apply_player_respawn(state);
    }

    return 1u;
}

static void update_player_class_contacts(MM2FrameState *state, uint8_t joy) {
    uint8_t sample_x[6];
    uint8_t sample_y[6];
    size_t i;
    uint8_t ladder_hit = 0u;
    uint8_t hazard_hit = 0u;

    sample_x[0] = (uint8_t)(state->player_x_px + 1u);
    sample_y[0] = (uint8_t)(state->player_y_px + 1u);
    sample_x[1] = (uint8_t)(state->player_x_px + MM2_PLAYER_W - 1u);
    sample_y[1] = (uint8_t)(state->player_y_px + 1u);
    sample_x[2] = (uint8_t)(state->player_x_px + 1u);
    sample_y[2] = (uint8_t)(state->player_y_px + MM2_PLAYER_H - 1u);
    sample_x[3] = (uint8_t)(state->player_x_px + MM2_PLAYER_W - 1u);
    sample_y[3] = (uint8_t)(state->player_y_px + MM2_PLAYER_H - 1u);
    sample_x[4] = (uint8_t)(state->player_x_px + (MM2_PLAYER_W / 2u));
    sample_y[4] = (uint8_t)(state->player_y_px + (MM2_PLAYER_H / 2u));
    sample_x[5] = (uint8_t)(state->player_x_px + (MM2_PLAYER_W / 2u));
    sample_y[5] = (uint8_t)(state->player_y_px + MM2_PLAYER_H);

    for (i = 0u; i < 6u; i++) {
        uint8_t cls = collision_class_at(&state->collision, sample_x[i], sample_y[i]);
        if (cls == MM2_TILE_LADDER) {
            ladder_hit = 1u;
        }
        if (cls == MM2_TILE_HAZARD) {
            hazard_hit = 1u;
        }
    }

    if (ladder_hit != 0u) {
        state->ladder_contact_events++;
        if ((joy & MM2_JOY_UP) != 0u) {
            state->vel_y_q4 = -MM2_LADDER_CLIMB_Q4;
            state->on_ground = 0u;
        } else if ((joy & MM2_JOY_DOWN) != 0u) {
            state->vel_y_q4 = MM2_LADDER_CLIMB_Q4;
            state->on_ground = 0u;
        } else if (state->on_ground == 0u && state->vel_y_q4 > -MM2_LADDER_CLIMB_Q4 && state->vel_y_q4 < MM2_LADDER_CLIMB_Q4) {
            state->vel_y_q4 = 0;
        }
    }
    if (hazard_hit != 0u) {
        state->hazard_contact_events++;
        if (state->hazard_latch == 0u) {
            (void)try_apply_player_damage(state);
        }
        state->hazard_latch = 1u;
    } else {
        state->hazard_latch = 0u;
    }
}

static void update_camera_and_room(MM2FrameState *state) {
    uint8_t target_x;
    uint8_t target_y;
    uint8_t old_room_col;
    uint8_t old_room_row;

    if (state->player_x_px > MM2_CAMERA_BIAS_X) {
        target_x = (uint8_t)(state->player_x_px - MM2_CAMERA_BIAS_X);
    } else {
        target_x = 0u;
    }
    if (state->player_y_px > MM2_CAMERA_BIAS_Y) {
        target_y = (uint8_t)(state->player_y_px - MM2_CAMERA_BIAS_Y);
    } else {
        target_y = 0u;
    }

    state->camera_x_px = smooth_camera_axis(state->camera_x_px, target_x);
    state->camera_y_px = smooth_camera_axis(state->camera_y_px, target_y);

    old_room_col = state->room_col;
    old_room_row = state->room_row;
    state->room_col = (uint8_t)(state->camera_x_px >> 4);
    state->room_row = (uint8_t)(state->camera_y_px >> 4);
    state->stream_pending = (uint8_t)((state->room_col != old_room_col || state->room_row != old_room_row) ? 1u : 0u);
}

static void init_fallback_collision(MM2CollisionMap *map) {
    uint8_t x;
    uint8_t y;

    map->width_tiles = 16u;
    map->height_tiles = 16u;
    memset(map->tiles, 0, sizeof(map->tiles));

    for (x = 0; x < map->width_tiles; x++) {
        for (y = 10u; y < map->height_tiles; y++) {
            map->tiles[(size_t)y * map->width_tiles + x] = 1u;
        }
    }

    for (y = 7u; y < 12u; y++) {
        map->tiles[(size_t)y * map->width_tiles + 7u] = 1u;
        map->tiles[(size_t)y * map->width_tiles + 8u] = 1u;
    }
}

void mm2_frame_load_collision_from_stream(MM2FrameState *state, const uint8_t *stream, size_t stream_len) {
    size_t i;
    size_t tile_count;

    if (state == NULL || stream == NULL || stream_len == 0u) {
        return;
    }

    state->collision.width_tiles = 16u;
    state->collision.height_tiles = 16u;
    memset(state->collision.tiles, 0, sizeof(state->collision.tiles));

    tile_count = (size_t)state->collision.width_tiles * state->collision.height_tiles;
    if (stream_len < tile_count) {
        tile_count = stream_len;
    }

    for (i = 0; i < tile_count; i++) {
        uint8_t v = stream[i];
        state->collision.tiles[i] = state->metatile_class[v] & 0x03u;
    }
}

void mm2_frame_set_metatile_solidity(MM2FrameState *state, const uint8_t *table, size_t table_len) {
    size_t i;

    if (state == NULL || table == NULL || table_len == 0u) {
        return;
    }

    for (i = 0; i < 256u; i++) {
        state->metatile_solid[i] = table[i % table_len] ? 1u : 0u;
        state->metatile_class[i] = state->metatile_solid[i] ? MM2_TILE_SOLID : MM2_TILE_PASSABLE;
    }
}

void mm2_frame_set_stage_id(MM2FrameState *state, uint8_t stage_id) {
    if (state == NULL) {
        return;
    }
    state->active_stage_id = stage_id;
}

void mm2_frame_set_metatile_class_table(MM2FrameState *state, const uint8_t *table, size_t table_len) {
    size_t i;

    if (state == NULL || table == NULL || table_len == 0u) {
        return;
    }

    for (i = 0; i < 256u; i++) {
        state->metatile_class[i] = (uint8_t)(table[i % table_len] & 0x03u);
        state->metatile_solid[i] = (uint8_t)(state->metatile_class[i] == MM2_TILE_SOLID || state->metatile_class[i] == MM2_TILE_HAZARD);
    }
}

void mm2_frame_select_stage_metatile_class(MM2FrameState *state, uint8_t stage_id) {
    const uint8_t *table;

    if (state == NULL) {
        return;
    }

    table = mm2_metatile_class_table(state->assets, (uint8_t)(stage_id & 0x0Fu));
    mm2_frame_set_stage_id(state, stage_id);
    if (table != NULL) {
        mm2_frame_set_metatile_class_table(state, table, MM2_METATILE_TABLE_LEN);
    }
}

void mm2_frame_select_stage_metatile_solidity(MM2FrameState *state, uint8_t stage_id) {
    const uint8_t *table;

    if (state == NULL) {
        return;
    }

    table = mm2_metatile_solid_table(state->assets, (uint8_t)(stage_id & 0x0Fu));
    mm2_frame_set_stage_id(state, stage_id);
    if (table != NULL) {
        mm2_frame_set_metatile_solidity(state, table, MM2_METATILE_TABLE_LEN);
    }
}

void mm2_frame_bind_assets(const struct MM2AssetPack *pack) {
    frame_loop_bind_tables(pack);
}

void mm2_frame_init(MM2FrameState *state, const struct MM2AssetPack *assets) {
    uint8_t i;

    if (state == NULL) {
        return;
    }
    /* Set before the selector below runs: it reads the tables from here. */
    state->assets = assets;
    frame_loop_bind_tables(assets);

    state->player_x_q4 = (uint16_t)(32u << 4);
    state->player_y_q4 = (uint16_t)(128u << 4);
    state->vel_x_q4 = 0;
    state->vel_y_q4 = 0;
    state->on_ground = 0u;

    state->player_x_px = 32u;
    state->player_y_px = 128u;
    state->camera_x_px = 0u;
    state->camera_y_px = 96u;

    state->room_col = 0u;
    state->room_row = 0u;
    state->active_stage_id = 0u;
    state->stream_pending = 0u;
    state->anim_phase = 0u;
    state->sim_frame = 0u;
    state->collision_events = 0u;
    state->object_contact_events = 0u;
    state->object_harm_events = 0u;
    state->object_platform_events = 0u;
    state->ladder_contact_events = 0u;
    state->hazard_contact_events = 0u;
    state->player_damage_events = 0u;
    state->player_respawn_events = 0u;
    state->damage_recovery_timer = 0u;
    state->invuln_timer = 0u;
    state->player_health = MM2_PLAYER_HEALTH_MAX;
    state->respawn_pending = 0u;
    state->hazard_latch = 0u;
    state->player_hit_object = 0u;

    mm2_frame_select_stage_metatile_class(state, 0u);

    init_fallback_collision(&state->collision);

    for (i = 0u; i < MM2_OBJECT_COUNT; i++) {
        state->objects[i].active = (uint8_t)(i == 0u);
        state->objects[i].x_px = (uint8_t)(112u + i * 10u);
        state->objects[i].y_px = (uint8_t)(144u - i * 4u);
        state->objects[i].vx_q4 = (i == 0u) ? 10 : 0;
        state->objects[i].anim_phase = 0u;
        state->objects[i].kind = (uint8_t)(i + 1u);
        state->objects[i].contact_latch = 0u;
        state->objects[i].respawn_timer = (uint8_t)(i * 6u);
    }
}

static void update_object_motion(MM2FrameState *state, MM2ObjectState *obj, uint8_t i) {
    uint8_t min_x = (uint8_t)(state->camera_x_px + MM2_OBJECT_MOTION_MIN_X_BASE + i * MM2_OBJECT_MOTION_MIN_X_PER_INDEX);
    uint8_t max_x = (uint8_t)(state->camera_x_px + MM2_OBJECT_MOTION_MAX_X_BASE - i * MM2_OBJECT_MOTION_MAX_X_PER_INDEX);

    if (obj->active == 0u) {
        if (obj->respawn_timer > 0u) {
            obj->respawn_timer--;
        } else {
            obj->active = 1u;
            obj->x_px = (uint8_t)(state->camera_x_px + MM2_OBJECT_RESPAWN_X_BASE + i * MM2_OBJECT_RESPAWN_X_PER_INDEX);
            obj->y_px = (uint8_t)(MM2_OBJECT_RESPAWN_Y_BASE + i * MM2_OBJECT_RESPAWN_Y_PER_INDEX);
            obj->vx_q4 = (i & 1u) ? -MM2_OBJECT_RESPAWN_VX_Q4 : MM2_OBJECT_RESPAWN_VX_Q4;
            obj->anim_phase = 0u;
            obj->contact_latch = 0u;
        }
        return;
    }

    {
        int16_t x_q4 = (int16_t)(obj->x_px << 4) + obj->vx_q4;

        if (x_q4 < (int16_t)(min_x << 4)) {
            x_q4 = (int16_t)(min_x << 4);
            obj->vx_q4 = (int16_t)(-obj->vx_q4);
        }
        if (x_q4 > (int16_t)(max_x << 4)) {
            x_q4 = (int16_t)(max_x << 4);
            obj->vx_q4 = (int16_t)(-obj->vx_q4);
        }

        obj->x_px = (uint8_t)(x_q4 >> 4);
    }

    obj->anim_phase = (uint8_t)((obj->anim_phase + 1u) & 0x07u);

    if (state->sim_frame != 0u && ((state->sim_frame + (uint16_t)(i * MM2_OBJECT_DESPAWN_PHASE_STEP)) % MM2_OBJECT_DESPAWN_PERIOD) == 0u) {
        obj->active = 0u;
        obj->respawn_timer = (uint8_t)(MM2_OBJECT_RESPAWN_TIMER_BASE + i * MM2_OBJECT_RESPAWN_TIMER_STEP);
        obj->contact_latch = 0u;
    }
}

static void apply_object_contact(
    MM2FrameState *state,
    MM2ObjectState *obj,
    uint8_t x_delta,
    uint8_t y_delta,
    uint8_t harmful,
    uint8_t platform
) {
    uint8_t touching;

    touching = (uint8_t)(obj->active != 0u && near_u8(state->player_x_px, obj->x_px, x_delta) && near_u8(state->player_y_px, obj->y_px, y_delta));
    if (touching != 0u) {
        if (obj->contact_latch == 0u) {
            state->object_contact_events++;
            if (harmful != 0u) {
                if (try_apply_player_damage(state) != 0u) {
                    state->object_harm_events++;
                }
            }
            if (platform != 0u) {
                state->object_platform_events++;
            }
        }
        if (harmful != 0u && state->invuln_timer == MM2_INVULN_FRAMES) {
            state->player_hit_object = 1u;
        }
        obj->contact_latch = 1u;
    } else {
        obj->contact_latch = 0u;
    }
}

static void update_object_harmful(MM2FrameState *state, MM2ObjectState *obj) {
    apply_object_contact(state, obj, 6u, 12u, 1u, 0u);
}

static void update_object_platform(MM2FrameState *state, MM2ObjectState *obj) {
    apply_object_contact(state, obj, 6u, 12u, 0u, 1u);
}

static void update_object_neutral(MM2FrameState *state, MM2ObjectState *obj) {
    apply_object_contact(state, obj, 6u, 12u, 0u, 0u);
}

static void update_objects(MM2FrameState *state) {
    uint8_t i;

    for (i = 0u; i < MM2_OBJECT_COUNT; i++) {
        MM2ObjectState *obj = &state->objects[i];
        update_object_motion(state, obj, i);
        if (obj->active == 0u) {
            continue;
        }

        switch (obj->kind) {
            case MM2_OBJECT_KIND_HARMFUL:
                update_object_harmful(state, obj);
                break;
            case MM2_OBJECT_KIND_PLATFORM:
                update_object_platform(state, obj);
                break;
            case MM2_OBJECT_KIND_NEUTRAL:
            default:
                update_object_neutral(state, obj);
                break;
        }
    }
}

void mm2_frame_step(
    MM2FrameState *state,
    const MM2ResetNmiState *nmi,
    const MM2FrameInput *input
) {
    PlayerStepState step;
    uint8_t joy;
    uint8_t prev_player_y;

    if (state == NULL || nmi == NULL || input == NULL) {
        return;
    }

    memset(&step, 0, sizeof(step));
    joy = input->joy1;
    state->player_hit_object = 0u;
    prev_player_y = state->player_y_px;

    update_player_damage_timers(state);

    apply_player_input(state, joy);
    integrate_player_step(state, &step);
    resolve_horizontal_collision(state, &step);
    resolve_vertical_collision(state, &step);
    commit_player_step(state, &step);

    update_objects(state);

    update_player_class_contacts(state, joy);
    update_camera_and_room(state);
    state->anim_phase = (uint8_t)((state->anim_phase + 1u + (nmi->znmi_frame & 0x01u) + (input->joy2 & 0x01u) + (prev_player_y != state->player_y_px)) & 0x0Fu);
    state->sim_frame++;
}

/* LEEEF ($EEEF): advance one simple object slot — update Y, apply gravity,
 * update X, cull off-screen.
 *
 * Full ROM trace (asm/fixed_bank_labeled.s, LEEEF at line 7009):
 *
 * Step 1 — move Y up (objects flow toward top of screen):
 *   sec; lda $04C0,x; sbc $0660,x; sta $04C0,x   (Y lo -= Yvel lo, with borrow)
 *   lda $04A0,x; sbc $0640,x; sta $04A0,x          (Y hi -= Yvel hi)
 *   cmp #$F0; bcc LEF09                              (if Y hi >= $F0 → off top → LEF8C)
 *
 * Step 2 — gravity deceleration (bit2 of $0420,x):
 *   and #$04; beq LEF21
 *   clc; lda $0660,x; sbc $30; sta $0660,x  (NOTE: clc before sbc → subtracts grav+1)
 *   lda $0640,x; sbc $31; sta $0640,x
 *
 * Step 3 — move X (bit6 of $0420,x selects direction):
 *   bit6=0: sec; ($0440,$0460,$0480) -= ($0600,$0620) with carry chain
 *   bit6=1: clc; ($0440,$0460,$0480) += ($0600,$0620) with carry chain
 *
 * Step 4 — screen X cull (both paths):
 *   sec; lda $0460,x; sbc $1F; sta L0008
 *   lda $0440,x; sbc L0020; bne LEF8C  (different scroll page → off screen)
 *   lda L0008; cmp #$08; bcc LEF8C     (bit6=0: left edge); cmp #$F8; bcs LEF8C (bit6=1: right edge)
 *
 * LEF8A (alive):  clc; rts → return false
 * LEF8C (deactivate): lsr $0420,x; cpx #$10; bcc LEF9C; …
 * LEF9C: sec; rts → return true  (always reached for slots 2–15 from LDCD0) */

/* LEF8F ($EF8F, fixed bank): secondary-object deactivate/kill registry clear.
 * ROM: cpx #$10; bcc LEF9C — primary objects (X<16) keep no spawn registry, so
 * this is a no-op for them. L925B dispatches secondary objects at PHYSICAL
 * X=16..31, so `cpx #$10` never branches (BCC not taken) for secondary objects
 * and the registry clear ALWAYS runs — the C port models these at logical slot
 * 0..15 with obj_dispatch_secondary=1. Clearing the registry lets a culled or
 * killed scroll-spawned object respawn when it scrolls back on-screen:
 *   z4e==0 (LEEBA/LEFB3): lda #$FF; sta $00F0,x  ($0100+slot = obj_0100, LD753)
 *   z4e!=0 (LEEAF/LEFAF): lda #$FF; sta $0120,x  ($0130+slot = obj_0130, LD7CC)
 *                         ldy $0110,x (obj_dead_0120[slot] = secondary type id)
 *                         lda $06C0,x (obj_06d0[slot] = saved respawn gate)
 *                         sta $0140,y (spawn gate = saved value). */

/* The scroll-spawn gate table at $0140-$015F is ONE contiguous 32-byte region
 * in ROM, indexed by the column/list id (0..31) — NOT the physical object slot.
 * L8091 inits all 32 bytes (ldx #$1F). The C port stores it as two adjacent
 * 16-byte arrays whose RAM the ROM shares:
 *   id 0..15  → obj_respawn_tgt_0140  ($0140-$014F)
 *   id 16..31 → obj_0150              ($0150-$015F — the SAME bytes the ROM
 *               also reaches as the $0150,x primary-slot phase timer)
 * Return a pointer so callers can both read and write a single gate byte.
 * L8091 only inits 32 bytes, and the vertical scroll counters ($4C/$4D) that
 * index this table stay within 0..31 by level design; an id >= 32 is outside
 * the table (e.g. a dead slot whose $0120 link is $FF). ROM would alias into
 * $0160+ there, but that never happens in valid play — route it to a private
 * sink byte so the C model can never read or write out of bounds. */
static uint8_t *mm2_spawn_gate_0140(MM2FrameState *frame, uint8_t id) {
    static uint8_t gate_sink; /* $0140,y for id>=32: outside the 32-byte table */
    if (id < 16u) { return &frame->obj_respawn_tgt_0140[id]; }
    if (id < 32u) { return &frame->obj_0150[(uint8_t)(id - 16u)]; }
    return &gate_sink;
}

static void mm2_obj_lef8f_clear_registry(MM2FrameState *frame, uint8_t slot) {
    if (frame == NULL || frame->obj_dispatch_secondary == 0u) {
        return; /* cpx #$10; bcc LEF9C — primary object: no registry */
    }
    if (frame->z4e_step_variant == 0u) {
        frame->obj_0100[slot] = 0xFFu;                  /* LEF94: sta $00F0,x */
    } else {
        uint8_t type_id = frame->obj_dead_0120[slot];   /* LEF9E: ldy $0110,x */
        frame->obj_0130[slot] = 0xFFu;                  /*        sta $0120,x */
        /* sta $0140,y — write the full 32-byte gate table (ids 0..31). */
        *mm2_spawn_gate_0140(frame, type_id) = frame->obj_06d0[slot];
    }
}

static int s_secondary_velocity_physical(const MM2FrameState *frame, uint8_t slot)
{
    if (frame == NULL || frame->obj_dispatch_secondary == 0u) { return 0; }
    /* ROM addresses secondary-object velocity at $0600+X with X=16+slot, i.e.
     * exactly the physical $0610/$0630/$0650/$0670 aliases — unconditionally,
     * with no per-type gate.  Diagnostic: flag any secondary object still
     * carrying velocity in the SHARED $0600 pool (a writer not yet migrated). */
    if (getenv("MM2_VELDBG") != NULL && slot >= 2u
        && (frame->obj_flags_0420[slot] & 0x80u) == 0u
        && (uint8_t)(frame->obj_xvel_hi_0600[slot] | frame->obj_xvel_lo_0620[slot]
                   | frame->obj_yvel_hi_0640[slot] | frame->obj_yvel_lo_0660[slot]) != 0u) {
        static unsigned char seen[256];
        uint8_t type = frame->obj_2_type_0410[slot];
        if (!seen[type]) {
            seen[type] = 1u;
            fprintf(stderr, "[VELDBG] secondary type $%02X carries SHARED velocity (writer not migrated)\n", type);
        }
    }
    return 1;
}

/* Velocity accessors mirroring ROM `$0600/$0620/$0640/$0660,X`.  For a
 * secondary object (X=16+slot) those bytes are the physical $0610/$0630/$0650/
 * $0670 aliases (obj_hitbox_* arrays); primary objects use $0600.  Readers and
 * writers share these so their storage can never disagree.  The pool decision
 * is obj_dispatch_secondary (via s_secondary_velocity_physical): ROM addresses
 * secondary velocity at $0600+X unconditionally, with no per-type gate. */
static uint8_t *v_xhi(MM2FrameState *f, uint8_t s) {
    return s_secondary_velocity_physical(f, s) ? &f->obj_hitbox_mask_0610[s]  : &f->obj_xvel_hi_0600[s];
}
static uint8_t *v_xlo(MM2FrameState *f, uint8_t s) {
    return s_secondary_velocity_physical(f, s) ? &f->obj_hitbox_x_ref_0630[s] : &f->obj_xvel_lo_0620[s];
}
static uint8_t *v_yhi(MM2FrameState *f, uint8_t s) {
    return s_secondary_velocity_physical(f, s) ? &f->obj_hitbox_x_cmp_0650[s] : &f->obj_yvel_hi_0640[s];
}
static uint8_t *v_ylo(MM2FrameState *f, uint8_t s) {
    return s_secondary_velocity_physical(f, s) ? &f->obj_hitbox_y_cmp_0670[s] : &f->obj_yvel_lo_0660[s];
}

bool mm2_object_step_leeef(MM2FrameState *state, uint8_t slot) {
    uint8_t x;
    uint8_t y_hi;
    uint8_t x_lo, x_hi, x_pg;
    uint8_t screen_x_rel;
    uint16_t x_rel16;
    mm2_lag_cyc_charge(90u);   /* LEEEF: 16-bit vel integrate + off-screen cull */
    /* ROM `$04A0,x`/`$0460,x`/`$0420,x` with X=16..31 (L925B enemies) address
     * the pool-B object fields ($04B0/$0470/$0430...) — the same fields the
     * sprite renderer (lcc77_slot_x_hi/y_hi) draws the enemy from.  When the
     * step routine runs for an enemy (obj_dispatch_secondary), integrate the
     * velocity into pool-B position and read the direction/gravity flags from
    * obj_hp_0430; otherwise it would move an invisible pool-A ghost while the
    * drawn pool-B enemy stayed frozen ("in-place animation"). Type $22 is
    * the currently verified secondary handler that writes LEEEF's physical
    * $0610/$0630/$0650/$0670 velocity aliases; other handlers retain the
    * existing shared-array representation until their writers are migrated. */
    uint8_t *p_ylo, *p_yhi, *p_xlo, *p_xhi, *p_xpg, *p_flags;
    uint8_t *p_xvel_hi, *p_xvel_lo, *p_yvel_hi, *p_yvel_lo;

    if (state == NULL || slot >= 16u) {
        return false;
    }
    x = slot;

    if (state->obj_dispatch_secondary != 0u) {
        p_ylo   = &state->obj_2_y_lo_04d0[x];
        p_yhi   = &state->obj_2_y_hi_04b0[x];
        p_xlo   = &state->obj_2_x_lo_0490[x];
        p_xhi   = &state->obj_2_x_hi_0470[x];
        p_xpg   = &state->obj_2_x_page_0450[x];
        p_flags = &state->obj_hp_0430[x];
        p_xvel_hi = v_xhi(state, x);
        p_xvel_lo = v_xlo(state, x);
        p_yvel_hi = v_yhi(state, x);
        p_yvel_lo = v_ylo(state, x);
    } else {
        p_ylo   = &state->obj_y_lo_04c0[x];
        p_yhi   = &state->obj_y_hi_04a0[x];
        p_xlo   = &state->obj_x_lo_0480[x];
        p_xhi   = &state->obj_x_hi_0460[x];
        p_xpg   = &state->obj_x_page_0440[x];
        p_flags = &state->obj_flags_0420[x];
        p_xvel_hi = v_xhi(state, x);
        p_xvel_lo = v_xlo(state, x);
        p_yvel_hi = v_yhi(state, x);
        p_yvel_lo = v_ylo(state, x);
    }

    /* Step 1: Y -= Y_vel (16-bit, Y decreases = object moves up).
     * ROM: sec / lda $04C0,x / sbc $0660,x / sta $04C0,x
     *           lda $04A0,x / sbc $0640,x  / sta $04A0,x */
    {
        uint16_t y16 = (uint16_t)(((uint16_t)*p_yhi << 8) | *p_ylo);
        uint16_t yv  = (uint16_t)(((uint16_t)*p_yvel_hi << 8) | *p_yvel_lo);
        y16 = (uint16_t)(y16 - yv);
        *p_ylo = (uint8_t)y16;
        *p_yhi = (uint8_t)(y16 >> 8);
    }
    y_hi = *p_yhi;

    /* cmp #$F0; bcc LEF09 — if Y hi >= $F0 the object flew off the top */
    if (y_hi >= 0xF0u) {
        goto deactivate;
    }

    /* Step 2: gravity — decelerate Y velocity (bit2 of flags; ROM uses clc before sbc).
     * clc before sbc means borrow-in=1, so effective decrement = grav + 1. */
    if ((*p_flags & 0x04u) != 0u) {
        uint16_t yv  = (uint16_t)(((uint16_t)*p_yvel_hi << 8) | *p_yvel_lo);
        uint16_t grav = (uint16_t)(((uint16_t)state->z31_grav_hi << 8) | state->z30_grav_lo);
        yv = (uint16_t)(yv - grav - 1u);
        *p_yvel_lo = (uint8_t)yv;
        *p_yvel_hi = (uint8_t)(yv >> 8);
    }

    /* Step 3 + 4: move X, then screen cull.
     * X is 24-bit: page=$0440, hi=$0460, lo=$0480.
     * Velocity: hi=$0600, lo=$0620. */
    x_lo = *p_xlo;
    x_hi = *p_xhi;
    x_pg = *p_xpg;

    if ((*p_flags & 0x40u) == 0u) {
        /* bit6=0: X -= X_vel (moving left / toward scroll origin).
         * ROM: sec / lda $0480 / sbc $0620 / sta $0480
         *          lda $0460 / sbc $0600 / sta $0460
         *          lda $0440 / sbc #$00  / sta $0440 */
        uint32_t xpos = ((uint32_t)x_pg << 16) | ((uint32_t)x_hi << 8) | x_lo;
        uint32_t xvel = ((uint32_t)*p_xvel_hi << 8) | *p_xvel_lo;
        xpos -= xvel;
        x_lo = (uint8_t)xpos;
        x_hi = (uint8_t)(xpos >> 8);
        x_pg = (uint8_t)(xpos >> 16);
        *p_xlo = x_lo;
        *p_xhi = x_hi;
        *p_xpg = x_pg;

        /* Screen cull left: sec/lda $0460/sbc $1F → lo; lda $0440/sbc L0020 → hi.
         * bne LEF8C (hi != 0 = different page); cmp #$08 / bcc LEF8C (< 8 = off left) */
        x_rel16 = (uint16_t)((uint16_t)(((uint16_t)x_pg << 8) | x_hi)
                            - (uint16_t)(((uint16_t)state->z20_scroll_x_hi << 8) | state->z1f_scroll_x_lo));
        if (state->port_wide_spawn != 0u) {         /* WIDE SPAWN: the same edges, w further out */
            long rel = (long)(int16_t)x_rel16, w = state->port_wide_spawn;
            if (rel < 8L - w || rel >= 256L + w) { goto deactivate; }
            return false;
        }
        if ((uint8_t)(x_rel16 >> 8) != 0u) {
            goto deactivate;
        }
        screen_x_rel = (uint8_t)x_rel16;
        if (screen_x_rel < 0x08u) {
            goto deactivate;
        }
    } else {
        /* bit6=1: X += X_vel (moving right / away from scroll origin).
         * ROM: clc / lda $0480 / adc $0620 / sta $0480
         *           lda $0460 / adc $0600 / sta $0460
         *           lda $0440 / adc #$00  / sta $0440 */
        uint32_t xpos = ((uint32_t)x_pg << 16) | ((uint32_t)x_hi << 8) | x_lo;
        uint32_t xvel = ((uint32_t)*p_xvel_hi << 8) | *p_xvel_lo;
        xpos += xvel;
        x_lo = (uint8_t)xpos;
        x_hi = (uint8_t)(xpos >> 8);
        x_pg = (uint8_t)(xpos >> 16);
        *p_xlo = x_lo;
        *p_xhi = x_hi;
        *p_xpg = x_pg;

        /* Screen cull right: same relative calc; cmp #$F8 / bcs LEF8C (>= $F8 = off right) */
        x_rel16 = (uint16_t)((uint16_t)(((uint16_t)x_pg << 8) | x_hi)
                            - (uint16_t)(((uint16_t)state->z20_scroll_x_hi << 8) | state->z1f_scroll_x_lo));
        if (state->port_wide_spawn != 0u) {
            long rel = (long)(int16_t)x_rel16, w = state->port_wide_spawn;
            if (rel < -w || rel >= 248L + w) { goto deactivate; }
            return false;
        }
        if ((uint8_t)(x_rel16 >> 8) != 0u) {
            goto deactivate;
        }
        screen_x_rel = (uint8_t)x_rel16;
        if (screen_x_rel >= 0xF8u) {
            goto deactivate;
        }
    }

    /* LEF8A: clc; rts — object still alive */
    return false;

deactivate:
    /* LEF8C: lsr $0420,x — clears bit7 (active), shifts other flags right.
     * ROM `$0420,X` selects the active byte by X: X<16 → obj_flags_0420 (set A),
     * X>=16 → obj_hp_0430 (set B enemies). The C port passes slot 0-15 for both
     * sets, so clear the byte the current dispatcher's set actually uses. */
    if (state->obj_dispatch_secondary != 0u) {
        state->obj_hp_0430[x] = (uint8_t)(state->obj_hp_0430[x] >> 1u);
    } else {
        state->obj_flags_0420[x] = (uint8_t)(state->obj_flags_0420[x] >> 1u);
    }
    /* LEF8F: cpx #$10; bcc LEF9C — clear the secondary spawn registry (a no-op
     * for primary objects) so a scroll-culled object can respawn on scroll-back. */
    mm2_obj_lef8f_clear_registry(state, x);
    return true;
}

/* ── LDCF1 ($DCF1): primary weapon-projectile complex dispatch ──────────────
 * LDCD0 routes every active PRIMARY object whose flags ($0420,x) have bit1 set
 * to LDCF1, which computes screen X (already done by the C LDCD0 loop before
 * this call) and jumps through the LDD14/LDD24 pointer table indexed by
 * (obj_type_0400[x] - $2F).  The 16 targets ($2F..$3E) are the per-weapon
 * projectile step routines ($DD34..$E4E8).  Most player sub-weapon shots have
 * flags bit1 set (templates 1-6,8-11 → $82/$83/$86/$87), so without this
 * dispatch they never move — matching the "shot stays in place" bug.
 *
 * Fully ported here: types $2F/$30 Atomic Fire (Heat) — a charge object that
 * accumulates a hold-charge and, on B release, fires a size-scaled fireball
 * (LDD34); type $31 Air Shooter (spread); type $34 ($DFCE, vertical arc);
 * type $3E ($E4E8 = bare rts, no-op).  All other reachable projectile types
 * are routed through LEEEF (straight-line integrate + off-screen cull + damage)
 * as a faithful movement baseline — their velocity/gravity flags already
 * produce correct straight-shot motion; the weapon-specific special behaviour
 * (bouncing, segmented, time-stop) can be layered on per type as needed.
 *
 * `user` is a MM2ProjDispatchCtx* carrying frame + nmi (the Atomic Fire charge
 * handler needs the NMI frame counter $1C for charge-sprite/sound timing).
 * LDCD0 has already set obj_dispatch_secondary = 0 so LEEEF uses the primary
 * pool. */
static void mm2_weapon_proj_dispatch_ldcf1(void *user, uint8_t slot)
{
    MM2ProjDispatchCtx *ctx = (MM2ProjDispatchCtx *)user;
    MM2FrameState *frame;
    MM2ResetNmiState *nmi;
    uint8_t type;
    uint16_t yv;

    if (ctx == NULL || ctx->frame == NULL || slot >= 16u) { return; }
    frame = ctx->frame;
    nmi   = ctx->nmi;

    type = frame->obj_type_0400[slot];

    switch (type) {
    case 0x2Fu:
    case 0x30u: {
        /* $DD34 Atomic Fire (Heat).  ROM spawns a type-$30 "charge object" at
         * slot 2 when B is pressed (LDA9F); its per-frame handler here charges
         * while B is held, then on release spawns one size-scaled fireball.
         *   state == 0 : charge phase (object tracks the player, does not move)
         *   state 1/2/3: a fired fireball (small/medium/large) → animate + move
         *
         * Charge → size:  $AC (charge ctr) < $7D → small; < $BB → medium;
         *                  else large.  Ammo cost LDE44[size/2] = {1,6,10}. */
        static const uint8_t k_lde44_cost[4] = { 0x07u, 0x01u, 0x06u, 0x0Au };
        static const uint8_t k_lde41_anim[4] = { 0x00u, 0x01u, 0x04u, 0x07u };
        uint8_t state = frame->obj_state_04e0[slot];
        uint8_t size, cost, y_idx, sc;
        int fslot;

        if (state != 0u) {
            /* LDDEC: moving fireball — wrap the size-specific anim then LEEEF. */
            uint8_t anim = frame->obj_anim_06a0[slot];
            if (state < 2u) {                 /* small  */
                if (anim == 0x03u) { frame->obj_anim_06a0[slot] = 0x01u; }
            } else if (state == 2u) {         /* medium */
                if (anim == 0x06u) { frame->obj_anim_06a0[slot] = 0x04u; }
            } else {                          /* large  */
                if (anim == 0x09u) { frame->obj_anim_06a0[slot] = 0x07u; }
            }
            (void)mm2_object_step_leeef(frame, slot);
            break;
        }

        /* LDD3C: charge phase (state == 0). */
        frame->obj_anim_06a0[slot] = 0u;
        frame->obj_draw_0680[slot] = 0u;

        /* $AC charge counter, capped at $FF. */
        if (frame->zac_rapid_ctr != 0xFFu) { frame->zac_rapid_ctr++; }

        /* Size class 2/4/6 from charge thresholds ($7D, $BB). */
        size = 2u;
        if (frame->zac_rapid_ctr >= 0x7Du) {
            size = 4u;
            if (frame->zac_rapid_ctr >= 0xBBu) { size = 6u; }
        }

        /* Charge sprite palette flash: LDE18 cycles sprite-palette entries
         * $3F11/$3F13 (= nmi_palette_stream[17/19], the buffer LD0F5 uploads to
         * the PPU every NMI) so the charging orb pulses.  ROM writes $0367/$0369
         * in the $0356 palette buffer; in this port the uploaded alias is
         * nmi_palette_stream, so we must target that (obj_pattern_0356 is never
         * uploaded).  y = ($1C & $04) ? size : 0; $00 = size (SFX uses $00>>1). */
        frame->z00_col_result = size;
        if (nmi != NULL) {
            y_idx = ((nmi->znmi_frame & 0x04u) != 0u) ? size : 0u;
            mm2_bg_load_lde18(frame, nmi, y_idx,
                              &nmi->nmi_palette_stream[17],
                              &nmi->nmi_palette_stream[19]);
        }

        /* Charge object tracks the player position each frame. */
        frame->obj_y_hi_04a0[slot]   = frame->obj_y_hi_04a0[0];
        frame->obj_x_hi_0460[slot]   = frame->obj_x_hi_0460[0];
        frame->obj_x_page_0440[slot] = frame->obj_x_page_0440[0];

        /* Energy gate: need z9b_energy_table[1] ($9C) >= cost for this size. */
        sc   = (uint8_t)(size >> 1u);          /* size class 1/2/3 */
        cost = k_lde44_cost[sc & 3u];
        if (frame->z9b_energy_table[1] < cost) {
            /* Not enough energy: reset charge + sprite, deactivate object. */
            frame->zac_rapid_ctr  = 0u;
            frame->z00_col_result = size;
            if (nmi != NULL) {
                mm2_bg_load_lde18(frame, nmi, 0u,
                                  &nmi->nmi_palette_stream[17],
                                  &nmi->nmi_palette_stream[19]);
            }
            MM2_OFLAGS(frame, slot) >>= 1u;
            break;
        }

        /* LDD93: still holding B ($23 bit1)? keep charging (object persists). */
        if ((frame->z23_joy1 & 0x02u) != 0u) { break; }

        /* LDD9A: B released → fire.  Reset charge + sprite, drop the charge
         * object at slot 2 (ROM `lsr $0422`), find a free slot 4..2. */
        frame->zac_rapid_ctr  = 0u;
        frame->z00_col_result = size;
        if (nmi != NULL) {
            mm2_bg_load_lde18(frame, nmi, 0u,
                              &nmi->nmi_palette_stream[17],
                              &nmi->nmi_palette_stream[19]);
        }
        frame->obj_flags_0420[2] = (uint8_t)(frame->obj_flags_0420[2] >> 1u);

        fslot = -1;
        {
            int s;
            for (s = 4; s >= 2; s--) {
                if ((frame->obj_flags_0420[s] & 0x80u) == 0u) { fslot = s; break; }
            }
        }
        if (fslot < 2) { break; }              /* LDDB0: no free slot */

        /* LDDB1: spawn the fireball (template 1 → type $30) unless the player
         * is blinking ($F9), matching the ROM quirk that still spends energy. */
        if (frame->zf9_player_blink == 0u) {
            mm2_spawn_secondary_ld3e0(frame, 1u, (uint8_t)fslot);
            frame->obj_state_04e0[fslot]       = sc;
            frame->obj_hitbox_type_0590[fslot] = sc;
            frame->obj_anim_06a0[fslot]        = k_lde41_anim[sc & 3u];
            frame->obj_screen_x_06e0[fslot] =
                (uint8_t)(frame->obj_x_hi_0460[fslot] - frame->z1f_scroll_x_lo);
        }
        /* LDDD3: deduct energy, fire SFX $38, launch velocity, shoot pose. */
        frame->z9b_energy_table[1] =
            (uint8_t)(frame->z9b_energy_table[1] - cost);
        mm2_track_queue_push_lc051(frame, 0x38u);
        frame->obj_xvel_hi_0600[fslot] = 0x04u;
        if (frame->z2c_stage_clear != 0u) {
            mm2_player_shoot_pose(frame, 0x01u);
        }
        break;
    }

    case 0x34u: {
        /* $DFCE projectile — a vertical arc driven by obj_state_04e0 (spawn
         * zeroes it).  NOTE: this is type $34's weapon, NOT Atomic Fire (which
         * is $2F/$30 above).
         *   state <  $12 : ascend  → yvel -= $004B, state++, LEEEF
         *   state == $12 : flip facing bit ($40); then fall to descend branch
         *   state == $23 : deactivate (obj_flags_0420 >>= 1)
         *   $12..$22     : descend → yvel += $004B, state++, LEEEF */
        uint8_t state = frame->obj_state_04e0[slot];
        if (state < 0x12u) {
            yv = (uint16_t)(((uint16_t)frame->obj_yvel_hi_0640[slot] << 8)
                            | frame->obj_yvel_lo_0660[slot]);
            yv = (uint16_t)(yv - 0x4Bu);
            frame->obj_yvel_lo_0660[slot] = (uint8_t)yv;
            frame->obj_yvel_hi_0640[slot] = (uint8_t)(yv >> 8);
            frame->obj_state_04e0[slot]++;
            (void)mm2_object_step_leeef(frame, slot);
            break;
        }
        if (state == 0x12u) {
            frame->obj_flags_0420[slot] ^= 0x40u;   /* eor #$40 */
        }
        if (frame->obj_state_04e0[slot] == 0x23u) {
            frame->obj_flags_0420[slot] >>= 1u;      /* lsr $0420,x */
            break;
        }
        yv = (uint16_t)(((uint16_t)frame->obj_yvel_hi_0640[slot] << 8)
                        | frame->obj_yvel_lo_0660[slot]);
        yv = (uint16_t)(yv + 0x4Bu);
        frame->obj_yvel_lo_0660[slot] = (uint8_t)yv;
        frame->obj_yvel_hi_0640[slot] = (uint8_t)(yv >> 8);
        frame->obj_state_04e0[slot]++;
        (void)mm2_object_step_leeef(frame, slot);
        break;
    }

    case 0x31u: {
        /* $DE48 Air Shooter tornado: per-slot X velocity from the $DE6E/$DE71
         * tables (index = slot-2, the three shots spawned into slots 2,3,4),
         * plus a constant upward pull (yvel += $0010) each frame, then LEEEF. */
        static const uint8_t k_air_xvel_lo[3] = {0x19u, 0x99u, 0x33u}; /* $DE6E */
        static const uint8_t k_air_xvel_hi[3] = {0x01u, 0x01u, 0x02u}; /* $DE71 */
        uint8_t idx = (uint8_t)(slot - 2u);
        if (idx < 3u) {
            frame->obj_xvel_lo_0620[slot] = k_air_xvel_lo[idx];
            frame->obj_xvel_hi_0600[slot] = k_air_xvel_hi[idx];
        }
        yv = (uint16_t)(((uint16_t)frame->obj_yvel_hi_0640[slot] << 8)
                        | frame->obj_yvel_lo_0660[slot]);
        yv = (uint16_t)(yv + 0x10u);
        frame->obj_yvel_lo_0660[slot] = (uint8_t)yv;
        frame->obj_yvel_hi_0640[slot] = (uint8_t)(yv >> 8);
        (void)mm2_object_step_leeef(frame, slot);
        break;
    }

    case 0x35u: {
        /* $E016 Crash Bomber (player weapon).  state 0: fly + wall-probe ahead
         * (objX±6 at objY-8 then objY+8); on a solid hit STICK, else LEEEF.
         * state 1: stuck countdown ($06C0 $7E→0). state 2: detonate — spawn a
         * 4-point cross of type-$2F explosion objects (slots 6..3), then cull. */
        static const uint8_t k_e14f_solid[16] = {
            0u,1u,0u,0u,0u,1u,1u,1u,1u,0u,0u,0u,0u,0u,0u,0u };
        static const int8_t  k_e11f_dy[16] = {
            -8,-16,8,0,-8,-8,8,0,-16,0,16,16,-16,-8,8,8 };
        static const int8_t  k_e12f_dx[16] = {
            -8,8,0,16,-8,16,-16,8,0,0,-8,16,-16,16,-16,8 };
        static const int8_t  k_e13f_dpage[16] = {
            -1,0,0,0,-1,0,-1,0,0,0,-1,0,-1,0,-1,0 };
        uint8_t st35 = frame->obj_state_04e0[slot];

        if (st35 == 0u) {
            uint8_t px_lo, px_pg, probe_y, res, solid;
            frame->obj_anim_06a0[slot] = 0u;
            frame->obj_draw_0680[slot] = 0u;
            probe_y = (uint8_t)(frame->obj_y_hi_04a0[slot] - 8u);
            /* $E036/$E046: probe X = objX ± 6 with page carry/borrow into $09. */
            if ((frame->obj_flags_0420[slot] & 0x40u) != 0u) {     /* facing right */
                uint16_t s = (uint16_t)frame->obj_x_hi_0460[slot] + 6u;
                px_lo = (uint8_t)s;
                px_pg = (uint8_t)(frame->obj_x_page_0440[slot] + (uint8_t)(s >> 8u));
            } else {                                               /* facing left */
                uint16_t s = (uint16_t)frame->obj_x_hi_0460[slot] - 6u;
                px_lo = (uint8_t)s;
                px_pg = (uint8_t)(frame->obj_x_page_0440[slot] - (uint8_t)((s >> 8u) & 1u));
            }
            /* $CBA2 = entity-hitbox scan, then level tile-map collision. The
             * hitbox scan alone never sees a wall — the tile probe does. */
            res = mm2_hitbox_scan_lcba2_pg(frame, px_lo, px_pg, probe_y);
            if (res == 0u) {
                res = mm2_wall_collision_lcbc3(frame, px_lo, px_pg, probe_y, 0u,
                                               frame->collision_bank_16k);
            }
            solid = k_e14f_solid[res & 0x0Fu];
            if (!solid) {
                probe_y = (uint8_t)(probe_y + 0x10u);              /* probe objY+8 */
                res = mm2_hitbox_scan_lcba2_pg(frame, px_lo, px_pg, probe_y);
                if (res == 0u) {
                    res = mm2_wall_collision_lcbc3(frame, px_lo, px_pg, probe_y, 0u,
                                                   frame->collision_bank_16k);
                }
                solid = k_e14f_solid[res & 0x0Fu];
            }
            if (solid) {
                mm2_track_queue_push_lc051(frame, 0x2Eu);          /* $E078 stick */
                frame->obj_flags_0420[slot] &= 0xFEu;
                frame->obj_anim_06a0[slot]++;
                frame->obj_state_04e0[slot]++;
                frame->obj_spawn_06c0[slot] = 0x7Eu;
            } else {
                (void)mm2_object_step_leeef(frame, slot);          /* $E074 fly */
            }
            break;
        }

        if (st35 == 1u) {
            /* $E092: stuck — hold pose, count down, then arm the blast. */
            int rel;
            if (frame->obj_anim_06a0[slot] == 0x04u) { frame->obj_anim_06a0[slot] = 0x02u; }
            if (--frame->obj_spawn_06c0[slot] == 0u) {
                frame->obj_anim_06a0[slot]  = 0x05u;
                frame->obj_draw_0680[slot]  = 0u;
                frame->obj_spawn_06c0[slot] = 0x38u;
                frame->obj_state_04e0[slot]++;
            }
            /* $E4E9 off-screen-X cull. */
            rel = ((int)frame->obj_x_page_0440[slot] << 8 | frame->obj_x_hi_0460[slot])
                - ((int)frame->z20_scroll_x_hi << 8 | frame->z1f_scroll_x_lo);
            if (rel < 0 || rel >= 0x100) { frame->obj_flags_0420[slot] >>= 1u; }
            break;
        }

        /* $E0BD: state 2 — detonate.  Every 8th frame spawn a 4-point cross. */
        {
            int rel;
            frame->obj_draw_0680[slot] = 0u;
            if ((frame->obj_spawn_06c0[slot] & 0x07u) == 0u) {
                uint8_t quad = (uint8_t)((frame->obj_spawn_06c0[slot] >> 1u) & 0x0Cu);
                uint8_t bx = frame->obj_x_hi_0460[slot];
                uint8_t bpg = frame->obj_x_page_0440[slot];
                uint8_t by = frame->obj_y_hi_04a0[slot];
                int cnt;
                mm2_track_queue_push_lc051(frame, 0x2Bu);
                for (cnt = 6; cnt > 2; cnt--) {   /* slots 6,5,4,3 */
                    uint8_t d = (uint8_t)cnt;
                    uint16_t xsum;
                    frame->obj_type_0400[d]    = 0x2Fu;   /* template $0C */
                    frame->obj_flags_0420[d]   = 0x81u;
                    frame->obj_xvel_lo_0620[d] = 0u;
                    frame->obj_xvel_hi_0600[d] = 0u;
                    frame->obj_yvel_lo_0660[d] = 0u;
                    frame->obj_yvel_hi_0640[d] = 0u;
                    frame->obj_anim_06a0[d]    = 0u;
                    frame->obj_draw_0680[d]    = 0u;
                    frame->obj_state_04e0[d]   = 0u;
                    /* $E4FF sets $06E0 = bomb_xhi - scroll BEFORE the cross offset
                     * is added to $0460, so all four points share the BOMB's
                     * screen X for LE5EC's dx check (a vertical hit column); only
                     * $04A0/$0460 get the per-point offset.  Deriving $06E0 from
                     * the offset x_hi gave each point its own column, so the
                     * cross missed enemies the bomb's column covered. */
                    frame->obj_screen_x_06e0[d] =
                        (uint8_t)(bx - frame->z1f_scroll_x_lo);
                    frame->obj_y_hi_04a0[d]   = (uint8_t)(by + (uint8_t)k_e11f_dy[quad & 0x0Fu]);
                    xsum = (uint16_t)bx + (uint8_t)k_e12f_dx[quad & 0x0Fu];
                    frame->obj_x_hi_0460[d]   = (uint8_t)xsum;
                    /* ROM chains the x_page adc without CLC → carry from x_hi. */
                    frame->obj_x_page_0440[d] = (uint8_t)(bpg + (uint8_t)k_e13f_dpage[quad & 0x0Fu]
                                                          + (uint8_t)(xsum >> 8));
                    quad++;
                }
            }
            if (frame->obj_spawn_06c0[slot]-- == 0u) {
                frame->obj_flags_0420[slot] >>= 1u;   /* $E117 deactivate */
            } else {
                rel = ((int)frame->obj_x_page_0440[slot] << 8 | frame->obj_x_hi_0460[slot])
                    - ((int)frame->z20_scroll_x_hi << 8 | frame->z1f_scroll_x_lo);
                if (rel < 0 || rel >= 0x100) { frame->obj_flags_0420[slot] >>= 1u; }
            }
        }
        break;
    }

    case 0x32u: {
        /* $DE74 Leaf Shield.  Each of the 4 spawned leaves (slots 2-5) forms a
         * diamond around the player while state==0, its radius $06C0,x growing
         * by 2 each frame; the sign of the ±radius offset comes from the leaf
         * index (slot-2) bit0 (X) / bit1 (Y).  When a leaf's radius reaches $0C
         * the shield collapses to a single attached object (slot 2) and slots
         * 3-5 deactivate.  state==1: the shield rides on the player and launches
         * on a D-pad press (horizontal on L/R, vertical on U/D), draining $9E.
         * Any other state: a thrown leaf that flies via LEEEF ($EEEF). */
        uint8_t st = frame->obj_state_04e0[slot];
        if (st == 0u) {
            uint8_t  r    = frame->obj_spawn_06c0[slot];     /* $01 radius */
            uint8_t  idx  = (uint8_t)(slot - 2u);            /* $00 leaf index */
            uint16_t base = (uint16_t)(((uint16_t)frame->obj_x_page_0440[0] << 8)
                                       | frame->obj_x_hi_0460[0]);
            uint16_t px   = (idx & 1u) ? (uint16_t)(base + r) : (uint16_t)(base - r);
            frame->obj_draw_0680[slot]   = 0u;
            frame->obj_x_hi_0460[slot]   = (uint8_t)px;
            frame->obj_x_page_0440[slot] = (uint8_t)(px >> 8);
            frame->obj_y_hi_04a0[slot]   = (idx & 2u)
                ? (uint8_t)(frame->obj_y_hi_04a0[0] + r)
                : (uint8_t)(frame->obj_y_hi_04a0[0] - r);
            if (r == 0x0Cu) {
                /* DED4: shield formed → collapse to slot 2, drop slots 3-5. */
                frame->obj_flags_0420[3] >>= 1u;
                frame->obj_flags_0420[4] >>= 1u;
                frame->obj_flags_0420[5] >>= 1u;
                frame->obj_flags_0420[2]  = 0x83u;
                frame->obj_state_04e0[2]  = 0x01u;
                frame->obj_anim_06a0[2]   = 0x01u;
            } else {
                frame->obj_spawn_06c0[slot] = (uint8_t)(r + 2u);
            }
            break;
        }
        /* DEED: animate (blink → frame 6; else wrap 1..4). */
        if (frame->zf9_player_blink != 0u) {
            frame->obj_anim_06a0[slot] = 0x06u;
        } else {
            uint8_t anim = frame->obj_anim_06a0[slot];
            frame->obj_anim_06a0[slot] = (anim >= 0x05u) ? 0x01u : anim;
        }
        if (frame->obj_state_04e0[slot] != 0x01u) {
            /* DF69: thrown leaf → straight-line integrate. */
            (void)mm2_object_step_leeef(frame, slot);
            break;
        }
        /* DF08: attached shield (state 1) rides the player. */
        if (nmi != NULL && (nmi->znmi_frame & 0x07u) == 0u) {
            mm2_track_queue_push_lc051(frame, 0x31u);        /* spin SFX */
        }
        frame->obj_x_hi_0460[slot]   = frame->obj_x_hi_0460[0];
        frame->obj_x_page_0440[slot] = frame->obj_x_page_0440[0];
        frame->obj_y_hi_04a0[slot]   = frame->obj_y_hi_04a0[0];
        if (frame->zf9_player_blink != 0u) {
            frame->obj_y_hi_04a0[slot] = 0u;
        }
        /* DF2E: launch on a D-pad press ($23 & $F0). */
        if ((frame->z23_joy1 & 0xF0u) == 0u) { break; }
        if (frame->zf9_player_blink != 0u) {
            frame->obj_flags_0420[slot] >>= 1u;              /* DF38: drop if blinking */
            break;
        }
        if ((frame->z23_joy1 & 0xC0u) != 0u) {
            /* DF40: horizontal throw (L/R) — facing from the pressed side. */
            uint8_t face = (uint8_t)(((frame->z23_joy1 & 0xC0u) >> 1u) & 0x40u);
            frame->obj_flags_0420[slot]   = (uint8_t)(face | 0x83u);
            frame->obj_xvel_hi_0600[slot] = 0x04u;
        } else {
            /* DF4F: vertical throw (U/D) — yvel from $DF6D = {up:$04, down:$FC}. */
            static const uint8_t k_df6d[2] = { 0x04u, 0xFCu };
            uint8_t yi = ((frame->z23_joy1 & 0x10u) != 0u) ? 0u : 1u;
            frame->obj_yvel_hi_0640[slot] = k_df6d[yi];
        }
        /* DF5E: drain Leaf Shield energy (ZP $9E = z9b_energy_table[3]); advance. */
        frame->z9b_energy_table[3] = (uint8_t)(frame->z9b_energy_table[3] - 3u);
        frame->obj_state_04e0[slot]++;
        break;
    }

    case 0x33u: {
        /* $DF6F Bubble Lead.  Falls with gravity; on floor contact it latches a
         * slow ground-crawl (xvel_hi=2, yvel=FF:C0), pops at a wall, and arcs
         * off a ledge.  Primary weapon object (slots 2-5) → shared velocity.
         * ROM: lda #$07/sta $01; lda #$07/sta $02; jsr LF0CF (z00=floor, z03=wall). */
        uint8_t st = frame->obj_state_04e0[slot];
        mm2_xy_collision_lf0cf(frame, slot, 0x07u, 0x07u, frame->collision_bank_16k);
        if (st == 0u) {
            /* LDF7F: falling — no floor keeps falling, floor contact starts the crawl. */
            if (frame->z00_col_result != 0u) {
                frame->obj_state_04e0[slot]++;                 /* → state 1 */
                frame->obj_flags_0420[slot] &= 0xFBu;          /* clear bit2 */
                frame->obj_yvel_lo_0660[slot] = 0xC0u;         /* LDF8E */
                frame->obj_yvel_hi_0640[slot] = 0xFFu;
                frame->obj_xvel_hi_0600[slot] = 0x02u;
            }
            (void)mm2_object_step_leeef(frame, slot);          /* LDFCA */
            break;
        }
        if (st == 1u) {
            /* LDF9F: crawling — wall pops it, ledge arcs it off, else keep crawling. */
            if (frame->z03_xcol_result != 0u) {
                frame->obj_flags_0420[slot] >>= 1u;            /* LDFA7: deactivate */
                break;
            }
            if (frame->z00_col_result == 0u) {
                /* LDFAB: no floor (ledge) → arc off. */
                frame->obj_xvel_hi_0600[slot] = 0x00u;
                frame->obj_yvel_lo_0660[slot] = 0x00u;
                frame->obj_yvel_hi_0640[slot] = 0xFEu;
                frame->obj_state_04e0[slot]++;                 /* → state 2 */
            }
            (void)mm2_object_step_leeef(frame, slot);
            break;
        }
        /* LDFC1: state 2 — no floor keeps arcing; regained floor drops back to
         * the crawl (LDF8E). */
        if (frame->z00_col_result != 0u) {
            frame->obj_state_04e0[slot]--;                     /* 2 → 1 */
            frame->obj_yvel_lo_0660[slot] = 0xC0u;             /* LDF8E */
            frame->obj_yvel_hi_0640[slot] = 0xFFu;
            frame->obj_xvel_hi_0600[slot] = 0x02u;
        }
        (void)mm2_object_step_leeef(frame, slot);
        break;
    }

    case 0x3Bu: {
        /* $E471: deflected-weapon bounce (type $3B — e.g. a Leaf Shield leaf
         * sent back off an invulnerable enemy).  Kicks up-and-away, accelerates
         * horizontally, then LEEEF culls it off-screen.  Without this the leaf
         * fell to the default LEEEF with zero velocity and froze in place,
         * leaving an active primary weapon slot that blocked the pause menu. */
        frame->obj_draw_0680[slot] = 0u;                       /* sta $0680,x */
        if (frame->obj_state_04e0[slot] == 0u) {               /* lda $04E0,x; bne $E4AE */
            if (frame->obj_spawn_06c0[slot] == 0u) {           /* lda $06C0,x; bne $E4DD */
                uint8_t f = (uint8_t)(frame->obj_flags_0420[slot] ^ 0x40u);
                frame->obj_flags_0420[slot] = f;               /* eor #$40; sta $0420,x */
                frame->obj_anim_06a0[slot]++;                  /* inc $06A0,x */
                if (f & 0x40u) { frame->obj_anim_06a0[slot]++; } /* and #$40; bne → inc */
                frame->obj_xvel_lo_0620[slot] = 0u;            /* sta $0620,x */
                frame->obj_yvel_lo_0660[slot] = 0u;            /* sta $0660,x */
                frame->obj_yvel_hi_0640[slot] = 0xFEu;         /* lda #$FE; sta $0640,x */
                frame->obj_xvel_hi_0600[slot] = 0x01u;         /* lda #$01; sta $0600,x */
                frame->obj_spawn_06c0[slot]   = 0x10u;         /* lda #$10; sta $06C0,x */
                frame->obj_state_04e0[slot]++;                 /* inc $04E0,x → 1 */
            }
        } else {
            /* $E4AE: airborne — accelerate the horizontal drift each frame. */
            uint16_t xv = (uint16_t)(((uint16_t)frame->obj_xvel_hi_0600[slot] << 8)
                                     | frame->obj_xvel_lo_0620[slot]);
            xv = (uint16_t)(xv + 0x40u);                       /* $0620:$0600 += $40 */
            frame->obj_xvel_lo_0620[slot] = (uint8_t)(xv & 0xFFu);
            frame->obj_xvel_hi_0600[slot] = (uint8_t)(xv >> 8);
            if (frame->obj_spawn_06c0[slot] == 0u) {           /* lda $06C0,x; bne $E4DD */
                frame->obj_anim_06a0[slot]    = 0u;            /* sta $06A0,x */
                frame->obj_xvel_lo_0620[slot] = 0u;            /* sta $0620,x */
                frame->obj_xvel_hi_0600[slot] = 0u;            /* sta $0600,x */
                frame->obj_yvel_lo_0660[slot] = 0u;            /* sta $0660,x */
                frame->obj_yvel_hi_0640[slot] = 0u;            /* sta $0640,x */
                frame->obj_spawn_06c0[slot]   = 0x02u;         /* lda #$02; sta $06C0,x */
                frame->obj_state_04e0[slot]--;                 /* dec $04E0,x → 0 */
            }
        }
        frame->obj_spawn_06c0[slot]--;                         /* $E4DD: dec $06C0,x */
        (void)mm2_object_step_leeef(frame, slot);              /* jsr LEEEF */
        break;
    }

    case 0x3Cu:
    case 0x3Du:
        /* $E4E4→LE4E9: deflected-weapon residual (type $3D set by LE754 when a
         * shot is deflected off an invulnerable target) / $3C.  It NEVER moves —
         * it holds position until it scrolls off-screen, then deactivates.
         * Falling to the default LEEEF flew it off, leaving stale sub-pixel that
         * later slot occupants inherited (fullPlay1 objram chain → 106277). */
        {
            uint16_t rel = (uint16_t)(
                (uint16_t)(((uint16_t)frame->obj_x_page_0440[slot] << 8)
                           | frame->obj_x_hi_0460[slot])
              - (uint16_t)(((uint16_t)frame->z20_scroll_x_hi << 8)
                           | frame->z1f_scroll_x_lo));
            if ((uint8_t)(rel >> 8) != 0u) {       /* off-screen (borrow/page!=0) */
                frame->obj_flags_0420[slot] >>= 1u; /* LE4FA: lsr $0420,x */
            }
        }
        break;

    case 0x3Eu:
        /* $E4E8: bare rts — no per-frame step. */
        break;

    case 0x38u: {
        /* $E190 Item-1 rising platform.  state 0: rise while timer $06C0 climbs
         * to $BB, then latch timer=$3E and advance to state 1.  state 1: hover
         * while the timer counts down; at 0 the platform lands.  Both moving
         * states probe for a ceiling (LE3ED); a hit stops the rise and lands
         * the platform.  The rideable top is published in the boss-segment
         * registers $059E/$05A1 which, for an Item slot (2-4), alias
         * obj_boss_05a0[slot-2] (half-width) / obj_boss_05a0[slot+1] (top-Y) —
         * the same table mm2_player_ride_scan reads.  Landing/off-screen cull
         * clears the half-width so the platform stops being solid. */
        uint8_t st = frame->obj_state_04e0[slot];
        uint8_t do_collision = 0u;
        uint8_t do_land = 0u;

        if (st == 0u) {
            if (++frame->obj_spawn_06c0[slot] == 0xBBu) {
                frame->obj_spawn_06c0[slot] = 0x3Eu;
                frame->obj_state_04e0[slot]++;            /* → state 1 */
            } else if (frame->obj_anim_06a0[slot] == 0x02u) {
                frame->obj_anim_06a0[slot] = 0u;
            }
            do_collision = 1u;                            /* E1CD */
        } else if (st == 0x01u) {
            if (frame->obj_anim_06a0[slot] == 0x07u) { frame->obj_anim_06a0[slot] = 0x03u; }
            if (--frame->obj_spawn_06c0[slot] == 0u) {
                do_land = 1u;                             /* E1F3 */
            } else {
                do_collision = 1u;                        /* E1CD */
            }
        }
        /* state 2 (landed): skip collision — fall straight to LEEEF (E205). */

        if (do_collision) {
            uint8_t z03 = 0x04u;
            if (slot >= 2u && slot <= 4u) {
                frame->obj_boss_05a0[slot + 1u] =
                    (uint8_t)(frame->obj_y_hi_04a0[slot] - 4u);   /* $05A1,x top-Y */
                frame->obj_boss_05a0[slot - 2u] = 0x14u;          /* $059E,x half-width */
            }
            frame->z2b_spawn_timer = slot;                        /* ROM stx $2B for LE3ED */
            mm2_hitbox_dir_scan_le3ed(frame, slot, 0x0Bu, 0x1Du, &z03);
            if (frame->z00_col_result != 0u) {
                frame->obj_yvel_lo_0660[slot] = 0u;               /* ceiling → stop rising */
                do_land = 1u;
            }
        }

        if (do_land) {
            frame->obj_state_04e0[slot] = 0x02u;
            frame->obj_anim_06a0[slot]  = 0x08u;
            frame->obj_draw_0680[slot]  = 0u;
            if (slot >= 2u && slot <= 4u) { frame->obj_boss_05a0[slot - 2u] = 0u; }
        }

        if (mm2_object_step_leeef(frame, slot)
            && slot >= 2u && slot <= 4u) {
            frame->obj_boss_05a0[slot - 2u] = 0u;                 /* culled → clear half-width */
        }
        break;
    }

    case 0x39u: {
        /* $E210 Item-2 horizontal platform.  A startup delay ($04E0) holds it
         * still; then every $13 frames it drains its energy ($A5 = Item-2 ammo)
         * and, when spent, expires (E228).  While live it accelerates its X
         * velocity to a $0200 cap, checks a horizontal wall (LF0CF) and two
         * ceiling points (x±$10, y-$20) — a hit expires it — then publishes the
         * rideable top ($05A1 = y-4, $059E = $18 half-width; wider than Item-1).
         * Expiry parks it as a plain flags=$80 object (bit1 clear → LEEEF next
         * frame) with the disappear anim ($05). */
        /* 9 B, from the player's assets. */
        const uint8_t *k_le14f = fl_table(MM2_ETBL_LE14F);
        uint8_t st = frame->obj_state_04e0[slot];
        uint8_t skip_timer = 0u;
        uint8_t expire = 0u;

        if (st != 0u) {
            if (--frame->obj_state_04e0[slot] != 0u) { skip_timer = 1u; }
        }

        if (!skip_timer) {
            uint8_t do_accel = 1u;
            if (--frame->obj_spawn_06c0[slot] == 0u) {
                frame->obj_spawn_06c0[slot] = 0x13u;
                if (--frame->z9b_energy_table[10] == 0u) { expire = 1u; do_accel = 0u; }
            }
            if (do_accel && frame->obj_xvel_hi_0600[slot] != 0x02u) {
                uint16_t xv = (uint16_t)frame->obj_xvel_lo_0620[slot] + 0x08u;
                frame->obj_xvel_lo_0620[slot] = (uint8_t)xv;
                frame->obj_xvel_hi_0600[slot] =
                    (uint8_t)(frame->obj_xvel_hi_0600[slot] + (uint8_t)(xv >> 8));
                if (frame->obj_xvel_hi_0600[slot] == 0x02u) {
                    frame->obj_xvel_lo_0620[slot] = 0u;
                }
            }
        }

        if (!expire) {
            /* E266: horizontal wall probe (LF0CF sets z03_xcol_result). */
            mm2_xy_collision_lf0cf(frame, slot, 0x0Fu, 0x08u, frame->collision_bank_16k);
            if (frame->z03_xcol_result != 0u) {
                expire = 1u;
            } else {
                uint8_t z0a = (uint8_t)(frame->obj_y_hi_04a0[slot] - 0x20u);
                uint8_t z08 = (uint8_t)(frame->obj_x_hi_0460[slot] - 0x10u);
                uint8_t z09 = (uint8_t)(frame->obj_x_page_0440[slot]
                                       - ((frame->obj_x_hi_0460[slot] < 0x10u) ? 1u : 0u));
                uint8_t r = mm2_hitbox_wallscan_lcc63(frame, z08, z09, z0a);
                if (k_le14f[(r & 8u) ? 8u : r] != 0u) {
                    expire = 1u;
                } else {
                    uint16_t x16 = (uint16_t)z08 + 0x20u;
                    z08 = (uint8_t)x16;
                    z09 = (uint8_t)(z09 + (uint8_t)(x16 >> 8));
                    r = mm2_hitbox_wallscan_lcc63(frame, z08, z09, z0a);
                    if (k_le14f[(r & 8u) ? 8u : r] != 0u) { expire = 1u; }
                }
            }
        }

        if (expire) {
            /* E228: park the platform + disappear anim. */
            frame->obj_anim_06a0[slot]    = 0x05u;
            frame->obj_boss_05a0[0]       = 0u;      /* $05A0 (absolute, per ROM) */
            frame->obj_xvel_hi_0600[slot] = 0u;
            frame->obj_xvel_lo_0620[slot] = 0u;
            frame->obj_draw_0680[slot]    = 0u;
            frame->obj_flags_0420[slot]   = 0x80u;
        } else {
            /* E2B8: publish the rideable top. */
            if (slot >= 2u && slot <= 4u) {
                frame->obj_boss_05a0[slot + 1u] =
                    (uint8_t)(frame->obj_y_hi_04a0[slot] - 4u);   /* $05A1,x top-Y */
                frame->obj_boss_05a0[slot - 2u] = 0x18u;          /* $059E,x half-width */
            }
            if (frame->obj_anim_06a0[slot] == 0x04u) { frame->obj_anim_06a0[slot] = 0u; }
        }

        if (mm2_object_step_leeef(frame, slot)
            && slot >= 2u && slot <= 4u) {
            frame->obj_boss_05a0[slot - 2u] = 0u;                 /* culled → clear half-width */
        }
        break;
    }

    case 0x3Au: {
        /* $E2DD Item-3 wall-climbing platform.  state 0: fly horizontally; on a
         * horizontal wall hit (LF0CF) stick to it (gravity off, small down
         * velocity) and advance to the climb state; while flying up into a
         * ceiling, bounce back down.  state != 0: publish the rideable top
         * ($05A1 = y-8, $059E = $14), probe walls/ceilings via LE3ED and climb
         * the wall, expiring after $3E climb ticks or when the Item-3 ammo ($A6)
         * runs out.  Control flow mirrors the ROM's interleaved branches. */
        uint8_t st3 = frame->obj_state_04e0[slot];
        uint8_t z04_saved = 0u;
        uint8_t z03e = 0x08u;

        if (st3 != 0u) { goto item3_e347; }

        /* STATE 0 (E2DD): fly + wall-stick. */
        z04_saved = frame->obj_yvel_hi_0640[slot];   /* $04 = pre-collision yvel_hi */
        mm2_xy_collision_lf0cf(frame, slot, 0x0Au, 0x08u, frame->collision_bank_16k);
        if (frame->z03_xcol_result != 0u) {
            /* E2F6: hit a wall → stick, drop gravity, enter climb state. */
            frame->obj_yvel_lo_0660[slot] = 0x62u;
            frame->obj_yvel_hi_0640[slot] = 0u;
            frame->obj_xvel_lo_0620[slot] = 0u;
            frame->obj_xvel_hi_0600[slot] = 0u;
            frame->obj_flags_0420[slot]  &= 0xFBu;
            frame->obj_state_04e0[slot]++;
            goto item3_e325;
        }
        /* E313: flying up into a ceiling → bounce down. */
        if ((z04_saved & 0x80u) && frame->z00_col_result != 0u) {
            frame->obj_yvel_hi_0640[slot] = 0x03u;
            frame->obj_yvel_lo_0660[slot] = 0x76u;
        }
        goto item3_e325;

    item3_e347: /* climb phase */
        if (slot >= 2u && slot <= 4u) {
            frame->obj_boss_05a0[slot + 1u] = (uint8_t)(frame->obj_y_hi_04a0[slot] - 8u); /* $05A1 */
            frame->obj_boss_05a0[slot - 2u] = 0x14u;                                       /* $059E */
        }
        frame->z2b_spawn_timer = slot;
        mm2_hitbox_dir_scan_le3ed(frame, slot, 0x0Cu, 0x21u, &z03e);
        frame->z03_xcol_result = z03e;    /* E3ED pass-1 flag → $03 */
        if ((frame->obj_state_04e0[slot] & 0x0Fu) >= 2u) { goto item3_e3b6; }
        if (frame->obj_state_04e0[slot] & 0x80u) { frame->obj_state_04e0[slot]++; }
        goto item3_e377;

    item3_e3b6:
        if (!(frame->obj_state_04e0[slot] & 0x80u)) { goto item3_e3cc; }
        frame->obj_state_04e0[slot] &= 0x0Fu;
        frame->obj_yvel_lo_0660[slot] = 0x62u;
        frame->obj_yvel_hi_0640[slot] = 0u;
        goto item3_e377;
    item3_e3cc:
        if (!(frame->obj_yvel_hi_0640[slot] & 0x80u)) { goto item3_e3d5; }
        if (frame->z00_col_result != 0u) { goto item3_e39d; }
    item3_e3d5:
        frame->obj_yvel_lo_0660[slot] = 0x9Eu;
        frame->obj_yvel_hi_0640[slot] = 0xFFu;
        /* fall to E377 */

    item3_e377:
        if (frame->z00_col_result != 0u) { goto item3_e39d; }
        if (frame->z03_xcol_result != 0u) { goto item3_e325; }
        frame->obj_yvel_hi_0640[slot] = 0u;
        frame->obj_yvel_lo_0660[slot] = 0u;
        if (frame->obj_anim_06a0[slot] == 0x09u) { frame->obj_anim_06a0[slot] = 0x05u; }
        /* E393: climb tick */
        if (++frame->obj_hitbox_type_0590[slot] < 0x3Eu) { goto item3_e336; }
        goto item3_e39d;

    item3_e325:
        frame->obj_hitbox_type_0590[slot] = 0u;
        if (frame->obj_anim_06a0[slot] == 0x04u) { frame->obj_anim_06a0[slot] = 0u; }
    item3_e336:
        if (--frame->obj_spawn_06c0[slot] == 0u) {
            frame->obj_spawn_06c0[slot] = 0x1Fu;
            if (--frame->z9b_energy_table[11] == 0u) { goto item3_e39d; }
        }
        /* E344 → E3E2: integrate + cull. */
        if (mm2_object_step_leeef(frame, slot) && slot >= 2u && slot <= 4u) {
            frame->obj_boss_05a0[slot - 2u] = 0u;
        }
        break;

    item3_e39d: /* expire: park + disappear anim (no LEEEF). */
        frame->obj_anim_06a0[slot]    = 0x0Au;
        frame->obj_yvel_hi_0640[slot] = 0u;
        frame->obj_yvel_lo_0660[slot] = 0u;
        frame->obj_draw_0680[slot]    = 0u;
        if (slot >= 2u && slot <= 4u) { frame->obj_boss_05a0[slot - 2u] = 0u; }
        frame->obj_flags_0420[slot]   = 0x80u;
        break;
    }

    case 0x36u:
    case 0x37u: {
        /* $E158 Time Stopper: while its energy (z9b_energy_table[6] = $A1)
         * lasts, hold the enemy-freeze flag (zaa=1) so L925B runs boss-mode and
         * freezes every enemy.  A per-object $0620,x sub-timer drains one energy
         * unit every $0F frames; when depleted, deactivate the particle and
         * clear the freeze.  The particle pins to screen centre (X = $80 +
         * scroll). */
        if (--frame->obj_xvel_lo_0620[slot] == 0u) {
            frame->obj_xvel_lo_0620[slot] = 0x0Fu;
            if (--frame->z9b_energy_table[6] == 0u) {
                frame->obj_flags_0420[slot] >>= 1u;   /* deactivate */
                if (nmi != NULL) { nmi->zaa = 0u; }   /* clear freeze */
                frame->z50_dispatch_hi = 1u;
                break;
            }
        }
        /* E172: hold the freeze and pin the particle to screen centre. */
        if (nmi != NULL) { nmi->zaa = 1u; }
        frame->z50_dispatch_hi = 0u;
        frame->z4f_dispatch_lo = 0u;
        frame->obj_y_hi_04a0[slot] = 0x80u;
        {
            uint16_t sx = (uint16_t)0x80u + frame->z1f_scroll_x_lo;
            frame->obj_x_hi_0460[slot]   = (uint8_t)sx;
            frame->obj_x_page_0440[slot] =
                (uint8_t)(frame->obj_x_page_0440[0] + (uint8_t)(sx >> 8u));
        }
        break;
    }

    default:
        /* Movement baseline for not-yet-specialised projectile types
         * ($33,$38,$39,$3A,$3B): integrate velocity + off-screen cull.
         * Weapon templates carry the right velocity/gravity flags, so straight
         * shots travel correctly. */
        (void)mm2_object_step_leeef(frame, slot);
        break;
    }
}

/* LDCD0 ($DCD0): per-frame object dispatch loop.
 * For each active slot 15 down to 2:
 *   compute screen X: $06E0,x = $0460,x - $1F
 *   if bit1 of $0420,x → complex_fn (LDCF1, still a stub)
 *   else               → mm2_object_step_leeef
 * ROM: ldx #$0F; LDCD2: stx $2B; lda $0420,x; bpl LDCE9; and #$02; bne LDCF1;
 *      sec/lda $0460,x/sbc $1F/sta $06E0,x/jsr LEEEF; LDCE9: ldx $2B/dex/cpx #$01/bne. */
void mm2_object_screen_x_ldcd0(
    MM2FrameState *state,
    MM2ObjectComplexFn complex_fn,
    void *user
) {
    uint8_t x;

    if (state == NULL) {
        return;
    }

    /* LDCD0 processes the primary object set A (ROM X=0..15). Mark it so the
     * shared step/cull routines clear the set-A active byte (obj_flags_0420). */
    state->obj_dispatch_secondary = 0u;

    for (x = 15u; x > 1u; x--) {
        uint8_t flags = state->obj_flags_0420[x];

        /* bpl LDCE9: bit7 clear → slot inactive */
        if ((flags & 0x80u) == 0u) {
            continue;
        }

        /* Lag accounting: charge this primary object's AI-dispatch cost. */
        mm2_lag_cyc_charge(mm2_ai_cyc(state->obj_type_0400[x],
                                      state->obj_state_04e0[x]));

        /* Compute screen X: sec/lda $0460,x/sbc $1F/sta $06E0,x */
        state->obj_screen_x_06e0[x] = (uint8_t)(state->obj_x_hi_0460[x] - state->z1f_scroll_x_lo);

        if ((flags & 0x02u) != 0u) {
            /* LDCF1: complex dispatch (stub) */
            if (complex_fn != NULL) {
                complex_fn(user, x);
            }
        } else {
            /* jsr LEEEF: inline physics step */
            (void)mm2_object_step_leeef(state, x);
        }
    }
}

/* Hardcore mode: run the enemy dispatch extra times on a fraction of frames.
 *
 * Two INDEPENDENT Bresenham accumulators over 100, so each percentage is
 * literally "percent faster" and neither drifts:
 *   hc_speed_pct  the world, minus Quick Man's beams   (hc_pass_filter = 1)
 *   hc_beam_pct   those beams alone                    (hc_pass_filter = 2)
 *
 * They are separate passes rather than one pass with a flag because gating the
 * beams off the world's wrap would silently drop a beam step on every frame the
 * two counters did not coincide -- at 40/5 they rarely do.
 *
 * Called AFTER the frame's normal L925B and BEFORE LCC77, so the sprite draw
 * sees final positions and each extra step still runs its own contact checks.
 * hc_speed_pct == 0 (a zeroed MM2FrameState) is a no-op -- the ROM path. */
static void mm2_hardcore_extra_world_step(MM2FrameState *frame,
                                          MM2ResetNmiState *nmi,
                                          const MM2GameFrameCallbacks *cbs)
{
    if (frame->hc_speed_pct == 0u) {
        return;
    }

    frame->hc_accum = (uint8_t)(frame->hc_accum + frame->hc_speed_pct);
    if (frame->hc_accum >= 100u) {
        frame->hc_accum = (uint8_t)(frame->hc_accum - 100u);
        frame->hc_extra_steps++;
        frame->hc_pass_filter = 1u;                  /* world, minus beams */
        mm2_object_update_l925b(frame, nmi, cbs);
        frame->hc_pass_filter = 0u;
    }

    if (frame->hc_beam_pct != 0u) {
        frame->hc_beam_accum =
            (uint8_t)(frame->hc_beam_accum + frame->hc_beam_pct);
        if (frame->hc_beam_accum >= 100u) {
            frame->hc_beam_accum = (uint8_t)(frame->hc_beam_accum - 100u);
            frame->hc_beam_steps++;
            frame->hc_pass_filter = 2u;              /* beams only */
            mm2_object_update_l925b(frame, nmi, cbs);
            frame->hc_pass_filter = 0u;
        }
    }
}

/* LC352 ($C352): one game frame — object dispatch, scroll, stage, sprite draw,
 * frame-rate pacing, and NMI sync.
 * ROM sequence (asm/fixed_bank_labeled.s:LC352, line 507):
 *   lda #$0E / jsr Home_Bankswitch   -- switch to fixed bank
 *   lda #$00 / sta $0680             -- clear sprite draw list head
 *   lda #$01 / sta $4B               -- set frame flag
 *   jsr LDCD0                        -- object screen X dispatch (lifted)
 *   jsr LD658                        -- scroll/viewport update (stub)
 *   jsr LC5A9                        -- stage-death/transition handler (stub)
 *   jsr L925B                        -- bankswitched object update (stub)
 *   LC36C: jsr LCC77                 -- sprite/object draw (stub)
 *   lda $FB / beq LC382              -- frame-pacing: skip if $FB==0
 *   inc $FC / cmp $FC / beq LC37B / bcs LC382  -- pacing logic
 *   LC37B: jsr LC0D7 / lda #$00 / sta $FC       -- extra NMI wait + reset
 *   LC382: jsr LC07F / rts           -- normal frame sync
 *
 * Frame-pacing: every ($FB) frames the accumulator ($FC) catches the reference
 * and an extra NMI wait (LC0D7, PPU enable) is inserted before the normal sync. */
void mm2_game_frame_lc352(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t fb;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* lda #$0E / jsr Home_Bankswitch */
    if (nmi_io != NULL && nmi_io->bankswitch != NULL) {
        nmi_io->bankswitch(nmi_io->user, 0x0Eu);
    }

    /* lda #$00 / sta $0680: clear sprite draw list head */
    frame->obj_draw_0680[0] = 0u;

    /* lda #$01 / sta $4B */
    frame->z4b_blink_ctr = 1u;

    /* jsr LDCD0 */
    mm2_object_screen_x_ldcd0(frame, mm2_weapon_proj_dispatch_ldcf1,
                              &(MM2ProjDispatchCtx){ frame, nmi });

    /* jsr LD658: scroll/viewport update (stub) */
    if (cbs != NULL && cbs->scroll_update_ld658 != NULL) {
        cbs->scroll_update_ld658(frame, nmi, cbs->user);
    }

    /* jsr LC5A9: stage-death/transition handler (lifted) */
    mm2_stage_handler_lc5a9(frame, nmi, nmi_io, cbs);

    /* jsr L925B: bankswitched object-type dispatcher (lifted) */
    mm2_object_update_l925b(frame, nmi, cbs);
    mm2_hardcore_extra_world_step(frame, nmi, cbs);   /* no-op unless Hardcore */
    mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

    /* Frame-pacing logic (ROM: $FB=reference, $FC=accumulator):
     *   lda $FB / beq LC382          -- if $FB==0, skip pacing
     *   inc $FC / cmp $FC            -- $FC++; A=$FB vs M=$FC
     *   beq LC37B / bcs LC382        -- $FB==$FC or $FB<$FC → extra wait;
     *                                   $FB>$FC → skip (still accumulating)
     *   LC37B: jsr LC0D7 / sta $00 → $FC */
    fb = frame->zfb_pace;
    if (fb != 0u) {
        frame->zfc_pace++;
        if (fb <= frame->zfc_pace) {
            /* exact match or overshoot: insert extra PPU-enable NMI wait */
            mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
            frame->zfc_pace = 0u;
        }
        /* fb > zfc_pace: still accumulating, no extra wait */
    }

    /* LC382: jsr LC07F */
    mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
}

/* LC819 ($C819): stage-load frame loop — runs until $B1 >= $02.
 * ROM sequence (asm/fixed_bank_labeled.s:LC819, line 1153):
 *   LC819: lda #$00 / sta $23 / sta $27  -- zero joy1 and new-press edges
 *          jsr L84EE                      -- bankswitched per-loop init (stub)
 *          jsr LDCD0                      -- object dispatch
 *          jsr LD658                      -- scroll update
 *          jsr LC5A9                      -- stage handler
 *          jsr L925B                      -- object update
 *          jsr LCC77                      -- sprite draw
 *          [same frame-pacing as LC352]
 *          jsr LC07F
 *          lda $B1 / cmp #$02 / bcc LC819 -- loop while $B1 < $02
 *          rts
 *
 * Joy inputs are cleared each iteration ($23/$27=0) so they cannot accumulate
 * during the loading loop. The loop exits when zb1_stage advances to 2+. */
void mm2_game_frame_loop_lc819(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t fb;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    do {
        /* REBUILD THE HITBOX CANDIDATE LIST each iteration while the
         * gauntlet is playing in this loop.
         *
         * Nothing rebuilds it here -- the LCB8C calls live in the other two
         * loops -- and the ROM does not care, because it only ever passes
         * through this loop on its way OUT of a cleared stage.  The gauntlet
         * keeps playing in it, so the list goes stale: measured after a real
         * Boobeam death it held seven entries whose flags were $00, which
         * LCB8C's own bit-7-and-4 rule would never have included, against the
         * ROM's zero entries for that room.
         *
         * Stale entries are not inert.  s_lcba2_collision returns a matching
         * candidate's obj_size_04f0 as the collision class without consulting
         * the level geometry, so one stale entry is enough to answer every
         * probe in the room -- which is exactly how the exit door erased the
         * floor. */
        if (frame->ga_boss_override != 0u) {
            mm2_hitbox_build_lcb8c(frame);
        }

        frame->dbg_loop_tag = 2u;   /* LC819 */

        /* START OPENS THE WEAPON MENU IN A GAUNTLET ARENA.
         *
         * The ROM's two Start handlers both live in the STAGE loops (L8178 and
         * L822D).  A Wily boss room runs here instead, so in the ROM there is
         * simply no way to be parked in one -- it enters, the fight happens,
         * the stage ends.  The gauntlet parks the player here for the whole
         * fight and the one after it, which made the menu unreachable in every
         * Wily room, and kept it unreachable into a chained second fight.
         *
         * That is not cosmetic: weapon energy fills the EQUIPPED weapon, so
         * with no way to switch, Boobeam Trap (needs Crash Bomber) and the
         * Alien (needs Bubble Lead) cannot be completed at all.
         *
         * The bank is the (zone&7) one the menu's exit box-erase reads, which
         * is the same bank the collision probes already carry on the frame. */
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
                fprintf(stderr, "gauntlet: START in LC819 -> menu%s\n",
                        (bsy != 0u) ? " REFUSED (primary slot busy)" : "");
            }
            mm2_boss_trigger_lc573(frame, nmi, nmi_io, cbs,
                                   frame->collision_bank_16k,
                                   frame->collision_bank_len);
        }

        /* A custom arena's pins belong in EVERY loop that runs its frames.
         * Pinning only in LC808 left surplus blocks spawning and flying in the
         * frames this loop drives -- they showed up carrying fresh $80 flags,
         * which is how it was caught. */
        if (frame->ga_intro_kind != 0u) {
            mm2_gauntlet_custom_intro(frame, nmi);
            mm2_ga_dragon_log(frame, nmi, NULL, 0u);
        }
        if (frame->ga_exit_probe_on != 0u &&
            frame->ga_trace_frames < mm2_ga_trace_limit()) {
            const char *tp = getenv("MM2_GA_TRACE");
            if (tp != NULL && tp[0] != '\0') {
                FILE *tf2 = mm2_ga_trace_file();
                if (tf2 != NULL) {
                    char drops[96]; int dn = 0; uint8_t ds;
                    drops[0] = '\0';
                    for (ds = 0u; ds < 16u; ds++) {
                        uint8_t ty = frame->obj_2_type_0410[ds];
                        if (ty >= 0x75u && ty <= 0x7Du) {
                            dn += snprintf(drops + dn, sizeof(drops) - (size_t)dn,
                                           " [s%u t%02X f%02X sz%02X x%02X y%02X]",
                                           ds, ty, frame->obj_hp_0430[ds],
                                           frame->obj_size_04f0[ds],
                                           frame->obj_2_x_hi_0470[ds],
                                           frame->obj_2_y_hi_04b0[ds]);
                            if (dn >= (int)sizeof(drops) - 24) { break; }
                        }
                    }
                    fprintf(tf2, "f%-3u LC819 z2c=%02X zaa=%02X NMIjoy=%02X "
                                 "px=%02X py=%02X zb1=%02X latch=%02X%s\n",
                            frame->ga_trace_frames,
                            frame->z2c_stage_clear, nmi->zaa,
                            nmi->zjoy1_pressed, frame->obj_x_hi_0460[0],
                            frame->obj_y_hi_04a0[0], nmi->zb1_stage,
                            frame->zad_pickup_latch, drops);
                    {
                        /* Same second line the LC808 trace prints.  `ground` is
                         * the GAME'S OWN wall probe under the player at +8/+$10/
                         * +$18 (bits 0/1/2); standing on the arena floor reads
                         * 6.  Falling with ground non-zero means his collision
                         * is being SKIPPED, not that the floor is missing --
                         * and those are different bugs. */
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
                        fprintf(tf2, "     b0=%02X zone=%02X z38=%02X z4c=%02X "
                                     "z4d=%02X cam=%02X:%02X ppg=%02X "
                                     "flags0=%02X cbank=%s ground=%u "
                                     "F9=%02X yv=%02X:%02X z37=%02X "
                                     "z32=%02X z33=%02X z00=%02X z35=%02X "
                                     "xv=%02X:%02X xpg=%02X xlo=%02X\n",
                                frame->zb0_room_index, frame->z2a_zone,
                                frame->z38_stage_variant, frame->z4c_tile_down,
                                frame->z4d_tile_up, frame->z20_scroll_x_hi,
                                frame->z1f_scroll_x_lo, frame->obj_x_page_0440[0],
                                frame->obj_flags_0420[0],
                                (frame->collision_bank_16k != NULL) ? "y" : "NULL",
                                (unsigned)(((g1 != 0u) ? 1u : 0u) |
                                           ((g2 != 0u) ? 2u : 0u) |
                                           ((g3 != 0u) ? 4u : 0u)),
                                /* $F9 is the HIGH BYTE of the player's 24-bit Y
                                 * ($F9:$04A0:$04C0) in L8B83, as well as
                                 * LE55A's blink gate.  The landing probe passes
                                 * it as the collision Y page, so a nonzero $F9
                                 * makes the floor check read a different
                                 * vertical room -- and find nothing. */
                                frame->zf9_player_blink,
                                frame->obj_yvel_hi_0640[0],
                                frame->obj_yvel_lo_0660[0],
                                frame->z37_boss_dir,
                                /* The player's OWN floor probe results: L8C6A
                                 * stores the two foot probes in $32/$33 and
                                 * lands only on (z32|z33) & 1.  A tile class
                                 * with bit0 clear reads "solid" to a crude
                                 * probe and is not a floor to the player. */
                                frame->z32_col0, frame->z33_col1,
                                frame->z00_col_result, frame->z35_hit_flag,
                                /* A residual X velocity on slot 0 would drive
                                 * him with no input at all; 16px a frame is
                                 * xvel_hi $10. */
                                frame->obj_xvel_hi_0600[0],
                                frame->obj_xvel_lo_0620[0],
                                frame->obj_x_page_0440[0],
                                frame->obj_x_lo_0480[0]);
                        {
                            /* The whole column at the player's OWN x and page,
                             * y = 0..$F8 step 8.  The room map probes with the
                             * camera page and a grid x; this probes exactly what
                             * he stands on.  The two disagreed inside one cell,
                             * and identical arguments are the only way to tell
                             * a wrong lookup from a wrong room. */
                            char strip[34];
                            unsigned k;
                            for (k = 0u; k < 32u; k++) {
                                uint8_t yy = (uint8_t)(k * 8u);
                                strip[k] = (mm2_wall_collision_lcbc3(
                                                frame,
                                                frame->obj_x_hi_0460[0],
                                                frame->obj_x_page_0440[0],
                                                yy, 0u,
                                                frame->collision_bank_16k) != 0u)
                                             ? '#' : '.';
                            }
                            strip[32] = '\0';
                            fprintf(tf2, "     col@px: %s\n", strip);
                            /* LCB8C's hitbox candidates, and the size each one
                             * contributes.  s_lcba2_collision returns a
                             * MATCHING candidate's obj_size_04f0 AS THE
                             * COLLISION CLASS and never consults the level
                             * geometry, so a candidate with size 0 over the
                             * player's feet erases the floor. */
                            fprintf(tf2, "     hitbox n=%u:", frame->z55_hitbox_count);
                            for (k = 0u; k < frame->z55_hitbox_count && k < 16u; k++) {
                                uint8_t sl = frame->z56_hitbox_table[k];
                                fprintf(tf2, " s%u(t%02X f%02X sz%02X m%02X/%02X"
                                             " y%02X/%02X)",
                                        sl, frame->obj_2_type_0410[sl],
                                        frame->obj_hp_0430[sl],
                                        frame->obj_size_04f0[sl],
                                        frame->obj_hitbox_mask_0610[sl],
                                        frame->obj_hitbox_x_cmp_0650[sl],
                                        frame->obj_hitbox_x_ref_0630[sl],
                                        frame->obj_hitbox_y_cmp_0670[sl]);
                            }
                            fprintf(tf2, "\n");
                        }
                    }
                    /* MM2_GA_ROOMMAP with a trace: the WHOLE room as the game
                     * sees it, at entry and again mid-fall.  Diffing those two
                     * says which part of the arena's collision stopped
                     * existing -- a per-frame probe under the player can only
                     * say that something did. */
                    if (frame->ga_trace_frames == 0u ||
                        frame->ga_trace_frames == 30u ||
                        frame->ga_trace_frames == 90u) {
                        mm2_ga_room_map(frame);
                    }
                    fflush(tf2);
                }
            }
            frame->ga_trace_frames++;
        }
        /* lda #$00 / sta $23 / sta $27: clear joy1 current and new-press edges.
         *
         * SKIPPED once the gauntlet has taken a boss-room exit over -- the same
         * reason as in LC808, and THIS is the loop a real boss death actually
         * lands in.  A trace from real play (MM2_GA_TRACE) showed all 240
         * post-death frames tagged LC819 with NMIjoy=00, while my forced-exit
         * harness had been sitting in LC808 the whole time: I fixed the clear in
         * the loop I could reproduce instead of the loop the game uses.
         *
         * The loop clears the joypad and calls L84EE immediately, so the
         * player's state machine mirrors the CLEARED value; the port's
         * collapsed NMI only refills it at the end of the iteration.  Normally
         * harmless, because the ROM leaves this loop promptly -- but the
         * gauntlet keeps the player here indefinitely after the boss dies.
         * Gated on ga_exit_placed, so every ROM path keeps its exact ordering.          *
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
            /* Apply pending item pickups, which THIS LOOP OTHERWISE NEVER DOES.
             *
             * LE55A latches the touched object's type in $AD and L82D5 applies
             * it on a later pass -- but L82D5 is called from the STAGE loop,
             * not from LC819.  The ROM never needs it here because it leaves
             * LC819 promptly; the gauntlet parks the player in it after a boss
             * dies, so contact did nothing: the latch was set and never
             * consumed.  That is why neither the drops nor the warp door
             * worked, the door being pickup type $7D itself.
             *
             * The evidence was already in an earlier trace and I misread it --
             * "latch=76" persisting for 60+ frames is not a collected pickup,
             * it is one that was never applied.
             *
             * Placed where the stage loop puts it: at the top of the frame,
             * applying what LE55A latched last frame. */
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

        /* jsr L84EE: bankswitched per-loop stage-load init (lifted) */
        mm2_stage_init_l84ee(frame, nmi, cbs);
        if (getenv("MM2_GA_JOYPROBE") != NULL) {
            static unsigned na;
            if (na++ < 8u) {
                fprintf(stderr, "  LC819 f%u: z2c=%02X z23=%02X px=%02X\n",
                        na, frame->z2c_stage_clear, frame->z23_joy1,
                        frame->obj_x_hi_0460[0]);
            }
        }

        /* jsr LDCD0 */
        mm2_object_screen_x_ldcd0(frame, mm2_weapon_proj_dispatch_ldcf1,
                                  &(MM2ProjDispatchCtx){ frame, nmi });

        /* jsr LD658 */
        if (cbs != NULL && cbs->scroll_update_ld658 != NULL) {
            cbs->scroll_update_ld658(frame, nmi, cbs->user);
        }

        /* jsr LC5A9 */
        mm2_stage_handler_lc5a9(frame, nmi, nmi_io, cbs);

        /* jsr L925B (lifted) */
        mm2_object_update_l925b(frame, nmi, cbs);
        mm2_hardcore_extra_world_step(frame, nmi, cbs);   /* no-op unless Hardcore */

        /* jsr LCC77 (lifted) */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

        /* Frame pacing (identical to LC352) */
        fb = frame->zfb_pace;
        if (fb != 0u) {
            frame->zfc_pace++;
            if (fb <= frame->zfc_pace) {
                mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
                frame->zfc_pace = 0u;
            }
        }

        /* jsr LC07F */
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

        /* lda $B1 / cmp #$02 / bcc LC819 */
    } while (nmi->zb1_stage < 2u);
}

/* ── BOSS GAUNTLET: the exit door, where it is and drawn there (§12) ──────
 * Port-only (ga_boss_override != 0); the stock game never reaches these. */

/* The y a door stands at over the floor under column x: the lowest solid run
 * in that column (the game's own collision probe, the port-added floor
 * included), its top cell, $15 above it -- Wily 5's refight door at $AB over
 * its floor at $C0.  `fallback` when the column has no floor. */
static int mm2_ga_floor_class(uint8_t c)
{
    /* LCBC3's classes a foot stands on: 1 solid, 2 wall, 5/6 conveyor and
     * moving platform, 7 ice (not 0 air, 3 the pit / spikes, 4 a ladder). */
    return c == 1u || c == 2u || c == 5u || c == 6u || c == 7u;
}

uint8_t mm2_ga_door_floor_y(const MM2FrameState *frame, uint8_t x, uint8_t fallback)
{
    /* Every floor top in the column (a floor cell with air above it), the
     * one nearest the rooms' usual floor ($C0) taken: the floor a door on the
     * far side of the room stands on, not a ledge over it (Boobeam's) nor
     * what lies under a floor (Heat Man's lava insets). */
    uint8_t y, prev, best = 0u;
    int bestd = 0x100;
    if (frame == NULL || frame->collision_bank_16k == NULL) { return fallback; }
    prev = (uint8_t)mm2_ga_floor_class(mm2_wall_collision_lcbc3(frame, x, frame->z20_scroll_x_hi,
                                       0x20u, 0u, frame->collision_bank_16k));
    for (y = 0x30u; y <= 0xE0u; y = (uint8_t)(y + 0x10u)) {
        uint8_t cur = (uint8_t)mm2_ga_floor_class(mm2_wall_collision_lcbc3(frame, x,
                                    frame->z20_scroll_x_hi, y, 0u, frame->collision_bank_16k));
        if (cur && !prev) {
            int d = (y > 0xC0u) ? (int)y - 0xC0 : 0xC0 - (int)y;
            if (d <= bestd) { bestd = d; best = y; }
        }
        prev = cur;
    }
    return (best != 0u) ? (uint8_t)(best - 0x15u) : fallback;
}

/* The exit door of an MM2 gauntlet room, while it is out: the Wily rooms'
 * takeover's (ga_door_x/y, the port's contact box) or the $7D LC5A9 put in
 * secondary slot $0F (a Robot Master's room: the ROM's own contact). */
int mm2_ga_exit_pos(const MM2FrameState *frame, uint8_t *x, uint8_t *y)
{
    if (frame == NULL || frame->ga_boss_override == 0u) { return 0; }
    if (frame->ga_exit_placed != 0u && frame->ga_door_x != 0u) {
        *x = frame->ga_door_x; *y = frame->ga_door_y;
        return 1;
    }
    if (frame->ga_exit_placed == 0u && frame->obj_2_type_0410[0x0Fu] == 0x7Du &&
        (frame->obj_hp_0430[0x0Fu] & 0x80u) != 0u) {
        *x = frame->obj_2_x_hi_0470[0x0Fu]; *y = frame->obj_2_y_hi_04b0[0x0Fu];
        return 1;
    }
    return 0;
}

/* Its contact: Mega Man's 16-pixel body over the 16 x 32 beam drawn for it
 * (|dx| < 16, |dy| < 24: the Wily rooms' box, LC819's), so where it is drawn
 * is where it is taken.  A Robot Master's room's $7D is otherwise the ROM's
 * own pickup contact (LE55A), a few pixels wide: Metal Man's conveyor held
 * Mega Man inside the drawn beam and never let him reach it.  Run from the
 * stage loop the room's fight is in (L8171); 1 when the door was taken. */
static int mm2_ga_door_contact(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2GameFrameCallbacks *cbs)
{
    uint8_t ex, ey, px, py, dx, dy;
    if (frame->ga_exit_placed != 0u || !mm2_ga_exit_pos(frame, &ex, &ey)) { return 0; }
    px = frame->obj_x_hi_0460[0];
    py = frame->obj_y_hi_04a0[0];
    dx = (uint8_t)((px > ex) ? (px - ex) : (ex - px));
    dy = (uint8_t)((py > ey) ? (py - ey) : (ey - py));
    if (dx >= 16u || dy >= 24u || frame->z2c_stage_clear < 0x03u) { return 0; }
    frame->obj_hp_0430[0x0Fu] = 0u;                  /* the door, once */
    if (cbs != NULL && cbs->ga_chain_next_arena != NULL) {
        cbs->ga_chain_next_arena(frame, nmi, cbs->user);
    }
    return 1;
}

/* Draw it.  $7D has no look of its own: in Wily 5 the door it stands on is
 * the refight room's background teleporter pad, always at the left, which is
 * why a door placed on the far side was invisible where it was and a pad was
 * drawn where it was not.  So the port draws it, after LCC77's own sprites:
 * MM2's own teleport beam (tile $33 in Mega Man's palette, as his warp-in
 * draws it: the ROM's $33/$40 column), two columns by four rows -- 16 x 32
 * centred on the door's x, standing on the floor its y is $15 above.  Into
 * the host's extra-sprite list (oam_extra, painted behind the 64 hardware
 * sprites), so it never takes a sprite the game drew -- the Mecha Dragon's
 * room fills all 64 -- and Mega Man walks in front of it.  Screen x is the
 * door's x less the camera's fine scroll (each room is one page at its exit). */
#define MM2_GA_DOOR_TILE 0x33u
static void mm2_ga_draw_exit(MM2FrameState *frame)
{
    uint8_t dx, dy, n;
    int sx, bottom;
    if (!mm2_ga_exit_pos(frame, &dx, &dy)) { return; }
    sx = (int)dx - (int)frame->z1f_scroll_x_lo;
    bottom = (int)dy + 0x15;
    if (sx < 8 || sx > 0xF8 || bottom > 0xF0) { return; }
    for (n = 0u; n < 8u && frame->oam_extra_len + 4u <= MM2_OAM_EXTRA_BYTES; ++n) {
        uint8_t *o = &frame->oam_extra[frame->oam_extra_len];
        o[0] = (uint8_t)(bottom - 0x20 + (int)(n >> 1) * 8 - 1);
        o[1] = MM2_GA_DOOR_TILE;
        o[2] = (uint8_t)((n & 1u) ? 0x40u : 0x00u);      /* the right column mirrored */
        o[3] = (uint8_t)(sx - 8 + (int)(n & 1u) * 8);
        frame->oam_extra_len = (uint16_t)(frame->oam_extra_len + 4u);
    }
}

/* LC5A9 ($C5A9): stage-death / transition handler.
 * ROM sequence (asm/fixed_bank_labeled.s:LC5A9, line 827):
 *   lda $B1 / beq LC5F0          -- skip if $B1==0 (stage not active)
 *   lda #$0B / jsr Home_Bankswitch / jsr L8003   -- bankswitched zone update
 *   lda #$0E / jsr Home_Bankswitch
 *   lda $05AA / beq LC5F0        -- skip if no object death flag
 *   lda $2A / cmp #$0C / bne LC5ED  -- branch to transition if zone != $0C
 *   lda $BC / cmp #$FF / beq LC5ED  -- branch to transition if boss alive ($BC==$FF)
 *   -- death path --
 *   ldx #$0F / loop: lsr $0430,x / dex / bpl  -- halve all 16 HP entries
 *   jsr LC289                    -- clear object state (lifted)
 *   lda #$00 / sta $2B           -- clear spawn timer
 *   lda #$7D / ldx #$0F / jsr LF160 -- bankswitched: spawn death projectile
 *   lda #$20 / sta $047F         -- player X hi reset ($0460+$1F)
 *   lda #$AB / sta $04BF         -- player Y hi reset ($04A0+$1F)
 *   bne LC5F0 (A=$AB, always) → rts
 *   LC5ED: jmp LC1F0             -- stage-exit transition (complex loop, stub)
 *   LC5F0: rts */
void mm2_stage_handler_lc5a9(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t x;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* lda $B1 / beq LC5F0 */
    if (nmi->zb1_stage == 0u) {
        return;
    }

    /* lda #$0B / jsr Home_Bankswitch / jsr L8003 / lda #$0E / jsr Home_Bankswitch */
    if (cbs != NULL && cbs->zone_update_l8003 != NULL) {
        cbs->zone_update_l8003(frame, nmi, cbs->user);
    }

    /* lda $05AA / beq LC5F0 */
    if (nmi->z05aa_obj_dead == 0u) {
        return;
    }

    /* lda $2A / cmp #$0C / bne LC5ED */
    /* lda $BC / cmp #$FF / beq LC5ED */
    /* Port (BOSS GAUNTLET only, ga_boss_override != 0): a Robot Master
     * fought in his own stage's boss room (zone 0-7, §12) ends as his
     * refight does -- this branch, the door $7D, no stage clear, no weapon
     * get -- instead of LC1F0.  Zero in the stock game: the ROM's test. */
    if ((frame->z2a_zone != 0x0Cu &&
         !(frame->ga_boss_override != 0u && frame->z2a_zone < 8u)) ||
        frame->zbc_boss_flag == 0xFFu) {
        /* jmp LC1F0: full stage-exit transition (lifted) */
        mm2_stage_transition_lc1f0(frame, nmi, nmi_io, cbs);
        return;
    }

    /* Death path: */

    /* ldx #$0F / loop: lsr $0430,x / dex / bpl: halve all 16 HP entries */
    for (x = 0u; x < 16u; x++) {
        frame->obj_hp_0430[x] = (uint8_t)(frame->obj_hp_0430[x] >> 1);
    }

    /* jsr LC289: clear object state */
    mm2_object_state_clear_lc289(nmi);

    /* lda #$00 / sta $2B */
    frame->z2b_spawn_timer = 0u;

    /* lda #$7D / ldx #$0F / jsr LF160: spawn the boss-gauntlet RETURN door
     * (type $7D) into secondary slot $0F.  On contact LE55A latches $AD=$7D and
     * L82D5 runs the L8423 return warp back to the teleporter room. */
    mm2_spawn_projectile_lf160(frame, nmi, 0x7Du, 0x0Fu, cbs);

    /* Port hook (NOT a lift): the boss is dead and its exit door has just been
     * placed -- the one moment a mode can put a reward in the room while the
     * player is still standing in it.  Boss Gauntlet spawns its drop here so it
     * is a real collectable the player walks into, which is what lets them
     * choose WHICH weapon gets recharged (L82D5's $78/$79 fill the equipped
     * sub-weapon).  Applying the drop numerically at the exit door, as the
     * first cut did, took that choice away. */
    if (cbs != NULL && cbs->ga_boss_defeated != NULL) {
        cbs->ga_boss_defeated(frame, nmi, cbs->user);
    }

    /* lda #$20 / sta $047F ($0470+$0F = secondary slot $0F X-hi).
     * lda #$AB / sta $04BF ($04B0+$0F = secondary slot $0F Y-hi).
     * Position the return door at the arena entry (x=$20, y=$AB); A=$AB (nonzero)
     * so the ROM always branches to rts and never falls to jmp LC1F0. */
    frame->obj_2_x_hi_0470[0x0Fu] = 0x20u;
    frame->obj_2_y_hi_04b0[0x0Fu] = 0xABu;

    /* Port (BOSS GAUNTLET only, ga_boss_override != 0; never in the ROM's
     * Wily 5): the door on the far side of the room FROM THE PLAYER, as the
     * Wily rooms' takeover places it (mm2_gauntlet_take_exit).  The ROM's $20
     * is where the gauntlet beams him in, so a player who had not moved when
     * the boss died stood in the door the moment it existed and was taken to
     * the next fight with the drops never his to choose
     * (docs/BOSS_GAUNTLET_PLAN.md §11).  The arena is the Wily 5 refight
     * room, open from wall to wall: $D8 is its mirror of $28. */
    if (frame->ga_boss_override != 0u) {
        uint8_t dx, dy = 0xABu;
        /* MM2_GA_TEST_POS=<x>: (a test's) the player's x as the boss dies,
         * so the gate checks the door on both sides (the takeover's knob). */
        {
            const char *tp = getenv("MM2_GA_TEST_POS");
            if (tp != NULL && tp[0] != '\0') {
                frame->obj_x_hi_0460[0] = (uint8_t)strtoul(tp, NULL, 16);
            }
        }
        dx = (uint8_t)((frame->obj_x_hi_0460[0] < 0x80u) ? 0xD8u : 0x28u);
        uint8_t sx, sy, hits = 0u;
        frame->obj_2_x_hi_0470[0x0Fu] = dx;
        /* A Robot Master's own room (§12): the rooms' floors are not all
         * Wily 5's ($C0), so the door stands on the floor under its x --
         * the lowest solid run in that column, found through the game's own
         * collision probe -- at the arena's height above it ($AB over $C0).
         * And on the room's page (one screen, z20). */
        if (frame->z2a_zone < 8u) {
            dy = mm2_ga_door_floor_y(frame, dx, 0xABu);
            frame->obj_2_y_hi_04b0[0x0Fu]   = dy;
            frame->obj_2_x_page_0450[0x0Fu] = frame->z20_scroll_x_hi;
        }
        for (sy = 0u; sy < 2u; sy++) {
            for (sx = 0u; sx < 2u; sx++) {
                if (mm2_ga_floor_class(mm2_wall_collision_lcbc3(frame,
                                             (uint8_t)(dx - 8u + sx * 0x0Fu),
                                             frame->z20_scroll_x_hi,
                                             (uint8_t)(dy - 8u + sy * 0x0Fu), 0u,
                                             frame->collision_bank_16k))) {
                    hits++;
                }
            }
        }
        fprintf(stderr, "GA_DOORCHECK: boss=%02X door=%02X,%02X solid_corners=%u %s\n",
                frame->ga_boss_override, dx, dy, hits, (hits == 0u) ? "clear" : "IN A WALL");
    }
}

/* LC1F0 ($C1F0): stage-exit transition loop.
 * ROM sequence (asm/fixed_bank_labeled.s:LC1F0, line 314):
 *   jsr LC289                     -- clear object state, $B1 = $FE
 *   inc $BD                       -- zbd_transition++
 * LC1F5 (loop head):
 *   jsr LC819                     -- inner game-frame loop (until LC819's own exit)
 *   lda $2A / cmp #$08 / bne LC20F
 *   lda $37 / cmp #$03 / bne LC20F
 *   lda #$00 / sta $BD            -- clear transition counter
 *   lda #$01 / sta $2C            -- set stage-clear flag
 *   jmp LC10B                     -- stage-restart entry (stage_restart_lc10b callback)
 * LC20F:
 *   lda $B1 / cmp #$FF / bne LC1F5  -- loop back if $B1 != $FF
 *   lda #$00 / sta $BD            -- clear transition counter
 *   lda #$10 / sta $F7/$2000      -- PPU ctrl: disable NMI (zppu_ctrl = $10)
 *   lda #$06 / sta $F8/$2001      -- PPU mask: disable display (zppu_mask = $06)
 *   lda #$00 / sta $B0            -- clear game-mode register
 *   ldx #$FF / txs                -- reset stack pointer (not modelled in C)
 *   lda #$0E / jsr Home_Bankswitch
 *   ldx $2A / cpx #$08 / bcs LC261
 *   lda LC279,x / ora $9A / sta $9A   -- OR weapon lo bit
 *   lda LC281,x / ora $9B / sta $9B   -- OR weapon hi bit
 *   lda #$0D / jsr Home_Bankswitch / jsr L8012  -- weapon_unlock_l8012 callback
 *   lda #$0E / jsr Home_Bankswitch
 *   lda $9A / cmp #$FF / beq LC25D
 *   jmp L8076                     -- stage_clear_l8076 callback
 * LC25D:
 *   lda #$07 / sta $2A            -- zone = 7
 * LC261:
 *   inc $2A                       -- advance zone
 *   lda $2A / cmp #$0E / bne LC276
 *   lda #$0D / jsr Home_Bankswitch / jsr L800F  -- title_return_l800f callback
 *   lda #$0E / jmp LF2D1          -- game_reset_lf2d1 callback
 * LC276:
 *   jmp L8079                     -- stage_select_l8079 callback
 *
 * Weapon unlock tables (ROM, read-only):
 *   LC279[8] lo: {$01,$02,$04,$08,$10,$20,$40,$80} (bit n for zone n)
 *   LC281[8] hi: {$01,$02,$00,$00,$00,$04,$00,$00}
 */
/* 8 B, from the player's assets (MM2_ETBL_WEAPON_LO_LC279); bound in fl_bind_tables. */
static const uint8_t *k_weapon_lo_lc279;
static const uint8_t k_weapon_hi_lc281[8] = {
    0x01u, 0x02u, 0x00u, 0x00u, 0x00u, 0x04u, 0x00u, 0x00u
};

void mm2_stage_transition_lc1f0(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    void *user;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    user = (cbs != NULL) ? cbs->user : NULL;

    /* jsr LC289: clear object state, set $B1 = $FE */
    mm2_object_state_clear_lc289(nmi);

    /* inc $BD */
    frame->zbd_transition++;

    /* LC1F5: inner loop */
    for (;;) {
        /* jsr LC819: inner game-frame loop */
        mm2_game_frame_loop_lc819(frame, nmi, nmi_io, cbs);

        /* lda $2A / cmp #$08 / bne LC20F */
        if (frame->z2a_zone == 0x08u) {
            /* lda $37 / cmp #$03 / bne LC20F.  $37 is the shared scroll/exit
             * direction byte (frame->z37_boss_dir); value 3 = the boss-defeat
             * exit that flags "all Wily bosses cleared" on zone $08. */
            if (frame->z37_boss_dir == 0x03u) {
                /* All-bosses path: lda #$00 / sta $BD / lda #$01 / sta $2C / jmp LC10B */
                frame->zbd_transition = 0u;
                frame->z2c_stage_clear = 0x01u;
                mm2_stage_restart_lc10b(frame, nmi, nmi_io, cbs);
                return;
            }
        }

        /* LC20F: lda $B1 / cmp #$FF / bne LC1F5 */
        if (nmi->zb1_stage == 0xFFu) {
            break;
        }
    }

    /* $B1 == $FF stage-exit sequence */
    frame->port_bosses_beaten++;              /* port (M9): the Mega Game's stats */

    /* lda #$00 / sta $BD */
    frame->zbd_transition = 0u;

    /* lda #$10 / sta $F7 / sta $2000 */
    nmi->zppu_ctrl = 0x10u;

    /* lda #$06 / sta $F8 / sta $2001 */
    nmi->zppu_mask = 0x06u;

    /* lda #$00 / sta $B0 */
    nmi->zb0_mode = 0u;
    /* $B0 is one ROM byte the C split aliases as zb0_mode and zb0_room_index;
     * the store zeroes both (the trace's room field reads zb0_room_index). */
    frame->zb0_room_index = 0u;

    /* ldx #$FF / txs — stack pointer reset; not modelled in C */

    /* lda #$0E / jsr Home_Bankswitch (already in fixed bank $0E in model) */

    /* Port: an MM1 Wily stage's boss: no weapon, no stage select -- the next
     * Wily stage starts (the host loads it; M8).  Never in a stock run. */
    if (mm2_zone_mm1_stage(frame) != 0u && cbs != NULL && cbs->port_mm1_next_stage != NULL) {
        uint8_t r = cbs->port_mm1_next_stage(frame, nmi, user);
        if (r == 1u) {
            if (cbs->stage_select_l8079 != NULL) { cbs->stage_select_l8079(frame, nmi, user); }
            return;
        }
        if (r == 2u) {       /* MM1 is complete (Wily 4): MM2's ending, as after Wily 6 */
            if (cbs->title_return_l800f != NULL) { cbs->title_return_l800f(frame, nmi, user); }
            if (cbs->game_reset_lf2d1 != NULL) { cbs->game_reset_lf2d1(frame, nmi, user); }
            return;
        }
    }

    /* ldx $2A / cpx #$08 / bcs LC261 */
    if (frame->z2a_zone < 0x08u) {
        /* OR weapon unlock bits from ROM tables */
        frame->z9a_weapon_lo = (uint8_t)(frame->z9a_weapon_lo |
                                         k_weapon_lo_lc279[frame->z2a_zone]);
        /* Port: an MM1 boss standing in for this zone gives his MM1 weapon
         * (id 11 + w, M5); the stage still counts as beaten ($9A), but the
         * zone's MM2 weapon and item are not won (port_mm1_cleared masks
         * the $9A bit where it means ownership). */
        {
            uint8_t w = mm1_stage_boss_weapon(frame, frame->z2a_zone);
            if (w != 0u) {
                frame->port_wpn_owned = (uint8_t)(frame->port_wpn_owned | (1u << (w - 1u)));
                frame->port_wpn_energy[w - 1u] = 0x1Cu;
                frame->port_mm1_cleared = (uint8_t)(frame->port_mm1_cleared |
                                                    k_weapon_lo_lc279[frame->z2a_zone]);
            } else {
                frame->z9b_weapon_hi = (uint8_t)(frame->z9b_weapon_hi |
                                                 k_weapon_hi_lc281[frame->z2a_zone]);
            }
        }

        /* lda #$0D / jsr Home_Bankswitch / jsr L8012 (weapon unlock/save) */
        if (cbs != NULL && cbs->weapon_unlock_l8012 != NULL) {
            cbs->weapon_unlock_l8012(frame, nmi, user);
        }

        /* lda $9A / cmp #$FF / beq LC25D */
        if (frame->z9a_weapon_lo != 0xFFu) {
            /* jmp L8076: stage-clear summary */
            if (cbs != NULL && cbs->stage_clear_l8076 != NULL) {
                cbs->stage_clear_l8076(frame, nmi, user);
            }
            return;
        }
        /* LC25D: lda #$07 / sta $2A — all weapon bits unlocked */
        frame->z2a_zone = 0x07u;
    }

    /* LC261: inc $2A / lda $2A / cmp #$0E / bne LC276 */
    frame->z2a_zone++;
    if (frame->z2a_zone == 0x0Eu) {
        /* lda #$0D / jsr Home_Bankswitch / jsr L800F / lda #$0E / jmp LF2D1 */
        if (cbs != NULL && cbs->title_return_l800f != NULL) {
            cbs->title_return_l800f(frame, nmi, user);
        }
        if (cbs != NULL && cbs->game_reset_lf2d1 != NULL) {
            cbs->game_reset_lf2d1(frame, nmi, user);
        }
        return;
    }

    /* LC276: jmp L8079 — next stage select */
    if (cbs != NULL && cbs->stage_select_l8079 != NULL) {
        cbs->stage_select_l8079(frame, nmi, user);
    }
}

/* LC386 ($C386): clear all 32 sprite draw-table bytes, then run the draw/pacing/sync
 * back-half of LC352 (LC36C onward: LCC77 → pacing → LC07F).
 * ROM sequence (asm/fixed_bank_labeled.s:LC386, line 530):
 *   ldx #$1F / lda #$00
 *   LC38A: sta $0680,x / dex / bpl LC38A  -- zero $0680[31..0]
 *   jmp LC36C                             -- re-enter game loop at sprite-draw point
 * LC36C is lifted as mm2_sprite_draw_pacing_lc36c(). */
void mm2_draw_clear_lc386(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t x;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* ldx #$1F / lda #$00 / loop: sta $0680,x / dex / bpl */
    for (x = 0u; x < 32u; x++) {
        frame->obj_draw_0680[x] = 0u;
    }

    mm2_sprite_draw_pacing_lc36c(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * LC36C — sprite draw + pacing + frame sync back-half of LC352
 * ---------------------------------------------------------------------------
 */
void mm2_sprite_draw_pacing_lc36c(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t fb;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* jsr LCC77 (lifted) */
    mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

    /* Frame-pacing (same logic as LC352) */
    fb = frame->zfb_pace;
    if (fb != 0u) {
        frame->zfc_pace++;
        if (fb <= frame->zfc_pace) {
            mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
            frame->zfc_pace = 0u;
        }
    }

    /* jsr LC07F */
    mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
}

/* ---------------------------------------------------------------------------
 * LCC41 ($C41) — fixed-bank epilogue: bankswitch back to $0E and return.
 * ROM: lda #$0E / jsr Home_Bankswitch / rts
 * In C, the fixed-bank context is always active; this is a no-op.
 * ---------------------------------------------------------------------------
 */
void mm2_fixed_bank_return_lcc41(void) {
    /* ROM: lda #$0E / jsr Home_Bankswitch / rts — no C side-effect */
}

/* ---------------------------------------------------------------------------
 * LCC6C ($CC6C) — clear OAM shadow buffer to $F8 (hides all sprites).
 * ROM: lda #$F8 / ldx #$00 / LCC70: sta $0200,x / inx / bne LCC70 / rts
 * ---------------------------------------------------------------------------
 */
void mm2_oam_clear_lcc6c(MM2FrameState *frame) {
    uint16_t i;
    if (frame == NULL) {
        return;
    }
    /* LCC70: 256× sta $0200,x / inx / bne (~10 cyc each). */
    mm2_lag_cyc_charge(2560u);
    for (i = 0u; i < 256u; i++) {
        frame->oam_0200[(uint8_t)i] = 0xF8u;
    }
    /* Host-only: the spill buffer is rebuilt from scratch each frame, so only
     * its lengths need clearing -- the renderer reads oam_extra_len entries and
     * never looks past them.  spr_spill is latched off here too: it is set
     * mid-emit when the budget is crossed and must not survive the frame. */
    frame->oam_extra_len = 0u;
    frame->spr_spill     = 0u;
}

/* ---------------------------------------------------------------------------
 * LCCE5 ($CCE5) — zone-1 (Flash Man) Y-flip fixup.
 * ROM: lda $2A / cmp #$01 / bne LCCFF / ldx $0D
 *      LCCED: cpx $0C / beq LCCFF / lda $0202,x / ora #$20 / sta $0202,x
 *             inx / inx / inx / inx / bne LCCED
 * LCCFF: lda #$0E / jsr Home_Bankswitch / rts
 * Sets vertical-flip attribute bit for every sprite OAM entry in the range
 * [z0d_sprite_hi, z0c_sprite_lo) stepping by 4 (one OAM slot per step).
 * ---------------------------------------------------------------------------
 */
void mm2_zone1_yflip_lcce5(MM2FrameState *frame) {
    if (frame == NULL) {
        return;
    }
    if (frame->z2a_zone == 1u) {
        uint8_t x = frame->z0d_sprite_hi;
        while (x != frame->z0c_sprite_lo) {
            frame->oam_0200[x + 2u] |= 0x20u;
            x = (uint8_t)(x + 4u);
            if (x == 0u) break;  /* wrapped past 255: safety guard */
        }
    }
}

/* ---------------------------------------------------------------------------
 * LCC77 — sprite/OAM draw routine
 * Embedded ROM tables (fixed bank, CPU addresses LF900–FFFF)
 * ---------------------------------------------------------------------------
 */

/* 256 B, from the player's assets (MM2_ETBL_ANIM_LO_LF900); bound in fl_bind_tables. */
static const uint8_t *k_anim_lo_lf900;

/* 256 B, from the player's assets (MM2_ETBL_ANIM_HI_LFA00); bound in fl_bind_tables. */
static const uint8_t *k_anim_hi_lfa00;

/* 256 B, from the player's assets (MM2_ETBL_ANIM_LO_LF980); bound in fl_bind_tables. */
static const uint8_t *k_anim_lo_lf980;

/* 256 B, from the player's assets (MM2_ETBL_ANIM_HI_LFA80); bound in fl_bind_tables. */
static const uint8_t *k_anim_hi_lfa80;

/* 1280 B, from the player's assets (MM2_ETBL_ANIM_DATA_FB00); bound in fl_bind_tables. */
static const uint8_t *k_anim_data_fb00;

/* ---------------------------------------------------------------------------
 * Bug C option-A prototype: set-A / set-B slot accessors for the LCC77
 * sprite-draw loop.  ROM $0400-$06FF is one contiguous interleave: `$0400,x`
 * and `$0420,x` with x=0..15 hit set A (primary named arrays); with x=16..31
 * they land on the set-B $0410 (type) and $0430 (flags) fields, modeled here
 * as obj_2_type_0410[] / obj_hp_0430[] (bit7 = set-B active flag, per
 * mm2_object_update_l925b's remap). These accessors give a single 0..31 slot
 * index the ROM-correct field, replacing the OOB reads past obj_*_0400[16].
 * ---------------------------------------------------------------------------
 */
static uint8_t lcc77_slot_active_flags(const MM2FrameState *frame, uint8_t slot)
{
    return (slot < 16u) ? frame->obj_flags_0420[slot]
                        : frame->obj_hp_0430[slot - 16u];
}

static uint8_t lcc77_slot_type(const MM2FrameState *frame, uint8_t slot)
{
    return (slot < 16u) ? frame->obj_type_0400[slot]
                        : frame->obj_2_type_0410[slot - 16u];
}

static uint8_t lcc77_slot_flags_lsr(MM2FrameState *frame, uint8_t slot)
{
    uint8_t carry;
    if (slot < 16u) {
        carry = (uint8_t)(frame->obj_flags_0420[slot] & 1u);
        frame->obj_flags_0420[slot] =
            (uint8_t)(frame->obj_flags_0420[slot] >> 1);
    } else {
        carry = (uint8_t)(frame->obj_hp_0430[slot - 16u] & 1u);
        frame->obj_hp_0430[slot - 16u] =
            (uint8_t)(frame->obj_hp_0430[slot - 16u] >> 1);
    }
    return carry;   /* ROM `lsr $0420,x` carry-out (old bit0) — see lcc77_anim_tick */
}

/* Set-A/set-B position + palette accessors for the LCE69 metasprite emit.
 * ROM `$0460,x`/`$04A0,x`/`$0100,x` with x=16..31 land on the set-B object
 * fields ($0470/$04B0/$0110), modeled here as the obj_2_* arrays. */
static uint8_t lcc77_slot_x_hi(const MM2FrameState *frame, uint8_t slot)
{
    return (slot < 16u) ? frame->obj_x_hi_0460[slot]
                        : frame->obj_2_x_hi_0470[slot - 16u];
}

static uint8_t lcc77_slot_y_hi(const MM2FrameState *frame, uint8_t slot)
{
    return (slot < 16u) ? frame->obj_y_hi_04a0[slot]
                        : frame->obj_2_y_hi_04b0[slot - 16u];
}

static uint8_t lcc77_slot_palette(const MM2FrameState *frame, uint8_t slot)
{
    return (slot < 16u) ? frame->obj_0100[slot]
                        : frame->obj_link_0110[slot - 16u];
}

/* ---------------------------------------------------------------------------
 * LCC77 static helper: lcc77_anim_tick (LCDE7 forward / LCEF9 reverse)
 * Advances animation counters for slot. Returns shape_y (0 = inactive/done).
 * lo_tbl/hi_tbl = LF900/LFA00 (forward) or LF980/LFA80 (reverse).
 * ---------------------------------------------------------------------------
 */
static uint8_t lcc77_anim_tick(MM2FrameState *frame, uint8_t slot,
                                const uint8_t *lo_tbl, const uint8_t *hi_tbl,
                                uint8_t *deact_stop)
{
    uint8_t type, old_seq, shape;
    uint16_t anim_addr;
    const uint8_t *anim;

    if (deact_stop) { *deact_stop = 0u; }

    /* bit7 of $0420,x = slot active flag (set-B slots 16..31 → $0430) */
    if (!(lcc77_slot_active_flags(frame, slot) & 0x80u)) {
        return 0u;   /* ROM: clc rts — inactive slot, carry clear (no scan-stop) */
    }

    type = lcc77_slot_type(frame, slot);
    anim_addr = (uint16_t)(((uint16_t)hi_tbl[type] << 8) | lo_tbl[type]);
    anim = &k_anim_data_fb00[anim_addr - 0xFB00u];

    /* Save current seq index before advancing */
    old_seq = frame->obj_anim_06a0[slot];

    /* Advance frame counter ($0680,x) */
    frame->obj_draw_0680[slot]++;
    /* ROM LCDF0: `lda anim[1]; cmp $0680,x; bcs skip` — carry set (skip
     * advance) when fps >= draw, so advance only when fps < draw (strict). */
    if (anim[1] < frame->obj_draw_0680[slot]) {
        /* frames_per_seq exhausted: reset frame, advance seq */
        frame->obj_draw_0680[slot] = 0u;
        frame->obj_anim_06a0[slot]++;
        /* ROM: `lda anim[0]; cmp $06A0,x; bcs skip` — carry set (skip reset)
         * when seqcnt >= anim, so reset only when seqcnt < anim (strict).
         * This lets the seq counter reach seqcnt itself (e.g. 4) for one
         * hold before wrapping — required by state handlers that gate on a
         * specific terminal frame (L8508 `cmp #$04`). */
        if (anim[0] < frame->obj_anim_06a0[slot]) {
            /* seq_count exhausted: wrap to 0 */
            frame->obj_anim_06a0[slot] = 0u;
        }
    }

    /* shape_y is at anim[2 + old_seq] */
    shape = anim[2u + old_seq];
    if (!shape) {
        /* shape_y==0 → deactivate slot (shift out bit7; set-B → $0430).  The
         * ROM's `lsr $0420,x` carry-out (old bit0) is read by LCC77 as the
         * OAM-full signal, halting the scan (skipping later slots incl. the
         * player) whenever a deactivating object's flags byte was odd. */
        uint8_t carry = lcc77_slot_flags_lsr(frame, slot);
        if (deact_stop) { *deact_stop = carry; }
        return 0u;
    }
    return shape;
}

/* ---------------------------------------------------------------------------
 * lcc77_anim_peek (LCD97 forward-peek / LCDBF reverse-peek)
 * Reads shape_y WITHOUT advancing animation counters. Returns shape_y.
 * ---------------------------------------------------------------------------
 */
static uint8_t lcc77_anim_peek_ex(MM2FrameState *frame, uint8_t slot,
                                  const uint8_t *lo_tbl, const uint8_t *hi_tbl,
                                  uint8_t allow_deact)
{
    uint8_t type, seq, shape;
    uint16_t anim_addr;
    const uint8_t *anim;

    if (!(lcc77_slot_active_flags(frame, slot) & 0x80u)) {
        return 0u;
    }

    type = lcc77_slot_type(frame, slot);
    anim_addr = (uint16_t)(((uint16_t)hi_tbl[type] << 8) | lo_tbl[type]);
    anim = &k_anim_data_fb00[anim_addr - 0xFB00u];
    seq = frame->obj_anim_06a0[slot];
    shape = anim[2u + seq];
    if (!shape) {
        /* A zero shape ENDS the animation, and the ROM deactivates the slot
         * here -- so "peek" is only counter-read-only, not state-read-only.
         * allow_deact = 0 suppresses that one write, which is what the
         * sprite-limit continuation needs: it visits slots the ROM's scan had
         * already stopped short of, and must not retire them on the ROM's
         * behalf.  Leaving this in was what diverged fullPlay2 from f41757. */
        if (allow_deact) { lcc77_slot_flags_lsr(frame, slot); }
        return 0u;
    }
    return shape;
}

static uint8_t lcc77_anim_peek(MM2FrameState *frame, uint8_t slot,
                                const uint8_t *lo_tbl, const uint8_t *hi_tbl)
{
    return lcc77_anim_peek_ex(frame, slot, lo_tbl, hi_tbl, 1u);
}

/* ---------------------------------------------------------------------------
 * oam_store / oam_cursor — the one place an OAM byte is written.
 *
 * `wide` is the emit cursor as a 16-bit count of bytes.  Below 256 it IS the
 * ROM's $06 (`sta $0200,x`), and because the cursor only ever advances by 4
 * from 0 the highest in-sprite index is 255 -- so no masking is needed and this
 * is byte-for-byte the ROM store.  At or above 256 the emit has passed the
 * hardware's 64-sprite OAM, which only happens with frame->spr_nolimit set; the
 * byte goes to the spill buffer instead, and silently nowhere once that is full
 * (see MM2_OAM_EXTRA_SPRITES).
 * ---------------------------------------------------------------------------
 */
static void oam_store(MM2FrameState *frame, uint16_t wide, uint8_t v)
{
    if (wide < 256u) {
        frame->oam_0200[(uint8_t)wide] = v;
    } else {
        uint16_t e = (uint16_t)(wide - 256u);
        if (e < MM2_OAM_EXTRA_BYTES) { frame->oam_extra[e] = v; }
    }
}

/* Where the emit should start writing: the ROM's $06 normally, or one past the
 * end of what the spill buffer already holds once the budget has been passed. */
static uint16_t oam_cursor(const MM2FrameState *frame)
{
    return frame->spr_spill
             ? (uint16_t)(256u + frame->oam_extra_len)
             : (uint16_t)frame->z06_oam_idx;
}

/* Publish the advanced cursor back to whichever side owns it. */
static void oam_cursor_set(MM2FrameState *frame, uint16_t wide)
{
    if (frame->spr_spill) {
        frame->oam_extra_len = (wide >= 256u) ? (uint16_t)(wide - 256u) : 0u;
    } else {
        frame->z06_oam_idx = (uint8_t)wide;
    }
}

/* ---------------------------------------------------------------------------
 * lce69_rd — bank $0A ROM-window read. CPU addr in [$8000,$C000); out of
 * range → 0. The window base ($8000) maps to bank0a[0].
 * ---------------------------------------------------------------------------
 */
static uint8_t lce69_rd(const uint8_t *bank0a, size_t len, uint16_t addr)
{
    size_t off;
    if (addr < 0x8000u) {
        return 0u;
    }
    off = (size_t)(addr - 0x8000u);
    return (off < len) ? bank0a[off] : 0u;
}

/* ---------------------------------------------------------------------------
 * lce69_emit (LCE69) — shared metasprite OAM draw loop (bank $0A).
 *
 * shape_addr: CPU pointer to the shape record (forward = L8000/$8200 table,
 *             reverse = $8100/$8300 table).  byte0 = tile count,
 *             byte1 = offset-table index into $8400/$8500.
 * palette_override: 0 → use the shape's attr byte as-is (forward);
 *             nonzero → replace attr low nibble with it (reverse, $0100,x).
 *
 * Per tile (shape read index j, +2 each): shape[j]=tile, shape[j+1]=attr;
 * offtbl[j]=Y offset (+ screenY), offtbl[j+1]=X offset (+ screenX, signed clip).
 * Horizontal flip (obj flags bit6) XORs attr bit6 and negates the X offset via
 * the $8600 table.  Off-screen tiles (X sum overflow) are hidden (Y=$F8) and do
 * NOT advance the OAM cursor.  Returns true when the cursor wraps to 0 (full).
 * ---------------------------------------------------------------------------
 */
static bool lce69_emit(MM2FrameState *frame, uint8_t slot,
                       uint16_t shape_addr, uint8_t palette_override,
                       const uint8_t *bank0a, size_t bank0a_len)
{
    uint8_t  tile_count;
    uint8_t  off_index;
    uint16_t off_addr;
    uint8_t  screen_x;
    uint8_t  screen_y;
    uint8_t  hflip;
    uint8_t  read_idx;
    uint16_t oam;     /* wide byte cursor; == the ROM's $06 below 256 */
    long     wide_ox = 0;

    tile_count = lce69_rd(bank0a, bank0a_len, shape_addr);
    off_index  = lce69_rd(bank0a, bank0a_len, (uint16_t)(shape_addr + 1u));
    off_addr   = (uint16_t)(((uint16_t)lce69_rd(bank0a, bank0a_len,
                                (uint16_t)(0x8500u + off_index)) << 8)
                            | lce69_rd(bank0a, bank0a_len,
                                (uint16_t)(0x8400u + off_index)));

    /* screenX = objX(hi) - scrollX(lo); ROM discards the page-byte subtract. */
    screen_x = (uint8_t)(lcc77_slot_x_hi(frame, slot) - frame->z1f_scroll_x_lo);
    /* WIDE SPAWN: objects live off the window, so the page counts (the ROM
     * can drop it only because nothing lives off-screen).  wide_ox is the
     * object's 16-bit window X; tiles outside the window are the wing's. */
    if (frame->port_wide_spawn != 0u) {
        uint8_t pg = (slot < 16u) ? frame->obj_x_page_0440[slot] : frame->obj_2_x_page_0450[slot - 16u];
        wide_ox = (long)pg * 256L + lcc77_slot_x_hi(frame, slot)
                - ((long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo);
    }
    screen_y = lcc77_slot_y_hi(frame, slot);
    hflip    = (uint8_t)(lcc77_slot_active_flags(frame, slot) & 0x40u);

    read_idx = 2u;
    oam      = oam_cursor(frame);

    /* LCE69 per-object setup (bank switch, pointer loads, screen-x/y calc).
     * A spill-buffer emit is work the ROM never did, so it must not be charged:
     * charging it would slow the game down under the toggle and change frame
     * pacing, which is exactly what the toggle must not do. */
    if (!frame->spr_spill) { mm2_lag_cyc_charge(60u); }

    while (tile_count > 0u) {
        uint8_t  tile, attr, xoff, yoff;
        uint16_t xsum;
        bool     onscreen;

        /* LCE9A per-sprite body: ~one metasprite record → 4 OAM bytes.
         * Calibrated against real per-frame cycle counts (FCEUX
         * debugger.getcyclescount): hardware-sprite count is the dominant lag
         * driver (corr 0.75), ~264 cyc/visible sprite once amortized work is
         * attributed. See tools/probe_cycles.lua. */
        if (!frame->spr_spill) { mm2_lag_cyc_charge(264u); }

        tile = lce69_rd(bank0a, bank0a_len, (uint16_t)(shape_addr + read_idx));
        oam_store(frame, (uint16_t)(oam + 1u), tile);

        yoff = lce69_rd(bank0a, bank0a_len, (uint16_t)(off_addr + read_idx));
        oam_store(frame, oam, (uint8_t)(yoff + screen_y));

        attr = lce69_rd(bank0a, bank0a_len, (uint16_t)(shape_addr + read_idx + 1u));
        if (palette_override != 0u) {
            attr = (uint8_t)((attr & 0xF0u) | palette_override);
        }
        attr ^= hflip;
        /* LCCE5 (zone 1, Flash Man's upside-down rooms): the ROM Y-flips every
         * OBJECT sprite afterwards, as a post-pass over OAM [$0D, $0C).  Spill
         * sprites are outside that range, and every byte lce69_emit writes IS
         * an object sprite (the energy bars do not come through here), so
         * setting the bit at emit time is the same thing. */
        if (frame->spr_spill && frame->z2a_zone == 1u) { attr |= 0x20u; }
        oam_store(frame, (uint16_t)(oam + 2u), attr);

        xoff = lce69_rd(bank0a, bank0a_len, (uint16_t)(off_addr + read_idx + 1u));
        if (hflip) {
            xoff = lce69_rd(bank0a, bank0a_len, (uint16_t)(0x8600u + xoff));
        }
        xsum = (uint16_t)xoff + (uint16_t)screen_x;
        /* ROM signed clip: positive offset on-screen iff no carry; negative
         * (bit7) offset on-screen iff carry (wrapped back into 0..255). */
        onscreen = (xoff & 0x80u) ? (xsum >= 0x100u) : (xsum < 0x100u);
        if (frame->port_wide_spawn != 0u) {
            long tx = wide_ox + (long)(int8_t)xoff;
            onscreen = (tx >= 0L && tx < 256L);
        }
        if (onscreen) {
            oam_store(frame, (uint16_t)(oam + 3u), (uint8_t)(xsum & 0xFFu));
            oam += 4u;
            if (oam == 256u && !frame->spr_spill) {
                /* ROM: $06 has just wrapped to 0.  OAM is full, carry is set,
                 * and LCC77's scan stops here.  Write the wrapped $06 either
                 * way -- it is a ROM cell and a toggle must not change it. */
                frame->z06_oam_idx = 0u;
                if (!frame->spr_nolimit) { return true; }
                /* Toggle on: cross into the spill buffer and keep going.  oam
                 * is already 256, which is spill offset 0. */
                frame->spr_spill = 1u;
            }
            oam_cursor_set(frame, oam);
            if (oam >= 256u + MM2_OAM_EXTRA_BYTES) {
                return true;   /* spill exhausted: stop, as the ROM would have */
            }
        } else {
            oam_store(frame, oam, 0xF8u);   /* off-screen: hide, cursor unchanged */
        }
        read_idx = (uint8_t)(read_idx + 2u);
        tile_count--;
    }
    oam_cursor_set(frame, oam);
    return false;
}

static const uint8_t *k_ld753_hp_d805;   /* LD77C's flags table, bound below */

/* WIDE SPAWN: |object X - player X| with the pages (slot 0-31, as LCC77
 * numbers them).  The ROM's 8-bit distances are right only while both are
 * inside one 256 window. */
long mm2_wide_dx(const MM2FrameState *frame, uint8_t slot)
{
    long ox = (slot < 16u)
            ? (long)frame->obj_x_page_0440[slot] * 256L + frame->obj_x_hi_0460[slot]
            : (long)frame->obj_2_x_page_0450[slot - 16u] * 256L + frame->obj_2_x_hi_0470[slot - 16u];
    long px = (long)frame->obj_x_page_0440[0] * 256L + frame->obj_x_hi_0460[0];
    return (ox > px) ? ox - px : px - ox;
}

/* WIDE SPAWN: the current dispatch's object (set B when
 * obj_dispatch_secondary) as a signed 16-bit screen X, what z2f:z2e is for an
 * enemy -- for the 8-bit compares that alias an object in a wing onto the
 * window.  wide_sat: |d| capped at $FF, the 8-bit distance the ROM's tests
 * read. */
static long wide_relx(const MM2FrameState *frame, uint8_t slot)
{
    long ox = (frame->obj_dispatch_secondary != 0u)
            ? (long)frame->obj_2_x_page_0450[slot & 15u] * 256L + frame->obj_2_x_hi_0470[slot & 15u]
            : (long)frame->obj_x_page_0440[slot & 15u] * 256L + frame->obj_x_hi_0460[slot & 15u];
    return ox - ((long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo);
}

static uint8_t wide_sat(long d)
{
    if (d < 0L) { d = -d; }
    return (uint8_t)(d > 0xFFL ? 0xFFu : (unsigned)d);
}

/* Widescreen (mm2_frame_loop.h, docs/WIDESCREEN_PLAN.md §3.3-§4).  All of
 * these mirror lce69_emit's reads with a 16-bit screen X and write nothing. */

/* Every tile of one shape record at object view position (ox, oy). */
static unsigned wide_shape_tiles(const uint8_t *bank0a, size_t len, uint16_t shape_addr,
                                 long ox, uint8_t oy, uint8_t hflip, uint8_t pal, int zone1,
                                 uint8_t slot, MM2WideSprite *out, unsigned max)
{
    uint8_t  tile_count = lce69_rd(bank0a, len, shape_addr);
    uint8_t  off_index  = lce69_rd(bank0a, len, (uint16_t)(shape_addr + 1u));
    uint16_t off_addr   = (uint16_t)(((uint16_t)lce69_rd(bank0a, len, (uint16_t)(0x8500u + off_index)) << 8)
                                     | lce69_rd(bank0a, len, (uint16_t)(0x8400u + off_index)));
    uint8_t  read_idx;
    unsigned n = 0u;

    for (read_idx = 2u; tile_count > 0u && n < max; --tile_count, read_idx = (uint8_t)(read_idx + 2u)) {
        uint8_t tile = lce69_rd(bank0a, len, (uint16_t)(shape_addr + read_idx));
        uint8_t yoff = lce69_rd(bank0a, len, (uint16_t)(off_addr + read_idx));
        uint8_t attr = lce69_rd(bank0a, len, (uint16_t)(shape_addr + read_idx + 1u));
        uint8_t xoff = lce69_rd(bank0a, len, (uint16_t)(off_addr + read_idx + 1u));
        if (pal != 0u) { attr = (uint8_t)((attr & 0xF0u) | pal); }
        attr ^= hflip;
        if (zone1) { attr |= 0x20u; }                     /* LCCE5's zone-1 pass */
        if (hflip) { xoff = lce69_rd(bank0a, len, (uint16_t)(0x8600u + xoff)); }
        out[n].x    = (int16_t)(ox + (long)(int8_t)xoff);
        out[n].y    = (uint8_t)(yoff + oy);
        out[n].tile = tile;
        out[n].attr = attr;
        out[n].slot = slot;
        out[n].alpha = 0u;
        ++n;
    }
    return n;
}

unsigned mm2_wide_slot_tiles(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                             const uint8_t *bank0a, size_t bank0a_len, uint8_t slot,
                             MM2WideSprite *out, unsigned max)
{
    uint8_t  flags, shape, pal = 0u;
    uint16_t shape_addr;
    long     cam, ox;

    if (frame == NULL || nmi == NULL || bank0a == NULL || out == NULL || slot >= 32u) { return 0u; }
    flags = lcc77_slot_active_flags(frame, slot);
    if (!(flags & 0x80u)) { return 0u; }
    if (slot == 0u && (frame->zf9_player_blink ||
                       (frame->z4b_blink_ctr != 0u && (nmi->znmi_frame & 0x02u)))) {
        return 0u;
    }
    if (slot >= 16u && (flags & 0x20u)) { return 0u; }   /* drawn by other means */
    /* allow_deact 0: the peek writes nothing */
    shape = (slot < 16u)
          ? lcc77_anim_peek_ex((MM2FrameState *)frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, 0u)
          : lcc77_anim_peek_ex((MM2FrameState *)frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80, 0u);
    if (shape == 0u) { return 0u; }
    if (slot < 16u) {
        shape_addr = (uint16_t)(((uint16_t)lce69_rd(bank0a, bank0a_len, (uint16_t)(0x8200u + shape)) << 8)
                                | lce69_rd(bank0a, bank0a_len, (uint16_t)(0x8000u + shape)));
    } else {
        shape_addr = (uint16_t)(((uint16_t)lce69_rd(bank0a, bank0a_len, (uint16_t)(0x8300u + shape)) << 8)
                                | lce69_rd(bank0a, bank0a_len, (uint16_t)(0x8100u + shape)));
        pal = lcc77_slot_palette(frame, slot);
    }
    cam = (long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo;
    ox  = (long)((slot < 16u) ? frame->obj_x_page_0440[slot] : frame->obj_2_x_page_0450[slot - 16u]) * 256L
        + lcc77_slot_x_hi(frame, slot) - cam;
    return wide_shape_tiles(bank0a, bank0a_len, shape_addr, ox, lcc77_slot_y_hi(frame, slot),
                            (uint8_t)(flags & 0x40u), pal, frame->z2a_zone == 1u, slot, out, max);
}

unsigned mm2_wide_sprites(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                          const uint8_t *bank0a, size_t bank0a_len, int wing,
                          MM2WideSprite *out, unsigned max)
{
    MM2WideSprite t[64];
    unsigned      n = 0u, k, m;
    uint8_t       slot;

    for (slot = 0u; slot < 32u; ++slot) {
        m = mm2_wide_slot_tiles(frame, nmi, bank0a, bank0a_len, slot, t, 64u);
        for (k = 0u; k < m && n < max; ++k) {
            long x = t[k].x;
            if (!(x < 0L || x + 8L > 256L)) { continue; }     /* wholly in the window: the ROM drew it */
            if (x + 8L <= -(long)wing || x >= 256L + wing) { continue; }
            out[n++] = t[k];
        }
    }
    return n;
}

/* One spawn-table entry as a ghost: its type's first shape, as LD77C would
 * start it (flags $D805, animation step 0, no palette override). */
static unsigned wide_ghost_entry(const MM2FrameState *frame, const uint8_t *bank0a, size_t len,
                                 long cam, uint8_t page, uint8_t x, uint8_t y, uint8_t type,
                                 MM2WideSprite *out, unsigned max)
{
    uint8_t  flags = k_ld753_hp_d805[type];
    uint16_t anim_addr = (uint16_t)(((uint16_t)k_anim_hi_lfa80[type] << 8) | k_anim_lo_lf980[type]);
    uint8_t  shape;
    uint16_t shape_addr;

    unsigned n, k;

    if (!(flags & 0x80u) || (flags & 0x20u)) { return 0u; }
    if (anim_addr < 0xFB00u) { return 0u; }
    shape = k_anim_data_fb00[anim_addr - 0xFB00u + 2u];
    if (shape == 0u) { return 0u; }
    shape_addr = (uint16_t)(((uint16_t)lce69_rd(bank0a, len, (uint16_t)(0x8300u + shape)) << 8)
                            | lce69_rd(bank0a, len, (uint16_t)(0x8100u + shape)));
    n = wide_shape_tiles(bank0a, len, shape_addr, (long)page * 256L + x - cam, y,
                         (uint8_t)(flags & 0x40u), 0u, frame->z2a_zone == 1u, 0xFFu, out, max);
    for (k = 0u; k < n; ++k) { out[k].alpha = MM2_WIDE_GHOST_ALPHA; }
    return n;
}

unsigned mm2_wide_ghosts(const MM2FrameState *frame, const uint8_t *zone_bank, size_t zone_len,
                         const uint8_t *bank0a, size_t bank0a_len, int wing,
                         MM2WideSprite *out, unsigned max)
{
    unsigned n = 0u;
    long     cam;
    int      side;

    if (frame == NULL || zone_bank == NULL || zone_len < 0x4000u || bank0a == NULL || out == NULL) {
        return 0u;
    }
    cam = (long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo;

    /* The horizontal stream ($B600-$B900, LD753): z49 is the next entry past
     * the right edge (cam + 255), z48 the first at or past the left edge.
     * Entries out to the wide edges that LD753 would spawn (no slot holds
     * their index in $0100) are the ghosts. */
    for (side = 0; side < 2; ++side) {
        int i = side ? (int)frame->z49_tile_left : (int)frame->z48_tile_right - 1;
        for (; i >= 0 && i < 0xFF; i += side ? 1 : -1) {
            long ex = (long)zone_bank[0x3600u + (unsigned)i] * 256L + zone_bank[0x3700u + (unsigned)i];
            int  live = 0, k;
            if (side ? (ex > cam + 255L + wing) : (ex < cam - wing)) { break; }
            for (k = 0; k < 16; ++k) { if (frame->obj_0100[k] == (uint8_t)i) { live = 1; } }
            if (live) { continue; }
            n += wide_ghost_entry(frame, bank0a, bank0a_len, cam, zone_bank[0x3600u + (unsigned)i],
                                  zone_bank[0x3700u + (unsigned)i], zone_bank[0x3800u + (unsigned)i],
                                  zone_bank[0x3900u + (unsigned)i], out + n, max - n);
        }
    }
    /* The zone stream ($BA00-$BAC0, LD7CC): 64 entries, gated by $0140 (0 =
     * taken for good), z4d past the right edge, z4c at the left. */
    for (side = 0; side < 2; ++side) {
        int i = side ? (int)frame->z4d_tile_up : (int)frame->z4c_tile_down - 1;
        for (; i >= 0 && i < 64; i += side ? 1 : -1) {
            long ex = (long)zone_bank[0x3A00u + (unsigned)i] * 256L + zone_bank[0x3A40u + (unsigned)i];
            int  live = 0, k;
            if (side ? (ex > cam + 255L + wing) : (ex < cam - wing)) { break; }
            if (i >= 32 || *mm2_spawn_gate_0140((MM2FrameState *)frame, (uint8_t)i) == 0u) { continue; }
            for (k = 0; k < 16; ++k) { if (frame->obj_0130[k] == (uint8_t)i) { live = 1; } }
            if (live) { continue; }
            n += wide_ghost_entry(frame, bank0a, bank0a_len, cam, zone_bank[0x3A00u + (unsigned)i],
                                  zone_bank[0x3A40u + (unsigned)i], zone_bank[0x3A80u + (unsigned)i],
                                  zone_bank[0x3AC0u + (unsigned)i], out + n, max - n);
        }
    }
    return n;
}

/* ---------------------------------------------------------------------------
 * lcc77_check_emit_forward (LCE2F)
 * Visibility/blink checks for forward-scan emit. Calls sprite_emit_forward cb.
 * Returns true = OAM full (carry set), false = continue scanning.
 * ---------------------------------------------------------------------------
 */
static bool lcc77_check_emit_forward(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, uint8_t shape_y,
                                     const MM2GameFrameCallbacks *cbs)
{
    if (slot == 0u) {
        /* Player: blink counter check */
        frame->player_shape_lcc77 = shape_y;   /* host observability (pose capture) */
        if (frame->z4b_blink_ctr) {
            /* A spill continuation re-reaches slots the ROM's scan never got
             * to, so it must READ this counter without consuming it -- the
             * decrement is a ROM cell and the toggle owes it no change. */
            if (!frame->spr_spill) { frame->z4b_blink_ctr--; }
            /* Even frames ($1C bit1 clear → NMI frame bit1 clear) blink: skip */
            if (nmi->znmi_frame & 0x02u) {
                /* odd NMI frame: suppress */
                return false;
            }
        }
        /* Player suppress flag */
        if (frame->zf9_player_blink) {
            return false;
        }
    } else if (slot == 1u) {
        /* Special slot 1: $05A8 check */
        if (!nmi->z05a8_obj_bank) {
            /* not active */
        } else {
            if (!(nmi->znmi_frame & 0x02u)) {
                /* odd NMI frame override */
                shape_y = 0x18u;
            }
            if (!frame->spr_spill) { nmi->z05a8_obj_bank--; }
        }
    }

    if (cbs != NULL && cbs->bank0a_window != NULL) {
        /* LCE5B: shape pointer = L8000/$8200[shape_y]; palette override = 0. */
        uint16_t shape_addr = (uint16_t)(
            ((uint16_t)lce69_rd(cbs->bank0a_window, cbs->bank0a_len,
                                (uint16_t)(0x8200u + shape_y)) << 8)
            | lce69_rd(cbs->bank0a_window, cbs->bank0a_len,
                       (uint16_t)(0x8000u + shape_y)));
        return lce69_emit(frame, slot, shape_addr, 0u,
                          cbs->bank0a_window, cbs->bank0a_len);
    }
    return false;
}

/* ---------------------------------------------------------------------------
 * lcc77_check_emit_reverse (LCF41)
 * bit5 gate + reverse emit callback.
 * ---------------------------------------------------------------------------
 */
static bool lcc77_check_emit_reverse(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                     uint8_t slot, uint8_t shape_y,
                                     const MM2GameFrameCallbacks *cbs)
{
    (void)nmi;
    /* bit5 set → drawn by other means, skip (set-B slots 16..31 → $0430) */
    if (lcc77_slot_active_flags(frame, slot) & 0x20u) {
        return false;
    }
    if (cbs != NULL && cbs->bank0a_window != NULL) {
        /* LCF41: shape pointer = $8100/$8300[shape_y]; palette override =
         * $0100,x (set-A) / $0110,x (set-B). */
        uint16_t shape_addr = (uint16_t)(
            ((uint16_t)lce69_rd(cbs->bank0a_window, cbs->bank0a_len,
                                (uint16_t)(0x8300u + shape_y)) << 8)
            | lce69_rd(cbs->bank0a_window, cbs->bank0a_len,
                       (uint16_t)(0x8100u + shape_y)));
        return lce69_emit(frame, slot, shape_addr,
                          lcc77_slot_palette(frame, slot),
                          cbs->bank0a_window, cbs->bank0a_len);
    }
    return false;
}

/* ---------------------------------------------------------------------------
 * LCD90 ($CD90) — copy OAM write cursor to z0c_sprite_lo, then zone-1 Y-flip.
 * ROM: lda $06 / sta $0C / jmp LCCE5
 * ---------------------------------------------------------------------------
 */
void mm2_sprite_lo_yflip_lcd90(MM2FrameState *frame) {
    if (frame == NULL) {
        return;
    }
    frame->z0c_sprite_lo = frame->z06_oam_idx;  /* lda $06 / sta $0C */
    mm2_zone1_yflip_lcce5(frame);               /* jmp LCCE5 */
}

/* ---------------------------------------------------------------------------
 * LCD97 ($CD97) — forward-peek: check slot active, peek anim shape (no
 * counter advance), emit or deactivate. Returns true if OAM is full.
 * ROM: ldx $2B / lda $0420,x / bmi LCDA0 / clc / rts
 *      LCDA0: index anim tables (LF900/LFA00), adc #$02/tay/lda (ptr),y
 *             beq LCDBB / jmp LCE2F
 *      LCDBB: lsr $0420,x / rts
 * ---------------------------------------------------------------------------
 */
bool mm2_anim_peek_forward_lcd97(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t shape;
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    shape = lcc77_anim_peek(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00);
    if (!shape) {
        return false;
    }
    return lcc77_check_emit_forward(frame, nmi, slot, shape, cbs);
}

/* ---------------------------------------------------------------------------
 * LCDBF ($CDBF) — reverse-peek: check slot active, peek anim shape (no
 * counter advance), emit or deactivate. Returns true if OAM is full.
 * ROM: ldx $2B / lda $0420,x / bmi LCDC8 / clc / rts
 *      LCDC8: index anim tables (LF980/LFA80), adc #$02/tay/lda (ptr),y
 *             beq LCDE3 / jmp LCF41
 *      LCDE3: lsr $0420,x / rts
 * ---------------------------------------------------------------------------
 */
bool mm2_anim_peek_reverse_lcdbf(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t shape;
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    shape = lcc77_anim_peek(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80);
    if (!shape) {
        return false;
    }
    return lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs);
}

/* ---------------------------------------------------------------------------
 * LCEF5 ($CEF5) — unconditional carry-clear return.
 * ROM: clc / rts
 * Used as a fallback exit in sprite-emit chains when OAM is not full.
 * ---------------------------------------------------------------------------
 */
bool mm2_carry_clear_lcef5(void) {
    return false;  /* clc = carry clear = OAM not full */
}

/* ---------------------------------------------------------------------------
 * LCEF9 ($CEF9) — reverse-tick: advance reverse animation for one slot,
 * emit or deactivate. Returns true if OAM is full.
 * ROM: ldx $2B / lda $0420,x / bmi LCF02 / clc / rts
 *      LCF02: inc $0680,x (draw ctr) / advance $06A0,x (anim phase)
 *             read shape / bne LCF41 / lsr $0420,x / rts
 * ---------------------------------------------------------------------------
 */
bool mm2_anim_tick_reverse_lcef9(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t shape;
    uint8_t deact_stop = 0u;
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    shape = lcc77_anim_tick(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80, &deact_stop);
    if (!shape) {
        return deact_stop != 0u;   /* ROM: lsr $0420,x carry-out on deactivate */
    }
    return lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs);
}

/* ---------------------------------------------------------------------------
 * LD74D ($D74D) — fixed-bank epilogue.
 * ROM: lda #$0E / jsr Home_Bankswitch / rts. No C side-effect.
 * ---------------------------------------------------------------------------
 */
void mm2_fixed_bank_return_ld74d(void) {
    /* ROM: lda #$0E / jsr Home_Bankswitch / rts — no C side-effect */
}

/* ---------------------------------------------------------------------------
 * LCDE7 ($CDE7) — forward-tick: advance forward animation for one slot,
 * emit or deactivate. Returns true if OAM is full (carry set).
 * ROM: ldx $2B / lda $0420,x / bmi LCDF0 / clc / rts
 *      LCDF0: tick forward anim (LF900/LFA00) / bne LCE2F / lsr $0420,x / rts
 * ---------------------------------------------------------------------------
 */
bool mm2_anim_tick_forward_lcde7(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t shape;
    uint8_t deact_stop = 0u;
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    shape = lcc77_anim_tick(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, &deact_stop);
    if (!shape) {
        return deact_stop != 0u;   /* ROM: lsr $0420,x carry-out on deactivate */
    }
    return lcc77_check_emit_forward(frame, nmi, slot, shape, cbs);
}

/* ---------------------------------------------------------------------------
 * LCE2F ($CE2F) — forward sprite-emit visibility check.
 * Applies blink counter / player-suppress logic for slot 0/1,
 * then calls sprite_emit_forward callback. Returns true if OAM is full.
 * ROM: tay / cpx #$01 / bcs LCE49 / [slot0 blink] / LCE49: [slot1 05A8]
 *      LCE5B: lda $8000,y / sta $08 / lda $8200,y / sta $09 / ... / jmp LCE69
 * ---------------------------------------------------------------------------
 */
bool mm2_sprite_emit_check_fwd_lce2f(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    uint8_t shape_y,
    const MM2GameFrameCallbacks *cbs
) {
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    return lcc77_check_emit_forward(frame, nmi, slot, shape_y, cbs);
}

/* ---------------------------------------------------------------------------
 * LCF41 ($CF41) — reverse sprite-emit bit5 gate + emit.
 * If bit5 of $0420,x is set, skip (drawn by other means).
 * Otherwise calls sprite_emit_reverse callback. Returns true if OAM is full.
 * ROM: tay / lda $0420,x / and #$20 / bne LCF5B / [emit] / LCF5B: clc / rts
 * ---------------------------------------------------------------------------
 */
bool mm2_sprite_emit_check_rev_lcf41(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t slot,
    uint8_t shape_y,
    const MM2GameFrameCallbacks *cbs
) {
    if (frame == NULL || nmi == NULL) {
        return false;
    }
    return lcc77_check_emit_reverse(frame, nmi, slot, shape_y, cbs);
}

/* ---------------------------------------------------------------------------
 * mm2_draw_energy_bar_lcfa8 (LCFA8)
 * Draw one 7-tile vertical energy bar.
 * fill = energy level (each unit = 4 pixels, tile 0x87 = full block).
 * Returns true if OAM became full.
 * ---------------------------------------------------------------------------
 */
bool mm2_draw_energy_bar_lcfa8(MM2FrameState *frame, uint8_t fill,
                                uint8_t x_pos, uint8_t attr)
{
    static const uint8_t k_bar_y[7]    = {0x18u, 0x20u, 0x28u, 0x30u, 0x38u, 0x40u, 0x48u};
    static const uint8_t k_bar_tile[4] = {0x8Bu, 0x8Au, 0x89u, 0x88u};
    uint8_t  i, tile;
    uint16_t idx;   /* wide byte cursor; == the ROM's $06 below 256 */

    idx = oam_cursor(frame);

    for (i = 0u; i < 7u; i++) {
        /* ROM LCFA8 loops `ldy #$06 ... dey`: the FIRST segment drawn uses
         * k_bar_y[6] = $48 (BOTTOM of the gauge) and consumes energy first, so
         * full blocks accumulate at the bottom and empties appear at the top as
         * HP falls — i.e. the bar DRAINS FROM THE TOP.  Indexing k_bar_y[i]
         * ascending (top-first) drained from the bottom (wrong). */
        oam_store(frame, (uint16_t)(idx + 0u), k_bar_y[6u - i]);
        if (fill >= 4u) {
            tile = 0x87u;  /* full block */
            fill -= 4u;
        } else {
            tile = k_bar_tile[fill];  /* partial or empty */
            fill = 0u;
        }
        oam_store(frame, (uint16_t)(idx + 1u), tile);
        oam_store(frame, (uint16_t)(idx + 2u), attr);
        oam_store(frame, (uint16_t)(idx + 3u), x_pos);
        idx += 4u;
        if (idx == 256u && !frame->spr_spill) {
            frame->z06_oam_idx = 0u;                 /* ROM: $06 wrapped */
            if (!frame->spr_nolimit) {
                return true;  /* OAM full (wrapped) */
            }
            frame->spr_spill = 1u;                   /* cross into the spill */
        }
        oam_cursor_set(frame, idx);
        if (idx >= 256u + MM2_OAM_EXTRA_BYTES) {
            return true;      /* spill exhausted */
        }
    }
    return false;
}

/* ---------------------------------------------------------------------------
 * mm2_draw_energy_bars_lcf5d (LCF5D)
 * Draw player energy bar, sub-weapon bar, and boss energy bar.
 * ---------------------------------------------------------------------------
 */
void mm2_draw_energy_bars_lcf5d(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t boss_attr;

    /* Player energy bar at X=$18, palette 1 (attr=1).
     * ROM LCF5D: `lda $06C0` — the player's live HP (obj_spawn_06c0[0]), which
     * LE55A decrements on damage. (Was mistakenly reading z9b_energy_table[0] =
     * ZP $9B weapon-energy, so the gauge never tracked damage.) */
    if (mm2_draw_energy_bar_lcfa8(frame, frame->obj_spawn_06c0[0], 0x18u, 0x01u)) {
        return;
    }

    /* Sub-weapon energy bar at X=$10, palette 0.
     * ROM: `ldy $A9; beq LCF87` — the sub-weapon bar is drawn ONLY when a
     * sub-weapon is equipped ($A9 = za9_sub_weapon_slot != 0); otherwise it is
     * skipped entirely (no empty bar).  Energy source `lda $9B,y` =
     * z9b_energy_table[za9]; attr = $00 (`lda #$00; sta $02`). */
    if (frame->za9_sub_weapon_slot != 0u) {
        /* port: MM1 weapons (12-18) keep their energy port-side */
        const uint8_t *e = mm2_wpn_energy(frame, frame->za9_sub_weapon_slot);
        uint8_t sub_fill = (e != NULL) ? *e : 0u;
        if (mm2_draw_energy_bar_lcfa8(frame, sub_fill, 0x10u, 0x00u)) {
            return;
        }
    }

    /* Boss energy bar at X=$28, drawn ONLY during a boss fight.
     * ROM: `lda $B1; beq LCFA7` — skip unless $B1 (nmi->zb1_stage) != 0.
     * HP source `lda $06C1` = obj_spawn_06c0[1].  attr = $03 by default, or $01
     * when $B3 (frame->zb3_stage_type) is $08 or $0D (Wily stages).  (Was
     * reading nmi->zb0_mode with inverted polarity, and always drawing.) */
    /* Port: and through an MM1 refight (M8), which runs outside MM2's boss
     * flow; 0 in a stock run. */
    if (nmi->zb1_stage != 0u || frame->mm1obj.refight != 0u) {
        boss_attr = (frame->zb3_stage_type == 0x08u ||
                     frame->zb3_stage_type == 0x0Du) ? 0x01u : 0x03u;
        mm2_draw_energy_bar_lcfa8(frame, frame->obj_spawn_06c0[1], 0x28u, boss_attr);
    }
}

/* ---------------------------------------------------------------------------
 * lcc77_anim_step — the animation step for one slot of an LCC77 scan pass.
 *
 * Normally this is the ROM's tick: it advances the slot's animation counters
 * and can deactivate the slot (the `lsr $0420,x` carry that halts the scan).
 * Past the sprite budget, where the ROM's scan had already stopped and the
 * toggle is carrying it on into the spill buffer, it PEEKS instead -- reads the
 * shape without advancing anything.  That is what keeps the toggle from
 * changing game state: the slots it newly reaches would otherwise get an extra
 * animation tick every frame, running crowded scenes' animations fast.
 * ---------------------------------------------------------------------------
 */
static uint8_t lcc77_anim_step(MM2FrameState *frame, uint8_t slot,
                               const uint8_t *lo_tbl, const uint8_t *hi_tbl,
                               uint8_t *deact_stop)
{
    if (frame->spr_spill) {
        if (deact_stop != NULL) { *deact_stop = 0u; }
        return lcc77_anim_peek_ex(frame, slot, lo_tbl, hi_tbl, 0u);
    }
    return lcc77_anim_tick(frame, slot, lo_tbl, hi_tbl, deact_stop);
}

/* The peek the LCC77 scan itself should use: the ROM's (slot retirement and
 * all) normally, read-only once the scan has crossed into the spill. */
static uint8_t lcc77_anim_look(MM2FrameState *frame, uint8_t slot,
                               const uint8_t *lo_tbl, const uint8_t *hi_tbl)
{
    return lcc77_anim_peek_ex(frame, slot, lo_tbl, hi_tbl,
                              (uint8_t)(frame->spr_spill ? 0u : 1u));
}

/* ---------------------------------------------------------------------------
 * lcc77_dead_bars — the DEAD path's energy-bar draw.
 *
 * The alive path guards its bar draw with the carry (`if (!oam_full)`), so when
 * the sprite budget ran out the ROM simply skips the bars and the toggle can
 * spill them as a pure addition.  The DEAD path (LCD4E, even) does NOT: it
 * draws the bars UNCONDITIONALLY, right after `lda $06 / sta $0C`.  So once the
 * cursor has wrapped to 0 the ROM writes those bars at OAM 0 and CLOBBERS
 * whatever the object loops had put there -- a real, visible ROM behaviour.
 *
 * That write belongs in the hardware OAM, not the spill.  Diverting it was the
 * last additivity leak: on fullPlay2 the even-dead frames kept objects at
 * sprites 0..13 where the stock run has the two energy bars (15 frames, first
 * f76848).  So here the diversion is turned off for the duration of the call --
 * and the entries the bars are about to overwrite are appended to the spill
 * first, so the objects the ROM discards still reach the screen instead of
 * being lost the way they are on hardware.
 * ---------------------------------------------------------------------------
 */
static void lcc77_dead_bars(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t was_spilling = frame->spr_spill;

    if (was_spilling) {
        /* Up to 3 bars x 7 sprites = 84 bytes from the ROM cursor.  Copying a
         * few entries the bars do not in the end overwrite is harmless: a
         * duplicate paints the same pixels underneath the original. */
        unsigned i;
        uint8_t  cur = frame->z06_oam_idx;
        for (i = 0u; i < 84u; i += 4u) {
            uint8_t  si = (uint8_t)(cur + i);
            uint16_t e  = frame->oam_extra_len;
            if (frame->oam_0200[si] == 0xF8u) { continue; }   /* blank entry */
            if ((unsigned)e + 4u > MM2_OAM_EXTRA_BYTES) { break; }
            frame->oam_extra[e + 0u] = frame->oam_0200[si];
            frame->oam_extra[e + 1u] = frame->oam_0200[(uint8_t)(si + 1u)];
            frame->oam_extra[e + 2u] = frame->oam_0200[(uint8_t)(si + 2u)];
            frame->oam_extra[e + 3u] = frame->oam_0200[(uint8_t)(si + 3u)];
            frame->oam_extra_len     = (uint16_t)(e + 4u);
        }
        frame->spr_spill = 0u;     /* the bars write the hardware OAM */
    }

    mm2_draw_energy_bars_lcf5d(frame, nmi);

    /* Restore the diversion -- but never CLEAR one the bars themselves started
     * by crossing the budget mid-draw. */
    if (was_spilling) { frame->spr_spill = 1u; }
}

/* ---------------------------------------------------------------------------
 * mm2_sprite_draw_lcc77 (LCC77)
 * Full sprite/OAM draw: clear OAM, animate 32 object slots (forward/reverse),
 * draw energy bars, apply Y-flip for zone 1 (Flash Man).
 * ---------------------------------------------------------------------------
 */
void mm2_sprite_draw_lcc77(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t slot, shape;
    uint8_t oam_full = 0u;

    if (frame == NULL || nmi == NULL) {
        return;
    }
    (void)nmi_io;  /* bankswitch modeled as callback */

    /* Lag accounting: charge the per-frame base cost (player physics, collision,
     * scroll, input, NMI overhead — work outside the object/sprite loops).  The
     * accumulator is reset once per displayed frame in the host present hook.
     * Calibrated base ~3354 cyc (crashman least-squares vs real FCEUX cycle
     * counts); the bulk of per-frame variance is charged per-object and
     * per-hardware-sprite in the draw loops (sprite count is the dominant lag
     * driver, corr 0.75). See tools/probe_cycles.lua. */
    mm2_lag_cyc_charge(3354u);

    /* LCC6C: fill OAM buffer with $F8 (hides all sprites) */
    mm2_oam_clear_lcc6c(frame);

    /* Clear cursors */
    frame->z06_oam_idx  = 0u;
    frame->z0c_sprite_lo = 0u;
    frame->z0d_sprite_hi = 0u;

    if (nmi->zaa == 0u) {
        /* ---- ALIVE path ---- */
        if (!(nmi->znmi_frame & 1u)) {
            /* EVEN FRAME: forward scan slots 0-15, reverse 16-31, then bars */
            frame->z0c_sprite_lo = 0xFFu;

            for (slot = 0u; slot < 16u && !oam_full; slot++) {
                uint8_t deact_stop = 0u;
                shape = lcc77_anim_step(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, &deact_stop);
                if (shape) {
                    oam_full = lcc77_check_emit_forward(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                } else if (deact_stop) {
                    oam_full = 1u;   /* ROM: lsr $0420,x carry halts the scan */
                }
            }
            for (slot = 16u; slot < 32u && !oam_full; slot++) {
                uint8_t deact_stop = 0u;
                shape = lcc77_anim_step(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80, &deact_stop);
                if (shape) {
                    oam_full = lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                } else if (deact_stop) {
                    oam_full = 1u;
                }
            }

            /* ROM CC9F/CCAC `BCS $CCBD`: a carry stop from either pass skips the
             * $0C update (CCB6) and the energy-bar draw (CCBA).
             *
             * spr_spill means the budget was crossed and the toggle carried the
             * scan on: the ROM WOULD have stopped here, so $0C -- a ROM cell --
             * must keep the value the ROM leaves it.  The bars are pure OAM
             * output with no ROM-cell side effects, so those we do draw, into
             * the spill buffer, rather than dropping them as the budget did. */
            if (!oam_full) {
                if (!frame->spr_spill) {
                    frame->z0c_sprite_lo = frame->z06_oam_idx;
                }
                mm2_draw_energy_bars_lcf5d(frame, nmi);
            }
        } else {
            /* ODD FRAME (LCCC0): bars first, then reverse 31-16, forward 15-0 */
            mm2_draw_energy_bars_lcf5d(frame, nmi);
            frame->z0d_sprite_hi = frame->z06_oam_idx;

            for (slot = 31u; slot >= 16u && !oam_full; slot--) {
                uint8_t deact_stop = 0u;
                shape = lcc77_anim_step(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80, &deact_stop);
                if (shape) {
                    oam_full = lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                } else if (deact_stop) {
                    oam_full = 1u;   /* ROM: lsr $0420,x carry halts the scan (skips forward pass incl. player) */
                }
            }
            for (slot = 15u; slot < 16u && !oam_full; slot--) {
                /* note: slot wraps past 0 to 255 (unsigned), loop ends */
                uint8_t deact_stop = 0u;
                shape = lcc77_anim_step(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, &deact_stop);
                if (shape) {
                    oam_full = lcc77_check_emit_forward(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                } else if (deact_stop) {
                    oam_full = 1u;
                }
                if (slot == 0u) break;
            }

            /* ROM CCE1 `lda $06; sta $0C` is past the CCDB/CCE1 `BCS $CCE5`, so a
             * carry stop leaves $0C unchanged -- and so does a spill
             * continuation, which stands in for that stop. */
            if (!oam_full && !frame->spr_spill) {
                frame->z0c_sprite_lo = frame->z06_oam_idx;
            }
        }
    } else {
        /* ---- DEAD path (LCD05 / LCD54) ---- */
        if (!(nmi->znmi_frame & 1u)) {
            /* EVEN DEAD */
            frame->z0c_sprite_lo = 0xFFu;

            /* Slot 0 (LCD05): $AA&$04 set → peek (frozen death pose); clear →
             * tick (advance animation, e.g. teleport-in warp with $AA=3).
             * Forward tables, no carry check. */
            if (nmi->zaa & 0x04u) {
                shape = lcc77_anim_look(frame, 0u, k_anim_lo_lf900, k_anim_hi_lfa00);
            } else {
                shape = lcc77_anim_step(frame, 0u, k_anim_lo_lf900, k_anim_hi_lfa00, NULL);
            }
            if (shape) {
                lcc77_check_emit_forward(frame, nmi, 0u, shape, cbs);
            }

            /* Slots 1-15: $AA&$02 set → peek, else tick */
            for (slot = 1u; slot < 16u && !oam_full; slot++) {
                if (nmi->zaa & 0x02u) {
                    shape = lcc77_anim_look(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00);
                } else {
                    shape = lcc77_anim_step(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, NULL);
                }
                if (shape) {
                    oam_full = lcc77_check_emit_forward(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                }
            }

            /* Slots 16-31: always peek (LCDBF), use reverse tables */
            for (slot = 16u; slot < 32u && !oam_full; slot++) {
                shape = lcc77_anim_look(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80);
                if (shape) {
                    oam_full = lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                }
            }

            frame->z0c_sprite_lo = frame->z06_oam_idx;
            lcc77_dead_bars(frame, nmi);
        } else {
            /* ODD DEAD (LCD54): bars first, then reverse 31-16, forward 15-1, slot 0 */
            mm2_draw_energy_bars_lcf5d(frame, nmi);
            frame->z0d_sprite_hi = frame->z06_oam_idx;

            /* Slots 31-16: always peek (LCDBF loop), reverse tables */
            for (slot = 31u; slot >= 16u && !oam_full; slot--) {
                shape = lcc77_anim_look(frame, slot, k_anim_lo_lf980, k_anim_hi_lfa80);
                if (shape) {
                    oam_full = lcc77_check_emit_reverse(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                }
            }
            /* Slots 15-1 (LCD6C loop): $AA&$02 set → peek, else tick */
            for (slot = 15u; slot >= 1u && !oam_full; slot--) {
                if (nmi->zaa & 0x02u) {
                    shape = lcc77_anim_look(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00);
                } else {
                    shape = lcc77_anim_step(frame, slot, k_anim_lo_lf900, k_anim_hi_lfa00, NULL);
                }
                if (shape) {
                    oam_full = lcc77_check_emit_forward(frame, nmi, slot, shape, cbs) ? 1u : 0u;
                }
            }
            /* Slot 0 (LCD8D): $AA&$04 set → peek, clear → tick (teleport-in). */
            if (!oam_full) {
                if (nmi->zaa & 0x04u) {
                    shape = lcc77_anim_look(frame, 0u, k_anim_lo_lf900, k_anim_hi_lfa00);
                } else {
                    shape = lcc77_anim_step(frame, 0u, k_anim_lo_lf900, k_anim_hi_lfa00, NULL);
                }
                if (shape) {
                    oam_full = lcc77_check_emit_forward(frame, nmi, 0u, shape, cbs) ? 1u : 0u;
                }
            }

            frame->z0c_sprite_lo = frame->z06_oam_idx;
        }
    }

    /* LCCE5: zone 1 (Flash Man) → Y-flip all sprites in [z0d_sprite_hi, z0c_sprite_lo) */
    mm2_zone1_yflip_lcce5(frame);

    /* Close the spill session.  spr_spill has to be scoped to THIS scan and no
     * further: the same emit helpers (LCD97, LCF41, LCFA8, the LCCDB
     * continuation) are also reachable from outside LCC77, and a leftover flag
     * there would both misroute their OAM writes and suppress the slot-0 blink
     * decrement they are supposed to make.  (Measured: clearing it here did NOT
     * move the f41757 divergence -- that one was lcc77_anim_peek retiring
     * slots.  This is hardening against a leak that has not bitten, not a fix
     * for one that did.)  The spill CONTENT (oam_extra_len) stays: the renderer
     * still needs it. */
    frame->spr_spill = 0u;

    /* Port: an MM1 stage's own enemies, after MM2's (mm1_objects.inc). */
    mm1_objects_draw(frame, nmi);
    /* Port: BOSS GAUNTLET's exit door, drawn where it is (§12). */
    if (frame->ga_boss_override != 0u) { mm2_ga_draw_exit(frame); }
}

/* ---------------------------------------------------------------------------
 * LCCDB ($CCDB, fixed bank) — OAM-sprite hide continuation.
 * Called after LCC77 exit: if carry_set skip dec-BPL loop; else decrement
 * z2b_spawn_timer, calling mm2_anim_tick_forward_lcde7 per slot while >= 0;
 * when loop exits normally saves OAM cursor; then runs LCCE5 (zone-1 y-flip).
 * Home_Bankswitch to $0E at end is a no-op in the C model.
 * ---------------------------------------------------------------------------*/
void mm2_oam_sprite_hide_lccdb(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *nmi_io, bool carry_set)
{
    if (frame == NULL || nmi == NULL) {
        return;
    }
    (void)nmi_io; /* Home_Bankswitch $0E is a no-op in the C model */

    if (!carry_set) {
        bool done = false;
        /* dec $2B; bpl $CCD8 loop — runs while z2b_spawn_timer >= 0 */
        frame->z2b_spawn_timer = (uint8_t)(frame->z2b_spawn_timer - 1u);
        while ((int8_t)frame->z2b_spawn_timer >= 0) {
            /* jsr LCDE7: advance anim for this slot; carry = shape visible */
            if (mm2_anim_tick_forward_lcde7(frame, nmi,
                                             frame->z2b_spawn_timer, NULL)) {
                done = true;
                break;
            }
            frame->z2b_spawn_timer = (uint8_t)(frame->z2b_spawn_timer - 1u);
        }
        /* lda $06; sta $0C — save OAM cursor as sprite-window end */
        if (!done) {
            frame->z0c_sprite_lo = frame->z06_oam_idx;
        }
    }
    /* LCCE5: zone-1 y-flip (also handles bankswitch-free non-zone-1 path) */
    mm2_zone1_yflip_lcce5(frame);
}

/* ---------------------------------------------------------------------------
 * LF160 ($F160) — spawn secondary object (projectile/explosion)
 * Calls LD77C (fixed bank) to init the slot, then copies position from the
 * source slot ($2B = z2b_spawn_timer) into the destination (second-set arrays).
 * The real LD77C body (mm2_object_init_ld77c) is fixed-bank and is defined
 * further down beside its init tables (LD805..LDA22); see
 * mm2_sec_obj_type_init_ld753.
 * ---------------------------------------------------------------------------
 */
void mm2_spawn_projectile_lf160(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t type_a,
    uint8_t slot_x,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t src, dst;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* Lag accounting: object creation (LD77C init + array copies + type
     * dispatch) is a heavy one-time cost that drives the lava-burst lag. */
    mm2_lag_cyc_charge(1000u);

    /* jsr LD77C: fixed-bank object-type slot init */
    mm2_object_init_ld77c(frame, nmi, type_a, slot_x, cbs);

    dst = slot_x;                    /* txa / tay → Y = dst */
    src = frame->z2b_spawn_timer;    /* ldx $2B → X = source slot */

    /* ROM addresses the source via $2B, the physical slot. During the L925B
     * enemy loop $2B = 16+slot, so $0420,x / $0460,x / ... land in the +$10
     * ("secondary") region — i.e. the spawning enemy's own arrays. The C port
     * splits that region into the obj_2_* arrays, so when the dispatcher is
     * running the secondary set we must source from those, not the primary
     * ($0420/$0460/...) arrays. obj_dispatch_secondary flags the active pool;
     * the primary-context callers (e.g. the $7D death projectile) run with it
     * cleared and keep sourcing from Mega Man's primary arrays. */
    if (frame->obj_dispatch_secondary != 0u) {
        /* lda $0420,X (=$0430+src) / and #$40 / ora $0430,Y / sta $0430,Y */
        frame->obj_hp_0430[dst] = (uint8_t)(
            (frame->obj_hp_0430[src] & 0x40u) | frame->obj_hp_0430[dst]);

        /* Copy position: secondary source → destination second-set */
        frame->obj_2_x_lo_0490[dst]   = frame->obj_2_x_lo_0490[src];   /* $0490,X → $0490,Y */
        frame->obj_2_x_hi_0470[dst]   = frame->obj_2_x_hi_0470[src];   /* $0470,X → $0470,Y */
        frame->obj_2_x_page_0450[dst] = frame->obj_2_x_page_0450[src]; /* $0450,X → $0450,Y */
        frame->obj_2_y_lo_04d0[dst]   = frame->obj_2_y_lo_04d0[src];   /* $04D0,X → $04D0,Y */
        frame->obj_2_y_hi_04b0[dst]   = frame->obj_2_y_hi_04b0[src];   /* $04B0,X → $04B0,Y */
    } else {
        /* lda $0420,X / and #$40 / ora $0430,Y / sta $0430,Y
         * Copy facing bit from source flags into destination attr */
        frame->obj_hp_0430[dst] = (uint8_t)(
            (frame->obj_flags_0420[src] & 0x40u) | frame->obj_hp_0430[dst]);

        /* Copy position: primary source first-set → destination second-set */
        frame->obj_2_x_lo_0490[dst]   = frame->obj_x_lo_0480[src];   /* $0480,X → $0490,Y */
        frame->obj_2_x_hi_0470[dst]   = frame->obj_x_hi_0460[src];   /* $0460,X → $0470,Y */
        frame->obj_2_x_page_0450[dst] = frame->obj_x_page_0440[src]; /* $0440,X → $0450,Y */
        frame->obj_2_y_lo_04d0[dst]   = frame->obj_y_lo_04c0[src];   /* $04C0,X → $04D0,Y */
        frame->obj_2_y_hi_04b0[dst]   = frame->obj_y_hi_04a0[src];   /* $04A0,X → $04B0,Y */
    }
    /* clc: no carry side-effect needed in C */
}

/* ---------------------------------------------------------------------------
 * LC393 ($C393) — scatter-explosion spawn helper (called by LC10B)
 * Spawns 12 type-$25 explosion objects at slots 2-13, each at player position
 * (slot 0) but with individual velocity vectors from ROM tables.
 * ---------------------------------------------------------------------------
 */
static const uint8_t k_expl_y_lc1d8[8]       = { 0xF8u, 0x08u, 0xFBu, 0x05u, 0x00u, 0x00u, 0x05u, 0xFBu };
static const uint8_t k_expl_x_lc1e0[8]       = { 0x00u, 0x00u, 0xFBu, 0x05u, 0xFBu, 0x08u, 0xFBu, 0x05u };
static const uint8_t k_expl_xp_lc1e8[8]      = { 0x00u, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u, 0xFFu, 0x00u };
/* 12 B, from the player's assets (MM2_ETBL_LC393_XVEL_LO); bound in fl_bind_tables. */
static const uint8_t *k_lc393_xvel_lo;
/* 12 B, from the player's assets (MM2_ETBL_LC393_XVEL_HI); bound in fl_bind_tables. */
static const uint8_t *k_lc393_xvel_hi;
/* 12 B, from the player's assets (MM2_ETBL_LC393_YVEL_LO); bound in fl_bind_tables. */
static const uint8_t *k_lc393_yvel_lo;
/* 12 B, from the player's assets (MM2_ETBL_LC393_YVEL_HI); bound in fl_bind_tables. */
static const uint8_t *k_lc393_yvel_hi;
/* 12 B, from the player's assets (MM2_ETBL_LC393_FLAGS_LC41B); bound in fl_bind_tables. */
static const uint8_t *k_lc393_flags_lc41b;

void mm2_scatter_explosion_spawn_lc393(MM2FrameState *frame)
{
    /* lda $0440 → $09 (player X page), lda $0460 → $08 (player X hi),
     * lda $04A0 → $0A (player Y hi) — stored locally in C */
    uint8_t px_page = frame->obj_x_page_0440[0];
    uint8_t px_hi   = frame->obj_x_hi_0460[0];
    uint8_t py_hi   = frame->obj_y_hi_04a0[0];
    uint8_t slot, y;

    /* ldx #$0D / ldy #$0B: X=13→2, Y=11→0 */
    for (slot = 13u, y = 11u; ; slot--, y--) {
        frame->obj_flags_0420[slot] = (uint8_t)(0x80u | k_lc393_flags_lc41b[y]);
        frame->obj_type_0400[slot]  = 0x25u;
        frame->obj_x_page_0440[slot]= px_page;
        frame->obj_x_hi_0460[slot]  = px_hi;
        frame->obj_y_hi_04a0[slot]  = py_hi;
        frame->obj_xvel_lo_0620[slot] = k_lc393_xvel_lo[y];
        frame->obj_xvel_hi_0600[slot] = k_lc393_xvel_hi[y];
        frame->obj_yvel_lo_0660[slot] = k_lc393_yvel_lo[y];
        frame->obj_yvel_hi_0640[slot] = k_lc393_yvel_hi[y];
        frame->obj_draw_0680[slot]    = 0u;
        frame->obj_anim_06a0[slot]    = 0u;
        if (slot == 2u) break;
    }
}

/* ---------------------------------------------------------------------------
 * LC10B ($C10B) — boss-clear animation + stage-exit sequencer
 * ---------------------------------------------------------------------------
 */
/* LC10B's per-spark store ($C126..$C15F), for slots 15 then 14.  See the carry
 * note at the call site: the three position adds are ONE chained addition. */
static void lc10b_spawn_spark(MM2FrameState *frame, uint8_t slot, uint8_t tbl_x)
{
    unsigned t;
    uint8_t carry;

    frame->obj_type_0400[slot]  = 0x25u;   /* lda #$25 / sta $040E,y */
    frame->obj_flags_0420[slot] = 0x80u;   /* lda #$80 / sta $042E,y */

    t = (unsigned)frame->obj_x_hi_0460[0] + k_expl_x_lc1e0[tbl_x];   /* clc; adc */
    frame->obj_x_hi_0460[slot] = (uint8_t)t;
    carry = (uint8_t)(t >> 8);

    t = (unsigned)frame->obj_x_page_0440[0] + k_expl_xp_lc1e8[tbl_x] + carry;
    frame->obj_x_page_0440[slot] = (uint8_t)t;
    carry = (uint8_t)(t >> 8);

    t = (unsigned)frame->obj_y_hi_04a0[0] + k_expl_y_lc1d8[tbl_x] + carry;
    frame->obj_y_hi_04a0[slot] = (uint8_t)t;

    frame->obj_anim_06a0[slot]   = 1u;     /* lda #$01 / sta $06AE,y */
    frame->obj_xvel_lo_0620[slot] = 0u;    /* lda #$00 / sta $062E,y */
    frame->obj_xvel_hi_0600[slot] = 0u;    /*            sta $060E,y */
    frame->obj_yvel_lo_0660[slot] = 0u;    /*            sta $066E,y */
    frame->obj_yvel_hi_0640[slot] = 0u;    /*            sta $064E,y */
    frame->obj_draw_0680[slot]    = 0u;    /*            sta $068E,y */
}

void mm2_stage_restart_lc10b(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs
) {
    uint8_t iter, tbl_x, fd;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* lda #$41 / jsr Home_TrackQueuePush */
    mm2_track_queue_push_lc051(frame, 0x41u);
    /* lda #$FF / jsr Home_TrackQueuePush */
    mm2_track_queue_push_lc051(frame, 0xFFu);

    /* lda $2C / bne LC17E */
    if (frame->z2c_stage_clear == 0u) {
        /* ── Explosion spawn phase (z2c == 0) ── */
        frame->z36_seq_ctr = 0u;

        for (iter = 0u; iter < 16u; iter++) {
            /* and #$01 / bne LC166: odd iter → skip spawn */
            if ((iter & 1u) == 0u) {
                /* Spawn type-$25 at slots 14 and 15.
                 *
                 * $C130: clc
                 *        lda $0460 / adc $C1E0,x / sta $046E,y   x_hi
                 *        lda $0440 / adc $C1E8,x / sta $044E,y   x_page
                 *        lda $04A0 / adc $C1D8,x / sta $04AE,y   y_hi
                 *
                 * ONE carry chain across all three: the page add takes the
                 * carry out of the x_hi add and the Y add takes the carry out
                 * of the page add.  Adding them independently put a spark on
                 * the wrong page, where the off-screen cull killed it --
                 * metalmanDiff f10839, where slot $0F vanished on every spawn
                 * pass from iteration 2 on while the ROM's lived its full life.
                 * The CLC is INSIDE the Y loop, so each slot starts clean. */
                tbl_x = (uint8_t)(iter & 0x07u);  /* lda $36 / and #$07 / tax */
                /* ldy #$01 / loop Y=1,0 → slots 15,14 */
                lc10b_spawn_spark(frame, 15u, tbl_x);
                /* Slot 14 (Y=0, X advances by 1): */
                tbl_x = (uint8_t)((tbl_x + 1u) & 0x07u);
                lc10b_spawn_spark(frame, 14u, tbl_x);
            }
            /* jsr LC352 */
            frame->z36_seq_ctr = iter;
            mm2_game_frame_lc352(frame, nmi, nmi_io, cbs);
        }
        /* lsr $042E / lsr $042F: deactivate slots 14 and 15 */
        frame->obj_flags_0420[14] = (uint8_t)(frame->obj_flags_0420[14] >> 1);
        frame->obj_flags_0420[15] = (uint8_t)(frame->obj_flags_0420[15] >> 1);
        /* jsr LC393: scatter 12 explosions at slots 2-13 */
        mm2_scatter_explosion_spawn_lc393(frame);
        /* lda #$A0 → 160 LC352 iterations for the z2c==0 path */
        frame->z36_seq_ctr = 0xA0u;
    } else {
        /* z2c != 0 (already-beaten path): LC17E / lda #$E0 → 224 iterations */
        frame->z36_seq_ctr = 0xE0u;
    }

    /* LC180/LC182: loop frame->z36_seq_ctr times, shifting out slot-0 active bit */
    do {
        /* lsr $0420: bit7 of slot-0 flags shifts right each frame */
        frame->obj_flags_0420[0] = (uint8_t)(frame->obj_flags_0420[0] >> 1);
        /* jsr LC352 */
        mm2_game_frame_lc352(frame, nmi, nmi_io, cbs);
        frame->z36_seq_ctr--;
    } while (frame->z36_seq_ctr != 0u);

    /* lda #$10 / sta $2000 → zppu_ctrl = $10 */
    nmi->zppu_ctrl = 0x10u;
    /* lda #$06 / sta $2001 → zppu_mask = $06 */
    nmi->zppu_mask = 0x06u;

    /* lda $2A / and #$07 / jsr Home_Bankswitch → zone-bank room lookup */
    /* LC1A2/LC1AC: `stx $B0` — the checkpoint room/segment index, computed by
     * comparing the player x-page ($0440) against the $BB07 threshold table.
     * $B0 (frame->zb0_room_index) is what the L80AB respawn reads (LC4CD room
     * load + the $BB00 teleport-landing table), so it must be updated here —
     * NOT nmi->zb0_mode, which is the separate LC1F0 game-mode register. */
    if (cbs != NULL && cbs->room_assign_bb07 != NULL) {
        frame->zb0_room_index = cbs->room_assign_bb07(frame, nmi, cbs->user);
    }
    /* Port: in an MM1 stage the checkpoint counts from MM1's own screens
     * (7:C2D4/C2E0), which in Wily 1-3 are not the respawn screen that
     * $BB07 also holds.  Only in MM1 zones. */
    if (mm2_zone_mm1_stage(frame) != 0u && frame->collision_bank_16k != NULL &&
        frame->collision_bank_16k[MM1_PB_OFFSET + MM1_PB_MAGIC] == MM1_PB_MAGIC_VALUE) {
        const uint8_t *act = &frame->collision_bank_16k[MM1_PB_OFFSET + MM1_PB_CKPT_ACTIVE];
        uint8_t xp = frame->obj_x_page_0440[0];
        frame->zb0_room_index = (xp < act[0]) ? 0u : (xp < act[1]) ? 1u : 2u;
    }
    /* ldx #$FF / txs: reset stack (no-op in C) */

    /* lda #$0E / jsr Home_Bankswitch → back to fixed bank */
    /* dec $A8: player LIVES counter (misnamed za8_boss_ctr).  On death this
     * loses a life; while lives remain the ROM jmps to L80AB (checkpoint
     * respawn), and only at 0 lives falls through to the game-over sequence. */
    frame->za8_boss_ctr--;
    if (frame->za8_boss_ctr != 0u) {
        /* bne LC1D5 → jmp L80AB: lives remain, respawn at checkpoint */
        if (cbs != NULL && cbs->more_bosses_l80ab != NULL) {
            cbs->more_bosses_l80ab(frame, nmi, cbs->user);
        }
        return;
    }

    /* $A8 == 0: last boss cleared → game-ending sequence */
    frame->za7_ending = 0u;  /* lda #$00 / sta $A7 */

    /* lda #$0D / jsr Home_Bankswitch / jsr L800C / lda #$0E / jsr Home_Bankswitch */
    fd = 0u;
    if (cbs != NULL && cbs->game_ending_l800c != NULL) {
        fd = cbs->game_ending_l800c(frame, nmi, cbs->user);
    }

    /* lda $FD / bne LC1D2: FD!=0 → L8072; FD==0 → L8088 */
    if (fd != 0u) {
        /* jmp L8072 */
        if (cbs != NULL && cbs->game_alt_l8072 != NULL) {
            cbs->game_alt_l8072(frame, nmi, cbs->user);
        }
    } else {
        /* jmp L8088 */
        if (cbs != NULL && cbs->game_cont_l8088 != NULL) {
            cbs->game_cont_l8088(frame, nmi, cbs->user);
        }
    }
}

/* ---------------------------------------------------------------------------
 * L925B ($925B, bank $0E): bankswitched object-type dispatcher
 *
 * ROM: bank14 $925B-$92EF (dispatch loop + tables $92F0/$9370/$93F0/$9470/$947F)
 *
 * Dispatch tables decoded from bank 14:
 *   $92F0[64]: normal-mode handler address lo-bytes (type → L92F0[type])
 *   $9370[64]: normal-mode handler address hi-bytes  (type → L9370[type])
 *   $93F0[64]: boss-mode variant selector (0=use normal handler, 1-8=boss variant)
 *   $9470[8]:  boss handler address lo-bytes (variant-1 → L9470[variant-1])
 *   $947F[8]:  boss handler address hi-bytes (variant-1 → L947F[variant-1])
 *              Boss handler addresses are fixed-bank ($EDB5–$EFB3); modelled as
 *              obj_boss_handler callback.
 * ---------------------------------------------------------------------------*/

/* Boss-mode variant selector: L93F0 in bank 14.
 * Index by object type (0-63). 0 = fall through to normal handler;
 * 1-8 = boss variant (passed to obj_boss_handler as boss_variant param). */
/* 128 B, from the player's assets (MM2_ETBL_L93F0_BOSS_SELECTOR); bound in fl_bind_tables. */
static const uint8_t *k_l93f0_boss_selector;

void mm2_object_update_l925b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs)
{
    int s;
    uint8_t mode;

    /* L925B processes the secondary object set B (ROM X=16..31: enemies). Mark
     * it so the shared step/cull routines clear the set-B active byte
     * (obj_hp_0430) — the field this dispatcher and the sprite renderer key
     * "alive" off — rather than the set-A byte (obj_flags_0420). */
    frame->obj_dispatch_secondary = 1u;

    /* sec; lda $0460; sbc $1F; sta $2D
     * Player X hi relative to scroll X lo. Written before handler loop so
     * per-type handlers can read z2d_player_rel_x to compute distances. */
    frame->z2d_player_rel_x =
        (uint8_t)(frame->obj_x_hi_0460[0] - frame->z1f_scroll_x_lo);

    mode = nmi->zaa;

    if (mode == 0u || mode == 0x04u) {
        /* --- Normal dispatch path (L926B): lda $AA == 0 or == 4 --- */
        for (s = 0; s < 16; s++) {
            /* stx $2B: ROM records the current physical slot (16+s) in $2B so
             * that any LF160 spawn during this handler sources its position
             * from the dispatching object. The C port keeps z2b_spawn_timer as
             * a logical 0..15 index; obj_dispatch_secondary (=1 here) tells
             * LF160 to read the secondary pool. Omitting this made spawns
             * default to the stale slot 0 (Mega Man's coordinates). */
            frame->z2b_spawn_timer = (uint8_t)s;
            /* lda $0420,X (effective: $0430+s) bpl skip (bit7=0 → inactive) */
            if (!(frame->obj_hp_0430[s] & 0x80u)) {
                frame->port_freeze_b[s] = 0u;     /* port: a freeze ends with its enemy */
                continue;
            }
            /* Hardcore extra passes are type-filtered: the world pass skips
             * Quick Man's beams, the beam pass runs only them.  Zero on every
             * normal frame, so the ROM path is untouched. */
            if (frame->hc_pass_filter != 0u) {
                bool is_beam = (frame->obj_2_type_0410[s] == MM2_HC_BEAM_TYPE);
                if (frame->hc_pass_filter == 1u && is_beam)  { continue; }
                if (frame->hc_pass_filter == 2u && !is_beam) { continue; }
            }
            /* Lag accounting: charge this secondary object's AI-dispatch cost
             * (secondary state byte aliases obj_size_04f0). */
            mm2_lag_cyc_charge(mm2_ai_cyc(frame->obj_2_type_0410[s],
                                          frame->obj_size_04f0[s]));
            /* sec; lda $0460,X (→ obj_2_x_hi_0470[s]); sbc $1F; sta $2E
             * lda $0440,X (→ obj_2_x_page_0450[s]); sbc $20; sta $2F
             * The ROM chains the two sbc's: $2F takes the borrow from the $2E
             * subtract, i.e. z2e:z2f is the low:high byte of the 16-bit subtract
             * (obj_page:obj_hi) - (scroll_hi:scroll_lo). Computing $2F as a bare
             * 8-bit page-difference (without the borrow) falsely flags on-screen
             * enemies entering from the right (obj one page ahead, hi < scroll_lo)
             * as off-screen, so their stationary-cull (LEFB3) fires immediately. */
            {
                uint16_t rel16 = (uint16_t)(
                    (uint16_t)(((uint16_t)frame->obj_2_x_page_0450[s] << 8) | frame->obj_2_x_hi_0470[s])
                  - (uint16_t)(((uint16_t)frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
                frame->z2e_obj_rel_x = (uint8_t)rel16;
                frame->z2f_lock = (uint8_t)(rel16 >> 8);
            }
            /* ldy $0400,X (→ obj_2_type_0410[s]); lookup L92F0[y]/L9370[y];
             * PHA $92 / PHA $98 / jmp (L0008)  →  handler returns to L9299 loop step.
             * In C: call obj_update_handler(frame, nmi, slot, user).
             * Port: an enemy frozen by MM1's Ice Slasher (M5) stands still as
             * Time Stopper's variant-1 enemies do (LEFB3: contact, damage and
             * the off-screen cull, no AI).  0 in a stock run. */
            if (frame->port_freeze_b[s] != 0u) {
                frame->port_freeze_b[s]--;
                (void)mm2_object_step_lefb3(frame, nmi, (uint8_t)s, cbs);
            } else if (cbs != NULL && cbs->obj_update_handler != NULL) {
#ifdef MM2_AUDIT_SHAREDVEL
                /* Audit: a secondary handler must never touch the SHARED
                 * velocity arrays (those are primary-slot storage; secondary
                 * velocity lives in obj_hitbox_* via the v_* accessors).  Flag
                 * any change so an un-migrated mover — or a new one — is caught
                 * immediately instead of via a replay divergence.  See
                 * `make audit-secondary-velocity`. */
                uint8_t _sv[4][16]; int _i;
                for (_i = 0; _i < 16; _i++) {
                    _sv[0][_i] = frame->obj_xvel_hi_0600[_i];
                    _sv[1][_i] = frame->obj_xvel_lo_0620[_i];
                    _sv[2][_i] = frame->obj_yvel_hi_0640[_i];
                    _sv[3][_i] = frame->obj_yvel_lo_0660[_i];
                }
                cbs->obj_update_handler(frame, nmi, (uint8_t)s, cbs->user);
                for (_i = 0; _i < 16; _i++) {
                    if (_sv[0][_i] != frame->obj_xvel_hi_0600[_i] ||
                        _sv[1][_i] != frame->obj_xvel_lo_0620[_i] ||
                        _sv[2][_i] != frame->obj_yvel_hi_0640[_i] ||
                        _sv[3][_i] != frame->obj_yvel_lo_0660[_i]) {
                        fprintf(stderr, "SHAREDVEL f=%lu handler=%02X wrote_slot=%d slot_type=%02X%s\n",
                                g_mm2_dbg_frame,
                                frame->obj_2_type_0410[s], _i, frame->obj_2_type_0410[_i],
                                (_i < 2) ? "  *** PRIMARY-SLOT CLOBBER (player/boss) ***" : "");
                    }
                }
#else
                cbs->obj_update_handler(frame, nmi, (uint8_t)s, cbs->user);
#endif
            }
        }
    } else {
        /* --- Boss dispatch path (L92A2): lda $AA != 0 and != 4 --- */
        for (s = 0; s < 16; s++) {
            /* stx $2B (see normal-path note above). */
            frame->z2b_spawn_timer = (uint8_t)s;
            /* lda $0420,X (→ obj_hp_0430[s]) bpl skip */
            if (!(frame->obj_hp_0430[s] & 0x80u)) {
                continue;
            }
            /* Lag accounting: charge this secondary object's AI-dispatch cost. */
            mm2_lag_cyc_charge(mm2_ai_cyc(frame->obj_2_type_0410[s],
                                          frame->obj_size_04f0[s]));
            /* sec; lda $0460,X; sbc $1F; sta $2E
             * lda $0440,X; sbc $20; sta $2F  (chained sbc → 16-bit subtract) */
            {
                uint16_t rel16 = (uint16_t)(
                    (uint16_t)(((uint16_t)frame->obj_2_x_page_0450[s] << 8) | frame->obj_2_x_hi_0470[s])
                  - (uint16_t)(((uint16_t)frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo));
                frame->z2e_obj_rel_x = (uint8_t)rel16;
                frame->z2f_lock = (uint8_t)(rel16 >> 8);
            }

            {
                /* ldy $0400,X → type; lda L93F0,y → boss variant */
                uint8_t type    = frame->obj_2_type_0410[s];
                uint8_t variant = (type < 128u) ? k_l93f0_boss_selector[type] : 0u;

                if (variant != 0u) {
                    /* L92D8: tay; dey → variant-1; jmp (L9470[variant-1]).  The
                     * two most common boss-mode variants are the null steppers
                     * LEFB3 ($EFB3, variant 1) and LEFAF ($EFAF, variant 2):
                     * they freeze the enemy in place but still run the off-screen
                     * cull, so a frozen enemy that scrolls away is despawned
                     * (e.g. Mole drills during the Time Stopper).  Skipping them
                     * left frozen enemies stuck on screen forever. */
                    if (variant == 1u) {
                        (void)mm2_object_step_lefb3(frame, nmi, (uint8_t)s, cbs);
                    } else if (variant == 2u) {
                        (void)mm2_object_step_lefaf(frame, nmi, (uint8_t)s, cbs);
                    } else if (cbs != NULL && cbs->obj_boss_handler != NULL) {
                        cbs->obj_boss_handler(frame, nmi, (uint8_t)s, variant, cbs->user);
                    }
                } else {
                    /* L93F0[type] == 0: fall through to normal handler (L92F0/L9370). */
                    if (cbs != NULL && cbs->obj_update_handler != NULL) {
                        cbs->obj_update_handler(frame, nmi, (uint8_t)s, cbs->user);
                    }
                }
            }
        }
    }

    /* Restore primary context: the secondary set is done, so player physics
     * (e.g. the L8A84 floor-probe bubble spawn) and any later LF160 spawn must
     * source from the primary player slot, not the empty secondary slot 0. */
    frame->obj_dispatch_secondary = 0u;

    /* Port: an MM1 stage's own enemies (mm1_objects.inc).  While MM2's Time
     * Stopper holds its enemies (mode $AA not 0/4), MM1's are held too: they
     * spawn and animate but do not move or act (M5). */
    if (mode == 0u || mode == 0x04u) { mm1_objects_step(frame, nmi, cbs); }
    else { mm1_objects_step_ex(frame, nmi, cbs, 1u, 0u, 1u); }
}

/* ---------------------------------------------------------------------------
 * L84EE ($84EE, bank $0E): per-iteration stage-load init (LC819 only)
 *
 * ROM listing (bank14_labeled.s, L84EE):
 *   lda $AA       ; check player-alive flag
 *   and #$04
 *   beq L84F5     ; zaa & 4 == 0 → proceed
 *   rts           ; zaa & 4 != 0 → return immediately
 * L84F5:
 *   lda #$00
 *   sta $37       ; z37_boss_dir = 0
 *   ldx $2C       ; phase = z2c_stage_clear
 *   lda L8783,x   ; lo-byte of state handler
 *   sta $0008
 *   lda L878F,x   ; hi-byte of state handler
 *   sta $09
 *   jmp ($0008)   ; dispatch to state handler (returns via rts to LC819)
 *
 * State handler table L8783/L878F (bank14, 12 valid entries $00-$0B):
 *   $00→$8508  $01→$8545  $02→$8546  $03→$8569  $04→$85A6  $05→$85D3
 *   $06→$85FB  $07→$868C  $08→$868C  $09→$86BC  $0A→$86BC  $0B→$8776
 * Modelled as cbs->stage_load_handler(frame, nmi, phase, user).
 * ---------------------------------------------------------------------------*/

void mm2_stage_init_l84ee(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2GameFrameCallbacks *cbs)
{
    /* $23/$25/$27 are single zero-page bytes in the ROM, shared between the
     * NMI joypad read (LC07F/LD0D7, canonical copy in MM2ResetNmiState) and
     * the player-control state machine (which reads them from MM2FrameState).
     * The C port split them across two structs, so mirror the NMI copy into
     * the frame view here — the single per-frame entry point that both the
     * gameplay loop and the SDL/harness stage-load callbacks route through —
     * before the state machine consumes them. */
    if (frame != NULL && nmi != NULL) {
        if (getenv("MM2_GA_JOY3") != NULL) {
            static unsigned nk;
            if (nk++ < 2000u && (nk % 200u) == 0u) {
                fprintf(stderr, "MIRROR loop=%u NMIjoy=%02X -> z23\n",
                        frame->dbg_loop_tag, nmi->zjoy1_pressed);
            }
        }
        frame->z23_joy1       = nmi->zjoy1_pressed;        /* $23 live */
        frame->z25_joy1_prev  = nmi->zjoy1_pressed_frame;  /* $25 prev-frame */
        frame->z27_anim_phase = nmi->zjoy1_pressed_bits;   /* $27 new-press edges */
    }

    /* lda $AA; and #$04; beq L84F5; rts */
    if (nmi->zaa & 0x04u) {
        return;
    }

    /* lda #$00; sta $37 — clears the single ROM byte $37 (frame->z37_boss_dir,
     * the scroll/exit direction).  Clearing it here every LC819 iteration is
     * what stops a stale z37=3 (set by the boss-approach physics in L8B83) from
     * surviving across a stage transition and driving L8278 → z2c=1 → endless
     * stage-restart on re-entry (player never materialises). */
    frame->z37_boss_dir = 0u;

    /* ldx $2C; lookup L8783[x]/L878F[x]; jmp (L0008) → state handler → rts */
    if (cbs != NULL && cbs->stage_load_handler != NULL) {
        cbs->stage_load_handler(frame, nmi, frame->z2c_stage_clear, cbs->user);
    }
}

/* ---------------------------------------------------------------------------
 * L82C8 ($82C8, bank14) — clear the scroll/exit direction byte $37.
 * ROM: lda #$00 / sta $37 / rts
 * $37 is the single shared direction byte (frame->z37_boss_dir); value 3 is
 * the boss-defeat exit consumed by L82BB / LC1F0.
 * ---------------------------------------------------------------------------
 */
void mm2_clear_boss_count_l82c8(MM2FrameState *frame)
{
    if (frame == NULL) {
        return;
    }
    frame->z37_boss_dir = 0u;   /* lda #$00 / sta $37 */
}

/* ---------------------------------------------------------------------------
 * L91FA ($91FA, bank14) — copy player (slot 0) position to slot 2,
 * and reset slot 2 draw counter.
 * ROM: lda $0460/sta $0462; lda $0440/sta $0442; lda $04A0/sta $04A2;
 *      lda #$00/sta $0682
 * ---------------------------------------------------------------------------
 */
void mm2_copy_player_pos_to_slot2_l91fa(MM2FrameState *frame)
{
    if (frame == NULL) {
        return;
    }
    frame->obj_x_hi_0460[2]   = frame->obj_x_hi_0460[0];    /* lda $0460 / sta $0462 */
    frame->obj_x_page_0440[2] = frame->obj_x_page_0440[0];  /* lda $0440 / sta $0442 */
    frame->obj_y_hi_04a0[2]   = frame->obj_y_hi_04a0[0];    /* lda $04A0 / sta $04A2 */
    frame->obj_draw_0680[2]   = 0u;                          /* lda #$00 / sta $0682 */
}

/* ---------------------------------------------------------------------------
 * LD43E ($D43E, fixed) — partial or full slot state reset.
 * Zeroes obj_draw_0680, obj_state_04e0, obj_spawn_06c0 for given slot.
 * Also zeroes obj_anim_06a0 when reset_anim_phase is true (carry set in ROM).
 * ROM: bcc [skip_anim] / lda #$00 / sta $06A0,X (anim phase)
 *      [skip_anim]: sta $0680,X / sta $04E0,X / sta $06C0,X / rts
 * ---------------------------------------------------------------------------
 */
void mm2_slot_reset_ld43e(MM2FrameState *frame, uint8_t slot, bool reset_anim_phase)
{
    if (frame == NULL) {
        return;
    }
    if (reset_anim_phase) {
        frame->obj_anim_06a0[slot] = 0u;  /* lda #$00 / sta $06A0,X */
    }
    frame->obj_draw_0680[slot]    = 0u;   /* sta $0680,X */
    frame->obj_state_04e0[slot]   = 0u;   /* sta $04E0,X */
    frame->obj_spawn_06c0[slot]   = 0u;   /* sta $06C0,X */
}

/* ---------------------------------------------------------------------------
 * LDA43 ($DA43): find first inactive secondary object slot.
 * ROM: ldx #$0F; loop: lda $0430,x; bpl found (bit7 clear = inactive);
 *      dex; bpl loop; sec; rts. Found: clc; rts (X = slot).
 * Returns slot index 0-15, or UINT8_MAX when all slots are active.
 * ---------------------------------------------------------------------------*/
static uint8_t lda43_find_free_slot(const MM2FrameState *frame)
{
    int8_t s;
    for (s = 15; s >= 0; s--) {
        if (!(frame->obj_hp_0430[(uint8_t)s] & 0x80u)) {
            return (uint8_t)s;
        }
    }
    return 0xFFu; /* no inactive slot (carry set) */
}

/* ---------------------------------------------------------------------------
 * LEFEE ($EFEE): horizontal facing and distance helper.
 * ROM: lda $0420,x; and #$BF; sta $0420,x  (clear bit6 = facing-right)
 *      sec; lda $2E; sbc $2D; sta $00; bcs done
 *      lda $00; eor #$FF; adc #$01; sta $00  (negate if z2e < z2d)
 *      lda #$40; ora $0420,x; sta $0420,x    (set bit6 = facing right)
 * Precondition: L925B has set frame->z2d_player_rel_x and frame->z2e_obj_rel_x.
 * Side-effect: modifies frame->obj_flags_0420[slot] bit6.
 * Returns: absolute horizontal pixel distance between object and player (0-255).
 * ---------------------------------------------------------------------------*/
uint8_t mm2_facing_dist_lefee(MM2FrameState *frame, uint8_t slot)
{
    uint8_t dist;

    /* and #$BF: clear bit6 (facing-right) */
    MM2_OFLAGS(frame, slot) &= 0xBFu;

    /* Port (WIDE SPAWN): the object's 16-bit X, so one in a wing faces and
     * measures true (the distance capped at $FF). */
    if (frame->port_wide_spawn != 0u) {
        long d = wide_relx(frame, slot) - (long)frame->z2d_player_rel_x;
        if (d < 0L) { MM2_OFLAGS(frame, slot) |= 0x40u; }
        return wide_sat(d);
    }

    /* sec; lda $2E; sbc $2D → diff = z2e_obj_rel_x - z2d_player_rel_x */
    if (frame->z2e_obj_rel_x >= frame->z2d_player_rel_x) {
        /* bcs: no borrow → object is left of (or at) player */
        dist = (uint8_t)(frame->z2e_obj_rel_x - frame->z2d_player_rel_x);
    } else {
        /* borrow: object is right of player; negate and set facing-right bit */
        dist = (uint8_t)(frame->z2d_player_rel_x - frame->z2e_obj_rel_x);
        MM2_OFLAGS(frame, slot) |= 0x40u; /* set bit6 */
    }
    return dist;
}

/* ---------------------------------------------------------------------------
 * LF159 ($F159): spawn secondary object with audio, using first free slot.
 * ROM: pha; jsr LDA43; bcs LF192 (no slot → restore X=$2B, sec, rts);
 *      pla; [fall into LF160: jsr LD77C + copy position from z2b_spawn_timer slot].
 * Returns spawned slot index (0–15) on success; 0xFF when no free slot.
 * ROM: carry-clear = found (Y = slot); carry-set = none (slot == 0xFF).
 * ---------------------------------------------------------------------------*/
uint8_t mm2_spawn_obj_lf159(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    uint8_t type_a,
    const MM2GameFrameCallbacks *cbs)
{
    uint8_t slot;

    if (frame == NULL || nmi == NULL) {
        return 0xFFu;
    }

    /* jsr LDA43: find free secondary slot */
    slot = lda43_find_free_slot(frame);
    if (slot == 0xFFu) {
        /* LF192: no slot available; carry set */
        return 0xFFu;
    }

    /* pla; fall into LF160 */
    mm2_spawn_projectile_lf160(frame, nmi, type_a, slot, cbs);
    return slot; /* carry clear; Y = slot */
}

/* ---------------------------------------------------------------------------
 * LE55A ($E55A, fixed bank) — hazard proximity/damage check.
 *
 * Tests whether object `slot` is within striking distance of the player; if so,
 * either deactivates a special object (type >= $76: pickups / weapon contact,
 * latched through $AD) or subtracts LED5C[type] from player HP ($06C0) and, on
 * HP == 0, runs the death sequence (jmp LC10B = mm2_stage_restart_lc10b); a
 * non-lethal hit applies knockback (LD332) and flips the player to face away
 * from the object.  Real fixed-bank body (structural mirror of LA52D contact).
 *
 * The LC10B death path needs nmi_io, which the object-handler dispatch chain
 * (LEEBA/LEFB3) does not carry; it is reached via cbs->nmi_io (host-populated
 * at cbs-build time, NULL in unit tests → death path skipped).
 * ---------------------------------------------------------------------------*/

/* Proximity hitbox width table indexed by object screen X (256 bytes, fixed bank $D4E4) */
/* 256 B, from the player's assets (MM2_ETBL_LD4E4_WIDTH); bound in fl_bind_tables. */
static const uint8_t *k_ld4e4_width;

/* Proximity hitbox height table, fixed bank $D584, indexed by
 * LD4DF[hitbox_type] + object screen X -- which reaches 0xFF, so the lookup
 * runs 96 bytes PAST the 160-byte table and into the code at $D624
 * (mm2_ld624/mm2_ld627).  That over-read is the ROM's own behaviour and has to
 * be reproduced: at fullPlay2 f91169 the ROM reads $D584+$B0 = $D634 = 0x00 and
 * REJECTS a dy of 6, while a 160-entry table with a fall-back to
 * k_ld4e4_width[idx] returned 0x18 and scored a hit the ROM never scores.
 * Bytes 0..159 are the table; 160..255 are $D624..$D683 verbatim. */
/* 256 B, from the player's assets (MM2_ETBL_LD584_HEIGHT); bound in fl_bind_tables. */
static const uint8_t *k_ld584_height;

/* Player-contact damage per object type (124 entries, fixed bank $ED5C, indexed
 * by obj_type_0400[slot]; only types < $76 reach this table). */
/* 124 B, from the player's assets (MM2_ETBL_LED5C_DAMAGE); bound in fl_bind_tables. */
static const uint8_t *k_led5c_damage;

/* ---------------------------------------------------------------------------
 * MM2_GA_HAZTRACE=<file> — why player/object contact was refused.
 *
 * LE55A is the ONE routine behind both taking damage and collecting an item,
 * so a gauntlet arena where neither works is this function returning early
 * every frame.  It has five ways to do that, and a state dump cannot tell them
 * apart -- hence a histogram per object class (drop / boss / other) plus the
 * CLOSEST approach ever measured, which separates "the check is wrong" from
 * "the object is not where it is drawn".
 * ---------------------------------------------------------------------------*/
static int     mm2_ga_haz_on(void);   /* defined below, with its env cache */
static FILE   *s_hf;
static int     s_opened;
static long    cnt[4][6], n;
static uint8_t mindx[4], mindy[4], lastw[4], lasth[4], lastt[4];
static long    ty_rej[256], ty_touch[256];
static uint8_t ty_mindx[256], ty_w[256], ty_sec[256];
static long    s_haz_frames, s_haz_calls_at_arena;
static uint8_t s_haz_ovr = 0xFFu;

/* Dump the accumulated table.  Called every 500 contact tests, on every arena
 * change (for the arena being LEFT), from a per-frame heartbeat, and at exit --
 * because the question "is LE55A called at all in a chained arena?" cannot be
 * answered by a probe that only prints from inside LE55A. */
static void mm2_ga_haz_dump(const MM2FrameState *frame, const char *why)
{
    static const char *names[4] = { "DROP", "BOSSsec", "othr", "BOSSpri" };
    int c, t, shown = 0;

    if (s_hf == NULL) { return; }
    fprintf(s_hf, "-- [%s] ovr=%02X px=%02X py=%02X z2c=%02X BD=%02X F9=%02X "
                  "HP=%02X cam=%02X:%02X | frames-in-arena=%ld "
                  "tests-in-arena=%ld\n",
            why, frame->ga_boss_override, frame->obj_x_hi_0460[0],
            frame->obj_y_hi_04a0[0], frame->z2c_stage_clear,
            frame->zbd_transition, frame->zf9_player_blink,
            frame->obj_spawn_06c0[0], frame->z20_scroll_x_hi,
            frame->z1f_scroll_x_lo, s_haz_frames, n - s_haz_calls_at_arena);
    for (c = 0; c < 4; c++) {
        if (cnt[c][0] + cnt[c][1] + cnt[c][2] + cnt[c][3] + cnt[c][4] +
            cnt[c][5] == 0L) { continue; }
        fprintf(s_hf, "   %s g2C=%ld gBD=%ld gF9=%ld dxrej=%ld dyrej=%ld "
                      "TOUCH=%ld | closest dx=%02X dy=%02X vs w=%02X h=%02X"
                      " (06E0=%02X)\n",
                names[c], cnt[c][0], cnt[c][1], cnt[c][2], cnt[c][3],
                cnt[c][4], cnt[c][5], mindx[c], mindy[c],
                lastw[c], lasth[c], lastt[c]);
    }
    fprintf(s_hf, "   by type (rej/touch closest-dx w dmg pool):");
    for (t = 0x40; t < 0x80 && shown < 12; t++) {
        if (ty_rej[t] == 0L && ty_touch[t] == 0L) { continue; }
        fprintf(s_hf, " $%02X:%ld/%ld dx=%02X w=%02X dmg=%02X %s", t,
                ty_rej[t], ty_touch[t], ty_mindx[t], ty_w[t],
                (t < 124) ? k_led5c_damage[t] : 0u,
                ty_sec[t] ? "sec" : "pri");
        shown++;
    }
    if (shown == 0) { fprintf(s_hf, " NONE -- no object was contact-tested"); }
    fprintf(s_hf, "\n");
    {
        /* Everything PRESENT, not merely everything contact-tested: an object
         * that was never spawned leaves no trace in the table above, which is
         * exactly the case to tell apart. */
        int k;
        fprintf(s_hf, "   z38=%02X b0=%02X z48=%02X z49=%02X z4c=%02X z4d=%02X\n",
                frame->z38_stage_variant, frame->zb0_room_index,
                frame->z48_tile_right, frame->z49_tile_left,
                frame->z4c_tile_down, frame->z4d_tile_up);
        fprintf(s_hf, "   present sec:");
        for (k = 0; k < 16; k++) {
            if (frame->obj_2_type_0410[k] != 0u || frame->obj_hp_0430[k] != 0u) {
                fprintf(s_hf, " %d:$%02X/%02X@%02X:%02X,%02X", k,
                        frame->obj_2_type_0410[k], frame->obj_hp_0430[k],
                        frame->obj_2_x_page_0450[k],
                        frame->obj_2_x_hi_0470[k],
                        frame->obj_2_y_hi_04b0[k]);
            }
        }
        fprintf(s_hf, "\n   present pri:");
        for (k = 0; k < 16; k++) {
            if (frame->obj_type_0400[k] != 0u || frame->obj_flags_0420[k] != 0u) {
                fprintf(s_hf, " %d:$%02X/%02X", k, frame->obj_type_0400[k],
                        frame->obj_flags_0420[k]);
            }
        }
        fprintf(s_hf, "\n");
    }
    fflush(s_hf);
}

static void mm2_ga_haz_clear(void)
{
    int c, t, st;
    for (c = 0; c < 4; c++) {
        for (st = 0; st < 6; st++) { cnt[c][st] = 0L; }
        mindx[c] = 0xFFu; mindy[c] = 0xFFu;
    }
    for (t = 0; t < 256; t++) { ty_rej[t] = 0L; ty_touch[t] = 0L; ty_mindx[t] = 0u; }
}

static void mm2_ga_haz_probe(const MM2FrameState *frame, uint8_t slot,
                             uint8_t sec, int stage,
                             uint8_t dx, uint8_t dy, uint8_t tbl)
{
    const char *hp;
    uint8_t ty;
    int cls;

    hp = getenv("MM2_GA_HAZTRACE");
    if (hp == NULL || hp[0] == '\0') { return; }
    if (!s_opened) {
        s_opened = 1;
        s_hf = fopen(hp, "w");
        mm2_ga_haz_clear();
    }
    if (s_hf == NULL) { return; }

    /* Counters are PER FIGHT.  Cumulative totals mixed the first arena (where
     * contact demonstrably works) with the chained ones (where the player
     * reports it does not), which is exactly the comparison being made -- so a
     * change of arena clears them. */
    /* Key the arena on $B3 when the gauntlet is not driving, so the same probe
     * can profile a ROM-faithful boss room and be compared against a chained
     * one -- which is how "what does this room normally contain?" gets an
     * answer instead of an argument. */
    {
        uint8_t key = (frame->ga_boss_override != 0u)
                        ? frame->ga_boss_override
                        : (uint8_t)(0x80u | frame->zb3_stage_type);
        if (key != s_haz_ovr) {
            if (s_haz_ovr != 0xFFu) { mm2_ga_haz_dump(frame, "LEAVING"); }
            s_haz_ovr = key;
            s_haz_calls_at_arena = n;
            s_haz_frames = 0;
            mm2_ga_haz_clear();
            fprintf(s_hf, "== ARENA CHANGE -> %02X\n", s_haz_ovr);
            fflush(s_hf);
        }
    }

    ty  = sec ? frame->obj_2_type_0410[slot] : frame->obj_type_0400[slot];
    /* Slot 1 is the boss in EITHER pool: a chained-arena boss is dispatched
     * from L925B (set B), so keying the class on the primary pool alone made
     * the boss invisible to this probe. */
    cls = (ty >= 0x76u && ty <= 0x7Bu) ? 0
        : ((slot == 1u) ? (sec ? 1 : 3) : 2);
    if (stage >= 0 && stage < 6) { cnt[cls][stage]++; }
    if (stage == 3 || stage == 4) {
        lastt[cls] = tbl;
        ty_rej[ty]++;
        ty_w[ty]   = k_ld4e4_width[tbl];
        ty_sec[ty] = sec;
        if (ty_mindx[ty] == 0u || dx < ty_mindx[ty]) { ty_mindx[ty] = dx; }
    }
    if (stage == 5) { ty_touch[ty]++; ty_sec[ty] = sec; }
    if (stage == 3 || stage == 4) {
        if (dx < mindx[cls]) { mindx[cls] = dx; }
        if (dy < mindy[cls]) { mindy[cls] = dy; }
        lastw[cls] = k_ld4e4_width[tbl];
        lasth[cls] = k_ld584_height[tbl];
    }

    if ((++n % 500L) == 0L) { mm2_ga_haz_dump(frame, "periodic"); }
}

/* Per-frame heartbeat: prints even when NOTHING is contact-tested, which is the
 * case this needs to catch.  Also flushes a final table at exit. */
static const MM2FrameState *s_haz_frame;
static void mm2_ga_haz_atexit(void)
{
    if (s_hf != NULL && s_haz_frame != NULL) {
        mm2_ga_haz_dump(s_haz_frame, "FINAL");
    }
}

void mm2_ga_haz_heartbeat(const MM2FrameState *frame)
{
    static int hooked;
    if (!mm2_ga_haz_on() || frame == NULL) { return; }
    if (!s_opened) {
        const char *hp = getenv("MM2_GA_HAZTRACE");
        s_opened = 1;
        s_hf = (hp != NULL) ? fopen(hp, "w") : NULL;
        mm2_ga_haz_clear();
    }
    s_haz_frame = frame;
    if (!hooked) { hooked = 1; atexit(mm2_ga_haz_atexit); }
    {
        uint8_t key = (frame->ga_boss_override != 0u)
                        ? frame->ga_boss_override
                        : (uint8_t)(0x80u | frame->zb3_stage_type);
        if (key != s_haz_ovr) {
            if (s_haz_ovr != 0xFFu) { mm2_ga_haz_dump(frame, "LEAVING"); }
            s_haz_ovr = key;
            s_haz_calls_at_arena = n;
            s_haz_frames = 0;
            mm2_ga_haz_clear();
            if (s_hf != NULL) {
                fprintf(s_hf, "== ARENA CHANGE -> %02X\n", s_haz_ovr);
                fflush(s_hf);
            }
        }
    }
    if ((++s_haz_frames % 240L) == 0L) { mm2_ga_haz_dump(frame, "heartbeat"); }
}

/* The env lookup is cached: LE55A runs thousands of times per frame, and a
 * getenv on every contact test would tax every ROM-parity sweep for the sake
 * of a diagnostic that is off by default. */
static int mm2_ga_haz_on(void)
{
    static int cached = -1;
    if (cached < 0) {
        const char *hp = getenv("MM2_GA_HAZTRACE");
        cached = (hp != NULL && hp[0] != '\0') ? 1 : 0;
    }
    return cached;
}

#define MM2_HAZ_PROBE(f, s, sc, st, dx, dy, tb) \
    do { if (mm2_ga_haz_on()) { \
             mm2_ga_haz_probe((f), (s), (sc), (st), (dx), (dy), (tb)); } } while (0)

void mm2_hazard_check_le55a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t abs_dx, abs_dy;
    uint8_t tbl_y;   /* $06E0,x hitbox-table index */
    uint8_t type;    /* $0400,x object type */
    uint8_t obj_y;   /* $04A0,x object Y-hi */
    uint8_t dmg, old_hp;
    uint8_t sec;     /* obj_dispatch_secondary: 1 → enemy pool B (ROM X=16..31) */

    if (frame == NULL || nmi == NULL) {
        return;
    }
    mm2_lag_cyc_charge(180u);   /* LE55A: player-hazard proximity/damage check */

    /* When invoked from L925B (enemy set B), ROM addresses every `$xx,x` field
     * with X=16..31, which aliases the pool-B arrays ($0400,x→$0410, $04A0,x→
     * $04B0, $06E0,x→$06F0, $0420,x→$0430, $04E0,x→$04F0, $0120,x→$0130,
     * $0110,x→$0120). Select the pool from obj_dispatch_secondary so enemy
     * geometry is read from the slots enemies actually live in. */
    sec = frame->obj_dispatch_secondary;

    frame->z01_hit_flag = 0u;   /* lda #0; sta $01 */

    /* Gate checks: only test contact while gameplay is live. */
    if (frame->z2c_stage_clear == 0u) {
        MM2_HAZ_PROBE(frame, slot, sec, 0, 0u, 0u, 0u); return;   /* $2C */
    }
    if (frame->zbd_transition != 0u) {
        MM2_HAZ_PROBE(frame, slot, sec, 1, 0u, 0u, 0u); return;   /* $BD */
    }
    if (frame->zf9_player_blink != 0u) {
        MM2_HAZ_PROBE(frame, slot, sec, 2, 0u, 0u, 0u); return;   /* $F9 */
    }

    /* MM2_GA_TEST_TOUCH=1: force the boss (primary slot 1) to count as touching
     * the player, skipping both distance rejects.  A recorded tape parks Mega
     * Man at the wall and never closes on the boss, so the harness cannot
     * otherwise exercise object->player damage in a CHAINED arena -- which is
     * the one place the player reports being unhittable. */
    if (frame->ga_boss_override != 0u && slot == 1u) {
        const char *tt = getenv("MM2_GA_TEST_TOUCH");
        if (tt != NULL && tt[0] == '1') { goto forced_contact; }
    }

    /* X distance: abs(z2d_player_rel_x - z2e_obj_rel_x) */
    if (frame->z2d_player_rel_x >= frame->z2e_obj_rel_x) {
        abs_dx = (uint8_t)(frame->z2d_player_rel_x - frame->z2e_obj_rel_x);
    } else {
        abs_dx = (uint8_t)(frame->z2e_obj_rel_x - frame->z2d_player_rel_x);
    }
    /* WIDE SPAWN: an object in a wing would alias onto (or wrap away from)
     * the player in 8 bits -- measure with the pages, capped at $FF. */
    if (frame->port_wide_spawn != 0u) {
        long d = mm2_wide_dx(frame, sec ? (uint8_t)(16u + slot) : slot);
        abs_dx = (uint8_t)(d > 0xFFL ? 0xFFu : (unsigned)d);
    }
    tbl_y = sec ? frame->obj_06f0[slot]                 /* $06E0,x → $06F0,s */
                : frame->obj_screen_x_06e0[slot];       /* ldy $06E0,x */
    if (abs_dx >= k_ld4e4_width[tbl_y]) {
        MM2_HAZ_PROBE(frame, slot, sec, 3, abs_dx, 0xFFu, tbl_y); return;
    }

    /* Y distance: abs(player_y_hi - obj_y_hi) */
    obj_y = sec ? frame->obj_2_y_hi_04b0[slot]          /* $04A0,x → $04B0,s */
                : frame->obj_y_hi_04a0[slot];
    if (frame->obj_y_hi_04a0[0] >= obj_y) {
        abs_dy = (uint8_t)(frame->obj_y_hi_04a0[0] - obj_y);
    } else {
        abs_dy = (uint8_t)(obj_y - frame->obj_y_hi_04a0[0]);
    }
    if (abs_dy >= k_ld584_height[tbl_y]) {
        MM2_HAZ_PROBE(frame, slot, sec, 4, abs_dx, abs_dy, tbl_y); return;
    }

forced_contact:
    MM2_HAZ_PROBE(frame, slot, sec, 5, 0u, 0u, 0u);
    /* ldy $0400,x; cpy #$76; bcs LE5CD */
    type = sec ? frame->obj_2_type_0410[slot]           /* $0400,x → $0410,s */
               : frame->obj_type_0400[slot];
    if (type >= 0x76u) {
        /* LE5CD: special-object (pickup / weapon) contact path. */
        if (frame->zad_pickup_latch != 0u) return;      /* lda $AD; bne LE5EB */
        if (sec) {                                       /* lsr $0420,x → $0430,s */
            frame->obj_hp_0430[slot] =
                (uint8_t)(frame->obj_hp_0430[slot] >> 1);
        } else {
            frame->obj_flags_0420[slot] =
                (uint8_t)(frame->obj_flags_0420[slot] >> 1);
        }
        frame->zad_pickup_latch = type;                  /* sty $AD (y = type) */
        frame->z01_hit_flag++;                           /* inc $01 */
        if (sec) {                                       /* lda $04E0,x → $04F0,s */
            if (frame->obj_size_04f0[slot] != 0u) return;
            frame->obj_0130[slot] = 0xFFu;               /* sta $0120,x → $0130,s */
            *mm2_spawn_gate_0140(frame, frame->obj_dead_0120[slot]) = 0x00u;
            /* ldy $0110,x → $0120,s; lda #0; sta $0140,y */
        } else {
            if (frame->obj_state_04e0[slot] != 0u) return;
            frame->obj_dead_0120[slot] = 0xFFu;          /* lda #$FF; sta $0120,x */
            *mm2_spawn_gate_0140(frame, frame->obj_link_0110[slot]) = 0x00u;
            /* ldy $0110,x; lda #0; sta $0140,y */
        }
        return;
    }

    /* Invincibility (blink) window suppresses damage. */
    if (frame->z4b_blink_ctr != 0u) return;      /* lda $4B; bne LE5CC */

    /* Apply damage: player HP -= LED5C[type]. */
    dmg    = k_led5c_damage[type];
    old_hp = frame->obj_spawn_06c0[0];
    frame->obj_spawn_06c0[0] = (uint8_t)(old_hp - dmg);

    if (old_hp <= dmg) {
        /* LE5A8: HP reached 0 (beq) or underflowed (carry clear) → death. */
        frame->z2c_stage_clear   = 0x00u;
        frame->obj_spawn_06c0[0] = 0x00u;
        /* jmp LC10B — needs nmi_io, reached via host-populated cbs->nmi_io. */
        if (cbs != NULL && cbs->nmi_io != NULL) {
            mm2_stage_restart_lc10b(frame, nmi, cbs->nmi_io, cbs);
        }
        return;
    }

    /* LE5B2: player hit but alive — flip player to face away from object, knockback. */
    {
        uint8_t obj_attr = sec ? frame->obj_hp_0430[slot]   /* $0420,x → $0430,s */
                               : frame->obj_flags_0420[slot];
        frame->obj_flags_0420[0] = (uint8_t)((frame->obj_flags_0420[0] & 0xBFu)
                                  | ((obj_attr & 0x40u) ^ 0x40u));
    }
    frame->zle5ec_geom_slot = mm2_hazard_respawn_init_ld332(frame, nmi);
    frame->z01_hit_flag++;      /* inc $01 */
}

/* ---------------------------------------------------------------------------
 * LE5EC ($E5EC, fixed bank) — player-weapon vs enemy-object collision.
 *
 * Real body (formerly a self-recursing callback stub). Loops four weapon-
 * projectile slots (alternating parity by frame $1C: odd→{9,7,5,3},
 * even→{8,6,4,2}); for each active projectile ($0420 bit7+bit0 set) tests a
 * hitbox overlap against the object being stepped (slot), using the LD4DF
 * base-offset + LD4E4 width + LD584 height tables. On overlap it dispatches by
 * the equipped weapon ($A9, 0-8) to one of eight damage handlers (LE652/LE6AA/
 * LE716/LE772/LE7DB/LE837/LE915/LE8AE; index 6 = the degenerate LE97F helper,
 * Time Stopper). Each handler subtracts a per-object-type damage value from the
 * enemy HP ($06C0); the object is killed (return 1 → caller turns it into an
 * explosion) when HP<=dmg. Non-lethal hits / armored (bit3) / zero-damage
 * contacts run a per-weapon "deflect" side effect on the projectile slot.
 * Damages enemies only — there is NO player-death path, so no nmi_io is needed.
 * ROM: fixed_bank_labeled.s LE5EC..LE986; damage tables LE998..LECE4.
 * ---------------------------------------------------------------------------*/

/* LD4DF ($D4DF, 5 bytes): hitbox-type base offset (type 0-4) added to the
 * object's screen-X to index the LD4E4/LD584 width/height tables. */
static const uint8_t k_ld4df_hitbox_base[5] = {0x00u,0x20u,0x40u,0x60u,0x80u};

/* Per-object-type weapon damage tables (124 entries, indexed by obj type).
 * Bytes verbatim from ROM ($E998..$ED5F). */
/* 124 B, from the player's assets (MM2_ETBL_LE998_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_le998_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEA14_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_lea14_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEA8C_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_lea8c_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEB04_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_leb04_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEB7C_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_leb7c_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEBF4_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_lebf4_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LEC6C_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_lec6c_wdmg;
/* 124 B, from the player's assets (MM2_ETBL_LECE4_WDMG); bound in fl_bind_tables. */
static const uint8_t *k_lece4_wdmg;

/* Shared weapon-hit core for weapons 1-8 (ROM LE97F double via $CB, hit sound
 * $2B, per-slot strike latch $0100, HP subtract). Returns 1 if the object was
 * killed (HP<=dmg); otherwise deactivates the striking projectile slot and
 * returns 0.
 *
 * `secondary` selects which object set the struck target lives in: 0 = pool A
 * (ROM X=0..15, strike latch $0100 / HP $06C0), 1 = pool B enemies (ROM
 * X=16..31, strike latch $0110=obj_link_0110 / HP $06D0=obj_06d0). The striking
 * projectile (wslot) is always a pool-A player weapon. */
static uint8_t le5ec_hit_apply(MM2FrameState *frame, uint8_t slot,
                                uint8_t wslot, uint8_t dmg, uint8_t secondary)
{
    uint8_t old;
    uint8_t *strike = secondary ? &frame->obj_link_0110[slot]
                                 : &frame->obj_0100[slot];
    uint8_t *hp     = secondary ? &frame->obj_06d0[slot]
                                 : &frame->obj_spawn_06c0[slot];
    if (frame->zcb_anim_phase == 0u) {           /* LE97F: asl $00 → x2 damage */
        dmg = (uint8_t)(dmg << 1);
    }
    mm2_track_queue_push_lc051(frame, 0x2Bu);    /* hit sound */
    if (*strike != 0u) {                          /* already struck this frame */
        return 0u;
    }
    (*strike)++;
    old = *hp;
    *hp = (uint8_t)(old - dmg);
    if (old <= dmg) {                            /* HP depleted → object killed */
        *hp = 0u;
        return 1u;
    }
    frame->obj_flags_0420[wslot] = 0u;           /* survived: deactivate weapon */
    return 0u;
}

/* Port (M5): Mega Man's MM1 weapon (mm1obj.fshot, published by the MM1
 * runtime) against the enemy LE5EC is testing, when no MM2 shot overlaps it:
 * the same box test, the damage of the MM2 weapon it borrows, MM2's own hit
 * steps (x2 on Normal, the $2B sound, the strike latch, the HP) -- but no MM2
 * weapon slot to deactivate or deflect: a non-piercing MM1 part is used up,
 * and 0 damage is just the immune sound.  Returns 1 = killed, 0 = hit or
 * bounced, -1 = no MM1 part overlaps. */
static int le5ec_foreign(MM2FrameState *frame, MM2ResetNmiState *nmi, uint8_t slot,
                         uint8_t sec, uint8_t obj_y, uint8_t obj_sx,
                         uint8_t *strike, uint8_t *hp)
{
    Mm1ObjState *o = &frame->mm1obj;
    uint8_t i;
    for (i = 0u; i < o->fshot_n; ++i) {
        const struct Mm1ForeignShot *f = &o->fshot[i];
        uint8_t idx, dx, dy, otype, objbit3, dmg, old;
        if (o->y[f->slot] == 0xF8u) { continue; }        /* used up this frame */
        idx = (uint8_t)(k_ld4df_hitbox_base[f->htype] + obj_sx);
        dx  = (frame->z2e_obj_rel_x >= f->sx) ? (uint8_t)(frame->z2e_obj_rel_x - f->sx)
                                               : (uint8_t)(f->sx - frame->z2e_obj_rel_x);
        if (frame->port_wide_spawn != 0u) { dx = wide_sat(wide_relx(frame, slot) - (long)f->sx); }
        if (dx >= k_ld4e4_width[idx]) { continue; }
        dy  = (obj_y >= f->y) ? (uint8_t)(obj_y - f->y) : (uint8_t)(f->y - obj_y);
        if (dy >= k_ld584_height[idx]) { continue; }

        otype   = sec ? frame->obj_2_type_0410[slot] : frame->obj_type_0400[slot];
        objbit3 = (sec ? frame->obj_hp_0430[slot] : frame->obj_flags_0420[slot]) & 0x08u;
        if (f->col == M1COL_FREEZE) {                    /* MM1's Ice Slasher */
            if (*strike == 0u) { mm2_track_queue_push_lc051(frame, 0x2Bu); }
            *strike = 1u;
            if (sec && nmi->zb1_stage == 0u) { frame->port_freeze_b[slot] = 0xFFu; }
            if (!f->pierce) { o->y[f->slot] = 0xF8u; }
            return 0;
        }
        switch (f->col) {
        case 0u: dmg = k_le998_wdmg[otype]; break;
        case 2u: dmg = k_lea8c_wdmg[otype]; break;
        case 3u: dmg = k_leb04_wdmg[otype]; break;
        case 4u: dmg = k_leb7c_wdmg[otype]; break;
        case 5u: dmg = k_lebf4_wdmg[otype]; break;
        case 7u: dmg = k_lece4_wdmg[otype]; break;
        case 8u: dmg = k_lec6c_wdmg[otype]; break;
        case M1COL_X2: dmg = (uint8_t)((k_le998_wdmg[otype] > 0x7Fu) ? 0xFFu : k_le998_wdmg[otype] * 2u); break;
        case M1COL_X3: dmg = (uint8_t)((k_le998_wdmg[otype] > 0x55u) ? 0xFFu : k_le998_wdmg[otype] * 3u); break;
        default: dmg = 0u; break;
        }
        if (objbit3 != 0u || dmg == 0u) {                /* bounces off */
            if (*strike == 0u) { mm2_track_queue_push_lc051(frame, 0x2Du); }
            *strike = 1u;
            if (!f->pierce) { o->y[f->slot] = 0xF8u; }
            return 0;
        }
        if (frame->zcb_anim_phase == 0u) { dmg = (dmg > 0x7Fu) ? 0xFFu : (uint8_t)(dmg << 1); }
        mm2_track_queue_push_lc051(frame, 0x2Bu);
        if (!f->pierce) { o->y[f->slot] = 0xF8u; }
        if (*strike != 0u) { return 0; }
        (*strike)++;
        old = *hp;
        *hp = (uint8_t)(old - dmg);
        if (old <= dmg) { *hp = 0u; return 1; }
        return 0;
    }
    return -1;
}

uint8_t mm2_wall_check_le5ec(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t obj_y, obj_sx, wslot, start, otype, objbit3;
    uint8_t sec;
    uint8_t *strike, *hp;
    int w;

    (void)cbs; /* LE5EC damages enemy objects only; no player-death path. */

    if (frame == NULL || nmi == NULL) {
        return 0u;
    }
    mm2_lag_cyc_charge(200u);   /* LE5EC: weapon-vs-object collision scan */

    /* The struck target is a pool-B enemy when this step is running the
     * secondary (L925B) dispatch; ROM addresses the enemy at X=16..31 so the
     * $04A0/$06E0/$0400/$0420/$0100/$06C0 reads alias the pool-B rows
     * $04B0/$06F0/$0410/$0430/$0110/$06D0. The scanned projectile slots (w,
     * wslot) are always pool-A player weapons. */
    sec    = frame->obj_dispatch_secondary;
    strike = sec ? &frame->obj_link_0110[slot] : &frame->obj_0100[slot];
    hp     = sec ? &frame->obj_06d0[slot]      : &frame->obj_spawn_06c0[slot];

    /* LE5EC: save object geometry (x = slot at entry). */
    if (frame->zle5ec_geom_slot < 16u) {
        /* ROM X-register leak: LE55A's damage path calls LD332, which spawns the
         * hit-spark and leaves X = that spark's primary slot; LE5EC then reads
         * $00/$08 (enemyY/enemyScreenX) from THAT slot — the player's position —
         * not the enemy's. dx ($2E) and the HP/damage target stay the enemy. */
        uint8_t g = frame->zle5ec_geom_slot;
        obj_y  = frame->obj_y_hi_04a0[g];
        obj_sx = frame->obj_screen_x_06e0[g];
    } else {
        obj_y  = sec ? frame->obj_2_y_hi_04b0[slot] : frame->obj_y_hi_04a0[slot];     /* $00 */
        obj_sx = sec ? frame->obj_06f0[slot]        : frame->obj_screen_x_06e0[slot]; /* $08 */
    }

    /* Scan four projectile slots, alternating parity by frame counter ($1C&1):
     * odd → {9,7,5,3}; even → {8,6,4,2}. */
    start = (uint8_t)((nmi->znmi_frame & 0x01u) ? 9u : 8u);
    wslot = 0xFFu;
    for (w = (int)start; w >= 2; w -= 2) {
        uint8_t flags = frame->obj_flags_0420[w];
        uint8_t idx, dx, dy;
        if ((flags & 0x80u) == 0u) continue;  /* LE602 BPL: inactive projectile */
        if ((flags & 0x01u) == 0u) continue;  /* LE606 bit0 clear */
        idx = (uint8_t)(k_ld4df_hitbox_base[frame->obj_hitbox_type_0590[w]] + obj_sx);
        dx  = (frame->z2e_obj_rel_x >= frame->obj_screen_x_06e0[w])
            ? (uint8_t)(frame->z2e_obj_rel_x - frame->obj_screen_x_06e0[w])
            : (uint8_t)(frame->obj_screen_x_06e0[w] - frame->z2e_obj_rel_x);
        if (frame->port_wide_spawn != 0u) {      /* the weapon is in the window */
            dx = wide_sat(wide_relx(frame, slot) - (long)frame->obj_screen_x_06e0[w]);
        }
        if (dx >= k_ld4e4_width[idx]) continue;              /* LE61E */
        dy  = (obj_y >= frame->obj_y_hi_04a0[w])
            ? (uint8_t)(obj_y - frame->obj_y_hi_04a0[w])
            : (uint8_t)(frame->obj_y_hi_04a0[w] - obj_y);
        if (dy >= k_ld584_height[idx]) continue;              /* LE62F */
        wslot = (uint8_t)w;                                  /* LE643: overlap */
        break;
    }

#ifdef MM2_DBG_APE
    if (getenv("MM2_DBG_APE") && sec && frame->obj_2_type_0410[slot] == 0x1Du) {
        extern unsigned long g_mm2_dbg_frame;
        if (g_mm2_dbg_frame >= 7538u && g_mm2_dbg_frame <= 7564u) {
            int wi;
            fprintf(stderr, "[LE5EC f=%lu] ape z2e=%02X objY=%02X hp06d0=%02X za9=%02X wslot=%02X | ",
                    g_mm2_dbg_frame, frame->z2e_obj_rel_x, obj_y, *hp,
                    frame->za9_sub_weapon_slot, wslot);
            for (wi = 2; wi <= 9; wi++) {
                uint8_t fl = frame->obj_flags_0420[wi];
                if (fl & 0x80u) {
                    uint8_t hbt = frame->obj_hitbox_type_0590[wi];
                    uint8_t idx = (uint8_t)(k_ld4df_hitbox_base[hbt] + obj_sx);
                    uint8_t wsx = frame->obj_screen_x_06e0[wi];
                    uint8_t dxw = (frame->z2e_obj_rel_x >= wsx) ? (uint8_t)(frame->z2e_obj_rel_x - wsx) : (uint8_t)(wsx - frame->z2e_obj_rel_x);
                    uint8_t wy  = frame->obj_y_hi_04a0[wi];
                    uint8_t dyw = (obj_y >= wy) ? (uint8_t)(obj_y - wy) : (uint8_t)(wy - obj_y);
                    int par = ((nmi->znmi_frame & 1u) ? (wi&1) : !(wi&1)); /* 1 = scanned this frame */
                    fprintf(stderr, "w%d(hbt%02X idx%02X dx%02X/W%02X dy%02X/H%02X bit0=%d scan=%d) ",
                            wi, hbt, idx, dxw, k_ld4e4_width[idx], dyw,
                            (idx<160?k_ld584_height[idx]:k_ld4e4_width[idx]), (fl&1), par);
                }
            }
            fprintf(stderr, "\n");
        }
    }
    if (getenv("MM2_DBG_APE") && sec && wslot != 0xFFu) {
        extern unsigned long g_mm2_dbg_frame;
        if (g_mm2_dbg_frame >= 7530u && g_mm2_dbg_frame <= 7564u)
            fprintf(stderr, "[LE5EC HIT f=%lu] secslot=%02X type=%02X hit by wslot=%02X (wtype=%02X) hp_before=%02X\n",
                    g_mm2_dbg_frame, slot, frame->obj_2_type_0410[slot], wslot,
                    frame->obj_type_0400[wslot], *hp);
    }
#endif
    if (wslot == 0xFFu) {
        /* Port: Mega Man's MM1 weapon (M5); 0 parts in a stock run. */
        if (frame->mm1obj.fshot_n != 0u) {
            int r = le5ec_foreign(frame, nmi, slot, sec, obj_y, obj_sx, strike, hp);
            if (r >= 0) { return (uint8_t)r; }
        }
        /* LE63A: no overlap → clear per-slot strike latch, return 0. */
        *strike = 0u;
        return 0u;
    }

    /* LE643: dispatch by equipped weapon ($A9). */
    otype   = sec ? frame->obj_2_type_0410[slot] : frame->obj_type_0400[slot];
    objbit3 = (sec ? frame->obj_hp_0430[slot] : frame->obj_flags_0420[slot]) & 0x08u;
    /* MM2_GA_TEST_WDMG=1: any hit on a gauntlet boss is lethal, so a recorded
     * tape can kill one through the GAME'S OWN kill path -- returning 1 the way
     * a real fatal hit does, which is what starts the death sequence.
     *
     * Every other harness kill is a shortcut: MM2_GA_FORCE_EXIT calls the
     * takeover directly, and MM2_GA_KILL_BOSS zeroing $06C1 produces no death
     * at all.  So the real death -- the ONE difference between every "it works"
     * measurement here and an actual playtest -- had never been exercised.
     * Placed ahead of the per-weapon switch because the earlier attempt sat in
     * the buster case, which a tape with a sub-weapon equipped never reaches,
     * and because Guts Tank's buster damage is 0 in the ROM table. */
    if (frame->ga_boss_override != 0u && objbit3 == 0u) {
        static int wd_on = -1;
        if (wd_on < 0) {
            const char *wd = getenv("MM2_GA_TEST_WDMG");
            wd_on = (wd != NULL && wd[0] != '\0') ? 1 : 0;
        }
        if (wd_on) {
            frame->obj_flags_0420[wslot] =
                (uint8_t)(frame->obj_flags_0420[wslot] >> 1);
            if (*strike != 0u) { return 0u; }
            (*strike)++;
            *hp = 0u;
            return 1u;
        }
    }

    switch (frame->za9_sub_weapon_slot) {
    case 0: { /* LE652: LE998 (buster) */
        uint8_t dmg = k_le998_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) {
            /* LE666 hit path: double, lsr projectile, sound, latch, HP. */
            if (frame->zcb_anim_phase == 0u) dmg = (uint8_t)(dmg << 1);
            frame->obj_flags_0420[wslot] = (uint8_t)(frame->obj_flags_0420[wslot] >> 1);
            mm2_track_queue_push_lc051(frame, 0x2Bu);
            if (*strike != 0u) return 0u;
            (*strike)++;
            {
                uint8_t old = *hp;
                *hp = (uint8_t)(old - dmg);
                if (old <= dmg) { *hp = 0u; return 1u; }
            }
            return 0u; /* survived (projectile already lsr'd) */
        }
        /* LE68F deflect: toggle bit6, clear bit0; xvel/yvel hi = 5; sound $2D. */
        frame->obj_flags_0420[wslot] =
            (uint8_t)((frame->obj_flags_0420[wslot] ^ 0x40u) & 0xFEu);
        frame->obj_yvel_hi_0640[wslot] = 0x05u;
        frame->obj_xvel_hi_0600[wslot] = 0x05u;
        mm2_track_queue_push_lc051(frame, 0x2Du);
        return 0u;
    }
    case 1: { /* LE6AA: charge-scaled LE998 / LEA14 */
        if (objbit3 == 0u) {
            uint8_t charge = frame->obj_state_04e0[wslot]; /* $04E0,wslot */
            uint8_t dmg;
            if (charge < 2u)       dmg = k_le998_wdmg[otype];
            else if (charge == 2u) dmg = (uint8_t)(k_le998_wdmg[otype] * 3u);
            else                   dmg = k_lea14_wdmg[otype];
            if (dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        }
        /* LE702 deflect: sound $2D; lsr projectile. */
        mm2_track_queue_push_lc051(frame, 0x2Du);
        frame->obj_flags_0420[wslot] = (uint8_t)(frame->obj_flags_0420[wslot] >> 1);
        return 0u;
    }
    case 2: { /* LE716: LEA8C */
        uint8_t dmg = k_lea8c_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE754 deflect */
        mm2_track_queue_push_lc051(frame, 0x2Du);
        frame->obj_flags_0420[wslot] = (uint8_t)(frame->obj_flags_0420[wslot] & 0xFEu);
        frame->obj_type_0400[wslot]  = 0x3Du;
        frame->obj_anim_06a0[wslot]  = 0u;
        frame->obj_draw_0680[wslot]  = 0u;
        return 0u;
    }
    case 3: { /* LE772: LEB04 */
        uint8_t dmg = k_leb04_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE7B0 deflect */
        mm2_track_queue_push_lc051(frame, 0x2Du);
        frame->obj_flags_0420[wslot] = (uint8_t)(frame->obj_flags_0420[wslot] & 0xF2u);
        frame->obj_type_0400[wslot]  = 0x3Bu;
        frame->obj_anim_06a0[wslot]  = 0u;
        frame->obj_draw_0680[wslot]  = 0u;
        frame->obj_state_04e0[wslot] = 0u;
        frame->obj_spawn_06c0[wslot] = 0u;
        return 0u;
    }
    case 4: { /* LE7DB: LEB7C */
        uint8_t dmg = k_leb7c_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE819 deflect */
        frame->obj_xvel_hi_0600[wslot] = 0u;
        frame->obj_xvel_lo_0620[wslot] = 0u;
        frame->obj_yvel_lo_0660[wslot] = 0u;
        frame->obj_yvel_hi_0640[wslot] = 0x04u;
        frame->obj_flags_0420[wslot]   = 0x80u;
        mm2_track_queue_push_lc051(frame, 0x2Du);
        return 0u;
    }
    case 5: { /* LE837: LEBF4 */
        uint8_t dmg = k_lebf4_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE875 deflect */
        frame->obj_type_0400[wslot]  = 0x3Cu;
        frame->obj_flags_0420[wslot] =
            (uint8_t)(((frame->obj_flags_0420[wslot] & 0xC0u) ^ 0x40u) | 0x04u);
        frame->obj_anim_06a0[wslot]   = 0u;
        frame->obj_draw_0680[wslot]   = 0u;
        frame->obj_xvel_hi_0600[wslot] = 0u;
        frame->obj_yvel_lo_0660[wslot] = 0u;
        frame->obj_xvel_lo_0620[wslot] = 0xC0u;
        frame->obj_yvel_hi_0640[wslot] = 0x04u;
        mm2_track_queue_push_lc051(frame, 0x2Du);
        return 0u;
    }
    case 6: /* LE97F: degenerate Time-Stopper handler (no damage). */
        if (frame->zcb_anim_phase != 0u) return 0u;
        return (uint8_t)((obj_y & 0x80u) ? 1u : 0u); /* asl $00 → carry = objY bit7 */
    case 7: { /* LE915: LECE4 */
        uint8_t dmg = k_lece4_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE953 deflect */
        frame->obj_yvel_hi_0640[wslot] = 0x03u;
        frame->obj_yvel_lo_0660[wslot] = 0xB2u;
        frame->obj_xvel_hi_0600[wslot] = 0x01u;
        frame->obj_xvel_lo_0620[wslot] = 0x87u;
        frame->obj_flags_0420[wslot]   = (uint8_t)(frame->obj_flags_0420[wslot] & 0xF0u);
        mm2_track_queue_push_lc051(frame, 0x2Du);
        return 0u;
    }
    case 8: { /* LE8AE: LEC6C */
        uint8_t dmg = k_lec6c_wdmg[otype];
        if (objbit3 == 0u && dmg != 0u) return le5ec_hit_apply(frame, slot, wslot, dmg, sec);
        /* LE8EC deflect (boss-aware) */
        if (frame->obj_type_0400[wslot] == 0x2Fu) return 0u;
        if (frame->obj_state_04e0[wslot] == 0x02u) return 0u;
        frame->obj_anim_06a0[wslot]  = 0x05u;
        frame->obj_draw_0680[wslot]  = 0u;
        frame->obj_spawn_06c0[wslot] = 0x38u;
        frame->obj_state_04e0[wslot]++;
        mm2_track_queue_push_lc051(frame, 0x2Du);
        return 0u;
    }
    default:
        return 0u; /* $A9 out of 0-8 range: no dispatch (defensive) */
    }
}

/* ---------------------------------------------------------------------------
 * LEEBA ($EEBA): object step with hazard/wall collision checks + LEEEF.
 *
 * Entry at $EEBA: lda #$00; [fall to $EEBC / LEEBC: sta $4E]
 * Body ($EEBC onward):
 *   lda $0420,x; and #$03; beq LEEEF
 *   pha; and #$01; beq LEECD; jsr LE55A
 *   LEECD: pla; and #$02; beq LEEEF
 *   jsr LE5EC; bcc LEEEF
 *   jsr LF25A; lda #$06; sta $0400,x; lda #$80; sta $0420,x
 *   lda #$00; sta $0680,x; sta $06A0,x; jmp LEF8F
 *   LEF8F: cpx #$10; bcc LEF9C; ...; LEF9C: sec; rts
 *   (for slot 0-15, cpx<16 always true → sec; rts → return true)
 * LEEEF: velocity integration (mm2_object_step_leeef).
 * ---------------------------------------------------------------------------*/
bool mm2_object_step_leeba(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t flags03;

    if (frame == NULL || nmi == NULL) {
        return false;
    }

    /* LEEBA entry: lda #$00; sta $4E — z4e=0 (clears obj_0100 LD753 registry
     * at the LEF8F deactivate/kill tail). */
    frame->z4e_step_variant = 0u;

    /* lda $0420,x; and #$03; beq LEEEF — for enemies (set B) $0420,x aliases
     * the pool-B active/attribute byte obj_hp_0430, whose low 2 bits are the
     * hazard/weapon collision-enable flags. */
    flags03 = (frame->obj_dispatch_secondary != 0u ? frame->obj_hp_0430[slot]
                                                    : frame->obj_flags_0420[slot])
              & 0x03u;
    if (flags03 == 0u) {
        return mm2_object_step_leeef(frame, slot);
    }

    /* Default LE5EC geometry = the enemy's own; LE55A's damage path overwrites
     * it with the LD332 hit-spark slot (models the ROM X-register leak). */
    frame->zle5ec_geom_slot = 0xFFu;

    /* pha; and #$01; beq LEECD */
    if (flags03 & 0x01u) {
        /* jsr LE55A — hazard proximity/damage; may run LC10B internally
         * (via cbs->nmi_io) on player death. */
        mm2_hazard_check_le55a(frame, nmi, slot, cbs);
    }

    /* LEECD: pla; and #$02; beq LEEEF */
    if (flags03 & 0x02u) {
        /* jsr LE5EC — weapon/object collision; returns 1 if the object died. */
        uint8_t hit = mm2_wall_check_le5ec(frame, nmi, slot, cbs);
        if (hit) {
            /* kill path: jsr LF25A; lda #$06; sta $0400,x; lda #$80; sta $0420,x;
             * lda #$00; sta $0680,x; sta $06A0,x; jmp LEF8F → sec; rts.
             * For enemies (set B) $0400,x→$0410, $0420,x→$0430, and $0680,x/
             * $06A0,x address the upper half (16+slot) of the 32-slot arrays. */
            /* LF25A enemy-death item-drop roll. LF25A→LF159→LF160 source the
             * drop's position from the pool-A arrays via $2B; set $2B to the
             * dying slot (ROM stx $2B in the loop), then re-source the drop's
             * position from the dead enemy's actual pool (pool B for enemies)
             * so the pickup appears at the enemy's location. */
            frame->z2b_spawn_timer = slot;
            {
                uint8_t drop = mm2_enemy_drop_lf25a(frame, nmi, cbs);
                if (drop != 0xFFu && frame->obj_dispatch_secondary != 0u) {
                    frame->obj_2_x_lo_0490[drop]   = frame->obj_2_x_lo_0490[slot];
                    frame->obj_2_x_hi_0470[drop]   = frame->obj_2_x_hi_0470[slot];
                    frame->obj_2_x_page_0450[drop] = frame->obj_2_x_page_0450[slot];
                    frame->obj_2_y_lo_04d0[drop]   = frame->obj_2_y_lo_04d0[slot];
                    frame->obj_2_y_hi_04b0[drop]   = frame->obj_2_y_hi_04b0[slot];
                }
            }
            if (frame->obj_dispatch_secondary != 0u) {
                frame->obj_2_type_0410[slot] = 0x06u;
                frame->obj_hp_0430[slot]     = 0x80u;
                frame->obj_draw_0680[16 + slot] = 0x00u;
                frame->obj_anim_06a0[16 + slot] = 0x00u;
            } else {
                frame->obj_type_0400[slot]  = 0x06u;
                frame->obj_flags_0420[slot] = 0x80u;
                frame->obj_draw_0680[slot]  = 0x00u;
                frame->obj_anim_06a0[slot]  = 0x00u;
            }
            /* jmp LEF8F — clear secondary spawn registry so the killed enemy
             * can respawn when it scrolls back on-screen. */
            mm2_obj_lef8f_clear_registry(frame, slot);
            return true; /* LEF8F → LEF9C: sec; rts */
        }
        /* LE5EC ran: X ends at the enemy's own slot → step it normally. */
        return mm2_object_step_leeef(frame, slot);
    }

    /* LEEEF: velocity integration + screen cull.
     * ROM quirk: when LE55A's contact-damage path ran, LD332 spawned the
     * type-$24 hit-spark and left X pointing at that spark's PRIMARY slot; with
     * LE5EC skipped (bit1 clear) the fall-through mover integrates the spark,
     * NOT this object — so the contact object holds its position for the single
     * frame it deals the hit (e.g. the Wood-leaf $62 skip at woodman f11940). */
    if (frame->zle5ec_geom_slot < 16u) {
        uint8_t leaked    = frame->zle5ec_geom_slot;
        uint8_t saved_sec = frame->obj_dispatch_secondary;
        bool r;
        frame->obj_dispatch_secondary = 0u;   /* spark lives in the primary pool */
        r = mm2_object_step_leeef(frame, leaked);
        frame->obj_dispatch_secondary = saved_sec;
        return r;
    }
    return mm2_object_step_leeef(frame, slot);
}

/* ---------------------------------------------------------------------------
 * LEFB3 ($EFB3): stationary-object step with hazard/wall checks; no LEEEF.
 *
 * Entry at $EFB3: lda #$00; [fall to $EFB5 / LEFB5: sta $4E]
 * Body ($EFB5 onward) same LE55A/LE5EC/kill path as LEEBA, but no-collision
 * branch goes to LEFE8 (not LEEEF):
 *   LEFE8: lda $2F; bne LEF8C (deactivate: lsr $0420,x → sec; rts)
 *          else clc; rts (alive)
 * Used by "stationary" objects (platforms, fixed hazards) that don't move but
 * can be culled by L925B's z2f_lock page-mismatch test.
 *
 * Shared body for LEFB3 (z4e=0) and LEFAF (z4e=1); the entry wrapper sets
 * frame->z4e_step_variant before calling, mirroring ROM's `sta $4E` at $EFB5. */
static bool mm2_object_step_lefb3_impl(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    uint8_t flags03;

    if (frame == NULL || nmi == NULL) {
        return false;
    }

    /* lda $0420,x; and #$03; beq LEFE8 — enemies (set B) read obj_hp_0430. */
    flags03 = (frame->obj_dispatch_secondary != 0u ? frame->obj_hp_0430[slot]
                                                    : frame->obj_flags_0420[slot])
              & 0x03u;

    if (flags03 != 0u) {
        /* Default LE5EC geometry = the enemy's own; LE55A's damage path
         * overwrites it with the LD332 hit-spark slot (ROM X-register leak). */
        frame->zle5ec_geom_slot = 0xFFu;
        /* pha; and #$01; beq LEFC6 */
        if (flags03 & 0x01u) {
            mm2_hazard_check_le55a(frame, nmi, slot, cbs);
        }

        /* LEFC6: pla; and #$02; beq LEFE8 */
        if (flags03 & 0x02u) {
            /* jsr LE5EC — weapon/object collision; returns 1 if object died. */
            uint8_t hit = mm2_wall_check_le5ec(frame, nmi, slot, cbs);
            if (hit) {
                /* LF25A enemy-death item-drop roll (see LEEBA for details);
                 * re-source the drop position from the dead enemy's pool. */
                frame->z2b_spawn_timer = slot;
                {
                    uint8_t drop = mm2_enemy_drop_lf25a(frame, nmi, cbs);
                    if (drop != 0xFFu && frame->obj_dispatch_secondary != 0u) {
                        frame->obj_2_x_lo_0490[drop]   = frame->obj_2_x_lo_0490[slot];
                        frame->obj_2_x_hi_0470[drop]   = frame->obj_2_x_hi_0470[slot];
                        frame->obj_2_x_page_0450[drop] = frame->obj_2_x_page_0450[slot];
                        frame->obj_2_y_lo_04d0[drop]   = frame->obj_2_y_lo_04d0[slot];
                        frame->obj_2_y_hi_04b0[drop]   = frame->obj_2_y_hi_04b0[slot];
                    }
                }
                if (frame->obj_dispatch_secondary != 0u) {
                    frame->obj_2_type_0410[slot] = 0x06u;
                    frame->obj_hp_0430[slot]     = 0x80u;
                    frame->obj_draw_0680[16 + slot] = 0x00u;
                    frame->obj_anim_06a0[16 + slot] = 0x00u;
                } else {
                    frame->obj_type_0400[slot]  = 0x06u;
                    frame->obj_flags_0420[slot] = 0x80u;
                    frame->obj_draw_0680[slot]  = 0x00u;
                    frame->obj_anim_06a0[slot]  = 0x00u;
                }
                /* jmp LEF8F — clear secondary spawn registry so the killed
                 * object can respawn when it scrolls back on-screen. */
                mm2_obj_lef8f_clear_registry(frame, slot);
                return true; /* LEF8F → LEF9C: sec; rts */
            }
        }
    }

    /* LEFE8: lda $2F; bne LEF8C.  Port (WIDE SPAWN): the window is the wide
     * view, so the cull is on the 16-bit z2f:z2e against the wings. */
    if (frame->port_wide_spawn != 0u
            ? ((long)(int16_t)(uint16_t)(((uint16_t)frame->z2f_lock << 8) | frame->z2e_obj_rel_x)
                   < -(long)frame->port_wide_spawn ||
               (long)(int16_t)(uint16_t)(((uint16_t)frame->z2f_lock << 8) | frame->z2e_obj_rel_x)
                   >= 256L + (long)frame->port_wide_spawn)
            : frame->z2f_lock != 0u) {
        /* LEF8C: lsr $0420,x; LEF8F: registry clear (secondary only).
         * ROM X selects the set (X<16 set A, X>=16 set B). lefb3 is invoked by
         * L925B enemy handlers (set B), so clear the byte the current
         * dispatcher's set uses — obj_hp_0430 for enemies. Without this the
         * enemy's set-B active flag never clears and it never unloads when it
         * scrolls off-screen (it wraps around instead). */
        if (frame->obj_dispatch_secondary != 0u) {
            frame->obj_hp_0430[slot] = (uint8_t)(frame->obj_hp_0430[slot] >> 1u);
        } else {
            frame->obj_flags_0420[slot] = (uint8_t)(frame->obj_flags_0420[slot] >> 1u);
        }
        /* LEF8F: clear the secondary spawn registry so the culled scroll-spawned
         * object (e.g. appearing blocks) can respawn on scroll-back. */
        mm2_obj_lef8f_clear_registry(frame, slot);
        return true;
    }
    /* clc; rts */
    return false;
}

/* ---------------------------------------------------------------------------
 * LEFB3 ($EFB3, fixed bank) — stationary-object step, z4e=0 variant.
 * Entry sets z4e=0 (LEF8F deactivate/kill clears the obj_0100 LD753 registry). */
bool mm2_object_step_lefb3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame != NULL) {
        frame->z4e_step_variant = 0u; /* LEFB3: lda #$00; sta $4E */
    }
    return mm2_object_step_lefb3_impl(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * LEFAF ($EFAF, fixed bank) — object step, z4e=1 variant.
 * Entry sets z4e=1 then flows into the LEFB3 body: the LEF8F deactivate/kill
 * tail clears the obj_0130 (LD7CC) registry and restores obj_respawn_tgt_0140
 * instead of clearing the obj_0100 (LD753) registry. */
bool mm2_object_step_lefaf(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t slot, const MM2GameFrameCallbacks *cbs)
{
    if (frame != NULL) {
        frame->z4e_step_variant = 1u; /* LEFAF: lda #$01; sta $4E */
    }
    return mm2_object_step_lefb3_impl(frame, nmi, slot, cbs);
}

/* ---------------------------------------------------------------------------
 * LEF21 ($EF21): X-axis velocity integrate + horizontal screen-cull.
 *
 * lda $0420,x; and #$40; bne LEF5A
 * [bit6=0 / moving-left path]:
 *   sec; lda $0480,x; sbc $0620,x; sta $0480,x
 *       lda $0460,x; sbc $0600,x; sta $0460,x
 *       lda $0440,x; sbc #$00;     sta $0440,x
 *   sec; lda $0460,x; sbc $1F;    sta L0008
 *       lda $0440,x; sbc L0020
 *   bne LEF8C (page differs → off-screen); lda L0008; cmp #$08; bcc LEF8C
 *   bcs LEF8A (alive)
 * LEF5A [bit6=1 / moving-right]:
 *   clc; lda $0480,x; adc $0620,x; sta $0480,x; ...adc page; ...
 *   cmp #$F8; bcs LEF8C
 * LEF8A: clc; rts (alive → false)
 * LEF8C: lsr $0420,x; LEF8F: cpx #$10; bcc LEF9C
 * LEF9C: sec; rts (dead → true)
 * ---------------------------------------------------------------------------*/
bool mm2_object_move_x_lef21(MM2FrameState *frame, uint8_t slot)
{
    uint8_t  x_lo, x_hi, x_pg, screen_rel;
    uint16_t x_rel16;

    if (frame == NULL || slot >= 16u) {
        return false;
    }

    x_lo = frame->obj_x_lo_0480[slot];
    x_hi = frame->obj_x_hi_0460[slot];
    x_pg = frame->obj_x_page_0440[slot];

    if ((MM2_OFLAGS(frame, slot) & 0x40u) == 0u) {
        /* bit6=0: X -= xvel (moving left) */
        uint32_t xpos = ((uint32_t)x_pg << 16) | ((uint32_t)x_hi << 8) | x_lo;
        uint32_t xvel = ((uint32_t)frame->obj_xvel_hi_0600[slot] << 8) | frame->obj_xvel_lo_0620[slot];
        xpos -= xvel;
        x_lo = (uint8_t)xpos;
        x_hi = (uint8_t)(xpos >> 8);
        x_pg = (uint8_t)(xpos >> 16);
        frame->obj_x_lo_0480[slot] = x_lo;
        frame->obj_x_hi_0460[slot] = x_hi;
        frame->obj_x_page_0440[slot] = x_pg;

        /* Screen cull left: (x_hi,x_pg) - (scroll_lo,scroll_hi); page must be 0; < $08 → off */
        x_rel16 = (uint16_t)(((uint16_t)x_pg << 8) | x_hi)
                - (uint16_t)(((uint16_t)frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo);
        if ((uint8_t)(x_rel16 >> 8) != 0u) { goto deactivate; }
        screen_rel = (uint8_t)x_rel16;
        if (screen_rel < 0x08u) { goto deactivate; }
    } else {
        /* bit6=1: X += xvel (moving right) */
        uint32_t xpos = ((uint32_t)x_pg << 16) | ((uint32_t)x_hi << 8) | x_lo;
        uint32_t xvel = ((uint32_t)frame->obj_xvel_hi_0600[slot] << 8) | frame->obj_xvel_lo_0620[slot];
        xpos += xvel;
        x_lo = (uint8_t)xpos;
        x_hi = (uint8_t)(xpos >> 8);
        x_pg = (uint8_t)(xpos >> 16);
        frame->obj_x_lo_0480[slot] = x_lo;
        frame->obj_x_hi_0460[slot] = x_hi;
        frame->obj_x_page_0440[slot] = x_pg;

        /* Screen cull right: >= $F8 → off */
        x_rel16 = (uint16_t)(((uint16_t)x_pg << 8) | x_hi)
                - (uint16_t)(((uint16_t)frame->z20_scroll_x_hi << 8) | frame->z1f_scroll_x_lo);
        if ((uint8_t)(x_rel16 >> 8) != 0u) { goto deactivate; }
        screen_rel = (uint8_t)x_rel16;
        if (screen_rel >= 0xF8u) { goto deactivate; }
    }

    return false; /* LEF8A: clc; rts */

deactivate:
    /* LEF8C: lsr $0420,x. ROM X selects the set (X<16 set A, X>=16 set B); clear
     * the active byte the current dispatcher's object set uses. */
    if (frame->obj_dispatch_secondary != 0u) {
        frame->obj_hp_0430[slot] = (uint8_t)(frame->obj_hp_0430[slot] >> 1u);
    } else {
        frame->obj_flags_0420[slot] = (uint8_t)(frame->obj_flags_0420[slot] >> 1u);
    }
    return true; /* LEF9C: sec; rts */
}

/* ---------------------------------------------------------------------------
 * LF010 ($F010): find active secondary slot with given object type.
 * LF014 ($F014): inner loop (continue from current Y).
 *
 * LF010: sta $00 (= type); ldy #$0F
 * LF014: lda $00
 * LF016: cmp $0410,y; beq LF020; dey; bpl LF016; sec; rts (not found)
 * LF020: lda $0430,y; bmi LF02A (active); dey; bpl LF014; sec; rts (all inactive)
 * LF02A: clc; rts (carry clear, Y=slot)
 *
 * Returns slot 0-15 on success; 0xFF when no active matching slot found.
 * ---------------------------------------------------------------------------*/
uint8_t mm2_find_active_secondary_lf010(const MM2FrameState *frame, uint8_t type)
{
    int8_t y;

    if (frame == NULL) {
        return 0xFFu;
    }

    for (y = 15; y >= 0; y--) {
        /* LF016: scan for type match */
        if (frame->obj_2_type_0410[(uint8_t)y] != type) {
            continue;
        }
        /* LF020: type matched — is slot active? */
        if (frame->obj_hp_0430[(uint8_t)y] & 0x80u) {
            return (uint8_t)y; /* LF02A: clc; rts */
        }
        /* inactive match: LF014 says dey; bpl LF014 — continue scanning lower slots */
    }
    return 0xFFu; /* LF016/LF020 fallthrough: sec; rts */
}

/* ---------------------------------------------------------------------------
 * LD3A8 ($D3A8): stage-load animation ticker.
 *
 * Table LD3D4[12] gives the target frame count for each of the 12 load phases:
 *   { $1A,$19,$18,$00,$04,$08,$0C,$10,$14,$1B,$1F,$26 }
 *
 * ldx $2C; clc; lda LD3D4,x; adc $3D; cmp $0400[0]
 *   beq (equal → frame reached):
 *     lda #$00; sta $06A0[0]; sta $0680[0]    (reset anim/draw)
 *   [fall] sta $0400[0]                        (always write new value)
 * lda $36; beq →LD3C7:
 *     lda #$00; sta $3D; ldx $2C; lda LD3D4,x; sta $0400; rts
 * dec $36; rts
 * ---------------------------------------------------------------------------*/
static const uint8_t k_ld3d4_phase_frame[12] = {
    0x1Au, 0x19u, 0x18u, 0x00u, 0x04u, 0x08u, 0x0Cu, 0x10u, 0x14u, 0x1Bu, 0x1Fu, 0x26u
};

void mm2_stage_anim_tick_ld3a8(MM2FrameState *frame)
{
    uint8_t phase, target, candidate;

    if (frame == NULL) { return; }

    /* ldx $2C; clc; lda LD3D4,x; adc $3D */
    phase = frame->z2c_stage_clear;
    if (phase >= 12u) { phase = 11u; } /* clamp; ROM has 12 entries */
    target    = k_ld3d4_phase_frame[phase];
    candidate = (uint8_t)(target + frame->z3d_load_anim);

    /* cmp $0400; beq LD3BD — skip the reset when the animation-type is
     * UNCHANGED; reset anim+draw only when the type is CHANGING (candidate
     * != current $0400).  ROM: cmp $0400; beq LD3BD; ldx #$00; stx $06A0;
     * stx $0680.  (Resetting every stable frame would freeze the anim counter
     * at 0, blocking the walk 4->5 progression.) */
    if (candidate != frame->obj_type_0400[0]) {
        frame->obj_anim_06a0[0] = 0u; /* ldx #$00; stx $06A0 */
        frame->obj_draw_0680[0] = 0u; /* stx $0680 */
    }

    /* LD3BD: sta $0400 */
    frame->obj_type_0400[0] = candidate;

    /* lda $36; beq LD3C7 */
    if (frame->z36_seq_ctr == 0u) {
        /* LD3C7: lda #$00; sta $3D; ldx $2C; lda LD3D4,x; sta $0400; rts */
        frame->z3d_load_anim    = 0u;
        frame->obj_type_0400[0] = target;
        return;
    }

    /* dec $36; rts */
    frame->z36_seq_ctr--;
}

/* ── LC84E ($C84E): 8-bit unsigned division ─────────────────────────────────
 * ROM ZP layout: $01=dividend, $02=divisor → $03=quotient, $04=remainder.
 *
 * Zero check:
 *   LDA #0; STA $03; STA $04
 *   LDA $01; ORA $02; BNE proceed; STA $03; RTS   (if both 0 → quot=0, ret)
 *
 * Loop Y=8 iterations (8-bit long division):
 *   ASL $03 (shift quotient left)
 *   ROL $01 (shift dividend left, MSB into carry)
 *   ROL $04 (shift carry into remainder lo)
 *   SEC; LDA $04; SBC $02; BCC skip; STA $04; INC $03
 *   DEY; BNE loop
 *   RTS
 */
void mm2_div8_lc84e(MM2FrameState *frame, uint8_t dividend, uint8_t divisor,
                    uint8_t *quot, uint8_t *rem)
{
    uint8_t q = 0u, r = 0u;
    uint8_t i;

    if (quot) *quot = 0u;
    if (rem)  *rem  = 0u;

    /* The ROM's dividend IS $01 (`sta $01` at every call site), and the loop's
     * `rol $01` DESTROYS it -- 8 rotations that shift the dividend out and the
     * quotient's carry-outs in.  That clobber is observable: LF25A's drop roll
     * leaves $01 = 0, which is what the type-$3A egg's `lda $01 / bne LACB6`
     * reads when a weapon killed it, so a shot egg does NOT burst into Copipi.
     * Model $01 for real rather than taking the dividend by value. */
    frame->z01_hit_flag = dividend;

    /* Zero check: if dividend|divisor == 0 → quot=0 */
    if ((dividend | divisor) == 0u) { return; }

    for (i = 0u; i < 8u; i++) {
        /* ASL $03 (q <<= 1, MSB→carry); ROL $01 ($01 <<= 1, carry→bit0, MSB→carry);
         * ROL $04 (r = r<<1|carry) */
        uint8_t q_msb = (uint8_t)(q >> 7u);
        uint8_t d_msb = (uint8_t)(dividend >> 7u);
        q        = (uint8_t)(q << 1u);
        dividend = (uint8_t)((dividend << 1u) | q_msb);
        r        = (uint8_t)((r << 1u) | d_msb);
        /* SEC; SBC $02; BCC skip */
        if (r >= divisor) {
            r = (uint8_t)(r - divisor);
            q = (uint8_t)(q + 1u); /* INC $03 */
        }
    }

    frame->z01_hit_flag = dividend;   /* $01 as the ROM leaves it */
    if (quot) *quot = q;
    if (rem)  *rem  = r;
}

/* ── LC874 ($C874): 16-bit unsigned division ─────────────────────────────────
 * ROM ZP layout: $0A=div_lo, $0B=div_hi, $0C=divisor_lo, $0D=divisor_hi
 *   → $0E=quot_hi, $0F=quot_lo.
 * Working regs: $09=quotient carry temp, $10=quot_hi working, $11=rem_hi.
 *
 * Zero check: LDA $0B; ORA $0A; ORA $0D; ORA $0C; BNE proceed
 *             → STA $0F; STA $0E; RTS (quotient=0)
 *
 * Loop Y=16:
 *   ASL $0A; ROL $0B; ROL $11   — shift dividend left 1 bit, top bit into rem
 *   SEC; LDA $0B; SBC $0C → TAX; LDA $11; SBC $0D; BCC skip
 *   → STX $09; STA $11; INC $10 (quotient lo accumulates)
 *   DEY; BNE loop
 *   LDA $0A; STA $0F; LDA $10; STA $0E; RTS
 */
void mm2_div16_lc874(uint8_t div_lo,    uint8_t div_hi,
                     uint8_t divisor_lo, uint8_t divisor_hi,
                     uint8_t *quot_lo,   uint8_t *quot_hi)
{
    uint16_t dividend  = ((uint16_t)div_hi  << 8u) | div_lo;
    uint16_t divisor   = ((uint16_t)divisor_hi << 8u) | divisor_lo;
    uint16_t remainder = 0u;
    uint16_t quotient  = 0u;
    uint8_t  i;

    if (quot_lo) *quot_lo = 0u;
    if (quot_hi) *quot_hi = 0u;

    /* Zero check */
    if ((div_lo | div_hi | divisor_lo | divisor_hi) == 0u) { return; }

    for (i = 0u; i < 16u; i++) {
        /* ASL $0A; ROL $0B; ROL $11 — shift {rem_hi, div_hi, div_lo} left 1 */
        remainder = (uint16_t)((remainder << 1u) | (dividend >> 15u));
        dividend  = (uint16_t)(dividend << 1u);
        quotient  = (uint16_t)(quotient << 1u);
        /* SEC; SBC divisor; BCC skip */
        if (remainder >= divisor) {
            remainder = (uint16_t)(remainder - divisor);
            quotient  = (uint16_t)(quotient + 1u); /* INC $10 */
        }
    }

    if (quot_lo) *quot_lo = (uint8_t)(quotient & 0xFFu);
    if (quot_hi) *quot_hi = (uint8_t)(quotient >> 8u);
}

/* ── LCBA2 ($CBA2): hitbox slot scan ────────────────────────────────────────
 * ROM: LDY $55 (hitbox count); loop: DEY; BMI done (not found → $00=0);
 *   LDX $56,Y (base slot index from zp table);
 *   LDA $08; AND $0610,X; CMP $0650,X; BNE next (X-extent mismatch)
 *   LDA $0A; AND $0630,X; CMP $0670,X; BNE next (Y-extent mismatch)
 *   → match: LDA $04F0,X; STA $00; RTS
 *
 * $08/$0A are per-slot scratch values set by the caller (relative dx/dy).
 * This model treats them as fields z08_hit_dx / z0a_hit_dy.
 *
 * Returns: obj_size_04f0[matching_slot] on match, 0 on no-match.
 */
uint8_t mm2_hitbox_scan_lcba2(const MM2FrameState *frame, uint8_t z08, uint8_t z0a)
{
    return mm2_hitbox_scan_lcba2_pg(frame, z08, 0x100u, z0a);
}

/* LCBA2 with the probe's X page ($09, which the ROM loads but never reads
 * here).  Port (WIDE SPAWN): a hitbox's owner can be live a page away from
 * the probe, where its masked X still matches, so it must be on the probe's
 * page too.  page 0x100: unknown (no test). */
uint8_t mm2_hitbox_scan_lcba2_pg(const MM2FrameState *frame, uint8_t z08, unsigned page, uint8_t z0a)
{
    int8_t y;

    if (frame == NULL) { return 0u; }

    /* LDY $55; loop starts with DEY */
    for (y = (int8_t)frame->z55_hitbox_count - 1; y >= 0; y--) {
        uint8_t x = frame->z56_hitbox_table[y]; /* LDX $56,Y */

        /* LDA $08; AND $0610,X; CMP $0650,X — $08 is the caller's PROBE x,
         * not the player X (the boss wall check passes its own probe). */
        if ((frame->obj_hitbox_mask_0610[x] & z08) !=
             frame->obj_hitbox_x_cmp_0650[x]) {
            continue;
        }
        if (frame->port_wide_spawn != 0u && page < 0x100u &&
            frame->obj_2_x_page_0450[x & 15u] != page) {
            continue;
        }
        /* LDA $0A; AND $0630,X; CMP $0670,X — $0A is the caller's PROBE y. */
        if ((frame->obj_hitbox_x_ref_0630[x] & z0a) !=
             frame->obj_hitbox_y_cmp_0670[x]) {
            continue;
        }
        /* Match: LDA $04F0,X; STA $00; RTS */
        return frame->obj_size_04f0[x];
    }
    return 0u;
}

/* ── LD332 ($D332): hazard-respawn sequence init ────────────────────────────
 * Called by LE55A when a hazard kills the player.
 *
 * ROM sequence:
 *   LDA #$26; JSR $C051        — push audio track $26 to queue
 *   LDA #0; STA $3D; STA $36   — clear z3d_load_anim, z36_seq_ctr
 *   LDA #2; STA $2C            — set z2c_stage_clear = 2
 *   JSR $D3A8                  — mm2_stage_anim_tick_ld3a8
 *   LDA #1; STA $06A0          — obj_anim_06a0[0] = 1  (hurt anim / state-2 dwell)
 *   LDA #$6F; STA $4B          — z4b_blink_ctr = $6F
 *   LDA #1; STA $0640          — obj_yvel_hi_0640[0] = 1
 *   LDA #$40; STA $0660        — obj_yvel_lo_0660[0] = $40
 *   LDA #0; STA $0600          — obj_xvel_hi_0600[0] = 0
 *   LDA #$90; STA $0620        — obj_xvel_lo_0620[0] = $90
 *   LSR $042F                  — obj_flags_0420[15] >>= 1
 *   LDA #0; STA $AA            — nmi->zaa = 0
 *   LDX #$0E; loop:
 *     LDA $0420,X; BPL done (found inactive slot)
 *     DEX; CPX #1; BNE loop
 *   RTS
 * (After RTS a tail continues: LDA #$80; STA $0420,X ... but that is the
 *  next routine / caller path — LD332 itself ends at the RTS at $D374.)
 */
uint8_t mm2_hazard_respawn_init_ld332(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t x;

    if (frame == NULL || nmi == NULL) { return 0x01u; }

    /* LDA #$26; JSR $C051 -- push audio track $26 */
    mm2_track_queue_push_lc051(frame, 0x26u);

    /* LDA #0; STA $3D; STA $36 */
    frame->z3d_load_anim = 0u;
    frame->z36_seq_ctr   = 0u;

    /* LDA #2; STA $2C */
    frame->z2c_stage_clear = 2u;

    /* JSR $D3A8 */
    mm2_stage_anim_tick_ld3a8(frame);

    /* Seed slot-0 hurt animation + knockback velocities.
     * ROM `STA $06A0` sets the player's animation index to 1 — this is the
     * hurt pose AND the state-2 dwell counter: stage_state_02 keeps applying
     * the knockback physics (below) every frame while obj_anim_06a0[0] != 0,
     * ticking it down via LD3A8. Without this the knockback state exits after a
     * single frame and the blowback is imperceptible. (Was mistakenly writing a
     * duplicate obj_yvel_hi_0640[0].) */
    frame->obj_anim_06a0[0]     = 0x01u; /* STA $06A0 */
    frame->z4b_blink_ctr        = 0x6Fu; /* STA $4B */
    frame->obj_yvel_hi_0640[0]  = 0x01u; /* STA $0640 */
    frame->obj_yvel_lo_0660[0]  = 0x40u; /* STA $0660 */
    frame->obj_xvel_hi_0600[0]  = 0x00u; /* STA $0600 */
    frame->obj_xvel_lo_0620[0]  = 0x90u; /* STA $0620 */

    /* LSR $042F — obj_flags_0420[15] >>= 1 */
    frame->obj_flags_0420[15] >>= 1u;

    /* LDA #0; STA $AA */
    nmi->zaa = 0u;

    /* LDX #$0E: scan primary slots 14→2 for a free (bit7 clear) slot and, on
     * finding one, spawn the type-$24 damage hit-spark at the player's position
     * (ROM $D368-$D3A7).  flags=$80 (bit1 clear) → LDCD0 routes it through
     * LEEEF for movement + off-screen cull like any simple object, so no
     * dedicated $24 handler is needed. */
    for (x = 0x0Eu; x >= 0x02u; x--) {
        if ((frame->obj_flags_0420[x] & 0x80u) != 0u) { continue; }
        frame->obj_flags_0420[x]   = 0x80u;                     /* D375/D377 */
        frame->obj_type_0400[x]    = 0x24u;                     /* D37A/D37C */
        frame->obj_x_page_0440[x]  = frame->obj_x_page_0440[0]; /* D37F-D382 */
        frame->obj_x_hi_0460[x]    = frame->obj_x_hi_0460[0];   /* D385-D388 */
        frame->obj_y_hi_04a0[x]    = frame->obj_y_hi_04a0[0];   /* D38B-D38E */
        frame->obj_yvel_lo_0660[x] = 0x08u;                     /* D391-D393 */
        frame->obj_yvel_hi_0640[x] = 0x00u;                     /* D396-D398 */
        frame->obj_xvel_lo_0620[x] = 0x00u;                     /* D39B */
        frame->obj_xvel_hi_0600[x] = 0x00u;                     /* D39E */
        frame->obj_draw_0680[x]    = 0x00u;                     /* D3A1 */
        frame->obj_anim_06a0[x]    = 0x00u;                     /* D3A4 */
        break;
    }
    /* ROM leaves X = the spawned spark's slot (or $01 if none free); LE5EC
     * inherits it for its geometry reads. */
    return x;
}

/* ── LF197 ($F197): proximity facing + velocity setter ──────────────────────
 * Called by L948D_t00_t01 (bank-14) to aim a spawned secondary object at the
 * player. X = spawn slot (= z2b_spawn_timer). Scratch zp: $08=speed_lo,
 * $09=speed_hi (set by caller).
 *
 * Algorithm:
 *   1. dx = z2d_player_rel_x - z2e_obj_rel_x; |dx| → $00; Y=$40 if dx>0 (obj
 *      left of player → face right), Y=0 otherwise.
 *   2. Update obj_flags[slot] bit6 (facing) from Y.
 *   3. dy = obj_y_hi_04a0[0] - obj_y_hi_04a0[slot]; PHP (save carry/direction);
 *      |dy| → $01.
 *   4. Compare |dy| vs |dx|:
 *      dx-dominant (|dx| > |dy|):
 *        xvel_hi=$09, xvel_lo=$08 (full speed in X direction)
 *        yvel = div16($09:$08 * |dy| / |dx|)
 *        → write xvel and yvel to slot
 *      dy-dominant (|dy| >= |dx|):
 *        yvel_hi=$09, yvel_lo=$08 (full speed in Y direction)
 *        xvel = div16($09:$08 * |dx| / |dy|)
 *        → write xvel and yvel to slot
 *   5. PLP; if carry clear (obj below player): negate yvel (EOR #FF, ADC #0/1).
 *
 * Note: ROM uses zp $0A-$0D as LC874 input regs. Slot X is reloaded via
 *       LDX $2B after LC874 calls.
 */

/* Byte-faithful port of ROM LC874 ($C874) used by LF197's aim scaling.  Unlike
 * mm2_div16_lc874 (a clean divide), LC874's inner loop does `stx $09` — it
 * discards the remainder low-byte subtraction and only reduces the high byte —
 * so it returns the ROM's actual (saturating) quotient, e.g. $7E00/$0042 = $FFFF.
 * Verified against a live FCEUX $C874/$C8B0 hook. */
static void lc874_rom(uint8_t div_lo, uint8_t div_hi,
                      uint8_t divisor_lo, uint8_t divisor_hi,
                      uint8_t *q_lo, uint8_t *q_hi)
{
    uint8_t a = div_lo, b = div_hi, c = divisor_lo, d = divisor_hi;
    uint8_t t10 = 0u, t11 = 0u;
    int i;
    if ((uint8_t)(a | b | c | d) == 0u) { *q_lo = 0u; *q_hi = 0u; return; }
    for (i = 0; i < 16; i++) {
        uint32_t chain = ((uint32_t)t11 << 24) | ((uint32_t)b << 16) |
                         ((uint32_t)a << 8) | t10;
        chain = (chain << 1) & 0xFFFFFFFFu;
        t11 = (uint8_t)(chain >> 24); b = (uint8_t)(chain >> 16);
        a   = (uint8_t)(chain >> 8);  t10 = (uint8_t)chain;
        {
            int lo = (int)b - (int)c;              /* sec; lda $0B; sbc $0C */
            int borrow = (lo < 0) ? 1 : 0;
            int hi = (int)t11 - (int)d - borrow;   /* lda $11; sbc $0D */
            if (hi >= 0) {                          /* bcc skips store when hi<0 */
                t11 = (uint8_t)hi;                  /* sta $11 (stx $09 drops lo) */
                t10 = (uint8_t)(t10 + 1u);          /* inc $10 */
            }
        }
    }
    *q_lo = t10;   /* $0E = $10 */
    *q_hi = a;     /* $0F = $0A */
}

void mm2_aim_velocity_lf197(MM2FrameState *frame, uint8_t slot,
                            uint8_t speed_lo, uint8_t speed_hi)
{
    uint8_t abs_dx, abs_dy;
    uint8_t face_right;
    uint8_t dy_positive;
    uint8_t xvel_lo_out, xvel_hi_out;
    uint8_t yvel_lo_out, yvel_hi_out;
    uint8_t object_y;

    if (frame == NULL) { return; }
    if (slot > 15u)    { return; }
    object_y = frame->obj_dispatch_secondary ? frame->obj_2_y_hi_04b0[slot]
                                              : frame->obj_y_hi_04a0[slot];

    /* Step 1: dx = player_rel_x - obj_rel_x; |dx| and facing */
    {
        uint8_t dx_raw;
        /* SEC; LDA $2D; SBC $2E.  Port (WIDE SPAWN): 16-bit, capped. */
        if (frame->port_wide_spawn != 0u) {
            long d = (long)frame->z2d_player_rel_x - wide_relx(frame, slot);
            dx_raw     = wide_sat(d);
            face_right = (uint8_t)(d >= 0L);
        } else if (frame->z2d_player_rel_x >= frame->z2e_obj_rel_x) {
            dx_raw    = (uint8_t)(frame->z2d_player_rel_x - frame->z2e_obj_rel_x);
            face_right = 1u;  /* Y=$40: obj is left of/equal player → face right */
        } else {
            dx_raw    = (uint8_t)(frame->z2e_obj_rel_x - frame->z2d_player_rel_x);
            face_right = 0u;
        }
        abs_dx = dx_raw;
    }

    /* Step 2: update obj_flags bit6 (facing) */
    MM2_OFLAGS(frame, slot) &= (uint8_t)~0x40u;
    if (face_right) {
        MM2_OFLAGS(frame, slot) |= 0x40u;
    }

    /* Step 3: dy = player_y - obj_y[slot]; |dy| and direction */
    {
        uint8_t dy_raw;
        /* SEC; LDA $04A0; SBC $04A0,X */
        if (frame->obj_y_hi_04a0[0] >= object_y) {
            dy_raw    = (uint8_t)(frame->obj_y_hi_04a0[0] - object_y);
            dy_positive = 1u; /* player is below (or equal) obj */
        } else {
            dy_raw    = (uint8_t)(object_y - frame->obj_y_hi_04a0[0]);
            dy_positive = 0u; /* player is above obj */
        }
        abs_dy = dy_raw;
    }

    /* Step 4: velocity assignment based on dominant axis (ROM F1CF / F20A).
     * Both divisions use the ROM's exact LC874 arg + result order (no swaps);
     * the second divide's divisor is the first quotient {q1_hi:q1_lo}. */
    if (abs_dy < abs_dx) {
        /* dx-dominant: xvel = full speed, yvel = scaled */
        uint8_t q1_lo, q1_hi, q2_lo, q2_hi;
        xvel_hi_out = speed_hi;
        xvel_lo_out = speed_lo;
        lc874_rom(0u, abs_dx, speed_lo, speed_hi, &q1_lo, &q1_hi);
        lc874_rom(0u, abs_dy, q1_lo, q1_hi, &q2_lo, &q2_hi);
        yvel_hi_out = q2_hi;
        yvel_lo_out = q2_lo;
    } else {
        /* dy-dominant: yvel = full speed, xvel = scaled */
        uint8_t q1_lo, q1_hi, q2_lo, q2_hi;
        yvel_hi_out = speed_hi;
        yvel_lo_out = speed_lo;
        lc874_rom(0u, abs_dy, speed_lo, speed_hi, &q1_lo, &q1_hi);
        lc874_rom(0u, abs_dx, q1_lo, q1_hi, &q2_lo, &q2_hi);
        xvel_hi_out = q2_hi;
        xvel_lo_out = q2_lo;
    }

    /* Step 5 (ROM F242): plp; bcc $F259 — negate yvel when the dy subtract left
     * carry SET (player_Y >= obj_Y = dy_positive).  The negate runs with that
     * carry still set, so `eor #$FF; adc #$01` on the low byte computes
     * (1 - yvel), a deliberate off-by-one vs a clean two's-complement negate
     * (e.g. yvel $0000 -> $0001). */
    if (dy_positive) {
        uint16_t t_lo = (uint16_t)(uint8_t)(yvel_lo_out ^ 0xFFu) + 0x01u + 1u;
        uint8_t  carry = (uint8_t)(t_lo >> 8u);
        yvel_lo_out = (uint8_t)t_lo;
        yvel_hi_out = (uint8_t)((uint8_t)(yvel_hi_out ^ 0xFFu) + carry);
    }

    /* LF197 writes $0600/$0620/$0640/$0660,X via the shared velocity accessor:
     * physical aliases for a migrated secondary object, shared arrays otherwise. */
    *v_xhi(frame, slot) = xvel_hi_out;
    *v_xlo(frame, slot) = xvel_lo_out;
    *v_yhi(frame, slot) = yvel_hi_out;
    *v_ylo(frame, slot) = yvel_lo_out;
}

/* ── LF02C ($F02C, fixed): Y-axis tile collision resolver ────────────────────
 * Probes two corners (left+right at ±z01) in the Y direction of motion.
 * table_F150[type] converts raw collision type (0–8) → 0=passable, 1=solid.
 * If either corner hits a solid tile: snaps obj_y_hi to tile boundary,
 * clears obj_y_lo, and if gravity (obj_flags bit2) sets settling yvel=$FF.C0.
 * Inputs: slot, z01=X half-width, z02=Y half-height.
 * Scratch: z00, z02, z08, z09, z0a, z0b (all scratch, not preserved).
 *
 * Called standalone (Y-only) from bank-14 collision code, or tail-called from
 * LF0CF (X-axis resolver).  LF0CF always falls through to LF02C afterward.
 */
static const uint8_t k_lf150_solidity[9] = {0,1,0,1,0,1,1,1,1};

void mm2_y_collision_lf02c(MM2FrameState *frame, uint8_t slot,
                            uint8_t z01, uint8_t z02,
                            const uint8_t *collision_bank_16k)
{
    if (frame == NULL) { return; }
    if (slot > 15u) { return; }

    /* Pool-aware position. ROM `$04A0,X`/`$0460,X`/`$0440,X` with X=16..31 for
     * L925B secondary objects aliases the pool-B arrays. The ROM branch
     * `CPX #$0F; BCS $F060` selects real level-tile collision (LCBC3) whenever
     * X >= $0F; for secondary objects X = 16+slot is always >= $0F, so they
     * ALWAYS run tile collision — never the LCBA2 object-vs-player hitbox scan.
     * Primary objects keep the ROM's slot-15-only tile path. */
    uint8_t  sec   = frame->obj_dispatch_secondary;
    uint8_t *p_yhi = sec ? &frame->obj_2_y_hi_04b0[slot]   : &frame->obj_y_hi_04a0[slot];
    uint8_t *p_ylo = sec ? &frame->obj_2_y_lo_04d0[slot]   : &frame->obj_y_lo_04c0[slot];
    uint8_t *p_xhi = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    uint8_t *p_xpg = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    int      use_tile = (sec != 0u) || (slot >= 15u);

    /* Signed Y velocity: negative (bit7 set) means moving DOWN on screen.
     * ROM reads $0640,X; for a secondary object whose velocity lives in the
     * physical aliases (X=16+slot), that byte is obj_hitbox_x_cmp_0650. */
    uint8_t *p_yvhi  = v_yhi(frame, slot);
    uint8_t *p_yvlo  = v_ylo(frame, slot);
    uint8_t yvel_hi = *p_yvhi;
    int     moving_down = (yvel_hi & 0x80u) != 0u; /* N flag */

    /* Probe Y: lead edge in direction of motion */
    uint8_t probe_y;
    if (moving_down) {
        probe_y = (uint8_t)(*p_yhi + z02); /* below bottom */
    } else {
        probe_y = (uint8_t)(*p_yhi - z02); /* above top */
    }
    uint8_t z0a = probe_y;
    uint8_t z0b = 0u;

    uint8_t x_hi   = *p_xhi;
    uint8_t x_page = *p_xpg;

    /* ── Probe 1: right corner (x + z01) ──────────────────────────────────── */
    uint16_t r16 = (uint16_t)x_hi + z01;
    uint8_t  z08 = (uint8_t)r16;
    uint8_t  z09 = (uint8_t)(x_page + (uint8_t)(r16 >> 8u));
    uint8_t  z00;
    if (!use_tile) {
        /* ROM LF02C X<$0F: LCBA2 (entity) falls through to LCBC3's tile probe on
         * no entity match — else a floor/ceiling tile is never seen. */
        z00 = mm2_hitbox_scan_lcba2_pg(frame, z08, z09, z0a);
        if (z00 == 0u) {
            z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
        }
    } else {
        z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
    }
    uint8_t sol1 = (z00 < 9u) ? k_lf150_solidity[z00] : 0u;

    /* ── Probe 2: left corner (x − z01) ───────────────────────────────────── */
    /* SEC+SBC: 16-bit subtract with borrow propagation */
    uint16_t l16 = (uint16_t)x_hi - (uint16_t)z01;
    z08 = (uint8_t)l16;
    z09 = (uint8_t)(x_page - (uint8_t)((l16 >> 8u) & 1u));
    if (!use_tile) {
        z00 = mm2_hitbox_scan_lcba2_pg(frame, z08, z09, z0a);
        if (z00 == 0u) {
            z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
        }
    } else {
        z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
    }
    uint8_t sol2 = (z00 < 9u) ? k_lf150_solidity[z00] : 0u;
    uint8_t combined = sol1 | sol2;

    /* $F091: sta $00 — write combined collision result to ZP $00 for callers (e.g. L96E5) */
    frame->z00_col_result = combined;

    if (combined == 0u) { return; } /* $F093: beq → no Y collision */

    /* ── Snap Y to tile boundary ───────────────────────────────────────────── */
    uint8_t nibble = probe_y & 0x0Fu;
    uint8_t snapped_y;
    if (moving_down) {
        /* Hit floor: pull up so bottom edge sits on tile top */
        snapped_y = (uint8_t)(*p_yhi - nibble);
    } else {
        /* Hit ceiling: push down so top edge sits on tile bottom (+16−nibble) */
        snapped_y = (uint8_t)(*p_yhi + (uint8_t)(16u - nibble));
    }
    *p_yhi = snapped_y;
    *p_ylo = 0u;

    /* Settling velocity if gravity flag (bit2 of obj_flags_0420) */
    if (MM2_OFLAGS(frame, slot) & 0x04u) {
        *p_yvlo = 0xC0u;
        *p_yvhi = 0xFFu;
    }
}

/* ── LF0CF ($F0CF, fixed): X-axis tile collision resolver ────────────────────
 * Probes one corner in the X direction of motion (uses obj_flags bit6=right).
 * Snaps obj_x_hi/obj_x_page_0440 to tile boundary on collision.
 * Always tail-calls mm2_y_collision_lf02c after X check (even if no X hit).
 * Inputs: slot, z01=X half-width, z02=Y half-height.
 */
void mm2_xy_collision_lf0cf(MM2FrameState *frame, uint8_t slot,
                             uint8_t z01, uint8_t z02,
                             const uint8_t *collision_bank_16k)
{
    if (frame == NULL) { return; }
    if (slot > 15u) { return; }

    /* Pool-aware position + tile-vs-hitbox selection — see mm2_y_collision_lf02c
     * for the ROM `CPX #$0F` rationale (secondary X=16+slot always tile-collides
     * on the pool-B arrays). Primary path is unchanged. */
    uint8_t  sec   = frame->obj_dispatch_secondary;
    uint8_t *p_yhi = sec ? &frame->obj_2_y_hi_04b0[slot]   : &frame->obj_y_hi_04a0[slot];
    uint8_t *p_xhi = sec ? &frame->obj_2_x_hi_0470[slot]   : &frame->obj_x_hi_0460[slot];
    uint8_t *p_xpg = sec ? &frame->obj_2_x_page_0450[slot] : &frame->obj_x_page_0440[slot];
    int      use_tile = (sec != 0u) || (slot >= 15u);

    uint8_t z0a = *p_yhi;
    uint8_t z0b = 0u;

    int moving_right = (MM2_OFLAGS(frame, slot) & 0x40u) != 0u;

    uint8_t x_hi   = *p_xhi;
    uint8_t x_page = *p_xpg;
    uint8_t z08, z09;

    if (moving_right) {
        /* Probe one pixel past right edge: SEC → ADC z01 → +carry */
        uint16_t r16 = (uint16_t)x_hi + (uint16_t)z01 + 1u;
        z08 = (uint8_t)r16;
        z09 = (uint8_t)(x_page + (uint8_t)(r16 >> 8u));
    } else {
        /* Probe one pixel past left edge: CLC → SBC z01 → −borrow
         * CLC gives C=0, so SBC subtracts (z01 + 1) total from x_hi.
         * Page borrow: if x_hi < (z01 + 1), subtract 1 from x_page. */
        uint16_t l16 = (uint16_t)x_hi - (uint16_t)z01 - 1u;
        z08 = (uint8_t)l16;
        z09 = (x_hi < (z01 + 1u))
              ? (uint8_t)(x_page - 1u)
              : x_page;
    }

    uint8_t z00;
    if (!use_tile) {
        /* ROM LF0CF X<$0F path: LCBA2 (entity scan) falls through to LCBC3's
         * tile probe on no entity match — else a horizontal wall (a tile, not
         * an entity) is never seen (e.g. Item-2 flying through a wall). */
        z00 = mm2_hitbox_scan_lcba2_pg(frame, z08, z09, z0a);
        if (z00 == 0u) {
            z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
        }
    } else {
        z00 = mm2_wall_collision_lcbc3(frame, z08, z09, z0a, z0b, collision_bank_16k);
    }
    uint8_t solid = (z00 < 9u) ? k_lf150_solidity[z00] : 0u;

    /* ROM LF10C: `sta $03` — record the X-axis solidity before the snap so
     * callers can distinguish a horizontal wall hit from a floor/ceiling hit. */
    frame->z03_xcol_result = solid;

    if (solid != 0u) {
        uint8_t nibble = z08 & 0x0Fu;
        if (moving_right) {
            /* Hit right wall: snap left (x_hi − nibble) */
            uint16_t s16 = (uint16_t)x_hi - nibble;
            *p_xhi = (uint8_t)s16;
            *p_xpg = (uint8_t)(x_page - (uint8_t)((s16 >> 8u) & 1u));
        } else {
            /* Hit left wall: snap right (x_hi + 16−nibble) */
            uint16_t s16 = (uint16_t)x_hi + (uint8_t)(16u - nibble);
            *p_xhi = (uint8_t)s16;
            *p_xpg = (uint8_t)(x_page + (uint8_t)(s16 >> 8u));
        }
    }

    /* Always call Y resolver (tail-call in ROM: JMP LF02C) */
    mm2_y_collision_lf02c(frame, slot, z01, z02, collision_bank_16k);
}

/* ── LCBC3 ($CBC3, fixed bank): wall/platform tile collision query ────────
 * Reads the bankswitched PRG collision bank (selected by z2a_zone & 7) to
 * determine the collision type at a tile coordinate encoded in ZP scratch
 * registers $08/$09/$0A/$0B.
 *
 * $08 = coarse+sub X (bits[7:5] = column hi; bit4 = Y sub-index selector).
 * $09 = tile Y row (determines page: CPU $8500 + z09 * 64 + col_idx).
 * $0A = sub-X component (bits[7:5] = column lo; bit4 = Y sub-index selector;
 *       bits[7:5] cleared to 0 if $0B is negative).
 * $0B = delta-Y: if > 0 (positive, non-zero) → no collision (return 0);
 *                if < 0 (negative) → clear $0A, proceed;
 *                if = 0 → proceed normally.
 *
 * Algorithm:
 *   col_idx = (($0A >> 5) & 7) | (($08 >> 2) & $38)   [6-bit column]
 *   tile_type = collision_bank[$500 + z09*64 + col_idx] [first bank read]
 *   y2 = 2*(bit4($08)!=0) + (bit4($0A)!=0)             [0-3 sub-entry]
 *   attr_byte = collision_bank[((tile_type>>6)<<8)
 *                              +((tile_type&$3F)<<2)+y2] [attribute read]
 *   raw = (attr_byte >> 6) & 3
 *   if bit7(attr_byte) == 0: return raw (0 or 1)
 *   else: return k_cc47[z2a_zone*2 + (raw-2)]           [zone remap]
 *
 * ROM (LCC47): `lda $2A; asl a; adc $00; tax; lda LCC47,x` — the index uses
 * the FULL z2a byte (not masked), and the table spans all zones (robots 0-7 at
 * indices 0-15, Wily 8-13 at 16-27).  Two remapped classes per zone:
 *   raw==2 → even index, raw==3 → odd index.
 * Per-zone meaning of the remapped codes drives L8C6A dispatch:
 *   $02/$03 = solid/wall, $00 = passable, $04 = ladder-top, $05/$06 = moving
 *   platform dispatch, $07 = ice/slippery dispatch (all in the [5,7] range are
 *   "special" tiles handled by L8C6A, NOT the $03 death-pit branch).
 * Critical: Flash Man (zone 5) ice floor = raw3 → LCC47[11]=$07 (dispatch, not
 * death); Metal Man (zone 6) platform = raw2/raw3 → LCC47[12/13]=$05/$06
 * (moving-platform dispatch).  The old (z2a&3)*2 + 8-byte table misdecoded both
 * as $03 (death) / $02 (plain floor).
 *
 * Fixed-bank table at $CC47 (28 data bytes before the trailing code bytes):
 */
/* 28 B, from the player's assets (MM2_ETBL_CC47_LUT); bound in fl_bind_tables. */
static const uint8_t *k_cc47_lut;

static uint8_t s_lcbc3_tile(const MM2FrameState *frame,
                             uint8_t z08, uint8_t z09,
                             uint8_t z0a, uint8_t z0b,
                             const uint8_t *collision_bank_16k)
{
    if (frame == NULL || collision_bank_16k == NULL) { return 0u; }

    /* $0B check: positive (non-zero without sign bit) → no collision */
    if (z0b != 0u && (z0b & 0x80u) == 0u) { return 0u; }

    /* Negative $0B: clear $0A (the ROM does STA $0A) */
    if (z0b & 0x80u) { z0a = 0u; }

    /* Compute 6-bit column index:
     *   bits[5:3] from z08 bits[7:5]; bits[2:0] from z0a bits[7:5] */
    uint8_t col_idx = (uint8_t)(((z0a >> 5u) & 0x07u) | ((z08 >> 2u) & 0x38u));

    /* First read: tile type from collision map row.
     *   CPU address = $8500 + z09*64 + col_idx; bank offset = CPU - $8000 */
    uint16_t off1 = (uint16_t)(0x0500u + ((uint16_t)z09 << 6u) + col_idx);
    if (off1 >= 0x4000u) { return 0u; }
    uint8_t tile_type = collision_bank_16k[off1];

    /* Second read: attribute byte from per-tile-type attribute table.
     *   Pointer: $0C = (tile_type<<2)&0xFF; $0D = $80|(bit7<<1)|bit6
     *   → bank offset = (tile_type>>6)*256 + (tile_type&0x3F)*4 + y2 */
    uint8_t y2 = 0u;
    if (z08 & 0x10u) { y2 = (uint8_t)(y2 + 2u); }
    if (z0a & 0x10u) { y2 = (uint8_t)(y2 + 1u); }
    uint16_t off2 = (uint16_t)(((uint16_t)(tile_type >> 6u) << 8u) +
                                ((uint16_t)(tile_type & 0x3Fu) << 2u) + y2);
    /* off2 max = 3*256 + 63*4 + 3 = 768+252+3 = 1023 < 0x4000: always in bounds */
    uint8_t attr = collision_bank_16k[off2];

    /* Extract top 2 bits of attr */
    uint8_t raw = (uint8_t)((attr >> 6u) & 0x03u);

    /* If bit7(attr) == 0: return raw as-is (types 0-1) */
    if ((attr & 0x80u) == 0u) { return raw; }

    /* Zone-dependent remap for upper types (raw was 2 or 3 → subtract 2 → 0 or 1).
     * ROM: `lda $2A; asl a; adc $00; tax; lda LCC47,x` — full z2a byte, 8-bit
     * ASL (wraps mod 256). */
    raw = (uint8_t)(raw - 2u);
    /* Port: an MM1 stage whose codes the zone's pair cannot express (Ice)
     * carries its own pair in the port block (mm1_convert.h). */
    if (mm2_zone_mm1_stage(frame) != 0u &&
        collision_bank_16k[MM1_PB_OFFSET + MM1_PB_MAGIC] == MM1_PB_MAGIC_VALUE &&
        collision_bank_16k[MM1_PB_OFFSET + MM1_PB_CC47_ON] != 0u) {
        return collision_bank_16k[MM1_PB_OFFSET + MM1_PB_CC47 + raw];
    }
    uint8_t x = (uint8_t)((uint8_t)(frame->z2a_zone << 1u) + raw);
    if (x >= (uint8_t)(MM2_ETBL_LEN_CC47_LUT)) { return 0u; }
    return k_cc47_lut[x];
}

/* PORT-ADDED FLOOR (gauntlet).
 *
 * An arena whose own geometry has no floor gets one here.  This is the single
 * level-geometry routine every probe funnels into -- the player's through
 * LCBA2, and every object's through LF02C -- so a floor added here is one the
 * whole world stands on.  It first lived in the LCBA2 scan, which only the
 * PLAYER reaches; the Mecha Dragon's boss drops fell straight through it and
 * out of the arena, because LF02C goes to the tile lookup direct.
 *
 * Strictly additive: only ever turns EMPTY into solid, so real geometry --
 * including anything non-solid a tile deliberately is, like a ladder or a
 * spike -- always wins.  Class 1 is what a real floor tile returns, and
 * LF150 maps it to solid for the object path.  Kept to the same vertical page
 * (z0b == 0) so it cannot leak into another room.
 */
uint8_t mm2_wall_collision_lcbc3(const MM2FrameState *frame,
                                  uint8_t z08, uint8_t z09,
                                  uint8_t z0a, uint8_t z0b,
                                  const uint8_t *collision_bank_16k)
{
    uint8_t r = s_lcbc3_tile(frame, z08, z09, z0a, z0b, collision_bank_16k);

    /* PORT: an MM1 stage's special blocks (mm1_convert.h) -- Guts blocks and
     * plain solids -- are solid to everything that probes the map here...
     * Doors (type 3) are not: MM2's own door code takes Mega Man through
     * them.  Strictly additive, like the floor below. */
    if (r == 0u && z0b == 0u && frame != NULL && collision_bank_16k != NULL &&
        mm2_zone_mm1_stage(frame) != 0u &&
        collision_bank_16k[MM1_PB_OFFSET + MM1_PB_MAGIC] == MM1_PB_MAGIC_VALUE &&
        /* ... except through the boss intro, from the boss segment's entry
         * until the fight (MM1's zjoy1_force_pressed_flag): Bomb's and
         * Elec's hatches let Mega Man in. */
        !(frame->z20_scroll_x_hi >= collision_bank_16k[MM1_PB_OFFSET + MM1_PB_BOSS_PAGE] &&
          frame->mm1obj.bp < 5u && !frame->mm1obj.boss_dead) &&
        !(frame->mm1obj.refight != 0u && frame->mm1obj.bp < 5u)) {
        uint8_t t = mm1_special_block_at(collision_bank_16k, z09, z08, z0a);
        if (t == 1u || t == 2u) { return 1u; }
    }

    if (r == 0u && frame != NULL && frame->ga_floor_y != 0u &&
        z0b == 0u && z0a >= frame->ga_floor_y) {
        return 1u;
    }
    return r;
}

/* ── L948D ($948D, bank 14): type-0/type-1 secondary object handler ─────────
 * ROM layout at $948D (bank14). Called as obj_update_handler (slot X = $2B).
 *
 * ROM-table velocities for straight-shot path (z4a_weapon_sub & 3 == 0):
 *   $DA01=xvel_hi, $DA02=xvel_lo, $DA21=yvel_hi, $DA22=yvel_lo.
 * ROM table $9521[Y]: timer values for transition-to-falling state (Y = z4a&1).
 *   $9521[0]=$19, $9521[1]=$4A.
 *
 * State machine:
 *   obj_state_04e0[slot] != 0 → tick path (L9501):
 *     DEC state. Advance anim: if anim==4 clear it; if anim==7 clear draw.
 *     Call mm2_object_step_leeba; return its result.
 *
 *   obj_state_04e0[slot] == 0, obj_link_0110[slot] == 0 (first spawn):
 *     link=1; state=$14; anim=5.
 *     if z4a_weapon_sub & 3 != 0: speed_hi=$02, speed_lo=$0C → mm2_aim_velocity_lf197.
 *     else: mm2_facing_dist_lefee; load ($DA01/$DA02/$DA21/$DA22) as xvel/yvel;
 *       if yvel_lo ($DA22) != 0: tick path immediately.
 *       else: fall to transition-to-falling path.
 *     → tick path.
 *
 *   obj_state_04e0[slot] == 0, obj_link_0110[slot] != 0 (transition to falling):
 *     Clear anim, clear link.
 *     state = k_l9521_timer[z4a_weapon_sub & 1].
 *     xvel = 0. yvel_hi=$FF, yvel_lo=$3C.
 *     → tick path.
 */
static const uint8_t k_l9521_timer[2] = { 0x19u, 0x4Au };

#include "mm2_object_handlers2.inc"

/* ── L99F9 ($99F9, bank 0D): scroll-phase tick ──────────────────────────────
 * If z22==0 and zae!=0, returns immediately.
 * Else: z21 += $80; carry into z22. If z22 reaches $F0, set zae=2 and z22=0.
 * ---------------------------------------------------------------------------*/
void mm2_scroll_phase_tick_l99f9(MM2FrameState *frame)
{
    uint16_t sum;
    uint16_t phase;

    if (frame->z22_scroll_phase == 0u && frame->zae_scroll_mode != 0u) {
        return;
    }

    sum = (uint16_t)frame->z21_scroll_sub + 0x80u;
    frame->z21_scroll_sub = (uint8_t)sum;

    phase = (uint16_t)frame->z22_scroll_phase + (uint16_t)(sum >> 8);
    if ((uint8_t)phase == 0xF0u) {
        frame->zae_scroll_mode = 2u;
        frame->z22_scroll_phase = 0u;
        return;
    }
    frame->z22_scroll_phase = (uint8_t)phase;
}

/* ── L9A1D ($9A1D, bank 0D): table-driven OAM strip write at $02EC ───────────
 * Base Y:
 *   zae!=0 -> $6F.
 *   zae==0 -> (0x5F-z22) and continue only when z22 > 0x5F.
 * Then 5 iterations (x=0,4,...,16):
 *   y = table[x] + base; if carry or y>=0xF0 skip;
 *   else write 4 bytes to oam_0200[0xEC+x..0xEF+x] from table row.
 * ---------------------------------------------------------------------------*/
/* 20 B, from the player's assets (MM2_ETBL_L9A1D_OAM_QUAD); bound in fl_bind_tables. */
static const uint8_t *k_l9a1d_oam_quad;

void mm2_oam_strip_l9a1d(MM2FrameState *frame)
{
    uint8_t base;
    uint8_t i;

    if (frame->zae_scroll_mode == 0u) {
        if (frame->z22_scroll_phase <= 0x5Fu) {
            return;
        }
        base = (uint8_t)(0x5Fu - frame->z22_scroll_phase);
    } else {
        base = 0x6Fu;
    }

    for (i = 0u; i < 20u; i += 4u) {
        uint16_t y = (uint16_t)k_l9a1d_oam_quad[i] + base;
        if ((y & 0x100u) != 0u || (uint8_t)y >= 0xF0u) {
            continue;
        }
        frame->oam_0200[0xECu + i]     = (uint8_t)y;
        frame->oam_0200[0xEDu + i]     = k_l9a1d_oam_quad[i + 1u];
        frame->oam_0200[0xEEu + i]     = k_l9a1d_oam_quad[i + 2u];
        frame->oam_0200[0xEFu + i]     = k_l9a1d_oam_quad[i + 3u];
    }
}

/* ── L847E ($847E, bank 0D): clear scroll/control globals and temps ─────────
 * ROM: lda #$00; sta $1F,$20,$22,$21,$B5,$B6,$B7,$B8,$B9,$0354,$0355; rts
 * ---------------------------------------------------------------------------*/
void mm2_scroll_reset_l847e(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (frame == NULL) { return; }
    frame->z1f_scroll_x_lo = 0u;
    frame->z20_scroll_x_hi = 0u;
    frame->z22_scroll_phase = 0u;
    frame->z21_scroll_sub = 0u;
    frame->zb5_scroll_aux0 = 0u;
    frame->zb6_scroll_aux1 = 0u;
    frame->zb7_scroll_aux2 = 0u;
    frame->zb8_scroll_aux3 = 0u;
    frame->zb9_scroll_aux4 = 0u;
    frame->z0354_scroll_tmp0 = 0u;
    frame->z0355_scroll_tmp1 = 0u;
    /* $0354/$0355 are the LC427 palette-animation frame count and step speed.
     * LC427 reads them from the NMI state (pal_frame_count_0354 /
     * pal_step_speed_0355); the frame-side copies are a shadow, so clearing
     * only those left the previous room's palette animation running through
     * every scene that calls L847E (the Wily-castle intros, stage select,
     * the weapon-get screen). */
    if (nmi != NULL) {
        nmi->pal_frame_count_0354 = 0u;
        nmi->pal_step_speed_0355  = 0u;
    }
}

/* ── L829E ($829E, bank 0D): copy 32-byte pattern row into $0356-$0375 ──────
 * ROM: ldy #$1F; loop: lda L8499,x; sta $0356,y; dex; dey; bpl loop; rts
 * Caller chooses x_start (seen values: $1F and $3F).
 * ---------------------------------------------------------------------------*/
/* 64 B, from the player's assets (MM2_ETBL_L829E_L8499); bound in fl_bind_tables. */
static const uint8_t *k_l829e_l8499;

void mm2_pattern_copy_l829e(MM2FrameState *frame, uint8_t x_start)
{
    int y;
    int x = x_start;
    for (y = 31; y >= 0; y--) {
        frame->obj_pattern_0356[y] = k_l829e_l8499[(uint8_t)x & 0x3Fu];
        x--;
    }
}

/* ── L82AB ($82AB, bank 0D): zone remap from anim-phase and current zone ─────
 * ROM: a=$27>>4; if a==0 or a>=9 return;
 *      z00=a-1; x=(z2a<<3)+z00; z2a=L82CA[x].
 * ---------------------------------------------------------------------------*/
/* 72 B, from the player's assets (MM2_ETBL_L82AB_L82CA); bound in fl_bind_tables. */
static const uint8_t *k_l82ab_l82ca;

void mm2_zone_anim_map_l82ab(MM2FrameState *frame)
{
    uint8_t a = (uint8_t)(frame->z27_anim_phase >> 4);
    if (a == 0u || a >= 9u) {
        return;
    }
    a--;
    frame->z2a_zone = k_l82ab_l82ca[(uint8_t)((frame->z2a_zone << 3) + a)];
}

/* ── L9115 ($9115, bank 0E): table-driven pattern fanout ─────────────────────
 * Gate: if z2a==3 and z38==4, return.
 * Else y=L9148[z2a]; if y==0 return.
 * fd=L9164[z2a]; x=L9156[z2a]; repeat fd times:
 *   a=L9172[x]; write same byte to $0356,$0376,$0386,$0396,$03A6 at index y;
 *   x--, y--.
 * ---------------------------------------------------------------------------*/
/* 14 B, from the player's assets (MM2_ETBL_L9115_L9148); bound in fl_bind_tables. */
static const uint8_t *k_l9115_l9148;
/* 14 B, from the player's assets (MM2_ETBL_L9115_L9156); bound in fl_bind_tables. */
static const uint8_t *k_l9115_l9156;
/* 14 B, from the player's assets (MM2_ETBL_L9115_L9164); bound in fl_bind_tables. */
static const uint8_t *k_l9115_l9164;
/* 21 B, from the player's assets (MM2_ETBL_L9115_L9172); bound in fl_bind_tables. */
static const uint8_t *k_l9115_l9172;

void mm2_pattern_fanout_l9115(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    uint8_t zone, y, fd, x;

    if (frame == NULL) return;

    zone = frame->z2a_zone;
    if (zone >= 14u) return;

    if (zone == 3u && frame->z38_stage_variant == 4u) {
        return;
    }

    y = k_l9115_l9148[zone];
    if (y == 0u) return;

    fd = k_l9115_l9164[zone];
    x  = k_l9115_l9156[zone];

    while (fd != 0u) {
        uint8_t a = k_l9115_l9172[x];
        frame->obj_pattern_0356[y] = a;
        frame->obj_pattern_0376[y] = a;
        frame->obj_pattern_0386[y] = a;
        frame->obj_pattern_0396[y] = a;
        frame->obj_pattern_03a6[y] = a;
        /* ROM $9132-$9140 writes the byte to $0356 (the LIVE palette) and to
         * the four LC427 animation frames $0376/$0386/$0396/$03A6.  In this
         * port the live palette is uploaded from nmi->pal_out_0356 /
         * nmi_palette_stream and the animation source is nmi->pal_table_0376
         * (16 bytes per frame), so route the writes there too — the
         * frame->obj_pattern_* shadows above are never uploaded.  Without this
         * the stage palette override (e.g. Bubble Man's boss corridor,
         * $9172[3..5] = 21 01 0F) never reaches the screen. */
        if (nmi != NULL) {
            nmi->pal_out_0356[y & 0x1Fu]       = a;   /* $9132 sta $0356,y */
            nmi->nmi_palette_stream[y & 0x1Fu] = a;   /* keep upload alias */
            nmi->pal_table_0376[y & 0x0Fu]         = a;   /* $9135 $0376 f0 */
            nmi->pal_table_0376[16u + (y & 0x0Fu)] = a;   /* $9138 $0386 f1 */
            nmi->pal_table_0376[32u + (y & 0x0Fu)] = a;   /* $913B $0396 f2 */
            nmi->pal_table_0376[48u + (y & 0x0Fu)] = a;   /* $913E $03A6 f3 */
        }
        x--;
        y--;
        fd--;
    }
}

/* ── L94DD ($94DD, bank 0D): conditional OAM hide then L9507 X-shift ─────────
 * z00 = (znmi_frame&8) ? 0 : 0x20.
 * if fd==0 and z00!=0: oam[0x00]=0xF8
 * if fd!=0 and z00!=0: oam[0x14 + ((fd-1)<<2)] = 0xF8
 * then run L9507 with caller delta ($08).
 * ---------------------------------------------------------------------------*/
void mm2_oam_hide_shift_l94dd(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               uint8_t fd, uint8_t delta)
{
    uint8_t z00 = ((nmi->znmi_frame & 0x08u) != 0u) ? 0x00u : 0x20u;

    if (fd == 0u) {
        if (z00 != 0u) {
            frame->oam_0200[0x00] = 0xF8u;
        }
    } else {
        uint8_t y = (uint8_t)((fd - 1u) << 2);
        if (z00 != 0u) {
            frame->oam_0200[0x14u + y] = 0xF8u;
        }
    }

    mm2_oam_shift_x_l9507(frame, delta);
}

/* ── L9529/L952B/L954D ($9529/$952B/$954D, bank 0D): 7-strip OAM draw ───────
 * Entry L9529 loads z01 from $9C,x (provided here as src_val), then:
 *   x=6..0, write 4-byte sprite entries:
 *   Y=z02_y, tile=(z01>=4 ? $90 : L956C[z01] and clear z01), attr=$01,
 *   X=L9565[x]. Returns updated Y cursor (ROM stores to $00 each iteration).
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l9529_x_l9565[7] = {
    0x4Cu, 0x44u, 0x3Cu, 0x34u, 0x2Cu, 0x24u, 0x1Cu
};
static const uint8_t k_l9529_tile_l956c[4] = {
    0x94u, 0x93u, 0x92u, 0x91u
};

uint8_t mm2_oam_strip_draw_l9529(MM2FrameState *frame,
                                  uint8_t src_val,
                                  uint8_t y_start,
                                  uint8_t z02_y)
{
    int x;
    uint8_t y = y_start;
    uint8_t z01 = src_val;

    for (x = 6; x >= 0; x--) {
        uint8_t tile;
        frame->oam_0200[y] = z02_y;

        if (z01 >= 4u) {
            z01 = (uint8_t)(z01 - 4u);
            tile = 0x90u;
        } else {
            tile = k_l9529_tile_l956c[z01];
            z01 = 0u;
        }

        frame->oam_0200[(uint8_t)(y + 1u)] = tile;
        frame->oam_0200[(uint8_t)(y + 2u)] = 0x01u;
        frame->oam_0200[(uint8_t)(y + 3u)] = k_l9529_x_l9565[(uint8_t)x];
        y = (uint8_t)(y + 4u);
    }

    return y;
}

/* ── L829A ($829A, bank 0D): jsr LA52D; rts ─────────────────────────────────*/
void mm2_wrapper_l829a(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_ppu_reset_shadow_la52d(frame, nmi);
}

/* ── LA519 ($A519, bank 0D): jsr LA52D; rts ─────────────────────────────────*/
void mm2_wrapper_la519(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_ppu_reset_shadow_la52d(frame, nmi);
}

/* ── LBC5E ($BC5E, bank 0D): jsr LA52D; rts ─────────────────────────────────*/
void mm2_wrapper_lbc5e(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    mm2_ppu_reset_shadow_la52d(frame, nmi);
}

/* ── L9396 ($9396, bank 0D): build boss HUD OAM ──────────────────────────────
 * Writes the full boss status bar sprite table into oam_0200, then shifts all
 * sprite X positions by the computed screen offset.
 *
 * Layout (normal mode, zfe==0):
 *   OAM[0..19]  — 5 fixed header sprites from L962C
 *   OAM[20..43] — 6 weapon-icon slot sprites (tile from L9640[0..5])
 *                 sprite hidden (Y=$F8) if weapon bit clear in z07
 *   OAM[44..47] — 1-sprite boss HP header from L964C[0..3]
 *   OAM[48..]   — 7-strip boss HP bar (mm2_oam_strip_draw_l9529 entry L952B)
 *   OAM[..]     — 0..5 weapon energy strips (L9529, only if weapon bit set)
 *   OAM[..]     — 0..za7 "PASS" sprites (tile=$13, Y=$A4)
 *
 * Layout (boss bar mode, zfe!=0):
 *   OAM[0..19]  — 5 fixed header sprites from L962C
 *   OAM[20..43] — 6 weapon-icon slot sprites (tile from L9640[6..11])
 *   OAM[44..63] — 5-sprite display from L964C[4..23]
 *   OAM[64..]   — 0..6 weapon energy strips (x=5..10)
 *   OAM[..]     — 2-sprite boss count (tens/units, tiles $14+quot/$14+rem)
 *
 * Final step: mm2_oam_hide_shift equivalent:
 *   blink: if znmi_frame bit3 clear, hide sprite at (zfd==0 ? 0 : $14+(zfd-1)*4)
 *   shift all X bytes by z08 = ($52 & $E0) - z1f
 *
 * z52:         value of RAM $52 (screen ptr hi, = ($1F+$80)&$E0|$04)
 * zfd:         boss slot index for blink ($00=main, 1..6=sub, 7=no blink)
 * zfe:         mode (0=normal weapon/HP bar, nonzero=boss count bar)
 * obj_hp_06c0: value of $06C0 (boss HP, only used when zfe==0)
 * ---------------------------------------------------------------------------*/
/* 20 B, from the player's assets (MM2_ETBL_L9396_OAM_INIT_L962C); bound in fl_bind_tables. */
static const uint8_t *k_l9396_oam_init_l962c;
/* 12 B, from the player's assets (MM2_ETBL_L9396_TILE_L9640); bound in fl_bind_tables. */
static const uint8_t *k_l9396_tile_l9640;
/* 24 B, from the player's assets (MM2_ETBL_L9396_SPRITE_L964C); bound in fl_bind_tables. */
static const uint8_t *k_l9396_sprite_l964c;

void mm2_boss_hud_oam_l9396(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              uint8_t z52, uint8_t zfd, uint8_t zfe,
                              uint8_t obj_hp_06c0)
{
    uint8_t z00, z01, z02, z03, z04, z07, z08;
    uint8_t y;
    int     xi, x;

    mm2_oam_clear_lcc6c(frame);

    /* z08 = sprite X shift delta = ($52 & $E0) - $1F */
    z08 = (uint8_t)((z52 & 0xE0u) - frame->z1f_scroll_x_lo);

    /* Copy 5-sprite header strip from L962C → oam_0200[0..19] */
    for (y = 0u; y < 20u; y++) {
        frame->oam_0200[y] = k_l9396_oam_init_l962c[y];
    }
    /* y == 20 */

    if (zfe == 2u) {
        /* Port: page 3, MM1's weapons (ids 12-18; M5): seven icons, MM1's
         * letters C I B F E G M (I and G swapped into $12/$13 while this page
         * shows), and seven energy strips.  The seventh icon sits at OAM
         * $2C, the row the blink tail hides for FD 7. */
        static const uint8_t k_letters[7] = { 0x10u, 0x12u, 0x9Du, 0x9Au, 0x96u, 0x13u, 0x9Eu };
        z07 = frame->port_wpn_owned;
        z00 = 0x44u;
        for (xi = 0; xi < 7; xi++) {
            frame->oam_0200[y] = ((z07 >> xi) & 1u) ? z00 : 0xF8u;
            frame->oam_0200[(uint8_t)(y + 1u)] = k_letters[xi];
            frame->oam_0200[(uint8_t)(y + 2u)] = 0x01u;
            frame->oam_0200[(uint8_t)(y + 3u)] = 0x0Cu;
            z00 = (uint8_t)(z00 + 0x10u);
            y   = (uint8_t)(y  + 4u);
        }
        z02 = 0x44u;
        for (xi = 0; xi < 7; xi++) {
            if ((z07 >> xi) & 1u) {
                y = mm2_oam_strip_draw_l9529(frame, frame->port_wpn_energy[xi], y, z02);
            }
            z02 = (uint8_t)(z02 + 0x10u);
        }
        goto blink;
    }

    /* Compute weapon bitmask (z07) and tile table offset (x).  Port: a stage
     * an MM1 boss stood in for is beaten, its MM2 weapon not owned. */
    if (zfe == 0u) {
        /* Normal mode: z07 = (z9a_lo << 1) | 1 */
        z07 = (uint8_t)(((frame->z9a_weapon_lo & (uint8_t)~frame->port_mm1_cleared) << 1u) | 0x01u);
        x = 0;
    } else {
        /* Boss mode: 3× (ASL z07; ROL A) starting from z9a/z9b.
         * z07 = z9a_lo initially; A = z9b_hi; after 3 shifts:
         * final A = (z9b_hi << 3) | (z9a_lo >> 5), stored back as z07. */
        z07 = (uint8_t)((frame->z9b_weapon_hi << 3u) |
                        ((frame->z9a_weapon_lo & (uint8_t)~frame->port_mm1_cleared) >> 5u));
        x = 6;
    }
    z02 = z07;
    z00 = 0x44u;   /* initial sprite Y position for icon strip */

    /* Draw 6 weapon-icon sprites into oam_0200[20..43] */
    for (xi = 5; xi >= 0; xi--, x++) {
        uint8_t bit;
        frame->oam_0200[y] = z00;           /* Y byte (may be overwritten below) */
        bit  = z02 & 0x01u;                 /* LSR $02: save old bit0 in carry */
        z02  = (uint8_t)(z02 >> 1u);
        if (bit == 0u) {
            frame->oam_0200[y] = 0xF8u;     /* hide sprite */
        }
        frame->oam_0200[(uint8_t)(y + 1u)] = k_l9396_tile_l9640[x]; /* tile */
        frame->oam_0200[(uint8_t)(y + 2u)] = 0x01u;                  /* attr */
        frame->oam_0200[(uint8_t)(y + 3u)] = 0x0Cu;                  /* X    */
        z00 = (uint8_t)(z00 + 0x10u);
        y   = (uint8_t)(y  + 4u);
    }
    /* y == 44 */

    if (zfe == 0u) {
        /* ── Normal mode ─────────────────────────────────────────────────── */

        /* Copy 1-sprite boss HP header from L964C[0..3] */
        for (xi = 0; xi < 4; xi++) {
            frame->oam_0200[y] = k_l9396_sprite_l964c[xi];
            y = (uint8_t)(y + 1u);
        }
        /* y == 48 */

        /* Draw boss HP bar (L952B entry: A = obj_hp_06c0, z02 = $44 Y-pos) */
        z00 = y;   /* sty $00 before L952B; updated by each L9529 inner sty $00 */
        y   = mm2_oam_strip_draw_l9529(frame, obj_hp_06c0, y, 0x44u);
        z00 = y;

        /* Draw weapon energy strips for unlocked weapons (bits 1..5 of z07) */
        z04 = (uint8_t)(z07 >> 1u);  /* lda L0007; lsr a; sta $04 */
        z02 = 0x54u;                 /* initial Y position for energy strips */
        for (xi = 0; xi < 5; xi++) {
            uint8_t bit = z04 & 0x01u;
            z04 = (uint8_t)(z04 >> 1u);
            if (bit != 0u) {
                /* L9529 entry: src_val from $9C,x (= z9b_energy_table[1+xi]) */
                y = mm2_oam_strip_draw_l9529(frame,
                        frame->z9b_energy_table[1u + (uint8_t)xi],
                        y, z02);
                z00 = y;
            }
            z02 = (uint8_t)(z02 + 0x10u);
        }

        /* ldy $00: restore cursor to end of last drawn strip */
        y = z00;

        /* Draw 'PASS' sprites if za7 != 0 */
        z02 = frame->za7_ending;
        if (z02 != 0u) {
            z01 = 0x1Cu;   /* initial X for PASS sprites */
            do {
                frame->oam_0200[y]                = 0xA4u;  /* Y */
                frame->oam_0200[(uint8_t)(y + 1u)] = 0x13u;  /* tile */
                frame->oam_0200[(uint8_t)(y + 2u)] = 0x00u;  /* attr */
                frame->oam_0200[(uint8_t)(y + 3u)] = z01;    /* X */
                y   = (uint8_t)(y   + 4u);
                z01 = (uint8_t)(z01 + 0x10u);
                z02--;
            } while (z02 != 0u);
        }
    } else {
        /* ── Boss mode ────────────────────────────────────────────────────── */

        /* Copy 5-sprite boss display from L964C[4..23] */
        for (xi = 4; xi < 24; xi++) {
            frame->oam_0200[y] = k_l9396_sprite_l964c[xi];
            y = (uint8_t)(y + 1u);
        }
        /* y == 64 */
        z00 = y;   /* sty $00 */

        /* Draw weapon energy strips for bits 0..5 of z07, x=5..10 */
        z04 = z07;
        z02 = 0x44u;
        for (xi = 5; xi <= 10; xi++) {
            uint8_t bit = z04 & 0x01u;
            z04 = (uint8_t)(z04 >> 1u);
            if (bit != 0u) {
                y = mm2_oam_strip_draw_l9529(frame,
                        frame->z9b_energy_table[1u + (uint8_t)xi],
                        y, z02);
                z00 = y;   /* sty $00 inside L9529 */
            }
            z02 = (uint8_t)(z02 + 0x10u);
        }

        /* Draw 2-sprite boss count display (tens digit / units digit) */
        z01 = (uint8_t)(frame->za8_boss_ctr - 1u);
        mm2_div8_lc84e(frame, z01, 0x0Au, &z03, &z04);
        y = z00;   /* ldy $00 */
        frame->oam_0200[y]                = 0xA5u;             /* sprite 0 Y */
        frame->oam_0200[(uint8_t)(y + 4u)] = 0xA5u;             /* sprite 1 Y */
        frame->oam_0200[(uint8_t)(y + 1u)] = (uint8_t)(z03 + 0x14u); /* s0 tile (tens) */
        frame->oam_0200[(uint8_t)(y + 5u)] = (uint8_t)(z04 + 0x14u); /* s1 tile (units)*/
        frame->oam_0200[(uint8_t)(y + 2u)] = 0x01u;             /* s0 attr */
        frame->oam_0200[(uint8_t)(y + 6u)] = 0x01u;             /* s1 attr */
        frame->oam_0200[(uint8_t)(y + 3u)] = 0x38u;             /* s0 X */
        frame->oam_0200[(uint8_t)(y + 7u)] = 0x40u;             /* s1 X */
    }

    /* ── L94DD: conditional blink-hide then L9507 X-shift ────────────────── */
blink:
    z00 = ((nmi->znmi_frame & 0x08u) != 0u) ? 0x00u : 0x20u;
    if (zfd == 0u) {
        if (z00 != 0u) {
            frame->oam_0200[0x00u] = 0xF8u;
        }
    } else {
        z03 = (uint8_t)((zfd - 1u) << 2u);
        if (z00 != 0u) {
            frame->oam_0200[0x14u + z03] = 0xF8u;
        }
    }
    mm2_oam_shift_x_l9507(frame, z08);
}

/* ── L99A5 ($99A5, bank 0E): spawn type-$06 wave using lookup tables ─────────
 * count=5 entries, base index = obj_xvel_lo_0620[slot]*5.
 * For each spawn: set y_hi from L9A25[idx], x_page from obj_yvel_lo_0660[slot],
 * set x_hi from L9A0C[idx] (minus $20 unless x_page==$09), and clear HP when
 * high-byte page-diff test after subtracting scroll is non-zero.
 * Always queues track $2B at end (LC051).
 * ---------------------------------------------------------------------------*/
/* 25 B, from the player's assets (MM2_ETBL_L99A5_XHI_L9A0C); bound in fl_bind_tables. */
static const uint8_t *k_l99a5_xhi_l9a0c;
/* 25 B, from the player's assets (MM2_ETBL_L99A5_YHI_L9A25); bound in fl_bind_tables. */
static const uint8_t *k_l99a5_yhi_l9a25;

void mm2_spawn_type06_wave_l99a5(MM2FrameState *frame,
                                  MM2ResetNmiState *nmi,
                                  uint8_t slot,
                                  const MM2GameFrameCallbacks *cbs)
{
    uint8_t idx;
    uint8_t src_page;
    int count;

    idx = (uint8_t)(frame->obj_xvel_lo_0620[slot] * 5u);
    src_page = frame->obj_yvel_lo_0660[slot];

    for (count = 4; count >= 0; count--) {
        uint8_t spawn = mm2_spawn_obj_lf159(frame, nmi, 0x06u, cbs);
        uint8_t x_hi;
        uint8_t hi_diff;

        if (spawn == 0xFFu) {
            break;
        }

        frame->obj_2_y_hi_04b0[spawn] = k_l99a5_yhi_l9a25[idx];
        frame->obj_2_x_page_0450[spawn] = src_page;

        x_hi = k_l99a5_xhi_l9a0c[idx];
        if (src_page != 0x09u) {
            x_hi = (uint8_t)(x_hi - 0x20u);
        }
        frame->obj_2_x_hi_0470[spawn] = x_hi;

        /* Emulate:
         *   sec; lda x_hi; sbc z1f; lda src_page; sbc z20; beq keep_hp */
        hi_diff = (uint8_t)(src_page - frame->z20_scroll_x_hi
                            - ((x_hi < frame->z1f_scroll_x_lo) ? 1u : 0u));
        if (frame->port_wide_spawn != 0u) {      /* Port (WIDE SPAWN) */
            long r = (((long)(src_page) * 256L + (long)(x_hi)) - ((long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo));
            hi_diff = (uint8_t)(r < -(long)frame->port_wide_spawn || r >= 256L + (long)frame->port_wide_spawn);
        }
        if (hi_diff != 0u) {
            frame->obj_hp_0430[spawn] = 0u;
        }

        idx++;
    }

    mm2_track_queue_push_lc051(frame, 0x2Bu);
}

/* ── L81DE ($81DE, bank 0E): masked secondary-spawn setup ───────────────────
 * If zbc_boss_flag==$FF: spawn type $7E at slot $0E, then force
 *   obj_2_y_hi_04b0[0x0E]=$3B and obj_2_x_hi_0470[0x0E]=$80.
 * Then iterate bitmask bits of zbc_boss_flag across slots 0..7:
 *   for each zero bit, spawn type $7C at slot idx and overwrite spawned slot's
 *   y_hi/x_hi from L8268/L8270 tables indexed by spawn slot Y.
 * ---------------------------------------------------------------------------*/
static const uint8_t k_l81de_l8268[8] = {0x3Bu,0x7Bu,0xBBu,0xBBu,0xBBu,0x3Bu,0x7Bu,0xBBu};
static const uint8_t k_l81de_l8270[8] = {0x20u,0x20u,0x20u,0x70u,0x90u,0xE0u,0xE0u,0xE0u};

void mm2_spawn_masked_set_l81de(MM2FrameState *frame,
                                 MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs)
{
    uint8_t idx;
    uint8_t mask;

    if (frame->zbc_boss_flag == 0xFFu) {
        frame->z2b_spawn_timer = 0u;
        mm2_spawn_projectile_lf160(frame, nmi, 0x7Eu, 0x0Eu, cbs);
        frame->obj_2_y_hi_04b0[0x0Eu] = 0x3Bu;
        frame->obj_2_x_hi_0470[0x0Eu] = 0x80u;
    }

    frame->z2b_spawn_timer = 0u;
    idx = 0u;
    mask = frame->zbc_boss_flag;

    do {
        if ((mask & 0x01u) == 0u) {
            mm2_spawn_projectile_lf160(frame, nmi, 0x7Cu, idx, cbs);
            /* ROM positions the spawned teleporter by its destination slot Y
             * (= idx from `ldx $02`), not by $2B (the copy source). */
            frame->obj_2_y_hi_04b0[idx] = k_l81de_l8268[idx];
            frame->obj_2_x_hi_0470[idx] = k_l81de_l8270[idx];
        }
        idx++;
        mask >>= 1;
    } while (idx < 8u);
}

/* ── L9A63 ($9A63, bank 0D): OAM seed with zone-dependent tile tweaks ────────
 * 1) Clear OAM via L8473.
 * 2) Copy 0x24 bytes from L9D8C into $0200-$0223.
 * 3) If extra_count!=0: copy extra_count bytes from L9DB7 to $0224+.
 * 4) If znmi_frame bit3 clear:
 *    - For zone < $0C: write tile/attr ($73/$03) at index ((zone-7)<<2)+1/+2.
 *    - Force $0215/$0219=$77 and $021D/$0221=$78.
 *    - If zone==$0D also set $02F5/$02E9=$77 and $02ED/$02F1=$78.
 * ---------------------------------------------------------------------------*/
/* 36 B, from the player's assets (MM2_ETBL_L9A63_L9D8C); bound in fl_bind_tables. */
static const uint8_t *k_l9a63_l9d8c;
/* $9DB7: the Wily-castle map PATH, one 4-byte OAM entry per link.  L9945 walks
 * $FD from $9DA8[$2A] to $9DA9[$2A] four bytes every four frames and hands it to
 * L9A63 as the entry count, so the table has to span the FURTHEST end in that
 * table -- $D0 for zone $0D -- not the 0x40 that covers only zone 8.  Truncated
 * at 0x40 the path drew for Wily 1 (0x00..0x30), stopped short on the way to
 * Wily 2 (0x30..0x48) and never moved again for 3..6. */
/* 208 B, from the player's assets (MM2_ETBL_L9A63_L9DB7); bound in fl_bind_tables. */
static const uint8_t *k_l9a63_l9db7;

void mm2_oam_seed_l9a63(MM2FrameState *frame,
                         MM2ResetNmiState *nmi,
                         uint8_t extra_count)
{
    uint8_t i;

    mm2_oam_clear_l8473(frame);

    for (i = 0; i < 0x24u; i++) {
        frame->oam_0200[i] = k_l9a63_l9d8c[i];
    }

    if (extra_count != 0u) {
        for (i = 0; i < extra_count; i++) {
            if (i >= (uint8_t)MM2_ETBL_LEN_L9A63_L9DB7) { break; }
            frame->oam_0200[0x24u + i] = k_l9a63_l9db7[i];
        }

        if ((nmi->znmi_frame & 0x08u) == 0u) {
            if (frame->z2a_zone < 0x0Cu) {
                uint8_t x = (uint8_t)((frame->z2a_zone - 7u) << 2);
                frame->oam_0200[(uint8_t)(x + 1u)] = 0x73u;
                frame->oam_0200[(uint8_t)(x + 2u)] = 0x03u;
            }

            frame->oam_0200[0x15u] = 0x77u;
            frame->oam_0200[0x19u] = 0x77u;
            frame->oam_0200[0x1Du] = 0x78u;
            frame->oam_0200[0x21u] = 0x78u;

            if (frame->z2a_zone == 0x0Du) {
                frame->oam_0200[0xF5u] = 0x77u;
                frame->oam_0200[0xE9u] = 0x77u;
                frame->oam_0200[0xEDu] = 0x78u;
                frame->oam_0200[0xF1u] = 0x78u;
            }
        }
    }
}

void mm2_preserve_call_ld11b_la53c(MM2FrameState *frame,
                                    MM2ResetNmiState *nmi,
                                    uint8_t *z08,
                                    uint8_t *z09,
                                    uint8_t *z1a,
                                    uint8_t z1b_value,
                                    MM2Ld11bFn ld11b,
                                    void *user)
{
    uint8_t saved_08;
    uint8_t saved_09;

    if (z08 == NULL || z09 == NULL || z1a == NULL) {
        return;
    }

    saved_08 = *z08;
    saved_09 = *z09;

    if (ld11b != NULL) {
        ld11b(frame, nmi, z1b_value, user);
    }

    *z09 = saved_09;
    *z08 = saved_08;
    *z08 = (uint8_t)(*z08 + 1u);
    *z1a = (uint8_t)(*z1a + 1u);
}

void mm2_stream_copy_la553(uint8_t *dst_03b8,
                            const uint8_t *bank0d_16k,
                            size_t bank_len,
                            uint8_t *zfd,
                            uint8_t *zc8,
                            uint8_t *z47_count)
{
    uint8_t x;
    uint8_t y;
    uint8_t c8;
    uint16_t base;

    if (zfd == NULL || zc8 == NULL) {
        return;
    }

    y = *zfd;
    c8 = *zc8;

    for (x = 0u; x < 0x1Bu; x++) {
        uint16_t src_off;
        uint16_t y_next;

        base = (uint16_t)0x2D46u + ((uint16_t)c8 << 8);
        src_off = (uint16_t)(base + y);

        if (dst_03b8 != NULL) {
            uint8_t v = 0u;
            if (bank0d_16k != NULL && src_off < bank_len) {
                v = bank0d_16k[src_off];
            }
            dst_03b8[x] = v;
        }

        y_next = (uint16_t)y + 1u;
        y = (uint8_t)y_next;
        if (y_next > 0xFFu) {
            c8++;
        }
    }

    if (z47_count != NULL) {
        *z47_count = 0x1Bu;
    }
    *zfd = y;
    *zc8 = c8;
}

bool mm2_pattern_select_la57c(uint8_t a_value,
                               uint8_t *dst_03b8,
                               const uint8_t *bank0d_16k,
                               size_t bank_len,
                               uint8_t *out_03b6,
                               uint8_t *out_03b7,
                               uint8_t *z47_count)
{
    /* LB2F1 is at CPU $B2F1, which maps to offset $32F1 within bank-$0D 16 KB. */
    const uint16_t k_lb2f1_off = 0x32F1u;

    if ((a_value & 0x01u) != 0u) {
        uint8_t idx = (uint8_t)(a_value ^ 0x3Fu);

        if (dst_03b8 != NULL) {
            uint8_t v0 = 0u;
            uint8_t v1 = 0u;
            uint16_t o0 = (uint16_t)(k_lb2f1_off + idx);
            uint16_t o1 = (uint16_t)(o0 + 1u);
            if (bank0d_16k != NULL && o0 < bank_len) {
                v0 = bank0d_16k[o0];
            }
            if (bank0d_16k != NULL && o1 < bank_len) {
                v1 = bank0d_16k[o1];
            }
            /* ROM stores first byte at $03B9 then second at $03B8. */
            dst_03b8[1] = v0;
            dst_03b8[0] = v1;
        }

        if (out_03b6 != NULL) {
            *out_03b6 = 0x23u;
        }
        if (out_03b7 != NULL) {
            *out_03b7 = (uint8_t)(((uint8_t)(a_value - 1u)) | 0xC0u);
        }
        if (z47_count != NULL) {
            *z47_count = 0x02u;
        }
        return true;
    }

    {
        uint8_t a = (uint8_t)(a_value >> 1);
        uint8_t z08 = 0u;
        uint8_t z09;
        uint8_t i;

        if (a >= 0x1Eu) {
            return false;
        }

        /* LA5B0: ASL*4 + ROL $08, then ASL + ROL $08. */
        for (i = 0u; i < 4u; i++) {
            uint8_t carry = (uint8_t)((a & 0x80u) != 0u);
            a <<= 1;
            z08 = (uint8_t)((z08 << 1) | carry);
        }
        {
            uint8_t carry = (uint8_t)((a & 0x80u) != 0u);
            a <<= 1;
            z08 = (uint8_t)((z08 << 1) | carry);
        }

        if (out_03b7 != NULL) {
            *out_03b7 = a;
        }
        if (out_03b6 != NULL) {
            *out_03b6 = (uint8_t)((z08 & 0x03u) | 0x20u);
        }

        z09 = (uint8_t)((a_value >> 1) ^ 0x1Fu);
        a = 0u;
        for (i = 0u; i < 3u; i++) {
            uint8_t carry = (uint8_t)(z09 & 0x01u);
            z09 >>= 1;
            a = (uint8_t)((a >> 1) | (uint8_t)(carry << 7));
        }

        {
            uint16_t sum08 = (uint16_t)a + 0xF1u;
            uint8_t ptr_lo = (uint8_t)sum08;
            uint8_t carry08 = (uint8_t)(sum08 > 0xFFu);
            uint8_t ptr_hi = (uint8_t)(z09 + 0xB2u + carry08);
            uint16_t src_base = (uint16_t)(((uint16_t)ptr_hi << 8) | ptr_lo);

            if (dst_03b8 != NULL) {
                for (i = 0u; i < 0x20u; i++) {
                    uint8_t v = 0u;
                    uint16_t off = (uint16_t)(src_base + i);
                    if (bank0d_16k != NULL && off < bank_len) {
                        v = bank0d_16k[off];
                    }
                    dst_03b8[i] = v;
                }
            }
        }

        if (z47_count != NULL) {
            *z47_count = 0x20u;
        }
        return true;
    }
}

void mm2_copy32_to_03b8_lc70c(uint8_t *dst_03b8,
                               const uint8_t *src_0008,
                               uint8_t *z47_count)
{
    uint8_t i;

    if (dst_03b8 != NULL && src_0008 != NULL) {
        for (i = 0u; i < 0x20u; i++) {
            dst_03b8[i] = src_0008[i];
        }
    }

    if (z47_count != NULL) {
        *z47_count = 0x20u;
    }
}

void mm2_copy32_9cd0_lc723(uint8_t *dst_03b8,
                            const uint8_t *src_9cd0,
                            uint8_t *out_03b6,
                            uint8_t *out_03b7,
                            uint8_t *z47_count)
{
    uint8_t i;

    if (dst_03b8 != NULL && src_9cd0 != NULL) {
        for (i = 0u; i < 0x20u; i++) {
            dst_03b8[i] = src_9cd0[i];
        }
    }

    if (out_03b6 != NULL) {
        *out_03b6 = 0x08u;
    }
    if (out_03b7 != NULL) {
        *out_03b7 = 0x00u;
    }
    if (z47_count != NULL) {
        *z47_count = 0x20u;
    }
}

void mm2_copy32_from_fe_lc747(uint8_t *dst_03b8,
                               const uint8_t *src_fe,
                               uint8_t *z47_count)
{
    uint8_t i;

    if (dst_03b8 != NULL && src_fe != NULL) {
        for (i = 0u; i < 0x20u; i++) {
            dst_03b8[i] = src_fe[i];
        }
    }

    if (z47_count != NULL) {
        *z47_count = 0x20u;
    }
}

void mm2_copy32_computed_lc760(uint8_t zfd,
                                uint8_t y_base,
                                uint8_t *dst_03b8,
                                const uint8_t *src_bank_16k,
                                size_t bank_len,
                                uint8_t *out_03b6,
                                uint8_t *out_03b7,
                                uint8_t *z47_count)
{
    uint8_t z09;
    uint8_t z08;
    uint8_t a;
    uint8_t i;

    /* lda $FD / sta $09 / lda #$00 / (lsr $09; ror a) x3 */
    z09 = zfd;
    a = 0u;
    for (i = 0u; i < 3u; i++) {
        uint8_t carry = (uint8_t)(z09 & 0x01u);
        z09 >>= 1;
        a = (uint8_t)((a >> 1) | (uint8_t)(carry << 7));
    }

    /* sta $03B7 / sta $08 */
    z08 = a;
    if (out_03b7 != NULL) {
        *out_03b7 = a;
    }

    /* cmp #$08 / bcc LC77F / lda $09 / [adc #$09 if bcc path] */
    if (zfd < 0x08u) {
        a = (uint8_t)(z09 + 0x09u);
    } else {
        a = z09;
    }
    mm2_copy32_entry_lc783(a, z08, z09, y_base, 0u,
                            dst_03b8, src_bank_16k, bank_len,
                            out_03b6, z47_count);
}

void mm2_copy32_entry_lc783(uint8_t a_03b6,
                             uint8_t z08_ptr_hi,
                             uint8_t z09_ptr_lo,
                             uint8_t y_base,
                             uint8_t bank_sel,
                             uint8_t *dst_03b8,
                             const uint8_t *src_bank_16k,
                             size_t bank_len,
                             uint8_t *out_03b6,
                             uint8_t *z47_count)
{
    uint8_t i;
    uint8_t z09;

    (void)bank_sel; /* ROM uses TXA for Home_Bankswitch before the copy. */

    if (out_03b6 != NULL) {
        *out_03b6 = a_03b6;
    }

    /* clc / tya / adc $09 / sta $09 — z09 is the source pointer HIGH byte. */
    z09 = (uint8_t)(y_base + z09_ptr_lo);

    if (dst_03b8 != NULL) {
        /* ROM copy loop: lda (L0008),y / sta $03B8,y for y=$1F..0.
         * The 16-bit source pointer is $0009:$0008 (high:low), so the CPU
         * address is (z09 << 8) | z08_ptr_hi — the parameter carrying $08 (the
         * pointer LOW byte) is z08_ptr_hi.  z09 (the HIGH byte, $09) selects the
         * $8000-$BFFF bank window; convert that CPU address to a 16 KiB bank
         * offset by masking off the window base ($8000 → offset 0). */
        uint16_t cpu_src = (uint16_t)(((uint16_t)z09 << 8) | z08_ptr_hi);
        for (i = 0u; i < 0x20u; i++) {
            uint8_t v = 0u;
            uint16_t off = (uint16_t)((cpu_src + i) & 0x3FFFu);
            if (src_bank_16k != NULL && off < bank_len) {
                v = src_bank_16k[off];
            }
            dst_03b8[i] = v;
        }
    }

    if (z47_count != NULL) {
        *z47_count = 0x20u;
    }
}

uint8_t mm2_table_read_b400_lc7a4(uint8_t zone,
                                   uint8_t y_index,
                                   const uint8_t *bank_16k,
                                   size_t bank_len)
{
    uint16_t off;

    (void)zone; /* ROM uses zone&7 only to choose bank before this table read. */

    off = (uint16_t)(0x3400u + y_index);
    if (bank_16k != NULL && off < bank_len) {
        return bank_16k[off];
    }
    return 0u;
}

void mm2_intro_loop_lc7b5(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bb00_table,
                           size_t bb00_len,
                           uint8_t room_index_b0,
                           uint8_t *z3e,
                           uint8_t *z3f,
                           uint8_t *z42)
{
    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* lda #$C0/$80/$14/$1A to slot 0 fields. */
    frame->obj_flags_0420[0] = 0xC0u;
    frame->obj_x_hi_0460[0] = 0x80u;
    frame->obj_y_hi_04a0[0] = 0x14u;
    frame->obj_type_0400[0] = 0x1Au;

    mm2_intro_loop_lc7c9(frame, nmi, nmi_io, cbs,
                          bb00_table, bb00_len, room_index_b0,
                          z3e, z3f, z42);
}

void mm2_intro_loop_lc7c9(MM2FrameState *frame,
                           MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bb00_table,
                           size_t bb00_len,
                           uint8_t room_index_b0,
                           uint8_t *z3e,
                           uint8_t *z3f,
                           uint8_t *z42)
{
    uint8_t target_y = 0u;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    if (bb00_table != NULL && room_index_b0 < bb00_len) {
        target_y = bb00_table[room_index_b0];
    }

    for (;;) {
        /* lda $2A / and #$07 / jsr Home_Bankswitch */
        if (nmi_io != NULL && nmi_io->bankswitch != NULL) {
            nmi_io->bankswitch(nmi_io->user, mm2_zone_data_bank(frame));
        }

        /* lda #$00 / sta $0680 / sta $06A0 for slot 0. */
        frame->obj_draw_0680[0] = 0u;
        frame->obj_anim_06a0[0] = 0u;

        /* clc / lda $04A0 / adc #$10 / sta $04A0 */
        frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_y_hi_04a0[0] + 0x10u);

        /* ldx $B0 / cmp $BB00,x / beq LC7F1 */
        if (frame->obj_y_hi_04a0[0] == target_y) {
            break;
        }

        mm1_objects_step_frozen(frame, nmi);   /* port: MM1 stage enemies */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
    }

    mm2_track_queue_push_lc051(frame, 0x30u);
    frame->z2c_stage_clear = 0u;
    if (z3e != NULL) {
        *z3e = 0u;
    }
    if (z3f != NULL) {
        *z3f = 0u;
    }
    if (z42 != NULL) {
        *z42 = 0x40u;
    }

    if (nmi_io != NULL && nmi_io->bankswitch != NULL) {
        nmi_io->bankswitch(nmi_io->user, 0x0Eu);
    }
}

void mm2_oam_pack_lc8b1(uint8_t z1b_idx,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t *hdr_0300,
                         uint8_t *hdr_0304,
                         uint8_t *addr_0308,
                         uint8_t *addr_030c,
                         uint8_t *out_0a,
                         uint8_t *out_0b)
{
    uint8_t z0b = ((z09 & 0x01u) != 0u) ? 0x24u : 0x20u;
    uint8_t p0;
    uint8_t carry;
    uint8_t a;

    p0 = (uint8_t)(z08 >> 2);
    a = (uint8_t)((p0 >> 1) & 0x03u);
    a = (uint8_t)(a | z0b);
    /* sta $0300,x */
    if (hdr_0300 != NULL) {
        hdr_0300[z1b_idx] = a;
    }

    carry = (uint8_t)(p0 & 0x01u);
    a = (uint8_t)((p0 >> 1) | (uint8_t)(carry << 7));
    a = (uint8_t)(a & 0xFCu);
    /* sta $0304,x */
    if (hdr_0304 != NULL) {
        hdr_0304[z1b_idx] = a;
    }
    /* lda $0B; ora #$03; sta $0308,x */
    if (addr_0308 != NULL) {
        addr_0308[z1b_idx] = (uint8_t)(z0b | 0x03u);
    }

    if (out_0a != NULL) {
        *out_0a = p0;
    }

    a = (uint8_t)(p0 >> 3);
    p0 = (uint8_t)(p0 << 3);
    a = (uint8_t)(a | p0 | 0xC0u);
    /* sta $030C,x */
    if (addr_030c != NULL) {
        addr_030c[z1b_idx] = a;
    }

    if (out_0b != NULL) {
        *out_0b = z0b;
    }
}

void mm2_oam_pack_lc8ef(uint8_t z51_idx,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t z0a,
                         uint8_t *buf_03bc,
                         uint8_t *buf_03b6,
                         uint8_t *out_0b)
{
    uint8_t z0b = ((z09 & 0x01u) != 0u) ? 0x09u : 0x08u;
    uint8_t a;
    uint8_t carry;

    a = (uint8_t)(z0a & 0xF8u);

    carry = (uint8_t)((a & 0x80u) != 0u);
    a <<= 1;
    z0b = (uint8_t)((z0b << 1) | carry);

    carry = (uint8_t)((a & 0x80u) != 0u);
    a <<= 1;
    z0b = (uint8_t)((z0b << 1) | carry);

    if (buf_03bc != NULL) {
        buf_03bc[z51_idx] = a;
        buf_03bc[z51_idx] = (uint8_t)(buf_03bc[z51_idx] | (z08 >> 3));
    }

    if (buf_03b6 != NULL) {
        buf_03b6[z51_idx] = z0b;
    }

    if (out_0b != NULL) {
        *out_0b = z0b;
    }
}

void mm2_oam_mask_lc91b(uint8_t a_in,
                         uint8_t z08,
                         uint8_t z09,
                         uint8_t z0a,
                         uint8_t z51_idx,
                         uint8_t *buf_03c2,
                         uint8_t *buf_03c8,
                         uint8_t *buf_03ce,
                         uint8_t *buf_03d4)
{
    static const uint8_t k_lc967[4] = {0x03u, 0x0Cu, 0x30u, 0xC0u};
    uint8_t old_z08 = z08;
    uint8_t a = (uint8_t)(z0a & 0xE0u);
    uint8_t z0b = (uint8_t)(a >> 2);
    uint8_t y;
    uint8_t i;

    for (i = 0u; i < 3u; i++) {
        uint8_t carry = (uint8_t)((z08 & 0x80u) != 0u);
        z08 <<= 1;
        a = (uint8_t)((a << 1) | carry);
    }
    a = (uint8_t)(a | z0b | 0xC0u);
    if (buf_03c8 != NULL) {
        buf_03c8[z51_idx] = a;
    }

    if (buf_03c2 != NULL) {
        buf_03c2[z51_idx] = ((z09 & 0x01u) != 0u) ? 0x27u : 0x23u;
    }

    y = 0u;
    if ((old_z08 & 0x10u) != 0u) {
        y++;
    }
    if ((z0a & 0x10u) != 0u) {
        y = (uint8_t)(y + 2u);
    }

    a = (uint8_t)(a_in & k_lc967[y]);
    if (buf_03ce != NULL) {
        buf_03ce[z51_idx] = a;
    }
    if (buf_03d4 != NULL) {
        buf_03d4[z51_idx] = (uint8_t)(k_lc967[y] ^ 0xFFu);
    }
}

/* LCB0C reads its zone tables ($B42C/$B460/$B461/$B46C) out of the bank the ROM
 * selects itself at $CB30-$CB36 (`lda $2A / and #$07 / jsr Home_Bankswitch`).
 * Callers that already hold that window pass it in `bank_16k`; callers that only
 * have a generic PRG reader (the boss-gauntlet warps, where $2A has just been
 * repointed at the refight boss) pass NULL and let the reader do the switch. */
static uint8_t mm2_lcb0c_zone_byte(uint16_t cpu_addr, uint8_t zone_bank,
                                   const uint8_t *bank_16k, size_t bank_len,
                                   MM2StageInitReadByteFn read_byte,
                                   void *read_user)
{
    size_t off = (size_t)(cpu_addr - 0x8000u);
    if (bank_16k != NULL) {
        return (off < bank_len) ? bank_16k[off] : 0u;
    }
    if (read_byte != NULL) {
        return read_byte(zone_bank, cpu_addr, read_user);
    }
    return 0u;
}

void mm2_table_copy_lcb64(uint8_t x_index,
                           const uint8_t *bank_16k,
                           size_t bank_len,
                           uint8_t *out_036f,
                           uint8_t *out_0370,
                           uint8_t *out_0371,
                           uint8_t *out_0373,
                           uint8_t *out_0374,
                           uint8_t *out_0375)
{
    uint8_t y = 0u;
    uint16_t idx_base;
    uint16_t off;

    if (bank_16k != NULL) {
        off = (uint16_t)(0x342Cu + x_index);
        if (off < bank_len) {
            y = bank_16k[off];
        }
    }

    idx_base = (uint16_t)(0x346Cu + y);

    if (out_036f != NULL) {
        *out_036f = (bank_16k != NULL && idx_base < bank_len) ? bank_16k[idx_base] : 0u;
    }
    if (out_0370 != NULL) {
        off = (uint16_t)(idx_base + 1u);
        *out_0370 = (bank_16k != NULL && off < bank_len) ? bank_16k[off] : 0u;
    }
    if (out_0371 != NULL) {
        off = (uint16_t)(idx_base + 2u);
        *out_0371 = (bank_16k != NULL && off < bank_len) ? bank_16k[off] : 0u;
    }
    if (out_0373 != NULL) {
        off = (uint16_t)(idx_base + 3u);
        *out_0373 = (bank_16k != NULL && off < bank_len) ? bank_16k[off] : 0u;
    }
    if (out_0374 != NULL) {
        off = (uint16_t)(idx_base + 4u);
        *out_0374 = (bank_16k != NULL && off < bank_len) ? bank_16k[off] : 0u;
    }
    if (out_0375 != NULL) {
        off = (uint16_t)(idx_base + 5u);
        *out_0375 = (bank_16k != NULL && off < bank_len) ? bank_16k[off] : 0u;
    }
}

bool mm2_stream_step_lcb0c(uint8_t *zfd,
                            uint8_t zone_bank,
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
                            uint8_t *out_0375)
{
    uint8_t fd;
    uint8_t p1;
    uint8_t z09;
    uint8_t src_bank_id = 0u;
    uint8_t x2;
    uint16_t off;
    uint16_t src_base;
    uint8_t i;

    if (zfd == NULL) {
        return false;
    }

    fd = *zfd;
    if (fd >= 0x60u) {
        return false;
    }

    p1 = (uint8_t)((fd & 0xF0u) >> 3);
    if (out_03b6 != NULL) {
        *out_03b6 = (uint8_t)((p1 >> 1) + 0x0Au);
    }
    if (out_03b7 != NULL) {
        *out_03b7 = (uint8_t)(fd << 4);
    }

    /* LCB64 ($CB64): ldy $B42C,x -> six sprite-palette bytes from $B46C,y. */
    {
        uint8_t  y0   = mm2_lcb0c_zone_byte((uint16_t)(0xB42Cu + zfe), zone_bank,
                                            zone_bank_16k, zone_bank_len,
                                            read_byte, read_user);
        uint16_t base = (uint16_t)(0xB46Cu + y0);
        uint8_t *dst[6];
        uint8_t  k;
        dst[0] = out_036f; dst[1] = out_0370; dst[2] = out_0371;
        dst[3] = out_0373; dst[4] = out_0374; dst[5] = out_0375;
        for (k = 0u; k < 6u; ++k) {
            if (dst[k] != NULL) {
                *dst[k] = mm2_lcb0c_zone_byte((uint16_t)(base + k), zone_bank,
                                              zone_bank_16k, zone_bank_len,
                                              read_byte, read_user);
            }
        }
    }

    x2 = (uint8_t)(p1 + mm2_lcb0c_zone_byte((uint16_t)(0xB42Cu + zfe), zone_bank,
                                            zone_bank_16k, zone_bank_len,
                                            read_byte, read_user));

    z09 = mm2_lcb0c_zone_byte((uint16_t)(0xB460u + x2), zone_bank,
                              zone_bank_16k, zone_bank_len, read_byte, read_user);
    src_bank_id = mm2_lcb0c_zone_byte((uint16_t)(0xB461u + x2), zone_bank,
                                      zone_bank_16k, zone_bank_len,
                                      read_byte, read_user);
    if (out_src_bank_id != NULL) {
        *out_src_bank_id = src_bank_id;
    }

    if (dst_03b8 != NULL) {
        if (read_byte != NULL) {
            /* ROM-faithful (LCB0C): the ROM sets $08 = fd<<4 (ptr lo) and
             * $09 = page_hi (ptr hi), bankswitches to bank_id ($B461[x2]), then
             * copies 32 bytes from (page_hi<<8 | fd<<4).  Model the bankswitch
             * via read_byte's bank argument. */
            uint16_t addr = (uint16_t)(((uint16_t)z09 << 8)
                                       | (uint16_t)(uint8_t)(fd << 4));
            for (i = 0u; i < 0x20u; i++) {
                dst_03b8[i] = read_byte(src_bank_id,
                                        (uint16_t)(addr + i), read_user);
            }
        } else if (out_03b7 != NULL) {
            /* Legacy fixed-bank fallback (deterministic traces / unit tests):
             * historical byte order, reading from the caller-supplied
             * src_bank_16k.  NOT ROM-faithful (ignores per-page bank_id) but
             * preserved byte-for-byte so existing baselines are unchanged. */
            src_base = (uint16_t)(((uint16_t)(*out_03b7) << 8) | z09);
            for (i = 0u; i < 0x20u; i++) {
                uint8_t v = 0u;
                off = (uint16_t)(src_base + i);
                if (src_bank_16k != NULL && off < src_bank_len) {
                    v = src_bank_16k[off];
                }
                dst_03b8[i] = v;
            }
        }
    }

    if (z47_count != NULL) {
        *z47_count = 0x20u;
    }
    *zfd = (uint8_t)(fd + 2u);
    return true;
}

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
                            uint8_t *buf_0350)
{
    static const uint8_t k_lca07[4] = {0x00u, 0x08u, 0x02u, 0x0Au};
    uint8_t sel = 0u;
    uint8_t sel_hi = 0x20u;
    uint8_t slot;
    uint8_t y;
    uint8_t x;
    uint8_t src_8400 = 0u;
    uint8_t z0c;
    uint8_t z0d;

    (void)z2a_zone; /* ROM uses zone&7 only to bankswitch to this provided bank. */

    if (z1b == NULL) {
        return;
    }

    if (ptr_0008_stream != NULL) {
        sel = ptr_0008_stream[0];
    }

    y = sel;
    if (zone_bank_16k != NULL) {
        uint16_t off = (uint16_t)(0x0400u + y);
        if (off < zone_bank_len) {
            src_8400 = zone_bank_16k[off];
        }
    }

    /* txa / asl / rol $0B / asl / rol $0B / sta $0A */
    {
        uint8_t carry;
        uint8_t a = sel;
        carry = (uint8_t)((a & 0x80u) != 0u);
        a <<= 1;
        sel_hi = (uint8_t)((sel_hi << 1) | carry);
        carry = (uint8_t)((a & 0x80u) != 0u);
        a <<= 1;
        sel_hi = (uint8_t)((sel_hi << 1) | carry);
        sel = a;
    }

    slot = (uint8_t)(*z1b << 4);
    for (y = 0u; y < 4u; y++) {
        uint8_t a = 0u;
        /* $0B:$0A is a CPU $8000-window pointer into the zone bank's metatile
         * definition table (ROM `lda ($0A),y` after the bankswitch); convert to
         * a zone-bank file offset before indexing. */
        uint16_t cpu_addr = (uint16_t)((((uint16_t)sel_hi << 8) | sel) + y);
        x = (uint8_t)(slot + k_lca07[y]);

        if (zone_bank_16k != NULL && cpu_addr >= 0x8000u) {
            uint16_t off = (uint16_t)(cpu_addr - 0x8000u);
            if (off < zone_bank_len) {
                a = zone_bank_16k[off];
            }
        }

        a = (uint8_t)(a << 2);
        if (buf_0310 != NULL) {
            buf_0310[x] = a;
        }
        a = (uint8_t)(a + 1u);
        if (buf_0314 != NULL) {
            buf_0314[x] = a;
        }
        a = (uint8_t)(a + 1u);
        if (buf_0311 != NULL) {
            buf_0311[x] = a;
        }
        a = (uint8_t)(a + 1u);
        if (buf_0315 != NULL) {
            buf_0315[x] = a;
        }
    }

    z0d = ((z08 & 0x40u) != 0u) ? 0x24u : 0x20u;

    z0c = z1a;
    {
        uint8_t a = (uint8_t)(z1a >> 1);
        z0c = (uint8_t)((z0c >> 1) | ((z1a & 0x01u) << 7));

        (void)a;
    }

    {
        uint8_t a = z0c;
        z0d = (uint8_t)((a & 0x03u) | z0d);
        a = (uint8_t)(a & 0xFCu);
        x = *z1b;
        if (buf_0304 != NULL) {
            buf_0304[x] = a;
        }
        if (buf_0300 != NULL) {
            buf_0300[x] = z0d;
        }
        if (buf_0308 != NULL) {
            buf_0308[x] = (uint8_t)(z0d | 0x03u);
        }
    }

    z0c = z1a;
    {
        uint8_t a = (uint8_t)(z1a >> 3);
        z0c = (uint8_t)(z0c << 3);
        a = (uint8_t)(a | 0xC0u | z0c);
        x = *z1b;
        if (buf_030c != NULL) {
            buf_030c[x] = a;
        }
        if (buf_0350 != NULL) {
            buf_0350[x] = src_8400;
        }
    }

    *z1b = (uint8_t)(*z1b + 1u);
}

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
                        uint8_t *out_restore_bank)
{
    mm2_emit_stream_lc96b(z2a_zone, z08, z1a, z1b,
                           ptr_0008_stream, zone_bank_16k, zone_bank_len,
                           buf_0310, buf_0311, buf_0314, buf_0315,
                           buf_0300, buf_0304, buf_0308, buf_030c, buf_0350);

    if (out_restore_bank != NULL) {
        *out_restore_bank = current_bank;
    }
}

void mm2_loop_la87e(uint8_t *z08,
                     uint8_t *z1a,
                     uint8_t *z1b,
                     MM2StepFn step_lca0b,
                     MM2StepFn step_la53c,
                     void *user)
{
    if (z08 == NULL || z1a == NULL || z1b == NULL) {
        return;
    }

    *z1a = 0u;
    *z1b = 0u;

    do {
        if (step_lca0b != NULL) {
            step_lca0b(user);
        }
        *z08 = (uint8_t)(*z08 + 1u);
        *z1a = (uint8_t)(*z1a + 1u);
        if (step_lca0b != NULL) {
            step_lca0b(user);
        }
        if (step_la53c != NULL) {
            step_la53c(user);
        }
    } while (((*z08) & 0x3Fu) != 0u);
}

void mm2_loop_la9ea(uint8_t *z08,
                     uint8_t *z09,
                     uint8_t *z1a,
                     uint8_t *z1b,
                     uint8_t *zfd,
                     uint8_t zfe,
                     MM2StepFn step_lca0b,
                     MM2StepFn step_lc0ab,
                     void *user)
{
    if (z08 == NULL || z09 == NULL || z1a == NULL || z1b == NULL || zfd == NULL) {
        return;
    }

    *z1b = 0u;
    *z1a = 0u;

    do {
        *z08 = *zfd;
        *z09 = zfe;
        if (step_lca0b != NULL) {
            step_lca0b(user);
        }
        *zfd = (uint8_t)(*zfd + 1u);
        *z1a = (uint8_t)(*z1a + 1u);
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    } while (((*zfd) & 0x3Fu) != 0u);
}

void mm2_scroll_loop_inc8_la9cc(uint8_t *z1f,
                                 uint8_t *z20,
                                 MM2StepFn step_lc0ab,
                                 void *user)
{
    if (z1f == NULL || z20 == NULL) {
        return;
    }

    for (;;) {
        uint16_t sum = (uint16_t)(*z1f) + 8u;
        *z1f = (uint8_t)sum;
        *z20 = (uint8_t)(*z20 + ((sum > 0xFFu) ? 1u : 0u));

        if (*z1f == 0u) {
            return;
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
            step_lc0ab(user);
            step_lc0ab(user);
        }
    }
}

void mm2_scroll_loop_dec8_laa09(uint8_t *z1f,
                                 uint8_t *z20,
                                 MM2StepFn step_lc0ab,
                                 void *user)
{
    if (z1f == NULL || z20 == NULL) {
        return;
    }

    for (;;) {
        uint8_t old = *z1f;
        *z1f = (uint8_t)(*z1f - 8u);

        if (*z1f == 0u) {
            return;
        }

        if (old < 8u) {
            *z20 = (uint8_t)(*z20 - 1u);
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
            step_lc0ab(user);
            step_lc0ab(user);
        }
    }
}

void mm2_pattern_decay_la8bf(uint8_t *obj_pattern_0356,
                              uint8_t x_start,
                              uint8_t stop_after_dex)
{
    uint8_t x;

    if (obj_pattern_0356 == NULL) {
        return;
    }

    x = x_start;
    do {
        uint8_t value = obj_pattern_0356[x];
        if (value >= 0x10u) {
            value = (uint8_t)(value - 0x10u);
        } else {
            value = 0x0Fu;
        }
        obj_pattern_0356[x] = value;
        x = (uint8_t)(x - 1u);
    } while (x != stop_after_dex);
}

void mm2_pattern_decay_la8b0(uint8_t *obj_pattern_0356)
{
    mm2_pattern_decay_la8bf(obj_pattern_0356, 0x07u, 0x04u);
    mm2_pattern_decay_la8bf(obj_pattern_0356, 0x1Fu, 0x0Fu);
}

void mm2_loop_la898(uint8_t *z1c,
                     uint8_t *zfd,
                     MM2StepFn step_lc0ab,
                     MM2StepFn step_la8b0,
                     void *user)
{
    if (z1c == NULL || zfd == NULL) {
        return;
    }

    *zfd = 0x04u;
    for (;;) {
        if (((*z1c) & 0x03u) == 0u) {
            if (step_la8b0 != NULL) {
                step_la8b0(user);
            }
            *zfd = (uint8_t)(*zfd - 1u);
            if ((*zfd & 0x80u) != 0u) {
                return;
            }
        }

        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }
}

void mm2_pattern_step_la8ff(uint8_t *obj_pattern_0356,
                             const uint8_t *table_aef9,
                             uint8_t x_start,
                             uint8_t y_start,
                             uint8_t stop_after_dex)
{
    uint8_t x;
    uint8_t y;

    if (obj_pattern_0356 == NULL || table_aef9 == NULL) {
        return;
    }

    x = x_start;
    y = y_start;
    do {
        uint8_t candidate;
        uint8_t target;
        int do_store;

        if (obj_pattern_0356[x] == 0x0Fu) {
            candidate = (uint8_t)(table_aef9[y] & 0x0Fu);
            do_store = 1;
        } else {
            candidate = (uint8_t)(obj_pattern_0356[x] + 0x10u);
            target = table_aef9[y];
            do_store = (candidate <= target);
        }

        if (do_store) {
            obj_pattern_0356[x] = candidate;
        }

        y = (uint8_t)(y - 1u);
        x = (uint8_t)(x - 1u);
    } while (x != stop_after_dex);
}

void mm2_pattern_step_la8ec(uint8_t *obj_pattern_0356,
                             const uint8_t *table_aef9)
{
    mm2_pattern_step_la8ff(obj_pattern_0356, table_aef9, 0x07u, 0x07u, 0x04u);
    mm2_pattern_step_la8ff(obj_pattern_0356, table_aef9, 0x1Fu, 0x1Fu, 0x0Fu);
}

void mm2_load_descriptor_la98b(uint8_t *x_io,
                                const uint8_t *table_afbd,
                                size_t table_afbd_len,
                                const uint8_t *table_af39,
                                size_t table_af39_len,
                                uint8_t *buf_03b6,
                                uint8_t *buf_03b7,
                                uint8_t *z47,
                                uint8_t *buf_03b8,
                                size_t buf_03b8_len)
{
    size_t x;
    size_t i;

    if (x_io == NULL || table_afbd == NULL || table_af39 == NULL ||
        buf_03b6 == NULL || buf_03b7 == NULL || z47 == NULL || buf_03b8 == NULL) {
        return;
    }
    if ((size_t)(*x_io) >= table_afbd_len) {
        return;
    }

    x = (size_t)table_afbd[*x_io];
    *x_io = (uint8_t)x;
    if (x + 2u >= table_af39_len) {
        return;
    }

    *buf_03b6 = table_af39[x++];
    *buf_03b7 = table_af39[x++];
    *z47 = table_af39[x++];

    i = 0u;
    while (i < (size_t)(*z47) && i < buf_03b8_len && x < table_af39_len) {
        buf_03b8[i++] = table_af39[x++];
    }
}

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
                     void *user)
{
    size_t i;

    if (z1f == NULL || z20 == NULL || z22 == NULL ||
        buf_0354 == NULL || table_aef7 == NULL) {
        return;
    }

    *z20 = a_in;
    *z1f = 0u;
    *z22 = 0u;

    for (i = 0u; i <= 0x21u && i < buf_0354_len && i < table_aef7_len; ++i) {
        buf_0354[0x21u - i] = table_aef7[0x21u - i];
    }

    if (step_l8473 != NULL) {
        step_l8473(user);
    }
    if (step_la51d != NULL) {
        step_la51d(user);
    }
}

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
                                   uint8_t *z09)
{
    int x;
    size_t y;
    size_t i;

    if (table_affb == NULL || table_lb014 == NULL || table_lb099 == NULL ||
        table_lb091 == NULL || buf_0230 == NULL || buf_0201 == NULL ||
        buf_0420 == NULL || buf_036c == NULL || buf_022d == NULL ||
        z08 == NULL || z09 == NULL) {
        return;
    }
    if ((size_t)z06a0 >= table_affb_len || (size_t)z06a0 >= table_lb014_len) {
        return;
    }
    if (table_lb099_len < 0x10u || buf_0230_len < 0x10u) {
        return;
    }
    if (table_lb091_len < 0x08u || buf_0201_len < (0x40u + (0x19u * 4u))) {
        return;
    }
    if (buf_0420_len < 0x19u) {
        return;
    }

    *z09 = table_affb[z06a0];
    *z08 = table_lb014[z06a0];

    x = 0x0F;
    while (x >= 0) {
        buf_0230[x] = (uint8_t)(table_lb099[x] + *z08);
        --x;
        buf_0230[x] = table_lb099[x];
        --x;
        buf_0230[x] = table_lb099[x];
        --x;
        buf_0230[x] = (uint8_t)(table_lb099[x] + *z09);
        --x;
    }

    *buf_036c = table_lb091[(z1c >> 1) & 0x07u];
    *buf_022d = (uint8_t)(z0680 + 0x24u);

    y = 0x40u;
    for (i = 0u; i < 0x19u; ++i) {
        buf_0201[y] = (buf_0420[i] == 0u) ? 0xF8u : 0x3Fu;
        y += 4u;
    }
}

void mm2_fill_oam_laa25(uint8_t *buf_0200,
                         size_t buf_0200_len,
                         const uint8_t *table_affb,
                         size_t table_affb_len,
                         const uint8_t *table_lb014,
                         size_t table_lb014_len)
{
    uint8_t x;
    size_t y;

    if (buf_0200 == NULL || table_affb == NULL || table_lb014 == NULL) {
        return;
    }
    if (table_affb_len < 0x19u || table_lb014_len < 0x19u) {
        return;
    }
    if (buf_0200_len < (0x40u + (0x19u * 4u))) {
        return;
    }

    x = 0u;
    y = 0x40u;
    while (x < 0x19u) {
        buf_0200[y++] = (uint8_t)(table_affb[x] + 0x04u);
        buf_0200[y++] = 0x0Fu;
        buf_0200[y++] = 0x00u;
        buf_0200[y++] = (uint8_t)(table_lb014[x] + 0x04u);
        ++x;
    }
}

void mm2_spawn_slot_la6d3(uint8_t type_value,
                           uint8_t *buf_0400,
                           size_t buf_0400_len,
                           uint8_t *buf_0440,
                           size_t buf_0440_len,
                           uint8_t *buf_04a0,
                           size_t buf_04a0_len,
                           uint8_t *buf_04c0,
                           size_t buf_04c0_len)
{
    size_t x;

    if (buf_0400 == NULL || buf_0440 == NULL || buf_04a0 == NULL || buf_04c0 == NULL) {
        return;
    }
    if (buf_0400_len < 0x0Fu || buf_0440_len < 0x0Fu ||
        buf_04a0_len < 0x0Fu || buf_04c0_len < 0x0Fu) {
        return;
    }

    for (x = 0x02u; x < 0x0Fu; ++x) {
        if (buf_0400[x] == 0u) {
            buf_0400[x] = type_value;
            buf_0440[x] = 0xFFu;
            buf_04a0[x] = 0xE0u;
            buf_04c0[x] = 0x00u;
            return;
        }
    }
}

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
                             uint8_t *buf_0450)
{
    size_t x;

    if (buf_0400 == NULL || buf_0440 == NULL || buf_04a0 == NULL || buf_04c0 == NULL ||
        z22 == NULL || z0640 == NULL || z0660 == NULL || buf_04b0 == NULL || buf_0450 == NULL) {
        return;
    }
    if (buf_0400_len < 0x0Fu || buf_0440_len < 0x0Fu ||
        buf_04a0_len < 0x0Fu || buf_04c0_len < 0x0Fu) {
        return;
    }

    for (x = 0x02u; x < 0x0Fu; ++x) {
        if (buf_0400[x] != 0u) {
            uint16_t sum;

            sum = (uint16_t)buf_04c0[x] + *z0660;
            buf_04c0[x] = (uint8_t)sum;

            sum = (uint16_t)buf_04a0[x] + *z0640 + ((sum > 0xFFu) ? 1u : 0u);
            buf_04a0[x] = (uint8_t)sum;

            sum = (uint16_t)buf_0440[x] + ((sum > 0xFFu) ? 1u : 0u);
            buf_0440[x] = (uint8_t)sum;

            if (buf_0440[x] == 0u && buf_04a0[x] >= 0xE8u) {
                buf_0400[x] = 0u;
            }
        }
    }

    if (zae != 0u || *z22 >= 0xA8u) {
        uint16_t diff;

        diff = (uint16_t)buf_04c0[0] - *z0660;
        buf_04c0[0] = (uint8_t)diff;
        diff = (uint16_t)buf_04a0[0] - *z0640 - ((diff > 0xFFu) ? 1u : 0u);
        buf_04a0[0] = (uint8_t)diff;
        if ((diff & 0x100u) != 0u) {
            mm2_spawn_slot_la6d3(0x01u,
                                  buf_0400,
                                  buf_0400_len,
                                  buf_0440,
                                  buf_0440_len,
                                  buf_04a0,
                                  buf_04a0_len,
                                  buf_04c0,
                                  buf_04c0_len);
            buf_04c0[0] = 0u;
            buf_04a0[0] = 0x48u;
        }

        diff = (uint16_t)buf_04c0[1] - *z0660;
        buf_04c0[1] = (uint8_t)diff;
        diff = (uint16_t)buf_04a0[1] - *z0640 - ((diff > 0xFFu) ? 1u : 0u);
        buf_04a0[1] = (uint8_t)diff;
        if ((diff & 0x100u) != 0u) {
            mm2_spawn_slot_la6d3(0x02u,
                                  buf_0400,
                                  buf_0400_len,
                                  buf_0440,
                                  buf_0440_len,
                                  buf_04a0,
                                  buf_04a0_len,
                                  buf_04c0,
                                  buf_04c0_len);
            buf_04c0[1] = 0u;
            buf_04a0[1] = 0x48u;
        }
    }

    {
        uint16_t sum = (uint16_t)(*z0660) + 0x02u;
        *z0660 = (uint8_t)sum;
        *z0640 = (uint8_t)(*z0640 + ((sum > 0xFFu) ? 1u : 0u));
        if (*z0640 == 0x02u) {
            *z0660 = 0u;
        }
    }

    {
        uint16_t sum = (uint16_t)(*buf_04b0) + *z0640;
        *buf_04b0 = (uint8_t)sum;
        *buf_0450 = (uint8_t)(*buf_0450 + ((sum > 0xFFu) ? 1u : 0u));
    }
}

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
                                void *user)
{
    size_t slot;

    if (oam_cursor == NULL || buf_0400 == NULL || buf_0440 == NULL || buf_04a0 == NULL ||
        buf_0200 == NULL || table_aae3 == NULL) {
        return;
    }
    if (buf_0400_len < 0x0Fu || buf_0440_len < 0x0Fu || buf_04a0_len < 0x0Fu) {
        return;
    }

    if (step_l8473 != NULL) {
        step_l8473(user);
    }

    *oam_cursor = 0u;
    for (slot = 0x02u; slot < 0x0Fu; ++slot) {
        uint8_t obj_type = buf_0400[slot];
        if (obj_type != 0u) {
            uint8_t low = buf_04a0[slot];
            uint8_t high = buf_0440[slot];
            size_t t = (obj_type == 0x01u) ? 0x00u : 0x30u;
            uint8_t count = (obj_type == 0x01u) ? 0x0Cu : 0x04u;
            size_t y = (size_t)(*oam_cursor);

            while (count-- != 0u) {
                uint16_t ysum;

                if (t + 3u >= table_aae3_len || y >= buf_0200_len) {
                    return;
                }

                ysum = (uint16_t)low + table_aae3[t + 0u];
                buf_0200[y] = (uint8_t)ysum;

                if ((uint8_t)(high + ((ysum > 0xFFu) ? 1u : 0u)) != 0u) {
                    buf_0200[y] = 0xF8u;
                } else {
                    if (y + 3u >= buf_0200_len) {
                        return;
                    }
                    buf_0200[y + 1u] = table_aae3[t + 1u];
                    buf_0200[y + 2u] = table_aae3[t + 2u];
                    buf_0200[y + 3u] = table_aae3[t + 3u];
                    y += 4u;
                }

                t += 4u;
            }

            *oam_cursor = (uint8_t)y;
        }
    }
}

void mm2_emit_scroll_oam_la75f(uint8_t mode_0410,
                                uint8_t *oam_cursor,
                                uint8_t scroll_x_low_04b0,
                                uint8_t scroll_x_high_0450,
                                const uint8_t *const *frame_ptrs,
                                size_t frame_ptrs_len,
                                const size_t *frame_lens,
                                uint8_t *buf_0200,
                                size_t buf_0200_len)
{
    const uint8_t *frame;
    size_t frame_len;
    size_t idx;
    uint8_t remaining;
    uint8_t x;

    if (oam_cursor == NULL || frame_ptrs == NULL || frame_lens == NULL || buf_0200 == NULL) {
        return;
    }
    if ((size_t)mode_0410 >= frame_ptrs_len || frame_ptrs[mode_0410] == NULL) {
        return;
    }

    frame = frame_ptrs[mode_0410];
    frame_len = frame_lens[mode_0410];
    if (frame_len == 0u) {
        return;
    }

    remaining = frame[0];
    x = *oam_cursor;
    if (x == 0u) {
        return;
    }

    idx = 1u;
    while (remaining != 0u) {
        uint16_t sum;
        int offscreen;

        if (idx >= frame_len || (size_t)x >= buf_0200_len) {
            return;
        }

        sum = (uint16_t)scroll_x_low_04b0 + frame[idx];
        buf_0200[x] = (uint8_t)sum;
        offscreen = ((uint8_t)(scroll_x_high_0450 + ((sum > 0xFFu) ? 1u : 0u)) != 0u);

        if (offscreen) {
            if (idx + 3u >= frame_len) {
                return;
            }
            buf_0200[x] = 0xF8u;
            idx += 4u;
        } else {
            if (idx + 3u >= frame_len || (size_t)x + 3u >= buf_0200_len) {
                return;
            }
            buf_0200[x + 1u] = frame[idx + 1u];
            buf_0200[x + 2u] = frame[idx + 2u];
            buf_0200[x + 3u] = frame[idx + 3u];
            idx += 4u;
        }

        x = (uint8_t)(x + 4u);
        if (x == 0u) {
            *oam_cursor = x;
            return;
        }

        --remaining;
    }

    *oam_cursor = x;
}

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
                         void *user)
{
    uint8_t x;
    uint8_t delay;

    if (z01 == NULL || z02 == NULL || z9a == NULL || z9b == NULL ||
        za7 == NULL || zfd == NULL || zfe == NULL ||
        buf_0200 == NULL || table_lb0d1 == NULL) {
        return;
    }

    *z9a = z02_in;
    *z9b = (uint8_t)(*z9a & 0x03u);
    *z9b = (uint8_t)((((*z9a) & 0x20u) >> 3) | *z9b);
    *za7 = z04_in;
    *zfd = 0xC0u;
    *zfe = 0x8Du;

    if (step_la9ea != NULL) {
        step_la9ea(user);
    }

    delay = 0x3Cu;
    while (delay-- != 0u) {
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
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

    *z01 = *z9a;
    *z02 = *z9b;
    x = 0u;

    for (;;) {
        uint8_t y;
        if (x >= 0x30u) {
            break;
        }

        {
            uint8_t carry = (uint8_t)(*z02 & 0x01u);
            uint8_t next_z02 = (uint8_t)(*z02 >> 1);
            uint8_t z01_carry = (uint8_t)(*z01 & 0x01u);
            *z02 = next_z02;
            *z01 = (uint8_t)((*z01 >> 1) | (carry << 7));

            if (z01_carry == 0u) {
                x = (uint8_t)(x + 4u);
                continue;
            }
        }

        y = 4u;
        while (y-- != 0u) {
            size_t idx = (size_t)x;
            if (idx >= buf_0200_len || idx >= table_lb0d1_len) {
                return;
            }
            buf_0200[idx] = table_lb0d1[idx];
            x = (uint8_t)(x + 1u);
        }
    }

    if (step_la8d4 != NULL) {
        step_la8d4(user);
    }

    delay = 0x7Du;
    while (delay-- != 0u) {
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    }

    if (step_la52d != NULL) {
        step_la52d(user);
    }
}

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
                     uint8_t *out_fd_on_exit)
{
    if (zfd == NULL || z9a == NULL || z9b == NULL || z1c == NULL || z27 == NULL ||
        buf_0200 == NULL || table_lafc7 == NULL) {
        return;
    }
    if (buf_0200_len < 4u || table_lafc7_len < 4u) {
        return;
    }

    *zfd = 0u;
    *z9a = 0u;
    *z9b = 0u;

    for (;;) {
        uint8_t phase_mask;

        buf_0200[0] = table_lafc7[0];
        buf_0200[1] = table_lafc7[1];
        buf_0200[2] = table_lafc7[2];
        buf_0200[3] = table_lafc7[3];

        if (((*z1c) & 0x08u) == 0u) {
            buf_0200[0] = (*zfd == 0u) ? 0x60u : 0x70u;
        }

        phase_mask = (uint8_t)((*z27) & 0x3Cu);
        if (phase_mask != 0u) {
            if ((phase_mask & 0x08u) != 0u) {
                if (out_fd_on_exit != NULL) {
                    *out_fd_on_exit = *zfd;
                }
                return;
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
}

void mm2_store_za06a0_la3d4(uint8_t value,
                             uint8_t *z06a0)
{
    if (z06a0 != NULL) {
        *z06a0 = value;
    }
}

void mm2_finish_lb1d5(uint8_t popped_a,
                       uint8_t *z2a,
                       uint8_t *za8,
                       MM2StepFn step_la52d,
                       void *user)
{
    if (step_la52d != NULL) {
        step_la52d(user);
    }
    if (z2a != NULL) {
        *z2a = popped_a;
    }
    if (za8 != NULL) {
        *za8 = 0x03u;
    }
}

/* LBA24 ($BA24, bank 0D): blank one 32-tile row.
 *
 *   ldx #$20 / stx $47 / dex
 *   LBA29: sta $03B8,x / dex / bpl LBA29
 *   jsr LC0AB / rts
 *
 * A is the FILL BYTE, supplied by the caller -- always #$20 (the credits
 * font's blank tile) at $B850/$B8A5/$B8B4.  The port's version counted an
 * empty loop and wrote nothing, so the credit rows were never cleared between
 * entries and the screen filled with leftover glyphs. */
void mm2_init_loop_lba24(uint8_t *z47,
                         uint8_t fill,
                         uint8_t *buf_03b8,
                         MM2StepFn step_lc0ab,
                         void *user)
{
    if (z47 != NULL) {
        *z47 = 0x20u;                    /* ldx #$20; stx $47 */
    }
    if (buf_03b8 != NULL) {
        uint8_t x;
        for (x = 0u; x < 0x20u; ++x) {   /* sta $03B8,x for x = $1F..0 */
            buf_03b8[x] = fill;
        }
    }
    if (step_lc0ab != NULL) {
        step_lc0ab(user);                /* jsr LC0AB */
    }
}

/* LBD34 ($BD34, bank 0D): Polling loop calling LC0AB until (z1C & 0x07) becomes 0 */
void mm2_poll_lbd34(const uint8_t *z1c,
                    MM2StepFn step_lc0ab,
                    void *user)
{
    /* ROM LBD34 ($BD34): `JSR LC0AB` runs unconditionally FIRST, then loops
     * while ($1C & 7) != 0. This is a do-while, not a pre-check while: the
     * frame-sync (and its LD1DF stream upload) always executes at least once
     * per poll. LBD3E relies on this to flush exactly one $03B8 byte per tile
     * (resetting $47) as it advances $03B7 across the row. */
    do {
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
    } while (z1c != NULL && (*z1c & 0x07u));
}

/* LBDAB ($BDAB, bank 0D): Delay loop calling LC0AB for 125 iterations (zFD counts 0x7D down) */
void mm2_delay_lbdab(uint8_t *zfd,
                     MM2StepFn step_lc0ab,
                     void *user)
{
    uint8_t counter = 0x7Du;  /* 125 decimal */
    
    while (counter > 0) {
        if (step_lc0ab != NULL) {
            step_lc0ab(user);
        }
        counter--;
    }
    
    if (zfd != NULL) {
        *zfd = 0u;
    }
}

/* LBDB7 ($BDB7, bank 0D): Initialize buffer + pointer, loop 9x with pointer+=0x20 */
void mm2_pointer_loop_lbdb7(uint8_t *buf_03b8,
                            uint8_t *ptr_lo,
                            uint8_t *ptr_hi,
                            uint8_t *z47,
                            uint8_t *zfd,
                            MM2StepFn step_lc0ab,
                            void *user)
{
    /* Clear 32-byte buffer at 0x03B8 (indices 0x1F down to 0) */
    if (buf_03b8 != NULL) {
        uint8_t x;
        for (x = 0; x < 32u; x++) {
            buf_03b8[x] = 0x00u;
        }
    }

    /* ptr_lo = $03B6 (PPU addr HI byte) = $24; ptr_hi = $03B7 (LO byte) = $AB.
     * LD1DF writes $03B6 then $03B7 to $2006, so the address is $03B6:$03B7. */
    if (ptr_lo != NULL) {
        *ptr_lo = 0x24u;
    }
    if (ptr_hi != NULL) {
        *ptr_hi = 0xABu;
    }

    /* ROM LBDB7: FD=$09 with `dec FD / bpl` → 10 rows.  Each row adds $20 to
     * $03B7 (LO), carrying into $03B6 (HI), stepping the PPU address down one
     * row, then uploads 15 blank ($00) tiles via LD1DF — erasing the text box. */
    {
        uint8_t counter = 10u;
        while (counter > 0u) {
            if (ptr_lo != NULL && ptr_hi != NULL) {
                uint16_t sum = (uint16_t)(*ptr_hi) + 0x20u;   /* $03B7 (lo) += $20 */
                *ptr_hi = (uint8_t)(sum & 0xFFu);
                *ptr_lo = (uint8_t)(*ptr_lo + (uint8_t)(sum >> 8));  /* carry → $03B6 */
            }

            if (z47 != NULL) {
                *z47 = 0x0Fu;
            }

            if (step_lc0ab != NULL) {
                step_lc0ab(user);
            }

            counter--;
        }
    }

    if (zfd != NULL) {
        *zfd = 0u;
    }
}

/* LCB64 ($CB64, reached through every LCB0C step) writes six bytes of the LIVE
 * $0356 palette: $036F/$0370/$0371 (sprite palette 2) and $0373/$0374/$0375
 * (sprite palette 3).  The port keeps $0356 in three places and only
 * nmi_palette_stream is uploaded, so the call sites target that one -- but the
 * boss-reveal ramp L979B READS frame->obj_pattern_0356 to decide whether an
 * entry has reached its L97C0 target.  With the two out of step the ramp judges
 * stale values and never starts: the Wily Machine's chamber kept SP2/SP3
 * entries 2,3 at $0F (and a stray $22) for the whole fight while the ROM ramped
 * them to $11/$2C/$25/$15.  Fan the six bytes out after every LCB0C step. */
static void mm2_lcb64_pal_sync(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    static const uint8_t k_lcb64_idx[6] = { 25u, 26u, 27u, 29u, 30u, 31u };
    uint8_t k;

    if (frame == NULL || nmi == NULL) { return; }
    for (k = 0u; k < 6u; ++k) {
        const uint8_t i2 = k_lcb64_idx[k];
        const uint8_t v  = nmi->nmi_palette_stream[i2];
        frame->obj_pattern_0356[i2] = v;
        nmi->pal_out_0356[i2]       = v;
    }
}

/* ---------------------------------------------------------------------------
 * mm2_pal_0366_set -- write the ONE ROM byte $0366 through all three of its
 * port aliases.
 *
 * $0366 is sprite-palette entry 0, i.e. PPU $3F10, which the hardware MIRRORS
 * onto $3F00 -- the universal backdrop.  The boss code writes it constantly:
 * the hit flash ($30), Flash Man's screen flash ($20), the death strobe, and
 * the $0F pin that ends each of them.  In the port that byte is split three
 * ways -- frame->obj_pattern_0356[16] (the shadow game code reads),
 * nmi->pal_out_0356[16], and nmi->nmi_palette_stream[16] (the ONLY one LD0F5
 * uploads; LC427 keeps just the BG half [0..15] of the two nmi buffers in
 * sync, so the sprite half never propagates on its own).
 *
 * Writing fewer than all three is the single most repeated bug in this port:
 * the flash or the strobe goes missing, or -- worse -- the $0F that ENDS it
 * does, and the backdrop sticks at $20/$30 for the rest of the fight.  That is
 * what left Flash Man's arena white for 835 frames on the flashman tape.  So
 * there is exactly one way to write $0366 now: this function.  Do not assign
 * any of the three aliases directly.
 * ---------------------------------------------------------------------------*/
static void mm2_pal_0366_set(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t v)
{
    if (frame != NULL) { frame->obj_pattern_0356[16] = v; }
    if (nmi != NULL) {
        nmi->pal_out_0356[16]       = v;
        nmi->nmi_palette_stream[16] = v;
    }
}

#include "mm2_seq_trampolines.inc"


#include "mm2_boss.inc"


/* ===========================================================================
 * Batch 7 — bank 0E type handlers (L9A73_t12 through LA9EC_t33)
 * ===========================================================================*/

/* ── ROM tables for L9A73_t12 ─────────────────────────────────────────────*/
/* L9B25: base offset into near/far tables indexed by zone-adjusted x_page. */
static const uint8_t k_l9b25_base[7] = {
    0x00, 0x08, 0x24, 0x00, 0x44, 0x5C, 0x8C
};
/* L9B3C: max state value per zone (wrap back to 0 when state reaches this). */
static const uint8_t k_l9b3c_max[7] = {
    0x08, 0x1C, 0x54, 0x44, 0x18, 0x30, 0x14
};
/* L9B2C/L9B30/L9B34/L9B38: velocity parameters indexed by vel_idx (0-3). */
static const uint8_t k_l9b2c_yvel_lo[4] = { 0x1B, 0x00, 0xE5, 0x00 };
static const uint8_t k_l9b30_yvel_hi[4] = { 0xFF, 0x00, 0x00, 0x00 };
static const uint8_t k_l9b34_xvel_lo[4] = { 0x00, 0xE5, 0x00, 0xE5 };
static const uint8_t k_l9b38_flags[4]   = { 0x80, 0x80, 0xC0, 0xC0 };
/* Near waypoint table (base L9B43, 161 bytes): alternating pos/vel_idx pairs. */
/* 161 B, from the player's assets (MM2_ETBL_L9B43_NEAR); bound in fl_bind_tables. */
static const uint8_t *k_l9b43_near;
/* Far waypoint table (base L9BBB, 161 bytes): alternating pos/vel_idx pairs. */
/* 161 B, from the player's assets (MM2_ETBL_L9BBB_FAR); bound in fl_bind_tables. */
static const uint8_t *k_l9bbb_far;

#include "mm2_object_handlers.inc"

void mm2_obj_type_dispatch_l92f0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   uint8_t slot, void *user)
{
    const MM2GameFrameCallbacks *cbs;
    MM2GameFrameCallbacks *cbs_nc;  /* non-const alias for older handlers */
    uint8_t type;

    if (frame == NULL || nmi == NULL) return;
    cbs    = (const MM2GameFrameCallbacks *)user;
    cbs_nc = (MM2GameFrameCallbacks *)(uintptr_t)cbs; /* cast for non-const handlers */
    type   = frame->obj_2_type_0410[slot];

    switch (type) {
        case 0x00: case 0x01:
            (void)mm2_object_handler_l948d(frame, nmi, slot, cbs_nc);
            break;
        case 0x02:
            (void)mm2_type02_update_l9523(frame, nmi, slot, cbs);
            break;
        case 0x03:
            (void)mm2_object_handler_l9555(frame, nmi, slot, cbs_nc);
            break;
        case 0x04:
            (void)mm2_type04_update_l95d7(frame, nmi, slot, cbs);
            break;
        case 0x05:
            (void)mm2_object_handler_l964e(frame, nmi, slot, cbs_nc);
            break;
        case 0x06:
            (void)mm2_object_handler_l9671(frame, nmi, slot, cbs_nc);
            break;
        case 0x07:
            (void)mm2_object_handler_l9675(frame, nmi, slot, cbs_nc);
            break;
        case 0x08:
            (void)mm2_object_handler_l96e5(frame, nmi, slot, cbs_nc);
            break;
        case 0x09:
            (void)mm2_object_handler_l976f(frame, nmi, slot, cbs_nc);
            break;
        case 0x0A:
            (void)mm2_object_handler_l9776(frame, nmi, slot, cbs_nc);
            break;
        case 0x0B: case 0x0E: case 0x18: case 0x24: case 0x35: case 0x3B: case 0x3F:
        case 0x4D:
            (void)mm2_type0b_update_l982b(frame, nmi, slot, cbs);
            break;
        case 0x0C:
            (void)mm2_type0c_update_l982f(frame, nmi, slot, cbs);
            break;
        case 0x0D:
            (void)mm2_object_handler_l988f(frame, nmi, slot, cbs_nc);
            break;
        case 0x0F:
            (void)mm2_type0f_update_l98e3(frame, nmi, slot, cbs);
            break;
        case 0x10:
            (void)mm2_type10_update_l9a43(frame, nmi, slot, cbs);
            break;
        case 0x11:
            mm2_type11_update_l9a65(frame, nmi, slot);
            break;
        case 0x12:
            (void)mm2_type12_update_l9a73(frame, nmi, slot, cbs);
            break;
        case 0x13:
            (void)mm2_type13_update_l9c5b(frame, nmi, slot, cbs);
            break;
        case 0x14:
            mm2_type14_spawn_l9c90(frame, nmi, slot, cbs);
            break;
        case 0x15:
            (void)mm2_type15_update_l9dce(frame, nmi, slot, cbs);
            break;
        case 0x16:
            (void)mm2_type16_update_l9e81(frame, nmi, slot, cbs);
            break;
        case 0x17:
            (void)mm2_type17_update_l9f22(frame, nmi, slot, cbs);
            break;
        case 0x19:
            (void)mm2_type19_update_l9fd1(frame, nmi, slot, cbs);
            break;
        case 0x1A:
            (void)mm2_type1a_update_la136(frame, nmi, slot, cbs);
            break;
        case 0x1B:
            (void)mm2_type1b_update_la154(frame, nmi, slot, cbs);
            break;
        case 0x1C:
            (void)mm2_type1c_update_la169(frame, nmi, slot, cbs);
            break;
        case 0x1D:
            (void)mm2_type1d_update_la2f4(frame, nmi, slot, cbs);
            break;
        case 0x1E:
            (void)mm2_type1e_update_la3ed(frame, nmi, slot, cbs);
            break;
        case 0x1F:
            (void)mm2_type1f_update_la446(frame, nmi, slot, cbs);
            break;
        case 0x20:
            mm2_type20_update_la47e(frame, slot);
            break;
        case 0x21:
            (void)mm2_type21_update_la485(frame, nmi, slot, cbs);
            break;
        case 0x22:
            (void)mm2_type22_update_la4a6(frame, nmi, slot, cbs);
            break;
        case 0x23:
            (void)mm2_type23_update_la4c2(frame, nmi, slot, cbs);
            break;
        case 0x25:
            (void)mm2_type25_update_la55a(frame, nmi, slot, cbs);
            break;
        case 0x26:
            (void)mm2_type26_update_la5ab(frame, nmi, slot, cbs);
            break;
        case 0x27:
            (void)mm2_type27_update_la5b8(frame, nmi, slot, cbs);
            break;
        case 0x28:
            (void)mm2_type28_update_la5c5(frame, nmi, slot, cbs);
            break;
        case 0x29:
            (void)mm2_type29_update_la62a(frame, nmi, slot, cbs);
            break;
        case 0x2A:
            (void)mm2_type2a_update_la6f1(frame, nmi, slot, cbs);
            break;
        case 0x2B:
            (void)mm2_type2b_update_la70d(frame, nmi, slot, cbs);
            break;
        case 0x2C:
            (void)mm2_type2c_update_la72e(frame, nmi, slot, cbs);
            break;
        /* LA7D7 entry ($2D/$2E/$57): lda #$01; sta $04E0,x.  ROM L92F0[$57]
         * points at $A7D7 too (shared handler), so $57 uses the identical
         * #$01 entry path as $2D/$2E; without this case it fell to the no-op
         * default and never ran its stepper. */
        case 0x2D: case 0x2E: case 0x57:
            (void)mm2_type2f_or_2d2e_update_la7d3(frame, nmi, slot, 0x01u, cbs);
            break;
        /* LA7D3 entry ($2F): lda #$08; bne LA7D9; sta $04E0,x */
        case 0x2F:
            (void)mm2_type2f_or_2d2e_update_la7d3(frame, nmi, slot, 0x08u, cbs);
            break;
        case 0x30:
            (void)mm2_type30_update_la7f2(frame, nmi, slot, cbs);
            break;
        case 0x31:
            (void)mm2_type31_update_la8ea(frame, nmi, slot, cbs);
            break;
        case 0x32:
            (void)mm2_type32_update_la9c3(frame, nmi, slot, cbs);
            break;
        case 0x33:
            (void)mm2_type33_update_la9ec(frame, nmi, slot, cbs);
            break;
        case 0x34:
            (void)mm2_type34_update_laa4e(frame, nmi, slot, cbs);
            break;
        case 0x36:
            (void)mm2_type36_update_lab89(frame, nmi, slot, cbs);
            break;
        case 0x37:
            (void)mm2_type37_update_laba4(frame, nmi, slot, cbs);
            break;
        case 0x38:
            (void)mm2_type38_update_lac12(frame, nmi, slot, cbs);
            break;
        case 0x39:
            mm2_type39_update_lac8f(frame, slot);
            break;
        case 0x3A:
            (void)mm2_type3a_update_lac96(frame, nmi, slot, cbs);
            break;
        case 0x3C:
            (void)mm2_type3c_update_lad30(frame, nmi, slot, cbs);
            break;
        case 0x3D:
            (void)mm2_type3d_update_lad4c(frame, nmi, slot, cbs);
            break;
        case 0x3E:
            (void)mm2_type3e_update_lada3(frame, nmi, slot, cbs);
            break;
        /* Air Man stage objects: $40/$41 floating-platform spawner ($AE49),
         * $42/$43 platform despawn/reset ($AF81).  Secondary-dispatched. */
        case 0x40: case 0x41:
            (void)mm2_stage_obj_l40_lae49(frame, nmi, slot, cbs);
            break;
        case 0x42: case 0x43:
            mm2_stage_obj_l42_laf81(frame, nmi, slot);
            break;
        /* Air Man platform children spawned by LAE49: $44 debris chunk ($AFA1),
         * $45 rider ($AFE0).  Secondary-dispatched. */
        case 0x44:
            (void)mm2_stage_obj_l44_lafa1(frame, nmi, slot, cbs);
            break;
        case 0x45:
            (void)mm2_stage_obj_l45_lafe0(frame, nmi, slot, cbs);
            break;
        /* Mole drill cluster: $47 drill emitter ($B0FA) spawns paired
         * $48 falling / $49 rising drills ($B18A/$B197); $4A clears all
         * live $47 emitters on defeat ($B20B → $9652).  Secondary-dispatched. */
        case 0x47:
            (void)mm2_stage_obj_l47_lb0fa(frame, nmi, slot, cbs);
            break;
        case 0x48:
            (void)mm2_stage_obj_l48_lb18a(frame, nmi, slot, cbs);
            break;
        case 0x49:
            (void)mm2_stage_obj_l49_lb197(frame, nmi, slot, cbs);
            break;
        case 0x4A:
            l9652_kill_all_type(frame, slot, 0x47u);
            break;
        /* Quick Man stage objects: $46 edge-avoiding jumper ($B01B),
         * $50 periodic type-$51 emitter ($B496).  Secondary-dispatched. */
        case 0x46:
            (void)mm2_stage_obj_l46_lb01b(frame, nmi, slot, cbs);
            break;
        case 0x50:
            (void)mm2_stage_obj_l50_lb496(frame, nmi, slot, cbs);
            break;
        case 0x51:
            (void)mm2_stage_obj_l51_lb4d0(frame, nmi, slot, cbs);
            break;
        /* Bubble Man stage objects: $4E falling-platform spawner ($B2F0),
         * $4F spawned emitter ($B421).  Secondary-dispatched. */
        case 0x4E:
            (void)mm2_stage_obj_l4e_lb2f0(frame, nmi, slot, cbs);
            break;
        case 0x4F:
            (void)mm2_stage_obj_l4f_lb421(frame, nmi, slot, cbs);
            break;
        /* Crash Man stage objects: $4B/$4C sweeping gun ($B212, fires $4D bombs
         * via LB272), $56 background-palette trigger ($B5E5).  $4D bombs move
         * through the LEEBA null stepper ($982B).  Secondary-dispatched. */
        case 0x4B: case 0x4C:
            (void)mm2_stage_obj_l4b_lb212(frame, nmi, slot, cbs);
            break;
        /* Type $52 timed-despawn stepper ($B55C); types $53/$54/$55 share the
         * oscillating stage-object body ($B573) with per-type periods
         * $7D/$BB/$FA.  Secondary-dispatched. */
        case 0x52:
            (void)mm2_stage_obj_l52_lb55c(frame, nmi, slot, cbs);
            break;
        case 0x53:
            (void)mm2_stage_obj_l53_lb569(frame, nmi, slot, 0x7Du, cbs);
            break;
        case 0x54:
            (void)mm2_stage_obj_l53_lb569(frame, nmi, slot, 0xBBu, cbs);
            break;
        case 0x55:
            (void)mm2_stage_obj_l53_lb569(frame, nmi, slot, 0xFAu, cbs);
            break;
        case 0x56:
            (void)mm2_stage_obj_l56_lb5e5(frame, nmi, slot, cbs);
            break;
        /* Type $58 bursting-orb ($B641): floor-hit spawns four fragments then
         * bounces as settling debris.  Type $59 two-stage launcher ($B6E3):
         * freeze, then aim a speed-$0400 shot at the player.  Secondary. */
        case 0x58:
            (void)mm2_stage_obj_l58_lb641(frame, nmi, slot, cbs);
            break;
        case 0x59:
            (void)mm2_stage_obj_l59_lb6e3(frame, nmi, slot, cbs);
            break;
        /* Type $5D one-shot glide-then-stop object ($B74B): coast for a fixed
         * number of frames, then zero velocity to a dead stop.  Secondary. */
        case 0x5D:
            (void)mm2_stage_obj_l5d_lb74b(frame, nmi, slot, cbs);
            break;
        /* Type $5E landing ring-burst emitter ($B767): on floor contact freeze
         * and fire expanding rings of $5F children from the $E11F/$E12F/$E13F
         * spoke-offset tables.  Secondary. */
        case 0x5E:
            (void)mm2_stage_obj_l5e_lb767(frame, nmi, slot, cbs);
            break;
        /* Metal Man saw blade ($5C).  ROM L92F0[$5C] = $982B (LEEBA null
         * stepper): LA359/LD77C seed the aimed launch velocity into the shared
         * obj_xvel/obj_yvel arrays, and LEEBA→LEEEF integrates it every frame
         * and culls the blade once it flies off-screen.  Without this case the
         * blade fell through to the no-op default — it spawned but never moved
         * and never despawned, so live blades piled up and the OAM sprite count
         * overflowed (the reported "sawblades don't get thrown + sprite flicker
         * gets worse as the fight goes on" bug). */
        case 0x5C:
            (void)mm2_type0b_update_l982b(frame, nmi, slot, cbs);
            break;
        /* ROM L92F0 routes these types to $982B (the LEEBA null stepper:
         * `jsr LEEBA; rts`) exactly like $4D/$5C/$61 — integrate velocity and
         * cull off-screen, no special AI.  Without dispatch they fell to the
         * no-op default and, once spawned, never moved or despawned (the same
         * class of bug as the $5C sawblade).  Faithful null-stepper dispatch. */
        case 0x5A: case 0x5F: case 0x60: case 0x68: case 0x6C: case 0x6E: case 0x6F:
            (void)mm2_type0b_update_l982b(frame, nmi, slot, cbs);
            break;
        /* Mecha Dragon moving block / body segment (LB855).  ROM L92F0[$63] =
         * LB855: publishes half-width→obj_0160 and top-Y→obj_0170 so L8CF4 can
         * land Mega Man on the ride blocks (narrow $10 in the z2a_zone==$08
         * dragon arena, wide $58 following boss slot 1 elsewhere).  Without it
         * the blocks never published collision and the player fell through. */
        case 0x63:
            (void)mm2_stage_obj_l63_lb855(frame, nmi, slot, cbs);
            break;
        /* Mecha Dragon controller (LB891, type $64, slot 11): spawns the
         * scrolling $63 ride blocks on a timer and seeds the boss phase/HP/
         * segment-flag globals.  ROM L92F0[$64]=LB891 (normal mode); the
         * boss-mode L93F0 path freezes it to LEFB3. */
        case 0x64:
            (void)mm2_dragon_ctrl_l64_lb891(frame, nmi, slot, cbs);
            break;
        /* Mecha Dragon body segments (bank 0E): $65 velocity-sync (LB97A), $66
         * mid segment (LB9B7), $67 head that drives the boss-AI phase (LB9CE),
         * $69 Y-driven segment (LB9FE). */
        case 0x65:
            (void)mm2_segment_sync_lb97a(frame, nmi, slot, true, cbs);
            break;
        case 0x66:
            (void)mm2_dragon_seg66_lb9b7(frame, nmi, slot, cbs);
            break;
        case 0x67:
            (void)mm2_dragon_seg67_lb9ce(frame, nmi, slot, cbs);
            break;
        case 0x69:
            (void)mm2_dragon_seg69_lb9fe(frame, nmi, slot, cbs);
            break;
        /* Picopico-kun (Wily 2) wall block — ROM L92F0[$6A]=LBA32: slide in,
         * hold, aim a shot at the player (LF197), and drain $06C1 by 2 when the
         * block is destroyed.  Secondary-dispatched. */
        case 0x6A:
            mm2_type6a_block_lba32(frame, nmi, slot, cbs);
            break;
        /* Wily Machine (Wily 5) gravity-arc shot — ROM L92F0[$6B]=LBAEF: falls
         * under gravity while the machine moves, floor-bounces in the hit state.
         * Secondary-dispatched. */
        case 0x6B:
            mm2_type6b_shot_lbaef(frame, nmi, slot, cbs);
            break;
        /* Boobeam Trap (Wily 4) cannon — ROM L92F0[$6D]=LBB25: fixed turret
         * that fires a $6E shot at the player on a timer and drains $06C1 by 6
         * when a Crash Bomb destroys it.  Secondary-dispatched. */
        case 0x6D:
            (void)mm2_type6d_cannon_lbb25(frame, nmi, slot, cbs);
            break;
        /* Boss-gauntlet teleporter door — ROM L92F0[$7C/$7D/$7E]=LBD08: LEFB3
         * step + player-contact (LE55A sets $01/z01_hit_flag and the $AD warp
         * latch); on contact record the door number in $BA for the L838B
         * refight warp.
         * $BD08: ldy #$25 / lda $1C / and #$08 / bne +2 / ldy #$0F / sty $0371
         * blinks sprite-palette-2 entry 3 while a capsule is on screen; $0371
         * is a live palette byte, so it goes to nmi->nmi_palette_stream[27]. */
        case 0x7C: case 0x7D: case 0x7E:
            {
                uint8_t blink = ((nmi->znmi_frame & 0x08u) != 0u) ? 0x25u : 0x0Fu;
                nmi->pal_out_0356[27]       = blink;
                nmi->nmi_palette_stream[27] = blink;
            }
            (void)mm2_object_step_lefb3(frame, nmi, slot, cbs);
            if (frame->z01_hit_flag != 0u) {
                frame->zba_warp_door = (uint8_t)((slot & 0x0Fu) + 1u);
            }
            break;
        /* Bubble Man's thrown enemy bubble — ROM L92F0 routes $5B to LB720
         * (buoyant lob: ceiling-reverse / wall-pop, then LEEBA).  Without it the
         * bubble fell to the no-op default and froze over the boss. */
        case 0x5B:
            (void)mm2_type5b_update_lb720(frame, nmi, slot, cbs);
            break;
        /* Wood Man leaf projectiles.  $61 = shield core ($982B = LEEBA only);
         * $62 = shield-forming / falling-fan leaf ($B818). */
        case 0x61:
            (void)mm2_type0b_update_l982b(frame, nmi, slot, cbs);
            break;
        case 0x62:
            (void)mm2_type62_leaf_update_lb818(frame, nmi, slot, cbs);
            break;
        /* Dropped-item stepper (LBCA9/LBCB1): big items $75/$76/$78/$7A/$7B use
         * z01=7/z02=8 (ROM dispatches all five to $BCA9); small items $77/$79
         * use z01=3/z02=4 (ROM $BCB1). */
        /* Wily-castle ceiling drippers and their falling drip.  ROM L92F0
         * routes $72/$73 to $BC30 (the emitter) and $74 to $BC79 (the drip,
         * whose landing pushes SFX $3D/$3E from $BC9C).  All three fell to the
         * no-op default, so the drips never spawned and the splash never
         * played -- the wilyStages APU divergence at 75216. */
        /* Wily-6 drifting decoration ($BB98) and the Wily-3 lunging robot fish
         * ($BBAD).  Both fell to the no-op default: $70 never drifted, and the
         * fish that leap from below the Guts Dozer stage's floor stayed
         * submerged for the whole stage. */
        case 0x70:
            mm2_type70_drift_lbb98(frame, slot);
            break;
        case 0x71:
            mm2_type71_lunger_lbbad(frame, nmi, slot, cbs);
            break;
        case 0x72: case 0x73:
            (void)mm2_dripper_lbc30(frame, nmi, slot, cbs);
            break;
        case 0x74:
            (void)mm2_drip_lbc79(frame, nmi, slot, cbs);
            break;
        case 0x75: case 0x76: case 0x78: case 0x7A: case 0x7B:
            (void)mm2_item_step_lbca9(frame, nmi, slot, 0x07u, 0x08u, cbs);
            break;
        case 0x77: case 0x79:
            (void)mm2_item_step_lbca9(frame, nmi, slot, 0x03u, 0x04u, cbs);
            break;
        default:
            /* Type not handled in this switch: a stage-object-stepper type in
             * $5B / $63-$71 / $7C-$7F whose bank-0E handler ($B720..$BD24) is
             * not yet lifted.  The $982B null-stepper types, the $A7D7-shared
             * $57, and the $52-$59 / $5D / $5E handlers are dispatched above.
             *
             * Deliberately DEFERRED (documented, not yet faithfully portable):
             *   $5B (LB720): reads a STALE ZP $01 (X half-width) that it never
             *     sets before LF0CF — the C collision helpers take z01 as an
             *     explicit parameter, so the leftover-from-previous-object value
             *     cannot be reproduced without threading a persistent ZP-$01
             *     field through every LF02C/LF0CF call site (invasive, one
             *     handler).  Keep deferred until ZP-$01 threading is warranted.
             *
             *   $65, $66, $67, $69, $6A, $6B, $72/$73, $74 (Mecha Dragon):
             *     lifted above, as are the Boobeam cannon $6D (LBB25) and the
             *     $63 ride-block / body-segment handler (LB855).  The two
             *     former stragglers $70 (LBB98) and $71 (LBBAD) are lifted too,
             *     so nothing in $40-$7E now reaches this default with a real
             *     bank-0E handler behind it.
             *     The dragon controller (LB891) is not type-dispatched; it seeds
             *     shared globals ($05A7 segment flags, $B1/$B2/$B3 phase,
             *     $04E1/$06C1 HP counters) and the $0356 palette buffer;
             *     projectiles $6A/$6D decrement the $06C1 boss-HP counter;
             *     $72/$73 calve $74 debris whose audio table overlaps $72's own
             *     code bytes ($BC35).  Lift the remaining custom leaves with SDL
             *     verification, not
             *     piecemeal.
             *
             *   $7C/$7D/$7E (LBD08): boss-defeat / weapon-get capsule.  Blinks
             *     palette entry $0371 between $25 and $0F on frame bit3, runs
             *     LEFB3, then `if $01 != 0: $BA = (slot & $0F) + 1`.  $BA is the
             *     bank-14 STAGE-TRANSITION / boss-index signal (bank14 L83xx:
             *     drives `inc $0440`, `sta $B3` boss index, `jsr LC80C`), so
             *     this object triggers the post-boss stage transition when its
             *     $01 gate fires.  Two blockers: (a) the palette write needs the
             *     $40-style nmi->pal_out_0356 routing (index 27 = sprite pal);
             *     (b) ZP $01 after LEFB3 is not modeled as a frame field, and
             *     the transition trigger is only verifiable at boss defeat
             *     (visual/cutscene).  Firing $BA wrong would break boss
             *     completion → deferred with the boss-cutscene work.
             *
             *   $7F (LBD24): NOT a handler — LBD24 onward is $FF padding to the
             *     end of bank 0E.  Type $7F is never spawned in normal play;
             *     the no-op default is the correct, safe behaviour (executing
             *     the $FF fill would be garbage).  Do NOT lift.
             * No-op. */
            break;
    }
}

/* ── Batch 9: Boss arena gameplay (bank 0E + fixed bank) ────────────────────
 * Routines: L8A20, L8A84, L8C6A, L880D, L8CF4, L8B83, L8922, L8DF5, L8E65, LD3E0
 * All fully unlocked (no stubs). Lifted 2026-07-XX.
 * ──────────────────────────────────────────────────────────────────────────*/

#include "mm2_player_engine.inc"


#include "mm2_scroll_zone.inc"
#include "mm1_objects.inc"


/* ===========================================================================
 * Batch 11: bank 0B boss gameplay cluster + bank 0E pair
 * Functions: L9035, L9053, L90C5, L910A, L9165, L91A4, LAF4C, LB272
 * Source: asm/bank11_labeled.s (bank 0B) + asm/bank14_labeled.s (bank 0E)
 * ===========================================================================*/

/* ---------------------------------------------------------------------------
 * L9053 ($9053, bank 0B): boss movement setup.
 * ROM: sta $09 / lda #$00 / sta L0008 / tya / clc / adc #$10 / tax / stx $2B
 *      / jsr LA38C
 * Called from L9035 (fall-through with A=2, Y=spawn_slot) and other callers.
 * a_hi9 = value to store in ZP $09 (speed hi);
 * y_slot = secondary object slot (from LA352/LF159 return); slot = y_slot+$10.
 * ---------------------------------------------------------------------------*/
void mm2_boss_move_l9053(MM2FrameState *frame, uint8_t a_hi9, uint8_t y_slot)
{
    uint8_t slot;

    if (frame == NULL) { return; }

    /* sta $09; lda #$00; sta L0008: speed = $08:$09 = 0:a_hi9 */
    /* tya; clc; adc #$10; tax; stx $2B: slot = y_slot + $10 */
    slot = (uint8_t)(y_slot + 0x10u);
    frame->z2b_spawn_timer = slot;    /* stx $2B */

    /* jsr LA38C — aim setup: boss faces player, applies speed to slot */
    mm2_aim_setup_la38c(frame, slot, 0u, a_hi9);
}

/* ---------------------------------------------------------------------------
 * L9035 ($9035, bank 0B): boss approach — spawn shot and set up movement.
 * ROM: lda #$2C / jsr LC051
 *      lda #$01 / sta $06A1
 *      lda #$68 / ldx #$01 / jsr LA352
 *      bcs L9063
 *      clc / lda $04B0,y / adc #$10 / sta $04B0,y
 *      lda #$02
 *      [fall to L9053]
 * L9063: rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_approach_l9035(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t spawn_slot;

    if (frame == NULL || nmi == NULL) { return; }

    /* lda #$2C; jsr LC051 — push track $2C (approach sound) */
    mm2_track_queue_push_lc051(frame, 0x2Cu);

    /* lda #$01; sta $06A1 — set boss slot-1 anim sequence = 1 */
    frame->obj_anim_06a0[1] = 1u;

    /* lda #$68; ldx #$01; jsr LA352 — spawn shot type $68 from slot 1 */
    spawn_slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x68u, cbs);
    if (spawn_slot == 0xFFu) { return; }  /* bcs L9063 */

    /* clc; lda $04B0,y; adc #$10; sta $04B0,y — adjust secondary Y hi */
    frame->obj_2_y_hi_04b0[spawn_slot] =
        (uint8_t)(frame->obj_2_y_hi_04b0[spawn_slot] + 0x10u);

    /* lda #$02; [fall to L9053] */
    mm2_boss_move_l9053(frame, 2u, spawn_slot);
}

/* ---------------------------------------------------------------------------
 * L90C5 ($90C5, bank 0B): boss target-X setup.
 * ROM: lda #$00 / sta $09 / lda #$C4 / sta L0008
 *      ldx #$01 / stx $2B
 *      lda $0460 / pha / sty $0460 / jsr LA38C
 *      lda #$C3 / sta $05A7 / pla / sta $0460 / rts
 * y_x460 = temporary player-X override (Y register at call site).
 * ---------------------------------------------------------------------------*/
void mm2_boss_setup_l90c5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           uint8_t y_x460)
{
    uint8_t saved_x460;

    if (frame == NULL || nmi == NULL) { return; }

    /* lda $0460; pha; sty $0460: temporarily override player X */
    saved_x460              = frame->obj_x_hi_0460[0];
    frame->obj_x_hi_0460[0] = y_x460;

    /* ldx #$01; stx $2B; lda #$C4; sta $08; lda #$00; sta $09
     * → slot=$2B=1, speed=$08:$09 = $C4:$00 */
    frame->z2b_spawn_timer = 1u;
    mm2_aim_setup_la38c(frame, 1u, 0xC4u, 0u);

    /* pla; sta $0460: restore player X */
    frame->obj_x_hi_0460[0] = saved_x460;

    /* lda #$C3; sta $05A7 */
    nmi->z05a7_obj_hi = 0xC3u;
}

/* ---------------------------------------------------------------------------
 * L910A ($910A, bank 0B): boss proximity check.
 * ROM: sec / lda $04A0 / sbc $04A1 / bcs L9117 / eor #$FF / adc #$01
 *      L9117: cmp #$04 / bcs L9120 / jsr L9035 / sec / rts
 *      L9120: clc / rts
 * Returns true (carry set) if proximity trigger (calls L9035).
 * Returns false (carry clear) if out of range.
 * ---------------------------------------------------------------------------*/
bool mm2_boss_proximity_l910a(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2GameFrameCallbacks *cbs)
{
    uint8_t diff;

    if (frame == NULL || nmi == NULL) { return false; }

    /* sec; lda $04A0; sbc $04A1 → diff = [0] - [1], carry if no borrow */
    if (frame->obj_y_hi_04a0[0] >= frame->obj_y_hi_04a0[1]) {
        diff = (uint8_t)(frame->obj_y_hi_04a0[0] - frame->obj_y_hi_04a0[1]);
    } else {
        /* eor #$FF; adc #$01 — negate to get absolute difference */
        diff = (uint8_t)(frame->obj_y_hi_04a0[1] - frame->obj_y_hi_04a0[0]);
    }

    /* cmp #$04; bcs L9120 (out of range) */
    if (diff >= 4u) { return false; }  /* clc; rts */

    /* jsr L9035; sec; rts */
    mm2_boss_approach_l9035(frame, nmi, cbs);
    return true;
}

/* ---------------------------------------------------------------------------
 * L91A4 ($91A4, bank 0B): boss velocity apply.
 * ROM: jsr LA14F
 *      sec / lda $B5 / sbc $0661 / sta $B5
 *          / lda $B6 / sbc $0641 / sta $B6
 *      beq L91D2
 *      ldy $0641 / bpl L91C9
 *        cmp #$10 / bcs L91D2 / clc / adc #$10 / sta $B6 / jmp L91D2
 *      L91C9: cmp #$11 / bcs L91D2 / sec / sbc #$10 / sta $B6
 *      L91D2: lda $0421 / and #$40 / beq L91EF
 *        clc / lda $B7 / adc $0621 / sta $B7
 *            / lda $B8 / adc $0601 / sta $B8
 *            / lda $B9 / adc #$00 / sta $B9 / rts
 *      L91EF: sec / lda $B7 / sbc $0621 / sta $B7
 *             / lda $B8 / sbc $0601 / sta $B8
 *             / lda $B9 / sbc #$00 / sta $B9 / rts
 * ---------------------------------------------------------------------------*/
void mm2_boss_velocity_l91a4(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io,
                              const MM2GameFrameCallbacks *cbs)
{
    uint8_t b6_new;
    uint16_t b56;

    if (frame == NULL || nmi == NULL) { return; }

    /* jsr LA14F — boss update (handles anim, NMI, etc.) */
    mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);

    /* 16-bit B5:B6 -= 0661:0641 (slot-1 Y velocity lo:hi) */
    b56 = (uint16_t)((uint16_t)frame->zb6_scroll_aux1 << 8u)
        | (uint16_t)frame->zb5_scroll_aux0;
    b56 = (uint16_t)(b56
        - (uint16_t)((uint16_t)frame->obj_yvel_hi_0640[1] << 8u)
        - (uint16_t)frame->obj_yvel_lo_0660[1]);
    frame->zb5_scroll_aux0 = (uint8_t)(b56 & 0xFFu);
    frame->zb6_scroll_aux1 = (uint8_t)(b56 >> 8u);
    b6_new = frame->zb6_scroll_aux1;

    if (b6_new != 0u) {
        /* Clamp B6 based on direction of slot-1 Y velocity */
        if (frame->obj_yvel_hi_0640[1] & 0x80u) {
            /* negative Y vel: bpl branch NOT taken */
            if (b6_new < 0x10u) {
                frame->zb6_scroll_aux1 =
                    (uint8_t)(b6_new + 0x10u);   /* clc; adc #$10 */
            }
        } else {
            /* positive Y vel: bpl taken → L91C9 */
            if (b6_new < 0x11u) {
                frame->zb6_scroll_aux1 =
                    (uint8_t)(b6_new - 0x10u);   /* sec; sbc #$10 */
            }
        }
    }

    /* L91D2: lda $0421; and #$40; beq L91EF — check slot-1 moving-right bit */
    if (frame->obj_flags_0420[1] & 0x40u) {
        /* Moving right: add X velocity to B7:B8:B9 (24-bit add) */
        uint16_t b78 = (uint16_t)((uint16_t)frame->zb8_scroll_aux3 << 8u)
                     | (uint16_t)frame->zb7_scroll_aux2;
        uint32_t b789 = ((uint32_t)frame->zb9_scroll_aux4 << 16u)
                      | (uint32_t)b78;
        uint32_t xvel = ((uint32_t)frame->obj_xvel_hi_0600[1] << 8u)
                      | (uint32_t)frame->obj_xvel_lo_0620[1];
        b789 += xvel;
        frame->zb7_scroll_aux2 = (uint8_t)(b789 & 0xFFu);
        frame->zb8_scroll_aux3 = (uint8_t)((b789 >> 8u) & 0xFFu);
        frame->zb9_scroll_aux4 = (uint8_t)((b789 >> 16u) & 0xFFu);
    } else {
        /* L91EF: subtract X velocity from B7:B8:B9 (24-bit sub) */
        uint16_t b78 = (uint16_t)((uint16_t)frame->zb8_scroll_aux3 << 8u)
                     | (uint16_t)frame->zb7_scroll_aux2;
        uint32_t b789 = ((uint32_t)frame->zb9_scroll_aux4 << 16u)
                      | (uint32_t)b78;
        uint32_t xvel = ((uint32_t)frame->obj_xvel_hi_0600[1] << 8u)
                      | (uint32_t)frame->obj_xvel_lo_0620[1];
        b789 -= xvel;
        frame->zb7_scroll_aux2 = (uint8_t)(b789 & 0xFFu);
        frame->zb8_scroll_aux3 = (uint8_t)((b789 >> 8u) & 0xFFu);
        frame->zb9_scroll_aux4 = (uint8_t)((b789 >> 16u) & 0xFFu);
    }
}

/* ---------------------------------------------------------------------------
 * L9165 ($9165, bank 0B): boss contact / death handler.
 * ROM: lda $04A0 / cmp #$B0 / bcc L9174
 *        lda #$00 / sta $0661 / sta $0641
 *      L9174: lda #$0F / sta $0366 / jsr LA59D / bcc L9199
 *        lda #$0D / sta $B2 / lda #$00 / sta $0661/$0641/$0621/$0601
 *        inc $05AA / lda #$07 / sta $B1 / bne L91A4 (always)
 *      L9199: lda $02 / cmp #$01 / bne L91A4
 *        lda #$30 / sta $0366
 *      [fall to L91A4]
 * ---------------------------------------------------------------------------*/
void mm2_boss_contact_l9165(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* lda $04A0; cmp #$B0; bcc L9174 — clamp velocities if Y >= $B0 */
    if (frame->obj_y_hi_04a0[0] >= 0xB0u) {
        frame->obj_yvel_lo_0660[1] = 0u;   /* sta $0661 */
        frame->obj_yvel_hi_0640[1] = 0u;   /* sta $0641 */
    }

    /* L9174: lda #$0F; sta $0366 — set boss palette entry.
     *
     * $0366 is SPLIT in the port: game code writes obj_pattern_0356[16], but
     * LD0F5 uploads nmi_palette_stream[], and only [0..15] (the BG half) is
     * kept in sync -- the sprite half is written directly by the zone code.
     * $0366 is sprite-palette entry 0, i.e. $3F10, which the PPU MIRRORS onto
     * $3F00, the universal backdrop.  That is how the Wily bosses flash the
     * screen white on a hit ($919F below) and strobe it during the death fade:
     * the BG palette dims toward black while the backdrop flashes, which is
     * what draws the boss in silhouette.  Writing only the frame shadow left
     * the flash invisible -- the boss just faded to black.  Write both aliases,
     * the same way the unpause path writes both aliases of $AA. */
    mm2_pal_0366_set(frame, nmi, 0x0Fu);

    /* jsr LA59D — boss hitscan */
    if (mm2_boss_hitscan_la59d(frame, nmi, cbs)) {
        /* bcs path — boss was hit */
        /* lda #$0D; sta $B2 */
        frame->zb2_step_timer = 0x0Du;
        /* clear all slot-1 velocities */
        frame->obj_yvel_lo_0660[1] = 0u;
        frame->obj_yvel_hi_0640[1] = 0u;
        frame->obj_xvel_lo_0620[1] = 0u;
        frame->obj_xvel_hi_0600[1] = 0u;
        /* inc $05AA */
        nmi->z05aa_obj_dead++;
        /* lda #$07; sta $B1 */
        nmi->zb1_stage = 7u;
        /* bne L91A4 (always — B1 != 0) */
        mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L9199: lda $02; cmp #$01; bne L91A4 */
    if (frame->z02_boss_hit == 1u) {
        /* lda #$30; sta $0366 — backdrop to white for this frame. */
        mm2_pal_0366_set(frame, nmi, 0x30u);
    }
    /* [fall to L91A4] */
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);
}

/* ---------------------------------------------------------------------------
 * LAF4C ($AF4C, bank 0E): palette column fill.
 * ROM: lda #$03 / sta $02  (counter)
 *      LAF50: lda LAF69,y / sta $0356,x / sta $0376,x / sta $0386,x
 *             / sta $0396,x / sta $03A6,x / iny / inx / dec $02 / bpl LAF50
 *      rts
 * Fills 4 columns (x_col..x_col+3) across all 5 pattern bank arrays.
 * LAF69 table: $0F,$21,$21,$21,$0F,$31,$35,$21,$0F,$30,$25,$10,$0F,$30,$15,$0F
 * ---------------------------------------------------------------------------*/
static const uint8_t k_laf69_pal[16] = {
    0x0F,0x21,0x21,0x21, 0x0F,0x31,0x35,0x21,
    0x0F,0x30,0x25,0x10, 0x0F,0x30,0x15,0x0F
};

void mm2_pal_col_fill_laf4c(MM2FrameState *frame, uint8_t x_col, uint8_t y_row)
{
    uint8_t i, val;

    if (frame == NULL) { return; }

    /* loop 4 times (counter $02: 3,2,1,0) */
    for (i = 0u; i < 4u; i++) {
        val = k_laf69_pal[(uint8_t)(y_row + i) & 0x0Fu];
        frame->obj_pattern_0356[x_col + i] = val;   /* sta $0356,x */
        frame->obj_pattern_0376[x_col + i] = val;   /* sta $0376,x */
        frame->obj_pattern_0386[x_col + i] = val;   /* sta $0386,x */
        frame->obj_pattern_0396[x_col + i] = val;   /* sta $0396,x */
        frame->obj_pattern_03a6[x_col + i] = val;   /* sta $03A6,x */
    }
}

/* ---------------------------------------------------------------------------
 * LB272 ($B272, bank 0E): secondary-object spawn + hitbox/position setup.
 *
 * ROM (full body, decoded from byte dump $B272-$B2D9):
 *   ldx $01                              — x_type = ZP $01
 *   lda $4A / and LB2DC,x / clc / adc LB2DD,x / sta $0B
 *   lda LB2DE,x / sta $0D
 *   lda #$00 / sta $0A / sta $0C
 *   jsr LC874                            — div16: $0E=quotient, $0F=rem
 *   ldx $2B / lda #$25 / jsr LC051       — restore X, push track $25
 *   lda #$4D / jsr LF159 / bcs LB2D9    — spawn secondary type $4D
 *   ldx $01                              — reload x_type
 *   lda LB2DF,x / sta $0670,y            — hitbox Y cmp
 *   lda LB2E0,x / sta $0650,y            — hitbox X cmp
 *   lda $0E / sta $0630,y                — hitbox X ref = quotient
 *   lda $0F / sta $0610,y                — hitbox mask = remainder
 *   sec / lda $04B0,y / sbc LB2E1,x / sta $04B0,y  — adjust secondary Y
 *   lda $0430,y / and #$40 / bne LB2C6  — if bit6 set skip inx;inx
 *   inx / inx
 *   LB2C6: clc / lda $0470,y / adc LB2E2,x / sta $0470,y
 *          lda $0450,y / adc LB2E3,x / sta $0450,y
 *   LB2D9: ldx $2B / rts
 *
 * Combined table at LB2DC ($B2DC): 20 bytes spanning LB2DC+LB2E3+LB2E7.
 * ---------------------------------------------------------------------------*/
/* 20 B, from the player's assets (MM2_ETBL_LB272_TBL); bound in fl_bind_tables. */
static const uint8_t *k_lb272_tbl;

void mm2_spawn_adjust_lb272(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             uint8_t x_type,
                             const MM2GameFrameCallbacks *cbs)
{
    uint8_t z0b, z0d, z0e, z0f;
    uint8_t y_slot;
    uint8_t xi;

    if (frame == NULL || nmi == NULL) { return; }

    /* Compute div16 inputs from table */
    z0b = (uint8_t)((frame->z4a_weapon_sub & k_lb272_tbl[x_type])
                  + k_lb272_tbl[x_type + 1u]);
    z0d = k_lb272_tbl[x_type + 2u];

    /* jsr LC874: divide $00:z0b by $00:z0d → quotient in z0e, remainder in z0f
     * ROM: $0A:$0B / $0C:$0D → result in $0E (quotient), $0F (remainder lo) */
    z0e = 0u; z0f = 0u;
    mm2_div16_lc874(0u, z0b, 0u, z0d, &z0e, &z0f);

    /* ldx $2B; lda #$25; jsr LC051 — push audio track $25 */
    mm2_track_queue_push_lc051(frame, 0x25u);

    /* lda #$4D; jsr LF159 — spawn secondary object type $4D; Y = slot */
    y_slot = mm2_spawn_obj_lf159(frame, nmi, 0x4Du, cbs);
    if (y_slot == 0xFFu) { return; }  /* bcs LB2D9 */

    /* ldx $01 (x_type again) */
    xi = x_type;

    /* Fill hitbox fields for spawned slot */
    frame->obj_hitbox_y_cmp_0670[y_slot] = k_lb272_tbl[xi + 3u]; /* LB2DF,x */
    frame->obj_hitbox_x_cmp_0650[y_slot] = k_lb272_tbl[xi + 4u]; /* LB2E0,x */
    frame->obj_hitbox_x_ref_0630[y_slot] = z0e;                   /* $0E */
    frame->obj_hitbox_mask_0610[y_slot]  = z0f;                   /* $0F */

    /* sec; lda $04B0,y; sbc LB2E1,x; sta $04B0,y — adjust secondary Y hi */
    frame->obj_2_y_hi_04b0[y_slot] =
        (uint8_t)(frame->obj_2_y_hi_04b0[y_slot] - k_lb272_tbl[xi + 5u]);

    /* lda $0430,y; and #$40; bne LB2C6 — if hp bit6 set, skip inx;inx */
    if ((frame->obj_hp_0430[y_slot] & 0x40u) == 0u) {
        xi = (uint8_t)(xi + 2u);  /* inx; inx */
    }

    /* LB2C6: adjust secondary X position */
    /* clc; lda $0470,y; adc LB2E2,x; sta $0470,y */
    frame->obj_2_x_hi_0470[y_slot] =
        (uint8_t)(frame->obj_2_x_hi_0470[y_slot] + k_lb272_tbl[xi + 6u]);
    /* lda $0450,y; adc LB2E3,x; sta $0450,y */
    /* Note: LB2E3,x uses absolute $B2E3 as base, which is tbl offset 7 */
    frame->obj_2_x_page_0450[y_slot] =
        (uint8_t)(frame->obj_2_x_page_0450[y_slot] + k_lb272_tbl[7u + xi]);
    /* LB2D9: ldx $2B; rts */
}

/* ===========================================================================
 * BATCH 12: fixed-bank helpers + bank 0B boss + bank 0D AI
 * ===========================================================================
 */

/* ---------------------------------------------------------------------------
 * LD2EF ($D2EF, fixed): pattern-row palette fill from ROM table.
 *
 * ROM: asl a; asl a; tax; inx; ldy #$01
 *      loop: lda $D302,x → sta $0366,y; iny; inx; cpy #$04; bne loop; rts
 *
 * Writes 3 bytes from ROM table at $D302 (indexed a_idx*4+1..+3) into
 * frame->obj_pattern_0356[17..19] ($0367-$0369).
 * The ROM table stores background-palette-row tiles for boss patterns.
 * ---------------------------------------------------------------------------*/
/* 48 B, from the player's assets (MM2_ETBL_LD2EF_TBL_D302); bound in fl_bind_tables. */
static const uint8_t *k_ld2ef_tbl_d302;

void mm2_pal_row_fill_ld2ef(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t a_idx)
{
    uint8_t x, y;

    /* asl a; asl a → a_idx * 4 */
    x = (uint8_t)((a_idx << 2u) + 1u); /* tax; inx: start at tbl[a_idx*4+1] */
    y = 1u;                              /* ldy #$01 */

    /* loop: lda $D302,x → sta $0366,y; iny; inx; cpy #$04; bne loop.
     * $0366..$0369 is sprite palette 0 (Mega Man's body).  The bytes the NMI
     * uploads live in nmi->nmi_palette_stream / pal_out_0356; keep writing the
     * frame->obj_pattern_0356 shadow too, but the live buffers are what shows. */
    do {
        uint8_t col = k_ld2ef_tbl_d302[x];
        if (frame != NULL) {
            frame->obj_pattern_0356[16u + y] = col;      /* $0356+16+y */
        }
        if (nmi != NULL) {
            nmi->pal_out_0356[16u + y]       = col;
            nmi->nmi_palette_stream[16u + y] = col;
        }
        y = (uint8_t)(y + 1u);
        x = (uint8_t)(x + 1u);
    } while (y < 4u);
}

/* ---------------------------------------------------------------------------
 * Helper: lda43_find_free_slot2 — re-used scan for LD753 (static, bank-agnostic).
 * Same as the internal helper used by other fixed-bank functions.
 * Searches obj_hp_0430[15..0] for an entry with bit7 clear (inactive).
 * Returns slot index, or 0xFF if none.
 *
 * (The static version already exists in this file; we re-declare it here
 * via prototype reference rather than duplicating it. Forward-use of the
 * existing static is fine within the same TU.)
 * ---------------------------------------------------------------------------*/
static uint8_t lda43_find_free_slot(const MM2FrameState *frame); /* fwd decl */

/* ROM tables for LD753 secondary-object initialization (fixed bank $D805..) */
/* 128 B, from the player's assets (MM2_ETBL_LD753_HP_D805); bound in fl_bind_tables. */
static const uint8_t *k_ld753_hp_d805;
/* 128 B, from the player's assets (MM2_ETBL_LD753_ANIM_D885); bound in fl_bind_tables. */
static const uint8_t *k_ld753_anim_d885;
/* 128 B, from the player's assets (MM2_ETBL_LD753_SCR_D981); bound in fl_bind_tables. */
static const uint8_t *k_ld753_scr_d981;
/* 128 B, from the player's assets (MM2_ETBL_LD753_TYPE2_D901); bound in fl_bind_tables. */
static const uint8_t *k_ld753_type2_d901;
/* 32 B, from the player's assets (MM2_ETBL_LD753_HITX_DA01); bound in fl_bind_tables. */
static const uint8_t *k_ld753_hitX_da01;
/* 32 B, from the player's assets (MM2_ETBL_LD753_HITY_DA02); bound in fl_bind_tables. */
static const uint8_t *k_ld753_hitY_da02;
/* 33 B, from the player's assets (MM2_ETBL_LD753_HITX2_DA21); bound in fl_bind_tables. */
static const uint8_t *k_ld753_hitX2_da21;
/* 33 B, from the player's assets (MM2_ETBL_LD753_HITY2_DA22); bound in fl_bind_tables. */
static const uint8_t *k_ld753_hitY2_da22;

/* ---------------------------------------------------------------------------
 * LD77C ($D77C, fixed bank) — object-type slot initializer.
 *
 * Entry: A = secondary object type (type_a), X = slot (slot_x).  Stores the
 * type into $0410,x and fills the slot's secondary-object arrays from the
 * fixed-bank tables LD805/LD981/LD885/LDA01/LDA02/LD901/LDA21/LDA22, then
 * zero-inits the remaining second-set fields.  Fixed bank only (no bankswitch),
 * so it is a plain C function; nmi/cbs are accepted for caller uniformity but
 * unused.  Reached both by fall-through from LD753 and by jsr from LF160/LD7CC.
 *
 * ROM trace:
 *   LD77C: sta $0410,x; tay; pha
 *          lda LD805,y → sta $0430,x        (HP/flags)
 *          lda LD981,y → sta $06F0,x        (screen-row select)
 *          lda #$14    → sta $06D0,x
 *          lda LD885,y; tay
 *          lda LDA01,y → sta $0610,x        (hitbox mask)
 *          lda LDA02,y → sta $0630,x        (hitbox x-ref)
 *          pla; tay; lda LD901,y; tay
 *          lda LDA21,y → sta $0650,x        (hitbox x-cmp)
 *          lda LDA22,y → sta $0670,x        (hitbox y-cmp)
 *          lda #$00 → sta $06B0,x/$0690,x/$04F0,x/$0120,x/$0490,x/$04D0,x/$0110,x
 *   LD7CB: rts
 * ---------------------------------------------------------------------------*/
void mm2_object_init_ld77c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            uint8_t type_a, uint8_t slot_x,
                            const MM2GameFrameCallbacks *cbs)
{
    uint8_t sec_type = type_a;
    uint8_t slot     = slot_x;
    uint8_t anim_type;  /* value from LD885,y */
    uint8_t type2;      /* value from LD901,y */

    (void)nmi;
    (void)cbs;

    if (frame == NULL) {
        return;
    }

    /* sta $0410,x (secondary object type) */
    frame->obj_2_type_0410[slot] = sec_type;

    /* fill from fixed-bank tables indexed by sec_type */
    frame->obj_hp_0430[slot]  = k_ld753_hp_d805[sec_type];
    frame->obj_06f0[slot]     = k_ld753_scr_d981[sec_type];
    frame->obj_06d0[slot]     = 0x14u; /* lda #$14 */

    anim_type = k_ld753_anim_d885[sec_type];
    frame->obj_hitbox_mask_0610[slot]  = k_ld753_hitX_da01[anim_type];
    frame->obj_hitbox_x_ref_0630[slot] = k_ld753_hitY_da02[anim_type];

    type2 = k_ld753_type2_d901[sec_type];
    frame->obj_hitbox_x_cmp_0650[slot] = k_ld753_hitX2_da21[type2];
    frame->obj_hitbox_y_cmp_0670[slot] = k_ld753_hitY2_da22[type2];

    /* lda #$00 — zero-init remaining secondary-object fields */
    frame->obj_anim_06a0[16u + slot] = 0u;  /* $06B0,x = obj_anim_06a0[16+slot] */
    frame->obj_draw_0680[16u + slot] = 0u;  /* $0690,x = obj_draw_0680[16+slot] */
    frame->obj_size_04f0[slot]       = 0u;  /* $04F0,x */
    frame->obj_dead_0120[slot]       = 0u;  /* $0120,x */
    frame->obj_2_x_lo_0490[slot]     = 0u;  /* $0490,x */
    frame->obj_2_y_lo_04d0[slot]     = 0u;  /* $04D0,x */
    frame->obj_link_0110[slot]       = 0u;  /* $0110,x */

    /* Secondary-object velocity lives in the physical $0610/$0630/$0650/$0670
     * aliases, seeded from the LDA01/02/21/22 tables above exactly as ROM
     * LD77C does (X=16+slot).  ROM never touches the $0600/$0620/$0640/$0660
     * (primary) bytes here, so there is no shared-velocity clear: doing so
     * would only clobber a primary object sharing this slot index. */

    /* Clear this slot's secondary standable-platform entry.  The player's
     * standing-on-object scan (L8CF4/L8D15) treats any nonzero obj_0160[slot]
     * (ROM $0160,x, the secondary half-width) as an eligible platform and snaps
     * Mega Man's Y to obj_0170[slot] - $0C (ROM $0170,x, the top-Y).  Only the
     * $12/$13 patrol/track-platform handlers register these, and they clear the
     * gate (obj_0160) on death and re-write both every frame; but a $40/$44/$45
     * Air Man object (which is NOT standable and never writes them) spawned into
     * a recycled slot inherited whatever a prior platform occupant left in the
     * gate.  ROM's L9220 only zeroes obj_0160 once at stage load and otherwise
     * relies on clear-on-death, so a slot that cycled platform -> spawner-child
     * could keep a stale gate + garbage top-Y, and the player vanished off the
     * bottom of the screen the instant he came within the stale half-width.
     * Zero the gate here so a freshly spawned object is never mistaken for a
     * platform until a real platform handler re-registers it.  Do NOT zero
     * obj_0170 (top-Y): the ROM's LD7CC leaves it stale, and the scan never
     * reads it while obj_0160 is 0 — zeroing it only diverged from the ROM. */
    frame->obj_0160[slot] = 0u;  /* $0160,x — secondary standable gate/half-width */
}

/* ---------------------------------------------------------------------------
 * LD753 ($D753, fixed): secondary object type initialisation.
 *
 * ROM trace:
 *   tya                        -- A = type_y
 *   ldx #$0F
 * LD756: cmp $0100,x           -- scan for existing entry
 *   beq LD7CB (rts)            -- already registered, skip
 *   dex; bpl LD756
 *   jsr LDA43                  -- find free slot (X = slot, C=1 if none)
 *   bcs LD7CB (rts)
 *   tya; sta $0100,x           -- register type_y in slot
 *   lda $B600,y → sta $0450,x  -- from zone bank (bankswitched)
 *   lda $B700,y → sta $0470,x
 *   lda $B800,y → sta $04B0,x
 *   lda $B900,y → sta $0410,x  (LD77C)
 *   tay; pha
 *   lda LD805,y → sta $0430,x  -- from fixed-bank tables
 *   lda LD981,y → sta $06F0,x
 *   lda #$14    → sta $06D0,x
 *   lda LD885,y; tay
 *   lda LDA01,y → sta $0610,x
 *   lda LDA02,y → sta $0630,x
 *   pla; tay
 *   lda LD901,y; tay
 *   lda LDA21,y → sta $0650,x
 *   lda LDA22,y → sta $0670,x
 *   lda #$00 → sta $06B0,x / $0690,x / $04F0,x / $0120,x / $0490,x / $04D0,x / $0110,x
 * LD7CB: rts
 *
 * zone_bank_16k: pointer to the current 16KB PRG bank, used to read the
 *   B600/B700/B800/B900 secondary-object spawn tables (offsets $3600-$3900).
 * ---------------------------------------------------------------------------*/
void mm2_sec_obj_type_init_ld753(MM2FrameState *frame,
                                  uint8_t type_y,
                                  const uint8_t *zone_bank_16k)
{
    int8_t  xi;
    uint8_t slot;
    uint8_t sec_type;   /* value from $B900,y */

    /* scan for an existing entry with this type */
    for (xi = 15; xi >= 0; xi--) {
        if (frame->obj_0100[(uint8_t)xi] == type_y) {
            return; /* already registered */
        }
    }

    /* find a free secondary slot */
    slot = lda43_find_free_slot(frame);
    if (slot == 0xFFu) {
        return; /* no free slot */
    }

    /* register type_y in the slot */
    frame->obj_0100[slot] = type_y;

    /* fill position/type from zone-bank tables ($B600-$B900 at offsets 0x3600-0x3900) */
    if (zone_bank_16k != NULL) {
        frame->obj_2_x_page_0450[slot] = zone_bank_16k[0x3600u + type_y];
        frame->obj_2_x_hi_0470[slot]   = zone_bank_16k[0x3700u + type_y];
        frame->obj_2_y_hi_04b0[slot]   = zone_bank_16k[0x3800u + type_y];
        sec_type                        = zone_bank_16k[0x3900u + type_y];
    } else {
        frame->obj_2_x_page_0450[slot] = 0u;
        frame->obj_2_x_hi_0470[slot]   = 0u;
        frame->obj_2_y_hi_04b0[slot]   = 0u;
        sec_type                        = 0u;
    }

    /* LD77C: init secondary-object arrays from fixed-bank tables (shared body) */
    mm2_object_init_ld77c(frame, NULL, sec_type, slot, NULL);
}

/* ---------------------------------------------------------------------------
 * LD7CC ($D7CC, fixed bank) — zone secondary-object slot init.
 * Scans $0130[15..0] for an existing entry with type_y; if found returns.
 * Allocates a free slot via LDA43; fills X/Y/page from zone_bank_16k tables
 * at $BA00/$BA40/$BA80/$BAC0 (offsets 0x3A00/3A40/3A80/3AC0); calls LD77C;
 * then stores type_y → $0120[slot] and obj_respawn_tgt_0140[type_y] → $06D0[slot].
 * ---------------------------------------------------------------------------*/
void mm2_sec_obj_zone_init_ld7cc(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  uint8_t type_y, const uint8_t *zone_bank_16k,
                                  const MM2GameFrameCallbacks *cbs)
{
    int8_t  xi;
    uint8_t slot;
    uint8_t sec_type;

    if (frame == NULL || nmi == NULL || zone_bank_16k == NULL) {
        return;
    }

    /* tya; ldx #$0F; cmp $0130,x; beq rts; dex; bpl loop */
    for (xi = 15; xi >= 0; xi--) {
        if (frame->obj_0130[(uint8_t)xi] == type_y) {
            return; /* already registered */
        }
    }

    /* jsr LDA43 — bcs rts if no free slot */
    slot = lda43_find_free_slot(frame);
    if (slot == 0xFFu) {
        return;
    }

    /* tya; pha; sta $0130,x */
    frame->obj_0130[slot] = type_y;

    /* lda $BA00,y → $0450,x; lda $BA40,y → $0470,x; lda $BA80,y → $04B0,x */
    frame->obj_2_x_page_0450[slot] = zone_bank_16k[0x3A00u + type_y];
    frame->obj_2_x_hi_0470[slot]   = zone_bank_16k[0x3A40u + type_y];
    frame->obj_2_y_hi_04b0[slot]   = zone_bank_16k[0x3A80u + type_y];
    sec_type                        = zone_bank_16k[0x3AC0u + type_y]; /* lda $BAC0,y */

    /* jsr LD77C */
    mm2_object_init_ld77c(frame, nmi, sec_type, slot, cbs);

    /* pla; sta $0120,x; tay; lda $0140,y; sta $06D0,x */
    frame->obj_dead_0120[slot] = type_y;
    frame->obj_06d0[slot]      = *mm2_spawn_gate_0140(frame, type_y);
}

/* WIDE SPAWN's LD658 (port, docs/WIDESCREEN_PLAN.md §5): the same walk over
 * the same tables with the same cursors, against edges moved out by
 * frame->port_wide_spawn -- the right edge cam + 255 + w, the left cam - w.
 * Compares are 16-bit (the ROM's are 16-bit too, as page:x pairs); a left
 * edge below 0 simply admits every entry.  Only called when the mode is on,
 * so the ROM path below is untouched. */
static void mm2_scroll_update_wide(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs,
                                   const uint8_t *zb)
{
    long cam   = (long)frame->z20_scroll_x_hi * 256L + frame->z1f_scroll_x_lo;
    long right = cam + 255L + frame->port_wide_spawn;
    long left  = cam - (long)frame->port_wide_spawn;
    uint8_t i;
#define E1(k) ((long)zb[0x3600u + (k)] * 256L + zb[0x3700u + (k)])   /* $B600/$B700 */
#define E2(k) ((long)zb[0x3A00u + (k)] * 256L + zb[0x3A40u + (k)])   /* $BA00/$BA40 */

    if (frame->z42_facing_latch & 0x40u) {                  /* moving right */
        for (i = frame->z49_tile_left; i != 0xFFu && E1(i) <= right; ++i) {
            mm2_sec_obj_type_init_ld753(frame, i, zb);
        }
        frame->z49_tile_left = i;
        for (i = frame->z48_tile_right; i != 0xFFu && E1(i) <= left; ++i) { }
        frame->z48_tile_right = i;
        for (i = frame->z4d_tile_up; i != 0xFFu && E2(i) <= right; ++i) {
            if (i < 32u && *mm2_spawn_gate_0140(frame, i) != 0u) {
                mm2_sec_obj_zone_init_ld7cc(frame, nmi, i, zb, cbs);
            }
        }
        frame->z4d_tile_up = i;
        for (i = frame->z4c_tile_down; i != 0xFFu && E2(i) <= left; ++i) { }
        frame->z4c_tile_down = i;
    } else {                                                /* moving left */
        for (i = frame->z48_tile_right; i != 0u && E1(i - 1u) >= left; --i) {
            mm2_sec_obj_type_init_ld753(frame, (uint8_t)(i - 1u), zb);
            frame->z48_tile_right = (uint8_t)(i - 1u);
        }
        for (i = frame->z49_tile_left; i != 0u && E1(i - 1u) >= right; --i) { }
        frame->z49_tile_left = i;
        for (i = frame->z4c_tile_down; i != 0u && E2(i - 1u) >= left; --i) {
            if ((i - 1u) < 32u && *mm2_spawn_gate_0140(frame, (uint8_t)(i - 1u)) != 0u) {
                mm2_sec_obj_zone_init_ld7cc(frame, nmi, (uint8_t)(i - 1u), zb, cbs);
            }
            frame->z4c_tile_down = (uint8_t)(i - 1u);
        }
        for (i = frame->z4d_tile_up; i != 0u && E2(i - 1u) >= right; --i) { }
        frame->z4d_tile_up = i;
    }
#undef E1
#undef E2
}

/* ── LD658 ($D658, fixed bank): room tile-boundary streaming update ───────────
 * Switches to zone bank (z2a & 7), computes one-pixel-back 16-bit scroll ref,
 * then sweeps the four boundary tile counters:
 *   z48 (right) / z49 (left): horizontal boundaries via $B5FF/$B6FF tables
 *   z4c (down)  / z4d (up):   vertical boundaries via $B9FF/$BA3F tables
 *
 * Left-facing (z42 bit6 clear):
 *   z48 loop: emit tiles (mm2_sec_obj_type_init_ld753) while scroll ≥ boundary;
 *             decrement z48 each iteration.
 *   z49 loop: scan-only (no emit); decrement Y until scroll < boundary;
 *             store result back to z49.
 *   z4c loop: emit tiles (mm2_sec_obj_zone_init_ld7cc) gated by
 *             obj_respawn_tgt_0140[z4c-1]; decrement z4c.
 *   z4d loop: scan-only; store result back to z4d.
 *
 * Right-facing (z42 bit6 set):
 *   z49 loop: emit tiles via mm2_sec_obj_type_init_ld753; increment z49.
 *   z48 loop: scan-only; increment Y until scroll < boundary; store to z48.
 *   z4D loop: emit tiles via mm2_sec_obj_zone_init_ld7cc gated by
 *             obj_respawn_tgt_0140[z4D]; increment z4D.
 *   z4c loop: scan-only; store to z4c.
 *
 * zone_bank_16k: 16KB PRG bank window for the current zone (z2a & 7).
 * --------------------------------------------------------------------------*/
void mm2_scroll_update_ld658(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs,
                              const uint8_t *zone_bank_16k, size_t zone_bank_len)
{
    uint8_t x_lo, x_lo_m1, x_hi, x_hi_prev;
    uint8_t i;
    uint8_t gate;

    if (frame == NULL || zone_bank_16k == NULL || zone_bank_len < 0x4000u) {
        return;
    }
    if (frame->port_wide_spawn != 0u) {
        mm2_scroll_update_wide(frame, nmi, cbs, zone_bank_16k);
        return;
    }

    /* clc; lda z1f; sta $0A; adc #$FF; sta $08
     * lda z20; sta $0B; adc #$00; sta $09 */
    x_lo      = frame->z1f_scroll_x_lo;
    x_lo_m1   = (uint8_t)(x_lo + 0xFFu);                    /* $08 = z1f - 1 (wrap) */
    x_hi      = frame->z20_scroll_x_hi;                      /* $0B */
    x_hi_prev = (uint8_t)(x_hi + (x_lo != 0u ? 1u : 0u));   /* $09 = z20 + carry */

    if (frame->z42_facing_latch & 0x40u) {
        /* ── Right-facing path (LD6E8) ──────────────────────────────────── */

        /* z49 emit loop: while scroll_prev >= zone[$B600+z49], emit tile.
         * LD6E8: ldy $49; cmp $09 vs $B600,y; lda L0008 vs $B700,y;
         *        jsr LD753 (type=Y=z49); inc $49; bne loop */
        i = frame->z49_tile_left;
        while (i != 0xFFu) {
            uint8_t bhi = zone_bank_16k[0x3600u + i];
            uint8_t blo = zone_bank_16k[0x3700u + i];
            if (x_hi_prev < bhi) { break; }
            if (x_hi_prev == bhi && x_lo_m1 < blo) { break; }
            mm2_sec_obj_type_init_ld753(frame, i, zone_bank_16k);
            i++;
        }
        frame->z49_tile_left = i;

        /* z48 scan loop: scan right until scroll < zone[$B600+z48].
         * LD701: ldy $48; loop: cmp $0B vs $B600,y; lda $0A vs $B700,y;
         *        iny; bne loop; sty $48 */
        i = frame->z48_tile_right;
        while (i != 0xFFu) {
            uint8_t bhi = zone_bank_16k[0x3600u + i];
            uint8_t blo = zone_bank_16k[0x3700u + i];
            if (x_hi < bhi) { break; }
            if (x_hi == bhi && x_lo < blo) { break; }
            i++;
        }
        frame->z48_tile_right = i;

        /* z4D emit loop (LD718): while scroll_prev >= zone[$BA00+z4D],
         *   check obj_respawn_tgt_0140[z4D]; if non-zero call LD7CC(type=z4D).
         *   inc $4D; bne loop */
        i = frame->z4d_tile_up;
        while (i != 0xFFu) {
            uint8_t bhi = zone_bank_16k[0x3A00u + i];
            uint8_t blo = zone_bank_16k[0x3A40u + i];
            if (x_hi_prev < bhi) { break; }
            if (x_hi_prev == bhi && x_lo_m1 < blo) { break; }
            /* lda $0140,y where y=i — full 32-byte gate table (ids 0..31). */
            gate = (i < 32u) ? *mm2_spawn_gate_0140(frame, i) : 0u;
            if (gate != 0u) {
                mm2_sec_obj_zone_init_ld7cc(frame, nmi, i, zone_bank_16k, cbs);
            }
            i++;
        }
        frame->z4d_tile_up = i;

        /* z4c scan loop (LD736): scan right until scroll < zone[$BA00+z4c].
         * iny; bne loop; sty $4C */
        i = frame->z4c_tile_down;
        while (i != 0xFFu) {
            uint8_t bhi = zone_bank_16k[0x3A00u + i];
            uint8_t blo = zone_bank_16k[0x3A40u + i];
            if (x_hi < bhi) { break; }
            if (x_hi == bhi && x_lo < blo) { break; }
            i++;
        }
        frame->z4c_tile_down = i;

    } else {
        /* ── Left-facing path (LD676) ────────────────────────────────────── */

        /* z48 emit loop: while z48 > 0 and scroll >= zone[$B5FF+z48], emit.
         * LD676: ldy $48; beq LD692; lda $B5FF,y; cmp $0B; bcc skip;
         *        bne LD68A; lda $B6FF,y; cmp $0A; bcc skip;
         * LD68A: dey; jsr LD753; dec $48; bne LD676 */
        i = frame->z48_tile_right;
        while (i != 0u) {
            uint8_t bhi = zone_bank_16k[0x35FFu + i];
            uint8_t blo = zone_bank_16k[0x36FFu + i];
            if (bhi < x_hi) { break; }
            if (bhi == x_hi && blo < x_lo) { break; }
            mm2_sec_obj_type_init_ld753(frame, (uint8_t)(i - 1u), zone_bank_16k);
            i--;
            frame->z48_tile_right = i;
        }

        /* z49 scan loop: scan left until scroll_prev < zone[$B5FF+z49].
         * LD692: ldy $49; beq LD6A9; LD696: lda $B5FF,y; cmp $09; bcc stop;
         *        bne LD6A6; lda $B6FF,y; cmp L0008; bcc stop;
         * LD6A6: dey; bne LD696; LD6A9: sty $49 */
        i = frame->z49_tile_left;
        while (i != 0u) {
            uint8_t bhi = zone_bank_16k[0x35FFu + i];
            uint8_t blo = zone_bank_16k[0x36FFu + i];
            if (bhi < x_hi_prev) { break; }
            if (bhi == x_hi_prev && blo < x_lo_m1) { break; }
            i--;
        }
        frame->z49_tile_left = i;

        /* z4c emit loop (LD6AB): while z4c > 0 and scroll >= zone[$B9FF+z4c],
         *   check obj_respawn_tgt_0140[z4c-1]; if non-zero call LD7CC(type=z4c-1).
         *   LD6BF: lda $013F,y; beq LD6C8; dey; jsr LD7CC; LD6C8: dec $4C */
        i = frame->z4c_tile_down;
        while (i != 0u) {
            uint8_t bhi = zone_bank_16k[0x39FFu + i];
            uint8_t blo = zone_bank_16k[0x3A3Fu + i];
            if (bhi < x_hi) { break; }
            if (bhi == x_hi && blo < x_lo) { break; }
            /* lda $013F,y where y=i: $013F + i.
             * i >= 1 → $013F + i = $0140 + (i-1) → gate id (i-1), full 0..31 table */
            gate = (i >= 1u && (i - 1u) < 32u) ? *mm2_spawn_gate_0140(frame, (uint8_t)(i - 1u)) : 0u;
            if (gate != 0u) {
                mm2_sec_obj_zone_init_ld7cc(frame, nmi, (uint8_t)(i - 1u),
                                            zone_bank_16k, cbs);
            }
            i--;
            frame->z4c_tile_down = i;
        }

        /* z4d scan loop (LD6CC): scan left until scroll_prev < zone[$B9FF+z4d].
         * LD6D0: lda $B9FF,y; cmp $09; bcc stop; bne LD6E0; lda $BA3F,y; cmp L0008; bcc stop;
         * LD6E0: dey; bne LD6D0; LD6E3: sty $4D */
        i = frame->z4d_tile_up;
        while (i != 0u) {
            uint8_t bhi = zone_bank_16k[0x39FFu + i];
            uint8_t blo = zone_bank_16k[0x3A3Fu + i];
            if (bhi < x_hi_prev) { break; }
            if (bhi == x_hi_prev && blo < x_lo_m1) { break; }
            i--;
        }
        frame->z4d_tile_up = i;
    }
    /* LD74D: lda #$0E; jsr Home_Bankswitch; rts — bank restore modeled by caller */
}

/* ---------------------------------------------------------------------------
 * ROM tables for LC3A8 multi-slot object initialisation (fixed bank $C3EB..)
 * ---------------------------------------------------------------------------*/
/* 12 B, from the player's assets (MM2_ETBL_LC3A8_XVEL_LO_C3EB); bound in fl_bind_tables. */
static const uint8_t *k_lc3a8_xvel_lo_c3eb;
/* 12 B, from the player's assets (MM2_ETBL_LC3A8_XVEL_HI_C3F7); bound in fl_bind_tables. */
static const uint8_t *k_lc3a8_xvel_hi_c3f7;
/* 12 B, from the player's assets (MM2_ETBL_LC3A8_YVEL_LO_C403); bound in fl_bind_tables. */
static const uint8_t *k_lc3a8_yvel_lo_c403;
/* 12 B, from the player's assets (MM2_ETBL_LC3A8_YVEL_HI_C40F); bound in fl_bind_tables. */
static const uint8_t *k_lc3a8_yvel_hi_c40f;
/* 12 B, from the player's assets (MM2_ETBL_LC3A8_FLAGS_C41B); bound in fl_bind_tables. */
static const uint8_t *k_lc3a8_flags_c41b;

/* ---------------------------------------------------------------------------
 * LC3A8 ($C3A8, fixed): multi-slot object initialisation.
 *
 * ROM: ldy $0B (z0b = count of slots to init)
 *      Loop (X = x_slot downward, Y = y_idx downward):
 *        lda #$80; ora $C41B,y → sta $0420,x  -- flags: $80 | k_flags[y]
 *        lda $0B   → sta $0400,x              -- type = z0b
 *        lda $09   → sta $0440,x              -- X page = z09
 *        lda $08   → sta $0460,x              -- X hi = z08
 *        lda $0A   → sta $04A0,x              -- Y hi = z0a
 *        lda $C3EB,y → sta $0620,x            -- xvel_lo from table
 *        lda $C3F7,y → sta $0600,x            -- xvel_hi from table
 *        lda $C403,y → sta $0660,x            -- yvel_lo from table
 *        lda $C40F,y → sta $0640,x            -- yvel_hi from table
 *        lda #$00 → sta $0680,x / $06A0,x     -- clear draw/anim
 *        dex; dey; bpl (loop)
 *
 * z0b_type:  value in ZP $0B — used as obj_type_0400 for all spawned slots.
 * z08_x_hi:  value in ZP $08 — obj_x_hi_0460 for all slots.
 * z09_x_pg:  value in ZP $09 — obj_x_page_0440 for all slots.
 * z0a_y_hi:  value in ZP $0A — obj_y_hi_04a0 for all slots.
 * ---------------------------------------------------------------------------*/
void mm2_multi_slot_init_lc3a8(MM2FrameState *frame,
                                uint8_t x_slot, uint8_t y_z0b,
                                uint8_t z08_x_hi, uint8_t z09_x_pg,
                                uint8_t z0a_y_hi, uint8_t z0b_type)
{
    int8_t  y = (int8_t)y_z0b;
    uint8_t x = x_slot;

    /* loop: initialise each slot in descending order.
     *
     * The ROM object block is one contiguous $0400-$06FF region that
     * interleaves two 16-slot object sets at stride $20: X=0..15 select
     * set A ($0400/$0420/$0440/...), X=16..31 select set B whose bytes live
     * $10 higher ($0410/$0430/$0450/...).  The C lift split each ROM address
     * into its own [16] set-A field plus a separate set-B field, so a slot
     * index >=16 must be routed to the set-B array at index (x-16); writing
     * set-A[x] with x>=16 would run past the [16] array and clobber the
     * adjacent struct field (e.g. slot 0 of the next object array). The
     * boss-explosion caller (LC3A8 via L9FD3) passes x_slot=$1B, so all 12
     * debris slots land in set B. obj_draw_0680/obj_anim_06a0 are already
     * sized [32] and stay indexed by x. Bug C option-A remap (LC3A8). */
    do {
        uint8_t yu = (uint8_t)y;
        if (x < 16u) {
            frame->obj_flags_0420[x]   = (uint8_t)(0x80u | k_lc3a8_flags_c41b[yu]);
            frame->obj_type_0400[x]    = z0b_type;
            frame->obj_x_page_0440[x]  = z09_x_pg;
            frame->obj_x_hi_0460[x]    = z08_x_hi;
            frame->obj_y_hi_04a0[x]    = z0a_y_hi;
            frame->obj_xvel_lo_0620[x] = k_lc3a8_xvel_lo_c3eb[yu];
            frame->obj_xvel_hi_0600[x] = k_lc3a8_xvel_hi_c3f7[yu];
            frame->obj_yvel_lo_0660[x] = k_lc3a8_yvel_lo_c403[yu];
            frame->obj_yvel_hi_0640[x] = k_lc3a8_yvel_hi_c40f[yu];
        } else {
            uint8_t s = (uint8_t)(x - 16u);   /* set-B index (X=16..31) */
            /* $0420,x → $0430 (obj_hp_0430) : set-B active/flags byte */
            frame->obj_hp_0430[s]          = (uint8_t)(0x80u | k_lc3a8_flags_c41b[yu]);
            frame->obj_2_type_0410[s]      = z0b_type;      /* $0400 → $0410 */
            frame->obj_2_x_page_0450[s]    = z09_x_pg;      /* $0440 → $0450 */
            frame->obj_2_x_hi_0470[s]      = z08_x_hi;      /* $0460 → $0470 */
            frame->obj_2_y_hi_04b0[s]      = z0a_y_hi;      /* $04A0 → $04B0 */
            /* set-B velocities alias the hitbox-descriptor region:
             * $0620→$0630, $0600→$0610, $0660→$0670, $0640→$0650 */
            frame->obj_hitbox_x_ref_0630[s] = k_lc3a8_xvel_lo_c3eb[yu];
            frame->obj_hitbox_mask_0610[s]  = k_lc3a8_xvel_hi_c3f7[yu];
            frame->obj_hitbox_y_cmp_0670[s] = k_lc3a8_yvel_lo_c403[yu];
            frame->obj_hitbox_x_cmp_0650[s] = k_lc3a8_yvel_hi_c40f[yu];
        }
        frame->obj_draw_0680[x]     = 0u;
        frame->obj_anim_06a0[x]     = 0u;
        x = (uint8_t)(x - 1u);
        y--;
    } while (y >= 0);
}

/* ---------------------------------------------------------------------------
 * LC5F1 ($C5F1, fixed): sprite-data emit with stream-pointer advance.
 *
 * ROM: pha
 *      lda $05A7 → sta $09   (obj_hi copy into ZP $09)
 *      lda $05A9 → sta $08   (obj_lo copy into ZP $08)
 *      pla                   (restore A = y_slot)
 *      jsr $C70C             (mm2_copy32_to_03b8_lc70c: copy 32 bytes from
 *                             ($08/$09) to nmi_ld1df_stream_03b8, set z47=$20)
 *      clc; lda $03B7; adc #$20; sta $03B7  -- nmi_ld1df_addr_03b7 += $20
 *      lda $03B6; adc #$00; sta $03B6       -- carry propagate
 *      clc; lda $05A9; adc #$20; sta $05A9  -- z05a9 += $20
 *      lda $05A7; adc #$00; sta $05A7       -- carry propagate
 *      lda #$0B; jsr $C000                  -- bankswitch to bank $0B
 *      rts
 * ---------------------------------------------------------------------------*/
void mm2_sprite_emit_lc5f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io, uint8_t y_slot,
                             uint8_t z0b_bank)
{
    uint8_t carry;
    const uint8_t *src;

    (void)frame;

    /* lda $05A7 → sta $09; lda $05A9 → sta $08 (setup indirect ptr) */
    src = (const uint8_t *)((uintptr_t)nmi->z05a9_obj_lo |
                            ((uintptr_t)nmi->z05a7_obj_hi << 8u));

    /* jsr $C70C: copy 32 bytes from src into nmi_ld1df_stream_03b8 */
    mm2_copy32_to_03b8_lc70c(nmi->nmi_ld1df_stream_03b8, src,
                              &nmi->z47_stream_upload_count);
    (void)y_slot; /* y_slot passed to LC70C as the "A" register at call site */

    /* clc; adc #$20 to nmi_ld1df_addr_03b7:03b6 (16-bit ptr += $20) */
    carry = (nmi->nmi_ld1df_addr_03b6 + 0x20u > 0xFFu) ? 1u : 0u;
    nmi->nmi_ld1df_addr_03b6 =
        (uint8_t)(nmi->nmi_ld1df_addr_03b6 + 0x20u);
    nmi->nmi_ld1df_addr_03b7 =
        (uint8_t)(nmi->nmi_ld1df_addr_03b7 + carry);

    /* clc; lda $05A9; adc #$20; lda $05A7; adc #$00 (z05a9:z05a7 += $20) */
    carry = (nmi->z05a9_obj_lo + 0x20u > 0xFFu) ? 1u : 0u;
    nmi->z05a9_obj_lo = (uint8_t)(nmi->z05a9_obj_lo + 0x20u);
    nmi->z05a7_obj_hi = (uint8_t)(nmi->z05a7_obj_hi + carry);

    /* lda #$0B; jsr $C000 — bankswitch to z0b_bank */
    if (nmi_io != NULL && nmi_io->bankswitch != NULL) {
        nmi_io->bankswitch(nmi_io->user, z0b_bank);
    }
}

#include "mm2_boss_handlers.inc"


/* add_capped: dst = min(dst + amount, cap). Models the ROM refill loop's net
 * effect (ROM increments one unit every 8 frames while animating; the C model
 * applies the whole delta at once — same final value, no blocking fill loop). */
static void mm2_pickup_add_capped(uint8_t *dst, uint8_t amount, uint8_t cap)
{
    uint16_t v = (uint16_t)(*dst) + (uint16_t)amount;
    *dst = (v >= cap) ? cap : (uint8_t)v;
}

/* L82EC/L8327 ($82EC, bank 0E): the health / weapon-energy gradual fill.
 * ROM: if the target is already full ($1C) it returns immediately; otherwise it
 * sets $AA=7 (which freezes the player + object dispatch), then each frame draws
 * sprites (LCC77) and waits an NMI (LC07F) while adding ONE unit to the target
 * every 8th frame ($1C&7==0) with SFX $28, until the target reaches $1C or the
 * amount is exhausted; then $8361 clears $AA and forces z2c=3.  This is the
 * on-screen "gameplay freezes while the bar refills" behaviour.
 * Without a frame-sync context (unit tests / probes) it collapses to the net
 * capped add + a single SFX so value-only callers still pass. */
static void mm2_pickup_fill_l82ec(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2GameFrameCallbacks *cbs,
                                  uint8_t amount, uint8_t *target)
{
    uint8_t fd;

    if (*target >= 0x1Cu) { return; }        /* $82F4/$8335: already full — no fill, no SFX */

    if (nmi == NULL || cbs == NULL || cbs->nmi_io == NULL) {
        mm2_pickup_add_capped(target, amount, 0x1Cu);
        if (cbs != NULL && cbs->audio_track_push != NULL) {
            cbs->audio_track_push(frame, nmi, 0x28u, cbs->user);
        }
        return;
    }

    nmi->zaa = 0x07u;                        /* $82FB/$833B: freeze */
    fd = amount;                             /* $FD */
    for (;;) {
        if (*target >= 0x1Cu) { break; }                 /* $8301 target full */
        if ((nmi->znmi_frame & 0x07u) == 0u) {           /* $8308 every 8th frame */
            if (fd == 0u) { break; }                      /* $830E dec $FD; bmi */
            fd--;
            (*target)++;                                  /* $8312 target++ */
            if (cbs->audio_track_push != NULL) {
                cbs->audio_track_push(frame, nmi, 0x28u, cbs->user); /* $8315 */
            }
        }
        mm2_sprite_draw_lcc77(frame, nmi, cbs->nmi_io, cbs); /* $831A LCC77 */
        mm2_frame_sync_lc0ab(nmi, cbs->nmi_io);              /* $831D LC07F */
    }
    nmi->zaa = 0u;                           /* $8361 cleanup */
    frame->z2c_stage_clear = 3u;
    mm2_stage_anim_tick_ld3a8(frame);
}

/* ---------------------------------------------------------------------------
 * L82D5 ($82D5, bank 0E): item-pickup effect dispatcher.
 * Consumed at the top of the zone game loops (L8171/L8226): when a special
 * object (type $76-$7B) is touched, LE55A latches its type into $AD; the next
 * loop iteration reads $AD and applies the effect, then clears $AD.
 *
 * ROM: sec; lda $AD; sbc #$76; tay; lda #0; sta $AD; jmp (L84DC,y).
 * Jump table L84DC/L84E5 → 6 pickup handlers (index = type - $76):
 *   $76 $82EC big health  (+$0A, cap $1C)   -- player HP  $06C0
 *   $77 $82F0 small health (+$02, cap $1C)
 *   $78 $8327 big weapon energy  (+$0A, cap $1C, only if a sub-weapon equipped)
 *   $79 $832B small weapon energy (+$02, cap $1C)   -- $9B,x  (x = $A9)
 *   $7A $836F E-tank  ($A7 += 1, cap 4)
 *   $7B $837D 1-up    ($A8 += 1, cap $63)
 *   ($7C $838B = weapon-get/teleport scene: bankswitched blocking sequence,
 *    not an enemy/item drop — handled by the boss/teleport flow, not here.)
 *
 * The ROM handlers gradually fill HP/energy inside a render+sync loop; the C
 * model applies the net effect immediately (see mm2_pickup_add_capped).
 * NOTE: $A7/$A8 are the E-tank / life counters (the struct fields za7_ending /
 * za8_boss_ctr are the same ZP bytes, historically misnamed).
 *
 * SFX: the ROM health/energy handlers play track $28 (LC051) once per refilled
 * unit inside the fill loop; the E-tank ($836F) and 1-up ($837D) handlers play
 * track $42 once. The collapsed C model pushes the corresponding SFX once per
 * pickup via cbs->audio_track_push (no-op when no audio callback is wired).
 * ---------------------------------------------------------------------------*/

/* L83DF (bank 0E): shared warp fade used by both the L838B refight warp-in and
 * the L8423 return warp-out.  Fades the current room (player_state $0B) and
 * spins until the teleport sprite anim finishes ($06A0 == 3). */
static void mm2_warp_fade_l83df(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *io,
                                const MM2GameFrameCallbacks *cbs)
{
    int guard;

    mm2_track_queue_push_lc051(frame, 0x30u);          /* lda #$30; jsr LC051 */
    frame->z2c_stage_clear = 0x0Bu;                    /* lda #$0B; sta $2C */
    mm2_stage_anim_tick_ld3a8(frame);                  /* jsr LD3A8 */
    mm2_object_init_l9220(frame);                      /* jsr L9220 */
    for (guard = 0; frame->obj_anim_06a0[0] != 0x03u && guard < 240; guard++) {
        mm2_sprite_draw_lcc77(frame, nmi, io, cbs);    /* jsr LCC77 */
        mm2_frame_sync_lc07f(nmi, io, 0x0Eu);          /* jsr LC07F */
    }
    frame->obj_flags_0420[0] = 0u;                     /* lda #$00; sta $0420 */
    mm2_sprite_draw_lcc77(frame, nmi, io, cbs);        /* jsr LCC77 */
}

/* L8481 (bank 0E): boss-gauntlet BG-palette-2 override.
 *   ldy #$02 / loop: lda $849A,x / sta $035F,y / sta $037F,y / sta $038F,y
 *                    sta $039F,y / sta $03AF,y / dex / dey / bpl
 * $035F..$0361 are BG palette 2 entries 1..3 of the LIVE palette; $037F/$038F/
 * $039F/$03AF are index 9 of the four LC427 animation frames.  Callers:
 *   $83AD  X=$05, or X=$02 when the warp door ($BA) is 4
 *   $845B  X=$08
 * giving `0F 19 09 0A`, `0F 21 11 01` and `0F 19 09 21` respectively. */
static void mm2_refight_pal_l8481(MM2ResetNmiState *nmi, uint8_t x)
{
    static const uint8_t k_l849a[9] = {
        0x21u, 0x11u, 0x01u, 0x19u, 0x09u, 0x0Au, 0x19u, 0x09u, 0x21u
    };
    int y;

    if (nmi == NULL) { return; }
    for (y = 2; y >= 0; y--, x--) {
        uint8_t v = (x < (uint8_t)sizeof(k_l849a)) ? k_l849a[x] : 0u;
        uint8_t i = (uint8_t)(9u + (uint8_t)y);
        nmi->pal_out_0356[i]         = v;   /* $035F,y */
        nmi->nmi_palette_stream[i]   = v;   /* keep the upload alias in sync */
        nmi->pal_table_0376[i]         = v; /* $037F,y (LC427 frame 0) */
        nmi->pal_table_0376[16u + i]   = v; /* $038F,y (frame 1) */
        nmi->pal_table_0376[32u + i]   = v; /* $039F,y (frame 2) */
        nmi->pal_table_0376[48u + i]   = v; /* $03AF,y (frame 3) */
    }
}

/* L8416 (bank 0E): the arena/room stream shared by both gauntlet warps.
 *   loop: jsr LCB0C / jsr LC07F / lda $FD / cmp #$60 / bne loop
 * LCB0C bumps $FD by 2 per call and streams one 32-byte CHR block plus the
 * zone's sprite palettes 2/3 (LCB64) out of bank ($2A & 7) -- which is why $2A
 * must already point at the refight boss when this runs.  `hold` is the number
 * of LC07F frames the caller has measured against the ROM; LCB0C self-limits
 * (it returns without touching $FD once $FD >= $60) so a longer hold is safe. */
static void mm2_gauntlet_stream_l8416(MM2FrameState *frame,
                                      MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *io,
                                      const MM2GameFrameCallbacks *cbs,
                                      unsigned int hold)
{
    unsigned int n;

    for (n = 0u; n < hold; ++n) {
        mm2_stream_step_lcb0c(
            &frame->obj_00f0[0x0Du],            /* $FD */
            /* The ROM's own bank for this Robot Master zone, deliberately NOT
             * mm2_zone_data_bank(): this streams an MM2 boss's refight CHR, so
             * it must read MM2's data even when the zone is standing in for an
             * MM1 stage (docs/MM1_PORT_PLAN.md M3).  Identical in the stock
             * game, where the two agree. */
            (uint8_t)(frame->z2a_zone & 0x07u),
            frame->obj_00f0[0x0Eu],              /* $FE */
            NULL, 0u,                            /* zone window: use read_byte */
            NULL, 0u,
            cbs ? cbs->chr_read_byte : NULL,
            cbs ? cbs->chr_read_user : NULL,
            &nmi->nmi_ld1df_addr_03b6,
            &nmi->nmi_ld1df_addr_03b7,
            nmi->nmi_ld1df_stream_03b8,
            &nmi->z47_stream_upload_count,
            NULL,
            &nmi->nmi_palette_stream[25],        /* $036F (SP2) */
            &nmi->nmi_palette_stream[26],        /* $0370 */
            &nmi->nmi_palette_stream[27],        /* $0371 */
            &nmi->nmi_palette_stream[29],        /* $0373 (SP3) */
            &nmi->nmi_palette_stream[30],        /* $0374 */
            &nmi->nmi_palette_stream[31]);       /* $0375 */
        mm2_lcb64_pal_sync(frame, nmi);
        mm2_frame_sync_lc07f(nmi, io, 0x0Eu);    /* jsr LC07F */
    }
}

/* $83D7: per-boss sprite-set row, the value L838B writes to $FE before L8416
 * streams the arena (LCB64 reads it to pick which sprite-palette pair to load).
 * Hoisted to file scope so the gauntlet's own arena runner shares the ROM's
 * table rather than carrying a second copy that could drift. */
static const uint8_t k_l83d7[8] = {
    0x06u, 0x04u, 0x0Du, 0x07u, 0x11u, 0x09u, 0x04u, 0x10u
};

/* L838B (bank 0E): boss-gauntlet refight warp (pickup type $7C).  The player
 * stepped on door $BA; fade the gauntlet out, load that boss's one-screen
 * arena, and run its intro.  The CHR/nametable/palette streams are display-only
 * (host-rendered), so the two transition phases reproduce only the gated
 * per-frame state (player_state $0B, zone, frozen player) and the ROM frame
 * counts: the fade spins until the teleport sprite anim completes ($06A0==3),
 * the arena stream holds 48 frames (LCB0C steps $FD by 2 up to $60). */
static void mm2_refight_warp_l838b(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                   const MM2GameFrameCallbacks *cbs)
{
    const MM2ResetNmiIO *io = (cbs != NULL) ? cbs->nmi_io : NULL;
    uint8_t door = frame->zba_warp_door;

    /* Boss Gauntlet: every hub door leads to the boss the gauntlet chose.
     * See MM2FrameState.ga_boss_override for why the substitution is here. */
    if (frame->ga_boss_override != 0u) {
        door = frame->ga_boss_override;
    }

    if (door == 0u) { return; }

    if (getenv("MM2_ARENA_PROBE")) {
        fprintf(stderr, "ARENA door=%u pre: z2a=%02X z20=%02X z1f=%02X z38=%02X "
                        "z14=%02X z15=%02X p0440=%02X\n",
                door, frame->z2a_zone, frame->z20_scroll_x_hi,
                frame->z1f_scroll_x_lo, frame->z38_stage_variant,
                frame->z14_arena_left_bound, frame->z15_arena_right_bound,
                frame->obj_x_page_0440[0]);
    }
    mm2_warp_fade_l83df(frame, nmi, io, cbs);          /* jsr L83DF */

    /* $8392/$8416: stream the refight arena (zone $BA-1) — 48 held frames. */
    {
        frame->obj_00f0[0x0Du] = 0u;                    /* lda #$00; sta $FD */
        frame->obj_00f0[0x0Eu] = k_l83d7[(uint8_t)((door - 1u) & 0x07u)];
        frame->z2a_zone = (uint8_t)(door - 1u);         /* dex; stx $2A */
        mm2_gauntlet_stream_l8416(frame, nmi, io, cbs, 48u);
    }

    /* $83A3-$83AD: ldx #$05 (#$02 for door 4); jsr L8481 — BG palette 2. */
    mm2_refight_pal_l8481(nmi, (uint8_t)((door == 4u) ? 0x02u : 0x05u));

    /* $839F..$83C5: settle into the gauntlet zone one screen right and place the
     * player at the arena entry. */
    frame->z2a_zone = 0x0Cu;                            /* lda #$0C; sta $2A */
    frame->z20_scroll_x_hi++;                           /* inc $20 */
    frame->obj_x_page_0440[0]++;                        /* inc $0440 */
    frame->z38_stage_variant++;                         /* inc $38 */
    frame->z14_arena_left_bound++;                      /* inc $14 */
    frame->z15_arena_right_bound++;                     /* inc $15 */
    frame->obj_x_hi_0460[0] = 0x20u;                    /* lda #$20; sta $0460 */
    frame->obj_y_hi_04a0[0] = 0xB4u;                    /* lda #$B4; sta $04A0 */
    /* $8407 */
    frame->obj_flags_0420[0] = 0xC0u;                   /* lda #$C0; sta $0420 */
    frame->z36_seq_ctr = 0u;                            /* sta $36 */
    frame->z2c_stage_clear = 0u;                        /* sta $2C */
    mm2_stage_anim_tick_ld3a8(frame);                   /* jsr LD3A8 */
    mm2_track_queue_push_lc051(frame, 0x0Bu);           /* lda #$0B; jsr LC051 */

    /* $83CD: select and run the refight boss ($B3 = door-1) intro loop. */
    frame->zb3_stage_type = (uint8_t)(door - 1u);       /* lda $BA; sta $B3; dec $B3 */
    frame->zba_warp_door = 0u;
    mm2_boss_loop_lc80c(frame, nmi, io, cbs);           /* jsr LC80C */
}


/* ── Boss Gauntlet: enter a refight arena directly ──────────────────────────
 * PORT FUNCTION, not a lift.  The ROM only ever reaches L838B by stepping on a
 * teleporter door inside the Wily-5 hub, so the warp shifts scroll RELATIVE to
 * wherever the player was (`inc $20` and friends).  The gauntlet needs to enter
 * an arena on demand, so this establishes the exact pre-state the ROM's own
 * rush is in when it calls L838B, then calls it.
 *
 * Those values are MEASURED, not guessed: probing the eight L838B calls on the
 * wilyStages tape shows every one of them entering with
 *   $2A=0C  $20=18  $1F=00  $38=12  $14=18  $15=18  $0440=18
 * i.e. the hub is page $18 and the arena is the single page $19 -- ONE arena
 * page shared by all eight bosses, with each boss's appearance coming entirely
 * from L8416's per-boss CHR and sprite-palette stream.  That is why "use the
 * boss's actual tiles and palette" needs no new room for a Robot Master.
 *
 * REQUIRES zone $0C's level data to be loaded (the arena nametable comes from
 * the Wily-5 map, not from the warp), which is why the gauntlet enters zone
 * $0C rather than synthesising a room.
 *
 * Blocks until the fight ends, exactly as the ROM's nested loops do.
 * boss_idx is 0..7; anything else is ignored. */
/* ---------------------------------------------------------------------------
 * mm2_gauntlet_spawn_entry_items — pickups a room STARTS with.
 *
 * Boobeam Trap is the reason this exists: it has more wall targets than a full
 * Crash Bomber bar has shots once any are wasted, and its room carries no
 * refill, so an endless mode that drops the player in there with one bar hands
 * out an unwinnable fight.  mm2_gauntlet_room_energy_drops names the rule.
 *
 * Spawned from the boss loop rather than at entry: the room load clears the
 * object table, so anything placed before it is gone by the first frame.  They
 * are placed across the floor away from the arena entry ($1C in Boobeam's room)
 * and left at obj_size_04f0 == 0, which is what keeps LBCA9's landed branch
 * from running a despawn countdown -- these have to survive the whole fight,
 * unlike a defeat drop.
 * ---------------------------------------------------------------------------*/
/* ---------------------------------------------------------------------------
 * mm2_gauntlet_emit_room_objects — put the arena's OWN level objects in it.
 *
 * Entering a boss room by teleport skips the approach the ROM scrolls through,
 * and that approach is what normally does two things: it emits each room's
 * objects as their boundary is crossed, and it culls the previous rooms'
 * enemies off-screen so slots come free.  A teleport does neither, so the pool
 * arrives full of the approach's enemies ($4F/$4E/$22/$21 in Wily 4) and the
 * arena's own objects never get a slot -- LDA43 returns $FF, LD7CC gives up
 * WITHOUT registering in $0130, and LD658 advances the cursor anyway.  That is
 * why the cursors match the ROM exactly while the objects do not, and why
 * Boobeam's room came up without the $68/$57 that are its Crash walls.
 *
 * So: free the pool, then emit the index range the room owns ([z4c, z4d), the
 * vertical boundary cursors LD658 keeps) directly through the ROM's own
 * emitter.  No scrolling, nothing for the player to see -- the room simply has
 * its contents by the first frame.
 * ---------------------------------------------------------------------------*/
void mm2_gauntlet_emit_room_objects(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const uint8_t *zone_bank_16k,
                                    size_t zone_bank_len,
                                    const MM2GameFrameCallbacks *cbs)
{
    uint8_t lo, hi, i, s;
    const char *elo, *ehi;

    if (frame == NULL || nmi == NULL || zone_bank_16k == NULL) { return; }
    if (zone_bank_len < 0x3B00u) { return; }
    if (frame->ga_emit_room_objects == 0u) { return; }
    frame->ga_emit_room_objects = 0u;
    /* An empty range means the room places nothing of its own -- every Wily
     * arena but Boobeam's.  Leave those exactly as they are rather than
     * clearing a pool that is doing no harm. */
    if (frame->ga_emit_hi <= frame->ga_emit_lo) { return; }

    /* Drop the approach's enemies.  $0130 has to go too: LD7CC treats a
     * matching entry as "already registered" and refuses to emit. */
    for (s = 0u; s < 16u; s++) {
        frame->obj_2_type_0410[s] = 0u;
        frame->obj_hp_0430[s]     = 0u;
        frame->obj_0130[s]        = 0u;
        frame->obj_0100[s]        = 0u;   /* LD753's dedupe register */
    }

    lo = frame->ga_emit_lo;
    hi = frame->ga_emit_hi;
    /* MM2_GA_EMIT_LO/_HI: override the range while measuring it. */
    elo = getenv("MM2_GA_EMIT_LO");
    ehi = getenv("MM2_GA_EMIT_HI");
    if (elo != NULL && elo[0] != '\0') { lo = (uint8_t)strtoul(elo, NULL, 16); }
    if (ehi != NULL && ehi[0] != '\0') { hi = (uint8_t)strtoul(ehi, NULL, 16); }

    for (i = lo; i < hi; i++) {
        mm2_sec_obj_zone_init_ld7cc(frame, nmi, i, zone_bank_16k, cbs);
    }

    /* No horizontal pass (LD753, $B600-$B900).  Measured: sweeping it over
     * $20..$40 emits only the approach's enemies ($4F/$4E/$12/$21/$34) -- the
     * arena's own contents are all in the vertical list. */

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: emitted room objects $%02X..$%02X ->", lo, hi);
        for (s = 0u; s < 16u; s++) {
            if (frame->obj_2_type_0410[s] != 0u) {
                fprintf(stderr, " $%02X", frame->obj_2_type_0410[s]);
            }
        }
        fprintf(stderr, "\n");
    }
}

static unsigned mm2_ga_trace_limit(void)
{
    static long cached = -1;
    if (cached < 0) {
        const char *v = getenv("MM2_GA_TRACE_FRAMES");
        cached = (v != NULL && v[0] != '\0') ? strtol(v, NULL, 10) : 240L;
        if (cached < 1L) { cached = 240L; }
    }
    return (unsigned)cached;
}

/* ---------------------------------------------------------------------------
 * mm2_gauntlet_custom_intro — the Mecha Dragon's arena, this mode's way.
 *
 * The ROM's dragon is a CHASE: moving blocks, forced scroll, and a bar that
 * only fills once the player reaches the stationary set at the end.  Dropping
 * a player straight into the middle of that choreography does not work, and
 * several rounds of trying to bend it -- skipping the chase state, moving the
 * entry, scoping the object set by page -- each fixed one symptom and exposed
 * another.  So this arena gets its own intro, shaped like Guts Tank's: the
 * dragon drives in from off-screen left, the bar fills, the fight begins.
 *
 * Three things are enforced every frame, because the ROM's own states keep
 * trying to do otherwise:
 *
 *   * exactly THREE blocks, at fixed X.  The room streams six ($63 x5 plus a
 *     $64) and they travel -- that is the moving-block set, and the $64 sitting
 *     at X $FF is a boss gate the player walks into at the screen edge.  The
 *     extras are retired and the three survivors are pinned, which is both
 *     "three blocks we can jump on" and the end of the doubling.
 *   * the dragon's X, driven left to right during the approach.
 *   * the bar held at zero until it arrives, so the fill reads as the fight
 *     starting rather than as something that happened during a chase.
 *
 * Pinning rather than re-creating is deliberate: these are the ROM's own block
 * objects, already standable by whatever mechanism L8CF4 uses, so freezing
 * their X keeps that property without having to reproduce it.
 * ---------------------------------------------------------------------------*/
#define MM2_GA_DRAGON_TARGET_X  0x60u

/* The positional half of the dragon's intro: camera, blocks, strays.  Run
 * TWICE per frame -- once before the frame's work and once after the object
 * step, just before the sprite draw -- because LD658 both re-advances the
 * scroll and EMITS new blocks partway through the frame.  Pinning only at the
 * start left surplus blocks flying across the screen, drawn before anything
 * retired them. */
/* MM2_GA_DRAGONLOG=<file>: one line a frame in the dragon's arena, plus a line
 * for every music track pushed while it is active.
 *
 * Aimed at the one thing no harness here reproduces: after a while in play, a
 * timer expires, the boss music starts, and the dragon over-advances until it
 * wraps.  Neither an idle tape, a run-left tape, nor 30000 frames of paced
 * movement gets there -- the dragon's own 5/6 fly loop stays between $58 and
 * $A0 and its page never changes.  So this records what a playtest sees. */
void mm2_ga_dragon_log(const MM2FrameState *frame, const MM2ResetNmiState *nmi,
                       const char *event, unsigned arg)
{
    static FILE   *df;
    static int     opened;
    static long    n;
    static uint8_t s_last_b1 = 0xFFu;
    const char    *dp;

    if (frame == NULL || frame->ga_intro_kind == 0u) { return; }
    dp = getenv("MM2_GA_DRAGONLOG");
    if (dp == NULL || dp[0] == '\0') { return; }
    if (!opened) { opened = 1; df = fopen(dp, "w"); }
    if (df == NULL) { return; }

    if (nmi != NULL) { s_last_b1 = nmi->zb1_stage; }
    if (event != NULL) {
        fprintf(df, "EVENT %-10s arg=%02X  b1=%02X dragx=%02X:%02X px=%02X "
                    "z2c=%02X phase=%u\n",
                event, arg, s_last_b1,
                frame->obj_x_page_0440[1], frame->obj_x_hi_0460[1],
                frame->obj_x_hi_0460[0], frame->z2c_stage_clear,
                frame->ga_intro_phase);
        fflush(df);
        return;
    }
    if ((n++ % 30L) != 0L) { return; }   /* twice a second is plenty */
    fprintf(df, "f%-7ld b1=%02X dragx=%02X:%02X dragv=%02X:%02X px=%02X py=%02X "
                "z2c=%02X cam=%02X:%02X phase=%u b2=%02X\n",
            n, s_last_b1,
            frame->obj_x_page_0440[1], frame->obj_x_hi_0460[1],
            frame->obj_xvel_hi_0600[1], frame->obj_xvel_lo_0620[1],
            frame->obj_x_hi_0460[0], frame->obj_y_hi_04a0[0],
            frame->z2c_stage_clear, frame->z20_scroll_x_hi,
            frame->z1f_scroll_x_lo, frame->ga_intro_phase,
            frame->zb2_step_timer);
    {   /* Every live dragon part, since the pieces wrap independently of the
         * head: type, page:X, and the flag byte that keeps the slot alive. */
        uint8_t s;
        for (s = 0u; s < 16u; s++) {
            uint8_t t = frame->obj_2_type_0410[s];
            if ((frame->obj_hp_0430[s] & 0x80u) == 0u) { continue; }
            fprintf(df, "    seg%-2u t=%02X x=%02X:%02X y=%02X v=%02X:%02X f=%02X\n",
                    s, t, frame->obj_2_x_page_0450[s], frame->obj_2_x_hi_0470[s],
                    frame->obj_2_y_hi_04b0[s],
                    frame->obj_hitbox_mask_0610[s], frame->obj_hitbox_x_ref_0630[s],
                    frame->obj_hp_0430[s]);
        }
        for (s = 0u; s < 16u; s++) {
            if ((frame->obj_flags_0420[s] & 0x80u) == 0u) { continue; }
            fprintf(df, "    pri%-2u t=%02X x=%02X:%02X y=%02X f=%02X\n",
                    s, frame->obj_type_0400[s], frame->obj_x_page_0440[s],
                    frame->obj_x_hi_0460[s], frame->obj_y_hi_04a0[s],
                    frame->obj_flags_0420[s]);
        }
    }
    fflush(df);
}

void mm2_gauntlet_custom_intro_pin(MM2FrameState *frame)
{
    /* THE END-OF-SEQUENCE BLOCKS, MEASURED.
     *
     * Read off the ROM's own dragon fight at $B1 == 4 -- the stationary phase
     * where the bar fills -- by dumping the object table twice, fifty frames
     * apart, and keeping the three $63 whose positions did not change:
     *
     *     x $B6 y $98      x $D7 y $78      x $B7 y $48
     *
     * Three heights, all on the right, which is the set the player climbs at
     * the end.  (The other $63 in that dump are at y $F1 and moving, and the
     * $65/$66 are dragon parts.)
     *
     * The previous values -- $88/$B0/$D8 at $B0/$98/$80 -- were INVENTED: three
     * of whatever blocks the room load happened to stream in, moved to
     * coordinates that looked plausible.  They came from the start of the
     * chase, not its end. */
    static const uint8_t k_block_x[3] = { 0xB6u, 0xD7u, 0xB7u };
    static const uint8_t k_block_y[3] = { 0x98u, 0x78u, 0x48u };
    uint8_t s, kept = 0u;

    if (frame == NULL) { return; }
    if (frame->ga_intro_kind != 1u) { return; }

    /* FREEZE THE CAMERA on the arena page.
     *
     * The dragon's stage is a forced right-scroll -- that IS the chase -- and
     * it is still running in here: the player is dragged left even standing on
     * the floor, and every boundary the scroll crosses emits another moving
     * block, which is why surplus blocks fly across the screen rather than
     * merely flickering for a frame as I first reported.  Pinning the scroll
     * stops both: no drag, and no new boundaries to emit from.
     *
     * This is the "skip all of this" the design calls for.  The arena is one
     * screen, so the camera has nowhere to be but on its page. */
    /* THE "FORCED SCROLL" IS A MOVING PLATFORM, and this is where it stops.
     *
     * s_lcba2_collision returns a surface's obj_size_04f0 as its collision
     * class, and classes 5..7 mean "dispatch type" -- a MOVING PLATFORM.
     * L8C6A sets z40/z4f/z50/zaf from that, and L88E4 ADDS the platform's
     * velocity to the player's own.  The dragon's $63 blocks ARE moving
     * platforms; carrying the player is their job in the chase.  So standing
     * on or near one drags him left a pixel a frame with nothing held, which
     * is "we're being pushed to the left even on the floor".
     *
     * Measured with a no-input tape: the walk state's velocity routine is
     * entered with xvel already $01:00 every frame while its target for that
     * state is $00:00 -- something outside it was adding that.
     *
     * It is NOT a scroll.  The camera never moved: measured 2A:00 through
     * LD658, every frame.  Every camera and boundary-cursor pin below was
     * aimed at the wrong mechanism, which is exactly why none of them changed
     * anything a player could feel. */
    frame->z40_dispatch_flag = 0u;
    frame->z4f_dispatch_lo   = 0u;
    frame->z50_dispatch_hi   = 0u;
    if ((frame->z23_joy1 & 0xC0u) == 0u) {
        frame->obj_xvel_hi_0600[0] = 0u;
        frame->obj_xvel_lo_0620[0] = 0u;
    }

    frame->z1f_scroll_x_lo       = 0u;
    frame->z20_scroll_x_hi       = frame->ga_room_page;
    frame->z14_arena_left_bound  = frame->ga_room_page;
    frame->z15_arena_right_bound = frame->ga_room_page;

    /* STOP THE LEVEL STREAMING once the dragon is built.
     *
     * LD658's sweep runs off these four counters, and while they are behind it
     * keeps emitting the chase's moving blocks and advancing the forced scroll.
     * Frozen at the ROM's own values for this room, neither happens again.
     *
     * Gated on the BUILD being finished, not on entry.  The dragon's sprite CHR
     * arrives 32 bytes a frame during $B1 == 1 (about 113 frames), and that is
     * what the streaming has to outlive -- freeze too early and the body is
     * drawn with leftover block tiles, which is exactly what it looked like.
     * The two are otherwise independent: the CHR goes through the NMI's own
     * upload of $03B8, not through this sweep; they merely share that buffer. */
    if (frame->ga_intro_stamp != 0u) {
        frame->z48_tile_right = 0x4Eu;
        frame->z49_tile_left  = 0x53u;
        frame->z4c_tile_down  = 0x0Cu;
        frame->z4d_tile_up    = 0x0Cu;
    }

    for (s = 0u; s < 16u && kept < 3u; s++) {
        if (frame->obj_2_type_0410[s] != 0x63u) { continue; }
        if (frame->ga_intro_slot[0] != 0xFFu &&
            (frame->ga_intro_slot[0] == s || frame->ga_intro_slot[1] == s ||
             frame->ga_intro_slot[2] == s)) { continue; }
        if (frame->ga_intro_slot[kept] == 0xFFu) {
            frame->ga_intro_slot[kept] = s;
        }
        kept++;
    }

    for (kept = 0u; kept < 3u; kept++) {
        uint8_t sl = frame->ga_intro_slot[kept];
        if (sl >= 16u || frame->obj_2_type_0410[sl] != 0x63u) { continue; }
        frame->obj_2_x_hi_0470[sl]   = k_block_x[kept];
        frame->obj_2_x_page_0450[sl] = frame->ga_room_page;
        frame->obj_2_y_hi_04b0[sl]   = k_block_y[kept];
        /* Zero the secondary velocity pair so nothing carries them. */
        frame->obj_hitbox_mask_0610[sl]  = 0u;
        frame->obj_hitbox_x_ref_0630[sl] = 0u;
        frame->obj_size_04f0[sl]         = 1u;   /* plain solid ground, NOT a moving platform */
    }

    /* Any OTHER $63 is a surplus block from the chase: retire it by clearing
     * the active bit, the way the game retires objects.  Zeroing the TYPE was
     * tried and corrupts the slot -- it left a type-$00 object with live flags
     * ($8B) standing on the player -- because the game still owns that entry.
     *
     * $64 is left alone entirely: retiring it drew the dragon as a fragment,
     * so it belongs to the dragon and not to the scenery. */
    for (s = 0u; s < 16u; s++) {
        if (frame->obj_2_type_0410[s] != 0x63u) { continue; }
        if (frame->ga_intro_slot[0] == s || frame->ga_intro_slot[1] == s ||
            frame->ga_intro_slot[2] == s) { continue; }
        /* Clear the active bit AND move it below the visible screen.  Clearing
         * the bit alone is not enough: the level keeps emitting these, and a
         * freshly emitted one carries $80 again before anything retires it --
         * which is why surplus blocks were still flying across after two
         * rounds of retiring.  Off-screen at $F8 they are harmless the instant
         * they appear, whichever loop emitted them. */
        frame->obj_hp_0430[s] = (uint8_t)(frame->obj_hp_0430[s] & 0x7Fu);
        frame->obj_2_y_hi_04b0[s] = 0xF8u;
    }

    /* Drop the APPROACH's enemies, and only those.
     *
     * L80AB streams from the checkpoint segment's start, pages left of the
     * boss, so its enemies come along and are alive on this page -- measured
     * against the ROM's own dragon fight, which holds six objects with every
     * one on its own page.  They move, wrap and kill, and they arrive from the
     * same side the dragon does, which is why they read as part of it.
     *
     * The boundary is TYPE, not page.  Purging by page was tried and reverted:
     * it also deleted whatever the dragon owns whenever that crossed a page
     * edge, and the dragon came out drawn wrong.  Everything this arena owns is
     * $63 and up (blocks $63/$64, segments $65/$66/$69, its shots above those);
     * the strays measured here are $21, $22, $46 and $4F.  So: foreign page AND
     * below $60. */
    for (s = 0u; s < 16u; s++) {
        if (frame->obj_2_type_0410[s] == 0u) { continue; }
        if (frame->obj_2_type_0410[s] >= 0x60u) { continue; }
        if (frame->obj_2_x_page_0450[s] == frame->ga_room_page) { continue; }
        frame->obj_hp_0430[s] = (uint8_t)(frame->obj_hp_0430[s] & 0x7Fu);
    }

}

/* The timed half: drive the dragon in from off-screen left, holding the bar at
 * zero until it arrives, then hand the fight to the ROM's own states. */
void mm2_gauntlet_custom_intro(MM2FrameState *frame, MM2ResetNmiState *nmi)
{
    if (frame == NULL || nmi == NULL) { return; }
    if (frame->ga_intro_kind != 1u) { return; }

    mm2_gauntlet_custom_intro_pin(frame);

    /* MM2_GA_TEST_DROP=1: drop one item into the arena, once, so the floor can
     * be OBSERVED holding it.
     *
     * It spawns the same collectable the win path does, with the ROM's falling
     * recipe ($85 flags + a downward yvel_hi of $02, which takes LBCA9's
     * falling branch), and the dragon log then reports where it settles.
     *
     * Not because the dragon cannot be killed -- it can, and the whole fight,
     * drops and door are confirmed in play.  A note on why, since this was
     * derived wrongly twice: L8E10's state 7 IS an unimplemented no-op, but
     * nothing ever dispatches it.  A $B3 >= 8 boss dies through L9FD3's fade
     * and then the gauntlet takeover, never through L8E10's state table, so
     * state 7 is reachable only by something INCREMENTING $B1 into it -- which
     * was the chase controller's teardown, and is gone.  What this hook is
     * really for is observing a landing on demand, without having to win. */
    if (frame->ga_intro_phase >= 3u && !frame->ga_test_drop_done &&
        getenv("MM2_GA_TEST_DROP") != NULL) {
        uint8_t slot;
        frame->ga_test_drop_done = 1u;
        frame->z2b_spawn_timer = 0u;
        slot = mm2_spawn_obj_lf159(frame, nmi, 0x77u, NULL);
        if (slot != 0xFFu) {
            frame->obj_2_x_page_0450[slot] = frame->obj_x_page_0440[0];
            frame->obj_2_x_hi_0470[slot]   = 0x40u;
            frame->obj_2_y_hi_04b0[slot]   = 0x40u;
            frame->obj_hp_0430[slot]       = 0x85u;
            frame->obj_hitbox_x_cmp_0650[slot] = 0x02u;
            frame->obj_hitbox_y_cmp_0670[slot] = 0x00u;
        }
    }

    /* RETIRE THE CHASE CONTROLLER THE MOMENT IT HAS BUILT THE DRAGON.
     *
     * The type-$64 object (LB891) is the chase, and separating it from the
     * dragon is the whole difference between the two.  Its INIT -- state 0 --
     * is the build: $B3 = 8, $B1 = 1, the CHR stream destination, $05A7, and
     * the blanked palette.  Everything after that is the scripted sequence:
     *
     *   state 1   spawns a $63 ride block every $40 frames,
     *   state >=2 respawns blocks from a table, and at the sentinel runs a
     *             teardown that does `inc $B1` and pushes music track $0B.
     *
     * That teardown is what ends these fights.  It fires on the controller's
     * own timer with no reference to the boss, so it lands mid-flight and
     * shoves $B1 out of the 5<->6 cycle: into 7, the death state, freezing the
     * dragon (the `music arg=0B` immediately before `b1=07` in a playtest
     * recording is this exact teardown), or elsewhere into a state whose setup
     * is skipped, leaving the dragon flying the wrong way until it wraps.
     *
     * $FF is the controller's own retired sentinel -- LB891 returns on bit7 --
     * so this is the state it would reach anyway, minus the two side effects. */
    {
        uint8_t s;
        for (s = 0u; s < 16u; s++) {
            if (frame->obj_2_type_0410[s] != 0x64u) { continue; }
            if ((frame->obj_hp_0430[s] & 0x80u) == 0u) { continue; }
            if (frame->obj_size_04f0[s] == 0u) { continue; }  /* let the init run */
            frame->obj_size_04f0[s] = 0xFFu;
        }
    }

    /* MAKE EVERY ENTRY INTO A FLY STATE RUN ITS SETUP.
     *
     * States 5 and 6 aim the dragon at $A0 and $58 respectively, but only when
     * the boss sub-state $04E1 is zero -- L90C5 is what turns it around, and it
     * is behind that gate.  Enter with a stale sub-state and the setup is
     * skipped, so the dragon keeps the PREVIOUS state's velocity: measured in
     * a playtest as state 6, which flies LEFT, walking it right from $95 to
     * $B3 to $D1 and onward to a wrap.
     *
     * The ROM's own 5<->6 transitions zero it as they go; this covers the
     * entries that arrive any other way, including the hand-off this arena
     * makes itself. */
    if (nmi->zb1_stage != frame->ga_intro_lastb1) {
        frame->ga_intro_lastb1 = nmi->zb1_stage;
        if (nmi->zb1_stage == 5u || nmi->zb1_stage == 6u) {
            frame->obj_state_04e0[1] = 0u;
        }
    }

    /* RE-ARM when the boss's intro restarts.
     *
     * The hand-off is a one-shot, but this arena is re-entered whenever the
     * player dies, and that path does not run the entry code that resets the
     * phase.  So after handing off (phase 3), a dropped $B1 means the dragon is
     * being built again and the hand-off has to happen again -- measured, the
     * first life ran correctly and every later one sat at $B1 == 3 forever. */
    if (frame->ga_intro_phase >= 3u && nmi->zb1_stage < 3u) {
        frame->ga_intro_phase = 0u;
        frame->ga_intro_x     = 0u;
        frame->ga_intro_stamp = 0u;   /* stream again while it rebuilds */
    }

    if (frame->ga_intro_phase == 0u) {
        /* Off-screen left, bar empty, and hold the fight off while the dragon
         * is still being BUILT: state 1 streams its sprite CHR (skip that and
         * it is drawn with leftover block tiles) and state 2 spawns its body
         * segments.  Those two are all this arena wants from the ROM's intro. */
        frame->ga_intro_x        = 0x00u;
        frame->obj_x_hi_0460[1]  = 0x00u;
        frame->obj_spawn_06c0[1] = 0u;
        frame->ga_intro_phase    = 1u;
        return;
    }

    if (frame->ga_intro_phase == 1u) {
        /* Drive it in from the left at two pixels a frame -- about a second and
         * a half from the edge to $60 -- and keep the bar empty until it is
         * here, so the fill reads as the fight starting. */
        if (frame->ga_intro_x < MM2_GA_DRAGON_TARGET_X) {
            /* One pixel per CALL, not per frame.  The intro runs from every
             * loop that drives this arena's frames -- no single loop spans the
             * whole sequence, since LC808 exits at $B1 >= 2, before the state
             * this hands off from -- so a few pixels a frame in total.
             *
             * An earlier version gated the step on the NMI frame counter to
             * make it exactly once a frame.  That counter does not tick in
             * every one of those loops, so the approach STALLED and the
             * hand-off never came: measured, two of three lives sat at $B1 == 3
             * for hundreds of frames while the third ran correctly. */
            frame->ga_intro_x = (uint8_t)(frame->ga_intro_x + 1u);
            frame->obj_x_hi_0460[1] = frame->ga_intro_x;
            frame->obj_spawn_06c0[1] = 0u;
            return;
        }
        frame->ga_intro_phase = 2u;
        return;
    }

    if (frame->ga_intro_phase == 2u) {
        /* SEND IT INTO THE FIGHT.  Once the build states are done ($B1 has
         * reached 3), skip straight to state 5 with a full bar.
         *
         * State 3 is the chase and never ends on its own; state 4 is the
         * bar-fill countdown that belongs to arriving at the stationary blocks.
         * Neither is wanted here -- this arena IS the end of that sequence --
         * and stepping 3 -> 4 (what the earlier b1_skip did) still played the
         * fill timer and let the chase's choreography run underneath it.
         *
         * $04E1 = 0 is what state 5 checks to set up its first fly target, so
         * it initialises cleanly rather than inheriting state 4's sub-state. */
        if (nmi->zb1_stage >= 3u && nmi->zb1_stage < 5u) {
            frame->ga_intro_stamp    = 1u;   /* built: streaming can stop now */
            nmi->zb1_stage           = 5u;
            frame->obj_spawn_06c0[1] = 0x1Cu;
            frame->obj_state_04e0[1] = 0u;
            frame->ga_intro_phase    = 3u;
        }
        return;
    }

    /* Phase 2: hands off.  The ROM's state 4 fills the bar from here and
     * advances to its own combat states once it is full, so the fight itself
     * stays the ROM's -- only the approach is ours. */
}

/* MM2_GA_ROOMMAP=<file>: an ASCII map of the arena's SOLID tiles, sampled once
 * through the game's own wall-collision probe.
 *
 * Boobeam's Crash walls are level tiles, not objects (the object table holds
 * only the five $6D cannons and ordinary stage enemies), so "the walls are not
 * drawn" is either a room that never had them or a room that has them and does
 * not render them.  Asking the collision map separates those two: it is the
 * same data the player bumps into. */
void mm2_ga_room_map(const MM2FrameState *frame)
{
    const char *mp = getenv("MM2_GA_ROOMMAP");
    FILE *f;
    uint8_t row, col;

    if (mp == NULL || mp[0] == '\0') { return; }
    f = fopen(mp, "a");
    if (f == NULL) { return; }

    fprintf(f, "room map: zone=%02X page=%02X b3=%02X cam=%02X:%02X px=%02X py=%02X\n",
            frame->z2a_zone, frame->z20_scroll_x_hi, frame->zb3_stage_type,
            frame->z20_scroll_x_hi, frame->z1f_scroll_x_lo,
            frame->obj_x_hi_0460[0], frame->obj_y_hi_04a0[0]);
    /* EIGHT-pixel sampling, 32x30.
     *
     * At 16 this map aliased away every other tile, and that is not a cosmetic
     * flaw: it disagreed with the live probe at the player's own column inside
     * a single 16px cell -- map open at $88, live solid at $84 and $8C -- and
     * every conclusion drawn about this room's geometry from the coarse version
     * was unsound.  Same function, same page, finer grid. */
    for (row = 0u; row < 30u; row++) {
        uint8_t y = (uint8_t)(row * 8u + 4u);
        fprintf(f, "  %02X |", y);
        for (col = 0u; col < 32u; col++) {
            uint8_t x = (uint8_t)(col * 8u + 4u);
            uint8_t solid = mm2_wall_collision_lcbc3(frame, x,
                                                     frame->z20_scroll_x_hi,
                                                     y, 0u,
                                                     frame->collision_bank_16k);
            fputc((solid != 0u) ? '#' : '.', f);
        }
        fputc('\n', f);
    }
    fflush(f);
    fclose(f);
}

void mm2_gauntlet_spawn_entry_items(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                    const MM2GameFrameCallbacks *cbs)
{
    /* The third sits at $B0, not $C0: a tile further right it landed inside a
     * Crash block instead of settling on the ledge beside it. */
    static const uint8_t k_spread[3] = { 0x50u, 0x88u, 0xB0u };
    uint8_t i, n, placed = 0u;

    if (frame == NULL || frame->ga_entry_items == 0u) { return; }

    n = frame->ga_entry_items;
    if (n > 3u) { n = 3u; }
    frame->ga_entry_items = 0u;   /* one shot, whatever the spawns manage */

    for (i = 0u; i < n; i++) {
        uint8_t slot = mm2_spawn_obj_lf159(frame, nmi,
                                           frame->ga_entry_item_type, cbs);
        if (slot == 0xFFu) { continue; }

        /* Position explicitly for the same reason the defeat drops do: LF160
         * copies the new object's position from the slot named by $2B. */
        frame->obj_2_x_page_0450[slot] = frame->z20_scroll_x_hi;
        frame->obj_2_x_hi_0470[slot]   = k_spread[i];
        frame->obj_2_y_hi_04b0[slot]   = 0x80u;

        /* The ROM's falling-drop recipe: $85 plus a downward yvel takes LBCA9's
         * falling branch, so they drop to the floor and settle.  LD77C's own
         * seeding is $81, which LBCA9 reads as ALREADY LANDED and leaves
         * hanging in mid-air. */
        frame->obj_hp_0430[slot]           = 0x85u;
        frame->obj_hitbox_x_cmp_0650[slot] = 0x02u;
        frame->obj_size_04f0[slot]         = 0u;   /* no despawn countdown */
        placed++;
    }

    if (getenv("MM2_GAUNTLET_LOG") != NULL) {
        fprintf(stderr, "gauntlet: entry items %u/%u of type $%02X placed\n",
                placed, n, frame->ga_entry_item_type);
    }
    mm2_ga_room_map(frame);
    /* Same instant, the other half of the picture: what the PPU is showing. */
    if (cbs != NULL && cbs->ga_chr_dump != NULL &&
        getenv("MM2_GA_CHRDUMP") != NULL) {
        cbs->ga_chr_dump(frame, nmi, cbs->user);
    }
}

void mm2_gauntlet_enter_arena(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2GameFrameCallbacks *cbs,
                              uint8_t boss_idx)
{
    const MM2ResetNmiIO *io = (cbs != NULL) ? cbs->nmi_io : NULL;

    if (frame == NULL || nmi == NULL || boss_idx >= 8u) { return; }

    /* Put the camera ON THE ARENA PAGE FIRST, before anything renders.
     *
     * This is the whole reason the gauntlet cannot just call L838B.  The ROM's
     * warp arrives from inside the hub and shifts one screen RIGHT (`inc $20`)
     * AFTER its fade -- so the fade, which presents frames, renders the HUB.
     * That is what made the hub visibly flash on entry and between bosses even
     * though the player could never act in it.  Setting page $19 absolutely up
     * front means every presented frame is already the arena.
     *
     * $13 for $38 is the arena's value: the hub is $12 and L838B's `inc $38`
     * takes it to $13.  Measured from the ROM's own rush, like the page. */
    frame->z2a_zone              = 0x0Cu;
    frame->z20_scroll_x_hi       = 0x19u;
    frame->z1f_scroll_x_lo       = 0x00u;
    frame->z38_stage_variant     = 0x13u;
    frame->z14_arena_left_bound  = 0x19u;
    frame->z15_arena_right_bound = 0x19u;
    frame->obj_x_page_0440[0]    = 0x19u;

    mm2_warp_fade_l83df(frame, nmi, io, cbs);       /* now fades the ARENA */

    /* Stream this boss's CHR and sprite palettes out of its OWN stage bank --
     * the step that makes each arena look like that boss's stage. */
    frame->obj_00f0[0x0Du] = 0u;                    /* $FD */
    frame->obj_00f0[0x0Eu] = k_l83d7[boss_idx];     /* $FE: sprite-set row */
    frame->z2a_zone        = boss_idx;              /* L8416 banks on $2A & 7 */
    mm2_gauntlet_stream_l8416(frame, nmi, io, cbs, 48u);
    mm2_refight_pal_l8481(nmi, (uint8_t)((boss_idx == 3u) ? 0x02u : 0x05u));

    frame->z2a_zone          = 0x0Cu;
    frame->obj_x_hi_0460[0]  = 0x20u;               /* arena entry position */
    frame->obj_y_hi_04a0[0]  = 0xB4u;
    frame->obj_flags_0420[0] = 0xC0u;
    frame->z36_seq_ctr       = 0u;
    frame->z2c_stage_clear   = 0u;
    mm2_stage_anim_tick_ld3a8(frame);
    mm2_track_queue_push_lc051(frame, 0x0Bu);

    frame->zb3_stage_type   = boss_idx;
    /* And clear the stage-exit suppressor for the NEW arena too.  The chain
     * arrives here with $BD still set by the LC1F0 the previous boss's death
     * entered (measured: the next arena ran 829 frames with BD=01 and not one
     * object contact-tested), and a fresh arena is not a stage teardown. */
    frame->zbd_transition   = 0u;
    /* MM2_GA_TEST_B1=<n>: $B1 is the boss-handler gate.  take_exit zeroes it
     * (right for a cleared room -- LC5A9 returns early, LCF5D drops the gauge)
     * and nothing restores it for the NEXT arena, while the entry that would
     * normally set it -- the boss intro, which ends with zb1_stage = 2 -- is
     * exactly what the chain skips.  A boss whose handler never runs is drawn
     * and active ($83) but inert: no contact check, so it cannot hurt the
     * player and the player cannot be hurt by it.
     *
     * MEASURED: restoring it changes NOTHING.  Contact counts are byte-identical
     * with the pin unset, at 1 and at 2, and type $67 (the boss) still never
     * appears in the contact table -- so $B1 is not what keeps the chained
     * boss out of LE55A.  Kept as a knob with its result recorded so the
     * theory is not re-tested. */
    {
        const char *b1 = getenv("MM2_GA_TEST_B1");
        if (b1 != NULL && b1[0] != '\0' && nmi != NULL) {
            nmi->zb1_stage = (uint8_t)strtoul(b1, NULL, 0);
        }
    }
    frame->zba_warp_door    = 0u;
    frame->ga_boss_override = (uint8_t)(boss_idx + 1u);

    /* The arena is loaded and the player placed: rendering on.  On the FIRST
     * entry this is what un-blanks the screen that port_skip_entry_anim held
     * dark through stage-init, so the player's first sight of the run is the
     * boss room -- never the hub it was warped out of. */
    nmi->zppu_mask |= 0x1Eu;
    nmi->zppu_ctrl |= 0x80u;

    mm2_boss_loop_lc80c(frame, nmi, io, cbs);       /* blocks for the fight */
}

/* L8423 (bank 0E): boss-gauntlet RETURN warp (pickup type $7D).  The refight
 * boss is dead and the player stepped on the $7D return door: fade the arena
 * out, mark this boss defeated in $BC (bit 1<<$B3, LC279 mask), shift one screen
 * left back into the teleporter room, drop the player at that boss's door
 * (L8268/L8270 tables), and respawn the remaining teleporters (L81DE).  The
 * all-eight-defeated branch ($8433 -> Wily's chamber, page $28) is deferred:
 * only its gated scroll state is reproduced so a later port can finish it. */
static void mm2_return_warp_l8423(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                  const MM2GameFrameCallbacks *cbs)
{
    const MM2ResetNmiIO *io = (cbs != NULL) ? cbs->nmi_io : NULL;
    uint8_t b3;

    if (frame == NULL || nmi == NULL) { return; }
    b3 = (uint8_t)(frame->zb3_stage_type & 0x07u);

    mm2_warp_fade_l83df(frame, nmi, io, cbs);          /* jsr L83DF */

    /* ldx $B3 / lda $BC / ora LC279,X / sta $BC — mark boss $B3 defeated. */
    frame->zbc_boss_flag = (uint8_t)(frame->zbc_boss_flag | (uint8_t)(1u << b3));

    if (frame->zbc_boss_flag == 0xFFu) {
        /* $8433: all eight refought -> stream the teleporter room's CHR, then
         * REDRAW page $28, which is where the 9th door's shaft is: the closed
         * wall and the open shaft are the same page drawn from different CHR.
         *
         * `lda #$28 / jsr L907D` ($843E) was skipped and the 80-frame hold that
         * replaced it was measuring the WHOLE span -- L8416 (48 iterations,
         * $FD +2 to $60) plus L907D (32, two columns per frame sync) -- so the
         * stream has to shrink back to its own 48 or the tape slips 32 frames.
         * Exactly the trap recorded for the 9th door itself in bce3b3c.
         *
         * Without the redraw the 4x12 tile strip at the top centre of the room
         * kept the plain wall: the door was steppable but invisible. */
        frame->obj_00f0[0x0Du] = 0u;                   /* lda #$00; sta $FD */
        frame->obj_00f0[0x0Eu] = 0x14u;                /* lda #$14; sta $FE */
        mm2_gauntlet_stream_l8416(frame, nmi, io, cbs, 48u);
        mm2_column_fill_l907d(frame, nmi, io, cbs,     /* $843E */
                              frame->collision_bank_16k,
                              (frame->collision_bank_16k != NULL) ? 0x4000u : 0u,
                              0x28u);
        frame->z20_scroll_x_hi       = 0x28u;          /* sta $20 */
        frame->obj_x_page_0440[0]    = 0x28u;          /* sta $0440 */
        frame->z14_arena_left_bound  = 0x28u;          /* sta $14 */
        frame->z15_arena_right_bound = 0x28u;          /* sta $15 */
    } else {
        /* $8450: shift one screen left, back into the teleporter room. */
        frame->z20_scroll_x_hi--;                      /* dec $20 */
        frame->obj_x_page_0440[0]--;                   /* dec $0440 */
        frame->z38_stage_variant--;                    /* dec $38 */
        frame->z14_arena_left_bound--;                 /* dec $14 */
        frame->z15_arena_right_bound--;                /* dec $15 */
    }

    mm2_refight_pal_l8481(nmi, 0x08u);                 /* $845B: ldx #$08; jsr L8481 */
    nmi->zb1_stage = 0u;                               /* lda #$00; sta $B1 */

    /* ldx $B3 / lda L8268,X / adc #$07 / sta $04A0 — player Y = ytbl+7.
     * lda L8270,X / sta $0460 — player X = xtbl.  Drop player at the door. */
    frame->obj_y_hi_04a0[0] = (uint8_t)(k_l81de_l8268[b3] + 0x07u);
    frame->obj_x_hi_0460[0] = k_l81de_l8270[b3];

    /* $8407: reset the player object. */
    frame->obj_flags_0420[0] = 0xC0u;                  /* lda #$C0; sta $0420 */
    frame->z36_seq_ctr = 0u;                           /* lda #$00; sta $36 */
    frame->z2c_stage_clear = 0u;                       /* sta $2C */
    mm2_stage_anim_tick_ld3a8(frame);                  /* jsr LD3A8 */

    mm2_track_queue_push_lc051(frame, 0x09u);          /* lda #$09; jsr LC051 */
    mm2_spawn_masked_set_l81de(frame, nmi, cbs);       /* jsr L81DE */
}

/* L84A3 (bank 0E): 9th-door -> Wily Machine transition (pickup type $7E).  All
 * eight bosses are refought and the player stepped on the $7E door (L81DE spawns
 * it at x=$80 on page $28): fade out, stream Wily's chamber (page $29), drop the
 * player at the chamber entrance (x=$28, y=$B4), and start the Wily Machine boss
 * loop (C808: $B3 = zone $2A = $0C = boss 12, then LC80C). */
static void mm2_ninth_door_l84a3(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                 const MM2GameFrameCallbacks *cbs)
{
    const MM2ResetNmiIO *io = (cbs != NULL) ? cbs->nmi_io : NULL;
    uint8_t fd;

    if (frame == NULL || nmi == NULL) { return; }

    mm2_warp_fade_l83df(frame, nmi, io, cbs);          /* jsr L83DF */

    /* $84A6: lda #$29 / jsr L907D — emit all 64 columns of page $29 into the
     * nametables.  This and its $2A twin below were skipped as "display-only";
     * they are the entire Wily's-chamber background, so the port kept showing
     * the boss-gauntlet room behind the Wily Machine.  L907D reads the zone
     * bank ($2A & 7 = 4 here), which the host keeps in collision_bank_16k. */
    mm2_column_fill_l907d(frame, nmi, io, cbs,
                          frame->collision_bank_16k,
                          (frame->collision_bank_16k != NULL) ? 0x4000u : 0u,
                          0x29u);

    frame->z20_scroll_x_hi       = 0x29u;              /* sta $20 */
    frame->obj_x_page_0440[0]    = 0x29u;              /* sta $0440 */
    frame->z14_arena_left_bound  = 0x29u;              /* sta $14 */
    frame->z15_arena_right_bound = 0x29u;              /* sta $15 */

    /* $84B6-$84C0: $FD = 0 / $FE = $15 / jsr L8416 — the CHR + sprite-palette
     * stream for the chamber: 48 iterations ($FD 0 -> $60 by 2), one frame each.
     * The 112 frames this used to hold were the WHOLE transition -- L907D #1
     * (32) + L8416 (48) + L907D #2 (32) -- collapsed into a single wait because
     * the two column emitters were skipped.  Now that they run, this must be
     * just its own 48 or the tape slips 64 frames. */
    frame->obj_00f0[0x0Du] = 0u;                       /* lda #$00; sta $FD */
    frame->obj_00f0[0x0Eu] = 0x15u;                    /* lda #$15; sta $FE */
    mm2_gauntlet_stream_l8416(frame, nmi, io, cbs, 48u);
    (void)fd;

    /* $84C1: lda #$2A / jsr L907D — the chamber's second page. */
    mm2_column_fill_l907d(frame, nmi, io, cbs,
                          frame->collision_bank_16k,
                          (frame->collision_bank_16k != NULL) ? 0x4000u : 0u,
                          0x2Au);

    frame->obj_y_hi_04a0[0] = 0xB4u;                   /* lda #$B4; sta $04A0 */
    frame->obj_x_hi_0460[0] = 0x28u;                   /* lda #$28; sta $0460 */

    /* $8407: reset the player object. */
    frame->obj_flags_0420[0] = 0xC0u;                  /* lda #$C0; sta $0420 */
    frame->z36_seq_ctr = 0u;                           /* sta $36 */
    frame->z2c_stage_clear = 0u;                       /* sta $2C */
    mm2_stage_anim_tick_ld3a8(frame);                  /* jsr LD3A8 */

    mm2_track_queue_push_lc051(frame, 0x0Bu);          /* lda #$0B; jsr LC051 */

    /* C808: lda $2A / sta $B3 (zone $0C = Wily Machine boss 12), then LC80C. */
    frame->zb3_stage_type = frame->z2a_zone;           /* lda $2A; sta $B3 */
    mm2_boss_loop_lc80c(frame, nmi, io, cbs);          /* jsr LC80C */
}

/* Which weapon a weapon-energy pickup refills.
 *
 * ROM: the EQUIPPED sub-weapon ($A9), and nothing at all on the buster
 * ($A9 == 0) -- L82D5's `beq` at $832F.  Faithful, and wrong for Boss Gauntlet,
 * where half the rewards are weapon energy: a buster player would get nothing
 * from them.  So when the gauntlet is running (ga_boss_override set) the drop
 * goes to the EMPTIEST bar instead, which always does something and always the
 * most useful thing.  Outside the gauntlet the ROM's rule is untouched. */
void mm2_pickup_apply_l82d5(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2GameFrameCallbacks *cbs)
{
    uint8_t type;
    uint8_t sfx = 0u;

    if (frame == NULL) { return; }

    type = frame->zad_pickup_latch;
    if (type == 0u) { return; }         /* lda $AD; beq (skip) */
    frame->zad_pickup_latch = 0u;       /* lda #0; sta $AD */

    switch (type) {
    case 0x76u: /* big health: gradual fill + freeze (SFX $28 per unit) */
        mm2_pickup_fill_l82ec(frame, nmi, cbs, 0x0Au, &frame->obj_spawn_06c0[0]);
        return;
    case 0x77u: /* small health */
        mm2_pickup_fill_l82ec(frame, nmi, cbs, 0x02u, &frame->obj_spawn_06c0[0]);
        return;
    /* Weapon energy fills the EQUIPPED weapon ($A9), and nothing else.
     *
     * The gauntlet used to redirect it to whichever weapon was emptiest.  That
     * was mine and it was wrong: no part of this game does it, it quietly took
     * weapon-energy management away from the player, and it was added to paper
     * over a DIFFERENT bug -- that the weapon menu could not be opened after a
     * fight to choose what to recharge.  Fix the bug, do not remove the
     * decision.  With $A9 == 0 (buster equipped) an energy pickup is simply
     * wasted, which is also what the ROM does ($832F beq). */
    case 0x78u: /* big weapon energy — only if a sub-weapon is equipped ($832F beq) */
        {
            uint8_t wslot = frame->za9_sub_weapon_slot;   /* $A9: EQUIPPED */
            if (wslot != 0u) {
                uint8_t *e = mm2_wpn_energy(frame, wslot);   /* port: 12-18 */
                if (e != NULL) { mm2_pickup_fill_l82ec(frame, nmi, cbs, 0x0Au, e); }
            }
        }
        return;
    case 0x79u: /* small weapon energy */
        {
            uint8_t wslot = frame->za9_sub_weapon_slot;   /* $A9: EQUIPPED */
            if (wslot != 0u) {
                uint8_t *e = mm2_wpn_energy(frame, wslot);   /* port: 12-18 */
                if (e != NULL) { mm2_pickup_fill_l82ec(frame, nmi, cbs, 0x02u, e); }
            }
        }
        return;
    case 0x7Au: /* E-tank: inc $A7, cap 4 (instant, SFX $42) */
        if (frame->za7_ending < 0x04u) { frame->za7_ending++; }
        sfx = 0x42u;
        break;
    case 0x7Bu: /* 1-up: inc $A8, cap $63 (instant, SFX $42) */
        if (frame->za8_boss_ctr < 0x63u) { frame->za8_boss_ctr++; }
        sfx = 0x42u;
        break;
    default:    /* $7C refight warp-in / $7D return warp-out / $7E 9th-door -> Wily */
        if (type == 0x7Cu) { mm2_refight_warp_l838b(frame, nmi, cbs); }
        else if (type == 0x7Du) {
            /* Boss Gauntlet: the door out of a boss room leads to the next
             * boss room, not back to the hub.  See ga_chain_next_arena. */
            if (getenv("MM2_GA_EXITPROBE")) {
                fprintf(stderr, "GA_CHAIN: $7D consumed (latch path), "
                                "px=%02X doorx=%02X\n",
                        frame->obj_x_hi_0460[0], frame->obj_2_x_hi_0470[0x0Fu]);
            }
            if (frame->ga_boss_override != 0u && cbs != NULL &&
                cbs->ga_chain_next_arena != NULL) {
                cbs->ga_chain_next_arena(frame, nmi, cbs->user);
            } else {
                if (getenv("MM2_GAUNTLET_LOG") != NULL) {
                    fprintf(stderr, "gauntlet: RETURN WARP taken "
                                    "(override=%02X) -- this resets $B1 and "
                                    "repositions the player\n",
                            frame->ga_boss_override);
                }
                mm2_return_warp_l8423(frame, nmi, cbs);
            }
        }
        else if (type == 0x7Eu) { mm2_ninth_door_l84a3(frame, nmi, cbs); }
        break;
    }

    if (sfx != 0u && cbs != NULL && cbs->audio_track_push != NULL) {
        cbs->audio_track_push(frame, nmi, sfx, cbs->user); /* LC051 pickup SFX */
    }
}

/* ---------------------------------------------------------------------------
 * L8171 ($8171, bank 0E): zone gameplay loop for non-boss zones.
 * Infinite loop in ROM (jmp L8171); in C exits when nmi->zb1_stage >= 2.
 *
 * ROM (bank14 $8171–$81B2):
 *   lda $AD; beq L8178         ← item-pickup latch (set by LE55A on contact);
 *   jsr L82D5                    apply pickup effect + clear $AD each frame.
 *   L8178: lda $27; and #$08; beq L8181
 *   jsr LC573                  ← boss trigger if joy1 bit3 pressed
 *   L8181: jsr LCB8C; jsr L84EE; jsr LDCD0; jsr LD658
 *   jsr LC5A9; jsr L925B; jsr LCC77
 *   lda $37; beq L819D; jsr L8278
 *   L819D: [pacing: zfb_pace]; jsr LC07F; jmp L8171
 * ---------------------------------------------------------------------------*/
void mm2_zone_game_loop_l8171(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* zone_bank_0d retained for signature symmetry with the dispatcher family;
     * the pause menu now sources its box-erase from zone_bank_0e (zone&7). */
    (void)zone_bank_0d_16k;
    (void)zone_bank_0d_len;

    do {
        /* $D0C6 PRNG step: the ROM advances $4A once per NMI, BEFORE the loop's
         * object/boss AI reads it.  When the host centralizes this in LC07F
         * (io->advance_prng) it also covers nested-streaming frames, so run the
         * per-loop copy only for harnesses without that callback. */
        if (cbs == NULL || cbs->nmi_io == NULL || cbs->nmi_io->advance_prng == NULL) {
            if ((nmi->zppu_ctrl & 0x80u) != 0u) {
                frame->z4a_weapon_sub = (uint8_t)(
                    (uint8_t)((frame->obj_x_lo_0480[0] ^ frame->z4a_weapon_sub) +
                              nmi->znmi_frame + 1u) >> 1u);
            }
            nmi->z4a_prng_loop_owned = 1u;
        }

        /* lda $AD; beq L8178; jsr L82D5 — apply any pending item pickup
         * (health / weapon energy / E-tank / 1-up) latched by LE55A last frame. */
        mm2_pickup_apply_l82d5(frame, nmi, cbs);
        /* Port: BOSS GAUNTLET, a Robot Master room's exit door (§12). */
        if (frame->ga_boss_override != 0u) { (void)mm2_ga_door_contact(frame, nmi, cbs); }

        /* lda $27; and #$08; beq L8181 */
        if (nmi->zjoy1_pressed_bits & 0x08u) {
            /* Pass the ZONE LAYOUT bank (zone_bank_0e = zone&7) — NOT bank $0D —
             * so the menu-exit box-erase reads real stage tiles (see LC573). */
            mm2_boss_trigger_lc573(frame, nmi, nmi_io, cbs,
                                   zone_bank_0e_16k, zone_bank_0e_len);
        }

        /* jsr LCB8C */
        mm2_hitbox_build_lcb8c(frame);

        /* jsr L84EE */
        mm2_stage_init_l84ee(frame, nmi, cbs);

        /* jsr LDCD0 */
        mm2_object_screen_x_ldcd0(frame, mm2_weapon_proj_dispatch_ldcf1,
                                  &(MM2ProjDispatchCtx){ frame, nmi });

        /* jsr LD658 — scroll/viewport update + spawn scan.
         * Invoke via the host callback (like LC352/LC819) so frontends can hook
         * per-frame scroll work (e.g. the SDL enemy-CHR sprite-set streamer).
         * The main gameplay loop previously called the core routine directly,
         * bypassing the callback — so the SDL streamer only ran on the stage-
         * load / death-transition frames (LC352/LC819), which is why enemy CHR
         * appeared correct only after death.  The NULL-callback fallback keeps
         * the deterministic headless behaviour byte-identical. */
        if (cbs != NULL && cbs->scroll_update_ld658 != NULL) {
            cbs->scroll_update_ld658(frame, nmi, cbs->user);
        } else {
            mm2_scroll_update_ld658(frame, nmi, cbs,
                                    zone_bank_0e_16k, zone_bank_0e_len);
        }

        /* jsr LC5A9 */
        mm2_stage_handler_lc5a9(frame, nmi, nmi_io, cbs);

        /* jsr L925B */
        mm2_object_update_l925b(frame, nmi, cbs);
        mm2_hardcore_extra_world_step(frame, nmi, cbs);   /* no-op unless Hardcore */

        /* jsr LCC77 */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

        /* lda $37; beq L819D; jsr L8278 */
        if (frame->z37_boss_dir != 0u) {
            mm2_zone_boundary_check_l8278(frame, nmi, nmi_io, cbs,
                                          zone_bank_0e_16k, zone_bank_0e_len,
                                          src_bank_0b_16k, src_bank_0b_len);
        }

        /* L819D: lda $FB; beq L81B0; inc $FC; cmp $FC; beq/bcc L81A9 */
        if (frame->zfb_pace != 0u) {
            frame->zfc_pace++;
            if (frame->zfc_pace >= frame->zfb_pace) {
                mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
                frame->zfc_pace = 0u;
            }
        }

        /* jsr LC07F */
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

        /* jmp L8171 (bank14 line 272): UNCONDITIONAL infinite loop.  Stage
         * transitions happen via nested calls (LC5A9 -> LC1F0 death/exit path),
         * which reset the 6502 stack; this loop itself never returns.
         * NOTE: do NOT add a `zb1_stage < 2` exit here.  That is LC819's tail
         * condition (`cmp #$02; bcc LC819; rts`), not L8171's — L8171 ends in a
         * bare `jmp`.  Copying LC819's condition made the game return out of
         * mm2_reset_l8000 (main exit code 1) the instant a boss intro advanced
         * zb1_stage to 2, which manifested as the Wood Man "crash". */
    } while (1);
}

/* ---------------------------------------------------------------------------
 * L8226 ($8226, bank 0E): boss-zone gameplay loop (zone == $0C).
 * Does NOT call LD658 (no horizontal scrolling in boss zone).
 *
 * ROM (bank14 $8226–$8251):
 *   lda $AD; beq L822D    ← $AD always 0; jsr L82D5 dead code, omitted.
 *   L822D: lda $27; and #$08; beq L8236
 *   jsr LC573
 *   L8236: jsr LCB8C; jsr L84EE; jsr LDCD0
 *   jsr LC5A9; jsr L925B; jsr LCC77
 *   lda $37; beq L824F; jsr L8278
 *   L824F: [pacing]; jsr LC07F; jmp L8226
 * ---------------------------------------------------------------------------*/
void mm2_boss_zone_loop_l8226(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* zone_bank_0d retained for signature symmetry with the dispatcher family;
     * the pause menu now sources its box-erase from zone_bank_0e (zone&7). */
    (void)zone_bank_0d_16k;
    (void)zone_bank_0d_len;

    do {
        /* $D0C6 PRNG step: the ROM advances $4A once per NMI, BEFORE the loop's
         * object/boss AI reads it.  When the host centralizes this in LC07F
         * (io->advance_prng) it also covers nested-streaming frames, so run the
         * per-loop copy only for harnesses without that callback. */
        if (cbs == NULL || cbs->nmi_io == NULL || cbs->nmi_io->advance_prng == NULL) {
            if ((nmi->zppu_ctrl & 0x80u) != 0u) {
                frame->z4a_weapon_sub = (uint8_t)(
                    (uint8_t)((frame->obj_x_lo_0480[0] ^ frame->z4a_weapon_sub) +
                              nmi->znmi_frame + 1u) >> 1u);
            }
            nmi->z4a_prng_loop_owned = 1u;
        }

        /* lda $AD; beq L822D; jsr L82D5 — apply any pending item pickup
         * (health / weapon energy / E-tank / 1-up) latched by LE55A last frame. */
        mm2_pickup_apply_l82d5(frame, nmi, cbs);

        /* lda $27; and #$08; beq L8236 */
        if (nmi->zjoy1_pressed_bits & 0x08u) {
            /* Pass the ZONE LAYOUT bank (zone_bank_0e = zone&7) — NOT bank $0D —
             * so the menu-exit box-erase reads real stage tiles (see LC573). */
            mm2_boss_trigger_lc573(frame, nmi, nmi_io, cbs,
                                   zone_bank_0e_16k, zone_bank_0e_len);
        }

        /* jsr LCB8C */
        mm2_hitbox_build_lcb8c(frame);

        /* jsr L84EE */
        mm2_stage_init_l84ee(frame, nmi, cbs);

        /* Pickups the room STARTS with (Boobeam's Crash Bomber energy).  Done
         * here, on the first INTERACTIVE frame, because the room load clears
         * the object table and the boss intro re-seeds it -- $2C in 3..$0A is
         * the range L84EE treats as interactive. */
        if (frame->ga_entry_items != 0u && frame->z2c_stage_clear >= 0x03u) {
            mm2_gauntlet_spawn_entry_items(frame, nmi, cbs);
        }

        /* jsr LDCD0 */
        mm2_object_screen_x_ldcd0(frame, mm2_weapon_proj_dispatch_ldcf1,
                                  &(MM2ProjDispatchCtx){ frame, nmi });

        /* No LD658: boss zone (zone $0C) has no horizontal scroll. */

        /* jsr LC5A9 */
        mm2_stage_handler_lc5a9(frame, nmi, nmi_io, cbs);

        /* jsr L925B */
        mm2_object_update_l925b(frame, nmi, cbs);
        mm2_hardcore_extra_world_step(frame, nmi, cbs);   /* no-op unless Hardcore */

        /* jsr LCC77 */
        mm2_sprite_draw_lcc77(frame, nmi, nmi_io, cbs);

        /* lda $37; beq L824F; jsr L8278 */
        if (frame->z37_boss_dir != 0u) {
            mm2_zone_boundary_check_l8278(frame, nmi, nmi_io, cbs,
                                          zone_bank_0e_16k, zone_bank_0e_len,
                                          src_bank_0b_16k, src_bank_0b_len);
        }

        /* L824F: [pacing]; jsr LC07F */
        if (frame->zfb_pace != 0u) {
            frame->zfc_pace++;
            if (frame->zfc_pace >= frame->zfb_pace) {
                mm2_nmi_render_wait_lc0d7(nmi, nmi_io, 0x0Eu);
                frame->zfc_pace = 0u;
            }
        }

        /* jsr LC07F */
        mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);

        /* jmp L8226 (bank14 line 355): UNCONDITIONAL infinite loop, same as
         * L8171 (boss-zone variant).  Never returns; do NOT add a
         * `zb1_stage < 2` exit (see the note in mm2_zone_game_loop_l8171). */
    } while (1);
}

/* ---------------------------------------------------------------------------
 * L8223 ($8223, bank 0E): boss-zone init then loop.
 * ROM: jsr L81DE (mm2_spawn_masked_set_l81de), then fall-through to L8226.
 * Called on zone == $0C entry.
 * ---------------------------------------------------------------------------*/
void mm2_boss_zone_init_l8223(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io,
                               const MM2GameFrameCallbacks *cbs,
                               const uint8_t *zone_bank_0e_16k,
                               size_t zone_bank_0e_len,
                               const uint8_t *zone_bank_0d_16k,
                               size_t zone_bank_0d_len,
                               const uint8_t *src_bank_0b_16k,
                               size_t src_bank_0b_len)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* jsr L81DE: boss scene init (spawn boss projectile pattern) */
    mm2_spawn_masked_set_l81de(frame, nmi, cbs);

    /* fall-through to L8226 */
    mm2_boss_zone_loop_l8226(frame, nmi, nmi_io, cbs,
                              zone_bank_0e_16k, zone_bank_0e_len,
                              zone_bank_0d_16k, zone_bank_0d_len,
                              src_bank_0b_16k, src_bank_0b_len);
}

/* ===========================================================================
 * Batch 16: bank 0C audio engine functions
 * Source: third_party/mm2_lsmmega/audio/engine.asm
 * ZP layout (from third_party/mm2_lsmmega/ram/ram.asm):
 *   zaudio_header=$E0  zsfx_channel=$E1  ztrack_pointers=$E2/$E3
 *   zplayback_flag=$E4 zaudio_E5=$E5     zsfx_apu_reg_index=$E6
 *   zmusic_playmultispeed=$E7            zaudio_ram_pointers=$EC/$ED
 *   zmusic_channel=$EE zundo_sfx_channel=$EF
 *   zsfx_pointers=$F0/$F1 zsfx_frame=$F2 zsfx_loop=$F3
 *   zaudio_F4=$F4  zaudio_F5=$F5
 *   aaudio_ram=$0500  amodulation_pointers=$057C/$057D
 *
 * obj_00f0[0..5] = $F0-$F5 (dual-use: object kill markers / audio scratch).
 * audio_ram_0500[0x7C:0x7D] = amodulation_pointers ($057C/$057D).
 * APU register writes ($4000/$4001/$4015) are no-ops in the C model.
 * =========================================================================*/

/* bank-0C audio engine is now its own TU: src/core/mm2_audio.c */


/* ==========================================================================
 * Batch 17: LC4CD ($C4CD, fixed bank) — stage boundary + VRAM init
 *
 * Zone bank: 16 KB buffer mapped at CPU $8000–$BFFF.
 *   offset = cpu_addr - 0x8000
 *
 * Table layout in zone bank:
 *   $BB06[y] = scroll_x_hi / x-page-0
 *   $BB0C[y] = tile_right = tile_left
 *   $BB12[y] = tile_down  = tile_up
 *   $BB18[y] = tile_ptr_hi
 *   $BB1E[y] = tile_ptr_lo
 *   $BB24[y] = tile_ptr2_hi
 *   $BB2A[y] = tile_ptr2_lo
 *   $BB30[y] = stage_variant
 *   $BB36[y] = arena_left_bound
 *   $BB3C[y] = arena_right_bound
 *   $B460[B0..B0+11] = 6 × (page_hi, bank_id) pairs for PPU upload
 * ==========================================================================*/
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
)
{
    unsigned int i;
    unsigned int j;

    if (frame == NULL) { return; }

    /* ── Load $BB06-$BB3C table entries into frame fields ──────────────── */
    if (zone_bank_16k != NULL && zone_bank_len >= 0x4000u) {
        size_t y  = (size_t)room_index_b0;
        size_t b6 = 0x3B06u + y;
        size_t bc = 0x3B0Cu + y;
        size_t b2 = 0x3B12u + y;
        size_t b8 = 0x3B18u + y;
        size_t be = 0x3B1Eu + y;
        size_t b4 = 0x3B24u + y;
        size_t ba = 0x3B2Au + y;
        size_t b0 = 0x3B30u + y;
        size_t b6b = 0x3B36u + y;
        size_t bbc = 0x3B3Cu + y;

        uint8_t v;

        v = (b6  < zone_bank_len) ? zone_bank_16k[b6]  : 0u;
        frame->z20_scroll_x_hi        = v;
        frame->obj_x_page_0440[0]     = v;

        v = (bc  < zone_bank_len) ? zone_bank_16k[bc]  : 0u;
        frame->z48_tile_right         = v;
        frame->z49_tile_left          = v;

        v = (b2  < zone_bank_len) ? zone_bank_16k[b2]  : 0u;
        frame->z4c_tile_down          = v;
        frame->z4d_tile_up            = v;

        frame->z17_tile_ptr_hi        = (b8  < zone_bank_len) ? zone_bank_16k[b8]  : 0u;
        frame->z16_tile_ptr_lo        = (be  < zone_bank_len) ? zone_bank_16k[be]  : 0u;
        frame->z19_tile_ptr2_hi       = (b4  < zone_bank_len) ? zone_bank_16k[b4]  : 0u;
        frame->z18_tile_ptr2_lo       = (ba  < zone_bank_len) ? zone_bank_16k[ba]  : 0u;
        frame->z38_stage_variant      = (b0  < zone_bank_len) ? zone_bank_16k[b0]  : 0u;
        frame->z14_arena_left_bound   = (b6b < zone_bank_len) ? zone_bank_16k[b6b] : 0u;
        frame->z15_arena_right_bound  = (bbc < zone_bank_len) ? zone_bank_16k[bbc] : 0u;
    }

    /* ── Call mm2_table_copy_lcb64 (LCB64) with z38 and zone bank ──────── */
    mm2_table_copy_lcb64(frame->z38_stage_variant,
                          zone_bank_16k, zone_bank_len,
                          out_036f, out_0370, out_0371,
                          out_0373, out_0374, out_0375);

    /* ── PPU upload: 6 × 256-byte pages from $B460[set_off..set_off+11] ── */
    /* ROM (fixed_bank LC4CD ~LC51B): ldx $38 (z38); jsr LCB64 → returns
     * Y = $B42C[z38] = set_off; the 12-byte read loop then indexes
     * $B460[set_off..set_off+11] as 6 × (page_hi, bank_id) pairs.  The CHR
     * descriptor table is keyed by the sprite-SET offset ($B42C[z38]), NOT the
     * raw room index — those coincide only when $B42C[z38] == room (e.g. room 0
     * of most zones, z38 = 0, set_off = 0).  For every other room (and zones 2
     * and 7 even at room 0) they differ, so indexing by room_index_b0 uploaded
     * the wrong 6 CHR pages (garbled/blank enemies). */
    if (zone_bank_16k != NULL && zone_bank_len >= 0x4000u &&
        read_byte != NULL && ppu_data_write != NULL) {
        size_t soff = (size_t)0x342Cu + (size_t)frame->z38_stage_variant;
        uint8_t set_off = (soff < zone_bank_len) ? zone_bank_16k[soff] : 0u;
        for (i = 0u; i < 6u; ++i) {
            size_t   base    = 0x3460u + (size_t)set_off + (size_t)(i * 2u);
            uint8_t  page_hi = (base     < zone_bank_len) ? zone_bank_16k[base]     : 0u;
            uint8_t  bank_id = (base + 1u < zone_bank_len) ? zone_bank_16k[base + 1u] : 0u;
            for (j = 0u; j < 256u; ++j) {
                uint8_t val = read_byte(bank_id,
                                        (uint16_t)(((uint16_t)page_hi << 8) + (uint16_t)j),
                                        read_user);
                ppu_data_write(ppu_user, val);
            }
        }
    }

    /* ── $C551: lda $B0 / cmp #$02 / bne / jsr L9115 ───────────────────────
     * L9115 is the ZONE PALETTE OVERRIDE, and it is the second half of a pair:
     * $C4BA has just reloaded all 98 bytes of $0354-$03B5 (LC427's frame count
     * and step speed, the 32-byte live palette, and the four animation rows)
     * straight from the stage config, and L9115 then patches the handful of
     * bytes the zone wants different.  This call used to pass nmi == NULL, so
     * the patch landed only in the frame-side obj_pattern_* shadows -- which
     * nothing uploads -- while the raw config bytes stayed on screen.  On
     * fullPlay2 that left Bubble Man's corridor (zone 3: $0356[9..11] =
     * 21 01 0F) showing the config's 11 11 11 for 467 frames, until the next
     * room load happened to agree. */
    if (room_index_b0 == 2u) {
        mm2_pattern_fanout_l9115(frame, nmi);
    }
}

/* ======================================================================
 * Batch 18: bank 0E stage-init sub-entry points
 * L8088 / L808C / L8091 / L8076 / L8072
 * ====================================================================== */

void mm2_l8088_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user)
{
    uint8_t i;
    if (!frame) return;
    /* L808C loop: ldx #$0A / lda #$1C / sta $9C,x / dex / bpl L808C
     * Fills z9b_energy_table[1..11] (ZP $9C-$A6) with 0x1C. */
    for (i = 0u; i <= 10u; ++i) {
        frame->z9b_energy_table[i + 1u] = 0x1Cu;
    }
    memset(frame->port_wpn_energy, 0x1C, sizeof frame->port_wpn_energy);   /* port: 12-18 */
    /* Fall through to L8091. */
    mm2_l8091_bank0e(frame, nmi, user);
}

void mm2_l8091_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user)
{
    uint8_t i;
    if (!frame) return;
    /* stx $B0: room_index = (z2a & $08) ? 3 : 0 */
    frame->zb0_room_index = (frame->z2a_zone & 0x08u) ? 3u : 0u;
    if (frame->port_start_checkpoint != 0u) {        /* port debug entry */
        frame->zb0_room_index = (uint8_t)(frame->port_start_checkpoint - 1u);
    }
    /* sta $0140,x with x from 31 to 0: fills $0140-$015F with $14.
     * $0140-$014F = obj_respawn_tgt_0140[0..15]
     * $0150-$015F = obj_0150[0..15] */
    for (i = 0u; i < 16u; ++i) {
        frame->obj_respawn_tgt_0140[i] = 0x14u;
    }
    for (i = 0u; i < 16u; ++i) {
        frame->obj_0150[i] = 0x14u;
    }
    /* sta $BC: clear boss-alive flag */
    frame->zbc_boss_flag = 0u;
    /* L80AB: mm2_stage_init_l80ab IS lifted (and $45/$46 exist as
     * z45_dir_toggle_a / z46_dir_toggle_b), but this MM2SimpleFn re-entry
     * lacks the stage_code/zone-bank/read_byte/ppu_write context that
     * mm2_stage_init_l80ab requires, so it is not invoked here. The primary
     * reset path (mm2_reset_l8000) calls mm2_stage_init_l80ab directly with
     * full context. */
    (void)nmi;
    (void)user;
}

void mm2_l8076_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user)
{
    if (!frame) return;
    /* ROM L8076: jsr LC565 -> bank 0D L8000 (jmp L8015 = mm2_stage_select_l8015).
     * The target IS lifted; it is not invoked from this MM2SimpleFn re-entry
     * (the stage-clear/ending callback) because this signature lacks the
     * nmi_io/read_byte/zone-bank context mm2_stage_select_l8015 requires.
     * The primary reset path (mm2_reset_l8000) calls it directly. */
    /* L8079: conditional dispatch on z2a_zone */
    if (frame->z2a_zone >= 8u) {
        /* ROM L8079: jsr LC071 -> bank 0D L8006 (jmp L9678 = mm2_boss_intro_l9678).
         * Target lifted; omitted here for the same signature/context reason;
         * mm2_reset_l8000 invokes it directly on the primary path. */
        if (frame->z2a_zone >= 9u) {
            mm2_l8091_bank0e(frame, nmi, user);
            return;
        }
        /* z2a == 8: falls through to L8088 */
    }
    mm2_l8088_bank0e(frame, nmi, user);
}

void mm2_l8072_bank0e(MM2FrameState *frame, MM2ResetNmiState *nmi, void *user)
{
    if (!frame) return;
    frame->za8_boss_ctr = 3u;           /* lda #$03 / sta $A8 */
    mm2_l8076_bank0e(frame, nmi, user); /* fall through to L8076 */
}

/* ======================================================================
 * Batch 19: L80AB — stage-entry initialization + game-loop dispatch
 * ====================================================================== */

void mm2_stage_init_l80ab(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs,
    const uint8_t *stage_code_16k,     size_t stage_code_len,
    const uint8_t *zone_data_bank_16k, size_t zone_data_bank_len,
    MM2StageInitReadByteFn read_byte,  void *read_user,
    MM2PpuDataWriteFn ppu_data_write,  void *ppu_user,
    const uint8_t *zone_bank_0d_16k,  size_t zone_bank_0d_len,
    const uint8_t *src_bank_0b_16k,   size_t src_bank_0b_len)
{
    uint8_t  fd;
    uint8_t  i;
    uint8_t  buf366[4]; /* local scratch for mm2_ld2ed ($0366[1..3]) */
    int8_t   xb;
    unsigned int zk;    /* zone-bank materialization index */
    static uint8_t s_zone_bank_window[0x4000]; /* SDL zone-bank bridge */

    if (frame == NULL) { return; }

    /* Host-bridge wiring: the SDL frontend selects the active zone *inside*
     * mm2_reset_l8000 and therefore cannot pre-supply a raw 16KB zone-data-bank
     * pointer — it passes zone_data_bank_16k = NULL and threads byte access via
     * read_byte instead.  Materialize the bank-(z2a&7) $8000-$BFFF window once
     * (mirrors the ROM's bankswitch to that PRG bank) so every zone-bank
     * consumer below sees the real stage data: the column fill (nametable),
     * LC4CD (scroll/tile-pointer frame fields + $0A00 CHR pages) and the intro
     * descent loop.  Callers that already supply a pointer (the gameplay
     * harness) skip this and are unaffected. */
    if (zone_data_bank_16k == NULL && read_byte != NULL) {
        uint8_t zbank = mm2_zone_data_bank(frame);
        for (zk = 0u; zk < 0x4000u; ++zk) {
            s_zone_bank_window[zk] =
                read_byte(zbank, (uint16_t)(0x8000u + zk), read_user);
        }
        zone_data_bank_16k = s_zone_bank_window;
        zone_data_bank_len = 0x4000u;
    }

    /* ── L80AB: direction toggles + PPU ctrl/mask ─────────────────────── */
    frame->z46_dir_toggle_b = 0u;          /* lda #$00 / sta $46 */
    frame->z45_dir_toggle_a = 0x40u;       /* lda #$40 / sta $45 */
    if (nmi != NULL) {
        /* The preceding enabled NMI reaches D0C6 before L80AB masks it -- but
         * a host that centralizes the step in LC07F (io->advance_prng) has
         * ALREADY taken it for this frame, and stepping again here double-steps
         * $4A.  Same guard as the two LC819 loop copies above; without it
         * fullPlay2 split at f5939 (ROM 04 -> 26, port 04 -> 26 -> 37) and the
         * wrong $4A picked a different enemy drop 85k frames later.
         * probe_lag agrees the ROM takes exactly one: `prng=1`. */
        if (cbs == NULL || cbs->nmi_io == NULL ||
            cbs->nmi_io->advance_prng == NULL) {
            frame->z4a_weapon_sub = (uint8_t)(
                (uint8_t)((frame->obj_x_lo_0480[0] ^ frame->z4a_weapon_sub) +
                          nmi->znmi_frame + 1u) >> 1u);
        }
        nmi->zppu_ctrl = 0x10u;            /* lda #$10 / sta $F7 / sta $2000 */
        nmi->zppu_mask = 0x06u;            /* lda #$06 / sta $F8 / sta $2001 */
    }

    /* The ROM's disabled-render CHR/nametable transfer spans several PPU frames
     * before the L80AB state writes become visible.  The host completes those
     * bulk copies atomically, so spend the frames here -- but they are FORCED
     * BLANK frames: NMI is off (zppu_ctrl was just set to $10 above), so the
     * ROM runs no NMI body at all for them.  Counting $C427 executions per ROM
     * frame on bubbleman shows exactly that: LC427 runs once per frame
     * everywhere except f760-768, where it runs ZERO times, and resumes cleanly
     * on f769 with $44 = 1.
     *
     * Running full frame syncs here (with $1C patched back afterwards) kept $1C
     * right but stepped LC427's palette-animation phase 4 times too many.  The
     * stage palette config loads at f764 ($0354=3, $0355=4), so the port began
     * cycling ~5 frames early and stayed out of phase for the whole stage --
     * BG palette 3 wrong from f767 onward, and, once L998D correctly writes
     * only animation frames 0..2, BG palette 2 as well. */
    for (i = 0u; i < 4u; ++i) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* ── jsr LC45D: CHR + OAM pattern + palette init ─────────────────── */
    mm2_vram_init_lc45d_bank(frame->z2a_zone, mm2_zone_data_bank(frame),
                        read_byte, read_user,
                        NULL, 0u,   /* chr_out = NULL: skip CHR write */
                        NULL, 0u,   /* out_0354 = NULL: skip OAM pattern copy */
                        nmi, nmi_io);

    /* ── lda #$1C / sta $06C0 ─────────────────────────────────────────── */
    frame->obj_spawn_06c0[0] = 0x1Cu;

    /* ── lda #$00 / sta $AA / sta $A9 ────────────────────────────────── */
    frame->z9b_energy_table[15] = 0u;  /* $AA */
    frame->z9b_energy_table[14] = 0u;  /* $A9 */
    /* $A9 is also the equipped-weapon slot the rest of the engine reads; the
     * energy-table[14] alias alone left it stale (kept the last stage's
     * sub-weapon pose + energy bar after a stage change). */
    frame->za9_sub_weapon_slot  = 0u;  /* $A9 → buster */

    /* ── jsr LD2ED: sprite palette 0 = the equipped weapon's colours ──── */
    buf366[0] = 0u;
    mm2_ld2ed(frame->z9b_energy_table[14], buf366); /* z_a9 = 0 (just cleared) */
    /* $0366[1..3] is the LIVE sprite palette 0; buf366 alone never reached the
     * PPU, so Mega Man kept the previous stage's body colours until the next
     * weapon switch. */
    if (nmi != NULL) {
        uint8_t bi;
        for (bi = 1u; bi < 4u; ++bi) {
            nmi->pal_out_0356[16u + bi]       = buf366[bi];
            nmi->nmi_palette_stream[16u + bi] = buf366[bi];
        }
    }

    /* ── jsr LC4CD: zone table load ──────────────────────────────────── */
    {
        MM2PpuDataWriteFn lc4cd_ppu_w = ppu_data_write;
        void             *lc4cd_ppu_u = ppu_user;
        /* ROM LC4CD sets PPU addr $0A00 (`lda #$0A / sta $2006 / lda #$00 /
         * sta $2006`) then streams 6 CHR pages to $2007.  When the host wired
         * PPU writes through nmi_io but threaded no explicit ppu_data_write
         * (the SDL path), point the host PPU at $0A00 and route the page
         * stream there so the stage's $0A00-$0FFF tiles reach the host. */
        if (lc4cd_ppu_w == NULL && nmi_io != NULL &&
            nmi_io->ppu_addr_write != NULL && nmi_io->ppu_data_write != NULL) {
            nmi_io->ppu_addr_write(nmi_io->user, 0x0Au); /* $2006 hi → $0A */
            nmi_io->ppu_addr_write(nmi_io->user, 0x00u); /* $2006 lo → $00 ($0A00) */
            lc4cd_ppu_w = nmi_io->ppu_data_write;
            lc4cd_ppu_u = nmi_io->user;
        }
        /* ROM LC4CD → LCB64 also writes the SP2/SP3 sprite palette source
         * ($036F-$0375) for the starting room.  In the ROM $036F-$0375 live in
         * the $0356 palette buffer that LD0F5 uploads to $3F19-$3F1F every NMI;
         * the C model's upload buffer is nmi_palette_stream, so target its
         * indices [25..27]/[29..31] here (the ROM-faithful counterpart of the
         * retired sdl_stream_enemy_chr per-frame palette re-assert).  Scroll
         * transitions refresh it via mm2_stream_step_lcb0c's own LCB64 call. */
        uint8_t *pal = (nmi != NULL) ? nmi->nmi_palette_stream : NULL;
        mm2_stage_load_lc4cd(frame, nmi, frame->zb0_room_index,
                             zone_data_bank_16k, zone_data_bank_len,
                             read_byte, read_user,
                             lc4cd_ppu_w, lc4cd_ppu_u,
                             pal ? &pal[25] : NULL,
                             pal ? &pal[26] : NULL,
                             pal ? &pal[27] : NULL,
                             pal ? &pal[29] : NULL,
                             pal ? &pal[30] : NULL,
                             pal ? &pal[31] : NULL);
    }

    /* ── clear scroll/object/NMI state ───────────────────────────────── */
    frame->z1f_scroll_x_lo  = 0u;  /* sta $1F */
    frame->z1e_scroll_acc   = 0u;  /* sta $1E */
    frame->z22_scroll_phase = 0u;  /* sta $22 */
    frame->zb5_scroll_aux0  = 0u;  /* sta $B5 */
    frame->zb6_scroll_aux1  = 0u;  /* sta $B6 */
    frame->zb7_scroll_aux2  = 0u;  /* sta $B7 */
    frame->zb8_scroll_aux3  = 0u;  /* sta $B8 */
    frame->zb9_scroll_aux4  = 0u;  /* sta $B9 */
    frame->obj_x_hi_0460[0] = 0u;  /* sta $0460 */
    frame->obj_x_lo_0480[0] = 0u;  /* sta $0480 */
    if (nmi != NULL) {
        nmi->z43_pal_frame = 0u;   /* sta $43 */
        nmi->z44_pal_sub   = 0u;   /* sta $44 */
        nmi->zb1_stage     = 0u;   /* sta $B1 */
    }

    /* Port: Guts blocks an MM1 weapon removed come back (MM1's init_regular
     * reloads its special blocks) -- before the screen is drawn from them. */
    m1_sb_restore(frame);

    /* ── lda $20 / jsr L907D × 2 (fill two screen columns) ───────────── */
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_data_bank_16k, zone_data_bank_len,
                          frame->z20_scroll_x_hi);
    mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                          zone_data_bank_16k, zone_data_bank_len,
                          (uint8_t)(frame->z20_scroll_x_hi + 1u));

    /* ── lda #$20 / sta $1A ─────────────────────────────────────────── */
    frame->z1a_tile_col = 0x20u;

    /* ── jsr LCC6C: clear OAM buffer ─────────────────────────────────── */
    mm2_oam_clear_lcc6c(frame);

    /* ── enable PPU: $F8|=$1E, $F7|=$80 ──────────────────────────────── */
    /* These five still precede the enable below, so they are blanked as well:
     * together with the four above they are the ROM's nine-frame stage-load
     * window (bubbleman f760-768, where $C427 executes zero times). */
    for (i = 0u; i < 5u; ++i) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }
    if (nmi != NULL) {
        /* port_skip_entry_anim also HOLDS RENDERING OFF here.  Skipping the
         * 192-frame teleport-in left a dozen frames of stage-init's own syncs
         * still showing the room the gauntlet is about to warp out of; keeping
         * the screen blank until the arena runner turns rendering back on takes
         * the visible hub to exactly zero frames.  The gauntlet's arena entry
         * has its own fade, so nothing is lost by staying blank until then.
         * Zero (the stock game and every parity harness) enables rendering here
         * exactly as the ROM does. */
        if (frame == NULL || frame->port_skip_entry_anim == 0u) {
            nmi->zppu_mask |= 0x1Eu;   /* lda $F8 / ora #$1E / sta $F8 / sta $2001 */
        }
        nmi->zppu_ctrl |= 0x80u;   /* lda $F7 / ora #$80 / sta $F7 / sta $2000 */
        /* sta $1D = nmi->zppu_ctrl — tracked via zppu_ctrl; no separate field */
    }

    /* ── set gravity ($30=$40, $31=$00) ──────────────────────────────── */
    frame->z30_grav_lo = 0x40u;
    frame->z31_grav_hi = 0u;

    /* ── ldx $2A / lda L81D0,x / jsr LC051: push zone music track ─────── */
    /* Port: the sound domain follows the zone from here -- the zone is final
     * by now, and this push is the first of the stage (docs/MM1_PORT_PLAN.md
     * M2).  0 for every MM2 zone, so the stock game is untouched. */
    frame->port_audio_mm1 = mm2_zone_mm1_stage(frame);
    mm1_objects_reset(frame);      /* port: MM1 enemies restart at $B0 */
    if (stage_code_16k != NULL) {
        /* L81D0 is a BANK offset, so the index is 16-bit: truncating it to
         * uint8_t folded $1D0 down to $D0 and pushed a code byte as a track
         * id (zone 0: $ED instead of the table's $03, so no stage music at
         * all).  The OAM copy just below uses the untruncated form. */
        size_t track_off = (size_t)0x1D0u + (size_t)frame->z2a_zone;
        if (track_off < stage_code_len) {
            mm2_track_queue_push_lc051(frame, stage_code_16k[track_off]);
        }
    }

    /* ── copy L81BC[0..19] → oam_0200[0..19] ────────────────────────── */
    if (stage_code_16k != NULL) {
        for (i = 0u; i <= 19u; ++i) {
            if ((size_t)(0x1BCu + i) < stage_code_len) {
                frame->oam_0200[i] = stage_code_16k[0x1BCu + i];
            }
        }
    }

    /* ── 192-frame entry animation loop (LC07F per frame) ──────────────── */
    /* lda #$C0 / sta $FD → loop:
     *   y = ($FD & $08) ? $60 : $F8
     *   x = $10 down to 0 step -4: sta $0200,x
     *   jsr LC07F / dec $FD / bne loop */
    fd = 0xC0u;
    if (frame->port_skip_entry_anim == 0u) {
        do {
            uint8_t yv = (fd & 0x08u) ? 0x60u : 0xF8u;
            for (xb = 0x10; xb >= 0; xb -= 4) {
                frame->oam_0200[(uint8_t)xb] = yv;
            }
            mm2_frame_sync_lc07f(nmi, nmi_io, 0x0Eu);
            fd--;
        } while (fd != 0u);
    }


    /* ── jsr LCC6C: clear OAM after animation ────────────────────────── */
    mm2_oam_clear_lcc6c(frame);

    /* ── lda #$DF / sta $3B / lda #$04 / sta $3C ─────────────────────── */
    frame->z3b_phy_lo = 0xDFu;
    frame->z3c_phy_hi = 0x04u;

    /* ── jsr L9220: object/physics init ─────────────────────────────── */
    mm2_object_init_l9220(frame);

    /* ── jsr LC7B5: intro scroll loop ($BB00 stop cond, room_index_b0) ── */
    {
        const uint8_t *bb00 = NULL;
        size_t         bb00_len = 0u;
        uint8_t        bb00_buf[256];
        if (zone_data_bank_16k != NULL && zone_data_bank_len > 0x3B00u) {
            bb00     = zone_data_bank_16k + 0x3B00u;
            bb00_len = zone_data_bank_len - 0x3B00u;
        } else if (read_byte != NULL) {
            /* No raw zone-bank pointer (e.g. the SDL frontend, which selects
             * the zone *inside* mm2_reset_l8000 and cannot pre-supply it).
             * Read the $BB00 teleport-landing table from bank (z2a & 7) via
             * read_byte, mirroring the ROM's bankswitch + `lda $BB00,x`.
             * Without this the intro descent loop never reaches its target Y
             * and spins forever (Bug B). */
            unsigned k;
            uint8_t  zbank = mm2_zone_data_bank(frame);
            for (k = 0u; k < 256u; ++k) {
                bb00_buf[k] = read_byte(zbank, (uint16_t)(0xBB00u + k), read_user);
            }
            bb00     = bb00_buf;
            bb00_len = 256u;
        }
        mm2_intro_loop_lc7b5(frame, nmi, nmi_io, cbs,
                              bb00, bb00_len,
                              frame->zb0_room_index,
                              &frame->z3e_dist_lo,
                              &frame->z3f_dist_hi,
                              &frame->z42_facing_latch);

    }

    /* ── lda $2A / cmp #$0C: dispatch to boss zone or normal game loop ──
     * port_force_boss_loop diverts to LC808 (boss spawn + fight) for a mode
     * that means to enter a boss room directly; see its declaration. */
    if (frame->port_force_boss_loop != 0u) {
        if (getenv("MM2_GAUNTLET_LOG") != NULL) {
            static unsigned n80ab;
            fprintf(stderr, "gauntlet: arena room load #%u (boss override %02X)\n",
                    ++n80ab, frame->ga_boss_override);
        }
        /* Ask the boss loop to re-emit this room's own level objects.  Done
         * there rather than here because that is where the zone bank pointer
         * the emitter needs is in scope. */
        if (frame->ga_boss_override != 0u) {
            frame->ga_emit_room_objects = 1u;
        }

        /* NOTE, measured, so it is not retried: clearing the secondary pool here
         * does NOT bring the arena's own objects back.  The approach's enemies
         * are emitted AFTER this point, as the room streams, so the pool is
         * full again by the time the boss room wants slots.
         *
         * The real difference is above: L80AB's load settles the camera at the
         * checkpoint segment's START, several pages left of the boss, and this
         * branch then TELEPORTS it to the boss page.  The ROM scrolls there,
         * which emits each room's objects as its boundary is crossed and culls
         * the approach's enemies off-screen on the way.  A teleport does
         * neither, so the arena inherits the approach's objects and never
         * receives its own: Boobeam's room has $68 x4 and $57 x5 in the ROM
         * (its Crash walls) and neither here.  Fixing it means simulating the
         * approach -- running the scroll/emit pass up to the boss page -- not
         * clearing slots. */

        /* Draw the boss room's page and settle the camera on it.  L80AB's room
         * load above put us at the checkpoint segment's start, which for these
         * zones is several pages left of the boss; L907D is the ROM's own
         * draw-one-page call (L8423 uses it the same way for the ninth door). */
        if (frame->ga_room_page != 0u) {
            /* Draw the boss room's page.
             *
             * L80AB's room load settles the camera at the checkpoint segment's
             * START, several pages left of the boss, so this page has not been
             * drawn.  L907D is the ROM's own draw-one-page call (L8423 uses it
             * the same way for the ninth door).
             *
             * REMOVING THIS WAS A REGRESSION, and the way I convinced myself to
             * remove it is the part worth remembering: I measured "non-zero
             * tiles in the nametable" and read 953/960 without the fill versus
             * 828/960 with it, and concluded that drawing less was better.  But
             * GARBAGE TILES ARE ALSO NON-ZERO -- the fuller screen was a
             * screen full of wrong tiles.  A count is not a correctness check;
             * only comparing against the ROM's own bytes is. */
            /* TWO pages, not one -- the same pair L80AB fills above.
             *
             * The visible screen spans two nametable pages, and these fights
             * SCROLL: Guts Tank's dozer drives the camera into the next page.
             * Filling only the boss page left that neighbour undrawn, which
             * showed as a hard vertical seam with correct tiles on the left and
             * garbage everywhere the camera scrolled to -- visible in a
             * screenshot, and invisible to every state probe. */
            mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                                  zone_data_bank_16k, zone_data_bank_len,
                                  frame->ga_room_page);
            mm2_column_fill_l907d(frame, nmi, nmi_io, cbs,
                                  zone_data_bank_16k, zone_data_bank_len,
                                  (uint8_t)(frame->ga_room_page + 1u));
            frame->z20_scroll_x_hi       = frame->ga_room_page;
            frame->z1f_scroll_x_lo       = 0u;
            frame->z14_arena_left_bound  = frame->ga_room_page;
            frame->z15_arena_right_bound = frame->ga_room_page;
            frame->obj_x_page_0440[0]    = frame->ga_room_page;
            frame->obj_x_hi_0460[0]      = frame->ga_room_px;
            frame->obj_y_hi_04a0[0]      = frame->ga_room_py;
            frame->obj_flags_0420[0]     = 0xC0u;
            if (frame->ga_room_variant != 0u) {
                frame->z38_stage_variant = frame->ga_room_variant;
            }
        }
        /* Restore the sprite CHR a walked-in entry would have accumulated.
         * Must come after L80AB's VRAM init above, which would overwrite it. */
        if (cbs != NULL && cbs->ga_load_sprite_chr != NULL) {
            cbs->ga_load_sprite_chr(frame, nmi, cbs->user);
        }

        /* RENDERING ON.  port_skip_entry_anim suppressed L80AB's own
         * `zppu_mask |= $1E` above so the room could be built unseen, and
         * nothing on this path turned it back on -- the fight ran correctly
         * behind a blank screen (measured: zppu_mask=$06 at the boss loop,
         * damage taken, no tiles and no boss bar).  The arena path already does
         * this at the same point; this is the same line for the room path. */
        if (nmi != NULL) {
            nmi->zppu_mask |= 0x1Eu;
            nmi->zppu_ctrl |= 0x80u;
        }
        /* A Robot Master's own boss room (BOSS GAUNTLET, §12): his music as
         * L8F39 queues it on reaching the boss page ($0B), the boss and his
         * intro (LC808), then the stage's own loop for the fight -- the
         * shape of a real playthrough, where L8171 -> L8278 -> LC808 returns
         * into L8171.  (The Wily rooms keep their LC808-only entry.) */
        if (frame->ga_boss_override != 0u && frame->z2a_zone < 8u) {
            mm2_track_queue_push_lc051(frame, 0x0Bu);
        }
        if (frame->ga_boss_override != 0u && getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: mm2 boss room entered: zone %02X page $%02X $38=%02X "
                            "x=%02X y=%02X scroll=%02X (%s)\n",
                    frame->z2a_zone, frame->z20_scroll_x_hi, frame->z38_stage_variant,
                    frame->obj_x_hi_0460[0], frame->obj_y_hi_04a0[0], frame->z1f_scroll_x_lo,
                    (frame->z2a_zone < 8u) ? "his stage's boss room" : "a Wily boss room");
        }
        mm2_zone_load_loop_lc808(frame, nmi, nmi_io, cbs,
                                 zone_data_bank_16k, zone_data_bank_len);
        if (frame->ga_boss_override != 0u && getenv("MM2_GAUNTLET_LOG") != NULL) {
            fprintf(stderr, "gauntlet: mm2 boss live, bar %u ($B1=%02X)\n",
                    (unsigned)frame->obj_spawn_06c0[1], nmi->zb1_stage);
        }
        if (frame->ga_boss_override != 0u && frame->z2a_zone < 8u) {
            frame->z37_boss_dir = 0u;                  /* L82C8, after LC808 */
            mm2_zone_game_loop_l8171(frame, nmi, nmi_io, cbs,
                                     zone_data_bank_16k, zone_data_bank_len,
                                     zone_bank_0d_16k, zone_bank_0d_len,
                                     src_bank_0b_16k, src_bank_0b_len);
        }
    } else if (frame->z2a_zone == 0x0Cu) {
        mm2_boss_zone_init_l8223(frame, nmi, nmi_io, cbs,
                                 zone_data_bank_16k, zone_data_bank_len,
                                 zone_bank_0d_16k, zone_bank_0d_len,
                                 src_bank_0b_16k, src_bank_0b_len);
    } else {
        mm2_zone_game_loop_l8171(frame, nmi, nmi_io, cbs,
                                 zone_data_bank_16k, zone_data_bank_len,
                                 zone_bank_0d_16k, zone_bank_0d_len,
                                 src_bank_0b_16k, src_bank_0b_len);
    }
}

/* ── Batch 27: L8000 bank $0E reset/startup entry point ─────────────────── */

/* -------------------------------------------------------------------------
 * L8000 ($8000, bank $0E): NES reset-vector handler / game startup.
 *
 * ROM: $8000 sei / ldx#$FF txs / vblank-wait (L8006 PPU $2002 loop x2) /
 *   zero $0000-$07FF / MMC1 serial bankswitch init for bank $0E.
 *   lda #$03 sta $A8  (za8_boss_ctr = 3)
 *   lda #$00 sta $A7  (za7_ending = 0)
 *   [LC557 loop] do { jsr LC557 } while ($BE != 0)
 *   lda $9A cmp #$FF bne L8072
 *     else: lda #$08 sta $2A  bne L8079  (z2a = 8, skip stage select)
 *   L8072: lda #$03 sta $A8  (boss counter = 3 again)
 *   L8076: jsr LC565         (switch to bank 0D, call L8000 = mm2_stage_select_l8015)
 *   L8079: lda $2A cmp #$08 bcc L8088
 *          jsr LC071         (switch to bank 0D, call L8006 = mm2_boss_intro_l9678)
 *          lda $2A cmp #$09 bcs L8091
 *   L8088: fill z9b_energy_table[1..11] with $1C
 *   L8091: zb0_room_index = (z2a & 8) ? 3 : 0
 *          fill obj_respawn_tgt_0140[0..15] + obj_0150[0..15] with $14
 *          zbc_boss_flag = 0
 *   L80AB: mm2_stage_init_l80ab (entry animation + game-loop dispatch)
 *
 * Phase 0 hardware init is no-op in C model.
 * Banking trampolines (LC557, LC565, LC071) are called via their direct C
 * targets (title_step callback / mm2_stage_select_l8015 / mm2_boss_intro_l9678).
 * -------------------------------------------------------------------------*/
void mm2_reset_l8000(
    MM2FrameState *frame,
    MM2ResetNmiState *nmi,
    const MM2ResetNmiIO *nmi_io,
    const MM2GameFrameCallbacks *cbs,
    MM2TitleMenuStepFn title_step,
    void *title_user,
    uint8_t joy1,
    const uint8_t *stage_code_16k,     size_t stage_code_len,
    const uint8_t *zone_data_bank_16k, size_t zone_data_bank_len,
    MM2StageInitReadByteFn read_byte,  void *read_user,
    MM2PpuDataWriteFn ppu_data_write,  void *ppu_user,
    const uint8_t *zone_bank_0d_16k,  size_t zone_bank_0d_len,
    const uint8_t *src_bank_0b_16k,   size_t src_bank_0b_len,
    uint8_t *chr_out, size_t chr_out_len)
{
    uint8_t i;

    if (frame == NULL) { return; }

    /* $804E: lda #$03; sta $A8 — boss entry-anim counter */
    frame->za8_boss_ctr = 3u;
    /* $8050: lda #$00; sta $A7 — clear game-ending flag */
    frame->za7_ending = 0u;

    /* $8056–$8061: LC557 loop — title screen (one step per NMI frame).
     * ROM: L805F: jsr LC557 / lda $BE / bne L805F
     * C model: call title_step() each iteration; loop while return != 0. */
    if (title_step != NULL) {
        while (title_step(title_user, nmi, joy1) != 0u) {
            /* each call is one NMI frame of the title screen */
        }
    }

    /* $8062: lda $9A; cmp #$FF; bne L8072
     * If z9a == $FF (all bosses defeated), set z2a = 8 directly.
     * Otherwise, set boss counter and call stage-select (LC565/L8015). */
    if (frame->z9a_weapon_lo != 0xFFu) {
        /* L8072: lda #$03; sta $A8 (reset boss counter for stage-select) */
        frame->za8_boss_ctr = 3u;
        /* L8076: jsr LC565 → bank 0D L8000 = jmp L8015 = mm2_stage_select_l8015
         * Stage-select runs a menu loop (exits immediately if nmi=NULL).
         * read_byte/read_user thread the ROM access needed to write the
         * bank-$0B stage-select nametable (LC628).  zone_bank_0d supplies the
         * boss-appear sprite OAM descriptors ($8xxx in bank 0D) that
         * mm2_boss_show_l811d → boss_pan/textscroll → boss_anim_oam read. */
        mm2_stage_select_l8015(frame, nmi, nmi_io, read_byte, read_user,
                               zone_bank_0d_16k, zone_bank_0d_len,
                               chr_out, chr_out_len);
    } else {
        /* All bosses defeated: force zone 8 (Wily castle entry) */
        frame->z2a_zone = 0x08u;    /* lda #$08; sta $2A */
    }

    /* Port hook (NOT a lift): the one seam where a mode can pick the zone for
     * itself, after the $9A dispatch and before L8079 reads z2a.  NULL for the
     * stock game and every parity harness. */
    if (cbs != NULL && cbs->stage_zone_override != NULL) {
        cbs->stage_zone_override(frame, nmi, cbs->user);
    }

    /* L8079: if z2a >= 8, call LC071 → bank 0D L8006 = jmp L9678 = boss intro.
     * port_skip_wily_intro is a port flag (zero for the stock game) that lets a
     * mode enter a Wily zone without the cutscene -- see its declaration. */
    if (frame->z2a_zone >= 8u && frame->port_skip_wily_intro == 0u) {
        /* The ROM's boss-intro CHR upload blocks the main loop ~5 frames with
         * $1C frozen; let the host present those skipped render-off frames so
         * $1C stays aligned (the LC071 stage-transition path does this via its
         * own present_renderoff — this covers the initial password/all-cleared
         * entry, which reaches L9678 directly here rather than through L8079). */
        if (cbs != NULL && cbs->wily_intro_hold != NULL) {
            cbs->wily_intro_hold(frame, nmi, cbs->user);
        }
        /* jsr LC071 → mm2_boss_intro_l9678 (returns early if nmi=NULL). */
        mm2_boss_intro_l9678(frame, nmi, nmi_io, cbs,
                              zone_bank_0d_16k, zone_bank_0d_len,
                              read_byte, read_user, chr_out, chr_out_len);
    }

    /* L8088: if z2a < 9, fill energy table with $1C.
     * (z2a >= 9 skips L8088 via bcs L8091 in ROM.) */
    if (frame->z2a_zone < 9u) {
        for (i = 0u; i <= 10u; ++i) {
            frame->z9b_energy_table[i + 1u] = 0x1Cu;
        }
        memset(frame->port_wpn_energy, 0x1C, sizeof frame->port_wpn_energy);   /* port */
    }

    /* L8091: room index + spawn table + boss flag */
    frame->zb0_room_index = (frame->z2a_zone & 0x08u) ? 3u : 0u;
    if (frame->port_start_checkpoint != 0u) {        /* port debug entry */
        frame->zb0_room_index = (uint8_t)(frame->port_start_checkpoint - 1u);
    }
    for (i = 0u; i < 16u; ++i) {
        frame->obj_respawn_tgt_0140[i] = 0x14u;
        frame->obj_0150[i]             = 0x14u;
    }
    frame->zbc_boss_flag = 0u;

    /* L80AB: full stage-entry initialisation and game-loop dispatch. */
    mm2_stage_init_l80ab(frame, nmi, nmi_io, cbs,
                         stage_code_16k,     stage_code_len,
                         zone_data_bank_16k, zone_data_bank_len,
                         read_byte, read_user, ppu_data_write, ppu_user,
                         zone_bank_0d_16k,   zone_bank_0d_len,
                         src_bank_0b_16k,    src_bank_0b_len);
}

/* ======================================================================
 * Batch 20: L8C3E / L9563 / L9A10 — bank 0B boss phase, scroll, hit-phase
 * ====================================================================== */

/* $037B = obj_pattern_0376[5] (index 5 within the 16-byte fanout buffer).
 * ($0366 used to have a Z0366_IDX define beside this one; it is written only
 * through mm2_pal_0366_set now -- see that function for why.) */
#define Z037B_IDX  5u     /* obj_pattern_0376[5]  = $037B */

/* Static ROM table at L8CB5 in bank 0B.  L8C3E copies 3 entries from
 * indices (x, x+2, x+4) to $037B[0..2] where x = 0 (z46→0) or 1 (z46→$40). */
static const uint8_t k_l8cb5_dir_table[6] = {
    0x10u, 0x10u,   /* indices 0,1 */
    0x10u, 0x15u,   /* indices 2,3 */
    0x15u, 0x10u    /* indices 4,5 */
};

/* Shared boss-death tail code at L9625 / L9653.
 * Called by mm2_boss_scroll_l9563 (on hitscan hit) and
 * mm2_boss_hit_phase_l9a10 (via jmp L9625 tail-call). */
static void boss_death_tail_l9625(MM2FrameState *frame,
                                   MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const MM2GameFrameCallbacks *cbs)
{
    /* L9625 */
    nmi->pal_frame_count_0354  = 0u;
    nmi->pal_step_speed_0355   = 0u;
    frame->zb2_step_timer      = 0x0Du;
    frame->obj_yvel_lo_0660[1] = 0u;
    frame->obj_yvel_hi_0640[1] = 0u;
    frame->obj_xvel_lo_0620[1] = 0u;
    frame->obj_xvel_hi_0600[1] = 0u;
    nmi->z05aa_obj_dead++;
    nmi->zb1_stage = 0x07u;
    /* fall through to L9653 */
    frame->obj_flags_0420[1] = nmi->z05a7_obj_hi;
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);
    frame->obj_flags_0420[1] = 0x83u;
}

/* LA231-style search: find secondary object matching type_a, starting at
 * from_y and scanning downward.  Returns slot index (found) or 0xFF (not found).
 * In 6502 terms: carry clear = found, carry set = not found. */
static uint8_t find_secondary_from(const MM2FrameState *frame,
                                    uint8_t type_a,
                                    int8_t  from_y)
{
    int8_t y = from_y;
    while (y >= 0) {
        if (frame->obj_2_type_0410[(uint8_t)y] == type_a &&
            (frame->obj_hp_0430[(uint8_t)y] & 0x80u)) {
            return (uint8_t)y;
        }
        y--;
    }
    return 0xFFu;
}

/* ---------------------------------------------------------------------------
 * L8C3E ($8C3E, bank 0B): boss oscillation phase tick.
 * ---------------------------------------------------------------------------*/
void mm2_boss_phase_l8c3e(MM2FrameState *frame, MM2ResetNmiState *nmi,
                            const MM2ResetNmiIO *nmi_io,
                            const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* lda #$0F / sta $0366 */
    mm2_pal_0366_set(frame, nmi, 0x0Fu);

    /* 16-bit increment: $05A7 (lo) / $05A9 (hi) */
    {
        uint8_t lo = (uint8_t)(nmi->z05a7_obj_hi + 1u);
        uint8_t carry = (lo == 0u) ? 1u : 0u;
        uint8_t hi = (uint8_t)(nmi->z05a9_obj_lo + carry);
        nmi->z05a7_obj_hi = lo;
        nmi->z05a9_obj_lo = hi;

        /* beq L8C90: skip oscillation if hi byte is zero (still building up) */
        if (hi != 0u) {
            /* cmp #$77 / bne L8C90: trigger only when lo == $77 */
            if (lo == 0x77u) {
                /* reset counter */
                nmi->z05a7_obj_hi = 0u;
                nmi->z05a9_obj_lo = 0u;

                /* boss zone only ($2A != $0C → proceed; $2A == $0C → skip) */
                if (frame->z2a_zone != 0x0Cu) {
                    uint8_t  xi;
                    uint8_t  yi;
                    uint8_t  toggled;

                    /* lda #$30 / sta $0366 */
                    mm2_pal_0366_set(frame, nmi, 0x30u);

                    /* toggle z45 */
                    frame->z45_dir_toggle_a ^= 0x40u;
                    /* toggle z46; result determines table index */
                    toggled = (uint8_t)(frame->z46_dir_toggle_b ^ 0x40u);
                    frame->z46_dir_toggle_b = toggled;

                    /* xi = 0 if toggled == 0, else 1 */
                    xi = (toggled == 0u) ? 0u : 1u;

                    /* copy 3 entries (stride 2) from L8CB5 into $037B[0..2].
                     *
                     * $0376 is SPLIT: obj_pattern_0376[16] is $0376-$0385 and
                     * pal_table_0376[] is the SAME region as LC427's animation
                     * source (row 0 = $0376..$0385).  Writing only the frame
                     * shadow meant LC427 kept animating from the stage-config
                     * bytes and never saw this write, so the sparkle sat in the
                     * wrong slot of BG palette 1 for the whole stage: measured
                     * on targetedBugs, the ROM writes $037C=$15/$037D=$10 at
                     * f15448 and the port stayed at the config's $10/$15,
                     * putting $15 in entry 7 where the ROM has it in entry 6.
                     * 413 differing palette frames on that tape alone.  The
                     * other writer of $037B,x (mm2_boss_handlers.inc, the
                     * zone-$0A fill) already targets pal_table_0376. */
                    for (yi = 0u; yi < 3u; yi++) {
                        uint8_t v = k_l8cb5_dir_table[xi + yi * 2u];
                        frame->obj_pattern_0376[Z037B_IDX + yi] = v;
                        if (nmi != NULL) {
                            nmi->pal_table_0376[Z037B_IDX + yi] = v;
                        }
                    }
                }
            }
        }
    }

    /* L8C90: if z05a8_obj_bank != 0, call boss_update; else boss_contact */
    if (nmi->z05a8_obj_bank != 0u) {
        mm2_boss_update_la14f(frame, nmi, nmi_io, cbs);
    } else {
        bool hit = mm2_boss_contact_la146(frame, nmi, nmi_io, cbs);
        (void)hit;
        /* if z02 == 1 after contact, set immune timer */
        if (frame->z02_boss_hit == 1u) {
            nmi->z05a8_obj_bank = 0x12u;
        }
    }

    /* lda #$07 / sta $01 / lda #$0C / sta $02 / jsr LA2D4 */
    mm2_boss_wall_check_la2d4(frame, 0x07u, 0x0Cu);
}

/* ---------------------------------------------------------------------------
 * L9563 ($9563, bank 0B): boss scroll / secondary-object attack dispatch.
 * ---------------------------------------------------------------------------*/
void mm2_boss_scroll_l9563(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* dec $04E1 / beq L956B / jmp L9613 */
    frame->obj_state_04e0[1]--;
    if (frame->obj_state_04e0[1] != 0u) {
        goto L9613;
    }

    /* L956B: lda #$3F / sta $04E1 */
    frame->obj_state_04e0[1] = 0x3Fu;

    /* jsr LA209 */
    mm2_facing_dist_la209(frame);

    if (frame->z00_col_result >= 0x38u) {
        /* ── CLOSE PATH (z00 >= $38) ─── */
        uint8_t slot69;
        uint8_t y;
        uint8_t count;

        slot69 = mm2_find_secondary_la22d(frame, 0x69u);
        if (slot69 != 0xFFu) {
            frame->obj_size_04f0[slot69] = 1u;
        }

        /* search from y=15 downwards for type $34 (up to 2 times) */
        count = 2u;
        y = 0xFFu;
        {
            int8_t from = 15;
            while (from >= 0) {
                uint8_t found = find_secondary_from(frame, 0x34u, from);
                if (found == 0xFFu) {
                    /* not found: spawn new type $34 shot */
                    uint8_t slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x34u, cbs);
                    if (slot != 0xFFu) {
                        frame->obj_hp_0430[slot] = 0x87u;
                        frame->obj_2_y_hi_04b0[slot] =
                            (uint8_t)(frame->obj_2_y_hi_04b0[slot] + 0x30u);
                        frame->obj_hitbox_x_ref_0630[slot] = 0xC4u;
                        frame->obj_hitbox_mask_0610[slot]  = 0x01u;
                        frame->obj_hitbox_x_cmp_0650[slot] = 0x02u;
                        frame->obj_hitbox_y_cmp_0670[slot] = 0xD4u;
                    }
                    break;
                }
                y = found;
                count--;
                if (count == 0u) { break; }
                from = (int8_t)found - 1;
            }
        }
        (void)y;
    } else {
        /* ── FAR PATH (z00 < $38) ─── */
        uint8_t raw;
        uint8_t z_lo8;
        uint8_t z_hi9;
        uint8_t slot69;
        uint8_t slot;

        /* sec / lda $00 / sbc #$10 / bcs / lda #$00 */
        raw   = frame->z00_col_result;
        z_lo8 = (raw >= 0x10u) ? (uint8_t)(raw - 0x10u) : 0u;
        /* z_hi9 = (z_lo8 << 3) hi; z_lo8 = (z_lo8 << 3) lo */
        {
            uint16_t shifted = (uint16_t)((uint16_t)z_lo8 << 3u);
            z_hi9 = (uint8_t)(shifted >> 8u);
            z_lo8 = (uint8_t)(shifted & 0xFFu);
        }

        slot69 = mm2_find_secondary_la22d(frame, 0x69u);
        if (slot69 != 0xFFu) {
            frame->obj_size_04f0[slot69] = 0u;
        }

        slot = mm2_boss_shot_spawn_la352(frame, nmi, 0x35u, cbs);
        if (slot != 0xFFu) {
            frame->obj_hp_0430[slot] = 0x85u;
            frame->obj_2_y_hi_04b0[slot] =
                (uint8_t)(frame->obj_2_y_hi_04b0[slot] + 0x10u);
            frame->obj_hitbox_x_cmp_0650[slot] = 0x04u;
            frame->obj_hitbox_mask_0610[slot]  = z_hi9;
            frame->obj_hitbox_x_ref_0630[slot] = z_lo8;
            frame->obj_anim_06a0[1]            = 1u;
        }
    }

L9613:
    /* lda $06A1; bne L961B; sta $0681 */
    if (frame->obj_anim_06a0[1] == 0u) {
        frame->obj_draw_0680[1] = 0u;
    }

    /* L961B: lda #$0F / sta $0366 */
    mm2_pal_0366_set(frame, nmi, 0x0Fu);

    /* jsr LA59D / bcc L9648 */
    if (mm2_boss_hitscan_la59d(frame, nmi, cbs)) {
        /* hit path → boss-death tail (L9625) */
        boss_death_tail_l9625(frame, nmi, nmi_io, cbs);
        return;
    }

    /* L9648: lda $02 / cmp #$01 / bne L9653 */
    if (frame->z02_boss_hit == 1u) {
        mm2_pal_0366_set(frame, nmi, 0x30u);
    }

    /* L9653 */
    frame->obj_flags_0420[1] = nmi->z05a7_obj_hi;
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);
    frame->obj_flags_0420[1] = 0x83u;
}

/* ---------------------------------------------------------------------------
 * L9A10 ($9A10, bank 0B): boss hit-phase handler.
 * ---------------------------------------------------------------------------*/
void mm2_boss_hit_phase_l9a10(MM2FrameState *frame, MM2ResetNmiState *nmi,
                                const MM2ResetNmiIO *nmi_io,
                                const MM2GameFrameCallbacks *cbs)
{
    if (frame == NULL || nmi == NULL) { return; }

    /* lda #$0F / sta $0366 */
    mm2_pal_0366_set(frame, nmi, 0x0Fu);

    /* L9A15-L9A32: set the boss's per-weapon immunity bit ($0421 bit3) before
     * the hitscan, so LA65A's `lda $0421; and #$08; bne LA6B8` deflects the
     * shot instead of damaging.  The ROM reads $A9 (the equipped weapon):
     *
     *   9A15: lda $B1 / cmp #$04 / bcs 9A27
     *   9A1B: lda $A9 / cmp #$02 / beq 9A2D ; cmp #$05 / beq 9A2D / bne 9A35
     *   9A27: lda $A9 / cmp #$01 / bne 9A35
     *   9A2D: lda $0421 / ora #$08 / sta $0421
     *
     * This read z9b_energy_table[14] instead.  That IS $A9 -- the table spans
     * ZP $9B-$AA, so index 14 aliases the same byte -- but the port keeps TWO
     * separate C fields for it, and only za9_sub_weapon_slot is maintained;
     * z9b_energy_table[14] is written exactly once, to 0, at init.  So the
     * comparison was always false, the bit was never set, and the boss took
     * damage from every weapon it should have been immune to for the whole
     * fight.  Measured on fullDifficult f203533: the ROM has $0421=CB and
     * deflects at $A6C1; the port had C3, fell through to LA65A's threshold
     * path and took 3 damage ($06C1 1C -> 19). */
    {
        uint8_t a9 = frame->za9_sub_weapon_slot;   /* $A9 */
        bool set_flag;
        if (nmi->zb1_stage < 0x04u) {
            set_flag = (a9 == 0x02u || a9 == 0x05u);
        } else {
            set_flag = (a9 == 0x01u);
        }
        if (set_flag) {
            frame->obj_flags_0420[1] |= 0x08u;
        }
    }

    /* jsr LA59D / bcc L9A7D */
    if (mm2_boss_hitscan_la59d(frame, nmi, cbs)) {
        /* hit path */
        if (nmi->zb1_stage < 0x04u) {
            /* first hit: set stage to 4, clear velocity/state */
            nmi->zb1_stage           = 0x04u;
            nmi->z05ab_boss_seq      = 0x0Cu;
            frame->obj_xvel_hi_0600[1] = 0u;
            frame->obj_xvel_lo_0620[1] = 0u;
            frame->obj_state_04e0[1]   = 0u;
            /* beq L9A88 (always, since we just stored 0) */
            goto L9A88;
        } else {
            /* subsequent hit: slot init + type-$56 secondary spawn */
            uint8_t slot;
            mm2_boss_slot_init_la10c(frame, 0x74u);
            frame->obj_x_hi_0460[1] =
                (uint8_t)(frame->obj_x_hi_0460[1] + 0x28u);
            frame->obj_y_hi_04a0[1]  = 0x57u;
            frame->obj_state_04e0[1] = 0u;
            slot = mm2_find_secondary_la22d(frame, 0x56u);
            if (slot != 0xFFu) {
                frame->obj_hp_0430[slot] = 0u;   /* lda #$00 / sta $0430,y */
            }
            /* jmp L9625 */
            boss_death_tail_l9625(frame, nmi, nmi_io, cbs);
            return;
        }
    }

    /* L9A7D: no hit */
    if (frame->z02_boss_hit == 1u) {
        /* lda #$30 / sta $0366 */
        mm2_pal_0366_set(frame, nmi, 0x30u);
    }

L9A88:
    /* jsr L91A4 */
    mm2_boss_velocity_l91a4(frame, nmi, nmi_io, cbs);
}

#undef Z037B_IDX

/* ======================================================================
 * Batch 21: callback-dispatch stubs for bank-0B/0D entry trampolines
 * L8003 (bank 0B), L8079/L800C/L800F/L8012 (bank 0D)
 * Each function models a ROM entry trampoline that dispatches through
 * the appropriate MM2GameFrameCallbacks slot.
 * ====================================================================== */

/* L8003 ($8003, bank 0B): bankswitched zone/boss-phase dispatcher.
 * ROM: lda #$01/sta $2B; ldy $B3; lda $AA&1; jmp (L8047,y)/$9FD3/L8063.
 * C model: dispatch through zone_update_l8003 callback. */
void mm2_zone_update_l8003(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return; }
    if (cbs != NULL && cbs->zone_update_l8003 != NULL) {
        cbs->zone_update_l8003(frame, nmi, cbs->user);
    }
}

/* L8079 ($8079, bank 0D): stage-select / next-stage dispatcher.
 * ROM: called from LC1F0 after stage clear to select next stage.
 * C model: dispatch through stage_select_l8079 callback. */
void mm2_stage_select_l8079(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return; }
    if (cbs != NULL && cbs->stage_select_l8079 != NULL) {
        cbs->stage_select_l8079(frame, nmi, cbs->user);
    }
}

/* L800C ($800C, bank 0D): game-over entry trampoline.
 * ROM: jmp LB101 (game-over sequence).
 * C model: dispatch through game_ending_l800c callback. */
void mm2_game_over_l800c(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return; }
    if (cbs != NULL && cbs->game_ending_l800c != NULL) {
        (void)cbs->game_ending_l800c(frame, nmi, cbs->user);
    }
}

/* L800F ($800F, bank 0D): ending/title-return trampoline.
 * ROM: jmp LB6F1 (ending/credits sequence).
 * C model: dispatch through title_return_l800f callback. */
void mm2_title_return_l800f(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return; }
    if (cbs != NULL && cbs->title_return_l800f != NULL) {
        cbs->title_return_l800f(frame, nmi, cbs->user);
    }
}

/* L8012 ($8012, bank 0D): get-weapon / weapon-unlock trampoline.
 * ROM: jmp LBAE0 (get-weapon screen).
 * C model: dispatch through weapon_unlock_l8012 callback. */
void mm2_weapon_unlock_l8012(MM2FrameState *frame, MM2ResetNmiState *nmi,
                               const MM2ResetNmiIO *nmi_io, const MM2GameFrameCallbacks *cbs)
{
    (void)nmi_io;
    if (frame == NULL || nmi == NULL) { return; }
    if (cbs != NULL && cbs->weapon_unlock_l8012 != NULL) {
        cbs->weapon_unlock_l8012(frame, nmi, cbs->user);
    }
}

/* LB6F1 ($B6F1, bank 0D): Megaman ending — the changing-seasons murals.
 *
 * Reached from L800F after the final Wily boss is defeated (LC1F0 → LC261 →
 * L800F).  Sets the ending zone ($2A=$05), streams the two mural nametable
 * pages ($8EC0/$8F00 via LA87E), plays the ending theme (track $13), fades in,
 * then cycles the 6 seasonal murals ($06A0 = 0..5).  Each mural is held for a
 * 16-bit duration from $BA7B/$BA81; the last mural ($06A0==5) oscillates the
 * scroll ($20 = $FF&1).  The per-frame palette/sprite updates (LB9E0/LB9FF/
 * LB8F9/LA8FF) are display-only and layered separately; here the gated state
 * (zone, scroll, frame-sync timing) is modelled so the sequence is frame-exact.
 * Blocking: each mm2_frame_sync_lc0ab presents one frame via the host. */

/* Mural nametable streaming context (mirrors the weapon-get wg_lca0b/wg_la53c
 * path, but with the bank-$0D mural stream at $8EC0/$8F00). */
typedef struct MM2MuralStreamCtx {
    MM2ResetNmiState     *nmi;
    const MM2ResetNmiIO  *nmi_io;
    /* The mural bank.  LC96B opens with `lda $2A / and #$07 / jsr LC000`, and
     * LB6F1 has just set $2A = $05, so the metatile-id stream at $8EC0/$8F00,
     * the tile quads at $8000 and the attributes at $8400 all come from PRG
     * bank 5 -- NOT from the bank-$0D window LB6F1 is called with, which at
     * $8000 is bank $0D's jump table.  Feeding LC96B those code bytes drew the
     * whole ending mural out of opcodes. */
    const uint8_t        *bank_05;
    size_t                bank_05_len;
    uint8_t               z08;   /* stream ptr lo ($C0/$00) */
    uint8_t               z09;   /* stream ptr hi ($8E/$8F) */
    uint8_t               z1a;
} MM2MuralStreamCtx;

/* LCA0B step: decode one metatile from the bank-5 stream at $09:$08 into the
 * LD11B column-update buffer. */
static void mural_lca0b(void *user)
{
    MM2MuralStreamCtx *c = (MM2MuralStreamCtx *)user;
    const uint8_t *src = NULL;
    uint16_t cpu = (uint16_t)(((uint16_t)c->z09 << 8) | c->z08);

    if (c->bank_05 != NULL && cpu >= 0x8000u) {
        uint16_t off = (uint16_t)(cpu - 0x8000u);
        if (off < c->bank_05_len) { src = &c->bank_05[off]; }
    }
    mm2_emit_stream_lc96b(0x05u, c->z08, c->z1a,
                          &c->nmi->z1b_screen_update_count,
                          src, c->bank_05, c->bank_05_len,
                          c->nmi->nmi_ld11b_stream_0310,
                          c->nmi->nmi_ld11b_stream_0310 + 1u,
                          c->nmi->nmi_ld11b_stream_0310 + 4u,
                          c->nmi->nmi_ld11b_stream_0310 + 5u,
                          c->nmi->nmi_ld11b_hdr_0300,
                          c->nmi->nmi_ld11b_hdr_0304,
                          c->nmi->nmi_ld11b_addr_0308,
                          c->nmi->nmi_ld11b_addr_030c,
                          c->nmi->nmi_ld11b_seed_0350);
}

/* LA53C step: flush the decoded columns to the PPU nametable via LD11B, then
 * advance the stream pointer + column counter. */
static void mural_la53c(void *user)
{
    MM2MuralStreamCtx *c = (MM2MuralStreamCtx *)user;
    mm2_nmi_screen_update_ld11b(c->nmi, c->nmi_io);
    c->z08 = (uint8_t)(c->z08 + 1u);
    c->z1a = (uint8_t)(c->z1a + 1u);
}

/* Frame sync for the ending: mirror the mural palette buffer ($0356) into the
 * NMI palette streams (the PPU only uploads from pal_out_0356/nmi_palette_stream)
 * so the per-season LB9E0/LB9FF colour changes actually show, then present. */
static void mural_frame_sync(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io)
{
    memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
    memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);
    mm2_frame_sync_lc0ab(nmi, nmi_io);
}

/* LB8F9 draw-step context: the walking-Mega-Man / scene metasprite emitter uses
 * LD624/LD627 which bankswitch CHR (no-op in the model) and write OAM. */
typedef struct MM2MuralSeqCtx {
    MM2FrameState   *frame;
    MM2BankingState  bank;
    MM2BankingIO     bio;
} MM2MuralSeqCtx;

static void mseq_l8473(void *user)
{
    MM2MuralSeqCtx *c = (MM2MuralSeqCtx *)user;
    mm2_oam_clear_l8473(c->frame);
}
static void mseq_ld624(void *user)
{
    MM2MuralSeqCtx *c = (MM2MuralSeqCtx *)user;
    /* L8600 leaves its byte count in ZP $00; LB8F9 reads it back as the OAM
     * offset its 22-sprite bird loop appends at. */
    c->frame->z00_col_result =
        mm2_ld624(&c->bank, &c->bio, c->frame->obj_type_0400[0],
                  c->frame->oam_0200);
}
static void mseq_ld627(void *user, uint8_t value)
{
    MM2MuralSeqCtx *c = (MM2MuralSeqCtx *)user;
    c->frame->z00_col_result =
        mm2_ld627(&c->bank, &c->bio, value, c->frame->oam_0200);
}

/* (Season sprite emitter + the seasons-only ending were consolidated into the
 * complete mm2_ending_lb6f1 below.) */



/* ======================================================================
 * Batch 22: password-screen inner loop (LA389/LA3DE) and
 *           invalid-password animation (LA468)
 * ====================================================================== */

/* LA415 ($A415, bank 0D): password validation pass (shared).
 * Factored out of the LA389 loop so the per-frame title-menu model and the
 * blocking mm2_password_input_la389 use ONE implementation. */
bool mm2_password_validate_la415(const uint8_t *buf_0420,
                                 size_t         buf_0420_len,
                                 const uint8_t *table_lb0a9,
                                 size_t         lb0a9_len,
                                 const uint8_t *table_lb0bd,
                                 size_t         lb0bd_len,
                                 uint8_t       *out_z02,
                                 uint8_t       *out_z04)
{
    uint8_t scan;
    uint8_t z01;
    uint8_t scratch[2];

    if (buf_0420 == NULL || table_lb0a9 == NULL || table_lb0bd == NULL ||
        out_z02 == NULL || out_z04 == NULL) {
        return false;
    }

    /* Find first non-zero cell among entries 0..3. */
    for (scan = 0u; scan < 4u; scan++) {
        if (scan >= buf_0420_len) { break; }
        if (buf_0420[scan] != 0u) { break; }
    }
    *out_z04 = scan;

    /* x = first_cell + 5; then iterate 20 entries wrapping at 25. */
    scan = (uint8_t)(scan + 5u);
    scratch[0] = 0u;
    scratch[1] = 0u;
    z01 = 0u;

    while (z01 < 0x14u) {
        if (scan < buf_0420_len && buf_0420[scan] != 0u) {
            if (z01 < lb0a9_len && z01 < lb0bd_len) {
                uint8_t bit_val  = table_lb0a9[z01];
                uint8_t byte_off = table_lb0bd[z01];
                if (byte_off < 2u) {
                    scratch[byte_off] |= bit_val;
                }
            }
        }
        scan++;
        if (scan >= 0x19u) { scan = 0x05u; }
        z01++;
    }

    *out_z02 = scratch[0];
    return ((uint8_t)(scratch[0] | scratch[1]) == 0xFFu);
}

/* LA389 / LA3DE ($A389/$A3DE, bank 0D): password-input inner loop.
 *
 * Implements the directional-pad cursor movement with auto-repeat (using
 * zfe_repeat_timer / $FE), A-button fill and B-button clear on the 9-cell
 * password grid, frame-sync loop (LA927 + LC0AB), and the 20-entry
 * validation pass on exit.
 *
 * Returns true  → password valid; call mm2_sequence_la4ad next.
 * Returns false → password invalid; call mm2_invalid_la468 then restart
 *                 from mm2_loop_la311.
 *
 * ROM layout:
 *   LA389: dir auto-repeat check ($FE timer) → LA3A7 (cursor move) or
 *           LA3DA (clear timer) or LA3DE (skip dir)
 *   LA3DA: lda #$00; sta $FE
 *   LA3DE: A/B cell fill/clear → LA415 on full, else → LA40C
 *   LA40C: jsr LA927; jsr LC0AB; jmp LA389
 *   LA415: find first cell, validate 20-entry bitmask
 *          → jmp LA4AD (valid) | → LA468 (invalid) */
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
                               uint8_t       *out_z04)
{
    if (z06a0 == NULL || buf_0420 == NULL || z0680 == NULL || zfe == NULL ||
        z27 == NULL || z23 == NULL || z25 == NULL ||
        table_lb02d == NULL || table_lb046 == NULL ||
        table_lb05f == NULL || table_lb078 == NULL ||
        table_lb0a9 == NULL || table_lb0bd == NULL ||
        out_z02 == NULL || out_z04 == NULL) {
        return false;
    }

    for (;;) {
        uint8_t x;
        bool process_dir;

        /* ── LA389: directional auto-repeat logic ─────────────────────── */
        process_dir = false;
        if (((*z27) & 0xF0u) != 0u) {
            /* New-press directional bit → always process direction */
            process_dir = true;
        } else if (((*z23) & 0xF0u) != 0u) {
            /* Direction is held down */
            if ((*z25) == (*z23)) {
                /* Same direction as last frame: count toward auto-repeat */
                (*zfe)++;
                if (*zfe >= 0x18u) {
                    *zfe = 0x08u;   /* reset repeat timer */
                    process_dir = true;
                }
                /* else: not time yet; skip directional processing */
            } else {
                /* Direction changed: clear timer, skip direction */
                *zfe = 0x00u;
            }
        } else {
            /* LA3DA: no direction held → clear timer */
            *zfe = 0x00u;
        }

        /* ── LA3A7: cursor navigation (conditional) ───────────────────── */
        if (process_dir) {
            if (step_lc051 != NULL) {
                step_lc051(user, 0x2Fu);
            }
            x = *z06a0;
            {
                uint8_t held = (*z23) & 0xC0u;
                if (held != 0u) {
                    if ((held & 0x80u) != 0u) {
                        /* up */
                        if (x < lb02d_len) { *z06a0 = table_lb02d[x]; }
                    } else {
                        /* down */
                        if (x < lb046_len) { *z06a0 = table_lb046[x]; }
                    }
                } else if (((*z23) & 0x10u) != 0u) {
                    /* right */
                    if (x < lb05f_len) { *z06a0 = table_lb05f[x]; }
                } else {
                    /* left */
                    if (x < lb078_len) { *z06a0 = table_lb078[x]; }
                }
            }
        }

        /* ── LA3DE: A/B button cell fill / clear ─────────────────────── */
        if (((*z27) & 0x03u) != 0u) {
            x = *z06a0;
            if (((*z27) & 0x01u) != 0u) {
                /* A button: fill cell if empty */
                if (x < buf_0420_len && buf_0420[x] == 0u) {
                    if (step_lc051 != NULL) {
                        step_lc051(user, 0x42u);
                    }
                    buf_0420[x] = 1u;
                    if (*z0680 > 0u) { (*z0680)--; }

                    if (*z0680 == 0u) {
                        /* ── LA415: validation pass (shared helper) ────── */
                        if (step_la927 != NULL) { step_la927(user); }
                        return mm2_password_validate_la415(
                            buf_0420, buf_0420_len,
                            table_lb0a9, lb0a9_len,
                            table_lb0bd, lb0bd_len,
                            out_z02, out_z04);
                    }
                }
            } else {
                /* B button: clear cell if filled */
                if (x < buf_0420_len && buf_0420[x] != 0u) {
                    buf_0420[x] = 0u;
                    (*z0680)++;
                }
            }
        }

        /* ── LA40C: frame sync then loop ──────────────────────────────── */
        if (step_la927 != NULL) { step_la927(user); }
        if (step_lc0ab != NULL) { step_lc0ab(user); }
    }
}

/* LA468 ($A468, bank 0D): invalid-password animation sequence.
 * ROM:
 *   [ldx #$02; jsr LA98B]
 *   lda #$7D; sta $FD; LA471: jsr LC0AB; dec $FD; bne LA471
 *   [ldx #$03; jsr LA98B]
 *   jsr LA898; jsr L8473; jsr LAA09; jsr LA8D4
 *   lda #$7D; sta $FD; LA48D: jsr LC0AB; dec $FD; bne LA48D
 *   jsr LA898
 *   [ldx #$00; jsr LA98B]; jsr LC0AB
 *   [ldx #$01; jsr LA98B]; jsr LC0AB
 *   jsr LA8D4
 *   jmp LA311 (handled by caller: re-call mm2_loop_la311)
 * step_la98b: called with `value` = the ldx descriptor index (0/1/2/3). */
void mm2_invalid_la468(MM2StepValueFn step_la98b,
                        MM2StepFn      step_lc0ab,
                        MM2StepFn      step_la898,
                        MM2StepFn      step_l8473,
                        MM2StepFn      step_laa09,
                        MM2StepFn      step_la8d4,
                        void          *user)
{
    uint8_t delay;

    /* ldx #$02; jsr LA98B */
    if (step_la98b != NULL) { step_la98b(user, 0x02u); }

    /* wait $7D frames */
    delay = 0x7Du;
    while (delay-- != 0u) {
        if (step_lc0ab != NULL) { step_lc0ab(user); }
    }

    /* ldx #$03; jsr LA98B */
    if (step_la98b != NULL) { step_la98b(user, 0x03u); }
    if (step_la898 != NULL) { step_la898(user); }
    if (step_l8473 != NULL) { step_l8473(user); }
    if (step_laa09 != NULL) { step_laa09(user); }
    if (step_la8d4 != NULL) { step_la8d4(user); }

    /* wait $7D frames */
    delay = 0x7Du;
    while (delay-- != 0u) {
        if (step_lc0ab != NULL) { step_lc0ab(user); }
    }

    /* jsr LA898 */
    if (step_la898 != NULL) { step_la898(user); }

    /* ldx #$00; jsr LA98B; jsr LC0AB */
    if (step_la98b != NULL) { step_la98b(user, 0x00u); }
    if (step_lc0ab != NULL) { step_lc0ab(user); }

    /* ldx #$01; jsr LA98B; jsr LC0AB */
    if (step_la98b != NULL) { step_la98b(user, 0x01u); }
    if (step_lc0ab != NULL) { step_lc0ab(user); }

    /* jsr LA8D4 */
    if (step_la8d4 != NULL) { step_la8d4(user); }
    /* jmp LA311 — caller handles restart */
}

/* ======================================================================
 * Batch 23: PPU-dependent bank-0D screen functions
 * ====================================================================== */

/* LB101 ($B101, bank 0D): Game-Over screen.
 *
 * ROM flow:
 *  - CHR upload mode 3 (LC644)
 *  - Save $2A (z2a_zone), set to 5
 *  - Two LA87E scroll-init loops (visual; step callbacks passed as NULL)
 *  - PPU: write 9 "GAME OVER" tiles at $21CC via $2006/$2007
 *  - Push audio track $0F
 *  - Scroll reset (L847E)
 *  - Descriptor init: LA9B2(mode 0), then load descriptors 4/5/6 over 125 frames
 *  - Scroll phase: LA9CC + LA9EA
 *  - Push audio track $10
 *  - Main loop (LB175/LB17C):
 *      - Visual frame advance (LA8D4; NULL here)
 *      - cursor = 0
 *      - Input loop: read zjoy1_pressed_bits & $3C
 *          - Start (bit 3): if cursor==2 → LB224 (password entry) + loop back;
 *                           else → LA52D + restore z2a + za8_boss_ctr=3 + RTS
 *          - Down/right (bits 5,2): cursor++ (wraps 0-2); SFX $2F
 *          - Up/left: cursor-- (wraps 2-0); SFX $2F
 *          - OAM[0..3] = k_lb1e9; if (nmi_frame & 8)==0: OAM[0] = cursor Y
 *          - LC0AB frame sync; repeat
 */
/* LB224 password screen, wired below with the weapon-get step callbacks
 * (same ROM routine, same bank-0D tables). */
static void mm2_password_screen_lb224(MM2FrameState *frame,
                                      MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io);
/* LB101's two screen fades: $B15F `jsr LA898` (out) and $B175 `jsr LA8D4`
 * (in, toward $AEF9).  Defined next to the $AEF9 table further down. */
static void mm2_game_over_fade_lb15f(MM2FrameState *frame,
                                     MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     int fade_in);
/* $B162-$B170: `jsr LA9CC` then `$FD = $80 / $FE = $8E / jsr LA9EA` -- the
 * ~157 blanked frames between the two fades. */
static void mm2_game_over_scroll_lb162(MM2FrameState *frame,
                                       MM2ResetNmiState *nmi,
                                       const MM2ResetNmiIO *nmi_io,
                                       const uint8_t *bank05, size_t bank05_len,
                                       uint8_t *z1f, uint8_t *z20);
/* $B10D/$B118: one `jsr LA87E` pass -- decode the GAME OVER background from
 * bank 5 ($8E00 / $8E40) into the nametables. */
static void mm2_game_over_bg_lb10d(MM2FrameState *frame,
                                   MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const uint8_t *bank05, size_t bank05_len,
                                   uint8_t z08_start);

uint8_t mm2_game_over_lb101(MM2FrameState *frame, MM2ResetNmiState *nmi,
                             const MM2ResetNmiIO *nmi_io,
                             const MM2GameFrameCallbacks *cbs)
{
    if (frame != NULL) { frame->port_audio_mm1 = 0u; }   /* port: back to MM2 audio */
    /* ROM data tables embedded from $B1E0-$B223 */
    static const uint8_t k_lb1e0_game_over[9] =
        { 0x47u,0x41u,0x4Du,0x45u,0x40u,0x4Fu,0x56u,0x45u,0x52u };
    static const uint8_t k_lb1e9_oam[4]    = { 0xF8u,0x22u,0x00u,0x48u };
    static const uint8_t k_lb1ed_cursor[3] = { 0x60u,0x70u,0x80u };
    /* $B1F0/$B1F4/$B0A9/$B0BD/$AFCB are LB224's tables; the password screen
     * is now driven through mm2_password_screen_lb224, which uses the
     * byte-identical k_wg_pw_* copies, so the duplicates are gone. */
    /* LAEF7-LAF18 (34 bytes): palette init table for mm2_init_la9b2 */
    /* 34 B, from the player's assets. */
    const uint8_t *k_laef7 = fl_table(MM2_ETBL_LAEF7);
    /* LAFBD (10 bytes): descriptor-index → LAF39 offset table */
    /* 10 B, from the player's assets. */
    const uint8_t *k_lafbd = fl_table(MM2_ETBL_LAFBD);
    /* LAF39-LAFBC (132 bytes): packed descriptor records
     * Each record: lo_addr, hi_addr, len, len×data_bytes */
    /* 132 B, from the player's assets. */
    const uint8_t *k_laf39 = fl_table(MM2_ETBL_LAF39);

    uint8_t saved_z2a;
    uint8_t z08, z1a, z1b;      /* temps for mm2_loop_la87e */
    uint8_t buf_0354[34];        /* $0354-$0375 scratch (init by mm2_init_la9b2) */
    uint8_t zfe;                 /* $FE: descriptor index (4→7) */
    uint8_t zfd;                 /* $FD: 125-frame init countdown */
    uint8_t cursor;              /* $FD in input loop: menu cursor 0-2 */
    int i;

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return 0u; }

    /* lda #$03; jsr LC644 — CHR upload mode 3 (host owns CHR-RAM), then the two
     * LA87E nametable streams.  All three are NMI-paced and span forced-blank
     * frames the C port does instantly; probe_pc on $B101/$B106/$B115/$B118/
     * $B11E/$B121 (targetedBugs) times them, NMI off 3249-3256:
     *   jsr LC644 mode 3        3248 -> 3251   3 frames
     *   jsr LA87E #1            3251 -> 3254   3 frames
     *   jsr LA87E #2            3254 -> 3256   2 frames
     *   NT text / $0F push / L847E / LA9B2(-> LA51D)   3256, resume 3257
     * -- the same 3/3/2 split the ending mural (LB6F1) has. */
    for (z08 = 0u; z08 < 3u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* lda $2A; pha — save z2a_zone */
    saved_z2a = frame->z2a_zone;

    /* lda #$05; sta $2A — zone = 5 (game-over room) */
    frame->z2a_zone = 0x05u;

    /* $B10D-$B120: `$08 = $00 / $09 = $8E / jsr LA87E`, then `$08 = $40 /
     * jsr LA87E`.  LA87E banks to $2A (just set to 5) and decodes the GAME OVER
     * background's metatile streams into the nametables through LC96B/LD11B.
     * Both calls used to pass NULL step callbacks, so nothing was decoded and
     * the screen kept the dead stage's nametable -- 392 wrong tiles.  The
     * decode is instantaneous here; the ROM's blank frames follow it as before.
     * (Same shape as mm2_get_weapon_lbae0's two $8F40/$8F80 passes.) */
    (void)z1a; (void)z1b;
    mm2_game_over_bg_lb10d(frame, nmi, nmi_io,
                           (cbs != NULL) ? cbs->bank05_window : NULL,
                           (cbs != NULL) ? cbs->bank05_len : 0u, 0x00u);
    for (z08 = 0u; z08 < 3u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }
    mm2_game_over_bg_lb10d(frame, nmi, nmi_io,
                           (cbs != NULL) ? cbs->bank05_window : NULL,
                           (cbs != NULL) ? cbs->bank05_len : 0u, 0x40u);
    for (z08 = 0u; z08 < 2u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* lda #$21; sta $2006; lda #$CC; sta $2006
     * — set PPU VRAM address to $21CC (nametable row for "GAME OVER") */
    if (nmi_io->ppu_addr_write != NULL) {
        nmi_io->ppu_addr_write(nmi_io->user, 0x21u);
        nmi_io->ppu_addr_write(nmi_io->user, 0xCCu);
    }
    /* LB12D: write 9 "GAME OVER" tile bytes via $2007 */
    if (nmi_io->ppu_data_write != NULL) {
        for (i = 0; i < 9; ++i) {
            nmi_io->ppu_data_write(nmi_io->user, k_lb1e0_game_over[i]);
        }
    }

    /* lda #$0F; jsr LC051 — push audio track $0F */
    mm2_track_queue_push_lc051(frame, 0x0Fu);

    /* jsr L847E — scroll reset */
    mm2_scroll_reset_l847e(frame, nmi);

    /* LB142: jsr LA9B2(mode=0) — init scroll state + copy LAEF7 to $0354 */
    /* $1F/$20/$22 are the REAL scroll globals: the host folds z20 & 1 into
     * PPUCTRL bit0 (the base-nametable-X select) and z1f into $2005.  LB101
     * used locals for all three, so LA9CC's 256-pixel scroll never moved the
     * view: the port kept displaying NT A -- which by then holds the password
     * box LA9EA decodes -- while the ROM had scrolled to NT B and the
     * CONTINUE / STAGE SELECT / PASSWORD menu. */
    mm2_init_la9b2(0x00u, &frame->z1f_scroll_x_lo, &frame->z20_scroll_x_hi,
                   &frame->z22_scroll_phase,
                   buf_0354, sizeof(buf_0354),
                   k_laef7,  MM2_ETBL_LEN_LAEF7,
                   NULL, NULL, NULL);
    /* $A9BF stores into $0354,x for x = $21..0, i.e. $0354/$0355 (the LC427
     * frame count and step speed) followed by the 32-byte LIVE palette
     * $0356-$0375.  buf_0354 is a local scratch; without this mirror the GAME
     * OVER -> stage-select screen kept the dead stage's palette. */
    if (nmi != NULL) {
        unsigned int pi;
        nmi->pal_frame_count_0354 = buf_0354[0];
        nmi->pal_step_speed_0355  = buf_0354[1];
        for (pi = 0u; pi < 32u; ++pi) {
            nmi->pal_out_0356[pi]       = buf_0354[2u + pi];
            nmi->nmi_palette_stream[pi] = buf_0354[2u + pi];
            /* $0356 is one buffer in the ROM.  The PASSWORD option runs LB224,
             * whose frame-sync wrapper mirrors the whole frame-side shadow onto
             * the live palette every frame; leaving the shadow on the dead
             * stage's colours put BG palettes 0/2/3 back the moment the
             * password screen opened. */
            frame->obj_pattern_0356[pi] = buf_0354[2u + pi];
        }
    }
    /* LA9B2's tail is `jsr L8473 / jsr LA51D / rts` ($A9C5/$A9C8) and nothing
     * follows it, so running the two here is equivalent to supplying them as
     * step callbacks (which is what the weapon-get call site does).  LA51D is
     * what turns render AND NMI back on after LB101's opening LC644/LA87E
     * uploads -- probe_pc on targetedBugs: $F7 goes $10 -> $90 on frame 3256
     * from $A529, called from $A9CA, and the ROM's NMI resumes on 3257.
     * Passing NULL here left the port with NMI off from the GAME OVER screen
     * onward: its APU trace simply stopped at 3248 while the run continued. */
    mm2_oam_clear_l8473(frame);
    mm2_ppu_enable_gameplay_la51d(frame, nmi);

    /* Descriptor load loop: $FE = 4..6, $FD countdown = $7D frames
     * Each frame: if FE < 7: load descriptor LA98B; FE++; then frame sync */
    zfe = 0x04u;
    zfd = 0x7Du;
    do {
        if (zfe < 0x07u) {
            /* LA98B fills $03B6/$03B7 (the PPU address), $47 (the length) and
             * $03B8 (the payload); the NEXT frame sync's LD1DF uploads them.
             * These used to be LB101 locals, so the three menu strings --
             * "CONTINUE" at $258B, "STAGE SELECT" at $25CB and "PASSWORD" at
             * $260B -- were decoded and thrown away, leaving NT B blank. */
            /* $B14D: `ldx $FE` — the ROM keeps the loop index in $FE and hands
             * LA98B a COPY in X, which LA98B then clobbers with the $AFBD table
             * offset.  Passing &zfe directly turned the index into $32 after the
             * first descriptor, so `zfe < 7` never held again and only
             * "CONTINUE" was ever written; "STAGE SELECT" and "PASSWORD" were
             * missing from NT B.  wg_la98b already used a scratch copy. */
            uint8_t xi_desc = zfe;
            if (zfe == 0x06u && frame->port_no_password) {   /* port: no PASSWORD */
                zfe = (uint8_t)(zfe + 1u);
                mm2_frame_sync_lc0ab(nmi, nmi_io);
                zfd = (uint8_t)(zfd - 1u);
                continue;
            }
            mm2_load_descriptor_la98b(&xi_desc,
                                      k_lafbd, MM2_ETBL_LEN_LAFBD,
                                      k_laf39, MM2_ETBL_LEN_LAF39,
                                      &nmi->nmi_ld1df_addr_03b6,
                                      &nmi->nmi_ld1df_addr_03b7,
                                      &nmi->z47_stream_upload_count,
                                      nmi->nmi_ld1df_stream_03b8,
                                      sizeof(nmi->nmi_ld1df_stream_03b8));
            zfe = (uint8_t)(zfe + 1u);
        }
        mm2_frame_sync_lc0ab(nmi, nmi_io);
        zfd = (uint8_t)(zfd - 1u);
    } while (zfd != 0u);

    /* $B15F: jsr LA898 — fade $0356[7..5] and $0356[$1F..$10] down to $0F in
     * four $10 steps, one every fourth frame.  The port skipped this, so the
     * GAME OVER screen never dimmed.  The menu below blocks on input, so the
     * frames these loops consume come out of that wait and the tape stays
     * aligned. */
    mm2_game_over_fade_lb15f(frame, nmi, nmi_io, 0);

    /* $B162: jsr LA9CC, then $B165-$B170: $FD=$80 / $FE=$8E / jsr LA9EA.
     * Both were called with NULL step callbacks (LA9EA additionally with a NULL
     * z09, which made it return immediately), so the port crossed this stretch
     * in zero frames and started the LB175 fade-in 160 frames early. */
    mm2_game_over_scroll_lb162(frame, nmi, nmi_io,
                               (cbs != NULL) ? cbs->bank05_window : NULL,
                               (cbs != NULL) ? cbs->bank05_len : 0u,
                               &frame->z1f_scroll_x_lo,
                               &frame->z20_scroll_x_hi);
    (void)z08; (void)z1a; (void)z1b;

    /* lda #$10; jsr LC051 — push audio track $10 */
    mm2_track_queue_push_lc051(frame, 0x10u);

    /* LB175/LB17C: main game-over menu loop */
    for (;;) {
        /* $B175: jsr LA8D4 — fade the same bytes back up toward $AEF9. */
        mm2_game_over_fade_lb15f(frame, nmi, nmi_io, 1);

        /* lda #$00; sta $FD — cursor = 0 */
        cursor = 0x00u;

        /* LB17C: input loop */
        for (;;) {
            uint8_t joy;

            /* lda $27; and #$3C — d-pad + Start mask */
            joy = (uint8_t)(nmi->zjoy1_pressed_bits & 0x3Cu);
            if (joy != 0u) {
                /* and #$08; bne LB1C6 — bit 3 = Start */
                if ((joy & 0x08u) != 0u) {
                    /* LB1C6: Start pressed */
                    if (cursor == 0x02u) {
                        /* LB1CF: cursor == 2 -> password entry (LB224).
                         * This used to call mm2_sequence_lb224 directly with
                         * frame->obj_flags_0420 (16 bytes) as the $0420 window
                         * and NULL step callbacks.  LB224 uses $0420-$0438 as a
                         * 25-cell password grid, so its `buf_0420_len < 0x19`
                         * guard rejected the call and it returned INSTANTLY --
                         * the outer loop then reset the cursor to 0 and the same
                         * still-latched $27 Start immediately re-triggered and
                         * exited with $FD = 0.  On targetedBugs the ROM entered
                         * the password screen on frame 5631 and did not leave the
                         * GAME OVER menu until 6280 (with $FD = 1 -> $8072);
                         * the port left at 5631 with $FD = 0 -> $8088. */
                        mm2_password_screen_lb224(frame, nmi, nmi_io);
                        /* jmp LB175 — loop back to LA8D4 */
                        break; /* break inner loop → outer for(;;) continues */
                    }
                    /* LB1D5: cursor != 2 → LA52D + return.  Bank 0D's $A52D
                     * (render/NMI off), not bank 0B's same-address boss-contact
                     * damage: the ROM's only bank-0B "jsr $A52D" sites are
                     * $8068 and $A154, and every one of bank 0D's ten -- $829A
                     * $99B9 $9F84 $A2B0 $A519 $A7B0 $B1D5 $B7D4 $B8F5 $BC5E --
                     * resolves to the render-off routine.  targetedBugs
                     * exercises this: ROM and port both write ppu=10:06 here. */
                    mm2_ppu_reset_shadow_la52d(frame, nmi);
                    /* pla; sta $2A — restore z2a */
                    frame->z2a_zone = saved_z2a;
                    /* lda #$03; sta $A8 — za8_boss_ctr = 3 */
                    frame->za8_boss_ctr = 0x03u;
                    /* rts — the ROM leaves $FD holding the CURSOR, and the
                     * caller ($C1CB: lda $FD / bne $C1D2) branches on it:
                     * 0 = CONTINUE -> jmp $8088, 1 = STAGE SELECT -> jmp $8072.
                     * Returning a hard 0 made STAGE SELECT behave as CONTINUE
                     * and drop the player back into the same stage. */
                    return cursor;
                }

                /* lda #$2F; jsr LC051 — cursor-move SFX */
                mm2_track_queue_push_lc051(frame, 0x2Fu);

                /* lda $27; and #$24; bne LB19B — down/right (bits 5,2) */
                if ((joy & 0x24u) != 0u) {
                    /* LB19B: cursor++ with wrap 0-2 (port: 0-1 without PASSWORD) */
                    cursor = (uint8_t)(cursor + 1u);
                    if (cursor >= (frame->port_no_password ? 0x02u : 0x03u)) {
                        cursor = 0x00u;
                    }
                } else {
                    /* Up/left: cursor-- with wrap */
                    if (cursor == 0x00u) {
                        cursor = frame->port_no_password ? 0x01u : 0x02u;
                    } else {
                        cursor = (uint8_t)(cursor - 1u);
                    }
                }
            }

            /* LB1A7: OAM update
             * ldx #$03; lda LB1E9,x; sta $0200,x; dex; bpl LB1A9 */
            for (i = 0; i < 4; ++i) {
                frame->oam_0200[(size_t)i] = k_lb1e9_oam[(size_t)i];
            }
            /* lda $1C; and #$08; bne LB1C0
             * — if nmi_frame bit-3 clear: show cursor sprite */
            if ((nmi->znmi_frame & 0x08u) == 0u) {
                frame->oam_0200[0] = k_lb1ed_cursor[cursor];
            }

            /* LB1C0: jsr LC0AB — frame sync */
            mm2_frame_sync_lc0ab(nmi, nmi_io);
            /* jmp LB17C — repeat input loop */
        }
        /* Reached only on cursor==2 + Start → LB224 was called; loop LB175 */
    }
}

/* ============================================================================
 * Batch 23 — PPU-unblocked bank-0D endings (LB6F1/LB756/LB7A1/LBAE0)
 * ============================================================================*/

/* Credits-scroll (LB855 → mm2_sequence_lb86c) step-callback context.  The cast
 * draws (LD637/LD642/LD64D) advance an MM2EndingState which the sequencer's
 * z06a0/$03B6/$03B7/$22 pointers alias, so the "THE END" loop terminates. */
typedef struct MM2CreditsCtx {
    MM2FrameState        *frame;
    MM2ResetNmiState     *nmi;
    const MM2ResetNmiIO  *nmi_io;
    MM2EndingState        ending;
    MM2BankingState       bank;
    MM2BankingIO          bio;
    const uint8_t        *bank09;
    size_t                bank09_len;
    uint8_t               z47;
} MM2CreditsCtx;

static void cr_ld637(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    mm2_ld637(&c->bank, &c->bio, &c->ending, c->nmi->znmi_frame);
}
static void cr_l8358(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    mm2_boss_sprite_all_l8358(c->frame, c->nmi);
}
static void cr_lc0ab(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    /* Bridge the ending CHR stream ($03B6/$03B7/$03B8/$47) into the NMI LD1DF
     * upload so the scrolling credit text actually reaches the PPU. */
    c->nmi->nmi_ld1df_addr_03b6     = c->ending.ppu_chr_addr_lo;
    c->nmi->nmi_ld1df_addr_03b7     = c->ending.ppu_nametable_lo;
    c->nmi->z47_stream_upload_count = c->ending.anim_frame_counter;
    memcpy(c->nmi->nmi_ld1df_stream_03b8, c->ending.ppu_chr_page,
           sizeof(c->ending.ppu_chr_page));
    /* $22 is the PPU's vertical scroll, and L8681 advances it by $0078/frame
     * through $21:$22 -- that IS the staff roll's upward scroll.  The port kept
     * it in the ending state, which nothing presents, so the roll stood still
     * and only changed where L8681's row writes landed: line-by-line
     * replacement instead of a scroll.  LD034 reads frame->z22_scroll_phase. */
    c->frame->z22_scroll_phase = c->ending.scroll_hi;
    mural_frame_sync(c->frame, c->nmi, c->nmi_io);
    c->ending.anim_frame_counter = 0u;   /* LD1DF consumed $47 */
}
static void cr_lc051(void *user, uint8_t track)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    mm2_track_queue_push_lc051(c->frame, track);
}
static void cr_lba24(void *user, uint8_t v)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    /* v is the ROM's A at the call site (#$20, the blank tile).  $47/$03B8 live
     * in the ending state; cr_lc0ab bridges them into the NMI. */
    mm2_init_loop_lba24(&c->ending.anim_frame_counter, v,
                        c->ending.ppu_chr_page, cr_lc0ab, c);
}
static void cr_ld642(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    mm2_ld642(&c->bank, &c->bio, &c->ending);
}
static void cr_ld64d(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    uint16_t ptr = (uint16_t)(c->ending.z_de | ((uint16_t)c->ending.z_df << 8));
    const uint8_t *chr = NULL;
    if (c->bank09 != NULL && ptr >= 0x8000u &&
        (size_t)(ptr - 0x8000u) < c->bank09_len) {
        chr = c->bank09 + (ptr - 0x8000u);
    }
    mm2_ld64d(&c->bank, &c->bio, &c->ending, chr);
}
static void cr_la52d(void *user)
{
    MM2CreditsCtx *c = (MM2CreditsCtx *)user;
    mm2_ppu_reset_shadow_la52d(c->frame, c->nmi);
}

/*
 * LB6F1 ($B6F1, bank 0D): Game ending sequence — intro animation + credits scroll.
 *
 * ROM flow:
 *   L847E; inc $20; LC644(4); z2a=5; LA87E×2;
 *   zero $06A0/$0680/$0681/$0400/$0401/$04A1; fill $0356[32]=$0F;
 *   LC051($FF); L8473; LA51D; wait $BB frames;
 *   LC051($13); FD=4,FE=$3F;
 * LB756 (inner timing loop):
 *   dec FE; if nonzero → LB8F9+LC0AB+loop; else FE=$3F, LA8FF; dec FD; beq LB774;
 * LB774 (per-phase loop):
 *   FD=LBA7B[z06a0], FE=LBA81[z06a0], FF=$3F;
 * LB785:
 *   if FF>0: dec FF; if z06a0==5: z20=FF&1; goto LB7A1; else LB9E0+LB9FF;
 * LB7A1:
 *   if z06a0==0 and nmi_frame&7==0: LA8FF($1F,$3F,$FF);
 *   LB8F9; LC0AB; 16-bit FD:FE dec; if borrow → inc z06a0; if z06a0==6: break;
 *   else loop LB785;
 *   LA52D; L843C; LC644(5);
 *   PPU: $2006←$20,$00; 1024×$2007←$00; $0420=0; L829E($1F); inc $20;
 * LB800: L8473; $0369=$30; LC051($0D); LA51D; L8465; $03B6=$25,$03B7=$AC;
 *   $FD=$A2,$FE=$00,$06A0=$00;
 * LB828: A2-frame loop: if FD&3==0 and FE<5: load LBADB[FE]→$03B8; inc z47,FE,$03B7;
 *   L8358; LC0AB; dec FD; loop;
 *   $03B7=$A0; mm2_init_loop_lba24;
 * LB855: FD=$49,FE=1,$0680=0,$03B6=$25,$03B7=$83; → mm2_sequence_lb86c
 *
 * LB756 and LB7A1 are internal labels; they are inlined here.
 * Postcondition: returns after the bank-0D LA52D render-off (via cr_la52d).
 */
void mm2_ending_lb6f1(MM2FrameState *frame, MM2ResetNmiState *nmi,
                       const MM2ResetNmiIO *nmi_io,
                       const MM2GameFrameCallbacks *cbs,
                       const uint8_t *bank_0d_16k, size_t bank_0d_len,
                       const uint8_t *bank_09_16k, size_t bank_09_len)
{
    /* ROM data tables */
    static const uint8_t k_lba7b[6]  = { 0x2Cu,0x32u,0x32u,0x32u,0x32u,0x90u };
    static const uint8_t k_lba81[6]  = { 0x03u,0x02u,0x02u,0x02u,0x02u,0x02u };
    /* $BA6F: LB9E0 indexes this with (($06A0) or +1) * 2 and reads two bytes,
     * so the phase-5 case reaches offset 13.  The ROM's own table runs into
     * $BA7B (k_lba7b below) -- carry those two bytes verbatim rather than
     * truncating at 12, which read past the array. */
    /* 14 B, from the player's assets. */
    const uint8_t *k_lba6f = fl_table(MM2_ETBL_LBA6F);
    /* $BA33: SIX rows of twelve -- one BG palette per season.  LB9FF indexes
     * it with ($06A0 - 0/1) * 12, so phases 1..5 read offsets 12,24,36,48,60.
     * The port carried only row 0, so every season after the first painted
     * itself out of whatever followed the array. */
    /* 72 B, from the player's assets. */
    const uint8_t *k_lba33 = fl_table(MM2_ETBL_LBA33);
    /* $AEF9: LA8FF walks Y DOWN from its y_start, and the ending's two calls
     * start at $3B and $3F -- so this table is read at indices $20..$3F, none
     * of which existed in the 32-byte copy.  64 bytes. */
    /* 64 B, from the player's assets. */
    const uint8_t *k_laef9 = fl_table(MM2_ETBL_LAEF9);
    static const uint8_t k_lbadb[5]  = { 0x13u,0x14u,0x01u,0x06u,0x06u };
    /* 22 B, from the player's assets. */
    const uint8_t *k_lba87 = fl_table(MM2_ETBL_LBA87);
    /* $BA9D: LB8F9 emits 22 sprites, `ldx #$15` down to 0, reading both $BA87
     * (Y) and $BA9D (X) at that index.  The 14-byte copy left the last eight
     * sprites taking their X from whatever followed it. */
    /* 22 B, from the player's assets. */
    const uint8_t *k_lba9d = fl_table(MM2_ETBL_LBA9D);
    /* $BAB3: indexed ($06A0 * 4) + $0681, i.e. 4 phases x 4 animation frames
     * = 16 entries.  $BAC3 likewise: ($06A0 - 1) * 4 + ($FF >> 4). */
    /* 16 B, from the player's assets. */
    const uint8_t *k_lbab3 = fl_table(MM2_ETBL_LBAB3);
    /* 16 B, from the player's assets. */
    const uint8_t *k_lbac3 = fl_table(MM2_ETBL_LBAC3);
    static const uint8_t k_lbad3[4]  = { 0x80u,0x80u,0xE5u,0x00u };
    static const uint8_t k_lbad7[4]  = { 0x00u,0x00u,0x00u,0x08u };

    uint8_t z08;             /* scratch for the CHR-wait loop */
    uint8_t zfd, zfe, zff;
    uint8_t z47;
    uint8_t buf_03b7;
    size_t i;
    MM2MuralStreamCtx mc;
    MM2MuralSeqCtx sc;
    MM2CreditsCtx cc;

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    memset(&sc, 0, sizeof(sc));
    sc.frame = frame;
    /* bank_0d_16k is retained for signature symmetry with the sequence family;
     * the mural stream reads bank 5 (see MM2MuralStreamCtx). */
    (void)bank_0d_16k;
    (void)bank_0d_len;
    mc.nmi = nmi; mc.nmi_io = nmi_io;
    mc.bank_05 = (cbs != NULL) ? cbs->bank05_window : NULL;
    mc.bank_05_len = (cbs != NULL) ? cbs->bank05_len : 0u;

    /* jsr L847E — scroll reset */
    mm2_scroll_reset_l847e(frame, nmi);

    /* inc $20 — advance scroll hi */
    frame->z20_scroll_x_hi = (uint8_t)(frame->z20_scroll_x_hi + 1u);

    /* lda #$04; jsr LC644 — CHR upload done host-side; the ROM spans 3 forced-
     * blank NMI frames here (zone still $0E) before zone $05 is set. */
    for (z08 = 0u; z08 < 3u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* lda #$05; sta $2A — set zone = 5 (ending) */
    frame->z2a_zone = 0x05u;

    /* LA87E × 2 — stream the mural nametables ($8EC0/$8F00) to the PPU.
     * Like the LC644 CHR upload above, the ROM's streams are NMI-paced and
     * span forced-blank frames the C port does instantly.  probe_pc on
     * $B707/$B712/$B733 (wilyStages) times the whole window: LC644 enters at
     * 80970 and returns at 80973 (the 3 syncs above), LA87E #1 returns at
     * 80976 (3 more), LA87E #2 at 80978 (2 more), and the $FF push lands on
     * 80978 -- the LAST blanked frame, with LA51D re-enabling NMI right after,
     * so the ROM resumes at 80979.  Without these 5 the whole ending ran 6
     * frames early: the port pushed $FF at 80972 and the $13 ending track at
     * 81159 against the ROM's 80978/81165. */
    mc.z09 = 0x8Eu; mc.z08 = 0xC0u; mc.z1a = 0u;
    mm2_loop_la87e(&mc.z08, &mc.z1a, &nmi->z1b_screen_update_count,
                   mural_lca0b, mural_la53c, &mc);
    for (z08 = 0u; z08 < 3u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }
    mc.z09 = 0x8Fu; mc.z08 = 0x00u; mc.z1a = 0u;
    mm2_loop_la87e(&mc.z08, &mc.z1a, &nmi->z1b_screen_update_count,
                   mural_lca0b, mural_la53c, &mc);
    for (z08 = 0u; z08 < 2u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* Clear boss/animation state */
    frame->obj_anim_06a0[0] = 0x00u;
    frame->obj_draw_0680[0] = 0x00u;
    frame->obj_draw_0680[1] = 0x00u;
    frame->obj_type_0400[0] = 0x00u;
    frame->obj_type_0400[1] = 0x00u;
    frame->obj_y_hi_04a0[1] = 0x00u;

    /* lda #$0F; ldx #$1F; loop: sta $0356,x; dex; bpl → fill obj_pattern[32]=$0F */
    for (i = 0u; i < 32u; ++i) {
        frame->obj_pattern_0356[i] = 0x0Fu;
    }

    /* lda #$FF; jsr LC051 — play end track */
    mm2_track_queue_push_lc051(frame, 0xFFu);

    /* jsr L8473 — clear OAM */
    mm2_oam_clear_l8473(frame);

    /* jsr LA51D — enable PPU/gameplay */
    mm2_ppu_enable_gameplay_la51d(frame, nmi);

    /* lda #$BB; sta $FD; loop: jsr LC0AB; dec $FD; bne — wait $BB frames */
    zfd = 0xBBu;
    do {
        mural_frame_sync(frame, nmi, nmi_io);
        zfd = (uint8_t)(zfd - 1u);
    } while (zfd != 0u);

    /* lda #$13; jsr LC051 — push ending music track */
    mm2_track_queue_push_lc051(frame, 0x13u);

    /* lda #$04; sta $FD; lda #$3F; sta $FE — init animation counter */
    zfd = 0x04u;
    zfe = 0x3Fu;
    frame->obj_anim_06a0[0] = 0x00u;

    /* ── LB756: inner FE-countdown loop ── */
    for (;;) {
        /* dec $FE; bne LB76B (run LB8F9 + LC0AB) */
        zfe = (uint8_t)(zfe - 1u);
        if (zfe != 0u) {
            /* LB76B: jsr LB8F9; jsr LC0AB; jmp LB756 */
            mm2_sequence_lb8f9(nmi->znmi_frame, zff,
                               frame->obj_anim_06a0[0],
                               &frame->z00_col_result,
                               &frame->obj_draw_0680[0],
                               &frame->obj_draw_0680[1],
                               &frame->obj_pattern_0356[17],
                               &frame->obj_pattern_0356[25],
                               &frame->obj_type_0400[0],
                               &frame->obj_x_page_0440[0],
                               &frame->obj_x_hi_0460[0],
                               &frame->obj_y_hi_04a0[0],
                               &frame->obj_y_hi_04a0[1],
                               &frame->obj_y_lo_04c0[1],
                               frame->oam_0200, sizeof(frame->oam_0200),
                               k_lba87, MM2_ETBL_LEN_LBA87,
                               k_lba9d, MM2_ETBL_LEN_LBA9D,
                               k_lbab3, MM2_ETBL_LEN_LBAB3,
                               k_lbac3, MM2_ETBL_LEN_LBAC3,
                               k_lbad3, sizeof(k_lbad3),
                               k_lbad7, sizeof(k_lbad7),
                               mseq_l8473, mseq_ld624, mseq_ld627, &sc);
            mural_frame_sync(frame, nmi, nmi_io);
            continue;
        }
        /* FE reached zero: FE=$3F, LA8FF($1B,$3B,$0F) */
        zfe = 0x3Fu;
        mm2_pattern_step_la8ff(frame->obj_pattern_0356, k_laef9,
                               0x1Bu, 0x3Bu, 0x0Fu);
        /* dec $FD; beq LB774 */
        zfd = (uint8_t)(zfd - 1u);
        if (zfd == 0u) {
            break;
        }
        /* else: run LB8F9 + LC0AB then continue LB756 */
        mm2_sequence_lb8f9(nmi->znmi_frame, zff,
                           frame->obj_anim_06a0[0],
                           &frame->z00_col_result,
                           &frame->obj_draw_0680[0],
                           &frame->obj_draw_0680[1],
                           &frame->obj_pattern_0356[17],
                           &frame->obj_pattern_0356[25],
                           &frame->obj_type_0400[0],
                           &frame->obj_x_page_0440[0],
                           &frame->obj_x_hi_0460[0],
                           &frame->obj_y_hi_04a0[0],
                           &frame->obj_y_hi_04a0[1],
                           &frame->obj_y_lo_04c0[1],
                           frame->oam_0200, sizeof(frame->oam_0200),
                           k_lba87, MM2_ETBL_LEN_LBA87,
                           k_lba9d, MM2_ETBL_LEN_LBA9D,
                           k_lbab3, MM2_ETBL_LEN_LBAB3,
                           k_lbac3, MM2_ETBL_LEN_LBAC3,
                           k_lbad3, sizeof(k_lbad3),
                           k_lbad7, sizeof(k_lbad7),
                           mseq_l8473, mseq_ld624, mseq_ld627, &sc);
        mural_frame_sync(frame, nmi, nmi_io);
    }

    /* ── LB774: per-phase (z06a0) loop ── */
    for (;;) {
        /* LBA7B/LBA81: load FD/FE from phase tables; FF=$3F */
        zfd = k_lba7b[frame->obj_anim_06a0[0]];
        zfe = k_lba81[frame->obj_anim_06a0[0]];
        zff = 0x3Fu;

        /* ── LB785 ── */
        for (;;) {
            /* if FF>0: dec FF */
            if (zff > 0u) {
                zff = (uint8_t)(zff - 1u);
            }
            /* if z06a0==5: z20=FF&1; goto LB7A1 */
            if (frame->obj_anim_06a0[0] == 0x05u) {
                frame->z20_scroll_x_hi = (uint8_t)(zff & 0x01u);
            } else {
                /* LB79B: jsr LB9E0; jsr LB9FF */
                mm2_table_fill_lb9e0(&frame->obj_anim_06a0[0], &zff,
                                     k_lba6f,
                                     &frame->obj_pattern_0356[18],
                                     &frame->obj_pattern_0356[26]);
                mm2_table_fill_lb9ff(&frame->obj_anim_06a0[0], &zff,
                                     k_lba33,
                                     frame->obj_pattern_0356);
            }

            /* ── LB7A1 ── */
            /* if z06a0==0 and nmi_frame&7==0: LA8FF($1F,$3F,$FF) */
            if (frame->obj_anim_06a0[0] == 0u &&
                (nmi->znmi_frame & 0x07u) == 0u) {
                mm2_pattern_step_la8ff(frame->obj_pattern_0356, k_laef9,
                                       0x1Fu, 0x3Fu, 0xFFu);
            }

            /* jsr LB8F9; jsr LC0AB */
            mm2_sequence_lb8f9(nmi->znmi_frame, zff,
                               frame->obj_anim_06a0[0],
                               &frame->z00_col_result,
                               &frame->obj_draw_0680[0],
                               &frame->obj_draw_0680[1],
                               &frame->obj_pattern_0356[17],
                               &frame->obj_pattern_0356[25],
                               &frame->obj_type_0400[0],
                               &frame->obj_x_page_0440[0],
                               &frame->obj_x_hi_0460[0],
                               &frame->obj_y_hi_04a0[0],
                               &frame->obj_y_hi_04a0[1],
                               &frame->obj_y_lo_04c0[1],
                               frame->oam_0200, sizeof(frame->oam_0200),
                               k_lba87, MM2_ETBL_LEN_LBA87,
                               k_lba9d, MM2_ETBL_LEN_LBA9D,
                               k_lbab3, MM2_ETBL_LEN_LBAB3,
                               k_lbac3, MM2_ETBL_LEN_LBAC3,
                               k_lbad3, sizeof(k_lbad3),
                               k_lbad7, sizeof(k_lbad7),
                               mseq_l8473, mseq_ld624, mseq_ld627, &sc);
            mural_frame_sync(frame, nmi, nmi_io);

            /* sec; lda $FD; sbc #$01; sta $FD; lda $FE; sbc #$00; sta $FE; bcs LB785 */
            {
                uint16_t timer = (uint16_t)(((uint16_t)zfe << 8) | zfd);
                if (timer == 0u) {
                    break;  /* borrow → exit inner loop */
                }
                timer = (uint16_t)(timer - 1u);
                zfd = (uint8_t)(timer & 0xFFu);
                zfe = (uint8_t)((timer >> 8) & 0xFFu);
            }
            /* bcs LB785 → loop */
        }

        /* inc $06A0; cmp #$06; bne LB774 */
        frame->obj_anim_06a0[0] = (uint8_t)(frame->obj_anim_06a0[0] + 1u);
        if (frame->obj_anim_06a0[0] == 0x06u) {
            break;
        }
    }

    /* ── Phase 0-5 complete ── */
    /* jsr LA52D — render/NMI OFF.  mm2_ending_lb6f1 runs with bank 0D mapped,
     * so this is bank 0D's $A52D (lda #$10 / sta $F7 / sta $2000 / lda #$06 /
     * sta $F8 / sta $2001), NOT bank 0B's same-address boss-contact-damage
     * routine.  probe_pc confirms $F7 drops $90 -> $10 on 85138 here.  Calling
     * the bank-0B one left NMI enabled, so the port kept running the audio
     * driver through the blanked window and its pulse-1 vibrato walked on
     * ($4002 51->55) while the ROM's stayed frozen at 51. */
    mm2_ppu_reset_shadow_la52d(frame, nmi);

    /* jsr L843C — nametable fill (NULL read_byte = fill with 0x00).
     * L843C opens with its own `lda #$00 / jsr LC644` (mode 0), so like every
     * other LC644 site it is NMI-paced and spans forced-blank frames the C
     * port does instantly.  probe_pc on $B7D4/$B7D7/$B7DA/$B7DF/$B7FB/$B80D
     * (wilyStages) times the whole credits window, NMI off 85139-85147:
     *   jsr L843C (mode 0 + NT write)   85138 -> 85142   4 frames
     *   lda #$05 / jsr LC644 (font)     85142 -> 85146   4 frames
     *   NT clear (1024x $2007)          85146 -> 85146   0 frames
     *   jsr L829E (pattern copy)        85146 -> 85147   1 frame
     *   L8473 / track $0D / LA51D       85147 (LA51D resumes NMI at 85148)
     * The $0D push lands on the LAST blanked frame, as the ending mural's $FF
     * does.  Without these 9 the whole credits sequence ran 9 frames early. */
    /* read_byte MUST be supplied: L843C's first act is LC628, 1024 bytes of
     * bank-$0B $AE00 into $2000.  With a NULL reader LC628 returns without
     * writing, the PPU address never advances past $2000, and the $863F row
     * fill that should paint nametable B lands in nametable A instead -- where
     * the $2000 clear below immediately wipes it.  Net effect: NT B kept the
     * autumn mural under the whole credit roll.  chr_out stays NULL; the host
     * hook does the mode-5 font upload just below. */
    mm2_nametable_fill_l843c(nmi_io,
                             cbs ? cbs->chr_read_byte : NULL,
                             cbs ? cbs->chr_read_user : NULL,
                             NULL, 0u);
    for (z08 = 0u; z08 < 4u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }

    /* lda #$05; jsr LC644 — CHR upload mode 5 (credit font).  Host-side: the
     * core driver has no chr_out channel, so a host hook does the upload. */
    if (cbs != NULL && cbs->ending_credits_chr != NULL) {
        cbs->ending_credits_chr(frame, nmi, cbs->user);
    }
    for (z08 = 0u; z08 < 4u; z08++) {
        mm2_frame_blank_lc0ab(nmi, nmi_io);
    }
    /* PPU: $2006←$20,$00 then 1024×$2007←$00 — clear NT0 ($2000-$23FF).
     * ROM uses the immediate $20 here (B7DF: lda #$20), NOT the $20 scroll var. */
    if (nmi_io->ppu_addr_write != NULL) {
        nmi_io->ppu_addr_write(nmi_io->user, 0x20u);
        nmi_io->ppu_addr_write(nmi_io->user, 0x00u);
    }
    if (nmi_io->ppu_data_write != NULL) {
        for (i = 0u; i < 1024u; ++i) {
            nmi_io->ppu_data_write(nmi_io->user, 0x00u);
        }
    }

    /* sta $0420 — clear first obj_flags entry */
    frame->obj_flags_0420[0] = 0x00u;

    /* ldx #$1F; jsr L829E — pattern copy (spans one blanked frame: $B7FB
     * enters on 85146 and $B7FE is reached on 85147). */
    mm2_pattern_copy_l829e(frame, 0x1Fu);
    mm2_frame_blank_lc0ab(nmi, nmi_io);

    /* inc $20 */
    frame->z20_scroll_x_hi = (uint8_t)(frame->z20_scroll_x_hi + 1u);

    /* ── LB800 ── */
    /* jsr L8473 — clear OAM */
    mm2_oam_clear_l8473(frame);

    /* lda #$30; sta $0369 — pattern byte init */
    frame->obj_pattern_0356[0x0369u - 0x0356u] = 0x30u;

    /* lda #$0D; jsr LC051 — play credits music */
    mm2_track_queue_push_lc051(frame, 0x0Du);

    /* jsr LA51D — enable PPU */
    mm2_ppu_enable_gameplay_la51d(frame, nmi);

    /* jsr L8465 — clear boss XY */
    mm2_bossobj_xy_clear_l8465(frame);

    /* Credits step-callback context (shared by LB828, LBA24 and the LB855
     * scroll).  Built here rather than after the LB828 loop so that loop can
     * drive the real $03B6/$03B7/$47/$03B8 through cr_lc0ab's bridge -- it used
     * to advance private locals and upload nothing. */
    memset(&cc, 0, sizeof(cc));
    cc.frame = frame; cc.nmi = nmi; cc.nmi_io = nmi_io;
    cc.bank09 = bank_09_16k; cc.bank09_len = bank_09_len;

    /* lda #$25; sta $03B6; lda #$AC; sta $03B7 */
    cc.ending.ppu_chr_addr_lo  = 0x25u;
    cc.ending.ppu_nametable_lo = 0xACu;
    buf_03b7 = 0xACu;

    /* lda #$A2; sta $FD; lda #$00; sta $FE; sta $06A0 */
    zfd = 0xA2u;
    zfe = 0x00u;
    z47 = 0x00u;
    frame->obj_anim_06a0[0] = 0x00u;

    /* ── LB828: A2-frame descriptor loader loop ── */
    do {
        /* if FD&3==0 and FE<5: lda LBADB,x / sta $03B8 / inc $47 / inc $FE /
         * inc $03B7.  The ROM writes $03B8 ABSOLUTELY (element 0) every time
         * while $47 grows 1..5, so each upload carries the new descriptor byte
         * followed by whatever the previous passes left behind. */
        if ((zfd & 0x03u) == 0u && zfe < 0x05u) {
            cc.ending.ppu_chr_page[0] = k_lbadb[zfe];
            cc.ending.anim_frame_counter =
                (uint8_t)(cc.ending.anim_frame_counter + 1u);
            cc.ending.ppu_nametable_lo =
                (uint8_t)(cc.ending.ppu_nametable_lo + 1u);
            z47 = (uint8_t)(z47 + 1u);
            buf_03b7 = (uint8_t)(buf_03b7 + 1u);
            zfe = (uint8_t)(zfe + 1u);
        }
        /* jsr L8358 — render boss sprites */
        mm2_boss_sprite_all_l8358(frame, nmi);
        /* jsr LC0AB — frame sync (bridges $03B6/$03B7/$47/$03B8 to the NMI) */
        cr_lc0ab(&cc);
        zfd = (uint8_t)(zfd - 1u);
    } while (zfd != 0u);

    /* lda #$A0; sta $03B7 */
    cc.ending.ppu_nametable_lo = 0xA0u;
    buf_03b7 = 0xA0u;

    /* lda #$20; jsr LBA24 — blank the 32-tile row at $25A0 */
    mm2_init_loop_lba24(&cc.ending.anim_frame_counter, 0x20u,
                        cc.ending.ppu_chr_page, cr_lc0ab, &cc);

    /* ── LB855: credits scroll — set up state and call mm2_sequence_lb86c ── */
    /* lda #$49; sta $FD; lda #$01; sta $FE; lda #$00; sta $0680 */
    zfd = 0x49u;
    zfe = 0x01u;
    frame->obj_draw_0680[0] = 0x00u;
    /* Bridge the sequencer's $06A0/$03B6/$03B7/$22 to the ending state so the
     * cast draws (LD637/LD64D) and the "THE END" loop share it. */
    cc.ending.frame_index      = 0x00u;
    cc.ending.ppu_chr_addr_lo  = 0x25u;   /* $B862: lda #$25; sta $03B6 */
    cc.ending.ppu_nametable_lo = 0x83u;   /* $B867: lda #$83; sta $03B7 */

    mm2_sequence_lb86c(&zfd, &zfe,
                       &cc.ending.frame_index,
                       &frame->z20_scroll_x_hi,
                       &cc.ending.scroll_hi,
                       &nmi->zjoy1_pressed_bits,
                       &frame->obj_pattern_0356[2],   /* $0358 */
                       &frame->obj_pattern_0356[3],   /* $0359 */
                       &cc.ending.ppu_chr_addr_lo,
                       &cc.ending.ppu_nametable_lo,
                       &cc.ending.current_seq_val,
                       cr_ld637, cr_l8358, cr_lc0ab, cr_lc051,
                       cr_lba24, cr_ld642, cr_ld64d, cr_la52d,
                       &cc);

    /* NOTE: In the C model, mm2_sequence_lb86c's inner loops use its own NULL
     * step-callbacks (visual-only steps skipped).  The final LA52D ($B8F5, the
     * tail of the LB8E9 wait loop) is the bank-0D render-off and is supplied
     * as the cr_la52d callback above. */
    (void)k_lbadb;  /* used only in the LB828 loop descriptor store (buf not bound) */
}

/*
 * LBAE0 ($BAE0, bank 0D): Get-weapon sequence — weapon display + selection.
 *
 * ROM flow:
 *   LC644(3); LC644(6) (.byte $20,$44 = JSR $C644 opcode, arg $06);
 *   LBAE9: dec $A5; rol A; pha;
 *   z2a=5; LA87E×2;
 *   LBB07: pla→z2a; → mm2_sequence_lbb07(...)
 *
 * $A5 = frame->obj_y_hi_04a0[5] (boss slot 5 Y hi = boss index source).
 * popped_a = (dec'd $A5) rol'd — determines which weapon is displayed.
 */
/* ---------------------------------------------------------------------------
 * Get-weapon ("you got weapon") screen: ROM data tables + step-callback driver.
 *
 * The ROM screen (LBAE0) is a full-screen, NMI-paced, input-blocking animation
 * driven by mm2_sequence_lbb07 and its nested sequencers (LBC62/LBD3E/LBBC9).
 * Those routines were lifted in callback-injection form so the deterministic
 * headless traces/tests can exercise the pure logic with NULL steps.  On the
 * live SDL path we drive them with REAL step callbacks (below) so the screen
 * actually renders: each step_lc0ab thunk performs a full frame-sync (NMI tile
 * stream upload → PPU, palette, sprites) and advances nmi->znmi_frame, which is
 * both what makes the animation visible AND what guarantees every (znmi_frame &
 * 7) pacing loop terminates (no freeze).  The final LBBC9 loop waits for the
 * player to press a direction (z27 = joy1 new-press edges, mask 0x3C) before
 * returning to stage-select — faithful to the ROM.
 *
 * This driver is only reached through the SDL weapon_unlock_l8012 callback;
 * the headless traces/tests never install it, so wiring it changes no baseline.
 * --------------------------------------------------------------------------- */

/* $AEF9-$AF34: 0x3C bytes — lbb07/la8ff pattern seed (Y up to 0x3B). */
/* 60 B, from the player's assets (MM2_ETBL_WG_LAEF9); bound in fl_bind_tables. */
static const uint8_t *k_wg_laef9;

/* $AEF7-$AF18: 0x22 bytes — la9b2 palette-buffer seed ($00,$00 + LAEF9[0..31]). */
/* 32 B, from the player's assets (MM2_ETBL_WG_LAEF7); bound in fl_bind_tables. */
static const uint8_t *k_wg_laef7;

/* $AFBD-$AFC6: la98b descriptor-index indirection table. */
/* 10 B, from the player's assets (MM2_ETBL_WG_AFBD); bound in fl_bind_tables. */
static const uint8_t *k_wg_afbd;

/* $AF39-$AFBC: 132-byte la98b descriptor table (nametable text: START / PASSWORD
 * / ERROR / CONTINUE / STAGE SELECT / PRESS A BUTTON etc). */
/* 132 B, from the player's assets (MM2_ETBL_WG_AF39); bound in fl_bind_tables. */
static const uint8_t *k_wg_af39;

/* $BE12-$BF59: 328-byte weapon-name text blob.  table_lbe12 = base (16 bytes,
 * per-weapon glyph); table_be1a = base+8 ($BE1A, lbd3e nibble-scaled selector). */
/* 328 B, from the player's assets (MM2_ETBL_WG_BE12_TEXT); bound in fl_bind_tables. */
static const uint8_t *k_wg_be12_text;

/* $BF5A-$BF6C: lbc62/lbb07 icon-lo animation table (0x2C + LBF5B[0..17]). */
/* 19 B, from the player's assets (MM2_ETBL_WG_LBF5A); bound in fl_bind_tables. */
static const uint8_t *k_wg_lbf5a;

/* $BF5B-$BF6D: lbc62/lbb07 icon-hi animation table. */
/* 19 B, from the player's assets (MM2_ETBL_WG_LBF5B); bound in fl_bind_tables. */
static const uint8_t *k_wg_lbf5b;

static const uint8_t k_wg_lbf6e[2] = { 0xB0u,0xC0u };
static const uint8_t k_wg_lbf70[4] = { 0xB0u,0x22u,0x03u,0x40u };
static const uint8_t k_wg_lbf74[3] = { 0x20u,0x10u,0x36u };
static const uint8_t k_wg_c281[8]  = {
    0x01u,0x02u,0x00u,0x00u,0x00u,0x04u,0x00u,0x00u
};

/* ── LB224 password-view tables (bank 0D) ─────────────────────────────────── */
/* LB0A9-LB0BC (20): password bit-select masks; LB0BD-LB0D0 (20): which of
 * $00/$01 to AND each mask with (0 or 1). */
/* 20 B, from the player's assets (MM2_ETBL_WG_PW_B0A9); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b0a9;
/* 20 B, from the player's assets (MM2_ETBL_WG_PW_B0BD); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b0bd;
/* LAFCB-LAFF1 (40): password-screen header sprites (5 grid-label glyphs + 5 row). */
/* 40 B, from the player's assets (MM2_ETBL_WG_PW_AFCB); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_afcb;
static const uint8_t k_wg_pw_b1f0[4] = { 0x98u,0x22u,0x00u,0x28u };
/* LB1F4 (48): 12 weapon-icon OAM sprites (Y,tile,attr,X). */
/* 48 B, from the player's assets (MM2_ETBL_WG_PW_B1F4); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b1f4;
/* LAFFB (25): grid dot Y; LB014 (25): grid dot X; LB099 (16): cursor block;
 * LB091 (8): cursor blink-palette cycle. */
/* 25 B, from the player's assets (MM2_ETBL_WG_PW_AFFB); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_affb;
/* 25 B, from the player's assets (MM2_ETBL_WG_PW_B014); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b014;
/* 16 B, from the player's assets (MM2_ETBL_WG_PW_B099); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b099;
/* 8 B, from the player's assets (MM2_ETBL_WG_PW_B091); bound in fl_bind_tables. */
static const uint8_t *k_wg_pw_b091;

/* Shared context threaded through the get-weapon step-callback tree. */
typedef struct MM2WeaponGetCtx {
    MM2FrameState        *frame;
    MM2ResetNmiState     *nmi;
    const MM2ResetNmiIO  *nmi_io;
    MM2BankingState       bank;          /* local, zeroed — LD624 bankswitch bookkeeping */
    MM2BankingIO          bio;           /* local, NULL callbacks (bankswitch is no-op) */
    uint8_t               scratch_zfd;   /* transient $FD countdown for nested sequencers */
    uint8_t               scratch_0700[32]; /* $0700 pattern backup buffer for LBBC9 */
    /* LA87E background fill state (LC96B metatile stream source in bank 5). */
    const uint8_t        *bank05;        /* bank-5 window: metatile stream + $8000/$8400 defs */
    size_t                bank05_len;
    uint8_t               wg_z08;        /* $08 stream ptr lo ($40/$80) */
    uint8_t               wg_z09;        /* $09 stream ptr hi ($8F) */
    uint8_t               wg_z1a;        /* $1A column counter */
    uint8_t               pw_grid[25];   /* $0420 25-cell password grid (LB224) */
    const uint8_t        *text;          /* $BE12 blob in use (port: a stand-in's copy) */
    uint8_t               name2_after;   /* port: after name record n-1, record $13
                                            too (a two-line name); 0 none */
} MM2WeaponGetCtx;

/* LC0AB frame-sync: drains the NMI tile stream to the PPU and advances the
 * frame counter (the animation heartbeat; also guarantees loop termination). */
static void wg_lc0ab(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    /* The weapon-get sequence writes its screen palette to frame->obj_pattern_0356
     * ($0356), but the PPU only uploads from nmi->pal_out_0356/nmi_palette_stream;
     * mirror it each frame so the text + flashing-icon palette actually shows.
     * mm2_frame_sync_lc0ab then runs the BG palette animation (LC427) on top. */
    memcpy(c->nmi->pal_out_0356,       c->frame->obj_pattern_0356, 32u);
    memcpy(c->nmi->nmi_palette_stream, c->frame->obj_pattern_0356, 32u);
    mm2_frame_sync_lc0ab(c->nmi, c->nmi_io);
}

static void wg_lc051(void *user, uint8_t track)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_track_queue_push_lc051(c->frame, track);
}

static void wg_l847e(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_scroll_reset_l847e(c->frame, c->nmi);
}

static void wg_l8473(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_oam_clear_l8473(c->frame);
}

static void wg_la51d(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_ppu_enable_gameplay_la51d(c->frame, c->nmi);
}

static void wg_la52d(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_ppu_reset_shadow_la52d(c->frame, c->nmi);
}

static void wg_ld624(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    c->frame->z00_col_result =
        mm2_ld624(&c->bank, &c->bio, c->frame->obj_type_0400[0],
                  c->frame->oam_0200);
}

/* LCA0B (in the LA87E loop): decode one metatile from the bank-5 stream at
 * $09:$08 into the LD11B column-update buffer. */
static void wg_lca0b(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    const uint8_t *src = NULL;
    uint16_t cpu = (uint16_t)(((uint16_t)c->wg_z09 << 8) | c->wg_z08);

    if (c->bank05 != NULL && cpu >= 0x8000u) {
        uint16_t off = (uint16_t)(cpu - 0x8000u);
        if (off < c->bank05_len) { src = &c->bank05[off]; }
    }

    mm2_emit_stream_lc96b(0x05u, c->wg_z08, c->wg_z1a,
                          &c->nmi->z1b_screen_update_count,
                          src, c->bank05, c->bank05_len,
                          c->nmi->nmi_ld11b_stream_0310,
                          c->nmi->nmi_ld11b_stream_0310 + 1u,
                          c->nmi->nmi_ld11b_stream_0310 + 4u,
                          c->nmi->nmi_ld11b_stream_0310 + 5u,
                          c->nmi->nmi_ld11b_hdr_0300,
                          c->nmi->nmi_ld11b_hdr_0304,
                          c->nmi->nmi_ld11b_addr_0308,
                          c->nmi->nmi_ld11b_addr_030c,
                          c->nmi->nmi_ld11b_seed_0350);
}

/* LA53C (in the LA87E loop): flush the decoded columns to the PPU via LD11B,
 * then advance the stream pointer + column counter. */
static void wg_la53c(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_nmi_screen_update_ld11b(c->nmi, c->nmi_io);
    c->wg_z08 = (uint8_t)(c->wg_z08 + 1u);
    c->wg_z1a = (uint8_t)(c->wg_z1a + 1u);
}

static void wg_lbd22(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_init_pointer_lbd22(&c->nmi->nmi_ld1df_addr_03b6,
                           &c->nmi->nmi_ld1df_addr_03b7,
                           &c->nmi->nmi_ld1df_stream_03b8[0],
                           &c->nmi->z47_stream_upload_count);
}

static void wg_lbd3e(void *user, uint8_t sel)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_sequence_lbd3e(sel,
                       &c->nmi->znmi_frame,
                       &c->nmi->z47_stream_upload_count,
                       &c->frame->obj_flags_0420[0],
                       &c->nmi->nmi_ld1df_addr_03b6,
                       &c->nmi->nmi_ld1df_addr_03b7,
                       &c->nmi->nmi_ld1df_stream_03b8[0],
                       (c->text != NULL ? c->text : k_wg_be12_text) + 8, /* $BE1A */
                       wg_lc0ab, c);
    if (c->name2_after != 0u && sel == (uint8_t)(c->name2_after - 1u)) {
        /* port: the name's second line */
        wg_lbd3e(user, 0x13u);
    }
}

static void wg_la98b(void *user, uint8_t x)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    uint8_t x_io = x;
    mm2_load_descriptor_la98b(&x_io,
                              k_wg_afbd, MM2_ETBL_LEN_WG_AFBD,
                              k_wg_af39, MM2_ETBL_LEN_WG_AF39,
                              &c->nmi->nmi_ld1df_addr_03b6,
                              &c->nmi->nmi_ld1df_addr_03b7,
                              &c->nmi->z47_stream_upload_count,
                              &c->nmi->nmi_ld1df_stream_03b8[0],
                              sizeof(c->nmi->nmi_ld1df_stream_03b8));
}

static void wg_lbd34(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_poll_lbd34(&c->nmi->znmi_frame, wg_lc0ab, c);
}

static void wg_lbdab(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_delay_lbdab(&c->scratch_zfd, wg_lc0ab, c);
}

static void wg_lbdb7(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_pointer_loop_lbdb7(&c->nmi->nmi_ld1df_stream_03b8[0],
                           &c->nmi->nmi_ld1df_addr_03b6,
                           &c->nmi->nmi_ld1df_addr_03b7,
                           &c->nmi->z47_stream_upload_count,
                           &c->scratch_zfd,
                           wg_lc0ab, c);
}

static void wg_lbdec(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_sequence_lbdec(&c->nmi->znmi_frame,
                       &c->nmi->z47_stream_upload_count,
                       &c->frame->z2a_zone,
                       &c->frame->obj_flags_0420[0],
                       &c->nmi->nmi_ld1df_addr_03b6,
                       &c->nmi->nmi_ld1df_addr_03b7,
                       &c->nmi->nmi_ld1df_stream_03b8[0],
                       wg_lc0ab, c);
}

static void wg_la9b2(void *user, uint8_t a_in)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    /* $0354-$0375 is a contiguous 34-byte region (z0354/z0355 + obj_pattern_0356). */
    mm2_init_la9b2(a_in,
                   &c->frame->z1f_scroll_x_lo,
                   &c->frame->z20_scroll_x_hi,
                   &c->frame->z22_scroll_phase,
                   &c->frame->z0354_scroll_tmp0,
                   (size_t)(&c->frame->obj_pattern_0356[32] - &c->frame->z0354_scroll_tmp0),
                   k_wg_laef7, MM2_ETBL_LEN_WG_LAEF7,
                   wg_l8473, wg_la51d, c);

    /* ROM $0355 (pal_step_speed) is ONE byte; the C split it into a frame copy
     * (written above) and the nmi copy that LC427 reads.  LAEF7[0..1] = {0,0}
     * disables the boss-fight palette pulse — mirror it so LC427 stops flashing. */
    c->nmi->pal_frame_count_0354 = k_wg_laef7[0];
    c->nmi->pal_step_speed_0355  = k_wg_laef7[1];
    /* Same for the 32 palette bytes that follow them: the shadow written above
     * is never uploaded. */
    {
        unsigned int pi;
        for (pi = 0u; pi < 32u && (2u + pi) < MM2_ETBL_LEN_WG_LAEF7; ++pi) {
            c->nmi->pal_out_0356[pi]       = k_wg_laef7[2u + pi];
            c->nmi->nmi_palette_stream[pi] = k_wg_laef7[2u + pi];
        }
    }
}

static void wg_lbc62(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    MM2FrameState   *f = c->frame;
    mm2_sequence_lbc62(&f->z2a_zone,
                       &c->scratch_zfd,
                       &f->obj_pattern_0356[0x06u],  /* $035C */
                       &f->obj_pattern_0356[0x07u],  /* $035D */
                       &f->obj_pattern_0356[0x10u],  /* $0366 */
                       &f->obj_pattern_0356[0x12u],  /* $0368 */
                       &f->obj_pattern_0356[0x13u],  /* $0369 */
                       &f->obj_pattern_0356[0x1Au],  /* $0370 */
                       &f->obj_pattern_0356[0x1Bu],  /* $0371 */
                       &f->obj_pattern_0356[0x1Du],  /* $0373 */
                       3u,
                       &f->obj_type_0400[0],
                       &f->obj_flags_0420[0],
                       k_wg_lbf74, sizeof(k_wg_lbf74),
                       k_wg_lbf5a, MM2_ETBL_LEN_WG_LBF5A,
                       k_wg_lbf5b, MM2_ETBL_LEN_WG_LBF5B,
                       k_wg_c281,  sizeof(k_wg_c281),
                       wg_l8473, wg_lbdb7, wg_lc0ab, wg_ld624,
                       wg_lbd3e, wg_lbdab, wg_lbdec, c);
}

/* Password-view sub-callbacks (LB224): horizontal scroll to the password screen
 * and back, plus the grid-sprite draw. */
static void wg_la9cc(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    uint8_t gi;
    mm2_scroll_loop_inc8_la9cc(&c->frame->z1f_scroll_x_lo,
                               &c->frame->z20_scroll_x_hi, wg_lc0ab, c);

    /* LB224 continues `lda #$00 / ldx #$18 / sta $0420,x / dex / bpl` directly
     * after this `jsr LA9CC`, and in the ROM $0420-$0438 IS object RAM -- so
     * the clear RETIRES every live object.  mm2_sequence_lb224 runs the grid in
     * a private pw_grid (the $0420 window is not contiguous in the port:
     * $0420-$042F is obj_flags_0420, $0430-$0438 the first nine bytes of
     * obj_hp_0430), so the real objects survived.  targetedBugs f5742 has a
     * type-$25 spark in primary slot $0A that the ROM wipes here and the port
     * kept forever -- it is inert (flags $80: no gravity, collision or cull
     * bits), so nothing else would ever retire it.
     *
     * This belongs to LB224, not LA9CC, but it hangs off LA9CC's callback
     * because that is exactly the ROM's instruction order and it is the last
     * hook before the clear that can still see the frame.  ORDER MATTERS: the
     * clear comes AFTER LA898's fade, which is 111 frames on targetedBugs
     * (5631 -> 5742); doing it at LB224 entry diverges at 5631 instead. */
    for (gi = 0u; gi < 16u; ++gi) { c->frame->obj_flags_0420[gi] = 0u; }
    for (gi = 0u; gi < 9u;  ++gi) { c->frame->obj_hp_0430[gi]    = 0u; }
}

static void wg_laa09(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_scroll_loop_dec8_laa09(&c->frame->z1f_scroll_x_lo,
                               &c->frame->z20_scroll_x_hi, wg_lc0ab, c);
}

static void wg_laa25(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_fill_oam_laa25(c->frame->oam_0200, sizeof(c->frame->oam_0200),
                       k_wg_pw_affb, MM2_ETBL_LEN_WG_PW_AFFB,
                       k_wg_pw_b014, MM2_ETBL_LEN_WG_PW_B014);
}

static void wg_la927(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    uint8_t gi;

    /* The grid LB224 builds lives in object RAM in the ROM, so its cells are
     * visible there for the whole screen and are left behind on exit --
     * measured on targetedBugs, $0420 holds $01 (`inc $0420,x` with x=$A7) from
     * f5742 to the end of the run.  Mirror the private grid onto the real
     * arrays each frame this block is drawn; every cell is 0 or 1, so no slot's
     * bit7 is set and nothing comes back to life.  This hook is specific to the
     * grid render (it has exactly one caller, the LB224 wiring), so it cannot
     * clobber object RAM on the weapon-get path where no grid exists. */
    for (gi = 0u; gi < 16u; ++gi) { c->frame->obj_flags_0420[gi] = c->pw_grid[gi]; }
    for (gi = 0u; gi < 9u;  ++gi) { c->frame->obj_hp_0430[gi]    = c->pw_grid[16u + gi]; }

    mm2_build_sprite_block_la927(0u,
                                 c->nmi->znmi_frame,
                                 c->frame->obj_draw_0680[0],
                                 k_wg_pw_affb, MM2_ETBL_LEN_WG_PW_AFFB,
                                 k_wg_pw_b014, MM2_ETBL_LEN_WG_PW_B014,
                                 k_wg_pw_b099, MM2_ETBL_LEN_WG_PW_B099,
                                 k_wg_pw_b091, MM2_ETBL_LEN_WG_PW_B091,
                                 &c->frame->oam_0200[0x30], sizeof(c->frame->oam_0200) - 0x30u,
                                 &c->frame->oam_0200[0x01], sizeof(c->frame->oam_0200) - 0x01u,
                                 c->pw_grid, sizeof(c->pw_grid),
                                 &c->frame->obj_pattern_0356[0x16],  /* $036C blink pal */
                                 &c->frame->oam_0200[0x2D],
                                 &c->wg_z08, &c->wg_z09);
}

/* LA8B0 dim step: subtract $10 from BG pal $0356[5..7] and the whole sprite
 * palette $0356[16..31], clamping at $0F.  Driven 5× by mm2_loop_la898. */
static void wg_la8b0_decay(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_pattern_decay_la8b0(c->frame->obj_pattern_0356);
}

/* LA898 fade-out: dim $0356[5..7]/[16..31] toward $0F over 5 gated steps. */
static void wg_la898(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_loop_la898(&c->nmi->znmi_frame, &c->scratch_zfd,
                   wg_lc0ab, wg_la8b0_decay, c);
}

/* LA8EC fade-in step: add $10 toward LAEF9 (k_wg_laef9) for $0356[5..7]/[16..31].
 * This is what restores the clean weapon-get palette after LBC62's weapon-icon
 * animation left the sprite palette (and BG $3F06/$3F07) modified. */
static void wg_la8ec_step(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_pattern_step_la8ec(c->frame->obj_pattern_0356, k_wg_laef9);
}

/* LA8D4 fade-in: same loop shape as LA898, but calls the LA8EC fade-in step. */
static void wg_la8d4(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_loop_la898(&c->nmi->znmi_frame, &c->scratch_zfd,
                   wg_lc0ab, wg_la8ec_step, c);
}

static void wg_lb224(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_sequence_lb224(&c->nmi->znmi_frame,
                       &c->nmi->zjoy1_pressed_bits,
                       c->frame->z9a_weapon_lo,
                       /* $9B is SPLIT: z9b_weapon_hi is the maintained field,
                        * while z9b_energy_table[0] aliases the same ZP byte (the
                        * table spans $9B-$AA) and is NEVER written.  LB224 reads
                        * it for real ($B29D: lda $9B / rol a / sta $01), so the
                        * dead alias fed it a constant 0.  Same shape as the $A9
                        * split behind fullDifficult f203533. */
                       c->frame->z9b_weapon_hi,
                       c->frame->za7_ending,
                       c->pw_grid, sizeof(c->pw_grid),
                       c->frame->oam_0200, sizeof(c->frame->oam_0200),
                       k_wg_pw_b0a9, MM2_ETBL_LEN_WG_PW_B0A9,
                       k_wg_pw_b0bd, MM2_ETBL_LEN_WG_PW_B0BD,
                       k_wg_pw_afcb, MM2_ETBL_LEN_WG_PW_AFCB,
                       k_wg_pw_b1f0, sizeof(k_wg_pw_b1f0),
                       k_wg_pw_b1f4, MM2_ETBL_LEN_WG_PW_B1F4,
                       wg_la898,    /* LA898 fade-out */
                       wg_l8473, wg_la9cc, wg_laa25, wg_la927, wg_la98b,
                       wg_la8d4,    /* LA8D4 fade-in — restores clean palette */
                       wg_lc0ab, wg_lc051, wg_laa09, c);
}

/* The GAME OVER menu's PASSWORD option runs the same ROM routine ($B224)
 * as the weapon-get screen's, so it reuses that wiring wholesale: the five
 * bank-0D tables are byte-identical duplicates and MM2WeaponGetCtx needs
 * only frame/nmi/nmi_io here (bank05 is for LA87E, which LB224 never runs).
 * pw_grid is the 25-byte $0420-$0438 password grid LB224 fills and LA927
 * reads -- in the ROM that is object RAM, reused while no objects live. */
/* LA898 / LA8D4 as LB101 uses them.  Both are `zfd = 4; loop { if (($1C & 3)
 * == 0) { step(); if (--zfd < 0) return; } LC0AB(); }`.  The step runs on the
 * frame-side $0356 shadow and lb101_fade_sync mirrors it onto the live upload
 * buffers before each frame, the same shape the wg_* wrappers use. */
static void lb101_fade_sync(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    memcpy(c->nmi->pal_out_0356,       c->frame->obj_pattern_0356, 32u);
    memcpy(c->nmi->nmi_palette_stream, c->frame->obj_pattern_0356, 32u);
    mm2_frame_sync_lc0ab(c->nmi, c->nmi_io);
}

static void lb101_fade_out_step(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_pattern_decay_la8b0(c->frame->obj_pattern_0356);
}

static void lb101_fade_in_step(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    mm2_pattern_step_la8ec(c->frame->obj_pattern_0356, k_wg_laef9);
}

static void mm2_game_over_fade_lb15f(MM2FrameState *frame,
                                     MM2ResetNmiState *nmi,
                                     const MM2ResetNmiIO *nmi_io,
                                     int fade_in)
{
    MM2WeaponGetCtx c;

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }
    memset(&c, 0, sizeof(c));
    c.frame  = frame;
    c.nmi    = nmi;
    c.nmi_io = nmi_io;
    c.scratch_zfd = 0u;
    mm2_loop_la898(&nmi->znmi_frame, &c.scratch_zfd, lb101_fade_sync,
                   fade_in ? lb101_fade_in_step : lb101_fade_out_step, &c);
}

static void mm2_game_over_bg_lb10d(MM2FrameState *frame,
                                   MM2ResetNmiState *nmi,
                                   const MM2ResetNmiIO *nmi_io,
                                   const uint8_t *bank05, size_t bank05_len,
                                   uint8_t z08_start)
{
    MM2WeaponGetCtx c;

    if (frame == NULL || nmi == NULL || nmi_io == NULL || bank05 == NULL) {
        return;
    }
    memset(&c, 0, sizeof(c));
    c.frame      = frame;
    c.nmi        = nmi;
    c.nmi_io     = nmi_io;
    c.bank05     = bank05;
    c.bank05_len = bank05_len;
    c.wg_z09     = 0x8Eu;          /* $B111: lda #$8E; sta $09 */
    c.wg_z08     = z08_start;      /* $B10D / $B118: $00 then $40 */
    c.wg_z1a     = 0u;
    mm2_loop_la87e(&c.wg_z08, &c.wg_z1a, &nmi->z1b_screen_update_count,
                   wg_lca0b, wg_la53c, &c);
}

static void mm2_game_over_scroll_lb162(MM2FrameState *frame,
                                       MM2ResetNmiState *nmi,
                                       const MM2ResetNmiIO *nmi_io,
                                       const uint8_t *bank05, size_t bank05_len,
                                       uint8_t *z1f, uint8_t *z20)
{
    MM2WeaponGetCtx c;
    uint8_t zfd = 0x80u;

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }
    memset(&c, 0, sizeof(c));
    c.frame      = frame;
    c.nmi        = nmi;
    c.nmi_io     = nmi_io;
    c.bank05     = bank05;
    c.bank05_len = bank05_len;

    mm2_scroll_loop_inc8_la9cc(z1f, z20, lb101_fade_sync, &c);
    /* LA9EA sets $08 = $FD / $09 = $FE ($8E) and calls LCA0B each iteration:
     * the 64 metatile columns at bank-5 $8E80-$8EBF, decoded into the OTHER
     * nametable as the screen scrolls across.  step_lca0b was NULL, so NT A
     * kept the plain background instead of the menu box. */
    mm2_loop_la9ea(&c.wg_z08, &c.wg_z09, &c.wg_z1a,
                   &nmi->z1b_screen_update_count, &zfd, 0x8Eu,
                   (bank05 != NULL) ? wg_lca0b : NULL, lb101_fade_sync, &c);
}

static void mm2_password_screen_lb224(MM2FrameState *frame,
                                      MM2ResetNmiState *nmi,
                                      const MM2ResetNmiIO *nmi_io)
{
    MM2WeaponGetCtx c;
    memset(&c, 0, sizeof(c));
    c.frame  = frame;
    c.nmi    = nmi;
    c.nmi_io = nmi_io;
    wg_lb224(&c);
}

static void wg_lbbc9(void *user)
{
    MM2WeaponGetCtx *c = (MM2WeaponGetCtx *)user;
    MM2FrameState   *f = c->frame;
    mm2_loop_lbbc9(&c->nmi->znmi_frame,
                   &c->nmi->zjoy1_pressed_bits,   /* $27 = joy1 new-press edges */
                   &c->scratch_zfd,
                   f->oam_0200, sizeof(f->oam_0200),
                   f->obj_pattern_0356, sizeof(f->obj_pattern_0356),
                   &f->obj_pattern_0356[0x1Eu],   /* $0374 */
                   c->scratch_0700, sizeof(c->scratch_0700),
                   k_wg_lbf70, sizeof(k_wg_lbf70),
                   k_wg_lbf6e, sizeof(k_wg_lbf6e),
                   wg_lc0ab, wg_lb224, wg_ld624, wg_lc051, wg_la52d, c);
}

void mm2_get_weapon_lbae0(MM2FrameState *frame, MM2ResetNmiState *nmi,
                           const MM2ResetNmiIO *nmi_io,
                           const MM2GameFrameCallbacks *cbs,
                           const uint8_t *bank05_16k, size_t bank05_len)
{
    MM2WeaponGetCtx ctx;
    uint8_t popped_a;
    uint8_t p_text[328], p_f5a[MM2_ETBL_LEN_WG_LBF5A], p_f5b[MM2_ETBL_LEN_WG_LBF5B], p_c281[8];
    const uint8_t *t_f5a, *t_f5b, *t_c281;

    if (frame != NULL) { frame->port_audio_mm1 = 0u; }   /* port: back to MM2 audio */

    if (frame == NULL || nmi == NULL || nmi_io == NULL) { return; }

    /* lda #$03; jsr LC644 / lda #$06; jsr LC644 — CHR uploads for the screen.
     * Performed host-side by the SDL weapon_unlock_l8012 wrapper (which owns the
     * PPU CHR-RAM buffer); this core driver does the logic + NMI stream uploads. */
    (void)cbs;

    /* Build the shared step-callback context. */
    memset(&ctx, 0, sizeof(ctx));
    ctx.frame  = frame;
    ctx.nmi    = nmi;
    ctx.nmi_io = nmi_io;
    ctx.bank05 = bank05_16k;
    ctx.bank05_len = bank05_len;

    /* Overlapping-instruction trick: the label LBAE9 is never entered directly
     * (nothing jumps/branches to it), so da65's `dec $A5; rol a` decode is an
     * ARTIFACT — those bytes ($C6 $A5 $2A) are only reached mid-stream.  The
     * real fall-through byte stream after the second `jsr LC644` is
     * `lda $2A; pha` (A5 2A 48): push the defeated-boss index ($2A, set by the
     * LC1F0 caller).  LBB07 later `pla; sta $2A` restores it unchanged, so $2A
     * — NOT a decremented $A5 — drives every weapon-data table lookup in the
     * sequence.  (Do NOT touch $A5/obj_y_hi_04a0[5]; that was corrupting object
     * slot 5 and feeding a garbage weapon index / garbage $2A on exit.) */
    popped_a = frame->z2a_zone;   /* lda $2A; pha  (boss index) */

    /* Port: an MM1 boss standing in for this zone gives his MM1 weapon (M5):
     * it is announced with MM1's letter, its name (the Cutter's on two lines,
     * as Quick Boomerang's) and Mega Man's colours with it, and without the
     * zone's item message. */
    ctx.text = k_wg_be12_text;
    ctx.name2_after = 0u;
    t_f5a = k_wg_lbf5a;  t_f5b = k_wg_lbf5b;  t_c281 = k_wg_c281;
    if (popped_a < 8u && mm1_stage_boss_weapon(frame, popped_a) != 0u) {
        static const char *const k_name[7][2] = {
            { "@@ROLLING@@@@@", "@@CUTTER@@@@@@" }, { "@@ICE@SLASHER@", NULL },
            { "@@HYPER@BOMB@@", NULL }, { "@@FIRE@STORM@@", NULL },
            { "@@THUNDER@BEAM", NULL }, { "@@SUPER@ARM@@@", NULL },
            { "@@MAGNET@BEAM@", NULL },
        };
        static const char k_letter[] = "CIBFEGM";
        uint8_t pal[3], w = mm1_stage_boss_weapon(frame, popped_a);
        unsigned k, x = ((unsigned)popped_a + 1u) * 2u;
        memcpy(p_text, k_wg_be12_text, sizeof p_text);
        memcpy(p_f5a, k_wg_lbf5a, MM2_ETBL_LEN_WG_LBF5A);
        memcpy(p_f5b, k_wg_lbf5b, MM2_ETBL_LEN_WG_LBF5B);
        memcpy(p_c281, k_wg_c281, sizeof p_c281);
        p_text[popped_a] = (uint8_t)k_letter[w - 1u];
        for (k = 0u; k < 14u; ++k) {
            p_text[8u + popped_a * 16u + 2u + k] = (uint8_t)k_name[w - 1u][0][k];
            if (k_name[w - 1u][1] != NULL) {
                p_text[8u + 0x13u * 16u + 2u + k] = (uint8_t)k_name[w - 1u][1][k];
            }
        }
        mm1_weapon_palette(w, pal);
        if (x < MM2_ETBL_LEN_WG_LBF5A) { p_f5a[x] = pal[1]; }
        if (x < MM2_ETBL_LEN_WG_LBF5B) { p_f5b[x] = pal[2]; }
        p_c281[popped_a] = 0u;
        ctx.text = p_text;
        ctx.name2_after = (k_name[w - 1u][1] != NULL) ? (uint8_t)(popped_a + 1u) : 0u;
        t_f5a = p_f5a;  t_f5b = p_f5b;  t_c281 = p_c281;
    }

    /* lda #$05; sta $2A — temporary zone for the two LA87E scroll-pacing calls;
     * restored to the boss index by LBB07 (pla; sta $2A) below. */
    frame->z2a_zone = 0x05u;

    /* LA87E × 2: decode the weapon-get background (bank-5 metatile streams at
     * $8F40 → NT $2400, $8F80 → NT $2000) into the PPU via LC96B/LD11B, so the
     * box/border/screen is laid down before LBB07 streams the box + text over
     * it.  Without this the old boss-room tiles remained where the box does not
     * overwrite (wrong tiles) and text was never erased. */
    ctx.wg_z09 = 0x8Fu;
    ctx.wg_z08 = 0x40u; ctx.wg_z1a = 0u;
    mm2_loop_la87e(&ctx.wg_z08, &ctx.wg_z1a, &nmi->z1b_screen_update_count,
                   wg_lca0b, wg_la53c, &ctx);
    ctx.wg_z08 = 0x80u; ctx.wg_z1a = 0u;
    mm2_loop_la87e(&ctx.wg_z08, &ctx.wg_z1a, &nmi->z1b_screen_update_count,
                   wg_lca0b, wg_la53c, &ctx);

    /* jsr LBB07 → mm2_sequence_lbb07, driven with REAL step callbacks.
     * The NMI tile-stream fields ($47/$03B7/$03B8) are the live nmi state so the
     * uploads actually reach the PPU each frame-sync. */
    mm2_sequence_lbb07(popped_a,
                       &nmi->znmi_frame,
                       &frame->z2a_zone,
                       &nmi->z47_stream_upload_count,
                       &ctx.scratch_zfd,
                       frame->obj_pattern_0356,
                       sizeof(frame->obj_pattern_0356),
                       &frame->obj_pattern_0356[0x0368u - 0x0356u],  /* $0368 */
                       &frame->obj_pattern_0356[0x0369u - 0x0356u],  /* $0369 */
                       &frame->obj_pattern_0356[0x0370u - 0x0356u],  /* $0370 */
                       &frame->obj_pattern_0356[0x0371u - 0x0356u],  /* $0371 */
                       &nmi->nmi_ld1df_addr_03b7,
                       &nmi->nmi_ld1df_stream_03b8[0],
                       &frame->obj_type_0400[0],
                       k_wg_laef9, MM2_ETBL_LEN_WG_LAEF9,
                       ctx.text, 16u,                     /* table_lbe12 = $BE12[0..15] */
                       t_f5a, MM2_ETBL_LEN_WG_LBF5A,
                       t_f5b, MM2_ETBL_LEN_WG_LBF5B,
                       t_c281, sizeof(k_wg_c281),
                       wg_lc051,
                       wg_l847e,
                       wg_la9b2,
                       wg_ld624,
                       wg_lc0ab,
                       wg_lbd34,
                       wg_lbd22,
                       wg_lbd3e,
                       wg_lbc62,
                       wg_la98b,
                       wg_lbbc9,
                       &ctx);
}

/* ============================================================================
 * Batch 24: stage-select screen (L8015/L811D, bank 0D)
 * ============================================================================*/

/* ---------------------------------------------------------------------------
 * L811D ($811D, bank 0D): boss-intro CHR tile scroll + OAM pan animation.
 *
 * Phase A (zfd=0x30 → 0): each frame advances the CHR address in
 *   obj_x_lo_0480[slot] / obj_x_hi_0460[slot] (slot = obj_draw_0680[0]) by
 *   0x20 bytes; when obj_x_lo_0480 wraps to zero the draw-counter is bumped.
 *   The NMI $03B7/$03B6/$47 fields are also updated to scroll the PPU upload
 *   window (visual only; ROM bank-5/6 CHR data omitted).
 * Phase B: copies pattern arrays, sets scroll, runs a 0x18-frame OAM-clear
 *   pacing loop, resets positions, then delegates to mm2_boss_pan_l81cd and
 *   mm2_boss_textscroll_l8200.
 * ---------------------------------------------------------------------------*/
void mm2_boss_show_l811d(MM2FrameState *frame, MM2ResetNmiState *nmi,
                          const MM2ResetNmiIO *io,
                          MM2StageInitReadByteFn read_byte, void *read_user,
                          const uint8_t *bank0d_16k, size_t bank0d_len)
{
    /* Phase-B pattern tables at $84D9 (8 bytes) and $84E1 (64 bytes). */
    /* 8 B, from the player's assets. */
    const uint8_t *k_l84d9 = fl_table(MM2_ETBL_L84D9);
    /* 64 B, from the player's assets. */
    const uint8_t *k_l84e1 = fl_table(MM2_ETBL_L84E1);

    uint8_t zfd;
    int y;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    zfd = 0x30u;

    /* ---- Phase A: tile-address scroll loop ($811D–$816F) ---- */
    do {
        uint8_t x_start;
        uint8_t slot;
        unsigned sum_lo;
        uint8_t new_lo;
        uint8_t carry;
        uint8_t src_lo, src_hi, src_bank;
        uint8_t chr_buf[0x20];
        const uint8_t *chr_src = NULL;

        /* ldx #$3F / lda $FD; and #$04; bne skip; ldx #$1F — pattern width */
        x_start = ((zfd & 0x04u) != 0u) ? 0x3Fu : 0x1Fu;
        mm2_pattern_copy_l829e(frame, x_start);
        /* ROM LD0F5 uploads $0356 every NMI; mirror into the NMI buffers so the
         * $3F/$1F palette swap (the selected-stage flash) actually shows. */
        memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
        memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);
        if (frame->port_reveal_dark) {             /* port (M9): see the flag */
            memset(nmi->pal_out_0356,       0x0F, 32u);
            memset(nmi->nmi_palette_stream, 0x0F, 32u);
        }

        /* Advance CHR tile address: obj_x_lo_0480[slot] += 0x20, carry into
         * obj_x_hi_0460[slot].  When obj_x_lo_0480 wraps to zero, bump the
         * draw-frame counter (obj_draw_0680[0]). */
        slot = frame->obj_draw_0680[0];
        /* ROM $811D captures the source pointer ($08=$0480,x / $09=$0460,x) and
         * the CHR bank ($0440,x) BEFORE advancing the tile address; LC70C then
         * streams 32 bytes from (bank:addr) into the NMI $03B8 upload buffer,
         * which LD1DF writes to CHR-RAM $0A00+ (this game is MMC1/CHR-RAM).
         * The boss-portrait CHR lives in PRG banks 3..7 at CPU $9000-$B3FF. */
        src_lo   = frame->obj_x_lo_0480[slot];   /* $08 */
        src_hi   = frame->obj_x_hi_0460[slot];   /* $09 */
        src_bank = frame->obj_x_page_0440[slot]; /* L0440,x = CHR bank */
        if (read_byte != NULL) {
            uint16_t addr = (uint16_t)(((uint16_t)src_hi << 8) | src_lo);
            uint8_t k;
            for (k = 0u; k < 0x20u; k++) {
                chr_buf[k] = read_byte(src_bank, (uint16_t)(addr + k), read_user);
            }
            chr_src = chr_buf;
        }
        sum_lo = (unsigned)frame->obj_x_lo_0480[slot] + 0x20u;
        new_lo = (uint8_t)sum_lo;
        carry  = (sum_lo >= 0x100u) ? 1u : 0u;
        frame->obj_x_lo_0480[slot] = new_lo;
        frame->obj_x_hi_0460[slot] = (uint8_t)(frame->obj_x_hi_0460[slot] + carry);
        /* PHP/BNE trick: INC $0680 only when new_lo == 0 (full wrap). */
        if (new_lo == 0u) {
            frame->obj_draw_0680[0]++;
        }

        /* CHR-copy via LC70C: stream the 32 boss-portrait bytes resolved above
         * into $03B8 (chr_src=NULL when no read_byte → count-only, as before). */
        mm2_copy32_to_03b8_lc70c(nmi->nmi_ld1df_stream_03b8, chr_src,
                                  &nmi->z47_stream_upload_count);

        /* Update PPU scroll window ($03B6/$03B7/$04A0/$04C0).
         * ROM: clc; lda $04C0; sta $03B7; adc #$20; sta $04C0;
         *      lda $04A0; sta $03B6; adc #$00; sta $04A0 */
        {
            unsigned sum_y;
            nmi->nmi_ld1df_addr_03b7 = frame->obj_y_lo_04c0[0];
            sum_y = (unsigned)frame->obj_y_lo_04c0[0] + 0x20u;
            frame->obj_y_lo_04c0[0] = (uint8_t)sum_y;
            nmi->nmi_ld1df_addr_03b6 = frame->obj_y_hi_04a0[0];
            frame->obj_y_hi_04a0[0] = (uint8_t)(frame->obj_y_hi_04a0[0] +
                                                 (sum_y >= 0x100u ? 1u : 0u));
        }

        zfd--;
        if (zfd == 0u) {
            break;
        }
        mm2_frame_sync_lc0ab(nmi, io);
    } while (1);

    /* ---- Phase B: pattern setup ($8170–$81CC) ---- */

    /* ldx #$1F; jsr $829E — pattern copy with x_start=0x1F */
    mm2_pattern_copy_l829e(frame, 0x1Fu);

    /* $8175: lda #$2C; sta $0358; lda #$11; sta $0359 — two literal entries */
    frame->obj_pattern_0356[2] = 0x2Cu;
    frame->obj_pattern_0356[3] = 0x11u;

    /* $817F: ldy #$07..0: copy k_l84d9 to obj_pattern_0356[0x10..0x17] */
    for (y = 7; y >= 0; y--) {
        frame->obj_pattern_0356[0x10 + y] = k_l84d9[y];
    }

    /* $818A: lda z$2A * 8 → X; copy k_l84e1[X..X+7] to $036E ($0356+0x18) */
    {
        uint8_t xi = (uint8_t)((frame->z2a_zone & 0x07u) * 8u);
        uint8_t yi;
        for (yi = 0u; yi < 8u; yi++) {
            frame->obj_pattern_0356[0x18u + yi] = k_l84e1[xi + yi];
        }
    }

    /* Phase-B built the boss-intro palette in $0356; mirror it to the NMI
     * upload buffers so the intro renders with the correct colours. */
    memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
    memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);

    /* $819E: sta $20, #1 — set scroll X hi */
    frame->z20_scroll_x_hi = 1u;

    /* $81A2: jsr $C723 — `lda #$01 / jsr Home_Bankswitch / ldx #$1F /
     * lda $9CD0,x / sta $03B8,x` then $03B6=$08 / $03B7=$00 / $47=$20, i.e. 32
     * bytes of bank-1 $9CD0 uploaded to CHR $0800 (tiles $80/$81).  Passing
     * NULL for the source left $03B8 holding the last boss-portrait block, so
     * those two tiles stayed wrong from stage entry until LC45D's full CHR
     * reload ~408 frames later — the post-entry `chr` window on every tape. */
    {
        uint8_t lc723_buf[0x20];
        const uint8_t *lc723_src = NULL;
        if (read_byte != NULL) {
            uint8_t k;
            for (k = 0u; k < 0x20u; k++) {
                lc723_buf[k] = read_byte(0x01u, (uint16_t)(0x9CD0u + k), read_user);
            }
            lc723_src = lc723_buf;
        }
        mm2_copy32_9cd0_lc723(nmi->nmi_ld1df_stream_03b8, lc723_src,
                               &nmi->nmi_ld1df_addr_03b6,
                               &nmi->nmi_ld1df_addr_03b7,
                               &nmi->z47_stream_upload_count);
    }

    /* $81A5: lda #$18; sta $FD → 0x18-frame OAM-clear pacing loop */
    zfd = 0x18u;
    mm2_track_queue_push_lc051(frame, 0x0Au);
    do {
        mm2_oam_clear_l8473(frame);
        mm2_frame_sync_lc0ab(nmi, io);
        zfd--;
    } while (zfd != 0u);

    /* $81B8: jsr $8465 — clear boss-object XY */
    mm2_bossobj_xy_clear_l8465(frame);

    /* $81BB–$81CA: set up boss-object position and animation counters */
    frame->obj_x_hi_0460[0] = 0x80u;
    frame->obj_y_hi_04a0[0] = 0x20u;
    frame->obj_draw_0680[0] = 0x00u;
    frame->obj_anim_06a0[0] = 0x00u;

    /* $81CD–$81FF: boss Y-pan animation (already lifted as mm2_boss_pan_l81cd).
     * Internally resets obj_draw_0680[0] to 0 each frame and increments
     * obj_y_hi_04a0[0] by 8 until it reaches 0x78, then sets obj_anim_06a0[0]++
     * and obj_flags_0420[0] = z23 & 1, and writes zfd=0, zfe=8. */
    {
        uint8_t zfd_pan = 0u;
        uint8_t zfe_pan = 0u;
        /* $81F1: `lda $23 / and #$01 / sta $0420` — $23 is the LIVE joypad-1
         * byte the NMI refreshes every frame (nmi->zjoy1_pressed).  The
         * frame-side z23_joy1 alias is only re-synced by mm2_stage_init_l84ee,
         * which this screen never routes through, so it still held the A button
         * from the last gameplay frame: $0420 stayed nonzero and L8358 kept
         * drawing the starfield in its twinkling state (tiles $80/$81, attr
         * $40) instead of settling on the static $30/$00. */
        mm2_boss_pan_l81cd(frame, nmi, io, bank0d_16k, bank0d_len,
                           &zfd_pan, &zfe_pan, nmi->zjoy1_pressed);

        /* $8200–: boss name text scroll (already lifted as mm2_boss_textscroll).
         * Receives the NMI $03B6/$03B7/$03B8 pointers for PPU streaming. */
        mm2_boss_textscroll_l8200(frame, nmi, io, bank0d_16k, bank0d_len,
                                   &nmi->nmi_ld1df_addr_03b6,
                                   &nmi->nmi_ld1df_addr_03b7,
                                   nmi->nmi_ld1df_stream_03b8);
    }
}

/* ---------------------------------------------------------------------------
 * L8015 ($8015, bank 0D): stage-select screen — init, menu loop, boss launch.
 *
 * Init: sets PPU shadow registers, calls scroll reset + nametable fill.
 * First loop (x=0..7): for each bit of z9a_weapon_lo, clears (writes zeros to)
 *   the corresponding boss name cell in the nametable if the boss is defeated.
 * OAM loop: fills oam_0200 with sprite entries for living bosses.
 * Menu loop: runs mm2_boss_body_l8312 + frame sync each frame.  Direction
 *   input updates cursor via mm2_zone_anim_map_l82ab; Start exits.
 * Boss select (z2a != 0): validates boss not already defeated, copies 6 CHR
 *   address entries into obj_x_hi_0460/obj_x_page_0440/obj_x_lo_0480, then
 *   falls into mm2_boss_show_l811d.
 * Special (z2a == 0, all defeated): sets z2a=8, resets PPU shadow, returns.
 * ---------------------------------------------------------------------------*/

/* $8671: boss-portrait CHR address hi bytes (48 entries: 8 bosses × 6 pages).
 * $86A1: matching CHR bank numbers.  Together they name the 6 source pages of
 * each boss's sprite CHR (page P of boss B = bank k_boss_chr_bank_l86a1[B*6+P]
 * at CPU $hh00 where hh = k_boss_chr_hi_l8671[B*6+P]).  Shared by the
 * stage-select boss reveal (mm2_stage_select_l8015 / mm2_boss_show_l811d) and
 * the in-fight boss-CHR loader (mm2_boss_load_body_chr).  da65 split L86A1
 * across two labels; the full contiguous table is $86A1–$86D0 (verified in
 * asm/bank13_labeled.s).  Both are indexed by boss_idx*6 (0..47). */
/* 48 B, from the player's assets (MM2_ETBL_BOSS_CHR_HI_L8671); bound in fl_bind_tables. */
static const uint8_t *k_boss_chr_hi_l8671;
/* 48 B, from the player's assets (MM2_ETBL_BOSS_CHR_BANK_L86A1); bound in fl_bind_tables. */
static const uint8_t *k_boss_chr_bank_l86a1;

/* Boss-body CHR loader for the in-stage boss FIGHT (declared in the header).
 * Reproduces the 6-page ($0A00-$0FFF, 1536-byte) boss-portrait CHR upload that
 * the stage-select reveal streams, but writes straight into a CHR-RAM buffer so
 * the fight (metasprite tiles $A0-$AD via mm2_sprite_draw_lcc77) has its CHR. */
uint8_t mm2_boss_load_body_chr(uint8_t boss_idx,
                                MM2StageInitReadByteFn read_byte, void *read_user,
                                uint8_t *chr_vram, size_t chr_vram_len)
{
    uint8_t base, p;

    if (read_byte == NULL || chr_vram == NULL) { return 0u; }
    if (boss_idx >= 8u) { return 0u; }
    if (chr_vram_len < 0x1000u) { return 0u; }

    base = (uint8_t)(boss_idx * 6u);
    for (p = 0u; p < 6u; p++) {
        uint8_t  src_bank = k_boss_chr_bank_l86a1[base + p];
        uint16_t src_addr = (uint16_t)((uint16_t)k_boss_chr_hi_l8671[base + p] << 8);
        size_t   dst      = (size_t)0x0A00u + (size_t)p * 0x100u;
        uint16_t k;
        for (k = 0u; k < 0x100u; k++) {
            chr_vram[dst + k] = read_byte(src_bank,
                                          (uint16_t)(src_addr + k), read_user);
        }
    }
    return 1u;
}

/* Boss-room sprite palette (SP2/SP3) per boss, sourced from each stage's
 * boss-room "sprite set" (the last screen's set in *_sprites_set.asm — 2 sprite
 * palette rows of 3 colours each: row A -> sprite palette 2, row B -> sprite
 * palette 3).  The boss body metasprite draws with sprite palette 3, so a
 * missing SP3 is exactly why the boss rendered as a black silhouette.
 *
 * 6 bytes per boss: {SP2 c1,c2,c3, SP3 c1,c2,c3}.  0xFF in the first byte marks
 * a boss whose table row has not been transcribed yet (only the AI-lifted
 * bosses — Air Man idx1, Wood Man idx2 — run in the C fight path today).
 * Values verified against third_party/mm2_lsmmega stage *_sprites_set files. */
static const uint8_t k_boss_sprite_pal[8][6] = {
    { 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u }, /* 0: TBD */
    /* 1: Air Man  (airman_wily2 set#3 — the boss-room set: 6 pages from
     *              bank_05 hiaddr $2B-$2D ($AB-$AD) + bank_06 hiaddr $2A-$2C
     *              ($AA-$AC), matching the body CHR table above).  SP2 = black,
     *              pale_gray,light_azure ($0F,$30,$11); SP3 = black,white_yellow,
     *              light_azure ($0F,$28,$11 — Air Man's azure body). */
    { 0x0Fu, 0x30u, 0x11u, 0x0Fu, 0x28u, 0x11u },
    /* 2: Wood Man (woodman_wily3 set#6 — the boss-room set: 6 consecutive
     *              pages from bank_06 hiaddr $2C-$31 = $AC00-$B100, matching the
     *              body CHR table above).  SP2 = black,pale_gray,white_chartreuse
     *              ($0F,$30,$29 — the chartreuse green for the orbiting leaf
     *              shield); SP3 = black,pale_red,light_orange ($0F,$36,$17 — the
     *              wood-brown body).  The earlier set#7 guess had no green and
     *              rendered the leaves white. */
    { 0x0Fu, 0x30u, 0x29u, 0x0Fu, 0x36u, 0x17u },
    { 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u }, /* 3: TBD */
    { 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u }, /* 4: TBD */
    { 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u }, /* 5: TBD */
    /* 6: Metal Man (metalman set#2 — the boss-room set: 6 pages from bank_03
     *              hiaddr $B0-$B3 + bank_05 hiaddr $AA,$AB, matching the body
     *              CHR table above).  SP2 = black,pale_gray,light_rose
     *              ($0F,$30,$15); SP3 = black,white_yellow,light_rose
     *              ($0F,$28,$15 — Metal Man's yellow-and-rose body).  Verified
     *              against metalman_sprites_set.asm sprite-set #2. */
    { 0x0Fu, 0x30u, 0x15u, 0x0Fu, 0x28u, 0x15u },
    { 0xFFu, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u }  /* 7: TBD */
};

uint8_t mm2_boss_load_body_palette(uint8_t boss_idx, uint8_t *pal32, size_t len)
{
    const uint8_t *row;

    if (pal32 == NULL) { return 0u; }
    if (boss_idx >= 8u) { return 0u; }
    if (len < 32u) { return 0u; }

    row = k_boss_sprite_pal[boss_idx];
    if (row[0] == 0xFFu) { return 0u; }   /* no transcribed palette for this boss */

    /* Sprite palette 2 = PPU $3F19-$3F1B = pal32[25..27].
     * Sprite palette 3 = PPU $3F1D-$3F1F = pal32[29..31] (boss body). */
    pal32[25] = row[0];
    pal32[26] = row[1];
    pal32[27] = row[2];
    pal32[29] = row[3];
    pal32[30] = row[4];
    pal32[31] = row[5];
    return 1u;
}

/* Port (M9, the Mega Game select; NOT a lift): the stage select's picture
 * as L8015 draws it -- the mode-0 CHR and the $AE00 nametable (L843C), the
 * beaten bosses' portraits cleared, the 32-byte palette (L829E), the living
 * bosses' faces in OAM -- without its loop.  `frame` is a scratch state
 * (its $9A: the beaten bosses); `io` and `chr_out` a scratch PPU.  Also
 * returns each boss's face sprites (4-byte OAM entries): first and count. */
void mm2_stage_select_draw(MM2FrameState *frame, const MM2ResetNmiIO *io,
                           MM2StageInitReadByteFn read_byte, void *read_user,
                           uint8_t *chr_out, size_t chr_out_len,
                           uint8_t face_first[8], uint8_t face_count[8])
{
    const uint8_t *k_l8531 = fl_table(MM2_ETBL_L8531);
    const uint8_t *k_l8539 = fl_table(MM2_ETBL_L8539);
    const uint8_t *k_l85fd = fl_table(MM2_ETBL_L85FD);
    const uint8_t *k_l8605 = fl_table(MM2_ETBL_L8605);
    const uint8_t *k_l8541 = fl_table(MM2_ETBL_L8541);
    uint8_t xi, ki, oam_y = 0u, mask;
    if (frame == NULL || k_l8531 == NULL || k_l8539 == NULL || k_l85fd == NULL ||
        k_l8605 == NULL || k_l8541 == NULL) { return; }
    mm2_nametable_fill_l843c(io, read_byte, read_user, chr_out, chr_out_len);
    mask = frame->z9a_weapon_lo;
    for (xi = 0u; xi < 8u; xi++, mask >>= 1) {
        uint8_t hi = k_l8531[xi], lo = k_l8539[xi];
        if (!(mask & 1u) || io == NULL || io->ppu_addr_write == NULL) { continue; }
        for (ki = 0u; ki < 4u; ki++) {
            uint8_t di;
            io->ppu_addr_write(io->user, hi);
            io->ppu_addr_write(io->user, lo);
            for (di = 0u; di < 4u; di++) { io->ppu_data_write(io->user, 0x00u); }
            lo = (uint8_t)(lo + 0x20u);
        }
    }
    mm2_pattern_copy_l829e(frame, 0x1Fu);
    mm2_oam_clear_l8473(frame);
    mask = frame->z9a_weapon_lo;
    for (xi = 0u; xi < 8u; xi++, mask >>= 1) {
        face_first[xi] = (uint8_t)(oam_y / 4u);
        face_count[xi] = 0u;
        if (mask & 1u) { continue; }
        for (ki = 0u; ki < k_l8605[xi]; ki++) {
            frame->oam_0200[oam_y] = k_l8541[(uint8_t)(k_l85fd[xi] + ki)];
            oam_y++;
        }
        face_count[xi] = (uint8_t)(k_l8605[xi] / 4u);
    }
}

/* Port (M9, the Mega Game select; NOT a lift): the stage select's boss
 * reveal for zone 0-7, as L8015 plays it after a pick ($80E5 on: the reveal
 * track, the boss's six CHR pages, L811D's pan and name), on the stage
 * select's own screen set up as L8015 sets it up (mm2_stage_select_draw,
 * the palette to the NMI, the blanked frames, LA51D). */
void mm2_boss_reveal(MM2FrameState *frame, MM2ResetNmiState *nmi,
                     const MM2ResetNmiIO *io,
                     MM2StageInitReadByteFn read_byte, void *read_user,
                     const uint8_t *bank0d_16k, size_t bank0d_len,
                     uint8_t *chr_out, size_t chr_out_len, uint8_t zone)
{
    uint8_t first[8], count[8], xi, base;
    if (frame == NULL || nmi == NULL || zone >= 8u ||
        k_boss_chr_hi_l8671 == NULL || k_boss_chr_bank_l86a1 == NULL) { return; }
    frame->port_audio_mm1 = 0u;
    nmi->zppu_ctrl = 0x10u;
    nmi->zppu_mask = 0x06u;
    mm2_scroll_reset_l847e(frame, nmi);
    mm2_stage_select_draw(frame, io, read_byte, read_user, chr_out, chr_out_len, first, count);
    memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
    memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);
    for (xi = 0u; xi < 5u; xi++) { mm2_frame_blank_lc0ab(nmi, io); }
    mm2_ppu_enable_gameplay_la51d(frame, nmi);
    mm2_frame_sync_lc0ab(nmi, io);
    mm2_track_queue_push_lc051(frame, 0x3Au);
    frame->z2a_zone = zone;
    base = (uint8_t)(zone * 6u);
    for (xi = 0u; xi < 6u; xi++) {
        frame->obj_x_hi_0460[xi]   = k_boss_chr_hi_l8671[base + xi];
        frame->obj_x_page_0440[xi] = k_boss_chr_bank_l86a1[base + xi];
        frame->obj_x_lo_0480[xi]   = 0x00u;
    }
    frame->obj_y_hi_04a0[0] = 0x0Au;
    frame->obj_y_lo_04c0[0] = 0x00u;
    frame->obj_draw_0680[0] = 0x00u;
    /* Not the select grid: L811D's opening frames (the boss's CHR streamed
     * in) show the reveal's own nametable ($2400, which L811D turns to after
     * them), dark (port_reveal_dark), with no faces. */
    frame->z20_scroll_x_hi = 1u;
    mm2_oam_clear_l8473(frame);
    frame->port_reveal_dark = 1u;
    mm2_boss_show_l811d(frame, nmi, io, read_byte, read_user, bank0d_16k, bank0d_len);
    frame->port_reveal_dark = 0u;
}

void mm2_stage_select_l8015(MM2FrameState *frame, MM2ResetNmiState *nmi,
                              const MM2ResetNmiIO *io,
                              MM2StageInitReadByteFn read_byte, void *read_user,
                              const uint8_t *bank0d_16k, size_t bank0d_len,
                              uint8_t *chr_out, size_t chr_out_len)
{
    if (frame != NULL) { frame->port_audio_mm1 = 0u; }   /* port: back to MM2 audio */
    /* ── ROM tables ── */

    /* $8531/$8539: PPU nametable addresses (hi/lo) for each boss's name area. */
    /* 8 B, from the player's assets. */
    const uint8_t *k_l8531 = fl_table(MM2_ETBL_L8531);
    /* 8 B, from the player's assets. */
    const uint8_t *k_l8539 = fl_table(MM2_ETBL_L8539);

    /* $85FD: OAM source address (index into k_l8541) per boss slot. */
    /* 8 B, from the player's assets. */
    const uint8_t *k_l85fd = fl_table(MM2_ETBL_L85FD);

    /* $8605: number of OAM bytes to copy per boss slot. */
    /* 8 B, from the player's assets. */
    const uint8_t *k_l8605 = fl_table(MM2_ETBL_L8605);

    /* $8541: flat OAM sprite-data table (all boss sprites concatenated),
     * 188 bytes ($8541–$85FC in bank 0D).  Entries are indexed by the k_l85fd
     * byte offsets above with k_l8605 byte counts; the largest slot (offset
     * $A4=164, count $18=24) reaches offset 187, so the whole 188-byte table
     * must be present or the later boss faces read out-of-bounds garbage. */
    /* 188 B, from the player's assets. */
    const uint8_t *k_l8541 = fl_table(MM2_ETBL_L8541);

    /* $865F: maps cursor position (z2a 1..8) to boss bit index in z9a_weapon_lo.
     * Index 0 is unused (z2a==0 is the "all bosses" slot). */
    /* 16 B, from the player's assets. */
    const uint8_t *k_l865f = fl_table(MM2_ETBL_L865F);

    /* $86D1: single-bit defeat masks for bosses 0..7. */
    /* 8 B, from the player's assets. */
    const uint8_t *k_l86d1 = fl_table(MM2_ETBL_L86D1);

    uint8_t xi;

    if (frame == NULL || nmi == NULL) {
        return;
    }

    /* ── Init ($8015–$8028) ── */
    nmi->zppu_ctrl = 0x10u;   /* $F7 */
    nmi->zppu_mask = 0x06u;   /* $F8 */
    mm2_scroll_reset_l847e(frame, nmi);
    /* L843C: CHR upload (mode 0) — the ROM's stage-select entry does
     * `lda #$00 / jsr LC644`.  When chr_out is non-NULL (SDL host passes its
     * PPU CHR-RAM buffer) the upload runs in-core, faithfully matching the ROM
     * regardless of whether stage-select was reached via the title or via a
     * boss-clear re-entry.  Headless callers (traces/tests) pass chr_out=NULL,
     * skipping the upload so their PPU capture stays byte-identical.
     * read_byte/read_user are always passed so the bank-$0B:$AE00 stage-select
     * nametable (LC628) is written to $2000 and the PPU address advances to
     * $2400 for the k_l863f border rows. */
    mm2_nametable_fill_l843c(io, read_byte, read_user, chr_out, chr_out_len);

    /* ── Defeated-boss nametable clear ($802F–$8067) ──
     * For each bit of z9a_weapon_lo: if boss is defeated (bit=1), write four
     * rows of FOUR zero bytes to the boss's PPU name area.
     *
     * $804D is `ldy #$04 / lda #$00 / sta $2007 / dey / bne` -- the store comes
     * before the DEY, so the loop runs for Y = 4,3,2,1: four bytes, not five.
     * The port wrote five, which blacked out the tile column to the right of
     * every cleared portrait. */
    {
        uint8_t boss_mask = frame->z9a_weapon_lo;
        for (xi = 0u; xi < 8u; xi++) {
            if (boss_mask & 1u) {
                uint8_t ppu_hi = k_l8531[xi];
                uint8_t ppu_lo = k_l8539[xi];
                uint8_t ki;
                for (ki = 0u; ki < 4u; ki++) {
                    if (io != NULL && io->ppu_addr_write != NULL) {
                        io->ppu_addr_write(io->user, ppu_hi);
                        io->ppu_addr_write(io->user, ppu_lo);
                    }
                    if (io != NULL && io->ppu_data_write != NULL) {
                        uint8_t di;
                        for (di = 0u; di < 4u; di++) {   /* ldy #$04 */
                            io->ppu_data_write(io->user, 0x00u);
                        }
                    }
                    ppu_lo = (uint8_t)(ppu_lo + 0x20u);
                }
            }
            boss_mask = (uint8_t)(boss_mask >> 1u);
        }
    }

    /* ── OAM sprite fill ($8068–$8099) ── */
    mm2_pattern_copy_l829e(frame, 0x1Fu);
    /* L829E loads the 32-byte stage-select palette (L8499) into ROM $0356.
     * In the state split, $0356 has three aliases: frame->obj_pattern_0356
     * (written above), nmi->pal_out_0356 and nmi->nmi_palette_stream (what
     * LD0F5 uploads to $3F00 each NMI).  Mirror the palette into the NMI
     * upload buffers so the stage-select colours actually reach the host —
     * palette animation is disabled here (pal_step_speed_0355=0) so LC427
     * will not clobber it. */
    memcpy(nmi->pal_out_0356,       frame->obj_pattern_0356, 32u);
    memcpy(nmi->nmi_palette_stream, frame->obj_pattern_0356, 32u);
    mm2_oam_clear_l8473(frame);

    {
        uint8_t boss_mask = frame->z9a_weapon_lo;
        uint8_t oam_y = 0u;
        for (xi = 0u; xi < 8u; xi++) {
            if (!(boss_mask & 1u)) {
                /* Boss xi is alive: copy sprite entries from k_l8541. */
                uint8_t byte_count = k_l8605[xi];
                uint8_t src = k_l85fd[xi];
                uint8_t ki;
                for (ki = 0u; ki < byte_count; ki++) {
                    /* oam_0200 is 256 bytes; oam_y is uint8_t, always in range */
                    frame->oam_0200[oam_y] = k_l8541[src];
                    oam_y++;
                    src++;
                }
            }
            boss_mask = (uint8_t)(boss_mask >> 1u);
        }
    }

    /* The ROM holds rendering and NMI disabled while the stage-select assets
     * settle (its LC644 CHR upload), for five frames before LA51D re-enables
     * gameplay rendering.  Those five are NOT uniform -- probing the ROM over
     * targetedBugs 18449-18454 ($F7 drops to $10 on 18449 and returns to $90
     * on 18454):
     *
     *   18450-18453  NMI does not run at all: $1C, $4A and $23/$25/$27 all hold
     *   18454        one NMI: $4A steps (6C -> 7E) and the joypad is read,
     *                but $1C is still held at $8F (it only moves on 18455)
     *
     * Running five full frame syncs and patching $1C afterwards -- as this did
     * -- kept $1C right but read the joypad four extra times, clearing the $27
     * new-press edge the ROM carries across the blank, and left $4A a step
     * behind because the resume frame's step was cancelled with it. */
    for (xi = 0u; xi < 4u; xi++) {
        mm2_frame_blank_lc0ab(nmi, io);
    }

    /* The fifth frame is NOT a frame sync -- the ROM runs none for it.  It is
     * the transfer loop's own last frame, on which LA51D's `sta $2000`
     * re-enables NMI inside vblank and fires one immediate NMI.  That NMI
     * short-circuits on `lda $1D / bne` ($1D is still non-zero from the last
     * full NMI), so it skips the entire body -- PPU uploads, `inc $1C` AND the
     * audio driver -- and only reaches the $4A step before its RTI.
     *
     * Whether the NMI fires at all on this frame is a sub-frame race and varies
     * per tape: targetedBugs enters this site four times and only the third
     * (f18454) has it (`prng=1`); the other three and airman's single entry are
     * all quiet.  So the $4A step is NOT unconditional -- it comes from the lag
     * schedule, which records exactly the frames where it happened.
     *
     * So: the frame elapses and $4A steps; $1C, $23/$25/$27 and the audio
     * driver do not.  ($25 <- $23 and the $27 recompute belong to the LC0AB at
     * $80A8, which completes on the NEXT frame -- hence $27 still reads 08 at
     * the end of 18454 and clears on 18455.) */
    mm2_frame_blank_lc0ab(nmi, io);

    /* $809A: jsr LA51D — re-enable render + NMI. */
    mm2_ppu_enable_gameplay_la51d(frame, nmi);

    /* ── Post-OAM setup ($809D–$80A8) ── */
    mm2_track_queue_push_lc051(frame, 0x0Cu);
    frame->z2a_zone  = 0u;
    mm2_frame_sync_lc0ab(nmi, io);

    /* ── Menu loop + selection ($80AB–$80E2) ──
     * ROM:
     *   L80AB: lda $27 / and #$08 / bne $80C8      ; Start -> selection
     *          lda $27 / and #$F0 / beq $80BF
     *          lda #$2F / jsr LC051 / jsr L82AB    ; cursor-move SFX + move
     *   L80BF: jsr L8312 / jsr LC0AB / jmp L80AB   ; draw, sync, loop
     *   $80C8: ldx $2A / bne $80D9
     *          lda $9A / cmp #$FF / bne $80BF      ; slot 0, not all cleared
     *          lda #$08 / sta $2A / jmp L829A      ; -> Wily castle
     *   $80D9: ldy $865F,x / lda $9A / and $86D1,y
     *          bne $80BF                           ; ALREADY DEFEATED -> keep looping
     *          sty $2A                             ; commit the boss index
     *
     * Both rejected selections branch back to L80BF, i.e. they stay in the
     * menu.  The C model used to break out of the loop and `return` on the
     * already-defeated case, leaving $2A holding the CURSOR SLOT rather than a
     * boss index -- so picking a cleared boss dropped the caller straight into
     * whatever zone that slot number happened to name, with no boss reveal.
     * (targetedBugs: selecting a cleared Metal Man entered Crash Man's stage.)
     * Modelled as one loop so both rejections fall through to the L80BF tail. */
    for (;;) {
        uint8_t joy = nmi->zjoy1_pressed_bits;  /* $27 after LC0AB */

        if (joy & 0x08u) {
            /* $80C8: Start pressed — process the selection. */
            if (frame->z2a_zone == 0u) {
                /* $80CC: slot 0 = the all-bosses-cleared / Wily slot. */
                if (frame->z9a_weapon_lo == 0xFFu) {
                    /* $80D2: lda #$08 / sta $2A / jmp L829A */
                    frame->z2a_zone = 0x08u;
                    mm2_ppu_reset_shadow_la52d(frame, nmi);
                    return;
                }
                /* $80D0: bne $80BF — not all cleared, stay in the menu. */
            } else {
                uint8_t boss_idx    = k_l865f[frame->z2a_zone];
                uint8_t defeat_mask = (boss_idx < 8u) ? k_l86d1[boss_idx] : 0u;

                if ((frame->z9a_weapon_lo & defeat_mask) == 0u) {
                    /* $80E3: sty $2A — commit the boss index and reveal. */
                    frame->z2a_zone = boss_idx;
                    break;
                }
                /* $80E1: bne $80BF — already defeated, stay in the menu. */
            }
        } else if (joy & 0xF0u) {
            /* Direction pressed — play SFX and move cursor.
             * $27 (joy edges) lives in nmi->zjoy1_pressed_bits; mirror it into
             * the frame alias z27_anim_phase that mm2_zone_anim_map_l82ab reads
             * ($27 is a single ZP address in the ROM). */
            frame->z27_anim_phase = joy;
            mm2_track_queue_push_lc051(frame, 0x2Fu);
            mm2_zone_anim_map_l82ab(frame);
        }

        /* L80BF: jsr L8312 / jsr LC0AB / jmp L80AB */
        mm2_boss_body_l8312(frame, nmi);
        mm2_frame_sync_lc0ab(nmi, io);
    }

    /* $80E5: lda #$3A / jsr LC051 — boss-reveal track. */
    mm2_track_queue_push_lc051(frame, 0x3Au);

    {
        uint8_t boss_idx = frame->z2a_zone;   /* $2A now holds the boss index */

        /* $80E9: compute the k_l8671 CHR-table base (z2a * 6). */
        {
            uint8_t base = (uint8_t)(boss_idx * 2u);
            base = (uint8_t)(base + (uint8_t)(boss_idx * 4u)); /* z2a*6 */
            for (xi = 0u; xi < 6u; xi++) {
                frame->obj_x_hi_0460[xi]    = k_boss_chr_hi_l8671[base + xi];
                frame->obj_x_page_0440[xi]  = k_boss_chr_bank_l86a1[base + xi];
                frame->obj_x_lo_0480[xi]    = 0x00u;
            }
        }
    }

    /* $810C–$811B: set initial boss-object position and fall into L811D. */
    frame->obj_y_hi_04a0[0] = 0x0Au;
    frame->obj_y_lo_04c0[0] = 0x00u;
    frame->obj_draw_0680[0] = 0x00u;

    /* Fall through into boss-show animation (ROM: lda #$30; sta $FD; …L811D). */
    mm2_boss_show_l811d(frame, nmi, io, read_byte, read_user,
                        bank0d_16k, bank0d_len);
}
