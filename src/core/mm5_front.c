/* mm5_front.c -- Mega Man 5's front end (bank $17), transcribed.  See
 * mm5_front.h. */
#include "core/mm5_front.h"
#include "core/mm5_castle.h"
#include "core/mm5_ending.h"

#include "core/mm5_after.h"

#include "core/mm5_intro.h"
#include "core/mm5_objects.h"
#include "core/mm5_password.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define BITMASK   0xF2B2u

/* Pad bits as MM5 keeps them ($14 new, $16 held): A $80, B $40, Select $20,
 * Start $10, Up $08, Down $04, Left $02, Right $01. */

void mm5_clear_state(Mm5Machine *m)
{
    static const uint8_t k_zero[] = { 0x25, 0xAF, 0x52, 0x43, 0xFC, 0xFD, 0xFA, 0xFB };
    unsigned i;
    int y;
    R(0x00) = R(0x30);
    R(0x01) = R(0x2D);
    R(0x02) = R(0x2E);
    R(0x03) = R(0x32);
    R(0x04) = R(0x50);
    for (y = 0x0F; y >= 0; --y) {
        R(0x0030u + (unsigned)y) = 0u;
        R(0x0050u + (unsigned)y) = 0u;
    }
    for (i = 0u; i < sizeof k_zero; ++i) { R(k_zero[i]) = 0u; }
    R(0x05F0) = 0u;
    R(0x05F1) = 0u;
    R(0x05F2) = 0u;
    R(0x05F3) = 0u;
    R(0x05D0) = 0u;
    R(0x2D) = 0u;
    R(0x2E) = 0u;
    R(0x2F) = 0u;
    for (y = 0x3F; y >= 0; --y) {
        R(0x06C0u + (unsigned)y) = 0u;
        if (y < 0x1F) { R(0x0680u + (unsigned)y) = 0u; }
    }
    R(0x30) = R(0x00);
    if (R(0x00) == 0x16u || R(0x00) == 0x17u) {
        R(0x2D) = R(0x01);
        R(0x2E) = R(0x02);
        R(0x32) = R(0x03);
        R(0x50) = R(0x04);
    }
}

void mm5_front_palette(Mm5Machine *m, uint8_t y)
{
    unsigned x;
    for (x = 0u; x < 6u; ++x) { R(0xEAu + x) = RD(0x8B74u + y + x); }
    for (x = 0u; x < 0x20u; ++x) { R(0x0620u + x) = RD(0x8B7Au + (uint8_t)(y + x)); }
}

/* $178A29: A bytes of sprites from $8C96,y into OAM. */
static void front_sprites(Mm5Machine *m, uint8_t y, uint8_t a)
{
    uint8_t x = 0u;
    R(0x00) = a;
    do {
        R(0x0200u + x) = RD(0x8C96u + y);
        ++y;
        ++x;
    } while (x != R(0x00));
}

/* $1791C9: the copyright screen, 120 frames. */
static void copyright(Mm5Machine *m)
{
    int y;
    mm5_fade_out(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    mm5_fill_nt(m, 0x20u, 0u, 0u);
    for (y = 0x4F; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x9213u + (unsigned)y); }
    mm5_update_now(m);
    for (y = 0x0F; y >= 0; --y) { R(0x0620u + (unsigned)y) = RD(0x9262u + (unsigned)y); }
    R(0xEA) = 0xC2u;
    R(0xEB) = 0xC0u;
    mm5_render_on(m);
    mm5_fade_in(m);
    mm5_wait(m, 0x78u);
}

/* The queue's row at X: page A, four rows of a 4-wide cell from address lo
 * (the carries on), as $178AB0/$178B43 build them. */
static void cell_rows(Mm5Machine *m, uint8_t x, uint8_t page, uint8_t lo)
{
    unsigned s;
    R(0x0780u + x) = page;
    R(0x0787u + x) = page;
    R(0x078Eu + x) = page;
    R(0x0795u + x) = page;
    R(0x0781u + x) = lo;
    s = (unsigned)lo + 0x20u;
    R(0x0788u + x) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x078Fu + x) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x0796u + x) = (uint8_t)s;
}

/* $178A94: the faces of the bosses beaten ($6E) blanked, with rendering
 * off: their cells' tiles and sprites. */
static void faces_beaten(Mm5Machine *m)
{
    int y;
    for (y = 0x1C; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x8E52u + (unsigned)y); }
    R(0x00) = R(0x6E);
    R(0x01) = 0x0Eu;
    do {
        int c = (R(0x00) & 0x80u) != 0u;
        R(0x00) = (uint8_t)(R(0x00) << 1);
        if (c) {
            uint8_t yy = R(0x01), x;
            cell_rows(m, 0u, RD(0x8E6Fu + yy), RD(0x8E70u + yy));
            x = RD(0x8E7Fu + yy);
            R(0x02) = RD(0x8E80u + yy);
            do {
                R(0x0200u + x) = 0xF8u;
                x = (uint8_t)(x + 4u);
            } while (--R(0x02) != 0u);
            mm5_update_now(m);
        }
        R(0x01) = (uint8_t)(R(0x01) - 2u);
    } while (!(R(0x01) & 0x80u));
}

/* $178AF1: all eight beaten: the backdrop flashes, the middle cell opens. */
static void all_beaten(Mm5Machine *m)
{
    int y;
    uint8_t x;
    if (R(0x6E) != 0xFFu) { return; }
    R(0x9D) = 0x10u;
    do {
        R(0x0610) = (uint8_t)(R(0x0610) ^ 0x3Fu);
        R(0x18) = 0xFFu;
        mm5_wait(m, 2u);
    } while (--R(0x9D) != 0u);
    for (y = 0x21; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x8E8Fu + (unsigned)y); }
    R(0x19) = 0xFFu;
    for (x = 0u; x != 0x20u; ++x) { R(0x0220u + x) = RD(0x8EB1u + x); }
}

/* $178B2E: the queue that clears the select's middle: three copies of
 * $8E52's rows, their cells from $8ED1. */
static void select_clear_queue(Mm5Machine *m)
{
    int y;
    uint8_t x;
    for (y = 0x1C; y >= 0; --y) {
        uint8_t v = RD(0x8E52u + (unsigned)y);
        R(0x0780u + (unsigned)y) = v;
        R(0x079Cu + (unsigned)y) = v;
        R(0x07B8u + (unsigned)y) = v;
    }
    x = 0x38u;
    for (y = 4; y >= 0; y -= 2) {
        cell_rows(m, x, RD(0x8ED1u + (unsigned)y), RD(0x8ED2u + (unsigned)y));
        x = (uint8_t)(x - 0x1Cu);
    }
    R(0x19) = 0xFEu;
}

/* $178A4A: the stars' step (the near half twice as fast), then a frame of
 * the objects ($FF391); returns the X the draw leaves ($18 forwards, $FF
 * backwards: $9D's parity). */
static uint8_t stars_step(Mm5Machine *m)
{
    int x;
    for (x = 0x3C; x >= 0; x -= 4) {
        int k;
        for (k = 0; k < (x < 0x20 ? 2 : 1); ++k) {
            --R(0x02C3u + (unsigned)x);
            ++R(0x02C0u + (unsigned)x);
            if (R(0x02C0u + (unsigned)x) == 0xF0u) { R(0x02C0u + (unsigned)x) = 0u; }
        }
    }
    (void)mm5_objects_frame_c0(m, 0u);
    return (R(0x9D) & 1u) ? 0xFFu : 0x18u;
}

/* $178A7D: A frames of stars, slot 0's animation held at its frame; X and Y
 * kept in $09/$0A. */
static void stars_wait(Mm5Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    R(0x08) = a;
    R(0x09) = x;
    R(0x0A) = y;
    do {
        R(0x0570) = 0u;
        (void)stars_step(m);
    } while (--R(0x08) != 0u);
}

/* $178265: the boss's show: his screen, the curtain rising ($FA and the
 * split $9B), the stars, his pose, his name typed. */
static void boss_show(Mm5Machine *m)
{
    uint8_t x;
    int y;
    mm5_render_off(m);
    R(0x10) = 0u;
    R(0x23) = 3u;
    x = mm5_draw_screen(m);
    mm5_wait(m, 1u);
    mm5_render_on(m);
    mm5_music(m, 0x0Eu, x);
    for (y = 0x1F; y >= 0; --y) { R(0x0620u + (unsigned)y) = RD(0x8C32u + (unsigned)y); }
    for (y = 1; y >= 0; --y) {
        uint8_t s = (uint8_t)y;
        R(0x0300u + s) = 0x6Du;
        R(0x0348u + s) = 0u;
        R(0x0390u + s) = 0u;
        R(0x0528u + s) = 0u;
        mm5_anim_set(m, s, RD(0x8E50u + s));
        R(0x0378u + s) = 0x68u;
        R(0x0330u + s) = 0x80u;
    }
    R(0xEA) = 0xC8u;
    R(0xEB) = 0xCAu;
    R(0xFA) = 0x57u;
    R(0x9B) = 0xCEu;
    R(0x99) = 6u;
    R(0x05F1) = 0x96u;
    R(0x05F9) = 0u;
    R(0x05F5) = 0u;
    mm5_fade_in(m);
    do {
        ++R(0x95);
        R(0xFA) = (uint8_t)(R(0xFA) - 3u);
        R(0x9B) = (uint8_t)(R(0x9B) - 3u);
        --R(0x95);
        mm5_wait(m, 1u);
    } while (R(0xFA) != 0u);
    for (y = 0x3F; y >= 0; --y) { R(0x02C0u + (unsigned)y) = RD(0x8FE0u + (unsigned)y); }
    R(0xED) = 0x49u;
    do { (void)stars_step(m); } while (R(0x0540) != 6u);
    R(0x9D) = 0u;
    mm5_anim_set(m, 0u, RD(0x8DB3u + R(0x6C)));
    R(0x0301) = 0u;
    for (y = 0x0E; y >= 0; --y) { R(0x0611u + (unsigned)y) = 0x36u; }
    R(0x18) = 0xFFu;
    do {
        R(0x0570) = 0u;
        (void)stars_step(m);
        y = (R(0x9D) >> 1) & 7;
        R(0x0528) = (uint8_t)((R(0x0528) & 0xFBu) | RD(0x8DC3u + (unsigned)y));
    } while (y != 7);
    {
        uint8_t yy = (uint8_t)(R(0x6C) << 3);
        for (x = 0u; x != 8u; ++x, ++yy) {
            R(0x0610u + x) = RD(0x8C42u + x);
            R(0x0618u + x) = RD(0x8C4Au + yy);
            R(0x0638u + x) = RD(0x8C4Au + yy);
        }
    }
    R(0x18) = 0xFFu;
    do { x = stars_step(m); } while (R(0x0540) != RD(0x8DBBu + R(0x6C)));
    if (R(0x0558) == 0x20u) {                          /* his shot (Charge Man's?) */
        mm5_spawn_at(m, 0u, 1u, 0x21u);
        R(0x0301) = 0x6Du;
        R(0x0379) = 0x48u;
        do {
            R(0x0570) = 0u;
            x = stars_step(m);
        } while (R(0x0301) != 0u);
    }
    for (y = 4; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x8DCBu + (unsigned)y); }
    {
        uint8_t yy = (uint8_t)(R(0x26) << 4);
        do {
            uint8_t a = RD(0x8DD0u + yy);
            if (a != 0x20u) {
                R(0x0783) = a;
                R(0x19) = 0xFFu;
                stars_wait(m, 8u, x, yy);
            }
            ++yy;
            ++R(0x0781);
        } while (R(0x0781) != 0x17u);
        stars_wait(m, 0xB4u, x, yy);
    }
}

/* $1780E1: GAME START -- the stage select; returns 0 with a boss picked
 * ($26, $6C), -1 where the lift stops. */
static int stage_select(Mm5Machine *m)
{
    int y;
    uint8_t x;
    mm5_fade_out(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_clear_state(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    R(0x26) = 0x10u;
    R(0x27) = 0x0Fu;
    R(0x10) = 0u;
    R(0x23) = 2u;
    (void)mm5_draw_screen(m);
    R(0x10) = 8u;
    R(0x23) = 4u;
    (void)mm5_draw_screen(m);
    mm5_front_palette(m, 0x26u);
    front_sprites(m, 0x10u, 0xE4u);
    faces_beaten(m);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    mm5_music(m, 0x0Du, 0xF0u);
    all_beaten(m);
    R(0x10) = 1u;
    R(0x11) = 1u;
    R(0x14) = 0u;
    R(0x9D) = 0u;
    for (;;) {
        if (m->mega_picture && ++m->mega_picture > 6) { return -1; }   /* (the Mega Game's picture: drawn, left) */
        if (m->mega > 1) {                             /* (the Mega Game's pick: cell mega - 2, at once) */
            R(0x10) = (uint8_t)((m->mega - 2) / 3);
            R(0x11) = (uint8_t)((m->mega - 2) % 3);
            R(0x14) = 0x10u;
            m->mega = 1;
        }
        if (R(0x14) & 0x90u) {                         /* $1781CD: picked */
            uint8_t cell = (uint8_t)((R(0x10) << 1) + R(0x10) + R(0x11));
            R(0x12) = cell;
            R(0x26) = RD(0x8DA4u + cell);
            R(0x6C) = R(0x26);
            if (R(0x26) != 8u) { break; }
            if (R(0x6E) == 0xFFu) {
                mm5_sfx(m, 0x28u, 0xFFu);
                mm5_castle_map(m);                     /* $179272: Proto Man's castle */
                return m->faults ? -1 : 0;
            }
        } else {
            uint8_t a = (uint8_t)(R(0x14) & 0x0Fu);
            if (a != 0u) {
                if (a & 3u) {
                    uint8_t yy = (uint8_t)(a & 1u);
                    R(0x11) = (uint8_t)(R(0x11) + RD(0x8D90u + yy));
                    if (R(0x11) >= 3u) { R(0x11) = (uint8_t)(R(0x11) + RD(0x8D92u + yy)); }
                }
                if (R(0x14) & 0x0Cu) {
                    uint8_t yy = (uint8_t)((R(0x14) & 4u) >> 2);
                    R(0x10) = (uint8_t)(R(0x10) + RD(0x8D90u + yy));
                    if (R(0x10) >= 3u) { R(0x10) = (uint8_t)(R(0x10) + RD(0x8D92u + yy)); }
                }
                mm5_sfx(m, 0x27u, 0xFFu);
            }
            R(0x00) = RD(0x8D8Au + R(0x10));
            R(0x01) = RD(0x8D8Du + R(0x11));
            for (y = 0, x = 0u; y < 8; ++y, x = (uint8_t)(x + 4u)) {
                R(0x0200u + x) = (uint8_t)(R(0x00) + RD(0x8D94u + (unsigned)y));
                R(0x0203u + x) = (uint8_t)(R(0x01) + RD(0x8D9Cu + (unsigned)y));
                if (R(0x9D) & 8u) { R(0x0200u + x) = 0xF8u; }
            }
        }
        ++R(0x9D);                                    /* $1781C2 */
        mm5_wait(m, 1u);
        (void)mm5_joy(m);
    }
    /* $1781F0: the pick flashes, the select fades by the CHR and colours */
    mm5_sfx(m, 0x28u, 0xFFu);
    for (x = 8u; x != 0u; --x) {
        R(0x0610) = (uint8_t)(R(0x0610) ^ 0x3Fu);
        R(0x18) = 0xFFu;
        mm5_wait(m, 8u);
    }
    for (y = 0x0B; y >= 0; --y) { R(0x0604u + (unsigned)y) = 0x0Fu; }
    for (y = 0x0F; y >= 0; --y) { R(0x0630u + (unsigned)y) = RD(0x8C42u + (unsigned)y); }
    mm5_clear_oam(m, 0u);
    select_clear_queue(m);
    for (y = 5; y >= 0; --y) {
        int k;
        R(0xEA) = RD(0x8C8Au + (unsigned)y);
        for (k = 3; k >= 0; --k) {
            uint8_t o = R(0x0620u + (unsigned)k), d = RD(0x8C90u + (unsigned)y);
            R(0x0600u + (unsigned)k) = o >= d ? (uint8_t)(o - d) : 0x0Fu;
        }
        R(0x18) = 0xFFu;
        mm5_wait(m, 8u);
    }
    for (y = 0x1F; y >= 0; --y) {
        R(0x0600u + (unsigned)y) = 0x0Fu;
        R(0x0620u + (unsigned)y) = 0x0Fu;
    }
    R(0x18) = 0xFFu;
    mm5_wait(m, 1u);
    if (RD(BITMASK + R(0x6C)) & R(0x6E)) { return 0; }    /* beaten: no show */
    boss_show(m);
    return 0;
}

/* $17859C: after a death -- a life off ($BF) and the stage again from its
 * checkpoint (the furthest screen $69 against $9169, six bytes a stage
 * $6C: two of screen, room, look); none left: GAME OVER. */
static int death_continue(Mm5Machine *m)
{
    uint8_t y;
    if (R(0xBF) == 0u) {                              /* $1785E2: GAME OVER */
        int r = mm5_game_over(m);
        if (r < 0) { return -1; }
        if (r && m->mega) { m->mega_result = MM5_MEGA_QUIT; return -1; }   /* (the Mega Game's select) */
        return r ? stage_select(m) : 0;
    }
    --R(0xBF);
    R(0xF9) = 0u;
    R(0x29) = 0u;
    R(0x68) = 0u;
    R(0x00) = (uint8_t)(R(0x6C) << 1);
    y = (uint8_t)((R(0x00) << 1) + R(0x00));
    if (R(0x69) >= RD(0x9169u + y)) {
        R(0xF9) = RD(0x9169u + y);
        R(0x29) = RD(0x916Au + y);
        R(0x68) = RD(0x916Bu + y);
        if (R(0x69) >= RD(0x916Cu + y)) {
            R(0xF9) = RD(0x916Cu + y);
            R(0x29) = RD(0x916Du + y);
            R(0x68) = RD(0x916Eu + y);
        }
    }
    R(0x26) = R(0x6C);                                /* $178597 */
    return 0;
}

int mm5_front_run(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    R(0x95) = 0u;
    a = R(0x30);
    if (a == 7u)    { return death_continue(m); }            /* $17859C: a life lost */
    if (a == 0x10u) {                                 /* $17801F: after a Robot Master */
        int r;
        if (m->mega && R(0x6C) < 8u) {                /* (the Mega Game: his bit, his weapon, back) */
            uint8_t y = (uint8_t)(R(0x6C) << 1);
            R(0x6E) = (uint8_t)(R(0x6E) | RD(BITMASK + R(0x6C)));
            R(0x67) = R(0x6E);
            R(0x00B0u + RD(0x9111u + y)) = 0x9Cu;     /* (the password's table, $9111) */
            if (RD(0x9112u + y) != 0u) { R(0x00B0u + RD(0x9112u + y)) = 0x9Cu; }
            m->mega_result = MM5_MEGA_WON;
            return -1;
        }
        r = mm5_after_stage(m);
        if (r < 0) { return -1; }
        return r ? stage_select(m) : 0;
    }
    if (a == 0x23u) { mm5_ending(m, x); return -1; }  /* $178012: bank $0E $A000 */
    /* $178029 */
    mm5_music(m, 0xF0u, x);
    copyright(m);
    mm5_fade_out(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    mm5_mirroring(m, 1u);
    R(0x27) = 0x10u;                                  /* CAPCOM (table 2) and the title (table 0) */
    R(0x26) = 0x10u;
    R(0x10) = 8u;
    R(0x23) = 1u;
    (void)mm5_draw_screen(m);
    --R(0x27);
    R(0x10) = 0u;
    R(0x23) = 0u;
    (void)mm5_draw_screen(m);
    mm5_front_palette(m, 0x4Cu);
    R(0xFD) = 2u;
    mm5_render_on(m);
    mm5_fade_in(m);
    mm5_wait(m, 0x96u);
    x = 0xF0u;
    for (;;) {                                        /* $17807D */
        mm5_intro(m, x);
        mm5_front_palette(m, 0u);
        front_sprites(m, 0u, 0x10u);
        mm5_music(m, 0x49u, 0x10u);
        R(0xFD) = 0u;
        R(0x10) = 0xA0u;
        R(0x11) = 0x05u;
        mm5_fade_in(m);
        for (;;) {                                    /* $1780A0 */
            mm5_wait(m, 1u);
            (void)mm5_joy(m);
            if (R(0x14) & 0x90u) { goto picked; }
            if (R(0x14) & 0x2Cu) {
                mm5_sfx(m, 0x27u, 0xFFu);
                R(0x0200) = (uint8_t)(R(0x0200) ^ 0x10u);
            }
            if (R(0x10)-- == 0u) { --R(0x11); }
            if ((R(0x10) | R(0x11)) == 0u) { break; }
        }
        x = 0xFFu;
    }
picked:
    mm5_sfx(m, 0x28u, 0xFFu);
    if (R(0x0200) != 0xA7u && mm5_password(m) < 0) { return -1; }   /* PASS WORD first */
    return stage_select(m);
}

/* The Mega Game's (mm5_mega.c): $1780E1, the stage select, alone. */
int mm5_front_select(Mm5Machine *m)
{
    return stage_select(m);
}
