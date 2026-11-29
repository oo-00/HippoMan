/* mm1l_boss.c -- MM1's bosses, lifted (docs/MM1_LIFT_PLAN.md, L2): the
 * bosses' pass (7:DB8C _run_bosses_ai: the door closing, the boss made,
 * his energy filling, his AI by 7:EDAC), their shared helpers (7:EDC2-
 * EF56, 7:F8C6), Cut Man (7:DC8B), and L3's: Bomb Man (7:DFF0, his
 * entrance's bomb 7:DC2B), Ice Man (7:E111), Fire Man (7:E2E4), Elec Man
 * (7:E434) and Guts Man (7:E56E); a boss's death (7:CA2D) and the stage
 * clear with its tally (7:C05A-C203).  Transcribed from the ROM with the
 * lsmmega disassembly's names, cited by bank:address; the Wily bosses
 * are L4's, below. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define BOSS      1u          /* the boss's slot */

void mm1l_close_door(Mm1lMachine *m);                    /* mm1l_game.c, 7:D092 */
void mm1l_explosion(Mm1lMachine *m);                     /* mm1l_objects.c */
int  mm1l_explosion_timer(Mm1lMachine *m);
void mm1l_stage_clear(Mm1lMachine *m);
int  mm1l_cwu_01p_ai(Mm1lMachine *m);                    /* mm1l_enemies.c, 7:F4A6 */
static void tiles_update(Mm1lMachine *m, uint8_t a, uint8_t x, uint8_t y);

/* The capture's knobs (tools/mm1l_knobs.lua, at 7:DB8C each pass). */
static void ga_db8c(Mm1lMachine *m);

static void knobs(Mm1lMachine *m)
{
    int hurt = m->ga.on && m->ga.hurt != 0u && m->ga.state >= GA_FLOW_BEATEN;   /* (ga.hurt: no refill from then) */
    if (m->knob_god && (R(Z_HP) & 0x1Fu) != 0u && !hurt) { R(Z_HP) = 0x1Cu; }
    if (m->full_hp && R(Z_HP) != 0u && !hurt) { R(Z_HP) = 0x1Cu; }   /* (the host's) */
    if (m->boss_hp_every > 0) {                        /* (the host's: each fight from this energy) */
        if (R(Z_BOSS_AI) < 5u) {
            m->boss_hp_applied = 0;
        } else if (!m->boss_hp_applied) {
            m->boss_hp_applied = 1;
            R(A_BOSS_HP) = (uint8_t)m->boss_hp_every;
        }
    }
    if (m->knob_invuln && R(Z_MM_INVINC) < 2u && !(m->knob_invuln == 2 && R(Z_BOSS_AI) >= 5u)) {
        R(Z_MM_INVINC) = 2u;                           /* (MM1_INVULN=2, the lift's own: off in a boss's fight) */
    }
    if (m->knob_weapon > 0) {
        R(Z_WEAPON) = (uint8_t)m->knob_weapon;
        R(0x6Au + (unsigned)m->knob_weapon) = 0x1Cu;
        if (!m->knob_weapon_closed) { R(0x52) = 0xFFu; m->knob_weapon_closed = 1; }
    }
    if (m->knob_boss_hp >= 0 && R(A_OBJ_POINTER + 1u) == 0x85u) {
        R(A_BOSS_HP) = (uint8_t)m->knob_boss_hp;
        m->knob_boss_hp = -1;
    }
    ga_db8c(m);
}

/* ---- the Boss Gauntlet's win flow (ga_flow.h; tools/mm1l_knobs.lua's MM1_GA_*) -------- */

/* With m->ga.on (off: every hook here returns at once), a Robot Master's
 * defeat (stage $31 0-5) goes as MM2's gauntlet.  MM1's own already leaves
 * Mega Man in control: 7:CA2D _boss_death holds the world 32 frames
 * (_clear_timer), runs his explosion (12 more), mutes the music, drops the
 * heart (objects_heart_part, $44, slot $1F, from x $80 y $28) and goes back
 * to the stage loop; touching the heart (7:C833 _get_items) starts 7:C05A
 * _stage_clear -- the jingle, the tally, the weapon got, the select.  So:
 *   7:CA2D  the flow's BEATEN (and a test's energy, ga.hurt);
 *   7:CA7B  (the heart made) the heart -- MM1's own exit from a Robot
 *           Master's room -- moved to the far side from Mega Man (x $D8 if
 *           he is left of $80, else $28), falling to the floor as the ROM's;
 *   7:DB8C  once enough of slots $10 up are free (his explosion's pieces
 *           gone), the tier's drops as the game's own capsules (5:BEE9's
 *           drops' bytes: ids $40/$3E/$3F/$3D, falling from rest, without
 *           objects_temporary, so they never time out) at his height, x -/+
 *           $18/$38 from him: DROPS, then EXIT;
 *   7:C05A  the heart touched: TAKEN (the gauntlet's return WON follows, as
 *           it always has; the stage clear never runs there).
 * The kill harness (ga_kill, or kill_boss with ga.on): n passes of 7:DB8C
 * into his fight ($3E >= 5), at 5:A298 (_mega_buster_collision) his energy
 * $06C1 = 1 and the first live buster shot (slots 2-4) put on him, so the
 * ROM's own hit (7:C8B2) kills him. */

static const uint8_t k_ga_item[4] = { 0x40u, 0x3Eu, 0x3Fu, 0x3Du };   /* 0x76-0x79: large/small life, weapon */

static int ga_rm(const Mm1lMachine *m) { return m->ga.on && R(Z_STAGE) < 6u; }

/* 7:CA2D (_boss_death's start) */
void mm1l_ga_beaten(Mm1lMachine *m)
{
    if (!ga_rm(m) || m->ga.state != GA_FLOW_FIGHT || R(Z_CURRENT_BOSS) != R(Z_STAGE)) { return; }
    m->ga.state = GA_FLOW_BEATEN;
    if (m->ga.hurt >= 1u && m->ga.hurt <= 28u) { R(Z_HP) = m->ga.hurt; }
}

/* 7:CA7B (the heart made, JMP @return_stage_loop) */
void mm1l_ga_exit(Mm1lMachine *m)
{
    if (!ga_rm(m) || m->ga.state != GA_FLOW_BEATEN) { return; }
    R(A_OBJ_X + 0x1Fu) = (uint8_t)(R(A_OBJ_X) - R(Z_SCREEN_X)) < 0x80u ? 0xD8u : 0x28u;
}

/* 7:DB8C (each pass, after the knobs): the kill harness's count; the drops. */
static void ga_db8c(Mm1lMachine *m)
{
    uint8_t px, py, y, n, i;
    if (!ga_rm(m)) { return; }
    if ((m->ga_kill > 0 || m->kill_boss) && m->ga.state == GA_FLOW_FIGHT && R(Z_BOSS_AI) >= 5u) { ++m->ga_kill_count; }
    if (m->ga.state != GA_FLOW_BEATEN || R(A_OBJ_ID + 0x1Fu) != 0x44u || R(A_OBJ_Y + 0x1Fu) == 0xF8u) { return; }
    for (n = 0u, y = 0x10u; y < R(Z_SPRITES_PTR); ++y) {
        if (R(A_OBJ_Y + y) == 0xF8u) { ++n; }
    }
    if (n < m->ga.ndrops) { return; }
    px = R(A_OBJ_X);
    py = R(A_OBJ_Y) < 0x38u ? 0x38u : R(A_OBJ_Y);
    for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
        uint8_t k = (uint8_t)(m->ga.drops[i] - GA_FLOW_BIG_HEALTH), off = (uint8_t)(0x18u + i * 0x20u);
        if (k > 3u) { continue; }
        y = 0x10u;
        if (mm1l_check_object(m, &y)) { break; }
        R(A_OBJ_ID + y) = k_ga_item[k];                /* (7:F67B's bytes, then 5:BEE9's) */
        R(A_OBJ_POINTER + y) = 0xFFu;
        R(A_OBJ_Y + y) = py;
        R(A_OBJ_Y_FRAC + y) = 0u;
        R(A_OBJ_X + y) = (uint8_t)(px - R(Z_SCREEN_X)) > (uint8_t)(0x20u + off) ? (uint8_t)(px - off) : (uint8_t)(px + off);
        R(A_OBJ_X_FRAC + y) = 0u;
        R(A_OBJ_SCREEN + y) = R(A_OBJ_SCREEN);
        R(A_OBJ_FLAG + y) = (uint8_t)(F_COLLIDE_MAP | F_COLLIDE_MM);
        R(A_OBJ_HP + y) = 0x14u;
        R(A_OBJ_FRAMESET + y) = 0u;
        R(A_OBJ_TIMER + y) = 0u;
        R(A_OBJ_FROZEN + y) = 0u;
        R(A_TRACK_QUEUE + y) = 0u;
        R(A_OBJ_Y_SPEED_FRAC + y) = 0u;
        R(A_OBJ_Y_SPEED + y) = 0u;
        R(A_OBJ_X_SPEED_FRAC + y) = 0u;
        R(A_OBJ_X_SPEED + y) = 0u;
        m->ga_slot[m->ga.spawned++] = y;
    }
    m->ga.state = GA_FLOW_DROPS;
    m->ga.state = GA_FLOW_EXIT;                        /* (the heart, out since 7:CA7B) */
}

/* 5:A298 (_mega_buster_collision): the kill harness's hit. */
void mm1l_ga_kill_shot(Mm1lMachine *m)
{
    uint8_t s;
    if (!ga_rm(m) || !(m->ga_kill > 0 || m->kill_boss) || m->ga.state != GA_FLOW_FIGHT ||
        m->ga_kill_count < (m->ga_kill > 0 ? m->ga_kill : 60) || R(Z_BOSS_AI) < 5u || R(Z_BOSS_INVINC) != 0u) { return; }
    for (s = 2u; s < 5u; ++s) {
        if (R(A_OBJ_Y + s) != 0xF8u) { break; }
    }
    if (s == 5u) { return; }
    R(A_BOSS_HP) = 1u;
    R(A_OBJ_X + s) = R(A_OBJ_X + BOSS);
    R(A_OBJ_SCREEN + s) = R(A_OBJ_SCREEN + BOSS);
    R(A_OBJ_Y + s) = R(A_OBJ_Y + BOSS);
}

/* 7:C05A (_stage_clear's start): the heart touched. */
void mm1l_ga_taken(Mm1lMachine *m)
{
    if (m->ga.on && m->ga.state == GA_FLOW_EXIT) { m->ga.state = GA_FLOW_TAKEN; }
}

/* The flow's view, each pass of the stage loop (no RAM written). */
void mm1l_ga_frame(Mm1lMachine *m)
{
    unsigned i;
    if (!m->ga.on) { return; }
    m->ga.px = (uint8_t)(R(A_OBJ_X) - R(Z_SCREEN_X));
    m->ga.py = R(A_OBJ_Y);
    for (i = 0u; i < 2u; ++i) {
        uint8_t y = m->ga_slot[i];
        m->ga.drop_live[i] = (uint8_t)(i < m->ga.spawned && R(A_OBJ_Y + y) != 0xF8u && R(A_OBJ_POINTER + y) == 0xFFu &&
                                       R(A_OBJ_ID + y) == k_ga_item[(m->ga.drops[i] - GA_FLOW_BIG_HEALTH) & 3u]);
        if (m->ga.drop_live[i]) {
            m->ga.drop_x[i] = (uint8_t)(R(A_OBJ_X + y) - R(Z_SCREEN_X));
            m->ga.drop_y[i] = R(A_OBJ_Y + y);
        }
    }
    if (m->ga.state >= GA_FLOW_EXIT) {
        m->ga.exit_x = (uint8_t)(R(A_OBJ_X + 0x1Fu) - R(Z_SCREEN_X));
        m->ga.exit_y = R(A_OBJ_Y + 0x1Fu);
        m->ga.exit_kind = 0u;
    }
    if (m->ga.state >= GA_FLOW_BEATEN && m->ga.state < GA_FLOW_TAKEN && m->ga.seq_frames != 0xFFu &&
        R(Z_STAGE_CLEAR) != 0u) {
        ++m->ga.seq_frames;                            /* the ROM's stage clear */
    }
}

/* ---- the helpers ---------------------------------------------------------------- */

/* 7:C5D5 _constants_div_to_255fraction: $05.$04 / $07 (the ROM subtracts
 * $4F from the low byte where $06 was meant: $06 goes to $11) into
 * $08.$09. */
static void constants_div_to_255fraction(Mm1lMachine *m)
{
    int i;
    R(0x4B) = R(0x05);
    R(0x4C) = R(0x04);
    R(0x4E) = R(0x07);
    R(0x11) = R(0x06);
    R(0x4A) = 0u;
    R(0x4D) = 0u;
    for (i = 0; i < 16; ++i) {
        uint8_t c0 = (uint8_t)(R(0x4D) >> 7), c1 = (uint8_t)(R(0x4C) >> 7), c2 = (uint8_t)(R(0x4B) >> 7), lo;
        unsigned s;
        R(0x4D) = (uint8_t)(R(0x4D) << 1);
        R(0x4C) = (uint8_t)((R(0x4C) << 1) | c0);
        R(0x4B) = (uint8_t)((R(0x4B) << 1) | c1);
        R(0x4A) = (uint8_t)((R(0x4A) << 1) | c2);
        s = (unsigned)R(0x4B) - R(0x4F);
        lo = (uint8_t)s;
        s = (unsigned)R(0x4A) - R(0x4E) - ((s >> 8) & 1u);
        if (!(s >> 8)) {
            R(0x4B) = lo;
            R(0x4A) = (uint8_t)s;
            ++R(0x4D);
        }
    }
    R(0x08) = R(0x4D);
    R(0x09) = R(0x4C);
}

static void div_a(Mm1lMachine *m, uint8_t a)             /* 7:F94C */
{
    R(0x05) = a;
    R(0x04) = 0u;
    constants_div_to_255fraction(m);
}

/* 7:F8C6 _bosses_shoot_object_with_255fraction_speed: slot X aimed by the
 * distances $02 (x) and $03 (y; the carry: the target above) at the speed
 * $01.$00 along the longer. */
void mm1l_shoot_with_255fraction_speed(Mm1lMachine *m, uint8_t x, int c)
{
    unsigned s;
    if (!c) { R(0x03) = (uint8_t)~R(0x03); }
    R(0x0C) = x;
    if (R(0x02) >= R(0x03)) {
        R(A_OBJ_X_SPEED + x) = R(0x01);
        R(0x07) = R(0x01);
        R(A_OBJ_X_SPEED_FRAC + x) = R(0x00);
        R(0x06) = R(0x00);
        div_a(m, R(0x02));
        R(0x07) = R(0x09);
        R(0x06) = R(0x08);
        div_a(m, R(0x03));
        x = R(0x0C);
        R(A_OBJ_Y_SPEED + x) = R(0x09);
        R(A_OBJ_Y_SPEED_FRAC + x) = R(0x08);
    } else {
        R(A_OBJ_Y_SPEED + x) = R(0x01);
        R(0x07) = R(0x01);
        R(A_OBJ_Y_SPEED_FRAC + x) = R(0x00);
        R(0x06) = R(0x00);
        div_a(m, R(0x03));
        R(0x07) = R(0x09);
        R(0x06) = R(0x08);
        div_a(m, R(0x02));
        x = R(0x0C);
        R(A_OBJ_X_SPEED + x) = R(0x09);
        R(A_OBJ_X_SPEED_FRAC + x) = R(0x08);
    }
    if (!c) {
        s = (unsigned)(uint8_t)~R(A_OBJ_Y_SPEED_FRAC + x) + 1u;
        R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)s;
        R(A_OBJ_Y_SPEED + x) = (uint8_t)((uint8_t)~R(A_OBJ_Y_SPEED + x) + (s >> 8));
    }
}

/* 7:EDD5 _compare_megaman_xcoord_with_bosses_xcoord: the x distance; the
 * boss's facing toward Mega Man's side. */
static uint8_t compare_megaman(Mm1lMachine *m)
{
    unsigned s = (unsigned)R(A_OBJ_X) - R(A_OBJ_X + BOSS);
    uint8_t a = (uint8_t)s;
    if (s >> 8) {
        a = (uint8_t)((uint8_t)~a + 1u);
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) & (uint8_t)~F_RIGHT);
    } else {
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) | F_RIGHT);
    }
    return a;
}

/* 7:EDC2 _update_boss_object_flag: $43's facing from the boss's. */
static void update_boss_object_flag(Mm1lMachine *m)
{
    R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) & (uint8_t)~F_RIGHT);
    (void)compare_megaman(m);
    R(Z_BOSS_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG + BOSS) & F_RIGHT) | R(Z_BOSS_OBJ_FLAG));
}

/* 7:EDFB _update_bosses_xcoord_speed_without_compare: the boss moved by
 * $43's way, fallen; returns $2B (landed). */
static uint8_t update_bosses_xcoord_speed_wc(Mm1lMachine *m)
{
    R(Z_OBJ_RAM_INDEX) = BOSS;
    if (R(Z_BOSS_OBJ_FLAG) & F_RIGHT) {
        mm1l_bosses_rightward(m, BOSS);
    } else {
        mm1l_bosses_leftward(m, BOSS);
    }
    mm1l_objects_screen_moving_done(m);
    (void)mm1l_objects_vertical_moving(m);
    return R(Z_TSA_PTRS + 1u);
}

/* 7:EDF8 _update_bosses_xcoord_speed: turned to Mega Man first. */
static uint8_t update_bosses_xcoord_speed(Mm1lMachine *m)
{
    (void)compare_megaman(m);
    return update_bosses_xcoord_speed_wc(m);
}

/* 7:EE27 _bosses_shoot_object_common: slot X the boss's shot at 7:EE98's
 * entry Y ($0D: its number). */
static void bosses_shoot_object_common(Mm1lMachine *m, uint8_t s, uint8_t y)
{
    uint8_t right;
    unsigned v;
    R(A_OBJ_FROZEN + s) = 0u;
    R(A_OBJ_Y_FRAC + s) = 0u;
    R(A_OBJ_X_FRAC + s) = 0u;
    R(A_OBJ_TIMER + s) = 0u;
    R(A_OBJ_POINTER + s) = RD(0xEE98u + y);
    right = (uint8_t)(R(A_OBJ_FLAG + BOSS) & F_RIGHT);
    R(A_OBJ_FLAG + s) = (uint8_t)(right | RD(0xEE99u + y));
    R(A_OBJ_FRAMESET + s) = RD(0xEE9Au + y);
    R(A_OBJ_Y_SPEED_FRAC + s) = RD(0xEE9Bu + y);
    R(A_OBJ_Y_SPEED + s) = RD(0xEE9Cu + y);
    R(A_OBJ_Y + s) = (uint8_t)(R(A_OBJ_Y + BOSS) + RD(0xEE9Du + y));
    if (right) {
        v = (unsigned)R(A_OBJ_X + BOSS) + RD(0xEE9Eu + y);
        R(A_OBJ_X + s) = (uint8_t)v;
        R(A_OBJ_SCREEN + s) = (uint8_t)(R(A_OBJ_SCREEN + BOSS) + (v >> 8));
    } else {
        v = (unsigned)R(A_OBJ_X + BOSS) - RD(0xEE9Eu + y);
        R(A_OBJ_X + s) = (uint8_t)v;
        R(A_OBJ_SCREEN + s) = (uint8_t)(R(A_OBJ_SCREEN + BOSS) - ((v >> 8) & 1u));
    }
    mm1l_write_special_xspeed(m, s);
    if (R(0x0D) == 3u) { R(A_OBJ_SCREEN + s) = R(A_OBJ_SCREEN + BOSS); }
}

/* 7:EE17 _bosses_shoot_object: the boss's shot A (7:EE98's 7-byte
 * entries) in a free slot from $10: 0 and *x, or 1 (none free). */
static int bosses_shoot_object(Mm1lMachine *m, uint8_t a, uint8_t *x)
{
    uint8_t y, s;
    R(0x0D) = a;
    y = (uint8_t)((uint8_t)(a << 3) - a);
    s = 0x10u;
    if (mm1l_check_object(m, &s)) { *x = s; return 1; }
    bosses_shoot_object_common(m, s, y);
    *x = s;
    return 0;
}

/* 7:EF16 _bosses_knock_back: the boss's hurt pose A, thrown back once;
 * his AI restarted (Cut Man's at $0E). */
static void bosses_knock_back(Mm1lMachine *m, uint8_t a)
{
    if (a != R(A_OBJ_POINTER + BOSS)) {
        R(A_OBJ_POINTER + BOSS) = a;
        update_boss_object_flag(m);                    /* @init */
        R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) ^ F_RIGHT);
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0x40u;
        R(A_OBJ_Y_SPEED + BOSS) = 1u;
        R(A_OBJ_X_SPEED + BOSS) = 1u;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x20u;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        if (R(Z_CURRENT_BOSS) == 0u) {
            R(Z_BOSS_AI) = 0x0Eu;
        } else {
            R(A_OBJ_TIMER + BOSS) = 0u;
            R(Z_BOSS_AI) = 5u;
        }
    }
    (void)update_bosses_xcoord_speed(m);
}

/* 7:F39B _boss_hp_filled: a unit every other frame (the refill's sound
 * every 8), the sounds off at 28. */
static void boss_hp_filled(Mm1lMachine *m)
{
    if (R(Z_NMI_FRAME) & 1u) { return; }
    if (R(A_BOSS_HP) == 0x1Cu) {
        mm1l_track_queue(m, 0xFEu);
        return;
    }
    ++R(A_BOSS_HP);
    if ((R(Z_NMI_FRAME) & 7u) == 0u) { mm1l_track_queue(m, 0x18u); }
}

/* ---- Cut Man (7:DC8B) ------------------------------------------------------------ */

static void cut_init_jump(Mm1lMachine *m)                /* @init_jump_parameter */
{
    R(A_OBJ_POINTER + BOSS) = 0x43u;
    R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
    R(A_OBJ_X_SPEED + BOSS) = 0u;
    R(A_OBJ_TIMER + BOSS) = 0u;
    ++R(Z_BOSS_AI);
}

static void cut_compare(Mm1lMachine *m)                  /* @compare_megaman_xcoord */
{
    uint8_t x = 6u;
    if (compare_megaman(m) < 0x40u) {
        x = 7u;
        if (R(A_OBJ_Y + BOSS) != R(A_OBJ_Y) && R(A_OBJ_POINTER) != 9u) { x = 0x18u; }
    }
    R(Z_BOSS_AI) = x;
}

/* @shoot: the Rolling Cutter thrown at Mega Man (2.$60 a frame). */
static void cut_shoot(Mm1lMachine *m)
{
    uint8_t x;
    unsigned s;
    if (bosses_shoot_object(m, 6u, &x)) { return; }
    R(0x02) = compare_megaman(m);
    R(0x01) = 2u;
    R(0x00) = 0x60u;
    s = (unsigned)(uint8_t)(R(A_OBJ_Y + BOSS) - 0x0Au) - R(A_OBJ_Y);
    R(0x03) = (uint8_t)s;
    mm1l_shoot_with_255fraction_speed(m, x, !(s >> 8));
    ++R(Z_BOSS_MOVE_TIMER);
    mm1l_track_queue(m, 0x25u);                        /* track_rolling_cutter */
}

static uint8_t update_and_random(Mm1lMachine *m)
{
    (void)update_bosses_xcoord_speed(m);
    return mm1l_random_integer(m, 3u);
}

static void cutman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint16_t h;
    uint8_t a, x;
    if (R(Z_BOSS_INVINC) != 0u && R(Z_BOSS_INVINC) >= 0x1Fu) { y = 0x28u; }
    h = RD16(0xDFC0u + y);
    if (R(Z_BOSS_MOVE_TIMER) != 0u) {                  /* his cutter out: its flight */
        unsigned s;
        R(A_OBJ_TIMER + BOSS) = 0x12u;
        x = 4u;
        (void)mm1l_check_object_type(m, 0x45u, &x);
        if (R(Z_BOSS_MOVE_TIMER) == 2u) {              /* @rolling_cutter_is_back: home to him */
            if ((R(Z_NMI_FRAME) & 3u) == 0u) {
                int c;
                R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & (uint8_t)~F_RIGHT);
                s = (unsigned)R(A_OBJ_X + BOSS) - R(A_OBJ_X + x);
                if (s >> 8) {
                    R(0x02) = (uint8_t)((uint8_t)~(uint8_t)s + 1u);
                } else {
                    R(0x02) = (uint8_t)s;
                    R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_RIGHT);
                }
                s = (unsigned)R(Z_BOSS_COORD_SPEED_FRAC) + 4u;
                R(Z_BOSS_COORD_SPEED_FRAC) = (uint8_t)s;
                R(0x00) = (uint8_t)s;
                R(Z_BOSS_COORD_SPEED) = (uint8_t)(R(Z_BOSS_COORD_SPEED) + (s >> 8));
                R(0x01) = R(Z_BOSS_COORD_SPEED);
                s = (unsigned)R(A_OBJ_Y + x) - R(A_OBJ_Y + BOSS);
                R(0x03) = (uint8_t)s;
                c = !(s >> 8);
                mm1l_shoot_with_255fraction_speed(m, x, c);
                if (R(0x03) < 8u && R(0x02) < 8u) {    /* caught */
                    R(A_OBJ_Y + x) = 0xF8u;
                    R(Z_BOSS_MOVE_TIMER) = 0u;
                    R(A_OBJ_TIMER + BOSS) = 0u;
                }
            }
        } else {
            a = R(A_OBJ_Y + x);
            if (a < 0x18u || a >= 0xD8u || R(A_OBJ_X + x) < 0x18u || R(A_OBJ_X + x) >= 0xE8u) {
                ++R(Z_BOSS_MOVE_TIMER);                /* @out_of_bound: back */
                R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) ^ F_RIGHT);
                R(A_OBJ_Y_SPEED + x) = (uint8_t)~R(A_OBJ_Y_SPEED + x);
                R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)((uint8_t)~R(A_OBJ_Y_SPEED_FRAC + x) + 1u);
                R(Z_BOSS_COORD_SPEED_FRAC) = 0x60u;
                R(Z_BOSS_COORD_SPEED) = 2u;
            }
        }
    }
    R(0x05) = (uint8_t)(h >> 8);                       /* @to_jumptable */
    R(0x04) = (uint8_t)(h & 0xFFu);
    if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    switch (h) {
    case 0xDD64u: cut_compare(m); break;
    case 0xDD82u:                                      /* @run: at him */
        update_boss_object_flag(m);
        if (R(A_OBJ_POINTER + BOSS) != 0x3Fu) {
            R(A_OBJ_POINTER + BOSS) = 0x3Fu;
            R(A_OBJ_FRAMESET + BOSS) = 0u;
            R(A_OBJ_TIMER + BOSS) = 0u;
            R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x20u;
            R(A_OBJ_X_SPEED + BOSS) = 1u;
            if (R(Z_BOSS_MOVE_TIMER) != 0u) { R(A_OBJ_TIMER + BOSS) = 0x11u; }
        }
        (void)update_bosses_xcoord_speed(m);
        if (R(Z_TSA_PTRS) == 0u) { cut_compare(m); break; }
        R(Z_BOSS_AI) = 7u;
        break;
    case 0xDDB9u: {                                    /* @random_ai: a jump of three */
        uint8_t r;
        update_boss_object_flag(m);
        R(A_OBJ_POINTER + BOSS) = 0x41u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { R(A_OBJ_TIMER + BOSS) = 0x1Fu; }
        r = mm1l_random_integer(m, 6u);
        y = (r & 1u) ? 2u : ((r & 2u) ? 0u : 1u);
        R(Z_BOSS_AI) = RD(0xDFEAu + y);
        R(A_OBJ_Y_SPEED + BOSS) = 6u;
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0x40u;
        a = (uint8_t)(compare_megaman(m) + RD(0xDFEDu + y));
        if (a & 0x80u) { a = (uint8_t)((uint8_t)~a + 1u); }
        mm1l_div_to_constants(m, 0x32u, a, 0u);
        R(A_OBJ_X_SPEED_FRAC + BOSS) = R(0x04);
        R(A_OBJ_X_SPEED + BOSS) = R(0x05);
        break;
    }
    case 0xDE11u:                                      /* @stand_jump */
        a = update_and_random(m);
        x = 0x0Eu;
        if ((a & 1u) == 0u && R(Z_BOSS_MOVE_TIMER) == 0u) {
            x = 0x10u;
            R(Z_BOSS_MOVE_STAGE) = 8u;
        }
        R(Z_BOSS_AI) = x;
        break;
    case 0xDE27u:                                      /* @near_jump */
        a = update_and_random(m);
        ++R(Z_BOSS_AI);
        if ((a & 1u) == 0u && R(Z_BOSS_MOVE_TIMER) == 0u) {
            R(Z_BOSS_AI) = 0x12u;
            R(Z_BOSS_MOVE_STAGE) = 0x12u;
        }
        break;
    case 0xDE3Du:                                      /* @near_jump_collision */
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        ++R(Z_BOSS_AI);
        if (compare_megaman(m) >= 0x0Eu) {
            R(Z_BOSS_AI) = 5u;
            break;
        }
        if ((mm1l_random_integer(m, 3u) & 1u) && R(Z_BOSS_MOVE_TIMER) == 0u) {
            R(Z_BOSS_AI) = 0x14u;
            R(Z_BOSS_MOVE_STAGE) = 0x12u;
        }
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0xE0u;
        R(A_OBJ_Y_SPEED + BOSS) = 4u;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0xC0u;
        R(A_OBJ_X_SPEED + BOSS) = 0u;
        break;
    case 0xDE99u:                                      /* @low_jump */
        if (update_bosses_xcoord_speed(m) != 0u) { R(Z_BOSS_AI) = 5u; }
        break;
    case 0xDE7Au:                                      /* @far_jump */
        a = update_and_random(m);
        x = 0x0Du;
        if ((a & 1u) == 0u && R(Z_BOSS_MOVE_TIMER) == 0u) {
            x = 0x16u;
            R(Z_BOSS_MOVE_STAGE) = 0x15u;
        }
        R(Z_BOSS_AI) = x;
        break;
    case 0xDEA3u:                                      /* @far_jump_collision */
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        if (R(Z_RANDOM) & 1u) {
            R(Z_BOSS_AI) = 5u;
        } else {
            ++R(Z_BOSS_AI);
        }
        break;
    case 0xDEB1u:                                      /* @stand_jump_collision */
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        if (R(Z_BOSS_MOVE_TIMER) != 0u) {
            R(Z_BOSS_AI) = 5u;
            break;
        }
        if (R(A_OBJ_Y + BOSS) == R(A_OBJ_Y) || R(A_OBJ_POINTER) == 9u) {
            cut_init_jump(m);
            break;
        }
        R(Z_BOSS_AI) = 0x18u;
        break;
    case 0xDEE1u:                                      /* @stand_shoot */
        (void)update_bosses_xcoord_speed(m);
        a = R(A_OBJ_FRAMESET + BOSS);
        if (a == 0u) {
            R(Z_BOSS_AI) = 5u;
            break;
        }
        if (a == 0x10u) { cut_shoot(m); }
        break;
    case 0xDEF8u:                                      /* @ready_to_shoot_on_jump */
        (void)update_bosses_xcoord_speed(m);
        if (--R(Z_BOSS_MOVE_STAGE) == 0u) {
            R(A_OBJ_POINTER + BOSS) = 0x43u;
            R(A_OBJ_FRAMESET + BOSS) = 0u;
            R(A_OBJ_TIMER + BOSS) = 0u;
            ++R(Z_BOSS_AI);
        }
        break;
    case 0xDF0Fu:                                      /* @shoot_on_jump */
        a = R(A_OBJ_FRAMESET + BOSS);
        if (a == 0u) {
            R(A_OBJ_POINTER + BOSS) = 0x41u;
        } else if (a == 0x10u) {
            cut_shoot(m);
        }
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        if (R(A_OBJ_Y + BOSS) != R(A_OBJ_Y) && R(A_OBJ_POINTER) != 9u) {
            R(Z_BOSS_AI) = 0x18u;
            break;
        }
        R(Z_BOSS_AI) = RD(0xDF47u + ((R(Z_BOSS_AI) & 7u) >> 1));
        break;
    case 0xDF4Bu:                                      /* @not_same_xcoord: waits, crouched */
        if (R(A_OBJ_POINTER + BOSS) != 0x46u) {
            R(A_OBJ_POINTER + BOSS) = 0x46u;
            R(Z_BOSS_MOVE_STAGE) = 0x3Fu;
            R(A_OBJ_FRAMESET + BOSS) = 0u;
            R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
            R(A_OBJ_X_SPEED + BOSS) = 0u;
            mm1l_track_queue(m, 0x26u);                /* track_cutman_move */
        }
        (void)update_bosses_xcoord_speed(m);
        if (R(A_OBJ_Y + BOSS) != R(A_OBJ_Y) || R(A_OBJ_POINTER) == 9u) {
            if (R(Z_BOSS_MOVE_STAGE) != 0u && --R(Z_BOSS_MOVE_STAGE) != 0u) { break; }
        }
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        R(Z_BOSS_AI) = 0x0Eu;
        cut_init_jump(m);
        break;
    case 0xDFBAu:                                      /* @knock_back */
        bosses_knock_back(m, 0x57u);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, h));
        break;
    }
}

/* the boss's jump table's word into $04/$05 (their JMP ($04)) */
static uint16_t boss_jump(Mm1lMachine *m, uint16_t table, uint8_t y)
{
    uint16_t h = RD16(table + y);
    R(0x04) = (uint8_t)(h & 0xFFu);
    R(0x05) = (uint8_t)(h >> 8);
    return h;
}

/* 7:E4D3 _bosses_shoot_object_collide_megaman_common: the next of his
 * four places ($43's low bits), his AI from the start. */
static void bosses_next_place(Mm1lMachine *m)
{
    ++R(Z_BOSS_OBJ_FLAG);
    if ((R(Z_BOSS_OBJ_FLAG) & 0x0Fu) == 4u) { R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) & 0xF0u); }
}

/* ---- Bomb Man (7:DFF0) ------------------------------------------------------------ */

static void bomb_set(Mm1lMachine *m, uint8_t x)          /* @even */
{
    R(Z_BOSS_AI) = RD(0xE03Bu + x);
    R(A_OBJ_POINTER + BOSS) = RD(0xE03Eu + x);
    R(A_OBJ_X_SPEED_FRAC + BOSS) = RD(0xE041u + x);
    R(A_OBJ_X_SPEED + BOSS) = RD(0xE044u + x);
    R(A_OBJ_Y_SPEED_FRAC + BOSS) = RD(0xE047u + x);
    R(A_OBJ_Y_SPEED + BOSS) = RD(0xE04Au + x);
}

/* @calc_xcoord_distance: within $30 of Mega Man, his AI from the start
 * (1: the routine left). */
static int bomb_distance(Mm1lMachine *m, uint8_t *d)
{
    *d = compare_megaman(m);
    if (*d >= 0x30u) { return 0; }
    R(Z_BOSS_AI) = 5u;
    return 1;
}

static void bomb_done(Mm1lMachine *m)                    /* @done: a rest */
{
    --R(Z_BOSS_AI);
    R(A_OBJ_POINTER + BOSS) = 0x2Bu;
    R(A_OBJ_FRAMESET + BOSS) = 0u;
    R(A_OBJ_TIMER + BOSS) = 0x1Fu;
}

static void bombman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint8_t d, x;
    if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    switch (boss_jump(m, 0xE0EDu, y)) {
    case 0xE003u:                                      /* @compare_megaman_xcoord: a jump */
        update_boss_object_flag(m);
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        bomb_set(m, (uint8_t)(R(Z_RANDOM) & 1u));
        break;
    case 0xE04Du:                                      /* @jump_backward */
        --R(Z_BOSS_AI);
        update_boss_object_flag(m);
        R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) ^ F_RIGHT);
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        bomb_set(m, 2u);
        break;
    case 0xE065u:                                      /* @shoot_then_stand */
        if (bomb_distance(m, &d)) { break; }
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        bomb_done(m);
        break;
    case 0xE06Fu:                                      /* @shoot_then_jump */
        if (R(Z_BOSS_MOVE_TIMER) == 0u) { --R(Z_BOSS_AI); }
        break;
    case 0xE076u:                                      /* @shoot: a Hyper Bomb at him */
        if (bomb_distance(m, &d)) { break; }
        if (R(A_OBJ_TIMER + BOSS) != 0u) { break; }
        --R(Z_BOSS_AI);
        mm1l_div_to_constants(m, 0x33u, d >= 0x18u ? (uint8_t)(d - 0x18u) : d, 0u);
        if (bosses_shoot_object(m, 0u, &x)) { break; }
        R(A_OBJ_X_SPEED_FRAC + x) = R(0x04);
        R(A_OBJ_X_SPEED + x) = R(0x05);
        ++R(Z_BOSS_MOVE_TIMER);
        break;
    case 0xE0A2u: {                                    /* @run_random_ai */
        uint8_t r;
        if (bomb_distance(m, &d)) { break; }
        r = mm1l_random_integer(m, 6u);
        if (!(r & 1u)) {
            R(Z_BOSS_AI) = (uint8_t)(R(Z_BOSS_AI) - 2u);
            if (r & 2u) { R(Z_BOSS_AI) = (uint8_t)(R(Z_BOSS_AI) - 2u); }
        }
        bomb_done(m);
        break;
    }
    case 0xE0CAu:                                      /* @jump_forward: landed, a stop */
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        R(A_OBJ_POINTER + BOSS) = 0x1Du;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
        R(A_OBJ_X_SPEED + BOSS) = 0u;
        --R(Z_BOSS_AI);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* ---- Ice Man (7:E111) ------------------------------------------------------------- */

static uint8_t ice_div(Mm1lMachine *m)                   /* $3F / 3 into $05 */
{
    mm1l_div_to_constants(m, 3u, R(Z_BOSS_MOVE_TIMER), 0u);
    return R(0x05);
}

static void iceman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint8_t a, x, keep;
    if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    switch (boss_jump(m, 0xE2A2u, y)) {
    case 0xE124u:                                      /* @generate_fake_xcoord */
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        R(A_OBJ_POINTER + BOSS) = 0x3Bu;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x20u;
        R(A_OBJ_X_SPEED + BOSS) = 1u;
        keep = R(A_OBJ_X);
        R(A_OBJ_X) = RD(0xE2C8u + (R(Z_BOSS_OBJ_FLAG) & 0x0Fu));
        update_boss_object_flag(m);
        R(A_OBJ_X) = keep;
        ++R(Z_BOSS_AI);
        break;
    case 0xE154u:                                      /* @run_to_fake_xcoord */
        keep = R(A_OBJ_X);
        R(A_OBJ_X) = RD(0xE2C8u + (R(Z_BOSS_OBJ_FLAG) & 0x0Fu));
        a = compare_megaman(m);
        R(A_OBJ_X) = keep;
        if (a >= 2u) { (void)update_bosses_xcoord_speed_wc(m); break; }
        ++R(A_OBJ_POINTER + BOSS);
        R(A_OBJ_TIMER + BOSS) = 0x1Fu;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x10u;
        R(A_OBJ_X_SPEED + BOSS) = 0u;
        ++R(Z_BOSS_AI);
        break;
    case 0xE18Du:                                      /* @backward */
        if (R(A_OBJ_TIMER + BOSS) != 0u) { (void)update_bosses_xcoord_speed_wc(m); break; }
        ++R(Z_BOSS_AI);
        break;
    case 0xE199u:                                      /* @jump */
        (void)compare_megaman(m);
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
        R(A_OBJ_X_SPEED + BOSS) = 0u;
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0xDFu;
        R(A_OBJ_Y_SPEED + BOSS) = 4u;
        ++R(Z_BOSS_AI);
        break;
    case 0xE1B1u:                                      /* @down_shoot: a stop at each height */
        (void)update_bosses_xcoord_speed(m);
        if (!(R(A_OBJ_Y_SPEED + BOSS) & 0x80u)) { break; }
        if (R(A_OBJ_Y + BOSS) < RD(0xE1EBu + ((R(Z_BOSS_AI) & 7u) >> 1))) { break; }
        x = (uint8_t)(ice_div(m) << 1);
        R(A_OBJ_Y_SPEED + BOSS) = RD(0xE2DCu + x);
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = RD(0xE2DDu + x);
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) & (uint8_t)~F_TEMPORARY);
        ++R(Z_BOSS_AI);
        break;
    case 0xE1EEu:                                      /* @set_second_shoot_delay */
        ++R(Z_BOSS_AI);
        R(Z_BOSS_MOVE_STAGE) = RD(0xE2D8u + ice_div(m));
        break;
    case 0xE201u:                                      /* @shoot: an Ice Slasher */
        (void)compare_megaman(m);
        if (!bosses_shoot_object(m, 5u, &x)) {
            R(0x0D) = x;
            a = (uint8_t)(ice_div(m) << 1);
            x = R(0x0D);
            R(A_OBJ_X_SPEED + x) = RD(0xE2CCu + a);
            R(A_OBJ_X_SPEED_FRAC + x) = RD(0xE2CDu + a);
            R(A_OBJ_TIMER + BOSS) = 0x26u;
            mm1l_track_queue(m, 0x2Au);                /* track_ice_slasher */
        }
        ++R(Z_BOSS_AI);
        break;
    case 0xE235u:                                      /* @prepare_second_shoot */
        update_boss_object_flag(m);
        if (--R(Z_BOSS_MOVE_STAGE) != 0u) { break; }
        R(A_OBJ_Y_SPEED + BOSS) = (uint8_t)~R(A_OBJ_Y_SPEED + BOSS);
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = (uint8_t)((uint8_t)~R(A_OBJ_Y_SPEED_FRAC + BOSS) + 1u);
        ++R(Z_BOSS_AI);
        break;
    case 0xE252u:                                      /* @up_shoot */
        (void)update_bosses_xcoord_speed(m);
        if (R(A_OBJ_Y + BOSS) < RD(0xE267u + ((R(Z_BOSS_AI) & 7u) >> 2))) { ++R(Z_BOSS_AI); }
        break;
    case 0xE269u:                                      /* @shoot_done */
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) | F_TEMPORARY);
        R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0xC0u;
        R(A_OBJ_Y_SPEED + BOSS) = 2u;
        ++R(Z_BOSS_AI);
        break;
    case 0xE27Eu:                                      /* @check_collision: landed, faster */
        (void)update_bosses_xcoord_speed(m);
        if (R(Z_TSA_PTRS + 1u) == 0u) { break; }
        R(Z_BOSS_AI) = 5u;
        if (R(Z_BOSS_MOVE_TIMER) != 9u) { ++R(Z_BOSS_MOVE_TIMER); }
        bosses_next_place(m);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* ---- Fire Man (7:E2E4) ------------------------------------------------------------ */

static void fire_reset(Mm1lMachine *m, uint8_t d)        /* out of $5F-$60: from the start */
{
    if (d >= 0x61u || d < 0x5Fu) { R(Z_BOSS_AI) = 5u; }
}

static void fireman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint8_t keep_x, keep_flag, x, d;
    uint16_t h;
    if (R(Z_BOSS_INVINC) == 0x10u) {                   /* hit: a shot back at once */
        y = 4u;
        R(Z_BOSS_AI) = 7u;
    }
    h = RD16(0xE41Cu + y);
    keep_x = R(A_OBJ_X + BOSS);
    keep_flag = R(A_OBJ_FLAG + BOSS);
    x = 0x10u;
    for (;;) {                                         /* Mega Man's Fire Storm near: his shield */
        if (mm1l_check_object_type(m, 0x37u, &x)) { break; }
        R(0x05) = x;
        R(A_OBJ_X + BOSS) = R(A_OBJ_X + x);
        if (compare_megaman(m) < 8u) {
            uint8_t s = 0x10u;
            if (!mm1l_check_object_type(m, 0x38u, &s)) {
                R(0x0D) = 4u;
                bosses_shoot_object_common(m, s, 0x1Cu);
            } else {
                (void)bosses_shoot_object(m, 4u, &s);
            }
            break;
        }
        x = (uint8_t)(R(0x05) + 1u);
    }
    R(A_OBJ_FLAG + BOSS) = keep_flag;
    R(A_OBJ_X + BOSS) = keep_x;
    R(0x05) = (uint8_t)(h >> 8);
    R(0x04) = (uint8_t)(h & 0xFFu);
    if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    switch (h) {
    case 0xE351u:                                      /* @run_to_megaman: to $60 off */
        d = compare_megaman(m);
        if (d < 0x61u) {
            if (d >= 0x5Fu) { R(Z_BOSS_AI) = 7u; break; }
            R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) ^ F_RIGHT);   /* @escape */
        }
        R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(A_OBJ_FLAG + BOSS) & F_RIGHT);
        if (R(A_OBJ_POINTER + BOSS) != 0x34u) {
            R(A_OBJ_POINTER + BOSS) = 0x34u;
            R(A_OBJ_FRAMESET + BOSS) = 0u;
            R(A_OBJ_TIMER + BOSS) = 0u;
            R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x20u;
            R(A_OBJ_X_SPEED + BOSS) = 1u;
        }
        (void)update_bosses_xcoord_speed_wc(m);
        if (R(Z_TSA_PTRS) == 0u) { break; }
        update_boss_object_flag(m);
        ++R(Z_BOSS_AI);
        break;
    case 0xE399u:                                      /* @run_but_hit_not_background */
        keep_flag = R(A_OBJ_FLAG + BOSS);
        if (compare_megaman(m) >= 0x61u) { --R(Z_BOSS_AI); break; }
        R(A_OBJ_FLAG + BOSS) = keep_flag;
        (void)update_bosses_xcoord_speed_wc(m);
        if (R(Z_TSA_PTRS) == 0u) { break; }
        update_boss_object_flag(m);
        --R(Z_BOSS_AI);
        break;
    case 0xE3BAu:                                      /* @prepare_shoot_with_pose */
        R(A_OBJ_POINTER + BOSS) = 0x35u;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        /* fall through */
    case 0xE3C7u:                                      /* @prepare_shoot: a Fire Storm */
        (void)compare_megaman(m);
        if (bosses_shoot_object(m, 1u, &x)) { break; }
        R(Z_BOSS_MOVE_TIMER) = 0x3Fu;
        x = 0x10u;
        if (!mm1l_check_object_type(m, 0x38u, &x)) { R(A_OBJ_Y + x) = 0xF8u; }
        ++R(Z_BOSS_AI);
        break;
    case 0xE3E6u:                                      /* @shoot */
        if (R(Z_BOSS_MOVE_TIMER) < 0x30u) {
            d = compare_megaman(m);
            if (d >= 0x61u || d < 0x5Fu) { R(Z_BOSS_AI) = 5u; break; }
        }
        if (--R(Z_BOSS_MOVE_TIMER) == 0u) { ++R(Z_BOSS_AI); }
        break;
    case 0xE403u:                                      /* @idle */
        d = compare_megaman(m);
        if (--R(Z_BOSS_MOVE_TIMER) == 0u) { R(A_OBJ_POINTER + BOSS) = 0x33u; }
        fire_reset(m, d);
        if (d < 0x61u && d >= 0x5Fu && R(Z_JOY1) != 0u) { R(Z_BOSS_AI) = 5u; }
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, h));
        break;
    }
}

/* ---- Elec Man (7:E434) ------------------------------------------------------------ */

/* 7:EBED _enemies_shoot_thunder_beam: the beam's five pieces (shots 7-11;
 * the Copy Robot's two more): carry (1) when out of slots. */
static int shoot_thunder_beam(Mm1lMachine *m)
{
    uint8_t x;
    R(0x0C) = 7u;
    do {
        if (bosses_shoot_object(m, R(0x0C), &x)) { return 1; }
        R(A_OBJ_X_SPEED_FRAC + x) = 0x50u;
        R(A_OBJ_X_SPEED + x) = 1u;
        ++R(Z_BOSS_MOVE_TIMER);
    } while (++R(0x0C) != 0x0Cu);
    if (R(Z_CURRENT_BOSS) != 7u) { return 0; }
    R(0x0C) = 0x0Eu;
    do {
        if (bosses_shoot_object(m, R(0x0C), &x)) { return 1; }
        R(A_OBJ_X_SPEED_FRAC + x) = 0u;
        R(A_OBJ_X_SPEED + x) = 0u;
    } while (++R(0x0C) != 0x10u);
    return 0;
}

/* 7:E4A4 _bosses_delay_common: a pose (pointer $49) 31 frames. */
static uint8_t bosses_delay(Mm1lMachine *m, uint8_t a)
{
    R(A_OBJ_FRAMESET + BOSS) = a;
    R(A_OBJ_POINTER + BOSS) = 0x49u;
    R(A_OBJ_TIMER + BOSS) = 0x1Fu;
    ++R(Z_BOSS_AI);
    return update_bosses_xcoord_speed(m);
}

/* 7:E453 _bosses_run_to_fake_xcoord_animation_common: pose A, running to
 * his next place (7:E550 by $43's low bits); a wall or B: a jump. */
static void run_to_fake(Mm1lMachine *m, uint8_t a)
{
    uint8_t keep;
    if (R(A_OBJ_POINTER + BOSS) != a) {
        R(A_OBJ_POINTER + BOSS) = a;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
        R(A_OBJ_X_SPEED + BOSS) = 2u;
    }
    keep = R(A_OBJ_X);
    R(A_OBJ_X) = RD(0xE550u + (R(Z_BOSS_OBJ_FLAG) & 0x0Fu));
    if (compare_megaman(m) < 3u) { ++R(Z_BOSS_AI); }
    update_boss_object_flag(m);
    R(A_OBJ_X) = keep;
    (void)update_bosses_xcoord_speed_wc(m);
    if (R(Z_TSA_PTRS) != 0u || (R(Z_JOY1_BITS) & 0x02u)) { R(Z_BOSS_AI) = 9u; }
}

/* 7:E4EA _bosses_random_jump_common: pose A, a jump (a turn by chance). */
static void random_jump(Mm1lMachine *m, uint8_t a)
{
    R(A_OBJ_POINTER + BOSS) = a;
    R(A_OBJ_FRAMESET + BOSS) = 0u;
    R(A_OBJ_TIMER + BOSS) = 0u;
    R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0u;
    R(A_OBJ_X_SPEED_FRAC + BOSS) = 0xE0u;
    R(A_OBJ_X_SPEED + BOSS) = 1u;
    R(A_OBJ_Y_SPEED + BOSS) = 4u;
    update_boss_object_flag(m);
    if ((R(Z_RANDOM) & 3u) == 0u) { R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) ^ F_RIGHT); }
    ++R(Z_BOSS_AI);
}

/* 7:E519 _bosses_floating_common */
static void floating(Mm1lMachine *m)
{
    if (update_bosses_xcoord_speed(m) != 0u) { R(Z_BOSS_AI) = 5u; return; }
    if (R(Z_JOY1_BITS) & 0x02u) { ++R(Z_BOSS_AI); }
}

/* 7:E4B7 _elecman_boss_ai_prepare_shoot */
static int shoot_thunder_beam(Mm1lMachine *m);

static uint8_t elec_prepare_shoot(Mm1lMachine *m)
{
    if (R(A_OBJ_TIMER + BOSS) == 0u && !shoot_thunder_beam(m)) {
        ++R(Z_BOSS_AI);
        mm1l_track_queue(m, 0x1Eu);                    /* track_thunder_beam */
    }
    return update_bosses_xcoord_speed(m);
}

static void boss_stop_x(Mm1lMachine *m)
{
    R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
    R(A_OBJ_X_SPEED + BOSS) = 0u;
}

/* 7:E434 _elecman_boss_ai: by 7:E55A's table. */
static void elecman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    if (R(Z_BOSS_INVINC) != 0u && R(Z_BOSS_INVINC) >= 0x1Fu) {
        y = 0x12u;
        if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    }
    switch (boss_jump(m, 0xE55Au, y)) {
    case 0xE451u:                                      /* _run_to_fake_xcoord: to his next place */
        run_to_fake(m, 0x48u);
        break;
    case 0xE49Cu:                                      /* _bosses_stop_running_common */
        boss_stop_x(m);
        (void)bosses_delay(m, 0u);
        break;
    case 0xE4B7u:
        (void)elec_prepare_shoot(m);
        break;
    case 0xE4CCu:                                      /* _elecman_boss_ai_shoot */
        (void)update_bosses_xcoord_speed(m);
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        bosses_next_place(m);
        R(Z_BOSS_AI) = 5u;
        break;
    case 0xE4E8u: random_jump(m, 0x4Bu); break;       /* _elecman_boss_ai_random_jump */
    case 0xE519u: floating(m); break;                  /* _bosses_floating_common */
    case 0xE52Cu:                                      /* _elecman_boss_ai_delay_on_jump */
        if (bosses_delay(m, 0u) != 0u) { boss_stop_x(m); }
        break;
    case 0xE53Cu:                                      /* _elecman_boss_ai_prepare_shoot_on_jump */
        if (elec_prepare_shoot(m) != 0u) { boss_stop_x(m); }
        break;
    case 0xE542u:                                      /* _elecman_boss_ai_shoot_on_jump */
        if (R(Z_BOSS_MOVE_TIMER) == 0u) { R(Z_BOSS_AI) = 5u; }
        if (update_bosses_xcoord_speed(m) != 0u) { boss_stop_x(m); }
        break;
    case 0xE554u:                                      /* _elecman_boss_ai_knock_back */
        bosses_knock_back(m, 0x59u);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* ---- the Copy Robot (7:EA79, 7:EF57) ---------------------------------------------- */

/* 7:EB4D _copy_robot_check_megaman_current_weapon: carry (1: may shoot);
 * the Cutter and the Bomb one at a time (X, the ROM's: the boss's number
 * x 2, where 7:DC7D left it). */
static int copy_check_weapon(Mm1lMachine *m)
{
    uint8_t w = R(Z_WEAPON), x = 0x0Eu;
    if (w >= 6u) { return 0; }
    if (w != 1u && w != 3u) { return 1; }
    R(0x0C) = w == 1u ? 0x33u : 0x35u;
    return mm1l_check_enemies(m, &x);
}

/* 7:EB6B _check_megaman_current_weapon_energy: his shot of Mega Man's
 * weapon (7:EC2B by weapon): carry (1: none). */
static int copy_use_weapon(Mm1lMachine *m)
{
    uint8_t w = R(Z_WEAPON), x;
    uint16_t h;
    R(Z_OBJ_RAM_INDEX) = 1u;
    if (R(Z_HP + w) == 0u) { return 1; }
    h = RD16(0xEC2Bu + (uint8_t)(w << 1));
    R(0x04) = (uint8_t)(h & 0xFFu);
    R(0x05) = (uint8_t)(h >> 8);
    switch (w) {
    case 0u:                                           /* 7:EB85 _copy_robot_use_mega_buster */
        if (bosses_shoot_object(m, 0x0Du, &x)) { return 1; }
        R(A_OBJ_X_SPEED_FRAC + x) = 0u;
        R(A_OBJ_X_SPEED + x) = 4u;
        return 0;
    case 1u:                                           /* 7:EB98 _copy_robot_use_rolling_cutter */
        if (mm1l_generate_object(m, 0x33u, &x)) { return 1; }
        mm1l_object_speed_init(m, x, 0x78u);           /* 7:EBA1 _copy_robot_shoot_object_speed_init_common */
        return 0;
    case 2u:                                           /* 7:EBA6 _copy_robot_use_ice_slasher */
        if (mm1l_generate_object(m, 0x34u, &x)) { return 1; }
        mm1l_object_speed_init(m, x, 0x24u);
        return 0;
    case 3u:                                           /* 7:EBB1 _copy_robot_use_hyper_bomb */
        if (mm1l_generate_object(m, 0x35u, &x)) { return 1; }
        R(Z_BOSS_COORD_SPEED) = 3u;
        R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + x) & F_RIGHT) | F_COLLIDE_MAP | F_TEMPORARY);
        R(A_OBJ_TIMER + x) = 0x90u;
        mm1l_object_speed_init(m, x, 0x7Cu);
        return 0;
    case 4u:                                           /* 7:EBD1 _copy_robot_use_fire_storm */
        if (mm1l_generate_object(m, 0x36u, &x)) { return 1; }
        mm1l_object_speed_init(m, x, 0x24u);
        if (mm1l_generate_object(m, 0x37u, &x)) { return 1; }
        R(A_OBJ_TIMER + x) = 0x20u;
        mm1l_object_speed_init(m, x, 8u);
        return 0;
    case 5u:
        return shoot_thunder_beam(m);
    default:                                           /* 7:EBCF _copy_robot_use_done (6, 7) */
        return 1;
    }
}

/* 7:EAB8 _set_object_with_megaman_current_weapon: the throw's pose (the
 * Cutter's, the Bomb's) or the shot's. */
static void copy_set_pose(Mm1lMachine *m)
{
    uint8_t w = R(Z_WEAPON);
    R(A_OBJ_POINTER + BOSS) = (w == 1u || w == 3u) ? 0x6Eu : 0x01u;
    R(A_OBJ_TIMER + BOSS) = 0u;
}

static void copy_collide_not_background(Mm1lMachine *m)  /* 7:EB1B */
{
    boss_stop_x(m);
    copy_set_pose(m);
}

/* 7:EACF _copy_robot_shoot_checking: returns $2B. */
static uint8_t copy_shoot_checking(Mm1lMachine *m)
{
    uint8_t a = copy_use_weapon(m) ? 0u : 8u;
    ++R(Z_BOSS_AI);
    R(Z_BOSS_MOVE_STAGE) = a;
    return update_bosses_xcoord_speed(m);
}

static void copy_robot_boss_ai(Mm1lMachine *m, uint8_t y)
{
    if (R(Z_BOSS_INVINC) != 0u && R(Z_BOSS_INVINC) >= 0x1Fu) {
        y = 0x12u;
        if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    }
    switch (boss_jump(m, 0xEC3Bu, y)) {
    case 0xEA97u:                                      /* _copy_robot_running */
        run_to_fake(m, 6u);
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 0x60u;
        R(A_OBJ_X_SPEED + BOSS) = 1u;
        break;
    case 0xEAA7u:                                      /* _copy_robot_shoot_object */
        if (!copy_check_weapon(m)) { R(Z_BOSS_AI) = 8u; break; }
        boss_stop_x(m);
        (void)bosses_delay(m, 0u);
        copy_set_pose(m);
        break;
    case 0xEACFu: (void)copy_shoot_checking(m); break;
    case 0xEAE2u:                                      /* _copy_robot_shoot_pose */
        (void)update_bosses_xcoord_speed(m);
        if (R(Z_BOSS_MOVE_STAGE) == 0u) {
            bosses_next_place(m);
            R(Z_BOSS_AI) = 5u;
            break;
        }
        --R(Z_BOSS_MOVE_STAGE);
        break;
    case 0xEAF0u: random_jump(m, 9u); break;          /* _copy_robot_jump */
    case 0xEAF5u: floating(m); break;                  /* _copy_robot_floating */
    case 0xEAF8u:                                      /* _copy_robot_floating_shoot */
        if (!copy_check_weapon(m)) { R(Z_BOSS_AI) = 0x0Du; break; }   /* 7:EB27 _copy_robot_cant_shoot */
        if (bosses_delay(m, 0u) != 0u) { copy_collide_not_background(m); break; }
        R(A_OBJ_POINTER + BOSS) = (R(Z_WEAPON) == 1u || R(Z_WEAPON) == 3u) ? 0x6Fu : 0x09u;
        R(A_OBJ_TIMER + BOSS) = 0u;
        break;
    case 0xEB2Cu:                                      /* _copy_robot_collision_check */
        if (copy_shoot_checking(m) != 0u) { copy_collide_not_background(m); }
        break;
    case 0xEB32u:                                      /* _copy_robot_landing_check */
        if (update_bosses_xcoord_speed(m) == 0u) { break; }
        copy_collide_not_background(m);
        if (R(Z_BOSS_MOVE_STAGE) != 0u && --R(Z_BOSS_MOVE_STAGE) != 0u) { break; }
        R(Z_BOSS_AI) = 5u;
        break;
    case 0xEB47u: bosses_knock_back(m, 0x12u); break;  /* _copy_robot_knock_back */
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* 7:F06C (the load's @timer): A frames of the room's palette cycle. */
static void copy_timer(Mm1lMachine *m, uint8_t a)
{
    R(Z_TIMER) = a;
    do {
        R(Z_OBJ_RAM_INDEX) = 0x14u;
        mm1l_enemies_palette_alternate(m, 0x14u);
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
}

static void bosses_ai_run_regular(Mm1lMachine *m);

/* 7:EF57 _load_copy_robot: Mega Man walked to x $50, the two teleport
 * beams down, the Copy Robot made (as the Robot Masters), his energy. */
static void load_copy_robot(Mm1lMachine *m)
{
    uint8_t x;
    int i;
    if (R(A_OBJ_POINTER) != 0u) { return; }
    while (R(Z_PAL_FLAG) != 0u) { mm1l_nmi_wait(m); }
    for (;;) {
        R(A_OBJ_FLAG) = F_RIGHT;
        if (++R(A_OBJ_X) == 0x50u) { break; }
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    }
    mm1l_sprites_timer(m, 0x80u);
    R(Z_OBJ_RAM_INDEX) = 0u;
    R(0x0C) = 1u;
    x = 0x10u;
    do {
        mm1l_generate_object_common(m, 0u, x);
        mm1l_object_speed_init(m, x, 8u);
        R(A_OBJ_FLAG + x) = 0u;
        R(A_OBJ_X + x) = RD(0xEF82u + R(0x0C));
        R(A_OBJ_POINTER + x) = 0x79u;
        R(A_OBJ_Y + x) = 8u;
        ++x;
    } while (!(--R(0x0C) & 0x80u));
    do {
        for (x = 0x10u; x != 0x12u; ++x) { R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + 1u); }
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    } while (R(A_OBJ_Y + 16u) != 0x98u);
    mm1l_sprites_timer(m, 0x30u);
    R(Z_OBJ_RAM_INDEX) = 0u;
    R(0x0C) = 1u;
    x = 0x12u;
    do {
        mm1l_generate_object_common(m, 0u, x);
        R(A_OBJ_POINTER + x) = 0x77u;
        R(A_OBJ_X + x) = RD(0xEF82u + R(0x0C));
        R(A_OBJ_Y + x) = 0xB0u;
        mm1l_object_speed_init(m, x, 8u);
        ++x;
    } while (!(--R(0x0C) & 0x80u));
    R(A_OBJ_TIMER + 20u) = 0u;
    copy_timer(m, 0x80u);
    bosses_ai_run_regular(m);
    copy_timer(m, 0x80u);
    R(A_OBJ_Y + 18u) = 0xF8u;
    R(A_OBJ_Y + 19u) = 0xF8u;
    while (R(A_BOSS_HP) != 0x1Cu) {                    /* 7:F080 _boss_hp_filled_regular */
        boss_hp_filled(m);
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    }
    do {
        for (x = 0x10u; x != 0x12u; ++x) { R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) - 1u); }
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    } while (R(A_OBJ_Y + 16u) != 8u);
    for (x = 2u; x != 0x20u; ++x) { R(A_OBJ_Y + x) = 0xF8u; }
    for (i = 2; i >= 0; --i) { R(A_OBJ_PAL + 13u + (unsigned)i) = RD(0xF069u + (unsigned)i); }
    mm1l_update_object_palette(m);
    mm1l_sprites_timer(m, 0x10u);
    R(Z_JOY1) = 0u;
    R(Z_JOY1_FRAME) = 0u;
    R(Z_BOSS_AI) = 5u;
}

/* ---- Guts Man (7:E56E) ------------------------------------------------------------ */

static void guts_init(Mm1lMachine *m)                    /* @init: a jump */
{
    R(A_OBJ_TIMER + BOSS) = 0x1Fu;
    R(A_OBJ_POINTER + BOSS) = 0x30u;
    R(A_OBJ_X_SPEED_FRAC + BOSS) = 0u;
    R(A_OBJ_X_SPEED + BOSS) = 0u;
    R(A_OBJ_FRAMESET + BOSS) = 0u;
    R(A_OBJ_Y_SPEED_FRAC + BOSS) = 0x30u;
    R(A_OBJ_Y_SPEED + BOSS) = 4u;
    R(Z_BOSS_AI) = 0x19u;
}

static void guts_turn(Mm1lMachine *m)                    /* @turn */
{
    update_boss_object_flag(m);
    guts_init(m);
    R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) ^ F_RIGHT);
    R(Z_BOSS_AI) = 0x13u;
}

/* @stomp: landed, the earthquake (1). */
static int guts_stomp(Mm1lMachine *m)
{
    if (R(A_OBJ_TIMER + BOSS) != 0u) { return 0; }
    if ((R(Z_NMI_FRAME) & 3u) == 0u) { return 0; }
    (void)update_bosses_xcoord_speed(m);
    if (R(Z_TSA_PTRS + 1u) == 0u) { return 0; }
    --R(Z_BOSS_AI);
    R(A_OBJ_POINTER + BOSS) = 0x25u;
    R(Z_GUTS_STOMP) = 0x20u;
    mm1l_track_queue(m, 0x28u);                        /* track_earthquake */
    return 1;
}

static void gutsman_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint8_t x, a;
    if (R(A_OBJ_FROZEN + BOSS) != 0u) { return; }
    switch (boss_jump(m, 0xE6CAu, y)) {
    case 0xE581u: guts_init(m); break;
    case 0xE5A5u:                                      /* @run_even_random_ai */
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        if ((R(Z_RANDOM) & 1u) == 0u) { R(Z_BOSS_AI) = 5u; break; }   /* @prepare_stand_jump */
        guts_turn(m);
        R(Z_BOSS_AI) = 9u;
        break;
    case 0xE5B7u:                                      /* @backward_jump_then_throw */
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        guts_turn(m);
        R(Z_BOSS_AI) = 7u;
        break;
    case 0xE5C3u:                                      /* @stomping */
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        a = R(Z_BOSS_AI);
        update_boss_object_flag(m);
        guts_init(m);
        R(Z_BOSS_AI) = (uint8_t)(a - 1u);
        break;
    case 0xE5D6u:                                      /* @run_odd_random_ai */
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        if (R(Z_RANDOM) & 1u) { R(Z_BOSS_AI) = 5u; break; }
        guts_turn(m);
        break;
    case 0xE5F1u:                                      /* @prepare_stand_jump */
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        R(Z_BOSS_AI) = 5u;
        break;
    case 0xE5FAu:                                      /* @near_jump */
        R(A_OBJ_X_SPEED_FRAC + BOSS) = 9u;
        R(A_OBJ_X_SPEED + BOSS) = 1u;
        (void)guts_stomp(m);
        break;
    case 0xE62Au:                                      /* @hit */
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        update_boss_object_flag(m);
        a = mm1l_random_integer(m, 3u);
        if (a < 1u) { R(Z_BOSS_AI) = 5u; break; }
        guts_init(m);
        if (a == 1u) { R(Z_BOSS_AI) = 0x0Fu; break; }
        R(Z_BOSS_AI) = 0x15u;
        R(Z_BOSS_OBJ_FLAG) = (uint8_t)(R(Z_BOSS_OBJ_FLAG) ^ F_RIGHT);
        break;
    case 0xE656u: {                                    /* @throw: the boulder at him */
        uint8_t d;
        unsigned s;
        if (R(A_OBJ_TIMER + BOSS) != 0u) { break; }
        d = compare_megaman(m);
        --R(Z_BOSS_AI);
        if (bosses_shoot_object(m, 2u, &x)) { break; }
        R(0x02) = d;
        R(0x01) = 4u;
        R(0x00) = 0u;
        R(0x0C) = (uint8_t)(R(A_OBJ_Y) + 0x0Cu);
        s = (unsigned)R(A_OBJ_Y + BOSS) - 0x18u;
        s = (unsigned)(uint8_t)s - R(0x0C) - ((s >> 8) & 1u);
        R(0x03) = (uint8_t)s;
        mm1l_shoot_with_255fraction_speed(m, x, !(s >> 8));
        ++R(Z_BOSS_MOVE_TIMER);
        break;
    }
    case 0xE68Bu:                                      /* @hold */
        if (R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        R(A_OBJ_POINTER + BOSS) = 0x2Eu;
        R(A_OBJ_TIMER + BOSS) = 0x1Fu;
        if (R(Z_GUTS_STOMP) != 0u) { break; }
        --R(Z_BOSS_AI);
        break;
    case 0xE6A0u:                                      /* @prepare_jump: the boulder falls */
        if (!guts_stomp(m)) { break; }
        R(A_OBJ_POINTER + BOSS) = 0x2Du;
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        if (bosses_shoot_object(m, 3u, &x)) { break; }
        if (R(A_OBJ_Y + BOSS) != 0xC0u) { R(A_OBJ_FRAMESET + x) = 0x19u; }
        R(A_OBJ_Y + x) = 0x20u;
        ++R(Z_BOSS_MOVE_TIMER);
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* 7:DBC4 _bosses_ai_run_regular: the boss made in slot 1. */
static void bosses_ai_run_regular(Mm1lMachine *m)
{
    uint8_t a, x;
    R(Z_OBJ_RAM_INDEX) = 0u;
    R(Z_BOSS_OBJ_FLAG) = 0u;
    R(Z_BOSS_MOVE_TIMER) = 0u;
    mm1l_object_speed_init(m, BOSS, 0xC4u);
    mm1l_generate_object_common(m, RD(0xF54Cu + 0xC4u + 3u), BOSS);   /* (A: the speed table's last byte) */
    R(A_BOSS_HP) = 0u;
    x = R(Z_CURRENT_BOSS);
    R(A_OBJ_POINTER + BOSS) = RD(0xED91u + x);
    R(A_OBJ_X + BOSS) = RD(0xED9Au + x);
    R(A_OBJ_Y + BOSS) = RD(0xEDA3u + x);
    R(A_OBJ_FLAG + BOSS) = (uint8_t)(F_COLLIDE_MAP | F_COLLIDE_MM | F_COLLIDE_SHOT | F_TEMPORARY);
    ++R(A_OBJ_FRAMESET + BOSS);
    ++R(Z_BOSS_AI);
    R(Z_BOSS_MOVE_STAGE) = 0x5Eu;
    ++R(Z_OBJ_RAM_INDEX);
    mm1l_write_special_xspeed(m, x);               /* (X is still the boss's number) */
    a = R(Z_CURRENT_BOSS);
    if (a == 0u) { mm1l_track_queue(m, 0x26u); a = 0x26u; }   /* track_cutman_move */
    if (a != R(Z_STAGE) && R(Z_STAGE) == 7u) {     /* a refight in Wily 2 */
        R(A_OBJ_X + BOSS) = 0x40u;
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(R(A_OBJ_FLAG + BOSS) | F_RIGHT);
    }
}

/* ---- CWU-01P and the Wily Machine's entrance (7:F105) ---------------------------- */

static void boss_hp_filled_regular(Mm1lMachine *m)      /* 7:F080 */
{
    while (R(A_BOSS_HP) != 0x1Cu) {
        boss_hp_filled(m);
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    }
}

/* 7:F105 _load_cwu_01p_wily_machine_1: the flash waited out; CWU-01P: his
 * energy; the Wily Machine: its CHR, the room dark, its picture drawn
 * (5:8EA1's 12 uploads), it rolls in, the show of its colours, Dr. Wily's
 * seat, then the energy. */
static void load_cwu_01p_wily_machine_1(Mm1lMachine *m)
{
    uint8_t x, y, a;
    int i;
    while (R(Z_PAL_FLAG) != 0u) {
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
    }
    if (R(Z_STAGE) == 9u) {
        R(0x5Cu) = 3u;                                 /* ztiles_bankswitch */
        tiles_update(m, 0xB8u, 0x19u, 0x38u);
        --R(0x5Cu);
        tiles_update(m, 0xBBu, 0x12u, 0x10u);
        mm1l_wr(m, 0xC005u, 5u);                       /* bankswitchz $05 (no $42) */
        for (i = 7; i >= 0; --i) { R(A_BG_PAL + 4u + (unsigned)i) = 0x0Fu; }
        mm1l_update_background_palette(m);
        R(Z_TILES_ADDRESS) = 0x0Cu;
        x = 0u;
        do {
            y = RD(0x8EA1u + x);
            R(Z_OBJ_TILES_SIZE) = y;
            R(0x0C) = (uint8_t)(y + 2u);
            ++x;
            for (y = 0u; y != R(0x0C); ++y) {
                R(A_OBJ_PPU_ADDR + y) = RD(0x8EA1u + x);
                ++x;
            }
            R(Z_OBJECT_POINTER) = x;
            mm1l_sprites(m);
            mm1l_nmi_wait(m);
            x = R(Z_OBJECT_POINTER);
        } while (--R(Z_TILES_ADDRESS) != 0u);
        R(Z_OBJ_RAM_INDEX) = 0u;
        a = 0u;
        for (x = 0x10u; x != 0x12u; ++x) {             /* the machine's two halves rolling in */
            mm1l_generate_object_common(m, a, x);
            y = (uint8_t)(x & 0x0Fu);
            R(A_OBJ_POINTER + x) = RD(0xF25Eu + y);
            R(A_OBJ_X + x) = 8u;
            R(A_OBJ_Y + x) = RD(0xF260u + y);
            mm1l_object_speed_init(m, x, 0x94u);
            a = RD(0xF54Fu + 0x94u);                   /* (A: the speed table's last byte) */
        }
        for (;;) {
            mm1l_run_objects(m);
            if (R(A_OBJ_X + 16u) >= 0xABu) { break; }
            mm1l_sprites(m);
            mm1l_nmi_wait(m);
        }
        for (x = 0x10u; x != 0x12u; ++x) {
            R(A_OBJ_X + x) = 0xACu;
            R(A_OBJ_FLAG + x) = F_COLLIDE_MM;
            mm1l_object_speed_init(m, x, 8u);
        }
        a = RD(0xF54Fu + 8u);
        R(Z_OBJ_RAM_INDEX) = a;                        /* (the ROM's: A, the speed's last byte) */
        for (x = 0x12u, y = 0u; x != 0x16u; ++x, ++y) {
            R(0x0C) = y;
            mm1l_generate_object_common(m, a, x);
            mm1l_object_speed_init(m, x, 8u);
            y = R(0x0C);
            R(A_OBJ_POINTER + x) = RD(0xF282u + y);
            R(A_OBJ_X + x) = RD(0xF286u + y);
            R(A_OBJ_Y + x) = RD(0xF28Au + y);
            R(A_OBJ_FLAG + x) = F_COLLIDE_MM;
            a = F_COLLIDE_MM;
        }
        ++R(A_OBJ_FROZEN + 17u);
        R(Z_TIMER) = 0x7Fu;
        do {
            if ((R(Z_TIMER) & 0x1Fu) == 0u) {
                x = (uint8_t)(R(Z_TIMER) >> 2);
                for (y = 0u; y != 8u; ++y, ++x) { R(A_BG_PAL + 4u + y) = RD(0xF262u + x); }
                mm1l_update_background_palette(m);
                if (R(Z_TIMER) == 0x60u) {             /* Dr. Wily in his seat */
                    mm1l_generate_object_common(m, 0x60u, 1u);
                    R(A_OBJ_POINTER + 1u) = 0x7Eu;
                    R(A_BOSS_HP) = 0u;
                    R(A_OBJ_FLAG + 1u) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
                    R(A_OBJ_X + 1u) = 0x84u;
                    R(A_OBJ_Y + 1u) = 0x87u;
                    mm1l_object_speed_init(m, 1u, 8u);
                }
            }
            mm1l_sprites(m);
            mm1l_nmi_wait(m);
        } while (!(--R(Z_TIMER) & 0x80u));
        R(A_OBJ_Y + 17u) = 0xF8u;
    }
    boss_hp_filled_regular(m);                         /* @common */
    R(Z_BOSS_MOVE_TIMER) = 0x3Fu;
    R(Z_BOSS_AI) = 5u;
    R(Z_JOY1) = 0u;
}

/* 7:EC4F _cwu_01p_boss_ai: a bubble at a time; each burst, a pause
 * ($7E frames) and the next; his energy out: the stage won. */
static void cwu_01p_boss_ai(Mm1lMachine *m)
{
    uint8_t a = R(Z_BOSS_AI);
    if (a < 6u) {
        if (--R(Z_BOSS_MOVE_TIMER) != 0u) { return; }
        R(Z_BOSS_MOVE_TIMER) = 0u;
        ++R(Z_BOSS_AI);
        R(Z_OBJ_RAM_INDEX) = 0u;
        (void)mm1l_cwu_01p_ai(m);
        return;
    }
    if (a == 6u) { return; }
    if (R(A_BOSS_HP) == 0u) { mm1l_stage_clear(m); return; }
    if (--R(Z_BOSS_MOVE_STAGE) != 0u) { return; }
    if (mm1l_cwu_01p_ai(m)) { return; }
    --R(Z_BOSS_AI);
}

/* ---- the Yellow Devil (7:E6F4, 7:F094) --------------------------------------------- */

/* 7:F094 _load_yellow_devil: the flash waited out, his CHR (bank 3,
 * $B000), his energy. */
static void load_yellow_devil(Mm1lMachine *m)
{
    while (R(Z_PAL_FLAG) != 0u) { mm1l_nmi_wait(m); }
    R(0x5Cu) = 3u;                                     /* ztiles_bankswitch: yellow_devil_tiles */
    tiles_update(m, 0xB0u, 0x18u, 0x40u);
    boss_hp_filled_regular(m);
    R(Z_BOSS_AI) = 5u;
    R(A_OBJ_FLAG + BOSS) = F_RIGHT;
    R(Z_BOSS_MOVE_STAGE) = F_RIGHT;
    R(Z_JOY1) = 0u;
}

/* 7:E82A _yellow_devil_create_blob: blob $39 of the 38 (its target $3F:
 * the far side's block, 7:E963/E976); 1: none made. */
static int yd_create_blob(Mm1lMachine *m, uint8_t *px)
{
    uint8_t x, y, a;
    R(Z_OBJ_RAM_INDEX) = 0u;
    if (mm1l_generate_object(m, 0x38u, &x)) { *px = x; return 1; }
    y = R(Z_BOSS_MOVE_STAGE);
    if (y < 0x13u) {
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_RIGHT);
        a = RD(0xE976u + y);
    } else {
        R(A_OBJ_FLAG + x) = F_COLLIDE_MM;
        a = RD((uint16_t)(0xE963u - 0x13u + y));
    }
    R(A_OBJ_X + x) = (uint8_t)(a & 0xF0u);
    a = RD(0xE963u + y);
    R(A_OBJ_HP + x) = (uint8_t)(a & 0xF0u);
    R(A_OBJ_Y + x) = (uint8_t)((a << 4) | 8u);
    R(A_OBJ_TIMER + x) = (uint8_t)(y << 2);
    mm1l_object_speed_init(m, x, 8u);
    ++R(Z_BOSS_MOVE_STAGE);
    *px = x;
    return 0;
}

static void yd_blob_continue(Mm1lMachine *m)            /* 7:E77A */
{
    uint8_t x;
    if (R(Z_BOSS_MOVE_TIMER) != 0x19u) { ++R(Z_BOSS_MOVE_TIMER); return; }
    R(Z_BOSS_MOVE_TIMER) = 0u;
    (void)yd_create_blob(m, &x);
}

static void yellow_devil_boss_ai(Mm1lMachine *m, uint8_t y)
{
    uint8_t a, x;
    if (R(Z_BOSS_INVINC) != 0u) {
        if (R(Z_BOSS_INVINC) != 4u) {                  /* hit: his flash */
            mm1l_update_background_palette_alternative(m);
            R(Z_PAL_FLAG) = 8u;
            R(A_OBJ_FROZEN + BOSS) = 0u;
        }
        R(Z_BOSS_INVINC) = 5u;
    }
    switch (boss_jump(m, 0xEA69u, y)) {
    case 0xE719u:                                      /* _yellow_devil_ready */
        if (--R(Z_BOSS_MOVE_STAGE) != 0u) { break; }
        for (x = 0u; x != 3u; ++x) { R(A_BG_PAL + 5u + x) = RD(0xE744u + x); }
        mm1l_update_background_palette(m);
        ++R(Z_BOSS_AI);
        R(A_OBJ_SCREEN + BOSS) = R(A_OBJ_SCREEN);
        R(A_OBJ_POINTER + BOSS) = 0x7Au;
        R(A_OBJ_TIMER + BOSS) = 0u;
        R(A_OBJ_FROZEN + BOSS) = 0u;
        R(Z_BOSS_MOVE_TIMER) = 0u;
        break;
    case 0xE747u:                                      /* _yellow_devil_right_blob: across to the left */
        if (R(Z_BOSS_MOVE_STAGE) == 0x13u) {
            ++R(Z_BOSS_AI);
            R(Z_BOSS_MOVE_TIMER) = 0x40u;
            break;
        }
        if (R(Z_BOSS_MOVE_TIMER) != 0x19u) { ++R(Z_BOSS_MOVE_TIMER); break; }
        R(Z_BOSS_MOVE_TIMER) = 0u;
        (void)yd_create_blob(m, &x);                   /* (no check: the ROM's) */
        R(A_OBJ_X + x) = 8u;
        R(A_OBJ_FRAMESET + x) = 0x31u;
        mm1l_object_speed_init(m, x, 0x24u);
        break;
    case 0xE774u:                                      /* _yellow_devil_left_blob */
        if (R(Z_BOSS_MOVE_STAGE) == 0x26u) {           /* 7:E78B _yellow_devil_left_blob_done */
            ++R(Z_BOSS_AI);
            R(Z_BOSS_MOVE_TIMER) = 0x30u;
            R(Z_BOSS_MOVE_STAGE) = 0u;
            break;
        }
        yd_blob_continue(m);
        break;
    case 0xE796u:                                      /* _yellow_devil_return_right_blob */
        if (R(Z_BOSS_MOVE_STAGE) != 0x13u) { yd_blob_continue(m); break; }
        R(Z_BOSS_MOVE_TIMER) = 0x30u;
        R(Z_BOSS_AI) = 7u;
        break;
    case 0xE7A5u:                                      /* _yellow_devil_eye: opens at a place */
        if (--R(Z_BOSS_MOVE_TIMER) != 0u) { break; }
        y = mm1l_random_integer(m, 5u);
        x = (uint8_t)(y << 1);
        if (R(Z_BOSS_AI) != 7u) { ++x; }
        R(A_OBJ_X + BOSS) = RD(0xE81Bu + x);
        R(A_OBJ_Y + BOSS) = RD(0xE825u + y);
        R(A_OBJ_FLAG + BOSS) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
        R(A_OBJ_FRAMESET + BOSS) = 0u;
        (void)compare_megaman(m);
        ++R(Z_BOSS_AI);
        break;
    case 0xE7D4u:                                      /* _yellow_devil_shoot */
        a = R(A_OBJ_FRAMESET + BOSS);
        if (a == 0u) {                                 /* @move_blob */
            ++R(Z_BOSS_AI);
            R(A_OBJ_Y + BOSS) = 0xF8u;
            R(Z_BOSS_INVINC) = 0u;
            break;
        }
        if (a < 0x20u) { break; }
        if (a == 0x20u) {                              /* @shoot_to_megaman */
            uint8_t s;
            R(0x0C) = compare_megaman(m);
            R(Z_OBJ_RAM_INDEX) = 1u;
            if (!mm1l_generate_object(m, 0x2Du, &s)) {
                R(0x01) = 7u;
                R(0x00) = 0u;
                mm1l_update_distance_speed(m, s);
            }
            R(Z_BOSS_MOVE_TIMER) = 0x3Fu;
            break;
        }
        if (a >= 0x30u) { break; }
        y = 0x21u;
        if (--R(Z_BOSS_MOVE_TIMER) == 0u) { y = 0x30u; }
        R(A_OBJ_FRAMESET + BOSS) = y;
        break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, (uint16_t)(R(0x04) | R(0x05) << 8)));
        break;
    }
}

/* ---- the Wily Machine (7:EC7C-ED90, 7:F28E) --------------------------------------- */

static void wm_moving(Mm1lMachine *m, uint8_t x)         /* @wily_machine_1_moving */
{
    unsigned c = (unsigned)R(A_OBJ_X_FRAC + x) + R(0x0C);
    R(A_OBJ_X_FRAC + x) = (uint8_t)c;
    c = (unsigned)R(A_OBJ_X + x) + R(0x0D) + (c >> 8);
    R(A_OBJ_X + x) = (uint8_t)c;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) + R(0x0E) + (c >> 8));
}

/* 7:ECB8 _run_wily_machine_1_ai: the machine (slots 1, $10-$15) rolls
 * left ($05) or right ($06) between x $6C and $EC; the camera held on it
 * ($B2-$B4). */
static void run_wily_machine_1_ai(Mm1lMachine *m)
{
    uint8_t x, y, a;
    unsigned c;
    R(Z_OBJ_RAM_INDEX) = 1u;
    if (R(Z_BOSS_INVINC) == 4u) {
        mm1l_update_background_palette_alternative(m);
        R(Z_PAL_FLAG) = 8u;
    }
    x = R(Z_BOSS_AI);
    R(0x0C) = RD((uint16_t)(0xED39u - 5u + x));
    R(0x0D) = RD((uint16_t)(0xED3Bu - 5u + x));
    R(0x0E) = RD((uint16_t)(0xED3Du - 5u + x));
    wm_moving(m, 1u);
    for (x = 0x10u, y = 0u; y != 6u; ++x, ++y) {
        wm_moving(m, x);
        R(A_OBJ_Y + x) = RD(0xED3Fu + y);
    }
    a = R(A_OBJ_X + 16u);
    if (R(Z_BOSS_AI) == 5u) {
        if (a < 0x6Cu) { ++R(Z_BOSS_AI); }
    } else if (a >= 0xECu) {
        --R(Z_BOSS_AI);
    }
    c = 0xACu - (unsigned)R(A_OBJ_X + 16u);
    R(Z_FORCE_SCREEN_X) = (uint8_t)c;
    R(Z_FORCE_SCREEN) = (uint8_t)(R(Z_SCREEN) - ((c >> 8) & 1u));
    R(Z_FORCE_SCREEN_FLAG) = 1u;
}

static void wily_machine_1_phase_1_boss_ai(Mm1lMachine *m)   /* 7:EC7C */
{
    uint8_t d, x;
    ++R(A_OBJ_FROZEN + 17u);
    run_wily_machine_1_ai(m);
    R(0x0C) = 0u;
    d = compare_megaman(m);
    if (d >= 8u) { R(0x0C) = (uint8_t)(d - 8u); }
    if (--R(Z_BOSS_MOVE_TIMER) != 0u) { return; }
    R(Z_BOSS_MOVE_TIMER) = 0x20u;
    mm1l_div_to_constants(m, 0x33u, R(0x0C), 0u);
    x = 0x16u;
    if (mm1l_check_object(m, &x)) { return; }
    bosses_shoot_object_common(m, x, 0x70u);
    R(A_OBJ_X_SPEED + x) = R(0x05);
    R(A_OBJ_X_SPEED_FRAC + x) = R(0x04);
}

static void wily_machine_1_phase_2_boss_ai(Mm1lMachine *m)   /* 7:ED45 */
{
    uint8_t x;
    run_wily_machine_1_ai(m);
    R(A_OBJ_Y + 17u) = 0x73u;
    if (--R(Z_BOSS_MOVE_TIMER) == 0u) {
        R(Z_BOSS_MOVE_TIMER) = 0x7Eu;
        R(0x0C) = compare_megaman(m);
        R(Z_OBJ_RAM_INDEX) = 1u;
        x = 0x16u;
        if (!mm1l_check_object(m, &x)) {
            bosses_shoot_object_common(m, x, 0x77u);
            R(A_OBJ_ID + x) = 0x49u;
            R(Z_OBJ_RAM_INDEX) = x;
            R(0x01) = 2u;
            R(0x00) = 0u;
            mm1l_update_distance_speed(m, x);
            x = 0x16u;
            (void)mm1l_check_object(m, &x);            /* (no check: the ROM's) */
            mm1l_generate_object_common(m, 0x48u, x);
            R(A_OBJ_HP + x) = R(Z_OBJ_RAM_INDEX);
        }
    }
    R(A_OBJ_FLAG + BOSS) = (uint8_t)(F_COLLIDE_MM | F_COLLIDE_SHOT);
}

/* 7:F28E _generate_wily_machine_1_phase_2: the machine's front broken (7
 * uploads, a piece flying off each), Dr. Wily's cockpit ($85, $83). */
void mm1l_generate_wily_machine_1_phase_2(Mm1lMachine *m)
{
    uint8_t x, y;
    int i;
    boss_hp_filled_regular(m);
    R(Z_TILES_ADDRESS) = 7u;
    x = 0u;
    do {
        y = RD(0xF348u + x);
        R(Z_OBJ_TILES_SIZE) = y;
        R(0x0C) = (uint8_t)(y + 2u);
        ++x;
        y = 0u;
        do {
            R(A_OBJ_PPU_ADDR + y) = RD(0xF348u + x);
            ++x;
            ++y;
        } while (--R(0x0C) != 0u);
        R(Z_OBJECT_POINTER) = x;
        x = 0x16u;
        if (!mm1l_check_object(m, &x)) {
            R(Z_OBJ_RAM_INDEX) = 1u;
            mm1l_generate_object_common(m, 1u, x);
            R(A_OBJ_POINTER + x) = 0x84u;
            y = R(Z_TILES_ADDRESS);
            R(A_OBJ_X + x) = (uint8_t)(R(A_OBJ_X + x) + RD(0xF383u + y));
            R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) - RD(0xF38Au + y));
            mm1l_object_speed_init(m, x, RD(0xF391u + y));
            R(A_OBJ_FLAG + x) = (uint8_t)(F_TEMPORARY | F_RIGHT);
        }
        mm1l_run_objects(m);
        mm1l_sprites(m);
        mm1l_nmi_wait(m);
        x = R(Z_OBJECT_POINTER);
    } while (--R(Z_TILES_ADDRESS) != 0u);
    for (i = 2; i >= 0; --i) { R(A_BG_PAL + 5u + (unsigned)i) = RD(0xF398u + (unsigned)i); }
    mm1l_update_background_palette(m);
    ++R(Z_CURRENT_BOSS);
    {
        unsigned c = (unsigned)R(A_OBJ_X + BOSS) + 4u;
        R(A_OBJ_X + BOSS) = (uint8_t)c;
        R(A_OBJ_X + 17u) = (uint8_t)(R(A_OBJ_X + BOSS) + 0x1Cu + (c >> 8));
        c = (unsigned)R(A_OBJ_Y + BOSS) - 0x10u;
        R(A_OBJ_Y + BOSS) = (uint8_t)c;
        R(A_OBJ_Y + 17u) = (uint8_t)(R(A_OBJ_Y + BOSS) - 4u - ((c >> 8) & 1u));
    }
    R(A_OBJ_POINTER + BOSS) = 0x85u;
    R(A_OBJ_FLAG + 17u) = 0u;
    R(A_OBJ_FRAMESET + 17u) = 0u;
    R(A_OBJ_POINTER + 17u) = 0x83u;
    mm1l_object_speed_init(m, 17u, 8u);
    R(Z_BOSS_MOVE_TIMER) = 0x80u;
    R(Z_BOSS_AI) = 5u;
    mm1l_flow(m, MM1L_FLOW_STAGE_LOOP);
}

/* ---- the bosses' pass (7:DB8C) ------------------------------------------------------- */

void mm1l_run_bosses_ai(Mm1lMachine *m)
{
    uint8_t a, x;
    knobs(m);
    a = R(Z_BOSS_AI);
    if (a < 2u) {
        R(A_BOSS_HP) = 0u;
        return;
    }
    if (a == 2u) {
        if (R(Z_STAGE) == R(Z_CURRENT_BOSS) && R(Z_TIMER) != 0u) {   /* the door closes behind him */
            if (--R(Z_TIMER) == 0u) { mm1l_close_door(m); }
            return;
        }
        if (R(Z_CURRENT_BOSS) == 7u) { load_copy_robot(m); return; }
        if (R(Z_CURRENT_BOSS) >= 8u) { load_cwu_01p_wily_machine_1(m); return; }
        if (R(Z_CURRENT_BOSS) == 6u) { load_yellow_devil(m); return; }
        bosses_ai_run_regular(m);
        return;
    }
    /* 7:DC21 _run_bosses_ai_regular_ready_or_not */
    if (a == 3u) {                                     /* his entrance's animation */
        if (R(Z_CURRENT_BOSS) == 2u) {                 /* Bomb Man: a bomb tossed up, his energy */
            if (R(A_OBJ_FRAMESET + BOSS) == 0x3Cu) {
                (void)bosses_shoot_object(m, 0x0Cu, &x);   /* (no check: the ROM's) */
                R(A_OBJ_Y_SPEED_FRAC + x) = 0x30u;
                R(A_OBJ_Y_SPEED + x) = 3u;
                ++R(Z_BOSS_MOVE_TIMER);
            }
            if (R(Z_BOSS_MOVE_STAGE) < 0x3Au) { boss_hp_filled(m); }
        }
        --R(Z_BOSS_MOVE_STAGE);
        if (R(A_OBJ_FRAMESET + BOSS) == 0u) {
            ++R(Z_BOSS_AI);
            if (R(Z_CURRENT_BOSS) < 6u) { --R(A_OBJ_POINTER + BOSS); }
        }
        return;
    }
    if (a == 4u) {                                     /* his energy fills */
        boss_hp_filled(m);
        if (--R(Z_BOSS_MOVE_STAGE) == 0u) { ++R(Z_BOSS_AI); }
        return;
    }
    R(Z_FORCE_FLAG) = 0u;                              /* @ready_done: his AI */
    x = (uint8_t)(R(Z_CURRENT_BOSS) << 1);
    R(0x00) = RD(0xEDACu + x);
    R(0x01) = RD(0xEDADu + x);
    a = (uint8_t)((uint8_t)(a - 5u) << 1);
    switch (R(Z_CURRENT_BOSS)) {
    case 0u: cutman_boss_ai(m, a); break;
    case 1u: iceman_boss_ai(m, a); break;
    case 2u: bombman_boss_ai(m, a); break;
    case 3u: fireman_boss_ai(m, a); break;
    case 4u: elecman_boss_ai(m, a); break;
    case 5u: gutsman_boss_ai(m, a); break;
    case 7u: copy_robot_boss_ai(m, a); break;
    case 6u: yellow_devil_boss_ai(m, a); break;
    case 8u: cwu_01p_boss_ai(m); break;
    case 9u: wily_machine_1_phase_1_boss_ai(m); break;
    case 0x0Au: wily_machine_1_phase_2_boss_ai(m); break;
    default:                                           /* Yellow Devil, Copy Robot, CWU-01P, Wily (L4) */
        mm1l_fault(m, MM1L_BANK_ADDR(7, RD16(0xEDACu + x)));
        break;
    }
}


/* ---- the stage clear (7:C05A) ------------------------------------------------------ */

/* 7:F0BE _tiles_update: Y rows of 32 bytes of CHR from ($59) in bank $5C
 * to the PPU at X * 256, one a frame through the NMI. */
static void tiles_update(Mm1lMachine *m, uint8_t a, uint8_t x, uint8_t y)
{
    R(Z_TILES_20SIZE) = y;
    R(Z_TILES_ADDRESS + 1u) = a;
    R(A_OBJ_PPU_ADDR) = x;
    x = 0u;
    do {
        int i;
        unsigned s;
        uint8_t c;
        R(Z_TILES_ADDRESS) = x;
        R(A_OBJ_PPU_ADDR + 1u) = x;
        mm1l_bankswitch(m, R(0x5C));
        R(Z_OBJ_TILES_SIZE) = 0x20u;
        for (i = 0x20; i >= 0; --i) {
            R(A_OBJ_PPU_DATA + (unsigned)i) = RD((uint16_t)((R(Z_TILES_ADDRESS) | R(Z_TILES_ADDRESS + 1u) << 8) + (unsigned)i));
        }
        mm1l_bankswitch(m, 5u);
        mm1l_nmi_wait(m);
        s = (unsigned)R(Z_TILES_ADDRESS) + 0x20u;
        x = (uint8_t)s;
        c = (uint8_t)(s >> 8);
        R(Z_TILES_ADDRESS + 1u) = (uint8_t)(R(Z_TILES_ADDRESS + 1u) + c);
        R(A_OBJ_PPU_ADDR) = (uint8_t)(R(A_OBJ_PPU_ADDR) + c);
    } while (--R(Z_TILES_20SIZE) != 0u);
}

/* 7:C163 _clear_points_object: the tally's words (slots X down to 1:
 * 7:C154/C159/C15E). */
static void clear_points_object(Mm1lMachine *m, uint8_t x)
{
    do {
        mm1l_generate_object_common(m, 0u, x);
        R(A_OBJ_X + x) = RD(0xC154u - 1u + x);
        R(A_OBJ_Y + x) = RD(0xC159u - 1u + x);
        R(A_OBJ_POINTER + x) = RD(0xC15Eu - 1u + x);
        R(A_OBJ_FLAG + x) = 0u;
    } while (--x != 0u);
}

/* 7:C181 _clear_points: the three-digit counter at $B5 + X up by one, the
 * score up 1,000 ($05 = $10), the sprites, the sound every 4 frames. */
static void clear_points(Mm1lMachine *m, uint8_t x)
{
    uint8_t y, a = 1u, c = 0u;
    for (y = 3u; y != 0u; --y) {
        a = (uint8_t)(a + R(Z_UNDO_CLEAR_POINTS + x) + c);
        c = 0u;
        if (a >= 10u) { a = (uint8_t)(a - 10u); c = 1u; }
        R(Z_UNDO_CLEAR_POINTS + x) = a;
        a = 0u;
        ++x;
    }
    R(0x05) = 0x10u;
    mm1l_score_addition(m);
    mm1l_sprites(m);
    if ((R(Z_NMI_FRAME) & 3u) == 0u) { mm1l_track_queue(m, 0x21u); }   /* track_points */
}

/* 7:C1DD _clear_points_display: $0E + 1 digits from $B5 + X down, as
 * sprites from OAM index Y (x $0C on by 8, y $0D).  Returns Y. */
static uint8_t clear_points_display(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    do {
        R(A_OAM + 5u + y) = (uint8_t)(R(Z_UNDO_CLEAR_POINTS + x) | 0xF0u);
        R(A_OAM + 7u + y) = R(0x0C);
        R(A_OAM + 4u + y) = R(0x0D);
        R(A_OAM + 6u + y) = 1u;
        y = (uint8_t)(y + 4u);
        --x;
        R(0x0C) = (uint8_t)(R(0x0C) + 8u);
    } while (!(--R(0x0E) & 0x80u));
    return y;
}

static uint8_t boss_clear_points(Mm1lMachine *m)         /* 7:C1AC */
{
    R(0x0E) = 2u;
    R(0x0C) = 0x68u;
    R(0x0D) = 0x50u;
    return clear_points_display(m, 2u, 0xC0u);
}

static void score_ball_clear_points(Mm1lMachine *m, uint8_t y)   /* 7:C1BE */
{
    R(0x0E) = 1u;
    R(0x0D) = 0x78u;
    R(0x0C) = 0x70u;
    y = clear_points_display(m, 4u, y);
    R(0x0E) = 1u;
    R(0x0D) = 0x60u;
    R(0x0C) = 0x90u;
    (void)clear_points_display(m, 4u, y);
}

static void object_clear(Mm1lMachine *m)                 /* 7:C204 */
{
    uint8_t x;
    for (x = 0x1Fu; x != 0u; --x) { R(A_OBJ_Y + x) = 0xF8u; }
}

/* 7:C05A _stage_clear: the boss beaten -- the tune, the clear points'
 * font, the tally (his clear points counted into the score, then the
 * score balls), the weapon got, back to the select. */
void mm1l_stage_clear(Mm1lMachine *m)
{
    mm1l_ga_taken(m);                                  /* the win flow's (off: nothing) */
    if (m->gauntlet && R(Z_STAGE) < 6u) { mm1l_mega_leave(m, MM1L_MEGA_WON); }   /* (the host's: the fight won) */
    int i;
    R(Z_BOSS_AI) = 0u;
    mm1l_track_queue(m, 0xFEu);
    if (R(Z_CURRENT_BOSS) == 0x0Au) {
        mm1l_track_queue(m, 0x00u);                    /* track_wily_defeated */
    } else {
        mm1l_track_queue(m, 0x04u);                    /* track_boss_defeated */
        object_clear(m);
    }
    R(0x5C) = 0u;                                      /* clear_points_font: bank 0, $B700 */
    tiles_update(m, 0xB7u, 0x0Bu, 8u);
    if (R(Z_CURRENT_BOSS) == 0x0Au) {
        mm1l_clear_timer(m, 0xFFu);
        mm1l_clear_timer(m, 0xFFu);
    }
    mm1l_clear_timer(m, 0x80u);
    mm1l_clear_timer(m, 0xFFu);
    if (R(Z_CURRENT_BOSS) == 0x0Au) {
        object_clear(m);
        R(A_OBJ_Y) = 0xF8u;
    }
    ++R(Z_STAGE_CLEAR);
    R(Z_OBJ_RAM_INDEX) = 0u;
    clear_points_object(m, 2u);
    for (i = 5; i >= 0; --i) { R(Z_UNDO_CLEAR_POINTS + (unsigned)i) = 0u; }
    ++R(A_OBJ_FROZEN);
    do {
        clear_points(m, 0u);
        (void)boss_clear_points(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_CLEAR_POINTS) != 0u);
    mm1l_timer(m, 0x40u);
    R(Z_OBJ_RAM_INDEX) = 0u;
    clear_points_object(m, 5u);
    ++R(A_OBJ_FROZEN);
    if (R(Z_SCORE_BALL) != 0u) {
        do {
            clear_points(m, 3u);
            score_ball_clear_points(m, boss_clear_points(m));
            mm1l_nmi_wait(m);
        } while (--R(Z_SCORE_BALL) != 0u);
    }
    mm1l_sprites(m);
    score_ball_clear_points(m, boss_clear_points(m));
    mm1l_timer(m, 0xFFu);
    mm1l_timer(m, 0x80u);
    mm1l_ending_to_stage_select(m);
}

/* 7:C10C _ending_to_stage_select_jmp: a Robot Master's weapon got, back
 * to the select; a Wily stage: the next (Wily 4: the Wily Machine's room
 * skipped, on to the ending, stage $0B). */
void mm1l_ending_to_stage_select(Mm1lMachine *m)
{
    uint8_t x;
    mm1l_nmi_disable(m);
    --R(Z_STAGE_CLEAR);
    mm1l_bankswitch(m, 5u);
    x = R(Z_STAGE);
    if (x < 6u) {
        R(Z_GOT_WEAPON) = (uint8_t)(R(Z_GOT_WEAPON) | RD(0xC148u + x));
        mm1l_event(m, MM1L_EVT_BOSS_BEATEN, (int)(x << 8 | R(Z_GOT_WEAPON)));
        if (m->mega) { mm1l_mega_leave(m, MM1L_MEGA_WON); }
        R(Z_STAGE_SELECT_FLAG) = 0u;
        R(Z_MM_INVINC) = 0u;
        R(Z_FORCE_FLAG) = 0u;
        mm1l_flow(m, MM1L_FLOW_BACK_TO_SELECT);
        return;
    }
    if (x == 9u) {
        ++R(Z_STAGE);
        --R(Z_STAGE_CLEAR);
    }
    R(Z_FORCE_SCREEN_FLAG) = 0u;
    R(Z_CHECKPOINT) = 0u;
    R(Z_FORCE_FLAG) = 0u;
    ++R(Z_STAGE);
    mm1l_flow(m, MM1L_FLOW_STAGE_START);
}

/* 7:CA2D _boss_death: the boss explodes; his stage's heart drops (slot
 * $1F); back into the stage loop (the stack reset). */
void mm1l_boss_death(Mm1lMachine *m)
{
    uint8_t x;
    int i;
    mm1l_ga_beaten(m);                                 /* the win flow's, at 7:CA2D (off: nothing) */
    mm1l_clear_timer(m, 0x20u);
    R(Z_TILES_ADDRESS) = 1u;
    R(Z_OBJECT_POINTER) = 0x5Fu;
    mm1l_explosion(m);
    if (R(Z_CURRENT_BOSS) != 9u && R(Z_CURRENT_BOSS) == R(Z_STAGE)) {
        mm1l_track_queue(m, 0xFFu);                    /* mute_music */
        mm1l_track_queue(m, 0x12u);                    /* track_explosion */
        if (R(Z_STAGE) < 6u) {                         /* a Robot Master: his heart */
            R(Z_OBJ_RAM_INDEX) = 1u;
            x = 0x1Fu;
            mm1l_generate_object_common(m, 0x44u, x);  /* objects_heart_part */
            R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MAP | F_COLLIDE_MM | F_TEMPORARY);
            R(A_OBJ_Y + x) = 0x28u;
            R(A_OBJ_X + x) = 0x80u;
            mm1l_object_speed_init(m, x, 0xC4u);
            R(A_OBJ_Y + BOSS) = 0xF8u;
            mm1l_ga_exit(m);                           /* the win flow's, at 7:CA7B (off: nothing) */
            goto return_stage_loop;
        }
    }
    /* 7:CA7E @is_wily_stage */
    if (R(Z_CURRENT_BOSS) == 9u) { mm1l_generate_wily_machine_1_phase_2(m); return; }
    if (R(Z_CURRENT_BOSS) == 0x0Au) {                  /* @is_wily_machine_1_phase_2: Wily beaten */
        mm1l_event(m, MM1L_EVT_WILY_BEATEN, 0);
        R(Z_OBJ_RAM_INDEX) = 0x10u;
        mm1l_enemies_explosion(m);
        R(A_OBJ_Y + 16u) = 0xF8u;
        R(A_OBJ_Y + BOSS) = 0xF8u;
        for (i = 3; i >= 0; --i) { R(A_OBJ_Y + 18u + (unsigned)i) = 0xF8u; }
        for (i = 7; i >= 0; --i) { R(A_BG_PAL + 4u + (unsigned)i) = 0x0Fu; }
        R(A_BG_PAL + 5u) = 0u;
        R(A_BG_PAL + 9u) = 0u;
        mm1l_update_background_palette(m);
        mm1l_sprites(m);
        R(0x5Cu) = 2u;                                 /* ztiles_bankswitch */
        tiles_update(m, 0xB9u, 0x09u, 0x08u);
        tiles_update(m, 0xB2u, 0x0Au, 0x08u);
        R(Z_TIMER) = 0x80u;
        ++R(A_OBJ_FROZEN);
        ++R(A_OBJ_FROZEN + 17u);
        while (mm1l_explosion_timer(m)) {}
        x = 0x11u;
        R(Z_OBJ_RAM_INDEX) = x;
        mm1l_generate_object_common(m, 0x4Au, x);      /* objects_all_stages_clear: Dr. Wily */
        R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MAP | F_TEMPORARY);
        R(A_OBJ_Y_SPEED + x) = 2u;
        ++R(Z_FORCE_FLAG);
        goto return_stage_loop;
    }
    if (R(Z_CURRENT_BOSS) != R(Z_STAGE)) {             /* a refight: 1,000 points, his room's wall off */
        for (R(0x0C) = 0x0Au; R(0x0C) != 0u; --R(0x0C)) {
            R(0x05) = 0x10u;
            mm1l_score_addition(m);
        }
        R(0x0C) = 0u;
        mm1l_replace_special_blockset(m, RD(0xC14Eu + R(Z_CURRENT_BOSS)));
        if (R(Z_STAGE) != 7u) {                        /* Wily 3/4: the teleporter */
            R(Z_OBJ_RAM_INDEX) = 1u;
            x = 0x1Fu;
            mm1l_generate_object_common(m, 0x43u, x);  /* objects_teleport */
            R(A_OBJ_X + x) = 8u;
            mm1l_object_speed_init(m, x, 8u);
            R(A_OBJ_Y + x) = 0xB0u;
            R(A_OBJ_FLAG + x) = (uint8_t)(F_COLLIDE_MM | F_INVISIBLE);
        }
        goto return_stage_loop;
    }
    if (R(Z_CURRENT_BOSS) == 6u) {                     /* the Yellow Devil: the room's colours back */
        for (i = 2; i >= 0; --i) { R(A_BG_PAL + 5u + (unsigned)i) = RD(0xCB00u + (unsigned)i); }
        mm1l_update_background_palette(m);
    }
    R(A_OBJ_Y + BOSS) = 0xF8u;
    R(Z_TIMER) = 0xFFu;
    while (mm1l_explosion_timer(m)) {}
    mm1l_stage_clear(m);
    return;
return_stage_loop:
    R(Z_BOSS_AI) = 0u;
    R(A_OBJ_Y + BOSS) = 0xF8u;
    mm1l_flow(m, MM1L_FLOW_STAGE_LOOP);
}
