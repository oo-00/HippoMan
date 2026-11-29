/* mm5_intro.c -- Mega Man 5's opening story (bank $0C $A000-$A59B),
 * transcribed.  See mm5_intro.h.
 *
 * Every frame of it is $A1D4: the pads read, the objects drawn ($FF363).
 * The Y register the draw leaves is what the next gravity step ($FE7B7)
 * takes for its hitbox, so it is carried here as the ROM carries it. */
#include "core/mm5_intro.h"

#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

typedef struct {
    Mm5Machine *m;
    uint8_t     y;                    /* the Y register */
} Story;

/* $A1D4: a frame; nonzero when Start is held (the story cut short). */
static int step(Story *s)
{
    Mm5Machine *m = s->m;
    R(0x9D) = 1u;
    s->y = mm5_joy(m);
    s->y = mm5_objects_frame(m, s->y);
    return (R(0x16) & 0x10u) != 0u;
}

/* $A50A: X frames, or until Start. */
static int frames(Story *s, uint8_t x)
{
    Mm5Machine *m = s->m;
    R(0x0F) = x;
    do {
        if (step(s)) { return 1; }
    } while (--R(0x0F) != 0u);
    return 0;
}

/* $A516: X frames of Mega Man's animation run on: at frame $0C, the next
 * animation ($1D wraps to $1A) and a sound. */
static int frames_anim(Story *s, uint8_t x)
{
    Mm5Machine *m = s->m;
    R(0x0F) = x;
    do {
        if (step(s)) { return 1; }
        if (R(0x0540) == 0x0Cu) {
            uint8_t a = (uint8_t)(R(0x0558) + 1u);
            R(0x0558) = a;
            if (a == 0x1Du) { a = 0x1Au; }
            mm5_anim_set(m, 0u, a);
            mm5_sfx(m, 0x2Bu, 0u);
        }
    } while (--R(0x0F) != 0u);
    return 0;
}

/* $A3A8: X objects from the table at Y ($A4A7..): type, animation, place,
 * $0480; $0498 = the row; then a frame drawn. */
static void objects_place(Story *s, uint8_t x, uint8_t y)
{
    Mm5Machine *m = s->m;
    static const uint16_t k_zero[] = { 0x0348, 0x0318, 0x0390, 0x0360, 0x0468, 0x04B0, 0x04C8, 0x04E0,
                                        0x04F8, 0x0510 };
    R(0x00) = x;
    x = 0u;
    do {
        unsigned i;
        R(0x0300u + x) = RD(0xA4A7u + y);
        mm5_anim_set(m, x, RD(0xA4B9u + y));
        R(0x0330u + x) = RD(0xA4CBu + y);
        R(0x0378u + x) = RD(0xA4DDu + y);
        R(0x0480u + x) = RD(0xA4EFu + y);
        R(0x0498u + x) = y;
        for (i = 0u; i < sizeof k_zero / sizeof k_zero[0]; ++i) { R(k_zero[i] + x) = 0u; }
        ++x;
        ++y;
    } while (--R(0x00) != 0u);
    R(0x9D) = 1u;
    s->y = mm5_objects_frame(m, s->y);
}

/* $A373: scene A's CHR banks and colours ($A3FB: 18 bytes a scene), the
 * sprites' colours from $A467. */
static void scene_palette(Story *s, uint8_t a)
{
    Mm5Machine *m = s->m;
    uint8_t y, x;
    unsigned v;
    R(0x00) = (uint8_t)(a << 1);
    v = (unsigned)(uint8_t)(a << 1) << 3;             /* ASL x3: the last one's carry into the ADC */
    y = (uint8_t)((v & 0xFFu) + R(0x00) + ((v >> 8) & 1u));
    R(0xEA) = RD(0xA3FBu + y);
    R(0xEB) = RD(0xA3FCu + y);
    for (x = 0u; x != 0x10u; ++x, ++y) {
        R(0x0620u + x) = RD(0xA3FDu + y);
        R(0x0630u + x) = RD(0xA467u + x);
    }
}

/* $A364: scene A's screen ($27 = $0B, into table $2800), its colours. */
static void scene_screen(Story *s, uint8_t a)
{
    Mm5Machine *m = s->m;
    R(0x23) = a;
    R(0x27) = 0x0Bu;
    R(0x10) = 8u;
    (void)mm5_draw_screen(m);
    scene_palette(s, R(0x23));
}

/* $A39B: the sprites' colours from $A467,y down. */
static void sprite_colours(Story *s, uint8_t y)
{
    Mm5Machine *m = s->m;
    int x;
    for (x = 0x0F; x >= 0; --x, --y) { R(0x0630u + (unsigned)x) = RD(0xA467u + y); }
}

/* $A53F: text screen A (its queue from $A5A3 by $A5A0) on a black table. */
static void text_screen(Story *s, uint8_t a)
{
    Mm5Machine *m = s->m;
    uint8_t x, y;
    int k;
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_clear_slots(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    R(0xFD) = 2u;
    for (k = 3; k >= 0; --k) {
        uint8_t c = RD(0xA59Cu + (unsigned)k);
        R(0x0620u + (unsigned)k) = c;
        R(0x0624u + (unsigned)k) = c;
        R(0x0628u + (unsigned)k) = c;
        R(0x062Cu + (unsigned)k) = c;
    }
    R(0xEA) = 0xC2u;
    R(0xEB) = 0xC0u;
    mm5_fill_nt(m, 0x28u, 0u, 0u);
    y = RD(0xA5A0u + a);
    x = 0u;
    R(0x0300) = 0u;
    for (;;) {
        uint8_t c = RD(0xA5A3u + y);
        R(0x0780u + x) = c;
        if (c == 0xFFu) { break; }
        ++x;
        ++y;
    }
    mm5_update_now(m);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
}

/* $A2F7: scene 2 (the lab), one object. */
static void lab_scene(Story *s)
{
    Mm5Machine *m = s->m;
    mm5_fade_out(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    scene_screen(s, 2u);
    objects_place(s, 1u, 0u);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
}

/* $A315: objects 0-8 flying apart (each turns every 16 frames, $A501),
 * until all are gone or Start. */
static int burst(Story *s)
{
    Mm5Machine *m = s->m;
    for (;;) {
        int x;
        for (x = 8; x >= 0; --x) {
            uint8_t xs = (uint8_t)x;
            if (R(0x0468u + xs) == 0u) {
                R(0x0468u + xs) = 0x10u;
                mm5_speed_dir(m, xs, R(0x0480u + xs), 0x28u);
                R(0x0480u + xs) = (uint8_t)((R(0x0480u + xs) + RD(0xA501u + xs)) & 0x0Fu);
            }
            --R(0x0468u + xs);
            mm5_move_dir_x(m, xs);
            mm5_move_dir_y(m, xs);
        }
        if (step(s)) { return 1; }
        if ((R(0x0300) | R(0x0301) | R(0x0302) | R(0x0303) | R(0x0304) | R(0x0305) | R(0x0306) |
             R(0x0307) | R(0x0308)) == 0u) {
            return 0;
        }
    }
}

/* $A1E3: object 1 flying to and fro ($0421 turned every $33 frames, a
 * pause of $19), three times. */
static int fly(Story *s)
{
    Mm5Machine *m = s->m;
    for (;;) {
        int move = 1;
        if (R(0x0499) != 0u) {
            --R(0x0499);
            move = R(0x0499) == 0u;
        }
        if (move) {
            mm5_move_dir_x(m, 1u);
            mm5_move_dir_y(m, 1u);
            if (--R(0x0469) == 0u) {
                R(0x0469) = 0x33u;
                R(0x0421) = (uint8_t)(R(0x0421) ^ 3u);
                R(0x0499) = 0x19u;
                --R(0x0481);
            }
        }
        if (step(s)) { return 1; }
        if (R(0x0481) == 0u) { return 0; }
    }
}

/* $A21A: object 2 falls to the floor ($93, the tiles), then object 1 rises
 * and another walks in. */
static int fall_scene(Story *s)
{
    Mm5Machine *m = s->m;
    do {
        (void)mm5_fall(m, 2u, &s->y);
        mm5_move_right(m, 2u);
        if (R(0x037A) > 0x93u) {
            R(0x037A) = 0x93u;
            R(0x0332) = 0x64u;
        }
        if (R(0x0332) >= 0x50u) { R(0x0378) = 0xC0u; }
        if (step(s)) { return 1; }
    } while (R(0x037A) != 0x93u);
    R(0x0332) = 0x64u;
    R(0x052A) = (uint8_t)(R(0x052A) & 0xDFu);
    R(0x0330) = 0x60u;
    R(0x0378) = 0x3Fu;
    mm5_anim_set(m, 2u, 0xA4u);
    (void)frames(s, 0x1Eu);
    R(0x0302) = 0u;
    R(0x03D9) = 0u;
    R(0x03F1) = 4u;
    mm5_anim_set(m, 1u, 0x17u);
    R(0x0301) = 0x1Eu;
    do {
        mm5_move_up_alt(m, 1u);
        if (step(s)) { return 1; }
    } while (R(0x0379) >= 0x50u);
    R(0x0301) = 1u;
    mm5_anim_set(m, 1u, 0u);
    (void)frames(s, 0x0Fu);
    R(0x0330) = 0x30u;
    R(0x0331) = 0x30u;
    R(0x0378) = 0x8Fu;
    mm5_anim_set(m, 1u, 4u);
    R(0x0379) = 0x93u;
    R(0x03A9) = 0x4Cu;
    R(0x03C1) = 1u;
    R(0x0529) = (uint8_t)(R(0x0529) | 0x20u);
    do {
        mm5_move_right(m, 1u);
        if (step(s)) { return 1; }
        if (R(0x0331) >= 0x50u) { R(0x0378) = 0xC0u; }
    } while (R(0x0331) < 0x64u);
    mm5_anim_set(m, 1u, 1u);
    return 0;
}

/* The story's end, cut short ($A1C6) or not. */
static void cut(Story *s)
{
    Mm5Machine *m = s->m;
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_clear_slots(m);
    R(0x27) = 0x0Fu;
}

void mm5_intro(Mm5Machine *m, uint8_t x)
{
    Story st, *s = &st;
    st.m = m;
    st.y = 0u;
    mm5_music(m, 0x0Bu, x);
    text_screen(s, 0u);
    if (frames(s, 0x3Cu)) { cut(s); return; }
    lab_scene(s);
    if (frames(s, 0xB4u)) { cut(s); return; }
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    R(0x0300) = 0u;
    scene_palette(s, 4u);
    mm5_fade_in(m);
    objects_place(s, 9u, 1u);
    if (burst(s)) { cut(s); return; }
    if (frames(s, 0x1Eu)) { cut(s); return; }
    /* $A04D */
    mm5_fade_out(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    scene_screen(s, 1u);
    objects_place(s, 1u, 0x0Au);
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    mm5_sfx(m, 0x2Bu, 0xF0u);
    if (frames_anim(s, 0xB4u)) { cut(s); return; }
    text_screen(s, 1u);
    if (frames(s, 0x78u)) { cut(s); return; }
    lab_scene(s);
    if (frames(s, 0x3Cu)) { cut(s); return; }
    R(0x0605) = 0x0Fu;
    R(0x0625) = 0x0Fu;
    R(0x0607) = 0x0Fu;
    R(0x0627) = 0x0Fu;
    R(0x060B) = 0x0Fu;
    R(0x062B) = 0x0Fu;
    R(0x060F) = 0x0Fu;
    R(0x062F) = 0x0Fu;
    R(0x18) = 0xFFu;
    if (frames(s, 0xB4u)) { cut(s); return; }
    text_screen(s, 2u);
    if (frames(s, 0x78u)) { cut(s); return; }
    /* $A0CD */
    mm5_fade_out(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    scene_screen(s, 0u);
    sprite_colours(s, 0x1Fu);
    objects_place(s, 3u, 0x0Bu);
    R(0x052A) = (uint8_t)(R(0x052A) | 0x20u);
    R(0x03AA) = 0u;
    R(0x03DA) = 0u;
    R(0x03F2) = 0u;
    R(0x03C2) = 3u;
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    if (frames(s, 0x3Cu)) { cut(s); return; }
    if (fall_scene(s)) { cut(s); return; }
    if (frames(s, 0x1Eu)) { cut(s); return; }
    /* $A124 */
    mm5_fade_out(m);
    mm5_wait(m, 1u);
    mm5_render_off(m);
    scene_screen(s, 3u);
    objects_place(s, 3u, 0x0Eu);
    sprite_colours(s, 0x2Fu);
    R(0x03C1) = 0u;
    R(0x03F1) = 0u;
    R(0x03A9) = 0xC8u;
    R(0x03D9) = 0x78u;
    R(0x0469) = 0x33u;
    R(0x0481) = 3u;
    R(0x0499) = 0u;
    R(0x0421) = 5u;
    mm5_render_on(m);
    mm5_wait(m, 1u);
    mm5_fade_in(m);
    if (fly(s)) { cut(s); return; }
    if (frames(s, 0x0Cu)) { cut(s); return; }
    /* $A17F */
    mm5_fade_out(m);
    mm5_clear_oam(m, 0u);
    mm5_clear_slots(m);
    R(0xFD) = 0u;
    scene_palette(s, 5u);
    R(0xA9) = 0xE0u;
    mm5_fade_in(m);
    if (frames(s, 0x3Cu)) { cut(s); return; }
    objects_place(s, 1u, 0x11u);
    (void)frames(s, 0xECu);
    R(0x0300) = 0u;
    mm5_clear_oam(m, 0u);
    R(0xA9) = 0xF0u;
    mm5_fade_out(m);
    R(0xA9) = 0x10u;
    R(0x27) = 0x0Fu;
}
