/* mm3_enemies_wily1.c -- Wily's stages' objects $E0-$E7 (docs/MM3_PORT_PLAN.md):
 * the Yellow Devil ($E0) and its flying blocks ($E1/$E2), the scrolling
 * boss ($E3, with its shots $E4/$E6 and its core $E5), and the boss that
 * becomes $E8 ($E7), transcribed from bank $12.  Labels are MM3's addresses
 * (tools/mm3_dis.py). */
#include "core/mm3_enemy_lib.h"

#include "core/mm3_objects.h"
#include "core/mm3_physics.h"
#include "core/mm3_ram.h"

/* ---- shared ----------------------------------------------------------------------------- */

/* A block's tiles to the PPU queue: two 2-tile columns, tile pair t from $A75A. */
static void ppu_block(Mm3Machine *m, uint8_t hi, uint8_t lo, uint8_t t)
{
    uint8_t y = (uint8_t)(t << 2);
    R(ascreen_ppu_address) = hi;
    R(0x0785u) = hi;
    R(ascreen_ppu_address + 1u) = lo;
    R(0x0786u) = (uint8_t)(lo | 0x20u);
    R(ascreen_ppu_size) = 1u;
    R(0x0787u) = 1u;
    R(ascreen_ppu_data) = RD(0xA75Au + y);
    R(0x0784u) = RD(0xA75Bu + y);
    R(0x0788u) = RD(0xA75Cu + y);
    R(0x0789u) = RD(0xA75Du + y);
    R(0x078Au) = 0xFFu;
    R(zscreen_update_flag) = 0xFFu;
}

static void by_dir(Mm3Machine *m, uint8_t x)        /* x its way (bit 0) */
{
    if (R(O_DIR + x) & 1u) { mm3_add_vx(m, x); } else { mm3_sub_vx(m, x); }
}

/* ---- $E0 (L12_A058, five states from $A35A/$A35F): the Yellow Devil ----------------------- */

static void devil_launch(Mm3Machine *m, uint8_t x)  /* L12_A099: a block off, $10 its way */
{
    uint8_t y, k;
    if (R(O_T0 + x) != 0u) { --R(O_T0 + x); return; }
    (void)mm3_free_slot_y(m, &y);                     /* (no test) */
    R(z00) = x;
    k = R(O_T1 + x);
    R(O_T0 + y) = k;
    R(O_Y + y) = RD(0xA59Du + k);
    if (!(R(0x10u) & 1u)) {
        R(O_X + y) = RD(0xA5E5u + k);
        R(z01) = 0x71u;
    } else {
        R(O_X + y) = 4u;
        R(z01) = 0x7Eu;
    }
    R(O_FLAGS + y) = 0x80u;
    R(O_HIT + y) = 0x80u;
    R(O_SPRITE + y) = 0x90u;
    R(O_ANIM + y) = R(z01);
    R(O_DIR + y) = R(0x10u);
    R(O_YSCR + y) = 0u;
    R(O_TIMER + y) = 0u;
    R(O_FRAME + y) = 0u;
    R(O_VXSUB + y) = 0u;
    R(O_VX + y) = 4u;
    R(O_XSCR + y) = R(0xF9u);
    R(O_ID + y) = 0xE1u;
    if (!(R(0x10u) & 1u)) { k = (uint8_t)(k + 0x18u); }
    R(O_T0 + x) = RD(0xA601u + k);
    ++R(O_T1 + x);
    if (R(O_T0 + x) != 0u) { return; }
    R(O_DIR + x) ^= 3u;
    R(O_FLAGS + x) = 0x82u;
    R(O_T0 + x) = 0x78u;
    R(O_T1 + x) = 3u;
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
}

static void devil_0(Mm3Machine *m, uint8_t x)       /* L12_A06B: the bar fills */
{
    if (R(0x30u) != 9u) {
        R(0x30u) = 9u;
        R(0xB0u) = 0x80u;
        R(0x5Au) = 0x80u;
        R(0xB3u) = 0x8Eu;
        mm3_music_queue(m, 0x0Du, x);
    }
    if (R(0xB0u) != 0x9Cu) { return; }
    ++R(O_FLAGS + x);
    R(O_DIR + x) = 2u;
    R(O_T0 + x) = 0xFFu;
    R(0x10u) = 1u;                                    /* on into L12_A095 */
    devil_launch(m, x);
}

static void devil_2(Mm3Machine *m, uint8_t x)       /* L12_A13E: together; the eye fires $8F */
{
    uint8_t hit, yy, spr, y;
    hit = R(O_HIT + x);
    R(O_HIT + x) = 0x18u;
    yy = R(O_Y + x);
    R(O_Y + x) = (uint8_t)(yy + 0x20u);
    spr = R(O_SPRITE + x);
    R(O_SPRITE + x) = (uint8_t)(spr & 0xFBu);
    mm3_touch(m, x);
    R(O_SPRITE + x) = spr;
    R(O_Y + x) = yy;
    R(O_HIT + x) = hit;
    R(O_FLAGS + x) |= 0x40u;
    if (R(O_T0 + x) != 0u) { goto a1ea; }
    if (R(O_FRAME + x) != 2u) { goto a1f5; }
    if (mm3_free_slot_y(m, &y)) { goto a1f5; }
    mm3_spawn_child(m, x, y, 0x58u);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HIT + y) = 0x80u;
    R(O_ID + y) = 0x8Fu;
    R(O_VXSUB + y) = 0u;
    R(z02) = 0u;
    R(O_VX + y) = 4u;
    R(0x03u) = 4u;
    R(0x0Fu) = y;
    R(0x0Eu) = x;
    mm3_aim(m, y);
    R(O_DIR + y) = R(0x0Cu);
    R(O_T0 + x) = 0x15u;
    if (--R(O_T1 + x) == 0u) {
        R(O_FLAGS + x) = RD(0xA5FEu + (R(O_DIR + x) & 2u));
        R(O_T0 + x) = 0x1Eu;
        R(O_T1 + x) = 0u;
        R(O_TIMER + x) = 0u;
        R(O_FRAME + x) = 0u;
        return;
    }
a1ea:
    --R(O_T0 + x);
    if (R(O_FRAME + x) == 0u) { R(O_TIMER + x) = 0u; }
a1f5:
    (void)mm3_weapon_hit_body(m, x);
    if (R(O_HP + x) != 0u) { return; }
    for (y = 0u; y < 4u; ++y) {                       /* dead: its colours black */
        R(0x0608u + y) = 0x0Fu;
        R(0x0628u + y) = 0x0Fu;
    }
    R(zpalette_update_flag) = 0xFFu;
}

static void devil_3(Mm3Machine *m, uint8_t x)       /* L12_A20D: apart again, a column cleared */
{
    uint8_t y;
    if (R(O_T0 + x) == 0u) {
        R(O_SPRITE + x) |= 4u;
        R(O_X + x) = 0x38u;
        if (R(zscreen_update_flag) != 0u) {
            ++R(O_T0 + x);
        } else {
            y = R(O_T1 + x);
            R(ascreen_ppu_address) = RD(0xA6D9u + y);
            R(0x0785u) = R(ascreen_ppu_address);
            R(ascreen_ppu_address + 1u) = RD(0xA6C1u + y);
            R(0x0786u) = (uint8_t)(R(ascreen_ppu_address + 1u) | 0x20u);
            R(ascreen_ppu_size) = 1u;
            R(0x0787u) = 1u;
            R(ascreen_ppu_data) = 0u;
            R(0x0784u) = 0u;
            R(0x0788u) = 0u;
            R(0x0789u) = 0u;
            R(0x078Au) = 0xFFu;
            R(zscreen_update_flag) = 0xFFu;
        }
    }
    if (R(O_FRAME + x) == 0u) { R(O_TIMER + x) = 0u; }
    R(0x10u) = 2u;
    devil_launch(m, x);
}

static void devil_4(Mm3Machine *m, uint8_t x)       /* L12_A26B: a column cleared, its blocks up ($E2) */
{
    uint8_t y, k, a;
    int i;
    if (R(O_T0 + x) != 0u) {
        --R(O_T0 + x);
        if (R(O_FRAME + x) == 0u) { R(O_TIMER + x) = 0u; }
        return;
    }
    R(O_SPRITE + x) |= 4u;
    R(z00) = x;
    k = R(O_T1 + x);
    R(ascreen_ppu_address) = RD(0xA6F1u + k);
    R(0x078Du) = R(ascreen_ppu_address);
    R(ascreen_ppu_address + 1u) = RD(0xA6F6u + k);
    R(0x078Eu) = (uint8_t)(R(ascreen_ppu_address + 1u) | 1u);
    R(ascreen_ppu_size) = 9u;
    R(0x078Fu) = 9u;
    for (i = 9; i >= 0; --i) {
        R(ascreen_ppu_data + (unsigned)i) = 0u;
        R(0x0790u + (unsigned)i) = 0u;
    }
    R(0x079Au) = 0xFFu;
    R(zdraw_vertical_flag) = 0xFFu;
    R(z01) = 0x98u;
    R(z02) = RD(0xA6FBu + k);
    R(0x03u) = 0u;
    R(0x04u) = k;
    do {
        if (mm3_free_slot_y(m, &y)) { break; }
        R(O_ANIM + y) = 0x71u;
        R(O_TIMER + y) = 0u;
        R(O_FRAME + y) = 0u;
        R(O_YSCR + y) = 0u;
        R(O_VYSUB + y) = 0u;
        R(O_VY + y) = 4u;
        R(O_FLAGS + y) = 0x80u;
        R(O_HIT + y) = 0x80u;
        R(O_SPRITE + y) = 0x90u;
        R(O_ID + y) = 0xE2u;
        R(O_T0 + y) = R(0x03u);
        R(O_XSCR + y) = R(0xF9u);
        R(O_X + y) = R(z02);
        R(O_Y + y) = R(z01);
        a = (uint8_t)(R(z01) - 0x10u);
        R(z01) = a;
        if (a == 0x88u) {                             /* the bottom block's timers */
            R(O_T2 + y) = RD(0xA700u + R(0x04u));
            R(O_T1 + y) = RD(0xA705u + R(0x04u));
        }
        ++R(0x03u);
    } while (a != 0x48u);
    x = R(z00);
    R(O_T0 + x) = 0x14u;
    if (++R(O_T1 + x) != 5u) { return; }
    R(O_DIR + x) ^= 3u;
    R(O_FLAGS + x) = 0x82u;
    R(O_X + x) = 0xC8u;
    R(O_T0 + x) = 0xF0u;
    R(O_T1 + x) = 3u;
    R(O_TIMER + x) = 0u;
    R(O_FRAME + x) = 0u;
}

static void devil(Mm3Machine *m, uint8_t x)
{
    switch (R(O_FLAGS + x) & 0x0Fu) {
    case 0: devil_0(m, x); return;
    case 1: R(0x10u) = 1u; devil_launch(m, x); return;     /* L12_A095 */
    case 2: devil_2(m, x); return;
    case 3: devil_3(m, x); return;
    case 4: devil_4(m, x); return;
    default: (void)MM3_FAULT(m); return;                     /* the table has five */
    }
}

/* ---- $E1 (L12_A364): a block across the room; lands, its tiles drawn ------------------------ */

static void devil_block(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if (R(O_ANIM + x) == 0x71u) {
        if (R(O_FRAME + x) == 2u) { mm3_set_anim(m, x, 0x7Eu); }
        return;
    }
    y = (uint8_t)(RD(0xA5FDu + (R(O_DIR + x) & 2u)) + R(O_T0 + x));
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        by_dir(m, x);
        if (RD(0xA5B5u + y) != R(O_X + x)) { return; }
        ++R(O_FLAGS + x);
        mm3_set_anim(m, x, 0x7Fu);
    }
    if (R(O_FRAME + x) != 3u) { return; }
    if (R(zscreen_update_flag) == 0u) {
        R(O_FLAGS + x) = 0u;
        ppu_block(m, RD(0xA691u + y), RD(0xA661u + y), RD(0xA631u + y));
        if (R(O_T0 + x) == 0x17u) {                   /* the last: the body in slot $1F whole */
            R(0x059Fu) &= 0xFBu;
            R(0x051Fu) = 0u;
            R(0x05DFu) = RD(0xA59Bu + (R(0x04BFu) & 1u));
        }
    }
    R(O_TIMER + x) = 0u;
}

/* ---- $E2 (L12_A424): a block of the column, up and over, then down in place -------------- */

static void devil_rise_speed(Mm3Machine *m, uint8_t x)   /* @A4DF */
{
    if ((int8_t)--R(O_T3 + x) >= 0) {
        R(O_VYSUB + x) = 0xA3u;
        R(O_VY + x) = 4u;
        R(O_VXSUB + x) = 0xBDu;
        R(O_VX + x) = 1u;
    } else {
        R(O_VYSUB + x) = 0x87u;
        R(O_VY + x) = 6u;
        R(O_VXSUB + x) = 0x72u;
        R(O_VX + x) = 2u;
    }
}

static void devil_column(Mm3Machine *m, uint8_t x)
{
    uint8_t y, t;
    if (R(O_ANIM + x) == 0x7Fu) {                     /* @A43E: landed, the tiles */
        R(0x051Fu) = 0x3Cu;
        if (R(O_FRAME + x) != 3u) { return; }
        if (R(zscreen_update_flag) != 0u) { R(O_TIMER + x) = 0u; return; }
        y = R(O_T0 + x);
        t = RD(0xA70Fu + y);
        if (!(t & 0x80u)) {
            ppu_block(m, RD(0xA728u + y), RD(0xA741u + y), t);
            if (R(O_T0 + x) == 0x14u) {
                R(0x059Fu) &= 0xFBu;
                R(0x051Fu) = 0u;
                R(0x05DFu) = 0x70u;
            }
        }
        R(O_FLAGS + x) = 0u;
        return;
    }
    if (R(O_ANIM + x) != 0x7Eu) {
        if (R(O_FRAME + x) == 2u) { mm3_set_anim(m, x, 0x7Eu); }
        return;
    }
    if (R(O_T0 + x) != 0u) {                          /* @A4BB: the upper blocks, down */
        mm3_add_vy(m, x);
        if (R(O_Y + x) == 0x98u) { R(O_FLAGS + x) = 0u; }
        return;
    }
    if (R(O_T1 + x) != 0u) {                          /* the bottom one waits */
        if (--R(O_T1 + x) != 0u) { return; }
        R(O_T3 + x) = 2u;
        devil_rise_speed(m, x);
        return;
    }
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {             /* @A50E */
        mm3_object_move_y(m, x);
        if (R(O_Y + x) > 0x98u) {
            R(O_Y + x) = 0x98u;
            devil_rise_speed(m, x);
            return;
        }
        mm3_add_vx(m, x);
        if (R(O_T2 + x) >= R(O_X + x)) { return; }
        R(O_X + x) = R(O_T2 + x);
        R(O_T3 + x) = RD(0xA70Au + (uint8_t)((uint8_t)(R(O_T2 + x) - 0xA0u) >> 4));  /* SBC #$9F, carry clear */
        R(O_Y + x) = 0x58u;
        R(O_VYSUB + x) = 0u;
        R(O_VY + x) = 4u;
        ++R(O_FLAGS + x);
    }
    if ((R(O_Y + x) & 0x0Fu) != 8u) { mm3_add_vy(m, x); return; }   /* @A551 */
    if (mm3_free_slot_y(m, &y)) { return; }
    R(O_T0 + y) = R(O_T3 + x);
    ++R(O_T3 + x);
    mm3_spawn_child(m, x, y, 0x7Fu);
    R(O_X + y) = R(O_X + x);
    R(O_XSCR + y) = R(O_XSCR + x);
    R(O_Y + y) = R(O_Y + x);
    R(O_HIT + y) = R(O_HIT + x);
    R(O_ID + y) = R(O_ID + x);
    if (R(O_Y + x) == 0x98u) { R(O_FLAGS + x) = 0u; return; }
    mm3_add_vy(m, x);
}

/* ---- $E3 (L12_A7BA): the boss that scrolls the room; its state, then @AB04 --------------- */

static void scroll_boss_0(Mm3Machine *m, uint8_t x)  /* L12_A7D3: the bar fills */
{
    int y;
    if (R(0x30u) != 9u) {
        R(0x30u) = 9u;
        R(0xB0u) = 0x80u;
        R(0x5Au) = 0x80u;
        R(0xB3u) = 0x8Eu;
        mm3_music_queue(m, 0x0Du, x);
        R(zirq_xcoord_1) = 0u;
        R(zirq_nametable) = 0u;
        R(zirq_xcoord_2) = 0u;
        for (y = 8; y >= 0; --y) { R(0x0577u + (unsigned)y) = R(0x0377u + (unsigned)y); }
    }
    if (R(0xB0u) != 0x9Cu) { return; }
    ++R(O_FLAGS + x);
    R(zirq_index_undo) = 0x0Du;
    R(zscanline_undo) = 0x3Au;
    R(O_T1 + x) = 0x40u;
    R(O_T2 + x) = 0x32u;
    R(zirq_xcoord_2) = 0x40u;
}

static void shift_y(Mm3Machine *m, int d)            /* slots $17-$1F's y by d, $1A/$1B kept */
{
    uint8_t a = R(0x03DAu), b = R(0x03DBu);
    int y;
    for (y = 8; y >= 0; --y) { R(0x03D7u + (unsigned)y) = (uint8_t)(R(0x03D7u + (unsigned)y) + d); }
    R(0x03DBu) = b;
    R(0x03DAu) = a;
}

/* L12_AA0A: shots -- $E4 at him while $031E lives, else $E6 dropped.  Returns X (the drop leaves $1F). */
static uint8_t scroll_boss_fire(Mm3Machine *m, uint8_t x)
{
    uint8_t y, k;
    int c;
    if (R(0x031Eu) & 0x80u) {
        if (R(0x059Eu) & 4u) { return x; }
        if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return x; }
        if (mm3_dist_x(m, x, &c) < 0x48u) { return x; }
        if (mm3_free_slot_y(m, &y)) { return x; }
        R(O_T2 + x) = 0xB4u;
        mm3_spawn_child(m, x, y, 0x61u);
        R(O_X + y) = R(O_X + x);
        R(O_XSCR + y) = R(0xF9u);
        R(O_Y + y) = 0xA8u;
        R(O_SPRITE + y) = 0x90u;
        R(O_ID + y) = 0xE4u;
        R(O_HIT + y) = 0x80u;
        R(O_T0 + y) = 0u;
        R(O_VXSUB + y) = 0u;
        R(z02) = 0u;
        R(O_VX + y) = 1u;
        R(0x03u) = 1u;
        R(0x0Fu) = y;
        R(0x0Eu) = x;
        mm3_aim(m, y);
        R(O_DIR + y) = R(0x0Cu);
        R(O_T1 + y) = 2u;
        R(O_T2 + y) = 2u;
        --R(O_T2 + x);
        return x;
    }
    if (R(O_T2 + x) != 0u) { --R(O_T2 + x); return x; }   /* @AA7F */
    for (y = 0x16u; ; --y) {
        if (!(R(O_FLAGS + y) & 0x80u)) { break; }
        if (y == 0x10u) { return x; }
    }
    mm3_spawn_child(m, x, y, 0x58u);
    R(O_VYSUB + y) = 0u;
    R(O_VY + y) = 4u;
    R(O_ID + y) = 0xE6u;
    R(O_HIT + y) = 0x80u;
    R(O_Y + y) = (uint8_t)(R(O_Y + x) + 0x0Cu);
    R(O_XSCR + y) = R(0xF9u);
    R(0x0Fu) = y;
    k = R(0x051Eu);
    R(O_T2 + x) = RD(0xADCEu + k);
    R(O_X + y) = (uint8_t)(RD(0xADD4u + k) + R(O_X + x));
    mm3_face(m, y);
    R(z01) = mm3_dist_x(m, y, &c);                    /* the speed to land on him in $24 frames */
    R(z00) = 0u;
    R(z02) = 0u;
    R(0x03u) = 0x24u;
    mm3_divide16(m, y);
    R(O_VXSUB + y) = R(0x04u);
    R(O_VX + y) = R(0x05u);
    if (++R(0x051Eu) == 6u) { R(0x051Eu) = 0u; }
    return 0x1Fu;                                     /* LDX #$1F */
}

/* L12_A81D: the moves, $0500 through $AD39/$AD43; @A9B5 the step's end, then the shots. */
static uint8_t scroll_boss_1(Mm3Machine *m, uint8_t x)
{
    uint8_t lo, hi;
    unsigned s;
    int even = !(R(O_T1 + x) & 1u);
    switch (R(O_T0 + x)) {
    case 0:                                           /* L12_A8A3 */
        if (even) { --R(0x057Du); --R(0x0579u); --R(0x057Bu); }
        --R(0x03DBu);
        if (R(O_T1 + x) == 0x20u) { ++R(0x05BDu); ++R(0x05B9u); }
        break;
    case 1:                                           /* L12_A8C6 */
        if (even) {
            s = (unsigned)R(zirq_xcoord_2) + 1u;
            R(zirq_xcoord_2) = (uint8_t)s;
            R(zirq_nametable) = (uint8_t)(R(zirq_nametable) + (s >> 8));
            ++R(0x057Cu); ++R(0x0578u); ++R(0x057Au);
            ++R(0x057Du); ++R(0x0579u); ++R(0x057Bu);
        }
        ++R(0x03DBu);
        if (R(O_T1 + x) == 0x20u) { --R(0x05BDu); --R(0x05B9u); ++R(0x05BCu); ++R(0x05B8u); }
        break;
    case 2:                                           /* L12_A905 */
        if (even) { --R(0x057Cu); --R(0x0578u); --R(0x057Au); }
        --R(0x03DAu);
        if (R(O_T1 + x) == 0x20u) { --R(0x05BCu); --R(0x05B8u); }
        break;
    case 3:                                           /* L12_A928 */
        ++R(0x03DAu);
        break;
    case 4:                                           /* L12_A92E */
        if (even) { ++R(0x057Cu); ++R(0x0578u); ++R(0x057Au); }
        --R(0x03DAu);
        if (R(O_T1 + x) == 0x20u) { ++R(0x05BCu); ++R(0x05B8u); }
        break;
    case 5:                                           /* L12_A951 */
        if (even) {
            s = (unsigned)R(zirq_xcoord_2) - 1u;
            R(zirq_xcoord_2) = (uint8_t)s;
            R(zirq_nametable) = (uint8_t)(R(zirq_nametable) - ((s >> 8) & 1u));
            --R(0x057Du); --R(0x0579u); --R(0x057Bu);
            --R(0x057Cu); --R(0x0578u); --R(0x057Au);
        }
        ++R(0x03DAu);
        if (R(O_T1 + x) != 0x20u) { break; }
        --R(0x05BCu); --R(0x05B8u); ++R(0x05BDu);
        if (++R(0x05B9u) != 0u) { break; }            /* the BNE at $A98D not taken: into L12_A98F */
        /* fall through */
    case 6:                                           /* L12_A98F */
        if (!(R(O_T1 + x) & 1u)) { ++R(0x057Du); ++R(0x0579u); ++R(0x057Bu); }
        --R(0x03DBu);
        if (R(O_T1 + x) == 0x20u) { --R(0x05BDu); --R(0x05B9u); }
        break;
    case 7:                                           /* L12_A9B2 */
        ++R(0x03DBu);
        break;
    case 8:                                           /* L12_A82D: the room's floor rises */
        if (R(zscanline_undo) != 0x5Au) {
            R(zscanline_undo) = (uint8_t)(R(zscanline_undo) + 2u);
            if (R(zscanline_undo) == 0x5Au) { R(O_T1 + x) = 0x1Eu; }
            shift_y(m, 2);
        }
        if (--R(O_T1 + x) == 0u) { ++R(O_T0 + x); }
        return scroll_boss_fire(m, x);
    case 9:                                           /* L12_A86C: ... and falls */
        shift_y(m, -2);
        R(zscanline_undo) = (uint8_t)(R(zscanline_undo) - 2u);
        if (R(zscanline_undo) == 0x3Au) {
            R(O_T1 + x) = 0x40u;
            R(O_T0 + x) = R(0x053Eu);
        }
        return scroll_boss_fire(m, x);
    default:
        (void)MM3_FAULT(m);                                  /* the table has ten */
        return x;
    }
    if (--R(O_T1 + x) != 0u) { return scroll_boss_fire(m, x); }   /* @A9B5 */
    R(O_T1 + x) = 0x40u;
    R(O_T0 + x) = (uint8_t)((R(O_T0 + x) + 1u) & 7u);
    if (R(O_T0 + x) == 0u) {                          /* @A9E6: turned back at the edges */
        lo = (uint8_t)(R(zirq_xcoord_2) - 0xC0u);
        hi = (uint8_t)(R(zirq_nametable) - (R(zirq_xcoord_2) < 0xC0u ? 1u : 0u));
        if ((uint8_t)(hi | lo) != 0u) { R(O_T0 + x) = 4u; }
    } else if (R(O_T0 + x) == 4u) {
        lo = (uint8_t)(R(zirq_xcoord_2) - 0x40u);
        hi = (uint8_t)(R(zirq_nametable) - 1u - (R(zirq_xcoord_2) < 0x40u ? 1u : 0u));
        if ((uint8_t)(hi | lo) != 0u) { R(O_T0 + x) = 0u; }
    } else {
        return scroll_boss_fire(m, x);
    }
    R(z00) = lo;
    if (!(R(0x031Eu) & 0x80u)) {                      /* @A9FA: its part gone, the floor moves */
        R(0x053Eu) = R(O_T0 + x);
        R(O_T0 + x) = 8u;
    }
    return scroll_boss_fire(m, x);
}

static void scroll_boss_tail(Mm3Machine *m, uint8_t x)   /* L12_AB04 */
{
    int y;
    uint8_t k, sv, sv2;
    unsigned d;
    for (y = 8; y >= 0; --y) {                        /* slots $17-$1F: on the screen, or hidden */
        R(0x0597u + (unsigned)y) |= 4u;
        d = (unsigned)R(0x0577u + (unsigned)y) - R(zirq_xcoord_2);
        R(z00) = (uint8_t)d;
        if ((uint8_t)(1u - R(zirq_nametable) - ((d >> 8) & 1u)) == 0u) {
            R(0x0377u + (unsigned)y) = R(z00);
            R(0x0597u + (unsigned)y) &= 0xFBu;
        }
    }
    k = (uint8_t)(R(0x95u) & 1u);
    if (!(R(0x059Du) & 4u)) {
        R(0x059Du) = RD(0xAD8Au + k);
        R(0x0599u) = RD(0xAD8Cu + k);
    }
    if (!(R(0x059Cu) & 4u)) {
        R(0x059Cu) = (uint8_t)(RD(0xAD8Au + k) | 0x40u);
        R(0x0598u) = (uint8_t)(RD(0xAD8Cu + k) | 0x40u);
    }
    if (R(0x031Eu) & 0x80u) { R(0x059Fu) |= 4u; }
    R(0x05FDu) = 0u;
    R(0x05FCu) = 0u;
    R(0x05F9u) = 0u;
    R(0x05F8u) = 0u;
    d = (unsigned)R(0x057Fu) - R(zirq_xcoord_2);
    if ((uint8_t)(1u - R(zirq_nametable) - ((d >> 8) & 1u)) == 0u) {   /* slot $1F against him */
        sv = R(0x03DFu);
        R(0x03DFu) = (uint8_t)(sv + 0x18u);
        R(0x049Fu) = 0x18u;
        sv2 = R(0x059Fu);
        R(0x059Fu) = (uint8_t)(sv2 & 0xF0u);
        mm3_touch(m, x);
        R(0x059Fu) = sv2;
        R(0x03DFu) = sv;
    }
    if (R(0x059Fu) & 4u) { return; }
    R(0x049Fu) = 2u;
    (void)mm3_weapon_hit_body(m, x);
    if (R(O_HP + x) != 0u) { return; }
    R(0x05D0u) = 0x6Du;                               /* dead: slot $10 its explosion, colours black */
    R(0x05B0u) = 0u;
    R(0x05F0u) = 0u;
    for (y = 0x0B; y >= 0; --y) {
        R(0x0604u + (unsigned)y) = 0x0Fu;
        R(0x0624u + (unsigned)y) = 0x0Fu;
    }
    R(zpalette_update_flag) = 0xFFu;
}

static void scroll_boss(Mm3Machine *m, uint8_t x)
{
    switch (R(O_FLAGS + x) & 0x0Fu) {                 /* $AD35/$AD37 */
    case 0: scroll_boss_0(m, x); break;
    case 1: x = scroll_boss_1(m, x); break;
    default: (void)MM3_FAULT(m); return;                     /* the table has two */
    }
    scroll_boss_tail(m, x);                           /* the RTS to $AB03+1 pushed */
}

/* ---- $E4 (L12_AC97): a shot, aimed, on a wobble from $AD8E-$ADBE ---------------------------- */

static void wobble_shot(Mm3Machine *m, uint8_t x)
{
    uint8_t y, hi;
    unsigned s;
    by_dir(m, x);
    if (R(O_DIR + x) & 8u) { mm3_sub_vy(m, x); } else { mm3_add_vy(m, x); }
    y = R(O_T0 + x);
    R(z00) = 0u;
    R(z01) = 0u;
    if (RD(0xAD9Eu + y) & 0x80u) { R(z00) = 0xFFu; }
    s = (unsigned)R(O_YSUB + x) + RD(0xAD8Eu + y);
    R(O_YSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_Y + x) + RD(0xAD9Eu + y) + (s >> 8);
    R(O_Y + x) = (uint8_t)s;
    hi = (uint8_t)(R(O_YSCR + x) + R(z00) + (s >> 8));
    if (hi != 0u) { R(O_FLAGS + x) = 0u; return; }   /* off the screen's height */
    if (RD(0xADBEu + y) & 0x80u) { R(z01) = 0xFFu; }
    s = (unsigned)R(O_XSUB + x) + RD(0xADAEu + y);
    R(O_XSUB + x) = (uint8_t)s;
    s = (unsigned)R(O_X + x) + RD(0xADBEu + y) + (s >> 8);
    R(O_X + x) = (uint8_t)s;
    R(O_XSCR + x) = (uint8_t)(R(O_XSCR + x) + R(z01) + (s >> 8));
    if (--R(O_T1 + x) != 0u) { return; }
    R(O_T0 + x) = (uint8_t)((R(O_T0 + x) + 1u) & 0x0Fu);
    if (R(O_T0 + x) == 0u) { ++R(O_T2 + x); }
    R(O_T1 + x) = R(O_T2 + x);
}

/* ---- $E5 (L12_ABD6): the boss's core; its bar, then its death --------------------------- */

static void core(Mm3Machine *m, uint8_t x)
{
    uint8_t y;
    if (!(R(0xB3u) & 0x80u)) { return; }
    if (R(0x30u) == 9u) { return; }
    if (R(O_HP + x) == 0u) {                          /* @AC19: the bar drains away */
        if ((R(O_T0 + x) & 3u) == 0u) {
            (void)mm3_sfx_queue(m, 0x1Cu, x);
            if (++R(0xB0u) == 0x9Cu) {
                R(0x059Fu) &= 0xFBu;
                R(0x031Eu) = 0u;
                R(0x051Eu) = 0u;
                R(0x053Eu) = 0u;
                R(0x055Eu) = 0u;
                R(0x031Fu) |= 0x40u;
            }
        }
        ++R(O_T0 + x);
        return;
    }
    (void)mm3_weapon_hit_body(m, x);
    R(0xB0u) = (uint8_t)(R(O_HP + x) | 0x80u);
    if ((R(0xB0u) & 0x1Fu) != 0u) { return; }
    R(O_ID + x) = 0xE5u;                              /* dead: its tiles from $AD4D, three bursts */
    R(O_SPRITE + x) = 0x94u;
    R(O_T0 + x) = 0u;
    R(O_ANIM + x) = 0u;
    y = 0u;
    do {
        R(ascreen_ppu_address + y) = RD(0xAD4Du + y);
    } while (R(ascreen_ppu_address + y) != 0xFFu && ++y != 0u);
    R(zscreen_update_flag) = 0xFFu;
    R(z01) = 2u;                                      /* @AC4F */
    R(z02) = R(O_X + x);
    R(0x03u) = R(O_Y + x);
    do {
        if (mm3_free_slot_y(m, &y)) { return; }
        mm3_spawn_child(m, x, y, 0x59u);
        R(O_T0 + y) = 0u;
        R(O_HIT + y) = 0u;
        R(O_ID + y) = 0x19u;
        R(O_XSCR + y) = R(O_XSCR + x);
        R(0x0Fu) = x;
        R(O_X + y) = (uint8_t)(R(z02) + RD(0xADDAu + R(z01)));
        R(O_Y + y) = (uint8_t)(R(0x03u) + RD(0xADDDu + R(z01)));
    } while ((int8_t)--R(z01) >= 0);
}

/* ---- $E6 (L12_AD25): a dropped shot, falling its way ------------------------------------- */

static void drop_shot(Mm3Machine *m, uint8_t x)
{
    mm3_object_move_y(m, x);
    by_dir(m, x);
}

/* ---- $E7 (L12_ADE0): the room fades in, the bar fills; then it is $E8 ------------------ */

static void fade_in(Mm3Machine *m, uint8_t x)
{
    int y;
    uint8_t a;
    if ((R(O_FLAGS + x) & 0x0Fu) == 0u) {
        R(0x95u) = 0u;
        ++R(O_FLAGS + x);
        R(0x30u) = 9u;
        R(0xB0u) = 0x80u;
        R(0x5Au) = 0x80u;
        R(0xB3u) = 0x8Eu;
        mm3_music_queue(m, 0x0Du, x);
        R(O_T0 + x) = 0x30u;
        R(zchr_bank_data) = 0x6Cu;
        R(zchr_bank_data + 1u) = 0x6Eu;
        mm3_chr_bankswitch_update(m);
        R(zirq_xcoord_1) = 0u;
        R(zirq_xcoord_2) = 0u;
        R(zirq_nametable) = 0u;
    }
    if (!(R(O_T0 + x) & 0x80u)) {
        if ((R(0x95u) & 0x0Fu) == 0u) {               /* every 16 frames, a step brighter */
            for (y = 0x0B; y >= 0; --y) {
                a = RD(0xAE81u + (unsigned)y);
                a = (a >= R(O_T0 + x)) ? (uint8_t)(a - R(O_T0 + x)) : 0x0Fu;
                R(0x0604u + (unsigned)y) = a;
                R(0x0624u + (unsigned)y) = a;
            }
            for (y = 7; y >= 0; --y) {
                a = RD(0xAE8Du + (unsigned)y);
                a = (a >= R(O_T0 + x)) ? (uint8_t)(a - R(O_T0 + x)) : 0x0Fu;
                R(0x0618u + (unsigned)y) = a;
                R(0x0638u + (unsigned)y) = a;
            }
            R(zpalette_update_flag) = 0xFFu;
            R(O_T0 + x) = (uint8_t)(R(O_T0 + x) - 0x10u);
        }
        R(0xB0u) = 0x80u;
    }
    if (R(0xB0u) == 0x9Cu) {
        R(0x30u) = 0u;
        R(O_T0 + x) = 0u;
        R(O_FLAGS + x) = 0xC0u;
        R(O_ID + x) = 0xE8u;
        R(O_HP + x) = 0x1Cu;
    }
    R(O_TIMER + x) = 0u;
}

/* ---- by id ----------------------------------------------------------------------------------- */

int mm3_enemy_wily1(Mm3Machine *m, uint8_t x, uint8_t id, int c)
{
    (void)c;                                          /* no routine here reads the entry carry */
    switch (id) {
    case 0xE0: devil(m, x); return 1;
    case 0xE1: devil_block(m, x); return 1;
    case 0xE2: devil_column(m, x); return 1;
    case 0xE3: scroll_boss(m, x); return 1;
    case 0xE4: wobble_shot(m, x); return 1;
    case 0xE5: core(m, x); return 1;
    case 0xE6: drop_shot(m, x); return 1;
    case 0xE7: fade_in(m, x); return 1;
    default: return 0;
    }
}
