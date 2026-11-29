/* mm3_front.c -- Mega Man 3's front end.  See mm3_front.h.  Labels are
 * MM3's addresses; tools/mm3_dis.py lists the code (18:9009, 03:A000). */
#include "core/mm3_front.h"

#include "core/mm3_game.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"
#include "core/mm3_stage.h"

#define R(a)     m->ram[(a) & 0x7FFu]
#define RD(a)    mm3_rd(m, (uint16_t)(a))

#define ZSTAGE     0x22u
#define ZBLOCK     0x28u
#define ZPHASE     0x60u          /* 0 Robot Masters, 9 Doc Robot, $12 Wily */
#define ZDRAWN     0x70u
#define ZOAM       0x97u
#define ZFRAME95   0x95u

/* Bank $18 (title and select) tables. */
#define T_TITLE_CHR     0x9BF7u
#define T_CURSOR_Y      0x9BFFu
#define T_TITLE_MUSIC   0x9BFDu
#define T_PAL_START     0x9C01u
#define T_PALETTES      0x9C03u
#define T_SLIDE_PAL     0x9C23u
#define T_SELECT_PAL    0x9C33u
#define T_INTRO_PAL     0x9C53u
#define T_SLIDE_SCREEN  0x9C63u
#define T_SLIDE_SPEED   0x9C65u
#define T_SLIDE_DIR     0x9C67u
#define T_CURSOR_OAM    0x9C69u
#define T_EYES          0x9C75u
#define T_CELL_STAGE    0x9CE1u
#define T_FRAME_Y       0x9CF3u
#define T_FRAME_X       0x9CFCu
#define T_CORNER_Y      0x9D05u
#define T_CORNER_X      0x9D09u
#define T_STEP          0x9D0Du
#define T_BEATEN_MASK   0x9DEDu

/* Bank $03 (boss intro) tables. */
#define T_TEXT_LO       0xA56Du
#define T_TEXT_HI       0xA580u

/* L939E: text string X (bank $03's list) into the PPU queue, OR'd with $10.
 * `caller_y` is the Y the caller had, which L939E keeps in $04. */
static void text(Mm3Machine *m, uint8_t x, uint8_t caller_y)
{
    uint8_t saved = R(zbank_data_2_undo), y = 0u;
    unsigned p;
    R(0x04u) = caller_y;
    R(0x05u) = x;
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    R(z02) = RD(T_TEXT_LO + x);
    R(0x03u) = RD(T_TEXT_HI + x);
    p = (unsigned)R(z02) | ((unsigned)R(0x03u) << 8);
    for (;;) {
        uint8_t a = (uint8_t)(RD(p + y) | R(0x10u));
        R(ascreen_ppu_address + y) = a;
        if (a & 0x80u) { break; }
        ++y;
        R(ascreen_ppu_address + y) = RD(p + y);
        ++y;
        R(z00) = RD(p + y);
        R(ascreen_ppu_address + y) = R(z00);
        ++y;
        do {
            R(ascreen_ppu_address + y) = RD(p + y);
            ++y;
        } while ((int8_t)--R(z00) >= 0);
    }
    R(zscreen_update_flag) = R(ascreen_ppu_address + y);
    R(zbank_data_2_undo) = saved;
    mm3_bankswitch(m);
}

static void chr_from(Mm3Machine *m, unsigned table)
{
    int y;
    for (y = 5; y >= 0; --y) { R(zchr_bank_data + (unsigned)y) = RD(table + (unsigned)y); }
}

/* LE8B4, LEF8C until the screen is drawn: a frame per four blocks, $10
 * (the nametable) kept across LEF8C -- put back before the frame's wait
 * (the title, L9199) or after it (the select, L935F). */
enum { KEEP_BEFORE_WAIT, KEEP_AFTER_WAIT };
static void draw_screen(Mm3Machine *m, uint8_t screen, int keep)
{
    mm3_screen_pointer(m, screen);
    R(ZDRAWN) = 0u;
    do {
        uint8_t k = R(0x10u);
        mm3_draw_screen_step(m);
        if (keep == KEEP_BEFORE_WAIT) { R(0x10u) = k; }
        mm3_thread_wait(m);
        if (keep == KEEP_AFTER_WAIT) { R(0x10u) = k; }
    } while (R(ZDRAWN) != 0u);
}

/* ---- the select's helpers (bank $18) ------------------------------------- */

static void select_frames(Mm3Machine *m);       /* L995C */
static void select_faces(Mm3Machine *m);        /* L99FA */
static void between_stages(Mm3Machine *m);      /* L9936 */

/* L970B: the Doc Robot phase's frame text, cells Y, Y+2... with X frames
 * between. */
static void cell_text(Mm3Machine *m, uint8_t y, uint8_t x)
{
    R(0x0Fu) = x;
    for (;;) {
        unsigned i = 0u;
        R(z00) = RD(0x9D4Cu + y);
        R(z01) = (uint8_t)(RD(0x9D55u + y) | R(0x10u));
        for (;;) {
            uint8_t a = RD(0x9D5Eu + i);
            unsigned s;
            if (a & 0x80u) { R(ascreen_ppu_address + i) = a; break; }
            s = (unsigned)RD(0x9D5Fu + i) + R(z00);
            R(0x0781u + i) = (uint8_t)s;
            R(ascreen_ppu_address + i) = (uint8_t)(RD(0x9D5Eu + i) + R(z01) + (s >> 8));
            i += 2u;
            R(z02) = RD(0x9D5Eu + i);
            R(ascreen_ppu_address + i) = R(z02);
            ++i;
            do {
                R(ascreen_ppu_address + i) = RD(0x9D5Eu + i);
                ++i;
            } while ((int8_t)--R(z02) >= 0);
        }
        R(zscreen_update_flag) = R(ascreen_ppu_address + i);
        mm3_thread_timer(m, R(0x0Fu));
        do { y = (uint8_t)(y + 2u); } while (y == 4u);
        if (y >= 9u) { return; }
    }
}

/* L9762: the Doc Robot phase's frame tiles, cells 0, 2, 6, 8. */
static void cell_tiles(Mm3Machine *m, uint8_t x)
{
    uint8_t y = 0u;
    int i;
    R(0x0Fu) = x;
    for (i = 3; i >= 0; --i) {
        R(0x0783u + (unsigned)i) = RD(0x9D99u + (unsigned)i);
        R(0x078Au + (unsigned)i) = RD(0x9D9Du + (unsigned)i);
        R(0x0791u + (unsigned)i) = RD(0x9DA1u + (unsigned)i);
        R(0x0798u + (unsigned)i) = RD(0x9DA5u + (unsigned)i);
    }
    for (;;) {
        unsigned s;
        uint8_t a = (uint8_t)(RD(0x9DC9u + y) | R(0x10u));
        R(0x0780u) = a; R(0x0787u) = a; R(0x078Eu) = a; R(0x0795u) = a;
        s = RD(0x9DD2u + y);
        R(0x0781u) = (uint8_t)s;
        s = (s & 0xFFu) + 0x20u;             R(0x0788u) = (uint8_t)s;
        s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x078Fu) = (uint8_t)s;
        s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x0796u) = (uint8_t)s;
        R(0x0782u) = 3u; R(0x0789u) = 3u; R(0x0790u) = 3u; R(0x0797u) = 3u;
        R(0x079Cu) = (uint8_t)(0x23u | R(0x10u));
        R(0x079Du) = (uint8_t)(0xC0u | RD(0x9DA9u + y));
        R(0x079Eu) = 0u;
        R(0x079Fu) = 0x55u;
        R(0x07A0u) = 0xFFu;
        R(zscreen_update_flag) = 0xFFu;
        mm3_thread_timer(m, R(0x0Fu));
        do { y = (uint8_t)(y + 2u); } while (y == 4u);
        if (y >= 9u) { return; }
    }
}

/* L97EC: the Wily phase's centre frame. */
static void centre_frame(Mm3Machine *m)
{
    unsigned s;
    int x;
    uint8_t a = (uint8_t)(RD(0x9DB2u) | R(0x10u));
    R(0x0780u) = a; R(0x0787u) = a; R(0x078Eu) = a; R(0x0795u) = a;
    s = RD(0x9DB3u);
    R(0x0781u) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u;             R(0x0788u) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x078Fu) = (uint8_t)s;
    s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x0796u) = (uint8_t)s;
    R(0x0782u) = 3u; R(0x0789u) = 3u; R(0x0790u) = 3u; R(0x0797u) = 3u;
    for (x = 3; x >= 0; --x) {
        R(0x0783u + (unsigned)x) = RD(0x9DB4u + (unsigned)x);
        R(0x078Au + (unsigned)x) = RD(0x9DB8u + (unsigned)x);
        R(0x0791u + (unsigned)x) = RD(0x9DBCu + (unsigned)x);
        R(0x0798u + (unsigned)x) = RD(0x9DC0u + (unsigned)x);
    }
    for (x = 4; x >= 0; --x) { R(0x079Cu + (unsigned)x) = RD(0x9DC4u + (unsigned)x); }
    a = RD(0x9DC4u);                                  /* A after the loop: $9DC4 */
    R(0x079Cu) = (uint8_t)(a | R(0x10u));
    R(0x07A1u) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
    mm3_thread_wait(m);
    text(m, 0x0Eu, 0xFFu);
}

/* L99DC */
static void phase_frames(Mm3Machine *m)
{
    if (R(ZPHASE) == 0u) { return; }
    cell_text(m, 1u, 1u);
    if (R(ZPHASE) == 0x12u) { cell_text(m, 0u, 1u); }
    cell_tiles(m, 1u);
}

/* L995C: the beaten stages' faces blanked. */
static void select_frames(Mm3Machine *m)
{
    int x;
    phase_frames(m);
    for (x = 8; x >= 0; --x) {
        uint8_t mask = RD(T_BEATEN_MASK + (unsigned)x);
        int blank;
        if (mask != 0u) {
            blank = (mask & R(zgot_weapon_flag)) != 0u;
        } else if (R(ZPHASE) == 0u) {
            blank = 0;
        } else if (R(ZPHASE) == 0x12u) {
            blank = 1;
        } else {
            blank = R(zgot_weapon_flag) == 0xFFu;
        }
        if (blank) {
            unsigned s;
            int y;
            uint8_t a = (uint8_t)(RD(0x9DC9u + (unsigned)x) | R(0x10u));
            R(0x0780u) = a; R(0x0787u) = a; R(0x078Eu) = a; R(0x0795u) = a;
            s = RD(0x9DD2u + (unsigned)x);
            R(0x0781u) = (uint8_t)s;
            s = (s & 0xFFu) + 0x20u;             R(0x0788u) = (uint8_t)s;
            s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x078Fu) = (uint8_t)s;
            s = (s & 0xFFu) + 0x20u + (s >> 8);  R(0x0796u) = (uint8_t)s;
            R(0x0782u) = 3u; R(0x0789u) = 3u; R(0x0790u) = 3u; R(0x0797u) = 3u;
            for (y = 3; y >= 0; --y) {
                R(0x0783u + (unsigned)y) = 0x24u;
                R(0x078Au + (unsigned)y) = 0x24u;
                R(0x0791u + (unsigned)y) = 0x24u;
                R(0x0798u + (unsigned)y) = 0x24u;
            }
            R(0x079Cu) = 0xFFu;
            R(zscreen_update_flag) = 0xFFu;
            mm3_thread_wait(m);
        }
    }
    if (R(ZPHASE) != 0u && R(ZPHASE) == 0x12u) {
        centre_frame(m);
        mm3_thread_wait(m);
    }
}

/* L9A87: the Wily phase's centre face. */
static void wily_face(Mm3Machine *m)
{
    int y;
    for (y = 0x20; y >= 0; y -= 4) {
        R(0x02DCu + (unsigned)y) = RD(0x9DF6u + (unsigned)y);
        R(0x02DDu + (unsigned)y) = RD(0x9DF7u + (unsigned)y);
        R(0x02DEu + (unsigned)y) = RD(0x9DF8u + (unsigned)y);
        R(0x02DFu + (unsigned)y) = RD(0x9DF9u + (unsigned)y);
    }
    for (y = 0x0F; y >= 0; --y) {
        R(0x0610u + (unsigned)y) = RD(0x9E1Au + (unsigned)y);
        R(0x0630u + (unsigned)y) = RD(0x9E1Au + (unsigned)y);
    }
    R(zpalette_update_flag) = 0xFFu;
}

/* L99FA: the faces (sprites from bank $03), the beaten ones hidden. */
static void select_faces(Mm3Machine *m)
{
    uint8_t x = 0u, saved;
    int i;
    if (R(ZPHASE) != 0u) {
        int y;
        R(zchr_bank_data + 1u) = 0x74u;
        mm3_chr_bankswitch_update(m);
        for (y = 0x0F; y >= 0; --y) {
            R(acurrent_background_palette + (unsigned)y) = RD(0x9D36u + (unsigned)y);
            R(0x0620u + (unsigned)y) = RD(0x9D36u + (unsigned)y);
        }
        R(zpalette_update_flag) = 0xFFu;
        x = 0x98u;
    }
    R(z00) = x;
    saved = R(zbank_data_2_undo);
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    x = R(z00);
    do {
        R(0x0200u + x) = RD(0xA231u + x);
        R(0x0201u + x) = RD(0xA232u + x);
        R(0x0202u + x) = RD(0xA233u + x);
        R(0x0203u + x) = RD(0xA234u + x);
        x = (uint8_t)(x + 4u);
    } while (x != 0xCCu);
    R(zbank_data_2_undo) = saved;
    mm3_bankswitch(m);
    for (i = 8; i >= 0; --i) {
        uint8_t mask = RD(T_BEATEN_MASK + (unsigned)i);
        int hide;
        if (mask != 0u) {
            hide = (mask & R(zgot_weapon_flag)) != 0u;
        } else if (R(ZPHASE) == 0u) {
            hide = 0;
        } else if (R(ZPHASE) == 0x12u) {
            wily_face(m);
            hide = 1;
        } else {
            hide = R(zgot_weapon_flag) == 0xFFu;
        }
        if (hide) {
            uint8_t y = RD(0x9DDBu + (unsigned)i);
            R(z00) = RD(0x9DE4u + (unsigned)i);
            do {
                R(0x0200u + y) = 0xF8u;
                y = (uint8_t)(y + 4u);
            } while ((int8_t)--R(z00) >= 0);
        }
    }
}

/* ---- the boss intro (bank $03 $A000) --------------------------------------- */

/* Bank $01 $A000: the boss's sprite CHR and palette (A: which look). */
static void boss_look(Mm3Machine *m, uint8_t a)
{
    R(zbank_data_2_undo) = 0x01u;
    mm3_bankswitch(m);
    mm3_stage_look(m, a);
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
}

static void boss_intro(Mm3Machine *m, uint8_t y)
{
    int x;
    uint8_t a;
    mm3_music_queue(m, 0x33u, 0x10u);         /* X: LEF8C's last */
    R(0x0310u) = 0x80u;
    R(0x0590u) = 0x80u;
    R(0x05D0u) = RD(0xA139u + y);
    R(0x0410u) = RD(0xA14Bu + y);
    R(0x0430u) = RD(0xA15Du + y);
    R(0x0450u) = RD(0xA16Fu + y);
    R(0x0470u) = RD(0xA181u + y);
    R(0x03D0u) = RD(0xA193u + y);
    R(0x0370u) = RD(0xA1A5u + y);
    for (x = 7; x >= 0; --x) {
        R(0x0610u + (unsigned)x) = RD(0xA1D9u + (unsigned)x);
        R(0x0630u + (unsigned)x) = RD(0xA1D9u + (unsigned)x);
    }
    boss_look(m, RD(0xA1B7u + y));
    mm3_chr_bankswitch_update(m);
    R(0x05F0u) = 0u;
    R(0x05B0u) = 0u;
    R(0x0300u) = 0u;
    R(0x99u) = 0x40u;
    do {                                              /* the boss drops in as the screen slides */
        unsigned s = (unsigned)R(zscreen_xcoord_undo) + 4u;
        R(zscreen_xcoord_undo) = (uint8_t)s;
        R(znametable_undo) = (uint8_t)((R(znametable_undo) + (s >> 8)) & 1u);
        mm3_object_move_y(m, 0x10u);
        if ((R(0x0470u) & 0x80u) && R(0x03D0u) > 0x70u) {
            R(0x03D0u) = 0x70u;
        } else {
            s = (unsigned)R(0x0350u) + R(0x0410u);
            R(0x0350u) = (uint8_t)s;
            R(0x0370u) = (uint8_t)(R(0x0370u) + R(0x0430u) + (s >> 8));
        }
        mm3_objects_frame(m);
        R(0x05F0u) = 0u;
    } while (R(zscreen_xcoord_undo) != 0u);
    R(zchr_bank_data + 1u) = 0x7Eu;
    mm3_chr_bankswitch_update(m);
    for (a = 0x3Cu; a != 0u; --a) {
        mm3_objects_frame(m);
        R(0x05F0u) = 0u;
    }
    do { mm3_objects_frame(m); } while (RD(0xA1C9u + R(ZSTAGE)) != R(0x05B0u));
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    if (R(ZPHASE) == 0u) {                            /* the name, a letter every 4 frames */
        R(ascreen_ppu_address) = (uint8_t)(((R(znametable_undo) & 1u) << 2) | 0x22u);
        R(0x0781u) = 0x2Bu;
        R(ascreen_ppu_size) = 0u;
        R(ZFRAME95) = 0u;
        R(0x0784u) = 0xFFu;
        R(z00) = (uint8_t)(R(ZSTAGE) << 1);
        R(0x10u) = (uint8_t)(R(ZSTAGE) * 10u);
        do {
            do {
                R(ascreen_ppu_data) = RD(0xA1E1u + R(0x10u));
                ++R(zscreen_update_flag);
                R(zscreen_pause_flag) = 0u;
                mm3_thread_wait(m);
                ++R(zscreen_pause_flag);
                ++R(ZFRAME95);
            } while ((R(ZFRAME95) & 3u) != 0u);
            ++R(0x10u);
            ++R(0x0781u);
        } while (R(0x0781u) != 0x35u);
    }
    a = 0u;
    do {
        R(zscreen_pause_flag) = 0u;
        mm3_thread_wait(m);
        ++R(zscreen_pause_flag);
    } while (--a != 0u);
    R(zscreen_pause_flag) = 0u;
}

/* ---- the password screen (bank $03 $A593) ------------------------------------- */

#define T_PW_SPRITES   0xA6FFu   /* the screen's six sprites */
#define T_PW_CUR_DY    0xA6F7u   /* the cursor's four corners */
#define T_PW_CUR_DX    0xA6FBu
#define T_PW_X         0xA717u   /* per cell (and the side buttons $24-$26) */
#define T_PW_Y         0xA73Eu
#define T_PW_PAIR_A    0xA9B1u   /* the six pairs of cells */
#define T_PW_PAIR_B    0xA9B7u
#define T_PW_ETANK     0xA9BEu   /* the ten E-tank cells */
#define T_PW_BITS_A    0xA9C8u
#define T_PW_BITS_B    0xA9CEu
#define T_PW_ETANKS    0xA9D5u
#define T_PW_EMPTY     0xA9DFu   /* the thirteen cells that must be empty */
#define T_PW_WPN_A     0xA9ECu
#define T_PW_WPN_B     0xA9F2u
#define PW_CELLS       0x0150u

/* LA681: the cursor's corners round cell $10 + $11. */
static void pw_cursor(Mm3Machine *m)
{
    uint8_t y = (uint8_t)(R(0x10u) + R(0x11u)), x;
    int i;
    R(z00) = RD(T_PW_X + y);
    R(z01) = RD(T_PW_Y + y);
    x = 0x0Cu;
    for (i = 3; i >= 0; --i) {
        R(0x0207u + x) = (uint8_t)(R(z00) + RD(T_PW_CUR_DX + (unsigned)i));
        R(0x0204u + x) = (uint8_t)(R(z01) + RD(T_PW_CUR_DY + (unsigned)i));
        x = (uint8_t)(x - 4u);
    }
}

/* LA6AF: the cursor moves on the 6 x 6 grid ($10 column, $11 row * 6). */
static void pw_move(Mm3Machine *m)
{
    uint8_t p = R(zjoy1_pressed_bits);
    if (p & 0x03u) {
        if (p & 0x01u) {
            if (++R(0x10u) == 6u) { R(0x10u) = 0u; }
        } else if ((int8_t)--R(0x10u) < 0) {
            R(0x10u) = 5u;
        }
    }
    if (p & 0x0Cu) {
        if (!(p & 0x04u)) {
            unsigned d = (unsigned)R(0x11u) - 6u;
            R(0x11u) = (uint8_t)d;
            if (d > 0xFFu) { R(0x11u) = 0x1Eu; }
        } else {
            R(0x11u) = (uint8_t)(R(0x11u) + 6u);
            if (R(0x11u) >= 0x1Fu) { R(0x11u) = 0u; }
        }
    }
}

/* LA88E: what the password gives -- the weapons' energy, lives. */
static void pw_grant(Mm3Machine *m, uint8_t y_in)
{
    unsigned y;
    R(z00) = y_in;
    for (y = 0u; y < 4u; ++y) {
        uint8_t a = R(PW_CELLS + RD(T_PW_PAIR_A + y));
        int second;
        if (a != 0u) {
            R(0xA2u + RD(T_PW_WPN_A + y)) = 0x9Cu;
            second = (a & 1u) != 0u;
        } else {
            second = R(PW_CELLS + RD(T_PW_PAIR_B + y)) != 0u;
        }
        if (second) { R(0xA2u + RD(T_PW_WPN_B + y)) = 0x9Cu; }
    }
    R(0xA9u) = 0x9Cu;
    if (R(0x0164u) != 0u) { R(0xADu) = 0x9Cu; }
    if (R(0x0167u) != 0u || R(0x0171u) == 0xF1u) { R(0xABu) = 0x9Cu; }
    R(0xAEu) = 2u;
}

/* LA765: END -- the password read back into the progress ($60, $61) and
 * the E-tanks.  Returns 1 for a good one (*y: its E-tank cell), 0 if not
 * (*y: the Y the check stopped with, which the error text keeps in $04). */
static int pw_check(Mm3Machine *m, uint8_t *yout)
{
    int y;
    R(ZPHASE) = 0u;
    R(zgot_weapon_flag) = 0u;
    R(zscreen_pause_flag) = 0u;
    for (y = 0x0C; y >= 0; --y) {
        if (R(PW_CELLS + RD(T_PW_EMPTY + (unsigned)y)) != 0u) { *yout = (uint8_t)y; return 0; }
    }
    y = 0;
    for (;;) {
        uint8_t a = R(PW_CELLS + RD(T_PW_PAIR_A + (unsigned)y));
        if (a == 0u) {                                /* @A804 */
            if (R(PW_CELLS + RD(T_PW_PAIR_B + (unsigned)y)) != 0u) {
                R(zgot_weapon_flag) |= RD(T_PW_BITS_B + (unsigned)y);
            }
        } else {
            uint8_t bits;
            if (R(PW_CELLS + RD(T_PW_PAIR_B + (unsigned)y)) != 0u) { *yout = (uint8_t)y; return 0; }
            bits = RD(T_PW_BITS_A + (unsigned)y);
            if (a & 1u) {
                uint8_t both = (uint8_t)(bits | RD(T_PW_BITS_B + (unsigned)y));
                if (both != 0u) { bits = both; }       /* BNE @A7CF, else @A7C4's */
            }
            R(zgot_weapon_flag) |= bits;
        }
        ++y;                                          /* @A7D3 */
        if (y < 4) { continue; }
        if (y == 6) {                                 /* @A816 */
            if (R(zgot_weapon_flag) == 0xFFu) {
                R(ZPHASE) = 0x12u;
                if (R(0x0168u) != 0u) { R(ZPHASE) = 0xFFu; }
            } else if (R(0x0168u) != 0u) {
                *yout = 6u;
                return 0;
            }
            break;
        }
        if (R(ZPHASE) != 0u) { continue; }
        if (R(zgot_weapon_flag) == 0xFFu) {
            R(ZPHASE) = 9u;
            R(zgot_weapon_flag) = 0x3Au;
            continue;
        }
        if ((R(0x0157u) | R(0x0150u) | R(0x015Bu) | R(0x0153u) | R(0x0168u)) != 0u) { *yout = 4u; return 0; }
        break;
    }
    R(z00) = 1u;                                      /* @A833: exactly one E-tank dot */
    for (y = 9; y >= 0; --y) {
        if (R(PW_CELLS + RD(T_PW_ETANK + (unsigned)y)) != 0u) { --R(z00); }
    }
    *yout = 0xFFu;
    if (R(z00) != 0u) { return 0; }
    for (y = 9; y >= 0; --y) {
        if (R(PW_CELLS + RD(T_PW_ETANK + (unsigned)y)) != 0u) { *yout = (uint8_t)y; return 1; }
    }
    return 0;
}

static void pw_frame(Mm3Machine *m)
{
    R(zscreen_pause_flag) = 0u;
    mm3_thread_wait(m);
    ++R(zscreen_pause_flag);
    ++R(ZFRAME95);
}

/* LA593.  Returns 1 when a password is taken (the caller goes on at L9212,
 * to the select), -1 for one past the Wily stages (not lifted: a fault). */
static int password(Mm3Machine *m)
{
    for (;;) {
        int i;
        uint8_t y;
        R(0x11u) = 0u;
        for (i = 0x2F; i >= 0; --i) { R(PW_CELLS + (unsigned)i) = 0u; }
        R(0x10u) = 0x24u;
        for (i = 0x14; i >= 0; i -= 4) {
            R(0x0204u + (unsigned)i) = RD(T_PW_SPRITES + (unsigned)i);
            R(0x0205u + (unsigned)i) = RD(T_PW_SPRITES + 1u + (unsigned)i);
            R(0x0206u + (unsigned)i) = RD(T_PW_SPRITES + 2u + (unsigned)i);
            R(0x0207u + (unsigned)i) = RD(T_PW_SPRITES + 3u + (unsigned)i);
        }
        for (;;) {                                    /* @A5C3: the side buttons */
            uint8_t p = R(zjoy1_pressed_bits);
            if (p & 0x80u) {
                if (R(0x10u) == 0x26u) { break; }     /* END */
                R(0x13u) = (uint8_t)(R(0x10u) & 1u);  /* the dot's colour */
                R(0x10u) = 0u;
                R(0x11u) = 0u;
                for (;;) {                            /* @A66D / @A61C: the grid */
                    pw_move(m);
                    pw_cursor(m);
                    pw_frame(m);
                    p = R(zjoy1_pressed_bits);
                    if (p & 0x40u) {                  /* B: back to the buttons */
                        R(0x10u) = 0x24u;
                        R(0x11u) = 0u;
                        break;
                    }
                    if (p & 0x80u) {
                        uint8_t cell = (uint8_t)(R(0x10u) + R(0x11u)), x = (uint8_t)(cell << 2);
                        if (R(PW_CELLS + cell) & 0x80u) {
                            R(0x021Cu + x) = 0xF8u;
                            R(PW_CELLS + cell) = 0u;
                        } else {
                            R(PW_CELLS + cell) = (uint8_t)(0xF0u | R(0x13u));
                            R(0x021Cu + x) = RD(T_PW_Y + cell);
                            R(0x021Du + x) = (uint8_t)(0xE4u + R(0x13u));
                            R(0x021Eu + x) = 0u;
                            R(0x021Fu + x) = RD(T_PW_X + cell);
                        }
                    }
                }
                continue;
            }
            if (p & 0x03u) {
                if (R(0x10u) != 0x26u) { R(0x10u) = (uint8_t)(R(0x10u) == 0x24u ? 0x25u : 0x24u); }
            } else if (p & 0x0Cu) {
                R(0x10u) = (uint8_t)(R(0x10u) == 0x26u ? 0x24u : 0x26u);
            }
            pw_cursor(m);
            pw_frame(m);
        }
        if (pw_check(m, &y)) {                        /* @A85D */
            pw_grant(m, y);
            R(0xAFu) = RD(T_PW_ETANKS + y);
            R(0x0204u) = 0xF8u;
            if (R(ZPHASE) & 0x80u) { m->scene_first = 1; }      /* past Break Man: JMP LCBCE, the castle */
            return 1;
        }
        R(0x10u) = (uint8_t)((R(znametable_undo) << 2) & 4u);   /* @A77C: wrong */
        text(m, 0x0Fu, y);
        mm3_thread_timer(m, 0xB4u);
        text(m, 0x00u, y);
        for (y = 4u; y != 0u; y = (uint8_t)(y + 4u)) { R(0x0200u + y) = 0xF8u; }
        mm3_thread_wait(m);
    }
}

/* ---- the select (L9258) ----------------------------------------------------- */

/* L9ABC: Wily's cell -- Break Man first, in Hard Man's stage (room $0D,
 * screen $18: id $53 in slot $1F), the stage set up here; the game goes
 * on at READY ($C9B3: the select's return address dropped). */
static int wily_entry(Mm3Machine *m)
{
    mm3_wily_retry(m);
    return R(ZSTAGE);
}

/* L9ABE: the same, after a death there (the select's frame not on the stack). */
void mm3_wily_retry(Mm3Machine *m)
{
    int a;
    mm3_fade_out(m);
    between_stages(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    mm3_objects_clear(m);
    mm3_wr(m, 0xA000u, 1u);
    R(zirq_index_undo) = 0u;
    R(0x9Eu) = 0u;
    R(0x9Fu) = 0u;
    R(zscreen_pause_flag) = 0u;
    R(0x03E0u) = 0u;
    R(0x03C0u) = 0u;
    R(0x29u) = 0x17u;
    R(0x2Au) = 0x20u;
    R(0x0360u) = 0x30u;
    R(0x31u) = 1u;
    R(0x23u) = 1u;
    R(0x2Eu) = 1u;
    R(0x2Bu) = 0x0Du;
    R(ZSTAGE) = 3u;
    R(zbank_data_2_undo) = 3u;
    mm3_bankswitch(m);
    R(0x24u) = 0x1Fu;
    for (a = 0x21; a != 0; --a) {
        R(0x10u) = 1u;
        (void)mm3_draw_column(m);
        mm3_thread_wait(m);
    }
    R(0x2Cu) = 0u;
    R(0x2Du) = 0u;
    R(zchr_bank_data) = 0x50u;
    R(zchr_bank_data + 1u) = 0x52u;
    R(zchr_bank_data + 4u) = 0x1Du;
    R(zchr_bank_data + 5u) = 0x1Eu;
    mm3_chr_bankswitch_update(m);
    for (a = 0x1F; a >= 0; --a) { R(0x0620u + (unsigned)a) = RD(0x9E2Au + (unsigned)a); }
    R(zirq_nametable_address) = 0x2Au;
    R(0x031Fu) = 0x80u;                               /* Break Man */
    R(0x059Fu) = 0x94u;
    R(0x033Fu) = 0x53u;
    R(0x04FFu) = 0x18u;
    R(0x049Fu) = 0xC2u;
    R(0x043Fu) = 1u;
    mm3_fall_speed(m, 0x1Fu);
    mm3_set_anim(m, 0x1Fu, 0x99u);
    R(0xF9u) = 0x18u;
    R(0x0380u) = 0x18u;
    R(0x039Fu) = 0x18u;
    R(0x037Fu) = 0xC0u;
    R(0x04BFu) = 2u;
    R(0x041Fu) = 0u;
    R(0x03FFu) = 0u;
    R(0x03DFu) = 0u;
    R(0x051Fu) = 0u;
    R(0x053Fu) = 0u;
    R(0x055Fu) = 0u;
    R(0x057Fu) = 0u;
    R(0x0100u) = 0u;
    R(0x0101u) = 0u;
    R(0x0102u) = 0u;
    R(0x0103u) = 0u;
    R(0x0360u) = 0x30u;
    mm3_music_queue(m, 0x0Cu, 0x1Fu);
    mm3_thread_wait(m);
    mm3_fade_in(m);
    m->enter_ready = 1;
}

/* The select's pick (in stage_select): cell y (the phase added) is stage c --
 * the boss's intro drawn, the stage's number returned. */
static int pick_stage(Mm3Machine *m, uint8_t y, uint8_t c)
{
    uint8_t nt;
    int i;
    R(ZSTAGE) = c;
    R(0x0Fu) = y;
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    R(zchr_bank_data + 1u) = 0x76u;
    mm3_chr_bankswitch_update(m);
    nt = R(znametable_undo);
    R(znametable_undo) = (uint8_t)(nt ^ 1u);
    R(0x10u) = (uint8_t)((nt & 1u) << 2);
    R(zscreen_pause_flag) = 0u;
    draw_screen(m, 3u, KEEP_AFTER_WAIT);
    for (i = 0x0F; i >= 0; --i) {
        R(acurrent_background_palette + (unsigned)i) = RD(T_INTRO_PAL + (unsigned)i);
        R(0x0620u + (unsigned)i) = RD(T_INTRO_PAL + (unsigned)i);
    }
    R(zpalette_update_flag) = 0xFFu;
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    boss_intro(m, R(0x0Fu));
    return R(ZSTAGE);
}

static int stage_select(Mm3Machine *m)
{
    for (;;) {
        uint8_t p = R(zjoy1_pressed_bits), c;
        int i;
        if (m->mega_picture && ++m->mega_picture > 6) { return -1; }   /* (the Mega Game's band: drawn, left) */
        if (p & 0x90u) {                              /* Start or A */
            uint8_t y;
            mm3_objects_clear(m);
            y = (uint8_t)(R(0x12u) + R(0x13u));
            if (y == 4u && R(ZPHASE) == 0x12u) { return wily_entry(m); }   /* L9ABC */
            if (!(R(zgot_weapon_flag) & RD(T_BEATEN_MASK + y)) && R(ZPHASE) < 0x0Au) {
                y = (uint8_t)(y + R(ZPHASE));
                c = RD(T_CELL_STAGE + y);
                if (!(c & 0x80u)) { return pick_stage(m, y, c); }
            }
        } else {
            if (p & 0x03u) {
                c = (uint8_t)(R(0x12u) + RD(T_STEP + (p & 0x03u)));
                if (c < 3u) { R(0x12u) = c; mm3_sfx_queue(m, 0x1Bu, 0xFFu); }
            }
            p = R(zjoy1_pressed_bits);
            if (p & 0x0Cu) {
                c = (uint8_t)(R(0x13u) + RD(T_STEP + (p & 0x0Cu)));
                if (c < 7u) { R(0x13u) = c; mm3_sfx_queue(m, 0x1Bu, 0xFFu); }
            }
            {
                uint8_t cell = (uint8_t)(R(0x12u) + R(0x13u)), x, y;
                R(z00) = cell;
                R(z01) = (uint8_t)(cell << 2);
                x = (uint8_t)((cell << 3) + R(z01));
                for (y = 0u; y != 0x18u; y = (uint8_t)(y + 4u)) {
                    R(0x0299u + y) = RD(T_EYES + x);
                    R(0x029Au + y) = RD(T_EYES + 1u + x);
                    x = (uint8_t)(x + 2u);
                }
                R(z00) = RD(T_FRAME_Y + cell);
                R(z01) = RD(T_FRAME_X + cell);
                R(z02) = (uint8_t)(((R(ZFRAME95) >> 3) & 1u) + 0xE4u);
                y = 0xC8u;
                for (i = 3; i >= 0; --i) {
                    R(0x0200u + y) = (uint8_t)(R(z00) + RD(T_CORNER_Y + (unsigned)i));
                    R(0x0203u + y) = (uint8_t)(R(z01) + RD(T_CORNER_X + (unsigned)i));
                    R(0x0201u + y) = R(z02);
                    y = (uint8_t)(y - 4u);
                }
            }
        }
        R(zscreen_pause_flag) = 0u;                   /* L92F2 */
        mm3_thread_wait(m);
        ++R(zscreen_pause_flag);
        ++R(ZFRAME95);
    }
}

/* L9155: the slide to the select (or the password menu), split by IRQs;
 * from_9212: the way in after the password screen (L9212). */
static int slide(Mm3Machine *m, int from_9212)
{
    uint8_t y;
    int i;
    if (from_9212) { goto l9212; }
    for (;;) {
        R(0x0200u) = 0xF8u;                           /* L9155: the slide, split by IRQs */
        ++R(zrender_flag);
        R(zscanline_undo) = 0x58u;
        R(zirq_index_undo) = 0x07u;
        do {
            unsigned s = (unsigned)R(zscreen_xcoord_undo) + R(0x10u);
            R(zscreen_xcoord_undo) = (uint8_t)s;
            R(znametable_undo) = (uint8_t)((R(znametable_undo) + R(0x11u) + (s >> 8)) & 1u);
            R(zrender_flag) = 0u;
            mm3_thread_wait(m);
            ++R(zrender_flag);
        } while (R(zscreen_xcoord_undo) != 0u);
        y = 0x10u;
        if (!(R(0x11u) & 0x80u)) {
            R(0x10u) = (uint8_t)((R(znametable_undo) ^ 1u) << 2);
            R(zrender_flag) = 0u;
            draw_screen(m, 1u, KEEP_BEFORE_WAIT);
            select_frames(m);
            text(m, 0x03u, 0xFFu);                    /* Y: L995C's loops end at $FF */
            mm3_thread_wait(m);
            text(m, 0x04u, 0xFFu);
            R(znametable_undo) ^= 1u;
            y = 0u;
            R(zchr_bank_data + 1u) = 0x7Eu;
            mm3_chr_bankswitch_update(m);
        }
        for (i = 0; i < 0x10; ++i) {                  /* L91C8 */
            R(acurrent_background_palette + (unsigned)i) = RD(T_SELECT_PAL + y);
            ++y;
        }
        R(zpalette_update_flag) = 0xFFu;
        R(0x12u) = 1u;
        R(0x13u) = 3u;
        if (!(R(0x11u) & 0x80u)) {
            select_faces(m);
            return stage_select(m);
        }
        /* The password slide: GAME START / PASS WORD again (L91EC). */
        R(0x0200u) = 0xB7u; R(0x0201u) = 0xEDu; R(0x0202u) = 0x00u; R(0x0203u) = 0x40u;
        for (;;) {
            uint8_t p = (uint8_t)(R(zjoy1_pressed_bits) & 0x0Cu);
            if (p != 0u) { R(0x0200u) = (p & 0x08u) ? 0xB7u : 0xC7u; }
            R(zrender_flag) = 0u;
            mm3_thread_wait(m);
            ++R(zrender_flag);
            if (R(zjoy1_pressed_bits) & 0x10u) { break; }
        }
        if (R(0x0200u) != 0xB7u) {                    /* LA593: the password screen */
            R(zbank_data_2_undo) = 0x03u;
            mm3_bankswitch(m);
            if (password(m) < 0) { return -1; }
            if (m->scene_first) { return R(ZSTAGE); } /* past Break Man: on to $CBCE (mm3_game_run) */
        }
l9212:
        for (y = 4u; y != 0u; y = (uint8_t)(y + 4u)) { R(0x0200u + y) = 0xF8u; }
        R(zbank_data_2_undo) = 0x13u;
        mm3_bankswitch(m);
        mm3_music_queue(m, 0x10u, 0x10u);
        R(ZDRAWN) = 0u;
        R(ZBLOCK) = 0u;
        mm3_screen_pointer(m, 4u);
        do {
            R(zrender_flag) = 0u;
            R(0x10u) = 0u;
            mm3_draw_screen_step(m);
            mm3_thread_wait(m);
        } while (R(ZDRAWN) != 0u);
        R(0x10u) = 4u;
        R(0x11u) = 0u;
        R(zchr_bank_data) = 0x7Cu;
        mm3_chr_bankswitch_update(m);
    }
}

/* ---- after a stage (L9410) ------------------------------------------------------- */

/* L9936: the stage's state cleared for the screens between stages. */
static void between_stages(Mm3Machine *m)
{
    mm3_wr(m, 0xA000u, 0u);
    R(0x59u) = 0u;
    R(0xF9u) = 0u;
    R(0x0380u) = 0u;
    R(0x03E0u) = 0u;
    R(0xB1u) = 0u;
    R(0xB2u) = 0u;
    R(0xB3u) = 0u;
    R(znametable_undo) = 0u;
    R(zscreen_xcoord_undo) = 0u;
    R(0xA1u) = 0u;
    R(0xB4u) = 0u;
    R(0xA0u) = 0u;
    R(0x9Eu) = 0u;
    R(0x9Fu) = 0u;
    R(ZDRAWN) = 0u;
}

/* LFD6E: a frame of the objects, the banks kept. */
static void objects_frame(Mm3Machine *m)
{
    uint8_t f4 = R(zbank_data_1_undo), f5 = R(zbank_data_2_undo);
    R(ZOAM) = 4u;
    mm3_objects_draw_wait(m);
    R(zbank_data_2_undo) = f5;
    R(zbank_data_1_undo) = f4;
    mm3_bankswitch(m);
}

/* L954A: palette group y's colours brought up into the group after it, a
 * step every 4 frames; for group 7 (the weapon), then its colours flash
 * with Mega Man's (L9509). */
static void colours_in(Mm3Machine *m, uint8_t y)
{
    R(0x10u) = 0x30u;
    R(0x11u) = y;
    for (;;) {
        int x;
        y = R(0x11u);
        for (x = 3; x >= 0; --x) {
            uint8_t a = R(acurrent_background_palette + y);
            R(0x0604u + y) = (a >= R(0x10u)) ? (uint8_t)(a - R(0x10u)) : 0x0Fu;
            --y;
        }
        R(zpalette_update_flag) = y;
        mm3_thread_timer(m, 4u);
        {
            int borrow = R(0x10u) < 0x10u;
            R(0x10u) = (uint8_t)(R(0x10u) - 0x10u);     /* stored before the test: $F0 at the end */
            if (borrow) { break; }
        }
    }
    if (R(0x11u) != 7u) {
        mm3_thread_timer(m, 0x1Eu);
        return;
    }
    R(0x10u) = 0x10u;                                 /* @9509 */
    do {
        y = 3u;
        if (!(R(0x10u) & 1u)) {
            uint8_t x = (uint8_t)((R(ZSTAGE) << 3) | 3u);
            do {
                R(0x0610u + y) = RD(0x9BB7u + x);
                R(0x0618u + y) = RD(0x9BBBu + x);
                --x;
            } while (--y != 0u);
        } else {
            do {
                R(0x0610u + y) = R(0x0630u + y);
                R(0x0618u + y) = R(0x0638u + y);
            } while (--y != 0u);
        }
        ++R(zpalette_update_flag);
        mm3_thread_timer(m, 2u);
    } while ((int8_t)--R(0x10u) >= 0);
}

#define T_PW_SHOW   0xA9B1u      /* bank 3: the dots a password shows */
#define T_PW_SHOW_A 0xA9B7u

/* L03_A985 / A988: dot a (colour $13) on the grid, into $0150 and OAM. */
static void pw_dot(Mm3Machine *m, uint8_t a)
{
    uint8_t x = (uint8_t)(a << 2);
    R(PW_CELLS + a) = (uint8_t)(0xF0u | R(0x13u));
    R(0x021Cu + x) = RD(T_PW_Y + a);
    R(0x021Du + x) = (uint8_t)(0xE4u + R(0x13u));
    R(0x021Eu + x) = 0u;
    R(0x021Fu + x) = RD(T_PW_X + a);
}

/* A pair of the got-weapon bits ($10 & mask) as a dot: one set -- the
 * odd bit's own dot or the even's; both -- the second colour. */
static void pw_pair(Mm3Machine *m, uint8_t y, uint8_t mask, uint8_t odd)
{
    uint8_t a;
    R(0x13u) = 0u;
    a = (uint8_t)(R(0x10u) & mask);
    if (a == 0u) { return; }
    if (a == mask) {
        ++R(0x13u);
    } else if (!(a & odd)) {
        R(z00) = y;
        pw_dot(m, RD(T_PW_SHOW_A + y));
        return;
    }
    R(z00) = y;
    pw_dot(m, RD(T_PW_SHOW + y));
}

/* L03_A8DD: the password for the game so far, as dots. */
static void pw_show(Mm3Machine *m)
{
    uint8_t y;
    R(0x10u) = (R(ZPHASE) != 0u) ? 0xFFu : R(zgot_weapon_flag);
    for (y = 0u; y != 4u; ++y) {
        pw_pair(m, y, 0x03u, 0x01u);
        R(0x10u) = (uint8_t)(R(0x10u) >> 2);
    }
    R(0x10u) = R(zgot_weapon_flag);
    if (R(ZPHASE) != 0u) {
        if (R(ZPHASE) >= 0x12u) { R(0x10u) = 0xFFu; }
        pw_pair(m, 4u, 0x05u, 0x01u);
        pw_pair(m, 5u, 0xC0u, 0x40u);
        if (R(ZPHASE) & 0x80u) {
            R(0x13u) = 0u;
            R(z00) = 0x0Cu;
            pw_dot(m, RD(T_PW_SHOW + 0x0Cu));
        }
    }
    R(0x13u) = 0u;                                    /* the E-tanks */
    y = (uint8_t)(((R(0xAFu) >= 9u) ? 9u : R(0xAFu)) + 0x0Du);
    R(z00) = y;
    pw_dot(m, RD(T_PW_SHOW + y));
}

int mm3_game_over(Mm3Machine *m)                     /* L985D */
{
    int i;
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    mm3_music_queue(m, 0x0Eu, 0u);
    between_stages(m);
    R(znametable_undo) = 1u;
    R(zscreen_ycoord) = 0u;
    mm3_screen_pointer(m, 2u);
    do {
        R(0x10u) = 4u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    R(zchr_bank_data) = 0x7Cu;
    R(zchr_bank_data + 1u) = 0x76u;
    R(zchr_bank_data + 4u) = 0x36u;
    R(zchr_bank_data + 5u) = 0x34u;
    mm3_chr_bankswitch_update(m);
    for (i = 0x0F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x9C43u + (unsigned)i); }
    for (i = 0x0F; i >= 0; --i) { R(0x0630u + (unsigned)i) = RD(0x9C23u + (unsigned)i); }
    mm3_thread_wait(m);
    R(0x10u) = 4u;
    text(m, 0x01u, 0xFFu);                            /* GAME OVER */
    R(zscanline_undo) = 0x58u;
    R(zirq_index_undo) = 0x07u;
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    if (!m->mega) { pw_show(m); }                     /* (the Mega Game has no passwords) */
    mm3_thread_wait(m);
    mm3_fade_in(m);
    mm3_thread_timer(m, 0x78u);
    R(0x10u) = 4u;
    text(m, 0x02u, 0xFFu);                            /* CONTINUE / STAGE SELECT */
    R(0x0200u) = 0xB7u;                               /* L93E9: the cursor */
    R(0x0201u) = 0xEDu;
    R(0x0202u) = 0x00u;
    R(0x0203u) = 0x40u;
    for (;;) {
        uint8_t p = (uint8_t)(R(zjoy1_pressed_bits) & 0x0Cu);   /* L93FE */
        if (p != 0u) { R(0x0200u) = (p & 0x08u) ? 0xB7u : 0xC7u; }
        if (R(zjoy1_pressed_bits) & 0x10u) { break; }
        mm3_thread_wait(m);
    }
    for (i = 0x0B; i >= 0; --i) {
        if (R(0xA2u + (unsigned)i) & 0x80u) { R(0xA2u + (unsigned)i) = 0x9Cu; }
    }
    if (R(0x0200u) != 0xC7u) {                        /* STAGE SELECT */
        if (m->mega) { m->mega_result = MM3_MEGA_QUIT; return -1; }   /* the Mega Game's select */
        if (R(ZSTAGE) >= 0x0Cu) {                     /* L03_A879: in Wily's castle -- the castle scene again */
            int y;
            R(zbank_data_2_undo) = 0x03u;
            mm3_bankswitch(m);
            R(0x74u) = 0x80u;
            R(0x75u) = 0u;
            for (y = 0x1F; y >= 0; --y) { R(0x0150u + (unsigned)y) = 0u; }
            return 4;                                 /* (the return dropped: JMP LCBCE) */
        }
        if (slide(m, 1) < 0) { return -1; }
    }
    R(0xAEu) = 2u;
    if (R(ZPHASE) == 0x12u) { mm3_wily_retry(m); return 5; }   /* L9ABC: Break Man again (the return dropped) */
    return 1;
}

/* @958A: the eight (or the four Doc Robots) beaten -- the select drawn again
 * for the next phase: the Doc Robots' ($60 = 9, the eight's bits kept as
 * $3A), or Wily's ($60 = $12, his face in the middle). */
static int phase_select_ex(Mm3Machine *m, int rm);

static int phase_select(Mm3Machine *m) { return phase_select_ex(m, 0); }

/* (rm: the Mega Game's band -- the eight's select as it stands, no phase
 * changed) */
static int phase_select_ex(Mm3Machine *m, int rm)
{
    int i;
    mm3_fade_out(m);
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    between_stages(m);
    mm3_music_queue(m, 0x10u, 0u);
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    mm3_screen_pointer(m, 1u);
    R(ZDRAWN) = 0u;
    do {
        R(0x10u) = 0u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    R(0x10u) = 0u;
    select_frames(m);
    R(0x10u) = 0u;
    text(m, 0x03u, 0xFFu);
    mm3_thread_wait(m);
    text(m, 0x04u, 0xFFu);
    mm3_thread_wait(m);
    mm3_screen_pointer(m, 4u);
    R(ZDRAWN) = 0u;
    do {
        R(0x10u) = 4u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    R(zchr_bank_data) = 0x7Cu;
    R(zchr_bank_data + 1u) = 0x7Eu;
    R(zchr_bank_data + 4u) = 0x36u;
    R(zchr_bank_data + 5u) = 0x34u;
    mm3_chr_bankswitch_update(m);
    for (i = 0x0F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x9C33u + (unsigned)i); }
    for (i = 0x0F; i >= 0; --i) { R(0x0630u + (unsigned)i) = RD(0x9C23u + (unsigned)i); }
    mm3_thread_wait(m);
    select_faces(m);
    R(zpalette_update_flag) = 0u;
    mm3_thread_wait(m);
    R(zscanline_undo) = 0x58u;
    R(zirq_index_undo) = 0x07u;
    mm3_thread_wait(m);
    mm3_fade_in(m);
    if (rm) {
    } else if (R(ZPHASE) != 0u) {                     /* the Doc Robots done: Wily */
        R(ZPHASE) = 0x12u;
        R(0x10u) = 0u;
        cell_text(m, 0u, 0x19u);
        centre_frame(m);
        wily_face(m);
    } else {
        mm3_thread_timer(m, 0xF0u);
        R(zgot_weapon_flag) = (uint8_t)(0x3Au | m->mega_doc);   /* (the Mega Game's: those beaten) */
        R(ZPHASE) = 9u;
        R(zchr_bank_data + 1u) = 0x74u;
        mm3_chr_bankswitch_update(m);
        for (i = 0x0F; i >= 0; --i) {
            R(acurrent_background_palette + (unsigned)i) = RD(0x9D36u + (unsigned)i);
            R(0x0620u + (unsigned)i) = RD(0x9D36u + (unsigned)i);
        }
        R(zpalette_update_flag) = 0xFFu;
        R(0x10u) = 0u;
        cell_text(m, 1u, 0x19u);
        cell_tiles(m, 0x19u);
    }
    R(0x12u) = 1u;
    R(0x13u) = 3u;
    return stage_select(m);
}

int mm3_after_stage(Mm3Machine *m)
{
    int i;
    uint8_t y, st;
    for (i = 0x0B; i >= 0; --i) {                     /* the weapons refilled */
        if (R(0xA2u + (unsigned)i) & 0x80u) { R(0xA2u + (unsigned)i) = 0x9Cu; }
    }
    if (R(ZSTAGE) < 0x08u) {                          /* the weapon's screen */
        mm3_fade_out(m);
        R(ZOAM) = 4u;
        mm3_objects_clear_oam(m);
        mm3_thread_wait(m);
        mm3_music_queue(m, 0x35u, 0u);
        between_stages(m);
        st = R(ZSTAGE);
        R(ZSTAGE) = 0x14u;
        mm3_screen_pointer(m, 7u);
        do {
            R(0x10u) = 0u;
            mm3_draw_screen_step(m);
            mm3_thread_wait(m);
        } while (R(ZDRAWN) != 0u);
        R(ZSTAGE) = st;
        R(0x10u) = 0u;
        text(m, 0x05u, 0xFFu);
        mm3_thread_wait(m);
        text(m, (uint8_t)(R(ZSTAGE) + 6u), 0xFFu);
        for (i = 5; i >= 0; --i) { R(zchr_bank_data + (unsigned)i) = RD(0x9D46u + (unsigned)i); }
        mm3_chr_bankswitch_update(m);
        for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(0x9D16u + (unsigned)i); }
        R(0x0360u) = 0x80u;
        R(0x03C0u) = 0xE8u;
        mm3_set_anim(m, 0u, 0xB0u);
        R(0x0580u) &= 0xBFu;
        mm3_thread_wait(m);
        mm3_fade_in(m);
        do {                                          /* he flies in */
            if (R(0x03C0u) != 0x74u) {
                R(0x03C0u) = (uint8_t)(R(0x03C0u) - 4u);
                R(0x05E0u) = 0u;
            }
            if (R(0x05A0u) == 2u) { mm3_set_anim(m, 0u, 0x1Au); }
            objects_frame(m);
        } while (R(0x05C0u) != 0x1Au);
        mm3_thread_timer(m, 0x3Cu);
        while (R(0x0360u) != 0xC0u) {
            R(0x0360u) = (uint8_t)(R(0x0360u) + 2u);
            objects_frame(m);
        }
        mm3_thread_timer(m, 0x3Cu);
        R(zscreen_pause_flag) = 0u;
        colours_in(m, 0x03u);
        colours_in(m, 0x07u);
        colours_in(m, 0x0Bu);
        mm3_thread_timer(m, 0xB4u);
    }
    if (R(zgot_weapon_flag) == 0xFFu) { return phase_select(m); }   /* @958A */
    mm3_fade_out(m);                                  /* @968C: the password */
    R(ZOAM) = 4u;
    mm3_objects_clear_oam(m);
    mm3_thread_wait(m);
    between_stages(m);
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    R(znametable_undo) = 1u;
    mm3_screen_pointer(m, 2u);
    do {
        R(0x10u) = 4u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    R(zchr_bank_data) = 0x7Cu;
    R(zchr_bank_data + 1u) = 0x76u;
    R(zchr_bank_data + 4u) = 0x36u;
    R(zchr_bank_data + 5u) = 0x34u;
    mm3_chr_bankswitch_update(m);
    for (i = 0x0F; i >= 0; --i) {
        R(0x0620u + (unsigned)i) = RD(0x9C43u + (unsigned)i);
        R(0x0630u + (unsigned)i) = RD(0x9C23u + (unsigned)i);
    }
    R(0x10u) = 4u;
    text(m, 0x12u, 0xFFu);
    mm3_thread_wait(m);
    R(zbank_data_2_undo) = 0x03u;
    mm3_bankswitch(m);
    pw_show(m);
    mm3_fade_in(m);
    while (!(R(zjoy1_pressed_bits) & 0x90u)) { mm3_thread_wait(m); }
    (void)y;
    return slide(m, 1);
}

/* ---- the title (L9009) --------------------------------------------------------- */

static int title(Mm3Machine *m)
{
    int i;
    uint8_t y;
    mm3_fade_out(m);
    mm3_thread_wait(m);
    mm3_disable_render(m);
    chr_from(m, T_TITLE_CHR);
    mm3_chr_bankswitch(m);
    mm3_init_ppu(m, 0x20u, 0x24u, 0x00u);
    mm3_enable_render(m);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(T_PALETTES + (unsigned)i); }
    R(0x10u) = 0u;
    text(m, 0x10u, 0xFFu);                            /* the copyright */
    mm3_thread_wait(m);
    text(m, 0x11u, 0xFFu);
    mm3_thread_wait(m);
    mm3_fade_in(m);
    mm3_thread_timer(m, 0xB4u);
    mm3_fade_out(m);
    mm3_thread_wait(m);
    mm3_disable_render(m);
    chr_from(m, T_TITLE_CHR);
    mm3_chr_bankswitch(m);
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    R(ZBLOCK) = 0u;
    do {                                              /* the title picture, a block a frame */
        R(0x10u) = 0u;
        mm3_draw_block_row(m, 0u);
        mm3_screen_update_init(m);
        mm3_thread_wait(m);
        ++R(ZBLOCK);
    } while ((R(ZBLOCK) & 0x3Fu) != 0u);
    for (i = 0x1F; i >= 0; --i) { R(0x0620u + (unsigned)i) = RD(T_PALETTES + (unsigned)i); }
    mm3_thread_wait(m);
    mm3_enable_render(m);
    for (i = 3; i >= 0; --i) { R(0x0200u + (unsigned)i) = RD(T_CURSOR_OAM + (unsigned)i); }
    R(zrender_flag) = 0u;
    R(zbank_data_2_undo) = 0x13u;
    mm3_bankswitch(m);
    mm3_fade_in(m);
    while (!(R(zjoy1_pressed_bits) & 0x10u)) {        /* GAME START / PASS WORD */
        uint8_t p = (uint8_t)(R(zjoy1_pressed_bits) & 0x0Cu);
        if (p != 0u) { R(0x0200u) = RD(T_CURSOR_Y + (p >> 3)); }
        mm3_thread_wait(m);
    }
    R(zchr_bank_data + 4u) = 0x36u;
    R(zchr_bank_data + 5u) = 0x34u;
    mm3_chr_bankswitch(m);
    for (i = 0x0F; i >= 0; --i) { R(0x0610u + (unsigned)i) = RD(T_SLIDE_PAL + (unsigned)i); }
    R(zpalette_update_flag) = 0xFFu;
    y = (uint8_t)(R(0x0200u) == 0x97u ? 0u : 1u);
    R(0x0Fu) = y;
    mm3_music_queue(m, RD(T_TITLE_MUSIC + y), 6u);   /* X: _chr_bankswitch's */
    R(ZOAM) = 4u;                                     /* $70 = 0 first, below */
    R(ZDRAWN) = 0u;
    mm3_screen_pointer(m, RD(T_SLIDE_SCREEN + y));
    mm3_objects_clear_oam(m);
    do {
        R(0x10u) = 4u;
        mm3_draw_screen_step(m);
        mm3_thread_wait(m);
    } while (R(ZDRAWN) != 0u);
    y = R(0x0Fu);
    if (y != 0u) {
        R(0x10u) = 4u;
        text(m, 0x00u, y);
    }
    R(0x10u) = RD(T_SLIDE_SPEED + y);
    R(0x11u) = RD(T_SLIDE_DIR + y);
    mm3_disable_render(m);
    {
        uint8_t x = RD(T_PAL_START + y);
        for (i = 0; i < 0x10; ++i) {
            R(acurrent_background_palette + (unsigned)i) = RD(T_PALETTES + x);
            R(0x0620u + (unsigned)i) = RD(T_PALETTES + x);
            ++x;
        }
    }
    R(zpalette_update_flag) = 0x10u;
    mm3_init_ppu(m, 0x20u, 0x24u, 0x00u);
    mm3_enable_render(m);
    return slide(m, 0);
}

int mm3_front_run(Mm3Machine *m)
{
    mm3_wr(m, 0x2000u, R(zppu_ctrl));                 /* $C8D0: the main thread */
    mm3_thread_wait(m);
    R(0xE4u) = 0x88u;
    R(zirq_flag) = 1u;
    mm3_music_queue(m, 0x00u, 0xBFu);         /* X: the TXS's $BF */
    R(0x99u) = 0x40u;
    R(zbank_data_1_undo) = 0x18u;
    mm3_bankswitch(m);
    return title(m);
}

/* ---- the Mega Game (N7): the port's own entries ------------------------------------ */

/* $C8D0's start, then the title's PPU (its CHR, both nametables cleared,
 * rendering on) -- what the select and the intro draw over. */
static void mega_power_on(Mm3Machine *m)
{
    mm3_wr(m, 0x2000u, R(zppu_ctrl));
    mm3_thread_wait(m);
    R(0xE4u) = 0x88u;
    R(zirq_flag) = 1u;
    mm3_music_queue(m, 0x00u, 0xBFu);
    R(0x99u) = 0x40u;
    R(zbank_data_1_undo) = 0x18u;
    mm3_bankswitch(m);
    mm3_disable_render(m);
    chr_from(m, T_TITLE_CHR);
    mm3_chr_bankswitch(m);
    mm3_init_ppu(m, 0x20u, 0x24u, 0x00u);
    mm3_enable_render(m);
}

/* The progress as a password would give it: $61, and each weapon owned
 * ($A3-$AD, bit n for $A3+n) full. */
static void mega_progress(Mm3Machine *m, uint8_t got, uint16_t weapons)
{
    unsigned i;
    R(zgot_weapon_flag) = got;
    for (i = 0u; i < 11u; ++i) { R(0xA3u + i) = (weapons >> i) & 1u ? 0x9Cu : 0u; }
    R(0xA2u) = 0x9Cu;
    R(0xA9u) = 0x9Cu;                                 /* (the Coil: always his) */
}

int mm3_mega_start(Mm3Machine *m, int kind, uint8_t cell, uint8_t got, uint16_t weapons)
{
    m->mega = 1;
    m->mega_result = MM3_MEGA_NONE;
    mega_power_on(m);
    mega_progress(m, got, weapons);
    R(0xAEu) = 2u;
    if (kind == MM3_MEGA_KIND_WILY) {                 /* Break Man, then the castle's run */
        R(ZPHASE) = 0x12u;
        R(zgot_weapon_flag) = 0xFFu;
        mm3_wily_retry(m);
        return R(ZSTAGE);
    }
    if (kind == MM3_MEGA_KIND_DOC) {                  /* MM3's own select, the Doc Robots' */
        R(ZPHASE) = 0u;
        R(zgot_weapon_flag) = 0xFFu;
        return phase_select(m);
    }
    R(ZPHASE) = 0u;                                   /* a Robot Master: his intro, his stage */
    {
        uint8_t c = RD(T_CELL_STAGE + cell);
        if (cell > 8u || (c & 0x80u)) { return -1; }
        return pick_stage(m, cell, c);
    }
}

int mm3_mega_select_picture(Mm3Machine *m, int kind, uint8_t got)
{
    m->mega = 1;
    m->mega_picture = 1;
    mega_power_on(m);
    mega_progress(m, got, 0u);
    if (kind == MM3_MEGA_KIND_WILY) {
        R(ZPHASE) = 9u;
        R(zgot_weapon_flag) = 0xFFu;
        (void)phase_select(m);
    } else if (kind == MM3_MEGA_KIND_DOC) {
        R(ZPHASE) = 0u;
        R(zgot_weapon_flag) = 0xFFu;
        (void)phase_select(m);
    } else {
        R(ZPHASE) = 0u;
        (void)phase_select_ex(m, 1);
    }
    m->mega_picture = 0;
    return 0;
}

/* ---- the Boss Gauntlet: a Robot Master's fight from his room (the port's own entry) ------ */

int mm3_gauntlet_start(Mm3Machine *m, uint8_t stage, uint8_t hp)
{
    if (stage > 7u || hp == 0u || hp > 28u) { return -1; }
    m->mega = 1;
    m->mega_result = MM3_MEGA_NONE;
    mega_power_on(m);
    mega_progress(m, 0u, 0x7FFu);                     /* none beaten; every weapon, the Coil, Marine, Jet full */
    R(0xAEu) = 2u;
    R(ZPHASE) = 0u;
    R(ZSTAGE) = stage;                                /* no intro: $C909 sets up all it shows (mm3_front.h) */
    m->boss_room = 1;
    m->start_hp = hp;
    return stage;
}

uint8_t mm3_gauntlet_hp(const Mm3Machine *m)
{
    return (uint8_t)(m->ram[0xA2u] & 0x7Fu);
}

uint8_t mm3_gauntlet_boss_hp(const Mm3Machine *m)
{
    return (m->ram[0xB3u] & 0x80u) ? (uint8_t)(m->ram[0xB0u] & 0x7Fu) : 0u;
}

int mm3_gauntlet_in_boss_room(const Mm3Machine *m)
{
    uint8_t s = mm3_boss_room_screen(m->ram[ZSTAGE]);
    return s != 0u && m->ram[0xF9u] == s && m->ram[0x0380u] == s;
}
