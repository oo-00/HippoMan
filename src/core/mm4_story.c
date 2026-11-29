/* mm4_story.c -- Mega Man 4's opening story (bank $1B $8E36-$9430),
 * transcribed.  See mm4_story.h.
 *
 * Start (held, $16 bit $10) cuts the story short.  The ROM does it with a
 * stack trick: $9251, called after a wait at the story's top level, drops
 * its caller's return address for $9231's (the story's end).  Here that is
 * SKIP(): a goto to the end.  The waits themselves ($9332) and the text
 * scenes ($92D0) only stop early, as the ROM's do, and the story goes on
 * to its next SKIP(). */
#include "core/mm4_story.h"

#include "core/mm4_objects.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define START_HELD() ((R(0x16) & 0x10u) != 0u)
#define SKIP()       do { if (START_HELD()) { goto end; } } while (0)

/* $8866: 32 palette bytes from $8875 + Y into $0620. */
static void palette_from(Mm4Machine *m, uint8_t y)
{
    unsigned x;
    for (x = 0u; x < 0x20u; ++x) { R(0x0620u + x) = RD(0x8875u + (uint8_t)(y + x)); }
}

/* $87F1 / $87F7: screen room $2A of stage $13 / $14 drawn with CHR set X
 * (rendering off for the upload), a column a frame; the scroll zeroed. */
static void screen(Mm4Machine *m, uint8_t stage, uint8_t chr)
{
    R(0x22) = stage;
    mm4_render_off(m);
    mm4_chr_upload(m, chr);
    mm4_render_on(m);
    R(0x24) = 0u;
    do {
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    R(0xF9) = 0u;
    R(0xFC) = 0u;
    R(0xFD) = 0u;
    R(0xFA) = 0u;
    R(0x0130) = 0u;
    R(0x0131) = 0u;
    R(0x0132) = 0u;
}

/* $9279: the clouds (slots 2-3) drift right 8 a frame; one that wraps
 * hides for 30 frames, then comes back (animation $0D).  The sprite
 * palette cycles with $95. */
static void clouds(Mm4Machine *m)
{
    uint8_t x, y;
    for (x = 2u; x < 4u; ++x) {
        if (R(0x0468u + x) != 0u) {
            if (--R(0x0468u + x) != 0u) { continue; }
            mm4_anim_set(m, x, 0x0Du);
        }
        {
            unsigned s = (unsigned)R(0x0330u + x) + 8u;
            R(0x0330u + x) = (uint8_t)s;
            if (s > 0xFFu) {
                R(0x0330u + x) = 0u;
                mm4_anim_set(m, x, 0u);
                R(0x0468u + x) = 0x1Eu;
            }
        }
    }
    y = (uint8_t)(((R(0x95) >> 1) & 1u) << 2);
    R(0x0612) = RD(0x950Bu + y);
    R(0x0616) = RD(0x950Cu + y);
    R(0x061A) = RD(0x950Du + y);
    R(0x061E) = RD(0x950Eu + y);
    R(0x18) = 0xFFu;
}

/* $9332: X frames with the sprites (the clouds moved, the split scrolled:
 * $F0 $0A/$0B), or fewer if Start is held; $9A = 0 after. */
static void wait_frames(Mm4Machine *m, uint8_t x)
{
    R(0x0F) = x;
    for (;;) {
        if (R(0x0303) != 0u) { clouds(m); }
        if (R(0xF0) >= 0x0Au) {
            R(0x69) = (uint8_t)(R(0x69) - 0x10u);
            if (R(0xF0) == 0x0Bu) {
                R(0xFC) = (uint8_t)(R(0xFC) + 8u);
                if (R(0x0330) < 8u) { R(0x0300) = 0u; }
                R(0x0330) = (uint8_t)(R(0x0330) - 8u);
                if (R(0x0331) < 8u) { R(0x0301) = 0u; }
                R(0x0331) = (uint8_t)(R(0x0331) - 8u);
            }
        }
        mm4_frame_sprites(m, 1);
        if (START_HELD()) { break; }
        if (--R(0x0F) == 0u) { break; }
    }
    R(0x9A) = 0u;
}

/* $9388: text page Y into the screen queue: the box's frame ($942D, 82
 * bytes), then the page's lines ($FD: the next line's place, $9480). */
static void text_page(Mm4Machine *m, uint8_t y)
{
    unsigned p;
    int i;
    uint8_t x;
    R(0x00) = RD(0x97ACu + y);
    R(0x01) = RD(0x97B9u + y);
    p = (unsigned)R(0x00) | ((unsigned)R(0x01) << 8);
    for (i = 0x51; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x942Du + (unsigned)i); }
    y = 0u;
    R(0x02) = 0u;
    x = 3u;
    for (;;) {
        uint8_t a = RD(p + y);
        if (a == 0xFFu) { R(0x19) = a; return; }
        if (a == 0xFDu) {
            ++y;
            x = RD(0x9480u + R(0x02));
            ++R(0x02);
            continue;
        }
        R(0x0780u + x) = a;
        ++y;
        ++x;
    }
}

/* $93C2 / $93F1: the text's colour ($060D) faded in / out, 10 frames a step. */
static void text_fade_in(Mm4Machine *m)
{
    R(0x08) = 0x40u;
    R(0x062D) = 0x30u;
    for (;;) {
        uint8_t a = R(0x062D);
        R(0x060D) = a >= R(0x08) ? (uint8_t)(a - R(0x08)) : 0x0Fu;
        R(0x18) = 0xFFu;
        wait_frames(m, 0x0Au);
        if (START_HELD()) { return; }
        if (R(0x08) < 0x10u) { R(0x08) = (uint8_t)(R(0x08) - 0x10u); return; }
        R(0x08) = (uint8_t)(R(0x08) - 0x10u);
    }
}

static void text_fade_out(Mm4Machine *m)
{
    R(0x08) = 0u;
    R(0x062D) = 0x30u;
    for (;;) {
        uint8_t a = R(0x062D);
        R(0x060D) = a >= R(0x08) ? (uint8_t)(a - R(0x08)) : 0x0Fu;
        R(0x18) = 0xFFu;
        wait_frames(m, 0x0Au);
        if (START_HELD()) { return; }
        R(0x08) = (uint8_t)(R(0x08) + 0x10u);
        if (R(0x08) == 0x50u) { return; }
    }
}

/* $92D0: the text box's old page faded out, page Y in, X frames. */
static void text_scene(Mm4Machine *m, uint8_t y, uint8_t x)
{
    R(0x09) = y;
    R(0x0A) = x;
    text_fade_out(m);
    wait_frames(m, 0x3Cu);
    if (START_HELD()) { return; }
    text_page(m, R(0x09));
    text_fade_in(m);
    wait_frames(m, R(0x0A));
}

/* $92F0: story figure X (0-2) at its place, with a sound. */
static void figure(Mm4Machine *m, uint8_t x)
{
    R(0x0300u + x) = 0x60u;
    R(0x0528u + x) = 0x80u;
    mm4_anim_set(m, x, RD(0x9482u + x));
    R(0x0378u + x) = RD(0x9485u + x);
    R(0x0330u + x) = RD(0x9488u + x);
    R(0x0390u + x) = 0u;
    R(0x0348u + x) = 0u;
    mm4_sfx(m, 0x37u);
}

/* $9319: four beeps, 20 frames apart (fewer if Start is held). */
static void beeps(Mm4Machine *m)
{
    R(0x08) = 4u;
    for (;;) {
        mm4_sfx(m, 0x37u);
        if (START_HELD()) { return; }
        wait_frames(m, 0x14u);
        if (--R(0x08) == 0u) { return; }
    }
}

/* $FC? $9260 is unused by the story. */

/* A new scene's start ($8E3A...): fade out, sprites and slots cleared, a frame. */
static void scene_clear(Mm4Machine *m)
{
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_thread_wait(m);
}

void mm4_story(Mm4Machine *m)
{
    int i;
    uint8_t x, y;
    /* $8E36: AD 200X */
    R(0x9A) = 0u;
    scene_clear(m);
    R(0x2A) = 5u;
    screen(m, 0x13u, 0x55u);
    palette_from(m, 0x60u);
    for (i = 0x0A; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x9422u + (unsigned)i); }
    R(0x19) = 0xFFu;
    mm4_thread_wait(m);
    wait_frames(m, 0x78u);
    SKIP();
    mm4_music(m, 0x0Au);
    mm4_fade_in(m);
    wait_frames(m, 0x78u);
    SKIP();
    mm4_fade_out(m);
    mm4_thread_wait(m);
    /* $8E86: the city, the first pages */
    R(0x2A) = 0u;
    screen(m, 0x13u, 0x55u);
    palette_from(m, 0x80u);
    mm4_thread_wait(m);
    text_page(m, 0u);
    mm4_fade_in(m);
    wait_frames(m, 0x3Cu);
    SKIP();
    text_fade_in(m);
    wait_frames(m, 0xB4u);
    SKIP();
    text_scene(m, 1u, 0x3Cu);
    for (x = 3u, y = 0xBAu; ; --x, --y) {                /* $8EB9: the city's lights */
        R(0x06F0u + x) = y;
        R(0x06F4u + x) = 0u;
        R(0x06F8u + x) = 0u;
        if (x == 0u) { break; }
    }
    wait_frames(m, 0x78u);
    SKIP();
    text_scene(m, 2u, 0xB4u);
    text_scene(m, 3u, 0x3Cu);
    figure(m, 0u);
    wait_frames(m, 0x28u);
    SKIP();
    figure(m, 1u);
    wait_frames(m, 0x28u);
    SKIP();
    figure(m, 2u);
    beeps(m);
    text_scene(m, 4u, 0x14u);
    beeps(m);
    beeps(m);
    beeps(m);
    text_scene(m, 5u, 0x14u);
    beeps(m);
    beeps(m);
    beeps(m);
    /* $8F25: the lab */
    scene_clear(m);
    R(0x2A) = 1u;
    screen(m, 0x13u, 0x56u);
    palette_from(m, 0xA0u);
    R(0x0300) = 0x60u;
    R(0x0301) = 0x60u;
    R(0x0528) = 0x80u;
    R(0x0529) = 0x80u;
    mm4_anim_set(m, 0u, 0x33u);
    R(0x0378) = 0x47u;
    R(0x0330) = 0x80u;
    R(0x0331) = 0x80u;
    R(0x0390) = 0u;
    R(0x0348) = 0u;
    R(0x0391) = 0u;
    R(0x0349) = 0u;
    mm4_anim_set(m, 1u, 0x07u);
    R(0x0379) = 0x77u;
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    wait_frames(m, 0x60u);
    SKIP();
    mm4_fade_in(m);
    text_scene(m, 6u, 0xB4u);
    text_scene(m, 7u, 0x14u);
    mm4_anim_set(m, 0u, 0x08u);
    do {                                               /* $8FA7: to his frame 7 */
        wait_frames(m, 1u);
    } while (R(0x0540) != 7u);
    mm4_anim_set(m, 0u, 0x38u);
    R(0x08) = 0u;
    R(0x09) = 0u;
    do {                                               /* $8FC0: the lab's palettes flash, 256 frames */
        unsigned k;
        y = R(0x08);
        for (k = 0u; k < 0x20u; ++k) { R(0x0600u + k) = RD(0x948Bu + (uint8_t)(y + k)); }
        y = (uint8_t)(y + 0x20u);
        R(0x18) = 0xFFu;
        if (y == 0x60u) { y = 0u; }
        R(0x08) = y;
        wait_frames(m, 1u);
        SKIP();
    } while (--R(0x09) != 0u);
    /* $8FE8: the robot */
    scene_clear(m);
    R(0x2A) = 2u;
    screen(m, 0x13u, 0x56u);
    palette_from(m, 0xC0u);
    R(0x0300) = 0x60u;
    R(0x0528) = 0x80u;
    mm4_anim_set(m, 0u, 0x34u);
    R(0x0378) = 0x8Bu;
    R(0x0330) = 0x80u;
    R(0x0390) = 0u;
    R(0x0348) = 0u;
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    wait_frames(m, 0x78u);
    SKIP();
    mm4_fade_in(m);
    wait_frames(m, 0xF0u);
    SKIP();
    mm4_anim_set(m, 0u, 0x09u);
    do {
        wait_frames(m, 1u);
        SKIP();
    } while (R(0x0540) != 0x21u);
    mm4_anim_set(m, 0u, 0x37u);
    wait_frames(m, 0x28u);
    SKIP();
    y = 0u;
    do {                                               /* $906A: the flash, 8 bytes a step */
        for (x = 0u; x < 8u; ++x, ++y) {
            uint8_t c = RD(0x94EBu + y);
            R(0x0600u + x) = c;
            R(0x0620u + x) = c;
            R(0x0610u + x) = c;
            R(0x0630u + x) = c;
        }
        R(0x18) = 0xFFu;
        R(0x08) = y;
        wait_frames(m, 0x0Au);
        SKIP();
        y = R(0x08);
    } while (y != 0x20u);
    /* $9095: Mega Man */
    scene_clear(m);
    R(0x2A) = 3u;
    wait_frames(m, 0x3Cu);
    SKIP();
    wait_frames(m, 0x78u);
    SKIP();
    screen(m, 0x13u, 0x57u);
    palette_from(m, 0xE0u);
    R(0x0300) = 0x60u;
    R(0x0301) = 0x60u;
    R(0x0302) = 0x60u;
    R(0x0303) = 0x60u;
    R(0x0528) = 0x80u;
    R(0x0529) = 0x80u;
    R(0x052A) = 0x80u;
    R(0x052B) = 0x80u;
    mm4_anim_set(m, 0u, 0x01u);
    R(0x0378) = 0x4Fu;
    R(0x0330) = 0x7Cu;
    R(0x0390) = 0u;
    R(0x0348) = 0u;
    R(0x0391) = 0u;
    R(0x0349) = 0u;
    R(0x0392) = 0u;
    R(0x034A) = 0u;
    R(0x0393) = 0u;
    R(0x034B) = 0u;
    R(0x046A) = 0u;
    R(0x046B) = 0u;
    mm4_anim_set(m, 1u, 0x05u);
    R(0x0379) = 0x7Fu;
    R(0x0331) = 0x80u;
    mm4_anim_set(m, 2u, 0x0Du);
    R(0x0332) = 0x40u;
    mm4_anim_set(m, 3u, 0x0Du);
    R(0x0333) = 0xC0u;
    R(0x037A) = 0x2Bu;
    R(0x037B) = 0x2Bu;
    mm4_frame_sprites(m, 1);
    R(0x9A) = 0u;
    mm4_fade_in(m);
    mm4_music(m, 0x43u);
    text_scene(m, 8u, 0xB4u);
    text_scene(m, 9u, 0xB4u);
    R(0x06F0) = 0xBBu;
    R(0x06F1) = 0xBCu;
    R(0x06F3) = 0xBDu;
    R(0x06F4) = 0u;
    R(0x06F8) = 0u;
    R(0x06F5) = 0u;
    R(0x06F9) = 0u;
    R(0x06F7) = 0u;
    R(0x06FB) = 0u;
    R(0x0302) = 0u;
    R(0x0303) = 0u;
    R(0x0612) = RD(0x950Bu);
    R(0x0616) = RD(0x950Cu);
    R(0x061A) = RD(0x950Du);
    R(0x061E) = RD(0x950Eu);
    R(0x18) = 0xFFu;
    mm4_anim_set(m, 0u, 0x02u);
    R(0xF1) = 0x80u;
    R(0xF0) = 0x0Au;
    do {                                               /* $91AD: till the animations end */
        wait_frames(m, 1u);
        SKIP();
    } while (R(0x06F0) & 0x80u);
    mm4_anim_set(m, 0u, 0x03u);
    text_scene(m, 0x0Au, 0xB4u);
    text_scene(m, 0x0Bu, 0xB4u);
    text_scene(m, 0x0Cu, 0xB4u);
    wait_frames(m, 0x3Cu);
    SKIP();
    mm4_anim_set(m, 0u, 0x04u);
    do {
        wait_frames(m, 1u);
        SKIP();
    } while (R(0x0540) != 7u);
    mm4_anim_set(m, 0u, 0x35u);
    mm4_anim_set(m, 1u, 0x06u);
    do {                                               /* $9202 */
        wait_frames(m, 1u);
        SKIP();
    } while (R(0x0541) != 2u);
    mm4_anim_set(m, 1u, 0x36u);
    wait_frames(m, 0x78u);
    SKIP();
    mm4_music(m, 0xF6u);
    R(0xF0) = 0x0Bu;
    wait_frames(m, 0xB4u);
    mm4_fade_out(m);
end:
    /* $9231 */
    R(0xF0) = 0u;
    R(0x06F0) = 0u;
    R(0x06F1) = 0u;
    R(0x06F2) = 0u;
    R(0x06F3) = 0u;
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = R(0x0600u + (unsigned)i); }
    wait_frames(m, 0x3Cu);
}
