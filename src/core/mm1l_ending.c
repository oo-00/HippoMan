/* mm1l_ending.c -- MM1's ending and credits, lifted (docs/MM1_LIFT_PLAN.md,
 * L4): stage $0B's init (5:9129 _jump_to_ending, 7:C426) hands over to bank
 * 6's 6:AB00 _ending: the black edges, the lines of text shown and faded
 * three times, Mega Man beamed down, the walk home under the sunset (the
 * scroll, the palettes and objects of 6:AE4B, Roll and Dr. Light, the text
 * at the middle), the jump, the last words; Start: back to the select
 * (7:C45E).  The fixed bank's helpers are 7:C426-C45D.  Transcribed from
 * the ROM with the lsmmega disassembly's names, cited by bank:address; the
 * 6502's carry is carried where the ROM adds without a CLC. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))

#define Z_SCREEN_UPDATE     0x1Cu
#define Z_ENDING_PTR        0x5Au   /* zending_pointer (2) */
#define Z_ENDING_LINES      0x5Cu   /* zending_string_total_lines */
#define Z_ENDING_INDEX      0x8Bu   /* zending_update_object_palette_index */
#define Z_ENDING_FRAME      0xBDu
#define Z_ENDING_TIMER      0xBEu
#define Z_ENDING_SPAWN      0xC0u   /* zending_spawn_tiles */
#define TABLE               0xAE4Bu /* ending_objects_and_palettes_set_table */

/* 7:C442 _ending_objects_no_xcoord_move: a frame; the ending's timer every
 * 62.  Returns the carry (its CMP #$3E: 1 when the timer ticked). */
static int no_x_move(Mm1lMachine *m)
{
    int c = 0;
    mm1l_sprites(m);
    mm1l_nmi_wait(m);
    if (++R(Z_ENDING_FRAME) == 0x3Eu) {
        ++R(Z_ENDING_TIMER);
        R(Z_ENDING_FRAME) = 0u;
        c = 1;
    } else {
        c = R(Z_ENDING_FRAME) >= 0x3Eu;
    }
    mm1l_bankswitch(m, 6u);                            /* _return_to_ending_bank */
    return c;
}

/* 7:C439 _ending_objects_xcoord_move: Mega Man (slot 0) walked, the camera
 * with him, then a frame. */
static int x_move(Mm1lMachine *m)
{
    mm1l_bankswitch_05(m);
    mm1l_bosses_leftward(m, R(Z_OBJ_RAM_INDEX));
    mm1l_objects_screen_moving(m);
    return no_x_move(m);
}

static uint8_t ptr_rd(Mm1lMachine *m, uint8_t y)        /* LDA (zending_pointer),Y */
{
    return RD((uint16_t)((R(Z_ENDING_PTR) | R(Z_ENDING_PTR + 1u) << 8) + y));
}

/* 6:AE2B (@print_string): a line's update (its length, the PPU address, the
 * tiles) from Y into $0380; $59 past it.  Carry out: 1 (its CPX). */
static void print_string(Mm1lMachine *m, uint8_t y)
{
    uint8_t x = 0xFFu;
    R(Z_OBJ_TILES_SIZE) = ptr_rd(m, y);
    R(0x0C) = (uint8_t)(R(Z_OBJ_TILES_SIZE) + 2u);
    for (;;) {
        if (++y == 0u) { ++R(Z_ENDING_PTR + 1u); }
        if (++x == R(0x0C)) { break; }
        R(A_OBJ_PPU_ADDR + x) = ptr_rd(m, y);
    }
    R(Z_TILES_ADDRESS) = y;
}

/* 6:AE0F (@print_next_string_on_middle): the next credit line as the
 * camera passes each 256 ($3C, down by 2; $FF: a gap).  Carry out: 1. */
static void print_next_string_on_middle(Mm1lMachine *m, uint8_t a)
{
    uint8_t y;
    R(Z_TIMER) = (uint8_t)(R(Z_TIMER) - 2u);
    if (a == 0xFCu) { R(Z_TIMER) = 0xFEu; }
    y = R(Z_TILES_ADDRESS);
    if (ptr_rd(m, y) != 0xFFu) {
        print_string(m, y);
        return;
    }
    if (++y == 0u) { ++R(Z_ENDING_PTR + 1u); }
    R(Z_TILES_ADDRESS) = y;
}

/* 6:AB00 _ending */
void mm1l_ending(Mm1lMachine *m)
{
    uint8_t x, y, a;
    int c, i;
    unsigned s;
    R(A_OBJ_Y) = 0xF8u;
    R(A_OBJ_FROZEN) = 0u;
    R(Z_ENDING_FRAME) = 0u;
    R(Z_ENDING_TIMER) = 0u;
    R(Z_ENDING_INDEX) = 0u;
    R(Z_END_LEFT) = 0x14u;
    R(Z_END_RIGHT) = 0x1Eu;
    R(0x0C) = 0x30u;
    a = 0x30u;
    for (x = 4u; x != 0u; --x) {                       /* the black edges */
        mm1l_generate_object_common(m, a, x);          /* 7:C436 _ending_generate_object */
        R(A_OBJ_POINTER + x) = 0x8Bu;
        R(A_OBJ_FLAG + x) = 0u;
        R(A_OBJ_Y + x) = 0x77u;
        R(A_OBJ_X + x) = R(0x0C);
        a = (uint8_t)(R(0x0C) + 0x40u);                /* (its CLC: the carry) */
        R(0x0C) = a;
    }
    do { c = no_x_move(m); } while (R(Z_ENDING_TIMER) != 1u);
    R(Z_TIMER) = 3u;
    R(Z_ENDING_TIMER) = 0u;
    R(Z_TILES_ADDRESS) = 0u;
    R(Z_ENDING_PTR) = 0xBBu;                           /* ending_string_table, 6:AEBB */
    R(Z_ENDING_PTR + 1u) = 0xAEu;
    do {                                               /* @string_mainloop: three pages of text */
        y = R(Z_TILES_ADDRESS);
        R(Z_ENDING_LINES) = ptr_rd(m, y);
        if (++y == 0u) { ++R(Z_ENDING_PTR + 1u); }
        for (;;) {
            print_string(m, y);
            (void)no_x_move(m);
            y = R(Z_TILES_ADDRESS);
            if (--R(Z_ENDING_LINES) == 0u) { break; }
        }
        R(Z_ENDING_LINES) = 2u;
        for (;;) {                                     /* faded in */
            if ((R(Z_NMI_FRAME) & 7u) == 0u) {
                R(A_BG_PAL + 1u) = RD(0xAB8Du + R(Z_ENDING_LINES));
                mm1l_update_background_palette(m);
                if (--R(Z_ENDING_LINES) & 0x80u) { break; }
            }
            (void)no_x_move(m);
        }
        do { (void)no_x_move(m); } while (R(Z_ENDING_TIMER) != 8u);
        R(Z_ENDING_TIMER) = 0u;
        R(Z_ENDING_FRAME) = 0u;
        R(Z_ENDING_LINES) = 0u;
        for (;;) {                                     /* faded out */
            if ((R(Z_NMI_FRAME) & 7u) == 0u) {
                x = ++R(Z_ENDING_LINES);
                R(A_BG_PAL + 1u) = RD(0xAB8Du + x);
                mm1l_update_background_palette(m);
                if (x == 3u) { break; }
            }
            (void)no_x_move(m);
        }
        R(Z_ENDING_LINES) = 5u;
        R(A_OBJ_PPU_ADDR) = 0x22u;
        R(A_OBJ_PPU_ADDR + 1u) = 0x42u;
        do {                                           /* the lines cleared */
            R(Z_OBJ_TILES_SIZE) = 0x1Cu;
            for (x = 0x1Cu; x != 0u; --x) { R(A_OBJ_PPU_ADDR + 1u + x) = 4u; }
            c = no_x_move(m);
            s = (unsigned)R(A_OBJ_PPU_ADDR + 1u) + 0x40u;
            R(A_OBJ_PPU_ADDR + 1u) = (uint8_t)s;
            R(A_OBJ_PPU_ADDR) = (uint8_t)(R(A_OBJ_PPU_ADDR) + (s >> 8));
        } while (--R(Z_ENDING_LINES) != 0u);
    } while (--R(Z_TIMER) != 0u);
    a = R(Z_TILES_ADDRESS);                            /* Mega Man beamed down */
    R(A_OBJ_Y) = 4u;
    mm1l_checkpoint_ycoord(m);                         /* 7:C430 _got_megaman_ending_landing_ycoord */
    mm1l_bankswitch(m, 6u);
    R(Z_TILES_ADDRESS) = a;
    ++R(Z_ENDING_SCREEN);
    do { c = no_x_move(m); } while (R(A_OBJ_FRAMESET) != 0u);
    R(A_OBJ_FLAG) = 0u;
    R(A_OBJ_POINTER) = 6u;
    R(A_BG_PAL + 1u) = 0x21u;
    mm1l_update_background_palette(m);
    R(Z_TIMER) = 0xFEu;
    for (;;) {                                         /* @ending_mainloop: the walk home */
        for (x = 4u; x != 0u; --x) {                   /* the black edges scroll (the carry runs on) */
            s = (unsigned)R(A_OBJ_X_FRAC + x) + 0xB0u + (unsigned)c;
            R(A_OBJ_X_FRAC + x) = (uint8_t)s;
            s = (unsigned)R(A_OBJ_X + x) + (s >> 8);
            R(A_OBJ_X + x) = (uint8_t)s;
            c = (int)(s >> 8);
        }
        if (R(A_OBJ_Y + 5u) != 0xF8u) {                /* @sunset_move */
            for (x = 5u; x != 8u; ++x) {
                if (R(A_OBJ_Y + x) == 0xF8u) { continue; }
                s = (unsigned)R(A_OBJ_X_FRAC + x) - 0xB0u;
                R(A_OBJ_X_FRAC + x) = (uint8_t)s;
                R(A_OBJ_X + x) = (uint8_t)(R(A_OBJ_X + x) - ((s >> 8) & 1u));
                s = (unsigned)R(A_OBJ_Y_FRAC + x) + 0x0Eu;
                R(A_OBJ_Y_FRAC + x) = (uint8_t)s;
                R(A_OBJ_Y + x) = (uint8_t)(R(A_OBJ_Y + x) + (s >> 8));
                if (R(A_OBJ_Y + x) >= 0x58u) { R(A_OBJ_Y + x) = 0xF8u; }
            }
        }
        /* @objects_move_common: the next set at its screen position */
        x = R(Z_ENDING_INDEX);
        a = RD(TABLE + x);
        R(0x05) = (uint8_t)((a & 0x0Fu) | 0x10u);
        R(0x04) = (uint8_t)(a & 0xF0u);
        s = (unsigned)R(Z_SCREEN_X) - R(0x04);
        R(0x0C) = (uint8_t)s;
        s = (unsigned)R(Z_SCREEN) - R(0x05) - ((s >> 8) & 1u);
        if ((s >> 8) || ((uint8_t)s == 0u && R(0x0C) == 0u)) {   /* @arrived */
            a = RD(TABLE + (uint8_t)(++x));
            if (a < 0xFCu) {                           /* @set_palettes */
                R(0x0C) = a;
                ++x;
                y = RD(TABLE + x);
                ++x;
                do {
                    R(A_BG_PAL + y) = RD(TABLE + x);
                    ++x;
                    ++y;
                } while (--R(0x0C) != 0u);
                R(A_OBJ_PAL) = RD(TABLE + x);
                ++x;
                R(Z_ENDING_INDEX) = x;
                mm1l_update_background_palette(m);
                R(Z_PAL_TYPE) = 0x20u;
            } else {                                   /* @set_objects */
                ++x;
                R(Z_ENDING_INDEX) = x;
                if (a == 0xFEu || a == 0xFDu) {        /* Roll, Dr. Light */
                    x = a == 0xFEu ? 0x10u : 0x11u;
                    R(A_OBJ_POINTER + x) = a == 0xFEu ? 0x8Fu : 0x90u;
                    R(A_OBJ_X + x) = R(Z_SCREEN_X);
                    R(A_OBJ_Y + x) = 0x64u;
                    R(A_OBJ_FLAG + x) = F_RIGHT;
                    R(A_OBJ_FRAMESET + x) = 0u;
                    R(A_OBJ_TIMER + x) = 0u;
                    R(A_OBJ_FROZEN + x) = 0u;
                } else if (a == 0xFFu) {               /* @sunset */
                    R(0x0C) = 0x10u;
                    for (x = 5u, y = 0x8Cu; x != 8u; ++x, ++y) {
                        R(A_OBJ_POINTER + x) = y;
                        R(A_OBJ_X + x) = 0x80u;
                        R(A_OBJ_Y + x) = R(0x0C);
                        R(0x0C) = (uint8_t)(R(0x0C) + 0x10u);
                        R(A_OBJ_FLAG + x) = 0u;
                        R(A_OBJ_Y_FRAC + x) = 0u;
                        R(A_OBJ_X_FRAC + x) = 0u;
                    }
                } else {                               /* $FC: a CHR set, three uploads */
                    R(Z_SPAWN_TILES_INDEX) = 0x0Eu;
                    R(Z_ENDING_SPAWN) = 3u;
                }
            }
        }
        /* @check_spawn */
        if (R(Z_ENDING_SPAWN) != 0u) {
            R(0x01) = R(Z_SPAWN_TILES_INDEX);
            mm1l_spawn_tiles(m);
            if (R(Z_SPAWN_TILES_SIZE) == 0u) {
                R(Z_SPAWN_TILES_INDEX) = (uint8_t)(R(Z_SPAWN_TILES_INDEX) + 2u);
                --R(Z_ENDING_SPAWN);
            }
        }
        R(Z_OBJ_RAM_INDEX) = 0u;
        R(A_OBJ_X_SPEED) = 0u;
        R(A_OBJ_X_SPEED_FRAC) = 0xB0u;
        (void)x_move(m);
        a = R(Z_SCREEN_X);
        if (a != 0u) {
            if (a == R(Z_TIMER)) {
                print_next_string_on_middle(m, a);
                c = 1;
            } else {
                c = a >= R(Z_TIMER);
            }
            continue;
        }
        if (R(Z_SCREEN) != 0x14u) {
            c = R(Z_SCREEN) >= 0x14u;
            continue;
        }
        break;
    }
    R(A_OBJ_POINTER) = 0x91u;                          /* @is_14: home -- the jump */
    R(A_OBJ_Y_SPEED) = 4u;
    R(A_OBJ_Y_SPEED_FRAC) = 0xDFu;
    R(A_OBJ_FRAMESET) = 0u;
    for (;;) {
        s = (unsigned)R(A_OBJ_Y_FRAC) - R(A_OBJ_Y_SPEED_FRAC);
        R(A_OBJ_Y_FRAC) = (uint8_t)s;
        R(A_OBJ_Y) = (uint8_t)(R(A_OBJ_Y) - R(A_OBJ_Y_SPEED) - ((s >> 8) & 1u));
        s = (unsigned)R(A_OBJ_Y_SPEED_FRAC) - 0x40u;
        R(A_OBJ_Y_SPEED_FRAC) = (uint8_t)s;
        R(A_OBJ_Y_SPEED) = (uint8_t)(R(A_OBJ_Y_SPEED) - ((s >> 8) & 1u));
        if (R(A_OBJ_Y_SPEED) & 0x80u) { break; }
        (void)no_x_move(m);
    }
    ++R(A_OBJ_FROZEN + 17u);
    R(Z_TILES_ADDRESS) = 2u;
    x = 0u;
    do {                                               /* the last words, a letter every 8 frames */
        R(Z_ENDING_PTR + 1u) = RD(0xB0ABu + x);        /* ending_string_21 */
        ++x;
        R(A_OBJ_PPU_ADDR) = RD(0xB0ABu + x);
        ++x;
        R(A_OBJ_PPU_ADDR + 1u) = RD(0xB0ABu + x);
        ++x;
        do {
            R(A_OBJ_PPU_DATA) = RD(0xB0ABu + x);
            ++R(Z_OBJ_TILES_SIZE);
            ++x;
            R(Z_ENDING_PTR) = x;
            do { (void)no_x_move(m); } while (R(Z_NMI_FRAME) & 7u);
            ++R(A_OBJ_PPU_ADDR + 1u);
            x = R(Z_ENDING_PTR);
        } while (--R(Z_ENDING_PTR + 1u) != 0u);
    } while (--R(Z_TILES_ADDRESS) != 0u);
    do { (void)no_x_move(m); } while (!(R(Z_JOY1) & 0x08u));
    mm1l_event(m, MM1L_EVT_ENDING_DONE, 0);
    if (m->mega) { mm1l_mega_leave(m, MM1L_MEGA_ENDING); }   /* (the host's) */
    R(Z_ENDING_SCREEN) = 0u;
    R(Z_STAGE_CLEAR) = 1u;
    R(Z_STAGE) = 0u;                                   /* 7:C45E _ending_to_stage_select */
    mm1l_ending_to_stage_select(m);
    (void)i;
}
