/* mm1l_enemies.c -- MM1's enemies, lifted (docs/MM1_LIFT_PLAN.md, L2-L3): the
 * enemies' routines by id (5:AA29 _run_enemies_ai's table at 5:AA3B) and
 * the helpers they share (5:BE49-BF75, 5:AFA3, 5:B3A5, 5:ADD4-AF25).
 * Transcribed from the ROM with the lsmmega disassembly's names, cited by
 * bank:address; L3: all six Robot Masters' stages'; L4: the Wily stages'
 * (the Yellow Devil's parts, the Copy Robot's weapons, CWU-01P's bubble,
 * the Wily Machine's bullet, Dr. Wily); an id past them faults.
 * A helper that pulls its caller's return address off the stack (to leave
 * the enemy's routine at once) returns 1 here, and the routine returns. */
#include "core/mm1l_engine.h"

void mm1l_stage_clear(Mm1lMachine *m);                   /* mm1l_boss.c, 7:C05A */

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define ID_KILLED   0x1Bu     /* objects_cwu_01p_killed: an enemy's explosion */

/* 7:C5AC _255fraction_div_to_constants: X.Y / A into $05.$04 (16 steps). */
void mm1l_div_to_constants(Mm1lMachine *m, uint8_t a, uint8_t x, uint8_t y)
{
    int i;
    R(0x4D) = a;
    R(0x4B) = x;
    R(0x4C) = y;
    R(0x4A) = 0u;
    for (i = 0; i < 16; ++i) {
        uint8_t c1 = (uint8_t)(R(0x4C) >> 7), c2 = (uint8_t)(R(0x4B) >> 7);
        unsigned s;
        R(0x4C) = (uint8_t)(R(0x4C) << 1);
        R(0x4B) = (uint8_t)((R(0x4B) << 1) | c1);
        R(0x4A) = (uint8_t)((R(0x4A) << 1) | c2);
        s = (unsigned)R(0x4A) - R(0x4D);
        if (!(s >> 8)) {
            R(0x4A) = (uint8_t)s;
            ++R(0x4C);
        }
    }
    R(0x05) = R(0x4B);
    R(0x04) = R(0x4C);
}

/* 5:AB63 _xor_ycoord_speed: slot X's y speed negated. */
static void xor_ycoord_speed(Mm1lMachine *m, uint8_t x)
{
    unsigned s = (unsigned)(uint8_t)~R(A_OBJ_Y_SPEED_FRAC + x) + 1u;
    R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)s;
    R(A_OBJ_Y_SPEED + x) = (uint8_t)((uint8_t)~R(A_OBJ_Y_SPEED + x) + (s >> 8));
}

/* 5:BEB1 _delete_objects: slot $2F gone (an enemy's record may spawn it
 * again).  Carry set. */
static int delete_objects(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX);
    R(A_OBJ_Y + x) = 0xF8u;
    if (x >= 0x10u) { R(Z_ENEMIES_THREAD - 0x10u + x) = 0xFFu; }
    return 1;
}

/* 5:BEE9 _enemies_killed: the enemy an explosion (id $1B, its thread
 * free, its speed and flags 0), its score, a drop by chance ($46 mod 100
 * against 5:BF3E: a 1-up, the capsules, a score ball). */
static uint8_t enemies_killed(Mm1lMachine *m, uint8_t x)
{
    uint8_t id = R(A_OBJ_ID + x), r, y;
    int i;
    R(A_OBJ_ID + x) = ID_KILLED;
    R(Z_ENEMIES_THREAD - 0x10u + x) = 0xFFu;
    R(A_OBJ_Y_SPEED_FRAC + x) = 0u;                    /* 5:B045 _clean_objects_speed */
    R(A_OBJ_Y_SPEED + x) = 0u;
    R(A_OBJ_X_SPEED_FRAC + x) = 0u;
    R(A_OBJ_X_SPEED + x) = 0u;
    R(A_OBJ_FRAMESET + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    R(A_OBJ_FLAG + x) = 0u;
    R(A_OBJ_FROZEN + x) = 0u;
    R(0x05) = RD(0xFE4Eu + id);                        /* score_table */
    mm1l_score_addition(m);
    if (id != 0x3Au) {
        r = mm1l_random_integer(m, 100u);
        y = 0x3Bu;
        for (i = 5; i >= 0; --i) {
            if (r < RD(0xBF3Eu + (unsigned)i)) { break; }
            ++y;
        }
        if (y != 0x3Bu) {
            uint8_t s;
            if (!mm1l_generate_object(m, y, &s)) {
                R(A_OBJ_FLAG + s) = 0x13u;
                mm1l_object_speed_init(m, s, 0x1Cu);
            }
        }
    }
    return 0u;
}

/* 5:BEC2 _weapon_hitting_enemies: an enemy hit (once a shot: its thread
 * $0590): its energy less the weapon's damage (5:BF44's tables by id);
 * 1 hit, 0 killed. */
static uint8_t weapon_hitting_enemies(Mm1lMachine *m, uint8_t x)
{
    uint8_t t = R(A_HITTING_THREAD - 0x10u + x);
    uint16_t tab;
    unsigned s;
    if (t != 0u) { return t; }
    tab = RD16(0xBF44u + (uint8_t)(R(Z_WEAPON) << 1));
    R(0x04) = (uint8_t)(tab & 0xFFu);
    R(0x05) = (uint8_t)(tab >> 8);
    s = (unsigned)R(A_OBJ_HP + x) - RD(tab + R(A_OBJ_ID + x));
    if ((s >> 8) || (uint8_t)s == 0u) { return enemies_killed(m, x); }
    R(A_OBJ_HP + x) = (uint8_t)s;
    return 1u;
}

/* 5:BE49 _check_enemies_collision: the enemy's hit taken; moved (unless
 * frozen), off the camera's screen or out of the picture: deleted (carry
 * set). */
static int check_enemies_collision(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX), a = 0u;
    unsigned s;
    R(Z_TSA_PTRS) = 0u;
    R(Z_TSA_PTRS + 1u) = 0u;
    if (R(A_OBJ_FLAG + x) & F_HITTING) {
        a = weapon_hitting_enemies(m, x);
        x = R(Z_OBJ_RAM_INDEX);
    }
    R(A_HITTING_THREAD - 0x10u + x) = a;
    if (R(A_OBJ_FROZEN + x) == 0u) {
        if (R(A_OBJ_FLAG + x) & F_RIGHT) {
            mm1l_bosses_rightward(m, R(Z_OBJ_RAM_INDEX));
        } else {
            mm1l_bosses_leftward(m, R(Z_OBJ_RAM_INDEX));
        }
        mm1l_objects_screen_moving_done(m);
        x = R(Z_OBJ_RAM_INDEX);
    }
    if (m->wide_spawn) {                               /* (wide spawn: off the view's [-W, 256 + W)) */
        if (mm1l_wide_off(m, x)) { return delete_objects(m); }
    } else {
        s = (unsigned)R(A_OBJ_X + x) - R(Z_SCREEN_X);
        if ((uint8_t)(R(A_OBJ_SCREEN + x) - R(Z_SCREEN) - ((s >> 8) & 1u)) != 0u) { return delete_objects(m); }
    }
    if (R(A_OBJ_FROZEN + x) != 0u) { return 0; }
    if ((R(A_OBJ_FLAG + x) & (F_COLLIDE_MAP | F_TEMPORARY)) == 0u) {
        if (mm1l_objects_run_ycoord(m, x)) { return delete_objects(m); }
        R(A_OBJ_Y_FRAC + x) = R(Z_OBJ_Y_SPEED);
        R(A_OBJ_Y + x) = R(Z_OBJ_Y);
        return 0;
    }
    (void)mm1l_objects_vertical_moving(m);
    if (R(Z_TSA_PTRS + 1u) == 0xFFu) { return delete_objects(m); }
    return 0;
}

/* 5:BF52 _enemies_immnue_hit: the hit taken off; the "immune" sound once
 * (the hit's in the queue made it). */
static void enemies_immune_hit(Mm1lMachine *m, uint8_t x)
{
    int i;
    uint8_t q;
    R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & 0x7Fu);
    q = R(Z_QUEUE_PTR);
    if (q != 0u) {
        for (i = q - 1; i >= 0; --i) {
            if (R(A_TRACK_QUEUE + (unsigned)i) == 0x1Bu) { q = (uint8_t)i; break; }
        }
    }
    R(A_TRACK_QUEUE + q) = 0x1Du;                      /* track_enemy_immune (over the hit's) */
    R(Z_QUEUE_PTR) = (uint8_t)(q + 1u);
}

/* 5:AFA3 _check_immnue_hit: while its frame's high nibble is 0 (shut),
 * a hit bounces off. */
static void check_immune_hit(Mm1lMachine *m, uint8_t x)
{
    if ((R(A_OBJ_FRAMESET + x) & 0xF0u) == 0u && (R(A_OBJ_FLAG + x) & F_HITTING)) { enemies_immune_hit(m, x); }
}

/* 5:B3A5 _check_frozen_collision: a frozen enemy only collides (and its
 * routine returns). */
static int check_frozen_collision(Mm1lMachine *m, uint8_t x)
{
    if (R(A_OBJ_FROZEN + x) == 0u) { return 0; }
    (void)check_enemies_collision(m);
    return 1;
}

/* 5:ADD4 _enemies_killing_loop: an enemy that comes back (Mambu's kind):
 * hidden ($08 flag), or waiting under Mega Man ($D8) its timer, then made
 * again at the camera's right edge.  1: its routine returns. */
static int enemies_killing_loop(Mm1lMachine *m, uint8_t x)
{
    unsigned s;
    if (R(A_OBJ_FLAG + x) & 0x08u) {
        R(A_OBJ_Y + x) = 0xF8u;
        return 1;
    }
    if (--R(A_OBJ_TIMER + x) != 0u) {
        R(A_OBJ_Y + x) = 0xD8u;
        R(A_OBJ_X + x) = R(A_OBJ_X);
        R(A_OBJ_SCREEN + x) = R(A_OBJ_SCREEN);
        return 1;
    }
    R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
    s = (unsigned)R(Z_SCREEN_X) + 0xF8u;
    R(A_OBJ_X + x) = (uint8_t)s;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(Z_SCREEN) + (s >> 8));
    return 0;
}

/* 5:AEFD _enemies_explosion: a Killer Bomb's burst (twelve pieces). */
static void enemies_explosion(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX);
    R(0x0C) = 0x0Bu;
    R(0x0D) = 0xFFu;
    R(0x0E) = 0x02u;
    for (;;) {
        (void)mm1l_create_explosion_object(m, x, R(Z_OBJ_RAM_INDEX));
        R(A_OBJ_ID + x) = 0x28u;                       /* objects_bomb_explosion_cluster */
        if (R(0x0C) & 0x80u) { break; }
        x = 0x10u;
        if (mm1l_check_object(m, &x)) { break; }
    }
    mm1l_track_queue(m, 0x12u);                        /* track_explosion */
}

void mm1l_enemies_explosion(Mm1lMachine *m) { enemies_explosion(m); }
void mm1l_enemies_palette_alternate(Mm1lMachine *m, uint8_t x);   /* 7:F3BD (below) */

/* 5:AEA6 _enemies_loop_on_screen: the enemy's collision; killed, it comes
 * back hidden (a "killed" enemy 0 made in its place, its record kept):
 * carry set (not arrived / back) or clear.  *leave: the routine returns. */
static int enemies_loop_on_screen(Mm1lMachine *m, uint8_t *px, int *leave)
{
    uint8_t x = *px;
    uint8_t thread = R(Z_ENEMIES_THREAD - 0x10u + x), id = R(A_OBJ_ID + x), t;
    int c = check_enemies_collision(m);
    *leave = 0;
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_FLAG + x) & 0x08u) { return 0; }
    if (c) {
        t = 1u;
    } else {
        uint8_t s;
        if (R(A_OBJ_ID + x) != ID_KILLED) { return 0; }
        if (id == 0x08u) { enemies_explosion(m); }
        if (mm1l_generate_object(m, 0u, &s)) {
            *leave = 1;
            return 0;
        }
        x = s;
        R(A_OBJ_FLAG + x) = F_INVISIBLE;
        t = 0x48u;
    }
    R(A_OBJ_TIMER + x) = t;
    R(A_OBJ_FROZEN + x) = 0u;
    R(A_OBJ_ID + x) = id;
    R(Z_ENEMIES_THREAD - 0x10u + x) = thread;
    R(A_OBJ_HP + x) = 0x14u;
    *px = x;                                           /* (X: the slot made, killed and back) */
    return 1;
}

/* ---- the enemies ------------------------------------------------------------------ */

/* 5:AAD1 _enemies_bunby_heli: within $28 of Mega Man it dives at him
 * ($33 frames: his y's distance / $18 a frame), then flies on. */
static void bunby_heli(Mm1lMachine *m, uint8_t x)
{
    unsigned s;
    if (R(A_OBJ_TIMER + x) == 0u) {
        uint8_t d = mm1l_enemies_face_to_megaman(m, x), dy;
        int c;
        if (d >= 0x28u) { (void)check_enemies_collision(m); return; }
        s = (unsigned)R(A_OBJ_Y) - R(A_OBJ_Y + x);
        dy = (uint8_t)s;
        c = !(s >> 8);
        if (!c) { dy = (uint8_t)((uint8_t)~dy + 1u); }
        mm1l_div_to_constants(m, 0x18u, dy, 0u);
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_Y_SPEED_FRAC + x) = R(0x04);
        R(A_OBJ_Y_SPEED + x) = R(0x05);
        if (c) { xor_ycoord_speed(m, x); }
        R(A_OBJ_TIMER + x) = 0x33u;
        R(A_OBJ_X_SPEED_FRAC + x) = 0u;
        R(A_OBJ_X_SPEED + x) = 0u;
    }
    if (R(A_OBJ_TIMER + x) >= 0x1Bu) {
        s = (unsigned)R(A_OBJ_X_SPEED_FRAC + x) + 0x18u;
    } else {
        if (R(A_OBJ_TIMER + x) == 0x1Au) { xor_ycoord_speed(m, x); }
        s = (unsigned)R(A_OBJ_X_SPEED_FRAC + x) + 0x04u;
    }
    R(A_OBJ_X_SPEED_FRAC + x) = (uint8_t)s;
    R(A_OBJ_X_SPEED + x) = (uint8_t)(R(A_OBJ_X_SPEED + x) + (s >> 8));
    if (--R(A_OBJ_TIMER + x) == 0u) {
        R(A_OBJ_Y_SPEED + x) = 0u;
        R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
        R(A_OBJ_X_SPEED + x) = 1u;
        R(A_OBJ_X_SPEED_FRAC + x) = 0x20u;
    }
    (void)check_enemies_collision(m);
}

/* 5:ABF8 _enemies_big_eye_kamadoma_common: hops at Mega Man ($0C: the
 * speeds' base, 0 Kamadoma, $6C Big Eye), a rest on each landing; still
 * every fourth frame. */
static void big_eye_kamadoma(Mm1lMachine *m, uint8_t x, uint8_t base)
{
    R(0x0C) = base;
    if (R(A_OBJ_FRAMESET + x) < 0x10u) {
        uint8_t a = 0u;
        if (--R(A_OBJ_TIMER + x) == 0u) {
            (void)mm1l_enemies_face_to_megaman(m, x);
            mm1l_object_speed_init(m, x, (uint8_t)(((R(Z_RANDOM) & 1u) << 2) + R(0x0C)));
            a = 0x10u;
        }
        R(A_OBJ_FRAMESET + x) = a;
        (void)check_enemies_collision(m);
        return;
    }
    if ((R(Z_NMI_FRAME) & 3u) == 0u) { return; }
    {
        uint8_t falling = (uint8_t)(R(A_OBJ_Y_SPEED + x) & 0x80u);
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        if (falling && R(Z_TSA_PTRS + 1u) != 0u) {     /* landed */
            if (R(A_OBJ_ID + x) == 0x09u) {
                mm1l_track_queue(m, 0x29u);            /* track_big_eye */
                x = R(Z_OBJ_RAM_INDEX);
            }
            R(A_OBJ_TIMER + x) = 0x0Fu;
            R(A_OBJ_X_SPEED_FRAC + x) = 0u;
            R(A_OBJ_X_SPEED + x) = 0u;
            R(A_OBJ_FRAMESET + x) = 0u;
            return;
        }
        if (R(A_OBJ_ID + x) == ID_KILLED) { return; }
        R(A_OBJ_FRAMESET + x) = 0x10u;
    }
}

/* 5:ACCA _enemies_adhering_suzy_vertical / _horizontal: slides to a wall,
 * a rest (63 or 126 frames), back. */
static void adhering_suzy(Mm1lMachine *m, uint8_t x)
{
    uint8_t yspd = R(A_OBJ_Y_SPEED + x);
    if (check_enemies_collision(m)) { return; }
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_ID + x) == ID_KILLED) { return; }
    R(A_OBJ_Y_SPEED + x) = yspd;
    R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
    if (R(A_OBJ_TIMER + x) != 0u) {
        if (--R(A_OBJ_TIMER + x) == 0u) {
            R(A_OBJ_FRAMESET + x) = 0x30u;
            R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) ^ F_RIGHT);
            xor_ycoord_speed(m, x);
            return;
        }
    } else if ((R(Z_TSA_PTRS) | R(Z_TSA_PTRS + 1u)) != 0u) {
        R(A_OBJ_FRAMESET + x) = 0x10u;
        R(A_OBJ_TIMER + x) = RD(0xAD26u + (R(Z_RANDOM) & 1u));
    }
    if (!(R(A_OBJ_FRAMESET + x) & 0x10u)) {
        R(A_OBJ_FRAMESET + x) = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    }
}

/* 5:AE11 _enemies_mambu: flies in, stops, opens and fires eight bullets,
 * flies on; shut, it is immune; killed, it comes back. */
static void mambu(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    int leave;
    if (check_frozen_collision(m, x)) { return; }
    if (!(R(A_OBJ_FLAG + x) & F_INVISIBLE)) {
        ++R(A_OBJ_TIMER + x);
        check_immune_hit(m, x);
        if (!enemies_loop_on_screen(m, &x, &leave)) {
            if (leave) { return; }
            x = R(Z_OBJ_RAM_INDEX);
            a = R(A_OBJ_TIMER + x);
            if (a < 0x38u) { goto solid_anim; }
            if (a == 0x38u) {
                R(A_OBJ_X_SPEED + x) = 0u;
                R(A_OBJ_X_SPEED_FRAC + x) = 0u;
                R(A_OBJ_FRAMESET + x) = 0x10u;
                return;
            }
            if (a < 0x48u) { goto solid_anim; }
            if (a == 0x48u) {
                if (R(A_OBJ_FROZEN + x) != 0u) { return; }
                R(0x0D) = 0x1Cu;
                do {
                    uint8_t s, y;
                    if (mm1l_generate_object(m, 0x2Du, &s)) { return; }
                    y = R(0x0D);
                    mm1l_object_speed_init(m, s, y);
                    R(A_OBJ_FLAG + s) = (uint8_t)(((uint8_t)(y + F_TEMPORARY) & F_RIGHT) ^ R(A_OBJ_FLAG + s));
                    y = (uint8_t)(y + 4u);
                    R(0x0D) = y;
                } while (R(0x0D) < 0x3Cu);
                return;
            }
            if (a < 0x58u) { goto solid_anim; }
            R(A_OBJ_X_SPEED_FRAC + x) = 0x20u;
            R(A_OBJ_X_SPEED + x) = 1u;
            R(A_OBJ_TIMER + x) = 0u;
            R(A_OBJ_FRAMESET + x) = 0u;
            return;
        solid_anim:
            R(A_OBJ_FRAMESET + x) = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
            return;
        }
        if (leave) { return; }
    }
    if (enemies_killing_loop(m, x)) { return; }
    R(A_OBJ_Y + x) = 0x80u;
    R(A_OBJ_X_SPEED_FRAC + x) = 0x20u;
    R(A_OBJ_X_SPEED + x) = 1u;
    R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
    R(A_OBJ_Y_SPEED + x) = 0u;
}

/* 5:AF26 _enemies_blaster_*: the wall cannon -- shut (immune), opens,
 * four shots (every 32 frames, their angle by the time), shuts. */
static void blaster(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    if (check_frozen_collision(m, x)) { return; }
    check_immune_hit(m, x);
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    ++R(A_OBJ_TIMER + x);
    a = R(A_OBJ_FRAMESET + x);
    if (a >= 0x40u) {
        if (a >= 0x60u) {
            R(A_OBJ_FRAMESET + x) = 0u;
            R(A_OBJ_TIMER + x) = 0u;
        }
        return;
    }
    if (a < 0x30u) {
        if (R(A_OBJ_TIMER + x) < 0x4Du) { R(A_OBJ_FRAMESET + x) = 0u; }
        return;
    }
    if (a == 0x30u) { R(A_OBJ_TIMER + x) = 0u; }
    a = R(A_OBJ_TIMER + x);
    R(0x0C) = a;
    if ((a & 0x1Fu) == 0u) {
        uint8_t s;
        if (!mm1l_generate_object(m, 0x2Du, &s)) {
            uint8_t y = (R(A_OBJ_FLAG + s) & F_RIGHT) ? 0x07u : 0xF9u;
            R(A_OBJ_X + s) = (uint8_t)(y + R(A_OBJ_X + s));
            mm1l_object_speed_init(m, s, (uint8_t)((R(0x0C) >> 3) + 0x0Cu));
        }
        x = R(Z_OBJ_RAM_INDEX);
        if (R(A_OBJ_TIMER + x) == 0x60u) {
            R(A_OBJ_FRAMESET + x) = 0x40u;
            return;
        }
    }
    R(A_OBJ_FRAMESET + x) = 0x31u;
}

/* 5:B2E2 _enemies_screw_driver_common ($0D the pop-up's height, $0E the
 * bullets' table start, $0F their offset): up when Mega Man is within
 * $50, two rounds of five bullets, down; a cooldown by chance. */
static void screw_driver(Mm1lMachine *m, uint8_t x, uint8_t d, uint8_t e, uint8_t f)
{
    uint8_t a;
    R(0x0D) = d;
    R(0x0E) = e;
    R(0x0F) = f;
    if (check_frozen_collision(m, x)) { return; }
    a = R(A_OBJ_FRAMESET + x);
    if (a == 0u || a == 1u) {
        if (R(A_OBJ_TIMER + x) != 0u) {
            R(A_OBJ_FRAMESET + x) = 0u;
            goto check_anim_end;
        }
        a = mm1l_enemies_face_to_megaman(m, x);
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & (uint8_t)~F_RIGHT);
        if (a >= 0x50u) {
            R(A_OBJ_FRAMESET + x) = 0u;
            (void)check_enemies_collision(m);
            return;
        }
        R(A_OBJ_FRAMESET + x) = 0x10u;
        R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) - R(0x0D));
        R(A_OBJ_TIMER + x) = 0x60u;
        goto check_anim_end;
    }
    if (a == 0x50u) { R(A_OBJ_FRAMESET + x) = 0x20u; }
    if (a >= 0x50u) { goto check_anim_end; }
    a = R(A_OBJ_TIMER + x);
    if (a != 0u) {
        if ((a & 0x1Fu) != 0u) { goto run; }
        do {
            uint8_t s, y;
            if (mm1l_generate_object(m, 0x2Du, &s)) { break; }
            R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + s) - R(0x0F));
            y = R(0x0E);
            R(A_OBJ_FLAG + s) = RD(0xB39Bu + y);
            mm1l_object_speed_init(m, s, RD(0xB391u + y));
            R(0x0E) = (uint8_t)(R(0x0E) - 2u);
        } while (!(R(0x0E) & 0x80u));
        x = R(Z_OBJ_RAM_INDEX);
        goto run;
    }
    a = RD(0xB38Eu + mm1l_random_integer(m, 3u));      /* @shoot_done: the cooldown */
    x = R(Z_OBJ_RAM_INDEX);
    R(A_OBJ_TIMER + x) = a;
    R(A_OBJ_FRAMESET + x) = 0x50u;
check_anim_end:
    if (R(A_OBJ_FRAMESET + x) == 0x60u) { R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + R(0x0D)); }
run:
    --R(A_OBJ_TIMER + x);
    (void)check_enemies_collision(m);
}

/* 5:B6CF _enemies_super_cutter_standby: within $50, a Super Cutter every
 * 32 frames thrown over at Mega Man (its x speed: the distance / $33). */
static void super_cutter_standby(Mm1lMachine *m, uint8_t x)
{
    if (R(A_OBJ_TIMER + x) == 0u) {
        uint8_t d = mm1l_enemies_face_to_megaman(m, x), s;
        if (d >= 0x50u) { (void)check_enemies_collision(m); return; }
        mm1l_div_to_constants(m, 0x33u, d, 0u);
        if (!mm1l_generate_object(m, 0x11u, &s)) {
            R(A_OBJ_FLAG + s) = (uint8_t)(R(A_OBJ_FLAG + s) | F_COLLIDE_SHOT | F_TEMPORARY);
            mm1l_object_speed_init(m, s, 0x70u);
            R(A_OBJ_X_SPEED + s) = R(0x05);
            R(A_OBJ_X_SPEED_FRAC + s) = R(0x04);
        }
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_TIMER + x) = 0x20u;
    }
    --R(A_OBJ_TIMER + x);
    (void)check_enemies_collision(m);
}

/* 5:B045 _clean_objects_speed */
static void clean_objects_speed(Mm1lMachine *m, uint8_t x)
{
    R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
    R(A_OBJ_Y_SPEED + x) = 0u;
    R(A_OBJ_X_SPEED_FRAC + x) = 0u;
    R(A_OBJ_X_SPEED + x) = 0u;
}

/* 5:AB79 _enemies_metall: shut (immune) until Mega Man is within $58,
 * then open: three bullets at 16 frames, shut after a random while. */
static void metall(Mm1lMachine *m, uint8_t x)
{
    uint8_t y;
    if (check_frozen_collision(m, x)) { return; }
    if (R(A_OBJ_FRAMESET + x) & 0xF0u) {
        y = 0x10u;
        if (R(A_OBJ_TIMER + x) == 0u) {
            uint8_t r = mm1l_random_integer(m, 3u);
            x = R(Z_OBJ_RAM_INDEX);
            R(A_OBJ_TIMER + x) = RD(0xABEFu + r);
            y = 0u;
        } else if (R(A_OBJ_TIMER + x) == 0x10u) {
            R(0x0C) = 2u;
            do {
                uint8_t s;
                if (mm1l_generate_object(m, 0x2Du, &s)) { break; }
                R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + s) - 4u);
                mm1l_object_speed_init(m, s, (uint8_t)((R(0x0C) << 2) + 0x4Cu));
            } while (!(--R(0x0C) & 0x80u));
            x = R(Z_OBJ_RAM_INDEX);
            y = 0x10u;
        }
    } else {
        R(0x0C) = mm1l_enemies_face_to_megaman(m, x);
        y = 0u;
        if (R(A_OBJ_TIMER + x) == 0u) {
            if (R(0x0C) >= 0x58u) { goto dont_shoot; }
            R(A_OBJ_TIMER + x) = 0x20u;
            y = 0x10u;
        }
    }
    --R(A_OBJ_TIMER + x);
dont_shoot:
    R(A_OBJ_FRAMESET + x) = y;
    check_immune_hit(m, x);
    (void)check_enemies_collision(m);
}

/* 5:AC5E _enemies_gabyoall: slides along the floor (fast at Mega Man's
 * height), turns at a wall or an edge; a hit stops it a while. */
static void gabyoall(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = 0u;
    unsigned s;
    if (R(A_OBJ_FLAG + x) & F_HITTING) { R(A_OBJ_FROZEN + x) = 0x7Eu; }
    if ((uint8_t)(R(A_OBJ_Y + x) - 8u) == R(A_OBJ_Y)) { y = 1u; }
    R(A_OBJ_X_SPEED_FRAC + x) = RD(0xACC6u + y);
    R(A_OBJ_X_SPEED + x) = RD(0xACC8u + y);
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(Z_TSA_PTRS) == 0u) {
        y = (R(A_OBJ_FLAG + x) & F_RIGHT) ? 0u : 2u;
        s = (unsigned)R(A_OBJ_X + x) + RD(0xACC3u + y);
        R(0x00) = (uint8_t)s;
        R(0x01) = (uint8_t)(R(A_OBJ_SCREEN + x) + RD(0xACC2u + y) + (s >> 8));
        R(0x03) = (uint8_t)(R(A_OBJ_Y + x) + 6u);
        (void)mm1l_xcoord_collision_bg(m);
        x = R(Z_OBJ_RAM_INDEX);
        if (R(Z_TSA_PTRS + 1u) == 1u) { return; }
    }
    R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) ^ F_RIGHT);
}

/* 5:AD28 _enemies_watcher: shut, it drifts to Mega Man's height; within
 * $28 it opens, then becomes the moving watcher ($2A). */
static void watcher(Mm1lMachine *m, uint8_t x)
{
    if ((R(A_OBJ_FRAMESET + x) & 0xF0u) == 0u) {
        if (R(A_OBJ_FLAG + x) & 0x08u) {
            R(A_OBJ_FRAMESET + x) = 0u;
        } else {
            unsigned s = (unsigned)R(A_OBJ_Y) - R(A_OBJ_Y + x);
            uint8_t d = (uint8_t)s, y = 0u;
            if (s >> 8) { d = (uint8_t)((uint8_t)~d + 1u); y = 2u; }
            R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xAD73u + y);
            R(A_OBJ_Y_SPEED + x) = RD(0xAD74u + y);
            if (d >= 0x28u) { R(A_OBJ_FRAMESET + x) = 0u; }
        }
    }
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_FRAMESET + x) == 0x20u) {
        R(A_OBJ_ID + x) = 0x2Au;                       /* objects_watcher_move */
        R(A_OBJ_FRAMESET + x) = 0u;
    }
}

/* 5:AD77 _enemies_pepe / _enemies_killer_bomb: a wave across the screen;
 * killed, back from the right edge (a Killer Bomb bursts). */
static void pepe(Mm1lMachine *m, uint8_t x)
{
    int leave;
    if (!(R(A_OBJ_FLAG + x) & F_INVISIBLE)) {
        uint8_t y = 0u, a;
        unsigned s;
        if (enemies_loop_on_screen(m, &x, &leave)) { goto invisible; }
        if (leave) { return; }
        x = R(Z_OBJ_RAM_INDEX);
        a = R(A_OBJ_TIMER + x);
        if (a >= 0x40u) {
            if (a < 0x80u) {
                y = 2u;
            } else {
                R(A_OBJ_TIMER + x) = 0u;
            }
        }
        s = (unsigned)R(A_OBJ_Y_SPEED_FRAC + x) + RD(0xADB1u + y);
        R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)s;
        R(A_OBJ_Y_SPEED + x) = (uint8_t)(R(A_OBJ_Y_SPEED + x) + RD(0xADB2u + y) + (s >> 8));
        ++R(A_OBJ_TIMER + x);
        return;
    }
invisible:
    if (enemies_killing_loop(m, x)) { return; }
    R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y) - (R(A_OBJ_ID + x) == 0x07u ? 0x10u : 0x16u));
    mm1l_object_speed_init(m, x, 0x40u);
}

/* 5:AFB5 _enemies_bombombomb: up; on the way down it bursts into four
 * (id $26), hides ($BB frames), then comes again once they are gone. */
static void bombombomb(Mm1lMachine *m, uint8_t x)
{
    uint8_t s;
    if (R(A_OBJ_TIMER + x) == 0u) {
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        if (!(R(A_OBJ_Y_SPEED + x) & 0x80u)) { return; }
        if (!mm1l_generate_object(m, ID_KILLED, &s)) {
            ++R(A_OBJ_FRAMESET + s);
            clean_objects_speed(m, s);
        }
        R(0x0C) = 3u;
        do {
            (void)mm1l_generate_object(m, 0x26u, &s);  /* (no check: the ROM's) */
            clean_objects_speed(m, s);
            mm1l_object_speed_init(m, s, (uint8_t)(((R(0x0C) & 0x0Eu) << 1) + 0x44u));
            R(A_OBJ_FLAG + s) = RD(0xB043u + (R(0x0C) & 1u));
        } while (!(--R(0x0C) & 0x80u));
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_TIMER + x) = 0xBBu;
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_INVISIBLE);
        R(A_OBJ_Y + x) = 0xD8u;
        return;
    }
    if (--R(A_OBJ_TIMER + x) == 0u) {
        R(0x0C) = 0x0Du;
        s = 0x10u;
        for (;;) {
            if (mm1l_check_enemies(m, &s)) { break; }
            if (!(R(A_OBJ_FLAG + s) & F_INVISIBLE)) {
                x = R(Z_OBJ_RAM_INDEX);
                ++R(A_OBJ_TIMER + x);
                (void)check_enemies_collision(m);
                return;
            }
            ++s;
            if (s == 0x20u) { break; }
        }
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MAP | F_COLLIDE_MM | F_TEMPORARY);
        R(A_OBJ_Y_SPEED_FRAC + x) = 0xF1u;
        R(A_OBJ_Y_SPEED + x) = 0x08u;
    }
    (void)check_enemies_collision(m);
}

/* 5:B0E0 (sniper joe's @chase) */
static void sniper_joe_chase(Mm1lMachine *m, uint8_t x)
{
    R(0x0C) = (uint8_t)(mm1l_enemies_face_to_megaman(m, x) + 0x38u);
    if (R(A_OBJ_FLAG + x) & F_RIGHT) {
        R(A_OBJ_FRAMESET + x) = 0u;
        R(A_OBJ_Y_SPEED_FRAC + x) = 0x85u;
        R(A_OBJ_Y_SPEED + x) = 0x05u;
        mm1l_div_to_constants(m, 0x2Au, R(0x0C), 0u);
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_X_SPEED_FRAC + x) = R(0x04);
        R(A_OBJ_X_SPEED + x) = R(0x05);
    }
    (void)check_enemies_collision(m);
}

/* 5:B054 _enemies_sniper_joe: behind his shield (a hit bounces), a shot,
 * or a jump, by chance. */
static void sniper_joe(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    if (a == 0x30u) {
        if (R(A_OBJ_FLAG + x) & F_HITTING) {
            R(A_OBJ_TIMER + x) = 0x20u;
            enemies_immune_hit(m, x);
        }
        sniper_joe_chase(m, x);
        goto had_shoot;
    }
    if (a == 0u) {
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        if (R(Z_TSA_PTRS + 1u) == 0u) { goto not_landing; }
        R(A_OBJ_X_SPEED + x) = 0u;
        R(A_OBJ_X_SPEED_FRAC + x) = 0u;
        goto random_ai;
    }
    sniper_joe_chase(m, x);
    if (a != 0x20u) { return; }
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_TIMER + x) == 0x10u) {
        uint8_t s;
        if (!mm1l_generate_object(m, 0x1Au, &s)) { mm1l_object_speed_init(m, s, 0x24u); }
    }
had_shoot:
    x = R(Z_OBJ_RAM_INDEX);
    if (--R(A_OBJ_TIMER + x) != 0u) { goto not_landing; }
random_ai:
    {
        uint8_t r = mm1l_random_integer(m, 6u), y = 0u;
        x = R(Z_OBJ_RAM_INDEX);
        if (!(r & 1u)) {
            y = 1u;
            if (r & 2u) {
                y = 2u;
                R(A_OBJ_Y_SPEED_FRAC + x) = 0xCCu;
                R(A_OBJ_Y_SPEED + x) = 0x04u;
            }
        }
        R(A_OBJ_FRAMESET + x) = RD(0xB0DAu + y);
        R(A_OBJ_TIMER + x) = RD(0xB0DDu + y);
    }
not_landing:
    R(A_OBJ_FRAMESET + x) = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
}

/* 5:B1AE _foot_holder_collision: the platform's place for Mega Man. */
static void foot_holder_collision(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = R(Z_FOOT_HOLDER_INDEX);
    R(A_FOOT_SCREEN + y) = R(A_OBJ_SCREEN + x);
    R(A_FOOT_X + y) = R(A_OBJ_X + x);
    R(A_FOOT_Y + y) = (uint8_t)(R(A_OBJ_Y + x) - 8u);
    R(Z_ALT_X_SPEED_FRAC) = R(A_OBJ_X_SPEED_FRAC + x);
    R(Z_ALT_X_SPEED) = R(A_OBJ_X_SPEED + x);
    R(A_FOOT_FLAG + y) = (uint8_t)(R(A_OBJ_FLAG + x) & F_RIGHT);
    ++R(Z_FOOT_HOLDER_INDEX);
}

/* 5:B117 _enemies_foot_holder: a flying platform, up and down by chance
 * every 64 frames, turning (two bullets) every 128. */
static void foot_holder(Mm1lMachine *m, uint8_t x)
{
    if ((R(A_OBJ_TIMER + x) & 0x3Fu) == 0u) {
        uint8_t y;
        R(0x0C) = mm1l_random_integer(m, 3u);
        x = R(Z_OBJ_RAM_INDEX);
        if (R(A_OBJ_Y + x) < 0x58u) {
            if (R(0x0C) != 2u) { R(0x0C) = (uint8_t)(R(0x0C) << 1); }
        } else if (R(A_OBJ_Y + x) >= 0xC0u) {
            if (R(0x0C) != 1u) { R(0x0C) = (uint8_t)(R(0x0C) >> 1); }
        }
        y = R(0x0C);
        R(A_OBJ_Y_SPEED + x) = RD(0xB1A2u + y);
        R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xB1A5u + y);
        if (R(A_OBJ_TIMER + x) == 0u) {
            R(A_OBJ_TIMER + x) = 0x80u;
            R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) ^ F_RIGHT);
            R(0x0C) = 1u;
            do {
                uint8_t s;
                unsigned c;
                if (mm1l_generate_object(m, 0x2Du, &s)) { break; }
                y = R(0x0C);
                R(A_OBJ_FLAG + s) = RD(0xB1A8u + y);
                c = (unsigned)R(A_OBJ_X + s) + RD(0xB1AAu + y);
                R(A_OBJ_X + s) = (uint8_t)c;
                R(A_OBJ_SCREEN + s) = (uint8_t)(R(A_OBJ_SCREEN + s) + RD(0xB1ACu + y) + (c >> 8));
                mm1l_object_speed_init(m, s, 0xD0u);
            } while (!(--R(0x0C) & 0x80u));
            x = R(Z_OBJ_RAM_INDEX);
        }
    }
    --R(A_OBJ_TIMER + x);
    if (check_enemies_collision(m)) { return; }
    foot_holder_collision(m, R(Z_OBJ_RAM_INDEX));
}

/* 5:B1DA _enemies_crazy_razy: splits into its feet ($1E / $29) and its
 * head ($1D above, $1F if it faces right). */
static void crazy_razy(Mm1lMachine *m, uint8_t x)
{
    uint8_t s, y;
    (void)mm1l_enemies_face_to_megaman(m, x);
    R(A_OBJ_ID + x) = 0x1Eu;                           /* objects_crazy_razy_foot_1 */
    R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + 4u);
    if (mm1l_generate_object(m, 0x1Du, &s)) {
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_Y + x) = 0xF8u;
        R(Z_ENEMIES_THREAD - 0x10u + x) = 0xFFu;
        return;
    }
    y = R(Z_OBJ_RAM_INDEX);
    R(Z_ENEMIES_THREAD - 0x10u + s) = R(Z_ENEMIES_THREAD - 0x10u + y);
    R(A_OBJ_FLAG + s) = (uint8_t)(R(A_OBJ_FLAG + s) | F_COLLIDE_SHOT);
    R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + s) - 0x10u);
    clean_objects_speed(m, s);
    if (R(A_OBJ_FLAG + y) & F_RIGHT) {
        R(A_OBJ_ID + y) = 0x29u;                       /* objects_crazy_razy_foot_2 */
        R(A_OBJ_TIMER + y) = 0x1Fu;
        R(A_OBJ_ID + s) = 0x1Du;                       /* objects_crazy_razy_head_1 */
        R(A_OBJ_TIMER + s) = 0x09u;
        R(A_OBJ_Y_SPEED + s) = 0x04u;
    }
}

/* 5:B23C _enemies_pickelman: behind its shield, pickaxes ($2E) thrown
 * over at Mega Man, five or ten a round. */
static void pickelman(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    R(0x0C) = mm1l_enemies_face_to_megaman(m, x);
    if ((R(A_OBJ_FRAMESET + x) & 0xF0u) == 0u) {
        a = 0u;
        goto reset_anim;
    }
    a = R(A_OBJ_FRAMESET + x);
    if (a == 0x20u) {
        uint8_t s;
        if (!mm1l_generate_object(m, 0x2Eu, &s)) {
            R(A_OBJ_FLAG + s) = (uint8_t)(R(A_OBJ_FLAG + s) | F_TEMPORARY);
            mm1l_object_speed_init(m, s, 0x70u);
            mm1l_div_to_constants(m, 0x27u, R(0x0C), 0u);
            R(A_OBJ_X_SPEED_FRAC + s) = R(0x04);
            R(A_OBJ_X_SPEED + s) = R(0x05);
        }
        x = R(Z_OBJ_RAM_INDEX);
        if (--R(A_OBJ_TIMER + x) != 0u) { goto nz; }
        a = 0u;                                        /* (A: the DEC's 0; CMP #$30) */
    }
    if (a != 0x30u) { goto nz; }
    if (R(A_OBJ_TIMER + x) == 0u) {
        R(A_OBJ_TIMER + x) = RD(0xB2C8u + (R(Z_RANDOM) & 1u));
        a = 0u;
        goto reset_anim;
    }
    R(A_OBJ_FRAMESET + x) = 0x10u;
    goto nz;
reset_anim:
    R(A_OBJ_FRAMESET + x) = a;
    if (--R(A_OBJ_TIMER + x) == 0u) {
        R(A_OBJ_FRAMESET + x) = 0x10u;
        R(A_OBJ_TIMER + x) = RD(0xB2C6u + (R(Z_RANDOM) & 1u));
    }
nz:
    check_immune_hit(m, x);
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(Z_TSA_PTRS + 1u) != 0u) { clean_objects_speed(m, x); }
}

/* 5:B3B0 _enemies_thrower / _short_elec_beam (and delayed): on and off
 * by its timer ($3F on, $50 off); on in Elec Man's stage, the beam's
 * sound (the even ids). */
static void thrower(Mm1lMachine *m, uint8_t x)
{
    if (!(R(A_OBJ_FLAG + x) & F_INVISIBLE)) {
        if (--R(A_OBJ_TIMER + x) == 0u) {
            R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + x) | F_INVISIBLE) & 0xF0u);
            R(A_OBJ_TIMER + x) = 0x50u;
        }
        (void)check_enemies_collision(m);
        return;
    }
    if (--R(A_OBJ_TIMER + x) != 0u) { (void)check_enemies_collision(m); return; }
    R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + x) & 0x0Fu) | F_COLLIDE_MM);
    R(A_OBJ_TIMER + x) = 0x3Fu;
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (!(R(A_OBJ_ID + x) & 1u) && R(Z_STAGE) == 4u) { mm1l_track_queue(m, 0x13u); }   /* track_magnet_beam */
}

/* 5:B70F _enemies_crazy_razy_head_1: its head, up; killed, its feet go
 * too (the same thread); after its timer, off flying ($1F). */
static void crazy_razy_head_1(Mm1lMachine *m, uint8_t x)
{
    uint8_t thread = R(Z_ENEMIES_THREAD - 0x10u + x);
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    R(0x0D) = thread;
    if (R(A_OBJ_TIMER + x) == 0u) {
        uint8_t s = 0x10u;
        if (R(A_OBJ_ID + x) != ID_KILLED) { return; }
        R(0x0C) = 0x1Eu;
        for (;;) {
            if (mm1l_check_enemies(m, &s)) { return; }
            if (R(Z_ENEMIES_THREAD - 0x10u + s) == R(0x0D)) { break; }
            ++s;
        }
        (void)enemies_killed(m, s);
        return;
    }
    if (--R(A_OBJ_TIMER + x) != 0u) { return; }
    R(A_OBJ_Y_SPEED + x) = 0u;
    R(A_OBJ_X_SPEED + x) = 1u;
    R(A_OBJ_X_SPEED_FRAC + x) = 0x20u;
    R(A_OBJ_ID + x) = 0x1Fu;                           /* objects_crazy_razy_head_2 */
}

/* 5:B756 _enemies_crazy_razy_foot_1: its feet, walking; its head kept
 * above (frozen with it); a shot every 63 frames. */
static void crazy_razy_foot_1(Mm1lMachine *m, uint8_t x)
{
    uint8_t thread, s = 0x10u, y;
    (void)mm1l_enemies_face_to_megaman(m, x);
    if (R(A_OBJ_FLAG + x) & F_RIGHT) {
        R(A_OBJ_ID + x) = 0x29u;                       /* objects_crazy_razy_foot_2 */
        R(A_OBJ_TIMER + x) = 0x1Fu;
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MAP | F_COLLIDE_MM | F_COLLIDE_SHOT | F_TEMPORARY);
    }
    thread = R(Z_ENEMIES_THREAD - 0x10u + x);
    (void)check_enemies_collision(m);
    R(0x0D) = thread;
    R(0x0C) = 0x1Du;
    for (;;) {
        if (mm1l_check_enemies(m, &s)) { goto not_hidden; }
        if (R(Z_ENEMIES_THREAD - 0x10u + s) == R(0x0D)) { break; }
        ++s;
    }
    y = R(Z_OBJ_RAM_INDEX);
    R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + y) - 0x10u);
    R(A_OBJ_X + s) = R(A_OBJ_X + y);
    R(A_OBJ_SCREEN + s) = R(A_OBJ_SCREEN + y);
    if (R(A_OBJ_FROZEN + s) != 0u) { R(A_OBJ_FROZEN + y) = R(A_OBJ_FROZEN + s); }
    if (R(A_OBJ_FROZEN + y) != 0u) { R(A_OBJ_FROZEN + s) = R(A_OBJ_FROZEN + y); }
    if (R(A_OBJ_ID + y) == ID_KILLED || R(A_OBJ_ID + y) == 0x29u) {
        R(A_OBJ_ID + s) = 0x1Du;                       /* objects_crazy_razy_head_1 */
        R(A_OBJ_TIMER + s) = 0x09u;
        R(A_OBJ_FRAMESET + s) = 0u;
        R(A_OBJ_X_SPEED_FRAC + s) = 0u;
        R(A_OBJ_X_SPEED + s) = 0u;
        R(A_OBJ_Y_SPEED_FRAC + s) = 0u;
        R(A_OBJ_Y_SPEED + s) = 0x04u;
    }
not_hidden:
    x = R(Z_OBJ_RAM_INDEX);
    if (++R(A_OBJ_TIMER + x) != 0x3Fu) { return; }
    R(A_OBJ_TIMER + x) = 0u;
    if (R(A_OBJ_FROZEN + x) != 0u) { return; }
    if (mm1l_generate_object(m, 0x1Au, &s)) { return; }
    R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + s) - 0x0Cu);
    mm1l_object_speed_init(m, s, 0x24u);
}

/* 5:B80A _enemies_crazy_razy_head_2: the head flying (Bunby Heli's way),
 * a bomb ($20) at its frame $20. */
static void crazy_razy_head_2(Mm1lMachine *m, uint8_t x)
{
    uint8_t a, s;
    if (R(A_OBJ_FLAG + x) & 0x08u) {
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        R(A_OBJ_FRAMESET + x) = 0u;
        return;
    }
    bunby_heli(m, x);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_TIMER + x) == 0x32u) { R(A_OBJ_FRAMESET + x) = 0x10u; }
    a = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    if (a == 0u) { R(A_OBJ_FRAMESET + x) = 0u; return; }
    if (a != 0x20u) { return; }
    if (mm1l_generate_object(m, 0x20u, &s)) { return; }
    {
        uint8_t y = (R(A_OBJ_FLAG + s) & F_RIGHT) ? 1u : 0u;
        unsigned c;
        R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + s) + 0x10u);
        c = (unsigned)R(A_OBJ_X + s) + RD(0xB866u + y);
        R(A_OBJ_X + s) = (uint8_t)c;
        R(A_OBJ_SCREEN + s) = (uint8_t)(R(A_OBJ_SCREEN + s) + RD(0xB864u + y) + (c >> 8));
    }
}

/* 5:B87F: a piece gone off in an explosion ($1B). */
static void cluster_explodes(Mm1lMachine *m, uint8_t x)
{
    R(A_OBJ_FLAG + x) = F_COLLIDE_MM;
    R(A_OBJ_ID + x) = ID_KILLED;
    clean_objects_speed(m, x);
    R(A_OBJ_FRAMESET + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    mm1l_track_queue(m, 0x12u);                        /* track_explosion */
}

/* 5:B8AF _enemies_watcher_move: open, at Mega Man's height it fires its
 * two sparks ($2B) and goes; out of $28, back to a watcher. */
static void watcher_move(Mm1lMachine *m, uint8_t x)
{
    unsigned s;
    uint8_t d;
    (void)mm1l_enemies_face_to_megaman(m, x);
    s = (unsigned)R(A_OBJ_Y) - R(A_OBJ_Y + x);
    d = (uint8_t)s;
    if (s >> 8) { d = (uint8_t)((uint8_t)~d + 1u); }
    R(0x0C) = d;
    if (d < 0x28u) {
        if (R(A_OBJ_TIMER + x) != 0x10u) {
            ++R(A_OBJ_TIMER + x);
            (void)check_enemies_collision(m);
            return;
        }
        if (R(0x0C) >= 0x1Cu) { (void)check_enemies_collision(m); return; }
        R(0x0C) = 1u;
        do {
            uint8_t o;
            if (mm1l_generate_object(m, 0x2Bu, &o)) { break; }
            clean_objects_speed(m, o);
            R(A_OBJ_Y + o) = (uint8_t)(R(A_OBJ_Y + o) + RD(0xB91Fu + R(0x0C)));
            R(A_OBJ_X_SPEED + o) = 0x04u;
        } while (!(--R(0x0C) & 0x80u));
        x = R(Z_OBJ_RAM_INDEX);
        xor_ycoord_speed(m, x);
        {
            uint8_t c = (uint8_t)(R(A_OBJ_Y_SPEED_FRAC + x) >> 7);
            R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)(R(A_OBJ_Y_SPEED_FRAC + x) << 1);
            R(A_OBJ_Y_SPEED + x) = (uint8_t)((R(A_OBJ_Y_SPEED + x) << 1) | c);
        }
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | 0x08u);
    }
    R(A_OBJ_FRAMESET + x) = 0x30u;
    R(A_OBJ_ID + x) = 0x06u;                           /* objects_watcher */
}

/* 5:BA20 (the track platform's @compare_xcoord): carry of $07:$06 less
 * the slot's screen:x. */
static int track_compare(Mm1lMachine *m, uint8_t x)
{
    unsigned s = (unsigned)R(0x06) - R(A_OBJ_X + x);
    s = (unsigned)R(0x07) - R(A_OBJ_SCREEN + x) - ((s >> 8) & 1u);
    return !(s >> 8);
}

/* 5:B921 _enemies_track_platform: Guts Man's platforms along their track
 * (its way in the timer's $40), turning at the run's ends, tipping over
 * at the drops (5:BA42's tables, by its hp). */
static void track_platform(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = 0u, dy, hp4;
    int right = (R(A_OBJ_TIMER + x) & 0x40u) != 0, turn;
    unsigned s;
    uint16_t p;
    if (right) { y = 3u; }
    s = (unsigned)R(A_OBJ_X_FRAC + x) + RD(0xBA2Cu + y);
    R(A_OBJ_X_FRAC + x) = (uint8_t)s;
    s = (unsigned)R(A_OBJ_X + x) + RD(0xBA2Du + y) + (s >> 8);
    R(A_OBJ_X + x) = (uint8_t)s;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) + RD(0xBA2Eu + y) + (s >> 8));
    s = (unsigned)R(A_OBJ_X + x) - R(Z_SCREEN_X);
    dy = (uint8_t)s;
    if ((uint8_t)(R(A_OBJ_SCREEN + x) - R(Z_SCREEN) - ((s >> 8) & 1u)) != 0u || dy >= 0xF8u || dy < 0x10u) {
        R(A_OBJ_FLAG + x) = F_INVISIBLE;
    } else {
        R(A_OBJ_FLAG + x) = 0u;
    }
    y = (uint8_t)(R(A_OBJ_HP + x) << 1);
    p = RD16(0xBA42u + y);
    R(0x04) = (uint8_t)(p & 0xFFu);
    R(0x05) = (uint8_t)(p >> 8);
    hp4 = (uint8_t)(y << 1);
    if (!right) {
        uint8_t i = R(A_OBJ_Y_SPEED_FRAC + x);
        if (i != 0u) {
            y = (uint8_t)((i - 1u) << 1);
            R(0x07) = RD(p + y);
            R(0x06) = RD(p + (uint8_t)(y + 1u));
            if (track_compare(m, x)) {
                --R(A_OBJ_Y_SPEED_FRAC + x);
                R(A_OBJ_FRAMESET + x) = (i & 1u) ? 0x30u : 0x10u;
            }
        }
        R(0x06) = RD(0xBA32u + hp4);
        R(0x07) = RD(0xBA33u + hp4);
        turn = track_compare(m, x);
    } else {
        uint8_t i = R(A_OBJ_Y_SPEED_FRAC + x);
        y = (uint8_t)(i << 1);
        R(0x07) = RD(p + y);
        R(0x06) = RD(p + (uint8_t)(y + 1u));
        if (!track_compare(m, x)) {
            ++R(A_OBJ_Y_SPEED_FRAC + x);
            R(A_OBJ_FRAMESET + x) = (i & 1u) ? 0x30u : 0x10u;
        }
        R(0x06) = RD(0xBA34u + hp4);
        R(0x07) = RD(0xBA35u + hp4);
        turn = !track_compare(m, x);
    }
    if (turn) { R(A_OBJ_TIMER + x) = (uint8_t)(R(A_OBJ_TIMER + x) ^ 0x40u); }
    if (!(R(A_OBJ_FRAMESET + x) & 0x10u)) {
        R(A_OBJ_FRAMESET + x) = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    }
    if (R(A_OBJ_FRAMESET + x) & 0xF0u) { return; }
    if (R(A_OBJ_FLAG + x) & F_INVISIBLE) { return; }
    y = R(Z_FOOT_HOLDER_INDEX);
    foot_holder_collision(m, x);
    R(A_FOOT_FLAG + y) = R(A_OBJ_TIMER + x);
}

/* 5:BAFD _generate_object_flood: Bomb Man's... the flood's four waves
 * (pointer $7B) from x $88, y $68 on the screen before. */
static void generate_object_flood(Mm1lMachine *m, uint8_t x)
{
    R(0x0C) = 4u;
    --R(A_OBJ_SCREEN + x);
    R(A_OBJ_X + x) = 0x88u;
    R(A_OBJ_Y + x) = 0x68u;
    do {
        uint8_t s;
        unsigned c;
        if (mm1l_generate_object(m, 0u, &s)) { return; }
        R(A_OBJ_POINTER + s) = 0x7Bu;
        R(A_OBJ_FLAG + s) = F_RIGHT;
        clean_objects_speed(m, s);
        R(A_OBJ_X_SPEED + s) = 0x10u;
        x = R(Z_OBJ_RAM_INDEX);
        c = (unsigned)R(A_OBJ_X + x) + 8u;
        R(A_OBJ_X + x) = (uint8_t)c;
        R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + 0x10u + (c >> 8));
    } while (--R(0x0C) != 0u);
}

/* 5:BAC8 _enemies_30_mute: a sound, the slot gone. */
static void enemies_30_mute(Mm1lMachine *m, uint8_t a)
{
    mm1l_track_queue(m, a);
    (void)delete_objects(m);
}

/* 5:BA6E _enemies_2f: in Guts Man's stage, the track's sound; else the
 * flood: its attribute rows turned blue one by one, the waves, then the
 * current (Mega Man pushed right). */
static void enemies_2f(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    if (R(Z_STAGE) == 5u) { enemies_30_mute(m, 0x23u); return; }   /* track_track_platform */
    a = R(A_OBJ_TIMER + x);
    if (a == 0u) {
        mm1l_track_queue(m, 0x30u);                    /* track_flood */
        x = R(Z_OBJ_RAM_INDEX);
    } else if (a == 0x20u) {
        goto accelerate;
    }
    R(A_OBJ_PPU_ADDR) = (uint8_t)(((a & 0xF0u) >> 2) | 0x23u);
    R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)(((a & 0x0Fu) >> 1) | ((a & 1u) ? 0xD8u : 0xE0u));
    R(A_OBJ_PPU_DATA) = 0xAAu;
    R(Z_OBJ_TILES_SIZE) = 1u;
    a = ++R(A_OBJ_TIMER + x);
    if (a == 0x0Au) { generate_object_flood(m, x); return; }
    if (a < 0x10u) { return; }
accelerate:
    R(Z_ALT_X_SPEED) = 1u;
    R(Z_ALT_X_SPEED_FRAC) = 0x80u;
    R(Z_CUR_FOOT_HOLDER) = (uint8_t)(F_RIGHT | F_HITTING);
}

/* 5:BAD0 _enemies_30: the flood's palette; past a checkpoint, the flood
 * itself ($2F) at once; in Guts Man's stage, the track sound off. */
static void enemies_30(Mm1lMachine *m, uint8_t x)
{
    int i;
    if (R(Z_STAGE) == 5u) { enemies_30_mute(m, 0xFEu); return; }
    for (i = 2; i >= 0; --i) { R(A_BG_PAL + 5u + (unsigned)i) = RD(0xBAF6u + (unsigned)i); }
    mm1l_update_background_palette(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(Z_CHECKPOINT) == 0u) { (void)delete_objects(m); return; }
    --R(A_OBJ_ID + x);
    R(A_OBJ_TIMER + x) = 0x20u;
}

/* 5:BB3F _enemies_changkey: Fire Man's fire -- up a column of flames,
 * then three dropped across the screen at random. */
static void changkey(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    if (R(A_OBJ_TIMER + x) == 0u) { (void)check_enemies_collision(m); return; }
    if (R(A_OBJ_Y_SPEED + x) & 0x80u) {
        if (R(A_OBJ_Y + x) >= 0xDCu) {
            R(A_OBJ_Y + x) = 0xE0u;
            clean_objects_speed(m, x);
            R(A_OBJ_TIMER + x) = 0x1Bu;
        }
        (void)check_enemies_collision(m);
        return;
    }
    a = R(A_OBJ_TIMER + x);
    if (a == 0xFFu) {
        if (R(A_OBJ_Y + x) < 0x07u) {
            clean_objects_speed(m, x);
            R(A_OBJ_Y + x) = 0x04u;
            R(A_OBJ_FLAG + x) = F_INVISIBLE;
            R(A_OBJ_TIMER + x) = 0x83u;
        }
        (void)check_enemies_collision(m);
        return;
    }
    if (a >= 0x83u) {
        if (a != 0xFEu) {
            ++R(A_OBJ_TIMER + x);
            (void)check_enemies_collision(m);
            return;
        }
        R(A_OBJ_Y_SPEED + x) = 0xFFu;
        R(A_OBJ_Y_SPEED_FRAC + x) = 0x10u;
        R(0x0C) = 2u;
        R(0x0D) = R(Z_RANDOM);
        do {
            uint8_t s, b;
            unsigned c;
            if (mm1l_generate_object(m, 0x31u, &s)) { return; }
            mm1l_object_speed_init(m, s, 0x74u);
            c = (unsigned)R(Z_SCREEN_X) + RD(0xBBE6u + R(0x0C));
            R(A_OBJ_X + s) = (uint8_t)c;
            R(A_OBJ_SCREEN + s) = (uint8_t)(R(Z_SCREEN) + (c >> 8));
            b = (uint8_t)(R(0x0D) & 1u);
            R(0x0D) = (uint8_t)(R(0x0D) >> 1);
            R(A_OBJ_FLAG + s) = (uint8_t)((b << 6) | F_COLLIDE_MM | F_COLLIDE_SHOT);
        } while (!(--R(0x0C) & 0x80u));
        return;
    }
    if (a == 0x08u) {
        R(A_OBJ_TIMER + x) = 0u;
        R(A_OBJ_FLAG + x) = F_COLLIDE_MM;
        mm1l_object_speed_init(m, x, 0x1Cu);
    } else if ((a & 7u) == 0u) {
        uint8_t s;
        if (!mm1l_generate_object(m, 0x31u, &s)) { mm1l_object_speed_init(m, s, 0x1Cu); }
    }
    x = R(Z_OBJ_RAM_INDEX);
    --R(A_OBJ_TIMER + x);
    (void)check_enemies_collision(m);
}

/* 7:F3BD _enemies_32_palette_alternate: the lava's (Fire Man) or the
 * wall's colours cycled every 8 frames. */
static void palette_alternate(Mm1lMachine *m, uint8_t x)
{
    uint8_t a, y;
    int i;
    if (R(Z_NMI_FRAME) & 7u) { return; }
    a = --R(A_OBJ_TIMER + x);
    if (a >= 3u) { a = 2u; }
    R(A_OBJ_TIMER + x) = a;
    y = a;
    if (R(Z_STAGE) != 3u) { y = (uint8_t)(y + 5u); }
    for (i = 0; i < 3; ++i) { R(A_BG_PAL + 13u + (unsigned)i) = RD(0xF3F2u + (unsigned)y + (unsigned)i); }
    mm1l_update_background_palette(m);
}

void mm1l_enemies_palette_alternate(Mm1lMachine *m, uint8_t x) { palette_alternate(m, x); }

/* 5:B3F9 _enemies_appearing_block_generator: Ice and Elec Man's blocks,
 * one by one (5:B486's lists by screen). */
static void appearing_block_generator(Mm1lMachine *m, uint8_t x)
{
    if (R(A_OBJ_TIMER + x) == 0xBBu) { R(A_OBJ_HP + x) = 0u; }
    if (--R(A_OBJ_TIMER + x) == 0u) {
        uint8_t y, a, s;
        uint16_t p;
        if (R(Z_STAGE) == 1u) {
            y = R(Z_SCREEN) == 0x0Au ? 0u : 2u;
        } else {
            y = R(Z_SCREEN) == 0x05u ? 4u : 6u;
        }
        p = RD16(0xB486u + y);
        R(0x04) = (uint8_t)(p & 0xFFu);
        R(0x05) = (uint8_t)(p >> 8);
        y = (uint8_t)(R(A_OBJ_HP + x) << 1);
        ++R(A_OBJ_HP + x);
        a = RD(p + y);
        if (a == 0xFFu) {
            R(A_OBJ_HP + x) = 0u;
            a = 0x3Fu;
        }
        R(A_OBJ_TIMER + x) = a;
        R(0x0E) = RD(p + (uint8_t)(y + 1u));
        R(0x0C) = 1u;
        mm1l_replace_special_blockset(m, R(0x0E));
        if (!mm1l_generate_object(m, 0x27u, &s)) {
            clean_objects_speed(m, s);
            R(A_OBJ_FLAG + s) = 0u;
            R(A_OBJ_TIMER + s) = 0x70u;
            R(A_OBJ_X + s) = R(0x0C);
            R(A_OBJ_Y + s) = R(0x0D);
            R(A_OBJ_HP + s) = R(0x0E);
            mm1l_track_queue(m, 0x2Cu);                /* track_appearing_block */
        }
    }
    (void)check_enemies_collision(m);
}

/* 5:B4C2 _enemies_appearing_block: $70 frames, then its block gone. */
static void appearing_block(Mm1lMachine *m, uint8_t x)
{
    if ((R(A_OBJ_FRAMESET + x) & 0xF0u) == 0x50u) { R(A_OBJ_FRAMESET + x) = 0x50u; }
    if (--R(A_OBJ_TIMER + x) != 0u) {
        if (!check_enemies_collision(m)) { return; }
        x = R(Z_OBJ_RAM_INDEX);
    }
    R(0x0C) = 0u;
    mm1l_replace_special_blockset(m, R(A_OBJ_HP + x));
    (void)delete_objects(m);
}

/* 5:B4E6 _enemies_fireball: Fire Man's lava fireballs, up and across by
 * the points of 5:B592, round again from the bottom. */
static void fireball(Mm1lMachine *m, uint8_t x)
{
    uint8_t y, a;
    if (R(A_OBJ_SCREEN + x) == 0x0Au) { R(A_OBJ_TIMER + x) = 6u; }
    if (R(A_OBJ_TIMER + x) & 1u) {
        if (R(A_OBJ_FRAMESET + x) == 0u) { R(A_OBJ_FRAMESET + x) = 0x30u; }
        y = R(A_OBJ_TIMER + x);
        a = RD(0xB592u + y);
        if (R(A_OBJ_FLAG + x) & F_RIGHT) {
            if (a >= R(A_OBJ_X + x)) { goto unturn; }
        } else {
            if (a < R(A_OBJ_X + x)) { goto unturn; }
        }
        R(A_OBJ_X + x) = a;
        R(A_OBJ_FRAMESET + x) = 0u;
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_TEMPORARY);
        mm1l_object_speed_init(m, x, 0x68u);
        ++R(A_OBJ_TIMER + x);
    } else {
        if (R(A_OBJ_FRAMESET + x) == 0x30u) { R(A_OBJ_FRAMESET + x) = 0u; }
        y = R(A_OBJ_TIMER + x);
        a = RD(0xB592u + y);
        if (a >= R(A_OBJ_Y + x)) { goto unturn; }
        R(A_OBJ_Y + x) = a;
        R(A_OBJ_FRAMESET + x) = 0x30u;
        R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + x) ^ F_RIGHT) & (uint8_t)~F_TEMPORARY);
        mm1l_object_speed_init(m, x, 0x60u);
        ++R(A_OBJ_TIMER + x);
    }
unturn:
    if (R(A_OBJ_Y + x) >= 0xD8u) {
        R(A_OBJ_X + x) = RD(0xB599u + (uint8_t)(R(A_OBJ_SCREEN + x) - 0x0Au));
        R(A_OBJ_Y + x) = 4u;
        R(A_OBJ_TIMER + x) = 0u;
        mm1l_object_speed_init(m, x, 0x2Cu);
    }
    (void)check_enemies_collision(m);
}

/* 5:B66B (the flame pillar's @find_flame_pillar_index): its fire block's
 * record ($0C: the index * 6) by its x and screen. */
static void find_flame_pillar_index(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = (uint8_t)((R(A_OBJ_X + x) & 0xF0u) | R(A_OBJ_SCREEN + x));
    uint16_t t = R(Z_STAGE) == 6u ? 0xB6A7u : 0xB698u;
    unsigned y;
    for (y = 0u; y < 256u; ++y) {
        if (RD(t + y) == a) { break; }
    }
    if (y == 256u) {
        if (t == 0xB6A7u) { mm1l_fault(m, MM1L_BANK_ADDR(5, 0xB690)); }
        y = 0u;
    }
    R(0x0C) = (uint8_t)(y * 6u);
}

/* 5:B59B _enemies_flame_pillar: up out of its fire block, down, hidden;
 * Ice Slasher freezes it (and its block's top where it stands). */
static void flame_pillar(Mm1lMachine *m, uint8_t x)
{
    if (R(A_OBJ_FLAG + x) & F_INVISIBLE) {
        if (--R(A_OBJ_TIMER + x) == 0u) {
            R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
            R(A_OBJ_Y_SPEED + x) = 0x02u;
            R(A_OBJ_TIMER + x) = 0x20u;
        }
        goto nz;
    }
    if (R(A_OBJ_FLAG + x) & F_HITTING) {
        R(A_OBJ_FLAG + x) = 0u;
        if (R(Z_WEAPON) == 2u) {
            uint8_t y0 = R(A_OBJ_Y + x), v;
            R(A_OBJ_Y + x) = (uint8_t)(y0 & 0xF0u);
            if (R(A_OBJ_Y_SPEED + x) & 0x80u) {
                v = (uint8_t)(y0 & 0x0Fu);
                if (v == 0u) { goto skip; }
                v = (uint8_t)((v ^ 0x0Fu) + 1u);
                R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + 0x10u);
            } else {
                v = y0;
            }
            R(0x0C) = (uint8_t)((v & 0x0Fu) >> 1);
            R(A_OBJ_TIMER + x) = (uint8_t)(R(A_OBJ_TIMER + x) - R(0x0C));
        skip:
            find_flame_pillar_index(m, x);
            mm1l_fire_block_frozen(m, (uint8_t)(R(A_OBJ_Y + x) - 0x20u));
            goto check_frozen;
        }
    }
    if (R(A_OBJ_FROZEN + x) != 0u) { goto check_frozen; }
    R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
    if (R(A_OBJ_FRAMESET + x) == 0x30u) { R(A_OBJ_FRAMESET + x) = 0u; }
    if (--R(A_OBJ_TIMER + x) == 0u) {
        uint8_t v = R(A_OBJ_Y_SPEED + x), t;
        if (v == 0u) {
            R(A_OBJ_Y_SPEED + x) = 0xFEu;
            t = 0x20u;
        } else if (!(v & 0x80u)) {
            R(A_OBJ_Y_SPEED + x) = 0u;
            t = 0x20u;
        } else {
            R(A_OBJ_Y_SPEED + x) = 0u;
            R(A_OBJ_FLAG + x) = F_INVISIBLE;
            t = 0x18u;
        }
        R(A_OBJ_TIMER + x) = t;
    }
    goto nz;
check_frozen:
    if (R(A_OBJ_FROZEN + x) == 1u) {
        find_flame_pillar_index(m, x);
        mm1l_fire_block_restored(m);
    }
    R(A_OBJ_FRAMESET + x) = 0x30u;
nz:
    if (check_enemies_collision(m)) {
        find_flame_pillar_index(m, R(Z_OBJ_RAM_INDEX));
        mm1l_fire_block_restored(m);
    }
}

/* ---- the Wily stages (L4) ----------------------------------------------------------- */

#define Z_YD_TILES_FLAG 0xAAu   /* zyellow_devil_object_tiles_flag */

/* 7:E91D _yellow_devil_write_to_appu_address: $05/$04 and the four tiles
 * $06-$09 into the NMI's pairs list (the $FF upload). */
void mm1l_yd_write_to_appu_address(Mm1lMachine *m)
{
    uint8_t y = (uint8_t)(R(Z_YD_TILES_FLAG) << 1), i;
    R(A_OBJ_PPU_ADDR + y) = R(0x05);
    R(A_OBJ_PPU_ADDR + 1u + y) = R(0x04);
    y = (uint8_t)(y << 1);
    for (i = 0u; i != 4u; ++i) { R(A_OBJ_PPU_DATA + 18u + y + i) = R(0x06u + i); }
    ++R(Z_YD_TILES_FLAG);
    R(Z_OBJ_TILES_SIZE) = 0xFFu;
}

/* 7:E944 _yellow_devil_convert_coord_to_ppu_address: slot X's block in
 * the nametable at $2400 ($05/$04). */
static void yd_convert_coord(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(A_OBJ_Y + x) & 0xF0u);
    R(0x05) = (uint8_t)((0x09u << 2) | (a >> 6));
    R(0x04) = (uint8_t)(a << 2);
    R(0x04) = (uint8_t)((uint8_t)((uint8_t)(R(A_OBJ_X + x) - 8u) >> 3) | R(0x04));
}

/* 7:E8B3 _yellow_devil_write_special_tiles: 4 tiles from 7:EA21 + X. */
static void yd_write_special_tiles(Mm1lMachine *m, uint8_t x)
{
    uint8_t y;
    for (y = 0u; y != 4u; ++y) { R(0x06u + y) = RD(0xEA21u + (uint8_t)(x + y)); }
    mm1l_yd_write_to_appu_address(m);
}

/* 7:E873 _draw_yellow_devil_tiles: slot X's block drawn (its timer: the
 * entry of 7:E989; $FF: two blocks, the one above from the specials). */
static void draw_yellow_devil_tiles(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = R(A_OBJ_TIMER + x), i;
    if (RD(0xE989u + y) == 0xFFu) {
        R(0x05) = RD(0xE98Bu + y);
        R(0x04) = RD(0xE98Cu + y);
        yd_write_special_tiles(m, RD(0xE98Au + y));
        x = R(Z_OBJ_RAM_INDEX);
        yd_convert_coord(m, x);
        y = R(A_OBJ_TIMER + x);
        yd_write_special_tiles(m, (uint8_t)(RD(0xE98Au + y) | 4u));
        return;
    }
    yd_convert_coord(m, x);
    for (i = 0u; i != 4u; ++i) { R(0x06u + i) = RD(0xE989u + (uint8_t)(y + i)); }
    mm1l_yd_write_to_appu_address(m);
}

static void yd_write_00tiles(Mm1lMachine *m)
{
    R(0x06) = 0u;
    R(0x07) = 0u;
    R(0x08) = 0u;
    R(0x09) = 0u;
}

/* 7:E8C5 _yellow_devil_disappear: the block the blob leaves (its mirror
 * entry, $4C across) cleared. */
static void yellow_devil_disappear(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = R(A_OBJ_TIMER + x), y;
    a = a >= 0x4Cu ? (uint8_t)(a - 0x4Cu) : (uint8_t)(a + 0x4Cu);
    R(0x0C) = a;
    y = a;
    if (RD(0xE989u + y) == 0xFFu) {
        R(0x05) = RD(0xE98Bu + y);
        R(0x04) = RD(0xE98Cu + y);
        if (y == 0x08u) {
            yd_write_special_tiles(m, 0x40u);
        } else if (y == 0x54u) {
            yd_write_special_tiles(m, 0x44u);
        } else {
            yd_write_00tiles(m);
        }
        mm1l_yd_write_to_appu_address(m);
        y = R(0x0C);
    }
    x = R(Z_OBJ_RAM_INDEX);
    yd_convert_coord(m, x);
    yd_write_00tiles(m);
    mm1l_yd_write_to_appu_address(m);
}

/* 5:BCF4 _enemies_yellow_devil_parts: a blob flying across, its block
 * drawn where it lands (a hit spot, 5:BD7B, made there as $39). */
static void yellow_devil_parts(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    a = R(A_OBJ_FRAMESET + x);
    if (a < 0x30u) { return; }
    if (a == 0x30u) {
        R(A_OBJ_X_SPEED + x) = 4u;
        yellow_devil_disappear(m, x);
        return;
    }
    if (a < 0x70u) {
        if (a == 0x64u) { R(A_OBJ_FRAMESET + x) = 0x30u; }
        if (R(A_OBJ_FLAG + x) & F_RIGHT) {
            if (R(A_OBJ_X + x) < R(A_OBJ_HP + x)) { return; }
        } else {
            if (R(A_OBJ_X + x) >= R(A_OBJ_HP + x)) { return; }
        }
        R(A_OBJ_X + x) = R(A_OBJ_HP + x);              /* @arrived */
        R(A_OBJ_FRAMESET + x) = 0x70u;
        clean_objects_speed(m, x);
        a = 0u;                                        /* (A: _clean_objects_speed's 0) */
    }
    if (a == 0x93u) {
        int y;
        uint8_t s;
        a = R(A_OBJ_TIMER + x);
        for (y = 7; y >= 0; --y) {
            if (RD(0xBD7Bu + (unsigned)y) == a) { break; }
        }
        if (y >= 0) {
            R(0x0C) = (uint8_t)y;
            if (!mm1l_generate_object(m, 0x39u, &s)) {
                R(A_OBJ_FLAG + s) = (uint8_t)(F_COLLIDE_MM | F_INVISIBLE);
                mm1l_object_speed_init(m, s, 8u);
                R(A_OBJ_Y + s) = 0x78u;
                R(A_OBJ_TIMER + s) = R(0x0C);
            }
        }
        draw_yellow_devil_tiles(m, R(Z_OBJ_RAM_INDEX));
        return;
    }
    if (a == 0x94u) { (void)delete_objects(m); }
}

/* 5:BD98 _enemies_3b: Wily 2's refights (Cut Man by room $1C, else Elec
 * Man), Wily 3/4's (5:BDE7 by room), the boss's AI started and the pads
 * held ($68); in Wily 1 the Yellow Devil's two shields. */
static void enemies_3b(Mm1lMachine *m, uint8_t x)
{
    uint8_t y, s;
    if (R(Z_STAGE) == 7u) {
        y = R(Z_SCREEN) == 0x1Cu ? 0u : 4u;
    } else if (R(Z_STAGE) == 6u) {
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_RIGHT);
        mm1l_object_speed_init(m, x, 0xCCu);
        R(A_OBJ_ID + x) = 0x13u;                       /* objects_foot_holder */
        if (mm1l_generate_object(m, 0x13u, &s)) { return; }
        R(A_OBJ_FLAG + s) = F_COLLIDE_MM;
        mm1l_object_speed_init(m, s, 0xCCu);
        R(A_OBJ_X + s) = 0x4Cu;
        return;
    } else {
        y = RD((uint16_t)(0xBDE7u - 0x1Du + R(Z_SCREEN)));
        if (y == 0u) { goto forced; }
    }
    R(Z_CURRENT_BOSS) = y;
    R(Z_BOSS_AI) = 2u;
forced:
    R(Z_FORCE_FLAG) = 1u;
    (void)delete_objects(m);
}

/* 5:BDEB _enemies_wily_machine_1_large_bullet_move: round its owner
 * (slot hp) by the flip tables of 5:A4FA. */
static void wily_machine_large_bullet_move(Mm1lMachine *m, uint8_t x)
{
    uint8_t o = R(A_OBJ_HP + x), y;
    unsigned c;
    R(0x00) = R(A_OBJ_X + o);
    R(0x01) = R(A_OBJ_SCREEN + o);
    R(0x0D) = R(A_OBJ_Y + o);
    y = (uint8_t)((--R(A_OBJ_TIMER + x) >> 2) & 7u);
    R(A_OBJ_Y + x) = (uint8_t)(R(0x0D) + RD(0xA4FAu + y));
    c = (unsigned)R(0x00) + RD(0xA502u + y);
    R(A_OBJ_X + x) = (uint8_t)c;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(0x01) + RD(0xA50Au + y) + (c >> 8));
    (void)check_enemies_collision(m);
}

/* 5:BE26 _enemies_all_stages_clear: Dr. Wily walks to the wall, bows;
 * the stage won at its frame $B0. */
static void all_stages_clear(Mm1lMachine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(A_OBJ_FRAMESET + x) & 0xF0u);
    if (a == 0u) {
        R(A_OBJ_FRAMESET + x) = 0u;
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        if (R(Z_TSA_PTRS + 1u) != 0u) { R(A_OBJ_FRAMESET + x) = 0x10u; }
        return;
    }
    if (a != 0xB0u) { return; }
    R(A_OBJ_FRAMESET + x) = a;
    mm1l_stage_clear(m);
}

/* 7:F628 _update_distance_speed: slot X aimed at slot 0 from slot $2F
 * ($0C: the x distance) at the speed $01.$00. */
void mm1l_update_distance_speed(Mm1lMachine *m, uint8_t x)
{
    unsigned s;
    R(0x02) = R(0x0C);
    s = (unsigned)R(A_OBJ_Y + R(Z_OBJ_RAM_INDEX)) - R(A_OBJ_Y);
    R(0x03) = (uint8_t)s;
    mm1l_shoot_with_255fraction_speed(m, x, !(s >> 8));
}

/* 5:BC01 _enemies_copy_robot_rolling_cutter: out and up, then back to
 * the Copy Robot (Mega Man's place held by his while it aims). */
static void copy_robot_rolling_cutter(Mm1lMachine *m, uint8_t x)
{
    uint8_t keep_x, keep_y;
    unsigned c;
    if (R(A_OBJ_TIMER + x) < 0x2Au) {
        ++R(A_OBJ_TIMER + x);
        c = (unsigned)R(A_OBJ_Y_SPEED_FRAC + x) - 0x1Au;
        R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)c;
        R(A_OBJ_Y_SPEED + x) = (uint8_t)(R(A_OBJ_Y_SPEED + x) - ((c >> 8) & 1u));
        (void)check_enemies_collision(m);
        return;
    }
    if (R(A_OBJ_TIMER + x) == 0x2Au) {
        R(Z_BOSS_COORD_SPEED_FRAC) = 0x80u;
        R(0xA8u) = 0x80u;                              /* zenemies_coord_speed_fraction */
        R(Z_BOSS_COORD_SPEED) = 2u;
        R(0xA9u) = 2u;
        ++R(A_OBJ_TIMER + x);
    }
    keep_x = R(A_OBJ_X);
    keep_y = R(A_OBJ_Y);
    R(A_OBJ_X) = R(A_OBJ_X + 1u);
    R(A_OBJ_Y) = R(A_OBJ_Y + 1u);
    R(0x0C) = mm1l_enemies_face_to_megaman(m, x);
    c = (unsigned)R(Z_BOSS_COORD_SPEED_FRAC) + 8u;
    R(Z_BOSS_COORD_SPEED_FRAC) = (uint8_t)c;
    R(0x00) = (uint8_t)c;
    R(Z_BOSS_COORD_SPEED) = (uint8_t)(R(Z_BOSS_COORD_SPEED) + (c >> 8));
    R(0x01) = R(Z_BOSS_COORD_SPEED);
    mm1l_update_distance_speed(m, x);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(0x03) < 0x0Cu && R(0x02) < 0x0Cu) {
        R(A_OBJ_Y + x) = 0xF8u;                        /* caught */
    } else {
        if ((R(0xA8u) | R(0xA9u)) != 0u) {
            c = (unsigned)R(0xA8u) - 0x20u;
            R(0xA8u) = (uint8_t)c;
            R(0xA9u) = (uint8_t)(R(0xA9u) - ((c >> 8) & 1u));
            c = (unsigned)R(A_OBJ_Y_SPEED_FRAC + x) - R(0xA8u);
            R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)c;
            R(A_OBJ_Y_SPEED + x) = (uint8_t)(R(A_OBJ_Y_SPEED + x) - R(0xA9u) - ((c >> 8) & 1u));
        }
        (void)check_enemies_collision(m);
    }
    R(A_OBJ_Y) = keep_y;
    R(A_OBJ_X) = keep_x;
}

/* 5:BCA5 _enemies_copy_robot_hyper_bomb: bounces, bursts at its timer. */
static void copy_robot_hyper_bomb(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    if (--R(A_OBJ_TIMER + x) == 0u) {
        enemies_explosion(m);
        return;
    }
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(Z_TSA_PTRS + 1u) == 0u) { return; }
    a = R(Z_BOSS_COORD_SPEED);
    if (a != 0u) { --R(Z_BOSS_COORD_SPEED); }
    R(A_OBJ_Y_SPEED + x) = a;
    R(A_OBJ_Y_SPEED_FRAC + x) = a;
    {
        uint8_t c = (uint8_t)(R(A_OBJ_X_SPEED + x) & 1u);
        R(A_OBJ_X_SPEED + x) = (uint8_t)(R(A_OBJ_X_SPEED + x) >> 1);
        R(A_OBJ_X_SPEED_FRAC + x) = (uint8_t)((R(A_OBJ_X_SPEED_FRAC + x) >> 1) | (c << 7));
    }
}

/* 5:BCC8 _enemies_copy_robot_fire_storm_shield: round the Copy Robot. */
static void copy_robot_fire_storm_shield(Mm1lMachine *m, uint8_t x)
{
    uint8_t y;
    unsigned c;
    if (--R(A_OBJ_TIMER + x) == 0u) { (void)delete_objects(m); return; }
    y = (uint8_t)(R(A_OBJ_TIMER + x) & 7u);
    R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + 1u) + RD(0xA4FAu + y));
    c = (unsigned)R(A_OBJ_X + 1u) + RD(0xA502u + y);
    R(A_OBJ_X + x) = (uint8_t)c;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + 1u) + RD(0xA50Au + y) + (c >> 8));
}

/* ---- CWU-01P (7:F3FC-F515) ------------------------------------------------------- */

/* 7:F47C (the bubble's speed from the table at Y by the kills, $44) */
static int cwu_speed(Mm1lMachine *m, uint8_t x, uint16_t table)
{
    mm1l_object_speed_init(m, x, RD(table + R(Z_BOSS_MOVE_TIMER)));
    return 0;
}

static int cwu_at_top_middle(Mm1lMachine *m, uint8_t x)            /* 7:F49E */
{
    return cwu_speed(m, x, 0xF503u);
}

static int cwu_at_bottom(Mm1lMachine *m, uint8_t x, uint8_t flag)   /* 7:F466 / 7:F471 */
{
    R(A_OBJ_FLAG + x) = flag;
    return cwu_speed(m, x, 0xF4F5u);
}

/* 7:F4A6 _cwu_01p_ai: the next bubble at one of three places (by
 * chance): carry clear; set when one is out. */
int mm1l_cwu_01p_ai(Mm1lMachine *m)
{
    uint8_t x, y;
    R(0x0C) = mm1l_random_integer(m, 3u);
    if (mm1l_generate_object(m, 0x3Au, &x)) { return 1; }
    R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
    y = R(0x0C);
    R(A_OBJ_X + x) = RD(0xF50Au + y);
    R(A_OBJ_Y + x) = RD(0xF50Du + y);
    R(A_OBJ_TIMER + x) = 0xDEu;
    if (y == 0u) { return cwu_at_top_middle(m, x); }
    if (y == 1u) { return cwu_at_bottom(m, x, (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT | F_RIGHT)); }
    return cwu_at_bottom(m, x, (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT));
}

/* 7:F3FC _enemies_cwu_01p: the bubble round the room, a shot at Mega Man
 * every 32 frames; burst: 7:F4D8 (a kill, 4 of the boss's energy). */
static void cwu_01p(Mm1lMachine *m, uint8_t x)
{
    if ((R(A_OBJ_FRAMESET + x) & 0xF0u) == 0x30u) { R(A_OBJ_FRAMESET + x) = 0x30u; }
    if (R(A_OBJ_FROZEN + x) == 0u) {
        uint8_t t = --R(A_OBJ_TIMER + x);
        if (t < 0x60u && (t & 0x1Fu) == 0u) {
            uint8_t flag = R(A_OBJ_FLAG + x), s;
            R(0x0C) = mm1l_enemies_face_to_megaman(m, x);
            if (!mm1l_generate_object(m, 0u, &s)) {
                R(A_OBJ_POINTER + s) = 0x7Cu;
                R(0x01) = 2u;
                R(0x00) = 0u;
                mm1l_update_distance_speed(m, s);
            }
            x = R(Z_OBJ_RAM_INDEX);
            R(A_OBJ_FLAG + x) = flag;
            if (R(A_OBJ_TIMER + x) == 0u) { R(A_OBJ_TIMER + x) = 0xDEu; }
        }
    }
    (void)check_enemies_collision(m);
    x = R(Z_OBJ_RAM_INDEX);
    if (R(A_OBJ_ID + x) == ID_KILLED) {                /* 7:F4D8 _cwu_01p_killed */
        uint8_t y;
        ++R(Z_BOSS_MOVE_TIMER);
        ++R(Z_BOSS_AI);
        y = R(Z_BOSS_MOVE_TIMER);
        R(A_OBJ_PAL + 10u) = RD(0xF510u - 1u + y);
        R(Z_BOSS_MOVE_STAGE) = 0x7Eu;
        R(A_BOSS_HP) = (uint8_t)(R(A_BOSS_HP) - 4u);
        mm1l_update_object_palette(m);
        return;
    }
    if (R(A_OBJ_Y_SPEED + x) == 0u) {                  /* _cwu_01p_left_or_right_move */
        if (R(A_OBJ_FLAG + x) & F_RIGHT) {
            if (R(A_OBJ_X + x) >= 0xD0u) { (void)cwu_at_top_middle(m, x); }
        } else if (R(A_OBJ_X + x) < 0x30u) {
            (void)cwu_speed(m, x, 0xF4FCu);
        }
        return;
    }
    if (R(A_OBJ_Y_SPEED + x) & 0x80u) {                /* _cwu_01p_move_down */
        if (R(A_OBJ_Y + x) >= 0xA0u) { (void)cwu_at_bottom(m, x, (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT)); }
        return;
    }
    if (R(A_OBJ_Y + x) < 0x40u) {
        (void)cwu_at_bottom(m, x, (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT | F_RIGHT));
    }
}

/* 5:AA29 _run_enemies_ai: slot X's routine by its id. */
void mm1l_run_enemies_ai(Mm1lMachine *m, uint8_t x)
{
    uint16_t h = RD16(0xAA3Bu + (uint8_t)(R(A_OBJ_ID + x) << 1));
    R(0x04) = (uint8_t)(h & 0xFFu);
    R(0x05) = (uint8_t)(h >> 8);
    switch (h) {
    case 0xAAD1u: bunby_heli(m, x); break;
    case 0xABF2u: big_eye_kamadoma(m, x, 0x6Cu); break;
    case 0xABF6u: big_eye_kamadoma(m, x, 0x00u); break;
    case 0xACCAu: adhering_suzy(m, x); break;
    case 0xAE11u: mambu(m, x); break;
    case 0xAF26u: blaster(m, x); break;
    case 0xB2CAu: screw_driver(m, x, 0x08u, 0x08u, 0x04u); break;
    case 0xB2D6u: screw_driver(m, x, 0xF8u, 0x09u, 0xFCu); break;
    case 0xB6CFu: super_cutter_standby(m, x); break;
    case 0xAB79u: metall(m, x); break;
    case 0xAC5Eu: gabyoall(m, x); break;
    case 0xAD28u: watcher(m, x); break;
    case 0xAD77u: pepe(m, x); break;
    case 0xAFB5u: bombombomb(m, x); break;
    case 0xB054u: sniper_joe(m, x); break;
    case 0xB117u: foot_holder(m, x); break;
    case 0xB1DAu: crazy_razy(m, x); break;
    case 0xB23Cu: pickelman(m, x); break;
    case 0xB3B0u: thrower(m, x); break;
    case 0xB70Fu: crazy_razy_head_1(m, x); break;
    case 0xB756u: crazy_razy_foot_1(m, x); break;
    case 0xB80Au: crazy_razy_head_2(m, x); break;
    case 0xB868u:                                      /* _enemies_crazy_razy_hit */
        if (R(A_OBJ_FRAMESET + x) != 0u) { R(A_OBJ_Y + x) = 0xF8u; }
        (void)check_enemies_collision(m);
        break;
    case 0xB876u:                                      /* _enemies_bombombomb_cluster: bursts on landing */
        (void)check_enemies_collision(m);
        x = R(Z_OBJ_RAM_INDEX);
        if ((R(Z_TSA_PTRS) | R(Z_TSA_PTRS + 1u)) != 0u) { cluster_explodes(m, x); }
        break;
    case 0xB898u:                                      /* _enemies_bomb_explosion_cluster: 14 frames */
        if (++R(A_OBJ_TIMER + x) == 0x0Eu) { R(A_OBJ_Y + x) = 0xF8u; break; }
        (void)check_enemies_collision(m);
        break;
    case 0xB8A8u:                                      /* _enemies_crazy_razy_foot_2: runs, then bursts */
        if (--R(A_OBJ_TIMER + x) != 0u) { (void)check_enemies_collision(m); break; }
        cluster_explodes(m, x);
        break;
    case 0xB8AFu: watcher_move(m, x); break;
    case 0xB921u: track_platform(m, x); break;
    case 0xBA6Eu: enemies_2f(m, x); break;
    case 0xBAD0u: enemies_30(m, x); break;
    case 0xBB3Fu: changkey(m, x); break;
    case 0xF3BDu: palette_alternate(m, x); break;
    case 0xB3F9u: appearing_block_generator(m, x); break;
    case 0xB4C2u: appearing_block(m, x); break;
    case 0xB4E6u: fireball(m, x); break;
    case 0xB59Bu: flame_pillar(m, x); break;
    case 0xBCF4u: yellow_devil_parts(m, x); break;
    case 0xBC01u: copy_robot_rolling_cutter(m, x); break;
    case 0xBCA5u: copy_robot_hyper_bomb(m, x); break;
    case 0xBCC8u: copy_robot_fire_storm_shield(m, x); break;
    case 0xBD83u:                                      /* _enemies_yellow_devil_1: gone at its stage */
        if (R(Z_BOSS_MOVE_STAGE) == RD(0xBD90u + R(A_OBJ_TIMER + x))) { (void)delete_objects(m); }
        break;
    case 0xBD98u: enemies_3b(m, x); break;
    case 0xBDEBu: wily_machine_large_bullet_move(m, x); break;
    case 0xBE26u: all_stages_clear(m, x); break;
    case 0xF3FCu: cwu_01p(m, x); break;
    case 0xD006u:                                      /* (an id past the table, Wily 1's garbage: 7:D006,
                                                          mid _scrolling_up_down -- the ROM runs on there) */
        mm1l_scrolling_d006(m, x, (uint8_t)(R(A_OBJ_ID + x) << 1));
        break;
    case 0xB6AFu:                                      /* the items: a drop lasts 240 frames */
        if (R(A_OBJ_FLAG + x) & F_TEMPORARY) {
            if (++R(A_OBJ_TIMER + x) == 0xF0u) { (void)delete_objects(m); break; }
        }
        (void)check_enemies_collision(m);
        break;
    case 0xB6C3u: (void)check_enemies_collision(m); break;
    case 0xB6C7u:                                      /* an explosion: its frames, then gone */
        if (R(A_OBJ_FRAMESET + x) != 0u) { (void)check_enemies_collision(m); break; }
        (void)delete_objects(m);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(5, h));
        break;
    }
}
