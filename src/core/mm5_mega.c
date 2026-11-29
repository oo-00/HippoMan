/* mm5_mega.c -- the Mega Game's Mega Man 5 entries.  See mm5_mega.h. */
#include "core/mm5_mega.h"

#include "core/mm5_castle.h"
#include "core/mm5_front.h"
#include "core/mm5_game.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $DDE8's start (slot 1, the stage's place 0, banks $17/$0C), then what
 * bank $17's $178029 does before the copyright and again before the title:
 * the objects and OAM cleared, dark, the state cleared, mirroring 1,
 * rendering on as the title leaves it. */
static void power_on(Mm5Machine *m)
{
    R(0xA1) = 0x40u;
    R(0x96) = 1u;
    mm5_slot1_create(m);
    R(0xF9) = 0u;
    R(0x29) = 0u;
    R(0x0330) = 0u;
    R(0x0348) = 0u;
    R(0x0378) = 0u;
    R(0x0390) = 0u;
    R(0x95) = 0u;
    R(0xF5) = 0x17u;
    R(0xF6) = 0x0Cu;
    mm5_bankswitch(m);
    mm5_music(m, 0xF0u, 4u);
    mm5_fade_out(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    mm5_mirroring(m, 1u);
    mm5_render_on(m);                                 /* (the title's, its screen left out) */
}

/* As MM5's password leaves it ($178700 on): $6E and $67, each weapon owned
 * full, $6D (all eight letters: Beat). */
static void progress(Mm5Machine *m, uint8_t beaten, uint32_t weapons, uint8_t castle)
{
    unsigned i;
    R(0x6E) = beaten;
    R(0x67) = beaten;
    R(0x6F) = castle;
    for (i = 0u; i < 12u; ++i) { R(0xB1u + i) = (weapons >> i) & 1u ? 0x9Cu : 0u; }
    R(0xBA) = 0x9Cu;                                  /* (Rush Coil: always his, as at reset) */
    R(0xB0) = 0x9Cu;
    R(0x6D) = (uint8_t)(weapons >> 16);
    if (R(0x6D) == 0xFFu) { R(0xBC) = 0x9Cu; }
}

int mm5_mega_start(Mm5Machine *m, int kind, uint8_t stage, uint8_t beaten, uint32_t weapons, uint8_t castle)
{
    m->mega = 1;
    m->mega_result = MM5_MEGA_NONE;
    power_on(m);
    progress(m, beaten, weapons, castle);
    if (kind == MM5_MEGA_KIND_CASTLE) {               /* the centre cell picked ($1781CD): the map */
        R(0x6E) = 0xFFu;
        R(0x67) = 0xFFu;
        mm5_sfx(m, 0x28u, 0xFFu);
        if (m->castle <= 0 && (castle & 0x0Fu) == 0x0Fu) { mm5_castle_wily_map(m); }
        else { mm5_castle_map(m); }
        return m->faults ? -1 : R(0x26);
    }
    if (stage > 7u) { return -1; }
    {                                                 /* his cell: $8DA4's */
        unsigned c;
        for (c = 0u; c < 9u && RD(0x8DA4u + c) != stage; ++c) { }
        if (c == 9u) { return -1; }
        m->mega = 2 + (int)c;
    }
    if (mm5_front_select(m) < 0 || m->faults) { m->mega = 1; return -1; }
    return R(0x26);
}

void mm5_mega_run(Mm5Machine *m)
{
    mm5_main_stage(m);
}

uint8_t mm5_mega_beaten(const Mm5Machine *m) { return m->ram[0x6E]; }

uint32_t mm5_mega_weapons(const Mm5Machine *m)
{
    uint32_t w = (uint32_t)m->ram[0x6D] << 16;
    unsigned i;
    for (i = 0u; i < 12u; ++i) { if (m->ram[0xB1u + i] & 0x80u) { w |= 1u << i; } }
    return w;
}

uint8_t mm5_mega_castle(const Mm5Machine *m) { return m->ram[0x6F]; }

int mm5_mega_select_picture(Mm5Machine *m, uint8_t beaten)
{
    m->mega = 1;
    m->mega_picture = 1;
    power_on(m);
    progress(m, beaten, 0u, 0u);
    (void)mm5_front_select(m);
    m->mega_picture = 0;
    return 0;
}

/* ---- the boss gauntlet (docs/BOSS_GAUNTLET_PLAN.md) ---------------------------------- */

int mm5_gauntlet_start(Mm5Machine *m, uint8_t stage, uint8_t hp)
{
    if (stage > 7u) { return -1; }
    m->mega = 1;
    m->mega_result = MM5_MEGA_NONE;
    m->boss_room = 1;
    m->start_hp = hp == 0u ? 0 : (hp > 28u ? 28 : (int)hp);
    power_on(m);
    progress(m, 0u, 0xFF0FFFu, 0u);                  /* every weapon, Rush, Beat: all full */
    /* No select and no show: the stage's start leaves nothing of theirs
     * but the random number ($E4-$E7), the frame count ($92), the sound
     * ring's indexes and the audio's work RAM, and hidden OAM entries'
     * tiles ($0200.. with Y $F8) -- compared in the lift against the
     * select's path (his bit set for the pick, so no show, then cleared). */
    R(0x26) = stage;                                  /* the select's pick ($1781CD) */
    R(0x6C) = stage;
    return m->faults ? -1 : R(0x26);
}

uint8_t mm5_gauntlet_hp(const Mm5Machine *m) { return (uint8_t)(m->ram[0xB0] & 0x7Fu); }

uint8_t mm5_gauntlet_boss_hp(const Mm5Machine *m)
{
    uint8_t v;
    if (!(m->ram[0x2F] & 0x80u)) { return 0u; }
    v = m->ram[0x0450u + (m->ram[0x56] & 0x1Fu)];
    return v > 28u ? 28u : v;
}

int mm5_gauntlet_in_boss_room(const Mm5Machine *m)
{
    uint8_t st = m->ram[0x26];
    return st < 8u && m->ram[0xF9] == mm5_boss_rooms[st][0] && (m->ram[0x29] & 0x1Fu) == mm5_boss_rooms[st][1];
}
