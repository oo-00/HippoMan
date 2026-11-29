/* mm3_stage.c -- Mega Man 3's screen drawing.  See mm3_stage.h. */
#include "core/mm3_stage.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZSTAGE    0x22u          /* the stage */
#define ZBLOCK    0x28u          /* the block of the screen being drawn (0-63) */
#define ZDRAWN    0x70u          /* blocks of the screen drawn so far */

#define T_STAGE_BANK   0xC8B9u   /* LC8A0: stage -> bank */
#define T_TILE_SLOT    0xE89Du   /* LE7F4: 16x16 -> offset in $06C0 */
#define T_BREAK_MASK   0xEB82u   /* LE834: breakable-block bit masks */
#define T_ROW_OFFSET   0xF030u   /* LEF8C: first tile of each block in the queue */

void mm3_stage_bank(Mm3Machine *m)
{
    if (R(zbank_data_2_undo) == 0x13u) { return; }
    R(zbank_data_2_undo) = RD(T_STAGE_BANK + R(ZSTAGE));
    mm3_bankswitch(m);
}

void mm3_screen_pointer(Mm3Machine *m, uint8_t a)
{
    R(0x20u) = (uint8_t)(a << 6);
    R(0x21u) = (uint8_t)((a >> 2) + 0xAFu);
}

/* LE88D: $00/$01 = $B700 + A * 4, $01 on entry holding the high bits. */
static void block_pointer(Mm3Machine *m, uint8_t a)
{
    unsigned v = ((unsigned)R(z01) << 8 | a) << 2;
    R(z00) = (uint8_t)v;
    R(z01) = (uint8_t)((v >> 8) + 0xB7u);
}

void mm3_block_32(Mm3Machine *m)
{
    unsigned p;
    mm3_stage_bank(m);
    R(z01) = 0u;
    p = (unsigned)R(0x20u) | ((unsigned)R(0x21u) << 8);
    block_pointer(m, RD(p + R(ZBLOCK)));
}

/* LE834: Gemini Man's stages (2 and Doc Gemini 9) hide the breakable blocks
 * (class 7) already broken ($0110 bits). */
static void broken_block(Mm3Machine *m, uint8_t y, uint8_t x)
{
    uint8_t row, bit;
    if (R(ZSTAGE) != 0x02u && R(ZSTAGE) != 0x09u) { return; }
    if ((RD(0xBF00u + y) & 0xF0u) != 0x70u) { return; }
    R(0x0Fu) = y;
    R(0x0Eu) = x;
    R(0x0Du) = (uint8_t)((R(0x29u) & 1u) << 5);
    row = (uint8_t)((R(ZBLOCK) >> 1) | R(0x0Du));
    bit = (uint8_t)(((R(ZBLOCK) << 2) & 4u) | R(z02));
    if (R(0x0110u + row) & RD(T_BREAK_MASK + bit)) {
        R(0x06C0u + x) = 0u;
        R(0x06C1u + x) = 0u;
        R(0x06C4u + x) = 0u;
        R(0x06C5u + x) = 0u;
    }
}

void mm3_block_tiles(Mm3Machine *m)
{
    R(z02) = 3u;
    R(0x10u) = 0u;
    for (;;) {
        uint8_t y = R(z02);
        uint8_t x = RD(T_TILE_SLOT + y);
        unsigned p = (unsigned)R(z00) | ((unsigned)R(z01) << 8);
        uint8_t t = RD(p + y);
        R(0x06C0u + x) = RD(0xBB00u + t);
        R(0x06C1u + x) = RD(0xBC00u + t);
        R(0x06C4u + x) = RD(0xBD00u + t);
        R(0x06C5u + x) = RD(0xBE00u + t);
        broken_block(m, t, x);
        R(0x10u) = (uint8_t)((RD(0xBF00u + t) & 3u) | R(0x10u));
        if ((int8_t)--R(z02) < 0) { return; }
        R(0x10u) = (uint8_t)(R(0x10u) << 2);
    }
}

/* The queue's PPU address for block $28 (the ROL chain of LEEAB/LEF8C):
 * $0780 = $20 + row/2, $0781 = the low byte. */
static void block_address(Mm3Machine *m)
{
    uint8_t b = R(ZBLOCK);
    unsigned v = ((unsigned)2u << 8 | (b & 0xF8u)) << 4;
    R(0x0780u) = (uint8_t)(v >> 8);
    R(0x0781u) = (uint8_t)((uint8_t)v | (uint8_t)((b & 7u) << 2));
}

/* Three ADCs of $20 with the carry running on: the rows below. */
static void rows_below(Mm3Machine *m, unsigned a1, unsigned a2, unsigned a3)
{
    unsigned s = (unsigned)R(0x0781u) + 0x20u;
    R(a1) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(a2) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);
    R(a3) = (uint8_t)s;
}

void mm3_draw_block_row(Mm3Machine *m, uint8_t y)
{
    int x;
    block_address(m);
    rows_below(m, 0x0788u, 0x078Fu, 0x0796u);
    R(0x079Du) = (uint8_t)(R(ZBLOCK) | 0xC0u);
    R(0x0780u) = (uint8_t)(R(0x0780u) | R(0x10u));
    R(0x0787u) = R(0x0780u);
    R(0x078Eu) = R(0x0780u);
    R(0x0795u) = R(0x0780u);
    R(0x079Cu) = (uint8_t)(R(0x0780u) | 3u);
    R(0x0782u) = 3u;
    R(0x0789u) = 3u;
    R(0x0790u) = 3u;
    R(0x0797u) = 3u;
    R(0x079Eu) = 0u;
    if (R(0x68u) != 0u) {
        R(z01) = 0u;
        block_pointer(m, R(0x11u));
        mm3_block_tiles(m);
    } else {
        mm3_screen_pointer(m, y);
        mm3_block_32(m);
        mm3_block_tiles(m);
    }
    for (x = 3; x >= 0; --x) {
        R(0x0783u + (unsigned)x) = R(0x06C0u + (unsigned)x);
        R(0x078Au + (unsigned)x) = R(0x06C4u + (unsigned)x);
        R(0x0791u + (unsigned)x) = R(0x06C8u + (unsigned)x);
        R(0x0798u + (unsigned)x) = R(0x06CCu + (unsigned)x);
    }
    R(0x079Fu) = R(0x10u);
    R(0x07A0u) = 0xFFu;
    if ((R(ZBLOCK) & 0x3Fu) >= 0x38u) {           /* the bottom row: two tile rows */
        for (x = 4; x >= 0; --x) { R(0x078Eu + (unsigned)x) = R(0x079Cu + (unsigned)x); }
    }
    R(zscreen_update_flag) = 0xFFu;
}

void mm3_draw_screen_step(Mm3Machine *m)
{
    uint8_t y;
    if (R(ZDRAWN) == 0x40u) {                      /* the attributes */
        int i;
        R(ZDRAWN) = 0u;
        R(0x0780u) = (uint8_t)(0x23u | R(0x10u));
        R(0x0781u) = 0xC0u;
        R(0x0782u) = 0x3Fu;
        for (i = 0x3F; i >= 0; --i) { R(0x0783u + (unsigned)i) = R(0x0640u + (unsigned)i); }
        R(0x07C3u) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        m->thread_y = 0xFFu;                          /* (the copy's DEY/BPL) */
        return;
    }
    R(ZBLOCK) = R(ZDRAWN);
    block_address(m);
    rows_below(m, 0x0794u, 0x07A7u, 0x07BAu);
    R(0x0780u) = (uint8_t)(R(0x0780u) | R(0x10u));
    R(0x0793u) = R(0x0780u);
    R(0x07A6u) = R(0x0780u);
    R(0x07B9u) = R(0x0780u);
    R(0x0782u) = 0x0Fu;
    R(0x0795u) = 0x0Fu;
    R(0x07A8u) = 0x0Fu;
    R(0x07BBu) = 0x0Fu;
    do {
        uint8_t x = 0u;
        mm3_block_32(m);
        mm3_block_tiles(m);
        y = RD(T_ROW_OFFSET + (R(ZBLOCK) & 3u));
        do {
            do {
                R(0x0780u + y) = R(0x06C0u + x);
                ++y;
                ++x;
            } while ((x & 3u) != 0u);
            y = (uint8_t)(y + 0x0Fu);
            R(0x0640u + R(ZBLOCK)) = R(0x10u);
        } while (y < 0x4Cu);
        ++R(ZDRAWN);
        ++R(ZBLOCK);
    } while ((R(ZBLOCK) & 3u) != 0u);
    R(0x07CCu) = 0xFFu;
    if (R(ZBLOCK) >= 0x39u) { R(0x07A6u) = 0xFFu; }
    R(zscreen_update_flag) = 0xFFu;
    m->thread_y = R(ZBLOCK);                          /* LDY $28 */
}

void mm3_screen_block(Mm3Machine *m, uint8_t y)
{
    mm3_screen_pointer(m, RD(0xAA00u + y));
}

/* Bank $01 $A000 (A: which look): the sprite CHR banks $EC/$ED, and eight
 * palette bytes at $0618/$0638. */
void mm3_stage_look(Mm3Machine *m, uint8_t a)
{
    uint8_t a1 = (uint8_t)(a << 1), x, y;
    unsigned p;
    R(zchr_bank_data + 4u) = RD(0xA200u + a1);
    R(zchr_bank_data + 5u) = RD(0xA201u + a1);
    y = (uint8_t)(a1 << 2);
    R(z01) = (uint8_t)(0xA0u + ((a >> 5) & 1u));      /* ADC #$A0 takes the third ASL's carry */
    R(z00) = 0x30u;
    p = (unsigned)R(z00) | ((unsigned)R(z01) << 8);
    for (x = 0u; x < 8u; ++x) {
        R(0x0618u + x) = RD(p + y);
        R(0x0638u + x) = RD(p + y);
        ++y;
    }
    R(zpalette_update_flag) = 0xFFu;
}

/* ---- the level engine (N3) -------------------------------------------------- */

#define ZROOM      0x2Bu          /* the room (the $AA40 list) */
#define ZROOM_DIR  0x2Au          /* its flags: $20 horizontal, $40/$80 down/up */
#define ZROOM_LEN  0x2Cu          /* its screens */
#define ZROOM_POS  0x2Du          /* the screen within it */
#define ZCOL       0x24u          /* the column drawn (0-31) */
#define ZCOL_SCR   0x29u          /* its screen */
#define ZDIR       0x23u          /* 1 right, 2 left, 4 down, 8 up */
#define ZSCROLL0   0x25u          /* the scroll at the last column */
#define ZSCR       0xF9u          /* the screen */

#define T_COL_STEP   0xE5C3u
#define T_ATTR_KEEP  0xE5C5u
#define T_ATTR_NEW   0xE5C9u
#define T_COL_START  0xE5CDu
#define T_PAL_INIT   0xC898u

void mm3_room_palette(Mm3Machine *m)
{
    uint8_t x = (uint8_t)(R(ZROOM) << 1), y, look;
    look = RD(0xAA60u + x);
    R(z00) = (uint8_t)(RD(0xAA61u + x) << 2);
    {                                                 /* x20: 16 colours and 4 animations */
        unsigned a2 = (unsigned)R(z00) << 2;          /* ASL ASL: the second's carry into the ADC */
        y = (uint8_t)((a2 & 0xFFu) + R(z00) + ((a2 >> 8) & 1u));
    }
    for (x = 0u; x < 0x10u; ++x) {
        R(acurrent_background_palette + x) = RD(0xAA82u + y);
        R(0x0620u + x) = RD(0xAA82u + y);
        ++y;
    }
    for (x = 0u; x < 4u; ++x) {                       /* the palette animation, $0100-$010F */
        uint8_t a = RD(0xAA82u + y);
        R(0x0100u + x) = (uint8_t)(a & 0x80u);
        R(0x0108u + x) = (uint8_t)(a & 0x7Fu);
        R(0x0104u + x) = 0u;
        R(0x010Cu + x) = 0u;
        ++y;
    }
    R(0x0610u) = R(acurrent_background_palette);
    R(0x0630u) = R(acurrent_background_palette);
    R(zbank_data_2_undo) = 0x01u;
    mm3_bankswitch(m);
    mm3_stage_look(m, look);
    mm3_chr_bankswitch_update(m);
}

void mm3_stage_palette(Mm3Machine *m)
{
    int x;
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    R(zchr_bank_data + 0u) = RD(0xAA80u);
    R(zchr_bank_data + 1u) = RD(0xAA81u);
    for (x = 7; x >= 0; --x) {
        R(0x0610u + (unsigned)x) = RD(T_PAL_INIT + (unsigned)x);
        R(0x0630u + (unsigned)x) = RD(T_PAL_INIT + (unsigned)x);
    }
    R(zchr_bank_data + 2u) = 0x00u;
    R(zchr_bank_data + 3u) = 0x01u;
    mm3_room_palette(m);
}

int mm3_draw_column(Mm3Machine *m)
{
    uint8_t dir = R(0x10u), x = (uint8_t)(dir & 1u), y;
    int same = dir == R(ZDIR);
    R(ZDIR) = dir;
    if (same) {                                       /* @E501: the next column */
        unsigned c = (unsigned)R(ZCOL) + RD(T_COL_STEP + x);
        R(ZCOL) = (uint8_t)(c & 0x1Fu);
        if ((uint8_t)c < 0x20u) { goto draw; }        /* CMP #$20: still this screen */
    }
    R(ZCOL_SCR) = (uint8_t)(R(ZCOL_SCR) + RD(T_COL_STEP + x));
draw:
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    R(ZBLOCK) = (uint8_t)(R(ZCOL) >> 2);
    mm3_screen_block(m, R(ZCOL_SCR));
    R(0x03u) = 0u;
    do {
        uint8_t q = R(0x03u);
        mm3_block_32(m);
        mm3_block_tiles(m);
        R(0x11u) = R(0x0640u + R(ZBLOCK));
        y = (uint8_t)(R(ZCOL) & 3u);
        R(0x0783u + q) = R(0x06C0u + y);
        R(0x0784u + q) = R(0x06C4u + y);
        if (R(ZBLOCK) < 0x38u) {
            R(0x0785u + q) = R(0x06C8u + y);
            R(0x0786u + q) = R(0x06CCu + y);
        }
        if (R(ZCOL) & 1u) {                           /* the attribute byte, half new */
            uint8_t a;
            R(0x10u) &= RD(T_ATTR_KEEP + y);
            a = (uint8_t)((R(0x11u) & RD(T_ATTR_NEW + y)) | R(0x10u));
            R(0x07A4u + q) = a;
            R(0x0640u + R(ZBLOCK)) = a;
            R(0x07A1u + q) = 0x23u;
            R(0x07A2u + q) = (uint8_t)(R(ZBLOCK) | 0xC0u);
            R(0x07A3u + q) = 0u;
        }
        R(0x03u) = (uint8_t)(q + 4u);
        R(ZBLOCK) = (uint8_t)(R(ZBLOCK) + 8u);
    } while (R(ZBLOCK) < 0x40u);
    R(0x0780u) = 0x20u;
    R(0x0781u) = R(ZCOL);
    R(0x0782u) = 0x1Du;
    R(0x07A1u + ((R(ZCOL) & 1u) ? 0x20u : 0u)) = 0xFFu;
    if (R(zirq_index_undo) != 0x02u) { R(zdraw_vertical_flag) = 0xFFu; }
    return 0;
}

/* LE4AF: a column, if the camera moved into it.  Carry: none drawn. */
static int scroll_column(Mm3Machine *m)
{
    uint8_t d = (uint8_t)(R(zscreen_xcoord_undo) - R(ZSCROLL0)), a;
    if (d & 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
    R(0x03u) = d;
    if (d == 0u) { return 1; }
    if (R(ZDIR) & 0x0Cu) {                            /* after a vertical room: start over */
        uint8_t x = (uint8_t)(R(0x10u) & 1u);
        R(ZDIR) = R(0x10u);
        R(ZSCROLL0) = RD(T_COL_START + x);
        R(ZCOL) = RD(T_COL_START + 2u + x);
    }
    a = (R(0x10u) & 1u) ? R(ZSCROLL0) : (uint8_t)(R(ZSCROLL0) ^ 0xFFu);
    if ((uint8_t)(((a & 7u) + R(0x03u)) >> 3) == 0u) { return 1; }
    return mm3_draw_column(m);
}

/* LE467: a column; under Gemini Man's split (IRQ index 2) only its part
 * below the line, from $2280, is sent -- nine tiles and the attributes
 * past the split's row.  Carry: set. */
static int scroll_draw(Mm3Machine *m)
{
    unsigned y;
    if (R(zirq_index_undo) != 0x02u) { return scroll_column(m); }
    if (scroll_column(m)) { return 1; }
    R(0x0780u) |= 0x22u;
    R(0x0781u) |= 0x80u;
    R(0x0782u) = 9u;
    for (y = 0u; y < 0x0Au; ++y) { R(0x0783u + y) = R(0x0797u + y); }
    if (R(0x07A1u) & 0x80u) {
        R(0x078Du) = R(0x07A1u);
        R(zdraw_vertical_flag) = R(0x07A1u);
        return 1;
    }
    for (y = 0u; y < 0x0Du; ++y) { R(0x078Du + y) = R(0x07B5u + y); }
    R(zdraw_vertical_flag) = R(0x07C1u);
    return 1;
}

/* LE5D1: the camera slides into the next room by itself, Mega Man drifted
 * along. */
static void auto_scroll(Mm3Machine *m)
{
    mm3_objects_clear(m);
    do {
        unsigned s = (unsigned)R(zscreen_xcoord_undo) + 4u;
        R(zscreen_xcoord_undo) = (uint8_t)s;
        if (s > 0xFFu) { ++R(ZSCR); }
        R(0x10u) = 1u;
        (void)scroll_draw(m);
        R(ZSCROLL0) = R(zscreen_xcoord_undo);
        s = (unsigned)R(0x0340u) + 0xD0u;
        R(0x0340u) = (uint8_t)s;
        s = (unsigned)R(0x0360u) + (s >> 8);
        R(0x0360u) = (uint8_t)s;
        R(0x0380u) = (uint8_t)(R(0x0380u) + (s >> 8));
        R(0x97u) = 4u;
        mm3_objects_draw_wait(m);
    } while (R(zscreen_xcoord_undo) != 0u);
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    mm3_room_palette(m);
}

/* LE3C7: the room above or below ($10: $80 up, $40 down), if the room
 * list has one here.  Carry: found (the room, screen set). */
static int vertical_room(Mm3Machine *m)
{
    uint8_t y, a;
    if (R(ZROOM_POS) != 0u && R(ZROOM_POS) != R(ZROOM_LEN)) { return 0; }
    R(z00) = R(ZSCR);
    y = R(ZROOM);
    if (R(ZROOM_DIR) & 0xC0u) {
        if (R(ZROOM_DIR) == R(0x10u)) { goto next; }
        goto prev;
    }
    if (R(ZROOM_LEN) != 0u) {
        if (R(ZROOM_POS) == 0u) { goto prev; }
        goto next;
    }
    if ((RD(0xAA41u + y) & 0xC0u) == R(0x10u)) { goto next; }
    if (((RD(0xAA3Fu + y) & 0xC0u) ^ 0xC0u) == R(0x10u)) { goto prev; }
    return 0;
next:                                                 /* @E403 */
    ++y;
    a = (uint8_t)(RD(0xAA40u + y) & 0xC0u);
    if (a != R(0x10u)) { return 0; }
    if (++R(z00) != 0u) { goto found; }             /* $2A gets the masked flags */
prev:                                                 /* @E411 */
    if ((RD(0xAA40u + y) & 0xC0u) == 0u) { return 0; }
    if ((int8_t)--y < 0) { return 0; }
    --R(z00);
    a = RD(0xAA40u + y);
found:                                                /* @E430 */
    R(ZROOM_DIR) = a;
    R(0x2Eu) = 1u;
    if (y < R(ZROOM)) { R(0x2Eu) = 2u; }
    R(ZROOM) = y;
    a = (uint8_t)(RD(0xAA40u + y) & 0x1Fu);
    R(ZROOM_LEN) = a;
    R(ZROOM_POS) = (R(z00) < R(ZSCR)) ? a : 0u;
    R(ZCOL_SCR) = R(z00);
    R(ZSCR) = R(z00);
    R(0x0380u) = R(z00);
    mm3_wr(m, 0xA000u, 0u);
    R(zirq_nametable_address) = 0x26u;
    return 1;
}

/* LE698's tables: by direction (0 up, 1 down) -- or by the row's quarter. */
#define T_VROW_ODD    0xE7E5u   /* the row half drawn on the first pass */
#define T_VROW_WRAP   0xE7E7u   /* the row after wrapping */
#define T_VROW_STEP   0xE7E9u   /* the row step */
#define T_VROW_START  0xE7EBu   /* the first row */
#define T_VROW_END    0xE7EDu   /* the queue's end, two rows */
#define T_VROW_END1   0xE7EFu   /* ... one row */
#define T_VROW_TILE   0xE7D9u   /* the block's tiles for each tile row: upper */
#define T_VROW_TILE2  0xE7DDu   /* ... lower */
#define T_VROW_KEEP   0xE7D1u   /* attribute bits kept */
#define T_VROW_NEW    0xE7D5u   /* attribute bits new */
#define T_VROW_LO     0xE7E1u   /* the row's low address bits */
#define T_ROW_HI      0xE8A9u   /* the nametable row: high byte */
#define T_ROW_LO      0xE8A1u   /* ... low */

/* LE698: the rows the vertical scroll moved into -- two tile rows of the
 * row of blocks at once, the second queued for the next frame. */
static void vertical_draw(Mm3Machine *m)
{
    uint8_t d = (uint8_t)(R(zscreen_ycoord) - R(0x26u)), a, y, x;
    if (d & 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
    R(0x03u) = d;
    if (d == 0u) { return; }
    a = (R(ZDIR) & 4u) ? R(0x26u) : (uint8_t)(R(0x26u) ^ 0xFFu);
    if ((uint8_t)(((a & 7u) + R(0x03u)) >> 3) == 0u) { return; }
    y = (uint8_t)((R(ZDIR) & 4u) >> 2);
    R(ZCOL) = (uint8_t)(R(ZCOL) + RD(T_VROW_STEP + y));
    if (R(ZCOL) >= 0x1Eu) { R(ZCOL) = RD(T_VROW_WRAP + y); }
    if ((R(ZCOL) & 1u) != RD(T_VROW_ODD + y)) {       /* @E79F: the row queued last time */
        for (x = 0x20u; x-- != 0u; ) { R(0x0783u + x) = R(0x07AFu + x); }
        x = (uint8_t)(R(ZCOL) & 3u);
        R(0x0781u) = (uint8_t)((R(0x0781u) & 0x80u) | RD(T_VROW_LO + x));
        R(0x07A3u) = 0x23u;
        R(0x0780u + RD(T_VROW_END1 + y)) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        return;
    }
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    mm3_screen_block(m, R(ZCOL_SCR));
    R(ZBLOCK) = (uint8_t)((R(ZCOL) & 0x1Cu) << 1);
    R(0x07A4u) = (uint8_t)(R(ZBLOCK) | 0xC0u);
    R(0x07A3u) = 0x23u;
    R(0x07A5u) = 0x07u;
    R(0x03u) = 0u;
    do {
        uint8_t q, n;
        R(0x11u) = R(0x0640u + R(ZBLOCK));
        mm3_block_32(m);
        mm3_block_tiles(m);
        q = R(0x03u);
        x = (uint8_t)(R(ZCOL) & 3u);
        R(0x04u) = RD(T_VROW_TILE + x);
        R(0x05u) = RD(T_VROW_TILE2 + x);
        for (n = 0u; n < 4u; ++n) {
            R(0x0783u + q) = R(0x06C0u + R(0x04u));
            R(0x07AFu + q) = R(0x06C0u + R(0x05u));
            ++R(0x04u);
            ++R(0x05u);
            ++q;
        }
        R(0x06u) = 0xFFu;
        R(0x03u) = q;
        R(0x10u) &= RD(T_VROW_KEEP + x);
        R(0x10u) = (uint8_t)((R(0x11u) & RD(T_VROW_NEW + x)) | R(0x10u));
        R(0x0640u + R(ZBLOCK)) = R(0x10u);
        x = (uint8_t)(R(ZBLOCK) & 7u);
        R(0x07A6u + x) = R(0x10u);
        ++R(ZBLOCK);
    } while (x != 7u);
    x = (uint8_t)(R(ZCOL) >> 2);
    R(0x0780u) = RD(T_ROW_HI + x);
    R(0x0781u) = (uint8_t)(RD(T_ROW_LO + x) | RD(T_VROW_LO + (R(ZCOL) & 3u)));
    R(0x0782u) = 0x1Fu;
    R(0x0780u + RD(T_VROW_END + y)) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
}

/* LE614: the screen scrolls up or down into the room ($23: 4 down, 8 up),
 * 3 lines a frame, Mega Man carried along 2.75. */
static void vertical_scroll(Mm3Machine *m)
{
    mm3_objects_clear(m);
    R(ZCOL) = RD(T_VROW_START + ((R(ZDIR) & 4u) >> 2));
    do {
        if (R(ZDIR) & 4u) {
            unsigned s = (unsigned)R(zscreen_ycoord) + 3u;
            R(zscreen_ycoord) = (uint8_t)s;
            if ((uint8_t)s >= 0xF0u) { R(zscreen_ycoord) = (uint8_t)(s + 0x10u); }
            s = (unsigned)R(0x03A0u) - 0xC0u;
            R(0x03A0u) = (uint8_t)s;
            s = (unsigned)R(0x03C0u) - 2u - ((s >> 8) & 1u);
            R(0x03C0u) = (uint8_t)s;
            if (s > 0xFFu) { R(0x03C0u) = (uint8_t)(s - 0x10u); }
        } else {
            unsigned s = (unsigned)R(zscreen_ycoord) - 3u;
            R(zscreen_ycoord) = (uint8_t)s;
            if (s > 0xFFu) { R(zscreen_ycoord) = (uint8_t)(s - 0x10u); }
            s = (unsigned)R(0x03A0u) + 0xC0u;
            R(0x03A0u) = (uint8_t)s;
            s = (unsigned)R(0x03C0u) + 2u + (s >> 8);
            R(0x03C0u) = (uint8_t)s;
            if ((uint8_t)s >= 0xF0u) { R(0x03C0u) = (uint8_t)(s + 0x10u); }
        }
        vertical_draw(m);
        R(0x26u) = R(zscreen_ycoord);
        {
            uint8_t keep = R(0x12u);
            R(0x97u) = 4u;
            mm3_objects_draw_wait(m);
            R(0x12u) = keep;
        }
    } while (R(zscreen_ycoord) != 0u);
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
}

/* @E372: into the room above or below (`dir`: $80 up, $40 down). */
static void into_vertical_room(Mm3Machine *m, uint8_t dir)
{
    uint8_t a;
    R(0x10u) = dir;
    R(ZDIR) = dir == 0x80u ? 0x08u : 0x04u;
    R(0x03E0u) = 0u;
    R(0x12u) = (uint8_t)(((RD(0xAA40u + R(ZROOM)) & 0xC0u) == dir) ? 0x01u : 0xFFu);
    R(0x03A0u) = 0u;
    R(zirq_index_undo) = 0u;
    R(zscanline_undo) = 0xE8u;
    if (R(0x22u) == 0x02u || R(0x22u) == 0x09u) {     /* LEB6D: Gemini's broken blocks */
        int y;
        for (y = 0x3F; y >= 0; --y) { R(0x0110u + (unsigned)y) = 0u; }
    }
    m->vscroll = 1;
    vertical_scroll(m);
    m->vscroll = 0;
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    a = (uint8_t)(RD(0xAA40u + R(ZROOM)) & 0x20u);
    if (a != 0u) { R(ZROOM_DIR) = a; }
    mm3_wr(m, 0xA000u, 1u);
    R(zirq_nametable_address) = 0x2Au;
    mm3_room_palette(m);
    mm3_probe_horizontal(m, 0u, 4u);
    if (R(0x10u) == 0u) { R(0x30u) = 0u; }
}

/* The camera's horizontal step (the first half of LE16A): the scroll
 * follows Mega Man ($0360) past the middle, at most 8 a frame.  Returns 1
 * when it went on to draw (@E224), 0 for the edge checks (@E228). */
static int follow(Mm3Machine *m)
{
    uint8_t d;
    R(0x10u) = 1u;
    R(0x2Eu) = 1u;
    R(z00) = (uint8_t)(R(0x0360u) - R(zscreen_xcoord_undo));
    d = (uint8_t)(R(z00) - 0x80u);
    if (R(z00) < 0x80u) { d = (uint8_t)((d ^ 0xFFu) + 1u); }
    R(z01) = d;
    R(z02) = (uint8_t)(R(0x0360u) - R(0x27u));
    if (R(z02) & 0x80u) {                             /* moving left */
        R(z02) = (uint8_t)((R(z02) ^ 0xFFu) + 1u);
        if (R(z01) >= 9u) { R(z01) = R(z02); }
        if (R(z01) > 8u) { R(z01) = 8u; }
        R(0x10u) = 2u;
        R(0x2Eu) = 2u;
        if (R(z00) >= 0x80u) { goto edges; }
        {
            unsigned s = (unsigned)R(zscreen_xcoord_undo) - R(z01);
            R(zscreen_xcoord_undo) = (uint8_t)s;
            if (s > 0xFFu) {                          /* into the screen before */
                uint8_t old = R(ZROOM_POS);
                if ((int8_t)--R(ZROOM_POS) >= 0) {
                    --R(ZSCR);
                } else {                              /* the room's first screen: stop */
                    R(ZROOM_POS) = old;
                    R(zscreen_xcoord_undo) = 0u;
                    if (R(0x0360u) <= 0x10u) { R(0x0360u) = 0x10u; }
                    goto edges;
                }
            }
        }
        (void)scroll_draw(m);
        return 1;
    }
    if (R(z00) < 0x81u || R(ZROOM_POS) == R(ZROOM_LEN)) { goto edges; }
    if (R(z01) >= 9u) { R(z01) = R(z02); }
    if (R(z01) > 8u) { R(z01) = 8u; }
    if (R(z01) == 0u) { goto edges; }
    {
        unsigned s = (unsigned)R(zscreen_xcoord_undo) + R(z01);
        R(zscreen_xcoord_undo) = (uint8_t)s;
        if (s > 0xFFu) {
            if (++R(ZROOM_POS) == R(ZROOM_LEN)) {     /* the room's last screen */
                R(zscreen_xcoord_undo) = 0u;
                if (R(0x0360u) > 0xF0u) { R(0x0360u) = 0xF0u; }
            }
            ++R(ZSCR);
        }
    }
    (void)scroll_draw(m);
    return 1;
edges:
    return 0;
}

/* LEE31/LEE44 (bank $10 $8006/$81F3): a boss corridor's shutter opening
 * (its tiles off, a row every 4 frames, upward) or shutting (on,
 * downward) -- the game held while it moves.  y: the shutter; x: the
 * caller's X, kept by the sound queue. */
static void shutter(Mm3Machine *m, uint8_t y, uint8_t x, int shut)
{
    uint8_t f4 = R(zbank_data_1_undo);
    R(zbank_data_1_undo) = 0x10u;
    mm3_bankswitch(m);
    mm3_stage_bank(m);
    if (!shut) {
        R(0x95u) = 0u;
        R(0x0780u) = RD(0x80D3u + y);
        R(0x0785u) = R(0x0780u);
        R(0x0781u) = RD(0x80D4u + y);
        R(0x0786u) = (uint8_t)(R(0x0781u) | 0x20u);
        R(0x0782u) = 1u;
        R(0x0787u) = 1u;
        R(0x078Au) = 0x23u;
        R(0x03u) = RD(0x8163u + y);
        R(0x078Bu) = (uint8_t)(R(0x03u) | 0xC0u);
        R(0x04u) = RD(0x8164u + y);
        R(0x078Cu) = 0u;
    } else {
        R(0x0780u) = RD(0x82B0u + y);
        R(0x0784u) = R(0x0780u);
        R(0x0781u) = RD(0x82B1u + y);
        R(0x0785u) = (uint8_t)(R(0x0781u) | 0x20u);
        R(0x0782u) = 0u;
        R(0x0786u) = 0u;
        R(0x95u) = 0u;
        R(0x0788u) = 0x23u;
        R(0x03u) = RD(0x8340u + y);
        R(0x0789u) = (uint8_t)(R(0x03u) | 0xC0u);
        R(0x04u) = RD(0x8341u + y);
        R(0x078Au) = 0u;
    }
    (void)mm3_sfx_queue(m, 0x1Du, x);
    R(z02) = 4u;
    for (;;) {
        uint8_t t, a;
        if (!shut) {
            t = RD(0x80D5u + y);
            R(0x0783u) = RD(0xBB00u + t);
            R(0x0784u) = RD(0xBC00u + t);
            R(0x0788u) = RD(0xBD00u + t);
            R(0x0789u) = RD(0xBE00u + t);
        } else {
            t = RD(0x82B2u + y);
            R(0x0783u) = RD(0xBC00u + t);
            R(0x0787u) = RD(0xBE00u + t);
        }
        R(0x05u) = RD(0x83D0u + R(0x04u));
        a = (uint8_t)((R(0x0640u + R(0x03u)) & R(0x05u)) | RD((shut ? 0x8342u : 0x8165u) + y));
        R(shut ? 0x078Bu : 0x078Du) = a;
        R(0x0640u + R(0x03u)) = a;
        R(shut ? 0x078Cu : 0x078Eu) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        do {
            R(zscreen_pause_flag) = 0u;
            mm3_thread_wait(m);
            ++R(zscreen_pause_flag);
            ++R(0x95u);
        } while (R(0x95u) & 3u);
        ++y;
        if (--R(z02) == 0u) { break; }
        if (!shut) {                                  /* a row up */
            unsigned d = (unsigned)R(0x0781u) - 0x40u;
            R(0x0781u) = (uint8_t)d;
            R(0x0786u) = (uint8_t)(R(0x0781u) | 0x20u);
            R(0x0780u) = (uint8_t)(R(0x0780u) - ((d >> 8) & 1u));
            R(0x0785u) = R(0x0780u);
            R(0x04u) ^= 0x02u;
            if (R(0x04u) != 0x03u) { continue; }
            R(0x03u) = (uint8_t)(R(0x03u) - 8u);
            R(0x078Bu) = (uint8_t)(R(0x03u) | 0xC0u);
        } else {                                      /* a row down */
            unsigned d = (unsigned)R(0x0781u) + 0x40u;
            R(0x0781u) = (uint8_t)d;
            R(0x0785u) = (uint8_t)(R(0x0781u) | 0x20u);
            R(0x0780u) = (uint8_t)(R(0x0780u) + (d >> 8));
            R(0x0784u) = R(0x0780u);
            R(0x04u) ^= 0x02u;
            if (R(0x04u) != 0u) { continue; }
            R(0x03u) = (uint8_t)(R(0x03u) + 8u);
            R(0x0789u) = (uint8_t)(R(0x03u) | 0xC0u);
        }
    }
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    R(zbank_data_1_undo) = f4;
    mm3_bankswitch(m);
}

/* The camera stopped (the second half of LE16A): the screen's edges --
 * into the next room right, or up/down a ladder or a pit. */
static void edges(Mm3Machine *m)
{
    uint8_t y;
    if (R(zscreen_xcoord_undo) != 0u) { return; }
    if (R(0x0360u) < 0x10u) {
        R(0x0360u) = 0x10u;
        goto vertical;
    }
    if (R(0x0360u) < 0xE5u) { goto vertical; }
    if (R(0x0360u) >= 0xF0u) { R(0x0360u) = 0xF0u; }
    y = R(ZROOM);                                     /* @E24A: the room to the right */
    if (!(RD(0xAA40u + y) & 0x20u) || (RD(0xAA41u + y) & 0xC0u) || !(RD(0xAA41u + y) & 0x20u)) { goto vertical; }
    R(z00) = (uint8_t)(RD(0xAA41u + y) & 0x20u);
    if (R(0x22u) == 0x08u && (R(ZSCR) == 0x15u || R(ZSCR) == 0x1Au) && R(0x033Fu) == 0xFCu) { goto vertical; }
    if ((uint8_t)(R(ZSCR) - RD(0xAA30u)) == 2u) {     /* a boss's door: shut while he lives */
        if ((R(0x031Fu) & 0x80u) || R(0x30u) >= 0x0Cu) { goto vertical; }
    }
    if (R(0x22u) == 0x0Fu && R(ZSCR) == 0x08u) {
        int x;
        for (x = 0x0F; x >= 0; --x) {
            if (R(0x0310u + (unsigned)x) & 0x80u) { goto vertical; }
        }
    }
    R(ZROOM_DIR) = R(z00);                            /* @E2A5 */
    R(ZROOM_LEN) = (uint8_t)(RD(0xAA41u + y) & 0x1Fu);
    R(ZROOM_POS) = 0u;
    ++R(ZROOM);
    y = R(zirq_index_undo);
    R(zirq_index_undo) = 0u;
    R(0x76u) = 0u;
    R(0xB3u) = 0u;
    R(0x5Au) = 0u;
    R(zscanline_undo) = 0xE8u;
    if (y == 0x02u) {
        R(zchr_bank_data + 1u) = 0x42u;
        R(ZCOL_SCR) = 0x09u;
        mm3_room_palette(m);
    }
    {                                                 /* a boss corridor's shutter opens */
        unsigned d = (unsigned)R(ZSCR) - RD(0xAA30u);
        if (d <= 0xFFu) {
            if ((uint8_t)d < 3u) {
                shutter(m, RD(0xAA31u + d), (uint8_t)d, 0);
            } else {
                d = (unsigned)R(ZSCR) - RD(0xAA38u);
                if (d <= 0xFFu) { shutter(m, RD(0xAA39u + d), (uint8_t)d, 0); }
            }
        }
    }
    if (R(0x22u) == 0u) {
        int x;
        for (x = 3; x >= 0; --x) { R(0x060Cu + (unsigned)x) = RD(0xAAA2u + (unsigned)x); }
        R(zpalette_update_flag) = 0xFFu;
    }
    R(0x0360u) = 0xE4u;
    auto_scroll(m);
    R(zbank_data_2_undo) = R(0x22u);
    mm3_bankswitch(m);
    {
        unsigned d = (unsigned)R(ZSCR) - RD(0xAA30u);   /* ... and shuts behind him */
        if (d <= 0xFFu) {
            if ((uint8_t)d < 5u) { shutter(m, RD(0xAA30u + d), (uint8_t)d, 1); return; }
            d = (unsigned)R(ZSCR) - RD(0xAA38u);
            if (d <= 0xFFu && d != 0u) { shutter(m, RD(0xAA38u + d), (uint8_t)d, 1); }
        }
    }
    return;
vertical:                                             /* @E33C */
    if (R(0x03C0u) >= 0xE8u) {
        if (R(0x03E0u) & 0x80u) { return; }
        R(0x10u) = 0x40u;
        if (!vertical_room(m)) { return; }
        into_vertical_room(m, 0x40u);
        return;
    }
    if (R(0x03C0u) >= 0x09u || R(0x30u) != 0x03u) { return; }
    R(0x10u) = 0x80u;
    if (!vertical_room(m)) { return; }
    into_vertical_room(m, 0x80u);
}

void mm3_scroll(Mm3Machine *m)
{
    if ((R(ZROOM_DIR) & 0x20u) && follow(m)) { return; }
    edges(m);
}
