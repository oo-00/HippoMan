/* mm5_after.c -- Mega Man 5's screens between stages (docs/MM456_PORT_PLAN.md,
 * Q4): bank $17 (with bank $0C at $A000), transcribed.  See mm5_after.h. */
#include "core/mm5_after.h"

#include "core/mm5_front.h"
#include "core/mm5_castle.h"
#include "core/mm5_objects.h"
#include "core/mm5_password.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

/* $1FF465: the items taken for good ($0100-$011F) forgotten. */
static void forget_items(Mm5Machine *m)
{
    int y;
    for (y = 0x1F; y >= 0; --y) { R(0x0100u + (unsigned)y) = 0u; }
}

/* $17865A: every weapon Mega Man has ($B0-$BC bit 7) refilled. */
static void refill_all(Mm5Machine *m)
{
    int y;
    for (y = 0x0C; y >= 0; --y) {
        if (R(0x00B0u + (unsigned)y) & 0x80u) { R(0x00B0u + (unsigned)y) = 0x9Cu; }
    }
}

/* ---- the password and the menu ($1787B9, $17853B, $178562) ----------------------- */

/* $1787B9: the password's dots: three groups of cells ($90E0), a colour 1
 * dot ($8B) at the bosses' ($6E) bits of each and a colour 0 dot ($8C) at
 * the tanks' ($6D), both at $90FB when the same. */
static void password_dots(Mm5Machine *m)
{
    int y;
    R(0x04) = R(0x05) = R(0x06) = R(0x6E);
    R(0x07) = R(0x08) = R(0x09) = R(0x6D);
    for (y = 6; y != 0; --y) {
        R(0x04) = (uint8_t)(R(0x04) >> 1);
        R(0x07) = (uint8_t)(R(0x07) >> 1);
        if (y < 4) {
            R(0x05) = (uint8_t)(R(0x05) >> 1);
            R(0x08) = (uint8_t)(R(0x08) >> 1);
        }
    }
    for (y = 6; y != 0; --y) { R(0x0004u + (unsigned)y) = (uint8_t)(R(0x0004u + (unsigned)y) & 7u); }
    R(0x00) = 2u;
    for (;;) {
        uint8_t k = R(0x00), x, s;
        x = (uint8_t)(RD(0x90E0u + k) + R(0x0004u + k));
        s = RD(0x90E4u + x);
        x = (uint8_t)(s >> 1);
        R(0x0211u + s) = 0x8Bu;
        R(0x0212u + s) = 3u;
        R(0x0210u + s) = RD(0x9121u + x);
        R(0x0213u + s) = RD(0x9122u + x);
        x = (uint8_t)(R(0x0007u + k) + RD(0x90E0u + k));
        s = R(0x0004u + k) == R(0x0007u + k) ? RD(0x90FBu + x) : RD(0x90E4u + x);
        x = (uint8_t)(s >> 1);
        R(0x0211u + s) = 0x8Cu;
        R(0x0212u + s) = 2u;
        R(0x0210u + s) = RD(0x9121u + x);
        R(0x0213u + s) = RD(0x9122u + x);
        if ((int8_t)--R(0x00) < 0) { break; }
    }
}

/* $178562: CONTINUE / STAGE SELECT: Up/Down move the cursor ($0200 $AF or
 * $BF), Start or A picks; everything refilled; the select (1), or the same
 * stage again ($69 = 0, $26 = $6C: 0). */
static int menu(Mm5Machine *m)
{
    for (;;) {
        (void)mm5_joy(m);
        mm5_wait(m, 1u);
        if (R(0x14) & 0x90u) { break; }
        if (!(R(0x14) & 0x0Cu)) { continue; }
        mm5_sfx(m, 0x27u, 0xFFu);                      /* (X: the pads' $FF) */
        R(0x0200) = (uint8_t)(R(0x0200) ^ 0x10u);
    }
    refill_all(m);
    if (R(0x0200) == 0xAFu) { return 1; }
    R(0x69) = 0u;
    R(0x26) = R(0x6C);
    return 0;
}

/* The menu's cursor ($AF: the first item) and the fade in. */
static void menu_cursor(Mm5Machine *m)
{
    R(0x0200) = 0xAFu;
    R(0x0201) = 0x8Fu;
    R(0x0202) = 1u;
    R(0x0203) = 0x48u;
}

/* $17853B: the password shown, the menu. */
static int password_menu(Mm5Machine *m)
{
    uint8_t x;
    mm5_password_screen(m);
    password_dots(m);
    x = mm5_password_text(m, 3u);
    mm5_music(m, 0x13u, x);
    menu_cursor(m);
    mm5_fade_in(m);
    return menu(m);
}

/* ---- the weapon won ($178860) ------------------------------------------------------ */

/* $178A4A: the stars ($02C0-$02FF, the second half twice as fast) on down,
 * then a frame of the objects ($FF391); the X and Y the renderer leaves
 * (X: $18 after the slots forward, $FF backward) into *xp, *yp. */
static void stars_xy(Mm5Machine *m, uint8_t *xp, uint8_t *yp)
{
    int x;
    for (x = 0x3C; x >= 0; x -= 4) {
        unsigned k = (unsigned)x;
        --R(0x02C3u + k);
        if (++R(0x02C0u + k) == 0xF0u) { R(0x02C0u + k) = 0u; }
        if (x < 0x20) {
            --R(0x02C3u + k);
            if (++R(0x02C0u + k) == 0xF0u) { R(0x02C0u + k) = 0u; }
        }
    }
    *yp = mm5_objects_frame_c0(m, 0u);
    *xp = (R(0x9D) & 1u) ? 0xFFu : 0x18u;
}

static uint8_t g_x, g_y;                               /* the X and Y the last frame of stars left */

static void stars(Mm5Machine *m) { stars_xy(m, &g_x, &g_y); }

/* $178A7D: A frames of the stars, his animation held at its start (X and
 * Y kept in $09/$0A). */
static void stars_wait(Mm5Machine *m, uint8_t a, uint8_t x, uint8_t y)
{
    R(0x08) = a;
    R(0x09) = x;
    R(0x0A) = y;
    do {
        O(MM5_O_TIMER, 0u) = 0u;
        stars(m);
    } while (--R(0x08) != 0u);
}

/* $178860: Mega Man in space: the screen ($10's 3 and 4), the scroll up
 * into it, his poses with the colours coming up, the weapon's colours
 * flashing, WEAPON GET and its name typed ($8F07), its energy (and a
 * support item's) filled; then the password and the menu. */
static int weapon_get(Mm5Machine *m)
{
    uint8_t x, y, a;
    int i;
    R(0x95) = 0u;
    if (R(0x6C) >= 8u) {                               /* $178864: the castles' maps */
        if (R(0x6C) == 0x0Bu) { mm5_castle_fall(m); }  /* $179331 */
        else if (R(0x6C) >= 0x0Cu) { mm5_castle_wily_map(m); }
        else { mm5_castle_map(m); }
        return m->faults ? -1 : 0;
    }
    if (RD(0xF2B2u + R(0x6C)) & R(0x67)) { return 1; }   /* won before: the select */
    R(0x67) = R(0x6E);
    mm5_fade_out(m);
    mm5_clear_slots(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_clear_state(m);
    mm5_mirroring(m, 1u);
    R(0x26) = 0x10u;
    R(0x27) = 0x0Fu;
    R(0x10) = 0u;
    R(0x23) = 3u;
    (void)mm5_draw_screen(m);
    R(0x10) = 8u;
    R(0x23) = 4u;
    (void)mm5_draw_screen(m);
    mm5_front_palette(m, 0x98u);
    O(MM5_O_TYPE, 0u) = 1u;
    O(MM5_O_XHI, 0u) = 0u;
    O(MM5_O_YHI, 0u) = 0u;
    O(MM5_O_FLAGS, 0u) = 0u;
    mm5_anim_set(m, 0u, 0x1Bu);
    O(MM5_O_YLO, 0u) = 0x6Cu;
    O(MM5_O_XLO, 0u) = 0x80u;
    R(0xFA) = 0x57u;
    R(0x9B) = 0xCEu;
    R(0x99) = 6u;
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_music(m, 0x14u, 0u);
    mm5_fade_in(m);
    do {                                               /* $178901: the scroll */
        ++R(0x95);
        R(0xFA) = (uint8_t)(R(0xFA) - 3u);
        R(0x9B) = (uint8_t)(R(0x9B) - 3u);
        --R(0x95);
        mm5_wait(m, 1u);
    } while (R(0xFA) != 0u);
    R(0x9D) = 0u;
    R(0x0F) = 0x30u;
    R(0x0E) = 4u;
    for (y = 0x3Fu; ; --y) {                           /* $178A3A */
        R(0x02C0u + y) = RD(0x8FE0u + y);
        if (y == 0u) { break; }
    }
    R(0xED) = 0x49u;
    do {                                               /* $178925: the colours up */
        if (!(R(0x9D) & 7u)) {
            for (i = 7; i >= 0; --i) {
                a = R(0x0630u + (unsigned)i);
                R(0x0610u + (unsigned)i) = a >= R(0x0F) ? (uint8_t)(a - R(0x0F)) : 0x0Fu;
            }
            R(0x18) = 0xFFu;
            if (R(0x0F) != 0u) { R(0x0F) = (uint8_t)(R(0x0F) - 0x10u); }
        }
        stars(m);
    } while ((O(MM5_O_FRAME, 0u) | O(MM5_O_TIMER, 0u)) != 0u || --R(0x0E) != 0u);
    R(0x9D) = 0u;
    R(0x0E) = 2u;
    do {                                               /* $17895D: the weapon's colours */
        if (!(R(0x9D) & 7u)) {
            x = 0x20u;
            if (R(0x9D) & 8u) { x = (uint8_t)(R(0x6C) << 2); }
            for (y = 0u; y != 4u; ++y, ++x) {
                R(0x0610u + y) = R(0x0630u + y) = RD(0x8ED7u + x);
                R(0x0614u + y) = R(0x0634u + y) = RD(0x8EFBu + y);
            }
            R(0x18) = 0xFFu;
        }
        stars(m);
    } while ((O(MM5_O_FRAME, 0u) | O(MM5_O_TIMER, 0u)) != 0u || --R(0x0E) != 0u);
    stars_wait(m, 0x3Cu, g_x, g_y);
    for (i = 4; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x8FDBu + (unsigned)i); }
    y = RD(0x8EFFu + R(0x6C));
    for (;;) {                                         /* $1789B1: the name typed */
        a = RD(0x8F07u + y);
        if (a == 0x5Cu) {                              /* a new line */
            ++y;
            R(0x0780) = RD(0x8F07u + y);
            R(0x0781) = RD(0x8F08u + y);
            ++y;
        } else if (a != 0x20u) {
            R(0x0783) = a;
            R(0x19) = 0xFFu;
            stars_wait(m, 8u, R(0x6C), y);
            if (a == 0x2Eu) { break; }
        }
        ++y;
        ++R(0x0781);
    }
    x = RD(0x8F08u + y);                               /* $1789E4: its energy */
    R(0x00B0u + x) = 0x9Cu;
    x = RD(0x8F09u + y);
    if (x != 0u) { R(0x00B0u + x) = 0x9Cu; }
    stars_wait(m, 0xB4u, x, y);
    return password_menu(m) ? 1 : 0;
}

int mm5_after_stage(Mm5Machine *m)
{
    R(0x69) = 0u;
    forget_items(m);
    return weapon_get(m);
}

/* ---- GAME OVER ($1785E2) ------------------------------------------------------------ */

int mm5_game_over(Mm5Machine *m)
{
    R(0x69) = 0u;
    R(0xBF) = 2u;
    forget_items(m);
    mm5_password_screen(m);
    if (!m->mega) { password_dots(m); }                /* (the Mega Game has no passwords) */
    R(0xBF) = 2u;
    mm5_music(m, 0x12u, mm5_password_text(m, 2u));
    mm5_fade_in(m);
    R(0x14) = 0u;
    R(0x10) = 0u;
    R(0x6B) = 0u;
    do {                                               /* $17860A: A or B, or 256 frames */
        if (R(0x14) & 0xC0u) { break; }
        (void)mm5_joy(m);
        mm5_wait(m, 1u);
    } while (--R(0x10) != 0u);
    menu_cursor(m);
    mm5_music(m, 0x13u, 0xFFu);                        /* (X: the pads' $FF) */
    if (R(0x6C) >= 8u) {                               /* $178641: in a castle, CONTINUE only */
        (void)mm5_password_text(m, 4u);
        R(0x0200) = 0xB7u;
        do {
            (void)mm5_joy(m);
            mm5_wait(m, 1u);
        } while (!(R(0x14) & 0x90u));
        refill_all(m);                                 /* $178590 */
        R(0x69) = 0u;
        R(0x26) = R(0x6C);
        return 0;
    }
    (void)mm5_password_text(m, 3u);
    return menu(m);
}
