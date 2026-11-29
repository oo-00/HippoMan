/* mm1l_player.c -- Mega Man, lifted (docs/MM1_LIFT_PLAN.md, L2): bank 5's
 * 5:94A8 _megaman_on_stage and the routines under it -- running, the jump,
 * landing (on the map, a lift or the Magnet Beam), the ladders, the poses
 * he is held in (hit, a weapon's throw, the teleport).  Transcribed from
 * the ROM with the lsmmega disassembly's names, cited by bank:address. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))

int  mm1l_use_weapons(Mm1lMachine *m);                   /* mm1l_weapons.c, 5:A71E (1: the caller left) */

/* 5:9691 @check_collision: Mega Man's feet against a platform at screen
 * $07, x $06 (half width $09), top $08, this frame's fall: carry and A =
 * the platform's top less 16. */
static int platform_collision(Mm1lMachine *m, uint8_t *a)
{
    unsigned s;
    uint8_t v, hi;
    v = (uint8_t)(R(A_OBJ_Y) + 0x0Eu);
    R(0x04) = v;
    if (v >= R(0x08)) { return 0; }
    s = (unsigned)R(A_OBJ_Y_FRAC) - R(A_OBJ_Y_SPEED_FRAC);
    if ((uint8_t)(R(0x04) - R(A_OBJ_Y_SPEED) - ((s >> 8) & 1u)) < R(0x08)) { return 0; }
    s = (unsigned)R(A_OBJ_X) - R(0x06);
    R(0x04) = (uint8_t)s;
    s = (unsigned)R(A_OBJ_SCREEN) - R(0x07) - ((s >> 8) & 1u);
    hi = (uint8_t)s;
    if (s >> 8) {                                      /* to the left */
        if ((uint8_t)~hi != 0u) { return 0; }
        R(0x04) = (uint8_t)((uint8_t)~R(0x04) + 1u);
    } else if (hi != 0u) {
        return 0;
    }
    if (R(0x09) < R(0x04)) { return 0; }
    *a = (uint8_t)(R(0x08) - 0x10u);
    return 1;
}

/* 5:9634 _no_damage_collision: the Magnet Beam's platforms and the Foot
 * Holders Mega Man lands on: the y to stand at, or 0. */
static uint8_t no_damage_collision(Mm1lMachine *m)
{
    uint8_t a;
    int x;
    if (R(Z_WEAPON_FIRING) == 0xC7u) {
        for (x = 0; x < 0x10; ++x) {
            if (R(A_MAGNET_TIMER + (unsigned)x) == 0u) { continue; }
            R(0x07) = R(A_MAGNET_SCREEN + (unsigned)x);
            R(0x06) = R(A_MAGNET_X + (unsigned)x);
            R(0x09) = (uint8_t)(((R(A_MAGNET_LEN + (unsigned)x) & 0x7Cu) << 1) + 0x10u);
            R(0x08) = R(A_MAGNET_Y + (unsigned)x);
            if (platform_collision(m, &a)) { return a; }
        }
    }
    x = R(Z_FOOT_HOLDER_INDEX);
    if (x == 0) { return 0u; }
    for (--x; x >= 0; --x) {
        R(0x07) = R(A_FOOT_SCREEN + (unsigned)x);
        R(0x06) = R(A_FOOT_X + (unsigned)x);
        R(0x09) = 0x14u;
        R(0x08) = R(A_FOOT_Y + (unsigned)x);
        if (platform_collision(m, &a)) {
            R(Z_CUR_FOOT_HOLDER) = (uint8_t)(R(A_FOOT_FLAG + (unsigned)x) | 0x80u);
            return a;
        }
    }
    return 0u;
}

/* 5:987B _change_direction: facing as Right is held. */
void mm1l_change_direction(Mm1lMachine *m)
{
    R(A_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG) & (uint8_t)~F_RIGHT) | ((R(Z_JOY1) & 0x80u) >> 1));
}

static void run_megaman_on_stage(Mm1lMachine *m);

/* 5:9730 _handle_megaman_heavily_objects_unforced */
static void heavily_unforced(Mm1lMachine *m)
{
    R(A_OBJ_FLAG) = (uint8_t)(R(A_OBJ_FLAG) & F_RIGHT);
    R(A_OBJ_POINTER) = 0u;
    R(Z_JOY1_FRAME) = 0u;
    run_megaman_on_stage(m);
}

/* 5:974A _handle_special_megaman_objects: pose Y set (the teleport's and
 * the hit's sounds; the hit's star, slot $16 on); its y speed ($00/$01)
 * given; the teleport freezes the rest. */
static void handle_special_megaman_objects(Mm1lMachine *m, uint8_t y)
{
    if (y == R(A_OBJ_POINTER)) {
        if (y == 0x13u && (R(A_OBJ_FRAMESET) & 0x1Fu) == 1u) { goto cont; }
        goto frozen;
    }
    R(A_OBJ_POINTER) = y;
    if (y == 0x14u) { mm1l_track_queue(m, 0x20u); }    /* track_teleport */
    if (y == 0x12u) {
        uint8_t x = 0x16u;
        if (!mm1l_check_object(m, &x)) {
            mm1l_object_speed_init(m, x, 8u);
            R(Z_OBJ_RAM_INDEX) = 0u;
            mm1l_generate_object_common(m, 0u, x);
            R(A_OBJ_POINTER + x) = 0x19u;
            ++R(A_OBJ_FRAMESET + x);
            R(A_OBJ_FLAG + x) = 0x08u;
            R(A_OBJ_Y_SPEED_FRAC + x) = 0x08u;
            mm1l_write_special_xspeed(m, x);
        }
        mm1l_track_queue(m, 0x16u);                    /* track_megaman_hit */
    }
    R(A_OBJ_FRAMESET) = 1u;
    R(A_OBJ_TIMER) = 0u;
cont:
    if (y != 0x14u && y != 0x6Eu) {
        R(A_OBJ_Y_SPEED_FRAC) = R(0x00);
        R(A_OBJ_Y_SPEED) = R(0x01);
    }
frozen:
    if (y == 0x14u) { mm1l_short_frozen(m); }
}

/* 5:96DB _handle_megaman_heavily_objects: A the flag's low nibble (1-4):
 * the pose ($9740 + 2A: the teleport $14, knocked back $13, hit $12, the
 * throw $6E) and its y speed; while its counter runs, moved as the pose
 * says (backwards but the throw's). */
static void handle_heavily(Mm1lMachine *m, uint8_t a)
{
    uint8_t x = (uint8_t)(a << 1), y, v;
    y = RD(0x9740u + x);
    v = RD(0x9741u + x);
    R(0x00) = (uint8_t)(v & 0xF0u);
    R(0x01) = (uint8_t)(v & 0x0Fu);
    handle_special_megaman_objects(m, y);
    if (R(A_OBJ_FRAMESET) == 0u) {
        heavily_unforced(m);
        return;
    }
    mm1l_ice_tsa_move(m);
    a = R(Z_ENTIRE_TOWARD);
    x = R(A_OBJ_POINTER);
    if (x == 0x6Eu) {
        a ^= F_RIGHT;
    } else if (x == 0x14u) {
        R(A_OBJ_X_SPEED_FRAC) = 0u;
        R(A_OBJ_X_SPEED) = 0u;
        a ^= F_RIGHT;
    }
    if (a & F_RIGHT) {
        mm1l_bosses_leftward(m, R(Z_OBJ_RAM_INDEX));
    } else {
        mm1l_bosses_rightward(m, R(Z_OBJ_RAM_INDEX));
    }
    mm1l_objects_screen_moving(m);
    mm1l_check_tsa_collision(m);
    a = no_damage_collision(m);
    (void)mm1l_objects_vertical_moving(m);
    if (a != 0u) { R(A_OBJ_Y) = a; }
}

/* 5:9865 / 5:986E: the ladder's endings. */
static void jump_on_ladder(Mm1lMachine *m)
{
    R(A_OBJ_Y_SPEED_FRAC) = 0x40u;
    R(A_OBJ_Y_SPEED) = 0xFFu;
    heavily_unforced(m);
}

/* 5:97DE _climbing_ladder: Up/Down climb (pose $15, $17 at the top), A
 * lets go, B shoots (facing by Left/Right). */
static void climbing_ladder(Mm1lMachine *m)
{
    uint8_t a, x, y;
    R(A_OBJ_POINTER) = 0x15u;
    if (R(Z_JOY1_BITS) & 0x02u) {
        if (R(Z_JOY1) & 0xC0u) { mm1l_change_direction(m); }
        R(A_OBJ_TIMER) = 0x1Fu;
        if (mm1l_use_weapons(m)) { return; }
        R(A_OBJ_FRAMESET) = (uint8_t)(R(A_OBJ_FRAMESET) & 0xF0u);
        return;
    }
    a = (uint8_t)(R(Z_JOY1) & 0x31u);
    if (a == 0u) {
        R(A_OBJ_FRAMESET) = (uint8_t)(R(A_OBJ_FRAMESET) & 0xF0u);
        return;
    }
    a &= 0x30u;
    if (a == 0u) { jump_on_ladder(m); return; }
    if (a & 0x10u) {
        y = 0u;
        x = 0xC0u;
        a = (uint8_t)(R(Z_LADDER_FLAG) & 0x0Cu);
        if (a == 0u) {                                 /* off the ladder's top: onto it */
            R(A_OBJ_Y) = (uint8_t)((R(A_OBJ_Y) & 0xF0u) - 0x0Cu);
            jump_on_ladder(m);
            return;
        }
        if (!(a & 0x08u)) { R(A_OBJ_POINTER) = 0x17u; }
    } else {
        if (R(Z_LADDER_FLAG) == 1u) { R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) + 0x0Cu); }
        y = 0xFFu;
        x = 0x40u;
        if ((R(Z_LADDER_FLAG) & 0x0Cu) == 0u) { R(A_OBJ_POINTER) = 0x17u; }
    }
    if (R(A_OBJ_TIMER) != 0u) {                        /* shooting: held */
        x = 0u;
        y = 0u;
    }
    R(A_OBJ_Y_SPEED) = y;
    R(A_OBJ_Y_SPEED_FRAC) = x;
    mm1l_check_tsa_collision(m);
    if (R(Z_LADDER_FLAG) == 0u) { jump_on_ladder(m); return; }
    if (mm1l_objects_vertical_moving(m)) { jump_on_ladder(m); }
}

/* 5:97BD _ladder_tsa: onto the ladder (centred on it), then climbing. */
static void ladder_tsa(Mm1lMachine *m)
{
    R(A_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG) | 0x10u) ^ F_RIGHT);
    R(A_OBJ_FRAMESET) = 0u;
    R(A_OBJ_TIMER) = 0u;
    R(Z_OBJ_X) = (uint8_t)(R(Z_LADDER_UPPER_X) + 8u);
    R(Z_OBJ_SCREEN) = R(A_OBJ_SCREEN);
    mm1l_objects_screen_moving(m);
    climbing_ladder(m);
}

/* 5:94E7 _run_megaman_on_stage: in water every fourth frame slowed; the
 * run (pose 3 on the first frame of a press), the move, the shot, the
 * jump (4.$DF), landing (the lift's or platform's top), the stand and
 * the run's poses. */
static void run_megaman_on_stage(Mm1lMachine *m)
{
    uint8_t a;
    if (R(Z_RUNNING_TYPE) != 0u && (R(Z_NMI_FRAME) & 3u) == 0u) {
        R(Z_WATER_DELAY) = 1u;
        ++R(A_OBJ_FROZEN);
        return;
    }
    R(Z_WATER_DELAY) = 0u;
    R(Z_RUNNING_TYPE) = 0u;
    if (R(Z_JOY1) & 0xC0u) {
        if (!(R(Z_JOY1_FRAME) & 0xC0u)) {
            R(A_OBJ_POINTER) = 3u;
            R(A_OBJ_FRAMESET) = 0u;
            R(A_OBJ_TIMER) = 0u;
        }
        mm1l_change_direction(m);
        R(A_OBJ_FLAG) = (uint8_t)(R(A_OBJ_FLAG) | 0x80u);
    }
    mm1l_ice_tsa_move(m);
    if (R(Z_ENTIRE_TOWARD) & F_RIGHT) {
        mm1l_bosses_rightward(m, R(Z_OBJ_RAM_INDEX));
    } else {
        mm1l_bosses_leftward(m, R(Z_OBJ_RAM_INDEX));
    }
    mm1l_objects_screen_moving(m);
    mm1l_check_tsa_collision(m);
    if ((R(Z_JOY1_BITS) & 0x02u) && mm1l_use_weapons(m)) { return; }   /* (the Hyper Bomb's: 5:A7CA) */
    if (!(R(A_OBJ_Y_SPEED) & 0x80u)) {
        if (mm1l_objects_vertical_moving(m)) { return; }   /* the head hit */
        if (!(R(Z_JOY1) & 0x01u)) {                    /* A let go: the rise cut to 1 */
            a = R(A_OBJ_Y_SPEED);
            if (!(a & 0x80u) && a > 1u) {
                R(A_OBJ_Y_SPEED) = 1u;
                R(A_OBJ_Y_SPEED_FRAC) = 0u;
            }
        }
        goto jump_up;
    }
    /* 5:9571 @start_landing */
    a = no_damage_collision(m);
    if (!mm1l_objects_vertical_moving(m)) {
        if (a == 0u) { goto jump_up; }
        R(A_OBJ_Y) = a;
    }
    a = R(A_OBJ_POINTER);
    if (a == 0x09u || a == 0x6Fu) {
        if (a == 0x6Fu) { R(A_OBJ_POINTER) = 0x09u; }
        mm1l_track_queue(m, 0x19u);                    /* track_landing */
    }
    /* 5:959B (the pad 2 test is AND #0: never) */
    R(Z_LAST_Y) = R(A_OBJ_Y);
    if (R(Z_JOY1_BITS) & 0x01u) {
        R(A_OBJ_Y_SPEED) = 4u;
        R(A_OBJ_Y_SPEED_FRAC) = 0xDFu;
        return;
    }
    if (R(A_OBJ_FLAG) & 0x80u) {                       /* @running */
        a = R(A_OBJ_POINTER);
        if (a == 0x09u || (a == 0x03u && R(A_OBJ_FRAMESET) == 0x22u)) {
            R(A_OBJ_POINTER) = 6u;
            R(A_OBJ_FRAMESET) = 0u;
        }
        return;
    }
    if (R(Z_JOY1_FRAME) & 0xC0u) {                     /* @released */
        if (R(A_OBJ_POINTER) != 0x06u) { goto stand; }
        a = 0x0Cu;
    } else {
        if (R(A_OBJ_POINTER) != 0x09u) { goto not_jump; }
        R(Z_ICE_X_FRAC) = 0u;
        R(Z_ICE_X) = 0u;
        a = 0x0Fu;
    }
    R(A_OBJ_POINTER) = a;
    R(A_OBJ_FRAMESET) = 1u;
not_jump:
    if (R(A_OBJ_FRAMESET) != 0u) { return; }
stand:
    R(A_OBJ_POINTER) = 0u;
    R(A_OBJ_FRAMESET) = 0u;
    return;
jump_up:
    R(A_OBJ_POINTER) = 9u;
    R(A_OBJ_FRAMESET) = 0u;
}

/* 5:94A8 _megaman_on_stage */
void mm1l_megaman_on_stage(Mm1lMachine *m)
{
    uint8_t a;
    R(Z_OBJ_RAM_INDEX) = 0u;
    R(A_OBJ_FLAG) = (uint8_t)(R(A_OBJ_FLAG) & 0x7Fu);
    a = (uint8_t)(R(A_OBJ_FLAG) & 0x0Fu);
    if (a != 0u) {
        handle_heavily(m, a);
        return;
    }
    if ((R(A_OBJ_TIMER) & 0xF0u) == 0x20u) {
        run_megaman_on_stage(m);
        return;
    }
    if (R(A_OBJ_FLAG) & 0x10u) {
        climbing_ladder(m);
        return;
    }
    if ((R(Z_LADDER_FLAG) & 0x7Fu) == 0u || (R(Z_JOY1) & 0x30u) == 0u) {
        run_megaman_on_stage(m);
        return;
    }
    a = (uint8_t)((R(Z_JOY1) & 0x30u) | R(Z_LADDER_FLAG));
    if (a == 0x11u || a == 0x2Eu) {
        run_megaman_on_stage(m);
        return;
    }
    ladder_tsa(m);
}
