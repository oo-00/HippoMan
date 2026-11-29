/* mm1l_front.c -- MM1's front end, lifted (docs/MM1_LIFT_PLAN.md, L1):
 * reset and _init, the title (and the game over screen that shares its
 * code), the stage select, the boss's show with its clear points, and the
 * stage's start.  Transcribed from the ROM with the lsmmega disassembly's
 * names, cited by bank:address.  MM1's flow is one chain of JMPs in bank 5
 * (_init -> _game_over -> _back_to_stage_select -> _stage_start ->
 * _init_regular -> _stage_loop), each resetting the stack; mm1l_main is
 * that chain. */
#include "core/mm1l_machine.h"
#include "core/mm1l_ram.h"
#include "core/mm1l_stage.h"
#include "core/mm1l_engine.h"

#include <setjmp.h>
#include <string.h>

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define WR(a, v)  mm1l_wr(m, (uint16_t)(a), (uint8_t)(v))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define STAGE_BOMBMAN  2u
#define STAGE_GUTSMAN  5u
#define STAGE_WILY1    6u

/* ---- the title / game over screen (7:F956) ------------------------------------- */

/* 7:FA5C @draw_game_over_screen_attributes: the rest of the screen's
 * attributes, the colour, GAME OVER and the score ($8EA1 in the stage's
 * bank, then $216D), the music. */
static void draw_game_over(Mm1lMachine *m)
{
    uint8_t x = 0u, y = 0u;
    int i;
    for (i = 0; i < 0x40; ++i) { WR(0x2007, 0xAAu); }
    R(A_BG_PAL + 11u) = 0x11u;                         /* light_azure */
    mm1l_update_background_palette(m);
    mm1l_palette_update(m);
    do {
        WR(0x2006, RD(0x8EA1u + x));
        ++x;
        WR(0x2006, RD(0x8EA1u + x));
        ++x;
        y = RD(0x8EA1u + x);
        ++x;
        do {
            WR(0x2007, RD(0x8EA1u + x));
            ++x;
        } while (--y != 0u);
    } while (x != 0x26u);
    WR(0x2006, 0x21u);
    WR(0x2006, 0x6Du);
    for (i = 6; i >= 0; --i) { WR(0x2007, R(Z_SCORE + (unsigned)i) | 0xD0u); }
    R(Z_SCREEN_X) = y;
    R(Z_SCREEN) = y;
    mm1l_track_queue(m, 0x03u);                        /* track_game_over */
}

static void title_game_over_screen(Mm1lMachine *m)
{
    uint8_t x, y, a;
    int i;
    mm1l_bankswitch_stage(m);
    WR(0x2006, 0x20u);
    WR(0x2006, 0x00u);
    a = (R(Z_1UP) & 0x80u) ? 0xA0u : 0x7Fu;            /* 7:F963: the screen's blank tile */
    for (i = 0; i < 15 * 0x40; ++i) { WR(0x2007, a); }
    if (R(Z_1UP) & 0x80u) {
        draw_game_over(m);
    } else {
        /* 7:F97F: the attributes, the logo's rows, the TM, the four strips */
        for (x = 8u; x-- != 0u;) {
            for (i = 0; i < 8; ++i) { WR(0x2007, RD(0x8EC7u + x)); }
        }
        y = 0u;
        for (i = 6; i >= 0; --i) {
            WR(0x2006, RD(0x8ECFu + (unsigned)i));
            WR(0x2006, RD(0x8ED6u + (unsigned)i));
            R(0x0C) = (uint8_t)i;
            x = RD(0x8EDDu + (unsigned)i);
            do {
                WR(0x2007, y);
                ++y;
            } while (--x != 0u);
        }
        WR(0x2006, 0x23u);
        WR(0x2006, 0xDEu);
        WR(0x2007, 0xA0u);
        WR(0x2006, 0x21u);
        WR(0x2006, 0xD9u);
        WR(0x2007, 0x94u);                              /* 'T' 'M' (the upper bits' charmap) */
        WR(0x2007, 0x8Du);
        x = 0u;
        R(0x0C) = 4u;
        do {
            WR(0x2006, RD(0x8EE4u + x));
            ++x;
            WR(0x2006, RD(0x8EE4u + x));
            ++x;
            y = RD(0x8EE4u + x);
            ++x;
            do {
                WR(0x2007, RD(0x8EE4u + x));
                ++x;
            } while (--y != 0u);
        } while (--R(0x0C) != 0u);
    }
    /* 7:F9F7 @done */
    R(Z_STAGE_SELECT_FLAG) = 0u;
    mm1l_init_sprites(m, 0u, 0x40u);
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) | 0x80u);
    WR(0x2000, R(Z_PPU_CTRL));
    if (R(Z_1UP) & 0x80u) {
        /* 7:FA2E @draw_game_over_screen_object: the cursor, Select moves it
         * (CONTINUE / STAGE SELECT: $BC), Start leaves */
        for (i = 3; i >= 0; --i) { R(A_OAM + 4u + (unsigned)i) = RD(0xFA58u + (unsigned)i); }
        x = 1u;
        for (;;) {
            R(Z_STAGE_SELECT_FLAG) = x;
            do {
                mm1l_nmi_wait(m);
                a = (uint8_t)(R(Z_JOY1_BITS) & 0x0Cu);
            } while (a == 0u);
            if (a & 0x08u) { break; }
            x = (uint8_t)(R(Z_STAGE_SELECT_FLAG) ^ 1u);
            R(A_OAM + 4u) = RD(0xFA57u + x);
        }
    } else {
        /* 7:FA0D: Start alone, then the logo's flash, 128 frames */
        do {
            mm1l_nmi_wait(m);
        } while (R(Z_JOY1) != 0x08u);
        mm1l_update_background_palette_alternative(m);
        R(Z_PAL_FLAG) = 0x78u;
        R(Z_TIMER) = 0x80u;
        do {
            mm1l_nmi_wait(m);
        } while (--R(Z_TIMER) != 0u);
    }
    /* 7:FA28 @return */
    mm1l_nmi_disable(m);
    mm1l_bankswitch_05(m);
}

/* ---- the stage select (bank 6) --------------------------------------------------- */

/* 6:BB02 @attributes: the cursor's frame (six attribute cells about the
 * stage's portrait, $0312 on) in the palette A; the Dr. Wily frame's cells
 * too; the NMI's screen update ($1C = $86 / $8A). */
static void select_attributes(Mm1lMachine *m, uint8_t a)
{
    uint8_t y;
    R(0x0C) = a;
    R(0x0D) = RD(0xBE95u + R(Z_STAGE));
    for (y = 0u; y < 6u; ++y) {
        uint8_t x = (uint8_t)(y << 2);
        R(A_SCREEN_ATTR_ADDR + 1u + x) = (uint8_t)(R(0x0D) + RD(0xBEAAu + y));
        R(A_SCREEN_ATTR_DATA + 1u + x) = (uint8_t)((R(A_SCREEN_ATTR_DATA + x) ^ 0xFFu) & R(0x0C));
    }
    R(A_SCREEN_ATTR_DATA + 0x19u) = R(0x0C);
    R(A_SCREEN_ATTR_DATA + 0x1Du) = R(0x0C);
    R(A_SCREEN_ATTR_DATA + 0x21u) = (uint8_t)(R(0x0C) & 0x0Fu);
    R(A_SCREEN_ATTR_DATA + 0x25u) = (uint8_t)(R(0x0C) & 0x0Fu);
    R(Z_SCREEN_UPDATE) = ((R(Z_GOT_WEAPON) & 0x7Eu) == 0x7Eu) ? 0x86u : 0x8Au;
}

/* 6:BC5A @boss_show_animation_regular_common: sprite set $0D (bank 6's
 * pointers at $8000) at y $0E, x $0F, flags $10 (bit 6: facing right) into
 * OAM from X; the stage's tile offset and palette.  Returns X. */
static uint8_t show_sprites(Mm1lMachine *m, uint8_t x)
{
    uint8_t y, a;
    uint16_t set, coords;
    unsigned idx = (unsigned)R(0x0D) << 1;
    R(0x12) = (uint8_t)(((R(0x12) << 1) | (idx >> 8)) & 1u) | 0x80u;
    R(0x11) = 0u;
    set = RD16((uint16_t)(0x8000u | (unsigned)(R(0x12) & 1u) << 8 | (idx & 0xFFu)));
    R(0x04) = (uint8_t)(set & 0xFFu);
    R(0x05) = (uint8_t)(set >> 8);
    R(0x12) = 0u;
    R(0x11) = RD(set);
    y = (uint8_t)(RD(set + 1u) << 1);
    coords = RD16((uint16_t)(0x82AAu + y));
    R(0x06) = (uint8_t)(coords & 0xFFu);
    R(0x07) = (uint8_t)(coords >> 8);
    R(0x0C) = 2u;
    for (;;) {
        y = R(0x0C);
        R(A_OAM + 5u + x) = (uint8_t)(RD(set + y) + RD(0xBF10u + R(Z_STAGE)));
        ++y;
        a = (uint8_t)((R(0x10) & 0x40u) ^ RD(set + y));
        ++y;
        R(0x0C) = y;
        R(A_OAM + 6u + x) = a;
        if ((a & 3u) == 2u) {
            R(A_OAM + 6u + x) = (uint8_t)((a & 0xFCu) | RD(0xBF17u + R(Z_STAGE)));
        }
        y = RD(coords + R(0x12));
        R(A_OAM + 4u + x) = (uint8_t)(R(0x0E) + RD(0x833Au + y));
        a = R(0x10) == 0u ? RD(0x843Au + y) : RD(0x853Au + y);
        R(A_OAM + 7u + x) = (uint8_t)(a + R(0x0F));
        x = (uint8_t)(x + 4u);
        if (x == 0xFCu) { break; }
        if (--R(0x11) == 0u) { break; }
        ++R(0x12);
    }
    return x;
}

/* 6:BC39 @boss_show_animation_no_coord_move: slot Y's set, place and flags;
 * slot 0 clears OAM first and draws from sprite 1. */
static uint8_t show_slot(Mm1lMachine *m, uint8_t y, uint8_t x)
{
    R(0x0D) = R(A_OBJ_POINTER + y);
    R(0x0E) = R(A_OBJ_Y + y);
    R(0x0F) = R(A_OBJ_X + y);
    R(0x10) = R(A_OBJ_FLAG + y);
    if (y == 0u) {
        mm1l_init_sprites(m, 0u, 0x40u);
        x = 0u;
    }
    return show_sprites(m, x);
}

/* 6:BC15 @boss_show_animation_ycoord_only: slot Y rises by its speed, the
 * speed falls by $20/256 a frame; drawn. */
static uint8_t show_rise(Mm1lMachine *m, uint8_t y, uint8_t x)
{
    unsigned f = (unsigned)R(A_OBJ_Y_FRAC + y) - R(A_OBJ_Y_SPEED_FRAC + y);
    R(A_OBJ_Y_FRAC + y) = (uint8_t)f;
    R(A_OBJ_Y + y) = (uint8_t)(R(A_OBJ_Y + y) - R(A_OBJ_Y_SPEED + y) - ((f >> 8) & 1u));
    f = (unsigned)R(A_OBJ_Y_SPEED_FRAC + y) - 0x20u;
    R(A_OBJ_Y_SPEED_FRAC + y) = (uint8_t)f;
    R(A_OBJ_Y_SPEED + y) = (uint8_t)(R(A_OBJ_Y_SPEED + y) - ((f >> 8) & 1u));
    return show_slot(m, y, x);
}

/* 6:BC00 @boss_show_animation: slot 0 on by slot 1's x ($0481/$04A1 hold
 * the x speed), up by its own y speed. */
static uint8_t show_move(Mm1lMachine *m, uint8_t x)
{
    unsigned f = (unsigned)R(A_OBJ_X_FRAC) + R(A_OBJ_X_FRAC + 1u);
    R(A_OBJ_X_FRAC) = (uint8_t)f;
    R(A_OBJ_X) = (uint8_t)(R(A_OBJ_X) + R(A_OBJ_X + 1u) + (f >> 8));
    return show_rise(m, 0u, x);
}

/* 6:BBAD @bombman: Bomb Man's bomb (slot 2) held, thrown at $48, flying
 * up to $28; drawn with the stage's tables as Cut Man's (stage - 2). */
static uint8_t show_bombman(Mm1lMachine *m, uint8_t x)
{
    uint8_t t = R(Z_TIMER);
    R(Z_STAGE) = (uint8_t)(R(Z_STAGE) - 2u);
    if (t == 0x48u) {
        R(A_OBJ_POINTER + 2u) = 0x56u;
        R(A_OBJ_Y_FRAC + 2u) = 0u;
        R(A_OBJ_Y + 2u) = 0x64u;
        R(A_OBJ_Y_SPEED + 2u) = 2u;
        R(A_OBJ_Y_SPEED_FRAC + 2u) = 0u;
        R(A_OBJ_FLAG + 2u) = 0x40u;
        x = show_rise(m, 2u, x);
    } else if (t > 0x48u || t < 0x28u) {
        R(0x0D) = 0x56u;
        R(0x0E) = 0x67u;
        R(0x0F) = 0x68u;
        R(A_OBJ_X + 2u) = 0x68u;
        R(0x10) = 0x40u;
        x = show_sprites(m, x);
    } else {
        x = show_rise(m, 2u, x);
    }
    R(Z_STAGE) = (uint8_t)(R(Z_STAGE) + 2u);
    return x;
}

/* 6:BB88 @loop_20: Y digits ($0C + Y down) as sprites from X, right to
 * left from the x in $0480, at the y in $0600.  Returns X; m->carry is its
 * last SBC's. */
static uint8_t print_digits(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    do {
        unsigned d;
        R(A_OAM + 4u + x) = R(A_OBJ_Y);
        R(A_OAM + 7u + x) = R(A_OBJ_X);
        d = (unsigned)R(A_OBJ_X) - 8u;
        R(A_OBJ_X) = (uint8_t)d;
        m->carry = (uint8_t)((d >> 8) == 0u);
        R(A_OAM + 5u + x) = R(0x0Cu + y);
        R(A_OAM + 6u + x) = 1u;
        x = (uint8_t)(x + 4u);
    } while (--y != 0u);
    return x;
}

/* 6:BB81 @print_thousand: the clear points' first digits, from sprite $50. */
static uint8_t print_thousand(Mm1lMachine *m, uint8_t y)
{
    R(A_OBJ_X) = 0x98u;
    return print_digits(m, 0x50u, y);
}

/* 6:BB4A @print_string: string A's first X letters, one each 5 frames,
 * written through the NMI's attribute update ($1C = $81) from $0312. */
static void print_string(Mm1lMachine *m, uint8_t a, uint8_t x)
{
    uint8_t y = 0u;
    R(A_OBJ_FLAG) = a;
    R(A_OBJ_FRAMESET) = x;
    for (;;) {
        uint16_t s;
        if (--R(A_OBJ_FRAMESET) & 0x80u) { return; }
        R(Z_TIMER) = 5u;
        s = RD16((uint16_t)(0xBF5Bu + ((unsigned)R(A_OBJ_FLAG) << 1 & 0xFFu)));
        R(0x04) = (uint8_t)(s & 0xFFu);
        R(0x05) = (uint8_t)(s >> 8);
        R(A_SCREEN_ATTR_DATA + 1u) = RD(s + y);
        R(Z_SCREEN_UPDATE) = 0x81u;
        ++R(A_SCREEN_ATTR_ADDR + 1u);
        ++y;
        do {
            mm1l_nmi_wait(m);
        } while (--R(Z_TIMER) != 0u);
    }
}

/* ---- the Wily cell's show (L4: 6:B978-BDA9) ------------------------------------ */

/* 6:BCF1 (@boss_show_dr_wily_draw_tiles): his pose's CHR, a row a frame
 * ($5A/$5B the source in bank 2, $0380 the PPU address), $30 rows. */
static void dr_wily_draw_tiles(Mm1lMachine *m)
{
    unsigned c;
    uint16_t p;
    int i;
    if (R(Z_TILES_ADDRESS) == 0x30u) { return; }
    c = (unsigned)R(Z_OBJECT_POINTER) + 0x10u;
    R(Z_OBJECT_POINTER) = (uint8_t)c;
    R(0x06) = (uint8_t)c;
    R(Z_TILES_20SIZE) = (uint8_t)(R(Z_TILES_20SIZE) + (c >> 8));
    R(0x07) = R(Z_TILES_20SIZE);
    c = (unsigned)R(A_OBJ_PPU_ADDR + 1u) + 0x10u;
    R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)c;
    R(A_OBJ_PPU_ADDR) = (uint8_t)(R(A_OBJ_PPU_ADDR) + (c >> 8));
    mm1l_bankswitch(m, 2u);                            /* 7:C400 _object_tiles_prewrite (A 2, Y 0) */
    p = (uint16_t)(R(0x06) | R(0x07) << 8);
    for (i = 0; i < 0x10; ++i) { R(A_OBJ_PPU_DATA + (unsigned)i) = RD((uint16_t)(p + (unsigned)i)); }
    mm1l_bankswitch(m, 6u);
    R(Z_OBJ_TILES_SIZE) = 0x10u;
    ++R(Z_TILES_ADDRESS);
}

static void draw_ufo(Mm1lMachine *m)                    /* 6:BD27 @draw_ufo_dr_wily_objects */
{
    R(0x0D) = 0u;
    mm1l_init_sprites(m, 0u, 0x40u);
    for (R(0x0C) = 0u; R(0x0C) != 3u; ++R(0x0C)) {
        if (mm1l_draw_object(m)) { return; }
    }
}

static void ufo_frame(Mm1lMachine *m, uint8_t d04, uint8_t d05, uint8_t d06, uint8_t d07, int leaving)
{
    unsigned c;
    int x;
    R(0x04) = d04;
    R(0x05) = d05;
    R(0x06) = d06;
    R(0x07) = d07;
    c = (unsigned)R(A_OBJ_X_FRAC) + d04;               /* 6:BD76 @ufo_move_coord */
    R(A_OBJ_X_FRAC) = (uint8_t)c;
    R(A_OBJ_X_FRAC + 1u) = (uint8_t)c;
    R(A_OBJ_X) = (uint8_t)(R(A_OBJ_X) + d05 + (c >> 8));
    R(A_OBJ_X + 1u) = R(A_OBJ_X);
    c = (unsigned)R(A_OBJ_Y_FRAC) + d06;
    R(A_OBJ_Y_FRAC) = (uint8_t)c;
    R(A_OBJ_Y_FRAC + 1u) = (uint8_t)c;
    R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) + d07 + (c >> 8));
    R(A_OBJ_Y + 1u) = (uint8_t)(R(A_OBJ_Y) + 0x10u);
    draw_ufo(m);
    for (x = 0x6C; x >= 0; x -= 4) {                   /* the UFO hidden past the cell's edge */
        uint8_t ox = R(A_OAM + 7u + (unsigned)x);
        if (leaving ? ox < 0x38u : ox >= 0xC8u) { R(A_OAM + 4u + (unsigned)x) = 0xF8u; }
    }
    mm1l_nmi_wait(m);
}

/* 6:B978 @wily_animated: the UFO comes for Dr. Wily, lands, he gets in,
 * it rises and flies off. */
static void wily_animated(Mm1lMachine *m)
{
    int x;
    unsigned c;
    for (x = 0x1F; x >= 0; --x) { R(A_OBJ_Y + (unsigned)x) = 0xF8u; }
    R(Z_PAL_ALT) = 0xEBu;                              /* boss_show_dr_wily_palettes_table, 6:BDEB */
    R(Z_PAL_ORIG) = 0xEBu;
    R(Z_PAL_ALT + 1u) = 0xBDu;
    R(Z_PAL_ORIG + 1u) = 0xBDu;
    R(Z_PAL_TYPE) = 0x20u;
    R(Z_PAL_FLAG) = 1u;
    R(A_OBJ_POINTER + 2u) = 0x73u;
    R(A_OBJ_X + 2u) = 0x60u;
    R(A_OBJ_Y + 2u) = 0x74u;
    R(A_OBJ_FLAG + 2u) = 0u;
    R(A_OBJ_FRAMESET + 2u) = 0u;
    R(A_OBJ_TIMER + 2u) = 0u;
    R(A_OBJ_FROZEN + 2u) = 0u;
    R(Z_TIMER) = 0x60u;
    do {
        draw_ufo(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    R(A_OBJ_FRAMESET + 2u) = 0u;
    R(A_OBJ_FRAMESET) = 0u;
    R(A_OBJ_FRAMESET + 1u) = 0u;
    R(A_OBJ_TIMER) = 0u;
    R(A_OBJ_TIMER + 1u) = 0u;
    R(A_OBJ_FROZEN) = 0u;
    R(A_OBJ_FROZEN + 1u) = 0u;
    R(A_OBJ_FROZEN + 2u) = 0u;
    R(A_OBJ_FLAG) = 0u;
    R(A_OBJ_X_FRAC) = 0u;
    R(A_OBJ_Y_FRAC) = 0u;
    R(A_OBJ_POINTER + 2u) = 0x71u;
    R(A_OBJ_X) = 0xE4u;
    R(A_OBJ_Y) = 0x48u;
    R(A_OBJ_POINTER) = 0x74u;
    R(A_OBJ_POINTER + 1u) = 0x75u;
    mm1l_track_queue(m, 0x11u);                        /* track_wily_ufo */
    do { ufo_frame(m, 0x60u, 1u, 0u, 0u, 0); } while (R(A_OBJ_X) < 0x5Fu || R(A_OBJ_X) >= 0x61u);
    do { ufo_frame(m, 0u, 0u, 0x80u, 0u, 0); } while (R(A_OBJ_Y) < 0x6Cu);
    R(A_OBJ_FRAMESET + 1u) = 0u;
    R(A_OBJ_POINTER + 1u) = 0x76u;
    R(A_OBJ_FLAG + 2u) = F_RIGHT;
    do {                                               /* @ufo_prepare_leave */
        c = (unsigned)R(A_OBJ_Y_FRAC) - 0x80u;
        R(A_OBJ_Y_FRAC) = (uint8_t)c;
        R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) - ((c >> 8) & 1u));
        draw_ufo(m);
        mm1l_nmi_wait(m);
    } while (R(A_OBJ_Y) >= 0x50u);
    R(Z_TIMER) = 0x40u;
    do {                                               /* he waves */
        if ((R(Z_TIMER) & 7u) == 0u) {
            R(A_OBJ_Y + 2u) = (uint8_t)(R(A_OBJ_Y + 2u) + ((R(Z_TIMER) & 8u) ? 2u : 0xFCu));
        }
        draw_ufo(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    R(A_OBJ_Y + 2u) = 0x70u;
    R(A_OBJ_POINTER + 2u) = 0x72u;
    R(Z_TIMER) = 0x20u;
    do {
        draw_ufo(m);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    do {                                               /* @ufo_prepare_go */
        c = (unsigned)R(A_OBJ_Y_FRAC) + 0x80u;
        R(A_OBJ_Y_FRAC) = (uint8_t)c;
        R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) + (c >> 8));
        draw_ufo(m);
        mm1l_nmi_wait(m);
    } while (R(A_OBJ_Y) < 0x6Cu);
    R(A_OBJ_Y + 2u) = 0xF8u;
    R(A_OBJ_POINTER + 1u) = 0x75u;
    do { ufo_frame(m, 0u, 0u, 0x80u, 0xFFu, 0); } while (R(A_OBJ_Y) >= 0x48u);
    do { ufo_frame(m, 0x60u, 1u, 0u, 0u, 1); } while (R(A_OBJ_X) < 0x1Bu || R(A_OBJ_X) >= 0x1Du);
}

/* 6:B775 @start ... 6:B977: the boss's show -- he drops in (the palette
 * flashing), lands, poses, his name and CLEAR POINTS spelled out, the
 * points' roulette; the music off, NMIs off. */
static void boss_show(Mm1lMachine *m)
{
    uint8_t x, y;
    mm1l_track_queue(m, 0x1Cu);                        /* track_press_start */
    mm1l_track_queue(m, 0x02u);                        /* track_boss_show */
    ++R(Z_SCREEN);
    R(Z_TIMER) = 0u;
    R(Z_PAL_FLAG) = 0x48u;
    R(Z_PAL_ALT) = 0xCBu;                              /* $BDCB, $BE0B */
    R(Z_PAL_ALT + 1u) = 0xBDu;
    R(Z_PAL_ORIG) = 0x0Bu;
    R(Z_PAL_ORIG + 1u) = 0xBEu;
    R(Z_PAL_TYPE) = 0x10u;
    x = (uint8_t)(R(Z_STAGE) << 2);
    R(A_OBJ_Y_SPEED) = RD(0xBEE6u + x);
    R(A_OBJ_Y_SPEED_FRAC) = RD(0xBEE7u + x);
    R(A_OBJ_X + 1u) = RD(0xBEE8u + x);
    R(A_OBJ_X_FRAC + 1u) = RD(0xBEE9u + x);
    R(A_OBJ_Y) = RD(0xBECBu + x);
    R(A_OBJ_Y_FRAC) = 0u;
    R(A_OBJ_X) = RD(0xBECCu + x);
    R(A_OBJ_X_FRAC) = 0u;
    R(A_OBJ_FLAG) = RD(0xBECDu + x);
    R(A_OBJ_POINTER) = RD(0xBF02u + R(Z_STAGE));
    do {                                               /* 6:B7DA @loop_16 */
        if (R(Z_STAGE) == STAGE_GUTSMAN && R(Z_TIMER) < 8u) {
            (void)show_slot(m, 0u, 0u);
        } else {
            if (R(Z_STAGE) == STAGE_GUTSMAN) { R(A_OBJ_POINTER) = 0x53u; }
            (void)show_move(m, 0u);
        }
        mm1l_nmi_wait(m);
    } while (++R(Z_TIMER) != 0x40u);
    R(Z_TIMER) = 3u;
    R(A_OBJ_POINTER) = RD(0xBF09u + R(Z_STAGE));
    R(A_OBJ_FLAG) = 0x40u;
    do {
        (void)show_slot(m, 0u, 0u);
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    R(A_OBJ_PPU_ADDR) = 0x07u;
    R(Z_TILES_20SIZE) = 0xB9u;
    R(A_OBJ_PPU_ADDR + 1u) = 0xF0u;
    R(Z_OBJECT_POINTER) = 0xF0u;
    R(Z_TILES_ADDRESS) = 0u;
    R(A_OBJ_FRAMESET) = 0u;
    R(A_OBJ_TIMER) = 0u;
    R(Z_TIMER) = 0x78u;
    do {                                               /* 6:B83C @loop_17: his pose */
        uint16_t anim = RD16((uint16_t)(0xBF1Eu + ((unsigned)R(Z_STAGE) << 1)));
        uint8_t a;
        R(0x04) = (uint8_t)(anim & 0xFFu);
        R(0x05) = (uint8_t)(anim >> 8);
        y = (uint8_t)(R(A_OBJ_TIMER) << 1);
        a = RD(anim + y);
        if (a == 0xFFu) {
            y = 0u;
            R(A_OBJ_TIMER) = 0u;
            a = RD(anim);
        }
        R(A_OBJ_POINTER) = a;
        ++R(A_OBJ_FRAMESET);
        ++y;
        if (R(A_OBJ_FRAMESET) == RD(anim + y)) {
            R(A_OBJ_FRAMESET) = 0u;
            ++R(A_OBJ_TIMER);
        }
        x = show_slot(m, 0u, 0u);
        if (R(Z_STAGE) == STAGE_BOMBMAN) {
            (void)show_bombman(m, x);
        } else if (R(Z_STAGE) == STAGE_WILY1) {
            dr_wily_draw_tiles(m);                     /* 6:BCF1 */
        }
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    /* 6:B891: the name, CLEAR POINTS */
    R(A_SCREEN_ATTR_ADDR) = 0x25u;
    R(A_SCREEN_ATTR_ADDR + 1u) = 0x90u;
    R(A_SCREEN_ATTR_DATA) = 0u;
    print_string(m, R(Z_STAGE), 7u);
    R(A_SCREEN_ATTR_ADDR + 1u) = 0xD0u;
    print_string(m, 9u, 0x0Cu);
    R(A_OBJ_X) = 0xB0u;
    R(A_OBJ_Y) = 0x80u;
    R(0x0D) = 0xF0u;
    R(0x0E) = 0xF0u;
    R(0x0F) = 0xF0u;
    (void)print_digits(m, 0x44u, 3u);
    R(Z_TIMER) = (uint8_t)((R(Z_NMI_FRAME) & 0x0Fu) + 0x28u + m->carry);
    R(A_OBJ_FRAMESET) = 0xFFu;
    do {                                               /* 6:B8D9 @loop_18: the roulette */
        uint8_t a;
        a = ++R(A_OBJ_FRAMESET);
        if (a == 5u) {
            a = 0xFBu;
        } else if (a == 6u) {
            a = 0u;
            R(A_OBJ_FRAMESET) = 0u;
        }
        R(0x0D) = (uint8_t)(a + 0xF5u);
        x = print_thousand(m, 2u);
        R(A_OAM + 4u + x) = 0xF8u;
        if ((R(Z_NMI_FRAME) & 3u) == 0u) { mm1l_track_queue(m, 0x21u); }   /* track_points */
        mm1l_nmi_wait(m);
    } while (--R(Z_TIMER) != 0u);
    if (R(Z_STAGE) == STAGE_WILY1) {
        R(A_OBJ_FRAMESET) = 0x0Fu;
        R(0x0E) = 0xF0u;
        R(0x0D) = 0xF2u;
        (void)print_thousand(m, 3u);
    } else if (R(A_OBJ_FRAMESET) == 5u) {
        R(0x0D) = 0xF1u;
        (void)print_thousand(m, 3u);
    }
    {
        uint8_t a = (uint8_t)((R(A_OBJ_FRAMESET) + 5u) << 1);
        R(Z_CLEAR_POINTS) = a;
        R(Z_CLEAR_POINTS) = (uint8_t)((uint8_t)(a << 2) + a);
    }
    for (x = 0x48u; x != 0u; --x) { mm1l_nmi_wait(m); }
    if (R(Z_STAGE) == STAGE_WILY1) { wily_animated(m); }   /* 6:B978 @wily_animated */
    /* 6:B953 @init_stage_common */
    mm1l_track_queue(m, 0xFEu);
    mm1l_track_queue(m, 0xFFu);
    mm1l_nmi_wait(m);
    mm1l_nmi_wait(m);
    --R(Z_SCREEN);
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) & 0x7Fu);
    WR(0x2000, R(Z_PPU_CTRL));
    R(Z_PPU_MASK) = (uint8_t)(R(Z_PPU_MASK) & 0x06u);
    WR(0x2001, R(Z_PPU_MASK));
}

/* 6:B547 _stage_select: the screen (both nametables, the frames, the
 * names, PRESS START, the palettes, the six portraits), then the cursor
 * (Left/Right, blinking), Start: the boss's show. */
static void stage_select(Mm1lMachine *m)
{
    uint8_t x, y, a;
    int i;
    if (m->knob_got >= 0) { R(Z_GOT_WEAPON) = (uint8_t)m->knob_got; }  /* (MM1_GOT, at 6:B547 too) */
    R(0x0C) = 2u;
    WR(0x2006, 0x20u);
    WR(0x2006, 0x00u);
    do {                                               /* 6:B555: 960 blanks, 64 zeros, twice */
        for (i = 0; i < 15 * 0x40; ++i) { WR(0x2007, 0x20u); }
        for (i = 0; i < 0x40; ++i) { WR(0x2007, 0x00u); }
        R(0x0D) = 0u;
    } while (--R(0x0C) != 0u);
    WR(0x2006, 0x27u);
    WR(0x2006, 0xD0u);
    for (i = 0; i < 8; ++i) { WR(0x2007, 0x50u); }
    for (i = 0; i < 8; ++i) { WR(0x2007, 0x55u); }
    for (i = 0; i < 8; ++i) { WR(0x2007, 0x05u); }
    R(0x0C) = 0u;
    R(0x0D) = 0u;
    for (;;) {                                         /* 6:B5A2 @mainloop_1: a frame each */
        uint16_t at = RD16((uint16_t)(0xBE87u + ((unsigned)R(0x0C) << 1)));
        R(0x04) = (uint8_t)(at & 0xFFu);
        R(0x05) = (uint8_t)(at >> 8);
        x = R(0x0C);
        R(0x0E) = x == STAGE_WILY1 ? 0u : (uint8_t)(R(Z_GOT_WEAPON) & RD(0xBFCCu + x));
        y = 0u;
        do {                                           /* 6:B5C1 @loop_8: six rows of six */
            WR(0x2006, R(0x05));
            WR(0x2006, R(0x04));
            for (x = 6u; x != 0u; --x) {
                if (R(0x0C) < STAGE_GUTSMAN) {
                    a = RD(0xBE1Bu + y);
                    if (a == 0u) {
                        a = RD(0xBE3Fu + y);
                        if (a == 0u) { a = RD(0xBE63u + y); }
                    }
                } else if (R(0x0C) == STAGE_GUTSMAN) {
                    a = RD(0xBE3Fu + y);
                    if (a == 0u) { a = RD(0xBE63u + y); }
                } else {
                    a = RD(0xBE63u + y);
                }
                if (a == 0x21u && R(0x0E) != 0u) { a = 0u; }   /* the portrait's inside: blank once beaten */
                WR(0x2007, a);
                ++y;
            }
            {
                unsigned lo = (unsigned)R(0x04) + 0x20u;
                R(0x04) = (uint8_t)lo;
                R(0x05) = (uint8_t)(R(0x05) + (lo >> 8));
            }
        } while (y != 0x24u);
        WR(0x2006, R(0x05));
        WR(0x2006, R(0x04));
        x = R(0x0D);
        for (y = 7u; y != 0u; --y) { WR(0x2007, RD(0xBF6Fu + x)); ++x; }   /* the name */
        R(0x0D) = x;
        x = R(0x0C);
        a = (uint8_t)(RD(0xBE95u + x) + 8u);
        WR(0x2006, 0x23u);
        WR(0x2006, a);
        WR(0x2007, 0x88u);
        WR(0x2007, 0x22u);
        ++R(0x0C);
        if ((R(Z_GOT_WEAPON) & 0x7Eu) == 0x7Eu) {
            if (R(0x0C) == 7u) { break; }
        } else if (R(0x0C) == 6u) {
            break;
        }
    }
    /* 6:B655 @continue_3 */
    WR(0x2006, 0x23u);
    WR(0x2006, 0xCCu);
    WR(0x2007, 0xCCu);
    WR(0x2007, 0x33u);
    if ((R(Z_GOT_WEAPON) & 0x7Eu) != 0x7Eu) {
        x = 0u;
        for (y = 4u; y != 0u; --y) {                   /* PRESS START's strings */
            WR(0x2006, RD(0xBFACu + x));
            ++x;
            WR(0x2006, RD(0xBFACu + x));
            ++x;
            do {
                WR(0x2007, RD(0xBFACu + x));
                ++x;
            } while ((x & 7u) != 0u);
        }
    }
    R(Z_PAL_ADDR) = 0xABu;                             /* $BDAB */
    R(Z_PAL_ADDR + 1u) = 0xBDu;
    mm1l_palette_update_do(m, 0x20u);
    if (R(Z_GOT_WEAPON) & 0x08u) {
        R(Z_PAL_ADDR) = 0xDBu;                         /* $BDDB */
        R(Z_PAL_ADDR + 1u) = 0xBDu;
        mm1l_palette_update_do(m, 0x10u);
    }
    mm1l_init_sprites(m, 0u, 0x40u);
    x = 4u;
    R(Z_STAGE) = 0u;
    do {                                               /* 6:B6BB @loop_13: the portraits */
        y = (uint8_t)(R(Z_STAGE) << 2);
        R(0x0C) = x;
        for (i = 0; i < 4; ++i) { R(0x0Du + (unsigned)i) = RD(0xBECAu + y + (unsigned)i); }
        x = show_sprites(m, R(0x0C));
    } while (++R(Z_STAGE) != STAGE_WILY1);
    mm1l_track_queue(m, 0x01u);                        /* track_stage_select */
    R(Z_SCREEN) = 0u;
    R(Z_SCREEN_X) = 0u;
    R(Z_PPU_CTRL) = (uint8_t)(R(Z_PPU_CTRL) | 0x80u);
    WR(0x2000, R(Z_PPU_CTRL));
    R(Z_STAGE) = 0u;
    R(Z_NMI_FRAME) = 0u;
    for (y = 0u; y != 0x0Au; ++y) {
        x = (uint8_t)(y << 2);
        R(A_SCREEN_ATTR_ADDR + x) = 0x23u;
        R(A_SCREEN_ATTR_DATA + x) = RD(0xBE9Cu + y);
    }
    for (y = 0u, x = 0u; y != 4u; ++y, x = (uint8_t)(x + 4u)) {
        R(A_SCREEN_ATTR_ADDR + 0x19u + x) = RD(0xBEA6u + y);
    }
    select_attributes(m, 0x55u);
    if (m->mega_picture) { mm1l_mega_leave(m, MM1L_MEGA_NONE); }   /* (the host's picture: drawn) */
    if (m->mega_pick >= 0) {                           /* (the host's pick: the show at once) */
        R(Z_STAGE) = (uint8_t)m->mega_pick;
        m->mega_pick = -1;
        if (!m->gauntlet) { boss_show(m); }            /* (the gauntlet's: straight to the stage) */
        return;
    }
    for (;;) {                                         /* 6:B721 @mainloop_2 */
        mm1l_nmi_wait(m);
        a = (uint8_t)(R(Z_JOY1_BITS) & 0xC8u);
        if (a != 0u) {
            int full;
            a &= 0xC0u;
            if (a == 0u) { break; }
            select_attributes(m, 0u);
            y = (uint8_t)(R(Z_STAGE) << 1);
            if (!(a & 0x80u)) { ++y; }                 /* Left: the table's second column */
            if ((R(Z_GOT_WEAPON) & 0x7Eu) == 0x7Eu) { y = (uint8_t)(y + 0x0Cu); }
            R(Z_STAGE) = RD(0xBEB0u + y);
            R(Z_NMI_FRAME) = 0xFFu;
            full = R(Z_QUEUE_PTR) == 0x10u;
            mm1l_track_queue(m, 0x1Fu);                /* track_select */
            if (!full) { continue; }                   /* (BNE: a full queue falls into @not_pressed) */
        }
        /* 6:B75E @not_pressed: the cursor blinks, 16 frames on, 16 off */
        if ((R(Z_NMI_FRAME) & 0x0Fu) == 0u) {
            select_attributes(m, (R(Z_NMI_FRAME) & 0x10u) ? 0u : 0x55u);
        }
    }
    boss_show(m);
}

/* 7:D846 _init_stage_select: the select's CHR (ten runs from banks 0 and
 * 2, $D81E/$D832), then bank 6's _stage_select. */
static void init_stage_select(Mm1lMachine *m)
{
    mm1l_bankswitch(m, 6u);
    WR(0x2006, 0u);
    WR(0x2006, 0u);
    R(0x0C) = 0u;
    do {
        uint8_t x = (uint8_t)(R(0x0C) << 1), n;
        mm1l_bankswitch(m, RD(0xD81Eu + x));
        R(0x04) = RD(0xD832u + x);
        R(0x05) = RD(0xD833u + x);
        n = RD(0xD81Fu + x);
        do {
            unsigned y;
            for (y = 0u; y < 256u; ++y) { WR(0x2007, RD((uint16_t)((R(0x04) | R(0x05) << 8) + y))); }
            ++R(0x05);
        } while (--n != 0u);
    } while (++R(0x0C) != 0x0Au);
    mm1l_bankswitch(m, 6u);
    stage_select(m);                                   /* 6:BFF6 _stage_select_jmp */
    mm1l_bankswitch_05(m);
}

/* ---- the chain (bank 5) ----------------------------------------------------------- */

/* 5:9000 _init: two vblanks awaited (before the first NMI: no frame the
 * port counts), the RAM cleared, the PPU's shadows. */
static void init(Mm1lMachine *m)
{
    memset(m->ram, 0, sizeof m->ram);
    R(0x05) = 8u;                                      /* the clear's pointer, left */
    R(Z_PPU_CTRL) = 0x10u;
    R(Z_PPU_MASK) = 0x06u;
}

/* 5:9038 _game_over: the title's (stage $0A's) CHR and palette, the
 * title or the game over screen; the score cleared, two lives. */
static void game_over(Mm1lMachine *m)
{
    int x;
    R(Z_CURRENT_BOSS) = R(Z_STAGE);
    R(Z_STAGE) = 0x0Au;
    mm1l_tiles_init(m);
    mm1l_init_stage_palette_special_blockset(m);
    title_game_over_screen(m);
    for (x = 7; x >= 0; --x) { R(Z_SCORE + (unsigned)x) = 0u; }
    R(Z_1UP) = 2u;
    R(Z_STAGE) = R(Z_CURRENT_BOSS);
}

/* 5:905A _back_to_stage_select: energy and the weapons full; the select
 * unless the game over screen's CONTINUE ($BC). */
static void back_to_stage_select(Mm1lMachine *m)
{
    int x;
    for (x = 7; x >= 0; --x) { R(Z_HP + (unsigned)x) = 0x1Cu; }
    if (R(Z_STAGE_SELECT_FLAG) == 0u) {
        if (m->mega && m->mega_pick < 0) { mm1l_mega_leave(m, MM1L_MEGA_QUIT); }   /* (GAME OVER's STAGE SELECT) */
        init_stage_select(m);
    }
}

/* 5:906A _stage_start: a Wily stage's clear points; the stage's CHR (its
 * palette and special blocks: 5:907E _init_palette_special_blockset). */
static void stage_start(Mm1lMachine *m)
{
    uint8_t x;
    if (m->knob_stage >= 0) {                          /* (the capture's MM1_STAGE) */
        R(Z_STAGE) = (uint8_t)m->knob_stage;
        if (m->knob_stage_once) { m->knob_stage = -1; }   /* (MM1_STAGE_ONCE: Wily 4 on into the ending) */
    }
    if (m->knob_got >= 0) { R(Z_GOT_WEAPON) = (uint8_t)m->knob_got; }  /* (MM1_GOT) */
    if (m->first_stage >= 0) {                         /* (the host's: the first stage start becomes this) */
        R(Z_STAGE) = (uint8_t)m->first_stage;
        m->first_stage = -1;
    }
    if (m->wily_start >= 6 && R(Z_STAGE) == 6u) {      /* (the host's: Wily 1's pick starts at Wily n) */
        R(Z_STAGE) = (uint8_t)m->wily_start;
        m->wily_start = 0;
    }
    m->dying = 0;
    x = R(Z_STAGE);
    if (x >= 6u) { R(Z_CLEAR_POINTS) = RD(0x942Au - 6u + x); }
    R(Z_SCORE_BALL) = 0u;
    R(Z_CHECKPOINT) = 0u;
    if (m->ckpt_every > 0) { R(Z_CHECKPOINT) = (uint8_t)((m->ckpt_every - 1) * 12); }
    mm1l_event(m, MM1L_EVT_STAGE, x);
    mm1l_tiles_init(m);
}

void mm1l_main(Mm1lMachine *m)
{
    jmp_buf out, flow;
    volatile int at = 0;
    int c;
    m->exit_jmp = &out;
    if (setjmp(out) != 0) {
        m->exit_jmp = NULL;
        m->flow_jmp = NULL;
        return;
    }
    m->flow_jmp = &flow;
    c = setjmp(flow);                                  /* the flow's JMPs (mm1l_flow): the stack reset */
    if (c != 0) { at = c; }
    for (;;) {
        switch (at) {
        case 0:
            /* 7:C008 reset */
            WR(0x2000, 0x01u);
            WR(0x2001, 0x06u);
            WR(0xC005, 5u);                            /* farjmp _init: the register, not $42 */
            init(m);
            at = MM1L_FLOW_GAME_OVER;
            R(Z_GOT_WEAPON) = m->mega_got;             /* (the host's: 0 unless it set some) */
            if (m->mega_pick >= 0 || m->mega_picture) {   /* (the host's start: past the title) */
                R(Z_1UP) = 2u;
                at = MM1L_FLOW_BACK_TO_SELECT;
            }
            break;
        case MM1L_FLOW_GAME_OVER:
            mm1l_event(m, (R(Z_1UP) & 0x80u) ? MM1L_EVT_GAME_OVER : MM1L_EVT_TITLE, 0);
            game_over(m);
            mm1l_event(m, R(Z_STAGE_SELECT_FLAG) ? MM1L_EVT_CONTINUE : MM1L_EVT_TO_SELECT, 0);
            at = MM1L_FLOW_BACK_TO_SELECT;
            break;
        case MM1L_FLOW_BACK_TO_SELECT:
            back_to_stage_select(m);
            at = MM1L_FLOW_STAGE_START;
            break;
        case MM1L_FLOW_STAGE_START:
            stage_start(m);
            at = MM1L_FLOW_INIT_PALETTE;
            break;
        case MM1L_FLOW_INIT_PALETTE:
            mm1l_init_stage_palette_special_blockset(m);
            at = MM1L_FLOW_INIT_REGULAR;
            break;
        case MM1L_FLOW_STAGE_LOOP:
            mm1l_stage_loop(m);
            break;
        default:
            if (m->knob_boss_room > 0 && !m->knob_boss_room_respawn && R(Z_STAGE) < 6u) {
                /* MM1_BOSS_ROOM: the stage's start goes on as MM1's own
                 * respawn does (7:C262) from a screen past checkpoint 1's
                 * -- its respawn room the boss's (MM1_START_SEG) -- so the
                 * room's sprite set (his CHR, his weapon's, their palettes)
                 * is loaded as the scroll into his room loads it; then
                 * here again (its JMP _init_regular). */
                m->knob_boss_room_respawn = 1;
                R(A_OBJ_SCREEN) = RD(0xC2D4u + R(Z_STAGE));   /* checkpoint_1_active_room_table */
                mm1l_respawn_room(m);
            }
            mm1l_init_regular(m);
            if (m->knob_boss_room > 0 && !m->knob_boss_room_done) {
                m->knob_boss_room_done = 1;
                mm1l_boss_room_poke(m);
            }
            mm1l_stage_loop(m);
            break;
        }
    }
}
