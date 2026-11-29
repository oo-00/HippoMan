/* mm4_mega.c -- the Mega Game's MM4 entries.  See mm4_mega.h.  The core's
 * hooks are flag checks (m->mega, m->mega_picture, m->kill_boss): mm4_game.c
 * (a Robot Master won, the kill), mm4_after.c (GAME OVER's STAGE SELECT),
 * mm4_ending.c (Start in the last scene), mm4_front.c (the picture). */
#include "core/mm4_mega.h"

#include "core/mm4_front.h"
#include "core/mm4_game.h"
#include "core/mm4_password.h"

#define R(a)      m->ram[(a) & 0x7FFu]

/* $C50C to the front end's start ($800C's first lines): thread 1, the
 * banks; the screens after draw from scratch. */
static void mega_power_on(Mm4Machine *m)
{
    mm4_wr(m, 0x2000u, R(0xFF));
    mm4_thread_wait(m);
    R(0xE4) = 0x88u;
    R(0xF1) = 0x88u;
    mm4_thread1_create(m);
    R(0x9B) = 1u;
    R(0xF5) = 0x39u;
    mm4_bankswitch(m);
    R(0x22) = 0x10u;
    R(0xF6) = 0x30u;
    mm4_bankswitch(m);
}

/* The progress as a password leaves it ($97E1): $B0-$BF, $A9, $AA. */
static void mega_progress(Mm4Machine *m, uint8_t beaten, uint32_t weapons, uint8_t castle)
{
    unsigned i;
    weapons = (weapons & MM4_MEGA_WEAPON_MASK) | 2u;   /* (the Coil: always his) */
    R(0xB0) = 0x9Cu;
    for (i = 1u; i < 0x10u; ++i) { R(0xB0u + i) = ((weapons >> i) & 1u) ? 0x9Cu : 0u; }
    R(0xA9) = beaten;
    R(0xAA) = castle;
}

int mm4_mega_start(Mm4Machine *m, int kind, uint8_t stage, uint8_t beaten, uint32_t weapons, uint8_t castle)
{
    m->mega = 1;
    m->mega_result = MM4_MEGA_NONE;
    mega_power_on(m);
    mega_progress(m, beaten, weapons, kind == MM4_MEGA_KIND_CASTLE ? castle : 0u);
    if (m->faults) { return -1; }
    if (kind == MM4_MEGA_KIND_CASTLE) {                /* $80FE: the castle's screen, its next stage */
        R(0xA9) = 0xFFu;
        R(0x22) = 8u;
        return m->faults ? -1 : mm4_castle(m);
    }
    if (stage > 7u) { return -1; }
    R(0x22) = stage;                                   /* the select's pick */
    mm4_sfx(m, 0x2Au);
    mm4_front_boss_intro(m);
    return m->faults ? -1 : R(0x22);
}

void mm4_mega_run(Mm4Machine *m)
{
    mm4_game_stages(m);
}

uint8_t mm4_mega_beaten(const Mm4Machine *m) { return m->ram[0xA9]; }
uint8_t mm4_mega_castle(const Mm4Machine *m) { return m->ram[0xAA]; }

uint32_t mm4_mega_weapons(const Mm4Machine *m)
{
    uint32_t w = 0u;
    unsigned i;
    for (i = 1u; i < 0x10u; ++i) {
        if (m->ram[0xB0u + i] & 0x80u) { w |= 1u << i; }
    }
    return w & MM4_MEGA_WEAPON_MASK;
}

int mm4_mega_select_picture(Mm4Machine *m, uint8_t beaten)
{
    m->mega = 1;
    m->mega_picture = 1;
    mega_power_on(m);
    mega_progress(m, beaten, 0u, 0u);
    (void)mm4_front_select(m);
    m->mega_picture = 0;
    return m->faults ? -1 : 0;
}

/* ---- the Boss Gauntlet (docs/BOSS_GAUNTLET_PLAN.md) --------------------------------------- */

int mm4_gauntlet_start(Mm4Machine *m, uint8_t stage, uint8_t hp)
{
    if (stage > 7u || hp < 1u || hp > 28u) { return -1; }
    m->mega = 1;
    m->mega_result = MM4_MEGA_NONE;
    m->boss_room = 1;                                  /* every stage start in his room (mm4_game.c) */
    m->boss_room_hp = hp;
    mega_power_on(m);
    mega_progress(m, 0u, MM4_MEGA_WEAPON_MASK, 0u);    /* every weapon, Rush, the Wire, the Balloon full */
    if (m->faults) { return -1; }
    R(0x22) = stage;                                   /* no show: the stage start draws from scratch */
    return m->faults ? -1 : R(0x22);
}

uint8_t mm4_gauntlet_hp(const Mm4Machine *m)
{
    uint8_t v = (uint8_t)(m->ram[0xB0] & 0x7Fu);
    return v > 28u ? 28u : v;
}

uint8_t mm4_gauntlet_boss_hp(const Mm4Machine *m)
{
    uint8_t v = m->ram[0xBF];
    if (!(m->ram[0x0132] & 0x80u)) { return 0u; }      /* his bar not up yet */
    return v > 28u ? 28u : v;
}

int mm4_gauntlet_in_boss_room(const Mm4Machine *m)
{
    uint8_t s = m->ram[0x22];
    return s < 8u && m->ram[0xF9] == mm4_boss_room_screen(s) && (m->ram[0x2B] & 0x0Fu) == mm4_boss_room_room(s);
}

int mm4_gauntlet_dead(const Mm4Machine *m)
{
    return m->ram[0x30] == 7u;
}

