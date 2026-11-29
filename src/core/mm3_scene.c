/* mm3_scene.c -- the scenes on the way to Wily (docs/MM3_PORT_PLAN.md,
 * N6), transcribed from bank $0B (bank $0E's text): past Break Man, the
 * castle -- Mega Man arrives, the text crawls, Rush Jet flies him in -- and
 * the castle's map between Wily's stages.  Labels are MM3's addresses. */
#include "core/mm3_scene.h"

#include "core/mm3_ending.h"
#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZOAM      0x97u
#define ZDRAWN    0x70u
#define ZWILY     0x75u          /* Wily's stage: 0-5 */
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

static void screen_dark(Mm3Machine *m)              /* the common opening */
{
    R(zscreen_pause_flag) = 0u;
    mm3_fade_out(m);
}

static void draw_screen(Mm3Machine *m, uint8_t screen)   /* LE8B4, then LEF8C to the end */
{
    mm3_screen_pointer(m, screen);
    do {
        R(0x10u) = 0u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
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

/* ---- the map between Wily's stages (L0B_8439) ---------------------------------------- */

static void map_frame(Mm3Machine *m)                /* L0B_8525: the castle's marker blinks */
{
    uint8_t y;
    R(ZOAM) = 0xC8u;
    y = R(ZWILY);
    if (y < 4u) {
        uint8_t x = RD(0x875Eu + y);
        R(0x0202u + x) = (uint8_t)(((R(ZFRAME95_) >> 3) & 1u) + 2u);
    }
    frame_keep(m);
}

static void map_done(Mm3Machine *m)                 /* L0B_854B: the stages passed, drawn */
{
    uint8_t y, x;
    R(0x10u) = 0x40u;
    for (R(0x0500u) = 0u; ; ++R(0x0500u)) {
        y = R(0x0500u);
        if (y == R(ZWILY)) { return; }
        x = RD(0x8762u + y);
        R(z00) = RD(0x8768u + y);
        y = R(0x10u);
        do {
            R(0x0200u + y) = RD(0x8774u + x);
            R(0x0201u + y) = RD(0x8775u + x);
            R(0x0202u + y) = RD(0x8776u + x);
            R(0x0203u + y) = RD(0x8777u + x);
            x = (uint8_t)(x + 4u);
            y = (uint8_t)(y + 4u);
            R(0x10u) = y;
        } while ((int8_t)--R(z00) >= 0);
    }
}

static void map_next(Mm3Machine *m)                 /* L0B_8591: the way to the next, a step at a time */
{
    uint8_t y = R(0x0500u), x;
    int i;
    x = RD(0x8762u + y);
    R(0x0Fu) = RD(0x8768u + y);
    y = RD(0x876Eu + y);
    do {
        R(0x0240u + y) = RD(0x8774u + x);
        R(0x0241u + y) = RD(0x8775u + x);
        R(0x0242u + y) = RD(0x8776u + x);
        R(0x0243u + y) = RD(0x8777u + x);
        x = (uint8_t)(x + 4u);
        y = (uint8_t)(y + 4u);
        R(0x10u) = y;
        (void)mm3_sfx_queue(m, 0x1Cu, x);
        for (i = 0; i < 4; ++i) { map_frame(m); }
    } while ((int8_t)--R(0x0Fu) >= 0);
    if (R(ZWILY) != 5u) { return; }
    R(0x0301u) = 0x80u;                               /* the last: Wily's machine */
    R(0x0581u) = 0x80u;
    R(0x0381u) = 0u;
    R(0x03E1u) = 0u;
    R(0x05E1u) = 0u;
    R(0x05A1u) = 0u;
    R(0x05C1u) = 0x7Bu;
    R(0x0361u) = 0x60u;
    R(0x03C1u) = 0x4Cu;
}

static void scene_map(Mm3Machine *m)
{
    int i;
    screen_dark(m);
    mm3_music_queue(m, 0x36u, 0x10u);                 /* (X as LC752 leaves it) */
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_objects_clear(m);
    mm3_thread_wait(m);
    R(ZSTAGE_) = 0x16u;
    R(ZDRAWN) = 0u;
    R(zbank_data_2_undo) = 0x0Eu;
    mm3_bankswitch(m);
    draw_screen(m, 0u);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x8695u + (unsigned)i); }
    for (i = 5; i >= 0; --i) { R(zchr_bank_data + (unsigned)i) = RD(0x86C1u + (unsigned)i); }
    mm3_chr_bankswitch_update(m);
    for (i = 0x27; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0x86F1u + (unsigned)i); }
    mm3_objects_clear(m);
    mm3_thread_wait(m);
    mm3_fade_in(m);
    for (i = 0x13; i >= 0; --i) { R(0x0228u + (unsigned)i) = RD(0x8719u + (unsigned)i); }
    R(0x0300u) = 0x80u;
    R(0x0580u) = 0x80u;
    R(0x05E0u) = 0u;
    R(0x05A0u) = 0u;
    R(0x0380u) = 0u;
    R(0x03E0u) = 0u;
    R(0x0360u) = 0x60u;
    R(0x03C0u) = 0x24u;
    R(0x05C0u) = 0x7Bu;
    R(ZFRAME95_) = 0u;
    R(0x10u) = 0x20u;
    do {                                              /* the castle flashes */
        if ((R(ZFRAME95_) & 7u) == 0u) {
            R(0x0610u) = R(0x10u);
            ++R(zpalette_update_flag);
            R(0x10u) ^= 0x2Fu;
        }
        mm3_thread_wait(m);
    } while (++R(ZFRAME95_) < 0x30u);
    map_done(m);
    R(zscreen_pause_flag) = 0u;
    for (i = 0x3C; i != 0; --i) { map_frame(m); }
    map_next(m);
    for (i = 0x3C; i != 0; --i) { map_frame(m); }
    R(ZSTAGE_) = (uint8_t)(R(ZWILY) + 0x0Cu);
    R(zbank_data_2_undo) = R(ZSTAGE_);
    mm3_bankswitch(m);
}

/* ---- the castle (L0B_8006) ----------------------------------------------------------- */

static void jet_move(Mm3Machine *m)                 /* L0B_861B: x by the speed, the speed swings */
{
    unsigned s;
    uint8_t y;
    s = (unsigned)R(0x0340u) + R(0x0400u);
    R(0x0340u) = (uint8_t)s;
    R(0x0360u) = (uint8_t)(R(0x0360u) + R(0x0420u) + (s >> 8));
    y = (uint8_t)(R(0x0520u) & 3u);
    s = (unsigned)R(0x0400u) + RD(0x872Du + y);
    R(0x0400u) = (uint8_t)s;
    R(0x0420u) = (uint8_t)(R(0x0420u) + RD(0x8731u + y) + (s >> 8));
    if (--R(0x0500u) != 0u) { return; }
    ++R(0x0520u);
    R(0x0500u) = 0x10u;
}

static void jet_rise(Mm3Machine *m)                 /* L0B_8603: up a line; below $60, along */
{
    unsigned s = (unsigned)R(0x03C0u) - 1u;
    R(0x03C0u) = (uint8_t)s;
    R(0x03E0u) = (uint8_t)(R(0x03E0u) - ((s >> 8) & 1u));
    if (R(0x03C0u) >= 0x60u) { return; }
    jet_move(m);
}

static void palette_cycle(Mm3Machine *m, uint16_t table, int flip)
{
    uint8_t y = (uint8_t)(R(0x0104u) * 3u), x;
    for (x = 5u; x < 8u; ++x) { R(acurrent_background_palette + x) = RD(table + y++); }
    if (flip) { R(0x0104u) ^= 1u; return; }
    R(zpalette_update_flag) = 8u;
    if (++R(0x0104u) == 6u) { R(0x0104u) = 0u; }
}

static void scene_castle(Mm3Machine *m)
{
    int i;
    uint8_t y;
    R(zscreen_pause_flag) = 0u;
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
    R(0xB8u) = 0u;
    R(ZSTAGE_) = 0x16u;
    draw_screen(m, 2u);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x8655u + (unsigned)i); }
    for (i = 5; i >= 0; --i) { R(zchr_bank_data + (unsigned)i) = RD(0x86B5u + (unsigned)i); }
    mm3_chr_bankswitch_update(m);
    for (y = 1u; y != 0xFFu; --y) {                   /* Mega Man and his light */
        R(0x0300u + y) = 0x80u;
        R(0x0580u + y) = 0x90u;
        R(0x05C0u + y) = RD(0x86E3u + y);
        R(0x0360u + y) = RD(0x86E5u + y);
        R(0x03C0u + y) = RD(0x86E7u + y);
        R(0x0380u + y) = 0u;
        R(0x05E0u + y) = 0u;
        R(0x05A0u + y) = 0u;
        R(0x03E0u + y) = 0u;
        R(0x0500u) = 0u;
        R(0x0520u) = 0u;
        R(0x0540u) = 0u;
        R(0x0560u) = 0u;
        R(0x0440u + y) = 0xC0u;
        R(0x0460u + y) = 0xFFu;
    }
    for (i = 7; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0x86E9u + (unsigned)i); }
    R(zirq_index_undo) = 0x11u;
    R(zscanline_undo) = 0xC0u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    R(0x0500u) = 8u;
    R(0x0104u) = 0u;
    R(ZFRAME95_) = 0u;
    R(0xF9u) = 0u;
    for (;;) {                                        /* @80CB: he lands, walks in; the text */
        if (R(0x05C0u) == 4u) {
            if (R(0x05C0u) != 1u) {
                unsigned s = (unsigned)R(0x0340u) - 0x80u;
                R(0x0340u) = (uint8_t)s;
                R(0x0360u) = (uint8_t)(R(0x0360u) - 1u - ((s >> 8) & 1u));
                if (R(0x0360u) < 0x98u) { mm3_set_anim(m, 0u, 1u); }
            }
        } else if (R(0x05C0u) != 1u) {
            mm3_object_move_y(m, 0u);
            if (0xA4u < R(0x03C0u)) {
                R(0x03C0u) = 0xA4u;
                if (R(0x05A0u) == 4u) {
                    mm3_set_anim(m, 0u, 4u);
                    R(0x05E0u) = 0u;
                }
            } else {
                R(0x05E0u) = 0u;
            }
        }
        if (R(0xB8u) == 0u) { R(0x05E1u) = 0u; }
        if ((R(ZFRAME95_) & 3u) == 0u) { palette_cycle(m, 0x86C7u, 0); }
        R(ZOAM) = 8u;
        frame_keep(m);
        if (R(0x05C0u) != 1u) { continue; }
        if (R(0x0520u) == 0u) {
            if ((R(ZFRAME95_) & 3u) != 0u) { continue; }
            R(zbank_data_2_undo) = 0x0Eu;
            mm3_bankswitch(m);
            if (R(0xB8u) == 0u) { text_start(m, R(0x0500u)); continue; }
            text_next(m);
            if (R(0xB8u) != 0xFFu) { continue; }
            ++R(0x0500u);
            R(0xB8u) = 0u;
            R(0x0520u) = 0xB5u;
        }
        if (--R(0x0520u) != 0u) { continue; }
        if (R(0x0500u) == 0x0Au) { break; }
        R(zbank_data_2_undo) = 0x0Eu;
        mm3_bankswitch(m);
        R(zscreen_pause_flag) = 0u;
        text_clear(m);
        mm3_thread_wait(m);
    }
    R(zscreen_pause_flag) = 0u;                       /* @81B0: the castle */
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_objects_clear(m);
    mm3_thread_wait(m);
    R(ZDRAWN) = 0u;
    R(zirq_index_undo) = 0u;
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    draw_screen(m, 8u);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x8675u + (unsigned)i); }
    for (i = 5; i >= 0; --i) { R(zchr_bank_data + (unsigned)i) = RD(0x86BBu + (unsigned)i); }
    mm3_chr_bankswitch_update(m);
    R(0x0300u) = 0x80u;
    R(0x0580u) = 0x90u;
    R(0x05C0u) = 0x5Fu;
    R(0x0360u) = 0x80u;
    R(0x03C0u) = 0xE8u;
    R(0x0380u) = 0u;
    R(0x05E0u) = 0u;
    R(0x05A0u) = 0u;
    R(0x03E0u) = 0u;
    R(0x0104u) = 0u;
    R(0x0520u) = 0u;
    R(0x0400u) = 0u;
    R(0x0500u) = 0x10u;
    R(0x0420u) = 4u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    while (R(0x03E0u) == 0u) {                        /* @823D: the Jet rises to the castle */
        jet_rise(m);
        if ((R(ZFRAME95_) & 0x0Fu) == 0u) { palette_cycle(m, 0x86D9u, 1); }
        if ((R(ZFRAME95_) & 7u) == 0u) {
            uint8_t a = R(0x0105u)++;
            R(0x060Du) = RD(0x86DFu + (a & 3u));
        }
        if ((R(ZFRAME95_) & 0x0Fu) == 0u) { (void)mm3_sfx_queue(m, 0x28u, 8u); }
        ++R(zpalette_update_flag);
        frame_4(m);
    }
    R(zscreen_pause_flag) = 0u;                       /* @8291: over the castle */
    mm3_fade_out(m);
    R(0x03E0u) = 0u;
    R(0x0380u) = 0u;
    R(0x0520u) = 0u;
    R(0x0540u) = 0u;
    R(0x0560u) = 0u;
    R(0x0440u) = 0u;
    R(0x0460u) = 0u;
    R(0x0400u) = 0u;
    R(0x0420u) = 4u;
    R(0x0500u) = 0x10u;
    R(0x03C0u) = 0xE8u;
    R(0x0360u) = 0x80u;
    R(0x0300u) = 0x80u;
    R(0x0580u) = 0x98u;
    for (i = 0x0F; i >= 0; --i) {
        R(0x0620u + (unsigned)i) = 0x0Fu;
        R(0x0610u + (unsigned)i) = R(0x0630u + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
    while (R(0x0380u) == 0u) {                        /* @82E2 */
        uint8_t x;
        if ((R(0x0300u) & 0x0Fu) != 0u) {             /* @83A8: away */
            if (R(0x0521u) != 0u) {
                unsigned s;
                --R(0x0521u);
                s = (unsigned)R(0x0440u) + 0x10u;
                R(0x0440u) = (uint8_t)s;
                R(0x0460u) = (uint8_t)(R(0x0460u) + (s >> 8));
                if (R(0x0460u) == 4u) { R(0x0440u) = 0u; }
            } else if (R(0x0520u) == 1u) {
                unsigned s = (unsigned)R(0x0360u) - 4u;
                R(0x0360u) = (uint8_t)s;
                R(0x0380u) = (uint8_t)(R(0x0380u) - ((s >> 8) & 1u));
            } else {
                jet_move(m);
            }
        } else if (R(0x03C0u) != 0x60u) {
            --R(0x03C0u);
            jet_move(m);
        } else {
            if (0x5Eu < R(0x05C0u)) {                 /* Mega Man leaves the Jet */
                mm3_set_anim(m, 0u, 0x5Du);
                R(0x0301u) = R(0x0300u);
                R(0x0581u) = R(0x0580u);
                R(0x0381u) = R(0x0380u);
                R(0x03E1u) = R(0x03E0u);
                R(0x0361u) = R(0x0360u);
                R(0x03C1u) = R(0x03C0u);
                mm3_set_anim(m, 1u, 0x5Cu);
                R(0x0501u) = 0x5Cu;
                R(0x0521u) = 0xB4u;
            }
            if (R(0x0501u) >= 0x21u || R(0x0501u) >= 0x11u) {
                if (R(0x0501u) < 0x21u) { --R(0x03C1u); }
                R(ZFRAME95_) = 0u;
                --R(0x0501u);
            } else if (R(0x0521u) != 0u) {
                if (--R(0x0521u) == 0x78u) { mm3_set_anim(m, 0u, 0x5Eu); }
            } else {
                R(ZFRAME95_) = 0u;
                ++R(0x03C1u);
                if (--R(0x0501u) == 0u) {
                    R(0x0301u) = 0u;
                    mm3_set_anim(m, 0u, 0x5Fu);
                    ++R(0x0300u);
                    R(0x0521u) = 0xF0u;
                    R(0x0500u) = 0x10u;
                    R(0x0400u) = 0u;
                    R(0x0520u) = 0u;
                    R(0x0420u) = 4u;
                }
            }
        }
        R(0x0540u) = (uint8_t)(R(0x0540u) + R(0x0460u));   /* @83EA: the castle's sprites, scrolled */
        for (x = 0u; x != 0x28u; x = (uint8_t)(x + 4u)) {
            R(0x0200u + x) = RD(0x8735u + x);
            R(0x0201u + x) = RD(0x8736u + x);
            R(0x0202u + x) = RD(0x8737u + x);
            R(0x0203u + x) = (uint8_t)(RD(0x8738u + x) + R(0x0540u));
        }
        if (R(ZFRAME95_) & 1u) { x = 4u; }
        R(ZOAM) = x;
        if ((R(0x0560u) & 0x0Fu) == 0u) { (void)mm3_sfx_queue(m, 0x28u, x); }
        frame_keep(m);
        ++R(0x0560u);
    }
    scene_map(m);
}

/* @CBCE: $74 set -- the castle (past Break Man), the map (between Wily's
 * stages), or the ending.  Returns -1 where the lift stops. */
int mm3_scene(Mm3Machine *m, uint8_t a)
{
    R(0x5Au) = 0u;
    R(0x74u) = 0u;
    R(0xB1u) = 0u;
    R(0xB2u) = 0u;
    R(0xB3u) = 0u;
    R(0xF9u) = 0u;
    R(zirq_index_undo) = 0u;
    R(zbank_data_1_undo) = 0x0Bu;
    R(zbank_data_2_undo) = 0x0Eu;
    mm3_bankswitch(m);
    if ((a & 0x7Fu) == 0u) { scene_castle(m); return 0; }
    if (R(ZWILY) != 6u) { scene_map(m); return 0; }
    R(zbank_data_1_undo) = 0x0Cu;                     /* the ending: bank $0C $8000 */
    R(zbank_data_2_undo) = 0x0Eu;
    mm3_bankswitch(m);
    R(zirq_index_undo) = 0x11u;
    return mm3_ending(m);
}
