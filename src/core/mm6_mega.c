/* mm6_mega.c -- the Mega Game's Mega Man 6 entries.  See mm6_mega.h. */
#include "core/mm6_mega.h"

#include "core/mm6_front.h"
#include "core/mm6_game.h"
#include "core/mm6_objects.h"

#define RD(a)     mm6_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define J(call)   MM6_JSR(m, call)

/* Thread 0 from $CCB1 as mm6_main runs it, the copyright, CAPCOM PRESENTS,
 * the intro and the title left out: the colours, the screen cleared, then
 * (the progress between, as PASS WORD leaves it) $CD24 on -- far $42, dark,
 * the weapons none ($80), $06A1, the lives ($A9), thread 2 stopped: as the
 * stage select ($CD41) finds it. */
static void power_on(Mm6Machine *m, Mm6Regs *r, uint32_t marks)
{
    int x;
    r->a = R(0x2D);
    r->x = m->sp;
    r->y = 0u;
    R(0x06AC) = 2u;
    R(0xDF) = 0xC3u;
    R(0xE0) = 1u;
    J(mm6_palette(m, 0x4Bu, r->x, r->y));
    J(mm6_fade_out(m));
    J(mm6_nt_clear(m));
    r->x = 0u;
    r->y = 0u;
    for (x = 0; x < 4; ++x) { R(0x0692u + (unsigned)x) = (uint8_t)(marks >> (8 * x)) & 7u; }
    R(0x0696) = (uint8_t)((marks >> 31) & 1u);
    mm6_far(m, 0xCD24u, r);
    J(mm6_fade_out(m));
    J(mm6_draw_sprites(m, r));
    for (x = 9; x >= 0; --x) { R(0x0688u + (unsigned)x) = 0x80u; }
    R(0x06A1) = 0u;
    R(0xA9) = 2u;
    r->y = 2u;
    mm6_thread_kill(m, 2u);
}

int mm6_mega_start(Mm6Machine *m, int kind, uint8_t stage, uint32_t marks, uint8_t castle)
{
    Mm6Regs r;
    m->mega = 1;
    m->mega_result = MM6_MEGA_NONE;
    if (kind == MM6_MEGA_KIND_CASTLE) {               /* all eight's first marks: the select goes to the map */
        uint8_t y, n = 0u;
        for (y = 0u; y < 8u; ++y) {
            unsigned b = (unsigned)RD(0xF6AFu + y) * 8u;
            marks |= (uint32_t)RD(0xF6B7u + y) << b;
        }
        while (n < 8u && (castle & (1u << n))) { ++n; }
        power_on(m, &r, marks);
        R(0x51) = (uint8_t)(8u + (n < 8u ? n : 7u));
    } else {
        unsigned c;
        if (stage > 7u) { return -1; }
        for (c = 0u; c < 9u && RD(0xF22Eu + ((c / 3u) << 2) + (c % 3u)) != stage; ++c) { }   /* his cell ($F22E) */
        if (c == 9u) { return -1; }
        power_on(m, &r, marks);
        R(0x51) = 0u;
        m->mega = 2 + (int)c;
    }
    if (m->faults || mm6_front_select(m, &r) < 0 || m->faults) { m->mega = 1; return -1; }
    m->mega = 1;
    return R(0x51);
}

void mm6_mega_run(Mm6Machine *m)
{
    Mm6Regs r;
    r.a = 0u;
    r.x = 0u;
    r.y = 0u;
    for (;;) {
        if (mm6_stage_main(m, &r) < 0 || m->faults || m->mega_result != MM6_MEGA_NONE) { break; }
        r.y = 2u;                                     /* $CD41: a castle stage won, its map next */
        mm6_thread_kill(m, 2u);
        if (mm6_front_select(m, &r) < 0 || m->faults) { break; }
    }
    if (m->mega_result == MM6_MEGA_ENDING) { m->faults = 0u; }   /* (the RESET after the credits: the end) */
}

uint8_t mm6_mega_beaten(const Mm6Machine *m)
{
    Mm6Machine *mm = (Mm6Machine *)m;                 /* (RD reads the ROM's tables only) */
    uint8_t y, b = 0u;
    for (y = 0u; y < 8u; ++y) {
        if (m->ram[0x0692u + mm6_rd(mm, (uint16_t)(0xF6AFu + y))] & mm6_rd(mm, (uint16_t)(0xF6B7u + y))) { b |= (uint8_t)(1u << y); }
    }
    return b;
}

uint32_t mm6_mega_marks(const Mm6Machine *m)
{
    uint32_t w = m->ram[0x0696] ? 0x80000000u : 0u;
    unsigned x;
    for (x = 0u; x < 4u; ++x) { w |= (uint32_t)(m->ram[0x0692u + x] & 7u) << (8u * x); }
    return w;
}

uint8_t mm6_mega_castle(const Mm6Machine *m)
{
    uint8_t s = m->ram[0x51];
    if (s < 8u) { return 0u; }
    s = (uint8_t)(s - 8u);
    return s >= 8u ? 0xFFu : (uint8_t)((1u << s) - 1u);
}

int mm6_mega_select_picture(Mm6Machine *m, uint32_t marks)
{
    Mm6Regs r;
    m->mega = 1;
    m->mega_picture = 1;
    power_on(m, &r, marks);
    R(0x51) = 0u;
    (void)mm6_front_select(m, &r);
    m->mega_picture = 0;
    return 0;
}

/* ---- the Boss Gauntlet's (mm6_mega.h) ---------------------------------------- */

/* The boss rooms' screens ($57), by stage (mm6_game.c's k_boss_rooms). */
static const uint8_t k_gauntlet_room[8] = { 0x18u, 0x15u, 0x17u, 0x17u, 0x17u, 0x17u, 0x17u, 0x1Au };

int mm6_gauntlet_start(Mm6Machine *m, uint8_t stage, uint8_t hp)
{
    Mm6Regs r;
    if (stage > 7u || hp < 1u || hp > 28u) { return -1; }
    m->mega = 1;
    m->mega_result = MM6_MEGA_NONE;
    m->boss_room = 1u;
    m->start_hp = hp;
    power_on(m, &r, 0x80000000u);                     /* the Energy Balancer; none beaten */
    R(0x51) = stage;                                  /* (the select's pick, its show left out) */
    if (m->faults) { return -1; }
    return R(0x51);
}

uint8_t mm6_gauntlet_hp(const Mm6Machine *m)
{
    uint8_t v = m->ram[0x03E5];
    if (m->mega_result == MM6_MEGA_WON && m->won_hp != 0u) { v = (uint8_t)(m->won_hp - 1u); }   /* (his object gone as he left) */
    return (v & 0x80u) ? 0u : (uint8_t)(v >= 0x1Bu ? 28u : v + 1u);
}

uint8_t mm6_gauntlet_boss_hp(const Mm6Machine *m)
{
    uint8_t v = m->ram[0x03ED];
    if (m->ram[0x0642] != 1u || (v & 0x80u)) { return 0u; }
    return (uint8_t)(v >= 0x1Bu ? 28u : v + 1u);
}

int mm6_gauntlet_in_boss_room(const Mm6Machine *m)
{
    uint8_t st = m->ram[0x51];
    return st < 8u && m->ram[0x57] == k_gauntlet_room[st];
}
