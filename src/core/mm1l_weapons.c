/* mm1l_weapons.c -- MM1's weapons and hits, lifted (docs/MM1_LIFT_PLAN.md,
 * L2): firing (5:A71E _use_weapons: the Mega Buster), the shots' pass
 * (5:A35C), the shots against the enemies and the boss (5:A261, 7:C8B2),
 * the enemies and the boss against Mega Man (5:A18B, 7:C9BE), the items
 * he takes (7:C833); L3: all eight weapons (5:A35C-A998, 5:A261-A35B, the
 * special blocks' 7:F6BC-F840, the recoil 7:C7C5).  Transcribed
 * from the ROM with the lsmmega disassembly's names, cited by bank:address. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

void mm1l_boss_death(Mm1lMachine *m);                    /* mm1l_boss.c, 7:CA2D */
void mm1l_stage_clear(Mm1lMachine *m);                   /* mm1l_boss.c, 7:C05A */

/* A JMP ($04) through a table of words: $04/$05 its entry. */
static void jump04(Mm1lMachine *m, uint16_t table, uint8_t i)
{
    uint16_t h = RD16(table + (uint8_t)(i << 1));
    R(0x04) = (uint8_t)(h & 0xFFu);
    R(0x05) = (uint8_t)(h >> 8);
}

/* 5:A913 _set_weapon_attributes: slot X, if free, made shot A (5:A999's
 * 9-byte entries: pointer, frame, flags, speeds, the offset from Mega
 * Man's place by his facing): carry clear; else carry set. */
static int set_weapon_attributes(Mm1lMachine *m, uint8_t a, uint8_t x)
{
    uint8_t y = (uint8_t)((uint8_t)(a << 3) + a), right, v;
    unsigned s;
    R(0x0C) = a;
    if (R(A_OBJ_Y + x) != 0xF8u) { return 1; }
    R(A_OBJ_POINTER + x) = RD(0xA999u + y);
    R(A_OBJ_FRAMESET + x) = RD(0xA99Au + y);
    right = (uint8_t)(R(A_OBJ_FLAG) & F_RIGHT);
    R(A_OBJ_FLAG + x) = (uint8_t)(right | RD(0xA99Bu + y));
    R(A_OBJ_FROZEN + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    R(A_OBJ_X_FRAC + x) = 0u;
    R(A_OBJ_Y_FRAC + x) = 0u;
    R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xA99Cu + y);
    R(A_OBJ_Y_SPEED + x) = RD(0xA99Du + y);
    R(A_OBJ_X_SPEED_FRAC + x) = RD(0xA99Eu + y);
    R(A_OBJ_X_SPEED + x) = RD(0xA99Fu + y);
    v = (uint8_t)(R(A_OBJ_Y) + RD(0xA9A0u + y));
    R(A_OBJ_Y + x) = v == 0xF8u ? 0xF9u : v;
    if (right) {
        s = (unsigned)R(A_OBJ_X) + RD(0xA9A1u + y);
        R(A_OBJ_X + x) = (uint8_t)s;
        R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN) + (s >> 8));
    } else {
        s = (unsigned)R(A_OBJ_X) - RD(0xA9A1u + y);
        R(A_OBJ_X + x) = (uint8_t)s;
        R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN) - ((s >> 8) & 1u));
    }
    return 0;
}

#define Z_SCREEN_UPDATE     0x1Cu   /* zscreen_update_flag */
#define Z_SUPER_ARM_INDEX   0x52u   /* zsuper_arm_block_index */
#define Z_HB_YSPEED         0x62u   /* zhyper_bomb_ycoord_speed */
#define Z_W_YSPEED_FRAC     0x63u   /* zweapon_ycoord_speed_fraction */
#define Z_W_YSPEED          0x64u
#define Z_W_XSPEED_FRAC     0x65u
#define Z_W_XSPEED          0x66u
#define Z_CONSUME           0x6Au   /* zweapon_consume - 1: the energies by weapon */
#define Z_CONSUME_FRAC      0x9Eu   /* zweapon_consume_fraction - 1 */
#define A_MAG_LEN           0x05A0u /* amagnet_beam_length (+0: the slot growing) */
#define A_MAG_TIMER         0x05B0u
#define A_MAG_FRAMESET      0x05E0u

/* ---- the special blocks (7:F6FD-F840) ------------------------------------------------ */

/* 7:F7E2 _special_blockset_fragment: slot X a quarter Y of a broken
 * block at $01:$00, $03 (flags $02; Guts Man's rock or the block by
 * the stage). */
void mm1l_special_blockset_fragment(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    unsigned c = (unsigned)R(0x00) + RD(0xF826u + y);
    R(A_OBJ_X + x) = (uint8_t)c;
    R(A_OBJ_SCREEN + x) = (uint8_t)(R(0x01) + (c >> 8));
    R(A_OBJ_Y + x) = (uint8_t)(R(0x03) + RD(0xF82Au + y));
    R(A_OBJ_X_SPEED + x) = RD(0xF82Eu + y);
    R(A_OBJ_Y_SPEED + x) = RD(0xF832u + y);
    R(A_OBJ_FLAG + x) = R(0x02);
    R(A_OBJ_POINTER + x) = RD(0xF836u + R(Z_STAGE));
    R(A_OBJ_X_SPEED_FRAC + x) = 0u;
    R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
    R(A_OBJ_FRAMESET + x) = 0u;
    R(A_OBJ_TIMER + x) = 0u;
    R(A_OBJ_FROZEN + x) = 0u;
}

/* 7:F7B5 _super_arm_thunder_beam_special_blockset_collision_common: the
 * block in four (slots 5-8), slots 9-15 cleared. */
static void block_breaks(Mm1lMachine *m)
{
    uint8_t x;
    R(0x02) = (uint8_t)((R(A_OBJ_FLAG + 5u) & F_RIGHT) | F_COLLIDE_SHOT);
    R(0x0C) = 0u;
    for (x = 5u; x != 9u; ++x) {
        mm1l_special_blockset_fragment(m, x, R(0x0C));
        ++R(0x0C);
    }
    for (x = 9u; x != 0x10u; ++x) { R(A_OBJ_Y + x) = 0xF8u; }
    mm1l_track_queue(m, 0x17u);                        /* track_throw_boulder */
}

/* 5:A335 _super_arm_collision_common: slot X's block breaks on a hit. */
void mm1l_super_arm_collision_common(Mm1lMachine *m, uint8_t x)
{
    unsigned c;
    R(0x03) = (uint8_t)(R(A_OBJ_Y + x) - 0x10u);
    c = (unsigned)R(A_OBJ_X + x) - 0x10u;
    R(0x00) = (uint8_t)c;
    R(0x01) = (uint8_t)(R(A_OBJ_SCREEN + x) - ((c >> 8) & 1u));
    block_breaks(m);
    if (R(Z_WEAPON_TIMER) < 0x10u) { R(Z_WEAPON_TIMER) = 0x1Fu; }
}

/* 7:F76A _find_replace_special_blockset: record Y's place for the screen
 * update ($04 the block, $05 its screen; $0D the buffer's offset). */
static void find_replace_special_blockset(Mm1lMachine *m, uint8_t y)
{
    uint8_t f = R(Z_SCREEN_UPDATE);
    R(0x0D) = (uint8_t)(f << 2);
    R(0x0D) = (uint8_t)((uint8_t)(f << 4) + f + R(0x0D));
    R(0x04) = (uint8_t)((R(A_SB_Y1 + y) >> 3) | R(A_SB_X1 + y));
    R(0x05) = R(A_SB_SCREEN + y);
}

/* 7:F78F _thunder_beam_special_blockset_collision: the beam breaks Guts
 * blocks (record Y off, redrawn, in four). */
static void thunder_beam_special_blockset_collision(Mm1lMachine *m, uint8_t y)
{
    R(Z_WEAPON_TIMER) = 0xFFu;
    R(A_SB_TYPE + y) = 4u;
    R(Z_OBJ_RAM_INDEX) = 0u;
    find_replace_special_blockset(m, y);
    mm1l_update_stage_screen(m);
    R(0x03) = R(A_SB_Y1 + y);
    R(0x00) = R(A_SB_X1 + y);
    R(0x01) = R(A_SB_SCREEN + y);
    block_breaks(m);
}

/* 7:F6FD _super_arm_special_blockset_collision: a Guts block before Mega
 * Man (the Super Arm's): marked, its outline blinking in slot 5. */
static void super_arm_special_blockset_collision(Mm1lMachine *m)
{
    uint8_t i, y, a;
    unsigned c;
    if (R(Z_WEAPON_FIRING) != 0u) { return; }
    i = (R(A_OBJ_FLAG) & F_RIGHT) ? 2u : 0u;
    c = (unsigned)R(A_OBJ_X) + RD(0xF78Bu + i);
    R(0x0D) = (uint8_t)c;
    R(0x0C) = (uint8_t)(R(A_OBJ_SCREEN) + RD(0xF78Cu + i) + (c >> 8));
    R(0x0E) = R(A_OBJ_Y);
    a = mm1l_special_blockset_collision_y(m, R(Z_SPECIAL_BLOCKSET_INDEX), &y);
    if (a != 0x82u) {
        if (R(Z_SUPER_ARM_INDEX) == 0xFFu) { return; }
        R(Z_SUPER_ARM_INDEX) = 0xFFu;
        R(A_OBJ_Y + 5u) = 0xF8u;
        return;
    }
    R(Z_SUPER_ARM_INDEX) = y;
    if (R(Z_NMI_FRAME) & 4u) {
        R(A_OBJ_Y + 5u) = 0xF8u;
        return;
    }
    (void)set_weapon_attributes(m, 2u, 5u);
    y = R(Z_SUPER_ARM_INDEX);
    R(A_OBJ_X + 5u) = (uint8_t)(R(A_SB_X1 + y) + 0x10u);
    R(A_OBJ_Y + 5u) = (uint8_t)(R(A_SB_Y1 + y) + 0x0Fu);
    R(A_OBJ_POINTER + 5u) = 0x6Cu;
    R(A_OBJ_FLAG + 5u) = (uint8_t)(R(A_OBJ_FLAG + 5u) & (uint8_t)~(F_COLLIDE_MAP | F_RIGHT));
}

/* 7:F6BC _magnet_beam_object_collision: the map at slot X's beam's end. */
static uint8_t magnet_beam_object_collision(Mm1lMachine *m, uint8_t x)
{
    uint8_t a;
    unsigned c;
    R(0x0C) = (uint8_t)((uint8_t)(((R(A_MAG_LEN + x) & 0x7Cu) << 1) + 8u) | 2u);
    if (R(A_OBJ_FLAG + x) & F_RIGHT) {
        c = (unsigned)R(A_MAGNET_X + x) + R(0x0C);
        R(0x0D) = (uint8_t)c;
        R(0x0C) = (uint8_t)(R(A_MAGNET_SCREEN + x) + (c >> 8));
    } else {
        c = (unsigned)R(A_MAGNET_X + x) - R(0x0C);
        R(0x0D) = (uint8_t)c;
        R(0x0C) = (uint8_t)(R(A_MAGNET_SCREEN + x) - ((c >> 8) & 1u));
    }
    R(0x0E) = R(A_MAGNET_Y + x);
    mm1l_bankswitch_stage(m);
    a = mm1l_check_special_or_tsa(m);
    mm1l_bankswitch_05(m);
    return a;
}

/* ---- the Thunder Beam thrown back (7:C7C5-C823) ------------------------------------- */

static void recoil_thunder_beam_object(Mm1lMachine *m, uint8_t x)
{
    uint8_t y = R(0x0D), a;
    R(A_OBJ_FLAG + x) = (uint8_t)((R(A_OBJ_FLAG + x) ^ F_RIGHT) & 0xF7u);
    R(A_OBJ_Y_SPEED_FRAC + x) = RD(0xC824u + y);
    R(A_OBJ_Y_SPEED + x) = RD(0xC829u + y);
    a = RD(0xC82Eu + y);
    R(A_OBJ_X_SPEED_FRAC + x) = (uint8_t)(a & 0xF0u);
    R(A_OBJ_X_SPEED + x) = (uint8_t)(a & 0x0Fu);
    ++R(0x0D);
}

/* 7:C7C5 _recoil_elecman_thunder_beam: Elec Man's beam's pieces. */
static void recoil_elecman_thunder_beam(Mm1lMachine *m)
{
    R(0x0C) = 0x4Cu;
    R(0x0D) = 0u;
    R(0x0E) = 8u;
    do {
        uint8_t x = 2u;
        if (!mm1l_check_object_type(m, R(0x0C), &x)) { recoil_thunder_beam_object(m, x); }
        ++R(0x0C);
    } while (--R(0x0E) != 0u);
}

/* 7:C7E4 _recoil_thunder_beam: Mega Man's (slots 5-9). */
static void recoil_thunder_beam(Mm1lMachine *m)
{
    uint8_t x;
    R(0x0D) = 0u;
    for (x = 5u; x != 0x0Au; ++x) {
        if (R(A_OBJ_Y + x) != 0xF8u) { recoil_thunder_beam_object(m, x); }
    }
}

/* ---- firing (5:A71E-A912) --------------------------------------------------------- */

/* 5:A8C0 _calc_weapon_consume: a unit of the weapon's energy used. */
static void calc_weapon_consume(Mm1lMachine *m)
{
    uint8_t w = R(Z_WEAPON);
    if (++R(Z_CONSUME_FRAC + w) != RD(0xA8D7u + w)) { return; }
    R(Z_CONSUME_FRAC + w) = 0u;
    R(Z_CONSUME + w) = (uint8_t)(R(Z_CONSUME + w) - RD(0xA8DEu + w));
}

/* 5:A8E6 _use_weapons_heavily: Mega Man's throwing pose (on a ladder,
 * the shooting one). */
static void use_weapons_heavily(Mm1lMachine *m)
{
    uint8_t p;
    R(A_OBJ_FRAMESET) = 0u;
    p = R(A_OBJ_POINTER);
    if (p == 9u) {
        R(A_OBJ_TIMER) = 0u;
    } else if (p == 0x15u || p == 0x17u) {
        R(A_OBJ_TIMER) = 0x1Fu;
    } else {
        R(A_OBJ_FLAG) = (uint8_t)((R(A_OBJ_FLAG) & 0xF0u) | 4u);
    }
}

/* 5:A7AF _use_weapons_heavily_common: shot $0C in slot 5 (none out yet):
 * 0; else the ROM pulls its caller's return (1). */
static int use_weapons_heavily_common(Mm1lMachine *m)
{
    if (R(Z_WEAPON_FIRING) != 0u) { return 1; }
    R(Z_WEAPON_FIRING) = (uint8_t)(R(Z_WEAPON) | 0xC0u);
    if (set_weapon_attributes(m, R(0x0C), 5u)) { return 1; }
    R(Z_WEAPON_TIMER) = 0u;
    use_weapons_heavily(m);
    return 0;
}

/* 5:A71E _use_weapons: B -- the weapon's shot, if it has energy
 * ($6B-$71; the Buster always).  1: the ROM left its caller too (the
 * Hyper Bomb's second pass through 5:A7AF). */
int mm1l_use_weapons(Mm1lMachine *m)
{
    uint8_t w = R(Z_WEAPON), x;
    if (w != 0u && R(Z_CONSUME + w) == 0u) { return 0; }
    jump04(m, 0xA737u, w);
    switch (w) {
    case 0u:                                           /* 5:A747 _use_mega_buster: slots 2-4 */
        for (x = 2u; x != 5u; ++x) {
            if (R(A_OBJ_Y + x) == 0xF8u) {
                (void)set_weapon_attributes(m, 4u, x);
                R(A_OBJ_TIMER) = 0x1Fu;
                mm1l_track_queue(m, 0x14u);            /* track_mega_buster */
                R(Z_WEAPON_FIRING) = 0xC0u;
                break;
            }
        }
        return 0;
    case 1u:                                           /* 5:A76D _use_rolling_cutter */
        R(0x0C) = 0x0Eu;
        if (use_weapons_heavily_common(m)) { return 0; }
        R(Z_W_YSPEED_FRAC) = 0x80u;
        R(Z_W_YSPEED) = 2u;
        mm1l_track_queue(m, 0x25u);                    /* track_rolling_cutter */
        calc_weapon_consume(m);
        return 0;
    case 2u:                                           /* 5:A784 _use_ice_slasher */
        R(Z_WEAPON_FIRING) = (uint8_t)(w | 0xC0u);
        if (set_weapon_attributes(m, 5u, 5u)) { return 0; }
        R(A_OBJ_TIMER) = 0x1Fu;
        mm1l_track_queue(m, 0x2Au);                    /* track_ice_slasher */
        calc_weapon_consume(m);
        return 0;
    case 3u:                                           /* 5:A7A1 _use_hyper_bomb */
        R(0x0C) = 0x0Du;
        if (use_weapons_heavily_common(m)) { return 0; }
        R(Z_HB_YSPEED) = 3u;
        calc_weapon_consume(m);
        return use_weapons_heavily_common(m);          /* (falls in again: now firing, it pulls) */
    case 4u:                                           /* 5:A7CD _use_fire_storm */
        R(Z_WEAPON_FIRING) = (uint8_t)(w | 0xC0u);
        if (set_weapon_attributes(m, 0u, 5u)) {
            R(A_OBJ_TIMER) = 0u;
            return 0;
        }
        (void)set_weapon_attributes(m, 1u, 6u);
        R(A_OBJ_TIMER) = 0x1Fu;
        R(Z_WEAPON_TIMER) = 0u;
        mm1l_track_queue(m, 0x2Eu);                    /* track_fire_storm */
        calc_weapon_consume(m);
        return 0;
    case 5u: {                                         /* 5:A7FA _use_thunder_beam: five pieces */
        uint8_t a;
        if (R(Z_WEAPON_FIRING) != 0u) { return 0; }
        R(Z_WEAPON_FIRING) = (uint8_t)(w | 0xC0u);
        for (a = 6u; a != 0x0Du; a = (uint8_t)(R(0x0C) + 1u)) {
            (void)set_weapon_attributes(m, a, (uint8_t)(a - 1u));
        }
        R(Z_WEAPON_TIMER) = 0u;
        R(A_OBJ_TIMER) = 0x1Fu;
        mm1l_track_queue(m, 0x1Eu);                    /* track_thunder_beam */
        calc_weapon_consume(m);
        return 0;
    }
    case 6u: {                                         /* 5:A827 _use_super_arm */
        uint8_t y;
        if (R(Z_WEAPON_FIRING) & 0x40u) {              /* @running: thrown */
            if (R(Z_WEAPON_TIMER) >= 0x10u) { return 0; }
            R(A_OBJ_Y + 5u) = 0xF8u;
            (void)set_weapon_attributes(m, 3u, 5u);
            R(Z_WEAPON_TIMER) = 0x10u;
            use_weapons_heavily(m);
            R(A_OBJ_POINTER + 5u) = RD(0xA888u + R(Z_STAGE));
            calc_weapon_consume(m);
            return 0;
        }
        y = R(Z_SUPER_ARM_INDEX);
        if (y == 0xFFu) {
            R(A_OBJ_TIMER) = 0u;
            return 0;
        }
        R(Z_WEAPON_FIRING) = (uint8_t)(w | 0x80u);     /* the block lifted */
        R(Z_WEAPON_TIMER) = 0u;
        R(A_SB_TYPE + y) = 4u;
        find_replace_special_blockset(m, y);
        mm1l_update_stage_screen(m);
        R(A_OBJ_Y + 5u) = 0xF8u;
        (void)set_weapon_attributes(m, 2u, 5u);
        R(A_OBJ_POINTER + 5u) = RD(0xA888u + R(Z_STAGE));
        return 0;
    }
    default:                                           /* 5:A893 _use_magnet_beam: a platform in 5-9 */
        for (x = 5u; x != 0x0Au; ++x) {
            if (R(A_MAG_TIMER + x) == 0u) { break; }
        }
        if (x == 0x0Au) { return 0; }
        R(A_MAG_LEN) = x;
        (void)set_weapon_attributes(m, 0x0Fu, x);
        R(A_MAG_LEN + x) = 0u;
        R(A_MAG_FRAMESET + x) = 0u;
        R(A_MAG_TIMER + x) = 0x9Cu;
        R(Z_WEAPON_FIRING) = (uint8_t)(w | 0xC0u);
        mm1l_track_queue(m, 0x13u);                    /* track_magnet_beam */
        calc_weapon_consume(m);
        return 0;
    }
}

/* 5:A709 _weapons_trajectory: firing over once slots 2-15 are free. */
static void weapons_trajectory(Mm1lMachine *m)
{
    uint8_t x;
    for (x = 2u; x != 0x10u; ++x) {
        if (R(A_OBJ_Y + x) != 0xF8u) { return; }
    }
    R(Z_WEAPON_FIRING) = 0u;
    R(Z_WEAPON_TIMER) = 0u;
}

/* Mega Man's pose in the air or on a ladder: the throw's (5:A399). */
static int heavily_pose(Mm1lMachine *m)
{
    uint8_t p = R(A_OBJ_POINTER);
    if (p != 9u && p != 0x15u && p != 0x17u) { return 0; }
    R(A_OBJ_POINTER) = 0x6Fu;
    return 1;
}

static void sub16(Mm1lMachine *m, uint16_t lo, uint16_t hi, uint8_t dlo, uint8_t dhi)
{
    unsigned c = (unsigned)R(lo) - dlo;
    R(lo) = (uint8_t)c;
    R(hi) = (uint8_t)(R(hi) - dhi - ((c >> 8) & 1u));
}

/* 5:A393 _rolling_cutter_trajectory: out and up, then homing back to
 * Mega Man (caught within 12). */
static void rolling_cutter_trajectory(Mm1lMachine *m)
{
    unsigned c;
    int cy;
    if (R(Z_WEAPON_TIMER) < 0x0Fu && heavily_pose(m)) { goto cont; }
    R(A_OBJ_TIMER) = 0u;
    if (R(Z_WEAPON_TIMER) < 0x2Au) {
        weapons_trajectory(m);
    cont:
        ++R(Z_WEAPON_TIMER);
        sub16(m, A_OBJ_Y_SPEED_FRAC + 5u, A_OBJ_Y_SPEED + 5u, 0x1Au, 0u);
        return;
    }
    if (R(Z_WEAPON_TIMER) == 0x2Au) {
        R(Z_W_XSPEED_FRAC) = 0x80u;
        R(Z_W_XSPEED) = 2u;
        ++R(Z_WEAPON_TIMER);
    }
    R(A_OBJ_FLAG + 5u) = (uint8_t)(R(A_OBJ_FLAG + 5u) & (uint8_t)~F_RIGHT);
    c = (unsigned)R(A_OBJ_X) - R(A_OBJ_X + 5u);
    R(0x02) = (uint8_t)c;
    c = (unsigned)R(A_OBJ_SCREEN) - R(A_OBJ_SCREEN + 5u) - ((c >> 8) & 1u);
    if (c >> 8) {
        R(0x02) = (uint8_t)((uint8_t)~R(0x02) + 1u);
    } else {
        R(A_OBJ_FLAG + 5u) = (uint8_t)(R(A_OBJ_FLAG + 5u) | F_RIGHT);
    }
    c = (unsigned)R(Z_W_XSPEED_FRAC) + 8u;
    R(Z_W_XSPEED_FRAC) = (uint8_t)c;
    R(0x00) = (uint8_t)c;
    R(Z_W_XSPEED) = (uint8_t)(R(Z_W_XSPEED) + (c >> 8));
    R(0x01) = R(Z_W_XSPEED);
    c = (unsigned)R(A_OBJ_Y + 5u) - R(A_OBJ_Y);
    R(0x03) = (uint8_t)c;
    cy = !(c >> 8);
    mm1l_shoot_with_255fraction_speed(m, 5u, cy);
    if (R(0x03) < 0x0Cu && R(0x02) < 0x0Cu) {
        R(A_OBJ_Y + 5u) = 0xF8u;
        R(Z_WEAPON_FIRING) = 0u;
        return;
    }
    if ((R(Z_W_YSPEED_FRAC) | R(Z_W_YSPEED)) != 0u) {
        sub16(m, Z_W_YSPEED_FRAC, Z_W_YSPEED, 0x20u, 0u);
        sub16(m, A_OBJ_Y_SPEED_FRAC + 5u, A_OBJ_Y_SPEED + 5u, R(Z_W_YSPEED_FRAC), R(Z_W_YSPEED));
    }
    weapons_trajectory(m);
}

/* 5:A465 _hyper_bomb_trajectory: it bursts at $92 (twelve pieces from
 * slot 2), all gone at $A0. */
static void hyper_bomb_trajectory(Mm1lMachine *m)
{
    uint8_t t = ++R(Z_WEAPON_TIMER), x;
    if (t < 0x0Fu && heavily_pose(m)) { return; }
    R(A_OBJ_TIMER) = 0u;
    t = R(Z_WEAPON_TIMER);
    if (t < 0x92u) { weapons_trajectory(m); return; }
    if (t == 0x92u) {
        R(0x0C) = 0x0Bu;
        R(0x0D) = 0x5Fu;
        R(0x0E) = 0u;
        x = 1u;
        do { ++x; } while (mm1l_create_explosion_object(m, x, 5u));
        mm1l_track_queue(m, 0x12u);                    /* track_explosion */
        weapons_trajectory(m);
        return;
    }
    if (t != 0xA0u) { weapons_trajectory(m); return; }
    for (x = 2u; x != 0x10u; ++x) { R(A_OBJ_Y + x) = 0xF8u; }
    R(Z_WEAPON_FIRING) = 0u;
}

/* 5:A4C7 _fire_storm_trajectory: the shield (slot 6) round Mega Man. */
static void fire_storm_trajectory(Mm1lMachine *m)
{
    uint8_t t = ++R(Z_WEAPON_TIMER), x;
    unsigned c;
    if (t == 0x20u) {
        R(A_OBJ_Y + 6u) = 0xF8u;
        R(Z_WEAPON_FIRING) = 0u;
        return;
    }
    x = (uint8_t)(t & 7u);
    R(A_OBJ_Y + 6u) = (uint8_t)(R(A_OBJ_Y) + RD(0xA4FAu + x));
    c = (unsigned)R(A_OBJ_X) + RD(0xA502u + x);
    R(A_OBJ_X + 6u) = (uint8_t)c;
    R(A_OBJ_SCREEN + 6u) = (uint8_t)(R(A_OBJ_SCREEN) + RD(0xA50Au + x) + (c >> 8));
}

/* 5:A512 _thunder_beam_trajectory: each piece on as its frame ends; a
 * Guts block met breaks. */
static void thunder_beam_trajectory(Mm1lMachine *m)
{
    uint8_t x, y;
    unsigned c;
    if (R(Z_WEAPON_TIMER) != 0xFFu && R(Z_WEAPON_TIMER) != 0xFEu) {
        for (x = 5u; x != 0x0Au; ++x) {
            if (R(A_OBJ_FRAMESET + x) != 0u || R(A_OBJ_Y + x) == 0xF8u) { continue; }
            y = (uint8_t)(R(A_OBJ_POINTER + x) - 0x62u);
            R(A_OBJ_POINTER + x) = RD(0xA5B9u + y);
            R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + RD(0xA5B1u + y));
            if (R(A_OBJ_FLAG + x) & F_RIGHT) {
                c = (unsigned)R(A_OBJ_X + x) + RD(0xA5A9u + y);
                R(A_OBJ_X + x) = (uint8_t)c;
                R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) + (c >> 8));
            } else {
                c = (unsigned)R(A_OBJ_X + x) - RD(0xA5A9u + y);
                R(A_OBJ_X + x) = (uint8_t)c;
                R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) - ((c >> 8) & 1u));
            }
        }
        for (x = (uint8_t)((R(Z_NMI_FRAME) & 1u) + 5u); x < 0x0Cu; x = (uint8_t)(x + 2u)) {
            if (R(A_OBJ_Y + x) == 0xF8u) { continue; }
            R(0x0E) = R(A_OBJ_Y + x);
            R(0x0C) = R(A_OBJ_SCREEN + x);
            R(0x0D) = R(A_OBJ_X + x);
            if (mm1l_special_blockset_collision_y(m, R(Z_SPECIAL_BLOCKSET_INDEX), &y) == 0x82u) {
                thunder_beam_special_blockset_collision(m, y);
                return;
            }
        }
    }
    weapons_trajectory(m);
}

/* 5:A5C1 _super_arm_trajectory: the block held over Mega Man, thrown. */
static void super_arm_trajectory(Mm1lMachine *m)
{
    uint8_t p;
    if (R(Z_WEAPON_TIMER) == 0u) {
        ++R(Z_WEAPON_TIMER);
        return;
    }
    if (R(Z_WEAPON_TIMER) < 0x10u) {
        p = R(A_OBJ_POINTER);
        R(A_OBJ_TIMER) = (p == 0x12u || p == 0x13u) ? 0u : 0x2Fu;
        R(A_OBJ_FLAG + 5u) = (uint8_t)((R(A_OBJ_FLAG) & F_RIGHT) | F_COLLIDE_SHOT | F_INVISIBLE);
        R(A_OBJ_SCREEN + 5u) = R(A_OBJ_SCREEN);
        R(A_OBJ_X + 5u) = R(A_OBJ_X);
        R(A_OBJ_Y + 5u) = (uint8_t)(R(A_OBJ_Y) - 0x1Au);
        R(A_OBJ_Y_SPEED_FRAC + 5u) = 0u;
        R(A_OBJ_Y_SPEED + 5u) = 0u;
        return;
    }
    if (R(A_OBJ_POINTER) == 9u && R(Z_WEAPON_TIMER) != 0x1Fu) {
        ++R(Z_WEAPON_TIMER);
        R(A_OBJ_POINTER) = 0x6Fu;
    }
    weapons_trajectory(m);
}

/* 5:A620 _magnet_beam_trajectory: B held, the platform grows (to $41)
 * until it meets the map; each lasts $9C frames. */
static void magnet_beam_trajectory(Mm1lMachine *m)
{
    uint8_t x, a;
    unsigned c;
    R(Z_OBJ_RAM_INDEX) = 5u;
    x = R(A_MAG_LEN);
    if (x != 0u) {
        if (!(R(Z_JOY1) & 0x02u)) { goto not_pressed; }
        R(A_OBJ_TIMER) = 0x1Fu;
        a = R(A_MAG_LEN + x);
        if (a != 0x41u) { ++R(A_MAG_LEN + x); }
        R(0x0C) = (uint8_t)((a << 1) + 0x10u);
        if ((R(0x0C) & 7u) == 0u) { R(0x0C) = (uint8_t)(R(0x0C) + 8u); }
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG) & F_RIGHT);
        if (R(A_OBJ_FLAG + x)) {
            c = (unsigned)R(A_OBJ_X) + R(0x0C);
            R(A_MAGNET_X + x) = (uint8_t)c;
            R(A_MAGNET_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN) + (c >> 8));
        } else {
            c = (unsigned)R(A_OBJ_X) - R(0x0C);
            R(A_MAGNET_X + x) = (uint8_t)c;
            R(A_MAGNET_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN) - ((c >> 8) & 1u));
        }
        R(A_MAGNET_Y + x) = R(A_OBJ_Y);
        if (magnet_beam_object_collision(m, x) == 1u) {
        not_pressed:
            R(A_MAG_LEN) = 0u;
        }
    }
    for (x = 5u; x != 0x10u; ++x) {
        if (x != R(A_MAG_LEN)) {
            if (R(A_MAG_TIMER + x) == 0u) { continue; }
            if (--R(A_MAG_TIMER + x) == 0u) {
                R(A_OBJ_Y + x) = 0xF8u;
                continue;
            }
        }
        R(0x0D) = (uint8_t)((R(A_MAG_LEN + x) & 0x7Cu) << 1);
        R(0x0C) = (uint8_t)(R(0x0D) + 8u);
        c = (unsigned)R(A_MAGNET_X + x) - R(0x0C);
        R(A_OBJ_X + x) = (uint8_t)c;
        R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_MAGNET_SCREEN + x) - ((c >> 8) & 1u));
        a = (uint8_t)(R(A_MAG_FRAMESET + x) << 3);
        if (a == R(0x0D)) {
            R(A_MAG_FRAMESET + x) = 0u;
        } else if (++R(A_MAG_FRAMESET + x) == 0u) {
            R(A_MAG_FRAMESET + x) = 0u;
        }
        c = (unsigned)(uint8_t)((uint8_t)(a << 1) | 8u) + R(A_OBJ_X + x);
        R(A_OBJ_X + x) = (uint8_t)c;
        R(A_OBJ_SCREEN + x) = (uint8_t)(R(A_OBJ_SCREEN + x) + (c >> 8));
        R(A_OBJ_Y + x) = R(A_MAGNET_Y + x);
    }
    for (x = 5u; x != 0x10u; ++x) {
        if (R(A_MAG_TIMER + x) != 0u) { return; }
    }
    R(Z_WEAPON_FIRING) = 0u;
}

/* 5:A35C _run_weapons_trajectory: the weapon's shots' own pass (5:A383
 * by weapon); the Super Arm, not firing, looks for a block. */
void mm1l_run_weapons_trajectory(Mm1lMachine *m)
{
    uint8_t x;
    if (!(R(Z_WEAPON_FIRING) & 0x80u)) {
        if (R(Z_WEAPON) == 6u) { super_arm_special_blockset_collision(m); }
        return;
    }
    R(Z_WEAPON_FIRING) = (uint8_t)(R(Z_WEAPON_FIRING) | 0x40u);
    x = (uint8_t)(R(Z_WEAPON) & 0x3Fu);
    jump04(m, 0xA383u, x);
    switch (x) {
    case 0u: case 2u: weapons_trajectory(m); break;
    case 1u: rolling_cutter_trajectory(m); break;
    case 3u: hyper_bomb_trajectory(m); break;
    case 4u: fire_storm_trajectory(m); break;
    case 5u: thunder_beam_trajectory(m); break;
    case 6u: super_arm_trajectory(m); break;
    case 7u: magnet_beam_trajectory(m); break;
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(5, RD16(0xA383u + (uint8_t)(x << 1))));
        break;
    }
}

/* 7:C9BE _check_collide_megaman / 7:C9C2 _check_collide_megaman_bullet:
 * slot X (if it takes that collision) against the box $00-$03 (left,
 * right, bottom, top) on the camera's screen. */
static int check_collide(Mm1lMachine *m, uint8_t mask, uint8_t x)
{
    uint8_t y, a;
    unsigned s;
    if ((mask & R(A_OBJ_FLAG + x)) == 0u) { return 0; }
    if (R(A_OBJ_Y + x) == 0xF8u) { return 0; }
    y = R(A_OBJ_POINTER + x);
    a = 0u;
    if (y == 0xFFu) {
        y = R(A_OBJ_ID + x);
        R(0x0E) = RD(0xFB38u + y);
        a = RD(0xFC06u + y);
    }
    if (a == 0u) {
        R(0x0E) = RD(0xFAB5u + y);
        a = RD(0xFB83u + y);
    }
    R(0x0D) = a;
    if ((uint8_t)(R(A_OBJ_Y + x) - R(0x0D)) >= R(0x02)) { return 0; }
    if ((uint8_t)(R(A_OBJ_Y + x) + R(0x0D)) < R(0x03)) { return 0; }
    if (m->wide_spawn) {                               /* (wide spawn: 16-bit, a wing object in, the box's 16-bit edges) */
        long d = mm1l_wide_sx(m, x);
        R(0x0C) = (uint8_t)d;
        if (d - R(0x0E) > m->wide_box_r) { return 0; }
        if (d + R(0x0E) < m->wide_box_l) { return 0; }
        return 1;
    }
    s = (unsigned)R(A_OBJ_X + x) - R(Z_SCREEN_X);
    R(0x0C) = (uint8_t)s;
    if ((uint8_t)(R(A_OBJ_SCREEN + x) - R(Z_SCREEN) - ((s >> 8) & 1u)) != 0u) { return 0; }
    if (R(0x0C) < R(0x0E)) { return 0; }
    a = (uint8_t)(R(0x0C) - R(0x0E));
    if (a == R(0x01)) { return 1; }
    if (a > R(0x01)) { return 0; }
    if ((uint8_t)(R(0x0C) + R(0x0E)) < R(0x00)) { return 0; }
    return 1;
}

int mm1l_check_collide_megaman(Mm1lMachine *m, uint8_t x)
{
    return check_collide(m, F_COLLIDE_MM, x);
}

/* 7:C8B2 _check_collision: shot $2F against the boss (his energy less the
 * weapon's damage, 7:FDEE; his star, his blink) or the enemies ($0C the
 * one hit, its flag bit 7): carry set on a hit (the hit's sound; a shot
 * that goes on through keeps flying). */
static int check_collision(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX), y, a;
    if (R(A_OBJ_FLAG + x) & F_INVISIBLE) { return 0; }
    y = R(A_OBJ_POINTER + x);
    R(0x01) = RD(0xFAB5u + y);
    R(0x02) = RD(0xFB83u + y);
    a = R(A_OBJ_Y + x);
    if (a == 0xF8u) { return 0; }
    R(0x03) = (uint8_t)(a - R(0x02));
    R(0x02) = (uint8_t)(R(0x02) << 1);
    R(0x02) = (uint8_t)(R(0x03) + R(0x02));
    if (m->wide_spawn) {                               /* (wide spawn: the shot's box 16-bit) */
        m->wide_box_l = (int16_t)(mm1l_wide_sx(m, x) - R(0x01));
        m->wide_box_r = (int16_t)(m->wide_box_l + 2 * R(0x01));
    }
    R(0x00) = (uint8_t)((uint8_t)(R(A_OBJ_X + x) - R(Z_SCREEN_X)) - R(0x01));
    R(0x01) = (uint8_t)(R(0x01) << 1);
    R(0x01) = (uint8_t)(R(0x00) + R(0x01));
    if (R(Z_BOSS_AI) >= 5u && R(Z_BOSS_INVINC) == 0u && check_collide(m, F_COLLIDE_SHOT, 1u)) {
        unsigned s;
        R(0x0C) = 1u;
        x = (uint8_t)((uint8_t)(R(Z_CURRENT_BOSS) << 3) + R(Z_WEAPON));
        s = (unsigned)R(A_BOSS_HP) - RD(0xFDEEu + x);
        if ((uint8_t)s == 0u || (s >> 8)) {
            R(A_BOSS_HP) = 0u;
            mm1l_boss_death(m);
            return 1;
        }
        R(A_BOSS_HP) = (uint8_t)s;
        if (R(Z_STAGE) != 6u && R(Z_STAGE) != 9u) {
            x = 0x16u;
            if (!mm1l_check_object(m, &x)) {           /* the hit's star over him */
                uint8_t keep = R(Z_OBJ_RAM_INDEX);
                R(Z_OBJ_RAM_INDEX) = 1u;
                mm1l_generate_object_common(m, 1u, x);
                R(A_OBJ_POINTER + x) = 0x19u;
                ++R(A_OBJ_FRAMESET + x);
                mm1l_object_speed_init(m, x, 8u);
                R(A_OBJ_FLAG + x) = 8u;
                R(A_OBJ_Y_SPEED_FRAC + x) = 8u;
                R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) - RD(0xC989u + R(Z_STAGE)));
                R(Z_OBJ_RAM_INDEX) = keep;
            }
        }
        R(Z_BOSS_INVINC) = RD(0xC994u + R(Z_CURRENT_BOSS));
    } else {
        for (x = (uint8_t)((R(Z_NMI_FRAME) & 1u) + 0x10u); x < R(Z_SPRITES_PTR); x = (uint8_t)(x + 2u)) {
            if (R(A_OBJ_FLAG + x) & F_HITTING) { continue; }
            if (check_collide(m, F_COLLIDE_SHOT, x)) { break; }
        }
        if (x >= R(Z_SPRITES_PTR)) { return 0; }
        R(0x0C) = x;
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_HITTING);
    }
    mm1l_track_queue(m, 0x1Bu);                        /* track_enemy_hit */
    x = R(Z_OBJ_RAM_INDEX);
    if (!(R(A_OBJ_FLAG + x) & F_COLLIDE_SHOT)) { R(A_OBJ_Y + x) = 0xF8u; }
    return 1;
}

/* 5:A29C _general_collision: slots X up to $59's end tested. */
static void general_collision(Mm1lMachine *m, uint8_t x, uint8_t end)
{
    R(Z_TILES_ADDRESS) = end;
    do {
        R(Z_OBJ_RAM_INDEX) = x;
        (void)check_collision(m);
        x = (uint8_t)(R(Z_OBJ_RAM_INDEX) + 1u);
    } while (x != R(Z_TILES_ADDRESS));
}

/* 5:A261 _check_weapons_collision: the enemies' hit flags of this frame's
 * half cleared; the weapon's shots tested (5:A288 by weapon). */
void mm1l_check_weapons_collision(Mm1lMachine *m)
{
    uint8_t x;
    for (x = (uint8_t)((R(Z_NMI_FRAME) & 1u) + 0x10u); x < 0x20u; x = (uint8_t)(x + 2u)) {
        R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) & 0x7Fu);
    }
    jump04(m, 0xA288u, R(Z_WEAPON));
    switch (R(Z_WEAPON)) {
    case 0u:                                           /* 5:A298 _mega_buster_collision */
        mm1l_ga_kill_shot(m);                          /* (the win flow's kill harness; off: nothing) */
        general_collision(m, 2u, 5u);
        break;
    case 1u: general_collision(m, 5u, 6u); break;      /* 5:A2AB _rolling_cutter_collision */
    case 2u:                                           /* 5:A2B1 _ice_slasher_collision: freezes */
        R(Z_OBJ_RAM_INDEX) = 5u;
        if (check_collision(m) && R(Z_BOSS_AI) == 0u) { R(A_OBJ_FROZEN + R(0x0C)) = 0xFFu; }
        break;
    case 3u:                                           /* 5:A2C7 _hyper_bomb_collision: the burst */
        if (R(Z_WEAPON_TIMER) >= 0x92u) { general_collision(m, 2u, 0x0Eu); }
        break;
    case 4u: general_collision(m, 5u, 7u); break;      /* 5:A2D4 _fire_storm_collision */
    case 5u:                                           /* 5:A2DA _thunder_beam_collision */
        if (R(Z_WEAPON_TIMER) == 0xFFu) { general_collision(m, 5u, 8u); break; }
        for (x = 5u; x != 0x0Cu; x = (uint8_t)(R(Z_OBJ_RAM_INDEX) + 1u)) {
            uint8_t y, p;
            R(Z_OBJ_RAM_INDEX) = x;
            if (!check_collision(m)) { continue; }
            y = R(0x0C);
            p = R(A_OBJ_POINTER + y);
            if (p < 0x3Fu) { continue; }
            if (p >= 0x48u) {                          /* (a boss's pose: Cut Man's, thrown back) */
                if (p != 0xFFu) { continue; }
                if (R(A_OBJ_ID + y) != 0x11u && R(A_OBJ_ID + y) != 0x1Cu) { continue; }
            }
            recoil_thunder_beam(m);
            R(Z_WEAPON_TIMER) = 0xFEu;
        }
        break;
    case 6u:                                           /* 5:A318 _super_arm_collision */
        for (x = 5u; x != 8u; ++x) {
            R(Z_OBJ_RAM_INDEX) = x;
            if (!check_collision(m)) { x = R(Z_OBJ_RAM_INDEX); continue; }
            x = R(Z_OBJ_RAM_INDEX);
            if (R(A_OBJ_POINTER + x) == RD(0xA888u + R(Z_STAGE))) {
                mm1l_super_arm_collision_common(m, x);
                return;
            }
        }
        break;
    default:                                           /* 5:A35A _magnet_beam_collision */
        break;
    }
}

/* 7:C833 _get_items: item A taken (slot X gone): the score balls, the
 * capsules ($AD for the refill), a 1-up, the Magnet Beam, Wily's
 * teleporter, the heart (the stage won), the Yashichi. */
static void get_items(Mm1lMachine *m, uint8_t a, uint8_t x)
{
    R(A_OBJ_Y + x) = 0xF8u;
    {                                                  /* (the JMP ($04) through 7:C89E) */
        uint16_t h = RD16(0xC89Eu + (uint8_t)((uint8_t)(a - 0x3Cu) << 1));
        R(0x04) = (uint8_t)(h & 0xFFu);
        R(0x05) = (uint8_t)(h >> 8);
    }
    switch ((uint8_t)(a - 0x3Cu)) {
    case 0u:                                           /* score ball */
        if (R(Z_SCORE_BALL) != 99u) { ++R(Z_SCORE_BALL); }
        break;
    case 1u: R(Z_CAPSULE) = 0x82u; return;
    case 2u: R(Z_CAPSULE) = 0x02u; return;
    case 3u: R(Z_CAPSULE) = 0x8Au; return;
    case 4u: R(Z_CAPSULE) = 0x0Au; return;
    case 5u:                                           /* 1-up */
        if (R(Z_1UP) < 99u) { ++R(Z_1UP); }
        mm1l_track_queue(m, 0x32u);
        return;
    case 6u:                                           /* the Magnet Beam */
        R(Z_GOT_WEAPON) = (uint8_t)(R(Z_GOT_WEAPON) | 0x80u);
        R(Z_MAGNET_BEAM) = 0x1Cu;
        break;
    case 7u:                                           /* Wily's teleporter */
        R(Z_SCROLL_END) = 1u;
        R(Z_TELEPORT) = 1u;
        break;
    case 8u:                                           /* the heart: the stage won */
        mm1l_track_queue(m, 0x1Au);
        mm1l_stage_clear(m);
        return;
    case 9u: {                                         /* Yashichi */
        int i;
        for (i = 7; i >= 0; --i) { R(Z_HP + (unsigned)i) = 0x1Cu; }
        break;
    }
    default:
        mm1l_fault(m, MM1L_BANK_ADDR(7, 0xC847));
        return;
    }
    mm1l_track_queue(m, 0x1Au);                        /* track_pickup_ball */
}

/* 5:A18B _check_megaman_damaged: Mega Man's box against the boss (4 of
 * damage) and this frame's half of the enemy slots: an item taken; an
 * enemy's damage (by its id, 7:FE89; the boss's weapons by the boss,
 * 7:FEBB), the knock-back and 111 frames' invincibility, or death. */
void mm1l_check_megaman_damaged(Mm1lMachine *m)
{
    uint8_t x, a;
    unsigned s;
    R(0x00) = (uint8_t)((uint8_t)(R(A_OBJ_X) - R(Z_SCREEN_X)) - 7u);
    R(0x01) = (uint8_t)(R(0x00) + 0x0Eu);
    if (m->wide_spawn) {                               /* (wide spawn: Mega Man's box 16-bit) */
        m->wide_box_l = (int16_t)(mm1l_wide_sx(m, 0u) - 7);
        m->wide_box_r = (int16_t)(m->wide_box_l + 0x0E);
    }
    R(0x03) = (uint8_t)(R(A_OBJ_Y) - 0x0Bu);
    R(0x02) = (uint8_t)(R(0x03) + 0x16u);
    if (R(Z_MM_INVINC) == 0u && R(Z_BOSS_AI) >= 5u && check_collide(m, F_COLLIDE_MM, 1u)) {
        R(0x0C) = 4u;
        a = R(Z_BOSS_OBJ_FLAG);
        goto damaged;
    }
    for (x = (uint8_t)((R(Z_NMI_FRAME) & 1u) + 0x10u); x < R(Z_SPRITES_PTR); x = (uint8_t)(x + 2u)) {
        uint8_t p;
        if (!check_collide(m, F_COLLIDE_MM, x)) { continue; }
        p = R(A_OBJ_POINTER + x);
        if (p == 0xFFu && R(A_OBJ_ID + x) < 0x48u && R(A_OBJ_ID + x) >= 0x3Cu) {
            get_items(m, R(A_OBJ_ID + x), x);
            return;
        }
        if (R(Z_MM_INVINC) != 0u) { continue; }
        if (p != 0xFFu) {
            if (p == 0x27u || p == 0x32u) {
                R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_HITTING);
            } else if (p >= 0x4Cu && p < 0x54u && R(Z_WEAPON) == 1u) {
                recoil_elecman_thunder_beam(m);        /* Elec Man's beam thrown back */
                R(0x0C) = 0x0Au;
                a = (uint8_t)(R(A_OBJ_FLAG + x) ^ F_RIGHT);
                if (a != 0u) { goto damaged; }
                R(A_OBJ_FLAG + x) = (uint8_t)(R(A_OBJ_FLAG + x) | F_HITTING);
            }
            a = RD(0xFEBBu + R(Z_CURRENT_BOSS));       /* @normal_hit */
            if (a == 0u) {
                if (R(Z_BOSS_AI) != 0u) {
                    mm1l_fault(m, MM1L_BANK_ADDR(7, 0xA22D));   /* (the ROM loops) */
                    return;
                }
                a = RD(0xFE89u + R(A_OBJ_ID + x));
            }
        } else if (R(Z_BOSS_AI) != 0u) {
            a = RD(0xFEBBu + R(Z_CURRENT_BOSS));
            if (a == 0u) {
                mm1l_fault(m, MM1L_BANK_ADDR(7, 0xA22D));   /* (the ROM loops) */
                return;
            }
        } else {
            a = RD(0xFE89u + R(A_OBJ_ID + x));
        }
        R(0x0C) = a;
        a = R(A_OBJ_FLAG + x);
        goto damaged;
    }
    return;
damaged:
    R(0x0D) = a;
    s = (unsigned)R(Z_HP) - R(0x0C);
    R(Z_HP) = (uint8_t)s;
    if ((uint8_t)s == 0u || (s >> 8)) {
        R(Z_HP) = 0u;
        mm1l_megaman_death(m);
    }
    R(A_OBJ_FLAG) = (uint8_t)(((R(0x0D) & F_RIGHT) ^ F_RIGHT) | 3u);
    R(Z_MM_INVINC) = 0x6Fu;
}
