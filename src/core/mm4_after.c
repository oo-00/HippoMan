/* mm4_after.c -- what follows a stage (bank $39 $8003 -> $8C7C),
 * transcribed (docs/MM456_PORT_PLAN.md, P4): after a boss beaten, the
 * weapon's screen (Mega Man walks in, the weapon's name and colours), the
 * password screen and its menu; after the last life, GAME OVER, the
 * password and the same menu -- the stage select, or the stage again.
 * See mm4_after.h. */
#include "core/mm4_after.h"

#include "core/mm4_ending.h"
#include "core/mm4_front.h"
#include "core/mm4_objects.h"
#include "core/mm4_password.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* X as $DB3A (the sprites) leaves it: $18 on even frames, $FF on odd. */
static uint8_t draw_x(const Mm4Machine *m)
{
    return (m->ram[0x95] & 1u) ? 0xFFu : 0x18u;
}

/* $9886: the password as the grid's dots ($98FA.. into $0200-$028F):
 * the E-tank cell by the weapons got ($B4-$BD), and a cell of each of
 * the five groups by the pairs of bosses ($9A1E).  Returns X (the last
 * cell's offset). */
static uint8_t password_show(Mm4Machine *m)
{
    uint8_t y, x = 0u;
    for (y = 0x90u; y != 0u; --y) { R(0x01FFu + y) = RD(0x98F9u + y); }
    R(0x00) = 0u;
    for (y = 0u; y < 10u; ++y) {
        if (R(0x00B4u + y) != 0u) { ++R(0x00); }
    }
    x = RD(0x99AFu + R(0x00));
    R(0x0201u + x) = 1u;
    R(0x00) = 0u;
    R(0x01) = 0u;
    do {
        y = R(0x00);
        R(0x02) = 0u;
        if (R(0x00B0u + RD(0x9A1Eu + y)) & 0x80u) {
            if (R(0x00B0u + RD(0x9A1Fu + y)) & 0x80u) { R(0x02) = 2u; }
        } else {
            ++R(0x02);
            if (!(R(0x00B0u + RD(0x9A1Fu + y)) & 0x80u)) { R(0x02) = 3u; }
        }
        x = RD(0x99BAu + (uint8_t)(R(0x01) | R(0x02)));   /* $98D6 */
        R(0x0201u + x) = 1u;
        R(0x01) = (uint8_t)(R(0x01) + 4u);
        R(0x00) = (uint8_t)(R(0x00) + 2u);
    } while (R(0x00) != 0x0Au);
    return x;
}

/* $8EDE: the choice's sound, every weapon got refilled, from the start. */
static void refill(Mm4Machine *m, uint8_t x)
{
    int y;
    R(0x00) = x;
    mm4_sfx(m, 0x2Au);
    for (y = 0x0F; y >= 0; --y) {
        if (R(0x00B0u + (unsigned)y) & 0x80u) { R(0x00B0u + (unsigned)y) = 0x9Cu; }
    }
    R(0x1F) = 0u;
}

/* $8E8F: the menu (cursor sprite $0290 at $AF or $BF): A or Start -- the
 * first line the stage select ($809D), the second the stage again. */
static int after_menu(Mm4Machine *m, uint8_t x)
{
    R(0x0290) = 0xAFu;
    R(0x0291) = 2u;
    R(0x0292) = 0u;
    R(0x0293) = 0x48u;
    for (;;) {
        if (R(0x14) & 0x90u) { break; }
        if (R(0x14) & 0x2Cu) {
            R(0x00) = x;
            mm4_sfx(m, 0x2Eu);
            R(0x0290) = (uint8_t)(R(0x0290) + 0x10u);
            if (R(0x0290) == 0xCFu) { R(0x0290) = 0xAFu; }
        }
        mm4_thread_wait(m);
    }
    if (R(0x0290) == 0xBFu) {
        refill(m, x);
        return 0;
    }
    R(0x00) = x;
    mm4_sfx(m, 0x2Au);
    refill(m, x);
    if (m->mega) { m->mega_result = MM4_MEGA_QUIT; return -1; }   /* the Mega Game's select */
    return mm4_front_select(m) < 0 ? -1 : 0;
}

/* $8C95-$8E78: the weapon's screen (stage $11's screen 0, CHR set $16):
 * Mega Man walks in, the weapons refilled, the name ($9281 0) and the
 * weapon got ($93B1: its energy full) typed, its colours ($92EF) flashed
 * 60 frames. */
static void weapon_screen(Mm4Machine *m)
{
    uint8_t keep, x, y;
    int i;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_front_reset_vars(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x16u);
    mm4_render_on(m);
    R(0x2A) = 0u;
    keep = R(0x22);
    R(0x22) = 0x11u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    R(0x22) = keep;
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x92DFu + (unsigned)i); }
    R(0x0300) = 1u;
    mm4_anim_set(m, 0u, 0x70u);
    R(0x0528) = 0x90u;
    R(0x0348) = 0u;
    R(0x0390) = 0u;
    R(0x0378) = 0x70u;
    R(0x0330) = 0x80u;
    mm4_frame_sprites(m, 1);
    x = draw_x(m);
    mm4_thread_wait(m);
    for (i = 0x0E; i >= 0; --i) {
        if (R(0x00B0u + (unsigned)i) & 0x80u) { R(0x00B0u + (unsigned)i) = 0x9Cu; }
    }
    mm4_music_x(m, 0x14u, x);
    mm4_fade_in(m);
    ++R(0x9A);
    do { mm4_frame_sprites(m, 1); } while (R(0x0540) != 8u);   /* $8D45 */
    mm4_thread_timer(m, 0x1Eu);
    do {                                               /* $8D54: in to $48 */
        --R(0x0330);
        mm4_frame_sprites(m, 1);
        R(0x0570) = 0u;
    } while (R(0x0330) != 0x48u);
    R(0x9A) = 0u;
    mm4_front_type_name_x(m, 0u, draw_x(m));
    mm4_thread_timer(m, 0x0Au);
    y = R(0x22);
    R(0x00B0u + RD(0x93B1u + y)) = 0x9Cu;
    mm4_front_type_name_x(m, (uint8_t)(y + 1u), RD(0x93B1u + y));
    R(0x95) = 0x3Cu;
    do {                                               /* $8D83 */
        x = 0u;
        y = 0u;
        if (!((R(0x95) >> 1) & 1u)) { y = (uint8_t)((R(0x22) + 1u) << 4); }
        for (; x < 0x10u; ++x, ++y) {
            R(0x0610u + x) = RD(0x92EFu + y);
            R(0x0630u + x) = RD(0x92EFu + y);
        }
        R(0x18) = 0xFFu;
        mm4_thread_wait(m);
    } while (--R(0x95) != 0u);
    mm4_thread_timer(m, 0x3Cu);
}

/* $8DC5: after Toad's stage the Marine (X = 3), after Drill's the Jet
 * (2): its energy full, the screen's text ($93B9), a flash ($938F), Rush
 * (type $81, animation $36, its colours $937F) runs in, his name ($9281
 * 0), the item's ($9281 9 or $0A) and the words ($13). */
static void adaptor_screen(Mm4Machine *m)
{
    uint8_t x = R(0x22) == 1u ? 3u : 2u;
    R(0x00B0u + x) = 0x9Cu;
    R(0x64) = 0x70u;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    for (x = 0u; ; ++x) {
        uint8_t a = RD(0x93B9u + x);
        R(0x0780u + x) = a;
        if (a == 0xFFu) {
            R(0x19) = a;
            break;
        }
    }
    mm4_thread_wait(m);
    R(0x95) = 0u;
    do {
        R(0x0603) = RD(0x938Fu + (R(0x95) & 1u));
        R(0x18) = 0xFFu;
        mm4_thread_timer(m, 0x0Au);
    } while (++R(0x95) != 4u);
    mm4_thread_timer(m, 0x3Cu);
    mm4_anim_set(m, 0u, 0x36u);
    R(0x0300) = 0x81u;
    R(0x0330) = 0x80u;
    for (x = 0u; x != 0x10u; ++x) { R(0x0630u + x) = RD(0x937Fu + x); }
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    mm4_thread_wait(m);
    R(0x64) = 0x70u;
    mm4_fade_in(m);
    mm4_thread_timer(m, 0x1Eu);
    do {                                               /* $8E42: in to $48 */
        --R(0x0330);
        mm4_frame_sprites(m, 1);
    } while (R(0x0330) != 0x48u);
    R(0x9A) = R(0x00);
    mm4_front_type_name_x(m, 0u, draw_x(m));
    mm4_thread_timer(m, 0x0Au);
    mm4_front_type_name_x(m, R(0x22) == 2u ? 9u : 0x0Au, 0u);
    mm4_thread_timer(m, 0x0Au);
    mm4_front_type_name_x(m, 0x13u, 0u);
    mm4_thread_timer(m, 0x3Cu);
}

int mm4_after_stage(Mm4Machine *m)
{
    uint8_t x;
    if (m->castle > 10) {                              /* the knob MM4_CASTLE=10+n (tools/mm4_knobs.lua) */
        int n = m->castle - 10;
        m->castle = 0;
        R(0x22) = (uint8_t)(7 + n);
        R(0x0147) = (uint8_t)(7 + n);
        R(0xAA) = (uint8_t)(n <= 4 ? (1u << (n - 1)) - 1u : 0x0Fu | (((1u << (n - 5)) - 1u) << 4));
    }
    if (R(0x30) == 7u) {                               /* $8EF7: GAME OVER */
        R(0xA1) = 2u;
        mm4_password_screen(m, 4u);
        mm4_music_x(m, 0x0Eu, 0xF0u);
        if (!m->mega) { x = password_show(m); }        /* (the Mega Game has no passwords) */
        mm4_thread_timer(m, 0u);
        mm4_music_x(m, 0x0Du, 0u);
        R(0x22) = R(0x0147);
        if (R(0x22) >= 8u) {                           /* $8F25: a castle's, CONTINUE only */
            x = mm4_message(m, 2u);
            R(0x0290) = 0xB7u;
            R(0x0291) = 2u;
            R(0x0292) = 0u;
            R(0x0293) = 0x48u;
            while (!(R(0x14) & 0x90u)) { mm4_thread_wait(m); }
            refill(m, x);                              /* $8EDE: the stage again */
            return 0;
        }
        return after_menu(m, mm4_message(m, 1u));
    }
    {
        uint8_t y = R(0x22);
        if (y >= 8u || (R(0xA9) & RD(0xFCBFu + y)) == 0u) {   /* (beaten before: on at $8E78) */
            R(0x00A9u + (y >> 3)) |= RD(0xFCBFu + (y & 7u));
            if ((y >> 3) == 1u) { return mm4_castle_won(m) < 0 ? -1 : 0; }   /* $8CAB: a castle's stage */
            weapon_screen(m);
            if (R(0x22) == 1u || R(0x22) == 2u) { adaptor_screen(m); }   /* $8DC5: Toad's, Drill's */
        }
    }
    mm4_thread_timer(m, 0x3Cu);                        /* $8E78 */
    mm4_password_screen(m, 1u);
    mm4_music_x(m, 0x0Du, 0xF0u);
    x = password_show(m);
    R(0x22) = R(0x0147);
    return after_menu(m, x);
}
