/* mm3_ending.c -- Mega Man 3's ending (docs/MM3_PORT_PLAN.md, N6),
 * transcribed from bank $0C $8000, with the routines it calls at $A000 in
 * banks $0E (the text), $0D (a sprite picture), $01 (a look: mm3_stage_look)
 * and $0F (the credits).  Labels are MM3's addresses.  The credits loop
 * forever. */
#include "core/mm3_ending.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZOAM      0x97u
#define ZDRAWN    0x70u
#define ZSTAGE_   0x22u
#define ZFRAME95_ 0x95u

/* LFD80: a frame of the objects ($97 as it is), the banks kept. */
static void frame_keep(Mm3Machine *m)
{
    uint8_t f4 = R(zbank_data_1_undo), f5 = R(zbank_data_2_undo);
    mm3_objects_draw_wait(m);
    R(zbank_data_2_undo) = f5;
    R(zbank_data_1_undo) = f4;
    mm3_bankswitch(m);
}

/* LFD6E: the same from $97 = 4. */
static void frame_4(Mm3Machine *m)
{
    R(ZOAM) = 4u;
    frame_keep(m);
}

static void draw_screen(Mm3Machine *m, uint8_t screen, uint8_t ten)   /* LE8B4, then LEF8C to the end */
{
    mm3_screen_pointer(m, screen);
    do {
        R(0x10u) = ten;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
}

static void chr_from(Mm3Machine *m, uint16_t table)
{
    int i;
    for (i = 5; i >= 0; --i) { R(zchr_bank_data + (unsigned)i) = RD(table + (unsigned)i); }
}

static void screen_clear(Mm3Machine *m)             /* fade out, objects gone, a frame */
{
    R(zscreen_pause_flag) = 0u;
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_objects_clear(m);
    mm3_thread_wait(m);
}

/* ---- bank $0C ------------------------------------------------------------------------ */

/* L0C_85F3: PPU-queue strings x ($8903/$8918) into $0780, $10 ORed into
 * each address's high byte. */
static void queue_strings(Mm3Machine *m, uint8_t x)
{
    uint16_t p;
    uint8_t y = 0u, a;
    R(z02) = RD(0x8903u + x);
    R(0x03u) = RD(0x8918u + x);
    p = (uint16_t)(R(0x03u) << 8 | R(z02));
    for (;;) {
        a = (uint8_t)(RD(p + y) | R(0x10u));
        R(ascreen_ppu_address + y) = a;
        if (a & 0x80u) { break; }
        ++y;
        R(ascreen_ppu_address + y) = RD(p + y);
        ++y;
        a = RD(p + y);
        R(ascreen_ppu_address + y) = a;
        R(z00) = a;
        ++y;
        do {
            R(ascreen_ppu_address + y) = RD(p + y);
            ++y;
        } while ((int8_t)--R(z00) >= 0);
    }
    R(zscreen_update_flag) = a;
}

/* L0C_85BD: block $28 of screen $29 into the queue (as it scrolls left),
 * then $28 down a step. */
static void scroll_block(Mm3Machine *m)
{
    uint8_t b = R(0x28u), a;
    R(z00) = (uint8_t)((b >> 3) & 7u);
    a = (uint8_t)(((b << 3) & 0x38u) | R(z00));
    R(0x28u) = a;
    if (a < 0x10u) {
        R(0x10u) = (uint8_t)(((R(0x29u) ^ 1u) << 2) & 4u);
        mm3_draw_block_row(m, R(0x29u));
    }
    R(0x28u) = b;
    if ((int8_t)--R(0x28u) < 0) {
        R(0x28u) = 0x3Fu;
        ++R(0x29u);
    }
}

/* @81AA: the background's colours 5-7 cycled from $86D6. */
static void palette_cycle(Mm3Machine *m)
{
    uint8_t y = (uint8_t)(R(0x0104u) * 3u), x;
    for (x = 5u; x < 8u; ++x) { R(acurrent_background_palette + x) = RD(0x86D6u + y++); }
    R(zpalette_update_flag) = 8u;
    if (++R(0x0104u) == 6u) { R(0x0104u) = 0u; }
}

/* ---- bank $0E: the text, a letter a frame ------------------------------------------- */

static void text_letter(Mm3Machine *m)              /* L0E_A003's @A029 */
{
    uint16_t p = (uint16_t)(R(0xB7u) << 8 | R(0xB6u));
    uint8_t y = R(0xB8u), a;
    if (y == 0xFFu) { return; }
    a = RD(p + y);
    if (a == 0xFFu) { R(0xB8u) = 0xFFu; return; }
    if (a == 0xFEu) {                                 /* a new line */
        ++y;
        R(0x0780u) = RD(p + y);
        ++y;
        R(0x0781u) = RD(p + y);
        ++y;
    }
    R(0x0783u) = RD(p + y);
    R(0xB8u) = (uint8_t)(y + 1u);
    R(0x0782u) = 0u;
    R(0x0784u) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
}

static void text_next(Mm3Machine *m)                /* L0E_A003 */
{
    ++R(0x0781u);
    text_letter(m);
}

static void text_start(Mm3Machine *m, uint8_t x)    /* L0E_A006: text x */
{
    uint16_t p;
    R(0xB6u) = RD(0xA0A5u + x);
    R(0xB7u) = RD(0xA0B3u + x);
    p = (uint16_t)(R(0xB7u) << 8 | R(0xB6u));
    R(0xB8u) = 0u;
    R(0x0780u) = RD(p);
    R(0x0781u) = RD(p + 1u);
    R(0xB8u) = 2u;
    text_letter(m);
}

static void text_clear(Mm3Machine *m)               /* L0E_A000: the two lines blanked */
{
    unsigned x;
    int y;
    for (x = 0u; x < 4u; x += 2u) {
        R(0x0780u) = RD(0xA0A1u + x);
        R(0x07A3u) = RD(0xA0A2u + x);
        R(0x0781u) = RD(0xA09Du + x);
        R(0x07A4u) = RD(0xA09Eu + x);
        R(0x0782u) = 0x1Fu;
        R(0x07A5u) = 0x1Fu;
        for (y = 0x1F; y >= 0; --y) {
            R(0x0783u + (unsigned)y) = 0u;
            R(0x07A6u + (unsigned)y) = 0u;
        }
        R(0x07C6u) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        mm3_thread_wait(m);
    }
}

/* ---- bank $0D: a sprite picture ------------------------------------------------------ */

/* L0D_A000: picture $0540 into OAM ($97 and $0560 past it), its sprite
 * palette into $0618. */
static void picture_next(Mm3Machine *m)
{
    uint16_t p;
    uint8_t y = R(0x0540u), x;
    R(z00) = RD(0xA04Du + y);
    R(z01) = RD(0xA056u + y);
    p = (uint16_t)(R(z01) << 8 | R(z00));
    y = 0u;
    do {
        uint8_t a = RD(p + y);
        if (a == 0xFFu) { break; }
        R(0x0200u + y) = a;
        ++y;
        R(0x0200u + y) = RD(p + y);
        ++y;
        R(0x0200u + y) = RD(p + y);
        ++y;
        R(0x0200u + y) = RD(p + y);
        ++y;
    } while (y != 0u);
    R(ZOAM) = y;
    R(0x0560u) = y;
    y = (uint8_t)(R(0x0540u) << 3);
    for (x = 0u; x != 8u; ++x) { R(0x0618u + x) = RD(0xA360u + y++); }
    R(zpalette_update_flag) = x;
    ++R(0x0540u);
}

/* ---- bank $0F: the credits (L0F_A000), forever ------------------------------------- */

static void credits_line(Mm3Machine *m)             /* @A02C: a line of the roll at $FA */
{
    uint16_t p;
    uint8_t x = R(0xB8u), y, a;
    R(z02) = (uint8_t)(R(zscreen_ycoord) >> 3);
    R(z00) = RD(0xA24Eu + x);
    R(z01) = RD(0xA289u + x);
    p = (uint16_t)(R(z01) << 8 | R(z00));
    a = (uint8_t)(R(zscreen_ycoord) & 0xF8u);
    R(0x03u) = (uint8_t)(a >> 6);                     /* ASL/ROL $03 twice */
    R(0x04u) = (uint8_t)(a << 2);
    if (x >= 0x3Bu || RD(p) != R(z02)) {              /* @A059: a blank line */
        R(ascreen_ppu_address) = (uint8_t)(R(0x03u) | 0x24u);
        R(0x0781u) = R(0x04u);
        R(ascreen_ppu_size) = 0x1Fu;
        for (y = 0x1Fu; y != 0xFFu; --y) { R(ascreen_ppu_data + y) = 0x24u; }
        R(0x07A3u) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        return;
    }
    R(0x05u) = RD(p + 1u);                            /* @A07A: indent, the letters, blanks to 32 */
    x = 0u;
    do { R(ascreen_ppu_data + x) = 0x24u; ++x; } while ((int8_t)--R(0x05u) >= 0);
    R(0x0781u) = R(0x04u);
    R(ascreen_ppu_address) = (uint8_t)(R(0x03u) | 0x24u);
    R(ascreen_ppu_size) = 0x1Fu;
    R(z02) = RD(p + 2u);
    y = 3u;
    do {
        R(ascreen_ppu_data + x) = RD(p + y);
        ++y;
        ++x;
    } while ((int8_t)--R(z02) >= 0);
    do { R(ascreen_ppu_data + x) = 0x24u; ++x; } while (x != 0x20u);
    R(0x07A3u) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
    ++R(0xB8u);
}

static void credits_end(Mm3Machine *m)              /* @A137: the roll done, the last walk */
{
    uint8_t x, a;
    if ((R(0x0300u) & 0x80u) == 0u) {
        for (x = 1u; x != 0xFFu; --x) {
            R(0x0300u + x) = 0x80u;
            R(0x0580u + x) = 0x80u;
            R(0x05C0u + x) = RD(0xA232u + x);
            R(0x03C0u + x) = RD(0xA234u + x);
            R(0x0360u + x) = 0xF8u;
            R(0x05E0u + x) = 0u;
            R(0x05A0u + x) = 0u;
        }
        R(0x0780u) = 0x25u;
        R(0x0781u) = 0xD6u;
        R(0x0784u) = 0x26u;
        R(0x0785u) = 0x16u;
        R(0x0782u) = 0u;
        R(0x0786u) = 0u;
        R(0x0500u) = 0u;
    }
    if (--R(0x0361u) == 0u) { R(0x0301u) = 0u; }     /* @A181 */
    if (R(0x05C0u) != 7u) {                           /* @A18B */
        a = --R(0x0360u);
        if ((a & 7u) == 0u && a < 0xB1u && a >= 0x50u) {
            --R(0x0781u);
            --R(0x0785u);
            x = R(0x0560u);
            if (x != 0x0Cu) {
                R(0x0783u) = RD(0xA236u + x);
                R(0x0787u) = RD(0xA242u + x);
                R(0x0788u) = 0xFFu;
                R(zscreen_update_flag) = 0xFFu;
                ++R(0x0560u);
            }
        }
        if (R(0x0360u) != 0x20u) { return; }          /* @A1CA */
        R(0x0440u) = 0x44u;
        R(0x0460u) = 3u;
        R(0x05C0u) = 7u;
        R(0x05A0u) = 0u;
        R(0x05E0u) = 0u;
    }
    if (0x7Cu < R(0x03C0u)) {                         /* @A1E8 */
        R(0x03C0u) = 0x7Cu;
        ++R(0x03C0u);
        return;
    }
    mm3_object_move_y(m, 0u);
    ++R(0x0360u);
}

static void credits(Mm3Machine *m)
{
    uint8_t x, y;
    R(ZFRAME95_) = 0u;
    mm3_wr(m, 0xA006u, 0u);                           /* STA $A006: mirroring, vertical */
    R(zscreen_pause_flag) = 0u;
    R(0x0500u) = 0u;
    R(0x0520u) = 0u;
    R(0x0540u) = 0u;
    R(0x0560u) = 0u;
    R(0x0300u) = 0u;
    R(0x0310u) = 0u;
    for (;;) {                                        /* @A01B */
        if ((R(0x0300u) & 0x80u) == 0u && (R(ZFRAME95_) & 1u) == 0u
            && (R(zscreen_ycoord) & 7u) == 0u) {
            credits_line(m);
        }
        if (R(zscreen_ycoord) == 0u && R(0xB8u) == 0x3Bu && R(0x0540u) == 2u) {   /* @A0C0 */
            credits_end(m);
        } else if ((R(ZFRAME95_) & 1u) == 0u) {       /* @A0D4: up a line every other frame */
            if (++R(zscreen_ycoord) == 0xF0u) {
                R(zscreen_ycoord) = 0u;
                if (R(0xB8u) == 0x3Bu) { ++R(0x0540u); }
            }
        }
        x = 0u;                                       /* @A0EF: the sprites along the bottom */
        for (y = 0u; y < 0x30u; y = (uint8_t)(y + 4u)) {
            if (y >= 0x18u) { x = 0x20u; }
            R(0x0200u + y) = (uint8_t)(RD(0xA202u + y) + R(0x0500u + x));
            R(0x0201u + y) = RD(0xA203u + y);
            R(0x0202u) = RD(0xA204u + y);             /* not indexed: the ROM's */
            R(0x0203u + y) = RD(0xA205u + y);
        }
        R(ZOAM) = y;
        R(0x0500u) = (uint8_t)(R(0x0500u) + 2u);
        R(0x0520u) = (uint8_t)(R(0x0520u) + 3u);
        frame_keep(m);
        if (m->mega && R(0x05C0u) == 7u && (R(zjoy1_pressed_bits) & 0x10u)) {   /* the Mega Game: */
            m->mega_result = MM3_MEGA_ENDING;         /* the roll done, Start: back to its select */
            return;
        }
    }
}

/* ---- the ending (L0C_8000) ---------------------------------------------------------- */

int mm3_ending(Mm3Machine *m)
{
    int i;
    uint8_t y, x;

    R(zscreen_pause_flag) = 0u;
    mm3_thread_timer(m, 0xB4u);
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_objects_clear(m);
    mm3_thread_wait(m);
    mm3_music_queue(m, 0xF0u, 0u);
    R(0xB1u) = 0u;
    R(0xB2u) = 0u;
    R(0xB3u) = 0u;
    R(ZDRAWN) = 0u;
    R(znametable_undo) = 0u;
    R(zscreen_xcoord_undo) = 0u;
    R(zirq_index_undo) = 0u;
    mm3_disable_render(m);
    mm3_init_ppu(m, 0x20u, 0u, 0u);
    mm3_enable_render(m);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x863Eu + (unsigned)i); }
    chr_from(m, 0x8626u);
    R(zchr_bank_data) = 0x66u;
    mm3_chr_bankswitch_update(m);
    mm3_thread_wait(m);
    R(zbank_data_2_undo) = 0x0Du;
    mm3_bankswitch(m);
    R(0x10u) = 0u;
    queue_strings(m, 0x12u);
    mm3_thread_wait(m);
    mm3_fade_in(m);
    mm3_thread_timer(m, 0xF0u);
    mm3_fade_out(m);
    R(ZSTAGE_) = 0x16u;
    draw_screen(m, 2u, 0u);
    R(zchr_bank_data) = 0x78u;
    mm3_chr_bankswitch_update(m);
    for (y = 1u; y != 0xFFu; --y) {
        R(0x0300u + y) = 0x80u;
        R(0x0580u + y) = 0x90u;
        R(0x05C0u + y) = RD(0x86D0u + y);
        R(0x0360u + y) = RD(0x86D2u + y);
        R(0x03C0u + y) = RD(0x86D4u + y);
        R(0x0380u + y) = 0u;
        R(0x05E0u + y) = 0u;
        R(0x05A0u + y) = 0u;
        R(0x03E0u + y) = 0u;
        R(0x0440u + y) = 0u;
        R(0x0460u + y) = 0u;
    }
    for (i = 7; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0x869Eu + (unsigned)i); }
    R(zirq_index_undo) = 0x11u;
    R(zscanline_undo) = 0xC0u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    R(0x0104u) = 0u;
    R(0x0520u) = 0u;
    R(0xB8u) = 0u;
    R(0x0500u) = 0x0Bu;

    for (;;) {                                        /* @80F6 */
        if (R(0x0360u) == 0xD0u) {
            if (R(0x05C0u) != 0x13u) {
                mm3_set_anim(m, 0u, 0x13u);
                ++R(0x05A0u);
            }
            if (R(0x05A0u) == 0u) {                   /* @810C: up, faster each frame */
                unsigned s;
                int c;
                R(0x05E0u) = 0u;
                s = (unsigned)R(0x03A0u) - R(0x0440u);
                R(0x03A0u) = (uint8_t)s;
                c = (s >> 8) & 1u;
                s = (unsigned)R(0x03C0u) - R(0x0460u) - (unsigned)c;
                R(0x03C0u) = (uint8_t)s;
                if (s & 0x100u) { break; }            /* off the top: @81E1 */
                s = (unsigned)R(0x0440u) + 0x3Fu + 1u;
                R(0x0440u) = (uint8_t)s;
                R(0x0460u) = (uint8_t)(R(0x0460u) + (s >> 8));
            }
        } else if (R(0x0520u) == 0u) {                /* @813F */
            if (R(0x0500u) == 0x0Eu) {                /* @8193: along */
                ++R(0x0360u);
                if (R(0x05C0u) != 4u) {
                    mm3_set_anim(m, 0u, 4u);
                    R(0x0580u) |= 0x40u;
                }
            } else {
                R(zbank_data_2_undo) = 0x0Eu;
                mm3_bankswitch(m);
                if ((R(ZFRAME95_) & 3u) == 0u) {
                    if (R(0xB8u) == 0u) {
                        x = R(0x0500u);
                        if (x == 0x0Cu) { mm3_music_queue(m, 0x12u, x); }
                        text_start(m, x);
                    } else {
                        text_next(m);
                        if (R(0xB8u) == 0xFFu) {
                            ++R(0x0500u);
                            R(0x0520u) = 0xB4u;
                        }
                    }
                }
            }
        } else {                                      /* @817F */
            R(0x05E1u) = 0u;
            if (--R(0x0520u) == 0u) {
                R(0xB8u) = 0u;
                R(zscreen_pause_flag) = 0u;
                text_clear(m);
            }
        }
        if ((R(ZFRAME95_) & 3u) == 0u) { palette_cycle(m); }   /* @81AA */
        R(ZOAM) = 8u;
        frame_keep(m);
    }

    screen_clear(m);                                  /* @81E1 */
    mm3_wr(m, 0xA000u, 0u);                           /* mirroring: vertical */
    for (i = 0x0F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x865Eu + (unsigned)i); }
    R(0x0630u) = 0x22u;
    R(ZSTAGE_) = 0x14u;
    draw_screen(m, 0u, 4u);
    draw_screen(m, 1u, 0u);
    chr_from(m, 0x862Cu);
    mm3_chr_bankswitch_update(m);
    R(0x03C0u) = 0x34u;
    R(0x0360u) = 0xF8u;
    R(0x0580u) = 0x80u;
    mm3_set_anim(m, 0u, 4u);
    R(znametable_undo) = 5u;
    R(0x29u) = 1u;
    R(zirq_nametable) = 1u;
    R(0x28u) = 0x1Fu;
    R(zbank_data_2_undo) = 0x0Du;
    mm3_bankswitch(m);
    R(0x10u) = 4u;
    queue_strings(m, 0x00u);
    mm3_thread_wait(m);
    queue_strings(m, 0x01u);
    mm3_thread_wait(m);
    queue_strings(m, 0x10u);
    mm3_thread_wait(m);
    queue_strings(m, 0x11u);
    mm3_thread_wait(m);
    queue_strings(m, 0x06u);
    R(zirq_index_undo) = 0x0Fu;
    R(zscanline_undo) = 0x40u;
    R(zirq_xcoord_1) = 0u;
    R(zirq_xcoord_2) = 0u;
    R(0x0500u) = 0u;
    R(0x0520u) = 0u;
    R(0x0540u) = 0u;
    R(0x0560u) = 0u;
    mm3_thread_wait(m);
    mm3_fade_in(m);

    for (;;) {                                        /* @82B6 */
        if (R(0x0360u) != 0x80u) {
            if ((R(ZFRAME95_) & 1u) == 0u) { --R(0x0360u); }
        } else {                                      /* @82C9 */
            if ((R(zscreen_xcoord_undo) | R(znametable_undo)) == 0u) {
                mm3_set_anim(m, 0u, 0x64u);
                break;                                /* @836D */
            }
            --R(zirq_xcoord_1);
            if ((R(ZFRAME95_) & 1u) == 0u) {          /* the screen left a pixel */
                unsigned s = (unsigned)R(zscreen_xcoord_undo) - 1u;
                R(zscreen_xcoord_undo) = (uint8_t)s;
                R(znametable_undo) = (uint8_t)(R(znametable_undo) - ((s >> 8) & 1u));
                if ((s & 3u) == 3u) { scroll_block(m); }
            }
            if (R(0x0500u) == 0u) {                   /* @82F9 */
                unsigned s = (unsigned)R(zirq_xcoord_2) - 4u;
                R(zirq_xcoord_2) = (uint8_t)s;
                R(zirq_nametable) = (uint8_t)((R(zirq_nametable) - ((s >> 8) & 1u)) & 1u);
                if (R(zirq_nametable) == 0u) {
                    /* @8354 */
                } else if (R(zirq_xcoord_2) != 0u) {  /* @833B */
                    if (R(zscreen_update_flag) == 0u && R(0x0520u) != 4u) {
                        uint8_t a = R(0x0520u)++;
                        R(0x10u) = 4u;
                        queue_strings(m, (uint8_t)(a + 2u));
                    }
                } else {
                    R(0x0500u) = 0xA1u;
                    R(zbank_data_2_undo) = 0x0Du;
                    mm3_bankswitch(m);
                    picture_next(m);
                    R(0x0520u) = 0u;
                    R(0x10u) = 4u;
                    queue_strings(m, (uint8_t)(R(0x0540u) + 6u));
                    --R(0x0500u);
                }
            } else {
                --R(0x0500u);                         /* @8335 */
            }
        }
        if (R(0x0500u) == 0u) {                       /* @8354 */
            R(ZOAM) = 4u;
            R(0x0560u) = 4u;
        } else {
            R(ZOAM) = R(0x0560u);
        }
        frame_keep(m);
    }

    do {                                              /* @836D */
        R(ZOAM) = R(0x0560u);
        frame_keep(m);
    } while (R(0x05A0u) == 0u);
    R(0x05E0u) = 0u;
    mm3_thread_timer(m, 0x78u);
    R(zirq_index_undo) = 0x10u;
    R(zscanline_undo) = 0x88u;
    while (++R(zscanline_undo) != 0xE8u) {            /* @838C: the split down the screen */
        frame_4(m);
        R(0x05E0u) = 0u;
    }
    mm3_wr(m, 0xA000u, 1u);                           /* @839F: mirroring: horizontal */
    R(zscreen_pause_flag) = 0u;
    R(zirq_index_undo) = 0u;
    draw_screen(m, 6u, 8u);
    R(znametable_undo) = 2u;
    R(zscreen_ycoord) = 0xEFu;
    for (;;) {                                        /* @83C5 */
        ++R(0x03C0u);
        if (--R(zscreen_ycoord) == 0x70u) { break; }
        R(0x05E0u) = 0u;
        frame_4(m);
    }
    R(0x05C0u) = 0x65u;
    R(0x05E0u) = 0u;
    R(0x05A0u) = 0u;
    for (y = 1u; y != 0xFFu; --y) {
        R(0x0301u + y) = 0x80u;
        R(0x0581u + y) = 0x80u;
        R(0x05C1u + y) = RD(0x86A6u + y);
        R(0x05E1u + y) = 0u;
        R(0x05A1u + y) = 0u;
        R(0x03E1u + y) = 0u;
        R(0x0381u + y) = 0u;
        R(0x0501u + y) = 0u;
        R(0x0521u + y) = 0u;
        R(0x03C1u + y) = RD(0x86A8u + y);
        R(0x0361u + y) = RD(0x86AAu + y);
    }
    R(0x0522u) = 8u;
    for (i = 7; i >= 0; --i) {
        R(0x0618u + (unsigned)i) = RD(0x86B0u + (unsigned)i);
        R(0x0638u + (unsigned)i) = RD(0x86B0u + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
    for (;;) {                                        /* L0C_8430 */
        if ((R(ZFRAME95_) & 1u) == 0u) {
            if (--R(0x0362u) == 0xB8u) { break; }
            y = (uint8_t)(R(0x0502u) & 3u);
            if (RD(0x86ACu + y) != 0u || --R(0x03C2u) == 0u) { ++R(0x03C2u); }
            if (--R(0x0522u) == 0u) {
                R(0x0522u) = 8u;
                ++R(0x0502u);
            }
        }
        frame_4(m);
    }

    mm3_thread_timer(m, 0xF0u);                       /* @8466 */
    screen_clear(m);
    mm3_wr(m, 0xA000u, 0u);
    R(0x0300u) = 0u;
    mm3_music_queue(m, 0x0Fu, 0u);
    R(zbank_data_2_undo) = 0x13u;
    R(ZSTAGE_) = 0x13u;
    mm3_bankswitch(m);
    mm3_screen_pointer(m, 3u);
    R(ZDRAWN) = 0u;
    do {
        R(0x10u) = 0u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    mm3_disable_render(m);
    mm3_init_ppu(m, 0x24u, 0x24u, 0u);
    mm3_enable_render(m);
    mm3_thread_wait(m);
    chr_from(m, 0x8632u);
    mm3_chr_bankswitch_update(m);
    for (i = 0x0F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x866Eu + (unsigned)i); }
    R(0x0630u) = 0x0Fu;
    R(zscreen_xcoord_undo) = 0u;
    R(znametable_undo) = 0u;
    R(zscreen_ycoord) = 0u;
    R(0x10u) = 0u;
    queue_strings(m, 0x13u);
    mm3_thread_wait(m);
    mm3_fade_in(m);
    mm3_thread_timer(m, 0xB4u);
    R(0x0500u) = 0u;
    R(0x0310u) = 0x80u;
    R(0x0590u) = 0x80u;
    R(0x5Au) = 0x80u;
    R(0x03D0u) = 0x70u;
    R(0x0370u) = 0x58u;
    do {                                              /* L0C_850F: the eight, one by one */
        R(0x10u) = 0u;
        R(0x0310u) = 0u;
        queue_strings(m, 0x14u);
        mm3_thread_wait(m);
        R(zbank_data_2_undo) = 0x01u;
        mm3_bankswitch(m);
        x = R(0x0500u);
        R(0x05D0u) = RD(0x86B8u + x);
        R(0x05F0u) = 0u;
        R(0x05B0u) = 0u;
        mm3_stage_look(m, RD(0x86C0u + x));           /* bank $01 $A000 */
        mm3_chr_bankswitch_update(m);
        R(0x0310u) = 0x80u;
        do { frame_4(m); } while (RD(0x86C8u + R(0x0500u)) != R(0x05B0u));   /* @8544 */
        R(zscreen_pause_flag) = 0u;
        R(zbank_data_2_undo) = 0x0Eu;
        mm3_bankswitch(m);
        text_start(m, R(0x0500u));
        mm3_thread_wait(m);
        for (;;) {                                    /* L0C_8566 */
            text_next(m);
            if (R(0xB8u) == 0xFFu) { break; }
            mm3_thread_timer(m, 4u);
        }
        mm3_thread_timer(m, 0xB4u);                   /* @8577 */
    } while (++R(0x0500u) != 8u);

    for (i = 0x1F; i >= 0; --i) {                     /* @8589 */
        R(acurrent_background_palette + (unsigned)i) = RD(0x867Eu + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
    chr_from(m, 0x8638u);
    mm3_chr_bankswitch_update(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    R(0xB8u) = 0u;
    R(znametable_undo) = 1u;
    R(zbank_data_2_undo) = 0x0Fu;
    mm3_bankswitch(m);
    credits(m);                                       /* JMP $A000 (bank $0F): never returns (bar the Mega Game's) */
    return 0;
}
