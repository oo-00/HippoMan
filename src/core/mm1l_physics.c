/* mm1l_physics.c -- MM1's moving and colliding, lifted (docs/MM1_LIFT_PLAN.md,
 * L2): the background tests of the fixed bank (7:CB6F-7:CD6E, 7:D790-D81A),
 * the horizontal and vertical moves of bank 5 (5:9BC4-9EF6), the camera's
 * follow (5:988F), Mega Man's ice and lifts (5:9CE7).  Transcribed from the
 * ROM with the lsmmega disassembly's names, cited by bank:address. */
#include "core/mm1l_engine.h"

#define R(a)      m->ram[(a) & 0x7FFu]
#define RD(a)     mm1l_rd(m, (uint16_t)(a))
#define RD16(a)   ((uint16_t)(RD(a) | RD((uint16_t)((a) + 1u)) << 8))

#define TSA(i)    R(Z_TSA_PTRS + (unsigned)(i))

enum { T_BACKGROUND, T_BLOCK, T_LADDER, T_SPIKE, T_ICE, T_WATER };

/* The object's collision box half-size (7:FB38 enemies by id, 7:FAB5 the
 * others by pointer; an enemy's 0 falls to the other table by its id). */
static uint8_t collision_coord(Mm1lMachine *m, uint8_t x, uint16_t enemies, uint16_t others)
{
    uint8_t y = R(A_OBJ_POINTER + x), a;
    if (y == 0xFFu) {
        y = R(A_OBJ_ID + x);
        a = RD(enemies + y);
        if (a != 0u) { return a; }
    }
    return RD(others + y);
}

/* 7:CCB7 _check_special_blockset_or_tsa_collision: at screen $0C, x $0D,
 * y $0E: a special block's type, else the map's type there (the stage's
 * remap of the block's class, 7:CD46; a ladder's x kept for Mega Man). */
uint8_t mm1l_check_special_or_tsa(Mm1lMachine *m)
{
    uint8_t a = mm1l_special_blockset_collision(m, R(Z_SPECIAL_BLOCKSET_INDEX)), y;
    uint16_t scr, blk;
    if (a != 0u) { return a; }
    if (R(0x0E) >= 0xF0u) {
        a = R(A_OBJ_Y + R(Z_OBJ_RAM_INDEX));
        if (a >= 0xF1u || a < 0x80u) { R(0x0E) = 0u; }
    }
    scr = RD16((uint16_t)(0x8C30u + (uint8_t)(RD(0x8C00u + R(0x0C)) << 1)));
    R(0x04) = (uint8_t)(scr & 0xFFu);
    R(0x05) = (uint8_t)(scr >> 8);
    R(0x07) = (uint8_t)((R(0x0D) >> 2) & 0x38u);
    y = (uint8_t)((R(0x0E) >> 5) | R(0x07));
    if ((uint16_t)(scr + y) >= 0x8000u) { a = RD(scr + y); }
    if ((uint16_t)(scr + y) < 0x8000u) {               /* past the map: the PPU's registers (as 7:CE6E) */
        a = mm1l_pread(m, (uint16_t)(scr + y), MM1L_BANK_ADDR(7, 0xCCFC));
    }
    R(0x09) = (uint8_t)(a >> 6);
    y = (uint8_t)(a << 2);
    if (R(0x0E) & 0x10u) { ++y; }
    if (R(0x0D) & 0x10u) { y = (uint8_t)(y + 2u); }
    R(0x08) = 0x00u;
    R(0x09) = (uint8_t)(R(0x09) | 0x80u);
    blk = (uint16_t)(R(0x08) | R(0x09) << 8);
    a = (uint8_t)(RD(blk + y) & 0xC0u);
    R(0x06) = (uint8_t)((R(Z_STAGE) << 2) | (a >> 6));
    a = RD(0xCD46u + R(0x06));
    if (a == T_LADDER) {
        if (R(Z_OBJ_RAM_INDEX) == 0u) { R(Z_LADDER_UPPER_X) = (uint8_t)(R(0x0D) & 0xF0u); }
        a = T_LADDER;
    }
    return a;
}

/* 7:D790 _tsa_ycoord: Mega Man's three samples ($2A-$2C) -- a block (a
 * door's: scrolling on, $26 = 2), a ladder's bits, the water, a spike's
 * death.  Returns block or 0. */
static uint8_t tsa_ycoord(Mm1lMachine *m)
{
    int x;
    R(A_OBJ_FLAG) = (uint8_t)(R(A_OBJ_FLAG) & (uint8_t)~F_INVISIBLE);
    for (x = 2; x >= 0; --x) {
        uint8_t a = TSA(x);
        if (a & 0x80u) {
            a &= 0x7Fu;
            if (a == 3u) { R(Z_SCROLL_END) = 2u; return T_BLOCK; }
            if (a == 4u) { continue; }
            return T_BLOCK;
        }
        if (a == T_BLOCK || a == T_ICE) { return T_BLOCK; }
        if (a == T_SPIKE) { mm1l_megaman_death(m); }
        if (a == T_LADDER) {
            R(Z_LADDER_FLAG) = (uint8_t)(R(Z_LADDER_FLAG) | RD(0xD7DBu + (unsigned)x));
        } else if (a == T_WATER) {
            R(Z_RUNNING_TYPE) = a;
        }
    }
    return 0u;
}

/* 7:D7E1 _tsa_xcoord: Mega Man's side samples: solid (1) or not; ice
 * under him ($96); a spike's death; a ladder under a falling Mega Man is
 * ground. */
static uint8_t tsa_xcoord(Mm1lMachine *m)
{
    int x;
    uint8_t a = 0u, y;
    R(Z_ICE_FLAG) = 0u;
    for (x = 2; x >= 0; --x) {
        y = TSA(x);
        if (y & 0x80u) {
            if (y == 0x84u) { continue; }
        } else {
            if (y == T_SPIKE) { mm1l_megaman_death(m); }
            if (y != T_BLOCK) {
                if (y != T_ICE) { continue; }
                R(Z_ICE_FLAG) = a;
            }
        }
        a |= 1u;
    }
    y = a;
    if (R(Z_OBJ_RAM_INDEX) == 0u && y == 0u && (R(A_OBJ_Y_SPEED) & 0x80u) && R(Z_LADDER_FLAG) == 1u) {
        y = T_BLOCK;
    }
    return y;
}

/* 7:CB6F _check_object_ycoord_collision_with_background: at screen $01,
 * x $00, the object's y $03: Mega Man's three heights ($2A-$2C, then
 * 7:D790); another's top and bottom (block or not, $2A). */
uint8_t mm1l_ycoord_collision_bg(Mm1lMachine *m)
{
    uint8_t x, a, r;
    mm1l_bankswitch_stage(m);
    R(0x0C) = R(0x01);
    R(0x0D) = R(0x00);
    x = R(Z_OBJ_RAM_INDEX);
    if (x == 0u) {
        int i;
        for (i = 2; i >= 0; --i) {
            R(0x0E) = (uint8_t)(R(0x03) + RD(0xCB96u + (unsigned)i));
            TSA(i) = mm1l_check_special_or_tsa(m);
        }
        r = tsa_ycoord(m);
        mm1l_bankswitch_05(m);
        return r;
    }
    a = collision_coord(m, x, 0xFC06u, 0xFB83u);
    R(0x0E) = (uint8_t)(R(0x03) - a);
    r = T_BLOCK;
    if (mm1l_check_special_or_tsa(m) != T_BLOCK) {
        R(0x0E) = (uint8_t)(a - 1u + R(0x03));
        if (mm1l_check_special_or_tsa(m) != T_BLOCK) { r = T_BACKGROUND; }
    }
    TSA(0) = r;
    mm1l_bankswitch_05(m);
    return r;
}

/* 7:CBDE _check_tsa_collision: Mega Man's heights, and a ladder where he
 * is heading ($30 bit 4 up, bit 0 down). */
void mm1l_check_tsa_collision(Mm1lMachine *m)
{
    unsigned s;
    uint8_t a;
    R(Z_LADDER_FLAG) = 0u;
    R(0x00) = R(A_OBJ_X);
    R(0x01) = R(A_OBJ_SCREEN);
    R(0x03) = R(A_OBJ_Y);
    (void)mm1l_ycoord_collision_bg(m);
    s = (unsigned)R(A_OBJ_Y_FRAC) - R(A_OBJ_Y_SPEED_FRAC);
    a = (uint8_t)(R(A_OBJ_Y) - R(A_OBJ_Y_SPEED) - ((s >> 8) & 1u));
    a = (R(A_OBJ_Y_SPEED) & 0x80u) ? (uint8_t)(a + 0x0Cu) : (uint8_t)(a - 0x0Cu);
    R(0x0E) = a;
    mm1l_bankswitch_stage(m);
    if (mm1l_check_special_or_tsa(m) == T_LADDER) {
        R(Z_LADDER_FLAG) = (uint8_t)(R(Z_LADDER_FLAG) | ((R(A_OBJ_Y_SPEED) & 0x80u) ? 0x01u : 0x10u));
    }
    mm1l_bankswitch_05(m);
}

/* 7:CC2D _check_object_xcoord_collision_with_background: at screen $01,
 * x $00, y $03: Mega Man's two sides (7:D7E1); another's two (block or
 * ice: solid, $2B). */
uint8_t mm1l_xcoord_collision_bg(Mm1lMachine *m)
{
    uint8_t x, a, r;
    unsigned s;
    mm1l_bankswitch_stage(m);
    R(0x0E) = R(0x03);
    x = R(Z_OBJ_RAM_INDEX);
    if (x == 0u) {
        int i;
        TSA(1) = 0u;
        for (i = 3; i >= 1; i -= 2) {
            s = (unsigned)R(0x00) + RD(0xCC5Cu + (unsigned)i);
            R(0x0D) = (uint8_t)s;
            R(0x0C) = (uint8_t)(R(0x01) + RD(0xCC5Cu + (unsigned)i - 1u) + (s >> 8));
            TSA(i - 1) = mm1l_check_special_or_tsa(m);
        }
        r = tsa_xcoord(m);
        mm1l_bankswitch_05(m);
        return r;
    }
    a = (uint8_t)(collision_coord(m, x, 0xFB38u, 0xFAB5u) - 1u);
    R(0x0F) = a;
    s = (unsigned)R(0x00) + a;
    R(0x0D) = (uint8_t)s;
    R(0x0C) = (uint8_t)(R(0x01) + (s >> 8));
    r = mm1l_check_special_or_tsa(m);
    if (r != T_BLOCK && r != T_ICE) {
        s = (unsigned)R(0x00) - R(0x0F);
        R(0x0D) = (uint8_t)s;
        R(0x0C) = (uint8_t)(R(0x01) - ((s >> 8) & 1u));
        r = mm1l_check_special_or_tsa(m);
        if (r != T_BLOCK && r != T_ICE) {
            TSA(1) = T_BACKGROUND;
            mm1l_bankswitch_05(m);
            return 0u;
        }
    }
    TSA(1) = T_BLOCK;
    mm1l_bankswitch_05(m);
    return 1u;
}

/* 5:9DF1 _bosses_rightward: slot X on by its x speed into $20-$22; Mega
 * Man held at the segment's right end ($26 = 2 there: the scroll on); a
 * wall ahead stops it at the block's edge. */
void mm1l_bosses_rightward(Mm1lMachine *m, uint8_t x)
{
    unsigned s = (unsigned)R(A_OBJ_X_FRAC + x) + R(A_OBJ_X_SPEED_FRAC + x);
    uint8_t y, a;
    R(Z_OBJ_X_SPEED) = (uint8_t)s;
    s = (unsigned)R(A_OBJ_X + x) + R(A_OBJ_X_SPEED + x) + (s >> 8);
    y = (uint8_t)s;
    a = (uint8_t)(R(A_OBJ_SCREEN + x) + (s >> 8));
    x = R(Z_OBJ_RAM_INDEX);
    if (x != 0u) {
        R(Z_OBJ_SCREEN) = a;
        R(Z_OBJ_X) = y;
        if (!(R(A_OBJ_FLAG + x) & F_COLLIDE_MAP)) { return; }
    } else {
        if (a > R(Z_END_RIGHT) || (a == R(Z_END_RIGHT) && y >= 0xEFu)) {
            a = R(Z_END_RIGHT);
            y = 0xEFu;
            R(Z_SCROLL_END) = 2u;
        }
        R(Z_OBJ_SCREEN) = a;
        R(Z_OBJ_X) = y;
    }
    R(0x10) = collision_coord(m, x, 0xFB38u, 0xFAB5u);
    s = (unsigned)R(Z_OBJ_X) + R(0x10);
    R(0x00) = (uint8_t)s;
    R(0x01) = (uint8_t)(R(Z_OBJ_SCREEN) + (s >> 8));
    R(0x03) = R(A_OBJ_Y + x);
    if (mm1l_ycoord_collision_bg(m) == 0u) { return; }
    s = (unsigned)(R(0x00) & 0xF0u) - R(0x10);
    R(Z_OBJ_X) = (uint8_t)s;
    R(Z_OBJ_SCREEN) = (uint8_t)(R(0x01) - ((s >> 8) & 1u));
}

/* 5:9E6F _bosses_leftward: the same, leftward (Mega Man held at the left
 * end, $26 = 4). */
void mm1l_bosses_leftward(Mm1lMachine *m, uint8_t x)
{
    unsigned s = (unsigned)R(A_OBJ_X_FRAC + x) - R(A_OBJ_X_SPEED_FRAC + x);
    uint8_t y, a, l;
    R(Z_OBJ_X_SPEED) = (uint8_t)s;
    s = (unsigned)R(A_OBJ_X + x) - R(A_OBJ_X_SPEED + x) - ((s >> 8) & 1u);
    y = (uint8_t)s;
    a = (uint8_t)(R(A_OBJ_SCREEN + x) - ((s >> 8) & 1u));
    x = R(Z_OBJ_RAM_INDEX);
    if (x != 0u) {
        R(Z_OBJ_SCREEN) = a;
        R(Z_OBJ_X) = y;
        if (!(R(A_OBJ_FLAG + x) & F_COLLIDE_MAP)) { return; }
    } else {
        l = R(Z_END_LEFT);
        if (((uint8_t)(a - l) & 0x80u) || a < l || (a == l && y < 0x10u)) {
            a = l;
            y = 0x10u;
            R(Z_SCROLL_END) = 4u;
        }
        R(Z_OBJ_SCREEN) = a;
        R(Z_OBJ_X) = y;
    }
    R(0x10) = collision_coord(m, x, 0xFB38u, 0xFAB5u);
    s = (unsigned)R(Z_OBJ_X) - R(0x10);
    R(0x00) = (uint8_t)s;
    R(0x01) = (uint8_t)(R(Z_OBJ_SCREEN) - ((s >> 8) & 1u));
    R(0x03) = R(A_OBJ_Y + x);
    if (mm1l_ycoord_collision_bg(m) == 0u) { return; }
    R(0x0F) = (uint8_t)(R(0x10) + 0x10u);
    s = (unsigned)(R(0x00) & 0xF0u) + R(0x0F);
    R(Z_OBJ_X) = (uint8_t)s;
    R(Z_OBJ_SCREEN) = (uint8_t)(R(0x01) + (s >> 8));
}

/* 5:98D8 _objects_screen_moving_done: the slot's new place from $20-$22. */
void mm1l_objects_screen_moving_done(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX);
    R(A_OBJ_SCREEN + x) = R(Z_OBJ_SCREEN);
    R(A_OBJ_X + x) = R(Z_OBJ_X);
    R(A_OBJ_X_FRAC + x) = R(Z_OBJ_X_SPEED);
}

/* 5:988F _objects_screen_moving: the camera follows Mega Man ($20/$22,
 * $80 left of him) within the scroll segment; the columns it uncovers
 * drawn (5:9F6D / 5:9F9E); then his place. */
void mm1l_objects_screen_moving(Mm1lMachine *m)
{
    unsigned s = (unsigned)R(Z_OBJ_X) - 0x80u;
    uint8_t a;
    R(Z_SCREEN_X) = (uint8_t)s;
    a = (uint8_t)(R(Z_OBJ_SCREEN) - ((s >> 8) & 1u));
    if (((uint8_t)(a - R(Z_END_LEFT)) & 0x80u) || a < R(Z_END_LEFT)) {
        R(Z_SCREEN) = R(Z_END_LEFT);
        R(Z_SCREEN_X) = 0u;
    } else {
        R(Z_SCREEN) = a;
        if (a == R(Z_END_RIGHT)) {
            R(Z_SCREEN_X) = 0u;
        } else {
            s = (unsigned)R(A_OBJ_X) - R(Z_OBJ_X);
            R(0x0C) = (uint8_t)s;
            a = (uint8_t)(R(A_OBJ_SCREEN) - R(Z_OBJ_SCREEN) - ((s >> 8) & 1u));
            if (a & 0x80u) {
                a = (uint8_t)(0u - R(0x0C));
                if (a != 0u) {
                    R(0x0C) = a;
                    mm1l_objects_scrolling_right(m);
                }
            } else if (R(0x0C) != 0u) {
                mm1l_objects_scrolling_left(m);
            }
        }
    }
    mm1l_objects_screen_moving_done(m);
}

/* 5:9CA1 _objects_run_ycoord: slot X's y less its y speed into $24/$25;
 * carry set off the screen (Mega Man's: $26 = 1 up past the top, 3 down
 * past the bottom). */
int mm1l_objects_run_ycoord(Mm1lMachine *m, uint8_t x)
{
    unsigned s = (unsigned)R(A_OBJ_Y_FRAC + x) - R(A_OBJ_Y_SPEED_FRAC + x);
    uint8_t a, dir;
    R(Z_OBJ_Y_SPEED) = (uint8_t)s;
    a = (uint8_t)(R(A_OBJ_Y + x) - R(A_OBJ_Y_SPEED + x) - ((s >> 8) & 1u));
    R(Z_OBJ_Y) = a;
    if (a < 0xE8u) {
        if (a >= 4u) { return 0; }
        dir = 1u;
    } else if (a >= 0xF8u) {
        if (a >= 0xFCu) { return 0; }
        if (x == 0u && !(R(A_OBJ_Y_SPEED) & 0x80u)) {
            R(Z_OBJ_Y_SPEED) = R(A_OBJ_Y_FRAC);
            R(Z_OBJ_Y) = R(A_OBJ_Y);
        }
        dir = 1u;
    } else {
        dir = 3u;
    }
    if (x == 0u) { R(Z_SCROLL_END) = dir; }
    return 1;
}

/* 5:9BC4 _objects_vertical_moving: slot $2F's fall or rise; landing on
 * (or hitting the head on) the map stops it on the block's edge, the y
 * speed back to the falling start ($FF.$40): carry set; in the air the
 * gravity (-$40/256 a frame to -12): carry clear. */
int mm1l_objects_vertical_moving(Mm1lMachine *m)
{
    uint8_t x = R(Z_OBJ_RAM_INDEX), a;
    if (mm1l_objects_run_ycoord(m, x)) {
        x = R(Z_OBJ_RAM_INDEX);
        if (x != 0u) {
            TSA(1) = 0xFFu;
            return 1;
        }
        if (R(A_OBJ_FLAG) & F_TEMPORARY) { return 0; }
    } else if (x != 0u && !(R(A_OBJ_FLAG + x) & F_COLLIDE_MAP)) {
        goto background;
    }
    R(0x10) = collision_coord(m, x, 0xFC06u, 0xFB83u);
    if (!(R(A_OBJ_Y_SPEED + x) & 0x80u)) {
        R(0x03) = (uint8_t)(R(Z_OBJ_Y) - R(0x10));     /* @check_collision_with_coord with -$10 */
        R(0x01) = R(A_OBJ_SCREEN + x);
        R(0x00) = R(A_OBJ_X + x);
        a = mm1l_xcoord_collision_bg(m);
        if (a == 0u) { goto background; }
        x = R(Z_OBJ_RAM_INDEX);
        if (a != 0x20u) {
            R(A_OBJ_Y + x) = (uint8_t)((R(0x03) & 0xF0u) + 0x10u + R(0x10));
            R(A_OBJ_Y_FRAC + x) = 0u;
            R(A_OBJ_Y_SPEED + x) = 0xFFu;
            R(A_OBJ_Y_SPEED_FRAC + x) = 0x40u;
        }
    } else {
        R(0x03) = (uint8_t)(R(0x10) + R(Z_OBJ_Y));
        R(0x01) = R(A_OBJ_SCREEN + x);
        R(0x00) = R(A_OBJ_X + x);
        a = mm1l_xcoord_collision_bg(m);
        if (a == 0u) { goto background; }
        x = R(Z_OBJ_RAM_INDEX);
        if (a != 0x20u) {
            R(A_OBJ_Y + x) = (uint8_t)((R(0x03) & 0xF0u) - R(0x10));
            R(A_OBJ_Y_FRAC + x) = 0u;
        }
    }
    R(A_OBJ_Y_SPEED + x) = 0xFFu;
    R(A_OBJ_Y_SPEED_FRAC + x) = 0x40u;
    return 1;
background:
    x = R(Z_OBJ_RAM_INDEX);
    if (x == 0u || (R(A_OBJ_FLAG + x) & F_TEMPORARY)) {
        unsigned s = (unsigned)R(A_OBJ_Y_SPEED_FRAC + x) - 0x40u;
        R(A_OBJ_Y_SPEED_FRAC + x) = (uint8_t)s;
        a = (uint8_t)(R(A_OBJ_Y_SPEED + x) - ((s >> 8) & 1u));
        if ((a & 0x80u) && a < 0xF4u) {
            R(A_OBJ_Y_SPEED_FRAC + x) = 0u;
            a = 0xF4u;
        }
        R(A_OBJ_Y_SPEED + x) = a;
    }
    R(A_OBJ_Y + x) = R(Z_OBJ_Y);
    R(A_OBJ_Y_FRAC + x) = R(Z_OBJ_Y_SPEED);
    return 0;
}

/* 7:C55D _write_special_object_xcoord_speed_common: slot X's x speed from
 * bank 6's table ($863A + Y: high nibble the fraction, low the pixels). */
void mm1l_write_special_xspeed_common(Mm1lMachine *m, uint8_t x, uint8_t y)
{
    uint8_t a;
    mm1l_bankswitch(m, 6u);
    a = RD(0x863Au + y);
    R(A_OBJ_X_SPEED_FRAC + x) = (uint8_t)(a & 0xF0u);
    R(A_OBJ_X_SPEED + x) = (uint8_t)(a & 0x0Fu);
    mm1l_bankswitch_05(m);
}

/* 7:C53D _write_special_object_xcoord_speed: by the slot's pointer (the
 * seven at $8644, their entries $864A; else entry 0). */
void mm1l_write_special_xspeed(Mm1lMachine *m, uint8_t x)
{
    uint8_t a, y = 0u;
    int i;
    mm1l_bankswitch(m, 6u);
    a = R(A_OBJ_POINTER + x);
    for (i = 6; i >= 0; --i) {
        if (a == RD(0x8644u + (unsigned)i)) { y = RD(0x864Au + (unsigned)i); break; }
    }
    mm1l_write_special_xspeed_common(m, x, y);
}

/* 5:9CE7 _ice_tsa_move: Mega Man's x speed for his pose ($9DDD's poses,
 * else 7 when Left/Right is held, else 0), eased on ice ($96: $98/$99,
 * facing $97), a lift's speed added or taken ($9E, $9C/$9D); $9B the way
 * he goes. */
void mm1l_ice_tsa_move(Mm1lMachine *m)
{
    uint8_t y = 0u, x;
    int i;
    unsigned s;
    for (i = 8; i >= 0; --i) {
        if (R(A_OBJ_POINTER) == RD(0x9DDDu + (unsigned)i)) { break; }
    }
    if (i >= 0) {
        y = RD(0x9DE6u + (unsigned)i);
    } else if (R(Z_JOY1) & 0xC0u) {
        y = 7u;
    }
    mm1l_write_special_xspeed_common(m, 0u, y);
    if (R(Z_ICE_FLAG) != 0u) {
        uint8_t j = R(Z_JOY1) & 0xC0u;
        if (j == 0u) { goto slowing; }
        if (j & 0x80u) {
            if (R(Z_ICE_TOWARD) == 0u) { goto slowing; }
        } else {
            if (R(Z_ICE_TOWARD) != 0u) { goto slowing; }
        }
        /* @megaman_move_on_ice */
        s = (unsigned)R(A_OBJ_X_SPEED_FRAC) - R(Z_ICE_X_FRAC);
        if ((unsigned)R(A_OBJ_X_SPEED) < (unsigned)R(Z_ICE_X) + ((s >> 8) & 1u)) { goto slowing; }
        R(Z_ICE_X) = R(A_OBJ_X_SPEED);
        R(Z_ICE_X_FRAC) = R(A_OBJ_X_SPEED_FRAC);
        goto zero;
    }
    if ((R(Z_ICE_X_FRAC) | R(Z_ICE_X)) == 0u) { goto zero; }
slowing:
    x = R(A_OBJ_POINTER) == 0x09u ? 2u : 0u;
    s = (unsigned)R(Z_ICE_X_FRAC) - RD(0x9DD9u + x);
    R(Z_ICE_X_FRAC) = (uint8_t)s;
    s = (unsigned)R(Z_ICE_X) - RD(0x9DDAu + x) - ((s >> 8) & 1u);
    R(Z_ICE_X) = (uint8_t)s;
    if (s >> 8) {
        R(Z_ICE_X_FRAC) = 0u;
        R(Z_ICE_X) = 0u;
        goto zero;
    }
    R(A_OBJ_X_SPEED) = R(Z_ICE_X);
    R(A_OBJ_X_SPEED_FRAC) = R(Z_ICE_X_FRAC);
    goto foot_holder;
zero:
    R(Z_ICE_TOWARD) = (uint8_t)(R(A_OBJ_FLAG) & F_RIGHT);
foot_holder:
    if (!(R(Z_CUR_FOOT_HOLDER) & 0x80u)) {
        R(Z_ENTIRE_TOWARD) = R(Z_ICE_TOWARD);
        return;
    }
    R(Z_ENTIRE_TOWARD) = (uint8_t)(R(Z_CUR_FOOT_HOLDER) & 0x7Fu);
    if ((R(A_OBJ_FLAG) & F_RIGHT) == R(Z_ENTIRE_TOWARD)) {
        s = (unsigned)R(A_OBJ_X_SPEED_FRAC) + R(Z_ALT_X_SPEED_FRAC);
        R(A_OBJ_X_SPEED_FRAC) = (uint8_t)s;
        R(A_OBJ_X_SPEED) = (uint8_t)(R(A_OBJ_X_SPEED) + R(Z_ALT_X_SPEED) + (s >> 8));
    } else {
        s = (unsigned)R(A_OBJ_X_SPEED_FRAC) - R(Z_ALT_X_SPEED_FRAC);
        R(A_OBJ_X_SPEED_FRAC) = (uint8_t)s;
        s = (unsigned)R(A_OBJ_X_SPEED) - R(Z_ALT_X_SPEED) - ((s >> 8) & 1u);
        R(A_OBJ_X_SPEED) = (uint8_t)s;
        if (s >> 8) {                                  /* the lift's faster: its way, the speed negated */
            unsigned v = (unsigned)(uint8_t)~R(A_OBJ_X_SPEED_FRAC) + 1u;
            R(A_OBJ_X_SPEED_FRAC) = (uint8_t)v;
            R(A_OBJ_X_SPEED) = (uint8_t)((uint8_t)~R(A_OBJ_X_SPEED) + (v >> 8));
        } else {
            R(Z_ENTIRE_TOWARD) = (uint8_t)(R(A_OBJ_FLAG) & F_RIGHT);
        }
    }
    R(Z_CUR_FOOT_HOLDER) = 0u;
}
