/* mm1l_mega.c -- the host's entries into the lifted Mega Man 1 (see
 * mm1l_mega.h; docs/MM1_LIFT_PLAN.md, L5). */
#include <string.h>

#include "core/mm1l_mega.h"
#include "core/mm1l_audio.h"

#define PRG7(m, cpu) ((m)->prg[7u * 0x4000u + (unsigned)(cpu) - 0xC000u])
#define PRG6(m, cpu) ((m)->prg[6u * 0x4000u + (unsigned)(cpu) - 0x8000u])

uint8_t mm1l_mega_got(const Mm1lMachine *m, uint8_t beaten)
{
    uint8_t got = 0u;
    unsigned i;
    for (i = 0u; i < 6u; ++i) {
        if (beaten & (1u << i)) { got = (uint8_t)(got | PRG7(m, 0xC148u + i)); }   /* 7:C148 got_weapon_table */
    }
    if (beaten & 0x10u) { got = (uint8_t)(got | 0x01u); }   /* the Magnet Beam: Elec Man's stage */
    return got;
}

int mm1l_mega_start(Mm1lMachine *m, int stage, uint8_t beaten)
{
    if (stage < 0 || stage > 6) { return -1; }
    m->mega = 1;
    m->mega_result = MM1L_MEGA_NONE;
    m->mega_pick = stage;
    m->mega_got = mm1l_mega_got(m, beaten);
    if (stage == 6) { m->mega_got = (uint8_t)(m->mega_got | 0x7Fu); }   /* (Wily's: every weapon) */
    return stage;
}

void mm1l_mega_run(Mm1lMachine *m)
{
    mm1l_main(m);
}

uint8_t mm1l_mega_beaten(const Mm1lMachine *m)
{
    uint8_t s = m->ram[0x31];
    return (m->mega_result == MM1L_MEGA_WON && s < 6u) ? (uint8_t)(1u << s) : 0u;
}

int mm1l_mega_select_picture(Mm1lMachine *m, uint8_t beaten, uint8_t col[7], uint8_t row[7])
{
    unsigned c;
    m->mega_picture = 1;
    m->mega_got = mm1l_mega_got(m, beaten);
    mm1l_main(m);
    (void)mm1l_audio_apu_drain(NULL, NULL, 0u);
    for (c = 0u; c < 7u; ++c) {
        unsigned at = PRG6(m, 0xBE87u + c * 2u) | (unsigned)PRG6(m, 0xBE88u + c * 2u) << 8;
        col[c] = (uint8_t)((at - 0x2000u) & 31u);
        row[c] = (uint8_t)((at - 0x2000u) >> 5);
    }
    return m->mega_result == MM1L_MEGA_NONE && m->faults == 0u ? 0 : -1;
}

void mm1l_boss_room_setup(uint8_t *prg_rw, int stage)
{
    mm1l_prg_start_seg(prg_rw, stage, mm1l_boss_segment(prg_rw, stage), 0, 148);
}

int mm1l_gauntlet_start(Mm1lMachine *m, uint8_t *prg_rw, uint8_t stage, uint8_t hp)
{
    if (stage > 5u || hp < 1u || hp > 28u) { return -1; }
    if (m->prg != prg_rw) { memcpy(prg_rw, m->prg, MM1L_PRG_SIZE); }
    mm1l_boss_room_setup(prg_rw, stage);
    m->prg = prg_rw;
    m->rom.prg = prg_rw;
    m->mega = 1;
    m->gauntlet = 1;
    m->mega_result = MM1L_MEGA_NONE;
    m->mega_pick = stage;
    m->mega_got = 0x7Fu;                               /* every weapon (full: the select's refill) */
    m->knob_ckpt = 1;                                  /* the patched checkpoint (MM1_START_SEG's) */
    m->knob_boss_room = hp;
    return stage;
}

uint8_t mm1l_gauntlet_hp(const Mm1lMachine *m)
{
    uint8_t v = m->ram[0x6A];
    return v > 28u ? 28u : v;
}

uint8_t mm1l_gauntlet_boss_hp(const Mm1lMachine *m)
{
    uint8_t v = m->ram[0x06C1];
    if (m->ram[0x3E] < 2u) { return 0u; }              /* (his bar not up yet) */
    return v > 28u ? 28u : v;
}

int mm1l_gauntlet_in_boss_room(const Mm1lMachine *m)
{
    return m->ram[0x3E] != 0u;
}

int mm1l_gauntlet_dead(const Mm1lMachine *m)
{
    return m->dying;
}
