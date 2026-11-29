/* mm5_menu.c -- Mega Man 5's weapon menu (docs/MM456_PORT_PLAN.md, Q5):
 * Start in the game ($1EDE99) runs bank $01 $8000 (bank $08 at $A000):
 * the stage's screen put away, the menu drawn (the weapons' names and
 * bars, the tanks, Beat's letters), the cursor moved over the weapons
 * ($50), an E-tank or M-tank used, and the stage back with the weapon
 * chosen ($32).  Transcribed. */
#include "core/mm5_menu.h"

#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

/* $01846A: a bar of energy $01 in tiles from $0783,x (x the start): full
 * ones ($88) of 4 units, then the rest ($84 + it). */
static uint8_t bar_tiles(Mm5Machine *m, uint8_t x, uint8_t n)
{
    uint8_t a;
    for (;;) {
        a = R(0x01);
        if (a < 4u) {
            R(0x0783u + x) = (uint8_t)(a | 0x84u);
            return x;
        }
        R(0x01) = (uint8_t)(a - 4u);
        R(0x0783u + x) = 0x88u;
        ++x;
        if (x == n) { return x; }
    }
}

/* $0184DE: the queue's nametable page ($10), drawn now ($C298). */
static void draw_queue(Mm5Machine *m)
{
    R(0x0780) = (uint8_t)(R(0x0780) | R(0x10));
    mm5_update_now(m);
}

/* $018451: weapon y's bar ($01 its energy) into the queue. */
static void bar_queue(Mm5Machine *m, uint8_t y)
{
    int x;
    for (x = 0x0A; x >= 0; --x) { R(0x0780u + (unsigned)x) = RD(0x87B2u + (unsigned)x); }
    R(0x0780) = (uint8_t)(RD(0x87BDu + y) | R(0x10));
    R(0x0781) = RD(0x87CAu + y);
    (void)bar_tiles(m, 0u, 7u);
}

/* $018403: the weapons' names (those not had: blanked). */
static void names(Mm5Machine *m)
{
    int y;
    for (y = 0x1C; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x877Du + (unsigned)y); }
    R(0x00) = 0x0Bu;
    do {
        uint8_t k = R(0x00);
        if (!(R(0x00B0u + k) & 0x80u)) {
            R(0x0780) = R(0x078E) = (uint8_t)(RD(0x879Au + k) | R(0x10));
            R(0x0781) = RD(0x87A6u + k);
            R(0x078F) = (uint8_t)(R(0x0781) | 0x20u);
            mm5_update_now(m);
        }
    } while (!(--R(0x00) & 0x80u));
}

/* $018437: the bars of the weapons had. */
static void bars(Mm5Machine *m)
{
    R(0x00) = 0x0Cu;
    do {
        uint8_t k = R(0x00);
        if (R(0x00B0u + k) & 0x80u) {
            R(0x01) = (uint8_t)(R(0x00B0u + k) & 0x1Fu);
            bar_queue(m, k);
            mm5_update_now(m);
        }
    } while (!(--R(0x00) & 0x80u));
}

/* $018488: Beat's letters ($6D) -- or, all eight had ($BC up), his
 * picture. */
static void letters(Mm5Machine *m)
{
    int y;
    if (R(0xBC) & 0x80u) {
        R(0xBC) = (uint8_t)(R(0xBC) | 0x80u);
        for (y = 0x13; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x85A4u + (unsigned)y); }
        draw_queue(m);
        for (y = 0x13; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x85B8u + (unsigned)y); }
        draw_queue(m);
        return;
    }
    if (R(0x6D) == 0u) { return; }
    R(0x00) = R(0x6D);
    for (y = 7; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x85CCu + (unsigned)y); }
    y = 0;
    do {
        unsigned c = R(0x00) & 1u;
        R(0x00) = (uint8_t)(R(0x00) >> 1);
        if (c) {
            uint8_t x = (uint8_t)((unsigned)y >> 1);
            R(0x01) = (y & 1) ? 0xC0u : 0x30u;
            R(0x0783u + x) = (uint8_t)(R(0x0783u + x) | R(0x01));
        }
        ++y;
    } while (R(0x00) != 0u);
    draw_queue(m);
}

/* $0184E9: the tanks' counts ($BD E, $BE M) and the lives ($BF). */
static void counts(Mm5Machine *m)
{
    int y;
    for (y = 0x0C; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x85D4u + (unsigned)y); }
    R(0x0783) = (uint8_t)((R(0xBD) & 0x0Fu) | 0xB0u);
    R(0x0787) = (uint8_t)((R(0xBE) & 0x0Fu) | 0xB0u);
    R(0x078B) = (uint8_t)((R(0xBF) & 0x0Fu) | 0xB0u);
    R(0x0784) = (uint8_t)(R(0x0784) | R(0x10));
    R(0x0788) = (uint8_t)(R(0x0788) | R(0x10));
    draw_queue(m);
}

/* $018309: the cursor's sprites ($8611 by $50, $8621 on: the count, the
 * colour $ED, the sprites from $0210), the rest to $0238 hidden. */
static void cursor(Mm5Machine *m)
{
    uint8_t y = RD(0x8611u + R(0x50)), x = 0x10u;
    R(0x00) = RD(0x8621u + y);
    R(0xED) = RD(0x8622u + y);
    for (;;) {
        R(0x0200u + x) = RD(0x8623u + y);
        R(0x0201u + x) = RD(0x8624u + y);
        R(0x0202u + x) = RD(0x8625u + y);
        R(0x0203u + x) = RD(0x8626u + y);
        y = (uint8_t)(y + 4u);
        for (;;) {
            x = (uint8_t)(x + 4u);
            if (!(--R(0x00) & 0x80u)) { break; }
            if (x == 0x3Cu) { return; }
            R(0x0200u + x) = 0xF8u;
        }
    }
}

/* $01834A / $018375: the queue: weapon y's name unlit (from $86B1), then
 * the chosen one's lit ($8722), its bar ($87B2; its energy) and its
 * colours ($854B: $0611, $0631, $07C1). */
static void select_draw(Mm5Machine *m, int with_old, uint8_t y)
{
    uint8_t x = 0u, k;
    if (with_old) {
        y = RD(0x86B1u + y);
        R(0x0780u + x) = (uint8_t)(RD(0x86C1u + y) | R(0x10));
        R(0x0781u + x) = RD(0x86C2u + y);
        R(0x0782u + x) = R(0x02) = RD(0x86C3u + y);
        do {
            R(0x0783u + x) = RD(0x86C4u + y);
            ++y;
            ++x;
        } while (!(--R(0x02) & 0x80u));
        x = (uint8_t)(x + 3u);
    }
    y = RD(0x86B1u + R(0x50));                         /* $018375 */
    R(0x0780u + x) = (uint8_t)(RD(0x86C1u + y) | R(0x10));
    R(0x0781u + x) = RD(0x86C2u + y);
    R(0x0782u + x) = R(0x02) = RD(0x86C3u + y);
    do {
        R(0x0783u + x) = (uint8_t)(RD(0x86C4u + y) | RD(0x8722u + y));
        ++y;
        ++x;
    } while (!(--R(0x02) & 0x80u));
    R(0x02) = x;
    for (y = 0u; y != 0x0Bu; ++y, ++x) { R(0x0783u + x) = RD(0x87B2u + y); }
    k = RD(0x85E1u + R(0x50));
    R(0x01) = (uint8_t)(R(0x00B0u + k) & 0x1Fu);
    x = R(0x02);
    R(0x0783u + x) = (uint8_t)(R(0x0783u + x) | R(0x10));
    R(0x02) = 7u;
    for (;;) {
        uint8_t a = R(0x01);
        if (a < 4u) {
            R(0x0786u + x) = (uint8_t)(a | 0x84u);
            break;
        }
        R(0x01) = (uint8_t)(a - 4u);
        R(0x0786u + x) = 0x88u;
        ++x;
        if (--R(0x02) == 0u) { break; }
    }
    R(0x19) = 0xFFu;
    y = (uint8_t)(R(0x50) << 2);
    for (x = 0u; x != 3u; ++x, ++y) {
        R(0x0611u + x) = R(0x0631u + x) = R(0x07C1u + x) = RD(0x854Bu + y);
    }
}

/* $018235: weapon y ($B0 + y) filled a unit every 4 frames, its bar
 * redrawn (the life's also on the stage's bar, y = 0). */
static void fill(Mm5Machine *m, uint8_t y)
{
    int x;
    uint8_t k = R(0x2C), xr;
    for (x = 0x12; x >= 0; --x) { R(0x0780u + (unsigned)x) = RD(0x87D7u + (unsigned)x); }
    R(0x0780) = (uint8_t)(RD(0x87BDu + y) | RD(0x8522u + k));
    R(0x0781) = RD(0x87CAu + y);
    R(0x078A) = (uint8_t)(R(0x078A) | RD(0x8522u + k));
    R(0x078E) = (uint8_t)(R(0x078E) | RD(0x8522u + k));
    R(0x078D) = (uint8_t)((R(0xBD) & 0x0Fu) | 0xB0u);
    R(0x0791) = (uint8_t)((R(0xBE) & 0x0Fu) | 0xB0u);
    do {
        ++R(0x00B0u + y);
        R(0x01) = (uint8_t)(R(0x00B0u + y) & 0x1Fu);
        xr = bar_tiles(m, 0u, 7u);
        if (y == 0u) {
            for (x = 9; x >= 0; --x) { R(0x0792u + (unsigned)x) = R(0x0780u + (unsigned)x); }
            R(0x079C) = 0xFFu;
            R(0x0793) = 0x70u;
            R(0x0792) = (uint8_t)((R(0x0780) & 0x2Cu) | 0x23u);
            xr = 0xFFu;
        }
        --R(0x19);
        mm5_sfx(m, 0x26u, xr);
        mm5_wait(m, 4u);
    } while (R(0x00B0u + y) != 0x9Cu);
}

/* $0182BA: every weapon had and not full, filled. */
static void fill_all(Mm5Machine *m)
{
    uint8_t y;
    for (y = 0u; y != 0x0Du; ++y) {
        if ((R(0x00B0u + y) & 0x80u) && R(0x00B0u + y) != 0x9Cu) { fill(m, y); }
    }
}

/* $0182CE: an M-tank used ($BE less one), the counts redrawn, a frame. */
static void mtank_used(Mm5Machine *m)
{
    int y;
    for (y = 8; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x87EAu + (unsigned)y); }
    --R(0xBE);
    R(0x0783) = (uint8_t)((R(0xBE) & 0x0Fu) | 0xB0u);
    R(0x0780) = (uint8_t)(R(0x0780) | RD(0x8522u + R(0x2C)));
    R(0x0784) = R(0x0780);
    R(0x0787) = (uint8_t)(R(0xBF) | 0xB0u);
    R(0x19) = 0xFFu;
    mm5_wait(m, 1u);
}

/* $08A3B0: every enemy of its kind ($A3E8 by type) made into an item
 * ($C3); $02 the count. */
static void enemies_to_items(Mm5Machine *m)
{
    uint8_t x, k;
    R(0x02) = 0u;
    for (x = 8u; x != 0x18u; ++x) {
        if (RD(0xA3E8u + O(MM5_O_TYPE, x)) == 0u) { continue; }
        k = R(0x0438u + x);
        mm5_slot_delete(m, x);
        R(0x0438u + x) = k;
        O(MM5_O_TYPE, x) = 0xC3u;
        R(0x0408u + x) = 0u;
        mm5_anim_set(m, x, 0x78u);
        O(MM5_O_FLAGS, x) = 0u;
        ++R(0x02);
    }
}

/* $018000 */
void mm5_menu(Mm5Machine *m)
{
    int y;
    uint8_t k, xr;
    R(0x95) = 0u;
    ++R(0x1B);
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    ++R(0x59);
    R(0x07A2) = R(0x27);
    R(0x07A3) = R(0x26);
    R(0x07A4) = R(0xFC);
    R(0x07A5) = R(0xFD);
    R(0x07A6) = R(0xFA);
    R(0x07A7) = R(0xFB);
    R(0x07A8) = R(0x23);
    R(0x07A9) = R(0x99);
    R(0x27) = 0x10u;
    R(0x26) = 0x10u;
    R(0x10) = RD(0x8522u + R(0x2C));
    R(0xFC) = 0u;
    R(0xFA) = 0u;
    R(0x99) = 0u;
    R(0x23) = 0u;
    (void)mm5_draw_screen(m);
    for (y = 5; y >= 0; --y) {
        R(0x07AAu + (unsigned)y) = R(0x00EAu + (unsigned)y);
        R(0x00EAu + (unsigned)y) = RD(0x8524u + (unsigned)y);
    }
    for (y = 0x1F; y >= 0; --y) {
        R(0x07B0u + (unsigned)y) = R(0x0620u + (unsigned)y);
        R(0x0620u + (unsigned)y) = RD(0x852Au + (unsigned)y);
    }
    for (y = 4; y != 0; --y) { mm5_slot_delete(m, (uint8_t)y); }
    for (y = 0x0F; y >= 0; --y) { R(0x0200u + (unsigned)y) = RD(0x8601u + (unsigned)y); }   /* $0182FE */
    cursor(m);
    names(m);
    letters(m);
    bars(m);
    counts(m);
    select_draw(m, 0, 0u);
    R(0xFD) = (uint8_t)(R(0x2C) + 1u);
    mm5_wait(m, 1u);
    mm5_render_on(m);
    mm5_fade_in(m);
    xr = 0xF0u;                                        /* (X, as the fade leaves it) */
    for (;;) {                                         /* $0180A3 */
        uint8_t d, x, old;
        if (R(0x14) & 0x90u) {                         /* $018140: A or Start */
            if (R(0x50) == 0x0Fu) {                    /* the M-tank */
                if (R(0xBE) == 0x80u) { goto again; }
                mm5_sfx(m, 0x24u, xr);
                for (y = 0x0C; y >= 0; --y) {
                    k = R(0x00B0u + (unsigned)y);
                    if ((k & 0x80u) && k != 0x9Cu) { break; }
                }
                if (y >= 0) {
                    fill_all(m);
                } else {
                    enemies_to_items(m);
                    if (R(0x02) == 0u && R(0xBF) != 9u) { ++R(0xBF); }
                }
                mtank_used(m);
                R(0x50) = 0u;
                old = 0x0Fu;
                goto moved;
            }
            if (R(0x50) == 7u) {                       /* the E-tank */
                if (R(0xBD) == 0x80u || R(0xB0) == 0x9Cu) { goto again; }
                --R(0xBD);
                R(0x50) = 0u;
                fill(m, 0u);
                old = 7u;
                goto moved;
            }
            break;                                     /* a weapon: back to the stage */
        }
        R(0x00) = R(0x50);                             /* $0180AC */
        d = (uint8_t)(R(0x14) & 0x0Fu);
        if (d == 0u) { goto again; }
        if (d & 3u) {
            y = d & 2u;
            R(0x50) = (uint8_t)(R(0x50) + RD(0x858Au + (unsigned)y));
            if (R(0x50) >= 0x10u) { R(0x50) = (uint8_t)(R(0x50) + RD(0x858Bu + (unsigned)y)); }
            x = RD(0x8594u + R(0x50));
            if (!(R(0x00B0u + x) & 0x80u)) {
                y = 4;
                if ((R(0x14) & 0x0Cu) == 0u) { goto step; }
            }
        }
        if ((R(0x14) & 0x0Cu) == 0u) { goto check; }   /* $0180E1 */
        y = R(0x14) & 0x0Cu;
step:
        for (;;) {                                     /* $0180E8 */
            R(0x01) = (uint8_t)(R(0x50) & 8u);
            R(0x50) = (uint8_t)((R(0x50) & 7u) + RD(0x858Au + (unsigned)y));
            if (R(0x50) >= 8u) { R(0x50) = (uint8_t)(R(0x50) + RD(0x858Bu + (unsigned)y)); }
            R(0x50) = (uint8_t)(R(0x50) | R(0x01));
            x = RD(0x8594u + R(0x50));
            if (!(R(0x00B0u + x) & 0x80u)) { continue; }
            if ((R(0x14) & 0x0Cu) != 0u) { break; }
            if (x < 0x0Du) { break; }
        }
check:
        if (R(0x00) == R(0x50)) { goto again; }        /* $01811B */
        old = R(0x00);
        mm5_sfx(m, 0x27u, RD(0x8594u + R(0x50)));
moved:
        select_draw(m, 1, old);                        /* $018126 */
        R(0x18) = 0xFFu;
        if ((R(0x50) & 7u) == 6u) { R(0x50) = 6u; }
again:
        cursor(m);                                     /* $018137 */
        xr = 0x3Cu;
        mm5_wait(m, 1u);
    }
    mm5_sfx(m, 0x28u, xr);                             /* $01819E */
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    R(0x27) = R(0x07A2);
    R(0x26) = R(0x07A3);
    R(0xFC) = R(0x07A4);
    R(0xFD) = R(0x07A5);
    R(0xFA) = R(0x07A6);
    R(0xFB) = R(0x07A7);
    R(0x23) = R(0x07A8);
    R(0x99) = R(0x07A9);
    for (y = 5; y >= 0; --y) { R(0x00EAu + (unsigned)y) = R(0x07AAu + (unsigned)y); }
    for (y = 0x1F; y >= 0; --y) { R(0x0620u + (unsigned)y) = R(0x07B0u + (unsigned)y); }
    R(0x10) = RD(0x8522u + R(0x2C));
    (void)mm5_draw_screen(m);
    mm5_wait(m, 1u);
    k = R(0x50);
    R(0x32) = R(0x2E) = RD(0x85E1u + k);
    if (R(0x32) != 0u) { R(0x2E) = (uint8_t)(R(0x32) | 0x80u); }
    R(0xED) = RD(0x85F1u + k);
    mm5_render_on(m);
    mm5_fade_in(m);
    R(0x1B) = 0u;
    R(0x59) = 0u;
    ++R(0x95);
    if (R(0x32) != 0u) { R(0x38) = 0u; }
    if (R(0x0558) == 0xB0u && R(0x32) != 8u) { mm5_anim_set(m, 0u, 0x10u); }
}
