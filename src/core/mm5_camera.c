/* mm5_camera.c -- Mega Man 5's camera and rooms, transcribed from the fixed
 * bank.  See mm5_camera.h. */
#include "core/mm5_camera.h"

#include "core/mm5_objects.h"
#include "core/mm5_stage.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

/* Bank $00 $8000: a room's colours ($A968's low bits: a set from $809E;
 * bit 7 of its first byte: the stage's palette $A988/$A998 by its low
 * bits), queued unless rendering is off. */
void mm5_room_palette(Mm5Machine *m)
{
    uint8_t y, a;
    unsigned p;
    if (R(0x26) == 0x0Eu && R(0xF9) >= 8u) {          /* $008296: Wily 3's refight rooms, by screen */
        uint8_t x;
        y = (uint8_t)((R(0xF9) & 7u) * 0x18u);
        R(0x00) = (uint8_t)((R(0xF9) & 7u) << 3);
        R(0xEA) = RD(0x82E1u + y);
        R(0xEB) = RD(0x82E2u + y);
        R(0x05D0) = RD(0x82E3u + y);
        R(0x05D2) = 0u;
        R(0x05D1) = 0u;
        a = RD(0x82E4u + y);
        for (x = 0u; x != 0x10u; ++x, ++y) {
            R(0x0620u + x) = RD(0x82E5u + y);
            if (x < 4u) {
                R(0x05F0u + x) = RD(0x82F5u + y);
                R(0x05F8u + x) = 0u;
                R(0x05F4u + x) = 0u;
            }
        }
        goto set;                                     /* JMP $801B */
    }
    y = (uint8_t)(R(0x29) & 0x1Fu);
    a = (uint8_t)(RD(0xA968u + y) & 0x3Fu);
    if (a != 0u) {
set:
        p = 0x809Eu + ((unsigned)(uint8_t)(a - 1u) << 3);
        R(0x00) = (uint8_t)p;
        R(0x01) = (uint8_t)(p >> 8);
        R(0x02) = RD(p);
        if (RD(p + 4u) != 0u) { R(0xEB) = RD(p + 4u); }
        for (y = 1u; y < 8u; ++y) {
            if (y == 4u) { continue; }
            R(0x0618u + y) = R(0x0638u + y) = RD(p + y);
        }
        if (R(0x02) & 0x80u) {
            unsigned x;
            a = (uint8_t)(R(0x02) & 0x0Fu);
            R(0x00) = (uint8_t)(a << 2);
            y = (uint8_t)((a << 4) + R(0x00));
            for (x = 0u; x < 0x10u; ++x, ++y) {
                R(0x0600u + x) = R(0x0620u + x) = RD(0xA988u + y);
                if (x < 4u) {
                    R(0x05F0u + x) = RD(0xA998u + y);
                    R(0x05F8u + x) = 0u;
                    R(0x05F4u + x) = 0u;
                }
            }
        }
    }
    R(0x0610) = R(0x0620);
    if (R(0xF0) == 0u) { R(0x18) = 0xFFu; }
}

/* $F32D: the stage's room routine (bank $00 $8000, the stage's bank at
 * $A000), the banks kept. */
static void room_routine(Mm5Machine *m)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6);
    R(0xF5) = 0u;
    R(0xF6) = R(0x26);
    mm5_bankswitch(m);
    mm5_room_palette(m);
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
}

/* $D07F: stages 6 and 1: a room's palette animations. */
static void room_anims(Mm5Machine *m)
{
    int y;
    if (R(0x26) == 6u) {
        if (R(0x29) != 0x24u) { return; }
        for (y = 3; y >= 0; --y) {
            R(0x060Cu + (unsigned)y) = 0x0Fu;
            R(0x062Cu + (unsigned)y) = 0x0Fu;
        }
        R(0x18) = 0xFFu;
        return;
    }
    if (R(0x26) != 1u) { return; }
    R(0x00) = 0x8Cu;
    if (R(0x29) != 0x29u) {
        if (R(0x29) != 0x2Au) { return; }
        R(0x00) = 0x8Fu;
    }
    for (y = 2; y >= 0; --y) {
        R(0x05F0u + (unsigned)y) = R(0x00);
        R(0x05F8u + (unsigned)y) = 0u;
        R(0x05F4u + (unsigned)y) = 0u;
        --R(0x00);
    }
}

/* A frame of a slide or scroll: the sprites ($9F = 4, OAM cleared, banks
 * $12/$13 for the renderer, $F6 back), him type 1, a frame waited with $95
 * down. */
static void transition_frame(Mm5Machine *m, int beam_anim)
{
    uint8_t f6;
    mm5_lag_count(m);                                  /* an NMI in the draw ($95 up: no uploads), as the game loop's */
    R(0x9F) = 4u;
    mm5_clear_oam(m, 0u);
    f6 = R(0xF6);
    mm5_banks_a(m, 0x12u);
    (void)mm5_draw_objects(m, 0u);
    if (beam_anim && R(0x0558) == 0x1Du) { R(0x0570) = 0u; }
    R(0xF6) = f6;
    mm5_bankswitch(m);
    R(0x0300) = 1u;
    R(0x95) = 0u;
    mm5_wait(m, 1u);
    ++R(0x95);
}

/* ---- the boss's shutters ($1ED0FC / $1ED16B) ----------------------------------- */

/* $1ED829: a 16x16 tile (y, the tile bank $27 in) into the queue at $07D0:
 * its two rows (at $07D0/$07D1 and $20 on) and its attribute bits ($10 the
 * quarter, $22 the byte: $0640 kept). */
static void tile_queue(Mm5Machine *m, uint8_t y)
{
    uint8_t f6 = R(0xF6), k;
    R(0xF6) = R(0x27);
    mm5_bankswitch(m);
    R(0x07D5) = R(0x07D0);
    R(0x07D6) = (uint8_t)(R(0x07D1) | 0x20u);
    R(0x07D2) = 1u;
    R(0x07D7) = 1u;
    R(0x07D3) = RD(0xAD00u + y);
    R(0x07D4) = RD(0xAE00u + y);
    R(0x07D8) = RD(0xAF00u + y);
    R(0x07D9) = RD(0xB000u + y);
    R(0x00) = (uint8_t)(RD(0xB100u + y) & 3u);
    for (k = R(0x10); k != 0u; --k) { R(0x00) = (uint8_t)(R(0x00) << 2); }
    y = R(0x22);
    R(0x07DD) = (uint8_t)((RD(0xD78Fu + R(0x10)) & R(0x0640u + y)) | R(0x00));
    R(0x0640u + y) = R(0x07DD);
    R(0x07DA) = 0x23u;
    R(0x07DB) = (uint8_t)(R(0x22) | 0xC0u);
    R(0x07DC) = 0u;
    R(0x07DE) = 0xFFu;
    R(0xF6) = f6;
    mm5_bankswitch(m);
}

/* $1ED8C7: the block at $22/$10 of slot x's screen marked in $0680 (a
 * shutter's, drawn as broken blocks are). */
static void block_mark(Mm5Machine *m, uint8_t x)
{
    uint8_t y = (uint8_t)(((R(0x22) & 1u) << 2) | R(0x10));
    R(0x00) = RD(0xF2B2u + y);
    y = (uint8_t)((R(0x22) >> 1) | RD(0xF2C2u + (R(0x0348u + x) & 1u)));
    R(0x0680u + y) = (uint8_t)(R(0x0680u + y) | R(0x00));
}

void mm5_block_mark(Mm5Machine *m, uint8_t x) { block_mark(m, x); }

/* $1ED8A2: slot x's block in its screen: $22 the attribute byte ($38 the
 * row, the column / 2), $10 its quarter. */
void mm5_block_pos(Mm5Machine *m, uint8_t x)
{
    uint8_t a = (uint8_t)(R(0x0330u + x) >> 4);
    R(0x10) = (uint8_t)(a & 1u);
    R(0x22) = (uint8_t)(a >> 1);
    a = (uint8_t)(R(0x0378u + x) >> 2);
    R(0x22) = (uint8_t)((a & 0x38u) | R(0x22));
    R(0x10) = (uint8_t)(((a >> 1) & 2u) | R(0x10));
}

/* $1ED7DB / $1ED806: tile y drawn at slot x's place (its nametable
 * address from X and Y, in $07D0/$07D1); $1ED7DB also sets $1C. */
void mm5_block_draw(Mm5Machine *m, uint8_t x, uint8_t y, int set1c)
{
    uint8_t a = (uint8_t)(R(0x0378u + x) & 0xF0u);
    R(0x07D0) = 8u;
    R(0x07D0) = (uint8_t)((R(0x07D0) << 1) | (a >> 7));
    a = (uint8_t)(a << 1);
    R(0x07D0) = (uint8_t)((R(0x07D0) << 1) | (a >> 7));
    a = (uint8_t)(a << 1);
    R(0x07D1) = a;
    R(0x07D1) = (uint8_t)(((R(0x0330u + x) & 0xF0u) >> 3) | R(0x07D1));
    tile_queue(m, y);
    if (set1c) { R(0x1C) = 0xFFu; }
}

/* Four frames of the game held ($95 up but at the yield, $9D counted). */
static void shutter_frames(Mm5Machine *m)
{
    do {
        R(0x95) = 0u;
        mm5_wait(m, 1u);
        ++R(0x95);
        ++R(0x9D);
    } while (R(0x9D) & 3u);
}

/* $1ED0FC: the stage's shutter ($D231 + 8 x $26: its address, attribute,
 * tiles) opened, a tile a row up every 4 frames, 3 rows. */
static void shutter_open(Mm5Machine *m)
{
    uint8_t x;
    R(0x9D) = 0u;
    x = (uint8_t)(R(0x26) << 3);
    R(0x07D0) = RD(0xD231u + x);
    R(0x07D1) = RD(0xD232u + x);
    R(0x22) = RD(0xD233u + x);
    R(0x10) = RD(0xD234u + x);
    R(0x11) = 3u;
    mm5_sfx(m, 0x25u, x);
    for (;;) {
        unsigned s;
        tile_queue(m, RD(0xD235u + x));
        R(0x1C) = 0xFFu;
        shutter_frames(m);
        ++x;
        if (--R(0x11) == 0u) { return; }
        s = (unsigned)R(0x07D1) - 0x40u;
        R(0x07D1) = (uint8_t)s;
        R(0x07D0) = (uint8_t)(R(0x07D0) - (s > 0xFFu ? 1u : 0u));
        R(0x10) = (uint8_t)(R(0x10) ^ 2u);
        if (!(R(0x10) & 2u)) { continue; }
        R(0x22) = (uint8_t)(R(0x22) - 8u);
    }
}

/* $1ED16B: the shutter behind him shut ($D2B1 + 5 x the stage), a row
 * down every 4 frames -- or at once with rendering off (the stage's start)
 * -- unless he is on the stage's last screen ($D301). */
void mm5_shutter_close(Mm5Machine *m)
{
    uint8_t x, y;
    if (R(0x0348) == RD(0xD301u + R(0x26))) { return; }
    R(0x9D) = 0u;
    R(0x00) = R(0x26);
    if (R(0x26) == 0x0Eu) {
        R(0x00) = RD(0xD793u + R(0xF9));
        R(0x27) = R(0x00);
    }
    x = (uint8_t)((uint8_t)(R(0x00) << 2) + R(0x00));
    R(0x07D0) = RD(0xD2B1u + x);
    R(0x07D1) = RD(0xD2B2u + x);
    R(0x22) = RD(0xD2B3u + x);
    R(0x10) = RD(0xD2B4u + x);
    R(0x11) = 3u;
    R(0x12) = RD(0xD2B5u + x);
    if (R(0xF0) == 0u) { mm5_sfx(m, 0x25u, x); }
    for (;;) {
        tile_queue(m, R(0x12));
        block_mark(m, 0u);
        R(0x07D2) = 0u;
        R(0x07D7) = 0u;
        for (y = 0u; y != 4u; ++y) { R(0x07D3u + y) = R(0x07D4u + y); }
        for (y = 0u; y != 6u; ++y) { R(0x07D7u + y) = R(0x07D9u + y); }
        R(0x1C) = R(0x07DE);                           /* (A: the last byte copied) */
        if (R(0xF0) != 0u) {
            R(0x1C) = 0u;
            mm5_screen_update(m, 0x50u);
        } else {
            shutter_frames(m);
        }
        if (--R(0x11) == 0u) { return; }
        {
            unsigned s = (unsigned)R(0x07D1) + 0x40u;
            R(0x07D1) = (uint8_t)s;
            R(0x07D0) = (uint8_t)(R(0x07D0) + (s >> 8));
        }
        R(0x10) = (uint8_t)(R(0x10) ^ 2u);
        if (R(0x10) & 2u) { continue; }
        R(0x22) = (uint8_t)(R(0x22) + 8u);
    }
}

/* The next room's byte into $29/$2A from index y ($29's bits 5-7 from it). */
static void room_from(Mm5Machine *m, uint8_t y, uint8_t mask)
{
    R(0x00) = y;
    R(0x29) = (uint8_t)((RD(0xA950u + y) & mask) | R(0x00));
    R(0x2A) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
}

/* $CB5F: the slide into the next room on the right, 4 px a frame ($CBB4),
 * a column each 8 px. */
static void slide_right(Mm5Machine *m)
{
    uint8_t y, keep, old28;
    if (R(0x55) != 0u) { mm5_camera_edges(m); return; }
    y = (uint8_t)(R(0x29) & 0x1Fu);
    if (!(RD(0xA951u + y) & 0x20u) || (RD(0xA951u + y) & 0xC0u)) { mm5_camera_edges(m); return; }
    ++y;
    room_from(m, y, 0x20u);
    R(0x2B) = 0u;
    keep = RD(0xA968u + y);
    if (keep & 0x80u) { shutter_open(m); }             /* a boss's shutter */
    mm5_reset_vars(m);
    mm5_clear_slots(m);
    room_routine(m);
    room_anims(m);
    old28 = R(0x28);
    R(0x28) = 1u;
    R(0xAC) = 1u;
    if (!(old28 & 1u)) {
        ++R(0x24);
        --R(0x25);
    }
    do {                                               /* $CBB4 */
        unsigned s = (unsigned)R(0xFC) + 4u;
        R(0xFC) = (uint8_t)s;
        R(0xF9) = (uint8_t)(R(0xF9) + (s >> 8));
        s = (unsigned)R(0x0318) + 0xA0u;
        R(0x0318) = (uint8_t)s;
        s = (unsigned)R(0x0330) + (s >> 8);
        R(0x0330) = (uint8_t)s;
        R(0x0348) = (uint8_t)(R(0x0348) + (s >> 8));
        R(0x11) = (uint8_t)(R(0xFC) - R(0x44));
        if (R(0x11) != 0u && (((R(0x44) & 7u) + R(0x11)) >> 3) != 0u) {
            R(0x25) = (uint8_t)((R(0x25) + 1u) & 0x1Fu);
            if (R(0x25) == 0u) { ++R(0x24); }
            mm5_column_queue(m);
        }
        R(0x44) = R(0xFC);                             /* $CBFE */
        transition_frame(m, 1);
        if (m->faults) { return; }
    } while (R(0xFC) != 0u);
    if (keep & 0x80u) { mm5_shutter_close(m); }
    R(0x35) = 0u;
}

/* $CC49: the slide back into the room on the left ($A968 bit 6 lets it). */
static void slide_left(Mm5Machine *m)
{
    uint8_t y, old28;
    y = (uint8_t)(R(0x29) & 0x1Fu);
    if (y == 0u || !(RD(0xA968u + y) & 0x40u) || !(RD(0xA94Fu + y) & 0x20u)) { mm5_camera_edges(m); return; }
    --y;
    room_from(m, y, 0x20u);
    R(0x2B) = R(0x2A);
    mm5_reset_vars(m);
    mm5_clear_slots(m);
    room_routine(m);
    old28 = R(0x28);
    R(0x28) = 2u;
    R(0xAC) = 2u;
    if (!(old28 & 2u)) {
        --R(0x24);
        ++R(0x25);
    }
    do {                                               /* $CC8E */
        unsigned b;
        uint8_t d;
        b = R(0xFC) < 4u;
        R(0xFC) = (uint8_t)(R(0xFC) - 4u);
        R(0xF9) = (uint8_t)(R(0xF9) - b);
        b = R(0x0318) < 0x80u;
        R(0x0318) = (uint8_t)(R(0x0318) - 0x80u);
        {
            unsigned lo = R(0x0330);
            R(0x0330) = (uint8_t)(lo - b);
            b = lo < b;
        }
        R(0x0348) = (uint8_t)(R(0x0348) - b);
        d = (uint8_t)(R(0xFC) - R(0x44));
        if (d & 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
        R(0x11) = d;
        if (d != 0u && ((((R(0x44) ^ 0xFFu) & 7u) + d) >> 3) != 0u) {
            if ((int8_t)--R(0x25) < 0) {
                R(0x25) = 0x1Fu;
                --R(0x24);
            }
            mm5_column_queue(m);
        }
        R(0x44) = R(0xFC);                             /* $CCDF */
        transition_frame(m, 0);
        if (m->faults) { return; }
    } while (R(0xFC) != 0u);
    R(0x35) = 0u;
}

/* $CF94: in a vertical scroll, a row ($D583, or $D674 by $25's parity
 * against $D0CA) each 8 px. */
static void scroll_rows(Mm5Machine *m)
{
    uint8_t d = (uint8_t)(R(0xFA) - R(0x45)), a, x, f6;
    if (d & 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
    R(0x10) = (uint8_t)(d & 0x0Fu);
    if (R(0x10) == 0u) { return; }
    a = (R(0x28) & 4u) ? R(0x45) : (uint8_t)(R(0x45) ^ 0xFFu);
    if ((((a & 7u) + R(0x10)) >> 3) == 0u) { return; }
    x = R(0x11);
    f6 = R(0xF6);
    if ((R(0x25) & 1u) == RD(0xD0CAu + x)) { mm5_row_queue(m); }
    else                                   { mm5_row_other(m); }
    R(0xF6) = f6;
    mm5_bankswitch(m);
    x = R(0x11);
    R(0x25) = (uint8_t)(R(0x25) + RD(0xD0C6u + x));
}

/* $CE7C: the vertical scroll, 4 px a frame, to the room above ($28 = 8) or
 * below (4); Mega Man carried 3.5 px against it. */
static void vertical_scroll(Mm5Machine *m)
{
    R(0x28) = (uint8_t)(R(0x01) >> 4);
    R(0x11) = (uint8_t)((R(0x28) & 4u) >> 2);
    R(0x25) = RD(0xD0C8u + R(0x11));
    mm5_reset_vars(m);
    {
        uint8_t f5 = R(0xF5), f6 = R(0xF6);            /* $F32D */
        R(0xF5) = 0u;
        R(0xF6) = R(0x26);
        mm5_bankswitch(m);
        mm5_room_palette(m);
        R(0xF6) = f6;
        R(0xF5) = f5;
        mm5_bankswitch(m);
    }
    if (R(0x37) == 0u || (R(0x28) & 4u)) { mm5_clear_slots(m); }
    do {                                               /* $CEA3 */
        uint8_t keep;
        if (R(0x28) & 4u) {
            unsigned b;
            R(0xFA) = (uint8_t)(R(0xFA) + 4u);
            if (R(0xFA) >= 0xF0u) { R(0xFA) = (uint8_t)(R(0xFA) + 0x10u); }
            b = R(0x0360) < 0x80u;
            R(0x0360) = (uint8_t)(R(0x0360) - 0x80u);
            {
                unsigned lo = R(0x0378);
                R(0x0378) = (uint8_t)(lo - 3u - b);
                if (lo < 3u + b) { R(0x0378) = (uint8_t)(R(0x0378) - 0x10u); }
            }
        } else {
            unsigned c;
            if (R(0xFA) < 4u) { R(0xFA) = (uint8_t)(R(0xFA) - 4u - 0x10u); }
            else              { R(0xFA) = (uint8_t)(R(0xFA) - 4u); }
            if (R(0x37) != 0u) {                       /* $1ED04F: carried up on a bubble ($0D): */
                uint8_t y;                             /* it goes with him, the rest go */
                for (y = 0x17u; y != 0u; --y) {
                    if (R(0x0300u + y) == 0x0Du) {
                        unsigned s2;
                        R(0x0570u + y) = 0u;
                        R(0x0348u + y) = R(0x0348);
                        s2 = (unsigned)R(0x0360u + y) + 0x80u;
                        R(0x0360u + y) = (uint8_t)s2;
                        R(0x0378u + y) = (uint8_t)(R(0x0378u + y) + 3u + (s2 >> 8));
                        if (R(0x0378u + y) < 0xF0u) { continue; }
                    }
                    mm5_slot_delete(m, y);
                }
            }
            c = (unsigned)R(0x0360) + 0x80u;
            R(0x0360) = (uint8_t)c;
            R(0x0378) = (uint8_t)(R(0x0378) + 3u + (c >> 8));
            if (R(0x0378) >= 0xF0u) { R(0x0378) = (uint8_t)(R(0x0378) + 0x10u); }
        }
        scroll_rows(m);                                /* $CF01 */
        keep = R(0x11);
        transition_frame(m, 0);
        if (m->faults) { return; }
        R(0x11) = keep;
        R(0x45) = R(0xFA);
    } while (R(0xFA) != 0u);
    R(0x0378) = (uint8_t)(R(0x0378) & 0xF8u);         /* $CF39 */
    if (R(0x29) & 0x20u) {
        R(0x29) = (uint8_t)(R(0x29) & 0x3Fu);
        R(0x25) = 0u;
        ++R(0x24);
        R(0x28) = 1u;
        mm5_mirroring(m, 1u);
    }
}

/* $CFF0: the stage's jumps ($A9E0: screen, way, new screen, room; $FF
 * ends) -- at this screen going this way: the room set; carry. */
static int room_jump(Mm5Machine *m)
{
    uint8_t x = 0u, y, a;
    for (;;) {
        a = RD(0xA9E0u + x);
        if (a & 0x80u) { return 0; }
        if (a == R(0x0348)) { break; }
        x = (uint8_t)(x + 4u);
    }
    if (RD(0xA9E1u + x) != R(0x01)) { return 0; }
    R(0x24) = R(0xF9) = R(0x0348) = RD(0xA9E2u + x);
    y = RD(0xA9E3u + x);
    if ((R(0x29) & 0x1Fu) >= RD(0xA9E3u + x)) {
        R(0xAC) = 2u;
        R(0x2B) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
        a = 2u;
    } else {
        R(0x2B) = 0u;
        a = 1u;
    }
    R(0xAC) = a;
    R(0x2A) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
    R(0x29) = (uint8_t)((RD(0xA950u + y) & 0xE0u) | RD(0xA9E3u + x));
    mm5_mirroring(m, 0u);
    return 1;
}

/* $CDEE: in a horizontal room at a screen's edge, the room above or below
 * that goes on from its first or last screen; 1 if the scroll starts. */
static int room_updown(Mm5Machine *m)
{
    uint8_t y;
    if (R(0xFC) != 0u) { return 0; }
    y = (uint8_t)(R(0x29) & 0x1Fu);
    if (R(0x2A) == 0u ? (RD(0xA951u + y) & R(0x01)) != 0u
                      : (R(0x2B) != 0u && R(0x2B) == R(0x2A))) {
        ++y;                                           /* $CE0C */
        if ((RD(0xA950u + y) & 0xC0u) == 0u) { return 0; }
        R(0x10) = (uint8_t)(RD(0xA950u + y) & 0xC0u);
        R(0x11) = 0u;
        R(0x12) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
        R(0x13) = 1u;
        R(0x02) = 1u;
    } else {
        uint8_t a;
        if (R(0x2A) != 0u && R(0x2B) != 0u) { return 0; }   /* the middle of the room */
        a = RD(0xA950u + y);                           /* $CE2B */
        --y;
        if (y & 0x80u) { return 0; }
        a = (uint8_t)(a & 0xC0u);
        if (a == 0u) { return 0; }
        R(0x10) = (uint8_t)(a ^ 0xC0u);
        R(0x11) = R(0x12) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
        R(0x13) = 0xFFu;
        R(0x02) = 2u;
    }
    if (!(R(0x01) & R(0x10))) { return 0; }            /* $CE4A */
    R(0x10) = y;
    R(0x29) = (uint8_t)((RD(0xA950u + y) & 0xE0u) | R(0x10));
    R(0x2B) = R(0x11);
    R(0x2A) = R(0x12);
    R(0xF9) = (uint8_t)(R(0xF9) + R(0x13));
    R(0x24) = R(0xF9);
    R(0x0348) = R(0xF9);
    R(0xAC) = R(0x02);
    mm5_mirroring(m, 0u);
    return 1;
}

/* $1ECFBF: a row ($25 of screen $24) into the queue, this nametable's or
 * the other's ($D0CA by $11), and $25 on by $D0C6. */
static void rise_row(Mm5Machine *m)
{
    uint8_t x = R(0x11), f6 = R(0xF6);
    if ((R(0x25) & 1u) == RD(0xD0CAu + x)) { mm5_row_queue(m); }
    else                                   { mm5_row_other(m); }
    R(0xF6) = f6;
    mm5_bankswitch(m);
    x = R(0x11);
    R(0x25) = (uint8_t)(R(0x25) + RD(0xD0C6u + x));
}

/* $1ECF5D: the rooms the lifts carry the view up through (Gyro Man's,
 * $D0CC by stage): the rows coming in as $FA moves ($45 its last), the
 * screens on ($D0DC the last, $D0EC the first again). */
static void rise_rows(Mm5Machine *m)
{
    uint8_t y, a;
    R(0x28) = 8u;
    R(0x11) = 0u;
    y = R(0x26);
    if (R(0x24) == RD(0xD0ECu + y)) { rise_row(m); return; }
    a = (uint8_t)(R(0xFA) - R(0x45));                  /* $1ECF94 */
    if (a & 0x80u) { a = (uint8_t)((a ^ 0xFFu) + 1u); }
    R(0x10) = (uint8_t)(a & 0x0Fu);
    if (R(0x10) != 0u) {
        a = (R(0x28) & 4u) ? R(0x45) : (uint8_t)(R(0x45) ^ 0xFFu);
        if ((uint8_t)(((a & 7u) + R(0x10)) >> 3) != 0u) { rise_row(m); }
    }
    if (!(R(0x25) & 0x80u)) { return; }
    R(0x25) = 0x1Du;
    ++R(0x24);
    y = R(0x26);
    if (R(0x24) != RD(0xD0DCu + y)) { return; }
    R(0x24) = RD(0xD0ECu + y);
    for (a = 0u; a < 0x40u; ++a) { R(0x0680u + a) = 0u; }
}

void mm5_camera_edges(Mm5Machine *m)
{
    uint8_t y;
    if (R(0xFC) != 0u) { return; }                     /* $CD10 */
    if (R(0x0330) <= 0x10u) { R(0x0330) = 0x10u; }
    else if (R(0x0330) > 0xF0u) { R(0x0330) = 0xF0u; }
    y = R(0x26);
    if (RD(0xD0CCu + y) != 0u && RD(0xD0CCu + y) == R(0x29)) { rise_rows(m); return; }
    if (R(0x0390) != 0u) { return; }
    if (R(0xAF) != 0u) {                               /* $CD3C: the gravity turned over: up falls */
        R(0x01) = 0x80u;
        if (R(0x0378) >= 8u) {
            if (R(0x0378) < 0xE8u) { return; }
            if (R(0x30) != 3u) { return; }
            R(0x01) = 0x40u;                           /* down: on a ladder */
        }
    } else {
        R(0x01) = 0x40u;                               /* $CD57: down */
        if (R(0x0378) < 0xE8u) {
            if (R(0x0378) >= 8u) { return; }
            if (R(0x37) == 0u && R(0x30) != 3u) { return; }
            R(0x01) = 0x80u;                           /* up: on a ladder */
        }
    }
    if (room_jump(m)) { vertical_scroll(m); return; }  /* $CD74 */
    if ((R(0x29) & 0xC0u) == 0u) {
        if (room_updown(m)) { vertical_scroll(m); }
        return;
    }
    if (R(0x01) & R(0x29)) {                           /* on through the vertical room */
        if (R(0x2B) == R(0x2A)) {
            R(0x29) = (uint8_t)((R(0x29) + 1u) & 0x1Fu);
            y = R(0x29);
            R(0x29) = (uint8_t)((RD(0xA950u + y) & 0xE0u) | R(0x29));
            R(0x2B) = 0u;
            R(0x2A) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
        } else {
            ++R(0x2B);
        }
        ++R(0x24);                                     /* $CD8D */
        ++R(0xF9);
        ++R(0x0348);
        R(0xAC) = 1u;
    } else {
        if (R(0x2B) == 0u) {                           /* $CDCF */
            R(0x29) = (uint8_t)((R(0x29) - 1u) & 0x1Fu);
            y = R(0x29);
            R(0x29) = (uint8_t)((RD(0xA950u + y) & 0xE0u) | R(0x29));
            R(0x2B) = R(0x2A) = (uint8_t)(RD(0xA950u + y) & 0x1Fu);
        } else {
            --R(0x2B);
        }
        --R(0x24);                                     /* $CDC1 */
        --R(0xF9);
        --R(0x0348);
        R(0xAC) = 2u;
    }
    vertical_scroll(m);
}

void mm5_camera(Mm5Machine *m)
{
    uint8_t d, hi, dir;
    int c;
    if (R(0x26) == 1u && ((R(0x29) & 0x1Fu) == 8u || (R(0x29) & 0x1Fu) == 0x0Au)) {
        unsigned s;                                    /* $1EC9EF: Wave Man's autoscroll, 3 a frame */
        if (R(0x99) == 0u) {
            R(0x78) = 0u;
            R(0x79) = 0u;
            R(0x7A) = 0x4Fu;
            R(0x9B) = 0x40u;
            R(0x99) = 4u;
        }
        s = (unsigned)R(0x0330) + 3u;
        R(0x0330) = (uint8_t)s;
        R(0x0348) = (uint8_t)(R(0x0348) + (s >> 8));
        if (R(0xFC) == 0u) {
            R(0x11) = 0u;
            if (R(0xF9) == 0x23u || R(0xF9) == 0x3Fu) { goto cab4; }
        }
        ++R(0x78);
        R(0x79) = (uint8_t)(R(0x79) + 2u);
        R(0x11) = 3u;
        goto cab4;
    }
    if (R(0x30) == 0x22u) { return; }
    if (R(0x29) & 0xC0u) { mm5_camera_edges(m); return; }
    R(0x10) = (uint8_t)(R(0x0330) - R(0xFC));
    R(0x11) = (uint8_t)(R(0x0330) - R(0x3C));
    c = R(0x0330) >= R(0x3C);
    hi = (uint8_t)(R(0x0348) - R(0x3D) - (c ? 0u : 1u));
    c = (unsigned)R(0x0348) >= (unsigned)R(0x3D) + (c ? 0u : 1u);
    if (!c) {                                          /* $CA5C: moved left */
        unsigned b;
        if (R(0x10) >= 0x81u) { mm5_camera_edges(m); return; }
        d = (uint8_t)((R(0x11) ^ 0xFFu) + 1u);
        if (d >= 8u) { d = 8u; }
        R(0x11) = d;
        b = R(0xFC) < d;
        R(0xFC) = (uint8_t)(R(0xFC) - d);
        R(0x11) = R(0xF9);
        R(0xF9) = (uint8_t)(R(0xF9) - b);
        {
            unsigned b2 = R(0x2B) < b;
            R(0x2B) = (uint8_t)(R(0x2B) - b);
            b = b2;
        }
        if (b) {                                       /* the room's first screen */
            R(0xFC) = 0u;
            R(0x2B) = 0u;
            R(0xF9) = R(0x11);
            if (R(0x0330) > 0x10u) { dir = 2u; goto columns; }
            R(0x0330) = 0x10u;
            slide_left(m);
            return;
        }
        dir = 2u;
        goto columns;
    }
    if ((hi | R(0x11)) == 0u) { mm5_camera_edges(m); return; }
    if (R(0x10) < 0x80u) { mm5_camera_edges(m); return; }    /* $CAA4 */
    if (R(0x11) > 8u) { R(0x11) = 8u; }
cab4:
    {                                                  /* $CAB4 */
        unsigned s = (unsigned)R(0xFC) + R(0x11), c2;
        R(0xFC) = (uint8_t)s;
        c2 = s >> 8;
        R(0xF9) = (uint8_t)(R(0xF9) + c2);
        R(0x2B) = (uint8_t)(R(0x2B) + c2);
    }
    if (R(0x2B) == R(0x2A)) {
        R(0xFC) = 0u;
        if (R(0x0330) > 0xF0u) {
            R(0x0330) = 0xF0u;
            R(0xFC) = 0u;
            slide_right(m);
            return;
        }
    }
    dir = 1u;
columns:                                               /* $CAE9 */
    R(0x10) = dir;
    R(0xAC) = dir;
    d = (uint8_t)(R(0xFC) - R(0x44));
    if (d & 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
    R(0x11) = d;
    if (d == 0u) { mm5_camera_edges(m); return; }
    {
        uint8_t a = (dir & 1u) ? R(0x44) : (uint8_t)(R(0x44) ^ 0xFFu);
        uint8_t y, old;
        if ((((a & 7u) + R(0x11)) >> 3) == 0u) { mm5_camera_edges(m); return; }
        old = R(0x28);
        R(0x28) = R(0x10);
        y = (uint8_t)(R(0x10) & 1u);
        if (R(0x10) == old) {
            unsigned s = (unsigned)R(0x25) + RD(0xD0C6u + y);
            int carry = (s & 0xFFu) >= 0x20u;
            R(0x25) = (uint8_t)(s & 0x1Fu);
            if (carry) { R(0x24) = (uint8_t)(R(0x24) + RD(0xD0C6u + y)); }
        } else {
            R(0x24) = (uint8_t)(R(0x24) + RD(0xD0C6u + y));
        }
        if (!(R(0x25) == 0u && R(0x26) == 5u && (R(0x24) == 0x0Bu || R(0x24) == 0x1Au))) {
            uint8_t f6 = R(0xF6);
            mm5_attr_clear(m);
            mm5_column_queue(m);
            R(0xF6) = f6;
            mm5_bankswitch(m);
        }
    }
    mm5_camera_edges(m);
}
