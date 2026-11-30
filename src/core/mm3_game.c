/* mm3_game.c -- Mega Man 3's game.  See mm3_game.h; labels are MM3's
 * addresses (tools/mm3_dis.py -:C8F7). */
#include "core/mm3_game.h"

#include "core/mm3_enemies.h"
#include "core/mm3_front.h"
#include "core/mm3_menu.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_player.h"
#include "core/mm3_scene.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZSTAGE     0x22u
#define ZFRAME95   0x95u
#define ZOAM       0x97u

#define T_STAGE_MUSIC   0xCD0Cu
#define T_PAUSE_OK      0xCD1Eu
#define T_READY_OAM     0xCCF8u

/* ---- small fixed-bank routines ------------------------------------------------------ */

/* LC798: the fade the level specials ask for ($1C: on, $1D level, $1E step). */
static void special_fade(Mm3Machine *m)
{
    int y;
    if (R(0x1Cu) == 0u || (R(ZFRAME95) & 3u) != 0u) { return; }
    for (y = 0x1F; y >= 0; --y) { R(acurrent_background_palette + (unsigned)y) = R(0x0620u + (unsigned)y); }
    for (y = 0x0F; y >= 0; --y) {
        uint8_t v = (uint8_t)(R(acurrent_background_palette + (unsigned)y) - R(0x1Du));
        R(acurrent_background_palette + (unsigned)y) = (v & 0x80u) ? 0x0Fu : v;
    }
    R(zpalette_update_flag) = 0xFFu;
    R(0x1Du) = (uint8_t)(R(0x1Du) + R(0x1Eu));
    if (R(0x1Du) != 0xF0u) {
        if (R(0x1Du) != 0x50u) { return; }
        if (++R(0x71u) != 0u) { R(0x1Cu) = 0u; return; }
    }
    R(0x72u) = 0u;
    R(0x1Cu) = 0u;
}

/* LC7FB: the random number, $E4-$E7 shifted right, bit 1 of $E4 and $E5
 * XOR'd in. */
static void random_step(Mm3Machine *m)
{
    int c = ((R(0xE4u) ^ R(0xE5u)) & 2u) != 0u;
    unsigned x;
    R(z00) = (uint8_t)(R(0xE4u) & 2u);
    for (x = 0u; x < 4u; ++x) {
        int out = R(0xE4u + x) & 1u;
        R(0xE4u + x) = (uint8_t)((R(0xE4u + x) >> 1) | (c << 7));
        c = out;
    }
}

/* ---- bank $09: the stages' specials -------------------------------------------------- */

/* $8332: the blocks that come and go -- Magnet Man's stage past screen $0C
 * (by his x: which set) and Wily 1's screen $0D; elsewhere the timers
 * reset.  A set's blocks (anim $2C, platforms) appear together every 60
 * frames, the sets in turn. */
static void special_8332(Mm3Machine *m)
{
    uint8_t y, x = 0x0Fu;
    if (R(ZSTAGE) == 0x0Cu) {
        if (R(0xF9u) != 0x0Du) { goto reset; }
        y = 4u;
    } else {
        if (R(ZSTAGE) != 0x01u || R(0x0380u) < 0x0Cu) { goto reset; }
        for (y = 0u; ; ++y) {
            unsigned lo, hi;
            if (y == 4u) { return; }
            lo = (unsigned)R(0x0360u) - RD(0x83E6u + y);
            hi = (unsigned)R(0x0380u) - RD(0x83EAu + y) - ((lo >> 8) & 1u);
            if (hi > 0xFFu) { break; }
        }
    }
    if (y != R(0x64u)) {
        R(0x64u) = y;
        R(0x65u) = 0x3Cu;
        R(0x67u) = 0u;
        R(0x66u) = RD(0x83F3u + y);
    }
    if (--R(0x65u) != 0u) { return; }
    R(z00) = RD(0x83F8u + R(0x66u));
    ++R(0x66u);
    do {
        (void)mm3_free_slot_x(m, &x);                 /* (no test: none free -> slot $0F) */
        mm3_set_anim(m, x, 0x2Cu);
        R(0x0300u + x) = 0x80u;
        R(0x0580u + x) = 0x9Au;
        R(0x0320u + x) = 0u;
        R(0x03E0u + x) = 0u;
        R(0x0480u + x) = 0x17u;
        y = R(0x66u);
        R(0x0360u + x) = RD(0x83F8u + y);
        R(0x0380u + x) = RD(0x8430u + y);
        R(0x03C0u + x) = RD(0x8468u + y);
        ++R(0x66u);
    } while ((int8_t)--R(z00) >= 0);
    (void)mm3_sfx_queue(m, 0x23u, x);
    R(0x65u) = 0x3Cu;
    y = R(0x64u);
    if (++R(0x67u) == RD(0x83EEu + y)) {
        R(0x67u) = 0u;
        R(0x66u) = RD(0x83F3u + y);
    }
    return;
reset:
    R(0x65u) = 0x3Cu;
    R(0x64u) = 0u;
    R(0x67u) = 0u;
    R(0x66u) = 0u;
}

/* $84A0: Wily 4's teleporter room (stage $0F, screen 8): while slot $1F
 * is free, a teleporter ($EB) in slot $18+y for each boss not yet beaten
 * ($6E's bits, the top one first) -- places from $8500/$8508/$8510. */
static void special_84a0(Mm3Machine *m)
{
    int y;
    if (R(ZSTAGE) != 0x0Fu || R(0xF9u) != 0x08u || (R(0x031Fu) & 0x80u) || R(0x30u) == 0x11u) { return; }
    R(z00) = R(0x6Eu);
    for (y = 7; y >= 0; --y) {
        unsigned c = R(z00) & 0x80u;
        R(z00) = (uint8_t)(R(z00) << 1);
        if (c) { continue; }
        R(0x0318u + (unsigned)y) = 0x80u;
        R(0x0598u + (unsigned)y) = 0x90u;
        R(0x0338u + (unsigned)y) = 0xEBu;
        R(0x05D8u + (unsigned)y) = 0x67u;
        R(0x05F8u + (unsigned)y) = 0u;
        R(0x05B8u + (unsigned)y) = 0u;
        R(0x03F8u + (unsigned)y) = 0u;
        R(0x0498u + (unsigned)y) = 0x0Bu;
        R(0x0398u + (unsigned)y) = R(0xF9u);
        R(0x0378u + (unsigned)y) = RD(0x8500u + (unsigned)y);
        R(0x03D8u + (unsigned)y) = RD(0x8508u + (unsigned)y);
        R(0x04D8u + (unsigned)y) = RD(0x8510u + (unsigned)y);
    }
}

/* $853F: palette animation x ($0100/$0104/$0108/$010C). */
static void palette_step(Mm3Machine *m, uint8_t x)
{
    uint8_t y = RD(0x8600u + R(0x0108u + x)), a, i;
    a = R(0x010Cu + x);
    ++R(0x010Cu + x);
    if (a != RD(0x860Fu + y)) { return; }
    R(0x010Cu + x) = 0u;
    a = R(0x0104u + x);
    ++R(0x0104u + x);
    if (a == RD(0x860Eu + y)) { R(0x0104u + x) = 0u; }
    x = (uint8_t)(y + R(0x0104u + x));
    a = RD(0x8611u + x);
    {
        unsigned t = (unsigned)a << 1;                /* ASL / ADC: x3, the ASL's carry in */
        x = (uint8_t)((t & 0xFFu) + a + ((t >> 8) & 1u));
    }
    y = RD(0x8610u + y);
    for (i = 3u; i != 0u; --i) {
        R(acurrent_background_palette + y) = RD(0x858Eu + x);
        R(0x0620u + y) = RD(0x858Eu + x);
        ++y;
        ++x;
    }
    ++R(0x11u);
}

/* $8518: the palette animations, unless a fade holds them. */
static void special_8518(Mm3Machine *m)
{
    if ((R(0x72u) | R(0x1Cu)) != 0u) { return; }
    R(0x10u) = 3u;
    R(0x11u) = (uint8_t)(R(zpalette_update_flag) & 1u);
    R(zpalette_update_flag) = 0u;
    do {
        uint8_t x = R(0x10u);
        if (R(0x0100u + x) & 0x80u) { palette_step(m, x); }
    } while ((int8_t)--R(0x10u) >= 0);
    R(zpalette_update_flag) = R(0x11u);
}

/* $80ED: four of the big snake's slots' heights ($03C0+x), by $57. */
static void snake_heights(Mm3Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)((R(0x57u) & 3u) << 2), n;
    for (n = 0u; n < 4u; ++n) { R(0x03C0u + (uint8_t)(x + n)) = RD(0x814Du + (unsigned)(y + n)); }
    R(z00) = 0u;
}

/* $801B: Snake Man's (stage 5, screens 5 and $0E): the big snake's body
 * drawn a step every 8 frames; once it is beaten ($55), the blocks it
 * leaves.  Elsewhere its state resets. */
static void special_801b(Mm3Machine *m)
{
    uint8_t a, x, y, n;
    if (R(ZSTAGE) != 0x05u || (R(0xF9u) != 0x05u && R(0xF9u) != 0x0Eu)) {
        R(0x56u) = 0u;
        R(0x57u) = 0u;
        R(0x55u) = 0u;
        return;
    }
    R(zbank_data_2_undo) = 0x05u;
    mm3_bankswitch(m);
    if (R(0x55u) != 0u) {                             /* @815D */
        a = (uint8_t)(R(0x55u) & 0x0Fu);
        if (a >= 8u) { return; }
        R(0x28u) = RD(0x81B2u + a);
        R(0x10u) = 0u;
        mm3_draw_block_row(m, 0x1Eu);
        if (!mm3_free_slot_y(m, &y)) {
            mm3_spawn_child(m, 0u, y, 0x71u);
            R(0x0320u + y) = 0x19u;
            R(0x0500u + y) = 0u;
            R(0x0480u + y) = 0u;
            R(0x0380u + y) = R(0x0380u);
            x = (uint8_t)(R(0x55u) & 7u);
            R(0x03C0u + y) = RD(0x81BAu + x);
            R(0x0360u + y) = RD(0x81C2u + x);
            if ((R(0x55u) & 3u) == 0u) { (void)mm3_sfx_queue(m, 0x27u, x); }
        }
        ++R(0x55u);
        return;
    }
    a = (uint8_t)(R(0x56u)++ & 7u);
    if (a == 1u) {                                    /* @804E: the rows a column on */
        for (x = 0u, n = 6u; n != 0u; --n, x = (uint8_t)(x + 0x0Bu)) {
            R(0x0781u + x) = (uint8_t)(R(0x0781u + x) + 8u);
        }
        R(z00) = 0u;
        R(zscreen_update_flag) = 0xFFu;
        snake_heights(m, 0x18u);
        ++R(0x57u);
        return;
    }
    if (a != 0u) { return; }
    for (x = 0u, y = 0u; y < 6u; ++y, x = (uint8_t)(x + 0x0Bu)) {   /* @8072 */
        R(0x0780u + x) = RD(0x8141u + y);
        R(0x0781u + x) = (uint8_t)(RD(0x8147u + y) + R(z00));
        R(0x0782u + x) = 7u;
    }
    for (R(z02) = 0u; R(z02) != 4u; ++R(z02)) {
        y = R(z02);
        R(z00) = (uint8_t)(RD(0x8135u + (R(0x57u) & 3u)) + RD(0x8139u + y));
        x = RD(0x813Du + y);
        for (R(z01) = 3u; R(z01) != 0u; --R(z01)) {
            y = RD(0x8105u + R(z00));
            R(0x0783u + x) = RD(0xBB00u + y);
            R(0x0784u + x) = RD(0xBC00u + y);
            R(0x078Eu + x) = RD(0xBD00u + y);
            R(0x078Fu + x) = RD(0xBE00u + y);
            ++R(z00);
            x = (uint8_t)(x + 0x16u);
        }
    }
    R(0x07C2u) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
    snake_heights(m, 0x1Cu);
}

/* $81CA: the blocks the stage takes away, one a frame ($68 bit 7: Proto
 * Man gone, a boss's door ...): each drawn blank and a puff (id $19) put
 * where it was; after the last, Gemini Man's stage changes its colours. */
static void special_81ca(Mm3Machine *m)
{
    uint8_t y, a, x;
    int i;
    if (!(R(0x68u) & 0x80u)) { return; }
    y = (uint8_t)((R(0x68u) & 0x0Fu) + RD(0x8271u + R(ZSTAGE)));
    a = RD(0x8279u + y);
    if (a != 0xFFu) {
        R(0x11u) = a;
        R(0x28u) = RD(0x828Fu + y);
        R(0x10u) = 0u;
        mm3_draw_block_row(m, y);
        ++R(0x68u);
        if (mm3_free_slot_x(m, &x)) { return; }
        mm3_set_anim(m, x, 0x71u);
        R(0x0320u + x) = 0x19u;
        R(0x0300u + x) = 0x80u;
        R(0x0580u + x) = 0x90u;
        R(0x03E0u + x) = 0u;
        R(0x0480u + x) = 0u;
        R(0x0500u + x) = 0u;
        R(0x0380u + x) = R(0xF9u);
        R(0x03C0u + x) = RD(0x82A5u + y);
        R(0x0360u + x) = RD(0x82BBu + y);
        (void)mm3_sfx_queue(m, 0x27u, x);
        return;
    }
    R(0x68u) &= 0x7Fu;                                /* @822C */
    if (R(ZSTAGE) != 0x02u) { return; }
    R(zchr_bank_data + 1u) = 0x4Eu;
    mm3_chr_bankswitch_update(m);
    for (i = 0x0F; i >= 0; --i) {
        R(acurrent_background_palette + (unsigned)i) = RD(0xAABEu + (unsigned)i);
        R(0x0620u + (unsigned)i) = RD(0xAABEu + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
    for (i = 0; i < 4; ++i) {
        a = RD(0xAA82u + 0x4Cu + (unsigned)i);
        R(0x0100u + (unsigned)i) = (uint8_t)(a & 0x80u);
        R(0x0108u + (unsigned)i) = (uint8_t)(a & 0x7Fu);
        R(0x0104u + (unsigned)i) = 0u;
        R(0x010Cu + (unsigned)i) = 0u;
    }
}

/* $82D1: Wily 3's moving floor (stage $0E, screens 9-$0A): the split set
 * up (IRQ 9 at line $2F), then its scroll stepped each frame. */
static void special_82d1(Mm3Machine *m)
{
    if (R(zirq_index_undo) == 0x09u) { ++R(zirq_xcoord_1); return; }
    if (R(ZSTAGE) != 0x0Eu || (R(0xF9u) != 0x09u && R(0xF9u) != 0x0Au)) { return; }
    R(zirq_xcoord_1) = 0u;
    R(0x73u) = 0u;                                    /* zirq_wily3_moving_index */
    R(zirq_index_undo) = 0x09u;
    R(zscanline_undo) = 0x2Fu;
}

/* $82F9: Doc Needle's big face (stage 8, screens $15/$1A, $FC in slot
 * $1F): screen $1F drawn into the lower nametable a step a frame; drawn,
 * the split (IRQ 3) takes over. */
static void special_82f9(Mm3Machine *m)
{
    if (R(ZSTAGE) != 0x08u || (R(0xF9u) != 0x15u && R(0xF9u) != 0x1Au) || R(zirq_index_undo) == 0x03u ||
        R(0x033Fu) != 0xFCu) { return; }
    R(zbank_data_2_undo) = R(ZSTAGE);
    mm3_bankswitch(m);
    mm3_screen_pointer(m, 0x1Fu);
    R(0x10u) = 8u;
    mm3_draw_screen_step(m);
    if (R(0x70u) == 0u) { R(zirq_index_undo) = 0x03u; }
}

/* ---- the stage ------------------------------------------------------------------------ */

static void draw_wait(Mm3Machine *m)              /* LFF57 */
{
    R(ZOAM) = 4u;
    mm3_objects_draw_wait(m);
}

/* The boss-room knob (m->boss_room; tools/capture_mm3_state.lua's
 * MM3_BOSS_ROOM=1 makes the same pokes at the same PCs): a Robot Master's
 * stage starts in his room, the stage's own start drawing it.  Each room as
 * the ROM enters it through the corridor's second shutter (measured on the
 * ROM, tools/mm3_tapes/<boss>_boss.rle): its screen ($F9, $AA30 + 2), its
 * room ($2B: horizontal, one screen -- $2A $20, $2C 0), the spawn list's
 * entry the boss is ($9E/$9F); Mega Man at x $18 (where the ROM's slide in
 * leaves him), beamed in rather than walked.  The shut door behind him
 * (the corridor's second shutter, as LEE44's close leaves it: column 1,
 * eight rows of one tile from door_row; the two attribute bytes over it,
 * $0640 and the nametable, unless 0 -- the room's own) is sent through the
 * screen queue ($0780, vertical: $1A) while the screen is still dark.  By
 * stage ($22). */
static const struct { uint8_t screen, room, spawn, door_row, door_tile, door_attr; } k_boss_room[8] = {
    { 0x12u, 0x07u, 0x1Eu, 12u, 0x0Fu, 0xCCu },       /* 0 Needle Man */
    { 0x14u, 0x0Bu, 0x23u,  4u, 0x77u, 0x77u },       /* 1 Magnet Man */
    { 0x1Du, 0x0Au, 0x3Cu, 16u, 0x15u, 0xCCu },       /* 2 Gemini Man */
    { 0x17u, 0x0Cu, 0x27u, 16u, 0x6Bu, 0x44u },       /* 3 Hard Man */
    { 0x15u, 0x0Cu, 0x2Du,  8u, 0x1Fu, 0x22u },       /* 4 Top Man */
    { 0x19u, 0x0Du, 0x4Au, 16u, 0x03u, 0x00u },       /* 5 Snake Man (the door's attributes the room's own) */
    { 0x17u, 0x0Cu, 0x28u, 14u, 0x1Fu, 0x00u },       /* 6 Spark Man (the same) */
    { 0x16u, 0x08u, 0x2Du,  4u, 0x4Fu, 0xBBu },       /* 7 Shadow Man */
};
#define BOSS_ROOM_X  0x18u

uint8_t mm3_boss_room_screen(uint8_t stage)
{
    return stage < 8u ? k_boss_room[stage].screen : 0u;
}

static int boss_room_on(const Mm3Machine *m)
{
    return m->boss_room && m->ram[ZSTAGE] < 8u;
}

/* @C909: a stage from its start -- the screen dark, everything reset, the
 * first screen drawn a column a frame, the room set up. */
static void stage_start(Mm3Machine *m)
{
    uint8_t a;
    if (m->spawn_only >= 0) {                         /* a test's: the rest of the list taken */
        int i;
        for (i = 0; i < 0x20; ++i) { R(0x0150u + (unsigned)i) = 0xFFu; }
        R(0x0150u + (unsigned)(m->spawn_only >> 3)) = (uint8_t)(0xFFu - RD(0xDEC2u + (unsigned)(m->spawn_only & 7)));
    }
    if (m->spawn_from >= 0) {                         /* a test's: the entries before n taken */
        int i;
        for (i = 0; i < 0x20; ++i) { R(0x0150u + (unsigned)i) = 0u; }
        for (i = 0; i < m->spawn_from && i < 0x100; ++i) {
            R(0x0150u + (unsigned)(i >> 3)) |= RD(0xDEC2u + (unsigned)(i & 7));
        }
    }
    R(zscreen_pause_flag) = 0u;
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    mm3_objects_clear(m);
    m->wide_spawn = m->wide_spawn_req;               /* (WIDE SPAWN latched: no object out) */
    mm3_wr(m, 0xA000u, 1u);
    R(zirq_index_undo) = 0u;
    R(0x0300u) = 0u;
    R(znametable_undo) = 0u;
    R(0x71u) = 0u;
    R(0x72u) = 0u;
    R(zscreen_xcoord_undo) = 0u;
    R(zscreen_ycoord) = 0u;
    R(0xF9u) = 0u;
    R(0x25u) = 0u;
    R(0x0380u) = 0u;
    R(0x03E0u) = 0u;
    R(0xB1u) = 0u;
    R(0xB2u) = 0u;
    R(0xB3u) = 0u;
    R(0x9Eu) = 0u;
    R(0x9Fu) = 0u;
    R(0x5Au) = 0u;
    R(0xA0u) = 0u;
    R(0xB4u) = 0u;
    R(0xA1u) = 0u;
    R(0x6Fu) = 0u;
    mm3_music_queue(m, RD(T_STAGE_MUSIC + R(ZSTAGE)), 0u);   /* X: LC628's 0 */
    R(0x31u) = 1u;
    R(0x23u) = 1u;
    R(0x2Eu) = 1u;
    R(0x29u) = 0xFFu;
    R(0x24u) = 0x1Fu;
    do {                                              /* the first screen, a column a frame */
        if (boss_room_on(m)) {                        /* the knob's ($C969): the boss's screen's columns */
            R(0x29u) = (uint8_t)(k_boss_room[R(ZSTAGE)].screen - (R(0x29u) == 0xFFu ? 1u : 0u));
        }
        R(0x10u) = 1u;
        (void)mm3_draw_column(m);
        mm3_thread_wait(m);
        if (boss_room_on(m) && R(0x29u) == k_boss_room[R(ZSTAGE)].screen) {
            R(0x29u) = 0u;                            /* the knob's ($C973): 33 columns, as $CC31 draws */
        }
    } while (R(0x29u) == 0u);
    R(zbank_data_2_undo) = R(ZSTAGE);
    if (boss_room_on(m)) {                            /* the knob's ($C97B): room 0's flags read from */
        R(zbank_data_2_undo) = 0x00u;                 /* bank 0 (horizontal, as every boss room): the */
    }                                                 /* mirroring (Spark's and Shadow's start vertical) */
    mm3_bankswitch(m);
    a = RD(0xAA40u);
    R(0x2Au) = (uint8_t)(a & 0xE0u);
    if (R(0x2Au) & 0xC0u) {                           /* a vertical room: horizontal mirroring */
        mm3_wr(m, 0xA000u, 0u);
        R(zirq_nametable_address) = 0x26u;
    } else {
        mm3_wr(m, 0xA000u, 1u);
        R(zirq_nametable_address) = 0x2Au;
    }
    R(0x2Cu) = (uint8_t)(a & 0x1Fu);
    R(0x2Bu) = 0u;
    R(0x2Du) = 0u;
    if (boss_room_on(m)) {                            /* the knob's ($C9A1): the boss's room */
        uint8_t st = R(ZSTAGE);
        R(0x2Au) = 0x20u;
        R(0x2Bu) = k_boss_room[st].room;
        R(0x2Cu) = 0u;
        R(0xF9u) = k_boss_room[st].screen;
        R(0x0380u) = k_boss_room[st].screen;
        R(0x6Fu) = k_boss_room[st].screen;
        R(0x9Eu) = k_boss_room[st].spawn;
        R(0x9Fu) = k_boss_room[st].spawn;
        {                                             /* the shut door, drawn at the next NMI ($C9A8's) */
            unsigned q = 0u, i, row = k_boss_room[st].door_row, addr = 0x2000u + row * 32u + 1u;
            R(0x0780u) = (uint8_t)(addr >> 8);
            R(0x0781u) = (uint8_t)addr;
            R(0x0782u) = 7u;
            for (i = 0u; i < 8u; ++i) { R(0x0783u + i) = k_boss_room[st].door_tile; }
            q = 0x0Bu;
            if (k_boss_room[st].door_attr != 0u) {
                for (i = 0u; i < 2u; ++i) {
                    uint8_t b = (uint8_t)(((row >> 2) + i) << 3);
                    R(0x0780u + q) = 0x23u;
                    R(0x0781u + q) = (uint8_t)(0xC0u | b);
                    R(0x0782u + q) = 0u;
                    R(0x0783u + q) = k_boss_room[st].door_attr;
                    R(0x0640u + b) = k_boss_room[st].door_attr;
                    q += 4u;
                }
            }
            R(0x0780u + q) = 0xFFu;
            R(zdraw_vertical_flag) = 0xFFu;
        }
        m->boss_room_ready = 1u;
    }
    mm3_stage_palette(m);
    R(zpalette_update_flag) = 0u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    R(0x0360u) = 0x80u;
}

/* @C9B3: READY, and Mega Man beams in. */
static void ready(Mm3Machine *m)
{
    uint8_t n;
    R(0xA2u) = 0x9Cu;
    if (m->boss_room_ready) {                         /* the knob's ($C9B7): his place, his energy */
        m->boss_room_ready = 0u;
        R(0x0360u) = BOSS_ROOM_X;
        if (m->start_hp != 0u && m->start_hp <= 28u) { R(0xA2u) = (uint8_t)(0x80u | m->start_hp); }
    }
    R(zirq_scanline) = 0xE8u;
    R(zscanline_undo) = 0xE8u;
    if (R(0xF9u) == 0u && (R(ZSTAGE) == 0x02u || R(ZSTAGE) == 0x09u)) {   /* Gemini Man's split */
        R(zscanline_undo) = 0x9Fu;
        R(zirq_index_undo) = 0x02u;
    }
    R(zchr_bank_data + 2u) = 0x74u;
    R(zchr_bank_data + 3u) = 0x75u;
    mm3_chr_bankswitch_update(m);
    R(0x0611u) = 0x30u;
    ++R(zpalette_update_flag);
    for (n = 0x3Cu; n != 0u; --n) {
        uint8_t x, a = 0u;
        if (R(ZFRAME95) & 0x10u) {                    /* READY blinks */
            int i;
            for (i = 0x10; i >= 0; i -= 4) {
                R(0x0200u + (unsigned)i) = RD(T_READY_OAM + (unsigned)i);
                R(0x0201u + (unsigned)i) = RD(T_READY_OAM + 1u + (unsigned)i);
                R(0x0202u + (unsigned)i) = RD(T_READY_OAM + 2u + (unsigned)i);
                R(0x0203u + (unsigned)i) = RD(T_READY_OAM + 3u + (unsigned)i);
            }
            a = 0x14u;
        }
        R(ZOAM) = a;
        x = a;
        do { R(0x0200u + x) = 0xF8u; x = (uint8_t)(x + 4u); } while (x != 0u);
        R(zscreen_pause_flag) = 0u;
        mm3_thread_wait(m);
        ++R(zscreen_pause_flag);
        ++R(ZFRAME95);
    }
    R(0x0611u) = 0x0Fu;
    ++R(zpalette_update_flag);
    R(zchr_bank_data + 2u) = 0x00u;
    R(zchr_bank_data + 3u) = 0x01u;
    mm3_chr_bankswitch_update(m);
    R(0x0300u) = 0x80u;
    R(0x03C0u) = 0x00u;
    R(0x0580u) = 0xD0u;
    R(0x0400u) = 0x4Cu;
    R(0x0420u) = 0x01u;
    R(0x0440u) = 0x00u;
    R(0x0460u) = 0xF9u;
    mm3_set_anim(m, 0u, 0x13u);
    R(0x30u) = 4u;
    R(0xB2u) = 0x80u;
}

/* ---- the Boss Gauntlet's win flow (m->ga, core/ga_flow.h; MM3_GA_FLOW=1) ------------------
 *
 * What MM2's gauntlet does after a win, in MM3's own terms.  The ROM's
 * defeat: the boss's last hit (bank $1C L1C_8102, @82AA) explodes him
 * (slots $10-$1F, music $F2, sfx $17) and puts Mega Man in the victory
 * state $0C (LDA00): held while the pieces fly, then the jingle ($38), the
 * weapon's absorb, the weapon screen, the teleport out ($0D) and $59.
 * The hooks, flag-gated RAM pokes mirrored by tools/mm3_bossroom.lua at
 * the same PCs (with ga.on == 0 none of this runs):
 *   $8109 (the kill, kill_boss; L1C_8109, the test against Mega Man's
 *         shots -- from the dispatch's L1C_8102 once he can be hit, or from
 *         a boss's own routine, Gemini Man's pair): from the boss's
 *         (a slot with $40; $30 not $0C/$0E) ga_kill-th test on, his HP 1
 *         (Gemini Man's pair: $0F, so the hit splits them) and a buster
 *         shot (slot 1, $01) on him -- the ROM's own hit does the rest;
 *   $CD8B (the player's state, read here): $30 = $0C seen (the frame after
 *         the hit) -- BEATEN (his energy to ga.hurt), $30 = 0: no hold, no
 *         jingle; his explosion flies on.  The drops: the ROM's items
 *         $64-$67 in slots $0F/$0D (as @8360 puts a big energy in $0F in
 *         Wily 4's refights; $10-$1F are the explosion's), falling, not
 *         timing out ($0500 = 0); and the exit: the ROM's own teleporter
 *         ($EB, as LE11A puts it there: slot $0E, CHR $EC = $0C) on the
 *         far side, on the floor.  Touched (L12_B1DA), it sets $30 =
 *         $11: TAKEN, and as the beam-up reaches its 5th frame -- before
 *         LDDAA draws the next room -- the frame returns 3 (mega_result WON). */

static const uint8_t k_ga_floor[8][2] = {        /* the exit's y: his on the floor there & $F0 (left x $30, right $D0) */
    { 0xD0u, 0xD0u }, { 0xB0u, 0xB0u }, { 0xB0u, 0xB0u }, { 0xB0u, 0xB0u },
    { 0xB0u, 0xB0u }, { 0xB0u, 0xB0u }, { 0xA0u, 0xB0u }, { 0xB0u, 0xB0u } };
static const uint8_t k_ga_item[4][2] = {          /* GA_FLOW_* $76-$79: the item ($BFA1), its look ($BF9C) */
    { 0x64u, 0xF9u }, { 0x65u, 0xFAu }, { 0x66u, 0xFBu }, { 0x67u, 0xFCu } };

static int ga_on(const Mm3Machine *m)
{
    return m->ga.on && boss_room_on(m);
}

void mm3_ga_kill(Mm3Machine *m, uint8_t x)
{
    unsigned n = m->ga_kill ? m->ga_kill : 120u;
    if (!m->kill_boss || !ga_on(m) || m->ga.state != GA_FLOW_FIGHT) { return; }
    if (!(R(0x0300u + x) & 0x40u) || R(0x30u) == 0x0Cu || R(0x30u) == 0x0Eu) { return; }
    if (m->ga_kill_count < 0xFFFFu) { ++m->ga_kill_count; }
    if (m->ga_kill_count < n) { return; }
    R(0x04E0u + x) = (R(0x0480u + x) & 0x60u) ? 1u : 0x0Fu;   /* his HP: one hit from death (Gemini Man's
                                                                 pair, $8A: from the split) */
    R(0x0301u) = 0x80u;                               /* the hit: a buster shot on him */
    R(0x0581u) = 0x80u;
    R(0x0321u) = 0x01u;
    R(0x05C1u) = 0x00u;
    R(0x0361u) = R(0x0360u + x);
    R(0x0381u) = R(0x0380u + x);
    R(0x03C1u) = R(0x03C0u + x);
}

void mm3_ga_player(Mm3Machine *m)
{
    static const uint8_t slots[2] = { 0x0Fu, 0x0Du };   /* (the ROM's own: $0F the Wily 4 refight's energy) */
    uint8_t px;
    unsigned i;
    if (!ga_on(m) || R(0x30u) != 0x0Cu || m->ga.state != GA_FLOW_FIGHT) { return; }
    m->ga.state = GA_FLOW_BEATEN;
    if (m->ga.hurt >= 1u && m->ga.hurt <= 28u) { R(0xA2u) = (uint8_t)(0x80u | m->ga.hurt); }
    R(0x30u) = 0u;                                    /* in control: no hold, no jingle, no absorb, no teleport */
    px = R(0x0360u);
    for (i = 0u; i < m->ga.ndrops && i < 2u; ++i) {
        uint8_t k = m->ga.drops[i], d = (uint8_t)(i ? 0x38u : 0x18u), y = slots[i];
        if (k < GA_FLOW_BIG_HEALTH || k > GA_FLOW_SMALL_ENERGY || (R(0x0300u + y) & 0x80u)) { continue; }
        k = (uint8_t)(k - GA_FLOW_BIG_HEALTH);
        R(0x0300u + y) = 0x80u;                       /* as LDB51 makes an enemy's drop, and @8360 */
        R(0x0320u + y) = k_ga_item[k][0];
        R(0x05C0u + y) = k_ga_item[k][1];
        R(0x05A0u + y) = 0u;
        R(0x05E0u + y) = 0u;
        R(0x0580u + y) = 0x90u;
        R(0x0360u + y) = (uint8_t)(px >= 0x50u ? px - d : px + d);
        R(0x0380u + y) = R(0xF9u);
        R(0x03C0u + y) = R(0x03C0u);
        R(0x03A0u + y) = 0u;
        R(0x03E0u + y) = 0u;
        R(0x0440u + y) = 0u;
        R(0x0460u + y) = 0u;
        R(0x0480u + y) = 0u;
        R(0x04C0u + y) = 0xFFu;
        R(0x0500u + y) = 0u;                          /* 0: no time out */
        m->ga_slot[m->ga.spawned++] = y;
    }
    m->ga.state = GA_FLOW_DROPS;
    R(0x030Eu) = 0x80u;                               /* the exit: LE11A's teleporter */
    R(0x058Eu) = 0x90u;
    R(0x032Eu) = 0xEBu;
    R(0x05CEu) = 0x67u;
    R(0x05EEu) = 0u;
    R(0x05AEu) = 0u;
    R(0x03EEu) = 0u;
    R(0x038Eu) = R(0xF9u);
    R(0x036Eu) = (uint8_t)(px < 0x80u ? 0xD0u : 0x30u);   /* the far side (the walls: $10-$D6) */
    R(0x03CEu) = k_ga_floor[R(ZSTAGE)][px < 0x80u ? 1 : 0];
    R(0x048Eu) = 0x0Bu;
    R(0x04CEu) = 0x18u;
    R(zchr_bank_data + 4u) = 0x0Cu;
    mm3_chr_bankswitch_update(m);
    m->ga.exit_kind = 0u;
    m->ga.state = GA_FLOW_EXIT;
}

/* Each frame, at its end: what the host reads. */
static void ga_frame(Mm3Machine *m)
{
    unsigned i;
    uint8_t sx = R(zscreen_xcoord_undo);
    m->ga.px = (uint8_t)(R(0x0360u) - sx);
    m->ga.py = R(0x03C0u);
    for (i = 0u; i < 2u; ++i) {
        uint8_t y = m->ga_slot[i];
        m->ga.drop_live[i] = (uint8_t)(i < m->ga.spawned && (R(0x0300u + y) & 0x80u) &&
                                       R(0x0320u + y) >= 0x64u && R(0x0320u + y) <= 0x67u);
        if (m->ga.drop_live[i]) {
            m->ga.drop_x[i] = (uint8_t)(R(0x0360u + y) - sx);
            m->ga.drop_y[i] = R(0x03C0u + y);
        }
    }
    if (m->ga.state >= GA_FLOW_EXIT) {
        m->ga.exit_x = (uint8_t)(R(0x036Eu) - sx);
        m->ga.exit_y = R(0x03CEu);
    }
    if (m->ga.state >= GA_FLOW_DROPS && m->ga.seq_frames < 0xFFu &&
        (R(0x30u) == 0x0Cu || R(0x30u) == 0x0Du || R(0x59u) != 0u || R(zmusic_queue) == 0x38u)) {
        ++m->ga.seq_frames;                           /* the ROM's own sequence: must not be seen */
    }
    if (m->ga.state == GA_FLOW_EXIT && R(0x30u) == 0x11u) { m->ga.state = GA_FLOW_TAKEN; }
}

/* @CA73: one frame of the game.  Returns 0 to go on. */
static int frame(Mm3Machine *m)
{
    if ((R(zjoy1_pressed_bits) & 0x10u) && R(0x30u) != 4u && R(0x30u) != 7u && R(0x30u) < 9u) {
        int shots_ok;
        uint8_t w = (uint8_t)(R(0xA0u) - 6u);
        if (R(0xA0u) >= 6u && (w & 1u)) {
            R(0x0301u) = 0u;
            shots_ok = 1;
        } else {
            shots_ok = !((R(0x0301u) | R(0x0302u) | R(0x0303u)) & 0x80u);
        }
        if (shots_ok && !(RD(T_PAUSE_OK + R(0x30u)) & 0x80u)) {
            R(zbank_data_2_undo) = 0x02u;             /* the pause menu (bank 2 $A003) */
            mm3_bankswitch(m);
            mm3_pause(m);
        }
    }
    R(zbank_data_2_undo) = R(ZSTAGE);
    mm3_bankswitch(m);
    mm3_player(m);
    if (R(0x3Du) != 0u) {
        R(0x30u) = R(0x3Du);
        if (R(0x3Du) == 0x0Eu) {
            (void)mm3_sfx_queue(m, 0xF2u, 0u);
            (void)mm3_sfx_queue(m, 0x17u, 0u);
        }
        R(0x3Du) = 0u;
    }
    mm3_scroll(m);
    R(0x25u) = R(zscreen_xcoord_undo);
    R(z00) = R(zscreen_xcoord_undo);
    if (R(zirq_index_undo) == 0x02u) {
        unsigned v = ((unsigned)(R(0xF9u) & 3u) << 8 | R(z00)) >> 2;
        R(z00) = (uint8_t)v;
        R(zirq_gemini_xcoord) = R(z00);
    }
    if (R(0x0380u) >= R(0x6Fu)) { R(0x6Fu) = R(0x0380u); }
    R(0x27u) = R(0x0360u);
    R(zbank_data_1_undo) = 0x1Cu;
    R(zbank_data_2_undo) = 0x1Du;
    mm3_bankswitch(m);
    mm3_objects_dispatch(m);
    R(zbank_data_1_undo) = 0x1Au;
    R(zbank_data_2_undo) = R(ZSTAGE);
    mm3_bankswitch(m);
    if (!m->no_spawn) { mm3_spawn(m); }               /* bank $1A $9C00 */
    R(zbank_data_1_undo) = 0x09u;
    mm3_bankswitch(m);
    special_8332(m);
    special_84a0(m);
    special_8518(m);
    special_801b(m);
    special_81ca(m);
    special_82d1(m);
    special_82f9(m);
    special_fade(m);
    if (m->ga.on) { ga_frame(m); }                    /* the gauntlet's win flow: what the host reads */
    draw_wait(m);
    if (R(0x98u) & 0x02u) { R(zjoy2_pressed) |= 0x01u; }
    random_step(m);
    if (R(0x59u) != 0u) { return 3; }                 /* the stage won */
    if (m->ga.on && m->ga.state == GA_FLOW_TAKEN && R(0x05A0u) == 4u) { return 3; }   /* the exit taken */
    if (R(0x3Cu) != 0u) { return 2; }                 /* a death */
    if (m->wily >= 0 && R(0x74u) == 0x80u) {          /* a test's ($CB54): the map to Wily stage n */
        R(0x74u) = 0x81u;
        R(0x75u) = (uint8_t)m->wily;
        m->wily = -1;
    }
    if (m->kill_boss && R(0x60u) == 0x12u) {      /* a test's: Break Man's fight cut short */
        if (R(0x033Fu) == 0x53u && (R(0x031Fu) & 0x80u) && ++m->kill_count == 240) { R(0x04FFu) = 0u; }
    } else if (m->kill_boss && !m->ga.on && R(0x30u) == 0u && R(0x22u) < 0x0Cu) {   /* a test's: the stage won */
        if (++m->kill_count == 240) {                 /* every 240 frames in: the boss-beaten state */
            R(0x30u) = 0x0Cu;
            m->kill_count = 0;
            if (boss_room_on(m)) {                    /* (in his room: he and his shots gone, as his explosion's end) */
                int y;
                for (y = 0x10; y < 0x20; ++y) { R(0x0300u + (unsigned)y) = 0u; }
            }
        }
    }
    if (R(0x74u) != 0u) { return 4; }                 /* @CBCE: a scene */
    return 0;
}

/* @CC31: back at the checkpoint `y` ($AAF8: its screen, $AAF0: its room,
 * $ABC0: the spawner's place) -- the screen dark, the room set up, its
 * first screen drawn a column a frame. */
static void checkpoint(Mm3Machine *m, uint8_t y)
{
    uint8_t a, x;
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    mm3_objects_clear(m);
    m->wide_spawn = m->wide_spawn_req;               /* (WIDE SPAWN latched: no object out) */
    R(zirq_index_undo) = 0u;
    R(znametable_undo) = 0u;
    R(0x71u) = 0u;
    R(0x72u) = 0u;
    R(zscreen_xcoord_undo) = 0u;
    R(zscreen_ycoord) = 0u;
    R(0x25u) = 0u;
    R(0x03E0u) = 0u;
    R(0xB1u) = 0u;
    R(0xB2u) = 0u;
    R(0xB3u) = 0u;
    R(0x5Au) = 0u;
    R(0xA0u) = 0u;
    R(0xB4u) = 0u;
    R(0xA1u) = 0u;
    R(0x29u) = RD(0xAAF8u + y);
    R(0xF9u) = R(0x29u);
    R(0x0380u) = R(0x29u);
    R(0x9Eu) = RD(0xABC0u + y);
    R(0x9Fu) = R(0x9Eu);
    R(0x2Bu) = RD(0xAAF0u + y);
    a = RD(0xAA40u + R(0x2Bu));
    R(z00) = a;
    R(0x2Au) = (uint8_t)(a & 0x20u);
    if (R(0x2Au) == 0u) { R(0x2Au) = (uint8_t)(a & 0xC0u); }
    x = (a & 0x20u) ? 1u : 0u;                        /* horizontal: vertical mirroring */
    mm3_wr(m, 0xA000u, x);
    R(zirq_nametable_address) = x ? 0x2Au : 0x26u;
    R(0x2Cu) = (uint8_t)(a & 0x1Fu);
    R(0x2Du) = 0u;
    mm3_music_queue(m, RD(T_STAGE_MUSIC + R(ZSTAGE)), x);
    R(0x31u) = 1u;
    R(0x23u) = 1u;
    R(0x2Eu) = 1u;
    --R(0x29u);
    R(0x24u) = 0x1Fu;
    for (a = 0x21u; a != 0u; --a) {
        R(0x10u) = 1u;
        (void)mm3_draw_column(m);
        mm3_thread_wait(m);
    }
    mm3_stage_palette(m);
    R(zpalette_update_flag) = 0u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    R(0x0360u) = 0x80u;
}

/* @CB78: a life lost.  Returns 1 back at a checkpoint (drawn, READY next),
 * 0 to start the stage over, 2 after game over (from @C8FF), -1 where the
 * lift stops. */
static int death(Mm3Machine *m)
{
    uint8_t y;
    R(0x3Cu) = 0u;
    R(0x5Au) = 0u;
    if (R(0xAEu) == 0u) {                             /* @CBB1: game over */
        R(zscreen_pause_flag) = 0u;
        R(0x5Au) = 0u;
        R(0x71u) = 0u;
        R(0x72u) = 0u;
        R(zirq_index_undo) = 0u;
        R(zbank_data_1_undo) = 0x18u;
        R(zbank_data_2_undo) = 0x13u;
        mm3_bankswitch(m);
        {
            int r = mm3_game_over(m);
            if (r == 4 || r < 0) { return r; }        /* 4: to the castle scene ($CBCE) */
            return r == 5 ? 1 : 2;                    /* 5: Break Man's, at READY; else @C8FF */
        }
    }
    --R(0xAEu);
    if ((R(0xAEu) & 0x0Fu) == 0x0Fu) { R(0xAEu) = (uint8_t)(R(0xAEu) - 6u); }
    R(zscreen_pause_flag) = 0u;
    R(0x71u) = 0u;
    R(0x72u) = 0u;
    R(zirq_index_undo) = 0u;
    if (R(0x60u) == 0x12u) {                          /* @CBA7: bank $18 $9006 -- Break Man again */
        R(zbank_data_1_undo) = 0x18u;
        mm3_bankswitch(m);
        mm3_wily_retry(m);
        return 1;
    }
    R(zbank_data_2_undo) = R(ZSTAGE);                 /* @CC18: the last checkpoint passed */
    mm3_bankswitch(m);
    y = 0u;
    while (R(0x6Fu) >= RD(0xAAF8u + y)) { ++y; }
    if (y == 0u) { return 0; }
    checkpoint(m, (uint8_t)(y - 1u));
    return 1;
}

void mm3_game_run(Mm3Machine *m)
{
    int y, at = 0;
    R(0xA9u) = 0x9Cu;
    R(0xAEu) = 2u;
    if (m->scene_first) {                             /* a password past Break Man: JMP LCBCE */
        m->scene_first = 0;
        if (mm3_scene(m, R(0x74u)) < 0) { return; }
    }
    for (;;) {
        if (!m->enter_ready) {
            for (y = 0x1F; y >= 0; --y) { R(0x0150u + (unsigned)y) = 0u; }   /* @C8FF */
        }
        for (;;) {
            int r;
            if (at == 0 && !m->enter_ready) { stage_start(m); }
            m->enter_ready = 0;
            ready(m);
            while ((r = frame(m)) == 0 && m->faults == 0u) { }
            if (m->faults != 0u) { return; }
            if (r == 3 && m->mega) {                  /* the Mega Game: back to its select */
                m->mega_result = MM3_MEGA_WON;
                return;
            }
            if (r == 3) {                             /* @CB5B: to the next stage */
                R(zscreen_pause_flag) = 0u;
                R(0x71u) = 0u;
                R(0x72u) = 0u;
                R(zirq_index_undo) = 0u;
                R(0x5Au) = 0u;
                R(zbank_data_1_undo) = 0x18u;
                R(zbank_data_2_undo) = 0x10u;
                mm3_bankswitch(m);
                if (mm3_after_stage(m) < 0) { return; }
                at = 0;
                break;
            }
            if (r == 4) {                             /* @CBCE, then @C8FF */
                if (mm3_scene(m, R(0x74u)) < 0 || m->mega_result != MM3_MEGA_NONE) { return; }
                at = 0;
                break;
            }
            if (r != 2) { return; }
            at = death(m);
            if (at < 0) { return; }
            if (at == 4) {                            /* a game over's STAGE SELECT in Wily's castle */
                if (mm3_scene(m, R(0x74u)) < 0) { return; }
                at = 0;
                break;
            }
            if (at == 2) { at = 0; break; }
        }
    }
}
