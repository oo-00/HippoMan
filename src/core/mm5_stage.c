/* mm5_stage.c -- Mega Man 5's level drawing and tile collision, transcribed
 * from the fixed bank ($1EC4A1-$1EC7E6, $1ED6C0-$1ED7DA, $1ED95D-$1EDB22,
 * $1FE7B7-$1FE870).  See mm5_stage.h. */
#include "core/mm5_stage.h"

#include "core/mm5_objects.h"
#include "core/mm5_physics.h"
#include "core/mm5_enemies.h"

#define RD(a)     mm5_rd(m, (uint16_t)(a))
#define R(a)      m->ram[(a) & 0x7FFu]

#define BITMASK   0xF2B2u             /* bitmask_table: $01 $02 .. $80 */

/* $D7A3 */
void mm5_screen_ptr(Mm5Machine *m, uint8_t y)
{
    unsigned v;
    if (R(0x26) != R(0xF6)) {
        R(0xF6) = R(0x26);
        mm5_bankswitch(m);
    }
    if (y >= 0x80u) { y = 0u; }
    v = (unsigned)RD(0xA900u + y) << 6;
    R(0x47) = y;
    R(0x00) = (uint8_t)(v >> 8);
    R(0x20) = (uint8_t)v;
    R(0x21) = (uint8_t)(R(0x00) + 0xB6u);
}

/* $D758: the tile bank ($27; stage $0E: by screen, $D793) in, and $00/$01 =
 * $B200 + 4 x block $22 of the screen at $20/$21. */
static void block_ptr(Mm5Machine *m)
{
    uint8_t a;
    unsigned v;
    if (R(0x26) == 0x0Eu) {
        a = RD(0xD793u + R(0x47));
        R(0x27) = a;
    } else {
        a = R(0x27);
    }
    if (a != R(0xF6)) {
        R(0xF6) = a;
        mm5_bankswitch(m);
    }
    R(0x01) = 0u;
    v = (unsigned)RD(((unsigned)R(0x20) | ((unsigned)R(0x21) << 8)) + R(0x22)) << 2;
    R(0x01) = (uint8_t)(v >> 8);
    R(0x00) = (uint8_t)v;
    R(0x01) = (uint8_t)(R(0x01) + 0xB2u);
}

/* $D703: tile A as drawn -- replaced by the $06BC list's entry for this
 * screen, block and quarter ($43 entries), or blank where $0680's bits say
 * (blocks broken), unless $59 or $1E. */
static uint8_t tile_as_drawn(Mm5Machine *m, uint8_t a)
{
    uint8_t y;
    if (R(0x59) != 0u) { return a; }
    y = R(0x43);
    while (y != 0u) {
        if (R(0x06BCu + y) == R(0x47) && R(0x06BDu + y) == R(0x22) && R(0x06BEu + y) == R(0x02)) {
            return R(0x06BFu + y);
        }
        y = (uint8_t)(y - 4u);
    }
    if (R(0x1E) != 0u) { return a; }
    y = (uint8_t)(((R(0x22) & 1u) << 2) | R(0x02));
    R(0xE6) = RD(BITMASK + y);
    y = (uint8_t)((R(0x22) >> 1) | RD(0xF2C2u + (R(0x47) & 1u)));
    if (R(0x0680u + y) & R(0xE6)) { return 0u; }
    return a;
}

static void block_tiles(Mm5Machine *m);

/* $1EDA47: the rows the objects ask for ($1E): $40, the attributes kept in
 * $0680 into the queue (all $40 bytes, $0680 cleared); else four blocks of
 * screen $23 from block $1E & $7F into the queue ($0780: four rows of 16
 * tiles), $1E and $22 on by four. */
void mm5_rows_special(Mm5Machine *m)
{
    int y;
    uint8_t x, k, a, c;
    unsigned s;
    if (R(0x1E) == 0x40u) {                            /* $1EDA08 */
        R(0x1E) = 0u;
        R(0x0780) = (uint8_t)(R(0x10) | 3u);
        R(0x0781) = 0xC0u;
        R(0x0782) = 0x3Fu;
        for (y = 0x3F; y >= 0; --y) {
            R(0x0783u + (unsigned)y) = R(0x0680u + (unsigned)y);
            R(0x0680u + (unsigned)y) = 0u;
        }
        R(0x07C3) = 0xFFu;
        R(0x19) = 0xFFu;
        return;
    }
    R(0x1E) = (uint8_t)(R(0x1E) & 0x7Fu);
    mm5_screen_ptr(m, R(0x23));
    R(0x22) = R(0x1E);
    R(0x0781) = (uint8_t)((R(0x22) & 7u) << 2);
    R(0x0780) = 2u;
    a = (uint8_t)(R(0x22) & 0xF8u);
    for (k = 0u; k < 4u; ++k) {
        c = (uint8_t)(a >> 7);
        a = (uint8_t)(a << 1);
        R(0x0780) = (uint8_t)((R(0x0780) << 1) | c);
    }
    a = (uint8_t)(a | R(0x0781));
    R(0x0781) = a;
    s = (unsigned)a + 0x20u;
    R(0x0794) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x07A7) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x07BA) = (uint8_t)s;
    R(0x0780) = (uint8_t)(R(0x0780) | R(0x10));
    R(0x0793) = R(0x07A6) = R(0x07B9) = R(0x0780);
    R(0x0782) = R(0x0795) = R(0x07A8) = R(0x07BB) = 0x0Fu;
    do {                                               /* $1EDAB1 */
        uint8_t yy;
        block_tiles(m);
        yy = RD(0xDAF8u + (R(0x22) & 3u));
        x = 0u;
        for (;;) {
            R(0x0780u + yy) = R(0x05E0u + x);
            ++yy;
            ++x;
            if (x & 3u) { continue; }
            yy = (uint8_t)(yy + 0x0Fu);
            R(0x0680u + R(0x22)) = R(0x10);
            if (yy >= 0x4Cu) { break; }
        }
        ++R(0x1E);
        ++R(0x22);
    } while (R(0x22) & 3u);
    R(0x07CC) = 0xFFu;
    if (R(0x22) >= 0x39u) { R(0x07A6) = 0xFFu; }
    R(0x19) = 0xFFu;
}

/* $D6C0: block $22's four tiles' CHR tiles into $05E0-$05EF (a 4x4
 * square), their palettes into $10 (2 bits each, the first highest). */
static void block_tiles(Mm5Machine *m)
{
    block_ptr(m);
    R(0x02) = 3u;
    R(0x10) = 0u;
    for (;;) {
        uint8_t k = R(0x02), x = RD(0xD78Bu + k), y;
        y = tile_as_drawn(m, RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + k));
        R(0x05E0u + x) = RD(0xAD00u + y);
        R(0x05E1u + x) = RD(0xAE00u + y);
        R(0x05E4u + x) = RD(0xAF00u + y);
        R(0x05E5u + x) = RD(0xB000u + y);
        R(0x10) = (uint8_t)((RD(0xB100u + y) & 3u) | R(0x10));
        if ((int8_t)--R(0x02) < 0) { return; }
        R(0x10) = (uint8_t)(R(0x10) << 2);
    }
}

void mm5_block_queue(Mm5Machine *m)
{
    uint8_t b = R(0x22), a, c;
    unsigned v, s;
    int x;
    R(0x0781) = (uint8_t)((b & 7u) << 2);
    R(0x0780) = 2u;
    v = (0x200u | (b & 0xF8u)) << 4;                  /* ASL / ROL $0780, four times */
    R(0x0780) = (uint8_t)(v >> 8);
    a = (uint8_t)(v | R(0x0781));
    R(0x0781) = a;
    s = (unsigned)a + 0x20u;                          /* CLC, then the carries on */
    R(0x0788) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x078F) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(0x0796) = (uint8_t)s;
    R(0x079D) = (uint8_t)(b | 0xC0u);
    a = (uint8_t)(R(0x0780) | R(0x10));
    R(0x0780) = a;
    R(0x0787) = a;
    R(0x078E) = a;
    R(0x0795) = a;
    R(0x079C) = (uint8_t)(a | 3u);
    R(0x0782) = 3u;
    R(0x0789) = 3u;
    R(0x0790) = 3u;
    R(0x0797) = 3u;
    R(0x079E) = 0u;
    mm5_screen_ptr(m, R(0x23));
    block_tiles(m);
    for (x = 3; x >= 0; --x) {
        R(0x0783u + (unsigned)x) = R(0x05E0u + (unsigned)x);
        R(0x078Au + (unsigned)x) = R(0x05E4u + (unsigned)x);
        R(0x0791u + (unsigned)x) = R(0x05E8u + (unsigned)x);
        R(0x0798u + (unsigned)x) = R(0x05ECu + (unsigned)x);
    }
    R(0x079F) = R(0x10);
    R(0x07A0) = 0xFFu;
    c = 0xFFu;
    if ((R(0x22) & 0x3Fu) >= 0x38u) {                 /* the last row: two tile rows and the attributes */
        for (x = 4; x >= 0; --x) { R(0x078Eu + (unsigned)x) = R(0x079Cu + (unsigned)x); }
    }
    R(0x19) = c;
}

/* $C298 with the X it ends on (the queue's end). */
static uint8_t update_x(Mm5Machine *m)
{
    uint8_t x = 0u;
    mm5_update_now(m);
    while (!(R(0x0780u + x) & 0x80u)) { x = (uint8_t)(x + R(0x0782u + x) + 4u); }
    return x;
}

uint8_t mm5_draw_screen(Mm5Machine *m)
{
    uint8_t f5 = R(0xF5), f6 = R(0xF6), x = 0u;
    R(0x22) = 0x3Fu;
    do {
        uint8_t s = R(0x10);
        mm5_block_queue(m);
        R(0x10) = s;
        x = update_x(m);
    } while ((int8_t)--R(0x22) >= 0);
    R(0x22) = 0u;
    R(0xF6) = f6;
    R(0xF5) = f5;
    mm5_bankswitch(m);
    return x;
}

/* ---- columns and rows (the camera's) -------------------------------------------- */

void mm5_column_queue(Mm5Machine *m)
{
    unsigned s;
    mm5_screen_ptr(m, R(0x24));
    R(0x0780) = 0x20u;
    R(0x0781) = R(0x25);
    R(0x22) = (uint8_t)(R(0x25) >> 2);
    R(0x0782) = 0x1Du;
    R(0x03) = 0u;
    R(0x04) = 0u;
    R(0x05) = (uint8_t)(R(0x25) & 3u);
    do {                                               /* $D506 */
        uint8_t x, y;
        block_tiles(m);
        x = R(0x03);
        y = R(0x05);
        R(0x0783u + x) = R(0x05E0u + y);
        R(0x0784u + x) = R(0x05E4u + y);
        if (R(0x22) < 0x38u) {
            R(0x0785u + x) = R(0x05E8u + y);
            R(0x0786u + x) = R(0x05ECu + y);
            R(0x03) = (uint8_t)(x + 4u);
        }
        if (R(0x05) & 1u) {                            /* $D531: the attribute byte, on odd columns */
            uint8_t a;
            y = (uint8_t)(R(0x05) >> 1);
            x = R(0x22);
            R(0x00) = (uint8_t)(R(0x0640u + x) & RD(0xD57Fu + y));
            a = (uint8_t)((R(0x10) & RD(0xD581u + y)) | R(0x00));
            R(0x0640u + x) = a;
            x = R(0x04);
            R(0x07A4u + x) = a;
            R(0x07A1u + x) = 0x23u;
            R(0x07A2u + x) = (uint8_t)(0xC0u | R(0x22));
            R(0x07A3u + x) = 0u;
            R(0x04) = (uint8_t)(x + 4u);
        }
        R(0x22) = (uint8_t)(R(0x22) + 8u);
    } while (R(0x22) < 0x40u);
    s = 0x21u + R(0x04);                               /* ADC with the CMP's carry */
    R(0x0780u + (uint8_t)s) = 0xFFu;
    R(0x1A) = 0xFFu;
}

void mm5_row_queue(Mm5Machine *m)
{
    uint8_t x, y;
    mm5_screen_ptr(m, R(0x24));
    R(0x22) = (uint8_t)((R(0x25) & 0x1Cu) << 1);
    R(0x03) = 0u;
    R(0x06) = 0u;
    x = (uint8_t)(R(0x25) & 3u);
    y = (uint8_t)(x ^ 1u);
    R(0x04) = RD(0xD6A4u + x);
    R(0x05) = RD(0xD6A4u + y);
    y = (uint8_t)(R(0x25) >> 2);
    R(0x0780) = R(0x07D0) = RD(0xD6B8u + y);
    R(0x0781) = R(0x07D1) = (uint8_t)(RD(0xD6B0u + y) | RD(0xD6A8u + x));
    R(0x0782) = R(0x07D2) = 0x1Fu;
    R(0x07A3) = R(0x07F3) = 0x23u;
    R(0x07A4) = R(0x07F4) = (uint8_t)(0xC0u | R(0x22));
    R(0x07A5) = R(0x07F5) = 7u;
    do {                                               /* $D5E3 */
        uint8_t k4, k5, a;
        block_tiles(m);
        R(0x07) = 4u;
        k4 = R(0x04);
        k5 = R(0x05);
        do {
            x = R(0x03);
            R(0x0783u + x) = R(0x05E0u + R(0x04));
            R(0x07D3u + x) = R(0x05E0u + R(0x05));
            ++R(0x03);
            ++R(0x04);
            ++R(0x05);
        } while (--R(0x07) != 0u);
        R(0x05) = k5;
        R(0x04) = k4;
        y = (uint8_t)((R(0x25) & 3u) >> 1);
        x = R(0x22);
        R(0x00) = (uint8_t)(R(0x0640u + x) & RD(0xD6A0u + y));
        a = (uint8_t)((R(0x10) & RD(0xD6A2u + y)) | R(0x00));
        R(0x0640u + x) = a;
        x = R(0x06);
        R(0x07A6u + x) = a;
        R(0x07F6u + x) = a;
        ++R(0x06);
        ++R(0x22);
    } while ((R(0x22) & 7u) != 0u);
    --R(0x22);                                         /* $D63E: the next screen's first block */
    R(0x22) = (uint8_t)(R(0x22) & 0x38u);
    mm5_screen_ptr(m, (uint8_t)(R(0x24) + 1u));
    block_tiles(m);
    R(0x0783) = R(0x05E0u + R(0x04));
    R(0x07D3) = R(0x05E0u + R(0x05));
    x = (uint8_t)((R(0x28) & 4u) >> 2);
    y = RD(0xD6ACu + x);
    R(0x0780u + y) = 0xFFu;
    R(0x19) = 0xFFu;
    R(0x07D0u + y) = 0xFFu;
}

void mm5_row_other(Mm5Machine *m)
{
    int y;
    uint8_t x, e;
    for (y = 0x2E; y >= 0; --y) { R(0x0780u + (unsigned)y) = R(0x07D0u + (unsigned)y); }
    R(0x0781) = (uint8_t)(R(0x0781) ^ 0x20u);
    R(0x07A3) = 0x23u;
    x = (uint8_t)(((R(0x28) & 4u) >> 2) ^ 1u);
    e = RD(0xD6ACu + x);
    R(0x0780u + e) = 0xFFu;
    R(0x19) = 0xFFu;
}

void mm5_attr_clear(Mm5Machine *m)
{
    uint8_t y, a;
    unsigned x;
    int c;
    if (R(0x46) == 0u) { return; }
    R(0x00) = RD(0xF2C2u + (R(0xF9) & 1u));
    a = (uint8_t)(((R(0xFC) >> 5) & 7u) + 4u);
    c = a >= 8u;
    R(0x01) = (uint8_t)(a & 7u);
    if (!c) { R(0x00) = (uint8_t)(R(0x00) ^ 0x20u); }
    R(0x02) = RD(0xD935u + (R(0x01) & 1u));
    y = (uint8_t)((R(0x01) >> 1) | R(0x00));
    for (x = 8u; x != 0u; --x) {
        R(0x0680u + y) = (uint8_t)(R(0x0680u + y) & R(0x02));
        y = (uint8_t)(y + 4u);
    }
}

/* ---- tile collision ---------------------------------------------------------- */

/* $1EC74E: class A of the tile, or of the $06BC list's replacement. */
static uint8_t class_as_drawn(Mm5Machine *m, uint8_t a)
{
    uint8_t y;
    R(0x07) = a;
    y = R(0x43);
    while (y != 0u) {
        if (R(0x06BCu + y) == R(0x13) && R(0x06BDu + y) == R(0x22) && R(0x06BEu + y) == R(0x03)) {
            return (uint8_t)(RD(0xB100u + R(0x06BFu + y)) & 0xF0u);
        }
        y = (uint8_t)(y - 4u);
    }
    return R(0x07);
}

/* $1EC77C: a broken block's tile ($0680's bits) has its solid bit ($10)
 * turned over. */
static uint8_t class_broken(Mm5Machine *m, uint8_t a)
{
    uint8_t y;
    if (R(0x1E) != 0u) { return a; }
    y = (uint8_t)(((R(0x22) & 1u) << 2) | R(0x03));
    R(0x07) = RD(BITMASK + y);
    y = (uint8_t)((R(0x22) >> 1) | RD(0xF2C2u + (R(0x13) & 1u)));
    if (R(0x0680u + y) & R(0x07)) { a = (uint8_t)((a & 0x10u) ^ 0x10u); }
    return a;
}

/* $1EC6DB: the scan's start: $10/$42 cleared, the bank kept in $F1, $13 =
 * the slot's screen, $11 its Y (in a vertical stage, $46: against the
 * scroll). */
static void scan_start(Mm5Machine *m, uint8_t x)
{
    uint8_t a;
    R(0x10) = 0u;
    R(0x42) = 0u;
    R(0xF1) = R(0xF6);
    R(0x13) = R(0x0348u + x);
    R(0x11) = R(0x0378u + x);
    if (R(0x46) == 0u) { return; }
    if (R(0x26) == 0x0Eu) {
        if (R(0x11) >= 0x60u) { R(0x11) = (uint8_t)(R(0x11) + R(0x79)); }
        return;
    }
    if (R(0x0390u + x) != 0u) { R(0x13) = (uint8_t)(R(0x13) - R(0x0390u + x)); }
    R(0x13) = (uint8_t)(R(0x13) + R(0xFB));
    {
        unsigned s = (unsigned)R(0x0378u + x) + R(0xFA);
        a = (uint8_t)s;
        if (s > 0xFFu || a >= 0xF0u) {
            --R(0x13);
            a = (uint8_t)(a + 0x10u);
        }
    }
    R(0x11) = a;
    if (R(0x26) == 0x0Cu) { R(0x13) = R(0x0348u + x); }
}

uint8_t mm5_tiles_vertical(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    unsigned s;
    int c;
    scan_start(m, x);
    if (R(0x17) & 0x08u) { goto done; }
    R(0x40) = RD(0xC807u + y);
    y = R(0x40);
    R(0x06) = RD(0xC837u + y);
    R(0x02) = 0u;
    /* $1EC7AA: a vertical stage's floor line ($C7E7/$C7F7 by stage) */
    R(0x00) = y;
    R(0x01) = RD(0xC7E7u + R(0x26));
    R(0x03) = RD(0xC7F7u + R(0x26));
    if (R(0x46) != 0u && R(0x01) != 0u && !(R(0x26) == 0x0Cu && x == 0u)) {
        a = RD(0xC838u + y);
        if (!(a & 0x80u)) {
            s = (unsigned)a + R(0x0378u + x);
            if (s <= 0xFFu && (uint8_t)s >= R(0x01)) {
                R(0x11) = R(0x0378u + x);
                if (!(R(0x03) & 0x80u)) { R(0x13) = R(0x03); }
            }
        }
    }
    R(0x03) = R(0x0390u + x);
    a = RD(0xC838u + y);
    s = (unsigned)R(0x11) + a;
    R(0x11) = (uint8_t)s;
    c = s > 0xFFu;
    if (a & 0x80u) {
        if (!c) {
            if (R(0x46) == 0u) { goto clear; }
            R(0x11) = (uint8_t)(R(0x11) - 0x10u);    /* SBC #$0F, the carry clear */
            if (++R(0x13) == 0u) { goto clear; }
        }
    } else if (c || R(0x11) >= 0xF0u) {
        if (R(0x46) == 0u) { goto clear; }
        R(0x11) = (uint8_t)(R(0x11) + 0x10u);        /* ADC #$0F, the carry set */
        --R(0x13);
    }
    /* $1EC504 */
    if (R(0x03) != 0u) { goto clear; }
    a = (uint8_t)(R(0x11) >> 2);
    R(0x22) = (uint8_t)(a & 0x38u);
    R(0x03) = (uint8_t)((a >> 1) & 2u);
    R(0x04) = 0u;
    a = RD(0xC839u + y);
    if (a & 0x80u) { R(0x04) = 0xFFu; }
    s = (unsigned)a + R(0x0330u + x);
    R(0x12) = (uint8_t)s;
    R(0x13) = (uint8_t)(R(0x13) + R(0x04) + (s >> 8));
    a = (uint8_t)(R(0x12) >> 4);
    R(0x03) = (uint8_t)(R(0x03) | (a & 1u));
    R(0x22) = (uint8_t)(R(0x22) | (a >> 1));
    for (;;) {                                        /* $1EC541 */
        mm5_screen_ptr(m, R(0x13));
        for (;;) {                                    /* $1EC546 */
            block_ptr(m);
            for (;;) {                                /* $1EC549 */
                uint8_t t = RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + R(0x03));
                a = (uint8_t)(RD(0xB100u + t) & 0xF0u);
                a = class_as_drawn(m, a);
                a = class_broken(m, a);
                R(0x0048u + R(0x02)) = a;
                if (a >= R(0x42)) { R(0x42) = a; }
                R(0x10) = (uint8_t)(R(0x10) | a);
                y = R(0x02);
                if (R(0x02) == R(0x06)) { goto done; }
                ++R(0x02);
                ++R(0x40);
                y = R(0x40);
                a = R(0x12);
                R(0x04) = (uint8_t)(a & 0x10u);
                R(0x12) = (uint8_t)(a + RD(0xC839u + y));
                if ((R(0x12) & 0x10u) == R(0x04)) { continue; }
                R(0x03) = (uint8_t)(R(0x03) ^ 1u);
                if (R(0x03) & 1u) { continue; }
                break;
            }
            ++R(0x22);
            if ((R(0x22) & 7u) != 0u) { continue; }
            break;
        }
        ++R(0x13);
        --R(0x22);
        R(0x22) = (uint8_t)(R(0x22) & 0x38u);
    }
clear:
    y = R(0x06);
    do { R(0x0048u + y) = 0u; } while ((int8_t)--y >= 0);
done:
    if (x == 0u && R(0x36) == 0u && R(0x42) >= 0xD0u) { R(0x36) = R(0x42); }
    R(0xF6) = R(0xF1);
    mm5_bankswitch(m);
    return y;
}

/* $1EC737: the scan's end: Mega Man on a hurting tile ($D0 up) noted in
 * $36, the bank back. */
static void scan_done(Mm5Machine *m, uint8_t x)
{
    if (x == 0u && R(0x36) == 0u && R(0x42) >= 0xD0u) { R(0x36) = R(0x42); }
    R(0xF6) = R(0xF1);
    mm5_bankswitch(m);
}

uint8_t mm5_tiles_horizontal(Mm5Machine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    unsigned s;
    int c;
    scan_start(m, x);
    if (R(0x17) & 0x08u) { scan_done(m, x); return y; }
    R(0x40) = RD(0xC8E2u + y);
    y = R(0x40);
    R(0x06) = RD(0xC912u + y);
    R(0x02) = 0u;
    R(0x04) = 0u;
    R(0x05) = 0u;
    a = RD(0xC913u + y);
    if (a & 0x80u) { R(0x04) = 0xFFu; }
    s = (unsigned)a + R(0x0330u + x);
    R(0x12) = (uint8_t)s;
    R(0x13) = (uint8_t)(R(0x13) + R(0x04) + (s >> 8));
    a = (uint8_t)(R(0x12) >> 4);
    R(0x03) = (uint8_t)(a & 1u);
    R(0x22) = (uint8_t)(a >> 1);
    a = R(0x0390u + x);
    if (a & 0x80u) {
        goto above;
    } else if (a != 0u) {
        goto below;
    }
    a = RD(0xC914u + y);
    s = (unsigned)R(0x11) + a;
    R(0x11) = (uint8_t)s;
    c = s > 0xFFu;
    if (a & 0x80u) {                                  /* $1EC620 */
        if (!c) {
            if (R(0x46) == 0u) { goto above; }
            R(0x11) = (uint8_t)(R(0x11) - 0x10u);    /* SBC #$0F, the carry clear */
            ++R(0x13);
        }
    } else if (c || R(0x11) >= 0xF0u) {               /* $1EC609 */
        if (R(0x46) == 0u) { goto below; }
        R(0x11) = (uint8_t)(R(0x11) + 0x10u);        /* ADC #$0F, the carry set */
        --R(0x13);
    }
    goto rows;
below:                                                /* $1EC618 */
    R(0x11) = 0xEFu;
    ++R(0x05);
    goto rows;
above:                                                /* $1EC630 */
    R(0x11) = 0u;
    ++R(0x05);
rows:                                                 /* $1EC636 */
    a = (uint8_t)(R(0x11) >> 2);
    R(0x22) = (uint8_t)((a & 0x38u) | R(0x22));
    R(0x03) = (uint8_t)(((a >> 1) & 2u) | R(0x03));
    for (;;) {                                        /* $1EC649 */
        mm5_screen_ptr(m, R(0x13));
        for (;;) {                                    /* $1EC64E */
            block_ptr(m);
            for (;;) {                                /* $1EC651 */
                uint8_t t = RD(((unsigned)R(0x00) | ((unsigned)R(0x01) << 8)) + R(0x03));
                a = (uint8_t)(RD(0xB100u + t) & 0xF0u);
                if (a == 0x40u) { a = 0x20u; }       /* a ladder's top: a ladder, across */
                a = class_as_drawn(m, a);
                a = class_broken(m, a);
                y = R(0x02);
                R(0x0048u + y) = a;
                if (a >= R(0x42)) { R(0x42) = a; }
                R(0x10) = (uint8_t)(R(0x10) | a);
                if (R(0x02) == R(0x06)) { scan_done(m, x); return y; }
                ++R(0x02);
                ++R(0x40);
                if (R(0x05) != 0u) { continue; }
                y = R(0x40);
                a = R(0x11);
                R(0x04) = (uint8_t)(a & 0x10u);
                R(0x11) = (uint8_t)(a + RD(0xC914u + y));
                if ((R(0x11) & 0x10u) == R(0x04)) { continue; }
                R(0x03) = (uint8_t)(R(0x03) ^ 2u);
                if (!(R(0x03) & 2u)) { break; }       /* the next block row */
                if (R(0x22) < 0x38u) { continue; }
                if (R(0x46) != 0u) { goto next_screen; }
                R(0x03) = (uint8_t)(R(0x03) ^ 2u);   /* below the picture: the last tile again */
                ++R(0x05);
            }
            R(0x22) = (uint8_t)(R(0x22) + 8u);        /* $1EC6B8 */
        }
next_screen:                                          /* $1EC6C1 */
        R(0x11) = (uint8_t)(R(0x11) & 0x0Fu);
        R(0x22) = (uint8_t)(R(0x22) & 7u);
        R(0x03) = (uint8_t)(R(0x03) & 1u);
        --R(0x13);
    }
}

/* $1FE872-$1FE8DD: Mega Man's fall with the gravity turned over ($AF):
 * the mirror of the fall below -- landing is on a ceiling, going up. */
static int fall_flipped(Mm5Machine *m, uint8_t *yp)
{
    uint8_t y = *yp;
    int z, c;
    if (R(0x03F0) & 0x80u) {                           /* moving down: from a ceiling, or bumping a floor */
        mm5_speed_y_apply_down(m, 0u);
        int plat = mm5_platform_vertical(m, 0u, y);
        if (plat) {
            c = mm5_plat_up(m, &z);
            if (c && !z) {                             /* ($E7A8) */
                *yp = mm5_tiles_vertical(m, 0u, (uint8_t)(y + 1u));
                if (R(0x10) & 0x10u) { mm5_snap_down(m, 0u); }
                mm5_speed_y_one(m, 0u);
                return 0;
            }
        }
        mm5_gravity_up(m, 0u);                         /* $E890 */
        *yp = mm5_tiles_vertical(m, 0u, y);
        if (R(0x10) & 0x10u) {
            mm5_snap_up(m, 0u);
            mm5_speed_y_one(m, 0u);
        }
        if (plat) { mm5_speed_y_one(m, 0u); }          /* (the JMP $E89F after) */
        return 0;
    }
    ++y;                                               /* $E8A4: moving up: landing on a ceiling */
    mm5_speed_y_apply_up(m, 0u);
    {
        int plat = mm5_platform_vertical(m, 0u, y);
        if (plat) {
            c = mm5_plat_down(m, &z);
            (void)z;
            if (!c) {                                  /* ($E771) */
                *yp = mm5_tiles_vertical(m, 0u, (uint8_t)(y - 1u));
                if (R(0x10) & 0x10u) { mm5_snap_up(m, 0u); }
                mm5_speed_y_one(m, 0u);
                return 1;
            }
        }
        mm5_gravity_up(m, 0u);                         /* $E8BC */
        *yp = mm5_tiles_vertical(m, 0u, y);
        if ((R(0x42) == 0x40u && (R(0x11) & 0x0Fu) >= 8u) || (R(0x10) & 0x10u)) {
            mm5_snap_down(m, 0u);
            mm5_speed_y_one(m, 0u);
            return 1;
        }
        if (plat) {                                    /* (the JMP $E8D9 after) */
            mm5_speed_y_one(m, 0u);
            return 1;
        }
        return 0;
    }
}

int mm5_fall(Mm5Machine *m, uint8_t x, uint8_t *yp)
{
    uint8_t y = *yp;
    if (x == 0u) {                                     /* Mega Man: where he was in $02/$03 */
        R(0x04C8) = 0u;
        R(0x02) = R(0x0378);
        R(0x03) = R(0x0390);
        if (R(0xAF) != 0u) { return fall_flipped(m, yp); }   /* $1FE872: the gravity turned over */
    }
    if (R(0x03F0u + x) & 0x80u) {
        mm5_speed_y_apply_down(m, x);
        if (x == 0u && mm5_platform_vertical(m, x, y)) {   /* $E7E0: landed on a platform */
            int z, c = mm5_plat_up(m, &z);
            uint8_t s;
            if (!c || z) {                             /* ($E81C, back to $E7E6) */
                mm5_gravity(m, x);
                (void)mm5_tiles_vertical(m, x, y);
                if ((R(0x42) == 0x40u && (R(0x11) & 0x0Fu) < 8u) || (R(0x10) & 0x10u)) {
                    mm5_snap_up(m, x);
                    mm5_speed_y_reset(m, x);
                }
            } else {                                   /* ($E7A8) */
                (void)mm5_tiles_vertical(m, x, (uint8_t)(y + 1u));
                if (R(0x10) & 0x10u) { mm5_snap_down(m, x); }
            }
            s = R(0x73);                               /* $E7E6: carried */
            *yp = s;
            if (R(0x0300u + s) == 0x45u) {
                R(0x04C8) = s;
            } else if (R(0x03F0u + s) & 0x80u) {
                R(0x03F0) = (uint8_t)(R(0x03F0u + s) - 1u);
                R(0x03D8) = R(0x03D8u + s);
            } else {
                R(0x03D8) = 0u;
                R(0x03F0) = 0xFDu;
            }
            return 1;
        }
        mm5_gravity(m, x);
        *yp = mm5_tiles_vertical(m, x, y);
        if ((R(0x42) == 0x40u && (R(0x11) & 0x0Fu) < 8u) || (R(0x10) & 0x10u)) {
            mm5_snap_up(m, x);
            mm5_speed_y_reset(m, x);
            return 1;
        }
        return 0;
    }
    ++y;
    mm5_speed_y_apply_up(m, x);
    if (x == 0u && mm5_platform_vertical(m, x, y)) {   /* $E84D: a platform above: a bump */
        int z, c = mm5_plat_down(m, &z);
        (void)z;
        if (c) {                                       /* ($E85C) */
            mm5_gravity(m, x);
            *yp = mm5_tiles_vertical(m, x, y);
            if (R(0x10) & 0x10u) { mm5_snap_down(m, x); }
        } else {                                       /* ($E771) */
            *yp = mm5_tiles_vertical(m, x, (uint8_t)(y - 1u));
            if (R(0x10) & 0x10u) { mm5_snap_up(m, x); }
        }
        mm5_speed_y_reset(m, x);                       /* $E86B */
        return 0;
    }
    mm5_gravity(m, x);
    *yp = mm5_tiles_vertical(m, x, y);
    if (R(0x10) & 0x10u) {
        mm5_snap_down(m, x);
        mm5_speed_y_reset(m, x);
    }
    return 0;
}
