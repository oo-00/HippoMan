/* mm5_ending.c -- Mega Man 5's ending and credits (docs/MM456_PORT_PLAN.md,
 * Q6): bank $0E $A000-$A4D9 (its text in bank $0F, tables of bank $17),
 * transcribed.  The main thread comes here with $30 = $23 ($178012). */
#include "core/mm5_ending.h"

#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]
#define O(arr, x) R((arr) + (x))

static uint8_t g_y;

/* $1FF36F: OAM from $44 cleared, the objects drawn from there ($95 up),
 * the banks kept, a frame. */
static void frame44(Mm5Machine *m)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    ++R(0x95);
    mm5_lag_count(m);
    R(0x9F) = 0x44u;
    mm5_clear_oam(m, 0x44u);
    g_y = mm5_draw_objects(m, g_y);
    R(0x95) = 0u;
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
    mm5_wait(m, 1u);
}

/* $0EA3A6: the stars (sprites $00-$40) drift left, the first eight twice as fast. */
static void stars(Mm5Machine *m)
{
    unsigned x;
    for (x = 0u; x != 0x44u; x += 4u) {
        --R(0x0203u + x);
        if (x < 0x20u) { --R(0x0203u + x); }
    }
}

/* $0EA3BD: a frames of the stars. */
static void star_frames(Mm5Machine *m, uint8_t a)
{
    R(0x0F) = a;
    do { stars(m); frame44(m); } while (--R(0x0F) != 0u);
}

/* $0EA3CA: a frames of the stars, Mega Man's animation held. */
static void held_frames(Mm5Machine *m, uint8_t a)
{
    R(0x0F) = a;
    do {
        O(MM5_O_TIMER, 0u) = 0u;
        stars(m);
        frame44(m);
    } while (--R(0x0F) != 0u);
}

/* $0EA47C: a frames of the objects ($FF363). */
static void obj_frames(Mm5Machine *m, uint8_t a)
{
    R(0x0F) = a;
    do { g_y = mm5_objects_frame(m, g_y); } while (--R(0x0F) != 0u);
}

/* $0EA486: the CHR ($EA/$EB) and 32 colours from $A4DA + y. */
static void colours(Mm5Machine *m, uint8_t y)
{
    uint8_t x;
    R(0xEA) = RD(0xA4DAu + y);
    R(0xEB) = RD(0xA4DBu + y);
    for (x = 0u; x != 0x20u; ++x, ++y) { R(0x0620u + x) = RD(0xA4DCu + y); }
}

/* $0EA4A3: slots x down to 0 from the table ($A51E-$A533 from y down). */
static void actors(Mm5Machine *m, uint8_t x, uint8_t y)
{
    for (;;) {
        O(MM5_O_TYPE, x) = RD(0xA51Eu + y);
        mm5_anim_set(m, x, RD(0xA525u + y));
        O(MM5_O_XLO, x) = RD(0xA52Cu + y);
        O(MM5_O_YLO, x) = RD(0xA533u + y);
        O(MM5_O_FLAGS, x) = O(MM5_O_YHI, x) = O(MM5_O_XHI, x) = O(MM5_O_FLASH, x) = 0u;
        O(MM5_O_VARA, x) = O(MM5_O_VARB, x) = O(MM5_O_VARC, x) = O(MM5_O_VARD, x) = 0u;
        --y;
        if (x-- == 0u) { return; }
    }
}

/* $0EA432: Mega Man flying up ($A53A/$A552 legs, $38) as the view rises
 * ($FA to $A0, a rumble every 4); off the top: done. */
static void fly_up(Mm5Machine *m)
{
    for (;;) {
        if (O(MM5_O_VARA, 0u) == 0u) {
            uint8_t y = O(MM5_O_VARB, 0u)++;
            O(MM5_O_VARA, 0u) = RD(0xA552u + y);
            mm5_speed_dir(m, 0u, RD(0xA53Au + y), 0x38u);
        }
        mm5_move_dir_x(m, 0u);
        mm5_move_dir_y(m, 0u);
        if (O(MM5_O_YHI, 0u) != 0u) { return; }
        --O(MM5_O_VARA, 0u);
        if (R(0xFA) != 0xA0u && (R(0x9D) & 3u) == 0u) {
            if ((--R(0xFA) & 3u) == 0u) { mm5_sfx(m, 0x2Bu, 0u); }
        }
        g_y = mm5_objects_frame(m, g_y);
    }
}

/* $0EA3DC: slot 1 falling (a quarter a frame) off the bottom. */
static void fall_off(Mm5Machine *m)
{
    do {
        unsigned v = (unsigned)R(0x0361) + 0x40u;
        R(0x0361) = (uint8_t)v;
        R(0x0379) = (uint8_t)(R(0x0379) + (v >> 8));
        if (R(0x0379) == 0xF0u) { R(0x0301) = 0u; }
        g_y = mm5_objects_frame(m, g_y);
    } while (R(0x0301) != 0u);
}

/* $0EA3FF: the colours down $10 every 16 frames to $50. */
static void fade_down(Mm5Machine *m)
{
    R(0x9D) = 0u;
    R(0x10) = 0u;
    do {
        if ((R(0x9D) & 0x0Fu) == 0u) {
            int y;
            for (y = 0x1F; y >= 0; --y) {
                uint8_t a = R(0x0620u + (unsigned)y);
                R(0x0600u + (unsigned)y) = a < R(0x10) ? 0x0Fu : (uint8_t)(a - R(0x10));
            }
            R(0x18) = 0xFFu;
            R(0x10) = (uint8_t)(R(0x10) + 0x10u);
        }
        ++R(0x9D);
        mm5_wait(m, 1u);
    } while (R(0x10) != 0x50u);
}

/* $0EA254: text y (bank $0F: $8000/$8028) typed a letter every 5 frames
 * (address, then letters; 0: a new line; $FF: the end). */
static void text(Mm5Machine *m, uint8_t y)
{
    uint16_t p;
    R(0xF5) = 0x0Fu;
    mm5_bankswitch(m);
    R(0x08) = RD(0x8000u + y);
    R(0x09) = RD(0x8028u + y);
    p = (uint16_t)(R(0x08) | (R(0x09) << 8));
    y = 0u;
    for (;;) {
        uint8_t a;
        R(0x0780) = RD((uint16_t)(p + y));
        ++y;
        R(0x0781) = RD((uint16_t)(p + y));
        ++y;
        R(0x0782) = 0u;
        for (;;) {
            R(0x0783) = RD((uint16_t)(p + y));
            ++y;
            R(0x0784) = 0xFFu;
            R(0x19) = 0xFFu;
            R(0x0A) = y;
            held_frames(m, 5u);
            ++R(0x0781);
            y = R(0x0A);
            a = RD((uint16_t)(p + y));
            if (a == 0u) { break; }
            if (a == 0xFFu) {
                R(0xF5) = 0x17u;
                mm5_bankswitch(m);
                return;
            }
        }
        ++y;
    }
}

/* $0EA2A3: the masters one by one ($6C 0-7): Mega Man's pose, the weapon's
 * colours flashing, its name; then the eight lines more ($6C 8-$0F). */
static void masters(Mm5Machine *m)
{
    for (;;) {
        uint8_t y, x;
        int i;
        actors(m, 0u, 5u);
        do { star_frames(m, 1u); } while (O(MM5_O_FRAME, 0u) != 6u);
        R(0x9D) = 0u;
        mm5_anim_set(m, 0u, RD(0x8DB3u + R(0x6C)));
        for (i = 2; i >= 0; --i) {
            R(0x0611u + (unsigned)i) = R(0x0615u + (unsigned)i) = R(0x0619u + (unsigned)i) = R(0x061Du + (unsigned)i) = 0x36u;
        }
        R(0x18) = 0xFFu;
        do {
            O(MM5_O_TIMER, 0u) = 0u;
            star_frames(m, 1u);
            y = (uint8_t)((R(0x9D) >> 1) & 7u);
            O(MM5_O_FLAGS, 0u) = (uint8_t)((O(MM5_O_FLAGS, 0u) & 0xFBu) | RD(0x8DC3u + y));
        } while (y != 7u);
        y = (uint8_t)(R(0x6C) << 3);
        for (x = 0u; x != 8u; ++x, ++y) {
            R(0x0610u + x) = RD(0x8C42u + x);
            R(0x0618u + x) = R(0x0638u + x) = RD(0x8C4Au + y);
        }
        R(0x18) = 0xFFu;
        do { star_frames(m, 1u); } while (O(MM5_O_FRAME, 0u) != RD(0x8DBBu + R(0x6C)));
        if (O(MM5_O_ANIM, 0u) == 0x20u) {
            mm5_spawn_at(m, 0u, 1u, 0x21u);
            R(0x0301) = 0x6Du;
            R(0x0379) = 0x48u;
            do {
                O(MM5_O_TIMER, 0u) = 0u;
                star_frames(m, 1u);
            } while (R(0x0301) != 0u);
        }
        held_frames(m, 0x3Cu);
        text(m, R(0x6C));
        held_frames(m, 0xB4u);
        for (i = 0x41; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0xA604u + (unsigned)i); }
        R(0x19) = 0xFFu;
        O(MM5_O_TYPE, 0u) = 0u;
        star_frames(m, 1u);
        for (i = 0x0F; i >= 0; --i) { R(0x0610u + (unsigned)i) = RD(0xA50Eu + (unsigned)i); }
        R(0x18) = 0xFFu;
        if (++R(0x6C) == 8u) { break; }
    }
    do {                                               /* $0EA383 */
        int i;
        text(m, R(0x6C));
        held_frames(m, 0xB4u);
        for (i = 0x64; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0xA646u + (unsigned)i); }
        R(0x19) = 0xFFu;
        star_frames(m, 1u);
    } while (++R(0x6C) != 0x10u);
}

/* $0EA1AA: the credits rolling up ($FA a pixel every other frame, the
 * other table at $F0); every 8 lines a row cleared ($A6D4) and the
 * next credit's line (bank $0F) in it, at $A6AB's heights; done at the
 * 24th line with $FA = $D0 on table 0. */
static void credits(Mm5Machine *m)
{
    for (;;) {
        if (!(R(0x9D) & 1u)) {
            if (++R(0xFA) == 0xF0u) {
                R(0xFA) = 0u;
                R(0xFD) = (uint8_t)(R(0xFD) ^ 2u);
            }
            if ((R(0xFA) & 7u) == 0u) {
                int i;
                uint8_t y;
                for (i = 0x23; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0xA6D4u + (unsigned)i); }
                R(0x03) = (uint8_t)(R(0xFA) >> 3);
                if (R(0x03) == RD(0xA6ABu + R(0x25))) {
                    uint16_t p;
                    uint8_t x;
                    R(0xF5) = 0x0Fu;
                    mm5_bankswitch(m);
                    y = R(0x6C);
                    R(0x00) = RD(0x8000u + y);
                    R(0x01) = RD(0x8028u + y);
                    p = (uint16_t)(R(0x00) | (R(0x01) << 8));
                    x = RD(p);
                    R(0x02) = RD((uint16_t)(p + 1u));
                    y = 2u;
                    do {
                        uint8_t a = RD((uint16_t)(p + y));
                        if (a != 0x20u) { R(0x0783u + x) = a; }
                        ++y;
                        ++x;
                    } while ((int8_t)--R(0x02) >= 0);
                    R(0xF5) = 0x17u;
                    mm5_bankswitch(m);
                    ++R(0x25);
                    ++R(0x6C);
                }
                y = R(0x03);
                R(0x0780) = RD(0xA6F8u + y);
                R(0x0781) = RD(0xA718u + y);
                if (R(0xFD) == 0u) { R(0x0780) = (uint8_t)(R(0x0780) ^ 8u); }
                R(0x19) = 0xFFu;
            }
        }
        stars(m);                                      /* $0EA23A */
        frame44(m);
        if (R(0x25) == 0x18u && R(0xFD) == 0u && R(0xFA) == 0xD0u) { return; }
    }
}

/* $0EA152: Mega Man walking left to $58, THE END appearing letter by
 * letter at the X's of $A738. */
static void the_end(Mm5Machine *m)
{
    R(0x0780) = 0x29u;
    R(0x0781) = 0x40u;
    R(0x0782) = 0u;
    R(0x0783) = 0u;
    R(0x0784) = 0xFFu;
    R(0x08) = 5u;
    do {
        uint8_t y;
        O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) & 0xDFu);   /* $FE904 */
        mm5_move_left(m, 0u);
        y = R(0x08);
        if (!(y & 0x80u) && RD(0xA738u + y) == O(MM5_O_XLO, 0u)) {
            R(0x0781) = RD(0xA73Eu + y);
            R(0x0783) = RD(0xA744u + y);
            ++R(0x19);
            --R(0x08);
        }
        star_frames(m, 1u);
    } while (O(MM5_O_XLO, 0u) != 0x58u);
    mm5_anim_set(m, 0u, 0x9Cu);
    O(MM5_O_FLAGS, 0u) = (uint8_t)(O(MM5_O_FLAGS, 0u) | 0x20u);
}

void mm5_ending(Mm5Machine *m, uint8_t x)
{
    int i;
    R(0xF6) = 0x0Eu;                                  /* $178012: bank $0E at $A000, then JMP $A000 */
    mm5_bankswitch(m);
    g_y = 0u;
    mm5_music(m, 0xF0u, x);
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_clear_slots(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    R(0x26) = R(0x27) = 0x10u;
    R(0x23) = 2u;
    R(0xF9) = 0u;
    R(0x10) = 0u;
    (void)mm5_draw_screen(m);
    R(0x23) = 3u;
    R(0x10) = 8u;
    (void)mm5_draw_screen(m);
    colours(m, 0u);
    actors(m, 4u, 4u);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    R(0x78) = R(0x79) = 0u;
    R(0x7A) = 0x22u;
    R(0x7B) = 0u;
    R(0x9B) = 0x7Fu;
    R(0x99) = 5u;
    R(0xFD) = 2u;
    R(0xFA) = 0xEFu;
    fly_up(m);
    fall_off(m);
    obj_frames(m, 0x3Cu);
    fade_down(m);
    mm5_wait(m, 0x78u);
    mm5_clear_oam(m, 0u);
    mm5_reset_vars(m);
    mm5_clear_slots(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    R(0x26) = 0x10u;
    R(0x27) = 0x0Fu;
    R(0x23) = 5u;
    R(0xF9) = 0u;
    R(0x10) = 0u;
    (void)mm5_draw_screen(m);
    for (i = 8; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0xA56Au + (unsigned)i); }
    mm5_update_now(m);
    for (i = 0x43; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0xA57Cu + (unsigned)i); }
    R(0xED) = 0x49u;
    colours(m, 0x22u);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_music(m, 0x0Cu, 0x20u);
    mm5_fade_in(m);
    R(0x05F1) = 0x96u;
    R(0x05F9) = 0u;
    R(0x05F5) = 0u;
    star_frames(m, 0xB4u);
    for (i = 8; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0xA573u + (unsigned)i); }
    R(0x19) = 0xFFu;
    R(0x6C) = 0u;
    masters(m);
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    mm5_fill_nt(m, 0x20u, 0u, 0u);
    mm5_fill_nt(m, 0x28u, 0u, 0u);
    for (i = 0x43; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0xA5C0u + (unsigned)i); }
    R(0x25) = 0u;
    R(0x05F1) = 0u;
    for (i = 0x0F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0xA6C4u + (unsigned)i); }
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    credits(m);
    actors(m, 0u, 6u);
    O(MM5_O_XSFRAC, 0u) = 0u;
    O(MM5_O_XSPEED, 0u) = 1u;
    the_end(m);
    for (;;) {
        star_frames(m, 1u);
        if (m->faults) { return; }
        if (m->mega) {                                 /* (the Mega Game: THE END, Start: back) */
            (void)mm5_joy(m);
            if (R(0x14) & 0x10u) { m->mega_result = MM5_MEGA_ENDING; return; }
        }
    }
}
