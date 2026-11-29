/* mm4_ending.c -- the castles' scenes and Mega Man 4's ending (bank $1B
 * $8003) and credits, transcribed (docs/MM456_PORT_PLAN.md, P6).  See
 * mm4_ending.h.
 *
 * The ending: Dr. Wily's castle falls (Mega Man and Proto Man's whistle,
 * stage $14 room 0), Dr. Cossack and Kalinka (room $0C, the lights), the
 * walk home (room $0B: the split $F0 = $0A, the text $8AEE), the eight
 * Robot Masters' portraits (stage $10: their CHR streamed, their colours
 * faded in, their names $8E26), the credits (room $0D: the lines $955D
 * scrolled up by $FA) and the last scene ($8576), which never ends.
 *
 * Sound calls keep the caller's X in $00 ($F6BE): `x` below follows the
 * 6502's X where a call reads it. */
#include "core/mm4_ending.h"

#include "core/mm4_front.h"
#include "core/mm4_objects.h"
#include "core/mm4_physics.h"
#include "core/mm4_stage.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* X as $DB3A (the sprites) leaves it: $18 on even frames, $FF on odd. */
static uint8_t draw_x(const Mm4Machine *m)
{
    return (m->ram[0x95] & 1u) ? 0xFFu : 0x18u;
}

/* $FCE3: the sprites drawn from OAM 4, a frame; X as the draw left it. */
static uint8_t frame(Mm4Machine *m)
{
    mm4_frame_sprites(m, 1);
    return draw_x(m);
}

/* $8866: 32 palette bytes from $8875 + Y into $0620. */
static void palette_from(Mm4Machine *m, uint8_t y)
{
    unsigned x;
    for (x = 0u; x < 0x20u; ++x) { R(0x0620u + x) = RD(0x8875u + (uint8_t)(y + x)); }
}

/* $87FB: room $2A of stage $22 drawn with CHR set X (rendering off for
 * the upload), a column a frame; the scroll zeroed.  ($87F7: $22 = $14.) */
static void screen(Mm4Machine *m, uint8_t chr)
{
    mm4_render_off(m);
    mm4_chr_upload(m, chr);
    mm4_render_on(m);
    R(0x24) = 0u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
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

static void screen14(Mm4Machine *m, uint8_t chr)
{
    R(0x22) = 0x14u;
    screen(m, chr);
}

/* A scene's start: fade out, the sprites and slots cleared, a frame. */
static void scene_clear(Mm4Machine *m)
{
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_thread_wait(m);
}

/* $87C9 / $87DD: slot 2's X / Y bobbed by $8AB5 ($95's bits 4-5). */
static void bob_x(Mm4Machine *m)
{
    R(0x0332) = (uint8_t)(R(0x0332) + RD(0x8AB5u + ((R(0x95) >> 4) & 3u)));
}

static void bob_y(Mm4Machine *m)
{
    R(0x037A) = (uint8_t)(R(0x037A) + RD(0x8AB5u + ((R(0x95) >> 4) & 3u)));
}

/* $8678: Robot Master $22's name ($8E26/$8E2E): runs of text (PPU address,
 * a count less one, the letters) typed a letter a frame; a byte with bit
 * 7 ends. */
static void type_name(Mm4Machine *m)
{
    unsigned p;
    uint8_t y = 0u, a;
    R(0x02) = RD(0x8E26u + R(0x22));
    R(0x03) = RD(0x8E2Eu + R(0x22));
    p = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    for (;;) {
        a = RD(p + y);
        if (a & 0x80u) { return; }
        R(0x0780) = a;
        ++y;
        R(0x0781) = RD(p + y);
        R(0x0782) = 0u;
        ++y;
        R(0x04) = RD(p + y);
        ++y;
        do {
            R(0x0783) = RD(p + y);
            R(0x0784) = 0xFFu;
            R(0x19) = 0xFFu;
            mm4_thread_wait(m);
            ++y;
            ++R(0x0781);
        } while (!(--R(0x04) & 0x80u));
    }
}

/* $86B8: the credits' sprites drift: OAM 0-2 right 3, OAM 3-10 right 2. */
static void drift(Mm4Machine *m)
{
    int y;
    for (y = 8; y >= 0; y -= 4) { R(0x0203u + (unsigned)y) = (uint8_t)(R(0x0203u + (unsigned)y) + 3u); }
    for (y = 0x1C; y >= 0; y -= 4) { R(0x020Fu + (unsigned)y) = (uint8_t)(R(0x020Fu + (unsigned)y) + 2u); }
}

/* $86DB: at the walk's colour points ($8989: room, $8975: $69) the next
 * palette ($899D, 12 bytes a point) into $0600-$060F and $0620-. */
static void walk_colours(Mm4Machine *m)
{
    uint8_t y = R(0x55), x;
    if (y == 0x14u) { return; }
    if (R(0x2A) != RD(0x8989u + y)) { return; }
    if (RD(0x8975u + y) != R(0x69)) { return; }
    ++R(0x55);
    R(0x00) = (uint8_t)(y << 2);
    y = (uint8_t)((uint8_t)(R(0x00) << 1) + R(0x00));
    for (x = 0u; x != 4u; ++x, ++y) {
        R(0x0600u + x) = RD(0x899Du + y);
        R(0x0620u + x) = RD(0x899Du + y);
    }
    for (; x != 0x0Cu; ++x, ++y) {
        R(0x0604u + x) = RD(0x899Du + y);
        R(0x0624u + x) = RD(0x899Du + y);
    }
    R(0x18) = 0xFFu;
}

/* $8727: the text's box cleared ($8AC1, 43 bytes). */
static void text_clear(Mm4Machine *m)
{
    int y;
    for (y = 0x2A; y >= 0; --y) { R(0x0780u + (unsigned)y) = RD(0x8AC1u + (unsigned)y); }
    R(0x19) = 0xFFu;
}

/* $871F: the walk's text ($52: the list): a letter a call; $80+ a pause of
 * that many calls and a new place ($50/$51), $7F a new place, $FF the end;
 * a pause's end clears the box. */
static void walk_text(Mm4Machine *m)
{
    uint8_t y = 0u, a;
    unsigned p;
    if (R(0x54) != 0u) {
        if (--R(0x54) == 0u) { text_clear(m); }
        return;
    }
    p = (unsigned)R(0x52) | ((unsigned)R(0x53) << 8);
    a = RD(p);
    if (a == 0xFFu) { return; }
    if (a != 0x7Fu && (a & 0x80u)) {
        unsigned s;
        R(0x54) = a;
        R(0x50) = RD(p + 1u);
        R(0x51) = RD(p + 2u);
        s = (unsigned)R(0x52) + 3u;
        R(0x52) = (uint8_t)s;
        R(0x53) = (uint8_t)(R(0x53) + (s >> 8));
        return;
    }
    if (a == 0x7Fu) {
        unsigned s;
        R(0x50) = RD(p + 1u);
        R(0x51) = RD(p + 2u);
        s = (unsigned)R(0x52) + 3u;
        R(0x52) = (uint8_t)s;
        R(0x53) = (uint8_t)(R(0x53) + (s >> 8));
        p = (unsigned)R(0x52) | ((unsigned)R(0x53) << 8);
        y = 0u;
    }
    R(0x0780) = R(0x50);
    R(0x0781) = R(0x51);
    R(0x0782) = y;
    R(0x0783) = RD(p);
    R(0x0784) = 0xFFu;
    R(0x19) = 0xFFu;
    ++R(0x51);
    {
        unsigned s = (unsigned)R(0x52) + 1u;
        R(0x52) = (uint8_t)s;
        R(0x53) = (uint8_t)(R(0x53) + (s >> 8));
    }
}

/* $87A1: slots 0 and 2 on the walk: by their X speed ($F22D) until off the
 * screen's page, then $8D frames away and back at 0. */
static void walkers(Mm4Machine *m)
{
    uint8_t x;
    for (x = 0u; x != 4u; x = (uint8_t)(x + 2u)) {
        if (R(0x0468u + x) == 0u) {
            mm4_add_vx(m, x);
            if (R(0x0348u + x) == 0u) { continue; }
            R(0x0468u + x) = 0x8Du;
        }
        if (--R(0x0468u + x) == 0u) {
            R(0x0330u + x) = 0u;
            R(0x0348u + x) = 0u;
        }
    }
}

/* $882C: every fourth step of the walk's scroll ($69), the column $24
 * (drawing leftwards) as blocks from $E286; the screen $1C down a room. */
static void walk_column(Mm4Machine *m)
{
    if ((R(0x69) & 3u) != 3u) { return; }
    R(0x29) = (uint8_t)(R(0x24) >> 3);
    R(0x29) = (uint8_t)(((R(0x24) & 7u) << 3) | R(0x29));
    if (R(0x29) < 0x18u) { mm4_draw_block_e286(m, (R(0x1C) & 1u) ? 4u : 0u); }
    R(0x24) = (uint8_t)((R(0x24) - 1u) & 0x3Fu);
    if (R(0x24) == 0x3Fu) { --R(0x1C); }
}

/* $8003 */
void mm4_ending(Mm4Machine *m)
{
    uint8_t x, y;
    int i;

    /* Dr. Wily's castle falls: Mega Man (slot 1) and Proto Man's whistle */
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_thread_wait(m);
    R(0x2A) = 0u;
    screen14(m, 0x4Bu);
    palette_from(m, 0u);
    mm4_anim_set(m, 1u, 0x12u);
    R(0x0301) = 0x60u;
    R(0x0529) = 0x90u;
    R(0x0349) = 0u;
    R(0x0391) = 0u;
    R(0x0379) = 0x6Fu;
    R(0x0331) = 0xC8u;
    frame(m);
    R(0x9A) = 0u;
    R(0x95) = 0u;
    mm4_fade_in(m);
    do {                                               /* $8050 */
        frame(m);
        R(0x0571) = 0u;
    } while (R(0x95) != 0xB4u);
    mm4_spawn_at(m, 1u, 2u, 0x27u);                    /* $8061: slot 2 */
    R(0x0302) = 0x60u;
    R(0x037A) = 0x60u;
    R(0x95) = 0u;
    for (;;) {                                         /* $8076: up to $20 */
        if (!(R(0x95) & 3u)) {
            bob_x(m);
            if (--R(0x037A) == 0x20u) { break; }
        }
        frame(m);
    }
    for (;;) {                                         /* $808F: left to $88 */
        if (!(R(0x95) & 3u)) {
            bob_y(m);
            if (--R(0x0332) == 0x88u) { break; }
        }
        frame(m);
    }
    for (;;) {                                         /* $80A8: up and away */
        if (!(R(0x95) & 3u)) {
            bob_x(m);
            if (--R(0x037A) == 0xF8u) { break; }
        }
        frame(m);
    }
    mm4_anim_set(m, 1u, 0x13u);                        /* $80C1 */
    R(0x95) = 0u;
    do {
        x = frame(m);
        if (!(R(0x95) & 0x1Fu)) { mm4_sfx_x(m, 0x28u, x); }
    } while (R(0x95) != 0u);
    mm4_spawn_at(m, 1u, 0u, 0x28u);                    /* $80DE: slot 0 */
    R(0x0378) = 0x60u;
    R(0x0300) = 0x60u;
    for (;;) {
        R(0x0378) = (uint8_t)(R(0x0378) - 2u);
        if (R(0x0378) == 0xF8u) { break; }
        frame(m);
    }
    mm4_anim_set(m, 1u, 0x14u);                        /* $8102 */
    do { x = frame(m); } while (R(0x0541) != 0x3Bu);
    mm4_sfx_x(m, 0x37u, x);
    mm4_anim_set(m, 1u, 0x15u);
    R(0x95) = 0u;
    do { frame(m); } while (R(0x95) != 0u);

    /* $812A: Dr. Cossack and Kalinka, the lights */
    R(0x9A) = 0u;
    scene_clear(m);
    R(0x2A) = 0x0Cu;
    screen14(m, 0x4Cu);
    palette_from(m, 0x20u);
    mm4_anim_set(m, 1u, 0x25u);
    R(0x0301) = 0x60u;
    R(0x0529) = 0x90u;
    R(0x0349) = 0u;
    R(0x0391) = 0u;
    R(0x0379) = 0u;
    R(0x0331) = 0x80u;
    mm4_fall_speed(m, 1u);
    for (y = 0u; y != 4u; y = (uint8_t)(y + 2u)) {     /* $8170: slots 0 and 2 */
        mm4_spawn_at(m, 1u, y, RD(0x8ABDu + y));
        R(0x0528u + y) = 0x98u;
        R(0x0468u + y) = RD(0x8ABEu + y);
        R(0x0300u + y) = 0x60u;
        R(0x0378u + y) = RD(0x8AB9u + y);
        R(0x0348u + y) = RD(0x8ABAu + y);
        R(0x0330u + y) = 0u;
        R(0x03A8u + y) = 0u;
        R(0x03C0u + y) = 8u;
    }
    R(0x1C) = 0x0Bu;
    R(0x1B) = 0x80u;
    R(0x2B) = 0x80u;
    mm4_wr(m, 0xA000u, 0u);
    x = 1u;
    do {                                               /* $81B8: the room's blocks, a row a frame */
        if ((R(0x19) | R(0x1A)) == 0u && R(0x1B) != 0u && R(0x1B) != 0x40u) { x = 0x10u; }
        mm4_special_e35c(m);
        mm4_thread_wait(m);
    } while (R(0x1B) != 0u);
    R(0x69) = 0u;
    R(0x6A) = 0u;
    R(0x1C) = 0x0Bu;
    R(0x24) = 0x1Fu;
    mm4_music_x(m, 0x0Bu, x);
    mm4_fade_in(m);
    for (;;) {                                         /* $81D8: Mega Man drops in */
        R(0x0571) = 0u;
        mm4_move_y_free(m, 1u);
        if (R(0x0379) > 0x54u) {
            R(0x0379) = 0x54u;
            break;
        }
        frame(m);
    }
    do { frame(m); } while (R(0x0541) != 4u);

    /* $81FE: the walk home: the split ($F0 = $0A), the text, the colours */
    mm4_anim_set(m, 1u, 0x23u);
    R(0xF1) = 0x60u;
    R(0xF0) = 0x0Au;
    R(0x2A) = 0x0Bu;
    R(0x50) = RD(0x8AECu);
    R(0x51) = RD(0x8AEDu);
    R(0x52) = 0xEEu;
    R(0x53) = 0x8Au;
    R(0x54) = 0u;
    R(0x55) = 0u;
    while ((R(0x69) | R(0x2A)) != 0u) {
        if (!(R(0x0469) & 1u)) {
            int c = R(0x69) != 0u;                     /* SBC #1's carry, kept by PHP/PLP */
            R(0x69) = (uint8_t)(R(0x69) - 1u);
            R(0x6A) = (uint8_t)((R(0x6A) - (c ? 0u : 1u)) & 1u);
            if (!c) { --R(0x2A); }
            walk_column(m);
            walk_colours(m);
        } else {
            walk_text(m);
        }
        walkers(m);
        R(0x95) = 0xFFu;
        frame(m);
        ++R(0x0469);
    }
    R(0x95) = 0u;                                      /* $8267 */
    do { frame(m); } while (R(0x95) != 0x3Cu);
    text_clear(m);
    for (i = 7; i >= 0; --i) {
        R(0x0618u + (unsigned)i) = RD(0x8AADu + (unsigned)i);
        R(0x0638u + (unsigned)i) = RD(0x8AADu + (unsigned)i);
    }
    R(0x18) = 0xFFu;
    mm4_spawn_at(m, 1u, 0u, 0x21u);                    /* $8287: slot 0 */
    R(0x0300) = 0x60u;
    R(0x0330) = 0u;
    R(0x0378) = 0xD7u;
    do {
        ++R(0x0330);
        frame(m);
    } while (R(0x0330) != 0x54u);
    mm4_anim_set(m, 0u, 0x22u);
    R(0x95) = 0u;
    do { frame(m); } while (R(0x95) != 0x3Cu);
    mm4_anim_set(m, 1u, 0x24u);                        /* $82C0 */
    R(0x03D9) = 0u;
    R(0x03F1) = 5u;
    do {
        mm4_move_y_free(m, 1u);
        if (R(0x0379) > 0x7Cu) { R(0x0379) = 0x7Cu; }
        x = frame(m);
    } while (R(0x0379) != 0x7Cu);
    for (i = 0x1F; i >= 0; --i) {
        R(0x0600u + (unsigned)i) = RD(0x8A8Du + (unsigned)i);
        R(0x0620u + (unsigned)i) = RD(0x8A8Du + (unsigned)i);
    }
    R(0x18) = 0xFFu;
    R(0x9A) = 0u;
    mm4_music_x(m, 0xF6u, x);
    mm4_thread_timer(m, 0u);
    mm4_fade_out(m);
    R(0xF0) = 0u;
    mm4_thread_wait(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_thread_wait(m);

    /* $831F: the eight Robot Masters (stage $10 room 2) */
    R(0x22) = 0x10u;
    R(0x2A) = 2u;
    screen(m, 0x10u);
    palette_from(m, 0x40u);
    R(0x0300) = 0x81u;
    mm4_anim_set(m, 0u, 0x44u);
    R(0x0528) = 0x90u;
    R(0x22) = 0u;
    R(0x0348) = 0u;
    R(0x0390) = 0u;
    R(0x0378) = 0x74u;
    R(0x0330) = 0x50u;
    for (i = 8; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x8E14u + (unsigned)i); }
    R(0x19) = 0xFFu;
    mm4_fade_in(m);
    mm4_music_x(m, 0x13u, 0xF0u);
    for (x = 1u, y = 0x92u; x != 4u; ++x, ++y) {
        R(0x06F0u + x) = y;
        R(0x06F4u + x) = 0u;
        R(0x06F8u + x) = 0u;
    }
    mm4_thread_timer(m, 0x96u);
    for (i = 8; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x8E1Du + (unsigned)i); }
    R(0x19) = 0xFFu;
    mm4_thread_wait(m);
    for (;;) {                                         /* $8394: master $22 */
        ++R(0x9A);
        mm4_chr_stream_begin(m, RD(0x8C93u + R(0x22)));
        R(0x18) = 0u;
        --R(0x9A);
        R(0x95) = 0x78u;
        do {                                           /* $FD05: his CHR streamed */
            uint8_t f5 = R(0xF5), f6 = R(0xF6);
            mm4_chr_stream_step(m);
            R(0xF6) = f6;
            R(0xF5) = f5;
            mm4_bankswitch(m);
            mm4_thread_wait(m);
        } while (--R(0x95) != 0u);
        R(0x0528) &= 0xFBu;
        frame(m);
        R(0x9A) = 0u;
        R(0x0F) = 0x30u;
        for (;;) {                                     /* $83C5: his colours in */
            uint8_t k = (uint8_t)(R(0x22) << 3);
            for (x = 0u; x != 8u; ++x, ++k) {
                uint8_t a = RD(0x8C4Bu + x);
                a = a >= R(0x0F) ? (uint8_t)(a - R(0x0F)) : 0x0Fu;
                R(0x0610u + x) = a;
                R(0x0630u + x) = a;
                a = RD(0x8C53u + k);
                a = a >= R(0x0F) ? (uint8_t)(a - R(0x0F)) : 0x0Fu;
                R(0x0618u + x) = a;
                R(0x0638u + x) = a;
            }
            R(0x18) = 0xFFu;
            mm4_thread_timer(m, 0x0Au);
            {
                int c = R(0x0F) >= 0x10u;
                R(0x0F) = (uint8_t)(R(0x0F) - 0x10u);
                if (!c) { break; }
            }
        }
        do { frame(m); } while (R(0x0540) != 5u);
        R(0x9A) = 0u;
        type_name(m);
        mm4_thread_timer(m, 0xF0u);
        if (++R(0x22) == 8u) { break; }
        for (i = 0x32; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x8DE1u + (unsigned)i); }
        R(0x19) = 0xFFu;
        R(0x0F) = 0x10u;
        do {                                           /* $8434: his colours out */
            for (i = 0x0F; i >= 0; --i) {
                uint8_t a = R(0x0630u + (unsigned)i);
                R(0x0610u + (unsigned)i) = a >= R(0x0F) ? (uint8_t)(a - R(0x0F)) : 0x0Fu;
            }
            R(0x18) = 0xFFu;
            mm4_thread_timer(m, 0x0Au);
            R(0x0F) = (uint8_t)(R(0x0F) + 0x10u);
        } while (R(0x0F) != 0x50u);
        for (i = 2; i >= 0; --i) { R(0x06F1u + (unsigned)i) = (uint8_t)(R(0x06F1u + (unsigned)i) + 3u); }
        R(0x0528) |= 4u;
        ++R(0x0558);
        R(0x0540) = 0u;
        R(0x0570) = 0u;
        frame(m);
        R(0x9A) = 0u;
    }

    /* $8483: the credits (room $0D), scrolled up by $FA */
    R(0x9A) = 0u;
    R(0x06F1) = 0u;
    R(0x06F2) = 0u;
    R(0x06F3) = 0u;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    R(0x2A) = 0x0Du;
    screen14(m, 0x4Du);
    palette_from(m, 0x60u);
    for (i = 0x2B; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0x8BFBu + (unsigned)i); }
    mm4_thread_wait(m);
    mm4_fade_in(m);
    x = 0xF0u;
    R(0x10) = 0x5Du;
    R(0x11) = 0x95u;
    R(0x12) = 1u;
    R(0x13) = 0u;
    R(0x95) = 0u;
    for (;;) {                                         /* $84D0 */
        if (!(R(0x95) & 1u)) {
            if (R(0x12) == 0x24u && R(0xFA) == 0x90u) {
                mm4_music_x(m, 0xF6u, x);
                break;
            }
            if (++R(0xFA) == 0xF0u) { R(0xFA) = 0u; }
            if (!(R(0xFA) & 7u)) {                     /* a new line's row */
                unsigned p;
                if (++R(0x13) == 0x1Eu) { R(0x13) = 0u; }
                for (i = 0x23; i >= 0; --i) { R(0x0780u + (unsigned)i) = RD(0x8C27u + (unsigned)i); }
                x = 0xFFu;
                p = (unsigned)R(0x10) | ((unsigned)R(0x11) << 8);
                if (R(0x13) == RD(p)) {
                    uint8_t a;
                    x = RD(p + 1u);
                    for (y = 2u; !((a = RD(p + y)) & 0x80u); ++y, ++x) { R(0x0783u + x) = a; }
                    y = R(0x12);
                    R(0x10) = RD(0x9513u + y);
                    R(0x11) = RD(0x9538u + y);
                    ++R(0x12);
                }
                {
                    unsigned v = (unsigned)R(0x13) << 5;
                    R(0x00) = (uint8_t)v;
                    R(0x01) = (uint8_t)(v >> 8);
                }
                R(0x0781) |= R(0x00);
                R(0x0780) = (uint8_t)(0x20u | R(0x01));
                R(0x19) = 0xFFu;
            }
        }
        drift(m);                                      /* $856B */
        mm4_thread_wait(m);
        ++R(0x95);
    }

    /* $8576: the last scene */
    mm4_anim_set(m, 0u, 0x5Au);
    R(0x0528) = 0x90u;
    R(0x0300) = 0x80u;
    R(0x0348) = 0u;
    R(0x0390) = 0u;
    R(0x0330) = 0xFCu;
    R(0x0378) = 0x88u;
    while (R(0x0330) != 0xB0u) {
        --R(0x0330);
        drift(m);
        R(0x97) = 0x2Cu;
        mm4_frame_sprites(m, 0);
    }
    R(0x0480) = 6u;
    R(0x0468) = 1u;
    for (;;) {                                         /* $85BA */
        if (--R(0x0468) == 0u) {
            R(0x0468) = 0x28u;
            mm4_anim_set(m, 0u, 0x59u);
        }
        if (R(0x0558) == 0x59u && R(0x0540) == 4u) {
            ++R(0x0540);
            y = R(0x0480);
            mm4_spawn_at(m, 0u, y, RD(0x866Bu + y));
            R(0x03D8u + y) = 0xE5u;
            R(0x03F0u + y) = 4u;
            R(0x03A8u + y) = RD(0x865Fu + y);
            R(0x03C0u + y) = RD(0x8665u + y);
            R(0x0468u + y) = RD(0x8671u + y);
            R(0x0300u + y) = 0x60u;
            if (--R(0x0480) == 0u) { mm4_music_x(m, 0xF0u, 0u); }
        }
        do {                                           /* $8612 */
            if (m->mega && (R(0x14) & 0x10u)) {        /* the Mega Game: the credits done, Start */
                m->mega_result = MM4_MEGA_ENDING;
                return;
            }
            x = (uint8_t)(R(0x0480) + 1u);
            mm4_move_y_free(m, x);
            if ((R(0x03F0u + x) & 0x80u) && R(0x0378u + x) > 0x70u) {
                R(0x0378u + x) = 0x70u;
                R(0x0330u + x) = R(0x0468u + x);
                mm4_sfx_x(m, 0x23u, x);
            } else {
                mm4_sub_vx(m, x);
            }
            if (R(0x0558) == 0x59u && R(0x0540) == 7u) { mm4_anim_set(m, 0u, 0x58u); }
            drift(m);
            R(0x97) = 0x2Cu;
            mm4_frame_sprites(m, 0);
        } while (R(0x0480) == 0u);
    }
}

/* $9254: the sprites OAM 0-5 left by $47/$48 doubled's high byte. */
static void scene_sprites(Mm4Machine *m)
{
    int y;
    unsigned v;
    R(0x00) = R(0x47);
    R(0x01) = R(0x48);
    v = ((unsigned)R(0x01) << 8 | R(0x00)) << 1;
    R(0x00) = (uint8_t)v;
    R(0x01) = (uint8_t)(v >> 8);
    for (y = 0x14; y >= 0; y -= 4) { R(0x0203u + (unsigned)y) = (uint8_t)(R(0x0203u + (unsigned)y) - R(0x01)); }
}

/* $9272: A frames of the sprites from OAM $1C. */
static void scene_wait(Mm4Machine *m, uint8_t a)
{
    do {
        R(0x97) = 0x1Cu;
        mm4_frame_sprites(m, 0);
    } while (--a != 0u);
}

/* $3990C7 */
int mm4_cossack_scene(Mm4Machine *m)
{
    uint8_t x;
    int i;
    mm4_fade_out(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    mm4_clear_slots(m);
    mm4_front_reset_vars(m);
    mm4_thread_wait(m);
    mm4_render_off(m);
    mm4_chr_upload(m, 0x40u);
    mm4_render_on(m);
    R(0x24) = 0u;
    R(0x2A) = 1u;
    R(0x22) = 0x12u;
    do {
        mm4_lag(m, MM4_LAG_DRAW, 0xFEu);               /* an NMI in the column's drawing: taken first (mm4_front.c) */
        mm4_draw_column(m);
        mm4_thread_wait(m);
        R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
    } while (R(0x24) != 0u);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x9391u + (unsigned)i); }
    mm4_anim_set(m, 0u, 0x8Au);
    R(0x0528) = 0x80u;
    R(0x0300) = 1u;
    R(0x0330) = 0x80u;
    R(0x0378) = 0xF0u;
    for (i = 0x13; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(0x965Eu + (unsigned)i); }
    mm4_wr(m, 0xA000u, 1u);
    mm4_thread_wait(m);
    mm4_music_x(m, 0xF0u, 0u);
    mm4_fade_in(m);
    x = 0xF0u;
    R(0x45) = 0u;
    R(0x46) = 0u;
    R(0x47) = 0u;
    R(0x48) = 0u;
    R(0x49) = 0u;
    do {                                               /* $914E: down to $80 */
        if (R(0x95) & 1u) {
            if ((--R(0x0378) & 7u) == 0u) { mm4_sfx_x(m, 0x40u, x); }
        }
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
        x = draw_x(m);
    } while (R(0x0378) != 0x80u);
    do {                                               /* $9171: the scroll speeds up */
        unsigned s;
        if (R(0x48) != 4u) {
            ++R(0x46);
            s = (unsigned)R(0x47) + R(0x46);
            R(0x47) = (uint8_t)s;
            R(0x48) = (uint8_t)(R(0x48) + (s >> 8));
        }
        s = (unsigned)R(0x49) + R(0x47);
        R(0x49) = (uint8_t)s;
        R(0xFC) = (uint8_t)(R(0xFC) + R(0x48) + (s >> 8));
        scene_sprites(m);
        if (!(R(0x95) & 0x0Fu)) { mm4_sfx_x(m, 0x40u, x); }
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
        x = draw_x(m);
    } while (--R(0x45) != 0u);
    for (;;) {                                         /* $91AC: ... and slows */
        unsigned s;
        int b = R(0x47) < R(0x46);
        R(0x47) = (uint8_t)(R(0x47) - R(0x46));
        if (R(0x48) < (unsigned)b) {
            R(0x48) = (uint8_t)(R(0x48) - b);
            break;
        }
        R(0x48) = (uint8_t)(R(0x48) - b);
        --R(0x46);
        s = (unsigned)R(0x49) + R(0x47);
        R(0x49) = (uint8_t)s;
        R(0xFC) = (uint8_t)(R(0xFC) + R(0x48) + (s >> 8));
        scene_sprites(m);
        if (!(R(0x95) & 0x0Fu)) { mm4_sfx_x(m, 0x40u, x); }
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
        x = draw_x(m);
    }
    mm4_anim_set(m, 0u, 0x8Cu);                        /* $91E2 */
    mm4_spawn_at(m, 0u, 1u, 0x8Bu);
    R(0x0529) = 0x80u;
    R(0x0301) = 1u;
    do {
        --R(0x0379);
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
        R(0x95) = 0u;
    } while (R(0x0379) != 0x50u);
    scene_wait(m, 0xB4u);
    do {
        ++R(0x0379);
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
        R(0x95) = 0u;
    } while (R(0x0379) != 0x80u);
    mm4_slot_clear(m, 1u);
    mm4_anim_set(m, 0u, 0x8Au);
    scene_wait(m, 0x3Cu);
    mm4_anim_set(m, 0u, 0x89u);
    do {
        R(0x97) = 0x14u;
        mm4_frame_sprites(m, 0);
    } while (R(0x0300) != 0u);
    R(0x9A) = 0u;
    return mm4_castle_wily(m);
}
