/* mm5_password.c -- Mega Man 5's PASS WORD screen (bank $17 $83BA-$8849),
 * transcribed.  See mm5_password.h.
 *
 * The grid is 6 x 6 sprites from $0210 (row $12, column $13: 24 bytes a
 * row); a dot is tile $8C (colour 0) or $8B (colour 1), the colour the
 * menu's cursor ($10: 0, 1, or 2 for END) picked.  A password is three
 * dots of each colour, one of each in each of three groups of cells
 * ($90E0/$90E4); a group's two dots give 3 (or 2) bits of the bosses
 * beaten ($6E, colour $8B) and of the energy tanks' ($6D, colour $8C). */
#include "core/mm5_password.h"

#include "core/mm5_front.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $17866A: the password's screen (stage $10's screen 1), its colours. */
void mm5_password_screen(Mm5Machine *m)
{
    mm5_fade_out(m);
    mm5_reset_vars(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    mm5_mirroring(m, 1u);
    R(0x26) = 0x10u;
    R(0x27) = 0x0Fu;
    R(0x10) = 0u;
    R(0x05F0) = 0u;
    R(0x05F1) = 0u;
    R(0x05F2) = 0u;
    R(0x05F3) = 0u;
    R(0x23) = 1u;
    (void)mm5_draw_screen(m);
    mm5_front_palette(m, 0x72u);
    mm5_render_on(m);
}

/* $17884A: text X ($9073) into the queue at $0780, $19 set; returns the X
 * it leaves (the text's length). */
uint8_t mm5_password_text(Mm5Machine *m, uint8_t x)
{
    uint8_t y = RD(0x9073u + x), a;
    x = 0u;
    for (;;) {
        a = RD(0x9078u + y);
        R(0x0780u + x) = a;
        if (a == 0xFFu) { break; }
        ++y;
        ++x;
    }
    R(0x19) = a;
    return x;
}

static void text(Mm5Machine *m, uint8_t x) { (void)mm5_password_text(m, x); }

/* $17851E: the cursor's four sprites blink (hidden on $9D bit 2 clear), a
 * frame, the pads. */
static void blink_frame(Mm5Machine *m)
{
    uint8_t a = R(0x9D);
    ++R(0x9D);
    if (!(a & 4u)) {
        R(0x0200) = 0xF8u;
        R(0x0204) = 0xF8u;
        R(0x0208) = 0xF8u;
        R(0x020C) = 0xF8u;
    }
    mm5_wait(m, 1u);
    (void)mm5_joy(m);
}

/* The cursor's four sprites at $00/$01 from the shape at $903D,x. */
static void cursor_at(Mm5Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    do {
        R(0x0200u + y) = (uint8_t)(RD(0x903Du + x) + R(0x00));
        R(0x0203u + y) = (uint8_t)(RD(0x9045u + x) + R(0x01));
        ++x;
        y = (uint8_t)(y + 4u);
    } while (y != 0x10u);
}

/* $17840F: the menu's cursor on item $10. */
static void menu_cursor(Mm5Machine *m)
{
    uint8_t y = R(0x10);
    R(0x00) = RD(0x9034u + y);
    R(0x01) = RD(0x9037u + y);
    cursor_at(m, RD(0x903Au + y));
}

/* $1784EB: the grid's cursor on row $12, column $13. */
static void grid_cursor(Mm5Machine *m)
{
    R(0x00) = RD(0x904Du + R(0x12));
    R(0x01) = RD(0x9053u + R(0x13));
    cursor_at(m, 0u);
}

/* $17844A: the grid: A a dot of colour $10 put (or taken, if the same),
 * the pad moving the cursor (wrapping); B back to the menu, Start to END.
 * Returns with $10 as the menu's cursor. */
static void grid(Mm5Machine *m)
{
    R(0x12) = 0u;
    R(0x13) = 0u;
    grid_cursor(m);
    blink_frame(m);
    for (;;) {
        if (R(0x14) & 0x40u) { R(0x10) = 0u; return; }
        if (R(0x14) & 0x10u) { R(0x10) = 2u; return; }
        if (R(0x14) & 0x80u) {
            uint8_t y;
            R(0x00) = (uint8_t)(R(0x13) << 2);
            R(0x01) = (uint8_t)(R(0x12) << 3);
            y = (uint8_t)((R(0x01) << 1) + R(0x00) + R(0x01));
            if (R(0x0210u + y) != 0xF8u && RD(0x906Fu + R(0x10)) == R(0x0211u + y)) {
                R(0x0210u + y) = 0xF8u;
            } else {
                R(0x0210u + y) = RD(0x9063u + R(0x12));
                R(0x0213u + y) = RD(0x9069u + R(0x13));
                R(0x0211u + y) = RD(0x906Fu + R(0x10));
                R(0x0212u + y) = RD(0x9071u + R(0x10));
                if (R(0x0212u + y) == 0u) { mm5_fault(m, 0x1784ABu); }   /* (the BNE: never falls through) */
            }
        } else {
            if (R(0x14) & 3u) {
                uint8_t y = (uint8_t)(R(0x14) & 2u);
                mm5_sfx(m, 0x27u, 0xFFu);
                R(0x13) = (uint8_t)(R(0x13) + RD(0x9059u + y));
                if (R(0x13) >= 6u) { R(0x13) = (uint8_t)(R(0x13) + RD(0x905Au + y)); }
            }
            if (R(0x14) & 0x0Cu) {
                uint8_t y = (uint8_t)(R(0x14) & 0x0Cu);
                mm5_sfx(m, 0x27u, 0xFFu);
                R(0x12) = (uint8_t)(R(0x12) + RD(0x9059u + y));
                if (R(0x12) >= 6u) { R(0x12) = (uint8_t)(R(0x12) + RD(0x905Au + y)); }
            }
        }
        grid_cursor(m);
        blink_frame(m);
    }
}

/* $1786AB: the dots read back into $6E/$6D (and the weapons of the
 * bosses beaten filled, $B0); 0, or -1 (wrong) with the X it failed at. */
static int check(Mm5Machine *m, uint8_t *xp)
{
    uint8_t y = 0x10u, x = *xp;
    R(0x00) = 0u;
    R(0x01) = 0u;
    R(0x02) = 0u;
    do {
        if (R(0x0200u + y) != 0xF8u) {
            ++R(0x00);
            if (R(0x0201u + y) == 0x8Bu) { ++R(0x01); }
            else                         { ++R(0x02); }
        } else {
            R(0x0201u + y) = 0u;
        }
        y = (uint8_t)(y + 4u);
    } while (y != 0u);
    if (R(0x00) != 6u || R(0x01) != 3u) { *xp = x; return -1; }
    R(0x00) = 2u;
    do {
        y = R(0x00);
        x = RD(0x90E0u + y);
        R(0x02) = x;
        R(0x01) = RD(0x90E3u + x);
        R(0x03) = R(0x01);
        R(0x02) = (uint8_t)(R(0x01) + R(0x02));
        x = R(0x02);
        for (;;) {                                    /* $1786FC: the $8B dot */
            y = RD(0x90E4u + x);
            if (R(0x0211u + y) == 0x8Bu) { break; }
            --x;
            if ((int8_t)--R(0x01) < 0) { *xp = x; return -1; }
        }
        y = RD(0x90FBu + x);                          /* $17870D: the $8C dot on the same cell's twin */
        if (R(0x0211u + y) == 0x8Cu) {
            R(0x03) = R(0x01);
        } else {
            x = R(0x02);
            for (;;) {                                /* $178719 */
                y = RD(0x90E4u + x);
                if (R(0x0211u + y) == 0x8Cu) { break; }
                --x;
                if ((int8_t)--R(0x03) < 0) { *xp = x; return -1; }
            }
        }
        y = R(0x00);                                  /* $17872F */
        R(0x0004u + y) = R(0x01);
        R(0x0007u + y) = R(0x03);
    } while ((int8_t)--R(0x00) >= 0);
    mm5_sfx(m, 0x28u, x);
    for (y = 6u; y != 0u; --y) {
        R(0x04) = (uint8_t)(R(0x04) << 1);
        R(0x07) = (uint8_t)(R(0x07) << 1);
        if (y < 4u) {
            R(0x05) = (uint8_t)(R(0x05) << 1);
            R(0x08) = (uint8_t)(R(0x08) << 1);
        }
    }
    R(0x6E) = (uint8_t)(R(0x04) | R(0x05) | R(0x06));
    R(0x00) = R(0x6E);
    R(0x67) = R(0x6E);
    for (y = 0u; y != 0x10u; y = (uint8_t)(y + 2u)) {
        int c = R(0x00) & 1u;
        R(0x00) = (uint8_t)(R(0x00) >> 1);
        if (c) {
            R(0x00B0u + RD(0x9111u + y)) = 0x9Cu;
            x = RD(0x9112u + y);
            if (x != 0u) { R(0x00B0u + x) = 0x9Cu; }
        }
    }
    R(0x6D) = (uint8_t)(R(0x07) | R(0x08) | R(0x09));
    if (R(0x6D) == 0xFFu) { R(0xBC) = 0x9Cu; }
    return 0;
}

int mm5_password(Mm5Machine *m)
{
    int y;
    mm5_password_screen(m);
    for (y = 0x0F; y >= 0; --y) { R(0x0200u + (unsigned)y) = RD(0x9024u + (unsigned)y); }
    mm5_music(m, 0x13u, 0x20u);
    mm5_fade_in(m);
    R(0x10) = 0u;                                     /* $1783D0 */
    menu_cursor(m);
    blink_frame(m);
    for (;;) {                                        /* $1783D6 */
        if (R(0x14) & 0x90u) {
            uint8_t x = 0xFFu;
            if (R(0x10) < 2u) {
                grid(m);
                menu_cursor(m);
                blink_frame(m);
                continue;
            }
            if (check(m, &x) == 0) { return 0; }     /* on to the select */
            mm5_sfx(m, 0x2Eu, x);                     /* $17878E: wrong */
            text(m, 1u);
            do {
                R(0x0200) = 0x73u;
                R(0x0204) = 0x73u;
                R(0x0208) = 0x7Bu;
                R(0x020C) = 0x7Bu;
                blink_frame(m);
            } while ((R(0x14) & 0xC0u) == 0u);
            text(m, 0u);
            R(0x10) = 0u;
            menu_cursor(m);
            blink_frame(m);
            continue;
        }
        if (R(0x14) & 0x0Cu) {
            R(0x10) = (uint8_t)((R(0x10) ^ 2u) & 2u);
            mm5_sfx(m, 0x27u, 0xFFu);
        }
        if (R(0x10) < 2u && (R(0x14) & 3u)) {
            R(0x10) = (uint8_t)(R(0x10) ^ 1u);
            mm5_sfx(m, 0x27u, 0xFFu);
        }
        menu_cursor(m);
        blink_frame(m);
    }
}
