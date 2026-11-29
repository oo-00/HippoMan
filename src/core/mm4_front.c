/* mm4_front.c -- Mega Man 4's front end (bank $39), transcribed.  See
 * mm4_front.h. */
#include "core/mm4_front.h"

#include "core/mm4_objects.h"
#include "core/mm4_password.h"
#include "core/mm4_stage.h"
#include "core/mm4_story.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* Pad bits as MM4 keeps them ($14 new, $16 held): A $80, B $40, Select $20,
 * Start $10, Up $08, Down $04, Left $02, Right $01. */

/* $85AD: the camera, the room's state and the specials cleared. */
void mm4_front_reset_vars(Mm4Machine *m)
{
    static const uint16_t k_zero[] = {
        0x24, 0xF9, 0xFC, 0xFD, 0xFA, 0xFB, 0x0330, 0x0348, 0x0378, 0x0390, 0x25, 0x27, 0x28, 0xF0, 0xEF,
        0x3E, 0x3F, 0xAD, 0x0120, 0x0121, 0x0122, 0x0123, 0x3E, 0x32, 0x33, 0x35, 0x36, 0x3C, 0x013C,
        0x013D, 0x013A, 0x1C, 0x0135, 0x013C, 0x013D, 0xFD, 0x06F0, 0x06F1, 0x06F2, 0x06F3, 0x0130,
        0x0131, 0x0132
    };
    unsigned i;
    for (i = 0u; i < sizeof k_zero / sizeof k_zero[0]; ++i) { R(k_zero[i]) = 0u; }
    for (i = 0u; i < 0x40u; ++i) { R(0x0680u + i) = 0u; }
    R(0xF1) = 0x88u;
}

/* $8495: front-end screen $10 (0 CAPCOM, 1 title, 2 select, 3 the
 * copyright) of room $2A: faded out, its CHR (set $884E,$10, or $55 for
 * room 4) and 32 columns drawn, its palette, its sprites (the select: the
 * faces of those not beaten, $A9; the beaten ones' frames blanked), its
 * music, faded in. */
static void front_screen(Mm4Machine *m)
{
    uint8_t s = R(0x10), x, y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_thread_wait(m);
    R(0x10) = s;
    mm4_render_off(m);
    x = RD(0x884Eu + R(0x10));
    R(0x22) = x;
    if (R(0x2A) == 4u) { x = 0x55u; }
    mm4_chr_upload(m, x);
    mm4_render_on(m);
    s = R(0x10);
    mm4_lag(m, MM4_LAG_DRAW, 0xFEu);                   /* the upload's frames over: an NMI here ($85AD) */
    mm4_front_reset_vars(m);
    do {
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    R(0x10) = s;
    y = (uint8_t)(s << 5);
    for (x = 0u; x < 0x20u; ++x) { R(0x0620u + x) = RD(0x872Eu + (uint8_t)(y + x)); }
    x = R(0x10);
    if (x != 0u) {
        unsigned p;
        R(0x00) = RD(0x8856u + x);
        R(0x01) = RD(0x885Au + x);
        R(0x02) = R(0xA9);
        p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
        for (y = 0u; ; ++y) {
            uint8_t a = RD(p + y);
            if (a == 0xFFu) { break; }
            R(0x0200u + y) = a;
            if (y == 0xFFu) { break; }
        }
        R(0x03) = y;
        if (x == 2u) {
            uint8_t k;
            for (k = 0u; ; ++k) {                     /* the select's frame */
                uint8_t a = RD(0x8C4Fu + k);
                R(0x0780u + k) = a;
                if (a == 0xFFu) { break; }
            }
            R(0x02) = R(0xA9);
            R(0x04) = 0u;
            for (;;) {
                uint8_t c = (uint8_t)(R(0x02) & 1u);
                x = R(0x04);
                R(0x02) = (uint8_t)(R(0x02) >> 1);
                if (c) {                              /* beaten: the face's tiles blanked */
                    uint8_t a = RD(0x8C74u + x), lo;
                    R(0x0780) = a;
                    R(0x0787) = a;
                    R(0x078E) = a;
                    R(0x0795) = a;
                    lo = RD(0x8C6Cu + x);
                    R(0x0781) = lo;
                    R(0x0788) = (uint8_t)(lo + 0x20u);
                    R(0x078F) = (uint8_t)(lo + 0x40u);
                    R(0x0796) = (uint8_t)(lo + 0x60u);
                    ++R(0x19);
                    mm4_thread_wait(m);
                } else {                              /* the face's sprites */
                    unsigned q;
                    R(0x00) = RD(0x8C3Fu + x);
                    R(0x01) = RD(0x8C47u + x);
                    R(0x04) = x;
                    q = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
                    y = 0u;
                    x = R(0x03);
                    for (;;) {
                        uint8_t a = RD(q + y);
                        if (a == 0xFFu) { break; }
                        R(0x0200u + x) = a;
                        ++y;
                        ++x;
                        R(0x03) = x;
                        if (x == 0u) { break; }
                    }
                }
                if (++R(0x04) == 8u) { break; }
            }
        }
    }
    mm4_music(m, RD(0x8879u + R(0x10)));
    mm4_thread_wait(m);
    if (R(0x22) != 0x10u && R(0x2A) == 2u) {           /* the title: the palette at once */
        int k;
        for (k = 0x1F; k >= 0; --k) { R(0x0600u + (unsigned)k) = R(0x0620u + (unsigned)k); }
        R(0x18) = 0xFFu;
        return;
    }
    mm4_fade_in(m);
}

/* $8237: the select's cursor: Left/Right move the column ($10, 0-2),
 * Up/Down the row ($11, 0/3/6); its frame's six sprites placed, and
 * (every 8 frames) the frame's corners lit. */
static void select_cursor(Mm4Machine *m)
{
    uint8_t p = R(0x14), moved = 0u;
    if (p & 0x03u) {
        if (p & 0x01u) {
            if (++R(0x10) == 3u) { R(0x10) = 0u; }
        } else {
            if ((int8_t)--R(0x10) < 0) { R(0x10) = 2u; }
        }
        moved = 1u;
    } else if (p & 0x0Cu) {
        if (p & 0x08u) {
            R(0x11) = R(0x11) >= 3u ? (uint8_t)(R(0x11) - 3u) : 6u;
        } else {
            R(0x11) = (uint8_t)(R(0x11) + 3u);
            if (R(0x11) == 9u) { R(0x11) = 0u; }
        }
        moved = 1u;
    }
    if (moved) {
        uint8_t x = (uint8_t)(R(0x10) + R(0x11)), y, a;
        y = RD(0x885Eu + x);
        R(0x0200) = y;
        R(0x0204) = y;
        R(0x0208) = y;
        y = (uint8_t)(y + 0x28u);
        R(0x020C) = y;
        R(0x0210) = y;
        R(0x0214) = y;
        a = RD(0x8867u + x);
        R(0x0203) = a;
        R(0x020F) = a;
        a = (uint8_t)(a + 0x13u);
        R(0x0207) = a;
        R(0x0213) = a;
        a = (uint8_t)(a + 0x13u);
        R(0x020B) = a;
        R(0x0217) = a;
        mm4_sfx(m, 0x2Eu);
    }
    if (R(0x92) & 0x08u) {
        R(0x0201) = RD(0x88C0u);
        R(0x0205) = RD(0x88C4u);
        R(0x0209) = RD(0x88C8u);
        R(0x020D) = RD(0x88CCu);
        R(0x0211) = RD(0x88D0u);
        R(0x0215) = RD(0x88D4u);
    } else {
        R(0x0201) = 0x15u;
        R(0x0205) = 0x15u;
        R(0x0209) = 0x15u;
        R(0x020D) = 0x15u;
        R(0x0211) = 0x15u;
        R(0x0215) = 0x15u;
    }
}

/* $82FF: all eight beaten ($A9 = $FF): the backdrop blinks 40 frames and
 * the middle cell's picture comes (Dr. Cossack's stage). */
static void select_all_beaten(Mm4Machine *m)
{
    uint8_t y;
    if (R(0xA9) != 0xFFu) { return; }
    do {
        R(0x0610) = RD(0x889Fu + ((R(0x95) >> 2) & 1u));
        R(0x18) = 0xFFu;
        mm4_thread_wait(m);
    } while (++R(0x95) != 0x28u);
    for (y = 0x20u; y != 0u; --y) { R(0x021Fu + y) = RD(0x88D7u + y); }
    for (y = 0u; ; ++y) {
        uint8_t a = RD(0x887Du + y);
        R(0x0780u + y) = a;
        if (a == 0xFFu) { R(0x19) = a; break; }
    }
}

/* $8F93: the boss's show -- his CHR and the show's screen (stage $10,
 * room 2), his palettes, his animations; he drops in to his pose (frame 5)
 * while the colours come up; his name typed out; 240 frames. */
static void boss_intro(Mm4Machine *m)
{
    uint8_t s, x, y;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, (uint8_t)(R(0x22) | 0x18u));
    mm4_render_on(m);
    R(0x24) = 0u;
    R(0x2A) = 2u;
    s = R(0x22);
    R(0x22) = 0x10u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* (P5) an NMI in the column's drawing: taken first */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    R(0x22) = s;
    y = (uint8_t)(s << 4);
    for (x = 0u; x < 0x10u; ++x) {
        R(0x0620u + x) = RD(0x9596u + (uint8_t)(y + x));
        R(0x0630u + x) = 0x0Fu;
    }
    y = (uint8_t)(s * 3u + 0x92u);                     /* ASL / ADC / ADC: carries clear */
    for (x = 1u; x < 4u; ++x, ++y) {
        R(0x06F0u + x) = y;
        R(0x06F4u + x) = 0u;
        R(0x06F8u + x) = 0u;
    }
    R(0x0300) = 0x81u;
    mm4_anim_set(m, 0u, (uint8_t)(R(0x22) + 0x44u));
    R(0x0528) = 0x90u;
    R(0x0348) = 0u;
    R(0x0390) = 0u;
    R(0x0378) = 0x74u;
    R(0x0330) = 0x80u;
    if (R(0x22) == 4u) {                               /* (the Ring Man's ring?) a second figure */
        mm4_spawn_at(m, 0u, 1u, 0x0Fu);
        R(0x0331) = 0x7Fu;
        R(0x0379) = 0x63u;
        R(0x0301) = 0x81u;
    }
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    mm4_music(m, 0x0Fu);
    mm4_fade_in(m);
    R(0x0F) = 0x30u;
    for (;;) {                                         /* $905C: the sprite palettes come up */
        y = (uint8_t)(R(0x22) << 3);
        for (x = 0u; x < 8u; ++x, ++y) {
            uint8_t a = RD(0x9616u + x), b = RD(0x961Eu + y);
            a = a >= R(0x0F) ? (uint8_t)(a - R(0x0F)) : 0x0Fu;
            R(0x0610u + x) = a;
            R(0x0630u + x) = a;
            b = b >= R(0x0F) ? (uint8_t)(b - R(0x0F)) : 0x0Fu;
            R(0x0618u + x) = b;
            R(0x0638u + x) = b;
        }
        R(0x18) = 0xFFu;
        mm4_thread_timer(m, 0x0Au);
        if (R(0x0F) < 0x10u) { R(0x0F) = (uint8_t)(R(0x0F) - 0x10u); break; }
        R(0x0F) = (uint8_t)(R(0x0F) - 0x10u);
    }
    do {
        mm4_frame_sprites(m, 1);
    } while (R(0x0540) != 5u);
    R(0x9A) = 0u;
    mm4_front_type_name(m, (uint8_t)(R(0x22) + 0x0Bu));
    mm4_thread_timer(m, 0xF0u);
    R(0x06F0) = 0u;
    R(0x06F1) = 0u;
    R(0x06F2) = 0u;
    R(0x06F3) = 0u;
}

/* $9281: text Y typed a letter every 10 frames (with a click, bar lines
 * $0B-$12; the click's $F6BE keeps X in $00: the caller's `x` for the
 * first letter, then $FF15's 0). */
void mm4_front_type_name_x(Mm4Machine *m, uint8_t y, uint8_t x)
{
    unsigned p;
    R(0x04) = y;
    R(0x02) = RD(0x94D9u + y);
    R(0x03) = RD(0x94F1u + y);
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    R(0x0782) = 0u;
    R(0x0780) = RD(p);
    R(0x0781) = RD(p + 1u);
    for (y = 2u; ; ++y) {
        uint8_t a = RD(p + y);
        if (a == 0xFFu) { return; }
        R(0x0783) = a;
        R(0x0784) = 0xFFu;
        R(0x19) = 0xFFu;
        if (R(0x04) < 0x0Bu || R(0x04) >= 0x13u) {
            R(0x00) = x;
            mm4_sfx(m, 0x35u);
        }
        mm4_thread_timer(m, 0x0Au);
        x = 0u;
        ++R(0x0781);
        if (y == 0xFFu) { return; }
    }
}

void mm4_front_type_name(Mm4Machine *m, uint8_t y)
{
    unsigned p;
    R(0x04) = y;
    R(0x02) = RD(0x94D9u + y);
    R(0x03) = RD(0x94F1u + y);
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    R(0x0782) = 0u;
    R(0x0780) = RD(p);
    R(0x0781) = RD(p + 1u);
    for (y = 2u; ; ++y) {
        uint8_t a = RD(p + y);
        if (a == 0xFFu) { return; }
        R(0x0783) = a;
        R(0x0784) = 0xFFu;
        R(0x19) = 0xFFu;
        if (R(0x04) < 0x0Bu || R(0x04) >= 0x13u) { mm4_sfx(m, 0x35u); }
        mm4_thread_timer(m, 0x0Au);
        ++R(0x0781);
        if (y == 0xFFu) { return; }
    }
}

/* $8F93 for the Mega Game (mm4_mega.c): stage $22's boss's show. */
void mm4_front_boss_intro(Mm4Machine *m)
{
    boss_intro(m);
    R(0x2A) = 0u;
    R(0x24) = 0u;
}

/* $800C: power-on to the stage picked. */
int mm4_front_run(Mm4Machine *m)
{
    R(0x22) = 0x10u;
    R(0xF6) = 0x30u;
    mm4_bankswitch(m);
    R(0x10) = 3u;
    R(0x2A) = 4u;
    front_screen(m);                                   /* the copyright */
    mm4_thread_timer(m, 0x78u);
    R(0x10) = 0u;
    R(0x2A) = 1u;
    front_screen(m);                                   /* CAPCOM PRESENTS */
    mm4_thread_timer(m, 0x78u);
    for (;;) {
        /* $8037: the story ($FDCD: bank $1B), then the title */
        R(0xF5) = 0x1Bu;
        mm4_bankswitch(m);
        mm4_story(m);
        R(0xF5) = 0x39u;
        mm4_bankswitch(m);
        R(0x10) = 1u;
        R(0x2A) = 2u;
        front_screen(m);
        R(0x10) = 0xB0u;                              /* 1200 frames, then the story again */
        R(0x11) = 0x04u;
        for (;;) {
            if (R(0x14) & 0x90u) { goto picked; }
            if (R(0x14) & 0x2Cu) {                    /* GAME START / PASS WORD */
                mm4_sfx(m, 0x2Eu);
                R(0x0200) = (uint8_t)(R(0x0200) + 0x10u);
                if (R(0x0200) == 0xB7u) { R(0x0200) = 0x97u; }
            }
            mm4_thread_wait(m);
            if (R(0x10)-- == 0u) { --R(0x11); }
            if ((R(0x10) | R(0x11)) == 0u) { break; }
        }
        mm4_music(m, 0xF0u);
    }
picked:
    mm4_sfx(m, 0x2Au);
    if (R(0x0200) != 0x97u) {                          /* PASS WORD ($9672), then JMP $809D */
        if (mm4_password(m) < 0) { return -1; }
    }
    return mm4_front_select(m);
}

/* $809D: the stage select, the pick, the boss's show (or a castle's
 * screens). */
int mm4_front_select(Mm4Machine *m)
{
    R(0x10) = 2u;
    R(0x2A) = 0u;
    front_screen(m);
    R(0x10) = 1u;
    R(0x11) = 3u;
    R(0x95) = 0u;
    select_all_beaten(m);
    for (;;) {
        uint8_t a;
        if (m->mega_picture && ++m->mega_picture > 6) { return -1; }   /* (the Mega Game's band: drawn, left) */
        if (R(0x14) & 0x90u) {
            a = RD(0x8870u + (uint8_t)(R(0x10) + R(0x11)));
            if (!(a & 0x80u) && (a != 8u || R(0xA9) == 0xFFu)) {
                R(0x22) = a;
                mm4_sfx(m, 0x2Au);
                break;
            }
        } else {
            select_cursor(m);
        }
        {
            uint8_t c = R(0x10), r = R(0x11);
            mm4_thread_wait(m);
            R(0x11) = r;
            R(0x10) = c;
        }
    }
    if (R(0x22) >= 8u) {                               /* the castles ($80FE) */
        return mm4_castle(m);
    }
    boss_intro(m);
    R(0x2A) = 0u;
    R(0x24) = 0u;
    return R(0x22);
}
