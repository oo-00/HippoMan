/* mm4_stage.c -- Mega Man 4's level drawing, transcribed from the fixed
 * bank ($C96E-$D2FB, $DA05-$DB39, $E682-$E80F).  See mm4_stage.h. */
#include "core/mm4_stage.h"
#include "core/mm4_objects.h"

#define RD(a)     mm4_rd(m, (uint16_t)(a))
#define WR(a, v)  mm4_wr(m, (uint16_t)(a), (uint8_t)(v))
#define R(a)      m->ram[(a) & 0x7FFu]

/* $D2CE / $D2D7: the stage's bank at $A000 ($22 | $20), and $20/$21 = the
 * screen's 64 bytes: $A900 + 64 x ($B500,y). */
void mm4_screen_ptr(Mm4Machine *m, uint8_t y, int switch_bank)
{
    unsigned v;
    if (switch_bank) {
        R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
        mm4_bankswitch(m);
    }
    v = (unsigned)RD(0xB500u + y) << 6;
    R(0x00) = (uint8_t)(v >> 8);
    R(0x20) = (uint8_t)v;
    R(0x21) = (uint8_t)(R(0x00) + 0xA9u);
}

/* $D295: the 32x32 block at $29 of the screen: $00/$01 = $A500 + 4 x id,
 * the stage's bank in first. */
static void block_ptr(Mm4Machine *m)
{
    unsigned id, v;
    uint8_t b = (uint8_t)(R(0x22) | 0x20u);
    if (b != R(0xF6)) {
        R(0xF6) = b;
        mm4_bankswitch(m);
    }
    R(0x01) = 0u;
    id = RD(((unsigned)R(0x20) | ((unsigned)R(0x21) << 8)) + R(0x29));
    v = id << 2;
    R(0x01) = (uint8_t)(v >> 8);
    R(0x00) = (uint8_t)v;
    R(0x01) = (uint8_t)(R(0x01) + 0xA5u);
}

/* $D1C5: Drill's (stage 2, its lights) class-7 tiles take palette 1 while $0670,$2A
 * says; Ring's (4) tiles 9 and $8C blanked where $0680's bits say. */
static void tile_special(Mm4Machine *m, uint8_t x, uint8_t y)
{
    if (R(0x22) == 2u) {
        if ((RD(0xA400u + y) & 0xF0u) != 0x70u) { return; }
        if ((R(0x0670u + R(0x2A)) & 0x0Fu) == 0u) { return; }
        R(0x10) = (uint8_t)((R(0x10) & 0xFCu) | 1u);
        return;
    }
    if (R(0x22) != 4u || (y != 0x09u && y != 0x8Cu)) { return; }
    R(0xE6) = 0u;
    if ((R(0x2B) & 0xC0u) == 0u) {
        R(0xE6) = (uint8_t)((R(0x2A) & 1u) << 5);      /* ROR x4 through the carry: bit 0 to bit 5 (P5) */
    }
    {
        uint8_t a = (uint8_t)(R(0x29) >> 1);
        R(0xE7) = (uint8_t)(a & 0xFCu);
        R(0xE7) = (uint8_t)(((a >> 1) & 1u) | R(0xE7));
        R(0xE7) = (uint8_t)((R(0x02) & 2u) | R(0xE6) | R(0xE7));
        R(0xE6) = (uint8_t)(R(0x29) << 1);
        R(0xE6) = RD(0xFCBFu + (((R(0x02) & 1u) | R(0xE6)) & 7u));
        if ((R(0x0680u + R(0xE7)) & R(0xE6)) == 0u) { return; }
    }
    R(0x06C0u + x) = 0u;
    R(0x06C1u + x) = 0u;
    R(0x06C4u + x) = 0u;
    R(0x06C5u + x) = 0u;
}

/* $D24B: in rooms $0C-$10 of a $F0 = 4 stage, tiles its list names blanked
 * where $0680's bits say (blocks already broken). */
static void tile_broken(Mm4Machine *m)
{
    uint8_t y = R(0x2A), x;
    if (R(0xF0) != 4u || y < 0x0Cu || y >= 0x11u) { return; }
    x = RD(0xE566u + y);
    for (;;) {
        uint8_t a = RD(0xE577u + x);
        if (a & 0x80u) { return; }
        if (a == R(0x29)) { break; }
        x = (uint8_t)(x + 2u);
    }
    {
        uint8_t a = (uint8_t)(RD(0xE578u + x) | R(0x02));
        if ((R(0x0680u + (a >> 3)) & RD(0xFCBFu + (a & 7u))) == 0u) { return; }
    }
    x = RD(0xD2BAu + R(0x02));
    R(0x06C0u + x) = 0u;
    R(0x06C1u + x) = 0u;
    R(0x06C4u + x) = 0u;
    R(0x06C5u + x) = 0u;
}

/* $D17F: block $29's four 16x16 tiles into $06C0-$06CF (tile ids from
 * $A000-$A300), their palettes into $10 (2 bits each, TL first). */
void mm4_block_tiles(Mm4Machine *m)
{
    block_ptr(m);
    R(0x02) = 3u;
    R(0x10) = 0u;
    for (;;) {
        uint8_t k = R(0x02), x = RD(0xD2BAu + k);
        uint8_t y = RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + k);
        R(0x06C0u + x) = RD(0xA000u + y);
        R(0x06C1u + x) = RD(0xA100u + y);
        R(0x06C4u + x) = RD(0xA200u + y);
        R(0x06C5u + x) = RD(0xA300u + y);
        R(0x10) = (uint8_t)((RD(0xA400u + y) & 3u) | R(0x10));
        tile_special(m, x, y);
        tile_broken(m);
        if ((int8_t)--R(0x02) < 0) { return; }
        R(0x10) = (uint8_t)(R(0x10) << 2);
    }
}

/* $CFB1: column $24 (0-31, 8 pixels) of room $2A's screen into the NMI's
 * vertical queue ($0780: 30 tiles down, then the attribute bytes it
 * touches), $1A set. */
void mm4_draw_column(Mm4Machine *m)
{
    mm4_screen_ptr(m, R(0x2A), 1);
    R(0x0780) = 0x20u;
    R(0x0781) = R(0x24);
    R(0x29) = (uint8_t)(R(0x24) >> 2);
    R(0x0782) = 0x1Du;
    R(0x03) = 0u;
    R(0x04) = 0u;
    R(0x05) = (uint8_t)(R(0x24) & 3u);
    for (;;) {
        uint8_t x, y;
        mm4_block_tiles(m);
        x = R(0x03);
        y = R(0x05);
        R(0x0783u + x) = R(0x06C0u + y);
        R(0x0784u + x) = R(0x06C4u + y);
        if (R(0x29) < 0x38u) {
            R(0x0785u + x) = R(0x06C8u + y);
            R(0x0786u + x) = R(0x06CCu + y);
            R(0x03) = (uint8_t)(x + 4u);
        }
        if (R(0x05) & 1u) {                            /* odd columns: the attribute byte too */
            uint8_t h = (uint8_t)(R(0x05) >> 1), a;
            x = R(0x29);
            R(0x00) = (uint8_t)(R(0x0640u + x) & RD(0xD04Eu + h));
            a = (uint8_t)((R(0x10) & RD(0xD050u + h)) | R(0x00));
            R(0x0640u + x) = a;
            x = R(0x04);
            R(0x07A4u + x) = a;
            R(0x07A1u + x) = 0x23u;
            R(0x07A2u + x) = (uint8_t)(0xC0u | R(0x29));
            R(0x07A3u + x) = 0u;
            R(0x04) = (uint8_t)(x + 4u);
        }
        R(0x29) = (uint8_t)(R(0x29) + 8u);
        if (R(0x29) >= 0x40u) { break; }
    }
    /* ADC with the CMP's carry set: $21 + $04 */
    R(0x0780u + (uint8_t)(0x21u + R(0x04))) = 0xFFu;
    R(0x1A) = 0xFFu;
}

/* $DA05: CHR set X uploaded to the pattern tables with rendering off --
 * its sprite palettes ($0618-$061F) first, unless it has none -- from the
 * banks its list names, 256 bytes a page (bank $28's lists). */
void mm4_chr_upload(Mm4Machine *m, uint8_t x)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6), y;
    unsigned lst;
    R(0xF6) = 0x28u;
    mm4_bankswitch(m);
    WR(0x2000, R(0xFF) & 0xFEu);
    R(0x02) = RD(0xB800u + x);
    R(0x03) = RD(0xB870u + x);
    lst = (unsigned)R(0x02) | ((unsigned)R(0x03) << 8);
    y = 0u;
    for (;;) {
        uint8_t a = RD(lst + y);
        if (a & 0x80u) { ++y; break; }
        R(0x0618u + y) = a;
        R(0x0638u + y) = a;
        ++y;
        if (y == 8u) { R(0x18) = 0xFFu; break; }
    }
    for (;;) {
        uint8_t bank, a;
        R(0xF6) = 0x28u;
        mm4_bankswitch(m);
        bank = RD(lst + y);
        if (bank & 0x80u) { break; }
        ++y;
        R(0x04) = RD(lst + y);                        /* pages */
        ++y;
        R(0x06) = RD(lst + y);                        /* source page */
        R(0x05) = 0u;
        ++y;
        (void)RD(0x2002);
        WR(0x2006, RD(lst + y));                      /* destination page */
        WR(0x2006, 0u);
        R(0x07) = y;
        R(0xF5) = bank;
        R(0xF6) = (uint8_t)(bank + 1u);
        mm4_bankswitch(m);
        do {
            unsigned src = (unsigned)R(0x05) | ((unsigned)R(0x06) << 8), i;
            mm4_lag(m, MM4_LAG_CHR, R(0x04));               /* an NMI here, when the ROM's upload overran one */
            for (i = 0u; i < 256u; ++i) { WR(0x2007, RD(src + i)); }
            ++R(0x06);
            a = --R(0x04);
        } while (a != 0u);
        mm4_lag(m, MM4_LAG_CHR, 0xFFu);               /* (P6) an NMI in the bank switch after its pages: cFF */
        y = (uint8_t)(R(0x07) + 1u);
    }
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm4_bankswitch(m);
}

/* ---- the CHR streaming ($DA8B-$DB39) ----------------------------------------- */

#define PTR(lo)   ((unsigned)R(lo) | ((unsigned)R((lo) + 1u) << 8))

/* $DA8B: CHR stream A begun (bank $29's lists $B800/$B860 -> $52/$53): its
 * sprite palettes (up to 8, $80 ends) into $0618/$0638, $51 = the list's
 * index past them, $55 = 0 (no pages under way).  Bank $29 stays in. */
void mm4_chr_stream_begin(Mm4Machine *m, uint8_t a)
{
    uint8_t y;
    R(0x50) = a;
    R(0xF6) = 0x29u;
    mm4_bankswitch(m);
    R(0x52) = RD(0xB800u + a);
    R(0x53) = RD(0xB860u + a);
    y = 0u;
    R(0x51) = 0u;
    R(0x55) = 0u;
    for (;;) {
        uint8_t v;
        ++R(0x51);
        v = RD(PTR(0x52) + y);
        if (v & 0x80u) { return; }
        R(0x0618u + y) = v;
        R(0x0638u + y) = v;
        ++y;
        if (y == 8u) { break; }
    }
    R(0x18) = 0xFFu;
}

/* $DABB: unless the NMI's queues are busy ($19/$1A), the next 48 bytes
 * (at most) of the stream into the NMI's horizontal queue ($0780: PPU
 * address, count, bytes), a new entry of the list ($54 bank, $55 pages of
 * 16, $57 source page, $59 PPU page) taken when the last is done.  Leaves
 * $F5 = $54, $F6 = $54 + 1 (or $29 at the list's end). */
void mm4_chr_stream_step(Mm4Machine *m)
{
    uint8_t y;
    if ((R(0x19) | R(0x1A)) != 0u) { return; }
    if (R(0x55) == 0u) {
        uint8_t a;
        R(0xF6) = 0x29u;
        mm4_bankswitch(m);
        y = R(0x51);
        a = RD(PTR(0x52) + y);
        if (a & 0x80u) { return; }
        R(0x54) = a;
        ++y;
        R(0x55) = RD(PTR(0x52) + y);
        ++y;
        R(0x56) = 0u;
        R(0x58) = 0u;
        R(0x57) = RD(PTR(0x52) + y);
        ++y;
        R(0x59) = RD(PTR(0x52) + y);
        ++y;
        R(0x51) = y;
    }
    /* $DAEC */
    R(0x0780) = R(0x59);
    R(0x0781) = R(0x58);
    R(0xF5) = R(0x54);
    R(0xF6) = (uint8_t)(R(0x54) + 1u);
    mm4_bankswitch(m);
    y = 0u;
    for (;;) {
        R(0x0783u + y) = RD(PTR(0x56) + y);
        ++y;
        if ((y & 0x0Fu) != 0u) { continue; }
        if (--R(0x55) == 0u) { break; }
        if (y == 0x30u) { break; }
    }
    /* $DB16 */
    R(0x0783u + y) = 0xFFu;
    {
        unsigned s = (unsigned)R(0x56) + y;
        R(0x56) = (uint8_t)s;
        R(0x57) = (uint8_t)(R(0x57) + (s >> 8));
        s = (unsigned)R(0x58) + y;
        R(0x58) = (uint8_t)s;
        R(0x59) = (uint8_t)(R(0x59) + (s >> 8));
    }
    --y;
    R(0x0782) = y;
    R(0x19) = y;
}

/* ---- the boss shutter ($E682 / $E751) ------------------------------------------ */

/* The shutter's frames: 4 frames a step ($95 counted). */
static void shutter_wait(Mm4Machine *m)
{
    do {
        R(0x9A) = 0u;
        mm4_thread_wait(m);
        ++R(0x9A);
        ++R(0x95);
    } while ((R(0x95) & 3u) != 0u);
}

/* $E682: the shutter at $B570.. closes, four 16x16 tiles, bottom up (two
 * 8-px columns, $0780 and $0785; the attribute bits from $B578 into $0640
 * and $078A), a step each four frames, sound $2C. */
void mm4_shutter_close(Mm4Machine *m)
{
    uint8_t y;
    R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
    mm4_bankswitch(m);
    R(0x95) = 0u;
    R(0x0780) = RD(0xB570);
    R(0x0785) = RD(0xB570);
    R(0x0781) = RD(0xB571);
    R(0x0786) = (uint8_t)(RD(0xB571) | 0x20u);
    R(0x0782) = 1u;
    R(0x0787) = 1u;
    R(0x078A) = 0x23u;
    R(0x03) = RD(0xB576);
    R(0x078B) = (uint8_t)(R(0x03) | 0xC0u);
    R(0x04) = RD(0xB577);
    R(0x078C) = 0u;
    mm4_sfx(m, 0x2Cu);
    R(0x02) = 4u;
    y = 0u;
    for (;;) {
        uint8_t x = RD(0xB572u + y), a;
        R(0x0783) = RD(0xA000u + x);
        R(0x0784) = RD(0xA100u + x);
        R(0x0788) = RD(0xA200u + x);
        R(0x0789) = RD(0xA300u + x);
        R(0x05) = RD(0xE810u + R(0x04));
        a = (uint8_t)((R(0x0640u + R(0x03)) & R(0x05)) | RD(0xB578u + y));
        R(0x078D) = a;
        R(0x0640u + R(0x03)) = a;
        R(0x078E) = 0xFFu;
        R(0x19) = 0xFFu;
        shutter_wait(m);
        ++y;
        if (--R(0x02) == 0u) { return; }
        {
            unsigned d = (unsigned)R(0x0781) - 0x40u;
            uint8_t hi = (uint8_t)(R(0x0780) - ((d >> 8) & 1u));
            R(0x0781) = (uint8_t)d;
            R(0x0786) = (uint8_t)(R(0x0781) | 0x20u);
            R(0x0780) = hi;
            R(0x0785) = hi;
        }
        R(0x04) ^= 2u;
        if (R(0x04) == 3u) {
            R(0x03) = (uint8_t)(R(0x03) - 8u);
            R(0x078B) = (uint8_t)(R(0x03) | 0xC0u);
        }
    }
}

/* $E751: the shutter at $B57C.. opens: four tiles' right halves ($A100,
 * $A300), top down, the attributes from $B584, sound $2C. */
void mm4_shutter_open(Mm4Machine *m)
{
    uint8_t y;
    R(0xF6) = (uint8_t)(R(0x22) | 0x20u);
    mm4_bankswitch(m);
    R(0x0780) = RD(0xB57C);
    R(0x0784) = RD(0xB57C);
    R(0x0781) = RD(0xB57D);
    R(0x0785) = (uint8_t)(RD(0xB57D) | 0x20u);
    R(0x0782) = 0u;
    R(0x0786) = 0u;
    R(0x95) = 0u;
    R(0x0788) = 0x23u;
    R(0x03) = RD(0xB582);
    R(0x0789) = (uint8_t)(R(0x03) | 0xC0u);
    R(0x04) = RD(0xB583);
    R(0x078A) = 0u;
    mm4_sfx(m, 0x2Cu);
    R(0x02) = 4u;
    y = 0u;
    for (;;) {
        uint8_t x = RD(0xB57Eu + y), a;
        R(0x0783) = RD(0xA100u + x);
        R(0x0787) = RD(0xA300u + x);
        R(0x05) = RD(0xE810u + R(0x04));
        a = (uint8_t)((R(0x0640u + R(0x03)) & R(0x05)) | RD(0xB584u + y));
        R(0x078B) = a;
        R(0x0640u + R(0x03)) = a;
        R(0x078C) = 0xFFu;
        R(0x19) = 0xFFu;
        shutter_wait(m);
        ++y;
        if (--R(0x02) == 0u) { return; }
        {
            unsigned s = (unsigned)R(0x0781) + 0x40u;
            uint8_t hi = (uint8_t)(R(0x0780) + (s >> 8));
            R(0x0781) = (uint8_t)s;
            R(0x0785) = (uint8_t)(R(0x0781) | 0x20u);
            R(0x0780) = hi;
            R(0x0784) = hi;
        }
        R(0x04) ^= 2u;
        if (R(0x04) == 0u) {
            R(0x03) = (uint8_t)(R(0x03) + 8u);
            R(0x0789) = (uint8_t)(R(0x03) | 0xC0u);
        }
    }
}

/* ---- the row draws ($D052-$D17E) ----------------------------------------------- */

/* $D052: row $24 (8 px, 0-29 of the screen) of room $2A into both
 * horizontal queues: $0780 the left name table, $07D0 the right (its
 * attribute row $07A3/$07F3 too); the right table's last tile from room
 * $2A + 1.  The queue a vertical scroll's direction ($23) takes ends. */
void mm4_row_draw(Mm4Machine *m)
{
    uint8_t x, y;
    mm4_screen_ptr(m, R(0x2A), 1);
    R(0x29) = (uint8_t)((R(0x24) & 0x1Cu) << 1);
    R(0x03) = 0u;
    R(0x06) = 0u;
    x = (uint8_t)(R(0x24) & 3u);
    y = (uint8_t)(x ^ 1u);
    R(0x04) = RD(0xD173u + x);
    R(0x05) = RD(0xD173u + y);
    y = (uint8_t)(R(0x24) >> 2);
    R(0x0780) = RD(0xD2C6u + y);
    R(0x07D0) = RD(0xD2C6u + y);
    R(0x0781) = (uint8_t)(RD(0xD2BEu + y) | RD(0xD177u + x));
    R(0x07D1) = R(0x0781);
    R(0x0782) = 0x1Fu;
    R(0x07D2) = 0x1Fu;
    R(0x07A3) = 0x23u;
    R(0x07F3) = 0x23u;
    R(0x07A4) = (uint8_t)(0xC0u | R(0x29));
    R(0x07F4) = R(0x07A4);
    R(0x07A5) = 7u;
    R(0x07F5) = 7u;
    do {
        uint8_t s4, s5, a;
        mm4_block_tiles(m);                            /* $D0B2 */
        R(0x07) = 4u;
        s4 = R(0x04);
        s5 = R(0x05);
        do {
            x = R(0x03);
            R(0x0783u + x) = R(0x06C0u + R(0x04));
            R(0x07D3u + x) = R(0x06C0u + R(0x05));
            ++R(0x03);
            ++R(0x04);
            ++R(0x05);
        } while (--R(0x07) != 0u);
        R(0x05) = s5;
        R(0x04) = s4;
        y = (uint8_t)((R(0x24) & 3u) >> 1);
        x = R(0x29);
        R(0x00) = (uint8_t)(R(0x0640u + x) & RD(0xD16Fu + y));
        a = (uint8_t)((R(0x10) & RD(0xD171u + y)) | R(0x00));
        R(0x0640u + x) = a;
        x = R(0x06);
        R(0x07A6u + x) = a;
        R(0x07F6u + x) = a;
        ++R(0x06);
        ++R(0x29);
    } while ((R(0x29) & 7u) != 0u);
    R(0x29) = (uint8_t)((R(0x29) - 1u) & 0x38u);
    mm4_screen_ptr(m, (uint8_t)(R(0x2A) + 1u), 1);
    mm4_block_tiles(m);
    R(0x0783) = R(0x06C0u + R(0x04));
    R(0x07D3) = R(0x06C0u + R(0x05));
    x = (uint8_t)((R(0x23) & 4u) >> 2);
    y = RD(0xD17Bu + x);
    R(0x0780u + y) = 0xFFu;
    R(0x19) = 0xFFu;
    R(0x07D0u + y) = 0xFFu;
}

/* $D143: the right table's row ($07D0, drawn by $D052 a row before) moved
 * into $0780 for the other name table, ended for the other direction. */
void mm4_row_draw_other(Mm4Machine *m)
{
    int y;
    uint8_t x;
    for (y = 0x2E; y >= 0; --y) { R(0x0780u + (unsigned)y) = R(0x07D0u + (unsigned)y); }
    R(0x0781) ^= 0x20u;
    R(0x07A3) = 0x23u;
    x = (uint8_t)(((R(0x23) & 4u) >> 2) ^ 1u);
    y = RD(0xD17Bu + x);
    R(0x0780u + (unsigned)y) = 0xFFu;
    R(0x19) = 0xFFu;
}

/* ---- the camera ($C96E-$CFB0) ------------------------------------------------- */

/* $CE97: in a vertical scroll, a row ($D052 or $D143 by $24's parity
 * against $CC01,$11) when $FA has crossed an 8-px row since $26; $24
 * stepped by $CBFD,$11. */
static void scroll_rows(Mm4Machine *m)
{
    uint8_t a = (uint8_t)(R(0xFA) - R(0x26)), x;
    if (a & 0x80u) { a = (uint8_t)(~a + 1u); }
    a &= 0x0Fu;
    R(0x10) = a;
    if (a == 0u) { return; }
    a = (R(0x23) & 4u) ? R(0x26) : (uint8_t)~R(0x26);
    a = (uint8_t)((uint8_t)((a & 7u) + R(0x10)) >> 3);
    if (a == 0u) { return; }
    x = R(0x11);
    if ((R(0x24) & 1u) == RD(0xCC01u + x)) {
        mm4_row_draw(m);
    } else {
        mm4_row_draw_other(m);
    }
    x = R(0x11);
    R(0x24) = (uint8_t)(R(0x24) + RD(0xCBFDu + x));
}

/* $CEE1: a room entered: its palettes ($B550 -> $B590 x 20; $0620 and,
 * unless the screen is fading ($0135), $0600; the four animation ids
 * $B5A0 into $06F0, their timers reset), the room's state cleared, the
 * stage's special cases for $EF, then the room's CHR stream ($B560) begun
 * ($DA8B). */
void mm4_room_enter(Mm4Machine *m)
{
    uint8_t y = (uint8_t)(R(0x2B) & 0x0Fu), a, chr;
    chr = RD(0xB560u + y);
    a = RD(0xB550u + y);
    if (a != 0u) {
        uint8_t x, c;
        a = (uint8_t)(a << 2);
        R(0x00) = a;
        c = (uint8_t)((a >> 6) & 1u);                  /* the second ASL's carry */
        y = (uint8_t)((uint8_t)(a << 2) + R(0x00) + c);
        for (x = 0u; x < 0x10u; ++x, ++y) {
            R(0x0620u + x) = RD(0xB590u + y);
            if (R(0x0135) == 0u) { R(0x0600u + x) = RD(0xB590u + y); }
            if (x < 4u) {
                a = RD(0xB5A0u + y);
                if (a != R(0x06F0u + x)) {
                    R(0x06F0u + x) = a;
                    R(0x06F4u + x) = 0u;
                    R(0x06F8u + x) = 0u;
                }
            }
        }
    }
    /* $CF28 */
    R(0x0610) = R(0x0600);
    R(0x0630) = R(0x0600);
    R(0x18) = 0xFFu;
    R(0x0120) = 0u;
    R(0x0121) = 0u;
    R(0x0122) = 0u;
    R(0x0123) = 0u;
    R(0x3E) = 0u;
    R(0xFD) = 0u;
    R(0xFA) = 0u;
    R(0x013C) = 0u;
    R(0x013D) = 0u;
    R(0x013A) = 0u;
    R(0xBF) = 0u;
    R(0x04C8) = 0u;
    for (a = 0u; a < 0x40u; ++a) { R(0x0680u + a) = 0u; }
    R(0xF0) = 0u;
    R(0x1C) = 0u;
    R(0xF1) = 0x88u;
    if (R(0x22) == 8u || (R(0x22) == 3u && R(0xF9) >= 0x0Cu)) { R(0xEF) = 0u; }
    if (R(0x22) == 1u) {
        R(0xEF) = RD(0xCFA1u + (R(0x2B) & 0x0Fu));
    } else if (R(0x22) == 3u && (R(0x2B) & 0x0Fu) == 3u) {
        R(0xEF) = 0u;
    }
    mm4_chr_stream_begin(m, chr);
}

/* $CBB8 / $CE48: a frame of a room change: the CHR stream stepped, the
 * sprites drawn (from $97 = 4, $F6 kept across $DB3A), Mega Man ($0300)
 * kept alive, a frame waited. */
static void change_frame(Mm4Machine *m)
{
    uint8_t f6;
    mm4_chr_stream_step(m);
    R(0x97) = 4u;
    mm4_clear_oam(m);
    f6 = R(0xF6);
    mm4_lag(m, MM4_LAG_DRAW, 0xFEu);                  /* an NMI in the logic: taken as the draw begins */
    mm4_draw_sprites(m);
    R(0xF6) = f6;
    mm4_bankswitch(m);
    R(0x0300) = 1u;
    R(0x9A) = 0u;
    mm4_thread_wait(m);
    ++R(0x9A);
}

/* $CDD5: the vertical scroll into the room above ($23 = 8) or below (4):
 * $FA 2 px a frame through the 240-px screen, Mega Man ($0378/$0360)
 * carried 1.75 px the other way, rows drawn ($CE97) and the CHR stream
 * stepped, until $FA is back at 0.  Into a horizontal room ($2B bit 5):
 * its first column next. */
static void vertical_scroll(Mm4Machine *m)
{
    uint8_t x;
    R(0x11) = (uint8_t)((R(0x23) & 4u) >> 2);
    x = R(0x11);
    R(0x24) = RD(0xCBFFu + x);
    mm4_room_enter(m);
    mm4_clear_slots(m);
    R(0x013E) = 0u;
    do {
        if (R(0x23) & 4u) {                           /* down */
            unsigned s;
            uint8_t a = (uint8_t)(R(0xFA) + 2u);
            if (a >= 0xF0u) { a = (uint8_t)(a + 0x10u); }   /* ADC #$0F, the CMP's carry set */
            R(0xFA) = a;
            s = (unsigned)R(0x0360) - 0xC0u;
            R(0x0360) = (uint8_t)s;
            s = (unsigned)R(0x0378) - 1u - ((s >> 8) & 1u);
            R(0x0378) = (uint8_t)s;
            if (s & 0x100u) { R(0x0378) = (uint8_t)(R(0x0378) - 0x10u); }  /* SBC #$0F, carry clear */
        } else {                                      /* up */
            unsigned s = (unsigned)R(0xFA) - 2u;
            R(0xFA) = (uint8_t)s;
            if (s & 0x100u) { R(0xFA) = (uint8_t)(R(0xFA) - 0x10u); }
            s = (unsigned)R(0x0360) + 0xC0u;
            R(0x0360) = (uint8_t)s;
            s = (unsigned)R(0x0378) + 1u + (s >> 8);
            R(0x0378) = (uint8_t)s;
            if (R(0x0378) >= 0xF0u) { R(0x0378) = (uint8_t)(R(0x0378) + 0x10u); }
        }
        /* $CE45 */
        scroll_rows(m);
        {
            uint8_t s11 = R(0x11);
            change_frame(m);
            R(0x11) = s11;
        }
        R(0x26) = R(0xFA);
    } while (R(0xFA) != 0u);
    if (R(0x2B) & 0x20u) {
        R(0x2B) &= 0x2Fu;
        R(0x24) = 0u;
        ++R(0x2A);
        R(0x23) = 1u;
        WR(0xA000, 1u);
    }
}

/* $CCD0: a door out of this screen ($F9) in the direction $01 (4 down, 8
 * up; the list at $B540: screen, directions << 4, room, screen to), the
 * scroll into it.  Returns 0 when there is none. */
static int room_door(Mm4Machine *m)
{
    uint8_t y = 0u, x, a;
    for (;;) {
        a = RD(0xB540u + y);
        if (a & 0x80u) { return 0; }
        if (a == R(0xF9)) { break; }
        y = (uint8_t)(y + 4u);
        if (y == 0u) { break; }
    }
    /* $CCE1 */
    if (((uint8_t)(R(0x01) << 4) & RD(0xB541u + y)) == 0u) { return 0; }
    x = RD(0xB542u + y);
    a = RD(0xB530u + x);
    R(0x2B) = (uint8_t)((a & 0xF0u) | RD(0xB542u + y));
    R(0x2D) = (uint8_t)(a & 0x0Fu);
    R(0x2E) = 0u;
    x = RD(0xB543u + y);
    R(0x2A) = x;
    R(0xF9) = x;
    R(0x0348) = x;
    R(0x9E) = RD(0xB300u + x);
    R(0x9F) = R(0x9E);
    R(0x2F) = 1u;
    R(0x23) = R(0x01);
    WR(0xA000, 0u);
    vertical_scroll(m);
    return 1;
}

/* $CD24: in a horizontal room, at its first or last screen, the next or
 * previous room ($B530) when it is vertical the way Mega Man goes ($01),
 * else a door ($CCD0). */
static void horizontal_exit(Mm4Machine *m)
{
    uint8_t y;
    if (R(0xFC) != 0u) { return; }
    y = (uint8_t)(R(0x2B) & 0x0Fu);
    if (R(0x2D) == 0u) {
        if (((RD(0xB531u + y) >> 4) & R(0x01)) != 0u) { goto cd46; }
        goto cd65;
    }
    if (R(0x2E) == 0u) { goto cd65; }
    if (R(0x2E) != R(0x2D)) { return; }
cd46:
    ++y;
    {
        uint8_t a = (uint8_t)(RD(0xB530u + y) & 0xC0u);
        if (a == 0u) { (void)room_door(m); return; }
        R(0x10) = a;
    }
    R(0x11) = 0u;
    R(0x12) = (uint8_t)(RD(0xB530u + y) & 0x0Fu);
    R(0x13) = 1u;
    R(0x02) = 1u;
    goto cd92;
cd65:
    {
        uint8_t a = RD(0xB530u + y);
        --y;
        if (y & 0x80u) { return; }
        if ((a & 0xC0u) == 0u && (RD(0xB530u + y) & 0x20u) != 0u) { (void)room_door(m); return; }
        /* $CD76 */
        a = (uint8_t)(RD(0xB530u + y) & 0xC0u);
        if (a == 0u) { (void)room_door(m); return; }
        R(0x10) = (uint8_t)(a ^ 0xC0u);
        R(0x11) = (uint8_t)(RD(0xB530u + y) & 0x0Fu);
        R(0x12) = R(0x11);
        R(0x13) = 0xFFu;
        R(0x02) = 2u;
    }
cd92:
    {
        uint8_t a = (uint8_t)(R(0x01) & 0x0Cu);
        if (a == 0u) { return; }
        R(0x00) = a;
        if (((uint8_t)(a << 4) & R(0x10)) == 0u) { (void)room_door(m); return; }
    }
    /* $CDA5 */
    R(0x10) = y;
    R(0x2B) = (uint8_t)((RD(0xB530u + y) & 0xF0u) | R(0x10));
    R(0x2E) = R(0x11);
    R(0x2D) = R(0x12);
    R(0xF9) = (uint8_t)(R(0xF9) + R(0x13));
    R(0x2A) = R(0xF9);
    R(0x0348) = R(0xF9);
    R(0x23) = R(0x00);
    R(0x2F) = R(0x02);
    WR(0xA000, 0u);
    vertical_scroll(m);
}

/* $CC13: Mega Man kept 16 px from the screen's edges while the camera
 * rests; at the bottom ($0378 >= $E8) or, climbing ($30 = 3), the top
 * (< 8): the next screen of a vertical room ($CC4F), the room after or
 * before it, or the way out of a horizontal room ($CD24). */
static void screen_edges(Mm4Machine *m)
{
    uint8_t a;
    if (R(0xFC) == 0u) {
        if (R(0x0330) <= 0x10u) {
            R(0x0330) = 0x10u;
        } else if (R(0x0330) > 0xF0u) {
            R(0x0330) = 0xF0u;
        }
    }
    /* $CC28 */
    if (R(0x0390) != 0u) { return; }
    R(0x01) = 4u;
    a = R(0x0378);
    if (a < 0xE8u) {
        if (a >= 8u) { return; }
        if (R(0x30) != 3u) { return; }
        R(0x01) = 8u;
    }
    /* $CC46 */
    if ((R(0x2B) & 0xC0u) == 0u) { horizontal_exit(m); return; }
    a = (uint8_t)(R(0x01) & 0x0Cu);
    if (a == 0u) { return; }
    R(0x00) = a;
    if (((uint8_t)(a << 4) & R(0x2B)) != 0u) {         /* onward through the room */
        if (R(0x2E) == R(0x2D)) {                      /* $CC79: the next room */
            uint8_t y;
            R(0x2B) = (uint8_t)((R(0x2B) + 1u) & 0x0Fu);
            y = R(0x2B);
            R(0x2B) = (uint8_t)((RD(0xB530u + y) & 0xF0u) | R(0x2B));
            R(0x2E) = 0u;
            R(0x2D) = (uint8_t)(RD(0xB530u + y) & 0x0Fu);
        } else {
            ++R(0x2E);
        }
        /* $CC67 */
        ++R(0x2A);
        ++R(0xF9);
        ++R(0x0348);
        R(0x23) = R(0x00);
        R(0x2F) = 1u;
    } else {                                           /* back */
        if (R(0x2E) == 0u) {                           /* $CCB1: the room before */
            uint8_t y;
            R(0x2B) = (uint8_t)((R(0x2B) - 1u) & 0x0Fu);
            y = R(0x2B);
            R(0x2B) = (uint8_t)((RD(0xB530u + y) & 0xF0u) | R(0x2B));
            R(0x2E) = (uint8_t)(RD(0xB530u + y) & 0x0Fu);
            R(0x2D) = R(0x2E);
        } else {
            --R(0x2E);
        }
        /* $CC9F */
        --R(0x2A);
        --R(0xF9);
        --R(0x0348);
        R(0x23) = R(0x00);
        R(0x2F) = 2u;
    }
    vertical_scroll(m);
}

/* $CAFF: the camera at the room's end: into the next room ($B531: $20 =
 * horizontal onward; else a door, $CACF), its shutter closed first when
 * it is a boss room ($10), then the slide: 2 px a frame for 256, Mega Man
 * carried 0.5 px a frame, columns drawn, the CHR stream stepped; the
 * shutter behind opened after (unless $CC03,$22 says this screen). */
static void room_end(Mm4Machine *m)
{
    uint8_t y = (uint8_t)(R(0x2B) & 0x0Fu);
    if (R(0x30) == 4u && (RD(0xB531u + y) & 0x10u) != 0u) { screen_edges(m); return; }
    if ((RD(0xB531u + y) & 0xE0u) == 0x20u) {
        ++y;
    } else {
        /* $CACF: a door */
        uint8_t x = 0u;
        for (;;) {
            uint8_t a = RD(0xB540u + x);
            if (a & 0x80u) { screen_edges(m); return; }
            if (a == R(0xF9)) { break; }
            x = (uint8_t)(x + 4u);
            if (x == 0u) { break; }
        }
        if ((RD(0xB541u + x) & 0x20u) == 0u) { screen_edges(m); return; }
        y = RD(0xB543u + x);
        R(0x2A) = y;
        R(0x9E) = RD(0xB300u + y);
        R(0x9F) = R(0x9E);
        --y;
        R(0xF9) = y;
        R(0x0348) = y;
        y = RD(0xB542u + x);
    }
    /* $CB1B */
    R(0x00) = y;
    R(0x2B) = (uint8_t)((RD(0xB530u + y) & 0x30u) | R(0x00));
    R(0x2D) = (uint8_t)(RD(0xB530u + y) & 0x0Fu);
    R(0x2E) = 0u;
    R(0x23) = 1u;
    R(0x2F) = 1u;
    y = (uint8_t)(R(0x2B) & 0x0Fu);
    if (RD(0xB530u + y) & 0x10u) {
        if ((R(0x0135) & 0x7Fu) != 0u) {
            R(0x0136) = 0u;
            R(0x0137) = 0x30u;
            R(0x0135) = 0x80u;
        }
        R(0x0528) &= 0xDFu;
        R(0xEF) = 0u;
        mm4_shutter_close(m);
    }
    mm4_room_enter(m);
    mm4_clear_slots(m);
    do {
        unsigned s;
        uint8_t d;
        /* $CB6E */
        s = (unsigned)R(0xFC) + 2u;
        R(0xFC) = (uint8_t)s;
        R(0xF9) = (uint8_t)(R(0xF9) + (s >> 8));
        s = (unsigned)R(0x0318) + 0x80u;
        R(0x0318) = (uint8_t)s;
        s = (unsigned)R(0x0330) + (s >> 8);
        R(0x0330) = (uint8_t)s;
        R(0x0348) = (uint8_t)(R(0x0348) + (s >> 8));
        d = (uint8_t)(R(0xFC) - R(0x25));
        R(0x11) = d;
        if (d != 0u && ((uint8_t)((R(0x25) & 7u) + d) >> 3) != 0u) {
            R(0x24) = (uint8_t)((R(0x24) + 1u) & 0x1Fu);
            if (R(0x24) == 0u) { ++R(0x2A); }
            mm4_draw_column(m);
        }
        /* $CBB8 */
        {
            /* $DABB, then $25 = $FC before the frame */
            uint8_t f6;
            mm4_chr_stream_step(m);
            R(0x25) = R(0xFC);
            R(0x97) = 4u;
            mm4_clear_oam(m);
            f6 = R(0xF6);
            mm4_lag(m, MM4_LAG_DRAW, 0xFEu);
            mm4_draw_sprites(m);
            R(0xF6) = f6;
            mm4_bankswitch(m);
            R(0x0300) = 1u;
            R(0x9A) = 0u;
            mm4_thread_wait(m);
            ++R(0x9A);
        }
    } while (R(0xFC) != 0u);
    y = (uint8_t)(R(0x2B) & 0x0Fu);
    if ((RD(0xB530u + y) & 0x10u) != 0u && RD(0xCC03u + R(0x22)) != R(0xF9)) {
        mm4_shutter_open(m);
    }
}

/* $C96E: the camera, once a frame (the stage's bank at $A000).  In a
 * horizontal room ($2B bits 6-7 clear): $FC follows Mega Man ($0330, the
 * dead zone $27/$28) at most 8 px a frame, a column drawn ($CFB1) as each
 * 8-px column comes in; at the room's last screen ($2E = $2D) the room's
 * end ($CAFF).  Gyro's stage ($22 = $0A) scrolls on its own every other
 * frame.  Then the screen's edges ($CC13). */
void mm4_camera(Mm4Machine *m)
{
    uint8_t a;
    if ((R(0x2B) & 0xC0u) != 0u) { goto cc13; }
    WR(0xA000, 1u);
    R(0x10) = (uint8_t)(R(0x0330) - R(0xFC));
    if (R(0x22) == 0x0Au && (R(0x2E) != 0u || R(0xFC) != 0u)) {
        /* $C98F: the auto-scroll, Mega Man pushed back inside $10-$F0 */
        a = (uint8_t)(R(0x95) & 1u);
        if (a == 0u) { goto cc13; }
        R(0x11) = a;
        if (R(0x10) > 0xF0u) {
            unsigned s;
            R(0x00) = (uint8_t)(R(0x10) - 0xF0u);
            s = (unsigned)R(0x0330) - R(0x00);
            R(0x0330) = (uint8_t)s;
            R(0x0348) = (uint8_t)(R(0x0348) - ((s >> 8) & 1u));
        } else if (R(0x10) <= 0x10u) {
            unsigned s;
            R(0x00) = (uint8_t)(0x10u - R(0x10));
            s = (unsigned)R(0x0330) + R(0x00);
            R(0x0330) = (uint8_t)s;
            R(0x0348) = (uint8_t)(R(0x0348) + (s >> 8));
        }
        goto ca3e;
    }
    /* $C9D3 */
    {
        unsigned lo = (unsigned)R(0x0330) - R(0x27);
        unsigned hi = (unsigned)R(0x0348) - R(0x28) - ((lo >> 8) & 1u);
        R(0x11) = (uint8_t)lo;
        if (hi & 0x100u) { goto c9e9; }
        if (((uint8_t)hi | (uint8_t)lo) == 0u) { goto cc13; }
    }
    /* $CA2E: right of the dead zone */
    if (R(0x10) < 0x80u) { goto cc13; }
    if (R(0x11) > 8u) { R(0x11) = 8u; }
ca3e:
    {
        unsigned s = (unsigned)R(0xFC) + R(0x11);
        uint8_t c = (uint8_t)(s >> 8);
        R(0xFC) = (uint8_t)s;
        R(0xF9) = (uint8_t)(R(0xF9) + c);
        R(0x2E) = (uint8_t)(R(0x2E) + c);
    }
    if (R(0x2E) == R(0x2D)) {                          /* the room's last screen */
        if (R(0x3F) != 0x50u) {
            R(0xFC) = 0u;
            if (R(0x0330) <= 0xF0u) { a = 1u; goto ca79; }
            R(0x0330) = 0xF0u;
        }
        /* $CA6B */
        R(0xFC) = 0u;
        room_end(m);
        return;
    }
    a = 1u;
    goto ca79;
c9e9:
    /* left of the dead zone */
    if (R(0x10) >= 0x81u) { goto cc13; }
    a = (uint8_t)(~R(0x11) + 1u);                      /* ADC #$01, the CMP's carry clear */
    if (a >= 8u) { a = 8u; }
    R(0x11) = a;
    {
        int c1 = R(0xFC) >= a;
        int c3;
        R(0xFC) = (uint8_t)(R(0xFC) - a);
        R(0x11) = R(0xF9);
        R(0xF9) = (uint8_t)(R(0xF9) - (c1 ? 0u : 1u));
        c3 = c1 || R(0x2E) != 0u;
        R(0x2E) = (uint8_t)(R(0x2E) - (c1 ? 0u : 1u));
        if (!c3) {                                     /* the room's first screen: stop */
            R(0xFC) = 0u;
            R(0x2E) = 0u;
            R(0xF9) = R(0x11);
            if (R(0x0330) <= 0x10u) { R(0x0330) = 0x10u; }
        }
    }
    a = 2u;
ca79:
    /* $CA79: $10 = $2F = the direction (1 right, 2 left); a column when an
     * 8-px boundary is crossed since $25 */
    R(0x10) = a;
    R(0x2F) = a;
    {
        uint8_t d = (uint8_t)(R(0xFC) - R(0x25)), y;
        int same;
        if (d & 0x80u) { d = (uint8_t)(~d + 1u); }
        R(0x11) = d;
        if (d == 0u) { goto cc13; }
        a = (R(0x10) & 1u) ? R(0x25) : (uint8_t)~R(0x25);
        if (((uint8_t)((a & 7u) + d) >> 3) == 0u) { goto cc13; }
        same = R(0x10) == R(0x23);
        R(0x23) = R(0x10);
        y = (uint8_t)(R(0x10) & 1u);
        if (same) {
            uint8_t s = (uint8_t)(R(0x24) + RD(0xCBFDu + y));
            R(0x24) = (uint8_t)(s & 0x1Fu);
            if (s >= 0x20u) { R(0x2A) = (uint8_t)(R(0x2A) + RD(0xCBFDu + y)); }
        } else {
            R(0x2A) = (uint8_t)(R(0x2A) + RD(0xCBFDu + y));
        }
        mm4_draw_column(m);
    }
cc13:
    screen_edges(m);
}
