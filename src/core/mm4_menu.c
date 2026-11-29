/* mm4_menu.c -- Mega Man 4's weapon menu (Start in a stage), bank $3C
 * $9600, transcribed (docs/MM456_PORT_PLAN.md, P5).
 *
 * The stage's state kept ($45-$4E, the palette in $07B0), the menu drawn
 * as stage $10's screen 3 with CHR set $14, the bars of what Mega Man has
 * ($B0-$BE: bit 7 owned), lives and E-tanks; the cursor ($0138: a cell of
 * two columns of seven, 7 the E-tank) moved by the pads ($9922), A or
 * Start picks: an E-tank fills his energy, a weapon ($9B71: its $A0)
 * returns to the stage with its CHR ($30 + weapon) and colours ($9B04). */
#include "core/mm4_game.h"

#include "core/mm4_enemies.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $00 = the nametable's high bits for the menu's row writes: $04, or $08
 * in a room drawn on the lower nametables ($2B bit 5). */
static void nt_hi(Mm4Machine *m)
{
    R(0x00) = 4u;
    if (R(0x2B) & 0x20u) { R(0x00) = 8u; }
}

/* $9885: bar y (a weapon's energy, $B0,y: 28 units in 7 tiles $9B5D) queued
 * at $9B4E/$9B3F. */
static void menu_bar(Mm4Machine *m, uint8_t y)
{
    uint8_t x;
    R(0x0780) = 4u;
    if (R(0x2B) & 0x20u) { R(0x0780) = 8u; }
    R(0x0780) |= RD(0x9B4Eu + y);
    R(0x0781) = RD(0x9B3Fu + y);
    R(0x0782) = 6u;
    R(0x00) = (uint8_t)(R(0x00B0u + y) & 0x1Fu);
    for (x = 0u; x != 7u; ++x) {
        uint8_t i = 4u, a = (uint8_t)(R(0x00) - 4u);
        if (R(0x00) < 4u) {
            i = R(0x00);
            a = 0u;
        }
        R(0x00) = a;
        R(0x0783u + x) = RD(0x9B5Du + i);
    }
    R(0x078A) = 0xFFu;
}

/* $98D0: the lives ($A1) and E-tanks ($A2), two digits each ($9B62). */
static void menu_counts(Mm4Machine *m)
{
    int y;
    for (y = 0x0A; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x9B62u + (unsigned)y); }
    R(0x0784) = (uint8_t)((R(0xA2) & 0x0Fu) | 0x70u);
    R(0x0783) = (uint8_t)((R(0xA1) >> 4) | 0x70u);
    R(0x0789) = (uint8_t)((R(0xA1) & 0x0Fu) | 0x70u);
    R(0x0788) = (uint8_t)((R(0xA2) >> 4) | 0x70u);
    nt_hi(m);
    R(0x0780) |= R(0x00);
    R(0x0785) |= R(0x00);
    R(0x19) = 0xFFu;
}

/* $9A86: an empty slot y ($9F28: its row blanked, $9F45/$9F54), the
 * sprites of its picture hidden. */
static void menu_blank(Mm4Machine *m, uint8_t y)
{
    int x;
    for (x = 0x1C; x >= 0; --x) { R(0x0780u + (unsigned)x) = RD(0x9F28u + (unsigned)x); }
    R(0x0780) = 4u;
    if (R(0x2B) & 0x20u) { R(0x0780) = 8u; }
    R(0x0780) |= RD(0x9F45u + y);
    R(0x078E) = R(0x0780);
    R(0x0781) = RD(0x9F54u + y);
    R(0x078F) = (uint8_t)(R(0x0781) | 0x20u);
    R(0x18) = 0xFFu;
    switch (y) {
    case 1u: R(0x0214) = 0xF8u; break;
    case 2u: R(0x021C) = 0xF8u; break;
    case 3u: R(0x0218) = 0xF8u; break;
    case 5u: R(0x0220) = 0xF8u; break;
    case 7u: R(0x0210) = 0xF8u; break;
    default: break;
    }
}

/* $9A3A: the cursor's sprites ($023C-$026B) by the cell and the blink ($95). */
static void menu_cursor(Mm4Machine *m)
{
    uint8_t y, x;
    int i;
    for (i = 0x2F; i >= 0; --i) { R(0x023Cu + (unsigned)i) = 0xF8u; }
    R(0x00) = (uint8_t)((R(0x95) >> 3) & 1u);
    y = RD(0x9D3Fu + (uint8_t)((R(0x0138) << 1) + R(0x00)));
    x = 0u;
    for (;;) {
        uint8_t a = RD(0x9D63u + y);
        if (a != 0u) {
            R(0x023Cu + x) = a;
            R(0x023Du + x) = RD(0x9D64u + y);
            R(0x023Eu + x) = RD(0x9D65u + y);
            R(0x023Fu + x) = RD(0x9D66u + y);
            y = (uint8_t)(y + 4u);
            x = (uint8_t)(x + 4u);
            continue;
        }
        a = RD(0x9D64u + y);                           /* $9A7D: a link, or the end */
        if (a == 0u) { return; }
        y = a;
    }
}

/* $9992: the old cell's name unlit and the new one's lit ($9C08/$9B90 rows,
 * $9D30 its sprite's palette), its picture's sprites ($9C70), the cursor. */
static void menu_select(Mm4Machine *m)
{
    uint8_t x, y, a;
    nt_hi(m);
    y = R(0x0139);
    x = RD(0x9D30u + y);
    if (x != 0u) { R(0x0202u + x) = 0u; }
    x = RD(0x9BF9u + y);
    y = 0u;
    a = (uint8_t)(RD(0x9C08u + x) | R(0x00));
    if (a == 0u) { a = RD(0x9C08u + x); }
    while (a != 0xFFu) {
        R(0x0780u + y) = a;
        ++y;
        ++x;
        a = RD(0x9C08u + x);
    }
    x = R(0x0138);                                     /* $99C5 */
    a = RD(0x9D30u + x);
    if (a != 0u) { R(0x0202u + a) = 3u; }
    x = RD(0x9B81u + R(0x0138));
    a = (uint8_t)(RD(0x9B90u + x) | R(0x00));
    if (a == 0u) { a = RD(0x9B90u + x); }
    for (;;) {
        R(0x0780u + y) = a;
        if (a == 0xFFu) { break; }
        ++y;
        ++x;
        a = RD(0x9B90u + x);
    }
    R(0x19) = a;
    R(0x0139) = R(0x0138);
    a = RD(0x9C71u + R(0x0138));
    if (a != 0u) {
        y = (uint8_t)(a << 4);
        for (x = 0u; x != 0x10u; x = (uint8_t)(x + 4u)) {
            R(0x022Cu + x) = RD(0x9C70u + y);
            R(0x022Du + x) = RD(0x9C71u + y);
            R(0x022Eu + x) = RD(0x9C72u + y);
            R(0x022Fu + x) = RD(0x9C73u + y);
            y = (uint8_t)(y + 4u);
        }
    } else {
        R(0x022C) = 0xF8u;
        R(0x0230) = 0xF8u;
        R(0x0234) = 0xF8u;
        R(0x0238) = 0xF8u;
    }
    menu_cursor(m);
}

/* $9922: the pads: left/right across the columns ($9B6D; owned cells
 * only, the E-tank row 7 apart), up/down within one ($9B6F). */
static void menu_move(Mm4Machine *m)
{
    uint8_t x, y, a;
    if (R(0x14) & 3u) {
        x = (uint8_t)((R(0x14) & 3u) >> 1);
        if (R(0x0138) != 7u) {
            a = (uint8_t)((R(0x0138) + RD(0x9B6Du + x)) & 0x0Fu);
            R(0x0138) = a;
            if (a == 7u) { menu_select(m); return; }
            y = a;
            R(0x00) = (uint8_t)(a & 8u);
            for (;;) {                                 /* $9943 */
                x = RD(0x9B71u + y);
                a = R(0x00B0u + x);
                R(0x0138) = y;
                if (a & 0x80u) { menu_select(m); return; }
                if (y != R(0x00)) {
                    --y;
                    continue;
                }
                y = (uint8_t)(R(0x00) | 7u);           /* $9955 */
                if (y == 0x0Fu) { y = 0x0Eu; }
            }
        }
    }
    if (!(R(0x14) & 0x0Cu)) { menu_select(m); return; }   /* $9962 */
    x = (uint8_t)((R(0x14) & 0x0Cu) >> 3);
    for (;;) {                                         /* $996C */
        a = R(0x0138);
        R(0x00) = (uint8_t)(a & 8u);
        R(0x0138) = (uint8_t)(((a + RD(0x9B6Fu + x)) & 7u) | R(0x00));
        if (R(0x0138) == 0x0Fu) { continue; }
        y = R(0x0138);
        if (y == 7u) { break; }
        if (R(0x00B0u + RD(0x9B71u + y)) & 0x80u) { break; }
    }
    menu_select(m);
}

/* $9665/$97C3: screen $1C's 64 blocks drawn now, one a pass ($E262, $C330). */
static void draw_screen(Mm4Machine *m)
{
    R(0x1D) = 0x40u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the drawing (rendering off): taken here */
        mm4_lag(m, MM4_LAG_CHR, 0xFFu);                /* (P6) ... in the block's bank switch ($D2CE): cFF */
        R(0x1D) |= 0x80u;
        mm4_draw_block(m);
        mm4_screen_update_now(m);
        ++R(0x1D);
    } while ((R(0x1D) & 0x3Fu) != 0u);
    R(0x1D) = 0u;
}

void mm4_menu(Mm4Machine *m)
{
    int y;
    uint8_t x, a;
    R(0x9A) = 0u;
    R(0x45) = R(0x22);
    R(0x46) = R(0xFC);
    R(0x47) = R(0x1C);
    R(0x48) = R(0xF0);
    R(0x49) = R(0xFD);
    R(0x4A) = R(0xFA);
    for (y = 3; y >= 0; --y) {
        R(0x4Bu + (unsigned)y) = R(0x06F0u + (unsigned)y);
        R(0x06F0u + (unsigned)y) = 0u;
    }
    for (y = 0x1F; y >= 0; --y) {
        R(0x07B0u + (unsigned)y) = R(0x0620u + (unsigned)y);
        R(0x0620u + (unsigned)y) = R(0x0600u + (unsigned)y);
    }
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x14u);
    R(0xFC) = 0u;
    R(0xF0) = 0u;
    R(0xFA) = 0u;
    R(0x22) = 0x10u;
    R(0x1C) = 3u;
    draw_screen(m);
    for (y = 0x1F; y >= 0; --y) { R(0x0620u + (unsigned)y) = RD(0x9AE3u + (unsigned)y); }
    R(0x10) = 0x0Eu;
    R(0xBE) = 0x9Cu;
    for (y = 0x2B; y >= 0; --y) { R(0x0200u + (unsigned)y) = RD(0x9E51u + (unsigned)y); }
    do {                                               /* $9699 */
        uint8_t k = R(0x10);
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);
        if (R(0x00B0u + k) & 0x80u) { menu_bar(m, k); }
        else { menu_blank(m, k); }
        mm4_screen_update_now(m);
    } while (!(--R(0x10) & 0x80u));
    menu_counts(m);
    mm4_screen_update_now(m);
    mm4_render_on(m);
    R(0x00) = 1u;
    if (R(0x2B) & 0x20u) { ++R(0x00); }
    R(0xFD) |= R(0x00);
    mm4_thread_wait(m);
    mm4_fade_in(m);
    R(0x0139) = R(0x0138);
    for (;;) {                                         /* $96D7 */
        if (m->faults) { return; }
        if (R(0x14) & 0x90u) {                         /* $9720: A or Start */
            R(0x0131) = 0u;
            x = R(0x0138);
            if (x == 7u) {                             /* $96E8: an E-tank */
                if (R(0xB0) != 0x9Cu && R(0xA2) != 0u) {
                    uint8_t xr = 7u;                   /* X: the cell, then $FF15's 0 */
                    --R(0xA2);
                    do {                               /* $96F4 */
                        ++R(0xB0);
                        mm4_sfx_x(m, 0x29u, xr);
                        xr = 0u;
                        menu_bar(m, 0u);
                        R(0x19) = 0xFFu;
                        mm4_thread_timer(m, 8u);
                    } while (R(0xB0) != 0x9Cu);
                    R(0x0138) = 0u;
                    menu_counts(m);
                    mm4_thread_wait(m);
                    menu_select(m);
                    goto next;
                }
            } else {
                a = RD(0x9B71u + x);
                if (!(a & 0x80u)) {
                    R(0xA0) = a;
                    if (a != 0u) { R(0x0131) = (uint8_t)(a | 0x80u); }
                    break;
                }
            }
        }
        menu_move(m);                                  /* $96DD */
next:                                                  /* $96E0 */
        ++R(0x95);
        mm4_thread_wait(m);
    }
    R(0x30) = 0u;                                      /* $973A */
    if (x == 0x0Au || x == 0x0Bu || x == 0x0Cu) {       /* Rush: his picture a moment */
        uint8_t keep = R(0x0138);
        R(0x0138) = (uint8_t)(R(0x0138) + 5u);
        R(0x95) = 0u;
        do {
            menu_cursor(m);
            mm4_thread_wait(m);
            ++R(0x95);
        } while ((R(0x95) & 0x0Fu) != 0u);
        mm4_thread_timer(m, 0x14u);
        R(0x0138) = keep;
        x = 0u;                                        /* ($FF15's X) */
    }
    mm4_sfx_x(m, 0x30u, x);                            /* $976F */
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x15u);
    R(0x22) = R(0x45);
    x = (uint8_t)(R(0x45) | 0x20u);
    if (x == 0x2Eu) {
        if (R(0xF9) == 0x0Bu) { x = 0x41u; }
    } else if (x == 0x2Bu && R(0xF9) == 0x13u) {
        x = 0x4Au;
    }
    mm4_chr_upload(m, x);
    mm4_chr_upload(m, (uint8_t)(R(0xA0) | 0x30u));
    R(0xFC) = R(0x46);
    R(0x1C) = R(0x47);
    if (R(0x1C) != 0u) { draw_screen(m); }
    for (y = 0x1F; y >= 0; --y) { R(0x0620u + (unsigned)y) = R(0x07B0u + (unsigned)y); }
    if (R(0x22) == 0x0Eu && R(0xF9) == 0x0Bu && R(0x056E) != 0u && R(0x0316) != 0xBCu) {
        static const uint16_t rows[2] = { 0x9E7Du, 0x9EE7u };   /* $97FC: Wily Machine 4's second form's rows */
        unsigned k, i;
        for (k = 0u; k < 2u; ++k) {
            uint8_t a;
            i = 0u;
            do {
                a = RD(rows[k] + i);
                R(0x0780u + i) = a;
                ++i;
            } while (a != 0x80u);
            mm4_lag(m, MM4_LAG_DRAW, 0xFEu);           /* an NMI in the drawing (rendering off): taken here */
            mm4_screen_update_now(m);
        }
    }
    x = 0u;                                            /* $981C: the weapon's colours */
    for (y = (int)(R(0xA0) << 2); x != 3u; ++y, ++x) { R(0x0631u + x) = RD(0x9B04u + (unsigned)y); }
    mm4_render_on(m);
    R(0xF0) = R(0x48);
    R(0xFD) = R(0x49);
    R(0xFA) = R(0x4A);
    for (x = 4u; x != 0u; --x) { mm4_slot_gone(m, x); }
    R(0x04C8) = 0u;
    mm4_thread_wait(m);
    if (R(0x0135) == 0x40u) {
        for (y = 0x0F; y >= 0; --y) {
            R(0x07B0u + (unsigned)y) = R(0x0620u + (unsigned)y);
            R(0x0620u + (unsigned)y) = 0x0Fu;
        }
    }
    mm4_fade_in(m);
    if (R(0x0135) == 0x40u) {
        for (y = 0x0F; y >= 0; --y) { R(0x0620u + (unsigned)y) = R(0x07B0u + (unsigned)y); }
    }
    for (y = 3; y >= 0; --y) { R(0x06F0u + (unsigned)y) = R(0x4Bu + (unsigned)y); }
    ++R(0x9A);
}
