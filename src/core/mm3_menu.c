/* mm3_menu.c -- Mega Man 3's weapon menu.  See mm3_menu.h; labels are
 * MM3's addresses in bank 2 (tools/mm3_dis.py 02:A000). */
#include "core/mm3_menu.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZENERGY    0xA2u          /* the weapons' energy */
#define ZWEAPON_M  0xA1u          /* the menu's weapon */
#define ZPAGE      0xB4u          /* the menu's page */
#define ZLINE      zirq_scanline  /* where the menu's top is ($51) */
#define ZSTEP      zirq_scanline_flag   /* the menu's drawing step ($50) */

#define T_ROWS      0xA575u       /* by step: the rows' queue entries */
#define T_ROW_DATA  0xA57Du
#define T_BAR_HI    0xA5D8u       /* a weapon's bar: its PPU address */
#define T_BAR_LO    0xA5E4u
#define T_BAR_TILE  0xA5F0u       /* 0-4 units: the tile */
#define T_MENU_PAL  0xA624u
#define T_WPN_CHR   0xA634u       /* by weapon: its CHR bank */
#define T_WPN_PAL   0xA641u
#define T_MENU_OAM  0xA670u
#define T_WPN_OAM_LO 0xA690u
#define T_WPN_OAM_HI 0xA6AEu
#define T_FILL_HI   0xA569u
#define T_FILL_LO   0xA56Au

/* LA30C: the menu's sprites: the frame (not on page 2) and the weapon's
 * icon, blinking when chosen. */
static void menu_sprites(Mm3Machine *m)
{
    int x;
    uint8_t a;
    unsigned s, p;
    uint8_t y, o;
    if (R(ZPAGE) == 0u) {
        x = 0x1C;
        if (R(ZWEAPON_M) == 0xFFu && (R(0x95u) & 8u)) { x = 0x0C; }
        for (; x >= 0; x -= 4) {
            s = (unsigned)RD(T_MENU_OAM + (unsigned)x) + R(ZLINE);
            if (s > 0xFFu || (uint8_t)s >= 0xF0u) { continue; }
            R(0x0200u + (unsigned)x) = (uint8_t)s;
            R(0x0201u + (unsigned)x) = RD(T_MENU_OAM + 1u + (unsigned)x);
            R(0x0202u + (unsigned)x) = RD(T_MENU_OAM + 2u + (unsigned)x);
            R(0x0203u + (unsigned)x) = RD(T_MENU_OAM + 3u + (unsigned)x);
        }
    }
    if (R(ZWEAPON_M) & 0x80u) { return; }
    a = (uint8_t)(R(ZWEAPON_M) + R(ZPAGE));
    if (a == 0u) { return; }
    o = (uint8_t)(a << 1);
    if (R(0x95u) & 8u) { ++o; }
    R(z00) = RD(T_WPN_OAM_LO + o);
    R(z01) = RD(T_WPN_OAM_HI + o);
    p = (unsigned)R(z00) | ((unsigned)R(z01) << 8);
    o = 0x20u;
    y = 0u;
    for (;;) {
        a = RD(p + y);
        if (a & 0x80u) { return; }
        s = (unsigned)a + R(ZLINE);
        if (s > 0xFFu || (uint8_t)s >= 0xF0u) {
            y = (uint8_t)(y + 4u);
        } else {
            R(0x0200u + o) = (uint8_t)s;
            ++y;
            R(0x0201u + o) = RD(p + y);
            ++y;
            R(0x0202u + o) = RD(p + y);
            ++y;
            R(0x0203u + o) = RD(p + y);
            ++y;
        }
        o = (uint8_t)(o + 4u);
        if (o == 0u) { return; }
    }
}

/* LA2EA: a frame of the menu -- its split line, the sprites, the wait. */
static void menu_frame(Mm3Machine *m)
{
    uint8_t a = R(ZLINE);
    if (R(zirq_index_undo) != 1u && R(zscanline_undo) < R(ZLINE)) { a = R(zscanline_undo); }
    R(zscanline) = a;
    mm3_objects_clear_oam(m);
    menu_sprites(m);
    R(zscreen_pause_flag) = 0u;
    mm3_thread_wait(m);
    ++R(zscreen_pause_flag);
    ++R(0x95u);
}

/* LA251: step $50's energy bars (odd steps under 6: two weapons a row)
 * and the lives / E-tanks digits (steps 2 and 5). */
static void menu_bars(Mm3Machine *m)
{
    uint8_t st = R(ZSTEP);
    if (st < 6u && (st & 1u)) {
        uint8_t x = 8u;
        R(z00) = (uint8_t)((st + R(ZPAGE)) & 0xFEu);
        for (;;) {
            uint8_t y = R(z00), a;
            R(z01) = 7u;
            a = R(ZENERGY + y);
            if (a & 0x80u) {
                R(z02) = (uint8_t)(a & 0x7Fu);
                R(0x0780u + x) = RD(T_BAR_HI + y);
                R(0x0781u + x) = RD(T_BAR_LO + y);
                x = (uint8_t)(x + 2u);
                do {
                    uint8_t t = 4u;
                    if (R(z02) >= 4u) {
                        R(z02) = (uint8_t)(R(z02) - 4u);
                    } else {
                        t = R(z02);
                        R(z02) = 0u;
                    }
                    R(0x0780u + x) = RD(T_BAR_TILE + t);
                    ++x;
                } while (--R(z01) != 0u);
            }
            if (R(z00) & 1u) { break; }
            x = 0x13u;
            ++R(z00);
        }
    }
    if (st == 2u) {
        if (R(ZPAGE) != 0u) { goto blank; }
        R(0x07A1u) = (uint8_t)(R(0xAEu) & 0x0Fu);
        R(0x07A0u) = (uint8_t)(R(0xAEu) >> 4);
    }
    if (st == 5u) {
        if (R(ZPAGE) != 0u) { goto blank; }
        R(0x07A1u) = (uint8_t)(R(0xAFu) & 0x0Fu);
        R(0x07A0u) = (uint8_t)(R(0xAFu) >> 4);
    }
    return;
blank:
    R(0x079Fu) = 0x25u;
    R(0x07A0u) = 0x25u;
    R(0x07A1u) = 0x25u;
}

/* LA18E: the menu opens -- a row of its nametable a frame while the split
 * rises 4 lines a frame to $B0. */
static void menu_open(Mm3Machine *m, uint8_t caller_x)
{
    uint8_t keep;
    (void)mm3_sfx_queue(m, 0x1Au, caller_x);
    keep = R(ZSTEP);
    ++R(ZSTEP);
    R(0x97u) = 4u;
    mm3_objects_clear_oam(m);
    R(ZSTEP) = keep;
    if (R(zirq_index_undo) == 0u) { R(zirq_index_undo) = 1u; }
    for (;;) {
        if (R(ZSTEP) != 8u) {
            uint8_t x = RD(T_ROWS + R(ZSTEP)), y = 0u, a;
            for (;;) {
                a = (uint8_t)((R(zirq_nametable_address) & 0x0Cu) | RD(T_ROW_DATA + x));
                R(0x0780u + y) = a;
                if (a & 0x80u) { break; }
                R(0x0781u + y) = RD(T_ROW_DATA + 1u + x);
                R(0x0782u + y) = RD(T_ROW_DATA + 2u + x);
                R(z00) = R(0x0782u + y);
                do {
                    R(z01) = 0u;
                    a = RD(T_ROW_DATA + 3u + x);
                    if (a & 0x80u) {                  /* a run */
                        R(z01) = (uint8_t)(a & 0x7Fu);
                        ++x;
                        a = RD(T_ROW_DATA + 3u + x);
                    }
                    do {
                        R(0x0783u + y) = a;
                        ++y;
                        --R(z00);
                    } while ((int8_t)--R(z01) >= 0);
                    ++x;
                } while (!(R(z00) & 0x80u));
                x = (uint8_t)(x + 3u);
                y = (uint8_t)(y + 3u);
                if (y == 0u) { break; }
            }
            menu_bars(m);
            if (R(zirq_index_undo) == 0x0Bu) {
                R(0x0780u) = 0x20u;
                R(0x0781u) = (uint8_t)(R(0x0781u) - 0xC0u);
                R(0x07A3u) = 0xFFu;
            }
            ++R(zscreen_update_flag);
            ++R(ZSTEP);
        }
        if (R(zchr_bank_data + 2u) != 0x74u) {        /* @A217: the menu's CHR and palette */
            int i;
            R(zchr_bank_data + 2u) = 0x74u;
            R(zchr_bank_data + 3u) = 0x0Bu;
            R(zchr_bank_data + 4u) = 0x12u;
            R(zchr_bank_data + 5u) = 0x1Cu;
            for (i = 0x0F; i != 0; --i) { R(0x0610u + (unsigned)i) = RD(T_MENU_PAL + (unsigned)i); }
            R(zpalette_update_flag) = 0xFFu;
            mm3_chr_bankswitch_update(m);
        }
        menu_frame(m);
        if (R(ZLINE) == 0xB0u) { return; }
        R(ZLINE) = (uint8_t)(R(ZLINE) - 4u);
    }
}

/* LA50D: weapon x's bar, redrawn. */
static void bar_fill(Mm3Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)(R(ZWEAPON_M) << 1), i;
    (void)mm3_sfx_queue(m, 0x1Cu, x);
    R(0x0780u) = (uint8_t)((R(zirq_nametable_address) & 0x0Cu) | RD(T_FILL_HI + y));
    R(0x0781u) = RD(T_FILL_LO + y);
    R(0x0782u) = 6u;
    R(z00) = (uint8_t)(R(ZENERGY + x) & 0x1Fu);
    for (i = 0u; i != 7u; ++i) {
        uint8_t t = 4u;
        if (R(z00) >= 4u) {
            R(z00) = (uint8_t)(R(z00) - 4u);
        } else {
            t = R(z00);
            R(z00) = 0u;
        }
        R(0x0783u + i) = RD(T_BAR_TILE + t);
    }
    if (R(zirq_index_undo) == 0x0Bu) {
        R(0x0780u) = 0x20u;
        R(0x0781u) = (uint8_t)(R(0x0781u) - 0xC0u);
    }
    R(0x078Au) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
}

/* @A0E6: the menu closes (4 lines a frame), the weapon $A0 chosen: its
 * CHR, its colours; Mega Man beams back in (state 4). */
static void menu_close(Mm3Machine *m, const uint8_t chr[4])
{
    int i;
    while (R(ZLINE) != 0xE8u) {
        R(ZLINE) = (uint8_t)(R(ZLINE) + 4u);
        menu_frame(m);
        --R(0x95u);
    }
    if (R(ZWEAPON_M) >= 6u) {
        R(ZWEAPON_M) = (uint8_t)((uint8_t)((R(ZWEAPON_M) - 6u) << 1) | 1u);
    }
    R(zchr_bank_data + 5u) = chr[3];
    R(zchr_bank_data + 4u) = chr[2];
    R(zchr_bank_data + 3u) = chr[1];
    R(zchr_bank_data + 2u) = chr[0];
    R(zchr_bank_data + 3u) = RD(T_WPN_CHR + R(0xA0u));
    R(ZSTEP) = 0u;
    if (R(zirq_index_undo) == 1u) { R(zirq_index_undo) = 0u; }
    for (i = 0x0F; i != 0; --i) { R(0x0610u + (unsigned)i) = R(0x0630u + (unsigned)i); }
    {
        uint8_t y = (uint8_t)(R(0xA0u) << 2), x;
        for (x = 0u; x != 3u; ++x) {
            R(0x0611u + x) = RD(T_WPN_PAL + y + x);
            R(0x0631u + x) = R(0x0611u + x);
        }
        R(zpalette_update_flag) = x;
    }
    R(0x30u) = 4u;
    mm3_set_anim(m, 0u, 0x13u);
    ++R(0x05A0u);
    mm3_chr_bankswitch_update(m);
}

void mm3_weapon_get(Mm3Machine *m)                    /* LA15B */
{
    uint8_t chr[4];
    int i;
    for (i = 0; i < 4; ++i) { chr[i] = R(zchr_bank_data + 2u + (unsigned)i); }   /* $EA-$ED */
    menu_open(m, 0u);
    R(0x95u) = 0u;
    for (;;) {                                        /* the bar fills, a unit every 4 frames */
        if ((R(0x95u) & 3u) == 0u) {
            uint8_t x = (uint8_t)(R(ZWEAPON_M) + R(ZPAGE));
            if (R(ZENERGY + x) == 0x9Cu) { break; }
            ++R(ZENERGY + x);
            bar_fill(m, x);
        }
        menu_frame(m);
    }
    menu_close(m, chr);
}

/* ---- the pause menu (LA003) ---------------------------------------------------- */

#define T_CURSOR_Q   0xA5F5u     /* the cursor's queue entries */
#define T_CURSOR_OFF 0xA61Eu     /* by slot: its letters in the queue */

/* $A1 on a page (P and five weapons, left column even): its energy's sign
 * bit says whether it is had. */
static int had(Mm3Machine *m)
{
    return (R(ZENERGY + (uint8_t)(R(ZWEAPON_M) + R(ZPAGE))) & 0x80u) != 0u;
}

/* LA398: the cursor, by the held direction (repeating every 16 frames, $1F);
 * the menu's letters into the queue, the chosen one blinking. */
static void menu_cursor(Mm3Machine *m)
{
    uint8_t was = R(ZWEAPON_M), held = R(zjoy1_pressed), x, y;
    if (!(held & 0x0Fu)) {
        R(0x1Fu) = 0xF0u;
        goto shown;
    }
    R(0x1Fu) = (uint8_t)(R(0x1Fu) + 0x10u);
    if (R(0x1Fu) != 0u) { goto shown; }
    if (held & 0x01u) {                               /* right: the next column */
        for (;;) {
            if (R(ZWEAPON_M) & 0x80u) {
                if (R(ZWEAPON_M) == 0xFFu) { goto shown; }
                R(ZWEAPON_M) = 0u;
            } else {
                if (R(ZPAGE) != 0u && (R(ZWEAPON_M) & 1u)) { goto shown; }
                ++R(ZWEAPON_M);
                if (!(R(ZWEAPON_M) & 1u)) { R(ZWEAPON_M) = 0xFFu; goto shown; }
            }
            if (had(m)) { goto shown; }
        }
    } else if (held & 0x02u) {                        /* left */
        for (;;) {
            if (R(ZWEAPON_M) & 0x80u) {
                if (R(ZWEAPON_M) == 0x80u) { goto shown; }
                R(ZWEAPON_M) = 1u;
            } else {
                --R(ZWEAPON_M);
                if (R(ZWEAPON_M) & 1u) { R(ZWEAPON_M) = 0x80u; goto shown; }
            }
            if (had(m)) { goto shown; }
        }
    } else if (!(R(ZWEAPON_M) & 0x80u)) {
        if (held & 0x08u) {                           /* up (@A427) */
up:
            if (R(ZWEAPON_M) == 0u) { R(ZWEAPON_M) = 5u; goto down_check; }   /* (the down loop's test) */
            if (R(ZWEAPON_M) == 1u) { R(ZWEAPON_M) = 4u; }
            else { R(ZWEAPON_M) = (uint8_t)(R(ZWEAPON_M) - 2u); }
            if (!had(m)) { goto up; }
        } else if (held & 0x04u) {                    /* down (@A452) */
down:
            if (R(ZWEAPON_M) == 4u) { R(ZWEAPON_M) = 1u; }
            else if (R(ZWEAPON_M) == 5u) { R(ZWEAPON_M) = 0u; }
            else { R(ZWEAPON_M) = (uint8_t)(R(ZWEAPON_M) + 2u); }
down_check:
            if (!had(m)) { goto down; }
        }
    }
shown:                                                /* @A477 */
    if (was != R(ZWEAPON_M)) { (void)mm3_sfx_queue(m, 0x1Bu, 0u); }
    x = 0u;
    for (;;) {
        uint8_t a = (uint8_t)((R(zirq_nametable_address) & 0x2Cu) | RD(T_CURSOR_Q + x));
        R(0x0780u + x) = a;
        if (a == 0xFFu) { break; }
        ++x;
        for (y = 4u; y != 0u; --y) {
            R(0x0780u + x) = RD(T_CURSOR_Q + x);
            ++x;
        }
    }
    R(z00) = 5u;
    x = R(ZPAGE);
    y = 3u;
    do {
        if (R(ZENERGY + x) & 0x80u) {
            R(0x0780u + y) = RD(T_BAR_HI + x);
            R(0x0781u + y) = RD(T_BAR_LO + x);
        }
        ++x;
        y = (uint8_t)(y + 5u);
    } while ((int8_t)--R(z00) >= 0);
    if (R(0x95u) & 8u) {                              /* the blink */
        x = R(ZWEAPON_M);
        if (x & 0x80u) {
            if (x != 0xFFu) {
                R(0x07A1u) = 0x25u;
                R(0x07A2u) = 0x25u;
                R(0x07A6u) = 0x25u;
                R(0x07A7u) = 0x25u;
            }
        } else {
            y = RD(T_CURSOR_OFF + x);
            R(0x0780u + y) = 0x25u;
            R(0x0781u + y) = 0x25u;
        }
    }
    if (R(zirq_index_undo) == 0x0Bu) {
        for (y = 0u; y != 0x28u; y = (uint8_t)(y + 5u)) {
            R(0x0780u + y) = 0x20u;
            R(0x0781u + y) = (uint8_t)(R(0x0781u + y) - 0xC0u);
        }
    }
    ++R(zscreen_update_flag);
}

void mm3_pause(Mm3Machine *m)                         /* LA003 */
{
    uint8_t chr[4];
    int i;
    for (i = 0; i < 4; ++i) { chr[i] = R(zchr_bank_data + 2u + (unsigned)i); }
    for (i = 3; i >= 0; --i) { R(acurrent_background_palette + (unsigned)i) = R(0x0620u + (unsigned)i); }
    for (;;) {
        uint8_t p;
        menu_open(m, 0u);
        for (;;) {                                    /* @A01D */
            p = (uint8_t)(R(zjoy1_pressed_bits) & 0xD0u);
            if (p != 0u) {
                if (!(p & 0x40u) && !(R(ZWEAPON_M) & 0x80u)) { goto chosen; }
                if (!(p & 0x40u) && R(ZWEAPON_M) == 0xFFu) {   /* @A05C: an E-tank */
                    if (R(ZPAGE) == 0u) {
                        R(0x95u) = 0u;
                        if (R(0xAFu) != 0u) {
                            --R(0xAFu);
                            if ((R(0xAFu) & 0x0Fu) == 0x0Fu) { R(0xAFu) = (uint8_t)(R(0xAFu) - 6u); }
                            for (;;) {
                                R(ZWEAPON_M) = 0u;
                                if (R(ZENERGY) == 0x9Cu) { break; }
                                if ((R(0x95u) & 3u) == 0u) {
                                    ++R(ZENERGY);
                                    bar_fill(m, 0u);
                                }
                                menu_frame(m);
                            }
                        }
                    }
                } else {                              /* @A038: B, or the page's arrow */
                    while (R(ZLINE) != 0xE8u) {
                        R(ZLINE) = (uint8_t)(R(ZLINE) + 4u);
                        menu_frame(m);
                    }
                    R(ZPAGE) ^= 6u;
                    R(ZSTEP) = 0u;
                    R(ZWEAPON_M) = 0x80u;
                    break;
                }
            }
            menu_cursor(m);                           /* @A023 */
            menu_frame(m);
        }
    }
chosen:                                               /* @A0A0 */
    {
        uint8_t a = (uint8_t)(R(ZWEAPON_M) + R(ZPAGE));
        if (a != R(0xA0u)) { R(0xB5u) = 0u; }
        R(0xA0u) = a;
        if (a == 0u) {
            R(0xB1u) = 0u;
        } else {
            R(0xB1u) = (uint8_t)(a | 0x80u);
            if (R(ZPAGE) != 0u && (R(ZWEAPON_M) & 1u)) {   /* a Rush: he comes */
                R(ZWEAPON_M) = (uint8_t)((R(ZWEAPON_M) >> 1) + 6u);
                R(0x95u) = 0u;
                do { menu_frame(m); } while (R(0x95u) != 0x0Fu);
                mm3_thread_timer(m, 0x1Eu);
            }
        }
    }
    menu_close(m, chr);
}
